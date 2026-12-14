// E07 regression tests: determinism (repeat runs and thread counts), stack energy / penetration bounds, no tunnelling, narrow-phase early-out equivalence.
#include "../engine/physics/PhysicsWorld.h"
#include "../engine/core/JobSystem.h"
#include <cstdio>
#include <cstring>
#include <random>
using namespace nx; using namespace nx::phys;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
static ShapeDesc box(Vec3 h){ ShapeDesc s; s.type=ShapeType::Box; s.halfExtents=h; return s; }
static ShapeDesc sphere(float r){ ShapeDesc s; s.type=ShapeType::Sphere; s.radius=r; return s; }
static void plane(PhysicsWorld& w){ BodyDesc d; d.type=BodyType::Static; d.shape.type=ShapeType::Plane; w.create(d); }
static uint64_t hashOf(const PhysicsWorld& w,const std::vector<BodyHandle>& hs){ uint64_t h=1469598103934665603ull; auto mix=[&](float f){ uint32_t u; std::memcpy(&u,&f,4); h=(h^u)*1099511628211ull; };
  for(BodyHandle b:hs){ Vec3 p; Quat q; w.pose(b,p,q); mix(p.x); mix(p.y); mix(p.z); mix(q.x); mix(q.y); mix(q.z); mix(q.w); } return h; }
static uint64_t pileHash(JobSystem* js,int steps){ PhysicsWorld w; w.setJobSystem(js); plane(w); std::vector<BodyHandle> hs; std::mt19937 rng(21);
  for(int i=0;i<600;i++){ BodyDesc d; d.shape=(i%3==0)?box({.25f,.25f,.25f}):sphere(.25f); d.position={(float)(rng()%1000)/50.f-10.f,.5f+(float)(i/60)*.6f,(float)(rng()%1000)/50.f-10.f}; hs.push_back(w.create(d)); }
  for(int i=0;i<steps;i++) w.step(); return hashOf(w,hs); }
int main(){
  std::printf("determinism\n");
  { uint64_t a=pileHash(nullptr,150),b=pileHash(nullptr,150); JobSystem j1(1),j3(3); uint64_t c=pileHash(&j1,150),d=pileHash(&j3,150); CHECK(a==b); CHECK(a==c); CHECK(a==d); }
  std::printf("stack bounds\n");
  { PhysicsWorld w; plane(w); std::vector<BodyHandle> hs; for(int i=0;i<6;i++){ BodyDesc d; d.shape=box({.5f,.5f,.5f}); d.position={0,.5f+i*1.0f,0}; hs.push_back(w.create(d)); }
    float maxKe=0; for(int i=0;i<600;i++){ w.step(); if(i>120) for(BodyHandle h:hs){ Vec3 v; w.linearVelocity(h,v); maxKe=std::max(maxKe,.5f*dot(v,v)); } }
    Vec3 p; Quat q; w.pose(hs[5],p,q); CHECK(std::fabs(p.x)<.05f&&std::fabs(p.z)<.05f); CHECK(p.y>5.5f-.02f&&p.y<5.5f+.02f);   // 6-box tower stands, penetration < 2 cm
    for(size_t i=1;i<hs.size();i++){ Vec3 a,b; Quat qq; w.pose(hs[i-1],a,qq); w.pose(hs[i],b,qq); float gap=b.y-a.y-1.f; CHECK(gap>-.02f&&gap<.02f); }
    CHECK(maxKe<.01f); }
  std::printf("no tunnelling\n");
  for(int mode=0;mode<3;mode++){ JobSystem js(2); PhysicsWorld w; if(mode==2) w.setJobSystem(&js); BodyDesc wall; wall.type=BodyType::Static; wall.shape=box({.025f,5,5}); wall.position={10,0,0}; w.create(wall);
    BodyDesc b; b.shape=sphere(.05f); b.position={0,0,0}; b.useGravity=false; b.continuous=(mode==1); b.linearVelocity={400,0,0}; BodyHandle h=w.create(b); for(int i=0;i<60;i++) w.step(); Vec3 p; Quat q; w.pose(h,p,q); CHECK(p.x<10.f); }
  std::printf("early-out equivalence\n");
  { // spheres separated by exactly contactMargin + small epsilon either side: contact appears only inside the margin
    for(int side=0;side<2;side++){ PhysicsWorld w; w.settings.sleeping=false; BodyDesc a; a.type=BodyType::Static; a.shape=sphere(.5f); w.create(a);
      BodyDesc b; b.shape=sphere(.5f); b.useGravity=false; float gap=w.settings.contactMargin+(side?.001f:-.001f); b.position={1.f+gap,0,0}; w.create(b); w.step(); CHECK((w.stats().contacts>0)==(side==0)); } }
  { PhysicsWorld w; plane(w); BodyDesc b; b.shape=box({.5f,.5f,.5f}); b.position={0,.5f,0}; w.create(b); for(int i=0;i<5;i++) w.step(); const PhysicsStats& s=w.stats(); CHECK(s.phaseBroadMs>=0&&s.phaseNarrowMs>=0&&s.phaseSolveMs>=0&&s.contacts>=1); }
  std::printf(fails?"%d FAILED\n":"PHYSICS REGRESSION TESTS PASSED\n",fails); return fails?1:0; }
