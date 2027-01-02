// GPU-driven vegetation + rocks ("open world" scale).
//
//   * Archetypes (pine / broadleaf / bush / rock variants) each carry a
//     4-level LOD chain, packed into ONE vertex + index buffer.
//   * Every instance on the whole 2 km map lives in a GPU buffer. Each
//     frame veg_cull.comp frustum-culls all of them, picks a LOD from the
//     projected size (dithered per instance), drops sub-pixel ones and
//     compacts survivors into per-(archetype, LOD) buckets, bumping the
//     matching VkDrawIndexedIndirectCommand. One vkCmdDrawIndexedIndirect
//     then draws everything - depth prepass and colour pass.
//   * Ray-traced shadows / GI: the instances nearest the camera are added
//     to the TLAS as instances of a per-archetype BLAS (LOD1 geometry).
//
// Projected size drives detail. VIBE_LOG_PRIMS reports the actual per-bucket
// cost after culling, including both draws during a mesh/card handover.

#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/world_textures.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/tunnels.h"
#include "engine/vk_engine/state/terrain_patches.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/branch_shadows.h"
#include "engine/forest_bark.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/vk_engine/state/cluster_draw.h"
#include "engine/vk_engine/state/terrain_raymarch.h"
#include <meshoptimizer.h>
#include "engine/render_budget.h"
#include "engine/veg_rt_slots.h"
#include "engine/vk_engine/state/veg_blas_bank.h"
#include "engine/log.h"
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/prim_stats.h"
#include "engine/veg_lod.h"
#include "engine/bruna_trees.h"
#include "../../../../shaders/veg_stem_lod.glsl"
#include "../../../../shaders/veg_bounds.glsl"
#include "engine/veg_root_lod.h"
#include "engine/forest_depth.h"
#include "engine/vk_engine/state/post_fx.h"
#include "crown_clusters.h"
#include "forest_groups.h"
#include "engine/forest_lod.h"
#include "engine/jobs.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

#ifndef VIBE_SHADER_DIR
#define VIBE_SHADER_DIR "shaders"
#endif

namespace vibe {

// The trees' and bushes' triangle budget (2026-12-01; veg_cull.comp tri_budget): at most this many triangles per
// pixel of a crown's disc on the screen. (2026-12-23: 0.15, was 1 - a middle-distance tree keeps a sixth of the triangles;
// at 3440 x 1369 no difference to see, 0.9 - 1.2 ms less: docs/systems/performance.md.) VIBE_VEG_TRI_PX=<n> (0: none - only the detail curve).
static float veg_tri_budget() {
    static const float v = std::getenv("VIBE_VEG_TRI_PX") ? std::max(0.0f, float(std::atof(std::getenv("VIBE_VEG_TRI_PX")))) : 0.15f;
    return v;
}

namespace {
// A triangle belongs to the lower draw if any corner can cross the cut.
// Read the final remapped indices so the lower draw shares the vertex buffer.
VkDrawIndexedIndirectCommand lower_tree(const VkDrawIndexedIndirectCommand& full,
                                       const std::vector<Vertex>& verts, std::vector<uint32_t>& idx, float cut) {
    VkDrawIndexedIndirectCommand trunk{};
    trunk.firstIndex = uint32_t(idx.size());
    trunk.vertexOffset = full.vertexOffset;
    auto below = [&](uint32_t i) {
        const auto& v = verts[size_t(full.vertexOffset) + i];
        return veglod::PlantBounds::below(cut, v.position, v.normal, v.uv.x, v.uv.y);
    };
    for (size_t t = full.firstIndex; t < full.firstIndex + full.indexCount; t += 3) {
        const uint32_t a = idx[t], b = idx[t+1], c = idx[t+2];
        if (below(a) || below(b) || below(c)) idx.insert(idx.end(), {a,b,c});
    }
    trunk.indexCount = uint32_t(idx.size()) - trunk.firstIndex;
    return trunk;
}

VkBuffer make_buffer(VmaAllocator a, VkDeviceSize size, VkBufferUsageFlags usage,
                     bool host, VmaAllocation& alloc, void** mapped) {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = std::max<VkDeviceSize>(size, 16);
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (host) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                          VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer b = VK_NULL_HANDLE;
    VmaAllocationInfo ai{};
    vk_check(vmaCreateBuffer(a, &bci, &aci, &b, &alloc, &ai), "veg buffer");
    if (mapped) *mapped = ai.pMappedData;
    return b;
}
}  // namespace

void PlantsSys::init_vegetation_data(const Heightmap& hm) {
    load_paint();                                   // painted presets steer the placement
    const WorldPropParams wp = veg_place_params();
    const auto tv0 = std::chrono::steady_clock::now();
    eng.veg_arch_ = build_veg_archetypes(0xF0E57);
    const auto tv1 = std::chrono::steady_clock::now();
    std::vector<collision::AABB> cols;
    WorldPropStats st{};
    eng.veg_inst_cpu_ = place_vegetation(hm, &eng.castle_road_, wp, eng.veg_arch_, cols, st);
    eng.sys<WorldTexturesSys>().leaf_prep_start();                              // (2026-12-04: the leaf atlas + the tree impostors, 2.5 s on workers - begun here and not at init_textures, which waited for it. After the placement: begun before it, the two fought for the cores and the placement took 1.4 s instead of 0.2)
    veglod::give_home_reaches(eng.veg_inst_cpu_, eng.veg_arch_);      // (the home tile's woods thin with distance as the streamed ones do)
    eng.sys<TownLifeSys>().garden_instances(eng.veg_inst_cpu_);                 // the buildings' planters and pots (garden_world.cpp)
    if (!eng.grass_mask_data_.empty()) { veg_cut_grass_rings(); eng.sys<TerrainDataSys>().reupload_grass_mask(); }      // (bare soil round the trees' feet; the mask may come first or after: init_grass_mask_texture does it too)
    log::infof("[init] veg archetypes %.0f ms, placement %.0f ms",
               std::chrono::duration<double, std::milli>(tv1 - tv0).count(),
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tv1).count());
    eng.veg_col_begin_ = eng.world_.aabbs.size();
    eng.veg_col_count_ = cols.size();
    for (const auto& a : cols) eng.world_.aabbs.push_back(a);

    // Merge every archetype's LODs into one VB/IB; build the indirect
    // template (one command per archetype x LOD).
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    eng.veg_cmd_template_.clear();
    eng.veg_lod_ranges_.clear();
    branch_shadow::models.assign(branch_shadow::enabled ? eng.veg_arch_.size() : 0, {});
    std::vector<uint32_t> branch_indices;
    size_t bark_vertices = 0;
    forest_lod::Statistics progressive;
    eng.veg_split_cards_ = eng.deferred_lighting_active_ && !std::getenv("VIBE_VEG_NO_ORDER") &&
        !std::getenv("VIBE_VEG_NO_EQ") && !std::getenv("VIBE_VEG_NO_EARLY") &&
        !std::getenv("VIBE_VEG_NO_FLAT");  // Keep all baked trees on the depth-exporting path for comparison.
    size_t tris_lod[kVegLods]{};
    eng.veg_has_imp_.assign(eng.veg_arch_.size(), 0);
    for (size_t a = 0; a < eng.veg_arch_.size(); ++a) {
        // LOD 4 = impostor card for trees (procedural silhouette in
        // cube.frag): one quad, local x = u * half width, y = v * height;
        // the normal slot carries (u, v, kind) and uv.y = 5 (material).
        game::LevelMesh imp;
        const int sp = eng.veg_arch_[a].species;
        if (sp <= 1 && !eng.veg_arch_[a].lods[0].verts.empty()) {
            // (a square facing the camera over the sphere the tree was baked in: veg.vert)
            float cy = 0.0f, rcap = 1.0f;
            veg_impostor_frame(eng.veg_arch_[a].lods[0], cy, rcap);
            const float kind = (sp == 0) ? 1.0f : 2.0f;
            const float us[4] = { -1.0f, 1.0f, 1.0f, -1.0f }, vs[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
            for (int k = 0; k < 4; ++k)
                imp.verts.push_back({ glm::vec3(us[k], vs[k], rcap),
                                      glm::vec3(cy, kind, 0.0f), 0.0f, 5.0f });
            imp.idx = { 0, 1, 2, 0, 2, 3 };
            eng.veg_has_imp_[a] = 1;
        }
        // Rocks: also as a cluster hierarchy (seamless detail per part of the rock).
        if (eng.veg_cluster_meshes_.size() != eng.veg_arch_.size()) eng.veg_cluster_meshes_.assign(eng.veg_arch_.size(), ClusterMesh{});
        if (eng.veg_arch_[a].species == 3 && !std::getenv("VIBE_NO_CLUSTERS")) {
            const auto& src = eng.veg_arch_[a].lods[0];
            std::vector<Vertex> cv(src.verts.size());
            for (size_t k = 0; k < cv.size(); ++k) cv[k] = { src.verts[k].p, src.verts[k].n, glm::vec2(src.verts[k].u, src.verts[k].v) };
            eng.veg_cluster_meshes_[a] = build_cluster_mesh_cached(cv.data(), cv.size(), src.idx.data(), src.idx.size(), 0.5f);      // (0.5: the photograph stays in its place)
            const ClusterMesh& cm = eng.veg_cluster_meshes_[a];
            if (!cm.clusters.empty())
                log::infof("[cluster] rock archetype %zu: %u tris -> %zu clusters in %d levels (coarsest %u tris)",
                           a, cm.base_tris, cm.clusters.size(), cm.levels, cm.coarsest_tris);
        }
        static_assert(kVegDrawLods == veglod::kDrawBuckets + 1 && veglod::kLastBuilt == 2 * (kVegLods - 1), "draw buckets: the built meshes are the even ones up to kLastBuilt");
        const bool woody = forest_lod::outdoor_wood(sp, eng.veg_arch_[a].garden);
        const bool split_roots = sp <= 1 && eng.veg_arch_[a].garden < 0 && veglod::root_lod_enabled();
        size_t par_vb = 0, par_ib = 0, par_split = 0, par_rt = 0;      // the built mesh before an in-between bucket: where its vertices and indices lie (par_rt: its first traced index)
        for (int l = 0; l < kVegDrawLods; ++l) {
            // A FILTERED BUCKET (the odd ones, and those past the coarsest built mesh; engine/veg_lod.h kDrawBuckets): the triangles of the finer
            // built mesh whose element has a priority up to this bucket's detail - a second index
            // list over that mesh's vertices. Trees and bushes only (a rock has no elements).
            if (l < veglod::kDrawBuckets && veglod::bucket_filtered(l)) {
                const auto& pm = eng.veg_arch_[a].lods[veglod::bucket_mesh(l)];
                VkDrawIndexedIndirectCommand c{};
                c.firstIndex = uint32_t(idx.size());
                c.vertexOffset = int32_t(par_vb);
                uint32_t card_start = 0xFFFFFFFFu, rt_start = 0;
                // Reserve bucket 1 until both remapped vertex ranges are available.
                if (sp <= 2 && !pm.idx.empty() && !(split_roots && l == 1)) {
                    const float thr = veglod::kDrawDetail[l];
                    const float stem = sp == 2 ? veglod::shrub_stem_radius(l) : veglod::tree_stem_radius(l, sp == 0);
                    const size_t n_par = pm.idx.size();
                    for (size_t t = 0; t + 2 < n_par; t += 3) {
                        if (t == par_split && par_split < n_par) card_start = uint32_t(idx.size()) - c.firstIndex;
                        if (t == par_rt) rt_start = uint32_t(idx.size()) - c.firstIndex;      // (the untraced roots come first: engine/tree_roots.h)
                        float pr = -1.0f;
                        bool collapsed = stem > 0.f;
                        for (int k = 0; k < 3; ++k) {
                            const Vertex& v = verts[par_vb + idx[par_ib + t + size_t(k)]];
                            pr = std::max(pr, veglod::element_priority(v.uv.x, v.uv.y));
                            collapsed = collapsed && forest_bark::tube(v.uv.y) && glm::fract(v.uv.x) <= stem;
                        }
                        if (pr > thr || collapsed) continue;
                        for (int k = 0; k < 3; ++k) { const uint32_t i = idx[par_ib + t + size_t(k)]; idx.push_back(i); }
                    }
                    if (par_split < n_par && card_start == 0xFFFFFFFFu) card_start = uint32_t(idx.size()) - c.firstIndex;
                }
                c.indexCount = uint32_t(idx.size()) - c.firstIndex;
                eng.veg_cmd_template_.push_back(c);
                eng.veg_lod_ranges_.push_back({ uint32_t(par_vb), uint32_t(pm.verts.size()), c.firstIndex, c.indexCount,
                                            (card_start != 0xFFFFFFFFu && card_start < c.indexCount) ? card_start : 0xFFFFFFFFu, pm.card_cell,
                                            std::min(rt_start, c.indexCount) });
                continue;
            }
            const auto& m = (l < veglod::kDrawBuckets) ? eng.veg_arch_[a].lods[l / 2] : imp;
            par_vb = verts.size(); par_ib = idx.size();
            par_split = (m.card_index_start != 0xFFFFFFFFu && m.card_index_start < m.idx.size()) ? m.card_index_start : m.idx.size();
            par_rt = std::min<size_t>(m.rt_index_start, par_split);
            VkDrawIndexedIndirectCommand c{};
            c.indexCount = uint32_t(m.idx.size());
            c.instanceCount = 0;
            c.firstIndex = uint32_t(idx.size());
            c.vertexOffset = int32_t(verts.size());
            eng.veg_cmd_template_.push_back(c);
            eng.veg_lod_ranges_.push_back({ uint32_t(verts.size()), uint32_t(m.verts.size()),
                                        uint32_t(idx.size()), uint32_t(m.idx.size()),
                                        m.card_index_start, m.card_cell, uint32_t(par_rt) });
            // Triangle and vertex order for the GPU (meshoptimizer): triangles
            // that share vertices follow each other, vertices lie in the order
            // they are first used. Same mesh, fewer vertex-shader runs and
            // cache misses - these meshes are drawn thousands of times, twice.
            std::vector<uint32_t> oi = m.idx;
            std::vector<uint32_t> remap(m.verts.size());
            for (size_t k = 0; k < remap.size(); ++k) remap[k] = uint32_t(k);
            if (!m.verts.empty() && oi.size() >= 3) {
                // (the leaf cards are a second range that must stay behind the opaque part)
                const size_t split = (m.card_index_start != 0xFFFFFFFFu && m.card_index_start < oi.size()) ? m.card_index_start : oi.size();
                // (... and the untraced roots a range in front of the traced part: engine/tree_roots.h)
                if (par_rt >= 3) meshopt_optimizeVertexCache(oi.data(), m.idx.data(), par_rt, m.verts.size());
                if (split - par_rt >= 3) meshopt_optimizeVertexCache(oi.data() + par_rt, m.idx.data() + par_rt, split - par_rt, m.verts.size());
                if (oi.size() - split >= 3) meshopt_optimizeVertexCache(oi.data() + split, m.idx.data() + split, oi.size() - split, m.verts.size());
                meshopt_optimizeVertexFetchRemap(remap.data(), oi.data(), oi.size(), m.verts.size());
                for (uint32_t& i : oi) i = remap[i];
            }
            {
                const size_t vb = verts.size();
                verts.resize(vb + m.verts.size());
                for (size_t k = 0; k < m.verts.size(); ++k) {
                    const auto& v = m.verts[k];
                    // (an UNUSED vertex is not written: meshopt packs the used ones to the front, so writing it at its own index
                    //  overwrote a used one there - 2026-12-12, roots round 3: a mesh with unindexed vertices grew
                    //  poles to the sky)
                    if (remap[k] == ~0u) continue;
                    const uint32_t dst = remap[k];
                    verts[vb + dst] = { v.p, v.n, glm::vec2(v.u, v.v) };
                }
                if (forest_omm::enabled && woody && l < veglod::kDrawBuckets) {
                    bark_vertices += forest_bark::map_tubes(m, [&](uint32_t i, float material) {
                        verts[vb + remap[i]].uv.y = material;
                    });
                }
            }
            if (branch_shadow::enabled && l == 0 && woody && !eng.veg_arch_[a].dead)
                branch_shadow::models[a] = branch_shadow::split(m, remap, eng.veg_arch_[a].height, branch_indices);
            idx.insert(idx.end(), oi.begin(), oi.end());
            if (split_roots && l == 2) {
                const auto& full = eng.veg_lod_ranges_[a * kVegDrawLods];
                auto& mixed = eng.veg_lod_ranges_[a * kVegDrawLods + 1];
                auto& draw = eng.veg_cmd_template_[a * kVegDrawLods + 1];
                const auto roots = veglod::medium_roots(
                    std::span<const uint32_t>(idx).subspan(full.first_index, full.index_count), oi,
                    full.vertex_count, uint32_t(par_rt), [&](uint32_t i) { return verts[full.first_vertex + i].uv.y; });
                mixed.vertex_count = full.vertex_count + uint32_t(m.verts.size());
                mixed.first_index = draw.firstIndex = uint32_t(idx.size());
                mixed.index_count = draw.indexCount = uint32_t(roots.indices.size());
                mixed.card_start = roots.card_start;
                mixed.rt_start = roots.rt_start;
                idx.insert(idx.end(), roots.indices.begin(), roots.indices.end());
            }
            if (l < veglod::kDrawBuckets) tris_lod[l / 2] += m.idx.size() / 3;
        }
    }
    if (forest_omm::enabled) {
        // The source ranges are disjoint once the bank stops growing.
        // Each worker owns a complete model, including its filtered lists.
        std::vector<forest_lod::Statistics> per_model(eng.veg_arch_.size());
        jobs::parallel_for(int(eng.veg_arch_.size()),1,[&](int first,int end) {
            for (int a=first;a<end;++a) {
                const auto& model=eng.veg_arch_[a];
                if (!forest_lod::outdoor_wood(model.species,model.garden) || model.dead) continue;
                const size_t offset=size_t(a)*kVegDrawLods;
                for (int base : {2,4,6})
                    forest_lod::reduce<Vertex>(verts,idx,eng.veg_lod_ranges_.data()+offset,eng.veg_cmd_template_.data()+offset,
                        base,base==6?8:base+1,model.radius,per_model[a]);
            }
        });
        for (const auto& stats:per_model) {
            progressive.schedules+=stats.schedules;
            progressive.ranges+=stats.ranges;
            progressive.before+=stats.before;
            progressive.after+=stats.after;
        }
    }
    // (the roots of the lists that are only drawn: as fine as their nearest distance can show - engine/veg_root_lod.h)
    static const bool whole_feet = std::getenv("VIBE_VEG_WHOLE_FEET") != nullptr;      // VIBE_VEG_WHOLE_FEET=1: far trees keep all their roots - a before picture
    std::vector<uint32_t> foot_tris(eng.veg_arch_.size(), 0);
    if (!whole_feet) jobs::parallel_for(int(eng.veg_arch_.size()), 1, [&](int first, int end) {
        for (int a = first; a < end; ++a) {
            const auto& model = eng.veg_arch_[a];
            if (model.species > 1 || model.garden >= 0) continue;
            const size_t at = size_t(a) * kVegDrawLods;
            const float full = float(eng.veg_cmd_template_[at].indexCount) / 3.0f;
            for (int b = 3; b < veglod::kDrawBuckets; ++b)
                if (veglod::bucket_filtered(b))
                    foot_tris[size_t(a)] += veglod::far_foot<Vertex>(verts, idx, eng.veg_lod_ranges_[at + size_t(b)], eng.veg_cmd_template_[at + size_t(b)],
                                                                     veglod::foot_error(b, model.radius, full, veg_tri_budget()), b == veglod::kDrawBuckets - 1);
        }
    });
    const size_t feet = std::accumulate(foot_tris.begin(), foot_tris.end(), size_t(0));
    if (feet) log::infof("[veg] far trees' feet: %zu root triangles fewer", feet);
    if (progressive.ranges || feet) {
        forest_lod::pack(idx,eng.veg_lod_ranges_,eng.veg_cmd_template_);
        log::infof("[forest] progressive wood: %zu schedules, %zu ranges, %zu -> %zu branch triangles",
                   progressive.schedules,progressive.ranges,progressive.before,progressive.after);
    }
    static_assert(veglod::kDrawStride == kVegDrawLods);
    if (forest_omm::enabled) log::infof("[forest] mapped bark along %zu trunk and branch vertices", bark_vertices);
    // Extra index lists reuse the full-detail vertices. Original draw ranges
    // (including ray geometry and the two card lists) stay in place.
    const size_t lower = veglod::lower_first(eng.veg_arch_.size(), eng.veg_split_cards_);
    eng.veg_cmd_template_.resize(lower + eng.veg_arch_.size());
    std::vector<veglod::PlantBounds> bounds(eng.veg_arch_.size());
    for (size_t a = 0; a < eng.veg_arch_.size(); ++a) {
        const auto& model = eng.veg_arch_[a];
        if (model.species > 2) continue;
        auto& b = bounds[a];
        for (const auto& mesh : model.lods)
            for (const auto& v : mesh.verts)
                b.add(v.p, v.n, v.u, v.v);
        if (model.species > 1 || model.garden >= 0) continue;
        auto& trunk = eng.veg_cmd_template_[lower + a];
        b.wood.w = model.height * .6f;
        trunk = lower_tree(eng.veg_cmd_template_[a * kVegDrawLods], verts, idx, b.wood.w);
        if (trunk.indexCount) b.roots.w = float(lower + a);
    }
    if (forest_omm::enabled) {
        const size_t first=eng.veg_cmd_template_.size();
        eng.veg_cmd_template_.resize(first+veglod::wood_levels*eng.veg_arch_.size());
        for (size_t a=0;a<eng.veg_arch_.size();++a) {
            const auto& model=eng.veg_arch_[a];
            if (!forest_lod::outdoor_wood(model.species,model.garden)) continue;
            const size_t base=a*kVegDrawLods;
            forest_lod::wood_draws<Vertex>(verts,idx,eng.veg_lod_ranges_.data()+base,
                eng.veg_cmd_template_.data()+base,eng.veg_cmd_template_.data()+first+a*veglod::wood_levels,
                veglod::root_lod_enabled(),model.species==2);
        }
    }
    // The branch index ranges follow all raster ranges. Neither the draw
    // order nor the regular ray shapes change when the option is enabled.
    for (auto& tree : branch_shadow::models) {
        for (auto& group : tree.groups) group.first += uint32_t(idx.size());
        for (auto& group : tree.reduced.groups) group.first += uint32_t(idx.size());
    }
    idx.insert(idx.end(), branch_indices.begin(), branch_indices.end());
    uint32_t vis_base=0;
    eng.veg_mesh_ = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
                                      verts.data(), uint32_t(verts.size()),
                                      idx.data(), uint32_t(idx.size()));
    // Clustered archetypes (rocks with a cluster hierarchy): their instances
    // go to the end of the list - the ordinary cull pass stops before them,
    // cluster_cull.comp handles them. Each gets a slot of its own in the
    // visible list (veg.vert reads the instance through it).
    {
        auto clustered = [&](const VegInstance& vi) {
            const size_t a = size_t(vi.rot_arch_phase.y + 0.5f);
            return a < eng.veg_cluster_meshes_.size() && !eng.veg_cluster_meshes_[a].clusters.empty();
        };
        const auto mid = std::stable_partition(eng.veg_inst_cpu_.begin(), eng.veg_inst_cpu_.end(),
                                               [&](const VegInstance& vi) { return !clustered(vi); });
        eng.veg_cluster_first_ = uint32_t(mid - eng.veg_inst_cpu_.begin());
        eng.veg_cluster_count_ = uint32_t(eng.veg_inst_cpu_.end() - mid);
        // Clustered rocks have their own single slot. Only the ordinary
        // placements and streaming quotas can enter the paired draw lists.
        std::vector<uint32_t> per_arch(eng.veg_arch_.size(),0);
        for (auto it=eng.veg_inst_cpu_.begin();it!=mid;++it) ++per_arch[size_t(it->rot_arch_phase.y+.5f)];
        for (size_t a=0;a<per_arch.size();++a) per_arch[a]+=wv_quota(a);
        uint64_t saved=0;
        vis_base=veglod::layout_draws(eng.veg_cmd_template_,per_arch,eng.veg_split_cards_,&saved);
        saved+=uint64_t(eng.veg_cluster_count_)*veglod::kDrawBuckets;
        log::infof("[veg] visible IDs and fades %.2f MiB, saved %.2f MiB",
                   double(vis_base+eng.veg_cluster_count_)/131072.,double(saved)/131072.);
        wv_insert_pool();
        eng.cl_->vis_base = vis_base;
        vis_base += eng.veg_cluster_count_;
    }
    eng.veg_count_ = uint32_t(eng.veg_inst_cpu_.size());
    eng.veg_boxes_.reset();
    eng.veg_rt_valid_ = false;
    eng.veg_vis_capacity_ = std::max(vis_base, 1u);

