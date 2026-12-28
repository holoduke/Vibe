// HOW FAR THE NEAREST ROCK IS, for the sea along the sea cliffs (2026-12-28): one small picture, scene binding 87, 0.5 m a texel over
// sea_cliffs::kRockMap, 0 .. 1 = 0 .. 8 m from what stands out of the water. The water shader lays the wash round every stack, ledge and
// block by it (terrain_rm_main_water.glsl); what the camera sees of a rock through the water ends at the rock's outline, and so did the foam.
// Drawn once, on a worker, when the coast has been placed (rock_formations.cpp place_coast). White - no rock anywhere - until then.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/vk_engine/state/rock_bake.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/mesh.h"
#include "engine/sea_cliffs.h"
#include "engine/vk_initializers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <future>
#include <vector>

namespace vibe {
namespace {
constexpr float kTexel = 0.5f, kFar = 8.0f;
constexpr int kNx = int(sea_cliffs::kRockMap[2] / kTexel), kNz = int(sea_cliffs::kRockMap[3] / kTexel);
std::future<std::vector<uint8_t>> g_job;
std::vector<uint8_t> g_map;                    // (kept: the spray asks where a wave runs into a rock - water/water_spray.cpp)

struct Item { const rockf::Lod* rock; glm::mat4 M; };

std::vector<uint8_t> measure(const std::vector<Item>& items, float sea) {
    constexpr float kNone = 1e6f;
    std::vector<float> d(size_t(kNx) * kNz, kNone);
    const auto at = [&](int x, int z) -> float& { return d[size_t(z) * kNx + size_t(x)]; };
    for (const Item& it : items) {
        const game::LevelMesh m = it.rock->whole();
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
            glm::vec3 p[3];
            for (int k = 0; k < 3; ++k) {
                p[k] = glm::vec3(it.M * glm::vec4(m.verts[m.idx[t + k]].p, 1.0f));
                p[k].x = (p[k].x - sea_cliffs::kRockMap[0]) / kTexel; p[k].z = (p[k].z - sea_cliffs::kRockMap[1]) / kTexel;
            }
            if (std::max({ p[0].y, p[1].y, p[2].y }) < sea) continue;
            const float area = (p[1].x - p[0].x) * (p[2].z - p[0].z) - (p[2].x - p[0].x) * (p[1].z - p[0].z);
            if (std::abs(area) < 1e-6f) continue;
            const int x0 = std::max(0, int(std::min({ p[0].x, p[1].x, p[2].x }))), x1 = std::min(kNx - 1, int(std::max({ p[0].x, p[1].x, p[2].x })));
            const int z0 = std::max(0, int(std::min({ p[0].z, p[1].z, p[2].z }))), z1 = std::min(kNz - 1, int(std::max({ p[0].z, p[1].z, p[2].z })));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const float px = float(x) + 0.5f, pz = float(z) + 0.5f;
                    const float a = ((p[1].x - px) * (p[2].z - pz) - (p[2].x - px) * (p[1].z - pz)) / area;
                    const float b = ((p[2].x - px) * (p[0].z - pz) - (p[0].x - px) * (p[2].z - pz)) / area, c = 1.0f - a - b;
                    if (std::min({ a, b, c }) < -0.05f || a * p[0].y + b * p[1].y + c * p[2].y < sea) continue;
                    at(x, z) = 0.0f;
                }
        }
    }
    // the distance: there and back, over the eight neighbours
    const auto step = [&](int x, int z, int dx, int dz, float w) {
        const int a = x + dx, b = z + dz;
        if (a >= 0 && b >= 0 && a < kNx && b < kNz) at(x, z) = std::min(at(x, z), at(a, b) + w);
    };
    constexpr float s = kTexel, g = kTexel * 1.41421f;
    for (int z = 0; z < kNz; ++z) {
        for (int x = 0; x < kNx; ++x) { step(x, z, -1, 0, s); step(x, z, 0, -1, s); step(x, z, -1, -1, g); step(x, z, 1, -1, g); }
        for (int x = kNx; x-- > 0;) step(x, z, 1, 0, s);
    }
    for (int z = kNz; z-- > 0;) {
        for (int x = kNx; x-- > 0;) { step(x, z, 1, 0, s); step(x, z, 0, 1, s); step(x, z, 1, 1, g); step(x, z, -1, 1, g); }
        for (int x = 0; x < kNx; ++x) step(x, z, -1, 0, s);
    }
    std::vector<uint8_t> out(d.size());
    for (size_t i = 0; i < d.size(); ++i) out[i] = uint8_t(std::lround(255.0f * std::min(d[i] / kFar, 1.0f)));
    return out;
}

