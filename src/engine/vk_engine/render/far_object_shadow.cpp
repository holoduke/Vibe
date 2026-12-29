// FAR SHADOWS OF STILL OBJECTS (2026-12-20, "rlook"; docs/systems/rendering.md "Far shadows of buildings").
//
// The ground's sun shadow from objects comes from rays: soft round the camera, one hard ray per pixel out to
// 700 - 900 m (terrain_rm_sun.glsl "far field"). Past that only the ground's own relief and the distant trees'
// cached grid (nature/tree_shadows.cpp) shaded it: from the air or a hill a building, the power station, the
// launch tower or a landmark stood in full sun with no shadow behind it.
//
// Here the still mesh parts whose shadow reaches past the ray's band are drawn, as triangles, into a third square
// of the tree grid's buffer (engine/tree_shadow.h obj_*: 2048 x 2048 texels of 3.5 m, +-3.6 km round the eye) in
// the same light basis, at the same moments (the tree grid's refresh: the eye went 16 m, the sun turned, the
// casters changed) - a small cached shadow map. The ground reads it from 620 m on (tree_shadow.glsl
// far_object_shadow), where the far ray fades.
//
// What goes in: shaders/far_object_shadow.comp draws each part's coarsest premade level whose error stays under
// half a texel, a workgroup per 512 triangles; a large triangle is shared out over the whole workgroup. engine/tree_shadow.h far_caster says which part: still (not a
// car, aircraft or anything that sways), standing up (2.5 m), its shadow reaching the band, and inside the
// square. Glass and lamps stay out, as from the ray-traced shadow.
// VIBE_NO_FAR_OBJECT_SHADOW=1: off (the "before"). VIBE_LOG_FAR_OBJECT_SHADOW=1: parts, triangles, chunks per refresh.

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine/part_lod.h"
#include "engine/vk_pipelines.h"
#include "engine/log.h"
#include "engine/tree_shadow.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

namespace {
struct Chunk {
    glm::uvec4 addr;      // vertex buffer lo hi, index buffer lo hi
    glm::uvec4 range;     // first index, triangles
    glm::vec4 row[3];     // the part's transform, rows
};
static_assert(sizeof(Chunk) == 80);
constexpr uint32_t kChunkTris = 512;        // (8 a thread; the shader's list of large triangles holds as many)
constexpr uint32_t kMaxChunks = 16384;      // (1.3 MB a frame slot, 8 M triangles; a refresh that would need more stops there)
}

struct VulkanEngine::FarObjectShadowState {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkBuffer list[kFrameOverlap]{};
    VmaAllocation list_alloc[kFrameOverlap]{};
    Chunk* list_map[kFrameOverlap]{};
    VkDeviceAddress list_addr[kFrameOverlap]{};
    uint64_t casters_hash = 0;
    std::vector<Chunk> chunks;

    // Whether a part is drawn into the square seen from `eye`; `id`: which part it is and where it stands. The parts are
    // records in lists that are made again whenever something streams in (the rock formations' list takes turns between
    // three places in memory), so a record's address says nothing about the part (2026-12-29: it was in the sum below, and
    // near any streamed cliff the whole square was drawn again every half second, standing still too).
    static bool casts(VulkanEngine& eng, const CastleMeshGpu& g, glm::vec3 eye, glm::vec3 light, uint64_t& id) {
        if (!g.blas_addr || !g.mesh.vertex_buffer || !g.mesh.index_buffer || partblas::pending(g)) return false;      // (still being built: not drawn yet)
        if (g.tex_albedo == -3 || g.emissive.a > 0.5f) return false;      // (glass lets the sun through; lamps cast nothing - as in rt.cpp)
        if (!treesun::far_caster(g.bmin, g.bmax, eye, light, g.show_m) || eng.sys<PackagesSys>().mesh_part_moves(&g)) return false;
        // (a formation is its piece, whichever level it holds now; a streamed block its key; the rest their own geometry)
        id = treesun::caster_id(g.bmin, g.bmax, g.rock_piece >= 0 ? uint64_t(g.rock_piece) + 1u : g.chunk_key ? g.chunk_key :
                                uint64_t(reinterpret_cast<uintptr_t>(g.mesh.vertex_buffer)));
        return true;
    }
};

void VulkanEngine::init_far_object_shadows() {
    if (std::getenv("VIBE_NO_FAR_OBJECT_SHADOW")) return;
    auto* S = new FarObjectShadowState();
    farobj_ = S;
    VkShaderModule mod = vkpipe::load_shader_module(device_, std::string(VIBE_SHADER_DIR) + "/far_object_shadow.comp.spv");
    if (!mod) { destroy_far_object_shadows(); return; }
    VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 64};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &pr;
    VkResult r = vkCreatePipelineLayout(device_, &li, nullptr, &S->layout);
    if (r == VK_SUCCESS) {
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.layout = S->layout;
        ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        ci.stage.module = mod;
        ci.stage.pName = "main";
        r = vkCreateComputePipelines(device_, vkpipe::pipeline_cache(), 1, &ci, nullptr, &S->pipeline);
    }
    vkDestroyShaderModule(device_, mod, nullptr);
    if (r != VK_SUCCESS) {
        log::infof("[farobj] far object shadow pipeline unavailable (%d)", int(r));
        destroy_far_object_shadows();
        return;
    }
    for (uint32_t f = 0; f < kFrameOverlap; ++f) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = sizeof(Chunk) * kMaxChunks;
        bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO;
        ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(allocator_, &bi, &ai, &S->list[f], &S->list_alloc[f], &info) != VK_SUCCESS) {
            destroy_far_object_shadows();
            return;
        }
        S->list_map[f] = static_cast<Chunk*>(info.pMappedData);
        S->list_addr[f] = buffer_device_address(device_, S->list[f]);
    }
}

