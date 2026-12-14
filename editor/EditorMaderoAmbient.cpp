// Madero Express: day/night, weather, bridge opening, seagulls, pedestrians, traffic, audio (docs/MADERO_AMBIENT.md). Owner: ambient agent.
// Everything is seeded (xorshift streams, one per subsystem) and driven by tick(dt); the visuals (sky, lamps, rain) and the audio mix are UNVERIFIED on a device.
#include "MaderoAmbient.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include "../engine/animation/Animator.h"
#include "../engine/world/MaterialAsset.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
namespace nx::editor {
namespace fs=std::filesystem;
const char* toString(BridgePhase p){ switch(p){ case BridgePhase::Closed: return "closed"; case BridgePhase::Warning: return "warning"; case BridgePhase::Opening: return "opening"; case BridgePhase::Open: return "open"; case BridgePhase::Closing: return "closing"; } return "?"; }
const char* toString(AmbWeather w){ switch(w){ case AmbWeather::Clear: return "clear"; case AmbWeather::Overcast: return "overcast"; case AmbWeather::Rain: return "rain"; } return "?"; }
static float sstep(float a,float b,float x){ float t=std::max(0.f,std::min(1.f,(x-a)/(b-a))); return t*t*(3.f-2.f*t); }
static float clampf(float v,float a,float b){ return v<a?a:(v>b?b:v); }
static bool fin(const Vec3& v){ return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
static uint32_t xs(uint32_t& s){ s^=s<<13; s^=s>>17; s^=s<<5; return s; }
static bool starts(const std::string& s,const char* p){ return s.rfind(p,0)==0; }

// ---------------------------------------------------------------- weather schedule (pure)
std::vector<WeatherSeg> makeWeatherSchedule(uint32_t seed,float horizon){
  uint32_t s=seed*2654435761u+0x9E3779B9u; if(!s) s=1; auto r=[&](float a,float b){ return a+(b-a)*((xs(s)&0xFFFFFF)*(1.f/16777216.f)); };
  std::vector<WeatherSeg> v; float t=0; bool first=true;
  auto add=[&](AmbWeather k,float d,bool storm=false){ WeatherSeg g; g.start=t; g.end=t+d; g.kind=k; g.storm=storm; v.push_back(g); t+=d; };
  while(t<horizon){
    add(AmbWeather::Clear,first?r(150.f,260.f):r(120.f,300.f)); first=false; if(t>=horizon) break;
    add(AmbWeather::Overcast,r(45.f,100.f)); if(t>=horizon) break;
    if(r(0.f,1.f)<.65f){ const bool storm=r(0.f,1.f)<.3f; add(AmbWeather::Rain,r(80.f,200.f),storm); if(t>=horizon) break; add(AmbWeather::Overcast,r(30.f,70.f)); } }
  return v; }

MaderoAmbient::MaderoAmbient(Editor& e,uint32_t sd):seed(sd),ed(e),w(e.world()){ for(int i=0;i<8;i++){ rs_[i]=sd*2246822519u+(uint32_t)(i+1)*3266489917u; if(!rs_[i]) rs_[i]=1; for(int k=0;k<4;k++) xs(rs_[i]); } }
float MaderoAmbient::rnd(int st){ return (xs(rs_[st&7])&0xFFFFFF)*(1.f/16777216.f); }   // streams: 0 weather, 1 peds, 2 gulls, 3 traffic, 4 lightning, 5 audio, 6 boats, 7 spare

// ---------------------------------------------------------------- scene scan (names are the contract with the map agent, see docs/MADERO_AMBIENT.md)
void MaderoAmbient::collectChains(const std::string& prefix,std::vector<Chain>& out){
  std::map<std::string,Chain> m;
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o||!starts(o->name,prefix.c_str())) continue;
    if(o->parent){ const Object* po=w.find(o->parent); if(po&&starts(po->name,prefix.c_str())) continue; }       // children of a chain object are its waypoints
    std::string key=o->name.substr(prefix.size()); key=key.substr(0,key.find(' ')); if(key.empty()) key="0"; Chain& c=m[key]; c.key=key;
    if(o->children.size()>=2){ for(ObjectId k:o->children) c.pts.push_back(w.worldTransform(k).position); } else c.pts.push_back(w.worldTransform(id).position); }
  for(auto& kv:m){ Chain c=kv.second; if(c.pts.size()<2) continue; Vec3 d=c.pts.front()-c.pts.back(); if(c.pts.size()>2&&length(d)<3.f){ c.closed=true; c.pts.back()=c.pts.front(); }
    c.cum.assign(c.pts.size(),0.f); for(size_t i=1;i<c.pts.size();i++) c.cum[i]=c.cum[i-1]+length(c.pts[i]-c.pts[i-1]); c.len=c.cum.back(); if(c.len>1.f) out.push_back(c); } }
Vec3 MaderoAmbient::chainAt(const Chain& c,float s,Vec3* dirOut){
  s=clampf(s,0.f,c.len); size_t i=1; while(i+1<c.pts.size()&&c.cum[i]<s) i++; const float seg=std::max(1e-4f,c.cum[i]-c.cum[i-1]); const float u=clampf((s-c.cum[i-1])/seg,0.f,1.f);
  if(dirOut){ Vec3 d=c.pts[i]-c.pts[i-1]; d.y=0; *dirOut=normalize(d); } return c.pts[i-1]+(c.pts[i]-c.pts[i-1])*u; }
void MaderoAmbient::scan(){
  auto byName=[&](const char* n)->ObjectId{ for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(o&&o->name==n) return id; } return 0; };
  deck_=byName("Puente de la Mujer - tablero"); pivot_=byName("Puente de la Mujer - pivote"); blocker_=byName("Puente - bloqueo apertura");
  nests_.clear(); lamps_.clear();
  for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o) continue; if(starts(o->name,"Gaviota nido ")) nests_.push_back(w.worldTransform(id).position);
    else if(starts(o->name,"Farola")&&o->visible){ Lamp l; l.id=id; l.top=w.worldTransform(id).position+Vec3{0,4.2f,0}; lamps_.push_back(l); } }
  pedChains_.clear(); vehChains_.clear(); boatChains_.clear(); collectChains("Peaton ruta ",pedChains_); collectChains("Trafico ruta ",vehChains_); collectChains("Bote ruta ",boatChains_);
  for(Chain& c:vehChains_) if(!c.closed){ c.pts.push_back(c.pts.front()); c.cum.push_back(c.cum.back()+length(c.pts.back()-c.pts[c.pts.size()-2])); c.len=c.cum.back(); c.closed=true; }   // routes are loops
  if(deck_){ w.refreshTransforms(); deck0_=w.worldTransform(deck_); pivot0_=pivot_?w.worldTransform(pivot_).position:deck0_.position; } }

