// Physically based sky + aerial perspective (Hillaire 2020, "A Scalable
// and Production Ready Sky and Atmosphere Rendering Technique").
//
//   transmittance LUT  256x64   - once (atmosphere parameters are static)
//   multi-scatter LUT  32x32    - once
//   sky-view LUT       192x108  - every frame (sun / camera height)
//   aerial perspective 32^3     - every frame (camera frustum froxels)
//
// One compute pipeline (shaders/atmosphere.comp, pass in a push constant);
// every image stays in VK_IMAGE_LAYOUT_GENERAL so the same images are
// storage targets here and sampled textures in compose.frag.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/state/ptlas.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/state/atmosphere.h"
#include "engine/vk_engine/state/fog.h"
#include "engine/vk_engine/state/clouds.h"
#include "engine/cloud_light.h"
#include "../../../../shaders/cloud_sampling.glsl"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include "engine/log.h"
#include "engine/globe.h"
#include <glm/gtc/quaternion.hpp>

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "engine/resource.h"
#include "engine/render_graph.h"
#include "engine/render_budget.h"

namespace vibe {

namespace {
constexpr uint32_t kTransW = 256, kTransH = 64;
constexpr uint32_t kMsW = 32, kMsH = 32;
constexpr uint32_t kSkyW = 192, kSkyH = 108;
constexpr uint32_t kApN = 32;
constexpr float kBottomRadiusKm = 6360.0f;

struct AtmoPC {
    glm::vec4 sun;     // xyz dir toward sun, w = pass
    glm::vec4 cam;     // xyz planet-space camera (km), w = aerial scale
    glm::vec4 eye;     // xyz world camera (m), w = AP max distance (km)
    glm::mat4 inv_vp;
};
}  // namespace

void VulkanEngine::init_atmosphere() {
    auto make = [&](AtmoImage& im, VkImageType type, uint32_t w, uint32_t h, uint32_t d, const char* name) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = type;
        ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        ici.extent = { w, h, d };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ici, &aci, &im.image, &im.alloc, nullptr), name);
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = im.image;
        vci.viewType = (type == VK_IMAGE_TYPE_3D) ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
        vci.format = ici.format;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &im.view), name);
    };
    make(atmo_->trans, VK_IMAGE_TYPE_2D, kTransW, kTransH, 1, "atmo transmittance");
    make(atmo_->ms,    VK_IMAGE_TYPE_2D, kMsW, kMsH, 1, "atmo multiscatter");
    make(atmo_->sky,   VK_IMAGE_TYPE_2D, kSkyW, kSkyH, 1, "atmo skyview");
    make(atmo_->ap,    VK_IMAGE_TYPE_3D, kApN, kApN, kApN, "atmo aerial");
    vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
        for (AtmoImage* im : { &atmo_->trans, &atmo_->ms, &atmo_->sky, &atmo_->ap })
            vkinit::transition_image(cb, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        // Sky-view LUT is read by the raymarched terrain BEFORE this frame's
        // atmosphere dispatch: start it at zero, not undefined memory.
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                             VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT };
        VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cb, &di);
        VkClearColorValue z{};
        VkImageSubresourceRange rr{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb, atmo_->sky.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rr);
        vkCmdPipelineBarrier2(cb, &di);
    });
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 0.0f;
        vk_check(vkCreateSampler(device_, &si, nullptr, &atmo_->sampler), "atmo sampler");
    }
    {
        VkDescriptorSetLayoutBinding b[6]{};
        for (int i = 0; i < 6; ++i) {
            b[i].binding = uint32_t(i);
            b[i].descriptorType = (i < 2) ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                          : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = 6; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &atmo_->set_layout), "atmo set layout");
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          4 },
        };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = 1; pci.poolSizeCount = uint32_t(std::size(sizes)); pci.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &atmo_->pool), "atmo pool");
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = atmo_->pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &atmo_->set_layout;
        vk_check(vkAllocateDescriptorSets(device_, &dai, &atmo_->set), "atmo set");

        VkDescriptorImageInfo ii[6] = {
            { atmo_->sampler, atmo_->trans.view, VK_IMAGE_LAYOUT_GENERAL },
            { atmo_->sampler, atmo_->ms.view,    VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, atmo_->trans.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, atmo_->ms.view,    VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, atmo_->sky.view,   VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, atmo_->ap.view,    VK_IMAGE_LAYOUT_GENERAL },
        };
        VkWriteDescriptorSet w[6]{};
        for (int i = 0; i < 6; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = atmo_->set;
            w[i].dstBinding = uint32_t(i);
            w[i].descriptorCount = 1;
            w[i].descriptorType = b[i].descriptorType;
            w[i].pImageInfo = &ii[i];
        }
        vkUpdateDescriptorSets(device_, 6, w, 0, nullptr);
    }
    {
        VkPushConstantRange pc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(AtmoPC) };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &atmo_->set_layout;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pc;
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr, &atmo_->pipeline_layout), "atmo layout");
        VkShaderModule m = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/atmosphere.comp.spv");
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = m;
        cci.stage.pName = "main";
        cci.layout = atmo_->pipeline_layout;
        vk_check(vkCreateComputePipelines(device_, pipeline_cache_, 1, &cci, nullptr, &atmo_->pipeline),
                 "atmo pipeline");
        vkDestroyShaderModule(device_, m, nullptr);
    }
    // Scene set binding 30: the sky-view LUT for raymarched terrain / water.
    if (scene_desc_set_) {
        VkDescriptorImageInfo si{ atmo_->sampler, atmo_->sky.view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = scene_desc_set_; w.dstBinding = 30; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &si;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    }
    atmo_->luts_ready = false;
    log::info("[atmosphere] Hillaire 2020 sky: LUTs + aerial perspective ready");
    init_clouds();
}

// ---------------------------------------------------------------------
// Volumetric clouds (shaders/clouds.comp)
// ---------------------------------------------------------------------
namespace {
constexpr uint32_t kCloudW = 1920, kCloudH = 1080;
constexpr uint32_t kShapeN = 128, kDetailN = 64;
constexpr uint32_t kWeatherN = cloud_sampling::cloud_weather_side;
constexpr uint32_t kPlanetN = 1024, kPlanetStrip = 32, kWindowN = 512;      // the planet's map (made anew a strip a frame), the window round the eye
static_assert(kWeatherN % 8 == 0);
struct CloudPC {
    glm::mat4 inv_vp;
    glm::vec4 eye;      // xyz camera (m), w time (s)
    glm::vec4 sun;      // xyz toward sun, w mode
    glm::vec4 params;   // coverage, density, Cloud Lab selection, sun intensity (engine * pi)
    glm::vec4 params2;  // frame, camera planet radius (km), direct-light factor, cloud size
    glm::vec4 params3;  // cloud base altitude (m), tallest cloud (m), edge softness, erosion
    glm::vec4 light_col; // direct light colour
    glm::vec4 wx_a;     // the weather lattice at the camera: cell (xy), place in it (zw)
    glm::vec4 wx_b;     // its second octave
    glm::vec4 shape0;   // the shape texture's coordinate at the camera's ground point; w = shadow map extent (m)
    glm::vec4 jmat;     // d(home) / d(engine xz) at the camera
    glm::vec4 cirrus;   // the high ice-cloud sheet: amount, its field's place at the camera (xy, shape tiles), its slow change
    glm::vec4 sun_true; // the real sun (xyz), its light on the cirrus (w)
};
static_assert(sizeof(CloudPC) == 256);
// The cloud shadow map's reach round the camera (keep in step: scene_ubo.glsl kCloudShadowExtent).
constexpr float kCloudShadowExtent = 16384.0f;
// One tile of the cloud shape texture and one weather cell, in metres at cloud size 1 (clouds.comp).
constexpr double kCloudShapePeriod = 11000.0, kCloudWeatherCell = 6500.0;
}  // namespace

