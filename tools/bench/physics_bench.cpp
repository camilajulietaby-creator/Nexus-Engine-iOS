// NEXUS physics benchmark (E07). Host CPU only, reproducible scenes (fixed seeds), ms/step median + p95, per-stage split, heap allocations per step, RSS, state hash.
// Usage: physics_bench [--threads N] [--steps N] [--warm N] [--json] [filter]     (threads 0 = no JobSystem; build with -DCMAKE_BUILD_TYPE=Release)
#include "../../engine/physics/PhysicsWorld.h"
#include "../../engine/physics/CharacterController.h"
#include "../../engine/core/JobSystem.h"
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <thread>
#include <functional>
#include <vector>
using namespace nx; using namespace nx::phys;
// ---- allocation counter (counts calls of operator new) ----
static std::atomic<uint64_t> gAllocs{0}; static std::atomic<uint64_t> gBytes{0};
void* operator new(size_t n){ gAllocs.fetch_add(1,std::memory_order_relaxed); gBytes.fetch_add(n,std::memory_order_relaxed); void* p=std::malloc(n?n:1); if(!p) throw std::bad_alloc(); return p; }
void* operator new[](size_t n){ return operator new(n); }
void operator delete(void* p) noexcept{ std::free(p); } void operator delete[](void* p) noexcept{ std::free(p); }
void operator delete(void* p,size_t) noexcept{ std::free(p); } void operator delete[](void* p,size_t) noexcept{ std::free(p); }
using Clock=std::chrono::steady_clock;
static double nowMs(){ return std::chrono::duration<double,std::milli>(Clock::now().time_since_epoch()).count(); }
static size_t rssKb(){ FILE* f=std::fopen("/proc/self/statm","r"); if(!f) return 0; long a=0,b=0; if(std::fscanf(f,"%ld %ld",&a,&b)!=2) b=0; std::fclose(f); return (size_t)b*4; }
static int threads=0, steps=120, warm=0; static bool json=false; static std::string filter;
static ShapeDesc box(Vec3 h){ ShapeDesc s; s.type=ShapeType::Box; s.halfExtents=h; return s; }
static ShapeDesc sphere(float r){ ShapeDesc s; s.type=ShapeType::Sphere; s.radius=r; return s; }
static ShapeDesc capsule(float r,float h){ ShapeDesc s; s.type=ShapeType::Capsule; s.radius=r; s.height=h; return s; }
static void addPlane(PhysicsWorld& w){ BodyDesc d; d.type=BodyType::Static; d.shape.type=ShapeType::Plane; w.create(d); }
static uint64_t stateHash(const PhysicsWorld& w,const std::vector<BodyHandle>& hs){   // FNV-1a over exact float bits of all poses
  uint64_t h=1469598103934665603ull; auto mix=[&](float f){ uint32_t u; std::memcpy(&u,&f,4); h=(h^u)*1099511628211ull; };
  for(BodyHandle b:hs){ Vec3 p; Quat q; if(!w.pose(b,p,q)) continue; mix(p.x); mix(p.y); mix(p.z); mix(q.x); mix(q.y); mix(q.z); mix(q.w); } return h; }
struct Scene { std::string name; std::vector<BodyHandle> bodies; std::unique_ptr<PhysicsWorld> w; };
static Scene pile(int n,bool mixed=true){   // documented scene: n bodies in a 20 x layers x 20 grid dropped on a plane (n=4000: 10 layers, as tests/physics_tests.cpp testPerformance)
  Scene s; s.name="pile"+std::to_string(n); s.w.reset(new PhysicsWorld()); PhysicsWorld& w=*s.w; addPlane(w); int k=0; int layers=n/400; if(layers<1) layers=1; int per=n/layers; int side=(int)std::ceil(std::sqrt((double)per));
  for(int y=0;y<layers;y++) for(int i=0;i<per;i++){ int x=i%side,z=i/side; BodyDesc d; d.shape=(mixed&&k%3==0)?box({.25f,.25f,.25f}):sphere(.25f); d.position={x*.7f-side*.35f,.5f+y*.7f,z*.7f-side*.35f}; s.bodies.push_back(w.create(d)); k++; }
  return s; }
