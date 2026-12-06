// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.
//
// The weather's sound mix (weather_mix.h). The levels and their reasons are in the decisions they come from: D185
// (thunder placed round the speakers), D187 and D207 (the weather turned down while the game is loud; the levels
// against the game's own), D208 and D225 (the strikes' sounds and gains by distance), D212 (the rain quiet above the
// cloud base), D298 and D299 (the rain and the wind where the listener is).
#include "weather_mix.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace weathersphere {

const char* const kSoundFiles[kSoundCount] = {"Rain_soft.mp3",      "Rain_medium.mp3",          "Rain_storm.mp3",
                                              "Wind_hurricane.mp3", "Wind_tornado.mp3",         "Thunder_distant.mp3",
                                              "Lightning_strike-close.mp3", "Lightning_strike-distant.mp3",
                                              "Lightning_clouds.mp3"};

void Resample(const std::vector<float>& lr, int rate, Wave& out) {
  const size_t frames = lr.size() / 2;
  const size_t out_frames = size_t(double(frames) * kRate / rate);
  out.lr.resize(out_frames * 2);
  for (size_t i = 0; i < out_frames; ++i) {
    const double src = double(i) * rate / kRate;
    const size_t i0 = std::min(size_t(src), frames - 1), i1 = std::min(i0 + 1, frames - 1);
    const float t = float(src - double(i0));
    for (int c = 0; c < 2; ++c) {
      const float v = lr[i0 * 2 + c] * (1.0f - t) + lr[i1 * 2 + c] * t;
      out.lr[i * 2 + c] = int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
    }
  }
}

void MakeLoop(Wave& w) {
  const size_t frames = w.frames();
  const size_t fade = std::min<size_t>(kRate * 2, frames / 10);
  if (fade < 64) return;
  const size_t keep = frames - fade;
  for (size_t i = 0; i < fade; ++i) {
    const float t = (float(i) + 0.5f) / float(fade);
    const float in = std::sin(t * 1.5707963f), out = std::cos(t * 1.5707963f);
    for (int c = 0; c < 2; ++c) {
      const float a = w.lr[i * 2 + c], b = w.lr[(keep + i) * 2 + c];
      w.lr[i * 2 + c] = int16_t(std::clamp(std::lround(a * in + b * out), -32768L, 32767L));
    }
  }
  w.lr.resize(keep * 2);
}

void QuadPan(float bearing, float g[4]) {
  float deg = bearing * 57.29578f + 30.0f;
  deg = std::fmod(deg, 360.0f);
  if (deg < 0.0f) deg += 360.0f;
  deg -= 30.0f;  // -30 to 330, round from the front left
  struct Pair { int a, b; float from, to; };
  // (Indices: 0 front left, 1 front right, 2 back left, 3 back right.)
  constexpr Pair pairs[4] = {{0, 1, -30.0f, 30.0f}, {1, 3, 30.0f, 110.0f}, {3, 2, 110.0f, 250.0f}, {2, 0, 250.0f, 330.0f}};
  g[0] = g[1] = g[2] = g[3] = 0.0f;
  for (const Pair& p : pairs)
    if (deg >= p.from && deg < p.to) {
      const float t = (deg - p.from) / (p.to - p.from) * 1.5707963f;
      g[p.a] = std::cos(t), g[p.b] = std::sin(t);
      return;
    }
  g[0] = g[1] = 0.7071068f;
}

