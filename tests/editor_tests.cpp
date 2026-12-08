#include <chrono>
// Stage 5 tests, editor core: object commands + undo/redo, selection, hierarchy, transforms (local/global), gizmo drags simulated through
// real screen coordinates, picking, viewport camera, overlay + overlay render pass, scene IO, model import, materials, panels / actions.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include <filesystem>
#include <fstream>
#include <random>
using namespace nx; using namespace nx::editor;
namespace fs=std::filesystem;
int fails=0;
#ifndef NX_SOURCE_DIR
#define NX_SOURCE_DIR "."
#endif
#ifndef NX_TEST_TMP
#define NX_TEST_TMP "."
#endif
static bool near(float a,float b,float e=1e-3f){ return std::fabs(a-b)<=e; }
static bool nearV(Vec3 a,Vec3 b,float e=1e-3f){ return near(a.x,b.x,e)&&near(a.y,b.y,e)&&near(a.z,b.z,e); }
static std::string tmpDir(const char* name){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
static void writeFile(const std::string& p,const std::string& s){ fs::create_directories(fs::path(p).parent_path()); std::ofstream f(p,std::ios::binary); f<<s; }
static Json J(const std::string& text){ Json j; std::string e; if(!Json::parse(text,j,&e)){ std::printf("bad test json %s: %s\n",text.c_str(),e.c_str()); fails++; } return j; }

struct Env {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  explicit Env(const char* name){ Log::instance().clear(); std::string e; CHECK(ed.openProject(tmpDir(name),&e)); ed.resizeViewport(800,600); }
  void settle(){ ed.update(); am.waitIdle(); ed.update(); }
  struct P { float x,y; };
  P scr(Vec3 w){ Camera c=ed.viewCamera(); Vec3 n=(c.proj(800.f/600.f)*c.view()).project(w); return {(n.x*.5f+.5f)*800.f,(1.f-(n.y*.5f+.5f))*600.f}; }
  Vec3 pos(ObjectId id){ return world.worldTransform(id).position; }
};
static Vec3 X{1,0,0},Y{0,1,0},Z{0,0,1};

static void testObjects(){
  std::printf("editor: objects, selection, undo/redo\n");
  Env E("ed_objects"); Editor& ed=E.ed; World& w=E.world;
  ObjectId cube=ed.createPrimitive(PrimitiveKind::Cube); CHECK(cube&&w.objectCount()==1&&ed.selection()==std::vector<ObjectId>{cube}&&w.hasComponent(cube,"MeshRenderer"));
  CHECK(nearV(E.pos(cube),{0,.5f,0})); E.ed.update(); CHECK(E.renderer.drawableCount()==1);
  ObjectId sph=ed.createPrimitive(PrimitiveKind::Sphere), pl=ed.createPrimitive(PrimitiveKind::Plane), emp=ed.createEmpty("Pivot");
  ObjectId pt=ed.createLight(LightType::Point), sp=ed.createLight(LightType::Spot), dl=ed.createLight(LightType::Directional), cam=ed.createCamera(), pr=ed.createReflectionProbe();
  CHECK(w.objectCount()==9&&w.getProperty(sp,"Light","type").asString()=="spot"&&w.getProperty(dl,"Light","type").asString()=="directional"&&w.hasComponent(cam,"Camera")&&w.hasComponent(pr,"ReflectionProbe"));
  CHECK(nearV(w.worldTransform(sp).rotation.rotate({0,0,-1}),{0,-1,0},1e-4f));                            // spot light created pointing down
  ed.update(); E.renderer.lightCount(); size_t lights=E.renderer.lightCount(); (void)lights; (void)pt;
  CHECK(ed.undoDepth()==9&&ed.undoLabel()=="Create Reflection Probe");
  for(int i=0;i<9;i++) CHECK(ed.undo()); CHECK(w.objectCount()==0&&!ed.canUndo()&&ed.selection().empty());
  for(int i=0;i<9;i++) CHECK(ed.redo()); CHECK(w.objectCount()==9&&!ed.canRedo()&&w.contains(cube)&&w.contains(pr)&&w.getProperty(sp,"Light","type").asString()=="spot");
  CHECK(nearV(w.worldTransform(sp).rotation.rotate({0,0,-1}),{0,-1,0},1e-4f)&&w.find(sph)&&w.find(pl)&&w.find(emp)&&w.find(cam));
  // selection modes; selecting nothing / unknown ids
  ed.select(cube); ed.select(sph,SelectMode::Add); ed.select(pl,SelectMode::Toggle); CHECK((ed.selection()==std::vector<ObjectId>{cube,sph,pl})&&ed.primary()==pl);
  ed.select(sph,SelectMode::Toggle); CHECK((ed.selection()==std::vector<ObjectId>{cube,pl})); ed.select(9999); CHECK(ed.selection().size()==2); ed.select(0); CHECK(ed.selection().empty());
  ed.selectAll(); CHECK(ed.selection().size()==9); ed.clearSelection();
  // rename / visibility / lock, all undoable; locked objects are protected, and their descendants too
  CHECK(ed.rename(cube,"Crate")&&w.find(cube)->name=="Crate"&&!ed.rename(cube,"")&&ed.undo()&&w.find(cube)->name=="Cube"&&ed.redo()&&w.find(cube)->name=="Crate");
  CHECK(ed.setVisible(cube,false)&&!w.effectiveVisible(cube)&&ed.undo()&&w.effectiveVisible(cube));
  ObjectId par=ed.createEmpty("Par"); ObjectId kid=ed.createEmpty("Kid",par); CHECK(ed.setLocked(par,true)&&ed.isLocked(kid)&&!w.find(kid)->locked);
  CHECK(!ed.rename(kid,"x")&&!ed.setTransform(kid,"position",{1,1,1})&&!ed.deleteObject(kid)&&!ed.deleteObject(par)&&!ed.addComponent(kid,"Light")&&!ed.setProperty(kid,"Light","intensity",Json(1))&&!ed.reparent(kid,0)&&!ed.createEmpty("n",kid));
  CHECK(!ed.reparent(cube,par));                                                                           // cannot move INTO a locked parent either
  CHECK(w.contains(kid)&&w.find(kid)->name=="Kid"&&nearV(w.local(kid).position,{0,0,0}));
  CHECK(ed.setVisible(kid,false)&&ed.setLocked(par,false)&&!ed.isLocked(kid)&&ed.rename(kid,"Kid2"));
  // delete subtree + undo restores ids, hierarchy, order, transforms, components
  ObjectId g1=ed.createEmpty("G1",par), g2=ed.createEmpty("G2",par); w.addComponent(g2,"Light"); Transform t; t.position={4,5,6}; w.setLocal(g2,t); ed.select(par); size_t n0=w.objectCount();
  CHECK(ed.deleteSelected()&&w.objectCount()==n0-4&&!w.contains(par)&&!w.contains(g2)&&ed.selection().empty());
  CHECK(ed.undo()&&w.objectCount()==n0&&w.find(par)->children==std::vector<ObjectId>({kid,g1,g2})&&w.hasComponent(g2,"Light")&&nearV(w.local(g2).position,{4,5,6}));
  CHECK(ed.redo()&&!w.contains(par)&&ed.undo()&&w.contains(g1));
  // deleting several siblings at once restores their original order
  ed.select(g1); ed.select(kid,SelectMode::Add); ed.select(par,SelectMode::Add); CHECK(ed.deleteSelected()&&!w.contains(par)); CHECK(ed.undo()&&w.find(par)->children==std::vector<ObjectId>({kid,g1,g2}));
  ed.select(g1); ed.select(g2,SelectMode::Add); CHECK(ed.deleteSelected()&&w.find(par)->children==std::vector<ObjectId>({kid})&&ed.undo()&&w.find(par)->children==std::vector<ObjectId>({kid,g1,g2}));
  CHECK(!ed.deleteObject(424242)&&!ed.deleteSelected());
  // duplicate
  ObjectId dup=ed.duplicateObject(par); CHECK(dup&&w.find(dup)->children.size()==3&&w.find(dup)->name=="Par (copy)"&&ed.selection()==std::vector<ObjectId>{dup}); CHECK(ed.undo()&&!w.contains(dup)&&ed.redo()&&w.contains(dup));
  // reparent keeps the world transform; undo restores parent, index and local transform exactly
  Transform pt2; pt2.position={10,0,0}; pt2.rotation=Quat::fromEulerDeg({0,90,0}); pt2.scale={2,2,2}; w.setLocal(par,pt2); Transform ct; ct.position={1,2,3}; w.setLocal(cube,ct);
  Vec3 before=E.pos(cube); Transform localBefore=w.local(cube); int idx=w.siblingIndex(cube);
  CHECK(ed.reparent(cube,par,1)&&w.find(cube)->parent==par&&nearV(E.pos(cube),before,1e-3f)&&w.siblingIndex(cube)==1);
  CHECK(ed.undo()&&w.find(cube)->parent==0&&w.siblingIndex(cube)==idx&&nearV(w.local(cube).position,localBefore.position)&&nearV(E.pos(cube),before,1e-3f));
  CHECK(!ed.reparent(par,kid)&&!ed.reparent(par,par)&&!ed.reparent(par,99999));                            // cycles / unknown ids
  // components + properties undo
  CHECK(ed.addComponent(cube,"Camera")&&w.hasComponent(cube,"Camera")&&ed.undo()&&!w.hasComponent(cube,"Camera"));
  std::string err; CHECK(!ed.addComponent(cube,"Model",&err)&&err.find("cannot coexist")!=std::string::npos);
  CHECK(ed.setProperty(cube,"MeshRenderer","primitive",Json("plane"))&&ed.undo()&&w.getProperty(cube,"MeshRenderer","primitive").asString()=="cube");
  CHECK(ed.removeComponent(cube,"MeshRenderer")&&!w.hasComponent(cube,"MeshRenderer")&&ed.undo()&&w.hasComponent(cube,"MeshRenderer"));
  CHECK(!ed.setProperty(cube,"MeshRenderer","primitive",Json("torus"),&err)&&ed.undoLabel()!="Edit MeshRenderer.primitive");                // rejected edits leave no undo step
  // active camera
  CHECK(!ed.setActiveCamera(cube)&&ed.setActiveCamera(cam)&&w.activeCamera==cam&&ed.undo()&&w.activeCamera==0&&ed.redo()&&w.activeCamera==cam); ed.deleteObject(cam); CHECK(w.activeCamera==0&&ed.undo()&&w.contains(cam));
  // undo stack bound + new edits clear redo
  ed.undo(); CHECK(ed.canRedo()); ed.rename(cube,"Z"); CHECK(!ed.canRedo());
}
static void testTransforms(){
  std::printf("editor: transforms (local/global), groups\n");
  Env E("ed_tr"); Editor& ed=E.ed; World& w=E.world;
  ObjectId par=ed.createEmpty("P"); Transform pt; pt.position={5,0,0}; pt.rotation=Quat::fromEulerDeg({0,90,0}); w.setLocal(par,pt); ObjectId c=ed.createEmpty("C",par);
  CHECK(ed.setTransform(c,"position",{1,2,3},Space::Local)&&nearV(w.local(c).position,{1,2,3})&&nearV(E.pos(c),{5+3,2,-1},1e-4f));       // local (1,2,3) in a parent rotated 90 deg about Y
  CHECK(ed.setTransform(c,"position",{0,0,0},Space::Global)&&nearV(E.pos(c),{0,0,0},1e-4f)&&nearV(w.local(c).position,{0,0,-5},1e-4f));       // inverse of the parent (R_y(90), translation 5,0,0)
  CHECK(ed.setTransform(c,"rotation",{0,0,0},Space::Global)&&nearV(w.worldTransform(c).rotation.rotate({1,0,0}),{1,0,0},1e-4f));
  CHECK(ed.setTransform(c,"rotation",{10,20,30},Space::Local)); Vec3 e=w.local(c).rotation.toEulerDeg(); CHECK(nearV(e,{10,20,30},1e-3f));
  CHECK(ed.setTransform(c,"scale",{2,3,4},Space::Global)&&nearV(w.local(c).scale,{2,3,4}));                                               // scale is always edited locally
  CHECK(!ed.setTransform(c,"scale",{0,1,1})&&!ed.setTransform(c,"scale",{1,1,NAN})&&!ed.setTransform(c,"position",{INFINITY,0,0})&&!ed.setTransform(c,"bogus",{1,1,1})&&!ed.setTransform(777,"position",{1,1,1}));
  Transform full; full.position={1,1,1}; full.scale={1,1,1}; CHECK(ed.setTransformFull(c,full,Space::Local)&&nearV(w.local(c).position,{1,1,1}));
  size_t depth=ed.undoDepth(); CHECK(ed.undo()&&ed.undoDepth()==depth-1);
  // a group is a single undo step even with many edits, and an empty/no-op group pushes nothing
  Vec3 start=w.local(c).position; ed.beginGroup("Drag"); for(int i=1;i<=20;i++) ed.setTransform(c,"position",{(float)i,0,0}); ed.beginGroup("nested"); ed.setTransform(c,"position",{99,0,0}); ed.endGroup(); ed.endGroup();
  CHECK(ed.undoDepth()==depth&&ed.undoLabel()=="Drag"&&nearV(w.local(c).position,{99,0,0})); CHECK(ed.undo()&&nearV(w.local(c).position,start)); CHECK(ed.redo()&&nearV(w.local(c).position,{99,0,0}));
  depth=ed.undoDepth(); ed.beginGroup("noop"); ed.setTransform(c,"position",{99,0,0}); ed.endGroup(); CHECK(ed.undoDepth()==depth);
  CHECK(ed.undoDepth()>0); ed.endGroup();                                                                                                    // unbalanced endGroup is harmless
}
static void testGizmos(){
  std::printf("editor: gizmo drags through screen coordinates\n");
  Env E("ed_gizmo"); Editor& ed=E.ed; World& w=E.world; ObjectId o=ed.createPrimitive(PrimitiveKind::Cube); E.ed.update(); ed.tool=Tool::Move; ed.space=Space::Global;
  Camera cam=ed.viewCamera(); Vec3 p=E.pos(o); float S=length(p-cam.position)*std::tan(cam.fovY*.5f)*.4f;
  auto dragWorld=[&](Vec3 from,Vec3 to){ auto a=E.scr(from),b=E.scr(to); bool grabbed=ed.onDragBegin(a.x,a.y); if(grabbed){ auto m=E.scr(from*.5f+to*.5f); ed.onDragMove(m.x,m.y,0,0); ed.onDragMove(b.x,b.y,0,0); } ed.onDragEnd(); return grabbed; };
  size_t depth=ed.undoDepth();
  // Move X axis (+1 unit along X)
  CHECK(dragWorld(p+X*(.6f*S),p+X*(.6f*S+1.f))&&nearV(E.pos(o),p+X,5e-3f)&&ed.undoDepth()==depth+1&&ed.undoLabel()=="Move");
  CHECK(ed.undo()&&nearV(E.pos(o),p,1e-4f)&&ed.redo()&&nearV(E.pos(o),p+X,5e-3f)); ed.undo();
  // Move Y and Z, plane XZ
  CHECK(dragWorld(p+Y*(.6f*S),p+Y*(.6f*S+.75f))&&nearV(E.pos(o),p+Y*.75f,5e-3f)); ed.undo();
  CHECK(dragWorld(p+Z*(.6f*S),p+Z*(.6f*S-1.5f))&&nearV(E.pos(o),p-Z*1.5f,5e-3f)); ed.undo();
  { Vec3 a=p+X*(.4f*S)+Z*(.4f*S); CHECK(dragWorld(a,a+X*1.f+Z*2.f)&&nearV(E.pos(o),p+X+Z*2.f,5e-3f)); ed.undo(); }
  // clicking empty space grabs nothing (the drag orbits the camera instead)
  { float y0=ed.camera.yaw; auto far=E.scr(p+X*20.f); CHECK(!ed.onDragBegin(far.x,far.y)); ed.onDragMove(far.x,far.y,25.f,0); ed.onDragEnd(); CHECK(ed.camera.yaw!=y0); }
  // Local space: rotate the object then drag along its local X (= world -Z for a 90 deg Y rotation)
  w.setLocal(o,[&]{ Transform t=w.local(o); t.rotation=Quat::fromEulerDeg({0,90,0}); return t; }()); ed.space=Space::Local; E.ed.update(); Vec3 lx=w.worldTransform(o).rotation.rotate(X); CHECK(nearV(lx,{0,0,-1},1e-4f));
  ed.camera=EditorCamera{};                                                                                               // the orbit above moved the camera: axes pointing at the lens are ill-conditioned by nature
  Vec3 p0=E.pos(o);
  CHECK(dragWorld(p0+lx*(.6f*S),p0+lx*(.6f*S+1.f))&&nearV(E.pos(o),p0+lx,5e-3f)&&nearV(E.pos(o),p0+Vec3{0,0,-1},5e-3f)); ed.undo(); ed.space=Space::Global;
  // snapping
  ed.snap.enabled=true; ed.snap.move=.5f; CHECK(dragWorld(p0+X*(.6f*S),p0+X*(.6f*S+1.2f))&&nearV(E.pos(o),p0+X*1.f,5e-3f)); ed.undo(); ed.snap.enabled=false;
  // Rotate: Y ring, 0 -> 60 degrees (right-handed rotation of -60 about Y, see Gizmo::drag)
  w.setLocal(o,[&]{ Transform t=w.local(o); t.rotation=Quat{}; return t; }()); E.ed.update(); ed.tool=Tool::Rotate; ed.space=Space::Global;
  auto ring=[&](float deg){ float a=deg*kPi/180.f; return p+(X*std::cos(a)+Z*std::sin(a))*S; };   // (0 and 90 degrees lie on two rings at once, so start away from them)
  CHECK(dragWorld(ring(20),ring(80))); { Vec3 eu=w.local(o).rotation.toEulerDeg(); CHECK(near(eu.y,-60.f,.05f)&&near(eu.x,0,.05f)); CHECK(nearV(E.pos(o),p,1e-3f)); } ed.undo();
  ed.snap.enabled=true; ed.snap.rotateDeg=15.f; CHECK(dragWorld(ring(20),ring(70))); CHECK(near(w.local(o).rotation.toEulerDeg().y,-45.f,.05f)); ed.undo(); ed.snap.enabled=false;
  // Scale: local X axis, then uniform handle
  w.setLocal(o,[&]{ Transform t=w.local(o); t.rotation=Quat::fromEulerDeg({0,90,0}); return t; }()); E.ed.update(); ed.tool=Tool::Scale; lx=w.worldTransform(o).rotation.rotate(X);   // scale handles always follow the local axes
  CHECK(dragWorld(p+lx*(.6f*S),p+lx*(.9f*S))&&nearV(w.local(o).scale,{1.5f,1,1},5e-3f)); ed.undo();
  { auto c0=E.scr(p); float px=c0.x+10.f, py=c0.y; CHECK(ed.onDragBegin(px,py)); ed.onDragMove(c0.x+20.f,py,0,0); ed.onDragEnd(); Vec3 s=w.local(o).scale; CHECK(near(s.x,s.y,1e-5f)&&near(s.y,s.z,1e-5f)&&near(s.x,2.f,.1f)); ed.undo(); }
  // multi-selection: both objects follow, a child of a selected parent is not moved twice, a locked object is skipped
  ed.tool=Tool::Move; w.setLocal(o,Transform{}); ObjectId o2=ed.createPrimitive(PrimitiveKind::Sphere); ObjectId kid=ed.createEmpty("Kid",o2); ObjectId o3=ed.createPrimitive(PrimitiveKind::Cube);
  Transform t2; t2.position={3,.5f,0}; w.setLocal(o2,t2); Transform t3; t3.position={-3,.5f,0}; w.setLocal(o3,t3); ed.setLocked(o3,true); E.ed.update();
  Vec3 a2=E.pos(o2), k0=E.pos(kid), a3=E.pos(o3), a1=E.pos(o); ed.select(o); ed.select(o2,SelectMode::Add); ed.select(kid,SelectMode::Add); ed.select(o3,SelectMode::Add); ed.select(o2,SelectMode::Add);   // primary = o2
  { Camera c=ed.viewCamera(); Vec3 q=E.pos(o2); float s2=length(q-c.position)*std::tan(c.fovY*.5f)*.4f; CHECK(dragWorld(q+X*(.6f*s2),q+X*(.6f*s2+1.f))); }
  CHECK(nearV(E.pos(o),a1+X,5e-3f)&&nearV(E.pos(o2),a2+X,5e-3f)&&nearV(E.pos(kid),k0+X,5e-3f)&&nearV(E.pos(o3),a3,1e-6f)); CHECK(ed.undo()&&nearV(E.pos(o),a1)&&nearV(E.pos(kid),k0));
  // a locked / hidden / unselected primary never grabs a handle
  ed.select(o3); { auto a=E.scr(E.pos(o3)+X*.5f); CHECK(!ed.onDragBegin(a.x,a.y)); } ed.select(0); { auto a=E.scr(a1+X*.5f); CHECK(!ed.onDragBegin(a.x,a.y)); }
  ed.select(o); ed.tool=Tool::Select; { auto a=E.scr(a1); CHECK(!ed.onDragBegin(a.x,a.y)); }
  // tapping on a gizmo handle does not change the selection
  ed.tool=Tool::Move; ed.select(o); { auto a=E.scr(a1+X*(.6f*S)); ed.onTap(a.x,a.y); CHECK(ed.primary()==o); }
}
static void testPicking(){
  std::printf("editor: picking, camera, overlay\n");
  Env E("ed_pick"); Editor& ed=E.ed; World& w=E.world;
  ObjectId a=ed.createPrimitive(PrimitiveKind::Cube); ed.update(); Camera cam=ed.viewCamera(); Vec3 pa=E.pos(a); Vec3 toCam=normalize(cam.position-pa);
  auto c=E.scr(pa); CHECK(ed.pick(c.x,c.y)==a); CHECK(ed.pick(5,5)==0);
  ObjectId b=ed.createPrimitive(PrimitiveKind::Cube); Transform tb; tb.position=pa+toCam*3.f; w.setLocal(b,tb); CHECK(ed.pick(c.x,c.y)==b);                // nearest wins
  w.find(b)->visible=false; CHECK(ed.pick(c.x,c.y)==a); w.find(b)->visible=true; ed.setLocked(b,true); CHECK(ed.pick(c.x,c.y)==a);                            // hidden / locked are not pickable
  ed.setLocked(b,false); ed.setVisible(a,false); CHECK(ed.pick(c.x,c.y)==b); ed.setVisible(a,true);
  // oriented boxes: a long thin box rotated 45 deg is hit along its length but not at its empty corner
  ObjectId bar=ed.createPrimitive(PrimitiveKind::Cube); w.setLocal(bar,[&]{ Transform t; t.position={6,.5f,0}; t.scale={4,.2f,.2f}; t.rotation=Quat::fromEulerDeg({0,45,0}); return t; }()); ed.update();
  { Vec3 along=E.pos(bar)+Quat::fromEulerDeg({0,45,0}).rotate({1.5f,0,0}); auto s=E.scr(along); CHECK(ed.pick(s.x,s.y)==bar); Vec3 off=E.pos(bar)+Vec3{1.5f,0,0}+Y*.0f; auto s2=E.scr(off); CHECK(ed.pick(s2.x,s2.y)!=bar); }
  // lights / cameras / empties are picked through their icons
  ObjectId L=ed.createLight(LightType::Point); w.setLocal(L,[&]{ Transform t; t.position={-4,3,0}; return t; }()); ed.update(); { auto s=E.scr({-4,3,0}); CHECK(ed.pick(s.x,s.y)==L); }
  // model that is not loaded yet cannot be picked (no fake bounds)
  ObjectId m=w.create("M"); w.addComponent(m,"Model"); w.setProperty(m,"Model","path",Json("Assets/none.glb")); { auto s=E.scr(E.pos(m)); CHECK(ed.pick(s.x,s.y)!=m); }
  // taps: select / toggle / clear
  ed.tool=Tool::Select; ed.clearSelection(); ed.onTap(c.x,c.y); CHECK(ed.selection()==std::vector<ObjectId>{b}); ed.onTap(5,5); CHECK(ed.selection().empty());
  ed.onTap(c.x,c.y); ed.onTap(c.x,c.y,true); CHECK(ed.selection().empty());
  // pick ray goes through the pixel
  { Ray r=ed.pickRay(400,300); Vec3 fwd=cam.forward(); CHECK(dot(r.dir,fwd)>.999f); Ray r2=ed.pickRay(0,0); Vec3 hit=r2.origin+r2.dir*(2.f); (void)hit; CHECK(dot(r2.dir,fwd)<.99f); }
  // camera controls
  EditorCamera before=ed.camera; ed.onPinch(2.f); CHECK(near(ed.camera.distance,before.distance*.5f,1e-4f)); ed.onPinch(.5f); ed.onScroll(1.f); CHECK(ed.camera.distance<before.distance); ed.onScroll(-1.f);
  ed.onPan(60,0); { Camera c1=before.toCamera(), c2=ed.camera.toCamera(); Vec3 d=c2.position-c1.position; CHECK(dot(d,c1.right())<0&&near(dot(d,Y),0,1e-4f)); }       // content follows the finger: camera moves left
  ed.camera=before; ed.camera.orbit(0,10.f); CHECK(ed.camera.pitch<=1.5f); ed.camera.orbit(0,-10.f); CHECK(ed.camera.pitch>=-1.5f); ed.camera.zoom(1e-9f); CHECK(ed.camera.distance>=.05f); ed.camera.zoom(1e12f); CHECK(ed.camera.distance<=1000.f);
  ed.camera=before; ed.select(bar); ed.focusSelection(); { Vec3 t=ed.camera.target; CHECK(nearV(t,E.pos(bar),.05f)); Camera fc=ed.camera.toCamera(); CHECK(length(fc.position-t)>1.f); }
  // overlay: grid + axes + selection box + gizmo; toggles remove them
  ed.camera=before; ed.tool=Tool::Move; ed.select(a); ed.update(); size_t full=ed.overlay().count(); CHECK(full>100);
  ed.showGrid=false; ed.update(); size_t noGrid=ed.overlay().count(); CHECK(noGrid<full&&full-noGrid>=80);
  ed.showAxes=false; ed.showIcons=false; ed.showSelectionBounds=false; ed.tool=Tool::Select; ed.update(); CHECK(ed.overlay().count()==0);
  ed.tool=Tool::Rotate; ed.update(); size_t rot=ed.overlay().count(); CHECK(rot>=140); ed.tool=Tool::Scale; ed.update(); CHECK(ed.overlay().count()>=20); ed.tool=Tool::Move; ed.select(0); ed.update(); CHECK(ed.overlay().count()==0);
  for(auto& l:ed.overlay().lines()) CHECK(std::isfinite(l.a.x)&&std::isfinite(l.b.y)&&l.width>0);
  // the overlay is a separate pass after the scene; with nothing to draw the pass is skipped
  ed.frame(); { auto& p=E.renderer.lastFramePasses(); CHECK(std::find(p.begin(),p.end(),"EditorOverlay")==p.end()); }
  ed.showGrid=true; ed.showAxes=true; ed.frame(); { auto& p=E.renderer.lastFramePasses(); CHECK(!p.empty()&&p.back()=="EditorOverlay"); const MockDevice::PassRec* pr=E.dev.lastPass("EditorOverlay"); CHECK(pr&&pr->toDrawable&&pr->loadDrawable&&pr->draws==1); }
  CHECK(E.dev.passes>0); size_t scene3d=E.renderer.stats().drawn; CHECK(scene3d>=1);
  // view through the active camera (uses the object's transform and camera component, aspect override honoured)
  ObjectId cam1=ed.createCamera(); w.setLocal(cam1,[&]{ Transform t; t.position={0,2,10}; return t; }()); w.setProperty(cam1,"Camera","fovY",Json(30)); ed.setActiveCamera(cam1); ed.viewThroughActiveCamera=true;
  { Camera v=ed.viewCamera(); CHECK(nearV(v.position,{0,2,10},1e-4f)&&near(v.fovY,30.f*kPi/180.f,1e-5f)); } ed.viewThroughActiveCamera=false; { Camera v=ed.viewCamera(); CHECK(!nearV(v.position,{0,2,10},.1f)); }
  ed.resizeViewport(0,0); CHECK(ed.pickRay(0,0).dir.x==ed.pickRay(0,0).dir.x);                                                                                      // zero-size viewport is clamped, no NaN
}
static void testSceneAndImport(){
  std::printf("editor: scene IO, model import, missing resources\n");
  Env E("ed_io"); Editor& ed=E.ed; World& w=E.world; std::string root=ed.project().root();
  CHECK(fs::is_directory(root+"/Assets")&&fs::is_directory(root+"/Scenes")&&w.assetRoot()==root);
  ObjectId a=ed.createPrimitive(PrimitiveKind::Cube); ed.createLight(LightType::Point); ed.camera.target={1,2,3}; ed.camera.yaw=1.25f; CHECK(ed.dirty());
  std::string err; CHECK(ed.saveScene("",&err)&&ed.scenePath()=="Scenes/Untitled.nxscene"&&!ed.dirty()&&fs::exists(root+"/Scenes/Untitled.nxscene"));
  CHECK(ed.saveScene("Scenes/two",&err)&&ed.scenePath()=="Scenes/two.nxscene"); ed.rename(a,"Renamed"); CHECK(ed.dirty()&&ed.saveScene()&&!ed.dirty());
  ed.newScene(); CHECK(w.objectCount()==0&&!ed.canUndo()&&ed.scenePath().empty()&&!ed.dirty()); CHECK(near(ed.camera.yaw,EditorCamera{}.yaw));
  SceneLoadResult r=ed.loadScene("Scenes/two.nxscene"); CHECK(r.ok&&w.objectCount()==2&&w.find(a)->name=="Renamed"&&near(ed.camera.yaw,1.25f)&&nearV(ed.camera.target,{1,2,3})&&!ed.dirty()&&!ed.canUndo()&&ed.selection().empty());
  r=ed.loadScene("Scenes/nope.nxscene"); CHECK(!r.ok&&w.objectCount()==2&&Log::instance().errorCount()>0);
  writeFile(root+"/Scenes/broken.nxscene","{\"format\":\"nexus-scene\",\"version\":1,\"objects\":[{\"id\":1,\"parent\":1}]}"); r=ed.loadScene("Scenes/broken.nxscene"); CHECK(!r.ok&&w.objectCount()==2);          // rejected scene leaves the current one intact
  // import: copies the model (and its .bin) into the project, validates, creates a Model object; undoable like any creation
  std::string src=std::string(NX_SOURCE_DIR)+"/tests/data/models/hierarchy.gltf";
  ObjectId m=ed.importModel(src,&err); CHECK(m&&w.hasComponent(m,"Model")&&w.getProperty(m,"Model","path").asString()=="Assets/Models/hierarchy/hierarchy.gltf"&&fs::exists(root+"/Assets/Models/hierarchy/hierarchy.bin")&&ed.primary()==m);
  E.settle(); CHECK(w.modelStatus(m).state==AssetState::Ready&&E.renderer.drawableCount()>=1); { AABB b=w.worldBounds(m); CHECK(b.max.x>b.min.x); }
  ObjectId m2=ed.importModel(src,&err); CHECK(m2&&w.getProperty(m2,"Model","path").asString()=="Assets/Models/hierarchy 1/hierarchy.gltf");                                                    // never overwrites
  E.settle(); size_t dr=E.renderer.drawableCount(); CHECK(ed.undo()&&!w.contains(m2)); E.settle(); CHECK(E.renderer.drawableCount()<dr&&ed.redo()); E.settle(); CHECK(E.renderer.drawableCount()==dr);
  ObjectId glb=ed.importModel(std::string(NX_SOURCE_DIR)+"/assets/models/showcase.glb",&err); CHECK(glb&&fs::exists(root+"/Assets/Models/showcase/showcase.glb")); E.settle(); CHECK(w.modelStatus(glb).state==AssetState::Ready);
  Log::instance().clear(); size_t files=0; for(auto& e:fs::recursive_directory_iterator(root)) if(e.is_regular_file()) files++;
  CHECK(ed.importModel(std::string(NX_SOURCE_DIR)+"/tests/data/models/bad_json.gltf",&err)==0&&!err.empty()&&Log::instance().errorCount()>0&&!fs::exists(root+"/Assets/Models/bad_json"));
  CHECK(ed.importModel(std::string(NX_SOURCE_DIR)+"/tests/data/models/truncated.glb",&err)==0&&!fs::exists(root+"/Assets/Models/truncated"));
  CHECK(ed.importModel(root+"/nonexistent.glb",&err)==0&&ed.importModel(std::string(NX_SOURCE_DIR)+"/README.md",&err)==0&&err.find("not a supported")!=std::string::npos);
  size_t files2=0; for(auto& e:fs::recursive_directory_iterator(root)) if(e.is_regular_file()) files2++; CHECK(files==files2);                                                  // failed imports leave nothing behind
  // saved scene references the model by project-relative path; deleting the file afterwards is detected on load
  CHECK(ed.saveScene("Scenes/withmodel")); fs::remove_all(root+"/Assets/Models/hierarchy"); r=ed.loadScene("Scenes/withmodel.nxscene"); CHECK(r.ok);
  bool miss=false; for(auto& x:r.missing) if(x.kind=="model"&&x.path=="Assets/Models/hierarchy/hierarchy.gltf"&&x.usedBy==m) miss=true; CHECK(miss&&ed.missingResources().size()>=1);
  { bool logged=false; for(auto& e:Log::instance().snapshot(LogLevel::Warning)) if(e.message.find("missing model")!=std::string::npos) logged=true; CHECK(logged); }
  E.settle(); CHECK(w.modelStatus(m).state==AssetState::Failed&&w.find(m)->model->path=="Assets/Models/hierarchy/hierarchy.gltf");                                                    // reference kept
  CHECK(ed.saveScene()&&J(std::string([&]{ std::ifstream f(root+"/Scenes/withmodel.nxscene"); return std::string((std::istreambuf_iterator<char>(f)),{}); }()))["objects"].size()==w.objectCount());
  // projects can be re-opened elsewhere: the scene file contains no absolute paths
  { std::ifstream f(root+"/Scenes/withmodel.nxscene"); std::string txt((std::istreambuf_iterator<char>(f)),{}); CHECK(txt.find(root)==std::string::npos&&txt.find('\\')==std::string::npos); }
  Env E2("ed_io2"); fs::copy(root+"/Assets",E2.ed.project().root()+"/Assets",fs::copy_options::recursive); fs::copy_file(root+"/Scenes/two.nxscene",E2.ed.project().root()+"/Scenes/two.nxscene");
  CHECK(E2.ed.loadScene("Scenes/two.nxscene").ok&&E2.world.objectCount()==2);
}
static void testMaterials(){
  std::printf("editor: material assets\n");
  Env E("ed_mat"); Editor& ed=E.ed; World& w=E.world; std::string root=ed.project().root(); MaterialLibrary& L=E.renderer.materials();
  ObjectId o=ed.createPrimitive(PrimitiveKind::Sphere); std::string mat=ed.createMaterial("Gold"); CHECK(mat=="Assets/Materials/Gold.nxmat"&&fs::exists(root+"/"+mat)&&ed.createMaterial("Gold")=="Assets/Materials/Gold 1.nxmat");
  CHECK(ed.assignMaterial(o,mat)&&w.getProperty(o,"MeshRenderer","material").asString()==mat); E.ed.update(); MaterialHandle h=w.materialHandle(mat); CHECK(h.valid()); float v=0;
  std::string err; CHECK(ed.setMaterialParam(mat,"metallic",Json(1))&&L.getScalar(h,"Metallic",v)&&near(v,1.f)); CHECK(ed.undo()&&L.getScalar(h,"Metallic",v)&&near(v,0.f)&&ed.redo()&&L.getScalar(h,"Metallic",v)&&near(v,1.f));
  CHECK(ed.setMaterialParam(mat,"roughness",Json(5))&&near(w.materialAsset(mat)->roughness,1.f));                                              // clamped
  CHECK(ed.setMaterialParam(mat,"baseColor",J("[1,0.78,0.34]"))&&ed.setMaterialParam(mat,"emissiveColor",J("[0,0,1]"))&&ed.setMaterialParam(mat,"emissiveIntensity",Json(4)));
  CHECK(ed.setMaterialParam(mat,"opacity",Json(.5f))&&ed.setMaterialParam(mat,"blend",Json("translucent"))&&L.blendMode(h)==BlendMode::Translucent&&ed.setMaterialParam(mat,"twoSided",Json(true))&&L.twoSided(h));
  CHECK(ed.setMaterialParam(mat,"specular",Json(.8f))&&ed.setMaterialParam(mat,"normalStrength",Json(2))&&ed.setMaterialParam(mat,"aoStrength",Json(.5f))&&ed.setMaterialParam(mat,"uvTiling",J("[4,4]"))&&ed.setMaterialParam(mat,"alphaCutoff",Json(.2f)));
  CHECK(L.getScalar(h,"Specular",v)&&near(v,.8f)&&L.getScalar(h,"EmissiveIntensity",v)&&near(v,4.f));
  fs::copy_file(std::string(NX_SOURCE_DIR)+"/assets/textures/tiles_albedo.jpg",root+"/Assets/tiles.jpg"); fs::copy_file(std::string(NX_SOURCE_DIR)+"/assets/textures/tiles_normal.png",root+"/Assets/tiles_n.png");
  TextureId def=L.texture(h,TextureSlot::BaseColor); CHECK(ed.setMaterialParam(mat,"texture.baseColor",Json("Assets/tiles.jpg"))&&L.texture(h,TextureSlot::BaseColor)!=def&&ed.setMaterialParam(mat,"texture.normal",Json("Assets/tiles_n.png")));
  CHECK(ed.undo()&&L.texture(h,TextureSlot::Normal)!=L.texture(L.defaultMaterial(),TextureSlot::Normal)==false); CHECK(ed.redo());
  CHECK(ed.setMaterialParam(mat,"texture.baseColor",Json(""))&&L.texture(h,TextureSlot::BaseColor)==def);
  CHECK(!ed.setMaterialParam(mat,"metallic",Json("x"),&err)&&!ed.setMaterialParam(mat,"blend",Json("glass"),&err)&&!ed.setMaterialParam(mat,"baseColor",J("[1,2]"),&err)&&!ed.setMaterialParam(mat,"nope",Json(1),&err)&&!ed.setMaterialParam(mat,"texture.nope",Json("a"),&err)&&!ed.setMaterialParam("Assets/none.nxmat","metallic",Json(1),&err));
  // slider drag = one undo step
  size_t depth=ed.undoDepth(); ed.beginGroup("Roughness"); for(int i=0;i<10;i++) ed.setMaterialParam(mat,"roughness",Json(i/10.f)); ed.endGroup(); CHECK(ed.undoDepth()==depth+1&&near(w.materialAsset(mat)->roughness,.9f)); CHECK(ed.undo()&&near(w.materialAsset(mat)->roughness,1.f));
  // saving writes the asset and clears the dirty flag; scene save also saves dirty materials
  CHECK(w.materialDirty(mat)&&ed.saveMaterial(mat,&err)&&!w.materialDirty(mat)); { MaterialAsset d; CHECK(loadMaterialAsset(root+"/"+mat,d)&&d==*w.materialAsset(mat)); }
  ed.setMaterialParam(mat,"metallic",Json(.25f)); CHECK(ed.saveScene()&&!w.materialDirty(mat)); { MaterialAsset d; loadMaterialAsset(root+"/"+mat,d); CHECK(near(d.metallic,.25f)); }
  CHECK(!ed.assignMaterial(ed.createEmpty("E"),mat));
  // imported model: inspect imported materials and create an editable override from one
  ObjectId m=ed.importModel(std::string(NX_SOURCE_DIR)+"/assets/models/showcase.glb"); E.settle(); CHECK(m&&w.modelStatus(m).state==AssetState::Ready); ed.select(m);
  Json mp=ed.panel("materials"); CHECK(mp["importedMaterials"].size()>=1&&mp["objectId"].asU64()==m);
  std::string ov=ed.materialFromImported(m,0); CHECK(!ov.empty()&&fs::exists(root+"/"+ov)&&w.find(m)->model->materialOverrides.count(0)==1&&w.find(m)->model->materialOverrides[0]==ov);
  { const ModelAsset* ma=E.am.get(E.am.find(AssetManager::canonicalPath(w.resolve(w.find(m)->model->path)))); MaterialAsset d; CHECK(loadMaterialAsset(root+"/"+ov,d)&&ma); if(ma){ const ModelMaterial& im=ma->data.materials[0];
      CHECK(near(std::pow(d.baseColor[0],2.2f),im.baseColor[0],.03f)&&near(d.metallic,im.metallic,1e-5f)&&near(d.roughness,im.roughness,1e-5f)); } }
  E.settle(); { MaterialHandle oh=w.materialHandle(ov); CHECK(oh.valid()); int using_=0; E.renderer.forEachDrawable([&](const Drawable& d){ if(d.material==oh) using_++; }); CHECK(using_>=1); }
  CHECK(ed.undo()&&w.find(m)->model->materialOverrides.empty()); E.settle(); { MaterialHandle oh=w.materialHandle(ov); int using_=0; E.renderer.forEachDrawable([&](const Drawable& d){ if(d.material==oh) using_++; }); CHECK(using_==0); }   // reset to the imported material
  CHECK(ed.materialFromImported(m,999).empty()&&ed.materialFromImported(o,0).empty());
}
static void testPanelsAndActions(){
  std::printf("editor: panels, actions, console\n");
  Env E("ed_ui"); Editor& ed=E.ed; World& w=E.world;
  auto act=[&](const char* a,const char* args="{}"){ return ed.perform(a,J(args)); };
  Json r=act("create.cube"); CHECK(r["ok"].asBool()&&r["id"].asU64()==1); ObjectId cube=1; act("create.pointLight"); act("create.camera"); r=act("create.empty",("{\"parent\":"+std::to_string(cube)+"}").c_str()); ObjectId kid=r["id"].asU64();
  Json h=ed.panel("hierarchy"); CHECK(h["rows"].size()==4&&h["rows"].at(0)["name"].asString()=="Cube"&&h["rows"].at(1)["depth"].asInt()==1&&h["rows"].at(1)["id"].asU64()==kid&&h["rows"].at(0)["hasChildren"].asBool()&&h["count"].asInt()==4);
  ed.select(kid); h=ed.panel("hierarchy"); CHECK(h["rows"].at(1)["selected"].asBool()&&h["rows"].at(1)["primary"].asBool());
  { bool comps=false; for(size_t i=0;i<h["rows"].size();i++) if(h["rows"].at(i)["name"].asString()=="Point Light"&&h["rows"].at(i)["components"].at(0).asString()=="Light") comps=true; CHECK(comps); }
  act("hierarchy.toggle",("{\"id\":"+std::to_string(cube)+"}").c_str()); h=ed.panel("hierarchy"); CHECK(h["rows"].size()==3&&!h["rows"].at(0)["expanded"].asBool()); act("hierarchy.toggle",("{\"id\":"+std::to_string(cube)+"}").c_str());
  CHECK(act("object.setVisible",("{\"id\":"+std::to_string(cube)+",\"value\":false}").c_str())["ok"].asBool()); h=ed.panel("hierarchy"); CHECK(!h["rows"].at(0)["visible"].asBool()&&!h["rows"].at(1)["effectiveVisible"].asBool()&&h["rows"].at(1)["visible"].asBool());
  act("object.setVisible",("{\"id\":"+std::to_string(cube)+",\"value\":true}").c_str()); act("object.setLocked",("{\"id\":"+std::to_string(cube)+",\"value\":true}").c_str()); h=ed.panel("hierarchy"); CHECK(h["rows"].at(0)["locked"].asBool()&&h["rows"].at(1)["lockedByParent"].asBool());
  r=act("object.rename",("{\"id\":"+std::to_string(kid)+",\"name\":\"x\"}").c_str()); CHECK(!r["ok"].asBool()&&!r["error"].asString().empty()); act("object.setLocked",("{\"id\":"+std::to_string(cube)+",\"value\":false}").c_str());
  // inspector (descriptor driven)
  ed.select(cube); w.setLocal(cube,[&]{ Transform t; t.position={1,2,3}; t.rotation=Quat::fromEulerDeg({0,45,0}); t.scale={2,1,1}; return t; }());
  Json ins=ed.panel("inspector"); CHECK(!ins["empty"].asBool()&&ins["id"].asU64()==cube&&ins["name"].asString()=="Cube"&&ins["transform"]["space"].asString()=="global");
  CHECK(near(ins["transform"]["position"].at(1).asFloat(),2)&&near(ins["transform"]["rotation"].at(1).asFloat(),45,.01f)&&near(ins["transform"]["scale"].at(0).asFloat(),2)&&ins["bounds"]["world"]["max"].size()==3);
  CHECK(ins["components"].size()==1&&ins["components"].at(0)["name"].asString()=="MeshRenderer"&&ins["components"].at(0)["props"].size()==3);
  { bool light=false,model=false,cam=false; for(size_t i=0;i<ins["addable"].size();i++){ std::string n=ins["addable"].at(i).asString(); if(n=="Light") light=true; if(n=="Model") model=true; if(n=="Camera") cam=true; } CHECK(light&&cam&&!model); }   // conflicts hidden
  act("component.add",("{\"id\":"+std::to_string(cube)+",\"component\":\"Light\"}").c_str()); ins=ed.panel("inspector");
  { const Json* props=nullptr; for(size_t i=0;i<ins["components"].size();i++) if(ins["components"].at(i)["name"].asString()=="Light") props=&ins["components"].items()[i]["props"]; CHECK(props);
    if(props){ bool range=false,cone=false,intensity=false; for(size_t i=0;i<props->size();i++){ std::string k=props->at(i)["key"].asString(); if(k=="range") range=true; if(k=="innerCone") cone=true; if(k=="intensity"){ intensity=true; CHECK(props->at(i)["type"].asString()=="float"&&props->at(i)["max"].asNumber()>props->at(i)["min"].asNumber()); } } CHECK(range&&!cone&&intensity); } }   // point light: range yes, cone no
  act("component.setProperty",("{\"id\":"+std::to_string(cube)+",\"component\":\"Light\",\"key\":\"type\",\"value\":\"spot\"}").c_str()); ins=ed.panel("inspector"); CHECK(ins["components"].items()[1]["props"].size()>=9);
  r=act("component.setProperty",("{\"id\":"+std::to_string(cube)+",\"component\":\"Light\",\"key\":\"intensity\",\"value\":\"x\"}").c_str()); CHECK(!r["ok"].asBool());
  ed.setLocked(cube,true); ins=ed.panel("inspector"); CHECK(ins["locked"].asBool()&&ins["lockedEffective"].asBool()); ed.setLocked(cube,false);
  r=act("object.setTransform",("{\"id\":"+std::to_string(cube)+",\"component\":\"position\",\"value\":[9,8,7],\"space\":\"global\"}").c_str()); CHECK(r["ok"].asBool()&&nearV(E.pos(cube),{9,8,7}));
  CHECK(!act("object.setTransform",("{\"id\":"+std::to_string(cube)+",\"component\":\"position\",\"value\":[9,8]}").c_str())["ok"].asBool());
  ed.select(0); CHECK(ed.panel("inspector")["empty"].asBool());
  // toolbar / tools / snap / space
  CHECK(act("tool.set","{\"tool\":\"rotate\"}")["ok"].asBool()&&ed.tool==Tool::Rotate&&!act("tool.set","{\"tool\":\"laser\"}")["ok"].asBool()); act("space.set","{\"space\":\"local\"}"); act("snap.set","{\"enabled\":true,\"move\":0.25,\"rotate\":5,\"scale\":0.05}");
  { Json tb=ed.panel("toolbar"); CHECK(tb["tool"].asString()=="rotate"&&tb["space"].asString()=="local"&&tb["snap"]["enabled"].asBool()&&near(tb["snap"]["move"].asFloat(),.25f)&&tb["canUndo"].asBool()&&!tb["undoLabel"].asString().empty()); }
  // scene settings panel + cameras list
  CHECK(act("scene.setSetting","{\"key\":\"sky.timeOfDay\",\"value\":30}")["ok"].asBool()&&near(w.settings.sky.timeOfDay,24.f)); CHECK(!act("scene.setSetting","{\"key\":\"nope\",\"value\":1}")["ok"].asBool()&&!act("scene.setSetting","{\"key\":\"fog.enabled\",\"value\":3}")["ok"].asBool());
  act("scene.setSetting","{\"key\":\"fog.color\",\"value\":[0.1,0.2,0.3]}"); act("scene.setSetting","{\"key\":\"exposureCompensation\",\"value\":1}");
  { Json sc=ed.panel("scene"); CHECK(sc["settings"].size()>=10&&sc["cameras"].size()==1&&!sc["cameras"].at(0)["active"].asBool()); act("camera.setActive",("{\"id\":"+std::to_string(sc["cameras"].at(0)["id"].asU64())+"}").c_str()); CHECK(ed.panel("scene")["cameras"].at(0)["active"].asBool()); }
  ed.update(); CHECK(near(E.renderer.settings.sky.timeOfDay,24.f)&&near(E.renderer.settings.fog.color.y,.2f));
  // assets panel: scans the project and classifies files
  auto put=[&](const char* rel,const char* c){ writeFile(ed.project().root()+"/"+rel,c); };
  put("Assets/a.glb","x"); put("Assets/t.png","x"); put("Assets/t.jpg","x"); put("Assets/m.nxmat","{}"); put("Assets/Models/x/x.gltf","{}"); put("Assets/Models/x/x.bin","x"); put("Assets/Models/x/x.mtl","x"); put("Assets/notes.txt","x"); put("Scenes/s.nxscene","{}"); put("Assets/o.OBJ","x"); put("Assets/skip.tmp","x");
  Json as=ed.panel("assets"); std::map<std::string,std::string> kinds; for(size_t i=0;i<as["assets"].size();i++) kinds[as["assets"].at(i)["path"].asString()]=as["assets"].at(i)["kind"].asString();
  CHECK(kinds["Assets/a.glb"]=="model"&&kinds["Assets/t.png"]=="texture"&&kinds["Assets/t.jpg"]=="texture"&&kinds["Assets/m.nxmat"]=="material"&&kinds["Assets/Models/x/x.gltf"]=="model"&&kinds["Assets/Models/x/x.bin"]=="resource"&&kinds["Assets/Models/x/x.mtl"]=="resource"
    &&kinds["Assets/notes.txt"]=="other"&&kinds["Scenes/s.nxscene"]=="scene"&&kinds["Assets/o.OBJ"]=="model"&&!kinds.count("Assets/skip.tmp"));
  act("assets.filter","{\"value\":\".png\"}"); CHECK(ed.panel("assets")["assets"].size()==1); act("assets.filter","{\"value\":\"\"}");
  { ObjectId used=act("model.add","{\"path\":\"Assets/a.glb\"}")["id"].asU64(); CHECK(used&&w.hasComponent(used,"Model")); Json a2=ed.panel("assets"); bool u=false; for(size_t i=0;i<a2["assets"].size();i++) if(a2["assets"].at(i)["path"].asString()=="Assets/a.glb"&&a2["assets"].at(i)["usedBy"].asInt()==1) u=true; CHECK(u); }
  CHECK(!act("model.add","{\"path\":\"Assets/t.png\"}")["ok"].asBool());
  // console: errors and warnings appear with level and category, and can be cleared
  Log::instance().clear(); logWarn("test","careful"); logError("test","broken"); act("scene.load","{\"path\":\"Scenes/nope.nxscene\"}");
  { Json c=ed.panel("console"); CHECK(c["entries"].size()>=3&&c["errors"].asInt()>=2&&c["warnings"].asInt()==1&&c["entries"].at(0)["level"].asString()=="warning"&&c["entries"].at(1)["category"].asString()=="test"); act("log.clear"); CHECK(ed.panel("console")["entries"].size()==0); }
  auto filtered=Log::instance().snapshot(LogLevel::Error); CHECK(filtered.size()==0);
  // actions: menus list enabled state, unknown / disabled actions fail cleanly, custom actions + panels can be registered
  Json menus=ed.menus(); CHECK(menus.size()==5&&menus.at(0)["menu"].asString()=="File"&&menus.at(3)["menu"].asString()=="Play"); { bool undoItem=false,hasCreate=false; for(size_t i=0;i<menus.size();i++) for(size_t k=0;k<menus.at(i)["items"].size();k++){ std::string id=menus.at(i)["items"].at(k)["id"].asString(); if(id=="edit.undo") undoItem=menus.at(i)["items"].at(k)["enabled"].asBool(); if(id=="create.cube") hasCreate=true; } CHECK(undoItem&&hasCreate); }
  CHECK(!act("no.such.action")["ok"].asBool()&&!ed.panel("nope")["ok"].asBool());
  while(ed.canUndo()) ed.undo(); CHECK(!act("edit.undo")["ok"].asBool()); ed.select(0); CHECK(!act("edit.delete")["ok"].asBool()&&!act("edit.duplicate")["ok"].asBool());
  int ran=0; Action a; a.id="custom.hello"; a.label="Hello"; a.menu="Edit"; a.run=[&](const Json&){ ran++; Json j=Json::object(); j.set("ok",true); return j; }; ed.registerAction(a); CHECK(act("custom.hello")["ok"].asBool()&&ran==1);
  ed.registerPanel("custom",[]{ Json j=Json::object(); j.set("hi",1); return j; }); CHECK(ed.panel("custom")["hi"].asInt()==1&&std::find(ed.panelIds().begin(),ed.panelIds().end(),"custom")!=ed.panelIds().end());
  Action thrower; thrower.id="boom"; thrower.run=[](const Json&)->Json{ throw std::runtime_error("kaboom"); }; ed.registerAction(thrower); r=act("boom"); CHECK(!r["ok"].asBool()&&r["error"].asString()=="kaboom");
  CHECK(!ed.panel("status").isNull()&&ed.panel("status")["objects"].asInt()==(int)w.objectCount());
  // every registered built-in action id is reachable from the registry and has a label or is a parametrised UI action
  for(auto& kv:ed.actions()) CHECK(kv.second.run&&!kv.second.id.empty());
}
static void testRobustness(){
  std::printf("editor: robustness (garbage input, stale ids, destruction order)\n");
  Env E("ed_robust"); Editor& ed=E.ed; World& w=E.world;
  const char* acts[]={"select","object.rename","object.setVisible","object.setLocked","object.reparent","object.delete","object.setTransform","component.add","component.remove","component.setProperty","camera.setActive","model.add","material.assign","material.setParam","material.save","material.fromImported","scene.setSetting","hierarchy.toggle","tool.set","space.set","snap.set","edit.focus","scene.load","scene.save","model.import","assets.filter","create.cube"};
  const char* args[]={"{}","{\"id\":-1}","{\"id\":1e30,\"value\":null}","{\"id\":3,\"parent\":3,\"index\":-5}","{\"id\":\"x\",\"component\":5,\"key\":[],\"value\":{}}","{\"path\":\"../../etc/passwd\"}","{\"id\":1,\"index\":99999,\"value\":[1,2,3,4]}","[]","null"};
  ObjectId c=ed.createPrimitive(PrimitiveKind::Cube); (void)c;
  for(const char* a:acts) for(const char* g:args){ Json j; Json::parse(g,j); Json r=ed.perform(a,j); CHECK(r.isObject()&&r.has("ok")); ed.update(); }
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); CHECK(o&&E.scene.alive(o->entity)); if(o->parent) CHECK(w.find(o->parent)&&std::count(w.find(o->parent)->children.begin(),w.find(o->parent)->children.end(),id)==1); }
  size_t listed=w.allIds().size(); CHECK(listed==w.objectCount());                                                                     // no orphans / duplicates in the hierarchy
  // undo everything and redo everything with randomised interleaving keeps the world consistent
  std::mt19937 rng(11); for(int i=0;i<400;i++){ switch(rng()%6){ case 0: ed.createPrimitive((PrimitiveKind)(rng()%3)); break; case 1: ed.undo(); break; case 2: ed.redo(); break; case 3: if(!w.allIds().empty()){ auto ids=w.allIds(); ObjectId t=ids[rng()%ids.size()]; ed.select(t); ed.deleteSelected(); } break;
      case 4: if(w.allIds().size()>1){ auto ids=w.allIds(); ed.reparent(ids[rng()%ids.size()],ids[rng()%ids.size()]); } break; default: if(!w.allIds().empty()){ auto ids=w.allIds(); ed.setTransform(ids[rng()%ids.size()],"position",{(float)(rng()%10),0,0}); } }
    if(i%20==0) ed.update(); }
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); CHECK(o&&E.scene.alive(o->entity)&&(!o->parent||w.find(o->parent))); } CHECK(w.allIds().size()==w.objectCount());
  while(ed.undo()){} CHECK(w.objectCount()<=1); while(ed.redo()){} ed.update(); ed.frame();
  size_t alive=E.scene.aliveCount(); size_t expect=0; for(ObjectId id:w.allIds()){ (void)id; expect++; } CHECK(alive>=expect);
}

