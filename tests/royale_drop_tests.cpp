// Madero Royale drop tests (host, mock device): plane path, jump, free fall + glide physics, steering, landing resolution, determinism, hostile inputs.
#include "MockDevice.h"
#include "../editor/Editor.h"
#include "../editor/RoyaleTypes.h"
#include "../editor/RoyaleWorld.h"
#include <cmath>
#include <cstdio>
using namespace nx; using namespace nx::editor; using namespace nx::editor::royale;
int fails=0;
struct Env { MockDevice dev; Renderer renderer{dev}; AssetManagerDesc d{false,false,4,{}}; AssetManager am{renderer,d}; Scene scene; World world{scene,renderer,am}; Editor ed{world}; };
static Match mk(uint32_t seed,int n=30,bool hint=true){ Match m; m.cfg.seed=seed; m.rng=seed*2654435761ull+1; m.phase=MatchPhase::Lobby; m.map.valid=true; m.human=0; m.c.resize(n); for(int i=0;i<n;i++){ m.c[i].id=i; m.c[i].bot=i>0; m.c[i].human=i==0; m.c[i].team=i; }
  if(hint){ const float h[][2]={{15,90},{100,40},{185,200},{235,430},{340,60},{420,120},{490,260},{380,430},{60,300},{285,330},{150,10},{500,400}}; for(auto& p:h) m.map.spawns.push_back(Vec3{p[0],0,p[1]}); } return m; }
