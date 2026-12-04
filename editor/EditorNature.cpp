// Stage 9.3 editor integration: vegetation + water (lazy systems, panels, add actions with kind defaults).
#include "Editor.h"
#include "../engine/core/Log.h"
namespace nx::editor {
vegetation::VegetationSystem& Editor::vegetationSystem(){ if(!veg_) veg_=std::make_unique<vegetation::VegetationSystem>(w_,&terrainSystem()); return *veg_; }
water::WaterSystem& Editor::waterSystem(){ if(!water_) water_=std::make_unique<water::WaterSystem>(w_,&terrainSystem()); return *water_; }
environment::EnvironmentSystem& Editor::environmentSystem(){ if(!env_) env_=std::make_unique<environment::EnvironmentSystem>(w_); return *env_; }
void Editor::updateNature(const Camera& cam){
  bool t=terrain_!=nullptr, v=veg_!=nullptr, wa=water_!=nullptr, en=env_!=nullptr;
  if(!(t&&v&&wa&&en)) for(ObjectId i:w_.allIds()){ const Object* o=w_.find(i); if(!o) continue; t=t||o->terrain; v=v||o->vegetation; wa=wa||o->water; en=en||o->environment; if(t&&v&&wa&&en) break; }
  if(t) terrainSystem().update(cam);
  // Environment overrides renderer.settings AFTER World::sync (done by the caller) and drives the wind of the vegetation, so it runs before them. The clock only runs in Play / preview.
  if(en){ auto& e=environmentSystem(); e.bindVegetation(veg_.get()); e.bindAudio(playing_?audio_.get():nullptr); const float dt=(float)std::max(0.0,std::min(.25,natureTime_-envLastT_)); envLastT_=natureTime_; e.update(cam,dt,playing_||envPreview_); }
  if(v) vegetationSystem().update(cam,natureTime_);
  if(v&&playing_&&sim_&&sim_->running()){ if(!vegPhys_){ vegPhys_=std::make_unique<vegetation::VegetationPhysics>(vegetationSystem()); vegPhys_->attach(sim_.get()); } vegPhys_->update(cam.position); }   // Stage 9.5: solid tree trunks around the camera / player
  if(wa) waterSystem().update(cam,natureTime_); }
void Editor::ensureSplashEmitter(){                                                    // one shared droplet emitter, created at Play start when there is water (Stop removes it: it is not in the scene snapshot)
  bool anyWater=false; for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(o&&o->water){ anyWater=true; break; } } if(!anyWater||(splashEmitter_&&w_.contains(splashEmitter_)&&bubbleEmitter_&&w_.contains(bubbleEmitter_))) return;
    { splashEmitter_=w_.create("__WaterSplash"); std::string e; w_.addComponent(splashEmitter_,"ParticleEmitter",&e);
      if(Object* o=w_.find(splashEmitter_)){ if(o->particles){ ParticleEmitterC& c=*o->particles; c=ParticleEmitterC{}; c.playOnStart=true; c.loop=true; c.rate=0.f; c.burstCount=0; c.maxParticles=200; c.shape=EmitShape::Cone; c.coneAngle=38.f; c.shapeSize=.12f;
        c.lifeMin=.45f; c.lifeMax=.95f; c.speedMin=1.8f; c.speedMax=4.2f; c.gravity=1.f; c.drag=.1f; c.sizeStart=.07f; c.sizeEnd=.025f; c.sizeVariance=.5f; c.colorStart={.85f,.93f,1.f}; c.colorEnd={.7f,.85f,.95f}; c.alphaStart=.85f; c.alphaEnd=0.f; c.fadeIn=0.f; c.intensity=1.f; c.autoDestroy=false; } } }
  if(!bubbleEmitter_||!w_.contains(bubbleEmitter_)){ bubbleEmitter_=w_.create("__WaterBubbles"); std::string e; w_.addComponent(bubbleEmitter_,"ParticleEmitter",&e);
    if(Object* o=w_.find(bubbleEmitter_)) if(o->particles){ ParticleEmitterC& c=*o->particles; c=ParticleEmitterC{}; c.playOnStart=true; c.loop=true; c.rate=0.f; c.burstCount=0; c.maxParticles=150; c.shape=EmitShape::Sphere; c.shapeSize=.25f; c.coneAngle=60.f;
      c.lifeMin=1.f; c.lifeMax=2.f; c.speedMin=.15f; c.speedMax=.5f; c.gravity=-.12f; c.drag=1.4f; c.turbulence=.6f; c.sizeStart=.05f; c.sizeEnd=.03f; c.sizeVariance=.5f; c.colorStart={.85f,.95f,1.f}; c.colorEnd={.8f,.92f,1.f}; c.alphaStart=.6f; c.alphaEnd=0.f; c.fadeIn=.05f; c.autoDestroy=false; } }
}
void Editor::waterInteract(float dt){
  if(!(dt>0.f)||!sim_) return; bool anyWater=false; for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(o&&o->water){ anyWater=true; break; } } if(!anyWater) return;
  water::WaterSystem& ws=waterSystem();
  if(rig_&&rig_->active()){ const Vec3 f=rig_->feet(); Vec3 v=havePrevFeet_?(f-prevPlayerFeet_)*(1.f/dt):Vec3{}; prevPlayerFeet_=f; havePrevFeet_=true; if(length(v)>60.f) v={}; ws.actor(rig_->object(),f,v,dt); } else havePrevFeet_=false;
  for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(!o||!o->rigidbody||o->rigidbody->kinematic||!o->collider||o->player||!w_.effectiveVisible(id)) continue;
    Vec3 v; if(!sim_->linearVelocity(id,v)) continue; AABB b=w_.worldBounds(id); ws.actor(id,Vec3{(b.min.x+b.max.x)*.5f,b.min.y,(b.min.z+b.max.z)*.5f},v,dt); }
  for(const water::WaterSystem::Splash& s:ws.takeSplashes()){                        // droplets: one shared emitter that is created on the first splash (removed again by Stop, it did not exist in the scene snapshot)
    if(!splashEmitter_) break; Transform t; t.position=s.pos; w_.setWorldTransform(splashEmitter_,t); w_.refreshTransforms(); particleSystem().burst(splashEmitter_,(int)std::max(6.f,std::min(60.f,s.strength*40.f))); }
  for(const water::WaterSystem::Splash& b:ws.takeBubbles()){ if(!bubbleEmitter_) break; Transform t; t.position=b.pos; w_.setWorldTransform(bubbleEmitter_,t); w_.refreshTransforms(); particleSystem().burst(bubbleEmitter_,(int)std::max(3.f,std::min(24.f,b.strength*18.f))); } }