// ---------------------------------------------------------------- helpers: pose, models, materials, audio files
void MaderoAmbient::setPose(ObjectId id,Vec3 pos,float yaw,float roll){
  if(!id||!fin(pos)||!std::isfinite(yaw)) return; Transform t=w.local(id); t.position=pos; t.rotation=Quat::fromAxisAngle({0,1,0},yaw); if(roll!=0.f&&std::isfinite(roll)) t.rotation=t.rotation*Quat::fromAxisAngle({0,0,1},roll); w.setLocal(id,t); }
void MaderoAmbient::setShown(ObjectId id,bool on){ Object* o=w.find(id); if(o&&o->visible!=on){ o->visible=on; w.touch(); } }
void MaderoAmbient::setAnimWalk(ObjectId id,bool walking,float speed){
  anim::Animator* an=ed.animationSystem().animator(id); if(!an) return;
  const char* sp=an->paramIndex("GroundSpeed")>=0?"GroundSpeed":(an->paramIndex("Speed")>=0?"Speed":nullptr); if(sp) an->setFloat(sp,walking?speed:0.f);
  if(an->paramIndex("Grounded")>=0) an->setBool("Grounded",true); const char* tr=walking?"Walk":"Idle"; if(an->paramIndex(tr)>=0) an->setTrigger(tr); }
std::string MaderoAmbient::ensureMaterial(const std::string& rel,float r,float g,float b){
  if(ed.project().root().empty()) return ""; const std::string abs=ed.project().abs(rel); std::error_code ec; if(fs::is_regular_file(abs,ec)) return rel;
  fs::create_directories(fs::path(abs).parent_path(),ec); MaterialAsset m; m.name=fs::path(rel).stem().string(); m.baseColor[0]=r; m.baseColor[1]=g; m.baseColor[2]=b; m.roughness=.65f; m.metallic=0.f; std::string e; return saveMaterialAsset(abs,m,&e)?rel:""; }
ObjectId MaderoAmbient::spawnProxy(const std::string& name,PrimitiveKind k,Vec3 scale,const std::string& mat){
  ObjectId id=w.create(name); if(!id) return 0; std::string e; if(!w.addComponent(id,"MeshRenderer",&e)){ w.destroy(id); return 0; }
  Object* o=w.find(id); o->mesh->primitive=k; o->mesh->material=mat; o->mesh->castShadows=false; Transform t; t.scale=scale; w.setLocal(id,t); return id; }
std::vector<std::string> MaderoAmbient::modelFiles(const std::string& prefix){
  std::vector<std::string> v; if(ed.bundledAssetsRoot.empty()) return v; std::error_code ec; const fs::path d=fs::path(ed.bundledAssetsRoot)/"models"/"madero"; if(!fs::is_directory(d,ec)) return v;
  for(auto& e:fs::directory_iterator(d,ec)){ const std::string n=e.path().filename().string(); if(starts(n,prefix.c_str())&&n.size()>4&&n.substr(n.size()-4)==".glb") v.push_back(n); } std::sort(v.begin(),v.end()); return v; }
ObjectId MaderoAmbient::spawnModel(const std::vector<std::string>& glbs,bool character,const std::string& name){
  if(ed.project().root().empty()||ed.bundledAssetsRoot.empty()) return 0; std::error_code ec; ObjectId prevPlayer=0; for(ObjectId pid:w.allIds()){ const Object* po=w.find(pid); if(po&&po->player.has_value()){ prevPlayer=pid; break; } }
  for(const std::string& f:glbs){ ObjectId id=0; std::string e;
    const std::string src=ed.bundledAssetsRoot+"/models/madero/"+f, src2=ed.bundledAssetsRoot+"/models/"+f;
    if(character){ if(fs::is_regular_file(src,ec)) id=ed.importCharacter(src,&e); else if(fs::is_regular_file(src2,ec)) id=ed.importBundledCharacter(f,&e); }
    else if(fs::is_regular_file(src,ec)){ const std::string rel="Assets/Models/Madero/"+f; fs::create_directories(ed.project().abs("Assets/Models/Madero"),ec); if(!fs::is_regular_file(ed.project().abs(rel),ec)) fs::copy_file(src,ed.project().abs(rel),ec); id=ed.addModel(rel,0); }
    if(!id) continue; if(prevPlayer) ed.setPlayer(prevPlayer); else if(w.hasComponent(id,"Player")) w.removeComponent(id,"Player"); ed.rename(id,name); return id; }
  return 0; }
std::string MaderoAmbient::ensureAudioFile(const std::string& n){
  const std::string rel="Assets/Audio/Madero/"+n+".wav"; if(ed.project().root().empty()) return ""; const std::string abs=ed.project().abs(rel); std::error_code ec; if(fs::is_regular_file(abs,ec)) return rel;
  const std::string src=ed.bundledAssetsRoot+"/audio/madero/"+n+".wav"; if(ed.bundledAssetsRoot.empty()||!fs::is_regular_file(src,ec)){ if(missingAudio_.insert(n).second) logWarn("madero","audio file missing: "+n+".wav"); return ""; }
  fs::create_directories(fs::path(abs).parent_path(),ec); fs::copy_file(src,abs,fs::copy_options::overwrite_existing,ec); if(ec){ missingAudio_.insert(n); return ""; } return rel; }
ObjectId MaderoAmbient::ambientSource(const std::string& name,const std::string& clip,bool loop,float vol){
  if(!audioEnabled) return 0; const std::string rel=ensureAudioFile(clip); if(rel.empty()) return 0; ObjectId id=w.create(name); std::string e; if(!id||!w.addComponent(id,"AudioSource",&e)) return 0;
  AudioSourceC& a=*w.find(id)->audioSource; a.clip=rel; a.loop=loop; a.volume=vol; a.spatial=false; a.playOnStart=false; a.mute=vol<=0.f; ed.audioSystem().play(id); return id; }
const std::vector<std::string>& MaderoAmbient::soundNames(){
  static const std::vector<std::string> v={"gull","gull_a","gull_b","gull_c","bell","horn","pickup","success","fail","click","step_brick","step_wood","step_grass","theme","lapping","wind","rain","traffic"}; return v; }
