// noise_table.glsl - value noise from a table of its cells' numbers (engine/noise_table.h: why, and what it is not for). One gather in
// place of forty instructions a call: for patterns that only the picture needs.
#ifndef VIBE_NOISE_TABLE_GLSL
#define VIBE_NOISE_TABLE_GLSL
layout(set = 0, binding = 92) uniform sampler2D u_noise_table;
const float kNoiseSide = 512.0;
// x the noise 0 .. 1, yz its slope a cell: road_field.glsl noised.
vec3 noised_t(vec2 p) {
    vec2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
    vec4 g = textureGather(u_noise_table, (i + 1.0) / kNoiseSide, 0);      // (x up left, y up right, z down right, w down left)
    float bx = g.z - g.w, cy = g.x - g.w, k = g.y - g.z - g.x + g.w;
    return vec3(g.w + bx * u.x + cy * u.y + k * u.x * u.y, 6.0 * f * (1.0 - f) * (vec2(bx, cy) + k * u.yx));
}
float noise2_t(vec2 p) { return noised_t(p).x; }
#endif
