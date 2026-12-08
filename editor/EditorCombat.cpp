// Ghoul Ward combat (own design): melee attack in front of the hero, hostile "Enemigo ..." objects that chase and hit back, "Civil ..." objects that flee,
// corpses a ghoul can eat to refill hunger. Foes are found by object name when Play starts, so scene objects are all that has to be saved.
#include "Editor.h"
#include "PlayerRig.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include "../engine/animation/Controller.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
namespace nx::editor {
static Json cfail(const std::string& m){ Json j=Json::object(); j.set("ok",false); j.set("error",m); return j; }
static Json cok(){ Json j=Json::object(); j.set("ok",true); return j; }
static const float kAggro=14.f, kReach=1.9f, kChase=3.2f, kFlee=2.4f, kFoeHit=8.f, kFoeCd=1.6f, kMelee=2.4f, kBase=12.f;

ObjectId Editor::spawnFoe(bool civilian,const Vec3& pos,std::string* err){
  ObjectId prevPlayer=0; for(ObjectId pid:w_.allIds()){ const Object* po=w_.find(pid); if(po&&po->player.has_value()){ prevPlayer=pid; break; } }   // importing a character makes it the player: give it back to the hero
  std::string e; ObjectId id=importBundledCharacter(civilian?((foeCounter_%2)?"Block_Civil.glb":"Block_Civil2.glb"):"Block_CCG.glb",&e); if(!id){ if(err)*err=e; return 0; }
  rename(id,(civilian?"Civil ":"Enemigo Investigador ")+std::to_string(++foeCounter_)); Transform t; t.position=pos; w_.setLocal(id,t); if(prevPlayer) setPlayer(prevPlayer); return id; }

static Vec3 fwd(float h){ return {-std::sin(h),0.f,-std::cos(h)}; }

// ---- weapons ---------------------------------------------------------------------------------------------------------------------------------
struct WeaponDef { const char* id; const char* name; const char* faction; const char* fx; float baseReach, halfArcDeg, dmg, cd; int maxTargets; int ammo; bool guard; const char* info; long long price; };
static const WeaponDef kWeapons[]={
  {"latigo","Rinkaku","ghoul","whip",4.5f,40.f,10.f,.70f,3,-1,false,"kagune de tentáculos: alcance medio, golpea hasta 3",0},
  {"garras","Bikaku","ghoul","claws",2.2f,80.f,7.f,.30f,2,-1,false,"kagune de cola: barridas rápidas, cuerpo a cuerpo",0},
  {"escudo","Koukaku","ghoul","shield",1.8f,90.f,6.f,1.0f,1,-1,true,"kagune de coraza: cada golpe te cubre 1,5 s (-70% daño)",0},
  {"puas","Ukaku","ghoul","spikes",12.f,8.f,14.f,1.10f,1,-1,false,"kagune de esquirlas: disparo a distancia",0},
  {"sable","Quinque Sable Curvo","investigator","blade",2.8f,60.f,12.f,.50f,2,-1,false,"Quinque inicial: sable curvo equilibrado",0},
  {"reaper","Quinque Reaper","investigator","blade",3.4f,100.f,18.f,.90f,4,-1,false,"guadaña: golpea en arco amplio, hasta 4 enemigos",300000000LL},
  {"boneblade","Quinque Bone Blade","investigator","blade",3.0f,70.f,16.f,.55f,3,-1,false,"espada ornamentada: rápida y fuerte",500000000LL},
  {"lanza","Quinque Lance","investigator","lance",4.5f,20.f,15.f,.80f,3,-1,false,"lanza: largo alcance, golpe estrecho",450000000LL},
  {"hoja","Quinque Hoja","investigator","blade",2.6f,60.f,11.f,.50f,2,-1,false,"espada equilibrada (provisoria)",0},
  {"pistola","Quinque Pistola","investigator","tracer",18.f,5.f,8.f,.35f,1,12,false,"12 balas, recarga 1,5 s (provisoria)",0},
  {"martillo","Quinque Martillo","investigator","hammer",2.4f,70.f,20.f,1.30f,3,-1,false,"lento, golpea hasta 3 (provisoria)",0}};
static const WeaponDef* defOf(const std::string& id){ for(const WeaponDef& w:kWeapons) if(id==w.id) return &w; return nullptr; }
static const WeaponDef* firstOf(const std::string& f){ for(const WeaponDef& w:kWeapons) if(f==w.faction) return &w; return nullptr; }
static const WeaponDef* current(const Editor::HudStats& h){ const WeaponDef* w=defOf(h.weapon); if(w&&h.faction==w->faction) return w; return firstOf(h.faction); }
std::string Editor::weaponsLabel()const{ const WeaponDef* w=current(hud_); return w?w->name:"-"; }
int Editor::weaponStage()const{ return hud_.form<=1?1:2; }
static const float kStageDmg[3]={1.f,1.35f,1.8f}, kStageReach[3]={1.f,1.1f,1.25f};

bool Editor::weaponOwned(const std::string& id)const{ const WeaponDef* w=defOf(id); if(!w) return false; return w->price<=0||hud_.owned.count(id)>0; }
Json Editor::shopBuy(const std::string& id){
  const WeaponDef* w=defOf(id); if(!w) return cfail("unknown weapon '"+id+"'"); if(hud_.faction!=w->faction) return cfail(std::string("that weapon belongs to the ")+w->faction+" side"); if(weaponOwned(id)) return cfail("you already own it");
  if(hud_.yen<(double)w->price) return cfail("needs "+std::to_string(w->price)+" yen (you have "+std::to_string((long long)hud_.yen)+")"); hud_.yen-=(double)w->price; hud_.owned[id]=1; Json j=cok(); j.set("bought",id); j.set("yen",(uint64_t)hud_.yen); return j; }
Json Editor::weaponEquip(){
  hud_.drawn=!hud_.drawn; if(hud_.faction=="ghoul"){ drawT_=0.f; auraT_=0.f; } if(hud_.faction=="investigator"){ if(hud_.drawn){ drawT_=.45f; auraT_=.9f; } else { drawT_=0.f; auraT_=.6f; } } else { drawT_=auraT_=0.f; }   // the aura plays first, then the Quinque appears in the hand
  Json j=cok(); j.set("drawn",hud_.drawn); return j; }
Json Editor::weaponSet(const std::string& id){
  const WeaponDef* w=defOf(id); if(!w) return cfail("unknown weapon '"+id+"'"); if(hud_.faction!=w->faction) return cfail(std::string("that weapon belongs to the ")+w->faction+" side"); if(!weaponOwned(id)) return cfail("buy it first ("+std::to_string(w->price)+" yen)");
  if(hud_.weapon!=id){ hud_.weapon=id; hud_.form=1; hud_.ammo=w->ammo; if(hud_.faction=="ghoul") hud_.essence=0.f; }   // changing kagune rebuilds the essence from zero
  Json j=cok(); j.set("weapon",id); return j; }
Json Editor::kenSet(int stage){
  if(stage<1||stage>2) return cfail("stage must be 1 (Ken1) or 2 (Ken2)"); const WeaponDef* w=current(hud_); if(!w) return cfail("no weapon"); int& mask=hud_.unlocked[w->id]; mask|=2; const int bit=1<<stage;   // Ken1 is the base form: always unlocked
  bool fresh=false;
  if(!(mask&bit)){ const int cost=kenCost(stage); if(hud_.rc<cost) return cfail("needs "+std::to_string(cost)+" RC (you have "+std::to_string(hud_.rc)+")"); hud_.rc-=cost; mask|=bit; fresh=true; hud_.form=stage; }
  else hud_.form=stage;                                                                      // already unlocked: switch to it, free
  Json j=cok(); j.set("form",hud_.form); j.set("unlocked",fresh); j.set("rc",hud_.rc); return j; }
Json Editor::weaponNext(){
  const WeaponDef* c=current(hud_); bool take=false; const WeaponDef* pick=nullptr; for(int pass=0;pass<2&&!pick;pass++) for(const WeaponDef& w:kWeapons){ if(hud_.faction!=w.faction||!weaponOwned(w.id)) continue; if(pass==0){ if(take){ pick=&w; break; } if(&w==c) take=true; } else { pick=&w; break; } }
  return pick?weaponSet(pick->id):cfail("no weapons"); }
Json Editor::weaponsJson(){
  Json j=Json::object(); Json a=Json::array(); const int st=weaponStage(); const WeaponDef* c=current(hud_);
  for(const WeaponDef& w:kWeapons){ Json o=Json::object(); o.set("id",w.id); o.set("name",w.name); o.set("faction",w.faction); o.set("selected",&w==c); o.set("damage",w.dmg*kStageDmg[st-1]); o.set("reach",w.baseReach*kStageReach[st-1]); o.set("cooldown",w.cd); o.set("info",w.info); o.set("price",(int64_t)w.price); o.set("owned",weaponOwned(w.id)); a.push(o); }
  j.set("weapons",a); j.set("stage",st); j.set("stageRule","Ken1 es el kagune base (gratis); Ken2 cuesta 30000 RC"); j.set("rc",hud_.rc); { const auto it=hud_.unlocked.find(c?c->id:""); const int m=it==hud_.unlocked.end()?0:it->second; j.set("ken1",true); j.set("ken2",(m&4)!=0); } j.set("current",c?c->id:""); return j; }

bool Editor::addFxModels(std::string* err){
  auto fail=[&](const std::string& m){ if(err)*err=m; return false; };
  if(project_.root().empty()) return fail("open a project first"); if(bundledAssetsRoot.empty()) return fail("no bundled effects on this device");
  namespace fs=std::filesystem; std::error_code ec; fs::create_directories(project_.abs("Assets/Models/Fx"),ec);
  for(const char* k:{"whip","claws","spikes","shield","blade","lance","tracer","hammer","ken1","ken2","aura"}){
    const std::string file=std::string("fx_")+k+".glb", src=bundledAssetsRoot+"/models/fx/"+file; if(!fs::is_regular_file(src,ec)) return fail("bundled effect not found: "+file);
    const std::string rel="Assets/Models/Fx/"+file; if(!fs::is_regular_file(project_.abs(rel),ec)){ fs::copy_file(src,project_.abs(rel),fs::copy_options::overwrite_existing,ec); if(ec) return fail("could not copy "+file); }
    ObjectId n=addModel(rel,0); if(!n) return fail("could not add effect "+file); rename(n,std::string("FX ")+k); if(Object* o=w_.find(n)) o->visible=false;
    if(std::string(k)=="ken1"||std::string(k)=="ken2"){                                   // skinned kagune: a looping Sway clip drives the tentacle bones
      const std::string ctl="Assets/Models/Fx/Kagune.nxcontroller";
      if(!fs::is_regular_file(project_.abs(ctl),ec)){ anim::AnimationController c; c.name="Kagune"; anim::Layer& L=c.addLayer("Base"); anim::State st; st.name="Sway"; st.motion.clip="Sway"; st.loop=anim::StateLoop::Loop; L.addState(st); L.defaultState=0; std::string e; c.save(project_.abs(ctl),&e); }
      w_.addComponent(n,"Animator"); w_.setProperty(n,"Animator","controller",Json(ctl)); } }
  { const std::string src=bundledAssetsRoot+"/models/Maletin.glb"; if(!fs::is_regular_file(src,ec)) return fail("bundled briefcase not found");
    fs::create_directories(project_.abs("Assets/Models/Weapons"),ec); const std::string rel="Assets/Models/Weapons/Maletin.glb"; if(!fs::is_regular_file(project_.abs(rel),ec)){ fs::copy_file(src,project_.abs(rel),fs::copy_options::overwrite_existing,ec); if(ec) return fail("could not copy the briefcase"); }
    ObjectId n=addModel(rel,0); if(!n) return fail("could not add the briefcase"); rename(n,"Maletin"); if(Object* o=w_.find(n)) o->visible=false; }
  for(const char* k:{"sable","reaper","boneblade","lanza"}){                                      // Quinque models, held in the right hand
    const std::string kk=k, file=std::string(kk=="sable"?"Quinque_Sable":kk=="reaper"?"Quinque_Reaper":kk=="boneblade"?"Quinque_BoneBlade":"Quinque_Lanza")+".glb", src=bundledAssetsRoot+"/models/"+file; if(!fs::is_regular_file(src,ec)) return fail("bundled weapon model not found: "+file);
    fs::create_directories(project_.abs("Assets/Models/Weapons"),ec); const std::string rel="Assets/Models/Weapons/"+file; if(!fs::is_regular_file(project_.abs(rel),ec)){ fs::copy_file(src,project_.abs(rel),fs::copy_options::overwrite_existing,ec); if(ec) return fail("could not copy "+file); }
    ObjectId n=addModel(rel,0); if(!n) return fail("could not add the weapon model "+file); rename(n,std::string("Arma ")+k); if(Object* o=w_.find(n)) o->visible=false; }
  return true; }
static void showFx(Editor& ed,World& w,std::map<std::string,ObjectId>& ids,ObjectId& shown,float& t,const char* key,const Vec3& at,float heading,float scale,float secs){
  auto it=ids.find(key); if(it==ids.end()) return; if(shown&&shown!=it->second){ if(Object* o=w.find(shown)) o->visible=false; }
  Object* o=w.find(it->second); if(!o) return; o->visible=true; Transform tr; tr.position={at.x,at.y+1.0f,at.z}; tr.rotation=Quat::fromAxisAngle({0,1,0},heading); tr.scale={scale,scale,scale}; w.setLocal(it->second,tr); w.touch(); shown=it->second; t=secs; (void)ed; }

void Editor::combatStart(){
  foes_.clear(); attackCd_=0.f; guardT_=dodgeT_=0.f; guardHeld_=false; kagBall_=0.f; for(float& c:abCd_) c=0.f; fxT_=0.f; fxShown_=0; fxIds_.clear(); armIds_.clear(); caseId_=0; drawT_=auraT_=0.f;
  for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(!o||!o->model) continue; if(o->name.rfind("FX ",0)==0){ fxIds_[o->name.substr(3)]=id; continue; } if(o->name.rfind("Arma ",0)==0){ armIds_[o->name.substr(5)]=id; continue; } if(o->name=="Maletin"){ caseId_=id; continue; }
    const bool civ=o->name.rfind("Civil",0)==0, foe=o->name.rfind("Enemigo",0)==0; if(!civ&&!foe) continue;
    Foe f; f.id=id; f.civilian=civ; f.hpMax=f.hp=civ?25.f:40.f; foes_.push_back(f); }
  if(const WeaponDef* w=current(hud_)){ hud_.weapon=w->id; hud_.ammo=w->ammo; } }

