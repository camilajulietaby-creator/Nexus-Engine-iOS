#pragma once
// Test doubles for the Royale modules G02 does not own. Each block defines EVERY symbol of one module's translation unit, so the linker never pulls the real
// (stub or finished) module into the test binary: the G02 modules are tested in isolation against known tables and spies. Include in exactly one TU per test.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include <cstdio>
#include <cstring>
namespace nx::editor { namespace royale {
struct Spy { int shots=0, impacts=0, explosions=0, smokes=0, sfx=0, corpses=0, dropStart=0, zoneInit=0, lootBuild=0, botsSpawn=0, squadInit=0, metaEnd=0, ticks[8]={0,0,0,0,0,0,0,0}; std::vector<std::string> order; std::vector<int> corpseWho; int lastImpactSurface=-1; bool jumpOk=true; };
inline Spy& spy(){ static Spy s; return s; }
#ifdef RM_FX
void fxShot(Editor&,Match&,int,Vec3,Vec3,Vec3,bool){ spy().shots++; } void fxImpact(Editor&,Vec3,Vec3,int s){ spy().impacts++; spy().lastImpactSurface=s; } void fxExplosion(Editor&,Vec3,float){ spy().explosions++; } void fxSmoke(Editor&,Vec3,float,float){ spy().smokes++; }
void sfx(Editor&,const char*,Vec3,float){ spy().sfx++; } void fxTick(Editor&,Match&,float){ spy().order.push_back("fx"); }
#endif
#ifdef RM_LOOT
// 0..11 weapons, 12..16 ammo (30 rounds each), 17..19 heal (15/60/25 hp), 20..22 armor lv1..3, 23..25 helmet lv1..3, 26..29 gadgets
inline const ItemDef* itemTable(int i){ static std::vector<ItemDef> t; if(t.empty()){ int id=0; auto add=[&](const char* k,ItemKind kd,int amt,int ref){ t.push_back(ItemDef{id++,k,k,kd,Rarity::Common,amt,1.f,ref,""}); };
    static const char* wk[12]={"w0","w1","w2","w3","w4","w5","w6","w7","w8","w9","w10","w11"}; for(int w=0;w<12;w++) add(wk[w],ItemKind::Weapon,1,w);
    static const char* ak[5]={"a0","a1","a2","a3","a4"}; for(int a=0;a<5;a++) add(ak[a],ItemKind::Ammo,30,a); add("h0",ItemKind::Heal,15,0); add("h1",ItemKind::Heal,60,1); add("h2",ItemKind::Heal,25,2);
    add("ar1",ItemKind::Armor,40,1); add("ar2",ItemKind::Armor,60,2); add("ar3",ItemKind::Armor,80,3); add("he1",ItemKind::Helmet,20,1); add("he2",ItemKind::Helmet,30,2); add("he3",ItemKind::Helmet,40,3);
    add("g0",ItemKind::Gadget,1,0); add("g1",ItemKind::Gadget,1,1); add("g2",ItemKind::Gadget,1,2); add("g3",ItemKind::Gadget,1,3); } return i>=0&&i<(int)t.size()?&t[i]:nullptr; }
const ItemDef* itemDef(int i){ return itemTable(i); } int itemCount(){ int n=0; while(itemTable(n)) n++; return n; } int itemByKey(const char* k){ for(int i=0;itemTable(i);i++) if(k&&std::strcmp(itemTable(i)->key,k)==0) return i; return -1; }
void lootBuild(Editor&,Match&){ spy().lootBuild++; } void lootTick(Editor&,Match&,float){ spy().order.push_back("loot"); }
int lootSpawn(Editor&,Match& m,Vec3 pos,int item,int amount){ if(!itemTable(item)||amount<=0) return -1; GroundItem g; g.item=item; g.amount=amount; g.pos=pos; m.items.push_back(g); return (int)m.items.size()-1; }
void lootDropCorpse(Editor&,Match&,int who){ spy().corpses++; spy().corpseWho.push_back(who); }
int lootNearest(const Match& m,Vec3 p,float maxDist){ int best=-1; float bd=maxDist; for(int i=0;i<(int)m.items.size();i++){ if(!m.items[i].alive) continue; const float d=length(m.items[i].pos-p); if(d<=bd){ bd=d; best=i; } } return best; }
#endif
#ifdef RM_CORE
void dropStart(Editor&,Match& m){ spy().dropStart++; m.plane.active=true; m.plane.length=100.f; m.plane.end={100,0,0}; } void dropTick(Editor&,Match&,float){ spy().order.push_back("drop"); }
bool dropJump(Editor&,Match& m,int who){ if(!spy().jumpOk||who<0||who>=(int)m.c.size()) return false; m.c[who].state=CState::Falling; return true; } void dropChute(Editor&,Match&,int,bool){}
static const ZonePhase kZ{60.f,30.f,50.f,1.f};
void zoneInit(Editor&,Match&){ spy().zoneInit++; } void zoneTick(Editor&,Match&,float){ spy().order.push_back("zone"); } float zoneDistOutside(const Match&,Vec3){ return -1.f; } const ZonePhase& zonePhaseDef(int){ return kZ; } int zonePhaseCount(){ return 1; }
void botsSpawn(Editor&,Match&){ spy().botsSpawn++; } void botsTick(Editor&,Match&,float){ spy().order.push_back("bots"); }
void squadInit(Editor&,Match&){ spy().squadInit++; } void squadTick(Editor&,Match&,float){ spy().order.push_back("squad"); } bool reviveStart(Editor&,Match&,int,int){ return false; } void registerRoyaleSquadActions(Editor&){}
void metaOnMatchEnd(Editor&,const Match&){ spy().metaEnd++; } Json metaStatus(Editor&){ return Json::object(); } void registerRoyaleMetaActions(Editor&){}
Json hudStatus(Editor&,const Match&){ Json j=Json::object(); j.set("hudMarker",true); return j; } void hudMerge(Editor&,const Match&,Json&){} void registerRoyaleHudActions(Editor&){}
#endif
} }

