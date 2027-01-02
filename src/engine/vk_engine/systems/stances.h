#pragma once
// people/stances.cpp: how people stand - the table of postures, each outfit as the hands find it, who stands how. A system of the
// engine (engine/systems.h).
#include "anim/stance.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/state/people.h"
#include "npc/stand_pick.h"

#include <atomic>
#include <future>
#include <memory>

namespace vibe {

using StancesSys = VulkanEngine::Sys<struct StancesSysTag>;

template<> struct VulkanEngine::Sys<StancesSysTag> : SysBase {
    using SysBase::SysBase;
    ~Sys();

    // an identity in one of its outfits. shoulder: how far from the middle its cloth begins on top of the shoulders and goes on to the arm (the file's metres; 0: they are bare)
    // nape: up to what height it covers the back of the neck (0: not)
    struct Worn { anim::stance::Hull hull; bool skirt = false; float shoulder = 0.0f, nape = 0.0f; std::atomic<bool> ready{false}; };
    void init();                                  // (when the people are loaded: the outfits are measured on a thread of their own)
    void shutdown();
    bool ok() const { return postures_ > 0; }
    const anim::stance::Table& table() const { return table_; }
    size_t postures() const { return postures_; }
    const Worn* worn(const PersonLook& look) const;                            // null: not measured (yet), or no MetaHuman
    bool pockets(const PersonLook& look) const;
    // Which row somebody stands in who waits, listens or (talks) speaks; -1: none.
    struct Stands { int row = -1; bool left = false, phone = false; uint8_t free = 3; };      // (free: which hands may do something else, 1 left, 2 right)
    Stands stands(const npc::View& v, const PersonLook& look, double clock, bool listens, bool talks);
    void ask(anim::CharacterAnimationInput& in, const Stands& s, const PersonLook& look, uint32_t who) const;
    void shapes(anim::CharacterAnimationInput& in, const PersonLook& look) const;      // (this body's flesh, clothes and head: what a hand lies on - his gestures, standing so or not)
    bool free_arms(int row) const;

private:
    anim::stance::Table table_; size_t postures_ = 0;      // (the postures, the same with the arms free to speak, what idle hands do: npc/stand_pick.h)
    npc::standlife::Visits visits_;
    struct Known { bool ok = false; uint32_t key = 0, cast = 0; Stands s; };
    std::vector<Known> known_;
    struct Head { anim::stance::Skull skull; std::atomic<bool> ready{false}; };
    std::unique_ptr<Head[]> heads_;      // (one an identity)
    std::unique_ptr<Worn[]> worn_; std::future<void> measuring_; std::atomic<bool> stop_{false};
};

}  // namespace vibe
