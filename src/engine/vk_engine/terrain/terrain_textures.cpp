// terrain_textures.cpp - terrain GPU textures: height maps, CLOD instances, aux (curvature / sky-vis), grass mask, fog wisps
// (split out of terrain_resources.cpp; see docs/ARCHITECTURE.md for the map.)
// Terrain CPU/GPU resources: heightmap sculpting (FBM noise/erosion brush),
// grass-eligibility mask, height textures, quadtree CLOD instancing, the
// async sun-shadow bake worker, and the curvature/sky-vis aux + grass-mask
// + fog-wisp procedural textures. Split out of world.cpp (maintainability).

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/highway.h"
#include "engine/road_surface.h"
#include "engine/airfield.h"
#include "engine/ground_cover.h"
#include "engine/vk_engine/state/fog.h"
#include "engine/vk_engine/state/height_maps.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/gltf_loader.h"
#include "engine/grass.h"
#include "engine/skybox.h"
#include "engine/terrain.h"
#include "engine/texture.h"
#include "engine/face_morph_data.h"     // (half floats: the delta map's error as halves, with VIBE_LOG_VRAM)
#include "engine/water_course.h"
#include "engine/water_work.h"
#include "engine/river_bank.h"
#include "engine/stone_carpet.h"
#include "engine/vk_engine/rock_sandstone.h"   // (sand_ground: the grass is thin in the sandstone country)

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <future>
#include <limits>
#include <utility>
#include <vector>

namespace vibe {

void TerrainDataSys::init_terrain_height_texture() {
    if (eng.terrain_data_.heights.empty()) {
        log::warn("init_terrain_height_texture: heightmap empty, skipping");
        return;
    }
    // Heightmap is stored as (dim+1) × (dim+1) — vertices, not cells —
    // so the texture must match that or the row-stride doesn't line up
    // and the upload scrambles the data (cells get shifted by 1 column
    // per row). Texture is dim+1 in each axis to match.
    const int W = eng.terrain_data_.dim + 1;
    const int H = eng.terrain_data_.dim + 1;

    // Cache the max for the raymarch's upper-bound clip. Compute once
    // here — sculpt edits don't update the texture anyway.
    float max_h = 0.0f;
    for (float h : eng.terrain_data_.heights) if (h > max_h) max_h = h;
    eng.terrain_height_max_ = max_h;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R32_SFLOAT;
    ici.extent = { static_cast<uint32_t>(W),
                   static_cast<uint32_t>(H), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    const bool sparse = HeightMaps::make_delta_image(eng, W);      // (memory only where something was dug: state/height_maps.h)
    if (!sparse) vk_check(vmaCreateImage(eng.allocator_, &ici, &aci,
                             &eng.terrain_height_image_,
                             &eng.terrain_height_alloc_, nullptr),
             "terrain height image");

    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.terrain_height_image_;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R32_SFLOAT;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.baseMipLevel = 0;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.baseArrayLayer = 0;
    vci.subresourceRange.layerCount = 1;
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.terrain_height_view_),
             "terrain height view");

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;     // bilinear height interpolation
    si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &eng.terrain_height_sampler_),
             "terrain height sampler");

    upload_terrain_height_payload(VK_IMAGE_LAYOUT_UNDEFINED);

    // Write binding 8.
    VkDescriptorImageInfo dii{};
    dii.sampler = eng.terrain_height_sampler_;
    dii.imageView = eng.terrain_height_view_;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.scene_desc_set_;
    w.dstBinding = 8;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &dii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);

    const double whole = double(W) * H * sizeof(float) / (1024.0 * 1024.0);
    if (sparse) {
        const HeightMaps& M = HeightMaps::of(eng);
        log::infof("heightmap texture uploaded (%dx%d, %.1f MB held of %.1f: %d of %zu blocks)", W, H, double(M.page) * M.held_n / (1024.0 * 1024.0), whole, M.held_n, M.held.size());
    } else log::infof("heightmap texture uploaded (%dx%d, %.1f MB)", W, H, whole);
}

void TerrainDataSys::refresh_terrain_height_texture() {
    if (!eng.terrain_height_image_ || eng.terrain_data_.heights.empty()) return;
    upload_terrain_height_payload(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    eng.terrain_height_dirty_ = false;
}

// Shared upload helper for both init_ and refresh_terrain_height_texture.
// Allocates a host-mapped staging buffer, writes the delta-from-baseline
// (or raw heights if no baseline), runs a one-shot transition+copy+
// transition, frees the staging.
void TerrainDataSys::upload_terrain_height_payload(VkImageLayout src_layout) {
    const int W = eng.terrain_data_.dim + 1;
    const int H = eng.terrain_data_.dim + 1;
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(W) *
                                static_cast<VkDeviceSize>(H) * sizeof(float);

    // DELTA from baseline so the raymarch shader can layer sculpt edits on
    // top of its own GLSL FBM. On first launch baseline == current →
    // delta is all zeros → no change to the procedural look.
    const size_t n = static_cast<size_t>(W) * static_cast<size_t>(H);
    std::vector<float> delta;
    if (eng.terrain_base_.fits(eng.terrain_data_.heights)) {
        delta.resize(n);
        for (size_t i = 0; i < n; ++i) {
            delta[i] = eng.terrain_data_.heights[i] - eng.terrain_base_.at(i, eng.terrain_data_.heights[i]);
        }
        // With the video memory report (VIBE_LOG_VRAM): what this map would lose as half floats (64 -> 32 MB) -
        // the largest and the mean error over the texels that are not zero. Measured, not done: see
        // docs/systems/performance.md "Video memory, December 2026".
        if (static const bool lg = std::getenv("VIBE_LOG_VRAM") != nullptr; lg) {
            double worst = 0.0, sum = 0.0, big = 0.0;
            size_t nz = 0, over_mm = 0;
            for (size_t i = 0; i < n; ++i) {
                if (delta[i] == 0.0f) continue;
                ++nz;
                const double e = std::abs(double(facemorph::half_to_float(facemorph::float_to_half(delta[i]))) - double(delta[i]));
                worst = std::max(worst, e); sum += e;
                big = std::max(big, double(std::abs(delta[i])));
                if (e > 0.001) ++over_mm;
            }
            log::infof("[terrain] height delta map as half floats: %zu of %zu texels not zero, largest |delta| %.2f m; error worst %.2f mm, mean %.3f mm, %zu texels over 1 mm",
                       nz, n, big, worst * 1000.0, nz ? sum / double(nz) * 1000.0 : 0.0, over_mm);
        }
        // VIBE_DUMP_DELTA=<x>,<z>: the land's height above its baseline round that place, 3 m apart (cm), to the log.
        if (const char* dd = std::getenv("VIBE_DUMP_DELTA")) {
            float gx = 0.0f, gz = 0.0f;
            std::sscanf(dd, "%f,%f", &gx, &gz);
            const float cell = 2048.0f / float(W - 1);
            for (int j = -6; j <= 6; ++j) {
                std::string row;
                for (int i = -6; i <= 6; ++i) {
                    const int mx = std::clamp(int(std::lround((gx + float(i) * 1.0f + 0.5f * 2048.0f) / cell)), 0, int(W) - 1), mz = std::clamp(int(std::lround((gz + float(j) * 1.0f + 0.5f * 2048.0f) / cell)), 0, int(H) - 1);
                    char b[16]; std::snprintf(b, sizeof(b), "%6.0f", double(eng.terrain_data_.heights[size_t(mz) * W + mx]) * 10.0);
                    row += b;
                }
                log::infof("[delta] z %+3d m:%s", j * 3, row.c_str());
            }
        }
    }
    const std::vector<float>& sent = delta.empty() ? eng.terrain_data_.heights : delta;
    if (HeightMaps::of(eng).sparse) { HeightMaps::upload_delta(eng, sent, src_layout); return; }
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    VkBufferCreateInfo bci{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr, .flags = 0, .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0, .pQueueFamilyIndices = nullptr,
    };
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &stage_alloc, nullptr);
    VmaAllocationInfo ai{};
    vmaGetAllocationInfo(eng.allocator_, stage_alloc, &ai);
    std::memcpy(ai.pMappedData, sent.data(), static_cast<size_t>(bytes));

    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.terrain_height_image_,
                                  src_layout,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = { static_cast<uint32_t>(W),
                                static_cast<uint32_t>(H), 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.terrain_height_image_,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                1, &region);
        vkinit::transition_image(cb, eng.terrain_height_image_,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);
}


