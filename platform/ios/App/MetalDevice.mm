// Metal backend (Stage 3.2). UNVERIFIED: written on Linux, never compiled. First real checks: CI job `ios-app`
// (iOS build) and `metal-tests` (platform/macos/MetalRenderTests.mm runs the renderer on a real GPU, headless).
#import "MetalDevice.h"
#include <TargetConditionals.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>
using namespace nx::rhi;
namespace {
constexpr uint32_t kFramesInFlight = 3;
MTLPixelFormat toMTL(PixelFormat f,MTLPixelFormat drawable){
  switch(f){
    case PixelFormat::RGBA8Unorm: return MTLPixelFormatRGBA8Unorm; case PixelFormat::RGBA8Unorm_sRGB: return MTLPixelFormatRGBA8Unorm_sRGB;
    case PixelFormat::BGRA8Unorm: return MTLPixelFormatBGRA8Unorm; case PixelFormat::RGBA16Float: return MTLPixelFormatRGBA16Float;
    case PixelFormat::RG16Float: return MTLPixelFormatRG16Float; case PixelFormat::R16Float: return MTLPixelFormatR16Float;
    case PixelFormat::R8Unorm: return MTLPixelFormatR8Unorm; case PixelFormat::Depth32Float: return MTLPixelFormatDepth32Float;
    case PixelFormat::Drawable: return drawable; case PixelFormat::Invalid: return MTLPixelFormatInvalid;
    // Stage 10.2 (UNVERIFIED on device): ETC2/EAC and ASTC LDR are available on every Apple GPU family 2+ (A8 and later)
    case PixelFormat::ETC2_RGB8: return MTLPixelFormatETC2_RGB8; case PixelFormat::ETC2_RGB8_sRGB: return MTLPixelFormatETC2_RGB8_sRGB;
    case PixelFormat::ETC2_RGBA8: return MTLPixelFormatEAC_RGBA8; case PixelFormat::ETC2_RGBA8_sRGB: return MTLPixelFormatEAC_RGBA8_sRGB;
    case PixelFormat::ASTC_4x4: return MTLPixelFormatASTC_4x4_LDR; case PixelFormat::ASTC_4x4_sRGB: return MTLPixelFormatASTC_4x4_sRGB;
    case PixelFormat::ASTC_6x6: return MTLPixelFormatASTC_6x6_LDR; case PixelFormat::ASTC_6x6_sRGB: return MTLPixelFormatASTC_6x6_sRGB;
    case PixelFormat::ASTC_8x8: return MTLPixelFormatASTC_8x8_LDR; case PixelFormat::ASTC_8x8_sRGB: return MTLPixelFormatASTC_8x8_sRGB; }
  return MTLPixelFormatInvalid;
}
MTLSamplerMinMagFilter toMTL(Filter f){ return f==Filter::Nearest?MTLSamplerMinMagFilterNearest:MTLSamplerMinMagFilterLinear; }
MTLSamplerAddressMode toMTL(AddressMode a){
  switch(a){ case AddressMode::Repeat: return MTLSamplerAddressModeRepeat; case AddressMode::ClampToEdge: return MTLSamplerAddressModeClampToEdge;
             case AddressMode::MirrorRepeat: return MTLSamplerAddressModeMirrorRepeat; }
  return MTLSamplerAddressModeRepeat;
}
MTLCompareFunction toMTL(CompareFunction c){
  switch(c){ case CompareFunction::Never: return MTLCompareFunctionNever; case CompareFunction::Less: return MTLCompareFunctionLess;
    case CompareFunction::LessEqual: return MTLCompareFunctionLessEqual; case CompareFunction::Equal: return MTLCompareFunctionEqual;
    case CompareFunction::Greater: return MTLCompareFunctionGreater; case CompareFunction::Always: return MTLCompareFunctionAlways; }
  return MTLCompareFunctionLess;
}
MTLLoadAction toMTL(LoadAction l){ return l==LoadAction::Clear?MTLLoadActionClear:(l==LoadAction::Load?MTLLoadActionLoad:MTLLoadActionDontCare); }
MTLStoreAction toMTL(StoreAction s){ return s==StoreAction::Store?MTLStoreActionStore:MTLStoreActionDontCare; }
struct Pipe { id<MTLRenderPipelineState> state; id<MTLDepthStencilState> depth; MTLCullMode cull; id<MTLComputePipelineState> compute=nil; };   // compute pipelines (Stage 9.4) share the slot table: state == nil
template<class T> struct Slots {
  std::vector<T> items; std::vector<uint32_t> freeList;
  uint32_t add(T v){ if(!freeList.empty()){ uint32_t i=freeList.back(); freeList.pop_back(); items[i]=v; return i; } items.push_back(v); return (uint32_t)items.size()-1; }
};

class MetalDevice final : public IRenderDevice {
public:
  MetalDevice(MTKView* view,id<MTLDevice> device,uint32_t w,uint32_t h,const std::string& libPath):view_(view){
    dev_=device?device:(view&&view.device?view.device:MTLCreateSystemDefaultDevice());
    if(view_){ view_.device=dev_; view_.colorPixelFormat=MTLPixelFormatBGRA8Unorm_sRGB;   // shaders output linear, hardware encodes
               view_.depthStencilPixelFormat=MTLPixelFormatInvalid;                    // scene depth lives in engine render targets
               view_.framebufferOnly=YES; drawableFormat_=view_.colorPixelFormat; }
    else { drawableFormat_=MTLPixelFormatBGRA8Unorm_sRGB; width_=w; height_=h; }
    queue_=[dev_ newCommandQueue];
    if(!libPath.empty()){ NSError* e=nil; lib_=[dev_ newLibraryWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:libPath.c_str()]] error:&e];
      if(!lib_) note([NSString stringWithFormat:@"cannot load %s: %@",libPath.c_str(),e]); }
    else lib_=[dev_ newDefaultLibrary];
    sem_=dispatch_semaphore_create(kFramesInFlight);
    if(!view_) ensureOffscreen();
  }
  ~MetalDevice() override{ for(uint32_t i=0;i<kFramesInFlight;i++) dispatch_semaphore_wait(sem_,DISPATCH_TIME_FOREVER); }   // drain in-flight frames
  bool ok()const{ return dev_&&queue_&&lib_; }
  const char* backendName()const override{ return "Metal"; }
  DeviceCaps caps()const override{
    DeviceCaps c; c.maxAnisotropy=4;   /* 4x is plenty on a phone screen and 16x costs bandwidth */ c.framesInFlight=kFramesInFlight; c.sRGBTextures=true; c.maxColorAttachments=4; c.baseInstance=true;
    c.maxTextureSize=[dev_ supportsFamily:MTLGPUFamilyApple3]?16384:8192; c.compute=[dev_ supportsFamily:MTLGPUFamilyApple4]; c.etc2=c.astc=[dev_ supportsFamily:MTLGPUFamilyApple2];   // dispatchThreads (non-uniform groups) needs A11+
    return c;
  }
  size_t allocatedBytes()const override{ return (size_t)dev_.currentAllocatedSize; }
  float lastGpuFrameMs()const override{ return gpuMs_.load(); }

  BufferHandle createBuffer(const BufferDesc& d) override{
    id<MTLBuffer> b=d.initialData?[dev_ newBufferWithBytes:d.initialData length:d.size options:MTLResourceStorageModeShared]
                                 :[dev_ newBufferWithLength:d.size options:MTLResourceStorageModeShared];
    BufferHandle h; if(!b) return h; if(d.debugName) b.label=[NSString stringWithUTF8String:d.debugName];
    h.id=(buffers_.add(b)+1)|kBufferTag; return h;
  }
  TextureHandle createTexture(const TextureDesc& d) override{
    TextureHandle h; if(!d.width||!d.height) return h;
    const uint32_t levels=std::max(1u,d.mipLevels);
    MTLPixelFormat pf=toMTL(d.format,drawableFormat_);
    MTLTextureDescriptor* td= d.type==TextureType::Cube
      ? [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:pf size:d.width mipmapped:levels>1]
      : [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pf width:d.width height:d.height mipmapped:levels>1];
    td.mipmapLevelCount=levels;
    td.usage=MTLTextureUsageShaderRead|(d.renderTarget?MTLTextureUsageRenderTarget:0);
    td.storageMode=MTLStorageModePrivate;
    id<MTLTexture> t=[dev_ newTextureWithDescriptor:td]; if(!t) return h;
    if(d.debugName) t.label=[NSString stringWithUTF8String:d.debugName];
    const bool hasMips=d.mips!=nullptr; const uint32_t uploadLevels=hasMips?levels:(d.initialData?1:0);
    if(uploadLevels&&!d.renderTarget&&d.type==TextureType::Tex2D){
      size_t total=0; uint32_t w=d.width,hh=d.height;
      for(uint32_t l=0;l<uploadLevels;l++){ total+=levelBytes(d.format,w,hh); w=std::max(1u,w/2); hh=std::max(1u,hh/2); }
      id<MTLBuffer> staging=[dev_ newBufferWithLength:total options:MTLResourceStorageModeShared|MTLResourceCPUCacheModeWriteCombined];
      if(!staging) return h;
      id<MTLCommandBuffer> cb=[queue_ commandBuffer]; cb.label=@"TextureUpload"; id<MTLBlitCommandEncoder> bl=[cb blitCommandEncoder];
      size_t off=0; w=d.width; hh=d.height;
      for(uint32_t l=0;l<uploadLevels;l++){
        const uint8_t* src=(const uint8_t*)(hasMips?d.mips[l].data:d.initialData);
        uint32_t srcRow=hasMips?d.mips[l].bytesPerRow:d.bytesPerRow; const uint32_t row=levelRowBytes(d.format,w); if(!srcRow) srcRow=row;
        const uint32_t rows=(hh+blockDim(d.format)-1)/blockDim(d.format);                // block rows for compressed formats
        uint8_t* dst=(uint8_t*)staging.contents+off;
        for(uint32_t y=0;y<rows;y++) std::memcpy(dst+(size_t)y*row,src+(size_t)y*srcRow,row);
        [bl copyFromBuffer:staging sourceOffset:off sourceBytesPerRow:row sourceBytesPerImage:(NSUInteger)row*rows sourceSize:MTLSizeMake(w,hh,1)
                 toTexture:t destinationSlice:0 destinationLevel:l destinationOrigin:MTLOriginMake(0,0,0)];
        off+=(size_t)row*rows; w=std::max(1u,w/2); hh=std::max(1u,hh/2);
      }
      if(!hasMips&&levels>1&&d.generateMips) [bl generateMipmapsForTexture:t];
      [bl optimizeContentsForGPUAccess:t]; [bl endEncoding]; [cb commit];   // same queue -> runs before any later frame samples it
    }
    h.id=(textures_.add(t)+1)|kTextureTag; return h;
  }
  SamplerHandle createSampler(const SamplerDesc& d) override{
    MTLSamplerDescriptor* sd=[MTLSamplerDescriptor new];
    sd.minFilter=toMTL(d.minFilter); sd.magFilter=toMTL(d.magFilter);
    sd.mipFilter=d.mipFilter==Filter::Nearest?MTLSamplerMipFilterNearest:MTLSamplerMipFilterLinear;
    sd.sAddressMode=toMTL(d.addressU); sd.tAddressMode=toMTL(d.addressV); sd.rAddressMode=toMTL(d.addressV);
    sd.maxAnisotropy=std::max(1u,std::min(16u,d.maxAnisotropy));
    if(d.compare!=CompareFunction::Never) sd.compareFunction=toMTL(d.compare);       // shadow PCF (hardware 2x2 compare)
    id<MTLSamplerState> s=[dev_ newSamplerStateWithDescriptor:sd]; SamplerHandle h; if(!s) return h;
    h.id=(samplers_.add(s)+1)|kSamplerTag; return h;
  }
  PipelineHandle createPipeline(const PipelineDesc& d) override{
    PipelineHandle h;
    id<MTLFunction> vs=[lib_ newFunctionWithName:[NSString stringWithUTF8String:d.vertexFunction]];
    id<MTLFunction> fs=d.fragmentFunction?[lib_ newFunctionWithName:[NSString stringWithUTF8String:d.fragmentFunction]]:nil;
    if(!vs||(d.fragmentFunction&&!fs)){ diag_.missingFunctions++; note([NSString stringWithFormat:@"missing shader function %s / %s",d.vertexFunction,d.fragmentFunction?d.fragmentFunction:"-"]); return h; }
    MTLRenderPipelineDescriptor* pd=[MTLRenderPipelineDescriptor new]; pd.vertexFunction=vs; pd.fragmentFunction=fs;
    if(d.vertexLayout==VertexLayout::Mesh||d.vertexLayout==VertexLayout::MeshSkinned){
      MTLVertexDescriptor* vd=[MTLVertexDescriptor new];   // nx::Vertex: pos(3) normal(3) uv(2) tangent(4) uv1(2), 56 bytes
      vd.attributes[0].format=MTLVertexFormatFloat3; vd.attributes[0].offset=0;  vd.attributes[0].bufferIndex=0;
      vd.attributes[1].format=MTLVertexFormatFloat3; vd.attributes[1].offset=12; vd.attributes[1].bufferIndex=0;
      vd.attributes[2].format=MTLVertexFormatFloat2; vd.attributes[2].offset=24; vd.attributes[2].bufferIndex=0;
      vd.attributes[3].format=MTLVertexFormatFloat4; vd.attributes[3].offset=32; vd.attributes[3].bufferIndex=0;
      vd.attributes[4].format=MTLVertexFormatFloat2; vd.attributes[4].offset=48; vd.attributes[4].bufferIndex=0;
      vd.layouts[0].stride=56; vd.layouts[0].stepFunction=MTLVertexStepFunctionPerVertex;
      if(d.vertexLayout==VertexLayout::MeshSkinned){   // Stage 7 (UNVERIFIED): skin stream = ushort4 joints + float4 weights in buffer 8 (engine/render/GpuTypes.h SkinGPU, 24 bytes)
        vd.attributes[5].format=MTLVertexFormatUShort4; vd.attributes[5].offset=0; vd.attributes[5].bufferIndex=8;
        vd.attributes[6].format=MTLVertexFormatFloat4;  vd.attributes[6].offset=8; vd.attributes[6].bufferIndex=8;
        vd.layouts[8].stride=24; vd.layouts[8].stepFunction=MTLVertexStepFunctionPerVertex; }
      pd.vertexDescriptor=vd;
    }
    if(d.debugName) pd.label=[NSString stringWithUTF8String:d.debugName];
    for(uint32_t i=0;i<d.colorCount&&i<kMaxColorAttachments;i++){
      MTLRenderPipelineColorAttachmentDescriptor* ca=pd.colorAttachments[i];
      ca.pixelFormat=toMTL(d.colorFormats[i],drawableFormat_);
      ca.writeMask=d.colorWrite[i]?MTLColorWriteMaskAll:MTLColorWriteMaskNone;
      if(d.blend!=BlendMode::Opaque&&i==0){
        ca.blendingEnabled=YES; ca.rgbBlendOperation=ca.alphaBlendOperation=MTLBlendOperationAdd;
        ca.sourceRGBBlendFactor=ca.sourceAlphaBlendFactor=MTLBlendFactorOne;
        ca.destinationRGBBlendFactor=ca.destinationAlphaBlendFactor=d.blend==BlendMode::Additive?MTLBlendFactorOne:MTLBlendFactorOneMinusSourceAlpha;
      }
    }
    pd.depthAttachmentPixelFormat=toMTL(d.depthFormat,drawableFormat_);
    NSError* err=nil; id<MTLRenderPipelineState> st=[dev_ newRenderPipelineStateWithDescriptor:pd error:&err];
    if(!st){ diag_.pipelineFailures++; note([NSString stringWithFormat:@"pipeline %s: %@",d.debugName?d.debugName:"?",err]); return h; }
    MTLDepthStencilDescriptor* dd=[MTLDepthStencilDescriptor new];
    bool hasDepth=d.depthFormat!=PixelFormat::Invalid;
    dd.depthCompareFunction=(hasDepth&&d.depthTest)?toMTL(d.depthCompare):MTLCompareFunctionAlways; dd.depthWriteEnabled=hasDepth&&d.depthWrite;
    h.id=(pipes_.add({st,[dev_ newDepthStencilStateWithDescriptor:dd],d.cullBack?MTLCullModeBack:MTLCullModeNone})+1)|kPipeTag; return h;
  }
  void destroy(nx::rhi::Handle h) override{
    if(!h.valid()) return; uint32_t tag=h.id&kTagMask, i=(h.id&~kTagMask)-1;
    // Slot freed; ARC releases the object once in-flight command buffers (which retain it) complete.
    if(tag==kBufferTag&&i<buffers_.items.size()&&buffers_.items[i]){ buffers_.items[i]=nil; buffers_.freeList.push_back(i); }
    else if(tag==kTextureTag&&i<textures_.items.size()&&textures_.items[i]){ textures_.items[i]=nil; textures_.freeList.push_back(i); }
    else if(tag==kSamplerTag&&i<samplers_.items.size()&&samplers_.items[i]){ samplers_.items[i]=nil; samplers_.freeList.push_back(i); }
    else if(tag==kPipeTag&&i<pipes_.items.size()&&(pipes_.items[i].state||pipes_.items[i].compute)){ pipes_.items[i]=Pipe{nil,nil,MTLCullModeNone}; pipes_.freeList.push_back(i); }
  }
  // ---- compute (Stage 9.4, UNVERIFIED: written without a Metal toolchain) ----
  ComputePipelineHandle createComputePipeline(const ComputePipelineDesc& d) override{
    ComputePipelineHandle h; id<MTLFunction> fn=[lib_ newFunctionWithName:[NSString stringWithUTF8String:d.function]];
    if(!fn){ diag_.missingFunctions++; note([NSString stringWithFormat:@"missing compute function %s",d.function]); return h; }
    NSError* err=nil; id<MTLComputePipelineState> st=[dev_ newComputePipelineStateWithFunction:fn error:&err];
    if(!st){ diag_.pipelineFailures++; note([NSString stringWithFormat:@"compute pipeline %s: %@",d.function,err]); return h; }
    Pipe p; p.state=nil; p.depth=nil; p.cull=MTLCullModeNone; p.compute=st; h.id=(pipes_.add(p)+1)|kPipeTag; return h; }
  void beginComputePass(const char* name) override{ if(!cmd_||enc_||cenc_) return; cenc_=[cmd_ computeCommandEncoder]; if(name) cenc_.label=[NSString stringWithUTF8String:name]; }
  void setComputePipeline(ComputePipelineHandle h) override{ if(!cenc_) return; PipelineHandle ph; ph.id=h.id; Pipe* p=pipe(ph); if(!p||!p->compute) return; curCompute_=p->compute; [cenc_ setComputePipelineState:p->compute]; }
  void setComputeBuffer(BufferHandle h,size_t off,uint32_t slot) override{ id<MTLBuffer> b=buf(h); if(cenc_&&b) [cenc_ setBuffer:b offset:off atIndex:slot]; }
  void setComputeBytes(const void* d,size_t n,uint32_t slot) override{ if(cenc_) [cenc_ setBytes:d length:n atIndex:slot]; }
  void dispatchThreads(uint32_t x,uint32_t y,uint32_t z,uint32_t g) override{ if(!cenc_||!curCompute_) return; NSUInteger tg=std::max<NSUInteger>(1,std::min<NSUInteger>(g,curCompute_.maxTotalThreadsPerThreadgroup));
    [cenc_ dispatchThreads:MTLSizeMake(x,y,z) threadsPerThreadgroup:MTLSizeMake(tg,1,1)]; }   // non-uniform threadgroups: Apple GPU family 4+ (A11 and later)
  void endComputePass() override{ if(cenc_){ [cenc_ endEncoding]; cenc_=nil; curCompute_=nil; } }
  void updateBuffer(BufferHandle h,size_t off,const void* data,size_t size) override{
    id<MTLBuffer> b=buf(h); if(b&&off+size<=b.length) std::memcpy((char*)b.contents+off,data,size);
  }
  void resize(uint32_t w,uint32_t h) override{ width_=w; height_=h; if(!view_) ensureOffscreen(); }

  void beginFrame() override{
    dispatch_semaphore_wait(sem_,DISPATCH_TIME_FOREVER);      // CPU/GPU sync: at most kFramesInFlight frames queued
    cmd_=[queue_ commandBuffer]; dispatch_semaphore_t s=sem_; std::atomic<float>* ms=&gpuMs_; MetalDiagnostics* dg=&diag_; std::mutex* mu=&diagMu_;
    [cmd_ addCompletedHandler:^(id<MTLCommandBuffer> cb){
      if(cb.status==MTLCommandBufferStatusError){ std::lock_guard<std::mutex> l(*mu); dg->commandBufferErrors++;
        dg->messages.push_back(std::string("command buffer error: ")+cb.error.localizedDescription.UTF8String); }
      else if(cb.GPUEndTime>cb.GPUStartTime) ms->store((float)((cb.GPUEndTime-cb.GPUStartTime)*1000.0));
      dispatch_semaphore_signal(s); }];
    drawable_=nil;
  }
  void beginRenderPass(const RenderPassDesc& rp) override{
    enc_=nil; MTLRenderPassDescriptor* rpd=nil;
    if(rp.toDrawable){
      id<MTLTexture> target=nil;
      if(view_){ if(!drawable_) drawable_=view_.currentDrawable; target=drawable_.texture; }
      else target=offscreen_;
      if(!target) return;                                      // no drawable this frame: skip the pass
      rpd=[MTLRenderPassDescriptor renderPassDescriptor];
      rpd.colorAttachments[0].texture=target; rpd.colorAttachments[0].loadAction=rp.loadDrawable?MTLLoadActionLoad:MTLLoadActionClear; rpd.colorAttachments[0].storeAction=MTLStoreActionStore;
      rpd.colorAttachments[0].clearColor=MTLClearColorMake(rp.clearColor[0],rp.clearColor[1],rp.clearColor[2],rp.clearColor[3]);
      if(rp.drawableDepth){ rpd.depthAttachment.texture=drawableDepth(target.width,target.height); rpd.depthAttachment.loadAction=MTLLoadActionClear;
        rpd.depthAttachment.storeAction=MTLStoreActionDontCare; rpd.depthAttachment.clearDepth=rp.clearDepth; }
    } else {
      rpd=[MTLRenderPassDescriptor renderPassDescriptor];
      for(uint32_t i=0;i<rp.colorCount&&i<kMaxColorAttachments;i++){ const AttachmentDesc& a=rp.color[i];
        MTLRenderPassColorAttachmentDescriptor* ca=rpd.colorAttachments[i]; ca.texture=tex(a.texture); ca.level=a.level; ca.slice=a.slice;
        ca.loadAction=toMTL(a.load); ca.storeAction=toMTL(a.store); ca.clearColor=MTLClearColorMake(a.clearColor[0],a.clearColor[1],a.clearColor[2],a.clearColor[3]); }
      if(rp.depth.texture.valid()){ MTLRenderPassDepthAttachmentDescriptor* da=rpd.depthAttachment; da.texture=tex(rp.depth.texture);
        da.level=rp.depth.level; da.slice=rp.depth.slice; da.loadAction=toMTL(rp.depth.load); da.storeAction=toMTL(rp.depth.store); da.clearDepth=rp.depth.clearDepth; }
    }
    enc_=[cmd_ renderCommandEncoderWithDescriptor:rpd];
    if(rp.debugName) enc_.label=[NSString stringWithUTF8String:rp.debugName];
    [enc_ setFrontFacingWinding:rp.frontFaceClockwise?MTLWindingClockwise:MTLWindingCounterClockwise];
  }
  void setPipeline(PipelineHandle h) override{ if(!enc_) return; Pipe* p=pipe(h); if(!p||!p->state) return;
    [enc_ setRenderPipelineState:p->state]; [enc_ setDepthStencilState:p->depth]; [enc_ setCullMode:p->cull]; }
  void setViewport(const Viewport& v) override{ if(enc_) [enc_ setViewport:(MTLViewport){v.x,v.y,v.width,v.height,0.0,1.0}]; }
  void setDepthBias(float c,float s,float cl) override{ if(enc_) [enc_ setDepthBias:c slopeScale:s clamp:cl]; }
  void setVertexBuffer(BufferHandle h,uint32_t slot) override{ id<MTLBuffer> b=buf(h); if(enc_&&b) [enc_ setVertexBuffer:b offset:0 atIndex:slot]; }
  void setVertexBufferOffset(BufferHandle h,size_t off,uint32_t slot) override{ id<MTLBuffer> b=buf(h); if(enc_&&b) [enc_ setVertexBuffer:b offset:off atIndex:slot]; }
  void setVertexBytes(const void* d,size_t n,uint32_t slot) override{ if(enc_) [enc_ setVertexBytes:d length:n atIndex:slot]; }
  void setFragmentBytes(const void* d,size_t n,uint32_t slot) override{ if(enc_) [enc_ setFragmentBytes:d length:n atIndex:slot]; }
  void setFragmentBuffer(BufferHandle h,size_t off,uint32_t slot) override{ id<MTLBuffer> b=buf(h); if(enc_&&b) [enc_ setFragmentBuffer:b offset:off atIndex:slot]; }
  void setFragmentTexture(TextureHandle h,uint32_t slot) override{ id<MTLTexture> t=tex(h); if(enc_&&t) [enc_ setFragmentTexture:t atIndex:slot]; }
  void setFragmentSampler(SamplerHandle h,uint32_t slot) override{ id<MTLSamplerState> s=smp(h); if(enc_&&s) [enc_ setFragmentSamplerState:s atIndex:slot]; }
  void drawIndexed(BufferHandle ib,uint32_t count,bool idx32,uint32_t instances,uint32_t base) override{ id<MTLBuffer> b=buf(ib); if(!enc_||!b) return;
    [enc_ drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:idx32?MTLIndexTypeUInt32:MTLIndexTypeUInt16 indexBuffer:b
                indexBufferOffset:0 instanceCount:std::max(1u,instances) baseVertex:0 baseInstance:base]; }
  void draw(uint32_t vertexCount,uint32_t instances) override{ if(enc_) [enc_ drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:vertexCount instanceCount:std::max(1u,instances)]; }
  void endRenderPass() override{ if(enc_){ [enc_ endEncoding]; enc_=nil; } }
  void copyTexture(TextureHandle s, TextureHandle d) override {   // Stage 9.5, UNVERIFIED: whole level-0 blit between same-size render targets
    id<MTLTexture> a = tex(s), b = tex(d); if (!a || !b || !cmd_ || a.width != b.width || a.height != b.height || a.pixelFormat != b.pixelFormat) return;
    id<MTLBlitCommandEncoder> bl = [cmd_ blitCommandEncoder]; [bl copyFromTexture:a sourceSlice:0 sourceLevel:0 toTexture:b destinationSlice:0 destinationLevel:0 sliceCount:1 levelCount:1]; [bl endEncoding]; }
  void generateMipmaps(TextureHandle h) override{ id<MTLTexture> t=tex(h); if(!t||!cmd_||t.mipmapLevelCount<2) return;
    id<MTLBlitCommandEncoder> bl=[cmd_ blitCommandEncoder]; [bl generateMipmapsForTexture:t]; [bl endEncoding]; }
  void endFrame() override{
    if(view_){ if(!drawable_) drawable_=view_.currentDrawable; if(drawable_) [cmd_ presentDrawable:drawable_]; }
    lastCmd_=cmd_; [cmd_ commit]; cmd_=nil; drawable_=nil;
  }
  // ---- test / diagnostics helpers ----
  MetalDiagnostics diagnostics(){ std::lock_guard<std::mutex> l(diagMu_); return diag_; }
  bool readback(std::vector<uint8_t>& out,uint32_t& w,uint32_t& h){
    if(view_||!offscreen_) return false;
    if(lastCmd_) [lastCmd_ waitUntilCompleted];
    w=(uint32_t)offscreen_.width; h=(uint32_t)offscreen_.height; size_t row=(size_t)w*4;
    id<MTLBuffer> b=[dev_ newBufferWithLength:row*h options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> cb=[queue_ commandBuffer]; id<MTLBlitCommandEncoder> bl=[cb blitCommandEncoder];
    [bl copyFromTexture:offscreen_ sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(w,h,1)
               toBuffer:b destinationOffset:0 destinationBytesPerRow:row destinationBytesPerImage:row*h];
    [bl endEncoding]; [cb commit]; [cb waitUntilCompleted];
    if(cb.status!=MTLCommandBufferStatusCompleted) return false;
    out.assign((const uint8_t*)b.contents,(const uint8_t*)b.contents+row*h); return true;
  }
private:
  static constexpr uint32_t kTagMask=0xC0000000u, kPipeTag=0x00000000u, kBufferTag=0x40000000u, kTextureTag=0x80000000u, kSamplerTag=0xC0000000u;
  static uint32_t idx(nx::rhi::Handle h,uint32_t tag){ return (h.valid()&&(h.id&kTagMask)==tag)?(h.id&~kTagMask)-1:0xFFFFFFFFu; }
  id<MTLBuffer> buf(BufferHandle h)const{ uint32_t i=idx(h,kBufferTag); return i<buffers_.items.size()?buffers_.items[i]:nil; }
  id<MTLTexture> tex(TextureHandle h)const{ uint32_t i=idx(h,kTextureTag); return i<textures_.items.size()?textures_.items[i]:nil; }
  id<MTLSamplerState> smp(SamplerHandle h)const{ uint32_t i=idx(h,kSamplerTag); return i<samplers_.items.size()?samplers_.items[i]:nil; }
  Pipe* pipe(PipelineHandle h){ uint32_t i=idx(h,kPipeTag); return i<pipes_.items.size()?&pipes_.items[i]:nullptr; }
  void note(NSString* m){ NSLog(@"NEXUS Metal: %@",m); std::lock_guard<std::mutex> l(diagMu_); diag_.messages.push_back(m.UTF8String); }
  void ensureOffscreen(){
    if(!width_||!height_||(offscreen_&&offscreen_.width==width_&&offscreen_.height==height_)) return;
    MTLTextureDescriptor* td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:drawableFormat_ width:width_ height:height_ mipmapped:NO];
    td.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead; td.storageMode=MTLStorageModePrivate;
    offscreen_=[dev_ newTextureWithDescriptor:td]; offscreen_.label=@"HeadlessDrawable";
  }
  id<MTLTexture> drawableDepth(NSUInteger w,NSUInteger h){   // only for legacy passes that ask for a drawable depth buffer
    if(depth_&&depth_.width==w&&depth_.height==h) return depth_;
    MTLTextureDescriptor* td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:w height:h mipmapped:NO];
    td.usage=MTLTextureUsageRenderTarget;
