// Vulkan backend tests: real pixel readback on the llvmpipe software device (or any Vulkan 1.3 device). SKIPs (exit 0) when no device exists.
#include "rhi/vulkan/VulkanDevice.h"
#include "rhi/vulkan/ShaderLibrary.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
using namespace nx::rhi;
static int g_fail=0, g_checks=0, g_tests=0;
#define CHECK(c) do{ g_checks++; if(!(c)){ g_fail++; std::printf("  FAIL %s:%d  %s\n",__FILE__,__LINE__,#c); } }while(0)
#define CHECK_NEAR(a,b,t) do{ g_checks++; int _a=(int)(a),_b=(int)(b); if(std::abs(_a-_b)>(t)){ g_fail++; std::printf("  FAIL %s:%d  %s=%d expected %d +-%d\n",__FILE__,__LINE__,#a,_a,_b,(int)(t)); } }while(0)
static const uint32_t W=64,H=64;
struct Px { int r,g,b,a; };
static Px px(const std::vector<uint8_t>& bgra,uint32_t w,uint32_t x,uint32_t y){ const uint8_t* p=&bgra[((size_t)y*w+x)*4]; return {p[2],p[1],p[0],p[3]}; }
static PipelineDesc pd(const char* vs,const char* fs){ PipelineDesc p; p.vertexFunction=vs; p.fragmentFunction=fs; p.vertexLayout=VertexLayout::None; p.depthFormat=PixelFormat::Invalid; p.depthTest=false; p.depthWrite=false; p.cullBack=false; return p; }
static RenderPassDesc drawablePass(float r=0,float g=0,float b=0,float a=1){ RenderPassDesc rp; rp.clearColor[0]=r; rp.clearColor[1]=g; rp.clearColor[2]=b; rp.clearColor[3]=a; rp.drawableDepth=false; return rp; }
static RenderPassDesc texPass(TextureHandle t,float r=0,float g=0,float b=0,float a=1,uint32_t level=0,uint32_t slice=0){ RenderPassDesc rp; rp.toDrawable=false; rp.colorCount=1; rp.color[0].texture=t; rp.color[0].level=level; rp.color[0].slice=slice;
  rp.color[0].clearColor[0]=r; rp.color[0].clearColor[1]=g; rp.color[0].clearColor[2]=b; rp.color[0].clearColor[3]=a; return rp; }
static void bytes4(IRenderDevice& d,float r,float g,float b,float a){ const float c[4]={r,g,b,a}; d.setFragmentBytes(c,16,0); }
static void quad(IRenderDevice& d,float x0,float y0,float x1,float y1,float z){ const float p[8]={x0,y0,x1,y1,z,0,0,0}; d.setVertexBytes(p,32,1); d.draw(6); }
static std::vector<uint8_t> shot(IVulkanDevice& d,uint32_t* w=nullptr){ std::vector<uint8_t> o; uint32_t ww=0,hh=0; if(!d.readbackDrawable(o,ww,hh)){ CHECK(false); o.assign(W*H*4,0); ww=W; } if(w) *w=ww; return o; }
#define TEST(name) static void name(IVulkanDevice& dev); struct name##_reg{ name##_reg(){ reg(#name,name); } }; static void name(IVulkanDevice& dev)
struct Entry { const char* n; void(*f)(IVulkanDevice&); }; static std::vector<Entry>& tests(){ static std::vector<Entry> t; return t; }
static void reg(const char* n,void(*f)(IVulkanDevice&)){ tests().push_back({n,f}); }
#undef TEST
#define TEST(name) static void name(IVulkanDevice& dev); static struct name##_reg{ name##_reg(){ reg(#name,name); } } name##_inst; static void name(IVulkanDevice& dev)

