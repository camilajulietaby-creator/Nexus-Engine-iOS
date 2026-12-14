// Madero Royale combat state (R05, implemented by G02): damage with headshot multiplier, armor/helmet mitigation, down (duo) / death, healing, kill feed,
// placement. Weapon ids < 0 mean: -1 zone (true damage), -2 fall (true damage), -3 bleed-out, <= -100 gadget (-100 - gadgetId, armor applies).
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace nx::editor { namespace royale {
static const float kArmorAbsorb[4]={0.f,.30f,.50f,.70f}, kDownHp=50.f, kBleedPerSec=2.f, kReviveSec=5.f, kReviveHp=30.f, kReviveReach=3.f;
static const float kHealAmount[kHealTypes]={15.f,60.f,25.f}, kHealSec[kHealTypes]={2.f,5.f,4.f}, kHealCap[kHealTypes]={75.f,100.f,100.f};
static bool valid(const Match& m,int i){ return i>=0&&i<(int)m.c.size(); }
static bool inGame(const Combatant& c){ return c.state==CState::Alive||c.state==CState::Downed||c.state==CState::InPlane||c.state==CState::Falling||c.state==CState::Gliding; }
static std::string nameOf(const Match& m,int i){ if(!valid(m,i)) return "?"; const Combatant& c=m.c[i]; if(c.human) return "Jugador"; char b[24]; std::snprintf(b,sizeof b,"Bot %02d",i); return b; }
static std::string weaponName(int w){ if(const WeaponDef* d=weaponDef(w)) return d->name; if(w==-1) return "la tormenta"; if(w==-2) return "una caída"; if(w==-3) return "una hemorragia"; if(w<=-100){ if(const GadgetDef* g=gadgetDef(-100-w)) return g->name; } return "?"; }
static int teamsAliveExcept(const Match& m,int team){ std::vector<int> t; for(const Combatant& c:m.c) if(inGame(c)&&c.team!=team&&std::find(t.begin(),t.end(),c.team)==t.end()) t.push_back(c.team); return (int)t.size(); }
static void feed(Match& m,int killer,int victim,int weapon,bool head,const std::string& text){ KillFeedEntry e; e.t=m.time; e.killer=killer; e.victim=victim; e.weapon=weapon; e.head=head; e.text=text; m.feed.push_back(e); if(m.feed.size()>64) m.feed.erase(m.feed.begin(),m.feed.begin()+32); }
static void recount(Match& m){ int n=0; for(const Combatant& c:m.c) if(inGame(c)) n++; m.aliveCount=n; }
static void eliminateImpl(Editor& ed,Match& m,int victim,int attacker,int weaponId,bool head){
  if(!valid(m,victim)) return; Combatant& v=m.c[victim]; if(v.state==CState::Dead) return; if(!valid(m,attacker)) attacker=-1;
  v.state=CState::Dead; v.hp=0.f; v.diedAt=m.time; v.firing=false; v.reloadLeft=0.f; v.useLeft=0.f; v.useItem=-1; v.reviveProgress=0.f; v.reviver=-1;
  const int place=teamsAliveExcept(m,v.team)+1; v.placement=place; bool wiped=true; for(const Combatant& c:m.c) if(c.team==v.team&&inGame(c)) wiped=false;
  if(wiped) for(Combatant& c:m.c) if(c.team==v.team&&c.state==CState::Dead) c.placement=place;
  recount(m);
  if(attacker>=0&&attacker!=victim){ m.c[attacker].kills++; }
  pushEvent(m,EventType::Kill,attacker,victim,(float)weaponId,head?1:0,v.pos);
  std::string t=attacker>=0&&attacker!=victim?nameOf(m,attacker)+" eliminó a "+nameOf(m,victim)+" con "+weaponName(weaponId):nameOf(m,victim)+" murió por "+weaponName(weaponId);
  if(attacker==victim) t=nameOf(m,victim)+" se eliminó con "+weaponName(weaponId); feed(m,attacker,victim,weaponId,head,t);
  if(v.human) pushEvent(m,EventType::Lose,victim,attacker,(float)place,0,v.pos);   // spectator hand-off: status.spectate follows the killer
  lootDropCorpse(ed,m,victim); }
void eliminate(Editor& ed,Match& m,int victim,int attacker,int weaponId){ eliminateImpl(ed,m,victim,attacker,weaponId,false); }

void damage(Editor& ed,Match& m,int victim,float amount,bool head,int attacker,int weaponId){
  if(!valid(m,victim)||m.phase!=MatchPhase::Playing||!std::isfinite(amount)||amount<=0.f) return; Combatant& v=m.c[victim];
  if(v.state!=CState::Alive&&v.state!=CState::Downed) return; if(!valid(m,attacker)) attacker=-1;
  if(attacker>=0&&attacker!=victim&&m.c[attacker].team==v.team) return;                        // no friendly fire
  if(head){ const WeaponDef* wd=weaponDef(weaponId); amount*=wd?wd->headMult:2.f; }
  const bool trueDmg=weaponId==-1||weaponId==-2;
  if(!trueDmg){ if(head){ if(v.inv.helmetLevel>0&&v.inv.helmetHp>0.f){ const float take=std::min(amount*kArmorAbsorb[std::min(3,v.inv.helmetLevel)],v.inv.helmetHp); v.inv.helmetHp-=take; amount-=take; if(v.inv.helmetHp<=0.f){ v.inv.helmetHp=0.f; v.inv.helmetLevel=0; } } }
    else if(v.inv.armorLevel>0&&v.inv.armorHp>0.f){ const float take=std::min(amount*kArmorAbsorb[std::min(3,v.inv.armorLevel)],v.inv.armorHp); v.inv.armorHp-=take; amount-=take; if(v.inv.armorHp<=0.f){ v.inv.armorHp=0.f; v.inv.armorLevel=0; } } }
  const float dealt=std::min(amount,v.hp); v.hp-=amount; v.lastHitAt=m.time; if(attacker>=0&&attacker!=victim){ v.lastAttacker=attacker; m.c[attacker].damageDealt+=dealt; }
  pushEvent(m,EventType::Hit,attacker,victim,amount,head?1:0,v.pos);
  if(v.hp>0.f) return;
  bool mate=false; if(m.cfg.squadSize>1&&v.state==CState::Alive) for(int i=0;i<(int)m.c.size();i++) if(i!=victim&&m.c[i].team==v.team&&inGame(m.c[i])&&m.c[i].state!=CState::Downed) mate=true;
  if(mate){ v.state=CState::Downed; v.hp=kDownHp; v.firing=false; v.reloadLeft=0.f; v.useLeft=0.f; v.useItem=-1; v.crouching=true; v.reviveProgress=0.f; v.reviver=-1; recount(m);
    pushEvent(m,EventType::Down,attacker,victim,(float)weaponId,head?1:0,v.pos); feed(m,attacker,victim,weaponId,head,(attacker>=0&&attacker!=victim?nameOf(m,attacker)+" derribó a ":"Cayó ")+nameOf(m,victim)); }
  else eliminateImpl(ed,m,victim,attacker,weaponId,head); }

bool healStart(Editor& ed,Match& m,int who,int type){
  (void)ed; if(!valid(m,who)||type<0||type>=kHealTypes||m.phase!=MatchPhase::Playing) return false; Combatant& c=m.c[who];
  if(c.state!=CState::Alive||c.useLeft>0.f||c.reloadLeft>0.f||c.inv.heal[type]<=0||c.hp>=kHealCap[type]||c.hp>=c.hpMax) return false;
  c.useItem=type; c.useLeft=kHealSec[type]; pushEvent(m,EventType::Heal,who,-1,(float)type,0,c.pos); return true; }

void combatTick(Editor& ed,Match& m,float dt){
  if(!(dt>0.f)||!std::isfinite(dt)) return; float boost=0.f;
  for(int i=0;i<(int)m.c.size();i++){ Combatant& c=m.c[i];
    if(c.state==CState::Alive&&c.useLeft>0.f&&c.useItem>=0&&c.useItem<kHealTypes){ const int t=c.useItem;
      if(c.sprinting||c.inv.heal[t]<=0){ c.useLeft=0.f; c.useItem=-1; }                                 // running cancels the use; nothing is consumed
      else { const float step=std::min(dt,c.useLeft); c.useLeft-=dt; if(t==2){ c.hp=std::min(std::min(c.hpMax,kHealCap[t]),c.hp+kHealAmount[t]/kHealSec[t]*step); if(c.human) boost=1.f; }
        if(c.useLeft<=0.f){ c.useLeft=0.f; c.useItem=-1; c.inv.heal[t]--; if(t!=2) c.hp=std::min(std::min(c.hpMax,kHealCap[t]),c.hp+kHealAmount[t]); pushEvent(m,EventType::Heal,i,-1,(float)t,1,c.pos); } } }
    else if(c.state!=CState::Alive&&c.useLeft>0.f){ c.useLeft=0.f; c.useItem=-1; }
    if(c.state==CState::Downed){ c.hp-=kBleedPerSec*dt;
      const bool ok=valid(m,c.reviver)&&c.reviver!=i&&m.c[c.reviver].state==CState::Alive&&m.c[c.reviver].team==c.team&&length(m.c[c.reviver].pos-c.pos)<=kReviveReach;
      if(ok){ c.reviveProgress+=dt/kReviveSec; if(c.reviveProgress>=1.f){ c.state=CState::Alive; c.hp=kReviveHp; c.reviveProgress=0.f; c.reviver=-1; c.crouching=false; recount(m); pushEvent(m,EventType::Revive,i,-1,kReviveHp,0,c.pos); } }
      else { c.reviveProgress=0.f; c.reviver=-1; }
      if(c.state==CState::Downed&&c.hp<=0.f) eliminateImpl(ed,m,i,c.lastAttacker,-3,false); } }
  if(Editor* e=&ed; e->playerRig()&&m.human>=0&&m.human<(int)m.c.size()&&m.c[m.human].human) e->playerRig()->setSpeedScale(boost>0.f?1.25f:1.f);
  recount(m); }
} }
