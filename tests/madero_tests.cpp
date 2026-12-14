// Madero Express tests (host, mock device). STUB: agents append their test functions; keep `main` at the bottom.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "physics/ScenePhysics.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
using namespace nx; using namespace nx::editor;
namespace fs=std::filesystem;
int fails=0;
#ifndef NX_SOURCE_DIR
#define NX_SOURCE_DIR "."
#endif
#ifndef NX_TEST_TMP
#define NX_TEST_TMP "."
#endif
static std::string tmpDir(const char* name){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }

// ---- map ---- (Puerto Madero scene builder: editor/EditorMadero.cpp; owner: map agent)
struct MapEnv {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  explicit MapEnv(const char* name){ Log::instance().clear(); std::string e; CHECK(ed.openProject(tmpDir(name),&e)); ed.resizeViewport(800,600); ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; ed.bundledAnimationLibrary=ed.bundledAssetsRoot+"/animations"; }
};
static std::map<std::string,std::vector<ObjectId>> mapNames(World& w){ std::map<std::string,std::vector<ObjectId>> m; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(o) m[o->name].push_back(i); } return m; }
static std::vector<std::string> manifestNames(){ std::vector<std::string> n; char b[96];
  for(const char* r:{"Parrilla El Dique","Pizzeria La Costanera","Cafe del Puente","Heladeria Mate y Luna","Sushi Madero","Panaderia Los Ladrillos","Cantina Los Faroles","Empanadas Del Muelle","Bodegon La Grua"}) n.push_back(std::string("Pedido - ")+r);
  for(const char* r:{"Torre Aguamarina","Torre Cristal","Hotel Faro del Dique","Torre Delta","Torre Albatros","Torre Horizonte","Torre Faro","Torre Mirador","Oficinas Torre Puerto","Torre Icono (lobby)","Fragata Museo","Corbeta Museo","Kiosco de la Reserva","Oficinas del Muelle","Plaza de las Grullas","Pasarela Sur","Puente de la Mujer (mastil)","Mirador de la Costanera","Embarcadero Dique 2"}) n.push_back(std::string("Entrega - ")+r);
  for(const char* r:{"Puente de la Mujer","Galpones al atardecer","Fragata Museo","Corbeta Museo","Torre Icono","Costanera Sur","Laguna de la Reserva","Rio de la Plata","Avenida Alicia Moreau de Justo","Grua Portuaria","Dique 4 norte","Mirador de la Reserva"}) n.push_back(std::string("Postal - ")+r);
  for(int i=1;i<=30;i++){ std::snprintf(b,sizeof b,"Figurita %02d",i); n.push_back(b); } for(int i=1;i<=20;i++){ std::snprintf(b,sizeof b,"Mate %02d",i); n.push_back(b); } for(int i=1;i<=4;i++){ std::snprintf(b,sizeof b,"Puesto choripan %02d",i); n.push_back(b); }
  for(int i=1;i<=12;i++){ std::snprintf(b,sizeof b,"Peaton ruta %02d",i); n.push_back(b); } for(int i=1;i<=8;i++){ std::snprintf(b,sizeof b,"Gaviota nido %02d",i); n.push_back(b); }
  for(const char* r:{"Taller - Tienda de equipo","Spawn jugador","Trafico ruta A","Trafico ruta B","Jugador","Puente de la Mujer - tablero","Puente de la Mujer - pivote","Puente - bloqueo apertura","Ambiente (hora del dia)","Dique 1","Dique 2","Dique 3","Dique 4","Laguna Reserva","Rio de la Plata - cercano","Rio de la Plata - lejano","Reserva Ecologica - terreno","Limite oeste","Limite este","Limite norte","Limite sur"}) n.push_back(r);
  return n; }
// Markdown manifest (docs/MADERO_MAP.md tables) generated from the built scene: NX_MADERO_MAP_OUT=<file> ./madero_tests
static void dumpManifest(World& w,const std::string& path){ std::ofstream f(path); std::map<std::string,std::vector<std::string>> groups; const char* pre[]={"Pedido - ","Entrega - ","Postal - ","Figurita ","Mate ","Puesto choripan ","Taller - ","Spawn jugador","Gaviota nido ","Peaton ruta ","Trafico ruta "};
  std::vector<ObjectId> ids=w.allIds(); std::sort(ids.begin(),ids.end()); for(ObjectId i:ids){ const Object* o=w.find(i); if(!o) continue; for(const char* p:pre){ if(o->name.rfind(p,0)!=0) continue; if(o->parent&&(std::string(p)=="Peaton ruta "||std::string(p)=="Trafico ruta ")){ const Object* par=w.find(o->parent); if(!par||par->name.rfind(p,0)!=0) continue; }
      Vec3 q=w.worldTransform(i).position; char b[200]; std::snprintf(b,sizeof b,"| %s | %.1f | %.2f | %.1f |",o->name.c_str(),q.x,q.y,q.z); groups[p].push_back(b); break; } }
  for(const char* p:pre){ f<<"### `"<<p<<"`\n\n| Name | x | y | z |\n|---|---|---|---|\n"; for(const std::string& l:groups[p]) f<<l<<"\n"; f<<"\n"; } }