    const VkBufferUsageFlags ssbo = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    void* mp = nullptr;
    eng.veg_inst_buf_ = make_buffer(eng.allocator_, sizeof(VegInstance) * std::max<size_t>(eng.veg_count_, 1),
                                ssbo | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                true, eng.veg_inst_alloc_, &mp);
    if (mp && eng.veg_count_) std::memcpy(mp, eng.veg_inst_cpu_.data(), sizeof(VegInstance) * eng.veg_count_);
    eng.veg_changes_.reset();
    vmaFlushAllocation(eng.allocator_, eng.veg_inst_alloc_, 0, VK_WHOLE_SIZE);
    eng.veg_vis_buf_ = make_buffer(eng.allocator_, sizeof(uint32_t) * eng.veg_vis_capacity_, ssbo, false,
                               eng.veg_vis_alloc_, nullptr);
    forest_omm::poses=forest_omm::enabled && branch_shadow::enabled;
    forest_omm::reset_poses=true;
    eng.veg_fade_buf_ = make_buffer(eng.allocator_, forest_omm::draw_bytes(eng.veg_vis_capacity_, eng.veg_count_), ssbo, false,
                                eng.veg_fade_alloc_, nullptr);
    create_veg_hiz();
    eng.veg_ind_buf_ = make_buffer(eng.allocator_, sizeof(VkDrawIndexedIndirectCommand) * eng.veg_cmd_template_.size(),
                               ssbo | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                               false, eng.veg_ind_alloc_, nullptr);
    std::vector<glm::vec4> ainfo;
    ainfo.reserve(4 * eng.veg_arch_.size());
    int rock_variant = 0;
    int imp_row = 0;       // (the row of tiles in the impostor atlas: in the order of bake_veg_impostors)
    for (size_t a = 0; a < eng.veg_arch_.size(); ++a) {
        const bool rock = eng.veg_arch_[a].species == 3;
        // Rocks: .z = -(variant + 1) (cube.frag derives the shape parameters
        // of the per-pixel detail from it).
        ainfo.push_back(glm::vec4(eng.veg_arch_[a].radius, eng.veg_arch_[a].height * 0.5f,
                                  // (+100 = sculpted and baked in Blender: detail comes from its texture)
                                  rock ? -float(++rock_variant + (eng.veg_arch_[a].baked >= 0 ? 100 : 0)) : (eng.veg_has_imp_[a] ? float(++imp_row) : 0.0f),
                                  float(eng.veg_arch_[a].species) + (eng.veg_arch_[a].dead ? 0.25f : 0.0f)));      // (.25: a dead tree - its bark is grey, veg.vert)
    }
    // Keep the original archetype prefix for vertex, cluster and card
    // shaders. The culler alone reads the three cylinders per archetype.
    for (const auto& b : bounds) ainfo.insert(ainfo.end(), {b.wood,b.leaves,b.roots});
    if (forest_omm::poses) {
        uint32_t rigs=0;
        for (const auto& model:branch_shadow::models) {
            const auto& cut=model.reduced;
            rigs+=cut.parts!=0;
            for (const auto& g:model.groups)
                ainfo.emplace_back(g.centre,float(g.count));
            for (unsigned i=0;i<branch_shadow::sectors;++i)
                ainfo.emplace_back(cut.groups[cut.owner[i]].centre,cut.parts?cut.arc:-1.f);
        }
        log::infof("[forest] %u motion schedules, %u GPU pose slots",rigs,forest_omm::pose_slots);
    }
    eng.veg_arch_buf_ = make_buffer(eng.allocator_, sizeof(glm::vec4) * ainfo.size(), ssbo, true, eng.veg_arch_alloc_, &mp);
    if (mp) std::memcpy(mp, ainfo.data(), sizeof(glm::vec4) * ainfo.size());
    vmaFlushAllocation(eng.allocator_, eng.veg_arch_alloc_, 0, VK_WHOLE_SIZE);
    eng.init_cluster_draw();

    // Descriptor set (set 1): instances, visible list, indirect, arch info.
    VkDescriptorSetLayoutBinding b[6]{};
    for (uint32_t i = 0; i < 6; ++i) {
        b[i].binding = i;
        b[i].descriptorType = (i == 4) ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                       : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lci{};
    lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    lci.bindingCount = 6; lci.pBindings = b;
    vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &eng.veg_set_layout_), "veg set layout");
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5 },
                                   { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 } };
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 1; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &eng.veg_pool_), "veg pool");
    VkDescriptorSetAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorPool = eng.veg_pool_; dai.descriptorSetCount = 1; dai.pSetLayouts = &eng.veg_set_layout_;
    vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.veg_set_), "veg set");
    VkDescriptorBufferInfo bi[5] = {
        { eng.veg_inst_buf_, 0, VK_WHOLE_SIZE }, { eng.veg_vis_buf_, 0, VK_WHOLE_SIZE },
        { eng.veg_ind_buf_, 0, VK_WHOLE_SIZE },  { eng.veg_arch_buf_, 0, VK_WHOLE_SIZE },
        { eng.veg_fade_buf_, 0, VK_WHOLE_SIZE } };
    const uint32_t bmap[5] = { 0, 1, 2, 3, 5 };
    VkWriteDescriptorSet w[4 + 1]{};
    for (uint32_t i = 0; i < 5; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = eng.veg_set_; w[i].dstBinding = bmap[i]; w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = &bi[i];
    }
    vkUpdateDescriptorSets(eng.device_, 5, w, 0, nullptr);
    write_veg_hiz_binding();

    log::infof("[veg] %d old-growth trees", st.old);
    log::infof("[veg] %d river-bank shrubs", st.river_shrubs);
    log::infof("[veg] %u instances (%d pines, %d broadleaf, %d bushes, %d rock formations, "
               "%d boulders), %zu archetypes; LOD tris per archetype avg %zu/%zu/%zu/%zu",
               eng.veg_count_, st.pines, st.broadleaf, st.bushes, st.formations, st.boulders,
               eng.veg_arch_.size(), tris_lod[0] / eng.veg_arch_.size(), tris_lod[1] / eng.veg_arch_.size(),
               tris_lod[2] / eng.veg_arch_.size(), tris_lod[3] / eng.veg_arch_.size());
}

