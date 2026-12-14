// Madero Royale gadgets (R06, implemented by G02): fragmentation grenade, smoke, flash (aturdidora), quick barrier. Thrown gadgets fly a ballistic arc and
// fire after their fuse. The Match type has no gadget list (CONTRACT_PROPOSALS.md), so live gadgets are kept in a registry keyed by the Match address
// (reset when the match clock restarts). Deterministic: no clocks, no RNG.
#include "Editor.h"
#include "RoyaleTypes.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace nx::editor { namespace royale {
static const GadgetDef kG[kGadgetTypes]={
  {0,"granada_fragmentacion","Granada de fragmentación",2.5f,6.f,90.f,0.f,1.f},
  {1,"humo","Humo",1.0f,7.f,0.f,12.f,1.f},
  {2,"flash","Aturdidora",1.5f,12.f,0.f,4.f,1.f},
  {3,"barrera","Barrera rápida",0.f,1.5f,0.f,20.f,3.f}};
const GadgetDef* gadgetDef(int id){ return id>=0&&id<kGadgetTypes?&kG[id]:nullptr; }
namespace { struct Live { int type, owner; Vec3 pos, vel; float fuse, groundY; bool landed; };
  struct Smoke { Vec3 pos; float radius, left; };
  struct Barrier { Vec3 pos; float yaw, halfW, hp, left; int owner; };
  struct State { float lastT=0.f; std::vector<Live> live; std::vector<Smoke> smokes; std::vector<Barrier> barriers; std::map<int,float> cd; };
  std::map<const Match*,State>& reg(){ static std::map<const Match*,State> r; return r; }
  State& st(const Match& m){ State& s=reg()[&m]; if(m.time<s.lastT||m.phase==MatchPhase::Idle){ s=State(); } s.lastT=m.time; return s; } }
static const float kBarrierHp=300.f, kBarrierHalfD=.15f, kBarrierH=1.6f;
bool gadgetThrow(Editor& ed,Match& m,int who,int gid){
  if(who<0||who>=(int)m.c.size()||gid<0||gid>=kGadgetTypes||m.phase!=MatchPhase::Playing) return false; Combatant& c=m.c[who];
  if(c.state!=CState::Alive||c.inv.gadget[gid]<=0||c.useLeft>0.f) return false; State& s=st(m); const int key=who*8+gid; auto it=s.cd.find(key); if(it!=s.cd.end()&&it->second>m.time) return false;
  Vec3 a=normalize(c.aimDir); if(!(length(a)>.5f)||!std::isfinite(a.x+a.y+a.z)) return false; const GadgetDef& d=kG[gid]; const Vec3 eye{c.pos.x,c.pos.y+(c.crouching?1.1f:1.6f),c.pos.z};
  c.inv.gadget[gid]--; s.cd[key]=m.time+d.cooldownSec; pushEvent(m,EventType::Gadget,who,-1,(float)gid,0,eye); sfx(ed,"throw",eye,.7f);
  if(gid==3){ Vec3 f=normalize({a.x,0.f,a.z}); if(length(f)<.5f) f={0,0,1}; Barrier b; b.pos=c.pos+f*2.5f; b.pos.y=c.pos.y; b.yaw=std::atan2(f.x,f.z); b.halfW=d.radius; b.hp=kBarrierHp; b.left=d.durationSec; b.owner=who; s.barriers.push_back(b); return true; }
  Live l; l.type=gid; l.owner=who; l.pos=eye+a*.6f; Vec3 dir=normalize(a+Vec3{0,.25f,0}); l.vel=dir*14.f+Vec3{c.vel.x,0.f,c.vel.z}*.5f; l.fuse=d.fuseSec; l.groundY=c.pos.y; l.landed=false; s.live.push_back(l); return true; }
