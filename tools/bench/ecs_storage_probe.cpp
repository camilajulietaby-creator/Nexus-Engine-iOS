// E06 storage decision probe: the real sparse-set nx::ecs::Registry vs a minimal archetype (SoA, one table per component set) prototype written ONLY for this measurement.
// Build Release. Prints ms (best of 5) for identical workloads. Results and the decision are in docs/ecs/ECS.md.
#include "../../engine/ecs/Registry.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <unordered_map>
using namespace nx::ecs;
using Clock=std::chrono::steady_clock;
static double nowMs(){ return std::chrono::duration<double,std::milli>(Clock::now().time_since_epoch()).count(); }
template<class F> static double best(int reps,F&& f){ double b=1e300; for(int i=0;i<reps;i++){ double t=nowMs(); f(); b=std::min(b,nowMs()-t); } return b; }
struct Pos{ float x=0,y=0,z=0; }; struct Vel{ float x=0,y=0,z=0; };
struct T0{ uint32_t v=0; }; struct T1{ uint32_t v=0; }; struct T2{ uint32_t v=0; };
static volatile float sink;
// ---- minimal archetype prototype: bit 0 Pos, 1 Vel, 2..4 tags. Columns exist iff bit set.
struct Arch {
  uint32_t mask=0; std::vector<uint32_t> ents; std::vector<Pos> pos; std::vector<Vel> vel; std::vector<uint32_t> tag[3];
  size_t size()const{ return ents.size(); }
};
struct ArchWorld {
  std::vector<Arch> arch=std::vector<Arch>(32); std::vector<uint32_t> amask, row;       // per entity
  uint32_t create(uint32_t mask){ uint32_t e=(uint32_t)amask.size(); amask.push_back(mask); row.push_back(0); place(e,mask); return e; }
  void place(uint32_t e,uint32_t mask){ Arch& a=arch[mask]; a.mask=mask; row[e]=(uint32_t)a.ents.size(); a.ents.push_back(e); if(mask&1) a.pos.emplace_back(); if(mask&2) a.vel.emplace_back(); for(int k=0;k<3;k++) if(mask&(4u<<k)) a.tag[k].push_back(0); }
  void change(uint32_t e,uint32_t nm){
    uint32_t om=amask[e]; if(om==nm) return; Arch& o=arch[om]; Arch& n=arch[nm]; n.mask=nm; uint32_t r=row[e], nr=(uint32_t)n.ents.size(); n.ents.push_back(e);
    if(nm&1){ n.pos.push_back((om&1)?o.pos[r]:Pos{}); } if(nm&2){ n.vel.push_back((om&2)?o.vel[r]:Vel{}); } for(int k=0;k<3;k++) if(nm&(4u<<k)) n.tag[k].push_back((om&(4u<<k))?o.tag[k][r]:0);
    uint32_t last=(uint32_t)o.ents.size()-1; if(r!=last){ uint32_t m=o.ents[last]; o.ents[r]=m; row[m]=r; if(om&1) o.pos[r]=o.pos[last]; if(om&2) o.vel[r]=o.vel[last]; for(int k=0;k<3;k++) if(om&(4u<<k)) o.tag[k][r]=o.tag[k][last]; }
    o.ents.pop_back(); if(om&1) o.pos.pop_back(); if(om&2) o.vel.pop_back(); for(int k=0;k<3;k++) if(om&(4u<<k)) o.tag[k].pop_back();
    amask[e]=nm; row[e]=nr; }
  template<class F> void each2(F&& f){ for(uint32_t m=0;m<32;m++){ if((m&3)!=3) continue; Arch& a=arch[m]; for(size_t i=0;i<a.ents.size();i++) f(a.pos[i],a.vel[i]); } }
};
int main(int argc,char** argv){
  const size_t N=argc>1?(size_t)atol(argv[1]):1000000; std::mt19937 g(42); std::printf("N=%zu entities, best of 5, ms (lower is better)\n%-46s %10s %10s\n",N,"workload","sparse-set","archetype");
  auto row=[&](const char* n,double s,double a){ std::printf("%-46s %10.2f %10.2f\n",n,s,a); };
  // A: Pos+Vel on every entity, created in order
  { Registry r; ArchWorld w; for(size_t i=0;i<N;i++){ Entity e=r.create(); r.add<Pos>(e,Pos{(float)i,0,0}); r.add<Vel>(e,Vel{1,1,1}); w.create(3); }
    double s=best(5,[&]{ r.view<Pos,const Vel>().each([&](Pos& p,const Vel& v){ p.x+=v.x; p.y+=v.y; p.z+=v.z; }); });
    double a=best(5,[&]{ w.each2([&](Pos& p,Vel& v){ p.x+=v.x; p.y+=v.y; p.z+=v.z; }); }); row("A iterate Pos+Vel, all entities, in order",s,a);
    // E: random access
    std::vector<uint32_t> ids(N); for(size_t i=0;i<N;i++) ids[i]=(uint32_t)i; std::shuffle(ids.begin(),ids.end(),g);
    s=best(5,[&]{ float acc=0; for(uint32_t i:ids) acc+=std::as_const(r).get<Pos>(r.entityAt(i)).x; sink=acc; });
    a=best(5,[&]{ float acc=0; for(uint32_t i:ids) acc+=w.arch[w.amask[i]].pos[w.row[i]].x; sink=acc; }); row("E random get<Pos>(entity)",s,a);
    // B: shuffle the dense order by removing/re-adding Vel in random order, then iterate again
    std::vector<uint32_t> ord=ids; for(uint32_t i:ord){ r.remove<Vel>(r.entityAt(i)); } for(uint32_t i:ord) r.add<Vel>(r.entityAt(i),Vel{1,1,1});
    for(uint32_t i:ord) w.change(i,1); for(uint32_t i:ord) w.change(i,3);
    s=best(5,[&]{ r.view<Pos,const Vel>().each([&](Pos& p,const Vel& v){ p.x+=v.x; p.y+=v.y; p.z+=v.z; }); });
    a=best(5,[&]{ w.each2([&](Pos& p,Vel& v){ p.x+=v.x; p.y+=v.y; p.z+=v.z; }); }); row("B iterate Pos+Vel after random remove/re-add",s,a); }
  // C: 3 random optional tags => 8 archetypes
  { Registry r; ArchWorld w; for(size_t i=0;i<N;i++){ Entity e=r.create(); uint32_t m=3; r.add<Pos>(e); r.add<Vel>(e,Vel{1,1,1}); uint32_t t=g()&7; if(t&1){ r.add<T0>(e); m|=4; } if(t&2){ r.add<T1>(e); m|=8; } if(t&4){ r.add<T2>(e); m|=16; } w.create(m); }
    double s=best(5,[&]{ r.view<Pos,const Vel>().each([&](Pos& p,const Vel& v){ p.x+=v.x; }); });
    double a=best(5,[&]{ w.each2([&](Pos& p,Vel& v){ p.x+=v.x; }); }); row("C iterate Pos+Vel, 8 archetypes (random tags)",s,a);
    s=best(5,[&]{ r.view<Pos,const Vel,const T0,const T1>().each([&](Pos& p,const Vel& v,const T0&,const T1&){ p.x+=v.x; }); });
    a=best(5,[&]{ for(uint32_t m=0;m<32;m++){ if((m&15)!=15) continue; Arch& ar=w.arch[m]; for(size_t i=0;i<ar.size();i++) ar.pos[i].x+=ar.vel[i].x; } }); row("C2 iterate Pos+Vel+T0+T1 (1/4 of entities)",s,a); }
  // D: structural churn: add then remove a tag on every entity in random order
  { Registry r; ArchWorld w; for(size_t i=0;i<N;i++){ Entity e=r.create(); r.add<Pos>(e); r.add<Vel>(e); w.create(3); } std::vector<uint32_t> ids(N); for(size_t i=0;i<N;i++) ids[i]=(uint32_t)i; std::shuffle(ids.begin(),ids.end(),g);
    double s=best(3,[&]{ for(uint32_t i:ids) r.add<T0>(r.entityAt(i)); for(uint32_t i:ids) r.remove<T0>(r.entityAt(i)); });
    double a=best(3,[&]{ for(uint32_t i:ids) w.change(i,7); for(uint32_t i:ids) w.change(i,3); }); row("D add+remove one tag per entity (2N ops)",s,a); }
  // F: create + destroy entities with 2 components
  { double s=best(3,[&]{ Registry r; std::vector<Entity> v; v.reserve(N); for(size_t i=0;i<N;i++){ Entity e=r.create(); r.add<Pos>(e); r.add<Vel>(e); v.push_back(e); } for(Entity e:v) r.destroy(e); });
    double a=best(3,[&]{ ArchWorld w; for(size_t i=0;i<N;i++) w.create(3); }); row("F create N entities with Pos+Vel (+destroy sparse only)",s,a); }
  return 0; }