void barrier(VkCommandBuffer cb, VkImage im, VkImageLayout from, VkImageLayout to) {
    const bool in = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b.srcAccessMask = in ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = in ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cb, in ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
                         in ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
}  // namespace

void RocksSys::init_sea_rocks() {
    RockBakeState& B = *eng.rock_bake_;
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = VK_FORMAT_R8_UNORM;
    ici.extent = { uint32_t(kNx), uint32_t(kNz), 1 };
    ici.mipLevels = ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &B.sea_image, &B.sea_alloc, nullptr), "sea rocks");
    vmaSetAllocationName(eng.allocator_, B.sea_alloc, "sea: how far the nearest rock is");
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = B.sea_image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &B.sea_view), "sea rocks' view");
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;      // (outside the map: no rock)
    si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    vk_check(vkCreateSampler(eng.device_, &si, nullptr, &B.sea_sampler), "sea rocks' sampler");
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        barrier(cb, B.sea_image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkClearColorValue white{ { 1.0f, 1.0f, 1.0f, 1.0f } };
        vkCmdClearColorImage(cb, B.sea_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &white, 1, &vci.subresourceRange);
        barrier(cb, B.sea_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    VkDescriptorImageInfo ii{ B.sea_sampler, B.sea_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = eng.scene_desc_set_; w.dstBinding = 87; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
}

// (once, after rockf::place: the kits and the coast's pieces stay as they are from then on)
void RocksSys::sea_rocks_draw(float sea) {
    if (!eng.rock_bake_ || !eng.rock_bake_->sea_image || g_job.valid()) return;
    std::vector<Item> items;
    for (const rockf::Inst& in : rockf::instances())
        if (in.why == 6 && in.piece >= 0 && in.hi.y > sea) items.push_back({ &rockf::kit()[size_t(in.piece)].lod[1], rockf::transform(in) });
    if (items.empty()) return;
    g_job = std::async(std::launch::async, [items = std::move(items), sea]() { jobs::Background bg; return measure(items, sea); });
}

void RocksSys::sea_rocks_poll() {
    if (!g_job.valid() || g_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    g_map = g_job.get();
    const std::vector<uint8_t>& px = g_map;
    RockBakeState& B = *eng.rock_bake_;
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = px.size(); bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo bac{};
    bac.usage = VMA_MEMORY_USAGE_AUTO;
    bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation sa = nullptr; VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &sa, &info), "sea rocks' staging");
    std::memcpy(info.pMappedData, px.data(), px.size());
    vmaFlushAllocation(eng.allocator_, sa, 0, VK_WHOLE_SIZE);
    VmaAllocator al = eng.allocator_;
    gpu_async_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        barrier(cb, B.sea_image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy r{};
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.imageExtent = { uint32_t(kNx), uint32_t(kNz), 1 };
        vkCmdCopyBufferToImage(cb, stage, B.sea_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        barrier(cb, B.sea_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }, [al, stage, sa]() { vmaDestroyBuffer(al, stage, sa); });
    log::infof("[rocks] the wash round the sea cliffs' rocks: %d x %d", kNx, kNz);
}

float RocksSys::sea_rock_gap(float x, float z) const {
    const int i = int(std::floor((x - sea_cliffs::kRockMap[0]) / kTexel)), k = int(std::floor((z - sea_cliffs::kRockMap[1]) / kTexel));
    if (g_map.empty() || i < 0 || k < 0 || i >= kNx || k >= kNz) return kFar;
    return float(g_map[size_t(k) * kNx + size_t(i)]) * (kFar / 255.0f);
}

void RocksSys::destroy_sea_rocks() {
    if (g_job.valid()) g_job.wait();
    RockBakeState& B = *eng.rock_bake_;
    if (B.sea_sampler) vkDestroySampler(eng.device_, B.sea_sampler, nullptr);
    if (B.sea_view) vkDestroyImageView(eng.device_, B.sea_view, nullptr);
    if (B.sea_image) vmaDestroyImage(eng.allocator_, B.sea_image, B.sea_alloc);
}

} // namespace vibe