static void explode(Editor& ed,Match& m,State& s,const Live& g){
  const GadgetDef& d=kG[g.type]; const int dmgId=-100-g.type;
  if(g.type==0){ fxExplosion(ed,g.pos,d.radius); pushEvent(m,EventType::Explosion,g.owner,-1,d.radius,g.type,g.pos); sfx(ed,"explosion",g.pos,1.f);
    for(int i=0;i<(int)m.c.size();i++){ const Combatant& v=m.c[i]; if(v.state!=CState::Alive&&v.state!=CState::Downed) continue; const float dist=length(Vec3{v.pos.x,v.pos.y+.9f,v.pos.z}-g.pos); if(dist>=d.radius) continue;
      damage(ed,m,i,d.damage*(1.f-dist/d.radius),false,g.owner,dmgId); } }
  else if(g.type==1){ fxSmoke(ed,g.pos,d.radius,d.durationSec); pushEvent(m,EventType::Gadget,g.owner,-1,(float)g.type,1,g.pos); s.smokes.push_back({g.pos,d.radius,d.durationSec}); }
  else if(g.type==2){ pushEvent(m,EventType::Gadget,g.owner,-1,(float)g.type,1,g.pos); sfx(ed,"flash",g.pos,1.f);
    for(int i=0;i<(int)m.c.size();i++){ Combatant& v=m.c[i]; if(v.state!=CState::Alive&&v.state!=CState::Downed) continue; const float dist=length(Vec3{v.pos.x,v.pos.y+.9f,v.pos.z}-g.pos); if(dist>=d.radius) continue;
      const float secs=d.durationSec*(1.f-dist/d.radius); v.reactionLeft=std::max(v.reactionLeft,secs); pushEvent(m,EventType::Gadget,g.owner,i,secs,2,v.pos); } } }
void gadgetsTick(Editor& ed,Match& m,float dt){
  if(!(dt>0.f)||!std::isfinite(dt)) return; State& s=st(m);
  for(size_t i=0;i<s.live.size();){ Live& g=s.live[i];
    if(!g.landed){ g.pos=g.pos+g.vel*dt; g.vel.y-=9.8f*dt; if(g.pos.y<=g.groundY+.05f){ g.pos.y=g.groundY+.05f; g.landed=true; g.vel=Vec3{}; } }
    g.fuse-=dt; if(g.fuse<=0.f){ const Live done=g; s.live.erase(s.live.begin()+i); explode(ed,m,s,done); } else i++; }
  for(size_t i=0;i<s.smokes.size();){ s.smokes[i].left-=dt; if(s.smokes[i].left<=0.f) s.smokes.erase(s.smokes.begin()+i); else i++; }
  for(size_t i=0;i<s.barriers.size();){ Barrier& b=s.barriers[i]; b.left-=dt; if(b.left<=0.f||b.hp<=0.f) s.barriers.erase(s.barriers.begin()+i); else i++; } }
// ---- helpers shared with EditorRoyaleWeapons.cpp (not part of RoyaleTypes.h: same owner) ----
float gadgetRayBlock(const Match& m,Vec3 o,Vec3 d,float maxT,int* idx){
  auto it=reg().find(&m); if(it==reg().end()) return -1.f; const State& s=it->second; if(m.time<s.lastT||m.phase==MatchPhase::Idle) return -1.f; float best=-1.f;
  for(int i=0;i<(int)s.barriers.size();i++){ const Barrier& b=s.barriers[i]; if(b.hp<=0.f) continue; const float cs=std::cos(b.yaw), sn=std::sin(b.yaw); const Vec3 r=o-b.pos;
    // local frame: x along the wall (cos,-sin), z across it
    const Vec3 lo{r.x*cs-r.z*sn,r.y,r.x*sn+r.z*cs}, ld{d.x*cs-d.z*sn,d.y,d.x*sn+d.z*cs}; const float lo_[3]={lo.x,lo.y,lo.z}, ld_[3]={ld.x,ld.y,ld.z}, mn[3]={-b.halfW,0.f,-kBarrierHalfD}, mx[3]={b.halfW,kBarrierH,kBarrierHalfD};
    float t0=0.f,t1=maxT; bool ok=true; for(int k=0;k<3&&ok;k++){ if(std::fabs(ld_[k])<1e-9f){ if(lo_[k]<mn[k]||lo_[k]>mx[k]) ok=false; } else { float a=(mn[k]-lo_[k])/ld_[k], c=(mx[k]-lo_[k])/ld_[k]; if(a>c) std::swap(a,c); t0=std::max(t0,a); t1=std::min(t1,c); if(t0>t1) ok=false; } }
    if(ok&&(best<0.f||t0<best)){ best=t0; if(idx) *idx=i; } }
  return best; }
void gadgetBarrierDamage(Match& m,int idx,float dmg){ auto it=reg().find(&m); if(it==reg().end()) return; State& s=it->second; if(idx>=0&&idx<(int)s.barriers.size()&&std::isfinite(dmg)) s.barriers[idx].hp-=dmg; }
} }
