# KNOWN ISSUES / TECHNICAL DEBT
1. Never run on a real device (Metal, touch, thermals, memory). IPAs are ~210 MB because every asset (incl. the previous game) is bundled.
2. Layering: `assets <-> render` include cycle; `physics`, `world`, `terrain`, `water`, `vegetation`, `animation` include `render/` headers. Engine does not include `editor/` or `platform/` (good).
3. Engine is C++17 with a dense one-statement-per-line style; GCC `-Wmisleading-indentation` is disabled for it. Not yet evaluated as C++20.
4. `Scene` is a node hierarchy and `World` a schema-component layer; there is no archetype/sparse-set ECS (E06 evaluates).
5. Only a Metal RHI backend exists; shaders exist only as .metal. No Vulkan/DX12 backend, no GLSL/HLSL.
6. C# scripting never compiled; iOS NativeAOT integration pending; game rules live in C++ because of it.
7. `World::worldMatrix()` still refreshes the whole scene per call (callers in per-frame loops were fixed to use cached accessors; `EditorCombat`/`EditorHud` per-foe calls not audited).
8. Material, normal-map and procedural-art quality of generated assets is unseen on device; arch galpon/ground/street dressing improvements were cancelled by the user and are NOT done.
9. `GameHudView`/`MaderoGameViewController` Swift at latest commit has not been compiled by CI yet (CI run for 4ee8122 was in progress when this was written).
10. Madero Express pause: `maderoFrame` abandons the shift when Play is paused (tiny fix requested by the iOS agent, not applied).