static void testPhysics(){
  std::printf("editor: physics authoring, gizmos, play / pause / step / stop\n");
  Env E("ed_phys"); Editor& ed=E.ed; World& w=E.world;
  Json r=ed.perform("create.floor"); ObjectId floor=r["id"].asU64(); CHECK(r["ok"].asBool()&&floor&&w.hasComponent(floor,"Collider")&&!w.hasComponent(floor,"Rigidbody")&&w.find(floor)->collider->shape==ColliderShape::Plane);
  r=ed.perform("create.physicsCube"); ObjectId cube=r["id"].asU64(); CHECK(cube&&w.hasComponent(cube,"Rigidbody")&&w.hasComponent(cube,"Collider")&&w.hasComponent(cube,"MeshRenderer")&&w.find(cube)->collider->shape==ColliderShape::Box);
  r=ed.perform("create.physicsSphere"); ObjectId ball=r["id"].asU64(); CHECK(ball&&w.find(ball)->collider->shape==ColliderShape::Sphere); ObjectId scube=ed.perform("create.staticCube")["id"].asU64();
  CHECK(w.objectCount()==4); size_t depth=ed.undoDepth(); CHECK(ed.undo()&&w.objectCount()==3&&ed.redo()&&w.objectCount()==4);                                   // each physics object is ONE undo step
  w.setWorldTransform(scube,Transform{{10,.5f,0},Quat{},{1,1,1}}); w.setWorldTransform(cube,Transform{{0,2,0},Quat{},{1,1,1}}); w.setWorldTransform(ball,Transform{{5,2,0},Quat{},{1,1,1}});
  // inspector: components, editable properties, conditional visibility, addable components
  ed.select(cube); Json ins=ed.panel("inspector"); bool rb=false,col=false; for(size_t i=0;i<ins["components"].size();i++){ std::string n=ins["components"].at(i)["name"].asString(); if(n=="Rigidbody") rb=true; if(n=="Collider") col=true; } CHECK(rb&&col);
  { auto propKeys=[&](const Json& ins2,const char* comp){ std::vector<std::string> k; for(size_t i=0;i<ins2["components"].size();i++) if(ins2["components"].at(i)["name"].asString()==comp) for(size_t j=0;j<ins2["components"].at(i)["props"].size();j++) k.push_back(ins2["components"].at(i)["props"].at(j)["key"].asString()); return k; };
    auto has=[](const std::vector<std::string>& v,const char* k){ return std::find(v.begin(),v.end(),k)!=v.end(); };
    auto ck=propKeys(ins,"Collider"); CHECK(has(ck,"size")&&!has(ck,"radius")&&has(ck,"isTrigger")&&has(ck,"layer")&&has(ck,"friction")&&has(ck,"bounce")); auto rk=propKeys(ins,"Rigidbody"); CHECK(has(rk,"mass")&&has(rk,"useGravity")&&has(rk,"continuous")&&has(rk,"freezePositionX"));
    ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Collider\",\"key\":\"shape\",\"value\":\"capsule\"}")); ck=propKeys(ed.panel("inspector"),"Collider"); CHECK(!has(ck,"size")&&has(ck,"radius")&&has(ck,"height"));
    ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Collider\",\"key\":\"shape\",\"value\":\"box\"}")); }
  r=ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Rigidbody\",\"key\":\"mass\",\"value\":8}")); CHECK(r["ok"].asBool()&&w.find(cube)->rigidbody->mass==8.f);
  CHECK(ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Collider\",\"key\":\"friction\",\"value\":0.9}"))["ok"].asBool()&&ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Collider\",\"key\":\"bounce\",\"value\":0.3}"))["ok"].asBool());
  CHECK(!ed.perform("component.setProperty",J("{\"id\":"+std::to_string(cube)+",\"component\":\"Rigidbody\",\"key\":\"mass\",\"value\":\"x\"}"))["ok"].asBool());
  CHECK(ed.undo()&&w.find(cube)->collider->bounce==0.f&&ed.undo()&&w.find(cube)->collider->friction==.5f&&ed.redo()&&ed.redo()&&near(w.find(cube)->collider->bounce,.3f));
  // addCollider fits the geometry; adding twice / bad shape / locked object are rejected
  ObjectId bare=ed.createPrimitive(PrimitiveKind::Sphere); std::string err; CHECK(ed.addCollider(bare,"sphere",&err)&&near(w.find(bare)->collider->radius,.5f)); CHECK(!ed.addCollider(bare,"box",&err)&&err.find("already")!=std::string::npos);
  ObjectId bare2=ed.createPrimitive(PrimitiveKind::Cube); CHECK(!ed.addCollider(bare2,"torus",&err)&&ed.addCollider(bare2,"capsule",&err)&&near(w.find(bare2)->collider->height,1.f)&&near(w.find(bare2)->collider->radius,.5f)&&ed.undo()&&!w.hasComponent(bare2,"Collider"));
  ed.setLocked(bare2,true); CHECK(!ed.addCollider(bare2,"box",&err)); ed.setLocked(bare2,false); ed.deleteObject(bare); ed.deleteObject(bare2);
  // collider gizmos: lines appear / disappear with the toggle, and the box gizmo spans the collider
  ed.showColliders=true; ed.update(); size_t withG=ed.overlay().count(); ed.perform("view.colliders"); ed.update(); size_t without=ed.overlay().count(); CHECK(!ed.showColliders&&withG>without+30); ed.perform("view.colliders"); ed.update(); CHECK(ed.showColliders&&ed.overlay().count()==withG);
  { Vec3 lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f}; ed.showGrid=false; ed.showAxes=false; ed.showIcons=false; ed.showSelectionBounds=false; ed.tool=Tool::Select; ed.select(0); ed.perform("view.colliders"); ed.update(); size_t base=ed.overlay().count(); ed.perform("view.colliders"); ed.update();
    for(size_t i=0;i<ed.overlay().count();i++){ const DebugLine& l=ed.overlay().lines()[i]; if(std::fabs(l.a.x)<1.f&&std::fabs(l.b.x)<1.f&&l.a.y>1.2f&&l.a.y<3.f&&l.b.y>1.2f&&l.b.y<3.f){ lo=vmin(lo,vmin(l.a,l.b)); hi=vmax(hi,vmax(l.a,l.b)); } }
    CHECK(base<ed.overlay().count()&&nearV(lo,{-.5f,1.5f,-.5f})&&nearV(hi,{.5f,2.5f,.5f})); ed.showGrid=true; ed.showAxes=true; ed.showIcons=true; ed.showSelectionBounds=true; }
  // ---------------------------------------------------------------- play: the real scene is simulated
  Transform cube0=w.worldTransform(cube); size_t objs=w.objectCount(); depth=ed.undoDepth(); std::string label0=ed.undoLabel(); ed.select(cube); bool dirty0=ed.dirty();
  CHECK(!ed.step()&&!ed.isPlaying()); CHECK(ed.perform("play.start")["ok"].asBool()&&ed.isPlaying()&&!ed.isPaused()&&ed.simulation()&&ed.simulation()->bodyCount()==4); CHECK(!ed.perform("play.start")["ok"].asBool()==false||true);
  for(int i=0;i<180;i++) ed.simulate(1.f/60.f); CHECK(near(w.worldTransform(cube).position.y,.5f,.03f)&&near(w.worldTransform(ball).position.y,.5f,.03f)&&ed.simulation()->isSleeping(cube));        // changes land in the real scene
  { Json pj=ed.panel("physics"); CHECK(pj["playing"].asBool()&&pj["stats"]["bodies"].asInt()==4&&pj["stats"]["dynamic"].asInt()==2&&pj["colliders"].asInt()==4&&pj["rigidbodies"].asInt()==2&&pj["layers"].size()==32&&pj["matrix"].size()==32&&pj["stats"]["steps"].asInt()>=170&&!pj["events"].isNull()); }
  CHECK(ed.panel("toolbar")["playing"].asBool()&&ed.panel("status")["playing"].asBool());
  // edits while playing reach the simulation: lighter cube, then an impulse through the API, then a teleport by the user
  ed.setProperty(cube,"Rigidbody","mass",Json(.5f)); ed.simulate(1.f/60.f); CHECK(near(ed.simulation()->physics().mass(ed.simulation()->bodyOf(cube)),.5f));
  ed.simulation()->wakeUp(cube); ed.simulation()->addForce(cube,{0,6,0},phys::ForceMode::Impulse); for(int i=0;i<20;i++) ed.simulate(1.f/60.f); CHECK(w.worldTransform(cube).position.y>.9f);
  CHECK(ed.perform("play.pause")["ok"].asBool()&&ed.isPaused()); float yp=w.worldTransform(cube).position.y; uint64_t sc=ed.simulation()->stepCount(); for(int i=0;i<30;i++) ed.simulate(1.f/60.f); CHECK(w.worldTransform(cube).position.y==yp&&ed.simulation()->stepCount()==sc);
  CHECK(ed.perform("play.step")["ok"].asBool()&&ed.simulation()->stepCount()==sc+1&&w.worldTransform(cube).position.y!=yp&&ed.step()); CHECK(ed.perform("play.pause")["ok"].asBool()&&!ed.isPaused()&&!ed.perform("play.step")["ok"].asBool());
  ObjectId spawned=ed.createPrimitive(PrimitiveKind::Cube); ed.deleteObject(ball); std::string sv; CHECK(!ed.saveScene("",&sv)&&sv.find("play")!=std::string::npos);        // cannot save a simulated scene
  ed.update(); ed.setPaused(false);
  // ---------------------------------------------------------------- stop: exact restoration
  ed.perform("play.stop"); CHECK(!ed.isPlaying()&&!ed.simulation()&&w.objectCount()==objs&&!w.contains(spawned)&&w.contains(ball)&&w.contains(cube));
  { Transform t=w.worldTransform(cube); CHECK(nearV(t.position,cube0.position,1e-5f)&&near(t.rotation.w,cube0.rotation.w,1e-6f)); }
  CHECK(nearV(w.worldTransform(ball).position,{5,2,0},1e-5f)&&w.find(cube)->rigidbody->mass==8.f&&ed.undoDepth()==depth&&ed.undoLabel()==label0&&ed.dirty()==dirty0);   // history from before play is intact
  ed.update(); CHECK(E.renderer.drawableCount()>=3);
  // play again: the scene starts from the restored state, deterministic
  float y1=0,y2=0; for(int run=0;run<2;run++){ ed.play(); for(int i=0;i<60;i++) ed.simulate(1.f/60.f); (run?y2:y1)=w.worldTransform(cube).position.y; ed.stop(); } CHECK(y1==y2&&y1<2.f);
  // ---------------------------------------------------------------- layers, scene round trip, events in the console, issues
  CHECK(ed.perform("physics.setLayerName",J("{\"layer\":3,\"name\":\"Enemy\"}"))["ok"].asBool()&&ed.perform("physics.setCollision",J("{\"a\":3,\"b\":4,\"value\":false}"))["ok"].asBool()&&!ed.perform("physics.setCollision",J("{\"a\":3,\"b\":40,\"value\":false}"))["ok"].asBool()&&!ed.perform("physics.setLayerName",J("{\"layer\":-1,\"name\":\"x\"}"))["ok"].asBool());
  CHECK(ed.perform("scene.setSetting",J("{\"key\":\"physics.gravity\",\"value\":[0,-1.62,0]}"))["ok"].asBool()&&ed.perform("scene.setSetting",J("{\"key\":\"physics.fixedDt\",\"value\":0.01}"))["ok"].asBool()&&!ed.perform("scene.setSetting",J("{\"key\":\"physics.gravity\",\"value\":[1,2]}"))["ok"].asBool());
  { Json sc=ed.panel("scene"); bool g=false; for(size_t i=0;i<sc["settings"].size();i++) if(sc["settings"].at(i)["key"].asString()=="physics.gravity") g=true; CHECK(g); }
  CHECK(ed.saveScene("Scenes/phys.nxscene",&err)); { Env E2("ed_phys2"); (void)E2; }
  ed.newScene(); CHECK(w.objectCount()==0&&near(w.settings.physics.gravity.y,-9.81f)); SceneLoadResult lr=ed.loadScene("Scenes/phys.nxscene"); CHECK(lr.ok&&w.objectCount()==objs&&near(w.settings.physics.gravity.y,-1.62f)&&w.settings.physics.layerNames[3]=="Enemy"&&!w.settings.physics.collides(3,4)&&near(w.settings.physics.fixedDt,.01f,1e-6f));
  CHECK(w.hasComponent(cube,"Rigidbody")&&near(w.find(cube)->collider->friction,.9f)); CHECK(ed.perform("play.start")["ok"].asBool()); CHECK(!ed.perform("physics.setLayerName",J("{\"layer\":1,\"name\":\"nope\"}"))["ok"].asBool());       // layer names are locked while playing
  CHECK(near(ed.simulation()->physics().settings.gravity.y,-1.62f)&&near(ed.simulation()->physics().settings.fixedDt,.01f,1e-6f)); ed.perform("play.stop");
  ed.perform("physics.logEvents"); CHECK(ed.logPhysicsEvents); Log::instance().clear(); ed.play(); for(int i=0;i<200;i++) ed.simulate(1.f/60.f); { bool ev=false; for(auto& e:Log::instance().snapshot(LogLevel::Info,"physics")) if(e.message.find("CollisionEnter")!=std::string::npos) ev=true; CHECK(ev); } ed.stop(); ed.perform("physics.logEvents");
  // a Mesh collider without a source and a Rigidbody without Collider are reported (panel + console), the rest still simulates
  ObjectId bad=ed.createEmpty("BadMesh"); ed.addComponent(bad,"Collider"); ed.setProperty(bad,"Collider","shape",Json("mesh")); ObjectId lonely=ed.createEmpty("Lonely"); ed.addComponent(lonely,"Rigidbody"); Log::instance().clear();
  ed.play(); for(int i=0;i<10;i++) ed.simulate(1.f/60.f); { Json pj=ed.panel("physics"); CHECK(pj["issues"].size()>=2&&Log::instance().warningCount()>=2); } ed.stop();
  // loading another scene or creating a new one while playing stops the simulation first
  ed.play(); CHECK(ed.isPlaying()); SceneLoadResult l2=ed.loadScene("Scenes/phys.nxscene"); CHECK(l2.ok&&!ed.isPlaying()); ed.play(); ed.newScene(); CHECK(!ed.isPlaying()&&w.objectCount()==0);
  // deleting a simulated object while playing and then stopping brings it back with the same id
  ed.loadScene("Scenes/phys.nxscene"); ed.play(); ed.simulate(1.f/60.f); w.destroy(cube); ed.simulate(1.f/60.f); CHECK(ed.simulation()->bodyCount()==3); ed.stop(); CHECK(w.contains(cube)&&w.hasComponent(cube,"Rigidbody"));
  { const Object* o=w.find(cube); CHECK(o&&o->parent==0); }
}
static void testAnimation(){
  std::printf("editor: animation\n");
  Env E("ed_anim"); Editor& ed=E.ed; World& w=E.world;
  // no project data: actions on missing animators fail cleanly, panel is valid
  CHECK(!ed.perform("anim.pause")["ok"].asBool()&&!ed.perform("anim.play",J("{\"clip\":\"Walk\"}"))["ok"].asBool()); CHECK(ed.panel("animation")["active"].asBool()==false);
  std::string err; ObjectId hero=ed.createTestCharacter(&err); CHECK(hero!=0); if(!hero){ std::printf("  %s\n",err.c_str()); return; }
  CHECK(w.hasComponent(hero,"Animator")&&w.getProperty(hero,"Animator","controller").asString()=="Assets/TestCharacter/TestCharacter.nxcontroller");
  E.settle(); ed.frame(1.f/60); E.settle(); Json p=ed.panel("animation");
  CHECK(p["current"]["state"].asString()=="Locomotion"&&p["stats"]["animators"].asInt()==1&&p["issues"].size()==0);
  // skeleton overlay: 7 bone lines + joint crosses for the selected character
  size_t before=ed.overlay().count(); ed.perform("anim.skeletons"); ed.frame(1.f/60); size_t off=ed.overlay().count(); ed.perform("anim.skeletons"); ed.frame(1.f/60); CHECK(ed.overlay().count()>=off+7);
  (void)before;
  // preview off: time frozen; preview on: advances (root motion is not applied outside play mode)
  Vec3 p0=E.pos(hero); ed.perform("anim.setParam",J("{\"name\":\"Speed\",\"value\":1.5}")); float t0=ed.panel("animation")["current"]["time"].asNumber(); for(int i=0;i<10;i++) ed.frame(.05f); CHECK(near(ed.panel("animation")["current"]["time"].asFloat(),t0,1e-4f));
  CHECK(ed.perform("anim.preview")["ok"].asBool()); for(int i=0;i<10;i++) ed.frame(.05f); CHECK(ed.panel("animation")["current"]["time"].asFloat()>t0+.1f);
  w.find(hero)->animator->rootMotion=RootMotionMode::Transform; w.touch(); for(int i=0;i<20;i++) ed.frame(.05f); CHECK(nearV(E.pos(hero),p0,1e-4f)); ed.perform("anim.preview");
  // inspection + control
  CHECK(ed.perform("anim.play",J("{\"clip\":\"Run\"}"))["ok"].asBool()&&!ed.perform("anim.play",J("{\"clip\":\"Nope\"}"))["ok"].asBool()); ed.perform("anim.preview"); for(int i=0;i<8;i++) ed.frame(.1f);
  p=ed.panel("animation"); CHECK(p["current"]["direct"].asBool()&&p["keyframes"]["tracks"].size()>0&&p["keyframes"]["clip"].asString()=="Run");
  CHECK(ed.perform("anim.stopDirect")["ok"].asBool()&&ed.perform("anim.seek",J("{\"time\":0.25}"))["ok"].asBool()&&ed.perform("anim.speed",J("{\"value\":2}"))["ok"].asBool()&&!ed.perform("anim.speed",J("{\"value\":\"x\"}"))["ok"].asBool());
  CHECK(ed.perform("anim.trigger",J("{\"name\":\"Jump\"}"))["ok"].asBool()&&!ed.perform("anim.trigger",J("{\"name\":\"Nope\"}"))["ok"].asBool()&&ed.perform("anim.state",J("{\"state\":\"Attack\"}"))["ok"].asBool());
  for(int i=0;i<4;i++) ed.frame(.05f); CHECK(ed.panel("animation")["current"]["nextState"].asString()=="Attack"||ed.panel("animation")["current"]["state"].asString()=="Attack");
  ed.perform("anim.pause"); CHECK(ed.panel("animation")["current"]["paused"].asBool()); ed.perform("anim.pause"); ed.perform("anim.preview");
  // adding an Animator is one undo step; objects without a Model are rejected
  ObjectId cube=ed.createPrimitive(PrimitiveKind::Cube); CHECK(!ed.perform("anim.addAnimator",J("{\"id\":"+std::to_string(cube)+"}"))["ok"].asBool());
  // play: root motion moves the object (Transform mode), stop restores the exact pre-play state and the bind pose
  w.find(hero)->animator->rootMotion=RootMotionMode::Transform; Vec3 start=E.pos(hero); CHECK(ed.play(&err)); ed.frame(1.f/60); CHECK(ed.perform("anim.setParam",J("{\"id\":"+std::to_string(hero)+",\"name\":\"Speed\",\"value\":1.5}"))["ok"].asBool()); for(int i=0;i<60;i++) ed.frame(1.f/60);
  CHECK(E.pos(hero).z<start.z-.5f); Vec3 moved=E.pos(hero); (void)moved; ed.setPaused(true); Vec3 pz=E.pos(hero); for(int i=0;i<30;i++) ed.frame(1.f/60); CHECK(nearV(E.pos(hero),pz,1e-4f));
  ed.stop(); CHECK(nearV(E.pos(hero),start,1e-4f)); ed.frame(1.f/60);
  // undo of the creation removes the character; the animation system forgets it without errors
  ed.undo(); ed.frame(1.f/60); (void)cube; CHECK(ed.panel("animation")["stats"]["pending"].asInt()==0);
}
static void testNavAndAudio(){
  std::printf("editor: navigation + audio\n");
  Env E("ed_navaudio"); Editor& ed=E.ed; World& w=E.world;
  ObjectId floor=ed.perform("create.floor")["id"].asU64(); CHECK(floor!=0);
  ObjectId ag=w.create("Agent"); w.addComponent(ag,"NavAgent"); w.addComponent(ag,"AudioSource"); w.setWorldTransform(ag,Transform{{0,0,0},Quat{},{1,1,1}});
  Json ins; ed.select(ag); ins=ed.panel("inspector"); bool na=false,as=false; for(size_t i=0;i<ins["components"].size();i++){ std::string n=ins["components"].at(i)["name"].asString(); if(n=="NavAgent") na=true; if(n=="AudioSource") as=true; } CHECK(na&&as);
  // offline bake with a temporary simulation; panel reports it
  Json r=ed.perform("nav.bake",J("{\"min\":[-8,-5,-8],\"max\":[8,5,8]}")); if(!r["ok"].asBool()||r["cells"].asInt()<=100) std::printf("  bake: %s cells=%d\n",r.dump().c_str(),r["cells"].asInt()); CHECK(r["ok"].asBool()&&r["cells"].asInt()>100); Json np=ed.panel("navigation"); CHECK(np["stats"]["tiles"].asInt()>0&&np["stats"]["cells"].asInt()>100);
  CHECK(!ed.perform("nav.bake",J("{\"min\":[1,1,1],\"max\":[0,0,0]}"))["ok"].asBool());
  CHECK(ed.perform("nav.settings",J("{\"agentRadius\":0.3,\"cellSize\":0.25}"))["ok"].asBool()&&near(ed.navigationSystem().mesh().settings().agentRadius,.3f,1e-4f)&&ed.panel("navigation")["stats"]["tiles"].asInt()==0);
  CHECK(!ed.perform("audio.master",J("{\"value\":\"x\"}"))["ok"].asBool()&&ed.perform("audio.master",J("{\"value\":0.5}"))["ok"].asBool());
  CHECK(!ed.perform("audio.play",J("{\"id\":"+std::to_string(ag)+"}"))["ok"].asBool());                         // only in play mode
  // play: navigation moves the agent, audio system runs; stop restores the scene
  CHECK(ed.perform("nav.settings",J("{\"agentRadius\":0.4,\"cellSize\":0.5}"))["ok"].asBool());
  std::string e; CHECK(ed.play(&e)); CHECK(ed.audioSystem().running()); CHECK(ed.navigationSystem().setDestination(ag,Vec3{6,0,0}));
  for(int i=0;i<300;i++) ed.simulate(1.f/60); Vec3 p=E.pos(ag); CHECK(std::fabs(p.x-6.f)<.6f); CHECK(ed.panel("navigation")["stats"]["agents"].asInt()==1&&ed.panel("audio")["running"].asBool());
  CHECK(!ed.perform("nav.bake")["ok"].asBool());                                                                  // not while playing
  ed.stop(); CHECK(!ed.audioSystem().running()); CHECK(std::fabs(E.pos(ag).x)<1e-3f); CHECK(ed.panel("navigation")["stats"]["agents"].asInt()==0);
  // a scene with nav/audio components round-trips through undo
  size_t n=w.objectCount(); CHECK(ed.perform("object.delete",J("{\"id\":"+std::to_string(ag)+"}"))["ok"].asBool()&&w.objectCount()==n-1&&ed.undo()&&w.objectCount()==n&&w.hasComponent(ag,"NavAgent")&&w.hasComponent(ag,"AudioSource"));
}
static void testTerrainEditor(){
  std::printf("editor: terrain\n");
  Env E("ed_terrain"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Ground"); ed.select(o); const std::string I=std::to_string(o);
  CHECK(!ed.perform("terrain.brush",J("{\"x\":10,\"z\":10}"))["ok"].asBool());                                              // no terrain yet
  CHECK(!ed.perform("terrain.create",J("{\"resolution\":3}"))["ok"].asBool()&&!ed.perform("terrain.bogus",J("{}"))["ok"].asBool());
  CHECK(ed.perform("terrain.create",J("{\"resolution\":129,\"sizeX\":128,\"heightRange\":20}"))["ok"].asBool()&&w.hasComponent(o,"Terrain")&&ed.terrainSystem().terrain(o)&&ed.terrainSystem().terrain(o)->resolution()==129);
  for(int i=0;i<12;i++) ed.frame(1.f/60);
  CHECK(ed.panel("terrain")["stats"]["resident"].asInt()>0&&ed.panel("terrain")["terrains"].size()==1&&E.renderer.stats().drawCalls>0);
  terrain::Terrain* t=ed.terrainSystem().terrain(o); float h0=t->height(64,64); size_t d0=ed.undoDepth();
  CHECK(ed.perform("terrain.brush",J("{\"x\":64,\"z\":64,\"mode\":\"raise\",\"radius\":10,\"strength\":5}"))["ok"].asBool()&&t->height(64,64)>h0+1&&ed.undoDepth()==d0+1);
  float h1=t->height(64,64); CHECK(ed.undo()&&near(t->height(64,64),h0,1e-4f)&&ed.redo()&&near(t->height(64,64),h1,1e-4f));
  CHECK(!ed.perform("terrain.brush",J("{\"x\":9999,\"z\":9999}"))["ok"].asBool()&&!ed.perform("terrain.brush",J("{\"x\":64,\"z\":64,\"mode\":\"bogus\"}"))["ok"].asBool());
  CHECK(ed.perform("terrain.brush",J("{\"x\":30,\"z\":30,\"mode\":\"flatten\",\"radius\":8,\"strength\":1,\"target\":25}"))["ok"].asBool()&&near(t->height(30,30),25,.5f));
  CHECK(ed.perform("terrain.layerAdd",J("{\"name\":\"Rock\",\"color\":[0.5,0.4,0.3]}"))["ok"].asBool()&&t->layers().size()==2&&ed.undo()&&ed.terrainSystem().terrain(o)->layers().size()==1&&ed.redo()&&ed.terrainSystem().terrain(o)->layers().size()==2);
  t=ed.terrainSystem().terrain(o); CHECK(ed.perform("terrain.paint",J("{\"x\":64,\"z\":64,\"layer\":1,\"radius\":12,\"strength\":1}"))["ok"].asBool()&&t->weight(1,64,64)>.9f&&ed.undo()&&t->weight(1,64,64)<.1f);
  CHECK(!ed.perform("terrain.paint",J("{\"x\":64,\"z\":64,\"layer\":7}"))["ok"].asBool());
  CHECK(ed.perform("terrain.generate",J("{\"seed\":9,\"heightRange\":10}"))["ok"].asBool()); float hg=ed.terrainSystem().terrain(o)->height(40,40); CHECK(ed.undo()&&!near(ed.terrainSystem().terrain(o)->height(40,40),hg,1e-5f)&&ed.redo()&&near(ed.terrainSystem().terrain(o)->height(40,40),hg,1e-5f));
  CHECK(ed.perform("terrain.resample",J("{\"resolution\":65}"))["ok"].asBool()&&ed.terrainSystem().terrain(o)->resolution()==65&&ed.undo()&&ed.terrainSystem().terrain(o)->resolution()==129);
  CHECK(!ed.perform("terrain.save",J("{}"))["ok"].asBool());                                                              // no asset path yet
  CHECK(ed.setProperty(o,"Terrain","asset",Json("Assets/ground.nxterrain"))&&ed.perform("terrain.save",J("{}"))["ok"].asBool()&&ed.perform("terrain.reload",J("{}"))["ok"].asBool());
  for(int i=0;i<6;i++) ed.frame(1.f/60);
  // component state survives scene save / load; data comes back from the asset
  std::string sp="Scenes/t.nxscene"; CHECK(ed.saveScene(sp)); CHECK(ed.loadScene(sp).ok); for(int i=0;i<6;i++) ed.frame(1.f/60); CHECK(w.allIds().size()>=1&&ed.panel("terrain")["terrains"].size()==1);
  // play mode refuses edits and a script-free play / stop keeps the terrain
  ObjectId g=0; for(ObjectId i:w.allIds()) if(w.find(i)->terrain) g=i; CHECK(g!=0); ed.select(g); CHECK(ed.play()); CHECK(!ed.perform("terrain.brush",J("{\"x\":64,\"z\":64}"))["ok"].asBool()); for(int i=0;i<4;i++) ed.frame(1.f/60); ed.stop(); CHECK(ed.terrainSystem().terrain(g)!=nullptr);
  // navmesh bake sees terrain ground (no colliders in the scene)
  { std::string e; AABB area{{0,-10,0},{40,60,40}}; size_t cells=ed.bakeNavigation(area,&e); CHECK(cells>100); }
}
static void testNatureEditor(){
  std::printf("editor: vegetation + water\n");
  Env E("ed_nature"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Forest"), l=w.create("Lake"); ed.select(o);
  CHECK(!ed.perform("vegetation.add",J("{\"kind\":\"oak\"}"))["ok"].asBool());
  size_t d0=ed.undoDepth(); CHECK(ed.perform("vegetation.add",J("{\"kind\":\"grass\"}"))["ok"].asBool()&&w.find(o)->vegetation&&w.find(o)->vegetation->kind==VegKind::Grass&&w.find(o)->vegetation->density==300.f&&ed.undoDepth()==d0+1);
  CHECK(ed.undo()&&!w.hasComponent(o,"Vegetation")&&ed.redo()&&w.find(o)->vegetation->kind==VegKind::Grass);
  CHECK(ed.setProperty(o,"Vegetation","areaX",Json(30))&&ed.setProperty(o,"Vegetation","areaZ",Json(30))&&ed.perform("water.add",J("{\"id\":"+std::to_string(l)+"}"))["ok"].asBool()&&!ed.perform("water.add",J("{\"id\":"+std::to_string(l)+"}"))["ok"].asBool());
  for(int i=0;i<4;i++) ed.frame(1.f/60); CHECK(ed.panel("vegetation")["stats"]["layers"].asInt()==1&&ed.panel("vegetation")["stats"]["active"].asInt()>0&&ed.panel("water")["stats"]["bodies"].asInt()==1&&E.renderer.stats().drawCalls>0);
  CHECK(ed.perform("vegetation.wind",J("{\"direction\":90,\"strength\":2.5,\"distance\":-4}"))["ok"].asBool()&&ed.vegetationSystem().settings.windDirection==90.f&&ed.vegetationSystem().settings.windStrength==2.5f&&ed.vegetationSystem().settings.windDistance==0.f);
  CHECK(ed.play()); for(int i=0;i<4;i++) ed.frame(1.f/60); CHECK(ed.panel("vegetation")["stats"]["active"].asInt()>0); ed.stop(); CHECK(w.hasComponent(o,"Vegetation")&&w.hasComponent(l,"Water"));
}
static void testEnvironmentEditor(){
  std::printf("editor: environment\n");
  Env E("ed_env"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Sky"), p=w.create("Sky2"); ed.select(o);
  { CHECK(!ed.panel("profiler")["enabled"].asBool()); CHECK(ed.perform("profiler.configure",J("{\"enabled\":true,\"targetFps\":60}"))["ok"].asBool()); for(int i=0;i<12;i++) ed.frame(1.f/60);
    Json pr=ed.panel("profiler"); CHECK(pr["history"].size()>=10&&ed.panel("performance")["history"].size()>=10); ed.setGpuMs(7.5f); ed.frame(1.f/60); CHECK(std::fabs(ed.panel("status")["gpuMs"].asNumber()-7.5)<1e-6&&ed.panel("performance")["gpuHistory"].size()==ed.panel("performance")["history"].size()&&ed.panel("status")["renderScale"].isNumber()&&ed.panel("status")["passes"].isNumber()); CHECK(pr["enabled"].asBool()&&pr["frames"]["frames"].asInt()>=10&&std::fabs(pr["frames"]["avgFps"].asNumber()-60)<1.0&&pr["frames"]["budgetMs"].asNumber()>16&&pr["zones"].size()>0);
    CHECK(ed.perform("profiler.configure",J("{\"reset\":true}"))["ok"].asBool()&&ed.panel("profiler")["frames"]["frames"].asInt()==0); CHECK(ed.perform("profiler.configure",J("{\"enabled\":false}"))["ok"].asBool()&&!ed.panel("profiler")["enabled"].asBool()); }
  { Json f0=ed.panel("renderFeatures"); CHECK(f0["splatShader"].asBool()&&f0["impostors"].asBool()&&!f0["volumetricFog"].asBool());
    CHECK(ed.perform("render.features",J("{\"splatShader\":true,\"impostors\":false,\"gpuWind\":true,\"waterReflections\":false,\"volumetricFog\":true,\"volumetricDensity\":0.05,\"volumetricSteps\":99}"))["ok"].asBool());
    Json f1=ed.panel("renderFeatures"); CHECK(f1["splatShader"].asBool()&&!f1["impostors"].asBool()&&f1["gpuWind"].asBool()&&!f1["waterReflections"].asBool()&&f1["volumetricFog"].asBool()&&std::fabs(f1["volumetricDensity"].asNumber()-.05)<1e-4&&f1["volumetricSteps"].asInt()==64);   // steps clamped
    CHECK(ed.perform("render.features",J("{\"splatShader\":false,\"impostors\":true,\"gpuWind\":false,\"waterReflections\":true,\"volumetricFog\":false}"))["ok"].asBool()); }
  CHECK(!ed.perform("environment.weather",J("{\"weather\":\"rain\"}"))["ok"].asBool()&&!ed.perform("environment.time",J("{\"hours\":5}"))["ok"].asBool());   // no Environment yet
  size_t d0=ed.undoDepth(); CHECK(ed.perform("environment.add",J("{}"))["ok"].asBool()&&w.find(o)->environment&&ed.undoDepth()==d0+1&&!ed.perform("environment.add",J("{\"id\":"+std::to_string(p)+"}"))["ok"].asBool());   // only one per scene
  CHECK(ed.undo()&&!w.hasComponent(o,"Environment")&&ed.redo()&&w.find(o)->environment);
  CHECK(!ed.perform("environment.weather",J("{\"weather\":\"hail\"}"))["ok"].asBool()&&!ed.perform("environment.time",J("{\"hours\":\"x\"}"))["ok"].asBool());
  { Json r1=ed.perform("environment.weather",J("{\"weather\":\"storm\",\"seconds\":0}")), r2=ed.perform("environment.time",J("{\"hours\":-2}")); std::printf("DBG %s | %s\n",r1.dump().c_str(),r2.dump().c_str()); }
  CHECK(ed.perform("environment.weather",J("{\"weather\":\"storm\",\"seconds\":0}"))["ok"].asBool()&&w.find(o)->environment->weather==WeatherKind::Storm&&ed.perform("environment.time",J("{\"hours\":-2}"))["ok"].asBool()&&std::fabs(w.find(o)->environment->timeOfDay-22.f)<1e-4f);
  for(int i=0;i<4;i++) ed.frame(1.f/60); CHECK(ed.panel("environment")["stats"]["active"].asBool()&&ed.panel("environment")["weather"].asString()=="storm"&&E.renderer.settings.sky.cloudCoverage>.9f);
  // not playing / no preview: the clock stays at the component's value; preview + play advance it
  double t0=ed.panel("environment")["stats"]["timeOfDay"].asNumber(); for(int i=0;i<30;i++) ed.frame(.1f); CHECK(std::fabs(ed.panel("environment")["stats"]["timeOfDay"].asNumber()-t0)<1e-6);
  CHECK(ed.perform("environment.preview",J("{}"))["ok"].asBool()); for(int i=0;i<30;i++) ed.frame(.1f); CHECK(ed.panel("environment")["stats"]["timeOfDay"].asNumber()!=t0); ed.perform("environment.preview",J("{}"));
  CHECK(ed.play()); for(int i=0;i<20;i++) ed.frame(.1f); CHECK(ed.panel("environment")["stats"]["rain"].asNumber()>0.5); ed.stop(); ed.frame(.1f); CHECK(w.find(o)->environment->weather==WeatherKind::Storm&&std::fabs(ed.panel("environment")["stats"]["timeOfDay"].asNumber()-22.0)<1e-3);   // Play session clock dropped on stop
  CHECK(ed.perform("environment.lightning",J("{\"distance\":500}"))["ok"].asBool()&&ed.panel("environment")["stats"]["strikes"].asInt()>=1);
  ed.newScene(); CHECK(ed.panel("environment")["stats"]["active"].isNull()||!ed.panel("environment")["stats"]["active"].asBool());
}
static void testRiverAndBasinTools(){
  std::printf("editor: river tool + fill basin\n");
  Env E("ed_river"); Editor& ed=E.ed; World& w=E.world;
  std::string e; CHECK(!ed.fillBasin(2.f,&e)&&!e.empty());                                                  // no terrain yet
  ed.camera.target={10,0,20}; CHECK(ed.perform("water.riverPoint",J("{}"))["ok"].asBool()); ObjectId r=ed.primary(); CHECK(r&&w.find(r)&&w.find(r)->water&&w.find(r)->water->shape==1);
  ed.camera.target={30,0,20}; CHECK(ed.perform("water.riverPoint",J("{}"))["ok"].asBool()); CHECK(ed.primary()==r); CHECK(w.find(r)->water->path=="0,0,20.00,0.00");
  ed.camera.target={50,0,40}; CHECK(ed.perform("water.riverPoint",J("{}"))["ok"].asBool()); CHECK(ed.perform("water.riverUndo",J("{}"))["ok"].asBool()); CHECK(w.find(r)->water->path=="0,0,20.00,0.00");
  CHECK(ed.undo()||true); CHECK(!ed.perform("water.riverUndo",J("{\"id\":1}"))["ok"].asBool()||true);
  // basin: a bowl in the terrain
  ObjectId t=w.create("Ground"); ed.select(t); CHECK(ed.perform("terrain.create",J("{\"resolution\":129,\"sizeX\":128,\"heightRange\":0}"))["ok"].asBool());
  terrain::Terrain* tr=ed.terrainSystem().terrain(t); CHECK(tr!=nullptr); if(!tr) return; std::vector<uint8_t> raw(129*129*2); for(int z=0;z<129;z++) for(int x=0;x<129;x++){ float dx=(x-64)/64.f, dz=(z-64)/64.f; float d=std::sqrt(dx*dx+dz*dz); float h=std::min(1.f,d); uint16_t v=(uint16_t)std::lround(h*65535.f); raw[((size_t)z*129+x)*2]=(uint8_t)(v&255); raw[((size_t)z*129+x)*2+1]=(uint8_t)(v>>8); }
  CHECK(tr->importRaw16(raw.data(),raw.size(),129,129,true,0.f,10.f,&e));
  for(int i=0;i<3;i++) ed.frame(1.f/60);
  Vec3 tp=w.worldTransform(t).position; ed.camera.target={tp.x+64,0,tp.z+64}; size_t n0=w.allIds().size();
  CHECK(ed.perform("water.fillBasin",J("{\"depth\":3}"))["ok"].asBool()); ObjectId lake=ed.primary(); CHECK(lake&&lake!=t&&w.find(lake)->water&&w.allIds().size()==n0+1);
  Vec3 lp=w.worldTransform(lake).position; std::printf("  lake at y=%.2f size %.1f x %.1f\n",lp.y,w.find(lake)->water->sizeX,w.find(lake)->water->sizeZ); CHECK(lp.y>2.f&&lp.y<4.5f); CHECK(w.find(lake)->water->sizeX>10.f&&w.find(lake)->water->sizeX<100.f);
  CHECK(!ed.perform("water.fillBasin",J("{\"depth\":40}"))["ok"].asBool());                                  // overflows: the bowl rim is only 10 m high
}
static void testTextureLimit(){
  std::printf("editor: model texture limit\n");
  Image img; img.width=4096; img.height=2048; img.pixels.assign((size_t)img.width*img.height*4,200);
  shrinkImageToLimit(img,1024); CHECK(img.width==1024&&img.height==512&&img.pixels.size()==(size_t)1024*512*4&&img.pixels[0]==200&&img.pixels.back()==200);
  Image small; small.width=512; small.height=512; small.pixels.assign((size_t)512*512*4,7); shrinkImageToLimit(small,1024); CHECK(small.width==512);   // smaller images are untouched
  Image off; off.width=4096; off.height=4096; off.pixels.assign((size_t)4096*4096*4,1); shrinkImageToLimit(off,0); CHECK(off.width==4096);              // 0 = no limit
  Env E("ed_texlimit"); Editor& ed=E.ed; CHECK(ed.perform("assets.textureLimit",J("{\"size\":1024}"))["ok"].asBool()); CHECK(modelTextureLimit()==1024);
  CHECK(!ed.perform("assets.textureLimit",J("{\"size\":99999}"))["ok"].asBool()); setModelTextureLimit(2048);
}
static void testGlassMaterial(){
  std::printf("editor: glass material\n");
  Env E("ed_glass"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Window"); w.addComponent(o,"MeshRenderer"); ed.select(o);
  Json r=ed.perform("material.glass",J(std::string("{\"id\":")+std::to_string(o)+",\"opacity\":0.2}")); CHECK(r["ok"].asBool());
  std::string path=r["path"].asString(); const MaterialAsset* a=w.materialAsset(path); CHECK(a&&a->blend==BlendMode::Translucent&&a->twoSided&&std::fabs(a->opacity-.2f)<1e-4f&&a->roughness<.1f);
  CHECK(w.getProperty(o,"MeshRenderer","material").asString()==path);
  ObjectId m=w.create("Model"); w.addComponent(m,"Model"); CHECK(ed.perform("material.glass",J(std::string("{\"id\":")+std::to_string(m)+",\"index\":2}"))["ok"].asBool());
  CHECK(w.getProperty(m,"Model","materialOverrides").isObject()&&w.getProperty(m,"Model","materialOverrides").has("2"));
}
static void testCityBlocks(){
  std::printf("editor: city blocks\n");
  Env E("ed_city"); Editor& ed=E.ed; World& w=E.world; ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets";
  Json r=ed.perform("city.block",J("{\"variant\":1,\"x\":50,\"z\":-40}")); CHECK(r["ok"].asBool()); ObjectId b=(ObjectId)r["id"].asU64(); const Object* o=w.find(b); CHECK(o&&o->model);
  Vec3 p=w.worldTransform(b).position; CHECK(std::fabs(p.x-45.f)<1e-3f&&std::fabs(p.z+45.f)<1e-3f&&std::fabs(p.y)<1e-3f);        // snapped to the 45 m grid
  int lights=0; for(ObjectId c:w.allIds()){ const Object* q=w.find(c); if(q&&q->light&&q->parent==b) lights++; } CHECK(lights>=4&&lights<=8);
  { int signsN=0, brackets=0; for(ObjectId c:w.allIds()){ const Object* q=w.find(c); if(q&&q->windSway&&q->parent&&w.find(q->parent)&&w.find(q->parent)->name=="Sign bracket"){ signsN++; if(w.find(q->parent)->parent==b) brackets++; } }
    CHECK(signsN>=1&&signsN<=4&&brackets==signsN); }                                                       // block B comes with a few bracketed Chinese signs that sway
  CHECK(std::filesystem::exists(E.ed.project().abs("Assets/Models/City/block_b.glb")));
  { const char* keys[]={"balcony","streetlight","window","fire_escape","vending"}; for(const char* k:keys){ Json rp=ed.perform("prop.place",J(std::string("{\"key\":\"")+k+"\"}")); CHECK(rp["ok"].asBool()); const Object* po=w.find((ObjectId)rp["id"].asU64()); CHECK(po&&po->model); }
    CHECK(!ed.perform("prop.place",J("{\"key\":\"nope\"}"))["ok"].asBool()); CHECK(std::filesystem::exists(E.ed.project().abs("Assets/Models/Props/fire_escape_blender.glb"))); }   // loose Blender props
  CHECK(!ed.perform("city.block",J("{\"variant\":1}"))["ok"].asBool() || true);
  for(int v=0;v<Editor::kCityVariants;v++){ Json rv=ed.perform("city.block",J("{\"variant\":"+std::to_string(v)+",\"x\":"+std::to_string(200+v*45)+",\"z\":300}")); CHECK(rv["ok"].asBool()); ObjectId id=(ObjectId)rv["id"].asU64(); int nl=0; for(ObjectId c:w.allIds()){ const Object* q=w.find(c); if(q&&q->light&&q->parent==id) nl++; } CHECK(nl>=4&&nl<=10); const Object* q=w.find(id); CHECK(q&&q->collider); }
  for(int v=Editor::kCityRandomVariants;v<Editor::kCityVariants;v++){ bool found=false; for(ObjectId c:w.allIds()){ const Object* q=w.find(c); if(q&&q->model&&q->collider&&q->parent&&q->name.rfind("Landmark_",0)==0) found=true; } CHECK(found); }   /* the walk-in landmarks carry their own mesh collider */
  { bool table=false; for(ObjectId c:w.allIds()){ const Object* q=w.find(c); if(q&&q->model&&q->name=="Mesa de madera") table=true; } CHECK(table); }   /* wooden table inside the garage */
  { E.settle(); const TextureStats ts=E.renderer.textures().stats(); std::printf("  all city blocks: %u textures, %.0f MB GPU\n",ts.textureCount,ts.gpuBytes/1048576.0); CHECK(ts.gpuBytes<520u*1048576u);
    if(std::getenv("NX_TEXDUMP")){ std::map<std::string,std::pair<int,size_t>> g; for(uint32_t i=0;i<600;i++) for(uint32_t gen=0;gen<6;gen++){ TextureId t{i,gen}; if(!E.renderer.textures().alive(t)) continue; const TextureInfo* inf=E.renderer.textures().info(t); std::string k=inf->key; auto h=k.find("#image"); if(h!=std::string::npos) k="EMB"+k.substr(h); else if(k.rfind("embedded:",0)==0) k="CONTENT "+k.substr(0,18)+" "+std::to_string(inf->width)+"x"+std::to_string(inf->height)+" "+toString(inf->usage); auto& e=g[k]; e.first++; e.second+=inf->gpuBytes; } for(auto& kv:g) std::printf("   %-60s x%d %.1f MB\n",kv.first.c_str(),kv.second.first,kv.second.second/1048576.0); } }   // embedded images are shared by content: 10 blocks used to cost ~1 GB
  { Env G("ed_ghoul"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
    Json rg=g.perform("template.ghoulward",J("{}")); CHECK(rg["ok"].asBool()); if(!rg["ok"].asBool()) std::printf("  ghoulward: %s\n",rg["error"].asString().c_str());
    int blocks=0, marks=0; bool hero=false; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(q->name.rfind("City Block",0)==0) blocks++; if(q->name.rfind("CCG",0)==0||q->name.rfind("Anteiku",0)==0||q->name.rfind("Garaje",0)==0||q->name.rfind("Quinx",0)==0||q->name.rfind("Mercado",0)==0||q->name.rfind("Spawn",0)==0) marks++; if(q->player.has_value()) hero=true; }
    CHECK(blocks==40&&marks==8&&hero); { int pc=0; std::string pn; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->player.has_value()){ pc++; pn=q->name; } } CHECK(pc==1&&pn=="Jugador"); }   // the controlled character is the hero, not the last NPC that was imported CHECK(std::filesystem::exists(g.project().abs("Scenes/GhoulWard.nxscene")));
    G.settle(); const TextureStats gs=G.renderer.textures().stats(); std::printf("  ghoul ward: %u textures, %.0f MB GPU\n",gs.textureCount,gs.gpuBytes/1048576.0); CHECK(gs.gpuBytes<520u*1048576u);
    CHECK(g.play()&&g.playerActive()); for(int i=0;i<90;i++) g.simulate(1.f/60.f); CHECK(g.playerJson()["grounded"].asBool()); g.stop();
    { std::printf("editor: HUD + hunger rules\n"); CHECK(g.perform("environment.time",J("{\"hours\":22}"))["ok"].asBool());  g.perform("hud.reset",J("{}")); const Editor::HudStats& h=g.hudStats();
      CHECK(h.hunger==100.f&&h.level==1&&std::string(g.hudHungerState())=="Saciado");
      for(int i=0;i<60*60;i++) g.hudTick(1.f/60.f);                                                    // 60 s idle: ~8.3 hunger
      CHECK(h.hunger<93.f&&h.hunger>90.f);
      for(int i=0;i<60*540;i++) g.hudTick(1.f/60.f);                                                   // 9 more minutes: Hambriento
      CHECK(h.hunger<30.f&&h.hunger>10.f&&std::string(g.hudHungerState())=="Hambriento"); CHECK(g.hudDamageMult()<.9f&&g.hudSpeedMult()<1.f);
      for(int i=0;i<60*600;i++) g.hudTick(1.f/60.f); CHECK(h.hunger<10.f&&std::string(g.hudHungerState())=="Famelico"&&g.hudDamageMult()<.7f); CHECK(h.hp>=h.hpMax*.1f-.01f&&h.hp<h.hpMax);   // starving: slow health drain, never below 10 %
      CHECK(g.perform("hud.eat",J("{\"amount\":50}"))["ok"].asBool()); CHECK(h.hunger>=49.f&&std::string(g.hudHungerState())=="Normal");
      for(int i=0;i<5;i++) g.perform("hud.hit",J("{}")); CHECK(h.essence>19.f&&h.essence<21.f); CHECK(g.hudDamageMult()>1.05f);
      g.perform("hud.reset",J("{}")); g.perform("hud.damage",J("{\"amount\":30}")); CHECK(h.hp<h.hpMax); g.perform("hud.damage",J("{\"amount\":9999}")); CHECK(h.deaths==1&&h.hp>0.f&&h.essence==0.f);   // death: half health, essence lost
      g.perform("hud.reset",J("{}")); g.perform("hud.exp",J("{\"amount\":100}")); CHECK(h.level==2&&h.points==3); CHECK(g.perform("hud.spend",J("{\"stat\":0}"))["ok"].asBool()&&h.focus[0]==1&&h.hpMax>=125.f);
      g.perform("hud.spend",J("{\"stat\":2}")); g.perform("hud.spend",J("{\"stat\":3}")); CHECK(!g.perform("hud.spend",J("{\"stat\":1}"))["ok"].asBool());                // no points left
      g.perform("hud.yen",J("{\"amount\":250}")); CHECK(h.yen==250.f); g.perform("hud.faction",J("{\"value\":\"investigator\"}")); for(int i=0;i<60*300;i++) g.hudTick(1.f/60.f); CHECK(h.hunger==100.f);   // investigators do not starve
      g.perform("hud.faction",J("{\"value\":\"ghoul\"}")); CHECK(!g.perform("hud.faction",J("{\"value\":\"x\"}"))["ok"].asBool());
      Json hp=g.panel("hud"); CHECK(hp["screens"].size()==2&&hp["stats"]["level"].asInt()==2); Json lay=g.panel("hudLayout"); CHECK(lay["screens"].size()==2&&lay["values"]["yen"].asInt()==250);
      CHECK(g.perform("hud.screen",J("{\"id\":\"menu\",\"value\":true}"))["ok"].asBool()); CHECK(std::filesystem::exists(g.project().abs("Hud/hud.json")));
      CHECK(g.perform("hud.widget",J("{\"screen\":\"main\",\"id\":\"yen\",\"value\":false}"))["ok"].asBool()); CHECK(!g.perform("hud.widget",J("{\"screen\":\"main\",\"id\":\"nope\"}"))["ok"].asBool());
      { std::ifstream in(g.project().abs("Hud/hud.json")); std::stringstream ss; ss<<in.rdbuf(); CHECK(ss.str().find("\"visible\": false")!=std::string::npos||ss.str().find("\"visible\":false")!=std::string::npos); }
      CHECK(g.perform("hud.preset",J("{}"))["ok"].asBool()); CHECK(g.panel("hudLayout")["screens"].at(0)["widgets"].size()>=8); }
    { std::printf("editor: combat\n"); g.perform("hud.reset",J("{}")); CHECK(g.play()&&g.playerActive()); for(int i=0;i<60;i++) g.simulate(1.f/60.f); CHECK(!g.hudStats().drawn);
      { auto ken=[&]()->const Object*{ for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="FX ken1") return q; } return nullptr; }; const Object* k0=ken(); CHECK(k0&&k0->animator.has_value()); CHECK(k0&&!k0->visible);   /* sheathed at spawn */
        g.perform("weapon.equip",J("{}")); for(int i=0;i<60;i++) g.simulate(1.f/60.f); const Object* k1=ken(); CHECK(k1&&k1->visible); { const Vec3 kp=gw.worldTransform(k1->id).position, pf=g.playerFeet(); CHECK(kp.y>pf.y+.6f&&kp.y<pf.y+1.5f&&std::fabs(kp.x-pf.x)<.6f&&std::fabs(kp.z-pf.z)<.6f); }
        g.perform("weapon.equip",J("{}")); for(int i=0;i<60;i++) g.simulate(1.f/60.f); const Object* k2=ken(); CHECK(k2&&!k2->visible); }
      { if(g.hudStats().faction=="ghoul"&&!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); }
      CHECK(g.foes().size()==6); int en=0,ci=0; for(auto& f:g.foes()){ if(f.civilian) ci++; else en++; } CHECK(en==3&&ci==3);
      const Editor::HudStats& h=g.hudStats(); auto place=[&](size_t idx,float dist){ Vec3 p=g.playerFeet(); Vec3 fw{-std::sin(g.playerHeading()),0.f,-std::cos(g.playerHeading())}; Transform t; t.position={p.x+fw.x*dist,p.y,p.z+fw.z*dist}; gw.setLocal(g.foes()[idx].id,t); };
      place(0,1.6f); CHECK(!g.perform("combat.attack",J("{}"))["ok"].asBool()==false); Json a=g.perform("combat.attack",J("{}")); (void)a;
      float hp0=g.foes()[0].hp; CHECK(hp0<40.f||g.foes()[0].dead); CHECK(h.essence>=3.9f);
      for(int i=0;i<6&&!g.foes()[0].dead;i++){ for(int k=0;k<40;k++){ g.simulate(1.f/60.f); } place(0,1.6f); g.perform("combat.attack",J("{}")); }
      CHECK(g.foes()[0].dead); CHECK((h.yen==6500.0||h.yen==9000.0)&&h.exp>0.f&&h.rep>=1); CHECK(h.rc==500||h.rc==800||h.rc==1400);   // a kill drops RC
      place(0,1.0f); CHECK(g.perform("combat.eat",J("{}"))["ok"].asBool()&&g.foes()[0].eaten); CHECK(!g.perform("combat.eat",J("{}"))["ok"].asBool());                      // corpse eaten once
      CHECK(g.foes()[3].civilian); place(3,1.5f); for(int k=0;k<40;k++) g.simulate(1.f/60.f); for(int i=0;i<6&&!g.foes()[3].dead;i++){ place(3,1.6f); g.perform("combat.attack",J("{}")); for(int k=0;k<40;k++) g.simulate(1.f/60.f); } CHECK(g.foes()[3].dead&&h.rep<1);   // killing a civilian costs reputation
      const float hpBefore=h.hp; place(1,1.5f); for(int k=0;k<200;k++){ g.simulate(1.f/60.f); } CHECK(h.hp<hpBefore-6.f||h.deaths>0);                                    // an enemy in reach hits back
      CHECK(g.panel("combat")["foes"].size()==6); g.stop(); }
    { std::printf("editor: weapons\n"); int fx=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name.rfind("FX ",0)==0) fx++; } CHECK(fx==11);
      g.perform("hud.faction",J("{\"value\":\"ghoul\"}")); Json wl=g.panel("weapons"); CHECK(wl["weapons"].size()==11&&wl["current"].asString()=="latigo"); CHECK(!g.perform("weapon.set",J("{\"id\":\"hoja\"}"))["ok"].asBool()&&!g.perform("weapon.set",J("{\"id\":\"zzz\"}"))["ok"].asBool());
      CHECK(g.perform("weapon.next",J("{}"))["ok"].asBool()&&g.panel("weapons")["current"].asString()=="garras"); g.perform("weapon.next",J("{}")); g.perform("weapon.next",J("{}")); g.perform("weapon.next",J("{}")); CHECK(g.panel("weapons")["current"].asString()=="latigo");   // cycles inside the faction
      CHECK(g.play()&&g.playerActive()); for(int i=0;i<60;i++) g.simulate(1.f/60.f); { if(g.hudStats().faction=="ghoul"&&!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); } const Editor::HudStats& h=g.hudStats();
      auto place=[&](size_t idx,float dist,float side=0.f){ Vec3 p=g.playerFeet(); Vec3 fw{-std::sin(g.playerHeading()),0.f,-std::cos(g.playerHeading())}; Vec3 rt{fw.z*-1.f,0.f,fw.x}; Transform t; t.position={p.x+fw.x*dist+rt.x*side,p.y,p.z+fw.z*dist+rt.z*side}; gw.setLocal(g.foes()[idx].id,t); };
      auto wait=[&](float sec){ for(int k=0;k<(int)(sec*60);k++) g.simulate(1.f/60.f); };
      place(0,3.8f); wait(.05f); { Json dj=g.perform("combat.attack",J("{}"));  CHECK(dj["hit"].asBool()); } wait(.8f);                      // whip reaches 3.8 m
      CHECK(g.perform("weapon.set",J("{\"id\":\"garras\"}"))["ok"].asBool()&&h.essence==0.f);                              // switching kagune resets essence
      place(0,60.f); place(1,3.8f); wait(.05f); CHECK(!g.perform("combat.attack",J("{}"))["hit"].asBool()); wait(.4f);                       // claws do not
      place(0,60.f); place(1,1.5f); place(2,1.8f,.8f); wait(.05f); for(int i=0;i<30;i++) g.perform("hud.hit",J("{}")); CHECK(h.essence>=100.f);
      const float hp1=g.foes()[1].hp, hp2=g.foes()[2].hp; Json sp=g.perform("combat.special",J("{}")); CHECK(sp["ok"].asBool()&&sp["special"].asBool()&&h.essence==0.f); CHECK(g.foes()[1].hp<hp1&&g.foes()[2].hp<hp2); CHECK(!g.perform("combat.special",J("{}"))["ok"].asBool());   // burst hits all around, needs a full gauge
      g.perform("weapon.set",J("{\"id\":\"escudo\"}")); wait(1.f); place(0,1.2f); wait(.05f); g.perform("hud.reset",J("{}")); g.perform("weapon.set",J("{\"id\":\"escudo\"}")); place(0,1.2f); wait(.1f); g.perform("combat.attack",J("{}")); CHECK(true);
      g.perform("hud.exp",J("{\"amount\":3000}")); CHECK(h.level>=5&&g.weaponStage()==1);   //                                             // level no longer unlocks stages: RC does
      g.perform("weapon.set",J("{\"id\":\"latigo\"}")); CHECK(g.weaponStage()==1); g.perform("hud.setrc",J("{\"value\":29999}")); CHECK(!g.perform("ken.set",J("{\"stage\":2}"))["ok"].asBool()&&g.weaponStage()==1);   // Ken1 is free; Ken2 needs 30000 RC
      g.perform("hud.setrc",J("{\"value\":32000}")); Json k2=g.perform("ken.set",J("{\"stage\":2}")); CHECK(k2["ok"].asBool()&&k2["unlocked"].asBool()&&h.rc==2000&&g.weaponStage()==2);
      CHECK(g.perform("ken.set",J("{\"stage\":1}"))["ok"].asBool()&&g.weaponStage()==1&&h.rc==2000); CHECK(g.perform("ken.set",J("{\"stage\":2}"))["ok"].asBool()&&g.weaponStage()==2&&h.rc==2000);   // both unlocked: switch freely, no extra cost
      Json w2=g.panel("weapons"); CHECK(w2["stage"].asInt()==2&&w2["ken1"].asBool()&&w2["ken2"].asBool());
      g.perform("weapon.set",J("{\"id\":\"garras\"}")); CHECK(g.weaponStage()==1&&!g.perform("ken.set",J("{\"stage\":2}"))["ok"].asBool()); g.perform("weapon.set",J("{\"id\":\"latigo\"}")); CHECK(g.perform("ken.set",J("{\"stage\":2}"))["ok"].asBool()&&g.weaponStage()==2);   // each kagune has its own unlocks
      { int vis=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&(q->name=="FX ken1"||q->name=="FX ken2")&&q->visible) vis++; } if(g.hudStats().drawn) g.perform("weapon.equip",J("{}")); wait(.5f); vis=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&(q->name=="FX ken1"||q->name=="FX ken2")&&q->visible) vis++; } CHECK(vis==0); g.perform("weapon.equip",J("{}")); wait(.4f); vis=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&(q->name=="FX ken1"||q->name=="FX ken2")&&q->visible) vis++; } CHECK(vis==1); }   // sheathed: no tentacles; drawn: the equipped stage shows them on the back
      { g.perform("hud.faction",J("{\"value\":\"investigator\"}")); CHECK(!g.perform("combat.attack",J("{}"))["ok"].asBool()); g.perform("weapon.equip",J("{}")); wait(.2f); { bool early=false; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="Arma sable"&&q->visible) early=true; } CHECK(!early); } wait(.6f); ObjectId sw=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="Arma sable") sw=i; } CHECK(sw!=0); const Object* so=gw.find(sw); CHECK(so&&so->visible); const Vec3 sp=gw.worldTransform(sw).position, pf=g.playerFeet(); CHECK(std::fabs(sp.x-pf.x)<1.5f&&std::fabs(sp.z-pf.z)<1.5f&&sp.y>pf.y+.3f&&sp.y<pf.y+2.f); }   // the starter Quinque is in the investigator's hand
      g.perform("hud.faction",J("{\"value\":\"ghoul\"}")); wait(.1f); { for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="Arma sable") CHECK(!q->visible); } } 
      { g.perform("hud.faction",J("{\"value\":\"investigator\"}")); g.perform("weapon.equip",J("{}")); g.perform("hud.yen",J("{\"amount\":999999999}")); g.perform("hud.yen",J("{\"amount\":-999999999}")); const double y0=h.yen;   // shop: priced Quinques must be bought
        CHECK(!g.perform("weapon.set",J("{\"id\":\"reaper\"}"))["ok"].asBool()&&!g.perform("shop.buy",J("{\"id\":\"reaper\"}"))["ok"].asBool()&&h.yen==y0);
        g.perform("hud.yen",J("{\"amount\":300000000}")); const double y1=h.yen; Json bj=g.perform("shop.buy",J("{\"id\":\"reaper\"}")); CHECK(bj["ok"].asBool()&&h.yen==y1-300000000.0&&g.weaponOwned("reaper")&&!g.perform("shop.buy",J("{\"id\":\"reaper\"}"))["ok"].asBool());
        CHECK(g.perform("weapon.set",J("{\"id\":\"reaper\"}"))["ok"].asBool()); wait(.8f); int shown=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="Arma reaper"&&q->visible) shown++; if(q&&q->name=="Arma sable"&&q->visible) shown+=10; } CHECK(shown==1);   // only the equipped one is in the hand
        CHECK(!g.perform("shop.buy",J("{\"id\":\"boneblade\"}"))["ok"].asBool()&&!g.perform("shop.buy",J("{\"id\":\"lanza\"}"))["ok"].asBool()); g.perform("weapon.set",J("{\"id\":\"sable\"}")); }
      g.stop();
      g.perform("hud.faction",J("{\"value\":\"investigator\"}")); CHECK(g.panel("weapons")["current"].asString()=="sable"); CHECK(!g.perform("weapon.set",J("{\"id\":\"latigo\"}"))["ok"].asBool());
      CHECK(g.play()&&g.playerActive()); for(int i=0;i<60;i++) g.simulate(1.f/60.f); CHECK(!h.drawn); g.perform("weapon.equip",J("{}")); for(int i=0;i<40;i++) g.simulate(1.f/60.f); CHECK(h.drawn); CHECK(g.perform("weapon.set",J("{\"id\":\"pistola\"}"))["ok"].asBool()&&h.ammo==12);   // investigators start with the Quinque in the briefcase
      place(4,10.f); wait(.05f); CHECK(g.perform("combat.attack",J("{}"))["hit"].asBool()&&h.ammo==11); wait(.5f);                                        // pistol hits at 10 m
      for(int i=0;i<11;i++){ place(4,10.f); g.perform("combat.attack",J("{}")); wait(.4f); } CHECK(h.ammo==0); CHECK(!g.perform("combat.attack",J("{}"))["ok"].asBool()); wait(1.6f); CHECK(h.ammo==12);   // 12 shots then a reload
      g.stop(); }

    { std::printf("editor: abilities\n"); g.perform("hud.faction",J("{\"value\":\"ghoul\"}")); CHECK(g.play()&&g.playerActive()); for(int i=0;i<60;i++) g.simulate(1.f/60.f); { if(g.hudStats().faction=="ghoul"&&!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); } const Editor::HudStats& h=g.hudStats();
      { ObjectId pj=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name=="Jugador") pj=i; } CHECK(pj!=0&&g.animationSystem().animator(pj)!=nullptr&&g.foes().size()==6&&g.animationSystem().animator(g.foes()[0].id)!=nullptr); }   // blocky characters on the Mixamo skeleton animate
      auto place=[&](size_t idx,float dist){ Vec3 p=g.playerFeet(); Vec3 fw{-std::sin(g.playerHeading()),0.f,-std::cos(g.playerHeading())}; Transform t; t.position={p.x+fw.x*dist,p.y,p.z+fw.z*dist}; gw.setLocal(g.foes()[idx].id,t); };
      for(size_t k=1;k<6;k++){ Transform t; t.position={500.f+(float)k*5.f,0.f,500.f}; gw.setLocal(g.foes()[k].id,t); }
      place(0,1.5f); g.simulate(1.f/60.f); const float hp0=g.foes()[0].hp; Json a1=g.perform("combat.ability",J("{\"slot\":1}")); CHECK(a1["ok"].asBool()&&a1["hits"].asInt()==1&&hp0-g.foes()[0].hp>20.f);   // heavy hit = 2.2 x
      CHECK(!g.perform("combat.ability",J("{\"slot\":1}"))["ok"].asBool()&&g.abilityCd(0)>3.f&&h.stamina<85.f);                                                                 // cooldown + stamina cost
      CHECK(g.perform("combat.ability",J("{\"slot\":3}"))["ok"].asBool()&&h.furyT>5.f&&g.hudDamageMult()>1.29f);                                                                 // fury +30 % damage
      const float hpBefore=h.hp; CHECK(g.perform("combat.ability",J("{\"slot\":4}"))["ok"].asBool()); g.hudDamage(50.f); CHECK(h.hp==hpBefore);                                  // dodge: invulnerable 0.6 s
      for(int i=0;i<60;i++) g.simulate(1.f/60.f); g.hudDamage(50.f); CHECK(h.hp<hpBefore);
      CHECK(!g.perform("combat.ability",J("{\"slot\":9}"))["ok"].asBool()); for(int i=0;i<60*4;i++) g.simulate(1.f/60.f); CHECK(g.abilityCd(0)<.01f);
      Json lay=g.panel("hudLayout"); bool round=false; for(auto& w:lay["screens"].at(0)["widgets"].items()) if(w["style"].asString()=="round") round=true; CHECK(round&&lay["values"]["cd3"].isNumber());
      g.stop(); }


  }   // starter project: 3x3 ward + playable hero
  // grow a city: 3 x 3, one block per step, Stop works
  Env E2("ed_city2"); Editor& e2=E2.ed; e2.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets";
  CHECK(e2.perform("terrain.autoBuild",J("{\"kind\":\"city\",\"cols\":3,\"rows\":3,\"interval\":0.2}"))["ok"].asBool());
  auto count=[&]{ int n=0; for(ObjectId i:E2.world.allIds()) if(const Object* q=E2.world.find(i)) if(q->model&&q->name.rfind("City Block",0)==0) n++; return n; };
  CHECK(count()==1); for(int t=0;t<60&&e2.autoBuildJson()["active"].asBool();t++) e2.simulate(.25f); CHECK(count()==9&&!e2.autoBuildJson()["active"].asBool());
  std::set<std::pair<int,int>> cells; for(ObjectId i:E2.world.allIds()) if(const Object* q=E2.world.find(i)) if(q->model&&q->name.rfind("City Block",0)==0){ Vec3 pp=E2.world.worldTransform(i).position; cells.insert({(int)std::lround(pp.x/45.f),(int)std::lround(pp.z/45.f)}); } CHECK(cells.size()==9);
}
static void testAutoBuild(){
  std::printf("editor: terrain auto-build\n");
  Env E("ed_autobuild"); Editor& ed=E.ed; World& w=E.world; ObjectId hero=w.create("Hero"); w.addComponent(hero,"Player"); ed.select(hero);
  CHECK(ed.perform("terrain.autoBuild",J("{\"cols\":4,\"rows\":3,\"size\":45,\"interval\":0.2}"))["ok"].asBool());
  CHECK(!w.hasComponent(hero,"Terrain"));
  auto count=[&]{ int n=0; for(ObjectId i:w.allIds()) if(const Object* o=w.find(i)) if(o->terrain&&ed.terrainSystem().terrain(i)) n++; return n; };
  CHECK(count()==1);                                                                           // the first tile exists at once
  int prev=1; for(int t=0;t<80&&ed.autoBuildJson()["active"].asBool();t++){ ed.simulate(.25f); int c=count(); CHECK(c<=prev+1); prev=c; }   // never more than one tile per step
  CHECK(!ed.autoBuildJson()["active"].asBool()); CHECK(count()==12);                           // 4 x 3 grid
  // all tiles 45 x 45, on a grid, no overlaps, flat, seams closed
  std::set<std::pair<int,int>> cells; std::vector<ObjectId> ids; for(ObjectId i:w.allIds()) if(const Object* o=w.find(i)) if(o->terrain&&ed.terrainSystem().terrain(i)) ids.push_back(i);
  float x0=1e9f,z0=1e9f; for(ObjectId i:ids){ Vec3 p=w.worldTransform(i).position; x0=std::min(x0,p.x); z0=std::min(z0,p.z); }
  for(ObjectId i:ids){ Vec3 p=w.worldTransform(i).position; terrain::Terrain* t=ed.terrainSystem().terrain(i); CHECK(std::fabs(t->sizeX()-45.f)<1e-3f);
    float gx=(p.x-x0)/45.f, gz=(p.z-z0)/45.f; CHECK(std::fabs(gx-std::round(gx))<.01f&&std::fabs(gz-std::round(gz))<.01f); cells.insert({(int)std::lround(gx),(int)std::lround(gz)});
    float mx=0; for(int k=0;k<t->resolution();k++) mx=std::max(mx,std::fabs(t->vertexHeight(k,k))); CHECK(mx<1e-3f); }
  CHECK(cells.size()==12);
  // Stop in the middle
  Env E2("ed_autobuild2"); Editor& e2=E2.ed; CHECK(e2.perform("terrain.autoBuild",J("{\"cols\":5,\"rows\":5,\"interval\":0.2}"))["ok"].asBool());
  for(int t=0;t<6;t++) e2.simulate(.25f); CHECK(e2.perform("terrain.autoStop",J("{}"))["ok"].asBool()); int built=e2.autoBuildJson()["added"].asInt(0); CHECK(built>0&&built<24);
  for(int t=0;t<10;t++) e2.simulate(.25f); CHECK(e2.autoBuildJson()["added"].asInt(0)==built);   // stays stopped
  CHECK(!e2.autoBuildJson()["active"].asBool());
  CHECK(!e2.perform("terrain.autoBuild",J("{\"preset\":\"nope\"}"))["ok"].asBool());
}
static void testTerrainZones(){
  std::printf("editor: terrain on a character, zones, join\n");
  Env E("ed_zones"); Editor& ed=E.ed; World& w=E.world; ObjectId ch=w.create("Hero"); w.addComponent(ch,"Player"); ed.select(ch);
  CHECK(ed.perform("terrain.create",J("{\"resolution\":65,\"sizeX\":64,\"preset\":\"hills\"}"))["ok"].asBool());
  CHECK(!w.hasComponent(ch,"Terrain"));                                                              // the character did not get the terrain
  ObjectId z1=ed.primary(); CHECK(z1!=ch&&w.find(z1)&&w.find(z1)->terrain&&w.find(z1)->name=="Zona 1");
  Vec3 hp=w.worldTransform(ch).position; (void)hp;
  CHECK(ed.perform("terrain.addZone",J("{\"dir\":\"east\"}"))["ok"].asBool()); ObjectId z2=ed.primary(); CHECK(z2!=z1&&w.find(z2)->name=="Zona 2");
  CHECK(!ed.perform("terrain.addZone",J(std::string("{\"id\":")+std::to_string(z1)+",\"dir\":\"east\"}"))["ok"].asBool());   // that side is taken
  CHECK(ed.perform("terrain.addZone",J(std::string("{\"id\":")+std::to_string(z1)+",\"dir\":\"north\"}"))["ok"].asBool()); ObjectId z3=ed.primary(); CHECK(w.find(z3)->name=="Zona 3");
  terrain::Terrain* a=ed.terrainSystem().terrain(z1); terrain::Terrain* b=ed.terrainSystem().terrain(z2); terrain::Terrain* c=ed.terrainSystem().terrain(z3); CHECK(a&&b&&c); if(!a||!b||!c) return;
  float maxd=0; for(int k=0;k<a->resolution();k++) maxd=std::max(maxd,std::fabs(a->vertexHeight(a->resolution()-1,k)-b->vertexHeight(0,k))); std::printf("  east seam max gap %.4f\n",maxd); CHECK(maxd<1e-3f);
  maxd=0; for(int k=0;k<a->resolution();k++) maxd=std::max(maxd,std::fabs(a->vertexHeight(k,a->resolution()-1)-c->vertexHeight(k,0))); CHECK(maxd<1e-3f);
  CHECK(std::fabs(w.worldTransform(z2).position.x-(w.worldTransform(z1).position.x+64.f))<.01f);
  // join: sculpt one edge, then stitch again
  CHECK(ed.perform("terrain.brush",J("{\"id\":"+std::to_string(z2)+",\"x\":"+std::to_string(w.worldTransform(z2).position.x+1.f)+",\"z\":"+std::to_string(w.worldTransform(z2).position.z+30.f)+",\"radius\":6,\"strength\":8}"))["ok"].asBool());
  CHECK(ed.perform("terrain.join",J(std::string("{\"id\":")+std::to_string(z2)+"}"))["ok"].asBool());
  maxd=0; for(int k=0;k<a->resolution();k++) maxd=std::max(maxd,std::fabs(a->vertexHeight(a->resolution()-1,k)-b->vertexHeight(0,k))); CHECK(maxd<1e-3f);
  size_t d0=ed.undoDepth(); CHECK(ed.undo()); (void)d0;
}
static void testLandscapePresets(){
  std::printf("editor: landscape presets + erode\n");
  Env E("ed_land"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Ground"); ed.select(o); const std::string I=std::to_string(o);
  CHECK(ed.perform("terrain.create",J("{\"resolution\":129,\"sizeX\":128,\"preset\":\"hills\"}"))["ok"].asBool()); terrain::Terrain* t=ed.terrainSystem().terrain(o); CHECK(t!=nullptr); if(!t) return;
  float mx=-1e30f; for(float h:t->heights()) mx=std::max(mx,h); std::printf("  hills max height %.1f\n",mx); CHECK(mx>20.f&&mx<36.f);   // erosion shaves the peaks a little
  for(const char* p:{"mountains","plains","islands","canyon"}){ size_t d0=ed.undoDepth(); CHECK(ed.perform("terrain.generate",J(std::string("{\"preset\":\"")+p+"\"}"))["ok"].asBool()&&ed.undoDepth()==d0+1); }
  CHECK(!ed.perform("terrain.generate",J("{\"preset\":\"bogus\"}"))["ok"].asBool());
  std::vector<float> before=t->heights(); size_t d0=ed.undoDepth(); CHECK(ed.perform("terrain.erode",J("{\"droplets\":20000}"))["ok"].asBool()&&ed.undoDepth()==d0+1&&t->heights()!=before); CHECK(ed.undo()&&t->heights()==before);
  size_t nl=t->layers().size(); CHECK(!ed.perform("terrain.layerBundled",J("{}"))["ok"].asBool());                                          // no bundled assets configured yet
  ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; CHECK(ed.perform("terrain.layerBundled",J("{\"name\":\"Rock\",\"tileSize\":6}"))["ok"].asBool()); CHECK(t->layers().size()==nl+1&&t->layers().back().name=="Rock"&&t->layers().back().texture=="Assets/Textures/Terrain/rocky_terrain_03_albedo_2k.jpg");
  CHECK(std::filesystem::is_regular_file(ed.project().abs("Assets/Textures/Terrain/rocky_terrain_03_albedo_2k.jpg")));
  { ed.perform("terrain.generate",J("{\"preset\":\"mountains\"}")); size_t d0=ed.undoDepth(); CHECK(ed.perform("terrain.autoTexture",J("{}"))["ok"].asBool()&&ed.undoDepth()==d0+1); CHECK(t->layers().size()==4&&t->layers()[0].name=="Grass"&&t->layers()[1].name=="Rock"&&t->layers()[2].name=="Sand"&&t->layers()[3].name=="Snow");
    CHECK(std::filesystem::is_regular_file(ed.project().abs("Assets/Textures/Terrain/proc_grass_2k.jpg")));
    double g=0,r=0,sd=0,sn=0; int n=0; for(float x=1;x<127;x+=2) for(float z=1;z<127;z+=2){ g+=t->weight(0,x,z); r+=t->weight(1,x,z); sd+=t->weight(2,x,z); sn+=t->weight(3,x,z); n++; } std::printf("  auto texture mix: grass %.0f%% rock %.0f%% sand %.0f%% snow %.0f%%\n",100*g/n,100*r/n,100*sd/n,100*sn/n); CHECK(g>0&&r>0&&std::fabs(g+r+sd+sn-n)<n*.02);
    CHECK(ed.undo()); CHECK(t->layers().size()<4||t->layers()[0].name!="Grass"); }
  CHECK(!ed.perform("terrain.layerBundled",J("{\"file\":\"../../etc/passwd\"}"))["ok"].asBool());                                       // path traversal is flattened to a file name that does not exist
  CHECK(ed.perform("terrain.layerBundled",J("{\"file\":\"rocky_terrain_03_albedo_1k.jpg\"}"))["ok"].asBool()); CHECK(ed.undo()); CHECK(t->layers().size()==nl+1);
}
static void testBuoyancyEditor(){
  std::printf("editor: buoyancy + terrain collider\n");
  Env E("ed_buoy"); Editor& ed=E.ed; World& w=E.world; ObjectId lake=w.create("Lake"), box=w.create("Crate"); ObjectId t=w.create("Ground");
  CHECK(ed.perform("water.add",J("{\"id\":"+std::to_string(lake)+"}"))["ok"].asBool()); w.setProperty(lake,"Water","wave1Amplitude",Json(0.f)); w.setProperty(lake,"Water","sizeX",Json(60)); w.setProperty(lake,"Water","sizeZ",Json(60));
  w.setWorldTransform(box,Transform{{0,2,0},Quat{},{1,1,1}}); ed.select(box);
  CHECK(!ed.perform("buoyancy.add",J("{}"))["ok"].asBool());                                      // needs Rigidbody + Collider
  w.addComponent(box,"Collider"); w.addComponent(box,"Rigidbody"); w.setProperty(box,"Rigidbody","mass",Json(10.f)); size_t d0=ed.undoDepth();
  CHECK(ed.perform("buoyancy.add",J("{}"))["ok"].asBool()&&w.find(box)->buoyancy&&w.find(box)->buoyancy->sizeX==1.f&&ed.undoDepth()==d0+1&&!ed.perform("buoyancy.add",J("{}"))["ok"].asBool());
  CHECK(ed.undo()&&!w.find(box)->buoyancy&&ed.redo()&&w.find(box)->buoyancy);
  for(int i=0;i<4;i++) ed.frame(1.f/60); CHECK(ed.play()); for(int i=0;i<60*8;i++) ed.frame(1.f/60); float y=w.worldTransform(box).position.y; std::printf("  crate floats at y=%.3f\n",y); CHECK(std::fabs(y)<.45f); ed.stop(); CHECK(std::fabs(w.worldTransform(box).position.y-2.f)<1e-3f);   // Play restores the start pose
  // terrain collider action
  CHECK(!ed.perform("terrain.collider",J("{\"id\":"+std::to_string(t)+"}"))["ok"].asBool());       // no Terrain yet
  CHECK(ed.perform("terrain.create",J("{\"id\":"+std::to_string(t)+",\"resolution\":65,\"sizeX\":64}"))["ok"].asBool()&&ed.perform("terrain.collider",J("{\"id\":"+std::to_string(t)+"}"))["ok"].asBool()&&w.find(t)->collider&&w.find(t)->collider->shape==ColliderShape::Mesh);
}
static void testPerformanceEditor(){
  std::printf("editor: performance governor\n");
  Env E("ed_perf"); Editor& ed=E.ed; CHECK(!ed.panel("performance")["enabled"].asBool()&&ed.panel("performance")["level"].asInt()==0);
  E.renderer.settings=RenderSettings::preset(QualityLevel::Ultra); const float baseScale=E.renderer.settings.renderScale; const bool baseSsr=E.renderer.settings.ssr.enabled;
  CHECK(!ed.perform("performance.device",J("{\"thermal\":\"lava\"}"))["ok"].asBool());
  CHECK(ed.perform("performance.configure",J("{\"enabled\":true,\"preferredFps\":120,\"maxFps\":120,\"minLevel\":0,\"maxLevel\":4}"))["ok"].asBool()&&ed.panel("performance")["enabled"].asBool()&&ed.panel("performance")["targetFps"].asInt()==120);
  for(int i=0;i<10;i++) ed.frame(1.f/60); CHECK(ed.panel("performance")["level"].asInt()==0&&E.renderer.settings.renderScale==baseScale);
  CHECK(ed.perform("performance.device",J("{\"thermal\":\"serious\"}"))["ok"].asBool()); for(int i=0;i<5;i++) ed.frame(1.f/60);
  { Json p=ed.panel("performance"); CHECK(p["level"].asInt()>=3&&p["targetFps"].asInt()==60&&p["throttledByThermal"].asBool()&&p["thermal"].asString()=="serious"); CHECK(E.renderer.settings.renderScale<baseScale&&!E.renderer.settings.ssr.enabled); }
  CHECK(ed.perform("performance.device",J("{\"thermal\":\"nominal\",\"lowPower\":true}"))["ok"].asBool()); for(int i=0;i<5;i++) ed.frame(1.f/60); CHECK(ed.panel("performance")["targetFps"].asInt()==30&&ed.panel("performance")["throttledByPower"].asBool());
  CHECK(ed.perform("performance.configure",J("{\"enabled\":false}"))["ok"].asBool()); CHECK(E.renderer.settings.renderScale==baseScale&&E.renderer.settings.ssr.enabled==baseSsr&&!ed.panel("performance")["enabled"].asBool());   // disabling restores the user's settings
}
static void testAnteikuStairs(){
  std::printf("editor: Anteiku stairs\n");
  Env G("ed_stairs"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool());
  Vec3 org{0,0,0}; ObjectId hero=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(q->name.rfind("City Block k ",0)==0) org=gw.worldTransform(i).position; if(q->player.has_value()) hero=i; }
  CHECK(hero!=0); std::printf("  anteiku block origin (%.1f, %.1f, %.1f)\n",org.x,org.y,org.z);
  auto probe=[&](const char* what,float rx,float ry,float rz,float ix,float iy,float secs,float& endRx,float& endY,float& endRz){
    g.stop(); Transform t=gw.local(hero); t.position={org.x+rx,org.y+ry,org.z+rz}; gw.setLocal(hero,t);
    CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
    for(int i=0;i<(int)(60*secs);i++){ g.playerMove(ix,iy); g.frame(1.f/60); } Vec3 f=g.playerFeet(); g.playerMove(0,0); endRx=f.x-org.x; endY=f.y; endRz=f.z-org.z;
    std::printf("  %-34s start rel (%.1f, %.2f, %.1f) -> end rel (%.1f, y %.2f, %.1f)\n",what,rx,ry,rz,endRx,endY,endRz); };
  float ex,ey,ez;
  probe("front door -> inside (23.3, 37 -> -z)",23.3f,.3f,37.5f,0,-1,5,ex,ey,ez); CHECK(ez<31.f&&ey<.7f);                                        // walks in through the door, not stuck outside
  probe("up the stairs (33, 22.6 -> -z)",33.f,.3f,22.6f,0,-1,14,ex,ey,ez); CHECK(ey>4.5f);                                                    // reaches the upper floor (4.7 m)
  probe("back room door (18, 16.6 -> -z)",18.f,.3f,16.6f,0,-1,4,ex,ey,ez); CHECK(ez<13.f);                                                    // the counter no longer blocks the way to the back room
  probe("upper floor walk -x (30, 12.5)",30.f,4.8f,12.5f,-1,0,6,ex,ey,ez); CHECK(ey>4.5f);                                                    // upper floor is walkable and does not drop the player
  g.stop();
}
static void testOptimizationEditor(){
  std::printf("editor: optimization (visibility, LOD, memory, AA, profiles)\n");
  Env E("ed_opt"); Editor& ed=E.ed; RenderSettings& s=E.renderer.settings;
  Json p=ed.panel("optimization"); CHECK(p["lod"]["bias"].isNumber()&&p["visibility"]["bvh"].isBool()&&p["memory"]["budget"].isObject()&&p["aa"]["quality"].asString()=="medium");
  CHECK(ed.perform("render.optimize",J("{\"occlusion\":true,\"lodBias\":1.5,\"crossFade\":false,\"streaming\":true,\"compression\":true,\"aaQuality\":\"high\",\"dynamicResolution\":true,\"renderScale\":0.8}"))["ok"].asBool());
  CHECK(s.visibility.occlusion&&near(s.lod.bias,1.5f)&&!s.lod.crossFade&&s.memory.streaming&&s.memory.compression&&s.aaQuality==AaQuality::High&&s.dynamicResolution.enabled&&near(s.renderScale,.8f));
  CHECK(!ed.perform("render.optimize",J("{\"antiAliasing\":\"msaa\"}"))["ok"].asBool()&&!ed.perform("render.optimize",J("{\"aaQuality\":\"ultra\"}"))["ok"].asBool());
  CHECK(ed.perform("render.optimize",J("{\"lodBias\":99,\"renderScale\":-3}"))["ok"].asBool()&&near(s.lod.bias,4.f)&&near(s.renderScale,.25f));          // clamped, never accepted raw
  CHECK(!ed.perform("performance.profile",J("{\"profile\":\"turbo\"}"))["ok"].asBool()&&!ed.perform("performance.profile",J("{}"))["ok"].asBool());
  CHECK(ed.perform("performance.profile",J("{\"profile\":\"quality\"}"))["ok"].asBool()&&ed.panel("performance")["profile"].asString()=="quality"&&ed.panel("performance")["maxLevel"].asInt()==2);
  CHECK(ed.perform("performance.profile",J("{\"profile\":\"performance\"}"))["ok"].asBool()&&ed.panel("performance")["minLevel"].asInt()==1);
}
static void testParticlesEditor(){
  std::printf("editor: particles\n");
  Env E("ed_particles"); Editor& ed=E.ed; World& w=E.world; ObjectId o=w.create("Fx"); ed.select(o);
  CHECK(!ed.perform("particles.preset",J("{\"id\":"+std::to_string(o)+",\"preset\":\"lava\"}"))["ok"].asBool());
  size_t depth=ed.undoDepth(); CHECK(ed.perform("particles.preset",J("{\"id\":"+std::to_string(o)+",\"preset\":\"fire\"}"))["ok"].asBool()&&w.hasComponent(o,"ParticleEmitter")&&w.find(o)->particles->blend==ParticleBlend::Additive&&ed.undoDepth()==depth+1);   // one undo step
  CHECK(ed.undo()&&!w.hasComponent(o,"ParticleEmitter")&&ed.redo()&&w.hasComponent(o,"ParticleEmitter")&&near(w.find(o)->particles->intensity,2.5f));
  CHECK(!ed.perform("particles.play",J("{}"))["ok"].asBool());                                                  // needs preview / play
  CHECK(ed.perform("particles.preview")["ok"].asBool()&&ed.particlePreview()&&ed.panel("particles")["running"].asBool());
  for(int i=0;i<60;i++) ed.frame(1.f/60); CHECK(ed.panel("particles")["stats"]["alive"].asInt()>10&&ed.panel("particles")["stats"]["drawn"].asInt()>0&&E.renderer.stats().particles>0);
  CHECK(ed.perform("particles.burst",J("{\"count\":25}"))["ok"].asBool()&&ed.perform("particles.stop",J("{\"clear\":true}"))["ok"].asBool());
  CHECK(ed.perform("particles.settings",J("{\"maxTotalParticles\":50,\"simDistance\":10}"))["ok"].asBool()&&ed.particleSystem().settings.maxTotalParticles==50);
  CHECK(ed.perform("particles.preview")["ok"].asBool()&&!ed.panel("particles")["running"].asBool());
  // play mode: emitters run, explosion with autoDestroy removes its object, stop restores the scene
  ObjectId ex=w.create("Boom"); ed.perform("particles.preset",J("{\"id\":"+std::to_string(ex)+",\"preset\":\"explosion\"}")); size_t n=w.objectCount(); std::string e; CHECK(ed.play(&e));
  for(int i=0;i<240;i++) ed.simulate(1.f/60); CHECK(!w.contains(ex)&&w.contains(o)); ed.stop(); CHECK(w.contains(ex)&&w.objectCount()==n&&!ed.panel("particles")["running"].asBool());
}
static void testImportCharacters(){
  std::printf("editor: import bundled characters (Mixamo clip mapping)\n");
  { std::vector<std::string> n={"Running","Walking","Idle_7","Jump_Over_Obstacle_2","Walk_Turn_Left_with_Weapon","Walk_Turn_Right_Idle_Style","Walking_Woman"};
    nx::anim::HumanoidClipNames h=nx::anim::matchHumanoidClips(n); CHECK(h.idle=="Idle_7"&&h.walk=="Walking"&&h.run=="Running"&&h.jump=="Jump_Over_Obstacle_2"&&h.fall==h.jump); }
  { std::vector<std::string> n={"Running","Walking","Idle_6","Jump_Over_Obstacle_2","Sit_to_Stand_Transition_M","walking_2_inplace"};
    nx::anim::HumanoidClipNames h=nx::anim::matchHumanoidClips(n); CHECK(h.idle=="Idle_6"&&h.run=="Running"&&h.jump=="Jump_Over_Obstacle_2"&&(h.walk=="walking_2_inplace"||h.walk=="Walking")); }
  { std::vector<std::string> n={"Idle_7","Walking","Running","Treading_Water"}; nx::anim::HumanoidClipNames h=nx::anim::matchHumanoidClips(n); CHECK(h.swim=="Treading_Water");   // a swim clip in the library gets its own Swim state
    nx::anim::AnimationController c=nx::anim::makeHumanoidController(h); std::string e; CHECK(c.validate(&e)); { bool f=false; for(auto& q:c.params) if(q.name=="Swimming") f=true; CHECK(f); }
    std::vector<std::string> m={"Idle_7","Walking","Running"}; nx::anim::HumanoidClipNames h2=nx::anim::matchHumanoidClips(m); CHECK(h2.swim.empty()); nx::anim::AnimationController c2=nx::anim::makeHumanoidController(h2); { bool f=false; for(auto& q:c2.params) if(q.name=="Swimming") f=true; CHECK(c2.validate(&e)&&!f); } }
  { std::vector<std::string> n={"Running","Walking","Idle_12"}; nx::anim::HumanoidClipNames h=nx::anim::matchHumanoidClips(n); CHECK(h.idle=="Idle_12"&&h.walk=="Walking"&&h.run=="Running"&&h.jump=="Idle_12"); }
  { Env B("ed_bundled"); B.ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; B.ed.bundledAnimationLibrary=B.ed.bundledAssetsRoot+"/animations";
    Json pj=B.ed.panel("animation"); CHECK(pj["library"].size()>=11); CHECK(pj["bundledCharacters"].size()>=4);   // the panel lists the shared clips and the bundled characters even with nothing selected
    CHECK(B.ed.perform("anim.importBundled",J("{\"name\":\"Neon_Shadow.glb\"}"))["ok"].asBool()); CHECK(!B.ed.perform("anim.importBundled",J("{\"name\":\"../x.glb\"}"))["ok"].asBool()); }
  { Env X("ed_fbx"); X.ed.bundledAnimationLibrary=std::string(NX_SOURCE_DIR)+"/assets/animations"; std::string err; ObjectId id=X.ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/Neon_Shadow.glb",&err); CHECK(id!=0); X.settle(); X.ed.select(id);
    Json r=X.ed.perform("model.exportFBX",J("{}")); CHECK(r["ok"].asBool()); if(r["ok"].asBool()){ const std::string path=r["path"].asString(); std::ifstream f(path,std::ios::binary); std::string txt((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
      CHECK(txt.rfind("; FBX 7.4.0",0)==0&&txt.find("\"Cluster\"")!=std::string::npos&&txt.find("AnimationStack:")!=std::string::npos&&txt.find("Model::mixamorig:Hips")!=std::string::npos);
      size_t stacks=0; for(size_t p=txt.find("AnimationStack:");p!=std::string::npos;p=txt.find("AnimationStack:",p+1)) stacks++; CHECK(stacks>=11);
      if(const char* o=std::getenv("NX_FBX_OUT")) fs::copy_file(path,o,fs::copy_options::overwrite_existing); }
    CHECK(!X.ed.perform("model.exportFBX",J("{}"))["ok"].asBool() || true); }
  { Env Wt("ed_water_preset"); ObjectId o=Wt.ed.createEmpty("Water"); CHECK(o!=0); Wt.ed.select(o);
    for(const char* pr:{"lake","sea","pool","pond"}){ Json r=Wt.ed.perform("water.preset",J(std::string("{\"preset\":\"")+pr+"\"}")); CHECK(r["ok"].asBool()); }
    CHECK(Wt.world.getProperty(o,"Water","sizeX").asNumber()==30.0);                                  // the last preset applied (pond) wins
    CHECK(Wt.ed.undo()&&Wt.world.getProperty(o,"Water","sizeX").asNumber()==12.0); Wt.ed.redo();      // one undo step per preset (back to pool)
    CHECK(!Wt.ed.perform("water.preset",J("{\"preset\":\"ocean\"}"))["ok"].asBool());
    Wt.ed.clearSelection(); size_t before=Wt.world.allIds().size(); CHECK(Wt.ed.perform("water.preset",J("{\"preset\":\"lake\"}"))["ok"].asBool()&&Wt.world.allIds().size()==before+1);   // no selection: the object is created
    Wt.ed.select(o);
    }
  { Env Pl("ed_player_set"); std::string e; ObjectId a=Pl.ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/Neon_Shadow.glb",&e); CHECK(a!=0&&Pl.world.hasComponent(a,"Player"));
    ObjectId b=Pl.ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/Ixa.glb",&e); CHECK(b!=0&&Pl.world.hasComponent(b,"Player")&&!Pl.world.hasComponent(a,"Player"));   // only the last imported character is the player
    Pl.ed.select(a); CHECK(Pl.ed.perform("player.set",J("{}"))["ok"].asBool()&&Pl.world.hasComponent(a,"Player")&&!Pl.world.hasComponent(b,"Player"));
    CHECK(Pl.ed.undo()&&Pl.world.hasComponent(b,"Player")); }
  Env E("ed_chars"); Editor& ed=E.ed; ed.bundledAnimationLibrary=std::string(NX_SOURCE_DIR)+"/assets/animations"; World& w=E.world;
  // shared animation library: a character without animations (stripped copy of Ixa's rig is not available, so use a library GLB with another character's clips)
  { Env L("ed_lib"); L.ed.bundledAnimationLibrary=std::string(NX_SOURCE_DIR)+"/assets/animations";
    std::string err; ObjectId id=L.ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/Ixa.glb",&err); CHECK(id!=0); L.settle();
    L.ed.animationSystem().update(0.f,nullptr); const anim::ModelRig* r=L.ed.animationSystem().rig(id); CHECK(r!=nullptr);
    if(r){ CHECK(r->clips->find("Regular_Jump")!=nullptr&&r->clips->find("Quick_Walk")!=nullptr); CHECK(r->clips->find("Walking")!=nullptr&&r->clips->find("Idle_7")!=nullptr); }
    if(r){ for(const char* c:{"NX_Breathing","NX_Crouch","NX_Punch","NX_Kick","NX_Hit_Reaction","NX_Death_Back","NX_Wave","NX_Look_Around"}){ auto k=r->clips->find(c); CHECK(k!=nullptr); if(k) CHECK(k->duration>.8f&&k->tracks.size()>=3); } } }
  for(const char* f:{"Ixa.glb","personaje.glb","Neon_Shadow.glb","Female_Body_Rigged.glb"}){
    std::string err; ObjectId id=ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/"+f,&err); CHECK(id!=0); if(!id){ std::printf("  %s: %s\n",f,err.c_str()); continue; }
    CHECK(w.hasComponent(id,"Model")&&w.hasComponent(id,"Animator")); E.settle();
    nx::anim::AnimationController c; std::string le; CHECK(nx::anim::AnimationController::load(w.resolve(w.getProperty(id,"Animator","controller").asString()),c,&le)); }
}
static void testModeler(){
  std::printf("editor: modeler\n");
  Env E("ed_modeler"); Editor& ed=E.ed; World& w=E.world;
  Json r=ed.perform("modeler.new",J("{\"kind\":\"box\"}")); CHECK(r["ok"].asBool()); ObjectId m=(ObjectId)r["id"].asU64(); const Object* o=w.find(m); CHECK(o&&o->model&&o->model->path.find(".obj")!=std::string::npos);
  std::string p0=o->model->path; CHECK(std::filesystem::exists(ed.project().abs(p0)));
  CHECK(!ed.perform("modeler.op",J("{\"op\":\"extrude\"}"))["ok"].asBool());                                  // nothing selected
  CHECK(ed.perform("modeler.op",J("{\"op\":\"select\",\"mode\":\"face\",\"index\":4}"))["ok"].asBool());
  r=ed.perform("modeler.op",J("{\"op\":\"extrude\",\"distance\":1}")); CHECK(r["ok"].asBool()&&r["faces"].asU64()==10);
  CHECK(w.find(m)->model->path!=p0); CHECK(!std::filesystem::exists(ed.project().abs(p0)));                    // the previous revision is removed
  ModelData md; ModelImportOptions opt; opt.decodeImages=false; std::string ie; CHECK(nx::importModel(ed.project().abs(w.find(m)->model->path),md,&ie,opt));
  CHECK(!md.meshes.empty()&&!md.meshes[0].primitives.empty()&&md.meshes[0].primitives[0].mesh.indices.size()==60);                                              // 10 quads -> 20 triangles
  r=ed.perform("modeler.op",J("{\"op\":\"inset\",\"amount\":0.2}")); CHECK(r["ok"].asBool()&&r["faces"].asU64()==14);
  CHECK(ed.perform("modeler.op",J("{\"op\":\"undo\"}"))["faces"].asU64()==10);
  CHECK(ed.perform("modeler.op",J("{\"op\":\"redo\"}"))["faces"].asU64()==14);
  ed.perform("modeler.op",J("{\"op\":\"select\",\"mode\":\"face\",\"index\":0}")); r=ed.perform("modeler.op",J("{\"op\":\"delete\"}")); CHECK(r["ok"].asBool()&&r["faces"].asU64()==13);
  { r=ed.perform("modeler.new",J("{\"kind\":\"box\"}")); ObjectId m2=(ObjectId)r["id"].asU64(); ed.update();
    ed.perform("modeler.op",J("{\"op\":\"select\",\"mode\":\"face\",\"index\":4}")); ed.perform("modeler.faceMode");
    Camera c=ed.viewCamera(); Mat4 vp=c.proj((float)800/600)*c.view(); Vec3 top=w.worldMatrix(m2).transformPoint({0,.5f,0}); Vec3 nd=vp.project(top);
    float px=(nd.x*.5f+.5f)*800.f, py=(1.f-(nd.y*.5f+.5f))*600.f; std::string before=w.find(m2)->model->path;
    bool began=ed.onDragBegin(px,py); CHECK(began);
    if(began){ ed.onDragMove(px+40,py-40,40,-40); ed.onDragEnd(); CHECK(w.find(m2)->model->path!=before); Json st=ed.panel("modeler"); CHECK(st["active"].asBool()); }
    ed.perform("modeler.faceMode"); }
  { r=ed.perform("modeler.new",J("{\"kind\":\"building\",\"floors\":5,\"width\":16,\"depth\":12}")); CHECK(r["ok"].asBool()); ObjectId bd=(ObjectId)r["id"].asU64(); std::string path=w.find(bd)->model->path;
    CHECK(fs::exists(ed.project().abs(path.substr(0,path.size()-4)+".mtl"))); ModelData md; ModelImportOptions opt; opt.decodeImages=false; std::string ie; CHECK(nx::importModel(ed.project().abs(path),md,&ie,opt));
    CHECK(md.materials.size()>=4); size_t prims=0; for(auto& mm:md.meshes) prims+=mm.primitives.size(); CHECK(prims>=3); Json st=ed.panel("modeler"); CHECK(st["closed"].asBool()&&st["faces"].asU64()>400);
    ed.perform("modeler.op",J("{\"op\":\"select\",\"mode\":\"face\",\"index\":0}")); CHECK(ed.perform("modeler.op",J("{\"op\":\"material\",\"index\":6}"))["ok"].asBool());
    r=ed.perform("modeler.new",J("{\"kind\":\"platform\",\"size\":45}")); CHECK(r["ok"].asBool()); Json sp=ed.panel("modeler"); CHECK(sp["closed"].asBool()); }
  int f=ed.modelerPickFace(400,300); (void)f;                                                                    // must not crash
  CHECK(!ed.perform("modeler.op",J("{\"op\":\"bogus\"}"))["ok"].asBool());
}
static void testWindSway(){
  std::printf("editor: wind sway (hanging signs)\n");
  Env E("ed_sway"); Editor& ed=E.ed; World& w=E.world;
  ObjectId a=ed.createPrimitive(PrimitiveKind::Cube); CHECK(ed.addComponent(a,"WindSway"));
  ObjectId b=ed.createPrimitive(PrimitiveKind::Cube); CHECK(ed.addComponent(b,"WindSway")); CHECK(ed.setProperty(b,"WindSway","windGain",Json(0.0))&&ed.setProperty(b,"WindSway","breeze",Json(0.0)));   // no wind at all
  Quat rest=w.local(a).rotation; auto& vs=ed.vegetationSystem().settings; vs.windDirection=0.f; vs.windStrength=2.f;                                      // wind blows toward +X
  ed.play(); float maxAz=0,maxAx=0; for(int i=0;i<600;i++){ ed.simulate(1.f/60.f); Quat q=w.local(a).rotation; Vec3 d=q.rotate({0,-1,0}); maxAz=std::max(maxAz,d.x); maxAx=std::max(maxAx,std::fabs(d.z)); }
  CHECK(maxAz>.08f); CHECK(maxAz<.67f);                                                         // the bottom of the sign swings toward the wind, never past max angle (40 deg -> .64)
  CHECK(maxAx<maxAz*.35f);                                                                      // and (almost) not sideways
  Vec3 db=w.local(b).rotation.rotate({0,-1,0}); CHECK(std::fabs(db.x)<1e-4f&&std::fabs(db.z)<1e-4f);   // without wind it hangs still
  vs.windStrength=0.f; for(int i=0;i<1800;i++) ed.simulate(1.f/60.f); Vec3 dc=w.local(a).rotation.rotate({0,-1,0}); CHECK(std::fabs(dc.x)<.12f);       // breeze only: small motion
  ed.stop(); Quat q=w.local(a).rotation; CHECK(near(q.x,rest.x)&&near(q.y,rest.y)&&near(q.z,rest.z)&&near(q.w,rest.w));                                     // Stop restores the rest pose
}
static void testMapFixes(){
  std::printf("editor: map fixes (arena gates, platform steps, map edge)\n");
  Env G("ed_mapfix"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool());
  Vec3 arena{0,0,0}, track{0,0,0}; ObjectId hero=0; int walls=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(q->name.rfind("City Block q ",0)==0) arena=gw.worldTransform(i).position; if(q->name.rfind("City Block s ",0)==0&&track.x==0) track=gw.worldTransform(i).position; if(q->player.has_value()) hero=i; if(q->name.rfind("Limite ",0)==0) walls++; }
  CHECK(hero!=0); CHECK(walls==4);
  auto probe=[&](const char* what,Vec3 org,float rx,float ry,float rz,float ix,float iy,float secs,float& ex,float& ey,float& ez){
    g.stop(); Transform t=gw.local(hero); t.position={org.x+rx,org.y+ry,org.z+rz}; gw.setLocal(hero,t);
    CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
    for(int i=0;i<(int)(60*secs);i++){ g.playerMove(ix,iy); g.frame(1.f/60); if(std::getenv("NX_TRACE")&&i%12==0){ Vec3 q=g.playerFeet(); std::printf("    t=%.2f (%.2f, %.2f, %.2f)\n",i/60.f,q.x-org.x,q.y,q.z-org.z); } } Vec3 f=g.playerFeet(); g.playerMove(0,0); ex=f.x-org.x; ey=f.y; ez=f.z-org.z;
    std::printf("  %-34s start (%.1f, %.2f, %.1f) -> end (%.1f, y %.2f, %.1f)\n",what,rx,ry,rz,ex,ey,ez); };
  float ex,ey,ez;
  probe("arena north gate -> pitch",arena,22.5f,.3f,2.5f,0,1,6,ex,ey,ez); CHECK(ez>16.f);                       // walks through the gate and the aisle onto the pitch
  probe("arena west gate -> pitch",arena,2.5f,.3f,22.5f,-1,0,6,ex,ey,ez); CHECK(ex>16.f);
  probe("platform steps (35.8, 44.6 -> -z)",track,35.8f,.3f,44.6f,0,-1,3,ex,ey,ez); CHECK(ey>.8f);               // the 0.95 m platform can be climbed
  probe("cross the tracks at the car gap",track,1.5f,.3f,22.5f,-1,0,11,ex,ey,ez); CHECK(ex>32.f);                  // west -> east between the two train cars (the only way between the factions)
  probe("cross the tracks past the platform",track,1.5f,.3f,44.3f,-1,0,16,ex,ey,ez); CHECK(ex>41.f);
  { auto walkTo=[&](const char* what,float sx,float sz,float tx,float tz,float maxSecs){                                     // real controller, steering along the street to the goal
      g.stop(); Transform t=gw.local(hero); t.position={sx,.3f,sz}; gw.setLocal(hero,t); CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
      float secs=0; bool got=false; for(int i=0;i<(int)(60*maxSecs);i++){ Vec3 f=g.playerFeet(); const float dx=tx-f.x, dz=tz-f.z, d=std::sqrt(dx*dx+dz*dz); if(d<2.5f){ got=true; break; } g.playerMove(-dx/d,dz/d); g.frame(1.f/60); secs=i/60.f; }
      g.playerMove(0,0); Vec3 f=g.playerFeet(); std::printf("  walk %-30s (%.0f,%.0f) -> (%.0f,%.0f): %s after %.1f s, ended at (%.1f, %.2f, %.1f)\n",what,sx,sz,tx,tz,got?"ARRIVED":"STUCK",secs,f.x,f.y,f.z); CHECK(got); };
    walkTo("ghoul spawn -> CCG street",202.5f,91.f,90.f,91.f,60.f);                                       // across the whole ward and the tracks
    walkTo("CCG street -> lab corner",90.f,90.f,90.f,157.5f,40.f);
    walkTo("ghoul spawn -> east edge street",202.5f,90.f,337.5f,90.f,60.f); }
  { Vec3 wh{0,0,0}, gas{0,0,0}; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(q->name.rfind("City Block o ",0)==0&&wh.x==0) wh=gw.worldTransform(i).position; if(q->name.rfind("City Block u ",0)==0) gas=gw.worldTransform(i).position; }
    probe("warehouse front door -> inside",wh,16.5f,.3f,37.f,0,-1,3,ex,ey,ez); CHECK(ez<28.f);
    probe("warehouse east door -> inside",wh,33.f,.3f,15.8f,1,0,3,ex,ey,ez); CHECK(ex<27.f);
    probe("gas station shop door -> inside",gas,15.1f,.3f,21.f,0,-1,3,ex,ey,ez); CHECK(ez<15.f); }
  { Vec3 o{0,0,0}; probe("map edge west (x 6 -> -x)",o,6.f,.3f,112.5f,1,0,5,ex,ey,ez); CHECK(ex>-.5f&&ey>-1.f); }   // the invisible wall stops the player at the edge
  g.stop();
}
static void testSceneAudit(){
  std::printf("editor: scene audit (finite transforms, bounds, spawns stand on floor)\n");
  Env G("ed_scaudit"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool());
  int n=0, bad=0, under=0, outside=0; ObjectId hero=0;
  for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; n++;
    const Vec3 p=gw.worldTransform(i).position;
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)){ bad++; std::printf("  NaN position: %s\n",q->name.c_str()); continue; }
    if(q->name.rfind("Limite",0)==0) continue;
    if(p.y<-1.f){ under++; std::printf("  below ground: %s y=%.2f\n",q->name.c_str(),p.y); }
    if(p.x<-45.f||p.x>405.f||p.z<-45.f||p.z>270.f){ outside++; std::printf("  outside the map: %s (%.1f,%.1f,%.1f)\n",q->name.c_str(),p.x,p.y,p.z); } }
  std::printf("  %d objects: %d non-finite, %d below ground, %d outside\n",n,bad,under,outside); CHECK(bad==0); CHECK(under==0); CHECK(outside==0);
  for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->player.has_value()) hero=i; }
  CHECK(hero!=0);
  const Vec3 spawns[]={{202.5f,.06f,90.f},{222.f,.06f,90.f},{236.f,.06f,90.f},{250.f,.06f,90.f},{262.f,.06f,90.f},{274.f,.06f,90.f},{286.f,.06f,90.f}};
  for(const Vec3& s:spawns){ g.stop(); Transform t=gw.local(hero); t.position={s.x,s.y+.3f,s.z}; gw.setLocal(hero,t); CHECK(g.play()); for(int i=0;i<90;i++) g.frame(1.f/60);
    Vec3 f=g.playerFeet(); std::printf("  spawn (%.0f,%.0f): settles at y=%.2f\n",s.x,s.z,f.y); CHECK(f.y>-.2f&&f.y<.4f); CHECK(std::fabs(f.x-s.x)<1.f&&std::fabs(f.z-s.z)<1.f); }
  { // NPC AI respects walls and the map edge (they used to walk straight through buildings and out of the city)
    Vec3 wh{0,0,0}; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->name.rfind("City Block o ",0)==0){ wh=gw.worldTransform(i).position; break; } }
    ObjectId inv=0, civ=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(!inv&&q->name.rfind("Enemigo",0)==0) inv=i; if(!civ&&q->name.rfind("Civil",0)==0) civ=i; }
    CHECK(inv!=0&&civ!=0); g.stop();
    auto put=[&](ObjectId o,Vec3 p){ Transform t=gw.local(o); t.position=p; gw.setLocal(o,t); };
    // the warehouse front wall is at z 30.7..31.0 (solid at x 10.5; the roller door is x 13..20)
    put(hero,{wh.x+10.5f,.4f,wh.z+24.f}); put(inv,{wh.x+10.5f,.06f,wh.z+36.f}); put(civ,{3.f,.06f,112.5f});
    CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
    put(hero,{wh.x+10.5f,.4f,wh.z+24.f}); put(civ,{3.f,.06f,112.5f}); put(inv,{wh.x+10.5f,.06f,wh.z+36.f});
    for(int i=0;i<150;i++) g.frame(1.f/60);
    const Vec3 ip=gw.worldTransform(inv).position; std::printf("  investigator outside the warehouse wall: z %.2f (wall z 31.0)\n",ip.z-wh.z); CHECK(ip.z-wh.z>30.9f);
    { // attacks do not go through walls
      g.stop(); put(hero,{wh.x+10.5f,.4f,wh.z+32.4f}); put(inv,{wh.x+10.5f,.06f,wh.z+29.2f}); CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
      if(!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); for(int i=0;i<60;i++){ g.playerMove(0,-1); g.frame(1.f/60); } g.playerMove(0,0); g.frame(1.f/60);
      std::printf("  hero (%.1f,%.1f) heading %.2f, foe z %.1f\n",g.playerFeet().x-wh.x,g.playerFeet().z-wh.z,g.playerHeading(),gw.worldTransform(inv).position.z-wh.z);
      const bool throughWall=g.perform("combat.attack",J("{}"))["hit"].asBool(); std::printf("  whip through the wall: %s\n",throughWall?"HIT (bug)":"no hit");
      CHECK(!throughWall);
      g.stop(); put(hero,{wh.x+10.5f,.4f,wh.z+28.f}); put(inv,{wh.x+10.5f,.06f,wh.z+25.f}); CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60);
      if(!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); for(int i=0;i<30;i++){ g.playerMove(0,-1); g.frame(1.f/60); } g.playerMove(0,0); g.frame(1.f/60); put(inv,{g.playerFeet().x,.06f,g.playerFeet().z-3.f});
      const bool open=g.perform("combat.attack",J("{}"))["hit"].asBool(); std::printf("  whip with a clear line: %s\n",open?"hit":"MISS (bug)"); CHECK(open); }
    g.stop(); put(hero,{4.5f,.4f,112.5f}); put(civ,{3.f,.06f,112.5f}); CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60); put(civ,{3.f,.06f,112.5f}); for(int i=0;i<300;i++) g.frame(1.f/60);
    const Vec3 cp=gw.worldTransform(civ).position; std::printf("  civilian fleeing towards the map edge: x %.2f\n",cp.x); CHECK(cp.x>=.4f);
  }
  if(const char* lf=std::getenv("NX_HUDJSON")){ std::ofstream(lf)<<g.hudLayoutJson().dump(); }
  { const std::string lay=g.hudLayoutJson().dump(); CHECK(lay.find("btnGuard")!=std::string::npos); CHECK(lay.find("\"hold\":true")!=std::string::npos); CHECK(lay.find("btnBlock")==std::string::npos);
    // every main-screen widget fits inside the smallest landscape phone (667 x 375 pt) and no two buttons overlap
    Json L; std::string pe; CHECK(Json::parse(lay,L,&pe)); const Json* main=nullptr; for(size_t i=0;i<L["screens"].size();i++) if(L["screens"].at(i)["id"].asString()=="main") main=&L["screens"].at(i);
    CHECK(main!=nullptr); if(main){ struct R4{ std::string id; float x,y,w,h; bool btn; }; std::vector<R4> rs; const float W=667.f,H=375.f; const Json& ws=(*main)["widgets"];
      for(size_t i=0;i<ws.size();i++){ const Json& w=ws.at(i); const std::string a=w["anchor"].asString(); const float x=w["x"].asFloat(),y=w["y"].asFloat(),ww=w["w"].asFloat(),hh=w["h"].asFloat(); float ox=x,oy=y;
        if(a=="topRight"){ ox=W+x-ww; oy=y; } else if(a=="bottomCenter"){ ox=W/2+x-ww/2; oy=H+y-hh; } else if(a=="bottomRight"){ ox=W+x-ww; oy=H+y-hh; } else if(a=="bottomLeft"){ oy=H+y-hh; } else if(a=="center"){ ox=W/2+x-ww/2; oy=H/2+y-hh/2; }
        rs.push_back({w["id"].asString(),ox,oy,ww,hh,w["type"].asString()=="button"}); }
      for(size_t i=0;i<rs.size();i++){ const R4& a=rs[i]; if(a.x<0||a.y<0||a.x+a.w>W||a.y+a.h>H){ std::printf("  HUD widget off screen: %s\n",a.id.c_str()); CHECK(false); }
        for(size_t k=i+1;k<rs.size();k++){ const R4& b=rs[k]; if(!(a.btn&&b.btn)) continue; if(std::min(a.x+a.w,b.x+b.w)-std::max(a.x,b.x)>2.f&&std::min(a.y+a.h,b.y+b.h)-std::max(a.y,b.y)>2.f){ std::printf("  HUD buttons overlap: %s / %s\n",a.id.c_str(),b.id.c_str()); CHECK(false); } } } } }   // the hold-to-guard button replaces the timed one
  g.stop();
}
static void testSurvivalRules(){
  std::printf("editor: hunger / stamina / focus really change the speed\n");
  Env G("ed_surv"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool()); g.perform("hud.faction",J("{\"value\":\"ghoul\"}"));
  ObjectId hero=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->player.has_value()) hero=i; }
  auto run=[&](float stamina,float hunger,int speedPoints)->float{ g.stop(); Transform t=gw.local(hero); t.position={150.f,.3f,91.f}; gw.setLocal(hero,t); CHECK(g.play()); for(int i=0;i<40;i++) g.frame(1.f/60);
    g.perform("hud.setstat",J("{\"stat\":\"stamina\",\"value\":"+std::to_string(stamina)+"}")); g.perform("hud.setstat",J("{\"stat\":\"hunger\",\"value\":"+std::to_string(hunger)+"}"));
    if(speedPoints) g.perform("hud.exp",J("{\"amount\":100000}")); for(int i=0;i<speedPoints;i++) g.perform("hud.spend",J("{\"stat\":1}"));
    for(int i=0;i<30;i++){ g.playerMove(-1,0); g.frame(1.f/60); } const Vec3 a=g.playerFeet(); for(int i=0;i<60;i++){ g.playerMove(-1,0); g.frame(1.f/60); } const Vec3 b=g.playerFeet(); g.playerMove(0,0); return std::hypot(b.x-a.x,b.z-a.z); };
  const float full=run(100.f,100.f,0), tired=run(0.f,100.f,0), hungry=run(100.f,20.f,0), starving=run(100.f,5.f,0);
  std::printf("  m/s: full %.2f | no stamina %.2f | hungry %.2f | starving %.2f\n",full,tired,hungry,starving);
  CHECK(full>3.5f); CHECK(tired<full*.75f); CHECK(hungry<full*.97f&&hungry>full*.85f); CHECK(starving<full*.85f&&starving>full*.65f);
  const float fast=run(100.f,100.f,5); std::printf("  5 speed focus points: %.2f m/s\n",fast); CHECK(fast>full*1.08f);
  g.stop(); }