bool Editor::addVegetation(ObjectId id,const std::string& kind,std::string* err){
  static const char* K[]={"conifer","broadleaf","bush","grass","flower"}; int ki=-1; for(int i=0;i<5;i++) if(kind==K[i]) ki=i;
  if(ki<0){ if(err)*err="unknown kind '"+kind+"' (conifer, broadleaf, bush, grass, flower)"; return false; } if(!w_.find(id)){ if(err)*err="no such object"; return false; }
  beginGroup("Vegetation "+kind); bool ok=true; if(!w_.hasComponent(id,"Vegetation")) ok=addComponent(id,"Vegetation",err);
  // kind defaults: density per 100 m2, scale, draw distance, LOD distance
  struct D{ float density,minS,maxS,draw,lod; } d[5]={{2,.8f,1.3f,160,60},{1.5f,.8f,1.2f,160,60},{4,.7f,1.4f,100,40},{300,.7f,1.2f,45,20},{20,.8f,1.2f,50,25}};
  if(ok) ok=setProperty(id,"Vegetation","kind",Json(kind),err)&&setProperty(id,"Vegetation","density",Json(d[ki].density),err)&&setProperty(id,"Vegetation","minScale",Json(d[ki].minS),err)&&setProperty(id,"Vegetation","maxScale",Json(d[ki].maxS),err)&&setProperty(id,"Vegetation","drawDistance",Json(d[ki].draw),err)&&setProperty(id,"Vegetation","lodDistance",Json(d[ki].lod),err);
  endGroup(); return ok; }
