#ifndef VIBE_NEAR_GROUND_GLSL
#define VIBE_NEAR_GROUND_GLSL
// RGB8 UNORM, 12.12 fixed point in metres from -64. Keep in step with
// engine/near_ground.h. Row zero stores the origin and marker as raw bytes.
float near_ground_height(vec3 rgb) {
    return dot(rgb,vec3(255.*16.,255./16.,255./4096.))-64.;
}
bool g_nf_lawns = false;
bool near_ground_marker(vec4 marker) {
    bool ok = all(lessThan(abs(marker.rgb * 255.0 - vec3(77,123,201)), vec3(0.5)));
    g_nf_lawns = ok && marker.a > 0.5;
    return ok;
}
// Read the actual byte. Linear filtering between a cut and wild grass
// would tag a thin strip of every paved edge as a lawn.
bool near_planted(float alpha) { return abs(alpha * 255.0 - 221.0) < 0.5; }
// KEPT GROUND, 0..1 (engine/kept_ground.h: beside roads, between buildings): the lowest three bits of the packed height.
// `cell` = metres from the window's origin; one gather, blended here (the sampler would blend the packed bytes).
float near_kept(sampler2D ground, vec2 cell) {
    vec2 b = floor(cell), f = cell - b;
    vec4 g = textureGather(ground, (b + 1.0) / vec2(textureSize(ground, 0)), 2);
    g = mod(floor(g * 255.0 + 0.5), 8.0) * (1.0 / 7.0);
    return mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y);
}
// A ROAD'S VERGE (engine/near_ground.h verge): 0..1 from its gravel to its outer edge, -1 elsewhere. `a` = the cut mask there.
float near_verge(float a, float kept) {
    float v = a * 255.0;
    return kept > 0.9 && v > 62.0 && v < 102.0 ? clamp((v - 64.0) / 36.0, 0.0, 1.0) : -1.0;
}
// ... what a mower leaves standing beside it: paving, a wall, a verge.
bool near_unmown(float a) { return a < 0.5 / 255.0 || (a > 62.0 / 255.0 && a < 102.0 / 255.0); }
bool near_lawn(sampler2D ground, vec2 cell) {
    if (!g_nf_lawns) return false;
    return near_planted(texelFetch(ground, ivec2(floor(cell + 0.5)), 0).a);
}
#endif
