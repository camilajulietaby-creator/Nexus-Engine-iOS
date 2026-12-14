// Madero Express: Puerto Madero (Buenos Aires) scene builder, ~600 x 450 m, west -> east (see docs/MADERO_DESIGN.md, docs/MADERO_MAP.md).
// Ground = solid slabs (collider) with four rectangular basins cut out for the Diques; water = Water bodies (surface -1.2 m, floor -4 m) fenced by low parapets so nobody walks in;
// Reserva Ecologica = one Terrain tile (heightmap written from reserveH()) with a lagoon, paths painted on the splat map and Vegetation layers; river = two sea Water bodies.
// Architecture / props / vehicles come from assets/models/madero/*.glb when they exist (other agents), otherwise a named primitive proxy ("PROXY <file>") is placed so the scene always builds.
// Props / vehicles / NPC models face +Z (yaw 0 = heading +Z); their textures are external and copied to Assets/textures/madero.
// Model origin convention ASSUMED (UNVERIFIED until the asset agents publish): origin at the centre of the footprint on the ground, long axis +X (galpones 40 x 20 m: yaw 90 aligns them with +Z).
// Nothing here was seen on a device: visuals (water look, terrain, glass) are UNVERIFIED; geometry/markers are checked by tests/madero_tests.cpp on the Linux mock device.
#include "Editor.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
namespace nx::editor {
namespace fs=std::filesystem;
namespace {
float sstep(float t){ t=std::max(0.f,std::min(1.f,t)); return t*t*(3.f-2.f*t); }
constexpr float kLagX=455.f, kLagZ=320.f, kWaterY=-1.2f, kSeaY=-1.0f, kLagY=-.6f;
float reserveH(float x,float z){                                                              // world-space height of the Reserva terrain (x 300..600): flat entrance, soft mounds, lagoon bowl, beach sloping into the river
  float h=0.f; const float f=sstep((x-325.f)/25.f);
  static const float M[][4]={{360,120,25,.9f},{400,60,20,.7f},{490,150,22,.8f},{520,230,18,.6f},{370,330,24,.9f},{410,410,25,.7f},{510,400,22,.8f},{350,260,15,.5f},{440,60,16,.6f}};
  for(const auto& m:M){ const float dx=x-m[0], dz=z-m[1]; h+=m[3]*std::exp(-(dx*dx+dz*dz)/(m[2]*m[2]*.5f)); }
  h*=f; { const float dx=x-kLagX, dz=z-kLagZ; const float u=std::max(0.f,1.f-std::sqrt(dx*dx+dz*dz)/30.f); h-=2.2f*u*u*(3.f-2.f*u); }
  h-=1.1f*sstep((x-515.f)/45.f); h-=3.5f*sstep((x-560.f)/40.f); return h; }
float groundY(float x,float z){ return x<300.f?0.f:reserveH(x,z); }
struct Dique { const char* name; float a,b,zc; };                                              // water z-range [a,b] (x 108..168) and the z of its crossing
const Dique kDiques[4]={{"Dique 4",15.f,105.f,60.f},{"Dique 3",125.f,215.f,170.f},{"Dique 2",235.f,325.f,243.f},{"Dique 1",345.f,435.f,-1.f}};   // zc<0: no crossing (the frigate lies there)
const float kCross[4]={60.f,170.f,280.f,390.f};                                              // avenue crosswalks (z)
constexpr float kDx0=108.f, kDx1=168.f;
Json v3(float x,float y,float z){ Json a=Json::array(); a.push(Json(x)); a.push(Json(y)); a.push(Json(z)); return a; }
struct Mt { const char* key; float r,g,b,rough,metal,emis; };
const Mt kMats[]={{"asphalt",.09f,.09f,.10f,.92f,0,0},{"sidewalk",.55f,.54f,.50f,.9f,0,0},{"paving",.50f,.42f,.36f,.85f,0,0},{"plaza",.68f,.64f,.58f,.85f,0,0},{"brick",.55f,.20f,.12f,.9f,0,0},{"glass",.22f,.42f,.52f,.08f,.6f,0},{"glass2",.30f,.38f,.50f,.08f,.6f,0},
  {"white",.93f,.93f,.90f,.5f,0,0},{"steel",.35f,.37f,.40f,.4f,.7f,0},{"wood",.45f,.30f,.18f,.8f,0,0},{"leaf",.20f,.45f,.18f,.9f,0,0},{"ceibo",.75f,.20f,.25f,.9f,0,0},{"bikelane",.55f,.18f,.15f,.9f,0,0},
  {"yellow",.95f,.80f,.10f,.7f,0,0},{"concrete",.60f,.60f,.58f,.9f,0,0},{"beige",.80f,.72f,.60f,.9f,0,0},{"hull",.25f,.20f,.15f,.8f,0,0},{"blue",.15f,.30f,.70f,.5f,0,0},{"green",.15f,.50f,.25f,.6f,0,0},
  {"red",.80f,.15f,.10f,.6f,0,0},{"crane",.90f,.70f,.10f,.6f,.2f,0},{"figurita",1.f,.85f,.1f,.4f,0,1.5f},{"mate",.30f,.80f,.20f,.5f,0,1.2f},{"sign",1.f,.55f,.15f,.5f,0,2.f},{"fondo",.30f,.35f,.28f,.95f,0,0},{"road",.12f,.12f,.13f,.95f,0,0}};
struct Proxy { const char* file; float sx,sy,sz; const char* mat; bool sphere; };               // nominal size of each contract asset (the proxy and the fallback box collider)
const Proxy kProxies[]={{"arch_galpon_a.glb",40,14,20,"brick",false},{"arch_galpon_b.glb",40,14,20,"brick",false},{"arch_galpon_c.glb",40,14,20,"brick",false},{"arch_galpon_d.glb",40,14,20,"brick",false},
  {"arch_torre_vidrio_a.glb",24,90,24,"glass",false},{"arch_torre_vidrio_b.glb",24,90,24,"glass2",false},{"arch_torre_vidrio_c.glb",24,90,24,"glass",false},{"arch_torre_icono.glb",12,130,12,"glass2",false},
  {"arch_puente_mujer_mastil.glb",3,32,3,"white",false},{"arch_puente_mujer_tablero.glb",60,.6f,6.5f,"white",false},{"arch_nave_fragata.glb",52,12,11,"hull",false},{"arch_nave_corbeta.glb",28,8,8,"hull",false},
  {"arch_grua_portuaria.glb",7,26,7,"crane",false},{"arch_pasarela.glb",60,.6f,4.5f,"wood",false},{"prop_farol.glb",.3f,5,.3f,"steel",false},{"prop_banco.glb",1.8f,.9f,.6f,"wood",false},{"prop_bolardo.glb",.3f,.8f,.3f,"steel",false},
  {"prop_ecobici.glb",1.8f,1.1f,.6f,"green",false},{"prop_carrito_choripan.glb",2.f,2.2f,1.2f,"red",false},{"prop_arbol_sauce.glb",5,7,5,"leaf",true},{"prop_arbol_ceibo.glb",5,6,5,"ceibo",true},{"prop_palo_borracho.glb",5,9,5,"leaf",true},
  {"veh_colectivo.glb",2.6f,3.2f,11,"blue",false},{"veh_auto_a.glb",1.9f,1.5f,4.4f,"red",false},{"veh_auto_b.glb",1.9f,1.5f,4.4f,"white",false},{"veh_auto_c.glb",1.9f,1.5f,4.4f,"steel",false},{"veh_bote.glb",2.4f,1.f,6.f,"white",false}};
struct MP { Vec3 size{0,0,0}; int col=1; const char* name=nullptr; bool proxyOk=true; ObjectId parent=0; Vec3 colSize{0,0,0}, colCenter{0,0,0}, sc{0,0,0}; };   // sc: non-uniform scale override   // col: 0 none, 1 mesh (model) / box (proxy), 2 explicit box

struct Builder {
  Editor& ed; World& w; std::string err; int proxies=0, models=0, objects=0;
  std::map<std::string,std::string> mats; std::map<std::string,bool> modelOk; std::vector<std::array<float,4>> blocks;   // blocks: cx,cz,hx,hz of solid footprints (for random scatter)
  bool texCopied=false; std::vector<Vec3> used; uint32_t rng=20240601u;
  Builder(Editor& e):ed(e),w(e.world()){}
  float rnd(){ rng=rng*1664525u+1013904223u; return (float)(rng>>8)/16777216.f; }
  std::string mat(const std::string& key){ auto it=mats.find(key); if(it!=mats.end()) return it->second;
    std::string p=ed.createMaterial("M_"+key); for(const Mt& m:kMats) if(key==m.key&&!p.empty()){ std::string e; Json c=v3(m.r,m.g,m.b); ed.setMaterialParam(p,"baseColor",c,&e); ed.setMaterialParam(p,"roughness",Json(m.rough),&e); ed.setMaterialParam(p,"metallic",Json(m.metal),&e); if(m.emis>0.f){ ed.setMaterialParam(p,"emissiveColor",c,&e); ed.setMaterialParam(p,"emissiveIntensity",Json(m.emis),&e); } }
    mats[key]=p; return p; }
  ObjectId empty(const std::string& name,Vec3 pos,float yawDeg=0.f,ObjectId parent=0){ ObjectId o=w.create(name,parent); if(!o) return 0; Transform t; t.position=pos; t.rotation=Quat::fromAxisAngle({0,1,0},yawDeg*kPi/180.f); w.setLocal(o,t); objects++; return o; }
  void collider(ObjectId o,Vec3 size,Vec3 center={0,0,0}){ if(!w.addComponent(o,"Collider")) return; w.setProperty(o,"Collider","shape",Json("box")); w.setProperty(o,"Collider","size",v3(size.x,size.y,size.z)); if(center.x!=0||center.y!=0||center.z!=0) w.setProperty(o,"Collider","center",v3(center.x,center.y,center.z)); }
  ObjectId box(const std::string& name,Vec3 c,Vec3 size,const char* m,bool solid=false,float yawDeg=0.f,ObjectId parent=0,bool sphere=false){          // visible cube (or sphere) + optional unit box collider scaled by the transform
    ObjectId o=w.create(name,parent); if(!o) return 0; Transform t; t.position=c; t.scale=size; t.rotation=Quat::fromAxisAngle({0,1,0},yawDeg*kPi/180.f); w.setLocal(o,t); objects++;
    w.addComponent(o,"MeshRenderer"); w.setProperty(o,"MeshRenderer","primitive",Json(sphere?"sphere":"cube")); w.setProperty(o,"MeshRenderer","castShadows",Json(false)); const std::string mp=mat(m); if(!mp.empty()) w.setProperty(o,"MeshRenderer","material",Json(mp));
    if(solid) collider(o,{1,1,1}); return o; }
  ObjectId blocker(const std::string& name,Vec3 c,Vec3 size,float yawDeg=0.f,ObjectId parent=0){ ObjectId o=empty(name,c,yawDeg,parent); if(!o) return 0; Transform t=w.local(o); t.scale=size; w.setLocal(o,t); collider(o,{1,1,1}); return o; }   // invisible wall
  void block(float cx,float cz,float hx,float hz){ blocks.push_back({cx,cz,hx,hz}); }
  bool haveModel(const std::string& file){ auto it=modelOk.find(file); if(it!=modelOk.end()) return it->second; std::error_code ec; bool ok=!ed.bundledAssetsRoot.empty()&&fs::is_regular_file(ed.bundledAssetsRoot+"/models/madero/"+file,ec);
    if(ok){ fs::create_directories(ed.project().abs("Assets/Models/Madero"),ec); fs::copy_file(ed.bundledAssetsRoot+"/models/madero/"+file,ed.project().abs("Assets/Models/Madero/"+file),fs::copy_options::overwrite_existing,ec); ok=!ec;
      const std::string ts=ed.bundledAssetsRoot+"/textures/madero"; if(ok&&fs::is_directory(ts,ec)&&!texCopied){ texCopied=true; fs::create_directories(ed.project().abs("Assets/textures/madero"),ec); fs::copy(ts,ed.project().abs("Assets/textures/madero"),fs::copy_options::recursive|fs::copy_options::overwrite_existing,ec); } }   // glb textures are external (../../textures/madero relative to Assets/Models/Madero)
    modelOk[file]=ok; return ok; }
  // placeMaderoModel: the bundled model when assets/models/madero/<file> exists, else a named primitive proxy ("PROXY <file>", nominal size) so the scene always builds. pos = centre of the footprint on the ground.
  ObjectId placeMaderoModel(const std::string& file,Vec3 pos,float yawDeg,float scale=1.f,const MP& mp=MP()){
    Transform t; t.position=pos; t.rotation=Quat::fromAxisAngle({0,1,0},yawDeg*kPi/180.f);
    if(haveModel(file)){ ObjectId o=w.create(mp.name?mp.name:fs::path(file).stem().string(),mp.parent); if(!o) return 0; t.scale=mp.sc.x>0.f?mp.sc:Vec3{scale,scale,scale}; w.setLocal(o,t); objects++; models++; w.addComponent(o,"Model"); w.setProperty(o,"Model","path",Json("Assets/Models/Madero/"+file));
      if(mp.col==1){ if(w.addComponent(o,"Collider")){ w.setProperty(o,"Collider","shape",Json("mesh")); w.setProperty(o,"Collider","mesh",Json("")); } } else if(mp.col==2) collider(o,mp.colSize,mp.colCenter); return o; }
    if(!mp.proxyOk) return 0;
    const Proxy* pr=nullptr; for(const Proxy& q:kProxies) if(file==q.file) pr=&q; Vec3 sz=mp.size.x>0.f?mp.size:(pr?Vec3{pr->sx,pr->sy,pr->sz}:Vec3{2,2,2}); sz=sz*scale; const char* m=pr?pr->mat:"concrete";
    ObjectId o=box(mp.name?std::string(mp.name):"PROXY "+file,{pos.x,pos.y+sz.y*.5f,pos.z},sz,m,false,yawDeg,mp.parent,pr&&pr->sphere); if(!o) return 0; proxies++;
    if(mp.col==1) collider(o,{1,1,1}); else if(mp.col==2) collider(o,{mp.colSize.x/sz.x,mp.colSize.y/sz.y,mp.colSize.z/sz.z},{mp.colCenter.x/sz.x,(mp.colCenter.y-sz.y*.5f)/sz.y,mp.colCenter.z/sz.z}); return o; }   // colCenter is relative to pos (ground base); the proxy origin is its centre
  ObjectId mk(const std::string& name,float x,float z,float dy=.05f){ ObjectId o=empty(name,{x,groundY(x,z)+dy,z}); used.push_back({x,0,z}); return o; }
  ObjectId mkAt(const std::string& name,float x,float y,float z){ return empty(name,{x,y,z}); }
  // closed waypoint chain: parent empty at the first point, children "<name> - pK" (world positions = the points, last connects to the first)
  void route(const std::string& name,const std::vector<std::array<float,2>>& pts){ ObjectId r=empty(name,{pts[0][0],groundY(pts[0][0],pts[0][1])+.05f,pts[0][1]}); if(!r) return;
    for(size_t i=0;i<pts.size();i++){ ObjectId c=w.create(name+" - p"+std::to_string(i+1),r); Transform t; t.position={pts[i][0]-pts[0][0],groundY(pts[i][0],pts[i][1])-groundY(pts[0][0],pts[0][1]),pts[i][1]-pts[0][1]}; w.setLocal(c,t); objects++; } }
  bool blocked(float x,float z,float m)const{ for(const auto& b:blocks) if(std::fabs(x-b[0])<b[2]+m&&std::fabs(z-b[1])<b[3]+m) return true;
    for(const Dique& d:kDiques) if(x>kDx0-m&&x<kDx1+m&&z>d.a-m&&z<d.b+m) return true;
    const float dx=x-kLagX, dz=z-kLagZ; if(dx*dx+dz*dz<28.f*28.f) return true; if(x>535.f) return true; if(x>19.f&&x<51.f) return true; if(x<4.f||z<3.f||z>447.f) return true; return false; }
  bool scatterPoint(float x0,float z0,float x1,float z1,float& ox,float& oz){ for(int k=0;k<400;k++){ const float x=x0+rnd()*(x1-x0), z=z0+rnd()*(z1-z0); if(blocked(x,z,1.5f)) continue; bool near=false; for(const Vec3& u:used) if(std::fabs(u.x-x)<3.f&&std::fabs(u.z-z)<3.f){ near=true; break; } if(near) continue; ox=x; oz=z; return true; } return false; }
};
}

bool Editor::buildPuertoMadero(std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  if(project_.root().empty()) return fail("open a project first");
  newScene(); beginGroup("Puerto Madero starter"); Builder B(*this); World& w=w_; std::string e; char nm[96];
  auto done=[&](const std::string& m){ endGroup(); return fail(m); };
  const float kZ=450.f;
  // ---------------------------------------------------------------- ground slabs (collider, top at y=0) with the four basins cut out; basin floor under the water
  B.box("Suelo oeste",{54,-3.25f,225},{108,6.5f,450},"sidewalk",true); B.box("Suelo este",{234,-3.25f,225},{132,6.5f,450},"plaza",true);
  { const float zs[5][2]={{0,15},{105,125},{215,235},{325,345},{435,450}}; for(int i=0;i<5;i++) B.box(std::string("Muelle transversal ")+std::to_string(i+1),{138,-3.25f,(zs[i][0]+zs[i][1])*.5f},{60,6.5f,zs[i][1]-zs[i][0]},"paving",true); }
  B.box("Fondo de los diques",{138,-7.f,225},{62,1,424},"concrete",true);
  B.box("Fondo norte",{275,-.6f,-100},{900,1,200},"fondo"); B.box("Fondo sur",{275,-.6f,kZ+100},{900,1,200},"fondo"); B.box("Fondo oeste",{-100,-.6f,225},{200,1,900},"fondo");
  // ---------------------------------------------------------------- decals (visual only, 3 cm above the slab): avenue, sidewalks, bike lane, promenades, plaza, Costanera
  B.box("Avenida Alicia Moreau de Justo - calzada",{35,.015f,225},{26,.03f,450},"asphalt"); B.box("Vereda oeste",{15,.015f,225},{14,.03f,450},"sidewalk"); B.box("Vereda este",{60,.015f,225},{20,.03f,450},"sidewalk");
  B.box("Bicisenda",{49.75f,.025f,225},{3.5f,.03f,450},"bikelane"); B.box("Paseo de los Diques oeste",{99,.015f,225},{18,.03f,450},"paving"); B.box("Dique este - adoquines",{184,.015f,225},{32,.03f,450},"paving"); B.box("Plaza de las Torres",{235,.02f,225},{70,.03f,450},"plaza");
  B.box("Costanera Sur - paseo",{285,.025f,225},{30,.03f,450},"white"); B.box("Linea de borde oeste",{23.5f,.035f,225},{.2f,.02f,450},"white"); B.box("Linea de borde este",{46.5f,.035f,225},{.2f,.02f,450},"white");
  for(int i=0;i<56;i++){ const float z=4.f+i*8.f; bool cw=false; for(float c:kCross) if(std::fabs(z-c)<5.f) cw=true; if(!cw) B.box("Linea central",{35,.035f,z},{.2f,.02f,3.f},"yellow"); }
  for(float c:kCross) for(int k=0;k<7;k++) B.box("Cebra",{24.5f+k*3.5f,.035f,c},{1.2f,.02f,4.f},"white");
  // ---------------------------------------------------------------- backdrop buildings west of the avenue (solid) and the world boundary (invisible 40 m walls)
  for(int i=0;i<12;i++){ const float z=18.f+i*37.5f, h=18.f+(float)((i*7)%5)*6.f; B.box(std::string("Edificio oeste ")+std::to_string(i+1),{4,h*.5f,z},{8,h,30},(i%2)?"beige":"concrete",true); }
  { struct Wl{ const char* n; float x,z,sx,sz; }; static const Wl walls[]={{"Limite oeste",-1.5f,225,3,456},{"Limite este",549.f,225,3,456},{"Limite norte",274,-1.5f,556,3},{"Limite sur",274,kZ+1.5f,556,3}};
    for(const Wl& l:walls) B.blocker(l.n,{l.x,20,l.z},{l.sx,40,l.sz}); }
  // ---------------------------------------------------------------- Diques: water bodies, parapets with gaps at the crossings, bollards
  for(const Dique& d:kDiques){ ObjectId wb=w.create(d.name); Transform t; t.position={(kDx0+kDx1)*.5f,kWaterY,(d.a+d.b)*.5f}; w.setLocal(wb,t); B.objects++;
    if(!waterPreset(wb,"lake",&e)||!setProperty(wb,"Water","sizeX",Json(kDx1-kDx0+.4f),&e)||!setProperty(wb,"Water","sizeZ",Json(d.b-d.a+.4f),&e)||!setProperty(wb,"Water","gridCells",Json(20),&e)) return done("dique water: "+e);
    setProperty(wb,"Water","depthFade",Json(2.5f),&e); setProperty(wb,"Water","animDistance",Json(120.f),&e); setProperty(wb,"Water","wave1Amplitude",Json(.025f),&e); setProperty(wb,"Water","wave2Amplitude",Json(.012f),&e); setProperty(wb,"Water","wave3Amplitude",Json(0.f),&e);
    const float g=(std::string(d.name)=="Dique 3")?3.3f:2.55f;                                  // parapet gap half-width at the crossing (deck width + margin)
    for(int side=0;side<2;side++){ const float x=side?kDx1+.175f:kDx0-.175f; const std::string sn=side?" este":" oeste";
      if(d.zc<0.f){ B.box(std::string("Parapeto ")+d.name+sn,{x,.5f,(d.a+d.b)*.5f},{.35f,1,d.b-d.a},"concrete",true); continue; }
      B.box(std::string("Parapeto ")+d.name+sn+" norte",{x,.5f,(d.a+d.zc-g)*.5f},{.35f,1,d.zc-g-d.a},"concrete",true); B.box(std::string("Parapeto ")+d.name+sn+" sur",{x,.5f,(d.zc+g+d.b)*.5f},{.35f,1,d.b-d.zc-g},"concrete",true); }
    B.box(std::string("Parapeto ")+d.name+" norte",{138,.5f,d.a-.175f},{60.7f,1,.35f},"concrete",true); B.box(std::string("Parapeto ")+d.name+" sur",{138,.5f,d.b+.175f},{60.7f,1,.35f},"concrete",true);
    for(float z=d.a+9.f;z<d.b-5.f;z+=18.f){ if(d.zc>=0.f&&std::fabs(z-d.zc)<6.f) continue; B.placeMaderoModel("prop_bolardo.glb",{kDx0-1.2f,0,z},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_bolardo.glb",{kDx1+1.2f,0,z},0,1,MP{{0,0,0},0}); } }
  // ---------------------------------------------------------------- crossings: three footbridges + Puente de la Mujer (swinging deck, pivot, blocker disabled by default)
  for(const Dique& d:kDiques){ if(d.zc<0.f) continue; const bool puente=std::string(d.name)=="Dique 3"; const std::string cn=puente?"Puente de la Mujer":std::string("Pasarela ")+d.name;
    if(puente){ const float px=126.f; ObjectId piv=B.empty("Puente de la Mujer - pivote",{px,0,d.zc});   // real deck: 100 m, x -30..+70 about the pivot; scaled 0.6 so it spans the 60 m dique (x 108..168); mast + deck turn together about the pivot
      const bool tm=B.haveModel("arch_puente_mujer_tablero.glb"); MP mp; mp.name="Puente de la Mujer - tablero"; mp.parent=piv; mp.size={100,1,10}; mp.col=tm?2:1; mp.colSize={100,1,9.4f}; mp.colCenter={20,-.5f,0};
      ObjectId deck=B.placeMaderoModel("arch_puente_mujer_tablero.glb",tm?Vec3{0,0,0}:Vec3{12,-.6f,0},0,.6f,mp); if(!deck) return done("puente tablero");
      B.blocker("Puente de la Mujer - baranda norte",{12,.5f,-3.15f},{60,1,.3f},0,piv); B.blocker("Puente de la Mujer - baranda sur",{12,.5f,3.15f},{60,1,.3f},0,piv);   // children of the pivot: they swing with the deck
      ObjectId bl=B.blocker("Puente - bloqueo apertura",{138,1.5f,d.zc},{60,3,7},0); if(!bl) return done("bloqueo"); setVisible(bl,false);       // invisible object = no collider; the ambient agent shows it while the bridge is open
      MP mm; mm.col=0; mm.parent=piv; B.placeMaderoModel("arch_puente_mujer_mastil.glb",{0,0,0},0,.6f,mm); }
    else { const bool m=B.haveModel("arch_pasarela.glb"); if(m){ MP pm; pm.col=0; pm.sc={2.f,1.f,1.f}; B.placeMaderoModel("arch_pasarela.glb",{138,0,d.zc},0,1,pm); }   // 30 m model stretched x2 to span the dique
      ObjectId deck=m?B.empty(cn+" - cubierta",{138,-.3f,d.zc}):B.box(cn+" - cubierta",{138,-.3f,d.zc},{60,.6f,4.5f},"wood");
      if(deck){ Transform t=w.local(deck); t.scale={60,.6f,4.2f}; w.setLocal(deck,t); B.collider(deck,{1,1,1}); }
      B.box(cn+" - baranda norte",{138,.5f,d.zc-2.4f},{60,1,.3f},"steel",true); B.box(cn+" - baranda sur",{138,.5f,d.zc+2.4f},{60,1,.3f},"steel",true); } }
  // ---------------------------------------------------------------- galpones (8, brick docks, x 70..90, 40 x 20 m along Z) + restaurant signs + markers
  struct Gp{ const char* v; float len,zc; const char* name; };   // real lengths: a 40, b 48, c 32, d 40 m (20 m deep, front +Z); centres leave 6 m alleys at the crossings (z=60, 170, 243)
  static const Gp gp[8]={{"a",40,36.5f,"Parrilla El Dique"},{"c",32,79.5f,"Pizzeria La Costanera"},{"d",40,146.5f,"Cafe del Puente"},{"c",32,189.5f,"Heladeria Mate y Luna"},{"a",40,266.5f,"Sushi Madero"},{"c",32,306.5f,"Panaderia Los Ladrillos"},{"b",48,372.f,"Cantina Los Faroles"},{"d",40,420.f,"Empanadas Del Muelle"}};
  for(int i=0;i<8;i++){ const float zc=gp[i].zc, L=gp[i].len; MP mp; mp.size={L,14,20}; mp.col=2; mp.colSize={L,25,20}; mp.colCenter={0,12.5f,0};      // facades are zero-thickness: box collider over the footprint
    B.placeMaderoModel(std::string("arch_galpon_")+gp[i].v+".glb",{80,0,zc},90,1,mp); B.block(81,zc,13,L*.5f+1.f);
    if(!B.haveModel(std::string("arch_galpon_")+gp[i].v+".glb")) B.box(std::string("Cartel - ")+gp[i].name,{90.15f,3.6f,zc},{.2f,.9f,4.f},"sign"); B.mk(std::string("Pedido - ")+gp[i].name,95.5f,zc); }
  // ---------------------------------------------------------------- avenue furniture: trees, lamps, benches (models or proxies; see placeMaderoModel)
  auto nearCross=[&](float z,float m){ for(float c:kCross) if(std::fabs(z-c)<m) return true; return false; };
  { int k=0; for(float z=14.f;z<kZ-8.f;z+=22.f){ if(nearCross(z,7.f)) continue; static const char* tr[3]={"prop_arbol_ceibo.glb","prop_palo_borracho.glb","prop_arbol_sauce.glb"};
      B.placeMaderoModel(tr[k%3],{12.5f,0,z},(float)(k*47%360),1,MP{{0,0,0},0}); B.placeMaderoModel(tr[(k+1)%3],{55.f,0,z+8.f},(float)(k*83%360),1,MP{{0,0,0},0}); k++; }
    for(float z=30.f;z<kZ-10.f;z+=33.f){ if(nearCross(z,6.f)) continue; B.placeMaderoModel("prop_farol.glb",{20.f,0,z},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_farol.glb",{53.f,0,z+12.f},0,1,MP{{0,0,0},0}); }
    for(float z=45.f;z<kZ-20.f;z+=45.f){ if(nearCross(z,8.f)) continue; B.placeMaderoModel("prop_banco.glb",{63.f,0,z},90,1,MP{{0,0,0},0}); }
    for(float z=30.f;z<kZ-20.f;z+=30.f){ if(nearCross(z,7.f)) continue; B.placeMaderoModel("prop_farol.glb",{104.f,0,z},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_farol.glb",{171.f,0,z+10.f},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_farol.glb",{287.f,0,z},0,1,MP{{0,0,0},0}); }
    for(float z=20.f;z<kZ-14.f;z+=26.f){ if(nearCross(z,6.f)) continue; B.placeMaderoModel("prop_arbol_sauce.glb",{273.f,0,z},(float)(z*3.f),1,MP{{0,0,0},0}); B.placeMaderoModel("prop_arbol_sauce.glb",{297.f,0,z+13.f},(float)(z*5.f),1,MP{{0,0,0},0}); B.placeMaderoModel("prop_arbol_ceibo.glb",{198.5f,0,z+6.f},(float)(z*7.f),1,MP{{0,0,0},0}); }
    for(float z=50.f;z<kZ-30.f;z+=60.f){ if(nearCross(z,8.f)) continue; B.placeMaderoModel("prop_banco.glb",{276.f,0,z},90,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_banco.glb",{172.f,0,z+15.f},-90,1,MP{{0,0,0},0}); }
    B.placeMaderoModel("prop_ecobici.glb",{60.f,0,120.f},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_ecobici.glb",{60.f,0,121.8f},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_ecobici.glb",{96.f,0,342.f},0,1,MP{{0,0,0},0}); B.placeMaderoModel("prop_ecobici.glb",{96.f,0,343.8f},0,1,MP{{0,0,0},0}); }
  // ---------------------------------------------------------------- towers (east of the diques) + icon tower + cranes + museum ships + boats
  struct Tw{ const char* v; float x,z,h; const char* label; }; static const Tw towers[]={{"a",212,45,100.3f,"Torre Aguamarina"},{"b",212,115,95,"Torre Cristal"},{"c",212,255,100,"Hotel Faro del Dique"},{"a",212,330,80,"Torre Delta"},{"b",212,418,90,"Torre Albatros"},
    {"c",252,70,110,"Torre Horizonte"},{"a",252,150,85,"Torre Faro"},{"b",252,300,95,"Torre Mirador"},{"c",252,385,105,"Oficinas Torre Puerto"}};
  auto towerH=[](char v){ return v=='a'?100.3f:v=='b'?131.3f:148.3f; };   // real tower heights (a 100, b 131, c 148 m, ~27.5 m square, zero-thickness walls: box colliders)
  for(const Tw& t:towers){ const float h=towerH(t.v[0]); MP mp; mp.size={25,h,25}; mp.col=2; mp.colSize={26.5f,h,26.5f}; mp.colCenter={0,h*.5f,0}; B.placeMaderoModel(std::string("arch_torre_vidrio_")+t.v+".glb",{t.x,0,t.z},0,1,mp); B.block(t.x,t.z,14.5f,14.5f); B.mk(std::string("Entrega - ")+t.label,t.x-17.f,t.z); }
  { MP mp; mp.size={25,218,25}; mp.col=2; mp.colSize={22,218,22}; mp.colCenter={0,109,0}; B.placeMaderoModel("arch_torre_icono.glb",{248,0,225},0,1,mp); } B.block(248,225,12.5f,12.5f); B.mk("Entrega - Torre Icono (lobby)",248,203.f);
  { static const float cz[4]={35,100,310,365}; for(float z:cz){ MP mp; mp.size={17,26,18.4f}; mp.col=2; mp.colSize={17,27,18.4f}; mp.colCenter={0,13.5f,0}; B.placeMaderoModel("arch_grua_portuaria.glb",{188,0,z},-90,1,mp); B.block(188,z,9.5f,9.5f); } }   // rails along z, jib over the dique (-x)
  B.placeMaderoModel("arch_nave_fragata.glb",{153,kWaterY,396.5f},90,1,MP{{66,12,19},0}); B.placeMaderoModel("arch_nave_corbeta.glb",{153,kWaterY,287.f},90,1,MP{{61,8,8},0});   // origin at the waterline, bow +X -> yaw 90 puts the bow to the north; both inside their basins
  B.mk("Entrega - Fragata Museo",173,396.5f); B.mk("Entrega - Corbeta Museo",173,287.f);
  { static const float bz[3][3]={{118,140,20},{160,200,100},{125,195,70}}; for(int i=0;i<3;i++) B.placeMaderoModel("veh_bote.glb",{bz[i][0],kWaterY-.05f,bz[i][1]},bz[i][2],1,MP{{0,0,0},0}); }
  // ---------------------------------------------------------------- buildings / kiosks: taller, bodegon, kiosco de la reserva, oficinas
  B.box("Taller - edificio",{80,2.5f,225},{14,5,10},"beige",true); B.block(80,225,7,5); B.mk("Taller - Tienda de equipo",71.f,225);
  B.box("Bodegon La Grua - kiosco",{284,1.75f,95},{8,3.5f,6},"brick",true); B.block(284,95,4,3); B.mk("Pedido - Bodegon La Grua",284,100.f);
  B.box("Kiosco de la Reserva",{330,1.5f,238},{6,3,5},"wood",true); B.block(330,238,3,2.5f); B.mk("Entrega - Kiosco de la Reserva",330,232.f);
  B.mk("Entrega - Oficinas del Muelle",95.5f,22.f); B.mk("Entrega - Plaza de las Grullas",248,182.f); B.mk("Entrega - Pasarela Sur",101,285.f); B.mk("Entrega - Puente de la Mujer (mastil)",103,178.f); B.mk("Entrega - Mirador de la Costanera",296,60.f); B.mk("Entrega - Embarcadero Dique 2",176,300.f);
  { static const float cp[4][2]={{66,105},{180,200},{286,150},{318,205}}; for(int i=0;i<4;i++){ std::snprintf(nm,sizeof nm,"Puesto choripan %02d",i+1); B.mk(nm,cp[i][0]-1.8f,cp[i][1]); std::snprintf(nm,sizeof nm,"Carrito %02d",i+1); B.placeMaderoModel("prop_carrito_choripan.glb",{cp[i][0],groundY(cp[i][0],cp[i][1]),cp[i][1]},90,1,MP{{0,0,0},1,nm}); B.block(cp[i][0],cp[i][1],1.2f,1.2f); } }
  B.mk("Spawn jugador",97,222,.06f);
  // ---------------------------------------------------------------- postcards
  { struct Po{ const char* n; float x,z; }; static const Po po[]={{"Puente de la Mujer",101,190},{"Galpones al atardecer",174,250},{"Fragata Museo",174,372},{"Corbeta Museo",174,262},{"Torre Icono",235,205},{"Costanera Sur",285,225},{"Laguna de la Reserva",455,288},{"Rio de la Plata",542,225},
      {"Avenida Alicia Moreau de Justo",52,300},{"Grua Portuaria",177,118},{"Dique 4 norte",138,7},{"Mirador de la Reserva",360,150}}; for(const Po& p:po) B.mk(std::string("Postal - ")+p.n,p.x,p.z); }
  // ---------------------------------------------------------------- Reserva Ecologica: terrain tile + collider + layers + paths, lagoon, vegetation; river
  { ObjectId t=w.create("Reserva Ecologica - terreno"); Transform tt; tt.position={300,0,0}; w.setLocal(t,tt); B.objects++;
    Json a=Json::object(); a.set("id",Json((double)t)); a.set("resolution",257); a.set("sizeX",300.f); a.set("sizeZ",450.f); a.set("generate",false); if(!terrainAction("create",a,&e)) return done("terrain: "+e);
    terrain::Terrain* tr=terrainSystem().terrain(t); if(!tr) return done("terrain data missing");
    std::vector<uint8_t> raw(257*257*2); for(int iz=0;iz<257;iz++) for(int ix=0;ix<257;ix++){ const float h=reserveH(300.f+ix*300.f/256.f,iz*450.f/256.f); const uint16_t v=(uint16_t)std::lround(std::max(0.f,std::min(1.f,(h+5.f)/8.f))*65535.f); raw[((size_t)iz*257+ix)*2]=(uint8_t)(v&255); raw[((size_t)iz*257+ix)*2+1]=(uint8_t)(v>>8); }
    if(!tr->importRaw16(raw.data(),raw.size(),257,257,true,-5.f,3.f,&e)) return done("heightmap: "+e);
    setProperty(t,"Terrain","drawDistance",Json(700.f),&e); setProperty(t,"Terrain","asset",Json("Assets/Terrain/Reserva.nxterrain"),&e); std::error_code ec; fs::create_directories(project_.abs("Assets/Terrain"),ec);
    int layers=1; if(!bundledAssetsRoot.empty()){ fs::create_directories(project_.abs("Assets/Textures/Terrain"),ec); const std::string src=bundledAssetsRoot+"/textures/terrain/proc_grass_2k.jpg";
      if(fs::is_regular_file(src,ec)){ fs::copy_file(src,project_.abs("Assets/Textures/Terrain/proc_grass_2k.jpg"),fs::copy_options::overwrite_existing,ec); Json l=Json::object(); l.set("id",Json((double)t)); l.set("index",0); l.set("name","Pasto"); l.set("texture","Assets/Textures/Terrain/proc_grass_2k.jpg"); l.set("tileSize",6.f); terrainAction("layerSet",l,&e); } }
    for(int i=0;i<2;i++){ Json l=Json::object(); l.set("id",Json((double)t)); l.set("file",i?"proc_sand_2k.jpg":"proc_dirt_2k.jpg"); l.set("name",i?"Arena":"Sendero"); l.set("tileSize",5.f); if(addBundledTerrainLayer(l,&e)) layers++; else { Json c=Json::object(); c.set("id",Json((double)t)); c.set("name",i?"Arena":"Sendero"); Json col=v3(i?.75f:.45f,i?.68f:.36f,i?.5f:.22f); c.set("color",col); if(terrainAction("layerAdd",c,&e)) layers++; } }
    tr=terrainSystem().terrain(t); if(!tr) return done("terrain data lost");
    if(layers>=3){ tr->paintByRules(2,0.f,90.f,-1e4f,-.3f,1.f); static const float P[4][8][2]={{{300,225},{330,225},{380,215},{430,235},{500,250},{545,262},{-1,-1}},{{330,225},{345,150},{400,100},{470,110},{520,150},{500,250},{-1,-1}},{{380,215},{380,300},{420,360},{480,380},{520,330},{500,250},{-1,-1}},{{455,350},{475,340},{485,320},{475,300},{455,290},{435,300},{425,320},{435,340}}};
      for(int p=0;p<4;p++){ for(int i=0;i<8;i++){ if(P[p][i][0]<0) break; int j=(i+1)%8; const bool loop=(p==3); if(!loop&&(i==7||P[p][j][0]<0)) break; const float x0=P[p][i][0], z0=P[p][i][1], x1=P[p][j][0], z1=P[p][j][1]; const float len=std::sqrt((x1-x0)*(x1-x0)+(z1-z0)*(z1-z0)); for(float s=0.f;s<=len;s+=1.1f){ const float f=len>0.f?s/len:0.f; tr->paint(x0+(x1-x0)*f-300.f,z0+(z1-z0)*f,1,2.2f,1.f,.5f); } } } }
    tr->markAll(); { Json c=Json::object(); c.set("id",Json((double)t)); if(!terrainAction("collider",c,&e)) return done("terrain collider: "+e); }
    { Json c=Json::object(); c.set("id",Json((double)t)); if(!terrainAction("save",c,&e)) return done("terrain save: "+e); } }
  { ObjectId lg=w.create("Laguna Reserva"); Transform t; t.position={kLagX,kLagY,kLagZ}; w.setLocal(lg,t); B.objects++; if(!waterPreset(lg,"pond",&e)||!setProperty(lg,"Water","sizeX",Json(56.f),&e)||!setProperty(lg,"Water","sizeZ",Json(56.f),&e)||!setProperty(lg,"Water","gridCells",Json(16),&e)) return done("lagoon: "+e);
    for(int i=0;i<14;i++){ const float an=i*2.f*kPi/14.f, r=20.5f; const float x=kLagX+std::cos(an)*r, z=kLagZ+std::sin(an)*r; std::snprintf(nm,sizeof nm,"Laguna - borde %02d",i+1); B.blocker(nm,{x,groundY(x,z)+1.f,z},{10.f,2.f,.6f},-an*180.f/kPi+90.f); } }
  { ObjectId s1=w.create("Rio de la Plata - cercano"); Transform t; t.position={810,kSeaY,225}; w.setLocal(s1,t); B.objects++; if(!waterPreset(s1,"sea",&e)||!setProperty(s1,"Water","sizeX",Json(500.f),&e)||!setProperty(s1,"Water","sizeZ",Json(900.f),&e)||!setProperty(s1,"Water","gridCells",Json(64),&e)) return done("river: "+e);
    ObjectId s2=w.create("Rio de la Plata - lejano"); t.position={4310,kSeaY,225}; w.setLocal(s2,t); B.objects++; if(!waterPreset(s2,"sea",&e)||!setProperty(s2,"Water","sizeX",Json(6000.f),&e)||!setProperty(s2,"Water","sizeZ",Json(6000.f),&e)||!setProperty(s2,"Water","gridCells",Json(24),&e)) return done("far river: "+e);
    setProperty(s2,"Water","animate",Json(false),&e); setProperty(s2,"Water","wave1Amplitude",Json(.15f),&e); setProperty(s2,"Water","bakeResolution",Json(64),&e); }                                            // far plane: static, coarse = the "endless ocean" look (UNVERIFIED on a device)
  { struct V{ const char* n; const char* kind; float cx,cz,ax,az,dens; int cap; int seed; float minH,maxH; int layer; Vec3 a,b; }; static const V veg[]={
      {"Reserva - arboles","broadleaf",442.f,225.f,205.f,430.f,.45f,420,3,-.2f,3.f,0,{.16f,.42f,.14f},{.30f,.50f,.12f}},{"Reserva - arbustos","bush",442.f,225.f,205.f,430.f,1.4f,1100,5,-.2f,3.f,0,{.20f,.40f,.16f},{.35f,.45f,.18f}},
      {"Reserva - pastos altos","grass",442.f,225.f,205.f,430.f,18.f,3500,7,-.2f,3.f,0,{.45f,.55f,.2f},{.62f,.6f,.3f}},{"Reserva - flores","flower",442.f,225.f,205.f,430.f,5.f,600,9,-.2f,3.f,0,{.9f,.8f,.2f},{.85f,.4f,.7f}},
      {"Laguna - juncos","grass",kLagX,kLagZ,60.f,60.f,40.f,900,11,-.55f,.15f,-1,{.25f,.4f,.15f},{.4f,.5f,.2f}}};
    for(const V& v:veg){ ObjectId o=w.create(v.n); Transform t; t.position={v.cx,0,v.cz}; w.setLocal(o,t); B.objects++; if(!addVegetation(o,v.kind,&e)) return done("vegetation: "+e);
      setProperty(o,"Vegetation","areaX",Json(v.ax),&e); setProperty(o,"Vegetation","areaZ",Json(v.az),&e); setProperty(o,"Vegetation","density",Json(v.dens),&e); setProperty(o,"Vegetation","maxInstances",Json(v.cap),&e); setProperty(o,"Vegetation","seed",Json(v.seed),&e);
      setProperty(o,"Vegetation","minHeight",Json(v.minH),&e); setProperty(o,"Vegetation","maxHeight",Json(v.maxH),&e); setProperty(o,"Vegetation","maxSlope",Json(25.f),&e); if(v.layer>=0){ setProperty(o,"Vegetation","terrainLayer",Json(v.layer),&e); setProperty(o,"Vegetation","layerMinWeight",Json(.6f),&e); }
      setProperty(o,"Vegetation","colorA",v3(v.a.x,v.a.y,v.a.z),&e); setProperty(o,"Vegetation","colorB",v3(v.b.x,v.b.y,v.b.z),&e); } }
  // ---------------------------------------------------------------- lights (few: sunset / night promenade lamps), environment, ambient routes
  for(int i=0;i<14;i++){ const float x=(i%2)?171.f:104.f, z=30.f+(i/2)*62.f; ObjectId l=createLight(LightType::Point); if(!l) continue; Transform t; t.position={x,4.6f,z}; w.setLocal(l,t); rename(l,"Luz farol"); w.setProperty(l,"Light","intensity",Json(35.f)); w.setProperty(l,"Light","range",Json(14.f)); Json c=v3(1.f,.78f,.5f); w.setProperty(l,"Light","color",c); B.objects++; }
  { ObjectId env=w.create("Ambiente (hora del dia)"); B.objects++; if(addEnvironment(env,&e)){ setProperty(env,"Environment","timeOfDay",Json(18.5f),&e); setProperty(env,"Environment","dayLengthMinutes",Json(48.f),&e); setProperty(env,"Environment","latitude",Json(-34.6f),&e); setProperty(env,"Environment","weather",Json("clear"),&e); setProperty(env,"Environment","lightning",Json(false),&e); setProperty(env,"Environment","fogScale",Json(.8f),&e); } }   // 48 real min = 24 h: the 14 h shift (08:00-22:00) lasts 28 real minutes; sunset start 18:30
  { typedef std::vector<std::array<float,2>> R; const std::vector<R> loops={ R{{100,60},{100,115},{176,115},{176,60}}, R{{100,115},{100,225},{176,225},{176,115}}, R{{100,225},{100,335},{176,335},{176,225}}, R{{100,335},{100,442},{176,442},{176,335}},
      R{{17,30},{17,200},{55,200},{55,30}}, R{{17,240},{17,410},{55,410},{55,240}}, R{{274,30},{274,420},{296,420},{296,30}}, R{{220,225},{248,197},{276,225},{248,253}}, R{{330,225},{345,150},{400,100},{470,110},{520,150},{500,250},{430,235},{380,215}},
      R{{455,350},{475,340},{485,320},{475,300},{455,290},{435,300},{425,320},{435,340}}, R{{380,215},{380,300},{420,360},{480,380},{520,330},{500,250},{430,235}}, R{{171,40},{171,420},{173,420},{173,40}} };
    for(size_t i=0;i<loops.size();i++){ std::snprintf(nm,sizeof nm,"Peaton ruta %02d",(int)i+1); B.route(nm,loops[i]); }
    B.route("Trafico ruta A",{{29,10},{29,225},{29,440},{41,440},{41,225},{41,10}}); B.route("Trafico ruta B",{{25,25},{25,225},{25,425},{45,425},{45,225},{45,25}});
    static const char* veh[6]={"veh_auto_a.glb","veh_auto_b.glb","veh_auto_c.glb","veh_colectivo.glb","veh_auto_a.glb","veh_colectivo.glb"}; static const float vp[6][3]={{29,60,0},{41,380,180},{29,300,0},{41,150,180},{29,420,0},{25,225,0}};
    for(int i=0;i<6;i++){ std::snprintf(nm,sizeof nm,"Trafico vehiculo %02d",i+1); B.placeMaderoModel(veh[i],{vp[i][0],0,vp[i][1]},vp[i][2],1,MP{{0,0,0},0,nm}); }
    static const float gv2[8][3]={{80,30.f,36.5f},{80,30.f,146.5f},{80,30.f,266.5f},{80,30.f,372.f},{188,27.f,35},{188,27.f,365},{543,0,120},{543,0,330}};
    for(int i=0;i<8;i++){ std::snprintf(nm,sizeof nm,"Gaviota nido %02d",i+1); B.mkAt(nm,gv2[i][0],i>=6?groundY(gv2[i][0],gv2[i][2])+.3f:gv2[i][1],gv2[i][2]); } }
  // ---------------------------------------------------------------- collectibles (deterministic scatter, away from buildings / water / the avenue)
  { struct Z{ float x0,z0,x1,z1; int n; }; static const Z fz[]={{8,10,20,440,3},{92,10,106,440,3},{170,10,198,440,5},{200,170,268,280,3},{272,10,298,440,4},{305,10,545,440,8}}, mz[]={{52,10,68,440,3},{92,10,106,440,3},{170,10,198,440,3},{200,170,268,280,3},{272,10,298,440,3},{305,10,545,440,5}};
    int n=0; for(int i=0;i<4;i++){ std::snprintf(nm,sizeof nm,"Figurita %02d",++n); { static const float az[4]={60.f,170.f,243.f,398.f}; B.mkAt(nm,80,.5f,az[i]-1.f+(i%2)*2.f); B.used.push_back({80,0,az[i]}); } }       // hidden in the alleys between galpones
    for(const Z& z:fz) for(int k=0;k<z.n;k++){ float x,zz; if(!B.scatterPoint(z.x0,z.z0,z.x1,z.z1,x,zz)) return done("figurita scatter"); B.used.push_back({x,0,zz}); std::snprintf(nm,sizeof nm,"Figurita %02d",++n); ObjectId o=B.box(nm,{x,groundY(x,zz)+.5f,zz},{.3f,.3f,.3f},"figurita",false,45.f); if(!o) return done("figurita"); }
    if(n!=30) return done("figurita count "+std::to_string(n)); n=0;
    for(const Z& z:mz) for(int k=0;k<z.n;k++){ float x,zz; if(!B.scatterPoint(z.x0,z.z0,z.x1,z.z1,x,zz)) return done("mate scatter"); B.used.push_back({x,0,zz}); std::snprintf(nm,sizeof nm,"Mate %02d",++n); ObjectId o=B.box(nm,{x,groundY(x,zz)+.6f,zz},{.3f,.4f,.3f},"mate",false,0.f,0,true); if(!o) return done("mate"); }
    if(n!=20) return done("mate count "+std::to_string(n)); }
  // ---------------------------------------------------------------- player (same pattern as Ghoul Ward)
  ObjectId hero=importBundledCharacter("Female_Body_Rigged.glb",&e); if(!hero) return done("hero: "+e);
  { Transform th; th.position={97.f,.06f,222.f}; w.setLocal(hero,th); rename(hero,"Jugador"); }
  endGroup();
  logInfo("editor","Puerto Madero: "+std::to_string(w.objectCount())+" objects, "+std::to_string(B.models)+" bundled models, "+std::to_string(B.proxies)+" PROXY placeholders (missing assets/models/madero files)");
  if(w.objectCount()>1500) logWarn("editor","Puerto Madero has more than 1500 objects: "+std::to_string(w.objectCount()));
  return saveScene("Scenes/PuertoMadero.nxscene",err); }
}
