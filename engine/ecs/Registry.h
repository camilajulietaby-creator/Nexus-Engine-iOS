#pragma once
// nx::ecs::Registry - sparse-set ECS (storage choice justified by measurement: docs/ecs/ECS.md, tools/bench/ecs_storage_probe.cpp).
//  - generational Entity ids; components registered implicitly by C++ type (componentTypeId<T>()).
//  - one Pool<T> per component type: paged sparse array (entity index -> dense index) + packed dense arrays (entity, data, changed tick, added tick).
//  - Views iterate the SMALLEST pool among the requested types ("driver") in its dense order and look the other types up through their sparse arrays.
//  ORDER GUARANTEE: a view visits entities in the dense order of its driver pool. Dense order = insertion order, except that removing an element moves the
//  LAST dense element into the hole (swap-remove). Replacing a value never reorders. Ties between equally sized pools are broken by template-argument order.
//  The order is deterministic for a given sequence of operations (no hashing, no pointers involved).
//  STRUCTURAL changes (create/destroy/add/remove) while a view is iterating throw std::logic_error; use CommandBuffer (CommandBuffer.h) to defer them.
//  THREADING: a Registry is externally synchronised. The only concurrent use supported is Views::parallelEach* (disjoint entity writes, see below).
//  CHANGE DETECTION: a 32-bit tick (advanceTick()) stamps every add / non-const access; eachChanged(since) filters on it. Comparisons are wrap-safe.
#include "Entity.h"
#include "Serialize.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
namespace nx { namespace ecs {
inline bool tickNewer(uint32_t a,uint32_t b){ return (int32_t)(a-b)>0; }
inline uint32_t nextComponentTypeId(){ static std::atomic<uint32_t> c{0}; return c.fetch_add(1); }
template<class T> uint32_t componentTypeId(){ static const uint32_t id=nextComponentTypeId(); return id; }
template<class... Us> struct Exclude {};
// Runs work inline; same call shape as nx::JobSystem::parallelFor (chunk k = [k*grain, min(count,(k+1)*grain))).
struct SerialExecutor { template<class F> void parallelFor(size_t count,size_t grain,F&& fn){ if(!count) return; if(!grain) grain=count; for(size_t b=0;b<count;b+=grain) fn(b,std::min(count,b+grain)); } };
class Registry;
// ---------------------------------------------------------------- type-erased pool part (sparse set, ticks) ----------------------------------------------------------------
class PoolBase {
public:
  virtual ~PoolBase()=default;
  size_t size()const{ return ents_.size(); }
  uint32_t find(uint32_t ei)const{ size_t p=ei>>kShift; if(p>=pages_.size()) return kNone; const uint32_t* pg=pages_[p].get(); return pg?pg[ei&kMask]:kNone; }
  bool has(uint32_t ei)const{ return find(ei)!=kNone; }
  const std::vector<uint32_t>& entityIndices()const{ return ents_; }
  const uint32_t* changedTicks()const{ return changed_.data(); }
  const uint32_t* addedTicks()const{ return added_.data(); }
  uint32_t* changedTicksMut(){ return changed_.data(); }            // internal (View): write-marking of element d
  uint64_t structVersion()const{ return sv_; }                      // bumped by every add of a NEW element and every remove
  uint32_t lastWriteTick()const{ return lastWrite_; }               // tick of the last add / non-const access / non-const view pass touching this pool
  void touch(){ lastWrite_=*tick_; }
  void markChangedNoTouch(uint32_t d){ changed_[d]=*tick_; }       // internal (View): stamps one element; safe in parallel for distinct d
  uint32_t typeId()const{ return type_; }
  const std::string& name()const{ return name_; }
  bool serializable()const{ return hasCodec_; }
  bool remove(uint32_t ei){
    uint32_t d=find(ei); if(d==kNone) return false; uint32_t last=(uint32_t)ents_.size()-1;
    if(d!=last){ ents_[d]=ents_[last]; changed_[d]=changed_[last]; added_[d]=added_[last]; setSparse(ents_[d],d); moveData(d,last); }
    ents_.pop_back(); changed_.pop_back(); added_.pop_back(); popData(); setSparse(ei,kNone); ++sv_; return true;
  }
  void clear(){ ents_.clear(); changed_.clear(); added_.clear(); pages_.clear(); clearData(); ++sv_; }
  virtual void saveBlock(ByteSink& s)const=0;
  virtual bool loadBlock(ByteSource& s,const Registry& r)=0;
protected:
  static constexpr uint32_t kShift=12, kPage=1u<<kShift, kMask=kPage-1;
  virtual void moveData(size_t dst,size_t src)=0;                   // data[dst] = move(data[src])
  virtual void popData()=0; virtual void clearData()=0;
  uint32_t pushEntry(uint32_t ei){                                  // returns the new dense index; data is pushed by the derived class first
    uint32_t d=(uint32_t)ents_.size(); ents_.push_back(ei); changed_.push_back(*tick_); added_.push_back(*tick_); setSparse(ei,d); ++sv_; lastWrite_=*tick_; return d; }
  void setSparse(uint32_t ei,uint32_t v){
    size_t p=ei>>kShift; if(p>=pages_.size()) pages_.resize(p+1);
    if(!pages_[p]){ if(v==kNone) return; pages_[p].reset(new uint32_t[kPage]); std::fill(pages_[p].get(),pages_[p].get()+kPage,kNone); }
    pages_[p][ei&kMask]=v; }
  friend class Registry;
  std::vector<std::unique_ptr<uint32_t[]>> pages_; std::vector<uint32_t> ents_, changed_, added_;
  uint64_t sv_=0; uint32_t lastWrite_=0, type_=0; const uint32_t* tick_=nullptr; std::string name_; bool hasCodec_=false;
};
template<class T> class Pool final : public PoolBase {
public:
  using Save=std::function<void(const T&,ByteSink&)>; using Load=std::function<bool(T&,ByteSource&)>;
  T* data(){ return data_.data(); } const T* data()const{ return data_.data(); }
  T* tryGet(uint32_t ei){ uint32_t d=find(ei); return d==kNone?nullptr:&data_[d]; }
  const T* tryGet(uint32_t ei)const{ uint32_t d=find(ei); return d==kNone?nullptr:&data_[d]; }
  template<class... A> T& emplace(uint32_t ei,A&&... a){
    T v=make(std::forward<A>(a)...); uint32_t d=find(ei);
    if(d!=kNone){ data_[d]=std::move(v); changed_[d]=*tick_; lastWrite_=*tick_; return data_[d]; }
    data_.push_back(std::move(v)); try{ pushEntry(ei); }catch(...){ data_.pop_back(); throw; } return data_.back(); }
  void markChanged(uint32_t d){ changed_[d]=*tick_; lastWrite_=*tick_; }
  void setCodec(Save s,Load l){ save_=std::move(s); load_=std::move(l); hasCodec_=true; }
  void saveBlock(ByteSink& s)const override{
    s.put<uint32_t>((uint32_t)ents_.size()); for(size_t i=0;i<ents_.size();i++){ s.put<uint32_t>(ents_[i]); save_(data_[i],s); } }
  bool loadBlock(ByteSource& s,const Registry& r)override;
private:
  template<class... A> static T make(A&&... a){ if constexpr(sizeof...(A)==0) return T(); else if constexpr(std::is_constructible<T,A...>::value) return T(std::forward<A>(a)...); else return T{std::forward<A>(a)...}; }
  void moveData(size_t dst,size_t src)override{ data_[dst]=std::move(data_[src]); }
  void popData()override{ data_.pop_back(); } void clearData()override{ data_.clear(); data_.shrink_to_fit(); }
  std::vector<T> data_; Save save_; Load load_;
};
// ---------------------------------------------------------------- change cursor ----------------------------------------------------------------
struct ChangeCursor {   // one per consumer system: begin() returns the `since` value to pass to eachChanged and starts a new tick so later writes are seen next time
  uint32_t last=0; uint32_t begin(class Registry& r);
};
template<class... Ts> class View;
// ---------------------------------------------------------------- registry ----------------------------------------------------------------
class Registry {
public:
  Registry()=default; Registry(const Registry&)=delete; Registry& operator=(const Registry&)=delete;
  // ---- entities
  Entity create(){
    checkStructural("create"); uint32_t i;
    if(!free_.empty()){ i=free_.back(); free_.pop_back(); }
    else { if(gens_.size()>=kNone-1) throw std::length_error("ecs: entity index space exhausted"); i=(uint32_t)gens_.size(); gens_.push_back(1); alive_.push_back(0); }
    alive_[i]=1; ++aliveCount_; return Entity{i,gens_[i]}; }
  bool alive(Entity e)const{ return e.index<gens_.size()&&alive_[e.index]&&gens_[e.index]==e.gen; }
  bool destroy(Entity e){
    checkStructural("destroy"); if(!alive(e)) return false;
    for(auto& p:pools_) if(p) p->remove(e.index);
    alive_[e.index]=0; if(++gens_[e.index]==0) gens_[e.index]=1; free_.push_back(e.index); --aliveCount_; return true; }
  size_t aliveCount()const{ return aliveCount_; } size_t slotCount()const{ return gens_.size(); }
  uint32_t generation(uint32_t index)const{ return gens_[index]; }
  Entity entityAt(uint32_t index)const{ return Entity{index,gens_[index]}; }
  template<class F> void forEachEntity(F&& fn)const{ Guard g(*this); for(uint32_t i=0;i<gens_.size();i++) if(alive_[i]) fn(Entity{i,gens_[i]}); }   // ascending slot order
  void clear(){ checkStructural("clear"); for(auto& p:pools_) if(p) p->clear(); gens_.clear(); alive_.clear(); free_.clear(); aliveCount_=0; }
  // ---- components (structural: add of a new element, remove)
  template<class T,class... A> T& add(Entity e,A&&... a){ checkStructural("add"); requireAlive(e,"add"); return pool<T>().emplace(e.index,std::forward<A>(a)...); }
  template<class T> bool remove(Entity e){ checkStructural("remove"); if(!alive(e)) return false; Pool<T>* p=poolIf<T>(); return p&&p->remove(e.index); }
  template<class T> bool has(Entity e)const{ if(!alive(e)) return false; const Pool<T>* p=poolIf<T>(); return p&&p->has(e.index); }
  template<class T> T& get(Entity e){ requireAlive(e,"get"); Pool<T>* p=poolIf<T>(); uint32_t d=p?p->find(e.index):kNone; if(d==kNone) throw std::out_of_range("ecs: component missing"); p->markChanged(d); return p->data()[d]; }   // marks changed
  template<class T> const T& get(Entity e)const{ requireAlive(e,"get"); const Pool<T>* p=poolIf<T>(); const T* v=p?p->tryGet(e.index):nullptr; if(!v) throw std::out_of_range("ecs: component missing"); return *v; }
  template<class T> T* tryGet(Entity e){ if(!alive(e)) return nullptr; Pool<T>* p=poolIf<T>(); uint32_t d=p?p->find(e.index):kNone; if(d==kNone) return nullptr; p->markChanged(d); return p->data()+d; }   // marks changed
  template<class T> const T* tryGet(Entity e)const{ if(!alive(e)) return nullptr; const Pool<T>* p=poolIf<T>(); return p?p->tryGet(e.index):nullptr; }
  template<class T> size_t count()const{ const Pool<T>* p=poolIf<T>(); return p?p->size():0; }
  template<class T> uint32_t changedTick(Entity e)const{ const Pool<T>* p=poolIf<T>(); uint32_t d=(p&&alive(e))?p->find(e.index):kNone; if(d==kNone) throw std::out_of_range("ecs: component missing"); return p->changedTicks()[d]; }
  template<class T> uint32_t addedTick(Entity e)const{ const Pool<T>* p=poolIf<T>(); uint32_t d=(p&&alive(e))?p->find(e.index):kNone; if(d==kNone) throw std::out_of_range("ecs: component missing"); return p->addedTicks()[d]; }
  template<class T> Pool<T>& pool(){
    uint32_t id=componentTypeId<T>(); if(id>=pools_.size()) pools_.resize(id+1);
    if(!pools_[id]){ auto* p=new Pool<T>(); p->type_=id; p->tick_=&tick_; pools_[id].reset(p); } return *static_cast<Pool<T>*>(pools_[id].get()); }
  template<class T> Pool<T>* poolIf()const{ uint32_t id=componentTypeId<T>(); return id<pools_.size()?static_cast<Pool<T>*>(pools_[id].get()):nullptr; }
  PoolBase* poolBase(uint32_t typeId)const{ return typeId<pools_.size()?pools_[typeId].get():nullptr; }
  // ---- views
  template<class... Ts,class... Us> View<Ts...> view(Exclude<Us...> ex=Exclude<>{});
  // ---- ticks
  uint32_t tick()const{ return tick_; } void advanceTick(){ ++tick_; }
  // ---- iteration guard
  bool iterating()const{ return iter_.load(std::memory_order_acquire)>0; }
  struct Guard { const Registry& r; explicit Guard(const Registry& x):r(x){ r.iter_.fetch_add(1,std::memory_order_acq_rel); } ~Guard(){ r.iter_.fetch_sub(1,std::memory_order_acq_rel); } };
  // ---- serialisation hooks
  template<class T> void registerComponent(const std::string& name,typename Pool<T>::Save save,typename Pool<T>::Load load){
    Pool<T>& p=pool<T>(); auto it=byName_.find(name); if((it!=byName_.end()&&it->second!=&p)||(!p.name_.empty()&&p.name_!=name)) throw std::logic_error("ecs: component name conflict: "+name);
    p.name_=name; byName_[name]=&p; p.setCodec(std::move(save),std::move(load)); }
  template<class T> void registerPod(const std::string& name){   // trivially copyable component: raw bytes
    static_assert(std::is_trivially_copyable<T>::value,"registerPod: T must be trivially copyable");
    registerComponent<T>(name,[](const T& v,ByteSink& s){ s.put(v); },[](T& v,ByteSource& s){ v=s.get<T>(); return s.ok(); }); }
  // Snapshot: slot table (generations, alive flags, free list in order) + one length-prefixed block per registered component. Entity ids survive a round trip exactly.
  // Pools without a codec are not written (counted in *skipped). load() returns false on ANY malformed input and leaves the registry EMPTY (components of unknown names are skipped).
  void save(ByteSink& s,size_t* skipped=nullptr)const;
  bool load(ByteSource& s);
private:
  void checkStructural(const char* what)const{ if(iter_.load(std::memory_order_acquire)>0) throw std::logic_error(std::string("ecs: structural change (")+what+") while iterating; use CommandBuffer"); }
  void requireAlive(Entity e,const char* what)const{ if(!alive(e)) throw std::invalid_argument(std::string("ecs: stale or null entity in ")+what); }
  template<class...> friend class View;
  std::vector<uint32_t> gens_, free_; std::vector<uint8_t> alive_; size_t aliveCount_=0; uint32_t tick_=1;
  std::vector<std::unique_ptr<PoolBase>> pools_; std::unordered_map<std::string,PoolBase*> byName_; mutable std::atomic<int> iter_{0};
};
inline uint32_t ChangeCursor::begin(Registry& r){ uint32_t since=last; last=r.tick(); r.advanceTick(); return since; }
template<class T> bool Pool<T>::loadBlock(ByteSource& s,const Registry& r){
  if(!load_) return false; uint32_t n=s.get<uint32_t>(); if(!s.ok()) return false;
  for(uint32_t i=0;i<n;i++){
    uint32_t ei=s.get<uint32_t>(); if(!s.ok()||ei>=r.slotCount()||!r.alive(r.entityAt(ei))||has(ei)) return false;
    T v{}; if(!load_(v,s)||!s.ok()) return false; data_.push_back(std::move(v)); pushEntry(ei); }
  return true; }
// ---------------------------------------------------------------- view ----------------------------------------------------------------
template<class T,class... Ts> struct IndexOf;
template<class T,class... Ts> struct IndexOf<T,T,Ts...> : std::integral_constant<size_t,0> {};
template<class T,class U,class... Ts> struct IndexOf<T,U,Ts...> : std::integral_constant<size_t,1+IndexOf<T,Ts...>::value> {};
// Ts may be const-qualified: `const T` = read only (never stamps the changed tick); plain `T` = write access (stamps changed on every visited element).
// fn signatures accepted: fn(Entity, Ts&...) or fn(Ts&...).
template<class... Ts> class View {
  static constexpr size_t N=sizeof...(Ts); static_assert(N>0,"View needs at least one component");
  template<class T> using Raw=std::remove_const_t<T>;
public:
  View(Registry& r,std::tuple<Pool<Raw<Ts>>*...> p,std::array<const PoolBase*,8> ex,size_t nex):reg_(&r),pools_(p),excl_(ex),nEx_(nex){}
  size_t sizeHint()const{ return missing()?0:base(driver())->size(); }
  template<class F> void each(F&& fn){ if(missing()) return; Registry::Guard g(*reg_); size_t d=driver(); runRange(std::index_sequence_for<Ts...>{},d,0,base(d)->size(),fn,AllPass{}); stamp(); }
  // Only elements of component Tc whose changed tick is newer than `since` (added counts as changed). Tc must be one of Ts.
  template<class Tc,class F> void eachChanged(uint32_t since,F&& fn){
    static_assert(IndexOf<Raw<Tc>,Raw<Ts>...>::value<N,"Tc not in view"); constexpr size_t K=IndexOf<Raw<Tc>,Raw<Ts>...>::value;
    if(missing()) return; Registry::Guard g(*reg_); size_t d=driver(); const uint32_t* tk=base(K)->changedTicks();
    runRange(std::index_sequence_for<Ts...>{},d,0,base(d)->size(),fn,[=](const uint32_t* di){ return tickNewer(tk[di[K]],since); }); stamp(); }
  // Parallel pass over the driver's dense range. Contract for fn: touch ONLY the components of the visited entity (through the references it receives); no structural
  // change, no access to other entities' data. Under that contract passes are free of data races (each dense slot belongs to exactly one chunk). `Exec` = JobSystem or SerialExecutor.
  template<class Exec,class F> void parallelEach(Exec& ex,size_t grain,F&& fn){
    if(missing()) return; Registry::Guard g(*reg_); size_t d=driver(); size_t n=base(d)->size();
    ex.parallelFor(n,grain,[&](size_t b,size_t e){ runRange(std::index_sequence_for<Ts...>{},d,b,e,fn,AllPass{}); }); stamp(); }
  // Same, with one command buffer per chunk (chunk = begin/grain, grain>=1): fn(Entity, Ts&..., CB&). Flush the buffers in index order afterwards => deterministic result.
  template<class Exec,class CB,class F> void parallelEachCmd(Exec& ex,size_t grain,std::vector<CB>& bufs,F&& fn){
    if(grain==0) throw std::invalid_argument("ecs: parallelEachCmd needs grain>=1"); if(missing()) return;
    Registry::Guard g(*reg_); size_t d=driver(); size_t n=base(d)->size(); size_t chunks=(n+grain-1)/grain; if(bufs.size()<chunks) bufs.resize(chunks);
    ex.parallelFor(n,grain,[&,grain](size_t b,size_t e){ CB& cb=bufs[b/grain]; auto wrap=[&](Entity en,Raw<Ts>&... c){ fn(en,c...,cb); }; runRange(std::index_sequence_for<Ts...>{},d,b,e,wrap,AllPass{},true); }); stamp(); }
  std::vector<Entity> entities(){ std::vector<Entity> out; out.reserve(sizeHint()); each([&](Entity e,Ts&...){ out.push_back(e); }); return out; }
private:
  struct AllPass { bool operator()(const uint32_t*)const{ return true; } };
  bool missing()const{ return std::apply([](auto*... p){ return ((p==nullptr)||...); },pools_); }
  const PoolBase* base(size_t k)const{ const PoolBase* r=nullptr; size_t i=0; std::apply([&](auto*... p){ ((i++==k?(r=p,0):0),...); },pools_); return r; }
  size_t driver()const{ size_t best=0,bs=~(size_t)0; for(size_t k=0;k<N;k++){ size_t s=base(k)->size(); if(s<bs){ bs=s; best=k; } } return best; }
  void stamp(){ std::apply([&](auto*... p){ ((std::is_const<Ts>::value?0:(p->touch(),0)),...); },pools_); }
  template<size_t... I,class F,class P> void runRange(std::index_sequence<I...>,size_t drv,size_t b,size_t e,F& fn,P pred,bool=false){
    const uint32_t* ents=base(drv)->entityIndices().data(); Registry& r=*reg_; uint32_t di[N];
    for(size_t d=b;d<e;++d){
      const uint32_t ei=ents[d]; ((di[I]=(I==drv)?(uint32_t)d:std::get<I>(pools_)->find(ei)),...);
      if(!((di[I]!=kNone)&&...)) continue;
      bool ex=false; for(size_t k=0;k<nEx_;k++) if(excl_[k]->find(ei)!=kNone){ ex=true; break; } if(ex) continue;
      if(!pred(di)) continue;
      ((std::is_const<Ts>::value?void():std::get<I>(pools_)->markChangedNoTouch(di[I])),...);
      call(fn,Entity{ei,r.gens_[ei]},std::get<I>(pools_)->data()[di[I]]...);
    } }
  template<class F,class... Cs> static void call(F& fn,Entity e,Cs&... c){ if constexpr(std::is_invocable<F&,Entity,Cs&...>::value) fn(e,c...); else fn(c...); }
  Registry* reg_; std::tuple<Pool<Raw<Ts>>*...> pools_; std::array<const PoolBase*,8> excl_; size_t nEx_;
};
template<class... Ts,class... Us> View<Ts...> Registry::view(Exclude<Us...>){
  static_assert(sizeof...(Us)<=8,"at most 8 excluded types");
  std::array<const PoolBase*,8> ex{}; size_t n=0; ((poolIf<Us>()?(ex[n++]=poolIf<Us>(),0):0),...);
  return View<Ts...>(*this,std::tuple<Pool<std::remove_const_t<Ts>>*...>(poolIf<std::remove_const_t<Ts>>()...),ex,n); }
inline void Registry::save(ByteSink& s,size_t* skipped)const{
  s.put<uint32_t>(0x4345584Eu); s.put<uint32_t>(1u);
  s.put<uint32_t>((uint32_t)gens_.size()); for(size_t i=0;i<gens_.size();i++){ s.put<uint32_t>(gens_[i]); s.put<uint8_t>(alive_[i]); }
  s.put<uint32_t>((uint32_t)free_.size()); for(uint32_t f:free_) s.put<uint32_t>(f);
  std::vector<const PoolBase*> ps; size_t skip=0;
  for(auto& p:pools_) if(p&&p->size()){ if(p->serializable()) ps.push_back(p.get()); else skip++; }
  std::sort(ps.begin(),ps.end(),[](const PoolBase* a,const PoolBase* b){ return a->name()<b->name(); });   // stable across builds regardless of type-id order
  s.put<uint32_t>((uint32_t)ps.size());
  for(const PoolBase* p:ps){ ByteSink blk; p->saveBlock(blk); s.putString(p->name()); s.put<uint64_t>(blk.size()); s.raw(blk.bytes.data(),blk.size()); }
  if(skipped) *skipped=skip; }
inline bool Registry::load(ByteSource& s){
  checkStructural("load"); clear();
  auto fail=[&]{ clear(); return false; };
  if(s.get<uint32_t>()!=0x4345584Eu||s.get<uint32_t>()!=1u||!s.ok()) return fail();
  uint32_t n=s.get<uint32_t>(); if(!s.ok()||(uint64_t)n*5>s.remaining()) return fail();
  gens_.resize(n); alive_.resize(n); for(uint32_t i=0;i<n;i++){ gens_[i]=s.get<uint32_t>(); alive_[i]=s.get<uint8_t>(); if(alive_[i]>1||gens_[i]==0) return fail(); if(alive_[i]) aliveCount_++; }
  uint32_t nf=s.get<uint32_t>(); if(!s.ok()||(uint64_t)nf*4>s.remaining()) return fail();
  std::vector<uint8_t> seen(n,0);
  for(uint32_t i=0;i<nf;i++){ uint32_t f=s.get<uint32_t>(); if(!s.ok()||f>=n||alive_[f]||seen[f]) return fail(); seen[f]=1; free_.push_back(f); }
  for(uint32_t i=0;i<n;i++) if(!alive_[i]&&!seen[i]) return fail();     // every dead slot must be on the free list
  uint32_t np=s.get<uint32_t>(); if(!s.ok()) return fail();
  for(uint32_t i=0;i<np;i++){
    std::string name=s.getString(); uint64_t len=s.get<uint64_t>(); if(!s.ok()||len>s.remaining()) return fail();
    ByteSource blk=s.sub((size_t)len); auto it=byName_.find(name); if(it==byName_.end()) continue;      // unknown component: skipped
    if(!it->second->loadBlock(blk,*this)||blk.remaining()!=0) return fail(); }
  return s.ok()&&s.remaining()==0?true:fail(); }
}}
