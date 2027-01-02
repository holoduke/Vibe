// PEOPLE'S CAPSULES: the shade people give (2026-12-07). The rule, why, and its test: src/engine/people_caps.h
// (KEEP IN STEP: pc_occlusion is people_caps::occlusion). The capsules: scene.people_caps (two rows each: a.xyz r,
// b.xyz), 18 a person, scene.people_info.z people, a sphere round each in scene.people_cbound.
// Needs scene_ubo.glsl.
#ifndef VIBE_PEOPLE_CAPS_GLSL
#define VIBE_PEOPLE_CAPS_GLSL
#include "people_quality.glsl"

const int kPcCaps = 18;

// The share of the light from the hemisphere over (p, n) one capsule keeps off (cosine-weighted).
float pc_occlusion(vec3 p, vec3 n, vec3 a, vec3 b, float r) {
    vec3  ba = b - a;
    float t = clamp(dot(p + n * r - a, ba) / max(dot(ba, ba), 1e-8), 0.0, 1.0);
    vec3  di = a + ba * t - p;
    float l = max(length(di), 1e-5);
    float nl = dot(n, di) / l;
    float h = max(l / r, 1.002), h2 = h * h;
    float k2 = 1.0 - h2 * nl * nl;
    float res = max(nl, 0.0) / h2;
    if (k2 > 0.001) {
        float s = clamp(-nl * sqrt((h2 - 1.0) / max(1.0 - nl * nl, 1e-6)), -1.0, 1.0);
        res = nl * acos(s) - sqrt(k2 * (h2 - 1.0));
        res = res / h2 + atan(sqrt(k2 / (h2 - 1.0)));
        res *= 0.31830989;
    }
    return clamp(res, 0.0, 1.0);
}

// WHO COUNTS WHERE (2027-01-02; the rule and why: src/engine/people_caps.h tiles_of). The picture in tiles, each with the capsules whose reach
// covers any of it, of up to kPcNear people. Filled in people/people_caps.cpp NearRegion: KEEP IN STEP.
const int kPcNear = 24, kPcTilesX = 32, kPcTilesY = 18;
struct PcRegion {
    ivec4 grid;      // z: a tile's side in pixels, w: people
    vec4  caps[kPcNear * kPcCaps * 3];      // a capsule: a and its radius; b; its middle and the square of its reach
    uint  who[kPcTilesX * kPcTilesY];
    uint  part[kPcTilesX * kPcTilesY * kPcNear];
};
layout(set = 0, binding = 30, std430) readonly buffer PeopleNear { PcRegion pc_near[]; };

// What is left of the light of the place (sky, bounce, ambient) at (p, n) with the people near: 1 = nothing in
// the way. k: strength. A capsule further than 5 radii off (under 4 %) or behind the surface is not counted.
float people_caps_ambient(vec3 p, vec3 n, float k, bool floor_pixel, out float sole) {
    sole = 0.0;
    int   at = int(scene.people_info.z + 0.5) >> 6;
    ivec2 t = min(ivec2(gl_FragCoord.xy) / max(pc_near[at].grid.z, 1), ivec2(kPcTilesX - 1, kPcTilesY - 1));
    int   tile = t.y * kPcTilesX + t.x;
    float v = 1.0;
    for (uint who = pc_near[at].who[tile]; who != 0u; who &= who - 1u) {
        int q = findLSB(who);
        for (uint part = pc_near[at].part[tile * kPcNear + q]; part != 0u; part &= part - 1u) {
            int  i = findLSB(part), c = (q * kPcCaps + i) * 3;
            vec4 M = pc_near[at].caps[c + 2];
            vec3 far = p - M.xyz;
            bool near = dot(far, far) <= M.w, foot = floor_pixel && i >= 16;
            if (!near && !foot) continue;
            vec4 A = pc_near[at].caps[c], B = pc_near[at].caps[c + 1];
            // Last two capsules run from ankle to toe. Project onto the
            // receiver plane so the contact follows the stride on slopes.
            if (foot) {
                vec3 axis = B.xyz - A.xyz;
                vec3 flat_axis = axis - n * dot(axis,n);
                float s = clamp(dot(p - A.xyz, flat_axis) / max(dot(flat_axis,flat_axis),1e-6),0.0,1.0);
                vec3 delta = A.xyz + axis*s - p;
                float gap = dot(delta,n);
                float lateral = length(delta - n * gap);
                sole = max(sole, people_sole_weight(gap, lateral, A.w));
                if (!near) continue;
            }
            // (wholly behind the surface's plane: it gives nothing)
            if (max(dot(n, A.xyz - p), dot(n, B.xyz - p)) < -A.w) continue;
            v *= 1.0 - k * pc_occlusion(p, n, A.xyz, B.xyz, A.w);
        }
    }
    return v;
}