// Cloud shadow map. Created by whoever needs it first (the cloud pass that
// writes it, or the scene / deferred sets that sample it); the scene set is
// written once it exists.
void VulkanEngine::init_cloud_shadow_map() {
    if (!cloud_->shadow_map.image) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R16G16_SFLOAT;      // r: the extent round the camera, g: eight times as wide
        ici.extent = { 512, 512, 1 };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ici, &aci, &cloud_->shadow_map.image, &cloud_->shadow_map.alloc, nullptr), "cloud shadow map");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = cloud_->shadow_map.image;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = VK_FORMAT_R16G16_SFLOAT;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &cloud_->shadow_map.view), "cloud shadow map view");
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;      // (the map wraps: clouds.comp shadow_map)
        si.maxLod = 0.0f;
        vk_check(vkCreateSampler(device_, &si, nullptr, &cloud_->shadow_sampler), "cloud shadow sampler");
        vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
            vkinit::transition_image(cb, cloud_->shadow_map.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            VkClearColorValue one{};
            one.float32[0] = one.float32[1] = one.float32[2] = one.float32[3] = 1.0f;     // open sky
            VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cb, cloud_->shadow_map.image, VK_IMAGE_LAYOUT_GENERAL, &one, 1, &r);
        });
    }
    if (scene_desc_set_ && !cloud_->shadow_bound) {
        VkDescriptorImageInfo ii{ cloud_->shadow_sampler, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = scene_desc_set_; w.dstBinding = 32; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
        cloud_->shadow_bound = true;
    }
}

void VulkanEngine::destroy_cloud_shadow_map() {
    if (cloud_->shadow_sampler) vkDestroySampler(device_, cloud_->shadow_sampler, nullptr);
    if (cloud_->shadow_map.view) vkDestroyImageView(device_, cloud_->shadow_map.view, nullptr);
    if (cloud_->shadow_map.image) vmaDestroyImage(allocator_, cloud_->shadow_map.image, cloud_->shadow_map.alloc);
    cloud_->shadow_map = {};
    cloud_->shadow_sampler = VK_NULL_HANDLE;
    cloud_->shadow_bound = false;
}

void VulkanEngine::init_clouds() {
    init_cloud_shadow_map();
    auto make = [&](AtmoImage& im, VkImageType type, VkFormat fmt, uint32_t w, uint32_t h, uint32_t d,
                    const char* name) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = type;
        ici.format = fmt;
        ici.extent = { w, h, d };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ici, &aci, &im.image, &im.alloc, nullptr), name);
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = im.image;
        vci.viewType = (type == VK_IMAGE_TYPE_3D) ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
        vci.format = fmt;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &im.view), name);
    };
    {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        si.maxLod = 0.0f;
        vk_check(vkCreateSampler(device_, &si, nullptr, &cloud_->sampler), "cloud sampler");
    }
    make(cloud_->img,    VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kCloudW, kCloudH, 1, "cloud layer");
    make(cloud_->history, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kCloudW, kCloudH, 1, "cloud history");
    make(cloud_->raw, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kCloudW, kCloudH, 1, "cloud layer, this frame's own");
    make(cloud_->near_map, VK_IMAGE_TYPE_2D, VK_FORMAT_R16_SFLOAT, kCloudW, kCloudH, 1, "cloud distance");
    cloud_->w = kCloudW; cloud_->h = kCloudH; cloud_->last_chart = ~0u; cloud_->depth_bound = VK_NULL_HANDLE;
    make(cloud_->shape,  VK_IMAGE_TYPE_3D, VK_FORMAT_R16_SFLOAT, kShapeN, kShapeN, kShapeN, "cloud shape noise");
    make(cloud_->detail, VK_IMAGE_TYPE_3D, VK_FORMAT_R16_SFLOAT, kDetailN, kDetailN, kDetailN, "cloud detail noise");
    make(cloud_->weather, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kWeatherN, kWeatherN, 1, "cloud weather");
    make(cloud_->planet, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kPlanetN, kPlanetN, 1, "planet weather");
    make(cloud_->window, VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, kWindowN, kWindowN, 1, "planet weather round the eye");
    cloud_->planet_row = -1; cloud_->window_whole = false;
    {
        VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = sizeof(planet_weather::State); bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo ai{}; ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(allocator_, &bi, &ai, &cloud_->planet_ubo, &cloud_->planet_ubo_alloc, nullptr), "planet weather block");
    }
    // Two immutable volumes. A missing asset falls back to Classic with valid dummy views.
    const auto forms = res::read("asset:clouds/forms.dat");
    const auto cells = res::read("asset:clouds/cells.dat");
    cloud_->lab_available = forms.ok && cells.ok && forms.bytes.size() == 112*80*112*8 &&
                            cells.bytes.size() == 96*96*96*4;
    cloud_->baked_form = -1;
    if (!cloud_->lab_available) log::warnf("[clouds] missing or invalid Cloud Lab data, using Classic");
    auto volume = [&](AtmoImage& im, VkFormat fmt, uint32_t x, uint32_t y, uint32_t z, const char* name) {
        if (!cloud_->lab_available) x = y = z = 1;
        make(im, VK_IMAGE_TYPE_3D, fmt, x, y, z, name);
    };
    volume(cloud_->forms, VK_FORMAT_R8_UNORM, 112, 80, 112*8, "cloud forms");
    volume(cloud_->cells, VK_FORMAT_R8G8B8A8_UNORM, 96, 96, 96, "cloud cells");
    volume(cloud_->field, VK_FORMAT_R16_SFLOAT, 160, 112, 160, "cloud erosion");
    volume(cloud_->advection, VK_FORMAT_R16G16B16A16_SFLOAT, 112, 80, 112, "cloud advection");
#ifndef __APPLE__      // (a check while compiling only; clang takes no const float in one)
    static_assert(cloud_sampling::cloud_light_cells == 128.f);
