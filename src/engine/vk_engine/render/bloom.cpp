// Bloom mip chain — Karis-prefiltered downsample + additive upsample.
// Lives in its own TU so post.cpp doesn't carry both TAA and bloom plus
// compose-binding rewrite all in one ~700-line file.
//
// Still implemented as VulkanEngine member methods (init_bloom,
// recreate_bloom_targets, destroy_bloom, run_bloom_chain). The state
// fields stay in vk_engine.h for now; a future pass can wrap them in
// a BloomChain RAII class when the cross-cutting dependencies on
// taa_->vert_module, history_view_, linear_sampler_ etc. are
// disentangled.

#include "engine/vk_engine/internal.h"
#include "engine/render_plan.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/bloom.h"
#include "engine/vk_engine/state/compose.h"
#include "engine/vk_engine/state/taa.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <vector>

namespace vibe {

void VulkanEngine::init_bloom() {
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0;
    b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo lci{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .pNext = nullptr, .flags = 0, .bindingCount = 1, .pBindings = &b,
    };
    vk_check(vkCreateDescriptorSetLayout(device_, &lci, nullptr,
                                         &bloom_->desc_set_layout),
             "bloom set layout");

    VkDescriptorPoolSize sz{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              static_cast<uint32_t>(kHistorySlots * kBloomMips + kBloomMips) };
    VkDescriptorPoolCreateInfo pci{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .pNext = nullptr, .flags = 0,
        .maxSets = static_cast<uint32_t>(kHistorySlots * kBloomMips + kBloomMips),
        .poolSizeCount = 1, .pPoolSizes = &sz,
    };
    vk_check(vkCreateDescriptorPool(device_, &pci, nullptr, &bloom_->desc_pool),
             "bloom desc pool");

    VkPushConstantRange pc{};
    pc.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pc.offset = 0;
    pc.size = sizeof(glm::vec4) * 3;
    VkPipelineLayoutCreateInfo plci{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr, .flags = 0,
        .setLayoutCount = 1, .pSetLayouts = &bloom_->desc_set_layout,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &pc,
    };
    vk_check(vkCreatePipelineLayout(device_, &plci, nullptr, &bloom_->pipeline_layout),
             "bloom pipeline layout");

    std::string sd = VIBE_SHADER_DIR;
    bloom_->down_frag = vkpipe::load_shader_module(device_, sd + "/bloom_down.frag.spv");
    bloom_->up_frag   = vkpipe::load_shader_module(device_, sd + "/bloom_up.frag.spv");

    vkpipe::GraphicsPipelineConfig dcfg{};
    dcfg.vert = taa_->vert_module;
    dcfg.frag = bloom_->down_frag;
    dcfg.layout = bloom_->pipeline_layout;
    dcfg.color_format = scene_color_format_;
    dcfg.depth_format = VK_FORMAT_UNDEFINED;
    dcfg.cull = VK_CULL_MODE_NONE;
    dcfg.depth_test = false;
    dcfg.depth_write = false;
    bloom_->down_pipeline = vkpipe::build_graphics_pipeline(device_, dcfg);

    vkpipe::GraphicsPipelineConfig ucfg = dcfg;
    ucfg.frag = bloom_->up_frag;
    ucfg.additive_blend = true;
    bloom_->up_pipeline = vkpipe::build_graphics_pipeline(device_, ucfg);

    recreate_bloom_targets();
    log::info("Bloom mip chain initialized");
}

void VulkanEngine::recreate_bloom_targets() {
    for (int i = 0; i < kBloomMips; ++i) {
        if (bloom_->mip_views[i]) {
            vkDestroyImageView(device_, bloom_->mip_views[i], nullptr);
            bloom_->mip_views[i] = VK_NULL_HANDLE;
        }
    }
    if (bloom_->image) {
        vmaDestroyImage(allocator_, bloom_->image, bloom_->alloc);
        bloom_->image = VK_NULL_HANDLE;
        bloom_->alloc = nullptr;
    }
    // The bloom desc pool is sized for exactly one allocation's worth of
    // sets. Without resetting it, the second call (resize / resolution
    // change) hits VK_ERROR_OUT_OF_POOL_MEMORY → throw → engine exits.
    if (bloom_->desc_pool) {
        vkResetDescriptorPool(device_, bloom_->desc_pool, 0);
    }

    // Bloom mip 0 is half-res of the *render* target, not the swapchain —
    // bloom samples history (which is at render_extent_) so its source
    // resolution scales with render_scale too.
    uint32_t w0 = std::max<uint32_t>(1, render_extent_.width  / 2);
    uint32_t h0 = std::max<uint32_t>(1, render_extent_.height / 2);
    const int levels = int(render::mip_levels(w0, h0, kBloomMips));
    bloom_->levels = levels;
    for (int i = 0; i < levels; ++i) {
        bloom_->mip_extents[i] = { std::max(1u, w0 >> i),
                                  std::max(1u, h0 >> i) };
    }

    bloom_->readable = false;
    VkImageCreateInfo ici{
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .pNext = nullptr, .flags = 0,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = scene_color_format_,
        .extent = { w0, h0, 1 },
        .mipLevels = static_cast<uint32_t>(levels),
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0, .pQueueFamilyIndices = nullptr,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(allocator_, &ici, &aci, &bloom_->image, &bloom_->alloc, nullptr),
             "bloom image");

    for (int i = 0; i < levels; ++i) {
        VkImageViewCreateInfo vci{
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .image = bloom_->image,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = scene_color_format_,
            .components = {},
            .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT,
                                  static_cast<uint32_t>(i), 1, 0, 1 },
        };
        vk_check(vkCreateImageView(device_, &vci, nullptr, &bloom_->mip_views[i]),
                 "bloom mip view");
    }

