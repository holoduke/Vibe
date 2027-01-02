#pragma once
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace vibe::descriptors {

// The weather shader is shared by scene and deferred lighting pipelines.
// Depth is sampled in different layouts during effects and after upscaling.
inline constexpr uint32_t kEffectsDepth = 29;
inline constexpr uint32_t kWeatherShelter = 66;
inline constexpr uint32_t kPostDepth = 80;

// One pool per set. Array bindings consume a descriptor per element.
inline std::vector<VkDescriptorPoolSize> pool_sizes(std::span<const VkDescriptorSetLayoutBinding> bindings) {
    std::vector<VkDescriptorPoolSize> sizes;
    for (const auto& b : bindings) {
        if (!b.descriptorCount) continue;
        auto found = std::find_if(sizes.begin(), sizes.end(),
            [&](const auto& size) { return size.type == b.descriptorType; });
        if (found == sizes.end()) sizes.push_back({b.descriptorType, b.descriptorCount});
        else found->descriptorCount += b.descriptorCount;
    }
    return sizes;
}

// Visibility, lighting and both indirect filters use the same set. The last
// record uses the scene's sparse binding number for weather_surface.glsl.
constexpr auto deferred_bindings(uint32_t texture_count, VkShaderStageFlags stages = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT) {
    std::array<VkDescriptorSetLayoutBinding, 56> b{};
    auto range = [&](uint32_t first, uint32_t last, VkDescriptorType type) {
        for (auto i = first; i <= last; ++i)
            b[i] = {i, type, 1, stages, nullptr};
    };
    constexpr auto sampler = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto image = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    constexpr auto buffer = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    range(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    range(1, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    range(2, 7, sampler);    // G-buffer, depth, shadows and colour
    range(8, 8, buffer);     // indirect dispatch commands and tile masks
    range(9, 10, image);     // GI temporal histories
    range(11, 11, sampler);  // motion vectors
    range(12, 13, image);    // fast luminance histories
    range(14, 15, sampler);  // clutter shadow and terrain curvature
    range(16, 18, buffer);   // radiance cache
    range(19, 24, sampler);  // leaf atlas, terrain, grass, clouds and sky
    range(25, 26, buffer);   // materials and lamp list
    range(27, 29, sampler);  // albedos, previous frame and ocean gradients
    b[27].descriptorCount = texture_count;
    range(30, 31, buffer);   // who shades what near people, and previous light picks
    range(32, 40, image);    // terrain hits and visibility passes
    range(41, 41, buffer);   // visibility tile list
    range(42, 44, image);    // visibility and lamp picks
    range(45, 48, image);    // lamp shadow filter
    range(49, 51, image);    // the reflections' record, their filter's history
    range(52, 53, image);    // the visibility pass: the shade under a car
    range(54, 54, buffer);   // the reflections' ray list
    b[55] = {kWeatherShelter, sampler, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    return b;
}

} // namespace vibe::descriptors
