# TECHNICAL DECISIONS
| # | Decision | Why | Revisit when |
|---|---|---|---|
| D1 | KEEP the existing engine; do not rewrite from scratch | 24 passing test suites, RHI already separates the renderer from Metal | a measured blocker appears |
| D2 | Evaluate C++20 per module with real builds (g++ and clang) behind a CMake option; do not flip the whole repo blindly | the engine was written for C++17; compilers accept C++20 but engine code was never built with it | E02 report |
| D3 | Graphics: Metal (Apple, exists), Vulkan (Android + Linux + Windows, to build and TEST headless on llvmpipe), DirectX 12 only after Vulkan on Windows is proven; DX12 cannot be built or run in this sandbox | do not force every API on every platform; never claim what cannot be executed | Windows CI exists |
| D4 | Shaders: GLSL -> SPIR-V (glslang) is the portable source for Vulkan; SPIRV-Cross can emit MSL/HLSL for evaluation; the existing hand-written .metal files stay until parity is demonstrated | lets one shader set be validated on Linux | E05 report |
| D5 | Game rules in C++ (editor-hosted, deterministic, headless-testable) | C# does not run on iOS yet | NativeAOT verified on device |
| D6 | Offline games vs bots; no networking | no netcode/servers exist; cannot be verified here | user asks for online play |
| D7 | Original IP only: no Free Fire / Garena names, characters, art | legal | - |
| D8 | Parallel work uses git worktrees, one owner per path, contract header for cross-module calls (`editor/RoyaleTypes.h`) | prevents conflicting changes between agents | - |
| D9 | Management docs live in `docs/project/`; `docs/ROADMAP.md` (engine stages) is never overwritten | do not overwrite existing files without inspection | - |
