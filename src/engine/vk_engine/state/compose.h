#pragma once
// The compose / tonemap pass (post.cpp): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (compose_), so a change here rebuilds those files and not the
// whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"
#include "engine/upscale_plan.h"
#include "engine/texture.h"
#include "engine/performance_budget.h"
#include <future>

namespace vibe {

constexpr uint32_t kComposeBindings = 20;      // of compose.frag's set (post.cpp; post_fx.cpp copies them all)

struct VulkanEngine::ComposeState {
    using Source = upscale_plan::Source;
    Source source = Source::Taa;
    int refresh = 0;
    perf::Controller budget{};
    bool external() const { return upscale_plan::external(source); }
    // --- Compose / tonemap pass ---
    VkDescriptorPool       desc_pool = VK_NULL_HANDLE;
    VkDescriptorSetLayout  desc_set_layout = VK_NULL_HANDLE;
    VkDescriptorSet        desc_sets[kHistorySlots]{ VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkPipelineLayout       pipeline_layout = VK_NULL_HANDLE;
    VkPipeline             pipeline = VK_NULL_HANDLE;
    VkPipeline             plain = VK_NULL_HANDLE;              // compose_plain.frag: the eye in clear air near the ground (frame.cpp)
    VkShaderModule         plain_module = VK_NULL_HANDLE;
    std::future<VkPipeline> shafts, clouds, tunnel, plain_job;
    VkShaderModule         tunnel_module = VK_NULL_HANDLE;      // tunnel_light.frag (places/tunnels.cpp)
    VkPipeline             tunnel_pipeline = VK_NULL_HANDLE;
    VkShaderModule         frag_module = VK_NULL_HANDLE;
    Texture2D              relief{};      // the planet's land from high up (shaders/planet_relief.glsl)
    Texture2D              mountains{};   // home's own on it (engine/home_mountains.h)
};

} // namespace vibe
