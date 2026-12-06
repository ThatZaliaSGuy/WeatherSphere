# WeatherSphere

Weather, clouds, atmosphere and lighting for real-time games, by Bryan J. Amrein (ZALIAS™): the sky and its
tables, volumetric clouds, fog and ground fog, rain, snow, lightning and wind, with their sounds and sync.

Engine-agnostic by design:

- `crates/weathersphere-core` - the shared core in Rust (std and serde only): weather state and presets, storm, wind,
  rain and snow maths, sky tables, lightning, noise, sync encoding, the sound mix.
- `crates/weathersphere-ffi` - a C interface over the core, for C and C++ engines.
- `spec/` - the constants, settings and presets, defined once; generated into each language and shader.
- `shaders/lib` - the shader maths as pure GLSL functions; `shaders/vulkan` and `shaders/godot` are per-engine entries.
- `backends/` - one per engine (Diligent first; Godot next).

First used in Battlefield 1943 Reborn and Project Beachhead. Being set up: see the layout plan for the steps.

## Licence

Licensed under either of

- MIT License ([LICENSE-MIT](LICENSE-MIT))
- Apache License, Version 2.0 ([LICENSE-APACHE](LICENSE-APACHE))

at your option. Keep the [NOTICE](NOTICE) file with any copy.

Unless you explicitly state otherwise, any contribution you intentionally submit for inclusion in WeatherSphere, as
defined in the Apache-2.0 licence, shall be dual licensed as above, without any additional terms or conditions.
