// Nexus Park: a small original 400 x 400 m neighbourhood to walk around (park/plaza/street block), see docs/NEXUS_PARK.md.
// No real place, no real brands. Flat ground (no Terrain tile, no Water): a park quadrant (grass, trees), a plaza quadrant
// (paved, benches), two building quadrants (box buildings, box colliders) and a street cross (asphalt + sidewalks + lamps).
// Pattern copied from editor/EditorMadero.cpp (box/collider/light/environment/player helpers), simplified: flat ground,
// no water, no terrain tile, no NPC routes. Nothing here was seen on a device: geometry only, UNVERIFIED visuals.
#include "Editor.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include <array>
#include <cmath>
#include <string>
#include <vector>
namespace nx::editor {
namespace {
constexpr float kMapSize=400.f;   // metres, 0..400 on both x and z
constexpr float kRoadA=190.f, kRoadB=210.f;         // the street cross: asphalt band [190,210] both axes
constexpr float kWalkA=185.f, kWalkB=215.f;         // sidewalk bands flank the road: [185,190] and [210,215]
Json v3(float x,float y,float z){ Json a=Json::array(); a.push(Json(x)); a.push(Json(y)); a.push(Json(z)); return a; }
struct Mt { const char* key; float r,g,b,rough,metal; };
const Mt kMats[]={
  {"grass",.27f,.42f,.24f,.95f,0}, {"asphalt",.10f,.10f,.11f,.92f,0}, {"sidewalk",.68f,.68f,.66f,.9f,0},
  {"plaza",.72f,.68f,.60f,.85f,0}, {"yellow",.85f,.72f,.18f,.7f,0}, {"building",.52f,.47f,.42f,.85f,0},
  {"building2",.45f,.42f,.46f,.85f,0}, {"roof",.32f,.26f,.22f,.9f,0}, {"trunk",.30f,.20f,.12f,.9f,0},
  {"leaf",.20f,.46f,.20f,.9f,0}, {"pole",.35f,.35f,.37f,.6f,.3f}, {"bench",.42f,.28f,.16f,.8f,0}};

struct Builder {
  Editor& ed; World& w; std::map<std::string,std::string> mats; int objects=0;
  Builder(Editor& e):ed(e),w(e.world()){}
  std::string mat(const std::string& key){ auto it=mats.find(key); if(it!=mats.end()) return it->second;
    std::string p=ed.createMaterial("M_park_"+key); for(const Mt& m:kMats) if(key==m.key&&!p.empty()){ std::string e; Json c=v3(m.r,m.g,m.b);
      ed.setMaterialParam(p,"baseColor",c,&e); ed.setMaterialParam(p,"roughness",Json(m.rough),&e); ed.setMaterialParam(p,"metallic",Json(m.metal),&e); }
    mats[key]=p; return p; }
  void collider(ObjectId o,Vec3 size,Vec3 center={0,0,0}){ if(!w.addComponent(o,"Collider")) return; w.setProperty(o,"Collider","shape",Json("box")); w.setProperty(o,"Collider","size",v3(size.x,size.y,size.z)); if(center.x!=0||center.y!=0||center.z!=0) w.setProperty(o,"Collider","center",v3(center.x,center.y,center.z)); }
  ObjectId box(const std::string& name,Vec3 c,Vec3 size,const char* m,bool solid=false,float yawDeg=0.f,bool sphere=false){
    ObjectId o=w.create(name); if(!o) return 0; Transform t; t.position=c; t.scale=size; t.rotation=Quat::fromAxisAngle({0,1,0},yawDeg*kPi/180.f); w.setLocal(o,t); objects++;
    w.addComponent(o,"MeshRenderer"); w.setProperty(o,"MeshRenderer","primitive",Json(sphere?"sphere":"cube")); w.setProperty(o,"MeshRenderer","castShadows",Json(sphere? true : (size.y>1.5f)));
    const std::string mp=mat(m); if(!mp.empty()) w.setProperty(o,"MeshRenderer","material",Json(mp));
    if(solid) collider(o,{1,1,1}); return o; }
  ObjectId blocker(const std::string& name,Vec3 c,Vec3 size){   // collider only, nothing rendered: used for the swim limit out in the ocean
    ObjectId o=w.create(name); if(!o) return 0; Transform t; t.position=c; w.setLocal(o,t); objects++; collider(o,size); return o; }
  ObjectId water(const std::string& name,Vec3 c,float sx,float sz,int grid,bool animate,std::string* err){
    ObjectId o=w.create(name); if(!o) return 0; Transform t; t.position=c; w.setLocal(o,t); objects++;
    if(!ed.waterPreset(o,"sea",err)||!ed.setProperty(o,"Water","sizeX",Json(sx),err)||!ed.setProperty(o,"Water","sizeZ",Json(sz),err)||!ed.setProperty(o,"Water","gridCells",Json(grid),err)) return 0;
    if(!animate) ed.setProperty(o,"Water","animate",Json(false),err); return o; }
  ObjectId tree(const std::string& name,float x,float z){
    box(name+" - tronco",{x,.9f,z},{.5f,1.8f,.5f},"trunk");
    return box(name,{x,2.6f,z},{3.2f,3.2f,3.2f},"leaf",false,0.f,true); }
  ObjectId lamp(const std::string& name,float x,float z){
    box(name+" - poste",{x,2.2f,z},{.25f,4.4f,.25f},"pole");
    ObjectId l=ed.createLight(LightType::Point); if(l){ Transform t; t.position={x,4.5f,z}; w.setLocal(l,t); ed.rename(l,name); w.setProperty(l,"Light","intensity",Json(18.f)); w.setProperty(l,"Light","range",Json(11.f)); w.setProperty(l,"Light","color",v3(1.f,.82f,.55f)); objects++; }
    return l; }
};
}

bool Editor::buildNexusPark(std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  if(project_.root().empty()) return fail("open a project first");
  newScene(); beginGroup("Nexus Park starter"); Builder B(*this); World& w=w_; std::string e;
  auto done=[&](const std::string& m){ endGroup(); return fail(m); };

  // ---------------------------------------------------------------- ground: one grass slab under everything, top at y=0
  B.box("Suelo",{kMapSize*.5f,-.5f,kMapSize*.5f},{kMapSize,1.f,kMapSize},"grass",true);
  // ---------------------------------------------------------------- ocean around the city: swim out ~150m, then an
  // invisible limit (not a visible wall: you see water, not a dead end); a huge static far plane keeps the horizon
  // looking like open sea beyond that, same trick as Madero's "far river" (see editor/EditorMadero.cpp).
  constexpr float kSwim=150.f;                 // metres of swimmable ocean beyond the city edge, each side
  constexpr float kOceanY=-.15f;                // just under the grass/road top (y=0), so the city hides the water under it
  const float oceanCx=kMapSize*.5f, oceanCz=kMapSize*.5f;
  if(!B.water("Oceano",{oceanCx,kOceanY,oceanCz},kMapSize+kSwim*2.f,kMapSize+kSwim*2.f,56,true,&e)) return done("oceano: "+e);
  if(!B.water("Oceano - horizonte",{oceanCx,kOceanY-.05f,oceanCz},6000.f,6000.f,24,false,&e)) return done("oceano horizonte: "+e);
  // invisible swim-limit walls, out in the water past the swimmable band (not flush with the shore like before)
  { const float a=-kSwim-1.f, b=kMapSize+kSwim+1.f, span=b-a;
    B.blocker("Limite oeste",{a,10.f,oceanCz},{2.f,20.f,span});
    B.blocker("Limite este",{b,10.f,oceanCz},{2.f,20.f,span});
    B.blocker("Limite norte",{oceanCx,10.f,a},{span,20.f,2.f});
    B.blocker("Limite sur",{oceanCx,10.f,b},{span,20.f,2.f}); }

  // ---------------------------------------------------------------- street cross: asphalt + sidewalks + centre line
  B.box("Calle horizontal",{kMapSize*.5f,.01f,(kRoadA+kRoadB)*.5f},{kMapSize,.02f,kRoadB-kRoadA},"asphalt");
  B.box("Calle vertical",{(kRoadA+kRoadB)*.5f,.01f,kMapSize*.5f},{kRoadB-kRoadA,.02f,kMapSize},"asphalt");
  B.box("Linea central horizontal",{kMapSize*.5f,.02f,(kRoadA+kRoadB)*.5f},{kMapSize,.01f,.4f},"yellow");
  B.box("Linea central vertical",{(kRoadA+kRoadB)*.5f,.02f,kMapSize*.5f},{.4f,.01f,kMapSize},"yellow");
  B.box("Vereda norte",{kMapSize*.5f,.008f,(kWalkA+kRoadA)*.5f},{kMapSize,.016f,kRoadA-kWalkA},"sidewalk");
  B.box("Vereda sur",{kMapSize*.5f,.008f,(kRoadB+kWalkB)*.5f},{kMapSize,.016f,kWalkB-kRoadB},"sidewalk");
  B.box("Vereda oeste",{(kWalkA+kRoadA)*.5f,.008f,kMapSize*.5f},{kRoadA-kWalkA,.016f,kMapSize},"sidewalk");
  B.box("Vereda este",{(kRoadB+kWalkB)*.5f,.008f,kMapSize*.5f},{kWalkB-kRoadB,.016f,kMapSize},"sidewalk");

  // ---------------------------------------------------------------- plaza (paved, south-west quadrant)
  B.box("Plaza",{95.f,.012f,307.5f},{170.f,.02f,165.f},"plaza");
  { static const float bx[6][2]={{40,250},{150,250},{40,365},{150,365},{95,230},{95,385}};
    for(int i=0;i<6;i++){ char nm[32]; std::snprintf(nm,sizeof nm,"Banco %02d",i+1); B.box(nm,{bx[i][0],.3f,bx[i][1]},{1.8f,.5f,.6f},"bench"); } }

  // ---------------------------------------------------------------- buildings (north-east and south-east quadrants, solid)
  { struct Bd{ float x,z,sx,sz,h; const char* m; }; static const Bd bd[]={
      {270,45,60,50,22,"building"}, {350,45,55,70,30,"building2"}, {275,135,70,55,16,"building"},
      {272,260,65,60,20,"building2"}, {357,340,55,80,26,"building"}, {282,362,55,45,14,"building2"} };
    for(const Bd& b:bd){ B.box("Edificio",{b.x,b.h*.5f,b.z},{b.sx,b.h,b.sz},b.m,true); B.box("Edificio - techo",{b.x,b.h+.1f,b.z},{b.sx+.6f,.2f,b.sz+.6f},"roof"); } }

  // ---------------------------------------------------------------- trees (park quadrant, north-west) + a few around the plaza
  { static const float tp[][2]={{30,30},{60,50},{100,25},{140,60},{40,100},{90,110},{150,140},{60,150},{20,160},{130,30},{170,90},{100,160},
      {15,220},{15,300},{15,380},{10,250},{185,300},{90,395},{160,230},{170,390}};
    int i=0; for(const auto& p:tp){ char nm[16]; std::snprintf(nm,sizeof nm,"Arbol %02d",++i); B.tree(nm,p[0],p[1]); } }

  // ---------------------------------------------------------------- street lamps along the road, both sides, every 40 m
  { int i=0; for(float d=20.f;d<kMapSize;d+=40.f){ char nm[24];
      std::snprintf(nm,sizeof nm,"Farola %02d",++i); B.lamp(nm,d,182.f);
      std::snprintf(nm,sizeof nm,"Farola %02d",++i); B.lamp(nm,d,218.f);
      std::snprintf(nm,sizeof nm,"Farola %02d",++i); B.lamp(nm,182.f,d);
      std::snprintf(nm,sizeof nm,"Farola %02d",++i); B.lamp(nm,218.f,d); } }

  // ---------------------------------------------------------------- weather + day/night
  { ObjectId env=w.create("Ambiente (clima y hora)"); B.objects++;
    if(!addEnvironment(env,&e)) return done("environment: "+e);
    setProperty(env,"Environment","timeOfDay",Json(10.f),&e);
    setProperty(env,"Environment","dayLengthMinutes",Json(20.f),&e);   // 20 real min = 24 in-game hours, so night comes within one play session
    setProperty(env,"Environment","latitude",Json(-34.6f),&e);
    setProperty(env,"Environment","weather",Json("clear"),&e);
    setProperty(env,"Environment","lightning",Json(false),&e); }

  // ---------------------------------------------------------------- player, spawns in the plaza
  ObjectId hero=importBundledCharacter("Body_Base_Rigged.glb",&e); if(!hero) return done("hero: "+e);
  { Transform th; th.position={95.f,.06f,300.f}; w_.setLocal(hero,th); rename(hero,"Jugador"); }

  // Not a Ghoul Ward game: skip the hunger/stamina/combat ruleset and replace the Play-mode HUD
  // (which otherwise always defaults to the Ghoul combat layout, see editor/EditorHud.cpp) with a
  // plain, nearly-empty overlay — just a name tag. Walking, the camera and the joystick are drawn
  // by Play mode itself and are unaffected by this.
  hud_.faction="explorer";
  hudScreens_=Json::array();
  { Json main=Json::object(); main.set("id","main"); main.set("name","Nexus Park"); main.set("visible",true);
    Json mw=Json::array();
    { Json t=Json::object(); t.set("id","nametag"); t.set("type","text"); t.set("text","{name}"); t.set("color","#e9d5ff");
      t.set("anchor","topLeft"); t.set("x",12); t.set("y",34); t.set("w",200); t.set("h",18); t.set("visible",true); mw.push(t); }
    main.set("widgets",mw); hudScreens_.push(main); }
  hudLoaded_=true; hudSaveLayout(&e);   // non-fatal if it fails to write; the scene itself still saves below

  endGroup();
  logInfo("editor","Nexus Park: "+std::to_string(w.objectCount())+" objects");
  return saveScene("Scenes/NexusPark.nxscene",err); }
}
