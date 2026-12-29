// The picture the water mirrors (2026-12-29; shaders/water_mirror.glsl): the last frame as it left the upscaler - whole, clean,
// before the tone curve. It is the compose pass's own source, read a frame later: no copy, no memory. The engine's own filters keep
// two of them, written in turn; an outside upscaler has one (both bindings show it then).
//
// THE LAND ROUND ABOUT, for the rays that leave that picture (looking down at a river, the hill it mirrors stands above the frame): the
// ground's height every 16 m, 4 km each way, half a megabyte. The other stored heights end 500 m from the eye, and past them the
// water showed the sky. Worked out on a low-priority thread when the eye has gone 512 m from its middle.
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/scene_ubo.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/water.h"

#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/upscale_inputs.h"
#include "engine/vk_initializers.h"

#include <glm/gtc/packing.hpp>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <vector>

namespace vibe {

namespace {
struct Mirror {
    VkImageView view[2]{};
    bool bound = false;
    uint32_t frames = 0;               // drawn since the pictures were made: the first has nothing to show
    glm::vec3 eye{ 0.0f };
};
Mirror g_mirror;

constexpr int   kLandN = 512;          // (shaders/water_mirror.glsl kMirrorLandN / kMirrorLandStep: the same)
constexpr float kLandStep = 16.0f;
struct Land {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    void* map = nullptr;
    std::future<std::vector<uint16_t>> job;
    glm::vec2 corner{ 0.0f }, job_corner{ 0.0f };      // the chart place of its first height
    const globe::Chart* chart = nullptr;
    const globe::Chart* job_chart = nullptr;
    bool valid = false, upload = false;
    int uploaded = -100;                               // the frame of the last copy (the staging buffer is its until it is done)
};
Land g_land;

void land_make(VkDevice dev, VmaAllocator al, VkQueue queue, uint32_t family, VkSampler sampler, VkDescriptorSet set) {
    Land& L = g_land;
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R16_SFLOAT;
    ici.extent = { uint32_t(kLandN), uint32_t(kLandN), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(al, &ici, &aci, &L.image, &L.alloc, nullptr), "the mirror's land");
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = L.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(dev, &vci, nullptr, &L.view), "the mirror's land view");
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = VkDeviceSize(kLandN) * kLandN * 2;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sci{};
    sci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(al, &bci, &sci, &L.stage, &L.stage_alloc, &info), "the mirror's land, staging");
    L.map = info.pMappedData;
    vkinit::one_time_submit(dev, queue, family, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, L.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    VkDescriptorImageInfo ii{ sampler, L.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = set; w.dstBinding = 90; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
}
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
    const Land& L = g_land;
    const bool land = L.valid && L.chart == &globe::current() && !off;
    data.water_mirror = glm::vec4(on ? 1.0f : 0.0f, float(1 - eng.history_write_slot_) + (land ? 2.0f : 0.0f), L.corner);
}

void WaterSys::mirror_land_poll() {
    Land& L = g_land;
    if (!eng.scene_desc_set_) return;
    if (!L.image) land_make(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, eng.linear_sampler_, eng.scene_desc_set_);
    if (L.job.valid()) {
        if (L.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const std::vector<uint16_t> h = L.job.get();
        if (L.job_chart != &globe::current()) return;      // (the coordinates have moved on meanwhile: made again)
        std::memcpy(L.map, h.data(), h.size() * 2);
        vmaFlushAllocation(eng.allocator_, L.stage_alloc, 0, VK_WHOLE_SIZE);
        L.corner = L.job_corner;
        L.chart = L.job_chart;
        L.valid = L.upload = true;
    }
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    if (!eng.rt_.water_enabled || eye.y > 1500.0f || eng.frame_number_ < 30) return;
    if (L.upload || int(eng.frame_number_) - L.uploaded < int(kFrameOverlap) + 2) return;
    constexpr float kHalf = 0.5f * kLandStep * float(kLandN);
    const glm::vec2 e(eye.x, eye.z);
    if (L.valid && L.chart == &globe::current() && glm::distance(e, L.corner + kHalf) < 512.0f) return;
    L.job_corner = glm::round(e / 256.0f) * 256.0f - kHalf;
    L.job_chart = &globe::current();
    L.job = std::async(std::launch::async, [corner = L.job_corner, sea = eng.rt_.water_level] {
        jobs::LowPriority low;
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<uint16_t> h(size_t(kLandN) * kLandN);
        for (int j = 0; j < kLandN; ++j)
            for (int i = 0; i < kLandN; ++i)
                h[size_t(j) * kLandN + size_t(i)] = glm::packHalf1x16(world_drawn_ground_height(corner.x + kLandStep * float(i), corner.y + kLandStep * float(j), sea, 6));
        static const bool lg = std::getenv("VIBE_LOG_NF") != nullptr;
        if (lg) log::infof("[mirror] the land round (%.0f, %.0f) in %.0f ms", double(corner.x + kHalf), double(corner.y + kHalf),
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        return h;
    });
}

void WaterSys::mirror_land_upload(VkCommandBuffer cmd) {
    Land& L = g_land;
    if (!L.upload || !L.image) return;
    L.upload = false;
    L.uploaded = int(eng.frame_number_);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    reg.imageExtent = { uint32_t(kLandN), uint32_t(kLandN), 1 };
    vkCmdCopyBufferToImage(cmd, L.stage, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void WaterSys::destroy_water_mirror() {
    Land& L = g_land;
    if (L.job.valid()) L.job.wait();
    if (L.view) vkDestroyImageView(eng.device_, L.view, nullptr);
    if (L.image) vmaDestroyImage(eng.allocator_, L.image, L.alloc);
    if (L.stage) vmaDestroyBuffer(eng.allocator_, L.stage, L.stage_alloc);
    L = Land{};
    g_mirror = Mirror{};
}

}  // namespace vibe
