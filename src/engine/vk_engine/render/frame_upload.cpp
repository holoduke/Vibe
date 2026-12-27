// Frames in flight: per-frame CPU -> GPU uploads through a per-slot staging
// ring. See the block comment on UploadRing in vk_engine.h.
//
// Why a staging copy instead of writing the persistently mapped buffers:
// with two frames overlapping, frame N-1 may still be reading (say) the
// scene UBO when the CPU prepares frame N. Writing the mapped memory would
// change the data under the running frame. Instead the CPU writes slot
// N % 2 of the ring (the GPU finished with that slot two frames ago - its
// fence was waited on), and the GPU copies it into the real buffer at the
// start of frame N, after frame N-1's commands in queue order.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/render/partitioned_scene.h"

#include <cstring>
#include <cstdlib>

namespace vibe {

void VulkanEngine::add_upload_page(uint32_t slot) {
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = render::upload_page_bytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo ai{};
    auto& page = upload_ring_.pages[slot].emplace_back();
    vk_check(vmaCreateBuffer(allocator_, &bci, &aci, &page.buf, &page.alloc, &ai), "upload page");
    page.map = static_cast<uint8_t*>(ai.pMappedData);
}

void VulkanEngine::init_upload_ring() {
    for (uint32_t slot = 0; slot < kFrameOverlap; ++slot) add_upload_page(slot);

    // The timeline retires descriptors and other shared resources.
    VkSemaphoreTypeCreateInfo tci{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
    tci.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    tci.initialValue = 0;
    VkSemaphoreCreateInfo sci{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    sci.pNext = &tci;
    vk_check(vkCreateSemaphore(device_, &sci, nullptr, &gfx_timeline_), "gfx timeline");
    gfx_timeline_value_ = 0;
}

void VulkanEngine::destroy_upload_ring() {
    for (auto& pages : upload_ring_.pages) {
        for (auto& page : pages) vmaDestroyBuffer(allocator_, page.buf, page.alloc);
        pages.clear();
    }
    if (gfx_timeline_) vkDestroySemaphore(device_, gfx_timeline_, nullptr);
    gfx_timeline_ = VK_NULL_HANDLE;
}

void VulkanEngine::begin_frame_uploads() {
    upload_ring_.used = 0;
    upload_ring_.copies.clear();
    upload_ring_.open = !upload_ring_.pages[0].empty();
    upload_ring_.in_frame = upload_ring_.open;
}

void VulkanEngine::upload(VkBuffer dst, VkDeviceSize dst_offset, const void* src, VkDeviceSize bytes,
                          void* dst_mapped) {
    if (!bytes) return;
    auto& r = upload_ring_;
    if (!r.open) {
        // Initialisation writes directly. Any late caller must wait for
        // earlier graphics submissions before touching a shared mapping.
        if (r.in_frame) {
            log::warnf("[upload] late upload after flush, waiting for graphics");
            wait_gpu_frames_idle();
        }
        if (dst_mapped) std::memcpy(static_cast<uint8_t*>(dst_mapped) + dst_offset, src, size_t(bytes));
        return;
    }
    const uint32_t slot = uint32_t(frame_number_ % kFrameOverlap);
    auto& pages = r.pages[slot];
    render::stage_chunks(r.used, bytes, [&](size_t index, VkDeviceSize at, VkDeviceSize done, VkDeviceSize n) {
        if (index == pages.size()) add_upload_page(slot);
        const auto& page = pages[index];
        std::memcpy(page.map + at, static_cast<const uint8_t*>(src) + done, size_t(n));
        r.copies.push_back({ page.buf, dst, VkBufferCopy{ at, dst_offset + done, n } });
    });
}

void VulkanEngine::flush_frame_uploads(VkCommandBuffer cmd) {
    UploadRing& r = upload_ring_;
    const uint32_t slot = uint32_t(frame_number_ % kFrameOverlap);
    // TLAS and group bounds use the CPU snapshot. The raster culler
    // sees that same snapshot after the previous frame has finished reading.
    if (r.open && veg_inst_buf_) {
        veg_changes_.drain(veg_count_, [&](uint32_t first, uint32_t count) {
            upload(veg_inst_buf_, first * sizeof(VegInstance), veg_inst_cpu_.data() + first,
                   count * sizeof(VegInstance), nullptr);
        });
    }
    r.open = false;

    // Staging destinations are UBOs, instance/material tables and indirect
    // arguments. Their previous readers must finish before the copies, but
    // colour export and depth stores can overlap these transfers. Keep the
    // original conservative path available for driver comparisons.
    static const bool strict = std::getenv("VIBE_SYNC_STRICT") != nullptr;
    // Aggregate pre-raster stages include terrain tessellation and, on
    // supported devices, patch mesh shaders as well as vertex shaders.
    constexpr VkPipelineStageFlags2 readers = VK_PIPELINE_STAGE_2_PRE_RASTERIZATION_SHADERS_BIT |
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
        VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    VkDependencyInfo di{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    VkMemoryBarrier2 pre{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    pre.srcStageMask = strict ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT :
                        readers | VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    pre.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    pre.dstStageMask = strict ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_2_COPY_BIT;
    pre.dstAccessMask = strict ? VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT : VK_ACCESS_2_TRANSFER_WRITE_BIT;
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers = &pre;
    if (strict || !r.copies.empty()) vkCmdPipelineBarrier2(cmd, &di);
    sys<GroundSys>().collect_retired_buffers(false);
    VkDeviceSize remaining = r.used;
    for (const auto& page : r.pages[slot]) {
        if (!remaining) break;
        const auto bytes = std::min(remaining, render::upload_page_bytes);
        vmaFlushAllocation(allocator_, page.alloc, 0, bytes);
        remaining -= bytes;
    }

    // One copy command per consecutive source page and destination pair.
    static std::vector<VkBufferCopy> regions;   // reused (render thread only)
    for (size_t i = 0; i < r.copies.size();) {
        const VkBuffer src = r.copies[i].src, dst = r.copies[i].dst;
        regions.clear();
        size_t j = i;
        for (; j < r.copies.size() && r.copies[j].src == src && r.copies[j].dst == dst; ++j) regions.push_back(r.copies[j].region);
        vkCmdCopyBuffer(cmd, src, dst, uint32_t(regions.size()), regions.data());
        i = j;
    }

    // Retire shared images/history even on a frame without uploads.
    // The TOP scope chains the older UNDEFINED layout discards. Crucially
    // this dependency follows rather than precedes the independent copies.
    VkMemoryBarrier2 post[2] = {{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}, {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}};
    post[0].srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    post[0].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    post[0].dstStageMask = readers;
    post[0].dstAccessMask = VK_ACCESS_2_UNIFORM_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT |
                            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT |
                            VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
    post[1].srcStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                           VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    post[1].srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    post[1].dstStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                           VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
    post[1].dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    if (strict) {
        post[0].dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        post[0].dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    }
    di.memoryBarrierCount = strict ? 1u : 2u;
    di.pMemoryBarriers = post;
    vkCmdPipelineBarrier2(cmd, &di);
    sys<GroundSys>().flush_pending_craters(cmd);
    r.copies.clear();
}

} // namespace vibe

namespace vibe {

// Rare runtime descriptor rewrites (resize, toggles, a reallocated TLAS)
// must not touch a set the in-flight frame still uses
// (VUID-vkUpdateDescriptorSets-None-03047): wait for every submitted
// graphics frame first. Cheap when nothing is pending.
void VulkanEngine::wait_gpu_frames_idle() {
    if (!gfx_timeline_ || gfx_timeline_value_ == 0) return;
    VkSemaphoreWaitInfo wi{ VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO };
    wi.semaphoreCount = 1;
    wi.pSemaphores = &gfx_timeline_;
    wi.pValues = &gfx_timeline_value_;
    vk_check(vkWaitSemaphores(device_, &wi, UINT64_MAX), "wait gpu frames");
}

} // namespace vibe

namespace vibe {

// Frames in flight, TLAS side: this frame's TLAS was built into
// tlas_stage_[slot] on the compute queue while the previous frame was
// still running. Clone it into the bound tlas_ once the previous frame's
// ray queries are done (queue order + the WAR barrier). All descriptor sets
// keep pointing at tlas_. The clone of an 8K-instance TLAS is a few MB of
// device copy - microseconds.
void VulkanEngine::record_tlas_publish(VkCommandBuffer cmd) {
    if (!tlas_publish_pending_ || tlas_last_built_slot_ < 0 || !ptlas::binding.buffer) return;
    tlas_publish_pending_ = false;
    const VkPipelineStageFlags2 readers = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                          VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    mb.srcStageMask = readers | VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |
                       VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    VkDependencyInfo di{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &di);

    if (ptlas::active()) {
        ptlas::scene.publish(cmd, tlas_last_built_slot_);
    } else {
        VkCopyAccelerationStructureInfoKHR ci{ VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR };
        ci.src = tlas_stage_[tlas_last_built_slot_];
        ci.dst = tlas_;
        ci.mode = VK_COPY_ACCELERATION_STRUCTURE_MODE_CLONE_KHR;
        g_rt.cmd_copy_as(cmd, &ci);
    }

    mb.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    mb.dstStageMask = readers;
    mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier2(cmd, &di);
}

} // namespace vibe
