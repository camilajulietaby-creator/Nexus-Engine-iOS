#pragma once
// E02 event bus. Typed events, generation-safe subscription handles, immediate dispatch (emit) and a deferred queue (post -> flush).
// THREADING RULES: subscribe / unsubscribe / emit / flush / clear* are MAIN-THREAD ONLY (the thread that constructed the bus, or the one that last called
// bindToCurrentThread()); called from another thread they do nothing and are counted in stats().wrongThread. post() is the ONLY thread-safe call (mutex).
// DISPATCH RULES: handlers run in subscription order. A handler added during an emit is NOT called for that emit. A handler removed during an emit is not
// called afterwards (even if it is later in the list); removing itself is safe. emit() from inside a handler is allowed (nested, depth limit kMaxDepth,
// beyond which the event is dropped and counted). flush() delivers exactly the events queued when it starts, in post order; events posted by handlers
// during a flush are delivered by the NEXT flush (so a handler can never starve the frame). Call flush() once per frame at a point of your choosing.
// ALLOCATION: emit() never allocates. post() copies the (trivially copyable) event into a byte queue that is reused (swapped) by flush(): no allocation once
// the queue capacity has been reached (reserveQueue() pre-warms it). subscribe() may allocate (std::function, vectors): do it at load time.
#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>
namespace nx {
struct Subscription { uint32_t type=0, slot=0, generation=0; bool valid()const{ return generation!=0; } };   // generation 0 = never valid
struct EventBusStats { uint64_t emitted=0, delivered=0, posted=0, flushed=0, droppedQueueFull=0, droppedDepth=0, wrongThread=0, staleUnsubscribes=0; };

class EventBus {
public:
  static constexpr int kMaxDepth=32;
  explicit EventBus(size_t maxQueueBytes=4u<<20);
  ~EventBus();
  EventBus(const EventBus&)=delete; EventBus& operator=(const EventBus&)=delete;
  void bindToCurrentThread();                                          // makes the calling thread the dispatch thread
  void reserveQueue(size_t bytes);                                     // pre-warm both queue buffers (call at load time)
  template<class E,class F> Subscription subscribe(F&& fn){ if(!onOwner()) return {}; Channel<E>& c=channel<E>(); return c.add(std::function<void(const E&)>(std::forward<F>(fn)),id<E>()); }
  bool unsubscribe(const Subscription& s);                             // false for stale / foreign / already removed handles
  template<class E> size_t emit(const E& e){ if(!onOwner()) return 0; stats_.emitted++; return channel<E>().dispatch(e,stats_); }   // returns handlers called
  template<class E> bool post(const E& e){                             // thread-safe
    static_assert(std::is_trivially_copyable<E>::value,"posted events are copied into a byte queue: they must be trivially copyable");
    Rec r{&EventBus::deliver<E>,(uint32_t)sizeof(E)}; std::lock_guard<std::mutex> g(qmu_);
    if(in_.size()+sizeof(Rec)+sizeof(E)>maxQ_){ droppedFull_.fetch_add(1,std::memory_order_relaxed); return false; }
    const size_t o=in_.size(); in_.resize(o+sizeof(Rec)+sizeof(E)); std::memcpy(in_.data()+o,&r,sizeof r); std::memcpy(in_.data()+o+sizeof r,&e,sizeof(E)); postedN_++; return true; }
  size_t flush();                                                      // delivers the events queued at call time; returns how many
  size_t pendingBytes();                                               // thread-safe
  size_t subscriberCount(const Subscription& any)const;                // live handlers of that handle's event type
  template<class E> size_t subscriberCount(){ return onOwner()?channel<E>().live:0; }
  void clearQueue();                                                   // main thread: discard pending events
  EventBusStats stats();
private:
  struct Rec { void(*fn)(EventBus&,const void*); uint32_t size; };
  struct ChannelBase { virtual ~ChannelBase()=default; virtual bool remove(uint32_t slot,uint32_t gen)=0; virtual size_t liveCount()const=0; };
  template<class E> struct Channel:ChannelBase {
    struct Slot { std::function<void(const E&)> fn; uint32_t gen=1; bool alive=false; };
    std::deque<Slot> slots;                  // deque: references stay valid when a handler subscribes during dispatch
    std::vector<uint32_t> order, freeList;   // order = subscription order of slot ids (dead ones are compacted when no dispatch is running)
    int depth=0; bool dirty=false; size_t live=0;
    Subscription add(std::function<void(const E&)> f,uint32_t type){
      uint32_t s; if(!freeList.empty()){ s=freeList.back(); freeList.pop_back(); } else { s=(uint32_t)slots.size(); slots.emplace_back(); }
      Slot& sl=slots[s]; sl.fn=std::move(f); sl.alive=true; order.push_back(s); live++; return {type,s,sl.gen}; }
    bool remove(uint32_t s,uint32_t g)override{ if(s>=slots.size()) return false; Slot& sl=slots[s]; if(!sl.alive||sl.gen!=g) return false;
      sl.alive=false; if(++sl.gen==0) sl.gen=1; live--; dirty=true; if(depth==0) compact(); return true; }
    size_t liveCount()const override{ return live; }
    void compact(){ size_t w=0; for(uint32_t s:order){ if(slots[s].alive) order[w++]=s; else { slots[s].fn=nullptr; freeList.push_back(s); } } order.resize(w); dirty=false; }
    size_t dispatch(const E& e,EventBusStats& st){
      if(depth>=kMaxDepth){ st.droppedDepth++; return 0; }
      const size_t n=order.size(); size_t called=0; struct G{ Channel& c; ~G(){ if(--c.depth==0&&c.dirty) c.compact(); } } g{*this}; depth++;   // RAII: a throwing handler cannot leave the channel stuck
      for(size_t i=0;i<n;i++){ Slot& sl=slots[order[i]]; if(!sl.alive) continue; sl.fn(e); called++; st.delivered++; }   // order may grow (not shrink: compaction waits for depth 0)
      return called; }
  };
  static uint32_t nextId();
  template<class E> static uint32_t id(){ static const uint32_t v=nextId(); return v; }
  template<class E> Channel<E>& channel(){ const uint32_t t=id<E>(); if(t>=ch_.size()) ch_.resize(t+1); if(!ch_[t]) ch_[t]=std::make_unique<Channel<E>>(); return static_cast<Channel<E>&>(*ch_[t]); }
  template<class E> static void deliver(EventBus& b,const void* p){ E e; std::memcpy(&e,p,sizeof(E)); b.stats_.emitted++; b.channel<E>().dispatch(e,b.stats_); }
  bool onOwner(){ if(owner_.load(std::memory_order_relaxed)==std::this_thread::get_id()) return true; wrongThread_.fetch_add(1,std::memory_order_relaxed); return false; }
  std::vector<std::unique_ptr<ChannelBase>> ch_;
  std::atomic<std::thread::id> owner_; EventBusStats stats_; size_t maxQ_;
  std::mutex qmu_; std::vector<uint8_t> in_, work_; uint64_t postedN_=0; std::atomic<uint64_t> droppedFull_{0}, wrongThread_{0}; bool flushing_=false;
};
// RAII handle: unsubscribes on destruction (the bus must outlive it).
class ScopedSubscription {
public:
  ScopedSubscription()=default; ScopedSubscription(EventBus& b,Subscription s):bus_(&b),s_(s){}
  ScopedSubscription(ScopedSubscription&& o)noexcept:bus_(o.bus_),s_(o.s_){ o.bus_=nullptr; }
  ScopedSubscription& operator=(ScopedSubscription&& o)noexcept{ if(this!=&o){ reset(); bus_=o.bus_; s_=o.s_; o.bus_=nullptr; } return *this; }
  ~ScopedSubscription(){ reset(); } void reset(){ if(bus_) bus_->unsubscribe(s_); bus_=nullptr; }
private: EventBus* bus_=nullptr; Subscription s_;
};
}
