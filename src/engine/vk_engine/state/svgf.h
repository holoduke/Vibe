#pragma once
// SVGF denoiser (svgf.cpp): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (svgf_), so a change here rebuilds those files and not the
// whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"

namespace vibe {

struct VulkanEngine::SvgfState {
    VkImage         history_image[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VmaAllocation   history_alloc[2] = { nullptr, nullptr };
    VkImageView     history_view[2]  = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkImage         moments_image[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VmaAllocation   moments_alloc[2] = { nullptr, nullptr };
    VkImageView     moments_view[2]  = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkImage         atrous_image[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VmaAllocation   atrous_alloc[2] = { nullptr, nullptr };
    VkImageView     atrous_view[2]  = { VK_NULL_HANDLE, VK_NULL_HANDLE };

    struct Pass {
        VkDescriptorSetLayout set_layout{};
        VkDescriptorPool pool{};
        VkPipelineLayout layout{};
        VkPipeline pipeline{};
        VkShaderModule frag{};
    };
    Pass moments, atrous;
    VkDescriptorSet moments_sets[2]{};
    VkDescriptorSet atrous_sets[2][3]{};
    bool initialized = false;
    bool first_use = true;
    bool history_valid = false;
    uint64_t last_frame = 0;
};

} // namespace vibe
