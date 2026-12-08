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

pub mod buffet;
pub mod codec;
pub mod mix;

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
pub(crate) fn guarded<T>(fallback: T, f: impl FnOnce() -> T) -> T {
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
    fn the_structs_have_the_headers_sizes() {
        use std::mem::{align_of, size_of};
        // The same sizes are asserted in weathersphere.h (WS_STATIC_ASSERT) and the shot's every offset in
        // cpp/port/weather_mix.cpp.
        assert_eq!(size_of::<buffet::WsSticks>(), 8);
        assert_eq!(size_of::<codec::WsWeatherSettings>(), 56);
        assert_eq!(size_of::<codec::WsWorldAnswer>(), 96);
        assert_eq!(size_of::<codec::WsHostChange>(), 104);
        assert_eq!(size_of::<codec::WsHostWorld>(), 128);
        assert_eq!(size_of::<mix::WsLoop>(), 32);
        assert_eq!(size_of::<mix::WsShot>(), 72);
        assert_eq!(size_of::<mix::WsMixerState>(), 256);
        assert_eq!(size_of::<mix::WsListener>(), 40);
        assert_eq!(size_of::<mix::WsLoopInputs>(), 44);
        assert_eq!(size_of::<mix::WsStrikeSound>(), 88);
        assert_eq!(size_of::<mix::WsWave>(), 16);
        assert_eq!(align_of::<mix::WsShot>(), 8);
        assert_eq!(std::mem::offset_of!(mix::WsShot, pan), 44);
        assert_eq!(
            std::mem::offset_of!(codec::WsWorldAnswer, cloud_seconds),
            64
        );
        assert_eq!(std::mem::offset_of!(codec::WsHostWorld, seconds_left), 120);
    }

    #[test]
    fn the_codec_through_the_boundary() {
        let s = codec::ws_weather_settings_default();
        let mut b = [0u8; 47];
        assert_eq!(unsafe { codec::ws_encode_change(&s, b.as_mut_ptr()) }, 47);
        let mut c = codec::ws_host_change_default();
        assert_eq!(
            unsafe { codec::ws_decode_change(b.as_ptr(), b.len(), 0, &mut c) },
            47
        );
        assert_eq!(c.hour, 16.0);
        assert_eq!(
            unsafe { codec::ws_decode_change(b.as_ptr(), b.len(), 0, std::ptr::null_mut()) },
            usize::MAX
        );
        let mut a = codec::ws_world_answer_default();
        assert!(!unsafe { codec::ws_decode_world_answer(b.as_ptr(), 47, &mut a) });
        assert!(!unsafe { codec::ws_decode_world_answer(std::ptr::null(), 99, &mut a) });
    }

    #[test]
    fn the_mix_through_the_boundary() {
        let mut m = mix::ws_mixer_state_default();
        m.volume_target = 1.0;
        let rain: Vec<i16> = (0..2000).map(|i| (i * 7 % 500) as i16).collect();
        let wave = mix::WsWave {
            lr: rain.as_ptr(),
            len: rain.len(),
        };
        let mut waves = [std::ptr::null::<mix::WsWave>(); 9];
        waves[0] = &wave;
        let mut shots = [mix::ws_shot_default(); 2];
        shots[0].sound = 3; // not decoded: dropped
        shots[1].sound = 0;
        shots[1].wait = 100_000;
        let mut count = 2usize;
        let mut add = [[0.0f32; 256]; 6];
        let n = unsafe {
            mix::ws_mix(
                &mut m,
                shots.as_mut_ptr(),
                &mut count,
                waves.as_ptr(),
                std::ptr::null(),
                -30.0,
                256,
                add.as_mut_ptr(),
            )
        };
        assert_eq!((n, count), (256, 1));
        assert_eq!(shots[0].wait, 100_000 - 256);
        assert!(
            unsafe {
                mix::ws_mix(
                    std::ptr::null_mut(),
                    std::ptr::null_mut(),
                    std::ptr::null_mut(),
                    waves.as_ptr(),
                    std::ptr::null(),
                    0.0,
                    256,
                    add.as_mut_ptr(),
                )
            } == 0
        );
        let name = unsafe { std::ffi::CStr::from_ptr(mix::ws_mix_sound_file(8)) };
        assert_eq!(
            name.to_str().unwrap(),
            weathersphere_core::mix::SOUND_FILES[8]
        );
        assert!(mix::ws_mix_sound_file(9).is_null());
        for k in 0..9 {
            let c = unsafe { std::ffi::CStr::from_ptr(mix::ws_mix_sound_file(k)) };
            assert_eq!(
                c.to_str().unwrap(),
                weathersphere_core::mix::SOUND_FILES[k as usize]
            );
        }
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
            // the sound mix
            "WsWave",
            "WsLoop",
            "WsShot",
            "WsMixerState",
            "WsListener",
            "WsLoopInputs",
            "WsStrikeSound",
            "ws_mix_sound_file",
            "ws_mixer_state_default",
            "ws_shot_default",
            "ws_loop_inputs_default",
            "ws_mix_resampled_frames",
            "ws_mix_resample",
            "ws_mix_make_loop",
            "ws_mix_quad_pan",
            "ws_mix_smooth",
            "ws_mix(",
            "ws_mix_fold_to_stereo",
            "ws_mix_write_wav",
            "ws_mix_loop_targets",
            "ws_mix_strike_shot",
            "ws_mix_map_area",
            "ws_mix_player_groups",
            // the sync encoding
            "WsWeatherSettings",
            "WsWorldAnswer",
            "WsHostChange",
            "WsHostWorld",
            "ws_weather_settings_default",
            "ws_world_answer_default",
            "ws_host_change_default",
            "ws_host_world_default",
            "ws_put_f32",
            "ws_put_f64",
            "ws_get_f32",
            "ws_get_f64",
            "ws_encode_change",
            "ws_decode_world_answer",
            "ws_decode_change",
            "ws_answer_flags",
            "ws_encode_answer_body",
            // the buffeting
            "WsSticks",
            "ws_buffet_sticks",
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