#endif
    volume(cloud_->density, VK_FORMAT_R16_SFLOAT, 128, 40, 128, "cloud density");
    volume(cloud_->lighting, VK_FORMAT_R16G16B16A16_SFLOAT, 128, 40, 128, "cloud light");
    VkBuffer staging{};
    VmaAllocation allocation{};
    if (cloud_->lab_available) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = forms.bytes.size() + cells.bytes.size();
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo ac{};
        ac.usage = VMA_MEMORY_USAGE_AUTO;
        ac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo mapped{};
        vk_check(vmaCreateBuffer(allocator_, &info, &ac, &staging, &allocation, &mapped), "cloud upload");
        auto* dst = static_cast<uint8_t*>(mapped.pMappedData);
        std::memcpy(dst, forms.bytes.data(), forms.bytes.size());
        std::memcpy(dst + forms.bytes.size(), cells.bytes.data(), cells.bytes.size());
        vk_check(vmaFlushAllocation(allocator_, allocation, 0, VK_WHOLE_SIZE), "cloud upload flush");
    }
    vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
        for (AtmoImage* im : { &cloud_->img, &cloud_->raw, &cloud_->near_map, &cloud_->shape, &cloud_->detail,
                           &cloud_->history, &cloud_->cells, &cloud_->forms, &cloud_->field, &cloud_->density, &cloud_->lighting, &cloud_->advection, &cloud_->weather, &cloud_->planet, &cloud_->window })
            vkinit::transition_image(cb, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        VkClearColorValue z{};
        VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                             VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT };
        VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cb, &di);
        if (staging) {
            VkBufferImageCopy copy{};
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            copy.imageExtent = {112, 80, 112*8};
            vkCmdCopyBufferToImage(cb, staging, cloud_->forms.image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
            copy.bufferOffset = forms.bytes.size();
            copy.imageExtent = {96, 96, 96};
            vkCmdCopyBufferToImage(cb, staging, cloud_->cells.image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
        }
        vkCmdClearColorImage(cb, cloud_->img.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r);
        vkCmdClearColorImage(cb, cloud_->near_map.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r);
        vkCmdPipelineBarrier2(cb, &di);
    });
    if (staging) vmaDestroyBuffer(allocator_, staging, allocation);
    {
        constexpr int bindings = 30;
        VkDescriptorSetLayoutBinding b[bindings]{};
        for (int i = 0; i < bindings; ++i) {
            b[i].binding = uint32_t(i);
            b[i].descriptorType = (i < 5 || (i >= 9 && i <= 13) || i == 18 || i == 20 || i == 24 || i == 26 || i == 29) ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                          : i == 28 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                          : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = bindings; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &cloud_->set_layout), "cloud set layout");
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 15 },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          14 },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,          1 },
        };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = 1; pci.poolSizeCount = 3; pci.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &cloud_->pool), "cloud pool");
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = cloud_->pool; dai.descriptorSetCount = 1; dai.pSetLayouts = &cloud_->set_layout;
        vk_check(vkAllocateDescriptorSets(device_, &dai, &cloud_->set), "cloud set");
        // Binding 2 (scene depth) is written every dispatch (view changes on resize).
        VkDescriptorImageInfo ii[bindings] = {
            { atmo_->sampler, atmo_->trans.view,   VK_IMAGE_LAYOUT_GENERAL },
            { atmo_->sampler, atmo_->sky.view,     VK_IMAGE_LAYOUT_GENERAL },
            { atmo_->sampler, VK_NULL_HANDLE,     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { cloud_->sampler, cloud_->shape.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->detail.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->img.view,    VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->shape.view,  VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->detail.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->forms.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->cells.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->field.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->density.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->lighting.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->field.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->density.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->lighting.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->history.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->advection.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->advection.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->weather.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->weather.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->near_map.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->raw.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->planet.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->planet.view, VK_IMAGE_LAYOUT_GENERAL },
            { cloud_->sampler, cloud_->window.view, VK_IMAGE_LAYOUT_GENERAL },
            { VK_NULL_HANDLE, cloud_->window.view, VK_IMAGE_LAYOUT_GENERAL },
            {},
            { atmo_->sampler, cloud_->img.view, VK_IMAGE_LAYOUT_GENERAL },
        };
        const VkDescriptorBufferInfo planet_block{ cloud_->planet_ubo, 0, sizeof(planet_weather::State) };
        VkWriteDescriptorSet w[bindings-1]{};
        int n = 0;
        for (int i = 0; i < bindings; ++i) {
            if (i == 2) continue;
            w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[n].dstSet = cloud_->set;
            w[n].dstBinding = uint32_t(i);
            w[n].descriptorCount = 1;
            w[n].descriptorType = b[i].descriptorType;
            if (i == 28) w[n].pBufferInfo = &planet_block; else w[n].pImageInfo = &ii[i];
            ++n;
        }
        vkUpdateDescriptorSets(device_, uint32_t(n), w, 0, nullptr);
    }
    {
        VkPushConstantRange pc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(CloudPC) };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &cloud_->set_layout;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pc;
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr, &cloud_->pipeline_layout), "cloud layout");
        VkShaderModule m = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + (rt_.fp16_effects ? "/clouds_half.comp.spv" : "/clouds.comp.spv"));
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = m;
        cci.stage.pName = "main";
        cci.layout = cloud_->pipeline_layout;
        vk_check(vkCreateComputePipelines(device_, pipeline_cache_, 1, &cci, nullptr, &cloud_->pipeline),
                 "cloud pipeline");
        vkDestroyShaderModule(device_, m, nullptr);
    }
    cloud_->noise_ready = false;
    log::info("[clouds] volumetric cloud layer ready (1920x1080, 128^3 + 64^3 noise)");
    init_fog();
}

void VulkanEngine::destroy_clouds() {
    destroy_fog();
    if (cloud_->sampler) vkDestroySampler(device_, cloud_->sampler, nullptr);
    cloud_->sampler = VK_NULL_HANDLE;
    if (cloud_->pipeline) vkDestroyPipeline(device_, cloud_->pipeline, nullptr);
    if (cloud_->pipeline_layout) vkDestroyPipelineLayout(device_, cloud_->pipeline_layout, nullptr);
    if (cloud_->pool) vkDestroyDescriptorPool(device_, cloud_->pool, nullptr);
    if (cloud_->set_layout) vkDestroyDescriptorSetLayout(device_, cloud_->set_layout, nullptr);
    for (AtmoImage* im : { &cloud_->img, &cloud_->raw, &cloud_->near_map, &cloud_->shape, &cloud_->detail,
                           &cloud_->history, &cloud_->cells, &cloud_->forms, &cloud_->field, &cloud_->density, &cloud_->lighting, &cloud_->advection, &cloud_->weather, &cloud_->planet, &cloud_->window }) {
        if (im->view) vkDestroyImageView(device_, im->view, nullptr);
        if (im->image) vmaDestroyImage(allocator_, im->image, im->alloc);
        *im = {};
    }
    if (cloud_->planet_ubo) vmaDestroyBuffer(allocator_, cloud_->planet_ubo, cloud_->planet_ubo_alloc);
    cloud_->planet_ubo = VK_NULL_HANDLE; cloud_->planet_ubo_alloc = nullptr;
    cloud_->pipeline = VK_NULL_HANDLE; cloud_->pipeline_layout = VK_NULL_HANDLE;
    cloud_->pool = VK_NULL_HANDLE; cloud_->set_layout = VK_NULL_HANDLE; cloud_->set = VK_NULL_HANDLE;
}

