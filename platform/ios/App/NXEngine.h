#import <Foundation/Foundation.h>
#import <MetalKit/MetalKit.h>
// Pure Objective-C interface so Swift can import it through the bridging header (no C++ types leak out).
@interface NXEngine : NSObject
- (nullable instancetype)initWithView:(MTKView *)view;
- (void)drawableSizeWillChange:(CGSize)size;
- (void)frameWithDeltaTime:(float)dt;                       // update + render one frame
- (void)setMoveForward:(float)f strafe:(float)s up:(float)u;  // axes in [-1,1]
- (void)addZoom:(float)meters;                              // pinch: metres dollied along the view direction (accumulated until next frame)
- (NSInteger)touchBeganAtX:(float)x y:(float)y;             // reusable touch API for games: returns a slot id 0..9 (or -1), feeds nx::InputState
- (void)touchMovedId:(NSInteger)i x:(float)x y:(float)y;
- (void)touchEndedId:(NSInteger)i cancelled:(BOOL)c;
@property (nonatomic, readonly) NSInteger activeTouchCount;
@property (nonatomic, readonly) NSInteger framesRendered;
- (void)pause;                                              // call on willResignActive / didEnterBackground: stops rendering
- (void)resume;                                             // call on didBecomeActive
@property (nonatomic, readonly, getter=isPaused) BOOL paused;
- (void)addLookDX:(float)dx dy:(float)dy;                   // radians, accumulated until next frame
- (void)cycleQuality;                                        // Low -> Medium -> High -> Ultra (Stage 3.2 presets)
- (void)setDisplayMaxFramesPerSecond:(NSInteger)fps preferred:(NSInteger)preferred;   // UIScreen.maximumFramesPerSecond (30/60/120) and what the game wants
- (void)didReceiveMemoryWarning;                             // Stage 10.2: call from UIViewController.didReceiveMemoryWarning
- (void)setQualityProfile:(NSInteger)profile;                // Stage 10.2: 0 balanced, 1 quality, 2 performance
@property (nonatomic, readonly) NSInteger targetFramesPerSecond;                      // governor decision (thermal state / Low Power Mode / measured frame time): apply to MTKView.preferredFramesPerSecond
@property (nonatomic, readonly) NSInteger qualityLevel;                               // 0 = full ... 4 = minimum
@property (nonatomic, readonly) NSString *statsText;
- (NSString *)profilerText;   // Stage 10: FPS avg/min/1% low, percentiles, hitches + CPU zones (only meaningful after setProfilingEnabled:YES)
- (void)setProfilingEnabled:(BOOL)on;
@end
