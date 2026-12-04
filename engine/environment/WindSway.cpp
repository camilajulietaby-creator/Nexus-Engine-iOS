#include "WindSway.h"
#include <algorithm>
#include <cmath>
namespace nx::environment {
void WindSwaySystem::begin(){
  st_.clear(); clock_=0; uint32_t n=0;
  for(ObjectId id:w_.allIds()){ const Object* o=w_.find(id); if(!o||!o->windSway) continue; S s; s.rest=w_.local(id).rotation; s.phase=6.2831853f*(float)((n++*2654435761u)%1000)/1000.f; st_[id]=s; } }
void WindSwaySystem::end(){
  for(auto& kv:st_){ if(!w_.contains(kv.first)) continue; Transform t=w_.local(kv.first); t.rotation=kv.second.rest; w_.setLocal(kv.first,t); } st_.clear(); }
void WindSwaySystem::update(float dt,float dirDeg,float strength){
  if(!(dt>0.f)||st_.empty()) return; dt=std::min(dt,.1f); clock_+=dt; const float th=dirDeg*3.14159265f/180.f; const Vec3 wd{std::cos(th),0.f,std::sin(th)}; const float g=9.81f;
  w_.refreshTransforms();
  for(auto& kv:st_){ const ObjectId id=kv.first; S& s=kv.second; const Object* o=w_.find(id); if(!o||!o->windSway) continue; const WindSwayC& c=*o->windSway;
    if(!c.enabled) continue;
    // wind in the space the object rests in (the parent's frame): the horizontal wind direction expressed in the rest orientation
    const Object* par=o->parent?w_.find(o->parent):nullptr; Quat parentRot=par?w_.worldTransform(o->parent).rotation:Quat{}; Quat restWorld=(parentRot*s.rest).normalized();
    const float gust=1.f+.35f*std::sin(clock_*.8f+s.phase)+.2f*std::sin(clock_*2.1f+s.phase*1.7f); const float eff=std::max(strength,c.breeze)*c.windGain*std::max(.2f,gust);
    const Vec3 wl=restWorld.conjugate().rotate(wd*eff);
    const float L=std::max(.1f,c.length), k=g/L, maxA=c.maxAngle*3.14159265f/180.f;
    const float fz=std::max(-.9f,std::min(.9f,wl.x*.12f)), fx=std::max(-.9f,std::min(.9f,-wl.z*.12f));        // equilibrium tilt ~ 7 deg per unit of wind
    const int sub=4; const float h=dt/sub;
    for(int i=0;i<sub;i++){
      float az=-k*(std::sin(s.az)-fz)-c.damping*s.vz, ax=-k*(std::sin(s.ax)-fx)-c.damping*s.vx; s.vz+=az*h; s.vx+=ax*h; s.az+=s.vz*h; s.ax+=s.vx*h;
      if(s.az>maxA){ s.az=maxA; s.vz=std::min(0.f,s.vz); } if(s.az<-maxA){ s.az=-maxA; s.vz=std::max(0.f,s.vz); } if(s.ax>maxA){ s.ax=maxA; s.vx=std::min(0.f,s.vx); } if(s.ax<-maxA){ s.ax=-maxA; s.vx=std::max(0.f,s.vx); } }
    Transform t=w_.local(id); t.rotation=(s.rest*Quat::fromAxisAngle({1,0,0},s.ax)*Quat::fromAxisAngle({0,0,1},s.az)).normalized(); w_.setLocal(id,t); } }
}
