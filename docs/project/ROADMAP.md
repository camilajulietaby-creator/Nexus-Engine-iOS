# PROJECT ROADMAP (project level; the engine stage table is docs/ROADMAP.md)
Phases follow the Technical Director brief. Status = honest.
| Phase | Goal | Exit criterion (must be executed, not claimed) | Status |
|---|---|---|---|
| 1 Inspect | repo, tools, dependencies | PROJECT_STATUS / BUILD_STATUS written from executed commands | DONE |
| 2 Architecture | ARCHITECTURE, dependency graph, ownership, roadmap | docs + layer check script in ctest | IN PROGRESS (E01) |
| 3 Foundation | reproducible builds, C++20 evaluation, event system, input abstraction, test infra | clean build g++ + clang (+C++20 if it passes), sanitizers green | WAVE 1 |
| 4 Real 3D pipeline | Vulkan RHI backend + GLSL/SPIR-V shaders running a PBR scene headless on lavapipe, image-diffed vs a reference | render test passes in ctest | WAVE 1 (E03,E05) -> WAVE 2 (E04) |
| 5 Scene/assets/input/physics/animation | true ECS, asset cooker, input mapping, physics perf | tests + benchmarks with measured numbers | WAVE 1 |
| 6 Editor | desktop editor on public engine API | editor runs on Linux (xvfb) + iOS app builds | WAVE 2 (E09) |
| 7 Game | Madero Royale playable offline vs bots | `royale_*` tests, bot-only full match headless simulation | WAVE 1 (G*) |
| 8 Platforms | Android (NDK/Gradle CI), iOS (device test by user), Windows/macOS/Linux desktop layer | each platform has a build that was executed in CI; no claim without it | WAVE 2 (P01,P02) |
| 9 Optimize/validate | perf budgets, fuzz, security, regression | reports in TEST_REPORTS | continuous (Q01,Q02) |
Waves exist because the sandbox has 4 shared cores. Wave 2 starts after wave 1 is integrated and the full test suite is green.
