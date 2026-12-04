#import <Foundation/Foundation.h>
#import <MetalKit/MetalKit.h>
// Pure Objective-C interface (no C++ types) between the Swift editor UI and the headless C++ editor (editor/Editor.h).
// All UI data is JSON text produced by the C++ side; all user intent goes back through -perform:args:.
// UNVERIFIED: never compiled (no macOS in the development sandbox).
@interface NXEditorBridge : NSObject
- (nullable instancetype)initWithView:(MTKView *)view projectPath:(NSString *)projectPath;
- (void)drawableSizeWillChange:(CGSize)size;
- (void)frameWithDeltaTime:(float)dt;                          // update + render one frame (viewport + overlay)
- (NSString *)panelJSON:(NSString *)panelId;                   // "hierarchy","inspector","assets","console","materials","scene","toolbar","status"
- (NSArray<NSString *> *)panelIds;
- (NSString *)menusJSON;
- (NSString *)perform:(NSString *)action args:(NSString *)argsJSON;   // returns the action's JSON result
@property (nonatomic, readonly) uint64_t revision;             // changes whenever the scene/selection/log changed -> UI refresh
// Viewport gestures, coordinates in drawable pixels (points * contentScaleFactor).
- (void)tapAt:(CGPoint)p additive:(BOOL)additive;
- (BOOL)dragBeginAt:(CGPoint)p;                                // YES when a gizmo handle was grabbed
- (void)dragMoveAt:(CGPoint)p delta:(CGPoint)d;
- (void)dragEnd;
- (void)panDX:(float)dx dy:(float)dy;
- (void)pinch:(float)scale;
// Stage 11 play-mode player (all no-ops unless a Player object is being driven).
- (BOOL)playerActive;
- (void)playerMoveX:(float)x y:(float)y;                       // joystick, x right / y forward, unit disc
- (void)playerJump;
- (void)playerLookDX:(float)dx dy:(float)dy;                   // finger drag in points
- (void)playerZoom:(float)factor;
- (void)shutdown;                                              // closes the project: stops Play and releases the engine (safe to call twice; later calls are no-ops)
@end
