#pragma once
// Build inputs for the leafy bank. Each atlas tile has one mask per
// triangular half shared across archetypes, each distant tree has six.
#include "engine/leaf_coverage.h"
#include "engine/log.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/vk_engine/state/ptlas.h"
#include "engine/vk_initializers.h"
#include "engine/forest_proxy.h"
#include <cstring>
#include <utility>

namespace vibe::forest_omm {

struct LeafLink {
    VkMicromapUsageEXT usage{};
    VkAccelerationStructureTrianglesOpacityMicromapEXT info{};
};

// Some drivers keep references into the built map. The bank retains that
// storage until after the last referencing tree BLAS has been destroyed.
struct ResidentMap {
    VkMicromapEXT map{};
    PFN_vkDestroyMicromapEXT destroy{};
    VkBuffer buffer{};
    VmaAllocation allocation{};
    void release(VkDevice device, VmaAllocator allocator) {
        if (map) destroy(device, map, nullptr);
        if (buffer) vmaDestroyBuffer(allocator, buffer, allocation);
        *this = {};
    }
};

class LeafMicromaps {
    struct Buffer {
        VkBuffer handle{};
        VmaAllocation allocation{};
    };
    VkDevice device;
    VmaAllocator allocator;
    Buffer input{}, scratch{}, storage{};
    VkMicromapEXT map{};
    PFN_vkDestroyMicromapEXT destroy{};
    VkDeviceAddress indices = 0, vertices = 0;
    std::vector<int> first;
    uint32_t capacity = 0, binary_base = 0;
    bool discardable = false;
    uint32_t families[2]{};

    bool allocate(Buffer& b, VkDeviceSize size, VkBufferUsageFlags usage, void** mapped = nullptr) {
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size = size;
        if ((usage & VK_BUFFER_USAGE_MICROMAP_STORAGE_BIT_EXT) && families[0] != families[1]) {
            ci.sharingMode = VK_SHARING_MODE_CONCURRENT;
            ci.queueFamilyIndexCount = 2;
            ci.pQueueFamilyIndices = families;
        }
        ci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (mapped) ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo allocation{};
        if (vmaCreateBuffer(allocator, &ci, &ai, &b.handle, &b.allocation, &allocation) != VK_SUCCESS) return false;
        vmaSetAllocationName(allocator, b.allocation, "leaf micromap build");
        if (mapped) *mapped = allocation.pMappedData;
        return !mapped || *mapped;
    }

public:
    LeafMicromaps(VkDevice d, VmaAllocator a) : device(d), allocator(a) {}
    LeafMicromaps(const LeafMicromaps&) = delete;
    LeafMicromaps& operator=(const LeafMicromaps&) = delete;
    ~LeafMicromaps() {
        if (map) destroy(device, map, nullptr);
        for (auto* b : {&input, &scratch, &storage})
            if (b->handle) vmaDestroyBuffer(allocator, b->handle, b->allocation);
    }

    const auto& crown_offsets() const { return first; }
    VkDeviceAddress micromap_address() const { return buffer_device_address(device, storage.handle); }
    VkDeviceAddress crown_vertices(uint32_t offset) const { return vertices + sizeof(glm::vec3)*3*offset; }

    void retain_if_needed(ResidentMap& resident) {
        if (!capacity || (discardable && !clusters)) return;
        resident = {map, destroy, storage.handle, storage.allocation};
        map = {};
        storage = {};
        capacity = 0;
    }

