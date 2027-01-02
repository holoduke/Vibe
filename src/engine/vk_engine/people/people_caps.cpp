// People's capsules for the light (engine/people_caps.h: the rule and why; shaders/people_caps.glsl: the
// shade they give). Each frame the nearest people_caps::kPeople people within kRange of the eye who were posed
// this frame - NPCs, the visible third-person player, other players and bodies on the ground - each as kCaps capsules in world space,
// into the scene block: people_caps (two rows a capsule: a.xyz r, b.xyz), people_cbound (a sphere round
// each person's capsules), people_info.z = how many people + 64 x which region of the near people's buffer this frame has (the shaders: & 63).
#include "engine/vk_engine.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/people_caps.h"
#include "engine/log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace pk = people_caps;
static_assert(sizeof(SceneUBO::people_caps) == sizeof(glm::vec4) * 2 * pk::kCaps * pk::kPeople, "two rows a capsule");
static_assert(sizeof(SceneUBO::people_cbound) == sizeof(glm::vec4) * pk::kPeople, "a sphere a person");

// WHO COUNTS WHERE (engine/people_caps.h tiles_of): what shaders/people_caps.glsl PcRegion reads. KEEP IN STEP.
namespace {
struct NearRegion {
    glm::ivec4 grid{0};                                   // z: a tile's side in pixels, w: people
    glm::vec4  caps[pk::kNear * pk::kCaps * 3]{};         // a capsule: a and its radius; b; its middle and the square of its reach
    uint32_t   who[pk::kTilesX * pk::kTilesY]{};          // the people that count in a tile, a bit each
    uint32_t   part[pk::kTilesX * pk::kTilesY * pk::kNear]{};      // and which of his capsules (set where his bit is)
};
static_assert(pk::kNear <= 32 && sizeof(NearRegion) % 16 == 0);
struct Near { VkBuffer buffer = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; NearRegion* map = nullptr; };
Near& near_people() { static Near n; return n; }
}  // namespace

VkBuffer FacesSys::people_near_buffer() {
    Near& n = near_people();
    if (!n.buffer) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = sizeof(NearRegion) * kFrameOverlap;
        bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &n.buffer, &n.alloc, &info) != VK_SUCCESS) { n = {}; log::info("[people] no memory for who shades what"); return VK_NULL_HANDLE; }
        n.map = static_cast<NearRegion*>(info.pMappedData);
        std::memset(n.map, 0, size_t(bci.size));
    }
    return n.buffer;
}

void FacesSys::people_near_destroy() {
    Near& n = near_people();
    if (n.buffer) vmaDestroyBuffer(eng.allocator_, n.buffer, n.alloc);
    n = {};
}

