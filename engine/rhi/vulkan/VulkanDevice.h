#pragma once
// Vulkan 1.3 backend of nx::rhi::IRenderDevice (dynamic rendering + synchronization2, no external libraries, own sub-allocator).
// Resource slot mapping (Metal slot numbers of engine/render/GpuTypes.h -> Vulkan set 0 bindings) is documented in docs/project/reports/E03.md:
//   bindings  0..15  buffer slot s of the VERTEX stage and of compute      (storage buffer; setVertexBuffer / setVertexBytes / setComputeBuffer / setComputeBytes)
//   bindings 16..31  buffer slot s of the FRAGMENT stage                   (storage buffer; setFragmentBuffer / setFragmentBytes)
//   bindings 32..47  fragment texture slot s                               (sampled image)
//   bindings 48..63  fragment sampler slot s                               (sampler)
//   vertex attribute streams: VertexLayout::Mesh -> vertex binding 0 (locations 0..4), MeshSkinned adds binding 8 (locations 5,6)
#include "../RHI.h"
#include <vulkan/vulkan.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace nx::rhi {
// Platform code supplies the surface: given the VkInstance (created with `instanceExtensions`), return a VkSurfaceKHR (VK_NULL_HANDLE = failure).
using SurfaceProvider=std::function<VkSurfaceKHR(VkInstance)>;
struct VulkanDeviceDesc {
  uint32_t width=256,height=256;                 // drawable size (headless: offscreen colour target size)
  SurfaceProvider surface;                       // empty -> HEADLESS (offscreen BGRA8 sRGB colour target acting as the Drawable, readable back to the CPU)
  std::vector<std::string> instanceExtensions;   // e.g. VK_KHR_surface + the platform surface extension (needed only with `surface`)
  std::string shaderManifest;                    // path of the function-name -> .spv manifest json (see ShaderLibrary.h)
  bool enableValidation=false;                   // VK_LAYER_KHRONOS_validation when installed
  bool allowSoftware=true;                       // accept llvmpipe / other CPU devices
  uint32_t framesInFlight=2;                     // 2 or 3
  std::string preferredDeviceName;               // substring match, optional
};
// Extras on top of IRenderDevice (diagnostics, headless readback). All readbacks wait for the GPU: call them OUTSIDE beginFrame/endFrame.
class IVulkanDevice:public IRenderDevice {
public:
  virtual std::string deviceName()const=0;
  virtual bool isSoftwareDevice()const=0;
  virtual bool headless()const=0;
  virtual bool readbackDrawable(std::vector<uint8_t>& bgra,uint32_t& w,uint32_t& h)=0;                                   // headless only: tightly packed BGRA8 rows
  virtual bool readbackTexture(TextureHandle,uint32_t level,uint32_t slice,std::vector<uint8_t>& out,uint32_t& w,uint32_t& h)=0;   // raw texel bytes of one subresource (tightly packed)
  virtual bool readbackBuffer(BufferHandle,size_t offset,size_t size,void* out)=0;
  virtual std::vector<std::string> diagnostics()const=0;                                                                  // validation / creation errors collected so far
  virtual size_t validationErrorCount()const=0;
};
// nullptr on failure (no loader, no suitable device, ...); `error` receives the reason.
std::unique_ptr<IVulkanDevice> createVulkanDevice(const VulkanDeviceDesc&,std::string* error=nullptr);
}
