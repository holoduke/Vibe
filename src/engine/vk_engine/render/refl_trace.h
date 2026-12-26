// Reflections in a pass of their own (render/refl_trace.cpp, shaders/refl_list.comp, refl_trace.comp;
// docs/systems/rendering.md "Reflections in a pass of their own", 2026-12-26).
#pragma once

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

namespace vibe {
// _start: the two programs, built beside the rest of the start-up (no wait: until they are there the lighting pass mirrors the
// sky's and the ground's gradient); _stale / _prepare: the record and the ray list for this size (the GPU idle);
// _active: the pass runs this frame; _record / _rays: the lighting set's bindings 49 and 54.
void refl_tr_start(VkDevice dev, VkPipelineCache cache, VkPipelineLayout layout, bool position_fetch);
bool refl_tr_stale(VkExtent2D ext, bool enabled);
void refl_tr_prepare(VmaAllocator al, VkDevice dev, VkCommandBuffer cb, VkExtent2D ext, bool enabled);
bool refl_tr_active();
VkImageView refl_tr_record();
VkBuffer refl_tr_rays();
void refl_tr_reset(VkCommandBuffer cmd);      // the list's head, before the lighting pass (a transfer write)
enum class ReflStep { List, Trace };
void refl_tr_dispatch(VkCommandBuffer cmd, ReflStep step, VkPipelineLayout layout, VkDescriptorSet set, VkBuffer tiles);
void refl_tr_destroy(VkDevice dev, VmaAllocator al);
}