ObjectId Editor::waterTarget(ObjectId id){
  const Object* o=w_.find(id);
  if(o&&(o->water||!(o->mesh||o->model||o->player||o->animator||o->rigidbody||o->collider||o->camera||o->terrain))) return id;      // an existing water object or a bare empty: use it
  Vec3 at{camera.target.x,0.f,camera.target.z};
  if(o){ at=w_.worldTransform(id).position; }                                                                                         // the selection is scenery / a character: the water is its own object (never a component of the thing that moves)
  float low=1e30f; for(ObjectId i:w_.allIds()){ const Object* q=w_.find(i); if(!q||!(q->mesh||q->model)||q->water||q->terrain||!w_.effectiveVisible(i)) continue; low=std::min(low,w_.worldBounds(i).min.y); }
  at.y=low<1e29f?low+.1f:0.f;                                                                                                       // just above the lowest object, so slabs and floors stay above the water
  ObjectId n=createEmpty("Water"); if(!n) return 0; Transform tr; tr.position=at; w_.setLocal(n,tr); select(n); return n; }
bool Editor::addRiverPoint(std::string* err){
  auto fail=[&](const char* m){ if(err)*err=m; return false; };
  Vec3 at=camera.target; float gy; const bool haveG=terrainSystem().sampleAny(at.x,at.z,gy); const float y=haveG?gy+.4f:at.y;
  ObjectId id=primary(); const Object* o=w_.find(id);
  beginGroup("River point");
  if(!(o&&o->water&&o->water->shape==1)){
    ObjectId n=createEmpty("River"); if(!n){ endGroup(); return fail("could not create the river object"); } Transform tr; tr.position={at.x,y,at.z}; w_.setLocal(n,tr); select(n); id=n; std::string e;
    bool ok=w_.hasComponent(n,"Water")||addComponent(n,"Water",&e); ok=ok&&setProperty(n,"Water","shape",Json("river"),&e)&&setProperty(n,"Water","path",Json("0,0"),&e)&&setProperty(n,"Water","wave1Amplitude",Json(.04f),&e)&&setProperty(n,"Water","wave2Amplitude",Json(.02f),&e)&&setProperty(n,"Water","wave3Amplitude",Json(0.f),&e)&&setProperty(n,"Water","depthFade",Json(1.5f),&e)&&setProperty(n,"Water","animDistance",Json(200.f),&e);
    endGroup(); if(!ok) return fail("could not set up the river"); return true; }
  const Vec3 base=w_.worldTransform(id).position; std::string p=o->water->path; char buf[64]; std::snprintf(buf,sizeof buf,"%.2f,%.2f",at.x-base.x,at.z-base.z); if(!p.empty()) p+=","; p+=buf;
  std::string e; bool ok=setProperty(id,"Water","path",Json(p),&e); endGroup(); if(!ok) return fail("the river path is too long"); return true; }
bool Editor::removeRiverPoint(std::string* err){
  ObjectId id=primary(); const Object* o=w_.find(id); if(!(o&&o->water&&o->water->shape==1)){ if(err)*err="select a river first"; return false; }
  std::string p=o->water->path; size_t c1=p.rfind(','); if(c1==std::string::npos){ if(err)*err="the river has no points"; return false; } size_t c0=p.rfind(',',c1>0?c1-1:0);
  p=c0==std::string::npos||c0>=c1?std::string():p.substr(0,c0); std::string e; return setProperty(id,"Water","path",Json(p),&e)||(err&&(*err=e,false)); }
