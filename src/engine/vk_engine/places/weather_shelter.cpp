// THE SHELTER MAP (2026-12-01): what is over the ground round the player, so that covered ground -
// under a mesh roof, the station's canopy, a bridge, a car, a tree's crown - stays dry in the rain.
//
// After the reference game's top-down "object capture" depth: there a camera above the player
// renders the objects' depth and a point lower than that top by more than 0.1 m counts as covered
// (no puddles, no snow). Here the same picture is made with one ray straight DOWN per texel through
// the ray-tracing structure (shaders/weather_shelter.comp): no extra render pass, no second copy of
// the geometry, and the leaves of crowns are told apart from solid roofs (they are the structure's
// alpha-tested cards).
//
// A 128 m window of 0.5 m texels (RGBA16F: the top of what is solid, the crown's share, the lowest
// leaf - heights relative to a base snapped to 32 m), its corner snapped to 16 m round the player.
// Trace one quarter per frame plus any newly exposed strips as the window
// moves. A new height base or chart invalidates the map. Only while the weather needs it
// (rain, a wet film, puddles or lying snow); otherwise scene.weather_c says "no map" and nothing is traced.
// Readers: the raymarched ground (weather_surface.glsl wx_cover, terrain_rm_main_gi.glsl), at scene
// binding 66 with the window in scene.weather_c. Mesh snow uses uniform solid spans and traces other pixels
// exactly (deferred_lighting.frag wx_sky_cover). State: EnvState::shelter (state/environment.h).
// VIBE_NO_SHELTER_MAP=1: off (the listed shelter boxes only, as before).

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/state/ptlas.h"
#include "engine/vk_engine/descriptor_layout.h"
#include "engine/shelter_refresh.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include "engine/log.h"

#include <cmath>
#include <cstdlib>

namespace vibe {

namespace {
constexpr uint32_t kShelterTexels = shelter::side;
constexpr float    kShelterTexel  = shelter::texel;          // m
constexpr float    kShelterSnap   = 16.0f;         // m
struct ShelterPC { glm::vec4 win; glm::vec4 ray; glm::ivec4 scroll; };
static_assert(sizeof(ShelterPC) == 48);
}

void OutdoorSys::weather_shelter_init() {
    if (!eng.env_) return;
    auto& S = eng.env_->shelter;
    if (S.image || S.failed) return;
    // the image (always in GENERAL: written by the compute pass, sampled by the ground)
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    ici.extent = { kShelterTexels, kShelterTexels, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &S.image, &S.alloc, nullptr), "shelter map");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = S.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.view), "shelter map view");
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.maxLod = 0.0f;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &S.sampler), "shelter map sampler");
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, S.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        VkClearColorValue none{ { -1000.0f, 0.0f, -1000.0f, -1000.0f } };
        VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb, S.image, VK_IMAGE_LAYOUT_GENERAL, &none, 1, &r);
    });
    // scene binding 66 (before any draw reads it)
    {
        VkDescriptorImageInfo ii{ S.sampler, S.view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = eng.scene_desc_set_; w.dstBinding = descriptors::kWeatherShelter; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    }
    // the tracing pass: its own set (TLAS, the image as storage)
    {
        VkDescriptorSetLayoutBinding b[2]{};
        b[0].binding = 0; b[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        b[1].binding = 1; b[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        for (auto& x : b) { x.descriptorCount = 1; x.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT; }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = 2; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &S.set_layout), "shelter layout");
        VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 } };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = 1; pci.poolSizeCount = 2; pci.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &S.pool), "shelter pool");
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = S.pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &S.set_layout;
        vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &S.set), "shelter set");
        VkDescriptorImageInfo si2{ VK_NULL_HANDLE, S.view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = S.set; w.dstBinding = 1; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w.pImageInfo = &si2;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ShelterPC) };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &S.set_layout;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pr;
        vk_check(vkCreatePipelineLayout(eng.device_, &plci, nullptr, &S.layout), "shelter pipeline layout");
        VkShaderModule m = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/weather_shelter.comp.spv");
        if (!m) { log::warnf("[weather] shelter map: no shader - the listed shelters only"); S.failed = true; return; }
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = m;
        cci.stage.pName = "main";
        cci.layout = S.layout;
        vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &S.pipeline), "shelter pipeline");
        vkDestroyShaderModule(eng.device_, m, nullptr);
    }
    log::infof("[weather] shelter map %ux%u at %.1f m ready", kShelterTexels, kShelterTexels, double(kShelterTexel));
}

