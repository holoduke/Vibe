// THE LAND ROUND ABOUT as a picture (2026-12-29; its second half 2027-01-02): every 16 m, 8 km each way of the eye, the ground's height (r) and the
// lie of the land (g: +1 in a hollow .. -1 on a crest, engine/land_lie.h). Four megabytes.
// Read by the water's mirrored rays (shaders/water_mirror.glsl), the hills' own sun shadow (calcShadow), the ground's colour
// (getMaterial, through the baked ground) and, from the copy kept here, by the wild flora (plant_gpu.cpp).
// Worked out on low-priority threads when the eye has gone 512 m from its middle: only the strips that are new, the rest moves along.
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/terrain_data.h"

#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/land_lie.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/vk_initializers.h"

#include <glm/gtc/packing.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <vector>

namespace vibe {

namespace {
constexpr int   kN = 1024;             // (shaders/land_map.glsl kLandMapN / kLandMapStep: the same)
constexpr float kStep = land_lie::kStep;
constexpr float kHalf = 0.5f * kStep * float(kN);

// VIBE_NO_LAND_LIE=1: what grows and the ground's colour without the lie of the land, to compare
const bool kOff = std::getenv("VIBE_NO_LAND_LIE") != nullptr;

struct Made {
    std::shared_ptr<land_lie::Map> map;
    std::vector<uint32_t> px;          // two half floats a node
};
std::mutex g_now_mu;
std::shared_ptr<const land_lie::Map> g_now;
struct Land {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    void* map = nullptr;
    std::future<Made> job;
    glm::vec2 corner{ 0.0f }, job_corner{ 0.0f };      // the chart place of its first height
    const globe::Chart* chart = nullptr;
    const globe::Chart* job_chart = nullptr;
    uint32_t serial = 0, job_serial = 0;
    bool valid = false, upload = false;
    int uploaded = -100;                               // the frame of the last copy (the staging buffer is its until it is done)
};
Land g_land;

void land_make(VkDevice dev, VmaAllocator al, VkQueue queue, uint32_t family, VkSampler sampler, VkDescriptorSet set) {
    Land& L = g_land;
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R16G16_SFLOAT;
    ici.extent = { uint32_t(kN), uint32_t(kN), 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(al, &ici, &aci, &L.image, &L.alloc, nullptr), "the land map");
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = L.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(dev, &vci, nullptr, &L.view), "the land map's view");
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = VkDeviceSize(kN) * kN * sizeof(uint32_t);
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sci{};
    sci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(al, &bci, &sci, &L.stage, &L.stage_alloc, &info), "the land map, staging");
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

Made make(glm::vec2 corner, float sea, uint32_t serial, std::shared_ptr<const land_lie::Map> old) {
    jobs::LowPriority low;
    const auto t0 = std::chrono::steady_clock::now();
    Made made;
    auto out = std::make_shared<land_lie::Map>();
    out->x0 = corner.x; out->z0 = corner.y; out->n = kN; out->serial = serial;
    out->h.resize(size_t(kN) * kN);
    // (what the last picture had already: same lattice, same heights)
    const int sx = old ? int(std::lround((corner.x - old->x0) / kStep)) : kN, sz = old ? int(std::lround((corner.y - old->z0) / kStep)) : kN;
    std::atomic<int> next{ 0 }, fresh{ 0 };
    const auto rows = [&] {
        jobs::LowPriority mine;
        for (int j; (j = next.fetch_add(1)) < kN;) {
            float* row = &out->h[size_t(j) * kN];
            const int oj = j + sz;
            int a = kN, b = kN;                            // nodes a .. b - 1 come from the old one
            if (old && oj >= 0 && oj < kN && std::abs(sx) < kN) {
                a = std::max(0, -sx); b = std::min(kN, kN - sx);
                std::memcpy(row + a, &old->h[size_t(oj) * kN + size_t(a + sx)], size_t(b - a) * sizeof(float));
            }
            int n = 0;
            for (int i = 0; i < kN; ++i) {
                if (i == a) { i = b; if (i >= kN) break; }
                row[i] = world_drawn_ground_height(corner.x + kStep * float(i), corner.y + kStep * float(j), sea, 6);
                ++n;
            }
            fresh += n;
        }
    };
    {
        std::vector<std::future<void>> help;
        for (int k = old ? 1 : 6; k > 1; --k) help.push_back(std::async(std::launch::async, rows));      // (a whole new picture is waited for: several threads)
        rows();
        for (auto& f : help) f.get();
    }
    land_lie::make(out->h.data(), kN, kN, sea, out->lie);
    if (kOff) std::fill(out->lie.begin(), out->lie.end(), 0.0f);
    made.px.resize(out->h.size());
    for (size_t i = 0; i < out->h.size(); ++i) made.px[i] = glm::packHalf2x16({ out->h[i], out->lie[i] });
    static const bool lg = std::getenv("VIBE_LOG_NF") != nullptr;
    if (lg) log::infof("[land] the land round (%.0f, %.0f): %d heights new, in %.0f ms", double(corner.x + kHalf), double(corner.y + kHalf), fresh.load(),
                       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    made.map = std::move(out);
    return made;
}
}  // namespace

std::shared_ptr<const land_lie::Map> land_lie::round_eye() {
    std::lock_guard<std::mutex> lk(g_now_mu);
    return g_now;
}

glm::vec4 TerrainDataSys::land_map() const {
    const Land& L = g_land;
    return { L.corner, L.valid && L.serial == globe::chart_serial() && L.chart == &globe::current() ? 1.0f : 0.0f, 0.0f };
}

bool TerrainDataSys::land_map_here() const {
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    if (kOff || eye.y > kTop) return true;
    const glm::vec4 m = land_map();
    return m.z > 0.5f && glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(m) + kHalf) < 2500.0f;
}