float Smooth(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

// The loops at their gains and the strikes due. The file's own stereo: left in the front left and, softer, the back
// left; so the right. A strike's thunder is panned round the four corners by its bearing, part of the file's stereo
// kept. Under cover the rain and the wind are quieter and duller; while the game is loud for a moment (an explosion,
// a shell, gunfire near) the whole is turned down and comes back over a second or so.
int Mix(MixerState& m, const Wave* const waves[kSoundCount], const Listener& view, float game_db, int n,
        float add[6][kBlock]) {
  for (int c = 0; c < 6; ++c)
    for (int i = 0; i < kBlock; ++i) add[c][i] = 0.0f;  // the rain, the wind and the far rumble
  float shot[6][kBlock] = {};  // the strikes' thunder (turned down less in the game's loud moments)
  n = std::min(n, kBlock);
  const float dt = float(n) / kRate;

  // The game's loud moments: its loudness over the last 60 ms or so (one 5 ms block alone rose and fell with every
  // sound's peaks, and the weather pumped by 4 dB all the time) over its usual (from the first block, rising over
  // 10 s, falling over 1.5 s; never taken under -50 dB). D207: 3 dB over the usual and more turns the rain and the
  // wind down by a dB a dB, and in a loud moment they are also turned down until the game stands 12 dB over them;
  // 18 dB at the most; at once (12 ms), held a quarter second, let go at 10 dB a second. The thunder is turned down
  // by 3 dB at most.
  {
    float& power = m.game_power;
    power += (std::pow(10.0f, game_db / 10.0f) - power) * (1.0f - std::exp(-dt / 0.06f));
    const float now_db = 10.0f * std::log10(power + 1e-12f);
    float& usual = m.usual_db;
    if (usual < -199.0f) usual = now_db;
    usual += (now_db - usual) * std::min(1.0f, dt / (now_db > usual ? 10.0f : 1.5f));
    game_db = now_db;
    const float over = now_db - std::max(usual, -50.0f);
    float want = std::clamp(over - 3.0f, 0.0f, 18.0f);
    // The weather's loudness as the game's is taken (before the master volume).
    const float bed_cmp = m.bed_db - 20.0f * std::log10(std::max(m.master, 1e-3f));
    if (over > 2.0f && m.bed_db > -150.0f) want = std::max(want, std::clamp(bed_cmp + 12.0f - now_db, 0.0f, 18.0f));
    if (want >= m.duck_db) {
      m.duck_db += (want - m.duck_db) * (1.0f - std::exp(-dt / 0.012f));
      m.duck_hold = 0.25f;
    } else if (m.duck_hold > 0.0f) {
      m.duck_hold -= dt;
    } else {
      m.duck_db = std::max(want, m.duck_db - 10.0f * dt);
    }
    if (m.duck_db > m.duck_most) m.duck_most = m.duck_db, m.duck_game = game_db;
  }
  m.shelter += std::clamp(m.shelter_target - m.shelter, -dt / 0.8f, dt / 0.8f);
  const float shelter = m.shelter;

  // About 1.5 s from silent to full for a loop.
  const float loop_step = 1.0f / (1.5f * kRate);
  for (int l = 0; l < kLoops; ++l) {
    Loop& p = m.loops[l];
    const Wave* w = waves[l];
    if (!w || w->frames() == 0) continue;
    if (p.gain <= 0.0f && p.target <= 0.0f) continue;
    // Under cover: the rain most muffled, the wind less, the far rumble least (to about 1.2 kHz, 2 kHz and 5 kHz).
    const float mu = shelter * (l <= kRainStorm ? 1.0f : l <= kWindTornado ? 0.75f : 0.45f);
    const float cut = 1.0f - 0.85f * mu, keep = 1.0f - 0.45f * mu;
    const size_t frames = w->frames();
    for (int i = 0; i < n; ++i) {
      p.gain += std::clamp(p.target - p.gain, -loop_step, loop_step);
      if (p.at >= frames) p.at = 0;
      const float g = p.gain * p.gain * keep / 32768.0f;  // the gain squared: a fade sounds even to the ear
      p.low[0] += (w->lr[p.at * 2] - p.low[0]) * cut;
      p.low[1] += (w->lr[p.at * 2 + 1] - p.low[1]) * cut;
      add[kFL][i] += p.low[0] * g, add[kFR][i] += p.low[1] * g;
      add[kBL][i] += p.low[0] * g * 0.7f, add[kBR][i] += p.low[1] * g * 0.7f;
      ++p.at;
    }
  }

  // The listener now, for the thunder's direction.
  const float* eye = view.eye;
  const float* view_right = view.right;
  const float* view_forward = view.forward;
  for (Shot& s : m.shots) {
    const Wave* w = waves[s.sound];
    if (!w) continue;
    int i = 0;
    if (s.wait > 0) {
      const int64_t skip = std::min<int64_t>(s.wait, n);
      s.wait -= skip, i = int(skip);
    }
    if (i >= n) continue;
    // Its direction: behind the listener a little quieter and duller (a low pass to about 3.5 kHz straight behind),
    // which tells front from back on a stereo device too. Unplaced: front and back alike.
    float want[4] = {0.5f, 0.5f, 0.5f, 0.5f}, want_cut = 1.0f;
    if (s.placed && view.known) {
      const float dx = s.x - eye[0], dz = s.z - eye[2];
      const float rl = std::hypot(view_right[0], view_right[2]), fl = std::hypot(view_forward[0], view_forward[2]);
      if (std::hypot(dx, dz) > 1.0f && rl > 1e-3f && fl > 1e-3f) {
        const float side = (dx * view_right[0] + dz * view_right[2]) / rl;
        const float front = (dx * view_forward[0] + dz * view_forward[2]) / fl;
        QuadPan(std::atan2(side, front), want);
        const float behind = std::clamp(-front / std::max(1.0f, std::hypot(side, front)), 0.0f, 1.0f);
        for (float& g : want) g *= 1.0f - 0.2f * behind;
        want_cut = 1.0f - 0.63f * behind;
      }
    }
    want_cut *= 1.0f - 0.4f * shelter;  // under cover, the thunder through the walls
    if (!s.begun) {
      s.begun = true;
      for (int k = 0; k < 4; ++k) s.pan[k] = want[k];
      s.cut = want_cut;
    }
    // How much of the file's own stereo is kept: a close crack's little (a point), the clouds' rumble more (it rolls
    // across the sky). The rest, one sound, panned (twice as loud: on a stereo device the corners fold to about 0.4).
    const float spread = s.sound == kStrikeClose ? 0.2f : s.sound == kStrikeDistant ? 0.35f : 0.55f;
    const float step = 1.0f / (0.05f * kRate);  // 50 ms to follow the listener's turn
    const float g = s.gain * (1.0f - 0.2f * shelter) / 32768.0f;
    for (; i < n && s.at < w->frames(); ++i, ++s.at) {
      for (int k = 0; k < 4; ++k) s.pan[k] += std::clamp(want[k] - s.pan[k], -step, step);
      s.cut += std::clamp(want_cut - s.cut, -step, step);
      s.low[0] += (w->lr[s.at * 2] * g - s.low[0]) * s.cut;
      s.low[1] += (w->lr[s.at * 2 + 1] * g - s.low[1]) * s.cut;
      const float one = 0.5f * (s.low[0] + s.low[1]) * (1.0f - spread) * 2.0f;
      shot[kFL][i] += spread * s.low[0] + one * s.pan[0];
      shot[kFR][i] += spread * s.low[1] + one * s.pan[1];
      shot[kBL][i] += spread * s.low[0] * 0.7f + one * s.pan[2];
      shot[kBR][i] += spread * s.low[1] * 0.7f + one * s.pan[3];
    }
  }
  m.shots.erase(std::remove_if(m.shots.begin(), m.shots.end(),
                               [&](const Shot& s) {
                                 const Wave* w = waves[s.sound];
                                 return !w || (s.wait <= 0 && s.at >= w->frames());
                               }),
                m.shots.end());

  // The whole: its volume (0.5 s from silent to full), the game's loud moments, a soft limit (thunder over a storm's
  // rain never clips).
  const float mix_step = 1.0f / (0.5f * kRate);
  // D207, the levels against the game's own (Guadalcanal at 100%, everything at full volume): the game's gunfire
  // measured about -30 dB RMS and its quiet -46 to -58, while a storm's rain and wind stood at -20 and a strike's
  // thunder 781 m off at -13.5 over them. The rain, the wind and the far rumble are taken 18 dB down (a storm about
  // -38, under the gunfire), the strikes 6 dB (the close crack well over the gunfire, every strike well over the rain).
  constexpr float kBedTrim = 0.1259f;      // -18 dB
  constexpr float kThunderTrim = 0.5012f;  // -6 dB
  const float duck = std::pow(10.0f, -m.duck_db / 20.0f);
  const float duck_shot = std::pow(10.0f, -std::min(m.duck_db, 3.0f) / 20.0f);
  double bed_sum = 0.0;
  for (int i = 0; i < n; ++i) {
    m.volume += std::clamp(m.volume_target - m.volume, -mix_step, mix_step);
    const float t = float(i + 1) / float(n), vv = m.volume * m.volume * kBedTrim;
    const float v = vv * (m.last_duck + (duck - m.last_duck) * t);
    const float vs = m.volume * m.volume * kThunderTrim * (m.last_duck_shot + (duck_shot - m.last_duck_shot) * t);
    for (int c : {kFL, kFR, kBL, kBR}) {
      bed_sum += double(add[c][i] * vv) * (add[c][i] * vv);
      const float x = add[c][i] * v + shot[c][i] * vs;
      add[c][i] = x / (1.0f + 0.15f * std::abs(x));
    }
  }
  m.last_duck = duck, m.last_duck_shot = duck_shot;
  {  // the rain and the wind's loudness, before the turn down (RMS of the four speakers', over about 60 ms)
    const float p = float(bed_sum / std::max(1, 4 * n));
    m.bed_power += (p - m.bed_power) * (1.0f - std::exp(-dt / 0.06f));
    m.bed_db = m.bed_power > 1e-14f ? 10.0f * std::log10(m.bed_power) : -200.0f;
  }
  return n;
}

void FoldToStereo(const float add[6][kBlock], int n, std::vector<int16_t>& lr) {
  for (int i = 0; i < n; ++i) {
    // As SDL's stereo fold: the front, the back at 0.707, scaled by 0.586.
    const float l = 0.5857864f * (add[kFL][i] + 0.7071068f * add[kBL][i]);
    const float r = 0.5857864f * (add[kFR][i] + 0.7071068f * add[kBR][i]);
    lr.push_back(int16_t(std::lround(std::clamp(l, -1.0f, 1.0f) * 32767.0f)));
    lr.push_back(int16_t(std::lround(std::clamp(r, -1.0f, 1.0f) * 32767.0f)));
  }
}

bool WriteWav(const std::string& path, const std::vector<int16_t>& lr) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  auto u32 = [&](uint32_t v) {
    const char b[4] = {char(v), char(v >> 8), char(v >> 16), char(v >> 24)};
    f.write(b, 4);
  };
  auto u16 = [&](uint16_t v) {
    const char b[2] = {char(v), char(v >> 8)};
    f.write(b, 2);
  };
  const uint32_t bytes = uint32_t(lr.size() * 2);
  f.write("RIFF", 4), u32(36 + bytes), f.write("WAVEfmt ", 8), u32(16), u16(1), u16(2), u32(kRate), u32(kRate * 4),
      u16(4), u16(16), f.write("data", 4), u32(bytes);
  for (int16_t v : lr) u16(uint16_t(v));
  return true;
}

