// Forward-only temporal GI. Deferred shading has its own motion-compensated
// history and never consumes the forward reservoirs.
#include "engine/vk_engine/internal.h"

namespace vibe {

void VulkanEngine::prepare_restir() {
    if (lighting_plan().reservoirs == reservoir_requested_) return;
    wait_gpu_frames_idle();
    recreate_restir_buffers();
}

void VulkanEngine::init_restir(bool initial) {
    if (reservoir_buf_) return;
    // The initial descriptor write precedes deferred pipeline creation.
    // Defer the full allocation until the first frame knows its actual route.
    reservoir_requested_ = !initial && lighting_plan().reservoirs;
    reservoir_active_ = reservoir_requested_;
    VkDeviceSize bytes = render::reservoir_bytes(render_extent_.width, render_extent_.height, reservoir_active_);
    if (reservoir_active_) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(physical_device_, &props);
        if (bytes > props.limits.maxStorageBufferRange) {
            log::warn("[restir] reservoir exceeds maxStorageBufferRange, retaining full forward GI samples");
            reservoir_active_ = false;
            bytes = render::reservoir_bytes(1, 1, false);
        }
    }
    // frame % 3 is written and (frame + 2) % 3 is read.
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size  = bytes;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VkResult result = vmaCreateBuffer(allocator_, &bci, &aci, &reservoir_buf_, &reservoir_alloc_, nullptr);
    if (result != VK_SUCCESS && reservoir_active_) {
        log::warn("[restir] insufficient memory, retaining full forward GI samples");
        reservoir_active_ = false;
        bci.size = bytes = render::reservoir_bytes(1, 1, false);
        result = vmaCreateBuffer(allocator_, &bci, &aci, &reservoir_buf_, &reservoir_alloc_, nullptr);
    }
    vk_check(result, "reservoir buffer");
    if (!reservoir_active_) return;
    vkinit::one_time_submit(device_, graphics_queue_, graphics_queue_family_,
                            [&](VkCommandBuffer cb) {
        vkCmdFillBuffer(cb, reservoir_buf_, 0, bytes, 0u);
    });
    log::infof("[restir] reservoir SSBO allocated: %llu MB (%ux%u px)",
               (unsigned long long)(bytes / (1024 * 1024)),
               render_extent_.width, render_extent_.height);
}

void VulkanEngine::destroy_restir() {
    if (reservoir_buf_) vmaDestroyBuffer(allocator_, reservoir_buf_, reservoir_alloc_);
    reservoir_buf_ = VK_NULL_HANDLE;
    reservoir_alloc_ = nullptr;
    reservoir_requested_ = reservoir_active_ = false;
}

void VulkanEngine::recreate_restir_buffers() {
    // At frame start or swapchain recreation, after retiring descriptor readers.
    destroy_restir();
    init_restir(false);
    if (!scene_desc_set_) return;
    VkDescriptorBufferInfo res_prev_bi{ reservoir_buf_, 0, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo res_cur_bi { reservoir_buf_, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w[2]{};
    w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w[0].dstSet = scene_desc_set_; w[0].dstBinding = 15;
    w[0].descriptorCount = 1;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w[0].pBufferInfo = &res_prev_bi;
    w[1] = w[0];
    w[1].dstBinding = 16;
    w[1].pBufferInfo = &res_cur_bi;
    vkUpdateDescriptorSets(device_, 2, w, 0, nullptr);
}

} // namespace vibe
