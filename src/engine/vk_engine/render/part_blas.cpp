// Compacted ray-tracing structures of the mesh parts: see state/part_blas.h for the design (a
// structure that may be compacted has a number that travels with its record; a table maps the
// number to the copy).
//
// A structure's life here:
//   asked    its build's command buffer also writes its compacted size into a query (record_queries);
//   copying  the build is over and the size is worth it (engine/part_blas_rule.h): a structure of that
//            size is made and the driver copies into it (its own submit, not waited for);
//   live     the copy is done: `lookup` answers with the copy's address from now on, the table's
//            generation changes (so the TLAS is built again, with the copy), and the original and its
//            buffer are freed once the frames that could still trace it are over.
// A part freed in any of these states goes through `destroy`. One whose answer was not worth a copy
// leaves the table and stays as built.

#include "engine/vk_engine/state/part_blas.h"

#include "engine/log.h"
#include "engine/mesh.h"
#include "engine/part_blas_rule.h"
#include "engine/vk_engine/internal.h"

#include <cstdlib>
#include <unordered_map>

namespace vibe::partblas {

std::atomic<uint32_t> g_gen{ 1 };
static VmaPool g_build_pool = nullptr;

namespace {

constexpr uint32_t kQueries = 4096;          // structures waiting for their size at one time; more are left as built
constexpr int      kCopiesAFrame = 64;

enum class State : uint8_t { Asked, Copying, Live };
struct Entry {
    State state = State::Asked;
    VkAccelerationStructureKHR orig = VK_NULL_HANDLE;     // null once freed (Live)
    VkBuffer      orig_buf = VK_NULL_HANDLE;
    VmaAllocation orig_alloc = nullptr;
    VkDeviceSize  orig_size = 0;
    uint32_t      query = 0;
    VkAccelerationStructureKHR tight = VK_NULL_HANDLE;
    VkBuffer      tight_buf = VK_NULL_HANDLE;
    VmaAllocation tight_alloc = nullptr;
    VkDeviceAddress tight_addr = 0;
    VkDeviceSize  tight_size = 0;
    uint64_t      free_orig_at = 0;
};

std::unordered_map<uint64_t, Entry> g_entries;          // by the structure's number
std::vector<uint64_t> g_asked, g_copying, g_keeping;    // the entries in each waiting state (keeping: live, original not freed yet)
uint64_t g_next_id = 0;
VkQueryPool g_pool = VK_NULL_HANDLE;
std::vector<uint32_t> g_free_queries;
// (the report)
uint64_t g_n_live = 0, g_bytes_built = 0, g_bytes_kept = 0, g_n_left = 0;

void forget(std::vector<uint64_t>& list, uint64_t key) {
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == key) { list[i] = list.back(); list.pop_back(); return; }
}
void bump() {
    uint32_t g = g_gen.load(std::memory_order_relaxed) + 1u;
    if (g == 0) g = 1;                                   // (0 is the records' "nothing kept")
    g_gen.store(g, std::memory_order_relaxed);
}

}  // namespace

bool enabled() {
    static const bool on = std::getenv("VIBE_NO_BLAS_COMPACT") == nullptr;      // VIBE_NO_BLAS_COMPACT=1: the mesh parts' ray-tracing structures stay as built, not exchanged for compacted copies (to compare)
    return on;
}

uint64_t new_id() { return ++g_next_id; }

VkDeviceAddress lookup(uint64_t id, VkDeviceAddress built) {
    const auto it = g_entries.find(id);
    return it != g_entries.end() && it->second.state == State::Live ? it->second.tight_addr : built;
}

void record_queries(VkDevice device, VkCommandBuffer cb, const std::vector<Built>& built) {
    if (built.empty() || !enabled()) return;
    if (!g_pool) {
        VkQueryPoolCreateInfo qpci{};
        qpci.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        qpci.queryType = VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR;
        qpci.queryCount = kQueries;
        if (vkCreateQueryPool(device, &qpci, nullptr, &g_pool) != VK_SUCCESS) { g_pool = VK_NULL_HANDLE; return; }
        g_free_queries.reserve(kQueries);
        for (uint32_t q = kQueries; q-- > 0;) g_free_queries.push_back(q);
    }
    // (the queries read the finished builds: rt_setup.cpp bake_merged_static_blas)
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask  = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    mb.dstStageMask  = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cb, &dep);
    for (const Built& b : built) {
        if (!b.id || g_free_queries.empty()) { ++g_n_left; continue; }      // (stays as built)
        const uint32_t q = g_free_queries.back();
        g_free_queries.pop_back();
        vkCmdResetQueryPool(cb, g_pool, q, 1);
        g_rt.cmd_write_as_props(cb, 1, &b.as, VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR, g_pool, q);
        Entry e;
        e.orig = b.as; e.orig_buf = b.buf; e.orig_alloc = b.alloc; e.orig_size = b.size; e.query = q;
        g_entries.emplace(b.id, e);
        g_asked.push_back(b.id);
    }
}

