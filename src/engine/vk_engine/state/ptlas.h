#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <algorithm>
#include <cstdlib>

namespace vibe::ptlas {
// A PTLAS has no VkAccelerationStructureKHR handle. Expose both kinds
// through the same address block (OpConvertUToAccelerationStructureKHR).
inline VkDeviceAddress address = 0;
inline bool active() { return address != 0; }
inline VkDescriptorBufferInfo binding{};

inline uint32_t capacity() {
    const char* e = std::getenv("VIBE_TLAS_MAX");
    return uint32_t(std::clamp(e ? std::atol(e) : 32768L, 4096L, 65536L));
}
} // namespace vibe::ptlas
