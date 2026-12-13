// The glossy reflection filter (render/refl_denoise.cpp, shaders/refl_dn.comp; docs/ARCHITECTURE.md "The glossy
// reflection's filter", 2026-12-13). Its own header, as lamp_denoise.h.
#pragma once

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

namespace vibe {
// _stale: the pictures must be made again for this size or switch (call _prepare with the GPU idle);
// _bindings: the views of the lighting set's bindings 49 (the lighting pass's record), 50 / 51 (the history);
// _begin: before the lighting pass - the record cleared; _dispatch: after it, with the lit picture (staging) in
// GENERAL layout - returns false (and records nothing) when the filter is off. rr: Ray Reconstruction denoises the
// ray itself this frame (the lighting pass writes no record then): nothing is done.
bool refl_dn_stale(VkExtent2D ext);
void refl_dn_prepare(VkDevice dev, VmaAllocator al, VkCommandBuffer cb, VkPipelineCache cache,
                     VkPipelineLayout layout, VkExtent2D ext);
void refl_dn_bindings(VkImageView views[3]);
bool refl_dn_active();
void refl_dn_begin(VkCommandBuffer cmd, bool rr);
bool refl_dn_dispatch(VkCommandBuffer cmd, VkPipelineLayout layout, VkDescriptorSet set, VkExtent2D ext, bool rr);
void refl_dn_destroy(VkDevice dev, VmaAllocator al);
}