void FacesSys::people_caps_fill(SceneUBO& d) {
    eng.sys<GroundSys>().legs.clear();
    for (glm::vec4& v : d.people_caps) v = glm::vec4(0.0f);
    for (glm::vec4& v : d.people_cbound) v = glm::vec4(0.0f, -1e6f, 0.0f, 0.0f);
    d.people_info.z = 0.0f;
    // VIBE_OLD_PEOPLE_LIGHT=1: people's light as after round one (2b7d917f) - no fine occlusion, hair, skin / cloth /
    // leather finish or lamp shade by the capsules of round two (people_info.y 0.25: the shaders' p2 test)
    static const bool old2 = std::getenv("VIBE_OLD_PEOPLE_LIGHT") != nullptr;      // VIBE_OLD_PEOPLE_LIGHT=1: people lit as after round one of 2026-12-07 (to compare round two)
    if (old2 && d.people_info.y < 0.5f) d.people_info.y = 0.25f;
    static const bool off =std::getenv("VIBE_NO_PEOPLE_CAPS") != nullptr;      // VIBE_NO_PEOPLE_CAPS=1: no capsules - people's shade as before 2026-12-07 (to compare)
    if (off) return;
    // (the capsules are on: people_caps.glsl takes the place of the long rays). VIBE_PEOPLE_CAPS_DEBUG=<1 the occlusion with the
    // capsules, 2 the capsules alone, 3 the bounce light, 4 the lamps' shade by the capsules, 5 the fine occlusion alone (round two)>:
    // drawn grey over everything (deferred_lighting.frag)
    static const float dbg = std::getenv("VIBE_PEOPLE_CAPS_DEBUG") ? float(std::atoi(std::getenv("VIBE_PEOPLE_CAPS_DEBUG"))) : 0.0f;
    d.people_info.w = 1.0f + dbg;
    // the bones the joints are read from, found by name once
    static std::array<int, pk::kJoints> bone{};
    static bool found = false;
    if (!found) {
        if (eng.body_bones_.empty()) return;
        for (int j = 0; j < pk::kJoints; ++j) {
            bone[size_t(j)] = -1;
            for (size_t i = 0; i < eng.body_bones_.size(); ++i)
                if (eng.body_bones_[i].name == pk::kJointBone[j]) { bone[size_t(j)] = int(i); break; }
            if (bone[size_t(j)] < 0) { d.people_info.w = 0.0f; return; }     // (a skeleton without one of them: no capsules)
        }
        found = true;
    }
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    struct Cand { float d2; const MpAvatar* a; };
    Cand cand[96]; int nc = 0;
    auto add = [&](const MpAvatar& a) {
        if (!a.drawn || a.pose_rows.size() < eng.body_bones_.size() * 3 || nc >= int(std::size(cand))) return;
        const glm::vec3 c = glm::vec3(a.model[3]) + glm::vec3(0.0f, 0.9f, 0.0f) - eye;
        const float d2 = glm::dot(c, c);
        if (d2 < pk::kRange * pk::kRange) cand[nc++] = { d2, &a };
    };
    // The local body uses its own palette. First-person hides the head and
    // parts of the torso, so only include the complete external pose.
    if (eng.body_drawn_ && (eng.sys<BodySys>().tps_active() || eng.body_front_) && eng.body_palette_map_ && eng.body_palette_ >= 0 &&
        eng.body_bones_.size() <= kSkinBones) {
        const glm::vec3 c = glm::vec3(eng.body_model_[3]) + glm::vec3(0, .9f, 0) - eye;
        const float d2 = glm::dot(c, c);
        if (d2 < pk::kRange * pk::kRange) cand[nc++] = {d2, nullptr};
    }
    for (const MpAvatar& a : eng.npc_bodies_) add(a);
    if (eng.net_) for (const MpAvatar& a : eng.mp_->avatars) add(a);
    for (const Corpse& c : eng.corpses_) if (c.rag) add(c.av);
    std::sort(cand, cand + nc, [](const Cand& x, const Cand& y) { return x.d2 < y.d2; });
    // VIBE_PEOPLE_CAPS_MAX=<n>: at most n people (default and most pk::kNear; 12: as before 2027-01-02) - to weigh the cost
    static const int cap_max = std::getenv("VIBE_PEOPLE_CAPS_MAX") ? std::clamp(std::atoi(std::getenv("VIBE_PEOPLE_CAPS_MAX")), 0, pk::kNear) : pk::kNear;
    const int n = std::min(nc, cap_max);
    // somebody's joints as they are drawn (nullptr: the player's own body), `from` .. `to`; returns how much wider than his build he is
    const auto joints = [&](const MpAvatar* a, int from, int to, std::array<glm::vec3, pk::kJoints>& J, glm::mat4* model = nullptr) {
        const int build = a ? a->build : eng.player_build_;
        const glm::vec4* rows = a ? a->pose_rows.data() : eng.body_palette_map_ + eng.body_palette_;
        glm::mat4 bm = a ? a->model : eng.body_model_;
        float wide = 1.0f;
        if (a && !a->corpse && a->person) {
            const PersonLook L = people_look(a->person, a->dress);
            bm = bm * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
            wide = L.width * bodytype::girth(L.shape);
        }
        const std::vector<glm::vec3>* g = build > 0 && build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[build].size() >= eng.body_bones_.size()
                                        ? &eng.people_->build_joints[build] : nullptr;
        for (int j = from; j < to; ++j) {
            const size_t i = size_t(bone[size_t(j)]);
            const glm::vec4* r = rows + i * 3;
            // (the head's tail: the soldier's head - every build wears his neck and head)
            const glm::vec3 rest = j == pk::HeadTop ? eng.body_bones_[i].tail : (g ? (*g)[i] : eng.body_bones_[i].head);
            const glm::vec3 posed(glm::dot(glm::vec3(r[0]), rest) + r[0].w, glm::dot(glm::vec3(r[1]), rest) + r[1].w, glm::dot(glm::vec3(r[2]), rest) + r[2].w);
            J[size_t(j)] = glm::vec3(bm * glm::vec4(posed, 1.0f));
        }
        if (model) *model = bm;
        return wide * pk::girth(build);
    };
    // (an npc's: his view + 1; the player's own: all ones)
    const auto who_of = [&](const MpAvatar* a) {
        if (!a) return ~0u;
        const bool npc = !eng.npc_bodies_.empty() && a >= eng.npc_bodies_.data() && a < eng.npc_bodies_.data() + eng.npc_bodies_.size();
        return npc ? a->id : a->id | 0x40000000u;
    };
    // THE LEGS, for the snow (terrain/snow_feet.cpp) and the prints: the player's in first person too, then everybody's near by.
    {
        auto& legs = eng.sys<GroundSys>().legs;
        const bool snow = eng.env_ && eng.env_->snow > 0.05f;
        const auto add_legs = [&](const MpAvatar* a, uint32_t who) {
            std::array<glm::vec3, pk::kJoints> J{};
            joints(a, pk::LUpLeg, pk::kJoints, J);
            snow_feet::Legs l{ who, {} };
            for (int s = 0; s < 2; ++s) {
                const size_t o = size_t(s == 0 ? pk::LUpLeg : pk::RUpLeg);
                for (size_t q = 0; q < 3; ++q) l.j[s][q] = J[o + 1 + q];
            }
            legs.push_back(l);
        };
        if (eng.body_drawn_ && !eng.body_seated_ && !eng.fly_mode_ && eng.body_palette_map_ && eng.body_palette_ >= 0 && eng.body_bones_.size() <= kSkinBones) add_legs(nullptr, ~0u);
        for (int k = 0; snow && k < nc && legs.size() < 24; ++k)
            if (const MpAvatar* a = cand[k].a; a && !a->corpse && !a->seated && a->ride == 0) add_legs(a, who_of(a));
    }
    static NearRegion near_now;      // (made here and copied: the card's memory is slow to read back)
    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    const float W = float(std::max(eng.render_extent_.width, 1u)), H = float(std::max(eng.render_extent_.height, 1u));
    const int tile = std::max(int(std::ceil(std::max(W / float(pk::kTilesX), H / float(pk::kTilesY)))), 1);
    near_now.grid = glm::ivec4(pk::kTilesX, pk::kTilesY, tile, n);
    std::memset(near_now.who, 0, sizeof(near_now.who));
    for (int k = 0; k < n; ++k) {
        std::array<glm::vec3, pk::kJoints> J{};
        glm::mat4 bm{1.0f};
        const float wide = joints(cand[k].a, 0, pk::kJoints, J, &bm);
        const std::array<pk::Capsule, pk::kCaps> caps = pk::capsules(J, wide);
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (int i = 0; i < pk::kCaps; ++i) {
            const pk::Capsule& c = caps[size_t(i)];
            const glm::vec3 mid = (c.a + c.b) * 0.5f; const float reach = pk::reach_of(c);
            glm::vec4* row = near_now.caps + size_t(k * pk::kCaps + i) * 3;
            row[0] = glm::vec4(c.a, c.r); row[1] = glm::vec4(c.b, 0.0f); row[2] = glm::vec4(mid, reach * reach);
            // (the feet: their contact on the floor is counted further out than their shade - people_quality.glsl people_sole_weight)
            const pk::Rect t = pk::tiles_of(glm::vec3(eng.current_frame_view_.view * glm::vec4(mid, 1.0f)), (i >= 16 ? std::max(reach, 0.5f * glm::length(c.b - c.a) + 0.16f + 2.6f * c.r + 0.25f) : reach) + 0.005f,
                                            eng.current_frame_view_.proj[0][0], eng.current_frame_view_.proj[1][1], W, H, float(tile));
            for (int y = t.y0; y <= t.y1; ++y) for (int x = t.x0; x <= t.x1; ++x) {
                const size_t at = size_t(y * pk::kTilesX + x); uint32_t& part = near_now.part[at * pk::kNear + size_t(k)];
                if (!(near_now.who[at] & (1u << k))) { near_now.who[at] |= 1u << k; part = 0u; }
                part |= 1u << i;
            }
            if (k >= pk::kPeople) continue;      // (the scene block holds the nearest twelve: a lamp's shade, the snow on them)
            d.people_caps[size_t(k * pk::kCaps + i) * 2 + 0] = glm::vec4(c.a, c.r);
            d.people_caps[size_t(k * pk::kCaps + i) * 2 + 1] = glm::vec4(c.b, 0.0f);
            // (.w of the first: the snow that fell on him; of the shins and feet: how high it clings to them - people_caps.glsl people_snow)
            if (i == 0) d.people_caps[size_t(k * pk::kCaps + i) * 2 + 1].w = eng.sys<GroundSys>().snow_settled;
            else if (i >= 14) d.people_caps[size_t(k * pk::kCaps + i) * 2 + 1].w = eng.sys<GroundSys>().snow_on_legs(who_of(cand[k].a));
            lo = glm::min(lo, glm::min(c.a, c.b) - c.r); hi = glm::max(hi, glm::max(c.a, c.b) + c.r);
        }
        if (k >= pk::kPeople) continue;
        // (round two: w < 0 marks one of the bodies in the ray-traced scene - its lamp shadows are traced, so the
        //  capsules' lamp shade - people_caps.glsl people_caps_light - leaves it out; the frame's list or the last's)
        bool traced = false;
        for (const RtBodyInstance& b : eng.body_rt_list_)
            if (glm::distance(glm::vec3(b.model[3]), glm::vec3(bm[3])) < 0.25f) { traced = true; break; }
        const float rad = glm::length(hi - lo) * 0.5f;
        d.people_cbound[size_t(k)] = glm::vec4((lo + hi) * 0.5f, traced ? -rad : rad);
    }
    d.people_info.z = n > 0 && people_near_buffer() ? float(std::min(n, pk::kPeople) + 64 * int(slot)) : 0.0f;      // (the slot: which region of the buffer is this frame's)
    if (near_people().map) std::memcpy(near_people().map + slot, &near_now, sizeof(near_now));
}

} // namespace vibe
