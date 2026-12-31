// THE AIR BETWEEN THE BOUGHS OF A CROWN OF LEAF CARDS (veg.vert; its noise also shades the crown: cube.frag).
// A crown is hundreds of sprays laid over each other: every one has gaps, but together they close into one solid shape - from a distance a smooth
// green ball with a clean edge against the sky. A real crown is boughs with air between them. This carves that air out: a 3-D pattern at bough
// (~1.6 m) and clump (~0.5 m) scale, fixed in the world.
// A WHOLE SPRAY AT A TIME (2026-12-30, the owner: "groups of leaves are solid blobs with hard edges"): the pattern was cut per pixel, so a smooth round
// rim ran straight through the leaves, as if by scissors. Now a spray that GROWS in a pocket is left out (its four corners become one point) and the
// rim of a pocket is the leaves' own. The point is the spray's root at rest (before the wind: the pockets do not swim), the same in every pass. The far
// cards are baked with the same rule: veg_impostor.cpp - keep in step.
float veg_void_hash(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
float veg_void_noise(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(veg_void_hash(i),                 veg_void_hash(i + vec3(1, 0, 0)), f.x),
                   mix(veg_void_hash(i + vec3(0, 1, 0)), veg_void_hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(veg_void_hash(i + vec3(0, 0, 1)), veg_void_hash(i + vec3(1, 0, 1)), f.x),
                   mix(veg_void_hash(i + vec3(0, 1, 1)), veg_void_hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
const float kVegVoidCut = 0.435;
// `air`: the two fields there. The crown's light and dark come from them too (cube.frag, once a spray and not once a pixel); the depth pass does not
// ask for them (`shading` false: the second is only made where it decides).
bool veg_spray_void(vec3 root, bool shading, out vec2 air) {
    air = vec2(veg_void_noise(root * 0.62 + 11.0), 0.5);
    if (!shading && air.x * 0.60 >= kVegVoidCut) return false;      // (the second field only adds)
    air.y = veg_void_noise(root * 2.0 + 3.0);
    return air.x * 0.60 + air.y * 0.40 < kVegVoidCut;
}

// The foliage sheets' cells: the odd ones are needle trees', but for 7 - the shrubs' leaves (tools/foliage/make_leaf_sprays.py).
bool veg_needle_cell(float cell) { return mod(floor(cell), 2.0) > 0.5 && floor(cell) != 7.0; }
// A leaf card in winter shows its bare twig (veg.vert picks it, veg_leaf.glsl veg_twig draws it): the mark on the card's number, and the share of the cards.
const float kVegTwig = 64.0, kTwigShare = 0.62;
