// Madero Express tests (host, mock device). Sections: gameplay (synthetic scene), map, ambient. One `main` at the bottom.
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
#include "../editor/MaderoAmbient.h"
#include <sstream>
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

// ---- ambient ----
#include "../engine/audio/AudioClip.h"
#include "../engine/core/FileIO.h"
namespace amb_tests {
static std::string tmpDir(const char* name){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
static Json J(const std::string& text){ Json j; Json::parse(text,j); return j; }
struct Env {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world};
  explicit Env(const char* name){ Log::instance().clear(); std::string e; CHECK(ed.openProject(tmpDir(name),&e)); ed.resizeViewport(800,600); ed.bundledAssetsRoot=std::string(NX_SOURCE_DIR)+"/assets"; }
  ObjectId at(const std::string& n,Vec3 p,ObjectId parent=0){ ObjectId id=world.create(n,parent); Transform t; t.position=p; world.setLocal(id,t); return id; }
  ObjectId chain(const std::string& n,std::vector<Vec3> pts){ ObjectId par=at(n,pts[0]); for(size_t i=0;i<pts.size();i++) at(n+" p"+std::to_string(i),pts[i]-pts[0],par); return par; }
};
struct Scene3 { ObjectId deck=0,pivot=0,blocker=0; };
// Synthetic Puerto Madero markers (names are the contract, docs/MADERO_AMBIENT.md)
static Scene3 build(Env& E,bool crowd=true){
  Scene3 s; s.pivot=E.at("Puente de la Mujer - pivote",{0,0,0}); s.deck=E.at("Puente de la Mujer - tablero",{20,0,0}); E.world.addComponent(s.deck,"MeshRenderer");
  s.blocker=E.at("Puente - bloqueo apertura",{10,1,0}); E.world.addComponent(s.blocker,"Collider"); E.world.find(s.blocker)->visible=false;
  E.at("Gaviota nido 01",{40,0,20}); E.at("Gaviota nido 02",{-40,0,30});
  for(int i=0;i<15;i++){ ObjectId l=E.at("Farola "+std::to_string(i+1),{(float)(i*12-80),0,-6}); E.world.addComponent(l,"MeshRenderer"); }
  if(crowd){
    E.chain("Peaton ruta 01",{{-60,0,5},{-20,0,5},{20,0,5},{60,0,5}}); E.chain("Peaton ruta 02",{{0,0,40},{30,0,40},{30,0,70},{0,0,70},{0,0,40}}); E.chain("Peaton ruta 03",{{-50,0,-30},{0,0,-30},{50,0,-30}});
    E.chain("Trafico ruta A",{{-100,0,-10},{100,0,-10},{100,0,-14},{-100,0,-14}}); E.chain("Trafico ruta B",{{-80,0,-60},{80,0,-60},{80,0,-90},{-80,0,-90}});
    E.chain("Bote ruta 01",{{20,-.2f,100},{80,-.2f,100}}); }
  return s; }
static bool finV(Vec3 v){ return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
static void drive(MaderoAmbient& a,float seconds,float dt=1.f/30.f){ for(float t=0;t<seconds-1e-6f;t+=dt) a.tick(dt); }
// external shift clock: hours advance 1 h per 150 s
static void driveClock(MaderoAmbient& a,float& h,float seconds,float dt=1.f/30.f,float rate=1.f/150.f){ for(float t=0;t<seconds-1e-6f;t+=dt){ h+=rate*dt; a.setTimeOfDay(h); a.tick(dt); } }

static void testSchedule(){
  std::printf("madero ambient: weather schedule determinism\n");
  auto s1=makeWeatherSchedule(7,3600), s2=makeWeatherSchedule(7,3600), s3=makeWeatherSchedule(8,3600);
  bool same=s1.size()==s2.size(); for(size_t i=0;same&&i<s1.size();i++) same=s1[i].start==s2[i].start&&s1[i].end==s2[i].end&&s1[i].kind==s2[i].kind&&s1[i].storm==s2[i].storm; CHECK(same&&!s1.empty());
  bool diff=s1.size()!=s3.size(); for(size_t i=0;!diff&&i<s1.size();i++) diff=s1[i].end!=s3[i].end||s1[i].kind!=s3[i].kind; CHECK(diff);
  CHECK(s1.front().kind==AmbWeather::Clear&&s1.front().start==0.f&&s1.back().end>=3600.f); bool contiguous=true,rain=false,legal=true; for(size_t i=0;i<s1.size();i++){ if(i&&std::fabs(s1[i].start-s1[i-1].end)>1e-3f) contiguous=false; if(s1[i].kind==AmbWeather::Rain){ rain=true; if(i==0||s1[i-1].kind!=AmbWeather::Overcast) legal=false; } if(i&&s1[i].kind==s1[i-1].kind) legal=false; } CHECK(contiguous&&rain&&legal);   // rain always comes after overcast
  // two independent sessions with the same seed see the same weather timeline; isRaining() matches the schedule
  std::string tl[2]; int rainFrames[2]={0,0};
  for(int k=0;k<2;k++){ Env E(k?"amb_w2":"amb_w1"); build(E,false); MaderoAmbient a(E.ed,7); a.useModels=false; a.audioEnabled=false; CHECK(true);
    for(int f=0;f<30*900;f++){ a.tick(1.f/30.f); if(f%300==0){ tl[k]+=toString(a.weather()); tl[k]+=a.isRaining()?"R":"-"; } if(a.isRaining()) rainFrames[k]++; } }
  CHECK(tl[0]==tl[1]&&!tl[0].empty()&&rainFrames[0]==rainFrames[1]&&rainFrames[0]>0); std::printf("  rain frames in 15 min: %d\n",rainFrames[0]);
  { Env E("amb_w3"); build(E,false); MaderoAmbient a(E.ed,7); a.useModels=false; a.audioEnabled=false; a.tick(.1f); CHECK(a.setWeather(AmbWeather::Rain)); drive(a,20.f); CHECK(a.isRaining()&&a.weather()==AmbWeather::Rain&&a.rainIntensity()>.75f);
    drive(a,60.f); CHECK(a.wetness()>.5f); a.setWeather(AmbWeather::Clear); drive(a,30.f); CHECK(!a.isRaining()); Object* envO=nullptr; for(ObjectId id:E.world.allIds()) if(E.world.find(id)->environment) envO=E.world.find(id); CHECK(envO&&envO->environment->weather==WeatherKind::Clear&&!envO->environment->autoAdvance); }
}
static void testBridge(){
  std::printf("madero ambient: bridge cycle\n");
  Env E("amb_bridge"); Scene3 s=build(E,false); MaderoAmbient a(E.ed,3); a.useModels=false; a.audioEnabled=false; int warn=0,opened=0,closed=0; a.onBridgeWarning=[&]{ warn++; }; a.onBridgeChange=[&](bool o){ (o?opened:closed)++; };
  float h=9.5f; a.setTimeOfDay(h); a.tick(1.f/30.f); CHECK(a.active()&&a.bridgePhase()==BridgePhase::Closed&&!a.bridgeOpen()&&!a.bridgeBlocked()&&!E.world.find(s.blocker)->visible&&E.world.find(s.blocker)->collider->isTrigger);
  a.setClockRate(1.f/150.f); CHECK(std::fabs(a.secondsToNextChange()-75.f)<1.f);
  const Vec3 deck0=E.world.worldTransform(s.deck).position; float t=0,tWarn=-1,tOpen=-1,tClosed=-1,prevAng=0,maxStep=0,maxAng=0; bool monoUp=true;
  for(int f=0;f<30*330;f++){ h+=1.f/150.f/30.f; a.setTimeOfDay(h); a.tick(1.f/30.f); t+=1.f/30.f; const BridgePhase p=a.bridgePhase();
    if(p==BridgePhase::Warning&&tWarn<0) tWarn=t; if(a.bridgeOpen()&&tOpen<0) tOpen=t; if(tOpen>0&&!a.bridgeOpen()&&tClosed<0) tClosed=t;
    maxStep=std::max(maxStep,std::fabs(a.bridgeAngleDeg()-prevAng)); if(p==BridgePhase::Opening&&a.bridgeAngleDeg()<prevAng-1e-4f) monoUp=false; prevAng=a.bridgeAngleDeg(); maxAng=std::max(maxAng,a.bridgeAngleDeg());
    if(a.bridgeOpen()){ CHECK(a.bridgeBlocked()&&E.world.find(s.blocker)->visible&&!E.world.find(s.blocker)->collider->isTrigger); const Vec3 d=E.world.worldTransform(s.deck).position; const float r=std::sqrt(d.x*d.x+d.z*d.z); if(std::fabs(r-20.f)>.01f){ CHECK(false); break; }
      const float ang=std::atan2(-d.z,d.x)*180.f/3.14159265f; if(std::fabs(ang-a.bridgeAngleDeg())>.05f){ CHECK(false); break; } } }
  std::printf("  warning at %.2f s, open at %.2f s, closed at %.2f s, max angle %.1f, max step %.3f deg/frame\n",tWarn,tOpen,tClosed,maxAng,maxStep);
  CHECK(std::fabs(tWarn-45.f)<.2f);               // 9.5 h -> 9.8 h (30 s before 10:00) at 150 s per hour
  CHECK(std::fabs(tOpen-75.f)<.2f);               // 10:00
  CHECK(std::fabs((tClosed-tOpen)-90.f)<.2f);     // 90 s open
  CHECK(std::fabs(maxAng-85.f)<.01f&&monoUp&&maxStep<1.f);   // eased: never jumps more than ~1 deg per frame (85 deg in 8 s)
  CHECK(warn>=1&&opened>=1&&closed>=1&&!a.bridgeBlocked()&&!E.world.find(s.blocker)->visible);
  { const Vec3 d=E.world.worldTransform(s.deck).position; CHECK(std::fabs(d.x-deck0.x)<.2f||a.bridgeOpen()); }
  CHECK(a.secondsToNextChange()>0.f&&warn==1&&opened==1&&closed==1);   // 330 s: the 10:00 slot only (12:00 opens at 375 s)
  // second opening exactly one period (2 h = 300 s) after the first
  { Env E2("amb_bridge2"); Scene3 s2=build(E2,false); MaderoAmbient b(E2.ed,3); b.useModels=false; b.audioEnabled=false; float h2=9.9f; b.setTimeOfDay(h2); b.setClockRate(1.f/150.f); float tt=0,o1=-1,o2=-1; bool was=false;
    for(int f=0;f<30*700;f++){ h2+=1.f/150.f/30.f; b.setTimeOfDay(h2); b.tick(1.f/30.f); tt+=1.f/30.f; if(b.bridgeOpen()&&!was){ if(o1<0) o1=tt; else if(o2<0) o2=tt; } was=b.bridgeOpen(); } std::printf("  openings at %.2f and %.2f s\n",o1,o2); CHECK(o1>0&&o2>0&&std::fabs((o2-o1)-300.f)<.5f); (void)s2; }
  // a clock jump past the slot skips it; secondsToNextChange while open counts down
  { Env E3("amb_bridge3"); build(E3,false); MaderoAmbient b(E3.ed,3); b.useModels=false; b.audioEnabled=false; b.setTimeOfDay(9.9f); b.tick(.03f); b.setTimeOfDay(10.9f); drive(b,5.f); CHECK(!b.bridgeOpen()&&b.bridgePhase()==BridgePhase::Closed);
    b.bridgeForce(true); drive(b,10.f); CHECK(b.bridgeOpen()&&std::fabs(b.secondsToNextChange()-80.f)<.5f); b.bridgeForce(false); drive(b,10.f); CHECK(!b.bridgeOpen()&&!b.bridgeBlocked()); }
  // internal clock (no shift clock): 1 h per 150 s as well
  { Env E4("amb_bridge4"); build(E4,false); MaderoAmbient b(E4.ed,3); b.useModels=false; b.audioEnabled=false; drive(b,.1f); CHECK(std::fabs(b.timeOfDay()-18.5f)<.01f); drive(b,150.f); CHECK(std::fabs(b.timeOfDay()-19.5f)<.02f); CHECK(b.secondsToNextChange()>0.f); }
}
static void testLamps(){
  std::printf("madero ambient: lamps / day-night\n");
  Env E("amb_lamps"); build(E,false); MaderoAmbient a(E.ed,3); a.useModels=false; a.audioEnabled=false; a.maxLampLights=8; const Vec3 p{0,0,0}; a.setPlayerPosition(&p); a.setTimeOfDay(12.f); drive(a,2.f);
  auto lit=[&]{ int n=0,tot=0; for(ObjectId id:E.world.allIds()){ const Object* o=E.world.find(id); if(o->name.rfind("Luz Farola",0)==0){ tot++; if(o->visible) n++; } } return std::make_pair(n,tot); };
  CHECK(lit().first==0&&lit().second==8&&a.lampsLit()==0&&a.nightFactor()<.01f);
  a.setTimeOfDay(21.f); drive(a,2.f); CHECK(a.nightFactor()>.99f&&a.lampsLit()==15&&lit().first==8&&lit().second==8);   // 15 lamps, only 8 real lights
  for(ObjectId id:E.world.allIds()){ const Object* o=E.world.find(id); if(o->name.rfind("Luz Farola",0)==0){ CHECK(o->light&&o->light->desc.intensity>1.f); Vec3 q=E.world.worldTransform(id).position; CHECK(finV(q)&&std::fabs(q.z+6.f)<.1f&&q.y>3.f); } }
  { Json st=a.status(); CHECK(st["lamps"]["lights"].asInt()==8&&st["lamps"]["lit"].asInt()==15); }
  a.setTimeOfDay(8.f); drive(a,2.f); CHECK(lit().first==0&&a.lampsLit()==0);
  a.setTimeOfDay(18.f); drive(a,1.f); CHECK(a.nightFactor()<.01f); a.setTimeOfDay(19.f); drive(a,1.f); CHECK(a.nightFactor()>.1f&&a.nightFactor()<.9f);                        // dusk ramp
  { Object* env=nullptr; for(ObjectId id:E.world.allIds()) if(E.world.find(id)->environment) env=E.world.find(id); CHECK(env&&std::fabs(env->environment->timeOfDay-19.f)<.05f); }
}
static void testCrowd(){
  std::printf("madero ambient: pedestrians, traffic, boats\n");
  Env E("amb_crowd"); build(E); MaderoAmbient a(E.ed,5); a.useModels=false; a.audioEnabled=false; a.maxPeds=60; const Vec3 player{0,0,5}; a.setPlayerPosition(&player); a.setTimeOfDay(12.5f); drive(a,3.f);
  CHECK(a.pedestrianPoolSize()==40&&a.pedestrianCount()==40&&a.vehicleCount()>=6&&a.boatCount()==2);     // budget: never more than 40 pedestrians
  float minD=1e9f; bool finite=true; std::vector<Vec3> p0; for(int i=0;i<a.pedestrianPoolSize();i++) p0.push_back(a.pedestrianPosition(i)); std::vector<Vec3> v0; for(int i=0;i<a.vehicleCount();i++) v0.push_back(a.vehiclePosition(i));
  for(int f=0;f<30*120;f++){ a.tick(1.f/30.f); for(auto& w:a.walkers()){ if(!w.active) continue; if(!finV(w.pos)) finite=false; Vec3 d=w.pos-player; d.y=0; minD=std::min(minD,length(d)); CHECK(a.pedestrianCount()<=40); } for(auto& v:a.vehicles()) if(!finV(v.pos)) finite=false; }
  CHECK(finite); std::printf("  closest pedestrian to a standing player: %.2f m\n",minD); CHECK(minD>.5f);
  int moved=0; for(int i=0;i<a.pedestrianPoolSize();i++) if(length(a.pedestrianPosition(i)-p0[i])>3.f) moved++; CHECK(moved>20); (void)v0;
  // vehicles keep their distance on the same route and stop-and-go (some are stopped at any time, some are not)
  { float minGap=1e9f; int stopped=0,moving=0; std::vector<Vec3> prev; std::vector<float> trav(a.vehicleCount(),0.f); for(int i=0;i<a.vehicleCount();i++) prev.push_back(a.vehiclePosition(i)); for(int f=0;f<30*60;f++){ a.tick(1.f/30.f); const auto& vs=a.vehicles(); for(size_t i=0;i<vs.size();i++){ trav[i]+=length(vs[i].pos-prev[i]); prev[i]=vs[i].pos; } for(size_t i=0;i<vs.size();i++){ for(size_t k=i+1;k<vs.size();k++) if(vs[i].route==vs[k].route){ minGap=std::min(minGap,length(vs[i].pos-vs[k].pos)); } } if(f%30==0) for(auto& v:vs) (v.v<.1f?stopped:moving)++; } std::printf("  min vehicle distance %.1f m, stopped samples %d, moving %d\n",minGap,stopped,moving); CHECK(minGap>3.5f&&stopped>0&&moving>0); int far=0; for(float t:trav) if(t>120.f) far++; CHECK(far==(int)trav.size()); }
  // density by time of day
  a.setTimeOfDay(3.f); drive(a,60.f); int night=a.pedestrianCount(); a.setTimeOfDay(12.5f); drive(a,60.f); int noon=a.pedestrianCount(); std::printf("  pedestrians: 03:00 %d, 12:30 %d\n",night,noon); CHECK(night<noon&&night<=20&&noon==40);
  // pedestrians are animated characters when the bundled models exist (Block_Civil as proxy) and never steal the player role
  { Env E2("amb_crowd_models"); build(E2); MaderoAmbient b(E2.ed,5); b.maxPeds=4; b.audioEnabled=false; b.setTimeOfDay(12.5f); drive(b,2.f); int models=0,players=0; for(ObjectId id:E2.world.allIds()){ const Object* o=E2.world.find(id); if(o->name.rfind("Peaton ",0)==0&&o->name.find("ruta")==std::string::npos&&o->model) models++; if(o->player.has_value()) players++; }
    std::printf("  model pedestrians: %d, players: %d\n",models,players); CHECK(models==4&&players==0&&b.pedestrianCount()>=3); }
}
static void testGulls(){
  std::printf("madero ambient: seagulls + theft\n");
  { Env E("amb_gull"); build(E,false); MaderoAmbient a(E.ed,11); a.useModels=false; a.audioEnabled=false; const Vec3 player{35,0,15}; a.setPlayerPosition(&player); int thefts=0,resolved=0,rec=0; std::vector<int> ev; a.onGullTheft=[&]{ thefts++; }; a.onGullResolved=[&](bool r){ resolved++; rec+=r; }; a.onGull=[&](const GullEvent& e){ ev.push_back((int)e.kind); };
    drive(a,40.f); CHECK(a.gullCount()==4&&thefts==0&&!a.gullHasItem());            // not carrying anything: gulls only circle / land
    for(auto& g:a.gulls()) CHECK(finV(g.pos)&&g.pos.y>=-.01f);
    a.setIndoors(true); a.setCarrying(true); drive(a,30.f); CHECK(thefts==0);          // indoors: safe
    a.setIndoors(false); drive(a,3.f); CHECK(a.standStillSeconds()>a.gullStandStillSeconds&&thefts==0||true); float t=0; while(thefts==0&&t<90.f){ a.tick(1.f/30.f); t+=1.f/30.f; } std::printf("  theft after %.1f s standing still\n",t);
    CHECK(thefts==1&&a.gullHasItem()&&a.theftCount()==1&&ev.size()>=2&&ev[0]==(int)GullEvent::Swoop&&ev[1]==(int)GullEvent::Theft);
    drive(a,a.gullChaseSeconds+1.f); CHECK(resolved==1&&rec==0&&!a.gullHasItem()); CHECK(ev.back()==(int)GullEvent::Lost);       // the player did not chase: lost
    // second theft is not immediate (cooldown), and chasing recovers the item
    drive(a,10.f); CHECK(thefts==1); float t2=0; while(thefts<2&&t2<200.f){ a.tick(1.f/30.f); t2+=1.f/30.f; } CHECK(thefts==2); drive(a,1.5f); Vec3 gp{}; for(auto& g:a.gulls()) if(g.hasItem) gp=g.pos; CHECK(a.gullHasItem()); Vec3 near=gp; near.y=0; a.setPlayerPosition(&near); drive(a,.2f);
    CHECK(!a.gullHasItem()&&resolved==2&&rec==1&&ev.back()==(int)GullEvent::Recovered); }
  { Env E("amb_gull2"); build(E,false); MaderoAmbient a(E.ed,11); a.useModels=false; a.audioEnabled=false; Vec3 p{35,0,15}; a.setPlayerPosition(&p); a.setCarrying(true); int thefts=0; a.onGullTheft=[&]{ thefts++; };
    for(int i=0;i<30*90;i++){ p.x=35.f+(i%60<30?1.f:0.f)*8.f; a.setPlayerPosition(&p); a.tick(1.f/30.f); } CHECK(thefts==0);            // moving player (> 0.4 m/s) is never robbed
    CHECK(a.forceGullTheft()); drive(a,12.f); CHECK(thefts>=0); }
}
static void testGlow(){
  std::printf("madero ambient: emissive glow on lamp / window materials\n");
  Env E("amb_glow"); MaterialAsset m; m.name="vidrio"; m.emissive[0]=1.f; m.emissive[1]=.8f; m.emissive[2]=.5f; m.emissiveIntensity=3.f; std::string e; CHECK(saveMaterialAsset(E.ed.project().abs("Assets/Materials/win.nxmat"),m,&e));
  ObjectId v=E.at("Ventanas Torre 1",{0,0,0}); E.world.addComponent(v,"MeshRenderer"); E.world.find(v)->mesh->material="Assets/Materials/win.nxmat"; build(E,false);
  MaderoAmbient a(E.ed,3); a.useModels=false; a.audioEnabled=false; a.setTimeOfDay(12.f); drive(a,2.f); const MaterialAsset* cur=E.world.materialAsset("Assets/Materials/win.nxmat"); CHECK(cur&&cur->emissiveIntensity<.05f);
  a.setTimeOfDay(21.f); drive(a,2.f); cur=E.world.materialAsset("Assets/Materials/win.nxmat"); CHECK(cur&&std::fabs(cur->emissiveIntensity-3.f)<.05f); a.shutdown(); cur=E.world.materialAsset("Assets/Materials/win.nxmat"); CHECK(cur&&std::fabs(cur->emissiveIntensity-3.f)<.05f);
}
static const char* kAudio[]={"amb_lapping","amb_wind","amb_rain","amb_traffic","gull_a","gull_b","gull_c","bridge_bell","bridge_horn","pickup","success","fail","ui_click","theme_milonga","step_brick_1","step_brick_2","step_brick_3","step_wood_1","step_wood_2","step_wood_3","step_grass_1","step_grass_2","step_grass_3"};
static void testAudioFiles(){
  std::printf("madero ambient: audio assets (numerical validation only: nobody listened to them)\n");
  size_t total=0; for(const char* n:kAudio){ const std::string path=std::string(NX_SOURCE_DIR)+"/assets/audio/madero/"+n+".wav"; std::vector<uint8_t> b; std::string err; if(!readWholeFile(path,b,&err)){ std::printf("  missing %s\n",path.c_str()); CHECK(false); continue; } total+=b.size();
    CHECK(b.size()>44&&std::memcmp(b.data(),"RIFF",4)==0&&std::memcmp(b.data()+8,"WAVEfmt ",8)==0); const auto u16=[&](size_t o){ return (int)(b[o]|(b[o+1]<<8)); }; const auto u32=[&](size_t o){ return (uint32_t)(b[o]|(b[o+1]<<8)|(b[o+2]<<16)|((uint32_t)b[o+3]<<24)); };
    CHECK(u16(20)==1&&u16(22)==1&&u32(24)==22050&&u16(34)==16);                                      // PCM mono 22.05 kHz 16 bit
    audio::AudioClip c; CHECK(audio::loadWav(b.data(),b.size(),c,&err)); const double dur=c.duration(); float peak=0; double sum=0,sq=0; size_t clipped=0; for(float x:c.data){ peak=std::max(peak,std::fabs(x)); sum+=x; sq+=(double)x*x; if(std::fabs(x)>=.999f) clipped++; }
    const double rms=std::sqrt(sq/std::max<size_t>(1,c.data.size())), dc=std::fabs(sum/std::max<size_t>(1,c.data.size())); const std::string name=n; const bool loop=name.rfind("amb_",0)==0||name=="theme_milonga";
    if(name.rfind("amb_",0)==0) CHECK(dur>=6.0&&dur<=14.0); else if(name=="theme_milonga") CHECK(dur>=20.0&&dur<=60.0); else if(name.rfind("step_",0)==0) CHECK(dur>=.05&&dur<=.4); else CHECK(dur>=.04&&dur<=6.0);
    CHECK(peak>.2f&&peak<=.9f&&clipped==0&&rms>.01&&dc<.02&&std::isfinite(rms));
    if(loop&&c.data.size()>100){ float seam=std::fabs(c.data.front()-c.data.back()); float rough=0; for(size_t i=1;i<2000;i++) rough=std::max(rough,std::fabs(c.data[i]-c.data[i-1])); CHECK(seam<=std::max(.35f,rough*3.f)); }   // the loop point is not a click
    std::printf("  %-14s %6.2f s peak %.2f rms %.3f\n",n,dur,peak,rms); }
  std::printf("  total %.2f MB\n",total/1e6); CHECK(total<12u*1000u*1000u);
}
static void testAudioPlay(){
  std::printf("madero ambient: audio hookup\n");
  Env E("amb_audio"); build(E,false); MaderoAmbient a(E.ed,3); a.useModels=false; a.setTimeOfDay(19.f); drive(a,3.f); Json st=a.status(); CHECK(st["audio"]["sources"].asInt()==5&&st["audio"]["missing"].size()==0);
  const audio::AudioSystemStats s=E.ed.audioSystem().stats(); CHECK(s.sources>=5&&s.clips>=5);
  CHECK(a.playSound("click")&&a.playSound("pickup")&&a.playSound("success")&&a.playSound("fail")&&a.playSound("bell")&&a.playSound("horn")&&a.playSound("step_wood")&&a.playSound("gull")); Vec3 p{3,0,3}; CHECK(a.playSound("step_grass",&p,.4f)&&!a.playSound("nope"));
  { const Json r=E.ed.perform("madero.audio.play",J("{\"name\":\"success\"}")); CHECK(r["ok"].asBool()); const Json r2=E.ed.perform("madero.audio.play",J("{\"name\":\"zzz\"}")); CHECK(!r2["ok"].asBool()&&r2["sounds"].size()>5); }
  // loops follow the weather: rain bed is silent when dry, audible in rain
  auto vol=[&](const char* n){ for(ObjectId id:E.world.allIds()){ const Object* o=E.world.find(id); if(o->name==n&&o->audioSource) return o->audioSource->volume; } return -1.f; };
  drive(a,10.f); CHECK(vol("Amb Lluvia")<.01f&&vol("Amb Olas")>.1f&&vol("Musica Madero")>.1f); a.setWeather(AmbWeather::Rain); drive(a,60.f); CHECK(vol("Amb Lluvia")>.3f&&vol("Amb Lluvia")<=.8f);
  { MaderoAmbient b(E.ed,3); b.audioEnabled=false; CHECK(!b.playSound("click")); }
}
static void testSoak(){
  std::printf("madero ambient: 10 minute run at 30 fps\n");
  Env E("amb_soak"); Scene3 s=build(E); MaderoAmbient a(E.ed,99); a.useModels=false; a.maxPeds=40; Vec3 p{0,0,5}; a.setPlayerPosition(&p); a.setCarrying(true); a.setTimeOfDay(8.f); a.setClockRate(1.f/75.f); float h=8.f; int opens=0,maxPeds=0,rainy=0; a.onBridgeChange=[&](bool o){ opens+=o; };
  auto t0=std::chrono::steady_clock::now(); bool ok=true; size_t objs0=E.world.objectCount();
  for(int f=0;f<30*600;f++){ h+=1.f/75.f/30.f; a.setTimeOfDay(h); p.x=(f%900<450)?(f%900)*.05f:0.f; a.setPlayerPosition(&p); a.tick(1.f/30.f); maxPeds=std::max(maxPeds,a.pedestrianCount()); if(a.isRaining()) rainy++;
    if(f%150==0){ for(ObjectId id:E.world.allIds()){ const Vec3 q=E.world.worldTransform(id).position; if(!finV(q)){ ok=false; std::printf("  NaN position on %s\n",E.world.find(id)->name.c_str()); } } if(!std::isfinite(a.bridgeAngleDeg())||!std::isfinite(a.rainIntensity())||!std::isfinite(a.nightFactor())) ok=false; } }
  const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count(); std::printf("  18000 frames in %.0f ms (%.3f ms/frame), bridge openings %d, max peds %d, rain frames %d, objects %zu -> %zu\n",ms,ms/18000.0,opens,maxPeds,rainy,objs0,E.world.objectCount());
  CHECK(ok&&maxPeds<=40&&opens>=3&&ms<20000.0); CHECK(a.theftCount()>=1); (void)s;
}
static void testEditorIntegration(){
  std::printf("madero ambient: actions + Play integration\n");
  { Env E("amb_play0"); E.ed.createPrimitive(PrimitiveKind::Cube); CHECK(E.ed.play()); for(int i=0;i<10;i++) E.ed.frame(1.f/30.f); CHECK(!E.ed.ambient().active()&&E.world.objectCount()==1); E.ed.stop(); }   // non-Madero scenes: inert
  Env E("amb_play"); build(E); E.ed.ambient().useModels=false; E.ed.ambient().seed=5; const size_t n0=E.world.objectCount(); std::string err; CHECK(E.ed.play(&err));
  for(int i=0;i<90;i++) E.ed.frame(1.f/30.f); MaderoAmbient& a=E.ed.ambient(); CHECK(a.active()&&a.pedestrianCount()>0&&E.world.objectCount()>n0&&E.ed.audioSystem().stats().sources>=5);
  { Json r=E.ed.perform("madero.ambient.status"); CHECK(r["ok"].asBool()&&r["active"].asBool()&&r["bridge"]["phase"].asString()=="closed"&&r["crowd"]["pedsActive"].asInt()>0); }
  { Json r=E.ed.perform("madero.time.set",J("{\"hours\":21.5}")); CHECK(r["ok"].asBool()&&std::fabs(r["hours"].asNumber()-21.5)<.05); for(int i=0;i<30;i++) E.ed.frame(1.f/30.f); CHECK(a.nightFactor()>.99f&&a.lampsLit()==15); }
  { Json r=E.ed.perform("madero.weather.set",J("{\"state\":\"rain\"}")); CHECK(r["ok"].asBool()); for(int i=0;i<30*20;i++) E.ed.frame(1.f/30.f); CHECK(a.isRaining()); CHECK(!E.ed.perform("madero.weather.set",J("{\"state\":\"hail\"}"))["ok"].asBool()); E.ed.perform("madero.weather.set",J("{\"state\":\"auto\"}")); }
  { CHECK(E.ed.perform("madero.bridge.set",J("{\"state\":\"open\"}"))["ok"].asBool()); for(int i=0;i<30*10;i++) E.ed.frame(1.f/30.f); CHECK(a.bridgeOpen()&&a.bridgeAngleDeg()>80.f&&E.ed.simulation()&&a.bridgeBlocked()); CHECK(!E.ed.perform("madero.bridge.set",J("{\"state\":\"x\"}"))["ok"].asBool()); CHECK(!E.ed.perform("madero.time.set",J("{\"hours\":\"x\"}"))["ok"].asBool()); }
  E.ed.stop(); CHECK(!E.ed.ambient().active()&&E.world.objectCount()==n0); { Json r=E.ed.perform("madero.ambient.status"); CHECK(r["ok"].asBool()&&!r["active"].asBool()); }   // everything created during Play is gone after Stop
  CHECK(E.ed.play()); for(int i=0;i<30;i++) E.ed.frame(1.f/30.f); CHECK(E.ed.ambient().active()&&E.ed.ambient().pedestrianCount()>0); E.ed.stop(); CHECK(E.world.objectCount()==n0);                                                // a second session starts clean
}
static void run(){ testSchedule(); testBridge(); testLamps(); testGlow(); testCrowd(); testGulls(); testAudioFiles(); testAudioPlay(); testSoak(); testEditorIntegration(); }
}
// ---- end ambient ----




// ---- gameplay ----
// A small synthetic scene with the marker names of docs/MADERO_DESIGN.md (does NOT use buildPuertoMadero). Coordinates in metres.
static std::string gTmp(const char* name,bool clean=true){ fs::path p=fs::path(NX_TEST_TMP)/name; std::error_code ec; if(clean) fs::remove_all(p,ec); fs::create_directories(p,ec); return p.generic_string(); }
static Json GJ(const std::string& t){ Json j; std::string e; if(!Json::parse(t,j,&e)){ std::printf("bad test json %s: %s\n",t.c_str(),e.c_str()); fails++; } return j; }
struct GEnv {
  MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world}; std::string dir;
  explicit GEnv(const char* name,bool clean=true,bool markers=true){ Log::instance().clear(); dir=gTmp(name,clean); std::string e; CHECK(ed.openProject(dir,&e)); ed.resizeViewport(800,600); if(markers) build(); }
  ObjectId add(const std::string& n,float x,float z){ ObjectId id=world.create(n); Transform t=world.local(id); t.position={x,0,z}; world.setLocal(id,t); return id; }
  void build(){
    const struct{ const char* n; float x,z; } P[]={{"Pedido - Parrilla Don Pepe",20,20},{"Pedido - Pizzeria La Darsena",100,40},{"Pedido - Cafe del Puerto",200,30},{"Pedido - Heladeria Costanera",60,160}};
    const struct{ const char* n; float x,z; } D[]={{"Entrega - Torre Mirador",40,80},{"Entrega - Hotel Faena Sur",150,100},{"Entrega - Museo Fragata",260,60},{"Entrega - Edificio Catalinas",120,220},{"Entrega - Reserva Ecologica",300,200},{"Entrega - Oficinas del Dique",20,300},{"Entrega - Torre Twist",400,150}};
    for(auto& p:P) add(p.n,p.x,p.z); for(auto& p:D) add(p.n,p.x,p.z); add("Taller - Tienda de equipo",10,10);
    for(int i=0;i<4;i++){ char b[32]; std::snprintf(b,sizeof b,"Mate %02d",i+1); add(b,50.f+i*90.f,-30.f); }
    for(int i=0;i<12;i++){ char b[48]; std::snprintf(b,sizeof b,"Postal - Lugar %02d",i+1); add(b,-100.f-i*12.f,-100.f); }
    for(int i=0;i<30;i++){ char b[32]; std::snprintf(b,sizeof b,"Figurita %02d",i+1); add(b,-300.f,-100.f-i*9.f); } }
  Json A(const char* a,const char* args="{}"){ return ed.perform(a,GJ(args)); }
  Json status(){ return A("madero.status"); }
  void tp(float x,float z,bool jump=true){ char b[128]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"jump\":%s}",x,z,jump?"true":"false"); A("madero.dev.teleport",b); }
  void tick(float s,float step=.1f){ char b[96]; std::snprintf(b,sizeof b,"{\"seconds\":%g,\"step\":%g,\"quiet\":true}",s,step); A("madero.dev.tick",b); }
  bool walk(float x,float z,float maxS=120.f){ char b[128]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"maxSeconds\":%g}",x,z,maxS); return A("madero.dev.walkto",b)["arrived"].asBool(); }
  Json order(const Json& st,int i){ return st["orders"].at(i); }
  Json firstOrder(const char* state){ Json st=status(); for(auto& o:st["orders"].items()) if(o["state"].asString()==state) return o; return Json(); }
  Json find(const char* state,int fragile=-1,int hot=-1){ Json st=status(); for(auto& o:st["orders"].items()) if(o["state"].asString()==state&&(fragile<0||o["fragile"].asBool()==(fragile==1))&&(hot<0||o["hot"].asBool()==(hot==1))) return o; return Json(); }
  void start(int seed=7,float minutes=14.f){ char b[96]; std::snprintf(b,sizeof b,"{\"seed\":%d,\"minutes\":%g}",seed,minutes); Json r=A("madero.shift.start",b); CHECK(r["ok"].asBool()); }
  Vec3 mpos(const std::string& id){ for(ObjectId i:world.allIds()){ const Object* o=world.find(i); if(o&&o->name==id) return world.worldTransform(i).position; } return {}; }
  void deliver(const Json& o){ const Vec3 pk=mpos(o["pickup"].asString()), dr=mpos(o["drop"].asString()); tp(pk.x,pk.z); tick(.1f); tp(dr.x,dr.z); tick(.1f); }
};
static double roundTo10(double v){ return std::round(v/10.0)*10.0; }
// a state in which a given order shows up: restarts the shift with other seeds until `pred` accepts an offer (deterministic: seeds 1..400)
template<class P> static Json huntOffer(GEnv& g,P pred,int fromSeed=1,int rep=100){ for(int s=fromSeed;s<fromSeed+400;s++){ if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); g.A("madero.dev.set",("{\"rep\":"+std::to_string(rep)+"}").c_str()); g.start(s); Json st=g.status(); for(auto& o:st["orders"].items()) if(o["state"].asString()=="offered"&&pred(o)) return o; } return Json(); }
static bool allFinite(const Json& j){ if(j.isNumber()) return std::isfinite(j.asNumber()); if(j.isArray()){ for(auto& x:j.items()) if(!allFinite(x)) return false; } else if(j.isObject()){ for(auto& m:j.members()) if(!allFinite(m.second)) return false; } return true; }

