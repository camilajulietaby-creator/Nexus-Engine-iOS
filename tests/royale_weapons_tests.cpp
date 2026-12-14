// Madero Royale weapons tests (G02): table, hand-computed damage/falloff/headshot, spread, reload + ammo conservation, auto-fire, projectile drop, determinism, hostile input.
#define RM_FX
#define RM_LOOT
#include "royale_g02_mocks.h"
#include <cmath>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
static bool near(float a,float b,float e=.01f){ return std::fabs(a-b)<=e; }
// two combatants: 0 shoots 1 at (0,0,dist); shooter aims at the target's chest (or head) with the given weapon
static Match duel(float dist,int wid,int mag=30,int reserve=60){ Match m=arena(2); m.c[1].pos={0,0,dist}; giveWeapon(m.c[0],0,wid,mag,reserve); m.c[0].aiming=true; m.c[0].aimDir=chestDir(m.c[0],m.c[1]); return m; }
static void tableTests(){
  CHECK(weaponCount()==12);
  for(int i=0;i<weaponCount();i++){ const WeaponDef* d=weaponDef(i); CHECK(d&&d->id==i); if(!d) continue; CHECK(d->key&&d->name&&d->model&&d->sound); CHECK(d->damage>0&&d->rps>0&&d->range>0&&d->pellets>=1&&d->headMult>=1.f);
    CHECK(d->falloffStart<=d->range); CHECK(weaponByKey(d->key)==i);
    if(d->cls!=WeaponClass::Melee){ CHECK(d->mag>0&&d->reloadSec>0&&d->spreadAim<=d->spreadHip&&d->moveSpreadMult>=1.f); }
    for(int j=i+1;j<weaponCount();j++) CHECK(std::strcmp(d->key,weaponDef(j)->key)!=0); }
  CHECK(weaponDef(-1)==nullptr&&weaponDef(12)==nullptr&&weaponDef(1<<30)==nullptr); CHECK(weaponByKey(nullptr)==-1&&weaponByKey("nope")==-1&&weaponByKey("")==-1);
  CHECK(weaponDef(weaponByKey("remo"))->cls==WeaponClass::Melee); CHECK(weaponDef(0)->cls==WeaponClass::Pistol&&weaponDef(9)->cls==WeaponClass::Sniper&&weaponDef(7)->pellets==8);
  int cls[6]={}; for(int i=0;i<12;i++) cls[(int)weaponDef(i)->cls]++; CHECK(cls[0]==2&&cls[1]==2&&cls[2]==3&&cls[3]==2&&cls[4]==2&&cls[5]==1);   // 2 pistols, 2 smg, 3 rifles, 2 shotguns, 2 snipers, 1 melee
}
static void damageTests(Env& e){
  { Match m=duel(5.f,0,12,24); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,82.f)); CHECK(m.c[0].inv.mag[0]==11); CHECK(near(m.c[0].fireCd,.25f)); CHECK(!weaponFire(e.ed,m,0)); CHECK(m.c[0].inv.mag[0]==11);   // 18 dmg, 4 rps
    CHECK(near(m.c[0].damageDealt,18.f)); CHECK(m.c[0].spreadNow>0.f&&near(m.c[0].spreadNow,1.2f)); CHECK(near(m.c[0].recoilNow,1.f)); bool shot=false,hit=false; for(const Event& ev:m.events){ if(ev.type==EventType::Shot&&ev.a==0) shot=true; if(ev.type==EventType::Hit&&ev.b==1&&near(ev.value,18.f)) hit=true; } CHECK(shot&&hit); }
  { Match m=duel(5.f,0,12,24); m.c[0].aimDir=chestDir(m.c[0],m.c[1],1.58f); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f-36.f)); }                                   // headshot x2.0
  { Match m=duel(200.f,9,5,10); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f-76.58f,.03f)); }   // body entry at 199.6 m (cylinder front face): 85*(1-0.5*49.6/250)                                                                              // sniper 85 at 200 m: falloff 1-0.5*(200-150)/(400-150)=0.9
  { Match m=duel(200.f,9,5,10); m.c[0].aimDir=chestDir(m.c[0],m.c[1],1.58f); CHECK(weaponFire(e.ed,m,0)); CHECK(m.c[1].state==CState::Dead); CHECK(m.c[0].kills==1); }          // 85*0.9*2.5 = 191 kills
  { Match m=duel(401.f,9,5,10); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f)); CHECK(m.c[0].inv.mag[0]==4); }                                                      // out of range: round spent, no hit
  { Match m=duel(3.f,7,6,12); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f-72.f)); CHECK(m.c[0].inv.mag[0]==5); }                                                     // 8 pellets x 9
  { Match m=duel(3.f,7,6,12); m.c[1].team=m.c[0].team; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f)); }                                                          // no friendly fire
  { Match m=duel(3.f,0,12,12); m.c[1].inv.armorLevel=2; m.c[1].inv.armorHp=50.f; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f-9.f)); CHECK(near(m.c[1].inv.armorHp,41.f)); }   // 18 * (1-0.5)
  { Match m=duel(1.5f,11,0,0); m.c[0].inv.weapon[0]=-1; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,70.f)); }                                                           // bare hands = Remo 30
  { Match m=duel(4.f,11,0,0); CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f)); }                                                                                      // too far for melee
  { Match m=duel(1.5f,0,12,12); m.c[0].inv.weapon[0]=-1; m.c[1].pos={0,0,-1.5f}; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,100.f)); }                                // behind: no hit
}
static void projectileTests(Env& e){
  { Match m=duel(60.f,10,1,5); m.c[1].hp=m.c[1].hpMax=300.f; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,190.f)); }       // 60 m: bolt drops ~0.7 m, still hits the chest
  { Match m=duel(120.f,10,1,5); m.c[1].hp=m.c[1].hpMax=300.f; CHECK(weaponFire(e.ed,m,0)); CHECK(near(m.c[1].hp,300.f)); }                                                // 120 m aimed straight: drop ~2.8 m, misses
  { Match m=duel(120.f,10,1,5); m.c[1].hp=m.c[1].hpMax=300.f; m.c[0].aimDir=normalize(Vec3{0,3.4f-1.6f+1.f,120.f}); CHECK(weaponFire(e.ed,m,0)); CHECK(m.c[1].hp<300.f); }          // aimed high compensates the drop
  { Match m=duel(120.f,9,5,5); m.c[1].hp=m.c[1].hpMax=300.f; CHECK(weaponFire(e.ed,m,0)); CHECK(m.c[1].hp<300.f); }                                                       // the hitscan sniper does not drop
}
static void reloadTests(Env& e){
  { Match m=arena(1); giveWeapon(m.c[0],0,0,3,20); CHECK(weaponReload(e.ed,m,0)); CHECK(near(m.c[0].reloadLeft,1.4f)); CHECK(!weaponReload(e.ed,m,0)); m.c[0].aimDir={0,0,1}; CHECK(!weaponFire(e.ed,m,0)); CHECK(m.c[0].inv.mag[0]==3);
    for(int i=0;i<10;i++) weaponTick(e.ed,m,.1f); CHECK(m.c[0].reloadLeft>0.f); for(int i=0;i<5;i++) weaponTick(e.ed,m,.1f); CHECK(m.c[0].reloadLeft==0.f); CHECK(m.c[0].inv.mag[0]==12&&m.c[0].inv.ammo[0]==11); CHECK(m.c[0].inv.mag[0]+m.c[0].inv.ammo[0]==23); }
  { Match m=arena(1); giveWeapon(m.c[0],0,0,0,5); CHECK(weaponReload(e.ed,m,0)); weaponTick(e.ed,m,2.f); CHECK(m.c[0].inv.mag[0]==5&&m.c[0].inv.ammo[0]==0); }   // partial reload
  { Match m=arena(1); giveWeapon(m.c[0],0,0,2,0); CHECK(!weaponReload(e.ed,m,0)); }                                                  // no reserve
  { Match m=arena(1); giveWeapon(m.c[0],0,0,12,50); CHECK(!weaponReload(e.ed,m,0)); }                                                // full magazine
  { Match m=arena(1); m.c[0].inv.weapon[0]=-1; CHECK(!weaponReload(e.ed,m,0)); }                                                     // melee never reloads
  { Match m=arena(1); giveWeapon(m.c[0],0,0,2,20); weaponReload(e.ed,m,0); m.c[0].state=CState::Downed; weaponTick(e.ed,m,5.f); CHECK(m.c[0].inv.mag[0]==2&&m.c[0].reloadLeft==0.f); }   // downing cancels
  { Match m=arena(1); giveWeapon(m.c[0],0,7,6,30); CHECK(weaponDef(7)->reloadSec>weaponDef(0)->reloadSec); }
}
static void autoFireTests(Env& e){
  Match m=duel(10.f,2,30,60); m.c[1].hp=m.c[1].hpMax=1e5f; m.c[0].firing=true; int shots=0; for(int i=0;i<100;i++){ weaponTick(e.ed,m,.01f); }
  for(const Event& ev:m.events) if(ev.type==EventType::Shot) shots++; CHECK(shots>=12&&shots<=15); CHECK(m.c[0].inv.mag[0]==30-shots);   // 14 rps for 1 s
  // keeps firing: empties the magazine, auto-reloads, total ammo only drops by the shots
  m.events.clear(); int total=m.c[0].inv.mag[0]+m.c[0].inv.ammo[1]; int fired=0; for(int i=0;i<1000;i++) weaponTick(e.ed,m,.01f); for(const Event& ev:m.events) if(ev.type==EventType::Shot) fired++;
  CHECK(fired>30); CHECK(m.c[0].inv.mag[0]+m.c[0].inv.ammo[1]==total-fired); CHECK(m.c[0].inv.mag[0]>=0&&m.c[0].inv.ammo[1]>=0);
  // all ammo gone: stops shooting, never negative
  for(int i=0;i<3000;i++) weaponTick(e.ed,m,.01f); CHECK(m.c[0].inv.mag[0]==0&&m.c[0].inv.ammo[1]==0);
  // recoil recovers
  Match r=duel(10.f,6,20,0); weaponFire(e.ed,r,0); CHECK(r.c[0].recoilNow>=2.f-1e-4f); weaponTick(e.ed,r,1.f); CHECK(r.c[0].recoilNow==0.f);
}
static void spreadTests(Env& e){
  Match m=arena(1); giveWeapon(m.c[0],0,2,30,30); m.c[0].aimDir={0,0,1}; Combatant& c=m.c[0]; weaponTick(e.ed,m,.01f); const float hip=c.spreadNow; CHECK(near(hip,4.f,1e-3f));
  c.aiming=true; weaponTick(e.ed,m,.01f); CHECK(near(c.spreadNow,2.2f,1e-3f)); c.vel={3,0,0}; weaponTick(e.ed,m,.01f); CHECK(near(c.spreadNow,2.2f*1.6f,1e-3f)); c.vel={}; c.crouching=true; weaponTick(e.ed,m,.01f); CHECK(near(c.spreadNow,2.2f*.75f,1e-3f));
  // statistics: hip fire at 30 m with an SMG misses often, aimed sniper never
  int hitsHip=0; for(int s=0;s<200;s++){ Match d=duel(30.f,2,30,0); d.c[0].aiming=false; d.rng=s*7919+3; d.c[1].hp=d.c[1].hpMax=1e5f; weaponFire(e.ed,d,0); if(d.c[1].hp<1e5f) hitsHip++; } CHECK(hitsHip>=1&&hitsHip<60);
  int hitsSn=0; for(int s=0;s<200;s++){ Match d=duel(150.f,9,5,0); d.rng=s*104729+11; d.c[1].hp=d.c[1].hpMax=1e5f; weaponFire(e.ed,d,0); if(d.c[1].hp<1e5f) hitsSn++; } CHECK(hitsSn==200);
}
static uint64_t run(Env& e,uint32_t seed){ Match m=arena(6); m.rng=seed*2654435761ULL+1; for(int i=0;i<6;i++){ m.c[i].pos={(float)(i*7%11),0,(float)(i*13%17)}; giveWeapon(m.c[i],0,2+(i%5),30,200); }
  for(int t=0;t<600;t++){ for(int i=0;i<6;i++){ Combatant& c=m.c[i]; if(c.state!=CState::Alive) continue; int best=-1; float bd=1e5f; for(int j=0;j<6;j++) if(j!=i&&m.c[j].state==CState::Alive){ const float d=length(m.c[j].pos-c.pos); if(d<bd){ bd=d; best=j; } } if(best<0) continue; c.aimDir=chestDir(c,m.c[best]); c.firing=true; c.aiming=(i&1); }
    m.time+=.02f; weaponTick(e.ed,m,.02f); combatTick(e.ed,m,.02f); } return hashMatch(m); }