    {
        std::vector<VkDescriptorSetLayout> layouts(kHistorySlots * levels,
                                                    bloom_->desc_set_layout);
        VkDescriptorSetAllocateInfo dai{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = bloom_->desc_pool,
            .descriptorSetCount = static_cast<uint32_t>(layouts.size()),
            .pSetLayouts = layouts.data(),
        };
        std::vector<VkDescriptorSet> sets(layouts.size());
        vk_check(vkAllocateDescriptorSets(device_, &dai, sets.data()),
                 "bloom down desc sets");
        for (int s = 0; s < kHistorySlots; ++s)
            for (int m = 0; m < levels; ++m)
                bloom_->down_sets[s][m] = sets[s * levels + m];
    }
    {
        std::vector<VkDescriptorSetLayout> layouts(levels, bloom_->desc_set_layout);
        VkDescriptorSetAllocateInfo dai{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = bloom_->desc_pool,
            .descriptorSetCount = static_cast<uint32_t>(layouts.size()),
            .pSetLayouts = layouts.data(),
        };
        vk_check(vkAllocateDescriptorSets(device_, &dai, bloom_->up_sets),
                 "bloom up desc sets");
    }

    for (int s = 0; s < kHistorySlots; ++s) {
        for (int m = 0; m < levels; ++m) {
            VkImageView src_view = (m == 0)
                ? history_view_[s] : bloom_->mip_views[m - 1];
            VkDescriptorImageInfo info{ linear_sampler_, src_view,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = bloom_->down_sets[s][m];
            w.dstBinding = 0; w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &info;
            vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
        }
    }
    for (int m = 0; m < levels - 1; ++m) {
        VkDescriptorImageInfo info{ linear_sampler_, bloom_->mip_views[m + 1],
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = bloom_->up_sets[m];
        w.dstBinding = 0; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &info;
        vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
    }
}

void VulkanEngine::destroy_bloom() {
    if (bloom_->down_pipeline) vkDestroyPipeline(device_, bloom_->down_pipeline, nullptr);
    if (bloom_->up_pipeline)   vkDestroyPipeline(device_, bloom_->up_pipeline, nullptr);
    if (bloom_->pipeline_layout) vkDestroyPipelineLayout(device_, bloom_->pipeline_layout, nullptr);
    if (bloom_->down_frag)     vkDestroyShaderModule(device_, bloom_->down_frag, nullptr);
    if (bloom_->up_frag)       vkDestroyShaderModule(device_, bloom_->up_frag, nullptr);
    if (bloom_->desc_set_layout) vkDestroyDescriptorSetLayout(device_, bloom_->desc_set_layout, nullptr);
    if (bloom_->desc_pool)     vkDestroyDescriptorPool(device_, bloom_->desc_pool, nullptr);
    for (int i = 0; i < kBloomMips; ++i) {
        if (bloom_->mip_views[i]) vkDestroyImageView(device_, bloom_->mip_views[i], nullptr);
    }
    if (bloom_->image) vmaDestroyImage(allocator_, bloom_->image, bloom_->alloc);
    bloom_->down_pipeline = bloom_->up_pipeline = VK_NULL_HANDLE;
    bloom_->pipeline_layout = VK_NULL_HANDLE;
    bloom_->down_frag = bloom_->up_frag = VK_NULL_HANDLE;
    bloom_->desc_set_layout = VK_NULL_HANDLE;
    bloom_->desc_pool = VK_NULL_HANDLE;
    bloom_->image = VK_NULL_HANDLE; bloom_->alloc = nullptr;
    for (auto& v : bloom_->mip_views) v = VK_NULL_HANDLE;
}

bool VulkanEngine::bloom_active() const {
    return bloom_->image && rt_.bloom_enabled && rt_.bloom_strength > 0.0f;
}

void VulkanEngine::run_bloom_chain(VkCommandBuffer cmd) {
    if (!bloom_->image) return;
    const int levels = bloom_->levels;
    const auto previous = bloom_->readable ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                           : VK_IMAGE_LAYOUT_UNDEFINED;
    if (!bloom_active()) {
        // Compose skips the sample. Its descriptor still needs a valid
        // layout, but the image has no TRANSFER_DST usage and needs no clear.
        if (!bloom_->readable) {
            vkinit::transition_image_mip(cmd, bloom_->image, previous,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, levels);
            bloom_->readable = true;
        }
        return;
    }

    auto draw_fullscreen = [&](VkPipeline pipe, VkDescriptorSet set,
                               VkImageView dst_view, VkExtent2D dst_ext,
                               VkExtent2D src_ext, float param_x, float param_y,
                               bool additive) {
        VkRenderingAttachmentInfo att{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext = nullptr,
            .imageView = dst_view,
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .resolveMode = VK_RESOLVE_MODE_NONE,
            .resolveImageView = VK_NULL_HANDLE,
            .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .loadOp = additive ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue = {},
        };
        VkRenderingInfo ri{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .pNext = nullptr, .flags = 0,
            .renderArea = { {0,0}, dst_ext },
            .layerCount = 1, .viewMask = 0,
            .colorAttachmentCount = 1, .pColorAttachments = &att,
            .pDepthAttachment = nullptr, .pStencilAttachment = nullptr,
        };
        vkCmdBeginRendering(cmd, &ri);
        VkViewport vp{};
        vp.width = static_cast<float>(dst_ext.width);
        vp.height = static_cast<float>(dst_ext.height);
        vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &vp);
        VkRect2D sc{ {0,0}, dst_ext };
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                bloom_->pipeline_layout, 0, 1, &set, 0, nullptr);
        struct PC {
            glm::vec4 src_extent;
            glm::vec4 dst_extent;
            glm::vec4 params;
        } pc_data{};
        pc_data.src_extent = glm::vec4(src_ext.width, src_ext.height,
                                       1.0f / float(src_ext.width),
                                       1.0f / float(src_ext.height));
        pc_data.dst_extent = glm::vec4(dst_ext.width, dst_ext.height,
                                       1.0f / float(dst_ext.width),
                                       1.0f / float(dst_ext.height));
        // VIBE_NAN_SHOW=1: a pixel that is not a finite number (NaN, inf) is shown red instead of being dropped - in the lit picture before the TAA (taa.frag) and in the bloom's source (bloom_down.frag). Since 2026-12-19 the TAA pass does not run with an SDK upscaler and bloom reads the upscaler's output there: hunt a NaN of the lit picture with fsr2_enabled = 0.
        static const float nan_show = std::getenv("VIBE_NAN_SHOW") ? 1.0f : 0.0f;
        pc_data.params = glm::vec4(param_x, param_y, nan_show, 0.0f);
        vkCmdPushConstants(cmd, bloom_->pipeline_layout,
                           VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(pc_data), &pc_data);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    };

