// Part of main() in terrain_raymarch.frag: direct light: the sun's shadows (terrain, objects, clutter), ambient occlusion, sky light.
// Not a file of its own - it is included in the middle of main() and uses its local
// variables (ro, rd, t, pos, nor, col, ...). Split off only to keep that file readable;
// the order of the parts is the order of the #include lines there.

#if RM_PART == 4
    float amb = 0.5 + 0.5 * nor.y;
    float fre_in = clamp(1.0 + dot(rd, nor), 0.0, 1.0);
    float fre    = fre_in * fre_in;   // pow(x, 2) is just a square

    // Terrain self-shadow (FBM march). Bias is small (5 cm along
    // the surface normal) — large biases (the previous 50 cm) made
    // the shadow visibly detach from the contact line under
    // distant FBM normals.
    // calcShadow returns lit fraction; convert to "shadow amount"
    // (0 = lit, 1 = full shadow) so we can combine it with the RT
    // result the same way cube.frag does for the rasterised path.
    // Ground occlusion along the sun ray over the BAKED heightmap, first:
    // one texture fetch per step instead of an FBM evaluation, and it
    // reaches a whole hill away (14 steps x1.5 cover the first ~19 m, 16
    // more x1.22 carry on to ~450 m). The rendered surface never lies
    // below the bake, so a hit is a real blocker. Without it the ground in
    // front of a hill stayed sunlit at medium range and the ray-traced
    // object shadows (which ignore the terrain) were drawn onto it.
    float self_shadow = 1.0;
    // (gated by the LANDSCAPE facing the sun, not by `dif`: the fine relief's cosine shades through `dif`
    //  itself; a sub-texel bump turned from the sun is not a shadow - part 3)
    // (and only while there is light to shade - scene.rt_params.w 0: a night without a moon -, else it stays in full shade and every
    //  step below has nothing to do)
    if (dif_macro > -0.03 && scene.rt_params.w > 1e-3 && !RMDBG(4)) self_shadow = lo_ok ? lo_sh.x : rm_self_shadow_base(pos, nor, sunDir);
    float dbg_sh_self = self_shadow;      // (the sun-term debug views, terrain_rm_main_gi.glsl)
    // THE GROUND AS IT IS DRAWN (2026-12-30): the displacement pass lifts it by up to 20 cm (snow by 17), and the loose stones stand on that
    // height - but what shades it was asked for at the surface beneath, and under a low sun every stone's shadow lay a hand to half a metre
    // away from it, as if it hovered. (The pass's own amplitude over distance: ssdm_displace.glsl.)
    vec3 pos_drawn = pos - g_relief_off;
#if !defined(VIBE_WATER) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY) && !defined(VIBE_LITE)
    if (GND_SSDM && t < kSsdmReach && g_gnd_ssdm_h > 0.0 && n_macro.y > 0.5) {
        float amp = 1.0 + 4.0 * clamp(t * 0.01, 0.0, 1.0);
        // (round the eye less: ssdm_near.glsl)
        pos_drawn += n_macro * ssdm_near_rise(n_macro, -rd, 6.0 * 2.0 * scene.viewport.w * t / (kGndSsdmMax * amp)) *
                     (max(g_gnd_ssdm_h - 0.006 * kGndSsdmMax, 0.0) * amp * (1.0 - clamp(max(0.0, t - kSsdmReach * 0.75) / (kSsdmReach * 0.25), 0.0, 1.0)));
    }
#endif


    // Fake grass-cast shadow: probe the grass mask along the sun's
    // XZ direction from this terrain pixel; cells with grass darken
    // the diffuse term. Strength + sample count + reach are all UI
    // sliders (0 strength = entirely off, no taps).
    float gcs_strength = scene.grass_shadow_params.x;
#ifndef VIBE_WATER
    // Legacy mask-probe shadow only when the exact blade march is off.
    float grass_shadow = (scene.grass_rm_params2.y > 0.5) ? 0.0 : grassCastShadow(pos, sunDir);
#else /* VIBE_WATER */
    float grass_shadow = grassCastShadow(pos, sunDir);
#endif /* VIBE_WATER */
    // Combine multiplicatively with self_shadow as transmittances.
    // shadow_amount=1 → light_through=0, so combined-blocked
    // = 1 - (1-self)*(1-grass) (union of independent occluders).
    // Was `max(...)` which under-darkens partially-lit slopes that
    // also have grass nearby — the comment was right, the code wasn't.
    self_shadow = sl_shadow_union(self_shadow, grass_shadow * gcs_strength);
#ifndef VIBE_WATER
    // Flowers / ferns / clutter rocks: dedicated small-caster depth map
    // around the camera (same test as deferred_lighting.frag).
    if (scene.clutter_vp[3].w > 0.5 && dif > 0.0 && self_shadow < 0.995 && !RMDBG(16)) {
        vec4 lc = scene.clutter_vp * vec4(pos_drawn, 1.0);
        vec2 luv = lc.xy * 0.5 + 0.5;
        if (all(greaterThan(luv, vec2(0.002))) && all(lessThan(luv, vec2(0.998))) &&
            lc.z > 0.0 && lc.z < 1.0) {
            // Near cascade (layer 1): same centre, 4x finer (0.8 cm texels
            // over 16 m) for crisp stem / petal shadows close by.
            // (the wide layer only where it shows: inside the near one its weight is 0, and its
            //  sixteen fetches were thrown away)
            vec2 nndc = lc.xy * 4.0;
            float nr = max(abs(nndc.x), abs(nndc.y));
            float occ = (nr > 0.80) ? clutterOcc(luv, 0, lc.z - 0.0004) : 0.0;
            if (nr < 0.97)
                occ = mix(clutterOcc(nndc * 0.5 + 0.5, 1, lc.z - 0.00025), occ, smoothstep(0.80, 0.97, nr));
            vec2 ev = min(luv, 1.0 - luv);
            float edge = min(min(ev.x, ev.y), min(lc.z, 1.0 - lc.z) * 1.875);      // (deferred_lighting.frag plant_map_edge)
            occ *= smoothstep(0.0, 0.14, edge) * 0.85 * smoothstep(0.045, 0.075, sunDir.y);      // (the low sun: deferred_lighting.frag, the small casters' map)
            self_shadow = sl_shadow_union(self_shadow, occ);
        }
    }
    // Exact blade shadows (same blade field as grass_raymarch.frag and
    // the mesh terrain in cube.frag): sphere-traced near the camera,
    // averaged mask darkening further out where blades are sub-pixel.
    // (under snow the blades lie buried: their shade drew worms over a white bank, ending in the grass's own cells)
    // (a pixel that read the baked ground has no cover of its own: the season's, off the steep walls)
    if (rm_baked) g_snow_lie = g_snow * smoothstep(0.45, 0.70, n_macro.y);
    float gr_bare = 1.0 - smoothstep(0.45, 0.90, g_snow_lie);
    if (scene.grass_rm_params2.y > 0.5 && dif > 0.0 && gr_bare > 0.01 && self_shadow < 0.995 && !RMDBG(8) &&
        !(scene.water_params.x > 0.5 && pos.y < scene.water_params.y + 0.05)) {
        float gp = grassEligibility(pos.xz, pos.y);
        // Bare ground beside a grass patch is shaded by the blades that stand
        // toward the sun, so also look for grass a blade-shadow length that way
        // (without this the edge of a patch cast nothing onto the dirt).
        {
            float g_bh = clamp(scene.grass_rm_params.x, 0.05, 3.0) * 0.36;
            vec2  g_reach = sunDir.xz * (g_bh / max(sunDir.y, 0.2));
            gp = max(gp, max(grassEligibility(pos.xz + g_reach * 0.35, pos.y),
                             grassEligibility(pos.xz + g_reach * 0.80, pos.y)));
        }
        if (gp > 0.02) {
            float gstr = scene.grass_rm_params2.z;
            float cdist = distance(pos, scene.camera_pos.xyz);
            float near_w = 1.0 - smoothstep(13.0, 26.0, cdist);
            float far_vis = 1.0 - 0.45 * gstr * gp *
                            smoothstep(0.1, 0.6, sunDir.y) * scene.grass_rm_params.w;
            float gvis = far_vis;
            if (near_w > 0.01) {
                float exact = grass_blade_shadow(pos, sunDir);
                gvis = mix(far_vis, mix(1.0, exact, gstr * 0.6 + 0.4), near_w);
            }
            self_shadow = sl_shadow_union(self_shadow, (1.0 - gvis) * gr_bare);
        }
    }
#endif /* ! VIBE_WATER */

    // RT PCSS for castle / boxes / dyn-props. Mirrors cube.frag's
    // terrain-receiver shadow path 1:1 — the cube.frag terrain
    // shadows look clean, so the same algorithm with the same knobs
    // should work here. Origin biased along the sun direction so
    // the per-pixel FBM normal jitter doesn't enter (was the source
    // of the previous dither).
    //   1. 4 blocker rays in a wide cone
    //   2. PCSS penumbra estimate from avg blocker distance
    //   3. N_s stratified shadow rays in the size-adapted cone
    //   4. max-combine with `self_shadow` so where the FBM says we
    //      are in self-shadow we use that clean value (analogue of
    //      cube.frag's `max(shadow, sh_bake)`).
    // Distance-LOD: skip the RT work past 200 m. Far terrain pays
    // the bake/calcShadow penalty only — keeps the per-frame ray
    // budget bounded and prevents Windows TDR on a heavy view.
    float dyn_shadow = 0.0;
    float cam_dist_pos = distance(pos, scene.camera_pos.xyz);
    float lod_far  = max(50.0, scene.fog_band.w);
    float lod_near = lod_far * 0.6;
    float rt_lod_t = 1.0 - smoothstep(lod_near, lod_far, cam_dist_pos);
    bool do_rt = rt_lod_t > 0.005 && !RMDBG(32) && !g_rm_dead;      // (g_rm_dead: not the ground's pixel, its quad's helper - terrain_raymarch.frag)
    // (rm_rt_sun_shadow above: the soft band near the camera and the hard ray beyond it)
    // (Also for ground turned away from the sun: this shadow takes most of the sky's light
    //  with it as well - terrain_rm_main_gi.glsl, "the shadow of a canopy" - and asked only
    //  where the sun could reach, a face turned away kept all of its sky light and came out
    //  BRIGHTER than its shadowed neighbours. In the shade of a wood at a low sun, where the
    //  sand's fine normal turns to and from the sun from pixel to pixel, that was a ragged
    //  pattern of light and dark over the ripples.)
    // (`RMDBG` 65536: only where the ground faces the sun, as it was - to compare)
    vec2 sun_sky = vec2(0.0);
    if (dif > 0.0 || !RMDBG(65536))
        sun_sky = lo_ok ? vec2(lo_sh.y) : rm_rt_sun_shadow(pos_drawn, dif_macro, sunDir, self_shadow);
    dyn_shadow = sun_sky.x;
    // [rocks2 2026-12-08] How much of this shadow also takes the SKY's light (terrain_rm_main_gi.glsl, the
    // shadow of a canopy). A blocker covers the sky only when it is near: a crown a few metres over the
    // ground does, a crag 50 m up the slope does not - and ground turned away from the sun cannot see the
    // part of the sky the blocker stands in at all. Before, every object shadow took 70 % of the sky fill:
    // at the spotting place at a morning sun the cliff walls' shadow lay on a face the mountain itself
    // already shaded, and its side - a plane through a wall's edge, seen edge-on - drew a ruled line down
    // the whole slope, darker sky fill on one side. Near (under 3 - 10 m) it counts in full whichever
    // way the ground faces; ground facing the sun keeps it to 10 - 40 m. Blocker distance unknown
    // (low-resolution pass, cached far ground): as before.
    float rm_canopy = sun_sky.y * (1.0-smoothstep(0.70,0.98,self_shadow));
    // After both the reduced-resolution and inline rays. Merge by maximum
    // across the fading RT rim, so a crown never shades the same light twice.
    if (!RMDBG(32) && !g_rm_dead && self_shadow < 0.98 && dif_macro > -0.03) {
        float crown_shadow;      // (the crowns' part: only leaves take sky with them, not a far building - tree_shadow.glsl)
        dyn_shadow = max(dyn_shadow, terrain_tree_shadow(pos, crown_shadow));
        rm_canopy = max(rm_canopy, 0.45 * crown_shadow * (1.0 - smoothstep(0.70, 0.98, self_shadow)));
    }
    // The stones cast shadows on the soil and on each other: a short walk
    // toward the sun over the stone heights.
    if (t < 6.0 && sunDir.y > 0.03 && self_shadow < 0.98 && peb0_h > -0.5) {
        float pfd = (1.0 - smoothstep(4.0, 6.0, t)) * (1.0 - plateauWeight(pos.xz));
        vec2  sxz = sunDir.xz;
        float sl  = length(sxz);
        if (pfd > 0.01 && sl > 1e-3) {
            sxz /= sl;
            float rise = sunDir.y / sl;
            g_peb_mode = 2;
            float h0 = max(peb0_h, 0.0);
            float occ = 0.0, sd = 0.011;
            for (int i = 0; i < 3; ++i) {
                sd *= 2.6;
                float hs = rm_pebbles(pos.xz + sxz * sd, t);
                occ = max(occ, smoothstep(0.0, 0.004 + 0.02 * sd, hs - (h0 + sd * rise)));
            }
            g_peb_mode = 0;
            self_shadow = max(self_shadow, occ * pfd * 0.9);
        }
    }
    float dbg_sh_near = 1.0 - (1.0 - self_shadow) / max(1.0 - dbg_sh_self, 1e-3);      // (grass, clutter, stones on top of the march)
    float shadow = max(dyn_shadow, self_shadow);
    float dbg_sh_cs = 0.0;
#ifndef VIBE_WATER
    // Screen-space contact shadow (contact_shadow.glsl; scene.lp_flags bit 1) against the depth
    // pre-pass - objects, trees and their cards, rocks; the ground itself is not in it, so the
    // march cannot shadow the ground with its own relief. Leaves weigh in at 60 %.
    if ((scene.lp_flags.x & 1) != 0 && dif > 0.0 && shadow < 0.995 && t < 400.0 && !RMDBG(32)) {
        float cs_len = max(mix(0.2, 1.2, abs(nor.y)), min(t * 0.03, 8.0));
        vec2  cs_uv;
        float cs_occ = contact_shadow(u_prepass_depth, pos_drawn + nor * clamp(t * 0.002, 0.005, 0.5), sunDir, cs_len,
                                      0.35 + 0.30 * rmRand(uvec3(ivec3(floor(pos*20.0))) + uvec3(0u, 211u, 7u)), cs_uv);
        shadow = sl_shadow_union(shadow, cs_occ * 0.85 * clamp(scene.rt_params.w, 0.0, 1.0));
        dbg_sh_cs = cs_occ;
    }
