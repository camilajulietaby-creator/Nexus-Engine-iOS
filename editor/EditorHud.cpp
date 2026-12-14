// Game HUD + character rules for Ghoul Ward (own design, genre-inspired): hunger, stamina, health, essence, yen, level / focus points.
// The HUD layouts ("screens" of widgets) are plain JSON saved in <project>/Hud/hud.json so every HUD we add later lives in the HUD tab.
#include "Editor.h"
#include "../engine/core/Json.h"
#include "../engine/core/Log.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
namespace nx::editor {
namespace fs=std::filesystem;


// ---- rules ------------------------------------------------------------------------------------------------------------------------------------
// Hunger (ghouls only): 100 = full, drains ~100 per 12 min; sprint x1.5, fighting x2, inside a safe zone (refuge cafe) x0.25.
//   >60 Saciado: no penalty | 30-60 Normal | 10-30 Hambriento: damage x0.85, speed x0.92, stamina regen x0.7 | <10 Famelico: damage x0.6, speed x0.78, no stamina regen, health drains to 10 %.
// Essence: +4 per landed hit (max 100), decays after 10 s without fighting, adds up to +50 % damage.
const char* Editor::hudHungerState()const{ if(hud_.faction!="ghoul") return "Entrenado"; return hud_.hunger>60.f?"Saciado":hud_.hunger>30.f?"Normal":hud_.hunger>10.f?"Hambriento":"Famelico"; }
static float hungerDmg(const Editor::HudStats& h){ if(h.faction!="ghoul") return 1.f; return h.hunger>30.f?1.f:h.hunger>10.f?.85f:.6f; }
static float hungerSpd(const Editor::HudStats& h){ if(h.faction!="ghoul") return 1.f; return h.hunger>30.f?1.f:h.hunger>10.f?.92f:.78f; }
float Editor::hudDamageMult()const{ return (1.f+.05f*hud_.focus[2]+.5f*hud_.essence/100.f)*hungerDmg(hud_)*(hud_.furyT>0.f?1.3f:1.f); }
float Editor::hudSpeedMult()const{ return (1.f+.03f*hud_.focus[1])*hungerSpd(hud_); }
float Editor::hudDefense()const{ return 1.f/(1.f+.04f*hud_.focus[3]); }
int Editor::hudExpNext()const{ return (int)(100.0*std::pow((double)hud_.level,1.35)); }

void Editor::hudTick(float dt){
  HudStats& h=hud_; if(dt<=0.f) return; h.hpMax=100.f+10.f*(h.level-1)+15.f*h.focus[0]; h.hp=std::min(h.hp,h.hpMax);
  h.combatT+=dt; const bool fighting=h.combatT<8.f;
  h.sprint=rig_&&rig_->active()&&rig_->speedNow()>rig_->sprintThreshold();
  h.safe=false; if(rig_&&rig_->active()){ const Vec3 p=rig_->feet(); for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(!o||o->name.find("zona segura")==std::string::npos) continue; const Vec3 q=w_.worldTransform(id).position; const float dx=q.x-p.x, dz=q.z-p.z; if(dx*dx+dz*dz<22.f*22.f){ h.safe=true; break; } } }
  if(h.faction=="ghoul"){ float d=100.f/720.f; if(h.sprint) d*=1.5f; if(fighting) d*=2.f; if(h.safe) d*=.25f; h.hunger=std::max(0.f,h.hunger-d*dt); }
  const float sreg=(h.faction!="ghoul"||h.hunger>30.f)?18.f:(h.hunger>10.f?12.6f:0.f);
  if(h.sprint) h.stamina=std::max(0.f,h.stamina-12.f*dt); else if(!guardHeld_) h.stamina=std::min(h.staminaMax,h.stamina+sreg*dt);
  if(h.stamina<=.5f) sprintLock_=true; else if(h.stamina>=20.f) sprintLock_=false;                  // exhausted: walk until 20 stamina is back
  if(rig_&&rig_->active()){ rig_->setSpeedScale(hudSpeedMult()); rig_->setSprintLock(sprintLock_); }   // hunger and the speed focus points used to have NO effect on the real speed
  const bool starving=h.faction=="ghoul"&&h.hunger<10.f;
  if(starving){ if(h.hp>h.hpMax*.1f) h.hp=std::max(h.hpMax*.1f,h.hp-h.hpMax*.004f*dt); }
  else if(h.hp<h.hpMax&&(h.faction!="ghoul"||h.hunger>=30.f)) h.hp=std::min(h.hpMax,h.hp+h.hpMax*(h.safe?.02f:.005f)*dt);
  if(h.combatT>10.f) h.essence=std::max(0.f,h.essence-1.5f*dt);
}