bool Editor::fillBasin(float depth,std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; }; terrain::TerrainSystem& ts=terrainSystem();
  const float cx=camera.target.x, cz=camera.target.z; float g0; if(!ts.sampleAny(cx,cz,g0)) return fail("point the view at the terrain first (no terrain under the view centre)");
  depth=std::max(.2f,std::min(60.f,depth)); const float L=g0+depth; const float step=2.f; const int R=200; const int W=2*R+1;    // 800 m x 800 m search window
  std::vector<uint8_t> seen((size_t)W*W,0); std::vector<int> q; q.push_back(R*W+R); seen[(size_t)R*W+R]=1; int minI=R,maxI=R,minJ=R,maxJ=R; size_t head=0; bool open=false;
  while(head<q.size()){ int k=q[head++]; int j=k/W,i=k%W; minI=std::min(minI,i); maxI=std::max(maxI,i); minJ=std::min(minJ,j); maxJ=std::max(maxJ,j); if(i==0||j==0||i==W-1||j==W-1){ open=true; break; }
    static const int D[4][2]={{1,0},{-1,0},{0,1},{0,-1}}; for(auto& d:D){ int ni=i+d[0], nj=j+d[1]; size_t nk=(size_t)nj*W+ni; if(seen[nk]) continue; float gy; if(!ts.sampleAny(cx+(ni-R)*step,cz+(nj-R)*step,gy)){ open=true; break; } if(gy>=L) continue; seen[nk]=1; q.push_back((int)nk); } if(open) break; }
  if(open) return fail("the basin overflows (it is open on a side): use a smaller depth");
  const float x0=cx+(minI-R)*step-step*2, x1=cx+(maxI-R)*step+step*2, z0=cz+(minJ-R)*step-step*2, z1=cz+(maxJ-R)*step+step*2;
  beginGroup("Fill basin"); ObjectId n=createEmpty("Lake"); if(!n){ endGroup(); return fail("could not create the lake object"); } Transform tr; tr.position={(x0+x1)*.5f,L,(z0+z1)*.5f}; w_.setLocal(n,tr); select(n);
  std::string e; bool ok=waterPreset(n,"lake",&e); ok=ok&&setProperty(n,"Water","sizeX",Json(x1-x0),&e)&&setProperty(n,"Water","sizeZ",Json(z1-z0),&e)&&setProperty(n,"Water","gridCells",Json(24),&e); endGroup();
  if(!ok) return fail(e.empty()?"could not set up the lake":e); return true; }
bool Editor::addWater(ObjectId id,std::string* err){ if(w_.find(id)&&!w_.hasComponent(id,"Water")){ id=waterTarget(id); if(!id){ if(err)*err="could not create the water object"; return false; } } if(!w_.find(id)){ id=createEmpty("Water"); if(!id){ if(err)*err="could not create the water object"; return false; } Transform tr; tr.position={camera.target.x,0.f,camera.target.z}; w_.setLocal(id,tr); select(id); } if(w_.hasComponent(id,"Water")){ if(err)*err="the object already has a Water component"; return false; } return addComponent(id,"Water",err); }
bool Editor::waterPreset(ObjectId id,const std::string& preset,std::string* err){
  if(w_.find(id)) id=waterTarget(id);                                  // a character / scenery selected: the water becomes its own object below everything
  if(!w_.find(id)){                                                    // nothing selected (new project, selection lost): create the water object where the camera looks
    id=createEmpty("Water"); if(!id){ if(err)*err="could not create the water object"; return false; }
    Transform tr; tr.position={camera.target.x,0.f,camera.target.z}; w_.setLocal(id,tr); select(id); }
  struct P{ const char* n; float sx,sz; int grid; float chop; float w[3][4]; float sh[3],dp[3]; float depth,shOp,dpOp,rough,foamW,foamA; float anim; } presets[4]={
    {"lake",120,120,48,.3f,{{.06f,10,0,1.2f},{.03f,6,50,1.f},{.015f,3.5f,-40,.8f}},{.10f,.48f,.50f},{.02f,.15f,.25f},5,.25f,.9f,.05f,1.2f,.8f,150},
    {"sea",400,400,96,.8f,{{.6f,40,0,3.5f},{.3f,22,35,2.8f},{.12f,9,-30,2.f}},{.08f,.42f,.55f},{.01f,.08f,.2f},20,.35f,.97f,.04f,2.f,.9f,300},
    {"pool",12,12,24,.05f,{{.01f,2,0,.8f},{.004f,1.2f,60,.6f},{0,1,0,0}},{.2f,.78f,.88f},{.05f,.45f,.65f},2,.2f,.6f,.03f,.3f,0.f,60},
    {"pond",30,30,32,.15f,{{.02f,4,0,.8f},{.01f,2.5f,60,.6f},{0,1,0,0}},{.16f,.36f,.26f},{.03f,.12f,.1f},2.5f,.4f,.92f,.08f,.9f,.6f,80}};
  const P* p=nullptr; for(const P& x:presets) if(preset==x.n) p=&x; if(!p){ if(err)*err="unknown preset '"+preset+"' (lake, sea, pool, pond)"; return false; }
  beginGroup("Water "+preset); bool ok=true; if(!w_.hasComponent(id,"Water")) ok=addComponent(id,"Water",err);
  auto col=[](const float* c){ Json a=Json::array(); for(int i=0;i<3;i++) a.push(Json(c[i])); return a; };
  auto set=[&](const char* k,const Json& v){ if(ok) ok=setProperty(id,"Water",k,v,err); };
  set("sizeX",Json(p->sx)); set("sizeZ",Json(p->sz)); set("gridCells",Json(p->grid)); set("choppiness",Json(p->chop));
  static const char* K[3][4]={{"wave1Amplitude","wave1Wavelength","wave1Direction","wave1Speed"},{"wave2Amplitude","wave2Wavelength","wave2Direction","wave2Speed"},{"wave3Amplitude","wave3Wavelength","wave3Direction","wave3Speed"}};
  for(int i=0;i<3;i++) for(int k=0;k<4;k++) set(K[i][k],Json(p->w[i][k]));
  set("shallowColor",col(p->sh)); set("deepColor",col(p->dp)); set("depthFade",Json(p->depth)); set("shallowOpacity",Json(p->shOp)); set("deepOpacity",Json(p->dpOp)); set("roughness",Json(p->rough));
  set("foamWidth",Json(p->foamW)); set("foamAmount",Json(p->foamA)); set("animate",Json(p->anim>0.f)); set("animDistance",Json(p->anim>0.f?p->anim:60.f));
  endGroup(); return ok; }
