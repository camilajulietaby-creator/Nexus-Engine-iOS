#pragma once
// Parent/child transform hierarchy on top of the Registry (the only ECS header that depends on engine/core: Math.h).
// Components: LocalTransform (authoring data), Parent (optional), WorldMatrix (output, maintained by HierarchySystem).
// HierarchySystem::run():
//   1. (only when the structure changed) assigns every entity a depth, counting-sorts them into levels (parents strictly before children) and caches dense indices;
//      entities that have LocalTransform but no WorldMatrix get one; a stale/dead/transform-less parent makes the entity a root; cycles injected through raw Parent writes are cut (stats.cyclesBroken).
//   2. per level (parallelisable, each entity writes only its own WorldMatrix and reads its parent's, from the previous level): recompute when the local transform changed,
//      the parent's world changed in this pass, the entity was reparented (WorldMatrix::basis != current parent) or the WorldMatrix is new (sentinel basis). A recomputed matrix that is bit-identical
//      to the old one does NOT stamp the changed tick (so children are not dirtied) - same rule as Scene::updateTransforms' `ver`.
//   Dirty tracking = change ticks (Registry.h). A run closes the tick (ChangeCursor), so other systems use their own ChangeCursor.
// Structure changes made through setParent()/add<Parent>/remove<Parent>/destroy are detected; raw writes to a Parent VALUE via get<Parent>() are detected too (pool lastWriteTick).
#include "Registry.h"
#include "../core/Math.h"
#include <cstring>
namespace nx { namespace ecs {
struct LocalTransform { Vec3 position{}; Quat rotation{}; Vec3 scale{1,1,1}; };
struct Parent { Entity entity; };
struct WorldMatrix { Mat4 m{}; Entity basis{}; };      // basis = the parent this matrix was computed against (null for roots)
// Throws std::invalid_argument for stale handles, std::runtime_error for cycles (self included). parent==null detaches.
inline void setParent(Registry& r,Entity child,Entity parent){
  if(!r.alive(child)) throw std::invalid_argument("ecs: setParent stale child");
  if(parent.null()){ r.remove<Parent>(child); return; }
  if(!r.alive(parent)) throw std::invalid_argument("ecs: setParent stale parent");
  size_t guard=0, limit=r.aliveCount()+1;
  for(Entity a=parent; ; ){ if(a==child) throw std::runtime_error("ecs: setParent would create a cycle"); const Parent* p=std::as_const(r).tryGet<Parent>(a); if(!p||!r.alive(p->entity)) break; a=p->entity; if(++guard>limit) throw std::runtime_error("ecs: hierarchy already cyclic"); }
  r.add<Parent>(child,Parent{parent});
}
// Destroys `root` and all descendants. O(#Parent components) (one scan builds the child lists); batch several roots with the vector overload.
inline size_t destroySubtrees(Registry& r,const std::vector<Entity>& roots){
  std::unordered_map<uint32_t,std::vector<Entity>> kids; const Pool<Parent>* pp=r.poolIf<Parent>();
  if(pp){ const uint32_t* ents=pp->entityIndices().data(); for(size_t i=0;i<pp->size();i++) kids[pp->data()[i].entity.index].push_back(r.entityAt(ents[i])); }
  std::vector<Entity> stack, all; for(Entity e:roots) if(r.alive(e)) stack.push_back(e);
  while(!stack.empty()){ Entity e=stack.back(); stack.pop_back(); if(!r.alive(e)) continue; all.push_back(e); auto it=kids.find(e.index); if(it!=kids.end()) for(Entity c:it->second) if(r.alive(c)) stack.push_back(c); }
  size_t n=0; for(Entity e:all) if(r.destroy(e)) n++; return n; }
inline size_t destroySubtree(Registry& r,Entity root){ return destroySubtrees(r,std::vector<Entity>{root}); }
class HierarchySystem {
public:
  struct Stats { size_t entities=0, recomputed=0, levels=0, cyclesBroken=0; bool rebuilt=false; };
  template<class Exec> Stats run(Registry& r,Exec& ex,size_t grain=2048){
    Stats st; uint32_t since=cursor_.begin(r), now=r.tick();
    Pool<LocalTransform>* lp=r.poolIf<LocalTransform>(); if(!lp||lp->size()==0){ entries_.clear(); levelBegin_.assign(1,0); haveKey_=false; return st; }
    Pool<Parent>* pp=r.poolIf<Parent>(); Pool<WorldMatrix>* wp=&r.pool<WorldMatrix>();
    if(!haveKey_||lp->structVersion()!=kLocal_||wp->structVersion()!=kWorld_||(pp?pp->structVersion():0)!=kParent_||(pp&&tickNewer(pp->lastWriteTick(),since))){ rebuild(r,lp,pp,wp,st); st.rebuilt=true; }
    st.entities=entries_.size(); st.levels=levelBegin_.size()-1;
    const LocalTransform* L=lp->data(); WorldMatrix* W=wp->data(); const uint32_t* lT=lp->changedTicks(); uint32_t* wT=wp->changedTicksMut(); const Entry* E=entries_.data();
    std::atomic<size_t> recomputed{0};
    auto body=[&](size_t b,size_t e){
      size_t cnt=0;
      for(size_t k=b;k<e;k++){
        const Entry& en=E[k]; WorldMatrix& w=W[en.world];
        bool dirty=tickNewer(lT[en.local],since)||w.basis!=en.basis||(en.pworld!=kNone&&wT[en.pworld]==now);
        if(!dirty) continue; cnt++;
        const LocalTransform& lt=L[en.local]; Mat4 loc=Mat4::TRS(lt.position,lt.rotation,lt.scale); Mat4 nw=en.pworld==kNone?loc:W[en.pworld].m*loc;
        w.basis=en.basis; if(std::memcmp(nw.m,w.m.m,sizeof nw.m)!=0){ w.m=nw; wT[en.world]=now; }
      }
      recomputed.fetch_add(cnt,std::memory_order_relaxed); };
    for(size_t lv=0;lv+1<levelBegin_.size();lv++){
      size_t b=levelBegin_[lv], e=levelBegin_[lv+1], n=e-b;
      if(n>=2*grain) ex.parallelFor(n,grain,[&](size_t cb,size_t ce){ body(b+cb,b+ce); }); else body(b,e); }
    wp->touch(); st.recomputed=recomputed.load(); return st; }
  Stats run(Registry& r){ SerialExecutor s; return run(r,s); }
  void invalidate(){ haveKey_=false; }
private:
  struct Entry { uint32_t local, world, pworld, pad; Entity basis; };
  void rebuild(Registry& r,Pool<LocalTransform>* lp,Pool<Parent>* pp,Pool<WorldMatrix>* wp,Stats& st){
    const size_t n=lp->size(); { std::vector<uint32_t> miss; for(size_t i=0;i<n;i++) if(!wp->has(lp->entityIndices()[i])) miss.push_back(lp->entityIndices()[i]);
      for(uint32_t ei:miss) { WorldMatrix nw; nw.basis=Entity{0xFFFFFFFEu,0}; wp->emplace(ei,nw); }   // sentinel basis: never equals a real parent -> first pass computes it
       }
    const uint32_t* ents=lp->entityIndices().data(); std::vector<uint32_t> pl(n,kNone); std::vector<Entity> basis(n);
    if(pp) for(size_t i=0;i<n;i++){ uint32_t d=pp->find(ents[i]); if(d==kNone) continue; Entity pe=pp->data()[d].entity; if(!r.alive(pe)||pe.index==ents[i]) continue; uint32_t q=lp->find(pe.index); if(q==kNone) continue; pl[i]=q; basis[i]=pe; }
    std::vector<int32_t> depth(n,-1); std::vector<uint8_t> state(n,0); std::vector<uint32_t> stack; int32_t maxd=0;
    for(size_t i=0;i<n;i++){
      if(state[i]==2) continue; uint32_t c=(uint32_t)i;
      for(;;){ if(state[c]==2) break;
        if(state[c]==1){ uint32_t last=stack.back(); pl[last]=kNone; basis[last]=Entity{}; st.cyclesBroken++; break; }
        state[c]=1; stack.push_back(c); if(pl[c]==kNone) break; c=pl[c]; }
      while(!stack.empty()){ uint32_t u=stack.back(); stack.pop_back(); depth[u]=pl[u]==kNone?0:depth[pl[u]]+1; state[u]=2; maxd=std::max(maxd,depth[u]); } }
    levelBegin_.assign((size_t)maxd+2,0); for(size_t i=0;i<n;i++) levelBegin_[(size_t)depth[i]+1]++;
    for(size_t l=1;l<levelBegin_.size();l++) levelBegin_[l]+=levelBegin_[l-1];
    entries_.assign(n,Entry{}); std::vector<size_t> cur(levelBegin_.begin(),levelBegin_.end()-1);
    for(size_t i=0;i<n;i++){ Entry& en=entries_[cur[(size_t)depth[i]]++]; en.local=(uint32_t)i; en.world=wp->find(ents[i]); en.pworld=pl[i]==kNone?kNone:wp->find(ents[pl[i]]); en.pad=0; en.basis=basis[i]; }
    kLocal_=lp->structVersion(); kWorld_=wp->structVersion(); kParent_=pp?pp->structVersion():0; haveKey_=true; }
  ChangeCursor cursor_; std::vector<Entry> entries_; std::vector<size_t> levelBegin_{0}; uint64_t kLocal_=0,kWorld_=0,kParent_=0; bool haveKey_=false;
};
}}
