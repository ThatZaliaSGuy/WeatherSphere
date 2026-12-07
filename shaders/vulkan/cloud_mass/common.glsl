// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.
// vulkan/cloud_mass/common.glsl: BF1943 NativeXRenderer cloud_mass.cpp's kCommon:
// the Vulkan entry's part: its bindings, inputs and outputs, or its main.

#version 450
layout(std140, set = 0, binding = 0) uniform CloudMassConstants {
  vec4 c_now, c_last, c_wind, c_map, c_storm, c_grid, c_eye;
};
layout(std430, set = 0, binding = 1) buffer CloudMassTracers { vec4 g_tr[]; };  // x, z, age (under 0: none), life
layout(std430, set = 0, binding = 2) buffer CloudMassCount { uint g_cnt[]; };