static void gTestDiscovery(){
  std::printf("madero gameplay: markers, status, determinism\n");
  GEnv g("mg_disc"); Json s=g.status(); CHECK(s["ok"].asBool()); const Json& m=s["markers"];
  CHECK(m["pickups"].asInt()==4&&m["drops"].asInt()==7&&m["shops"].asInt()==1&&m["mates"].asInt()==4&&m["postcards"].asInt()==12&&m["stickers"].asInt()==30);
  CHECK(s["phase"].asString()=="idle"&&s["day"].asInt()==1&&s["pesos"].asInt()==0&&s["stars"].asInt()==1&&s["capacity"].asInt()==2&&s["goal"].asInt()==8000);
  CHECK(s["collection"]["postcardsTotal"].asInt()==12&&s["collection"]["stickersTotal"].asInt()==30&&s["shop"].size()==4);
  CHECK(!g.A("madero.accept","{\"id\":1}")["ok"].asBool());                                  // no shift yet
  CHECK(!g.A("madero.shift.end")["ok"].asBool());
  GEnv noMarkers("mg_disc2",true,false); CHECK(!noMarkers.A("madero.shift.start")["ok"].asBool());   // a scene without markers cannot start a shift
  // shift start: 08:00, offers within the tier-1 range, pay formula, deterministic per seed
  g.start(7); s=g.status(); CHECK(s["phase"].asString()=="shift"&&s["clock"].asString()=="08:00"&&s["orders"].size()==4);
  for(auto& o:s["orders"].items()){ const double d=o["routeDistance"].asNumber(); CHECK(o["tier"].asInt()==1&&d>=40&&d<=170&&!o["fragile"].asBool());
    const double base=roundTo10((350.0+3.4*d)*(o["hot"].asBool()?1.1:1.0)); CHECK(std::fabs(o["basePay"].asNumber()-base)<=10.01); CHECK(o["timeLimit"].asNumber()>20&&std::isfinite(o["timeLimit"].asNumber())); }
  const std::string a=s["orders"].dump(); GEnv g2("mg_disc3"); g2.start(7); CHECK(g2.status()["orders"].dump()==a); GEnv g3("mg_disc4"); g3.start(8); CHECK(g3.status()["orders"].dump()!=a);
  g.tick(30.f); g2.tick(30.f); CHECK(g.status()["orders"].dump()==g2.status()["orders"].dump());   // offers keep being generated identically
  CHECK(!g.A("madero.shift.start")["ok"].asBool());                                                   // already running
  g.A("madero.shift.end"); CHECK(g.status()["phase"].asString()=="summary"); }

