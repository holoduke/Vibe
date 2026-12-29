// fine_ground.cpp - THE GROUND'S FINE HEIGHTS ROUND THE EYE, for the small stones (tuft_place.comp fine_ground, binding 85 of the
// plants' set). (2026-12-28, the owner: "Put more smaller stones in the areas with no grass".)
//
// The placement reads heights 1 m apart (half a metre in the home tile), without the land formula's fine octaves. The ground is drawn with them, as a mesh with a
// vertex every 25 cm within 32 m (terrain_patches.cpp): on a rough hill it lies 13 cm higher on average and up to 30 cm, by a
// different amount at every step. Pebbles of 2 - 10 cm lay under it, nine in ten. Here is what is missing at those very
// vertices: the drawn height less the straight line between the 1 m samples, 80 x 80 m round the eye. Worked out on a background
// thread; when the eye has moved 7 m only the strip that came into the window is new (some 15 ms of one thread, nothing while standing or flying).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_initializers.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/terrain.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <future>

namespace vibe {
namespace {
constexpr int   kSide = 321, kPerM = 4, kMetres = (kSide - 1) / kPerM;      // (tuft_place.comp kFineSide: keep in step)
constexpr float kHalf = 0.5f * float(kMetres), kMove = 7.0f, kHigh = 32.0f;
struct Head { float x, z, on, pad; };
struct FineGround {
    VkBuffer      buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    std::future<std::vector<float>> job;
    std::vector<float>  h;                    // the window in use, rows along x
    glm::vec2           org{ 0.0f }, job_org{ 0.0f };
    const globe::Chart* chart = nullptr;
    const globe::Chart* job_chart = nullptr;
    bool                valid = false, stale = false;      // stale: the ground under the window has changed
} F;

// `tile_per_m`: how many samples a metre the home tile's height map has (0: another chart). The offset is laid on the line between
// the samples the card reads, so it must be taken from that very line. Taken from the 1 m line in the tile, whose map has a
// sample every half metre, a bend was counted twice: stones hung a metre over the lip of the quarry's benches (2026-12-29).
std::vector<float> make(glm::vec2 org, glm::vec2 old_org, std::vector<float> old, Road road, float wl, int octaves, int tile_per_m) {
    std::vector<float> out(size_t(kSide) * kSide);
    std::vector<float> coarse(out.size(), NAN);
    const auto sample = [&](int i, int j) {      // (at a point of the window)
        float& c = coarse[size_t(j) * kSide + size_t(i)];
        if (std::isnan(c)) c = world_drawn_ground_height(org.x + float(i) / kPerM, org.y + float(j) / kPerM, wl, 9);
        return c;
    };
    const int sx = int(std::lround((org.x - old_org.x) * kPerM)), sz = int(std::lround((org.y - old_org.y) * kPerM));
    for (int j = 0; j < kSide; ++j)
        for (int i = 0; i < kSide; ++i) {
            float& o = out[size_t(j) * kSide + size_t(i)];
            if (!old.empty() && i + sx >= 0 && i + sx < kSide && j + sz >= 0 && j + sz < kSide) { o = old[size_t(j + sz) * kSide + size_t(i + sx)]; continue; }
            const float x = org.x + float(i) / kPerM, z = org.y + float(j) / kPerM;
            const bool  tile = tile_per_m > 0 && std::max(std::abs(x), std::abs(z)) <= 1024.0f;      // (tuft_place.comp: home_map; the near ground's bake beyond has a sample a metre)
            const int   n = tile ? std::max(kPerM / tile_per_m, 1) : kPerM;
            const int   a = std::min(i / n, (kSide - 1) / n - 1) * n, b = std::min(j / n, (kSide - 1) / n - 1) * n;
            const float u = float(i - a) / float(n), v = float(j - b) / float(n);
            const float line = glm::mix(glm::mix(sample(a, b), sample(a + n, b), u), glm::mix(sample(a, b + n), sample(a + n, b + n), u), v);
            o = world_drawn_ground_height(x, z, wl, octaves) - line;
            // (the castle's lane is drawn from the height map alone: terrain_rm_heightfield.glsl rm_patch_height)
            if (!road.empty()) o *= glm::smoothstep(road.half_width, road.half_width + 0.9f, road.distance(x, z));
        }
    return out;
}
}  // namespace

VkBuffer GroundSys::fine_ground_buffer() const { return F.buf; }

void GroundSys::init_fine_ground() {
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = sizeof(Head) + sizeof(float) * kSide * kSide;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &F.buf, &F.alloc, nullptr), "fine ground buffer");
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) { vkCmdFillBuffer(cb, F.buf, 0, VK_WHOLE_SIZE, 0u); });
}

