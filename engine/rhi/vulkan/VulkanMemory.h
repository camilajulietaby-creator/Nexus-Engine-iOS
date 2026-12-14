#pragma once
// Small first-fit sub-allocator over vkAllocateMemory blocks (no VMA). One pool per (memory type, linear|optimal) so
// bufferImageGranularity never matters; large requests get a dedicated block; host-visible blocks stay persistently mapped.
#include <vulkan/vulkan.h>
#include <algorithm>
#include <map>
#include <memory>
#include <vector>
namespace nx::rhi::vk {
struct MemAlloc { VkDeviceMemory memory=VK_NULL_HANDLE; VkDeviceSize offset=0, size=0; void* mapped=nullptr; uint32_t pool=0, block=0; bool valid()const{ return memory!=VK_NULL_HANDLE; } };
class MemoryAllocator {
public:
  void init(VkPhysicalDevice pd,VkDevice dev,VkDeviceSize blockSize=32u<<20){ dev_=dev; blockSize_=blockSize; vkGetPhysicalDeviceMemoryProperties(pd,&props_); }
  // `preferred` flags are tried first, then `required`.
  bool allocate(const VkMemoryRequirements& r,VkMemoryPropertyFlags required,VkMemoryPropertyFlags preferred,bool linear,MemAlloc& out){
    for(int pass=0;pass<2;pass++){
      const VkMemoryPropertyFlags want=pass==0?(preferred|required):required; if(pass==1&&want==(preferred|required)) break;
      for(uint32_t t=0;t<props_.memoryTypeCount;t++){
        if(!(r.memoryTypeBits&(1u<<t))||(props_.memoryTypes[t].propertyFlags&want)!=want) continue;
        if(tryType(t,r,linear,out)) return true; }
    }
    return false;
  }
  void free(const MemAlloc& a){
    if(!a.valid()) return; auto& pool=pools_[a.pool]; Block* b=pool.blocks[a.block].get(); if(!b) return;
    live_-=a.size; b->used-=a.size;
    if(b->dedicated){ vkFreeMemory(dev_,b->memory,nullptr); pool.blocks[a.block].reset(); return; }
    auto it=std::lower_bound(b->free.begin(),b->free.end(),a.offset,[](const Range& r,VkDeviceSize o){ return r.off<o; });
    it=b->free.insert(it,Range{a.offset,a.size});
    auto next=it+1; if(next!=b->free.end()&&it->off+it->size==next->off){ it->size+=next->size; b->free.erase(next); }
    if(it!=b->free.begin()){ auto prev=it-1; if(prev->off+prev->size==it->off){ prev->size+=it->size; b->free.erase(it); } }
  }
  void destroyAll(){ for(auto& p:pools_) for(auto& b:p.blocks) if(b){ vkFreeMemory(dev_,b->memory,nullptr); b.reset(); } pools_.clear(); index_.clear(); live_=0; }
  size_t liveBytes()const{ return (size_t)live_; }
private:
  struct Range { VkDeviceSize off,size; };
  struct Block { VkDeviceMemory memory=VK_NULL_HANDLE; VkDeviceSize size=0, used=0; void* mapped=nullptr; bool dedicated=false; std::vector<Range> free; };
  struct Pool { uint32_t type=0; bool linear=true; std::vector<std::unique_ptr<Block>> blocks; };
  static VkDeviceSize alignUp(VkDeviceSize v,VkDeviceSize a){ return (v+a-1)/a*a; }
  bool tryType(uint32_t type,const VkMemoryRequirements& r,bool linear,MemAlloc& out){
    const uint64_t key=((uint64_t)type<<1)|(linear?1u:0u); auto it=index_.find(key); uint32_t pi;
    if(it==index_.end()){ pi=(uint32_t)pools_.size(); pools_.push_back(Pool{type,linear,{}}); index_[key]=pi; } else pi=it->second;
    Pool& pool=pools_[pi]; const bool hostVisible=(props_.memoryTypes[type].propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)!=0;
    const VkDeviceSize align=std::max<VkDeviceSize>(r.alignment,1);
    if(r.size<blockSize_/4){
      for(uint32_t bi=0;bi<pool.blocks.size();bi++){ Block* b=pool.blocks[bi].get(); if(!b||b->dedicated) continue;
        for(auto f=b->free.begin();f!=b->free.end();++f){
          const VkDeviceSize start=alignUp(f->off,align), pad=start-f->off; if(f->size<pad+r.size) continue;
          const VkDeviceSize tailOff=start+r.size, tail=f->off+f->size-tailOff; const VkDeviceSize headOff=f->off;
          if(pad&&tail){ f->size=pad; b->free.insert(f+1,Range{tailOff,tail}); } else if(pad) f->size=pad; else if(tail){ f->off=tailOff; f->size=tail; } else b->free.erase(f);
          (void)headOff; return fill(out,*b,pi,bi,start,r.size); } }
    }
    const bool dedicated=r.size>=blockSize_/4; const VkDeviceSize bsz=dedicated?r.size:blockSize_;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize=bsz; ai.memoryTypeIndex=type; VkDeviceMemory mem=VK_NULL_HANDLE;
    if(vkAllocateMemory(dev_,&ai,nullptr,&mem)!=VK_SUCCESS) return false;
    auto blk=std::make_unique<Block>(); blk->memory=mem; blk->size=bsz; blk->dedicated=dedicated;
    if(hostVisible&&vkMapMemory(dev_,mem,0,VK_WHOLE_SIZE,0,&blk->mapped)!=VK_SUCCESS){ vkFreeMemory(dev_,mem,nullptr); return false; }
    uint32_t bi=(uint32_t)pool.blocks.size(); for(uint32_t i=0;i<pool.blocks.size();i++) if(!pool.blocks[i]){ bi=i; break; }
    if(!dedicated&&r.size<bsz) blk->free.push_back(Range{r.size,bsz-r.size});
    Block& ref=*blk; if(bi==pool.blocks.size()) pool.blocks.push_back(std::move(blk)); else pool.blocks[bi]=std::move(blk);
    return fill(out,ref,pi,bi,0,r.size);
  }
  bool fill(MemAlloc& out,Block& b,uint32_t pool,uint32_t block,VkDeviceSize off,VkDeviceSize size){
    out.memory=b.memory; out.offset=off; out.size=size; out.mapped=b.mapped?(char*)b.mapped+off:nullptr; out.pool=pool; out.block=block; b.used+=size; live_+=size; return true; }
  VkDevice dev_=VK_NULL_HANDLE; VkDeviceSize blockSize_=32u<<20, live_=0; VkPhysicalDeviceMemoryProperties props_{};
  std::vector<Pool> pools_; std::map<uint64_t,uint32_t> index_;
};
}
