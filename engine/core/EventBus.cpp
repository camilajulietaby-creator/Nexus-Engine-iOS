#include "EventBus.h"
namespace nx {
uint32_t EventBus::nextId(){ static std::atomic<uint32_t> n{0}; return n.fetch_add(1); }
EventBus::EventBus(size_t maxQ):owner_(std::this_thread::get_id()),maxQ_(maxQ){}
EventBus::~EventBus()=default;
void EventBus::bindToCurrentThread(){ owner_.store(std::this_thread::get_id()); }
void EventBus::reserveQueue(size_t bytes){ std::lock_guard<std::mutex> g(qmu_); in_.reserve(bytes); work_.reserve(bytes); }
bool EventBus::unsubscribe(const Subscription& s){
  if(!onOwner()) return false; if(!s.valid()||s.type>=ch_.size()||!ch_[s.type]){ stats_.staleUnsubscribes++; return false; }
  const bool ok=ch_[s.type]->remove(s.slot,s.generation); if(!ok) stats_.staleUnsubscribes++; return ok; }
size_t EventBus::subscriberCount(const Subscription& s)const{ return (s.type<ch_.size()&&ch_[s.type])?ch_[s.type]->liveCount():0; }
size_t EventBus::pendingBytes(){ std::lock_guard<std::mutex> g(qmu_); return in_.size(); }
void EventBus::clearQueue(){ if(!onOwner()) return; std::lock_guard<std::mutex> g(qmu_); in_.clear(); }
size_t EventBus::flush(){
  if(!onOwner()||flushing_) return 0;                       // a handler calling flush() would reorder events: refused
  { std::lock_guard<std::mutex> g(qmu_); work_.clear(); work_.swap(in_); }   // in_ gets the (cleared, warm) previous buffer
  struct G{ EventBus& b; ~G(){ b.flushing_=false; b.work_.clear(); } } g{*this}; flushing_=true; size_t n=0, o=0;   // an exception from a handler drops the rest of this flush
  while(o+sizeof(Rec)<=work_.size()){ Rec r; std::memcpy(&r,work_.data()+o,sizeof r); r.fn(*this,work_.data()+o+sizeof r); o+=sizeof r+r.size; n++; }
  stats_.flushed+=n; return n; }
EventBusStats EventBus::stats(){ EventBusStats s=stats_; std::lock_guard<std::mutex> g(qmu_); s.posted=postedN_; s.droppedQueueFull=droppedFull_.load(); s.wrongThread=wrongThread_.load(); return s; }
}
