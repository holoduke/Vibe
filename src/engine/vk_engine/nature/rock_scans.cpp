// THE PHOTOGRAPHS OF THE SCANNED CLIFF WALLS (engine/cliff_assets.h; made by tools/rocks/make_scan_cliffs.py) on the GPU: two array
// textures, scene bindings 85 (colour, BC1 sRGB) and 86 (the scan's fine normal, BC5), read by shaders/rock_breaker.glsl rk_scan.
// The form, the levels and the collision are the kit's as for every rock (rock_formations.cpp), the small bake's height, occlusion
// and tops rock_bake.cpp's; these two are what makes the wall a photograph from a few metres on.
//
// The file (kScanPhoto): "RKP1", then size, mips, layers, pieces, pieces with a layer of their own (u32), then every layer's colour,
// mip by mip, then every layer's normal. The last kScanSmall + kScanBlocks pieces lie four to a layer. After the walls' layers come the
// small stones' picture, the mountains' ground, the boulders' own (kBoulderPhoto) and the faces cut for a road (kCutPhoto).
// Without the file, or without the formats, gfx.scan says there are none and the walls wear the tiling rock scan.
//   VIBE_NO_ROCK_SCANS=1   without them, to compare
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/rock_bake.h"
#include "engine/cliff_assets.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"

#include <cstdlib>
#include <cstring>
#include <vector>

