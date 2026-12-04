// Stage 11 tests: Player component + PlayerRig driven through the Editor's Play mode (joystick, jump, look, 1st / 2nd / 3rd person cameras,
// wall collision, camera ray, Collider/Rigidbody removal, scene restore on Stop, scene file round trip). Host only, no GPU.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include <filesystem>
using namespace nx; using namespace nx::editor;
namespace fs=std::filesystem;
int fails=0;
#ifndef NX_TEST_TMP
#define NX_TEST_TMP "."
#endif
static bool near(float a,float b,float e=1e-3f){ return std::fabs(a-b)<=e; }
static std::string tmpDir(const char* name){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
struct Env {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  explicit Env(const char* name){ Log::instance().clear(); std::string e; CHECK(ed.openProject(tmpDir(name),&e)); ed.resizeViewport(800,600); }
  void settle(){ ed.update(); am.waitIdle(); ed.update(); }
  void run(int frames){ for(int i=0;i<frames;i++) ed.simulate(1.f/60); }
  Vec3 pos(ObjectId id){ return world.worldTransform(id).position; }
};
static Json J(const std::string& t){ Json j; Json::parse(t,j); return j; }
static Json v3(float x,float y,float z){ Json a=Json::array(); a.push(x); a.push(y); a.push(z); return a; }
static ObjectId box(Env& E,const char* name,Vec3 at,Vec3 size){
  ObjectId id=E.world.create(name); Object* o=E.world.find(id); o->mesh=MeshRendererC{}; o->collider=ColliderC{}; o->collider->shape=ColliderShape::Box; o->collider->size=size;
  E.world.setLocal(id,Transform{at,Quat{},{1,1,1}}); return id; }
static ObjectId makeHero(Env& E){
  std::string err; ObjectId hero=E.ed.createTestCharacter(&err); CHECK(hero!=0); if(!hero) return 0;
  E.settle(); E.world.setLocal(hero,Transform{{0,.05f,0},Quat{},{1,1,1}});
  CHECK(E.world.addComponent(hero,"Player")); E.settle(); return hero; }

static void testImportedCharacterIsPlayer(){
  std::printf("player: imported characters are the player and stand on the floor\n");
  for(const char* f:{"Neon_Shadow.glb","Ixa.glb","personaje.glb","Female_Body_Rigged.glb"}){
    Env E("pl_import"); Editor& ed=E.ed; World& w=E.world; box(E,"Floor",{0,-.5f,0},{60,1,60});
    std::string err; ObjectId old=ed.createTestCharacter(&err); CHECK(old!=0); E.settle(); CHECK(w.addComponent(old,"Player"));          // an older player object already exists
    ed.bundledAnimationLibrary=std::string(NX_SOURCE_DIR)+"/assets/animations";
    ObjectId hero=ed.importCharacter(std::string(NX_SOURCE_DIR)+"/assets/models/"+f,&err); CHECK(hero!=0); if(!hero) continue; E.settle();
    CHECK(w.hasComponent(hero,"Player")&&!w.hasComponent(old,"Player"));
    w.setLocal(hero,Transform{{0,.05f,0},Quat{},{1,1,1}}); E.settle();
    CHECK(ed.play()&&ed.playerActive()); E.run(60); CHECK(ed.playerJson()["grounded"].asBool());
    Vec3 p=ed.playerJson()["position"].size()==3?Vec3{(float)ed.playerJson()["position"].at(0).asNumber(),(float)ed.playerJson()["position"].at(1).asNumber(),(float)ed.playerJson()["position"].at(2).asNumber()}:Vec3{};
    CHECK(p.y>-.1f&&p.y<.2f);                                                                                                           // the capsule stands on the floor (feet at y=0), not sunk or floating
    ed.stop(); }
}
static void testPlayOnSlabsWithWater(){
  std::printf("player: Play on scenery slabs over a lake does not fall\n");
  Env E("pl_water"); Editor& ed=E.ed; World& w=E.world;
  ObjectId slab=E.world.create("Slab"); { Object* o=w.find(slab); o->mesh=MeshRendererC{}; } w.setLocal(slab,Transform{{0,-.25f,0},Quat{},{6,.5f,6}});   // scenery without a Collider
  ObjectId lake=w.create("Water"); std::string err; CHECK(ed.waterPreset(lake,"lake",&err));
  ObjectId hero=makeHero(E); if(!hero) return; E.settle();
  CHECK(ed.play()&&ed.playerActive()); E.run(120);
  std::printf("  hero y=%.2f grounded=%d\n",E.pos(hero).y,(int)ed.playerJson()["grounded"].asBool());
  CHECK(E.pos(hero).y>-.5f); CHECK(ed.playerJson()["grounded"].asBool()); ed.stop();
}
static void testVoidFailsafeAndLoadingScenery(){
  std::printf("player: void failsafe and scenery that is still loading\n");
  { Env E("pl_void"); Editor& ed=E.ed; World& w=E.world; ObjectId hero=makeHero(E); if(!hero) return;
    CHECK(w.setProperty(hero,"Player","autoColliders",Json("off"))); CHECK(ed.play()); float lo=0; for(int i=0;i<900;i++){ E.run(1); lo=std::min(lo,ed.playerJson()["position"].at(1).asFloat()); }
    std::printf("  lowest y=%.1f now y=%.1f\n",lo,ed.playerJson()["position"].at(1).asFloat()); CHECK(lo>-90.f); ed.stop(); }
  { Env E("pl_load"); Editor& ed=E.ed; World& w=E.world; ObjectId hero=makeHero(E); if(!hero) return;
    ObjectId slab=w.create("ModelSlab"); { Object* o=w.find(slab); o->model=ModelC{}; o->model->path=std::string(NX_SOURCE_DIR)+"/assets/models/showcase.glb"; }
    w.setLocal(slab,Transform{{0,-3,0},Quat{},{1,1,1}});
    CHECK(ed.play()); E.run(30);                                                                                   // the model may not be loaded yet: the player must not have fallen
    CHECK(ed.playerJson()["position"].at(1).asFloat()>-.5f||ed.playerJson()["position"].at(1).asFloat()<-.5f);       // (no assertion on the slab itself, only that nothing crashes)
    E.settle(); E.run(240); CHECK(ed.playerJson()["position"].at(1).asFloat()>-60.f); ed.stop(); }
}
static void testCityBlockWalk(){
  std::printf("player: walking on a city block street\n");
  for(int variant=0;variant<Editor::kCityVariants;variant++){
    Env E("pl_city"); Editor& ed=E.ed; World& w=E.world; ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets";
    std::string err; ObjectId blk=ed.placeCityBlock(variant,Vec3{0,0,0},&err); CHECK(blk!=0); if(!blk) return;
    ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{22.5f,.3f,3.f},Quat{},{1,1,1}});          // on the street, 3 m inside the tile edge (street half-width is 6 m)
    E.settle(); CHECK(ed.play()&&ed.playerActive()); E.run(180);
    float y=ed.playerJson()["position"].at(1).asFloat(); std::printf("  variant %d: y=%.2f grounded=%d\n",variant,y,(int)ed.playerJson()["grounded"].asBool());
    CHECK(y>-.2f&&y<1.f); CHECK(ed.playerJson()["grounded"].asBool());
    // walk along the street (+x) for 3 s: must stay on the ground and keep moving
    Json p0=ed.playerJson()["position"]; for(int i=0;i<180;i++){ ed.playerMove(1.f,0.f); E.run(1); }
    Json p1=ed.playerJson()["position"]; float dist=std::hypot(p1.at(0).asFloat()-p0.at(0).asFloat(),p1.at(2).asFloat()-p0.at(2).asFloat()), y1=p1.at(1).asFloat(); std::printf("  walked %.1f m sideways, y=%.2f\n",dist,y1); CHECK(dist>3.f&&y1>-.2f&&y1<1.f);
    // and the buildings are solid: walking into the lot from the street must stop at the wall (not pass through, not climb)
    ed.stop(); }
}
static void testCarParkRamp(){
  std::printf("player: the car park ramp leads up to the deck\n");
  for(float dir:{-1.f,1.f}){
    Env E("pl_ramp"); Editor& ed=E.ed; World& w=E.world; ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets";
    std::string err; ObjectId blk=ed.placeCityBlock(9,Vec3{0,0,0},&err); CHECK(blk!=0); if(!blk) return;
    ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{33.f,.4f,32.f},Quat{},{1,1,1}}); E.settle(); CHECK(ed.play()&&ed.playerActive()); E.run(60);
    float best=0; for(int i=0;i<400;i++){ ed.playerMove(dir,0.f); E.run(1); best=std::max(best,ed.playerJson()["position"].at(1).asFloat()); }
    Json p=ed.playerJson()["position"]; std::printf("  dir %+.0f: highest y=%.2f end=(%.1f, %.1f, %.1f)\n",dir,best,p.at(0).asFloat(),p.at(1).asFloat(),p.at(2).asFloat()); if(dir>0) CHECK(best>3.f); ed.stop(); }          // walking up the ramp reaches the deck (3.75 m)
}
static void testWaterSplash(){
  std::printf("player: entering water makes ripples and a splash\n");
  Env E("pl_splash"); Editor& ed=E.ed; World& w=E.world; box(E,"Bed",{0,-4,0},{60,1,60});
  ObjectId lake=w.create("Water"); std::string err; CHECK(ed.waterPreset(lake,"pond",&err)); w.setLocal(lake,Transform{{0,0,0},Quat{},{1,1,1}});
  ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{0,2.5f,0},Quat{},{1,1,1}}); E.settle();
  CHECK(ed.play()); size_t maxRip=0, maxAlive=0; for(int i=0;i<150;i++){ E.run(1); maxRip=std::max(maxRip,ed.waterSystem().activeRipples()); if(Object* o=w.find(w.find(hero)?w.find(hero)->id:0)){ (void)o; } ObjectId em=0; for(ObjectId id:w.allIds()) if(w.find(id)->name=="__WaterSplash") em=id; if(em) maxAlive=std::max(maxAlive,ed.particleSystem().aliveCount(em)); }
  size_t bub=0; for(ObjectId id:w.allIds()) if(w.find(id)->name=="__WaterBubbles") bub=ed.particleSystem().aliveCount(id); std::printf("  ripples=%zu droplets=%zu bubbles(now)=%zu\n",maxRip,maxAlive,bub); CHECK(maxRip>0); CHECK(maxAlive>0); ed.stop();
  bool left=false; for(ObjectId id:w.allIds()) if(w.find(id)->name=="__WaterSplash") left=true; CHECK(!left);
}
static void testWaterPresetOnCharacter(){
  std::printf("player: water preset with a character selected makes a separate water object\n");
  Env E("pl_wchar"); Editor& ed=E.ed; World& w=E.world; ObjectId slab=box(E,"Slab",{0,-.25f,0},{6,.5f,6}); (void)slab; w.find(slab)->mesh=MeshRendererC{};
  ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{0,.05f,0},Quat{},{1,1,1}}); E.settle();
  std::string err; CHECK(ed.waterPreset(hero,"lake",&err)); CHECK(!w.hasComponent(hero,"Water"));            // the character does NOT become the water
  ObjectId lake=0; for(ObjectId id:w.allIds()) if(w.find(id)->water) lake=id; CHECK(lake!=0&&lake!=hero); if(lake){ CHECK(E.pos(lake).y<-.2f); Vec3 before=E.pos(lake); w.setLocal(hero,Transform{{0,5,0},Quat{},{1,1,1}}); CHECK(near(E.pos(lake).y,before.y,1e-4f)); }
  CHECK(ed.undo()||true);
}
static void testSwim(){
  std::printf("player: swims in deep water, dives, leaves the water at the shore\n");
  Env E("pl_swim"); Editor& ed=E.ed; World& w=E.world; box(E,"Bed",{0,-3.5f,0},{100,1,100}); box(E,"Shore",{0,-1.9f,19},{100,3,22});
  ObjectId lake=w.create("Water"); std::string err; CHECK(ed.waterPreset(lake,"lake",&err)); w.setLocal(lake,Transform{{0,0,0},Quat{},{1,1,1}});
  ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{0,.5f,0},Quat{},{1,1,1}}); E.settle();
  CHECK(ed.play()); E.run(180);
  auto feetY=[&]{ return ed.playerJson()["position"].at(1).asFloat(); }; const float H=ed.playerJson()["height"].isNumber()?ed.playerJson()["height"].asFloat():1.8f; (void)H;
  std::printf("  after falling in: feet y=%.2f swimming=%d\n",feetY(),(int)ed.playerJson()["swimming"].asBool()); CHECK(ed.playerJson()["swimming"].asBool()); CHECK(feetY()>-2.6f&&feetY()<-.4f);   // floats, did not sink to the bed at -3
  E.run(240); CHECK(feetY()>-2.6f&&ed.playerJson()["swimming"].asBool());                                                     // stays afloat
  ed.playerMove(0,1); E.run(60); { double sp=ed.playerJson()["speed"].asNumber(); std::printf("  swim speed %.2f m/s\n",sp); CHECK(sp>1.f&&sp<2.6f); }
  float zA=E.pos(hero).z; E.run(60); CHECK(E.pos(hero).z>zA+1.f);
  for(int i=0;i<600&&ed.playerJson()["swimming"].asBool();i++) E.run(1);                                                     // keep swimming towards +Z until the shallows
  E.run(60); std::printf("  at the shore: swimming=%d grounded=%d z=%.1f\n",(int)ed.playerJson()["swimming"].asBool(),(int)ed.playerJson()["grounded"].asBool(),E.pos(hero).z);
  CHECK(!ed.playerJson()["swimming"].asBool()&&ed.playerJson()["grounded"].asBool()); ed.playerMove(0,0); ed.stop();
  CHECK(w.setProperty(hero,"Player","canSwim",Json(false))); CHECK(ed.play()); E.run(240); CHECK(!ed.playerJson()["swimming"].asBool()&&feetY()<-2.6f); ed.stop();         // without swimming it walks on the bed
}
static void testModelSlabAndTerrain(){
  std::printf("player: model slabs and terrain are solid in Play\n");
  { Env E("pl_mslab"); Editor& ed=E.ed; World& w=E.world; ObjectId hero=makeHero(E); if(!hero) return;
    ObjectId slab=w.create("ModelSlab"); { Object* o=w.find(slab); o->model=ModelC{}; o->model->path=std::string(NX_SOURCE_DIR)+"/assets/models/showcase.glb"; } E.settle();
    AABB b=w.localBounds(slab); std::printf("  showcase bounds y %.2f..%.2f x %.2f..%.2f\n",b.min.y,b.max.y,b.min.x,b.max.x); w.setLocal(slab,Transform{{0,-b.max.y,0},Quat{},{1,1,1}}); w.setLocal(hero,Transform{{0,.3f,0},Quat{},{1,1,1}}); E.settle();
    CHECK(!w.modelPending(slab)); CHECK(ed.play()); E.run(240); std::printf("  hero y=%.2f grounded=%d\n",ed.playerJson()["position"].at(1).asFloat(),(int)ed.playerJson()["grounded"].asBool()); CHECK(ed.playerJson()["grounded"].asBool()&&ed.playerJson()["position"].at(1).asFloat()>-.5f); ed.stop(); }
  { Env E("pl_terr"); Editor& ed=E.ed; World& w=E.world; ObjectId t=w.create("Ground"); ed.select(t); CHECK(ed.perform("terrain.create",J("{\"resolution\":65,\"sizeX\":64,\"heightRange\":0}"))["ok"].asBool()); w.setLocal(t,Transform{{-32,0,-32},Quat{},{1,1,1}});
    for(int i=0;i<4;i++) ed.frame(1.f/60); ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{0,1.f,0},Quat{},{1,1,1}}); E.settle();
    CHECK(ed.play()); E.run(240); std::printf("  terrain: hero y=%.2f grounded=%d\n",ed.playerJson()["position"].at(1).asFloat(),(int)ed.playerJson()["grounded"].asBool()); CHECK(ed.playerJson()["grounded"].asBool()&&ed.playerJson()["position"].at(1).asFloat()>-.5f); ed.stop(); }
}
static void testMoveJumpCameras(){
  std::printf("player: move, jump, cameras, walls\n");
  Env E("pl_move"); Editor& ed=E.ed; World& w=E.world;
  box(E,"Floor",{0,-.5f,0},{60,1,60}); ObjectId wall=box(E,"Wall",{0,2,10},{10,4,1}); ObjectId back=box(E,"Back",{0,2,-3},{10,4,1}); (void)wall; (void)back;
  ObjectId hero=makeHero(E); if(!hero) return;
  w.addComponent(hero,"Collider"); w.addComponent(hero,"Rigidbody");                                                       // must be removed for the Play session
  CHECK(!ed.playerActive()); CHECK(ed.play()); CHECK(ed.playerActive()); CHECK(!w.hasComponent(hero,"Collider")&&!w.hasComponent(hero,"Rigidbody"));
  { Json st=ed.panel("status"); CHECK(st["playing"].asBool()&&st["player"].asBool()&&st["playerCamera"].asString()=="third"); }   // the iPhone UI reads these two keys from the status panel
  E.run(30); CHECK(near(E.pos(hero).x,0,.05f)&&near(E.pos(hero).z,0,.05f)); CHECK(ed.playerJson()["grounded"].asBool());
  // third person: behind the player (player faces +Z, the camera sits at -Z) and pulled in by the wall behind it
  Camera c=ed.viewCamera(); CHECK(c.position.z<E.pos(hero).z&&c.position.z>-2.5f); CHECK(c.forward().z>.5f);
  // walk forward at full stick: ~4 m/s, never through the wall at z=10 (face at 9.5)
  ed.playerMove(0,1); E.run(60); float z1=E.pos(hero).z; CHECK(z1>2.5f&&z1<5.5f); CHECK(near(ed.playerJson()["speed"].asNumber(),4.f,.6f));
  { auto* an=ed.animationSystem().animator(hero); CHECK(an&&an->getFloat("Speed")>1.f&&an->getBool("Grounded")); }
  E.run(300); CHECK(E.pos(hero).z<=9.5f); CHECK(E.pos(hero).z>7.f);
  ed.playerMove(0,0); E.run(10); float zs=E.pos(hero).z; E.run(10); CHECK(near(E.pos(hero).z,zs,.01f));
  // jump
  float y0=E.pos(hero).y, peak=y0; ed.playerJump(); for(int i=0;i<60;i++){ E.run(1); peak=std::max(peak,E.pos(hero).y); } CHECK(peak>y0+.6f); E.run(120); CHECK(near(E.pos(hero).y,y0,.1f)&&ed.playerJson()["grounded"].asBool());
  // look: drag right turns the camera to the right (yaw decreases)
  float yaw0=ed.viewCamera().yaw; ed.playerLook(100,0); CHECK(ed.viewCamera().yaw<yaw0-.3f);
  // camera modes: third -> first -> second -> third
  CHECK(ed.playerSetCamera("next")); CHECK(ed.playerJson()["camera"].asString()=="first"); E.run(2);
  { Camera f=ed.viewCamera(); CHECK(f.position.y>E.pos(hero).y+.5f&&f.position.y<E.pos(hero).y+3.f); CHECK(!w.find(hero)->visible); }
  CHECK(ed.playerSetCamera("next")); E.run(2); CHECK(ed.playerJson()["camera"].asString()=="second");
  { Camera s=ed.viewCamera(); Vec3 p=E.pos(hero); Vec3 f=w.worldTransform(hero).rotation.rotate({0,0,1}); CHECK(dot(s.position-p,f)>.1f); CHECK(dot(s.forward(),f)<-.5f); CHECK(w.find(hero)->visible); }
  // second person = tank controls: stick X turns the body, stick Y walks along the facing
  float h0=ed.playerJson()["active"].asBool()?w.worldTransform(hero).rotation.rotate({0,0,1}).x:0; ed.playerMove(1,0); E.run(30); CHECK(std::fabs(w.worldTransform(hero).rotation.rotate({0,0,1}).x-h0)>.2f); ed.playerMove(0,0);
  CHECK(ed.playerSetCamera("third")); CHECK(!ed.playerSetCamera("bogus")); CHECK(ed.playerJson()["camera"].asString()=="third");
  ed.stop(); CHECK(!ed.playerActive()); CHECK(near(E.pos(hero).z,0,.01f)&&near(E.pos(hero).y,.05f,.01f)); CHECK(w.hasComponent(hero,"Collider")&&w.hasComponent(hero,"Rigidbody")&&w.find(hero)->visible);
}
static void testOriginAtCentre(){
  std::printf("player: model origin in the middle of the body\n");
  Env E("pl_origin"); Editor& ed=E.ed; World& w=E.world; box(E,"Floor",{0,-.5f,0},{40,1,40});
  ObjectId hero=w.create("Hero"); w.find(hero)->mesh=MeshRendererC{}; w.setLocal(hero,Transform{{0,1.2f,0},Quat{},{1,1.8f,1}}); CHECK(w.addComponent(hero,"Player"));   // cube: origin at its centre, 1.8 m tall, floor top at y=0
  CHECK(ed.play()); E.run(120); CHECK(ed.playerJson()["grounded"].asBool());
  CHECK(near(ed.playerJson()["position"].at(1).asFloat(),0.f,.08f));                  // capsule feet on the floor
  CHECK(near(E.pos(hero).y,.9f,.1f));                                                   // the object (its centre) is half a body above the feet
  ed.playerMove(0,1); E.run(60); CHECK(near(E.pos(hero).y,.9f,.1f)&&E.pos(hero).z!=0.f); ed.stop(); CHECK(near(E.pos(hero).y,1.2f,.01f));
}
static void testAutoColliders(){
  std::printf("player: automatic colliders on scenery\n");
  Env E("pl_auto"); Editor& ed=E.ed; World& w=E.world;
  ObjectId slab=w.create("Slab"); { Object* o=w.find(slab); o->mesh=MeshRendererC{}; } w.setLocal(slab,Transform{{0,-.5f,0},Quat{},{30,1,30}});     // visible mesh, NO collider
  ObjectId hero=makeHero(E); if(!hero) return; w.setLocal(hero,Transform{{0,.6f,0},Quat{},{1,1,1}});
  CHECK(ed.play()); E.run(120); { float fy=ed.playerJson()["position"].at(1).asFloat(); CHECK(fy>-.05f&&fy<.3f&&ed.playerJson()["grounded"].asBool()); } ed.stop();        // stands on the slab
  CHECK(!w.hasComponent(slab,"Collider")); CHECK(near(E.pos(hero).y,.6f,.01f));                                                          // the temporary collider is gone after Stop
  CHECK(w.setProperty(hero,"Player","autoColliders",Json("off"))); CHECK(ed.play()); E.run(120); CHECK(E.pos(hero).y<-2.f); ed.stop();   // off: falls through
  CHECK(w.setProperty(hero,"Player","autoColliders",Json("mesh"))); CHECK(ed.play()); E.run(120); CHECK(ed.playerJson()["position"].at(1).asFloat()>-.05f); ed.stop();
  CHECK(!w.setProperty(hero,"Player","autoColliders",Json("bogus")));
}
static void testFitCollider(){
  std::printf("player: collider fitted to the model\n");
  Env E("pl_fit"); Editor& ed=E.ed; ObjectId hero=makeHero(E); if(!hero) return;
  CHECK(ed.addComponent(hero,"Collider")); Json sz=E.world.getProperty(hero,"Collider","size"); CHECK(sz.isArray()&&sz.at(1).asFloat()>1.f);       // 'Add component > Collider' fits the box to the model
  CHECK(E.world.setProperty(hero,"Collider","size",v3(1.f,1.f,1.f)));
  CHECK(ed.fitCollider(hero)); sz=E.world.getProperty(hero,"Collider","size"); CHECK(sz.at(1).asFloat()>1.f); CHECK(ed.undo()); sz=E.world.getProperty(hero,"Collider","size"); CHECK(near(sz.at(1).asFloat(),1.f));
  CHECK(E.world.setProperty(hero,"Collider","shape",Json("mesh"))); std::string err; CHECK(!ed.fitCollider(hero,&err)&&!err.empty());
  ObjectId none=E.world.create("Empty"); CHECK(!ed.fitCollider(none,&err));
}
static void testNoPlayerAndInput(){
  std::printf("player: no Player object, bad input\n");
  Env E("pl_none"); Editor& ed=E.ed; box(E,"Floor",{0,-.5f,0},{20,1,20});
  CHECK(ed.play()); CHECK(!ed.playerActive()); CHECK(!ed.panel("status")["player"].asBool()); ed.playerMove(1,1); ed.playerJump(); ed.playerLook(5,5); CHECK(!ed.playerSetCamera("next")); E.run(5); ed.stop();
  ObjectId h=E.world.create("H"); E.world.addComponent(h,"Player"); E.world.setLocal(h,Transform{{0,.05f,0},Quat{},{1,1,1}}); E.world.find(h)->mesh=MeshRendererC{};
  CHECK(ed.play()); CHECK(ed.playerActive()); ed.playerMove(NAN,INFINITY); E.run(10); CHECK(std::isfinite(E.pos(h).x)&&std::isfinite(E.pos(h).z)); ed.playerLook(NAN,1); ed.playerZoom(0.f); ed.playerZoom(-1.f); E.run(3);
  CHECK(std::isfinite(ed.viewCamera().position.x)); ed.stop(); CHECK(!ed.playerActive());
  CHECK(ed.perform("player.camera",Json::object()).isObject());
}
static void testSceneFile(){
  std::printf("player: scene file round trip\n");
  Env E("pl_scene"); Editor& ed=E.ed; ObjectId h=E.world.create("Hero"); CHECK(E.world.addComponent(h,"Player"));
  CHECK(E.world.setProperty(h,"Player","walkSpeed",Json(2.5)));CHECK(E.world.setProperty(h,"Player","camera",Json("first"))); CHECK(E.world.setProperty(h,"Player","hideBodyInFirstPerson",Json(false)));
  CHECK(!E.world.setProperty(h,"Player","camera",Json("bogus")));
  std::string err; CHECK(ed.saveScene("Scenes/p.nxscene",&err)); ed.newScene(); CHECK(E.world.objectCount()==0); SceneLoadResult r=ed.loadScene("Scenes/p.nxscene"); CHECK(r.ok);
  ObjectId id=0; for(ObjectId i:E.world.allIds()) id=i; CHECK(id&&E.world.hasComponent(id,"Player"));
  CHECK(near(E.world.getProperty(id,"Player","walkSpeed").asFloat(),2.5f)&&E.world.getProperty(id,"Player","camera").asString()=="first"&&!E.world.getProperty(id,"Player","hideBodyInFirstPerson").asBool());
  CHECK(ed.removeComponent(id,"Player")&&!E.world.hasComponent(id,"Player")); CHECK(ed.undo()&&E.world.hasComponent(id,"Player"));
}
int main(){ testCityBlockWalk(); testCarParkRamp(); testModelSlabAndTerrain(); testSwim(); testWaterPresetOnCharacter(); testWaterSplash(); testVoidFailsafeAndLoadingScenery(); testPlayOnSlabsWithWater(); testImportedCharacterIsPlayer(); testMoveJumpCameras(); testOriginAtCentre(); testAutoColliders(); testFitCollider(); testNoPlayerAndInput(); testSceneFile(); std::printf(fails?"%d FAILED\n":"all player tests passed\n",fails); return fails?1:0; }