    bool build(const leaf_coverage::Bake& masks, uint32_t max_triangles,
               VkQueue queue, uint32_t family, uint32_t compute_family) {
        families[0] = family;
        families[1] = compute_family;
        if (masks.bytes.empty() || !max_triangles) return false;
        const auto sizes = reinterpret_cast<PFN_vkGetMicromapBuildSizesEXT>(vkGetDeviceProcAddr(device, "vkGetMicromapBuildSizesEXT"));
        const auto create = reinterpret_cast<PFN_vkCreateMicromapEXT>(vkGetDeviceProcAddr(device, "vkCreateMicromapEXT"));
        const auto build_maps = reinterpret_cast<PFN_vkCmdBuildMicromapsEXT>(vkGetDeviceProcAddr(device, "vkCmdBuildMicromapsEXT"));
        destroy = reinterpret_cast<PFN_vkDestroyMicromapEXT>(vkGetDeviceProcAddr(device, "vkDestroyMicromapEXT"));
        if (!sizes || !create || !destroy || !build_maps) return false;

        constexpr auto format = VK_OPACITY_MICROMAP_FORMAT_4_STATE_EXT;
        const auto crown_count = uint32_t(crowns.positions.size()/3);
        if (crowns.bytes.size() != size_t(crown_count)*masks.stride()) return false;
        // PTLAS uses flag 0x10 for explicit bounds. A second set of masks
        // encodes the distant binary decisions directly, without that flag.
        binary_base = ptlas::active() ? leaf_coverage::halves + crown_count : 0;
        const VkMicromapUsageEXT usage{leaf_coverage::halves + crown_count +
            (binary_base ? leaf_coverage::halves : 0u), level, format};
        VkMicromapBuildInfoEXT info{VK_STRUCTURE_TYPE_MICROMAP_BUILD_INFO_EXT};
        info.type = VK_MICROMAP_TYPE_OPACITY_MICROMAP_EXT;
        info.flags = VK_BUILD_MICROMAP_PREFER_FAST_TRACE_BIT_EXT;
        info.mode = VK_BUILD_MICROMAP_MODE_BUILD_EXT;
        info.usageCountsCount = 1;
        info.pUsageCounts = &usage;
        info.triangleArrayStride = sizeof(VkMicromapTriangleEXT);
        VkMicromapBuildSizesInfoEXT size{VK_STRUCTURE_TYPE_MICROMAP_BUILD_SIZES_INFO_EXT};
        sizes(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &info, &size);
        discardable = size.discardable == VK_TRUE;
        if (!size.micromapSize || !allocate(storage, size.micromapSize, VK_BUFFER_USAGE_MICROMAP_STORAGE_BIT_EXT)) return false;
        VkMicromapCreateInfoEXT ci{VK_STRUCTURE_TYPE_MICROMAP_CREATE_INFO_EXT};
        ci.type = info.type;
        ci.size = size.micromapSize;
        ci.buffer = storage.handle;
        if (create(device, &ci, nullptr, &map) != VK_SUCCESS) { map = {}; return false; }
        info.dstMicromap = map;
        if (!allocate(scratch, size.buildScratchSize + kAsScratchPad, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) return false;
        info.scratchData.deviceAddress = scratch_device_address(device, scratch.handle);

        // Align device addresses, not just offsets in a suballocation. The
        // repeated 0,1 index stream is shared. baseTriangle selects the species.
        std::vector<VkMicromapTriangleEXT> triangles(usage.count);
        for (uint32_t i=0; i<triangles.size(); ++i)
            triangles[i] = {i * masks.stride(), uint16_t(level), uint16_t(format)};
        const VkDeviceSize meta = (size_t(usage.count)*masks.stride() + 255) & ~VkDeviceSize(255);
        const VkDeviceSize points = meta + sizeof(VkMicromapTriangleEXT)*usage.count;
        const VkDeviceSize pairs = points + sizeof(glm::vec3)*crowns.positions.size();
        void* mapped = nullptr;
        if (!allocate(input, 256 + pairs + sizeof(uint32_t)*(max_triangles+CrownBake::triangles),
                      VK_BUFFER_USAGE_MICROMAP_BUILD_INPUT_READ_ONLY_BIT_EXT |
                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, &mapped)) return false;
        const VkDeviceAddress raw = buffer_device_address(device, input.handle);
        const VkDeviceAddress base = (raw + 255) & ~VkDeviceAddress(255);
        auto* p = static_cast<uint8_t*>(mapped) + (base - raw);
        std::memcpy(p, masks.bytes.data(), masks.bytes.size());
        if (binary_base) {
            uint8_t* binary = p + size_t(binary_base)*masks.stride();
            for (size_t i=0; i<masks.bytes.size(); ++i) binary[i] = masks.bytes[i] & 0x55u;
        }
        std::memcpy(p + meta, triangles.data(), points-meta);
        if (crown_count) {
            std::memcpy(p + masks.bytes.size(), crowns.bytes.data(), crowns.bytes.size());
            std::memcpy(p + points, crowns.positions.data(), pairs-points);
        }
        for (uint32_t i=0; i<max_triangles; ++i) {
            const uint32_t half = i & 1;
            std::memcpy(p + pairs + sizeof(half)*i, &half, sizeof(half));
        }
        // A shared 0..5 list selects the six consecutive masks of a crown.
        for (uint32_t i=0; i<CrownBake::triangles; ++i)
            std::memcpy(p + pairs + sizeof(i)*(max_triangles+i), &i, sizeof(i));
        if (vmaFlushAllocation(allocator, input.allocation, 0, VK_WHOLE_SIZE) != VK_SUCCESS) return false;
        info.data.deviceAddress = base;
        info.triangleArray.deviceAddress = base + meta;
        vkinit::one_time_submit(device, queue, family, [&](VkCommandBuffer cmd) {
            build_maps(cmd, 1, &info);
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_MICROMAP_BUILD_BIT_EXT;
            barrier.srcAccessMask = VK_ACCESS_2_MICROMAP_WRITE_BIT_EXT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
            barrier.dstAccessMask = VK_ACCESS_2_MICROMAP_READ_BIT_EXT;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.memoryBarrierCount = 1;
            dep.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(cmd, &dep);
        });
        capacity = max_triangles;
        indices = base + pairs;
        vertices = base + points;
        first = std::move(crowns.first);
        log::infof("[forest] %u leaf masks L%u, %zu bytes, %u empty, %u binary hits of %zu microtriangles, %u crown masks, %llu bytes %s",
                   leaf_coverage::halves, level, masks.bytes.size(), masks.holes, masks.covered, masks.bytes.size()*4, crown_count,
                   static_cast<unsigned long long>(size.micromapSize), discardable ? "temporary" : "resident");
        return true;
    }

    bool crown(LeafLink& link, VkAccelerationStructureGeometryTrianglesDataKHR& triangles, size_t tree) const {
        if (tree >= first.size() || first[tree] < 0) return false;
        const auto offset = uint32_t(first[tree]);
        link.usage = {CrownBake::triangles, level, VK_OPACITY_MICROMAP_FORMAT_4_STATE_EXT};
        auto& m = link.info;
        m.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_TRIANGLES_OPACITY_MICROMAP_EXT;
        m.micromap = map;
        m.indexType = VK_INDEX_TYPE_UINT32;
        m.indexBuffer.deviceAddress = indices + sizeof(uint32_t)*capacity;
        m.indexStride = sizeof(uint32_t);
        m.baseTriangle = leaf_coverage::halves + offset;
        m.usageCountsCount = 1;
        m.pUsageCounts = &link.usage;
        triangles.pNext = &m;
        triangles.vertexData.deviceAddress = crown_vertices(offset);
        triangles.vertexStride = sizeof(glm::vec3);
        triangles.maxVertex = 3*CrownBake::triangles-1;
        triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
        triangles.indexData.deviceAddress = 0;
        return true;
    }

    bool attach(LeafLink& link, VkAccelerationStructureGeometryTrianglesDataKHR& triangles,
                int cell, uint32_t count, bool distant) const {
        if (!count || count > capacity || count % 2 || unsigned(cell) >= leaf_coverage::cells) return false;
        link.usage = {count, level, VK_OPACITY_MICROMAP_FORMAT_4_STATE_EXT};
        auto& m = link.info;
        m.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_TRIANGLES_OPACITY_MICROMAP_EXT;
        m.micromap = map;
        m.indexType = VK_INDEX_TYPE_UINT32;
        m.indexBuffer.deviceAddress = indices;
        m.indexStride = sizeof(uint32_t);
        m.baseTriangle = 2 * uint32_t(cell) + (distant ? binary_base : 0u);
        m.usageCountsCount = 1;
        m.pUsageCounts = &link.usage;
        triangles.pNext = &m;
        return true;
    }
};
} // namespace vibe::forest_omm
