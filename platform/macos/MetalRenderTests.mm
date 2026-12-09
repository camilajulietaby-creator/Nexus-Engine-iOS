// NEXUS ENGINE - Metal GPU tests (macOS, headless). Built by CMake with -DNX_BUILD_METAL_TESTS=ON on a Mac
// (Xcode command line tools); run by `ctest -R metal` and the CI job `metal-tests`.
// Renders the real SampleScene through MetalDevice + all .metal shaders for every quality preset and feature toggle,
// then checks: shader library/pipelines OK, no command-buffer errors, a plausible image, and that shadows, SSAO,
// bloom, fog and tone mapping actually change the pixels. Writes PPM images for inspection.
// NOT RUN YET: written on Linux, where neither Metal nor the macOS SDK exist.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "MetalDevice.h"
#include "render/SampleScene.h"
#include "particles/GpuParticleSim.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace nx;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)

struct ImageStats { double meanLuma=0; uint32_t distinctColors=0; bool valid=false; std::vector<uint8_t> px; uint32_t w=0,h=0; };
static ImageStats grab(rhi::IRenderDevice& dev){
  ImageStats s; if(!rhi::metalReadback(dev,s.px,s.w,s.h)) return s;
  std::vector<uint8_t> seen(1<<18,0); double sum=0;
  for(size_t i=0;i+3<s.px.size();i+=4){ uint8_t b=s.px[i],g=s.px[i+1],r=s.px[i+2];
    sum+=(0.2126*r+0.7152*g+0.0722*b)/255.0; uint32_t key=((r>>2)<<12)|((g>>2)<<6)|(b>>2); if(!seen[key]){ seen[key]=1; s.distinctColors++; } }
  s.meanLuma=sum/(s.px.size()/4); s.valid=true; return s;
}
static double meanAbsDiff(const ImageStats& a,const ImageStats& b){
  if(a.px.size()!=b.px.size()||a.px.empty()) return 0; double d=0; for(size_t i=0;i<a.px.size();i++) d+=std::abs((int)a.px[i]-(int)b.px[i]); return d/a.px.size();
}
static void writePPM(const std::string& path,const ImageStats& s){
  FILE* f=std::fopen(path.c_str(),"wb"); if(!f) return; std::fprintf(f,"P6\n%u %u\n255\n",s.w,s.h);
  for(size_t i=0;i+3<s.px.size();i+=4){ uint8_t rgb[3]={s.px[i+2],s.px[i+1],s.px[i]}; std::fwrite(rgb,1,3,f); } std::fclose(f);
}
static ImageStats renderFrames(SampleScene& scene,rhi::IRenderDevice& dev,int frames){
  for(int i=0;i<frames;i++){ scene.update(1.f/60.f,{}); RenderStats st=scene.render(); CHECK(st.skipped==0); }
  return grab(dev);
}
int main(int argc,char** argv){ @autoreleasepool {
  if(argc<3){ std::printf("usage: metal_render_tests <shaders.metallib> <assets dir> [output dir]\n"); return 2; }
  std::string lib=argv[1], assets=argv[2], out=argc>3?argv[3]:".";
  id<MTLDevice> mtl=MTLCreateSystemDefaultDevice();
  if(!mtl){ std::printf("SKIPPED: no Metal device available\n"); return 0; }
  std::printf("GPU: %s\n",mtl.name.UTF8String);
  const uint32_t W=640,H=360;
  auto dev=rhi::createMetalDeviceHeadless(mtl,W,H,lib); CHECK(dev!=nullptr); if(!dev) return 1;
  SampleScene scene(*dev,assets); scene.resize(W,H); scene.waitForAssets(); CHECK(scene.showcaseLoaded());
  scene.camera().position={0,4,18}; scene.camera().pitch=-.18f;
  Renderer& r=scene.renderer();
  const char* names[5]={"low","medium","high","ultra","superxdr"};
  for(int q=0;q<5;q++){
    r.settings=RenderSettings::preset((QualityLevel)q);
    ImageStats img=renderFrames(scene,*dev,16);              // >= 12 frames: sky + local probes fully captured
    CHECK(img.valid&&img.meanLuma>0.03&&img.meanLuma<0.95&&img.distinctColors>500);
    CHECK(r.skyProbeReady());
    std::printf("%-6s mean luma %.3f, %u colours, %u passes, %u draw calls, %u shadow views, RT %.1f MB, GPU %.2f ms\n",names[q],img.meanLuma,
      img.distinctColors,r.stats().passes,r.stats().drawCalls,r.stats().shadowViews,r.stats().renderTargetBytes/1048576.0,dev->lastGpuFrameMs());
    writePPM(out+"/nexus_"+names[q]+".ppm",img);
  }
  // Sun close-ups: camera aimed at the sun (afternoon and low evening), High vs Super XDR. Images are for visual inspection (nexus_sun_*.ppm).
  for(int lv=2;lv<=4;lv+=2) for(float hour: {16.5f,18.6f}){
    r.settings=RenderSettings::preset((QualityLevel)lv); r.settings.dynamicResolution.enabled=false;
    r.settings.sky.dynamic=true; r.settings.sky.timeOfDay=hour;
    Vec3 d=sunDirection(hour,r.settings.sky.latitudeDeg,r.settings.sky.dayOfYear);
    scene.camera().yaw=std::atan2(-d.x,-d.z); scene.camera().pitch=std::asin(d.y)*0.8f;
    ImageStats img=renderFrames(scene,*dev,16); CHECK(img.valid&&img.meanLuma>0.02);
    std::printf("sun %-8s %.1fh mean luma %.3f\n",names[lv],hour,img.meanLuma);
    writePPM(out+"/nexus_sun_"+names[lv]+"_"+std::to_string((int)hour)+".ppm",img);
  }
  scene.camera().yaw=0; scene.camera().pitch=-.18f;
  // feature A/B checks at High: each feature must visibly change the frame
  r.settings=RenderSettings::preset(QualityLevel::High); r.settings.dynamicResolution.enabled=false;
  ImageStats base=renderFrames(scene,*dev,4);
  auto ab=[&](const char* name,auto change,double minDiff){
    RenderSettings keep=r.settings; change(r.settings); ImageStats img=renderFrames(scene,*dev,4); r.settings=keep; renderFrames(scene,*dev,2);
    double d=meanAbsDiff(base,img); std::printf("  %-14s mean |diff| %.2f\n",name,d); CHECK(d>minDiff); writePPM(out+"/nexus_ab_"+name+".ppm",img); };
  ab("no_shadows",[](RenderSettings& s){ s.shadows.enabled=false; },0.3);
  ab("no_ssao",[](RenderSettings& s){ s.ssao.enabled=false; },0.1);
  ab("no_bloom",[](RenderSettings& s){ s.bloom.enabled=false; },0.05);
  ab("no_fog",[](RenderSettings& s){ s.fog.enabled=false; },0.1);
  ab("exposure_+1",[](RenderSettings& s){ s.color.exposureCompensation=1.f; },2.0);
  ab("ssr_dof_mblur",[](RenderSettings& s){ s.ssr.enabled=true; s.dof.enabled=true; s.dof.focusDistance=4.f; s.motionBlur.enabled=true; },0.2);
  ab("night",[](RenderSettings& s){ s.sky.timeOfDay=1.f; },5.0);
  // ---- particles on the real GPU ----
  // The C++ side packs a particle instance into 48 bytes; the MSL struct must use packed_float3 or it reads 64-byte records (garbage sizes / positions, reads past the buffer).
  // A bright green additive quad is placed straight ahead of the camera: the centre of the image must turn green. With the old layout nothing (or garbage) appeared.
  {
    r.settings=RenderSettings::preset(QualityLevel::High); r.settings.dynamicResolution.enabled=false;
    scene.camera().position={0,4,18}; scene.camera().yaw=0; scene.camera().pitch=-.18f;
    const Vec3 fwd{0.f,std::sin(-.18f),-std::cos(-.18f)}; const Vec3 P{0.f+0.f,4.f+fwd.y*5.f,18.f+fwd.z*5.f};
    auto greenness=[&](const ImageStats& im){ double acc=0; int n=0; if(!im.valid||im.w<W||im.h<H) return 0.0;
      for(int y=(int)H/2-8;y<=(int)H/2+8;y++) for(int x=(int)W/2-8;x<=(int)W/2+8;x++){ const uint8_t* q=&im.px[((size_t)y*im.w+x)*4]; acc+=(double)q[1]-std::max(q[0],q[2]); n++; } return acc/n; };
    auto frames=[&](int n,auto submit){ for(int i=0;i<n;i++){ scene.update(1.f/60.f,{}); submit(); RenderStats st=scene.render(); CHECK(st.skipped==0); } return grab(*dev); };
    ImageStats none=frames(6,[]{}); const double g0=greenness(none);
    // CPU path: 100 instances, only the last one visible
    std::vector<ParticleInstanceGPU> inst(100); for(auto& g:inst){ g=ParticleInstanceGPU{}; }
    ParticleInstanceGPU& q=inst[99]; q.pos[0]=P.x; q.pos[1]=P.y; q.pos[2]=P.z; q.size=1.2f; q.color[0]=0.f; q.color[1]=6.f; q.color[2]=0.f; q.color[3]=1.f;
    ImageStats cpu=frames(6,[&]{ r.submitParticles(inst.data(),(uint32_t)inst.size(),TextureId{},true,1,1); });
    const double g1=greenness(cpu); std::printf("particles (CPU path): centre greenness %.1f -> %.1f\n",g0,g1); CHECK(g1-g0>60.0); writePPM(out+"/nexus_particles_cpu.ppm",cpu);
    // GPU compute path
    if(particles::GpuParticleSim::supported(r)){
      particles::GpuParticleSim sim(r); ParticleEmitterC c; c.gpu=true; c.blend=ParticleBlend::Additive; c.space=ParticleSpace::World; c.shape=EmitShape::Point; c.maxParticles=512; c.rate=400.f;
      c.lifeMin=c.lifeMax=1.5f; c.speedMin=c.speedMax=0.f; c.gravity=0.f; c.sizeStart=c.sizeEnd=1.2f; c.sizeVariance=0.f; c.colorStart=c.colorEnd=Vec3{0,1,0}; c.alphaStart=c.alphaEnd=1.f; c.fadeIn=0.f; c.intensity=6.f; c.loop=true;
      CHECK(sim.configure(c)); const Mat4 Wm=Mat4::TRS(P,Quat{},Vec3{1,1,1});
      ImageStats gpu=frames(40,[&]{ sim.update(1.f/60.f,Wm,Vec3{0,0,0},1.f); sim.submit(TextureId{}); });
      const double g2=greenness(gpu); std::printf("particles (GPU compute path): centre greenness %.1f -> %.1f\n",g0,g2); CHECK(g2-g0>60.0); writePPM(out+"/nexus_particles_gpu.ppm",gpu);
      sim.release(); frames(2,[]{});
    } else std::printf("particles (GPU compute path): compute not supported, skipped\n");
    scene.camera().yaw=0; scene.camera().pitch=-.18f;
  }
  rhi::MetalDiagnostics dg=rhi::metalDiagnostics(*dev);
  for(auto& m:dg.messages) std::printf("  metal: %s\n",m.c_str());
  CHECK(dg.commandBufferErrors==0&&dg.pipelineFailures==0&&dg.missingFunctions==0);
  std::printf(fails?"%d FAILED\n":"METAL RENDER TESTS PASSED\n",fails);
  return fails?1:0;
} }
