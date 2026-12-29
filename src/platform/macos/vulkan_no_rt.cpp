// macOS only. MoltenVK has no acceleration structures and no ray queries. The engine's own files stay as they are:
// this file defines the few Vulkan entry points that matter in the program itself, in front of the loader's.
//   - the acceleration structure functions do nothing (the shaders of this build are compiled so that every ray
//     misses: tools/cmake/macos.cmake, VIBE_PLATFORM_SHADER_DEFS), and every structure is a few bytes;
//   - a query pool for compacted sizes is a stand-in that answers with that size.
#include "spirv_tables.h"

#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <mutex>
#include <unordered_set>
#include <vector>

namespace {
constexpr VkDeviceSize kFakeSize = 256;
constexpr VkDeviceAddress kFakeAddressBase = 0x100000000000ull;
constexpr VkBufferUsageFlags kAsUsage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                                        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;

template <class F> F next(const char* name) { return reinterpret_cast<F>(::dlsym(RTLD_NEXT, name)); }

std::mutex g_mutex;
std::unordered_set<VkQueryPool> g_size_pools;
bool size_pool(VkQueryPool p) { std::lock_guard lock(g_mutex); return g_size_pools.count(p) != 0; }

VKAPI_ATTR VkResult VKAPI_CALL as_create(VkDevice, const VkAccelerationStructureCreateInfoKHR*, const VkAllocationCallbacks*, VkAccelerationStructureKHR* out) {
    static std::atomic<uint64_t> n{ 1 };
    *out = (VkAccelerationStructureKHR)(n.fetch_add(1));
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL as_destroy(VkDevice, VkAccelerationStructureKHR, const VkAllocationCallbacks*) {}
VKAPI_ATTR void VKAPI_CALL as_build(VkCommandBuffer, uint32_t, const VkAccelerationStructureBuildGeometryInfoKHR*, const VkAccelerationStructureBuildRangeInfoKHR* const*) {}
VKAPI_ATTR VkDeviceAddress VKAPI_CALL as_address(VkDevice, const VkAccelerationStructureDeviceAddressInfoKHR* i) {
    return kFakeAddressBase + uint64_t(i->accelerationStructure) * kFakeSize;
}
VKAPI_ATTR void VKAPI_CALL as_sizes(VkDevice, VkAccelerationStructureBuildTypeKHR, const VkAccelerationStructureBuildGeometryInfoKHR*, const uint32_t*, VkAccelerationStructureBuildSizesInfoKHR* s) {
    s->accelerationStructureSize = s->buildScratchSize = s->updateScratchSize = kFakeSize;
}
VKAPI_ATTR void VKAPI_CALL as_write(VkCommandBuffer, uint32_t, const VkAccelerationStructureKHR*, VkQueryType, VkQueryPool, uint32_t) {}
VKAPI_ATTR void VKAPI_CALL as_copy(VkCommandBuffer, const VkCopyAccelerationStructureInfoKHR*) {}
// GLFW looks for a Vulkan loader by a bare name, which finds none in Homebrew's folder: it gets the one the game is linked with.
__attribute__((constructor)) void glfw_loader() { glfwInitVulkanLoader(vkGetInstanceProcAddr); }

// What the engine destroys once its own frames are done with it, Metal can still have in use: MoltenVK declares every buffer
// with an address, and every picture in a table of textures, as used by every pass - a GPU address fault, and the game ended.
// It is kept for kKeep first, longer than any frame in flight, and then destroyed in the same order.
struct Late { std::chrono::steady_clock::time_point at; VkDevice device; uint64_t handle; void (*destroy)(VkDevice, uint64_t); };
constexpr auto kKeep = std::chrono::milliseconds(1000);
std::mutex g_late_mutex;
std::deque<Late> g_late;

void destroy_late(bool all) {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock(g_late_mutex);
    while (!g_late.empty() && (all || now - g_late.front().at > kKeep)) {
        const Late l = g_late.front();
        g_late.pop_front();
        l.destroy(l.device, l.handle);
    }
}
void keep(VkDevice d, uint64_t handle, void (*destroy)(VkDevice, uint64_t)) {
    if (!handle) return;
    { std::lock_guard lock(g_late_mutex); g_late.push_back({ std::chrono::steady_clock::now(), d, handle, destroy }); }
    destroy_late(false);
}
}  // namespace

extern "C" {

// The loader lists MoltenVK only to a program that asks for portability drivers (vk-bootstrap does; the engine's look
// at the GPU's vendor does not).
VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(const VkInstanceCreateInfo* ci, const VkAllocationCallbacks* a, VkInstance* out) {
    static const auto real = next<PFN_vkCreateInstance>("vkCreateInstance");
    if (ci->flags & VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR) return real(ci, a, out);
    std::vector<const char*> ext(ci->ppEnabledExtensionNames, ci->ppEnabledExtensionNames + ci->enabledExtensionCount);
    ext.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    VkInstanceCreateInfo c = *ci;
    c.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    c.enabledExtensionCount = uint32_t(ext.size());
    c.ppEnabledExtensionNames = ext.data();
    return real(&c, a, out);
}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice device, const char* name) {
    static const struct { const char* name; PFN_vkVoidFunction f; } kOwn[] = {
        { "vkCreateAccelerationStructureKHR", (PFN_vkVoidFunction)&as_create },
        { "vkDestroyAccelerationStructureKHR", (PFN_vkVoidFunction)&as_destroy },
        { "vkCmdBuildAccelerationStructuresKHR", (PFN_vkVoidFunction)&as_build },
        { "vkGetAccelerationStructureDeviceAddressKHR", (PFN_vkVoidFunction)&as_address },
        { "vkGetAccelerationStructureBuildSizesKHR", (PFN_vkVoidFunction)&as_sizes },
        { "vkCmdWriteAccelerationStructuresPropertiesKHR", (PFN_vkVoidFunction)&as_write },
        { "vkCmdCopyAccelerationStructureKHR", (PFN_vkVoidFunction)&as_copy },
        { "vkDestroyBuffer", (PFN_vkVoidFunction)&vkDestroyBuffer },
        { "vkDestroyBufferView", (PFN_vkVoidFunction)&vkDestroyBufferView },
        { "vkDestroyImage", (PFN_vkVoidFunction)&vkDestroyImage },
        { "vkDestroyImageView", (PFN_vkVoidFunction)&vkDestroyImageView },
        { "vkDestroyPipeline", (PFN_vkVoidFunction)&vkDestroyPipeline },
        { "vkFreeMemory", (PFN_vkVoidFunction)&vkFreeMemory },
    };
    for (const auto& o : kOwn) if (std::strcmp(o.name, name) == 0) return o.f;
    static const auto real = next<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
    return real(device, name);
}

// Each of MoltenVK's families has one queue; asked for a second one it reads past its list. "None" is an answer the
// engine knows (no frame generation).
VKAPI_ATTR void VKAPI_CALL vkGetDeviceQueue(VkDevice d, uint32_t family, uint32_t index, VkQueue* out) {
    static const auto real = next<PFN_vkGetDeviceQueue>("vkGetDeviceQueue");
    if (index) { *out = VK_NULL_HANDLE; return; }
    real(d, family, index, out);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(VkDevice d, const VkBufferCreateInfo* ci, const VkAllocationCallbacks* a, VkBuffer* out) {
    static const auto real = next<PFN_vkCreateBuffer>("vkCreateBuffer");
    VkBufferCreateInfo c = *ci;
    // At every draw MoltenVK declares every buffer with an address to Metal, and here each mesh has one for its rays: that
    // was over half of the frame's CPU time. No ray reads them; what does without rays is off (platform.cpp: the far shadow
    // of objects, the batched parts).
    if (c.usage & kAsUsage) c.usage &= ~VkBufferUsageFlags(VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
    c.usage &= ~kAsUsage;
    if (!c.usage) c.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    return real(d, &c, a, out);
}

// (spirv_tables.h: without it the grass placement alone takes 470 ms a frame)
VKAPI_ATTR VkResult VKAPI_CALL vkCreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo* ci, const VkAllocationCallbacks* a, VkShaderModule* out) {
    static const auto real = next<PFN_vkCreateShaderModule>("vkCreateShaderModule");
    const std::vector<uint32_t> code = vibe::mac::invariant_position(vibe::mac::constant_tables({ ci->pCode, ci->codeSize / 4 }));
    VkShaderModuleCreateInfo c = *ci;
    c.pCode = code.data();
    c.codeSize = code.size() * 4;
    return real(d, &c, a, out);
}

#define VIBE_MAC_LATE(Function, Handle) \
    VKAPI_ATTR void VKAPI_CALL Function(VkDevice d, Handle h, const VkAllocationCallbacks*) { \
        keep(d, (uint64_t)h, [](VkDevice dd, uint64_t hh) { \
            static const auto real = next<PFN_##Function>(#Function); \
            real(dd, (Handle)hh, nullptr); \
        }); \
    }
VIBE_MAC_LATE(vkDestroyBuffer, VkBuffer)
VIBE_MAC_LATE(vkDestroyBufferView, VkBufferView)
VIBE_MAC_LATE(vkDestroyImage, VkImage)
VIBE_MAC_LATE(vkDestroyImageView, VkImageView)
VIBE_MAC_LATE(vkDestroyPipeline, VkPipeline)
VIBE_MAC_LATE(vkFreeMemory, VkDeviceMemory)
#undef VIBE_MAC_LATE

VKAPI_ATTR void VKAPI_CALL vkDestroyDevice(VkDevice d, const VkAllocationCallbacks* a) {
    static const auto real = next<PFN_vkDestroyDevice>("vkDestroyDevice");
    destroy_late(true);
    real(d, a);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateQueryPool(VkDevice d, const VkQueryPoolCreateInfo* ci, const VkAllocationCallbacks* a, VkQueryPool* out) {
    static const auto real = next<PFN_vkCreateQueryPool>("vkCreateQueryPool");
    if (ci->queryType != VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR) return real(d, ci, a, out);
    VkQueryPoolCreateInfo c = *ci;
    c.queryType = VK_QUERY_TYPE_OCCLUSION;
    const VkResult r = real(d, &c, a, out);
    if (r == VK_SUCCESS) { std::lock_guard lock(g_mutex); g_size_pools.insert(*out); }
    return r;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyQueryPool(VkDevice d, VkQueryPool p, const VkAllocationCallbacks* a) {
    static const auto real = next<PFN_vkDestroyQueryPool>("vkDestroyQueryPool");
    { std::lock_guard lock(g_mutex); g_size_pools.erase(p); }
    real(d, p, a);
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetQueryPoolResults(VkDevice d, VkQueryPool p, uint32_t first, uint32_t count, size_t bytes, void* data, VkDeviceSize stride, VkQueryResultFlags flags) {
    static const auto real = next<PFN_vkGetQueryPoolResults>("vkGetQueryPoolResults");
    if (!size_pool(p)) return real(d, p, first, count, bytes, data, stride, flags);
    const size_t word = (flags & VK_QUERY_RESULT_64_BIT) ? 8 : 4;
    const size_t words = (flags & VK_QUERY_RESULT_WITH_AVAILABILITY_BIT) ? 2 : 1;
    const uint64_t values[2] = { kFakeSize, 1 };
    for (uint32_t i = 0; i < count; ++i)
        for (size_t w = 0; w < words; ++w) {
            const size_t at = size_t(i) * size_t(stride) + w * word;
            if (at + word <= bytes) std::memcpy(static_cast<char*>(data) + at, &values[w], word);      // (little endian)
        }
    return VK_SUCCESS;
}

}  // extern "C"