static Scene pyramid(int base){ Scene s; s.name="pyramid"+std::to_string(base); s.w.reset(new PhysicsWorld()); PhysicsWorld& w=*s.w; addPlane(w);
  for(int row=0;row<base;row++) for(int i=0;i<base-row;i++){ BodyDesc d; d.shape=box({.25f,.25f,.25f}); d.position={(i-(base-row-1)*.5f)*.52f,.25f+row*.5f,0}; s.bodies.push_back(w.create(d)); } return s; }
static Scene manyStatic(int nStatic,int nDyn){ Scene s; s.name="static"+std::to_string(nStatic)+"_dyn"+std::to_string(nDyn); s.w.reset(new PhysicsWorld()); PhysicsWorld& w=*s.w; addPlane(w); std::mt19937 rng(11); auto rnd=[&](float a,float b){ return a+(b-a)*(float)(rng()%10000)/10000.f; };
  for(int i=0;i<nStatic;i++){ BodyDesc d; d.type=BodyType::Static; d.shape=box({rnd(.5f,2.f),rnd(.5f,3.f),rnd(.5f,2.f)}); d.position={rnd(-100,100),d.shape.halfExtents.y,rnd(-100,100)}; w.create(d); }
  for(int i=0;i<nDyn;i++){ BodyDesc d; d.shape=(i&1)?sphere(.3f):box({.3f,.3f,.3f}); d.position={rnd(-100,100),rnd(1,6),rnd(-100,100)}; s.bodies.push_back(w.create(d)); } return s; }
static std::shared_ptr<const TriMesh> terrainMesh(float half,int div){ std::vector<Vec3> v; std::vector<uint32_t> idx;
  for(int j=0;j<=div;j++) for(int i=0;i<=div;i++){ float x=-half+2*half*i/div,z=-half+2*half*j/div; v.push_back({x,.8f*std::sin(x*.4f)*std::cos(z*.35f),z}); }
  for(int j=0;j<div;j++) for(int i=0;i<div;i++){ uint32_t a=j*(div+1)+i,b=a+1,c=a+div+1,d=c+1; idx.insert(idx.end(),{a,c,b,b,c,d}); } return TriMesh::build(v,idx); }
static Scene meshScene(int n){ Scene s; s.name="mesh"+std::to_string(n); s.w.reset(new PhysicsWorld()); PhysicsWorld& w=*s.w; BodyDesc f; f.type=BodyType::Static; f.shape.type=ShapeType::Mesh; f.shape.mesh=terrainMesh(30.f,120); w.create(f);
  std::mt19937 rng(5); auto rnd=[&](float a,float b){ return a+(b-a)*(float)(rng()%10000)/10000.f; };
  for(int i=0;i<n;i++){ BodyDesc d; d.shape=(i%3==0)?box({.25f,.25f,.25f}):(i%3==1?sphere(.25f):capsule(.2f,.8f)); d.position={rnd(-25,25),rnd(1.5f,8),rnd(-25,25)}; s.bodies.push_back(w.create(d)); } return s; }
struct Stat { double med=0,p95=0,mean=0,mn=0; };
static Stat stat(std::vector<double> v){ std::sort(v.begin(),v.end()); Stat s; if(v.empty()) return s; s.med=v[v.size()/2]; s.p95=v[std::min(v.size()-1,(size_t)(v.size()*0.95))]; s.mn=v[0]; for(double d:v) s.mean+=d; s.mean/=v.size(); return s; }
static void emit(const std::string& name,const char* what,const char* unit,Stat s,const std::string& extra=""){
  if(json) std::printf("{\"scene\":\"%s\",\"metric\":\"%s\",\"unit\":\"%s\",\"median\":%.4f,\"p95\":%.4f,\"min\":%.4f,\"mean\":%.4f%s}\n",name.c_str(),what,unit,s.med,s.p95,s.mn,s.mean,extra.c_str());
  else std::printf("%-22s %-10s median %9.3f  p95 %9.3f  min %9.3f %s %s\n",name.c_str(),what,s.med,s.p95,s.mn,unit,extra.c_str()); }
