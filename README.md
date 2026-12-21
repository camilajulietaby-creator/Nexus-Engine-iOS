# NEXUS ENGINE
> Motor gráfico 3D propio en C++ y C# para iOS, basado en Metal. (descripción original del repositorio)

**Stage 11 (iOS / Xcode / CI / IPA)**: docs/XCODE.md, docs/GITHUB_ACTIONS.md, docs/IPA_AND_SIDEINSTALLER.md, docs/IOS_BUILD.md. The IPA is built unsigned by `.github/workflows/ios-ipa.yml` and installed with SideInstaller (Custom .ipa). **CI builds the `NexusEngine` iOS app (Release, arm64, unsigned) on GitHub macOS runners, and as of 2026-12-21 it was installed via SideInstaller and launched on a real iPhone for the first time — it ran (demo scene + touch fly-cam worked).** `NexusEditor` still fails to build in CI (unrelated `brew install xcodegen` runner issue, not a code problem) and remains unverified on-device. C# scripts do not run on iOS yet.

3D engine for iPhone. C++17 core, Metal renderer, C# scripting (Stage 8: engine side done, C# never compiled here). Inspired by UE5 capabilities, independent code.
**Status: Stages 1-4 incl. 3.2 (lighting, shadows, HDR, post-processing), Stage 5 (3D editor), Stage 6 (3D physics and collisions) Stage 7 (3D / skeletal animation) Stage 8 (C# scripting integration: engine side, editor and tests; the C# code itself is uncompiled) Stage 9.1 (3D navigation + 3D audio) Stage 9.2 (particles: CPU simulation + GPU-instanced drawing; chunked LOD terrain with editor tools) and Stage 9.3 (vegetation with GPU instancing through the existing batcher; CPU-animated water with baked depth / foam; the rest of Stage 9 is NOT done: weather / environment, GPU compute particles, terrain physics colliders, Metal water shader, vertex-shader wind). Not yet a complete engine. The iOS editor UI and everything iPhone/ARM64/Metal are written but unverified (no Mac available).**
Stage 10 (optimization, LOD, visibility, memory, profiles, benchmarks): docs/PERFORMANCE.md. See docs/ANIMATION.md (skeletons, skinning, animation, controller), docs/PHYSICS.md (physics and collisions), docs/EDITOR.md (editor), docs/SCENE_FORMAT.md (scene/material file format), docs/ROADMAP.md, docs/RENDERING.md, docs/ASSETS.md, docs/MATERIALS.md and THIRD_PARTY.md (dependencies and licenses).
GPU tests on a Mac: `cmake -S . -B build -DNX_BUILD_METAL_TESTS=ON && cmake --build build && ctest --test-dir build -R metal`.

Build & test on host: `cmake -S . -B build && cmake --build build && ctest --test-dir build`
iOS app: see docs/IOS_BUILD.md (CI job `ios-app` produces an unsigned IPA).
Regenerate test fixtures / sample assets: `python3 tools/gen_assets.py` (images, textures) and `python3 tools/gen_models.py`
(glTF/GLB/OBJ fixtures, assets/models/showcase.glb); both need numpy + Pillow.

Load a model (C++):
```cpp
nx::AssetManager assets(renderer);                       // owns a background loader thread
nx::ModelHandle h = assets.loadModelAsync("assets/models/showcase.glb");
// every frame: assets.update();   once assets.state(h) == nx::AssetState::Ready:
nx::ModelInstance inst = assets.instantiate(h, scene);  // entities per node, drawables per submesh
```

Editor (Stage 5): headless core in `editor/` (library `nexus_editor`, tested on Linux), iOS UI in `platform/ios/Editor` (target `NexusEditor`, UNVERIFIED).
```cpp
nx::World world(scene, renderer, assets); nx::editor::Editor ed(world);
ed.openProject("MyProject"); ed.perform("create.cube"); ed.onTap(px, py); ed.frame(dt);   // UI reads ed.panel("inspector") JSON
```

Physics (Stage 6, `engine/physics/`, docs/PHYSICS.md): add `Rigidbody` / `Collider` components to objects, then simulate the scene.
```cpp
world.addComponent(id, "Collider"); world.addComponent(id, "Rigidbody");            // or ed.perform("create.physicsCube")
nx::phys::ScenePhysics sim(world); sim.start();                                       // builds bodies from the components
sim.setHandler(id, [](const nx::phys::ObjectEvent& e){ /* OnCollisionEnter / OnTriggerEnter ... */ });
// every frame: sim.update(frameDt);   fixed timestep + interpolated poses are written back into the World
sim.addForce(id, {0, 5, 0}, nx::phys::ForceMode::Impulse);
```
In the editor: `ed.perform("play.start")` simulates the real scene, `play.stop` restores it exactly.

Animation (Stage 7, `engine/animation/`, docs/ANIMATION.md): add an `Animator` component to an object with a glTF `Model` that has a skin / animations.
```cpp
world.addComponent(id, "Animator");                      // or ed.perform("anim.testCharacter") for a procedural test character
nx::anim::AnimationSystem anim(world); anim.bindPhysics(&sim);            // sim optional: character root motion
// every frame: anim.update(dt, &camera); sim.update(dt); world.sync(); render
anim.animator(id)->setFloat("Speed", 3.f); anim.animator(id)->setTrigger("Attack");
```
Metal GPU skinning is written but **unverified** (no Mac); the CPU skinning fallback and everything else is tested on the host.

C# scripting (Stage 8, `engine/scripting/`, docs/SCRIPTING.md): game logic in C# attached to objects through the `Scripts` component; the engine talks to a managed runtime through a flat C ABI.
```cpp
nx::ScriptSystem scripts(world, &input);
scripts.attach(nx::makeEntryRuntime(nx_managed_entry, nx::ScriptSystem::hostApi()));   // iOS NativeAOT static library; desktop: makeDynLibRuntime / makeHostfxrRuntime
scripts.loadAssembly("static");                                   // or Scripts/bin/Release/net8.0/Game.dll on desktop
scripts.bindPhysics(&sim); scripts.bindAnimation(&anim); scripts.start();
// every frame: input.beginFrame(); scripts.update(dt); anim.update(dt); sim.update(dt); scripts.endFrame(); world.sync();
```
```csharp
public class Rotator : NexusBehaviour { public float speed = 90f; public override void OnUpdate() => transform.Rotate(0, speed * Time.deltaTime, 0); }
```
**The C# sources in `scripting/csharp/` have never been compiled or run (no .NET in the development sandbox); the engine side is tested against a native C++ stand-in for the runtime.** Nothing was built or run on iPhone.

Navigation (Stage 9.1, `engine/navigation/`, docs/NAVIGATION.md) and 3D audio (`engine/audio/`, docs/AUDIO.md): add `NavAgent` / `AudioSource` components in the Inspector, or drive them from C# (`Navigation`, `Audio`) / C++ (`NavSystem`, `AudioSystem`).