float TerrainDataSys::land_lie(float x, float z) const {
    // (the frame's thread alone changes g_now)
    return !kOff && g_now && land_map().z > 0.5f && g_now->covers(x, z, x, z) ? g_now->at(x, z) : 0.0f;
}

void TerrainDataSys::land_map_poll() {
    Land& L = g_land;
    if (!eng.scene_desc_set_) return;
    if (!L.image) land_make(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, eng.linear_sampler_, eng.scene_desc_set_);
    const globe::Chart* chart = &globe::current();
    const uint32_t serial = globe::chart_serial();
    if (L.job.valid()) {
        if (L.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const Made m = L.job.get();
        if (L.job_chart != chart || L.job_serial != serial) return;      // (the coordinates have moved on meanwhile: made again)
        std::memcpy(L.map, m.px.data(), m.px.size() * sizeof(uint32_t));
        vmaFlushAllocation(eng.allocator_, L.stage_alloc, 0, VK_WHOLE_SIZE);
        {
            std::lock_guard<std::mutex> lk(g_now_mu);
            g_now = m.map;
        }
        L.corner = L.job_corner;
        L.chart = L.job_chart;
        L.serial = L.job_serial;
        L.valid = L.upload = true;
    }
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    if (eye.y > kTop) return;
    if (L.upload || int(eng.frame_number_) - L.uploaded < int(kFrameOverlap) + 2) return;
    const glm::vec2 e(eye.x, eye.z);
    const bool same = L.valid && L.chart == chart && L.serial == serial;
    if (same && glm::distance(e, L.corner + kHalf) < 512.0f) return;
    L.job_corner = glm::round(e / 256.0f) * 256.0f - kHalf;
    L.job_chart = chart;
    L.job_serial = serial;
    const bool overlap = same && std::abs(L.job_corner.x - L.corner.x) < 2.0f * kHalf && std::abs(L.job_corner.y - L.corner.y) < 2.0f * kHalf;
    L.job = std::async(std::launch::async, make, L.job_corner, eng.rt_.water_level, serial, overlap ? g_now : nullptr);
}

void TerrainDataSys::land_map_upload(VkCommandBuffer cmd) {
    Land& L = g_land;
    if (!L.upload || !L.image) return;
    L.upload = false;
    L.uploaded = int(eng.frame_number_);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    reg.imageExtent = { uint32_t(kN), uint32_t(kN), 1 };
    vkCmdCopyBufferToImage(cmd, L.stage, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void TerrainDataSys::destroy_land_map() {
    Land& L = g_land;
    if (L.job.valid()) L.job.wait();
    if (L.view) vkDestroyImageView(eng.device_, L.view, nullptr);
    if (L.image) vmaDestroyImage(eng.allocator_, L.image, L.alloc);
    if (L.stage) vmaDestroyBuffer(eng.allocator_, L.stage, L.stage_alloc);
    L = Land{};
    std::lock_guard<std::mutex> lk(g_now_mu);
    g_now = nullptr;
}

}  // namespace vibe