void PlantsSys::prepare_vegetation_draw_pipelines() {
    if (!eng.veg_set_layout_ || eng.veg_layout_) return;
    const std::string sd = VIBE_SHADER_DIR;
    eng.veg_vert_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg.vert.spv");
    VkPushConstantRange pc{};
    pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT |
                    VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
                    VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
    pc.size = sizeof(PushConstants);
    VkDescriptorSetLayout sets[2] = { eng.scene_desc_set_layout_, eng.veg_set_layout_ };
    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pc;
    vk_check(vkCreatePipelineLayout(eng.device_, &plci, nullptr, &eng.veg_layout_), "veg layout");

    vkpipe::GraphicsPipelineConfig cfg{};
    cfg.vert = eng.veg_vert_module_;
    cfg.frag = eng.frag_module_;
    cfg.layout = eng.veg_layout_;
    cfg.color_formats = { eng.scene_color_format_, eng.motion_vec_format_, eng.gbuffer0_format_, eng.gbuffer1_format_ };
    cfg.depth_format = eng.depth_format_;
    VkVertexInputBindingDescription vb{ 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
    cfg.vbindings = { vb };
    VkVertexInputAttributeDescription a0{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, position)) };
    VkVertexInputAttributeDescription a1{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, normal)) };
    VkVertexInputAttributeDescription a2{ 2, 0, VK_FORMAT_R32G32_SFLOAT, uint32_t(offsetof(Vertex, uv)) };
    cfg.vattrs = { a0, a1, a2 };
    cfg.cull = VK_CULL_MODE_NONE;       // leaf cards are seen from both sides
    if (eng.startup_shaders_.forward)
        vkpipe::build_graphics_pipeline_startup(eng.device_, cfg, &eng.veg_color_pipeline_);
    if (eng.frag_gbuf_module_) {
        auto g = cfg; g.frag = eng.veg_gbuf_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_gbuf.frag.spv");      // (cube.frag without what is never a plant)
        // The depth pre-pass has already laid down exactly these surfaces (same
        // vertex shader, `invariant gl_Position`): draw only the pixels that
        // ARE them. Before, every cut-out leaf pixel and every pixel of a
        // fading LOD ran the whole material shader up to its discard.
        if (!std::getenv("VIBE_VEG_NO_EQ")) { g.depth_compare = VK_COMPARE_OP_EQUAL; g.depth_write = false; }
        vkpipe::build_graphics_pipeline_startup(eng.device_, g, &eng.veg_gbuf_pipeline_);
    }
    auto d = cfg;
    eng.veg_depth_frag_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_depth.frag.spv");
    d.frag = eng.veg_depth_frag_module_;
    d.color_formats.clear();
    d.color_attachment_count = 0;
    d.depth_compare = VK_COMPARE_OP_LESS;
    vkpipe::build_graphics_pipeline_startup(eng.device_, d, &eng.veg_depth_pipeline_);
    // Use fixed-function depth in BOTH passes so EQUAL is bit-exact even with reversed Z.
    if (eng.frag_gbuf_module_ && !std::getenv("VIBE_VEG_NO_EQ") && !std::getenv("VIBE_VEG_NO_EARLY")) {
        eng.veg_mesh_depth_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_mesh_depth.frag.spv");
        eng.veg_mesh_gbuf_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_mesh_gbuf.frag.spv");
        if (eng.veg_mesh_depth_module_ && eng.veg_mesh_gbuf_module_) {
            auto pre = d;
            pre.frag = eng.veg_mesh_depth_module_;
            auto color = cfg;
            color.frag = eng.veg_mesh_gbuf_module_;
            color.depth_compare = VK_COMPARE_OP_EQUAL;
            color.depth_write = false;
            vkpipe::build_graphics_pipeline_startup(eng.device_, pre, &eng.veg_mesh_depth_pipeline_);
            vkpipe::build_graphics_pipeline_startup(eng.device_, color, &eng.veg_mesh_gbuf_pipeline_);
            eng.veg_card_gbuf_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_card_gbuf.frag.spv");
            if (eng.veg_card_gbuf_module_) {
                color.frag = eng.veg_card_gbuf_module_;
                vkpipe::build_graphics_pipeline_startup(eng.device_, color, &eng.veg_card_gbuf_pipeline_);
            }
            if (eng.veg_split_cards_) {
                eng.veg_flat_depth_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_flat_depth.frag.spv");
                eng.veg_flat_gbuf_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_flat_gbuf.frag.spv");
                if (eng.veg_flat_depth_module_ && eng.veg_flat_gbuf_module_) {
                    pre.frag = eng.veg_flat_depth_module_;
                    color.frag = eng.veg_flat_gbuf_module_;
                    vkpipe::build_graphics_pipeline_startup(eng.device_, pre, &eng.veg_flat_depth_pipeline_);
                    vkpipe::build_graphics_pipeline_startup(eng.device_, color, &eng.veg_flat_gbuf_pipeline_);
                }
            }
        }
    }
    // The far cards write the baked tree's own depth: their own pre-pass shader.
    eng.veg_imp_depth_frag_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_imp_depth.frag.spv");
    if (eng.veg_imp_depth_frag_module_) {
        d.frag = eng.veg_imp_depth_frag_module_;
        vkpipe::build_graphics_pipeline_startup(eng.device_, d, &eng.veg_imp_depth_pipeline_);
    }
}

void PlantsSys::init_vegetation_pipelines() {
    if (!eng.veg_set_layout_) return;
    prepare_vegetation_draw_pipelines();
    const std::string sd = VIBE_SHADER_DIR;
    VkPhysicalDeviceSubgroupProperties sub{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props.pNext = &sub;
    vkGetPhysicalDeviceProperties2(eng.physical_device_, &props);
    constexpr VkSubgroupFeatureFlags ops = VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_BALLOT_BIT | VK_SUBGROUP_FEATURE_VOTE_BIT;
    const bool vote = (sub.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) && (sub.supportedOperations & ops) == ops &&
                      !std::getenv("VIBE_VEG_NO_VOTE");  // Use one atomic per visible instance.
    if (vote) eng.veg_cull_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_vote.comp.spv");
    if (!eng.veg_cull_module_) eng.veg_cull_module_ = vkpipe::load_shader_module(eng.device_, sd + "/veg_cull.comp.spv");

    VkDescriptorSetLayout sets[2] = { eng.scene_desc_set_layout_, eng.veg_set_layout_ };
    VkPipelineLayoutCreateInfo cplci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    cplci.setLayoutCount = 2;
    cplci.pSetLayouts = sets;
    cplci.pushConstantRangeCount = 1;
    VkPushConstantRange cpc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 256 };
    cplci.pPushConstantRanges = &cpc;
    vk_check(vkCreatePipelineLayout(eng.device_, &cplci, nullptr, &eng.veg_cull_layout_), "veg cull layout");
    VkComputePipelineCreateInfo cci{};
    cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cci.stage.module = eng.veg_cull_module_;
    cci.stage.pName = "main";
    cci.layout = eng.veg_cull_layout_;
    vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &eng.veg_cull_pipeline_),
             "veg cull pipeline");
    init_tree_shadows();

    if (!std::getenv("VIBE_VEG_NO_GROUPS")) {  // Use direct, per-instance vegetation culling.
        const char* async = std::getenv("VIBE_VEG_ASYNC");
        eng.veg_groups_async_ = eng.compute_queue_distinct_ && (async ? std::atoi(async) != 0 : eng.rt_.async_vegetation);
        log::infof("[gpu] vegetation groups on %s queue", eng.veg_groups_async_ ? "compute" : "graphics");
        cci.stage.module = vkpipe::load_shader_module(eng.device_, sd + (eng.veg_groups_async_ ? "/veg_groups.comp.spv" : "/veg_groups_hiz.comp.spv"));
        if (cci.stage.module) {
            const auto result = vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &eng.veg_groups_pipeline_);
            vkDestroyShaderModule(eng.device_, cci.stage.module, nullptr);
            if (result != VK_SUCCESS) eng.veg_groups_pipeline_ = VK_NULL_HANDLE;
        }
        if (eng.veg_groups_pipeline_) {
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            const auto words=forest_omm::enabled ? 1u+4u*kVegMaxGroups : kVegMaxGroups;
            bi.size = kVegDispatchOffset*(forest_omm::enabled?5u:1u) + sizeof(VkDispatchIndirectCommand) + sizeof(uint32_t)*words;
            bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
            const uint32_t families[] = {eng.graphics_queue_family_, eng.compute_queue_family_};
            if (eng.veg_groups_async_) {
                bi.sharingMode = VK_SHARING_MODE_CONCURRENT;
                bi.queueFamilyIndexCount = 2;
                bi.pQueueFamilyIndices = families;
            }
            VmaAllocationCreateInfo alloc{};
            alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            for (auto& slot : eng.veg_group_slot_) {
                vk_check(vmaCreateBuffer(eng.allocator_, &bi, &alloc, &slot.buffer, &slot.alloc, nullptr), "vegetation group buffer");
                slot.address = buffer_device_address(eng.device_, slot.buffer);
            }
        }
    }
    log::info("[veg] culling ready, draw pipelines queued");
}

// Per-frame buffers are reused only after the slot fence. The optional
// compute queue reads a snapshot of the boxes, never the live instance pool.
void PlantsSys::prepare_veg_groups(VkCommandBuffer cmd) {
    eng.veg_groups_ready_ = false;
    if (!eng.veg_groups_pipeline_) return;
    const uint32_t count = eng.veg_cluster_count_ ? eng.veg_cluster_first_ : eng.veg_count_;
    const uint32_t n = (count + veggroups::width - 1) / veggroups::width;
    if (!n || n > kVegMaxGroups) return; // oversized editor scenes retain direct culling
    auto& slot = eng.veg_group_slot_[eng.frame_number_ % kFrameOverlap];
    if (!slot.buffer) return;
    eng.veg_boxes_.refresh(count, [&](veggroups::Box& box, uint32_t i) {
        const auto& v = eng.veg_inst_cpu_[i];
        if (v.pos_scale.w <= 0.f) return;
        const auto& arch = eng.veg_arch_[size_t(v.rot_arch_phase.y + .5f)];
        box.add(v.pos_scale, arch.height, arch.radius, v.rot_arch_phase.w);
        if (arch.species < 2 && v.rot_arch_phase.z >= -.5f) eng.veg_boxes_.mark_tree(i);
    }, [&](uint32_t group) {
        // Each in-flight slot keeps its own copy. A skipped slot must
        // still receive everything changed since the last time it ran.
        for (auto& target : eng.veg_group_slot_) target.changes.mark(group);
    });
    veggroups::AsyncView view;
    for (int i = 0; i < 6; ++i) view.planes[i] = eng.current_frame_view_.frustum.planes[i];
    view.eye_range = glm::vec4(eng.current_frame_view_.eye_pos, std::min(eng.object_far_, eng.rt_.tree_draw_distance));
    view.groups = n;
    // The graphics queue only reads this list. After the slot fence, the
    // exact same async inputs can reuse both the count and the list.
    if (eng.veg_groups_async_) {
        if (slot.changes.empty() && slot.last_view == view) {
            eng.veg_groups_ready_ = true;
            return;
        }
        slot.last_view = view;
    }
    slot.changes.drain(n, [&](uint32_t first, uint32_t groups) {
        const uint32_t max_boxes = 65536 / (sizeof(veggroups::Box)*(forest_omm::enabled?5u:1u));
        while (groups) {
            const uint32_t batch = std::min(groups, max_boxes);
            if (!forest_omm::enabled) {
                vkCmdUpdateBuffer(cmd, slot.buffer, first*sizeof(veggroups::Box), batch*sizeof(veggroups::Box),
                                  eng.veg_boxes_.boxes.data()+first);
            } else {
                // Parent plus four children per block, entirely slot-local.
                // Rebuild only the runs marked dirty by edits and streaming.
                std::vector<veggroups::Box> split(5*batch);
                for (uint32_t j=0;j<batch;++j) {
                    const uint32_t base=(first+j)*veggroups::width;
                    split[5*j]=eng.veg_boxes_.boxes[first+j];
                    for (uint32_t id=base;id<std::min(count,base+veggroups::width);++id) {
                        const auto& v=eng.veg_inst_cpu_[id];
                        if (!(v.pos_scale.w>0.f)) continue;
                        const auto& model=eng.veg_arch_[size_t(v.rot_arch_phase.y+.5f)];
                        split[5*j+1+(id-base)/32].add(v.pos_scale,model.height,model.radius,v.rot_arch_phase.w);
                    }
                }
                vkCmdUpdateBuffer(cmd,slot.buffer,5*first*sizeof(veggroups::Box),
                                  split.size()*sizeof(veggroups::Box),split.data());
            }
            first += batch;
            groups -= batch;
        }
    });
    // Dispatch x/y/z followed by the number of packed 32-plant jobs.
    const uint32_t empty[]={0,1,1,0};
    vkCmdUpdateBuffer(cmd, slot.buffer, kVegDispatchOffset*(forest_omm::enabled?5u:1u), sizeof(empty), empty);
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
    struct {
        glm::vec4 planes[6], eye_range;
        VkDeviceAddress bounds, output;
        uint32_t count, mode, pad[2];
        glm::mat4 prev_vp;
    } pc{};
    static_assert(offsetof(decltype(pc), count) == 128);
    std::copy(view.planes.begin(), view.planes.end(), pc.planes);
    pc.eye_range = view.eye_range;
    pc.bounds = slot.address;
    pc.output = slot.address + (kVegDispatchOffset*(forest_omm::enabled?5u:1u));
    pc.count = n | (forest_omm::enabled ? 0x80000000u : 0u);
    static_assert(offsetof(decltype(pc), prev_vp) == 144);
    if (!eng.veg_groups_async_) {
        pc.mode = uint32_t(eng.occl_mode_ + .5f);
        pc.prev_vp = eng.veg_cull_prev_vp_;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_cull_layout_, 1, 1, &eng.veg_set_, 0, nullptr);
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_groups_pipeline_);
    vkCmdPushConstants(cmd, eng.veg_cull_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (n + 63) / 64, 1, 1);
    if (!eng.veg_groups_async_) {
        mb.srcStageMask |= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.srcAccessMask |= VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        mb.dstStageMask |= VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
        mb.dstAccessMask |= VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier2(cmd, &dep);
    }
    eng.veg_groups_ready_ = true;
}

bool PlantsSys::veg_flat_cards_ready() const {
    return eng.veg_split_cards_ && eng.veg_flat_depth_pipeline_ && eng.veg_flat_gbuf_pipeline_ &&
           eng.veg_mesh_depth_pipeline_ && eng.veg_mesh_gbuf_pipeline_ &&
           eng.veg_gbuf_pipeline_ && eng.deferred_owns_lighting();
}

static float previous_wind = 0.f;