void VulkanEngine::dispatch_clouds(VkCommandBuffer cmd, bool early) {
    if (!cloud_->pipeline || !depth_view_) return;
    if (sys<PartySys>().party_sealed() && (!early || cloud_->noise_ready)) return;      // (no sky from a cellar, and no cloud's shadow in it; the noise is made once wherever the game starts)
    if (cloud_->depth_bound != depth_view_) {   // depth view changes only on resize
        wait_gpu_frames_idle();
        cloud_->depth_bound = depth_view_;
        VkDescriptorImageInfo di{ atmo_->sampler, depth_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = cloud_->set; w.dstBinding = 2; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &di;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    }
    const FrameView& fv = current_frame_view_;
    float p = glm::radians(rt_.sun_pitch_deg), y = glm::radians(rt_.sun_yaw_deg);
    glm::vec3 sun(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p));
    const glm::vec3 ground_light = sun;
    const bool clock_sun = rt_.day_night_enabled && env_->applied && env_->sun_elev > -999.0f;
    float sky_level = env_->cloud_k * glm::mix(1.0f, 0.40f, glm::clamp(env_->night, 0.0f, 1.0f));
    float direct = env_->cloud_direct;
    if (clock_sun) {
        const auto light = render::cloud_light(env_->sun_elev, env_->sun_dir, env_->moon_dir, env_->moon,
                                                env_->moon_light, env_->sky_ease, sky_level, wx_cur_.overcast);
        sun = light.direction;
        direct = light.direct;
        sky_level *= light.sky_gain;
    }
    CloudPC pc{};
    pc.inv_vp = fv.inv_vp;
    // eye.w = wind travel in metres.
    pc.eye = glm::vec4(fv.eye_pos, float(cloud_->travel));
    // Coverage and optical depth belong to the weather at every altitude.
    pc.params = glm::vec4(glm::clamp(rt_.cloud_coverage, 0.0f, 1.0f),
                          std::max(0.0f, rt_.cloud_density),
                          cloud_->lab_available ? float(glm::clamp(rt_.cloud_lab, 0, 8)) : 0.0f,
                          (env_->applied ? env_->base.atmosphere_intensity * sky_level : rt_.atmosphere_intensity) * 3.14159265f);
    pc.params2 = glm::vec4(float(frame_number_ % 64), kBottomRadiusKm + std::max(fv.eye_pos.y, 1.0f) * 0.001f,
                           direct, glm::clamp(rt_.cloud_scale, 0.3f, 4.0f));
    pc.params3 = glm::vec4(glm::clamp(rt_.cloud_base_m, 400.0f, 8000.0f), glm::clamp(rt_.cloud_tower_m, 300.0f, 12000.0f),
                           glm::clamp(rt_.cloud_softness, 0.01f, 1.0f), glm::clamp(rt_.cloud_erosion, 0.0f, 1.0f));
    pc.light_col = glm::vec4(rt_.sun_color, std::min(env_->overcast, 0.999f) + 2.0f * std::floor(1024.0f * glm::clamp(env_->far_rain, 0.0f, 1.0f) * (1.0f - glm::smoothstep(0.02f, 0.2f, wx_cur_.rain)) + 0.5f));      // (in the rain itself the far curtains are gone, as what they hang from is)   // w: how grey the deck is (rain clouds are grey, not sky-blue), + 2 x 1024ths (of sixteen steps the first hid half the sky in one frame) of rain curtains far off
    {
        // The cloud field is a function of home coordinates (m east / south of home) plus the
        // wind's travel, the same on every chart and in orbit.
        // Worked out here in double precision for the camera's ground point and handed
        // over in pieces that are exact in a float; the shader adds the offset from the camera.
        const globe::Chart& ch = globe::current();
        const double ex = double(fv.eye_pos.x), ez = double(fv.eye_pos.z);
        const glm::dvec2 h0 = globe::home_az(globe::to_planet(ch, ex, ez));
        const double d = 200.0;
        const glm::dvec2 hx = (globe::home_az(globe::to_planet(ch, ex + d, ez)) - globe::home_az(globe::to_planet(ch, ex - d, ez))) / (2.0 * d);
        const glm::dvec2 hz = (globe::home_az(globe::to_planet(ch, ex, ez + d)) - globe::home_az(globe::to_planet(ch, ex, ez - d))) / (2.0 * d);
        const double size = double(glm::clamp(rt_.cloud_scale, 0.3f, 4.0f));
        const glm::dvec2 hw = h0 + glm::dvec2(1.0, 0.35) * cloud_->travel;             // (carried by the wind)
        const glm::dvec2 wa = hw / (kCloudWeatherCell * size), wb = wa * 2.17 + 13.0;
        const glm::dvec2 ca = glm::floor(wa), cb = glm::floor(wb);
        pc.wx_a = glm::vec4(float(ca.x), float(ca.y), float(wa.x - ca.x), float(wa.y - ca.y));
        pc.wx_b = glm::vec4(float(cb.x), float(cb.y), float(wb.x - cb.x), float(wb.y - cb.y));
        const double per = kCloudShapePeriod * size;
        const glm::dvec3 sc(hw.x / per, -0.025 * cloud_->travel / per, hw.y / per);     // (the wind also carries the shapes slowly downward)
        pc.shape0 = glm::vec4(float(sc.x - std::floor(sc.x)), float(sc.y - std::floor(sc.y)), float(sc.z - std::floor(sc.z)), kCloudShadowExtent);
        pc.jmat = glm::vec4(float(hx.x), float(hz.x), float(hx.y), float(hz.y));
        // Cirrus (clouds.comp cirrus): carried by the high wind, faster than the cumulus and a
        // little across their way; its amount from the weather - wisps on a fair day, more as
        // the sky fills (a front coming), hidden by a closed deck anyway.
        // VIBE_CIRRUS=<0..1>: the amount, fixed (test hook).
        const glm::dvec2 hc = h0 + glm::dvec2(1.9, 0.15) * cloud_->travel;
        const glm::dvec2 cf = hc / (16.0 * per);      // (one tile of its field = 16 of the shape texture: clouds.comp)
        const float cov = glm::clamp(rt_.cloud_coverage, 0.0f, 1.0f);
        float amount = (0.40f + 0.50f * glm::smoothstep(0.10f, 0.55f, cov)) * (1.0f - 0.7f * glm::smoothstep(0.6f, 1.0f, wx_cur_.rain));
        static const float kCirrus = std::getenv("VIBE_CIRRUS") ? float(std::atof(std::getenv("VIBE_CIRRUS"))) : -1.0f;
        amount *= glm::smoothstep(0.0f, 0.10f, cov);
        if (kCirrus >= 0.0f) amount = kCirrus;
        pc.cirrus = glm::vec4(amount, float(cf.x - std::floor(cf.x)), float(cf.y - std::floor(cf.y)),
                              float(std::fmod(cloud_->travel / 240000.0, 1.0)));
        {
            const auto frame = globe::frame_at(globe::current(),fv.eye_pos.x,fv.eye_pos.z);
            const glm::vec3 st = glm::vec3(glm::transpose(frame) * env_->planet_sun);
            const float ai = env_->applied ? env_->base.atmosphere_intensity : rt_.atmosphere_intensity;
            pc.sun_true = glm::vec4(glm::normalize(st), std::max(0.0f, ai) * 3.14159265f * 0.8f);   // (as the cumulus' sun light, without the night dimming)
            // Above the local deck use daylight before the ground's
            // twilight and moon adjustments. The shader casts the
            // planet's shadow at each cloud, including the high sheet.
            const float orbital = glm::smoothstep(0.f,32000.f,fv.eye_pos.y-pc.params3.x-pc.params3.y);
            if (orbital > 0.f) {
                const glm::vec3 tint = env_->applied ? env_->base.sun_color : rt_.sun_color;
                pc.light_col = glm::mix(pc.light_col,glm::vec4(tint,pc.light_col.w),orbital);
            }
        }
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cloud_->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cloud_->pipeline_layout, 0, 1, &cloud_->set, 0, nullptr);
    auto barrier = [&]() {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT };
        VkDependencyInfo dinfo{}; dinfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dinfo.memoryBarrierCount = 1; dinfo.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dinfo);
    };
    auto run = [&](float mode, uint32_t gx, uint32_t gy, uint32_t gz) {
        // Ground shadows follow the light that the terrain actually receives.
        pc.sun = glm::vec4(mode == 3.0f ? ground_light : sun, mode);
        vkCmdPushConstants(cmd, cloud_->pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, gx, gy, gz);
        barrier();
    };
    enum : render::Mask { Shape=1, Detail=2, Field=4, Density=8, Light=16, Shadow=32, History=64, Sky=128, Advection=256, Weather=512, Raw=1024, Planet=2048, Window=4096 };
    render::Graph<10> graph;
    render::Mask imports = 0;
    const bool lab = pc.params.z > 0.f;
    const bool rebake = cloud_->baked_form != int(pc.params.z) || cloud_->baked_erosion != pc.params3.w;
    const bool volume_active = lab && pc.params.x > 0.f && pc.params.y > 0.f;
    const bool advect = volume_active && (rebake || !cloud_->advection_valid || pc.eye.w != cloud_->advected_travel);
    const uint32_t chart = globe::chart_serial();
    const float movement = glm::distance(fv.eye_pos, glm::vec3(cloud_->last_eye));
    // Row three of a perspective VP is the forward direction. A large
    // turn can expose sky where last frame only saw foreground geometry.
    const auto forward = [](const glm::mat4& vp) { return glm::vec3(vp[0].w,vp[1].w,vp[2].w); };
    const bool continuous = glm::dot(forward(fv.vp),forward(cloud_->last_vp)) > .995f &&
        cloud_->last_chart == chart && cloud_->last_frame + 1 == frame_number_ &&
        !rebake && glm::distance(sun, glm::vec3(cloud_->last_sun)) < 0.002f &&
        glm::distance(pc.params, cloud_->last_params) < 0.025f &&
        glm::distance(pc.params3, cloud_->last_shape) < 0.05f &&
        glm::distance(pc.light_col, cloud_->last_light) < 0.025f &&
        glm::distance(glm::vec4(ground_light, direct), cloud_->last_ground_light) < 0.025f &&
        std::abs(pc.eye.w - cloud_->last_eye.w) < 3.f && pc.params2.w == cloud_->last_sun.w;
    const auto update=render::cloud_update(volume_active && rt_.cloud_temporal,
        continuous && pc.params.z==cloud_->last_params.z && cloud_->last_params.y > 0.f, movement,
        pc.params3.x-fv.eye_pos.y, pc.params.x, frame_number_);
    if (early) {
        if (cloud_->noise_ready) imports |= Shape | Detail;
        else {
            graph.add({"cloud_shape",0,Shape,0});
            graph.add({"cloud_detail",0,Detail,1});
        }
        // The map follows integral weather cells, including wind, in the
        // home chart. Coverage and lighting are applied after lookup.
        const glm::ivec2 cell(pc.wx_a);
        if (!cloud_->noise_ready || cell != cloud_->weather_cell) {
            graph.add({"cloud_weather",Shape,Weather,9});
            cloud_->weather_cell = cell;
        } else imports |= Weather;
        // The planet's weather: the storms of this moment, a strip of the globe's map (all of it at first), and the
        // window round the eye, which has the site's weather in it.
        graph.add({"cloud_planet",0,Planet,11});
        graph.add({"cloud_window",Shape|Planet,Window,12});
        if (!lab || !rebake) imports |= Field;
        else graph.add({"cloud_form",0,Field,4});
        // The deformation lives in formation space, independent of the
        // camera and shared by every cloud, light ray and ground shadow.
        if (advect)
            graph.add({"cloud_advect",Field,Advection,8});
        else imports |= Advection;
        graph.add({"cloud_shadow",Shape|Detail|Field|Advection|Weather|Window,Shadow,3});
        barrier();
        {   // (this frame's block goes in once the frame before has read it: the clouds are its only readers)
            VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT,
                                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT };
            VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO; di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
            vkCmdPipelineBarrier2(cmd, &di);
            planet_weather::State now = env_->planet;
            const auto q = glm::quat_cast(globe::frame_at(globe::current(), pc.eye.x, pc.eye.z));      // (the camera's own place)
            now.eye = glm::vec4(float(q.x), float(q.y), float(q.z), float(q.w));
            vkCmdUpdateBuffer(cmd, cloud_->planet_ubo, 0, sizeof(now), &now);
            std::swap(mb.srcStageMask, mb.dstStageMask); std::swap(mb.srcAccessMask, mb.dstAccessMask);
            vkCmdPipelineBarrier2(cmd, &di);
        }
    } else {

        imports = Shape | Detail | Field | Shadow | Advection | Weather | Planet | Window;
        // The local light cache may be one frame old only in slow motion, and only while its grid stands where it stood.
        const auto middle = [](const glm::vec4& eye) { return glm::vec2(cloud_sampling::cloud_light_middle(eye.x), cloud_sampling::cloud_light_middle(eye.z)); };
        if (volume_active && (update.light || middle(pc.eye) != middle(cloud_->last_eye))) {
            graph.add({"cloud_density",Shape|Field|Advection|Weather|Window,Density,5});
            graph.add({"cloud_light",Density,Light,6});
        } else imports |= Light;
        if (update.history) graph.add({"cloud_reproject",0,History,7});
        else imports |= History;
        // The rays go to a picture of their own; the resolve makes the finer layer of it and of the history.
        graph.add({"cloud_view",Shape|Detail|Field|Light|History|Shadow|Advection|Weather|Planet|Window,Raw,2});
        graph.add({"cloud_resolve",Raw|History,Sky,10});
    }
    const auto gx = (cloud_->w+7)/8, gy = (cloud_->h+7)/8;
    const auto lx = (cloud_->layer_w+7)/8, ly = (cloud_->layer_h+7)/8;
    graph.record(imports, [&](const render::Pass& pass) {
        switch (pass.mode) {
        case 0: run(0,kShapeN/8,kShapeN/8,kShapeN); break;
        case 1: run(1,kDetailN/8,kDetailN/8,kDetailN); break;
        case 2:
            if (update.history) pc.params2.x += 64.f;
            // Above the layer there is no terrain inside the march. Use
            // the four columns for three direction vectors and the planet
            // frame, avoiding far-plane subtraction at orbital distances.
            if (cloud_sampling::cloud_above_layer(pc.eye.y,pc.params3.x,pc.params3.y)) {
                const auto rotation = glm::quat_cast(globe::frame_at(globe::current(), pc.eye.x, pc.eye.z));
                pc.inv_vp = glm::inverse(fv.proj * glm::mat4(glm::mat3(fv.view)));
                pc.inv_vp[2] = pc.inv_vp[3];
                pc.inv_vp[3] = glm::vec4(rotation.x, rotation.y, rotation.z, rotation.w);
            }
            run(2,gx,gy,1); break;
        case 3:
            if (update.partial_shadow) pc.params2.x += 64.f;
            if (!continuous) pc.params2.x += 128.f;       // (the wide map whole, not an eighth of it)
            run(3,64,64,1); break;
        case 10: {      // (its eye.w: the eye's way since last frame, m)
            const float travel = pc.eye.w;
            pc.eye.w = movement;
            run(10,lx,ly,1);
            pc.eye.w = travel;
        } break;
        case 4: run(4,20,14,160); break;
        case 8: run(8,14,10,112); break;
        case 9: run(9,kWeatherN/8,kWeatherN/8,1); break;
        case 11: {
            const auto light = pc.light_col;
            const bool all = cloud_->planet_row < 0;
            pc.light_col.x = all ? 0.f : float(cloud_->planet_row);
            run(11,kPlanetN/8,(all ? kPlanetN : kPlanetStrip)/8,1);
            pc.light_col = light;
            cloud_->planet_row = all ? 0 : (cloud_->planet_row + int(kPlanetStrip)) % int(kPlanetN);
        } break;
        case 12: {      // (a quarter of it a frame, all of it after a jump and at an aircraft's pace)
            const float frame_no = pc.params2.x;
            if (!continuous || !cloud_->window_whole || movement > 4.f) pc.params2.x += 128.f;
            run(12,kWindowN/8,kWindowN/8,1);
            pc.params2.x = frame_no;
            cloud_->window_whole = true;
        } break;
        case 5: case 6: run(float(pass.mode),16,5,128); break;
        case 7:
            // This pixel's ray through last frame's camera: columns 0, 1 and 2 make the ray one metre deep, column 3
            // is the eye, which the shader weighs with 1 / the cloud's distance.
            {
                const glm::dmat4 last(cloud_->last_vp);
                const glm::mat4 rays = glm::inverse(fv.proj * glm::mat4(glm::mat3(fv.view)));
                const glm::vec3 fwd = -glm::transpose(glm::mat3(fv.view))[2];
                const float deep = 1.f / std::max(glm::dot(glm::vec3(rays[3]), fwd), 1e-6f);
                pc.inv_vp = glm::mat4(last * glm::dmat4(glm::dvec4(glm::dvec3(rays[0]) * double(deep), 0.), glm::dvec4(glm::dvec3(rays[1]) * double(deep), 0.),
                                                        glm::dvec4(glm::dvec3(rays[3]) * double(deep), 0.), glm::dvec4(glm::dvec3(fv.eye_pos), 1.)));
            }
            run(7,lx,ly,1);
            pc.inv_vp = fv.inv_vp;
            break;
        }
        prof_mark(cmd, pass.name);
    });
    if (early) {
        cloud_->noise_ready = true;
        if (rebake) cloud_->advection_valid = false;
        if (advect) {
            cloud_->advected_travel = pc.eye.w;
            cloud_->advection_valid = true;
        }
        if (lab) {
            cloud_->baked_form = int(pc.params.z);
            cloud_->baked_erosion = pc.params3.w;
        }
    } else {
        cloud_->last_frame = frame_number_;
        cloud_->last_chart = chart;
        cloud_->last_vp = fv.vp;
        cloud_->last_eye = pc.eye;
        cloud_->last_sun = glm::vec4(sun, pc.params2.w);
        cloud_->last_params = pc.params;
        cloud_->last_shape = pc.params3;
        cloud_->last_light = pc.light_col;
        cloud_->last_ground_light = glm::vec4(ground_light, direct);
    }
}

