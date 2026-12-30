// regions.cpp - stored ground anywhere on the planet: the regions' height tiles, streamed round
// the camera (docs/ARCHITECTURE.md "Regions"; engine/region_tile.h is the reference for the
// tiles themselves, engine/sector.h for their addresses).
//
//   init_regions()              the array texture (a layer a slot), the table the shaders read
//   regions_update()            once a frame: which tiles the index files list within reach,
//                               one file read at a time on a worker, slots freed out of reach,
//                               the loaded set published (CPU: region::set_active; GPU: the table)
//   regions_stage_table()       the table -> the GPU, with the frame's uploads (never written in place)
//   record_region_uploads()     a read (or edited) tile -> its layer, one a frame
//   regions_ground_changed()    tells what stands on the ground that a tile came, went or changed
//   regions_brush* / _menu      the terrain brush on region tiles; new tile; the test shapes
//
// Hooks: VIBE_LOG_REGIONS=1, VIBE_NO_REGIONS=1, VIBE_REGION_DIR=<folder> (instead of
// cache/regions), VIBE_REGION_TEST=<mesa|crater>,<east m>,<south m>[,<radius>,<height>],
// VIBE_REGION_NEW=1.

#include "engine/range.h"
#include "engine/green_land.h"
#include "engine/resource.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/physics_world.h"
#include "engine/jobs.h"
#include "engine/vk_engine/state/regions.h"
#include "engine/vk_engine/state/terrain_patches.h"
#include "engine/globe.h"
#include "engine/region_tile.h"
#include "engine/volcano.h"
#include "engine/bruna_relief.h"
#include "engine/bruna_flows.h"
#include "engine/sector.h"
#include "engine/terrain.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <array>
#include <unordered_map>
#include <algorithm>
#include <chrono>
#include <cmath>
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/rock_formations.h"     // (rockf::cliff_ground_changed)
#include <cstring>
#include <filesystem>
#include <string>

namespace vibe {

namespace {
constexpr int kN = region::kTileN;
constexpr VkDeviceSize kTileBytes = VkDeviceSize(kN) * kN * 2;

void layer_barrier(VkCommandBuffer cmd, VkImage image, uint32_t layer, uint32_t count, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, layer, count };
    const bool to_dst = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcAccessMask = from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : to_dst ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = to_dst ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    const VkPipelineStageFlags sh = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    vkCmdPipelineBarrier(cmd, from == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : to_dst ? sh : VK_PIPELINE_STAGE_TRANSFER_BIT,
                         to_dst ? VK_PIPELINE_STAGE_TRANSFER_BIT : sh, 0, 0, nullptr, 0, nullptr, 1, &b);
}

double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}  // namespace

