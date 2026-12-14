// Madero Royale combat tests (G02): hand-computed damage/armor/helmet math, down/revive/death, kill feed, placement, healing, hostile input, fuzz invariants.
#define RM_FX
#define RM_LOOT
#include "royale_g02_mocks.h"
#include <cmath>
#include <random>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
static bool near(float a,float b,float e=.001f){ return std::fabs(a-b)<=e; }
static void armorMath(Env& e){
  { Match m=arena(2); m.c[1].inv.armorLevel=2; m.c[1].inv.armorHp=50.f; damage(e.ed,m,1,24.f,false,0,4); CHECK(near(m.c[1].hp,88.f)); CHECK(near(m.c[1].inv.armorHp,38.f)); CHECK(m.c[1].inv.armorLevel==2); CHECK(near(m.c[0].damageDealt,12.f)); }   // 24*0.5 absorbed
  { Match m=arena(2); m.c[1].inv.armorLevel=1; m.c[1].inv.armorHp=100.f; damage(e.ed,m,1,40.f,false,0,4); CHECK(near(m.c[1].hp,72.f)); CHECK(near(m.c[1].inv.armorHp,88.f)); }                                  // 30 %
  { Match m=arena(2); m.c[1].inv.armorLevel=3; m.c[1].inv.armorHp=100.f; damage(e.ed,m,1,40.f,false,0,4); CHECK(near(m.c[1].hp,88.f)&&near(m.c[1].inv.armorHp,72.f)); }                  // 70 % absorbed: 28 taken by armor, 12 to hp
  { Match m=arena(2); m.c[1].inv.armorLevel=3; m.c[1].inv.armorHp=5.f; damage(e.ed,m,1,40.f,false,0,4); CHECK(near(m.c[1].hp,65.f)); CHECK(m.c[1].inv.armorLevel==0&&near(m.c[1].inv.armorHp,0.f)); }               // armor breaks: 5 absorbed, 35 through
  { Match m=arena(2); damage(e.ed,m,1,24.f,true,0,4); CHECK(near(m.c[1].hp,52.f)); }                                                                                                                       // head x2.0 no helmet
  { Match m=arena(2); m.c[1].inv.helmetLevel=1; m.c[1].inv.helmetHp=100.f; m.c[1].inv.armorLevel=3; m.c[1].inv.armorHp=100.f; damage(e.ed,m,1,24.f,true,0,4); CHECK(near(m.c[1].hp,100.f-33.6f)); CHECK(near(m.c[1].inv.helmetHp,85.6f)); CHECK(near(m.c[1].inv.armorHp,100.f)); }   // 48*0.3 absorbed by the helmet only
  { Match m=arena(2); m.c[1].inv.helmetLevel=2; m.c[1].inv.helmetHp=10.f; damage(e.ed,m,1,24.f,true,0,4); CHECK(near(m.c[1].hp,100.f-38.f)); CHECK(m.c[1].inv.helmetLevel==0); }                                   // helmet breaks
  { Match m=arena(2); damage(e.ed,m,1,10.f,true,0,-5); CHECK(near(m.c[1].hp,80.f)); damage(e.ed,m,1,10.f,true,0,999); CHECK(near(m.c[1].hp,60.f)); }                                                      // unknown weapon: default head x2
  { Match m=arena(2); m.c[1].inv.armorLevel=3; m.c[1].inv.armorHp=100.f; damage(e.ed,m,1,10.f,false,-1,-1); CHECK(near(m.c[1].hp,90.f)); CHECK(near(m.c[1].inv.armorHp,100.f)); damage(e.ed,m,1,10.f,false,-1,-2); CHECK(near(m.c[1].hp,80.f)); }   // zone/fall: true damage
  { Match m=arena(2); m.c[1].inv.armorLevel=2; m.c[1].inv.armorHp=100.f; damage(e.ed,m,1,40.f,false,0,-100); CHECK(near(m.c[1].hp,80.f)); }                                                            // grenade: armor applies
  { Match m=arena(2); damage(e.ed,m,1,10.f,false,1,4); CHECK(near(m.c[1].hp,90.f)); CHECK(m.c[1].kills==0&&near(m.c[1].damageDealt,0.f)); CHECK(m.c[1].lastAttacker==-1); }                              // self damage: no credit
  { Match m=arena(2); m.c[1].team=m.c[0].team; damage(e.ed,m,1,10.f,false,0,4); CHECK(near(m.c[1].hp,100.f)); }                                                                                              // no friendly fire
  { Match m=arena(2); damage(e.ed,m,1,10.f,false,0,4); CHECK(m.c[1].lastAttacker==0&&near(m.c[1].lastHitAt,m.time)); }
}
static void killTests(Env& e){
  Match m=arena(4); m.time=12.5f; damage(e.ed,m,3,120.f,false,0,4); CHECK(m.c[3].state==CState::Dead&&near(m.c[3].hp,0.f)); CHECK(m.c[0].kills==1); CHECK(m.c[3].placement==4); CHECK(near(m.c[3].diedAt,12.5f)); CHECK(m.aliveCount==3);
  CHECK(m.feed.size()==1&&m.feed[0].killer==0&&m.feed[0].victim==3&&m.feed[0].weapon==4&&!m.feed[0].head&&near(m.feed[0].t,12.5f)); CHECK(m.feed[0].text.find("Fusil Puente")!=std::string::npos&&m.feed[0].text.find("Jugador")!=std::string::npos&&m.feed[0].text.find("Bot 03")!=std::string::npos);
  CHECK(spy().corpses==1&&spy().corpseWho.back()==3);
  int kills=0; for(const Event& ev:m.events) if(ev.type==EventType::Kill&&ev.a==0&&ev.b==3) kills++; CHECK(kills==1);
  damage(e.ed,m,3,50.f,false,0,4); CHECK(m.c[0].kills==1&&m.feed.size()==1&&spy().corpses==1);                                       // dead victims take no damage, no second kill
  damage(e.ed,m,2,200.f,true,1,5); CHECK(m.c[2].placement==3&&m.c[1].kills==1&&m.feed.back().head);
  eliminate(e.ed,m,1,0,0); CHECK(m.c[1].placement==2&&m.c[0].kills==2); eliminate(e.ed,m,1,0,0); CHECK(m.c[0].kills==2);        // idempotent
  CHECK(m.c[0].placement==0&&m.aliveCount==1);
  { Match z=arena(3); damage(e.ed,z,1,500.f,false,-1,-1); CHECK(z.feed.back().text.find("la tormenta")!=std::string::npos&&z.c[1].state==CState::Dead&&z.c[0].kills==0); }   // zone death
  { Match z=arena(3); damage(e.ed,z,1,500.f,false,1,-100); CHECK(z.c[1].kills==0&&z.feed.back().text.find("se eliminó")!=std::string::npos); }                                // grenade suicide
}
static void duoTests(Env& e){
  auto duo=[&](){ Match m=arena(4); m.cfg.squadSize=2; for(int i=0;i<4;i++) m.c[i].team=i/2; m.c[0].pos={0,0,0}; m.c[1].pos={1,0,0}; return m; };
  { Match m=duo(); damage(e.ed,m,1,500.f,false,2,4); CHECK(m.c[1].state==CState::Downed&&near(m.c[1].hp,50.f)&&m.c[0].kills==0&&m.c[2].kills==0); CHECK(m.aliveCount==4); int d=0; for(const Event& ev:m.events) if(ev.type==EventType::Down) d++; CHECK(d==1);
    combatTick(e.ed,m,10.f); CHECK(near(m.c[1].hp,30.f,.01f));
    m.c[1].reviver=0; for(int i=0;i<40;i++) combatTick(e.ed,m,.1f); CHECK(m.c[1].state==CState::Downed); for(int i=0;i<15;i++) combatTick(e.ed,m,.1f); CHECK(m.c[1].state==CState::Alive&&near(m.c[1].hp,30.f)); bool rv=false; for(const Event& ev:m.events) if(ev.type==EventType::Revive) rv=true; CHECK(rv); }
  { Match m=duo(); damage(e.ed,m,1,500.f,false,2,4); m.c[1].reviver=0; m.c[0].pos={50,0,0}; combatTick(e.ed,m,1.f); CHECK(m.c[1].reviver==-1&&near(m.c[1].reviveProgress,0.f)); }                  // out of reach: no progress
  { Match m=duo(); damage(e.ed,m,1,500.f,false,2,4); damage(e.ed,m,1,60.f,false,2,4); CHECK(m.c[1].state==CState::Dead&&m.c[2].kills==1&&m.c[1].placement==2); }                      // finishing a downed player
  { Match m=duo(); damage(e.ed,m,1,500.f,false,2,4); for(int i=0;i<300;i++) combatTick(e.ed,m,.1f); CHECK(m.c[1].state==CState::Dead&&m.c[1].lastAttacker==2); CHECK(m.feed.back().text.find("hemorragia")!=std::string::npos); }   // bleeds out in 25 s
  { Match m=duo(); damage(e.ed,m,0,500.f,false,2,4); damage(e.ed,m,1,500.f,false,2,4); CHECK(m.c[0].state==CState::Downed&&m.c[1].state==CState::Dead&&m.c[1].placement==2); }   // last mate cannot be downed: dies
  { Match solo=arena(3); damage(e.ed,solo,1,500.f,false,2,4); CHECK(solo.c[1].state==CState::Dead); }                                                                          // solo: no down
}
static void healTests(Env& e){
  { Match m=arena(1); m.c[0].hp=50.f; m.c[0].inv.heal[0]=2; CHECK(healStart(e.ed,m,0,0)); CHECK(near(m.c[0].useLeft,2.f)); CHECK(!healStart(e.ed,m,0,0)); combatTick(e.ed,m,1.f); CHECK(near(m.c[0].hp,50.f)&&m.c[0].inv.heal[0]==2); combatTick(e.ed,m,1.05f); CHECK(near(m.c[0].hp,65.f)&&m.c[0].inv.heal[0]==1&&m.c[0].useLeft==0.f); }
  { Match m=arena(1); m.c[0].hp=70.f; m.c[0].inv.heal[0]=2; CHECK(healStart(e.ed,m,0,0)); combatTick(e.ed,m,2.1f); CHECK(near(m.c[0].hp,75.f)); CHECK(!healStart(e.ed,m,0,0)); CHECK(m.c[0].inv.heal[0]==1); }   // bandage caps at 75
  { Match m=arena(1); m.c[0].hp=40.f; m.c[0].inv.heal[1]=1; CHECK(healStart(e.ed,m,0,1)); CHECK(near(m.c[0].useLeft,5.f)); combatTick(e.ed,m,5.1f); CHECK(near(m.c[0].hp,100.f)&&m.c[0].inv.heal[1]==0); }                      // 40+60 capped at 100
  { Match m=arena(1); m.c[0].hp=30.f; m.c[0].inv.heal[2]=1; CHECK(healStart(e.ed,m,0,2)); for(int i=0;i<20;i++) combatTick(e.ed,m,.1f); CHECK(near(m.c[0].hp,42.5f,.05f)&&m.c[0].inv.heal[2]==1); for(int i=0;i<21;i++) combatTick(e.ed,m,.1f); CHECK(near(m.c[0].hp,55.f,.05f)&&m.c[0].inv.heal[2]==0); }   // +25 over 4 s
  { Match m=arena(1); m.c[0].hp=50.f; m.c[0].inv.heal[1]=1; healStart(e.ed,m,0,1); m.c[0].sprinting=true; combatTick(e.ed,m,.1f); CHECK(m.c[0].useLeft==0.f&&m.c[0].inv.heal[1]==1&&near(m.c[0].hp,50.f)); }          // running cancels, item kept
  { Match m=arena(1); m.c[0].hp=50.f; m.c[0].inv.heal[1]=1; healStart(e.ed,m,0,1); damage(e.ed,m,0,500.f,false,-1,-1); combatTick(e.ed,m,6.f); CHECK(m.c[0].inv.heal[1]==1&&m.c[0].state==CState::Dead&&m.c[0].useLeft==0.f); }
  { Match m=arena(1); m.c[0].hp=100.f; m.c[0].inv.heal[1]=1; CHECK(!healStart(e.ed,m,0,1)); m.c[0].hp=50.f; m.c[0].inv.heal[1]=0; CHECK(!healStart(e.ed,m,0,1)); m.c[0].inv.heal[1]=1; m.c[0].reloadLeft=1.f; CHECK(!healStart(e.ed,m,0,1)); m.c[0].reloadLeft=0.f; m.c[0].state=CState::Downed; CHECK(!healStart(e.ed,m,0,1)); }
  { Match m=arena(1); m.c[0].hp=50.f; for(int t:{-1,3,99,1<<30,-(1<<30)}) CHECK(!healStart(e.ed,m,0,t)); CHECK(!healStart(e.ed,m,-1,0)); CHECK(!healStart(e.ed,m,5,0)); }
}
static void hostile(Env& e){
  Match m=arena(3); for(float a:{(float)NAN,(float)INFINITY,-(float)INFINITY,-5.f,0.f,-0.f}) damage(e.ed,m,1,a,false,0,4); CHECK(near(m.c[1].hp,100.f)&&m.feed.empty());
  damage(e.ed,m,-1,10.f,false,0,4); damage(e.ed,m,3,10.f,false,0,4); damage(e.ed,m,1<<30,10.f,false,0,4); damage(e.ed,m,-(1<<30),10.f,false,0,4); CHECK(m.c[0].damageDealt==0.f);
  damage(e.ed,m,1,10.f,false,99,4); CHECK(near(m.c[1].hp,90.f)&&m.c[1].lastAttacker==-1); damage(e.ed,m,1,10.f,false,-77,4); CHECK(near(m.c[1].hp,80.f));
  Match g=arena(3); g.phase=MatchPhase::Lobby; damage(e.ed,g,1,10.f,false,0,4); CHECK(near(g.c[1].hp,100.f)); g.phase=MatchPhase::Ended; damage(e.ed,g,1,10.f,false,0,4); CHECK(near(g.c[1].hp,100.f));
  Match f=arena(2); f.c[1].state=CState::Falling; damage(e.ed,f,1,10.f,false,0,4); CHECK(near(f.c[1].hp,100.f)); eliminate(e.ed,f,-3,0,0); eliminate(e.ed,f,9,0,0); eliminate(e.ed,f,1,55,0); CHECK(f.c[0].kills==0&&f.c[1].state==CState::Dead);
  Match h=arena(2); damage(e.ed,h,1,1e30f,false,0,4); CHECK(h.c[1].state==CState::Dead&&std::isfinite(h.c[0].damageDealt)); combatTick(e.ed,h,-1.f); combatTick(e.ed,h,(float)NAN); Match z=arena(0); combatTick(e.ed,z,1.f);
}
static void fuzz(Env& e){
  std::mt19937 rng(1234); for(int round=0;round<30;round++){ Match m=arena(8); m.cfg.squadSize=(round&1)?2:1; if(m.cfg.squadSize==2) for(int i=0;i<8;i++) m.c[i].team=i/2; m.time=0.f;
    for(int step=0;step<400;step++){ const int v=(int)(rng()%10)-1, a=(int)(rng()%10)-1, w=(int)(rng()%16)-3; const float amt=(float)(rng()%80)-5.f; m.time+=.05f;
      if(rng()%7==0){ Combatant& c=m.c[rng()%8]; c.inv.armorLevel=rng()%4; c.inv.armorHp=(float)(rng()%100); c.inv.helmetLevel=rng()%4; c.inv.helmetHp=(float)(rng()%60); c.inv.heal[rng()%3]=2; }
      if(rng()%9==0) healStart(e.ed,m,rng()%8,rng()%3); if(rng()%11==0){ Combatant& c=m.c[rng()%8]; if(c.state==CState::Downed) c.reviver=(int)(rng()%8); }
      damage(e.ed,m,v,amt,(rng()&1)!=0,a,w); combatTick(e.ed,m,.05f);
      int alive=0,kills=0,k2=0; for(const Combatant& c:m.c){ CHECK(std::isfinite(c.hp)&&c.hp<=c.hpMax+1e-3f&&c.hp>=0.f); CHECK(c.inv.armorHp>=0.f&&c.inv.helmetHp>=0.f);
        CHECK(c.state!=CState::Dead||c.hp==0.f); CHECK(c.inv.heal[0]>=0&&c.inv.heal[1]>=0&&c.inv.heal[2]>=0); if(c.state==CState::Alive||c.state==CState::Downed) alive++; kills+=c.kills; }
      for(const Event& ev:m.events) if(ev.type==EventType::Kill&&ev.a>=0&&ev.a!=ev.b) k2++; CHECK(m.aliveCount==alive); CHECK(kills==k2); } 
    int dead=0; std::vector<int> pl; for(const Combatant& c:m.c) if(c.state==CState::Dead){ dead++; pl.push_back(c.placement); } CHECK((int)m.feed.size()>=dead&&dead<=8); for(int p:pl) CHECK(p>=1&&p<=8); } }
int main(){ Env e; armorMath(e); killTests(e); duoTests(e); healTests(e); hostile(e); fuzz(e);
  if(fails){ std::printf("ROYALE COMBAT TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE COMBAT TESTS PASSED\n"); return 0; }