void PlantsSys::cull_vegetation(VkCommandBuffer cmd) {
    if (!eng.veg_cull_pipeline_ || eng.veg_count_ == 0 || eng.sys<PartySys>().party_sealed()) return;
    if (!eng.veg_groups_async_) prepare_veg_groups(cmd);
    // The command template and instances were uploaded together at frame start.
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;

    const FrameView& fv = eng.current_frame_view_;
    // (the depth pyramids, the camera-cut test and the occlusion mode: occlusion_begin, earlier this frame)
    struct { glm::vec4 planes[6]; glm::vec4 cam; glm::vec4 params; glm::mat4 prev_vp; glm::vec4 hiz;
             float tri_budget, wind_time; uint32_t flags; float altitude;
             VkDeviceAddress groups; float tree_pixels; float prev_wind; glm::uvec4 forest_cover; } pc{};
    static_assert(offsetof(decltype(pc), groups) == 224 && offsetof(decltype(pc), tree_pixels) == 232 &&
                  offsetof(decltype(pc), prev_wind) == 236 && offsetof(decltype(pc), forest_cover) == 240 && sizeof(pc) == 256);
    const auto& group_slot = eng.veg_group_slot_[eng.frame_number_ % kFrameOverlap];
    if (eng.veg_groups_ready_) pc.groups = group_slot.address + (kVegDispatchOffset*(forest_omm::enabled?5u:1u));
    // (veg_cull.comp: the trees' triangle budget; the hooks of engine/veg_lod.h; the camera's height
    //  as the streamed woods count it - veg_stream.cpp eye_h - for the trees' reach)
    pc.tri_budget = veg_tri_budget();
    pc.altitude = volcano::snags::eye_height(fv.eye_pos, eng.rt_.water_level);
    pc.flags = (veglod::hook_colours() ? 1u : 0u) | (veglod::hook_no_fade() ? 2u : 0u) |
               (veglod::hook_old_buckets() ? 4u : 0u) | 8u | (veglod::hook_seven_buckets() ? 16u : 0u) |
               (veglod::root_lod_enabled() ? 32u : 0u) | (uint32_t(veglod::hook_force_lod() + 1) << 9);
    for (int i = 0; i < 6; ++i) pc.planes[i] = fv.frustum.planes[i];
    // Detail is chosen for the OUTPUT resolution (the upscaler reconstructs
    // to it), not the internal render resolution.
    const float ppr = veglod::pixels_per_radian(float(eng.swapchain_extent_.height));
    pc.cam = glm::vec4(fv.eye_pos, ppr);
    const uint32_t regular = eng.veg_cluster_count_ ? eng.veg_cluster_first_ : eng.veg_count_;     // (clustered rocks: cull_clusters)
    pc.params = glm::vec4(float(regular), std::min(eng.object_far_, eng.rt_.tree_draw_distance), std::max(0.25f, eng.rt_.veg_lod_bias) * veg_lod_res_scale(),
                          std::floor(eng.occl_mode_) + 0.49f * glm::clamp(eng.season_w_[3], 0.0f, 1.0f));      // (the push range is full: the winter rides on the mode's fraction - veg_cull.comp pc_winter)
    pc.tree_pixels = veglod::tree_pixels(float(eng.swapchain_extent_.height), fv.proj[1][1], pc.params.z, veglod::hook_no_fade());
    pc.flags |= 128u;  // ArchInfo includes the fitted plant bounds.
    if (veg_flat_cards_ready()) pc.flags |= 64u;
    if (forest_omm::poses) pc.flags |= 16384u;
    // Keep the full 28-bit ID path for exceptionally large editor scenes.
    if (forest_omm::enabled && eng.veg_count_<=veglod::wood_id_limit && !(pc.flags&(2u|4u|16u))) pc.flags |= 32768u;
    if (forest_omm::enabled) {
        // Keep the 256-byte push range and the graphics-only scene UBO.
        const float strength = glm::clamp(eng.rt_.grass_wind * 12.5f, 0.f, 1.f);
        pc.flags |= 256u | (uint32_t(strength * 65535.f + .5f) << 16);
        pc.wind_time = eng.anim_time_;
        pc.prev_wind = eng.prev_view_proj_valid_ ? previous_wind : eng.anim_time_;
    }
    pc.prev_vp = eng.veg_cull_prev_vp_;
    static const bool forest_lod = !std::getenv("VIBE_VEG_NO_FOREST_LOD"); // Use projected size alone even behind dense rows of trees.
    const auto t_cover = veglod::hook_log() ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    forest::Shelter shelter;
    pc.forest_cover = glm::uvec4(0);
    if (eng.veg_groups_ready_) {
        const auto& local = forest::nearby(eng.veg_boxes_,fv.eye_pos,[&](uint32_t i) { return eng.veg_inst_cpu_[i].pos_scale; });
        for (uint32_t i : local) {
            const auto& v = eng.veg_inst_cpu_[i];
            const auto& arch = eng.veg_arch_[size_t(v.rot_arch_phase.y+.5f)];
            const float height = arch.height * v.pos_scale.w * (v.rot_arch_phase.w>0.f ? v.rot_arch_phase.w : 1.f);
            shelter.add(glm::vec3(v.pos_scale)-fv.eye_pos, height, arch.species == 1 ? 1.f-.8f*eng.season_w_[3] : 1.f);
        }
        if (eng.pfx_) eng.pfx_->canopy = shelter.shade();
        if (forest_lod && !veglod::hook_no_fade() && veglod::hook_force_lod() < 0)
            pc.forest_cover = shelter.pack(fv.proj[1][1]);
    }
    pc.hiz = glm::vec4(float(eng.veg_hiz_w_), float(eng.veg_hiz_h_), float(eng.veg_hiz_mips_), glm::clamp(eng.rt_.tree_impostor_px, 7.0f, 64.0f) * pc.params.z);   // .w: the size at which a tree becomes its card - in pixels of the OUTPUT, whatever the detail setting (the shader's measure carries that factor)
    // The first depth level rounds up to half resolution. With no pyramid
    // (e.g. at startup), still supply the bound for the stem test.
    if (eng.occl_mode_ == 0) pc.hiz.y = float((eng.render_extent_.height + 1u) / 2u);
    // VIBE_LOG_VEGLOD=1: once a second, what the cull shader decides - counted here with the same
    // numbers (engine/veg_lod.h; the frustum, not the occlusion test): trees and bushes per level,
    // how many are blending with their card or fading in / out, how many changed level since the
    // last line, and how many plants of the streamed woods came or went while in sight ("pops").
    if (veglod::hook_log()) {
        static auto t_last = std::chrono::steady_clock::now();
        static std::vector<uint8_t> was;
        const auto t_now = std::chrono::steady_clock::now();
        if (std::chrono::duration<float>(t_now - t_last).count() > 1.0f) {
            t_last = t_now;
            float mean = 0.f;
            for (unsigned j=0; j<16; ++j) mean += forest::forest_bin(pc.forest_cover,j)/16.f;
            log::infof("[woods] local %.1f, mean cover %.3f, shade %.2f, CPU %.1f us", double(shelter.local), double(mean), double(shelter.shade()),
                       std::chrono::duration<double,std::micro>(t_now-t_cover).count());
            if (was.size() != eng.veg_count_) was.assign(eng.veg_count_, 0xFF);
            uint32_t n_lvl[5]{}, n_blend = 0, n_fade = 0, n_change = 0;
            double tris = 0.0, tris_sp[3] = {};
            uint32_t n_sp[3][5] = {};
            const float scale = ppr * pc.params.z, far_m = pc.params.y;
            for (uint32_t i = 0; i < regular; ++i) {
                const VegInstance& v = eng.veg_inst_cpu_[i];
                const size_t a = size_t(veglod::decode_arch(v.rot_arch_phase.y));
                uint8_t code = 0xFF;
                if (v.pos_scale.w > 0.0f && a < eng.veg_arch_.size() && eng.veg_arch_[a].species <= 2) {
                    const float ysq = v.rot_arch_phase.w > 0.0f ? v.rot_arch_phase.w : 1.0f;
                    glm::vec3 c = glm::vec3(v.pos_scale) + glm::vec3(0.0f, eng.veg_arch_[a].height * 0.5f * v.pos_scale.w * ysq, 0.0f);
                    float r = eng.veg_arch_[a].radius * v.pos_scale.w * std::max(ysq, 1.0f) + 0.6f;
                    const float d = glm::distance(c, fv.eye_pos);
                    const bool tree = eng.veg_arch_[a].species < 2 && eng.veg_has_imp_[a] != 0;
                    if (tree) {
                        const float g = 1.0f + 0.35f * veglod::smoothstep(1500.0f, 3200.0f, d);
                        c.y += eng.veg_arch_[a].height * 0.5f * v.pos_scale.w * ysq * (g - 1.0f);
                        r = (r - 0.6f) * g + 0.6f;
                    }
                    bool in = d <= far_m + r;
                    for (int p = 0; p < 6 && in; ++p) in = glm::dot(glm::vec3(pc.planes[p]), c) + pc.planes[p].w >= -r;
                    if (in) {
                        const float px0 = r / std::max(d, 0.1f) * scale;
                        const float keep = veglod::keep_number(v.rot_arch_phase.z, v.pos_scale.x, v.pos_scale.z);
                        float pres = tree ? veglod::tree_presence(keep, r / std::max(d, 0.1f) * pc.tree_pixels, d, far_m)
                                          : std::min(veglod::presence_size(keep, px0), veglod::presence_far(keep, d, far_m));
                        pres = std::min(pres, veglod::presence_reach(veglod::decode_reach(v.rot_arch_phase.y), std::max(d, pc.altitude)));
                        if (veglod::hook_no_fade()) pres = (px0 < 0.9f + 0.7f * keep || keep < veglod::smoothstep(0.8f * far_m, far_m, d)) ? 0.0f : 1.0f;
                        if (veglod::hide_steps(pres) < 32) {
                            float px = px0 * veglod::inst_dither(v.rot_arch_phase.z);
                            const float shelter = tree && v.rot_arch_phase.z >= -.5f
                                ? forest::forest_shelter(pc.forest_cover,c-fv.eye_pos,d,r) : 0.f;
                            px *= forest::forest_lod_scale(shelter,d-r);
                            const float full = float(eng.veg_cmd_template_[a * kVegDrawLods].indexCount) / 3.0f;
                            const float raw = veglod::tree_detail(px, eng.veg_arch_[a].species == 2, veg_tri_budget(), full);
                            const float detail = tree && v.rot_arch_phase.z >= -.5f
                                ? forest::forest_mesh_detail(raw,shelter,d-r,px) : raw;
                            const int lvl = veglod::detail_bucket(detail);
                            const veglod::CardBlend b = veglod::card_blend(px, pc.hiz.w, eng.veg_has_imp_[a] != 0, tree, detail);
                            code = uint8_t(b.card && !b.mesh ? veglod::kCardLevel : lvl);
                            ++n_lvl[code];
                            if (b.card && b.mesh) ++n_blend;
                            if (pres < 1.0f) ++n_fade;
                            int db = veglod::hook_old_buckets() ? veglod::bucket_of_level(lvl) : veglod::draw_bucket(detail);
                            if (veglod::root_lod_enabled() && !veglod::hook_old_buckets() && eng.veg_arch_[a].species < 2 && v.rot_arch_phase.z >= -0.5f)
                                db = veglod::root_bucket(db, d, r, v.pos_scale.w, ppr, veglod::inst_dither(v.rot_arch_phase.z));
                            if (veglod::hook_seven_buckets()) db = std::min(db, veglod::kLastBuilt);
                            if (db >= 3 && veglod::bucket_filtered(db)) {
                                const float foot = glm::distance(glm::vec3(v.pos_scale), fv.eye_pos);
                                db = int(veglod::plant_stem_level(db, float(eng.veg_arch_[a].species), foot, v.pos_scale.w, 2.f * pc.hiz.y, glm::clamp(eng.season_w_[3], 0.0f, 1.0f)));
                            }
                            double submitted = (b.mesh ? double(eng.veg_cmd_template_[a * kVegDrawLods + size_t(db)].indexCount) / 3.0 : 0.0)
                                             + (b.card ? 2.0 : 0.0);
                            if (b.mesh && (pc.flags&32768u) && veglod::wood_transition(db,float(eng.veg_arch_[a].species),v.rot_arch_phase.z)) {
                                const float rootPx=ppr*v.pos_scale.w*veglod::inst_dither(v.rot_arch_phase.z)/std::max(d-r,.001f);
                                if (veglod::wood_share(db,detail,rootPx)) {
                                    const float foot=glm::distance(glm::vec3(v.pos_scale),fv.eye_pos);
                                    const auto fine=veglod::plant_stem_level(db-1,float(eng.veg_arch_[a].species),foot,v.pos_scale.w,2.f*pc.hiz.y,glm::clamp(eng.season_w_[3],0.f,1.f));
                                    const size_t first=eng.veg_cmd_template_.size()-eng.veg_arch_.size()*veglod::wood_levels;
                                    submitted+=double(eng.veg_cmd_template_[first+a*veglod::wood_levels+fine].indexCount)/3.;
                                }
                            }
                            tris += submitted;
                            ++n_sp[eng.veg_arch_[a].species][code];
                            tris_sp[eng.veg_arch_[a].species] += submitted;
                        }
                    }
                }
                if (was[i] != 0xFF && code != 0xFF && was[i] != code) ++n_change;
                was[i] = code;
            }
            log::infof("[veglod] in the view: %u whole, %u / %u / %u thinned, %u cards (%u blending mesh + card, %u fading in or out); %u changed level; %u pops; at most %.2f M triangles submitted; eye (%.0f, %.0f, %.0f)",
                       n_lvl[0], n_lvl[1], n_lvl[2], n_lvl[3], n_lvl[4], n_blend, n_fade, n_change, veglod::g_pops.exchange(0), tris * 1e-6,
                       double(fv.eye_pos.x), double(fv.eye_pos.y), double(fv.eye_pos.z));
            static const char* kSp[3] = { "conifers", "leaf trees", "bushes" };
            for (int sp = 0; sp < 3; ++sp)
                log::infof("[veglod]   %s: %u whole, %u / %u / %u thinned, %u cards, at most %.2f M triangles", kSp[sp],
                           n_sp[sp][0], n_sp[sp][1], n_sp[sp][2], n_sp[sp][3], n_sp[sp][4], tris_sp[sp] * 1e-6);
        }
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_cull_pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_cull_layout_, 1, 1, &eng.veg_set_, 0, nullptr);
    if (pc.flags&16384u) {
        // The pose pool outlives a frame. Finish the previous frame's
        // readers, retire untouched owners, then permit fresh claims.
        mb.srcStageMask=VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.srcAccessMask=VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        mb.dstStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask=VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        vkCmdPipelineBarrier2(cmd,&dep);
        auto retire=pc;
        if (forest_omm::reset_poses) {
            // Clear previous-slot reads for the first cull after a replant.
            pc.flags|=8192u;
            forest_omm::reset_poses=false;
        }
        retire.flags=pc.flags|4096u;
        vkCmdPushConstants(cmd,eng.veg_cull_layout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(retire),&retire);
        vkCmdDispatch(cmd,forest_omm::pose_slots/128,1,1);
        vkCmdPipelineBarrier2(cmd,&dep);
    }
    vkCmdPushConstants(cmd, eng.veg_cull_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    if (eng.veg_groups_ready_) vkCmdDispatchIndirect(cmd, group_slot.buffer, (kVegDispatchOffset*(forest_omm::enabled?5u:1u)));
    else vkCmdDispatch(cmd, (regular + 127) / 128, 1, 1);

    mb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask  = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// The detail level of a tree is chosen by its size in pixels of the final picture. The picture
// is drawn smaller and upscaled (render scale): triangles finer than the pixels they are
// rasterised to cost their full price and show nothing. So the size is counted mostly in the
// pixels actually drawn - three quarters of the way from output to render resolution (the
// upscaler does win back some detail finer than a drawn pixel, from the frames before).
float PlantsSys::veg_lod_res_scale() const {
    const float rs = glm::clamp(float(eng.render_extent_.height) / float(std::max(1u, eng.swapchain_extent_.height)), 0.25f, 1.0f);
    // (0.8, 2026-12-30: a thinned tree's enlarged sprays now keep their leaves' size - veg.vert, `sprays` - so every level holds up from a fifth
    //  nearer: 0.12 ms less in a wood at 2560 x 1440, and nothing to be seen of it. In here because the ray scene and the shadows ask the same.)
    // (0.5, 2027-01-02, was 0.75: a fifth more of every tree at half the resolution, 0.2 ms at the edge of a wood - the owner: worth it)
    return 0.8f * glm::mix(1.0f, rs, 0.5f);
}

void PlantsSys::draw_vegetation(VkCommandBuffer cmd, bool depth_only) {
    if (eng.veg_count_ == 0 || eng.sys<PartySys>().party_sealed()) return;
    const FrameView& fv = eng.current_frame_view_;
    VkPipeline p = depth_only ? eng.veg_depth_pipeline_
                 : (eng.deferred_owns_lighting() && eng.veg_gbuf_pipeline_) ? eng.veg_gbuf_pipeline_
                 : eng.veg_color_pipeline_;
    if (!p) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    VkDescriptorSet sets[2] = { eng.scene_desc_set_, eng.veg_set_ };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.veg_layout_, 0, 2, sets, 0, nullptr);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &eng.veg_mesh_.vertex_buffer, &off);
    vkCmdBindIndexBuffer(cmd, eng.veg_mesh_.index_buffer, 0, VK_INDEX_TYPE_UINT32);
    PushConstants pc{};
    pc.mvp = fv.vp;
    pc.model = glm::mat4(1.0f);
    pc.prev_mvp = eng.prev_view_proj_valid_ ? eng.prev_view_proj_ : fv.vp;
    pc.color = glm::vec4(1.0f);
    // Instance vertices are already in world space. Pass the previous wind
    // sample in the unused homogeneous row of the vegetation model matrix.
    // A uniform branch keeps both passes on the same invariant position
    // path. The depth pass needs neither previous wind nor material colour.
    pc.model[1].w = depth_only ? 1.f : 0.f;
    pc.model[2].w = forest_omm::poses ? 2.f : (forest_omm::enabled ? 1.f : 0.f);
    if (forest_omm::enabled && eng.veg_count_<=veglod::wood_id_limit) pc.model[3].w=-1.f;
    pc.model[0].w = eng.prev_view_proj_valid_ ? previous_wind : eng.anim_time_;
    if (!depth_only) previous_wind = eng.anim_time_;
    pc.emissive = eng.sys<GroundSys>().grass_trail_window();                    // (veg.vert: low plants lean away from who walks through them)
    pc.tex_params = glm::vec4(-1.0f, -1.0f, 1.0f, 0.0f);
    pc.grass_params = glm::vec4(1.0f, 1.0f, 1.0f, -1.0f);   // veg draw, mesh mode, triplanar
    vkCmdPushConstants(cmd, eng.veg_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    // Near detail levels first, then the next, ...: the level follows the
    // distance, so this is roughly front to back - what is drawn first hides
    // what comes after and the depth test rejects it before its (cut-out)
    // fragment shader runs. (The commands lie archetype by archetype, one per
    // level: a stride of kVegDrawLods picks one level of every archetype.)
    {
        const uint32_t n_arch = uint32_t(eng.veg_arch_.size());
        static const bool by_level = !std::getenv("VIBE_VEG_NO_ORDER");
        static_assert(prims::kVegBuckets == kVegDrawLods + 1);
        const bool count_levels = !depth_only && prims::active_kind() == prims::kVeg;
        if (by_level || depth_only) {
            const bool early = by_level && eng.deferred_owns_lighting() && eng.veg_gbuf_pipeline_ &&
                               eng.veg_mesh_gbuf_pipeline_ && eng.veg_mesh_depth_pipeline_;
            if (early) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                         depth_only ? eng.veg_mesh_depth_pipeline_ : eng.veg_mesh_gbuf_pipeline_);
            for (int l = 0; l < kVegDrawLods; ++l) {
                if (eng.prof_detail_ && l == kVegDrawLods - 1) eng.prof_mark(cmd, depth_only ? "d_veg_mesh" : "w_veg_mesh");
                if (veglod::hook_skip() & (depth_only ? 64u : l == kVegDrawLods - 1 ? 32u : 16u)) continue;
                if (count_levels) prims::prim_switch(cmd, prims::kVeg, l);
                if (l == kVegDrawLods - 1) {
                    VkPipeline card = p;
                    if (depth_only && eng.veg_imp_depth_pipeline_) card = eng.veg_imp_depth_pipeline_;
                    if (!depth_only && early && eng.veg_card_gbuf_pipeline_) card = eng.veg_card_gbuf_pipeline_;
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, card);
                }
                vkCmdDrawIndexedIndirect(cmd, eng.veg_ind_buf_, VkDeviceSize(l) * sizeof(VkDrawIndexedIndirectCommand), n_arch,
                                         uint32_t(kVegDrawLods) * sizeof(VkDrawIndexedIndirectCommand));
                if (l == 0) {
                    const size_t first=veglod::lower_first(n_arch,eng.veg_split_cards_);
                    vkCmdDrawIndexedIndirect(cmd,eng.veg_ind_buf_,first*sizeof(VkDrawIndexedIndirectCommand),
                                             uint32_t(eng.veg_cmd_template_.size()-first),sizeof(VkDrawIndexedIndirectCommand));
                }
            }
            if (veg_flat_cards_ready() && !(veglod::hook_skip() & (depth_only ? 64u : 32u))) {
                // Relief cards are already in the depth buffer. Flat cards
                // run hardware EQUAL in colour before the atlas lookup.
                if (eng.prof_detail_) eng.prof_mark(cmd, depth_only ? "d_veg_relief" : "w_veg_relief");
                if (count_levels) prims::prim_switch(cmd, prims::kVeg, kVegDrawLods);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  depth_only ? eng.veg_flat_depth_pipeline_ : eng.veg_flat_gbuf_pipeline_);
                vkCmdDrawIndexedIndirect(cmd, eng.veg_ind_buf_, VkDeviceSize(n_arch) * kVegDrawLods * sizeof(VkDrawIndexedIndirectCommand),
                                         n_arch, sizeof(VkDrawIndexedIndirectCommand));
            }
            if (eng.prof_detail_) eng.prof_mark(cmd, depth_only ? "d_veg_cards" : "w_veg_cards");
            if (early || (depth_only && eng.veg_imp_depth_pipeline_)) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);      // (the rocks' clusters below)
        } else {
            vkCmdDrawIndexedIndirect(cmd, eng.veg_ind_buf_, 0, uint32_t(eng.veg_cmd_template_.size()),
                                     sizeof(VkDrawIndexedIndirectCommand));
        }
    }
    const bool prim_split = prims::active_kind() == prims::kVeg;       // (VIBE_LOG_PRIMS: the rocks counted on their own)
    if (prim_split) prims::prim_switch(cmd, prims::kRockClusters);
    eng.draw_clusters(cmd);     // the rocks, as clusters (same pipeline and sets)
    if (prim_split) prims::prim_switch(cmd, prims::kVeg);
    // Restore set 0 on the world layout for the callers' following draws.
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1,
                            &eng.scene_desc_set_, 0, nullptr);
}

