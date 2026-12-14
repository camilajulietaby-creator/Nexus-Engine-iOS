// Madero Royale drop (G04): plane flight across the arena, jump, free fall + parachute glide with steering, landing resolution.
// PlanePath: start/end at `height`; t = metres travelled from start (0..length); active while t<length. Plane position = dropPlanePos().
// Bots jump at a distance along the path derived from hash(seed,id) (no per-bot storage) inside the stretch over the map and glide to an "Aterrizaje" hint (c.goal is set at jump).
// Humans steer with c.aimDir (horizontal part), dive with c.sprinting; dropJump = leave plane (Falling) ; dropChute(open) toggles the parachute; auto-open at 40 m above ground.
// Landing never ends inside geometry: dropResolveLanding spirals to the nearest valid standing point (analytic water / bounds always, ground ray + overlap when Play physics runs).
#include "Editor.h"
#include "RoyaleTypes.h"
#include "RoyaleWorld.h"
#include <algorithm>
#include <cmath>
namespace nx::editor { namespace royale {
namespace {
constexpr float kFallTerm=48.f, kGlideSink=5.5f, kDiveSink=11.f, kAutoOpen=40.f, kPlaneMargin=60.f;
bool fin3(Vec3 v){ return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
uint32_t hash2(uint32_t a,uint32_t b){ uint32_t h=a*2654435761u^(b+0x9e3779b9u+(a<<6)+(a>>2)); h^=h>>16; h*=0x85ebca6bu; h^=h>>13; h*=0xc2b2ae35u; h^=h>>16; return h; }
float h01(uint32_t a,uint32_t b){ return (float)(hash2(a,b)&0xFFFFFF)/16777216.f; }
float groundHeight(Editor& ed,float x,float z){ if(phys::ScenePhysics* sp=ed.simulation()){ phys::SceneRayHit h; if(sp->raycast(Ray{{x,400.f,z},{0,-1,0}},800.f,h)) return h.point.y; } return 0.f; }
Vec3 bound(const Match& m,Vec3 p){ const float x1=std::min(m.map.mapMax.x,545.f); p.x=std::max(m.map.mapMin.x+4.f,std::min(x1,p.x)); p.z=std::max(m.map.mapMin.z+4.f,std::min(m.map.mapMax.z-4.f,p.z)); return p; }
void place(Editor& ed,Combatant& c){ if(c.obj){ Transform t=ed.world().local(c.obj); t.position=c.pos; ed.world().setLocal(c.obj,t); }
  if(c.human){ if(PlayerRig* r=ed.playerRig()) if(r->active()){ r->setHold(c.state==CState::InPlane||c.state==CState::Falling||c.state==CState::Gliding); if(phys::ScenePhysics* sp=ed.simulation()) if(c.obj) if(phys::CharacterController* cc=sp->character(c.obj)) cc->teleport(c.pos); } } }
Vec3 botTarget(const Match& m,const Combatant& c){ const uint32_t s=m.cfg.seed; if(!m.map.spawns.empty()){ Vec3 t=m.map.spawns[hash2(s,(uint32_t)c.id*7u+1u)%m.map.spawns.size()]; t.x+=(h01(s,(uint32_t)c.id*3u+5u)-.5f)*14.f; t.z+=(h01(s,(uint32_t)c.id*3u+6u)-.5f)*14.f; return t; }
  return Vec3{m.map.mapMin.x+h01(s,(uint32_t)c.id)*(m.map.mapMax.x-m.map.mapMin.x)*.9f,0,m.map.mapMin.z+h01(s,(uint32_t)c.id+99u)*(m.map.mapMax.z-m.map.mapMin.z)}; }
void land(Editor& ed,Match& m,int i){ Combatant& c=m.c[i]; const Vec3 p=dropResolveLanding(ed,c.pos); c.pos=p; c.vel={0,0,0}; c.chute=0.f; c.state=CState::Alive; place(ed,c); pushEvent(m,EventType::Land,i,-1,0.f,0,p); }
void leavePlane(Editor& ed,Match& m,int i){ Combatant& c=m.c[i]; if(c.state!=CState::InPlane) return; const Vec3 d=m.plane.end-m.plane.start; const float L=std::max(1.f,m.plane.length); c.vel={d.x/L*m.plane.speed,0,d.z/L*m.plane.speed}; c.state=CState::Falling; c.chute=0.f;
  if(c.bot) c.goal=botTarget(m,c); pushEvent(m,EventType::PlaneJump,i,-1,0.f,0,c.pos); (void)ed; }
void steer(Match& m,Combatant& c,float dt,float& tx,float& tz,float& spd){ (void)m; (void)dt;
  Vec3 d{0,0,0}; if(c.bot){ d={c.goal.x-c.pos.x,0,c.goal.z-c.pos.z}; } else d={c.aimDir.x,0,c.aimDir.z};
  const float l=std::sqrt(d.x*d.x+d.z*d.z); const bool dive=c.bot?(c.state==CState::Falling&&l>120.f):c.sprinting;
  if(!std::isfinite(l)||l<1e-3f){ tx=tz=0.f; spd=0.f; return; } const float full=(c.state==CState::Falling)?(dive?32.f:20.f):(dive?22.f:15.f); spd=c.bot?std::min(full,l*.9f+2.f):full; tx=d.x/l*spd; tz=d.z/l*spd; }
}
Vec3 dropPlanePos(const PlanePath& p){ const float L=std::max(1e-3f,p.length); const float f=std::max(0.f,std::min(1.f,p.t/L)); return Vec3{p.start.x+(p.end.x-p.start.x)*f,p.height,p.start.z+(p.end.z-p.start.z)*f}; }

Vec3 dropResolveLanding(Editor& ed,Vec3 p){
  if(!fin3(p)) p={300.f,0,225.f}; p.x=std::max(8.f,std::min(540.f,p.x)); p.z=std::max(6.f,std::min(444.f,p.z)); float gy=0.f;
  if(mapPointWalkable(ed,p.x,p.z,&gy)){ p.y=gy; return p; }
  for(float r=2.f;r<=160.f;r+=2.f){ const int n=std::max(8,(int)(r*.75f)); for(int k=0;k<n;k++){ const float a=6.2831853f*(float)k/(float)n; const float x=p.x+std::cos(a)*r, z=p.z+std::sin(a)*r; if(x<8.f||x>540.f||z<6.f||z>444.f) continue; if(mapPointWalkable(ed,x,z,&gy)) return Vec3{x,gy,z}; } }
  p.x=100.f; p.z=225.f; p.y=0.f; return p; }
void dropStart(Editor& ed,Match& m){
  (void)ed; const MapMarkers& mp=m.map; const float x0=mp.mapMin.x, x1=std::min(mp.mapMax.x,549.f), z0=mp.mapMin.z, z1=mp.mapMax.z; const float cx=(x0+x1)*.5f, cz=(z0+z1)*.5f;
  const float ang=frand(m)*6.2831853f; const float off=(frand(m)-.5f)*160.f; Vec3 d{std::cos(ang),0,std::sin(ang)}; const Vec3 nrm{-d.z,0,d.x}; Vec3 o{cx+nrm.x*off,0,cz+nrm.z*off};
  const float R=std::sqrt((x1-x0)*(x1-x0)+(z1-z0)*(z1-z0))*.5f+kPlaneMargin; PlanePath& pl=m.plane; pl.start=Vec3{o.x-d.x*R,0,o.z-d.z*R}; pl.end=Vec3{o.x+d.x*R,0,o.z+d.z*R}; pl.height=180.f; pl.speed=m.cfg.fastDrop?120.f:60.f; pl.length=2.f*R; pl.t=0.f; pl.active=true;
  for(int i=0;i<(int)m.c.size();i++){ Combatant& c=m.c[i]; c.state=CState::InPlane; c.chute=0.f; c.vel={0,0,0}; c.pos=dropPlanePos(pl); place(ed,c); }
  m.phase=MatchPhase::Plane; }
bool dropJump(Editor& ed,Match& m,int who){ if(who<0||who>=(int)m.c.size()) return false; Combatant& c=m.c[who]; if(c.state!=CState::InPlane||!m.plane.active) return false; leavePlane(ed,m,who); return true; }
void dropChute(Editor& ed,Match& m,int who,bool open){ (void)ed; if(who<0||who>=(int)m.c.size()) return; Combatant& c=m.c[who]; if(open){ if(c.state==CState::Falling){ c.state=CState::Gliding; c.chute=1.f; } } else if(c.state==CState::Gliding){ c.state=CState::Falling; c.chute=0.f; } }
void dropTick(Editor& ed,Match& m,float dt){
  if(!std::isfinite(dt)||dt<=0.f) return; dt=std::min(dt,.25f); PlanePath& pl=m.plane;
  if(pl.active){ pl.t+=pl.speed*dt; const Vec3 pp=dropPlanePos(pl);
    for(int i=0;i<(int)m.c.size();i++){ Combatant& c=m.c[i]; if(c.state!=CState::InPlane) continue; c.pos=pp; place(ed,c);
      if(c.bot){ const float L=std::max(1.f,pl.length), margin=kPlaneMargin; const float lo=margin+(L-2.f*margin)*.15f, hi=L-margin-(L-2.f*margin)*.15f; const float at=lo+(hi-lo)*h01(m.cfg.seed,(uint32_t)c.id*13u+3u); if(pl.t>=at||pl.t>=pl.length) leavePlane(ed,m,i); } }
    if(pl.t>=pl.length){ pl.active=false; pl.t=pl.length; for(int i=0;i<(int)m.c.size();i++) if(m.c[i].state==CState::InPlane) leavePlane(ed,m,i); } }
  bool anyAir=false;
  for(int i=0;i<(int)m.c.size();i++){ Combatant& c=m.c[i]; if(c.state!=CState::Falling&&c.state!=CState::Gliding) continue; anyAir=true; if(!fin3(c.pos)||!fin3(c.vel)){ c.pos=bound(m,Vec3{300,60,225}); c.vel={0,0,0}; }
    float tx,tz,spd; steer(m,c,dt,tx,tz,spd); const float gy=groundHeight(ed,c.pos.x,c.pos.z); const float h=c.pos.y-gy;
    if(c.state==CState::Falling&&h<=kAutoOpen){ c.state=CState::Gliding; c.chute=1.f; }
    const bool dive=c.bot?false:c.sprinting; float vyT, ah;
    if(c.state==CState::Falling){ vyT=-kFallTerm; ah=3.f; c.vel.y+=(vyT-c.vel.y)*std::min(1.f,1.2f*dt)+(-9.81f*dt)*0.f; }
    else { vyT=dive?-kDiveSink:-kGlideSink; ah=2.2f; c.vel.y+=(vyT-c.vel.y)*std::min(1.f,3.f*dt); }
    c.vel.x+=(tx-c.vel.x)*std::min(1.f,ah*dt); c.vel.z+=(tz-c.vel.z)*std::min(1.f,ah*dt);
    const float hs=std::sqrt(c.vel.x*c.vel.x+c.vel.z*c.vel.z); if(hs>1e-3f){ c.yaw=std::atan2(c.vel.x,c.vel.z); }
    Vec3 np{c.pos.x+c.vel.x*dt,c.pos.y+c.vel.y*dt,c.pos.z+c.vel.z*dt};
    const float x1=std::min(m.map.mapMax.x,545.f); np.x=std::max(m.map.mapMin.x+4.f,std::min(x1,np.x)); np.z=std::max(m.map.mapMin.z+4.f,std::min(m.map.mapMax.z-4.f,np.z));   // air walls: glide landing is always inside the map
    const float ngy=groundHeight(ed,np.x,np.z); c.pos=np;
    if(np.y<=ngy+.05f||np.y<=ngy){ c.pos.y=ngy; land(ed,m,i); } else place(ed,c); }
  (void)anyAir; }
} }