#if TARGET_OS_IPHONE
    td.storageMode=MTLStorageModeMemoryless;                   // tile memory only: no RAM, no bandwidth
#else
    td.storageMode=MTLStorageModePrivate;
#endif
    depth_=[dev_ newTextureWithDescriptor:td]; return depth_;
  }
  MTKView* view_=nil; id<MTLDevice> dev_; id<MTLCommandQueue> queue_; id<MTLLibrary> lib_; MTLPixelFormat drawableFormat_=MTLPixelFormatBGRA8Unorm_sRGB;
  dispatch_semaphore_t sem_; id<MTLCommandBuffer> cmd_=nil, lastCmd_=nil; id<MTLRenderCommandEncoder> enc_=nil; id<MTLComputeCommandEncoder> cenc_=nil; id<MTLComputePipelineState> curCompute_=nil; id<CAMetalDrawable> drawable_=nil;
  id<MTLTexture> offscreen_=nil, depth_=nil;
  Slots<id<MTLBuffer>> buffers_; Slots<id<MTLTexture>> textures_; Slots<id<MTLSamplerState>> samplers_; Slots<Pipe> pipes_;
  uint32_t width_=0,height_=0; std::atomic<float> gpuMs_{0.f}; MetalDiagnostics diag_; std::mutex diagMu_;
};
}
namespace nx::rhi {
std::unique_ptr<IRenderDevice> createMetalDevice(MTKView* view){
  auto d=std::make_unique<MetalDevice>(view,nil,0,0,std::string()); return d->ok()?std::move(d):nullptr;
}
std::unique_ptr<IRenderDevice> createMetalDeviceHeadless(id<MTLDevice> device,uint32_t w,uint32_t h,const std::string& lib){
  auto d=std::make_unique<MetalDevice>(nil,device,w,h,lib); return d->ok()?std::move(d):nullptr;
}
MetalDiagnostics metalDiagnostics(IRenderDevice& dev){ return static_cast<MetalDevice&>(dev).diagnostics(); }
bool metalReadback(IRenderDevice& dev,std::vector<uint8_t>& bgra,uint32_t& w,uint32_t& h){ return static_cast<MetalDevice&>(dev).readback(bgra,w,h); }
}
