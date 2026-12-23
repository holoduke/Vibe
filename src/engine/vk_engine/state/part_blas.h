#pragma once
// COMPACTED RAY-TRACING STRUCTURES OF THE MESH PARTS (render/part_blas.cpp; the rule: engine/part_blas_rule.h).
//
// A mesh part's record (VulkanEngine::CastleMeshGpu) holds its structure by value - handle, buffer,
// allocation, address - and records are copied about freely (a place's part into its slot, a part
// into a grave list). So a structure cannot simply be exchanged for a smaller copy after its build:
// nobody knows where the records are. Instead:
//   - a structure that may be compacted gets a NUMBER at its build (`blas_id`, never used twice),
//     which travels with the record like its other fields;
//   - this table maps the number to the compacted copy once there is one;
//   - whoever needs the address rays trace asks `partblas::addr(record)` (the TLAS build), whoever asks
//     whether it can be traced yet `partblas::pending(record)`, and whoever frees a part's structure
//     calls `partblas::destroy` (which frees the copy too).
// Some frames after the switch the ORIGINAL structure and its buffer are freed. From then on the
// record's `blas`, `blas_buf`, `blas_alloc` and `blas_addr` name things that are gone: they are only
// ever passed to the three functions above, which know.
//
// RULES for a part built with `compact = true` (build_mesh_part_blas):
//   - its record is copied WHOLE (struct assignment), or with `blas_id` among the fields copied - a copy
//     without the number would trace and free the original (the cars: jeep.cpp resolve_vehicle_part and
//     car_damage.cpp use_car_geometry copy a kind's structure field by field, the number with it);
//   - its structure is never built again in place (a dented car's OWN copies are: car_damage.cpp car_mesh_write
//     makes them with number 0 - only the kinds' shared structures are compacted, since 2026-12-20);
//   - it is freed through `partblas::destroy`.
//
// VIBE_NO_BLAS_COMPACT=1: every structure stays as built (to compare).
// Main thread only, except `addr` / `pending`, which the TLAS build's workers may call for parts
// the frame thread has asked about already this frame (they only read then).
#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>

#include <atomic>
#include <cstdint>
#include <vector>

namespace vibe {
bool gpu_async_as_pending(uint64_t as_handle);      // (engine/mesh.h)
}

namespace vibe::partblas {

struct Ctx {
    VkDevice     device = VK_NULL_HANDLE;
    VmaAllocator allocator = nullptr;
    VkQueue      queue = VK_NULL_HANDLE;          // the queue the parts' builds are submitted to
    uint32_t     family = 0;
    bool         shared = false;                  // the structures' buffers are shared with the compute queue's family
    uint32_t     families[2] = { 0, 0 };
    uint64_t     frame = 0;
    uint32_t     frames_in_flight = 2;
};

bool enabled();
// A number for a structure about to be built that may be compacted (never 0, never twice).
uint64_t new_id();

// Where a structure that will be compacted, and build scratch, is allocated (VmaAllocationCreateInfo::pool; null: the shared
// blocks). Destroyed with the allocator.
VmaPool build_pool(VmaAllocator allocator);
void destroy_build_pool(VmaAllocator allocator);

// One structure just built in `cb` (with ALLOW_COMPACTION) that may be compacted.
struct Built {
    uint64_t id = 0;
    VkAccelerationStructureKHR as = VK_NULL_HANDLE;
    VkBuffer      buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkDeviceSize  size = 0;
};
// Recorded into the command buffer that builds them, after the builds: asks each one's compacted size.
void record_queries(VkDevice device, VkCommandBuffer cb, const std::vector<Built>& built);

// Once a frame: reads the answers that have come, starts the copies (a few a frame), switches to the
// copies that are done and frees the originals whose frames are over.
void tick(const Ctx& c);

// Frees a part's structure, whatever became of it. `id`, `as`, `buf`, `alloc`: the record's own fields.
void destroy(VkDevice device, VmaAllocator allocator, uint64_t id, VkAccelerationStructureKHR as, VkBuffer buf, VmaAllocation alloc);

// At shutdown, after every part was freed: the query pool.
void shutdown(VkDevice device);

// The table's lookup (use `addr`): the copy's address when the structure has switched to it, else `built`.
VkDeviceAddress lookup(uint64_t id, VkDeviceAddress built);
// Changes whenever a structure switched to its copy or a compacted one was freed. Never 0.
extern std::atomic<uint32_t> g_gen;

// The address rays trace for this part: its compacted copy's when there is one, else the one it
// was built with. The answer is kept in the record until the table changes.
template <class Part>
inline VkDeviceAddress addr(const Part& g) {
    if (!g.blas_id || !g.blas_addr) return g.blas_addr;          // (never to be compacted, or no structure at all)
    const uint32_t gen = g_gen.load(std::memory_order_relaxed);
    if (g.blas_live_gen == gen) return g.blas_live;
    const VkDeviceAddress a = lookup(g.blas_id, g.blas_addr);
    g.blas_live = a; g.blas_live_gen = gen;
    return a;
}
// Is the part's structure still being written (its build not over)? One that switched to its copy is not -
// and its old handle, which may by now be another structure's, is not asked about.
template <class Part>
inline bool pending(const Part& g) {
    if (g.blas_id && addr(g) != g.blas_addr) return false;
    return gpu_async_as_pending(uint64_t(g.blas));
}

}  // namespace vibe::partblas