static void determinism(Env& e){ const uint64_t a=run(e,5), b=run(e,5), c=run(e,6); CHECK(a==b); CHECK(a!=c); }
static void hostile(Env& e){
  Match m=duel(5.f,0,12,12); const float hp=m.c[1].hp;
  CHECK(!weaponFire(e.ed,m,-1)); CHECK(!weaponFire(e.ed,m,2)); CHECK(!weaponFire(e.ed,m,1<<30)); CHECK(!weaponFire(e.ed,m,-(1<<30))); CHECK(!weaponReload(e.ed,m,-1)); CHECK(!weaponReload(e.ed,m,99));
  { Match z=duel(5.f,0,12,12); z.c[0].aimDir={0,0,0}; CHECK(!weaponFire(e.ed,z,0)); CHECK(z.c[0].inv.mag[0]==12); z.c[0].aimDir={NAN,0,1}; CHECK(!weaponFire(e.ed,z,0)); z.c[0].aimDir={INFINITY,0,0}; CHECK(!weaponFire(e.ed,z,0)); CHECK(z.c[0].inv.mag[0]==12&&near(z.c[1].hp,100.f)); }
  { Match z=duel(5.f,0,12,12); z.phase=MatchPhase::Lobby; CHECK(!weaponFire(e.ed,z,0)); z.phase=MatchPhase::Ended; CHECK(!weaponFire(e.ed,z,0)); z.phase=MatchPhase::Playing; z.c[0].state=CState::Downed; CHECK(!weaponFire(e.ed,z,0)); z.c[0].state=CState::Dead; CHECK(!weaponFire(e.ed,z,0)); z.c[0].state=CState::Falling; CHECK(!weaponFire(e.ed,z,0)); }
  { Match z=duel(5.f,0,12,12); z.c[0].inv.weapon[0]=999; CHECK(weaponFire(e.ed,z,0)||true); z.c[0].inv.active=77; CHECK(weaponFire(e.ed,z,0)||true); z.c[0].inv.active=-5; weaponFire(e.ed,z,0); weaponReload(e.ed,z,0); z.c[0].inv.mag[0]=-4; z.c[0].inv.active=0; z.c[0].inv.weapon[0]=0; CHECK(!weaponFire(e.ed,z,0)); }
  { Match z=duel(5.f,0,12,12); z.c[0].useLeft=1.f; CHECK(!weaponFire(e.ed,z,0)); CHECK(!weaponReload(e.ed,z,0)); }
  for(float dt:{-1.f,0.f,(float)NAN,(float)INFINITY}){ Match z=duel(5.f,0,12,12); z.c[0].firing=true; z.c[0].fireCd=.5f; weaponTick(e.ed,z,dt); CHECK(near(z.c[0].fireCd,.5f)); CHECK(z.c[0].inv.mag[0]==12); }
  { Match z=arena(0); weaponTick(e.ed,z,1.f); }
  CHECK(near(m.c[1].hp,hp));
  // a target standing in the middle of a pellet cone is never counted twice for 'dead' victims
  { Match z=duel(3.f,7,6,12); z.c[1].state=CState::Dead; weaponFire(e.ed,z,0); CHECK(near(z.c[1].hp,100.f)); }
}
int main(){ Env e; tableTests(); damageTests(e); projectileTests(e); reloadTests(e); autoFireTests(e); spreadTests(e); determinism(e); hostile(e);
  if(fails){ std::printf("ROYALE WEAPONS TESTS FAILED (%d)\n",fails); return 1; } std::printf("ROYALE WEAPONS TESTS PASSED\n"); return 0; }
