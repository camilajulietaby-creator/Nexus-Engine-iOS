# Xcode project
The Xcode project is **generated** from `platform/ios/project.yml` with [XcodeGen](https://github.com/yonaskolb/XcodeGen) (`brew install xcodegen && cd platform/ios && xcodegen generate`) so it stays reproducible and diff-friendly; `*.xcodeproj` is git-ignored. Verified on this repo only by the CI job `ios-app` (check the Actions tab); the author had no Mac.
* Targets: `NexusEngine` (the demo app: scene, PBR materials, lighting, touch camera, HUD, pause/resume, splash) and `NexusEditor` (Stage 5 editor, headless core + UIKit shell).
* Configurations Debug / Release (XcodeGen defaults), `ARCHS: arm64`, iOS 16.0+, C++17 / libc++, Swift 5.9, Metal shaders (`App/*.metal`) compiled into the default library, `assets/` copied into the bundle.
* Frameworks: Metal, MetalKit, ImageIO, CoreGraphics, AVFAudio. No third-party binaries. No special permissions are requested (no camera/microphone/location). `ITSAppUsesNonExemptEncryption=false`.
* Overridable: `NEXUS_BUNDLE_ID` (default `com.nexus.engine`), `MARKETING_VERSION`, `CURRENT_PROJECT_VERSION`, `DEVELOPMENT_TEAM`.
* App flow: `AppDelegate.swift` (splash -> `NXEngine` ObjC++ bridge -> C++ engine with Metal). Touch: left half = virtual stick, right half = look, **pinch = zoom**, three-finger tap = quality preset. Reusable game input API: `NXEngine touchBegan/touchMoved/touchEnded` fill `nx::InputState` (core/Input.h). Lifecycle: `willResignActive`/`didEnterBackground` -> `pause` (no GPU work in background), `didBecomeActive` -> `resume` (dt restarts), `didReceiveMemoryWarning` -> `trimMemory`.
* Mac without XcodeGen: not supported; the spec is the source of truth.
## C# scripting on iOS
The engine talks to a runtime through a flat C ABI (`engine/scripting/ScriptABI.h`). **No managed runtime is linked into the iOS app**: iOS forbids JIT, so it would need NativeAOT or Mono AOT, which was never built or tested here (docs/SCRIPTING.md). C# scripts therefore do **not** run in the IPA yet.