#endif

    // The raised stones shade each other (rm_bake_relief_shadow, terrain_rm_bake.glsl): the
    // traced shadow knows only the flat ground. (Not on a steep face: the heights are a picture from above, a wall has no place in
    // it - it made dotted dark specks there, 2026-12-29)
#if !defined(VIBE_WATER) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY) && !defined(VIBE_LITE)
    if (GND_SSDM && t < kSsdmReach && shadow < 0.98 && g_gnd_ssdm_h > 0.0 && n_macro.y > 0.55) {
        float rs_fade = 1.0 - clamp(max(0.0, t - kSsdmReach * 0.75) / (kSsdmReach * 0.25), 0.0, 1.0);
        float rs_amp  = rs_fade * (1.0 + 4.0 * clamp(t * 0.01, 0.0, 1.0));       // (the displacement's own amplitude over distance: ssdm_displace.glsl)
        rm_road_vis = min(rm_road_vis, mix(1.0, rm_bake_relief_shadow(pos, t, sunDir, rs_amp, land_known ? n_macro : vec3(0.0, 1.0, 0.0)), 0.85 * smoothstep(0.55, 0.78, n_macro.y)));
    }
#endif
    if (rm_road_vis < 1.0 && g_snow >= 0.01) rm_road_vis = mix(rm_road_vis, 1.0, snow_road_patch(pos.xz) * smoothstep(0.15, 0.6, g_snow));
    rm_road_vis = mix(rm_road_vis, 1.0, sand_cov);
    float sha = (1.0 - shadow) * rm_road_vis * sun_horizon_lit(u_sun_horizon, pos);

    // RT ambient occlusion against castle / boxes / dyn-props
    // (mask 0x02 — terrain BLAS skipped). Mirrors cube.frag's RTAO
    // path: cosine-hemisphere samples around the surface normal,
    // sqrt-shaped raw occlusion, ao_floor remap. AO darkens the
    // ambient term — corners between walls + boxes get visibly
    // shaded, just like the rasterised path.
    float ao = 1.0;
    int ao_mode = scene.rt_flags2.w;
    bool ao_want = ao_mode > 0 && scene.rt_flags.z > 0 && do_rt;
    // [forest 2026-12-05] Shared in 2 x 2 quads as the sun's shadow rays (terrain_raymarch.frag rm_sun_shadow_quad):
    // each pixel traces rays q, q+4 .. of its set and takes the quad's counts - from pixels on the same surface
    // (distance within 20 %, normals within 45 degrees); a quarter it may not take it traces itself.
    bool ao_qs = false;
#ifdef RM_QUAD_SHARE
    ao_qs = rm_quad_share_on();
#endif
    if (ao_want || ao_qs) {
        int requested = (ao_mode == 1) ? min(scene.rt_flags.z, 2)
                                       : scene.rt_flags.z;
        int N_ao_full = clamp(requested, 1, 32);
        // Same distance-LOD ramp as GI: distant pixels drop toward
        // 1 sample as rt_lod_t fades to 0 at the cliff. Smooth instead
        // of full-or-nothing.
        int N_ao = max(1, int(ceil(float(N_ao_full) * rt_lod_t)));
        // Don't halve the AO radius in fast mode on the terrain shader
        // — the user's slider is typically dialled for cube.frag's
        // close-quarters AO (~0.7m) and halving puts it under 0.4m
        // which can't reach a 1m wall to find it as an occluder.
        // Lower-bounded at 2m so ground next to walls / boxes still
        // sees them as occluders.
        float ao_radius = max(scene.rt_params.y, 2.0);

        // Origin lifted along the surface normal a few cm so the
        // FBM-derived hit point doesn't self-intersect a BLAS
        // triangle (e.g. a castle pad).
        vec3 origin_ao = pos + nor * 0.05;
        uvec3 ao_seed = uvec3(gl_FragCoord.xy, scene.rt_flags.w);
        int taken = 0;
        float occluded = 0.0;
        // Tangent basis around `nor` is constant for all AO samples —
        // hoist outside the loop to skip cross+normalize+cross per sample.
        vec3 ao_up_a = abs(nor.y) < 0.999 ? vec3(0.0, 1.0, 0.0)
                                          : vec3(1.0, 0.0, 0.0);
        vec3 ao_t    = normalize(cross(ao_up_a, nor));
        vec3 ao_b    = cross(nor, ao_t);
#ifdef RM_QUAD_SHARE
        if (ao_qs) {
            int q = int(gl_SubgroupInvocationID & 3u);
            vec2 mine = vec2(0.0);      // (occluded, taken) of this lane's quarter
            if (ao_want)
                for (int i = q; i < N_ao; i += 4) {
                    vec3 d = cos_hemi_basis(rmRand(ao_seed + uvec3(i, 7u, 53u)), rmRand(ao_seed + uvec3(i, 41u, 5u)), nor, ao_t, ao_b);
                    if (any_hit_no_terrain(origin_ao, d, ao_radius)) mine.x += 1.0;
                    mine.y += 1.0;
                }
            vec4 me = vec4(nor, ao_want ? cam_dist_pos : -1.0);
            vec4 pn[4]; vec2 pc4[4];
            pn[0] = subgroupQuadBroadcast(me, 0u); pn[1] = subgroupQuadBroadcast(me, 1u);
            pn[2] = subgroupQuadBroadcast(me, 2u); pn[3] = subgroupQuadBroadcast(me, 3u);
            pc4[0] = subgroupQuadBroadcast(mine, 0u); pc4[1] = subgroupQuadBroadcast(mine, 1u);
            pc4[2] = subgroupQuadBroadcast(mine, 2u); pc4[3] = subgroupQuadBroadcast(mine, 3u);
            // (a quad with a lane that is not the ground's: no stand-in rays for it - rm_quad_lone)
            bool ao_part = rm_quad_lone() && min(min(pn[0].w, pn[1].w), min(pn[2].w, pn[3].w)) <= 0.0;
            if (ao_want)
                for (int k = 0; k < 4; ++k) {
                    bool ok = k == q || (pn[k].w > 0.0 && abs(pn[k].w - cam_dist_pos) < 0.2 * cam_dist_pos && dot(pn[k].xyz, nor) > 0.7);
                    if (ok) { occluded += pc4[k].x; taken += int(pc4[k].y); continue; }
                    if (ao_part) continue;
                    for (int i = k; i < N_ao; i += 4) {
                        vec3 d = cos_hemi_basis(rmRand(ao_seed + uvec3(i, 7u, 53u)), rmRand(ao_seed + uvec3(i, 41u, 5u)), nor, ao_t, ao_b);
                        if (any_hit_no_terrain(origin_ao, d, ao_radius)) occluded += 1.0;
                        ++taken;
                    }
                }
        } else
#endif
        if (ao_want) {
        int ao_i0 = 0, ao_di = 1;      // (a pixel whose quad is not whole: its own quarter of the set - terrain_raymarch.frag rm_quad_lone)
#ifdef RM_QUAD_SHARE
        if (rm_quad_lone()) { ao_i0 = rm_lone_q() % N_ao; ao_di = 4; }
#endif
        for (int i = ao_i0; i < N_ao; i += ao_di) {
            float u1 = rmRand(ao_seed + uvec3(i, 7u, 53u));
            float u2 = rmRand(ao_seed + uvec3(i, 41u, 5u));
            vec3 d = cos_hemi_basis(u1, u2, nor, ao_t, ao_b);
            // BLAS occluders only (castle / dyn-props). The earlier
            // terrain_blocks_ray addition pushed per-pixel cost over
            // the GPU TDR threshold during long idle frames; analytical
            // ambient + sky_vis fallback carry the soft cavity look
            // without firing N_ao extra heightfield marches per pixel.
            if (any_hit_no_terrain(origin_ao, d, ao_radius)) occluded += 1.0;
            ++taken;
        }
        }
        // Linear curve (no sqrt) — see commit 12f9ebc rationale.
        float raw = 1.0 - (occluded / float(max(taken, 1)));
        float ao_floor_v = scene.rt_lod.w;
        float ao_local = mix(ao_floor_v, 1.0, raw);
        // Fade AO toward 1.0 (no occlusion) as we approach the LOD
        // cutoff so distant terrain seamlessly drops back to the
        // analytical-only path.
        ao = mix(1.0, ao_local, rt_lod_t);
    }
    float ao_rt = ao;      // (the traced objects' share only, before the ground's own cavities: the bounce light takes it - terrain_rm_main_gi.glsl)
    // Terrain's own cavities (the RT rays above skip the terrain).
    {
        float cav_w = 1.0 - smoothstep(180.0, 260.0, cam_dist_pos);
        // (read from the home tile's baked heights: beyond the tile a clamped read drew its
        // edge row out as dark ruled lines over the land east / west / north / south of home)
        {
            vec2 cq = abs(pos.xz);
            cav_w *= 1.0 - smoothstep(kHeightmapSide * 0.5 - 40.0, kHeightmapSide * 0.5 - 6.0, max(cq.x, cq.y));
        }
        if (cav_w > 0.01) ao *= mix(1.0, terrainCavityAO(pos.xz), cav_w);
    }