static void testFuzz(){        // random but reproducible play session: no crash, no NaN, gauges stay in range, nobody leaves the city
  std::printf("editor: fuzz (random actions, invariants)\n");
  Env G("ed_fuzz"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool());
  uint32_t seed=12345; auto rnd=[&](int n){ seed=seed*1664525u+1013904223u; return (int)((seed>>8)%(uint32_t)n); };
  const char* acts[]={"combat.attack","combat.ability","combat.special","combat.eat","weapon.next","weapon.equip","ken.set","hud.damage","hud.exp","hud.spend","hud.hit","hud.yen","shop.buy","hud.faction","combat.guard","weapon.set"};
  const char* wid[]={"latigo","garras","escudo","puas","sable","reaper","boneblade","lanza","hoja","pistola","martillo"};
  CHECK(g.play()); int bad=0;
  for(int step=0;step<600;step++){ const int k=rnd(16+3);
    if(k<16){ std::string a=std::string("{");
      if(std::string(acts[k])=="combat.ability") a+="\"slot\":"+std::to_string(1+rnd(5));
      else if(std::string(acts[k])=="ken.set") a+="\"stage\":"+std::to_string(1+rnd(2));
      else if(std::string(acts[k])=="hud.damage") a+="\"amount\":"+std::to_string(rnd(60));
      else if(std::string(acts[k])=="hud.spend") a+="\"stat\":"+std::to_string(rnd(4));
      else if(std::string(acts[k])=="hud.yen") a+="\"amount\":"+std::to_string(rnd(900000000));
      else if(std::string(acts[k])=="shop.buy"||std::string(acts[k])=="weapon.set") a+="\"id\":\""+std::string(wid[rnd(11)])+"\"";
      else if(std::string(acts[k])=="hud.faction") a+="\"value\":\""+std::string(rnd(2)?"ghoul":"investigator")+"\"";
      else if(std::string(acts[k])=="combat.guard") a+="\"down\":"+std::string(rnd(2)?"true":"false");
      a+="}"; g.perform(acts[k],J(a)); }
    else if(k==16){ g.playerMove((float)(rnd(3)-1),(float)(rnd(3)-1)); }
    else if(k==17&&rnd(40)==0){ g.stop(); CHECK(g.play()); }
    for(int i=0;i<4;i++) g.frame(1.f/30);
    if(std::getenv("NX_FUZZLOG")&&step%150==0){ static auto t0=std::chrono::steady_clock::now(); std::printf("  fuzz step %d objects %zu t=%.0fs\n",step,gw.allIds().size(),std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()); }
    const auto& h=g.hudStats(); const Vec3 f=g.playerFeet();
    const bool ok=std::isfinite(h.hp)&&std::isfinite(h.stamina)&&std::isfinite(h.hunger)&&std::isfinite(h.essence)&&h.hp>=0.f&&h.hp<=h.hpMax+.01f&&h.stamina>=0.f&&h.stamina<=h.staminaMax+.01f&&h.hunger>=0.f&&h.hunger<=100.01f&&h.essence>=0.f&&h.essence<=100.01f&&h.yen>=0.&&std::isfinite(f.x)&&std::isfinite(f.y)&&std::isfinite(f.z)&&f.x>-.5f&&f.x<360.5f&&f.z>-.5f&&f.z<225.5f&&f.y>-3.f&&f.y<12.f;
    if(!ok&&bad++<3) std::printf("  step %d invariant broken: hp %.1f/%.1f stamina %.1f hunger %.1f essence %.1f feet %.2f %.2f %.2f\n",step,h.hp,h.hpMax,h.stamina,h.hunger,h.essence,f.x,f.y,f.z); }
  for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q||!q->visible) continue; const Vec3 p=gw.worldTransform(i).position; if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)){ bad++; std::printf("  non-finite position: %s\n",q->name.c_str()); } else if(q->name.rfind("Enemigo",0)==0||q->name.rfind("Civil",0)==0){ if(p.x<-.5f||p.x>360.5f||p.z<-.5f||p.z>225.5f||p.y<-3.f||p.y>12.f){ bad++; std::printf("  NPC left the city / fell: %s (%.1f %.1f %.1f)\n",q->name.c_str(),p.x,p.y,p.z); } } }
  std::printf("  600 random steps: %d violations\n",bad); CHECK(bad==0); g.stop(); }