void tick(const Ctx& c) {
    if (g_entries.empty()) return;
    // The originals whose frames are over: they and their buffers go.
    for (size_t i = 0; i < g_keeping.size();) {
        Entry& e = g_entries[g_keeping[i]];
        if (c.frame < e.free_orig_at) { ++i; continue; }
        g_rt.destroy_as(c.device, e.orig, nullptr);
        vmaDestroyBuffer(c.allocator, e.orig_buf, e.orig_alloc);
        e.orig = VK_NULL_HANDLE; e.orig_buf = VK_NULL_HANDLE; e.orig_alloc = nullptr;
        g_keeping[i] = g_keeping.back(); g_keeping.pop_back();
    }
    // The copies that are done: traced from now on.
    bool switched = false;
    for (size_t i = 0; i < g_copying.size();) {
        Entry& e = g_entries[g_copying[i]];
        if (gpu_async_as_pending(uint64_t(e.tight))) { ++i; continue; }
        e.state = State::Live;
        e.free_orig_at = c.frame + original_keep_frames(c.frames_in_flight);
        g_keeping.push_back(g_copying[i]);
        g_copying[i] = g_copying.back(); g_copying.pop_back();
        ++g_n_live; g_bytes_built += e.orig_size; g_bytes_kept += e.tight_size;
        switched = true;
    }
    if (switched) bump();
    // The answers that have come: a copy for the ones worth it.
    struct Copy { VkAccelerationStructureKHR src, dst; };
    std::vector<Copy> copies;
    for (size_t i = 0; i < g_asked.size() && int(copies.size()) < kCopiesAFrame;) {
        const uint64_t key = g_asked[i];
        Entry& e = g_entries[key];
        if (gpu_async_as_pending(uint64_t(e.orig))) { ++i; continue; }      // (its build - and the query after it - is not over)
        VkDeviceSize size = 0;
        const VkResult r = vkGetQueryPoolResults(c.device, g_pool, e.query, 1, sizeof(size), &size, sizeof(size), VK_QUERY_RESULT_64_BIT);
        if (r == VK_NOT_READY) { ++i; continue; }
        g_free_queries.push_back(e.query);
        g_asked[i] = g_asked.back(); g_asked.pop_back();
        if (r != VK_SUCCESS || !worth_copying(e.orig_size, size)) { g_entries.erase(key); ++g_n_left; continue; }
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = size;
        bci.usage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        bci.sharingMode = c.shared ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = c.shared ? 2u : 0u;
        bci.pQueueFamilyIndices = c.shared ? c.families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (vmaCreateBuffer(c.allocator, &bci, &aci, &e.tight_buf, &e.tight_alloc, nullptr) != VK_SUCCESS) { g_entries.erase(key); ++g_n_left; continue; }
        VkAccelerationStructureCreateInfoKHR ci{};
        ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        ci.buffer = e.tight_buf;
        ci.size = size;
        ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        if (g_rt.create_as(c.device, &ci, nullptr, &e.tight) != VK_SUCCESS) {
            vmaDestroyBuffer(c.allocator, e.tight_buf, e.tight_alloc);
            g_entries.erase(key); ++g_n_left;
            continue;
        }
        e.tight_addr = as_device_address(c.device, e.tight);
        e.tight_size = size;
        e.state = State::Copying;
        g_copying.push_back(key);
        copies.push_back({ e.orig, e.tight });
    }
    if (!copies.empty()) {
        // (not waited for, as the builds: each copy is "pending" until the submit's fence - mesh.h)
        std::vector<uint64_t> pending;
        pending.reserve(copies.size());
        for (size_t i = 1; i < copies.size(); ++i) pending.push_back(uint64_t(copies[i].dst));
        gpu_async_submit(c.device, c.queue, c.family,
            [&](VkCommandBuffer cb) {
                for (const Copy& k : copies) {
                    VkCopyAccelerationStructureInfoKHR ci{};
                    ci.sType = VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR;
                    ci.src = k.src;
                    ci.dst = k.dst;
                    ci.mode = VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR;
                    g_rt.cmd_copy_as(cb, &ci);
                }
            },
            {}, uint64_t(copies.front().dst), std::move(pending));
    }
    static const bool lg = std::getenv("VIBE_LOG_VRAM") != nullptr || std::getenv("VIBE_LOG_TLAS") != nullptr;
    if (lg && c.frame % 600 == 0)
        log::infof("[part-blas] mesh parts' ray shapes: %llu compacted, %.1f MiB as built, %.1f MiB kept; %zu asked, %zu being copied, %llu left as built",
                   static_cast<unsigned long long>(g_n_live), double(g_bytes_built) / 1048576.0, double(g_bytes_kept) / 1048576.0,
                   g_asked.size(), g_copying.size(), static_cast<unsigned long long>(g_n_left));
}

