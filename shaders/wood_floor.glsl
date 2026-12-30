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
    return max(smoothstep(0.20, 0.44, cover + 0.30 * n * smoothstep(0.02, 0.2, cover)), smoothstep(0.08, 0.55, foot));
}
// Where the needles lie, between the leaves: 1 needles. `pine` = the conifers' share of the crowns there.
bool wood_needles(float pine, float n) { return pine + 0.45 * n > 0.5; }
#endif