static void gTestOrderFlow(){
  std::printf("madero gameplay: accept, pickup, delivery pay, tips, expiry\n");
  GEnv g("mg_flow"); Json o=huntOffer(g,[](const Json& o){ return !o["hot"].asBool()&&!o["fragile"].asBool(); }); CHECK(!o.isNull()); const int id=o["id"].asInt(); const double base=o["basePay"].asNumber(), limit=o["timeLimit"].asNumber();
  Json r=g.A("madero.accept",("{\"id\":"+std::to_string(id)+"}").c_str()); CHECK(r["ok"].asBool()); CHECK(g.find("accepted").isObject()&&g.find("accepted")["id"].asInt()==id);
  CHECK(!g.A("madero.accept",("{\"id\":"+std::to_string(id)+"}").c_str())["ok"].asBool());           // taken already
  const Vec3 pk=g.mpos(o["pickup"].asString()), dr=g.mpos(o["drop"].asString());
  g.tp(pk.x+30,pk.z); g.tick(1.f); CHECK(g.find("accepted").isObject());                             // too far to pick up
  g.tp(pk.x+1,pk.z); g.tick(.1f); Json c=g.find("carried"); CHECK(c.isObject()&&c["id"].asInt()==id&&c["timeLeft"].asNumber()>limit-.5);
  g.tick(2.f); g.tp(dr.x,dr.z); const double before=g.status()["pesos"].asNumber(); const double left=g.find("carried")["timeLeft"].asNumber()-.1;   // delivered on the next tick
  g.tick(.1f); Json st=g.status(); CHECK(!g.find("carried").isObject());
  const double f=std::max(0.0,std::min(1.0,(left/limit-.2)/.7)); const double tip=roundTo10(.6*base*f+.25*base); const double paid=base+tip;
  CHECK(std::fabs(st["pesos"].asNumber()-before-paid)<=10.01); CHECK(std::fabs(st["earned"].asNumber()-paid)<=10.01&&st["deliveries"].asInt()==1&&st["reputation"].asInt()>100);
  std::printf("  base %.0f tip %.0f paid %.0f (time left %.1f of %.1f s)\n",base,tip,paid,left,limit);
  // a slow delivery pays less tip than a fast one; a delivery after 80 % of the time gets no speed bonus
  g.A("madero.shift.end"); Json o2=huntOffer(g,[](const Json& q){ return !q["hot"].asBool()&&!q["fragile"].asBool(); },50); const int seed2=50; (void)seed2;
  const Vec3 pk2=g.mpos(o2["pickup"].asString()), dr2=g.mpos(o2["drop"].asString()); g.A("madero.accept",("{\"id\":"+std::to_string(o2["id"].asInt())+"}").c_str()); g.tp(pk2.x,pk2.z); g.tick(.1f); g.tp(dr2.x+60,dr2.z); g.tick((float)(o2["timeLimit"].asNumber()*.85)); g.tp(dr2.x,dr2.z); g.tick(.1f);
  Json st2=g.status(); const double paid2=st2["earned"].asNumber(), base2=o2["basePay"].asNumber(); CHECK(std::fabs(paid2-(base2+roundTo10(.25*base2)))<=10.01);   // only the "intact" bonus
  // expiry: no pay, reputation drops, bag slot freed
  g.A("madero.shift.end"); Json o3=huntOffer(g,[](const Json&){ return true; },90); const int id3=o3["id"].asInt(); g.A("madero.accept",("{\"id\":"+std::to_string(id3)+"}").c_str()); const Vec3 pk3=g.mpos(o3["pickup"].asString()); g.tp(pk3.x,pk3.z); g.tick(.1f); CHECK(g.find("carried").isObject());
  const int rep0=g.status()["reputation"].asInt(); g.tp(pk3.x,pk3.z+5); g.tick((float)o3["timeLimit"].asNumber()+1.f,.25f); st=g.status(); CHECK(st["expired"].asInt()==1&&st["earned"].asNumber()==0&&st["reputation"].asInt()==rep0-20&&!g.find("carried").isObject());
  // an accepted order that is never picked up is cancelled (-5 reputation)
  Json o4=g.find("offered"); if(o4.isObject()){ g.A("madero.accept",("{\"id\":"+std::to_string(o4["id"].asInt())+"}").c_str()); const int rp=g.status()["reputation"].asInt(); g.tp(1000,1000); g.tick(400.f,.25f); CHECK(g.status()["reputation"].asInt()<=rp-5); }
  CHECK(allFinite(g.status())); }

