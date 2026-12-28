// THE GROUND ROUND A STONE (2026-12-13, round 2 of THE STONE CARPET - the owner: "make them blend better with nature").
// A stone lying in the ground darkens the soil round its foot: the sky is half hidden there and the soil is damp and
// sheltered. The traced occlusion rays cannot see it (the carpet's stones are not in the ray-traced scene) and the
// people's floor shade is for people only. Here, as people_ao.glsl does for faces: from the depth picture round a
// GROUND pixel (material 3), 8 taps in a disc of kGcaRadius on screen, each the share of the hemisphere over (P, N) its
// point takes - counted only where the tap is a solid mesh's pixel (material 1, not leaves: the stones, the kit's rocks,
// a wall's foot; the grass is not an occluder, nor the ground's own relief), faded out past the radius. The disc turns
// every frame (the temporal filter averages it). Within 30 m, where the disc is 2 pixels or more.
// Needs u_depth, u_gbuffer0/1, pc.inv_vp / prev_vp, scene, dz_std / dz_buf, pao_ign (people_ao.glsl).
#ifndef VIBE_GROUND_CONTACT_AO_GLSL
#define VIBE_GROUND_CONTACT_AO_GLSL

const float kGcaRadius = 0.24;     // m: a pebble's ring to a big stone's skirt (stoneblend round 2: 0.24, was 0.16 - a skirt of shade round a big stone, the soil heaped and damp at its foot)
const int   kGcaTaps   = 8;

float ground_contact_ao(vec3 P, vec3 N, vec2 uv) {
    float gca_leaf = (scene.rm_perf.flags & 262144) != 0 ? 0.17 : 0.83;      // (VIBE_NO_STONE_SKY=1: round 2 of the stone carpet as it was)
    float gr = gca_leaf > 0.5 ? kGcaRadius : 0.16;
    vec3  V = normalize(scene.camera_pos.xyz - P);
    vec3  side = normalize(cross(V, abs(V.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec4  c0 = pc.prev_vp * vec4(P, 1.0), c1 = pc.prev_vp * vec4(P + side * gr, 1.0);
    if (c0.w <= 1e-3 || c1.w <= 1e-3) return 1.0;
    float rpx = length((c1.xy / c1.w - c0.xy / c0.w) * 0.5 * scene.viewport.xy);
    if (rpx < 2.0) return 1.0;
    rpx = min(rpx, 64.0);
    float f   = float(scene.rt_flags.w & 63);
    float rot = 6.2831853 * pao_ign(gl_FragCoord.xy, f * 4.1231);
    float jit = pao_ign(gl_FragCoord.xy + 31.0, f * 2.718 + 3.0);
    // (stoneblend, 2026-12-13: the debris' pebbles, grit and stones are written as "bark" - 1/3 - and were left out; now only
    //  the leaves are. VIBE_NO_STONE_SKY=1: as before)
    float occ = 0.0;
    for (int i = 0; i < kGcaTaps; ++i) {
        float t = (float(i) + jit) / float(kGcaTaps);
        float a = rot + float(i) * 2.3999632;
        vec2  suv = uv + vec2(cos(a), sin(a)) * (rpx * sqrt(t)) / scene.viewport.xy;
        if (any(lessThan(suv, vec2(0.0))) || any(greaterThan(suv, vec2(1.0)))) continue;
        // Classify and reconstruct the same texel. Interpolating a
        // material ID or the depth of a silhouette creates false contact.
        ivec2 q = min(ivec2(suv * scene.viewport.xy), textureSize(u_depth, 0) - 1);
        if (int(texelFetch(u_gbuffer0, q, 0).a * 255.0 + 0.5) != 1) continue;
        if (texelFetch(u_gbuffer1, q, 0).a > gca_leaf) continue;
        float z_buf = texelFetch(u_depth, q, 0).r;
        if (dz_std(z_buf) >= 0.9999999) continue;
        vec2 centre = (vec2(q) + 0.5) * scene.viewport.zw;
        vec4 w4 = pc.inv_vp * vec4(centre * 2.0 - 1.0, z_buf, 1.0);
        vec3  v  = w4.xyz / w4.w - P;
        float l  = length(v);
        if (l < 1e-4) continue;
        float c = dot(v, N) / l;
        occ += max(c - 0.05, 0.0) * (1.0 - smoothstep(gr * 0.6, gr * 1.4, l));
    }
    // (2026-12-28: 2.0 and down to 0.45 - with 3.4 and 0.22 every pebble had a black ring round it, as if drawn; the sun's side of the
    //  shade is stone_sun's now, contact_shadow.glsl)
    occ *= 2.0 / float(kGcaTaps);
    return clamp(1.0 - occ, 0.45, 1.0);
}

#endif