    // Order against the previous frame sampling mip zero.
    vkinit::transition_image_mip(cmd, bloom_->image,
                                 previous,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 0, levels);

    // 1. Downsample chain. Mip 0 reads from history at render_extent_;
    // subsequent mips read the previous bloom mip.
    // (With an SDK upscaler mip 0's source is the upscaler's OUTPUT, at the display's size: post.cpp
    //  rewrite_compose_image_bindings. The taps keep stepping in render texels, and each is a bilinear
    //  read of 2x2 display pixels: down to 50 % render scale they are at most 2 display pixels apart
    //  and no display pixel is skipped. Below it - FSR 2 goes down to 40 % - the step is held at 2
    //  display pixels (ext0), or a one-pixel light would fall between the taps on some frames and its
    //  glow flicker.)
    const VkExtent2D ext0 = !compose_->external() ? render_extent_
        : VkExtent2D{ std::max(render_extent_.width, swapchain_extent_.width / 2u),
                      std::max(render_extent_.height, swapchain_extent_.height / 2u) };
    for (int m = 0; m < levels; ++m) {
        VkExtent2D src_ext = (m == 0) ? ext0 : bloom_->mip_extents[m - 1];
        if (m > 0) {
            vkinit::transition_image_mip(cmd, bloom_->image,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                static_cast<uint32_t>(m - 1), 1);
        }
        draw_fullscreen(bloom_->down_pipeline,
                        bloom_->down_sets[history_write_slot_][m],
                        bloom_->mip_views[m],
                        bloom_->mip_extents[m],
                        src_ext,
                        m == 0 ? 1.0f : 0.0f,
                        m == 0 ? rt_.bloom_threshold : 0.0f,
                        /*additive=*/false);
    }

