// Vulkan 1.3 backend of rhi::IRenderDevice. Mirrors platform/ios/App/MetalDevice.mm (handles = tagged slot indices, frames in flight, headless drawable).
// Verified only on the llvmpipe software device (tests/vulkan_tests.cpp); the swapchain path and real GPUs are UNVERIFIED.
#include "VulkanDevice.h"
#include "ShaderLibrary.h"
#include "VulkanMemory.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
namespace nx::rhi {
namespace {
using namespace vk;
constexpr uint32_t kBindVertex=0, kBindFragment=16, kBindTexture=32, kBindSampler=48, kSlots=16, kBindings=64;   // see VulkanDevice.h
constexpr VkImageLayout kShaderRead=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
VkFormat toVk(PixelFormat f,VkFormat drawable){
  switch(f){
    case PixelFormat::RGBA8Unorm: return VK_FORMAT_R8G8B8A8_UNORM; case PixelFormat::RGBA8Unorm_sRGB: return VK_FORMAT_R8G8B8A8_SRGB;
    case PixelFormat::BGRA8Unorm: return VK_FORMAT_B8G8R8A8_UNORM; case PixelFormat::RGBA16Float: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case PixelFormat::RG16Float: return VK_FORMAT_R16G16_SFLOAT; case PixelFormat::R16Float: return VK_FORMAT_R16_SFLOAT; case PixelFormat::R8Unorm: return VK_FORMAT_R8_UNORM;
    case PixelFormat::Depth32Float: return VK_FORMAT_D32_SFLOAT; case PixelFormat::Drawable: return drawable; case PixelFormat::Invalid: return VK_FORMAT_UNDEFINED;
    case PixelFormat::ETC2_RGB8: return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK; case PixelFormat::ETC2_RGB8_sRGB: return VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
    case PixelFormat::ETC2_RGBA8: return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK; case PixelFormat::ETC2_RGBA8_sRGB: return VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
    case PixelFormat::ASTC_4x4: return VK_FORMAT_ASTC_4x4_UNORM_BLOCK; case PixelFormat::ASTC_4x4_sRGB: return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    case PixelFormat::ASTC_6x6: return VK_FORMAT_ASTC_6x6_UNORM_BLOCK; case PixelFormat::ASTC_6x6_sRGB: return VK_FORMAT_ASTC_6x6_SRGB_BLOCK;
    case PixelFormat::ASTC_8x8: return VK_FORMAT_ASTC_8x8_UNORM_BLOCK; case PixelFormat::ASTC_8x8_sRGB: return VK_FORMAT_ASTC_8x8_SRGB_BLOCK; }
  return VK_FORMAT_UNDEFINED;
}
VkCompareOp toVk(CompareFunction c){
  switch(c){ case CompareFunction::Never: return VK_COMPARE_OP_NEVER; case CompareFunction::Less: return VK_COMPARE_OP_LESS; case CompareFunction::LessEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case CompareFunction::Equal: return VK_COMPARE_OP_EQUAL; case CompareFunction::Greater: return VK_COMPARE_OP_GREATER; case CompareFunction::Always: return VK_COMPARE_OP_ALWAYS; }
  return VK_COMPARE_OP_LESS;
}
VkSamplerAddressMode toVk(AddressMode a){ return a==AddressMode::ClampToEdge?VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:(a==AddressMode::MirrorRepeat?VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:VK_SAMPLER_ADDRESS_MODE_REPEAT); }
VkFilter toVk(Filter f){ return f==Filter::Nearest?VK_FILTER_NEAREST:VK_FILTER_LINEAR; }
VkAttachmentLoadOp toVk(LoadAction l){ return l==LoadAction::Clear?VK_ATTACHMENT_LOAD_OP_CLEAR:(l==LoadAction::Load?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_DONT_CARE); }
VkAttachmentStoreOp toVk(StoreAction s){ return s==StoreAction::Store?VK_ATTACHMENT_STORE_OP_STORE:VK_ATTACHMENT_STORE_OP_DONT_CARE; }
VkImageAspectFlags aspectOf(VkFormat f){ return f==VK_FORMAT_D32_SFLOAT?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT; }
uint32_t alignUp(uint32_t v,uint32_t a){ return (v+a-1)/a*a; }
// Layout -> (stage, access) used for both sides of every image barrier.
struct LayoutState { VkPipelineStageFlags2 stage; VkAccessFlags2 access, writes; };
LayoutState layoutState(VkImageLayout l){
  switch(l){
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL: return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: case VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:
      return {VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,0};
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT,0};
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT};
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: return {VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,0,0};
    default: return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,0,0};   // UNDEFINED: wait for any earlier use of the image (frames in flight share the drawable depth)
  }
}
VkImageMemoryBarrier2 imageBarrier(VkImage img,VkImageAspectFlags asp,uint32_t level,uint32_t levels,uint32_t layer,uint32_t layers,VkImageLayout o,VkImageLayout n){
  const LayoutState s=layoutState(o), d=layoutState(n); VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask=s.stage; b.srcAccessMask=s.writes; b.dstStageMask=d.stage; b.dstAccessMask=d.access; b.oldLayout=o; b.newLayout=n; b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=img; b.subresourceRange={asp,level,levels,layer,layers}; return b;
}
void barriers(VkCommandBuffer cmd,const VkImageMemoryBarrier2* b,uint32_t n){ if(!n) return; VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.imageMemoryBarrierCount=n; di.pImageMemoryBarriers=b; vkCmdPipelineBarrier2(cmd,&di); }
template<class T> struct Slots {
  std::vector<T> items; std::vector<uint32_t> freeList;
  uint32_t add(T v){ if(!freeList.empty()){ uint32_t i=freeList.back(); freeList.pop_back(); items[i]=std::move(v); return i; } items.push_back(std::move(v)); return (uint32_t)items.size()-1; }
};
struct Buf { VkBuffer buffer=VK_NULL_HANDLE; MemAlloc mem; size_t size=0; bool live=false; };
struct Tex { VkImage image=VK_NULL_HANDLE; MemAlloc mem; VkImageView view=VK_NULL_HANDLE; VkFormat format=VK_FORMAT_UNDEFINED; uint32_t w=0,h=0,levels=1,layers=1; bool cube=false,rt=false; VkImageAspectFlags aspect=VK_IMAGE_ASPECT_COLOR_BIT;
             std::unordered_map<uint32_t,VkImageView> att; PixelFormat pf=PixelFormat::Invalid; bool live=false; };
struct Samp { VkSampler s=VK_NULL_HANDLE; bool live=false; };
struct Pipe { VkPipeline pipeline=VK_NULL_HANDLE; bool compute=false, live=false; VertexLayout layout=VertexLayout::Mesh; uint32_t ls[3]={1,1,1}; };
struct SlotBuf { VkBuffer buffer=VK_NULL_HANDLE; VkDeviceSize offset=0, range=0; };
struct RingBlock { VkBuffer buffer=VK_NULL_HANDLE; MemAlloc mem; size_t size=0, used=0; };
struct Frame {
  VkCommandPool pool=VK_NULL_HANDLE; VkCommandBuffer cmd=VK_NULL_HANDLE; VkFence fence=VK_NULL_HANDLE; VkSemaphore acquireSem=VK_NULL_HANDLE; VkQueryPool queries=VK_NULL_HANDLE;
  std::vector<VkDescriptorPool> dpools; size_t dpoolIdx=0; std::vector<RingBlock> ring; size_t ringIdx=0; std::vector<std::function<void()>> graveyard; bool submitted=false;
};
struct EndAtt { VkImage image; VkImageAspectFlags aspect; uint32_t level, slice; bool depth; };
uint32_t parseLocalSizeX(const std::vector<uint32_t>& w,uint32_t out[3]){   // OpExecutionMode LocalSize (op 16, mode 17); returns 1 when found
  for(size_t i=5;i<w.size();){ const uint32_t op=w[i]&0xFFFF, wc=w[i]>>16; if(!wc) break; if(op==16&&wc>=6&&w[i+2]==17){ out[0]=w[i+3]; out[1]=w[i+4]; out[2]=w[i+5]; return 1; } i+=wc; }
  return 0;
}
VKAPI_ATTR VkBool32 VKAPI_CALL debugCb(VkDebugUtilsMessageSeverityFlagBitsEXT sev,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* d,void* user);

