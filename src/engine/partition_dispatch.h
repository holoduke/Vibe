#pragma once
#include "scene_partitions.h"
#include <cstddef>

namespace vibe::ptlas {

// ABI of forest_partitions.comp. Input is a dense list of 64-byte instances
// followed by the world-space cells of just the mesh-parts range.
struct PartitionFrame {
    Ranges ranges{};
    uint32_t size{};
    PartitionFrame()=default;
    PartitionFrame(Ranges r,uint32_t n) : size(n) {
        // A truncated range can end before the original start of its section.
        // Bound both the host copy and shader indices before taking differences.
        ranges.static_end=std::min(n,r.static_end);
        ranges.vegetation_end=std::clamp(r.vegetation_end,ranges.static_end,n);
        ranges.props_end=std::clamp(r.props_end,ranges.vegetation_end,n);
        ranges.parts_end=std::clamp(r.parts_end,ranges.props_end,n);
    }
    VkDeviceSize cell_offset() const { return VkDeviceSize(size)*sizeof(Instance); }
    VkDeviceSize bytes() const { return cell_offset()+(ranges.parts_end-ranges.props_end)*sizeof(uint64_t); }
    void pack(std::byte* dst, const Instance* list, const uint64_t* cells) const {
        if (size) std::memcpy(dst,list,cell_offset());
        if (ranges.parts_end>ranges.props_end)
            std::memcpy(dst+cell_offset(),cells+ranges.props_end,bytes()-cell_offset());
    }
};

struct PartitionDispatch {
    static constexpr uint32_t count_offset=64, writes_offset=256;
    static constexpr uint32_t histogram_bytes=Spatial::levels*Spatial::buckets*sizeof(uint32_t);
    struct Push {
        VkDeviceAddress src, parts, history, table, dst, writes;
        Ranges ranges;
        uint32_t size, previous, first, bins, phase;
    };
    static_assert(page_size==512 && histogram_bytes==12288);
    static_assert(offsetof(Push,phase)==80 && sizeof(Instance)==64 && sizeof(Write)==104);
    static_assert(offsetof(Write,instanceID)==72 && offsetof(Write,instanceIndex)==88 &&
                  offsetof(Write,accelerationStructure)==96);
    static_assert(VK_PARTITIONED_ACCELERATION_STRUCTURE_OP_TYPE_WRITE_INSTANCE_NV==0);
    static_assert(sizeof(VkBuildPartitionedAccelerationStructureIndirectCommandNV)==24);
    uint32_t capacity, bins;
    VkDeviceSize history_offset() const { return (histogram_bytes+bins*8u+15u)&~15u; }
    VkDeviceSize edits_offset() const { return (history_offset()+capacity*80u+255u)&~VkDeviceSize(255); }
    VkDeviceSize bytes() const { return edits_offset()+writes_offset+capacity*sizeof(Write); }
    Push params(VkDeviceAddress upload,VkDeviceAddress work,PartitionFrame frame,uint32_t previous) const {
        return {upload,upload+frame.cell_offset(),work+history_offset(),work,work+edits_offset(),
                work+edits_offset()+writes_offset,frame.ranges,frame.size,previous,2*page_count(capacity),bins,0};
    }
    static uint32_t groups(const Push& p) {
        uint32_t n=p.phase==0 ? std::max(p.bins,p.ranges.vegetation_end-p.ranges.static_end)
                   : p.phase==1 ? p.size : std::max(p.size,p.previous);
        return (n+127)/128;
    }

    // Only the publishing queue touches this allocation. Reuse the history of
    // the last published scene, even when a queued frame never made it to GPU.
    static void record(VkCommandBuffer cmd,VkPipeline pipeline,VkPipelineLayout layout,
                       VkBuffer buffer,VkDeviceSize offset,Push p) {
        constexpr auto compute=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        constexpr auto build=VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        constexpr auto clear=VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        constexpr auto rw=VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        b.buffer=buffer;
        b.offset=offset;
        b.size=VK_WHOLE_SIZE;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.bufferMemoryBarrierCount=1;
        di.pBufferMemoryBarriers=&b;
        auto barrier=[&](VkPipelineStageFlags2 from,VkAccessFlags2 src,VkPipelineStageFlags2 to,VkAccessFlags2 dst) {
            b.srcStageMask=from; b.srcAccessMask=src;
            b.dstStageMask=to; b.dstAccessMask=dst;
            vkCmdPipelineBarrier2(cmd,&di);
        };
        barrier(compute|build,rw|VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT,clear|compute,VK_ACCESS_2_TRANSFER_WRITE_BIT|rw);
        vkCmdFillBuffer(cmd,buffer,offset,histogram_bytes,0);
        barrier(clear,VK_ACCESS_2_TRANSFER_WRITE_BIT,compute,rw);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        for (;p.phase<3;++p.phase) {
            const uint32_t count=groups(p);
            if (!count) continue;
            if (p.phase) barrier(compute,rw,compute,rw);
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
            vkCmdDispatch(cmd,count,1,1);
        }
        barrier(compute,VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,build,VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
    }
};
} // namespace vibe::ptlas
