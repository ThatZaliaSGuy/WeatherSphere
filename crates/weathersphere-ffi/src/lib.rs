// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.

//! A C interface over `weathersphere-core`, built as a static library. The header is `include/weathersphere.h`,
//! written by hand and kept in step with this file: every function and struct here is declared there, in the same
//! order, with the same layout.
//!
//! Rules at the boundary: plain `#[repr(C)]` structs and values; a null pointer is answered with a safe default; no
//! panic crosses into C (each entry point runs inside `catch_unwind` and answers its default if the core panics).

use std::ffi::c_char;
use std::panic::{AssertUnwindSafe, catch_unwind};

use weathersphere_core::WeatherState;

/// The core's version, NUL-terminated (kept in step with `weathersphere_core::VERSION` by a test).
static VERSION_C: &str = concat!(env!("CARGO_PKG_VERSION"), "\0");

/// The weather state, as C sees it (`WsWeatherState` in weathersphere.h).
#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct WsWeatherState {
    pub cloud_cover: f32,
    pub weather: f32,
    pub fog: f32,
    pub ground_fog: f32,
    pub wind: f32,
    pub cloud_height_m: f32,
}

impl From<WeatherState> for WsWeatherState {
    fn from(s: WeatherState) -> Self {
        Self {
            cloud_cover: s.cloud_cover,
            weather: s.weather,
            fog: s.fog,
            ground_fog: s.ground_fog,
            wind: s.wind,
            cloud_height_m: s.cloud_height_m,
        }
    }
}

impl From<WsWeatherState> for WeatherState {
    fn from(s: WsWeatherState) -> Self {
        Self {
            cloud_cover: s.cloud_cover,
            weather: s.weather,
            fog: s.fog,
            ground_fog: s.ground_fog,
            wind: s.wind,
            cloud_height_m: s.cloud_height_m,
        }
    }
}

/// Runs `f`, answering `fallback` if it panics, so no unwind crosses into C.
fn guarded<T>(fallback: T, f: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(f)).unwrap_or(fallback)
}

/// The core's version as a static NUL-terminated string ("0.1.0"). Never null; the caller does not free it.
#[unsafe(no_mangle)]
pub extern "C" fn ws_version() -> *const c_char {
    VERSION_C.as_ptr().cast()
}

/// The default weather state (a fair afternoon).
#[unsafe(no_mangle)]
pub extern "C" fn ws_weather_state_default() -> WsWeatherState {
    guarded(WsWeatherState::from(WeatherState::default()), || {
        WeatherState::default().into()
    })
}

/// The wind's speed in m/s for a state (`WeatherState::wind_speed_ms`). A null state answers the default state's.
///
/// # Safety
/// `state` is null or points to a valid `WsWeatherState`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ws_wind_speed_ms(state: *const WsWeatherState) -> f32 {
    // SAFETY: the caller promises `state` is null or valid for reads.
    let s: WeatherState = match unsafe { state.as_ref() } {
        Some(s) => (*s).into(),
        None => WeatherState::default(),
    };
    guarded(1.0, || s.wind_speed_ms())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CStr;

    #[test]
    fn version_matches_the_core() {
        // SAFETY: ws_version returns a static NUL-terminated string.
        let v = unsafe { CStr::from_ptr(ws_version()) };
        assert_eq!(v.to_str().unwrap(), weathersphere_core::VERSION);
    }

    #[test]
    fn wind_speed_through_the_boundary() {
        let mut s = ws_weather_state_default();
        assert_eq!(
            unsafe { ws_wind_speed_ms(&s) },
            WeatherState::default().wind_speed_ms()
        );
        s.wind = 1.0;
        assert_eq!(unsafe { ws_wind_speed_ms(&s) }, 20.0);
        assert_eq!(
            unsafe { ws_wind_speed_ms(std::ptr::null()) },
            WeatherState::default().wind_speed_ms()
        );
    }

    #[test]
    fn a_panic_answers_the_fallback() {
        assert_eq!(guarded(7, || panic!("caught at the boundary")), 7);
    }

    #[test]
    fn the_header_declares_every_entry_point() {
        let h = include_str!("../include/weathersphere.h");
        for name in [
            "ws_version",
            "ws_weather_state_default",
            "ws_wind_speed_ms",
            "WsWeatherState",
        ] {
            assert!(h.contains(name), "weathersphere.h lacks {name}");
        }
        for field in [
            "cloud_cover",
            "weather",
            "fog",
            "ground_fog",
            "wind",
            "cloud_height_m",
        ] {
            assert!(
                h.contains(&format!("float {field};")),
                "weathersphere.h lacks the field {field}"
            );
        }
    }
}