bool MaderoAmbient::playSound(const std::string& name,const Vec3* at,float vol){
  if(!audioEnabled) return false; std::string f; const auto var=[&](const char* b){ return std::string(b)+"_"+std::to_string(1+(int)(rnd(5)*2.999f)); };
  if(name=="gull") f=std::string("gull_")+(char)('a'+(int)(rnd(5)*2.999f)); else if(name=="bell") f="bridge_bell"; else if(name=="horn") f="bridge_horn"; else if(name=="click") f="ui_click";
  else if(name=="step_brick"||name=="step_wood"||name=="step_grass") f=var(name.c_str()); else if(name=="theme") f="theme_milonga"; else if(name=="lapping") f="amb_lapping"; else if(name=="wind") f="amb_wind"; else if(name=="rain") f="amb_rain"; else if(name=="traffic") f="amb_traffic";
  else if(name=="gull_a"||name=="gull_b"||name=="gull_c"||name=="pickup"||name=="success"||name=="fail") f=name; else return false;
  const std::string rel=ensureAudioFile(f); if(rel.empty()) return false; const float pitch=.94f+.12f*rnd(5); return ed.audioSystem().playOneShot(rel,at?*at:Vec3{},vol,pitch,at!=nullptr); }

// ---------------------------------------------------------------- lifecycle
void MaderoAmbient::init(){
  inited_=true; playT_=0; for(int i=0;i<8;i++){ rs_[i]=seed*2246822519u+(uint32_t)(i+1)*3266489917u; if(!rs_[i]) rs_[i]=1; for(int k=0;k<4;k++) xs(rs_[i]); }
  sched_=makeWeatherSchedule(seed,3.f*3600.f); weather_=AmbWeather::Clear; rain_=wet_=0.f; lightningT_=rndr(4,20.f,50.f); scan();
  active_=deck_||!nests_.empty()||!lamps_.empty()||!pedChains_.empty()||!vehChains_.empty()||!boatChains_.empty(); if(!active_) return;
  maxPeds=std::max(0,std::min(40,maxPeds)); ensureEnvironment(); applyEnv(true);
  nextB_=(std::floor(absH_/bridgePeriodHours)+1.0)*bridgePeriodHours; bphase_=BridgePhase::Closed; openT_=0; bangle_=0; warned_=false; blockOn_=false; if(blocker_){ Object* b=w.find(blocker_); if(b){ b->visible=false; if(b->collider) b->collider->isTrigger=true; } }
  // lamps: a small pool of real lights (never one per lamp) + emissive glow on the lamp / window materials
  { std::set<std::string> paths; for(ObjectId id:w.allIds()){ const Object* o=w.find(id); if(!o||!(starts(o->name,"Farola")||starts(o->name,"Ventanas"))) continue;
      if(o->mesh&&!o->mesh->material.empty()) paths.insert(o->mesh->material); if(o->model) for(auto& kv:o->model->materialOverrides) if(!kv.second.empty()) paths.insert(kv.second); }
    glowOrig_.clear(); for(const std::string& p:paths) if(const MaterialAsset* m=w.materialAsset(p)) glowOrig_[p]=*m; glowLast_=-1.f; }
  const int nl=std::min<int>(std::max(0,maxLampLights),(int)lamps_.size()); lampLights_.clear(); lightLamp_.assign(nl,-1);
  for(int i=0;i<nl;i++){ ObjectId id=w.create("Luz Farola "+std::to_string(i+1)); std::string e; if(!id||!w.addComponent(id,"Light",&e)) break; Object* o=w.find(id); LightDesc& d=o->light->desc; d.type=LightType::Point; d.color={1.f,.76f,.42f}; d.intensity=6.f; d.range=11.f; d.castShadows=false; o->visible=false; lampLights_.push_back(id); }
  // seagulls
  gulls_.clear(); if(!nests_.empty()){ const int per=std::max(1,gullsPerNest); const std::string mat=ensureMaterial("Assets/Materials/Madero/gaviota.nxmat",.93f,.94f,.95f);
    for(size_t n=0;n<nests_.size()&&gulls_.size()<12;n++) for(int k=0;k<per&&gulls_.size()<12;k++){ Gull g; g.nest=nests_[n]; g.ang=rndr(2,0.f,6.283f); g.radius=rndr(2,6.f,16.f); g.alt=rndr(2,7.f,15.f); g.omega=rndr(2,.35f,.7f)*(rnd(2)<.5f?-1.f:1.f); g.timer=rndr(2,10.f,35.f);
      g.pos=g.nest+Vec3{std::cos(g.ang)*g.radius,g.alt,std::sin(g.ang)*g.radius}; g.id=spawnProxy("Gaviota "+std::to_string(gulls_.size()+1),PrimitiveKind::Sphere,{.5f,.14f,.3f},mat); if(!g.id) continue; setPose(g.id,g.pos,0.f); gulls_.push_back(g); } }
  // pedestrians (pool; the density curve decides how many are active)
  peds_.clear(); if(!pedChains_.empty()&&maxPeds>0){ static const char* var[4]={"npc_peaton_a.glb","npc_peaton_b.glb","npc_peaton_c.glb","npc_peaton_d.glb"}; std::vector<std::string> fallback={"Block_Civil.glb","Block_Civil2.glb"};
    const std::string pm[4]={ensureMaterial("Assets/Materials/Madero/peaton_a.nxmat",.8f,.35f,.3f),ensureMaterial("Assets/Materials/Madero/peaton_b.nxmat",.25f,.45f,.75f),ensureMaterial("Assets/Materials/Madero/peaton_c.nxmat",.3f,.65f,.4f),ensureMaterial("Assets/Materials/Madero/peaton_d.nxmat",.85f,.75f,.3f)};
    for(int i=0;i<maxPeds;i++){ Walker p; const std::string nm="Peaton "+std::to_string(i+1); const int v=i%4; ObjectId id=0;
      if(useModels){ id=spawnModel({var[v]},true,nm); if(!id) id=spawnModel({fallback[i%2]},true,nm); }
      if(!id) id=spawnProxy(nm,PrimitiveKind::Cube,{.5f,1.7f,.35f},pm[v]); if(!id) break;
      p.id=id; p.chain=i%(int)pedChains_.size(); p.speed=rndr(1,1.0f,1.7f); p.nextIdle=rndr(1,10.f,50.f); p.dir=rnd(1)<.5f?1:-1; p.s=rndr(1,0.f,pedChains_[p.chain].len); setShown(id,false); peds_.push_back(p); } }
  // traffic: kinematic movers on closed loops; a bus on every long route
  veh_.clear(); if(!vehChains_.empty()){ std::vector<std::string> cars=modelFiles("veh_"), buses; std::vector<std::string> only; for(auto& f:cars){ if(f.find("bus")!=std::string::npos||f.find("colectivo")!=std::string::npos) buses.push_back(f); else if(f.find("bote")==std::string::npos&&f.find("boat")==std::string::npos) only.push_back(f); } cars=only;
    const std::string cm[3]={ensureMaterial("Assets/Materials/Madero/auto_a.nxmat",.75f,.15f,.15f),ensureMaterial("Assets/Materials/Madero/auto_b.nxmat",.2f,.3f,.6f),ensureMaterial("Assets/Materials/Madero/auto_c.nxmat",.8f,.8f,.78f)}; const std::string bm=ensureMaterial("Assets/Materials/Madero/colectivo.nxmat",.9f,.6f,.1f);
    for(size_t r=0;r<vehChains_.size();r++){ const int n=std::max(2,std::min(5,(int)(vehChains_[r].len/70.f))); const bool bus=vehChains_[r].len>100.f;
      for(int k=0;k<n+(bus?1:0);k++){ Vehicle v; v.route=(int)r; v.bus=bus&&k==n; v.length=v.bus?11.f:4.4f; v.vmax=v.bus?rndr(3,5.5f,7.5f):rndr(3,7.f,11.f); v.nextStop=rndr(3,30.f,120.f); v.s=vehChains_[r].len*((float)k/(float)(n+(bus?1:0)))+rndr(3,0.f,6.f);
        const std::string nm=std::string(v.bus?"Colectivo ":"Auto ")+std::to_string(veh_.size()+1); ObjectId id=0;
        if(useModels){ if(v.bus&&!buses.empty()) id=spawnModel({buses[k%buses.size()]},false,nm); else if(!v.bus&&!cars.empty()) id=spawnModel({cars[veh_.size()%cars.size()]},false,nm); }
        if(!id) id=spawnProxy(nm,PrimitiveKind::Cube,v.bus?Vec3{2.5f,3.1f,11.f}:Vec3{1.8f,1.4f,4.2f},v.bus?bm:cm[veh_.size()%3]); if(!id) continue; v.id=id; v.pos=chainAt(vehChains_[r],v.s); veh_.push_back(v); } } }
  boats_.clear(); if(!boatChains_.empty()){ const std::string bm=ensureMaterial("Assets/Materials/Madero/bote.nxmat",.9f,.9f,.92f); std::vector<std::string> bf; for(auto& f:modelFiles("veh_")) if(f.find("bote")!=std::string::npos||f.find("boat")!=std::string::npos) bf.push_back(f);
    for(int i=0;i<2;i++){ Boat b; b.chain=i%(int)boatChains_.size(); b.s=rndr(6,0.f,boatChains_[b.chain].len); b.speed=rndr(6,.8f,1.6f); b.phase=rndr(6,0.f,6.28f); b.dir=i%2?-1:1; ObjectId id=0; const std::string nm="Bote "+std::to_string(i+1);
      if(useModels&&!bf.empty()) id=spawnModel({bf[i%bf.size()]},false,nm); if(!id) id=spawnProxy(nm,PrimitiveKind::Cube,{1.8f,.6f,5.f},bm); if(!id) continue; b.id=id; boats_.push_back(b); } }
  // rain emitter (own, small: the Environment precipitation is off by default, see ENVIRONMENT.md)
  rainFx_=w.create("Lluvia Madero"); { std::string e; if(rainFx_&&w.addComponent(rainFx_,"ParticleEmitter",&e)){ Object* o=w.find(rainFx_); o->particles=particles::makePreset(particles::Preset::Rain); o->particles->maxParticles=500; o->particles->rate=0.f; o->particles->shapeSize=14.f; o->particles->playOnStart=true; o->visible=false; } else rainFx_=0; }
  // audio: looping beds + theme (non spatial 2D sources; one-shots are spatial)
  ambSrc_.clear(); ambSrc_["lapping"]=ambientSource("Amb Olas","amb_lapping",true,0.f); ambSrc_["wind"]=ambientSource("Amb Viento","amb_wind",true,0.f); ambSrc_["rain"]=ambientSource("Amb Lluvia","amb_rain",true,0.f);
  ambSrc_["traffic"]=ambientSource("Amb Trafico","amb_traffic",true,0.f); ambSrc_["theme"]=ambientSource("Musica Madero","theme_milonga",true,0.f); applyBridge(); }