Json Editor::combatGuard(bool down){ Json j=Json::object();
  if(!rig_||!playing_){ guardHeld_=false; j.set("ok",false); return j; }
  if(down&&!guardHeld_&&hud_.stamina>5.f){ guardHeld_=true; const Vec3 p=rig_->feet(); if(hud_.faction=="ghoul"&&hud_.drawn){ kagFlareT_=0.f; showFx(*this,w_,fxIds_,fxShown_,fxT_,"shield",strikeOrigin("shield",p,rig_->heading()),rig_->heading(),1.2f,.35f); } }
  if(!down) guardHeld_=false;
  j.set("ok",true); j.set("guarding",guardHeld_); return j; }
Vec3 Editor::strikeOrigin(const std::string& fx,const Vec3& feet,float heading){
  if(hud_.faction!="ghoul"||kagT_<.5f||(fx!="whip"&&fx!="claws"&&fx!="spikes"&&fx!="shield")) return feet;
  const Quat rq=Quat::fromAxisAngle({0,1,0},heading); const Vec3 off=fx=="whip"?Vec3{.30f,.45f,0.f}:fx=="spikes"?Vec3{.0f,.5f,0.f}:fx=="shield"?Vec3{0.f,.2f,0.f}:Vec3{0.f,.1f,0.f};   // whip: over the right shoulder
  const Vec3 o=kagRoot_+rq.rotate(off); return Vec3{o.x,o.y-1.f,o.z}; }                                      // showFx adds 1 m of height
