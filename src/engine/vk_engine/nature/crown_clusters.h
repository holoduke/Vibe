#pragma once
#include "engine/vk_engine/nature/leaf_micromaps.h"
#include "engine/vk_engine/state/ray_buffer.h"

namespace vibe::forest_omm {

// Build the distant silhouettes once per procedural archetype. One cluster
// contains the three crossed cards of one tree. Every placement shares that
// bottom level, including placements streamed in after the initial bake.
struct CrownClusters {
    raybuf::Buffer clusters, bottoms;
    std::vector<VkDeviceAddress> shapes;

    void release(VmaAllocator alloc) {
        shapes.clear();
        bottoms.release(alloc);
        clusters.release(alloc);
    }

    bool build(VkDevice device, VkPhysicalDevice physical, VmaAllocator alloc, VkQueue queue,
               uint32_t graphics, uint32_t compute, const LeafMicromaps& maps,
               VkBuildAccelerationStructureFlagsKHR access) {
        using Triangle = VkClusterAccelerationStructureBuildTriangleClusterInfoNV;
        using Bottom = VkClusterAccelerationStructureBuildClustersBottomLevelInfoNV;
        constexpr uint32_t nt = CrownBake::triangles, nv = 3*nt;
        const auto& first = maps.crown_offsets();
        const uint32_t n = uint32_t(std::count_if(first.begin(), first.end(), [](int i){ return i>=0; }));
        if (!n) return false;
        auto get_sizes = reinterpret_cast<PFN_vkGetClusterAccelerationStructureBuildSizesNV>(
            vkGetDeviceProcAddr(device, "vkGetClusterAccelerationStructureBuildSizesNV"));
        auto record = reinterpret_cast<PFN_vkCmdBuildClusterAccelerationStructureIndirectNV>(
            vkGetDeviceProcAddr(device, "vkCmdBuildClusterAccelerationStructureIndirectNV"));
        if (!get_sizes || !record) return false;
        VkPhysicalDeviceClusterAccelerationStructurePropertiesNV limits{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CLUSTER_ACCELERATION_STRUCTURE_PROPERTIES_NV};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        props.pNext = &limits;
        vkGetPhysicalDeviceProperties2(physical, &props);
        if (limits.maxTrianglesPerCluster < nt || limits.maxVerticesPerCluster < nv) return false;

        VkClusterAccelerationStructureTriangleClusterInputNV tri{
            VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_TRIANGLE_CLUSTER_INPUT_NV};
        tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        tri.maxClusterUniqueGeometryCount = 1;
        tri.maxClusterTriangleCount = nt;
        tri.maxClusterVertexCount = nv;
        tri.maxTotalTriangleCount = nt*n;
        tri.maxTotalVertexCount = nv*n;
        VkClusterAccelerationStructureClustersBottomLevelInputNV blas{
            VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_CLUSTERS_BOTTOM_LEVEL_INPUT_NV};
        blas.maxTotalClusterCount = n;
        blas.maxClusterCountPerAccelerationStructure = 1;
        VkClusterAccelerationStructureCommandsInfoNV a{VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_COMMANDS_INFO_NV};
        a.input.sType = VK_STRUCTURE_TYPE_CLUSTER_ACCELERATION_STRUCTURE_INPUT_INFO_NV;
        a.input.maxAccelerationStructureCount = n;
        a.input.opMode = VK_CLUSTER_ACCELERATION_STRUCTURE_OP_MODE_IMPLICIT_DESTINATIONS_NV;
        a.input.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR | access;
        auto b = a;
        a.input.flags |= VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_CLUSTER_OPACITY_MICROMAPS_BIT_NV;
        a.input.opType = VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_BUILD_TRIANGLE_CLUSTER_NV;
        a.input.opInput.pTriangleClusters = &tri;
        b.input.opType = VK_CLUSTER_ACCELERATION_STRUCTURE_OP_TYPE_BUILD_CLUSTERS_BOTTOM_LEVEL_NV;
        b.input.opInput.pClustersBottomLevel = &blas;
        VkAccelerationStructureBuildSizesInfoKHR sa{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR}, sb = sa;
        get_sizes(device, &a.input, &sa);
        get_sizes(device, &b.input, &sb);
        if (!sa.accelerationStructureSize || !sb.accelerationStructureSize) return false;

        // One startup submission. The first build writes the references
        // consumed by the second. Only the final array is read back by CPU.
        constexpr auto storage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
        constexpr auto inputs = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        constexpr auto ssbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        constexpr auto align = [](VkDeviceSize x){ return (x+255)&~VkDeviceSize(255); };
        const VkDeviceSize t = 256, u = align(t+n*sizeof(Triangle)), m = align(u+n*sizeof(Bottom));
        const VkDeviceSize bytes = m + n*nt*sizeof(uint32_t), refs = n*sizeof(VkDeviceAddress);
        raybuf::Buffer in, scratch, addresses;
        const auto cleanup = [&] {
            addresses.release(alloc);
            in.release(alloc);
            scratch.release(alloc);
        };
        if (!clusters.create(device, alloc, sa.accelerationStructureSize, storage, "crown clusters",
                             false, limits.clusterByteAlignment, graphics, compute) ||
            !bottoms.create(device, alloc, sb.accelerationStructureSize, storage, "crown cluster BLAS",
                            false, limits.clusterBottomLevelByteAlignment, graphics, compute) ||
            !scratch.create(device, alloc, std::max(sa.buildScratchSize, sb.buildScratchSize), ssbo,
                            "crown cluster scratch", false, limits.clusterScratchByteAlignment) ||
            !in.create(device, alloc, bytes, inputs | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, "cluster inputs", true) ||
            !addresses.create(device, alloc, 2*align(refs), ssbo | storage | inputs, "cluster addresses", true)) {
            cleanup();
            release(alloc);
            return false;
        }
        a.scratchData = b.scratchData = scratch.address;
        a.dstImplicitData = clusters.address;
        b.dstImplicitData = bottoms.address;
        a.srcInfosArray = {in.address+t, sizeof(Triangle), n*sizeof(Triangle)};
        b.srcInfosArray = {in.address+u, sizeof(Bottom), n*sizeof(Bottom)};
        a.srcInfosCount = b.srcInfosCount = in.address;
        a.dstAddressesArray = {addresses.address, sizeof(VkDeviceAddress), refs};
        b.dstAddressesArray = {addresses.address+align(refs), sizeof(VkDeviceAddress), refs};
        std::memcpy(in.mapped, &n, sizeof(n));
        uint32_t indices[nv];
        for (uint32_t j=0; j<nv; ++j) indices[j]=j;
        std::memcpy(in.mapped+64, indices, sizeof(indices));
        const VkDeviceAddress map = maps.micromap_address();
        uint32_t i = 0;
        for (const int offset : first) {
            if (offset < 0) continue;
            const auto omm = m + i*nt*sizeof(uint32_t);
            Triangle c{};
            c.triangleCount = nt;
            c.vertexCount = nv;
            c.indexType = c.opacityMicromapIndexType = VK_CLUSTER_ACCELERATION_STRUCTURE_INDEX_FORMAT_32BIT_NV;
            c.vertexBuffer = maps.crown_vertices(offset);
            c.indexBuffer = in.address+64;
            c.opacityMicromapArray = map;
            c.opacityMicromapIndexBuffer = in.address+omm;
            for (uint32_t j=0; j<nt; ++j) {
                const uint32_t idx = leaf_coverage::halves + offset + j;
                std::memcpy(in.mapped+omm+j*sizeof(idx), &idx, sizeof(idx));
            }
            const Bottom d{1, sizeof(VkDeviceAddress), addresses.address + i*sizeof(VkDeviceAddress)};
            std::memcpy(in.mapped+t+i*sizeof(c), &c, sizeof(c));
            std::memcpy(in.mapped+u+i*sizeof(d), &d, sizeof(d));
            ++i;
        }
        in.flush(alloc, bytes);
        vkinit::one_time_submit(device, queue, graphics, [&](VkCommandBuffer cmd) {
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
            barrier.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
            barrier.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR |
                                    VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.memoryBarrierCount = 1;
            dep.pMemoryBarriers = &barrier;
            record(cmd, &a);
            vkCmdPipelineBarrier2(cmd, &dep);
            record(cmd, &b);
            barrier.dstStageMask |= VK_PIPELINE_STAGE_2_HOST_BIT;
            barrier.dstAccessMask |= VK_ACCESS_2_HOST_READ_BIT;
            vkCmdPipelineBarrier2(cmd, &dep);
        });
        vk_check(vmaInvalidateAllocation(alloc, addresses.allocation, addresses.offset + align(refs), refs),
                 "cluster BLAS addresses");
        shapes.assign(first.size(), 0);
        i = 0;
        for (size_t j=0; j<first.size(); ++j) {
            if (first[j]<0) continue;
            auto& addr = shapes[j];
            std::memcpy(&addr, addresses.mapped+align(refs)+i++*sizeof(addr), sizeof(addr));
            if (addr < bottoms.address || addr-bottoms.address >= sb.accelerationStructureSize ||
                addr % limits.clusterBottomLevelByteAlignment) {
                cleanup();
                release(alloc);
                return false;
            }
        }
        cleanup();
        log::infof("[clas] %u procedural crowns, %u triangles, %llu bytes shared", n, nt*n,
                   static_cast<unsigned long long>(sa.accelerationStructureSize+sb.accelerationStructureSize));
        return true;
    }
};
inline CrownClusters crown_clusters;

} // namespace vibe::forest_omm
