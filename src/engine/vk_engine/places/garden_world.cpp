// Garden and house plants in the world (engine/garden.h has the rule and the kinds).
//
// The buildings' .col files name their planters and pots (rocket.cpp place_office / place_houses /
// place_gasstation and the tower and hospital in it, airfield.cpp airfield_init hand each line to
// garden_line). At start-up - all buildings are placed before the vegetation (world.cpp) - and after
// every replant (veg_zones.cpp), garden_instances turns them into ordinary vegetation instances of
// the garden archetypes (world_props.cpp build_veg_archetypes): the GPU culls them, picks their
// level of detail, ray traces and shadows them like any bush. Home's chart only (as the buildings).
//
// Their wind phase is NEGATIVE, which tells the shaders what they are (veg.vert, cube.frag,
// veg_depth.frag): -(1 + h) outdoors - no seasons (evergreen), no air pockets cut into the clipped
// shapes; -(3 + h) indoors - the same, and no wind. A plant with a colour of its own: garden.h phase_of (-2.0 .. -2.5, a tree 64 and more).
// A tree in a planter keeps a positive phase: it is lit and shaped as the woods' trees are.
//
// VIBE_NO_GARDEN=1: none. VIBE_LOG_GARDEN=1: every plant in the log.
#include "engine/vk_engine.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/state/garden.h"
#include "engine/world_props.h"
#include "engine/wild_trees.h"
#include "engine/log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace vibe {

bool TownLifeSys::garden_line(const char* line, glm::vec3 base) {
    if (line[0] != 'p') return false;                  // (planter / pot / plant: the rest of a .col file goes by)
    if (!eng.garden_) eng.garden_ = new GardenState();
    const size_t old = eng.garden_->spots.size();
    if (!garden::parse_line(line, base, eng.garden_->spots)) return false;
    for (size_t i = old; i < eng.garden_->spots.size(); ++i) if (garden::Spot& s = eng.garden_->spots[i]; s.land) { s.pos.y += world_ground_height(s.pos.x, s.pos.z, eng.rt_.water_level, 9); s.land = false; }
    // During startup these spots go into the ordinary placement. After that,
    // a sidecar only dirties its own instances, bounds and shadow candidates.
    if (!eng.garden_->late.ready() || std::getenv("VIBE_NO_GARDEN")) return true;
    const auto first = eng.garden_->late.claim(eng.garden_->spots.size() - old);
    if (first == UINT32_MAX) {
        eng.veg_replant_request_ = true; // overflow is rare, and a rebuild keeps all the spots
        return true;
    }
    for (size_t i = old; i < eng.garden_->spots.size(); ++i) {
        const auto index = first + uint32_t(i-old);
        if (!garden_instance(eng.garden_->spots[i], eng.veg_inst_cpu_[index])) continue;
        eng.touch_veg_instance(index);
        eng.veg_rt_valid_ = false;
    }
    return true;
}

// One plant as a vegetation instance (what garden_instances does for each of home's; a far package's planting asks it
// plant by plant: veg_stream.cpp wv_plants_set). False: no archetype of its kind.
bool TownLifeSys::garden_instance(const garden::Spot& s, VegInstance& vi) const {
    if (s.kind >= garden::kWild && !std::getenv("VIBE_NO_GARDEN")) {      // (a tree or a bush of the woods, planted by hand: lit, moved and coloured as they are)
        const int k = s.kind - garden::kWild;
        for (size_t i = 0; k < wild::KindCount && i < eng.veg_arch_.size(); ++i) if (eng.veg_arch_[i].wild == k) {
            vi = VegInstance{};
            vi.pos_scale = glm::vec4(s.pos, s.height / wild::spec(k).height);
            vi.rot_arch_phase = glm::vec4(s.yaw, float(i), garden::phase_of(true, false, s.tone, std::fmod(std::abs(s.pos.x * 0.618f + s.pos.z * 0.414f), 1.0f)), 1.0f);
            return true;
        }
        return false;
    }
    if (s.kind < 0 || s.kind >= garden::kKinds || std::getenv("VIBE_NO_GARDEN")) return false;
    int a = -1, a0 = -1;
    for (size_t i = 0; i < eng.veg_arch_.size(); ++i) {
        const VegArchetype& A = eng.veg_arch_[i];
        if (A.garden != s.kind) continue;
        if (A.garden_variant == (s.variant & 1)) a = int(i);
        if (A.garden_variant == 0) a0 = int(i);
    }
    if (a < 0) a = a0;
    if (a < 0) return false;
    const VegArchetype& A = eng.veg_arch_[size_t(a)];
    const float gh = std::max(A.garden_h, 0.05f);
    float sc = s.height / gh, ysq = 1.0f;
    if (s.width > 0.0f && A.garden_w > 0.0f) {
        sc = s.width / A.garden_w;
        ysq = glm::clamp((s.height / gh) / std::max(sc, 1e-3f), 0.4f, 2.5f);
    }
    const float h01 = std::fmod(std::abs(s.pos.x * 0.618f + s.pos.z * 0.414f), 1.0f) * 0.999f;
    vi = VegInstance{};
    vi.pos_scale = glm::vec4(s.pos, sc);
    vi.rot_arch_phase = glm::vec4(s.yaw, float(a), garden::phase_of(s.kind == garden::Tree, s.indoor, s.tone, h01), ysq);
    return true;
}

