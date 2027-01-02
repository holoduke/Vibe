// THE LAND ROUND ABOUT as pictures, three of them, each 1024 x 1024 points round the eye (the first 2026-12-29, the other two 2027-01-02):
//   0  every 16 m, 8 km each way: the ground's height, the lie of the land (+1 in a hollow .. -1 on a crest) and where loose rock gathers (engine/land_lie.h)
//   1  every 4 m, 2 km each way: heights
//   2  every 64 m, 32 km each way: heights
// Read by the search for the ground beyond the patches (raymarch_far_impl), the hills' own sun shadow (calcShadow: beyond the heights baked round the eye it asked the landscape's formula for every step of
// the ray), the water's mirrored rays (shaders/water_mirror.glsl), the ground's colour (getMaterial, through the baked ground) and, from the
// copy of the first one kept here, by what grows (plant_gpu.cpp, veg_stream.cpp). shaders/land_map.glsl reads them. Sixteen megabytes.
// Worked out on low-priority threads when the eye has gone some way from a picture's middle: only the strips that are new, the rest moves
// along. One at a time, the first one first. When the coordinates shift by whole tiles (charts.cpp) the pictures stay and only move.
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/terrain_data.h"

#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/bruna_trees.h"
#include "engine/bruna_vent.h"
#include "engine/land_lie.h"
#include "engine/log.h"
#include "engine/stone_carpet.h"
#include "engine/terrain.h"
#include "engine/vk_initializers.h"

#include <glm/gtc/packing.hpp>
#include <glm/packing.hpp>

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
struct Spec {
    float step;
    int   octaves;       // of the landscape's noise: what a picture of that step can hold
    float go, snap;      // made again when the eye is that far from its middle; the middle lies on whole multiples of `snap`
    float top;           // not for an eye higher than this: nothing it reads lies so near (land_map.glsl land_cast)
    float half() const { return 0.5f * step * float(kN); }
};
constexpr Spec kSpec[3] = { { land_lie::kStep, 6, 512.0f, 256.0f, 8000.0f }, { 4.0f, 8, 192.0f, 64.0f, 2600.0f }, { 64.0f, 5, 2048.0f, 1024.0f, 1e9f } };
// Heights of the first picture: 16 bits over 4 km, 6 cm a step (the other half holds the lie). land_map.glsl kLandLow / kLandSpan.
constexpr float kLow = -128.0f, kSpan = 65535.0f / 16.0f;

// VIBE_NO_LAND_LIE=1: what grows and the ground's colour without the lie of the land, to compare
const bool kOff = std::getenv("VIBE_NO_LAND_LIE") != nullptr;
// VIBE_NO_LOOSE_ROCK=1: no more rock at the slopes' feet and on the crests than until 2027-01-02, to compare
const bool kNoLoose = kOff || std::getenv("VIBE_NO_LOOSE_ROCK") != nullptr;

