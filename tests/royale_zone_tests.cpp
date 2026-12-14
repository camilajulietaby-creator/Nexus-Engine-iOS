// Madero Royale zone tests (host, mock device): phase timing vs contract, circle nesting over 10k seeds, damage ticks, determinism, hostile inputs.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include "../editor/RoyaleWorld.h"
#include <cmath>
#include <cstdio>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
struct Env { MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world}; };
static float dist(Vec3 a,Vec3 b){ return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)); }
static Match fresh(Editor& ed,uint32_t seed,float zs=1.f){ Match m; m.cfg.seed=seed; m.cfg.zoneSpeed=zs; m.rng=seed*2654435761ull+1; m.phase=MatchPhase::Playing; m.map.valid=true; zoneInit(ed,m); return m; }
int main(){
  std::printf("royale zone\n"); Env E; Editor& ed=E.ed;
  // phase table matches the contract
  { const float w[5]={60,45,40,30,20}, s[5]={40,30,25,20,15}, r[5]={220,140,80,40,10}, d[5]={1,2,4,7,10}; CHECK(zonePhaseCount()==5); for(int i=0;i<5;i++){ const ZonePhase& p=zonePhaseDef(i); CHECK(p.waitSec==w[i]&&p.shrinkSec==s[i]&&p.radius==r[i]&&p.dmgPerSec==d[i]); } CHECK(zonePhaseDef(-3).radius==220.f&&zonePhaseDef(99).radius==10.f); }
  // initial zone covers the whole walkable map
  { Match m=fresh(ed,1); const Vec3 corners[4]={{0,0,0},{549,0,0},{0,0,450},{549,0,450}}; for(const Vec3& c:corners) CHECK(zoneDistOutside(m,c)<0.f); CHECK(m.zone.phase==0&&!m.zone.shrinking&&m.zone.nextRadius==220.f&&zoneDistOutside(m,{9999,0,0})>0.f&&zoneDistOutside(m,Vec3{NAN,0,0})>1e8f); }
  // timing: one simulated match with 1/60 s steps, events at the contract times
  { Match m=fresh(ed,7); const float w[5]={60,45,40,30,20}, s[5]={40,30,25,20,15}; float t=0.f; int warn=0,shrink=0; std::vector<float> warnT,shrinkT,endT; int lastPhase=0; bool lastShr=false; const float dt=1.f/60.f; const float total=60+40+45+30+40+25+30+20+20+15+30;
    for(int i=0;i<(int)(total/dt);i++){ zoneTick(ed,m,dt); t+=dt; for(const Event& e:m.events){ if(e.type==EventType::ZoneWarn){ warn++; warnT.push_back(t); } if(e.type==EventType::ZoneShrink){ shrink++; shrinkT.push_back(t); } } m.events.clear(); if(lastShr&&!m.zone.shrinking) endT.push_back(t); lastShr=m.zone.shrinking; lastPhase=m.zone.phase; }
    CHECK(warn==5&&shrink==5&&endT.size()==5); float acc=0; for(int i=0;i<5&&i<(int)shrinkT.size()&&i<(int)warnT.size()&&i<(int)endT.size();i++){ acc+=w[i]; std::printf("  phase %d: warn %.2f (exp %.2f) shrink %.2f (exp %.2f) end %.2f (exp %.2f)\n",i+1,warnT[i],acc-15,shrinkT[i],acc,endT[i],acc+s[i]); CHECK(std::fabs(warnT[i]-(acc-15.f))<.1f&&std::fabs(shrinkT[i]-acc)<.1f&&std::fabs(endT[i]-(acc+s[i]))<.1f); acc+=s[i]; }
    CHECK(lastPhase==5&&m.zone.finalPhase&&!m.zone.shrinking&&std::fabs(m.zone.radius-10.f)<.01f&&m.zone.dmgPerSec==10.f); }
  // zoneSpeed 2 halves the durations
  { Match m=fresh(ed,3,2.f); float t=0; int shrinkAt=-1; for(int i=0;i<60*40&&shrinkAt<0;i++){ zoneTick(ed,m,1.f/60.f); t+=1.f/60.f; if(m.zone.shrinking) shrinkAt=i; } CHECK(shrinkAt>0&&std::fabs((float)shrinkAt/60.f-30.f)<.1f); }
  // only runs while Playing
  { Match m=fresh(ed,3); m.phase=MatchPhase::Plane; for(int i=0;i<600;i++) zoneTick(ed,m,.1f); CHECK(m.zone.phaseT==0.f&&m.zone.phase==0); m.phase=MatchPhase::Ended; zoneTick(ed,m,100.f); CHECK(m.zone.phaseT==0.f); }
  // nesting invariant over 10k seeds, sampled every 0.5 s of a full match (circles never leave the previous one; centres stay on dry land inside the map)
  { int bad=0, steps=0; const uint32_t N=10000; for(uint32_t seed=1;seed<=N;seed++){ Match m=fresh(ed,seed*7919u+13u,8.f); Vec3 c0=m.zone.center; float r0=m.zone.radius; for(int i=0;i<(int)(300.f/.25f);i++){ zoneTick(ed,m,.25f); steps++;
        const Zone& z=m.zone; if(!std::isfinite(z.radius)||!std::isfinite(z.center.x)||!std::isfinite(z.center.z)||z.radius<=0.f){ bad++; break; }
        if(dist(z.center,c0)+z.radius>r0+.05f){ bad++; break; }                                   // inside the previous circle (previous = the one before this step, so monotone chain)
        if(dist(z.nextCenter,z.center)+z.nextRadius>z.radius+.05f){ bad++; break; }               // next circle inside the current one
        if(mapPointInWater(z.nextCenter.x,z.nextCenter.z)||!mapInBounds(z.nextCenter.x,z.nextCenter.z,0.f)){ bad++; break; }
        if(z.nextRadius>z.radius+.01f){ bad++; break; } c0=z.center; r0=z.radius; } }
    CHECK(bad==0); std::printf("  nesting: %u seeds, %d circle steps, %d violations\n",N,steps,bad); }
  // determinism
  { Match a=fresh(ed,555), b=fresh(ed,555), c=fresh(ed,556); bool same=true,diff=false; for(int i=0;i<4000;i++){ zoneTick(ed,a,.1f); zoneTick(ed,b,.1f); zoneTick(ed,c,.1f); if(a.zone.center.x!=b.zone.center.x||a.zone.radius!=b.zone.radius||a.zone.nextCenter.z!=b.zone.nextCenter.z) same=false; if(a.zone.nextCenter.x!=c.zone.nextCenter.x) diff=true; } CHECK(same&&diff); }
  // frame-rate independence (coarse vs fine steps reach the same stage)
  { Match a=fresh(ed,9), b=fresh(ed,9); for(int i=0;i<(int)(150*60);i++) zoneTick(ed,a,1.f/60.f); for(int i=0;i<150;i++) zoneTick(ed,b,1.f); CHECK(a.zone.phase==b.zone.phase&&std::fabs(a.zone.radius-b.zone.radius)<.5f&&std::fabs(a.zone.center.x-b.zone.center.x)<.5f); }
  // damage ticks: 1 call per second per outside combatant of the current phase; inside / dead / waiting are not hit
  { Match m=fresh(ed,11); m.c.resize(4); m.c[0].state=CState::Alive; m.c[0].pos=Vec3{m.zone.center.x,0,m.zone.center.z}; m.c[1].state=CState::Alive; m.c[1].pos=Vec3{m.zone.center.x+m.zone.radius+50.f,0,m.zone.center.z}; m.c[2].state=CState::Dead; m.c[2].pos=m.c[1].pos; m.c[3].state=CState::Gliding; m.c[3].pos=m.c[1].pos;
    const int before=zoneDebugDamageCalls(); for(int i=0;i<(int)(10*60);i++) zoneTick(ed,m,1.f/60.f); const int n=zoneDebugDamageCalls()-before; std::printf("  damage calls over 10 s with 1 outside combatant: %d\n",n); CHECK(n>=9&&n<=10);
    const float hp=m.c[1].hp; (void)hp; }
  // hostile inputs
  { Match m=fresh(ed,2); const float bad[]={NAN,-1.f,0.f,INFINITY,-INFINITY,1e30f}; for(float dt:bad){ zoneTick(ed,m,dt); CHECK(std::isfinite(m.zone.radius)&&std::isfinite(m.zone.phaseT)&&m.zone.radius>0.f); }
    Match z; zoneTick(ed,z,1.f); z.phase=MatchPhase::Playing; zoneTick(ed,z,1.f); CHECK(z.zone.radius==0.f);   // never initialised
    Match q=fresh(ed,2); q.cfg.zoneSpeed=NAN; zoneTick(ed,q,1.f); q.cfg.zoneSpeed=-5.f; zoneTick(ed,q,1.f); q.cfg.zoneSpeed=1e9f; zoneTick(ed,q,1.f); CHECK(std::isfinite(q.zone.radius));
    Match e=fresh(ed,2); e.map.mapMin=Vec3{NAN,0,NAN}; e.map.mapMax=Vec3{-5,0,-5}; zoneInit(ed,e); CHECK(std::isfinite(e.zone.radius)&&e.zone.radius>=300.f);
    Match h=fresh(ed,2); h.c.resize(3); h.c[0].state=CState::Alive; h.c[0].pos=Vec3{NAN,0,0}; h.c[1].state=CState::Alive; h.c[1].pos=Vec3{INFINITY,0,0}; for(int i=0;i<2000;i++) zoneTick(ed,h,.5f); CHECK(std::isfinite(h.zone.radius));
    Match big=fresh(ed,2); zoneTick(ed,big,1e9f); CHECK(big.zone.phase==5&&big.zone.finalPhase&&std::fabs(big.zone.radius-10.f)<.01f); }
  std::printf(fails?"ROYALE ZONE TESTS FAILED (%d)\n":"ROYALE ZONE TESTS PASSED\n",fails); return fails?1:0; }
