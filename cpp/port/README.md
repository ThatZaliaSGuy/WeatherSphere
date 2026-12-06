# WeatherSphere: the game port's weather logic (C++)

WeatherSphere is Bryan J. Amrein's (ZALIAS™) weather, cloud, atmosphere and lighting work, licensed under MIT OR
Apache-2.0 (either, at your option); see `LICENSE-MIT`, `LICENSE-APACHE` and `NOTICE` at the root of this repository.
Everything in this folder is WeatherSphere throughout.

This is the C++ form these modules took in Battlefield 1943 Reborn (`bf/src/weathersphere/` there until 6 Dec 2026). They
stay C++ until the layout plan's step 5 ports them to the Rust core (`crates/weathersphere-core`), proven bit for bit
against these (the same mix, the same wire bytes); then this folder goes.

These files are portable: plain C++17 with only the standard library, no game, engine, renderer or SDK headers,
inputs and outputs as plain structs and values, no globals of their own. The game's files keep only thin calls:
they read the game, the settings and the renderer, fill the structs, call these, and apply the result. CMake:
`weathersphere::port` (an interface library: the sources are compiled into the program that links it, with its flags);
include them as `"port/<name>.h"`.

| File | What it does | Called from (in BF1943 Reborn) |
|---|---|---|
| `weather_mix.h`, `weather_mix.cpp` | The weather's sound mix: rain in three strengths, wind, the far rumble and each strike's thunder (sound, gain, delay, placement round four speakers), muffling under cover, the turn down while the game is loud, the loops' seamless ends, resampling to 48 kHz; also the storm's aim (the level's middle and reach, the groups of players the strikes go for) | `bf/src/weather_audio.cpp` (decoding with FFmpeg, threads, volumes, the renderer's view, rain and wind at the eye) |
| `weather_state_codec.h`, `weather_state_codec.cpp` | The weather state (`WeatherSettings`) and its wire encoding for the sync between a match's host and the players' games: a change asked for, the host's answer, both directions | `bf/src/world_sync.cpp`, `bf/src/world_sync.h` (a player's game) and `bf/src/gm_host.cpp` (a match's host) |
| `buffet_input.h`, `buffet_input.cpp` | Rough air in cloud on a pad's sticks: the wander and bumps added to both sticks, from the edge of the game's dead zone on a stick at rest | `bf/src/auto_join.cpp` (the pad hook) |

The wire encoding is byte for byte the one peers have used since 15 Nov 2026 (old and new games and hosts still
sync). The decisions behind the numbers are in BF1943 Reborn's `bf/third_party/native-x-renderer/docs/decisions.md`
(D185, D187, D207, D208, D212, D213, D224, D225, D254, D269, D286, D298, D299).
