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
  rhi::MetalDiagnostics dg=rhi::metalDiagnostics(*dev);
  for(auto& m:dg.messages) std::printf("  metal: %s\n",m.c_str());
  CHECK(dg.commandBufferErrors==0&&dg.pipelineFailures==0&&dg.missingFunctions==0);
  std::printf(fails?"%d FAILED\n":"METAL RENDER TESTS PASSED\n",fails);
  return fails?1:0;
} }
