#pragma once
// The rock kits' bakes, the breaker pattern and the scanned rocks' photographs (vk_engine/nature/rock_bake.cpp, rock_scans.cpp), read by
// shaders/rock_breaker.glsl. Private to the files that implement it and to texture streaming.

#include "engine/vk_engine.h"

#include <vector>

namespace vibe {

struct VulkanEngine::RockBakeState {
    // The breaker pattern (scene binding 63)
    VkImage        image = VK_NULL_HANDLE;
    VmaAllocation  alloc = nullptr;
    VkImageView    view = VK_NULL_HANDLE;
    int            size = 0;
    // THE PIECES' PICTURES (engine/rock_pictures.h; shaders/rock_pictures.glsl): a texture each, with the levels it has now -
    // core/tex_stream_gpu.cpp puts others in their place. Uploaded with the small ones only.
    std::vector<TextureSlot> bake;                                  // a piece's bake (scene binding 76)
    std::vector<TextureSlot> photo[2];                              // the scanned pieces' photographs (85 colour, 86 fine normal)
    VkSampler      sampler = VK_NULL_HANDLE, scan_sampler = VK_NULL_HANDLE;
    VkSamplerCreateInfo sampler_ci{}, scan_sampler_ci{};            // (how they were made: the samplers that let new levels come in softly)
    glm::vec4      scan{0.0f};                                      // x the walls' first piece, y how many (0: none), z how many have a picture of their own, w its size
    // How far the nearest rock is from each place in the sea by the cliffs (sea_rocks.cpp): scene binding 87
    VkImage        sea_image = VK_NULL_HANDLE;
    VmaAllocation  sea_alloc = nullptr;
    VkImageView    sea_view = VK_NULL_HANDLE;
    VkSampler      sea_sampler = VK_NULL_HANDLE;
    int            switches = 0;                                    // what is on: rock_breaker.glsl RK_*
    // The formations' tops from above (RG32F: world height, flag 1 = ground lies on it / 0.5 = bare rock / 0 = none)
    VkImage        tops_image = VK_NULL_HANDLE;
    VmaAllocation  tops_alloc = nullptr;
    VkImageView    tops_view = VK_NULL_HANDLE;
    VkSampler      tops_sampler = VK_NULL_HANDLE;
};

} // namespace vibe