void MaderoAmbient::clearRuntime(){
  for(auto& kv:glowOrig_) w.setMaterialAsset(kv.first,kv.second); glowOrig_.clear(); glowLast_=-1.f;
  gulls_.clear(); peds_.clear(); veh_.clear(); boats_.clear(); lamps_.clear(); lampLights_.clear(); lightLamp_.clear(); nests_.clear(); pedChains_.clear(); vehChains_.clear(); boatChains_.clear(); ambSrc_.clear();
  deck_=pivot_=blocker_=rainFx_=envId_=0; thief_=-1; bphase_=BridgePhase::Closed; openT_=0; bangle_=0; blockOn_=false; warned_=false; lampsLit_=0; haveLastP_=false; still_=0; stepT_=0; }
void MaderoAmbient::shutdown(){ if(inited_) clearRuntime(); inited_=false; active_=false; }
void MaderoAmbient::ensureEnvironment(){
  envId_=ed.environmentSystem().findActive(); if(!envId_){ envId_=w.create("Ambiente Madero"); std::string e; if(!w.addComponent(envId_,"Environment",&e)){ w.destroy(envId_); envId_=0; return; } EnvironmentC& c=*w.find(envId_)->environment; c.latitude=-34.6f; c.dayOfYear=280.f; c.dayLengthMinutes=24.f; c.lightning=true; }
  EnvironmentC& c=*w.find(envId_)->environment; c.autoAdvance=false; c.transitionSeconds=25.f; w.touch(); }
void MaderoAmbient::applyEnv(bool force){
  Object* o=envId_?w.find(envId_):nullptr; if(!o||!o->environment) return; EnvironmentC& c=*o->environment;
  if(force||std::fabs(hours_-lastEnvSet_)>=.002f||(hours_<lastEnvSet_)){ lastEnvSet_=hours_; if(!ed.environmentSystem().setTimeOfDay(hours_)) c.timeOfDay=hours_; c.timeOfDay=hours_; w.touch(); }
  const WeatherKind k=weather_==AmbWeather::Clear?WeatherKind::Clear:(weather_==AmbWeather::Overcast?WeatherKind::Overcast:WeatherKind::Rain); if(c.weather!=k){ c.weather=k; w.touch(); }
  if(std::fabs(c.windStrength-windNow_)>.01f){ c.windStrength=windNow_; w.touch(); } }
Vec3 MaderoAmbient::playerPos(){ if(havePOver_) return pOver_; if(ed.playerActive()) return ed.playerFeet(); return ed.camera.target; }

// ---------------------------------------------------------------- time of day
void MaderoAmbient::setTimeOfDay(float h){
  if(!std::isfinite(h)) return; h=std::fmod(h,24.f); if(h<0) h+=24.f; if(h<hours_-12.f) dayCount_++; hours_=h; absH_=dayCount_*24.0+hours_; externalClock_=true; if(inited_&&active_) applyEnv(false); }
