// Madero Royale arena (G04): Editor::buildMaderoRoyale reuses buildPuertoMadero (same diques/galpones/torres/reserve), removes the courier markers and ambient pedestrians and adds
// the royale marker contract: "Loot NN" (>=120), "Loot Raro NN" (>=20, landmarks), "Aterrizaje NN" (>=12), "Cobertura NN" (>=60) + "Zona centro NN" (zone-centre candidates).
// Every marker is validated while building against the REAL scene: ground ray (y in -1.2..3, not a roof), analytic water, obstacle footprints (models, colliders), ScenePhysics overlap box.
// Nothing here was seen on a device; geometry validity is checked by tests/royale_map_tests.cpp on the Linux mock device.
#include "Editor.h"
#include "RoyaleTypes.h"
#include "RoyaleWorld.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace nx::editor {
namespace {
struct Box { float x0,x1,z0,z1,y0,y1; };
bool groundName(const std::string& n){ static const char* p[]={"Suelo","Muelle transversal","Fondo","Avenida","Vereda","Bicisenda","Paseo de los","Dique este","Plaza de las Torres","Costanera Sur - paseo","Linea","Cebra","Rio de la Plata","Reserva Ecologica - terreno","Limite"}; for(const char* q:p) if(n.rfind(q,0)==0) return true; return false; }
void gatherObstacles(World& w,std::vector<Box>& out){
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o||o->terrain||o->water||groundName(o->name)||!w.effectiveVisible(id)) continue;
    if(o->name.rfind("Puente de la Mujer",0)==0||o->name.rfind("Pasarela",0)==0) { if(o->name.find("baranda")==std::string::npos) continue; }   // decks are walkable; rails are obstacles
    if(!o->mesh&&!o->model&&!o->collider) continue; const Transform t=w.worldTransform(id); Box b{0,0,0,0,0,0}; bool ok=false;
    if(o->collider&&o->collider->shape==ColliderShape::Box){ const Vec3 sc=t.scale; Vec3 half{std::fabs(o->collider->size.x*sc.x)*.5f,std::fabs(o->collider->size.y*sc.y)*.5f,std::fabs(o->collider->size.z*sc.z)*.5f};
      const Vec3 f=t.rotation.rotate(Vec3{0,0,1}); if(std::fabs(f.x)>.7f) std::swap(half.x,half.z); const Vec3 c{t.position.x,t.position.y+o->collider->center.y*sc.y,t.position.z}; b={c.x-half.x,c.x+half.x,c.z-half.z,c.z+half.z,c.y-half.y,c.y+half.y}; ok=true; }
    if(o->mesh||o->model){ const AABB a=w.worldBounds(id); if(a.max.x>a.min.x&&a.max.z>a.min.z&&std::isfinite(a.max.x)&&std::isfinite(a.min.x)){ if(!ok) b={a.min.x,a.max.x,a.min.z,a.max.z,a.min.y,a.max.y}; else { b.x0=std::min(b.x0,a.min.x); b.x1=std::max(b.x1,a.max.x); b.z0=std::min(b.z0,a.min.z); b.z1=std::max(b.z1,a.max.z); b.y1=std::max(b.y1,a.max.y); } ok=true; } }
    if(!ok) continue; if(b.x1-b.x0>100.f||b.z1-b.z0>100.f||b.y1-b.y0<.4f||b.y0>3.f) continue; if(!std::isfinite(b.x0+b.x1+b.z0+b.z1)) continue; out.push_back(b); } }
bool nearBox(const std::vector<Box>& obs,float x,float z,float margin){ for(const Box& b:obs) if(x>b.x0-margin&&x<b.x1+margin&&z>b.z0-margin&&z<b.z1+margin) return true; return false; }
bool groundHit(phys::ScenePhysics* sp,float x,float z,float& y){ if(!sp) { y=0.f; return true; } phys::SceneRayHit h; if(!sp->raycast(Ray{{x,400.f,z},{0,-1,0}},800.f,h)) return false; y=h.point.y; return true; }
bool walkableWith(World& w,phys::ScenePhysics* sp,const std::vector<Box>* obs,float x,float z,float obsMargin,float& gy){
  if(!std::isfinite(x)||!std::isfinite(z)||!royale::mapInBounds(x,z,0.f)||royale::mapPointInWater(x,z)) return false; if(!groundHit(sp,x,z,gy)) return false; if(gy<-1.2f||gy>3.f) return false;
  if(obs&&nearBox(*obs,x,z,obsMargin)) return false;
  if(sp){ std::vector<ObjectId> hit; sp->overlapBox(Vec3{x,gy+1.15f,z},Vec3{.5f,.5f,.5f},Quat{},hit); for(ObjectId i:hit){ const Object* o=w.find(i); if(!o||o->terrain||groundName(o->name)) continue; return false; } }
  return true; }
