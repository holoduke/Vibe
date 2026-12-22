#pragma once
#include "partition_compute.h"
#include "engine/hit_geometry.h"
#include "engine/mesh.h"
#include "engine/vk_engine/state/ptlas.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/vk_engine/state/ray_buffer.h"

namespace vibe::ptlas {

// The descriptor is stable for the device lifetime. CPU inputs overlap by
// frame, but the live acceleration structure is only written on graphics
// between the previous frame's ray reads and this frame's reads.
struct Scene {
    VkPartitionedAccelerationStructureInstancesInputNV input{
        VK_STRUCTURE_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_INSTANCES_INPUT_NV};
    PFN_vkCmdBuildPartitionedAccelerationStructuresNV build{};
    raybuf::Buffer storage, scratch, uniform;
    void bind(VkDevice device, VmaAllocator alloc, VkAccelerationStructureKHR classic, const Mesh& plants) {
        const VkDeviceAddress value = active() ? address : as_device_address(device, classic);
        // Secondary forest rays use the same immutable vertices and indices
        // as the draw and BLAS. The first eight bytes serve all other passes.
        static_assert(sizeof(Vertex)==32 && offsetof(Vertex,uv)==24);
        const bool mesh = forest_omm::enabled && plants.vertex_buffer && plants.index_buffer;
        struct RayScene {
            VkDeviceAddress scene, crowns, vertices, indices;
            uint32_t vertex_count, index_count;
            VkDeviceAddress groves, hits, spare;
        };
        static_assert(sizeof(RayScene)==64);
        const RayScene rays{value, forest_omm::surface_address,
                            mesh ? buffer_device_address(device,plants.vertex_buffer) : 0,
                            mesh ? buffer_device_address(device,plants.index_buffer) : 0,
                            plants.vertex_count, mesh_index_capacity(plants), forest_omm::grove_address, hitgeo::g_address, 0};
        if (!value || !uniform.create(device, alloc, sizeof(rays), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                      "ray scene address", true, 1))
            throw std::runtime_error("Cannot bind ray scene address");
        std::memcpy(uniform.mapped, &rays, sizeof(rays));
        uniform.flush(alloc, sizeof(rays));
        binding = {uniform.buffer, uniform.offset, sizeof(rays)};
    }
    std::vector<raybuf::Buffer> streams;
    std::vector<Instance> list;
    Changes changes;
    PartitionCompute gpu;
    bool initialized = false;
    static constexpr uint32_t count_offset=PartitionDispatch::count_offset;
    static constexpr uint32_t writes_offset=PartitionDispatch::writes_offset;

    void release(VmaAllocator alloc) {
        address = 0;
        binding = {};
        gpu.release(alloc);
        uniform.release(alloc);
        for (auto& s : streams) s.release(alloc);
        storage.release(alloc);
        scratch.release(alloc);
        *this = Scene{};
    }

    bool init(VkDevice device, VmaAllocator alloc, uint32_t frames, uint32_t max_partitions) {
        auto sizes = reinterpret_cast<PFN_vkGetPartitionedAccelerationStructuresBuildSizesNV>(
            vkGetDeviceProcAddr(device, "vkGetPartitionedAccelerationStructuresBuildSizesNV"));
        build = reinterpret_cast<PFN_vkCmdBuildPartitionedAccelerationStructuresNV>(
            vkGetDeviceProcAddr(device, "vkCmdBuildPartitionedAccelerationStructuresNV"));
        input.instanceCount = capacity();
        input.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        input.partitionCount = changes.spatial.init(input.instanceCount, max_partitions, forest_omm::enabled);
        input.maxInstancePerPartitionCount = page_size;
        if (!sizes || !build || input.partitionCount > max_partitions) return false;
        VkAccelerationStructureBuildSizesInfoKHR size{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        sizes(device, &input, &size);
        bool ok = size.accelerationStructureSize && storage.create(device, alloc, size.accelerationStructureSize,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, "partitioned ray scene") &&
            scratch.create(device, alloc, std::max(size.buildScratchSize, size.updateScratchSize),
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "partition scratch");
        if (ok && forest_omm::enabled)
            gpu.init(device,alloc,frames,input.instanceCount,uint32_t(changes.spatial.bins.size()));
        streams.resize(frames);
        const auto bytes=gpu.pipeline ? input.instanceCount*(sizeof(Instance)+sizeof(uint64_t))
                                      : writes_offset+input.instanceCount*sizeof(Write);
        for (auto& s : streams) {
            ok = ok && s.create(device, alloc, bytes, gpu.pipeline ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT :
                VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, "partition inputs", true);
        }
        if (!ok) {
            release(alloc);
            return false;
        }
        list.resize(input.instanceCount);
        if (!gpu.pipeline) changes.previous.reserve(input.instanceCount);
        address = storage.address;
        log::infof("[ptlas] %u partitions, %u slots, %llu bytes", input.partitionCount, input.instanceCount,
                   static_cast<unsigned long long>(size.accelerationStructureSize));
        return true;
    }

    void queue(VmaAllocator alloc, uint32_t slot, uint32_t n, Ranges ranges, uint64_t frame) {
        auto& s = streams[slot];
        static const bool stats = std::getenv("VIBE_LOG_TLAS") != nullptr;
        if (gpu.pipeline) {
            auto& upload=gpu.frames[slot];
            upload={ranges,n};
            upload.pack(s.mapped,list.data(),changes.spatial.part_cells.data());
            if (upload.bytes()) s.flush(alloc,upload.bytes());
            if (stats && frame%120==0) log::infof("[ptlas] GPU edits for %u slots, %u input bytes",
                                                  n,uint32_t(upload.bytes()));
            return;
        }
        const uint32_t written = changes.collect({list.data(), n}, ranges,
            reinterpret_cast<Write*>(s.mapped + writes_offset));
        const VkBuildPartitionedAccelerationStructureIndirectCommandNV cmd{
            VK_PARTITIONED_ACCELERATION_STRUCTURE_OP_TYPE_WRITE_INSTANCE_NV,
            written, {s.address + writes_offset, sizeof(Write)}};
        const uint32_t count = written ? 1u : 0u;
        std::memcpy(s.mapped, &cmd, sizeof(cmd));
        std::memcpy(s.mapped + count_offset, &count, sizeof(count));
        s.flush(alloc, writes_offset + written*sizeof(Write));
        if (stats && frame%120 == 0) log::infof("[ptlas] %u writes for %u slots", written, n);
    }

    void publish(VkCommandBuffer cmd, int slot) {
        VkBuildPartitionedAccelerationStructureInfoNV info{
            VK_STRUCTURE_TYPE_BUILD_PARTITIONED_ACCELERATION_STRUCTURE_INFO_NV};
        info.input = input;
        info.srcAccelerationStructureData = initialized ? address : 0;
        info.dstAccelerationStructureData = address;
        info.scratchData = scratch.address;
        info.srcInfos = gpu.pipeline ? gpu.publish(cmd,slot,streams[slot].address) : streams[slot].address;
        info.srcInfosCount = info.srcInfos + count_offset;
        build(cmd, &info);
        initialized = true;
    }
};
inline Scene scene;
} // namespace vibe::ptlas