// A LAMP'S SHADOW FROM PEOPLE (2026-12-07, round two; the owner's "missing shadows" at the party at night). A lamp's
// shadow ray sees only the ten bodies in the ray-traced scene (vk_engine.h kRtBodies); everybody else let the lamps
// through - no arm on the chest, no dancer on the next, no shade on the floor at the feet. The capsules of the
// people who are NOT traced (scene.people_cbound[q].w < 0 marks a traced one - people/people_caps.cpp) shade the
// light from direction ld as a cone of half-angle `cone` (the lamp's size, softened): each capsule counts as the
// sphere at its point nearest the ray, the share of the cone it covers taken in closed form (two discs on the sky,
// the usual overlap ramp). Reaches at most kPcLampReach along the ray (contact shade, not long shadows).
// KEEP IN STEP: engine/people_caps.h cone_occlusion / light_left.
const float kPcLampReach = 3.0;
float pc_cone_occ(vec3 p, vec3 ld, float reach, vec3 a, vec3 b, float r, float cone, vec2 sc) {
    vec3  d2 = b - a, w0 = p - a;
    float e = max(dot(d2, d2), 1e-8), bb = dot(ld, d2), c = dot(ld, w0), f = dot(d2, w0);
    float den = e - bb * bb;
    float s = den > 1e-8 ? clamp((bb * f - c * e) / den, 0.0, reach) : 0.0;
    float t = (bb * s + f) / e;
    if (t < 0.0) { t = 0.0; s = clamp(-c, 0.0, reach); }
    else if (t > 1.0) { t = 1.0; s = clamp(bb - c, 0.0, reach); }
    vec3  w = a + d2 * t - p;
    float along = dot(w, ld);
    if (along <= 0.0 || along >= reach) return 0.0;
    float l2 = dot(w,w);
    if (l2 < (1.15*r)*(1.15*r) || people_miss_cone(l2, along, r, sc.x, sc.y)) return 0.0;
    float l = sqrt(l2);
    float ts = asin(clamp(r / l, 0.0, 1.0));
    float al = acos(clamp(along / l, -1.0, 1.0));
    float o = clamp((ts + cone - al) / (2.0 * min(ts, cone)), 0.0, 1.0) * min(1.0, (ts * ts) / (cone * cone));
    return o * (1.0 - smoothstep(reach * 0.6, reach, along));
}
// What is left of a lamp's light at p (toward the lamp ld, dist metres off; cone: its half-angle, radians), 0..1.
float people_caps_light(vec3 p, vec3 ld, float dist, float cone) {
    int   np = int(scene.people_info.z + 0.5) & 63;
    float reach = min(dist - 0.05, kPcLampReach);
    if (reach <= 0.05) return 1.0;
    vec2 sc = vec2(sin(cone), cos(cone));
    vec3  mid = p + ld * (reach * 0.5);
    float v = 1.0;
    for (int q = 0; q < np; ++q) {
        vec4 bs = scene.people_cbound[q];
        if (bs.w < 0.0 || distance(mid, bs.xyz) > bs.w + reach * 0.5 + 0.05) continue;
        for (int i = 0; i < kPcCaps; ++i) {
            vec4 A = scene.people_caps[(q * kPcCaps + i) * 2];
            vec4 B = scene.people_caps[(q * kPcCaps + i) * 2 + 1];
            v *= 1.0 - 0.9 * pc_cone_occ(p, ld, reach, A.xyz, B.xyz, A.w, cone, sc);
        }
    }
    return v;
}

// SNOW ON PEOPLE (2026-12-30): what fell on them - only while it falls and a little after, in patches; until then everybody out of doors
// in winter had white hair - and what clings to their legs from wading through it: thick at the boots, in crumbs up to a hand over the
// height it stood. lying: how much would lie there (snow_cover). The amounts: .w of the capsules' second rows (people/people_caps.cpp).
// (legs apart: his own body is over them, and the ray that asks whether it could snow there says no)
float people_snow(vec3 p, float lying, out float legs) {
    float fell = 0.0;
    legs = 0.0;
    for (int q = 0; q < (int(scene.people_info.z + 0.5) & 63); ++q) {
        vec4 bs = scene.people_cbound[q];
        vec3 d = p - bs.xyz;
        if (dot(d, d) > (abs(bs.w) + 0.15) * (abs(bs.w) + 0.15)) continue;
        fell = max(fell, scene.people_caps[(q * kPcCaps) * 2 + 1].w);
        for (int i = 14; i < 16; ++i) {
            vec4 B = scene.people_caps[(q * kPcCaps + i) * 2 + 1];
            if (B.w < 0.03) continue;
            vec3 a = scene.people_caps[(q * kPcCaps + i) * 2].xyz, ab = B.xyz - a;
            float l = length(ab), h = dot(p - a, ab) / max(l, 1e-3);
            vec3 off = p - a - ab / max(l, 1e-3) * h;
            float r2 = dot(off, off);
            if (h < -0.12 || r2 > (h > l - 0.06 ? 0.058 : 0.018)) continue;
            float up = l - h + 0.09;                                  // (m over the sole, along the leg)
            // (its own coordinates round the leg: the crumbs move with it)
            vec3 sx = normalize(cross(ab, vec3(0.31, 0.02, 0.95))), sz = normalize(cross(ab, sx));
            vec2 s = vec2(atan(dot(off, sx), dot(off, sz)) * 0.07 + float(i), up);
            float crumbs = 0.55 * tile_noise2(s, 26.0, vec2(3.0)) + 0.45 * tile_noise2(s, 70.0, vec2(9.0));
            float k = (1.25 * B.w + 0.12 - up) / 0.26;              // (1 at the boots of somebody in knee-deep snow .. 0 a hand over its top: it is thrown up)
            legs = max(legs, smoothstep(0.66, 0.90, crumbs + 0.40 * clamp(k, -1.0, 1.0)) * 0.95);
            legs = max(legs, 0.30 * smoothstep(-0.6, 0.8, k) * (0.5 + crumbs));      // (and a dusting between the crumbs)
        }
    }
    if (lying > 0.001) lying *= fell * smoothstep(0.35, 0.65, 0.35 * fell + 0.65 * tile_noise2(p.xz + p.y * 0.7, 38.0, vec2(5.0)));
    return lying;
}
#endif
