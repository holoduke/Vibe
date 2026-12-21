#ifndef VIBE_LIGHTING_BUDGET_GLSL
#define VIBE_LIGHTING_BUDGET_GLSL

// Pure budget rules shared by the tracing and resolving stages. Also compiled
// in tests/test_light_vis_rule.cpp. The caller retains the user's lower cap.

// Only the wide search for the penumbra can stop early. A visibility ray
// grazing a nearby caster still has to see the building behind it. Hits
// can terminate the ray as usual, including hits on the nearby caster.
const float kMeshSunRange = 200.0f;
float mesh_blocker_reach(float camera_distance, float tower_reach) {
    return max(tower_reach, min(kMeshSunRange, max(30.0f, camera_distance * 4.0f)));
}
float mesh_sun_reach(float tower_reach) {
    return max(tower_reach, kMeshSunRange);
}

int canopy_blockers(int n, float range) {
    return range > 40.0 ? min(n, range > 85.0 ? 1 : 2) : n;
}
int canopy_shadows(int n, float range) {
    return range > 55.0 ? min(n, range > 155.0 ? 1 : 2) : n;
}
int canopy_indirect(int n, float range) {
    return range > 24.0 ? min(n, range > 40.0 ? 1 : range > 32.0 ? 2 : 4) : n;
}
bool clear_cone_turn(int x, int y, int frame) {
    return (((x >> 3) ^ (y >> 3) ^ (frame >> 2)) & 1) == 0;
}
// A blocker distance found on an earlier visit stands in for the wide search
// on three visits in four. A traced pixel is visited every four frames, so
// each 8x8 block searches afresh every sixteen. Without Ray Reconstruction the
// search's rays are tied to the place, so a new search of a still scene finds
// the same distance; only a moving caster's penumbra width can lag. The
// carried distance never shortens the shadow rays (dl_vis.glsl kShadowTMax),
// and after a camera cut or a sun move the engine holds the bit off for 16
// frames (light_vis_rule.h settle_blocker_reuse).
bool blocker_reuse_turn(int x, int y, int frame) {
    return ((((x >> 3) + 2 * (y >> 3)) + (frame >> 2)) & 3) != 0;
}
// A carried distance is used only when it is a real one. The record holds
// 60 km for "nothing found", and a join of that with a hit is neither.
bool blocker_reusable(float shadow, float distance, float reach) {
    return shadow >= 0.0 && distance > 0.0 && distance <= reach;
}

// Only calm cells can lengthen their refresh interval. Leave short user
// periods alone. Odd periods visit every direction in the 32-frame sequence.
uint indirect_period(int flags, float dist, bool adaptive, bool calm) {
    uint period = uint(max((flags >> 24) & 127, 5));
    if ((flags & 8192) == 0) return period;
    if (!calm) return 17u;
    if (!adaptive || dist <= 100.0 || period < 65u) return period;
    return max(period, dist > 240.0 ? 127u : 97u);
}

// A lamp's slot is meaningful only if the CPU found an identical position
// and intensity in consecutive frames. Zero means no reusable observation.
int lamp_tag(int slot, int frame) { return 1 + slot + 24 * (frame & 3); }
bool lamp_cacheable(int slot, uint stable, int count, int picked) {
    return count == 1 && picked < 0 && slot >= 0 && slot < 24 &&
           (stable & (1u << uint(slot))) != 0u;
}
bool lamp_settled(float frames, float least, float filtered, float weight) {
    return frames >= 6.0 && least >= 0.999 && filtered >= 0.999 && weight >= 2.5;
}

// Only reuse a fully open hemisphere, never a partial occlusion or bent normal.
bool canopy_open_ao(float range, float openness, float bent_sq) {
    return range > 130.0 && openness == 1.0 && bent_sq < 1e-6;
}
int canopy_far_samples(bool adaptive, bool canopy, float dist, float range) {
    return adaptive && (dist > 110.0 || (canopy && range > 75.0)) ? 2 : 4;
}
#endif
