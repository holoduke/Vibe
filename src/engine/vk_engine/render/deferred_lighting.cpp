// Fullscreen deferred lighting reads pass-through pixels from the world
// target and shades directly into the scene target consumed by FX and TAA.

#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/state/ptlas.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/descriptor_layout.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/player/gun_fx_api.h"   // gunfire's look (2026-12-13)
#include "engine/vk_engine/state/clutter_shadow.h"
#include "engine/vk_engine/state/clouds.h"
#include "engine/vk_engine/state/sun_shadow.h"
#include "engine/vk_engine/state/atmosphere.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/render/light_vis_lamps.h"
#include "engine/vk_engine/render/lamp_denoise.h"
#include "engine/vk_engine/render/refl_denoise.h"
#include "engine/vk_engine/render/refl_trace.h"
#include "engine/vk_pipelines.h"
#include "engine/upscale_inputs.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <iterator>
#include <string>
#include <vector>

namespace vibe {

VkImageView terrain_hit_view();      // (terrain_water_pass.cpp)

// Mirrors the layout of the shader's PC block (std430 packed under push
// constant rules). Total 192 B — under the 256 B threshold all desktop
// GPUs expose.
struct DeferredLightingPC {
    glm::mat4 inv_vp;
    // Previous frame's view-proj — the GI temporal accumulator
    // reprojects each pixel's world position into last frame's screen
    // to fetch its history (in-shader reprojection; static geometry
    // needs no motion-vector plumbing).
    glm::mat4 prev_vp;
    glm::vec4 light_pos[4];   // .xyz pos, .w radius (m); .w == 0 disables
    glm::vec4 light_col[4];   // .rgb colour, .a intensity multiplier
};
static_assert(sizeof(DeferredLightingPC) == 256,
              "DeferredLightingPC layout mismatch — check std140 expectations");

// THE PASS IN TWO DRAWS (2026-12-20, "rplay"; docs/systems/rendering.md "Sky and pre-lit pixels skip the lighting
// shader"). The lighting shader is one large program: a pixel that only hands its colour on (sky, the raymarched
// ground, self-lit panes, water - dl_main's first branches) still occupied a slot of it, and at the owner's
// 3440 x 1440 under FSR 3 (2649 x 1094 drawn) those pixels cost the high-flight view 0.97 ms. Now a small variant of
// the same file (DL_PASSTHRU: everything after those branches compiled out) runs first, shades exactly those pixels
// and writes kDlMaskMarked into a D16 mask; the lighting pipeline is drawn after it with LESS against the mask,
// early fragment tests, so a marked pixel never starts the big shader. VIBE_DL_ONE_DRAW=1 skips the
// pass-through draw: the cleared mask lets the lighting pipeline run on every pixel, as before.
//
// ONE PROGRAM A KIND OF SURFACE (2027-01-01; docs/systems/rendering.md, same place). The first draw also marks what a lit pixel is:
// a leaf or blade, ordinary material, people's cloth, skin and hair, or anything else (not written: the cleared 1). The lighting is then drawn once for each kind, EQUAL
// against its mark (the draw's depth is the viewport's, minDepth = maxDepth = the mark), each of those kinds with a program
// that knows its material (deferred_lighting.frag kDlKind: a third to a half less time there). Those are built in the background;
// until they are ready the whole program draws their pixels. VIBE_DL_ONE_PROGRAM=1: always.
namespace {
constexpr VkFormat kDlMaskFormat = VK_FORMAT_D16_UNORM;
constexpr float kDlMaskOther = 1.0f, kDlMaskPlain = 0.4f, kDlMaskLeaf = 0.6f, kDlMaskCloth = 0.8f, kDlMaskSkin = 11.0f / 15.0f, kDlMaskHair = 13.0f / 15.0f;      // (KEEP IN STEP with deferred_lighting.frag; multiples of 1 / 65535, so a D16 holds them as they are)
constexpr struct { float mark; int constant; const char* name; } kDlKinds[] = { { kDlMaskLeaf, 2, "deferred_lighting_leaf" }, { kDlMaskPlain, 1, "deferred_lighting_plain" }, { kDlMaskCloth, 11, "deferred_lighting_cloth" }, { kDlMaskSkin, 4, "deferred_lighting_skin" }, { kDlMaskHair, 9, "deferred_lighting_hair" } };      // (constant: the material - people_gbuf.glsl)
struct DlSplit {
    VkShaderModule frag = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;      // the pass-through draw
    VkPipeline kind[std::size(kDlKinds)]{};    // the lighting of one kind of surface
    std::future<VkPipeline> kind_job[std::size(kDlKinds)];
    VkImage image = VK_NULL_HANDLE;            // the mask, render size (made at first use after a size change)
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkExtent2D extent{};
};
DlSplit& dl_split() { static DlSplit s; return s; }
bool dl_one_draw() { static const bool on = std::getenv("VIBE_DL_ONE_DRAW") != nullptr; return on; }
}  // namespace

// (setup.cpp destroy_depth_image: a size change frees it, the next frame makes it at the new size)
void dl_mask_free(VkDevice device, VmaAllocator allocator) {
    DlSplit& s = dl_split();
    if (s.view) vkDestroyImageView(device, s.view, nullptr);
    if (s.image) vmaDestroyImage(allocator, s.image, s.alloc);
    s.view = VK_NULL_HANDLE; s.image = VK_NULL_HANDLE; s.alloc = nullptr; s.extent = {};
}

static void dl_mask_ensure(VkDevice device, VmaAllocator allocator, VkExtent2D extent) {
    DlSplit& s = dl_split();
    if (s.image && s.extent.width == extent.width && s.extent.height == extent.height) return;
    if (s.image) {      // (a size change normally frees it in destroy_depth_image, with the device idle)
        vkDeviceWaitIdle(device);
        dl_mask_free(device, allocator);
    }
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = kDlMaskFormat;
    ici.extent = {extent.width, extent.height, 1};
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(allocator, &ici, &aci, &s.image, &s.alloc, nullptr), "vmaCreateImage lighting mask");
    vmaSetAllocationName(allocator, s.alloc, "lighting pass-through mask");
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = s.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = kDlMaskFormat;
    vci.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vk_check(vkCreateImageView(device, &vci, nullptr, &s.view), "lighting mask view");
    s.extent = extent;
    log::infof("[deferred] pass-through mask %ux%u (sky and pre-lit pixels skip the lighting shader)", extent.width, extent.height);
}