// ---- The trees' ray-tracing shapes (engine/vk_engine/state/veg_blas_bank.h) ----
// TWO BANKS over the one vertex / index buffer: the shapes as they are drawn, and the broadleaves' bare
// branches for winter. The first is built once, at start-up, and COMPACTED (the driver sizes a structure
// for the worst case; the copy keeps what the build used). The winter bank is only there while the season
// can show it (vegrt::winter_bank_wanted): built without a wait on the frame thread when winter comes -
// one command buffer, one scratch buffer, the TLAS leaves its trees out until the fence has signalled -
// and given back when it is over, freed once the frames that may still trace it are done.
namespace forest_omm {
// A 16-byte header, three projection axes, then {coverage, rank base} per
// block and paired surfaces. Publish only after the hardware masks succeed.
static raybuf::Buffer surface_buffer;
static void upload_surfaces(VkDevice device, VmaAllocator alloc, size_t triangles) {
    const auto& data = crowns.surfaces;
    constexpr uint32_t side = 1u<<level;
    static_assert(sizeof(CrownSurfaces::Block) == 8);
    if (!triangles || data.blocks.size() != triangles*side*side/32 || data.samples.empty() ||
        data.materials.size()!=data.samples.size() || data.reverse.size()!=data.samples.size()) return;
    const uint32_t header[4] = {uint32_t(triangles), side, uint32_t(2*data.blocks.size()), uint32_t(data.samples.size())};
    const size_t table = data.blocks.size()*sizeof(CrownSurfaces::Block);
    static_assert(sizeof(crowns.axes)==48);
    const size_t prefix=sizeof(header)+sizeof(crowns.axes);
    const size_t bytes=prefix+table+4*data.samples.size()*sizeof(uint32_t);
    if (!surface_buffer.create(device, alloc, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, "forest ray surfaces", true, 16)) {
        surface_buffer.release(alloc);
        log::info("[forest] surface table unavailable, keeping instance colours");
        return;
    }
    auto* out = surface_buffer.mapped;
    std::memcpy(out,header,sizeof(header));
    std::memcpy(out+sizeof(header),crowns.axes.data(),sizeof(crowns.axes));
    std::memcpy(out+prefix,data.blocks.data(),table);
    // Keep the two sides in one cache line. The opacity lookup and block
    // popcount are shared even when the visible surfaces differ.
    auto* words=reinterpret_cast<uint32_t*>(out+prefix+table);
    size_t differences=0;
    for (size_t i=0;i<data.samples.size();++i) {
        const auto back=data.reverse[i];
        differences+=back.material!=data.materials[i];
        words[4*i]=data.samples[i];
        words[4*i+1]=data.materials[i];
        words[4*i+2]=back.surface;
        words[4*i+3]=back.material;
    }
    log::infof("[forest] %zu reverse crown samples with different UV, material or visibility",differences);
    surface_buffer.flush(alloc,bytes);
    surface_address = surface_buffer.address;
    log::infof("[forest] %zu of %zu crown microtriangles shaded, %zu bytes shared",data.samples.size(),
               triangles*side*side,bytes);
}
static leaf_coverage::Bake masks;
bool prepare(const std::vector<unsigned char>& atlas, int width, int height) {
    masks = leaf_coverage::bake(atlas, width, height, level);
    return !masks.bytes.empty();
}
} // namespace forest_omm

namespace {
struct VegBlasBuild {
    forest_omm::LeafLink leaves{};
    size_t q = 0;
    VkAccelerationStructureGeometryKHR geoms[2]{};
    VkAccelerationStructureBuildRangeInfoKHR ranges[2]{};
    uint32_t prim_counts[2]{};
    VkAccelerationStructureBuildGeometryInfoKHR bgi{};
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    VkDeviceSize scratch_off = 0;
};
struct DeadBlas { VkAccelerationStructureKHR as; VkBuffer buf; VmaAllocation alloc; uint64_t frame; uint64_t pending; };
struct VegBankState {
    forest_omm::ResidentMap resident{};
    bool winter = false;             // the winter bank is there (or being built)
    uint64_t winter_first = 0;       // the handle its build is pending under (mesh.h gpu_async_as_pending); 0: no shape needed one
    uint32_t gen = 0;                // a bank came or went
    std::vector<DeadBlas> grave;
} g_veg_bank;

void veg_bank_shutdown(VkDevice device, VmaAllocator alloc, bool wait) {
    VegBankState& S = g_veg_bank;
    bool busy = S.winter && gpu_async_as_pending(S.winter_first);
    for (const DeadBlas& d : S.grave) busy = busy || gpu_async_as_pending(d.pending);
    if (busy) gpu_async_reap(device, wait);
    for (const DeadBlas& d : S.grave) {
        if (d.as) g_rt.destroy_as(device, d.as, nullptr);
        if (d.buf) vmaDestroyBuffer(alloc, d.buf, d.alloc);
    }
    S.grave.clear();
    S.winter = false; S.winter_first = 0; ++S.gen;
}
} // namespace

namespace vegbank {
int winter_state() {
    const VegBankState& S = g_veg_bank;
    return !S.winter ? 0 : gpu_async_as_pending(S.winter_first) ? 1 : 2;
}
uint64_t signature() { return uint64_t(g_veg_bank.gen) * 4u + uint64_t(winter_state()); }
} // namespace vegbank

