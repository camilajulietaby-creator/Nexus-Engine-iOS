# GitHub Actions
| Workflow / job | Runner | What it does | Status |
|---|---|---|---|
| `ci.yml` `core-tests` | ubuntu + macOS | CMake Release build + `ctest` (24 suites) | Linux locally green; GitHub run: check Actions |
| `ci.yml` `ios-core-build` | macOS | C++ core for iphoneos/arm64 via CMake/Xcode, no signing | unverified until it runs |
| `ci.yml` `ios-app` | macOS | standalone `xcrun metal -Werror` for every `.metal`, XcodeGen, `xcodebuild` Release for NexusEngine and NexusEditor, signing off | unverified until it runs |
| `ci.yml` `metal-tests` | macOS | headless renderer on the runner GPU + image artifacts | unverified until it runs |
| `ios-ipa.yml` `build-unsigned` | macOS | `tools/ios/build_unsigned_ipa.sh` -> artifact `NexusEngine-unsigned-ipa` | unverified until it runs |
| `ios-ipa.yml` `sign-own-cert` | macOS | optional, only with all five secrets | never run |
| `ios-ipa.yml` `release` | ubuntu | on tag `v*`, attaches the IPA to a Release | never run |
A job being written is not a job passing: open the Actions tab and read the log of the first run; fix failures before relying on them. New version: `git tag v1.0.1 && git push origin v1.0.1`, or **Run workflow** with a version.