void VulkanEngine::prepare_deferred_lighting_pipelines() {
    if (deferred_lighting_pipeline_layout_) return;
    // Visibility, lighting and both indirect filters share this layout.
    {
        const auto bindings = descriptors::deferred_bindings(kTextureCount, deferred_stages());
        // (27, the albedo pictures: the texture streamer writes a slot's new image while frames run - tex_stream_gpu.cpp; 21, the full height
        //  map: likewise, terrain/height_maps.cpp)
        std::vector<VkDescriptorBindingFlags> flags(bindings.size(), 0);
        for (size_t i = 0; i < bindings.size(); ++i)
            if (bindings[i].binding == 27 || bindings[i].binding == 21) flags[i] = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
        VkDescriptorSetLayoutBindingFlagsCreateInfo lfi{};
        lfi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        lfi.bindingCount = uint32_t(flags.size());
        lfi.pBindingFlags = flags.data();
        VkDescriptorSetLayoutCreateInfo dlci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = &lfi, .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
            .bindingCount = uint32_t(bindings.size()), .pBindings = bindings.data(),
        };
        vk_check(vkCreateDescriptorSetLayout(device_, &dlci, nullptr,
                                              &deferred_lighting_desc_layout_),
                 "deferred lighting desc layout");
    }

    // Pipeline layout. Push constant = inverse-VP (64 B) + 4 light_pos
    // vec4 (64 B) + 4 light_col vec4 (64 B) = 192 B total. Vulkan
    // guarantees 128 B minimum; modern desktop GPUs all expose ≥ 256 B,
    // so 192 is safe. (No fallback path — if the device can't take it
    // the pipeline create will report it.)
    {
        VkPushConstantRange pc{};
        pc.stageFlags = deferred_stages();      // (compute: the visibility pass, light_vis.cpp)
        pc.offset = 0;
        pc.size = sizeof(DeferredLightingPC);
        VkPipelineLayoutCreateInfo plci{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pNext = nullptr, .flags = 0,
            .setLayoutCount = 1, .pSetLayouts = &deferred_lighting_desc_layout_,
            .pushConstantRangeCount = 1, .pPushConstantRanges = &pc,
        };
        vk_check(vkCreatePipelineLayout(device_, &plci, nullptr,
                                         &deferred_lighting_pipeline_layout_),
                 "deferred lighting pipeline layout");
    }

    // The shared layout is also needed by the forward renderer.
    if (startup_shaders_.gbuffer) {
        std::string sd = VIBE_SHADER_DIR;
        deferred_lighting_vert_ = vkpipe::load_shader_module(
            device_, sd + "/deferred_lighting.vert.spv");
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(physical_device_, &props);
        const bool amd = props.vendorID == 0x1002;
        const char* frag = amd
            ? (g_rt.pos_fetch ? "/deferred_lighting_amd_pf.frag.spv" : "/deferred_lighting_amd.frag.spv")
            : (g_rt.pos_fetch ? "/deferred_lighting_pf.frag.spv" : "/deferred_lighting.frag.spv");
        std::string variant = frag;
        if (rt_.fp16_effects) variant.insert(variant.find(".frag"), "_half");
        deferred_lighting_frag_ = vkpipe::load_shader_module(device_, sd + variant);

        refl_tr_start(device_, pipeline_cache_, deferred_lighting_pipeline_layout_, g_rt.pos_fetch);
        // THE PASS IN TWO DRAWS (render_deferred_lighting below): the lighting pipelines are tested against the pass-through
        // mask - only the pixels that hold the draw's own mark start its shader.
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = deferred_lighting_vert_;
        cfg.frag = deferred_lighting_frag_;
        cfg.layout = deferred_lighting_pipeline_layout_;
        cfg.color_formats = { scene_color_format_ };
        cfg.depth_format  = kDlMaskFormat;
        cfg.depth_test    = true;
        cfg.depth_write   = false;
        cfg.depth_compare = VK_COMPARE_OP_EQUAL;
        cfg.own_depth     = true;      // (the mask is no scene depth: the reversed-depth flip must not touch it)
        cfg.cull          = VK_CULL_MODE_NONE;
        cfg.vbindings.clear();
        cfg.vattrs.clear();
        vkpipe::build_graphics_pipeline_startup(device_, cfg, &deferred_lighting_pipeline_);     // (set at the end of init: vk_pipelines.h "the start's own builds")
        // The pass-through draw: every pixel, the sky and pre-lit ones shaded and marked, the rest discarded.
        DlSplit& s = dl_split();
        s.frag = vkpipe::load_shader_module(device_, sd + "/deferred_lighting_pass.frag.spv");
        if (s.frag) {
            vkpipe::GraphicsPipelineConfig pc = cfg;
            pc.frag = s.frag;
            pc.depth_write = true;
            pc.depth_compare = VK_COMPARE_OP_ALWAYS;
            vkpipe::build_graphics_pipeline_startup(device_, pc, &s.pipeline);
            static const bool one_program = [] {      // VIBE_DL_ONE_PROGRAM=1: every surface lit by the whole program, as before (to compare)
                for (const char* view : { "VIBE_DL_ONE_PROGRAM", "VIBE_DEBUG_NEAR_OCC", "VIBE_GI_DEBUG", "VIBE_PEOPLE_CAPS_DEBUG" }) if (std::getenv(view)) return true;
                const char* skip = std::getenv("VIBE_RM_SKIP");      // (the views of the light's terms are in the whole program only: kDlViews)
                return skip && (std::atoi(skip) & 1073741824) != 0;
            }();
            for (size_t k = 0; k < std::size(kDlKinds) && !one_program; ++k) {
                vkpipe::GraphicsPipelineConfig kc = cfg;
                kc.frag_constant = kDlKinds[k].constant;
                s.kind_job[k] = vkpipe::build_graphics_pipeline_async(device_, kc, 1);
            }
        }
    }

}