void TerrainDataSys::init_regions() {
    RegionState& S = *eng.rg_;
    S.off = std::getenv("VIBE_NO_REGIONS") != nullptr;
    S.log = std::getenv("VIBE_LOG_REGIONS") != nullptr;
    S.store.local_dir = res::where("asset:regions");      // (the ground shaped by hand round home is the level's)
    if (const char* d = std::getenv("VIBE_REGION_DIR")) S.store.cache_dir = d;
    {   // (2026-12-04: the crater list of earlier sessions is no more - a fresh start has no craters)
        std::error_code ec;
        if (std::filesystem::remove(S.store.cache_dir + "/craters.txt", ec)) log::infof("[regions] %s/craters.txt of an earlier version removed: craters are the session's now", S.store.cache_dir.c_str());
        // (... and the holes those versions stamped into the cached tiles: the cache moved aside once - region_tile.h upgrade_cache)
        if (S.store.upgrade_cache()) log::infof("[regions] %s of an earlier version moved to %s.before_v%d: it held craters of old sessions", S.store.cache_dir.c_str(), S.store.cache_dir.c_str(), region::Store::kCacheVersion);
    }

    // The tiles: 16-bit signed, a layer a slot. (Made even when the system is off: the terrain
    // shaders' bindings must be valid.)
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R16_SNORM;
    ici.extent = { uint32_t(kN), uint32_t(kN), 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = uint32_t(region::kSlots);
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &S.image, &S.alloc, nullptr), "region tiles image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = S.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vci.format = VK_FORMAT_R16_SNORM;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, uint32_t(region::kSlots) };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &S.view), "region tiles view");
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;        // (read with texelFetch: region_tiles.glsl)
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &S.sampler), "region tiles sampler");
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        layer_barrier(cb, S.image, 0, uint32_t(region::kSlots), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });

    // The table (region::GpuTable): written by the CPU when the loaded set changes.
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = sizeof(region::GpuTable);
    bci.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;     // (a copy's target: regions_stage_table)
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &bac, &S.ubo, &S.ubo_alloc, &info), "region table buffer");
    S.ubo_map = info.pMappedData;
    region::GpuTable empty;
    region::fill_gpu(region::ActiveSet{}, empty);
    std::memcpy(S.ubo_map, &empty, sizeof(empty));
    vmaFlushAllocation(eng.allocator_, S.ubo_alloc, 0, VK_WHOLE_SIZE);

    VkDescriptorBufferInfo bi{ S.ubo, 0, sizeof(region::GpuTable) };
    VkDescriptorImageInfo ii{ S.sampler, S.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w[2]{};
    w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w[0].dstSet = eng.scene_desc_set_; w[0].dstBinding = 49; w[0].descriptorCount = 1;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    w[0].pBufferInfo = &bi;
    w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w[1].dstSet = eng.scene_desc_set_; w[1].dstBinding = 50; w[1].descriptorCount = 1;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[1].pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 2, w, 0, nullptr);

    const auto land = volcano::relief::field_for_upload();
    const uint8_t empty_texel[] = {0,0,255,0};
    if (land.empty() && !res::no_level()) log::warnf("[terrain] bruna.vgeo missing or damaged; using original ground");
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.maxLod = 12;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &S.volcano_sampler), "volcano terrain sampler");
    auto upload = [&](Texture2D& tex, uint32_t slot, int width, int height, const std::vector<uint8_t>& pixels, const char* name) {
        if (pixels.empty()) width=height=1;
        tex = upload_texture_from_pixels(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
            pixels.empty() ? empty_texel : pixels.data(), width,height,VK_FORMAT_R8G8B8A8_UNORM, name, false);
        VkDescriptorImageInfo image{S.volcano_sampler,tex.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        auto write = w[1];
        write.dstBinding = slot;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(eng.device_,1,&write,0,nullptr);
    };
    upload(S.volcano_field,81,volcano::side,volcano::relief::brunaRows,land,"Bruna height, road and relief");
    {   // THE LONG RANGE (engine/range.h, shaders/range.glsl): the height in two bytes, R the high one
        const auto& f = range::field();
        if (f.empty() && !res::no_level()) log::warnf("[terrain] range.vgeo missing or damaged: no mountains behind the volcano");
        std::vector<uint8_t> px(std::max<size_t>(f.size(), 1) * 4, 0);
        for (size_t i = 0; i < f.size(); ++i) { px[4 * i] = uint8_t(f[i] >> 8); px[4 * i + 1] = uint8_t(f[i]); }
        VkSamplerCreateInfo ri = si;
        ri.addressModeU = ri.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk_check(vkCreateSampler(eng.device_, &ri, nullptr, &S.range_sampler), "range sampler");
        S.range_field = upload_texture_from_pixels(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
            px.data(), f.empty() ? 1 : range::width, f.empty() ? 1 : range::depth,
            VK_FORMAT_R8G8B8A8_UNORM, "Long range height", false);
        VkDescriptorImageInfo image{ S.range_sampler, S.range_field.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        auto write = w[1];
        write.dstBinding = 83;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(eng.device_, 1, &write, 0, nullptr);
    }
    upload(S.volcano_crust,82,volcano::tile,volcano::tile,volcano::cold::crust_for_upload(),"Basalt clinker");
    log::infof("[regions] height tiles: %d slots of %d x %d (%.1f MB), folders %s, %s%s", region::kSlots, kN, kN,
               double(kTileBytes) * region::kSlots / (1024.0 * 1024.0), S.store.local_dir.c_str(), S.store.cache_dir.c_str(), S.off ? " - OFF" : "");
}

static void crater_job_wait();
void TerrainDataSys::destroy_regions() {
    crater_job_wait();                  // (a crater still being written)
    if (!eng.rg_) return;
    RegionState& S = *eng.rg_;
    if (S.job_active && S.job.valid()) S.job.wait();
    S.job_active = false;
    region::set_active(nullptr);
    for (uint32_t i = 0; i < kFrameOverlap; ++i)
        if (S.stage[i]) { vmaDestroyBuffer(eng.allocator_, S.stage[i], S.stage_alloc[i]); S.stage[i] = VK_NULL_HANDLE; }
    if (S.ubo) vmaDestroyBuffer(eng.allocator_, S.ubo, S.ubo_alloc);
    destroy_texture_2d(eng.device_,eng.allocator_,S.volcano_field);
    destroy_texture_2d(eng.device_,eng.allocator_,S.volcano_crust);
    destroy_texture_2d(eng.device_,eng.allocator_,S.range_field);
    if (S.range_sampler) vkDestroySampler(eng.device_, S.range_sampler, nullptr);
    S.range_sampler = VK_NULL_HANDLE;
    if (S.volcano_sampler) vkDestroySampler(eng.device_, S.volcano_sampler, nullptr);
    S.volcano_sampler = VK_NULL_HANDLE;
    if (S.sampler) vkDestroySampler(eng.device_, S.sampler, nullptr);
    if (S.view) vkDestroyImageView(eng.device_, S.view, nullptr);
    if (S.image) vmaDestroyImage(eng.allocator_, S.image, S.alloc);
    S.ubo = VK_NULL_HANDLE; S.sampler = VK_NULL_HANDLE; S.view = VK_NULL_HANDLE; S.image = VK_NULL_HANDLE;
    S.ubo_map = nullptr;
}

// The table the shaders read (scene binding 49), when the loaded set changed: through the frame's upload
// ring, as the scene block goes (frame_upload.cpp) - the copy runs on the GPU after the frame before this
// one has finished reading. Called in draw() while the ring is open, before flush_frame_uploads.
void TerrainDataSys::regions_stage_table() {
    if (!eng.rg_ || !eng.rg_->ubo || !eng.rg_->table_dirty) return;
    RegionState& S = *eng.rg_;
    eng.upload(S.ubo, 0, &S.table, sizeof(S.table), S.ubo_map);
    vmaFlushAllocation(eng.allocator_, S.ubo_alloc, 0, VK_WHOLE_SIZE);      // (for the direct write of a ring that is not open; nothing to do otherwise)
    S.table_dirty = false;
}

// A read or edited tile goes into its layer: one a frame (526 KB), with the frame's other uploads.
void TerrainDataSys::record_region_uploads(VkCommandBuffer cmd, uint32_t fslot) {
    if (!eng.rg_ || !eng.rg_->image) return;
    RegionState& S = *eng.rg_;
    int s = -1;
    for (int k = 0; k < region::kSlots && s < 0; ++k)
        if (S.slot[k].tile && (S.slot[k].state == RegionState::kLoaded || (S.slot[k].state == RegionState::kActive && S.slot[k].dirty))) s = k;
    if (s < 0) return;
    fslot %= kFrameOverlap;
    if (!S.stage[fslot]) {
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = kTileBytes;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &S.stage[fslot], &S.stage_alloc[fslot], &ai) != VK_SUCCESS) return;
        S.stage_map[fslot] = ai.pMappedData;
    }
    RegionState::Slot& sl = S.slot[s];
    std::memcpy(S.stage_map[fslot], sl.tile->h.data(), size_t(kTileBytes));
    vmaFlushAllocation(eng.allocator_, S.stage_alloc[fslot], 0, VK_WHOLE_SIZE);
    layer_barrier(cmd, S.image, uint32_t(s), 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(s), 1 };
    reg.imageExtent = { uint32_t(kN), uint32_t(kN), 1 };
    vkCmdCopyBufferToImage(cmd, S.stage[fslot], S.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    layer_barrier(cmd, S.image, uint32_t(s), 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    sl.dirty = false;
    if (sl.state == RegionState::kLoaded) {
        // (part of the loaded set once no frame in flight can read the layer half-written)
        sl.state = RegionState::kUploaded;
        sl.ready_frame = eng.frame_number_ + kFrameOverlap;
        S.ev_upload = eng.frame_number_;
    }
}

// ---- Craters anywhere (state/regions.h region_crater_request) ----
namespace {
struct CraterReq { glm::dvec3 G; double radius, depth; };
std::vector<CraterReq> g_crater_wait;           // asked for, not yet begun
struct CraterJob {
    jobs::Group job;
    bool busy = false;
    int  count = 0;
    std::vector<region::Tile> made;             // the tiles as written (the job's, until it is done)
    double ms = 0.0;
};
CraterJob g_crater_job;
}  // namespace
static void crater_job_wait() { jobs::wait(g_crater_job.job); }

static uint32_t g_ground_rev = 0;
uint32_t region_ground_rev() { return g_ground_rev; }

void region_crater_request(const glm::dvec3& G, double bowl_radius, double depth) {
    if (g_crater_wait.size() < 64) g_crater_wait.push_back({ G, bowl_radius, depth });
}

void TerrainDataSys::regions_update() {
    if (!eng.rg_ || eng.rg_->off || !eng.rg_->image) return;
    RegionState& S = *eng.rg_;
    const auto t0 = std::chrono::steady_clock::now();
    // (wall-clock time from this call to the next: the test hooks run the game on a fixed step)
    S.dt_ring[eng.frame_number_ % 16] = float(ms_since(S.last_call) * 0.001);
    S.last_call = t0;
    if (S.log && S.ev_active != ~0ull && S.ev_active >= 5 && eng.frame_number_ == S.ev_active + 4) {
        // (the frame time stored at frame f is that of frame f - 1)
        std::string line;
        for (uint64_t f = S.ev_active - 5; f <= S.ev_active + 3; ++f) {
            char b[48];
            std::snprintf(b, sizeof(b), " %.2f%s", double(S.dt_ring[(f + 1) % 16]) * 1000.0, f == S.ev_upload ? "(upload)" : f == S.ev_active ? "(joins the set)" : "");
            line += b;
        }
        log::infof("[regions] frame times round it, ms:%s", line.c_str());
        S.ev_active = ~0ull;
    }
    const double now = glfwGetTime();
    const globe::Chart& chart = globe::current();
    const uint32_t serial = globe::chart_serial();
    const glm::vec3 eye = eng.player_.eye_position();
    const glm::dvec3 G = globe::to_planet(chart, double(eye.x), double(eye.z));
    const auto dist_to = [&](const glm::dvec3& c, double r) { return std::max(0.0, globe::ground_distance(G, c) - r); };
    // (levels of detail: a tile's distance as a share of its level's reach - what is compared
    //  when a slot is wanted, so a coarse copy 5 km off does not give way to a fine tile 2 km off)
    const auto lvl = [](sector::Id id) { return std::max(0, region::level_index(id.level())); };
    const auto rank_of = [&](sector::Id id, double d) { return d / region::kLoadM[lvl(id)]; };

    if (!S.started) {
        S.started = true;
        // VIBE_REGION_TEST=<mesa|crater>,<east m>,<south m>[,<radius>,<height>]: a test shape at
        // that place (home coordinates), written by code - unless stored ground is there already.
        if (const char* e = std::getenv("VIBE_REGION_TEST")) {
            char kind[16] = {};
            double east = 0.0, south = 0.0, radius = 120.0, height = 18.0;
            if (std::sscanf(e, "%15[a-z],%lf,%lf,%lf,%lf", kind, &east, &south, &radius, &height) >= 3) {
                const glm::dvec3 Gs = globe::to_planet(globe::Chart{}, east, south);
                std::vector<sector::Id> reach;
                sector::cover(Gs, radius, region::kTileLevel, reach);
                bool there = false;
                for (sector::Id id : reach) there = there || S.store.has_tile(id);
                if (there) log::infof("[regions] test shape: stored ground is there already (%s) - left as it is", S.store.cache_dir.c_str());
                else {
                    const auto ts = std::chrono::steady_clock::now();
                    const auto ids = region::stamp(S.store, Gs, std::string(kind) == "crater" ? region::Shape::Crater : region::Shape::Mesa, radius, height);
                    std::string names;
                    for (sector::Id id : ids) names += " " + sector::name(id);
                    log::infof("[regions] test shape: a %s of %.0f m, %.0f m high at %.0f m east, %.0f m south of home -> %zu tiles (%s) in %.0f ms", kind, radius, height, east, south,
                               ids.size(), names.c_str(), ms_since(ts));
                }
            }
        }
        if (std::getenv("VIBE_REGION_NEW")) regions_new_tile_here();
    }

    // VIBE_TEST_CRATER=<frame>,<x>,<z>[,<size>]: a bomb's hole at that place of the chart at that frame (tests).
    if (static const char* tc = std::getenv("VIBE_TEST_CRATER"); tc) {
        int fr = 0; float cx = 0.0f, cz = 0.0f, size = 1.0f;
        if (std::sscanf(tc, "%d,%f,%f,%f", &fr, &cx, &cz, &size) >= 3 && eng.frame_number_ == uint64_t(fr))
            eng.sys<GroundSys>().make_crater(glm::vec3(cx, world_ground_height(cx, cz, eng.rt_.water_level, 9), cz), size);
    }
    bool changed = false;
    const auto free_slot = [&](int s, const char* why) {
        RegionState::Slot& sl = S.slot[s];
        if (sl.unsaved && sl.tile) S.store.save_tile(*sl.tile);
        if (S.log) log::infof("[regions] slot %d freed: tile %s (%s)", s, sector::name(sl.tile->id).c_str(), why);
        if (sl.state == RegionState::kActive) { changed = true; S.changed.push_back(sl.tile->id); }
        sl = RegionState::Slot{};
    };

    // 1. A file the worker has read.
    if (S.job_active && S.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        RegionState::Read rd = S.job.get();
        S.job_active = false;
        if (rd.old) {
            // READ AGAIN: it takes the loaded one's place in its slot, no moment without it, and only what differs is told. (Until then it
            // was put out and read anew: every place that came had the ground of its neighbours within 28 km leave and come back.)
            for (int k = 0; k < region::kSlots; ++k) {
                RegionState::Slot& sl = S.slot[k];
                if (sl.tile != rd.old || sl.unsaved) continue;
                if (!rd.tile) { free_slot(k, "a place's own ground left"); break; }
                if (rd.diff.empty() && sl.tile->joined == rd.tile->joined) break;
                sl.tile = rd.tile; sl.edit.clear(); sl.dirty = true;
                if (sl.state == RegionState::kActive) { changed = true; S.changed.push_back(sl.tile->id); S.diff[sl.tile->id.v] = rd.diff; }
                if (S.log) log::infof("[regions] tile %s read again in %.2f ms (worker), slot %d", sector::name(sl.tile->id).c_str(), rd.ms, k);
                break;
            }
        } else if (!rd.tile) {
            // Listed, and not there (or damaged): asked for once, looked for again every 3 s.
            S.missing[S.job_id.v] = now + 3.0;
            if (S.asked.insert(S.job_id.v).second) {
                if (S.store.request) S.store.request(region::Store::tile_file(S.job_id));
                log::warnf("[regions] tile %s is listed and its file is not there - %s", sector::name(S.job_id).c_str(),
                           S.store.request ? "requested" : "nothing to fetch it with: the land stays the formula's");
            }
        } else {
            const glm::dvec3 c = sector::centre(rd.tile->id);
            const double r = sector::radius_m(rd.tile->id), d = dist_to(c, r);
            int s = -1;
            for (int k = 0; k < region::kSlots && s < 0; ++k) if (S.slot[k].state == RegionState::kEmpty) s = k;
            if (s < 0) {
                // No slot: the farthest loaded tile makes room, if it is farther than this one.
                int far_s = -1; double far_d = d, far_rank = rank_of(rd.tile->id, d);
                for (int k = 0; k < region::kSlots; ++k) {
                    const double dk = dist_to(S.slot[k].c, S.slot[k].r), rk = rank_of(S.slot[k].tile->id, dk);
                    if (rk > far_rank) { far_rank = rk; far_d = dk; far_s = k; }
                }
                if (far_s >= 0) {
                    log::infof("[regions] budget: all %d slots in use - tile %s (%.0f m) is put out for %s (%.0f m)", region::kSlots,
                               sector::name(S.slot[far_s].tile->id).c_str(), far_d, sector::name(rd.tile->id).c_str(), d);
                    free_slot(far_s, "the budget");
                    s = far_s;
                }
            }
            if (s >= 0) {
                RegionState::Slot& sl = S.slot[s];
                sl.tile = rd.tile; sl.state = RegionState::kLoaded; sl.c = c; sl.r = r;
                if (S.log) log::infof("[regions] tile %s read in %.2f ms (worker) -> slot %d, %.0f m away", sector::name(rd.tile->id).c_str(), rd.ms, s, d);
            }
        }
    }
    // 1b. Craters (region_crater_request): the tiles a finished job wrote take the place of the
    //     loaded ones - no moment without them - and the others are found by the scan below.
    if (g_crater_job.busy && !g_crater_job.job.busy()) {
        g_crater_job.busy = false;
        int swapped = 0;
        for (region::Tile& t : g_crater_job.made) {
            for (int k = 0; k < region::kSlots; ++k) {
                RegionState::Slot& sl = S.slot[k];
                if (!sl.tile || sl.tile->id != t.id) continue;
                sl.tile = std::make_shared<region::Tile>(std::move(t));
                sl.edit.clear();
                sl.unsaved = false;
                sl.dirty = true;                             // (its layer is copied again: record_region_uploads)
                if (sl.state == RegionState::kActive) { changed = true; S.changed.push_back(sl.tile->id); }
                ++swapped;
                break;
            }
        }
        for (auto& kv : S.index) kv.second.next_look = 0.0;
        S.next_scan = 0.0;
        g_ground_rev += 1;
        log::infof("[regions] %d crater(s) written into %zu tile(s) in %.0f ms on a worker; %d of them were loaded", g_crater_job.count, g_crater_job.made.size(), g_crater_job.ms, swapped);
        g_crater_job.made.clear();
    }
    if (!g_crater_job.busy && !g_crater_wait.empty()) {
        // (what the brush has not saved yet goes to the files first: the job reads them)
        for (int k = 0; k < region::kSlots; ++k)
            if (S.slot[k].unsaved && S.slot[k].tile) { S.store.save_tile(*S.slot[k].tile); S.slot[k].unsaved = false; }
        g_crater_job.busy = true;
        g_crater_job.count = int(g_crater_wait.size());
        jobs::run_long(g_crater_job.job, [store = S.store, reqs = std::move(g_crater_wait)] {
            const auto ts = std::chrono::steady_clock::now();
            std::vector<region::Tile> made;
            for (const CraterReq& r : reqs) {
                // (region::Shape::Crater: the bowl out to 0.6 of its radius, the rim beyond)
                std::vector<region::Tile> one;
                // (2026-12-04: into the SESSION's tiles, in memory - a crater never reaches the cache folder)
                region::stamp(store, r.G, region::Shape::Crater, r.radius / 0.6, r.depth, false, &one, true);
                for (region::Tile& t : one) {
                    auto it = std::find_if(made.begin(), made.end(), [&](const region::Tile& m) { return m.id == t.id; });
                    if (it != made.end()) *it = std::move(t); else made.push_back(std::move(t));
                }
            }
            g_crater_job.made = std::move(made);
            g_crater_job.ms = ms_since(ts);
        });
        g_crater_wait.clear();
    }
    // 2. Uploaded two frames ago: part of the loaded set from now.
    for (int k = 0; k < region::kSlots; ++k) {
        RegionState::Slot& sl = S.slot[k];
        if (sl.state != RegionState::kUploaded || eng.frame_number_ < sl.ready_frame) continue;
        sl.state = RegionState::kActive;
        changed = true;
        S.changed.push_back(sl.tile->id);
        S.ev_active = eng.frame_number_;
        if (S.log) log::infof("[regions] slot %d: tile %s is part of the ground (frame %llu)", k, sector::name(sl.tile->id).c_str(), (unsigned long long)eng.frame_number_);
    }
    // 3. What is within reach: the index files of the sectors round the camera, then the tiles.
    if (now >= S.next_scan) {
        S.next_scan = now + 0.25;
        std::vector<sector::Id> secs;
        sector::cover(G, region::kLoadM[region::kLevels - 1], region::kIndexLevel, secs);
        for (sector::Id sec : secs) {
            RegionState::Index& I = S.index[sec.v];
            if (now < I.next_look) continue;
            I.next_look = now + 3.0;
            std::vector<sector::Id> ids;
            I.have = S.store.load_index(sec, ids);
            std::vector<RegionState::Known> known;
            for (sector::Id id : ids) {
                const auto old = std::find_if(I.tiles.begin(), I.tiles.end(), [&](const RegionState::Known& k) { return k.id == id; });
                if (old != I.tiles.end()) known.push_back(*old);
                else known.push_back({ id, sector::centre(id), sector::radius_m(id) });
            }
            I.tiles = std::move(known);
            if (!I.have && S.store.request && !I.asked) { I.asked = true; S.store.request(region::Store::index_file(sec)); }
        }
        while (!S.reread.empty() && !S.job_active) {
            const sector::Id id{ *S.reread.begin() };
            S.reread.erase(S.reread.begin());
            for (int k = 0; k < region::kSlots; ++k) {
                if (!S.slot[k].tile || S.slot[k].tile->id != id || S.slot[k].unsaved) continue;
                S.job_id = id; S.job_active = true;
                S.job = std::async(std::launch::async, [store = S.store, id, old = std::shared_ptr<const region::Tile>(S.slot[k].tile)]() { jobs::Background bg;
                    const auto ts = std::chrono::steady_clock::now();
                    RegionState::Read out;
                    out.old = old;
                    auto t = std::make_shared<region::Tile>();
                    if (store.load_tile(id, *t)) {
                        t->measure();
                        out.diff = region::differs(*old, *t);
                        out.tile = std::move(t);
                    }
                    out.ms = ms_since(ts);
                    return out;
                });
                break;
            }
        }
        for (int k = 0; k < region::kSlots; ++k)
            if (S.slot[k].state != RegionState::kEmpty && dist_to(S.slot[k].c, S.slot[k].r) > region::kFreeM[lvl(S.slot[k].tile->id)]) free_slot(k, "out of reach");
        if (!S.job_active) {
            const RegionState::Known* best = nullptr;
            double best_d = 1e30, best_rank = 1e30;
            for (sector::Id sec : secs) {
                const auto it = S.index.find(sec.v);
                if (it == S.index.end()) continue;
                for (const RegionState::Known& K : it->second.tiles) {
                    const double d = dist_to(K.c, K.r);
                    if (d > region::kLoadM[lvl(K.id)] || rank_of(K.id, d) >= best_rank) continue;
                    bool held = false;
                    for (int k = 0; k < region::kSlots; ++k) held = held || (S.slot[k].tile && S.slot[k].tile->id == K.id);
                    if (held) continue;
                    const auto m = S.missing.find(K.id.v);
                    if (m != S.missing.end() && now < m->second) continue;
                    best = &K; best_d = d; best_rank = rank_of(K.id, d);
                }
            }
            if (best) {
                bool room = false;
                for (int k = 0; k < region::kSlots; ++k)
                    room = room || S.slot[k].state == RegionState::kEmpty || rank_of(S.slot[k].tile->id, dist_to(S.slot[k].c, S.slot[k].r)) > best_rank + 0.02;
                if (room) {
                    S.budget_logged = false;
                    S.job_id = best->id;
                    S.job_active = true;
                    const region::Store store = S.store;
                    const sector::Id id = best->id;
                    S.job = std::async(std::launch::async, [store, id]() { jobs::Background bg;
                        const auto ts = std::chrono::steady_clock::now();
                        RegionState::Read out;
                        auto t = std::make_shared<region::Tile>();
                        if (store.load_tile(id, *t)) { t->measure(); out.tile = std::move(t); }
                        out.ms = ms_since(ts);
                        return out;
                    });
                } else if (!S.budget_logged) {
                    S.budget_logged = true;
                    log::infof("[regions] budget: all %d slots hold nearer tiles - tile %s (%.0f m) waits; the land there is the formula's", region::kSlots,
                               sector::name(best->id).c_str(), best_d);
                }
            }
        }
    }
    // 4. The loaded set: made again when a tile joined or left it, an edge changed, the camera
    //    left the middle of the window of sectors, or the chart changed.
    const glm::dvec2 cam(double(eye.x), double(eye.z));
    if (changed || S.rebuild || (S.cur.count > 0 && !S.cur.windows_fit(serial, cam))) {
        for (int k = 0; k < region::kSlots; ++k)
            S.cur.slot[k].tile = S.slot[k].state == RegionState::kActive ? std::shared_ptr<const region::Tile>(S.slot[k].tile) : nullptr;
        S.cur.update_fades();
        for (int k = 0; k < region::kSlots; ++k) {
            const uint64_t idv = S.cur.slot[k].tile ? S.cur.slot[k].tile->id.v : 0;
            // (a tile that stayed but fades differently now - a neighbour came or went)
            if (idv && idv == S.prev_id[k] && S.cur.slot[k].fade != S.prev_fade[k]) {
                // (... along those edges, that is: the whole tile told for each neighbour had a village's ground drawn again five times as it came)
                const std::vector<std::array<int, 4>> rim = region::along_edges(*S.cur.slot[k].tile, S.cur.slot[k].fade ^ S.prev_fade[k]);
                if (std::find(S.changed.begin(), S.changed.end(), sector::Id{ idv }) == S.changed.end()) { S.changed.push_back(sector::Id{ idv }); S.diff[idv] = rim; }
                else if (const auto d = S.diff.find(idv); d != S.diff.end()) d->second.insert(d->second.end(), rim.begin(), rim.end());
            }
            S.prev_id[k] = idv; S.prev_fade[k] = S.cur.slot[k].fade;
        }
        S.cur.place_windows(chart, serial, cam);
        region::set_active(std::make_shared<region::ActiveSet>(S.cur));
        // (the GPU's copy: with this frame's uploads - regions_stage_table. Written here, into the mapped buffer,
        //  the frame still on the GPU could read a table half of the old set and half of the new.)
        region::fill_gpu(S.cur, S.table);
        S.table_dirty = true;
        S.rebuild = false;
    }
    // 5. Tell what stands on the ground.
    if (!S.changed.empty()) {
        g_ground_rev += 1;
        for (sector::Id id : S.changed) { const auto d = S.diff.find(id.v); regions_ground_changed(id.v, d == S.diff.end() ? nullptr : &d->second); }
        S.changed.clear(); S.diff.clear();
        if (S.home_dirty) regions_refresh_home();
    }
    S.update_ms = ms_since(t0);
    if (S.log && S.update_ms > 0.5) log::infof("[regions] update took %.2f ms this frame (frame %llu)", S.update_ms, (unsigned long long)eng.frame_number_);
}

// A PLACE'S OWN GROUND (engine/region_tile.h Guest). Nothing is read here: the lists the next scan looks at are changed, and the
// tiles come the way every tile does - a file on the worker, one copy to the GPU, one at a time.
void TerrainDataSys::ground_guest(region::Guest g) {
    if (!eng.rg_ || eng.rg_->off) return;
    RegionState& S = *eng.rg_;
    auto list = std::make_shared<std::vector<region::Guest>>(S.store.guests ? *S.store.guests : std::vector<region::Guest>{});
    std::vector<uint64_t> was, now, other;
    for (auto it = list->begin(); it != list->end();) {
        if (it->id != g.id) { ++it; continue; }
        for (const auto& q : it->tiles) was.push_back(q.first.v);
        it = list->erase(it);
    }
    for (const auto& q : g.tiles) now.push_back(q.first.v);
    std::sort(was.begin(), was.end()); std::sort(now.begin(), now.end());
    std::set_symmetric_difference(was.begin(), was.end(), now.begin(), now.end(), std::back_inserter(other));
    if (!other.empty()) log::infof("[regions] %s: %zu tiles of its own ground (%zu before)", g.id.c_str(), now.size(), was.size());
    if (!g.tiles.empty()) list->push_back(std::move(g));
    std::array<green_land::Spot, green_land::kMost> green{}; size_t greens = 0;
    for (const region::Guest& q : *list) if (q.green_m > 0.0f && greens < green.size()) { const glm::dvec2 h = globe::home_az(q.G); green[greens++] = { float(h.x), float(h.y), q.green_m, q.green_y }; }
    green_land::set(green);
    S.store.guests = list->empty() ? nullptr : std::shared_ptr<const std::vector<region::Guest>>(std::move(list));
    for (const uint64_t v : other) {
        S.reread.insert(v);
        S.missing.erase(v);
        S.index[sector::ancestor(sector::Id{ v }, region::kIndexLevel).v].next_look = 0.0;
    }
}

void TerrainDataSys::green_land(glm::vec4 (&out)[2]) const {
    out[0] = out[1] = glm::vec4(0.0f); size_t n = 0;
    if (!eng.rg_ || !eng.rg_->store.guests) return;
    for (const region::Guest& q : *eng.rg_->store.guests) if (q.green_m > 0.0f && n < size_t(green_land::kMost)) { const glm::dvec2 c = globe::to_chart(globe::current(), q.G); out[n++] = glm::vec4(glm::vec2(c), q.green_m, q.green_y); }
}

// The box over home (chart x, z: lo, hi) where a tile has ground that is not nothing; kNoBox: none there.
static constexpr double kHomeHalf = 1024.0;
static const glm::dvec4 kNoBox(1.0, 1.0, -1.0, -1.0);
static glm::dvec4 home_part(const region::Tile& t) {
    const globe::Chart home;
    const double st = double(region::kTileN - 1);
    const glm::dvec2 c0 = sector::to_chart(home, t.id, 0.0, 0.0), ca = sector::to_chart(home, t.id, 1.0, 0.0) - c0, cb = sector::to_chart(home, t.id, 0.0, 1.0) - c0,
                     cab = sector::to_chart(home, t.id, 1.0, 1.0) - c0 - ca - cb;
    const double pad = std::max(glm::length(ca), glm::length(cb)) / st + 3.0;      // (a sample reaches the next one; and what the straight map leaves off)
    const glm::dvec2 mid = c0 + 0.5 * (ca + cb + cab);
    if (std::max(std::abs(mid.x), std::abs(mid.y)) > kHomeHalf + glm::length(ca) + glm::length(cb)) return kNoBox;
    glm::dvec2 lo(1e30), hi(-1e30);
    for (int ib = 0; ib < region::kTileN; ++ib)
        for (int ia = 0; ia < region::kTileN; ++ia) {
            if (t.at(ia, ib) == 0) continue;
            const double a = ia / st, b = ib / st;
            const glm::dvec2 q = c0 + a * ca + b * cb + a * b * cab;
            if (std::abs(q.x) > kHomeHalf + pad || std::abs(q.y) > kHomeHalf + pad) continue;
            lo = glm::min(lo, q - pad); hi = glm::max(hi, q + pad);
        }
    return lo.x <= hi.x ? glm::dvec4(lo, hi) : kNoBox;
}

// The ground under a tile has changed - it joined the loaded set, left it, fades differently
// or was sculpted. Everything that keeps something worked out from the ground's height is told
// here; a new such thing adds its line.
void TerrainDataSys::regions_ground_changed(uint64_t tile, const std::vector<std::array<int, 4>>* only) {
    using Pieces = std::vector<std::array<int, 4>>;
    const sector::Id id{ tile };
    const globe::Chart& chart = globe::current();
    // WHERE THE TILE HAS GROUND AT ALL (2026-12-01). A coarser copy is 2.4 or 9.8 km wide: told
    // as a whole it had home's height texture, physics ground and ray-tracing mesh built again
    // (a second) and every wood within 7 km reseated - for a crater's worth of ground somewhere
    // in it. What is told are the boxes round its samples that are not nothing.
    // [2026-12-27] PIECE BY PIECE (region::Tile::pieces): one box round all of them had the kilometres between two villages' hills told
    // too, and the baked ground's pictures there drawn again - unread until they were, the ground worked out per pixel meanwhile (0.3 ms a frame
    // in a flight past two hundred of them).
    // [2026-12-06] A TILE THAT LEFT THE SET is no longer here to look at: what it had when it was last told is
    // kept (`told`) and told again. Until now a tile that left was told as a whole: flying up from home, at 10 km the
    // 2.4 km copy over home leaves the set - an EMPTY one too - and home's whole grid was made again for it: 0.7 s of
    // the frame thread in every climb (and the same on the way down).
    static std::unordered_map<uint64_t, Pieces> told;
    const region::Tile* here = nullptr;
    for (const RegionState::Slot& sl : eng.rg_->slot) if (sl.tile && sl.tile->id == id) { here = sl.tile.get(); break; }
    const auto before = told.find(tile);
    if (!here && before == told.end()) {      // (nothing is known of it: all of it)
        const glm::dvec2 c = globe::to_chart(chart, sector::centre(id));
        regions_disc_changed(c, float(sector::radius_m(id)) + 2.0f);
        return;
    }
    Pieces changed;
    if (here) {
        Pieces now = here->pieces;            // (measured by the worker that read it)
        if (!here->measured) { region::Tile look; look.h = here->h; look.measure(); now = look.pieces; }
        if (only) changed = *only;            // (changed in part: read again with a neighbour's ground in it, or without)
        else {                                // (what was there before as well: a sculpted tile's old ground is ground that changed)
            changed = now;
            if (before != told.end())
                for (const auto& p : before->second) if (std::find(changed.begin(), changed.end(), p) == changed.end()) changed.push_back(p);
        }
        told[tile] = std::move(now);
    } else { changed = std::move(before->second); told.erase(before); }
    // HOME IS TOLD EXACTLY (2026-12-30): where the tile has ground over home, and had when it was last told - not the box of the whole piece,
    // and no disc round that. A road's wide copy, 6 km long, whose last metres lie in home's corner, had all of home made again as it came:
    // 1.2 s of standstill two seconds after the start.
    static std::unordered_map<uint64_t, glm::dvec4> told_home;
    const glm::dvec4 now_home = here ? home_part(*here) : kNoBox;
    const auto was_home = told_home.find(tile);
    const glm::dvec4 had_home = was_home == told_home.end() ? kNoBox : was_home->second;
    if (!only) {
        for (const glm::dvec4& b : { now_home, had_home })
            if (b.x <= b.z) regions_home_changed({ b.x, b.y }, { b.z, b.w });
    }
    if (now_home.x <= now_home.z) told_home[tile] = now_home; else if (was_home != told_home.end()) told_home.erase(was_home);
    const double st = double(region::kTileN - 1);
    for (const std::array<int, 4>& p : changed) {
        glm::dvec2 lo(1e30), hi(-1e30);
        for (int q = 0; q < 4; ++q) {
            const glm::dvec2 at = sector::to_chart(chart, id, double((q & 1) ? p[1] + 1 : p[0] - 1) / st, double((q & 2) ? p[3] + 1 : p[2] - 1) / st);
            lo = glm::min(lo, at); hi = glm::max(hi, at);
        }
        const glm::dvec2 c = 0.5 * (lo + hi);
        const double r = 0.5 * glm::length(hi - lo) + 2.0;
        regions_disc_changed(c, float(r), false);
        if (only)      // (a stroke that levels the ground again counts where there was some)
            for (const glm::dvec4& b : { now_home, had_home })
                if (b.x <= b.z) regions_home_changed(glm::max(lo, glm::dvec2(b.x, b.y)), glm::min(hi, glm::dvec2(b.z, b.w)));
    }
}
// Home's own systems are built from its heightmap; a tile over the home tile adds to that.
void TerrainDataSys::regions_home_changed(glm::dvec2 lo, glm::dvec2 hi) {
    if (!globe::current().home || lo.x >= hi.x || lo.y >= hi.y || lo.x >= 1024.0 || hi.x <= -1024.0 || lo.y >= 1024.0 || hi.y <= -1024.0) return;
    eng.rg_->home_dirty = true;
    glm::vec4& b = eng.rg_->home_box;
    b = glm::vec4(std::min(b.x, float(lo.x)), std::min(b.y, float(lo.y)), std::max(b.z, float(hi.x)), std::max(b.w, float(hi.y)));
}
void TerrainDataSys::regions_disc_changed(glm::dvec2 c, float r, bool home) {
    const globe::Chart& chart = globe::current();
    regions_box_changed(float(c.x) - r, float(c.y) - r, float(c.x) + r, float(c.y) + r);
    rockf::cliff_ground_changed(float(c.x) - r, float(c.y) - r, float(c.x) + r, float(c.y) + r);      // the cliff walls there (rock_cliffs.cpp)
    if (chart.home) eng.sys<RocksSys>().rockf_ground_changed(float(c.x) - r, float(c.y) - r, float(c.x) + r, float(c.y) + r);
    if (chart.home) eng.sys<PropsSys>().objects_ground_changed(glm::vec2(c) - r, glm::vec2(c) + r);      // the open ground's outcrops (objects.cpp)
    // the ground the grass stands on (veg_stream.cpp): at once under a hole close by; the grass stands until the new ground is
    // baked where more of it changed (a tile coming in: grass that is gone for a moment is seen, 4 cm of its foot is not); and
    // not at all for land beyond the grass
    if (const glm::vec3 e = eng.player_.eye_position(); std::max(std::abs(float(c.x) - e.x), std::abs(float(c.y) - e.z)) < r + 700.0f) {
        if (r < 60.0f) eng.sys<PlantsSys>().wv_nf_invalidate(); else eng.sys<PlantsSys>().wv_nf_refresh();
    }
    eng.sys<PlantsSys>().wv_ground_changed(glm::vec2(c), r);                     // the streamed woods' cells there
    if (home) regions_home_changed(c - double(r), c + double(r));
}

// ... the part that is cheap enough for every frame of a brush stroke: the patch terrain's kept
// node bounds and the baked ground texture, inside a box (chart x, z).
void TerrainDataSys::regions_box_changed(float x0, float z0, float x1, float z1) {
    eng.rg_->vehicle.edited(x0,z0,x1,z1);
    eng.rg_->prefetch.edited(x0,z0,x1,z1);
    if (eng.tp_) {
        for (auto it = eng.tp_->bounds.begin(); it != eng.tp_->bounds.end();) {
            const uint64_t key = it->first;
            const int level = int(key >> 56);
            // (28 bits each, sign carried: terrain_patches.cpp node_bounds)
            const int ix = int(int32_t(uint32_t((key >> 28) & 0xFFFFFFFu) << 4) >> 4), iz = int(int32_t(uint32_t(key & 0xFFFFFFFu) << 4) >> 4);
            const float size = float(TerrainPatchState::kN) * TerrainPatchState::kSpacing0 * float(1 << level);
            const bool hit = float(ix) * size < x1 && float(ix + 1) * size > x0 && float(iz) * size < z1 && float(iz + 1) * size > z0;
            if (hit) it = eng.tp_->bounds.erase(it); else ++it;
        }
    }
    // (further than 400 m off the ground's old picture may serve a little longer: terrain_bake.cpp `later`)
    const glm::vec3 e = eng.player_.eye_position();
    const float far_off = std::max({ x0 - e.x, e.x - x1, z0 - e.z, e.z - z1 });
    terrain_bake_redraw(x0, z0, x1, z1, far_off > 400.0f);
}

// ---- Home ----
namespace {
struct HomeGrid { int dim; float cell, origin_x, origin_z; };      // (home's grid: VulkanEngine::TerrainData without its heights)
// Where a tile lies over home's grid: its cells there (clamped to the grid) and its chart map. False: not over it.
bool tile_over_home(const region::Tile& t, const HomeGrid& td, int& x0, int& z0, int& x1, int& z1, sector::ChartMap& m) {
    const globe::Chart home;
    const int W = td.dim + 1;
    glm::dvec2 lo(1e30), hi(-1e30);
    for (int k = 0; k < 4; ++k) {
        const glm::dvec2 p = sector::to_chart(home, t.id, double(k & 1), double(k >> 1));
        lo = glm::min(lo, p); hi = glm::max(hi, p);
    }
    x0 = std::max(0, int(std::floor((lo.x - td.origin_x) / td.cell))); x1 = std::min(W - 1, int(std::ceil((hi.x - td.origin_x) / td.cell)));
    z0 = std::max(0, int(std::floor((lo.y - td.origin_z) / td.cell))); z1 = std::min(W - 1, int(std::ceil((hi.y - td.origin_z) / td.cell)));
    if (x0 > x1 || z0 > z1) return false;
    // (cell coordinates relative to the tile itself: 0..1 across it)
    m = sector::chart_map(home, 0.5 * (lo + hi), t.id.face(), t.id.level(), int64_t(t.id.i()), int64_t(t.id.j()));
    return true;
}
// What one tile adds over cells [x0..x1] x [z0..z1] of home's grid, into `out` (row-major, `stride` wide, its
// first value cell (ox, oz)).
void add_tile_over_home(const region::Tile& t, float fade, const sector::ChartMap& m, const HomeGrid& td,
                        int x0, int z0, int x1, int z1, float* out, int stride, int ox, int oz) {
    for (int iz = z0; iz <= z1; ++iz)
        for (int ix = x0; ix <= x1; ++ix) {
            const glm::dvec2 ab = m.eval(glm::dvec2(double(td.origin_x) + double(ix) * td.cell, double(td.origin_z) + double(iz) * td.cell));
            if (ab.x < 0.0 || ab.y < 0.0 || ab.x >= 1.0 || ab.y >= 1.0) continue;
            out[size_t(iz - oz) * size_t(stride) + size_t(ix - ox)] += region::sample(t, fade, float(ab.x), float(ab.y));
        }
}
}  // namespace

// Home's heightmap with the loaded tiles that lie over it added: what home's full-height
// texture, physics heightfield and ray-tracing mesh are built from. `buf` is used only when a
// tile does lie over home.
const std::vector<float>& TerrainDataSys::regions_home_heights(std::vector<float>& buf) const {
    const std::shared_ptr<const region::ActiveSet> set = region::active();
    if (!set || set->count == 0 || eng.terrain_data_.heights.empty()) return eng.terrain_data_.heights;
    const HomeGrid grid{ eng.terrain_data_.dim, eng.terrain_data_.cell, eng.terrain_data_.origin_x, eng.terrain_data_.origin_z };
    const int W = eng.terrain_data_.dim + 1;
    bool any = false;
    for (int s = 0; s < region::kSlots; ++s) {
        if (!set->slot[s].tile) continue;
        int x0, z0, x1, z1; sector::ChartMap m;
        if (!tile_over_home(*set->slot[s].tile, grid, x0, z0, x1, z1, m)) continue;
        if (!any) { buf = eng.terrain_data_.heights; any = true; }
        add_tile_over_home(*set->slot[s].tile, set->slot[s].fade, m, grid, x0, z0, x1, z1, buf.data(), W, 0, 0);
    }
    return any ? buf : eng.terrain_data_.heights;
}

// A tile over the home tile came, went or changed: home's full-height texture (the grass and
// the road read it), its physics heightfield, its ray-tracing mesh and its fixed trees follow.
// A SMALL CHANGE IS MADE AGAIN WHERE IT IS (2026-12-05, mainthr): a crater just past home's edge goes
// into a stored tile that overlaps home, and the whole grid was made again for it - the height texture
// (64 MB up), the 4096 x 4096 physics heightfield and the ray-tracing mesh, with a wait for the GPU:
// 830 - 940 ms of the frame thread, three times for the first such crater (the tile was written, then
// joined the set, then faded in). Now the changed box (S.home_box) is done as a crater inside home is:
// its heights with the tiles added, the two textures' rect, the mesh's vertices there and a BLAS refit
// recorded into the next frame (flush_pending_craters), the physics heightfield's rect, and the trees in
// the box. A box over 512 x 512 cells (a tile joining or leaving the set as a whole), or VIBE_REGIONS_HOME_FULL=1:
// the whole grid, as before.
void TerrainDataSys::regions_refresh_home() {
    RegionState& S = *eng.rg_;
    S.home_dirty = false;
    const glm::vec4 box = S.home_box;
    S.home_box = glm::vec4(1e30f, 1e30f, -1e30f, -1e30f);
    if (eng.terrain_data_.heights.empty()) return;
    const auto t0 = std::chrono::steady_clock::now();
    const TerrainData& td = eng.terrain_data_;
    const HomeGrid grid{ td.dim, td.cell, td.origin_x, td.origin_z };
    const int W = td.dim + 1;
    // (the box in cells, two beyond for the normals at its edge)
    const int x0 = std::max(0, int(std::floor((box.x - td.origin_x) / td.cell)) - 2), x1 = std::min(W - 1, int(std::ceil((box.z - td.origin_x) / td.cell)) + 2);
    const int z0 = std::max(0, int(std::floor((box.y - td.origin_z) / td.cell)) - 2), z1 = std::min(W - 1, int(std::ceil((box.w - td.origin_z) / td.cell)) + 2);
    static const bool kFull = std::getenv("VIBE_REGIONS_HOME_FULL") != nullptr;      // VIBE_REGIONS_HOME_FULL=1: a change over home makes the whole grid again (texture, physics, mesh), as before 2026-12-05
    const bool local = !kFull && box.x <= box.z && x0 <= x1 && z0 <= z1 && x1 - x0 < 512 && z1 - z0 < 512;
    if (local) {
        // Home's heights with the tiles over a rect a little larger (the vertices' normals look one cell out; the
        // physics writes whole blocks of 8): mx0..mx1 x mz0..mz1, mx0 / mz0 on a block's corner.
        const int mx0 = std::max(0, x0 - 40) & ~7, mz0 = std::max(0, z0 - 40) & ~7;
        const int mx1 = std::min(W - 1, x1 + 40), mz1 = std::min(W - 1, z1 + 40);
        const int mw = mx1 - mx0 + 1, mh = mz1 - mz0 + 1;
        std::vector<float> M(size_t(mw) * size_t(mh));
        for (int z = 0; z < mh; ++z)
            std::memcpy(M.data() + size_t(z) * size_t(mw), td.heights.data() + size_t(mz0 + z) * size_t(W) + size_t(mx0), size_t(mw) * sizeof(float));
        if (const std::shared_ptr<const region::ActiveSet> set = region::active(); set && set->count > 0)
            for (int s = 0; s < region::kSlots; ++s) {
                if (!set->slot[s].tile) continue;
                int tx0, tz0, tx1, tz1; sector::ChartMap m;
                if (!tile_over_home(*set->slot[s].tile, grid, tx0, tz0, tx1, tz1, m)) continue;
                tx0 = std::max(tx0, mx0); tz0 = std::max(tz0, mz0); tx1 = std::min(tx1, mx1); tz1 = std::min(tz1, mz1);
                if (tx0 > tx1 || tz0 > tz1) continue;
                add_tile_over_home(*set->slot[s].tile, set->slot[s].fade, m, grid, tx0, tz0, tx1, tz1, M.data(), mw, mx0, mz0);
            }
        auto Hm = [&](int x, int z) { x = std::clamp(x, mx0, mx1); z = std::clamp(z, mz0, mz1); return M[size_t(z - mz0) * size_t(mw) + size_t(x - mx0)]; };
        // The GPU's part, as a crater's (craters.cpp; the vertices only where the mesh terrain has them): full heights (with the tiles) and the delta from the
        // baseline (home's own: unchanged, copied with it), the vertices one cell wider, then the refit.
        const int rw = x1 - x0 + 1, rh = z1 - z0 + 1;
        const int vx0 = std::max(0, x0 - 1), vx1 = std::min(W - 1, x1 + 1), vz0 = std::max(0, z0 - 1), vz1 = std::min(W - 1, z1 + 1);
        const int vw = vx1 - vx0 + 1, vh = vz1 - vz0 + 1;
        const VkDeviceSize tex_bytes = VkDeviceSize(rw) * rh * sizeof(float);
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = tex_bytes * 2 + VkDeviceSize(vw) * vh * sizeof(Vertex);
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        PendingCrater pc{};
        VmaAllocationInfo sai{};
        if (vmaCreateBuffer(eng.allocator_, &bci, &aci, &pc.stage, &pc.stage_alloc, &sai) == VK_SUCCESS) {
            float* full = static_cast<float*>(sai.pMappedData);
            float* dlt = full + size_t(rw) * size_t(rh);
            auto* vtx = reinterpret_cast<Vertex*>(dlt + size_t(rw) * size_t(rh));
            const bool has_base = eng.terrain_base_.fits(td.heights);
            for (int z = 0; z < rh; ++z)
                for (int x = 0; x < rw; ++x) {
                    const size_t i = size_t(z0 + z) * size_t(W) + size_t(x0 + x);
                    full[size_t(z) * rw + x] = Hm(x0 + x, z0 + z);
                    dlt[size_t(z) * rw + x] = has_base ? td.heights[i] - eng.terrain_base_.at(i, td.heights[i]) : td.heights[i];
                }
            for (int z = 0; z < vh; ++z)
                for (int x = 0; x < vw; ++x) {
                    const int gx = vx0 + x, gz = vz0 + z;
                    const glm::vec3 p(td.origin_x + float(gx) * td.cell, Hm(gx, gz), td.origin_z + float(gz) * td.cell);
                    const int xm = std::max(0, gx - 1), xp = std::min(W - 1, gx + 1), zm = std::max(0, gz - 1), zp = std::min(W - 1, gz + 1);
                    const float dhdx = (Hm(xp, gz) - Hm(xm, gz)) / (float(xp - xm) * td.cell);
                    const float dhdz = (Hm(gx, zp) - Hm(gx, zm)) / (float(zp - zm) * td.cell);
                    vtx[size_t(z) * vw + x] = { p, glm::normalize(glm::vec3(-dhdx, 1.0f, -dhdz)), glm::vec2(p.x, p.z) };
                }
            vmaFlushAllocation(eng.allocator_, pc.stage_alloc, 0, VK_WHOLE_SIZE);
            pc.x0 = x0; pc.z0 = z0; pc.rw = rw; pc.rh = rh;
            pc.vx0 = vx0; pc.vz0 = vz0; pc.vw = vw; pc.vh = vh; pc.W = W;
            pc.tex_bytes = tex_bytes;
            eng.pending_craters_.push_back(pc);
        }
        if (eng.physics_) eng.physics_->update_heightfield_region(M.data(), mw, x0, z0, x1, z1, mx0, mz0);
    } else {
        eng.wait_gpu_frames_idle();
        refresh_terrain_height_full_texture();
        eng.terrain_blas_dirty_ = true;
        eng.terrain_jolt_dirty_ = true;
        refresh_terrain_blas();
        refresh_terrain_collision();
    }
    const uint32_t moved = regions_lift_trees(local ? box : glm::vec4(-1e30f, -1e30f, 1e30f, 1e30f));
    if (local)
        log::infof("[regions] a tile over the home tile: home's ground made again in a %d x %d cell box at (%.0f, %.0f), %u trees moved, in %.2f ms",
                   x1 - x0 + 1, z1 - z0 + 1, 0.5 * double(box.x + box.z), 0.5 * double(box.y + box.w), moved, ms_since(t0));
    else
        log::infof("[regions] a tile over the home tile: home's height texture, physics ground and ray-tracing mesh rebuilt (changed box %.0f, %.0f .. %.0f, %.0f), %u trees moved, in %.0f ms", double(box.x), double(box.y), double(box.z), double(box.w), moved, ms_since(t0));
}

// Home's fixed trees inside a box (chart x0, z0, x1, z1): lifted by what the tiles add where each stands. -> how many moved.
// Only those on home's own map: a fixed tree further out belongs to a place and was stood on that place's ground, tiles and all (2026-12-30:
// eight small trees in their planters at (1620, -1970) were lifted 21 m into the air).
uint32_t TerrainDataSys::regions_lift_trees(glm::vec4 box) {
    RegionState& S = *eng.rg_;
    const uint32_t n = uint32_t(std::min<size_t>(eng.veg_world_first_ == UINT32_MAX ? eng.veg_inst_cpu_.size() : size_t(eng.veg_world_first_), eng.veg_inst_cpu_.size()));
    S.veg_lift.resize(n, { -1e30f, 0.0f });
    uint32_t moved = 0;
    for (uint32_t i = 0; i < n; ++i) {
        VegInstance& vi = eng.veg_inst_cpu_[i];
        if (vi.pos_scale.w <= 0.0f || std::max(std::abs(vi.pos_scale.x), std::abs(vi.pos_scale.z)) > float(kHomeHalf)) continue;
        if (vi.pos_scale.x < box.x - 1.0f || vi.pos_scale.x > box.z + 1.0f || vi.pos_scale.z < box.y - 1.0f || vi.pos_scale.z > box.w + 1.0f) continue;
        const float before = S.veg_lift[i].first == vi.pos_scale.y ? S.veg_lift[i].second : 0.0f;
        const float lift = region::ground_delta(vi.pos_scale.x, vi.pos_scale.z);
        if (lift == before) continue;
        vi.pos_scale.y += lift - before;
        S.veg_lift[i] = { vi.pos_scale.y, lift };
        eng.touch_veg_instance(i);
        ++moved;
    }
    if (moved) eng.veg_rt_valid_ = false;
    return moved;
}

// ---- Editing ----
bool TerrainDataSys::regions_edit_on() const { return eng.rg_ && !eng.rg_->off && eng.rg_->edit; }

// Where the brush meets the ground: a march over the CPU's ground along the view (the physics
// world has no ground away from home to cast a ray at).
void TerrainDataSys::regions_brush_aim() {
    const glm::vec3 o = eng.player_.eye_position(), d = eng.player_.forward();
    eng.terrain_brush_has_hit_ = false;
    float t = 0.5f, prev = 0.0f;
    while (t < 800.0f) {
        const glm::vec3 p = o + d * t;
        if (p.y < eng.sample_terrain_height(p.x, p.z)) {
            float a = prev, b = t;
            for (int k = 0; k < 10; ++k) {
                const float m = 0.5f * (a + b);
                const glm::vec3 q = o + d * m;
                if (q.y < eng.sample_terrain_height(q.x, q.z)) b = m; else a = m;
            }
            eng.terrain_brush_world_pos_ = o + d * b;
            eng.terrain_brush_has_hit_ = true;
            return;
        }
        prev = t;
        t += std::max(0.5f, 0.03f * t);
    }
}

// One frame of the brush on the region tiles under it. False: region editing is off (the brush
// is home's). Raise, lower, smooth and flatten; the other modes do nothing here.
bool TerrainDataSys::regions_brush(float dt) {
    if (!regions_edit_on()) return false;
    RegionState& S = *eng.rg_;
    if (!eng.terrain_brush_has_hit_) return true;
    const TerrainBrushMode mode = eng.terrain_brush_mode_;
    if (mode != TerrainBrushMode::Raise && mode != TerrainBrushMode::Lower && mode != TerrainBrushMode::Smooth && mode != TerrainBrushMode::Flatten) return true;
    const globe::Chart& chart = globe::current();
    const glm::dvec2 P(double(eng.terrain_brush_world_pos_.x), double(eng.terrain_brush_world_pos_.z));
    const float r = eng.terrain_brush_radius_, strength = eng.terrain_brush_strength_ * dt;
    const int steps = kN - 1;
    std::vector<int> touched;
    for (int s = 0; s < region::kSlots; ++s) {
        RegionState::Slot& sl = S.slot[s];
        if (sl.state != RegionState::kActive || sl.tile->id.level() != region::kTileLevel) continue;      // (the fine tiles are what is sculpted: the coarser copies are made from them)
        region::Tile& t = *sl.tile;
        if (glm::distance(P, globe::to_chart(chart, sl.c)) > double(r) + sl.r) continue;
        // The tile's corners in the chart; a sample's place is taken between them (to a few
        // centimetres - a brush's falloff does not need more, and the samples two tiles share
        // on an edge come out at the same place from either).
        glm::dvec2 q[4];
        for (int k = 0; k < 4; ++k) q[k] = sector::to_chart(chart, t.id, double(k & 1), double(k >> 1));
        const glm::dvec2 ab = sector::chart_cell_exact(chart, P, t.id.face(), t.id.level(), int64_t(t.id.i()), int64_t(t.id.j()));
        const double step_m = std::min(glm::distance(q[0], q[1]), glm::distance(q[0], q[2])) / double(steps);
        const int rr = int(std::ceil(double(r) / step_m)) + 2;
        const int a0 = std::max(0, int(std::floor(ab.x * steps)) - rr), a1 = std::min(steps, int(std::ceil(ab.x * steps)) + rr);
        const int b0 = std::max(0, int(std::floor(ab.y * steps)) - rr), b1 = std::min(steps, int(std::ceil(ab.y * steps)) + rr);
        if (a0 > a1 || b0 > b1) continue;
        if (sl.edit.size() != t.h.size()) {
            sl.edit.resize(t.h.size());
            for (size_t k = 0; k < t.h.size(); ++k) sl.edit[k] = float(t.h[k]) * t.unit_m;
        }
        bool any = false;
        const std::vector<float> before = mode == TerrainBrushMode::Smooth ? sl.edit : std::vector<float>();
        for (int ib = b0; ib <= b1; ++ib)
            for (int ia = a0; ia <= a1; ++ia) {
                const double fa = double(ia) / steps, fb = double(ib) / steps;
                const glm::dvec2 p = glm::mix(glm::mix(q[0], q[1], fa), glm::mix(q[2], q[3], fa), fb);
                const float d = float(glm::distance(p, P));
                if (d > r) continue;
                const float tt = 1.0f - d / r, fall = tt * tt * (3.0f - 2.0f * tt);
                float& e = sl.edit[size_t(ib) * kN + ia];
                switch (mode) {
                    case TerrainBrushMode::Raise: e += strength * fall; break;
                    case TerrainBrushMode::Lower: e -= strength * fall; break;
                    case TerrainBrushMode::Smooth: {
                        const auto at = [&](int x, int y) { return before[size_t(std::clamp(y, 0, steps)) * kN + size_t(std::clamp(x, 0, steps))]; };
                        const float mean = 0.25f * (at(ia - 1, ib) + at(ia + 1, ib) + at(ia, ib - 1) + at(ia, ib + 1));
                        e += (mean - e) * std::min(1.0f, strength * 4.0f * fall);
                        break;
                    }
                    case TerrainBrushMode::Flatten:
                        // (toward the wanted height of the ground itself, whatever the formula does under it)
                        e += (eng.terrain_brush_flatten_target_ - eng.sample_terrain_height(float(p.x), float(p.y))) * std::min(1.0f, strength * 0.5f * fall);
                        break;
                    default: break;
                }
                e = std::clamp(e, -32767.0f * t.unit_m, 32767.0f * t.unit_m);
                any = true;
            }
        if (any) touched.push_back(s);
    }
    if (touched.empty()) return true;
    // Two tiles that continue into each other hold the same samples on their shared edge.
    for (int s : touched)
        for (int e = 1; e <= 3; e += 2) {                   // its east and south neighbours (same face)
            RegionState::Slot& A = S.slot[s];
            const sector::Id nb = sector::neighbour(A.tile->id, e == 1 ? 1 : 0, e == 3 ? 1 : 0);
            if (!nb.valid() || nb.face() != A.tile->id.face() || !(A.tile->joined & (1u << e))) continue;
            for (int k = 0; k < region::kSlots; ++k) {
                RegionState::Slot& B = S.slot[k];
                if (B.state != RegionState::kActive || B.tile->id != nb || B.edit.size() != A.edit.size()) continue;
                for (int i = 0; i <= steps; ++i) {
                    float& va = e == 1 ? A.edit[size_t(i) * kN + steps] : A.edit[size_t(steps) * kN + i];
                    float& vb = e == 1 ? B.edit[size_t(i) * kN] : B.edit[size_t(i)];
                    va = vb = 0.5f * (va + vb);
                }
                if (std::find(touched.begin(), touched.end(), k) == touched.end()) { B.dirty = B.unsaved = true; if (B.tile->measured) { B.tile->whole(); S.rebuild = true; } for (size_t i = 0; i < B.edit.size(); ++i) B.tile->h[i] = region::to_sample(B.edit[i], B.tile->unit_m); }
            }
        }
    for (int s : touched) {
        RegionState::Slot& sl = S.slot[s];
        // (the tile object is the one the loaded set holds: the CPU's ground follows at once)
        if (sl.tile->measured) { sl.tile->whole(); S.rebuild = true; }
        for (size_t i = 0; i < sl.edit.size(); ++i) sl.tile->h[i] = region::to_sample(sl.edit[i], sl.tile->unit_m);
        sl.dirty = sl.unsaved = true;
    }
    S.stroke = true;
    regions_box_changed(float(P.x) - r - 2.0f, float(P.y) - r - 2.0f, float(P.x) + r + 2.0f, float(P.y) + r + 2.0f);
    return true;
}

// The stroke is over: the tiles are saved, and what stands on the ground is told.
void TerrainDataSys::regions_stroke_end() {
    if (!eng.rg_ || !eng.rg_->stroke) return;
    RegionState& S = *eng.rg_;
    S.stroke = false;
    int saved = 0;
    for (int s = 0; s < region::kSlots; ++s) {
        RegionState::Slot& sl = S.slot[s];
        if (!sl.unsaved || !sl.tile) continue;
        if (S.store.save_tile(*sl.tile)) ++saved;
        sl.unsaved = false;
        // (its coarser copies were made again with it: the loaded ones are read again)
        for (int k = 0; k < region::kSlots; ++k) {
            RegionState::Slot& cs = S.slot[k];
            if (!cs.tile || cs.tile->id.level() == region::kTileLevel || !sector::contains(cs.tile->id, sl.tile->id)) continue;
            if (cs.state == RegionState::kActive) { S.changed.push_back(cs.tile->id); S.rebuild = true; }
            cs = RegionState::Slot{};
        }
        for (auto& kv : S.index) kv.second.next_look = 0.0;
        S.next_scan = 0.0;
        regions_ground_changed(sl.tile->id.v);
    }
    if (S.home_dirty) regions_refresh_home();
    log::infof("[regions] stroke ended: %d tiles saved to %s", saved, S.store.cache_dir.c_str());
}

// An empty tile for the sector under the camera, joined to the tiles round it whose edges are
// level with it; the streamer picks it up like any other.
bool TerrainDataSys::regions_new_tile_here() {
    if (!eng.rg_ || eng.rg_->off) return false;
    RegionState& S = *eng.rg_;
    const glm::vec3 eye = eng.player_.eye_position();
    const sector::Id id = sector::from_chart(globe::current(), double(eye.x), double(eye.z), region::kTileLevel);
    if (S.store.has_tile(id)) { log::infof("[regions] new tile: sector %s has one already", sector::name(id).c_str()); return false; }
    region::Tile t(id);
    sector::Id nb[8];
    const int n = sector::neighbours(id, nb);
    std::vector<region::Tile> round;
    for (int k = 0; k < n; ++k) {
        region::Tile o;
        if (region::edge_toward(id, nb[k]) < 0 || !S.store.load_tile(nb[k], o)) continue;
        if (region::join_tiles(t, o)) round.push_back(std::move(o));
    }
    region::join_corners(t, [&](sector::Id q) { return S.store.has_tile(q); });
    for (region::Tile& o : round) {
        region::join_corners(o, [&](sector::Id q) { return q == id || S.store.has_tile(q); });
        S.store.save_tile(o);
        // (a neighbour that is loaded: it learns that it continues now)
        for (int k = 0; k < region::kSlots; ++k)
            if (S.slot[k].tile && S.slot[k].tile->id == o.id) { S.slot[k].tile->joined = o.joined; S.rebuild = true; }
    }
    if (!S.store.save_tile(t)) { log::warnf("[regions] new tile: could not write to %s", S.store.cache_dir.c_str()); return false; }
    for (auto& kv : S.index) kv.second.next_look = 0.0;
    S.next_scan = 0.0;
    log::infof("[regions] new tile %s (%s/%s), joined to %zu neighbours", sector::name(id).c_str(), S.store.cache_dir.c_str(), region::Store::tile_file(id).c_str(), round.size());
    return true;
}

// A test shape (0 mesa, 1 crater) where the brush points, or under the camera.
void TerrainDataSys::regions_stamp_here(int shape, float radius, float height) {
    if (!eng.rg_ || eng.rg_->off) return;
    RegionState& S = *eng.rg_;
    const glm::vec3 at = eng.terrain_brush_has_hit_ && eng.terrain_edit_mode_ ? eng.terrain_brush_world_pos_ : eng.player_.eye_position();
    const glm::dvec3 G = globe::to_planet(globe::current(), double(at.x), double(at.z));
    for (int k = 0; k < region::kSlots; ++k)
        if (S.slot[k].unsaved && S.slot[k].tile) { S.store.save_tile(*S.slot[k].tile); S.slot[k].unsaved = false; }
    const auto t0 = std::chrono::steady_clock::now();
    const auto ids = region::stamp(S.store, G, shape == 1 ? region::Shape::Crater : region::Shape::Mesa, double(radius), double(height));
    // The tiles it wrote are read again.
    for (sector::Id id : ids)
        for (int k = 0; k < region::kSlots; ++k)
            if (S.slot[k].tile && S.slot[k].tile->id == id) {
                if (S.slot[k].state == RegionState::kActive) { S.changed.push_back(id); S.rebuild = true; }
                S.slot[k] = RegionState::Slot{};
            }
    for (auto& kv : S.index) kv.second.next_look = 0.0;
    S.next_scan = 0.0;
    log::infof("[regions] stamped a %s (%.0f m, %.0f m high) into %zu tiles in %.0f ms", shape == 1 ? "crater" : "mesa", double(radius), double(height), ids.size(), ms_since(t0));
}

void TerrainDataSys::regions_menu() {
    if (!eng.rg_ || eng.rg_->off) return;
    RegionState& S = *eng.rg_;
    ImGui::SeparatorText("Region tiles: stored ground anywhere on the planet");
    const glm::vec3 eye = eng.player_.eye_position();
    const sector::Id id = sector::from_chart(globe::current(), double(eye.x), double(eye.z), region::kTileLevel);
    int used = 0; bool here = false;
    for (int k = 0; k < region::kSlots; ++k) {
        used += S.slot[k].state != RegionState::kEmpty ? 1 : 0;
        here = here || (S.slot[k].state == RegionState::kActive && S.slot[k].tile->id == id);
    }
    ImGui::Text("sector under the camera: %s - %s; %d of %d slots in use", sector::name(id).c_str(), here ? "its tile is loaded" : "no tile loaded", used, region::kSlots);
    ImGui::Checkbox("Edit region tiles (the brush: raise, lower, smooth, flatten)", &S.edit);
    if (ImGui::Button("New tile here")) regions_new_tile_here();
    ImGui::SameLine();
    ImGui::TextDisabled("-> %s", S.store.cache_dir.c_str());
    ImGui::SliderFloat("shape radius (m)", &S.stamp_radius, 20.0f, 400.0f);
    ImGui::SliderFloat("shape height (m)", &S.stamp_height, 2.0f, 60.0f);
    if (ImGui::Button("Stamp mesa here")) regions_stamp_here(0, S.stamp_radius, S.stamp_height);
    ImGui::SameLine();
    if (ImGui::Button("Stamp crater here")) regions_stamp_here(1, S.stamp_radius, S.stamp_height);
}

} // namespace vibe