#endif /* RM_PART == 4 */
#if RM_PART == 2
#ifndef VIBE_GROUND_READ
    g_sw_mat_h = clamp(gnd_det_h, 0.0, 1.0);       // (the puddles' hollows where the displacement has no height: terrain_rm_main_gi.glsl)
    // Beyond the close blend the cone replaces the entire base colour.
    // Even the lowest possible barren weight is one above 142 + 35 * .55 m.
    // Keep displacement, puddles, cliff normals and all subsequent lighting.
    vec2 old_snow_lip = vec2(0.0);
    float old_snow = 0.0, old_snow_h = 0.0; vec3 old_snow_n = vec3(0.0, 1.0, 0.0), old_snow_c = vec3(0.0);      // (summer's snow, laid over the finished ground below)
    bool solidBruna = t >= 40. && brunaLand.z >= .44 && pos.y >= 162. && hw_pave < .1;
    if (solidBruna) {
        mate = vec3(0.);
    } else {
        // (the palette's bands meet by the scan's height close by: getMaterial, g_mat_h)
        g_mat_h = (gnd_det_h > 0.0 && t < 45.0) ? gnd_det_h : -1.0;
        g_mat_hk = 1.0 - smoothstep(20.0, 45.0, t);
        // (the summer snow's slope, aspect and hollows: snow_ground, terrain_rm_main_ground.glsl)
        g_snow_px = t * 1.5 * scene.viewport.w;
#ifndef VIBE_WATER
        g_snow_own = snow_cov > 0.0;
#endif
        // (bare rock all over: a twelfth of this is all that shows below, rm_cliff_alb lies over the rest - the rock's mean tone does, for the whole
        //  palette of meadow, wood and earth. Beside a road's cutting 0.2 ms. 2027-01-01)
        if (rm_cliff > 0.999 && rm_sea_face <= 0.0 && g_snow <= 0.0 && pos.y < kSnowLowest) mate = mix(scene.rm_rock.rgb, g_gl_rock_c, g_gl_lw);
        else mate = getMaterial(pos, nor, summerKeep);
        g_snow_own = false;
        if (beach_w > 0.01 && rm_dry_on()) mate *= 1.0 + 0.26 * beach_w * (beach_rip - 0.5);      // (the coarse grains gather on the ripples' crests)
        // (under the summer snow the scan's tint gives way: laid from above and along the wall it streaked the snow down
        //  a slope and spotted it with the rock's dark - the snow lies over what the scan shows)
        mate *= mix(rm_det_tint, vec3(mix(1.0, dot(rm_det_tint, vec3(0.333)), 0.08)), g_mat_snow);
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
        // Old snow has its own surface: the ground's bumps go under it, the wind's stand on it.
        if (g_mat_snow > 0.01) {
            // A LAYER, NOT PAINT (2026-12-22, the owner: "we must have the feeling that it is thicker"): deep snow bridges
            // the small shapes under it, and where it ends it ends in a rounded lip that stands over the ground.
            old_snow = g_mat_snow;
            vec3 base = normalize(mix(g_snow_n, g_mat_nm, 0.65 * smoothstep(0.55, 1.0, old_snow)));
            vec4 rel = snow_relief(pos.xz, g_snow_px, base.y);
            old_snow_lip = snow_lip(old_snow, pos.xz, g_snow_px);
            old_snow_n = normalize(base / max(base.y, 0.2) - vec3(rel.x + old_snow_lip.x, 0.0, rel.y + old_snow_lip.y));
            float ds = tile_noise2(pos.xz, 0.31, vec2(5.0));
            old_snow_c = snow_tone(0.0, rel.w, 0.05 + 0.22 * ds * ds + 0.8 * old_snow * (1.0 - old_snow)) * snow_hollow(rel.z, g_snow_px);
            old_snow_h = 0.04 + rel.z + 0.13 * smoothstep(0.25, 0.85, old_snow);
            snow_cov = max(snow_cov, old_snow);
        }
#endif
        g_mat_nm_ok = false; g_snow_fill = 0.0;
        g_mat_snow = 0.0;
        g_mat_h = -1.0;
        // (the quarry's working ground: its own grit colour over the scan's tint - only the scan's light and dark at a
        //  quarter, which brightened it toward white: quarry_region.glsl qr_grit)
        {
            float qh = qr_haul(pos.xz) * smoothstep(0.7, 0.9, nor.y);
            if (qh > 0.001) mate = mix(mate, qr_grit(pos.xz, t) * mix(1.0, clamp(dot(rm_det_tint, vec3(0.333)), 0.75, 1.2), 0.25), qh);
        }
        // (a steep face: the rock itself - terrain_rm_main_ground.glsl rm_cliff. A little of what
        //  grows there is left: moss in streaks, not a lawn.)
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
        rm_cliff *= 1.0 - old_snow;      // (the mountains' rock begins where snow still lies)
#endif
        if (rm_cliff > 0.001) mate = mix(mate, rm_cliff_alb * mix(vec3(1.0), vec3(0.80, 0.95, 0.70), 0.35 * (1.0 - rm_cliff_sand) * smoothstep(0.55, 0.8, tile_noise2(pos.xz, 0.09, vec2(4.0)))), rm_cliff * 0.92);
#if !defined(VIBE_LITE) && !defined(VIBE_WATER)
        if (RMDBG(256) && !RMDBG(262144)) mate = lo_ok ? vec3(0.1, 0.8, 0.1) : vec3(0.9, 0.1, 0.1);    // profiling: green = sun shadows taken from the low-resolution pass
#endif
        // The ground is darker where plants stand over it (leaf litter, damp soil,
        // less sky): a little under grass, more under bushes and trees, most where
        // both grow. Tree / bush cover is baked from the placed plants and blurred
        // (soft outer borders); the grass term is the meadow mask.
        {
            vec2 vuv = pos.xz / 2048.0 + 0.5;
            if (all(greaterThan(vuv, vec2(0.0))) && all(lessThan(vuv, vec2(1.0))) && rm_road.x < 0.99) {
                float trees = textureLod(u_albedo[22], vuv, 1.0).r;
                float grass = smoothstep(0.25, 0.75, grassEligibility(pos.xz, pos.y));
                float cover = 0.09 * grass + 0.26 * trees + 0.07 * grass * trees;
                mate *= 1.0 - cover * (1.0 - rm_road.x);
            }
        }
        // The streamed woods thin tree by tree. Fill the missing cover with
        // the local species' average and, farther out, groups of baked crowns.
        // The terrain forest mask continues beyond the last individual card.
        const vec3 kRmWoodsFar = vec3(0.046, 0.073, 0.019);      // (logged 2026-11-27: conifers 0.036 0.057 0.025, leaf trees 0.064 0.102 0.007 - 60 / 40)
        float woods_far = max(uintBitsToFloat(scene.tree_shadow_map.z), 1.0);
        if (t > min(585.0, 0.86 * woods_far) && rm_road.x < 1.0 && !RMDBG(262144)) {      // (VIBE_RM_SKIP=262144: without it - to measure what it costs)
            vec2 cuv = pos.xz / 2048.0 + 0.5;
            float woods;
            if (all(greaterThan(cuv, vec2(0.0))) && all(lessThan(cuv, vec2(1.0)))) {
                woods = smoothstep(0.06, 0.40, textureLod(u_albedo[22], cuv, 2.0).r);
            } else {
                woods = rm_forest(pos.xz, pos.y, nor.y, scene.water_params.y);     // (the rule the trees there are placed by)
            }
            // the share of a wood's cover the drawn trees still give at this distance
            // (2026-12-03: the wood now thins tree by tree, evenly between these distances - engine/veg_lod.h
            //  wood_share has the same knots; it was a step at each cell border)
            float cover = 1.0 - 0.38 * smoothstep(585.0, 805.0, t)
                              - 0.20 * smoothstep(805.0, 1250.0, t)
                              - 0.17 * smoothstep(1250.0, 1690.0, t)
                              - 0.045 * smoothstep(1690.0, 2330.0, t)
                              - 0.035 * smoothstep(2330.0, 2990.0, t);
            cover *= 1.0 - smoothstep(0.86 * woods_far, woods_far, t);
            float canopy_weight = woods * (1.0 - cover) * (1.0 - rm_road.x);
            if (canopy_weight > 0.0) {
                vec3 canopy = kRmWoodsFar * mix(0.82, 1.18, tile_noise2(pos.xz, 0.11, vec2(0.0)));
#if !defined(VIBE_BAKE) && !defined(VIBE_WATER)
                canopy = distant_canopy(canopy,mate,pos,rd,t,woods,woods_far);
#endif
                mate = mix(mate, canopy, canopy_weight);
            }
        }
#if !defined(VIBE_BAKE) && !defined(VIBE_WATER)
        if (t>90. && (scene.tree_shadow_map.w&0x80000000u)!=0u && pos.y>scene.water_params.y+.4 &&
            rm_road.x<1. && nor.y>.32) {
            vec4 stamp=plant_stamp(pos,t);
            float density=dot(stamp.yzw,vec3(1));
            if (density>.001) {
                vec3 tint=vec3(.038,.065,.028)*stamp.y+vec3(.076,.113,.031)*stamp.z+vec3(.09,.119,.047)*stamp.w;
                tint/=density;
                tint*=mix(vec3(1.),vec3(1.7,.76,.37),scene.season.z*(1.-stamp.y/density));
                float blend=density*(1.-clamp(rm_road.x,0.,1.))*smoothstep(.32,.68,nor.y);
                mate=mix(mate,tint*(.72+.38*min(1.,stamp.x/9.)),.82*blend);
            }
        }
#endif
    }
    float shoreline_sand = 0.0;
    // The sea's shore (beyond home's lakes): a beach of sand from just under the high-water
    // line up to a metre or so above it, with a ragged upper edge, and sand on the bed
    // below - the height layers put grass at the water level, which ran straight into the sea.
    {
        float sea_k = smoothstep(1350.0, 1750.0, rm_home_dist(pos.xz));
        // (only as high as the sand can reach - 2.45 m over the water: above that its weight
        //  is 0, and its four noises were worked out for every pixel of the wider world)
        // (2026-12-06: the bay below Shoreside - beach_place.glsl - is sand to the bluff's foot, 3 m over the sea)
        float bay_k = (sea_k > 0.0 && pos.y < rm_wl_here + 9.0) ? rm_bay : 0.0;
        // (the sand's colour ends where the grass begins - tuft_place.comp grows none where beach_sand > 0.25: with the
        //  mask's own soft edge a strip of green ground without a blade lay along the bluff's foot)
        bay_k = smoothstep(0.12, 0.45, bay_k);
        if (sea_k > 0.0 && scene.water_params.x > 0.5 && (pos.y < rm_wl_here + 2.5 || bay_k > 0.0)) {
            float wl = rm_wl_here;
            float edge = wl + 0.5 + 1.0 * tile_noise2(pos.xz, 0.045, vec2(0.0)) + 0.35 * tile_noise2(pos.xz, 0.31, vec2(0.0));
            float sand = sea_k * max(1.0 - smoothstep(edge - 0.5, edge + 0.6, pos.y), bay_k);
            // Streaks of heavier grains settle in the hollows. The pale upper
            // drifts keep their colour as the camera crosses a cache boundary.
            float patches = tile_noise2(pos.xz, 0.31, vec2(7.0));
            float lo = tile_noise2_rot(pos.xz, vec3(5,12,13), vec2(0.55,3.8), vec2(23.0));
            float dry = smoothstep(0.20, 1.36, pos.y - wl + 0.38 * (patches - 0.5) + 0.10 * (lo - 0.5));
            vec3 sandc = mix(vec3(0.232,0.172,0.107), vec3(0.357,0.280,0.176), dry);
            sandc = mix(sandc, mix(vec3(0.262,0.208,0.142), vec3(0.438,0.362,0.252), dry), bay_k);      // (the bay's own: paler, less brown - 2026-12-22)
            sandc = mix(sandc, vec3(0.375,0.335,0.262), bay_k * smoothstep(0.10, 0.70, wl - pos.y));      // (the bed: clean sand - the brown of wet sand under water read as mud)
            sandc *= 0.86 + 0.19 * patches + 0.09 * lo;
            sandc *= 1.0 + 0.115 * (beach_rip - 0.5) - 0.12 * smoothstep(0.63,0.88,lo) * (1.0 - dry);
            sandc *= 1.0 + clamp(beach_pit * 14.0, -0.24, 0.10);      // (the pits hold shade and damp, their rims are dry)
            shoreline_sand = sand * beach_w;
            mate = mix(mate, sandc, sand);
        }
    }
    // The bank strip (the reference's bank layer - a painted ground layer there, a rule here): a
    // margin of shingle / gravel / mud along every river, stream and lake bank, from the waterline
    // up 0.2 - 0.7 m over it (ragged, wider on gentle banks), chosen by the current as the bed is
    // (water_bed.glsl: the SAME scanned sets, so the material runs through the waterline - only the
    // wet band and the water's tint change): stones where the water runs fast (the stream's falls
    // and runs, the river), silt where it is slow (pools), a mix - gravel and sand - at a lake.
    // Height-blended against the ground's own scan (the turf ends raggedly over the stones), its
    // height into the displacement's height byte. Baked with the ground (this is RM_PART 2).
    // water_wet bit 512 (VIBE_NO_BANK_STRIP=1: off).
    float rm_washed = 0.0;      // how bare a river's flood keeps its stones here: no turf, no wood's floor
#if !defined(VIBE_LITE) && !defined(VIBE_WATER) && !defined(VIBE_MARCH_ONLY) && !defined(RM_NO_BANK_STRIP)      // (the bake and the ground pass alike: since the split into passes the ground build has room for it)
    if (rm_strip && nor.y > 0.45) {
        float wl = rm_wl_here, bspeed;
        float st = rm_bank.gravel, st_sl = rm_bank.slope;
        if (st > wl) {
            bspeed = min(0.75 + 3.0 * st_sl, 4.5);      // (the stream: the reference's speed rule)
            wl = st;
        } else {
            bspeed = mix(1.0, 0.45, 1.0 - smoothstep(30.0, 80.0, distance(pos.xz, vec2(62.0, 36.0))));   // (the river; home's lake slower: gravel and sand)
        }
        float hab = pos.y - wl;
        float sea_b = st > rm_wl_here ? 0.0 : smoothstep(1350.0, 1750.0, rm_home_dist(pos.xz));      // (the sea's shore, far out; a river's banks have their stones wherever it runs)
        // The two value noises are bounded by one. Leave a centimetre
        // above the largest possible top + feather for floating-point error.
        float bank_max = 1.3 * (st > rm_wl_here ? 2.3 : 1.0) + 0.13;
        if (hab > -0.3 && hab < bank_max && sea_b < 1.0 && nor.y > 0.45 && rm_cliff < 1.0) {
            float top = (0.30 + 0.60 * tile_noise2(pos.xz, 0.37, vec2(19.0)) + 0.10 * tile_noise2(pos.xz, 2.3, vec2(7.0))) *      // (2026-11-27: wider and up steeper banks - at the river and the lake it was a thread under the reeds)
                        mix(0.6, 1.3, smoothstep(0.75, 0.97, nor.y)) * (st > rm_wl_here ? 2.3 : 1.0);      // (2026-12-14: a stream's bare stones reach its flood line - river_bank.h)
            // (AN ISLAND IS STONES TO ITS TOP - 2026-12-26, the owner: "in river we have little islands; sometimes brown; always show lots of little stones on them")
            top = mix(top, 2.2, rm_bank.island);
            float bw = (1.0 - smoothstep(top - 0.12, top + 0.12, hab)) * smoothstep(0.45, 0.65, nor.y) * (1.0 - sea_b) *
                       (1.0 - clamp(rm_cliff, 0.0, 1.0));
            // (2026-11-27: the stream's strip ran unbroken down both banks - from above an even pale
            //  kerb lining a canal. A stream's gravel lies in bars and patches, the turf reaching the
            //  water between them: broken here into patches of ~3 - 8 m, a little more of it where the bank is gentle)
            //  (applied after the height blend below: before it, the stones' tops took a thinned strip back whole)
            float bpatch = bw > 0.005 && st > rm_wl_here ? smoothstep(0.22, 0.30, 0.6 * tile_noise2(pos.xz, 0.12, vec2(23.0)) + 0.4 * tile_noise2(pos.xz, 0.31, vec2(5.0)) + 0.06 * smoothstep(0.85, 0.98, nor.y)) : 1.0;
            bpatch = max(bpatch, rm_bank.island);
            bw *= step(0.001, bpatch);
            if (bw > 0.005) {
                float bfp = max(t, 0.05) * 2.0 * scene.viewport.w;
                WbW W = wb_weights(pos.xz, bspeed, 0.0, nor.y, bfp);
                // (the dominant set: wb_material twice was too large. On the slope's own planes, 2026-12-29: laid from above the gravel was
                //  drawn out into streaks down every steep bank)
                vec2 btn = vec2(0.0), bu[2];
                float bhm = 0.0, bw1;
                vec4 M = vec4(0.0), bk[2];
                rm_slope_proj(pos, g_slope_n, bu[0], bu[1], bw1, bk[0], bk[1]);
                RM_ONE_COPY for (int i = 0; i < 2; ++i) {
                    float w = i == 0 ? 1.0 - bw1 : bw1, h1;
                    vec2  t1;
                    if (w < 0.02) continue;
                    M += wb_dominant(bu[i], W, t1, h1) * w;
                    btn += vec2(dot(bk[i].xy, t1), dot(bk[i].zw, t1)) * w; bhm += h1 * w;
                }
                bw = max(rm_height_blend(clamp(gnd_det_h, 0.0, 1.0), M.a, bw) * bpatch, 0.94 * rm_bank.island * bw);
                rm_washed = rm_bank.island * bw;
                g_wf_w *= 1.0 - rm_washed;      // (no leaves, no moss where every flood goes over)
                mate = mix(mate, M.rgb * mix(0.85, 1.15, smoothstep(0.05, 0.9, hab)), bw);      // (wet and darker at the water, dry and paler up the bank)
                nor = normalize(nor + vec3(btn.x, 0.0, -btn.y) * bw);
                // (the relief in metres by the bed's own rule, wb_relief - 0 in the joints, 5 cm on
                //  the tallest stones -, so the dry bank and the bed under the water meet at one
                //  height. 2026-11-27: it was the raw scan x 0.20 m - an 8 - 12 cm slab, torn by the
                //  displacement into a wall along the waterline, worst crouched)
                if (GND_SSDM && t < kSsdmReach) g_gnd_ssdm_h = mix(g_gnd_ssdm_h, max(bhm, 0.006 * kGndSsdmMax), bw);
            }
        }
    }
#endif
    // Cut banks (2026-11-27): where a river or stream bank stands steep over the water (the outside
    // of a bend: world_map.glsl wm_riv_profile's cut bank), the face is the floodplain's own soil
    // cut open - dark moist loam in thin layers, paler and drier toward the turf, root threads
    // hanging down it - not the rock scan a steep face gets elsewhere. Up to ~2.4 m over the water,
    // not at the sea.
#if !defined(VIBE_LITE) && !defined(VIBE_WATER) && !defined(VIBE_MARCH_ONLY)
    if (scene.water_params.x > 0.5 && t < 300.0 && nor.y < 0.82 && nor.y > 0.2 && pos.y < rm_wl_here + 2.4) {
        float hab = pos.y - rm_wl_here;
        float sea_c = smoothstep(1350.0, 1750.0, rm_home_dist(pos.xz));
        if (hab > -0.3 && sea_c < 1.0) {
            float cw = (1.0 - smoothstep(0.62, 0.82, nor.y)) * (1.0 - smoothstep(1.7, 2.4, hab)) * (1.0 - sea_c) * (1.0 - rm_road.x);
            float a = abs(nor.x) > abs(nor.z) ? pos.z : pos.x;          // (along the face)
            float roots = smoothstep(0.62, 0.9, tile_noise2(vec2(a * 3.0, pos.y * 0.35), 1.0, vec2(5.0))) * smoothstep(0.2, 1.0, hab);
            float layer = tile_noise2(vec2(a * 0.2, pos.y * 4.0), 1.0, vec2(11.0));
            vec3 soil = mix(vec3(0.085, 0.062, 0.042), vec3(0.15, 0.115, 0.08), smoothstep(0.2, 1.8, hab)) * mix(0.85, 1.15, layer);
            soil = mix(soil, vec3(0.05, 0.04, 0.03), roots * 0.6);
            mate = mix(mate, soil, cw);
        }
    }