bool Editor::addEnvironment(ObjectId id,std::string* err){
  if(!w_.find(id)){ if(err)*err="no such object"; return false; }
  for(ObjectId o:w_.allIds()){ const Object* p=w_.find(o); if(p&&p->environment){ if(err)*err="the scene already has an Environment ("+p->name+"): only one is used"; return false; } }
  return addComponent(id,"Environment",err); }
bool Editor::addBuoyancy(ObjectId id,std::string* err){
  Object* o=w_.find(id); if(!o){ if(err)*err="no such object"; return false; } if(o->buoyancy){ if(err)*err="the object already has a Buoyancy component"; return false; }
  if(!o->rigidbody||!o->collider){ if(err)*err="Buoyancy needs a Rigidbody and a Collider on the same object"; return false; }
  const Vec3 sz=o->collider->shape==ColliderShape::Sphere?Vec3{o->collider->radius*2,o->collider->radius*2,o->collider->radius*2}:(o->collider->shape==ColliderShape::Capsule?Vec3{o->collider->radius*2,o->collider->height,o->collider->radius*2}:o->collider->size);
  beginGroup("Add Buoyancy"); bool ok=addComponent(id,"Buoyancy",err)&&setProperty(id,"Buoyancy","sizeX",Json(std::max(.05f,sz.x)),err)&&setProperty(id,"Buoyancy","sizeY",Json(std::max(.05f,sz.y)),err)&&setProperty(id,"Buoyancy","sizeZ",Json(std::max(.05f,sz.z)),err); endGroup(); return ok; }
Json Editor::environmentJson(){
  Json j=Json::object(); j.set("playing",playing_); j.set("preview",envPreview_); if(!env_) return j; const auto& s=env_->stats(); Json st=Json::object(); st.set("active",s.active); st.set("timeOfDay",s.timeOfDay); st.set("daylight",(double)s.daylight); st.set("cloud",(double)s.cloud); st.set("rain",(double)s.rain); st.set("snow",(double)s.snow); st.set("fogDensity",(double)s.fogDensity); st.set("wind",(double)s.windStrength); st.set("flash",(double)s.flash); st.set("precipParticles",(uint64_t)s.precipAlive); st.set("strikes",(uint64_t)s.strikes); st.set("thunders",(uint64_t)s.thunders); st.set("updateMs",s.updateMs);
  j.set("stats",st); j.set("object",(uint64_t)env_->activeObject()); j.set("weather",std::string(env_->activeObject()? environment::toString(env_->weather()):"")); Json is=Json::array(); for(auto& x:env_->issues()) is.push(x); j.set("issues",is); return j; }
