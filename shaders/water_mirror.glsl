// water_mirror.glsl - the water mirrors the picture itself (2026-12-29, the owner: "I don't see reflection of the terrain far away in
// the river"). Binding 89 holds the last frame's finished picture (the upscaler's output: whole, clean, before the tone curve), the
// depth pre-pass and the hit record say how far everything in it stands. A mirrored ray that stays in the picture is followed across
// it, and where it goes behind what is drawn there, that place's own colour is the reflection: a hill two kilometres off, the layers
// of a river's wall, leaves, a lit window - which the rays beside it (the stored heights, 500 m round the eye; the ray-tracing scene,
// one colour an object) do not have. Those still answer for what stands outside the picture.
// scene.water_mirror: x 1 = the picture may be read; y which of the two it is in, + 2 = the land's heights are there; zw the corner of
// those (vk_engine/water/water_mirror.cpp).
layout(set = 0, binding = 89) uniform sampler2D u_last_view[2];
layout(set = 0, binding = 90) uniform sampler2D u_mirror_land;      // metres, every 16 m, 4 km each way of the eye
const float kMirrorLandN = 512.0, kMirrorLandStep = 16.0;
float wm_land(vec2 p) {
    vec2 uv = ((p - scene.water_mirror.zw) / kMirrorLandStep + 0.5) / kMirrorLandN;
    return scene.water_mirror.y > 1.5 && all(greaterThan(uv, vec2(0.002))) && all(lessThan(uv, vec2(0.998))) ? textureLod(u_mirror_land, uv, 0.0).r : -1e9;
}

const float kMirrorReach = 14000.0;      // = raymarchReflectHM's
struct MirrorView { float a, b; vec2 k; vec2 size; };      // the buffer's depth = a + b / w; ndc * k = the ray's slope; the picture's pixels
MirrorView wm_view() {
    vec3 r0 = vec3(pc.mvp[0][0], pc.mvp[1][0], pc.mvp[2][0]), r1 = vec3(pc.mvp[0][1], pc.mvp[1][1], pc.mvp[2][1]);
    vec3 r2 = vec3(pc.mvp[0][2], pc.mvp[1][2], pc.mvp[2][2]), r3 = vec3(pc.mvp[0][3], pc.mvp[1][3], pc.mvp[2][3]);
    MirrorView v;
    v.a = dot(r2, r3) / dot(r3, r3);
    v.b = pc.mvp[3][2] - v.a * pc.mvp[3][3];
    v.k = 1.0 / vec2(length(r0), length(r1));
    v.size = 1.0 / scene.viewport.zw;
    return v;
}
// How far along the view axis what is drawn at a place of the picture stands. 1e9: the sky.
float wm_depth(MirrorView v, vec2 ndc) {
    ivec2 px = ivec2(clamp((ndc * 0.5 + 0.5) * v.size, vec2(0.0), v.size - 1.0));
    // (the stop depth: with the grass and the small plants, where the hit record has no ground)
    float z = (int(pc.grass_params.w) & 4) != 0 ? texelFetch(u_stop_depth, px, 0).r : texelFetch(u_prepass_depth, px, 0).r;
    if (dz_std(z) < 0.9999999) return v.b / (z - v.a);
    vec4 r = imageLoad(u_water_hit, px);      // (the land past the patches is in the hit record alone; the water's own records are no ground)
    if (r.y < 2.9) return 1e9;
    vec2 s = ndc * v.k;
    return r.x / sqrt(1.0 + dot(s, s));
}
// 1 inside the picture, 0 at its edges: there the rays take over.
float wm_inside(vec2 ndc) {
    vec2 e = 1.0 - abs(ndc);
    return smoothstep(0.0, 0.16, e.x) * smoothstep(0.0, 0.16, e.y);
}
// The colour of a place in the world as the last frame drew it.
vec3 wm_colour(vec3 p, out float k) {
    vec4 c = pc.prev_mvp * vec4(p, 1.0);
    vec2 ndc = c.xy / max(c.w, 1e-3);
    k = c.w > 0.1 ? wm_inside(ndc) : 0.0;
    vec2 uv = ndc * 0.5 + 0.5;
    vec3 col = (int(scene.water_mirror.y) & 1) != 0 ? textureLod(u_last_view[1], uv, 0.0).rgb : textureLod(u_last_view[0], uv, 0.0).rgb;
    return clamp(col, vec3(0.0), vec3(48.0));
}
// Follow the ray across the picture: its length to what it meets; -1: it cannot be told (it left the picture, or went behind something
// near); -2: it came out into open sky, seen all the way.
// Equal steps in the picture, short ones first (the bank stands right behind the water), then the crossing is halved down to a pixel.
// No random start: the same ray gives the same answer every frame.
float wm_march(MirrorView v, vec3 ro, vec3 rd, float lod) {
    vec4 c0 = pc.mvp * vec4(ro, 1.0), d = pc.mvp * vec4(rd, 0.0);
    if (c0.w < 0.1) return -1.0;
    float t1 = kMirrorReach;
    if (d.w < 0.0) t1 = min(t1, (c0.w - 0.1) / -d.w);
    vec4 a = vec4(c0.w - c0.x, c0.w + c0.x, c0.w - c0.y, c0.w + c0.y), b = vec4(d.w - d.x, d.w + d.x, d.w - d.y, d.w + d.y);
    for (int i = 0; i < 4; ++i) if (b[i] < 0.0) t1 = min(t1, a[i] / -b[i]);
    if (t1 <= 0.0) return -1.0;
    vec4 c1 = c0 + d * t1;
    vec2 s0 = c0.xy / c0.w, s1 = c1.xy / c1.w;
    float i0 = 1.0 / c0.w, i1 = 1.0 / c1.w;
    float len = length((s1 - s0) * 0.5 * v.size);      // (pixels)
    if (len < 1.5) return -1.0;
    int n = int(clamp(len * mix(0.14, 0.07, lod), 8.0, mix(36.0, 14.0, lod)));
    float w_prev = c0.w, lo = 0.0, hi = 0.0;
    bool hidden = false;
    int bis = -1;
    RM_ONE_COPY for (int i = 1; i <= n + 5; ++i) {
        float x = float(i) / float(n);
        float s = bis >= 0 ? 0.5 * (lo + hi) : x * mix(0.35, 1.0, x);
        float w = 1.0 / mix(i0, i1, s), z = wm_depth(v, mix(s0, s1, s));
        bool behind = w > z, near = z < w_prev * 0.95 - 0.5;      // (near: something that stands in front of the ray, not on its way)
        if (bis >= 0) {
            if (behind && !near) hi = s; else lo = s;
            if (++bis >= 5) break;
            continue;
        }
        if (i > n) break;
        if (behind && !near) { hi = s; bis = 0; continue; }
        hidden = behind;
        lo = s;
        if (!behind) w_prev = w;
    }
    if (hi > 0.0) return t1 * hi * i1 / mix(i0, i1, hi);
    return !hidden && t1 >= kMirrorReach ? -2.0 : -1.0;
}