#endif
    // The soft water edge, the land's side: just above the waterline the ground is wet and
    // darker (a few centimetres at a lake or the river, a little more where the sea's surf runs
    // up), so the water does not end on dry ground in a line. (terrain_rm_main_water.glsl wt_edge)
    // (2026-11-26: replaced by the reference's wet band, shore_wet.glsl, applied at the start of
    //  terrain_rm_main_gi.glsl - after the baked ground, so the moving waterline is never baked;
    //  this smooth darkening is kept for VIBE_NO_WET_BAND=1)
    if (!SW_ON(1) && scene.water_params.x > 0.5 && pos.y < scene.water_params.y + 0.4) {
        float wl = scene.water_params.y;
        // (the waterline is the higher of the authored top and the shallow-water solver's surface:
        //  water piled against a bank or pushed up by a wader wets it - the reference's rule)
        wl += max(ws_dh(pos.xz), 0.0);
        float sk = smoothstep(1350.0, 1750.0, rm_home_dist(pos.xz));
        float up = mix(0.07, 0.30, sk);
        mate *= mix(1.0, mix(0.70, 0.88, sk), 1.0 - smoothstep(wl, wl + up, pos.y));      // (the beach's sand is wet-darkened already)
    }
    // Turf where the home tile's grass thins out and beyond (grass_raymarch.frag fades its blades
    // over the last 170 m of the tile): the two cross over, so there is no line where the lawn
    // stops and no bare band between it and the turf of the wider world.
    {
        vec2 tq = abs(pos.xz);
        float out_k = smoothstep(kHeightmapSide * 0.5 - 170.0, kHeightmapSide * 0.5 - 10.0, max(tq.x, tq.y));
        float wl = scene.water_params.y;
        float gvale = green_valley(pos.xz);
        float turf = out_k * smoothstep(wl + 1.2, wl + 2.6, pos.y) * (1.0 - smoothstep(52.0, 70.0, pos.y - kValleyLow * gvale)) *
                     (1.0 - smoothstep(0.25, 0.60, 1.0 - nor.y));
        float land_s = turf > 0.0 && !rm_far_chart() ? rm_stony(pos) * (1.0 - g_rm_tidy) : 0.0;      // (the rich rocky stretches: stony_land.glsl)
        if (land_s > 0.0) {
            float sp = smoothstep(0.30, 0.62, tile_noise2(pos.xz, 0.19, vec2(57.0)) * 0.7 + tile_noise2(pos.xz, 0.71, vec2(11.0)) * 0.3);
            sp = mix(sp, 0.55, smoothstep(150.0, 500.0, t));
            turf *= 1.0 - 0.86 * land_s * sp;
        }
        // (dry country: the turf yellows, thins out and is gone - dry_ground.glsl)
        float turf_dry = turf > 0.0 ? rm_dry(pos.xz) : 0.0, turf_n = 0.0;
        if (turf_dry > 0.2) { turf_n = dry_patches(pos.xz); turf *= 1.0 - smoothstep(0.52, 0.70, turf_dry + 0.26 * turf_n); }
        if (turf > 0.0) {
            // The patches of green and brown: value noise read straight has edges along the world's
            // grid (ruled lines across the meadow, seen from a little way up). Read on a bent copy
            // of the ground, in three turned layers, it has none.
            vec2 warp = vec2(tile_noise2(pos.xz, 0.0091, vec2(0.0)), tile_noise2(pos.xz, 0.0091, vec2(23.0))) - 0.5;
            vec2 tp = pos.xz + warp * 70.0;
            // (turned by the angles of whole-sided triangles: the same patches in every tile - scene_ubo.glsl)
            float tn = tile_noise2_rot(tp, vec3(4.0, 3.0, 5.0), vec2(0.027), vec2(0.0)) * 0.45 +
                       tile_noise2_rot(tp, vec3(7.0, -24.0, 25.0), vec2(0.071), vec2(4.0)) * 0.33 +
                       tile_noise2_rot(tp, vec3(-5.0, 12.0, 13.0), vec2(0.23), vec2(9.0)) * 0.22;
            // The broad field survives in the distance as small details average
            // away. Use the existing warp to break up stretches of uniform turf.
            float green = smoothstep(0.26, 0.61, tn + 0.26 * warp.x);
            green = mix(green, 0.52 + 0.48 * green, g_rm_tidy);      // (kept ground, engine/kept_ground.h: mown and trodden, seldom bare or dead)
            vec3 turfc = mix(vec3(0.160, 0.125, 0.067), vec3(0.051, 0.097, 0.035), green);
            turfc *= 1.0 + 0.32 * warp.y;
            if (t < 400.0) turfc *= 1.0 + 0.40 * (tile_noise2(pos.xz, 1.9, vec2(0.0)) - 0.5) * (1.0 - smoothstep(120.0, 400.0, t));
            if (t < 60.0) turfc *= 1.0 + 0.16 * (tile_noise2(pos.xz, 11.0, vec2(0.0)) - 0.5) * (1.0 - smoothstep(18.0, 60.0, t));
            turfc = valley_green(turfc, pos.xz, gvale);
            if (turf_dry > 0.2) turfc = dry_grass(turfc, turf_dry, turf_n);
            turfc *= mix(vec3(1.0), g_gl_turf_k, g_rm_tidy * g_gl_turf_w);      // (... its floor close by: the matted leaves of the lawn's scan, not the open land's soil)
            mate = mix(mate, turfc, turf * mix(0.85, 0.97, g_rm_tidy) * (1.0 - rm_washed));
        }
    }
    // The floor of a wood in the turf's place: leaves, needles, moss (terrain_rm_main_ground.glsl; wood_floor.glsl).
    if (g_wf_w > 0.0) mate = mix(mate, g_wf_c, g_wf_w);
    // Tint the scanned ground before covering it with the same clods,
    // cracks, loose stones and contact shadows as the rest of the island.
    // (the volcano's ash and cinder: not where its woods' floor lies)
    if (brunaLand.z > 0. && hw_pave < .1) brunaGround(pos,t,vec3(brunaLand.xy, brunaLand.z * (1.0 - g_wf_w)),rm_det_tint,mate,nor);
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
    // (the open ground close up - terrain_rm_ground_relief.glsl: the floor's light and dark and the bare features'
    //  colour. After the wider world's turf colour above, which stood over all of it beyond the home tile. The hue
    //  changes only on the bare features, where no clump stands (grc_bare), so the blades' colour at their foot -
    //  grass_ground.glsl - stays the ground's under them.)
    //  Not on the shore, the banks and the beach above: from where the turf grows, 1.2 - 2.6 m over the water here.)
    if (gr_wc + gr_clay > 0.01) { float gr_shore = gr_above_shore(pos.y, rm_wl_here) * (1.0 - rm_washed); gr_wc *= gr_shore; gr_w *= gr_shore; gr_clay *= gr_shore; }
    vec3 gr_base = mate;
    if (gr_wc > 0.01) mate = mix(mate, gr_colour(mate, pos, gr_S, gr_P), gr_wc);
    mate += (kGrClayMean - gr_base) * (kGrCover * gr_clay);