void TerrainDataSys::destroy_terrain_height_texture() {
    HeightMaps::destroy(eng);
    if (eng.terrain_height_view_) {
        vkDestroyImageView(eng.device_, eng.terrain_height_view_, nullptr);
        eng.terrain_height_view_ = VK_NULL_HANDLE;
    }
    if (eng.terrain_height_image_) {
        vmaDestroyImage(eng.allocator_, eng.terrain_height_image_,
                         eng.terrain_height_alloc_);
        eng.terrain_height_image_ = VK_NULL_HANDLE;
        eng.terrain_height_alloc_ = nullptr;
    }
    if (eng.terrain_height_sampler_) {
        vkDestroySampler(eng.device_, eng.terrain_height_sampler_, nullptr);
        eng.terrain_height_sampler_ = VK_NULL_HANDLE;
    }
    if (eng.terrain_height_full_view_) {
        vkDestroyImageView(eng.device_, eng.terrain_height_full_view_, nullptr);
        eng.terrain_height_full_view_ = VK_NULL_HANDLE;
    }
    if (eng.terrain_height_full_image_) {
        vmaDestroyImage(eng.allocator_, eng.terrain_height_full_image_,
                         eng.terrain_height_full_alloc_);
        eng.terrain_height_full_image_ = VK_NULL_HANDLE;
        eng.terrain_height_full_alloc_ = nullptr;
    }
    if (eng.terrain_height_full_sampler_) {
        vkDestroySampler(eng.device_, eng.terrain_height_full_sampler_, nullptr);
        eng.terrain_height_full_sampler_ = VK_NULL_HANDLE;
    }
}

// Stages the FULL baked terrain heights (NOT the baseline delta) into
// terrain_height_full_image_. This is the exact terrain_data_.heights
// array the CDLOD mesh + physics are built from, so the water path can
// reference the real mesh surface without evaluating FBM noise.
void TerrainDataSys::upload_terrain_height_full_payload(VkImageLayout src_layout) {
    const int W = eng.terrain_data_.dim + 1;
    const int H = eng.terrain_data_.dim + 1;
    const int step = HeightMaps::of(eng).reduced ? HeightMaps::kStep : 1;      // (the small one is bound: state/height_maps.h)
    const int w = (W - 1) / step + 1, h = (H - 1) / step + 1;
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) *
                                static_cast<VkDeviceSize>(h) * sizeof(float);
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    VkBufferCreateInfo bci{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr, .flags = 0, .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0, .pQueueFamilyIndices = nullptr,
    };
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &stage_alloc, nullptr);
    VmaAllocationInfo ai{};
    vmaGetAllocationInfo(eng.allocator_, stage_alloc, &ai);
    // (with the regions' height tiles that lie over home added: regions.cpp)
    std::vector<float> with_regions;
    const auto& uploaded = regions_home_heights(with_regions);
    if (step == 1) std::memcpy(ai.pMappedData, uploaded.data(), static_cast<size_t>(bytes));
    else for (int z = 0; z < h; ++z) for (int x = 0; x < w; ++x) static_cast<float*>(ai.pMappedData)[size_t(z) * w + x] = uploaded[size_t(z) * step * W + size_t(x) * step];
    // Include region overlays and edits, on exactly the same upload as binding 17.
    static const bool bounds = !std::getenv("VIBE_NO_REFLECTION_BOUNDS");
    if (bounds) water_work::reflection_bounds(eng.terrain_max_grid_, uploaded.data(), W);
    eng.terrain_max_grid_ready_ = bounds;
    ++eng.terrain_height_upload_;
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.terrain_height_full_image_,
                                 src_layout,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = { static_cast<uint32_t>(w),
                               static_cast<uint32_t>(h), 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.terrain_height_full_image_,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1, &region);
        vkinit::transition_image(cb, eng.terrain_height_full_image_,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);
}

// ---- Quadtree CDLOD terrain (engine side) -------------------------------