void Editor::kagFlare(){ if(hud_.faction!="ghoul") return; kagFlareT_=.5f;
  for(const char* k:{"ken1","ken2"}){ auto it=fxIds_.find(k); if(it==fxIds_.end()) continue; const Object* ko=w_.find(it->second); if(!ko||!ko->visible) continue; if(auto* an=animationSystem().animator(it->second)){ anim::PlayOptions po; po.fade=.08f; po.loop=anim::PlayLoop::Once; an->play("Flare",po); } } }
bool Editor::lineOfSight(const Vec3& a,const Vec3& b,ObjectId ia,ObjectId ib){
  if(!sim_) return true; const Vec3 d{b.x-a.x,0.f,b.z-a.z}; const float l=length(d); if(l<1e-3f) return true; const Vec3 u=d*(1.f/l);
  for(float hgt:{.5f,1.1f}){ float done=0.f;   // an ignored hit (the player, a foe, a civilian) must not hide the wall behind it: keep casting past it
    for(int guard=0;guard<8&&done<l;guard++){ phys::SceneRayHit hh; const float rem=l-done;
      if(!sim_->raycast(Ray{Vec3{a.x+u.x*done,a.y+hgt,a.z+u.z*done},u},rem,hh,0xFFFFFFFFu,ia)) break;
      if(hh.object==ib||hh.object==ia) break; if(hh.object==0) break;
      const Object* ho=w_.find(hh.object); const bool ignored=ho&&(ho->name.rfind("Enemigo",0)==0||ho->name.rfind("Civil",0)==0||ho->player.has_value()||(rig_&&hh.object==rig_->objectId()));
      if(!ignored) return false;
      done+=std::max(hh.distance,0.f)+.05f; } }
  return true; }

