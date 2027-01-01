#pragma once
// FACE SHAPES on the GPU (people/face_morph.cpp; the data: engine/face_morph_data.h; docs/ARCHITECTURE.md
// "Face shapes"). Private to face_morph.cpp - vk_engine.h holds a pointer.
//
// Every frame the nearest kSlots people drawn with a full-detail head (mesh level 0) get a slot: their 72 weights
// (52 face units + 16 tongue + 4 spare), this frame's and last frame's, go into `weights`; face_morph.comp sums each
// head vertex's sparse deltas into `out` - per vertex three vec4: position delta, normal delta, LAST frame's
// position delta (the motion vectors). cube_skin.vert adds them to the rest pose before skinning (scene binding 77,
// pc.grass_params.w = 1 + the head's first vec4). Both buffers have one region per frame in flight.
#include "engine/vk_engine.h"
#include "engine/face_morph_cache.h"
#include "engine/face_person.h"
#include "engine/vk_engine/state/people.h"

#include "engine/jobs.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace vibe {

struct VulkanEngine::FaceMorphState {
    static constexpr uint32_t kSlots = 8;          // faces shaped a frame (the nearest; 4 until 2027-01-01: of a group of five one had a mask)
    static constexpr uint32_t kMaxVerts = 24576;   // Unreal portrait heads including brows reach 23.4k vertices
    static constexpr uint32_t kBinding = 77;       // in the scene set (descriptors.cpp)
    struct Head { uint32_t vbase = 0, vcount = 0; bool ok = false; };
    // heads 0 .. kPeopleHeads - 1: the old heads' level 0; then per MetaHuman identity its levels 0 and 1 (mh_<who>_head_lod<n>.qfm):
    // head kPeopleHeads + 2 x identity + level (head_key)
    static constexpr int kMhLevels = 2;
    static constexpr int kHeads = kPeopleHeads + kMhIds * kMhLevels;
    static constexpr int mh_head_key(int mh, int level) { return kPeopleHeads + mh * kMhLevels + level; }
    Head heads[kHeads];                            // (ok: it has shapes; where they are: its pack's)
    // FACIAL HAIR (2026-12-08, MetaHumans stage 5): the hair draw of a shaped MetaHuman takes its head's deltas at the skin
    // vertices each card vertex is bound to (mh_<who>_hair_lod<n>.qfb, engine/face_morph_data.h FaceBind). The bindings of
    // all identities sit at the START of the output buffer (kBindUints u32, uploaded once: per hair file its first facial
    // vertex, then one u32 a facial vertex); the slots' regions follow (out_base = kBindVec4 + region x kMaxVerts x 3).
    // The hair draw's pc.grass_params.w = kHairFlag + region + 16 x its table's start (cube_skin.vert; keep in step).
    static constexpr uint32_t kBindUints = 262144; // 1 MB: the cast's facial hair, levels 0 + 1, ~150 k vertices
    static constexpr uint32_t kBindVec4 = kBindUints / 4;
    static constexpr float kHairFlag = 4194304.0f; // 2^22 (heads' values stay below; region + 16 x table < 2^22: exact in a float)
    struct Beard { uint32_t table = 0; bool ok = false; };
    Beard beards[kMhIds * kMhLevels];              // per identity x level (as the heads past kPeopleHeads)
    size_t bind_uints = 0;                         // (log)
    // THE SHAPES STREAM (2026-12-24): 54 people's shapes were 97 MB on the card and 260 MB of RAM while starting, for the four
    // faces that move. Now a person's shapes (both levels) are read by a worker when he is among the nearest kPacks drawn
    // with a detailed head, and make room for somebody else's when he is not. Until they are in, the face is as from
    // further away (bones only): they are asked for well before a face is large.
    static constexpr int kPacks = 14;
    struct Said { uint32_t id = 0; facemorph::Live now; uint64_t frame = 0; };
    Said said[32];                                 // (face_live: who does what with his face now)
    static constexpr int group_of(int head) { return head < kPeopleHeads ? head : kPeopleHeads + (head - kPeopleHeads) / kMhLevels; }
    struct Pack {
        enum St { Free, Reading, Copying, In } st = Free;
        int group = -1;
        uint64_t used = 0;                         // the last frame it was wanted
        jobs::Group job;
        std::atomic<bool> copied{ false };         // (the GPU has it: gpu_async_submit's release)
        std::vector<uint32_t> off, packed;         // what the worker read; gone once it is staged
        std::string fault;
        Head heads[kMhLevels];
        VkBuffer off_buf = VK_NULL_HANDLE, ent_buf = VK_NULL_HANDLE;
        VmaAllocation off_alloc = nullptr, ent_alloc = nullptr;
        VkDescriptorSet set = VK_NULL_HANDLE;
        size_t bytes = 0;
    };
    Pack packs[kPacks];
    Pack* pack_of(int head) { for (Pack& p : packs) if (p.st == Pack::In && p.group == group_of(head)) return &p; return nullptr; }
    std::string files[kHeads];                     // each head's file ("": none)
    VkBuffer      w_buf = VK_NULL_HANDLE, out_buf = VK_NULL_HANDLE;
    VmaAllocation w_alloc = nullptr, out_alloc = nullptr;
    float*        w_map = nullptr;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline       pipe = VK_NULL_HANDLE;
    VkShaderModule   module = VK_NULL_HANDLE;
    struct Slot {
        uint32_t id = 0;                           // the avatar's (MpAvatar::id), 0 = free
        int head = -1;
        float w[facemorph::kWeights]{}, w_prev[facemorph::kWeights]{};
        float gp_w = 0.0f;                         // this frame's pc.grass_params.w (0: not shaped this frame)
    };
    Slot slots[kSlots];
    facemorph::Region regions[kSlots * kFrameOverlap];
    uint32_t nearest_id = 0;                       // the face the test hooks drive (the nearest shaped one)
    uint64_t test_start = ~uint64_t(0);            // (the talk demo's clock: frames)
    std::vector<facemorph::VisemeKey> talk;
};

} // namespace vibe
