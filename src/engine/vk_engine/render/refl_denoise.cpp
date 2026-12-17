// The glossy reflection filter (2026-12-13, agent "render"; docs/ARCHITECTURE.md "The glossy reflection's filter").
// Without Ray Reconstruction the lighting pass's one glossy ray a pixel stayed as grain on polished metal, stone and
// car paint. The lighting pass leaves per pixel what the ray brought and its weight in the picture (binding 49:
// deferred_lighting.frag "THE GLOSSY REFLECTION, FILTERED"); shaders/refl_dn.comp averages the ray over alike pixels and
// frames and corrects the lit picture in place, after the lamps' shadow filter, before the upscaler.
// Bindings 49 (the record), 50 / 51 (the history, by turn) of the lighting pass's set; 48 is the lit picture (as for
// lamp_denoise.cpp). Not run while Ray Reconstruction denoises the ray itself. VIBE_REFL_DN=0: off.
#include "engine/vk_engine/render/refl_denoise.h"
#include "engine/vk_pipelines.h"
#include "engine/vk_initializers.h"
#include "engine/log.h"

#include <cstdlib>
#include <string>

namespace vibe {

namespace {

struct Img { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; VkImageView view = VK_NULL_HANDLE; };

struct ReflDn {
    VkDevice   dev = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    bool       failed = false;
    Img        aux, hist[2], dummy_u, dummy;
    VkExtent2D ext{ 0, 0 };
};
ReflDn g;

bool want() {
    static const bool off = [] { const char* e = std::getenv("VIBE_REFL_DN"); return e && e[0] == '0'; }();      // VIBE_REFL_DN=0: the glossy reflection filter off (the lighting as before)
    return !off && !g.failed;
}

bool make_image(VmaAllocator al, VkExtent2D e, Img& o, VkFormat fmt) {
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = { e.width, e.height, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(al, &ici, &aci, &o.image, &o.alloc, nullptr) != VK_SUCCESS) { o = Img{}; return false; }
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = o.image; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = fmt;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    return vkCreateImageView(g.dev, &vci, nullptr, &o.view) == VK_SUCCESS;
}
void free_image(VmaAllocator al, Img& o) {
    if (o.view) vkDestroyImageView(g.dev, o.view, nullptr);
    if (o.image) vmaDestroyImage(al, o.image, o.alloc);
    o = Img{};
}
void free_pictures(VmaAllocator al) {
    free_image(al, g.aux); free_image(al, g.hist[0]); free_image(al, g.hist[1]);
    g.ext = { 0, 0 };
}
void initialize(VkCommandBuffer cb, const Img& im) {
    vkinit::transition_image(cb, im.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
}
} // namespace

bool refl_dn_active() { return want() && g.pipe && g.aux.view && g.hist[1].view; }

bool refl_dn_stale(VkExtent2D ext, bool enabled) {
    if (!g.dummy.view) return true;
    if (!enabled || !want()) return g.aux.image != VK_NULL_HANDLE;
    return !g.pipe || g.ext.width != ext.width || g.ext.height != ext.height;
}

void refl_dn_prepare(VkDevice dev, VmaAllocator al, VkCommandBuffer cb, VkPipelineCache cache,
                     VkPipelineLayout layout, VkExtent2D ext, bool enabled) {
    g.dev = dev;
    if (!g.dummy.view) {
        make_image(al, { 8, 8 }, g.dummy_u, VK_FORMAT_R32G32B32A32_UINT);
        make_image(al, { 8, 8 }, g.dummy, VK_FORMAT_R32G32B32A32_UINT);
        initialize(cb, g.dummy_u); initialize(cb, g.dummy);
    }
    if (!enabled || !want()) { free_pictures(al); return; }
    if (!g.pipe) {
        VkShaderModule m = vkpipe::load_shader_module(dev, std::string(VIBE_SHADER_DIR) + "/refl_dn.comp.spv");
        if (m) {
            VkComputePipelineCreateInfo cci{};
            cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            cci.stage.module = m;
            cci.stage.pName = "main";
            cci.layout = layout;
            if (vkCreateComputePipelines(dev, cache, 1, &cci, nullptr, &g.pipe) != VK_SUCCESS) g.pipe = VK_NULL_HANDLE;
            vkDestroyShaderModule(dev, m, nullptr);
        }
        if (!g.pipe) { g.failed = true; log::info("[refl-dn] the glossy reflection filter could not be made: none"); return; }
    }
    if (g.ext.width == ext.width && g.ext.height == ext.height) return;
    free_pictures(al);
    if (!make_image(al, ext, g.aux, VK_FORMAT_R32G32B32A32_UINT) ||
        !make_image(al, ext, g.hist[0], VK_FORMAT_R32G32B32A32_UINT) ||
        !make_image(al, ext, g.hist[1], VK_FORMAT_R32G32B32A32_UINT)) {
        free_pictures(al);
        g.failed = true;
        log::info("[refl-dn] no memory for the glossy reflection filter: none");
        return;
    }
    initialize(cb, g.aux); initialize(cb, g.hist[0]); initialize(cb, g.hist[1]);
    g.ext = ext;
    log::infof("[refl-dn] the glossy reflection filter, %ux%u", ext.width, ext.height);
}

void refl_dn_bindings(VkImageView views[3]) {
    const bool on = refl_dn_active();
    views[0] = on ? g.aux.view : g.dummy_u.view;
    views[1] = on ? g.hist[0].view : g.dummy.view;
    views[2] = on ? g.hist[1].view : g.dummy.view;
}

bool refl_dn_dispatch(VkCommandBuffer cmd, VkPipelineLayout layout, VkDescriptorSet set, VkExtent2D ext, VkBuffer tiles) {
    if (!refl_dn_active() || g.ext.width != ext.width || g.ext.height != ext.height) return false;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g.pipe);
    vkCmdDispatchIndirect(cmd, tiles, 16);
    return true;
}

void refl_dn_destroy(VkDevice dev, VmaAllocator al) {
    if (!g.dev) g.dev = dev;
    free_pictures(al);
    free_image(al, g.dummy); free_image(al, g.dummy_u);
    if (g.pipe) vkDestroyPipeline(dev, g.pipe, nullptr);
    g.pipe = VK_NULL_HANDLE;
    g.failed = false;
}

} // namespace vibe