void Editor::setGovernorEnabled(bool on){
  if(on==govOn_) return; govOn_=on; GovernorConfig c=gov_.config(); c.enabled=on; gov_.setConfig(c);
  if(on){ govBase_=w_.renderer().settings; gov_.reset(); }                   // the settings at this moment are what level 0 means
  else { gov_.apply(govBase_,w_.renderer().settings); QualityTargets t; t.particles=particles_.get(); t.terrain=terrain_.get(); t.vegetation=veg_.get(); t.water=water_.get(); t.environment=env_.get(); applyQualityPlan(QualityPlan::forLevel(0),t); }
  w_.touch(); }
void Editor::updateGovernor(float dt){
  { const float ms=dt*1000.f; if(std::isfinite(ms)&&ms>=0.f&&ms<60000.f){ if(frameHist_.size()>=120){ frameHist_.erase(frameHist_.begin()); gpuHist_.erase(gpuHist_.begin()); } frameHist_.push_back(ms); gpuHist_.push_back(std::isfinite(gpuMs_)&&gpuMs_>=0.f?gpuMs_:0.f); } }
  if(profiling_){ frameStats_.push(dt*1000.0); Profiler::instance().endFrame(); }                       // Stage 10: frame statistics + CPU zones (editor frame time = dt of the frame loop)
  if(!govOn_) return; govIn_.frameMs=dt*1000.f; govIn_.gpuMs=gpuMs_; gov_.update(govIn_); gov_.apply(govBase_,w_.renderer().settings);
  QualityTargets t; t.particles=particles_.get(); t.terrain=terrain_.get(); t.vegetation=veg_.get(); t.water=water_.get(); t.environment=env_.get(); applyQualityPlan(gov_.activePlan(),t); }
Json Editor::historyJson()const{ Json a=Json::array(); for(float v:frameHist_) a.push((double)v); return a; }
static Json gpuHistoryJson(const std::vector<float>& h){ Json a=Json::array(); for(float v:h) a.push((double)v); return a; }
Json Editor::profilerJson(){ Json j=Json::object(); j.set("history",historyJson()); j.set("gpuHistory",gpuHistoryJson(gpuHist_)); j.set("gpuMs",(double)gpuMs_); j.set("enabled",profiling_); j.set("frames",frameStats_.toJson()); j.set("zones",Profiler::instance().toJson()); return j; }
void Editor::setProfiling(bool on){ profiling_=on; Profiler::instance().setEnabled(on); if(!on){ frameStats_.reset(); Profiler::instance().reset(); } }
Json Editor::performanceJson(){
  const auto& s=gov_.state(); const auto& c=gov_.config(); Json j=Json::object(); j.set("history",historyJson()); j.set("gpuHistory",gpuHistoryJson(gpuHist_)); j.set("gpuMs",(double)gpuMs_); j.set("enabled",govOn_); j.set("level",s.level); j.set("targetFps",s.targetFps); j.set("fpsCap",s.fpsCap); j.set("budgetMs",(double)s.budgetMs); j.set("avgMs",(double)s.avgMs); j.set("changes",(uint64_t)s.changes); j.set("fpsChanges",(uint64_t)s.fpsChanges);
  j.set("thermal",std::string(toString(govIn_.thermal))); j.set("lowPower",govIn_.lowPower); j.set("throttledByThermal",s.throttledByThermal); j.set("throttledByPower",s.throttledByPower); j.set("maxFps",c.maxFps); j.set("preferredFps",c.preferredFps); j.set("minLevel",c.minLevel); j.set("maxLevel",c.maxLevel); j.set("profile",std::string(toString(c.profile))); j.set("lodBias",(double)gov_.activePlan().lodBias); j.set("renderScale",(double)gov_.activePlan().renderScaleMax); return j; }
Json Editor::vegetationJson(){
  Json j=Json::object(); j.set("playing",playing_); if(!veg_) return j; const auto& s=veg_->stats(); Json st=Json::object(); st.set("layers",(uint64_t)s.layers); st.set("instances",(uint64_t)s.instances); st.set("active",(uint64_t)s.active); st.set("slots",(uint64_t)s.slots); st.set("drawables",(uint64_t)s.drawables); st.set("windAnimated",(uint64_t)s.windAnimated); st.set("refused",(uint64_t)s.refused); st.set("rescatters",(uint64_t)s.rescatters); st.set("scatterMs",s.scatterMs); st.set("updateMs",s.updateMs); j.set("stats",st);
  Json w=Json::object(); w.set("enabled",veg_->settings.enabled); w.set("direction",veg_->settings.windDirection); w.set("strength",veg_->settings.windStrength); w.set("speed",veg_->settings.windSpeed); w.set("distance",veg_->settings.windDistance); j.set("wind",w);
  Json is=Json::array(); for(auto& x:veg_->issues()) is.push(x); j.set("issues",is); return j; }
