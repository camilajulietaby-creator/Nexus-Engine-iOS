#pragma once
// Deferred structural changes. Record while iterating (or from jobs, one buffer per chunk), apply with flush() when no view is iterating.
//  - Ops are applied strictly in recording order. Ops whose target entity is stale at apply time are SKIPPED and counted (skipped()), never thrown.
//  - create() returns a placeholder handle (generation 0xFFFFFFFF) usable as target of later add/remove/destroy ops in THE SAME buffer; after flush resolve() maps it to the real Entity.
#include "Registry.h"
namespace nx { namespace ecs {
class CommandBuffer {
public:
  static constexpr uint32_t kPlaceholderGen=0xFFFFFFFFu;
  Entity create(){ resetIfFlushed(); Entity p{(uint32_t)created_.size(),kPlaceholderGen}; created_.push_back(Entity{}); ops_.push_back(std::make_unique<CreateOp>(p.index)); return p; }
  void destroy(Entity e){ resetIfFlushed(); ops_.push_back(std::make_unique<DestroyOp>(e)); }
  template<class T,class... A> void add(Entity e,A&&... a){ resetIfFlushed(); ops_.push_back(std::make_unique<AddOp<T>>(e,T(Registry_make<T>(std::forward<A>(a)...)))); }
  template<class T> void remove(Entity e){ resetIfFlushed(); ops_.push_back(std::make_unique<RemoveOp<T>>(e)); }
  void custom(std::function<void(Registry&)> f){ resetIfFlushed(); ops_.push_back(std::make_unique<CustomOp>(std::move(f))); }
  size_t size()const{ return ops_.size(); }
  size_t skipped()const{ return skipped_; }
  Entity resolve(Entity e)const{ return (e.gen==kPlaceholderGen&&e.index<created_.size())?created_[e.index]:e; }
  // Applies everything; returns the number of ops applied (skipped ones excluded). Throws std::logic_error if a view is iterating (nothing is applied then).
  size_t flush(Registry& r){
    if(r.iterating()) throw std::logic_error("ecs: CommandBuffer::flush while iterating");
    size_t applied=0; skipped_=0; std::vector<std::unique_ptr<Op>> ops; ops.swap(ops_);
    for(auto& o:ops) o->apply(r,*this)?++applied:++skipped_;
    flushed_=true; return applied; }
  static size_t flushAll(Registry& r,std::vector<CommandBuffer>& bufs){ size_t n=0; for(auto& b:bufs) n+=b.flush(r); return n; }   // buffer-index order = deterministic
  void clear(){ ops_.clear(); created_.clear(); skipped_=0; flushed_=false; }
private:
  template<class T,class... A> static T Registry_make(A&&... a){ if constexpr(sizeof...(A)==0) return T(); else if constexpr(std::is_constructible<T,A...>::value) return T(std::forward<A>(a)...); else return T{std::forward<A>(a)...}; }
  void resetIfFlushed(){ if(flushed_){ created_.clear(); skipped_=0; flushed_=false; } }
  struct Op { virtual ~Op()=default; virtual bool apply(Registry&,CommandBuffer&)=0; };
  struct CreateOp:Op { uint32_t slot; explicit CreateOp(uint32_t s):slot(s){} bool apply(Registry& r,CommandBuffer& b)override{ b.created_[slot]=r.create(); return true; } };
  struct DestroyOp:Op { Entity e; explicit DestroyOp(Entity x):e(x){} bool apply(Registry& r,CommandBuffer& b)override{ return r.destroy(b.resolve(e)); } };
  template<class T> struct AddOp:Op { Entity e; T v; AddOp(Entity x,T&& val):e(x),v(std::move(val)){} bool apply(Registry& r,CommandBuffer& b)override{ Entity t=b.resolve(e); if(!r.alive(t)) return false; r.add<T>(t,std::move(v)); return true; } };
  template<class T> struct RemoveOp:Op { Entity e; explicit RemoveOp(Entity x):e(x){} bool apply(Registry& r,CommandBuffer& b)override{ return r.remove<T>(b.resolve(e)); } };
  struct CustomOp:Op { std::function<void(Registry&)> f; explicit CustomOp(std::function<void(Registry&)> x):f(std::move(x)){} bool apply(Registry& r,CommandBuffer&)override{ f(r); return true; } };
  std::vector<std::unique_ptr<Op>> ops_; std::vector<Entity> created_; size_t skipped_=0; bool flushed_=false;
};
}}