void GroundSys::destroy_fine_ground() {
    if (F.job.valid()) F.job.wait();
    if (F.buf) vmaDestroyBuffer(eng.allocator_, F.buf, F.alloc);
    F = FineGround{};
}

void GroundSys::fine_ground_changed(glm::vec2 c, float radius) {
    const glm::vec2 q = glm::max(glm::abs(c - (F.org + kHalf)) - kHalf, glm::vec2(0.0f)), p = glm::max(glm::abs(c - (F.job_org + kHalf)) - kHalf, glm::vec2(0.0f));
    if (glm::length(q) < radius || (F.job.valid() && glm::length(p) < radius)) F.stale = true;
}

// Before the plants' placement is dispatched, in the frame's command buffer; the home chart only (the placement's own rule).
void GroundSys::fine_ground_frame(VkCommandBuffer cmd, glm::vec3 eye) {
    static const bool off = std::getenv("VIBE_NO_FINE_GROUND") != nullptr;      // VIBE_NO_FINE_GROUND=1: the small stones stand on the 1 m heights alone, most of them under the drawn ground on rough hills (to compare)
    if (off || !F.buf) return;
    const globe::Chart* here = &globe::current();
    const float wl = eng.rt_.water_level;
    const glm::vec2 e2(eye.x, eye.z);
    const bool cut = eng.sys<StorySys>().story_cut_now();
    if (F.chart != here) F.valid = false;
    if (!F.job.valid()) {
        const bool wanted = !F.valid || F.stale || glm::distance(e2, F.org + kHalf) > kMove;
        if (!wanted || eye.y - world_drawn_ground_height(eye.x, eye.z, wl, 9) > kHigh) return;
        F.job_org = glm::round(e2) - kHalf;
        F.job_chart = here;
        std::vector<float> old;
        if (F.valid && !F.stale) old = F.h;
        F.stale = false;
        Road road;
        const Road& r = eng.castle_road_;
        if (!r.empty() && r.bb_max.x > F.job_org.x - 9.0f && r.bb_min.x < F.job_org.x + float(kMetres) + 9.0f && r.bb_max.y > F.job_org.y - 9.0f && r.bb_min.y < F.job_org.y + float(kMetres) + 9.0f) road = r;
        const int octaves = std::clamp(eng.rt_.terrain_raymarch_octaves, 9, 24);
        const int tile_per_m = here->home ? std::max(int(std::lround(1.0f / eng.terrain_data_.cell)), 1) : 0;
        F.job = std::async(std::launch::async, [org = F.job_org, old_org = F.org, old = std::move(old), road = std::move(road), wl, octaves, tile_per_m]() mutable {
            jobs::LowPriority low;
            return make(org, old_org, std::move(old), std::move(road), wl, octaves, tile_per_m);
        });
        if (cut) F.job.wait();      // (a film's cut hides one long frame: veg_stream.cpp wv_nf_poll)
    }
    if (F.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    F.h = F.job.get();
    if (F.job_chart != here) return;
    F.org = F.job_org; F.chart = here; F.valid = true;
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = sizeof(Head) + F.h.size() * sizeof(float);
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_alloc = nullptr; VmaAllocationInfo ai{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &stage, &stage_alloc, &ai), "fine ground staging");
    const Head head{ F.org.x, F.org.y, 1.0f, 0.0f };
    std::memcpy(ai.pMappedData, &head, sizeof(head));
    std::memcpy(static_cast<char*>(ai.pMappedData) + sizeof(head), F.h.data(), F.h.size() * sizeof(float));
    vmaFlushAllocation(eng.allocator_, stage_alloc, 0, VK_WHOLE_SIZE);
    VkMemoryBarrier b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
    b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT; b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    const VkBufferCopy cp{ 0, 0, bci.size };
    vkCmdCopyBuffer(cmd, stage, F.buf, 1, &cp);
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    eng.retire_buffer(stage, stage_alloc);
}
}  // namespace vibe