std::array<float, kLoops> LoopTargets(const LoopInputs& in) {
  // Rain falls from 55% of the weather and is full at 95%: soft, medium and storm rain cross-fade along it. The wind
  // follows the wind: the hurricane loop from a fresh breeze, the tornado over it in a gale. The distant rumble under
  // a storm (the lightning's own range, 60 to 95%).
  std::array<float, kLoops> want{};
  if (!in.playing) return want;
  // D212: over the cloud base (its height over the water) the rain falls away to 15% by 200 m over it; under the
  // base, full. Thunder as before.
  float above = 0.0f;
  if (in.eye_height_known) above = Smooth(in.cloud_height * 0.85f, in.cloud_height + 200.0f, in.eye_height);
  float rain = std::clamp((in.weather - 0.55f) / 0.40f, 0.0f, 1.0f);
  // D298: and the rain where the listener is under a rain cloud.
  if (in.rain_here_known) rain = std::max(rain, in.rain_here);
  if (rain > 0.0f) {
    want[kRainSoft] = 0.85f * (1.0f - Smooth(0.30f, 0.60f, rain)) * Smooth(0.0f, 0.12f, rain);
    want[kRainMedium] = 0.85f * Smooth(0.20f, 0.50f, rain) * (1.0f - Smooth(0.65f, 0.95f, rain));
    want[kRainStorm] = 0.90f * Smooth(0.60f, 0.90f, rain);
    for (int l : {kRainSoft, kRainMedium, kRainStorm}) want[l] *= std::sqrt(1.0f - 0.85f * above);  // (squared after)
  }
  const float tornado = Smooth(0.80f, 1.0f, in.wind);
  // D299: the wind where the listener is (less in a rise's lee, more over a rise, and its gusts), as a share of the
  // match's; the tornado's roar stays the storm's.
  float wind = in.wind;
  if (in.wind_here_known) wind = std::clamp(in.wind * in.wind_here, 0.0f, 1.0f);
  want[kWindHurricane] = 0.70f * Smooth(0.15f, 0.85f, wind) * (1.0f - 0.5f * tornado);
  want[kWindTornado] = 0.65f * tornado;
  // D207: the far rumble 6 dB over the rain and the wind (the gain is squared). D208: heard from outside it too.
  want[kThunderDistant] = 0.78f * Smooth(0.60f, 0.95f, std::max(in.weather, 0.85f * in.storm));
  return want;
}