struct Made {
    std::shared_ptr<land_lie::Map> map;
    std::vector<uint32_t> px;          // a node: height, lie, loose rock and nothing, 16 bits each (two words); the other two: a half float and what it leaves of the height, another
};
std::mutex g_now_mu;
std::shared_ptr<land_lie::Map> g_now;      // the first picture's numbers
struct Land {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    std::shared_ptr<land_lie::Map> kept;               // its heights: what the next one takes over
    glm::vec2 corner{ 0.0f };                          // the chart place of its first height
    const globe::Chart* chart = nullptr;
    uint32_t serial = 0;
    bool valid = false;
};
Land g_land[3];
struct Work {                                          // the one that is being made
    VkBuffer stage = VK_NULL_HANDLE;
    VmaAllocation stage_alloc = nullptr;
    void* map = nullptr;
    std::future<Made> job;
    int  which = 0;
    const globe::Chart* chart = nullptr;
    uint32_t serial = 0;
    int  upload = -1;                                  // the picture to copy with this frame's uploads
    int  uploaded = -100;                              // the frame of the last copy (the staging buffer is its until it is done)
};
Work g_work;
void land_make(VkDevice dev, VmaAllocator al, VkQueue queue, uint32_t family, VkSampler sampler, VkDescriptorSet set) {
    VkDescriptorImageInfo ii[3];
    for (int k = 0; k < 3; ++k) {
        Land& L = g_land[k];
        VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = k == 0 ? VK_FORMAT_R16G16B16A16_UNORM : VK_FORMAT_R16G16_SFLOAT;
        ici.extent = { uint32_t(kN), uint32_t(kN), 1 };
        ici.mipLevels = 1; ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(al, &ici, &aci, &L.image, &L.alloc, nullptr), "a land map");
        VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vci.image = L.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vk_check(vkCreateImageView(dev, &vci, nullptr, &L.view), "a land map's view");
        ii[k] = { sampler, L.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    }
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = VkDeviceSize(kN) * kN * 2 * sizeof(uint32_t);
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sci{};
    sci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(al, &bci, &sci, &g_work.stage, &g_work.stage_alloc, &info), "the land maps, staging");
    g_work.map = info.pMappedData;
    vkinit::one_time_submit(dev, queue, family, [&](VkCommandBuffer cb) {
        for (Land& L : g_land) vkinit::transition_image(cb, L.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = set; w.dstBinding = 90; w.descriptorCount = 3;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = ii;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
}

Made make(int which, glm::vec2 corner, float sea, uint32_t serial, bool home, std::shared_ptr<const land_lie::Map> old) {
    const float kStep = kSpec[which].step;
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
                row[i] = world_drawn_ground_height(corner.x + kStep * float(i), corner.y + kStep * float(j), sea, kSpec[which].octaves);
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
    made.px.resize(out->h.size() * (which == 0 ? 2 : 1));
    if (which == 0) {
        land_lie::make(out->h.data(), kN, kN, sea, out->lie);
        if (kOff) std::fill(out->lie.begin(), out->lie.end(), 0.0f);
        land_lie::loose(out->h.data(), out->lie.data(), kN, kN, sea, out->loose);
        for (size_t i = 0; i < out->h.size(); ++i) {
            float& l = out->loose[i];
            if (l > 0.0f) l *= land_lie::loose_room(corner.x + kStep * float(i % size_t(kN)), corner.y + kStep * float(i / size_t(kN)), out->h[i], sea, home);
            made.px[2 * i] = glm::packUnorm2x16({ (out->h[i] - kLow) / kSpan, 0.5f + 0.5f * out->lie[i] });
            made.px[2 * i + 1] = glm::packUnorm2x16({ l, 0.0f });
        }
    } else {
        for (size_t i = 0; i < out->h.size(); ++i) {
            const float h = out->h[i];
            made.px[i] = glm::packHalf2x16({ h, h - glm::unpackHalf2x16(glm::packHalf2x16({ h, 0.0f })).x });
        }
    }
    static const bool lg = std::getenv("VIBE_LOG_NF") != nullptr;
    if (lg) log::infof("[land] every %.0f m round (%.0f, %.0f): %d heights new, in %.0f ms", double(kStep), double(corner.x + kSpec[which].half()), double(corner.y + kSpec[which].half()), fresh.load(),
                       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    made.map = std::move(out);
    return made;
}
}  // namespace

float land_lie::loose_room(float x, float z, float h, float sea, bool home) {
    if (kNoLoose) return 0.0f;
    if (!home) return 1.0f;
    using namespace scarpet::land_rule;
    const float k = stonyStep(120.0f, 260.0f, std::max(std::abs(x), std::abs(z))) * (1.0f - 0.86f * stonyHeadland(x, z));
    return k > 0.0f && volcano::sample(x, z).weight > 0.02f ? 0.0f : k;
}

std::shared_ptr<const land_lie::Map> land_lie::round_eye() {
    std::lock_guard<std::mutex> lk(g_now_mu);
    return g_now;
}

namespace {
bool there(const Land& L) { return L.valid && L.serial == globe::chart_serial() && L.chart == &globe::current(); }
}  // namespace

glm::vec4 TerrainDataSys::land_map() const { return { g_land[0].corner, there(g_land[0]) ? 1.0f : 0.0f, 0.0f }; }

// The corners of the other two (1e9: not there - every place lies outside it then)
glm::vec4 TerrainDataSys::land_maps_more() const {
    const auto at = [](const Land& L) { return there(L) ? L.corner : glm::vec2(1e9f); };
    return { at(g_land[1]), at(g_land[2]) };
}

bool TerrainDataSys::land_map_here() const {
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    if (kOff || eye.y > kSpec[0].top) return true;
    const glm::vec4 m = land_map();
    return m.z > 0.5f && glm::distance(glm::vec2(eye.x, eye.z), glm::vec2(m) + kSpec[0].half()) < 2500.0f;
}

float TerrainDataSys::land_lie(float x, float z) const {
    // (the frame's thread alone changes g_now)
    return !kOff && g_now && land_map().z > 0.5f && g_now->covers(x, z, x, z) ? g_now->at(x, z) : 0.0f;
}

float TerrainDataSys::land_loose(float x, float z) const {
    return !kNoLoose && g_now && land_map().z > 0.5f && g_now->covers(x, z, x, z) ? g_now->loose_at(x, z) : 0.0f;
}

// The coordinates have shifted by whole tiles (charts.cpp globe_shift_history): the land is the same, the pictures move with it. 6400 m
// is a whole number of every picture's steps. What is being made just then was asked in the old coordinates: made again.
void TerrainDataSys::land_map_shift(glm::dvec2 s) {
    const uint32_t serial = globe::chart_serial();
    std::lock_guard<std::mutex> lk(g_now_mu);
    for (Land& L : g_land) {
        if (!L.valid || L.serial + 1 != serial) { L.valid = false; continue; }
        if (&L == &g_land[0]) g_now = nullptr;
        if (L.kept.use_count() != 1) L.kept = std::make_shared<land_lie::Map>(*L.kept);      // (a thread is still reading it)
        L.corner -= glm::vec2(s);
        L.kept->x0 = L.corner.x; L.kept->z0 = L.corner.y; L.kept->serial = serial;
        L.serial = serial;
        L.chart = &globe::current();
    }
    g_now = g_land[0].valid ? g_land[0].kept : nullptr;
}

void TerrainDataSys::land_map_poll() {
    Work& W = g_work;
    if (!eng.scene_desc_set_) return;
    if (!W.stage) land_make(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, eng.linear_sampler_, eng.scene_desc_set_);
    const globe::Chart* chart = &globe::current();
    const uint32_t serial = globe::chart_serial();
    if (W.job.valid()) {
        if (W.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Made m = W.job.get();
        if (W.chart != chart || W.serial != serial) return;      // (the coordinates have moved on meanwhile: made again)
        std::memcpy(W.map, m.px.data(), m.px.size() * sizeof(uint32_t));
        vmaFlushAllocation(eng.allocator_, W.stage_alloc, 0, VK_WHOLE_SIZE);
        Land& L = g_land[W.which];
        L.corner = { m.map->x0, m.map->z0 };
        L.kept = std::move(m.map);
        L.chart = chart;
        L.serial = serial;
        L.valid = true;
        W.upload = W.which;
        if (W.which == 0) {
            std::lock_guard<std::mutex> lk(g_now_mu);
            g_now = L.kept;
        }
    }
    if (W.upload >= 0 || int(eng.frame_number_) - W.uploaded < int(kFrameOverlap) + 2) return;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    for (int k = 0; k < 3; ++k) {
        const Spec& S = kSpec[k];
        const Land& L = g_land[k];
        if (eye.y > S.top) continue;
        const glm::vec2 e(eye.x, eye.z);
        const bool same = L.valid && L.chart == chart && L.serial == serial;
        if (same && glm::distance(e, L.corner + S.half()) < S.go) continue;
        const glm::vec2 corner = glm::round(e / S.snap) * S.snap - S.half();
        const bool overlap = same && std::abs(corner.x - L.corner.x) < 2.0f * S.half() && std::abs(corner.y - L.corner.y) < 2.0f * S.half();
        W.which = k;
        W.chart = chart;
        W.serial = serial;
        W.job = std::async(std::launch::async, make, k, corner, eng.rt_.water_level, serial, chart->home, std::shared_ptr<const land_lie::Map>(overlap ? L.kept : nullptr));
        return;
    }
}

void TerrainDataSys::land_map_upload(VkCommandBuffer cmd) {
    Work& W = g_work;
    if (W.upload < 0) return;
    const Land& L = g_land[W.upload];
    W.upload = -1;
    W.uploaded = int(eng.frame_number_);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy reg{};
    reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    reg.imageExtent = { uint32_t(kN), uint32_t(kN), 1 };
    vkCmdCopyBufferToImage(cmd, W.stage, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    vkinit::transition_image(cmd, L.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void TerrainDataSys::destroy_land_map() {
    if (g_work.job.valid()) g_work.job.wait();
    for (Land& L : g_land) {
        if (L.view) vkDestroyImageView(eng.device_, L.view, nullptr);
        if (L.image) vmaDestroyImage(eng.allocator_, L.image, L.alloc);
        L = Land{};
    }
    if (g_work.stage) vmaDestroyBuffer(eng.allocator_, g_work.stage, g_work.stage_alloc);
    g_work = Work{};
    std::lock_guard<std::mutex> lk(g_now_mu);
    g_now = nullptr;
}

}  // namespace vibe
