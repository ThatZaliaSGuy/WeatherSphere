// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.
//
// The buffeting's stick nudge (buffet_input.h). D269 (30 Nov 2026), D286 (1 Dec 2026).
#include "buffet_input.h"

#include <algorithm>
#include <cmath>

namespace weathersphere {

Sticks BuffetSticks(const Sticks& in, double t, float rough) {
  Sticks out = in;
  if (!(rough > 0.02f)) return out;
  auto bump = [&](double rate, double phase) {
    const double s = std::sin(t * rate + phase);
    return float(std::pow(std::max(std::abs(s) - 0.9, 0.0) / 0.1, 2.0) * (s > 0 ? 1.0 : -1.0));
  };
  // The left stick: added as it is.
  const float nx = 0.10f * float(std::sin(t * 2.3) * std::sin(t * 0.71 + 1.0)) + 0.33f * bump(2.9, 0.4);
  const float ny = 0.10f * float(std::sin(t * 1.9 + 2.0) * std::sin(t * 0.83)) + 0.33f * bump(2.3, 1.9);
  auto nudge = [&](int16_t v0, float by) {
    const int v = int(v0) + int(by * rough * 32767.0f);
    return int16_t(std::clamp(v, -32768, 32767));
  };
  out.lx = nudge(in.lx, nx), out.ly = nudge(in.ly, ny);
  // The right stick: from the edge of the game's dead zone when at rest.
  const float rx = 0.10f * float(std::sin(t * 1.7 + 0.6) * std::sin(t * 0.59 + 2.2)) + 0.20f * bump(2.1, 2.7);
  const float ry = 0.12f * float(std::sin(t * 2.1 + 1.1) * std::sin(t * 0.67 + 0.3)) + 0.25f * bump(2.6, 0.9);
  auto nudge_past_rest = [&](int16_t v0, float by) {
    constexpr float kRest = 0.265f;
    const float v = float(v0) / 32767.0f;
    const float n = by * rough;
    float o = v + n;
    if (std::abs(v) < kRest) o = std::abs(n) < 1e-4f ? v : std::copysign(kRest + std::abs(n) * (1.0f - kRest), n);
    return int16_t(std::clamp(int(o * 32767.0f), -32768, 32767));
  };
  out.rx = nudge_past_rest(in.rx, rx), out.ry = nudge_past_rest(in.ry, ry);
  return out;
}

}  // namespace weathersphere