namespace vibe {

void RocksSys::init_rock_scans(int first, int n) {
    RockBakeState& B = *eng.rock_bake_;
    B.scan = glm::vec4(0.0f);
    const VkFormat fmt[2] = { VK_FORMAT_BC1_RGB_SRGB_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK };
    const VkDeviceSize block[2] = { 8, 16 };
    bool ok = n > 0 && !std::getenv("VIBE_NO_ROCK_SCANS");
    for (VkFormat f : fmt) {
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(eng.physical_device_, f, &fp);
        ok = ok && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
    }
    std::vector<uint8_t> bytes;
    uint32_t h[5] = {};                                    // size, mips, layers, pieces, own
    const auto side = [&](uint32_t m) { return std::max<uint32_t>(h[0] >> m, 4u); };
    const auto level = [&](int k, uint32_t m) { return VkDeviceSize(side(m) / 4) * (side(m) / 4) * block[k]; };
    VkDeviceSize per[2] = {};
    if (ok) {
        ok = segpack::read_file_or_packed(rockf::kScanPhoto, bytes) && bytes.size() > 24 && std::memcmp(bytes.data(), "RKP1", 4) == 0;
        if (ok) std::memcpy(h, bytes.data() + 4, sizeof(h));
        ok = ok && h[0] >= 256 && h[0] <= 4096 && (h[0] & (h[0] - 1)) == 0 && h[1] >= 1 && (h[0] >> (h[1] - 1)) >= 4 && h[2] >= 1 && h[2] <= 64 &&
             int(h[3]) == n && h[4] <= h[3] && h[4] + (h[3] - h[4] + 3) / 4 == h[2];
        for (int k = 0; ok && k < 2; ++k) for (uint32_t m = 0; m < h[1]; ++m) per[k] += level(k, m);
        ok = ok && bytes.size() == 24 + VkDeviceSize(h[2]) * (per[0] + per[1]);
        if (!ok) log::warnf("[rocks] %s missing or not understood - the cliff walls have no photographs (tools/rocks/make_scan_cliffs.py makes it)", rockf::kScanPhoto);
    }
    // The small stones' picture, the mountains' ground and the boulders' pictures: more layers of the same size and formats; plain grey without the file.
    static constexpr int kMore = 4;
    static constexpr uint32_t kBoulderLayers = uint32_t(rockf::kBoulderOwn + (rockf::kBoulders - rockf::kBoulderOwn + 3) / 4);
    static constexpr struct { const char* file; const char* without; uint32_t layers; } kLayer[kMore] = {
        { rockf::kStonePhoto, "the small stones are plain (tools/rocks/make_stones.py makes it)", 1 }, { rockf::kFacePhoto, "the mountains' steep ground is plain (tools/rocks/mountain_face.py makes it)", 1 },
        { rockf::kBoulderPhoto, "the boulders are plain (tools/rocks/scan_boulders.py makes it)", kBoulderLayers },
        { rockf::kCutPhoto, "the rock cut for a road is plain (tools/rocks/cut_faces.py makes it)", uint32_t(rockf::kCutPhotos) } };
    std::vector<uint8_t> more[kMore];
    for (int i = 0; ok && i < kMore; ++i) {
        std::vector<uint8_t>& p = more[i];
        uint32_t g[5] = {};
        const VkDeviceSize colour = per[0] * kLayer[i].layers, all = colour + per[1] * kLayer[i].layers;
        const bool there = segpack::read_file_or_packed(kLayer[i].file, p) && p.size() == 24 + all && std::memcmp(p.data(), "RKP1", 4) == 0;
        if (there) std::memcpy(g, p.data() + 4, sizeof(g));
        if (!there || g[0] != h[0] || g[1] != h[1] || g[2] != kLayer[i].layers) {
            log::warnf("[rocks] %s missing or not understood - %s", kLayer[i].file, kLayer[i].without);
            p.assign(size_t(24 + all), 0);
            for (VkDeviceSize b = 24; b < 24 + colour; b += 8) { p[b] = p[b + 2] = 0x10; p[b + 1] = p[b + 3] = 0x84; }
            for (VkDeviceSize b = 24 + colour; b < p.size(); b += 8) p[b] = p[b + 1] = 128;
        }
    }
    uint32_t layers = h[2];
    for (const auto& l : kLayer) layers += l.layers;
    // (a card with less than 6 GB for the game does without the largest level, as the bakes do: rock_bake.cpp)
    uint32_t skip = 0;
    if (ok && h[1] > 1) {
        const VkPhysicalDeviceMemoryProperties* mp = nullptr;
        vmaGetMemoryProperties(eng.allocator_, &mp);
        VmaBudget bud[VK_MAX_MEMORY_HEAPS]{};
        vmaGetHeapBudgets(eng.allocator_, bud);
        double budget = 0.0;
        for (uint32_t i = 0; i < mp->memoryHeapCount; ++i)
            if (mp->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) budget += double(bud[i].budget);
        if (const char* e = std::getenv("VIBE_ROCK_BAKE_HALF")) skip = std::atoi(e) != 0;
        else skip = budget > 0.0 && budget < 6.0 * 1073741824.0;
    }
    VkDeviceSize held = 0;
    for (int k = 0; ok && k < 2; ++k) {
        const uint32_t mips = h[1] - skip;
        VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = fmt[k];
        ici.extent = { side(skip), side(skip), 1 };
        ici.mipLevels = mips;
        ici.arrayLayers = layers;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &B.scan_image[k], &B.scan_alloc[k], nullptr), "cliff photographs");
        vmaSetAllocationName(eng.allocator_, B.scan_alloc[k], k ? "cliff walls: fine normals" : "cliff walls: photographs");
        VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vci.image = B.scan_image[k];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vci.format = fmt[k];
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &B.scan_view[k]), "cliff photographs' view");
        // the upload: one staging buffer, a copy per layer and mip
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = per[k] * layers;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        VmaAllocationCreateInfo bac{};
        bac.usage = VMA_MEMORY_USAGE_AUTO;
        bac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VkBuffer stage = VK_NULL_HANDLE; VmaAllocation sa = nullptr; VmaAllocationInfo info{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &bac, &stage, &sa, &info), "cliff photographs' staging");
        std::memcpy(info.pMappedData, bytes.data() + 24 + (k ? per[0] * h[2] : 0), size_t(per[k] * h[2]));
        uint8_t* to = static_cast<uint8_t*>(info.pMappedData) + per[k] * h[2];
        for (int i = 0; i < kMore; ++i) {
            const VkDeviceSize n = per[k] * kLayer[i].layers;
            std::memcpy(to, more[i].data() + 24 + (k ? per[0] * kLayer[i].layers : 0), size_t(n));
            to += n;
        }
        vmaFlushAllocation(eng.allocator_, sa, 0, VK_WHOLE_SIZE);
        std::vector<VkBufferImageCopy> regs;
        VkDeviceSize off = 0;
        for (uint32_t l = 0; l < layers; ++l)
            for (uint32_t m = 0; m < h[1]; ++m) {
                if (m >= skip) {
                    VkBufferImageCopy r{};
                    r.bufferOffset = off;
                    r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m - skip, l, 1 };
                    r.imageExtent = { side(m), side(m), 1 };
                    regs.push_back(r);
                    held += level(k, m);
                }
                off += level(k, m);
            }
        vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
            VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = B.scan_image[k];
            b.subresourceRange = vci.subresourceRange;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            vkCmdCopyBufferToImage(cb, stage, B.scan_image[k], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(regs.size()), regs.data());
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        });
        vmaDestroyBuffer(eng.allocator_, stage, sa);
    }
    if (ok) {
        VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.anisotropyEnable = VK_TRUE;
        si.maxAnisotropy = 8.0f;                           // (a wall is mostly seen along itself)
        si.maxLod = VK_LOD_CLAMP_NONE;
        vk_check(vkCreateSampler(eng.device_, &si, nullptr, &B.scan_sampler), "cliff photographs' sampler");
        B.scan = glm::vec4(float(first), float(n), float(h[4]), float(side(skip)));
        log::infof("[rocks] the scanned rocks' photographs: %u wall pieces from %d on; with the small stones', the mountains' and the boulders' %u layers of %u (%.1f MB)", h[3], first, layers, side(skip), double(held) / (1024.0 * 1024.0));
    }
    // (always written: without the photographs the bake's own array, never read then)
    for (int k = 0; k < 2; ++k) {
        VkDescriptorImageInfo ii{ B.scan_view[k] ? B.scan_sampler : B.sampler, B.scan_view[k] ? B.scan_view[k] : B.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = eng.scene_desc_set_; w.dstBinding = 85 + uint32_t(k); w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    }
}

glm::vec4 RocksSys::rock_scan_block() const { return eng.rock_bake_ ? eng.rock_bake_->scan : glm::vec4(0.0f); }

void RocksSys::destroy_rock_scans() {
    RockBakeState& B = *eng.rock_bake_;
    for (int k = 0; k < 2; ++k) {
        if (B.scan_view[k]) vkDestroyImageView(eng.device_, B.scan_view[k], nullptr);
        if (B.scan_image[k]) vmaDestroyImage(eng.allocator_, B.scan_image[k], B.scan_alloc[k]);
    }
    if (B.scan_sampler) vkDestroySampler(eng.device_, B.scan_sampler, nullptr);
}

} // namespace vibe
