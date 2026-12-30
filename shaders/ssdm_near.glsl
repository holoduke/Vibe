// ssdm_near.glsl - how far the ground is raised near the eye (2026-12-30). One rule for the pass that raises it (ssdm_ground.frag), the
// light on it (terrain_rm_main_light.glsl), the shapes marched in its place (terrain_rm_heightfield.glsl gnd_near_share) and the stones
// that stand on it (tuft_place.comp).
#ifndef SSDM_NEAR_GLSL
#define SSDM_NEAR_GLSL
// The share of the relief the displacement does itself. Close by it would move a pixel far across the screen - a stone's side, a few
// pixels of colour, drawn out over forty -, so it is turned down there. near_r: 6 pixels (the most it should move one) / the
// pixels the tallest relief would.
float ssdm_near_s(float near_r) { return clamp(near_r, 0.0, 1.0) * smoothstep(0.10, 0.30, near_r); }
// How much of its height the ground at normal n is then raised by, straight along n, seen from the direction v (toward the eye).
// The other game leans the direction toward the line of sight instead, n' = normalize(mix(dot(n, v) * v, n, s)): the picture is the
// same, but the part along the line of sight moves nothing on the screen and still brings the depth forward by up to 20 cm, from one
// row of pixels to the next by another amount - and cut the feet of the grass into combs and hid the small stones behind ground
// nobody saw raised. That part is left out here: what moves on the screen is raised, what does not is not.
float ssdm_near_rise(vec3 n, vec3 v, float near_r) {
    float s = ssdm_near_s(near_r), c = dot(n, v), a = (1.0 - s) * max(c, 0.05);
    return s / sqrt(max(a * a + s * s + 2.0 * a * s * c, 1e-6));
}
#endif