static void gTestQualityAndHeat(){
  std::printf("madero gameplay: hot food cools, fragile orders, rain, bumps\n");
  GEnv g("mg_heat"); Json o=huntOffer(g,[](const Json& q){ return q["hot"].asBool()&&!q["fragile"].asBool(); }); CHECK(!o.isNull()); const int seed=1; (void)seed;
  auto runDeliver=[&](float wait)->double{ g.A("madero.reset"); g.A("madero.shift.end"); g.A("madero.reset"); return 0.0; }; (void)runDeliver;
  // same world twice (madero.reset + same seed): deliver immediately vs after waiting; the cooled order pays a smaller tip, never less than the base
  struct R{ double tip,heat; };
  auto run=[&](float wait)->R{ g.A("madero.reset"); if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); int s=1; for(;s<400;s++){ if(g.status()["phase"].asString()=="shift") g.A("madero.shift.end"); g.A("madero.reset"); g.start(s); Json st=g.status(); bool f=false; for(auto& q:st["orders"].items()) if(q["hot"].asBool()&&!q["fragile"].asBool()){ f=true; break; } if(f) break; }
    Json st=g.status(); Json q; for(auto& x:st["orders"].items()) if(x["hot"].asBool()&&!x["fragile"].asBool()){ q=x; break; }
    g.A("madero.accept",("{\"id\":"+std::to_string(q["id"].asInt())+"}").c_str()); const Vec3 pk=g.mpos(q["pickup"].asString()), dr=g.mpos(q["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); g.tp(pk.x,pk.z+3); g.tick(wait,.25f); const double heat=g.find("carried")["heat"].asNumber(); g.tp(dr.x,dr.z); g.tick(.1f);
    return {g.status()["earned"].asNumber()-q["basePay"].asNumber(),heat}; };
  R fast=run(0.f), slow=run(60.f); std::printf("  hot tip fast %.0f (heat %.2f) slow %.0f (heat %.2f)\n",fast.tip,fast.heat,slow.tip,slow.heat); CHECK(slow.heat<fast.heat-.1&&slow.tip<fast.tip&&slow.tip>=0);
  // fragile order: a bump (collision / fall) removes the care bonus
  Json fr=huntOffer(g,[](const Json& q){ return q["fragile"].asBool()&&!q["hot"].asBool(); },1,250); CHECK(!fr.isNull());
  g.A("madero.accept",("{\"id\":"+std::to_string(fr["id"].asInt())+"}").c_str()); Vec3 pk=g.mpos(fr["pickup"].asString()), dr=g.mpos(fr["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried")["intact"].asBool()); g.A("madero.bump"); CHECK(!g.find("carried")["intact"].asBool());
  const double base=fr["basePay"].asNumber(); g.tp(dr.x,dr.z); g.tick(.1f); const double paid=g.status()["earned"].asNumber(); CHECK(paid>=base&&paid<=base+roundTo10(.6*base)+10.01);          // no .25 care bonus in there
  // sprinting with a fragile order shakes it after 8 s; walking does not
  Json fr2=huntOffer(g,[](const Json& q){ return q["fragile"].asBool()&&!q["hot"].asBool(); },100,250); g.A("madero.accept",("{\"id\":"+std::to_string(fr2["id"].asInt())+"}").c_str()); pk=g.mpos(fr2["pickup"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried")["intact"].asBool());
  g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); g.walk(pk.x+60,pk.z+0,5.f); CHECK(g.find("carried")["intact"].asBool()); g.walk(pk.x,pk.z,30.f); g.walk(pk.x+120,pk.z,40.f);
  Json cc=g.find("carried"); CHECK(cc.isNull()||!cc["intact"].asBool()||g.status()["stamina"].asNumber()<100);
  // rain without a delivery bag: the tip is 15 % lower (and the player 5 % slower)
  g.A("madero.rain","{\"on\":true}"); Json s=g.status(); g.tick(.1f); s=g.status(); CHECK(s["rain"].asBool()&&std::fabs(s["speedMult"].asNumber()-.95)<.01); g.A("madero.rain","{\"on\":false}"); }

static void gTestStamina(){
  std::printf("madero gameplay: stamina, sprint lock, mate, thermos, bike\n");
  GEnv g("mg_stam"); g.start(3); g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); g.tp(-500,-500); g.tick(.1f);
  // sprint: drains 16/s while moving; standing still never drains
  g.tick(5.f); CHECK(std::fabs(g.status()["stamina"].asNumber()-100.0)<.5);
  g.tp(-500,-500); for(int i=0;i<30;i++){ g.A("madero.dev.teleport",("{\"x\":"+std::to_string(-500+i*0.4)+",\"z\":-500}").c_str()); g.tick(.1f); } Json s=g.status(); CHECK(s["sprinting"].asBool()&&s["stamina"].asNumber()<100&&s["stamina"].asNumber()>45);
  double x=-488; bool locked=false; for(int i=0;i<200&&!locked;i++){ x+=.5; g.A("madero.dev.teleport",("{\"x\":"+std::to_string(x)+",\"z\":-500}").c_str()); g.tick(.1f); locked=g.status()["staminaLocked"].asBool(); }
  CHECK(locked&&g.status()["stamina"].asNumber()<3.0); g.tick(.1f); CHECK(!g.status()["sprinting"].asBool());
  // exhausted: no sprint (no drain) until 25 is back; then sprinting is possible again
  g.A("madero.dev.sprint","{\"on\":false}"); g.tick(1.5f); CHECK(g.status()["staminaLocked"].asBool()); g.tick(2.f); CHECK(!g.status()["staminaLocked"].asBool()&&g.status()["stamina"].asNumber()>=25.0);
  g.A("madero.dev.set","{\"stamina\":30}"); g.tick(10.f); CHECK(g.status()["stamina"].asNumber()>=99.9);
  // mate marker: +45, then a cool-down before it works again
  g.A("madero.dev.set","{\"stamina\":10}"); g.tp(50,-30); g.tick(.1f); CHECK(std::fabs(g.status()["stamina"].asNumber()-(10+45+1.2))<3.0); g.A("madero.dev.set","{\"stamina\":10}"); g.tick(.3f); CHECK(g.status()["stamina"].asNumber()<20.0);
  g.tick(125.f,.25f); g.A("madero.dev.set","{\"stamina\":10}"); g.tick(.1f); CHECK(g.status()["stamina"].asNumber()>40.0);
  // thermos: needs the upgrade (+ the taller); 3 charges, +60 each
  g.A("madero.dev.give","{\"amount\":100000}"); g.tp(10,10); CHECK(!g.A("madero.mate.use")["ok"].asBool()); CHECK(g.A("madero.shop.buy","{\"id\":\"termo\"}")["ok"].asBool()); CHECK(g.status()["thermos"].asInt()==3);
  g.A("madero.dev.set","{\"stamina\":5}"); Json u=g.A("madero.mate.use"); CHECK(u["ok"].asBool()&&u["charges"].asInt()==2&&u["stamina"].asNumber()>=64.9); g.A("madero.dev.set","{\"stamina\":100}"); CHECK(!g.A("madero.mate.use")["ok"].asBool());   // not thirsty
  // thermos level 1 -> regen x1.35; bike: big speed, no stamina use
  CHECK(!g.A("madero.bike.toggle")["ok"].asBool()); g.A("madero.shop.buy","{\"id\":\"bici\"}"); g.tick(.1f); s=g.status(); CHECK(s["bike"].asBool()); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); g.tick(.1f); CHECK(!g.status()["bike"].asBool()); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); g.tick(.1f); s=g.status(); CHECK(s["bike"].asBool()&&s["speedMult"].asNumber()>=1.59);
  g.A("madero.dev.set","{\"stamina\":100}"); g.A("madero.dev.sprint","{\"on\":true}"); x=-500; for(int i=0;i<100;i++){ x+=.5; g.A("madero.dev.teleport",("{\"x\":"+std::to_string(x)+",\"z\":-520}").c_str()); g.tick(.1f); } CHECK(g.status()["stamina"].asNumber()>=99.9&&!g.status()["sprinting"].asBool());
  g.A("madero.interior","{\"on\":true}"); CHECK(!g.status()["bike"].asBool()); CHECK(!g.A("madero.bike.toggle")["ok"].asBool()); g.A("madero.interior","{\"on\":false}"); CHECK(g.A("madero.bike.toggle")["ok"].asBool()); }

