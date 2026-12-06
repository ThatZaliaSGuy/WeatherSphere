/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE. */
/*
 * The C interface of WeatherSphere's core (crates/weathersphere-ffi, a static library). Written by hand and kept in
 * step with crates/weathersphere-ffi/src/lib.rs (a test there checks that every name is declared here).
 *
 * Linking: the static library (weathersphere_ffi.lib on Windows, libweathersphere_ffi.a elsewhere) and the system
 * libraries Rust's standard library needs (Windows: ws2_32, userenv, ntdll, bcrypt, advapi32, kernel32; Linux:
 * pthread, dl, m, and gcc_s or unwind). No call unwinds into C: a panic in the core answers a safe default.
 */
#ifndef WEATHERSPHERE_H
#define WEATHERSPHERE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The weather state. Each value is 0 to 1 unless said otherwise. */
typedef struct WsWeatherState {
  float cloud_cover;    /* the cloud cover */
  float weather;        /* 0 fair to 1 a storm */
  float fog;            /* the distance fog */
  float ground_fog;     /* the ground fog */
  float wind;           /* 0 calm to 1 a gale */
  float cloud_height_m; /* the cloud base over the sea, metres */
} WsWeatherState;

/* The core's version, e.g. "0.1.0": a static string, never null, not to be freed. */
const char* ws_version(void);

/* The default weather state (a fair afternoon: cover 0.35, wind 0.3, cloud base 250 m). */
WsWeatherState ws_weather_state_default(void);

/* The wind's speed in m/s: 1 calm to 20 a gale; a setting not finite counts as calm. A null state: the default's. */
float ws_wind_speed_ms(const WsWeatherState* state);

#ifdef __cplusplus
}
#endif

#endif /* WEATHERSPHERE_H */