// The cloud layer was a fixed 1920x1080 - 1.76x the pixels of a 1720x685
// internal frame it is sampled into 1:1 (sky fill runs at render
// resolution, before DLSS). Size it to the render extent instead; larger
// render extents are scaled down to the old pixel budget.
void VulkanEngine::ensure_cloud_target() {
    if (!cloud_->pipeline || !cloud_->img.image) return;
    // VIBE_CLOUD_RES=<0.25..1> retains its explicit internal-resolution override.
    static const char* e = std::getenv("VIBE_CLOUD_RES");
    const double detail = e ? std::atof(e) : double(rt_.cloud_res);
    const bool lab = cloud_->lab_available && rt_.cloud_lab > 0 && !e;
    const auto target = lab ? swapchain_extent_ : render_extent_;
    uint32_t w = render::cloud_side(render_extent_.width, target.width, detail);
    uint32_t h = render::cloud_side(render_extent_.height, target.height, detail);
    const double budget = double(kCloudW) * double(kCloudH);
    if (double(w) * double(h) > budget) {
        const double k = std::sqrt(budget / (double(w) * double(h)));
        w = std::max(16u, uint32_t(double(w) * k));
        h = std::max(16u, uint32_t(double(h) * k));
    }
    // The layer itself: twice as many points a side, no more than the picture it is laid into (clouds.comp resolve).
    const double finer = std::clamp(std::min(double(render_extent_.width) / w, std::sqrt(1.5 * budget / (double(w) * h))), 1.0, 2.0);
    const uint32_t lw = uint32_t(w * finer), lh = uint32_t(h * finer);
    if (w == cloud_->w && h == cloud_->h && lw == cloud_->layer_w && lh == cloud_->layer_h) return;
    wait_gpu_frames_idle();
    auto resize = [&](AtmoImage& target, uint32_t binding, uint32_t w, uint32_t h, VkFormat format = VK_FORMAT_R16G16B16A16_SFLOAT) {
        if (target.view) vkDestroyImageView(device_, target.view, nullptr);
        if (target.image) vmaDestroyImage(allocator_, target.image, target.alloc);
        target = {};
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = format;
        ici.extent = { w, h, 1 };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ici, &aci, &target.image, &target.alloc, nullptr), "cloud layer");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = target.image;
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = ici.format;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &target.view), "cloud layer view");
        vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
            vkinit::transition_image(cb, target.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            VkClearColorValue z{};
            VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cb, target.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r);
        });
        VkDescriptorImageInfo ii{ VK_NULL_HANDLE, target.view, VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet wr{};
        wr.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wr.dstSet = cloud_->set; wr.dstBinding = binding; wr.descriptorCount = 1;
        wr.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        wr.pImageInfo = &ii;
        vkUpdateDescriptorSets(device_, 1, &wr, 0, nullptr);
        if (binding == 5) {      // (the layer is also read with a filter)
            ii.sampler = atmo_->sampler; wr.dstBinding = 29; wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            vkUpdateDescriptorSets(device_, 1, &wr, 0, nullptr);
        }
    };
    resize(cloud_->img,5,lw,lh);
    resize(cloud_->history,17,lw,lh);
    resize(cloud_->raw,23,w,h);
    resize(cloud_->near_map,22,w,h,VK_FORMAT_R16_SFLOAT);
    cloud_->layer_w = lw; cloud_->layer_h = lh;
    cloud_->last_chart = ~0u;
    cloud_->w = w; cloud_->h = h;
    rewrite_compose_image_bindings();     // compose / sky fill sample it (binding 8)
    log::infof("[clouds] rays %ux%u, layer %ux%u (render extent %ux%u)", w, h, lw, lh, render_extent_.width, render_extent_.height);
}