void TownLifeSys::garden_instances(std::vector<VegInstance>& out) const {
    if (!eng.garden_ || eng.garden_->spots.empty() || std::getenv("VIBE_NO_GARDEN")) return;
    int arch[garden::kKinds][garden::kVariants];
    for (auto& k : arch) for (int& v : k) v = -1;
    for (size_t a = 0; a < eng.veg_arch_.size(); ++a) {
        const VegArchetype& A = eng.veg_arch_[a];
        if (A.garden >= 0 && A.garden < garden::kKinds && A.garden_variant >= 0 && A.garden_variant < garden::kVariants)
            arch[A.garden][A.garden_variant] = int(a);
    }
    const bool log_each = std::getenv("VIBE_LOG_GARDEN") != nullptr;
    int n = 0, per_kind[garden::kKinds] = {};
    for (const garden::Spot& s : eng.garden_->spots) {
        if (s.kind < 0 || s.kind >= garden::kKinds) continue;
        int a = arch[s.kind][s.variant & 1];
        if (a < 0) a = arch[s.kind][0];
        if (a < 0) continue;
        const VegArchetype& A = eng.veg_arch_[size_t(a)];
        const float gh = std::max(A.garden_h, 0.05f);
        float sc = s.height / gh, ysq = 1.0f;
        if (s.width > 0.0f && A.garden_w > 0.0f) {      // a shrub: as wide as asked, as tall as asked
            sc = s.width / A.garden_w;
            ysq = glm::clamp((s.height / gh) / std::max(sc, 1e-3f), 0.4f, 2.5f);
        }
        const float h01 = std::fmod(std::abs(s.pos.x * 0.618f + s.pos.z * 0.414f), 1.0f) * 0.999f;
        VegInstance vi{};
        vi.pos_scale = glm::vec4(s.pos, sc);
        // (a tree in a planter is lit and shaped like the woods' trees - crown shading, air between its
        //  boughs, the seasons: a positive phase)
        const float phase = garden::phase_of(s.kind == garden::Tree, s.indoor, s.tone, h01);
        vi.rot_arch_phase = glm::vec4(s.yaw, float(a), phase, ysq);
        out.push_back(vi);
        ++n; ++per_kind[s.kind];
        if (log_each)
            log::infof("[garden] %s/%d at (%.2f, %.2f, %.2f) h %.2f w %.2f %s", garden::kind_name(s.kind), s.variant,
                       s.pos.x, s.pos.y, s.pos.z, s.height, s.width, s.indoor ? "in" : "out");
    }
    log::infof("[garden] %d plants: %d boxwood blocks, %d shrubs, %d grasses, %d trees, %d ficus, %d fiddle-leaf, %d monstera, %d snake plants, %d palms, %d lavenders",
               n, per_kind[0], per_kind[1], per_kind[2], per_kind[3], per_kind[4], per_kind[5], per_kind[6], per_kind[7], per_kind[8], per_kind[garden::Lavender]);
}

void TownLifeSys::garden_destroy() {
    delete eng.garden_;
    eng.garden_ = nullptr;
}

}  // namespace vibe