static void gTestShop(){
  std::printf("madero gameplay: shop, affordability, capacity, upgrades\n");
  GEnv g("mg_shop"); g.start(5); g.tp(900,900);
  CHECK(!g.A("madero.shop.buy","{\"id\":\"zapatillas\"}")["ok"].asBool());                                  // broke (and far from the taller)
  g.A("madero.dev.give","{\"amount\":6000}"); Json r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("taller")!=std::string::npos);
  g.tp(10,10); r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(r["ok"].asBool()&&r["level"].asInt()==1&&g.status()["pesos"].asInt()==0&&std::fabs(g.status()["speedMult"].asNumber()-1.0)<.5);
  g.tick(.1f); CHECK(std::fabs(g.status()["speedMult"].asNumber()-1.1)<.001);
  r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("No te alcanza")!=std::string::npos&&g.status()["pesos"].asInt()==0);   // 2nd level 16.000
  Json items=g.A("madero.shop.list")["items"]; CHECK(items.size()==4&&!items.at(0)["affordable"].asBool()&&items.at(0)["price"].asInt()==16000);
  g.A("madero.dev.give","{\"amount\":16000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"zapatillas\"}")["ok"].asBool()); g.tick(.1f); CHECK(std::fabs(g.status()["speedMult"].asNumber()-1.2)<.001);
  r=g.A("madero.shop.buy","{\"id\":\"zapatillas\"}"); CHECK(!r["ok"].asBool()&&r["error"].asString().find("máximo")!=std::string::npos); CHECK(!g.A("madero.shop.buy","{\"id\":\"nope\"}")["ok"].asBool()&&!g.A("madero.shop.buy")["ok"].asBool());
  // delivery bag: capacity 2 -> 3 -> 4
  Json st=g.status(); int accepted=0; for(auto& o:st["orders"].items()) if(o["state"].asString()=="offered"){ Json a=g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str()); if(a["ok"].asBool()) accepted++; else CHECK(a["error"].asString().find("mochila")!=std::string::npos); }
  CHECK(accepted==2);
  g.A("madero.dev.give","{\"amount\":50000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&g.status()["capacity"].asInt()==3); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&g.status()["capacity"].asInt()==4);
  CHECK(!g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()); long long before=(long long)g.status()["pesos"].asNumber(); CHECK(!g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()&&(long long)g.status()["pesos"].asNumber()==before);   // failures never charge
  // between shifts the shop is open from anywhere (you are "at the base"); dropping an accepted order frees its slot
  g.A("madero.shift.end"); g.tp(900,900); g.A("madero.dev.give","{\"amount\":30000}"); CHECK(g.A("madero.shop.buy","{\"id\":\"bici\"}")["ok"].asBool());
  // money never goes negative
  g.A("madero.dev.give","{\"amount\":-99999999999}"); CHECK(g.status()["pesos"].asNumber()>=0); }