struct Rng { uint32_t s; float f(){ s=s*1664525u+1013904223u; return (float)(s>>8)/16777216.f; } };
std::string pad(const char* p,int n){ char b[64]; std::snprintf(b,sizeof b,"%s %02d",p,n); return b; }
}
bool Editor::buildMaderoRoyale(std::string* err){
  if(project_.root().empty()){ if(err)*err="open a project first"; return false; }
  std::string e; if(!buildPuertoMadero(&e)){ if(err)*err="puerto madero: "+e; return false; }
  World& w=world(); static const char* drop[]={"Pedido - ","Entrega - ","Postal - ","Figurita ","Mate ","Puesto choripan ","Peaton ruta "};
  beginGroup("Madero Royale arena");
  { std::vector<ObjectId> kill; for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o||o->parent) continue; for(const char* p:drop) if(o->name.rfind(p,0)==0){ kill.push_back(id); break; } } for(ObjectId id:kill) w.destroy(id); }
  update(); update();
  std::vector<Box> obs; gatherObstacles(w,obs);
  phys::ScenePhysics sp(w); terrainSystem().bindPhysics(&sp); std::string first; sp.start(&first);
  Rng R{0x4D414445u}; std::vector<Vec3> all; float gy=0.f;
  auto spaced=[&](const std::vector<Vec3>& v,float x,float z,float d){ for(const Vec3& p:v) if((p.x-x)*(p.x-x)+(p.z-z)*(p.z-z)<d*d) return false; return true; };
  auto mk=[&](const char* pre,std::vector<Vec3>& v,float x,float z,float y){ v.push_back(Vec3{x,y,z}); ObjectId o=w.create(pad(pre,(int)v.size())); Transform t; t.position=Vec3{x,y,z}; w.setLocal(o,t); };
  std::vector<Vec3> loot,rare,land,cover,zone;
  struct Reg { float x0,x1,z0,z1; int n; };
  static const Reg regs[]={{9,21,10,440,8},{52,68,10,440,8},{94,106,10,440,24},{70,92,54,66,3},{70,92,164,176,3},{110,166,2,14,3},{110,166,106,124,3},{110,166,216,234,3},{110,166,326,344,3},{110,166,436,448,3},
    {170,197,10,440,18},{198,270,10,440,36},{272,298,10,440,12},{305,515,10,440,36}};
  for(const Reg& g:regs){ int got=0; for(int a=0;a<6000&&got<g.n;a++){ const float x=g.x0+R.f()*(g.x1-g.x0), z=g.z0+R.f()*(g.z1-g.z0); if(!walkableWith(w,&sp,&obs,x,z,1.2f,gy)||!spaced(loot,x,z,6.f)) continue; mk("Loot",loot,x,z,gy+.05f); got++; } }
  static const float lm[][2]={{71,225},{248,225},{212,70},{212,150},{252,70},{252,150},{212,300},{252,300},{212,385},{252,385},{178,35},{178,100},{178,310},{178,365},{173,287},{173,396},{106,170},{170,170},{106,60},{170,60},{410,60},{455,285},{420,320},{285,225},{340,330},{500,150},{95,300},{282,60}};
  for(const auto& c:lm){ bool done=false; for(float r=3.f;r<=22.f&&!done;r+=1.5f) for(int k=0;k<12&&!done;k++){ const float a=R.f()*6.2831853f; const float x=c[0]+std::cos(a)*r, z=c[1]+std::sin(a)*r; if(walkableWith(w,&sp,&obs,x,z,1.5f,gy)&&spaced(rare,x,z,8.f)&&spaced(loot,x,z,2.5f)){ mk("Loot Raro",rare,x,z,gy+.05f); done=true; } } }
  static const float ac[][2]={{15,90},{15,360},{60,230},{100,40},{100,400},{102,225},{138,2},{138,445},{185,70},{185,200},{185,340},{185,430},{235,20},{235,225},{235,430},{285,120},{285,330},{340,60},{340,200},{400,330},{420,120},{490,60},{490,260},{480,400},{380,430},{330,330}};
  for(const auto& c:ac){ bool done=false; for(float r=0.f;r<=40.f&&!done;r+=2.f) for(int k=0;k<10&&!done;k++){ const float a=R.f()*6.2831853f; const float x=c[0]+std::cos(a)*r, z=c[1]+std::sin(a)*r; if(walkableWith(w,&sp,&obs,x,z,2.f,gy)&&spaced(land,x,z,20.f)){ mk("Aterrizaje",land,x,z,gy+.05f); done=true; } } }
  { std::vector<Box> big; for(const Box& b:obs) if(b.y1-b.y0>=1.5f&&(b.x1-b.x0)>=2.f) big.push_back(b);
    for(int a=0;a<20000&&cover.size()<84&&!big.empty();a++){ const Box& b=big[(size_t)(R.f()*(float)big.size())%big.size()]; const int side=(int)(R.f()*4.f)&3; const float off=1.8f+R.f()*.6f; float x,z;
      if(side<2){ x=b.x0+R.f()*(b.x1-b.x0); z=side?b.z1+off:b.z0-off; } else { z=b.z0+R.f()*(b.z1-b.z0); x=(side==3)?b.x1+off:b.x0-off; }
      if(walkableWith(w,&sp,&obs,x,z,1.4f,gy)&&spaced(cover,x,z,7.f)) mk("Cobertura",cover,x,z,gy+.05f); } }
  for(float gx=40.f;gx<=500.f;gx+=40.f) for(float gz=50.f;gz<=400.f;gz+=50.f){ for(int k=0;k<12;k++){ const float x=gx+(R.f()-.5f)*30.f, z=gz+(R.f()-.5f)*34.f; if(royale::mapInBounds(x,z,30.f)&&x<510.f&&walkableWith(w,&sp,&obs,x,z,3.f,gy)){ mk("Zona centro",zone,x,z,gy+.05f); break; } } }
  terrainSystem().bindPhysics(nullptr); sp.stop();
  endGroup();
  if(loot.size()<120||rare.size()<20||land.size()<12||cover.size()<60){ if(err) *err="marker counts too low (loot "+std::to_string(loot.size())+", raro "+std::to_string(rare.size())+", aterrizaje "+std::to_string(land.size())+", cobertura "+std::to_string(cover.size())+")"; return false; }
  return saveScene("Scenes/MaderoRoyale.nxscene",err); }
