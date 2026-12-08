// SPDX-License-Identifier: MIT OR Apache-2.0
// WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.

//! WeatherSphere's engine-agnostic core: the weather state and what is derived from it. Standard library and serde
//! only: no engine, no GPU API, no globals.
//!
//! Its modules:
//! - [`mix`]: the weather's sound mix (rain, wind, thunder placed round four speakers, muffling, the turn down while
//!   the game is loud), what each loop and strike plays, and the storm's aim;
//! - [`codec`]: the weather state's wire encoding for the sync between a match's host and the players' games;
//! - [`buffet`]: rough air in cloud on a pad's sticks;
//! - [`blocks`]: the renderer's constant blocks (generated from `spec/blocks`).
//!
//! `mix`, `codec` and `buffet` were the game port's C++ (`cpp/port`) until the layout plan's step 5, and give the same
//! samples, bytes and sticks bit for bit (an old-against-new harness over millions of inputs); the renderer's CPU
//! maths follow in step 6.

use serde::{Deserialize, Serialize};

pub mod blocks;
pub mod buffet;
pub mod codec;
mod cpp;
pub mod mix;

/// The core's version (the crate's, from Cargo.toml).
pub const VERSION: &str = env!("CARGO_PKG_VERSION");

/// The weather state: the physical quantities everything else is derived from. Each is 0 to 1 unless its doc says
/// otherwise. The defaults are a fair afternoon, the same as the game port's `WeatherSettings`.
#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct WeatherState {
    /// The cloud cover.
    pub cloud_cover: f32,
    /// 0 fair to 1 a storm.
    pub weather: f32,
    /// The distance fog.
    pub fog: f32,
    /// The ground fog.
    pub ground_fog: f32,
    /// 0 calm to 1 a gale.
    pub wind: f32,
    /// The cloud base over the sea, metres.
    pub cloud_height_m: f32,
}

impl Default for WeatherState {
    fn default() -> Self {
        Self {
            cloud_cover: 0.35,
            weather: 0.0,
            fog: 0.0,
            ground_fog: 0.0,
            wind: 0.3,
            cloud_height_m: 250.0,
        }
    }
}

impl WeatherState {
    /// The wind's speed in m/s from its 0 to 1 setting: 1 m/s calm to 20 m/s a gale (a breeze at 30% about 7).
    /// A setting that is not finite counts as calm; outside 0 to 1 it is clamped. The same as the renderer's
    /// `wind_b.z` (native-x-renderer sky.cpp, `Sky::Fill`), operation for operation.
    pub fn wind_speed_ms(&self) -> f32 {
        let wind = if self.wind.is_finite() {
            self.wind.clamp(0.0, 1.0)
        } else {
            0.0
        };
        1.0 + 19.0 * wind
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wind_speed_follows_the_setting() {
        let mut s = WeatherState::default();
        assert_eq!(s.wind_speed_ms(), 1.0 + 19.0 * 0.3_f32);
        s.wind = 0.0;
        assert_eq!(s.wind_speed_ms(), 1.0);
        s.wind = 1.0;
        assert_eq!(s.wind_speed_ms(), 20.0);
    }

    #[test]
    fn wind_speed_guards_bad_settings() {
        let at = |wind| {
            WeatherState {
                wind,
                ..WeatherState::default()
            }
            .wind_speed_ms()
        };
        assert_eq!(at(f32::NAN), 1.0);
        assert_eq!(at(f32::INFINITY), 1.0);
        assert_eq!(at(-2.0), 1.0);
        assert_eq!(at(5.0), 20.0);
    }

    #[test]
    fn version_is_the_crates() {
        assert_eq!(VERSION, "0.1.0");
    }
}