void PlantsSys::build_veg_blas() {
    if (eng.veg_arch_.empty() || !eng.veg_mesh_.vertex_buffer) return;
    VegBankState& S = g_veg_bank;
    // (winter shapes given back: freed when no frame in flight can trace them and their build is over)
    for (size_t i = 0; i < S.grave.size();) {
        const DeadBlas d = S.grave[i];
        if (eng.frame_number_ < d.frame + kFrameOverlap + 2 || gpu_async_as_pending(d.pending)) { ++i; continue; }
        if (d.as) g_rt.destroy_as(eng.device_, d.as, nullptr);
        if (d.buf) vmaDestroyBuffer(eng.allocator_, d.buf, d.alloc);
        S.grave[i] = S.grave.back();
        S.grave.pop_back();
    }
    const size_t bank = eng.veg_arch_.size() * kVegRtLevels;
    const bool first = eng.veg_blas_.empty();
    const bool want_winter = vegrt::winter_bank_wanted(eng.season_w_[3], S.winter);
    if (!first && want_winter == S.winter) return;
    if (first) eng.veg_blas_.resize(2 * bank);
    if (!first && !want_winter) {
        size_t n = 0;
        for (size_t q = bank; q < 2 * bank; ++q) {
            VegBlas& B = eng.veg_blas_[q];
            if (B.as) { S.grave.push_back({ B.as, B.buf, B.alloc, eng.frame_number_, S.winter_first }); ++n; }
            B = {};
        }
        S.winter = false; S.winter_first = 0; ++S.gen;
        log::infof("[veg] winter branches given back (%zu structures)", n);
        return;
    }

    const uint32_t shared_families[2] = { eng.graphics_queue_family_, eng.compute_queue_family_ };
    const VkDeviceAddress vbo = buffer_device_address(eng.device_, eng.veg_mesh_.vertex_buffer);
    const VkDeviceAddress ibo = buffer_device_address(eng.device_, eng.veg_mesh_.index_buffer);
    // Each mesh LOD has a corresponding ray shape. The optional forest
    // path substitutes a whole-tree proxy at the last level.
    static constexpr int kRtLod[kVegRtLevels] = { 0, 2, 4, 6 };      // (the built meshes' draw buckets: veg_lod.h bucket_of_level)
    // Only the synchronous leafy bank consumes the map. All its builds and
    // compaction copies finish before the temporary build inputs go away.
    forest_omm::LeafMicromaps maps(eng.device_, eng.allocator_);
    unsigned mapped_shapes = 0, mapped_shrubs = 0, mapped_pots = 0, crown_shapes = 0, replaced = 0;
    if (first && forest_omm::hardware) {
        uint32_t longest = 0;
        for (const auto& r : eng.veg_lod_ranges_)
            if (r.card_start < r.index_count) longest = std::max(longest, (r.index_count - r.card_start) / 3u);
        forest_omm::built = maps.build(forest_omm::masks, longest, eng.graphics_queue_, eng.graphics_queue_family_,
                                         eng.compute_queue_distinct_ ? eng.compute_queue_family_ : eng.graphics_queue_family_);
        if (forest_omm::built) {
            forest_omm::upload_surfaces(eng.device_,eng.allocator_,forest_omm::crowns.positions.size()/3);
            forest_omm::surface_first.assign(eng.veg_arch_.size(),-1);
        }
        forest_omm::masks = {};
        forest_omm::crowns = {};
        if (!forest_omm::built) log::info("[forest] leaf masks unavailable, using shader cutouts");
    }
    auto& crowns = forest_omm::crown_clusters;
    if (first && forest_omm::built && forest_omm::clusters &&
        !crowns.build(eng.device_, eng.physical_device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_,
                      eng.compute_queue_distinct_ ? eng.compute_queue_family_ : eng.graphics_queue_family_, maps, blas_data_access_flag()))
        log::info("[clas] unavailable, retaining conventional tree BLAS");
    // What one bank is built from. (pGeometries is set by the caller: the list may still move.)
    auto collect = [&](bool winter, VkBuildAccelerationStructureFlagsKHR extra, uint64_t& skipped_cards) {
        std::vector<VegBlasBuild> out;
        // Leave the two normal banks in their original slots. The optional
        // branch shapes follow both and must never retire with the winter bank.
        out.reserve(bank + (winter ? 0 : (1+2*branch_shadow::sectors)*branch_shadow::models.size()));
        for (size_t q = winter ? bank : 0; q < (winter ? 2 * bank : bank); ++q) {
            const size_t a = (q % bank) / kVegRtLevels;
            const auto& r = eng.veg_lod_ranges_[a * kVegDrawLods + kRtLod[q % kVegRtLevels]];
            if (winter) {
                if (!vegrt::winter_shape(eng.veg_arch_[a].species, r.card_cell, r.card_start, r.index_count)) continue;
                skipped_cards += (r.index_count - r.card_start) / 3;
                if (r.card_start <= r.rt_start) continue;
            }
            if (!winter && q % kVegRtLevels == kVegRtLevels-1 && a < crowns.shapes.size() && crowns.shapes[a]) {
                eng.veg_blas_[q].addr = crowns.shapes[a];
                forest_omm::surface_first[a] = maps.crown_offsets()[a];
                ++crown_shapes;
                replaced += (r.index_count - std::min(r.rt_start, r.index_count)) / 3u;
                continue;
            }
            // The reserved vector owns the pNext nodes and usage counts. At
            // most one record per bank entry, so these addresses stay stable.
            VegBlasBuild& b = out.emplace_back();
            b.q = q;
            VkAccelerationStructureGeometryTrianglesDataKHR tri{};
            tri.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
            tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            tri.vertexData.deviceAddress = vbo + VkDeviceAddress(r.first_vertex) * sizeof(Vertex);
            tri.vertexStride = sizeof(Vertex);
            tri.maxVertex = r.vertex_count - 1;
            tri.indexType = VK_INDEX_TYPE_UINT32;
            tri.indexData.deviceAddress = ibo + VkDeviceAddress(r.first_index) * sizeof(uint32_t);
            VkAccelerationStructureGeometryKHR geom{};
            geom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
            geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            geom.geometry.triangles = tri;
            geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
            b.bgi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
            b.bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            b.bgi.flags = blas_data_access_flag() | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR | extra;
            b.bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
            // Leaf cards go in a second, NON-opaque geometry: shadow rays then
            // run the leaf cut-out test on them (see any_hit_m in the shaders)
            // instead of treating every card as a solid rectangle.
            b.geoms[0] = b.geoms[1] = geom;
            b.prim_counts[0] = r.index_count / 3;
            uint32_t ngeo = 1;
            if (r.card_start != 0xFFFFFFFFu && r.card_start > 0 && r.card_start < r.index_count) {
                b.prim_counts[0] = r.card_start / 3;
                b.prim_counts[1] = (r.index_count - r.card_start) / 3;
                b.geoms[1].flags = 0;
                b.ranges[1].primitiveOffset = r.card_start * uint32_t(sizeof(uint32_t));
                ngeo = winter ? 1 : 2;
            }
            // (a tree's far roots lie in front of the traced part and are left out: engine/tree_roots.h)
            const uint32_t rt0 = std::min(r.rt_start / 3u, b.prim_counts[0]);
            b.prim_counts[0] -= rt0;
            b.ranges[0].primitiveOffset = rt0 * 3u * uint32_t(sizeof(uint32_t));
            b.ranges[0].primitiveCount = b.prim_counts[0];
            b.ranges[1].primitiveCount = b.prim_counts[1];
            if (ngeo == 2 && forest_omm::built) {
                if (q % kVegRtLevels == kVegRtLevels-1 && maps.crown(b.leaves, b.geoms[0].geometry.triangles, a)) {
                    forest_omm::surface_first[a] = maps.crown_offsets()[a];
                    // One whole-tree silhouette per axis. The ordinary LOD
                    // hysteresis and TLAS slot continue to own the instance.
                    ++crown_shapes;
                    replaced += b.prim_counts[0] + b.prim_counts[1];
                    ngeo = 1;
                    b.ranges[0].primitiveOffset = 0;
                    b.ranges[0].primitiveCount = b.prim_counts[0] = forest_omm::CrownBake::triangles;
                } else if (maps.attach(b.leaves, b.geoms[1].geometry.triangles, r.card_cell, b.prim_counts[1],
                                       q % kVegRtLevels >= 2)) {
                    ++mapped_shapes;
                    if (eng.veg_arch_[a].garden >= 0) ++mapped_pots;
                    else if (eng.veg_arch_[a].species == 2) ++mapped_shrubs;
                }
            }
            b.bgi.geometryCount = ngeo;
            b.bgi.pGeometries = b.geoms;
            b.sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
            g_rt.get_as_build_sizes(eng.device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b.bgi, b.prim_counts, &b.sizes);
            b.bgi.pGeometries = nullptr;
            if (winter || q % kVegRtLevels || ngeo != 2 || a >= branch_shadow::models.size()) continue;
            auto& tree = branch_shadow::models[a];
            if (!tree.parts || !b.prim_counts[0]) continue;
            // Each sector has its own leaf geometry and starts on an even
            // triangle. The reserved vector keeps the micromap links stable.
            auto piece = [&](const branch_shadow::Sector* sector) {
                auto& part = out.emplace_back();
                part.q = eng.veg_blas_.size();
                eng.veg_blas_.emplace_back();
                part.bgi = b.bgi;
                part.bgi.geometryCount = 1;
                part.geoms[0] = b.geoms[0];
                if (sector) {
                    auto& cards = part.geoms[0].geometry.triangles;
                    cards.indexData.deviceAddress = ibo + sizeof(uint32_t)*sector->first;
                    part.geoms[0].flags = 0;
                    part.ranges[0].primitiveCount = sector->count/3;
                    if (forest_omm::built)
                        maps.attach(part.leaves, cards, r.card_cell, part.ranges[0].primitiveCount, false);
                } else part.ranges[0] = b.ranges[0];
                part.prim_counts[0] = part.ranges[0].primitiveCount;
                part.bgi.pGeometries = part.geoms;
                part.sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
                g_rt.get_as_build_sizes(eng.device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                       &part.bgi, part.prim_counts, &part.sizes);
                part.bgi.pGeometries = nullptr;
                return uint32_t(part.q);
            };
            tree.wood = piece(nullptr);
            for (auto& group : tree.groups) if (group.count) group.shape = piece(&group);
            for (auto& group : tree.reduced.groups) if (group.count) group.shape = piece(&group);
        }
        return out;
    };
    auto make_as = [&](VkDeviceSize size, VegBlas& B, bool for_a_while = false) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = size;
        bci.usage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        bci.sharingMode = eng.compute_queue_distinct_ ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = eng.compute_queue_distinct_ ? 2u : 0u;
        bci.pQueueFamilyIndices = eng.compute_queue_distinct_ ? shared_families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (for_a_while) aci.pool = partblas::build_pool(eng.allocator_);
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &B.buf, &B.alloc, nullptr), "veg blas buf");
        vmaSetAllocationName(eng.allocator_, B.alloc, "tree ray shapes");
        VkAccelerationStructureCreateInfoKHR ci{};
        ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
        ci.buffer = B.buf; ci.size = size;
        ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        vk_check(g_rt.create_as(eng.device_, &ci, nullptr, &B.as), "veg blas");
    };

    if (first) {
        // THE FIRST BANK, at start-up: a build and its compacted-size query per shape (each waited for, as
        // before), then every structure that came out smaller is copied into one of its real size.
        uint64_t none = 0;
        std::vector<VegBlasBuild> builds = collect(false, VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR, none);
        VkQueryPool qpool = VK_NULL_HANDLE;
        if (!builds.empty()) {
            VkQueryPoolCreateInfo qpci{};
            qpci.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            qpci.queryType = VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR;
            qpci.queryCount = uint32_t(builds.size());
            vk_check(vkCreateQueryPool(eng.device_, &qpci, nullptr, &qpool), "veg blas compaction queries");
        }
        VkDeviceSize bytes_built = 0;
        for (size_t i = 0; i < builds.size(); ++i) {
            VegBlasBuild& b = builds[i];
            VegBlas& B = eng.veg_blas_[b.q];
            make_as(b.sizes.accelerationStructureSize, B, true);
            bytes_built += b.sizes.accelerationStructureSize;
            b.bgi.pGeometries = b.geoms;
            b.bgi.dstAccelerationStructure = B.as;
            VmaAllocation salloc = nullptr;
            VkBuffer scratch = make_buffer(eng.allocator_, b.sizes.buildScratchSize + kAsScratchPad,
                                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                           false, salloc, nullptr);
            b.bgi.scratchData.deviceAddress = scratch_device_address(eng.device_, scratch);
            vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
                if (qpool) vkCmdResetQueryPool(cb, qpool, uint32_t(i), 1);
                const VkAccelerationStructureBuildRangeInfoKHR* pr = b.ranges;
                g_rt.cmd_build_as(cb, 1, &b.bgi, &pr);
                if (!qpool) return;
                // (the query reads the finished build: rt_setup.cpp bake_merged_static_blas)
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
                g_rt.cmd_write_as_props(cb, 1, &B.as, VK_QUERY_TYPE_ACCELERATION_STRUCTURE_COMPACTED_SIZE_KHR, qpool, uint32_t(i));
            });
            vmaDestroyBuffer(eng.allocator_, scratch, salloc);
        }
        VkDeviceSize bytes_kept = bytes_built;
        if (qpool) {
            std::vector<VkDeviceSize> tsize(builds.size(), 0);
            const VkResult qr = vkGetQueryPoolResults(eng.device_, qpool, 0, uint32_t(builds.size()), tsize.size() * sizeof(VkDeviceSize),
                                                      tsize.data(), sizeof(VkDeviceSize), VK_QUERY_RESULT_WAIT_BIT | VK_QUERY_RESULT_64_BIT);
            vkDestroyQueryPool(eng.device_, qpool, nullptr);
            std::vector<VegBlas> tight(builds.size());
            bool any = false;
            if (qr == VK_SUCCESS)
                for (size_t i = 0; i < builds.size(); ++i)
                    if (tsize[i] > 0 && tsize[i] < builds[i].sizes.accelerationStructureSize) { make_as(tsize[i], tight[i]); any = true; }
            if (any) {
                vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
                    for (size_t i = 0; i < builds.size(); ++i) {
                        if (!tight[i].as) continue;
                        VkCopyAccelerationStructureInfoKHR ci{};
                        ci.sType = VK_STRUCTURE_TYPE_COPY_ACCELERATION_STRUCTURE_INFO_KHR;
                        ci.src = eng.veg_blas_[builds[i].q].as;
                        ci.dst = tight[i].as;
                        ci.mode = VK_COPY_ACCELERATION_STRUCTURE_MODE_COMPACT_KHR;
                        g_rt.cmd_copy_as(cb, &ci);
                    }
                });
                // (waited for above, and no TLAS has been built yet: the originals go at once)
                for (size_t i = 0; i < builds.size(); ++i) {
                    if (!tight[i].as) continue;
                    VegBlas& B = eng.veg_blas_[builds[i].q];
                    g_rt.destroy_as(eng.device_, B.as, nullptr);
                    vmaDestroyBuffer(eng.allocator_, B.buf, B.alloc);
                    B = tight[i];
                    bytes_kept -= builds[i].sizes.accelerationStructureSize - tsize[i];
                }
            }
        }
        for (const VegBlasBuild& b : builds) eng.veg_blas_[b.q].addr = as_device_address(eng.device_, eng.veg_blas_[b.q].as);
        ++S.gen;
        if (branch_shadow::enabled)
            log::infof("[forest] %zu ray shapes for moving crowns and their trunks", eng.veg_blas_.size()-2*bank);
        if (forest_omm::built && forest_omm::surface_address)
            groves::build(eng.device_,eng.allocator_,eng.graphics_queue_,eng.graphics_queue_family_,
                          eng.compute_queue_distinct_?eng.compute_queue_family_:eng.graphics_queue_family_,
                          maps,eng.veg_blas_,eng.veg_inst_cpu_,eng.veg_arch_);
        maps.retain_if_needed(S.resident);
        if (forest_omm::built) log::infof("[forest] %u leafy ray shapes (%u shrubs, %u garden), %u whole trees (%u -> %u distant triangles)",
            mapped_shapes, mapped_shrubs, mapped_pots, crown_shapes, replaced, crown_shapes * forest_omm::CrownBake::triangles);
        log::infof("[veg] tree ray shapes: %zu structures, %.2f MiB as built, %.2f MiB kept after compaction",
                   builds.size(), double(bytes_built) / 1048576.0, double(bytes_kept) / 1048576.0);
    }
    if (!want_winter) return;

    // THE WINTER BANK, not waited for: every build in one command buffer, each with its own aligned slice
    // of one scratch buffer (so they need no barrier between them - castle_mesh.cpp build_castle_mesh_blas).
    uint64_t skipped_cards = 0;
    std::vector<VegBlasBuild> builds = collect(true, 0u, skipped_cards);
    VkDeviceSize scratch_total = 0, bytes = 0;
    for (VegBlasBuild& b : builds) {
        VegBlas& B = eng.veg_blas_[b.q];
        make_as(b.sizes.accelerationStructureSize, B);
        B.addr = as_device_address(eng.device_, B.as);
        bytes += b.sizes.accelerationStructureSize;
        b.bgi.dstAccelerationStructure = B.as;
        b.scratch_off = scratch_total;
        scratch_total += (b.sizes.buildScratchSize + kAsScratchPad - 1) & ~(kAsScratchPad - 1);
    }
    S.winter = true; S.winter_first = 0; ++S.gen;
    log::infof("[veg] winter branches %.2f MiB in %zu structures, %llu leaf triangles omitted across shapes",
               double(bytes) / 1048576.0, builds.size(), (unsigned long long)skipped_cards);
    if (builds.empty()) return;
    VmaAllocation salloc = nullptr;
    VkBuffer scratch = make_buffer(eng.allocator_, scratch_total + kAsScratchPad,
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                   false, salloc, nullptr);
    const VkDeviceAddress base = scratch_device_address(eng.device_, scratch);
    std::vector<uint64_t> pending;
    pending.reserve(builds.size());
    for (VegBlasBuild& b : builds) {
        b.bgi.pGeometries = b.geoms;
        b.bgi.scratchData.deviceAddress = base + b.scratch_off;
        pending.push_back(uint64_t(b.bgi.dstAccelerationStructure));
    }
    S.winter_first = pending.front();
    pending.erase(pending.begin());
    VmaAllocator al = eng.allocator_;
    gpu_async_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
        [&](VkCommandBuffer cb) {
            constexpr size_t kGroup = 64;      // (in groups: the driver takes the infos as arrays)
            std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos;
            std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> ranges;
            for (size_t i = 0; i < builds.size(); i += kGroup) {
                const size_t n = std::min(kGroup, builds.size() - i);
                infos.clear(); ranges.clear();
                for (size_t k = 0; k < n; ++k) { infos.push_back(builds[i + k].bgi); ranges.push_back(builds[i + k].ranges); }
                g_rt.cmd_build_as(cb, uint32_t(n), infos.data(), ranges.data());
            }
        },
        [al, scratch, salloc]() { vmaDestroyBuffer(al, scratch, salloc); },
        S.winter_first, std::move(pending));
}

void PlantsSys::destroy_vegetation() {
    destroy_tree_shadows();
    wv_shutdown();
    veg_bank_shutdown(eng.device_, eng.allocator_, !eng.device_lost_);      // (the winter shapes given back and not yet freed)
    for (auto& B : eng.veg_blas_) {
        if (B.as) g_rt.destroy_as(eng.device_, B.as, nullptr);
        if (B.buf) vmaDestroyBuffer(eng.allocator_, B.buf, B.alloc);
    }
    eng.veg_blas_.clear();
    branch_shadow::models.clear();
    branch_shadow::moving = false;
    forest_omm::crown_clusters.release(eng.allocator_);
    forest_omm::surface_buffer.release(eng.allocator_);
    forest_omm::surface_first.clear();
    forest_omm::surface_address = 0;
    groves::records.release(eng.allocator_);
    groves::shapes.release(eng.allocator_);
    groves::forest={};
    groves::selection={};
    forest_omm::grove_address=0;
    g_veg_bank.resident.release(eng.device_, eng.allocator_);
    forest_omm::built = false;
    for (VkPipeline* p : { &eng.veg_groups_pipeline_, &eng.veg_cull_pipeline_, &eng.veg_color_pipeline_, &eng.veg_gbuf_pipeline_, &eng.veg_depth_pipeline_, &eng.veg_card_gbuf_pipeline_, &eng.veg_mesh_depth_pipeline_, &eng.veg_mesh_gbuf_pipeline_, &eng.veg_imp_depth_pipeline_,
                           &eng.veg_flat_depth_pipeline_, &eng.veg_flat_gbuf_pipeline_ })
        if (*p) { vkDestroyPipeline(eng.device_, *p, nullptr); *p = VK_NULL_HANDLE; }
    if (eng.veg_layout_) vkDestroyPipelineLayout(eng.device_, eng.veg_layout_, nullptr);
    if (eng.veg_cull_layout_) vkDestroyPipelineLayout(eng.device_, eng.veg_cull_layout_, nullptr);
    eng.veg_layout_ = eng.veg_cull_layout_ = VK_NULL_HANDLE;
    destroy_veg_hiz();
    destroy_veg_hiz_pipeline();
    if (eng.veg_fade_buf_) { vmaDestroyBuffer(eng.allocator_, eng.veg_fade_buf_, eng.veg_fade_alloc_); eng.veg_fade_buf_ = VK_NULL_HANDLE; }
    for (VkShaderModule* m : { &eng.veg_vert_module_, &eng.veg_cull_module_, &eng.veg_depth_frag_module_, &eng.veg_hiz_module_, &eng.veg_card_gbuf_module_, &eng.veg_gbuf_module_, &eng.veg_mesh_depth_module_, &eng.veg_mesh_gbuf_module_, &eng.veg_imp_depth_frag_module_,
                               &eng.veg_flat_depth_module_, &eng.veg_flat_gbuf_module_ })
        if (*m) { vkDestroyShaderModule(eng.device_, *m, nullptr); *m = VK_NULL_HANDLE; }
    if (eng.veg_pool_) vkDestroyDescriptorPool(eng.device_, eng.veg_pool_, nullptr);
    if (eng.veg_set_layout_) vkDestroyDescriptorSetLayout(eng.device_, eng.veg_set_layout_, nullptr);
    eng.veg_pool_ = VK_NULL_HANDLE; eng.veg_set_layout_ = VK_NULL_HANDLE;
    auto kill = [&](VkBuffer& b, VmaAllocation& a) { if (b) vmaDestroyBuffer(eng.allocator_, b, a); b = VK_NULL_HANDLE; };
    for (auto& slot : eng.veg_group_slot_) { kill(slot.buffer, slot.alloc); slot = {}; }
    eng.veg_groups_ready_ = eng.veg_groups_async_ = false;
    eng.veg_boxes_.reset();
    kill(eng.veg_inst_buf_, eng.veg_inst_alloc_);
    eng.veg_changes_.reset();
    kill(eng.veg_vis_buf_, eng.veg_vis_alloc_);
    kill(eng.veg_ind_buf_, eng.veg_ind_alloc_);
    kill(eng.veg_arch_buf_, eng.veg_arch_alloc_);
    eng.destroy_cluster_draw();
    if (eng.veg_mesh_.vertex_buffer) destroy_mesh(eng.allocator_, eng.veg_mesh_);
}

