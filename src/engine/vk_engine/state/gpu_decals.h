#pragma once
// The GPU decal store (vk_engine/gpu_decals.cpp; shaders/gpu_decal.glsl - keep the layouts the same).
// Private to gpu_decals.cpp - vk_engine.h only knows the name of this struct and holds a pointer to
// it (gdec_). Made on first use, freed by destroy_gpu_decals().

#include "engine/vk_engine.h"
#include "engine/gpu_decal_record.h"
#include "engine/tyre_mark.h"

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vibe {

struct VulkanEngine::GpuDecalState {
    static constexpr uint32_t kAuthored = 1024;      // slots [0, kAuthored): the authored set near the camera
    static constexpr uint32_t kMoving = kMaxDecals;  // impacts in a prop or car panel's local frame
    static constexpr uint32_t kFirstMark = kAuthored + kMoving;
    static constexpr uint32_t kCap = 8192 + kMoving;
    static constexpr uint32_t kRing = kCap - kFirstMark;
    static constexpr uint32_t kMaxVis   = 1024;      // = gpu_decal.glsl kGdMaxVis
    static constexpr uint32_t kTile     = 16;        // = kGdTile
    static constexpr uint32_t kMaxTiles = 8192;      // = kGdMaxTiles
    static constexpr uint32_t kMaxScreenTiles = 256 * 160;   // the mask buffer's room (4096 x 2560 pixels)
    static constexpr uint32_t kBatches = (kMaxScreenTiles + kMaxTiles - 1) / kMaxTiles;
    // GdCtl in gpu_decal.glsl. Dispatch and draw reuse the same result buffer.
    struct Batch {
        uint32_t apply[4] = {0, 1, 1, 0};
        uint32_t draw[4] = {6, 0, 0, 0};
    };
    struct Control {
        uint32_t counts[4]{};
        uint32_t bin[4] = {0, 1, 1, 0};
        Batch batch[kBatches];
    };
    static_assert(sizeof(Control) == 32 + 32 * kBatches);
    static constexpr VkDeviceSize kCtlSize = sizeof(Control) + 4 * kMaxVis + 8 * kMaxVis + 4 * kMaxScreenTiles;

    // The CPU's copy of the store; each slot's last change (frame number), so each frame-in-flight
    // copy on the GPU takes only what changed since it was last written.
    std::vector<GpuDecalRec> rec;
    std::vector<uint64_t>    changed;
    std::vector<uint32_t> static_impacts;   // indices in the ring, kept only while the marks are alive
    uint32_t used = 0;                // slots in use: [0, used) are tested
    uint32_t authored_n = 0, moving_n = 0;
    uint32_t ring_head = 0;           // the next ring slot written (the oldest), relative to kAuthored
    bool     ring_wrapped = false;
    double   t0 = 0.0;                // the store's clock: seconds since it was made (steady clock)
    float    now = 0.0f;

    struct PerFrame {
        VkBuffer store = VK_NULL_HANDLE; VmaAllocation store_alloc = nullptr; void* store_map = nullptr;
        VkBuffer rb = VK_NULL_HANDLE;    VmaAllocation rb_alloc = nullptr;    void* rb_map = nullptr;
        uint64_t synced = 0;          // the frame its store copy was last brought up to date (0: never)
        bool     rb_written = false;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };
    std::array<PerFrame, kFrameOverlap> fr{};
    VkBuffer ctl = VK_NULL_HANDLE;  VmaAllocation ctl_alloc = nullptr;
    VkBuffer mask = VK_NULL_HANDLE; VmaAllocation mask_alloc = nullptr;
    VkBuffer out = VK_NULL_HANDLE;  VmaAllocation out_alloc = nullptr;

    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool      pool = VK_NULL_HANDLE;
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    VkPipeline            cull = VK_NULL_HANDLE, bin = VK_NULL_HANDLE, apply = VK_NULL_HANDLE, write = VK_NULL_HANDLE;
    VkPipeline            write_depth = VK_NULL_HANDLE;
    VkShaderModule        mods[5] = {};
    bool inited = false, failed = false;

    std::unordered_map<const void*, std::array<tyre_mark::Stroke, 4>> tyre_last;

    bool log = false;
    uint32_t added = 0;               // since the last log line
};

} // namespace vibe
