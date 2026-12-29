// macOS only: no movie recorder yet (engine/video_rec.cpp drives ffmpeg through Windows pipes).
#include "engine/video_rec.h"

namespace vibe::video_rec {
void init(VkDevice, VmaAllocator, int) {}
void update(bool, bool, float, int, uint64_t, bool) {}
void record_copy(VkCommandBuffer, VkImage, VkExtent2D, bool, float, uint64_t) {}
void poll(VkDevice, VkSemaphore) {}
void draw_hud() {}
bool active() { return false; }
void shutdown() {}
}  // namespace vibe::video_rec