namespace royale {
bool mapInBounds(float x,float z,float margin){ return std::isfinite(x)&&std::isfinite(z)&&x>=margin&&x<=549.f-margin&&z>=margin&&z<=450.f-margin; }
bool mapPointInWater(float x,float z){ if(!std::isfinite(x)||!std::isfinite(z)) return true;
  if(x>=108.f&&x<=168.f){ static const float zr[4][2]={{15,105},{125,215},{235,325},{345,435}}; for(const auto& r:zr) if(z>r[0]&&z<r[1]) return true; }
  const float dx=x-455.f, dz=z-320.f; if(dx*dx+dz*dz<32.f*32.f) return true; return x>=523.f; }
bool mapPointWalkable(Editor& ed,float x,float z,float* groundY){ float gy=0.f; if(!mapInBounds(x,z,0.f)||mapPointInWater(x,z)) return false;
  if(!walkableWith(ed.world(),ed.simulation(),nullptr,x,z,0.f,gy)) return false; if(groundY) *groundY=gy; return true; }
static bool num(const std::string& s,size_t from){ if(s.size()<=from) return false; for(size_t i=from;i<s.size();i++) if(s[i]<'0'||s[i]>'9') return false; return true; }
static void collect(Editor& ed,const char* pre,std::vector<Vec3>& out){
  const size_t n=std::strlen(pre); std::vector<std::pair<int,Vec3>> v; World& w=ed.world();
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o||o->name.compare(0,n,pre)!=0||o->name.size()<=n||o->name[n]!=' '||!num(o->name,n+1)||o->name.size()>n+7) continue; const Vec3 p=w.worldTransform(id).position; if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) continue; v.push_back({std::atoi(o->name.c_str()+n+1),p}); }
  std::sort(v.begin(),v.end(),[](const auto& a,const auto& b){ return a.first<b.first; }); for(auto& p:v) out.push_back(p.second); }
int mapZoneCandidates(Editor& ed,std::vector<Vec3>& out){ const size_t n0=out.size(); collect(ed,"Zona centro",out); return (int)(out.size()-n0); }
void mapCollect(Editor& ed,Match& m){ MapMarkers& k=m.map; k=MapMarkers(); collect(ed,"Loot Raro",k.lootRare); collect(ed,"Aterrizaje",k.spawns); collect(ed,"Cobertura",k.cover);
  { std::vector<Vec3> all; collect(ed,"Loot",all); World& w=ed.world(); (void)w; k.loot=all; }   // "Loot Raro NN" never matches "Loot NN" (second word is not numeric)
  k.valid=!k.loot.empty()&&!k.spawns.empty(); }
} }
