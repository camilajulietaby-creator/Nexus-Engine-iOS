# iOS build and IPA
See docs/XCODE.md (project), docs/GITHUB_ACTIONS.md (CI) and docs/IPA_AND_SIDEINSTALLER.md (IPA, signing, SideInstaller).
Requirements: macOS 14+ with Xcode 15+ (a macOS GitHub runner has it), XcodeGen, CMake 3.20+ for the core-only build. Linux/Windows can build and test the C++ core (`cmake -S . -B build && ctest --test-dir build`) but **cannot** build iOS.
Core-only iOS check: `cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 -DNX_BUILD_TESTS=OFF`.
Signed App Store / TestFlight builds need a paid Apple Developer account; not set up.
Known limits: see docs/ROADMAP.md (Stage 11 row) and docs/PERFORMANCE.md.