StrikeSound StrikeShot(float x, float z, bool bolt, float strength, const Listener& view) {
  StrikeSound r;
  Shot& s = r.shot;
  float dx = x, dz = z;
  if (view.known) {
    s.placed = true;
    s.x = std::round(view.eye[0] / 4000.0f) * 4000.0f + x;
    s.z = std::round(view.eye[2] / 4000.0f) * 4000.0f + z;
    dx = s.x - view.eye[0], dz = s.z - view.eye[2];
  }
  const float distance = std::max(150.0f, std::hypot(dx, dz));
  // D225: by what it is and how far: a bolt within 350 m the close crack, a bolt further off the distant strike, a
  // flash inside the clouds their rumble.
  s.sound = !bolt ? kStrikeClouds : distance < 350.0f ? kStrikeClose : kStrikeDistant;
  s.wait = int64_t(double(distance) / 343.0 * kRate);
  // D207, D208, D225: near the players a startling crack, 3.5 at 150 m to 2.8 at 350 m (at least 1.6); a distant
  // strike 2.2 at 350 m to 0.8 at 3 km; the clouds' rumble 1.5 overhead to 0.5 at 3 km.
  const float st = strength;
  s.gain = s.sound == kStrikeClose     ? std::clamp(st * (3.5f - 0.7f * (distance - 150.0f) / 200.0f), 1.6f, 3.5f)
           : s.sound == kStrikeDistant ? std::clamp(st * (2.2f - 1.4f * (distance - 350.0f) / 2650.0f), 0.8f, 2.2f)
                                       : std::clamp(st * (1.5f - distance / 3000.0f), 0.5f, 1.5f);
  r.distance = distance, r.dx = dx, r.dz = dz;
  return r;
}