void OutdoorSys::weather_shelter_destroy() {
    if (!eng.env_) return;
    auto& S = eng.env_->shelter;
    if (S.pipeline) vkDestroyPipeline(eng.device_, S.pipeline, nullptr);
    if (S.layout) vkDestroyPipelineLayout(eng.device_, S.layout, nullptr);
    if (S.pool) vkDestroyDescriptorPool(eng.device_, S.pool, nullptr);
    if (S.set_layout) vkDestroyDescriptorSetLayout(eng.device_, S.set_layout, nullptr);
    if (S.sampler) vkDestroySampler(eng.device_, S.sampler, nullptr);
    if (S.view) vkDestroyImageView(eng.device_, S.view, nullptr);
    if (S.image) vmaDestroyImage(eng.allocator_, S.image, S.alloc);
    S = {};
}

// The scene UBO is staged BEFORE dispatch. Derive the same window for
// both calls instead of publishing last frame's corner on a snap.
glm::vec4 OutdoorSys::weather_shelter_window() const {
    static const bool off = [] { const char* e = std::getenv("VIBE_NO_SHELTER_MAP"); return e && *e && *e != '0'; }();
    if (off || !eng.env_ || !eng.env_->shelter.pipeline || !ptlas::binding.buffer) return glm::vec4(0.0f);
    if (eng.env_->rain <= 0.01f && eng.env_->ws.film <= 0.01f && eng.env_->ws.puddle <= 0.01f &&
        eng.env_->snow < 2.0f / 255.0f) return glm::vec4(0.0f);
    const glm::vec3 eye = eng.player_.eye_position();
    const float half = 0.5f * float(kShelterTexels) * kShelterTexel;
    const glm::vec2 corner(std::floor((eye.x - half) / kShelterSnap) * kShelterSnap, std::floor((eye.z - half) / kShelterSnap) * kShelterSnap);
    const float base = std::floor(eye.y / 32.0f) * 32.0f;
    return glm::vec4(corner, 2.0f * half, base);
}

void OutdoorSys::weather_shelter_dispatch(VkCommandBuffer cmd) {
    if (!eng.env_) return;
    auto& S = eng.env_->shelter;
    const glm::vec4 window = weather_shelter_window();
    if (window.z <= 0.0f) { S.valid = false; return; }
    const glm::vec2 corner(window);
    const float base = window.w;
    const glm::vec3 eye = eng.player_.eye_position();
    if (S.tlas_bound != ptlas::binding.buffer) {
        eng.wait_gpu_frames_idle();
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w.pBufferInfo = &ptlas::binding;
        w.dstSet = S.set; w.dstBinding = 0; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
        S.tlas_bound = ptlas::binding.buffer;
        S.valid = false;
    }
    const auto refresh = shelter::plan(corner, S.corner, S.valid && base == S.base_y, S.next_row);
    S.corner = corner; S.base_y = base;
    S.next_row = refresh.next;
    // (the ground's reads of last frame are done before this frame's writes)
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    VkDependencyInfo di{};
    di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &di);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S.layout, 0, 1, &S.set, 0, nullptr);
    ShelterPC pc{ glm::vec4(corner, kShelterTexel, base), glm::vec4(eye.y - base + 80.0f, 200.0f, float(refresh.first), float(shelter::band)),
                  glm::ivec4(refresh.origin, refresh.shift) };
    vkCmdPushConstants(cmd, S.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, kShelterTexels / 8, uint32_t(refresh.rows + 7) / 8, 1);
    // Scene binding 66 is sampled only by fragments. Let the independent
    // facial morph and vegetation compute passes run alongside this trace.
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &di);
    S.valid = true;
    static const bool lg = std::getenv("VIBE_LOG_WEATHER") != nullptr;
    static int n = 0;
    if (lg && refresh.whole && (n++ % 30) == 0)
        log::infof("[weather] shelter map traced whole at corner (%.0f, %.0f), base %.0f m", double(corner.x), double(corner.y), double(base));
}

// The shelters within `reach` of the eye, nearest first, at most max_n.
void OutdoorSys::shelters_near(glm::vec3 eye, float reach, std::vector<Shelter>& out, size_t max_n) const {
    out.clear();
    std::vector<std::pair<float, const Shelter*>> order;
    auto take = [&](const std::vector<Shelter>& list) {
        for (const Shelter& s : list) {
            const glm::vec2 c = glm::clamp(glm::vec2(eye.x, eye.z), s.lo, s.hi);
            const float d = glm::distance(c, glm::vec2(eye.x, eye.z));
            if (d < reach) order.push_back({ d, &s });
        }
    };
    take(eng.shelters_);                  // (the chart's: home's own and the place packages' - package_stream.cpp pkg_lists_sync)
    if (eng.sys<SitesSys>().site_here()) take(eng.site_shelters_);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < order.size() && i < max_n; ++i) out.push_back(*order[i].second);
}


}  // namespace vibe