static bool want(const std::string& n){ return filter.empty()||n.find(filter)!=std::string::npos; }
static void runScene(Scene& s,JobSystem* js){
  PhysicsWorld& w=*s.w; w.setJobSystem(js); size_t rss0=rssKb(); for(int i=0;i<warm;i++) w.step();
  std::vector<double> total; std::vector<double> ph[5]; uint64_t a0=gAllocs.load(); uint64_t b0=gBytes.load();
  for(int i=0;i<steps;i++){ double t=nowMs(); w.step(); total.push_back(nowMs()-t); const PhysicsStats& st=w.stats(); ph[0].push_back(st.phaseBroadMs); ph[1].push_back(st.phaseNarrowMs); ph[2].push_back(st.phaseSolveMs); ph[3].push_back(st.phaseIntegrateMs); ph[4].push_back(st.phaseSleepMs); }
  uint64_t allocs=gAllocs.load()-a0, bytes=gBytes.load()-b0; const PhysicsStats& st=w.stats(); char ex[256];
  std::snprintf(ex,sizeof ex,",\"bodies\":%u,\"awake\":%u,\"pairs\":%u,\"contacts\":%u,\"allocsPerStep\":%.2f,\"bytesPerStep\":%.0f,\"rssKbDelta\":%ld,\"hash\":\"%016llx\"",st.bodies,st.awake,st.pairs,st.contacts,(double)allocs/steps,(double)bytes/steps,(long)rssKb()-(long)rss0,(unsigned long long)stateHash(w,s.bodies));
  std::string e2=ex; Stat t=stat(total);
  if(json) emit(s.name,"step","ms",t,e2); else { char b[256]; std::snprintf(b,sizeof b,"| bodies %u awake %u pairs %u contacts %u | allocs/step %.1f (%.0f B) | rss+%ldkB | hash %016llx",st.bodies,st.awake,st.pairs,st.contacts,(double)allocs/steps,(double)bytes/steps,(long)rssKb()-(long)rss0,(unsigned long long)stateHash(w,s.bodies)); emit(s.name,"step","ms",t,b); }
  const char* pn[5]={"broad","narrow","solve","integr","sleep"}; if(!json){ std::printf("%22s", ""); for(int i=0;i<5;i++) std::printf(" %s %.2f/%.2f",pn[i],stat(ph[i]).med,stat(ph[i]).p95); std::printf("   (median/p95 ms)\n"); }
  else for(int i=0;i<5;i++) emit(s.name,pn[i],"ms",stat(ph[i])); }
static void benchQueries(JobSystem* js){
  Scene s=pile(2000); PhysicsWorld& w=*s.w; w.setJobSystem(js); for(int i=0;i<300;i++) w.step();
  std::mt19937 rng(9); auto rnd=[&](float a,float b){ return a+(b-a)*(float)(rng()%10000)/10000.f; };
  { const int N=20000; int hit=0; double t=nowMs(); for(int i=0;i<N;i++){ Vec3 o{rnd(-8,8),rnd(5,12),rnd(-8,8)}; Vec3 d=normalize(Vec3{rnd(-.3f,.3f),-1,rnd(-.3f,.3f)}); RayHit h; if(w.raycast(Ray{o,d},30.f,h)) hit++; } double ms=nowMs()-t; if(!json) std::printf("%-22s raycast    %9.3f us/ray  (%d/%d hit, %.0f rays/s)\n","queries2000",ms*1000/N,hit,N,N/ms*1000); else std::printf("{\"scene\":\"queries2000\",\"metric\":\"raycast\",\"unit\":\"us\",\"median\":%.4f}\n",ms*1000/N); }
  { const int N=20000; size_t tot=0; std::vector<BodyHandle> out; ShapeDesc sh=sphere(.6f); double t=nowMs(); for(int i=0;i<N;i++){ Pose p{{rnd(-8,8),rnd(.2f,5),rnd(-8,8)},Quat{}}; w.overlap(sh,p,out); tot+=out.size(); } double ms=nowMs()-t; if(!json) std::printf("%-22s overlap    %9.3f us/query (avg %.1f results)\n","queries2000",ms*1000/N,(double)tot/N); else std::printf("{\"scene\":\"queries2000\",\"metric\":\"overlap\",\"unit\":\"us\",\"median\":%.4f}\n",ms*1000/N); }
  { const int N=5000; int hit=0; ShapeDesc sh=capsule(.3f,1.4f); double t=nowMs(); for(int i=0;i<N;i++){ Pose p{{rnd(-8,8),rnd(6,9),rnd(-8,8)},Quat{}}; ShapeHit h; if(w.sweep(sh,p,{0,-8,0},h)) hit++; } double ms=nowMs()-t; if(!json) std::printf("%-22s sweep      %9.3f us/sweep (%d/%d hit)\n","queries2000",ms*1000/N,hit,N); else std::printf("{\"scene\":\"queries2000\",\"metric\":\"sweep\",\"unit\":\"us\",\"median\":%.4f}\n",ms*1000/N); } }