// TLAS: the instances nearest the camera (RT shadows / AO / GI).
void PlantsSys::collect_veg_rt_instances(glm::vec3 eye, uint32_t cap, const vegrt::Slots& previous,
                                            std::vector<uint32_t>& out) {
    out.clear();
    constexpr float R = vegrt::Candidates::radius;
    static thread_local std::vector<std::pair<float, uint32_t>> cand;
    eng.veg_rt_candidates_.collect(eye.x, eye.z, eng.veg_count_, !eng.veg_rt_valid_,
        [&](uint32_t i) -> const auto& { return eng.veg_inst_cpu_[i].pos_scale; }, cand);
    eng.tree_rt_rim_ = 0.0f;
    if (eng.veg_blas_.empty()) return;
    // THE RIM OF THE SET (2026-12-03). The set is picked again every 12 m the camera moves: a tree
    // crossing its rim got or lost its whole shadow in one frame. The rim is where the set ends -
    // the search radius, or the furthest tree kept when there are more than `cap`. Over the last 18 % toward it
    // a tree's shape in the ray scene shrinks to nothing (rt.cpp reads the 6 bits): its shadow
    // dwindles as the camera leaves instead of going at once.
    // Keep the ray budget fixed. Past the near field reserve it for trees
    // whose crowns can resolve from the air. Fade short plants before culling.
    constexpr float bush_limit = 430.f;
    auto short_plant = [&](uint32_t i) {
        const auto& v = eng.veg_inst_cpu_[i];
        const size_t a = size_t(v.rot_arch_phase.y + .5f);
        return a < eng.veg_arch_.size() && eng.veg_arch_[a].height * v.pos_scale.w < 3.5f;
    };
    cand.erase(std::remove_if(cand.begin(), cand.end(), [&](const auto& c) {
        return c.first > bush_limit*bush_limit && short_plant(c.second);
    }), cand.end());
    float rim2 = R * R;
    if (cand.size() > cap) {
        std::nth_element(cand.begin(), cand.begin() + cap, cand.end());
        cand.resize(cap);
        rim2 = 0.0f;
        for (const auto& c : cand) rim2 = std::max(rim2, c.first);
    }
    const float rim = std::sqrt(rim2);
    if (!cand.empty()) eng.tree_rt_rim_ = rim;
    // A LEVEL WITH A MEMORY: the shape a ray meets only changes once the tree's detail is 15 % past
    // the border (veg_lod.h detail_bucket_hyst) - picking again at a border flipped it both ways.
    // Encode the RT shape level in the top 2 bits. It follows the LOD the
    // rasteriser picks (same pixel-radius thresholds as veg_cull.comp):
    // with a finer shape in the TLAS than on screen, the extra leaf clumps
    // of the fine model shadowed the coarse crown in black patches.
    const float ppr = float(eng.swapchain_extent_.height) / (2.0f * std::tan(glm::radians(80.0f) * 0.5f)) *
                      std::max(0.25f, eng.rt_.veg_lod_bias) * veg_lod_res_scale();
    for (const auto& c : cand) {
        const auto& v = eng.veg_inst_cpu_[c.second];
        const size_t a = size_t(v.rot_arch_phase.y + 0.5f);
        const float ysq = v.rot_arch_phase.w > 0.0f ? v.rot_arch_phase.w : 1.0f;
        // Exactly veg_cull.comp's measure: 3D distance to the crown centre
        // and the same per-instance dither, so the shadow shape is the
        // bucket that is drawn (horizontal distance picked a finer one
        // looking down from hills, the missing dither one off at edges).
        const float hh = a < eng.veg_arch_.size() ? eng.veg_arch_[a].height * 0.5f : 0.0f;
        const float r = (a < eng.veg_arch_.size() ? eng.veg_arch_[a].radius : 1.0f) * v.pos_scale.w * std::max(ysq, 1.0f) + 0.6f;
        const glm::vec3 cc = glm::vec3(v.pos_scale) + glm::vec3(0.0f, hh * v.pos_scale.w * ysq, 0.0f);
        const float px = veglod::screen_px(r, glm::distance(cc, eye), ppr, v.rot_arch_phase.z);
        uint32_t lvl = px > 85.0f ? 0u : px > 40.0f ? 1u : px > 16.0f ? 2u : 3u;
        if (a < eng.veg_arch_.size() && eng.veg_arch_[a].species <= 2) {     // trees / bushes: same detail curve as veg_cull.comp
            const float full = size_t(a) * kVegDrawLods < eng.veg_cmd_template_.size() ? float(eng.veg_cmd_template_[size_t(a) * kVegDrawLods].indexCount) / 3.0f : 1.0f;
            const float detail = veglod::tree_detail(px, eng.veg_arch_[a].species == 2, veg_tri_budget(), full);      // (veg_cull.comp's curve and triangle budget)
            const int was = previous.previous_level(c.second, vegrt::identity(v));
            lvl = uint32_t(veglod::detail_bucket_hyst(detail, was));
            // Leave visible geometry untouched. A distant crown gets a coarser
            // ray proxy only when both its distance and projected size allow it.
            if (eng.veg_rt_pick_canopy_) {
                const float d=glm::distance(cc,eye)-r;
                lvl = render::canopy_level(lvl, was, d, px, eng.veg_rt_pick_medium_ && eng.veg_arch_[a].species < 2);
            }
            if (veglod::hook_force_lod() >= 0) lvl = uint32_t(std::min(veglod::hook_force_lod(), 3));
        }
        // (bits 24 .. 29: how far the shape has shrunk toward the rim, 0 whole .. 63 gone)
        const float limit = short_plant(c.second) ? std::min(bush_limit,rim) : rim;
        const uint32_t shrink = veglod::hook_no_fade() ? 0u : uint32_t(std::clamp(veglod::smoothstep(0.81f * limit, limit, std::sqrt(c.first)) * 63.0f, 0.0f, 63.0f));
        if (shrink >= 62u) continue;
        out.push_back(c.second | (shrink << 24) | (lvl << 30));
    }
}


// ---------------------------------------------------------------------
// Hi-Z (max-depth pyramid) for vegetation occlusion culling. Built at the
// start of each frame from the previous world depth while it is still
// shader-readable. The first depth attachment transition retires this read.
// ---------------------------------------------------------------------
void PlantsSys::create_veg_hiz() {
    if (!eng.depth_image_ || !eng.depth_view_) return;
    eng.veg_hiz_w_ = std::max(1u, (eng.render_extent_.width + 1) / 2);
    eng.veg_hiz_h_ = std::max(1u, (eng.render_extent_.height + 1) / 2);
    eng.veg_hiz_mips_ = 1;
    for (uint32_t m = std::max(eng.veg_hiz_w_, eng.veg_hiz_h_); m > 1; m >>= 1) ++eng.veg_hiz_mips_;
    eng.veg_hiz_mips_ = std::min(eng.veg_hiz_mips_, uint32_t(kVegHizMaxMips));
    eng.veg_hiz_src_view_ = eng.depth_view_;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R32_SFLOAT;
    ici.extent = { eng.veg_hiz_w_, eng.veg_hiz_h_, 1 };
    ici.mipLevels = eng.veg_hiz_mips_; ici.arrayLayers = 2;      // (layer 1: this frame's terrain - build_terrain_hiz)
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vk_check(vmaCreateImage(eng.allocator_, &ici, &aci, &eng.veg_hiz_image_, &eng.veg_hiz_alloc_, nullptr), "hiz image");
    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = eng.veg_hiz_image_;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R32_SFLOAT;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, eng.veg_hiz_mips_, 0, 1 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.veg_hiz_view_), "hiz view");
    for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 0, 1 };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.veg_hiz_mip_views_[m]), "hiz mip view");
        vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 1, 1 };
        vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.veg_hiz_t_mip_views_[m]), "hiz terrain mip view");
    }
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, eng.veg_hiz_mips_, 0, 2 };
    vk_check(vkCreateImageView(eng.device_, &vci, nullptr, &eng.veg_hiz_arr_view_), "hiz array view");
    if (!eng.veg_hiz_sampler_) {
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = VK_LOD_CLAMP_NONE;
        vk_check(vkCreateSampler(eng.device_, &si, nullptr, &eng.veg_hiz_sampler_), "hiz sampler");
    }
    vkinit::one_time_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_, [&](VkCommandBuffer cb) {
        VkImageMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.image = eng.veg_hiz_image_;
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, eng.veg_hiz_mips_, 0, 2 };
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1; dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cb, &dep);
    });

    // Build pipeline (once) + per-mip descriptor sets.
    if (!eng.veg_hiz_pipeline_) {
        VkDescriptorSetLayoutBinding hb[4]{};
        hb[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        hb[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        hb[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo lci{};
        lci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        hb[3] = { 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        lci.bindingCount = 4; lci.pBindings = hb;
        vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &eng.veg_hiz_set_layout_), "hiz set layout");
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1; plci.pSetLayouts = &eng.veg_hiz_set_layout_;
        plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pr;
        vk_check(vkCreatePipelineLayout(eng.device_, &plci, nullptr, &eng.veg_hiz_layout_), "hiz layout");
        eng.veg_hiz_module_ = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/hiz_build.comp.spv");
        VkComputePipelineCreateInfo cci{};
        cci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cci.stage.module = eng.veg_hiz_module_;
        cci.stage.pName = "main";
        cci.layout = eng.veg_hiz_layout_;
        vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &eng.veg_hiz_pipeline_), "hiz pipeline");
    }
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, uint32_t(2 * kVegHizMaxMips) },
                                   { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, uint32_t(6 * kVegHizMaxMips) } };     // (two layers)
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 2 * kVegHizMaxMips; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &eng.veg_hiz_pool_), "hiz pool");
    for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = eng.veg_hiz_pool_; dai.descriptorSetCount = 1; dai.pSetLayouts = &eng.veg_hiz_set_layout_;
        vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.veg_hiz_sets_[m]), "hiz set");
        VkDescriptorImageInfo di0{ eng.depth_copy_sampler_, eng.depth_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo di1{ VK_NULL_HANDLE, eng.veg_hiz_mip_views_[m > 0 ? m - 1 : 0], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo di2{ VK_NULL_HANDLE, eng.veg_hiz_mip_views_[m], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo di3{ VK_NULL_HANDLE, eng.veg_hiz_mip_views_[m + 1 < eng.veg_hiz_mips_ ? m + 1 : m], VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w[4]{};
        for (int k = 0; k < 4; ++k) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = eng.veg_hiz_sets_[m]; w[k].dstBinding = uint32_t(k); w[k].descriptorCount = 1;
        }
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[0].pImageInfo = &di0;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[1].pImageInfo = &di1;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[2].pImageInfo = &di2;
        w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[3].pImageInfo = &di3;
        vkUpdateDescriptorSets(eng.device_, 4, w, 0, nullptr);
    }
    // Layer 1's sets: the patch depth goes into binding 0 when it is there (build_terrain_hiz).
    for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
        VkDescriptorSetAllocateInfo dai{};
        dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dai.descriptorPool = eng.veg_hiz_pool_; dai.descriptorSetCount = 1; dai.pSetLayouts = &eng.veg_hiz_set_layout_;
        vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &eng.veg_hiz_t_sets_[m]), "hiz terrain set");
        VkDescriptorImageInfo di0{ eng.depth_copy_sampler_, eng.depth_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo di1{ VK_NULL_HANDLE, eng.veg_hiz_t_mip_views_[m > 0 ? m - 1 : 0], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo di2{ VK_NULL_HANDLE, eng.veg_hiz_t_mip_views_[m], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo di3{ VK_NULL_HANDLE, eng.veg_hiz_t_mip_views_[m + 1 < eng.veg_hiz_mips_ ? m + 1 : m], VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w[4]{};
        for (int k = 0; k < 4; ++k) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = eng.veg_hiz_t_sets_[m]; w[k].dstBinding = uint32_t(k); w[k].descriptorCount = 1;
        }
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[0].pImageInfo = &di0;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[1].pImageInfo = &di1;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[2].pImageInfo = &di2;
        w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;          w[3].pImageInfo = &di3;
        vkUpdateDescriptorSets(eng.device_, 4, w, 0, nullptr);
    }
    eng.veg_hiz_t_src_ = VK_NULL_HANDLE;
    eng.veg_hiz_terrain_ok_ = false;
    eng.veg_hiz_ready_ = false;
}

void PlantsSys::write_veg_hiz_binding() {
    if (!eng.veg_set_ || !eng.veg_hiz_view_) return;
    VkDescriptorImageInfo di{ eng.veg_hiz_sampler_, eng.veg_hiz_arr_view_, VK_IMAGE_LAYOUT_GENERAL };
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = eng.veg_set_; w.dstBinding = 4; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &di;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
    eng.write_cluster_hiz_binding();
    write_plant_hiz_binding();
    eng.sys<GroundSys>().write_patch_hiz_binding();
}

void PlantsSys::destroy_veg_hiz() {
    for (auto& v : eng.veg_hiz_mip_views_) if (v) { vkDestroyImageView(eng.device_, v, nullptr); v = VK_NULL_HANDLE; }
    for (auto& v : eng.veg_hiz_t_mip_views_) if (v) { vkDestroyImageView(eng.device_, v, nullptr); v = VK_NULL_HANDLE; }
    if (eng.veg_hiz_arr_view_) { vkDestroyImageView(eng.device_, eng.veg_hiz_arr_view_, nullptr); eng.veg_hiz_arr_view_ = VK_NULL_HANDLE; }
    eng.veg_hiz_t_src_ = VK_NULL_HANDLE; eng.veg_hiz_terrain_ok_ = false;
    if (eng.veg_hiz_view_) vkDestroyImageView(eng.device_, eng.veg_hiz_view_, nullptr);
    if (eng.veg_hiz_image_) vmaDestroyImage(eng.allocator_, eng.veg_hiz_image_, eng.veg_hiz_alloc_);
    if (eng.veg_hiz_pool_) vkDestroyDescriptorPool(eng.device_, eng.veg_hiz_pool_, nullptr);
    eng.veg_hiz_view_ = VK_NULL_HANDLE; eng.veg_hiz_image_ = VK_NULL_HANDLE; eng.veg_hiz_pool_ = VK_NULL_HANDLE;
    eng.veg_hiz_ready_ = false;
}

void PlantsSys::destroy_veg_hiz_pipeline() {
    if (eng.veg_hiz_pipeline_) vkDestroyPipeline(eng.device_, eng.veg_hiz_pipeline_, nullptr);
    if (eng.veg_hiz_layout_) vkDestroyPipelineLayout(eng.device_, eng.veg_hiz_layout_, nullptr);
    if (eng.veg_hiz_set_layout_) vkDestroyDescriptorSetLayout(eng.device_, eng.veg_hiz_set_layout_, nullptr);
    if (eng.veg_hiz_sampler_) vkDestroySampler(eng.device_, eng.veg_hiz_sampler_, nullptr);
    eng.veg_hiz_pipeline_ = VK_NULL_HANDLE; eng.veg_hiz_layout_ = VK_NULL_HANDLE;
    eng.veg_hiz_set_layout_ = VK_NULL_HANDLE; eng.veg_hiz_sampler_ = VK_NULL_HANDLE;
}

void PlantsSys::build_veg_hiz(VkCommandBuffer cmd, bool previous) {
    if (!eng.depth_image_) return;
    // Rebuild descriptors after resize even when numeric handles were recycled.
    if (eng.veg_hiz_src_view_ != eng.depth_view_ ||
        eng.veg_hiz_w_ != std::max(1u, (eng.render_extent_.width + 1) / 2) ||
        eng.veg_hiz_h_ != std::max(1u, (eng.render_extent_.height + 1) / 2) || !eng.veg_hiz_image_) {
        vkDeviceWaitIdle(eng.device_);
        destroy_veg_hiz();
        create_veg_hiz();
        write_veg_hiz_binding();
    }
    if (!previous || !eng.veg_hiz_pipeline_ || !eng.world_depth_readable_) {
        eng.veg_hiz_ready_ = false;
        return;
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_hiz_pipeline_);
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT |
                       VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);   // previous frame's cull read the pyramid
    uint32_t sw = eng.render_extent_.width, sh = eng.render_extent_.height;
    for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
        uint32_t dw = std::max(1u, eng.veg_hiz_w_ >> m), dh = std::max(1u, eng.veg_hiz_h_ >> m);
        static const bool fuse = !std::getenv("VIBE_HIZ_SINGLE");  // Build one depth level per dispatch.
        const bool pair = fuse && m + 1 < eng.veg_hiz_mips_ && ((dw | dh) & 1u) == 0;
        int32_t info[4] = { m == 0 ? 1 : 0, int32_t(sw), int32_t(sh), int32_t(pair) };
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_hiz_layout_, 0, 1,
                                &eng.veg_hiz_sets_[m], 0, nullptr);
        vkCmdPushConstants(cmd, eng.veg_hiz_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 16, info);
        vkCmdDispatch(cmd, (dw + 7) / 8, (dh + 7) / 8, 1);
        vkCmdPipelineBarrier2(cmd, &dep);
        sw = dw; sh = dh;
        if (pair) { ++m; sw /= 2; sh /= 2; }
    }
    eng.veg_hiz_ready_ = true;
}