TEST(clear_colour_readback){
  dev.beginFrame(); dev.beginRenderPass(drawablePass(1,0,0,1)); dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
  for(uint32_t y:{0u,31u,63u}) for(uint32_t x:{0u,31u,63u}){ Px p=px(s,W,x,y); CHECK(p.r==255&&p.g==0&&p.b==0&&p.a==255); }
  dev.beginFrame(); dev.beginRenderPass(drawablePass(0.5f,0.25f,1,1)); dev.endRenderPass(); dev.endFrame(); s=shot(dev); Px p=px(s,W,5,5);   // linear -> sRGB encode by the BGRA8 sRGB drawable
  CHECK_NEAR(p.r,188,2); CHECK_NEAR(p.g,137,2); CHECK(p.b==255);
}
TEST(triangle_coverage_and_winding){
  PipelineDesc d=pd("vs_tri","fs_solid"); d.cullBack=true; PipelineHandle pl=dev.createPipeline(d); CHECK(pl.valid()); if(!pl.valid()) return;
  auto draw=[&](bool cw){ dev.beginFrame(); RenderPassDesc rp=drawablePass(0,0,0,1); rp.frontFaceClockwise=cw; dev.beginRenderPass(rp); dev.setPipeline(pl); bytes4(dev,0,1,0,1); const float z[4]={0.5f,0,0,0}; dev.setVertexBytes(z,16,1); dev.draw(3); dev.endRenderPass(); dev.endFrame(); return shot(dev); };
  auto s=draw(false);
  CHECK(px(s,W,32,32).g==255); CHECK(px(s,W,32,20).g==255); CHECK(px(s,W,42,42).g==255);      // inside, apex points UP in the image (y-up clip space like Metal)
  CHECK(px(s,W,40,20).g==0); CHECK(px(s,W,32,10).g==0); CHECK(px(s,W,2,2).g==0); CHECK(px(s,W,60,60).g==0); CHECK(px(s,W,32,50).g==0);
  int covered=0; for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++) if(px(s,W,x,y).g==255) covered++; CHECK_NEAR(covered,32*32/2,70);   // area 0.5*1.0*1.0 clip units = 0.25*H*W/... = 512 px
  auto c=draw(true); int cc=0; for(uint32_t y=0;y<H;y++) for(uint32_t x=0;x<W;x++) if(px(c,W,x,y).g==255) cc++; CHECK(cc==0);   // frontFaceClockwise flips the facing -> culled
  dev.destroy(pl);
}
TEST(textured_quad_sampling){
  const uint8_t texels[16]={255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,255}; TextureDesc td; td.width=td.height=2; td.initialData=texels; td.format=PixelFormat::RGBA8Unorm; TextureHandle t=dev.createTexture(td);
  SamplerDesc sd; sd.minFilter=sd.magFilter=Filter::Nearest; sd.mipFilter=Filter::Nearest; sd.addressU=sd.addressV=AddressMode::ClampToEdge; SamplerHandle sm=dev.createSampler(sd); PipelineHandle pl=dev.createPipeline(pd("vs_quad_z","fs_tex")); CHECK(t.valid()&&sm.valid()&&pl.valid()); if(!pl.valid()) return;
  dev.beginFrame(); dev.beginRenderPass(drawablePass()); dev.setPipeline(pl); dev.setFragmentTexture(t,0); dev.setFragmentSampler(sm,0); bytes4(dev,0,0,0,0); quad(dev,-1,-1,1,1,0.5f); dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
  Px a=px(s,W,16,16),b=px(s,W,48,16),c=px(s,W,16,48),e=px(s,W,48,48);
  CHECK(a.r==255&&a.g==0&&a.b==0); CHECK(b.r==0&&b.g==255&&b.b==0); CHECK(c.r==0&&c.g==0&&c.b==255); CHECK(e.r==255&&e.g==255&&e.b==255);   // texture (0,0) = top-left, as on Metal
  dev.destroy(t); dev.destroy(sm); dev.destroy(pl);
}
TEST(render_to_texture_then_sample){
  TextureDesc td; td.width=td.height=16; td.format=PixelFormat::RGBA8Unorm; td.renderTarget=true; TextureHandle rt=dev.createTexture(td); SamplerDesc sd; sd.minFilter=sd.magFilter=Filter::Nearest; SamplerHandle sm=dev.createSampler(sd);
  PipelineDesc p1=pd("vs_quad_z","fs_solid"); p1.colorFormats[0]=PixelFormat::RGBA8Unorm; PipelineHandle solid=dev.createPipeline(p1); PipelineHandle samp=dev.createPipeline(pd("vs_quad_z","fs_tex")); CHECK(rt.valid()&&solid.valid()&&samp.valid()); if(!samp.valid()||!solid.valid()) return;
  dev.beginFrame(); dev.beginRenderPass(texPass(rt,0,0,1,1)); dev.setPipeline(solid); bytes4(dev,0,1,0,1); quad(dev,-1,-1,0,1,0.5f); dev.endRenderPass();   // left half green over blue clear
  dev.beginRenderPass(drawablePass()); dev.setPipeline(samp); dev.setFragmentTexture(rt,0); dev.setFragmentSampler(sm,0); bytes4(dev,0,0,0,0); quad(dev,-1,-1,1,1,0.5f); dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
  Px l=px(s,W,10,30),r=px(s,W,54,30); CHECK(l.g==255&&l.b==0&&l.r==0); CHECK(r.b==255&&r.g==0&&r.r==0);
  std::vector<uint8_t> raw; uint32_t w,h; CHECK(dev.readbackTexture(rt,0,0,raw,w,h)&&w==16&&h==16); if(raw.size()==16*16*4){ CHECK(raw[(8*16+2)*4+1]==255&&raw[(8*16+13)*4+2]==255); }
  dev.destroy(rt); dev.destroy(sm); dev.destroy(solid); dev.destroy(samp);
}
TEST(depth_test_ordering){
  PipelineDesc d=pd("vs_quad_z","fs_solid"); d.depthFormat=PixelFormat::Depth32Float; d.depthTest=true; d.depthWrite=true; d.depthCompare=CompareFunction::Less; PipelineHandle pl=dev.createPipeline(d); CHECK(pl.valid()); if(!pl.valid()) return;
  for(int order=0;order<2;order++){
    dev.beginFrame(); RenderPassDesc rp=drawablePass(0,0,0,1); rp.drawableDepth=true; dev.beginRenderPass(rp); dev.setPipeline(pl);
    for(int k=0;k<2;k++){ const bool nearFirst=order==0; const bool isNear=(k==0)==nearFirst; if(isNear){ bytes4(dev,1,0,0,1); quad(dev,-1,-1,0.5f,1,0.2f); } else { bytes4(dev,0,0,1,1); quad(dev,-0.5f,-1,1,1,0.8f); } }
    dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
    CHECK(px(s,W,8,32).r==255&&px(s,W,8,32).b==0);      // only near (red) quad
    CHECK(px(s,W,56,32).b==255&&px(s,W,56,32).r==0);    // only far (blue) quad
    CHECK(px(s,W,36,32).r==255&&px(s,W,36,32).b==0);    // overlap: near wins regardless of draw order
  }
  dev.destroy(pl);
}
TEST(blending_modes){
  for(int mode=0;mode<3;mode++){
    PipelineDesc d=pd("vs_fullscreen","fs_solid"); d.blend=mode==0?BlendMode::Opaque:(mode==1?BlendMode::PremultipliedAlpha:BlendMode::Additive); PipelineHandle pl=dev.createPipeline(d); if(!pl.valid()){ CHECK(false); continue; }
    dev.beginFrame(); dev.beginRenderPass(drawablePass(0,0,1,1)); dev.setPipeline(pl);
    if(mode==0){ bytes4(dev,0.5f,0,0,0.5f); dev.draw(3); } else if(mode==1){ bytes4(dev,0.5f,0,0,0.5f); dev.draw(3); } else { bytes4(dev,0.25f,0,0,0); dev.draw(3); dev.draw(3); }
    dev.endRenderPass(); dev.endFrame(); Px p=px(shot(dev),W,20,20);
    if(mode==0){ CHECK_NEAR(p.r,188,2); CHECK(p.b==0); }                       // replaces blue
    if(mode==1){ CHECK_NEAR(p.r,188,2); CHECK_NEAR(p.b,188,2); }               // src + dst*(1-a) = (0.5,0,0.5)
    if(mode==2){ CHECK_NEAR(p.r,188,2); CHECK(p.b==255); }                     // 0.25+0.25 added onto blue
    dev.destroy(pl);
  }
}
TEST(multiple_render_targets){
  TextureDesc td; td.width=td.height=8; td.format=PixelFormat::RGBA8Unorm; td.renderTarget=true; TextureHandle a=dev.createTexture(td),b=dev.createTexture(td); PipelineDesc d=pd("vs_fullscreen","fs_mrt"); d.colorCount=2; d.colorFormats[0]=d.colorFormats[1]=PixelFormat::RGBA8Unorm; PipelineHandle pl=dev.createPipeline(d); CHECK(pl.valid()); if(!pl.valid()) return;
  RenderPassDesc rp; rp.toDrawable=false; rp.colorCount=2; rp.color[0].texture=a; rp.color[1].texture=b; dev.beginFrame(); dev.beginRenderPass(rp); dev.setPipeline(pl); dev.draw(3); dev.endRenderPass(); dev.endFrame();
  std::vector<uint8_t> ra,rb; uint32_t w,h; CHECK(dev.readbackTexture(a,0,0,ra,w,h)&&dev.readbackTexture(b,0,0,rb,w,h)); CHECK(ra[0]==255&&ra[1]==0&&ra[2]==0); CHECK(rb[0]==0&&rb[1]==255&&rb[2]==0); CHECK(ra[(7*8+7)*4]==255&&rb[(7*8+7)*4+1]==255);
  dev.destroy(a); dev.destroy(b); dev.destroy(pl);
}
TEST(instancing_and_base_instance){
  const float offs[12]={-0.5f,0,0,0, 0,0,0,0, 0.5f,0,0,0}; BufferDesc bd; bd.size=sizeof(offs); bd.usage=BufferUsage::Storage; bd.initialData=offs; BufferHandle ob=dev.createBuffer(bd); const uint32_t idx[3]={0,1,2}; BufferDesc ib; ib.size=12; ib.usage=BufferUsage::Index; ib.initialData=idx; BufferHandle ibuf=dev.createBuffer(ib);
  PipelineHandle sol=dev.createPipeline(pd("vs_inst","fs_solid")); CHECK(ob.valid()&&ibuf.valid()&&sol.valid()); if(!sol.valid()) return;
  dev.beginFrame(); dev.beginRenderPass(drawablePass()); dev.setPipeline(sol); dev.setVertexBuffer(ob,2); bytes4(dev,1,1,1,1); dev.draw(3,3); dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
  CHECK(px(s,W,16,33).r==255); CHECK(px(s,W,32,33).r==255); CHECK(px(s,W,48,33).r==255); CHECK(px(s,W,24,33).r==0); CHECK(px(s,W,40,33).r==0);
  dev.beginFrame(); dev.beginRenderPass(drawablePass()); dev.setPipeline(sol); dev.setVertexBuffer(ob,2); bytes4(dev,1,1,1,1); dev.drawIndexed(ibuf,3,true,2,1); dev.endRenderPass(); dev.endFrame(); s=shot(dev);   // instances 1,2
  CHECK(px(s,W,16,33).r==0); CHECK(px(s,W,32,33).r==255); CHECK(px(s,W,48,33).r==255);
  dev.destroy(ob); dev.destroy(ibuf); dev.destroy(sol);
}
TEST(mesh_vertex_layout_indexed_draw){
  struct V { float p[3],n[3],uv[2],t[4],uv1[2]; }; static_assert(sizeof(V)==56,""); V v[3]={}; v[0].p[0]=-1; v[0].p[1]=-1; v[1].p[0]=1; v[1].p[1]=-1; v[2].p[1]=1; v[0].uv[0]=0;v[1].uv[0]=1;
  const uint16_t idx[3]={0,1,2}; BufferDesc vb; vb.size=sizeof(v); vb.initialData=v; BufferHandle vbuf=dev.createBuffer(vb); BufferDesc ib; ib.size=6; ib.usage=BufferUsage::Index; ib.initialData=idx; BufferHandle ibuf=dev.createBuffer(ib);
  PipelineDesc d=pd("vs_mesh","fs_solid"); d.vertexLayout=VertexLayout::Mesh; d.cullBack=true; PipelineHandle pl=dev.createPipeline(d); CHECK(pl.valid()); if(!pl.valid()) return;
  dev.beginFrame(); dev.beginRenderPass(drawablePass()); dev.setPipeline(pl); dev.setVertexBuffer(vbuf,0); bytes4(dev,0,0,1,1); dev.drawIndexed(ibuf,3,false); dev.endRenderPass(); dev.endFrame(); auto s=shot(dev);
  CHECK(px(s,W,32,50).b==255); CHECK(px(s,W,2,5).b==0); dev.destroy(vbuf); dev.destroy(ibuf); dev.destroy(pl);
}
TEST(mip_generation){
  uint8_t t[4*4*4]; for(int y=0;y<4;y++) for(int x=0;x<4;x++){ uint8_t* p=t+(y*4+x)*4; p[0]=x<2?255:0; p[1]=p[2]=0; p[3]=255; }
  TextureDesc td; td.width=td.height=4; td.mipLevels=3; td.format=PixelFormat::RGBA8Unorm; td.initialData=t; td.generateMips=true; TextureHandle h=dev.createTexture(td); CHECK(h.valid()); std::vector<uint8_t> r; uint32_t w,hh;
  CHECK(dev.readbackTexture(h,1,0,r,w,hh)&&w==2&&hh==2); if(r.size()==16){ CHECK_NEAR(r[0],255,1); CHECK_NEAR(r[4],0,1); CHECK_NEAR(r[8],255,1); CHECK_NEAR(r[12],0,1); }
  CHECK(dev.readbackTexture(h,2,0,r,w,hh)&&w==1&&hh==1); if(r.size()==4){ CHECK_NEAR(r[0],127,2); CHECK(r[3]==255); }
  SamplerDesc sd; sd.minFilter=sd.magFilter=Filter::Nearest; sd.mipFilter=Filter::Nearest; SamplerHandle sm=dev.createSampler(sd); PipelineHandle pl=dev.createPipeline(pd("vs_quad_z","fs_tex"));   // sample level 2 explicitly
  dev.beginFrame(); dev.beginRenderPass(drawablePass()); dev.setPipeline(pl); dev.setFragmentTexture(h,0); dev.setFragmentSampler(sm,0); bytes4(dev,2,0,0,0); quad(dev,-1,-1,1,1,0.5f); dev.endRenderPass(); dev.endFrame(); Px p=px(shot(dev),W,10,10); CHECK(p.r>=180&&p.r<=195);   // 127/255 linear -> ~188 sRGB
  // GPU generation on a render target (generateMipmaps API): clear mip 0 to white then build the chain
  TextureDesc rd; rd.width=rd.height=8; rd.mipLevels=4; rd.format=PixelFormat::RGBA8Unorm; rd.renderTarget=true; TextureHandle rt=dev.createTexture(rd);
  dev.beginFrame(); dev.beginRenderPass(texPass(rt,0,1,0,1)); dev.endRenderPass(); dev.generateMipmaps(rt); dev.endFrame(); CHECK(dev.readbackTexture(rt,3,0,r,w,hh)&&w==1&&r[1]==255&&r[0]==0);
  dev.destroy(h); dev.destroy(sm); dev.destroy(pl); dev.destroy(rt);
}
TEST(cube_faces_and_levels){
  TextureDesc td; td.width=td.height=8; td.mipLevels=2; td.type=TextureType::Cube; td.format=PixelFormat::RGBA8Unorm; td.renderTarget=true; TextureHandle c=dev.createTexture(td); CHECK(c.valid()); if(!c.valid()) return;
  dev.beginFrame(); for(uint32_t f=0;f<6;f++){ dev.beginRenderPass(texPass(c,f/5.f,1.f-f/5.f,0,1,0,f)); dev.endRenderPass(); dev.beginRenderPass(texPass(c,0,0,f/5.f,1,1,f)); dev.endRenderPass(); } dev.endFrame();
  for(uint32_t f=0;f<6;f++){ std::vector<uint8_t> r; uint32_t w,h; CHECK(dev.readbackTexture(c,0,f,r,w,h)&&w==8); CHECK_NEAR(r[0],(int)std::lround(255.f*f/5.f),1); CHECK_NEAR(r[1],(int)std::lround(255.f*(1.f-f/5.f)),1);
    CHECK(dev.readbackTexture(c,1,f,r,w,h)&&w==4); CHECK_NEAR(r[2],(int)std::lround(255.f*f/5.f),1); CHECK(r[0]==0); }
  dev.destroy(c);
}
TEST(frames_in_flight_buffer_updates){
  const uint32_t N=dev.caps().framesInFlight; CHECK(N>=2&&N<=3); const int frames=9; BufferHandle ub[3]; for(uint32_t i=0;i<N;i++){ BufferDesc bd; bd.size=16; bd.usage=BufferUsage::Uniform; ub[i]=dev.createBuffer(bd); }
  PipelineDesc d=pd("vs_fullscreen","fs_solid"); d.colorFormats[0]=PixelFormat::RGBA8Unorm; PipelineHandle pl=dev.createPipeline(d); TextureDesc td; td.width=td.height=4; td.format=PixelFormat::RGBA8Unorm; td.renderTarget=true; TextureHandle rt[9]; for(auto& t:rt) t=dev.createTexture(td);
  for(int f=0;f<frames;f++){ const float c[4]={(f+1)/10.f,0,(9-f)/10.f,1}; dev.beginFrame(); dev.updateBuffer(ub[f%N],0,c,16); dev.beginRenderPass(texPass(rt[f],0,0,0,1)); dev.setPipeline(pl); dev.setFragmentBuffer(ub[f%N],0,0); dev.draw(3); dev.endRenderPass(); dev.endFrame(); }
  for(int f=0;f<frames;f++){ std::vector<uint8_t> r; uint32_t w,h; CHECK(dev.readbackTexture(rt[f],0,0,r,w,h)); CHECK_NEAR(r[0],(int)std::lround(255.0*(f+1)/10.0),1); CHECK_NEAR(r[2],(int)std::lround(255.0*(9-f)/10.0),1); }
  CHECK(dev.lastGpuFrameMs()>=0.f); std::printf("  info: framesInFlight=%u lastGpuFrameMs=%.3f\n",N,dev.lastGpuFrameMs());
  for(auto& t:rt) dev.destroy(t); for(uint32_t i=0;i<N;i++) dev.destroy(ub[i]); dev.destroy(pl);
}
TEST(shadow_compare_sampler){
  TextureDesc td; td.width=td.height=16; td.format=PixelFormat::Depth32Float; td.renderTarget=true; TextureHandle dt=dev.createTexture(td); SamplerDesc sd; sd.minFilter=sd.magFilter=Filter::Nearest; sd.mipFilter=Filter::Nearest; sd.addressU=sd.addressV=AddressMode::ClampToEdge; sd.compare=CompareFunction::LessEqual; SamplerHandle sm=dev.createSampler(sd);
  PipelineDesc dd=pd("vs_quad_z",nullptr); dd.colorCount=0; dd.depthFormat=PixelFormat::Depth32Float; dd.depthTest=true; dd.depthWrite=true; PipelineHandle dp=dev.createPipeline(dd); PipelineHandle sp=dev.createPipeline(pd("vs_quad_z","fs_shadow")); CHECK(dt.valid()&&sm.valid()&&dp.valid()&&sp.valid()); if(!dp.valid()||!sp.valid()) return;
  RenderPassDesc rp; rp.toDrawable=false; rp.depth.texture=dt; rp.depth.clearDepth=1.f; dev.beginFrame(); dev.beginRenderPass(rp); dev.setPipeline(dp); quad(dev,-1,-1,1,1,0.5f); dev.endRenderPass();
  for(int k=0;k<2;k++){ dev.beginRenderPass(drawablePass()); dev.setPipeline(sp); dev.setFragmentTexture(dt,0); dev.setFragmentSampler(sm,0); bytes4(dev,0,k==0?0.3f:0.7f,0,0); quad(dev,-1,-1,1,1,0.5f); dev.endRenderPass();
    if(k==0){ dev.endFrame(); auto s=shot(dev); CHECK(px(s,W,32,32).r==255); dev.beginFrame(); } }
  dev.endFrame(); auto s=shot(dev); CHECK(px(s,W,32,32).r==0);    // ref 0.3 <= stored 0.5 lit; ref 0.7 shadowed
  std::vector<uint8_t> raw; uint32_t w,h; CHECK(dev.readbackTexture(dt,0,0,raw,w,h)&&raw.size()==16*16*4); if(raw.size()==1024){ float f; std::memcpy(&f,&raw[0],4); CHECK(std::fabs(f-0.5f)<1e-5f); }
  dev.destroy(dt); dev.destroy(sm); dev.destroy(dp); dev.destroy(sp);
}
TEST(compute_dispatch){
  CHECK(dev.caps().compute); IRenderDevice::ComputePipelineDesc cd; cd.function="cs_fill"; ComputePipelineHandle cp=dev.createComputePipeline(cd); CHECK(cp.valid()); if(!cp.valid()) return;
  BufferDesc bd; bd.size=256*4; bd.usage=BufferUsage::Storage; BufferHandle b=dev.createBuffer(bd); const uint32_t prm[4]={5,0,0,0};
  dev.beginFrame(); dev.beginComputePass("fill"); dev.setComputePipeline(cp); dev.setComputeBuffer(b,0,0); dev.setComputeBytes(prm,16,1); dev.dispatchThreads(200,1,1,64); dev.endComputePass(); dev.endFrame();
  uint32_t out[256]; CHECK(dev.readbackBuffer(b,0,sizeof(out),out)); bool ok=true; for(uint32_t i=0;i<200;i++) ok=ok&&out[i]==i*2+5; CHECK(ok); bool tail=true; for(uint32_t i=200;i<256;i++) tail=tail&&out[i]==0; CHECK(tail);   // thread tail clipped
  dev.destroy(b); dev.destroy(cp);
}
TEST(shader_library_and_missing_functions){
  nx::rhi::vk::ShaderLibrary lib; CHECK(lib.loadManifest(std::string(NX_VK_SHADER_DIR)+"/manifest.json")); CHECK(lib.has("vs_tri")&&lib.has("fs_tex")&&!lib.has("nope")); const auto* m=lib.find("vs_tri"); CHECK(m&&m->words.size()>5&&m->words[0]==0x07230203u&&m->entry=="main"); CHECK(lib.find("nope")==nullptr&&!lib.lastError().empty());
  nx::rhi::vk::ShaderLibrary bad; CHECK(!bad.loadManifest("/nonexistent/manifest.json"));
  PipelineHandle p=dev.createPipeline(pd("vs_missing","fs_solid")); CHECK(!p.valid()); PipelineHandle q=dev.createPipeline(pd("vs_tri","fs_missing")); CHECK(!q.valid());
  IRenderDevice::ComputePipelineDesc cd; cd.function="cs_missing"; CHECK(!dev.createComputePipeline(cd).valid());
}
TEST(allocator_churn_and_resource_lifetime){
  for(uint32_t i=0;i<dev.caps().framesInFlight+1;i++){ dev.beginFrame(); dev.endFrame(); }   // flush deferred destroys of earlier tests
  const size_t base=dev.allocatedBytes(); std::vector<BufferHandle> bs; for(int i=0;i<300;i++){ BufferDesc bd; bd.size=(size_t)(64+(i*997)%50000); bd.usage=BufferUsage::Vertex; BufferHandle b=dev.createBuffer(bd); CHECK(b.valid()); bs.push_back(b); }
  BufferDesc big; big.size=24u<<20; BufferHandle bb=dev.createBuffer(big); CHECK(bb.valid()); CHECK(dev.allocatedBytes()>base+(24u<<20)); std::vector<TextureHandle> ts; for(int i=0;i<20;i++){ TextureDesc td; td.width=td.height=64+i; td.format=PixelFormat::RGBA16Float; td.renderTarget=true; ts.push_back(dev.createTexture(td)); CHECK(ts.back().valid()); }
  dev.beginFrame(); for(auto b:bs) dev.destroy(b); dev.destroy(bb); for(auto t:ts) dev.destroy(t); dev.endFrame();
  for(uint32_t i=0;i<dev.caps().framesInFlight+1;i++){ dev.beginFrame(); dev.endFrame(); }   // deferred destruction runs once the slot's fence has signalled
  CHECK(dev.allocatedBytes()==base); std::printf("  info: allocatedBytes base=%zu after churn=%zu\n",base,dev.allocatedBytes());
  TextureDesc td; td.width=td.height=4; td.format=PixelFormat::ETC2_RGB8; TextureHandle e=dev.createTexture(td); CHECK(dev.caps().etc2==e.valid());   // compressed formats follow caps().etc2
  TextureDesc ad; ad.width=ad.height=8; ad.format=PixelFormat::ASTC_4x4; TextureHandle a=dev.createTexture(ad); CHECK(dev.caps().astc==a.valid()); std::printf("  info: etc2=%d astc=%d\n",(int)dev.caps().etc2,(int)dev.caps().astc); dev.destroy(e); dev.destroy(a);
}
TEST(resize_headless_drawable){
  dev.resize(32,16); dev.beginFrame(); dev.beginRenderPass(drawablePass(0,1,0,1)); dev.endRenderPass(); dev.endFrame(); uint32_t w=0; auto s=shot(dev,&w); CHECK(w==32&&s.size()==32*16*4); CHECK(px(s,32,31,15).g==255); dev.resize(W,H);
}
int main(){
  if(!std::getenv("VK_ICD_FILENAMES")){ for(const char* p:{"/usr/share/vulkan/icd.d/lvp_icd.json","/usr/share/vulkan/icd.d/lvp_icd.x86_64.json"}){ std::ifstream f(p); if(f){ setenv("VK_ICD_FILENAMES",p,0); break; } } }
  VulkanDeviceDesc dd; dd.width=W; dd.height=H; dd.shaderManifest=std::string(NX_VK_SHADER_DIR)+"/manifest.json"; dd.enableValidation=true; std::string err; auto dev=createVulkanDevice(dd,&err);
  if(!dev){ std::printf("SKIP vulkan_tests: no usable Vulkan 1.3 device (%s)\n",err.c_str()); return 0; }
  std::printf("Vulkan device: %s (software=%d, headless=%d, framesInFlight=%u)\n",dev->deviceName().c_str(),(int)dev->isSoftwareDevice(),(int)dev->headless(),dev->caps().framesInFlight);
  for(auto& t:tests()){ const int before=g_fail; std::printf("[ RUN  ] %s\n",t.n); t.f(*dev); g_tests++; std::printf("[ %s ] %s\n",g_fail==before?"  OK ":"FAIL",t.n); }
  for(auto& m:dev->diagnostics()) std::printf("diag: %s\n",m.c_str());
  CHECK(dev->validationErrorCount()==0);
  std::printf("vulkan_tests: %d tests, %d checks, %d failed\n",g_tests,g_checks,g_fail); return g_fail?1:0;
}