void TerrainDataSys::init_terrain_clod() {
    if (eng.terrain_data_.heights.empty()) {
        log::warn("init_terrain_clod: heightmap empty, skipping");
        return;
    }
    eng.terrain_clod_patch_ = build_clod_patch_mesh(eng.device_, eng.allocator_,
                                                eng.graphics_queue_,
                                                eng.graphics_queue_family_);
    eng.terrain_clod_pyramid_ = build_clod_pyramid(eng.terrain_data_.heights.data(),
                                               eng.terrain_data_.dim,
                                               eng.terrain_data_.cell, 16.0f);

    // Host-visible per-frame instance ring: kFrameOverlap slots × two
    // lists (camera, shadow) × kClodMaxInstances.
    const VkDeviceSize bytes = VkDeviceSize(kFrameOverlap) * 2 *
                               kClodMaxInstances * sizeof(ClodInstance);
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo ai{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci,
                             &eng.terrain_clod_inst_buf_,
                             &eng.terrain_clod_inst_alloc_, &ai),
             "terrain clod instance buffer");
    eng.terrain_clod_inst_map_ = ai.pMappedData;
    log::infof("[terrain] CLOD ready: patch %u verts / %u idx, pyramid %d "
               "levels, instance ring %.0f KB",
               eng.terrain_clod_patch_.vertex_count,
               eng.terrain_clod_patch_.index_count,
               eng.terrain_clod_pyramid_.levels,
               double(bytes) / 1024.0);
}

void TerrainDataSys::destroy_terrain_clod() {
    destroy_mesh(eng.allocator_, eng.terrain_clod_patch_);
    if (eng.terrain_clod_inst_buf_) {
        vmaDestroyBuffer(eng.allocator_, eng.terrain_clod_inst_buf_,
                         eng.terrain_clod_inst_alloc_);
        eng.terrain_clod_inst_buf_ = VK_NULL_HANDLE;
        eng.terrain_clod_inst_alloc_ = nullptr;
        eng.terrain_clod_inst_map_ = nullptr;
    }
}

glm::vec4 TerrainDataSys::terrain_clod_hm_params() const {
    const float cell = (eng.terrain_data_.cell > 0.0f) ? eng.terrain_data_.cell : 1.0f;
    return glm::vec4(eng.terrain_data_.origin_x, eng.terrain_data_.origin_z,
                     1.0f / cell, 1.0f / float(eng.terrain_data_.dim + 1));
}

void TerrainDataSys::update_terrain_clod_instances() {
    eng.terrain_clod_cam_count_ = eng.terrain_clod_shadow_count_ = 0;
    if (!eng.terrain_clod_inst_map_ || eng.terrain_data_.heights.empty() ||
        eng.rt_.terrain_raymarch_enabled) {
        return;
    }
    ClodParams p;
    p.world_origin_x = eng.terrain_data_.origin_x;
    p.world_origin_z = eng.terrain_data_.origin_z;
    p.world_side     = float(eng.terrain_data_.dim) * eng.terrain_data_.cell;
    p.leaf_size_m    = 16.0f;
    p.levels = 1;
    while (p.leaf_size_m * float(1 << (p.levels - 1)) < p.world_side - 0.5f)
        ++p.levels;
    p.range0 = std::max(10.0f, eng.rt_.terrain_clod_range0);

    select_clod_nodes(p, eng.terrain_clod_pyramid_, eng.current_frame_view_.eye_pos,
                      eng.terrain_clod_nodes_);

    const uint32_t slot = uint32_t(eng.frame_number_ % kFrameOverlap);
    const uint32_t list_bytes = kClodMaxInstances * uint32_t(sizeof(ClodInstance));
    eng.terrain_clod_cam_offset_    = slot * 2 * list_bytes;
    eng.terrain_clod_shadow_offset_ = eng.terrain_clod_cam_offset_ + list_bytes;
    auto* cam_dst = reinterpret_cast<ClodInstance*>(
        static_cast<char*>(eng.terrain_clod_inst_map_) + eng.terrain_clod_cam_offset_);
    auto* sh_dst = reinterpret_cast<ClodInstance*>(
        static_cast<char*>(eng.terrain_clod_inst_map_) + eng.terrain_clod_shadow_offset_);

    const Frustum& camf = eng.current_frame_view_.frustum;
    const Frustum lightf = extract_frustum(eng.sun_->shadow_light_vp);
    for (const ClodNode& n : eng.terrain_clod_nodes_) {
        if (eng.terrain_clod_cam_count_ < kClodMaxInstances &&
            aabb_visible(camf, n.aabb_min, n.aabb_max)) {
            cam_dst[eng.terrain_clod_cam_count_++] = n.inst;
        }
        if (eng.terrain_clod_shadow_count_ < kClodMaxInstances &&
            aabb_visible(lightf, n.aabb_min, n.aabb_max)) {
            sh_dst[eng.terrain_clod_shadow_count_++] = n.inst;
        }
    }
}

// Whoever reads the full height map: the scene's set and the deferred pass's. (Both bindings may be written while a frame runs, as long as
// the map they named stays alive for it.)
void TerrainDataSys::write_height_full_bindings() {
    // Write binding 17.
    VkDescriptorImageInfo dii{};
    dii.sampler = eng.terrain_height_full_sampler_;
    dii.imageView = eng.terrain_height_full_view_;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.scene_desc_set_;
    w.dstBinding = 17;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &dii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    // (the deferred pass's own set: made later than this at start, written again when the map is exchanged. The others -
    //  particles, tufts, the water's two - compare the view and follow by themselves.)
    if (eng.deferred_lighting_desc_set_) {
        w.dstSet = eng.deferred_lighting_desc_set_;
        w.dstBinding = 21;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    }
}

void TerrainDataSys::init_terrain_height_full_texture() {
    if (eng.terrain_data_.heights.empty()) {
        log::warn("init_terrain_height_full_texture: heightmap empty, skipping");
        return;
    }
    const int W = eng.terrain_data_.dim + 1;
    const int H = eng.terrain_data_.dim + 1;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R32_SFLOAT;
    ici.extent = { static_cast<uint32_t>(W), static_cast<uint32_t>(H), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci,
                             &eng.terrain_height_full_image_,
                             &eng.terrain_height_full_alloc_, nullptr),
             "terrain height full image");

    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.terrain_height_full_image_;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R32_SFLOAT;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.baseMipLevel = 0;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.baseArrayLayer = 0;
    vci.subresourceRange.layerCount = 1;
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr,
                               &eng.terrain_height_full_view_),
             "terrain height full view");

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr,
                             &eng.terrain_height_full_sampler_),
             "terrain height full sampler");

    upload_terrain_height_full_payload(VK_IMAGE_LAYOUT_UNDEFINED);

    write_height_full_bindings();

    log::infof("full heightmap texture uploaded (%dx%d, %.1f MB)", W, H,
               static_cast<double>(W) * H * sizeof(float) / (1024.0 * 1024.0));
}

