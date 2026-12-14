// Madero Royale core (R01, implemented by G02): match lifecycle Lobby -> Plane -> (Falling/Gliding) -> Playing -> Ended, win condition, royale.match.* actions,
// royale.status json, Editor hooks. Deterministic: the only randomness is frand(Match&) seeded from MatchConfig::seed.
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
namespace nx::editor {
struct Editor::RoyaleGame { royale::Match m; };
namespace royale {
static std::map<const Editor*,std::weak_ptr<Match>>& registry(){ static std::map<const Editor*,std::weak_ptr<Match>> r; return r; }
}
void royale::royaleReg(Editor& ed,const char* id,const char* label,std::function<Json(const Json&)> fn){ Action a; a.id=id; a.label=label; a.menu="Royale"; a.run=std::move(fn); ed.registerAction(std::move(a)); }
royale::Match* royale::royaleMatch(Editor& ed){ auto it=registry().find(&ed); if(it==registry().end()) return nullptr; auto g=it->second.lock(); if(!g||g->phase==MatchPhase::Idle) return nullptr; return g.get(); }
void Editor::royaleFrame(float dt,bool run){
  if(!royale_) return; royale::Match& m=royale_->m; if(m.phase==royale::MatchPhase::Idle) return;
  if(!run){ if(dt<=0.f) royale::matchStop(*this,m); return; }
  if(m.human>=0&&m.human<(int)m.c.size()&&m.c[m.human].human&&m.c[m.human].state==royale::CState::Alive&&rig_&&rig_->active()){   // the PlayerRig drives the human: position, facing and aim = camera forward
    royale::Combatant& h=m.c[m.human]; const Vec3 f=rig_->feet(); const Vec3 prev=h.pos; h.pos=f; if(dt>0.f) h.vel=(f-prev)*(1.f/dt); h.yaw=rig_->heading(); h.obj=rig_->objectId(); h.aimDir=normalize(rig_->camera().forward()); }
  royale::matchTick(*this,m,dt); }
void Editor::royaleMergeHud(Json& layout){ if(!royale_||royale_->m.phase==royale::MatchPhase::Idle) return; royale::hudMerge(*this,royale_->m,layout); }
namespace royale {
static Json fail(const std::string& e){ Json j=Json::object(); j.set("ok",false); j.set("error",e); return j; }
static bool optNum(const Json& a,const char* k,double lo,double hi,double& out,std::string& err){ const Json* p=a.find(k); if(!p||p->isNull()) return true; if(!p->isNumber()||!std::isfinite(p->asNumber())||p->asNumber()<lo||p->asNumber()>hi){ err=std::string("'")+k+"' must be a number in ["+std::to_string((long long)lo)+","+std::to_string((long long)hi)+"]"; return false; } out=p->asNumber(); return true; }
static bool optBool(const Json& a,const char* k,bool& out,std::string& err){ const Json* p=a.find(k); if(!p||p->isNull()) return true; if(!p->isBool()){ err=std::string("'")+k+"' must be a boolean"; return false; } out=p->asBool(); return true; }
}
void Editor::registerRoyaleActions(){
  royale_=std::make_shared<RoyaleGame>(); royale::registry()[this]=std::shared_ptr<royale::Match>(royale_,&royale_->m); std::weak_ptr<RoyaleGame> wg=royale_; Editor* self=this;
  using namespace royale;
  royaleReg(*this,"royale.match.start","Start Royale match",[self,wg](const Json& a)->Json{ auto g=wg.lock(); if(!g) return fail("no game");
    if(!a.isObject()&&!a.isNull()) return fail("arguments must be an object"); const Json args=a.isObject()?a:Json::object(); MatchConfig cfg; double seed=1,bots=cfg.bots,dif=cfg.difficulty,sq=cfg.squadSize,zs=cfg.zoneSpeed; std::string err; bool ok=true;
    ok=ok&&optNum(args,"seed",0,4294967295.0,seed,err)&&optNum(args,"bots",0,kMaxCombatants-1,bots,err)&&optNum(args,"difficulty",0,2,dif,err)&&optNum(args,"squadSize",1,2,sq,err)&&optNum(args,"zoneSpeed",.25,4,zs,err)
       &&optBool(args,"lootBoost",cfg.lootBoost,err)&&optBool(args,"fastDrop",cfg.fastDrop,err); if(!ok) return fail(err);
    cfg.seed=(uint32_t)seed; cfg.bots=(int)bots; cfg.difficulty=(int)dif; cfg.squadSize=(int)sq; cfg.zoneSpeed=(float)zs;
    if(g->m.phase!=MatchPhase::Idle) matchStop(*self,g->m); matchStart(*self,g->m,cfg); Json j=Json::object(); j.set("ok",true); j.set("seed",(uint64_t)cfg.seed); j.set("total",(int)g->m.c.size()); return j; });
  royaleReg(*this,"royale.match.stop","Stop Royale match",[self,wg](const Json&)->Json{ auto g=wg.lock(); if(!g) return fail("no game"); const bool was=g->m.phase!=MatchPhase::Idle; if(was) matchStop(*self,g->m); Json j=Json::object(); j.set("ok",true); j.set("wasRunning",was); return j; });
  royaleReg(*this,"royale.match.status","Royale status",[self,wg](const Json&)->Json{ auto g=wg.lock(); if(!g) return fail("no game"); Json j=matchStatus(*self,g->m); g->m.events.clear(); return j; });
  royaleReg(*this,"royale.status","Royale status",[self,wg](const Json&)->Json{ auto g=wg.lock(); if(!g) return fail("no game"); Json j=matchStatus(*self,g->m); g->m.events.clear(); return j; });
  royale::registerRoyaleInventoryActions(*this); royale::registerRoyaleSquadActions(*this); royale::registerRoyaleMetaActions(*this); royale::registerRoyaleHudActions(*this);
}
namespace royale {
static bool inGame(const Combatant& c){ return c.state==CState::Alive||c.state==CState::Downed||c.state==CState::InPlane||c.state==CState::Falling||c.state==CState::Gliding; }
static void recount(Match& m){ int n=0; for(const Combatant& c:m.c) if(inGame(c)) n++; m.aliveCount=n; }
void matchStart(Editor& ed,Match& m,const MatchConfig& in){
  if(m.phase!=MatchPhase::Idle) matchStop(ed,m);
  MatchConfig cfg=in; cfg.bots=std::max(0,std::min(cfg.bots,kMaxCombatants-1)); cfg.difficulty=std::max(0,std::min(cfg.difficulty,2)); cfg.squadSize=std::max(1,std::min(cfg.squadSize,2));
  if(!(cfg.zoneSpeed>=.25f&&cfg.zoneSpeed<=4.f)) cfg.zoneSpeed=1.f;
  m=Match(); m.cfg=cfg; m.phase=MatchPhase::Lobby; m.rng=((uint64_t)cfg.seed+1ULL)*0x9E3779B97F4A7C15ULL|1ULL; frand(m); frand(m); m.human=0;
  ObjectId pl=0; for(ObjectId id:ed.world().allIds()){ const Object* o=ed.world().find(id); if(o&&o->player.has_value()){ pl=id; break; } }
  const int n=1+cfg.bots; m.c.resize(n);
  for(int i=0;i<n;i++){ Combatant& c=m.c[i]; c.id=i; c.human=i==0; c.bot=i!=0; c.team=cfg.squadSize>1?i/cfg.squadSize:i; c.squadId=cfg.squadSize>1?c.team:-1; c.state=CState::InPlane; c.difficulty=cfg.difficulty; c.obj=i==0?pl:0; c.hp=c.hpMax=100.f; }
  mapCollect(ed,m); m.phase=MatchPhase::Plane; dropStart(ed,m); zoneInit(ed,m); lootBuild(ed,m); botsSpawn(ed,m); squadInit(ed,m); recount(m); }
void matchStop(Editor& ed,Match& m){
  if(m.phase==MatchPhase::Idle&&m.c.empty()) return; World& w=ed.world();
  for(const Combatant& c:m.c) if(!c.human&&c.obj&&w.contains(c.obj)) w.destroy(c.obj);
  for(const GroundItem& g:m.items) if(g.obj&&w.contains(g.obj)) w.destroy(g.obj);
  if(ed.playerRig()) ed.playerRig()->setSpeedScale(1.f); m=Match(); }
static void finish(Editor& ed,Match& m,int winner){
  m.phase=MatchPhase::Ended; m.endT=m.time; m.winnerTeam=winner; recount(m); const Combatant& h=m.c[m.human]; m.humanWon=winner>=0&&h.team==winner;
  for(Combatant& c:m.c) if(c.team==winner&&c.placement==0) c.placement=1;
  if(m.humanWon) pushEvent(m,EventType::Win,m.human,-1,(float)h.kills,0,h.pos);
  metaOnMatchEnd(ed,m); }
void matchTick(Editor& ed,Match& m,float dt){
  if((m.phase!=MatchPhase::Plane&&m.phase!=MatchPhase::Playing)||!(dt>0.f)||!std::isfinite(dt)||m.c.empty()) return; dt=std::min(dt,.25f); m.time+=dt;
  dropTick(ed,m,dt); zoneTick(ed,m,dt); weaponTick(ed,m,dt); combatTick(ed,m,dt); gadgetsTick(ed,m,dt); botsTick(ed,m,dt); lootTick(ed,m,dt); squadTick(ed,m,dt); fxTick(ed,m,dt);
  if(m.phase==MatchPhase::Plane&&m.human>=0&&m.human<(int)m.c.size()){ const CState s=m.c[m.human].state; if(s!=CState::Waiting&&s!=CState::InPlane&&s!=CState::Falling&&s!=CState::Gliding) m.phase=MatchPhase::Playing; }
  if(m.phase==MatchPhase::Playing&&m.human>=0&&m.human<(int)m.c.size()) invAutoPickup(ed,m,m.human);
  recount(m);
  if(m.phase==MatchPhase::Playing){ std::vector<int> teams; for(const Combatant& c:m.c) if(inGame(c)&&std::find(teams.begin(),teams.end(),c.team)==teams.end()) teams.push_back(c.team);
    if(teams.size()<=1){ int win=-1; if(teams.size()==1) win=teams[0]; else { float best=-1.f; for(const Combatant& c:m.c) if(c.diedAt>best){ best=c.diedAt; win=c.team; } } finish(ed,m,win); } } }

static const char* stateName(CState s){ switch(s){ case CState::Waiting: return "waiting"; case CState::InPlane: return "plane"; case CState::Falling: return "falling"; case CState::Gliding: return "gliding"; case CState::Alive: return "alive"; case CState::Downed: return "downed"; default: return "dead"; } }
static const char* rarityName(Rarity r){ switch(r){ case Rarity::Common: return "common"; case Rarity::Uncommon: return "uncommon"; case Rarity::Rare: return "rare"; default: return "epic"; } }
static Json vec2(const char* a,float x,const char* b,float z){ Json j=Json::object(); j.set(a,x); j.set(b,z); return j; }
Json matchStatus(Editor& ed,const Match& m){
  Json j=Json::object(); j.set("ok",true);
  if(m.phase==MatchPhase::Idle||m.c.empty()||m.human<0||m.human>=(int)m.c.size()){ j.set("phase","idle"); return j; }
  const Combatant& h=m.c[m.human]; const char* ph=m.phase==MatchPhase::Lobby?"lobby":m.phase==MatchPhase::Plane?"plane":m.phase==MatchPhase::Playing?"playing":"ended";
  j.set("phase",ph); j.set("t",m.time); j.set("alive",m.aliveCount); j.set("total",(int)m.c.size()); j.set("kills",h.kills); j.set("placement",h.placement);
  Json me=Json::object(); me.set("hp",h.hp); me.set("hpMax",h.hpMax); me.set("armor",h.inv.armorHp); me.set("helmet",h.inv.helmetHp); me.set("armorLevel",h.inv.armorLevel); me.set("helmetLevel",h.inv.helmetLevel); me.set("state",stateName(h.state));
  me.set("x",h.pos.x); me.set("y",h.pos.y); me.set("z",h.pos.z); me.set("yaw",h.yaw); Json ws=Json::array();
  for(int s=0;s<kWeaponSlots;s++){ const WeaponDef* d=weaponDef(h.inv.weapon[s]); Json w=Json::object(); if(d){ w.set("key",d->key); w.set("name",d->name); w.set("rarity",rarityName(d->rarity)); w.set("mag",h.inv.mag[s]); w.set("magSize",d->mag); w.set("ammoReserve",h.inv.ammo[(int)d->ammo]); } else { w.set("key",""); w.set("name",""); w.set("rarity","common"); w.set("mag",0); w.set("magSize",0); w.set("ammoReserve",0); } ws.push(w); }
  me.set("weapons",ws); me.set("active",h.inv.active);
  Json heal=Json::object(); heal.set("venda",h.inv.heal[0]); heal.set("botiquin",h.inv.heal[1]); heal.set("mate",h.inv.heal[2]); me.set("heal",heal);
  Json gad=Json::object(); gad.set("frag",h.inv.gadget[0]); gad.set("humo",h.inv.gadget[1]); gad.set("flash",h.inv.gadget[2]); gad.set("barrera",h.inv.gadget[3]); me.set("gadgets",gad);
  float rl=0.f; if(h.reloadLeft>0.f){ const WeaponDef* d=weaponDef(h.inv.active>=0&&h.inv.active<kWeaponSlots?h.inv.weapon[h.inv.active]:-1); if(d&&d->reloadSec>0.f) rl=std::max(0.f,std::min(1.f,1.f-h.reloadLeft/d->reloadSec)); }
  static const float useSec[kHealTypes]={2.f,5.f,4.f}; float us=0.f; if(h.useLeft>0.f&&h.useItem>=0&&h.useItem<kHealTypes) us=std::max(0.f,std::min(1.f,1.f-h.useLeft/useSec[h.useItem]));
  me.set("reloading",rl); me.set("using",us); j.set("me",me);
  Json z=Json::object(); const Zone& zn=m.zone; z.set("cx",zn.center.x); z.set("cz",zn.center.z); z.set("r",zn.radius); z.set("nextCx",zn.nextCenter.x); z.set("nextCz",zn.nextCenter.z); z.set("nextR",zn.nextRadius);
  float left=0.f; const int pc=zonePhaseCount(); if(pc>0){ const ZonePhase& zp=zonePhaseDef(std::max(0,std::min(zn.phase,pc-1))); left=std::max(0.f,(zn.shrinking?zp.shrinkSec:zp.waitSec)-zn.phaseT); }
  z.set("secsLeft",left); z.set("shrinking",zn.shrinking); z.set("phase",zn.phase); z.set("dmg",zn.dmgPerSec); j.set("zone",z);
  Json pl=Json::object(); const PlanePath& pp=m.plane; Vec3 dir=normalize(pp.end-pp.start); const float travel=std::min(pp.speed*pp.t,pp.length); pl.set("x",pp.start.x+dir.x*travel); pl.set("z",pp.start.z+dir.z*travel); pl.set("dirX",dir.x); pl.set("dirZ",dir.z); pl.set("active",pp.active); pl.set("canJump",pp.active&&h.state==CState::InPlane); j.set("plane",pl);
  Json near=Json::array(); { std::vector<std::pair<float,int>> v; for(int i=0;i<(int)m.items.size();i++){ const GroundItem& g=m.items[i]; if(!g.alive) continue; const float d=length(g.pos-h.pos); if(d<=3.f) v.push_back({d,i}); } std::sort(v.begin(),v.end());
    for(size_t k=0;k<v.size()&&k<8;k++){ const GroundItem& g=m.items[v[k].second]; const ItemDef* d=itemDef(g.item); Json n=Json::object(); n.set("index",v[k].second); n.set("key",d?d->key:""); n.set("name",d?d->name:""); n.set("rarity",d?rarityName(d->rarity):"common"); n.set("dist",v[k].first); near.push(n); } }
  j.set("nearby",near);
  Json fd=Json::array(); { const size_t from=m.feed.size()>5?m.feed.size()-5:0; for(size_t i=from;i<m.feed.size();i++){ Json e=Json::object(); e.set("t",m.feed[i].t); e.set("text",m.feed[i].text); fd.push(e); } } j.set("feed",fd);
  Json evs=Json::array(); for(const Event& e:m.events){ Json x=Json::object(); x.set("type",(int)e.type); x.set("a",e.a); x.set("b",e.b); x.set("value",e.value); x.set("extra",e.extra); x.set("x",e.pos.x); x.set("y",e.pos.y); x.set("z",e.pos.z); x.set("t",e.t); evs.push(x); } j.set("events",evs);
  Json cp=Json::object(); cp.set("yaw",h.yaw); j.set("compass",cp);
  Json mm=Json::object(); mm.set("size",std::max(m.map.mapMax.x-m.map.mapMin.x,m.map.mapMax.z-m.map.mapMin.z)); Json mk=Json::array(); { Json me2=vec2("x",h.pos.x,"z",h.pos.z); me2.set("kind","me"); mk.push(me2); for(int i=0;i<(int)m.c.size();i++) if(i!=m.human&&m.c[i].team==h.team&&inGame(m.c[i])){ Json t=vec2("x",m.c[i].pos.x,"z",m.c[i].pos.z); t.set("kind","mate"); mk.push(t); } } mm.set("markers",mk); j.set("minimap",mm);
  if(h.state==CState::Dead&&m.phase==MatchPhase::Playing){ int t=-1; if(h.lastAttacker>=0&&h.lastAttacker<(int)m.c.size()&&inGame(m.c[h.lastAttacker])) t=h.lastAttacker; for(int i=0;t<0&&i<(int)m.c.size();i++) if(inGame(m.c[i])) t=i;
    if(t>=0){ Json sp=Json::object(); sp.set("id",t); sp.set("x",m.c[t].pos.x); sp.set("y",m.c[t].pos.y); sp.set("z",m.c[t].pos.z); sp.set("hp",m.c[t].hp); j.set("spectate",sp); } }
  if(m.phase==MatchPhase::Ended||h.state==CState::Dead){ const bool won=m.phase==MatchPhase::Ended&&m.humanWon; const int pl2=won?1:h.placement; Json r=Json::object(); r.set("won",won); r.set("placement",pl2); r.set("kills",h.kills);
    r.set("xp",h.kills*25+std::max(0,(int)m.c.size()-pl2)*5+(won?100:0)); r.set("coins",h.kills*5+std::max(0,(int)m.c.size()-pl2)+(won?50:0)); j.set("result",r); }
  const Json hud=hudStatus(ed,m); if(hud.isObject()) for(const auto& kv:hud.members()) if(kv.first!="ok") j.set(kv.first,kv.second);
  return j; }
} }