void VulkanEngine::destroy_atmosphere() {
    destroy_clouds();
    if (atmo_->pipeline) vkDestroyPipeline(device_, atmo_->pipeline, nullptr);
    if (atmo_->pipeline_layout) vkDestroyPipelineLayout(device_, atmo_->pipeline_layout, nullptr);
    if (atmo_->pool) vkDestroyDescriptorPool(device_, atmo_->pool, nullptr);
    if (atmo_->set_layout) vkDestroyDescriptorSetLayout(device_, atmo_->set_layout, nullptr);
    if (atmo_->sampler) vkDestroySampler(device_, atmo_->sampler, nullptr);
    for (AtmoImage* im : { &atmo_->trans, &atmo_->ms, &atmo_->sky, &atmo_->ap }) {
        if (im->view) vkDestroyImageView(device_, im->view, nullptr);
        if (im->image) vmaDestroyImage(allocator_, im->image, im->alloc);
        *im = {};
    }
    atmo_->pipeline = VK_NULL_HANDLE; atmo_->pipeline_layout = VK_NULL_HANDLE;
    atmo_->pool = VK_NULL_HANDLE; atmo_->set_layout = VK_NULL_HANDLE;
    atmo_->sampler = VK_NULL_HANDLE; atmo_->set = VK_NULL_HANDLE;
}

void VulkanEngine::dispatch_atmosphere(VkCommandBuffer cmd) {
    if (!atmo_->pipeline) return;
    const FrameView& fv = current_frame_view_;
    float p = glm::radians(rt_.sun_pitch_deg), y = glm::radians(rt_.sun_yaw_deg);
    // Dusk / dawn: the sky is lit by the real sun under the horizon.
    if (env_->applied && env_->sky_real) { p = glm::radians(env_->sky_pitch); y = glm::radians(env_->sky_yaw); }
    glm::vec3 sun(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p));
    AtmoPC pc{};
    // World Y is metres above sea level; planet frame == world axes.
    const float h_km = std::max(fv.eye_pos.y, 1.0f) * 0.001f;
    // The haze's stretch (aerial_scale: the game's distances are short, so the air is made to
    // act as several times as much of it) is for views along the ground. From the air the
    // distances are real ones - a view down from 1500 m through six times the air turned the
    // land to the sky's blue - so it eases back to 1 between 300 m and 4 km up.
    const float aerial_k = glm::mix(std::max(0.1f, rt_.aerial_scale), 1.0f, glm::smoothstep(0.3f, 4.0f, h_km));
    pc.cam = glm::vec4(0.0f, kBottomRadiusKm + h_km, 0.0f, std::max(0.1f, aerial_k));
    pc.eye = glm::vec4(fv.eye_pos, std::max(0.5f, rt_.aerial_max_km));
    pc.inv_vp = fv.inv_vp;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, atmo_->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, atmo_->pipeline_layout, 0, 1, &atmo_->set, 0, nullptr);
    auto barrier = [&]() {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT };
        VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &di);
    };
    auto run = [&](float pass, uint32_t gx, uint32_t gy) {
        pc.sun = glm::vec4(sun, pass);
        vkCmdPushConstants(cmd, atmo_->pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, gx, gy, 1);
        barrier();
    };
    if (!atmo_->luts_ready) {
        run(0.0f, (kTransW + 7) / 8, (kTransH + 7) / 8);
        run(1.0f, (kMsW + 7) / 8, (kMsH + 7) / 8);
        atmo_->luts_ready = true;
    }
    run(2.0f, (kSkyW + 7) / 8, (kSkyH + 7) / 8);
    run(3.0f, (kApN + 7) / 8, (kApN + 7) / 8);
    prof_mark(cmd, "atmosphere");
    if (rt_.clouds_enabled) dispatch_clouds(cmd, false);
}


