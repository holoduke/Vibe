// The glossy reflection filter (render/refl_denoise.cpp, shaders/refl_dn.comp; docs/ARCHITECTURE.md "The glossy
// reflection's filter", 2026-12-13). Its own header, as lamp_denoise.h.
#pragma once

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

namespace vibe {
// _stale: the pictures must be made again for this size or switch (call _prepare with the GPU idle);
// _bindings: the views of the lighting set's bindings 50 / 51 (the history; the record it filters is refl_trace.h's);
// The shared tile list and pixel masks are reset in deferred_lighting.cpp.
bool refl_dn_stale(VkExtent2D ext, bool enabled);
void refl_dn_prepare(VkDevice dev, VmaAllocator al, VkCommandBuffer cb, VkPipelineCache cache,
                     VkPipelineLayout layout, VkExtent2D ext, bool enabled);
void refl_dn_bindings(VkImageView views[2]);
bool refl_dn_active();
bool refl_dn_dispatch(VkCommandBuffer cmd, VkPipelineLayout layout, VkDescriptorSet set, VkExtent2D ext, VkBuffer tiles);
void refl_dn_destroy(VkDevice dev, VmaAllocator al);
}
