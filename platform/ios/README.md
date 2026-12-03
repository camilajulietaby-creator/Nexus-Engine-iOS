iOS host: `App/` holds the Swift entry point (AppDelegate.swift, MTKView + touch fly-cam), the Objective-C++ bridge (NXEngine),
the Metal RHI backend (MetalDevice.mm, also used headless by platform/macos/MetalRenderTests.mm), the ImageIO fallback
image decoder and the shaders: ShaderCommon.h (shared structs), Shaders.metal (scene), Sky.metal (sky, probes), PostFX.metal.
Three-finger tap cycles the quality preset (Low/Medium/High/Ultra).
`project.yml` (XcodeGen) builds the app with `engine/` sources and copies `assets/` into the bundle.
All files in this folder are UNVERIFIED until the CI `ios-app` / `metal-tests` jobs compile and run them on macOS.
