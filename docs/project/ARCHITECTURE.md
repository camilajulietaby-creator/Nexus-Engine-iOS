# ARCHITECTURE (as inspected; E01 deepens and keeps it in sync)
Layers (lower never includes higher; checked by `tools/arch/check_layers.py` once E01 delivers it):
```
platform/{ios,android,macos}   native apps, Metal/Vulkan devices, windowing, audio backends, packaging
editor/                         headless editor core (actions, panels as JSON, undo, play mode, game modules Madero*/Royale*)
scripting/                      C# library (uncompiled) + engine/scripting C ABI
engine/*                        the engine (below)
tools/, tests/                  generators, benchmarks, test suites
```
## Engine modules (engine/) and measured include dependencies
| Module | Purpose | Includes (measured) |
|---|---|---|
| core | math, SIMD, arena/pool, jobs, profiler, log, json, input snapshot, memory budget | - |
| rhi | `IRenderDevice` interface (Metal backend in platform/ios/App/MetalDevice.mm, mock in tests) | - |
| scene | node hierarchy, generational handles | core |
| assets | Mesh/OBJ/glTF/images/textures/AssetManager | core, render, rhi (**cycle with render**) |
| render | Renderer (shadows, HDR, post, probes, LOD, visibility, instancing, particles draw) | assets, core, rhi, scene |
| world | persistent ids, components, schema registry, scene files | assets, core, render |
| physics | rigid bodies, colliders, GJK/SAT, character controller, C API | assets, core, render, world |
| animation | skeletons, clips, controller, blend trees, skinning | assets, core, physics, render, world |
| navigation, audio, particles, terrain, vegetation, water, environment | gameplay systems | see `tools/arch` output |
| scripting | runtime-agnostic C ABI + ScriptSystem | many |
| modeling | procedural modeler | assets |
## Graphics abstraction
`rhi::IRenderDevice` (116 lines): buffers, textures, samplers, pipelines by shader function NAME, render/compute passes, frames in flight. Shaders are referenced by name (`vs_main`, `fs_opaque`, ...). Only Metal implements it. A Vulkan backend needs: SPIR-V modules per function name, descriptor/push-constant mapping equal to the slots in `engine/render/GpuTypes.h`, render-pass/dynamic-rendering handling, sync for N frames in flight.
## Scene/ECS
`Scene` = transform hierarchy; `World` = objects with schema components (JSON-like properties); systems iterate objects. No archetype ECS (see E06).
## Game layer
Games are editor "templates + modules" (`editor/EditorMadero*.cpp`, `editor/EditorRoyale*.cpp`) that drive the public engine API and editor actions. The engine does not know about any game.
## Known layering problems
See KNOWN_ISSUES.md #2. Fixing them is E01's roadmap, not a prerequisite for anything else.
