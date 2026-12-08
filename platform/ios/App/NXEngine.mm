#import "NXEngine.h"
#import "MetalDevice.h"
#import <os/proc.h>
#include "ImageIODecoder.h"
#include "render/SampleScene.h"
#include "core/JobSystem.h"
#include "render/PerformanceGovernor.h"
#include "core/FrameClock.h"
#include "core/Profiler.h"
#include "core/Input.h"
#include <cmath>
@implementation NXEngine {
  std::unique_ptr<nx::rhi::IRenderDevice> _device; std::unique_ptr<nx::JobSystem> _jobs; std::unique_ptr<nx::SampleScene> _scene;
  nx::SampleInput _in; nx::InputState _touch; nx::RenderStats _stats; BOOL _paused; uint32_t _framesRendered;   // _touch: engine-wide input snapshot (scripts / games read it); _in: demo-scene camera input
  nx::FrameClock _clock; nx::FrameStats _fstats;   // Stage 10 (UNVERIFIED on device): stable dt + rolling frame statistics
  nx::PerformanceGovernor _gov; nx::RenderSettings _base; bool _haveBase; uint32_t _memFrame;   // UNVERIFIED on device (Stage 9.4): the governor itself is covered by governor_tests
}
- (instancetype)initWithView:(MTKView *)view {
  if ((self = [super init])) {
    nx::setPlatformImageDecoder(&nx::platform::decodeWithImageIO);   // fallback for formats the built-in decoders reject
    _device = nx::rhi::createMetalDevice(view); if (!_device) return nil;
    NSString *assets = [[[NSBundle mainBundle] resourcePath] stringByAppendingPathComponent:@"assets"];
    _scene = std::make_unique<nx::SampleScene>(*_device, std::string(assets.UTF8String));
    if (!_scene->assetWarnings().empty()) NSLog(@"NEXUS asset warnings:\n%s", _scene->assetWarnings().c_str());
    _jobs = std::make_unique<nx::JobSystem>(); _scene->renderer().setJobSystem(_jobs.get());
    // Stage 10.2 (UNVERIFIED on device): memory budgets follow the device. os_proc_available_memory() is the real per-process allowance (iOS 13+).
    _scene->renderer().configureMemory((uint64_t)[NSProcessInfo processInfo].physicalMemory, (uint64_t)os_proc_available_memory());
    CGSize s = view.drawableSize; _scene->resize((uint32_t)s.width, (uint32_t)s.height);
  } return self;
}
- (void)drawableSizeWillChange:(CGSize)size { if (_scene) _scene->resize((uint32_t)size.width, (uint32_t)size.height); }
- (void)addZoom:(float)meters { if (std::isfinite(meters)) _in.zoom += meters; }
- (NSInteger)touchBeganAtX:(float)x y:(float)y { return _touch.touchBegin(x, y); }                       // reusable game input API (-1 when all 10 slots are busy)
- (void)touchMovedId:(NSInteger)i x:(float)x y:(float)y { _touch.touchMove((int)i, x, y); }
- (void)touchEndedId:(NSInteger)i cancelled:(BOOL)c { _touch.touchEnd((int)i, c); }
- (NSInteger)activeTouchCount { return _touch.touchCount(); }
- (void)pause { _paused = YES; }
- (void)resume { _paused = NO; _clock = nx::FrameClock(); [self setDisplayRefreshRateKeep]; }   // dt restarts: the time spent in background must not become one huge frame
- (BOOL)isPaused { return _paused; }
- (NSInteger)framesRendered { return _framesRendered; }
- (void)setMoveForward:(float)f strafe:(float)s up:(float)u { _in.moveForward = f; _in.moveStrafe = s; _in.moveUp = u; }
- (void)addLookDX:(float)dx dy:(float)dy { _in.lookDX += dx; _in.lookDY += dy; }
- (void)frameWithDeltaTime:(float)dt {
  if (_paused) return;                                       // never submit GPU work while the app is inactive / in background (iOS terminates apps that do)
  _touch.beginFrame();                                       // clear one-frame edges BEFORE the next UIKit events are fed
  const float rawDt = dt; dt = _clock.tick(rawDt);           // sanitised, clamped (pauses / backgrounding) and smoothed dt; _clock.time() keeps the exact elapsed time
  if (!_haveBase) { _base = _scene->renderer().settings; _haveBase = true; }
  nx::GovernorInput gi; gi.frameMs = rawDt * 1000.f; gi.gpuMs = _device->lastGpuFrameMs();
  NSProcessInfo *pi = [NSProcessInfo processInfo];
  gi.thermal = (nx::ThermalState)pi.thermalState;            // Nominal / Fair / Serious / Critical share the same order
  gi.lowPower = pi.lowPowerModeEnabled;
  if ((_memFrame++ & 255u) == 0) { const uint64_t av = (uint64_t)os_proc_available_memory(); if (av && av < (150ull << 20)) _scene->renderer().trimMemory(nx::MemoryPressure::Warning); }   // proactive: little headroom left before jetsam (polled ~every 4 s)
  _gov.update(gi); _gov.apply(_base, _scene->renderer().settings);   // user quality (cycleQuality) is the base; the governor only lowers it
  _scene->update(dt, _in); _in.lookDX = _in.lookDY = 0; _stats = _scene->render();
  _in.zoom = 0; _framesRendered++;
  _fstats.push(rawDt * 1000.0, _device->lastGpuFrameMs()); nx::Profiler::instance().endFrame();
}
- (void)setDisplayRefreshRateKeep { _clock.setRefreshRate((double)_gov.state().targetFps); }
- (void)setDisplayMaxFramesPerSecond:(NSInteger)fps preferred:(NSInteger)preferred {
  nx::GovernorConfig c = _gov.config(); c.maxFps = (int)fps; c.preferredFps = (int)preferred; _gov.setConfig(c);
  _clock.setRefreshRate((double)nx::FrameClock::clampTarget((int)preferred, (int)fps)); _fstats.setTargetFps((double)nx::FrameClock::clampTarget((int)preferred, (int)fps));   // never assumes a rate the display does not report
}
- (void)didReceiveMemoryWarning { if (_scene) _scene->renderer().trimMemory(nx::MemoryPressure::Critical); }   // UIKit memory warning: drop streaming mips, CPU caches, unused GPU resources
- (void)setQualityProfile:(NSInteger)profile {   // 0 balanced, 1 quality, 2 performance
  if (profile < 0 || profile > 2) return; _gov.setProfile((nx::QualityProfile)profile);
}
- (NSInteger)targetFramesPerSecond { return _gov.state().targetFps; }
- (NSInteger)qualityLevel { return _gov.state().level; }
- (void)cycleQuality {
  nx::Renderer &r = _scene->renderer(); int q = ((int)r.settings.quality + 1) % 5;
  _base = nx::RenderSettings::preset((nx::QualityLevel)q); _haveBase = true; r.settings = _base;
}
- (NSString *)profilerText {   // avg / min FPS, 1 % low, percentiles, hitches since the last reset + the CPU zones of the previous frame
  const nx::FrameStatsSummary s = _fstats.summary(); NSMutableString *t = [NSMutableString stringWithFormat:@"%.0f fps avg | %.0f min | %.0f 1%% low | p50 %.1f p95 %.1f p99 %.1f ms | hitches %u over-budget %u", s.avgFps, s.minFps, s.onePercentLowFps, s.p50Ms, s.p95Ms, s.p99Ms, s.hitches, s.overBudget];
  for (const nx::ZoneSample &z : nx::Profiler::instance().lastFrame()) if (z.calls) [t appendFormat:@"\n%s %.2f ms", z.name.c_str(), z.ms]; return t;
}
- (void)setProfilingEnabled:(BOOL)on { nx::Profiler::instance().setEnabled(on); if (!on) _fstats.reset(); }
- (NSString *)statsText {
  const nx::TextureStats &ts = _scene->renderer().textures().stats();
  const nx::AssetStats as = _scene->assets().stats();
  static const char *q[5] = {"Low", "Medium", "High", "Ultra", "Super XDR"};
  return [NSString stringWithFormat:@"%s %s %ux%u | drawn %u culled %u | draws %u passes %u\nlights %u shadowed %u | GPU %.2f ms | RT %.1f MB tex %.1f MB | models %u ready %u loading %u failed",
          _device->backendName(), q[(int)_scene->renderer().settings.quality], _stats.renderWidth, _stats.renderHeight, _stats.drawn, _stats.culled,
          _stats.drawCalls, _stats.passes, _stats.lightsVisible, _stats.lightsShadowed, _device->lastGpuFrameMs(),
          _stats.renderTargetBytes / 1048576.0, ts.gpuBytes / 1048576.0, as.ready, as.loading, as.failed];
}
@end