class VulkanDevice final : public IVulkanDevice {
public:
  ~VulkanDevice() override{ shutdown(); }
  bool init(const VulkanDeviceDesc& desc,std::string* err){
    desc_=desc; nFrames_=std::max(2u,std::min(3u,desc.framesInFlight));
    if(!createInstance(err)||!pickDevice(err)||!createDevice(err)) return false;
    mem_.init(phys_,dev_); vkGetDeviceQueue(dev_,family_,0,&queue_);
    if(!desc.shaderManifest.empty()){ std::string e; if(!shaders_.loadManifest(desc.shaderManifest,&e)) note(e); }
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pi.queueFamilyIndex=family_; pi.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT|VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if(vkCreateCommandPool(dev_,&pi,nullptr,&oneShotPool_)!=VK_SUCCESS){ if(err) *err="vkCreateCommandPool failed"; return false; }
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; vkCreateFence(dev_,&fi,nullptr,&oneShotFence_);
    frames_.resize(nFrames_);
    for(Frame& f:frames_){
      VkCommandPoolCreateInfo p2{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; p2.queueFamilyIndex=family_; vkCreateCommandPool(dev_,&p2,nullptr,&f.pool);
      VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ai.commandPool=f.pool; ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount=1; vkAllocateCommandBuffers(dev_,&ai,&f.cmd);
      VkFenceCreateInfo sf{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; sf.flags=VK_FENCE_CREATE_SIGNALED_BIT; vkCreateFence(dev_,&sf,nullptr,&f.fence);
      VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(dev_,&si,nullptr,&f.acquireSem);
      if(timestamps_){ VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType=VK_QUERY_TYPE_TIMESTAMP; qi.queryCount=2; vkCreateQueryPool(dev_,&qi,nullptr,&f.queries); }
    }
    if(!createLayouts(err)||!createDummies()) { if(err&&err->empty()) *err="resource setup failed"; return false; }
    if(desc.surface){ if(!createSwapchain(desc.width,desc.height)){ if(err) *err="swapchain creation failed"; return false; } }
    else { drawableFormat_=VK_FORMAT_B8G8R8A8_SRGB; if(!createOffscreen(desc.width,desc.height)){ if(err) *err="offscreen target creation failed"; return false; } }
    return true;
  }
  const char* backendName()const override{ return "Vulkan"; }
  std::string deviceName()const override{ return props_.deviceName; }
  bool isSoftwareDevice()const override{ return props_.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU; }
  bool headless()const override{ return swapchain_==VK_NULL_HANDLE; }
  DeviceCaps caps()const override{
    DeviceCaps c; c.maxAnisotropy=anisotropy_?std::min(16u,(uint32_t)props_.limits.maxSamplerAnisotropy):1u; c.framesInFlight=nFrames_; c.sRGBTextures=true;
    c.maxColorAttachments=std::min(kMaxColorAttachments,props_.limits.maxColorAttachments); c.baseInstance=true; c.gpuSkinning=true; c.compute=true;
    c.maxTextureSize=props_.limits.maxImageDimension2D; c.etc2=features_.textureCompressionETC2; c.astc=features_.textureCompressionASTC_LDR; return c;
  }
  size_t allocatedBytes()const override{ return mem_.liveBytes(); }
  float lastGpuFrameMs()const override{ return gpuMs_.load(); }
  std::vector<std::string> diagnostics()const override{ std::lock_guard<std::mutex> l(diagMu_); return diag_; }
  size_t validationErrorCount()const override{ return validationErrors_.load(); }
  void noteValidation(bool error,const char* msg){ if(error) validationErrors_++; std::lock_guard<std::mutex> l(diagMu_); diag_.push_back(std::string(error?"validation error: ":"validation: ")+msg); }

  // ---------------------------------------------------------------- resources
  BufferHandle createBuffer(const BufferDesc& d) override{
    BufferHandle h; if(!d.size) return h; Buf b; b.size=d.size;
    if(!makeBuffer(d.size,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,b.buffer,b.mem)) return h;
    if(d.initialData) std::memcpy(b.mem.mapped,d.initialData,d.size); else std::memset(b.mem.mapped,0,d.size);
    b.live=true; h.id=(buffers_.add(b)+1)|kBufferTag; return h;
  }
  TextureHandle createTexture(const TextureDesc& d) override{
    TextureHandle h; if(!d.width||!d.height) return h;
    const bool cube=d.type==TextureType::Cube; const VkFormat fmt=toVk(d.format,drawableFormat_); if(fmt==VK_FORMAT_UNDEFINED){ note("createTexture: invalid format"); return h; }
    const bool depth=isDepthFormat(d.format); const uint32_t levels=std::max(1u,d.mipLevels);
    if(isCompressed(d.format)&&!(d.format<=PixelFormat::ETC2_RGBA8_sRGB?features_.textureCompressionETC2:features_.textureCompressionASTC_LDR)){ note("createTexture: compressed format unsupported by this device"); return h; }
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(phys_,fmt,&fp);
    VkFormatFeatureFlags need=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    if(d.renderTarget) need|=depth?VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT:VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
    if((fp.optimalTilingFeatures&need)!=need){ // transfer bits are core-implied for all sampled formats on real drivers; only fail on sampled / attachment bits
      const VkFormatFeatureFlags hard=need&~(VK_FORMAT_FEATURE_TRANSFER_DST_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT); if((fp.optimalTilingFeatures&hard)!=hard){ note("createTexture: format features unsupported"); return h; } }
    Tex t; t.format=fmt; t.w=d.width; t.h=cube?d.width:d.height; t.levels=levels; t.layers=cube?6:1; t.cube=cube; t.rt=d.renderTarget; t.aspect=aspectOf(fmt); t.pf=d.format;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.flags=cube?VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT:0; ci.imageType=VK_IMAGE_TYPE_2D; ci.format=fmt; ci.extent={t.w,t.h,1}; ci.mipLevels=levels; ci.arrayLayers=t.layers;
    ci.samples=VK_SAMPLE_COUNT_1_BIT; ci.tiling=VK_IMAGE_TILING_OPTIMAL; ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|(d.renderTarget?(depth?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT):0);
    if(vkCreateImage(dev_,&ci,nullptr,&t.image)!=VK_SUCCESS){ note("vkCreateImage failed"); return h; }
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev_,t.image,&mr);
    if(!mem_.allocate(mr,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,false,t.mem)&&!mem_.allocate(mr,0,0,false,t.mem)){ vkDestroyImage(dev_,t.image,nullptr); note("image memory allocation failed"); return h; }
    vkBindImageMemory(dev_,t.image,t.mem.memory,t.mem.offset);
    t.view=makeView(t,0,levels,0,t.layers,cube); if(!t.view){ destroyTex(t); return h; }
    // ---- initial contents + layout (invariant afterwards: every subresource sits in SHADER_READ_ONLY / DEPTH_READ_ONLY) ----
    const bool hasMips=d.mips!=nullptr; const uint32_t upLevels=hasMips?levels:(d.initialData?1u:0u); const VkImageLayout readLayout=depth?VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:kShaderRead;
    const bool upload=upLevels&&!d.renderTarget&&!cube; Buf staging; bool genMips=false;
    if(upload){
      size_t total=0; uint32_t w=t.w,hh=t.h; for(uint32_t l=0;l<upLevels;l++){ total+=alignUp((uint32_t)levelBytes(d.format,w,hh),16); w=std::max(1u,w/2); hh=std::max(1u,hh/2); }
      staging.size=total; if(!makeBuffer(total,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,staging.buffer,staging.mem)){ destroyTex(t); return h; }
      std::vector<VkBufferImageCopy> regions; size_t off=0; w=t.w; hh=t.h;
      for(uint32_t l=0;l<upLevels;l++){
        const uint8_t* src=(const uint8_t*)(hasMips?d.mips[l].data:d.initialData); uint32_t srcRow=hasMips?d.mips[l].bytesPerRow:d.bytesPerRow; const uint32_t row=levelRowBytes(d.format,w); if(!srcRow) srcRow=row;
        const uint32_t rows=(hh+blockDim(d.format)-1)/blockDim(d.format); if(src) for(uint32_t y=0;y<rows;y++) std::memcpy((uint8_t*)staging.mem.mapped+off+(size_t)y*row,src+(size_t)y*srcRow,row);
        VkBufferImageCopy r{}; r.bufferOffset=off; r.imageSubresource={t.aspect,l,0,1}; r.imageExtent={w,hh,1}; regions.push_back(r);
        off+=alignUp((uint32_t)levelBytes(d.format,w,hh),16); w=std::max(1u,w/2); hh=std::max(1u,hh/2); }
      genMips=!hasMips&&levels>1&&d.generateMips&&!depth&&canBlit(fmt);
      oneShot([&](VkCommandBuffer c){
        VkImageMemoryBarrier2 b=imageBarrier(t.image,t.aspect,0,levels,0,1,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL); barriers(c,&b,1);
        vkCmdCopyBufferToImage(c,staging.buffer,t.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,(uint32_t)regions.size(),regions.data());
        VkImageMemoryBarrier2 e=imageBarrier(t.image,t.aspect,0,levels,0,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,readLayout); barriers(c,&e,1);
        if(genMips) recordMips(c,t); });
      freeBuffer(staging.buffer,staging.mem);
    } else {
      oneShot([&](VkCommandBuffer c){ VkImageMemoryBarrier2 b=imageBarrier(t.image,t.aspect,0,levels,0,t.layers,VK_IMAGE_LAYOUT_UNDEFINED,readLayout); barriers(c,&b,1); });
    }
    t.live=true; h.id=(textures_.add(std::move(t))+1)|kTextureTag; return h;
  }
  SamplerHandle createSampler(const SamplerDesc& d) override{
    SamplerHandle h; VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.magFilter=toVk(d.magFilter); si.minFilter=toVk(d.minFilter);
    si.mipmapMode=d.mipFilter==Filter::Nearest?VK_SAMPLER_MIPMAP_MODE_NEAREST:VK_SAMPLER_MIPMAP_MODE_LINEAR; si.addressModeU=toVk(d.addressU); si.addressModeV=toVk(d.addressV); si.addressModeW=toVk(d.addressV);
    si.maxLod=VK_LOD_CLAMP_NONE; if(d.maxAnisotropy>1&&anisotropy_){ si.anisotropyEnable=VK_TRUE; si.maxAnisotropy=std::min<float>((float)d.maxAnisotropy,std::min(16.f,props_.limits.maxSamplerAnisotropy)); } else si.maxAnisotropy=1.f;
    if(d.compare!=CompareFunction::Never){ si.compareEnable=VK_TRUE; si.compareOp=toVk(d.compare); } si.borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    Samp s; if(vkCreateSampler(dev_,&si,nullptr,&s.s)!=VK_SUCCESS) return h; s.live=true; h.id=(samplers_.add(s)+1)|kSamplerTag; return h;
  }
  PipelineHandle createPipeline(const PipelineDesc& d) override{
    PipelineHandle h; const ShaderLibrary::Module* vm=d.vertexFunction?shaders_.find(d.vertexFunction):nullptr; const ShaderLibrary::Module* fm=d.fragmentFunction?shaders_.find(d.fragmentFunction):nullptr;
    if(!vm||(d.fragmentFunction&&!fm)){ note(std::string("missing shader function ")+(d.vertexFunction?d.vertexFunction:"-")+" / "+(d.fragmentFunction?d.fragmentFunction:"-")+": "+shaders_.lastError()); return h; }
    VkShaderModule vs=module(d.vertexFunction,*vm), fs=fm?module(d.fragmentFunction,*fm):VK_NULL_HANDLE; if(!vs||(fm&&!fs)) return h;
    VkPipelineShaderStageCreateInfo st[2]{}; uint32_t ns=0;
    st[ns].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; st[ns].stage=VK_SHADER_STAGE_VERTEX_BIT; st[ns].module=vs; st[ns].pName=vm->entry.c_str(); ns++;
    if(fm){ st[ns].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; st[ns].stage=VK_SHADER_STAGE_FRAGMENT_BIT; st[ns].module=fs; st[ns].pName=fm->entry.c_str(); ns++; }
    VkVertexInputBindingDescription vb[2]{}; VkVertexInputAttributeDescription va[7]{}; uint32_t nb=0,na=0;   // nx::Vertex: pos(3) normal(3) uv(2) tangent(4) uv1(2), 56 bytes; skin stream in binding 8
    if(d.vertexLayout!=VertexLayout::None){
      vb[nb++]={0,56,VK_VERTEX_INPUT_RATE_VERTEX};
      va[na++]={0,0,VK_FORMAT_R32G32B32_SFLOAT,0}; va[na++]={1,0,VK_FORMAT_R32G32B32_SFLOAT,12}; va[na++]={2,0,VK_FORMAT_R32G32_SFLOAT,24}; va[na++]={3,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}; va[na++]={4,0,VK_FORMAT_R32G32_SFLOAT,48};
      if(d.vertexLayout==VertexLayout::MeshSkinned){ vb[nb++]={8,24,VK_VERTEX_INPUT_RATE_VERTEX}; va[na++]={5,8,VK_FORMAT_R16G16B16A16_UINT,0}; va[na++]={6,8,VK_FORMAT_R32G32B32A32_SFLOAT,8}; }
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; vi.vertexBindingDescriptionCount=nb; vi.pVertexBindingDescriptions=vb; vi.vertexAttributeDescriptionCount=na; vi.pVertexAttributeDescriptions=va;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount=1; vp.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=d.cullBack?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE; rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.depthBiasEnable=VK_TRUE; rs.lineWidth=1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    const bool hasDepth=d.depthFormat!=PixelFormat::Invalid; VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable=hasDepth&&(d.depthTest||d.depthWrite); ds.depthCompareOp=d.depthTest?toVk(d.depthCompare):VK_COMPARE_OP_ALWAYS; ds.depthWriteEnable=hasDepth&&d.depthWrite;   // Metal: no test but write -> compare Always
    VkPipelineColorBlendAttachmentState cb[kMaxColorAttachments]{}; VkFormat cf[kMaxColorAttachments]{}; const uint32_t nc=std::min(d.colorCount,kMaxColorAttachments);
    for(uint32_t i=0;i<nc;i++){ cf[i]=toVk(d.colorFormats[i],drawableFormat_); cb[i].colorWriteMask=d.colorWrite[i]?0xF:0;
      if(d.blend!=BlendMode::Opaque&&i==0){ cb[i].blendEnable=VK_TRUE; cb[i].srcColorBlendFactor=cb[i].srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE; cb[i].dstColorBlendFactor=cb[i].dstAlphaBlendFactor=d.blend==BlendMode::Additive?VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cb[i].colorBlendOp=cb[i].alphaBlendOp=VK_BLEND_OP_ADD; } }
    VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; bs.attachmentCount=nc; bs.pAttachments=cb;
    const VkDynamicState dyn[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_DEPTH_BIAS,VK_DYNAMIC_STATE_FRONT_FACE};
    VkPipelineDynamicStateCreateInfo dys{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dys.dynamicStateCount=4; dys.pDynamicStates=dyn;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; ri.colorAttachmentCount=nc; ri.pColorAttachmentFormats=cf; ri.depthAttachmentFormat=hasDepth?toVk(d.depthFormat,drawableFormat_):VK_FORMAT_UNDEFINED;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; gi.pNext=&ri; gi.stageCount=ns; gi.pStages=st; gi.pVertexInputState=&vi; gi.pInputAssemblyState=&ia; gi.pViewportState=&vp; gi.pRasterizationState=&rs;
    gi.pMultisampleState=&ms; gi.pDepthStencilState=&ds; gi.pColorBlendState=&bs; gi.pDynamicState=&dys; gi.layout=pipeLayout_;
    Pipe p; p.layout=d.vertexLayout; if(vkCreateGraphicsPipelines(dev_,VK_NULL_HANDLE,1,&gi,nullptr,&p.pipeline)!=VK_SUCCESS){ note(std::string("pipeline creation failed: ")+(d.debugName?d.debugName:d.vertexFunction)); return h; }
    p.live=true; h.id=(pipes_.add(p)+1)|kPipeTag; return h;
  }
  void destroy(Handle h) override{
    if(!h.valid()) return; const uint32_t tag=h.id&kTagMask, i=(h.id&~kTagMask)-1;
    if(tag==kBufferTag&&i<buffers_.items.size()&&buffers_.items[i].live){ Buf b=buffers_.items[i]; buffers_.items[i]=Buf{}; buffers_.freeList.push_back(i); defer([this,b]{ freeBuffer(b.buffer,b.mem); }); }
    else if(tag==kTextureTag&&i<textures_.items.size()&&textures_.items[i].live){ Tex t=std::move(textures_.items[i]); textures_.items[i]=Tex{}; textures_.freeList.push_back(i); defer([this,t]{ Tex c=t; destroyTex(c); }); }
    else if(tag==kSamplerTag&&i<samplers_.items.size()&&samplers_.items[i].live){ Samp s=samplers_.items[i]; samplers_.items[i]=Samp{}; samplers_.freeList.push_back(i); defer([this,s]{ vkDestroySampler(dev_,s.s,nullptr); }); }
    else if(tag==kPipeTag&&i<pipes_.items.size()&&pipes_.items[i].live){ Pipe p=pipes_.items[i]; pipes_.items[i]=Pipe{}; pipes_.freeList.push_back(i); defer([this,p]{ vkDestroyPipeline(dev_,p.pipeline,nullptr); }); }
  }
  void updateBuffer(BufferHandle h,size_t off,const void* data,size_t size) override{ Buf* b=buf(h); if(b&&data&&off+size<=b->size) std::memcpy((char*)b->mem.mapped+off,data,size); }
  void resize(uint32_t w,uint32_t h) override{
    if(!w||!h||frameActive_) return; vkDeviceWaitIdle(dev_);
    if(swapchain_) createSwapchain(w,h); else createOffscreen(w,h);
  }

  // ---------------------------------------------------------------- frames
  void beginFrame() override{
    if(frameActive_) return; const uint32_t slot=nextSlot_; Frame& f=frames_[slot]; nextSlot_=(nextSlot_+1)%nFrames_; curSlot_=slot;
    vkWaitForFences(dev_,1,&f.fence,VK_TRUE,UINT64_MAX);
    if(f.submitted&&f.queries){ uint64_t ts[2]; if(vkGetQueryPoolResults(dev_,f.queries,0,2,sizeof(ts),ts,8,VK_QUERY_RESULT_64_BIT)==VK_SUCCESS&&ts[1]>ts[0]) gpuMs_.store((float)((double)(ts[1]-ts[0])*props_.limits.timestampPeriod*1e-6)); }
    vkResetFences(dev_,1,&f.fence); f.submitted=false;
    for(auto& fn:f.graveyard) fn(); f.graveyard.clear();
    vkResetCommandPool(dev_,f.pool,0); for(VkDescriptorPool p:f.dpools) vkResetDescriptorPool(dev_,p,0); f.dpoolIdx=0; for(auto& r:f.ring) r.used=0; f.ringIdx=0;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(f.cmd,&bi); cmd_=f.cmd;
    if(f.queries){ vkCmdResetQueryPool(cmd_,f.queries,0,2); vkCmdWriteTimestamp2(cmd_,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,f.queries,0); }
    frameActive_=true; drawableAcquired_=false; imageIndex_=0;
  }
  void beginRenderPass(const RenderPassDesc& rp) override{
    if(!frameActive_||inPass_||inCompute_) return; ends_.clear(); std::vector<VkImageMemoryBarrier2> pre; VkRenderingAttachmentInfo ci[kMaxColorAttachments]{}; uint32_t nc=0; VkRenderingAttachmentInfo di{}; bool hasDepth=false; VkExtent2D ext{};
    auto clearV=[](const float* c){ VkClearValue v{}; for(int k=0;k<4;k++) v.color.float32[k]=c[k]; return v; };
    if(rp.toDrawable){
      if(!acquireDrawable()) return; ext=drawExtent_;
      pre.push_back(imageBarrier(drawImage_,VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1,rp.loadDrawable?drawLayout_:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)); drawLayout_=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      if(!swapchain_) offscreenLayout_=drawLayout_; else scLayouts_[imageIndex_]=drawLayout_;
      ci[0].sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO; ci[0].imageView=drawView_; ci[0].imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; ci[0].loadOp=rp.loadDrawable?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_CLEAR; ci[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE; ci[0].clearValue=clearV(rp.clearColor); nc=1;
      if(rp.drawableDepth&&ensureDrawableDepth(ext)){ pre.push_back(imageBarrier(depthImage_,VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL));
        di.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO; di.imageView=depthView_; di.imageLayout=VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL; di.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; di.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE; di.clearValue.depthStencil={rp.clearDepth,0}; hasDepth=true; }
    } else {
      for(uint32_t i=0;i<rp.colorCount&&i<kMaxColorAttachments;i++){ const AttachmentDesc& a=rp.color[i]; Tex* t=tex(a.texture); if(!t) return;
        if(!nc) ext={std::max(1u,t->w>>a.level),std::max(1u,t->h>>a.level)};
        VkImageView v=attView(*t,a.level,a.slice); if(!v) return; pre.push_back(imageBarrier(t->image,t->aspect,a.level,1,a.slice,1,a.load==LoadAction::Load?kShaderRead:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL));
        ends_.push_back({t->image,t->aspect,a.level,a.slice,false}); ci[nc].sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO; ci[nc].imageView=v; ci[nc].imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ci[nc].loadOp=toVk(a.load); ci[nc].storeOp=toVk(a.store); ci[nc].clearValue=clearV(a.clearColor); nc++; }
      if(rp.depth.texture.valid()){ const AttachmentDesc& a=rp.depth; Tex* t=tex(a.texture); if(!t) return; if(!nc) ext={std::max(1u,t->w>>a.level),std::max(1u,t->h>>a.level)};
        VkImageView v=attView(*t,a.level,a.slice); if(!v) return; pre.push_back(imageBarrier(t->image,t->aspect,a.level,1,a.slice,1,a.load==LoadAction::Load?VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL));
        ends_.push_back({t->image,t->aspect,a.level,a.slice,true}); di.sType=VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO; di.imageView=v; di.imageLayout=VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL; di.loadOp=toVk(a.load); di.storeOp=toVk(a.store); di.clearValue.depthStencil={a.clearDepth,0}; hasDepth=true; }
      if(!nc&&!hasDepth) return;
    }
    barriers(cmd_,pre.data(),(uint32_t)pre.size());
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea={{0,0},ext}; ri.layerCount=1; ri.colorAttachmentCount=nc; ri.pColorAttachments=ci; ri.pDepthAttachment=hasDepth?&di:nullptr; vkCmdBeginRendering(cmd_,&ri);
    passExt_=ext; inPass_=true; curPipe_=nullptr; resetBindings(); VkRect2D sc{{0,0},ext}; vkCmdSetScissor(cmd_,0,1,&sc); setViewport(Viewport{0,0,(float)ext.width,(float)ext.height});
    vkCmdSetDepthBias(cmd_,0.f,0.f,0.f); vkCmdSetFrontFace(cmd_,rp.frontFaceClockwise?VK_FRONT_FACE_CLOCKWISE:VK_FRONT_FACE_COUNTER_CLOCKWISE);
  }
  void setPipeline(PipelineHandle h) override{ if(!inPass_) return; Pipe* p=pipe(h); if(!p||p->compute) return; curPipe_=p; vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p->pipeline); dirty_=true; }
  // Metal-style viewport (origin top-left, y down) -> Vulkan negative-height viewport so clip space stays y-UP like Metal/GL (VK_KHR_maintenance1, core 1.1).
  void setViewport(const Viewport& v) override{ if(!inPass_) return; VkViewport vp{v.x,v.y+v.height,v.width,-v.height,0.f,1.f}; vkCmdSetViewport(cmd_,0,1,&vp); }
  void setDepthBias(float c,float s,float cl) override{ if(inPass_) vkCmdSetDepthBias(cmd_,c,cl,s); }
  void setVertexBuffer(BufferHandle h,uint32_t slot) override{ setVertexBufferOffset(h,0,slot); }
  void setVertexBufferOffset(BufferHandle h,size_t off,uint32_t slot) override{ Buf* b=buf(h); if((!inPass_&&!inCompute_)||!b||slot>=kSlots||off>=b->size) return; bind_[slot]={b->buffer,off,b->size-off}; dirty_=true; }
  void setVertexBytes(const void* d,size_t n,uint32_t slot) override{ if((!inPass_&&!inCompute_)||slot>=kSlots) return; SlotBuf s; if(ringAlloc(d,n,s)){ bind_[slot]=s; dirty_=true; } }
  void setFragmentBytes(const void* d,size_t n,uint32_t slot) override{ if(!inPass_||slot>=kSlots) return; SlotBuf s; if(ringAlloc(d,n,s)){ bind_[kSlots+slot]=s; dirty_=true; } }
  void setFragmentBuffer(BufferHandle h,size_t off,uint32_t slot) override{ Buf* b=buf(h); if(!inPass_||!b||slot>=kSlots||off>=b->size) return; bind_[kSlots+slot]={b->buffer,off,b->size-off}; dirty_=true; }
  void setFragmentTexture(TextureHandle h,uint32_t slot) override{ Tex* t=tex(h); if(!inPass_||!t||slot>=kSlots) return; texView_[slot]=t->view; dirty_=true; }
  void setFragmentSampler(SamplerHandle h,uint32_t slot) override{ if(!inPass_||slot>=kSlots) return; uint32_t i=idx(h,kSamplerTag); if(i>=samplers_.items.size()||!samplers_.items[i].live) return; sampler_[slot]=samplers_.items[i].s; dirty_=true; }
  void drawIndexed(BufferHandle ib,uint32_t count,bool idx32,uint32_t instances,uint32_t base) override{
    Buf* b=buf(ib); if(!b||!prepareDraw()) return; vkCmdBindIndexBuffer(cmd_,b->buffer,0,idx32?VK_INDEX_TYPE_UINT32:VK_INDEX_TYPE_UINT16); vkCmdDrawIndexed(cmd_,count,std::max(1u,instances),0,0,base); }
  void draw(uint32_t vertexCount,uint32_t instances) override{ if(prepareDraw()) vkCmdDraw(cmd_,vertexCount,std::max(1u,instances),0,0); }
  void endRenderPass() override{
    if(!inPass_) return; vkCmdEndRendering(cmd_); inPass_=false; std::vector<VkImageMemoryBarrier2> post;
    for(const EndAtt& e:ends_) post.push_back(imageBarrier(e.image,e.aspect,e.level,1,e.slice,1,e.depth?VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,e.depth?VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:kShaderRead));
    barriers(cmd_,post.data(),(uint32_t)post.size()); ends_.clear(); curPipe_=nullptr;
  }
  void generateMipmaps(TextureHandle h) override{ Tex* t=tex(h); if(!frameActive_||inPass_||inCompute_||!t||t->levels<2||!canBlit(t->format)||t->aspect!=VK_IMAGE_ASPECT_COLOR_BIT) return; recordMips(cmd_,*t); }
  void copyTexture(TextureHandle s,TextureHandle d) override{
    Tex* a=tex(s); Tex* b=tex(d); if(!frameActive_||inPass_||inCompute_||!a||!b||a->w!=b->w||a->h!=b->h||a->format!=b->format) return;
    const VkImageLayout rl=a->aspect==VK_IMAGE_ASPECT_DEPTH_BIT?VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:kShaderRead;
    VkImageMemoryBarrier2 pre[2]={imageBarrier(a->image,a->aspect,0,1,0,1,rl,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL),imageBarrier(b->image,b->aspect,0,1,0,1,rl,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)}; barriers(cmd_,pre,2);
    VkImageCopy r{}; r.srcSubresource={a->aspect,0,0,1}; r.dstSubresource={b->aspect,0,0,1}; r.extent={a->w,a->h,1}; vkCmdCopyImage(cmd_,a->image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,b->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r);
    VkImageMemoryBarrier2 post[2]={imageBarrier(a->image,a->aspect,0,1,0,1,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rl),imageBarrier(b->image,b->aspect,0,1,0,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,rl)}; barriers(cmd_,post,2);
  }
  // ---- compute ----
  ComputePipelineHandle createComputePipeline(const ComputePipelineDesc& d) override{
    ComputePipelineHandle h; const ShaderLibrary::Module* m=shaders_.find(d.function?d.function:""); if(!m){ note(std::string("missing compute function ")+(d.function?d.function:"-")); return h; }
    VkShaderModule sm=module(d.function,*m); if(!sm) return h; Pipe p; p.compute=true; p.ls[0]=64; if(!parseLocalSizeX(m->words,p.ls)){ note("compute shader without literal LocalSize: assuming 64,1,1"); p.ls[0]=64; p.ls[1]=p.ls[2]=1; }
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,VK_SHADER_STAGE_COMPUTE_BIT,sm,m->entry.c_str(),nullptr}; ci.layout=pipeLayout_;
    if(vkCreateComputePipelines(dev_,VK_NULL_HANDLE,1,&ci,nullptr,&p.pipeline)!=VK_SUCCESS){ note("compute pipeline creation failed"); return h; }
    p.live=true; h.id=(pipes_.add(p)+1)|kPipeTag; return h;
  }
  void beginComputePass(const char*) override{ if(!frameActive_||inPass_||inCompute_) return; inCompute_=true; curPipe_=nullptr; resetBindings(); }
  void setComputePipeline(ComputePipelineHandle h) override{ if(!inCompute_) return; PipelineHandle ph; ph.id=h.id; Pipe* p=pipe(ph); if(!p||!p->compute) return; curPipe_=p; vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_COMPUTE,p->pipeline); dirty_=true; }
  void setComputeBuffer(BufferHandle h,size_t off,uint32_t slot) override{ setVertexBufferOffset(h,off,slot); }
  void setComputeBytes(const void* d,size_t n,uint32_t slot) override{ setVertexBytes(d,n,slot); }
  // Total thread counts are given to the shader as push constant uvec4 {x,y,z,0} (it must bounds-check); group size = the shader's LocalSize (threadsPerGroup is ignored).
  void dispatchThreads(uint32_t x,uint32_t y,uint32_t z,uint32_t) override{
    if(!inCompute_||!curPipe_||!curPipe_->compute||!x||!y||!z) return; flush(VK_PIPELINE_BIND_POINT_COMPUTE); const uint32_t pc[4]={x,y,z,0}; vkCmdPushConstants(cmd_,pipeLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,16,pc);
    vkCmdDispatch(cmd_,(x+curPipe_->ls[0]-1)/curPipe_->ls[0],(y+curPipe_->ls[1]-1)/curPipe_->ls[1],(z+curPipe_->ls[2]-1)/curPipe_->ls[2]);
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; mb.srcStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; mb.srcAccessMask=VK_ACCESS_2_SHADER_WRITE_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT|VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT|VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    mb.dstAccessMask=VK_ACCESS_2_SHADER_READ_BIT|VK_ACCESS_2_SHADER_WRITE_BIT|VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_2_INDEX_READ_BIT|VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; dep.memoryBarrierCount=1; dep.pMemoryBarriers=&mb; vkCmdPipelineBarrier2(cmd_,&dep);
  }
  void endComputePass() override{ inCompute_=false; curPipe_=nullptr; }
  void endFrame() override{
    if(!frameActive_) return; if(inPass_) endRenderPass(); inCompute_=false; Frame& f=frames_[curSlot_];
    if(swapchain_&&drawableAcquired_){ VkImageMemoryBarrier2 b=imageBarrier(drawImage_,VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1,drawLayout_,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR); barriers(cmd_,&b,1); scLayouts_[imageIndex_]=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; }
    if(f.queries) vkCmdWriteTimestamp2(cmd_,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,f.queries,1);
    vkEndCommandBuffer(cmd_);
    VkCommandBufferSubmitInfo cs{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}; cs.commandBuffer=cmd_; VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.commandBufferInfoCount=1; si.pCommandBufferInfos=&cs;
    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, sig{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    if(swapchain_&&drawableAcquired_){ wait.semaphore=f.acquireSem; wait.stageMask=VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT; si.waitSemaphoreInfoCount=1; si.pWaitSemaphoreInfos=&wait;
      sig.semaphore=scRenderDone_[imageIndex_]; sig.stageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; si.signalSemaphoreInfoCount=1; si.pSignalSemaphoreInfos=&sig; }
    { std::lock_guard<std::mutex> l(queueMu_); if(vkQueueSubmit2(queue_,1,&si,f.fence)!=VK_SUCCESS) note("vkQueueSubmit2 failed"); }
    f.submitted=true;
    if(swapchain_&&drawableAcquired_){ VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; pi.waitSemaphoreCount=1; pi.pWaitSemaphores=&scRenderDone_[imageIndex_]; pi.swapchainCount=1; pi.pSwapchains=&swapchain_; pi.pImageIndices=&imageIndex_;
      std::lock_guard<std::mutex> l(queueMu_); const VkResult r=vkQueuePresentKHR(queue_,&pi); if(r==VK_ERROR_OUT_OF_DATE_KHR||r==VK_SUBOPTIMAL_KHR) scDirty_=true; }
    frameActive_=false; cmd_=VK_NULL_HANDLE;
  }

  // ---------------------------------------------------------------- readback (outside frames)
  bool readbackDrawable(std::vector<uint8_t>& out,uint32_t& w,uint32_t& h) override{
    if(swapchain_||frameActive_||offscreenLayout_==VK_IMAGE_LAYOUT_UNDEFINED) return false; vkDeviceWaitIdle(dev_); w=drawExtent_.width; h=drawExtent_.height; return readImage(offscreen_,VK_IMAGE_ASPECT_COLOR_BIT,0,0,w,h,4,offscreenLayout_,out);
  }
  bool readbackTexture(TextureHandle th,uint32_t level,uint32_t slice,std::vector<uint8_t>& out,uint32_t& w,uint32_t& h) override{
    Tex* t=tex(th); if(!t||frameActive_||level>=t->levels||slice>=t->layers) return false; vkDeviceWaitIdle(dev_); w=std::max(1u,t->w>>level); h=std::max(1u,t->h>>level);
    const VkImageLayout rl=t->aspect==VK_IMAGE_ASPECT_DEPTH_BIT?VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:kShaderRead; return readImage(t->image,t->aspect,level,slice,w,h,0,rl,out,t->pf);
  }
  bool readbackBuffer(BufferHandle h,size_t off,size_t size,void* out) override{ Buf* b=buf(h); if(!b||frameActive_||off+size>b->size) return false; vkDeviceWaitIdle(dev_); std::memcpy(out,(char*)b->mem.mapped+off,size); return true; }
private:
  static constexpr uint32_t kTagMask=0xC0000000u, kPipeTag=0x00000000u, kBufferTag=0x40000000u, kTextureTag=0x80000000u, kSamplerTag=0xC0000000u;
  static uint32_t idx(Handle h,uint32_t tag){ return (h.valid()&&(h.id&kTagMask)==tag)?(h.id&~kTagMask)-1:0xFFFFFFFFu; }
  Buf* buf(BufferHandle h){ uint32_t i=idx(h,kBufferTag); return i<buffers_.items.size()&&buffers_.items[i].live?&buffers_.items[i]:nullptr; }
  Tex* tex(TextureHandle h){ uint32_t i=idx(h,kTextureTag); return i<textures_.items.size()&&textures_.items[i].live?&textures_.items[i]:nullptr; }
  Pipe* pipe(PipelineHandle h){ uint32_t i=idx(h,kPipeTag); return i<pipes_.items.size()&&pipes_.items[i].live?&pipes_.items[i]:nullptr; }
  void note(const std::string& m){ std::fprintf(stderr,"NEXUS Vulkan: %s\n",m.c_str()); std::lock_guard<std::mutex> l(diagMu_); diag_.push_back(m); }
  void defer(std::function<void()> fn){ if(frames_.empty()) fn(); else frames_[curSlot_].graveyard.push_back(std::move(fn)); }
  bool canBlit(VkFormat f){ VkFormatProperties p; vkGetPhysicalDeviceFormatProperties(phys_,f,&p); const VkFormatFeatureFlags n=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT; return (p.optimalTilingFeatures&n)==n; }
  bool makeBuffer(size_t size,VkBufferUsageFlags usage,VkBuffer& b,MemAlloc& m){
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size=size; bi.usage=usage; bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE; if(vkCreateBuffer(dev_,&bi,nullptr,&b)!=VK_SUCCESS) return false;
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev_,b,&mr); const VkMemoryPropertyFlags hv=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if(!mem_.allocate(mr,hv,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,true,m)){ vkDestroyBuffer(dev_,b,nullptr); b=VK_NULL_HANDLE; note("buffer memory allocation failed"); return false; }
    vkBindBufferMemory(dev_,b,m.memory,m.offset); return true;
  }
  void freeBuffer(VkBuffer b,const MemAlloc& m){ if(b) vkDestroyBuffer(dev_,b,nullptr); mem_.free(m); }
  void destroyTex(Tex& t){ for(auto& kv:t.att) vkDestroyImageView(dev_,kv.second,nullptr); t.att.clear(); if(t.view) vkDestroyImageView(dev_,t.view,nullptr); if(t.image) vkDestroyImage(dev_,t.image,nullptr); mem_.free(t.mem); t.view=VK_NULL_HANDLE; t.image=VK_NULL_HANDLE; }
  VkImageView makeView(const Tex& t,uint32_t l0,uint32_t lc,uint32_t a0,uint32_t ac,bool cube){
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image=t.image; vi.viewType=cube?VK_IMAGE_VIEW_TYPE_CUBE:VK_IMAGE_VIEW_TYPE_2D; vi.format=t.format; vi.subresourceRange={t.aspect,l0,lc,a0,ac};
    VkImageView v=VK_NULL_HANDLE; if(vkCreateImageView(dev_,&vi,nullptr,&v)!=VK_SUCCESS) return VK_NULL_HANDLE; return v; }
  VkImageView attView(Tex& t,uint32_t level,uint32_t slice){
    if(level>=t.levels||slice>=t.layers) return VK_NULL_HANDLE; const uint32_t key=level*8+slice; auto it=t.att.find(key); if(it!=t.att.end()) return it->second;
    VkImageView v=makeView(t,level,1,slice,1,false); if(v) t.att[key]=v; return v; }
  VkShaderModule module(const std::string& name,const ShaderLibrary::Module& m){
    auto it=modules_.find(name); if(it!=modules_.end()) return it->second; VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; si.codeSize=m.words.size()*4; si.pCode=m.words.data();
    VkShaderModule sm=VK_NULL_HANDLE; if(vkCreateShaderModule(dev_,&si,nullptr,&sm)!=VK_SUCCESS){ note("vkCreateShaderModule failed for "+name); return VK_NULL_HANDLE; } modules_[name]=sm; return sm; }
  template<class F> void oneShot(F&& fn){
    std::lock_guard<std::mutex> l(queueMu_); VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ai.commandPool=oneShotPool_; ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount=1; VkCommandBuffer c; vkAllocateCommandBuffers(dev_,&ai,&c);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(c,&bi); fn(c); vkEndCommandBuffer(c);
    VkCommandBufferSubmitInfo cs{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}; cs.commandBuffer=c; VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.commandBufferInfoCount=1; si.pCommandBufferInfos=&cs;
    vkResetFences(dev_,1,&oneShotFence_); vkQueueSubmit2(queue_,1,&si,oneShotFence_); vkWaitForFences(dev_,1,&oneShotFence_,VK_TRUE,UINT64_MAX); vkFreeCommandBuffers(dev_,oneShotPool_,1,&c);
  }
  // Blit chain from mip 0; all subresources are in the SHADER_READ invariant before and after.
  void recordMips(VkCommandBuffer c,Tex& t){
    const uint32_t n=t.levels,L=t.layers; VkImageMemoryBarrier2 b[2]={imageBarrier(t.image,t.aspect,0,1,0,L,kShaderRead,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL),imageBarrier(t.image,t.aspect,1,n-1,0,L,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)}; barriers(c,b,2);
    int32_t w=(int32_t)t.w,h=(int32_t)t.h;
    for(uint32_t i=1;i<n;i++){
      const int32_t nw=std::max(1,w/2),nh=std::max(1,h/2); VkImageBlit r{}; r.srcSubresource={t.aspect,i-1,0,L}; r.srcOffsets[1]={w,h,1}; r.dstSubresource={t.aspect,i,0,L}; r.dstOffsets[1]={nw,nh,1};
      vkCmdBlitImage(c,t.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,t.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r,VK_FILTER_LINEAR);
      if(i<n-1){ VkImageMemoryBarrier2 s=imageBarrier(t.image,t.aspect,i,1,0,L,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); barriers(c,&s,1); }
      w=nw; h=nh; }
    VkImageMemoryBarrier2 e[2]={imageBarrier(t.image,t.aspect,0,n-1,0,L,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,kShaderRead),imageBarrier(t.image,t.aspect,n-1,1,0,L,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,kShaderRead)}; barriers(c,e,2);
  }
  bool readImage(VkImage img,VkImageAspectFlags asp,uint32_t level,uint32_t slice,uint32_t w,uint32_t h,uint32_t bpp,VkImageLayout layout,std::vector<uint8_t>& out,PixelFormat pf=PixelFormat::Invalid){
    const size_t bytes=bpp?(size_t)w*h*bpp:levelBytes(pf,w,h); Buf st; st.size=bytes; if(!makeBuffer(bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT,st.buffer,st.mem)) return false;
    oneShot([&](VkCommandBuffer c){ VkImageMemoryBarrier2 a=imageBarrier(img,asp,level,1,slice,1,layout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); barriers(c,&a,1);
      VkBufferImageCopy r{}; r.imageSubresource={asp,level,slice,1}; r.imageExtent={w,h,1}; vkCmdCopyImageToBuffer(c,img,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,st.buffer,1,&r);
      VkImageMemoryBarrier2 z=imageBarrier(img,asp,level,1,slice,1,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,layout); barriers(c,&z,1); });
    out.assign((uint8_t*)st.mem.mapped,(uint8_t*)st.mem.mapped+bytes); freeBuffer(st.buffer,st.mem); return true;
  }
  // ---- descriptor / binding state ----
  void resetBindings(){ for(auto& b:bind_) b=SlotBuf{}; for(auto& v:texView_) v=VK_NULL_HANDLE; for(auto& s:sampler_) s=VK_NULL_HANDLE; dirty_=true; }
  bool ringAlloc(const void* data,size_t n,SlotBuf& out){
    if(!n||!data) return false; Frame& f=frames_[curSlot_]; const size_t a=std::max<size_t>(256,props_.limits.minStorageBufferOffsetAlignment), sz=(n+a-1)/a*a;
    while(f.ringIdx<f.ring.size()&&f.ring[f.ringIdx].used+sz>f.ring[f.ringIdx].size) f.ringIdx++;
    if(f.ringIdx>=f.ring.size()){ RingBlock rb; rb.size=std::max<size_t>(1u<<20,sz); if(!makeBuffer(rb.size,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,rb.buffer,rb.mem)) return false; f.ring.push_back(rb); f.ringIdx=f.ring.size()-1; }
    RingBlock& r=f.ring[f.ringIdx]; std::memcpy((char*)r.mem.mapped+r.used,data,n); out={r.buffer,(VkDeviceSize)r.used,(VkDeviceSize)sz}; r.used+=sz; return true;
  }
  VkDescriptorSet allocSet(){
    Frame& f=frames_[curSlot_];
    for(;;){
      if(f.dpoolIdx>=f.dpools.size()){
        const VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,32*1024},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,16*1024},{VK_DESCRIPTOR_TYPE_SAMPLER,16*1024}};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pi.maxSets=1024; pi.poolSizeCount=3; pi.pPoolSizes=ps; VkDescriptorPool p; if(vkCreateDescriptorPool(dev_,&pi,nullptr,&p)!=VK_SUCCESS) return VK_NULL_HANDLE; f.dpools.push_back(p); }
      VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; ai.descriptorPool=f.dpools[f.dpoolIdx]; ai.descriptorSetCount=1; ai.pSetLayouts=&setLayout_; VkDescriptorSet s;
      const VkResult r=vkAllocateDescriptorSets(dev_,&ai,&s); if(r==VK_SUCCESS) return s; if(r==VK_ERROR_OUT_OF_POOL_MEMORY||r==VK_ERROR_FRAGMENTED_POOL){ f.dpoolIdx++; continue; } return VK_NULL_HANDLE; }
  }
  bool isStreamSlot(uint32_t slot)const{ return inPass_&&curPipe_&&!curPipe_->compute&&((curPipe_->layout!=VertexLayout::None&&slot==0)||(curPipe_->layout==VertexLayout::MeshSkinned&&slot==8)); }
  void flush(VkPipelineBindPoint bp){
    if(!dirty_) return; VkDescriptorSet set=allocSet(); if(!set){ note("descriptor set allocation failed"); return; }
    VkDescriptorBufferInfo bi[32]; VkDescriptorImageInfo ii[16], si[16]; VkWriteDescriptorSet w[kBindings]{}; const uint32_t al=(uint32_t)props_.limits.minStorageBufferOffsetAlignment;
    for(uint32_t k=0;k<32;k++){ SlotBuf s=bind_[k]; if(!s.buffer||(k<kSlots&&isStreamSlot(k))||(al&&s.offset%al)){ s={dummyBuf_,0,VK_WHOLE_SIZE}; } bi[k]={s.buffer,s.offset,s.range};
      w[k]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,k,0,1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,nullptr,&bi[k],nullptr}; }
    for(uint32_t k=0;k<kSlots;k++){ VkImageView v=texView_[k]?texView_[k]:((k==8||k==9)?dummyCubeView_:dummyView_); ii[k]={VK_NULL_HANDLE,v,kShaderRead};
      w[kBindTexture+k]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,kBindTexture+k,0,1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&ii[k],nullptr,nullptr};
      si[k]={sampler_[k]?sampler_[k]:dummySampler_,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_UNDEFINED}; w[kBindSampler+k]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,kBindSampler+k,0,1,VK_DESCRIPTOR_TYPE_SAMPLER,&si[k],nullptr,nullptr}; }
    vkUpdateDescriptorSets(dev_,kBindings,w,0,nullptr); vkCmdBindDescriptorSets(cmd_,bp,pipeLayout_,0,1,&set,0,nullptr); dirty_=false;
  }
  bool prepareDraw(){
    if(!inPass_||!curPipe_) return false; flush(VK_PIPELINE_BIND_POINT_GRAPHICS);
    auto bindStream=[&](uint32_t slot)->bool{ const SlotBuf& s=bind_[slot]; if(!s.buffer) return false; vkCmdBindVertexBuffers(cmd_,slot,1,&s.buffer,&s.offset); return true; };
    if(curPipe_->layout!=VertexLayout::None&&!bindStream(0)) return false; if(curPipe_->layout==VertexLayout::MeshSkinned&&!bindStream(8)) return false; return true;
  }
  // ---- init helpers ----
  bool createInstance(std::string* err){
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.pApplicationName="Nexus"; ai.pEngineName="Nexus Engine"; ai.apiVersion=VK_API_VERSION_1_3;
    std::vector<const char*> ext; for(auto& e:desc_.instanceExtensions) ext.push_back(e.c_str()); std::vector<const char*> layers;
    uint32_t n=0; vkEnumerateInstanceExtensionProperties(nullptr,&n,nullptr); std::vector<VkExtensionProperties> ep(n); vkEnumerateInstanceExtensionProperties(nullptr,&n,ep.data());
    auto hasExt=[&](const char* s){ for(auto& e:ep) if(!std::strcmp(e.extensionName,s)) return true; return false; };
    if(desc_.enableValidation){ uint32_t ln=0; vkEnumerateInstanceLayerProperties(&ln,nullptr); std::vector<VkLayerProperties> lp(ln); vkEnumerateInstanceLayerProperties(&ln,lp.data());
      for(auto& l:lp) if(!std::strcmp(l.layerName,"VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
      if(!layers.empty()&&hasExt(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)){ ext.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME); debugUtils_=true; } else note("validation requested but VK_LAYER_KHRONOS_validation is not installed"); }
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ci.pApplicationInfo=&ai; ci.enabledExtensionCount=(uint32_t)ext.size(); ci.ppEnabledExtensionNames=ext.data(); ci.enabledLayerCount=(uint32_t)layers.size(); ci.ppEnabledLayerNames=layers.data();
    const VkResult r=vkCreateInstance(&ci,nullptr,&instance_); if(r!=VK_SUCCESS){ if(err) *err="vkCreateInstance failed ("+std::to_string((int)r)+"): no Vulkan loader/ICD?"; return false; }
    if(debugUtils_){ auto fn=(PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance_,"vkCreateDebugUtilsMessengerEXT"); if(fn){ VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
      mi.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; mi.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT; mi.pfnUserCallback=debugCb; mi.pUserData=this; fn(instance_,&mi,nullptr,&messenger_); } }
    return true;
  }
  bool pickDevice(std::string* err){
    uint32_t n=0; vkEnumeratePhysicalDevices(instance_,&n,nullptr); if(!n){ if(err) *err="no Vulkan physical device"; return false; } std::vector<VkPhysicalDevice> pds(n); vkEnumeratePhysicalDevices(instance_,&n,pds.data()); int best=-1;
    for(VkPhysicalDevice pd:pds){
      VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(pd,&p); if(p.apiVersion<VK_API_VERSION_1_3) continue; if(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU&&!desc_.allowSoftware) continue;
      VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&f13}; vkGetPhysicalDeviceFeatures2(pd,&f2); if(!f13.dynamicRendering||!f13.synchronization2) continue;
      uint32_t qn=0; vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,nullptr); std::vector<VkQueueFamilyProperties> qs(qn); vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,qs.data()); int fam=-1;
      for(uint32_t i=0;i<qn;i++) if((qs[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)&&(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){ fam=(int)i; break; } if(fam<0) continue;
      int score=p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?4000:p.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU?3000:p.deviceType==VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU?2000:p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU?1000:0;
      if(!desc_.preferredDeviceName.empty()&&std::string(p.deviceName).find(desc_.preferredDeviceName)!=std::string::npos) score+=10000;
      if(score>best){ best=score; phys_=pd; props_=p; family_=(uint32_t)fam; timestamps_=p.limits.timestampComputeAndGraphics&&qs[fam].timestampValidBits>0; } }
    if(best<0){ if(err) *err="no Vulkan 1.3 device with dynamicRendering + synchronization2"; return false; } return true;
  }
  bool createDevice(std::string* err){
    VkPhysicalDeviceFeatures sup; vkGetPhysicalDeviceFeatures(phys_,&sup); features_=VkPhysicalDeviceFeatures{}; features_.samplerAnisotropy=sup.samplerAnisotropy; features_.textureCompressionETC2=sup.textureCompressionETC2; features_.textureCompressionASTC_LDR=sup.textureCompressionASTC_LDR;
    anisotropy_=sup.samplerAnisotropy==VK_TRUE; VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; f13.dynamicRendering=VK_TRUE; f13.synchronization2=VK_TRUE;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&f13}; f2.features=features_; const float prio=1.f; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex=family_; qi.queueCount=1; qi.pQueuePriorities=&prio;
    std::vector<const char*> ext; if(desc_.surface) ext.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&f2}; di.queueCreateInfoCount=1; di.pQueueCreateInfos=&qi; di.enabledExtensionCount=(uint32_t)ext.size(); di.ppEnabledExtensionNames=ext.data();
    if(vkCreateDevice(phys_,&di,nullptr,&dev_)!=VK_SUCCESS){ if(err) *err="vkCreateDevice failed"; return false; } return true;
  }
  bool createLayouts(std::string* err){
    VkDescriptorSetLayoutBinding b[kBindings]{}; const VkShaderStageFlags st=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_COMPUTE_BIT;
    for(uint32_t i=0;i<kBindings;i++){ b[i].binding=i; b[i].descriptorCount=1; b[i].stageFlags=st; b[i].descriptorType=i<32?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:(i<kBindSampler?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:VK_DESCRIPTOR_TYPE_SAMPLER); }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.bindingCount=kBindings; li.pBindings=b; if(vkCreateDescriptorSetLayout(dev_,&li,nullptr,&setLayout_)!=VK_SUCCESS){ if(err) *err="descriptor set layout failed"; return false; }
    VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,16}; VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pi.setLayoutCount=1; pi.pSetLayouts=&setLayout_; pi.pushConstantRangeCount=1; pi.pPushConstantRanges=&pc;
    if(vkCreatePipelineLayout(dev_,&pi,nullptr,&pipeLayout_)!=VK_SUCCESS){ if(err) *err="pipeline layout failed"; return false; } return true;
  }
  bool createDummies(){
    if(!makeBuffer(4096,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,dummyBuf_,dummyMem_)) return false; std::memset(dummyMem_.mapped,0,4096);
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.magFilter=si.minFilter=VK_FILTER_NEAREST; si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; si.maxAnisotropy=1; if(vkCreateSampler(dev_,&si,nullptr,&dummySampler_)!=VK_SUCCESS) return false;
    const uint32_t white=0xFFFFFFFFu; TextureDesc d; d.width=d.height=1; d.format=PixelFormat::RGBA8Unorm; d.initialData=&white; TextureHandle a=createTexture(d); d.type=TextureType::Cube; d.renderTarget=true; TextureHandle c=createTexture(d);   // cube dummy: render target so it needs no upload (contents undefined but valid)
    Tex* ta=tex(a); Tex* tc=tex(c); if(!ta||!tc) return false; dummyView_=ta->view; dummyCubeView_=tc->view; dummyTex_[0]=a; dummyTex_[1]=c; return true;
  }
  bool createOffscreen(uint32_t w,uint32_t h){
    destroyOffscreen(); VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType=VK_IMAGE_TYPE_2D; ci.format=drawableFormat_; ci.extent={w,h,1}; ci.mipLevels=ci.arrayLayers=1; ci.samples=VK_SAMPLE_COUNT_1_BIT; ci.tiling=VK_IMAGE_TILING_OPTIMAL;
    ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT; ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; if(vkCreateImage(dev_,&ci,nullptr,&offscreen_)!=VK_SUCCESS) return false;
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev_,offscreen_,&mr); if(!mem_.allocate(mr,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,false,offscreenMem_)) return false; vkBindImageMemory(dev_,offscreen_,offscreenMem_.memory,offscreenMem_.offset);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image=offscreen_; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=drawableFormat_; vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}; if(vkCreateImageView(dev_,&vi,nullptr,&offscreenView_)!=VK_SUCCESS) return false;
    offscreenLayout_=VK_IMAGE_LAYOUT_UNDEFINED; drawExtent_={w,h}; return true;
  }
  void destroyOffscreen(){ if(offscreenView_) vkDestroyImageView(dev_,offscreenView_,nullptr); if(offscreen_) vkDestroyImage(dev_,offscreen_,nullptr); mem_.free(offscreenMem_); offscreenView_=VK_NULL_HANDLE; offscreen_=VK_NULL_HANDLE; offscreenMem_=MemAlloc{}; }
  bool ensureDrawableDepth(VkExtent2D ext){
    if(depthImage_&&depthExt_.width==ext.width&&depthExt_.height==ext.height) return true;
    if(depthView_) vkDestroyImageView(dev_,depthView_,nullptr); if(depthImage_) vkDestroyImage(dev_,depthImage_,nullptr); mem_.free(depthMem_); depthView_=VK_NULL_HANDLE; depthImage_=VK_NULL_HANDLE;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType=VK_IMAGE_TYPE_2D; ci.format=VK_FORMAT_D32_SFLOAT; ci.extent={ext.width,ext.height,1}; ci.mipLevels=ci.arrayLayers=1; ci.samples=VK_SAMPLE_COUNT_1_BIT; ci.tiling=VK_IMAGE_TILING_OPTIMAL;
    ci.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; if(vkCreateImage(dev_,&ci,nullptr,&depthImage_)!=VK_SUCCESS) return false;
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev_,depthImage_,&mr); if(!mem_.allocate(mr,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,false,depthMem_)) return false; vkBindImageMemory(dev_,depthImage_,depthMem_.memory,depthMem_.offset);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image=depthImage_; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=VK_FORMAT_D32_SFLOAT; vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1}; if(vkCreateImageView(dev_,&vi,nullptr,&depthView_)!=VK_SUCCESS) return false;
    depthExt_=ext; return true;
  }
  bool acquireDrawable(){
    if(drawableAcquired_) return true;
    if(!swapchain_){ drawImage_=offscreen_; drawView_=offscreenView_; drawLayout_=offscreenLayout_; drawableAcquired_=true; return offscreen_!=VK_NULL_HANDLE; }
    // UNVERIFIED (no display here): swapchain acquire. On OUT_OF_DATE the swapchain is rebuilt once and the acquire retried.
    for(int attempt=0;attempt<2;attempt++){
      if(scDirty_){ vkDeviceWaitIdle(dev_); createSwapchain(scW_,scH_); }
      const VkResult r=vkAcquireNextImageKHR(dev_,swapchain_,UINT64_MAX,frames_[curSlot_].acquireSem,VK_NULL_HANDLE,&imageIndex_);
      if(r==VK_SUCCESS||r==VK_SUBOPTIMAL_KHR){ drawImage_=scImages_[imageIndex_]; drawView_=scViews_[imageIndex_]; drawLayout_=scLayouts_[imageIndex_]; drawExtent_=scExtent_; drawableAcquired_=true; return true; }
      if(r==VK_ERROR_OUT_OF_DATE_KHR){ scDirty_=true; continue; } break; }
    return false;
  }
  bool createSwapchain(uint32_t w,uint32_t h){   // UNVERIFIED on a display
    if(!surface_){ surface_=desc_.surface(instance_); if(!surface_) return false; VkBool32 ok=VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(phys_,family_,surface_,&ok); if(!ok) return false; }
    VkSurfaceCapabilitiesKHR caps; vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_,surface_,&caps); uint32_t fn=0; vkGetPhysicalDeviceSurfaceFormatsKHR(phys_,surface_,&fn,nullptr); std::vector<VkSurfaceFormatKHR> fm(fn); vkGetPhysicalDeviceSurfaceFormatsKHR(phys_,surface_,&fn,fm.data());
    VkSurfaceFormatKHR sel=fm.empty()?VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_SRGB,VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}:fm[0]; for(auto& f:fm) if(f.format==VK_FORMAT_B8G8R8A8_SRGB&&f.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) sel=f;
    VkExtent2D ext=caps.currentExtent.width!=0xFFFFFFFFu?caps.currentExtent:VkExtent2D{std::max(caps.minImageExtent.width,std::min(caps.maxImageExtent.width,w)),std::max(caps.minImageExtent.height,std::min(caps.maxImageExtent.height,h))};
    uint32_t cnt=caps.minImageCount+1; if(caps.maxImageCount&&cnt>caps.maxImageCount) cnt=caps.maxImageCount;
    VkSwapchainCreateInfoKHR si{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR}; si.surface=surface_; si.minImageCount=cnt; si.imageFormat=sel.format; si.imageColorSpace=sel.colorSpace; si.imageExtent=ext; si.imageArrayLayers=1; si.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    si.preTransform=caps.currentTransform; si.compositeAlpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; si.presentMode=VK_PRESENT_MODE_FIFO_KHR; si.clipped=VK_TRUE; si.oldSwapchain=swapchain_; if(!(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) si.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VkSwapchainKHR sc; if(vkCreateSwapchainKHR(dev_,&si,nullptr,&sc)!=VK_SUCCESS) return false; destroySwapchainViews(); if(swapchain_) vkDestroySwapchainKHR(dev_,swapchain_,nullptr); swapchain_=sc; drawableFormat_=sel.format; scExtent_=ext; scW_=w; scH_=h; scDirty_=false;
    uint32_t in=0; vkGetSwapchainImagesKHR(dev_,swapchain_,&in,nullptr); scImages_.resize(in); vkGetSwapchainImagesKHR(dev_,swapchain_,&in,scImages_.data()); scViews_.resize(in); scLayouts_.assign(in,VK_IMAGE_LAYOUT_UNDEFINED); scRenderDone_.resize(in);
    for(uint32_t i=0;i<in;i++){ VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image=scImages_[i]; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=sel.format; vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}; vkCreateImageView(dev_,&vi,nullptr,&scViews_[i]);
      VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(dev_,&ci,nullptr,&scRenderDone_[i]); }
    drawExtent_=ext; return true;
  }
  void destroySwapchainViews(){ for(auto v:scViews_) vkDestroyImageView(dev_,v,nullptr); for(auto s:scRenderDone_) vkDestroySemaphore(dev_,s,nullptr); scViews_.clear(); scRenderDone_.clear(); }
  void shutdown(){
    if(dev_){ vkDeviceWaitIdle(dev_);
      for(Frame& f:frames_){ for(auto& fn:f.graveyard) fn(); f.graveyard.clear(); for(auto p:f.dpools) vkDestroyDescriptorPool(dev_,p,nullptr); for(auto& r:f.ring) freeBuffer(r.buffer,r.mem); if(f.queries) vkDestroyQueryPool(dev_,f.queries,nullptr);
        if(f.acquireSem) vkDestroySemaphore(dev_,f.acquireSem,nullptr); if(f.fence) vkDestroyFence(dev_,f.fence,nullptr); if(f.pool) vkDestroyCommandPool(dev_,f.pool,nullptr); }
      for(auto& b:buffers_.items) if(b.live) freeBuffer(b.buffer,b.mem); for(auto& t:textures_.items) if(t.live) destroyTex(t); for(auto& s:samplers_.items) if(s.live) vkDestroySampler(dev_,s.s,nullptr); for(auto& p:pipes_.items) if(p.live) vkDestroyPipeline(dev_,p.pipeline,nullptr);
      for(auto& m:modules_) vkDestroyShaderModule(dev_,m.second,nullptr); if(dummySampler_) vkDestroySampler(dev_,dummySampler_,nullptr); freeBuffer(dummyBuf_,dummyMem_);
      if(oneShotFence_) vkDestroyFence(dev_,oneShotFence_,nullptr); if(oneShotPool_) vkDestroyCommandPool(dev_,oneShotPool_,nullptr); if(pipeLayout_) vkDestroyPipelineLayout(dev_,pipeLayout_,nullptr); if(setLayout_) vkDestroyDescriptorSetLayout(dev_,setLayout_,nullptr);
      destroyOffscreen(); if(depthView_) vkDestroyImageView(dev_,depthView_,nullptr); if(depthImage_) vkDestroyImage(dev_,depthImage_,nullptr); mem_.free(depthMem_);
      destroySwapchainViews(); if(swapchain_) vkDestroySwapchainKHR(dev_,swapchain_,nullptr); mem_.destroyAll(); vkDestroyDevice(dev_,nullptr); dev_=VK_NULL_HANDLE; }
    if(instance_){ if(surface_) vkDestroySurfaceKHR(instance_,surface_,nullptr); if(messenger_){ auto fn=(PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance_,"vkDestroyDebugUtilsMessengerEXT"); if(fn) fn(instance_,messenger_,nullptr); } vkDestroyInstance(instance_,nullptr); instance_=VK_NULL_HANDLE; }
  }

  VulkanDeviceDesc desc_; uint32_t nFrames_=2, family_=0; VkInstance instance_=VK_NULL_HANDLE; VkDebugUtilsMessengerEXT messenger_=VK_NULL_HANDLE; bool debugUtils_=false; VkPhysicalDevice phys_=VK_NULL_HANDLE; VkPhysicalDeviceProperties props_{}; VkPhysicalDeviceFeatures features_{};
  VkDevice dev_=VK_NULL_HANDLE; VkQueue queue_=VK_NULL_HANDLE; bool timestamps_=false, anisotropy_=false; MemoryAllocator mem_; ShaderLibrary shaders_; std::unordered_map<std::string,VkShaderModule> modules_;
  VkDescriptorSetLayout setLayout_=VK_NULL_HANDLE; VkPipelineLayout pipeLayout_=VK_NULL_HANDLE; VkCommandPool oneShotPool_=VK_NULL_HANDLE; VkFence oneShotFence_=VK_NULL_HANDLE; std::mutex queueMu_;
  Slots<Buf> buffers_; Slots<Tex> textures_; Slots<Samp> samplers_; Slots<Pipe> pipes_; std::vector<Frame> frames_; uint32_t nextSlot_=0, curSlot_=0; bool frameActive_=false, inPass_=false, inCompute_=false; VkCommandBuffer cmd_=VK_NULL_HANDLE;
  VkBuffer dummyBuf_=VK_NULL_HANDLE; MemAlloc dummyMem_; VkSampler dummySampler_=VK_NULL_HANDLE; VkImageView dummyView_=VK_NULL_HANDLE, dummyCubeView_=VK_NULL_HANDLE; TextureHandle dummyTex_[2];
  // drawable
  VkFormat drawableFormat_=VK_FORMAT_B8G8R8A8_SRGB; VkExtent2D drawExtent_{}; VkImage offscreen_=VK_NULL_HANDLE; VkImageView offscreenView_=VK_NULL_HANDLE; MemAlloc offscreenMem_; VkImageLayout offscreenLayout_=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImage depthImage_=VK_NULL_HANDLE; VkImageView depthView_=VK_NULL_HANDLE; MemAlloc depthMem_; VkExtent2D depthExt_{}; VkImage drawImage_=VK_NULL_HANDLE; VkImageView drawView_=VK_NULL_HANDLE; VkImageLayout drawLayout_=VK_IMAGE_LAYOUT_UNDEFINED; bool drawableAcquired_=false;
  VkSurfaceKHR surface_=VK_NULL_HANDLE; VkSwapchainKHR swapchain_=VK_NULL_HANDLE; std::vector<VkImage> scImages_; std::vector<VkImageView> scViews_; std::vector<VkImageLayout> scLayouts_; std::vector<VkSemaphore> scRenderDone_; VkExtent2D scExtent_{}; uint32_t scW_=0,scH_=0,imageIndex_=0; bool scDirty_=false;
  // pass state
  std::vector<EndAtt> ends_; VkExtent2D passExt_{}; Pipe* curPipe_=nullptr; SlotBuf bind_[2*kSlots]; VkImageView texView_[kSlots]{}; VkSampler sampler_[kSlots]{}; bool dirty_=true;
  std::atomic<float> gpuMs_{0.f}; mutable std::mutex diagMu_; std::vector<std::string> diag_; std::atomic<size_t> validationErrors_{0};
  friend VKAPI_ATTR VkBool32 VKAPI_CALL debugCb(VkDebugUtilsMessageSeverityFlagBitsEXT,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT*,void*);
};
VKAPI_ATTR VkBool32 VKAPI_CALL debugCb(VkDebugUtilsMessageSeverityFlagBitsEXT sev,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* d,void* user){
  static_cast<VulkanDevice*>(user)->noteValidation((sev&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)!=0,d->pMessage); return VK_FALSE; }
}
std::unique_ptr<IVulkanDevice> createVulkanDevice(const VulkanDeviceDesc& d,std::string* error){
  auto dev=std::make_unique<VulkanDevice>(); std::string e; if(!dev->init(d,&e)){ if(error) *error=e; return nullptr; } return dev;
}
}