#endif
    // A flower field from far off: the ground carries the colour of what stands on it (the
    // reference game paints a top-down picture of its placed plants onto the far terrain, as
    // colour only). Close by the ground stays what it is - earth and turf between the stalks;
    // with distance it takes the meadow's mean colour (yellow heads over green leaves), and has
    // it all by the distance at which the meadow's plants end (plant_gpu.cpp: 230 m, thinning
    // from 28 m) - so the field does not turn green where its plants stop. Where the plants may
    // stand: tuft_place.comp's rule.
    {
        float fw = t > 20.0 ? rm_flower_field(pos.xz) * (1.0 - g_rm_tidy) : 0.0;
        if (fw > 0.0) {
            float wl = scene.water_params.y;
            vec2  fq = abs(pos.xz);
            float grow = max(fq.x, fq.y) < kHeightmapSide * 0.5
                       ? grassEligibility(pos.xz, pos.y)
                       : smoothstep(wl + 1.2, wl + 2.6, pos.y) * (1.0 - smoothstep(52.0, 70.0, pos.y));      // (the paving lies over the ground and hides it: no round cut round the pad - tuft_place.comp)
            grow *= 1.0 - smoothstep(0.25, 0.60, 1.0 - nor.y);
            // (patches: more flower here, more leaf there, a few metres to tens of metres across)
            float pn = tile_noise2(pos.xz, 0.031, vec2(5.0)) * 0.6 + tile_noise2(pos.xz, 0.13, vec2(0.0)) * 0.4;
            vec3  fieldc = mix(vec3(0.115, 0.150, 0.030), vec3(0.330, 0.250, 0.022), 0.42 + 0.40 * pn) * (0.90 + 0.20 * tile_noise2(pos.xz, 0.47, vec2(2.0)));
            // (third round, 2026-12-03: ... and as the cut by size on the screen takes clumps - from some
            //  45 m at 720 lines, further at more - the ground has the field's colour by the share that
            //  is gone, so the gap between two far clumps shows the field: rm_meadow_gone. It rises from
            //  nothing where the cut starts: no ring.)
            float far_k = 1.0 - (1.0 - smoothstep(20.0, 185.0, t)) * (1.0 - rm_meadow_gone(t));
            mate = mix(mate, fieldc, fw * grow * 0.94 * far_k * (1.0 - smoothstep(0.1, 0.5, g_snow)));
        }
    }
    // THE HEATH (2026-12-06; heath_region.glsl, the plants: tuft_place.comp / scatter.frag). The ground under the
    // heather is its own litter - dark, peaty, a little purple - and with distance it takes the colour of what stands
    // on it: the cushions' purple in the zones of shade the clumps have (the same slow noise), the russet of the
    // grass among them. By 75 m it has it all - before the plants thin (they stand to 170 - 200 m) - so a purple
    // hillside reads from across the valley and nothing changes where the plants end. Where they may stand: the
    // placement's rules (the lawn's mask on the home tile, the snow line by height and aspect).
    // (VIBE_NO_HEATH: the fourth flower field's slot, which no field uses, carries w = -1 - descriptors.cpp)
    if (scene.flower_field[3].w > -0.5) {
        float ho = heath_open(pos.xz);
        if (ho > 0.004) {
            float hk = heath_cover_open(pos.xz, ho, pos.y, nor, scene.water_params.y) * (1.0 - rm_washed);
            if (hk > 0.01) {
                vec2  hq = abs(pos.xz);
                bool home_t = max(hq.x, hq.y) < kHeightmapSide * 0.5;
                if (home_t && !heath_in_air(pos.xz)) {      // (the airfield's heath on the home tile: not the lawn's patches - tuft_place.comp)
                    // (the fringe toward cleared ground - a track's bed and banks: the mask averaged over 4 m, as the
                    //  placement does it, tuft_place.comp THE FRINGE)
                    float me = textureLod(u_grass_mask, pos.xz / kHeightmapSide + vec2(0.5), 0.0).r, e = me;
                    for (int k = 0; k < 8; ++k) {
                        vec2 o = k < 4 ? vec2(k == 0 ? 2.0 : (k == 1 ? -2.0 : 0.0), k == 2 ? 2.0 : (k == 3 ? -2.0 : 0.0))
                                       : vec2((k & 1) == 0 ? 2.8 : -2.8, k < 6 ? 2.8 : -2.8);
                        e += textureLod(u_grass_mask, (pos.xz + o) / kHeightmapSide + vec2(0.5), 0.0).r;
                    }
                    hk = heath_thin(hk, e / 9.0) * me;
                }
                else if (!home_t) hk *= 1.0 - smoothstep(0.35, 0.75, rm_forest(pos.xz, pos.y, nor.y, scene.water_params.y));      // (the streamed woods' floor stays the woods')
                float snz  = tile_noise2(pos.xz, 0.04, vec2(0.0)) * tile_noise2(pos.xz, 0.005, vec2(0.0));
                float line = snow_line_start(snz, nor.z);          // (tuft_place.comp step 4: THE SUMMER SNOW LINE, snow_line.glsl)
                hk *= (1.0 - smoothstep(line - 9.0, line + 0.5, pos.y)) * (1.0 - smoothstep(0.1, 0.5, g_snow));
                float zone = hr_vn(pos.xz * (1.0 / 8.0) + vec2(7.3, 1.1)) * 0.6 + hr_vn(pos.xz * (1.0 / 27.0) + vec2(2.9, 5.6)) * 0.4;
                float mine = heath_place_open(pos.xz);
                vec3  heathc = heath_place_colour(heath_clump_colour(1, heath_place_hue(clamp((0.62 * zone + 0.19 - 0.5) * 2.1 + 0.5, 0.0, 1.0), mine), 0.0, 0.5) * 0.70, 1, mine);
                float pn = tile_noise2(pos.xz, 0.11, vec2(3.0)) * 0.6 + tile_noise2(pos.xz, 0.37, vec2(8.0)) * 0.4;
                heathc = mix(heathc, vec3(0.150, 0.100, 0.040), 0.38 * smoothstep(0.42, 0.75, pn) * (1.0 - 0.6 * mine));      // (the russet grass among it)
                if (mine > 0.01) {
                    // A place's own ribbon, from afar and from the air: the lilac drifts of its plumes, the cushions' light and dark, grass coming through.
                    float dr = tile_noise2(pos.xz, 0.13, vec2(5.0)), gr = tile_noise2(pos.xz, 0.31, vec2(1.0));
                    heathc = mix(heathc, vec3(0.205, 0.118, 0.275), mine * 0.62 * smoothstep(0.48, 0.68, dr * 0.65 + gr * 0.35));
                    heathc *= mix(1.0, 0.70 + 0.60 * gr, mine);
                    hk *= 1.0 - 0.55 * mine * smoothstep(0.56, 0.74, tile_noise2(pos.xz, 0.075, vec2(9.0)) * 0.7 + gr * 0.3);
                }
                heathc *= 0.90 + 0.20 * tile_noise2(pos.xz, 0.47, vec2(2.0));
                // AS THE PLANTS LOOK FROM THERE (2026-12-07, the owner: "the ground must have the colour the heath has where it
                //  fades"). A cushion shades itself - its inside, its far side, the gaps between the sprays - and the flat ground
                //  does not: painted in the clumps' own albedo it came out a quarter brighter and pinker than the plants that
                //  stand on it (measured in one view with and without them, noon: plants / ground = 0.79, 0.88, 0.75, and 0.88, 0.97, 0.84 left after a first correction), so the
                //  heath turned to a pale magenta wash where the plants thin and end. kHeathFarLit takes the ground to what the
                //  planted heath measures; and while a pixel still resolves them the ground has the cushions' light and dark
                //  (a metre's grain, mean 1), so it is not a flat sheet beside the last plants.
                //  The plume grass stands furthest (engine/heath.h kPlumeRange, 150 m) and its pale heads lift the picture's
                //  mean over the bare ground (measured there: 1.17, 1.40, 1.10): where the last of them dissolve the ground
                //  takes that lift (kHeathPlumeLift), so nothing dims or shifts where the plants end.
                heathc *= kHeathFarLit * mix(vec3(1.0), kHeathPlumeLift, smoothstep(118.0, 150.0, t))
                        * (1.0 + 0.42 * (tile_noise2(pos.xz, 1.1, vec2(6.0)) - 0.5) * (1.0 - smoothstep(70.0, 260.0, t)));
                float far_k = smoothstep(6.0, 75.0, t);
                mate = mix(mate, mix(vec3(0.050, 0.036, 0.032), heathc, far_k), heath_ground(hk) * mix(0.55, 0.94, far_k));
            }
        }
    }
    // The lake bed seen directly (camera under water): the same stones as
    // the bed seen through the surface from above (water branch, bed_h).
    float bed_sub = 0.0;
    float bed_sub_hn = 0.5;
    if (scene.water_params.x > 0.5 && pos.y < rm_wl_here - 0.02) {
        bed_sub = smoothstep(0.02, 0.12, rm_wl_here - pos.y);
        float bfp = max(t, 0.05) * 2.0 * scene.viewport.w;      // ~metres per pixel
        float bwA = smoothstep(2.0, 5.0, 0.22 / bfp) * bed_sub;
        float bwB = smoothstep(2.0, 5.0, 0.075 / bfp);
        bool  wb_done = false;
        // (the bed from the scanned sets, water_bed.glsl - as the bed seen through the surface; the
        //  current is not known here: a middling 0.6 m/s, the sets' patches decide)
        if (wb_on() && bed_sub > 0.01) {
            wb_done = true;
            float below = rm_wl_here - pos.y;
            WbW W = wb_weights(pos.xz, 0.6, below, nor.y, bfp);
            WbMat M = wb_material(pos.xz, W);
            wb_growth(M, pos.xz, W.lod, sw_growth(pos.xz, M.hn, nor.y, below));
            mate = mix(mate, M.alb, bed_sub);
            nor = normalize(nor + vec3(M.tn.x, 0.0, -M.tn.y) * bed_sub);
            bed_sub_hn = M.hn;
            // (its height into the displacement's height byte)
            if (GND_SSDM && t < kSsdmReach) g_gnd_ssdm_h = mix(g_gnd_ssdm_h, max(M.h, 0.006 * kGndSsdmMax), bed_sub);      // (metres, wb_relief: as the bank strip and the bed's march)
            if (SW_ON(1)) mate = mix(mate, sw_wet_albedo(mate, 1.0), bed_sub);
            float rk;
            mate = mix(mate, sw_bed_tint(mate, below, clamp(scene.water_color.rgb * 2.5, vec3(0.01), vec3(0.9)), rk), bed_sub);
        }
        if (!wb_done && bwA > 0.01) {
            vec2  bp = pos.xz;
            float be = max(0.004, 1.5 * bfp), bid, bk, tmp1, tmp2;
            float bhR = bed_h(bp + vec2(be, 0.0), bwA, bwB, tmp1, tmp2);
            float bhU = bed_h(bp + vec2(0.0, be), bwA, bwB, tmp1, tmp2);
            float bhC = bed_h(bp, bwA, bwB, bid, bk);
            nor = normalize(nor + vec3(bhC - bhR, 0.0, bhC - bhU) / be * 0.9);
            float crev = smoothstep(0.0, 0.045, bhC) * smoothstep(0.0, 0.45, bk);
            bed_sub_hn = clamp(bhC / 0.10, 0.0, 1.0);
            float gl = max(dot(mate, vec3(0.3, 0.5, 0.2)), 0.03);
            vec3 sc = gl * mix(vec3(1.35, 1.15, 1.05), vec3(1.05, 1.0, 0.95), fract(bid * 5.3)) *
                      mix(0.55, 1.45, fract(bid * 23.1));
            sc = mix(sc, gl * vec3(1.75, 1.20, 1.05), step(0.70, fract(bid * 3.1)));     // pink-brown
            sc = mix(sc, gl * vec3(0.55, 0.55, 0.60), step(0.86, fract(bid * 9.7)));     // dark
            sc = mix(sc, gl * vec3(2.20, 2.10, 1.95), step(0.92, fract(bid * 17.9)));    // pale
            sc *= mix(0.85, 1.15, noise2(bp * 90.0 + bid * 40.0));
            mate = mix(mate, mix(mate * 0.45, sc, smoothstep(0.0, 0.2, bk)), bwA) * mix(1.0, mix(0.10, 1.0, crev), bwA);
        }
        bed_sub_hn = (bwA > 0.01) ? bed_sub_hn : 0.5;
        // (forced wet, growth on the up-facing bed - its height raises the displacement's height
        //  byte -, the tint by depth: shore_wet.glsl, as for the bed seen through the surface)
        if (!wb_done && SW_ON(1)) mate = mix(mate, sw_wet_albedo(mate, 1.0), bed_sub);
        if (!wb_done) {
            float below = rm_wl_here - pos.y;
            float gM = sw_growth(pos.xz, bed_sub_hn, nor.y, below);
            if (gM > 0.0) {
                float gh;
                vec3  gc = sw_growth_col(pos.xz, gh);
                mate = mix(mate, gc, gM);
                // (height h -> saturate(M 0.25 mossH + (2 - M) h), the reference's; never quite 0 within reach)
                if (GND_SSDM && t < kSsdmReach) g_gnd_ssdm_h = max(clamp(gM * 0.25 * gh + (2.0 - gM) * (g_gnd_ssdm_h / kGndSsdmMax), 0.0, 1.0) * kGndSsdmMax, 0.006 * kGndSsdmMax);
            }
            float rk;
            mate = mix(mate, sw_bed_tint(mate, below, clamp(scene.water_color.rgb * 2.5, vec3(0.01), vec3(0.9)), rk), bed_sub);
        }
    }
    // Pebbles: each stone its own colour (greys, tans, a few dark and a few
    // pale ones), darker round its rim where it sits in the soil.
    float peb_cover = 0.0;
    if (t < 26.0) {
        float pw = brunaLoose * (1.0 - g_rm_tidy) * (1.0 - smoothstep(10.0, 26.0, t)) * (1.0 - plateauWeight(pos.xz)) * (1.0 - bed_sub);   // the bed has its own stones
        if (pw > 0.01 && peb0_h > 0.0) {
            float id = peb0_id, k = peb0_k;
            // Brightness relative to the soil they lie on (the ground palette
            // varies a lot), stone-grey rather than soil-coloured.
            float gl  = max(dot(mate, vec3(0.3, 0.5, 0.2)), 0.02);
            if (g_bruna_drift > 0.0) gl = min(gl, 0.16);      // (the rock's own, not the thin snow's)
            vec3 pc0 = gl * mix(vec3(1.25, 1.22, 1.18), vec3(1.55, 1.38, 1.15), fract(id * 5.3)) *
                       mix(0.80, 1.25, fract(id * 23.1));
            pc0 = mix(pc0, gl * vec3(0.50, 0.52, 0.58), step(0.82, fract(id * 3.1)));     // dark basalt
            pc0 = mix(pc0, gl * vec3(2.30, 2.25, 2.10), step(0.90, fract(id * 9.7)));     // pale quartz
            pc0 = mix(pc0, gl * vec3(1.70, 1.05, 0.80), step(0.87, fract(id * 17.9)));    // red sandstone
            pc0 = mix(pc0, gl * vec3(0.95, 1.05, 1.20), step(0.88, fract(id * 41.3)));    // blue-grey slate
            if (GND_LAYERS) {
                // (2026-12-09: with the ground's layers the stones are pieces of the SAME rock - the scree scan's
                //  grain, each stone its own cut of it, in the rock layer's tone, a little lighter or darker and
                //  warmer or cooler per stone; a few dark, a few pale. No soil-relative rainbow, no drawn veins.)
                vec3  mC = max(textureLod(u_albedo[43], vec2(0.5), 12.0).rgb, vec3(0.02));
                float lodp = log2(max(t * 2.0 * scene.viewport.w * 1.3 * float(textureSize(u_albedo[43], 0).x), 1.0));
                vec3  sc = textureLod(u_albedo[43], pos.xz * 1.3 + vec2(id * 37.0, id * 91.0), lodp).rgb / mC;
                // (2026-12-10, agent "polish": their BRIGHTNESS as before - 1.25 x the ground they lie on, the old rule's mean -,
                //  the hue the rock's: tied to the rock palette alone they came out darker than the soil's stones had been,
                //  and the near rocky ground 2 - 9 % darker with them)
                vec3  rc = sqrt(scene.rm_rock.rgb * mC);
                rc *= 1.27 * gl / max(dot(rc, vec3(0.3, 0.5, 0.2)), 0.01);
                pc0 = clamp(sc, vec3(0.35), vec3(2.2)) * rc * mix(0.72, 1.30, fract(id * 23.1))
                      * mix(vec3(1.06, 1.0, 0.93), vec3(0.94, 1.0, 1.07), fract(id * 5.3));
                pc0 = mix(pc0, pc0 * 0.55, step(0.86, fract(id * 3.1)));
                pc0 = mix(pc0, pc0 * 1.55, step(0.92, fract(id * 9.7)));
            } else {
            // Veins / banding across some stones.
            pc0 *= 1.0 + 0.22 * step(0.6, fract(id * 6.1)) *
                         sin(dot(pos.xz, vec2(cos(id * 40.0), sin(id * 40.0))) * 260.0 + id * 9.0);
            }
            if (peb0_sz > 3.5) {
                // Big stones: weathered, moss and lichen on top.
                float ms = tile_noise2(pos.xz, 11.0, vec2(id * 20.0)) * 0.6 + tile_noise2(pos.xz, 37.0, vec2(0.0)) * 0.4;
                pc0 = mix(pc0, gl * vec3(0.55, 1.05, 0.40), smoothstep(0.50, 0.72, ms) * smoothstep(0.35, 0.8, k) * step(0.35, fract(id * 2.7)));
                pc0 = mix(pc0, gl * vec3(1.9, 1.85, 1.5), smoothstep(0.80, 0.86, tile_noise2(pos.xz, 55.0, vec2(3.0))) * 0.7);   // lichen spots
            }
            // (the white sandstone country - sandstone_region.glsl: its stones are bits of the sandstone,
            //  cream, buff, pink and ochre, a few varnished dark - not the mixed greys, slate and quartz)
            float peb_sw = sand_ground(pos.xz);
            if (peb_sw > 0.01) {
                vec3 ps = mix(vec3(0.62, 0.55, 0.43), vec3(0.60, 0.44, 0.34), fract(id * 5.3));
                ps = mix(ps, vec3(0.58, 0.40, 0.22), step(0.80, fract(id * 17.9)));       // ochre
                ps = mix(ps, vec3(0.22, 0.15, 0.10), step(0.92, fract(id * 3.1)));        // varnished
                ps *= mix(0.80, 1.10, fract(id * 23.1));
                pc0 = mix(pc0, ps, smoothstep(0.1, 0.5, peb_sw));
            }
            // (dry country: buff, brown and red stones, a few dark with varnish; neither moss nor lichen)
            float peb_dry = rm_dry_on() ? smoothstep(0.50, 0.70, rm_dry(pos.xz)) : 0.0;
            if (peb_dry > 0.01) {
                vec3 ps = mix(vec3(0.340, 0.250, 0.165), vec3(0.390, 0.225, 0.135), fract(id * 5.3));
                ps = mix(ps, vec3(0.480, 0.385, 0.270), step(0.86, fract(id * 9.7)));
                ps = mix(ps, vec3(0.140, 0.092, 0.066), step(0.80, fract(id * 3.1)));
                pc0 = mix(pc0, ps * mix(0.80, 1.12, fract(id * 23.1)), peb_dry);
            }
            pc0 *= mix(0.85, 1.15, tile_noise2(pos.xz, 140.0, vec2(id * 50.0)));                    // speckle
            // Salt-worn flint, warm shingle and an occasional milky stone.
            // Keep the rock's fine structure, lose the bright lichen on top.
            float shingle = rm_bay;
            if (shingle > 0.0) {
                vec3 worn = mix(vec3(0.105, 0.097, 0.086), vec3(0.31, 0.225, 0.15), fract(id * 5.3));
                worn = mix(worn, vec3(0.43, 0.37, 0.28), step(0.88, fract(id * 9.7)));
                pc0 = mix(pc0, mix(worn, min(pc0, vec3(0.42)), 0.17), shingle);
                nor = normalize(mix(nor, g_nrm_plain, shingle * 0.38));
            }
            // IN THE SOIL (2026-12-09, agent "stones"; terrain_rm_pebbles.glsl "A STONE IN THE SOIL"): k is the stone's
            // height over the soil here (0 where it goes in, < 0 on the soil banked round it). Its lower part wears
            // the soil it lies in - the colour of the ground under it, a little darker, fading out up its side - and
            // only the last few millimetres at the line are in shade; the soil round it takes the contact shade.
            // (Was: a stone's own rim darkened to 0.40, on soil of the ground's colour: a dark outline drawn round
            //  a picture laid on the ground.)
            vec3 soil = mate;
            float foot = 1.0 - smoothstep(0.0, 0.30, k);
            pc0 = mix(pc0, soil * 0.80, foot * 0.75);
            pc0 *= mix(0.72, 1.0, smoothstep(0.0, 0.08, k));
            peb_cover = smoothstep(0.0, 0.05, k) * pw;
            mate = mix(mate, pc0, peb_cover);
        }
        if (pw > 0.01) mate *= 1.0 - 0.45 * g_pebN_ao * (1.0 - peb_cover) * min(pw * 1.5, 1.0);      // (the contact shade round a stone: g_peb_ao)
    }
    // Roots across the forest floor (their height: terrain_rm_main_ground.glsl gnd_root): bark-dark, paler along the top.
    if (gnd_root > 0.01) mate = mix(mate, vec3(0.060, 0.044, 0.030) * mix(0.8, 1.5, smoothstep(0.5, 1.0, gnd_root)), smoothstep(0.25, 0.6, gnd_root));
    // [bomb 2026-12-03] a bomb's crater is earth: no turf colour, no field, no roots' soil over it (crater_earth, terrain_rm_shading_helpers.glsl)
    // The old snow over clods, turf, litter and painted pebbles (real stones are meshes and stand out by themselves).
    if (old_snow > 0.01) {
        // (the edge itself crisp, and the ground under the lip in its shade and wet from it)
        float lie = smoothstep(0.30, 0.62, old_snow); peb_cover *= 1.0 - lie;
        mate *= 1.0 - 0.42 * smoothstep(0.02, 0.30, old_snow);
        if (lie > 0.5) peb0_h = -1.0;      // (what is covered shades nothing: part 4)
        mate = mix(mate, old_snow_c * (1.0 - 0.10 * smoothstep(0.35, 1.1, length(old_snow_lip))), lie);
        nor = normalize(mix(nor, old_snow_n, lie));
        if (GND_SSDM && g_gnd_ssdm_h > 0.0) g_gnd_ssdm_h = mix(g_gnd_ssdm_h, clamp(old_snow_h, 0.006 * kGndSsdmMax, kGndSsdmMax), lie);
    }
    // THE CONE'S SNOW LIES OVER ALL THIS TOO (2026-12-30). brunaGround had laid it before the clods, the stalks and the painted pebbles: they
    // came back on top, each as bright as the snow - a summit of terrazzo, stones like cream and green pictures with a grey rim.
    if (g_bruna_drift > 0.01) {
        float lie = smoothstep(0.30, 0.62, g_bruna_drift); peb_cover *= 1.0 - lie;
        if (lie > 0.5) peb0_h = -1.0;
        mate = mix(mate, g_bruna_snow_c, lie);
        nor = normalize(mix(nor, g_bruna_snow_n, lie));
        if (GND_SSDM && g_gnd_ssdm_h > 0.0) g_gnd_ssdm_h = mix(g_gnd_ssdm_h, clamp(g_bruna_snow_h, 0.006 * kGndSsdmMax, kGndSsdmMax), lie);
    }