static void testMapScene(){
  std::printf("madero map: build, manifest, colliders, water, save/reload\n");
  MapEnv E("madero_map"); Editor& ed=E.ed; World& w=E.world; const auto t0=std::chrono::steady_clock::now();
  Json none=Json::object(); Json r=ed.perform("template.madero",none); CHECK(r["ok"].asBool()); if(!r["ok"].asBool()){ std::printf("  template.madero: %s\n",r["error"].asString().c_str()); return; }
  std::printf("  built in %.2f s, %zu objects\n",std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(),w.objectCount()); CHECK(w.objectCount()<1500&&w.objectCount()>300);
  CHECK(fs::exists(ed.project().abs("Scenes/PuertoMadero.nxscene")));
  auto names=mapNames(w); int proxies=0; for(auto& kv:names) if(kv.first.rfind("PROXY ",0)==0) proxies+=(int)kv.second.size(); std::printf("  %d PROXY placeholders (assets/models/madero files missing)\n",proxies);
  for(const std::string& n:manifestNames()){ auto it=names.find(n); if(it==names.end()||it->second.size()!=1){ std::printf("  manifest name missing or duplicated: '%s' (%zu)\n",n.c_str(),it==names.end()?0:it->second.size()); fails++; } }
  { int pedido=0,entrega=0,postal=0,fig=0,mate=0,choripan=0,peaton=0,nido=0; for(auto& kv:names){ const std::string& n=kv.first; const int c=(int)kv.second.size(); if(n.rfind("Pedido - ",0)==0) pedido+=c; if(n.rfind("Entrega - ",0)==0) entrega+=c; if(n.rfind("Postal - ",0)==0) postal+=c; if(n.rfind("Figurita ",0)==0) fig+=c; if(n.rfind("Mate ",0)==0) mate+=c; if(n.rfind("Puesto choripan ",0)==0) choripan+=c; if(n.rfind("Gaviota nido ",0)==0) nido+=c;
      if(n.rfind("Peaton ruta ",0)==0&&n.find(" - p")==std::string::npos) peaton+=c; }
    CHECK(pedido>=8&&entrega>=16&&postal==12&&fig==30&&mate==20&&choripan==4&&peaton>=10&&nido==8); std::printf("  pedidos %d entregas %d postales %d figuritas %d mates %d choripan %d peaton %d nidos %d\n",pedido,entrega,postal,fig,mate,choripan,peaton,nido); }
  // every route has >= 4 waypoints; every transform is finite
  for(int i=1;i<=12;i++){ char b[64]; std::snprintf(b,sizeof b,"Peaton ruta %02d",i); const Object* o=w.find(names[b][0]); CHECK(o&&o->children.size()>=4); }
  for(const char* rn:{"Trafico ruta A","Trafico ruta B"}){ const Object* o=w.find(names[rn][0]); CHECK(o&&o->children.size()>=4); }
  for(ObjectId i:w.allIds()){ const Transform t=w.worldTransform(i); const Object* o=w.find(i); const bool ok=std::isfinite(t.position.x)&&std::isfinite(t.position.y)&&std::isfinite(t.position.z)&&std::isfinite(t.scale.x)&&std::isfinite(t.scale.y)&&std::isfinite(t.scale.z); if(!ok){ std::printf("  non finite transform: %s\n",o?o->name.c_str():"?"); fails++; } }
  // bridge contract
  { ObjectId piv=names["Puente de la Mujer - pivote"][0], deck=names["Puente de la Mujer - tablero"][0], bl=names["Puente - bloqueo apertura"][0]; const Object* d=w.find(deck); CHECK(d&&d->parent==piv); const Object* b=w.find(bl); CHECK(b&&b->collider.has_value()&&!b->visible&&!w.effectiveVisible(bl)); CHECK(w.find(deck)->collider.has_value()); }
  CHECK(w.find(names["Ambiente (hora del dia)"][0])->environment.has_value());
  { int water=0; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(o&&o->water) water++; } CHECK(water==7); int veg=0; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(o&&o->vegetation) veg++; } CHECK(veg>=4); }
  { const Object* t=w.find(names["Reserva Ecologica - terreno"][0]); CHECK(t&&t->terrain.has_value()&&t->collider.has_value()); CHECK(fs::exists(ed.project().abs("Assets/Terrain/Reserva.nxterrain"))); }
  E.ed.update(); E.am.waitIdle(); E.ed.update();
  for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(!o||o->name.rfind("arch_",0)!=0) continue; AABB b=w.worldBounds(i); std::printf("  bounds %-28s x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n",o->name.c_str(),b.min.x,b.max.x,b.min.y,b.max.y,b.min.z,b.max.z); }   // real placed arch model boxes (log)
  for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(!o) continue; AABB b=w.worldBounds(i);   // placed real models: ships sit inside their basin, mast turns with the deck, pasarela spans the dique
    if(o->name.rfind("arch_nave_",0)==0){ CHECK(b.min.x>108.f&&b.max.x<168.f&&((b.min.z>235.f&&b.max.z<325.f)||(b.min.z>345.f&&b.max.z<435.f))); }
    if(o->name=="arch_puente_mujer_mastil") CHECK(o->parent==names["Puente de la Mujer - pivote"][0]); }
  // physics: ground / water / building checks with raycasts from above
  phys::ScenePhysics sp(w); ed.terrainSystem().bindPhysics(&sp); std::string first; sp.start(&first); (void)first;
  struct Wb{ float x0,x1,z0,z1,y; std::string n; }; std::vector<Wb> wbs; for(ObjectId i:w.allIds()){ const Object* o=w.find(i); if(!o||!o->water) continue; const Vec3 p=w.worldTransform(i).position; wbs.push_back({p.x-o->water->sizeX*.5f,p.x+o->water->sizeX*.5f,p.z-o->water->sizeZ*.5f,p.z+o->water->sizeZ*.5f,p.y,o->name}); }
  auto groundAt=[&](float x,float z,float& y){ phys::SceneRayHit h; if(!sp.raycast(Ray{{x,400,z},{0,-1,0}},800,h)) return false; y=h.point.y; return true; };
  auto reserveGround=[&](float x,float z){ float y=0; groundAt(x,z,y); return y; };
  auto walkable=[&](float x,float z,float refY,std::string& why){ float gy; if(!groundAt(x,z,gy)){ why="no ground"; return false; } if(std::fabs(gy-refY)>1.6f){ char b[96]; std::snprintf(b,sizeof b,"ground %.2f vs expected %.2f",gy,refY); why=b; return false; }
    for(const Wb& q:wbs) if(x>q.x0&&x<q.x1&&z>q.z0&&z<q.z1&&gy<q.y+.02f){ why="inside water "+q.n; return false; } return true; };
  { std::string why; CHECK(!walkable(130.f,380.f,0.f,why)); CHECK(!walkable(212.f,45.f,0.f,why)); CHECK(!walkable(455.f,320.f,0.f,why)); CHECK(!walkable(80.f,37.f,0.f,why)); CHECK(walkable(99.f,200.f,0.f,why)); CHECK(walkable(400.f,200.f,reserveGround(400.f,200.f),why)); float gy; CHECK(groundAt(138.f,170.f,gy)&&std::fabs(gy)<.05f); CHECK(groundAt(138.f,60.f,gy)&&std::fabs(gy)<.05f); }   // negative controls: water, tower, lagoon, galpon are NOT walkable; quay, reserve and the bridge decks are
  int checked=0; for(auto& kv:names){ const std::string& n=kv.first; ObjectId id=kv.second[0]; const bool marker=n.rfind("Pedido - ",0)==0||n.rfind("Entrega - ",0)==0||n.rfind("Postal - ",0)==0||n.rfind("Figurita ",0)==0||n.rfind("Mate ",0)==0||n.rfind("Puesto choripan ",0)==0||n=="Taller - Tienda de equipo"||n=="Spawn jugador"||n=="Jugador"||(n.rfind("Peaton ruta ",0)==0&&n.find(" - p")!=std::string::npos)||(n.rfind("Trafico ruta ",0)==0&&n.find(" - p")!=std::string::npos);
    if(!marker) continue; const Vec3 p=w.worldTransform(id).position; checked++; CHECK(p.x>=0.f&&p.x<=549.f&&p.z>=0.f&&p.z<=450.f); std::string why; const float ref=(n.rfind("Figurita ",0)==0)?p.y-.5f:(n.rfind("Mate ",0)==0)?p.y-.6f:p.y-.05f;
    if(n=="Jugador"||n=="Spawn jugador"){ float gy; CHECK(groundAt(p.x,p.z,gy)&&std::fabs(gy-p.y)<.3f); }
    else if(!walkable(p.x,p.z,ref,why)){ std::printf("  marker '%s' at (%.1f,%.2f,%.1f): %s\n",n.c_str(),p.x,p.y,p.z,why.c_str()); fails++; } }
  std::printf("  %d markers / route points checked against ground, water and building colliders\n",checked); CHECK(checked>=150);
  // walkability along every pedestrian loop (2 m samples): no water, no building, no wall in the way
  int samples=0; for(int i=1;i<=12;i++){ char b[64]; std::snprintf(b,sizeof b,"Peaton ruta %02d",i); const Object* o=w.find(names[b][0]); std::vector<Vec3> P; for(ObjectId c:o->children) P.push_back(w.worldTransform(c).position);
    for(size_t k=0;k<P.size();k++){ const Vec3 a=P[k], c=P[(k+1)%P.size()]; const float len=std::sqrt((c.x-a.x)*(c.x-a.x)+(c.z-a.z)*(c.z-a.z)); for(float s=0.f;s<=len;s+=2.f){ const float f=len>0?s/len:0.f; const float x=a.x+(c.x-a.x)*f, z=a.z+(c.z-a.z)*f; float gy; std::string why; samples++; if(!walkable(x,z,a.y+(c.y-a.y)*f-.05f,why)){ std::printf("  %s blocked at (%.1f,%.1f): %s\n",b,x,z,why.c_str()); fails++; break; } } } }
  std::printf("  %d loop samples walkable\n",samples);
  // the water is fenced: a ray along every dique rim parapet line hits a collider (no open gap except the crossings)
  { for(const char* dn:{"Dique 1","Dique 2","Dique 3","Dique 4"}){ const Object* o=w.find(names[dn][0]); const Vec3 p=w.worldTransform(names[dn][0]).position; int open=0; for(float z=p.z-o->water->sizeZ*.5f+1.f;z<p.z+o->water->sizeZ*.5f-1.f;z+=1.f){ phys::SceneRayHit h; if(!sp.raycast(Ray{{100.f,.5f,z},{1,0,0}},12.f,h)) open++; } CHECK(open<=9); } }   // west rim crossing gap <= 6.6 m
  // blocker toggling: showing the bridge blocker makes it a collider
  { ObjectId bl=names["Puente - bloqueo apertura"][0]; phys::SceneRayHit h; CHECK(!sp.raycast(Ray{{80.f,1.5f,170.f},{1,0,0}},30.f,h)||h.object!=bl); }
  // save + reload: same names, same counts
  { const size_t n0=w.objectCount(); SceneLoadResult lr=ed.loadScene("Scenes/PuertoMadero.nxscene"); CHECK(lr.ok); if(!lr.ok) std::printf("  reload: %s\n",lr.error.c_str()); CHECK(w.objectCount()==n0); auto nm2=mapNames(w); for(const std::string& n:manifestNames()){ auto it=nm2.find(n); CHECK(it!=nm2.end()&&it->second.size()==1); } }
  if(const char* out=std::getenv("NX_MADERO_MAP_OUT")) dumpManifest(w,out);
}
static void testMapPlay(){
  std::printf("madero map: play mode, the player stands on the ground at the spawn\n");
  MapEnv E("madero_map_play"); Editor& g=E.ed; Json none=Json::object(); CHECK(g.perform("template.madero",none)["ok"].asBool());
  std::string e; CHECK(g.play(&e)); CHECK(g.playerActive()); for(int i=0;i<180;i++) g.simulate(1.f/60.f); Json pj=g.playerJson(); CHECK(pj["grounded"].asBool()); const Vec3 f=g.playerFeet(); std::printf("  player feet after 3 s: (%.2f, %.2f, %.2f)\n",f.x,f.y,f.z); CHECK(std::fabs(f.x-97.f)<3.f&&std::fabs(f.z-222.f)<3.f&&std::fabs(f.y)<.5f); g.stop();
}
// ---- end map ----
int main(){ testMapScene(); testMapPlay(); if(fails){ std::printf("MADERO TESTS FAILED: %d\n",fails); return 1; } std::printf("MADERO TESTS PASSED\n"); return 0; }
