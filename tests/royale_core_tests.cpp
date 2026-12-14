// Madero Royale core tests (G02): lifecycle, tick order, win condition, royale.status schema, hostile royale.match.* arguments, determinism, 30-combatant headless simulation.
// Other modules are test doubles (tests/royale_g02_mocks.h); weapons/combat/gadgets/inventory are the real implementations.
#define RM_FX
#define RM_LOOT
#define RM_CORE
#include "royale_g02_mocks.h"
#include <cmath>
#include <limits>
#include <set>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
static bool near(float a,float b,float e=.01f){ return std::fabs(a-b)<=e; }
static Json start(Editor& ed,int seed,int bots,int squad=1){ Json a=Json::object(); a.set("seed",seed); a.set("bots",bots); a.set("squadSize",squad); return ed.perform("royale.match.start",a); }
static void hasKeys(const Json& j,std::initializer_list<const char*> ks){ for(const char* k:ks){ if(!j.has(k)) std::printf("  missing key '%s'\n",k); CHECK(j.has(k)); } }
static void lifecycle(Env& e){
  Editor& ed=e.ed; CHECK(royaleMatch(ed)==nullptr); Json st=ed.perform("royale.status",Json::object()); CHECK(st["ok"].asBool()&&st["phase"].asString()=="idle");
  const int d0=spy().dropStart; Json r=start(ed,42,10); CHECK(r["ok"].asBool()&&r["total"].asInt()==11); Match* m=royaleMatch(ed); CHECK(m!=nullptr); if(!m) return;
  CHECK(m->phase==MatchPhase::Plane&&m->cfg.seed==42u&&m->cfg.bots==10&&(int)m->c.size()==11&&m->human==0&&m->c[0].human&&!m->c[0].bot);
  CHECK(spy().dropStart==d0+1&&spy().zoneInit>=1&&spy().lootBuild>=1&&spy().botsSpawn>=1&&spy().squadInit>=1);
  std::set<int> teams; for(int i=0;i<11;i++){ const Combatant& c=m->c[i]; CHECK(c.id==i&&c.state==CState::InPlane&&near(c.hp,100.f)&&c.team==i&&c.squadId==-1&&c.placement==0&&c.kills==0); if(i) CHECK(c.bot&&c.difficulty==1); teams.insert(c.team); } CHECK(teams.size()==11); CHECK(m->aliveCount==11);
  // duo
  start(ed,1,5,2); m=royaleMatch(ed); CHECK(m->c[0].team==0&&m->c[1].team==0&&m->c[2].team==1&&m->c[5].team==2&&m->c[1].squadId==0);
  // restart replaces the match; stop removes it and its objects
  ObjectId bot=ed.world().create("Bot test"), item=ed.world().create("Item test"), human=ed.world().create("Hero"); start(ed,7,3); m=royaleMatch(ed); m->c[1].obj=bot; m->c[0].obj=human; GroundItem g; g.obj=item; m->items.push_back(g);
  r=ed.perform("royale.match.stop",Json::object()); CHECK(r["ok"].asBool()&&r["wasRunning"].asBool()); CHECK(royaleMatch(ed)==nullptr); CHECK(!ed.world().contains(bot)&&!ed.world().contains(item)&&ed.world().contains(human));
  r=ed.perform("royale.match.stop",Json::object()); CHECK(r["ok"].asBool()&&!r["wasRunning"].asBool());
  st=ed.perform("royale.status",Json::object()); CHECK(st["phase"].asString()=="idle");
}
static void args(Env& e){
  Editor& ed=e.ed; const double nan=std::numeric_limits<double>::quiet_NaN(), inf=std::numeric_limits<double>::infinity();
  auto bad=[&](const char* k,Json v){ Json a=Json::object(); a.set(k,v); Json r=ed.perform("royale.match.start",a); CHECK(!r["ok"].asBool()&&r["error"].isString()); CHECK(royaleMatch(ed)==nullptr); };
  for(const char* k:{"seed","bots","difficulty","squadSize","zoneSpeed"}){ bad(k,Json("x")); bad(k,Json(nan)); bad(k,Json(inf)); bad(k,Json(-inf)); bad(k,Json(1e300)); bad(k,Json(-1e300)); bad(k,Json(true)); bad(k,Json::array()); bad(k,Json::object()); }
  bad("bots",Json(-1)); bad("bots",Json(64)); bad("difficulty",Json(3)); bad("difficulty",Json(-1)); bad("squadSize",Json(0)); bad("squadSize",Json(3)); bad("zoneSpeed",Json(0)); bad("zoneSpeed",Json(5)); bad("seed",Json(-1)); bad("seed",Json(4294967296.0)); bad("lootBoost",Json("yes")); bad("fastDrop",Json(1));
  for(Json v:{Json(5),Json("a"),Json(true),Json::array()}){ Json r=ed.perform("royale.match.start",v); CHECK(!r["ok"].asBool()); CHECK(royaleMatch(ed)==nullptr); }
  Json r=ed.perform("royale.match.start",Json()); CHECK(r["ok"].asBool()&&r["total"].asInt()==30); ed.perform("royale.match.stop",Json::object());   // null arguments = defaults (29 bots)
  Json a=Json::object(); a.set("seed",4294967295.0); a.set("bots",63); a.set("difficulty",2); a.set("squadSize",2); a.set("zoneSpeed",4); a.set("lootBoost",true); a.set("fastDrop",true); a.set("unknown",5); r=ed.perform("royale.match.start",a); CHECK(r["ok"].asBool()&&r["total"].asInt()==64);
  Match* m=royaleMatch(ed); CHECK(m&&m->cfg.difficulty==2&&m->c[63].difficulty==2&&m->cfg.lootBoost&&m->cfg.fastDrop); ed.perform("royale.match.stop",Json::object());
  // direct calls clamp
  Match mm; MatchConfig cfg; cfg.bots=1000; cfg.difficulty=-4; cfg.squadSize=9; cfg.zoneSpeed=NAN; matchStart(ed,mm,cfg); CHECK((int)mm.c.size()==kMaxCombatants&&mm.cfg.difficulty==0&&mm.cfg.squadSize==2&&mm.cfg.zoneSpeed==1.f);
  cfg.bots=-5; matchStart(ed,mm,cfg); CHECK(mm.c.size()==1); matchStop(ed,mm); CHECK(mm.phase==MatchPhase::Idle&&mm.c.empty()); matchStop(ed,mm);
}
static void tickOrder(Env& e){
  Match m; MatchConfig cfg; cfg.bots=3; matchStart(e.ed,m,cfg); spy().order.clear(); matchTick(e.ed,m,.1f);
  const std::vector<std::string> want={"drop","zone","bots","loot","squad","fx"}; CHECK(spy().order==want); CHECK(near(m.time,.1f));
  for(float dt:{-1.f,0.f,(float)NAN,(float)INFINITY}){ spy().order.clear(); matchTick(e.ed,m,dt); CHECK(spy().order.empty()&&near(m.time,.1f)); }
  matchTick(e.ed,m,1000.f); CHECK(near(m.time,.35f)); CHECK(m.phase==MatchPhase::Plane);                        // dt clamps to 0.25 s, still in the plane while the human is aboard
  m.c[0].state=CState::Falling; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Plane); m.c[0].state=CState::Gliding; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Plane);
  m.c[0].state=CState::Alive; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing); for(int i=1;i<4;i++) m.c[i].state=CState::Alive; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing&&m.aliveCount==4);
  Match idle; spy().order.clear(); matchTick(e.ed,idle,1.f); CHECK(spy().order.empty()); Match empty; empty.phase=MatchPhase::Playing; matchTick(e.ed,empty,1.f);
}
static Match live(Env& e,int bots,int squad=1){ Match m; MatchConfig cfg; cfg.bots=bots; cfg.squadSize=squad; matchStart(e.ed,m,cfg); for(Combatant& c:m.c) c.state=CState::Alive; matchTick(e.ed,m,.1f); return m; }
static void winCondition(Env& e){
  { Match m=live(e,3); CHECK(m.phase==MatchPhase::Playing); const int me0=spy().metaEnd; eliminate(e.ed,m,3,0,0); eliminate(e.ed,m,2,1,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing&&m.aliveCount==2);
    eliminate(e.ed,m,1,0,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Ended&&m.humanWon&&m.winnerTeam==0&&m.c[0].placement==1&&m.c[0].kills==2&&m.c[1].placement==2&&m.c[2].placement==3&&m.c[3].placement==4);
    CHECK(spy().metaEnd==me0+1); const float t=m.time; matchTick(e.ed,m,1.f); CHECK(near(m.time,t)&&spy().metaEnd==me0+1); int wins=0,loses=0; for(const Event& ev:m.events){ wins+=ev.type==EventType::Win; loses+=ev.type==EventType::Lose; } CHECK(wins==1&&loses==0); CHECK(near(m.endT,t)); }
  { Match m=live(e,2); eliminate(e.ed,m,0,1,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing); CHECK(m.c[0].placement==3); eliminate(e.ed,m,1,2,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Ended&&!m.humanWon&&m.winnerTeam==2&&m.c[2].placement==1&&m.c[2].kills==1);
    int wins=0,loses=0; for(const Event& ev:m.events){ wins+=ev.type==EventType::Win; loses+=ev.type==EventType::Lose; } CHECK(wins==0&&loses==1); }
  { Match m=live(e,2); m.time=10.f; m.c[1].state=CState::Dead; m.c[1].diedAt=11.f; m.c[2].state=CState::Dead; m.c[2].diedAt=12.f; m.c[0].state=CState::Dead; m.c[0].diedAt=9.f; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Ended&&m.winnerTeam==2); }   // everyone dead: last to die wins
  { Match m=live(e,3,2); eliminate(e.ed,m,2,0,0); eliminate(e.ed,m,3,0,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Ended&&m.humanWon&&m.winnerTeam==0&&m.c[1].placement==1); }                         // duo: the team wins
  { Match m=live(e,5,2); eliminate(e.ed,m,0,2,0); eliminate(e.ed,m,1,2,0); matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing); CHECK(m.c[0].placement==3&&m.c[1].placement==3); }
  { Match m=live(e,1); m.c[1].state=CState::Downed; matchTick(e.ed,m,.1f); CHECK(m.phase==MatchPhase::Playing); }                                                                                          // downed still counts as alive
}
static void statusSchema(Env& e){
  Editor& ed=e.ed; start(ed,5,5); Match* m=royaleMatch(ed); Json j=ed.perform("royale.status",Json::object());
  hasKeys(j,{"ok","phase","t","alive","total","kills","placement","me","zone","plane","nearby","feed","events","compass","minimap"}); CHECK(j["phase"].asString()=="plane"&&j["total"].asInt()==6&&j["alive"].asInt()==6&&j["hudMarker"].asBool());
  const Json& me=j["me"]; hasKeys(me,{"hp","hpMax","armor","helmet","state","x","y","z","yaw","weapons","active","heal","gadgets","reloading","using"}); CHECK(me["state"].asString()=="plane"&&me["weapons"].size()==2&&me["heal"].has("venda")&&me["heal"].has("botiquin")&&me["heal"].has("mate")&&me["gadgets"].has("frag")&&me["gadgets"].has("humo")&&me["gadgets"].has("flash")&&me["gadgets"].has("barrera"));
  hasKeys(j["zone"],{"cx","cz","r","nextCx","nextCz","nextR","secsLeft","shrinking","phase","dmg"}); hasKeys(j["plane"],{"x","z","dirX","dirZ","active","canJump"}); CHECK(j["plane"]["active"].asBool()&&j["plane"]["canJump"].asBool()); hasKeys(j["minimap"],{"size","markers"}); CHECK(!j.has("result")&&!j.has("spectate"));
  m->phase=MatchPhase::Playing; m->c[0].state=CState::Alive; m->c[0].pos={3,1,4}; giveWeapon(m->c[0],0,4,17,90); m->c[0].inv.heal[1]=2; m->c[0].inv.gadget[2]=3; m->c[0].inv.armorLevel=2; m->c[0].inv.armorHp=33.f; m->c[0].reloadLeft=1.1f; m->time=61.5f; m->c[0].kills=2;
  { GroundItem g; g.item=12; g.amount=5; g.pos={4,1,4}; m->items.push_back(g); GroundItem far; far.item=13; far.amount=1; far.pos={50,0,0}; m->items.push_back(far); GroundItem gone; gone.item=14; gone.pos={3,1,4}; gone.alive=false; m->items.push_back(gone); }
  for(int i=0;i<8;i++) pushEvent(*m,EventType::Ping,0,-1,(float)i); KillFeedEntry k; for(int i=0;i<7;i++){ k.t=(float)i; k.text="feed "+std::to_string(i); m->feed.push_back(k); }
  j=ed.perform("royale.status",Json::object()); CHECK(j["phase"].asString()=="playing"&&near(j["t"].asFloat(),61.5f)&&j["kills"].asInt()==2); const Json& me2=j["me"]; CHECK(me2["state"].asString()=="alive"&&near(me2["x"].asFloat(),3.f)&&near(me2["armor"].asFloat(),33.f));
  CHECK(me2["weapons"].at(0)["key"].asString()=="fusil_puente"&&me2["weapons"].at(0)["mag"].asInt()==17&&me2["weapons"].at(0)["magSize"].asInt()==30&&me2["weapons"].at(0)["ammoReserve"].asInt()==90&&me2["weapons"].at(0)["rarity"].asString()=="rare"&&me2["weapons"].at(1)["name"].asString().empty());
  CHECK(me2["heal"]["botiquin"].asInt()==2&&me2["gadgets"]["flash"].asInt()==3); CHECK(near(me2["reloading"].asFloat(),1.f-1.1f/2.2f,.01f)); CHECK(j["nearby"].size()==1&&j["nearby"].at(0)["index"].asInt()==0&&near(j["nearby"].at(0)["dist"].asFloat(),1.f)); CHECK(j["feed"].size()==5&&j["feed"].at(4)["text"].asString()=="feed 6"&&j["feed"].at(0)["text"].asString()=="feed 2");
  CHECK(j["events"].size()>=8); j=ed.perform("royale.status",Json::object()); CHECK(j["events"].size()==0);                                  // events are drained by the status poll
  m->c[0].state=CState::Dead; m->c[0].placement=4; m->c[0].lastAttacker=2; m->c[2].state=CState::Alive; m->c[3].state=CState::Alive; m->c[1].state=CState::Dead; j=ed.perform("royale.status",Json::object());
  CHECK(j["spectate"]["id"].asInt()==2&&j.has("result")&&!j["result"]["won"].asBool()&&j["result"]["placement"].asInt()==4&&j["result"]["kills"].asInt()==2&&j["result"]["xp"].asInt()>0);
  m->c[2].state=CState::Dead; m->c[3].state=CState::Dead; m->c[4].state=CState::Dead; m->c[5].state=CState::Dead; m->c[0].state=CState::Alive; matchTick(ed,*m,.1f); j=ed.perform("royale.status",Json::object());
  CHECK(j["phase"].asString()=="ended"&&j["result"]["won"].asBool()&&j["result"]["placement"].asInt()==1&&j["result"]["coins"].asInt()>=50&&!j.has("spectate"));
  ed.perform("royale.match.stop",Json::object());
}
static const int N=30;
static uint64_t simulate(Env& e,uint32_t seed,bool check,float* endTime=nullptr){
  Match m; MatchConfig cfg; cfg.seed=seed; cfg.bots=N-1; matchStart(e.ed,m,cfg);
  for(int i=0;i<N;i++){ Combatant& c=m.c[i]; c.state=CState::Alive; c.pos={(float)(frand(m)*60.f),0.f,(float)(frand(m)*60.f)}; giveWeapon(c,0,4+(int)(frand(m)*3.f)%3,30,200); c.inv.armorLevel=(int)(frand(m)*4.f)%4; c.inv.armorHp=c.inv.armorLevel*30.f; c.inv.heal[1]=1; }
  uint64_t h=1469598103934665603ULL; int steps=0;
  for(;steps<6000&&m.phase!=MatchPhase::Ended;steps++){
    for(int i=0;i<N;i++){ Combatant& c=m.c[i]; if(c.state!=CState::Alive) continue; int best=-1; float bd=1e9f; for(int j=0;j<N;j++) if(j!=i&&m.c[j].state==CState::Alive){ const float d=length(m.c[j].pos-c.pos); if(d<bd){ bd=d; best=j; } }
      if(best>=0){ c.aimDir=chestDir(c,m.c[best]); c.firing=true; c.aiming=true; } else c.firing=false; if(c.hp<40.f&&c.inv.heal[1]>0&&c.useLeft<=0.f) healStart(e.ed,m,i,1); }
    matchTick(e.ed,m,.05f); h=fnv(h,&m.rng,8); h^=hashMatch(m); m.events.clear();
    if(check) for(const Combatant& c:m.c){ CHECK(std::isfinite(c.hp)&&std::isfinite(c.pos.x)&&std::isfinite(c.aimDir.x)&&c.hp>=0.f&&c.hp<=100.f); } }
  if(endTime) *endTime=m.time;
  if(check){ CHECK(m.phase==MatchPhase::Ended); CHECK(m.winnerTeam>=0); std::set<int> pl; int kills=0,dead=0; for(const Combatant& c:m.c){ pl.insert(c.placement); kills+=c.kills; dead+=c.state==CState::Dead; CHECK(c.placement>=1&&c.placement<=N); }
    CHECK((int)pl.size()==N); CHECK(*pl.begin()==1&&*pl.rbegin()==N); CHECK(kills==N-1&&dead==N-1&&(int)m.feed.size()>=N-1); CHECK(m.aliveCount==1); int winners=0; for(const Combatant& c:m.c) if(c.state!=CState::Dead){ winners++; CHECK(c.placement==1&&c.team==m.winnerTeam); } CHECK(winners==1);
    CHECK(m.humanWon==(m.c[0].state!=CState::Dead)); for(const KillFeedEntry& f:m.feed) CHECK(f.victim>=0&&f.victim<N&&f.killer>=0&&f.killer!=f.victim&&!f.text.empty()); }
  return h^hashMatch(m); }
static void headless(Env& e){ float t=0.f; const uint64_t a=simulate(e,11,true,&t); std::printf("  30-combatant simulation ended at t=%.1f s\n",t); const uint64_t b=simulate(e,11,false); const uint64_t c=simulate(e,12,true); CHECK(a==b); CHECK(a!=c); }
int main(){ Env e; lifecycle(e); args(e); tickOrder(e); winCondition(e); statusSchema(e); headless(e);
  if(fails){ std::printf("ROYALE CORE TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE CORE TESTS PASSED\n"); return 0; }
