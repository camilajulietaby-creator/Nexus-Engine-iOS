// E06 ECS benchmarks vs the current nx::Scene on identical data. Host CPU only. Build with -DCMAKE_BUILD_TYPE=Release.
// Usage: ecs_bench [--quick] [--threads N]   (N = JobSystem workers for the parallel rows, default 3)
#include "../../engine/ecs/Ecs.h"
#include "../../engine/core/JobSystem.h"
#include "../../engine/scene/Scene.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
using namespace nx;
using Clock=std::chrono::steady_clock;
static double nowMs(){ return std::chrono::duration<double,std::milli>(Clock::now().time_since_epoch()).count(); }
template<class F> static double best(int reps,F&& f){ double b=1e300; for(int i=0;i<reps;i++){ double t=nowMs(); f(); b=std::min(b,nowMs()-t); } return b; }
static volatile float sink;
static void row(const char* name,size_t n,double ecs,double scene){ std::printf("%-44s %8zu %11.3f %11.3f %9.2fx\n",name,n,ecs,scene,scene>0&&ecs>0?scene/ecs:0.0); }
struct Tag { };
int main(int argc,char** argv){
  bool quick=false; unsigned thr=3; for(int i=1;i<argc;i++){ if(!std::strcmp(argv[i],"--quick")) quick=true; else if(!std::strcmp(argv[i],"--threads")&&i+1<argc) thr=(unsigned)atoi(argv[++i]); }
  JobSystem js(thr); std::printf("hardware_concurrency=%u, JobSystem workers=%u (+caller)\n",std::thread::hardware_concurrency(),js.workerCount());
  std::printf("%-44s %8s %11s %11s %10s\n","benchmark (ms, best of N)","entities","ECS","Scene","Scene/ECS");
  std::vector<size_t> sizes=quick?std::vector<size_t>{10000,100000}:std::vector<size_t>{10000,100000,1000000};
  for(size_t N:sizes){
    const int reps=N>=1000000?3:7; std::mt19937 g(1234); std::uniform_real_distribution<float> u(-10,10);
    std::vector<int> par(N); std::vector<Vec3> P(N); std::vector<Quat> Q(N);
    for(size_t i=0;i<N;i++){ par[i]=(i==0||g()%50==0)?-1:(int)(g()%i); P[i]={u(g),u(g),u(g)}; Q[i]=Quat::fromEulerDeg({u(g)*18,u(g)*18,u(g)*18}); }
    Scene sc; std::vector<Entity> se; se.reserve(N); ecs::Registry r; std::vector<ecs::Entity> ee; ee.reserve(N); ecs::HierarchySystem hs;
    for(size_t i=0;i<N;i++){ Entity s=sc.create("",par[i]<0?Entity{}:se[par[i]]); sc.get(s).position=P[i]; sc.get(s).rotation=Q[i]; se.push_back(s);
      ecs::Entity e=r.create(); r.add<ecs::LocalTransform>(e,ecs::LocalTransform{P[i],Q[i],{1,1,1}}); ee.push_back(e); if(par[i]>=0) ecs::setParent(r,e,ee[par[i]]); }
    // 1. iterate every transform and touch position (write)
    { double e=best(reps,[&]{ r.view<ecs::LocalTransform>().each([&](ecs::LocalTransform& t){ t.position.x+=0.001f; }); });
      double s=best(reps,[&]{ for(size_t i=0;i<N;i++) sc.get(se[i]).position.x+=0.001f; }); row("iterate+write position (all entities)",N,e,s); }
    { double e=best(reps,[&]{ float a=0; r.view<const ecs::LocalTransform>().each([&](const ecs::LocalTransform& t){ a+=t.position.x; }); sink=a; });
      double s=best(reps,[&]{ float a=0; for(size_t i=0;i<N;i++) a+=sc.get(se[i]).position.x; sink=a; }); row("iterate read-only position (all entities)",N,e,s); }
    { ecs::SerialExecutor ser; double e=best(reps,[&]{ r.view<ecs::LocalTransform>().parallelEach(js,8192,[&](ecs::LocalTransform& t){ t.position.x+=0.001f; }); });
      row("iterate+write position, parallelEach (JobSystem)",N,e,0.0); (void)ser; }
    // 3. hierarchy update. Scene: always recomputes everything. ECS: first run = everything, then by dirty fraction.
    for(size_t i=0;i<N;i++){ sc.get(se[i]).position=P[i]; r.get<ecs::LocalTransform>(ee[i]).position=P[i]; }
    // edits are done OUTSIDE the timed region: only the transform update itself is timed (Scene::updateTransforms vs HierarchySystem::run)
    auto bestUpd=[&](int rp,auto&& edit,auto&& upd){ double b=1e300; for(int i=0;i<rp;i++){ edit(); double t=nowMs(); upd(); b=std::min(b,nowMs()-t); } return b; };
    auto editAllS=[&]{ for(size_t i=0;i<N;i++) sc.get(se[i]).position.x+=0.001f; };
    auto editAllE=[&]{ r.view<ecs::LocalTransform>().each([&](ecs::LocalTransform& t){ t.position.x+=0.001f; }); };
    double sFull=bestUpd(reps,editAllS,[&]{ sc.updateTransforms(); });
    { double eFull=bestUpd(reps,editAllE,[&]{ hs.run(r); }); row("hierarchy update: 100% locals changed, serial",N,eFull,sFull);
      double eFullP=bestUpd(reps,editAllE,[&]{ hs.run(r,js,2048); }); row("hierarchy update: 100% locals changed, parallel",N,eFullP,sFull); }
    for(int pct:{10,1}){ std::vector<size_t> pick; for(size_t i=0;i<N;i+=100/pct) pick.push_back(i);
      double e=bestUpd(reps,[&]{ for(size_t i:pick) r.get<ecs::LocalTransform>(ee[i]).position.x+=0.001f; },[&]{ hs.run(r); });
      double sx=bestUpd(reps,[&]{ for(size_t i:pick) sc.get(se[i]).position.x+=0.001f; },[&]{ sc.updateTransforms(); });
      char nm[64]; std::snprintf(nm,sizeof nm,"hierarchy update: %d%% of nodes edited, serial",pct); row(nm,N,e,sx); }
    { double e=bestUpd(reps,[]{},[&]{ hs.run(r); }); double sx=bestUpd(reps,[]{},[&]{ sc.updateTransforms(); }); row("hierarchy update: nothing changed",N,e,sx); }
    // 2. churn on a loaded world: add then remove a component on every entity (ECS) / create+destroy node (Scene has no components: closest = destroy+create leaf nodes)
    { std::vector<uint32_t> ord(N); for(size_t i=0;i<N;i++) ord[i]=(uint32_t)i; std::shuffle(ord.begin(),ord.end(),g);
      double e=best(reps<4?reps:3,[&]{ for(uint32_t i:ord) r.add<Tag>(ee[i]); for(uint32_t i:ord) r.remove<Tag>(ee[i]); });
      ecs::Registry r2; double c=best(reps<4?reps:3,[&]{ std::vector<ecs::Entity> v; v.reserve(N); for(size_t i=0;i<N;i++){ ecs::Entity x=r2.create(); r2.add<ecs::LocalTransform>(x); v.push_back(x); } for(auto x:v) r2.destroy(x); });
      Scene s2; double sc2=best(reps<4?reps:3,[&]{ std::vector<Entity> v; v.reserve(N); for(size_t i=0;i<N;i++) v.push_back(s2.create("")); for(auto x:v) s2.destroy(x); });
      row("churn: add+remove 1 component per entity (2N ops)",N,e,0.0); row("churn: create+destroy entity w/ transform",N,c,sc2); }
  }
  return 0; }