void MaderoAmbient::tickClock(float dt){
  if(!externalClock_&&autoClock){ hours_+=clockHoursPerSec*dt; if(hours_>=24.f){ hours_-=24.f; dayCount_++; } absH_=dayCount_*24.0+hours_; }
  night_=hours_>=12.f?sstep(18.5f,19.75f,hours_):1.f-sstep(5.5f,6.75f,hours_); applyEnv(false); }
float MaderoAmbient::pedDensity()const{
  static const float tab[][2]={{0,.15f},{6,.15f},{8,.35f},{10,.65f},{12.5f,1.f},{15,.8f},{17.5f,.95f},{20,.7f},{22,.4f},{24,.15f}}; const float h=hours_;
  for(size_t i=1;i<sizeof(tab)/sizeof(tab[0]);i++) if(h<=tab[i][0]){ const float u=(h-tab[i-1][0])/(tab[i][0]-tab[i-1][0]); return tab[i-1][1]+(tab[i][1]-tab[i-1][1])*u; } return .15f; }

// ---------------------------------------------------------------- weather
bool MaderoAmbient::setWeather(AmbWeather k){ weatherAuto_=false; weather_=k; storm_=false; applyEnv(true); return true; }
void MaderoAmbient::tickWeather(float dt){
  if(weatherAuto_&&!sched_.empty()){ const float horizon=sched_.back().end; const float t=std::fmod(playT_,horizon); const WeatherSeg* s=&sched_.back(); for(const WeatherSeg& g:sched_) if(t<g.end){ s=&g; break; } if(s->kind!=weather_){ weather_=s->kind; } storm_=s->storm&&s->kind==AmbWeather::Rain; }
  const float target=weather_==AmbWeather::Rain?(storm_?1.f:.8f):0.f; rain_+=clampf(target-rain_,-dt/6.f,dt/8.f); rain_=clampf(rain_,0.f,1.f);
  wet_+=(rain_>.1f?dt/10.f:-dt/90.f); wet_=clampf(wet_,0.f,1.f);
  const float wt=weather_==AmbWeather::Clear?.8f:(weather_==AmbWeather::Overcast?1.3f:(storm_?2.6f:1.9f)); windNow_+=(wt-windNow_)*std::min(1.f,dt*.15f);
  if(rain_>.5f&&storm_){ lightningT_-=dt; if(lightningT_<=0.f){ lightningT_=rndr(4,20.f,60.f); ed.environmentSystem().triggerLightning(rndr(4,600.f,3500.f)); } }
  if(rainFx_){ Object* o=w.find(rainFx_); if(o&&o->particles){ const Vec3 p=playerPos(); Transform t=w.local(rainFx_); t.position=p+Vec3{0,10.f,0}; if(fin(t.position)) w.setLocal(rainFx_,t); o->particles->rate=420.f*rain_; setShown(rainFx_,rain_>.02f); } }
  applyEnv(false); }

// ---------------------------------------------------------------- bridge
void MaderoAmbient::setBlock(bool on){
  blockOn_=on; Object* b=blocker_?w.find(blocker_):nullptr; if(!b) return; b->visible=on; if(b->collider) b->collider->isTrigger=!on; w.touch(); if(phys::ScenePhysics* sim=ed.simulation()) sim->syncNow(); }
void MaderoAmbient::applyBridge(){
  Object* d=deck_?w.find(deck_):nullptr; if(!d) return; const float th=bangle_*3.14159265f/180.f; const Quat q=Quat::fromAxisAngle({0,1,0},th);
  Vec3 pos=pivot0_+q.rotate(deck0_.position-pivot0_); Quat rot=q*deck0_.rotation; if(!fin(pos)) return;
  if(phys::ScenePhysics* sim=ed.simulation(); sim&&d->rigidbody&&d->rigidbody->kinematic){ sim->setKinematicTarget(deck_,pos,rot); return; }
  Transform t=w.local(deck_); if(d->parent){ const Transform pw=w.worldTransform(d->parent); const Vec3 rel=pw.rotation.conjugate().rotate(pos-pw.position); t.position={rel.x/(pw.scale.x?pw.scale.x:1.f),rel.y/(pw.scale.y?pw.scale.y:1.f),rel.z/(pw.scale.z?pw.scale.z:1.f)}; t.rotation=pw.rotation.conjugate()*rot; } else { t.position=pos; t.rotation=rot; }
  w.setLocal(deck_,t); }
void MaderoAmbient::bridgeForce(bool open){
  const float sw=bridgeSwingSeconds, tot=bridgeOpenSeconds;
  if(open){ if(!bridgeOpen()){ bphase_=BridgePhase::Opening; openT_=0.f; setBlock(true); if(onBridgeChange) onBridgeChange(true); const Vec3 p=pivot0_; if(deck_) playSound("bell",&p,1.f); } }
  else if(bridgeOpen()){ if(openT_<sw) openT_=tot-openT_; openT_=std::max(openT_,tot-sw); } }
float MaderoAmbient::secondsToNextChange()const{
  if(bridgeOpen()) return std::max(0.f,bridgeOpenSeconds-openT_); double rate=externalClock_?(rateKnown_?clockRate_:clockRate_):(autoClock?clockHoursPerSec:0.f); if(rate<1e-6) return -1.f; return (float)((nextB_-absH_)/rate); }
void MaderoAmbient::tickBridge(float dt){
  const double rate=externalClock_?clockRate_:(autoClock?clockHoursPerSec:0.f);
  if(bphase_==BridgePhase::Closed||bphase_==BridgePhase::Warning){
    if(nextB_-absH_>bridgePeriodHours+1e-3) nextB_=(std::floor(absH_/bridgePeriodHours)+1.0)*bridgePeriodHours;                         // the clock was set back
    if(absH_>=nextB_){ const double over=absH_-nextB_; nextB_+=bridgePeriodHours; while(nextB_<=absH_) nextB_+=bridgePeriodHours; if(over<=.25){ bridgeForce(true); warned_=false; } else { bphase_=BridgePhase::Closed; warned_=false; } }   // a clock jump past the slot skips it
    else if(rate>1e-6&&(nextB_-absH_)/rate<=bridgeWarnSeconds){ if(!warned_){ warned_=true; bphase_=BridgePhase::Warning; const Vec3 p=pivot0_; if(deck_) playSound("horn",&p,1.f); if(onBridgeWarning) onBridgeWarning(); } }
    else if(bphase_==BridgePhase::Warning){ bphase_=BridgePhase::Closed; warned_=false; } }
  else { openT_+=dt; const float sw=std::max(.1f,bridgeSwingSeconds), tot=bridgeOpenSeconds;
    if(openT_>=tot){ bphase_=BridgePhase::Closed; openT_=0.f; bangle_=0.f; applyBridge(); setBlock(false); warned_=false; if(deck_){ const Vec3 p=pivot0_; playSound("bell",&p,1.f); } if(onBridgeChange) onBridgeChange(false); return; }
    bphase_=openT_<sw?BridgePhase::Opening:(openT_<tot-sw?BridgePhase::Open:BridgePhase::Closing);
    const float u=bphase_==BridgePhase::Opening?openT_/sw:(bphase_==BridgePhase::Closing?(tot-openT_)/sw:1.f); const float e=u*u*u*(u*(u*6.f-15.f)+10.f); bangle_=bridgeMaxAngleDeg*clampf(e,0.f,1.f); applyBridge(); } }