// ---------------------------------------------------------------------
// Froxel volumetric fog (shaders/froxel_fog.comp)
// ---------------------------------------------------------------------
namespace {
constexpr uint32_t kFogX = 160, kFogY = 90, kFogZ = 64;
struct FogPC {
    glm::mat4 inv_vp;
    glm::vec4 eye;      // xyz camera (m), w time
    glm::vec4 sun;      // xyz toward sun, w pass
    glm::vec4 sun_col;  // rgb (engine E * pi), w ground reference height (m)
    glm::vec4 amb;      // rgb ambient, w frame
    glm::vec4 params;   // density, height falloff, anisotropy, max distance
    glm::mat4 prev_vp;  // last frame's view-projection (its volume's)
    glm::vec4 hist;     // xyz last frame's eye, w 1 = use the history
    glm::vec4 misc;     // x lake mist, y rain's extra scattering for local lights (1/m), z local-light strength, w frame (+256: no cloud shadow)
};
static_assert(sizeof(FogPC) <= 256, "fog push constants");
// Fog bindings: 0 scene UBO, 1 this frame's inject (sampled), 2 integrated (storage), 3 noise,
// 4 TLAS, 5 leaf atlas, 6 far-mountain sun shadow, 7 cloud shadow map, 8 last frame's inject
// (sampled), 9 this frame's inject (storage), 10 the light list (lights.cpp; storage buffer).
constexpr int kFogBindings = 11;
}  // namespace

void VulkanEngine::init_fog() {
    init_cloud_shadow_map();      // (binding 7; made here if the cloud pass has not yet)
    for (AtmoImage* im : { &fog_->inject, &fog_->inject_b, &fog_->integ }) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_3D;
        ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        ici.extent = { kFogX, kFogY, kFogZ };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ici, &aci, &im->image, &im->alloc, nullptr), "fog volume");
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = im->image;
        vci.viewType = VK_IMAGE_VIEW_TYPE_3D;
        vci.format = ici.format;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &im->view), "fog volume view");
    }
    vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_, [&](VkCommandBuffer cb) {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                             VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT };
        VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
        for (AtmoImage* im : { &fog_->inject, &fog_->inject_b, &fog_->integ })
            vkinit::transition_image(cb, im->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdPipelineBarrier2(cb, &di);
        // Integrated volume = (L 0, T 1) until the first dispatch: no fog. Inject volumes = no
        // medium (the first frame does not use the history anyway).
        VkClearColorValue clr{ { 0.0f, 0.0f, 0.0f, 1.0f } };
        VkClearColorValue zero{ { 0.0f, 0.0f, 0.0f, 0.0f } };
        VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cb, fog_->integ.image, VK_IMAGE_LAYOUT_GENERAL, &clr, 1, &r);
        vkCmdClearColorImage(cb, fog_->inject.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &r);
        vkCmdClearColorImage(cb, fog_->inject_b.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &r);
        vkCmdPipelineBarrier2(cb, &di);
    });
    VkDescriptorType types[kFogBindings] = {
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,             // 0: scene UBO
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 1: this frame's inject (integrate reads it)
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              // 2: integrated
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 3: noise
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, // 4
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 5: leaf atlas (card cut-outs)
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 6: whole-map terrain sun shadow
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 7: cloud shadow map
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,     // 8: last frame's inject (history)
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,              // 9: this frame's inject (written)
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER };           // 10: the light list (lights.cpp)
    {
        VkDescriptorSetLayoutBinding b[kFogBindings]{};
        for (int i = 0; i < kFogBindings; ++i) {
            b[i].binding = uint32_t(i);
            b[i].descriptorType = types[i];
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        lci.bindingCount = kFogBindings; lci.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &fog_->set_layout), "fog set layout");
        VkDescriptorPoolSize sizes[] = {
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12 },
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 },
        };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.maxSets = 2; pci.poolSizeCount = uint32_t(std::size(sizes)); pci.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &fog_->pool), "fog pool");
        const VkDescriptorSetLayout lays[2] = { fog_->set_layout, fog_->set_layout };
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = fog_->pool; dai.descriptorSetCount = 2; dai.pSetLayouts = lays;
        vk_check(vkAllocateDescriptorSets(device_, &dai, fog_->sets), "fog sets");
        fog_->set = fog_->sets[0];
        for (int k = 0; k < 2; ++k) {
            const AtmoImage& mine  = k == 0 ? fog_->inject : fog_->inject_b;
            const AtmoImage& other = k == 0 ? fog_->inject_b : fog_->inject;
            VkDescriptorBufferInfo ubo{ scene_ubo_buffer_, 0, sizeof(SceneUBO) };
            VkDescriptorImageInfo ii[kFogBindings] = {
                {},
                { atmo_->sampler, mine.view,  VK_IMAGE_LAYOUT_GENERAL },
                { VK_NULL_HANDLE, fog_->integ.view,  VK_IMAGE_LAYOUT_GENERAL },
                { cloud_->sampler, cloud_->detail.view, VK_IMAGE_LAYOUT_GENERAL },
                {}, {}, {},
                { cloud_->shadow_sampler, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL },
                { atmo_->sampler, other.view, VK_IMAGE_LAYOUT_GENERAL },
                { VK_NULL_HANDLE, mine.view, VK_IMAGE_LAYOUT_GENERAL },
            };
            VkWriteDescriptorSet w[kFogBindings]{};
            uint32_t n = 0;
            for (int i : { 0, 1, 2, 3, 7, 8, 9 }) {
                w[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w[n].dstSet = fog_->sets[k];
                w[n].dstBinding = uint32_t(i);
                w[n].descriptorCount = 1;
                w[n].descriptorType = types[i];
                if (i == 0) w[n].pBufferInfo = &ubo; else w[n].pImageInfo = &ii[i];
                ++n;
            }
            vkUpdateDescriptorSets(device_, n, w, 0, nullptr);
            // The light list (binding 10): lamps, cars' lamps, floodlights in the air
            // (froxel_fog.comp local_lights). Made on first use; without it the shader keeps to
            // the scene block's lamp slots (the list's flag in lp_flags is off then).
            if (VkBuffer lb = light_list_buffer(allocator_)) {
                VkDescriptorBufferInfo lbi{ lb, 0, VK_WHOLE_SIZE };
                VkWriteDescriptorSet wv{};
                wv.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                wv.dstSet = fog_->sets[k]; wv.dstBinding = 10; wv.descriptorCount = 1;
                wv.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                wv.pBufferInfo = &lbi;
                vkUpdateDescriptorSets(device_, 1, &wv, 0, nullptr);
            }
            if (sun_->horizon_view) {
                VkDescriptorImageInfo hz{ sun_->horizon_sampler, sun_->horizon_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
                VkWriteDescriptorSet wh{};
                wh.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                wh.dstSet = fog_->sets[k]; wh.dstBinding = 6; wh.descriptorCount = 1;
                wh.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                wh.pImageInfo = &hz;
                vkUpdateDescriptorSets(device_, 1, &wh, 0, nullptr);
            }
        }
    }
    {
        VkPushConstantRange pc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(FogPC) };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &fog_->set_layout;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pc;
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr, &fog_->pipeline_layout), "fog layout");
        VkShaderModule m = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/froxel_fog.comp.spv");
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = m;
        cci.stage.pName = "main";
        cci.layout = fog_->pipeline_layout;
        vk_check(vkCreateComputePipelines(device_, pipeline_cache_, 1, &cci, nullptr, &fog_->pipeline),
                 "fog pipeline");
        vkDestroyShaderModule(device_, m, nullptr);
    }
    fog_->tlas_bound = 0;
    fog_->have_hist = false;
    log::info("[fog] froxel volumetric fog ready (160x90x64, RT sun visibility, cloud shadow, local lights, history)");
}

void VulkanEngine::destroy_fog() {
    if (fog_->pipeline) vkDestroyPipeline(device_, fog_->pipeline, nullptr);
    if (fog_->pipeline_layout) vkDestroyPipelineLayout(device_, fog_->pipeline_layout, nullptr);
    if (fog_->pool) vkDestroyDescriptorPool(device_, fog_->pool, nullptr);
    if (fog_->set_layout) vkDestroyDescriptorSetLayout(device_, fog_->set_layout, nullptr);
    for (AtmoImage* im : { &fog_->inject, &fog_->inject_b, &fog_->integ }) {
        if (im->view) vkDestroyImageView(device_, im->view, nullptr);
        if (im->image) vmaDestroyImage(allocator_, im->image, im->alloc);
        *im = {};
    }
    fog_->pipeline = VK_NULL_HANDLE; fog_->pipeline_layout = VK_NULL_HANDLE;
    fog_->pool = VK_NULL_HANDLE; fog_->set_layout = VK_NULL_HANDLE; fog_->set = VK_NULL_HANDLE;
    fog_->sets[0] = fog_->sets[1] = VK_NULL_HANDLE;
    fog_->have_hist = false;
}

