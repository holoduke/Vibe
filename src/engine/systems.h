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
struct Kind { const char* name; void* (*make)(VulkanEngine&); void (*free)(void*); };
std::vector<Kind>& kinds();      // (systems.cpp: one list for the game and a level's own library, engine/level_code.h)
int  add(Kind k);                // the number of the system of that name: who asks second gets the first one's
void put(Kind k);                // this one in the place of the one of that name
#ifdef _MSC_VER
template<class S> const char* name_of() { return __FUNCSIG__; }
#else
template<class S> const char* name_of() { return __PRETTY_FUNCTION__; }
#endif
// (its number, given out before main() runs: the engine makes one of each in its constructor, so no thread ever makes one)
template<class S> inline const int number = add({ name_of<S>(), [](VulkanEngine& e) -> void* { return new S(e); }, [](void* p) { delete static_cast<S*>(p); } });
// A level's own S (it inherits from Base) is what sys<Base>() gives from here on: before the engine is made.
template<class Base, class S> void stand_in() {
    put({ name_of<Base>(), [](VulkanEngine& e) -> void* { return static_cast<Base*>(new S(e)); }, [](void* p) { delete static_cast<S*>(static_cast<Base*>(p)); } });
}
} // namespace systems
} // namespace vibe