// ---------------------------------------------------------------- lamps (night): a pool of lights moved to the lamps nearest to the player + emissive glow
void MaderoAmbient::tickLamps(float dt){
  lampT_-=dt; const bool on=night_>.01f;
  if(std::fabs(night_-glowLast_)>.01f){ glowLast_=night_; for(auto& kv:glowOrig_){ MaterialAsset m=kv.second; bool any=m.emissive[0]+m.emissive[1]+m.emissive[2]>.01f; if(!any){ m.emissive[0]=1.f; m.emissive[1]=.78f; m.emissive[2]=.45f; m.emissiveIntensity=4.f; } m.emissiveIntensity=(any?kv.second.emissiveIntensity:4.f)*night_; w.setMaterialAsset(kv.first,m); } }
  lampsLit_=on?(int)lamps_.size():0;
  if(lampT_<=0.f||!on){ lampT_=.5f; const Vec3 p=playerPos(); const int n=(int)lampLights_.size();
    if(on&&n>0){ std::vector<std::pair<float,int>> order; for(size_t i=0;i<lamps_.size();i++){ Vec3 d=lamps_[i].top-p; d.y=0; const float l=length(d); if(l<60.f) order.push_back({l,(int)i}); } std::sort(order.begin(),order.end()); if((int)order.size()>n) order.resize(n);
      std::set<int> want; for(auto& pr:order) want.insert(pr.second); std::set<int> has; for(int& li:lightLamp_){ if(li>=0&&!want.count(li)) li=-1; if(li>=0) has.insert(li); }
      for(int k:want) if(!has.count(k)){ for(int& li:lightLamp_) if(li<0){ li=k; break; } } }
    else for(int& li:lightLamp_) li=-1; }
  for(size_t i=0;i<lampLights_.size();i++){ Object* o=w.find(lampLights_[i]); if(!o||!o->light) continue; const int li=lightLamp_[i]; const bool show=on&&li>=0;
    if(show){ Transform t=w.local(lampLights_[i]); t.position=lamps_[li].top; w.setLocal(lampLights_[i],t); o->light->desc.intensity=6.f*night_; } if(o->visible!=show){ o->visible=show; w.touch(); } } }

// ---------------------------------------------------------------- seagulls
bool MaderoAmbient::gullHasItem()const{ for(const Gull& g:gulls_) if(g.hasItem) return true; return false; }
void MaderoAmbient::gullEvent(GullEvent::Kind k,int gi){ GullEvent e; e.kind=k; e.gull=gi; e.at=gi>=0&&gi<(int)gulls_.size()?gulls_[gi].pos:Vec3{}; if(onGull) onGull(e); }
void MaderoAmbient::startSwoop(int gi){ Gull& g=gulls_[gi]; g.st=GS::Swoop; g.chase=0.f; thief_=gi; setShown(g.id,true); gullEvent(GullEvent::Swoop,gi); const Vec3 p=g.pos; playSound("gull",&p,1.f); }
bool MaderoAmbient::forceGullTheft(){ if(gulls_.empty()||thief_>=0) return false; const Vec3 pp=playerPos(); int best=-1; float bd=1e9f; for(size_t i=0;i<gulls_.size();i++){ const float d=length(gulls_[i].pos-pp); if(d<bd){ bd=d; best=(int)i; } } if(best<0) return false; startSwoop(best); return true; }
void MaderoAmbient::resolveTheft(int gi,bool recovered){
  Gull& g=gulls_[gi]; g.hasItem=false; g.st=GS::Takeoff; g.chase=0.f; thief_=-1; theftCd_=recovered?40.f:25.f; gullEvent(recovered?GullEvent::Recovered:GullEvent::Lost,gi); if(onGullResolved) onGullResolved(recovered); }