// one attack: hits up to maxTargets foes inside reach and the cone, nearest first. `burst` = special: all around, x3 damage, uses the whole essence gauge.
static Json strike(Editor& ed,std::vector<Editor::Foe>& foes,World& w,Editor::HudStats& h,const WeaponDef& wd,int stage,bool burst,const Vec3& p,float heading,float dmgMult,float* outDmg,bool* anyKilled,float arcOverride=-1.f,int maxOverride=0){
  const float reach=wd.baseReach*kStageReach[stage-1]*(burst?1.4f:1.f), cosA=std::cos((arcOverride>=0.f?arcOverride:wd.halfArcDeg)*kPi/180.f); const Vec3 fw=fwd(heading);
  std::vector<std::pair<float,Editor::Foe*>> cand; for(auto& f:foes){ if(f.dead) continue; const Vec3 q=w.worldTransform(f.id).position; Vec3 d{q.x-p.x,0.f,q.z-p.z}; const float l=length(d); if(l>reach||l<1e-4f) continue; if(!ed.lineOfSight(p,q,0,f.id)) continue; if(!burst&&dot(d*(1.f/l),fw)<cosA) continue; cand.push_back({l,&f}); }
  std::sort(cand.begin(),cand.end(),[](auto& a,auto& b){ return a.first<b.first; }); const int maxT=burst?6:(maxOverride>0?maxOverride:wd.maxTargets); int hits=0; float total=0.f;
  for(auto& c:cand){ if(hits>=maxT) break; Editor::Foe* f=c.second; const float dmg=wd.dmg*kStageDmg[stage-1]*dmgMult*(burst?3.f:1.f); f->hp-=dmg; total+=dmg; hits++;
    if(auto* an=ed.animationSystem().animator(f->id)) an->setTrigger("Hit");
    const Vec3 q=w.worldTransform(f->id).position; Vec3 d{q.x-p.x,0.f,q.z-p.z}; const float l=std::max(length(d),1e-3f); { const Vec3 kb=d*((burst?1.2f:.4f)/l); if(ed.lineOfSight(q,q+kb*1.3f,f->id,0)){ Transform t=w.local(f->id); t.position=t.position+kb; w.setLocal(f->id,t); } }
    if(!burst) h.essence=std::min(100.f,h.essence+4.f);
    if(f->hp<=0.f){ f->hp=0.f; f->dead=true; *anyKilled=true; if(auto* an=ed.animationSystem().animator(f->id)) an->setTrigger("Death");
      ed.hudAddExp(f->civilian?10.f:30.f); { static const int kYen[2]={6500,9000}; h.yen+=kYen[(unsigned)(h.kills*5+(int)f->id)%2]; } if(!f->civilian){ static const int kDrop[3]={500,800,1400}; h.rc+=kDrop[(unsigned)(h.kills*7+(int)f->id)%3]; } h.kills++; /* every NPC drops 6500 or 9000 yen; ghouls / investigators also drop RC */ if(f->civilian) h.rep-=2; else if(h.faction=="ghoul") h.rep+=1; } }
  Json j=cok(); j.set("hit",hits>0); j.set("hits",hits); *outDmg=total; return j; }

