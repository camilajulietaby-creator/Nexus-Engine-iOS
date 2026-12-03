#pragma once
// Objective-C++ Metal backend for nx::rhi::IRenderDevice (iOS app and macOS test runner). Include only from .mm files.
#import <MetalKit/MetalKit.h>
#include "rhi/RHI.h"
#include <memory>
#include <string>
#include <vector>
namespace nx::rhi {
std::unique_ptr<IRenderDevice> createMetalDevice(MTKView* view);   // nullptr if Metal is unavailable
// Offscreen device (no window): the "drawable" is an internal BGRA8 sRGB texture of the given size.
// libraryPath: compiled .metallib (empty = default library of the main bundle).
std::unique_ptr<IRenderDevice> createMetalDeviceHeadless(id<MTLDevice> device,uint32_t width,uint32_t height,const std::string& libraryPath);
// Diagnostics for devices created by this backend (tests / HUD).
struct MetalDiagnostics { uint32_t commandBufferErrors=0, pipelineFailures=0, missingFunctions=0; std::vector<std::string> messages; };
MetalDiagnostics metalDiagnostics(IRenderDevice& dev);
// Headless only: waits for the GPU and copies the last presented frame (BGRA8, sRGB encoded, rows top to bottom).
bool metalReadback(IRenderDevice& dev,std::vector<uint8_t>& bgra,uint32_t& width,uint32_t& height);
}
