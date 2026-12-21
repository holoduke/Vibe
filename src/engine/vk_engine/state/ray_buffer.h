#pragma once
#include "engine/vk_engine/internal.h"
#include <algorithm>
#include <cstddef>

namespace vibe::raybuf {
// Suballocations can have any base address. Align the device address
// itself and apply the same displacement to the mapped CPU pointer.
struct Buffer {
    VkBuffer buffer{};
    VmaAllocation allocation{};
    VkDeviceAddress address{};
    std::byte* mapped{};
    VkDeviceSize offset{};

    bool create(VkDevice device, VmaAllocator alloc, VkDeviceSize bytes, VkBufferUsageFlags usage,
                const char* name, bool host = false, VkDeviceSize alignment = 256,
                uint32_t graphics = 0, uint32_t compute = 0) {
        alignment = std::max<VkDeviceSize>(1, alignment);
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        ci.size = std::max<VkDeviceSize>(bytes,16) + alignment-1;
        const uint32_t families[] = {graphics,compute};
        if (graphics != compute) {
            ci.sharingMode = VK_SHARING_MODE_CONCURRENT;
            ci.pQueueFamilyIndices = families;
            ci.queueFamilyIndexCount = 2;
        }
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (host) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(alloc,&ci,&ai,&buffer,&allocation,&info) != VK_SUCCESS) return false;
        vmaSetAllocationName(alloc,allocation,name);
        const auto base = buffer_device_address(device,buffer);
        offset = (alignment - base % alignment) % alignment;
        address = base + offset;
        if (info.pMappedData) mapped = static_cast<std::byte*>(info.pMappedData) + offset;
        return base && (!host || mapped);
    }
    void flush(VmaAllocator alloc, VkDeviceSize bytes) const {
        vk_check(vmaFlushAllocation(alloc,allocation,offset,bytes),"flush ray build inputs");
    }
    void release(VmaAllocator alloc) {
        if (buffer) vmaDestroyBuffer(alloc,buffer,allocation);
        *this = {};
    }
};
} // namespace vibe::raybuf