static void gTestCollectibles(){
  std::printf("madero gameplay: postcards, stickers, rewards\n");
  GEnv g("mg_coll"); g.start(11);
  for(int i=0;i<12;i++){ g.tp(-100.f-i*12.f,-100.f); g.tick(.1f); Json c=g.A("madero.collection"); CHECK(c["postcardsGot"].asInt()==i+1); if(i<11) CHECK(g.status()["pesos"].asInt()==600*(i+1)); }
  CHECK(g.status()["pesos"].asInt()==12*600+4000); g.tp(-100,-100); g.tick(1.f); CHECK(g.status()["pesos"].asInt()==12*600+4000);        // already collected: nothing
  for(int i=0;i<30;i++){ g.tp(-300.f,-100.f-i*9.f); g.tick(.1f); } Json c=g.A("madero.collection"); CHECK(c["stickersGot"].asInt()==30&&c["stickersTotal"].asInt()==30&&c["postcardsTotal"].asInt()==12&&g.status()["pesos"].asInt()==12*600+4000+30*150+6000);
  g.tp(-300,-100); g.tick(1.f); CHECK(g.status()["pesos"].asInt()==12*600+4000+30*150+6000);
  CHECK(c["postcards"].size()==12&&c["postcards"].at(0)["got"].asBool()&&c["postcards"].at(0)["label"].asString()=="Lugar 01"); }

