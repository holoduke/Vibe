// The picture the water mirrors (2026-12-29; shaders/water_mirror.glsl): the last frame as it left the upscaler - whole, clean,
// before the tone curve. It is the compose pass's own source, read a frame later: no copy, no memory. The engine's own filters keep
// two of them, written in turn; an outside upscaler has one (both bindings show it then).
// (The land round about, for the rays that leave that picture: terrain/land_map.cpp.)
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/water.h"

#include "engine/upscale_inputs.h"

#include <cstdlib>

namespace vibe {

namespace {
struct Mirror {
    VkImageView view[2]{};
    bool bound = false;
    uint32_t frames = 0;               // drawn since the pictures were made: the first has nothing to show
    glm::vec3 eye{ 0.0f };
};
Mirror g_mirror;
}  // namespace

void WaterSys::water_mirror_bind(VkImageView a, VkImageView b) {
    g_mirror.view[0] = a;
    g_mirror.view[1] = b;
    g_mirror.bound = false;
    g_mirror.frames = 0;
    if (!eng.scene_desc_set_ || !a || !b) return;
    const VkDescriptorImageInfo ii[2] = { { eng.linear_sampler_, a, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                                          { eng.linear_sampler_, b, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.scene_desc_set_;
    w.dstBinding = 89;
    w.descriptorCount = 2;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    g_mirror.bound = true;
}

void WaterSys::water_mirror_fill(SceneUBO& data) {
    Mirror& m = g_mirror;
    if (!m.bound && m.view[0]) water_mirror_bind(m.view[0], m.view[1]);      // (the pictures were there before the scene's set)
    // VIBE_NO_WATER_MIRROR=1: the water's reflections from the rays alone, without the picture (to compare, to measure)
    static const bool off = std::getenv("VIBE_NO_WATER_MIRROR") != nullptr;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos, d = eye - m.eye;
    m.eye = eye;
    // (after a jump the last picture is of another place)
    const bool cut = upscale_inputs::camera_cut(eng.prev_view_proj_valid_, d.x, d.y, d.z, eng.last_frame_dt_, eye.y);
    const bool on = m.bound && !off && !cut && m.frames >= 2 && !eng.tr_use_lowres();
    if (m.frames < 2) ++m.frames;
    const glm::vec4 land = eng.sys<TerrainDataSys>().land_map();
    data.land_maps = eng.sys<TerrainDataSys>().land_maps_more();
    data.water_mirror = glm::vec4(on ? 1.0f : 0.0f, float(1 - eng.history_write_slot_) + (land.z > 0.5f ? 2.0f : 0.0f), land.x, land.y);
}

void WaterSys::destroy_water_mirror() {
    g_mirror = Mirror{};
}

}  // namespace vibe
