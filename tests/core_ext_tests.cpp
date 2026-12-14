// E02: EventBus tests (ordering, unsubscribe during dispatch, re-entrancy, hostile cases, allocation, threads, throughput) + core audit regressions.
#include "core/EventBus.h"
#include "core/Arena.h"
#include "core/Pool.h"
#include "core/JobSystem.h"
#include "core/MemoryBudget.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <stdexcept>
#include <thread>
using namespace nx;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
// Global allocation counter (only counts while armed) to prove the steady state does not allocate.
static std::atomic<long> g_allocs{0}; static std::atomic<bool> g_count{false};
#if defined(__SANITIZE_ADDRESS__)||defined(__SANITIZE_THREAD__)
#define NX_SAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)||__has_feature(thread_sanitizer)
#define NX_SAN 1
#endif
#endif
#ifndef NX_SAN      // sanitizers own operator new/delete: the allocation check is skipped (and reported) there
void* operator new(size_t n){ if(g_count.load(std::memory_order_relaxed)) g_allocs.fetch_add(1,std::memory_order_relaxed); void* p=std::malloc(n?n:1); if(!p) throw std::bad_alloc(); return p; }
void* operator new[](size_t n){ return operator new(n); }
void operator delete(void* p) noexcept{ std::free(p); } void operator delete[](void* p) noexcept{ std::free(p); }
void operator delete(void* p,size_t) noexcept{ std::free(p); } void operator delete[](void* p,size_t) noexcept{ std::free(p); }
#endif
struct Ping{ int v; }; struct Pong{ int v; }; struct Big{ double d[16]; int seq; int th; };
static double now(){ return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void testOrderingAndHandles(){
  EventBus b; std::vector<int> log;
  auto h1=b.subscribe<Ping>([&](const Ping& p){ log.push_back(10+p.v); });
  auto h2=b.subscribe<Ping>([&](const Ping& p){ log.push_back(20+p.v); });
  auto h3=b.subscribe<Ping>([&](const Ping& p){ log.push_back(30+p.v); });
  b.subscribe<Pong>([&](const Pong&){ log.push_back(-1); });
  CHECK(b.emit(Ping{1})==3); CHECK((log==std::vector<int>{11,21,31}));
  CHECK(b.unsubscribe(h2)); log.clear(); CHECK(b.emit(Ping{2})==2); CHECK((log==std::vector<int>{12,32}));
  CHECK(!b.unsubscribe(h2));                                               // double unsubscribe
  auto h4=b.subscribe<Ping>([&](const Ping&){ log.push_back(40); });       // reuses h2's slot
  CHECK(h4.slot==h2.slot&&h4.generation!=h2.generation);
  CHECK(!b.unsubscribe(h2));                                               // stale handle must NOT remove the new subscriber
  log.clear(); b.emit(Ping{0}); CHECK((log==std::vector<int>{10,30,40}));   // order = subscription order, not slot order... h4 is last
  CHECK(!b.unsubscribe(Subscription{})); CHECK(!b.unsubscribe(Subscription{999,0,1})); CHECK(!b.unsubscribe(Subscription{h1.type,12345,1}));
  CHECK(b.emit(Pong{0})==1); CHECK(b.subscriberCount<Ping>()==3);
  { ScopedSubscription sc(b,b.subscribe<Ping>([&](const Ping&){ })); CHECK(b.subscriberCount<Ping>()==4); } CHECK(b.subscriberCount<Ping>()==3);
  (void)h3;
}
static void testUnsubscribeDuringDispatch(){
  EventBus b; std::vector<int> log; Subscription a,c,d;
  a=b.subscribe<Ping>([&](const Ping&){ log.push_back(1); b.unsubscribe(c); });           // removes a LATER handler: it must not run
  c=b.subscribe<Ping>([&](const Ping&){ log.push_back(2); });
  d=b.subscribe<Ping>([&](const Ping&){ log.push_back(3); b.unsubscribe(d); });           // removes itself
  b.emit(Ping{}); CHECK((log==std::vector<int>{1,3})); log.clear(); b.emit(Ping{}); CHECK((log==std::vector<int>{1}));
  CHECK(b.subscriberCount<Ping>()==1);
  // subscribe during dispatch: not called for the running emit, called on the next
  EventBus b2; int late=0, early=0; bool added=false;
  b2.subscribe<Ping>([&](const Ping&){ early++; if(!added){ added=true; for(int i=0;i<64;i++) b2.subscribe<Ping>([&](const Ping&){ late++; }); } });   // 64 adds force vector/deque growth under the running handler
  b2.emit(Ping{}); CHECK(early==1&&late==0); b2.emit(Ping{}); CHECK(early==2&&late==64);
  // a handler that unsubscribes everything (including itself) while running
  EventBus b3; std::vector<Subscription> all; int calls=0;
  for(int i=0;i<8;i++) all.push_back(b3.subscribe<Ping>([&](const Ping&){ calls++; for(auto& s:all) b3.unsubscribe(s); }));
  b3.emit(Ping{}); CHECK(calls==1&&b3.subscriberCount<Ping>()==0); CHECK(b3.emit(Ping{})==0);
}
static void testReentrancy(){
  EventBus b; std::vector<int> log;
  b.subscribe<Ping>([&](const Ping& p){ log.push_back(p.v); if(p.v<3) b.emit(Pong{p.v+100}); });
  b.subscribe<Pong>([&](const Pong& p){ log.push_back(p.v); });
  b.subscribe<Ping>([&](const Ping& p){ log.push_back(p.v+1000); });
  b.emit(Ping{1}); CHECK((log==std::vector<int>{1,101,1001}));                       // nested emit completes before the next handler
  EventBus r; int depthMax=0, cur=0; r.subscribe<Ping>([&](const Ping&){ cur++; if(cur>depthMax) depthMax=cur; r.emit(Ping{}); cur--; });   // unbounded self recursion
  r.emit(Ping{}); CHECK(depthMax==EventBus::kMaxDepth); CHECK(r.stats().droppedDepth>0);
  EventBus f; int n=0, flushRet=-1; f.subscribe<Ping>([&](const Ping&){ n++; flushRet=(int)f.flush(); f.post(Ping{}); });   // flush() inside a handler is refused; posts go to the next flush
  f.post(Ping{}); CHECK(f.flush()==1&&n==1&&flushRet==0); CHECK(f.flush()==1&&n==2);
  EventBus u; Subscription s; int c=0; s=u.subscribe<Ping>([&](const Ping&){ c++; if(c==1){ u.unsubscribe(s); u.emit(Ping{}); } });   // remove self then re-enter: must not be called again
  u.emit(Ping{}); CHECK(c==1);
}
static void testDeferredAndHostile(){
  EventBus b; std::vector<int> log; b.subscribe<Ping>([&](const Ping& p){ log.push_back(p.v); }); b.subscribe<Pong>([&](const Pong& p){ log.push_back(-p.v); });
  b.post(Ping{1}); b.post(Pong{2}); b.post(Ping{3}); CHECK(log.empty()); CHECK(b.pendingBytes()>0);
  CHECK(b.flush()==3); CHECK((log==std::vector<int>{1,-2,3})); CHECK(b.pendingBytes()==0); CHECK(b.flush()==0);
  b.post(Ping{9}); b.clearQueue(); CHECK(b.flush()==0);
  b.post(Pong{5}); b.post(Ping{6}); log.clear(); CHECK(b.flush()==2&&log[0]==-5&&log[1]==6);                                // post order across types
  EventBus e; e.post(Ping{1}); CHECK(e.flush()==1);                                                                         // event type nobody listens to
  EventBus q(256); int ok=0, dropped=0; for(int i=0;i<100;i++) (q.post(Big{}) ? ok : dropped)++; CHECK(ok>0&&dropped>0&&ok+dropped==100&&q.stats().droppedQueueFull==(uint64_t)dropped);   // bounded queue
  EventBus t; t.subscribe<Ping>([](const Ping&){ throw std::runtime_error("boom"); }); int after=0; t.subscribe<Pong>([&](const Pong&){ after++; });
  bool thrown=false; try{ t.emit(Ping{}); }catch(const std::runtime_error&){ thrown=true; } CHECK(thrown); t.emit(Pong{}); CHECK(after==1);   // exception leaves the bus usable
  t.post(Ping{}); t.post(Pong{}); thrown=false; try{ t.flush(); }catch(const std::runtime_error&){ thrown=true; } CHECK(thrown); t.post(Pong{}); CHECK(t.flush()==1&&after==2);
  // wrong thread: everything except post() refuses and is counted
  EventBus w; int hits=0; Subscription ws=w.subscribe<Ping>([&](const Ping&){ hits++; }); size_t r1=99, r2=99; bool sub=true, uns=true;
  std::thread th([&]{ r1=w.emit(Ping{}); r2=w.flush(); sub=w.subscribe<Ping>([](const Ping&){}).valid(); uns=w.unsubscribe(ws); w.post(Ping{}); });
  th.join(); CHECK(r1==0&&r2==0&&!sub&&!uns&&hits==0&&w.stats().wrongThread>=4); CHECK(w.flush()==1&&hits==1);
  EventBus mv; std::thread th2([&]{ mv.bindToCurrentThread(); CHECK(mv.emit(Ping{})==0); mv.subscribe<Ping>([](const Ping&){}); CHECK(mv.emit(Ping{})==1); }); th2.join();
}
static void testAllocationFree(){
  EventBus b; long sum=0; b.subscribe<Ping>([&](const Ping& p){ sum+=p.v; }); b.subscribe<Ping>([&](const Ping& p){ sum+=p.v; }); b.subscribe<Big>([&](const Big& g){ sum+=g.seq; });
  b.reserveQueue(1<<16); for(int i=0;i<1000;i++){ b.post(Ping{1}); b.post(Big{}); } b.flush(); b.emit(Ping{1});                       // warm-up
  g_allocs=0; g_count=true;
  for(int r=0;r<200;r++){ for(int i=0;i<100;i++){ b.emit(Ping{1}); b.post(Ping{1}); b.post(Big{}); } b.flush(); }
  g_count=false; std::printf("  steady-state allocations over 20000 emits + 40000 posts + 200 flushes: %ld\n",g_allocs.load()); 
#ifndef NX_SAN
  CHECK(g_allocs.load()==0);
#else
  std::printf("  (allocation check skipped under sanitizer)\n");
#endif
  CHECK(sum>0);
}
static void testThreadedPost(){
  EventBus b; const int T=4, N=50000; std::vector<int> last(T,-1); std::atomic<bool> go{false}; long total=0; bool orderOk=true;
  b.subscribe<Big>([&](const Big& g){ if(g.seq!=last[g.th]+1) orderOk=false; last[g.th]=g.seq; total++; });
  std::vector<std::thread> ts; std::atomic<long> dropped{0};
  for(int t=0;t<T;t++) ts.emplace_back([&,t]{ while(!go.load()) std::this_thread::yield(); for(int i=0;i<N;i++){ Big g{}; g.seq=i; g.th=t; while(!b.post(g)){ dropped++; g.seq=i; std::this_thread::yield(); } } });   // retry when the bounded queue is full
  double t0=now(); go=true; size_t flushed=0; while(total<(long)T*N){ flushed+=b.flush(); std::this_thread::yield(); } for(auto& t:ts) t.join(); flushed+=b.flush(); double dt=now()-t0;
  CHECK(total==(long)T*N); CHECK(orderOk); CHECK(flushed==(size_t)T*N); std::printf("  4 producer threads x %d posts, main flushing: %ld events in %.3fs = %.2f M events/s (queue-full retries %ld)\n",N,total,dt,total/dt/1e6,dropped.load());
}
static void benchThroughput(){
  EventBus b; volatile long sink=0; const int M=2000000;
  for(int hn:{1,4,16}){ EventBus x; for(int i=0;i<hn;i++) x.subscribe<Ping>([&](const Ping& p){ sink=sink+p.v; }); double t0=now(); for(int i=0;i<M;i++) x.emit(Ping{i}); double dt=now()-t0;
    std::printf("  emit, %2d handlers: %.1f M emits/s = %.1f M handler calls/s\n",hn,M/dt/1e6,M*(double)hn/dt/1e6); }
  b.subscribe<Ping>([&](const Ping& p){ sink=sink+p.v; }); b.reserveQueue(1<<20); const int B=10000; double t0=now(); long n=0;
  for(int r=0;r<200;r++){ for(int i=0;i<B;i++) b.post(Ping{i}); n+=(long)b.flush(); } double dt=now()-t0; std::printf("  post+flush, 1 handler: %.1f M events/s (%ld events)\n",n/dt/1e6,n); CHECK(n==200L*B);
}

// ---- audit regressions (each one failed / crashed before its fix; see docs/project/reports/E02.md) ----
static void testArenaAudit(){
  Arena a(256); void* p=a.alloc(8); CHECK(p);
  CHECK(a.alloc(SIZE_MAX-4)==nullptr); CHECK(a.alloc(SIZE_MAX)==nullptr); CHECK(a.used()==8);       // size wrap-around used to return a pointer past the buffer
  CHECK(a.alloc(8,0)==nullptr); CHECK(a.alloc(8,24)==nullptr); CHECK(a.used()==8);                  // align 0 / non power of two used to produce garbage offsets
  void* q=a.alloc(16,64); CHECK(q&&((uintptr_t)q%64)==0); CHECK(a.alloc(0)!=nullptr); a.reset(); CHECK(a.used()==0&&a.alloc(256)); CHECK(!a.alloc(1));
}
static void testPoolAudit(){
  PoolAllocator huge(SIZE_MAX,4); CHECK(huge.allocate()==nullptr); CHECK(huge.stats().rejected==1);          // block size wrapped to 0: division by zero / heap overflow
  PoolAllocator huge2(SIZE_MAX/2,256); CHECK(huge2.allocate()==nullptr);                                      // block*perChunk wrapped: tiny malloc, writes past it
  PoolAllocator odd(10,4,24); void* x=odd.allocate(); CHECK(x&&((uintptr_t)x%32)==0); CHECK(odd.deallocate(x));   // non power-of-two alignment is rounded up
  PoolAllocator p(32,4); void* a=p.allocate(); CHECK(!p.deallocate((char*)a+1)); CHECK(p.deallocate(a)); CHECK(!p.deallocate(a)); int local; CHECK(!p.deallocate(&local)); CHECK(!p.deallocate(nullptr));
}
static void testBudgetAudit(){
  MemoryBudget m; CHECK(m.tryReserve(MemCategory::Other,5)); CHECK(!m.tryReserve(MemCategory::Other,SIZE_MAX-2)); CHECK(m.used(MemCategory::Other)==5);   // cur+bytes wrapped to 2 and was accepted
  CHECK(!m.tryReserve(MemCategory::Textures,SIZE_MAX)); CHECK(m.used(MemCategory::Textures)==0);
  m.release(MemCategory::Other,SIZE_MAX); CHECK(m.used(MemCategory::Other)==0&&m.underflows()==1);
  MemoryBudget c; std::vector<std::thread> ts; std::atomic<long> okBytes{0}; const size_t chunk=1<<20;   // concurrent reservations never exceed the category limit
  for(int t=0;t<4;t++) ts.emplace_back([&]{ for(int i=0;i<2000;i++){ if(c.tryReserve(MemCategory::Meshes,chunk)){ okBytes+=chunk; if(i%2) { c.release(MemCategory::Meshes,chunk); okBytes-=chunk; } } } }); for(auto& t:ts) t.join();
  CHECK(c.used(MemCategory::Meshes)==(size_t)okBytes.load()); CHECK(c.used(MemCategory::Meshes)<=c.limit(MemCategory::Meshes)); CHECK(c.peakTotal()<=c.totalLimit()+4*chunk);
}
static void testJobAudit(){
  JobSystem js(3); std::atomic<long> sum{0};
  js.parallelFor(100000,0,[&](size_t b,size_t e){ long l=0; for(size_t i=b;i<e;i++) l+=(long)i; sum+=l; }); CHECK(sum.load()==99999L*100000/2);
  sum=0; js.parallelFor(64,1,[&](size_t b,size_t e){ for(size_t i=b;i<e;i++) js.parallelFor(32,1,[&](size_t bb,size_t ee){ sum+=(long)(ee-bb); }); }); CHECK(sum.load()==64*32);   // nested
  std::vector<std::thread> ts; std::atomic<long> tot{0};                                                                                              // concurrent callers
  for(int t=0;t<4;t++) ts.emplace_back([&]{ for(int i=0;i<300;i++) js.parallelFor(257,7,[&](size_t b,size_t e){ tot+=(long)(e-b); }); }); for(auto& t:ts) t.join(); CHECK(tot.load()==4L*300*257);
  { std::vector<int> v(1000,0); js.parallelFor(1000,3,[&](size_t b,size_t e){ for(size_t i=b;i<e;i++) v[i]++; }); bool ok=true; for(int x:v) if(x!=1) ok=false; CHECK(ok); }   // every index exactly once
  for(int i=0;i<50;i++){ JobSystem tmp(2); tmp.parallelFor(10,1,[&](size_t,size_t){}); }                                                           // create/destroy churn
  // exception thrown by a job: before the fix it unwound the caller's stack while workers still used the Task (use-after-scope) or std::terminate'd on a worker
  int caught=0; for(int r=0;r<20;r++){ try{ js.parallelFor(200,1,[&](size_t b,size_t){ if(b%50==7) throw std::runtime_error("job"); }); }catch(const std::runtime_error&){ caught++; } } CHECK(caught==20);
  sum=0; js.parallelFor(1000,10,[&](size_t b,size_t e){ sum+=(long)(e-b); }); CHECK(sum.load()==1000);                                              // still usable
  JobSystem one(1); one.parallelFor(5,1,[&](size_t,size_t){}); CHECK(one.laneCount()==2);
}
int main(){
  std::printf("ordering/handles\n"); testOrderingAndHandles(); std::printf("unsubscribe during dispatch\n"); testUnsubscribeDuringDispatch(); std::printf("re-entrancy\n"); testReentrancy();
  std::printf("deferred + hostile\n"); testDeferredAndHostile(); std::printf("allocation\n"); testAllocationFree(); std::printf("threads\n"); testThreadedPost(); std::printf("throughput\n"); benchThroughput();
  std::printf("audit: arena\n"); testArenaAudit(); std::printf("audit: pool\n"); testPoolAudit(); std::printf("audit: memory budget\n"); testBudgetAudit(); std::printf("audit: job system\n"); testJobAudit();
  std::printf(fails?"core_ext_tests: %d FAILED\n":"core_ext_tests: all passed\n",fails); return fails?1:0;
}