void MaderoAmbient::tickGulls(float dt){
  const Vec3 pp=playerPos(); if(haveLastP_&&dt>1e-5f){ Vec3 d=pp-lastP_; d.y=0; const float sp=std::min(30.f,length(d)/dt); pSpeed_+=(sp-pSpeed_)*std::min(1.f,dt*8.f); } lastP_=pp; haveLastP_=true;
  if(pSpeed_<.4f) still_+=dt; else still_=0.f; theftCd_=std::max(0.f,theftCd_-dt);
  if(gulls_.empty()) return;
  if(carrying_&&!indoors_&&still_>gullStandStillSeconds&&theftCd_<=0.f&&thief_<0){ theftRoll_-=dt; if(theftRoll_<=0.f){ theftRoll_=1.f; if(rnd(2)<.5f){ int best=-1; float bd=120.f; for(size_t i=0;i<gulls_.size();i++){ const Gull& g=gulls_[i]; if(g.st==GS::Swoop||g.st==GS::Flee) continue; const float d=length(g.pos-pp); if(d<bd){ bd=d; best=(int)i; } } if(best>=0) startSwoop(best); } } }
  if(thief_>=0&&gulls_[thief_].st==GS::Swoop&&(!carrying_||indoors_)){ gulls_[thief_].st=GS::Takeoff; thief_=-1; }          // the order is gone / the player went inside: the gull gives up
  for(size_t i=0;i<gulls_.size();i++){ Gull& g=gulls_[i]; Vec3 tgt=g.pos; float spd=8.f; const Vec3 prev=g.pos;
    switch(g.st){
      case GS::Circle: g.ang+=g.omega*dt; tgt=g.nest+Vec3{std::cos(g.ang)*g.radius,g.alt+1.5f*std::sin(g.ang*2.f),std::sin(g.ang)*g.radius}; g.pos=g.pos+(tgt-g.pos)*std::min(1.f,dt*2.5f); g.timer-=dt;
        if(g.timer<=0.f){ g.st=GS::Landing; g.perch=g.nest+Vec3{rndr(2,-3.f,3.f),.15f,rndr(2,-3.f,3.f)}; } break;
      case GS::Landing: tgt=g.perch; spd=5.f; { Vec3 d=tgt-g.pos; const float l=length(d); if(l<.12f){ g.pos=tgt; g.st=GS::Landed; g.timer=rndr(2,8.f,20.f); } else g.pos=g.pos+d*(std::min(l,spd*dt)/l); } break;
      case GS::Landed: g.timer-=dt; if(g.timer<=0.f) g.st=GS::Takeoff; break;
      case GS::Takeoff: tgt=g.nest+Vec3{std::cos(g.ang)*g.radius,g.alt,std::sin(g.ang)*g.radius}; { Vec3 d=tgt-g.pos; const float l=length(d); if(l<1.f){ g.st=GS::Circle; g.timer=rndr(2,15.f,40.f); } else g.pos=g.pos+d*(std::min(l,5.f*dt)/l); } break;
      case GS::Swoop: tgt=pp+Vec3{0,1.6f,0}; { Vec3 d=tgt-g.pos; const float l=length(d); if(l<1.3f){ g.hasItem=true; g.st=GS::Flee; g.chase=0.f; Vec3 away=g.pos-pp; away.y=0; if(length(away)<.1f) away={1,0,0}; g.vel=normalize(away); ++thefts_; gullEvent(GullEvent::Theft,(int)i); if(onGullTheft) onGullTheft(); }
          else g.pos=g.pos+d*(std::min(l,11.f*dt)/l); } break;
      case GS::Flee: g.chase+=dt; { const float sp=g.chase<4.f?5.5f:8.5f; const float ty=pp.y+(g.chase<4.f?1.8f+g.chase*.5f:3.8f+(g.chase-4.f)*1.2f); g.pos.x+=g.vel.x*sp*dt; g.pos.z+=g.vel.z*sp*dt; g.pos.y+=(ty-g.pos.y)*std::min(1.f,dt*2.f);
          Vec3 dp=g.pos-pp; dp.y=0.f; if(g.chase>.6f&&length(dp)<gullRecoverRadius&&g.pos.y-pp.y<3.2f) resolveTheft((int)i,true); else if(g.chase>=gullChaseSeconds) resolveTheft((int)i,false); } break; }
    if(!fin(g.pos)) g.pos=g.nest+Vec3{0,g.alt,0}; const Vec3 mv=g.pos-prev; const float yaw=(mv.x*mv.x+mv.z*mv.z>1e-6f)?std::atan2(mv.x,mv.z):0.f; const float bank=g.st==GS::Circle?(g.omega>0?-.35f:.35f):0.f;
    if(g.st==GS::Landed) setPose(g.id,g.pos,g.vel.x*0.f+yaw,0.f); else setPose(g.id,g.pos,yaw,bank); }
  gullCry_-=dt; if(gullCry_<=0.f){ gullCry_=rndr(5,7.f,16.f); const int gi=(int)(rnd(5)*gulls_.size()*.999f); if(gi<(int)gulls_.size()&&length(gulls_[gi].pos-pp)<70.f){ const Vec3 p=gulls_[gi].pos; playSound("gull",&p,.8f); } } }

// ---------------------------------------------------------------- pedestrians
int MaderoAmbient::pedestrianCount()const{ int n=0; for(const Walker& p:peds_) if(p.active) n++; return n; }
Vec3 MaderoAmbient::pedestrianPosition(int i)const{ return i>=0&&i<(int)peds_.size()?peds_[i].pos:Vec3{}; }
Vec3 MaderoAmbient::vehiclePosition(int i)const{ return i>=0&&i<(int)veh_.size()?veh_[i].pos:Vec3{}; }
void MaderoAmbient::tickPeds(float dt){
  if(peds_.empty()) return; const Vec3 pp=playerPos(); static float acc=0.f; (void)acc;
  const int target=std::min<int>((int)peds_.size(),(int)std::lround(peds_.size()*pedDensity())); int act=pedestrianCount();
  for(Walker& p:peds_){ if(act<target&&!p.active){ const Chain& c=pedChains_[p.chain]; for(int tries=0;tries<6;tries++){ p.s=rndr(1,0.f,c.len); const Vec3 q=chainAt(c,p.s); if(length(q-pp)>10.f||tries==5){ p.pos=q; break; } } p.active=true; p.walking=true; p.idle=0.f; setShown(p.id,true); setAnimWalk(p.id,true,p.speed); act++; }
    else if(act>target&&p.active&&length(p.pos-pp)>15.f){ p.active=false; setShown(p.id,false); act--; } }
  for(Walker& p:peds_){ if(!p.active) continue; const Chain& c=pedChains_[p.chain];
    if(p.idle>0.f){ p.idle-=dt; if(p.idle<=0.f){ p.walking=true; setAnimWalk(p.id,true,p.speed); } } else { p.nextIdle-=dt; if(p.nextIdle<=0.f){ p.idle=rndr(1,2.f,5.f); p.nextIdle=rndr(1,20.f,60.f); p.walking=false; setAnimWalk(p.id,false,0.f); } }
    Vec3 d{0,0,1}; Vec3 q=chainAt(c,p.s,&d); const Vec3 fwd=d*(float)p.dir; const Vec3 right{fwd.z,0.f,-fwd.x}; Vec3 rel=pp-q; rel.y=0; const float dist=length(rel); float slow=1.f, tl=0.f;
    if(dist<4.5f&&dot(rel,fwd)>-.5f){ const float side=dot(rel,right)>=0.f?-1.f:1.f; tl=side*1.5f*(1.f-dist/4.5f); if(dist<1.8f&&dot(rel,fwd)>0.f) slow=dist<1.f?0.f:.35f; }                 // step aside, slow down in front of the player
    p.lat+=(tl-p.lat)*std::min(1.f,dt*3.f);
    if(p.walking){ p.s+=(float)p.dir*p.speed*slow*dt; if(c.closed){ if(p.s>c.len) p.s-=c.len; if(p.s<0.f) p.s+=c.len; } else if(p.s>c.len){ p.s=c.len; p.dir=-1; } else if(p.s<0.f){ p.s=0.f; p.dir=1; } }
    q=chainAt(c,p.s,&d); p.pos=q+right*p.lat; setPose(p.id,p.pos,std::atan2(fwd.x,fwd.z)); } }

