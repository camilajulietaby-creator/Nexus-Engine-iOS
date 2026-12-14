# PROJECT STATUS
Last updated by the Technical Director (lead). Only facts that were executed/observed are stated as verified; everything else is marked UNVERIFIED.

## Products
1. **Nexus Engine** (existing, C++17, Metal-first, RHI) - repo `camilajulietaby-creator/Nexus-Engine-iOS`, branch `claude/puerto-madero-179722878417271` (derived from `stage-11-ios`; `main` only holds a README).
2. **Game** - two prototypes built on the engine: *Madero Express* (courier game, Puerto Madero) and *Madero Royale* (offline battle royale vs bots, original game inspired by the genre; contract in `editor/RoyaleTypes.h`, still stubs).

## Verified (executed in this environment, Ubuntu 24.04, g++ 13.3, clang 18.1, CMake 3.28)
- Host build of `nexus_core` + `nexus_editor` + all test targets, Release: OK (g++).
- `ctest` 26 suites pass (core, render, materials, models, lighting, world, physics, scene_physics, animation, animation_system, player, scripting (native stand-in), navigation, audio, particles, terrain, vegetation, water, environment, governor, perf, visibility, lod, memory, modeling, madero). `editor_tests` passes separately (7 min 18 s).
- GitHub CI on commit 2351d09: `ios-app` (NexusEngine + NexusEditor, Release, arm64, unsigned) green, `core-tests` Ubuntu + macOS green, unsigned IPAs produced (~210 MB each). `metal-tests` (GPU) skipped.
- Vulkan 1.4 software device (llvmpipe) + glslang + spirv-val + spirv-cross are installed in this sandbox: a Vulkan backend CAN be executed and tested headless on Linux.

## NOT verified
- Nothing has ever run on a physical iPhone/iPad (Metal backend, shaders, touch, memory). Visual quality is unknown.
- Android: Vulkan bring-up only (stage A1, clear colour) in repo `nexus-engine-android`; no RHI Vulkan backend, no GLSL/SPIR-V shaders.
- Windows / macOS / Linux desktop apps: no platform layer exists; DirectX 12 backend does not exist; cannot be built or run in this sandbox (no Windows, no Xcode, no Android NDK).
- C# scripting: never compiled (.NET SDK absent), not runnable on iOS yet. All game rules are in C++.
- Audio quality (never heard), Metal shader output, network play (none).

## Game state
- Madero Express: rules, economy, HUD data, ambient, map (618 objects), 39 procedural models, 23 synthesized sounds, iOS game mode (Swift, UNVERIFIED compile at latest commit). Tests: `madero_tests` pass.
- Madero Royale: only the shared contract + stubs exist (`RoyaleTypes.h`, 15 stub modules, 15 test stubs). Nothing playable.