// ---- shared test helpers ----
struct Env { MockDevice dev; nx::Renderer renderer{dev}; nx::AssetManagerDesc d{false,false,4,{}}; nx::AssetManager am{renderer,d}; nx::Scene scene; nx::World world{scene,renderer,am}; nx::editor::Editor ed{world}; };
namespace nx::editor { namespace royale {
inline Match arena(int n){ Match m; m.phase=MatchPhase::Playing; m.c.resize(n); for(int i=0;i<n;i++){ Combatant& c=m.c[i]; c.id=i; c.team=i; c.state=CState::Alive; c.human=i==0; c.bot=i!=0; } m.human=0; m.aliveCount=n; return m; }
inline void giveWeapon(Combatant& c,int slot,int wid,int mag,int reserve){ c.inv.weapon[slot]=wid; c.inv.mag[slot]=mag; const WeaponDef* d=weaponDef(wid); if(d) c.inv.ammo[(int)d->ammo]=reserve; c.inv.active=slot; }
inline Vec3 chestDir(const Combatant& from,const Combatant& to,float y=.9f){ return normalize(Vec3{to.pos.x-from.pos.x,to.pos.y+y-(from.pos.y+1.6f),to.pos.z-from.pos.z}); }
inline uint64_t fnv(uint64_t h,const void* p,size_t n){ const unsigned char* b=(const unsigned char*)p; for(size_t i=0;i<n;i++){ h^=b[i]; h*=1099511628211ULL; } return h; }
inline uint64_t hashMatch(const Match& m){ uint64_t h=1469598103934665603ULL; for(const Event& e:m.events){ int t=(int)e.type; h=fnv(h,&t,4); h=fnv(h,&e.a,4); h=fnv(h,&e.b,4); h=fnv(h,&e.value,4); h=fnv(h,&e.t,4); h=fnv(h,&e.extra,4); }
  for(const KillFeedEntry& k:m.feed){ h=fnv(h,k.text.data(),k.text.size()); h=fnv(h,&k.t,4); } for(const Combatant& c:m.c){ h=fnv(h,&c.hp,4); int s=(int)c.state; h=fnv(h,&s,4); h=fnv(h,&c.kills,4); h=fnv(h,&c.placement,4); } h=fnv(h,&m.rng,8); return h; }
} }
