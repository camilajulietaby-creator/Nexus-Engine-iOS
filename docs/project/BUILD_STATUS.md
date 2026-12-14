# BUILD STATUS (only executed builds are listed)
| Target | Toolchain | Result | Evidence |
|---|---|---|---|
| Linux host core+editor+tests, Release, C++17 | g++ 13.3 / cmake 3.28 | PASS | local build + ctest 26/26 (+editor_tests 7 min) |
| C++20 | g++ 13 / clang 18 trivial TU | compilers accept -std=c++20 | trivial check only; the engine itself was NOT built as C++20 (task E02) |
| iOS app NexusEngine / NexusEditor arm64 unsigned | Xcode on GitHub macos-15-intel | PASS on 2351d09 | GitHub Actions run 49238247864 |
| macOS host tests | GitHub macos-15-intel | PASS on 2351d09 | run 49238247874 |
| Metal GPU tests | - | SKIPPED in CI | never executed |
| Vulkan on Linux (llvmpipe) | glslang 15.1, spirv-val, vulkaninfo 1.4.318 | tools work; NO engine backend yet | vulkaninfo summary |
| Android | NDK absent here; Gradle present | not built here; repo `nexus-engine-android` only has CI for stage A1 | UNVERIFIED |
| Windows (MSVC, DX12 or Vulkan) | none available | NOT BUILT | - |
| macOS desktop app | no Xcode here | NOT BUILT (only host tests in CI) | - |
## Sandbox
4 cores, 15 GB RAM, no GPU (software Vulkan only), no .NET, no Swift, no Xcode, no Android SDK/NDK. Network: GitHub + package mirrors (apt works after `apt-get update`).