// ---------------------------------------------------------------- traffic + boats
void MaderoAmbient::tickTraffic(float dt){
  for(size_t i=0;i<veh_.size();i++){ Vehicle& v=veh_[i]; const Chain& c=vehChains_[v.route]; float gap=1e9f;
    for(size_t k=0;k<veh_.size();k++){ if(k==i||veh_[k].route!=v.route) continue; float g=veh_[k].s-v.s; if(g<0.f) g+=c.len; g-=(veh_[k].length+v.length)*.5f; gap=std::min(gap,g); }
    float target=v.vmax; if(v.stopT>0.f){ v.stopT-=dt; target=0.f; } if(gap<20.f) target=std::min(target,std::max(0.f,(gap-4.f)*.8f));
    v.v+=clampf(target-v.v,-7.f*dt,3.f*dt); v.v=std::max(0.f,v.v); const float ds=v.v*dt; v.s+=ds; if(v.s>=c.len) v.s-=c.len; v.nextStop-=ds; if(v.nextStop<=0.f){ v.stopT=rndr(3,2.f,5.f); v.nextStop=rndr(3,40.f,140.f); }
    Vec3 d{0,0,1}; v.pos=chainAt(c,v.s,&d); setPose(v.id,v.pos,std::atan2(d.x,d.z)); } }
void MaderoAmbient::tickBoats(float dt){
  for(Boat& b:boats_){ const Chain& c=boatChains_[b.chain]; b.s+=b.speed*(float)b.dir*dt; if(c.closed){ if(b.s>c.len) b.s-=c.len; if(b.s<0.f) b.s+=c.len; } else if(b.s>c.len){ b.s=c.len; b.dir=-1; } else if(b.s<0.f){ b.s=0.f; b.dir=1; }
    b.phase+=dt*1.3f; Vec3 d{0,0,1}; Vec3 q=chainAt(c,b.s,&d); q.y+=.06f*std::sin(b.phase); setPose(b.id,q,std::atan2(d.x*(float)b.dir,d.z*(float)b.dir),.05f*std::sin(b.phase*.8f)); } }

// ---------------------------------------------------------------- audio mix
void MaderoAmbient::tickAudio(float dt){
  if(!audioEnabled) return; const float k=std::min(1.f,dt*.6f);
  auto setv=[&](const char* n,float target){ auto it=ambSrc_.find(n); if(it==ambSrc_.end()||!it->second) return; Object* o=w.find(it->second); if(!o||!o->audioSource) return; AudioSourceC& a=*o->audioSource; a.volume+=(target-a.volume)*k; a.mute=a.volume<.003f&&target<.003f; };
  const float windN=clampf((windNow_-.6f)/2.f,0.f,1.f); setv("lapping",.34f*(1.f-.4f*rain_)*(1.f-.3f*night_)); setv("wind",.08f+.3f*windN); setv("rain",.75f*rain_); setv("traffic",.2f*pedDensity()+.05f); setv("theme",musicEnabled?musicVolume*(1.f-.3f*rain_):0.f);
  if(pSpeed_>.8f&&!indoors_){ stepT_-=dt; if(stepT_<=0.f){ stepT_=pSpeed_>5.f?.3f:.5f; const Vec3 pp=playerPos(); std::string surf="step_brick";
      if(phys::ScenePhysics* sim=ed.simulation()){ phys::SceneRayHit h; if(sim->raycast(Ray{pp+Vec3{0,.5f,0},Vec3{0,-1,0}},2.f,h)){ const Object* ho=w.find(h.object); if(ho){ const std::string& n=ho->name; if(n.find("Madera")!=std::string::npos||n.find("Muelle")!=std::string::npos||n.find("Pasarela")!=std::string::npos||n.find("Puente")!=std::string::npos||n.find("Tablero")!=std::string::npos) surf="step_wood";
          else if(n.find("Pasto")!=std::string::npos||n.find("Cesped")!=std::string::npos||n.find("Reserva")!=std::string::npos||n.find("Tierra")!=std::string::npos||ho->terrain) surf="step_grass"; } } }
      playSound(surf,&pp,.5f); } } else stepT_=0.f; }

// ---------------------------------------------------------------- frame
void MaderoAmbient::tick(float dt){
  if(!inited_) init(); if(!active_) return; dt=std::max(0.f,std::min(.25f,std::isfinite(dt)?dt:0.f)); playT_+=dt;
  tickClock(dt); tickWeather(dt); tickBridge(dt); tickLamps(dt); tickGulls(dt); tickPeds(dt); tickTraffic(dt); tickBoats(dt); tickAudio(dt); }
void Editor::ambientTick(float dt,bool run){
  if(!playing_){ if(amb_) amb_->shutdown(); return; } if(!run) return; ambient().tick(dt); }
MaderoAmbient& Editor::ambient(){ if(!amb_) amb_=std::make_shared<MaderoAmbient>(*this); return *amb_; }

// ---------------------------------------------------------------- status
Json MaderoAmbient::status(){
  Json j=Json::object(); j.set("ok",true); j.set("active",active_); j.set("playing",ed.isPlaying()); j.set("hours",hours_); j.set("night",night_); j.set("externalClock",externalClock_);
  Json wj=Json::object(); wj.set("state",toString(weather_)); wj.set("auto",weatherAuto_); wj.set("raining",isRaining()); wj.set("rain",rain_); wj.set("wet",wet_); wj.set("wind",windNow_); wj.set("storm",storm_); j.set("weather",wj);
  Json b=Json::object(); b.set("phase",toString(bphase_)); b.set("open",bridgeOpen()); b.set("angle",bangle_); b.set("blocked",blockOn_); b.set("secondsToNextChange",secondsToNextChange()); b.set("hasDeck",deck_!=0); b.set("hasBlocker",blocker_!=0); j.set("bridge",b);
  Json g=Json::object(); g.set("count",(int)gulls_.size()); g.set("carrying",carrying_); g.set("standStill",still_); g.set("thefts",thefts_); g.set("hasItem",gullHasItem()); j.set("gulls",g);
  Json c=Json::object(); c.set("pedsActive",pedestrianCount()); c.set("pedsPool",(int)peds_.size()); c.set("pedChains",(int)pedChains_.size()); c.set("vehicles",(int)veh_.size()); c.set("vehicleRoutes",(int)vehChains_.size()); c.set("boats",(int)boats_.size()); c.set("density",pedDensity()); j.set("crowd",c);
  Json l=Json::object(); l.set("lamps",(int)lamps_.size()); l.set("lit",lampsLit_); int on=0; for(ObjectId id:lampLights_){ const Object* o=w.find(id); if(o&&o->visible) on++; } l.set("lights",on); l.set("lightPool",(int)lampLights_.size()); j.set("lamps",l);
  Json a=Json::object(); a.set("enabled",audioEnabled); a.set("sources",(int)ambSrc_.size()); Json miss=Json::array(); for(auto& m:missingAudio_) miss.push(m); a.set("missing",miss); Json nm=Json::array(); for(auto& s:soundNames()) nm.push(s); a.set("sounds",nm); j.set("audio",a); return j; }
}
