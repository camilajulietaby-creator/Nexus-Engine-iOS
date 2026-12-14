// Madero Royale map tests (host, mock device): builds the arena through Editor::buildMaderoRoyale and validates EVERY marker against real geometry (ground ray, water, building colliders, overlap box).
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include "../editor/RoyaleWorld.h"
#include "physics/ScenePhysics.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
namespace fs=std::filesystem;
int fails=0;
#ifndef NX_SOURCE_DIR
#define NX_SOURCE_DIR "."
#endif
#ifndef NX_TEST_TMP
#define NX_TEST_TMP "."
#endif
static std::string tmpDir(const char* name){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
struct Env { MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  explicit Env(const char* n){ Log::instance().clear(); std::string e; CHECK(ed.openProject(tmpDir(n),&e)); ed.resizeViewport(800,600); ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; ed.bundledAnimationLibrary=ed.bundledAssetsRoot+"/animations"; } };
int main(){
  std::printf("royale map: build arena, collect markers, validate every marker\n");
  Env E("royale_map"); Editor& ed=E.ed; World& w=E.world; const auto t0=std::chrono::steady_clock::now(); std::string err; const bool built=ed.buildMaderoRoyale(&err); CHECK(built); if(!built){ std::printf("  build failed: %s\n",err.c_str()); return 1; }
  std::printf("  built in %.2f s, %zu objects\n",std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(),w.objectCount());
  CHECK(fs::exists(ed.project().abs("Scenes/MaderoRoyale.nxscene")));
  std::map<std::string,int> cnt; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(o) cnt[o->name]++; }
  for(auto& kv:cnt) if(kv.first.rfind("Loot",0)==0||kv.first.rfind("Aterrizaje",0)==0||kv.first.rfind("Cobertura",0)==0||kv.first.rfind("Zona centro",0)==0) CHECK(kv.second==1);   // unique marker names
  CHECK(cnt.count("Spawn jugador")==1&&cnt.count("Jugador")==1&&cnt.count("Dique 1")==1&&cnt.count("Puente de la Mujer - pivote")==1);   // Puerto Madero content kept
  for(const char* gone:{"Pedido - Parrilla El Dique","Entrega - Torre Cristal","Figurita 01","Mate 01","Peaton ruta 01","Puesto choripan 01","Postal - Fragata Museo"}) CHECK(cnt.count(gone)==0);
  Match m; mapCollect(ed,m); const MapMarkers& k=m.map; std::printf("  markers: loot %zu raro %zu aterrizaje %zu cobertura %zu\n",k.loot.size(),k.lootRare.size(),k.spawns.size(),k.cover.size());
  CHECK(k.valid&&k.loot.size()>=120&&k.lootRare.size()>=20&&k.spawns.size()>=12&&k.cover.size()>=60); CHECK(k.mapMax.x==600.f&&k.mapMax.z==450.f);
  std::vector<Vec3> zc; CHECK(mapZoneCandidates(ed,zc)>=10); std::printf("  zone centre candidates %zu\n",zc.size());
  // independent geometry validation (own ScenePhysics, own checks; does not call walkableWith)
  E.ed.update(); E.am.waitIdle(); E.ed.update();
  phys::ScenePhysics sp(w); ed.terrainSystem().bindPhysics(&sp); std::string first; sp.start(&first);
  struct Wb{ float x0,x1,z0,z1,y; }; std::vector<Wb> wbs; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(!o||!o->water) continue; const Vec3 p=w.worldTransform(i).position; wbs.push_back({p.x-o->water->sizeX*.5f,p.x+o->water->sizeX*.5f,p.z-o->water->sizeZ*.5f,p.z+o->water->sizeZ*.5f,p.y}); }
  auto check=[&](const char* kind,const std::vector<Vec3>& v,float minSep){ int bad=0; for(size_t i=0;i<v.size();i++){ const Vec3 p=v[i]; std::string why;
      if(!(p.x>=1.f&&p.x<=549.f&&p.z>=1.f&&p.z<=449.f)) why="outside map"; phys::SceneRayHit h; float gy=0;
      if(why.empty()){ if(!sp.raycast(Ray{{p.x,400,p.z},{0,-1,0}},800,h)) why="no ground"; else { gy=h.point.y; if(std::fabs(gy-p.y)>.6f) why="ground y mismatch (roof or hole)"; } }
      if(why.empty()) for(const Wb& q:wbs) if(p.x>q.x0&&p.x<q.x1&&p.z>q.z0&&p.z<q.z1&&gy<q.y+.02f) why="in water";
      if(why.empty()){ std::vector<ObjectId> hit; sp.overlapBox(Vec3{p.x,gy+1.2f,p.z},Vec3{.4f,.5f,.4f},Quat{},hit); for(ObjectId id:hit){ const Object* o=w.find(id); if(o&&!o->terrain&&o->name.rfind("Suelo",0)!=0&&o->name.rfind("Muelle",0)!=0&&o->name.rfind("Fondo",0)!=0) { why="intersects "+o->name; break; } } }
      if(why.empty()) for(const Vec3& q:{Vec3{p.x+1.f,0,p.z},Vec3{p.x-1.f,0,p.z},Vec3{p.x,0,p.z+1.f},Vec3{p.x,0,p.z-1.f}}){ if(sp.raycast(Ray{{p.x,gy+1.f,p.z},Vec3{q.x-p.x,0,q.z-p.z}},.5f,h)&&h.object&&!w.find(h.object)->terrain){ why="wall within 0.5 m: "+w.find(h.object)->name; break; } }
      if(why.empty()) for(size_t j=0;j<i;j++){ const Vec3 q=v[j]; if((p.x-q.x)*(p.x-q.x)+(p.z-q.z)*(p.z-q.z)<minSep*minSep){ why="too close to another marker"; break; } }
      if(!why.empty()){ bad++; std::printf("  BAD %s %zu (%.1f,%.2f,%.1f): %s\n",kind,i+1,p.x,p.y,p.z,why.c_str()); } }
    CHECK(bad==0); std::printf("  %s: %zu checked, %d bad\n",kind,v.size(),bad); };
  check("Loot",k.loot,5.f); check("Loot Raro",k.lootRare,7.f); check("Aterrizaje",k.spawns,15.f); check("Cobertura",k.cover,6.f); check("Zona centro",zc,10.f);
  { // cover is next to something solid (a collider within 6 m)
    int lone=0; for(const Vec3& p:k.cover){ std::vector<ObjectId> hit; sp.overlapSphere(Vec3{p.x,p.y+1.f,p.z},6.f,hit); bool solid=false; for(ObjectId id:hit){ const Object* o=w.find(id); if(o&&!o->terrain&&o->name.rfind("Suelo",0)!=0&&o->name.rfind("Muelle",0)!=0&&o->name.rfind("Fondo",0)!=0){ solid=true; break; } } if(!solid) lone++; } CHECK(lone==0); std::printf("  cover without a solid within 6 m: %d\n",lone); }
  // spread: markers cover several map zones (west bank, diques/quay, towers, reserve)
  { int z[4]={0,0,0,0}; for(const Vec3& p:k.loot) z[lootZoneOf(p)]++; std::printf("  loot per zone: %d %d %d %d\n",z[0],z[1],z[2],z[3]); for(int i=0;i<4;i++) CHECK(z[i]>=10); }
  // determinism: building twice gives the same marker positions
  { Env E2("royale_map2"); std::string e2; CHECK(E2.ed.buildMaderoRoyale(&e2)); Match m2; mapCollect(E2.ed,m2); CHECK(m2.map.loot.size()==k.loot.size()&&m2.map.cover.size()==k.cover.size()); bool same=m2.map.loot.size()==k.loot.size(); for(size_t i=0;same&&i<k.loot.size();i++) same=std::fabs(k.loot[i].x-m2.map.loot[i].x)<1e-3f&&std::fabs(k.loot[i].z-m2.map.loot[i].z)<1e-3f; CHECK(same); }
  // reload the saved scene: markers survive a round trip
  { SceneLoadResult lr=ed.loadScene("Scenes/MaderoRoyale.nxscene"); CHECK(lr.ok); Match m3; mapCollect(ed,m3); CHECK(m3.map.loot.size()==k.loot.size()&&m3.map.spawns.size()==k.spawns.size()); }
  // hostile / degenerate inputs
  { Env E3("royale_map3"); Match mm; mapCollect(E3.ed,mm); CHECK(!mm.map.valid&&mm.map.loot.empty());   // empty scene
    ObjectId a=E3.world.create("Loot 01"); ObjectId b=E3.world.create("Loot Raro 01"); ObjectId c=E3.world.create("Loot x1"); ObjectId d=E3.world.create("Loot 1x"); ObjectId e=E3.world.create("Loot "); ObjectId f=E3.world.create("Loot 99999999999"); (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;
    Match m4; mapCollect(E3.ed,m4); CHECK(m4.map.loot.size()==1&&m4.map.lootRare.size()==1);
    CHECK(!mapPointInWater(100.f,200.f)&&mapPointInWater(130.f,380.f)&&mapPointInWater(455.f,320.f)&&mapPointInWater(NAN,0.f)&&!mapInBounds(NAN,1.f,0.f)&&!mapInBounds(-1.f,1.f,0.f)&&mapInBounds(300.f,200.f,10.f)&&!mapInBounds(300.f,200.f,1e9f));
    MockDevice dv; Renderer rr{dv}; AssetManagerDesc ad{false,false,4,{}}; AssetManager am4{rr,ad}; Scene sc4; World w4{sc4,rr,am4}; Editor e4ed{w4}; std::string e4; CHECK(!e4ed.buildMaderoRoyale(&e4)&&!e4.empty()); }
  std::printf(fails?"ROYALE MAP TESTS FAILED (%d)\n":"ROYALE MAP TESTS PASSED\n",fails); return fails?1:0; }
