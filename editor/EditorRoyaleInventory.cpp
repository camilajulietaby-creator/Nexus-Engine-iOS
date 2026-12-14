// Madero Royale inventory + player actions (R10, implemented by G02): 2 weapon slots, ammo/heal/gadget stacks with caps, armor/helmet, pickup/drop/swap,
// auto-equip rules, and the human input actions royale.fire/aim/reload/switch/pickup/use/drop/throw/jump/crouch.
// Ground weapon `amount` encoding: <=1 = fresh weapon (full magazine); otherwise rounds in the magazine + 2. Drop slots: 0-1 weapons, 2-6 ammo type (up to 30 rounds),
// 7-9 heal type (1 unit), 10-13 gadget (1 unit).
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nx::editor { namespace royale {
static const int kAmmoCap[kAmmoTypes]={120,180,180,48,30}, kHealCap[kHealTypes]={10,4,5}, kGadgetCap[kGadgetTypes]={5,5,3,3};
static const float kReach=3.f, kAutoReach=1.8f, kArmorHp[4]={0.f,40.f,60.f,80.f};
static bool alive(const Match& m,int i){ return i>=0&&i<(int)m.c.size()&&m.c[i].state==CState::Alive&&m.phase==MatchPhase::Playing; }
static int findItem(ItemKind k,int ref){ for(int i=0,n=itemCount();i<n;i++){ const ItemDef* d=itemDef(i); if(d&&d->kind==k&&d->ref==ref) return i; } return -1; }
static void spawnAt(Editor& ed,Match& m,const Combatant& c,ItemKind k,int ref,int amount){ const int it=findItem(k,ref); if(it>=0&&amount>0) lootSpawn(ed,m,c.pos+Vec3{std::sin(c.yaw)*.8f,.1f,std::cos(c.yaw)*.8f},it,amount); }
static void ev(Match& m,int who,int item,int amount,Vec3 p){ pushEvent(m,EventType::Pickup,who,item,(float)amount,0,p); }
// returns true when something was taken; manual=false never swaps weapons
static bool take(Editor& ed,Match& m,int who,int g,bool manual){
  if(!alive(m,who)||g<0||g>=(int)m.items.size()) return false; GroundItem& gi=m.items[g]; Combatant& c=m.c[who]; if(!gi.alive||gi.amount<=0) return false;
  const ItemDef* d=itemDef(gi.item); if(!d||length(gi.pos-c.pos)>(manual?kReach:kAutoReach)) return false; Inventory& inv=c.inv;
  auto consume=[&](int taken){ GroundItem& q=m.items[g]; q.amount-=taken; if(q.amount<=0) q.alive=false; ev(m,who,q.item,taken,c.pos); };   // re-index: lootSpawn (swaps) may reallocate m.items
  switch(d->kind){
    case ItemKind::Ammo:{ const int t=d->ref; if(t<0||t>=kAmmoTypes) return false; const int n=std::min(gi.amount,kAmmoCap[t]-inv.ammo[t]); if(n<=0) return false; inv.ammo[t]+=n; consume(n); return true; }
    case ItemKind::Heal:{ const int t=d->ref; if(t<0||t>=kHealTypes) return false; const int n=std::min(gi.amount,kHealCap[t]-inv.heal[t]); if(n<=0) return false; inv.heal[t]+=n; consume(n); return true; }
    case ItemKind::Gadget:{ const int t=d->ref; if(t<0||t>=kGadgetTypes) return false; const int n=std::min(gi.amount,kGadgetCap[t]-inv.gadget[t]); if(n<=0) return false; inv.gadget[t]+=n; consume(n); return true; }
    case ItemKind::Armor:{ const int l=d->ref; if(l<1||l>3) return false; const float hp=std::min(std::max(d->amount>0?(float)d->amount:kArmorHp[l],1.f),200.f);
      if(!(l>inv.armorLevel||(l==inv.armorLevel&&hp>inv.armorHp+.5f))) return false; if(!manual&&inv.armorLevel>0) return false; if(inv.armorLevel>0) spawnAt(ed,m,c,ItemKind::Armor,inv.armorLevel,1);
      inv.armorLevel=l; inv.armorHp=hp; consume(1); return true; }
    case ItemKind::Helmet:{ const int l=d->ref; if(l<1||l>3) return false; const float hp=std::min(std::max(d->amount>0?(float)d->amount:kArmorHp[l]*.5f,1.f),200.f);
      if(!(l>inv.helmetLevel||(l==inv.helmetLevel&&hp>inv.helmetHp+.5f))) return false; if(!manual&&inv.helmetLevel>0) return false; if(inv.helmetLevel>0) spawnAt(ed,m,c,ItemKind::Helmet,inv.helmetLevel,1);
      inv.helmetLevel=l; inv.helmetHp=hp; consume(1); return true; }
    case ItemKind::Weapon:{ const WeaponDef* w=weaponDef(d->ref); if(!w) return false; if(inv.weapon[0]==d->ref||inv.weapon[1]==d->ref) return false;
      const int mag=gi.amount<=1?w->mag:std::min(gi.amount-2,w->mag); int slot=-1; for(int s=0;s<kWeaponSlots;s++) if(inv.weapon[s]<0){ slot=s; break; }
      if(slot<0){ if(!manual) return false; slot=inv.active; const WeaponDef* o=weaponDef(inv.weapon[slot]); if(o){ const int back=std::min(inv.mag[slot],kAmmoCap[(int)o->ammo]-inv.ammo[(int)o->ammo]); inv.ammo[(int)o->ammo]+=back;
          const int left=inv.mag[slot]-back; if(left>0) spawnAt(ed,m,c,ItemKind::Ammo,(int)o->ammo,left); spawnAt(ed,m,c,ItemKind::Weapon,inv.weapon[slot],2); } }   // a swapped-out weapon is dropped empty: its rounds went to the reserve
      const bool wasEmpty=inv.weapon[inv.active]<0; inv.weapon[slot]=d->ref; inv.mag[slot]=mag; if(wasEmpty||slot==inv.active){ inv.active=slot; c.reloadLeft=0.f; } consume(m.items[g].amount); return true; }   // a weapon's amount encodes its magazine, not a stack: it is taken whole
    default: return false; } }
bool invPickup(Editor& ed,Match& m,int who,int g){ return take(ed,m,who,g,true); }
void invAutoPickup(Editor& ed,Match& m,int who){ if(!alive(m,who)) return; int n=0; for(int g=0;g<(int)m.items.size()&&n<4;g++){ const GroundItem& gi=m.items[g]; if(gi.alive&&length(gi.pos-m.c[who].pos)<=kAutoReach&&take(ed,m,who,g,false)) n++; } }
bool invSwitch(Editor& ed,Match& m,int who,int slot){ (void)ed; if(!alive(m,who)||slot<0||slot>=kWeaponSlots) return false; Combatant& c=m.c[who]; if(c.inv.active==slot) return false;
  c.inv.active=slot; c.reloadLeft=0.f; c.fireCd=std::max(c.fireCd,.3f); return true; }
bool invUse(Editor& ed,Match& m,int who,int kind,int ref){
  if(!alive(m,who)||kind<0||kind>(int)ItemKind::Attachment) return false;
  switch((ItemKind)kind){ case ItemKind::Heal: return healStart(ed,m,who,ref); case ItemKind::Gadget: return gadgetThrow(ed,m,who,ref); case ItemKind::Ammo: return weaponReload(ed,m,who); case ItemKind::Weapon: return invSwitch(ed,m,who,ref); default: return false; } }
bool invDrop(Editor& ed,Match& m,int who,int slot){
  if(!alive(m,who)) return false; Combatant& c=m.c[who]; Inventory& inv=c.inv;
  if(slot>=0&&slot<kWeaponSlots){ const WeaponDef* w=weaponDef(inv.weapon[slot]); if(!w) return false; const int it=findItem(ItemKind::Weapon,inv.weapon[slot]); if(it<0) return false;
    const int back=std::min(inv.mag[slot],kAmmoCap[(int)w->ammo]-inv.ammo[(int)w->ammo]); const int left=inv.mag[slot]-back; if(lootSpawn(ed,m,c.pos+Vec3{std::sin(c.yaw)*.8f,.1f,std::cos(c.yaw)*.8f},it,2)<0) return false;
    inv.ammo[(int)w->ammo]+=back; if(left>0) spawnAt(ed,m,c,ItemKind::Ammo,(int)w->ammo,left); inv.weapon[slot]=-1; inv.mag[slot]=0; if(slot==inv.active) c.reloadLeft=0.f; return true; }
  if(slot>=2&&slot<2+kAmmoTypes){ const int t=slot-2, n=std::min(30,inv.ammo[t]); const int it=findItem(ItemKind::Ammo,t); if(n<=0||it<0||lootSpawn(ed,m,c.pos+Vec3{0,.1f,0},it,n)<0) return false; inv.ammo[t]-=n; return true; }
  if(slot>=7&&slot<7+kHealTypes){ const int t=slot-7, it=findItem(ItemKind::Heal,t); if(inv.heal[t]<=0||it<0||lootSpawn(ed,m,c.pos+Vec3{0,.1f,0},it,1)<0) return false; inv.heal[t]--; return true; }
  if(slot>=10&&slot<10+kGadgetTypes){ const int t=slot-10, it=findItem(ItemKind::Gadget,t); if(inv.gadget[t]<=0||it<0||lootSpawn(ed,m,c.pos+Vec3{0,.1f,0},it,1)<0) return false; inv.gadget[t]--; return true; }
  return false; }

// ---- actions (human only) ----
static Json fail(const std::string& e){ Json j=Json::object(); j.set("ok",false); j.set("error",e); return j; }
static Json okj(bool done=true){ Json j=Json::object(); j.set("ok",true); j.set("done",done); return j; }
static bool numArg(const Json& a,const char* k,int lo,int hi,int& out){ const Json* p=a.isObject()?a.find(k):nullptr; if(!p||!p->isNumber()) return false; const double v=p->asNumber(); if(!std::isfinite(v)||v<lo||v>hi) return false; out=(int)v; return true; }
static bool boolArg(const Json& a,const char* k,bool& out){ const Json* p=a.isObject()?a.find(k):nullptr; if(!p||!p->isBool()) return false; out=p->asBool(); return true; }
static void dirArg(const Json& a,Combatant& c){ const Json* p=a.isObject()?a.find("dir"):nullptr; if(!p||!p->isArray()||p->size()!=3) return; double v[3]; for(int i=0;i<3;i++){ if(!p->at(i).isNumber()) return; v[i]=p->at(i).asNumber(); if(!std::isfinite(v[i])||std::fabs(v[i])>1e6) return; }
  const Vec3 d=normalize({(float)v[0],(float)v[1],(float)v[2]}); if(length(d)>.5f) c.aimDir=d; }
void registerRoyaleInventoryActions(Editor& ed){
  Editor* e=&ed;
  auto reg=[e](const char* id,const char* label,std::function<Json(Match&,Combatant&,const Json&)> fn){
    royaleReg(*e,id,label,[e,fn](const Json& a)->Json{ Match* m=royaleMatch(*e); if(!m) return fail("no match running"); if(m->phase!=MatchPhase::Playing) return fail("match is not in the playing phase");
      if(m->human<0||m->human>=(int)m->c.size()) return fail("no human player"); Combatant& c=m->c[m->human]; if(c.state!=CState::Alive) return fail("player is not alive"); return fn(*m,c,a); }); };
  reg("royale.fire","Fire",[e](Match& m,Combatant& c,const Json& a){ bool down; if(!boolArg(a,"down",down)) return fail("'down' (bool) required"); dirArg(a,c); c.firing=down; if(down) weaponFire(*e,m,m.human); return okj(); });
  reg("royale.aim","Aim",[](Match&,Combatant& c,const Json& a){ bool on; if(!boolArg(a,"on",on)) return fail("'on' (bool) required"); dirArg(a,c); c.aiming=on; return okj(); });
  reg("royale.reload","Reload",[e](Match& m,Combatant&,const Json&){ return okj(weaponReload(*e,m,m.human)); });
  reg("royale.switch","Switch weapon",[e](Match& m,Combatant&,const Json& a){ int s; if(!numArg(a,"slot",0,kWeaponSlots-1,s)) return fail("'slot' 0.."+std::to_string(kWeaponSlots-1)+" required"); return okj(invSwitch(*e,m,m.human,s)); });
  reg("royale.pickup","Pickup",[e](Match& m,Combatant& c,const Json& a){ int g=-1; if(a.isObject()&&a.has("index")){ if(!numArg(a,"index",0,1<<20,g)) return fail("'index' must be a non-negative number"); } else g=lootNearest(m,c.pos,kReach); if(g<0||g>=(int)m.items.size()) return okj(false); return okj(invPickup(*e,m,m.human,g)); });
  reg("royale.use","Use item",[e](Match& m,Combatant&,const Json& a){ int k=-1,r=0; const Json* kp=a.isObject()?a.find("kind"):nullptr;
    if(kp&&kp->isString()){ const std::string s=kp->asString(); k=s=="heal"?(int)ItemKind::Heal:s=="gadget"?(int)ItemKind::Gadget:s=="ammo"?(int)ItemKind::Ammo:s=="weapon"?(int)ItemKind::Weapon:-1; } else if(!numArg(a,"kind",0,(int)ItemKind::Attachment,k)) k=-1;
    if(k<0) return fail("'kind' (heal|gadget|ammo|weapon or ItemKind number) required"); if(a.has("ref")&&!numArg(a,"ref",0,1000,r)) return fail("'ref' must be a small non-negative number"); return okj(invUse(*e,m,m.human,k,r)); });
  reg("royale.drop","Drop",[e](Match& m,Combatant&,const Json& a){ int s; if(!numArg(a,"slot",0,13,s)) return fail("'slot' 0..13 required"); return okj(invDrop(*e,m,m.human,s)); });
  reg("royale.throw","Throw gadget",[e](Match& m,Combatant& c,const Json& a){ int g; const Json* p=a.isObject()?a.find("gadget"):nullptr; if(p&&p->isString()){ const std::string s=p->asString(); g=s=="frag"?0:s=="humo"?1:s=="flash"?2:s=="barrera"?3:-1; if(g<0) return fail("unknown gadget"); } else if(!numArg(a,"gadget",0,kGadgetTypes-1,g)) return fail("'gadget' 0..3 required"); dirArg(a,c); return okj(gadgetThrow(*e,m,m.human,g)); });
  reg("royale.crouch","Crouch",[](Match&,Combatant& c,const Json& a){ bool on; if(!boolArg(a,"on",on)) return fail("'on' (bool) required"); c.crouching=on; return okj(); });
  // jump works in every phase: leave the plane / toggle the parachute (handled below, needs the plane/air states) or hop on the ground
  royaleReg(ed,"royale.jump","Jump / parachute",[e](const Json&)->Json{ Match* m=royaleMatch(*e); if(!m||m->human<0||m->human>=(int)m->c.size()) return fail("no match running"); Combatant& c=m->c[m->human];
    switch(c.state){ case CState::InPlane: return okj(dropJump(*e,*m,m->human)); case CState::Falling: dropChute(*e,*m,m->human,true); return okj(); case CState::Gliding: dropChute(*e,*m,m->human,false); return okj();
      case CState::Alive: e->playerJump(); return okj(); default: return fail("cannot jump now"); } });
}
} }