#if !defined(VIBE_WATER) && !defined(VIBE_LITE) && !defined(VIBE_BAKE)
    // PRINTS IN THE OLD SNOW: the high ground's snow is there all year, and winter's prints (below) only know winter's sheet.
    // The same sole pressed into the same height, its walls in the normal, its floor packed and in the low sun's shade.
    if (t < 30.0 && g_foot_r2 > 0.0 && dot(pos.xz - g_foot_c, pos.xz - g_foot_c) < g_foot_r2) {
        float lie = max(smoothstep(0.30, 0.62, old_snow), smoothstep(0.35, 0.75, g_bruna_drift));
        if (lie > 0.01) {
            const float e = 0.018;
            float d0 = foot_prints(pos.xz);
            vec2 g = vec2(foot_prints(pos.xz + vec2(e, 0.0)) - foot_prints(pos.xz - vec2(e, 0.0)),
                          foot_prints(pos.xz + vec2(0.0, e)) - foot_prints(pos.xz - vec2(0.0, e))) * (0.5 / e);
            g *= min(1.0, 1.4 / max(length(g), 1e-4));
            nor = normalize(nor + vec3(g.x, 0.0, g.y) * lie * (1.0 - smoothstep(20.0, 30.0, t)));
            if (d0 > 0.002) {
                float shade = 0.0;
                vec3 sun = scene.sun_direction.xyz;
                if (sun.y > 0.02) {
                    vec2 dir = normalize(sun.xz + vec2(1e-5));
                    float rise = sun.y / max(length(sun.xz), 1e-3);
                    for (int k = 1; k <= 4; ++k) {
                        float x = 0.025 * float(k);
                        shade = max(shade, smoothstep(0.0, 0.012, (d0 - foot_prints(pos.xz + dir * x)) - x * rise));
                    }
                }
                mate *= mix(vec3(1.0), vec3(0.66, 0.76, 0.93), smoothstep(0.0, 0.05, d0) * lie);
                mate *= 1.0 - 0.5 * shade * lie;
                if (GND_SSDM && g_gnd_ssdm_h > 0.0) g_gnd_ssdm_h = max(g_gnd_ssdm_h - 0.8 * d0 * lie, 0.006 * kGndSsdmMax);
            }
        }
    }