void VulkanEngine::destroy_far_object_shadows() {
    auto* S = farobj_;
    if (!S) return;
    if (S->pipeline) vkDestroyPipeline(device_, S->pipeline, nullptr);
    if (S->layout) vkDestroyPipelineLayout(device_, S->layout, nullptr);
    for (uint32_t f = 0; f < kFrameOverlap; ++f)
        if (S->list[f]) vmaDestroyBuffer(allocator_, S->list[f], S->list_alloc[f]);
    delete S;
    farobj_ = nullptr;
}

// Once a frame (before the tree grid's refresh test): when other casters would be drawn now than stand in the square,
// seen from where it was made - a place streamed in or out, a part swapped for its far version - the grid is made
// again (the tree grid's revision).
void VulkanEngine::far_object_shadow_watch() {
    auto* S = farobj_;
    if (!S || !S->pipeline || frame_number_ % 30 != 7 || tree_shadow_.pending || !tree_shadow_.key.count || tree_shadow_.key.sun.y <= 0.02f) return;
    const glm::vec3 eye = tree_shadow_.key.eye, light = glm::normalize(tree_shadow_.key.sun);
    uint64_t h = 0, id = 0;
    for (const CastleMeshGpu* gp : sys<PackagesSys>().mesh_parts_now())
        if (FarObjectShadowState::casts(*this, *gp, eye, light, id)) h += id;
    if (h != S->casters_hash) {
        static const bool lg = std::getenv("VIBE_LOG_FAR_OBJECT_SHADOW") != nullptr;
        if (lg) log::infof("[farobj] casters changed: the grid is made again");
        S->casters_hash = h;
        ++tree_shadow_revision_;
    }
}

// Draws the casters into the third square (the buffer was cleared and the barrier after the clear recorded by
// record_tree_shadows). Returns the number of chunks dispatched.
uint32_t VulkanEngine::record_far_object_shadows(VkCommandBuffer cmd, VkDeviceAddress grid, const treesun::Projection& planes,
                                                 glm::vec3 eye, glm::vec3 sun) {
    auto* S = farobj_;
    if (!S || !S->pipeline || !grid) return 0;
    const glm::vec3 light = glm::normalize(sun);
    if (light.y <= 0.02f) return 0;
    S->chunks.clear();
    S->casters_hash = 0;
    uint32_t parts = 0;
    uint64_t tris = 0;
    for (const CastleMeshGpu* gp : sys<PackagesSys>().mesh_parts_now()) {
        const CastleMeshGpu& g = *gp;
        uint64_t id = 0;
        if (!FarObjectShadowState::casts(*this, g, eye, light, id)) continue;
        S->casters_hash += id;      // (a sum: the set counts, not the order the list was made in)
        if (S->chunks.size() >= kMaxChunks) continue;
        const int lod = treesun::far_caster_lod(g.lod_error, part_lod_levels(g));
        const uint32_t first = lod >= 0 ? g.lod_first[lod] : 0u;
        const uint32_t count = lod >= 0 ? g.lod_count[lod] : g.mesh.index_count;
        const uint32_t n = count / 3;
        if (!n) continue;
        Chunk c{};
        const VkDeviceAddress va = buffer_device_address(device_, g.mesh.vertex_buffer);
        const VkDeviceAddress ia = buffer_device_address(device_, g.mesh.index_buffer);
        c.addr = glm::uvec4(uint32_t(va), uint32_t(va >> 32), uint32_t(ia), uint32_t(ia >> 32));
        for (int r = 0; r < 3; ++r) c.row[r] = glm::vec4(g.xf[0][r], g.xf[1][r], g.xf[2][r], g.xf[3][r]);
        for (uint32_t t = 0; t < n && S->chunks.size() < kMaxChunks; t += kChunkTris) {
            c.range = glm::uvec4(first + 3u * t, std::min(kChunkTris, n - t), 0u, 0u);
            S->chunks.push_back(c);
        }
        ++parts;
        tris += n;
    }
    static const bool lg = std::getenv("VIBE_LOG_FAR_OBJECT_SHADOW") != nullptr;
    if (lg) log::infof("[farobj] refresh: %u parts, %llu triangles, %zu chunks (eye %.0f %.0f %.0f)",
                       parts, (unsigned long long)tris, S->chunks.size(), double(eye.x), double(eye.y), double(eye.z));
    if (S->chunks.empty()) return 0;
    const uint32_t slot = uint32_t(frame_number_ % kFrameOverlap);
    std::memcpy(S->list_map[slot], S->chunks.data(), S->chunks.size() * sizeof(Chunk));
    vmaFlushAllocation(allocator_, S->list_alloc[slot], 0, VK_WHOLE_SIZE);
    struct Push {
        treesun::Projection planes;
        glm::uvec4 grid;
    } pc{planes, {uint32_t(grid), uint32_t(grid >> 32), uint32_t(S->list_addr[slot]), uint32_t(S->list_addr[slot] >> 32)}};
    static_assert(sizeof(Push) == 64);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, S->pipeline);
    vkCmdPushConstants(cmd, S->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, uint32_t(S->chunks.size()), 1, 1);
    return uint32_t(S->chunks.size());
}

} // namespace vibe
