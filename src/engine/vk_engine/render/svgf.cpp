// Optional full-resolution SVGF filter. The forward and deferred GI
// histories have their own lifetimes and remain live without this pass.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/svgf.h"
#include "engine/vk_engine/state/taa.h"
#include "engine/vk_pipelines.h"

namespace vibe {

void VulkanEngine::init_svgf_passes() {
    auto build = [&](SvgfState::Pass& pass, const char* file, bool moments, uint32_t count) {
        pass.frag = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + file);
        const auto sampled = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        const auto storage = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        VkDescriptorSetLayoutBinding bindings[4]{};
        for (uint32_t i = 0; i < 4; ++i)
            bindings[i] = {i, (moments && i == 3) ? storage : sampled, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = 4;
        li.pBindings = bindings;
        vk_check(vkCreateDescriptorSetLayout(device_, &li, nullptr, &pass.set_layout), "svgf set layout");

        VkDescriptorPoolSize sizes[] = {{sampled, count * (moments ? 3u : 4u)}, {storage, count}};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets = count;
        pi.poolSizeCount = moments ? 2 : 1;
        pi.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(device_, &pi, nullptr, &pass.pool), "svgf pool");
        VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(glm::vec4)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &pass.set_layout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        vk_check(vkCreatePipelineLayout(device_, &pl, nullptr, &pass.layout), "svgf layout");

        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = taa_->vert_module;
        cfg.frag = pass.frag;
        cfg.layout = pass.layout;
        // The moments shader writes only the RG32F storage image.
        cfg.color_attachment_count = moments ? 0 : 1;
        cfg.color_format = moments ? VK_FORMAT_UNDEFINED : scene_color_format_;
        cfg.depth_format = VK_FORMAT_UNDEFINED;
        cfg.cull = VK_CULL_MODE_NONE;
        cfg.depth_test = cfg.depth_write = false;
        pass.pipeline = vkpipe::build_graphics_pipeline(device_, cfg);
    };
    build(svgf_->moments, "/svgf_moments.frag.spv", true, 2);
    build(svgf_->atrous, "/svgf_atrous.frag.spv", false, 6);
}

void VulkanEngine::destroy_svgf_passes() {
    for (auto* p : {&svgf_->atrous, &svgf_->moments}) {
        if (p->pipeline) vkDestroyPipeline(device_, p->pipeline, nullptr);
        if (p->layout) vkDestroyPipelineLayout(device_, p->layout, nullptr);
        if (p->frag) vkDestroyShaderModule(device_, p->frag, nullptr);
        if (p->pool) vkDestroyDescriptorPool(device_, p->pool, nullptr);
        if (p->set_layout) vkDestroyDescriptorSetLayout(device_, p->set_layout, nullptr);
        *p = {};
    }
}

