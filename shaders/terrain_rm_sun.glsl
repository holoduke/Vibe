#include "leaf_shadow.glsl"
// ---- The sun's shadow on the ground, as two functions ----
// They are called for every pixel by the full pass, or - settings: 'sun shadows at low
// resolution' - once per block of pixels by the low-resolution build, whose results the full
// pass then reads back (main: u_shade_lo). Both return 0 lit .. 1 shadowed.
// Terrain self-shadow: the walk over the baked heights, then the FBM march.
float rm_self_shadow_base(vec3 pos, vec3 nor, vec3 sunDir) {
    float self_shadow = 1.0;
    {
        float lit_g = 1.0;
#ifndef VIBE_WATER
        // (at home calcShadow walks the same baked heights itself now - this walk only for
        //  receivers outside it whose ray crosses the home tile, and for the comparison bit)
        if (distance(pos, scene.camera_pos.xyz) < 220.0 &&
            (RMDBG(16384) || any(greaterThan(abs(pos.xz), vec2(kHeightmapSide * 0.5 - 2.0))))) {
            float tg = 0.10;
            float g_top = terrainMaxHeight();
            for (int i = 0; i < 30; ++i) {
                vec3 q = pos + sunDir * tg;
                if (q.y > g_top) break;
                if (any(greaterThan(abs(q.xz), vec2(kHeightmapSide * 0.5 - 2.0)))) break;
                float hg = q.y - meshHeight(q.xz);
                lit_g = min(lit_g, smoothstep(-(0.10 + 0.02 * tg), -(0.02 + 0.004 * tg), hg));
                if (lit_g < 0.01) break;
                tg *= (i < 14) ? 1.5 : 1.22;
            }
        }
#endif /* ! VIBE_WATER */
        // The FBM self-shadow march (the most expensive part of terrain
        // shading) only where the heightmap walk left the point lit.
        self_shadow = 1.0 - lit_g;
        if (lit_g > 0.01)
            self_shadow = max(self_shadow, 1.0 - calcShadow(pos + nor * 0.05, sunDir, false));
    }
    return self_shadow;
}
// Match the receiver in dl_vis.glsl. A fixed angular radius already makes
// the penumbra wider with distance. A 6x cone scattered lattice shadows
// across metres of ground, especially with just one sample under RR.
// One reach per receiver, shared by the blocker and penumbra samples.
float g_rm_sun_reach = 100.0;
float rm_sun_radius(float softness, float blocker) { return sl_sun_penumbra(softness, blocker); }      // (surface_light.glsl: one cone with dl_vis.glsl)
#ifdef RM_QUAD_SHARE
// [forest 2026-12-05] THE SUN'S SHADOW RAYS SHARED IN 2 x 2 QUADS (the FSR / native path; scene.render_budget.z bit
// 32, setting `terrain_quad_share`, light_port.cpp). Without Ray Reconstruction the soft shadow below takes
// 4 blocker rays and up to 8 shadow rays a pixel with a seed fixed to the ground (no temporal denoiser to average
// fewer): through the leaf cards of a wood that was 9 of the ground pass's 11 ms (1280 x 720, the densest cell).
// Here each pixel of a quad traces one quarter of that set - blocker ray q and shadow rays q, q+4, .. - and the
// four quarters are handed round with quad broadcasts, so every pixel still gets the whole set's answer, traced
// from four places one pixel apart (a 2 x 2 box over the shadow; the seed's cell is 2 - 4 pixels wide, so the
// four usually ARE one set split in four). A quarter whose pixel lies on another surface (view distance off by
// more than 20 % - a ridge's edge against the land behind; 4 % failed every vertical pair beyond some 40 m at the
// eye's grazing angle) or wants no rays is traced by the pixel itself. No history, no lag: it is this frame's rays.
// Used only when the four lanes are all here (rm_quad_share_on's ballot) - else the pixel traces all, as before.
bool rm_quad_lone();      // (below)
bool rm_quad_share_on() {
    if ((scene.rt_flags.x & 2) != 0 || (int(scene.render_budget.z) & 32) == 0) return false;
    uvec4 b = subgroupBallot(true);
    uint id = gl_SubgroupInvocationID & ~3u;
    return ((b[id >> 5u] >> (id & 31u)) & 15u) == 15u;      // (the same answer in all four lanes of a quad)
}
// Blocker ray i of the set (the PCSS search: what is toward the sun, how far); -1: nothing.
float rm_blocker_ray(vec3 origin, uvec3 seed_base, int i, float base_softness, vec3 tan_u, vec3 tan_v, vec3 sunDir) {
    float br1 = rmRand(seed_base + uvec3(i, 91u, 13u));
    float br2 = rmRand(seed_base + uvec3(i, 19u, 71u));
    float r   = sqrt(br1) * base_softness * 1.5;
    float ph  = 6.28318530718 * br2;
    vec3 d    = normalize(sunDir + (cos(ph) * tan_u + sin(ph) * tan_v) * r);
    float t_b;
    return closest_hit_no_terrain(origin, d, g_rm_sun_reach, t_b) ? t_b : -1.0;
}
// The shadow rays q, q+4, q+8 .. of the N_s stratified set: x = their blocked sum, yzw = the light let by.
vec4 rm_shadow_quarter(vec3 origin, uvec3 seed_base, int q, int N_s, float penumbra, vec3 tan_u, vec3 tan_v, vec3 sunDir) {
    int strata = int(ceil(sqrt(float(N_s))));
    float inv = 1.0 / float(strata);
    bool tint_on = (scene.lp_flags.x & 4) != 0 && scene.season.w <= 0.02;
    vec4 acc = vec4(0.0);
    for (int taken = q; taken < N_s; taken += 4) {
        int sx = taken % strata, sy = taken / strata;
        float r1 = rmRand(seed_base + uvec3(taken, 11u, 47u));
        float r2 = rmRand(seed_base + uvec3(taken, 53u, 23u));
        float r  = sqrt((float(sx) + r1) * inv) * penumbra;
        float ph = 6.28318530718 * (float(sy) + r2) * inv;
        vec3 d   = normalize(sunDir + (cos(ph) * tan_u + sin(ph) * tan_v) * r);
        g_rq_leaf_tint = tint_on; g_rq_T = vec3(1.0);
        if (any_hit_no_terrain(origin, d, g_rm_sun_reach)) acc.x += 1.0;
        else { acc.x += 1.0 - dot(g_rq_T, vec3(0.2126, 0.7152, 0.0722)); acc.yzw += g_rq_T; }
        g_rq_leaf_tint = false;
    }
    return acc;
}
// Called by all four lanes of the quad together (no lane may be inside a branch the others are not in).
float rm_sun_shadow_quad(bool want, vec3 origin, uvec3 seed_base, float base_softness, vec3 tan_u, vec3 tan_v,
                         vec3 sunDir, int N_s, float cam_d) {
    int q = int(gl_SubgroupInvocationID & 3u);
    // 1. the blocker search: this lane's ray, then the quad's four
    float bt = want ? rm_blocker_ray(origin, seed_base, q, base_softness, tan_u, tan_v, sunDir) : -1.0;
    float wd = want ? cam_d : -1.0;
    float pd[4], pb[4];
    pd[0] = subgroupQuadBroadcast(wd, 0u); pd[1] = subgroupQuadBroadcast(wd, 1u);
    pd[2] = subgroupQuadBroadcast(wd, 2u); pd[3] = subgroupQuadBroadcast(wd, 3u);
    pb[0] = subgroupQuadBroadcast(bt, 0u); pb[1] = subgroupQuadBroadcast(bt, 1u);
    pb[2] = subgroupQuadBroadcast(bt, 2u); pb[3] = subgroupQuadBroadcast(bt, 3u);
    float sum_t = 0.0;
    int hits = 0;
    // (a quad with a lane that is not the ground's - rm_quad_lone: the others trace their own quarters only,
    //  no stand-in rays for the missing one)
    bool part = rm_quad_lone() && min(min(pd[0], pd[1]), min(pd[2], pd[3])) <= 0.0;
    if (want) {
        for (int k = 0; k < 4; ++k) {
            bool ok = k == q || (pd[k] > 0.0 && abs(pd[k] - cam_d) < 0.2 * cam_d);
            if (!ok && part) continue;
            float t = ok ? pb[k] : rm_blocker_ray(origin, seed_base, k, base_softness, tan_u, tan_v, sunDir);
            if (t >= 0.0) { sum_t += t; ++hits; }
        }
    }
    // 2. the penumbra from the mean blocker distance (as the unshared path), then this lane's quarter
    bool on = want && hits > 0;
    float penumbra = 0.0;
    if (on) {
        g_rm_block_t = sum_t / float(hits);
        penumbra = rm_sun_radius(base_softness, g_rm_block_t);
    }
    vec4 mine = on ? rm_shadow_quarter(origin, seed_base, q, N_s, penumbra, tan_u, tan_v, sunDir) : vec4(0.0);
    float od = on ? cam_d : -1.0;
    float po[4]; vec4 pm[4];
    po[0] = subgroupQuadBroadcast(od, 0u); po[1] = subgroupQuadBroadcast(od, 1u);
    po[2] = subgroupQuadBroadcast(od, 2u); po[3] = subgroupQuadBroadcast(od, 3u);
    pm[0] = subgroupQuadBroadcast(mine, 0u); pm[1] = subgroupQuadBroadcast(mine, 1u);
    pm[2] = subgroupQuadBroadcast(mine, 2u); pm[3] = subgroupQuadBroadcast(mine, 3u);
    if (!on) return 0.0;
    vec4 all4 = vec4(0.0);
    float n_rays = 0.0;
    for (int k = 0; k < 4; ++k) {
        bool ok = k == q || (po[k] > 0.0 && abs(po[k] - cam_d) < 0.2 * cam_d);
        if (!ok && part) continue;
        all4 += ok ? pm[k] : rm_shadow_quarter(origin, seed_base, k, N_s, penumbra, tan_u, tan_v, sunDir);
        n_rays += float(k < N_s ? (N_s - k + 3) / 4 : 0);
    }
    if (n_rays < 0.5) {      // (fewer rays than lanes, and the lanes that had them are not there)
        all4 = rm_shadow_quarter(origin, seed_base, q % N_s, N_s, penumbra, tan_u, tan_v, sunDir);
        n_rays = float((N_s - q % N_s + 3) / 4);
    }
    float sh_raw = all4.x / n_rays;
    if (sh_raw < 0.999) g_rm_sun_tint = mix(vec3(1.0), (all4.yzw / n_rays) / (1.0 - sh_raw), clamp(scene.rt_params.w, 0.0, 1.0));
    return sh_raw * scene.rt_params.w;
}
// [forest3 2026-12-06] A pixel whose quad is NOT whole - the ground's edge against a trunk or a stone, the ground between
// grass blades now that the small plants are drawn before it (state/plants_first.h) - used to trace the whole set alone:
// four times a shared pixel's rays, on the pixels that show least of the ground. It traces its own quarter only, the
// one its place in the 2 x 2 gives it (render_budget.z bit 64; VIBE_RM_QUAD_LONE=0: the whole set as before). The
// seed's cell is 2 - 4 pixels wide, so neighbours trace different quarters of one set.
bool rm_quad_lone() {
    return (scene.rt_flags.x & 2) == 0 && (int(scene.render_budget.z) & (32 | 64)) == (32 | 64);
}
int rm_lone_q() { return (int(gl_FragCoord.x) & 1) | ((int(gl_FragCoord.y) & 1) << 1); }
float rm_sun_shadow_lone(vec3 origin, uvec3 seed_base, float base_softness, vec3 tan_u, vec3 tan_v, vec3 sunDir, int N_s) {
    int q = rm_lone_q();
    float bt = rm_blocker_ray(origin, seed_base, q, base_softness, tan_u, tan_v, sunDir);
    if (bt < 0.0) return 0.0;
    g_rm_block_t = bt;
    float penumbra = rm_sun_radius(base_softness, bt);
    int q_s = q % clamp(N_s, 1, 4);
    vec4 a = rm_shadow_quarter(origin, seed_base, q_s, N_s, penumbra, tan_u, tan_v, sunDir);
    float cnt = float((N_s - q_s + 3) / 4);
    float sh_raw = a.x / cnt;
    if (sh_raw < 0.999) g_rm_sun_tint = mix(vec3(1.0), (a.yzw / cnt) / (1.0 - sh_raw), clamp(scene.rt_params.w, 0.0, 1.0));
    return sh_raw * scene.rt_params.w;
}
#endif
// Ray-traced shadow of objects (trees, castle, rocks): soft near the camera, one hard ray
// further out. `self_shadow`: the ground's own shadow there (where that is full, no far ray).
// Return the blocked fractions of direct sun and sky fill separately.
vec2 rm_rt_sun_shadow(vec3 pos, float facing, vec3 sunDir, float self_shadow) {
    float dyn_shadow = 0.0;
    float cam_dist_pos = distance(pos, scene.camera_pos.xyz);
    // Smooth-fade RT contributions across the LOD band rather than
    // leaving a visible cliff. lod_far comes from the user slider
    // (fog_band.w); lod_near is 60% of that. Effect ramps from 1.0
    // inside lod_near, to 0.0 at lod_far. Far pixels early-out.
    float lod_far  = max(50.0, scene.fog_band.w);
    float lod_near = lod_far * 0.6;
    float rt_lod_t = 1.0 - smoothstep(lod_near, lod_far, cam_dist_pos);
    bool do_rt = rt_lod_t > 0.005 && !RMDBG(32);

    // Gate on shadow_strength too — if the user dialled it to 0,
    // dyn_shadow gets multiplied by 0 at line ~2082 anyway, so the
    // 4 blocker rays + N_s shadow rays were burning BVH for nothing.
    // (Nor where the hill itself, the grass or the plants' map shade the ground in full (2026-12-28): the two are joined by
    //  maximum, and the sky such a shadow takes counts only where the ground's own is under 0.98 - terrain_rm_main_light.glsl
    //  rm_canopy. Two rays a pixel over every shaded slope, for nothing. The far ray below has the same rule.)
    bool rt_want = scene.rt_flags.x != 0 && do_rt && scene.rt_params.w > 1e-3 && !g_rm_dead && self_shadow < 0.995;
    // [forest 2026-12-05] Quad sharing (rm_quad_share_on): the whole 2 x 2 quad comes in together, a pixel that
    // wants no rays only lends its lane (its quarter is then traced by the others themselves).
    if (!g_rm_dead) g_rm_sun_reach = max(100.0,tower_sun_reach(pos,sunDir));
    bool qs = false;
#ifdef RM_QUAD_SHARE
    qs = rm_quad_share_on();
#endif
    if (rt_want || qs) {
        // base_softness from the global Shadow softness slider,
        // scaled by the terrain-specific scale (terrain_params.w).
        float base_softness = scene.rt_params.x;
        if (scene.terrain_params.w > 0.0) {
            base_softness *= max(0.05, scene.terrain_params.w);
        }
        // Sample count from global Shadow samples slider × near
        // multiplier, but capped to 6 for the terrain shader. PCSS
        // on terrain at the user's full slider (13+) was the dominant
        // per-frame RT shadow cost and pushed total per-frame work
        // over the GPU TDR threshold once the TLAS grew with streamed
        // dyn-props. cube.frag PCSS still uses the full slider.
        float near_mult = max(1.0, scene.terrain_extra.y);
        int N_s_cap = max(2, int(scene.terrain_rt_extra.x));
        // Under DLSS Ray Reconstruction (rt_flags.x bit 1) the seed changes every frame and the
        // denoiser averages over time: one shadow ray a frame is enough (as deferred_lighting.frag).
        bool rr_denoise = (scene.rt_flags.x & 2) != 0;
        int N_s = clamp(int(ceil(float(scene.rt_flags.y) * near_mult)),
                        rr_denoise ? 1 : 2, N_s_cap);
        if (rr_denoise) N_s = max(1, N_s / 2);     // (half the budget a frame, the other half next frame: deferred_lighting.frag does the same)

        vec3 ref_l = abs(sunDir.y) < 0.999 ? vec3(0.0, 1.0, 0.0)
                                            : vec3(1.0, 0.0, 0.0);
        vec3 tan_u = normalize(cross(ref_l, sunDir));
        vec3 tan_v = cross(sunDir, tan_u);
        // Bias along sun direction (NOT surface normal) — the FBM
        // normal varies high-frequency per pixel; using it offsets
        // each pixel's shadow cone slightly and produces dither.
        // (2026-12-11, intro3: "the lizard doesn't cast shadows": 10 cm toward the sun began the ray PAST a small caster -
        //  the ground within 10 cm of a 3 cm lizard, on the sun's side of its shadow, saw none of it, and at a low sun the
        //  shadow stood off its feet. Near the eye 2.5 cm and 2 mm up; the terrain is not in these rays' mask, so the ground
        //  itself cannot be met - only what stands on it, as it should.)
        vec3 origin = pos + sunDir * mix(0.025, 0.1, smoothstep(8.0, 30.0, cam_dist_pos)) + vec3(0.0, 0.002, 0.0);
        // (2026-12-23: a boulder just under the snow of the range shaded the snow over it - hard dark blue patches with nothing
        //  there to see. Where snow lies up there the ray starts over what it buries.)
        if (pos.y > kSnowLowest - 1.0) origin.y += 0.7 * smoothstep(0.55, 0.95, g_snow);
        // Per-pixel + per-frame seed — TAA averages noisy samples.
#ifndef VIBE_WATER
        // World-anchored seed. The per-pixel + per-frame seed relied on
        // TAA to average it, but DLSS keeps it as detail: under tree
        // canopies (wide penumbra, every pixel partly lit) the ground was
        // a speckle that re-rolled every frame and crawled with the camera.
        // Hash the ground position on a grid matched to the pixel
        // footprint instead (power-of-two cell): the grain stays put on
        // the ground like texture.
        float rm_cell = exp2(ceil(log2(max(cam_dist_pos * 2.0 * scene.viewport.w, 1e-4))));
        ivec3 rm_q = ivec3(floor((pos + vec3(0.0, 0.25 * rm_cell, 0.0)) / rm_cell));
        uvec3 seed_base = rm_pcg3d(uvec3(rm_q) +
                                   uvec3(0u, 0u, uint(int(log2(rm_cell)) + 64) * 7919u));
        seed_base.z = 0u;
        // ...except under DLSS Ray Reconstruction (rt_flags.x bit 1): a
        // temporal denoiser needs noise that changes every frame; the
        // frozen grain read as texture and stayed as a blocky speckle.
        if ((scene.rt_flags.x & 2) != 0 && cam_dist_pos < 38.0) seed_base = uvec3(gl_FragCoord.xy, scene.rt_flags.w);
#else /* VIBE_WATER */
        uvec3 seed_base = uvec3(gl_FragCoord.xy, scene.rt_flags.w);
#endif /* VIBE_WATER */

        // 1. Blocker search (4 rays, 4× softness cone).
        // (Ray Reconstruction: 2 blocker rays a frame estimate the same mean distance as 4 - and a
        // single one when the softness is so low that the rays are all but parallel anyway)
        // (One, whatever the softness - 2026-11-24. Here the search also decides whether any
        // shadow ray is traced at all: with one ray instead of two a pixel at the very rim of a
        // shadow finds its blocker half as often, in a frame - over the frames RR averages, the
        // rim is a little lighter. On open ground, where both rays missed, it halves the cost.)
#ifdef RM_QUAD_SHARE
        if (qs) {
            dyn_shadow = rm_sun_shadow_quad(rt_want, origin, seed_base, base_softness, tan_u, tan_v, sunDir, N_s, cam_dist_pos);
        } else if (rt_want && rm_quad_lone()) {
            dyn_shadow = rm_sun_shadow_lone(origin, seed_base, base_softness, tan_u, tan_v, sunDir, N_s);
        } else
#endif
        if (rt_want) {
        int kBlocker = rr_denoise ? 1 : 4;
        float sum_t = 0.0;
        int   hits  = 0;
        for (int i = 0; i < kBlocker; ++i) {
            float br1 = rmRand(seed_base + uvec3(i, 91u, 13u));
            float br2 = rmRand(seed_base + uvec3(i, 19u, 71u));
            // In one-ray mode the search gates the entire penumbra.
            // A wide random probe toggled whole samples under a fixed sun.
            float r   = rr_denoise ? 0.0 : sqrt(br1) * base_softness * 1.5;
            float ph  = 6.28318530718 * br2;
            vec3 j    = (cos(ph) * tan_u + sin(ph) * tan_v) * r;
            vec3 d    = normalize(sunDir + j);
            float t_b;
            // (exact leaf test here: with solid cards nearly every ray under a tree "finds a blocker"
            // and the full set of shadow rays is then traced for all those pixels - slower, not faster)
            if (closest_hit_no_terrain(origin, d, g_rm_sun_reach, t_b)) {
                sum_t += t_b;
                ++hits;
            }
        }
        if (hits > 0) {
            // 2. Penumbra estimate (cube.frag formulation).
            float avg_t = sum_t / float(hits);
            g_rm_block_t = avg_t;
            float penumbra = rm_sun_radius(base_softness, avg_t);

            // 3. Stratified shadow rays.
            int strata = int(ceil(sqrt(float(N_s))));
            float inv = 1.0 / float(strata);
            int taken = 0;
            float blocked = 0.0;
            vec3 vis3 = vec3(0.0);
            bool tint_on = (scene.lp_flags.x & 4) != 0 && scene.season.w <= 0.02;
            for (int sy = 0; sy < strata && taken < N_s; ++sy) {
                for (int sx = 0; sx < strata && taken < N_s; ++sx) {
                    float r1 = rmRand(seed_base + uvec3(taken, 11u, 47u));
                    float r2 = rmRand(seed_base + uvec3(taken, 53u, 23u));
                    float u1 = (float(sx) + r1) * inv;
                    float u2 = (float(sy) + r2) * inv;
                    float r  = sqrt(u1) * penumbra;
                    float ph = 6.28318530718 * u2;
                    vec3 j   = (cos(ph) * tan_u + sin(ph) * tan_v) * r;
                    vec3 d   = normalize(sunDir + j);
                    g_rq_leaf_tint = tint_on; g_rq_T = vec3(1.0);
                    if (any_hit_no_terrain(origin, d, g_rm_sun_reach)) blocked += 1.0;
                    else { blocked += 1.0 - dot(g_rq_T, vec3(0.2126, 0.7152, 0.0722)); vis3 += g_rq_T; }
                    g_rq_leaf_tint = false;
                    ++taken;
                }
            }
            float sh_raw = blocked / float(taken);
            if (sh_raw < 0.999) g_rm_sun_tint = mix(vec3(1.0), (vis3 / float(taken)) / (1.0 - sh_raw), clamp(scene.rt_params.w, 0.0, 1.0));
            dyn_shadow = sh_raw * scene.rt_params.w;
        }
        }
    }
    // 4. Max-combine: the FBM self-shadow is the analogue of
    //    cube.frag's heightmap bake — clean, no noise. Where the
    //    surface is in self-shadow, we take that value verbatim.
    //    Where it's lit, the RT cone fills in castle / cube
    //    contributions. Result reads identical to the rasterised
    //    terrain shadow path.
    float sky_shadow = dyn_shadow * sl_shadow_sky_k(g_rm_block_t, facing);
    // Far field: beyond the soft RT shadow band (RT LOD distance) the object
    // shadows (trees, castle, rocks) used to stop dead. Out to ~900 m one
    // hard shadow ray per pixel keeps them - a penumbra is sub-pixel there
    // anyway - blended in across the band.
    if (scene.rt_flags.x != 0 && scene.rt_params.w > 1e-3 &&
        rt_lod_t < 0.999 && cam_dist_pos < 900.0 && self_shadow < 0.99 && !RMDBG(32) && !g_rm_dead) {
        float far_w = 1.0 - smoothstep(700.0, 900.0, cam_dist_pos);
        // (the still objects' part from the ground's cached sun visibility where it is made -
        //  ground_sun_cache.glsl; what moves casts through the contact shadow there)
        float far_v = -1.0;
#ifdef VIBE_GSC_READ
        far_v = gsc_read(pos, cam_dist_pos);
#endif
        // The cache bakes solid cards in modes 1..3. Its texels can outlive
        // a camera move, so apply the distance blend here, never at bake time.
        int mode = adaptive_leaves() ? (scene.rt_flags.x >> 2) & 3 : 0;
        float weight = leaf_sun_weight(mode, cam_dist_pos);
        float far_sh = 1.0 - far_v;
        float far_sky = 1.0;
        if (far_v < 0.0 || (mode != 0 && weight < 1.0)) {
            vec3 fo = pos + vec3(0.0, min(0.48, 0.09 + cam_dist_pos * 0.0009), 0.0) + sunDir * (0.18 + cam_dist_pos * 0.001);
            float reach = max(220.0, g_rm_sun_reach);
            float far_t, card_t;
            g_rq_leaf_solid = weight >= 1.0;
            bool hit = closest_hit_no_terrain(fo, sunDir, reach, far_t, card_t);
            g_rq_leaf_solid = false;
            // A real hit shadows both ways. A gap in front of open sky
            // shadows only on the solid side of the blend.
            float solid = far_v >= 0.0 ? 1.0 - far_v : float(hit || card_t < reach);
            far_sh = mix(float(hit), solid, weight);
            float exact_sky = hit ? sl_shadow_sky_k(far_t, facing) : 1.0;
            float solid_sky = far_v >= 0.0 ? 1.0 : sl_shadow_sky_k(hit ? min(far_t, card_t) : card_t, facing);
            if (far_sh > 0.0) far_sky = mix(float(hit) * exact_sky, solid * solid_sky, weight) / far_sh;
        }
        far_sh *= scene.rt_params.w * far_w;
#ifdef RM_QUAD_SHARE
        // At long range one hard ray flickers between gaps in a pylon.
        // Reuse horizontal and vertical neighbours only in complete quads.
        // Reject depth breaks and taper the filter in with the far ray.
        uvec4 live = subgroupBallot(true);
        uint first = gl_SubgroupInvocationID & ~3u;
        if (((live[first >> 5u] >> (first & 31u)) & 15u) == 15u) {
            vec2 sample_here = vec2(far_sh, cam_dist_pos);
            vec2 h = subgroupQuadSwapHorizontal(sample_here);
            vec2 v = subgroupQuadSwapVertical(sample_here);
            vec2 w = 1.0 - smoothstep(vec2(0.005), vec2(0.03),
                                     abs(vec2(h.y, v.y) / cam_dist_pos - 1.0));
            vec2 diag = subgroupQuadSwapDiagonal(sample_here);
                float dw = 0.7 * (1.0 - smoothstep(0.005,0.03,abs(diag.y/cam_dist_pos-1.0)));
                far_sh = (1.4 * far_sh + dot(w, vec2(h.x, v.x)) + dw*diag.x) / (1.4 + w.x + w.y + dw);
        }
#endif
        // A far ray carries no tint. Only the light still transmitted by
        // the near samples carries their hue. Blend sky loss separately so
        // the last nearby blocker cannot retint or darken the entire pixel.
        float near_light = rt_lod_t * (1.0 - dyn_shadow);
        float far_light = (1.0 - rt_lod_t) * (1.0 - far_sh);
        g_rm_sun_tint = mix(vec3(1.0), g_rm_sun_tint, near_light / max(near_light + far_light, 1e-5));
        sky_shadow = mix(far_sh * far_sky, sky_shadow, rt_lod_t);
        dyn_shadow = mix(far_sh, dyn_shadow, rt_lod_t);
    }
    return vec2(dyn_shadow, sky_shadow);
}