void VulkanEngine::init_deferred_lighting() {
    deferred_desc_sig_ = 0;   // handles may be recreated (even at the same address)
    init_radiance_cache();   // bindings 16-18
    prepare_deferred_lighting_pipelines();
    // Descriptor pool + set.
    {
        const auto bindings = descriptors::deferred_bindings(kTextureCount, deferred_stages());
        const auto sizes = descriptors::pool_sizes(bindings);
        VkDescriptorPoolCreateInfo pci{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .pNext = nullptr, .flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
            .maxSets = 1,
            .poolSizeCount = uint32_t(sizes.size()), .pPoolSizes = sizes.data(),
        };
        vk_check(vkCreateDescriptorPool(device_, &pci, nullptr,
                                         &deferred_lighting_desc_pool_),
                 "deferred lighting desc pool");
        VkDescriptorSetAllocateInfo dsai{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = deferred_lighting_desc_pool_,
            .descriptorSetCount = 1,
            .pSetLayouts = &deferred_lighting_desc_layout_,
        };
        vk_check(vkAllocateDescriptorSets(device_, &dsai,
                                           &deferred_lighting_desc_set_),
                 "deferred lighting alloc desc set");
    }

    log::info("[deferred] lighting pass initialised "
              "(staging buffer + pipeline ready; default = deferred ON)");
}

void VulkanEngine::destroy_deferred_lighting() {
    sys<FacesSys>().people_near_destroy();
    destroy_radiance_cache();
    light_port_destroy(allocator_);
    light_vis_destroy(device_, allocator_);
    if (filter_tiles_) vmaDestroyBuffer(allocator_, filter_tiles_, filter_tiles_alloc_);
    filter_tiles_ = VK_NULL_HANDLE;
    filter_tiles_alloc_ = nullptr;
    filter_tile_words_ = 0;
    lamp_dn_destroy(device_, allocator_);
    refl_dn_destroy(device_, allocator_);
    refl_tr_destroy(device_, allocator_);
    if (deferred_lighting_pipeline_) {
        vkDestroyPipeline(device_, deferred_lighting_pipeline_, nullptr);
        deferred_lighting_pipeline_ = VK_NULL_HANDLE;
    }
    {
        DlSplit& s = dl_split();
        for (size_t k = 0; k < std::size(kDlKinds); ++k) {
            if (s.kind_job[k].valid()) s.kind[k] = s.kind_job[k].get();
            if (s.kind[k]) vkDestroyPipeline(device_, s.kind[k], nullptr);
            s.kind[k] = VK_NULL_HANDLE;
        }
        if (s.pipeline) vkDestroyPipeline(device_, s.pipeline, nullptr);
        if (s.frag) vkDestroyShaderModule(device_, s.frag, nullptr);
        s.pipeline = VK_NULL_HANDLE; s.frag = VK_NULL_HANDLE;
        dl_mask_free(device_, allocator_);
    }
    if (deferred_lighting_pipeline_layout_) {
        vkDestroyPipelineLayout(device_,
                                deferred_lighting_pipeline_layout_, nullptr);
        deferred_lighting_pipeline_layout_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_vert_) {
        vkDestroyShaderModule(device_, deferred_lighting_vert_, nullptr);
        deferred_lighting_vert_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_frag_) {
        vkDestroyShaderModule(device_, deferred_lighting_frag_, nullptr);
        deferred_lighting_frag_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_desc_pool_) {
        vkDestroyDescriptorPool(device_,
                                deferred_lighting_desc_pool_, nullptr);
        deferred_lighting_desc_pool_ = VK_NULL_HANDLE;
        deferred_lighting_desc_set_ = VK_NULL_HANDLE;
    }
    if (deferred_lighting_desc_layout_) {
        vkDestroyDescriptorSetLayout(device_,
                                     deferred_lighting_desc_layout_, nullptr);
        deferred_lighting_desc_layout_ = VK_NULL_HANDLE;
    }
}

