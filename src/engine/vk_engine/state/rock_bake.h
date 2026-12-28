#pragma once
// The rock kit's bake and the breaker pattern (vk_engine/rock_bake.cpp): one array texture at
// scene binding 63, read by shaders/rock_breaker.glsl. Private to the files that implement it.

#include "engine/vk_engine.h"

#include <vector>

namespace vibe {

struct VulkanEngine::RockBakeState {
    VkImage        image = VK_NULL_HANDLE;
    VmaAllocation  alloc = nullptr;
    VkImageView    view = VK_NULL_HANDLE;
    VkSampler      sampler = VK_NULL_HANDLE;
    int            size = 0, layers = 0, mips = 0, pieces = 0;      // pieces: 3 layers each; then the breaker's 2
    // The kits baked at half the size, in an array of their own (scene binding 76): pieces half_first .. + half_pieces
    VkImage        half_image = VK_NULL_HANDLE;
    VmaAllocation  half_alloc = nullptr;
    VkImageView    half_view = VK_NULL_HANDLE;
    int            half_first = 0, half_pieces = 0;
    // The scanned cliff walls' photographs (rock_scans.cpp): scene bindings 85 (colour) and 86 (fine normal)
    VkImage        scan_image[2] = {};
    VmaAllocation  scan_alloc[2] = {};
    VkImageView    scan_view[2] = {};
    VkSampler      scan_sampler = VK_NULL_HANDLE;
    glm::vec4      scan{0.0f};                                      // x their first piece, y how many (0: none), z how many have a picture of their own, w its size
    // How far the nearest rock is from each place in the sea by the cliffs (sea_rocks.cpp): scene binding 87
    VkImage        sea_image = VK_NULL_HANDLE;
    VmaAllocation  sea_alloc = nullptr;
    VkImageView    sea_view = VK_NULL_HANDLE;
    VkSampler      sea_sampler = VK_NULL_HANDLE;
    std::vector<float> range;                                       // per piece: the height's range (m)
    int            switches = 0;                                    // what is on: rock_breaker.glsl RK_*
    // The formations' tops from above (RG32F: world height, flag 1 = ground lies on it / 0.5 = bare rock / 0 = none)
    VkImage        tops_image = VK_NULL_HANDLE;
    VmaAllocation  tops_alloc = nullptr;
    VkImageView    tops_view = VK_NULL_HANDLE;
    VkSampler      tops_sampler = VK_NULL_HANDLE;
};

} // namespace vibe
