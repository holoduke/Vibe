#pragma once
// Volumetric clouds: the low-resolution layer (atmosphere.cpp): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (cloud_), so a change here rebuilds those files and not the
// whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"

namespace vibe {

struct VulkanEngine::CloudState {
    uint32_t w = 1920, h = 1080;
    double travel = 0.0, travel_t = -1.0;   // metres the wind has carried the clouds; time of the last step
    // Cloud layer as last sent to the shaders (for the CPU copy of the
    // cloud-shadow function: sun glare when a cloud passes in front).
    glm::vec4 a{0.0f}, b{0.0f};
    float shadow_k_now = 0.0f;
    // Sunlight let through by the cloud layer, as a map of the land
    // (512^2 over 16384 m; written by clouds.comp mode 3 every frame).
    AtmoImage              shadow_map;
    VkSampler              shadow_sampler = VK_NULL_HANDLE;
    bool                   shadow_bound = false;
    // Volumetric clouds (clouds.comp): 960x540 cloud layer + tileable noise.
    AtmoImage              img, shape, detail, weather;
    glm::ivec2             weather_cell{};
    AtmoImage              planet, window;                 // the planet's weather, whole and round the eye (clouds.comp modes 11 and 12)
    VkBuffer               planet_ubo = VK_NULL_HANDLE; VmaAllocation planet_ubo_alloc = nullptr;      // planet_weather.glsl's block
    int                    planet_row = -1;                // the next strip of the map to make (-1: the whole of it)
    bool                   window_whole = false;           // the window round the eye has been made whole once (after that a quarter a frame)
    AtmoImage              cells, forms, field, density, lighting, history, advection;
    AtmoImage              raw;                            // this frame's rays, before they are laid with the history (clouds.comp mode 10)
    uint32_t               layer_w = 0, layer_h = 0;       // the layer's own size: up to twice the rays' (w, h) a side
    AtmoImage              near_map;                       // 1 / the distance of the cloud in each pixel (clouds.comp o_cloud_near)
    uint64_t               last_frame = ~uint64_t(0);
    uint32_t               last_chart = ~0u;
    glm::mat4              last_vp{1.0f};
    glm::vec4              last_eye{}, last_sun{}, last_params{}, last_shape{}, last_light{}, last_ground_light{};
    bool                   lab_available = false;
    int                    baked_form = -1;
    float                  baked_erosion = -1.0f;
    float                  advected_travel = 0.f;
    bool                   advection_valid = false;
    VkDescriptorSetLayout  set_layout = VK_NULL_HANDLE;
    VkDescriptorPool       pool = VK_NULL_HANDLE;
    VkDescriptorSet        set = VK_NULL_HANDLE;
    VkImageView            depth_bound = VK_NULL_HANDLE;   // rewrite binding 2 only on change
    VkPipelineLayout       pipeline_layout = VK_NULL_HANDLE;
    VkPipeline             pipeline = VK_NULL_HANDLE;
    bool                   noise_ready = false;
    VkSampler              sampler = VK_NULL_HANDLE;   // linear + REPEAT (tileable noise)
};

} // namespace vibe
