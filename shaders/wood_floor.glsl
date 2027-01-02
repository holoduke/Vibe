#ifndef VIBE_WOOD_FLOOR_GLSL
#define VIBE_WOOD_FLOOR_GLSL
// THE FLOOR OF A WOOD (2026-12-30): under the crowns lies what falls from them - leaves, needles, twigs - and moss, and the
// grass grows in the gaps. One rule for all who ask: the ground's material (terrain_rm_main_ground.glsl), the turf and the
// tufts (tuft_place.comp: none stands where the floor is litter) and the pieces that lie on it.
//   cover  how much of the sky the crowns over the place take (the home tile's cover picture; elsewhere near_trees)
//   foot   the tree's foot, 1 at the stem
//   n      the pockets: crowd_noise / rm_field_noise of wood_floor_at(xz), one field for all
vec2 wood_floor_at(vec2 xz) { return xz * 0.27 + 7.13; }
float wood_floor(float cover, float foot, float n) {
    // (the foot's border wanders as the crowns' does: a tree by itself stood on a round mat)
    // (and only where crowns close is it all leaves: under one tree in a meadow the grass comes through - 2027-01-02, each had a
    //  red-brown disc of its own from the air)
    return max(smoothstep(0.25, 0.60, cover + 0.30 * n * smoothstep(0.02, 0.2, cover)),
               smoothstep(0.10, 0.62, foot + 0.34 * n * smoothstep(0.02, 0.3, foot) * (1.0 - smoothstep(0.6, 0.9, foot))) * mix(0.60, 1.0, smoothstep(0.30, 0.75, cover)));
}
// Where the needles lie, between the leaves: 1 needles. `pine` = the conifers' share of the crowns there.
bool wood_needles(float pine, float n) { return pine + 0.45 * n > 0.5; }
// THE DRIFTS: what has fallen lies in low heaps half a metre to a metre across. x = their height 0..1, yz = its slope a metre.
// One formula for the displaced and marched ground, its normal, and the loose pieces, which lie on it.
const float kDriftH = 0.032;      // metres
vec3 litter_drift(vec2 p) {
    vec3 r = vec3(0.5, 0.0, 0.0);
    float a = 0.25, k = 4.9;
    vec2 ax = vec2(1.0, 0.0);
    for (int i = 0; i < 3; ++i) {
        vec2 az = vec2(-ax.y, ax.x);
        float u = dot(p, ax) * k + 1.7 * float(i), v = dot(p, az) * k + 0.6;
        r += a * vec3(sin(u) * sin(v), (cos(u) * sin(v) * ax + sin(u) * cos(v) * az) * k);
        a *= 0.58; k *= 1.93; ax = vec2(0.8 * ax.x - 0.6 * ax.y, 0.6 * ax.x + 0.8 * ax.y);
    }
    return r;
}
#endif
