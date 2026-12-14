// Madero Royale safe zone (G04): 5 wait/shrink phases, seeded next-centre selection nested in the current circle, 1 Hz damage ticks.
// phase = number of shrinks begun (0 = before the first shrink). Stage "wait" of phase p lasts waitSec[p] (p<5) then shrink p+1 starts (shrinkSec[p], end radius radius[p]).
// Zone time only runs while m.phase==Playing. cfg.zoneSpeed scales every duration (2 = twice as fast). Damage per second of phase p = table row min(p,4).
#include "Editor.h"
#include "RoyaleTypes.h"
#include "RoyaleWorld.h"
#include <algorithm>
#include <cmath>
namespace nx::editor { namespace royale {
static const ZonePhase kPhases[5]={{60.f,40.f,220.f,1.f},{45.f,30.f,140.f,2.f},{40.f,25.f,80.f,4.f},{30.f,20.f,40.f,7.f},{20.f,15.f,10.f,10.f}};
static int gDamageCalls=0;
int zoneDebugDamageCalls(){ return gDamageCalls; }
int zonePhaseCount(){ return 5; }
const ZonePhase& zonePhaseDef(int phase){ return kPhases[std::max(0,std::min(4,phase))]; }
static bool fin(float v){ return std::isfinite(v); }
static float speed(const Match& m){ const float s=m.cfg.zoneSpeed; return (fin(s)&&s>.05f&&s<50.f)?s:1.f; }
static float waitLen(const Match& m,int p){ return kPhases[std::min(4,p)].waitSec/speed(m); }
static float shrinkLen(const Match& m,int p){ return kPhases[std::min(4,std::max(0,p-1))].shrinkSec/speed(m); }
float zoneDistOutside(const Match& m,Vec3 p){ if(!fin(p.x)||!fin(p.z)) return 1e9f; const float dx=p.x-m.zone.center.x, dz=p.z-m.zone.center.z; return std::sqrt(dx*dx+dz*dz)-m.zone.radius; }
// Next circle: end radius of the next shrink, centre inside the current circle (dist+nextR<=r), preferably a "Zona centro NN" marker, never in water.
static void chooseNext(Editor& ed,Match& m){
  Zone& z=m.zone; if(z.phase>=5){ z.nextCenter=z.center; z.nextRadius=z.radius; z.finalPhase=true; return; }
  const float nr=std::min(kPhases[z.phase].radius,z.radius); const float room=std::max(0.f,z.radius-nr-.5f);
  std::vector<Vec3> cand; mapZoneCandidates(ed,cand); std::vector<Vec3> ok;
  for(const Vec3& c:cand){ const float dx=c.x-z.center.x, dz=c.z-z.center.z; if(std::sqrt(dx*dx+dz*dz)<=room&&!mapPointInWater(c.x,c.z)) ok.push_back(c); }
  Vec3 c=z.center;
  if(!ok.empty()){ c=ok[std::min((size_t)(frand(m)*(float)ok.size()),ok.size()-1)]; }
  else for(int i=0;i<24;i++){ const float a=frand(m)*6.2831853f, d=std::sqrt(frand(m))*room; const float x=z.center.x+std::cos(a)*d, zz=z.center.z+std::sin(a)*d; if(mapInBounds(x,zz,20.f)&&!mapPointInWater(x,zz)){ c={x,z.center.y,zz}; break; } }
  z.nextCenter=c; z.nextRadius=nr; }
void zoneInit(Editor& ed,Match& m){
  Zone z; const float x1=std::min(m.map.mapMax.x,549.f); const float cx=(m.map.mapMin.x+x1)*.5f, cz=(m.map.mapMin.z+m.map.mapMax.z)*.5f;
  float r=0.f; for(float x:{m.map.mapMin.x,x1}) for(float zz:{m.map.mapMin.z,m.map.mapMax.z}) r=std::max(r,std::sqrt((x-cx)*(x-cx)+(zz-cz)*(zz-cz)));
  if(!fin(r)||r<300.f){ r=360.f; } z.center={cx,0,cz}; z.radius=z.startRadius=std::ceil(r)+2.f; z.phase=0; z.phaseT=0.f; z.shrinking=false; z.finalPhase=false; z.dmgPerSec=kPhases[0].dmgPerSec;
  m.zone=z; chooseNext(ed,m); }
static void dealDamage(Editor& ed,Match& m){
  for(int i=0;i<(int)m.c.size();i++){ const Combatant& c=m.c[i]; if(c.state!=CState::Alive&&c.state!=CState::Downed) continue; if(zoneDistOutside(m,c.pos)<=0.f) continue; gDamageCalls++; damage(ed,m,i,m.zone.dmgPerSec,false,-1,-1); } }
void zoneTick(Editor& ed,Match& m,float dt){
  if(m.phase!=MatchPhase::Playing||!fin(dt)||dt<=0.f) return; dt=std::min(dt,600.f); Zone& z=m.zone; if(z.radius<=0.f) return;
  float left=dt; int guard=0;
  while(left>1e-6f&&guard++<4000){
    const bool idle=z.finalPhase&&!z.shrinking; const float len=idle?1e30f:(z.shrinking?shrinkLen(m,z.phase):waitLen(m,z.phase)); const float tOld=z.phaseT;
    float step=std::min(left,len-tOld); step=std::min(step,std::floor(tOld)+1.f-tOld); const float warnAt=len-15.f/speed(m);
    if(!z.shrinking&&!idle&&tOld<warnAt) step=std::min(step,warnAt-tOld);
    step=std::max(step,1e-6f); z.phaseT=tOld+step; left-=step;
    if(!z.shrinking&&!idle&&tOld<warnAt&&z.phaseT>=warnAt-1e-5f) pushEvent(m,EventType::ZoneWarn,-1,-1,15.f,z.phase+1,z.nextCenter);
    if(z.shrinking){ const float rem=len-tOld; const float k=rem>1e-6f?std::min(1.f,step/rem):1.f;   // exact linear interpolation of centre and radius: every intermediate circle stays inside the previous one
      z.center.x+=(z.nextCenter.x-z.center.x)*k; z.center.z+=(z.nextCenter.z-z.center.z)*k; z.radius+=(z.nextRadius-z.radius)*k; }
    if(std::floor(z.phaseT+1e-4f)>std::floor(tOld+1e-4f)) dealDamage(ed,m);
    if(!idle&&z.phaseT>=len-1e-5f){
      if(!z.shrinking){ z.phase++; z.shrinking=true; z.phaseT=0.f; z.startRadius=z.radius; z.dmgPerSec=kPhases[std::min(4,z.phase)].dmgPerSec; pushEvent(m,EventType::ZoneShrink,-1,-1,shrinkLen(m,z.phase),z.phase,z.nextCenter); }
      else { z.shrinking=false; z.phaseT=0.f; z.radius=z.nextRadius; z.center=z.nextCenter; z.startRadius=z.radius; chooseNext(ed,m); } } } }
} }