void VulkanEngine::render_deferred_lighting(VkCommandBuffer cmd) {
    if (!deferred_pass_ready()) return;

    // All three passes share one descriptor set and the same in-flight
    // readers. Nothing is submitted between preparation and the update.
    const bool prepare_vis = light_vis_stale(render_extent_);
    const bool prepare_lamps = lamp_dn_stale(render_extent_);
    const bool refl_on = rt_.shadow_enabled && rt_.reflections_enabled;
    const bool refl_enabled = refl_on && !(dlss_rr_active() && rt_.dlss_rr_low_samples);
    const bool prepare_rays = refl_tr_stale(render_extent_, refl_on);
    const bool prepare_reflections = refl_dn_stale(render_extent_, refl_enabled);
    const bool prepare = prepare_vis || prepare_lamps || prepare_rays || prepare_reflections;
    if (prepare) wait_gpu_frames_idle();
    if (prepare_vis)
        light_vis_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_);
    if (prepare_lamps)
        lamp_dn_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_);
    if (prepare_rays) refl_tr_prepare(allocator_, device_, cmd, render_extent_, refl_on);
    if (prepare_reflections)
        refl_dn_prepare(device_, allocator_, cmd, pipeline_cache_, deferred_lighting_pipeline_layout_, render_extent_, refl_enabled);

    const uint32_t filters = (lamp_dn_active() ? 1u : 0u) | (refl_dn_active() ? 2u : 0u) | (refl_tr_active() ? 4u : 0u);      // (filter_tiles.glsl ft.enabled)
    const auto grid = render::filter_grid(render_extent_.width, render_extent_.height);
    // Keep only the header and a valid data word when no filter can run.
    const uint32_t words = filters ? grid.words() : 13u;
    const bool rebuild = prepare || words != filter_tile_words_;
    if (words != filter_tile_words_) {
        if (!prepare) wait_gpu_frames_idle();
        if (filter_tiles_) vmaDestroyBuffer(allocator_, filter_tiles_, filter_tiles_alloc_);
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b.size = words * sizeof(uint32_t);
        b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        VmaAllocationCreateInfo a{};
        a.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vk_check(vmaCreateBuffer(allocator_, &b, &a, &filter_tiles_, &filter_tiles_alloc_, nullptr), "filter tiles");
        filter_tile_words_ = words;
    }

    // A rebuild can reuse a numeric handle for a new view. Refresh even
    // when the signature matches in that case.
    {
        VkDescriptorBufferInfo scene_bi{ scene_ubo_buffer_, 0, VK_WHOLE_SIZE };
        VkDescriptorImageInfo g0_ii{ linear_sampler_, gbuffer0_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo g1_ii{ linear_sampler_, gbuffer1_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo dep_ii{ linear_sampler_, depth_view_,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo ss_ii{ linear_sampler_, sun_->shadow_view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo sc_ii{ linear_sampler_, world_color_view(),
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        // Terrain shadow bake — falls back to gbuffer1 view if unset
        // (e.g. on terrain-less scenes); the shader gates the sample on
        // material_id == 3 anyway, so the bound texture is never read
        // off-terrain. linear_sampler_ matches cube.frag's 5x5 PCF.
        VkImageView terr_v = terrain_shadow_view_ ? terrain_shadow_view_
                                                   : gbuffer1_view_;
        VkDescriptorImageInfo ts_ii{ linear_sampler_, terr_v,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gih0_ii{ VK_NULL_HANDLE,
                                       deferred_gi_hist_view_[0],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo gih1_ii{ VK_NULL_HANDLE,
                                       deferred_gi_hist_view_[1],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo mot_ii{ linear_sampler_, motion_vec_view_,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gif0_ii{ VK_NULL_HANDLE,
                                       deferred_gi_fast_view_[0],
                                       VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo gif1_ii{ VK_NULL_HANDLE,
                                       deferred_gi_fast_view_[1],
                                       VK_IMAGE_LAYOUT_GENERAL };
        constexpr uint32_t base_writes = 32, visibility_writes = 14, filter_writes = 10;
        constexpr uint32_t write_count = base_writes + visibility_writes + filter_writes;
        static_assert(write_count == descriptors::deferred_bindings(1).size());
        VkWriteDescriptorSet w[write_count]{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = deferred_lighting_desc_set_; w[0].dstBinding = 0;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w[0].pBufferInfo = &scene_bi;
        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[1].pBufferInfo = &ptlas::binding;
        w[1].dstSet = deferred_lighting_desc_set_; w[1].dstBinding = 1;
        w[1].descriptorCount = 1;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        for (int i = 2; i < 8; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        }
        w[2].pImageInfo = &g0_ii;
        w[3].pImageInfo = &g1_ii;
        w[4].pImageInfo = &dep_ii;
        w[5].pImageInfo = &ss_ii;
        w[6].pImageInfo = &sc_ii;
        w[7].pImageInfo = &ts_ii;
        for (int i = 9; i < 11; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
        w[9].pImageInfo  = &gih0_ii;
        w[10].pImageInfo = &gih1_ii;
        w[11].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[11].dstSet = deferred_lighting_desc_set_; w[11].dstBinding = 11;
        w[11].descriptorCount = 1;
        w[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[11].pImageInfo = &mot_ii;
        for (int i = 12; i < 14; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = deferred_lighting_desc_set_; w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
        w[12].pImageInfo = &gif0_ii;
        w[13].pImageInfo = &gif1_ii;
        VkDescriptorImageInfo cs_ii{ clutter_->shadow_sampler ? clutter_->shadow_sampler : linear_sampler_,
                                     clutter_->shadow_array_view ? clutter_->shadow_array_view : sun_->shadow_view,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[14].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[14].dstSet = deferred_lighting_desc_set_; w[14].dstBinding = 14;
        w[14].descriptorCount = 1;
        w[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[14].pImageInfo = &cs_ii;
        VkDescriptorImageInfo aux_ii{ terrain_aux_sampler_ ? terrain_aux_sampler_ : linear_sampler_,
                                      terrain_aux_view_ ? terrain_aux_view_ : clutter_->shadow_view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[15] = w[14];
        w[15].dstBinding = 15;
        w[15].pImageInfo = &aux_ii;
        VkDescriptorImageInfo leaf_ii{ texture_sampler_, albedo_textures_[kTexLeaf].view,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[19] = w[14];
        w[19].dstBinding = 19;
        w[19].pImageInfo = &leaf_ii;
        VkDescriptorImageInfo hz_ii{ sun_->horizon_sampler ? sun_->horizon_sampler : linear_sampler_,
                                     sun_->horizon_view ? sun_->horizon_view : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[20] = w[14];
        w[20].dstBinding = 20;
        w[20].pImageInfo = &hz_ii;
        VkDescriptorImageInfo lh_ii{ terrain_height_full_sampler_ ? terrain_height_full_sampler_ : linear_sampler_,
                                     terrain_height_full_view_ ? terrain_height_full_view_ : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo gm_ii{ linear_sampler_, grass_mask_.view ? grass_mask_.view : aux_ii.imageView,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[21] = w[14]; w[21].dstBinding = 21; w[21].pImageInfo = &lh_ii;
        w[22] = w[14]; w[22].dstBinding = 22; w[22].pImageInfo = &gm_ii;
        init_cloud_shadow_map();
        VkDescriptorImageInfo cloud_sh_ii{ cloud_->shadow_sampler, cloud_->shadow_map.view, VK_IMAGE_LAYOUT_GENERAL };
        w[23] = w[14]; w[23].dstBinding = 23; w[23].pImageInfo = &cloud_sh_ii;
        // (the atmosphere's pictures are made after this pass is set up: until then any picture -
        //  the shader does not read it while scene.atmo_params.x is 0)
        const bool sky_ok = atmo_ && atmo_->sky.view != VK_NULL_HANDLE;
        VkDescriptorImageInfo sky_ii{ sky_ok ? atmo_->sampler : linear_sampler_, sky_ok ? atmo_->sky.view : aux_ii.imageView,
                                      sky_ok ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[24] = w[14]; w[24].dstBinding = 24; w[24].pImageInfo = &sky_ii;
        // The lighting ports (light_port.cpp): 25 the materials table, 26 the lamp list, 27 the albedo textures.
        VkDescriptorBufferInfo mat_bi{ materials_buffer_ ? materials_buffer_ : rc_buf_[0], 0, VK_WHOLE_SIZE };
        VkBuffer lamp_b = light_port_lamp_buffer(allocator_);
        VkDescriptorBufferInfo lamp_bi{ lamp_b ? lamp_b : rc_buf_[0], 0, VK_WHOLE_SIZE };
        VkDescriptorImageInfo alb_ii[kTextureCount];
        for (int t = 0; t < kTextureCount; ++t)
            alb_ii[t] = { texture_sampler_, tex_stream_tail_view(t) ? tex_stream_tail_view(t)      // (a streamed slot: the view that stays - tex_stream_gpu.cpp)
                          : albedo_textures_[t].view ? albedo_textures_[t].view : leaf_ii.imageView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[25].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[25].dstSet = deferred_lighting_desc_set_; w[25].dstBinding = 25;
        w[25].descriptorCount = 1; w[25].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[25].pBufferInfo = &mat_bi;
        w[26] = w[25]; w[26].dstBinding = 26; w[26].pBufferInfo = &lamp_bi;
        VkBuffer reuse_b = light_reuse_buffer(allocator_, render_extent_);      // (w[30] is binding 31: the neighbour reuse - lights.cpp)
        VkDescriptorBufferInfo reuse_bi{ reuse_b ? reuse_b : rc_buf_[0], 0, VK_WHOLE_SIZE };
        w[30] = w[25]; w[30].dstBinding = 31; w[30].pBufferInfo = &reuse_bi;
        w[27] = w[14]; w[27].dstBinding = 27; w[27].descriptorCount = uint32_t(kTextureCount); w[27].pImageInfo = alb_ii;
        VkDescriptorImageInfo prev_ii{ linear_sampler_, light_port_prev_lit() ? light_port_prev_lit() : gbuffer0_view_,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[28] = w[14]; w[28].dstBinding = 28; w[28].pImageInfo = &prev_ii;
        VkImageView wv = VK_NULL_HANDLE; VkSampler ws = VK_NULL_HANDLE;
        water_sim_grad_view(wv, ws);      // (the reflected caustics: water_sim.cpp)
        VkDescriptorImageInfo wgrad_ii{ ws ? ws : linear_sampler_, wv ? wv : cs_ii.imageView, wv ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[29] = w[14]; w[29].dstBinding = 29; w[29].pImageInfo = &wgrad_ii;
        // wx_mesh_snow reads the same shelter map as the scene shaders.
        const auto& shelter = env_->shelter;
        VkDescriptorImageInfo shelter_ii{ shelter.sampler, shelter.view, VK_IMAGE_LAYOUT_GENERAL };
        w[31] = w[14]; w[31].dstBinding = descriptors::kWeatherShelter; w[31].pImageInfo = &shelter_ii;
        // (32: the terrain hit record - the water pass leaves its light over an object in the water there; any
        //  storage image until the terrain passes exist: the shader checks a frame stamp before using it)
        VkImageView hitv = terrain_hit_view();
        VkDescriptorImageInfo hit_ii{ VK_NULL_HANDLE, hitv ? hitv : deferred_gi_hist_view_[0], VK_IMAGE_LAYOUT_GENERAL };
        w[8] = w[9]; w[8].dstBinding = 32; w[8].pImageInfo = &hit_ii;
        VkDescriptorBufferInfo rc_bi[3];
        for (int i = 0; i < 3; ++i) {
            rc_bi[i] = { rc_buf_[i], 0, VK_WHOLE_SIZE };
            w[16 + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[16 + i].dstSet = deferred_lighting_desc_set_;
            w[16 + i].dstBinding = uint32_t(16 + i);
            w[16 + i].descriptorCount = 1;
            w[16 + i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[16 + i].pBufferInfo = &rc_bi[i];
        }
        // (33..42, 52, 53: the visibility pass's pictures and tile list - light_vis.cpp)
        VkImageView lv_views[11]; VkBuffer lv_list = VK_NULL_HANDLE;
        light_vis_bindings(lv_views, lv_list);
        VkDescriptorImageInfo lv_ii[11];
        VkDescriptorBufferInfo lv_bi{ lv_list, 0, VK_WHOLE_SIZE };
        auto* lw = w + base_writes;
        for (int i = 0; i < 9; ++i) {
            lv_ii[i] = { VK_NULL_HANDLE, lv_views[i], VK_IMAGE_LAYOUT_GENERAL };
            lw[i] = w[9]; lw[i].dstBinding = uint32_t(i < 8 ? 33 + i : 42); lw[i].pImageInfo = &lv_ii[i];
        }
        for (int i = 9; i < 11; ++i) {
            lv_ii[i] = { VK_NULL_HANDLE, lv_views[i], VK_IMAGE_LAYOUT_GENERAL };
            lw[3 + i] = w[9]; lw[3 + i].dstBinding = uint32_t(43 + i); lw[3 + i].pImageInfo = &lv_ii[i];
        }
        lw[9] = w[25]; lw[9].dstBinding = 41; lw[9].pBufferInfo = &lv_bi;
        VkImageView sel_views[2];      // (43, 44: the lamps' pick - render/light_vis_lamps.h)
        light_vis_pick_bindings(sel_views);
        VkDescriptorImageInfo sel_ii[2];
        for (int i = 0; i < 2; ++i) {
            sel_ii[i] = { VK_NULL_HANDLE, sel_views[i], VK_IMAGE_LAYOUT_GENERAL };
            lw[10 + i] = w[9]; lw[10 + i].dstBinding = uint32_t(43 + i); lw[10 + i].pImageInfo = &sel_ii[i];
        }
        // (45..48: the lamps' shadow filter - lamp_denoise.cpp; 48 the lit picture itself, as a storage image)
        VkImageView dn_views[7];
        lamp_dn_bindings(dn_views);
        dn_views[3] = (lamp_dn_active() || refl_tr_active()) ? scene_color_view_ : dn_views[1];
        // (49, 54: the reflections' record and their rays - refl_trace.cpp; 50, 51: their filter's history - refl_denoise.cpp)
        VkImageView rf_views[3];
        rf_views[0] = refl_tr_record();
        refl_dn_bindings(rf_views + 1);
        VkDescriptorImageInfo dn_ii[7];
        auto* dw = w + base_writes + visibility_writes;
        for (int i = 0; i < 7; ++i) {
            if (i >= 4) dn_views[i] = rf_views[i - 4];
            dn_ii[i] = { VK_NULL_HANDLE, dn_views[i], VK_IMAGE_LAYOUT_GENERAL };
            dw[i] = w[9]; dw[i].dstBinding = uint32_t(45 + i); dw[i].pImageInfo = &dn_ii[i];
        }
        VkDescriptorBufferInfo tile_bi{filter_tiles_, 0, VK_WHOLE_SIZE};
        dw[7] = w[25]; dw[7].dstBinding = 8; dw[7].pBufferInfo = &tile_bi;
        VkDescriptorBufferInfo ray_bi{refl_tr_rays(), 0, VK_WHOLE_SIZE};
        dw[8] = w[25]; dw[8].dstBinding = 54; dw[8].pBufferInfo = &ray_bi;
        VkDescriptorBufferInfo near_bi{sys<FacesSys>().people_near_buffer() ? sys<FacesSys>().people_near_buffer() : rc_buf_[0], 0, VK_WHOLE_SIZE};      // (30: who shades what, by the tile - people/people_caps.cpp)
        dw[9] = w[25]; dw[9].dstBinding = 30; dw[9].pBufferInfo = &near_bi;
        // Hash every bound image (including the season-dependent albedo
        // array) and buffer once. All buffer ranges here are fixed.
        uint64_t sig = 1469598103934665603ull;
        for (const auto& write : w) {
            if (write.dstBinding == 21) continue;      // (written where the height map is exchanged, without a wait: write_height_full_bindings)
            if (write.pImageInfo) {
                for (uint32_t t = 0; t < write.descriptorCount; ++t) {
                    const auto& image = write.pImageInfo[t];
                    const uint64_t h = uint64_t(reinterpret_cast<uintptr_t>(image.imageView)) ^
                                       (uint64_t(reinterpret_cast<uintptr_t>(image.sampler)) << 1);
                    sig = (sig ^ h) * 1099511628211ull;
                }
            } else {
                const auto h = write.pBufferInfo ? reinterpret_cast<uintptr_t>(write.pBufferInfo->buffer)
                                                 : uintptr_t(0);
                sig = (sig ^ h) * 1099511628211ull;
            }
        }
        if (rebuild || sig != deferred_desc_sig_) {
            if (!rebuild) wait_gpu_frames_idle();
            // (a streamed picture: the image of now, which the signature leaves out - tex_stream_gpu.cpp write_desc keeps it)
            for (int t = 0; t < kTextureCount; ++t)
                if (albedo_textures_[t].view) alb_ii[t].imageView = albedo_textures_[t].view;
            vkUpdateDescriptorSets(device_, write_count, w, 0, nullptr);
            deferred_desc_sig_ = sig;
        }
    }

    // The visibility pass: the sun's shadow and the occlusion rays, before the lighting (light_vis.cpp). It needs
    // the two matrices of this pass's push constants; the whole block is pushed again below.
    {
        DeferredLightingPC lv_pc{};
        lv_pc.inv_vp = current_frame_view_.inv_vp;
        lv_pc.prev_vp = prev_view_proj_valid_ ? prev_view_proj_ : current_frame_view_.vp;
        if (light_vis_dispatch(cmd, deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, &lv_pc, sizeof(lv_pc), render_extent_))
            prof_mark(cmd, prof_detail_ ? "visibility_publish" : "light_vis");
    }
    // (the water pass's stores into the terrain hit record - binding 32 here - are read below)
    {
        VkMemoryBarrier hb{};
        hb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        hb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &hb, 0, nullptr, 0, nullptr);
    }
    // A bit per pixel replaces two full RGBA32UI clears. Previous bits
    // validate history even when an entire tile disappeared last frame.
    const glm::vec3 eye = current_frame_view_.eye_pos;
    const glm::vec3 delta = eye - filter_last_eye_;
    const bool history = !rebuild && filter_last_frame_ + 1 == frame_number_ &&
        !upscale_inputs::camera_cut(prev_view_proj_valid_, delta.x, delta.y, delta.z, last_frame_dt_, eye.y);
    filter_last_eye_ = eye;
    filter_last_frame_ = frame_number_;
    const uint32_t header[12] = {0, 1, grid.groups(), grid.side, 0, 1, grid.groups(), grid.columns,
                                 grid.count, grid.mask_words, filters, history ? 1u : 0u};
    vkCmdUpdateBuffer(cmd, filter_tiles_, 0, sizeof(header), header);
    refl_tr_reset(cmd);
    if (filters) {
        const VkDeviceSize first = sizeof(header) + 4ull * grid.count * 3;
        vkCmdFillBuffer(cmd, filter_tiles_, sizeof(header), grid.count * 4ull, 0);
        vkCmdFillBuffer(cmd, filter_tiles_, first + (frame_number_ & 1u) * grid.mask_words * 8ull,
                        grid.mask_words * 8ull, 0);
    }
    VkMemoryBarrier2 reset{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    reset.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    reset.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    reset.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                         VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    reset.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    VkDependencyInfo reset_di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    reset_di.memoryBarrierCount = 1; reset_di.pMemoryBarriers = &reset;
    vkCmdPipelineBarrier2(cmd, &reset_di);
    // Lighting covers the full target, including sky and pass-through materials.
    vkinit::transition_image(cmd, scene_color_image_,
                              VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    VkRenderingAttachmentInfo color_att{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .pNext = nullptr,
        .imageView = scene_color_view_,
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .resolveMode = VK_RESOLVE_MODE_NONE,
        .resolveImageView = VK_NULL_HANDLE,
        .resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
    };
    // THE PASS IN TWO DRAWS (above, DlSplit): the mask, cleared to 1 - unmarked, lit - every frame.
    dl_mask_ensure(device_, allocator_, render_extent_);
    {
        VkImageMemoryBarrier2 mb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        mb.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;      // (last frame's mask)
        mb.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        mb.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        mb.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        mb.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        mb.srcQueueFamilyIndex = mb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        mb.image = dl_split().image;
        mb.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo mdi{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        mdi.imageMemoryBarrierCount = 1; mdi.pImageMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &mdi);
    }
    VkRenderingAttachmentInfo mask_att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    mask_att.imageView = dl_split().view;
    mask_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    mask_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    mask_att.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    mask_att.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo ri{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = nullptr, .flags = 0,
        .renderArea = { {0, 0}, render_extent_ },
        .layerCount = 1, .viewMask = 0,
        .colorAttachmentCount = 1, .pColorAttachments = &color_att,
        .pDepthAttachment = &mask_att, .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(cmd, &ri);

    VkViewport vp{};
    vp.x = 0.0f; vp.y = 0.0f;
    vp.width  = static_cast<float>(render_extent_.width);
    vp.height = static_cast<float>(render_extent_.height);
    vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{ {0, 0}, render_extent_ };
    vkCmdSetScissor(cmd, 0, 1, &sc);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                       deferred_lighting_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                             deferred_lighting_pipeline_layout_, 0, 1,
                             &deferred_lighting_desc_set_, 0, nullptr);
    // Fill the push-constant struct: inverse-VP + active point lights.
    // Slots 0-1: explosions (see below). Lanterns: scene UBO lamp_lights[].
    DeferredLightingPC pcd{};
    pcd.inv_vp = current_frame_view_.inv_vp;
    pcd.prev_vp = prev_view_proj_valid_ ? prev_view_proj_
                                        : current_frame_view_.vp;
    // Slot 0 used to mirror the muzzle flash here - but the shader also
    // applies the UBO muzzle light (shadow-tested, gun-gated), so it was
    // lit twice, through walls, and blew the gun out. UBO light only now.
    // Slots 0-1: the 2nd and 3rd strongest explosions (the strongest is the
    // UBO muzzle_pos light, same scoring as update_scene_ubo). The shader
    // fires one RT shadow ray per light - several simultaneous explosions
    // (bomb runs, jet crashes) each light and shadow the scene.
    {
        struct Cand { float score; glm::vec3 pos; float inten, radius; };
        std::vector<Cand> cands;
        const glm::vec3 eye = player_.eye_position();
        for (const auto& e : explosions_) {
            if (e.t > 3.5f) continue;
            float inten = e.size * (e.t < 0.12f ? 70.0f : 22.0f * std::exp(-e.t * 1.2f));
            float radius = 170.0f * e.size;
            float d = glm::distance(eye, e.pos);
            cands.push_back({ inten * std::max(0.05f, 1.0f - d / (radius * 2.5f)),
                              e.pos + glm::vec3(0.0f, 9.0f * e.size, 0.0f), inten, radius });
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
        // The top one went to the UBO slot unless the muzzle flash beat it.
        const float muzzle_score = muzzle_flash_timer_ > 0.0f && !gunfx_on()
            ? 2.2f * std::min(1.0f, muzzle_flash_timer_ / kMuzzleFlashDuration) * 0.05f : 0.0f;
        size_t first = (!cands.empty() && cands[0].score > muzzle_score) ? 1 : 0;
        for (int s = 0; s < 2 && first + size_t(s) < cands.size(); ++s) {
            const Cand& c = cands[first + size_t(s)];
            pcd.light_pos[s] = glm::vec4(c.pos, c.radius);
            pcd.light_col[s] = glm::vec4(1.0f, 0.52f, 0.20f, c.inten);
        }
        // (Road lanterns come from the scene UBO now - lamp_lights[] - so
        // explosions no longer switch them off.)
    }
    // Slots 2-3 of light_pos / light_col carry the clutter shadow light-VP
    // (columns 0-1 in light_pos, 2-3 in light_col; shader loop uses 0-1).
    pcd.light_pos[2] = clutter_->shadow_vp[0]; pcd.light_pos[3] = clutter_->shadow_vp[1];
    pcd.light_col[2] = clutter_->shadow_vp[2]; pcd.light_col[3] = clutter_->shadow_vp[3];
    vkCmdPushConstants(cmd, deferred_lighting_pipeline_layout_,
                       deferred_stages(),
                       0, sizeof(pcd), &pcd);
    VkImageLayout lit_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    namespace fl = render::filters;
    const VkPipelineStageFlags2 compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | (g_rt.reorder ? VK_PIPELINE_STAGE_2_RAY_TRACING_SHADER_BIT_KHR : 0);      // (the reflections' rays: either)
    fl::record((filters & 1u) != 0, (filters & 4u) != 0, (filters & 2u) != 0, [&](render::Mask first) {
        // Publish HDR and the indirect commands in the same barrier.
        // Each in-place filter consumes the preceding version of HDR.
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        VkMemoryBarrier2 jobs{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        if (first & (fl::Jobs | fl::RayList | fl::Mirrored)) {      // (the tiles and records; the ray list; the records told)
            jobs.srcStageMask = (first & fl::Jobs) ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : compute;
            jobs.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            jobs.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | compute;
            jobs.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &jobs;
        }
        VkImageMemoryBarrier2 hdr{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        if (first & (fl::Hdr | fl::Lamp | fl::Mirrored)) {
            const bool draw = (first & fl::Hdr) != 0;
            hdr.srcStageMask = draw ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : compute;
            hdr.srcAccessMask = draw ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            hdr.dstStageMask = compute;
            hdr.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            hdr.oldLayout = lit_layout;
            hdr.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            hdr.srcQueueFamilyIndex = hdr.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            hdr.image = scene_color_image_;
            hdr.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &hdr;
            lit_layout = hdr.newLayout;
        }
        vkCmdPipelineBarrier2(cmd, &dependency);
    }, [&](const render::Pass& pass) {
        switch (pass.mode) {
        case fl::kLight:
            if (dl_split().pipeline && !dl_one_draw()) {      // the sky and pre-lit pixels, marked; then the lit ones
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dl_split().pipeline);
                vkCmdDraw(cmd, 3, 1, 0, 0);
                if (prof_detail_) prof_mark(cmd, "deferred_lighting_mask");
                DlSplit& s = dl_split();
                for (size_t k = 0; k < std::size(kDlKinds); ++k) {
                    if (s.kind_job[k].valid() && s.kind_job[k].wait_for(std::chrono::seconds(0)) == std::future_status::ready) s.kind[k] = s.kind_job[k].get();
                    vp.minDepth = vp.maxDepth = kDlKinds[k].mark;
                    vkCmdSetViewport(cmd, 0, 1, &vp);
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s.kind[k] ? s.kind[k] : deferred_lighting_pipeline_);
                    vkCmdDraw(cmd, 3, 1, 0, 0);
                    if (prof_detail_) prof_mark(cmd, kDlKinds[k].name);
                }
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, deferred_lighting_pipeline_);
            }
            vp.minDepth = vp.maxDepth = kDlMaskOther;
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRendering(cmd);
            break;
        case fl::kLampFilter:
            if (!lamp_dn_dispatch(cmd, deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, render_extent_, filter_tiles_)) return;
            break;
        case fl::kReflFilter:
            if (!refl_dn_dispatch(cmd, deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, render_extent_, filter_tiles_)) return;
            break;
        default:
            refl_tr_dispatch(cmd, pass.mode == fl::kReflList ? ReflStep::List : ReflStep::Trace,
                             deferred_lighting_pipeline_layout_, deferred_lighting_desc_set_, filter_tiles_);
        }
        prof_mark(cmd, pass.name);
    });
    // Only the optional screen march needs a history copy.
    light_port_finish_lit(cmd, device_, allocator_, scene_color_image_, lit_layout,
                          render_extent_, scene_color_format_, frame_number_);
}

} // namespace vibe
