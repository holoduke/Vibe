#pragma once
// The movie recorder (F6 record / continue, F7 pause, F7 again save): the game's picture, without the HUD, the
// stats or any menu, as an H.264 .mp4 in videos/ - encoded by an ffmpeg child process fed raw frames on its stdin.
// The keys, the clock and the frame stamping are in engine/video_rec_logic.h (unit-tested); this is the Vulkan
// readback (a ring of host buffers read a frame or two later - the frame never waits for it), the writer thread
// and the ffmpeg process. docs/ARCHITECTURE.md "Movie recorder".
#include <cstdint>
#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

namespace vibe::video_rec {

// Once, after the device exists: looks for ffmpeg and tries the GPU's encoder in the background.
// vendor: 1 NVIDIA, 2 AMD, 0 other.
void init(VkDevice device, VmaAllocator allocator, int vendor);

// Every frame, before the UI is built: this frame's key edges (F6 / F7, or the test hook's), the frame time.
void update(bool f6, bool f7, float frame_dt, int fps_setting, uint64_t frame_number, bool audio);

// In the frame's command buffer, right after the compose pass (tonemapped, upscaled; before the UI): the picture
// is copied to a free host buffer, when recording. `image` is in COLOR_ATTACHMENT_OPTIMAL and is left so.
// `signal_value`: the graphics timeline value this frame's submit signals.
void record_copy(VkCommandBuffer cmd, VkImage image, VkExtent2D extent, bool hdr, float hdr_paper_nits,
                 uint64_t signal_value);

// Every frame: the host buffers the GPU has finished go to the writer (never waits).
void poll(VkDevice device, VkSemaphore timeline);

// The notices ("Recording", "Paused ...", "Saved: ...") and the REC dot - drawn with the UI, so never in the video.
void draw_hud();

bool active();   // recording or paused

// At exit (after the device is idle): a recording still running is saved; the buffers are freed.
void shutdown();

}  // namespace vibe::video_rec