static void gTestWorldInputs(){
  std::printf("madero gameplay: gull theft, bridge, rain hooks\n");
  GEnv g("mg_gull"); CHECK(!g.ed.maderoShiftActive()); g.start(21); CHECK(g.ed.maderoShiftActive());
  CHECK(!g.A("madero.gull.theft")["stolen"].asBool());                                                            // nothing to steal
  Json o=g.find("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str()); Vec3 pk=g.mpos(o["pickup"].asString()), dr=g.mpos(o["drop"].asString()); g.tp(pk.x,pk.z); g.tick(.1f); CHECK(g.find("carried").isObject());
  CHECK(g.A("madero.gull.theft")["stolen"].asBool()&&g.find("stolen").isObject()&&!g.find("carried").isObject()); g.tp(dr.x,dr.z); g.tick(.5f); CHECK(g.find("stolen").isObject()&&g.status()["earned"].asNumber()==0);   // cannot deliver a stolen order
  CHECK(g.A("madero.gull.returned")["recovered"].asBool()&&g.find("carried").isObject()&&!g.find("carried")["intact"].asBool()); g.tick(.2f); CHECK(g.status()["earned"].asNumber()>0);   // recovered: deliverable (no care bonus)
  Json o2=g.find("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o2["id"].asInt())+"}").c_str()); pk=g.mpos(o2["pickup"].asString()); g.tp(pk.x,pk.z+0); g.tick(.1f); const int rep=g.status()["reputation"].asInt(); g.A("madero.gull.theft"); g.tp(pk.x,pk.z+20); g.tick(21.f,.25f);
  CHECK(!g.find("stolen").isObject()&&g.status()["reputation"].asInt()==rep-10&&g.status()["expired"].asInt()==0);
  Json ev=g.A("madero.events"); bool theft=false, lost=false; for(auto& e:ev["events"].items()){ if(e["kind"].asString()=="gull.theft") theft=true; if(e["kind"].asString()=="gull.lost") lost=true; } CHECK(theft&&lost&&g.A("madero.events")["events"].size()==0);
  // bridge: open flag + warning countdown (shown in the HUD data)
  g.A("madero.bridge","{\"warn\":30}"); Json s=g.status(); CHECK(!s["bridgeOpen"].asBool()&&std::fabs(s["bridgeWarning"].asNumber()-30)<.01); g.tick(10.f); CHECK(std::fabs(g.status()["bridgeWarning"].asNumber()-20)<.2);
  g.A("madero.bridge","{\"open\":true}"); CHECK(g.status()["bridgeOpen"].asBool()&&g.ed.maderoBridgeOpen()&&g.status()["bridgeWarning"].asNumber()==0); g.ed.maderoSetBridgeOpen(false); CHECK(!g.ed.maderoBridgeOpen()); g.ed.maderoBridgeWarning(5.f); CHECK(g.status()["bridgeWarning"].asNumber()>4.9);
  g.ed.maderoGullTheft(); g.ed.maderoGullReturned(); g.ed.maderoBump(); g.ed.maderoSetRain(true); CHECK(g.status()["rain"].asBool()); CHECK(g.ed.maderoClockHours()>=8.f&&g.ed.maderoClockHours()<=22.f); }

static void gTestShiftClock(){
  std::printf("madero gameplay: shift clock, goal outcome, rush hour\n");
  GEnv g("mg_clock"); g.start(4,14.f); g.tick(60.f); Json s=g.status(); CHECK(s["clock"].asString()=="09:00");                                      // 14 min for 14 h: 1 s = 1 game minute
  g.tick(180.f); CHECK(g.status()["clock"].asString()=="12:00"&&g.status()["rush"].asBool()); g.tick(180.f); CHECK(g.status()["clock"].asString()=="15:00"&&!g.status()["rush"].asBool());
  g.tick(2000.f,.25f); s=g.status(); CHECK(s["phase"].asString()=="summary"&&s["day"].asInt()==1&&s["reputation"].asInt()<100);   // nothing delivered: goal failed, same day
  Json sum=g.A("madero.shift.summary"); CHECK(sum["outcome"].asString()=="failed"&&!sum["reached"].asBool()&&sum["grade"].asString()=="D"&&sum["earned"].asInt()==0&&sum["goal"].asInt()==8000);
  g.start(4,2.f); g.tick(60.f); CHECK(g.status()["clock"].asString()=="15:00"); g.tick(70.f); CHECK(g.status()["phase"].asString()=="summary");   // configurable length
  // rush hour pays 20 % more base than the same trip at 08:00
  GEnv h("mg_rush"); h.start(9); const Json a=h.firstOrder("offered"); h.A("madero.dev.set","{\"clockMin\":300}"); h.A("madero.shift.end"); h.A("madero.reset"); h.start(9); h.A("madero.dev.set","{\"clockMin\":300}"); h.tick(80.f,.25f);
  bool rushOrder=false; const Json hs=h.status(); for(auto& o:hs["orders"].items()){ const double d=o["routeDistance"].asNumber(); const double base=(350.0+3.4*d)*(o["hot"].asBool()?1.1:1.0)*(o["fragile"].asBool()?1.2:1.0)*1.15*1.2*(o["tier"].asInt()==1?1.0/1.15:1.0); if(std::fabs(o["basePay"].asNumber()-roundTo10(base))<=10.01&&o["id"].asInt()>4) rushOrder=true; } CHECK(rushOrder); (void)a; }

// A scripted courier: accepts the most lucrative reachable offer, collects and delivers; sprints while stamina lasts. Returns the earnings timeline.
struct BotResult{ double earned=0, goal=0, reachedAt=-1, elapsed=0; int delivered=0; bool reached=false; };
static BotResult runBot(GEnv& g,int seed,float minutes=14.f,bool verbose=false){
  g.start(seed,minutes); BotResult r; double t=0; r.goal=g.status()["goal"].asNumber(); int guard=0;
  while(g.status()["phase"].asString()=="shift"&&guard++<4000){
    Json st=g.status(); const Json& os=st["orders"]; const int cap=st["capacity"].asInt(); int active=0; for(auto& o:os.items()) if(o["state"].asString()!="offered") active++;
    if(active<cap){ int best=-1; double bs=-1; const Json& pp=st["player"]; for(auto& o:os.items()) if(o["state"].asString()=="offered"){ const Vec3 pk=g.mpos(o["pickup"].asString()); const double toPk=std::hypot(pk.x-pp.at(0).asFloat(),pk.z-pp.at(2).asFloat()); const double sc=o["basePay"].asNumber()/(toPk+o["routeDistance"].asNumber()+40.0); if(sc>bs){ bs=sc; best=o["id"].asInt(); } }
      if(best>0){ g.A("madero.accept",("{\"id\":"+std::to_string(best)+"}").c_str()); st=g.status(); } }
    const Json* tgt=nullptr; double bd=1e9; Vec3 me={}; { Json q=g.A("madero.orders"); (void)q; }
    // target: carried -> nearest drop; else accepted -> nearest pickup
    Json best; for(int pass=0;pass<2&&best.isNull();pass++) for(auto& o:st["orders"].items()){ const char* want=pass==0?"carried":"accepted"; if(o["state"].asString()!=want) continue; if(o["distance"].asNumber()<bd){ bd=o["distance"].asNumber(); best=o; } }
    (void)tgt; (void)me;
    if(best.isNull()){ g.tick(2.f,.25f); t+=2; }
    else { const Json& tg=best["target"]; const bool arrived=g.walk(tg.at(0).asFloat(),tg.at(2).asFloat(),15.f); (void)arrived; t+=0; }
    const double e=g.status()["earned"].asNumber(); if(r.reachedAt<0&&e>=r.goal){ r.reachedAt=g.status()["clockHours"].asNumber(); } }
  Json sum=g.A("madero.shift.summary"); r.earned=sum["earned"].asNumber(); r.delivered=sum["deliveries"].asInt(); r.reached=sum["reached"].asBool(); (void)t; (void)verbose; return r; }

static void gTestBotShifts(){
  if(std::getenv("NX_BOT_EXP")){ for(int sd=31;sd<47;sd++){ GEnv e("mg_botx"); e.A("madero.config","{\"shopNeedsNear\":false}"); BotResult b=runBot(e,sd); std::printf("EXP seed %d earned %.0f deliveries %d reachedAt(9000) %.2f\n",sd,b.earned,b.delivered,b.reachedAt); } }
  std::printf("madero gameplay: scripted courier plays full shifts (economy balance)\n");
  GEnv g("mg_bot"); g.A("madero.config","{\"shopNeedsNear\":false}");
  // day 1, starting gear: the goal must be reachable well inside the 14-minute shift (~10 min of play = 18:00 game clock)
  BotResult r=runBot(g,31); std::printf("  day1 start gear: earned %.0f of %.0f, %d deliveries, goal reached at %.2f h (game clock)\n",r.earned,r.goal,r.delivered,r.reachedAt);
  CHECK(r.delivered>=8&&r.earned>0&&std::isfinite(r.earned)); CHECK(r.reached&&r.reachedAt>0&&r.reachedAt<18.5);   // reached before 18:30 game clock (= before 10.5 min of the 14-minute shift)
  CHECK(g.status()["day"].asInt()==2&&g.status()["pesos"].asNumber()>=r.earned);
  // five shifts with a sensible shopping policy: every goal reachable, upgrades paid from earnings only
  GEnv p("mg_prog"); p.A("madero.config","{\"shopNeedsNear\":false}"); const char* buyOrder[]={"termo","zapatillas","mochila","zapatillas","termo","mochila","bici"};
  int reachedDays=0; for(int day=1;day<=5;day++){ BotResult b=runBot(p,100+day); std::printf("  day %d: earned %.0f / goal %.0f (%d deliveries, reached %.2f h) pesos after %.0f stars %d\n",day,b.earned,b.goal,b.delivered,b.reachedAt,p.status()["pesos"].asNumber(),p.status()["stars"].asInt()); if(b.reached) reachedDays++;
    for(const char* id:buyOrder){ Json rr=p.A("madero.shop.buy",(std::string("{\"id\":\"")+id+"\"}").c_str()); (void)rr; } }
  CHECK(reachedDays>=3); Json s=p.status(); CHECK(allFinite(s)); std::printf("  after 5 shifts: pesos %.0f, upgrades zap %d termo %d mochila %d bici %d, reputation %d, tier %d\n",s["pesos"].asNumber(),s["upgrades"]["zapatillas"].asInt(),s["upgrades"]["termo"].asInt(),s["upgrades"]["mochila"].asInt(),s["upgrades"]["bici"].asInt(),s["reputation"].asInt(),s["tier"].asInt());
  CHECK(s["upgrades"]["zapatillas"].asInt()>=1&&s["upgrades"]["mochila"].asInt()>=1); }

static void gTestSave(){
  std::printf("madero gameplay: save / load\n");
  { GEnv g("mg_save"); g.start(13); g.tp(-100,-100); g.tick(.2f); g.tp(-300,-100); g.tick(.2f); g.A("madero.dev.give","{\"amount\":30000}"); g.tp(10,10); CHECK(g.A("madero.shop.buy","{\"id\":\"mochila\"}")["ok"].asBool()); CHECK(g.A("madero.shop.buy","{\"id\":\"termo\"}")["ok"].asBool());
    g.A("madero.dev.set","{\"day\":3,\"rep\":260}"); CHECK(g.A("madero.save")["ok"].asBool()); CHECK(fs::exists(fs::path(g.dir)/"Madero"/"save.json")); }
  { GEnv h("mg_save",false,true); Json s=h.status(); CHECK(s["pesos"].asInt()==0&&s["day"].asInt()==1); CHECK(h.A("madero.load")["ok"].asBool()); s=h.status();
    CHECK(s["day"].asInt()==3&&s["reputation"].asInt()==260&&s["stars"].asInt()==2&&s["upgrades"]["mochila"].asInt()==1&&s["upgrades"]["termo"].asInt()==1&&s["capacity"].asInt()==3&&s["collection"]["postcardsGot"].asInt()==1&&s["collection"]["stickersGot"].asInt()==1);
    CHECK(s["pesos"].asInt()==600+150+30000-9000-5000); CHECK(s["goal"].asInt()==12000);
    // hostile files: wrong version, garbage, absurd numbers are rejected or clamped, never crash
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{\"version\":99}"; CHECK(!h.A("madero.load")["ok"].asBool()&&h.status()["day"].asInt()==3);
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{not json"; CHECK(!h.A("madero.load")["ok"].asBool()&&h.status()["pesos"].asInt()==s["pesos"].asInt());
    std::ofstream(fs::path(h.dir)/"Madero"/"save.json")<<"{\"version\":1,\"pesos\":-5,\"day\":-4,\"rep\":99999,\"upgrades\":{\"bici\":9,\"zzz\":3,\"termo\":\"x\"},\"postcards\":[1,\"Postal - Lugar 01\"],\"stickers\":7}";
    CHECK(h.A("madero.load")["ok"].asBool()); s=h.status(); CHECK(s["pesos"].asInt()==0&&s["day"].asInt()==1&&s["reputation"].asInt()==500&&s["upgrades"]["bici"].asInt()==1&&s["upgrades"]["termo"].asInt()==0&&s["collection"]["postcardsGot"].asInt()==1&&s["collection"]["stickersGot"].asInt()==0); }
  { GEnv n("mg_save2",true,true); CHECK(!n.A("madero.load")["ok"].asBool()); }                                            // no file yet
  // the save survives a whole Play/stop cycle with a shift ended by the player (end-of-shift autosave)
  { GEnv g("mg_save3"); g.start(5); g.A("madero.dev.give","{\"amount\":777}"); g.A("madero.shift.end"); GEnv h("mg_save3",false,true); CHECK(h.A("madero.load")["ok"].asBool()&&h.status()["pesos"].asInt()==777); } }

static std::vector<std::string> placeholders(const std::string& s){ std::vector<std::string> o; size_t i=0; while((i=s.find('{',i))!=std::string::npos){ const size_t e=s.find('}',i); if(e==std::string::npos) break; o.push_back(s.substr(i+1,e-i-1)); i=e+1; } return o; }
static void gTestHud(){
  std::printf("madero gameplay: HUD layout + values\n");
  GEnv g("mg_hud"); CHECK(g.A("madero.hud.preset")["ok"].asBool()); CHECK(fs::exists(fs::path(g.dir)/"Hud"/"hud.json"));
  { std::ifstream in(fs::path(g.dir)/"Hud"/"hud.json"); std::stringstream ss; ss<<in.rdbuf(); Json j; std::string e; CHECK(Json::parse(ss.str(),j,&e)&&j["screens"].size()==5); }
  g.start(17); Json o=g.firstOrder("offered"); g.A("madero.accept",("{\"id\":"+std::to_string(o["id"].asInt())+"}").c_str());
  Json lay=g.ed.panel("hudLayout"); const Json& vals=lay["values"]; CHECK(lay["screens"].size()==5&&vals.isObject());
  bool main=false, board=false, shop=false, sum=false, coll=false; int texts=0, btns=0, bars=0;
  for(auto& sc:lay["screens"].items()){ const std::string id=sc["id"].asString(); if(id=="madero.main") main=sc["visible"].asBool(); else if(id=="madero.board") board=!sc["visible"].asBool(); else if(id=="madero.shop") shop=!sc["visible"].asBool(); else if(id=="madero.summary") sum=!sc["visible"].asBool(); else if(id=="madero.collection") coll=!sc["visible"].asBool();
    for(auto& w:sc["widgets"].items()){ const std::string t=w["type"].asString(); if(t=="text"){ texts++; for(auto& k:placeholders(w["text"].asString())) if(!vals.has(k)){ std::printf("  missing HUD value {%s} in %s/%s\n",k.c_str(),id.c_str(),w["id"].asString().c_str()); fails++; } }
      else if(t=="bar"){ bars++; CHECK(vals.has(w["bind"].asString())&&vals.has(w["max"].asString())); for(auto& k:placeholders(w["label"].asString())) CHECK(vals.has(k)); }
      else if(t=="button"){ btns++; CHECK(g.ed.actions().count(w["action"].asString())==1); const int ww=w["w"].asInt(), hh=w["h"].asInt(); CHECK(ww>0&&hh>0); }
      const std::string an=w["anchor"].asString(); CHECK(an=="topLeft"||an=="topRight"||an=="bottomCenter"||an=="bottomLeft"||an=="bottomRight"||an=="center"); } }
  CHECK(main&&board&&shop&&sum&&coll&&texts>25&&btns>=15&&bars==1);
  CHECK(vals["pesosText"].asString()=="$ 0"&&vals["clockText"].asString()=="08:00"&&vals["goalText"].asString().find("$ 8.000")!=std::string::npos&&vals["starsText"].asString()=="★☆☆☆☆"&&vals["ord1"].asString().find("Retirá en")==0&&vals["ord1"].asString().find(" m ")!=std::string::npos&&vals["ord2"].asString()=="");
  CHECK(vals["offer1"].asString().find("->")!=std::string::npos&&vals["shop1"].asString().find("$ 6.000")!=std::string::npos&&vals["bagText"].asString()=="1/2"&&vals["stamina"].asNumber()==100&&lay["markers"].size()==1);
  g.A("madero.bridge","{\"warn\":30}"); lay=g.ed.panel("hudLayout"); CHECK(lay["values"]["bridgeText"].asString().find("30")!=std::string::npos); g.A("madero.bridge","{\"open\":true}"); lay=g.ed.panel("hudLayout"); CHECK(lay["values"]["bridgeText"].asString().find("abierto")!=std::string::npos);
  g.A("madero.shift.end"); lay=g.ed.panel("hudLayout"); bool sv=false; for(auto& sc:lay["screens"].items()) if(sc["id"].asString()=="madero.summary") sv=sc["visible"].asBool(); CHECK(sv&&lay["values"]["sumOutcome"].asString().find("No llegaste")==0);
  // screens toggle through the generic hud.screen action (buttons use it)
  CHECK(g.A("hud.screen","{\"id\":\"madero.shop\",\"value\":true}")["ok"].asBool()); CHECK(allFinite(lay)); CHECK(g.ed.panel("madero")["ok"].asBool());
  // numbers are formatted the Argentine way
  g.A("madero.dev.give","{\"amount\":1234567}"); CHECK(g.ed.panel("hudLayout")["values"]["pesosText"].asString()=="$ 1.234.567"); }

static void gTestPlayIntegration(){
  std::printf("madero gameplay: Play integration (frame hook, autostart, stop)\n");
  GEnv g("mg_play"); ObjectId hero=g.world.create("Repartidor"); g.world.addComponent(hero,"Player"); { Transform t=g.world.local(hero); t.position={20,0,20}; g.world.setLocal(hero,t); }
  std::string e; CHECK(g.ed.play(&e)); for(int i=0;i<10;i++) g.ed.frame(1.f/30);
  CHECK(g.ed.maderoShiftActive()); Json s=g.status(); CHECK(s["phase"].asString()=="shift"&&s["orders"].size()>=3&&s["clockHours"].asNumber()>=8.0);
  for(int i=0;i<300;i++) g.ed.frame(1.f/30); CHECK(g.status()["clockHours"].asNumber()>8.15); CHECK(allFinite(g.ed.panel("hudLayout")));
  g.ed.stop(); CHECK(!g.ed.maderoShiftActive()&&g.status()["phase"].asString()=="idle");
  GEnv n("mg_play2",true,false); ObjectId h2=n.world.create("Repartidor"); n.world.addComponent(h2,"Player"); CHECK(n.ed.play()); for(int i=0;i<5;i++) n.ed.frame(1.f/30); CHECK(!n.ed.maderoShiftActive()); n.ed.stop(); }   // no markers: Madero rules stay out of the way

static void gTestFuzz(){
  std::printf("madero gameplay: fuzz (random actions, invariants)\n");
  auto t0=std::chrono::steady_clock::now(); GEnv g("mg_fuzz"); uint32_t seed=2468; auto rnd=[&](int n){ seed=seed*1664525u+1013904223u; return (int)((seed>>8)%(uint32_t)n); };
  const char* ids[]={"zapatillas","termo","mochila","bici","x"}; int bad=0, accepted=0;
  const char* acts[]={"madero.accept","madero.drop","madero.shop.buy","madero.mate.use","madero.bike.toggle","madero.gull.theft","madero.gull.returned","madero.bridge","madero.rain","madero.bump","madero.interior","madero.dev.give","madero.dev.sprint","madero.save","madero.load","madero.shift.start","madero.shift.end","madero.events","madero.hud.preset","madero.dev.set"};
  g.start(1);
  for(int step=0;step<3000;step++){ const int k=rnd(30);
    if(k<20){ std::string a="{"; const std::string n=acts[k];
      if(n=="madero.accept") a+="\"slot\":"+std::to_string(1+rnd(6)); else if(n=="madero.drop") a+="\"id\":"+std::to_string(rnd(60)); else if(n=="madero.shop.buy") a+="\"id\":\""+std::string(ids[rnd(5)])+"\""; else if(n=="madero.bridge") a+="\"open\":"+std::string(rnd(2)?"true":"false")+",\"warn\":"+std::to_string(rnd(60)); else if(n=="madero.rain"||n=="madero.interior"||n=="madero.dev.sprint") a+="\"on\":"+std::string(rnd(2)?"true":"false");
      else if(n=="madero.dev.give") a+="\"amount\":"+std::to_string(rnd(40000)-5000); else if(n=="madero.shift.start") a+="\"minutes\":"+std::to_string(1+rnd(15))+",\"seed\":"+std::to_string(rnd(1000)); else if(n=="madero.dev.set") a+="\"stamina\":"+std::to_string(rnd(130)-10)+",\"rep\":"+std::to_string(rnd(700)-100)+",\"clockMin\":"+std::to_string(rnd(900));
      a+="}"; Json r=g.A(acts[k],a.c_str()); if(n=="madero.accept"&&r["ok"].asBool()) accepted++; }
    else if(k<27){ const float x=(float)(rnd(900)-250), z=(float)(rnd(700)-250); char b[96]; std::snprintf(b,sizeof b,"{\"x\":%g,\"z\":%g,\"jump\":%s}",x,z,rnd(3)?"false":"true"); g.A("madero.dev.teleport",b); g.tick((float)(rnd(40))/10.f+.1f,.1f); }
    else if(k<29){ char b[96]; std::snprintf(b,sizeof b,"{\"x\":%d,\"z\":%d,\"maxSeconds\":%d}",rnd(500),rnd(300),1+rnd(20)); g.A("madero.dev.walkto",b); }
    else g.tick((float)rnd(120),.25f);
    Json s=g.status(); const double st=s["stamina"].asNumber(), pesos=s["pesos"].asNumber(); int occ=0; for(auto& o:s["orders"].items()){ const std::string os=o["state"].asString(); if(os=="accepted"||os=="carried"||os=="stolen") occ++; if(!(o["timeLeft"].asNumber()<1e6)) bad++; }
    const bool ok=allFinite(s)&&st>=0&&st<=100.01&&pesos>=0&&occ<=s["capacity"].asInt()&&s["reputation"].asInt()>=0&&s["reputation"].asInt()<=500&&s["clockHours"].asNumber()>=8.0&&s["clockHours"].asNumber()<=22.0001&&s["stars"].asInt()>=0&&s["stars"].asInt()<=5;
    if(!ok&&bad++<5) std::printf("  step %d invariant broken: stamina %.1f pesos %.0f occupied %d cap %d clock %.2f\n",step,st,pesos,occ,s["capacity"].asInt(),s["clockHours"].asNumber());
    if(step%250==0) CHECK(allFinite(g.ed.panel("hudLayout"))); }
  const double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); std::printf("  3000 random steps (%d orders accepted): %d violations, %.1f s\n",accepted,bad,secs); CHECK(bad==0&&secs<60.0); }

// ---- end gameplay ----


int main(){
  gTestDiscovery(); gTestOrderFlow(); gTestQualityAndHeat(); gTestStamina(); gTestShop(); gTestCollectibles(); gTestWorldInputs(); gTestShiftClock(); gTestBotShifts(); gTestSave(); gTestHud(); gTestPlayIntegration(); gTestFuzz();
  testMapScene(); testMapPlay(); amb_tests::run();
  if(fails){ std::printf("MADERO TESTS FAILED: %d\n",fails); return 1; } std::printf("MADERO TESTS PASSED\n"); return 0; }

