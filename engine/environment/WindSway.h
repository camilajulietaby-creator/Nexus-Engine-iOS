#pragma once
// WindSway system: every object with a WindSway component swings from its own origin like a damped pendulum driven by the weather's wind (direction in degrees as the
// vegetation / environment systems use it: x = cos, z = sin). Two angles per object (about its local X and Z) are integrated with sub-stepped semi-implicit Euler, with a
// per-object phase so signs do not move in lockstep, plus a slow gust. begin() remembers the rest rotations, end() restores them.
#include "../world/World.h"
#include <unordered_map>
namespace nx::environment {
class WindSwaySystem {
public:
  explicit WindSwaySystem(World& w):w_(w){}
  void begin();                                     // finds the objects, remembers their rest rotation
  void update(float dt,float windDirDeg,float windStrength);
  void end();                                       // back to the rest pose
  size_t count()const{ return st_.size(); }
  bool angles(ObjectId id,float& ax,float& az)const{ auto it=st_.find(id); if(it==st_.end()) return false; ax=it->second.ax; az=it->second.az; return true; }
private:
  struct S{ Quat rest; float ax=0,az=0,vx=0,vz=0,phase=0; };
  World& w_; std::unordered_map<ObjectId,S> st_; float clock_=0;
};
}
