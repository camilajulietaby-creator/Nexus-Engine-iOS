iOS host: `App/` holds the Swift entry point (AppDelegate.swift, MTKView + touch fly-cam), the Objective-C++ bridge (NXEngine),
the Metal RHI backend (MetalDevice.mm, also used headless by platform/macos/MetalRenderTests.mm), the ImageIO fallback
image decoder and the shaders: ShaderCommon.h (shared structs), Shaders.metal (scene), Sky.metal (sky, probes), PostFX.metal.
Three-finger tap cycles the quality preset (Low/Medium/High/Ultra).
`project.yml` (XcodeGen) builds the app with `engine/` sources and copies `assets/` into the bundle.
Status (2026-12-21): `NexusEngine` compiles in CI (macOS runner) and was confirmed running on a real iPhone via SideInstaller —
splash screen, demo scene and touch fly-cam (virtual stick + look-drag + pinch zoom) all worked. `NexusEditor` still fails
to build in CI (the `brew install xcodegen` step, not engine code) and is unverified on-device.