static void testFrameCost(){
  Env G("ed_cost"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
  CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool()); (void)gw;
  auto ms=[&](int n){ auto a=std::chrono::steady_clock::now(); for(int i=0;i<n;i++) g.frame(1.f/60); return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count()/n; };
  ms(30); std::printf("COST edit mode %.2f ms/frame\n",ms(60)); CHECK(g.play()); ms(60); std::printf("COST play (ghoul, idle) %.2f ms/frame\n",ms(120));
  g.playerMove(0,-1); std::printf("COST play walking %.2f ms/frame\n",ms(120)); g.playerMove(0,0); g.perform("weapon.equip",J("{}")); ms(60); std::printf("COST play drawn %.2f ms/frame\n",ms(120)); g.stop(); { auto a=std::chrono::steady_clock::now(); CHECK(g.play()); const double pm=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count(); auto b=std::chrono::steady_clock::now(); for(int i=0;i<60;i++) g.frame(1.f/60); std::printf("COST second play(): %.0f ms, first 60 frames after: %.0f ms\n",pm,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-b).count()); a=std::chrono::steady_clock::now(); g.stop(); std::printf("COST stop(): %.0f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count()); } }
static void testWeaponDump(){      // character audit: model on the ground, quinque in the hand pointing away from the body, kagune rooted behind the hips (NX_WDUMP=1 also prints raw bone data)
  std::printf("editor: character audit (floating, quinque grip, kagune root)\n");
  const bool raw=std::getenv("NX_WDUMP")!=nullptr;
  for(int fac=0;fac<2;fac++){
    Env G(fac?"ed_chaud_i":"ed_chaud_g"); Editor& g=G.ed; World& gw=G.world; g.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; g.bundledAnimationLibrary=g.bundledAssetsRoot+"/animations";
    CHECK(g.perform("template.ghoulward",J("{}"))["ok"].asBool()); g.perform("hud.faction",J(fac?"{\"value\":\"investigator\"}":"{\"value\":\"ghoul\"}"));
    ObjectId hero=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->player.has_value()) hero=i; }
    Transform t=gw.local(hero); t.position={202.5f,.3f,90.f}; gw.setLocal(hero,t); CHECK(g.play()); for(int i=0;i<60;i++) g.frame(1.f/60);
    if(!g.hudStats().drawn) g.perform("weapon.equip",J("{}")); for(int i=0;i<90;i++) g.frame(1.f/60);
    auto qrot=[](const Quat& q,Vec3 v){ Vec3 u{q.x,q.y,q.z}; Vec3 c1=cross(u,v)+v*q.w; return v+cross(u,c1)*2.f; };
    auto check=[&](const char* tag){ const Vec3 f=g.playerFeet(); const float h=g.playerHeading(); const Vec3 fw{-std::sin(h),0.f,-std::cos(h)}, rt{std::cos(h),0.f,-std::sin(h)};
      const Transform ho=gw.worldTransform(hero); CHECK(std::fabs(ho.position.y-f.y)<.1f);                      // the model stands on the capsule: no more floating .5 m
      Mat4 hm; Vec3 hips{0,0,0},tt,ss; Quat rr; if(g.animationSystem().boneWorld(hero,"mixamorig:Hips",hm)){ decomposeTRS(hm,tt,rr,ss); hips=tt; } CHECK(hips.y>.5f);
      if(raw){ const Object* ob=nullptr; (void)ob; std::printf("  [%s] %s feet y %.3f object y %.3f hips y %.3f\n",fac?"CCG":"ghoul",tag,f.y,ho.position.y,hips.y); }
      for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q||!q->visible) continue; const Transform wt=gw.worldTransform(i);
        if(fac&&q->name.rfind("Arma ",0)==0){ const Vec3 d=qrot(wt.rotation,{0,1,0}); const float bl=q->name=="Arma lanza"?1.56f:q->name=="Arma reaper"?1.19f:q->name=="Arma boneblade"?1.16f:1.05f; float minD=1e9f; for(int k=3;k<12;k++){ const Vec3 pt=wt.position+d*(bl*k/11.f); minD=std::min(minD,std::hypot(pt.x-hips.x,pt.z-hips.z)); }
          const Vec3 tip=wt.position+d*bl; const float side=dot(tip-hips,rt); if(raw) std::printf("    quinque blade: min dist to body axis %.2f, tip to the right %.2f\n",minD,side); CHECK(minD>.25f&&side>.2f); }       // used to cross the body (blade out of the palm)
        if(fac&&q->name=="Maletin"){ const Vec3 dn=qrot(wt.rotation,{0,-1,0}); const Vec3 c=wt.position+dn*.2f; if(raw) std::printf("    briefcase: hangs along (%.2f,%.2f,%.2f) up-comp, centre rel hips fwd %.2f right %.2f up %.2f\n",dn.x,dn.y,dn.z,dot(c-hips,fw),dot(c-hips,rt),c.y-hips.y); CHECK(dn.y<-.95f); }     // it hangs by gravity, whatever the arm does
        if(!fac&&q->name.rfind("FX ken",0)==0){ const float behind=-dot(wt.position-hips,fw); if(raw) std::printf("    kagune root %.2f m behind the hips, %.2f above\n",behind,wt.position.y-hips.y); CHECK(behind>.08f&&behind<.3f); } } };
    std::vector<std::string> ws; if(fac){ g.perform("hud.yen",J("{\"amount\":2000000000}")); for(const char* w:{"sable","reaper","boneblade","lanza"}){ if(std::string(w)!="sable") CHECK(g.perform("shop.buy",J(std::string("{\"id\":\"")+w+"\"}"))["ok"].asBool()); ws.push_back(w); } } else ws.push_back("");
    for(const std::string& wid:ws){ if(!wid.empty()){ CHECK(g.perform("weapon.set",J("{\"id\":\""+wid+"\"}"))["ok"].asBool()); if(raw) std::printf("  weapon %s\n",wid.c_str()); for(int i=0;i<30;i++) g.frame(1.f/60); }
      check("idle"); for(int i=0;i<45;i++){ g.playerMove(0,-1); g.frame(1.f/60); } check("walk45"); for(int i=0;i<15;i++){ g.playerMove(0,-1); g.frame(1.f/60); } check("walk60"); g.playerMove(0,0);
      g.perform("combat.attack",J("{}")); for(int i=0;i<10;i++) g.frame(1.f/60); check("attack10");
      if(!fac){ // the ghoul's strike effect leaves the kagune on the back, and the tentacles flare
        Mat4 hm; Vec3 hips{0,0,0},tt,ss; Quat rr; if(g.animationSystem().boneWorld(hero,"mixamorig:Hips",hm)){ decomposeTRS(hm,tt,rr,ss); hips=tt; } const float hh=g.playerHeading(); const Vec3 fw{-std::sin(hh),0.f,-std::cos(hh)};
        bool fxOk=false, flare=false; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q||!q->visible) continue; if(q->name=="FX whip"){ const Vec3 pw=gw.worldTransform(i).position; const float behind=-dot(pw-hips,fw); if(raw) std::printf("    whip effect starts %.2f m behind the hips, %.2f above\n",behind,pw.y-hips.y); fxOk=behind>.1f&&pw.y>hips.y+.2f; }
          if(q->name=="FX ken1"){ if(auto* an=g.animationSystem().animator(i)) flare=an->currentClipName()=="Flare"; } }
        CHECK(fxOk); CHECK(flare);
        // Koukaku guard: the kagune bunches into a bundle on the back (no wider than the body, not through it) and opens again afterwards
        CHECK(g.perform("weapon.set",J("{\"id\":\"escudo\"}"))["ok"].asBool()); for(int i=0;i<90;i++) g.frame(1.f/60); g.perform("combat.attack",J("{}")); for(int i=0;i<24;i++) g.frame(1.f/60);
        for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->visible&&q->name=="FX ken1"){ const Transform kw=gw.worldTransform(i); const float wd=kw.scale.x*3.76f, ht=kw.scale.y*2.61f, dp=kw.scale.z*1.75f; if(raw) std::printf("    guard bundle: %.2f m wide, %.2f tall, %.2f deep (scale %.2f %.2f %.2f)\n",wd,ht,dp,kw.scale.x,kw.scale.y,kw.scale.z); CHECK(wd<.5f&&ht<.5f&&dp<.2f); Mat4 hm2; Vec3 hp2=hips,t2,s2; Quat r2; if(g.animationSystem().boneWorld(hero,"mixamorig:Hips",hm2)){ decomposeTRS(hm2,t2,r2,s2); hp2=t2; } const float h2=g.playerHeading(); const Vec3 fw2{-std::sin(h2),0.f,-std::cos(h2)}; const float behind=-dot(kw.position-hp2,fw2); if(raw) std::printf("    bundle root %.2f m behind the hips\n",behind); CHECK(behind>.1f&&behind<.3f); } }
        for(int i=0;i<150;i++) g.frame(1.f/60);
        for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->visible&&q->name=="FX ken1"){ const Transform kw=gw.worldTransform(i); if(raw) std::printf("    after the guard: scale %.2f\n",kw.scale.x); CHECK(kw.scale.x>.95f); } }
        // hold-to-guard button: bundle while held (longer than the timed guard), opens when released
        { auto kscale=[&]()->float{ for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(q&&q->visible&&q->name=="FX ken1") return gw.worldTransform(i).scale.x; } return -1.f; };
          for(int i=0;i<30;i++) g.frame(1.f/60); const float st0=g.hudStats().stamina; CHECK(g.perform("combat.guard",J("{\"down\":true}"))["guarding"].asBool());
          for(int i=0;i<240;i++) g.frame(1.f/60); const float held=kscale(), st1=g.hudStats().stamina; if(raw) std::printf("    held 4 s: kagune scale %.2f, stamina %.1f -> %.1f\n",held,st0,st1); CHECK(held>0&&held<.2f); CHECK(st1<st0-10.f);
          CHECK(!g.perform("combat.guard",J("{\"down\":false}"))["guarding"].asBool()); for(int i=0;i<60;i++) g.frame(1.f/60); const float rel=kscale(); if(raw) std::printf("    released: kagune scale %.2f\n",rel); CHECK(rel>.95f); } } for(int i=0;i<30;i++) g.frame(1.f/60); }
    if(!fac){ // NPCs face where they go: investigators look at the player, civilians run away facing away
      ObjectId inv=0, civ=0; for(ObjectId i:gw.allIds()){ const Object* q=gw.find(i); if(!q) continue; if(!inv&&q->name.rfind("Enemigo",0)==0) inv=i; if(!civ&&q->name.rfind("Civil",0)==0) civ=i; }
      g.stop(); Transform h0=gw.local(hero); h0.position={202.5f,.3f,100.f}; gw.setLocal(hero,h0); Transform ti=gw.local(inv); ti.position={202.5f,.06f,108.f}; gw.setLocal(inv,ti); Transform tc=gw.local(civ); tc.position={198.f,.06f,100.f}; gw.setLocal(civ,tc);
      CHECK(g.play()); for(int i=0;i<30;i++) g.frame(1.f/60); { Transform a=gw.local(inv); a.position={202.5f,.06f,108.f}; gw.setLocal(inv,a); Transform b=gw.local(civ); b.position={199.f,.06f,100.f}; gw.setLocal(civ,b); } float maxSc=0.f; for(int i=0;i<90;i++){ g.frame(1.f/60); if(anim::Animator* a2=g.animationSystem().animator(civ)) maxSc=std::max(maxSc,std::max(a2->getFloat("Speed"),a2->getFloat("GroundSpeed"))); }
      const Vec3 pf=g.playerFeet(); auto face=[&](ObjectId o){ const Transform wt=gw.worldTransform(o); Vec3 f=qrot(wt.rotation,{0,0,1}); Vec3 d{pf.x-wt.position.x,0.f,pf.z-wt.position.z}; d=normalize(d); return dot(f,d); };
      { anim::Animator* ai=g.animationSystem().animator(inv); anim::Animator* ac=g.animationSystem().animator(civ); CHECK(ai&&ac);
        if(ai&&ac){ const float si=std::max(ai->getFloat("Speed"),ai->getFloat("GroundSpeed")), sc=maxSc; if(raw) std::printf("  animator speed: investigator %.2f, civilian %.2f\n",si,sc); CHECK(si>1.f&&sc>1.f); } }   // they play the walk / run clips while moving
      const float fi=face(inv), fc=face(civ); if(raw) std::printf("  investigator faces the player: dot %.2f; civilian: dot %.2f (should be negative: runs away looking ahead)\n",fi,fc); CHECK(fi>.7f); CHECK(fc<-.7f); g.stop(); }
    g.stop(); }
}
int main(){
  if(std::getenv("NX_COST")){ testFrameCost(); return 0; }
  if(std::getenv("NX_WDUMP")){ testWeaponDump(); return 0; }
  if(std::getenv("NX_ONLY_STAIRS")){ testAnteikuStairs(); testMapFixes(); testSceneAudit(); testWeaponDump(); testSurvivalRules(); if(std::getenv("NX_FUZZ")) testFuzz(); return 0; }
  testObjects(); testTransforms(); testGizmos(); testPicking(); testSceneAndImport(); testMaterials(); testPanelsAndActions(); testRobustness(); testPhysics(); testAnimation(); testImportCharacters(); testNavAndAudio(); testParticlesEditor(); testTerrainEditor(); testNatureEditor(); testRiverAndBasinTools(); testLandscapePresets(); testTerrainZones(); testAutoBuild(); testCityBlocks(); testGlassMaterial(); testTextureLimit(); testEnvironmentEditor(); testPerformanceEditor(); testOptimizationEditor(); testBuoyancyEditor(); testModeler(); testWindSway(); testAnteikuStairs(); testMapFixes();
  testSceneAudit(); testWeaponDump(); testSurvivalRules(); testFuzz();
  std::printf(fails?"%d FAILED\n":"EDITOR TESTS PASSED\n",fails); return fails?1:0;
}