#endif
    if (scene.crater_info.x > 0.5) mate = crater_earth(mate, pos);
    // Road: trodden dirt verge, then the cobbles. The procedural palette
    // above is authored darker than texture albedo (rock 0.10 vs
    // ~0.33), so the cobble texture is scaled toward that range.
    if (rm_road.x + rm_road.y > 0.001) {
        const float kRmAlbedoScale = 0.50;
        // Trodden dirt verge: the scanned soil set for structure (grit,
        // pebbles, ruts) instead of one flat colour, broken up at two scales.
        {
            vec3 soil = textureLod(u_albedo[9], pos.xz * 0.55, rm_road_lod).rgb /
                        max(textureLod(u_albedo[9], pos.xz * 0.55, 12.0).rgb, vec3(0.03));
            float vn = tile_noise2(pos.xz, 0.9, vec2(0.0)) * 0.6 + tile_noise2(pos.xz, 3.7, vec2(0.0)) * 0.4;
            vec3 verge = vec3(0.105, 0.078, 0.052) * clamp(soil, vec3(0.45), vec3(1.8)) * mix(0.72, 1.25, vn);
            // (under the paving too: it is what shows in a missing stone's hole, between the
            //  single stones of the ragged edge, and - darker, damp - in the joints)
            mate = mix(mate, verge, max(rm_road.y, rm_road.x));
        }
        // The paving: sandy limestone, the scan's grain kept, the joints darkened by the paving's height,
        // stone-to-stone tones (road_paving.glsl - the stone bridge's deck uses the same).
        vec3 cob = rp_cobble_colour(textureLod(u_albedo[kRmMatRoad], rm_road_uv, rm_road_lod).rgb * kRmAlbedoScale,
                                    dot(textureLod(u_albedo[kRmMatRoad], rm_road_uv, 12.0).rgb * kRmAlbedoScale, vec3(0.2126, 0.7152, 0.0722)),
                                    rm_cob_h, pos.xz);
        {   // (the wheel lines of terrain_rm_main_ground.glsl: dirt in the joints, the tops rubbed pale)
            float lat = abs(rm_road_uv.x) * RM_ROAD_TILE;
            float line = 1.0 - smoothstep(0.16, 0.46, abs(lat - min(0.75, 0.5 * scene.road_info.y)));
            line *= mix(0.45, 1.0, tile_noise2(pos.xz, 0.11, vec2(61.0)));
            cob *= mix(1.0, mix(0.70, 1.07, smoothstep(0.3, 0.8, rm_cob_h)), line);
        }
        // Old paving (terrain_rm_main_ground.glsl "Old, hand-laid paving"): a sunk stone is
        // dirtier; earth stands in the joints, and moss on the earth toward the edges.
        cob *= mix(0.78, 1.0, smoothstep(0.4, 1.0, rm_cob_sink));
        if (rm_cob_fill > 0.001) {
            vec3 joint = mate * 0.72;
            joint = mix(joint, vec3(0.026, 0.038, 0.016) * mix(0.7, 1.3, tile_noise2(pos.xz, 9.0, vec2(5.0))), rm_cob_moss);
            cob = mix(cob, joint, rm_cob_fill);
        }
        mate = mix(mate, cob, rm_road_wx);       // (by height at the paving's edge: terrain_rm_main_ground.glsl)
    }
    // Wind-blown sand on the paving has its own colour and coverage.
    float coast = shoreline_sand * (1.0 - smoothstep(15.0, 24.0, t));
    float drift = sand_cov;
    if (drift > .001) {
        float ripple = sand_rip;
        float sv = tile_noise2(pos.xz, 3.1, vec2(40.0)) * 0.6 + tile_noise2(pos.xz, 23.0, vec2(0.0)) * 0.4;
        vec3 sand = vec3(0.265, 0.215, 0.145) * mix(0.84, 1.12, sv) * mix(0.80, 1.0, drift);
        // The grains themselves: pale quartz and dark mineral specks, coarser and darker in
        // the ripples' troughs (where the heavy grains collect), finer and paler on the crests.
        {
            float gk1 = 1.0 - smoothstep(1.5, 7.0, t), gk2 = 1.0 - smoothstep(0.6, 3.0, t);
            float g1 = tile_noise2(pos.xz, 190.0, vec2(3.0)), g2 = tile_noise2(pos.xz, 610.0, vec2(11.0));
            sand *= 1.0 + (g1 - 0.5) * 0.30 * gk1 + (g2 - 0.5) * 0.34 * gk2;
            float dark = smoothstep(0.74, 0.80, tile_noise2(pos.xz, 260.0, vec2(71.0))) * gk1 * mix(1.0, 0.65, ripple);
            sand = mix(sand, sand * vec3(0.42, 0.40, 0.40), dark * 0.75);
            float pale = smoothstep(0.80, 0.86, tile_noise2(pos.xz, 330.0, vec2(19.0))) * gk1;
            sand = mix(sand, sand * 1.35 + 0.02, pale * 0.6);
            sand *= mix(0.95, 1.03, ripple);       // (was 0.86 .. 1.07: with the normal's share, corduroy)
        }
        mate = mix(mate, sand, drift);
    }
    // A step can fall on either surface. Wet sand packs darker; the same
    // heel and toe depressions cast a short shadow on both kinds of sand.
    float print_w = max(sand_cov, coast);
    if (print_w > .001 && t < 30.0) {
        float depth = foot_depth(pos.xz);
        if (depth > .002) {
            float wet = coast * (1.0 - dry_beach);
            vec3 packed = mix(vec3(.80), vec3(.46, .47, .50), wet);
            float shade = 0.0;
            vec3 sun = scene.sun_direction.xyz;
            if (sun.y > .02) {
                vec2 dir = normalize(sun.xz + vec2(1e-5));
                float rise = sun.y / max(length(sun.xz), 1e-3);
                for (int k = 1; k <= 4; ++k) {
                    float x = .02 * float(k);
                    float wall = (depth - foot_depth(pos.xz + dir*x)) * mix(.45, .8, wet);
                    shade = max(shade, smoothstep(0.0, .008, wall - x*rise));
                }
            }
            mate *= mix(vec3(1), packed, smoothstep(0.0, .05, depth) * print_w);
            mate *= 1.0 - .45 * shade * print_w;
        } else if (coast > .01 && dry_beach > .01 && t < 9.0 &&
                   dot(pos.xz-g_foot_c,pos.xz-g_foot_c) <= g_foot_r2) {
            // Crumbs on the rim, only within the active trail's bounds.
            vec2 e = vec2(.035, 0);
            float rim = max(max(foot_prints(pos.xz + e), foot_prints(pos.xz - e)),
                            max(foot_prints(pos.xz + e.yx), foot_prints(pos.xz - e.yx)));
            mate *= 1.0 + .18 * smoothstep(.0, .03, rim) * dry_beach * coast * (1.0 - smoothstep(5.,9.,t));
        }
    }

    // A highway's surface (hw_* from terrain_rm_main_ground.glsl; rm_hw_asphalt).
    // [road 2026-12-03] (the fringe beyond the verge: dull trodden ground and litter where the blades begin thin)
    if (hw_fringe > 0.001) mate = mix(mate, mate * vec3(0.84, 0.77, 0.62) * mix(0.8, 1.2, tile_noise2(pos.xz, 1.3, vec2(61.0))), 0.7 * hw_fringe);
    // [hill track 2026-12-04] A cut track's banks (hw_bank / hw_fill: terrain_rm_main_ground.glsl): the CUT is fresh subsoil -
    // ochre-brown earth with stones standing out of it, banded where the layers run, paler toward its top, a few roots
    // and tufts hanging over its rim; the FILL is spoil the land's cover has partly taken back: earth in patches
    // through a thinner, duller green.
    if (hw_bank + hw_fill > 0.001) {
        float n1 = tile_noise2(pos.xz, 1.1, vec2(17.0)), n2 = tile_noise2(pos.xz, 4.3, vec2(5.0));
        float layer = 0.5 + 0.5 * sin(pos.y * 5.2 + 3.0 * n1);
        vec3 sub = mix(vec3(0.205, 0.150, 0.095), vec3(0.245, 0.195, 0.130), layer * 0.6 + 0.4 * n2) * mix(0.82, 1.15, n1);
        sub = mix(sub, vec3(0.20, 0.19, 0.17) * mix(0.7, 1.2, n2), 0.30 * smoothstep(0.62, 0.78, tile_noise2(pos.xz, 6.0, vec2(31.0))));      // (gravelly patches; the stones themselves are the stone carpet's - they were painted here as flat grey blots)
        sub = mix(sub, mix(vec3(0.055, 0.068, 0.030), mate * 0.6, 0.3), smoothstep(0.55, 0.8, tile_noise2(pos.xz, 0.7, vec2(9.0))) * 0.55);      // (tufts that have slid down / taken root)
        // (2026-12-24, the owner: rocky sand with "much more smaller rocks, blended in": the land's own scree lies through the earth
        //  in the patches where the stones lie - stone_carpet.glsl - and more of it between them, so the bank is stony from afar)
        float gravel = smoothstep(0.38, 0.66, tile_noise2(pos.xz, 0.19, vec2(57.0)) * 0.6 + tile_noise2(pos.xz, 0.71, vec2(11.0)) * 0.4);
        mate = mix(mate, sub, hw_bank * mix(0.88, 0.30, gravel));
        vec3 spoil = mix(mate * vec3(0.85, 0.80, 0.70), vec3(0.165, 0.130, 0.090) * mix(0.8, 1.2, n2), smoothstep(0.45, 0.70, n1) * 0.75);
        mate = mix(mate, spoil, hw_fill * 0.8);
    }
    if (hw_pave + hw_verge + hw_dbody > 0.001) {
        vec3 grav = rm_at_albedo(kRmMatGravel, gv_at, hw_lod + 0.6) * 0.50;
        grav *= mix(0.78, 1.12, tile_noise2(pos.xz, 0.6, vec2(2.0))) * vec3(1.0, 0.97, 0.92);
        // [road 2026-12-03] THE SHOULDER: gravel with earth through it in patches (no two metres alike), the
        // strip the wheels have pressed dark and fine, single pale stones, and the land's own cover back in
        // tufts (hw_* from terrain_rm_main_ground.glsl).
        vec3 earth = vec3(0.150, 0.118, 0.084) * mix(0.80, 1.18, tile_noise2(pos.xz, 0.22, vec2(41.0)));
        // (2026-12-27, the owner: "more realism ... near roads": the earth is a scan now - trodden soil with its small stones
        //  and first tufts, kRmMatVerge -, not a flat colour under drawn blots; the gravel lies along the asphalt and in patches)
        vec3 shoulder = grav;
        if (hw_soil > 0.001) shoulder = mix(grav, rm_at_albedo(kRmMatVerge, vg_at, vg_lod) * vec3(0.60, 0.59, 0.60) * mix(0.80, 1.14, tile_noise2(pos.xz, 0.22, vec2(41.0))), hw_soil);
        shoulder = mix(shoulder, shoulder * vec3(0.66, 0.63, 0.60), hw_wear);
        // (the land's own cover comes back through it toward its outer edge)
        float grav_w = hw_verge * (1.0 - 0.55 * smoothstep(hw_vout - 1.0, hw_vout + 0.6, hw_ad) * tile_noise2(pos.xz, 1.9, vec2(0.0)));
        // (close by the gravel thins out stone by stone: the land comes up between the stones first)
        if (GND_SSDM && t < 45.0 && hw_pave < 0.5) grav_w = mix(rm_height_blend(0.45, hw_hgt, grav_w), grav_w, smoothstep(20.0, 45.0, t));
        // (a tuft: low growth and its litter over the gravel - dull, not the lawn's green: no blades stand here)
        // (2026-12-27: the land's own floor, a little worn, coming up between the stones - blades do stand there now, veg_stream.cpp)
        float tuft_w = t < 45.0 ? mix(rm_height_blend(hw_hgt, 0.45, hw_tuft), hw_tuft, smoothstep(20.0, 45.0, t)) : hw_tuft;
        shoulder = mix(shoulder, mate * vec3(0.94, 0.88, 0.76), 0.92 * tuft_w);
        mate = mix(mate, shoulder, grav_w);
        // A DIRT ROAD (hw_dbody): compacted earth with the gravel through it; two wheel ruts pressed fine and
        // dark, hollows in them darker still (damp), the crown between them stony and in places grown over,
        // the edges paler and loose.
        if (hw_dbody > 0.001) {
            float dm = abs(hw_d) * hw_wk;       // (metres from the middle)
            vec3 body = mix(earth * (1.05 + 0.7 * hw_hgt), grav * 1.05, 0.40);
            body = mix(body, grav * 1.15, 0.5 * smoothstep(1.5, 2.5, dm));
            // (the ruts: fine earth pressed dark - and what the wheels push out lies pale and stony beside them)
            body *= 1.0 + 0.16 * smoothstep(0.05, 0.5, hw_rut) * (1.0 - smoothstep(0.5, 0.95, hw_rut));
            vec3 compact = mix(earth * (0.52 + 0.43 * hw_hgt), grav * 0.84, 0.29);
            body = mix(body, compact, smoothstep(0.16, 0.92, hw_rut));
            body = mix(body, compact * vec3(0.63,0.65,0.70), hw_hole);
            body = mix(body, vec3(0.060, 0.074, 0.034) * (0.8 + 0.5 * tile_noise2(pos.xz, 3.0, vec2(9.0))), 0.8 * hw_crg * (1.0 - smoothstep(0.40, 0.80, hw_hgt)));
            // [roads 2026-12-05] the loose stones on it (terrain_rm_main_ground.glsl), grey-brown, each its own shade
            body = mix(body, vec3(0.200, 0.188, 0.170) * mix(0.60, 1.25, tile_noise2(pos.xz, 5.0, vec2(5.0))), hw_stone);
            mate = mix(mate, body, hw_dbody);
        }
        if (hw_pave > 0.001) {
            vec3 tex = rm_at_albedo(kRmMatAsphalt, hw_at, hw_lod) * 0.50;
            float gl = 0.0, lvl = 1.0;
            vec3 asph = rm_hw_asphalt(pos.xz, hw_d, hw_s, t, tex, hw_hgt, hw_wk, hw_mk, gl, lvl);
            // (cracks, tarred joints and ruts sink, a patch stands proud: the height written for the
            //  screen-space displacement, by a factor - within its reach only)
            if (GND_SSDM && g_gnd_ssdm_h > 0.0) g_gnd_ssdm_h = max(g_gnd_ssdm_h * mix(1.0, lvl, hw_pave), 0.006 * kGndSsdmMax);
            // [road 2026-12-03] a dirt road's mouth: the dust the lorries carry out lies in the asphalt's pores
            if (hw_spill > 0.001) { float du = hw_spill * mix(0.35, 0.75, tile_noise2(pos.xz, 0.4, vec2(23.0))); asph = mix(asph, earth * (1.15 - 0.5 * hw_hgt), 0.55 * du); gl *= 1.0 - 0.7 * du; }
            mate = mix(mate, asph, hw_pave);
            hw_gloss = gl * hw_pave;
            // (winter: the ploughed asphalt is wet with melt and salt - darker, glossy - where no slush lies)
            if (g_snow > 0.01) {
                float wet = smoothstep(0.1, 0.5, g_snow) * hw_pave * (1.0 - snow_cov);
                mate *= mix(1.0, 0.70, wet);
                hw_gloss = max(hw_gloss, 0.55 * wet);
            }
        }
    }
    // THE WALKING TRAILS (trails.glsl; worked out in terrain_rm_main_ground.glsl): the land's own soil, trodden bare - darker and
    // smoother where it is pressed, stony where water has run, pale fine silt where it let go of what it carried; and the
    // short, dull grass at the edge that feet and drip have thinned.
    if (tr.x + tr.w > 0.004) {
        float far = smoothstep(20.0, 60.0, t);
        float n1 = mix(tile_noise2(pos.xz, 2.1, vec2(14.0)), 0.5, far), n2 = tile_noise2(pos.xz, 0.31, vec2(52.0));
        vec3 soil = mix(vec3(0.158, 0.122, 0.086), clamp(mate, vec3(0.05), vec3(0.24)) * vec3(1.12, 0.96, 0.84), 0.30) * mix(0.82, 1.16, n2);
        soil *= mix(1.10, 0.80, smoothstep(0.55, 0.95, tr.x) * smoothstep(0.25, 0.7, n1));                  // (pressed: dark, not everywhere)
        float grit = mix(tile_noise2(pos.xz, 9.0, vec2(31.0)), 0.55, far), fine = mix(tile_noise2(pos.xz, 27.0, vec2(8.0)), 0.5, smoothstep(6.0, 16.0, t));
        soil *= 0.86 + 0.28 * fine;
        // (the land's own stone, half buried: near the soil's tone. On a steep face, where the ground plan stretches it, it fades to grit)
        vec3 stone = mix(vec3(0.168, 0.158, 0.144), clamp(mate, vec3(0.05), vec3(0.22)), 0.35) * mix(0.60, 1.15, mix(tile_noise2(pos.xz, 11.0, vec2(5.0)), 0.5, far));
        soil = mix(soil, stone, smoothstep(0.62, 0.74, grit) * smoothstep(0.55, 0.85, nor.y) * (0.18 + 0.82 * tr.z) * (1.0 - 0.8 * tr.w));
        soil *= 1.0 - 0.34 * tr.z * (1.0 - smoothstep(0.55, 0.70, grit));                                  // (a gully's bed between its stones: damp)
        soil = mix(soil, vec3(0.205, 0.168, 0.122) * (0.78 + 0.26 * fine + 0.18 * n1), 0.60 * tr.w);
        // (on lava and dark rock the feet grind the land's own stone: a track of ash, a little paler than what lies beside it)
        float mx = max(mate.r, max(mate.g, mate.b)), ash = (1.0 - smoothstep(0.045, 0.110, mx)) * (1.0 - smoothstep(0.25, 0.45, (mx - min(mate.r, min(mate.g, mate.b))) / max(mx, 1e-3)));
        soil = mix(soil, soil * 0.10 + mate * vec3(1.45, 1.36, 1.27), ash);
        // (in a wood, 2026-12-26: needles and leaves drift over the path from its sides - the middle, where the feet go, stays bare and paler
        //  than the floor beside it, so that the way shows in the shade)
        if (tr_lie.x > 0.01) {
            float strew = mix(tile_noise2_rot(pos.xz, vec3(4, 3, 5), vec2(5.2), vec2(3.0)), 0.5, far), bits = mix(tile_noise2(pos.xz, 34.0, vec2(71.0)), 0.5, smoothstep(5.0, 13.0, t));
            vec3 leaf = mix(vec3(0.112, 0.066, 0.034), vec3(0.205, 0.128, 0.056), bits) * mix(0.72, 1.12, n2);
            leaf = mix(leaf, vec3(0.052, 0.070, 0.028), 0.55 * smoothstep(0.62, 0.80, n1) * (1.0 - smoothstep(0.4, 0.8, tr.x)));      // (moss at the edge)
            float lies = smoothstep(0.30, 0.62, strew + 0.42 * (1.0 - smoothstep(0.35, 0.95, tr.x)) - 0.12) * smoothstep(0.24, 0.52, bits + 0.30 * strew);
            soil = mix(soil * mix(1.0, 1.30, tr_lie.x * smoothstep(0.55, 0.95, tr.x)), leaf, 0.86 * lies * tr_lie.x * (1.0 - 0.7 * tr.z) * (1.0 - tr_lie.y));
        }
        // (mud: by the water and in hollows - nearly black, smooth, with a shine where it stands wet; the stones in it sink)
        if (tr_lie.y > 0.01) {
            float pool = smoothstep(0.40, 0.68, 0.7 * n1 + 0.3 * mix(tile_noise2(pos.xz, 4.3, vec2(66.0)), 0.5, far)), mud = tr_lie.y * smoothstep(0.15, 0.55, tr.x);
            soil = mix(soil, vec3(0.060, 0.046, 0.033) * mix(1.25, 0.70, pool) * (0.90 + 0.20 * fine), 0.88 * mud);
            hw_gloss = max(hw_gloss, mud * mix(0.05, 0.30, pool) * (1.0 - hw_pave));
        }
        float edge = t < 45.0 ? mix(rm_height_blend(0.35 + 0.5 * n1, 0.45, tr.x), tr.x, smoothstep(20.0, 45.0, t)) : tr.x;
        mate = mix(mate, mate * vec3(0.98, 0.86, 0.72), 0.7 * smoothstep(0.0, 0.25, tr.x) * (1.0 - edge));
        mate = mix(mate, soil, clamp(edge, 0.0, 1.0));
    }
    // Keep green cover beneath the blades and beyond their draw range.
    // Broad changes in growth, faint mower passes and fine leaf texture.
    if (plantedTurf > 0.0) {
        float patchiness = tile_noise2_rot(pos.xz, vec3(4,3,5), vec2(0.36), vec2(3.0));
        float blade = (tile_noise2(pos.xz, 6.7, vec2(12.0)) - 0.5) * (1.0 - smoothstep(18.0, 65.0, t));
        float pass = sin(pos.z * 2.2 + 0.4 * patchiness);
        vec3 lawn = mix(vec3(0.050, 0.088, 0.027), vec3(0.106, 0.162, 0.054), patchiness) * mix(vec3(1.0), g_gl_turf_k, g_gl_turf_w);
        mate = mix(mate, lawn * (1.0 + 0.065 * pass + 0.40 * blade), 0.94 * plantedTurf * (1.0 - hw_pave));
    }
    // A close-cut grass apron between the white line, beds and rail.
    // Follow the turn with alternating mower passes. Leave the road
    // edge, rain, snow and subsequent wheel marks intact.
    if (circuit_bounds(pos.xz) && hw_ad < 22.0 && hw_ad > 5.4 &&
        abs(rm_hw_width(pos.xz) - 250.0 / 255.0) < 0.0015) {
        float band = abs(hw_d) * 0.98;
        float turf = (1.0 - hw_pave) * smoothstep(5.40, 5.82, band) *
                     (1.0 - smoothstep(15.8, 21.0, band));
        if (turf > 0.004) {
            float stripe = smoothstep(-0.12, 0.12, sin(band * 1.72 + 0.10 * tile_noise2(pos.xz, 0.8, vec2(5.0)))) - 0.5;
            float clump = tile_noise2(pos.xz, 0.55, vec2(3.0)), dry = smoothstep(0.52, 0.86, tile_noise2(pos.xz, 0.13, vec2(44.0)));
            // (the matted lawn's scan (slot 8), its light and dark deepened: leaves, not a green blur; its own mean taken out)
            const int kLawn = 8;
            float ct = TILE_CELL(1.5), lodT = log2(max(t * 2.0 / max(scene.viewport.y, 1.0) / ct * float(textureSize(u_albedo[kLawn], 0).x), 1.0));
            vec3 leaf = rm_at_albedo(kLawn, rm_at(pos.xz / ct, lodT), lodT) / max(textureLod(u_albedo[kLawn], vec2(0.5), 12.0).rgb, vec3(0.02));
            leaf = clamp(pow(leaf, vec3(1.7)), vec3(0.12), vec3(3.2));
            vec3 lawn = mix(vec3(0.055, 0.105, 0.029), vec3(0.105, 0.150, 0.046), 0.65 * clump);
            lawn = mix(lawn, vec3(0.150, 0.148, 0.066), 0.45 * dry);
            // (worn thin along the asphalt, where wheels drop off it: soil between the leaves)
            float worn = (1.0 - smoothstep(5.9, 7.0, band + 0.9 * (clump - 0.5))) * (0.35 + 0.65 * tile_noise2(pos.xz, 0.21, vec2(8.0)));
            lawn = mix(lawn, vec3(0.128, 0.104, 0.070), 0.62 * worn);
            mate = mix(mate, lawn * leaf * (1.0 + 0.24 * stripe), 0.95 * turf);
        }
    }
    // Winter: snow lies on the road in patches (thicker toward the verges),
    // and feet leave prints in the snow - pressed in, with depth: the print
    // is looked up where the line of sight meets its floor (parallax), its
    // walls tilt the normal and the low sun leaves part of the floor in shade.
    {
        float sn = g_snow;
        if (sn > 0.01 && !(scene.water_params.x > 0.5 && pos.y < scene.water_params.y)) {
            float cover = snow_cov;        // (set before the lighting, with the snow's own normal)
            g_snow_lie = cover;
            if (cover > 0.01) {
#ifdef VIBE_WATER
                mate = mix(mate, vec3(0.80, 0.83, 0.87), cover);
#else
                float slow = tile_noise2_rot(pos.xz, vec3(3.0, 4.0, 5.0), vec2(1.0 / 60.0, 1.0 / 23.0), vec2(6.0));
                mate = mix(mate, snow_tone(1.0, clamp(0.65 * snow_pack + 0.7 * slow - 0.2, 0.0, 1.0), 0.0) * snow_shade, cover);
#endif
                // Footprints: the print itself is in the marched surface; here
                // the pressed snow of its floor (denser, bluer) and the shade
                // the low sun leaves inside it.
                float dC = t < 30.0 ? snow_depth : 0.0;
                if (dC > 0.002) {
                    float shade = 0.0;
                    vec3 sd3 = scene.sun_direction.xyz;
                    if (sd3.y > 0.02) {
                        vec2 sdir = normalize(sd3.xz + vec2(1e-5));
                        float rise = sd3.y / max(length(sd3.xz), 1e-3);
                        // (a boot's print by its own few centimetres; a hole trodden in deep snow as far as its edge throws a shadow)
                        float reach = clamp(dC / rise, 0.10, 1.3);
                        int   kn = reach > 0.14 ? 9 : 4;
                        for (int k = 1; k <= kn; ++k) {
                            float x = float(k) / float(kn); x *= mix(1.0, x, float(kn > 4)) * reach;
                            shade = max(shade, smoothstep(0.0, 0.012 + 0.10 * x, (dC - foot_depth(pos.xz + sdir * x)) - x * rise));
                        }
                    }
                    float inside = smoothstep(0.0, 0.05, dC) * cover * (1.0 - 0.85 * g_snow_wall);
                    mate = mix(mate, mate * vec3(0.76, 0.84, 0.95), inside);
                    g_snow_press = inside;
                    mate *= mix(1.0, 0.5, shade * cover);
                }
            }
        }
    }
