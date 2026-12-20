#pragma once
// device_limits.h - what the game needs of a graphics card's limits, asked once at start-up
// (vk_engine/core/setup.cpp init_vulkan, right after the card is chosen).
//
// Two of the game's blocks are larger than what Vulkan promises on every device:
//   * the scene block (SceneUBO) is one uniform buffer of some 42 KB; the promise for
//     maxUniformBufferRange is 16384 bytes;
//   * the per-draw push constants (PushConstants, the compose pass's block and a few others) are
//     256 bytes; the promise for maxPushConstantsSize is 128 bytes.
// Every desktop card the game otherwise runs on offers more than both. A device that does not would
// fail much later, in a pipeline layout or a descriptor write, with a message that names neither:
// this says it in words, with the numbers.

#include <cstdint>
#include <string>

namespace vibe::device_limits {

struct Need {
    uint32_t uniform_bytes = 0;     // the largest uniform buffer range bound (the scene block)
    uint32_t push_bytes = 0;        // the largest push-constant block
};

// Empty when the device is enough; otherwise the message to stop with.
inline std::string problem(uint32_t max_uniform_buffer_range, uint32_t max_push_constants_size, const Need& need) {
    std::string out;
    if (max_uniform_buffer_range < need.uniform_bytes)
        out += "its largest uniform buffer is " + std::to_string(max_uniform_buffer_range) + " bytes and the scene block needs " +
               std::to_string(need.uniform_bytes) + " (maxUniformBufferRange)";
    if (max_push_constants_size < need.push_bytes) {
        if (!out.empty()) out += "; ";
        out += "its push constants hold " + std::to_string(max_push_constants_size) + " bytes and a draw needs " +
               std::to_string(need.push_bytes) + " (maxPushConstantsSize)";
    }
    if (!out.empty()) out = "This graphics card or its driver cannot run the game: " + out + ". A newer driver may help.";
    return out;
}

}  // namespace vibe::device_limits
