// Rebuild or refit the frame's ray-tracing scene. Resource setup, terrain
// refits and static brush baking live in rt_setup.cpp.
#include "engine/garden.h"
#include "engine/hit_geometry.h"
#include "engine/facade_glass.h"
#include "engine/vk_engine/systems/live_screens.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/veg_lod.h"
#include "engine/forest_groves.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/veg_rt_slots.h"
#include "engine/vk_engine/state/veg_blas_bank.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/air_defence.h"
#include "engine/vk_engine/systems/strongbox.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/systems/gun_rt.h"
#include "engine/vk_engine/state/branch_shadows.h"
#include "engine/vk_engine/render/partitioned_scene.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine/render/tlas_parts.h"
#include "engine/cpu_prof.h"
#include "engine/jobs.h"
#include "engine/thread_prio.h"
#include "engine/terrain.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/fn_part.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace vibe {
namespace {
using uint = std::uint32_t;
#include "../../../../shaders/ray_tags.glsl"
static_assert(kLeafRayTag > kBodyRayTag);

// Vulkan expects three transform rows. The custom index looks up the
// dynamic material, while the shader record offset carries the ray tag.
VkAccelerationStructureInstanceKHR instance(const glm::mat4& m, VkDeviceAddress blas,
                                             uint32_t material, uint32_t mask, uint32_t tag) {
    VkAccelerationStructureInstanceKHR result{};
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 4; ++col)
            result.transform.matrix[row][col] = m[col][row];
    result.instanceCustomIndex = material;
    result.mask = mask;
    result.instanceShaderBindingTableRecordOffset = tag;
    result.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
    result.accelerationStructureReference = blas;
    return result;
}
} // namespace
// The traced trees and rocks, each in a slot it keeps (engine/veg_rt_slots.h); veg_rt_list_ is its list.
static vegrt::Slots g_veg_rt_slots;
static uint32_t g_veg_rt_picks = 0, g_veg_rt_picks_same = 0, g_veg_rt_moved = 0;      // (VIBE_LOG_TLAS: picks, picks that changed no slot, trees that came or left)