void TerrainDataSys::refresh_terrain_height_full_texture() {
    if (!eng.terrain_height_full_image_ || eng.terrain_data_.heights.empty()) return;
    ++HeightMaps::of(eng).changes;
    upload_terrain_height_full_payload(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// ---------------- Sun shadow map (single-cascade ortho) ----------------
//
// Standard depth-only shadow pass: one 2048² D32 depth target written
// from the sun's POV each frame, sampled by grass.vert as a
// sampler2DShadow at descriptor binding 7. Cube.frag continues to use
// RT shadow rays — we don't move the whole engine to CSM yet, this is
// the cheap path that lets dynamic occluders (castle, dyn-props) cast
// shadow on grass without firing a ray per blade.
//
// init_sun_shadow_resources / destroy_sun_shadow_resources /
// update_sun_shadow_light_vp / render_sun_shadow_pass moved to
// vk_engine/sun_shadow.cpp.


void TerrainDataSys::init_terrain_aux_texture() {
    if (eng.terrain_data_.heights.empty()) return;
    const int dim = 1024;
    const float kWorldSide = 2048.0f;
    std::vector<uint8_t> data(size_t(dim) * dim * 2, 0);

    auto h_at = [&](float wx, float wz) {
        return eng.sample_terrain_height(wx, wz);
    };
    const float curv_r = 5.0f;     // curvature stencil radius (m)
    const glm::vec2 dirs[8] = {
        { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f },
        { -1, 0 }, { -0.7071f, -0.7071f }, { 0, -1 }, { 0.7071f, -0.7071f },
    };
    const float steps[6] = { 3.0f, 6.0f, 11.0f, 20.0f, 38.0f, 70.0f };

    unsigned n_threads = (std::max)(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> workers;
    int rows_per = (dim + int(n_threads) - 1) / int(n_threads);
    for (unsigned t = 0; t < n_threads; ++t) {
        int z0 = int(t) * rows_per;
        int z1 = (std::min)(dim, z0 + rows_per);
        if (z0 >= z1) break;
        workers.emplace_back([&, z0, z1]() {
            for (int tz = z0; tz < z1; ++tz) {
                float wz = (float(tz) / dim - 0.5f) * kWorldSide;
                for (int tx = 0; tx < dim; ++tx) {
                    float wx = (float(tx) / dim - 0.5f) * kWorldSide;
                    float h0 = h_at(wx, wz);
                    // Curvature: 4-tap Laplacian at curv_r.
                    float lap = h_at(wx + curv_r, wz) + h_at(wx - curv_r, wz)
                              + h_at(wx, wz + curv_r) + h_at(wx, wz - curv_r)
                              - 4.0f * h0;
                    // lap > 0 = concave (valley floor). Map ±~6 m of
                    // Laplacian to the full byte range around 0.5.
                    float curv = std::clamp(0.5f - lap * 0.08f, 0.0f, 1.0f);
                    // Sky visibility: per direction take the max horizon
                    // slope over the step ladder; vis = 1 at open sky.
                    float vis_sum = 0.0f;
                    for (const glm::vec2& d : dirs) {
                        float max_slope = 0.0f;
                        for (float s : steps) {
                            float dh = h_at(wx + d.x * s, wz + d.y * s) - h0;
                            if (dh > 0.0f) {
                                max_slope = (std::max)(max_slope, dh / s);
                            }
                        }
                        float ang = std::atan(max_slope);   // 0..~pi/2
                        vis_sum += 1.0f - ang * (2.0f / 3.14159265f);
                    }
                    float vis = vis_sum / 8.0f;
                    size_t o = (size_t(tz) * dim + tx) * 2;
                    data[o]     = uint8_t(curv * 255.0f + 0.5f);
                    data[o + 1] = uint8_t(std::clamp(vis, 0.0f, 1.0f) * 255.0f + 0.5f);
                }
            }
        });
    }
    for (auto& th : workers) th.join();

    // Upload as RG8 + write binding 26.
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8_UNORM;
    ici.extent = { uint32_t(dim), uint32_t(dim), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &eng.terrain_aux_image_,
                            &eng.terrain_aux_alloc_, nullptr), "terrain aux image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.terrain_aux_image_;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8G8_UNORM;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.terrain_aux_view_),
             "terrain aux view");
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &eng.terrain_aux_sampler_),
             "terrain aux sampler");

    // Staging upload.
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_alloc = nullptr;
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = data.size();
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo ai{};
    vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &stage_alloc, &ai);
    std::memcpy(ai.pMappedData, data.data(), data.size());
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.terrain_aux_image_,
                                 VK_IMAGE_LAYOUT_UNDEFINED,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = { uint32_t(dim), uint32_t(dim), 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.terrain_aux_image_,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        vkinit::transition_image(cb, eng.terrain_aux_image_,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);

    // Write binding 26 (runs after descriptors are created).
    VkDescriptorImageInfo dii{};
    dii.sampler = eng.terrain_aux_sampler_;
    dii.imageView = eng.terrain_aux_view_;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.scene_desc_set_;
    w.dstBinding = 26;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &dii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    log::infof("[terrain] aux bake (curvature + sky-vis) %dx%d uploaded", dim, dim);
}

void TerrainDataSys::destroy_terrain_aux_texture() {
    eng.deferred_desc_sig_ = 0;   // handles may be recreated (even at the same address)
    if (eng.terrain_aux_view_)    vkDestroyImageView(eng.device_, eng.terrain_aux_view_, nullptr);
    if (eng.terrain_aux_image_)   vmaDestroyImage(eng.allocator_, eng.terrain_aux_image_, eng.terrain_aux_alloc_);
    if (eng.terrain_aux_sampler_) vkDestroySampler(eng.device_, eng.terrain_aux_sampler_, nullptr);
    eng.terrain_aux_view_ = VK_NULL_HANDLE;
    eng.terrain_aux_image_ = VK_NULL_HANDLE;
    eng.terrain_aux_alloc_ = nullptr;
    eng.terrain_aux_sampler_ = VK_NULL_HANDLE;
}

