// The noise table as the card's picture (engine/noise_table.h; shaders/noise_table.glsl): half a megabyte, made once at start-up.
#include "engine/vk_engine.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/noise_table.h"
#include "engine/vk_initializers.h"

#include <cstring>

namespace vibe {

namespace {
struct Table { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VkImageView view = VK_NULL_HANDLE; };
Table g_table;
}  // namespace

void TerrainDataSys::init_noise_table() {
    if (g_table.view) return;
    constexpr uint32_t n = uint32_t(noise_table::kSide);
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R16_UNORM;
    ici.extent = { n, n, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &g_table.image, &g_table.alloc, nullptr), "noise table");
    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = g_table.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = ici.format;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &g_table.view), "noise table view");

    const std::vector<uint16_t> px = noise_table::pixels();
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = px.size() * sizeof(uint16_t);
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sci{};
    sci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    sci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_alloc = nullptr; VmaAllocationInfo info{};
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &sci, &stage, &stage_alloc, &info), "noise table, staging");
    std::memcpy(info.pMappedData, px.data(), size_t(bci.size));
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        vkinit::transition_image(cb, g_table.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy r{};
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        r.imageExtent = { n, n, 1 };
        vkCmdCopyBufferToImage(cb, stage, g_table.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        vkinit::transition_image(cb, g_table.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);

    const VkDescriptorImageInfo ii{ eng.texture_sampler_, g_table.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = eng.scene_desc_set_; w.dstBinding = noise_table::kBinding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
}

void TerrainDataSys::destroy_noise_table() {
    if (g_table.view) vkDestroyImageView(eng.device_, g_table.view, nullptr);
    if (g_table.image) vmaDestroyImage(eng.allocator_, g_table.image, g_table.alloc);
    g_table = {};
}

}  // namespace vibe