// Once a frame, before any cull (frame.cpp): layer 0 of the pyramid from last frame's depth,
// the camera-cut test, and the occlusion mode every cull shader is handed (hiz_test.glsl).
//   VIBE_NO_HIZ=1   no occlusion culling at all;
//   VIBE_HIZ_OLD=1  the test before 2026-11-30 (sphere, four taps, near skips, off on a 25 degree turn).
// With the new test only a teleport (> 8 m) or a turn of more than 60 degrees in a frame is a
// cut: it widens its rect by the motion on screen instead, and this frame's terrain (layer 1,
// build_terrain_hiz) still culls on a cut.
void PlantsSys::occlusion_begin(VkCommandBuffer cmd) {
    static const bool off = std::getenv("VIBE_NO_HIZ") != nullptr;
    static const bool old = std::getenv("VIBE_HIZ_OLD") != nullptr;
    const FrameView& fv = eng.current_frame_view_;
    const glm::vec3 fwd = -glm::vec3(fv.inv_view[2]);
    const bool cut = !eng.prev_view_proj_valid_ || glm::distance(fv.eye_pos, eng.veg_prev_eye_) > 8.0f ||
                     glm::dot(fwd, eng.veg_prev_fwd_) < (old ? 0.9f : 0.5f);
    // A cut invalidates previous depth, but layer 1 still needs the resized pyramid.
    build_veg_hiz(cmd, !off && !cut);
    eng.veg_prev_eye_ = fv.eye_pos;
    eng.veg_prev_fwd_ = fwd;
    eng.veg_cull_prev_vp_ = eng.veg_prev_vp_;          // the view the pyramid's layer 0 was made for
    eng.veg_cull_hiz_on_ = eng.veg_hiz_ready_ && !off && !cut;
    eng.veg_prev_vp_ = fv.vp;                      // next frame's layer 0 = this frame's depth
    eng.veg_hiz_terrain_ok_ = false;
    eng.occl_mode_ = !eng.veg_cull_hiz_on_ ? 0.0f : (old ? 1.0f : 2.0f);
}

// Layer 1 of the pyramid: this frame's patch terrain, drawn before the culls
// (terrain_patches_early). View distance in metres, MAX of each 2 x 2 (hiz_build.comp mode 2).
void PlantsSys::build_terrain_hiz(VkCommandBuffer cmd) {
    static const bool off = std::getenv("VIBE_NO_HIZ") != nullptr || std::getenv("VIBE_HIZ_OLD") != nullptr;
    if (off || !eng.veg_hiz_pipeline_ || !eng.veg_hiz_image_ || !eng.tr_ || !eng.tr_->lr_depth_view) return;
    if (eng.tr_->lr_extent.width != eng.render_extent_.width || eng.tr_->lr_extent.height != eng.render_extent_.height) return;
    if (eng.veg_hiz_t_src_ != eng.tr_->lr_depth_view) {
        // (the patch depth was made anew - a resize, the setting: rare; the sets may be in use)
        vkDeviceWaitIdle(eng.device_);
        VkDescriptorImageInfo di0{ eng.depth_copy_sampler_, eng.tr_->lr_depth_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = eng.veg_hiz_t_sets_[m]; w.dstBinding = 0; w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &di0;
            vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
        }
        eng.veg_hiz_t_src_ = eng.tr_->lr_depth_view;
    }
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT |
                       VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_hiz_pipeline_);
    uint32_t sw = eng.render_extent_.width, sh = eng.render_extent_.height;
    for (uint32_t m = 0; m < eng.veg_hiz_mips_; ++m) {
        uint32_t dw = std::max(1u, eng.veg_hiz_w_ >> m), dh = std::max(1u, eng.veg_hiz_h_ >> m);
        static const bool fuse = !std::getenv("VIBE_HIZ_SINGLE");  // Build one depth level per dispatch.
        const bool pair = fuse && m + 1 < eng.veg_hiz_mips_ && ((dw | dh) & 1u) == 0;
        int32_t info[8] = { m == 0 ? 2 : 0, int32_t(sw), int32_t(sh), int32_t(pair) };
        if (m == 0 && eng.tp_) eng.sys<TunnelsSys>().rect(eng.tp_->rel_proj, eng.current_frame_view_.eye_pos, sw, sh, info + 4);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, eng.veg_hiz_layout_, 0, 1,
                                &eng.veg_hiz_t_sets_[m], 0, nullptr);
        vkCmdPushConstants(cmd, eng.veg_hiz_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(info), info);
        vkCmdDispatch(cmd, (dw + 7) / 8, (dh + 7) / 8, 1);
        vkCmdPipelineBarrier2(cmd, &dep);
        sw = dw; sh = dh;
        if (pair) { ++m; sw /= 2; sh /= 2; }
    }
    eng.veg_hiz_terrain_ok_ = true;
    eng.occl_mode_ = float(int(eng.occl_mode_ + 0.5f) | 4);
}

// Blast damage to the forest. Every tree / bush whose base lies inside the
// blast radius is destroyed: hidden (instance scale 0 in the CPU copy and
// the host-mapped GPU buffer, so culling, impostors and the RT list drop
// it), its trunk collider removed from the Jolt compound, and its trunk
// thrown out as wood splinters - pushed away from the blast, harder the
// closer the tree was, some burning / smoking. The foliage simply goes up
// in the explosion (no green debris). Rocks are left alone.
void PlantsSys::blast_vegetation(glm::vec3 pos, float radius) {
    if (eng.veg_inst_cpu_.empty() || radius <= 0.5f) return;
    auto& R = eng.spacejet_->rng_state;
    std::vector<glm::vec2> trunks;
    int n_trees = 0;
    static uint32_t next_id = 0x40000000u;
    for (size_t i = 0; i < eng.veg_inst_cpu_.size(); ++i) {
        VegInstance& v = eng.veg_inst_cpu_[i];
        const float s = v.pos_scale.w;
        if (s <= 0.0f) continue;
        const glm::vec3 p(v.pos_scale);
        const float dx = p.x - pos.x, dz = p.z - pos.z;
        const float d2 = dx * dx + dz * dz;
        const int a = int(v.rot_arch_phase.y + 0.5f);
        if (a < 0 || size_t(a) >= eng.veg_arch_.size()) continue;
        const int sp = eng.veg_arch_[size_t(a)].species;
        if (sp == 3) continue;                                    // rocks survive
        const float r_eff = radius * (sp == 2 ? 1.15f : 1.0f);   // bushes go a bit further out
        if (d2 > r_eff * r_eff || std::abs(p.y - pos.y) > 25.0f) continue;

        v.pos_scale.w = 0.0f;
        eng.touch_veg_instance(uint32_t(i));
        trunks.push_back(glm::vec2(p.x, p.z));
        ++n_trees;

        // Splinters: the trunk breaks into pieces along its height.
        const float d = std::sqrt(d2);
        const float h = eng.veg_arch_[size_t(a)].height * s * (v.rot_arch_phase.w > 0.0f ? v.rot_arch_phase.w : 1.0f);
        const float closeness = 1.0f - glm::clamp(d / r_eff, 0.0f, 1.0f);
        glm::vec3 away = glm::vec3(dx, 0.0f, dz);
        away = glm::length(away) > 0.1f ? glm::normalize(away) : glm::vec3(1, 0, 0);
        const int pieces = sp == 2 ? 2 : 4 + int(xorshift32(R) % 4u);
        for (int k = 0; k < pieces; ++k) {
            JetDebris w{};
            w.chunk = -1;
            w.pos = w.prev_pos = p + glm::vec3(0.0f, h * frand_range(R, 0.05f, 0.55f), 0.0f);
            glm::vec3 dir = glm::normalize(away + glm::vec3(frand_range(R, -0.5f, 0.5f),
                                                            frand_range(R, 0.4f, 1.1f),
                                                            frand_range(R, -0.5f, 0.5f)));
            w.vel = dir * frand_range(R, 12.0f, 38.0f) * (0.45f + closeness);
            glm::vec3 ax(frand_range(R, -1, 1), frand_range(R, -1, 1), frand_range(R, -1, 1));
            w.spin_axis = glm::normalize(ax + glm::vec3(1e-3f));
            w.spin_rate = frand_range(R, 3.0f, 10.0f);
            w.rot = w.prev_rot = glm::mat3(glm::rotate(glm::mat4(1.0f), frand_range(R, 0.0f, 6.28f), w.spin_axis));
            const float girth = (sp == 2 ? 0.10f : 0.18f) * std::max(s, 0.5f);
            w.scale = 1.0f;
            w.dims = glm::vec3(girth * frand_range(R, 0.6f, 1.2f), girth * frand_range(R, 0.5f, 1.0f),
                               (sp == 2 ? 0.5f : 1.0f) * frand_range(R, 0.7f, 2.6f));
            w.color = glm::vec3(0.30f, 0.21f, 0.13f) * frand_range(R, 0.6f, 1.1f);   // raw / charred wood
            w.vt = frand_range(R, 30.0f, 55.0f);
            w.burning = (xorshift32(R) % 4u) == 0u;
            w.id = next_id++;
            eng.jet_debris_.push_back(std::move(w));
        }
    }
    if (n_trees == 0) return;
    if (eng.jet_debris_.size() > 400) eng.jet_debris_.erase(eng.jet_debris_.begin(), eng.jet_debris_.begin() + (eng.jet_debris_.size() - 400));
    size_t cols = !eng.physics_ ? 0 : eng.physics_->remove_compound_boxes_at(trunks.data(), trunks.size(), 0.8f) +
                                  eng.physics_->static_remove_at(PhysicsWorld::kStaticVegetation, trunks.data(), trunks.size(), 0.8f);      // (the static world by cell: physics_world.h)
    eng.veg_rt_valid_ = false;          // re-pick the RT tree set (destroyed ones drop out)
    log::infof("[veg] blast at (%.0f, %.0f, %.0f) r %.0f m: %d trees/bushes destroyed, %zu colliders removed",
               pos.x, pos.y, pos.z, radius, n_trees, cols);
}


// A RING OF BARE SOIL ROUND EVERY TREE'S FOOT (2026-12-12, roots round 2): the home tile's lawn mask
// (2 m a texel) is taken down within VegArchetype::foot x scale of each tree, softly out to 1.2 m
// beyond - so the blades and the turf's green leave the roots free, and the ground there is drawn
// as bare earth (clods, litter: terrain_rm_main_ground.glsl), the collar the roots lie in. Never
// raises a texel (min), so it may run twice. The streamed woods: veg_stream.cpp wv_nf_poll does the
// same in the near-field bake's alpha.
void PlantsSys::veg_cut_grass_rings() {
    if (eng.veg_inst_cpu_.empty() || eng.veg_arch_.empty()) return;
    static const bool off = std::getenv("VIBE_NO_ROOT_RINGS") != nullptr;      // VIBE_NO_ROOT_RINGS=1: no bare ring round the trees' feet (grass grows to the trunk, as before 2026-12-12)
    if (off) return;
    const size_t n = std::min<size_t>(eng.veg_inst_cpu_.size(), eng.veg_world_first_ == UINT32_MAX ? eng.veg_inst_cpu_.size() : eng.veg_world_first_);
    // One rule, two pictures: the lawn's mask (2 m a texel; the turf and the lawn's green) and the long
    // grass tufts' rules picture (scatter.h tuft_rules - its .r is "may grow, how dense": kept at 6/255 in
    // the ring, so the litter and needles of the forest floor still lie there, the tufts are gone).
    auto stamp = [&](uint8_t* px, int dim, int stride, float ext, uint8_t floor_v) {
        const float cell = 2.0f * ext / float(dim);
        size_t rings = 0;
        for (size_t i = 0; i < n; ++i) {
            const VegInstance& v = eng.veg_inst_cpu_[i];
            if (v.rot_arch_phase.z < -0.5f || v.pos_scale.w <= 0.0f) continue;                  // (garden plants: their pots)
            const size_t a = size_t(veglod::decode_arch(v.rot_arch_phase.y));
            if (a >= eng.veg_arch_.size() || eng.veg_arch_[a].foot <= 0.0f) continue;
            const float r = eng.veg_arch_[a].foot * v.pos_scale.w, outer = r + 1.2f;
            const int x0 = std::max(0, int((v.pos_scale.x - outer + ext) / cell)), x1 = std::min(dim - 1, int((v.pos_scale.x + outer + ext) / cell));
            const int z0 = std::max(0, int((v.pos_scale.z - outer + ext) / cell)), z1 = std::min(dim - 1, int((v.pos_scale.z + outer + ext) / cell));
            for (int mz = z0; mz <= z1; ++mz)
                for (int mx = x0; mx <= x1; ++mx) {
                    const float wx = (float(mx) + 0.5f) * cell - ext, wz = (float(mz) + 0.5f) * cell - ext;
                    const float d = std::hypot(wx - v.pos_scale.x, wz - v.pos_scale.z);
                    const float t = std::clamp((d - 0.45f * r) / (outer - 0.45f * r), 0.0f, 1.0f);
                    uint8_t& g = px[(size_t(mz) * size_t(dim) + size_t(mx)) * size_t(stride)];
                    if (g > floor_v) g = std::max(floor_v, std::min(g, uint8_t(255.0f * t * t * (3.0f - 2.0f * t) + 0.5f)));
                }
            ++rings;
        }
        return rings;
    };
    if (!eng.grass_mask_data_.empty())
        log::infof("[roots] bare rings round %zu trees in the lawn mask", stamp(eng.grass_mask_data_.data(), kGrassMaskDim, 2, 1024.0f, 0));
    if (!eng.scatter_.tuft_rules.empty() && eng.scatter_.tuft_cap_ext > 0.0f) {
        log::infof("[roots] bare rings round %zu trees in the tufts' rules picture",
                   stamp(eng.scatter_.tuft_rules.data(), ScatterSet::kTuftCapN, 4, eng.scatter_.tuft_cap_ext, 6));
        ++eng.scatter_.tuft_cap_gen;
    }
}

} // namespace vibe
