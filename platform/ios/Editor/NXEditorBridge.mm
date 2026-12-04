#import "NXEditorBridge.h"
#import "MetalDevice.h"
#include <os/proc.h>
#include "ImageIODecoder.h"
#include "AppleAudioBackend.h"
#include "core/JobSystem.h"
#include "core/Json.h"
#include "render/Renderer.h"
#include "assets/AssetManager.h"
#include "assets/Model.h"
#include "scene/Scene.h"
#include "world/World.h"
#include "editor/Editor.h"
// Owns the full engine stack for the editor app. Declaration order = destruction order (reverse): editor, world, assets, renderer, device.
@implementation NXEditorBridge {
  std::unique_ptr<nx::rhi::IRenderDevice> _device; std::unique_ptr<nx::JobSystem> _jobs; std::unique_ptr<nx::Renderer> _renderer;
  std::unique_ptr<nx::AssetManager> _assets; std::unique_ptr<nx::Scene> _scene; std::unique_ptr<nx::World> _world; std::unique_ptr<nx::editor::Editor> _editor;
}
static NSString* NS(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }
- (instancetype)initWithView:(MTKView *)view projectPath:(NSString *)projectPath {
  if ((self = [super init])) {
    nx::setPlatformImageDecoder(&nx::platform::decodeWithImageIO);
    if (NSNumber *lim = [[NSUserDefaults standardUserDefaults] objectForKey:@"nexus.textureLimit"]) nx::setModelTextureLimit((uint32_t)lim.unsignedIntValue);   // model texture size limit chosen in the Assets tab (default 2048)
    _device = nx::rhi::createMetalDevice(view); if (!_device) return nil;
    _renderer = std::make_unique<nx::Renderer>(*_device);
    _jobs = std::make_unique<nx::JobSystem>(); _renderer->setJobSystem(_jobs.get());
    nx::AssetManagerDesc d; d.backgroundThread = true; d.autoLod.enabled = true; /* Stage 10.2: LOD levels for imported static models */ _assets = std::make_unique<nx::AssetManager>(*_renderer, d);
    {   // Mobile defaults (the engine default is High at full resolution, which saturates an A14): Medium preset, textures capped at 2048, dynamic resolution driven by the real GPU time.
      nx::RenderSettings rs = nx::RenderSettings::preset(nx::QualityLevel::Medium);
      rs.renderScale = 0.85f; rs.shadows.maxDistance = 40.f;
      rs.dynamicResolution.enabled = true; rs.dynamicResolution.targetFrameMs = 16.0f; rs.dynamicResolution.minScale = 0.55f; rs.dynamicResolution.maxScale = 1.0f; rs.dynamicResolution.step = 0.1f; rs.dynamicResolution.settleFrames = 12;
      _renderer->settings = rs;
      _renderer->configureMemory((uint64_t)[NSProcessInfo processInfo].physicalMemory, (uint64_t)os_proc_available_memory());   // same per-device texture/mesh budgets as the game app (the editor never set them)
      _renderer->textures().setMaxDimension(2048);
    }
    _scene = std::make_unique<nx::Scene>();
    _world = std::make_unique<nx::World>(*_scene, *_renderer, *_assets);
    _editor = std::make_unique<nx::editor::Editor>(*_world);
    _editor->bundledAssetsRoot = std::string([[[NSBundle mainBundle] resourcePath] UTF8String]) + "/assets";   // bundled characters (assets/models) listed in the Animation tab
    _editor->bundledAnimationLibrary = std::string([[[NSBundle mainBundle] resourcePath] UTF8String]) + "/assets/animations";   // shared clips (Idle/Walk/Run/Jump...) for every Mixamo-skeleton character
    { std::string aerr; if(!_editor->attachAudioBackend(nx::audio::makeAppleAudioBackend(),&aerr)) NSLog(@"[nexus] audio disabled: %s",aerr.c_str()); }   // UNVERIFIED (never built on a device)
    std::string err; if (!_editor->openProject(projectPath.UTF8String, &err)) NSLog(@"NEXUS editor: project open failed: %s", err.c_str());
    CGSize s = view.drawableSize; _editor->resizeViewport((uint32_t)s.width, (uint32_t)s.height);
  } return self;
}
- (void)drawableSizeWillChange:(CGSize)size { if (_editor && size.width > 0 && size.height > 0) _editor->resizeViewport((uint32_t)size.width, (uint32_t)size.height); }
- (void)frameWithDeltaTime:(float)dt { if (!_editor) return; if (dt > 0.1f) dt = 0.1f; _editor->setGpuMs(_device->lastGpuFrameMs()); _editor->frame(dt); }
- (NSString *)panelJSON:(NSString *)panelId { if(!_editor) return @"{}"; return NS(_editor->panel(panelId.UTF8String).dump()); }
- (NSArray<NSString *> *)panelIds { if(!_editor) return @[]; NSMutableArray *a = [NSMutableArray new]; for (auto& id : _editor->panelIds()) [a addObject:NS(id)]; return a; }
- (NSString *)menusJSON { if(!_editor) return @"{}"; return NS(_editor->menus().dump()); }
- (NSString *)perform:(NSString *)action args:(NSString *)argsJSON {
  if (!_editor) return @"{}";
  nx::Json args = nx::Json::object();
  if (argsJSON.length) { nx::Json parsed; if (nx::Json::parse(argsJSON.UTF8String, parsed) && parsed.isObject()) args = parsed; }
  return NS(_editor->perform(action.UTF8String, args).dump());
}
- (uint64_t)revision { if(!_editor) return 0; return _editor->revision(); }
- (void)tapAt:(CGPoint)p additive:(BOOL)additive { if(!_editor) return; _editor->onTap((float)p.x, (float)p.y, additive); }
- (BOOL)dragBeginAt:(CGPoint)p { if(!_editor) return NO; return _editor->onDragBegin((float)p.x, (float)p.y); }
- (void)dragMoveAt:(CGPoint)p delta:(CGPoint)d { if(!_editor) return; _editor->onDragMove((float)p.x, (float)p.y, (float)d.x, (float)d.y); }
- (void)dragEnd { if(!_editor) return; _editor->onDragEnd(); }
- (void)panDX:(float)dx dy:(float)dy { if(!_editor) return; _editor->onPan(dx, dy); }
- (void)pinch:(float)scale { if(!_editor) return; _editor->onPinch(scale); }
- (BOOL)playerActive { if(!_editor) return NO; return _editor->playerActive(); }
- (void)playerMoveX:(float)x y:(float)y { if(!_editor) return; _editor->playerMove(x, y); }
- (void)playerJump { if(!_editor) return; _editor->playerJump(); }
- (void)playerLookDX:(float)dx dy:(float)dy { if(!_editor) return; _editor->playerLook(dx, dy); }
- (void)playerZoom:(float)factor { if(!_editor) return; _editor->playerZoom(factor); }
// Orderly teardown when the project is closed: stop Play, then release the stack from the top down. The device is destroyed last and drains the in-flight GPU frames
// in its destructor; doing this explicitly (not from dealloc, which can run mid-dismiss) avoids freeing resources a queued frame still uses.
- (void)shutdown {
  if (!_editor) return;
  if (_editor->isPlaying()) _editor->stop();
  _editor.reset(); _world.reset(); _scene.reset(); _assets.reset(); _renderer.reset(); _jobs.reset(); _device.reset();
}
- (void)dealloc { [self shutdown]; }
@end
