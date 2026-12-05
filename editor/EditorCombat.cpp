// Ghoul Ward combat (own design): melee attack in front of the hero, hostile "Enemigo ..." objects that chase and hit back, "Civil ..." objects that flee,
// corpses a ghoul can eat to refill hunger. Foes are found by object name when Play starts, so scene objects are all that has to be saved.
#include "Editor.h"
#include "PlayerRig.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include <algorithm>
#include <cmath>
namespace nx::editor {
static Json cfail(const std::string& m){ Json j=Json::object(); j.set("ok",false); j.set("error",m); return j; }
static Json cok(){ Json j=Json::object(); j.set("ok",true); return j; }
static const float kAggro=14.f, kReach=1.9f, kChase=3.2f, kFlee=2.4f, kFoeHit=8.f, kFoeCd=1.6f, kMelee=2.4f, kBase=12.f;

ObjectId Editor::spawnFoe(bool civilian,const Vec3& pos,std::string* err){
  std::string e; ObjectId id=importBundledCharacter("Ixa.glb",&e); if(!id){ if(err)*err=e; return 0; }
  rename(id,(civilian?"Civil ":"Enemigo Investigador ")+std::to_string(++foeCounter_)); Transform t; t.position=pos; w_.setLocal(id,t); return id; }

void Editor::combatStart(){
  foes_.clear(); attackCd_=0.f;
  for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(!o||!o->model) continue; const bool civ=o->name.rfind("Civil",0)==0, foe=o->name.rfind("Enemigo",0)==0; if(!civ&&!foe) continue;
    Foe f; f.id=id; f.civilian=civ; f.hpMax=f.hp=civ?25.f:40.f; foes_.push_back(f); } }

static Vec3 fwd(float h){ return {-std::sin(h),0.f,-std::cos(h)}; }
Json Editor::combatAttack(){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(attackCd_>0.f) return cfail("cooldown");
  attackCd_=.55f; if(auto* an=animationSystem().animator(rig_->objectId())) an->setTrigger("Attack");
  const Vec3 p=rig_->feet(), fw=fwd(rig_->heading()); Foe* best=nullptr; float bd=1e9f;
  for(Foe& f:foes_){ if(f.dead) continue; const Vec3 q=w_.worldTransform(f.id).position; Vec3 d{q.x-p.x,0.f,q.z-p.z}; const float l=length(d); if(l>kMelee||l<1e-4f) continue; if(dot(d*(1.f/l),fw)<.26f) continue; if(l<bd){ bd=l; best=&f; } }
  hud_.combatT=0.f; Json j=cok(); j.set("hit",best!=nullptr); if(!best) return j;
  const float dmg=kBase*hudDamageMult(); best->hp-=dmg; hud_.essence=std::min(100.f,hud_.essence+4.f); j.set("damage",dmg);
  if(auto* an=animationSystem().animator(best->id)) an->setTrigger("Hit");
  Transform t=w_.local(best->id); const Vec3 q=w_.worldTransform(best->id).position; Vec3 d{q.x-p.x,0.f,q.z-p.z}; const float l=std::max(length(d),1e-3f); t.position=t.position+d*(.4f/l); w_.setLocal(best->id,t);   // small knock-back
  if(best->hp<=0.f){ best->hp=0.f; best->dead=true; if(auto* an=animationSystem().animator(best->id)) an->setTrigger("Death");
    hudAddExp(best->civilian?10.f:30.f); hud_.yen+=best->civilian?15.f:40.f; if(best->civilian) hud_.rep-=2; else if(hud_.faction=="ghoul") hud_.rep+=1; j.set("killed",true); }
  return j; }

Json Editor::combatEat(){
  if(!playing_||!rig_||!rig_->active()) return cfail("press Play first"); if(hud_.faction!="ghoul") return cfail("only ghouls eat");
  const Vec3 p=rig_->feet(); for(Foe& f:foes_){ if(!f.dead||f.eaten) continue; const Vec3 q=w_.worldTransform(f.id).position; const float dx=q.x-p.x, dz=q.z-p.z; if(dx*dx+dz*dz>2.5f*2.5f) continue;
    f.eaten=true; const float gain=f.civilian?45.f:35.f; hud_.hunger=std::min(100.f,hud_.hunger+gain); hud_.hp=std::min(hud_.hpMax,hud_.hp+gain*.2f); if(Object* o=w_.find(f.id)) o->visible=false; w_.touch();
    Json j=cok(); j.set("hunger",hud_.hunger); return j; }
  return cfail("no corpse within reach"); }

void Editor::combatTick(float dt){
  if(attackCd_>0.f) attackCd_-=dt; if(!rig_||!rig_->active()) return; rig_->setSpeedScale(hudSpeedMult());
  const Vec3 p=rig_->feet();
  for(Foe& f:foes_){ if(f.dead) continue; Object* o=w_.find(f.id); if(!o) continue; Transform t=w_.local(f.id); const Vec3 q=w_.worldTransform(f.id).position; Vec3 d{p.x-q.x,0.f,p.z-q.z}; const float l=length(d); if(l<1e-4f) continue; const Vec3 u=d*(1.f/l);
    if(f.atkCd>0.f) f.atkCd-=dt;
    if(!f.civilian){
      if(l<kAggro&&l>kReach){ t.position=t.position+u*(kChase*dt); t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(-u.x,-u.z)); w_.setLocal(f.id,t); }
      else if(l<=kReach){ t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(-u.x,-u.z)); w_.setLocal(f.id,t);
        if(f.atkCd<=0.f){ f.atkCd=kFoeCd; if(auto* an=animationSystem().animator(f.id)) an->setTrigger("Attack"); hudDamage(kFoeHit); if(auto* pa=animationSystem().animator(rig_->objectId())) pa->setTrigger("Hit"); } } }
    else if(l<7.f){ t.position=t.position-u*(kFlee*dt); t.rotation=Quat::fromAxisAngle({0,1,0},std::atan2(u.x,u.z)); w_.setLocal(f.id,t); } } }

Json Editor::combatJson(){
  Json j=Json::object(); Json a=Json::array(); int alive=0,dead=0; for(const Foe& f:foes_){ Json o=Json::object(); const Object* ob=w_.find(f.id); o.set("name",ob?ob->name:std::string("?")); o.set("hp",f.hp); o.set("dead",f.dead); o.set("eaten",f.eaten); a.push(o); (f.dead?dead:alive)++; }
  j.set("alive",alive); j.set("dead",dead); j.set("foes",a); return j; }
}
