#include "engine/vk_engine/internal.h"

#include <algorithm>
#include <cmath>

namespace vibe {

// A PAVED PLACE IS SOLID (2026-12-01, the owner: "in the parking lot of the hospital I am walking inside
// the concrete"). The tower's and the hospital's plots are levelled 45 cm under their paving
// (terrain.h kTowerGround) and the paving is a drawn slab from 0.7 m down to its top (asphalt +0.06,
// pavers +0.16 / +0.20: make_tower.py / make_hospital.py DEEP, ASPH, WALK). Its `pad` lines told the
// cars (car_ground), the people and the ragdolls (people_ground) where it lies - but the player and
// the physics world stand only on the terrain and the colliders, and the slabs had none: the player
// walked on the terrain 51 - 65 cm under the drawn top, a crate or a bolt fell through to it. So
// every level pad is a solid box as well: from kPaveDeep under the place's origin up to its top, cut
// into tiles of at most 32 m (a box goes to the physics cell of its middle - static_cells.h - and a
// body on it asks for the cells within 24 m of it), into world_.aabbs: the player's colliders and the
// static cells. A sloping pad (h0 != h1) is a ramp, not a box: left as it was. The car's obstacle set
// leaves such floors out (jeep.cpp jeep_feed_world), its wheels have the pad in the ground patch.
// The same for the service station, the officers' houses and the airfield (its slabs lie on a dip of
// 0.4 m: airfield.h kDip; into its own streamed colliders, airfield_colliders). `deep`: the box's
// foot under `base` (the drawn slabs reach 0.7 m down; the station's terrain is at its level).
int paved_colliders(std::vector<collision::AABB>& out, glm::vec3 base, float x0, float z0, float x1, float z1, float h0, float h1, float deep) {
    if (std::abs(h1 - h0) > 1e-3f || x1 - x0 < 0.5f || z1 - z0 < 0.5f) return 0;
    const int nx = int(std::ceil((x1 - x0) / 32.0f)), nz = int(std::ceil((z1 - z0) / 32.0f));
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float ax = x0 + (x1 - x0) * float(i) / float(nx), bx = x0 + (x1 - x0) * float(i + 1) / float(nx);
            const float az = z0 + (z1 - z0) * float(j) / float(nz), bz = z0 + (z1 - z0) * float(j + 1) / float(nz);
            out.push_back({ base + glm::vec3(ax, deep, az), base + glm::vec3(bx, h0, bz) });
        }
    return nx * nz;
}
} // namespace vibe
