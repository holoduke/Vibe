// trails_gpu.cpp - the walking trails' words for the shaders (engine/trails.h; shaders/trails.glsl): one buffer in GPU memory,
// written once at start-up; binding 84 of the scene set (the ground) and of the plants' placement (tuft_place.comp).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_initializers.h"
#include "engine/trails.h"

#include <algorithm>
#include <cstring>

namespace vibe {
namespace { VkBuffer g_buf = VK_NULL_HANDLE; VmaAllocation g_alloc = nullptr; }

VkBuffer GroundSys::trails_buffer() const { return g_buf; }

void GroundSys::init_trails() {
    const std::vector<uint32_t> w = trails::take_words();
    const VkDeviceSize bytes = std::max<VkDeviceSize>(w.size() * 4, 64);
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &g_buf, &g_alloc, nullptr), "trails buffer");
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_alloc = nullptr;
    if (!w.empty()) {
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &stage, &stage_alloc, &ai), "trails staging buffer");
        std::memcpy(ai.pMappedData, w.data(), w.size() * 4);
        vmaFlushAllocation(eng.allocator_, stage_alloc, 0, VK_WHOLE_SIZE);
    }
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        if (stage) { const VkBufferCopy cp{ 0, 0, bytes }; vkCmdCopyBuffer(cb, stage, g_buf, 1, &cp); }
        else vkCmdFillBuffer(cb, g_buf, 0, VK_WHOLE_SIZE, 0u);      // (no cells: no trail anywhere)
    });
    if (stage) vmaDestroyBuffer(eng.allocator_, stage, stage_alloc);
    VkDescriptorBufferInfo bi{ g_buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet s{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    s.dstSet = eng.scene_desc_set_; s.dstBinding = 84; s.descriptorCount = 1;
    s.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; s.pBufferInfo = &bi;
    vkUpdateDescriptorSets(eng.device_, 1, &s, 0, nullptr);
}

void GroundSys::destroy_trails() {
    if (g_buf) vmaDestroyBuffer(eng.allocator_, g_buf, g_alloc);
    g_buf = VK_NULL_HANDLE;
}
}  // namespace vibe
