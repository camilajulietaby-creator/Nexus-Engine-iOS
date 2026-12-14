#pragma once
// ECS entity handle: 32-bit slot index + 32-bit generation. A handle is stale as soon as its slot is destroyed (the generation moves on); stale handles are
// rejected by every Registry call. Generation 0 is never issued; after 2^32-1 reuses of ONE slot the generation wraps (documented limitation, see docs/ecs/ECS.md).
#include <cstdint>
#include <functional>
namespace nx { namespace ecs {
constexpr uint32_t kNone=0xFFFFFFFFu;                       // "no slot / no dense index"
struct Entity {
  uint32_t index=kNone, gen=0;
  constexpr bool null()const{ return index==kNone; }
  constexpr uint64_t id()const{ return ((uint64_t)gen<<32)|index; }                       // stable 64-bit form (serialisation, scripting)
  static constexpr Entity fromId(uint64_t v){ return Entity{(uint32_t)(v&0xFFFFFFFFu),(uint32_t)(v>>32)}; }
  constexpr bool operator==(const Entity& o)const{ return index==o.index&&gen==o.gen; }
  constexpr bool operator!=(const Entity& o)const{ return !(*this==o); }
  constexpr bool operator<(const Entity& o)const{ return id()<o.id(); }
};
inline constexpr Entity kNullEntity{};
}}
namespace std { template<> struct hash<nx::ecs::Entity>{ size_t operator()(const nx::ecs::Entity& e)const noexcept{ return std::hash<uint64_t>()(e.id()); } }; }
