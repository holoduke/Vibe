#pragma once
// THE HOME TILE'S TWO HEIGHT MAPS ON THE CARD (4097 x 4097 floats, 66 MB each when whole; terrain/height_maps.cpp):
//   binding 8,  what was sculpted or dug, over the formula: nothing in 98 % of the tile. A SPARSE image: only the blocks
//               (128 x 128 texels, 64 m, 64 KB) that hold something have memory; the rest reads as zero, which is what it is.
//   binding 17, the full heights: read near the camera (tufts, sand on props, particles, the water's bed). With the camera
//               well away from the tile a map of a quarter of the resolution stands in for it, and the whole one is freed.
// The shaders know nothing of either. A card without strict sparse images holds the first whole. VIBE_HEIGHT_MAPS_WHOLE=1: both whole.
#include "engine/vk_engine.h"

#include <future>
#include <vector>

namespace vibe {

struct VulkanEngine::HeightMaps {
    static bool sparse_ok;                    // (the device has it, switched on: core/setup.cpp)
    static bool whole();                      // (VIBE_HEIGHT_MAPS_WHOLE)

    // --- the delta
    bool sparse = false;
    int side = 0, block = 0, across = 0;      // texels a side; a block's; blocks a side
    VkDeviceSize page = 0;
    uint32_t mem_types = 0;
    std::vector<char> held;                   // per block: it has memory
    std::vector<VmaAllocation> mem;
    int held_n = 0;

    // --- the full map
    static constexpr int kStep = 4;           // the small one: every 4th texel
    static constexpr float kNear = 450.0f, kFar = 700.0f;      // m from the tile's box: whole from here on, small from there on
    bool reduced = false;                       // the small one is bound
    uint32_t changes = 0, coming_changes = 0; // the ground was changed so many times; as the coming map was read
    struct Stage { VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; };
    struct Image { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VkImageView view = VK_NULL_HANDLE; };
    std::future<Stage> job;
    Image coming, old;                        // (old: the one just exchanged, freed when the frames that read it are through)
    int   old_at = 0;                         // (the frame it was exchanged in)
    bool coming_small = false, copied = false, copying = false;

    static HeightMaps& of(VulkanEngine& E);
    static bool make_delta_image(VulkanEngine& E, int side);                              // false: no sparse image here
    static bool hold(VulkanEngine& E, const std::vector<int>& blocks);                    // gives them memory (what is in it is undefined; no frame may be running)
    static void upload_delta(VulkanEngine& E, const std::vector<float>& delta, VkImageLayout from);
    static void dug(VulkanEngine& E, int x0, int z0, int x1, int z1);                     // these texels changed: their blocks get memory and are filled
    static Image make_full_image(VulkanEngine& E, int side);
    static constexpr int kOldFrames = 8;
    static void free_old(VulkanEngine& E);
    static void tick(VulkanEngine& E, const glm::vec3& eye);
    static void destroy(VulkanEngine& E);
};

}  // namespace vibe