void VulkanEngine::rebuild_tlas(VkCommandBuffer cmd) {
    if (!rt_initialized_) return;
    thread_prio::Watch off_cpu("tlas");
    // The soldiers near the camera: skinned and rebuilt every frame (body_rt.cpp).
    { CPU_SCOPE("+tlas-body"); record_body_rt(cmd); }
    sys<PlantsSys>().build_veg_blas();      // (the winter branches' structures come and go with the season: vegetation.cpp)

    // Skip the entire build when nothing in the dynamic set moved since
    // last frame. Static brushes are baked + memcpyed once per change;
    // dynamic instances are the only thing the per-frame TLAS rebuild
    // exists to track. Hash the (translation, projectile pose) state and
    // compare. On a static scene (no dyn motion, no projectiles) this
    // skips the AS-build + scratch + cross-queue semaphore signal path
    // entirely — frees the compute queue most frames.
    auto mix64 = [](uint64_t h, uint64_t v) {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    };
    auto hash_f = [](float f) {
        uint32_t u; std::memcpy(&u, &f, 4); return uint64_t(u);
    };
    uint64_t sig = 0xcbf29ce484222325ULL;
    sig = mix64(sig, dyn_props_.size());
    if (branch_shadow::enabled) {
        const auto eye = player_.eye_position();
        sig = mix64(sig, hash_f(rt_.grass_wind));
        sig = mix64(sig, hash_f(eye.x));
        sig = mix64(sig, hash_f(eye.y));
        sig = mix64(sig, hash_f(eye.z));
        if (branch_shadow::moving) sig = mix64(sig, hash_f(anim_time_));
    }
    sig = mix64(sig, gpu_async_as_done());      // (a mesh part left out while its BLAS was being built comes in when it is: mesh.h)
    sig = mix64(sig, body_rt_list_.size());
    if (!body_rt_list_.empty()) sig = mix64(sig, frame_number_);      // a pose is new every frame
    sig = mix64(sig, projectiles_.size());
    sig = mix64(sig, static_brush_dirty_ ? 1u : 0u);
    // (a site's parts came, went, or the engine entered / left its chart: sites.cpp. Its old
    // parts are only freed some frames after the structure was built without them.)
    sig = mix64(sig, uint64_t(site_gen_) * 2u + (sys<SitesSys>().site_here() ? 1u : 0u));
    sig = mix64(sig, uint64_t(hw_gen_) + 0x9E37u);
    // Which mesh parts there are and which structure each has (2026-12-10): a part given back - a place package
    // out of reach after a travel, a level that went idle - must leave the TLAS before its 12 frames are over
    // and its BLAS is freed. Not every give-back moved a counter above, and then the structure built before
    // kept referring to freed BLAS (the validation layer's pInfos-12281 after a travel). (~20 k parts: ~30 us.)
    {
        CPU_SCOPE("+tlas-parts-sig");
        const auto& parts = sys<PackagesSys>().mesh_parts_now();
        uint64_t ph = parts.size();
        for (const CastleMeshGpu* gp : parts) ph = ph * 0x100000001B3ULL ^ uint64_t(partblas::addr(*gp));      // (the compacted copy's once it took over: state/part_blas.h)
        sig = mix64(sig, ph);
    }
    sig = mix64(sig, sys<PropsSys>().objects_rt_revision());      // (the rocks and object fields near the eye: which, and how far grown in)
    sig = mix64(sig, sys<CarSeatsSys>().jeep_signature());
    sig = mix64(sig, sys<CharterSys>().signature());
    sig = mix64(sig, sys<AirfieldSys>().airfield_jet_signature());      // (the aircraft near the eye, as mesh parts: they move every frame - airfield.cpp)
    sig = mix64(sig, rt_.textures_enabled ? 1u : 0u);
    sig = mix64(sig, rt_.use_merged_static_blas ? 1u : 0u);
    for (size_t i = 0; i < dyn_render_cache_.size(); ++i) {
        const DynRender& dr = dyn_render_cache_[i];
        if (!dr.valid) continue;
        sig = mix64(sig, hash_f(dr.world[3].x));
        sig = mix64(sig, hash_f(dr.world[3].y));
        sig = mix64(sig, hash_f(dr.world[3].z));
        sig = mix64(sig, hash_f(dr.world[0].x));   // rotation hint
        sig = mix64(sig, hash_f(dr.world[2].z));
    }
    for (const auto& p : projectiles_) {
        glm::mat4 w;
        if (!physics_->get_body_world_matrix_h(p.jolt_handle, w)) continue;
        sig = mix64(sig, hash_f(w[3].x));
        sig = mix64(sig, hash_f(w[3].y));
        sig = mix64(sig, hash_f(w[3].z));
    }
    // Nearby vegetation / rocks enter the TLAS: re-pick when the camera has
    // moved 12 m from where the set was last picked (the set changes, the
    // rest is static). Distance, not grid cells: walking back and forth
    // across a cell border re-picked (34k-instance scan + full TLAS build)
    // on every crossing.
    {
        glm::vec3 eye = player_.eye_position();
        const glm::vec3 delta = eye - veg_rt_pick_eye_;
        const float distance2 = glm::dot(delta, delta);
        const float scale = float(swapchain_extent_.height) * std::max(0.25f, rt_.veg_lod_bias) * sys<PlantsSys>().veg_lod_res_scale();
        const bool canopy = rt_.foliage_ray_mode == 3 && vegrt::adaptive_leaves(season_w_[3]);
        static const bool allow_medium = !std::getenv("VIBE_VEG_RT_NO_MEDIUM");
        const bool medium = allow_medium && canopy && rt_.adaptive_lighting;
        // Ignore small dynamic-resolution fluctuations between ordinary picks.
        const bool policy_changed = std::abs(scale - veg_rt_pick_scale_) > .05f * veg_rt_pick_scale_ ||
                                    canopy != veg_rt_pick_canopy_ || medium != veg_rt_pick_medium_;
        if (distance2 > 12.0f * 12.0f || policy_changed || !veg_rt_valid_) {
            veg_rt_pick_eye_ = eye;
            veg_rt_pick_scale_ = scale;
            veg_rt_pick_canopy_ = canopy;
            veg_rt_pick_medium_ = medium;
            CPU_SCOPE("+tlas-vegpick");
            // EVERY TREE KEEPS ITS SLOT (2026-12-10, engine/veg_rt_slots.h): the pick used to replace the whole list
            // and force a full build - also when a wood cell far away changed and the set was the same. Now only
            // the trees that came or left change a slot, and those make the build a full one (ref_hash below: a
            // refit would stretch the old tree of boxes over a tree somewhere else).
            static const bool old_pick = std::getenv("VIBE_VEG_RT_OLD_PICK") != nullptr;      // VIBE_VEG_RT_OLD_PICK=1: every pick of the traced trees is a new list and a full build, as before 2026-12-10 (to compare)
            static std::vector<uint32_t> want;
            sys<PlantsSys>().collect_veg_rt_instances(eye, 7000, g_veg_rt_slots, want);
            veg_rt_valid_ = true;
            if (old_pick) { g_veg_rt_slots.clear(); prev_tlas_n_ = UINT32_MAX; }
            const auto ch = g_veg_rt_slots.merge(want, [&](uint32_t i) {
                return vegrt::identity(veg_inst_cpu_[i]);
            }, 7000u, veg_count_, old_pick ? 62u : vegrt::kEnterShrink);
            // A distant stream event can leave every record intact. Camera motion
            // still refreshes the per-instance far masks even with an identical list.
            const bool changed = old_pick || ch.entered || ch.left || ch.reshaped || veg_rt_list_ != g_veg_rt_slots.list;
            if (changed) veg_rt_list_ = g_veg_rt_slots.list;
            if (changed || distance2 > 0.0f || policy_changed) ++veg_rt_revision_;
            ++g_veg_rt_picks;
            if (ch.entered + ch.left == 0) ++g_veg_rt_picks_same;
            g_veg_rt_moved += ch.entered + ch.left;
        }
        sig = mix64(sig, uint64_t(veg_rt_revision_) * 73856093ull);
    }
    for (const auto& v : aa_) { sig = mix64(sig, hash_f(v.turret_yaw)); sig = mix64(sig, hash_f(v.gun_pitch)); sig = mix64(sig, uint64_t(v.rails) + 1u); }
    sig = mix64(sig, sys<DoorsSys>().wdoor_signature());      // (the world's doors near the eye: which, and how far open - doors.cpp)
    sig = mix64(sig, sys<StrongboxSys>().strongbox_signature());
    for (const auto& d : doors_) sig = mix64(sig, hash_f(d.angle));   // swinging doors move BLAS instances
    if (rocket_.stage != 0) { sig = mix64(sig, hash_f(float(rocket_.pos.y))); sig = mix64(sig, hash_f(float(rocket_.pos.x))); sig = mix64(sig, uint64_t(rocket_.stage)); }
    const int season_sig = vegrt::season_key(season_w_[0], season_w_[2], season_w_[3]);
    sig = mix64(sig, uint64_t(season_sig));
    sig = mix64(sig, vegbank::signature());      // (the winter branches came, became traceable or were given back)
    if (tlas_first_build_done_ && sig == prev_dyn_signature_) {
        return;   // tlas_ contents still valid — skip build + signal
    }
    prev_dyn_signature_ = sig;
    tlas_first_build_done_ = true;

    // Inter-submission AS-build hazard fence. Two TLAS builds across
    // consecutive frames write to the same `tlas_` buffer; submission order
    // on a single queue does NOT imply memory ordering for AS builds. Without
    // this barrier, the sync validator reports WAW hazards and NVIDIA can
    // (and does, ~40% of autodemo runs) eventually surface this as
    // VK_ERROR_DEVICE_LOST. The barrier waits for any prior AS-build write to
    // drain before the next AS-build starts, scoped to the AS-build stage so
    // it doesn't penalize anything else.
    {
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask  = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        mb.dstStageMask  = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        mb.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |
                           VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    const bool tex_on = rt_.textures_enabled;
    // Detect a flipped use_merged_static_blas toggle: the cached static
    // instances were emitted under the OLD value, so re-bake to match.
    const bool merged_active = !static_brush_instances_.empty() &&
        static_brush_instances_.front().instanceCustomIndex == tlas::kMergedBrushIndex;
    const bool merged_wanted = rt_.use_merged_static_blas &&
                               merged_static_blas_device_address_ != 0 &&
                               !world_.brushes.empty();
    const bool terrain_in_tlas_now = tlas_includes_terrain_blas();
    if (static_brush_dirty_ || static_brush_tex_on_ != tex_on ||
        merged_active != merged_wanted ||
        terrain_in_tlas_baked_ != terrain_in_tlas_now) {
        CPU_SCOPE("+tlas-bake");
        bake_static_brushes();
        // Force a full TLAS rebuild (not UPDATE) on the next frame because
        // the instance count just changed.
        prev_tlas_n_ = UINT32_MAX;
        static_brush_uploaded_ = false;
    }

    const uint32_t inst_slot = uint32_t(frame_number_ % kFrameOverlap);
    // Grove compaction reads and moves whole ranges. Keep those reads off
    // the write-combined upload allocation on devices without PTLAS.
    const bool stage_groups=forest_omm::grove_address && !ptlas::active();
    static std::vector<VkAccelerationStructureInstanceKHR> grouped;
    if (stage_groups) grouped.resize(tlas_max_instances_);
    auto* dst = ptlas::active() ? ptlas::scene.list.data() :
                stage_groups ? grouped.data() : static_cast<VkAccelerationStructureInstanceKHR*>(instances_mapped_[inst_slot]);
    // Materials / prev transforms are read by the in-flight frame's
    // shaders, so they go through the frame upload ring (static block only
    // when it changed, dynamic block every build) - see frame_upload.cpp.
    tlas_dyn_mats_.clear();
    tlas_dyn_prevs_.clear();
    static hitgeo::Table hits;           // (what a mirror's rays read of a hit - written along with the instances)
    static std::vector<glm::uvec4> hit_rows;
    hits.clear();

    // Materials/prev_transforms layout:
    //   slots [0..M-1]   per-brush data for the castle (always populated)
    //   slot M           terrain (only if terrain BLAS exists)
    //   slots [M+T..]    dynamic instances (write_instance fills these)
    const uint32_t M = static_cast<uint32_t>(world_.brushes.size());
    const uint32_t T = tlas_includes_terrain_blas() ? 1u : 0u;
    const uint32_t static_mats = M + T;
    // Static brush materials + worlds change rarely (texture toggle,
    // merged-vs-per-brush swap, brush count change). Gate the ~200 KB
    // upload on the dirty flag.
    if (!static_brush_uploaded_) {
        if (static_mats > 0) {
            upload(materials_buffer_, 0, static_brush_materials_.data(),
                   sizeof(glm::vec4) * 3 * static_mats, materials_mapped_);
            upload(prev_transforms_buffer_, 0, static_brush_worlds_.data(),
                   sizeof(glm::mat4) * static_mats, prev_transforms_mapped_);
        }
        static_brush_uploaded_ = true;
    }
    // TLAS instance block: 1 entry (merged) or M entries (legacy) +
    // optionally 1 terrain entry. memcpy the prebuilt instances directly.
    const uint32_t static_n = static_cast<uint32_t>(
        std::min<size_t>(static_brush_instances_.size(), tlas_max_instances_));
    if (static_n > 0) {
        std::memcpy(dst, static_brush_instances_.data(),
                    sizeof(VkAccelerationStructureInstanceKHR) * static_n);
    }
    uint32_t n = static_n;
    // WHICH STRUCTURE IN WHICH SLOT (2026-12-10): a refit (UPDATE) keeps the tree of the last full build and only
    // refreshes its boxes, so it is only good while every slot holds the same BLAS as then. Every structure
    // reference written below goes into this hash; a refit needs it unchanged (can_update, at the end).
    // Without it, a TLAS full to its cap had the same instance COUNT every frame, so it was refitted 29 frames
    // in 30 while the picked mesh parts came in another order (nth_element by size over distance, with cars
    // and the aircraft moving): each slot's box swung across the world, and the lighting passes went from
    // 1-2 ms to 9-12 ms each (the shopping centre's food court).
    uint64_t ref_hash = 0xcbf29ce484222325ULL;
    for (uint32_t i = 0; i < static_n; ++i) ref_hash = ref_hash * 0x100000001B3ULL ^ uint64_t(static_brush_instances_[i].accelerationStructureReference);
    // Dynamic customIndex starts past the static-mat block (brushes+terrain).
    uint32_t mat_idx = static_mats;

    auto write_instance = [&](const glm::mat4& m, const glm::mat4& prev_m,
                              const glm::vec4& color,
                              const glm::vec3& emissive, bool full_emissive,
                              VkDeviceAddress blas_ref,
                              const glm::vec4& tex_params,
                              uint32_t mask = 0x3F, uint32_t sbt_off = 0) {      // (no 0x40 by default: what is written through here moves - the mesh parts pass their own)
        if (n >= tlas_max_instances_) return;
        dst[n] = instance(m, blas_ref, mat_idx, mask, sbt_off);

        // (a person's traced copy - sbt_off 1 - is built into another frame slot's structure every frame (body_rt.cpp:
        //  body_rt_[frame % kFrameOverlap]): its address alternates, and hashed as it is the references "changed" every
        //  frame - with one body near, the whole TLAS was BUILT every frame instead of refitted 29 in 30. A refit may
        //  point an instance at another structure; the slot counts as the same.)
        ref_hash = ref_hash * 0x100000001B3ULL ^ (sbt_off == kBodyRayTag ? 0xB0D1ULL : uint64_t(blas_ref));
        tlas_dyn_mats_.push_back(glm::vec4(glm::vec3(color), full_emissive ? 1.0f : 0.0f));
        tlas_dyn_mats_.push_back(glm::vec4(emissive, 0.0f));
        tlas_dyn_mats_.push_back(tex_params);
        tlas_dyn_prevs_.push_back(prev_m);
        ++n;
        ++mat_idx;
    };

    constexpr glm::vec4 kNoTex(-1.0f, -1.0f, 1.0f, 0.0f);

    // Far TLAS masking, the mild form. The masks by ray type:
    //   0x01 sun shadow / AO for non-terrain receivers (and the terrain BLAS)
    //   0x02 the terrain's sun shadow / AO (no terrain BLAS)
    //   0x04 deferred GI bounce (deferred_lighting.frag) - static geometry only
    //   0x08 deferred reflections (deferred_lighting.frag; they used 0x01 before)
    //   0x10 the raymarched terrain's GI bounce and the water's reflection
    //        (terrain_raymarch.frag closest_hit_material_no_terrain; they used 0x02 before)
    //   0x80 castle masonry (wall relief); the sky probe uses 0xF2 (no terrain)
    //   0x40 (2026-12-01) what stands still: the ground's cached sun visibility (ground_sun.cpp) traces
    //        its rays against it - brushes, trees and rocks, mesh parts that do not move. Taken off
    //        everything that moves (props, doors, the rocket, the aa vehicles, cars, aircraft, the bus,
    //        people, bullets): with that cache on (opt-in, VIBE_GROUND_SUN_CACHE=1) their shadows on far
    //        ground come from the contact shadow. No other ray asks for 0x40 alone; the sky probe (0xF2)
    //        sees the same instances as before (what lost 0x40 keeps 0x02, bullets keep 0x20).
    // An instance beyond kFarMaskD from the eye whose box diagonal is under kFarMaskDiag loses
    // the GI / reflection bits (0x04 | 0x08 | 0x10) and keeps its shadow bits: Vibe's far sun
    // shadows are rays, so it still casts; only bounce light and reflections stop seeing it.
    // ON (2026-11-30, the owner: "make sure it's all active"; measured at the service station,
    // ~2100 of ~6000 instances masked, the lighting pass was within run-to-run noise - fewer
    // instances for the bounce and reflection rays to walk). VIBE_NO_RT_FAR_MASK=1: off.
    static const bool kFarMaskOn = std::getenv("VIBE_NO_RT_FAR_MASK") == nullptr;
    using tlas::kFarMaskD;
    using tlas::kFarMaskDiag;
    using tlas::kRtMaskGiRefl;
    const glm::vec3 mask_eye = player_.eye_position();
    const tlas::FarMask far_mask{mask_eye, kFarMaskOn};
    uint32_t n_far_masked = 0;

    // Vegetation / rocks near the camera (per-archetype LOD1 BLAS) - the
    // first dynamic block, so their material slots [static_mats,
    // static_mats + veg) are stable. The ~7000 instances only change when
    // the set is re-picked (12 m camera cell, blasts) or textures toggle:
    // their TLAS records are cached and their materials uploaded once per
    // change instead of every build (~0.8 MB of upload + 7000 matrix builds).
    vibe::fn_part([&] {
    {
        // (the seasons change the leaves' colour in reflections and bounce light, and in
        // winter the leaf trees are bare: re-made when the season state moves a step)
        // Exactly .5 and just above it share a colour bucket but different geometry.
        const bool bare = vegrt::bare(season_w_[3]);
        // (THE BUDGET: the mesh parts - buildings, the airfield, the rock formations, the aircraft near
        //  the eye - are kept room for before the trees and rocks take theirs: up to half the structure,
        //  then 1024 for crates, projectiles and the rest. 2026-11-27: before, the trees took all but
        //  1024 and most mesh parts were left out. Read again when the parts' count moves by 64.)
        static uint32_t mesh_reserve = 0;
        {
            const uint32_t want = std::min<uint32_t>(uint32_t(sys<PackagesSys>().mesh_parts_now().size()), tlas_max_instances_ / 2u);
            if (want > mesh_reserve + 64u || want + 64u < mesh_reserve) mesh_reserve = want;
        }
        static uint32_t veg_cap_used = 0;
        static uint32_t veg_far_masked_n = 0;      // (the cached trees and rocks taken out of the GI / reflection masks)
        const uint32_t veg_cap_now = tlas_max_instances_ > static_n + 1024u + mesh_reserve ? tlas_max_instances_ - static_n - 1024u - mesh_reserve : 0u;
        // A RECORD PER SLOT, MADE AGAIN ONLY WHEN ITS SLOT CHANGED (2026-12-10): veg_rt_list_ is the slots' list
        // (engine/veg_rt_slots.h) - a slot's number is its place in the structure and its material slot. All of
        // them are made again when what they are made from changes (the material base, textures, the season, the
        // room, the trees' structures); otherwise only the slots whose tree or shape changed, and the far mask
        // of the others is read again after a pick. An empty slot is an instance no ray sees (mask 0).
        static std::vector<uint64_t> who_cache;           // (what stood in each slot when its record was made)
        static std::vector<glm::vec4> vmats;              // (3 a slot)
        static std::vector<glm::mat4> vprevs;
        static std::vector<float> vradius;                // (a slot's radius, for the far mask)
        static uint64_t veg_refs = 0;                     // (the slots' part of ref_hash)
        static uint64_t blas_sig_used = 0;
        static uint32_t revision_used = 0;
        uint64_t blas_sig = veg_blas_.size();
        VkDeviceAddress any_blas = 0;
        for (const VegBlas& b : veg_blas_) { blas_sig = blas_sig * 0x100000001B3ULL ^ uint64_t(b.addr); if (!any_blas) any_blas = b.addr; }
        // (the winter branches are built without a wait: a bare tree is an empty slot until they can be traced)
        const bool winter_bank = vegbank::winter_state() == 2;
        blas_sig = blas_sig * 0x100000001B3ULL ^ uint64_t(winter_bank ? 1u : 0u);
        const bool veg_all = veg_tlas_cache_base_ != static_mats || veg_tlas_cache_tex_ != tex_on || veg_tlas_cache_season_ != season_sig ||
                             veg_cap_used != veg_cap_now || blas_sig_used != blas_sig;
        vibe::fn_part([&] {
        // The merge tracks both identity and packed geometry. Avoid rereading
        // all 7000 entries and identities on frames with no vegetation revision.
        if (veg_all || revision_used != veg_rt_revision_ || veg_tlas_cache_list_.size() != veg_rt_list_.size()) {
            CPU_SCOPE("+tlas-veg");
            veg_cap_used = veg_cap_now;
            veg_tlas_cache_season_ = season_sig;
            veg_tlas_cache_base_ = static_mats;
            veg_tlas_cache_tex_ = tex_on;
            blas_sig_used = blas_sig;
            revision_used = veg_rt_revision_;
            // Leave room for the mesh parts (above), jets, crates, projectiles and particles.
            const size_t ns = std::min<size_t>(veg_rt_list_.size(), veg_cap_now);
            const size_t ns_was = veg_all ? 0 : std::min(ns, veg_tlas_inst_.size());
            veg_tlas_inst_.resize(ns);
            vmats.resize(3 * ns);
            vprevs.resize(ns);
            vradius.resize(ns);
            veg_tlas_cache_list_.resize(veg_rt_list_.size(), vegrt::kNone);
            who_cache.resize(veg_rt_list_.size(), 0);
            for (size_t slot = 0; slot < ns; ++slot) {
                VkAccelerationStructureInstanceKHR& inst_out = veg_tlas_inst_[slot];
                const uint32_t ve = veg_rt_list_[slot];
                if (slot < ns_was && veg_tlas_cache_list_[slot] == ve && who_cache[slot] == g_veg_rt_slots.who[slot]) {
                    // (unchanged: only the far mask, which goes by the eye's distance)
                    if (ve != vegrt::kNone && inst_out.mask != 0u) {
                        const glm::vec3 p(inst_out.transform.matrix[0][3], inst_out.transform.matrix[1][3], inst_out.transform.matrix[2][3]);
                        const float r = vradius[slot];
                        const bool far_one = kFarMaskOn && 2.0f * r < kFarMaskDiag && glm::distance(mask_eye, p) - r > kFarMaskD;
                        inst_out.mask = far_one ? (0x7Fu & ~kRtMaskGiRefl) : 0x7Fu;
                    }
                    continue;
                }
                veg_tlas_cache_list_[slot] = ve;
                who_cache[slot] = g_veg_rt_slots.who[slot];
                // (empty, or no structure for it: an instance no ray sees. It keeps the structure it had - or any -
                //  so that it stays a live instance: a refit may not turn an instance on or off.)
                auto hole = [&] {
                    if (slot >= ns_was || !inst_out.accelerationStructureReference) {
                        inst_out = {};
                        inst_out.transform.matrix[0][0] = inst_out.transform.matrix[1][1] = inst_out.transform.matrix[2][2] = 1.0f;
                        inst_out.accelerationStructureReference = any_blas;
                        vprevs[slot] = glm::mat4(1.0f);
                    }
                    inst_out.instanceCustomIndex = static_mats + uint32_t(slot);
                    inst_out.mask = 0;
                    vmats[3 * slot] = vmats[3 * slot + 1] = vmats[3 * slot + 2] = glm::vec4(0.0f);
                    vradius[slot] = 0.0f;
                };
                if (ve == vegrt::kNone) { hole(); continue; }
                const uint32_t vi = ve & 0x00FFFFFFu, lvl = ve >> 30;
                const float rim_k = 1.0f - float((ve >> 24) & 63u) / 63.0f;      // (a tree at the rim of the traced set: its shape shrinks away - vegetation.cpp collect_veg_rt_instances)
                const VegInstance& I = veg_inst_cpu_[vi];
                int a = int(I.rot_arch_phase.y + 0.5f);
                if (a < 0 || size_t(a) >= veg_arch_.size()) { hole(); continue; }
                const size_t ri = size_t(a) * kVegDrawLods + size_t(veglod::bucket_of_level(int(lvl)));
                const auto& shape = veg_lod_ranges_[ri];
                const bool winter = bare && vegrt::winter_shape(veg_arch_[a].species, shape.card_cell, shape.card_start, shape.index_count) &&
                                    (veg_arch_[a].species == 1 || I.rot_arch_phase.z >= -0.5f);      // (a garden's bushes keep their leaves: veg.vert)
                const size_t bq = (size_t(a) + (winter ? veg_arch_.size() : 0)) * kVegRtLevels + lvl;
                if (bq >= veg_blas_.size() || !veg_blas_[bq].addr || (winter && !winter_bank)) { hole(); continue; }
                float s = I.pos_scale.w * rim_k, ysq = I.rot_arch_phase.w > 0.0f ? I.rot_arch_phase.w : 1.0f;
                glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(I.pos_scale)) *
                              glm::rotate(glm::mat4(1.0f), -I.rot_arch_phase.x, glm::vec3(0, 1, 0)) *
                              // (a rock tilted by its region's bedding: .z - world_props.cpp, veg.vert)
                              (veg_arch_[size_t(a)].species == 3 && I.rot_arch_phase.z != 0.0f ? glm::rotate(glm::mat4(1.0f), I.rot_arch_phase.z, glm::vec3(1, 0, 0)) : glm::mat4(1.0f)) *
                              glm::scale(glm::mat4(1.0f), glm::vec3(s, s * ysq, s));
                int sp = veg_arch_[size_t(a)].species;
                glm::vec4 col = sp == 3 ? glm::vec4(0.40f, 0.38f, 0.35f, 1.0f)
                              : sp == 0 ? glm::vec4(0.08f, 0.17f, 0.08f, 1.0f)
                                        : glm::vec4(0.15f, 0.27f, 0.07f, 1.0f);
                float season_seed = -1.f;
                if ((sp == 1 || sp == 2) && I.rot_arch_phase.z > -0.5f) {      // (not the garden plants: evergreen - garden_world.cpp)
                    // The same colours as the leaves themselves (scene_ubo.glsl season_leaf, veg.vert's per-tree number).
                    const float spw = season_w_[0], auw = season_w_[2];
                    const float hs = std::sin(I.pos_scale.x * 12.9898f + I.pos_scale.z * 78.233f) * 43758.5453f;
                    const float h1 = hs - std::floor(hs);
                    season_seed = h1;
                    const float h2x = h1 * 7.13f + 0.37f, h2 = h2x - std::floor(h2x);
                    glm::vec3 c(col);
                    const float lum = glm::dot(c, glm::vec3(0.3f, 0.5f, 0.2f));
                    c = glm::mix(c, lum * glm::vec3(1.05f, 1.42f, 0.62f), spw * 0.55f);
                    const glm::vec3 tone = h1 < 0.40f ? glm::vec3(2.05f, 1.45f, 0.32f)
                                         : (h1 < 0.75f ? glm::vec3(2.15f, 0.98f, 0.26f) : glm::vec3(1.75f, 0.55f, 0.24f));
                    c = glm::mix(c, lum * tone, glm::smoothstep(h2 * 0.55f, h2 * 0.55f + 0.45f, auw) * 0.85f);
                    if (vegrt::sheds(sp, shape.card_cell)) c = glm::mix(c, glm::vec3(0.16f, 0.12f, 0.09f), season_w_[3]);      // bare: bark
                    col = glm::vec4(c, col.a);
                }
                // (a plant with a colour of its own: garden.h Tone - the same number the leaves have, veg.vert)
                if (const int tone = sp == 1 || sp == 2 ? garden::tone_of(I.rot_arch_phase.z) : 0; tone > 0) {
                    const float hj = glm::fract(I.rot_arch_phase.z * 0.6180339f);
                    season_seed = garden::tone_code(tone, hj);
                    col = glm::vec4(garden::tone_colour(tone, hj, glm::dot(glm::vec3(col), glm::vec3(0.3f, 0.5f, 0.2f))), col.a);
                }
                glm::vec4 tex = (tex_on && sp == 3) ? glm::vec4(7.0f, 7.0f, 0.22f, 0.0f) : kNoTex;
                VkAccelerationStructureInstanceKHR inst{};
                for (int row = 0; row < 3; ++row)
                    for (int col4 = 0; col4 < 4; ++col4) inst.transform.matrix[row][col4] = m[col4][row];
                inst.instanceCustomIndex = static_mats + uint32_t(slot);
                inst.mask = 0x7F;
                {   // far small bush / rock: out of the GI and reflection masks (above; picked again every 12 m)
                    const float r = veg_arch_[size_t(a)].radius * s * std::max(ysq, 1.0f);
                    const float dv = glm::distance(mask_eye, glm::vec3(I.pos_scale)) - r;
                    if (kFarMaskOn && 2.0f * r < kFarMaskDiag && dv > kFarMaskD) inst.mask &= ~kRtMaskGiRefl;
                    vradius[slot] = r;
                }
                inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
                // Near leaves keep filtered alpha and coloured transmission.
                // The distant two LODs resolve coverage during traversal.
                if (!ptlas::active() && forest_omm::built && !winter && lvl >= 2 && shape.card_start < shape.index_count)
                    inst.flags |= VK_GEOMETRY_INSTANCE_FORCE_OPACITY_MICROMAP_2_STATE_BIT_EXT;
                inst.accelerationStructureReference = veg_blas_[bq].addr;
                // Branch-only geometry has no alpha candidates or atlas cell.
                if (!winter && shape.card_start != 0xFFFFFFFFu)
                    inst.instanceShaderBindingTableRecordOffset = uint32_t(shape.card_cell) + kLeafRayTag;
                if (forest_omm::enabled && tex_on && sp <= 2) {
                    const auto& first = forest_omm::surface_first;
                    uint32_t tag = kWoodRayTag;
                    if (!winter && lvl == kVegRtLevels-1 && a < int(first.size()) && first[a]>=0)
                        tag = kCrownRayTag + uint32_t(first[a]);
                    else if (!winter && shape.card_start < shape.index_count)
                        tag = (shape.card_start ? kTreeRayTag : kSprayRayTag) + (uint32_t(shape.card_cell)&15u);
                    inst.instanceShaderBindingTableRecordOffset = tag;
                    // The solid geometry starts past the untraced roots. Its
                    // primitive ID is relative to that range, even in winter.
                    tex.y = glm::uintBitsToFloat(shape.first_vertex);
                    tex.z = glm::uintBitsToFloat(shape.first_index + shape.rt_start);
                    tex.w = glm::fract(I.rot_arch_phase.z * 0.6180339f);
                }
                inst_out = inst;
                // The fourth component means fully emissive in lp_hit_glow.
                // Vegetation and rocks need the lighting at the reflection hit.
                vmats[3 * slot] = glm::vec4(glm::vec3(col),0.f);
                // Unused fourth component in the emissive slot. A proxy
                // still has its tree's season, but only on the leaf texels.
                vmats[3 * slot + 1] = glm::vec4(0.f,0.f,0.f,season_seed);
                vmats[3 * slot + 2] = tex;
                vprevs[slot] = m;
            }
            for (size_t slot = ns; slot < veg_rt_list_.size(); ++slot) { veg_tlas_cache_list_[slot] = veg_rt_list_[slot]; who_cache[slot] = g_veg_rt_slots.who[slot]; }      // (no room for these: not asked again every frame)
            // (which tree in which slot: a slot that got another tree makes the next build a full one - ref_hash)
            veg_refs = 0xcbf29ce484222325ULL;
            veg_far_masked_n = 0;
            for (size_t slot = 0; slot < ns; ++slot) {
                veg_refs = veg_refs * 0x100000001B3ULL ^ (uint64_t(veg_tlas_inst_[slot].accelerationStructureReference) + who_cache[slot] * 0x9E3779B97F4A7C15ULL);
                if (veg_tlas_inst_[slot].mask != 0u && (veg_tlas_inst_[slot].mask & kRtMaskGiRefl) == 0u) ++veg_far_masked_n;
            }
            if (!veg_tlas_inst_.empty()) {
                upload(materials_buffer_, sizeof(glm::vec4) * 3 * static_mats, vmats.data(),
                       sizeof(glm::vec4) * vmats.size(), materials_mapped_);
                upload(prev_transforms_buffer_, sizeof(glm::mat4) * static_mats, vprevs.data(),
                       sizeof(glm::mat4) * vprevs.size(), prev_transforms_mapped_);
            }
        }
        });
        const uint32_t nv = uint32_t(veg_tlas_inst_.size());
        n_far_masked += veg_far_masked_n;
        if (nv > 0) std::memcpy(dst + n, veg_tlas_inst_.data(), sizeof(VkAccelerationStructureInstanceKHR) * nv);
        ref_hash = ref_hash * 0x100000001B3ULL ^ veg_refs;
        n += nv;
        mat_idx += nv;
    }
    });
    uint32_t n_after_veg = n;          // (VIBE_CHECK_TLAS: the blocks it names)
    const uint32_t dyn_mat_base = mat_idx;   // first per-build dynamic material slot

    // Angular-size TLAS culling (Khronos hybrid-RT best practice; Wolfenstein
    // uses the same heuristic). A dyn-prop whose AABB subtends less than this
    // angle from the camera is small enough that its shadow / GI contribution
    // is sub-pixel; skipping it from the TLAS saves traversal cost and BLAS-
    // instance overhead. Threshold в‰€ 0.5° = ~tan(0.5°) в‰€ 0.0087 rad.
    constexpr float kMinAngularSize = 0.0087f;
    const glm::vec3 cam_pos = player_.eye_position();
    vibe::fn_part([&] {
    for (size_t i = 0; i < dyn_props_.size(); ++i) {
        const DynRender& dr = i < dyn_render_cache_.size() ? dyn_render_cache_[i]
                                                            : DynRender{};
        if (!dr.valid) continue;
        glm::vec3 prop_pos = glm::vec3(dr.world[3]);
        float dist = glm::distance(prop_pos, cam_pos);
        float radius = 0.5f * glm::length(dyn_props_[i].full_size);
        if (dist > radius * 2.0f &&
            (radius / std::max(dist, 0.001f)) < kMinAngularSize) {
            continue;
        }
        // dr.model / dr.prev_model: world * scale(full_size) baked once
        // per frame in rebuild_dyn_render_cache (was per-draw glm::scale
        // + 2 mat4 muls here).
        glm::vec4 tex = tex_on
            ? glm::vec4(static_cast<float>(dyn_props_[i].tex_albedo),
                        static_cast<float>(dyn_props_[i].tex_normal),
                        dyn_props_[i].uv_scale, 1.0f)
            : kNoTex;
        glm::vec4 dyn_base = tex_on
            ? dyn_props_[i].color
            : dyn_props_[i].fallback_color;
        // Mask 0x3B (no 0x40: it moves - see the mask list above).
        // Mask 0xFB: full visibility EXCEPT bit 2 (GI occluder). A moving
        // crate keeps its direct sun shadow + AO (bit 0) and shows in
        // reflections (mask 0xFF rays), but injects NO indirect light, so
        // it can't smear GI across the castle floor as it moves.
        write_instance(dr.model, dr.prev_model, dyn_base, glm::vec3(0.0f),
                       false, blas_device_address_, tex, 0x3Bu);
    }
    });
    // Castle gate panels as TLAS instances so RT shadow + GI rays see
    // them. Same cube BLAS the dyn-props use; per-panel hinge-rotated
    // model matrix. mask 0xFF — visible to shadows AND GI/reflection
    // (matches the static castle brushes, which the doors functionally
    // extend). Materials pass tex_params for the Wood048 albedo so
    // bounce light off the doors tints reflected GI correctly.
    for (const auto& d : doors_) {
        const glm::mat4 model =
            glm::translate(glm::mat4(1.0f), d.hinge_world) *
            glm::rotate(glm::mat4(1.0f), d.angle, glm::vec3(0, 1, 0)) *
            glm::translate(glm::mat4(1.0f), d.closed_offset) *
            glm::scale(glm::mat4(1.0f), d.half_size * 2.0f);
        glm::vec4 door_color(0.55f, 0.33f, 0.16f, 1.0f);
        glm::vec4 door_tex = tex_on
            ? glm::vec4(2.0f, 2.0f, 0.7f, 0.0f)
            : kNoTex;
        write_instance(model, model, door_color, glm::vec3(0.0f),
                       false, blas_device_address_, door_tex, 0x3Fu);
    }

    // The rocket (shadows / reflections while it is near; a far proxy is not in the TLAS).
    if (!rocket_parts_.empty() && rocket_.stage != 3) {
        glm::mat4 rm, rpm; float rsc = 1.0f, rpsc = 1.0f;
        const glm::vec3 reye = current_frame_view_.eye_pos;
        if (glm::length(reye) < 20000.0f && sys<RocketSys>().rocket_view(rocket_.pos, rocket_.axis, reye, rm, rsc) && rsc >= 1.0f) {
            if (!sys<RocketSys>().rocket_view(rocket_.prev_pos, rocket_.prev_axis, reye, rpm, rpsc) || rpsc < 1.0f) rpm = rm;
            for (const auto& g : rocket_parts_) {
                if (!g.blas_addr || partblas::pending(g)) continue;
                const glm::vec4 tex = (tex_on && g.tex_albedo >= 0) ? glm::vec4(float(g.tex_albedo), float(g.tex_normal), 1.0f, 0.0f) : kNoTex;
                write_instance(rm, rpm, glm::vec4(tex_on ? g.tint : g.fallback, 1.0f), glm::vec3(0.0f), false, partblas::addr(g), tex);
            }
        }
    }
    // Anti-aircraft vehicles (hull, turret, guns; radar too small to matter).
    for (const auto& v : aa_) {
        glm::mat4 m[4], pm[4];
        sys<AirDefenceSys>().aa_part_models(v, false, m);
        sys<AirDefenceSys>().aa_part_models(v, true, pm);
        for (size_t i = 0; i < aa_parts_.size(); ++i) {
            const auto& g = aa_parts_[i];
            const int p = aa_part_kind_[i];
            if (!g.blas_addr || partblas::pending(g) || p == 3 || aa_part_vtype_[i] != v.kind) continue;
            glm::vec4 tex = (tex_on && g.tex_albedo >= 0)
                ? glm::vec4(float(g.tex_albedo), float(g.tex_normal), 0.6f, 0.0f) : kNoTex;
            write_instance(m[p], pm[p], glm::vec4(tex_on ? g.tint : g.fallback, 1.0f),
                           glm::vec3(0.0f), false, partblas::addr(g), tex);
        }
        if (v.kind == 1) {      // missiles on their rails (shadows / reflections)
            for (int k = 0; k < 4; ++k) {
                if (!(v.rails & (1u << k))) continue;
                const glm::mat4 t = glm::translate(glm::mat4(1.0f), sam_rail_[k]);
                for (const auto& g : sam_missile_parts_)
                    if (g.blas_addr && !partblas::pending(g))
                        write_instance(m[2] * t, pm[2] * t, glm::vec4(g.tint, 1.0f), glm::vec3(0.0f), false, partblas::addr(g), kNoTex);
            }
        }
    }

    // Mesh parts follow the dynamic props. Select by apparent size only
    // when the remaining capacity would force some parts out of the scene.
    // PARKED NPC CARS (2026-12-01, the commuters fill the tower's car park: npc/commute.h, jeep.cpp npc_cars_place
    // "the cars that stand"): a hundred cars of some twenty overlapping parts each, side by side, made every ray that
    // crossed the car park walk through two thousand instances - deferred lighting 0.36 -> 2 ms, the ground 0.5 ->
    // 1.2 ms at the car park view. Now a standing car is in the ray-traced set only within kParkedRt of the eye, and
    // then only its body, and only for shadow rays (mask bits 0 and 1); beyond, it is raster only.
    // VIBE_RT_PARKED_ALL=1: every part of them as before (to compare).
    static const bool kParkedAll = std::getenv("VIBE_RT_PARKED_ALL") != nullptr;
    constexpr float kParkedRt = 60.0f;
    static std::vector<uint8_t> parked;               // per jeep_draw_ entry: 0 not a standing car's, 1 its body, 2 another part of it
    parked.assign(jeep_draw_.size(), 0);
    if (!kParkedAll)
        for (const NpcCar& c : npc_cars_) {
            if (!c.still || c.agent < 0) continue;
            const JeepState& J = *c.car;
            const size_t n = J.n_parts();
            for (size_t i = 0; i < n && J.draw_first + i < parked.size(); ++i) parked[J.draw_first + i] = i < J.n_body ? 1 : 2;
        }
    auto parked_of = [&](const CastleMeshGpu* gp) -> uint8_t {
        if (jeep_draw_.empty() || gp < jeep_draw_.data() || gp >= jeep_draw_.data() + jeep_draw_.size()) return 0;
        return parked[size_t(gp - jeep_draw_.data())];
    };
    CPU_SCOPE("+tlas-parts");
    cpuprof::Lap tp_lap;
    static std::vector<const CastleMeshGpu*> parts_pick;
    static tlas::PartSelection selection;
    parts_pick.clear();
    for (const CastleMeshGpu* gp : sys<PackagesSys>().mesh_parts_now()) {
        if (!gp->blas_addr || gp->tex_albedo == -3) continue;  // glass lets rays through
        const uint8_t pk = parked_of(gp);
        if (pk == 2) continue;
        if (pk == 1 && glm::distance(mask_eye, .5f * (gp->bmin + gp->bmax)) > kParkedRt) continue;
        parts_pick.push_back(gp);
    }
    const uint32_t room = tlas::part_room(tlas_max_instances_, n);
    const size_t candidates = parts_pick.size();
    selection.limit(parts_pick, room, mask_eye);
    if (parts_pick.size() < candidates) {
        static uint64_t warned_frame = 0;
        if (warned_frame == 0 || frame_number_ >= warned_frame + 600u) {
            warned_frame = frame_number_ + 1u;
            log::warnf("[rt] TLAS full: %zu of %zu mesh parts taken (room %u of %u instances; %u trees and rocks) - the far small ones are left out (VIBE_TLAS_MAX=<n> for a bigger structure)",
                       parts_pick.size(), candidates, room, tlas_max_instances_, uint32_t(veg_tlas_inst_.size()));
        }
    }
    if (static const bool lg = std::getenv("VIBE_LOG_TLAS") != nullptr; lg && frame_number_ % 120 == 0)
        log::infof("[rt] TLAS: %u static, %u trees and rocks, %u up to the mesh parts; mesh parts %zu of %zu taken (room %u) - capacity %u",
                   static_n, uint32_t(veg_tlas_inst_.size()), n, parts_pick.size(), candidates, room, tlas_max_instances_);
    uint32_t n_before_parts = n;       // (VIBE_CHECK_TLAS)
    CPU_LAP(tp_lap, "+tp-pick");
    vibe::fn_part([&] {
    // Reserve the dynamic block before publishing any pointers. The pick
    // left 256 slots for the remaining instances. Only the frame thread
    // filters pending structures, evaluates lamps and hashes references,
    // in the original order required by refits.
    const size_t base = tlas_dyn_prevs_.size();
    tlas_dyn_mats_.resize(3 * (base + parts_pick.size()));
    tlas_dyn_prevs_.resize(base + parts_pick.size());
    hits.entries.resize(base + parts_pick.size());
    auto put = [&](uint32_t slot, const CastleMeshGpu& g, uint32_t mask,
                   glm::vec4 color, glm::vec4 emissive, glm::vec4 tex) {
        dst[n + slot] = instance(g.xf, partblas::addr(g), mat_idx + slot, mask, 0);
        if (ptlas::active() && !ptlas::scene.changes.spatial.bins.empty()) {
            const auto center = .5f * (g.bmin + g.bmax);
            ptlas::scene.changes.spatial.part_cells[n + slot] = ptlas::cell(center.x, center.z);
        }
        auto* m = tlas_dyn_mats_.data() + 3 * (base + slot);
        m[0] = color;
        m[1] = emissive;
        m[2] = tex;
        tlas_dyn_prevs_[base + slot] = g.xf_prev;
        if ((g.tex_albedo >= 0 || g.tex_normal >= 0) && g.mesh.vertex_buffer && g.mesh.index_buffer &&
            glm::distance(mask_eye, glm::clamp(mask_eye, g.bmin, g.bmax)) < hitgeo::kReach)
            hits.entries[base + slot] = { buffer_device_address(device_, g.mesh.vertex_buffer), buffer_device_address(device_, g.mesh.index_buffer),
                                          uint32_t(g.triplanar ? hitgeo::kByPlace : hitgeo::kByUv), g.uv_scale };
    };
    uint32_t kept = 0;
    for (const CastleMeshGpu* gp : parts_pick) {
        const CastleMeshGpu& g = *gp;
        if (partblas::pending(g)) continue;
        if (facade::curtain_wall(g.tex_albedo)) {
            // The whole side of a tower: it stops the sun and stands in other mirrors - by day in its glass's colour, at night by its windows' light.
            glm::vec4 k[4];
            sys<PackagesSys>().mesh_part_consts(gp, k);
            const bool lit = k[1].r > 0.5f;
            put(kept, g, far_mask(0xFFu, g.bmin, g.bmax, n_far_masked), glm::vec4(g.tint * (lit ? 0.02f : 0.30f), lit ? 1.0f : 0.0f),
                lit ? glm::vec4(0.13f, 0.108f, 0.078f, 1000.0f) : glm::vec4(0.0f, 0.0f, 0.0f, 1000.0f), kNoTex);      // (.w 1000: a curtain wall, to a mirror's ray - refl_trace.comp hit_light)
            gp = nullptr;  // this slot is already complete
        } else if (facade::media_wall(g.tex_albedo)) {
            // A wall of light: its mean (media_wall.glsl kMwMean) to a mirror's ray, no shadow - the wall it hangs on throws that.
            glm::vec4 k[4];
            sys<PackagesSys>().mesh_part_consts(gp, k);
            const glm::vec3 mean = (facade::film_wall(g.tex_albedo) ? sys<LiveScreensSys>().light(facade::kFilm - g.tex_albedo) : g.tex_albedo == -97 ? glm::vec3(0.62f) : glm::vec3(0.34f, 0.24f, 0.42f)) * g.tint * glm::mix(1.35f, 0.85f, k[1].r);
            put(kept, g, far_mask(0x08u, g.bmin, g.bmax, n_far_masked), glm::vec4(g.tint * 0.05f, 1.0f), glm::vec4(mean, 0.0f), kNoTex);
            gp = nullptr;  // this slot is already complete
        } else if (g.emissive.a > 0.5f) {
            // A lamp reflects its daytime colour without blocking the sun.
            glm::vec4 k[4];
            sys<PackagesSys>().mesh_part_consts(gp, k);
            if (k[1].a > 2.5f) continue;  // procedural interior pane
            const glm::vec4 etex = tex_on ? glm::vec4(float(g.tex_albedo), float(g.tex_normal), g.uv_scale, 0.0f) : kNoTex;
            put(kept, g, far_mask(0x08u, g.bmin, g.bmax, n_far_masked),
                glm::vec4(glm::vec3(k[0]), 1.0f), glm::vec4(glm::vec3(k[1]), 0.0f), etex);
            gp = nullptr;  // this slot is already complete
        }
        ref_hash = ref_hash * 0x100000001B3ULL ^ uint64_t(partblas::addr(g));
        parts_pick[kept++] = gp;
    }
    parts_pick.resize(kept);
    // Disjoint ranges of the mapped instances and both CPU staging arrays.
    // No resize, mapped reads, or per-part synchronization on the workers.
    // partblas::addr() (in `put`) writes its answer into the record on a miss: the loop above asked it for
    // every part kept, on this thread, so on the workers below it only reads (state/part_blas.h). Keep that
    // loop's addr() call before this parallel_for.
    std::atomic<uint32_t> masked_parts{0};
    jobs::parallel_for(int(kept), 768, [&](int first, int end) {
        uint32_t masked = 0;
        for (int i = first; i < end; ++i) {
            const CastleMeshGpu* gp = parts_pick[i];
            if (!gp) continue;
            const CastleMeshGpu& g = *gp;
            assert(!g.blas_id || !g.blas_addr || g.blas_live_gen == partblas::g_gen.load(std::memory_order_relaxed));      // (filled on the frame thread above)
            glm::vec4 tex = tex_on
                ? glm::vec4(float(g.tex_albedo), float(g.tex_normal),
                            g.triplanar ? g.uv_scale : (g.tex_albedo == 1 ? 0.12f : 0.55f), 0.0f)
                : kNoTex;
            glm::vec3 hit_col = tex_on ? g.tint : g.fallback;
            // Sandstone and scree use the bake's mean colour (sandstone_region.glsl).
            if (g.tex_normal == -11 || g.tex_normal == -12) {
                hit_col = (g.tex_albedo == 9 ? glm::vec3(0.215f, 0.175f, 0.120f) : glm::vec3(0.80f, 0.66f, 0.50f)) * g.tint;      // (9: the river's bluff, rock_form.glsl rf_is_bluff)
                tex.x = -1.0f;
            }
            const uint32_t mask = parked_of(gp) == 1 ? 0x03u
                : far_mask(sys<PackagesSys>().mesh_part_moves(gp) ? 0xBFu : 0xFFu, g.bmin, g.bmax, masked);
            put(uint32_t(i), g, mask, glm::vec4(hit_col, 0.0f), glm::vec4(0.0f), tex);
        }
        masked_parts.fetch_add(masked, std::memory_order_relaxed);
    });
    n_far_masked += masked_parts.load(std::memory_order_relaxed);
    n += kept;
    mat_idx += kept;
    tlas_dyn_mats_.resize(3 * (base + kept));
    tlas_dyn_prevs_.resize(base + kept);
    hits.entries.resize(base + kept);
    });
    // Object fields (objects.cpp): the ones that look biggest from the eye, each an instance of its kind's ONE structure.
    for (const ObjDraw& od : sys<PropsSys>().objects_near_rt()) {
        const CastleMeshGpu& g = *od.proto;
        if (!g.blas_addr || partblas::pending(g) || g.tex_albedo == -3 || g.emissive.a > 0.5f) continue;
        const glm::vec4 otex = tex_on ? glm::vec4(float(g.tex_albedo), float(g.tex_normal), g.triplanar ? g.uv_scale : 0.55f, 0.0f) : kNoTex;
        write_instance(od.xf, od.xf, glm::vec4(tex_on ? g.tint : g.fallback, 1.0f), glm::vec3(0.0f), false, partblas::addr(g), otex, far_mask(0xFFu, od.lo, od.hi, n_far_masked));
    }
    CPU_LAP(tp_lap, "+tp-write");
    { static const bool lg = std::getenv("VIBE_LOG_TLAS") != nullptr;
      if (lg && frame_number_ % 120 == 0)
          log::infof("[rt] far mask%s: %u instances out of the GI / reflection masks (beyond %.0f m, diagonal under %.1f m)",
                     kFarMaskOn ? "" : " (off)", n_far_masked, kFarMaskD, kFarMaskDiag); }
    { static const bool lg = std::getenv("VIBE_LOG_TLAS") != nullptr;      // (VIBE_LOG_TLAS=1: how full the structure is)
      if (lg && frame_number_ % 120 == 0) log::infof("[rt] TLAS instances after the mesh parts: %u of %u", n, tlas_max_instances_); }

    // Sparks are intentionally NOT added to the TLAS. With kMaxParticles=384
    // and high fire rates, including them costs ~hundreds of instance writes
    // + AS-build work per frame, plus they get traversed by every GI and
    // reflection ray for negligible visual contribution (sub-mm cylinders
    // moving fast). Their visual is fully handled by the trail rasterization
    // in draw_spark_trails — far cheaper, and indistinguishable on screen.

    for (const auto& p : projectiles_) {
        glm::mat4 world;
        if (!physics_->get_body_world_matrix_h(p.jolt_handle, world)) continue;
        glm::vec3 pos(world[3]);
        glm::vec3 vel = physics_->get_linear_velocity_h(p.jolt_handle);
        // Single sqrt for both length-test + normalize (was length()
        // then normalize() which is another sqrt internally).
        float v_len2 = glm::dot(vel, vel);
        glm::vec3 dir = v_len2 > 1e-6f
            ? vel * (1.0f / std::sqrt(v_len2))
            : p.initial_dir;
        glm::mat4 align = align_local_y_to(pos, dir);
        glm::mat4 scale_m = glm::scale(glm::mat4(1.0f),
                                       glm::vec3(0.006f, p.half_length, 0.006f));
        glm::mat4 m = align * scale_m;
        // Mask 0x20 (0x60 before 2026-12-01: 0x40 is now the still casters'): clears bit 0 (no shadow-caster for non-terrain
        // receivers) AND bit 1 (no shadow-caster for terrain receivers).
        // Bullets are sub-mm cylinders moving at 600 m/s — their contact
        // shadow streaks alias visibly in the soft-shadow penumbra. Rays
        // with mask 0xFF and the sky probe still see them. (Was 0x78; bits
        // 3 and 4 are now the reflection / terrain-GI masks, which did not
        // see bullets before either - see the far-mask note above.)
        write_instance(m, m, p.color, p.emissive,
                       /*full_emissive=*/true, cylinder_blas_device_address_,
                       kNoTex, 0x20);
    }

    // The soldiers (their BLAS is in model space).
    for (const RtBodyInstance& b : body_rt_list_) {
        if (b.rest && n < tlas_max_instances_) hits.person(tlas_dyn_prevs_.size(), b.rest, b.indices, b.look);
        write_instance(b.model, b.prev_model, glm::vec4(b.color, 1.0f), glm::vec3(0.0f), false, b.blas, kNoTex, 0x3F, kBodyRayTag);
    }

    // What they hold (render/gun_rt.cpp). No tag of a body's: a gun is traced as it is drawn, not as a coarser copy. 0x3B: it moves.
    for (const auto& g : sys<GunRtSys>().held)
        write_instance(g.model, g.prev, glm::vec4(0.045f, 0.047f, 0.05f, 1.0f), glm::vec3(0.0f), false, g.blas, kNoTex, 0x3Bu);

    if (branch_shadow::enabled) {
        const auto before = n;
        const auto trees = branch_shadow::animate(dst, n, tlas_max_instances_, ref_hash, static_n, n_after_veg,
            veg_tlas_inst_.data(), veg_rt_list_, branch_shadow::models, veg_inst_cpu_, veg_blas_, veg_arch_,
            kVegRtLevels, cam_pos, rt_.grass_wind, anim_time_, float(swapchain_extent_.height)*.74f);
        // Only the appended instances have leaves in geometry zero.
        // The original slot now holds just the wood and keeps its tag.
        if (forest_omm::enabled) {
            for (uint32_t i=before; i<n; ++i) {
                const uint32_t tag = dst[i].instanceShaderBindingTableRecordOffset;
                if (tag>=kTreeRayTag && tag<kSprayRayTag)
                    dst[i].instanceShaderBindingTableRecordOffset = kSprayRayTag + (tag-kTreeRayTag);
            }
        }
        branch_shadow::moving = trees != 0;
        static const bool stats = std::getenv("VIBE_LOG_TLAS") != nullptr;
        if (stats && frame_number_ % 120 == 0)
            log::infof("[forest] wind shadows: %u trees, %u crown groups", trees, n-before);
    }
    static const bool log_surfaces = std::getenv("VIBE_LOG_TLAS") != nullptr;
    // Do this after wind splits so the stable placement slots still
    // correspond to their original tree. Material IDs are independent.
    if (forest_omm::grove_address && n_after_veg>static_n) {
        const uint32_t kept=groves::selection.compact(groves::forest,dst+static_n,n_after_veg-static_n,
                                                     veg_rt_list_,veg_inst_cpu_,ref_hash);
        const uint32_t removed=n_after_veg-static_n-kept;
        if (removed) {
            if (ptlas::active() && !ptlas::scene.changes.spatial.bins.empty() && !parts_pick.empty()) {
                auto& cells=ptlas::scene.changes.spatial.part_cells;
                std::memmove(cells.data()+n_before_parts-removed,cells.data()+n_before_parts,
                             parts_pick.size()*sizeof(uint64_t));
            }
            std::memmove(dst+static_n+kept,dst+n_after_veg,(n-n_after_veg)*sizeof(*dst));
            n_after_veg-=removed; n_before_parts-=removed; n-=removed;
        }
        if (log_surfaces && frame_number_%120==0)
            log::infof("[forest] %u active groups, %u TLAS entries saved",groves::selection.active,removed);
    }
    if (log_surfaces && forest_omm::enabled && frame_number_ % 120 == 0) {
        uint32_t proxies = 0, meshes = 0;
        for (uint32_t i=static_n; i<n_after_veg; ++i) {
            if (!dst[i].mask) continue;
            const auto tag = dst[i].instanceShaderBindingTableRecordOffset;
            if (tag>=kCrownRayTag) ++proxies;
            else if (tag>=kTreeRayTag && tag<=kWoodRayTag) ++meshes;
        }
        log::infof("[forest] ray materials: %u mesh instances, %u crown proxies",meshes,proxies);
    }
    if (as_check_enabled()) {      // VIBE_CHECK_TLAS=1: every reference must be a live structure's (helpers.cpp)
        static int reported = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const VkDeviceAddress a = dst[i].accelerationStructureReference;
            if (a == 0 || as_address_live(a, frame_number_) || reported >= 200) continue;
            // Cluster BLAS have device addresses but no KHR handles.
            if (i >= static_n && i < n_after_veg && forest_omm::clusters &&
                std::any_of(veg_blas_.begin(), veg_blas_.end(),
                    [a](const auto& b){ return !b.as && b.addr == a; })) continue;
            ++reported;
            const char* block = i < static_n ? "static" : i < n_after_veg ? "trees and rocks" : i < n_before_parts ? "dynamic (props, doors, rocket, aa)"
                              : i < n_before_parts + uint32_t(parts_pick.size()) ? "mesh parts" : "after the mesh parts";
            log::errorf("[rt] TLAS check: instance %u of %u (%s, frame %llu) refers to 0x%llx - no live, built acceleration structure in a live buffer has it",
                        i, n, block, (unsigned long long)frame_number_, (unsigned long long)a);
        }
    }

    VkAccelerationStructureGeometryInstancesDataKHR inst_data{};
    inst_data.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    inst_data.arrayOfPointers = VK_FALSE;
    inst_data.data.deviceAddress = instances_buffer_address_[frame_number_ % kFrameOverlap];

    VkAccelerationStructureGeometryKHR geom{};
    geom.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    geom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    geom.geometry.instances = inst_data;
    // NO_DUPLICATE: the wall relief counts surface crossings along a ray

    // (cube.frag br_open_air); a triangle reported twice breaks the count.
    geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR |
                 VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;

    // UPDATE mode if instance count is unchanged; BUILD mode otherwise.
    // Refits degrade as dynamic instances (jets, crates) drift; rebuild
    // from scratch every 30 updates to keep traversal fast.
    // And only if every slot holds the same structure as at the last build (ref_hash, above): the count alone
    // stays the same when the TLAS is full to its cap while what is in it changes.
    static uint64_t prev_ref_hash = 0;
    const bool same_refs = ref_hash == prev_ref_hash;
    prev_ref_hash = ref_hash;
    const bool can_update = same_refs && (n == prev_tlas_n_) && rt_initialized_ && tlas_last_built_slot_ >= 0 &&
                            (++tlas_refits_ % 30u) != 0u;
    {   // (VIBE_LOG_TLAS: how often the structure is built from nothing, and what the traced trees' picks changed)
        static const bool lg = std::getenv("VIBE_LOG_TLAS") != nullptr;
        static uint32_t builds = 0, refits = 0;
        static uint64_t next_log = 0;
        ++(can_update ? refits : builds);
        if (lg && frame_number_ >= next_log) {
            next_log = frame_number_ + 600u;
            log::infof("[rt] TLAS so far: %u built, %u refitted; the traced trees picked %u times (%u changed no slot), %u trees came or left; %zu slots",
                       builds, refits, g_veg_rt_picks, g_veg_rt_picks_same, g_veg_rt_moved, veg_rt_list_.size());
        }
    }
    VkAccelerationStructureBuildGeometryInfoKHR bgi{};
    bgi.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    bgi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR |
                VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;
    bgi.mode = can_update ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR
                          : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    // Build into this slot's stage TLAS (the graphics queue may still be
    // tracing tlas_ for the previous frame); UPDATE refits from the newest
    // built stage. record_tlas_publish() clones it into tlas_.
    bgi.srcAccelerationStructure = can_update ? tlas_stage_[tlas_last_built_slot_] : VK_NULL_HANDLE;
    bgi.dstAccelerationStructure = tlas_stage_[inst_slot];
    tlas_last_built_slot_ = int(inst_slot);
    tlas_publish_pending_ = true;
    bgi.geometryCount = 1;
    bgi.pGeometries = &geom;
    bgi.scratchData.deviceAddress = tlas_scratch_address_;
    prev_tlas_n_ = n;

    if (stage_groups) std::memcpy(instances_mapped_[inst_slot],dst,sizeof(*dst)*n);
    if (!ptlas::active()) vmaFlushAllocation(allocator_, instances_alloc_[inst_slot], 0,
                       sizeof(VkAccelerationStructureInstanceKHR) * n);
    // Per-build dynamic materials / prev transforms: slots [dyn_mat_base, mat_idx).
    if (mat_idx > dyn_mat_base) {
        upload(materials_buffer_, sizeof(glm::vec4) * 3 * dyn_mat_base, tlas_dyn_mats_.data(),
               sizeof(glm::vec4) * tlas_dyn_mats_.size(), materials_mapped_);
        upload(prev_transforms_buffer_, sizeof(glm::mat4) * dyn_mat_base, tlas_dyn_prevs_.data(),
               sizeof(glm::mat4) * tlas_dyn_prevs_.size(), prev_transforms_mapped_);
        if (hit_geometry_buffer_) {
            hits.pack(dyn_mat_base, hit_geometry_rows_, hit_rows);
            upload(hit_geometry_buffer_, 0, hit_rows.data(), hit_rows.size() * sizeof(glm::uvec4), hit_geometry_mapped_);
        }
    }

    VkAccelerationStructureBuildRangeInfoKHR range{};
    range.primitiveCount = n;
    const VkAccelerationStructureBuildRangeInfoKHR* p_range = &range;
    CPU_LAP(tp_lap, "+tp-rest");
    {
        CPU_SCOPE("+tlas-cmd");
        if (ptlas::active()) ptlas::scene.queue(allocator_, inst_slot, n,
            {static_n, n_after_veg, n_before_parts, n_before_parts + uint32_t(parts_pick.size())}, frame_number_);
        else g_rt.cmd_build_as(cmd, 1, &bgi, &p_range);
    }

    last_tlas_n_ = n;

    // No in-CB memory barrier here — this command buffer is submitted on the
    // compute queue, and the cross-queue dependency to the graphics queue's
    // FRAGMENT_SHADER stage (where cube.frag reads the TLAS) is carried by
    // the binary semaphore signaled by this submission. Binary semaphores
    // implicitly carry both execution AND memory dependencies, making the
    // AS write visible to the graphics queue's reads. Adding an explicit
    // intra-queue barrier with dstStage=FRAGMENT_SHADER would also be a spec
    // error on a compute-only queue (which doesn't support that stage).
}

} // namespace vibe
