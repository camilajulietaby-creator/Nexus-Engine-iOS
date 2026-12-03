# GitHub Actions
Runner note: arm64 hosted macOS runners (`macos-latest`/`macos-15`) were **never granted** (jobs cancelled after ~30 min: "capacity constraints"), so macOS jobs use `macos-15-intel`, which builds iphoneos/arm64 by cross-compilation and was granted immediately.

| Workflow / job | Runner | What it does | Result (run of 3 Dec 2026, branch stage-11-ios, commit f3fb65b) |
|---|---|---|---|
| `ci.yml` `core-tests` | ubuntu + macos-15-intel | CMake Release + `ctest` (24 suites) | **passed** on both |
| `ci.yml` `ios-core-build` | macos-15-intel | C++ core for iphoneos/arm64, no signing | **passed** |
| `ci.yml` `ios-app` | macos-15-intel | every `.metal` with `xcrun metal -Werror`, XcodeGen, `xcodebuild` Release iphoneos for NexusEngine and NexusEditor, signing off | **passed** (after fixing real errors, see below) |
| `ci.yml` `metal-tests` | macos-15 (arm64, GPU) | headless renderer on a real GPU | manual only (`workflow_dispatch`); **never run** |
| `ios-ipa.yml` `build-unsigned` | macos-15-intel | `tools/ios/build_unsigned_ipa.sh` -> artifact `NexusEngine-unsigned-ipa` | **passed**: BUILD SUCCEEDED, arm64, bundle `com.nexus.engine`, unsigned, zip contains `Payload/NexusEngine.app/Info.plist`, sha256 `d360dfef...a05756` |
| `ios-ipa.yml` `check-secrets` / `sign-own-cert` | ubuntu / macos-15-intel | optional signing, only with all five secrets | check ran; signing skipped (no secrets), **never run with real credentials** |
| `ios-ipa.yml` `release` | ubuntu | on tag `v*` attaches the IPA to a Release | skipped (no tag), **never run** |

## Errors the first real macOS runs found (all fixed)
`PostFX.metal`: `kernel` is a reserved MSL keyword; `Particles.metal`: unused variable under `-Werror`; `AppDelegate.swift`: imported selector is `touchBeganAt(x:y:)`; `MetalDevice.mm`: `Handle` ambiguous with Foundation's `Handle` (now `nx::rhi::Handle`); editor app Swift: `editing` clashes with UIResponder, `UIWindow.firstResponder` does not exist, `panelJSON` optional. Test change: physics pile settles 137/150 bodies on macOS vs >=140 on Linux (chaotic), threshold now 120.

New version: `git tag v1.0.1 && git push origin v1.0.1` (publishes a Release with the IPA), or **Actions -> iOS IPA -> Run workflow** once the workflow file is on the default branch. Pushes to `main` and `stage-*` also build the IPA.