static void benchCharacter(JobSystem* js,bool slope){
  PhysicsWorld w; w.setJobSystem(js); addPlane(w);
  if(!slope){ for(int i=0;i<40;i++){ BodyDesc d; d.type=BodyType::Static; d.shape=box({3,.1f,.5f}); d.position={i*.5f+.5f,.1f+i*.2f,0}; w.create(d); } }
  else { BodyDesc d; d.type=BodyType::Static; d.shape=box({20,.5f,3}); d.rotation=Quat::fromAxisAngle({0,0,1},.4f); d.position={0,0,0}; w.create(d); }
  for(int i=0;i<200;i++){ BodyDesc d; d.shape=sphere(.25f); d.position={(float)(i%20)*.3f+3,3.f+(i/20)*.6f,(float)(i%7)*.2f-.6f}; w.create(d); }   // background dynamic load
  CharacterDesc cd; cd.position={0,.3f,0}; CharacterController c(w,cd); std::vector<double> v; int n=600; for(int i=0;i<n;i++){ double t=nowMs(); c.move({3,0,0},w.settings.fixedDt); v.push_back(nowMs()-t); w.step(); if(c.position().x>18) c.teleport({0,.3f,0}); }
  Stat s=stat(v); std::string name=slope?"char_slope":"char_stairs"; if(!json) std::printf("%-22s move       median %9.4f  p95 %9.4f ms/move (end y=%.2f x=%.2f grounded=%d)\n",name.c_str(),s.med,s.p95,c.position().y,c.position().x,(int)c.grounded()); else emit(name,"move","ms",s); }
int main(int argc,char** argv){
  for(int i=1;i<argc;i++){ if(!std::strcmp(argv[i],"--threads")&&i+1<argc) threads=std::atoi(argv[++i]); else if(!std::strcmp(argv[i],"--steps")&&i+1<argc) steps=std::atoi(argv[++i]); else if(!std::strcmp(argv[i],"--warm")&&i+1<argc) warm=std::atoi(argv[++i]); else if(!std::strcmp(argv[i],"--json")) json=true; else filter=argv[i]; }
  std::unique_ptr<JobSystem> js; if(threads>0) js.reset(new JobSystem((unsigned)threads));
  if(!json) std::printf("physics_bench: threads=%d (0 = none) steps=%d warm=%d hw=%u\n",threads,steps,warm,std::thread::hardware_concurrency());
  { std::vector<Scene> scenes; auto add=[&](Scene&& s){ if(want(s.name)) { runScene(s,js.get()); } };
    add(pile(1000)); add(pile(2000)); add(pile(4000)); add(pyramid(20)); add(manyStatic(2000,50)); add(meshScene(300)); }
  if(want("queries")) benchQueries(js.get());
  if(want("char_stairs")) benchCharacter(js.get(),false); if(want("char_slope")) benchCharacter(js.get(),true);
  return 0; }