void TerrainDataSys::init_grass_mask_texture() {
    const int dim = kGrassMaskDim;
    const float kWorldSide = 2048.0f;     // matches kHeightmapSide
    // RG8 — 2 bytes per texel. The vector lives on the engine so the
    // GrassAdd/GrassRemove brush can paint into it without rebaking the
    // noise. We populate it here, upload from it once, and reupload via
    // reupload_grass_mask() after every paint stroke.
    eng.grass_mask_data_.assign(static_cast<size_t>(dim) * dim * 2, 0);
    std::vector<uint8_t>& data = eng.grass_mask_data_;

    auto smoothstep_f = [](float a, float b, float v) {
        float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    for (int z = 0; z < dim; ++z) {
        for (int x = 0; x < dim; ++x) {
            float wx = (static_cast<float>(x) + 0.5f) / dim * kWorldSide
                       - kWorldSide * 0.5f;
            float wz = (static_cast<float>(z) + 0.5f) / dim * kWorldSide
                       - kWorldSide * 0.5f;
            // R: presence — low-freq FBM, smoothstep gate.
            float n = fbm_noise2(wx * 0.02f, wz * 0.02f);
            float presence = smoothstep_f(0.40f, 0.55f, n);
            // Castle keep-out. The raymarched grass shader plants
            // blades at terrain Y (= plateau height inside castle), so
            // without this guard blade tips poke through the castle
            // floor brushes. The mask is 1024² over a 2048 m world
            // (в‰€2 m / texel) and the shader samples it with LINEAR
            // filtering — bilinear can leak presence ~2-4 m inward
            // from a hard boundary, so we use a wider keep-out band
            // (18 m vs the 11 m outer wall) to keep ALL bilinear
            // samples inside the floor's extent at exactly zero.
            const float kCastleHalf = 18.0f;
            if (std::abs(wx) < kCastleHalf && std::abs(wz) < kCastleHalf) {
                presence = 0.0f;
            }
            // G: slope mag — finite-diff on real terrain heights, so
            // cliffs/peaks naturally read as steep. Stored normalized
            // [0..1] = raw_slope / 2.0; shader un-normalizes.
            const float kEps = 2.0f;       // metres
            float h_c = eng.sample_terrain_height(wx, wz);
            float h_r = eng.sample_terrain_height(wx + kEps, wz);
            float h_u = eng.sample_terrain_height(wx, wz + kEps);
            // (2026-11-27: the steeper of the forward and backward difference on each axis. Forward only,
            //  the texel at the lip of a cut whose drop lies on its -x / -z side read flat: grass
            //  stood on the lip of the castle lane's shelf and its blades hung down the vertical face
            //  as streaks)
            const float h_l = eng.sample_terrain_height(wx - kEps, wz);
            const float h_d = eng.sample_terrain_height(wx, wz - kEps);
            float dx = (std::max)(std::abs(h_r - h_c), std::abs(h_c - h_l)) / kEps;
            float dz = (std::max)(std::abs(h_u - h_c), std::abs(h_c - h_d)) / kEps;
            float slope_mag = std::sqrt(dx * dx + dz * dz);
            float slope_norm = std::clamp(slope_mag * 0.5f, 0.0f, 1.0f);
            const size_t idx = (static_cast<size_t>(z) * dim + x) * 2;
            data[idx + 0] =
                static_cast<uint8_t>(std::clamp(presence, 0.0f, 1.0f) * 255.0f);
            data[idx + 1] =
                static_cast<uint8_t>(slope_norm * 255.0f);
        }
    }

    // Overlay any persisted user paint on top of the freshly baked
    // presence/slope field. Mirrors the height-load path: bake the
    // procedural baseline first so a missing save file is a no-op,
    // then replace bytes if the file is present.
    // ONLY the presence is the user's (R). The slope (G) is the land's as it is NOW: the saved
    // file carries the slope of the day it was painted, and where the land has changed since
    // (the river's valley, a road's shelf) that left round bare patches in a meadow and grass
    // on faces too steep for it.
    {
        std::vector<uint8_t> slope_now(static_cast<size_t>(dim) * dim);
        for (size_t i = 0; i < slope_now.size(); ++i) slope_now[i] = data[i * 2 + 1];
        load_grass_mask();
        if (eng.grass_mask_data_.size() == slope_now.size() * 2)
            for (size_t i = 0; i < slope_now.size(); ++i) eng.grass_mask_data_[i * 2 + 1] = slope_now[i];
    }
    // Keep the road paving + verge clear of blades.
    clear_grass_mask(eng.castle_road_, eng.grass_mask_data_, dim, kWorldSide);
    // ... and of a highway's line that runs through the home tile (the castle lane).
    if (highway::ready() && !eng.grass_mask_data_.empty()) {
        const float cell = kWorldSide / float(dim);
        for (int li = 0; li < highway::line_count(); ++li) {
            const std::vector<glm::vec3>& P = highway::line_points(li);
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& p : P) if (std::abs(p.x) < 0.5f * kWorldSide + 10.0f && std::abs(p.z) < 0.5f * kWorldSide + 10.0f) { lo = glm::min(lo, glm::vec2(p.x, p.z)); hi = glm::max(hi, glm::vec2(p.x, p.z)); }
            if (hi.x < lo.x) continue;
            // (a cut track: its banks reach as far as the highway field - and no blades on any of its earthwork: highway.h in_track_works)
            const bool cutk = std::abs(highway::line_width(li) - highway::kCutK) < 0.005f;
            const float rm = cutk ? highway::kFieldMaxD * highway::kCutK + 2.0f : 6.0f;
            const int x0 = std::clamp(int((lo.x - rm + 0.5f * kWorldSide) / cell), 0, dim - 1), x1 = std::clamp(int((hi.x + rm + 0.5f * kWorldSide) / cell), 0, dim - 1);
            const int z0 = std::clamp(int((lo.y - rm + 0.5f * kWorldSide) / cell), 0, dim - 1), z1 = std::clamp(int((hi.y + rm + 0.5f * kWorldSide) / cell), 0, dim - 1);
            for (int mz = z0; mz <= z1; ++mz)
                for (int mx = x0; mx <= x1; ++mx) {
                    const float wx = (float(mx) + 0.5f) * cell - 0.5f * kWorldSide, wz = (float(mz) + 0.5f) * cell - 0.5f * kWorldSide;
                    const float d = highway::distance(wx, wz);
                    bool regrown = false;      // (cut_track.h regrown: a thinner cover, not none)
                    if (cutk && highway::in_track_works(wx, wz, 0.0f, &regrown)) {
                        uint8_t& r = eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2];
                        r = regrown ? uint8_t(r * 0.55f) : uint8_t(0);
                        continue;
                    }
                    if (d > road_surface::kVergeMax + 1.0f) continue;
                    // (the verge's outer edge wanders: road_surface.h verge_edge, as the ground shader draws it)
                    const float ve = road_surface::verge_edge(wx, wz);
                    uint8_t& r = eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2];
                    r = uint8_t(float(r) * glm::smoothstep(ve - 0.9f, ve + 0.5f, d));
                }
        }
    }
    // ... nor under the airfield's paving (engine/airfield.h: its runway's western part lies in the
    // home tile; a long tuft stood up through the concrete).
    if (!eng.grass_mask_data_.empty()) {
        const float cell = kWorldSide / float(dim);
        // (the one rule: airfield::grass_free - the paving, 1.2 m round it, the floors; a texel is
        //  read bilinearly, so one within a texel of the rule is cleared too)
        const int z0 = std::max(0, int((airfield::kBox[1] + 0.5f * kWorldSide) / cell)), z1 = std::min(dim - 1, int((airfield::kBox[3] + 0.5f * kWorldSide) / cell) + 1);
        const int x0 = std::max(0, int((airfield::kBox[0] + 0.5f * kWorldSide) / cell)), x1 = std::min(dim - 1, int((airfield::kBox[2] + 0.5f * kWorldSide) / cell) + 1);
        for (int mz = z0; mz <= z1; ++mz)
            for (int mx = x0; mx <= x1; ++mx) {
                const float wx = (float(mx) + 0.5f) * cell - 0.5f * kWorldSide, wz = (float(mz) + 0.5f) * cell - 0.5f * kWorldSide;
                if (airfield::grass_free(wx, wz) || airfield::grass_free(wx - cell, wz) || airfield::grass_free(wx + cell, wz) ||
                    airfield::grass_free(wx, wz - cell) || airfield::grass_free(wx, wz + cell))
                    eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2] = 0;
            }
    }
    // ... nor on what is built on the ground to be walked on (a boardwalk, a deck: the footprints the places
    // declared, engine/ground_cover.h). Each strip's own texels; one within a texel of it too (the mask is read bilinearly).
    if (!eng.grass_mask_data_.empty() && cover::home().size() > 0) {
        const float cell = kWorldSide / float(dim), half = 0.5f * kWorldSide;
        std::vector<cover::Strip> decks;
        cover::home().gather(glm::vec2(-half), glm::vec2(half), decks);
        for (const cover::Strip& st : decks) {
            const glm::vec4 b = cover::box(st, cover::kMargin + cell);
            for (int mz = std::max(0, int((b.y + half) / cell)); mz <= std::min(dim - 1, int((b.w + half) / cell)); ++mz)
                for (int mx = std::max(0, int((b.x + half) / cell)); mx <= std::min(dim - 1, int((b.z + half) / cell)); ++mx)
                    if (cover::on(st, (float(mx) + 0.5f) * cell - half, (float(mz) + 0.5f) * cell - half, cover::kMargin + cell))
                        eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2] = 0;
        }
    }
    // ... nor on the castle lane's car park (terrain.h kCastlePark).
    if (!eng.grass_mask_data_.empty()) {
        const float cell = kWorldSide / float(dim);
        for (int mz = std::max(0, int((kCastlePark[1] - 2.0f + 0.5f * kWorldSide) / cell)); mz <= std::min(dim - 1, int((kCastlePark[3] + 2.0f + 0.5f * kWorldSide) / cell)); ++mz)
            for (int mx = std::max(0, int((kCastlePark[0] - 2.0f + 0.5f * kWorldSide) / cell)); mx <= std::min(dim - 1, int((kCastlePark[2] + 4.5f + 0.5f * kWorldSide) / cell)); ++mx)
                eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2] = 0;
    }
    // ... nor in the stream's water (engine/water_course.h).
    if (!eng.grass_mask_data_.empty()) {
        static const bool kNoStonyBanks = std::getenv("VIBE_NO_STONY_BANKS") != nullptr;
        const wc::Course& st = wc::stream(eng.rt_.water_level);
        const float cell = kWorldSide / float(dim);
        // (over the boxes' union, each texel once: the boxes overlap, and a texel in three of them
        //  had its grass thinned three times - world.cpp's carve had the same fault)
        glm::vec4 U(1e9f, 1e9f, -1e9f, -1e9f);
        for (const glm::vec4& B : st.box) U = glm::vec4(std::min(U.x, B.x), std::min(U.y, B.y), std::max(U.z, B.z), std::max(U.w, B.w));
        if (!st.box.empty()) {
            const glm::vec4& B = U;
            const int x0 = std::clamp(int((B.x + 0.5f * kWorldSide) / cell), 0, dim - 1), x1 = std::clamp(int((B.z + 0.5f * kWorldSide) / cell), 0, dim - 1);
            const int z0 = std::clamp(int((B.y + 0.5f * kWorldSide) / cell), 0, dim - 1), z1 = std::clamp(int((B.w + 0.5f * kWorldSide) / cell), 0, dim - 1);
            for (int mz = z0; mz <= z1; ++mz)
                for (int mx = x0; mx <= x1; ++mx) {
                    const glm::vec2 wq((float(mx) + 0.5f) * cell - 0.5f * kWorldSide, (float(mz) + 0.5f) * cell - 0.5f * kWorldSide);
                    bool in = false;
                    for (const glm::vec4& S : st.box)
                        if (wq.x >= S.x && wq.x <= S.z && wq.y >= S.y && wq.y <= S.w) { in = true; break; }
                    if (!in) continue;
                    const float d = wc::stream_distance(wq, eng.rt_.water_level);
                    if (d > 7.0f) continue;
                    uint8_t& r = eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2];
                    float keep = glm::smoothstep(0.0f, 1.5f, d);
                    // THE STONY STREAM BANKS (2026-12-14; engine/river_bank.h): no lawn green on the band of bare stone - the
                    // ground there is the bank strip's gravel (terrain_rm_main_light.glsl), as the placement clears its blades
                    if (!kNoStonyBanks) {
                        const wc::At A = wc::at(st, wq);
                        if (A.on) {
                            const float h = world_ground_height(wq.x, wq.y, eng.rt_.water_level, 6);
                            const float hx = world_ground_height(wq.x + 1.0f, wq.y, eng.rt_.water_level, 6), hz = world_ground_height(wq.x, wq.y + 1.0f, eng.rt_.water_level, 6);
                            const float ny = 1.0f / std::sqrt(1.0f + (hx - h) * (hx - h) + (hz - h) * (hz - h));
                            const wc::At A1 = wc::at(st, wq - 5.0f * A.fdir), A2 = wc::at(st, wq + 5.0f * A.fdir);
                            const float turn = (A1.fdir.x * A2.fdir.y - A1.fdir.y * A2.fdir.x) / 10.0f;
                            const float inner = std::clamp(turn * rbank::kBendR * (A.lat >= 0.0f ? 1.0f : -1.0f), -1.0f, 1.0f);
                            const float e = A.dist - (A.half_w + A.depth / rbank::kBankRise);
                            const float n = 0.6f * scarpet::noise(wq.x, wq.y, 0.35f, 31.0f, 7.0f) + 0.4f * scarpet::noise(wq.x, wq.y, 1.3f, 3.0f, 61.0f);
                            const float sb = rbank::stony(e, h - A.surf, A.half_w, inner, rbank::speed_of(A.drop > 0.01f ? A.slope : A.sslope), ny, n);
                            keep *= 1.0f - std::min(1.25f * sb, 1.0f);
                        }
                    }
                    r = uint8_t(float(r) * keep);
                }
        }
    }
    // ... and NONE in the white sandstone country (rock_sandstone.h sand_ground; the ground there is
    // sandy cream - getMaterial): 2026-12-01, the owner: "no grass at all on the sand-coloured
    // terrain", its soft edge too - gone from where the sand's tint begins (sw 0.04).
    if (!eng.grass_mask_data_.empty() && !std::getenv("VIBE_NO_SANDSTONE_GROUND")) {
        const float cell = kWorldSide / float(dim);
        for (int mz = 0; mz < dim; ++mz) {
            const float wz = (float(mz) + 0.5f) * cell - 0.5f * kWorldSide;
            if (wz < 90.0f || wz > 750.0f) continue;                // (sand_ground's reach)
            for (int mx = 0; mx < dim; ++mx) {
                const float wx = (float(mx) + 0.5f) * cell - 0.5f * kWorldSide;
                if (wx < -790.0f || wx > -130.0f) continue;
                const float sw = rockf::sand_ground(wx, wz);
                if (sw <= 0.0f) continue;
                uint8_t& r = eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2];
                r = uint8_t(float(r) * (1.0f - glm::smoothstep(0.0f, 0.04f, sw)));
            }
        }
    }
    // VIBE_DUMP_GRASS=<x>,<z>: the grass mask's presence round that place, 3 m apart (0..255), to the log.
    if (const char* dg = std::getenv("VIBE_DUMP_GRASS"); dg && !eng.grass_mask_data_.empty()) {
        float gx = 0.0f, gz = 0.0f;
        std::sscanf(dg, "%f,%f", &gx, &gz);
        const float cell = kWorldSide / float(dim);
        for (int j = -5; j <= 5; ++j) {
            std::string row;
            for (int i = -5; i <= 5; ++i) {
                const int mx = std::clamp(int((gx + float(i) * 3.0f + 0.5f * kWorldSide) / cell), 0, dim - 1), mz = std::clamp(int((gz + float(j) * 3.0f + 0.5f * kWorldSide) / cell), 0, dim - 1);
                char b[16]; std::snprintf(b, sizeof(b), "%4d", int(eng.grass_mask_data_[(size_t(mz) * dim + mx) * 2 + 1]));
                row += b;
            }
            log::infof("[grass] z %+3d m:%s", j * 3, row.c_str());
        }
    }
    // No lawn under the chapel (the blades would stand up through its floor).
    if (eng.church_placed_) {
        const float cell = kWorldSide / float(dim);
        for (int mz = 0; mz < dim; ++mz) {
            const float wz = (float(mz) + 0.5f) * cell - 0.5f * kWorldSide;
            if (std::abs(wz - eng.church_pos_.z) > 4.2f) continue;
            for (int mx = 0; mx < dim; ++mx) {
                const float wx = (float(mx) + 0.5f) * cell - 0.5f * kWorldSide;
                if (wx < eng.church_pos_.x - 6.6f || wx > eng.church_pos_.x + 8.4f) continue;
                eng.grass_mask_data_[(size_t(mz) * size_t(dim) + size_t(mx)) * 2] = 0;
            }
        }
        // The graveyard beside it is kept: short, thin turf so the stones show.
        for (int mz = 0; mz < dim; ++mz) {
            const float wz = (float(mz) + 0.5f) * cell - 0.5f * kWorldSide;
            if (wz < eng.church_pos_.z + 4.6f || wz > eng.church_pos_.z + 15.5f) continue;
            for (int mx = 0; mx < dim; ++mx) {
                const float wx = (float(mx) + 0.5f) * cell - 0.5f * kWorldSide;
                if (wx < eng.church_pos_.x - 7.5f || wx > eng.church_pos_.x + 8.5f) continue;
                uint8_t& g = eng.grass_mask_data_[(size_t(mz) * size_t(dim) + size_t(mx)) * 2];
                g = static_cast<uint8_t>(float(g) * 0.22f);
            }
        }
    }

    // No lawn under or through the stone bridge (its ends lie at ground level: the blades
    // stood up through the deck there).
    if (eng.bridge_placed_) {
        const float cell = kWorldSide / float(dim);
        const glm::vec2 a(eng.bridge_a_.x, eng.bridge_a_.z), b(eng.bridge_b_.x, eng.bridge_b_.z);
        const float L = glm::length(b - a);
        const glm::vec2 d = (b - a) / std::max(L, 1e-3f), n(-d.y, d.x);
        const int x0 = std::max(0, int((std::min(a.x, b.x) - 8.0f + 0.5f * kWorldSide) / cell));
        const int x1 = std::min(dim - 1, int((std::max(a.x, b.x) + 8.0f + 0.5f * kWorldSide) / cell));
        const int z0 = std::max(0, int((std::min(a.y, b.y) - 8.0f + 0.5f * kWorldSide) / cell));
        const int z1 = std::min(dim - 1, int((std::max(a.y, b.y) + 8.0f + 0.5f * kWorldSide) / cell));
        for (int mz = z0; mz <= z1; ++mz)
            for (int mx = x0; mx <= x1; ++mx) {
                const glm::vec2 p((float(mx) + 0.5f) * cell - 0.5f * kWorldSide, (float(mz) + 0.5f) * cell - 0.5f * kWorldSide);
                const float s = glm::dot(p - a, d), u = glm::dot(p - a, n);
                if (s > -4.0f && s < L + 4.0f && std::abs(u) < 5.0f)
                    eng.grass_mask_data_[(size_t(mz) * size_t(dim) + size_t(mx)) * 2] = 0;
            }
    }

    // (nor on the castle's stone staircase, to its walls' outer face)
    if (const stone_stairs::Run& st = eng.sys<SitesSys>().stairs_; !st.empty()) {
        const float cell = kWorldSide / float(dim);
        const auto at = [&](float v) { return std::clamp(int((v + 0.5f * kWorldSide) / cell), 0, dim - 1); };
        for (int mz = at(st.z0); mz <= at(st.z1); ++mz)
            for (int mx = at(st.x0); mx <= at(st.x1); ++mx)
                if (stone_stairs::distance(st, (float(mx) + 0.5f) * cell - 0.5f * kWorldSide, (float(mz) + 0.5f) * cell - 0.5f * kWorldSide) < 0.1f)
                    eng.grass_mask_data_[(size_t(mz) * size_t(dim) + size_t(mx)) * 2] = 0;
    }

    eng.sys<PlantsSys>().veg_cut_grass_rings();      // (bare soil round the trees' feet, when the trees are placed already - vegetation.cpp)

    // Upload as a sampled RG8 image.
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8_UNORM;
    ici.extent = { static_cast<uint32_t>(dim),
                   static_cast<uint32_t>(dim), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci,
                             &eng.grass_mask_.image, &eng.grass_mask_.alloc, nullptr),
             "grass mask image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.grass_mask_.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8G8_UNORM;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.grass_mask_.view),
             "grass mask view");

    // Stage + copy + transition.
    const VkDeviceSize bytes = data.size();
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    VkBufferCreateInfo bci{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr, .flags = 0, .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0, .pQueueFamilyIndices = nullptr,
    };
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &stage_alloc, nullptr);
    VmaAllocationInfo ai{};
    vmaGetAllocationInfo(eng.allocator_, stage_alloc, &ai);
    std::memcpy(ai.pMappedData, data.data(), bytes);
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.grass_mask_.image,
                                  VK_IMAGE_LAYOUT_UNDEFINED,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = { static_cast<uint32_t>(dim),
                                static_cast<uint32_t>(dim), 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.grass_mask_.image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                1, &region);
        vkinit::transition_image(cb, eng.grass_mask_.image,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);
    log::infof("grass mask baked: %dx%d RG8 (%.1f KB)", dim, dim,
               static_cast<double>(bytes) / 1024.0);
}

