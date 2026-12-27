#pragma once
// THE ENGINE'S SYSTEMS (docs/systems/code-map.md "Systems"): one part of the game - the speedboats, the strongbox, the kites -
// with its functions AND its variables in a header of its own, which engine/vk_engine.h never has to know about. A function or
// a variable added to a system rebuilds the files that include that system's header, not the 260 that include vk_engine.h.
//
//   // src/engine/vk_engine/systems/kites.h
//   #include "engine/vk_engine.h"
//   namespace vibe {
//   using KitesSys = VulkanEngine::Sys<struct KitesSysTag>;
//   template<> struct VulkanEngine::Sys<KitesSysTag> : SysBase {      // (a member of the engine: it may use its private parts)
//       using SysBase::SysBase;
//       void tick(float dt);
//       float wind = 0.0f;
//   };
//   }
//   // kites.cpp:       void KitesSys::tick(float dt) { wind += dt; eng.other_engine_function(); }
//   // a caller:        sys<KitesSys>().tick(dt);         (from another system: eng.sys<KitesSys>().tick(dt))
//
// Every system a program calls anywhere is made with the engine and lives as long as it does (what is made on the card is
// given back in a destroy function of its own, as everywhere). perl tools/dev/to_system.pl turns methods of the engine into one.
#include <vector>

namespace vibe {
class VulkanEngine;

struct SysBase {
    VulkanEngine& eng;
    explicit SysBase(VulkanEngine& engine) : eng(engine) {}
    SysBase(const SysBase&) = delete;
    SysBase& operator=(const SysBase&) = delete;
};

namespace systems {
struct Kind { void* (*make)(VulkanEngine&); void (*free)(void*); };
inline std::vector<Kind>& kinds() { static std::vector<Kind> k; return k; }
inline int add(Kind k) { kinds().push_back(k); return int(kinds().size()) - 1; }
// (its number, given out before main() runs: the engine makes one of each in its constructor, so no thread ever makes one)
template<class S> inline const int number = add({ [](VulkanEngine& e) -> void* { return new S(e); }, [](void* p) { delete static_cast<S*>(p); } });
} // namespace systems
} // namespace vibe
