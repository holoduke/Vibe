#pragma once
// people/face_mix.cpp: a system of the engine (engine/systems.h) - everybody's mixed face and his own body on the card (engine/face_mix.h,
// engine/body_type.h), and that body for who poses it: what an arm or a hand meets.
#include "engine/vk_engine.h"
#include "anim/limb_guard.h"
#include "anim/stance.h"
#include "engine/body_type.h"
#include "engine/build_fit.h"
#include "engine/face_mix.h"
#include "engine/jobs.h"
#include "engine/vk_engine/state/people.h"

#include <array>
#include <atomic>
#include <memory>
#include <unordered_map>

namespace vibe {

using FaceMixSys = VulkanEngine::Sys<struct FaceMixSysTag>;

template<> struct VulkanEngine::Sys<FaceMixSysTag> : SysBase {
    using SysBase::SysBase;
    static constexpr uint32_t kBinding = 91;      // in the scene set (core/descriptors.cpp; shaders/face_mix.glsl)
    static constexpr int kHairMaps = 64, kHairWide = 96, kHairHigh = 64;      // (shaders/face_mix.glsl hair_grown: where hair grows on a head)
    static constexpr int kSlots = 192;            // people kept: everybody drawn, and who was so lately (146 KB each)

    void create();                                // (descriptors.cpp) the buffer and its binding
    void init(const std::vector<std::string>& cast, const std::vector<int>& tiles);      // (init_people) the files are read by a worker; `cast`: the identities' names by number, `tiles`: their skins
    void destroy();
    VkBuffer buffer() { make(); return buf_; }      // (render/body_rt.cpp: whoever comes first makes it)
    // The palette's row 93 of a person of identity `mh`: x = 1 + his face's first texel (0 from afar, mesh level 2: a face 13 pixels high -
    // unless he wears another's haircut), y = 1 + his body's; 0 while they are worked out and for who is as the cast made him. When he is drawn.
    glm::vec4 row(int mh, const PersonLook& look, int mesh_level);      // (z: from where on his shirt covers the tops of his shoulders)
    // His body as the limb guard, a free arm and a resting hand know it; null: his build's own. (Read by the jobs that pose people:
    // it stays as it is until the frame is drawn.)
    struct Flesh { anim::limb::Body body; build_fit::Trunk trunk; anim::stance::Hull hull; std::atomic<int> hull_fit{ -1 }; };      // (hull_fit: the outfit the hull is of)
    const Flesh* flesh(const PersonLook& look) const;
    // Who he is made of, and how many of the indices of an identity's hair file (by level) are not beard. False: not known (yet).
    bool recipe(int mh, uint32_t person, bool hat, facemix::Recipe& out) const;
    int  identity(int head) const { return head >= 0 && size_t(head) < identity_of_.size() ? identity_of_[size_t(head)] : -1; }
    uint32_t scalp(int mh, int level) const;
    // What goes beside the skin's tile in a look's row 0 w: whose beard and whose haircut grow on it (heads.map; -1: none).
    // No beard on a skin with a stubble painted on: a day's growth instead of the paint. cut kCut: cropped, by a hairline of who it is.
    static constexpr int kCut = -2, kStubble = 62;
    float grown(int tile, int beard, int cut, uint32_t person) const;

private:
    glm::vec4 mixed(int mh, const PersonLook& look, int mesh_level);
    struct Slot {
        uint64_t key = 0, used = 0;               // (who; the last frame he was drawn)
        bool taken = false;
        std::atomic<bool> in{ false };            // (worked out and written)
        bool shaped = false;                      // (he has a body of his own)
        Flesh flesh;
        jobs::Group job;
    };
    static uint64_t key_of(const PersonLook& l) { return uint64_t(l.mh + 1) << 33 | uint64_t(l.hat) << 32 | l.face; }
    bodytype::Joints joints_of(int mh) const;
    void make();
    void read_hair(const std::vector<std::string>& cast, const std::vector<int>& tiles);
    facemix::Cast cast_;
    std::atomic<bool> read_{ false };
    jobs::Group reading_;
    std::vector<int> crops_;                      // whose hairlines a cropped man can have
    std::vector<int> head_of_, identity_of_;      // identity -> the file's head, and back
    std::array<std::array<bool, 64>, 4> hair_map_{};      // (kind, whose: there is one)
    Slot slots_[kSlots];
    std::unordered_map<uint64_t, int> slot_of_;
    VkBuffer buf_ = VK_NULL_HANDLE;
    VmaAllocation alloc_ = nullptr;
    uint32_t* map_ = nullptr;
};

// (for people_look, which has no engine at hand) the one that is running, once its file is read
const FaceMixSys* face_mix_live();

} // namespace vibe
