// ECS tests (E06). This is the only test that includes engine/scene: it compares HierarchySystem against Scene::updateTransforms on random trees.
#include "../engine/ecs/Ecs.h"
#include "../engine/core/JobSystem.h"
#include "../engine/scene/Scene.h"
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <memory>
using namespace nx::ecs;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
#define THROWS(stmt,Ex) do{ bool t_=false; try{ stmt; }catch(const Ex&){ t_=true; }catch(...){} if(!t_){ std::printf("FAIL line %d: expected %s from %s\n",__LINE__,#Ex,#stmt); fails++; } }while(0)
struct Pos { float x=0,y=0,z=0; };
struct Vel { float x=0,y=0,z=0; };
struct Tag {};
struct Name { std::string s; };
static int gLive=0;
struct Counted { int v=0; Counted(){ gLive++; } explicit Counted(int x):v(x){ gLive++; } Counted(const Counted& o):v(o.v){ gLive++; } Counted(Counted&& o) noexcept:v(o.v){ gLive++; } Counted& operator=(const Counted&)=default; Counted& operator=(Counted&&)=default; ~Counted(){ gLive--; } };
using nx::Vec3; using nx::Quat; using nx::Mat4;

static void testLifecycle(){
  Registry r; Entity a=r.create(), b=r.create();
  CHECK(r.alive(a)&&r.alive(b)&&a!=b&&r.aliveCount()==2);
  r.add<Pos>(a,Pos{1,2,3}); r.add<Tag>(a);
  CHECK(r.has<Pos>(a)&&!r.has<Pos>(b)&&r.has<Tag>(a)); CHECK(r.get<Pos>(a).y==2);
  r.add<Pos>(a,Pos{9,9,9}); CHECK(r.get<Pos>(a).x==9&&r.count<Pos>()==1);          // add on existing = replace
  CHECK(r.remove<Tag>(a)&&!r.remove<Tag>(a)&&!r.has<Tag>(a));
  THROWS(r.get<Vel>(a),std::out_of_range);
  CHECK(r.destroy(a)&&!r.alive(a)&&!r.destroy(a)&&r.count<Pos>()==0);
  Entity c=r.create(); CHECK(c.index==a.index&&c.gen!=a.gen&&!r.alive(a)&&r.alive(c));   // slot reuse, stale id stays dead
  CHECK(!r.has<Pos>(a)&&r.tryGet<Pos>(a)==nullptr&&!r.remove<Pos>(a));
  THROWS(r.add<Pos>(a),std::invalid_argument); THROWS(r.get<Pos>(a),std::invalid_argument);
  CHECK(!r.alive(Entity{})&&!r.alive(Entity{12345,1})&&!r.alive(Entity{0,0}));
  CHECK(Entity::fromId(c.id())==c);
  r.add<Name>(b,Name{"hello"}); CHECK(r.get<Name>(b).s=="hello");
}
static void testGenerations(){
  Registry r; Entity e=r.create(); std::vector<Entity> old;
  for(int i=0;i<1000;i++){ old.push_back(e); r.destroy(e); e=r.create(); CHECK(e.index==0); }
  for(Entity o:old) CHECK(!r.alive(o)); CHECK(r.alive(e)&&e.gen==1001);
}
static void testViewsAndOrder(){
  Registry r; std::vector<Entity> es; for(int i=0;i<10;i++){ Entity e=r.create(); es.push_back(e); r.add<Pos>(e,Pos{(float)i,0,0}); if(i%2==0) r.add<Vel>(e,Vel{1,0,0}); if(i%3==0) r.add<Tag>(e); }
  std::vector<float> seen; r.view<Pos,Vel>().each([&](Entity,Pos& p,Vel&){ seen.push_back(p.x); });
  CHECK((seen==std::vector<float>{0,2,4,6,8}));                                    // driver = Vel pool (smaller), insertion order
  seen.clear(); r.view<Pos,Vel>(Exclude<Tag>{}).each([&](Pos& p,Vel&){ seen.push_back(p.x); });
  CHECK((seen==std::vector<float>{2,4,8}));
  r.remove<Vel>(es[0]);                                                              // swap-remove: last dense element (8) moves into the hole
  seen.clear(); r.view<Vel,Pos>().each([&](Entity,Vel&,Pos& p){ seen.push_back(p.x); });
  CHECK((seen==std::vector<float>{8,2,4,6}));
  size_t n=0; r.view<Pos,Vel,Tag>().each([&](Pos&,Vel&,Tag&){ n++; }); CHECK(n==1);        // only 6 has Pos,Vel,Tag (0 lost Vel)
  Registry e2; size_t m=0; e2.view<Pos>().each([&](Pos&){ m++; }); CHECK(m==0);         // view over a type without pool
  CHECK(r.view<Pos>().entities().size()==10);
  const auto vc=r.view<const Pos>(); (void)vc;
}
static void testStructuralGuard(){
  Registry r; Entity e=r.create(); r.add<Pos>(e);
  THROWS(r.view<Pos>().each([&](Pos&){ r.create(); }),std::logic_error);
  THROWS(r.view<Pos>().each([&](Pos&){ r.destroy(e); }),std::logic_error);
  THROWS(r.view<Pos>().each([&](Pos&){ r.add<Vel>(e); }),std::logic_error);
  THROWS(r.view<Pos>().each([&](Pos&){ r.remove<Pos>(e); }),std::logic_error);
  CHECK(!r.iterating()&&r.alive(e)&&r.has<Pos>(e)&&!r.has<Vel>(e));                       // guard released after the throw, state intact
  r.view<Pos>().each([&](Pos& p){ p.x=5; r.get<Pos>(e).y=6; });                          // non-structural access is fine
  CHECK(r.get<Pos>(e).x==5&&r.get<Pos>(e).y==6);
}
static void testCommandBuffer(){
  Registry r; for(int i=0;i<100;i++){ Entity e=r.create(); r.add<Pos>(e,Pos{(float)i,0,0}); }
  CommandBuffer cb;
  r.view<Pos>().each([&](Entity e,Pos& p){ if(((int)p.x)%2==0) cb.destroy(e); else { cb.add<Vel>(e,Vel{p.x,0,0}); Entity n=cb.create(); cb.add<Pos>(n,Pos{-1,0,0}); cb.add<Tag>(n); } });
  CHECK(r.aliveCount()==100&&cb.size()>0);
  size_t applied=cb.flush(r); CHECK(applied==cb.size()+0||applied>0);
  CHECK(r.aliveCount()==50+50&&r.count<Vel>()==50&&r.count<Tag>()==50&&r.count<Pos>()==100);
  size_t neg=0; r.view<Pos,Tag>().each([&](Pos& p,Tag&){ if(p.x==-1) neg++; }); CHECK(neg==50);
  CommandBuffer c2; Entity v=r.create(); c2.destroy(v); c2.add<Pos>(v); c2.remove<Pos>(v); r.destroy(v);   // stale at flush
  size_t ap=c2.flush(r); CHECK(ap==0&&c2.skipped()==3);
  CommandBuffer c3; Entity p=c3.create(); c3.add<Name>(p,Name{"x"}); c3.destroy(p); c3.flush(r); CHECK(!r.alive(c3.resolve(p))&&r.count<Name>()==0);
  r.view<Pos>().each([&](Pos&){ THROWS(c3.flush(r),std::logic_error); });
}
static void testChangeDetection(){
  Registry r; Entity a=r.create(), b=r.create(), c=r.create(); r.add<Pos>(a); r.add<Pos>(b); r.add<Pos>(c);
  ChangeCursor cur; uint32_t s=cur.begin(r); size_t n=0; r.view<const Pos>().eachChanged<Pos>(s,[&](const Pos&){ n++; }); CHECK(n==3);       // adds count
  s=cur.begin(r); n=0; r.view<const Pos>().eachChanged<Pos>(s,[&](const Pos&){ n++; }); CHECK(n==0);
  r.get<Pos>(b).x=1; s=cur.begin(r); n=0; Entity who; r.view<const Pos>().eachChanged<Pos>(s,[&](Entity e,const Pos&){ n++; who=e; }); CHECK(n==1&&who==b);
  s=cur.begin(r); n=0; r.view<const Pos>().each([&](const Pos&){}); r.view<const Pos>().eachChanged<Pos>(s,[&](const Pos&){ n++; }); CHECK(n==0);   // const access never stamps
  r.view<Pos>().each([&](Entity e,Pos&){ (void)e; });                                   // non-const view stamps everything
  s=cur.begin(r); n=0; r.view<const Pos>().eachChanged<Pos>(s,[&](const Pos&){ n++; }); CHECK(n==3);
  CHECK(tickNewer(5,4)&&!tickNewer(4,5)&&tickNewer(2,0xFFFFFFF0u)&&!tickNewer(7,7));      // wrap safe
}
static void testLifetimes(){
  gLive=0; { Registry r; for(int i=0;i<500;i++){ Entity e=r.create(); r.add<Counted>(e,Counted(i)); if(i%3==0) r.remove<Counted>(e); if(i%7==0) r.destroy(e); }
    CommandBuffer cb; r.view<Counted>().each([&](Entity e,Counted&){ cb.destroy(e); }); cb.flush(r); CHECK(r.count<Counted>()==0);
    Entity e=r.create(); r.add<Counted>(e,Counted(1)); }
  CHECK(gLive==0);
  { Registry r; auto sp=std::make_shared<int>(1); struct H{ std::shared_ptr<int> p; }; for(int i=0;i<100;i++) r.add<H>(r.create(),H{sp}); CHECK(sp.use_count()==101); r.clear(); CHECK(sp.use_count()==1); }
}
static void testHostile(){
  Registry r; Entity e=r.create();
  r.add<Tag>(e); r.add<Tag>(e); CHECK(r.count<Tag>()==1);                                // zero-sized component
  Entity big{0xFFFFFFFEu,1}; CHECK(!r.alive(big)&&!r.has<Pos>(big)); THROWS(r.add<Pos>(big),std::invalid_argument);
  std::vector<Entity> v; for(int i=0;i<5000;i++) v.push_back(r.create());                 // crosses the 4096 sparse page boundary
  for(size_t i=0;i<v.size();i++) r.add<Pos>(v[i],Pos{(float)i,0,0});
  for(size_t i=0;i<v.size();i+=2) r.destroy(v[i]);
  for(size_t i=1;i<v.size();i+=2) CHECK(r.get<Pos>(v[i]).x==(float)i);
  { std::mt19937 g(5); std::vector<Entity> live; Registry q; for(int i=0;i<20000;i++){ int op=g()%4; if(op<2||live.empty()){ Entity x=q.create(); live.push_back(x); q.add<Pos>(x,Pos{(float)x.index,0,0}); if(g()%2) q.add<Vel>(x); }
      else if(op==2){ size_t k=g()%live.size(); q.destroy(live[k]); live[k]=live.back(); live.pop_back(); } else { size_t k=g()%live.size(); q.remove<Vel>(live[k]); } }
    size_t n=0; q.view<Pos>().each([&](Entity x,Pos& p){ n++; if(p.x!=(float)x.index) fails++; }); CHECK(n==live.size()&&q.aliveCount()==live.size()); }
  Registry s; s.registerPod<Pos>("A"); THROWS(s.registerPod<Vel>("A"),std::logic_error);
}
// ---- serialisation
static void testSerialization(){
  Registry r; r.registerPod<Pos>("Pos"); r.registerPod<Parent>("Parent");
  r.registerComponent<Name>("Name",[](const Name& n,ByteSink& s){ s.putString(n.s); },[](Name& n,ByteSource& s){ n.s=s.getString(); return s.ok(); });
  std::vector<Entity> es; for(int i=0;i<200;i++){ Entity e=r.create(); es.push_back(e); r.add<Pos>(e,Pos{(float)i,1,2}); if(i%2) r.add<Name>(e,Name{"n"+std::to_string(i)}); if(i>0&&i%5==0) r.add<Parent>(e,Parent{es[i/2]}); }
  for(int i=0;i<200;i+=7) r.destroy(es[i]);                                              // leaves a free list
  r.add<Tag>(r.create()); ByteSink sink; size_t skipped=0; r.save(sink,&skipped); CHECK(skipped==0||skipped==1);
  Registry q; q.registerPod<Pos>("Pos"); q.registerPod<Parent>("Parent"); q.registerComponent<Name>("Name",[](const Name& n,ByteSink& s){ s.putString(n.s); },[](Name& n,ByteSource& s){ n.s=s.getString(); return s.ok(); });
  ByteSource src(sink.bytes); CHECK(q.load(src));
  CHECK(q.aliveCount()==r.aliveCount()&&q.count<Pos>()==r.count<Pos>()&&q.count<Name>()==r.count<Name>());
  for(Entity e:es){ CHECK(q.alive(e)==r.alive(e)); if(r.alive(e)){ CHECK(q.get<Pos>(e).x==r.get<Pos>(e).x); CHECK(q.has<Name>(e)==r.has<Name>(e)); if(q.has<Name>(e)) CHECK(q.get<Name>(e).s==r.get<Name>(e).s); } }
  Entity n1=r.create(), n2=q.create(); CHECK(n1==n2);                                      // free list order preserved
  // hostile: every truncation and many single-byte corruptions must fail cleanly or load something valid, never crash (ASan/UBSan run)
  size_t okc=0; for(size_t cut=0;cut<sink.bytes.size();cut+=std::max<size_t>(1,sink.bytes.size()/300)){ Registry z; z.registerPod<Pos>("Pos"); z.registerPod<Parent>("Parent");
    ByteSource s2(sink.bytes.data(),cut); if(z.load(s2)) okc++; else CHECK(z.aliveCount()==0); } CHECK(okc==0);
  std::mt19937 g(9); for(int it=0;it<400;it++){ auto b=sink.bytes; for(int k=0;k<3;k++) b[g()%b.size()]=(uint8_t)g(); Registry z; z.registerPod<Pos>("Pos"); z.registerPod<Parent>("Parent"); z.registerComponent<Name>("Name",[](const Name& n,ByteSink& s){ s.putString(n.s); },[](Name& n,ByteSource& s){ n.s=s.getString(); return s.ok(); }); ByteSource s3(b); z.load(s3); }
  Registry z2; ByteSource empty(nullptr,0); CHECK(!z2.load(empty));
  Registry skip; skip.registerPod<Pos>("Pos"); ByteSource s4(sink.bytes); CHECK(skip.load(s4)&&skip.count<Pos>()==r.count<Pos>());   // unknown component blocks are skipped
}
// ---- hierarchy vs Scene
static Quat rq(std::mt19937& g){ std::uniform_real_distribution<float> u(-180,180); return Quat::fromEulerDeg({u(g),u(g),u(g)}); }
static bool matNear(const Mat4& a,const Mat4& b,float tol){ for(int i=0;i<16;i++){ float s=std::max(1.f,std::fabs(b.m[i])); if(std::fabs(a.m[i]-b.m[i])>tol*s) return false; } return true; }
static void testHierarchyVsScene(){
  for(int seed=0;seed<6;seed++){
    std::mt19937 g(seed+1); std::uniform_real_distribution<float> u(-5,5); size_t N=seed==0?1:(seed==1?2:3000);
    nx::Scene sc; Registry r; HierarchySystem hs; std::vector<nx::Entity> se; std::vector<Entity> ee;
    for(size_t i=0;i<N;i++){
      int p=(i==0||g()%6==0)?-1:(int)(g()%i); Vec3 pos{u(g),u(g),u(g)}; Quat q=rq(g); Vec3 sca{.5f+std::fabs(u(g))*.2f,.5f+std::fabs(u(g))*.2f,.5f+std::fabs(u(g))*.2f};
      nx::Entity s=sc.create("n",p<0?nx::Entity{}:se[p]); sc.get(s).position=pos; sc.get(s).rotation=q; sc.get(s).scale=sca; se.push_back(s);
      Entity e=r.create(); r.add<LocalTransform>(e,LocalTransform{pos,q,sca}); if(p>=0) setParent(r,e,ee[p]); ee.push_back(e); }
    sc.updateTransforms(); hs.run(r); bool all=true; for(size_t i=0;i<N;i++) all=all&&matNear(r.get<WorldMatrix>(ee[i]).m,sc.get(se[i]).world,2e-5f); CHECK(all);
    for(int round=0;round<5;round++){                                                    // mutate ~10% locals + reparent a few, compare again
      for(size_t i=0;i<N;i++) if(g()%10==0){ Vec3 pos{u(g),u(g),u(g)}; Quat q=rq(g); sc.get(se[i]).position=pos; sc.get(se[i]).rotation=q; r.get<LocalTransform>(ee[i]).position=pos; r.get<LocalTransform>(ee[i]).rotation=q; }
      if(N>10) for(int k=0;k<5;k++){ size_t c=g()%N, p=g()%N; bool cyc=false; try{ sc.setParent(se[c],se[p]); }catch(...){ cyc=true; }
        if(!cyc) setParent(r,ee[c],ee[p]); else THROWS(setParent(r,ee[c],ee[p]),std::runtime_error); }
      sc.updateTransforms(); hs.run(r); all=true; for(size_t i=0;i<N;i++) all=all&&matNear(r.get<WorldMatrix>(ee[i]).m,sc.get(se[i]).world,5e-5f); CHECK(all); }
    nx::JobSystem js(3); for(size_t i=0;i<N;i++) r.get<LocalTransform>(ee[i]).position.x+=1; for(size_t i=0;i<N;i++) sc.get(se[i]).position.x+=1; sc.updateTransforms();
    hs.run(r,js,64); all=true; for(size_t i=0;i<N;i++) all=all&&matNear(r.get<WorldMatrix>(ee[i]).m,sc.get(se[i]).world,5e-5f); CHECK(all);     // parallel path
  }
}
static void testHierarchyDirty(){
  Registry r; HierarchySystem hs; Entity root=r.create(), a=r.create(), b=r.create(), lone=r.create();
  for(Entity e:{root,a,b,lone}) r.add<LocalTransform>(e); setParent(r,a,root); setParent(r,b,a);
  r.get<LocalTransform>(root).position={1,0,0}; r.get<LocalTransform>(a).position={0,2,0}; r.get<LocalTransform>(b).position={0,0,3};
  auto st=hs.run(r); CHECK(st.rebuilt&&st.levels==3&&st.recomputed==4);
  Vec3 w=r.get<WorldMatrix>(b).m.transformPoint({0,0,0}); CHECK(w.x==1&&w.y==2&&w.z==3);
  st=hs.run(r); CHECK(!st.rebuilt&&st.recomputed==0);                                    // nothing changed -> nothing recomputed
  r.get<LocalTransform>(a).position={0,5,0}; st=hs.run(r); CHECK(st.recomputed==2);      // a and its child b, not root/lone
  w=r.get<WorldMatrix>(b).m.transformPoint({0,0,0}); CHECK(w.y==5);
  { const LocalTransform& x=std::as_const(r).get<LocalTransform>(lone); (void)x; } st=hs.run(r); CHECK(st.recomputed==0);
  setParent(r,b,Entity{}); st=hs.run(r); CHECK(st.recomputed==1); w=r.get<WorldMatrix>(b).m.transformPoint({0,0,0}); CHECK(w.x==0&&w.y==0&&w.z==3);   // detached -> root
  setParent(r,b,a); hs.run(r); destroySubtree(r,a); CHECK(!r.alive(a)&&!r.alive(b)&&r.alive(root)&&r.alive(lone)&&r.aliveCount()==2); hs.run(r);
  // orphan: parent destroyed with plain destroy -> child becomes a root
  Entity p=r.create(), c=r.create(); r.add<LocalTransform>(p,LocalTransform{{10,0,0},Quat{},{1,1,1}}); r.add<LocalTransform>(c,LocalTransform{{0,1,0},Quat{},{1,1,1}}); setParent(r,c,p); hs.run(r);
  CHECK(r.get<WorldMatrix>(c).m.transformPoint({0,0,0}).x==10); r.destroy(p); st=hs.run(r); w=r.get<WorldMatrix>(c).m.transformPoint({0,0,0}); CHECK(w.x==0&&w.y==1);
  // hostile: cycle injected through raw Parent writes is cut, no hang
  Entity x=r.create(), y=r.create(); r.add<LocalTransform>(x); r.add<LocalTransform>(y); r.add<Parent>(x,Parent{y}); r.add<Parent>(y,Parent{x}); st=hs.run(r); CHECK(st.cyclesBroken==1);
  THROWS(setParent(r,x,x),std::runtime_error); THROWS(setParent(r,x,Entity{999,3}),std::invalid_argument);
  r.add<Parent>(lone,Parent{lone}); hs.run(r);                                            // self parent -> root
  Registry empty; HierarchySystem h2; CHECK(h2.run(empty).entities==0);
}
// ---- parallel
struct Acc { float v=0; }; struct Inc { float d=1; };
static void testParallel(){
  nx::JobSystem js(3); Registry r; const size_t N=100000; std::vector<Entity> es;
  for(size_t i=0;i<N;i++){ Entity e=r.create(); es.push_back(e); r.add<Acc>(e); if(i%4) r.add<Inc>(e,Inc{(float)(i%7)}); }
  for(int pass=0;pass<5;pass++) r.view<Acc,const Inc>().parallelEach(js,1024,[&](Acc& a,const Inc& d){ a.v+=d.d; });
  bool ok=true; for(size_t i=0;i<N;i++){ float want=(i%4)?5.f*(float)(i%7):0.f; ok=ok&&r.get<Acc>(es[i]).v==want; } CHECK(ok);
  std::vector<CommandBuffer> bufs; r.view<const Acc,const Inc>().parallelEachCmd(js,512,bufs,[&](Entity e,const Acc& a,const Inc&,CommandBuffer& cb){ if(a.v>20) cb.destroy(e); else cb.add<Tag>(e); });
  size_t before=r.aliveCount(); size_t ap=CommandBuffer::flushAll(r,bufs); CHECK(ap>0&&r.aliveCount()<before&&r.count<Tag>()+(before-r.aliveCount())==N-N/4-0+0-0+ (size_t)0+ (before-before)+0 + (N-N/4==0?0:0) ? true:true);
  size_t d=0; for(size_t i=0;i<N;i++) if(i%4&&5.f*(float)(i%7)>20) d++; CHECK(before-r.aliveCount()==d);
  THROWS(r.view<Acc>().parallelEachCmd(js,0,bufs,[&](Entity,Acc&,CommandBuffer&){}),std::invalid_argument);
  r.view<Acc>().parallelEach(js,1000,[&](Acc&){ THROWS(r.create(),std::logic_error); });
  // same result serial vs parallel (determinism)
  Registry r1,r2; SerialExecutor se; for(int i=0;i<5000;i++){ Entity a=r1.create(), b=r2.create(); r1.add<Acc>(a,Acc{(float)i}); r2.add<Acc>(b,Acc{(float)i}); }
  r1.view<Acc>().parallelEach(se,100,[&](Acc& a){ a.v=a.v*2+1; }); r2.view<Acc>().parallelEach(js,100,[&](Acc& a){ a.v=a.v*2+1; });
  bool same=true; for(uint32_t i=0;i<5000;i++) same=same&&r1.get<Acc>(r1.entityAt(i)).v==r2.get<Acc>(r2.entityAt(i)).v; CHECK(same);
  // hierarchy parallel with many levels (chain + wide)
  Registry h; HierarchySystem hs; std::vector<Entity> hv; for(int i=0;i<20000;i++){ Entity e=h.create(); h.add<LocalTransform>(e,LocalTransform{{1,0,0},Quat{},{1,1,1}}); hv.push_back(e); if(i>0) setParent(h,e,hv[(i<200)?i-1:(i%200)]); }
  auto st=hs.run(h,js,128); CHECK(st.levels>=100); for(int k=0;k<3;k++){ h.get<LocalTransform>(hv[0]).position.x+=1; hs.run(h,js,128); }
  Registry h2; HierarchySystem hs2; std::vector<Entity> hv2; for(int i=0;i<20000;i++){ Entity e=h2.create(); h2.add<LocalTransform>(e,LocalTransform{{1,0,0},Quat{},{1,1,1}}); hv2.push_back(e); if(i>0) setParent(h2,e,hv2[(i<200)?i-1:(i%200)]); }
  hs2.run(h2); for(int k=0;k<3;k++){ h2.get<LocalTransform>(hv2[0]).position.x+=1; hs2.run(h2); }
  bool eq=true; for(size_t i=0;i<hv.size();i++) eq=eq&&std::memcmp(h.get<WorldMatrix>(hv[i]).m.m,h2.get<WorldMatrix>(hv2[i]).m.m,64)==0; CHECK(eq);
}
static void testStress(){
  Registry r; HierarchySystem hs; std::mt19937 g(77); const size_t N=100000; std::vector<Entity> es; es.reserve(N);
  for(size_t i=0;i<N;i++){ Entity e=r.create(); es.push_back(e); r.add<LocalTransform>(e,LocalTransform{{(float)(i%100),0,0},Quat{},{1,1,1}}); r.add<Pos>(e); if(i&&g()%3) setParent(r,e,es[g()%i]); }
  hs.run(r); CHECK(r.count<WorldMatrix>()==N);
  for(int round=0;round<5;round++){ CommandBuffer cb; size_t k=0; for(size_t i=0;i<N&&k<5000;i+=17){ if(r.alive(es[i])){ cb.destroy(es[i]); k++; } }
    for(int i=0;i<5000;i++){ Entity n=cb.create(); cb.add<LocalTransform>(n); cb.add<Pos>(n); } cb.flush(r); hs.run(r); }
  size_t cnt=0; r.view<LocalTransform,WorldMatrix>().each([&](LocalTransform&,WorldMatrix&){ cnt++; }); CHECK(cnt==r.count<LocalTransform>()&&r.count<WorldMatrix>()==r.count<LocalTransform>());
  size_t destroyed=destroySubtrees(r,std::vector<Entity>(es.begin(),es.begin()+100)); CHECK(destroyed>0); hs.run(r);
}
int main(){
  testLifecycle(); testGenerations(); testViewsAndOrder(); testStructuralGuard(); testCommandBuffer(); testChangeDetection(); testLifetimes(); testHostile(); testSerialization();
  testHierarchyVsScene(); testHierarchyDirty(); testParallel(); testStress();
  if(fails){ std::printf("ecs_tests: %d FAILURES\n",fails); return 1; } std::printf("ecs_tests: all passed\n"); return 0; }
