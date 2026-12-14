// Madero Royale gadget tests (G02): table, throw rules, grenade falloff damage vs the explosion position, smoke, flash, barrier cover vs bullets, determinism, hostile input.
#define RM_FX
#define RM_LOOT
#include "royale_g02_mocks.h"
#include <cmath>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
static bool near(float a,float b,float e=.01f){ return std::fabs(a-b)<=e; }
static void run(Env& e,Match& m,float secs,float dt=.05f){ for(float t=0.f;t<secs;t+=dt){ m.time+=dt; gadgetsTick(e.ed,m,dt); } }
static const Event* findEv(const Match& m,EventType t,int extra=-99){ for(const Event& ev:m.events) if(ev.type==t&&(extra==-99||ev.extra==extra)) return &ev; return nullptr; }
static Match thrower(int n,int gadget,int count=3){ Match m=arena(n); m.c[0].inv.gadget[gadget]=count; m.c[0].aimDir={0,0,1}; return m; }
static void tableTests(){
  CHECK(gadgetDef(0)&&gadgetDef(1)&&gadgetDef(2)&&gadgetDef(3)); CHECK(!gadgetDef(-1)&&!gadgetDef(4)&&!gadgetDef(1<<30));
  for(int i=0;i<kGadgetTypes;i++){ const GadgetDef* d=gadgetDef(i); CHECK(d->id==i&&d->key&&d->name&&d->radius>0.f&&d->cooldownSec>0.f&&d->fuseSec>=0.f); }
  CHECK(near(gadgetDef(0)->damage,90.f)&&near(gadgetDef(0)->radius,6.f)&&near(gadgetDef(0)->fuseSec,2.5f)); CHECK(gadgetDef(1)->damage==0.f&&gadgetDef(1)->durationSec>0.f); CHECK(gadgetDef(2)->durationSec>0.f); CHECK(gadgetDef(3)->durationSec>0.f);
}
static void fragTests(Env& e){
  Match m=thrower(14,0); for(int i=1;i<14;i++){ m.c[i].pos={0.f,0.f,5.f+(float)i}; m.c[i].hp=m.c[i].hpMax=100.f; }   // victims along the throw line at z = 6..18, one per team
  CHECK(gadgetThrow(e.ed,m,0,0)); CHECK(m.c[0].inv.gadget[0]==2); CHECK(!gadgetThrow(e.ed,m,0,0)); CHECK(m.c[0].inv.gadget[0]==2);   // cooldown 1 s
  run(e,m,2.4f); CHECK(!findEv(m,EventType::Explosion)); for(int i=1;i<14;i++) CHECK(near(m.c[i].hp,100.f));                                    // fuse 2.5 s: nothing yet
  run(e,m,.2f); const Event* ex=findEv(m,EventType::Explosion); CHECK(ex!=nullptr); if(!ex) return; CHECK(spy().explosions==1&&near(ex->value,6.f)&&ex->a==0);
  int damaged=0; for(int i=1;i<14;i++){ const Combatant& v=m.c[i]; const float d=length(Vec3{v.pos.x,v.pos.y+.9f,v.pos.z}-ex->pos); const float expect=d<6.f?100.f-90.f*(1.f-d/6.f):100.f; CHECK(near(v.hp,expect<0.f?0.f:expect,.05f)); if(d<6.f) damaged++; }
  CHECK(damaged>=2); CHECK(ex->pos.z>8.f&&ex->pos.z<20.f&&near(ex->pos.y,.05f,.2f)&&near(ex->pos.x,0.f,.01f));
  // cooldown over: second grenade works; empty stock fails
  CHECK(gadgetThrow(e.ed,m,0,0)); m.c[0].inv.gadget[0]=0; m.time+=2.f; CHECK(!gadgetThrow(e.ed,m,0,0));
}
static void fragRules(Env& e){
  { Match m=thrower(3,0); m.c[1].pos={0,0,0}; m.c[1].team=0; m.c[2].pos={1.f,0,0}; gadgetThrow(e.ed,m,0,0); m.c[0].aimDir={0,0,1}; run(e,m,3.f); const Event* ex=findEv(m,EventType::Explosion); CHECK(ex); CHECK(near(m.c[1].hp,100.f));  CHECK(m.c[0].hp<=100.f); }   // teammate unharmed; owner can be hurt only by own blast
  { Match m=thrower(2,0); m.c[0].aimDir={0,1,0}; gadgetThrow(e.ed,m,0,0); run(e,m,3.f); CHECK(m.c[0].hp<100.f); CHECK(m.c[0].kills==0); }     // thrown straight up: lands on the owner, self damage, no kill credit
  { Match m=thrower(2,0); m.c[1].pos={0,0,16}; m.c[1].hp=5.f; for(int i=0;i<1;i++){} gadgetThrow(e.ed,m,0,0); run(e,m,3.f); const Event* ex=findEv(m,EventType::Explosion); CHECK(ex); if(ex&&length(Vec3{0.f,.9f,16.f}-ex->pos)<6.f){ CHECK(m.c[1].state==CState::Dead&&m.c[0].kills==1&&m.feed.back().text.find("Granada")!=std::string::npos); } }
  { Match m=thrower(2,0); m.c[1].pos={0,0,16}; gadgetThrow(e.ed,m,0,0); m.c[0].state=CState::Dead; run(e,m,3.f); CHECK(findEv(m,EventType::Explosion)); }   // thrown grenades still explode when the owner dies
}
static void smokeFlash(Env& e){
  { Match m=thrower(2,1); CHECK(gadgetThrow(e.ed,m,0,1)); run(e,m,.9f); CHECK(spy().smokes==0); run(e,m,.3f); CHECK(spy().smokes==1); CHECK(findEv(m,EventType::Gadget,1)); for(const Combatant& c:m.c) CHECK(near(c.hp,100.f)); run(e,m,15.f); CHECK(spy().smokes==1); }
  { Match m=thrower(3,2); m.c[1].pos={0,0,10}; m.c[2].pos={0,0,500}; const int before=spy().sfx; CHECK(gadgetThrow(e.ed,m,0,2)); run(e,m,1.4f); CHECK(m.c[1].reactionLeft==0.f); run(e,m,.3f); CHECK(spy().sfx>before);
    CHECK(findEv(m,EventType::Gadget,2)!=nullptr); const Event* f=findEv(m,EventType::Gadget,1); CHECK(m.c[2].reactionLeft==0.f); for(const Combatant& c:m.c) CHECK(near(c.hp,100.f));
    if(f){ const float d=length(Vec3{0.f,.9f,10.f}-f->pos); const float expect=d<12.f?4.f*(1.f-d/12.f):0.f; CHECK(near(m.c[1].reactionLeft,expect,.05f)); } }
}
static void barrierTests(Env& e){
  Match m=arena(2); m.c[0].inv.gadget[3]=2; m.c[0].aimDir={0,0,1}; m.c[1].pos={0,0,10}; m.c[1].aimDir={0,-.07f,-1}; m.c[1].aimDir=normalize(m.c[1].aimDir); giveWeapon(m.c[1],0,0,12,500); m.c[1].aiming=true;
  m.c[0].pos={0,0,0}; CHECK(gadgetThrow(e.ed,m,0,3)); CHECK(m.c[0].inv.gadget[3]==1); m.time+=.1f; gadgetsTick(e.ed,m,.1f);   // wall of 3 m x 0.3 m at z = 2.5 between them
  m.c[1].aimDir=chestDir(m.c[1],m.c[0]); int shots=0; while(m.c[0].hp==100.f&&shots<40){ m.c[1].fireCd=0.f; m.c[1].recoilNow=0.f; m.c[1].reloadLeft=0.f; m.c[1].inv.mag[0]=12; if(weaponFire(e.ed,m,1)) shots++; else break; if(shots==1) CHECK(near(m.c[0].hp,100.f)); }
  CHECK(shots==18); CHECK(near(m.c[0].hp,82.f));                                                                      // 300 hp / 18 per pistol shot = shots 1-16 chip it, the 17th breaks it (still blocked), the 18th goes through
  // second throw: new barrier expires after its 20 s duration, bullets then pass
  Match n=arena(2); n.c[0].inv.gadget[3]=1; n.c[0].aimDir={0,0,1}; n.c[1].pos={0,0,10}; giveWeapon(n.c[1],0,0,12,50); n.c[1].aimDir=chestDir(n.c[1],n.c[0]); gadgetThrow(e.ed,n,0,3);
  weaponFire(e.ed,n,1); CHECK(near(n.c[0].hp,100.f)); n.c[1].fireCd=0.f; n.c[1].recoilNow=0.f; run(e,n,21.f); n.c[1].fireCd=0.f; CHECK(weaponFire(e.ed,n,1)); CHECK(near(n.c[0].hp,82.f));
  // the wall does not block shots from behind/around: shooter beside the wall line
  Match o=arena(2); o.c[0].inv.gadget[3]=1; o.c[0].aimDir={0,0,1}; gadgetThrow(e.ed,o,0,3); o.c[1].pos={8,0,0}; giveWeapon(o.c[1],0,0,12,50); o.c[1].aimDir=chestDir(o.c[1],o.c[0]); weaponFire(e.ed,o,1); CHECK(near(o.c[0].hp,82.f));
}
static uint64_t sim(Env& e,uint32_t seed){ Match m=thrower(6,0,5); m.rng=seed; for(int i=1;i<6;i++) m.c[i].pos={(float)i-3.f,0.f,12.f+(float)i}; m.time=0.f; for(int t=0;t<400;t++){ if(t%25==0){ m.c[0].aimDir=normalize(Vec3{(float)((t/25)%3-1)*.2f,.1f,1.f}); gadgetThrow(e.ed,m,0,0); m.c[0].inv.gadget[0]=3; } m.time+=.05f; gadgetsTick(e.ed,m,.05f); } return hashMatch(m); }
static void hostile(Env& e){
  Match m=thrower(2,0);
  CHECK(!gadgetThrow(e.ed,m,-1,0)); CHECK(!gadgetThrow(e.ed,m,2,0)); CHECK(!gadgetThrow(e.ed,m,1<<30,0)); CHECK(!gadgetThrow(e.ed,m,0,-1)); CHECK(!gadgetThrow(e.ed,m,0,4)); CHECK(!gadgetThrow(e.ed,m,0,1<<30)); CHECK(!gadgetThrow(e.ed,m,0,-(1<<30)));
  CHECK(!gadgetThrow(e.ed,m,0,1)); CHECK(m.c[0].inv.gadget[0]==3);                                  // none in stock of type 1
  m.c[0].aimDir={0,0,0}; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].aimDir={NAN,0,1}; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].aimDir={INFINITY,1,0}; CHECK(!gadgetThrow(e.ed,m,0,0)); CHECK(m.c[0].inv.gadget[0]==3);
  m.c[0].aimDir={0,0,1}; m.c[0].state=CState::Downed; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].state=CState::InPlane; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].state=CState::Alive; m.phase=MatchPhase::Plane; CHECK(!gadgetThrow(e.ed,m,0,0)); m.phase=MatchPhase::Playing;
  m.c[0].useLeft=1.f; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].useLeft=0.f; m.c[0].inv.gadget[0]=-5; CHECK(!gadgetThrow(e.ed,m,0,0)); m.c[0].inv.gadget[0]=3;
  for(float dt:{-1.f,0.f,(float)NAN,(float)INFINITY}) gadgetsTick(e.ed,m,dt); Match z=arena(0); gadgetsTick(e.ed,z,1.f); CHECK(!findEv(m,EventType::Explosion));
  CHECK(gadgetThrow(e.ed,m,0,0)); CHECK(m.c[0].inv.gadget[0]==2);
}
int main(){ Env e; tableTests(); fragTests(e); fragRules(e); smokeFlash(e); barrierTests(e); const uint64_t a=sim(e,3), b=sim(e,3); CHECK(a==b); hostile(e);
  if(fails){ std::printf("ROYALE GADGETS TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE GADGETS TESTS PASSED\n"); return 0; }