void VulkanEngine::prepare_svgf_filter() {
    auto& s = *svgf_;
    if (!rt_.svgf_enabled || !s.moments.pipeline || !s.atrous.pipeline) {
        s.history_valid = false;
        return;
    }
    if (s.initialized) return;
    // Keep resources across quick toggles. Resize destroys both pairs and
    // invalidates history, so descriptors are updated only while idle.
    auto make = [&](VkFormat fmt, VkImageUsageFlags use, VkImage& image, VmaAllocation& alloc, VkImageView& view) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = fmt;
        ci.extent = {render_extent_.width, render_extent_.height, 1};
        ci.mipLevels = ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | use;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateImage(allocator_, &ci, &ai, &image, &alloc, nullptr), "svgf filter image");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image;
        vi.format = fmt;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vk_check(vkCreateImageView(device_, &vi, nullptr, &view), "svgf filter view");
    };
    for (int i = 0; i < 2; ++i) {
        make(VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT,
             s.moments_image[i], s.moments_alloc[i], s.moments_view[i]);
        make(scene_color_format_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
             s.atrous_image[i], s.atrous_alloc[i], s.atrous_view[i]);
    }

    auto bind = [&](const SvgfState::Pass& pass, VkDescriptorSet& set, const std::array<VkImageView, 4>& views) {
        if (!set) {
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = pass.pool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &pass.set_layout;
            vk_check(vkAllocateDescriptorSets(device_, &ai, &set), "svgf set");
        }
        VkDescriptorImageInfo infos[4]{};
        VkWriteDescriptorSet writes[4]{};
        for (uint32_t i = 0; i < 4; ++i) {
            const bool output = &pass == &s.moments && i == 3;
            infos[i] = {output ? VK_NULL_HANDLE : linear_sampler_, views[i],
                        output ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            auto& w = writes[i];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
            w.dstBinding = i;
            w.descriptorCount = 1;
            w.descriptorType = output ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &infos[i];
        }
        vkUpdateDescriptorSets(device_, 4, writes, 0, nullptr);
    };
    for (int i = 0; i < 2; ++i) {
        bind(s.moments, s.moments_sets[i], {scene_color_view_, motion_vec_view_, s.moments_view[1-i], s.moments_view[i]});
        for (int k = 0; k < 3; ++k)
            bind(s.atrous, s.atrous_sets[i][k], {k ? s.atrous_view[k-1] : scene_color_view_,
                                                depth_view_, s.moments_view[i], gbuffer1_view_});
    }
    s.initialized = true;
    s.first_use = true;
    s.history_valid = false;
}

void VulkanEngine::render_svgf(VkCommandBuffer cmd) {
    auto& s = *svgf_;
    if (!rt_.svgf_enabled || !s.initialized) return;
    const int slot = frame_number_ & 1u;
    const bool reuse = s.history_valid && prev_view_proj_valid_ && frame_number_ == s.last_frame + 1;
    constexpr auto read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto color = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    const auto previous = s.first_use ? VK_IMAGE_LAYOUT_UNDEFINED : read;
    if (s.first_use) vkinit::transition_image(cmd, s.moments_image[1-slot], VK_IMAGE_LAYOUT_UNDEFINED, read);
    VkViewport vp{0, 0, float(render_extent_.width), float(render_extent_.height), 0, 1};
    VkRect2D rect{{0, 0}, render_extent_};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &rect);
    auto draw = [&](const SvgfState::Pass& pass, VkDescriptorSet set, VkImageView dst, glm::vec4 params) {
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = rect;
        ri.layerCount = 1;
        VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        if (dst) {
            att.imageView = dst;
            att.imageLayout = color;
            att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            ri.colorAttachmentCount = 1;
            ri.pColorAttachments = &att;
        }
        vkCmdBeginRendering(cmd, &ri);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass.pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass.layout, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, pass.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(params), &params);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    };
    vkinit::transition_image(cmd, s.moments_image[slot], previous, VK_IMAGE_LAYOUT_GENERAL);
    draw(s.moments, s.moments_sets[slot], VK_NULL_HANDLE,
         {0.1f, reuse ? 1.0f : 0.0f, -0.5f * current_frame_view_.motion_jitter});
    vkinit::transition_image(cmd, s.moments_image[slot], VK_IMAGE_LAYOUT_GENERAL, read);
    for (int k = 0; k < 3; ++k) {
        const auto image = k < 2 ? s.atrous_image[k] : scene_color_image_;
        const auto view = k < 2 ? s.atrous_view[k] : scene_color_view_;
        vkinit::transition_image(cmd, image, k < 2 ? previous : read, color);
        draw(s.atrous, s.atrous_sets[slot][k], view,
             {float(1 << k), 4.0f, 1.0f, deferred_lighting_active_ ? 32.0f : 0.0f});
        vkinit::transition_image(cmd, image, color, read);
    }
    s.first_use = false;
    s.last_frame = frame_number_;
    s.history_valid = true;
}

} // namespace vibe
