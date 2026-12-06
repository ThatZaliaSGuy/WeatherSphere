// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.
//
// The weather state's wire encoding (weather_state_codec.h). The parts and when they came: the world (15 Nov 2026),
// the dynamic storm and the match's rules (19 Nov 2026), the storm's type (D224), the ground fog's depth and
// sparseness (21 Nov 2026), the weather system's switch (D254).
#include "weather_state_codec.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace weathersphere {

namespace {
void Put16(std::string& b, uint32_t v) {
  b += char((v >> 8) & 0xFF);
  b += char(v & 0xFF);
}
void Put32(std::string& b, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) b += char((v >> s) & 0xFF);
}
void Put64(std::string& b, uint64_t v) {
  for (int s = 56; s >= 0; s -= 8) b += char((v >> s) & 0xFF);
}
uint32_t Get16(const std::string& b, size_t at) { return uint32_t(uint8_t(b[at])) << 8 | uint8_t(b[at + 1]); }
uint32_t Get32(const std::string& b, size_t at) { return Get16(b, at) << 16 | Get16(b, at + 2); }
}  // namespace

void PutF32(std::string& b, float v) {
  uint32_t bits;
  std::memcpy(&bits, &v, 4);
  Put32(b, bits);
}
void PutF64(std::string& b, double v) {
  uint64_t bits;
  std::memcpy(&bits, &v, 8);
  Put64(b, bits);
}
float GetF32(const uint8_t* p) {
  const uint32_t bits = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  float v;
  std::memcpy(&v, &bits, 4);
  return std::isfinite(v) ? v : 0.0f;
}
double GetF64(const uint8_t* p) {
  uint64_t bits = 0;
  for (int i = 0; i < 8; ++i) bits = bits << 8 | p[i];
  double v;
  std::memcpy(&v, &bits, 8);
  return std::isfinite(v) ? v : 0.0;
}

void EncodeChange(std::string& ask, const WeatherSettings& s) {
  ask += char(s.day_night ? 1 : 0);
  for (float v : {s.hour, s.day_minutes, s.cloud_cover, s.cloud_rate, s.weather, s.fog, s.ground_fog, s.wind})
    PutF32(ask, v);
  PutF32(ask, s.cloud_height);
  ask += char(s.dynamic_storm ? 1 : 0);              // 19 Nov 2026
  ask += char(std::clamp(s.storm_type, 0, 1));       // D224
  PutF32(ask, s.ground_fog_height);                  // 21 Nov 2026
  PutF32(ask, s.ground_fog_sparse);
}

bool DecodeWorldAnswer(const uint8_t* buf, int n, WorldAnswer& a) {
  if (n < 8 + 2 + 32 + 16 || std::memcmp(buf, "BF43WRLR", 8) != 0 || buf[8] != 1) return false;
  a = WorldAnswer{};
  a.flags = buf[9];
  a.now.day_night = (buf[9] & 1) != 0;
  a.weather_told = (buf[9] & 64) != 0;  // D254: the weather system's switch
  a.weather_system = a.weather_told ? (buf[9] & 32) != 0 : true;
  a.now.hour = GetF32(buf + 10), a.now.day_minutes = GetF32(buf + 14), a.now.cloud_cover = GetF32(buf + 18);
  a.now.cloud_rate = GetF32(buf + 22), a.now.weather = GetF32(buf + 26);
  a.now.fog = GetF32(buf + 30), a.now.ground_fog = GetF32(buf + 34), a.now.wind = GetF32(buf + 38);
  a.cloud_seconds = GetF64(buf + 42), a.cloud_evolve = GetF64(buf + 50);
  if (n >= 62) a.now.cloud_height = std::clamp(GetF32(buf + 58), 100.0f, 3000.0f);
  if (n >= 71) {  // the dynamic storm, and the match's rules
    a.now.dynamic_storm = (buf[62] & 1) != 0;
    a.tickets = int(buf[63]) << 8 | buf[64];
    a.time_limit = int(buf[65]) << 8 | buf[66];
    a.time_left = GetF32(buf + 67);
  }
  if (n >= 72) a.now.storm_type = std::clamp(int(buf[71]), 0, 1);  // D224
  if (n >= 80) {  // the surface fog's depth and how sparse it is
    a.now.ground_fog_height = std::clamp(GetF32(buf + 72), 0.2f, 5.0f);
    a.now.ground_fog_sparse = std::clamp(GetF32(buf + 76), 0.0f, 1.0f);
  }
  return true;
}

size_t DecodeChange(const std::string& data, size_t at, HostChange& c) {
  constexpr size_t npos = std::string::npos;
  auto u8 = [&]() -> int { return at < data.size() ? uint8_t(data[at++]) : (at = npos, 0); };
  auto f32 = [&]() -> double {
    if (at == npos || at + 4 > data.size()) return at = npos, 0.0;
    const uint32_t bits = Get32(data, at);
    at += 4;
    float v;
    std::memcpy(&v, &bits, 4);
    return std::isfinite(v) ? double(v) : 0.0;
  };
  c.day_night = u8();
  c.hour = f32(), c.minutes = f32(), c.cover = f32(), c.rate = f32(), c.weather = f32(), c.fog = f32();
  c.ground_fog = f32(), c.wind = f32();
  if (at != npos && at + 4 <= data.size()) c.cloud_height = std::clamp(f32(), 100.0, 1500.0);
  if (at != npos && at < data.size()) c.storm = u8() != 0;
  if (at != npos && at < data.size()) c.storm_type = std::clamp(u8(), 0, 1);
  if (at != npos && at + 8 <= data.size()) {
    c.fog_height = std::clamp(f32(), 0.2, 5.0);
    c.fog_sparse = std::clamp(f32(), 0.0, 1.0);
  }
  return at;
}

uint8_t AnswerFlags(bool day_night, bool weather_system) {
  return uint8_t((day_night ? 1 : 0) | (weather_system ? 32 : 0) | 64);
}

void EncodeAnswerBody(std::string& reply, const HostWorld& w) {
  for (double v : {w.hour, w.day_minutes, w.cover, w.rate, w.weather, w.fog, w.ground_fog, w.wind})
    PutF32(reply, float(v));
  for (double v : {w.seconds, w.evolve}) PutF64(reply, v);
  PutF32(reply, float(w.cloud_height));
  reply += char(w.storm ? 1 : 0);
  Put16(reply, uint32_t(std::clamp(w.tickets, 0, 65535)));
  Put16(reply, uint32_t(std::clamp(w.time_limit, 0, 65535)));
  PutF32(reply, w.seconds_left);
  reply += char(w.storm_type);  // D224
  PutF32(reply, float(w.ground_fog_height));
  PutF32(reply, float(w.ground_fog_sparse));
}

}  // namespace weathersphere