static bool inMap(Vec3 p){ return p.x>=0.f&&p.x<=549.f&&p.z>=0.f&&p.z<=450.f; }
static void runAll(Editor& ed,Match& m,float maxT,float dt=1.f/30.f){ for(float t=0;t<maxT;t+=dt){ if(m.c[0].state==CState::InPlane&&m.plane.t>m.plane.length*.45f) dropJump(ed,m,0); dropTick(ed,m,dt); bool all=true; for(auto& c:m.c) if(c.state!=CState::Alive) all=false; if(all) break; } }
int main(){
  std::printf("royale drop\n"); Env E; Editor& ed=E.ed;
  // plane path: crosses the map, over the map at some point, deterministic, seeds differ
  { int cross=0,tot=0; float minS=1e9,maxS=0; for(uint32_t s=1;s<=2000;s++){ Match m=mk(s,2); dropStart(ed,m); const PlanePath& p=m.plane; tot++; CHECK(p.active&&p.t==0.f&&std::isfinite(p.length)&&p.length>600.f&&p.speed>0&&p.height>100.f); const float L=std::sqrt((p.end.x-p.start.x)*(p.end.x-p.start.x)+(p.end.z-p.start.z)*(p.end.z-p.start.z)); CHECK(std::fabs(L-p.length)<.5f);
      bool over=false; for(float t=0;t<=p.length;t+=5.f){ PlanePath q=p; q.t=t; const Vec3 a=dropPlanePos(q); if(inMap(a)) over=true; } cross+=over; CHECK(over); CHECK(!inMap(p.start)&&!inMap(p.end)); minS=std::min(minS,p.start.x); maxS=std::max(maxS,p.start.x); for(auto& c:m.c) CHECK(c.state==CState::InPlane&&std::fabs(c.pos.y-p.height)<.01f); }
    std::printf("  %d/%d plane paths cross the map; start.x range %.0f..%.0f\n",cross,tot,minS,maxS); CHECK(cross==tot&&maxS-minS>400.f);
    Match a=mk(5,2),b=mk(5,2),c=mk(6,2); dropStart(ed,a); dropStart(ed,b); dropStart(ed,c); CHECK(a.plane.start.x==b.plane.start.x&&a.plane.end.z==b.plane.end.z&&a.plane.start.x!=c.plane.start.x); }
  // jump rules
  { Match m=mk(3,3); CHECK(!dropJump(ed,m,0)); dropStart(ed,m); CHECK(dropJump(ed,m,0)&&m.c[0].state==CState::Falling&&!dropJump(ed,m,0)&&!dropJump(ed,m,-1)&&!dropJump(ed,m,3)&&!dropJump(ed,m,1<<30)); bool ev=false; for(auto& e:m.events) if(e.type==EventType::PlaneJump&&e.a==0) ev=true; CHECK(ev);
    dropChute(ed,m,0,true); CHECK(m.c[0].state==CState::Gliding&&m.c[0].chute==1.f); dropChute(ed,m,0,false); CHECK(m.c[0].state==CState::Falling&&m.c[0].chute==0.f); dropChute(ed,m,1,true); CHECK(m.c[1].state==CState::InPlane); dropChute(ed,m,-4,true); dropChute(ed,m,99,false); }
  // physics: free fall speed, glide sink, auto-open at 40 m, landing happens, glide is slower than free fall
  { Match m=mk(4,2); dropStart(ed,m); dropJump(ed,m,0); Combatant& c=m.c[0]; c.aimDir=Vec3{1,0,0}; float maxFall=0,t=0; bool opened=false; float openH=0; while(c.state==CState::Falling&&t<30.f){ dropTick(ed,m,1.f/60.f); t+=1.f/60.f; maxFall=std::max(maxFall,-c.vel.y); if(c.state==CState::Gliding&&!opened){ opened=true; openH=c.pos.y; } }
    std::printf("  free fall: max fall speed %.1f m/s, auto-open at %.1f m after %.1f s\n",maxFall,openH,t); CHECK(opened&&openH<=40.5f&&openH>30.f&&maxFall>35.f&&maxFall<=50.f);
    float sink=0; int n=0; while(c.state==CState::Gliding&&t<120.f){ dropTick(ed,m,1.f/60.f); t+=1.f/60.f; if(c.pos.y<30.f&&c.pos.y>10.f){ sink+=-c.vel.y; n++; } } CHECK(n>0&&sink/n>3.f&&sink/n<8.f); CHECK(c.state==CState::Alive&&c.pos.y<=.1f&&c.chute==0.f&&c.vel.x==0.f); bool land=false; for(auto& e:m.events) if(e.type==EventType::Land&&e.a==0) land=true; CHECK(land); }
  // steering: aim east vs west changes the landing x; dive (sprint) covers more ground than plain glide; opening immediately glides farther than free fall
  { auto run=[&](float ax,bool dive,bool early,float secs=0.f){ Match m=mk(8,2,false); dropStart(ed,m); m.plane.start=Vec3{300,0,200}; m.plane.end=Vec3{301,0,200}; m.plane.t=0; m.plane.length=1000.f; m.c[0].pos=Vec3{300,180,200}; dropJump(ed,m,0); m.c[0].vel={0,0,0}; m.c[0].aimDir=Vec3{ax,0,0}; m.c[0].sprinting=dive; if(early) dropChute(ed,m,0,true); for(int i=0;i<(secs>0?(int)(secs*60):60*120)&&m.c[0].state!=CState::Alive;i++) dropTick(ed,m,1.f/60.f); return m.c[0].pos.x-300.f; };
    const float e=run(1,false,true), w=run(-1,false,true), ed2=run(1,true,true), ff=run(1,false,false); std::printf("  glide east %.0f m, west %.0f m, dive east %.0f m, late open east %.0f m\n",e,w,ed2,ff); CHECK(e>100.f&&w<-100.f&&ff>0.f&&e>ff); const float g3=run(1,false,true,3.f), d3=run(1,true,true,3.f); std::printf("  3 s after opening: glide %.1f m, dive %.1f m\n",g3,d3); CHECK(d3>g3*1.2f); }
  // glide landing always inside map bounds, also when steering out of the map; never outside from any seed / start
  { int bad=0,total=0,maxDt=0; for(uint32_t s=1;s<=300;s++){ Match m=mk(s,12); dropStart(ed,m); const float dt=1.f/20.f; int ticks=0; for(int i=0;i<20*400;i++){ if(m.c[0].state==CState::InPlane&&m.plane.t>m.plane.length*(.2f+.6f*(float)(s%7)/7.f)) dropJump(ed,m,0); m.c[0].aimDir=Vec3{std::cos((float)s),0,std::sin((float)s)}; m.c[0].sprinting=(s%3)==0; dropTick(ed,m,dt); ticks=i; bool all=true; for(auto& c:m.c) if(c.state!=CState::Alive) all=false; if(all) break; }
      for(auto& c:m.c){ total++; if(c.state!=CState::Alive||!inMap(c.pos)||mapPointInWater(c.pos.x,c.pos.z)||!std::isfinite(c.pos.y)||std::fabs(c.pos.y)>1.f||c.vel.x!=0.f){ bad++; if(bad<5) std::printf("  BAD seed %u id %d state %d pos (%.1f,%.1f,%.1f)\n",s,c.id,(int)c.state,c.pos.x,c.pos.y,c.pos.z); } } maxDt=std::max(maxDt,ticks); }
    std::printf("  300 matches x 12 combatants: %d landings checked, %d bad, longest %.0f s\n",total,bad,maxDt/20.f); CHECK(bad==0); }
  // bots jump on schedule and land near their hint area (inside map, spread over several hints)
  { Match m=mk(21,30); dropStart(ed,m); runAll(ed,m,400.f); int alive=0; for(auto& c:m.c) alive+=c.state==CState::Alive; CHECK(alive==30); float mnx=1e9,mxx=-1e9; for(auto& c:m.c){ mnx=std::min(mnx,c.pos.x); mxx=std::max(mxx,c.pos.x); } std::printf("  30 combatants landed, x spread %.0f..%.0f\n",mnx,mxx); CHECK(mxx-mnx>150.f);
    Match a=mk(21,30), b=mk(21,30); dropStart(ed,a); dropStart(ed,b); runAll(ed,a,400.f); runAll(ed,b,400.f); bool same=true; for(int i=0;i<30;i++) same=same&&a.c[i].pos.x==b.c[i].pos.x&&a.c[i].pos.z==b.c[i].pos.z; CHECK(same); }
  // fastDrop = faster plane; landing resolution moves points out of water / outside the map
  { Match m=mk(1,2); m.cfg.fastDrop=true; dropStart(ed,m); CHECK(m.plane.speed>=100.f);
    Vec3 w=dropResolveLanding(ed,Vec3{130,50,380}); CHECK(!mapPointInWater(w.x,w.z)&&inMap(w)&&std::fabs(w.x-130.f)+std::fabs(w.z-380.f)<70.f); Vec3 l=dropResolveLanding(ed,Vec3{455,10,320}); CHECK(!mapPointInWater(l.x,l.z)); Vec3 o=dropResolveLanding(ed,Vec3{-900,10,9000}); CHECK(inMap(o)&&!mapPointInWater(o.x,o.z)); Vec3 ok=dropResolveLanding(ed,Vec3{99,5,200}); CHECK(ok.x==99.f&&ok.z==200.f&&ok.y==0.f); }
  // hostile inputs
  { Match m=mk(2,3); dropStart(ed,m); const float bad[]={NAN,-1.f,0.f,INFINITY,1e30f}; for(float dt:bad) dropTick(ed,m,dt); m.c[0].pos=Vec3{NAN,NAN,NAN}; m.c[0].state=CState::Falling; m.c[0].aimDir=Vec3{NAN,0,NAN}; for(int i=0;i<4000;i++) dropTick(ed,m,.05f); CHECK(std::isfinite(m.c[0].pos.x)&&inMap(m.c[0].pos)&&m.c[0].state==CState::Alive);
    Match e; dropStart(ed,e); dropTick(ed,e,1.f); Match z=mk(2,0); dropStart(ed,z); for(int i=0;i<100;i++) dropTick(ed,z,1.f); Match nm=mk(2,2,false); nm.map.mapMin=Vec3{NAN,0,0}; dropStart(ed,nm); for(int i=0;i<2000;i++) dropTick(ed,nm,.1f); CHECK(std::isfinite(nm.c[1].pos.x));
    Vec3 nanL=dropResolveLanding(ed,Vec3{NAN,NAN,NAN}); CHECK(inMap(nanL)); PlanePath pp; pp.length=0.f; pp.t=NAN; (void)dropPlanePos(pp); }
  std::printf(fails?"ROYALE DROP TESTS FAILED (%d)\n":"ROYALE DROP TESTS PASSED\n",fails); return fails?1:0; }
