#ifndef VIBE_NEAR_GROUND_GLSL
#define VIBE_NEAR_GROUND_GLSL
// RGB8 UNORM, 12.12 fixed point in metres from -64. Keep in step with
// engine/near_ground.h. Row zero stores the origin and marker as raw bytes.
float near_ground_height(vec3 rgb) {
    return dot(rgb,vec3(255.*16.,255./16.,255./4096.))-64.;
}
// The height between the samples, `cell` = metres from the window's origin: the DECODED heights are blended. The sampler blends the
// packed bytes, too coarsely for that: the height jumped by a hand to a metre wherever the top byte turns over, every 16 m of height
// (2026-12-30: a sawtooth across a boulder's foot; the water's bed had it on 2026-12-05). near_ground_height of a filtered read is wrong.
float near_ground_linear(sampler2D ground, vec2 cell) {
    vec2  b = floor(cell), f = cell - b;
    ivec2 i = ivec2(b);
    vec4  h = vec4(near_ground_height(texelFetch(ground, i, 0).rgb), near_ground_height(texelFetch(ground, i + ivec2(1, 0), 0).rgb),
                   near_ground_height(texelFetch(ground, i + ivec2(0, 1), 0).rgb), near_ground_height(texelFetch(ground, i + ivec2(1, 1), 0).rgb));
    return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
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
// THE TREES in the cut mask (engine/near_ground.h foot, wood): x the tree's foot, 1 at the stem; y how much of the sky the crowns
// take there, 0 open .. 1 deep in a wood; z the conifers' share of them; w the mask with the trees taken out of it (their ground is
// open ground). Each byte is read for itself: between a foot and the grass beside it the sampler blended through every other meaning.
vec4 near_trees1(float a) {
    float v = floor(a * 255.0 + 0.5);
    if (v > 240.5 && v < 254.5) { bool p = v < 247.5; return vec4(0.0, ((p ? 248.0 : 255.0) - v) * (p ? vec2(1.0) : vec2(1.0, 0.0)) / 7.0, 1.0); }
    if (v > 0.5 && v < 62.5) {      // (near_ground.h under: the crown a foot stands for runs out with it)
        float s = 1.0 - (v - 1.0) / 62.0, c = min(0.8 * s + 0.56 * smoothstep(0.55, 0.75, s), 1.0);
        return vec4(s, c, mod(v, 2.0) < 0.5 ? c : 0.0, 1.0);
    }
    return vec4(0.0, 0.0, 0.0, a);
}
vec4 near_trees(sampler2D ground, vec2 cell) {
    vec2 b = floor(cell), f = cell - b;
    vec4 g = textureGather(ground, (b + 1.0) / vec2(textureSize(ground, 0)), 3);
    if (g.x == 1.0 && g == g.xxxx) return vec4(0.0, 0.0, 0.0, 1.0);
    vec4 r = mix(mix(near_trees1(g.w), near_trees1(g.z), f.x), mix(near_trees1(g.x), near_trees1(g.y), f.x), f.y);
    r.z /= max(r.y, 1e-3);
    return r;
}
bool near_lawn(sampler2D ground, vec2 cell) {
    if (!g_nf_lawns) return false;
    return near_planted(texelFetch(ground, ivec2(floor(cell + 0.5)), 0).a);
}
#endif