void TerrainDataSys::destroy_grass_mask_texture() {
    if (eng.grass_mask_.view)  vkDestroyImageView(eng.device_, eng.grass_mask_.view, nullptr);
    if (eng.grass_mask_.image) vmaDestroyImage(eng.allocator_, eng.grass_mask_.image, eng.grass_mask_.alloc);
    eng.grass_mask_ = {};
}

// Bake the 3-octave fog wisp pattern into a 256² R8 texture so the
// terrain raymarch's volumetric fog density + godray probe can sample
// it once instead of running 3× noise2 per tap. World-space q is
// rescaled to UV by 1/16 so the texture tiles every 16 q-units (в‰€800 m
// of world); the texture sampler uses REPEAT addressing so time
// scrolling and large camera moves stay seamless. Wave-pattern doesn't
// need to bit-match the GLSL noise2 — it just needs to look "wispy".
void TerrainDataSys::init_fog_wisp_texture() {
    const int dim = kFogWispDim;
    std::vector<uint8_t> data(static_cast<size_t>(dim) * dim);
    // 16 q-units of pattern fit in the texture; CLAMP/REPEAT works
    // because the FBM is statistically self-similar across periods.
    const float kPeriod = 16.0f;
    for (int y = 0; y < dim; ++y) {
        for (int x = 0; x < dim; ++x) {
            float qx = (static_cast<float>(x) / dim) * kPeriod;
            float qy = (static_cast<float>(y) / dim) * kPeriod;
            // Same weights + scales as the shader's runtime expression:
            //   w = 0.55 noise2(q) + 0.30 noise2(q*2.13) + 0.15 noise2(q*4.27)
            float w = 0.55f * fbm_noise2(qx,         qy)
                    + 0.30f * fbm_noise2(qx * 2.13f, qy * 2.13f)
                    + 0.15f * fbm_noise2(qx * 4.27f, qy * 4.27f);
            w = std::clamp(w, 0.0f, 1.0f);
            data[static_cast<size_t>(y) * dim + x] =
                static_cast<uint8_t>(w * 255.0f);
        }
    }

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8_UNORM;
    ici.extent = { static_cast<uint32_t>(dim), static_cast<uint32_t>(dim), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci,
                             &eng.fog_->wisp.image, &eng.fog_->wisp.alloc, nullptr),
             "fog wisp image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.fog_->wisp.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8_UNORM;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.fog_->wisp.view),
             "fog wisp view");

    // Stage + copy + transition.
    const VkDeviceSize bytes = data.size();
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    VkBufferCreateInfo bci{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr, .flags = 0, .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0, .pQueueFamilyIndices = nullptr,
    };
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &stage_alloc, nullptr);
    VmaAllocationInfo ai{};
    vmaGetAllocationInfo(eng.allocator_, stage_alloc, &ai);
    std::memcpy(ai.pMappedData, data.data(), bytes);
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, eng.fog_->wisp.image,
                                  VK_IMAGE_LAYOUT_UNDEFINED,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = { static_cast<uint32_t>(dim),
                                static_cast<uint32_t>(dim), 1 };
        vkCmdCopyBufferToImage(cb, stage, eng.fog_->wisp.image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                1, &region);
        vkinit::transition_image(cb, eng.fog_->wisp.image,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);
    log::infof("fog wisp baked: %dx%d R8 (%.1f KB)", dim, dim,
               static_cast<double>(bytes) / 1024.0);
}

void TerrainDataSys::destroy_fog_wisp_texture() {
    if (eng.fog_->wisp.view)  vkDestroyImageView(eng.device_, eng.fog_->wisp.view, nullptr);
    if (eng.fog_->wisp.image) vmaDestroyImage(eng.allocator_, eng.fog_->wisp.image, eng.fog_->wisp.alloc);
    eng.fog_->wisp = {};
}


} // namespace vibe