    // 2. Upsample chain (additive). Source = mip m+1, dest = mip m.
    // Each iteration needs the previous draw's COLOR_ATTACHMENT write
    // visible to this draw across framebuffer regions. Each destination
    // pixel samples a neighbourhood on a different resolution grid.
    const float radius = rt_.bloom_radius / float(1u << levels);
    for (int m = levels - 2; m >= 0; --m) {
        VkImageMemoryBarrier2 barriers[2]{};
        uint32_t bn = 0;
        auto fill = [&](VkImageMemoryBarrier2& b, VkImageLayout from,
                        VkImageLayout to, uint32_t mip) {
            b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            // src covers BOTH possible prior uses of this mip — it was
            // either just written as a colour attachment (downsample /
            // previous upsample dest) or sampled as a shader texture.
            // Covering both is safe and avoids a stale-src hazard.
            b.srcStageMask  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            b.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                              VK_ACCESS_2_SHADER_READ_BIT;
            // dst MUST match how the mip is consumed next, derived
            // from the target layout — NOT hard-coded. The previous
            // code used FRAGMENT_SHADER/SHADER_READ for both barriers,
            // but the →COLOR_ATTACHMENT barrier feeds an additive
            // loadOp=LOAD draw which reads+writes at
            // COLOR_ATTACHMENT_OUTPUT. That mismatch was the
            // sync-validation READ_AFTER_WRITE hazard on the bloom
            // LOAD attachment (a real intermittent device-lost risk).
            if (to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
                b.dstStageMask  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
                b.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            } else {  // → SHADER_READ_ONLY_OPTIMAL (sampled next)
                b.dstStageMask  = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
                b.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            }
            b.oldLayout = from;
            b.newLayout = to;
            b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = bloom_->image;
            b.subresourceRange = {
                VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, 1,
            };
        };
        fill(barriers[bn++], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, static_cast<uint32_t>(m + 1));
        fill(barriers[bn++], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, static_cast<uint32_t>(m));
        VkDependencyInfo dep{
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .pNext = nullptr,
            .dependencyFlags = 0,
            .memoryBarrierCount = 0, .pMemoryBarriers = nullptr,
            .bufferMemoryBarrierCount = 0, .pBufferMemoryBarriers = nullptr,
            .imageMemoryBarrierCount = bn, .pImageMemoryBarriers = barriers,
        };
        vkCmdPipelineBarrier2(cmd, &dep);

        draw_fullscreen(bloom_->up_pipeline,
                        bloom_->up_sets[m],
                        bloom_->mip_views[m],
                        bloom_->mip_extents[m],
                        bloom_->mip_extents[m + 1],
                        /*filter_radius=*/radius,
                        /*param_y=*/0.0f,
                        /*additive=*/true);
    }

    // Final transition: mip 0 → SHADER_READ so compose can sample it.
    vkinit::transition_image_mip(cmd, bloom_->image,
                                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 0, 1);
    bloom_->readable = true;
}

} // namespace vibe