void Editor::hudDamage(float raw){ HudStats& h=hud_; if(dodgeT_>0.f) return; if(guardT_>0.f||guardHeld_){ raw*=.3f; h.essence=std::min(100.f,h.essence+2.f); } h.hp-=raw*hudDefense(); h.combatT=0.f;
  if(h.hp<=0.f){ h.deaths++; h.hp=h.hpMax*.5f; h.hunger=std::max(h.hunger,30.f); h.stamina=h.staminaMax; h.dead=true; h.drawn=false; } else h.dead=false; }   // dying costs nothing: no RC, yen or gauge is lost
void Editor::hudAddExp(float amount){ HudStats& h=hud_; h.exp+=amount; while(h.exp>=hudExpNext()){ h.exp-=hudExpNext(); h.level++; h.points+=3; h.hpMax=100.f+10.f*(h.level-1)+15.f*h.focus[0]; h.hp=h.hpMax; } }

// ---- layout (screens of widgets) --------------------------------------------------------------------------------------------------------------
static Json W(const char* id,const char* type,const char* label,const char* bind,const char* maxBind,const char* color,const char* anchor,int x,int y,int w,int h){
  Json j=Json::object(); j.set("id",id); j.set("type",type); j.set("label",label); j.set("bind",bind); j.set("max",maxBind); j.set("color",color); j.set("anchor",anchor);
  j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
static Json T(const char* id,const char* text,const char* anchor,int x,int y,int w,int h,const char* color="#ffffff"){
  Json j=Json::object(); j.set("id",id); j.set("type","text"); j.set("text",text); j.set("color",color); j.set("anchor",anchor); j.set("x",x); j.set("y",y); j.set("w",w); j.set("h",h); j.set("visible",true); return j; }
static Json Bt(const char* id,const char* text,const char* action,int stat,int x,int y){
  Json j=Json::object(); j.set("id",id); j.set("type","button"); j.set("text",text); j.set("action",action); Json a=Json::object(); a.set("stat",stat); j.set("args",a);
  j.set("anchor","center"); j.set("x",x); j.set("y",y); j.set("w",190); j.set("h",34); j.set("visible",true); return j; }
// hold-to-guard button: pressed = the kagune bunches up / the guard is up, released = it opens again (the touch client sends {down:true/false})
static Json guardButton(){ Json b=Bt("btnGuard","🛡","combat.guard",0,-12,150); b.set("style","round"); b.set("caption","GUARDIA"); b.set("anchor","topRight"); b.set("w",46); b.set("h",46); b.set("color","#7a3cff"); b.set("hold",true); return b; }
void Editor::hudDefaultLayout(){
  hudScreens_=Json::array();
  Json main=Json::object(); main.set("id","main"); main.set("name","HUD principal"); main.set("visible",true); Json mw=Json::array();
  mw.push(T("nametag","{name} · {factionText} · Nv {level}","topLeft",12,34,240,18,"#e9d5ff"));
  mw.push(W("hp","bar","Vida","hp","hpMax","#35c759","topLeft",12,56,210,16)); mw.push(W("hunger","bar","Hambre","hunger","hungerMax","#ff9f0a","topLeft",12,76,210,16));
  mw.push(W("stamina","bar","Aguante","stamina","staminaMax","#ffd60a","topLeft",12,96,210,12)); mw.push(W("essence","bar","{essenceName}","essence","essenceMax","#bf5af2","topLeft",12,112,210,12));
  mw.push(T("level","EXP {exp}/{expNext}   {hungerState}","topLeft",12,128,210,16,"#ffd9a0")); mw.push(T("weapon","{weaponName} · {formText} {ammoText}","topLeft",12,146,230,16,"#ff6b6b"));
  mw.push(T("yen","¥ {yen}","topRight",-12,98,120,20,"#ffd60a")); mw.push(T("rc","RC {rc}","topRight",-12,76,120,20,"#ff6b6b")); mw.push(T("zone","{safeText}","topRight",-12,120,160,16,"#64d2ff"));
  auto R=[&](const char* id,const char* icon,const char* cap,const char* action,int slot,const char* anchor,int x,int y,int size,const char* cd=nullptr,float cdMax=0.f){
    Json b=Bt(id,icon,action,0,x,y); b.set("style","round"); b.set("caption",cap); b.set("anchor",anchor); b.set("w",size); b.set("h",size); b.set("color","#7a3cff"); if(slot>0){ Json a=Json::object(); a.set("slot",slot); b.set("args",a); }
    if(cd){ b.set("cd",cd); b.set("cdMax",cdMax); } mw.push(b); return &mw; };
  { Json b=Bt("btnMenu","☰","hud.screen",0,12,196); b.set("style","round"); b.set("caption","MENÚ"); b.set("anchor","topLeft"); b.set("w",46); b.set("h",46); b.set("color","#7a3cff"); Json a=Json::object(); a.set("id","menu"); a.set("value",true); b.set("args",a); mw.push(b); }
  { Json b=Bt("btnWeapon","🗡","weapon.equip",0,12,248); b.set("style","round"); b.set("caption","EQUIPAR"); b.set("anchor","topLeft"); b.set("w",46); b.set("h",46); b.set("color","#7a3cff"); mw.push(b); }
  { Json b=Bt("btnSwap","🔁","weapon.next",0,64,248); b.set("style","round"); b.set("caption","CAMBIAR"); b.set("anchor","topLeft"); b.set("w",46); b.set("h",46); b.set("color","#7a3cff"); mw.push(b); }
  for(int k=1;k<=2;k++){ Json b=Bt(k==1?"btnKen1":"btnKen2","🕷",  "ken.set",0,12+(k-1)*52,300); b.set("style","round"); b.set("caption",k==1?"Ken1":"Ken2"); b.set("anchor","topLeft"); b.set("w",46); b.set("h",46); b.set("color","#7a3cff"); Json a=Json::object(); a.set("stage",k); b.set("args",a); b.set("needKey",k==1?"ken1ok":"ken2ok"); b.set("needMin",1); mw.push(b); }
  mw.push(guardButton()); R("btnDodge","💨","ESQ.","combat.ability",4,"topRight",-12,200,46,"cd4",2.5f);
  R("btnHeavy","💥","FUERTE","combat.ability",1,"bottomCenter",-135,-12,46,"cd1",3.5f); R("btnSweep","🌀","BARRIDA","combat.ability",2,"bottomCenter",-81,-12,46,"cd2",5.f);
  R("btnFury","🔥","FURIA","combat.ability",3,"bottomCenter",-27,-12,46,"cd3",14.f);
  { Json b=Bt("btnSpecial","✨","combat.special",0,27,-12); b.set("style","round"); b.set("caption","ESPECIAL"); b.set("anchor","bottomCenter"); b.set("w",46); b.set("h",46); b.set("color","#c026d3"); b.set("needKey","essence"); b.set("needMin",100); mw.push(b); }
  R("btnEat","🍖","COMER","combat.eat",0,"bottomCenter",81,-12,46);
  { Json b=Bt("btnAttack","⚔","combat.attack",0,150,-12); b.set("style","round"); b.set("caption","ATK"); b.set("anchor","bottomCenter"); b.set("w",64); b.set("h",64); b.set("color","#e11d48"); mw.push(b); }
  main.set("widgets",mw); hudScreens_.push(main);
  Json menu=Json::object(); menu.set("id","menu"); menu.set("name","Menú (Stats / Focus)"); menu.set("visible",false); Json w=Json::array();
  w.push(T("title","STATS  ·  Nv {level}  ·  Puntos de focus: {points}","center",0,-150,340,24)); w.push(T("l1","Vida  {hpMax}   (focus {f0})","center",0,-112,340,20)); w.push(T("l2","Velocidad  x{speedMult}   (focus {f1})","center",0,-84,340,20));
  w.push(T("l3","Dano  x{damageMult}   (focus {f2})","center",0,-56,340,20)); w.push(T("l4","Resistencia  -{defensePct}%   (focus {f3})","center",0,-28,340,20));
  w.push(T("l5","Carga {essence}/100 · RC {rc} · Yen {yen} · Reputacion {rep}","center",0,0,340,20,"#bf5af2")); w.push(Bt("sp0","+ Vida","hud.spend",0,-100,40)); w.push(Bt("sp1","+ Velocidad","hud.spend",1,100,40));
  w.push(Bt("sp2","+ Dano","hud.spend",2,-100,80)); w.push(Bt("sp3","+ Resistencia","hud.spend",3,100,80));
  { Json b=Bt("close","Cerrar","hud.screen",0,0,130); Json a=Json::object(); a.set("id","menu"); a.set("value",false); b.set("args",a); w.push(b); }
  menu.set("widgets",w); hudScreens_.push(menu);
}
bool Editor::hudLoadLayout(std::string* err){
  if(hudLoaded_) return true; hudLoaded_=true; hudDefaultLayout();
  if(project_.root().empty()) return true;
  std::ifstream in(project_.abs("Hud/hud.json")); if(!in) return true;
  std::stringstream ss; ss<<in.rdbuf(); Json j; std::string pe; if(!Json::parse(ss.str(),j,&pe)||!j["screens"].isArray()||j["screens"].size()==0){ if(err)*err="Hud/hud.json is not valid: "+pe; return false; }
  hudScreens_=j["screens"];
  { // saved layouts from before the hold button: the timed "BLOQ." ability button becomes the hold-to-guard one
    Json fixed=Json::array(); for(size_t i=0;i<hudScreens_.size();i++){ Json sc=hudScreens_.at(i); if(sc["widgets"].isArray()){ Json ws=Json::array(); for(size_t k=0;k<sc["widgets"].size();k++){ const Json& wd=sc["widgets"].at(k); if(wd["id"].asString()=="btnBlock"){ Json g=guardButton(); g.set("x",wd["x"]); g.set("y",wd["y"]); g.set("anchor",wd["anchor"]); ws.push(g); } else if(wd["id"].asString()=="btnKen2"&&wd["y"].asInt(0)>=340){ Json k2=wd; k2.set("x",64); k2.set("y",300); ws.push(k2); }   /* it sat at y=352: off the screen on 375/390 pt tall phones */
 else ws.push(wd); } sc.set("widgets",ws); } fixed.push(sc); }
    hudScreens_=fixed; }
  return true; }
bool Editor::hudSaveLayout(std::string* err){
  if(project_.root().empty()){ if(err)*err="open a project first"; return false; }
  std::error_code ec; fs::create_directories(project_.abs("Hud"),ec); Json j=Json::object(); j.set("version",1); j.set("screens",hudScreens_);
  std::ofstream out(project_.abs("Hud/hud.json")); if(!out){ if(err)*err="could not write Hud/hud.json"; return false; } out<<j.dump(1); return true; }

static std::string num(double v,int d=0){ char b[32]; std::snprintf(b,sizeof b,d?"%.*f":"%.*f",d,v); return b; }
Json Editor::hudLayoutJson(){
  hudLoadLayout(); const HudStats& h=hud_; Json j=Json::object(); j.set("screens",hudScreens_);
  Json v=Json::object(); v.set("hp",h.hp); v.set("hpMax",h.hpMax); v.set("hunger",h.hunger); v.set("hungerMax",100.0); v.set("stamina",h.stamina); v.set("staminaMax",h.staminaMax); v.set("essence",h.essence); v.set("essenceMax",100.0);
  v.set("level",h.level); v.set("exp",(int)h.exp); v.set("expNext",hudExpNext()); v.set("yen",(int)h.yen); v.set("rep",h.rep); v.set("points",h.points); v.set("hungerState",std::string(hudHungerState()));
  v.set("weaponName",weaponsLabel()); v.set("stage",weaponStage()); v.set("ammoText",std::string(h.ammo>=0?"[munición "+std::to_string(h.ammo)+"]":"")); v.set("essenceName",std::string(h.faction=="ghoul"?"Carga":"Energia")); v.set("name","Jugador"); v.set("rc",h.rc); { const auto it=h.unlocked.find(h.weapon); const int m=it==h.unlocked.end()?0:it->second; v.set("ken1ok",1); v.set("ken2ok",(m&4)||h.rc>=kenCost(2)?1:0); v.set("formText",std::string(h.form==2?(h.faction=="ghoul"?"Ken2":"Evo 2"):(h.faction=="ghoul"?"Ken1":"Evo 1"))); } v.set("factionText",std::string(h.faction=="ghoul"?"Ghoul":"Investigador CCG")); for(int i=0;i<5;i++) v.set("cd"+std::to_string(i+1),abilityCd(i)); v.set("safeText",std::string(h.safe?"Zona segura":"")); for(int i=0;i<4;i++) v.set("f"+std::to_string(i),h.focus[i]);
  v.set("speedMult",num(hudSpeedMult(),2)); v.set("damageMult",num(hudDamageMult(),2)); v.set("defensePct",(int)std::lround((1.f-hudDefense())*100.f)); j.set("values",v);
  Json tg=Json::array(); if(playing_&&rig_&&rig_->active()){ Camera c=viewCamera(); const float asp=c.aspect>0?c.aspect:(float)vw_/(float)vh_; const Mat4 m=c.proj(asp)*c.view(); const Vec3 pf=rig_->feet();
    for(const Foe& f:foes_){ if(f.dead) continue; const Object* o=w_.find(f.id); if(!o) continue; Vec3 p=w_.worldTransform(f.id).position; p.y+=2.2f; const Vec3 d=p-c.position; if(dot(d,c.forward())<=.1f) continue; if(length(p-pf)>30.f) continue;
      const Vec3 n=m.project(p); Json t=Json::object(); t.set("x",(double)(n.x*.5f+.5f)); t.set("y",(double)(.5f-n.y*.5f)); t.set("hp",f.hp); t.set("hpMax",f.hpMax); t.set("civil",f.civilian); t.set("name",o->name); tg.push(t); } }
  j.set("targets",tg); maderoMergeHud(j); royaleMergeHud(j); return j; }
Json Editor::hudJson(){
  hudLoadLayout(); const HudStats& h=hud_; Json j=Json::object(); j.set("faction",h.faction);
  Json s=Json::object(); s.set("level",h.level); s.set("exp",(int)h.exp); s.set("expNext",hudExpNext()); s.set("focusPoints",h.points); s.set("hp",std::round(h.hp)); s.set("hpMax",h.hpMax); s.set("stamina",std::round(h.stamina));
  s.set("hunger",std::round(h.hunger*10.f)/10.f); s.set("hungerState",std::string(hudHungerState())); s.set("essence",std::round(h.essence*10.f)/10.f); s.set("yen",(int)h.yen); s.set("rc",h.rc); s.set("reputation",h.rep); s.set("safeZone",h.safe); s.set("deaths",h.deaths);
  s.set("damageMult",hudDamageMult()); s.set("speedMult",hudSpeedMult()); s.set("defense",hudDefense()); j.set("stats",s);
  Json sc=Json::array(); for(auto& x:hudScreens_.items()){ Json o=Json::object(); o.set("id",x["id"].asString()); o.set("name",x["name"].asString()); o.set("visible",x["visible"].asBool()); o.set("widgets",(uint64_t)x["widgets"].size()); sc.push(o); } j.set("screens",sc);
  j.set("saved",!project_.root().empty()&&fs::exists(project_.abs("Hud/hud.json"))); return j; }
}