Json Editor::waterJson(){
  Json j=Json::object(); j.set("playing",playing_); if(!water_) return j; const auto& s=water_->stats(); Json st=Json::object(); st.set("bodies",(uint64_t)s.bodies); st.set("animated",(uint64_t)s.animated); st.set("frozen",(uint64_t)s.frozen); st.set("vertices",(uint64_t)s.vertices); st.set("bakes",(uint64_t)s.bakes); st.set("updateMs",s.updateMs); j.set("stats",st);
  Json is=Json::array(); for(auto& x:water_->issues()) is.push(x); j.set("issues",is); return j; }
}
namespace nx::editor {
// Stage 9.5: switches of the advanced rendering features. Runtime-only (not saved in the scene): volumetric fog is a renderer setting, the rest live in the nature systems.
Json Editor::renderFeaturesJson(){
  const RenderSettings& s=w_.renderer().settings; Json j=Json::object(); j.set("splatShader",terrainSystem().splatShader); j.set("impostors",vegetationSystem().settings.impostors); j.set("gpuWind",vegetationSystem().settings.gpuWind);
  j.set("waterReflections",waterSystem().reflections); j.set("waterRefraction",waterSystem().refraction); j.set("volumetricFog",s.volFog.enabled); j.set("volumetricDensity",(double)s.volFog.density); j.set("volumetricSteps",(int)s.volFog.steps);
  j.set("planarReflectionActive",s.water.planarReflection); j.set("refractionActive",s.water.refraction); return j; }
bool Editor::configureRenderFeatures(const Json& a,std::string* err){
  auto B=[&](const char* k,bool& o){ if(a[k].isBool()) o=a[k].asBool(); };
  for(const char* k:{"volumetricDensity","volumetricSteps"}) if(a[k].isNumber()&&!std::isfinite(a[k].asNumber())){ if(err) *err=std::string(k)+" must be finite"; return false; }
  B("splatShader",terrainSystem().splatShader); B("impostors",vegetationSystem().settings.impostors); B("gpuWind",vegetationSystem().settings.gpuWind);
  B("waterReflections",waterSystem().reflections); B("waterRefraction",waterSystem().refraction);
  RenderSettings& s=w_.renderer().settings; B("volumetricFog",s.volFog.enabled);
  if(a["volumetricDensity"].isNumber()) s.volFog.density=std::max(0.f,std::min(2.f,(float)a["volumetricDensity"].asNumber()));
  if(a["volumetricSteps"].isNumber()) s.volFog.steps=(uint32_t)std::max(4,std::min(64,a["volumetricSteps"].asInt()));
  w_.touch(); return true; }

// Stage 10.2: visibility / LOD / memory / AA / dynamic resolution switches and a live read-out. Runtime-only like the other render switches.
Json Editor::optimizationJson(){
  Renderer& r=w_.renderer(); const RenderSettings& s=r.settings; const RenderStats& st=r.stats(); Json j=Json::object();
  Json v=Json::object(); v.set("bvh",s.visibility.bvh); v.set("bvhMinDrawables",(uint64_t)s.visibility.bvhMinDrawables); v.set("occlusion",s.visibility.occlusion); v.set("smallObjectPixels",(double)s.visibility.smallObjectPixels); v.set("bvhNodes",(uint64_t)st.bvhNodes); v.set("bvhVisited",(uint64_t)st.bvhVisited); v.set("occluders",(uint64_t)st.occluders); v.set("occluded",(uint64_t)st.occluded); v.set("smallCulled",(uint64_t)st.smallCulled); j.set("visibility",v);
  Json l=Json::object(); l.set("enabled",s.lod.enabled); l.set("bias",(double)s.lod.bias); l.set("useScreenSize",s.lod.useScreenSize); l.set("crossFade",s.lod.crossFade); l.set("fadeSeconds",(double)s.lod.fadeSeconds); l.set("shadowLodOffset",(uint64_t)s.lod.shadowLodOffset); l.set("switches",(uint64_t)st.lodSwitches); l.set("fading",(uint64_t)st.lodFading); l.set("culled",(uint64_t)st.lodCulled); l.set("triangles",(uint64_t)st.triangles); j.set("lod",l);
  Json m=Json::object(); m.set("streaming",s.memory.streaming); m.set("compression",s.memory.compression); m.set("streamMaxMBPerFrame",(uint64_t)s.memory.streamMaxMBPerFrame); m.set("textureBytes",(uint64_t)st.textureBytes); m.set("meshBytes",(uint64_t)st.meshBytes); m.set("textureSavedBytes",(uint64_t)st.textureSavedBytes); m.set("pressure",(uint64_t)st.memoryPressure); { Json bj; if(Json::parse(r.memory().toJson(),bj)) m.set("budget",bj); } j.set("memory",m);
  Json a=Json::object(); a.set("antiAliasing",std::string(s.antiAliasing==AntiAliasing::FXAA?"fxaa":"none")); a.set("quality",std::string(s.aaQuality==AaQuality::Low?"low":s.aaQuality==AaQuality::High?"high":"medium")); a.set("renderScale",(double)s.renderScale); a.set("dynamicResolution",s.dynamicResolution.enabled); a.set("dynMinScale",(double)s.dynamicResolution.minScale); a.set("dynTargetMs",(double)s.dynamicResolution.targetFrameMs); j.set("aa",a);
  return j; }
bool Editor::configureOptimization(const Json& a,std::string* err){
  for(const char* k:{"lodBias","fadeSeconds","renderScale","dynMinScale","dynTargetMs","smallObjectPixels","streamMaxMBPerFrame"}) if(a[k].isNumber()&&!std::isfinite(a[k].asNumber())){ if(err) *err=std::string(k)+" must be finite"; return false; }
  RenderSettings& s=w_.renderer().settings;
  auto B=[&](const char* k,bool& o){ if(a[k].isBool()) o=a[k].asBool(); };
  auto F=[&](const char* k,float& o,float lo,float hi){ if(a[k].isNumber()) o=std::max(lo,std::min(hi,(float)a[k].asNumber())); };
  B("bvh",s.visibility.bvh); B("occlusion",s.visibility.occlusion); F("smallObjectPixels",s.visibility.smallObjectPixels,0.f,64.f);
  B("lod",s.lod.enabled); F("lodBias",s.lod.bias,.1f,4.f); B("lodScreenSize",s.lod.useScreenSize); B("crossFade",s.lod.crossFade); F("fadeSeconds",s.lod.fadeSeconds,0.f,2.f);
  B("streaming",s.memory.streaming); B("compression",s.memory.compression); if(a["streamMaxMBPerFrame"].isNumber()) s.memory.streamMaxMBPerFrame=(uint32_t)std::max(1,std::min(64,a["streamMaxMBPerFrame"].asInt()));
  if(a["antiAliasing"].isString()){ const std::string v=a["antiAliasing"].asString(); if(v=="none") s.antiAliasing=AntiAliasing::None; else if(v=="fxaa") s.antiAliasing=AntiAliasing::FXAA; else { if(err) *err="antiAliasing must be none or fxaa (MSAA/TAA are not implemented)"; return false; } }
  if(a["aaQuality"].isString()){ const std::string v=a["aaQuality"].asString(); if(v=="low") s.aaQuality=AaQuality::Low; else if(v=="medium") s.aaQuality=AaQuality::Medium; else if(v=="high") s.aaQuality=AaQuality::High; else { if(err) *err="aaQuality must be low, medium or high"; return false; } }
  F("renderScale",s.renderScale,.25f,1.f); B("dynamicResolution",s.dynamicResolution.enabled); F("dynMinScale",s.dynamicResolution.minScale,.25f,1.f); F("dynTargetMs",s.dynamicResolution.targetFrameMs,4.f,66.f);
  if(govOn_) govBase_=s;                                                                // an explicit user change redefines what level 0 means
  w_.touch(); return true; }
}
