# SPDX-License-Identifier: MIT OR Apache-2.0
# WeatherSphere - Copyright (c) 2026 Bryan J. Amrein (ZALIAS™). See LICENSE-MIT, LICENSE-APACHE and NOTICE.
#
# WeatherSphere for C and C++ programs built with CMake (add_subdirectory). Two targets:
#
#   weathersphere::ffi   the Rust core's C interface (crates/weathersphere-ffi, a static library built by cargo) with
#                        its header weathersphere.h and the system libraries Rust's standard library needs.
#   weathersphere::port  the game port's C++ modules (cpp/port: the sound mix, the weather state's sync encoding, the
#                        buffeting's stick nudge), included as "port/<name>.h". C++17, standard library only; compiled
#                        into the program that links it, with its flags.
# and one function:
#   weathersphere_embed_glsl(<target> ...)  the GLSL of shaders/ as a header of raw strings for <target>, written at
#                        build time (cmake/WeatherSphereGlsl.cmake).
#
# Needs cargo (rustup's stable toolchain; rust-version in Cargo.toml) on the build machine. Nothing is downloaded but
# the crates.io dependencies cargo fetches (Cargo.lock, --locked). cargo runs on every build of the target; it relinks
# nothing when no Rust source changed (the library's time stays the same).
#
# Options (cache):
#   WEATHERSPHERE_CARGO        the cargo program (default: found on PATH or in ~/.cargo/bin)
#   WEATHERSPHERE_RUST_TARGET  a Rust target triple to build for (default: the host's), e.g. aarch64-pc-windows-msvc
#   WEATHERSPHERE_CARGO_DIR    cargo's target folder (default: <this build folder>/cargo)
cmake_minimum_required(VERSION 3.25)
project(WeatherSphere LANGUAGES C CXX)

# ---- the Rust core, through its C interface

find_program(WEATHERSPHERE_CARGO cargo
             HINTS "$ENV{CARGO_HOME}/bin" "$ENV{USERPROFILE}/.cargo/bin" "$ENV{HOME}/.cargo/bin"
             DOC "cargo, to build WeatherSphere's Rust core")
if(NOT WEATHERSPHERE_CARGO)
    message(FATAL_ERROR "WeatherSphere: cargo was not found. Install Rust (https://rustup.rs, the stable toolchain) "
                        "or set WEATHERSPHERE_CARGO to cargo's path.")
endif()
set(WEATHERSPHERE_RUST_TARGET "" CACHE STRING "Rust target triple for WeatherSphere's core (empty: the host's)")
set(WEATHERSPHERE_CARGO_DIR "${CMAKE_CURRENT_BINARY_DIR}/cargo" CACHE PATH "cargo's target folder for WeatherSphere")

# Windows with the MSVC ABI (MSVC, clang-cl, or clang targeting MSVC) or not.
if(WIN32 AND (MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC" OR CMAKE_C_SIMULATE_ID STREQUAL "MSVC"))
    set(_ws_msvc_abi TRUE)
else()
    set(_ws_msvc_abi FALSE)
endif()

set(_ws_cargo_args build --release --locked -p weathersphere-ffi
    --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml" --target-dir "${WEATHERSPHERE_CARGO_DIR}")
set(_ws_out "${WEATHERSPHERE_CARGO_DIR}")
if(WEATHERSPHERE_RUST_TARGET)
    list(APPEND _ws_cargo_args --target "${WEATHERSPHERE_RUST_TARGET}")
    string(APPEND _ws_out "/${WEATHERSPHERE_RUST_TARGET}")
endif()
string(APPEND _ws_out "/release")
if(_ws_msvc_abi)
    set(_ws_lib "${_ws_out}/weathersphere_ffi.lib")
else()
    set(_ws_lib "${_ws_out}/libweathersphere_ffi.a")
endif()

# The C runtime. Rust builds against the release DLL runtime (msvcrt, /MD) by default, as CMake's default for the
# non-debug configurations does. A static runtime (/MT, CMAKE_MSVC_RUNTIME_LIBRARY without "DLL") builds Rust with
# crt-static to match. A debug runtime (/MDd, /MTd) keeps Rust on the release one: its default library is dropped so
# the program links one runtime only.
set(_ws_env "")
set(_ws_runtime "${CMAKE_MSVC_RUNTIME_LIBRARY}")
if(_ws_runtime STREQUAL "")
    set(_ws_runtime "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
endif()
if(_ws_msvc_abi AND NOT _ws_runtime MATCHES "DLL")
    list(APPEND _ws_env "RUSTFLAGS=-C target-feature=+crt-static")
endif()

add_custom_target(weathersphere_cargo
    COMMAND ${CMAKE_COMMAND} -E env ${_ws_env} "${WEATHERSPHERE_CARGO}" ${_ws_cargo_args}
    BYPRODUCTS "${_ws_lib}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "WeatherSphere: cargo build --release (crates/weathersphere-ffi)"
    USES_TERMINAL
    VERBATIM)

add_library(weathersphere_ffi INTERFACE)
add_library(weathersphere::ffi ALIAS weathersphere_ffi)
add_dependencies(weathersphere_ffi weathersphere_cargo)
target_include_directories(weathersphere_ffi INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/crates/weathersphere-ffi/include")
target_link_libraries(weathersphere_ffi INTERFACE "${_ws_lib}")
# What Rust's standard library needs from the system (`cargo rustc -- --print native-static-libs`, with a little room).
if(WIN32)
    target_link_libraries(weathersphere_ffi INTERFACE kernel32 advapi32 ntdll userenv ws2_32 bcrypt dbghelp)
    if(_ws_msvc_abi AND _ws_runtime MATCHES "Debug")
        if(_ws_runtime MATCHES "DLL")
            target_link_options(weathersphere_ffi INTERFACE "$<$<CONFIG:Debug>:LINKER:/NODEFAULTLIB:msvcrt.lib>")
        else()
            target_link_options(weathersphere_ffi INTERFACE "$<$<CONFIG:Debug>:LINKER:/NODEFAULTLIB:libcmt.lib>")
        endif()
    endif()
elseif(APPLE)
    target_link_libraries(weathersphere_ffi INTERFACE "-framework CoreFoundation" m)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(weathersphere_ffi INTERFACE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# ---- the game port's C++ modules (until the layout plan's step 5 ports them to the Rust core)

# An interface library: its sources are compiled into each program that links it, with that program's own flags (so
# the game builds them exactly as it did when they were its own files).
add_library(weathersphere_port INTERFACE)
add_library(weathersphere::port ALIAS weathersphere_port)
target_sources(weathersphere_port INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/port/buffet_input.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/port/weather_mix.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/port/weather_state_codec.cpp")
target_include_directories(weathersphere_port INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/cpp")
target_compile_features(weathersphere_port INTERFACE cxx_std_17)

# ---- the shaders (shaders/: lib/ the functions, vulkan/ BF1943's entries; manifest.txt), embedded at build time

# weathersphere_embed_glsl(<target> ...): a header of the GLSL as raw strings for <target> (cmake/WeatherSphereGlsl.cmake
# says how; the licence headers never reach the program's shaders).
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/WeatherSphereGlsl.cmake")

# ---- standalone: a C program over the C interface (ctest)

if(PROJECT_IS_TOP_LEVEL)
    enable_testing()
    add_executable(weathersphere_ffi_smoke tests/ffi_smoke.c)
    target_link_libraries(weathersphere_ffi_smoke PRIVATE weathersphere::ffi)
    add_test(NAME ffi_smoke COMMAND weathersphere_ffi_smoke)
endif()
