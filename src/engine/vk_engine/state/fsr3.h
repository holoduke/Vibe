#pragma once
// FSR SDK upscaler and frame generation (fsr3.cpp): its state.
//
// Private to the files that implement it - vk_engine.h only knows the name of this struct
// and holds a pointer to it (fsr3_), so a change here rebuilds those files and not the
// whole engine. Created and freed in vk_engine/private_state.cpp.

#include "engine/vk_engine.h"

namespace vibe {

// FSR 3 can run in this exe: built in, and its loader DLL is next to the exe and loads (fsr3.cpp).
bool fsr3_dll_usable();

// The two masks FSR 3 is given and the pass that writes them (fsr3.cpp fsr3_mask_record).
struct Fsr3Mask {
    VkDescriptorSetLayout dsl    = VK_NULL_HANDLE;
    VkPipelineLayout      layout = VK_NULL_HANDLE;
    VkPipeline            pipe   = VK_NULL_HANDLE;
    VkDescriptorPool      pool   = VK_NULL_HANDLE;
    VkDescriptorSet       sets[2] = {};       // [0]: compared with the copy from before the effects; [1]: no copy this frame
    VkImage               image[2] = {};      // reactive, composition: R8 at render size
    VmaAllocation         alloc[2] = {};
    VkImageView           view[2]  = {};
    VkExtent2D            extent{};
    uint64_t              frame = ~0ull;      // the frame they were written: the dispatch hands them over only then
    bool                  failed = false;     // could not be made: FSR 3 runs without masks
};

struct VulkanEngine::Fsr3State {
    Fsr3Mask mask;
    char upscale_provider[128]{}, generation_provider[128]{}, swapchain_provider[128]{};
    bool immediate = false;
    bool anti_lag_on = false;
    float shown_fps = 0.0f;
    // FSR SDK 2.4 Vulkan loader. The selected provider is reported per context.
    void*         upscaler_context = nullptr;  // ffxContext (opaque)
    bool          context_valid    = false;
    bool          reset_history    = true;
    // Set when init_fsr3() AVs inside the SDK — sticks for the process
    // lifetime so we never retry. UI auto-reverts to FSR2 backend.
    bool          fatal            = false;
    // The settings asked for an upscaler and this exe has none it can run (engine/upscale_plan.h,
    // setup.cpp apply_vendor_upscaler_defaults): the world is drawn at the window's size for this run.
    bool          no_upscaler      = false;
    VkImage       output_image = VK_NULL_HANDLE;
    VmaAllocation output_alloc = nullptr;
    VkImageView   output_view  = VK_NULL_HANDLE;
    // Frame interpolation has its own effect context and frame sequence.
    void*         fg_context       = nullptr;
    bool          fg_context_valid = false;
    bool          fg_fatal         = false;
    uint64_t      fg_frame_id      = 0;  // must increment by exactly 1
    // --- FSR3 SwapChain proxy (session 4 of docs/fsr3_plan.md) ---
    // The SDK takes ownership of our VkSwapchainKHR and gives back its
    // own wrapped handle plus a function table that REPLACES
    // vkAcquireNextImageKHR / vkQueuePresentKHR. The engine then routes
    // every acquire/present through SDK-provided pointers — when FG is
    // active, those functions internally pace + insert generated frames
    // into the present chain.
    //
    // Lazy: created when fg_enabled goes true, destroyed when it goes
    // false. SEH-guarded init falls back to plain swapchain on AV.
    void* swapchain_context = nullptr;  // ffxContext (opaque)
    bool  swapchain_active  = false;
    bool  swapchain_init_pending = false;   // draw() asks; run() creates between frames
    bool  swapchain_fatal   = false;
    // Extra graphics-family queues for the SDK's distinct-queue check.
    // Pulled at device-create when we requested 4 queues; null on
    // hardware that exposes only 1 graphics queue (FG then unavailable).
    VkQueue extra_queue_present = VK_NULL_HANDLE;
    VkQueue extra_queue_acquire = VK_NULL_HANDLE;
    VkQueue extra_queue_compute = VK_NULL_HANDLE;
    // SDK-provided replacement function pointers — populated after a
    // successful init via ffxQuery. Plain Vulkan when active==false.
    PFN_vkAcquireNextImageKHR  acquire_fn = nullptr;
    PFN_vkQueuePresentKHR      present_fn = nullptr;
    PFN_vkGetSwapchainImagesKHR get_images_fn = nullptr;
    // The SDK's replacement of vkDestroySwapchainKHR (ffxQueryDescSwapchainReplacementFunctionsVK::
    // pOutDestroySwapchainFFXAPI). Destroying the swapchain CONTEXT does not free the swapchain:
    // the proxy (its presenter thread and the real VkSwapchainKHR, which owns the window's
    // surface) lives on until this is called. Not calling it left the surface "in use" and every
    // plain-swapchain build after a teardown failed with VK_ERROR_NATIVE_WINDOW_IN_USE_KHR.
    void (*destroy_swapchain_fn)(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks*, void*) = nullptr;
    uint64_t (*get_present_count_fn)(VkSwapchainKHR) = nullptr;   // presents on the real swapchain (real + generated)
    uint64_t ratio_presents0 = 0, ratio_frames0 = 0, ratio_generated0 = 0;   // the ratio log's window (fsr3_fg_ratio_tick)
    double   ratio_t0 = 0.0, next_present_log = 0.0;
    // Frame-generation auto off/on (frame.cpp, by render frame time). It only switches
    // generation in the FG configure call; the proxy swapchain stays. It waits while the
    // background shader builds run and for a while after start (that low frame rate is the
    // compile, not the scene). hold_until_s: glfwGetTime() before which nothing is decided.
    double fg_auto_hold_until_s = 0.0;
    double fg_auto_last_flip_s  = 0.0;
    double fg_auto_cond_since_s = 0.0;   // since when the switch's condition has held (0: it does not)
    // Plain swapchain rebuild after a proxy teardown that failed: retried from run() each
    // loop pass until this time (glfwGetTime), then the error stands.
    bool   plain_rebuild_pending  = false;
    double plain_rebuild_deadline = 0.0;
    // Session 5 — UI mask via HUDLessColor. Snapshot of swapchain
    // post-compose pre-ImGui each frame; SDK uses it to extract UI
    // pixels by diffing against the final backbuffer (with HUD).
    VkImage       hudless_image = VK_NULL_HANDLE;
    VmaAllocation hudless_alloc = nullptr;
    VkImageView   hudless_view  = VK_NULL_HANDLE;
};

} // namespace vibe