Json Editor::combatAttack(){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(attackCd_>0.f) return cfail("cooldown"); if(!hud_.drawn||drawT_>0.f) return cfail("equip your weapon first");
  const WeaponDef* wd=current(hud_); if(!wd) return cfail("no weapon"); if(hud_.weapon!=wd->id){ hud_.weapon=wd->id; hud_.ammo=wd->ammo; }
  if(wd->ammo>0){ if(hud_.ammo<=0){ hud_.ammo=wd->ammo; attackCd_=1.5f; return cfail("recargando"); } hud_.ammo--; }
  attackCd_=wd->cd; hud_.combatT=0.f; if(wd->guard) guardT_=1.5f; if(auto* an=animationSystem().animator(rig_->objectId())) an->setTrigger("Attack");
  const int st=weaponStage(); const Vec3 p=rig_->feet(); kagFlare(); showFx(*this,w_,fxIds_,fxShown_,fxT_,wd->fx,strikeOrigin(wd->fx,p,rig_->heading()),rig_->heading(),wd->baseReach>0?(wd->baseReach*kStageReach[st-1])/wd->baseReach:1.f,.25f);
  float dmg=0.f; bool killed=false; Json j=strike(*this,foes_,w_,hud_,*wd,st,false,p,rig_->heading(),hudDamageMult(),&dmg,&killed); j.set("damage",dmg); if(killed) j.set("killed",true); j.set("weapon",wd->id); return j; }