bool MapArea(const std::vector<std::array<double, 2>>& points, float& x_out, float& z_out, float& reach_out) {
  if (points.empty()) return false;
  double x = 0, z = 0;
  for (const auto& c : points) x += c[0], z += c[1];
  x /= points.size(), z /= points.size();
  double reach = 0;
  for (const auto& c : points) reach = std::max(reach, std::hypot(c[0] - x, c[1] - z));
  x_out = float(x), z_out = float(z), reach_out = float(reach + 300.0);
  return true;
}

std::vector<std::array<float, 2>> PlayerGroups(const std::vector<std::array<float, 2>>& at) {
  std::vector<std::array<float, 2>> groups;
  std::vector<bool> taken(at.size(), false);
  for (size_t i = 0; i < at.size(); ++i) {
    if (taken[i]) continue;
    double sx = 0, sz = 0;
    int n = 0;
    for (size_t j = i; j < at.size(); ++j) {
      if (taken[j] || std::hypot(at[j][0] - at[i][0], at[j][1] - at[i][1]) > 120.0f) continue;
      taken[j] = true, sx += at[j][0], sz += at[j][1], ++n;
    }
    if (n >= 2) groups.push_back({float(std::round(sx / n / 50.0) * 50.0), float(std::round(sz / n / 50.0) * 50.0)});
  }
  std::sort(groups.begin(), groups.end());
  return groups;
}

}  // namespace weathersphere