void destroy(VkDevice device, VmaAllocator allocator, uint64_t id, VkAccelerationStructureKHR as, VkBuffer buf, VmaAllocation alloc) {
    if (!as) {      // (a record without a structure - a slot whose part was given back - owns nothing, whatever number it still carries)
        if (buf) vmaDestroyBuffer(allocator, buf, alloc);
        return;
    }
    const auto it = id ? g_entries.find(id) : g_entries.end();
    if (it == g_entries.end()) {      // (never asked, or left as built: the record's own fields are the structure)
        if (as) g_rt.destroy_as(device, as, nullptr);
        if (buf) vmaDestroyBuffer(allocator, buf, alloc);
        return;
    }
    Entry e = it->second;
    g_entries.erase(it);
    switch (e.state) {
        case State::Asked:
            // (the query may still be written by a command buffer on its way: the next user of the slot
            //  resets it in a later one, and reads it only after that one is over)
            forget(g_asked, id);
            g_free_queries.push_back(e.query);
            break;
        case State::Copying:
            forget(g_copying, id);
            if (gpu_async_as_pending(uint64_t(e.tight))) gpu_async_reap(device, true);      // (the copy writes into it: finish first)
            g_rt.destroy_as(device, e.tight, nullptr);
            vmaDestroyBuffer(allocator, e.tight_buf, e.tight_alloc);
            break;
        case State::Live:
            forget(g_keeping, id);
            g_rt.destroy_as(device, e.tight, nullptr);
            vmaDestroyBuffer(allocator, e.tight_buf, e.tight_alloc);
            --g_n_live; g_bytes_built -= e.orig_size; g_bytes_kept -= e.tight_size;
            bump();      // (no record may keep this copy's address)
            break;
    }
    // The original, unless it went already (the record's `as` / `buf` are the same two: not freed twice).
    if (e.orig) g_rt.destroy_as(device, e.orig, nullptr);
    if (e.orig_buf) vmaDestroyBuffer(allocator, e.orig_buf, e.orig_alloc);
}

void shutdown(VkDevice device) {
    if (!g_entries.empty())
        log::warnf("[part-blas] %zu compacted structures were never freed (a part freed without partblas::destroy)", g_entries.size());
    if (g_pool) vkDestroyQueryPool(device, g_pool, nullptr);
    g_pool = VK_NULL_HANDLE;
    g_free_queries.clear();
}

// The structures as built and their scratch: large, and gone after a few frames. In blocks of their own: between them in the
// shared blocks lay the meshes' small buffers, which stay, and eight 64 MB blocks were kept for a few MB each (2026-12-23).
VmaPool build_pool(VmaAllocator allocator) {
    static bool tried = false;
    if (g_build_pool || tried) return g_build_pool;
    tried = true;
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = 1u << 20;
    bci.usage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VmaPoolCreateInfo pci{};
    if (vmaFindMemoryTypeIndexForBufferInfo(allocator, &bci, &aci, &pci.memoryTypeIndex) != VK_SUCCESS ||
        vmaCreatePool(allocator, &pci, &g_build_pool) != VK_SUCCESS)
        g_build_pool = nullptr;                      // (no pool: the shared blocks, as before)
    return g_build_pool;
}

void destroy_build_pool(VmaAllocator allocator) {
    if (g_build_pool) vmaDestroyPool(allocator, g_build_pool);
    g_build_pool = nullptr;
}

}  // namespace vibe::partblas