Json Editor::combatAbility(int slot){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(slot<1||slot>5) return cfail("ability slot 1..5"); if(abCd_[slot-1]>0.f) return cfail("cooldown"); if(!hud_.drawn||drawT_>0.f) return cfail("equip your weapon first");
  static const struct{ const char* name; float cd, stam; } kAb[]={{"fuerte",3.5f,20.f},{"barrida",5.f,25.f},{"furia",14.f,0.f},{"esquiva",2.5f,25.f},{"bloqueo",4.f,0.f}};
  if(hud_.stamina<kAb[slot-1].stam) return cfail("sin aguante"); const WeaponDef* wd=current(hud_); if(!wd) return cfail("no weapon");
  hud_.stamina-=kAb[slot-1].stam; abCd_[slot-1]=kAb[slot-1].cd; Json j=cok(); j.set("ability",kAb[slot-1].name); const int st=weaponStage(); const Vec3 p=rig_->feet(); float dmg=0.f; bool killed=false;
  if(slot==1||slot==2){ hud_.combatT=0.f; if(auto* an=animationSystem().animator(rig_->objectId())) an->setTrigger("Attack");
    kagFlare(); showFx(*this,w_,fxIds_,fxShown_,fxT_,wd->fx,strikeOrigin(wd->fx,p,rig_->heading()),rig_->heading(),slot==1?1.2f:1.5f,.3f);
    Json r=slot==1?strike(*this,foes_,w_,hud_,*wd,st,false,p,rig_->heading(),hudDamageMult()*2.2f,&dmg,&killed):strike(*this,foes_,w_,hud_,*wd,st,false,p,rig_->heading(),hudDamageMult()*1.3f,&dmg,&killed,180.f,6);
    j.set("hits",r["hits"].asInt()); j.set("damage",dmg); if(killed) j.set("killed",true); }
  else if(slot==3){ hud_.furyT=6.f; }
  else if(slot==4){ dodgeT_=.6f; }
  else { guardT_=2.f; }
  return j; }

Json Editor::combatSpecial(){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(hud_.essence<100.f) return cfail("the gauge must be full"); if(!hud_.drawn||drawT_>0.f) return cfail("equip your weapon first"); const WeaponDef* wd=current(hud_); if(!wd) return cfail("no weapon");
  const int st=weaponStage(); const Vec3 p=rig_->feet(); hud_.combatT=0.f; hud_.essence=0.f; attackCd_=.8f; if(auto* an=animationSystem().animator(rig_->objectId())) an->setTrigger("Attack");
  kagFlare(); showFx(*this,w_,fxIds_,fxShown_,fxT_,wd->fx,strikeOrigin(wd->fx,p,rig_->heading()),rig_->heading(),1.6f,.45f);
  float dmg=0.f; bool killed=false; Json j=strike(*this,foes_,w_,hud_,*wd,st,true,p,rig_->heading(),hudDamageMult(),&dmg,&killed); j.set("damage",dmg); j.set("special",true); if(killed) j.set("killed",true); return j; }

Json Editor::combatEat(){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(hud_.faction!="ghoul") return cfail("only ghouls eat");
  const Vec3 p=rig_->feet(); for(Foe& f:foes_){ if(!f.dead||f.eaten) continue; const Vec3 q=w_.worldTransform(f.id).position; const float dx=q.x-p.x, dz=q.z-p.z; if(dx*dx+dz*dz>2.5f*2.5f) continue;
    f.eaten=true; const float gain=f.civilian?45.f:35.f; hud_.hunger=std::min(100.f,hud_.hunger+gain); hud_.hp=std::min(hud_.hpMax,hud_.hp+gain*.2f); if(Object* o=w_.find(f.id)) o->visible=false; w_.touch();
    Json j=cok(); j.set("hunger",hud_.hunger); return j; }
  return cfail("no corpse within reach"); }