void VulkanEngine::dispatch_fog(VkCommandBuffer cmd) {
    if (!fog_->pipeline || !ptlas::binding.buffer) return;
    if (fog_->tlas_bound != ptlas::binding.buffer) {   // the TLAS handle changes when it is reallocated
        wait_gpu_frames_idle();
        for (int k = 0; k < 2; ++k) {
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.pBufferInfo = &ptlas::binding;
            w.dstSet = fog_->sets[k]; w.dstBinding = 4; w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            // Leaf atlas (binding 5) rides along: it is loaded long before the
            // first TLAS, and the shader alpha-tests leaf cards with it.
            VkDescriptorImageInfo leaf_ii{ texture_sampler_, albedo_textures_[kTexLeaf].view,
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet wl{};
            wl.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            wl.dstSet = fog_->sets[k]; wl.dstBinding = 5; wl.descriptorCount = 1;
            wl.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wl.pImageInfo = &leaf_ii;
            // Far-mountain sun shadow (binding 6): created after the fog set, so it
            // is bound here too.
            VkDescriptorImageInfo hz_ii{ sun_->horizon_sampler, sun_->horizon_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet wh = wl;
            wh.dstBinding = 6;
            wh.pImageInfo = &hz_ii;
            const VkWriteDescriptorSet ws[3] = { w, wl, wh };
            vkUpdateDescriptorSets(device_, 3, ws, 0, nullptr);
        }
        fog_->tlas_bound = ptlas::binding.buffer;
    }
    const FrameView& fv = current_frame_view_;
    float p = glm::radians(rt_.sun_pitch_deg), y = glm::radians(rt_.sun_yaw_deg);
    glm::vec3 sun(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p));
    FogPC pc{};
    pc.inv_vp = fv.inv_vp;
    pc.eye = glm::vec4(fv.eye_pos, static_cast<float>(glfwGetTime()));
    pc.sun_col = glm::vec4(last_sun_rgb_ * rt_.sun_intensity * 3.14159265f, rt_.water_level + 1.0f);
    pc.amb = glm::vec4(last_sky_rgb_ * rt_.ambient_strength * 0.8f, float(frame_number_ % 64));
    pc.params = glm::vec4(std::max(0.0f, rt_.fog_density), std::max(0.0f, rt_.fog_height_falloff),
                          glm::clamp(rt_.fog_anisotropy, -0.9f, 0.95f), std::max(20.0f, rt_.fog_max_dist));
    // Mist on the lake: thickest in the cool hours (dawn, dusk, night),
    // nearly gone at midday.
    {
        const float h = std::fmod(rt_.time_of_day + 24.0f, 24.0f);
        auto bump = [](float x, float c, float w) { float t = std::clamp(1.0f - std::abs(x - c) / w, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
        const float cool = std::max({ bump(h, 6.5f, 3.5f), bump(h, 20.5f, 3.0f), (h < 5.0f || h > 22.0f) ? 0.7f : 0.0f });
        pc.misc.x = std::clamp(rt_.lake_mist, 0.0f, 3.0f) * (0.15f + 0.85f * cool);
    }
    // Local lights in the air (lamps, a car's beam): the rain's drops scatter them too (the fog
    // density is the rest). VIBE_FOG_LIGHTS=<k>: their strength (0 = off; default 4 - more than the medium alone gives, so a halo reads in a light mist).
    // VIBE_FOG_NO_CLOUD_SHADOW=1: the cloud layer's shade left out of the fog.
    {
        // (VIBE_NO_FOG_LIGHTS=1: the same as VIBE_FOG_LIGHTS=0 - no lamps, beams or flashes in the air)
        static const float kLights = std::getenv("VIBE_NO_FOG_LIGHTS") ? 0.0f
                                   : std::getenv("VIBE_FOG_LIGHTS") ? float(std::atof(std::getenv("VIBE_FOG_LIGHTS"))) : 4.0f;
        static const bool kNoCs = std::getenv("VIBE_FOG_NO_CLOUD_SHADOW") != nullptr;
        // CRISP LAMPS IN THE RAIN (2026-12-04, the owner: "in night especially in rain lots of lights
        // are like super blurred"). Two things put a bright cloud round every lamp, pump and canopy
        // edge in rain: the rain's own scattering here was 0.006 /m (a visibility of ~600 m - a
        // drizzle's drops are millimetres across and scatter into a narrow forward lobe; heavy rain
        // is a few km), and the fog density the lights scatter in carries the weather's whole
        // haze factor (environment.cpp: x5 in the Rain type - that factor is the distance's veil,
        // not mist round a lamp). Drawn at the froxels' resolution, that cloud was a blocky glow.
        // Now the drops scatter 0.0012 /m at full rain and the lights see the fog without the
        // rain / grey-deck / snowfall part of the weather's factor (a mist or Fog type keeps its
        // halos: that part, 6 x fog, stays). A clear night is unchanged.
        const float rain_k = glm::clamp(env_->rain, 0.0f, 1.0f);
        const float veil = 1.0f + 0.6f * wx_cur_.overcast + 2.0f * rain_k + 1.5f * glm::clamp(env_->snowfall, 0.0f, 1.0f);
        pc.misc.y = 0.0012f * rain_k * veil;          // (x veil: the shader adds it to the density, and the strength below divides both)
        pc.misc.z = std::max(0.0f, kLights) / veil;
        static const bool kNoLs = std::getenv("VIBE_FOG_LIGHTS_NO_SHADOW") != nullptr;   // (test: the lights in the air without their shadow rays)
        pc.misc.w = float(frame_number_ % 256) + (kNoCs ? 256.0f : 0.0f) + (kNoLs ? 512.0f : 0.0f);
    }
    // The history: last frame's volume, reprojected. Not after start-up, nor when the eye
    // jumped (a teleport, a chart change re-centring the coordinates: the old volume stands for
    // other air). VIBE_FOG_NO_HISTORY=1: off.
    {
        static const bool kNoHist = std::getenv("VIBE_FOG_NO_HISTORY") != nullptr || std::getenv("VIBE_NO_FOG_HISTORY") != nullptr;
        const bool ok = fog_->have_hist && !kNoHist && glm::distance(fog_->last_eye, fv.eye_pos) < 30.0f;
        pc.prev_vp = ok ? fog_->last_vp : fv.vp;
        pc.hist = glm::vec4(ok ? fog_->last_eye : fv.eye_pos, ok ? 1.0f : 0.0f);
        fog_->last_vp = fv.vp; fog_->last_eye = fv.eye_pos; fog_->have_hist = true;
    }
    // (The hand torch's beam is NOT injected here: at froxel resolution it was a foggy ball in
    // front of the lens. It is integrated per pixel instead, see flashlight_beam in
    // scene_ubo.glsl. A car's beam is - faded out over its first metres.)
    fog_->cur ^= 1;
    VkDescriptorSet set = fog_->sets[fog_->cur];
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fog_->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fog_->pipeline_layout, 0, 1, &set, 0, nullptr);
    auto barrier = [&]() {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT };
        VkDependencyInfo di{}; di.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &di);
    };
    barrier();                   // (the volume written now was read as the history a frame ago)
    pc.sun = glm::vec4(sun, 0.0f);
    vkCmdPushConstants(cmd, fog_->pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (kFogX + 7) / 8, (kFogY + 7) / 8, kFogZ);
    barrier();
    pc.sun.w = 1.0f;
    vkCmdPushConstants(cmd, fog_->pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (kFogX + 7) / 8, (kFogY + 7) / 8, 1);
    barrier();
}

} // namespace vibe