#if !defined(VIBE_WATER) && !defined(VIBE_LITE)
    // (the open ground's relief turns the normal last: getMaterial's slope rules above saw the landscape; under snow
    //  the snow's own surface shows, not the bumps under it - winter's, and the high ground's old snow (2026-12-30))
    float bare_k = (1.0 - snow_cov) * (1.0 - smoothstep(0.30, 0.62, max(old_snow, g_bruna_drift)));
    if (dot(tr_g, tr_g) > 1e-6) nor = normalize(nor - vec3(tr_g.x, 0.0, tr_g.y) * (nor.y * bare_k));
    if (gr_w * bare_k > 0.01) nor = normalize(nor - vec3(gr_g.x, 0.0, gr_g.y) * (nor.y * gr_w * bare_k));
#endif

    trk_rock = max(max(gnd_rockw, rm_cliff), peb_cover);
#endif /* ! VIBE_GROUND_READ */
    }   // (!rm_baked: opened in terrain_rm_main_ground.glsl)
#if !defined(VIBE_BAKE)
#if !defined(VIBE_WATER) && !defined(VIBE_LITE) && !defined(VIBE_MARCH_ONLY)
    if (GND_LAYERS && t > 12. && t < 120. && !water_only && hw_pave < .1 && g_snow < .3 &&
        pos.y > 68. && !rm_far_chart() && distance(pos.xz,brunaCentre) < 3300. && !RMDBG(1)) {
        vec3 gm;
        if (!rm_baked || !rm_bake_macro_n(pos,t,gm)) gm = nor;
        brunaDetail(pos,t,rd,gm,mate,nor);
    }
#endif
    if (hw_pave > 0.001 && t < 24.0 && !water_only && g_snow < 0.3)
        rm_hw_grain(pos.xz, t, dot(nor, -rd), hw_pave, mate);
    // Resolve grains after the cache (a near texel is already several grains
    // wide). Fade each band by the pixel footprint before it can sparkle.
    if (t < 13.0 && !water_only && g_snow < 0.3 && scene.water_params.x > 0.5 &&
        pos.y < scene.water_params.y + 8.0 && nor.y > 0.70 && rm_home_dist(pos.xz) > 1350.0) {
        float tide = rm_baked ? wl_at(pos.xz) : rm_bank.level;
        float up = pos.y - tide;
        float base = max(smoothstep(0.12, 0.45, rm_bay), 1.0 - smoothstep(0.45, 1.12, up));
        float cover = base * smoothstep(0.70,0.93,nor.y) * (1.0 - max(hw_pave, sand_cov));
        float px = t * 1.5 * scene.viewport.w;
        float coarse = cover * (1.0 - smoothstep(0.007,0.021,px));
        if (coarse > 0.01) {
            float g = tile_noise2_rot(pos.xz, vec3(3,4,5), vec2(67.0), vec2(9.0));
            float f = tile_noise2(pos.xz, 208.0, vec2(37.0));
            float fine = 1.0 - smoothstep(0.002,0.007,px);
            float packed = mix(0.40,1.0,smoothstep(0.16,0.96,up));
            // Dark mineral grains and flecks of crushed shell.
            float tint = (g - 0.5) * 0.34 - 0.37 * smoothstep(0.78,0.92,g);
            tint += fine * ((f - 0.5) * 0.56 + 0.44 * smoothstep(0.81,0.94,f));
            mate *= 1.0 + coarse * tint;
            nor = normalize(nor + vec3(g - 0.5, 0.0, fine * (f - 0.5)) * (0.24 * packed * coarse));
        }
    }
    // (VIBE_RM_SKIP=134217728: red where the material was worked out per pixel, not read from the
    //  baked ground texture - terrain_rm_bake.glsl)
    //  by reason: red not usable (water, castle), white and orange a steep face, magenta beyond the last level, yellow tracks,
    //  green footprints, blue not tried (a face the patch mesh cannot follow, or no texture this frame)
    g_dbg_mate = mate; g_dbg_nor = nor; g_dbg_mat = vec3(hw_pave, sand_cov, hw_gloss);
    if (RMDBG(134217728) && !rm_baked)
        mate = g_bake_t0 <= 0.0 || g_patch_steep > 0.0 ? vec3(0.0, 0.0, 0.8) : g_bake_why == 1 ? vec3(0.8, 0.0, 0.8)
             : g_bake_why == 2 ? vec3(0.0, 0.8, 0.0) : g_bake_why == 3 ? vec3(0.8, 0.8, 0.0)
             : g_bake_ma > 0.83 ? vec3(0.8) : g_bake_ma > 0.65 ? vec3(0.8, 0.3, 0.0) : vec3(0.8, 0.0, 0.0);     // (white: 44 to 60 degrees and no finer level there; orange: steeper)
    // The far ground carries the colour of the objects placed on it (ground_lsd.glsl: a capture
    // from above round the camera; nothing close by, where the meshes themselves are drawn).
    // After the material, baked or not: the capture is redrawn as objects come and go, so it is
    // not in the baked ground texture (whose far levels reach 1.6 km - terrain_rm_bake.glsl).
    {
        vec4 lsd = gfx_lsd(pos, t);
        if (lsd.a > 0.0) mate = mix(mate, lsd.rgb, lsd.a);
    }
    // Tracks (post_fx.cpp): snow pressed into a rut is packed - greyer and a little blue - and
    // its floor lies in its own shade; on a sunlit sheet that clips to white the relief alone
    // did not read.
    if (pfx_trk.d.trk_on > 0.5 && g_snow > 0.05 && t < 60.0) {
        vec2 trd = track_dr(pos.xz);
        float pk = clamp(trd.x * 14.0, 0.0, 1.0) * smoothstep(0.05, 0.4, g_snow) * (1.0 - 0.85 * g_snow_wall);
        mate *= mix(vec3(1.0), vec3(0.74, 0.80, 0.89), pk);
        g_snow_press = max(g_snow_press, pk);
        // (what the wheel or the foot threw out beside it is loose: brighter, in lumps)
        float loose = clamp(trd.y * 12.0, 0.0, 1.0) * (1.0 - pk) * smoothstep(0.05, 0.4, g_snow);
        if (loose > 0.01) mate *= 1.0 + loose * mix(vec3(0.05, 0.04, 0.02), vec3(-0.07), tile_noise2(pos.xz, 34.0, vec2(5.0)));
    }
    // [roads 2026-12-05] TYRE TRACKS IN THE SOIL (the owner: "also show tracks of cars", "also new tracks with displacement";
    // engine/soil_tracks.h, terrain_rm_pebbles.glsl track_soil). Here, after the material - baked or worked out, the
    // same - and before the sun's term (RM_PART 3 takes `nor`). Where the ground can take a rut: earth, grass, a dirt road;
    // not on asphalt, the castle's paving, steep ground, water, under snow (the snow has its own). The rut: its shape as height
    // for the screen-space displacement (the rain's puddles then lie in it by themselves, terrain_rm_main_gi.glsl), its walls
    // in the normal, its own shade, and darker - packed and smoothed, the grass in it crushed to earth -, the berm beside it
    // loose and paler. They build up where many wheels have run (the wear) and fade over minutes.
    // [ruts 2026-12-05] DEEPER AND FELT (the owner: real ruts on the race track, seen from the seat, felt by the car). How deep
    // is decided where the wheel presses (soil_tracks.h press_of: the race track 2.5 cm a pass to 10 cm, a compacted dirt
    // road 1 - 3 cm, a field to 4.5 cm, mud deeper) - here no longer (the 60 % of a dirt road, the 1.6 of mud were here). The
    // height is the RELIEF the wheels feel (engine/soil_field.h, PhysicsWorld::set_ground_relief): the displacement can only
    // raise the ground, so the floor of a rut lies at the old ground and the pressed-out earth stands beside it.
    float trk_soft_dbg = -1.0;     // (VIBE_TEST_TRACKS=3: how soft the ground was taken to be, below)
    // ([marks2 2026-12-05] out to 600 m: the coarse window keeps the marks of a whole lap - seen from a hill or from the air)
    // Snow, pavement and steep rock can reject soil ruts before the
    // fine texture, coarse tile table and four relief taps are read.
    float soil_weight = (1.0 - hw_pave) * smoothstep(0.50, 0.70, nor.y) * (1.0 - smoothstep(0.08, 0.45, g_snow));
    if (pfx_trk.d.trk_on > 0.5 && t < 600.0 && (soil_weight > 0.01 || pfx_trk.d.trk_on > 2.5) &&
        !(scene.water_params.x > 0.5 && pos.y < scene.water_params.y + 0.02)) {
        vec2 ts = track_soil(pos.xz);      // (the wear, the height the ruts give the ground: m)
        if (ts.x > 0.002 || abs(ts.y) > 0.0005) {
            // ([ruts] a mask now, 1 on any soil: steep only past 45 degrees - the race track's banks and kickers keep their ruts)
            float soft = soil_weight * (1.0 - clamp(trk_rock, 0.0, 1.0));
            if (soft > 0.01) {
                vec2 ruv, rdir;
                vec2 rw = roadWeights(pos.xz, ruv, rdir);
                soft *= 1.0 - clamp(rw.x + rw.y, 0.0, 1.0);
            }
            trk_soft_dbg = soft;
            if (soft > 0.01) {
                // [marks 2026-12-05] (the owner: "there are no dirt marks when driving on dirt road".) The colour goes by the WEAR
                // (how often wheels ran here), not by the rut's depth: one pass of a car marks any soil at 0.9 - 1 of the full
                // darkening; it fades with the wear (600 s; track_soil.glsl track_soil_mark = soil_tracks.h mark, tested).
                float pk = track_soil_mark(ts.x) * soft;
                float hgt = ts.y * soft;
                // (packed: darker and browner - the grass's green crushed into the earth, a dirt road's loose top pressed smooth
                //  and damp; the berm's loose crumbs paler)
                float lum = dot(mate, vec3(0.30, 0.55, 0.15));
                mate = mix(mate, lum * vec3(1.05, 0.92, 0.74), 0.55 * pk) * (1.0 - 0.40 * pk);
                // A sliding tread cuts through the turf. Break up the strip with fixed clods of
                // exposed earth and fade their grain before it can shimmer in the distance.
                if (ts.x > 1.60) {
                    float torn = track_soil_crush(ts.x) * soft;
                    float clod = 0.5;
                    if (t < 26.0)
                        clod = mix(tile_noise2(pos.xz, 14.0, vec2(17.0)), 0.5, smoothstep(9.0, 26.0, t));
                    mate = mix(mate, lum * vec3(0.61, 0.37, 0.20) * (0.72 + 0.56 * clod), torn);
                }
                mate *= 1.0 + 1.8 * clamp(max(hgt, 0.0) * (1.0 - pk) * 12.0, 0.0, 0.12);
                // ([ruts] the displacement: the material's own relief pressed flat in the rut, the rut's height on it - divided by
                //  the pass's growth with distance (ssdm_displace.glsl: a height is drawn 1 + 4 d/100 times), so a rut is drawn as
                //  deep as it is felt at any distance)
                if (GND_SSDM && t < kSsdmReach && g_gnd_ssdm_h > 0.0)
                    g_gnd_ssdm_h = clamp(g_gnd_ssdm_h * (1.0 - 0.75 * pk) + hgt / (1.0 + 4.0 * clamp(t * 0.01, 0.0, 1.0)), 0.006 * kGndSsdmMax, kGndSsdmMax);
                // the walls in the normal: out to 80 m ([ruts]; was 30), the step growing with the distance (the tiles' 25 cm far off)
                if (t < 80.0) {
                    float te = max(0.05, t * 0.003);
                    float hx0 = track_soil(pos.xz - vec2(te, 0.0)).y, hx1 = track_soil(pos.xz + vec2(te, 0.0)).y;
                    float hz0 = track_soil(pos.xz - vec2(0.0, te)).y, hz1 = track_soil(pos.xz + vec2(0.0, te)).y;
                    nor = normalize(nor + vec3(hx0 - hx1, 0.0, hz0 - hz1) * (soft * 0.5 / te) * (1.0 - smoothstep(60.0, 80.0, t)));
                }
                // [ruts] the rut's own shade: its berm toward the sun hides its floor (the displacement moves the lit colour, it does
                // not light it again - ssdm.cpp). Four steps toward the sun over half a metre, close by.
                if (t < 40.0 && sunDir.y > 0.03) {
                    vec2 sd = normalize(sunDir.xz + vec2(1e-5));
                    float tanE = sunDir.y / max(length(sunDir.xz), 1e-3), occ = 0.0;
                    for (int k = 1; k <= 4; ++k) {
                        float s = 0.035 * float(k * k);      // (3.5, 14, 31, 56 cm)
                        occ = max(occ, clamp((track_soil(pos.xz + sd * s).y * soft - hgt - s * tanE) * 60.0, 0.0, 1.0));
                    }
                    rm_road_vis = min(rm_road_vis, 1.0 - 0.85 * occ * (1.0 - smoothstep(25.0, 40.0, t)));
                }
            }
        }
    }
    // (VIBE_TEST_TRACKS=2: the tracks' depth red, their rim blue - post_fx.cpp)
    if (pfx_trk.d.trk_on > 2.5) {      // (VIBE_TEST_TRACKS=3: the soil's rut red, magenta where the ground was taken as soft - post_fx.cpp)
        mate = mix(mate, vec3(0.9, 0.0, clamp(trk_soft_dbg, 0.0, 1.0)), clamp(track_soil(pos.xz).x * 3.0, 0.0, 1.0));
    } else if (pfx_trk.d.trk_on > 1.5) {
        vec2 trd = track_dr(pos.xz);
        mate = mix(mate, vec3(0.8, 0.0, 0.0), clamp(trd.x * 20.0, 0.0, 1.0));
        mate = mix(mate, vec3(0.0, 0.0, 0.8), clamp(trd.y * 60.0, 0.0, 1.0));
    }
#endif
#endif /* RM_PART == 2 */