void Editor::combatTick(float dt){
  if(attackCd_>0.f) attackCd_-=dt; if(guardT_>0.f) guardT_-=dt; if(dodgeT_>0.f) dodgeT_-=dt; if(hud_.furyT>0.f) hud_.furyT-=dt; if(drawT_>0.f) drawT_-=dt; if(auraT_>0.f) auraT_-=dt; for(float& c:abCd_) if(c>0.f) c=std::max(0.f,c-dt); if(fxT_>0.f){ fxT_-=dt; if(fxT_<=0.f&&fxShown_){ if(Object* o=w_.find(fxShown_)) o->visible=false; w_.touch(); fxShown_=0; } } if(!rig_||!rig_->active()) return; rig_->setSpeedScale(hudSpeedMult());
  const Vec3 p=rig_->feet();
  if(kagFlareT_>0.f){ kagFlareT_-=dt; if(kagFlareT_<=0.f) for(const char* k:{"ken1","ken2"}){ auto it=fxIds_.find(k); if(it!=fxIds_.end()) if(auto* an=animationSystem().animator(it->second)) an->stopDirect(); } }
  if(guardHeld_){ hud_.stamina=std::max(0.f,hud_.stamina-6.f*dt); if(hud_.stamina<=0.f) guardHeld_=false; }   // holding the guard costs stamina
  if(hud_.faction=="ghoul"&&(guardT_>0.f||guardHeld_)) kagBall_=std::min(1.f,kagBall_+dt*8.f); else kagBall_=std::max(0.f,kagBall_-dt*4.f);   // guarding: the kagune bunches into a small bundle on the back
  if(hud_.faction=="ghoul"&&hud_.drawn) kagT_=std::min(1.f,kagT_+dt*3.f); else kagT_=std::max(0.f,kagT_-dt*4.f);   // the kagune grows out of the lower back / retracts into it
  for(const char* k:{"ken1","ken2"}){ auto it=fxIds_.find(k); if(it==fxIds_.end()) continue; Object* ko=w_.find(it->second); if(!ko) continue; const bool want=hud_.faction=="ghoul"&&hud_.form==(k[3]-'0')&&kagT_>0.001f;
    if(want){ Transform kt; const float hd=rig_->heading(); const Quat rq=Quat::fromAxisAngle({0,1,0},hd); Vec3 base{p.x,p.y+.95f,p.z}; Mat4 hm; Vec3 ht,hs; Quat hr;
      if(animationSystem().boneWorld(rig_->objectId(),"mixamorig:Hips",hm)&&decomposeTRS(hm,ht,hr,hs)) base=ht;                       /* plugged into the lower back: hips bone, pushed behind and slightly up */
      kt.position=base+rq.rotate({0.f,.10f,.17f}); kagRoot_=kt.position;   /* the kagune frame's +z is BEHIND the player (tentacles sweep back); it used to be -.16, i.e. 16 cm in FRONT of the hips, poking out of the belly */ kt.rotation=rq; { const float b=kagBall_*kagBall_*(3.f-2.f*kagBall_); const float sx=1.f+(.12f-1.f)*b, sy=1.f+(.15f-1.f)*b, sz=1.f+(.06f-1.f)*b; kt.scale={kagT_*sx,kagT_*sy,kagT_*sz}; }   /* bundle: about 0.23 m wide (body width), 0.4 m tall, 0.1 m deep behind the back: it neither crosses the body nor sticks out of its silhouette */ w_.setLocal(it->second,kt); }
    if(ko->visible!=want){ ko->visible=want; w_.touch(); } }
  if(caseId_){ Object* co=w_.find(caseId_); if(co){ const bool wantC=hud_.faction=="investigator"; Mat4 lm; Vec3 centre{};
      if(wantC&&animationSystem().boneWorld(rig_->objectId(),"mixamorig:LeftHand",lm)){ Vec3 t,s; Quat r; if(decomposeTRS(lm,t,r,s)){ Transform ct; const Quat body=w_.worldTransform(rig_->objectId()).rotation; ct.rotation=body*Quat::fromAxisAngle({0,1,0},1.5707963f); ct.position=t+Vec3{0.f,-.02f,0.f}; w_.setLocal(caseId_,ct); centre=ct.position+Vec3{0.f,-.2f,0.f}; } }   // briefcase hangs from the left hand by gravity (it used to be glued to the hand bone, so it pointed up / forward whenever the arm swung)
      if(co->visible!=wantC){ co->visible=wantC; w_.touch(); }
      auto ai=fxIds_.find("aura"); if(ai!=fxIds_.end()){ Object* ao=w_.find(ai->second); if(ao){ const bool wantA=wantC&&auraT_>0.f; if(wantA){ const float u=1.f-auraT_/.9f; Transform at; at.position={centre.x,centre.y-.1f+u*.25f,centre.z}; at.rotation=Quat::fromAxisAngle({0,1,0},u*9.f); const float sc=.5f+u*.9f; at.scale={sc,sc,sc}; w_.setLocal(ai->second,at); } if(ao->visible!=wantA){ ao->visible=wantA; w_.touch(); } } } } }   // grey aura rising out of the case while the Quinque is drawn / stowed
  for(auto& kv:armIds_){ Object* ao=w_.find(kv.second); if(!ao) continue; const WeaponDef* cw=current(hud_); const bool want=hud_.faction=="investigator"&&hud_.drawn&&drawT_<=0.f&&cw&&kv.first==cw->id; Mat4 hm;
    if(want&&animationSystem().boneWorld(rig_->objectId(),"mixamorig:RightHand",hm)){ Vec3 t,s; Quat r; if(decomposeTRS(hm,t,r,s)){ Transform at; at.rotation=r*Quat::fromAxisAngle({0.5948f,0.8039f,0.f},3.14159265f); at.position=t+r.rotate({0,.08f,0}); w_.setLocal(kv.second,at); } }   // hand local axes (Mixamo): Y = along the fingers, Z = palm normal, X = thumb side. The blade runs along the grip axis (thumb side, tilted 18 deg towards the fingers), edge towards the fingers, NOT out of the palm (it used to point across the body)
    if(ao->visible!=want){ ao->visible=want; w_.touch(); } }   // the starter Quinque follows the right hand (sockets not yet verified on device)
  // NPCs used to walk in a straight line through walls and out of the map: now a step is only taken when nothing solid is ahead (rays at knee / chest / head height), else the NPC slides along the wall, and it never leaves the city rectangle
  auto stepAround=[&](ObjectId self,const Vec3& q,const Vec3& cur,Vec3 dir,float step)->Vec3{
    auto blocked=[&](const Vec3& dv){ if(!sim_) return false; for(float h:{.45f,1.0f,1.6f}){ phys::SceneRayHit hh; if(sim_->raycast(Ray{Vec3{q.x,q.y+h,q.z},dv},step+.35f,hh,0xFFFFFFFFu,self)){ const ObjectId ho=hh.object; if(ho!=rig_->objectId()) return true; } } return false; };
    Vec3 out=cur; const Vec3 cand[3]={dir,Vec3{-dir.z,0.f,dir.x},Vec3{dir.z,0.f,-dir.x}};
    for(int k=0;k<3;k++){ Vec3 dv=cand[k]; if(blocked(dv)) continue; out=cur+dv*(step*(k==0?1.f:.7f)); break; }
    out.x=std::min(359.5f,std::max(.5f,out.x)); out.z=std::min(224.5f,std::max(.5f,out.z)); return out; };
  for(Foe& f:foes_){ if(f.dead) continue; Object* o=w_.find(f.id); if(!o) continue; Transform t=w_.local(f.id); const Vec3 q=w_.worldTransform(f.id).position; Vec3 d{p.x-q.x,0.f,p.z-q.z}; const float l=length(d);
    { phys::SceneRayHit gh; if(sim_&&sim_->raycast(Ray{Vec3{q.x,q.y+1.f,q.z},Vec3{0,-1,0}},4.f,gh,0xFFFFFFFFu,rig_->objectId())){ const float gy=q.y+1.f-gh.distance; if(std::fabs(gy-t.position.y)>.002f){ t.position.y+=(gy-t.position.y)*std::min(1.f,dt*14.f); w_.setLocal(f.id,t); } } }   // NPCs stand on whatever is under them (road, kerb), no more floating
    if(l<1e-4f) continue; const Vec3 u=d*(1.f/l);
    if(f.atkCd>0.f) f.atkCd-=dt; float spd=0.f;   // NPCs have no character controller, so the animator's Speed / Grounded must be fed by hand (they used to slide around in the idle pose)
    if(!f.civilian){
      if(l<kAggro&&l>kReach){ spd=kChase; t.position=stepAround(f.id,q,t.position,u,kChase*dt); t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(u.x,u.z)); /*models face +Z*/ w_.setLocal(f.id,t); }
      else if(l<=kReach){ t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(u.x,u.z)); /*models face +Z*/ w_.setLocal(f.id,t);
        if(f.atkCd<=0.f){ f.atkCd=kFoeCd; if(auto* an=animationSystem().animator(f.id)) an->setTrigger("Attack"); hudDamage(kFoeHit); if(auto* pa=animationSystem().animator(rig_->objectId())) pa->setTrigger("Hit"); } } }
    else if(l<7.f){ spd=kFlee; t.position=stepAround(f.id,q,t.position,u*-1.f,kFlee*dt); t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(-u.x,-u.z));   /* runs away facing where it goes */ w_.setLocal(f.id,t); }
    if(auto* an=animationSystem().animator(f.id)){ if(an->paramIndex("GroundSpeed")>=0) an->setFloat("GroundSpeed",spd); else if(an->paramIndex("Speed")>=0) an->setFloat("Speed",spd); if(an->paramIndex("Grounded")>=0) an->setBool("Grounded",true); } } }

Json Editor::combatJson(){
  Json j=Json::object(); Json a=Json::array(); int alive=0,dead=0; for(const Foe& f:foes_){ Json o=Json::object(); const Object* ob=w_.find(f.id); o.set("name",ob?ob->name:std::string("?")); o.set("hp",f.hp); o.set("dead",f.dead); o.set("eaten",f.eaten); a.push(o); (f.dead?dead:alive)++; }
  j.set("alive",alive); j.set("dead",dead); j.set("foes",a); return j; }
}
