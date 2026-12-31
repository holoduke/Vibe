#if defined(VIBE_WATER_PASS) || defined(VIBE_GROUND)
    // THE GROUND PASS AND THE WATER PASS (vk_engine/terrain_water_pass.cpp): the hit pass before them
    // (VIBE_HIT) found this pixel's surface and left it at binding 64. Everything the shading takes
    // from the search is rebuilt from it here, with the same expressions the search used.
    vec4  wrec = imageLoad(u_water_hit, hit_pixel);
#ifdef VIBE_GROUND
#ifdef RM_QUAD_SHARE
    {
        // (sky, an object or a plant in front, or water: not the ground's. A quad with no ground at all is dropped;
        //  in a quad that has some, the pixel without is DEMOTED - it stays for the derivatives of the others and
        //  traces nothing, g_rm_dead. On every upscaler path, Ray Reconstruction too: its one ray a pixel was
        //  traced by the helpers as well. render_budget.z bit 64, VIBE_RM_QUAD_LONE=0: the plain discard as before.)
        bool mine = wrec.y >= 2.5;
        if ((int(scene.render_budget.z) & 64) != 0) {
            bool any = subgroupQuadBroadcast(mine, 0u) || subgroupQuadBroadcast(mine, 1u) ||
                       subgroupQuadBroadcast(mine, 2u) || subgroupQuadBroadcast(mine, 3u);
            if (!any) discard;
            // (the demoted pixel shades at the distance of the quad's ground, not at the eye: at distance 0 it ran the
            //  dearest, close-up material for nothing, and the others' derivatives were taken against the eye)
            float t_mine = mine ? wrec.x : 0.0;
            float t_quad = max(max(subgroupQuadBroadcast(t_mine, 0u), subgroupQuadBroadcast(t_mine, 1u)),
                               max(subgroupQuadBroadcast(t_mine, 2u), subgroupQuadBroadcast(t_mine, 3u)));
            if (!mine) { g_rm_dead = true; wrec = vec4(t_quad, 3.0, 0.0, 0.0); demote; }
        } else if (!mine) discard;
    }
#else
    if (wrec.y < 2.5) discard;                       // (sky, an object in front, or water: not the ground's)
#endif
#else
    if (!water_has_hit(wrec.y)) discard;
#endif
    bool  air = !water_only && ro.y > terrainMaxHeight() + 60.0;
    bool  patch_mode = pc.tex_params.x < 0.0 && !water_only && (!air || scene.height_origin.z>1500.);
    g_bake_t0 = patch_mode ? pc.grass_params.y : (air && pc.grass_params.y < 0.0) ? -pc.grass_params.y : 0.0;
    if (RMDBG(1073741824) && RMDBG(268435456) && RMDBG(134217728)) g_bake_t0 = 0.0;      // (road_probe.glsl: the ground per pixel)
    if (g_bake_t0 >= 128.0) { g_bake_t0 -= 128.0; g_bake_fill = true; }      // (a fill under way: terrain_bake.cpp)
    g_bake_lmin = floor(g_bake_t0 / 8.0);
    g_bake_t0 -= 8.0 * g_bake_lmin;
    if (g_bake_t0 >= 4.0) { g_bake_t0 -= 4.0; g_bake_top = 6.0; }       // (no far levels: VIBE_NO_GROUND_VT=1 - terrain_rm_bake.glsl)
#ifdef VIBE_GROUND
    float t = wrec.x;                                // (the ground's hit)
    g_patch_steep = wrec.y >= 4.0 ? 0.0 : clamp((wrec.y - 3.0) * 2.0, 0.0, 1.0);      // (the weight of the patch mesh over the formula: terrain_rm_heightfield.glsl rm_patch_hit)
    if (g_patch_steep > 0.0) g_patch_n = vec3(wrec.z, sqrt(max(1.0 - dot(wrec.zw, wrec.zw), 0.0)), wrec.w);
    if (wrec.y >= 4.0) g_relief_off = vec3(wrec.z, 4.0 - wrec.y, wrec.w);
    float t_water = -1.0;
    if (SW_ON(2048) && wrec.z > 0.5) {
        // VIBE_DEBUG_STREAM_EDGE=1: the rule that left this ground dry beside the stream (the hit
        // pass's wt_dbg_r): blue beyond the reach, green ground above the surface, cyan the same in
        // the sinking margin, yellow the walk back began under water, magenta an edge crossing;
        // darker on odd segments.
        int rr = int(wrec.z + 0.5);
        vec3 dc = rr == 1 ? vec3(0.1, 0.2, 1.0) : rr == 2 ? vec3(0.1, 0.8, 0.1) : rr == 3 ? vec3(0.0, 0.9, 0.9) : rr == 4 ? vec3(1.0, 0.9, 0.0) : vec3(1.0, 0.0, 1.0);
        dc *= (int(wrec.w - 1.0) & 1) != 0 ? 0.55 : 1.0;
        vec4 cd = pc.mvp * vec4(ro + rd * t, 1.0);
        gl_FragDepth = dz_cap(cd.z / max(cd.w, 1e-4), 0.999989);
        outColor = vec4(dc * 0.3, 1.0);
        outMotion = vec2(0.0);
        outGBuffer0 = vec4(dc * 0.3, 8.0 / 255.0);
        outGBuffer1 = vec4(0.5, 0.5, 0.7, 0.0);
        return;
    }
#else
    float t = -1.0;                                  // (the ground behind: not used by the water's shading)
    float t_water = wrec.x;
    float wt_stream_y = water_stream_hit(wrec.y) ? wrec.z : -1e9;      // (the stream's surface as the hit found it: z holds it for the stream)
    // Defer this until after the water-only discard. Undisplaced water
    // and streams already have the exact level from the hit pass.
    bool has_level = water_has_level(wrec.y);
    if (has_level) water_y = wrec.z;
    else if (water_on) wl_plane(ro, rd, water_y);
    float wt_sw_k = has_level ? 0.0 : wrec.z;
    vec2  wt_sw_g = wt_sw_k > 1e-4 ? wt_sw_k * wt_swell((ro + rd * t_water).xz, scene.water_params.w).yz : vec2(0.0);
    bool  wt_shore = water_has_shore(wrec.w);        // (near a coast, on the sea; the bed's slope there as the hit found it: water_hit.glsl)
    vec2  wt_shore_g = wt_shore ? water_shore_slope(wrec.w) : vec2(0.0);
    float wt_fft_k = water_fft_weight(wrec.y);
    bool  wt_sea_new = scene.water_fft.y > 1.5;
#endif
#else
#ifndef VIBE_WATER
    // Stop at the nearest pre-pass surface (full-resolution pass only: the
    // depth copy matches this target pixel for pixel). The depth test
    // already rejected the terrain behind trees / rocks / the castle - but
    // only after the whole march and the shading had been paid for. Not
    // when the water plane is nearer than the object (things standing in
    // the water are seen through it).
    vec3  rd_eye = rd;
    float t_stop = t_water_plane;
    bool  obj_stop = false;
    float t_obj_end = -1.0;     // Unpadded distance to the nearest solid or depth-writing plant.
    if (pc.emissive.x < 0.0 && !water_only) {
        float zpre = texelFetch(u_prepass_depth, ivec2(gl_FragCoord.xy), 0).r;
        if (dz_std(zpre) < 0.9999999) {
            vec3 preOffset = rm_relative_from_depth(zpre);
            t_obj_end = length(preOffset);
            float t_obj = t_obj_end * 1.02 + 0.3;
            // Inside the castle: camera and surface both stand on the flat
            // plateau (a square, so the whole sight line does too) - the
            // ground cannot be in front of that surface. Without this every
            // courtyard pixel marched along just above the hidden ground.
            {
                vec3 Po = ro + preOffset;
                vec2 e  = vec2(pc.color.z);
                if (all(lessThan(abs(ro.xz - pc.color.xy), e)) && all(lessThan(abs(Po.xz - pc.color.xy), e)) &&
                    ro.y > pc.color.w + 0.02 && Po.y > pc.color.w + 0.02 &&
                    sampleHeightDelta(Po.xz) < 0.015 && sampleHeightDelta(0.5 * (Po.xz + ro.xz)) < 0.015)
                    RM_NO_SURFACE;
            }
            if (t_water_plane < 0.0 || t_obj < t_water_plane) { t_stop = t_obj; obj_stop = true; }
        }
        // [forest3 2026-12-06] A small plant in front (the stop depth is nearer than the pre-pass): the ground is
        // looked for no further than the plant - 0.3 % and 4 cm past it, not the objects' 2 % and 30 cm (ground
        // is always that near behind a blade of grass; a plant has no base the relief could rise through).
        float zstop = (int(pc.grass_params.w) & 4) != 0
                    ? texelFetch(u_stop_depth, ivec2(gl_FragCoord.xy), 0).r : zpre;
        if (dz_std(zstop) < dz_std(zpre)) {
            t_obj_end = length(rm_relative_from_depth(zstop));
            float t_plant = t_obj_end * 1.003 + 0.04;
            if ((t_water_plane < 0.0 || t_plant < t_water_plane) && (!obj_stop || t_plant < t_stop)) { t_stop = t_plant; obj_stop = true; }
        }
    }
    // From the air (the eye well above the highest ground) the whole landscape is found by
    // the far march: a careful walk made for the full-detail heights. The normal march takes
    // long strides at distance, counting on the smoothed far LOD - with the detail kept from
    // the air it stepped over thin ridges and left cracks and slivers in the land.
    // The same anywhere outside the home tile: the normal march leans on that tile's baked
    // heights to skip empty space, and without them lost the land beyond a hundred metres
    // (the water plane showed instead).
    // (Outside the home tile on the ground the normal march is used again: it lost the land there
    // only through the empty-space bug fixed in terrain_rm_heightfield.glsl, and the far march for
    // every pixel cost five times as much.)
    bool air = !water_only && ro.y > terrainMaxHeight() + 60.0;
    // The patch renderer (settings 'terrain_patches'; vk_engine/terrain_patches.cpp): the ground
    // within the march's reach was rasterised as a mesh into a depth picture of its own before
    // this pass, and this pixel reads its distance there instead of marching for it
    // (tex_params.x, the march's step count, is negative then). Everything else - what stands in
    // front, the water, the far march, the shading - is as it was. Not from the air.
    bool patch_mode = pc.tex_params.x < 0.0 && !water_only && (!air || scene.height_origin.z>1500.);
    // Where the low-resolution march got to: the nearest of the four blocks round this
    // pixel (each is clear to there by more than its own width). 1e9: no ground in range.
    // (The low-resolution terrain pass - pc.emissive.x > 0, rm_perf.flags bit 32 - starts there too.
    //  Not for speed: a ray that skims ground falling away from the camera creeps along it in
    //  ever smaller steps and, started at the eye, was taken for a hit a hundred metres out -
    //  a strip of far field drawn in FRONT of the wood beyond it, over the trunks. Started
    //  where the low-resolution march got to, it has those steps left for the ground it is
    //  really going to. Its pixels are not the picture's: the place is taken from vNDC.)
#ifndef VIBE_PATCHES_ONLY
    float t_start = 0.0;
    bool  lr_start = pc.emissive.x > 0.0 && (scene.rm_perf.flags & 32) != 0;
    if ((scene.rm_perf.flags & 1) != 0 && (pc.emissive.x < 0.0 || lr_start) && !water_only && !air) {
        vec2 mpx = lr_start ? (vNDC * 0.5 + 0.5) / scene.viewport.zw : gl_FragCoord.xy;      // in the picture's pixels
        vec4 g4 = textureGather(u_march_lo, mpx / (scene.rm_perf.march_div * vec2(textureSize(u_march_lo, 0))), 0);
        t_start = min(min(g4.x, g4.y), min(g4.z, g4.w));
        // "Start from the low-resolution hit" (rm_perf.flags bit 8): that march went on to the
        // ground itself (without the close relief). Where the four blocks round this pixel
        // agree on how far it is - one unbroken slope, no edge between them - this pixel
        // starts a little short of the nearest of them and has only the last steps to do.
        // Checked: the starting point has to be clear of the ground, relief included.
        if ((scene.rm_perf.flags & 8) != 0 && t_start > 0.0 && t_start < 1e8) {
            vec2 suv = gl_FragCoord.xy / (scene.rm_perf.march_div * vec2(textureSize(u_shade_lo, 0)));
            vec4 h4 = textureGather(u_shade_lo, suv, 2), v4 = textureGather(u_shade_lo, suv, 3);
            if (min(min(v4.x, v4.y), min(v4.z, v4.w)) > 0.1) {
                float h_lo = min(min(h4.x, h4.y), min(h4.z, h4.w)), h_hi = max(max(h4.x, h4.y), max(h4.z, h4.w));
                if (h_hi - h_lo < 0.02 * h_lo + 0.5) {
                    float tc = h_lo - (0.6 / clamp(-rd.y, 0.1, 1.0) + 0.006 * h_lo);
                    if (tc > t_start) {
                        vec3 pc0 = ro + rd * tc;
                        if (pc0.y - terrainM_lod(pc0.xz, tc) > 0.34) t_start = tc;
                    }
                }
            }
        }
    }
#endif /* ! VIBE_PATCHES_ONLY */
    g_bake_t0 = patch_mode ? pc.grass_params.y : (air && pc.grass_params.y < 0.0) ? -pc.grass_params.y : 0.0;       // (the baked ground texture: with the patches only - terrain_rm_bake.glsl)
    if (RMDBG(1073741824) && RMDBG(268435456) && RMDBG(134217728)) g_bake_t0 = 0.0;      // (road_probe.glsl with 134217728 as well: the ground worked out per pixel, not from its baked texture)
    if (g_bake_t0 >= 128.0) { g_bake_t0 -= 128.0; g_bake_fill = true; }      // (a fill under way: terrain_bake.cpp)
    g_bake_lmin = floor(g_bake_t0 / 8.0);                   // (its first level in use rides in the eights)
    g_bake_t0 -= 8.0 * g_bake_lmin;
    if (g_bake_t0 >= 4.0) { g_bake_t0 -= 4.0; g_bake_top = 6.0; }   // (4 more: no far levels, VIBE_NO_GROUND_VT=1)
#ifdef VIBE_PATCHES_ONLY
    // (terrain_hit_patches.frag, bound while the patches draw the ground: the march from the eye never runs then and is not in it)
    float t = air || !patch_mode ? -1.0 : rm_patch_hit(ro, rd, t_stop);
#else
    float t = water_only ? raymarchMesh(ro, rd, t_water_plane)
                         : (air ? -1.0 : patch_mode ? rm_patch_hit(ro, rd, t_stop)
                                : (t_start > 1e8 ? -1.0 : raymarch(ro, rd, t_stop, t_start)));
#endif
    // The near pass only covers the first 1500 m. A more distant object
    // (e.g. the cooling towers behind Bruna) still has terrain in front
    // of it to test, even when the camera is close to the ground.
    if (t < 0.0 && !water_only && (air || !obj_stop || t_obj_end > 1500.0)) {
        float fl = rm_far_limit(ro.y);
        if (fl < 10500. && ro.y < brunaCeiling && brunaRay(ro,rd,10500.)) fl = 10500.;
        float range_t;
        if (fl < 32000. && rangeRay(ro,rd,32000.,range_t)) fl = 32000.;      // (the long range stands on the horizon)
        float end_t = t_stop > 0.0 ? min(fl,t_stop) : fl;
        // The near pass pads the stop for raster precision. At long range
        // that margin can put the ground hundreds of metres behind the
        // object, where the terrain depth cap would pull it in front.
        if (t_obj_end > 0.0) end_t = min(end_t,t_obj_end);
        if (patch_mode) t=rm_distant_hit(ro,rd,end_t,air);
        if (t<0.) t = raymarch_far(ro,rd,end_t,air);
        if (t_obj_end > 0.0 && t >= t_obj_end) t = -1.0;
        if (air && obj_stop && t < 0.0) RM_NO_SURFACE;
    }
#if !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY)
    // Refine a confirmed terrain hit without raising the underlying
    // collision mesh. Bound the shift on a grazing ray to avoid streaks.
    if (!water_only && t>90. && rd.y<-.08 && (scene.tree_shadow_map.w&0x80000000u)!=0u) {
        vec3 foot=ro+rd*t;
        if (foot.y>scene.water_params.y+.4) {
            float lift=plant_stamp(foot,t).x;
            float dt=min(lift/max(-rd.y,.32),min(12.,t*.012));
            if (dt>.01) {
                float second=plant_stamp(foot-rd*(dt*.5),t).x;
                t-=dt*smoothstep(.08,.72,second/max(.001,lift))*smoothstep(.08,.32,-rd.y);
            }
        }
    }
#endif
    // THE WATER IS LOOKED FOR ALONG THE EYE'S OWN RAY (2026-12-31, the owner's glassy spikes at a fall's foot). rm_patch_hit
    // bends the ray on to the ground it draws, up to 30 cm off the mesh the pixel lies on. The water before that ground was
    // found along the bent ray and shaded along the pixel's own: every bump and rock of the bed stood in the water's shape,
    // 10 cm and more by a steep one. The ground's point is kept, and how far the straight ray goes to be at that height or on
    // the mesh, the farther of the two: at a fall's sheer rock the nearer one is still in the air before the water.
    vec3  wt_ground = ro + rd * t;
    float wt_ground_t = t;
#ifdef VIBE_HIT
    rd = rd_eye;
    if (t > 0.0 && rd.y < -0.04) wt_ground_t = max(t, (wt_ground.y - ro.y) / rd.y);
#endif
    // An object owns this pixel - unless it stands in the stream with its seen point under the
    // stream's surface (2026-11-28, the owner: "the rocks in the little river are completely visible
    // even when the water is in front of it"). The stream lies above the sea's plane, so the plane
    // test above never put the water in front; without a ground hit the stream's search below never
    // ran and the boulders showed dry. Now the search runs to the object and the water is recorded.
    bool obj_stream = false;
    float obj_stream_y = -1e9;
    if (!air && obj_stop && t < 0.0) {
#ifdef VIBE_HIT
        if (scene.stream_info.x > 1.5 && t_obj_end > 0.0) {
            vec3 Po = ro + rd * t_obj_end;
            obj_stream_y = wr_stream_surface(Po.xz, Po.y);
            obj_stream = obj_stream_y > Po.y + 0.002;
        }
#endif
        if (!obj_stream) RM_NO_SURFACE;
    }

#if !defined(VIBE_WATER) && !defined(VIBE_LITE) && !defined(VIBE_HIT)
    if (RMDBG(64)) {
        // Profiling (VIBE_RM_SKIP bit 64): the march alone. Nothing is shaded; the picture
        // shows how many steps each pixel's march took (black 0 .. white 64, red beyond).
        if (t < 0.0) discard;
        vec4 cd = pc.mvp * vec4(ro + rd * t, 1.0);
        gl_FragDepth = dz_cap(cd.z / max(cd.w, 1e-4), 0.999989);
        float sc = float(g_rm_steps) / 64.0;
        outColor = vec4(sc > 1.0 ? vec3(1.0, 0.0, 0.0) * min(sc - 1.0, 1.0) + vec3(0.0, 0.0, 0.2) : vec3(sc), 1.0);
        outMotion = vec2(0.0);
        outGBuffer0 = vec4(clamp(outColor.rgb, vec3(0.0), vec3(1.0)), 8.0 / 255.0);
        outGBuffer1 = vec4(0.5, 0.5, 0.7, 0.0);
        return;
    }
#endif
    // Resolve water vs terrain ordering for the rest of the shader.
    float t_water = -1.0;
    // (not behind an object standing in the stream: the plane lies beyond it - obj_stop says so - and
    //  the stream's search below must start at the object, not out there behind it)
    if (t_water_plane > 0.0 && !obj_stream && (t < 0.0 || t_water_plane < t)) {
        t_water = t_water_plane;
    }
    // The eye UNDER the stream's surface (diving in one of its pools): the ray leaves the water
    // where it crosses the surface from below - found back from where it ends (the ground, or
    // 60 m: rays to the sky too) if it is out of the water there. The water's shading then draws
    // the surface from underneath (Snell's window: cam_under, water_swell.x being the stream's
    // surface at the eye - water_fx.cpp water_surface_y).
    float wt_under_t = -1.0, wt_under_y = -1e9;
    // (water_swell.x: the water's surface at the eye as the game has it, the stream's included - an eye well over it asks nothing. Every
    //  pixel of a picture near a stream asked for the surface at that same place, one of the dearest look-ups there is.)
    if (scene.stream_info.x > 1.5 && ro.y < scene.water_params.y + scene.water_swell.x + 0.5) {
        // (one copy of the stream in the code: the eye, the ray's end, then 14 halvings)
        float ta = 0.0, tb = t > 0.0 ? wt_ground_t : 60.0, tm = 0.0, Sc = 0.0;
        bool  found = false;
        RM_ONE_COPY for (int i = 0; i < 16; ++i) {
            vec3  Pm = ro + rd * tm;
            float Sm = wr_stream_surface(Pm.xz);
            if (i == 0) { if (!(Sm > Pm.y)) break; tm = tb; continue; }
            if (i == 1) { if (!(Pm.y > Sm)) break; Sc = Sm; found = true; }
            else if (Pm.y > Sm) { tb = tm; Sc = Sm; } else ta = tm;
            tm = 0.5 * (ta + tb);
        }
        if (found) {
            vec3  Pc = ro + rd * tb;
            if (abs(Pc.y - Sc) < 0.08) { wt_under_t = tb; wt_under_y = Sc; t_water = tb; }
        }
    }
    // THE SWASH OVER THE SAND (water_surf.glsl): on a sea beach the surf's sheet runs up over ground
    // that stands above the sea's level - the ray met that ground, but the sheet's surface lies over
    // it: back along the ray to where it crossed the sheet (bisection; the bed's height along the
    // ray taken from its slope here - the sheet is a few metres long and follows the ground).
    bool wt_swash_hit = false;
    vec2  wt_swash_g = vec2(0.0);
#if !defined(VIBE_LITE) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY)
    if (t_water < 0.0 && t > 0.0 && water_on && !water_only && su_on() && rd.y < -0.004) {
        vec3  Pg = wt_ground;
        // Inland banks cannot have sea swash. Reject them before walking
        // the river or sampling the terrain again.
        float sk = wt_sea_k(Pg.xz);
        float swk = sk > 0.02 ? sk * wt_surf_k(Pg.xz) : 0.0;
        float lv = scene.water_params.y;
        if (swk > 0.02) lv += wl_offset_at_sea_weight(Pg.xz, sk);
        float W  = su_wind();
        float z0 = Pg.y - lv;
        // (2026-12-01: the sheet's height x the surf's weight - it was on above a weight of 0.5 and off below, a
        //  hard edge along the weight's contour; now it reaches less far up the sand as the weight fades)
        bool near_sea = z0 > -0.05 && z0 < 1.4 * su_h0(W) * swk + 0.05 && swk > 0.02;      // (wt_surf_k: not on the river mouth's banks)
        SuPl pl = SuPl(0.0, 0.0, 1.0, 1.0, vec4(0.0), vec4(0.0), vec4(1.0));
        if (near_sea) {
            pl = su_place(Pg.xz, false);
            // Out of the sheet's reach at this moment: known from the ground baked round the camera (1 m, a few centimetres off),
            // before the formula is asked for the bed three times. (2026-12-29: every pixel of a beach asked, 2 m up it and all.)
            float n0 = nf_height_lin(Pg.xz), n1 = nf_height_lin(Pg.xz + vec2(2.0, 0.0)), n2 = nf_height_lin(Pg.xz + vec2(0.0, 2.0));
            if (min(n0, min(n1, n2)) > -1e8)
                near_sea = n0 - lv - 0.15 < su_sheet_top(0.5 * length(vec2(n1, n2) - n0) + 0.06, scene.water_params.w, pl, W);
        }
        if (near_sea) {
            bool saved_relief = g_rm_no_relief;
            g_rm_no_relief = true;
            vec3 bed = rm_m3_corner(Pg.xz, 2.0, t);
            g_rm_no_relief = saved_relief;
            float b0 = bed.x;
            vec2 g = 0.5 * (bed.yz - b0);
            float bedZ = b0 - lv;
            float be = length(g);
            float tw_t = scene.water_params.w;
            SuAt  S  = su_at(bedZ, be, tw_t, pl, W);
            // THE SHEET LIES ON THE SAND AS IT IS DRAWN (2026-12-22, the owner: "on the very shallow sand the water coming
            // inland is below sand at some parts, a weird cutoff"). Its height comes from the smoothed bed, it is a few
            // centimetres thick, and the drawn sand - ripples, footprints, a finer level of the ground - stands that much
            // over the bed in places: it came through and cut the water off. Where there is a sheet over the BED it is
            // lifted by what the sand stands above that; its edge is where its own thickness ends, never a bump.
            float su_thick = swk * S.eta - max(bedZ, 0.0);
            // (from the still sea's level up, so it is nothing where the sheet meets the sea: no step along that line)
            float su_lift = su_thick > 0.002 ? clamp(z0 - max(bedZ, 0.0), 0.0, 0.25) : 0.0;
            if (su_lift + swk * S.eta > z0 + 0.002) {
                float ta = max(0.0, wt_ground_t - (su_lift + swk * S.eta - z0 + 0.3) / -rd.y), tb = wt_ground_t;
                for (int i = 0; i < 9; ++i) {
                    float tm = 0.5 * (ta + tb);
                    vec3  Pm = ro + rd * tm;
                    float zm = bedZ + dot(g, Pm.xz - Pg.xz);
                    if (Pm.y - lv - su_lift > swk * su_at(zm, be, tw_t, pl, W).eta) ta = tm; else tb = tm;
                }
                t_water = tb;
                wt_swash_hit = true;
                wt_swash_g = g;
            }
        }
    }
#endif

    if (t < 0.0 && t_water < 0.0 && !obj_stream) {
        // Sky — let the existing compose-pass sky handle this pixel.
#else /* VIBE_WATER */
    // RASTERISED WATER PLANE: this shader is only ever bound by the
    // water-plane pipeline. The terrain mesh already wrote its depth
    // this frame, so occlusion (terrain in front of water) is a
    // pixel-exact HARDWARE depth test on real geometry. We must NOT
    // re-decide water-vs-land from the heightmap here: raymarchMesh()
    // disagrees with the rasterised+displaced terrain silhouette by a
    // few px, so discarding "land" punched a thin shore/far band that
    // neither water nor terrain filled → cleared sky bled through and
    // crawled as the camera moved. Always shade the water plane; the
    // depth test hides it wherever terrain is nearer. (Also drops the
    // expensive per-pixel terrain march from the water pass.)
    float t = -1.0;
    float t_water = t_water_plane;
    if (t_water <= 0.0) {
        // Ray never crosses the water plane (degenerate / looking away)
        // — nothing to shade. Plane geometry rarely produces these.
#endif /* VIBE_WATER */
        RM_NO_SURFACE;
    }

    // The sea's swell (terrain_rm_water.glsl wt_swell): the surface has real height. The ray is
    // followed from where it passes the crests' tops to where it is under the troughs: six
    // steps (closer together near the eye) find the first crossing - a near crest hides what is
    // behind it - and four of regula falsi the point. wt_sw_k: the swell's scale here (0 on
    // lakes, the river and at the shore: wt_sea_k, wt_swell_shore). The mesh terrain's water
    // plane (VIBE_WATER) is drawn flat: there the swell is in the normal only.
    float wt_sw_k = 0.0;
    vec2  wt_sw_g = vec2(0.0);
    // The stream (water_course.glsl): water ABOVE the sea, with its own surface height along its
    // course. Its channel is carved into the ground formula, so the march finds the bed; if that
    // bed lies under the stream's surface, the ray passed the water on the way: back along it to
    // where it crossed the surface (bisection), and the water is drawn there.
    float wt_stream_y = -1e9;
#ifndef VIBE_WATER
    // (Also where the ray met the river's plane first: the stream's last metres run down into the
    //  river above its level, over a bed that is already under it - there the stream's surface is
    //  the one met first; without this it ended in a cut over the river's flat water.)
    float t_wend = obj_stream ? t_obj_end : (t_water > 0.0 ? t_water : wt_ground_t);
    if (wt_under_y > -1e8) { t_water = wt_under_t; wt_stream_y = wt_under_y; }      // (the eye under the stream's surface: found above, before the sky's pixels were let go)
    else if (t_wend > 0.0 && scene.stream_info.x > 1.5) {
        vec3 Pb = obj_stream || t_water > 0.0 ? ro + rd * t_wend : wt_ground;
        float ye = ro.y + rd.y * t_wend;
        // (one copy of the stream in the code: the ray's end, the point the walk back starts from, then the halvings)
        float Sb = obj_stream_y, ta = 0.0, tb = t_wend, ta0 = 0.0, Sc = 0.0, tm = t_wend, Sa = -1e9;      // (Sa, Sc: the surface at ta and at tb)
        bool  over_water = false;
        float fa = 0.0, fb = 0.0;      // (how far the ray is over the surface at ta, > 0, and at tb, < 0)
        int   side = 0;
        RM_ONE_COPY for (int i = obj_stream ? -1 : 0; i < 20; ++i) {
            vec3  Pm = i == 0 ? Pb : ro + rd * tm;
            float Sm = i < 0 ? obj_stream_y : wr_stream_surface(Pm.xz, i == 0 ? Pm.y : -1e9);      // (the ray's end: only whether the water stands over it)
            if (i <= 0) {
                Sb = Sc = Sm;
                if (!(Sb > Pb.y + 0.002)) break;
                fb = min(ye, Pb.y) - Sb;
                ta = ta0 = tm = max(0.0, t_wend - (Sb - ye + 2.0) / max(-rd.y, 0.04));
                i = 0;
                continue;
            }
            float fm = Pm.y - Sm;
            if (i == 1) { if (!(fm > 0.0)) break; over_water = true; fa = fm; Sa = Sm; }
            else if (abs(fm) < 0.002) { tb = tm; Sc = Sm; break; }
            else if (fm > 0.0) { ta = tm; fa = fm; Sa = Sm; if (side == 1) fb *= 0.5; side = 1; }
            else { tb = tm; Sc = Sm; fb = fm; if (side == -1) fa *= 0.5; side = -1; }
            // (2026-12-24: down to 3 mm, not a fixed 10 halvings. A flat ray's interval is 50 m and more: ten left 5 cm
            //  along it, which on a river fall's sheer face is over the 8 cm asked for below - every other band of
            //  the face was thrown away, rings like the grain of wood over the whole fall)
            if (tb - ta <= 0.003) break;
            // (2026-12-26: where the line between the two ends meets the surface, not their middle: some four looks at the stream in
            //  place of fourteen. Halved all the same where an end is off the water - its surface stops with a jump there - and every
            //  third time, so a fall's bent face cannot hold it up.)
            tm = fa < 8.0 && i % 3 != 0 ? mix(ta, tb, clamp(fa / (fa - fb), 0.02, 0.98)) : 0.5 * (ta + tb);
        }
        // (the eye need not be above THIS point's surface - looking up at a fall from its foot,
        //  the face stands above the eye; the walk back below starts above the water, or no water)
        if (Sb > Pb.y + 0.002) {
            if (over_water) {
                // (a crossing at the edge of the stream's water - where its surface stops - is no
                //  surface: the ray came in from the side under a bank. No water drawn there.)
                vec3  Pc = ro + rd * tb;
                // (2026-12-31: or the surface steps up there by less than 0.6 m, water on both sides - beside a rock in a fall, say: a small wall
                //  of water, and the ray is on it. Sent on to Sb's level it drew the upper pool through the fall, thin dark lines)
                if (abs(Pc.y - Sc) < 0.08) { t_water = tb; wt_stream_y = Sc; }
                else if (tb - ta < 0.03 && Sa > Pc.y - 0.6) { t_water = tb; wt_stream_y = Pc.y; }
                else {
                    // (2026-11-27, the owner's straight edge by the rapid: VIBE_DEBUG_STREAM_EDGE painted these
                    //  pixels magenta - the bed lies under the water, but the search ended on a JUMP in the
                    //  surface (where the segment holding a point changes, the reach's sinking margin differs
                    //  between them) and the water was dropped: a cut edge along the seam. Now the water is
                    //  drawn at the bed's own surface height Sb, where the ray crosses it: the edge is where
                    //  the ground rises out of that water.)
                    float tp = t_wend - (Sb - ye) / max(-rd.y, 1e-3);
                    if (tp > ta0 && tp < t_wend) { t_water = tp; wt_stream_y = Sb; }
                }
            }
        }
    }
    if (obj_stream && t_water < 0.0) RM_NO_SURFACE;     // (no stream found in front of the object after all: it owns the pixel)
#endif
    // The open sea's surface also moves with the wind sea's FFT cascades (water_waves.glsl
    // ww_fft_height; CPU twin water_sim.cpp), and both fade toward the coast by the distance to it
    // (ww_shore_dist: from the depth and the bed's slope - two more taps of the ground, near a
    // coast only) as well as by the depth (a trough never reaches the bed).
    float wt_shore_d = 1e4;     // the distance to the coast (m), the open sea near a coast only
    bool  wt_shore = false;     // ... under a kilometre: the bed's slope there, for the shading
    vec2  wt_shore_g = vec2(0.0);
    float wt_fft_k = 0.0;
    bool  wt_sea_new = scene.water_fft.y > 1.5;     // (2026-12-01 the choppy sea seen right: refined hit, shading at the undisplaced place, slope variance; water_sim.cpp, VIBE_OLD_SEA=1: off)
    // (the surf near a sea beach, water_surf.glsl: the bed's height over the sea's level at the hit, its
    //  slope and the place's numbers - the search below takes the bed along the ray from its slope)
    bool  wt_su = false;
    float wt_su_z0 = 0.0, wt_su_b = 0.0, wt_su_W = 0.0, wt_su_k = 1.0;      // (wt_su_k: the sea's weight - the estuary fades the surf in, wt_sea_k)
    vec2  wt_su_g = vec2(0.0), wt_su_p0 = vec2(0.0);
    SuPl  wt_su_pl = SuPl(0.0, 0.0, 1.0, 1.0, vec4(0.0), vec4(0.0), vec4(1.0));      // (su_place: 2026-12-08 a struct)
#ifndef VIBE_LITE
    float wt_ship_k = 0.0; int wt_ship_i = 0;      // (the cargo ship's waves, ship_wake.glsl: how much of them here, the piece of her track)
    bool wt_wake = scene.water_sw.w > 1.5 && scene.water_sw2.w > 0.5;
    if ((scene.water_wind.w > 1e-4 || scene.water_fft.y > 0.5 || wt_wake) && t_water > 0.0 && wt_stream_y < -1e8) {      // (water pixels only; not the stream)
        float tw_t = scene.water_params.w;
        vec3  pw = ro + rd * t_water;
        float sea = wt_sea_k(pw.xz), wake_k = 0.0;
        float sk = sea * wt_harbor_scale(pw.xz);
        // (the big river from the castle to the sea: only a boat's waves lift it. The grid of the sea lies at the sea's level: not asked there)
        bool wt_river_wave = wt_wake && t_water < 96.0 && sea < 0.5;
        if (sk > 0.0 || wt_river_wave) {
            // (the bed here and two steps aside, in one loop: one copy of the ground's height in the code)
            const float e = 2.0;
            float surf = su_on() ? wt_surf_k(pw.xz) : 0.0;
            float bed0 = 0.0, bx = 0.0, bz = 0.0, dep = 0.0;
            RM_ONE_COPY for (int i = 0; i < 3; ++i) {
                vec2 q = pw.xz + (i == 1 ? vec2(e, 0.0) : i == 2 ? vec2(0.0, e) : vec2(0.0));
                float b = water_only ? meshHeight(q) : terrain_bed_lod(q, t_water, surf > 0.01);
                if (i == 0) { bed0 = b; dep = water_y - bed0; if (sk <= 0.0 || !(scene.water_flags.z > 0.5 && dep < 60.0)) break; }
                else if (i == 1) bx = b; else bz = b;
            }
            float dk = 1.0;
            if (sk > 0.0 && scene.water_flags.z > 0.5 && dep < 60.0) {
                wt_shore_g = vec2(bx - bed0, bz - bed0) / e;
                wt_shore_d = ww_shore_dist(max(dep, 0.0), wt_shore_g);
                wt_shore = wt_shore_d < 1e3;
                dk = smoothstep(0.0, 1.0, wt_shore_d / 150.0);      // (the swell and the wind sea die out over the last 150 m)
                // (2026-12-07: and by the depth - 25 .. 55 m down the swell no longer feels the coast. depth / slope is the coast's
                //  distance only on an even slope: where the bed bends (a beach's shelf meeting the deep, a steep coast) it jumped,
                //  and at the 60 m cut above dk went from a fraction to 1 at once - calm water with a HARD OUTLINE round a beach.
                //  Keep in step: water_grid.vert, water_fx.cpp water_swell_height)
                dk = max(dk, smoothstep(25.0, 55.0, dep));
            }
            if (sk > 0.0 && su_on() && scene.water_flags.z > 0.5 && dep < 60.0) {
                wt_su_W = su_wind();
                if (wt_shore_d < su_reach(wt_su_W) + 12.0) {
                    wt_su = true; wt_su_k = sk * surf; wt_su_z0 = bed0 - water_y; wt_su_g = vec2(bx - bed0, bz - bed0) / e;
                    wt_su_b = length(wt_su_g); wt_su_pl = su_place(pw.xz, false); wt_su_p0 = pw.xz;
                }
            }
            if (sea > 0.0 && sh_on(pw.xz)) { wt_ship_k = sea * smoothstep(0.0, 3.0, dep); wt_ship_i = sh_pick(pw.xz); }
            if (wt_wake && t_water < 96.0) wake_k = max(sea, wt_river_wave ? 1.0 : 0.0) * smoothstep(0.0,0.40,dep);
            wt_sw_k = scene.water_wind.w * sk * min(dk, wt_swell_shore(dep, scene.water_wind.w));
            if (scene.water_fft.y > 0.5) wt_fft_k = sk * min(dk, smoothstep(0.0, 1.0, dep / (0.5 + 3.0 * scene.water_fft.z)));
        }
#ifndef VIBE_WATER
        // (the sea's height along the ray: the swell and the cascades - each cascade faded where a
        //  pixel is wider than its waves)
        //  + the foam's lift: where the cascades fold over the surface stands up to water_grid.y m
        //  higher - a whitecap is a body of foam, for the hit as for the colour)
        // (2026-12-01: the cascades' height at the DISPLACED place - water_waves.glsl ww_fft_height_at undoes the
        //  choppy sideways motion, so the hit meets the surface the grid draws; VIBE_OLD_SEA=1: at the place itself)
        #define WT_FFT_FOOT(tt) (max(tt, 1.0) * 0.0025 / max(abs(rd.y), 0.12))
        #define WT_FFT_H(tt) (wt_sea_new ? ww_fft_height_at(ro.xz + rd.xz * (tt), WT_FFT_FOOT(tt), wt_fft_k) : wt_fft_k * ww_fft_height(ro.xz + rd.xz * (tt), WT_FFT_FOOT(tt), vec4(1.0)))
        #define WT_SEA_H(tt) (wt_sw_k * wt_swell(ro.xz + rd.xz * (tt), tw_t).x + (wt_fft_k > 1e-4 ? WT_FFT_H(tt) + wt_fft_k * wt_foam_lift(ro.xz + rd.xz * (tt), WT_FFT_FOOT(tt)) : 0.0) + WT_SU_H(tt) + WT_SHIP_H(tt) + ws_wake_height(ro.xz + rd.xz * (tt),wake_k))
        vec2 wt_ship_g;
        #define WT_SHIP_H(tt) (wt_ship_k > 0.0 ? wt_ship_k * sh_waves(ro.xz + rd.xz * (tt), wt_ship_i, WT_FFT_FOOT(tt), wt_ship_g) : 0.0)
        // (+ the surf: its fronts' height near a beach, the bed along the ray from its slope at the hit)
        #define WT_SU_H(tt) (wt_su ? wt_su_k * su_at(wt_su_z0 + dot(wt_su_g, ro.xz + rd.xz * (tt) - wt_su_p0), wt_su_b, tw_t, wt_su_pl, wt_su_W).eta : 0.0)
        // THE SEA'S PROJECTED GRID (water_grid.cpp, water_grid.vert): the surface - swell, the
        // cascades with their horizontal displacement, the foam's lift - rasterised into a depth
        // picture of its own; the hit is read there instead of searched for along the ray.
        bool wt_grid_done = false;
        // (the swash's sheet over the sand was found above, along the ray: kept as it is)
        if (wt_swash_hit) { wt_grid_done = true; wt_su = false; wt_shore = true; wt_shore_g = wt_swash_g; }
        bool displaced = wt_sw_k > 1e-4 || wt_fft_k > 1e-4 || wt_su || wake_k > 0.0 || wt_ship_k > 0.0;
        // THE WAVES SEEN FROM BELOW (2026-12-25: from under water the surface was a flat sheet, only its shading moved).
        // The same height along the ray, the other way round: from the eye up to where the ray leaves the water.
        if (!wt_grid_done && displaced && wt_lens_under) {
            wt_grid_done = true;
            float hi = 0.70 * 32.5 * wt_sw_k + wt_fft_k * scene.water_fft.z + (wt_su ? 1.9 * su_h0(wt_su_W) + 0.2 : 0.0);
            float tb = min((water_y + hi + 0.02 - ro.y) / max(rd.y, 1e-3), t_water * 3.0 + 60.0);
            float t0 = 0.0, f0 = ro.y - water_y - WT_SEA_H(0.0), t1 = -1.0, f1 = 0.0;
            if (f0 > -0.01) f0 = -0.01;      // (the pixel's place on the lens is under the surface: so is the start)
            for (int i = 1; i <= 7; ++i) {
                float u = float(i) / 7.0, ti = tb * u * (0.35 + 0.65 * u);
                float fi = ro.y + rd.y * ti - water_y - WT_SEA_H(ti);
                if (fi >= 0.0) { t1 = ti; f1 = fi; break; }
                t0 = ti; f0 = fi;
            }
            if (t1 > 0.0) {
                for (int i = 0; i < 4; ++i) {
                    float tm = clamp(t0 - f0 * (t1 - t0) / max(f1 - f0, 1e-6), t0 + 0.04 * (t1 - t0), t1 - 0.04 * (t1 - t0));
                    float fm = ro.y + rd.y * tm - water_y - WT_SEA_H(tm);
                    if (fm >= 0.0) { t1 = tm; f1 = fm; } else { t0 = tm; f0 = fm; }
                }
                t_water = t0 - f0 * (t1 - t0) / max(f1 - f0, 1e-6);
                if (t > 0.0 && t_water > t) t_water = -1.0;
            }
        }
        if (!wt_grid_done && !(sea < 0.5 && wake_k > 0.0) && scene.water_grid.x > 0.5 && displaced && ro.y > water_y + scene.water_swell.x && rd.y < 0.05) {
            float tg = wg_hit(ro, rd);
            // (2026-12-01, the owner's "spiky patterns close by": the grid's 8 px triangles ARE the surface
            //  it draws - a surf front's steep face and the folds of the choppy cascades were cut into saw
            //  teeth along the cells. Near the camera the grid's hit is now only the start: three secant
            //  steps on the surface's own height along the ray (WT_SEA_H: swell, the cascades at the
            //  displaced place, the foam's lift, the surf) put the hit on the smooth surface; far out a
            //  cell is a pixel or less and the grid stays. VIBE_OLD_SEA=1: the grid's hit as it is.)
            // (2026-12-29: no further than it takes. The grid's cells are two pixels now and most of its hits lie within a
            //  millimetre of the surface; five looks were taken at every one. `tol`: an eighth of a pixel. The first step goes as
            //  far as the ray is off a level surface, not 3 % of the distance: that was a wave further, and the secant began there.)
            if (tg > 0.0 && wt_sea_new && tg < 150.0) {
                float tol = 0.001 + 0.00015 * tg, far = 0.03 * tg + 0.05;
                float ta = tg, tb = tg, fa = 0.0, fb = 0.0;
                RM_ONE_COPY for (int i = 0; i < 5; ++i) {
                    fb = ro.y + rd.y * tb - water_y - WT_SEA_H(tb);
                    if (abs(fb) < tol || i == 4) break;
                    float tn = tb + clamp(fb / max(-rd.y, 0.02), -far, far);
                    if (i > 0) {
                        float dfd = fb - fa;
                        if (abs(dfd) < 1e-6) break;
                        tn = clamp(tb - fb * (tb - ta) / dfd, tg * 0.8 - 0.3, tg * 1.25 + 0.3);
                    }
                    ta = tb; fa = fb;
                    tb = tn;
                }
                // (kept where it converged; where it did not - a surf bore's near-vertical face, a fold - the
                //  grid's triangles would cut it into teeth again: the bracketing search below takes the pixel)
                if (abs(fb) < 0.05 && tb > 0.0) tg = tb; else tg = -1.0;
            }
            if (tg > 0.0) {
                wt_grid_done = true;
                t_water = (t > 0.0 && tg > t) ? -1.0 : tg;      // (ground in front of the sea: the ground)
            }
        }
        if (!wt_grid_done && displaced && ro.y > water_y + scene.water_swell.x && rd.y < -1e-4) {
            float hi = 0.70 * 32.5 * wt_sw_k + wt_fft_k * (scene.water_fft.z + scene.water_grid.y), lo = 0.44 * 32.5 * wt_sw_k + wt_fft_k * scene.water_fft.z;
            hi += WS_WAKE_UP * wake_k; lo += WS_WAKE_DOWN * wake_k;
            hi += SH_UP * wt_ship_k; lo += SH_DOWN * wt_ship_k;
            hi += wt_su ? 1.9 * su_h0(wt_su_W) + 0.2 : 0.0;
            float ta = max((water_y + hi - ro.y) / rd.y, 0.0);
            float tb = min((water_y - lo - ro.y) / rd.y, t_water * 3.0 + 300.0);
            float t0 = ta;
            float f0 = ro.y + rd.y * ta - water_y - WT_SEA_H(ta);
            float t1 = -1.0, f1 = 0.0;
            if (f0 >= 0.0) {
                for (int i = 1; i <= 6; ++i) {
                    float u = float(i) / 6.0;
                    float ti = mix(ta, tb, u * u);
                    float fi = ro.y + rd.y * ti - water_y - WT_SEA_H(ti);
                    if (fi < 0.0) { t1 = ti; f1 = fi; break; }
                    t0 = ti; f0 = fi;
                }
            }
            if (t1 > 0.0) {
                for (int i = 0; i < 4; ++i) {
                    float tm = t0 - f0 * (t1 - t0) / min(f1 - f0, -1e-6);
                    float fm = ro.y + rd.y * tm - water_y - WT_SEA_H(tm);
                    if (fm < 0.0) { t1 = tm; f1 = fm; } else { t0 = tm; f0 = fm; }
                }
                float th = t0 - f0 * (t1 - t0) / min(f1 - f0, -1e-6);
                // (a trough behind ground that stands in front: the ground shows)
                t_water = (t > 0.0 && th > t) ? -1.0 : th;
            }
        }
#endif /* ! VIBE_WATER */
        if (wt_sw_k > 1e-4 && t_water > 0.0) wt_sw_g = wt_sw_k * wt_swell((ro + rd * t_water).xz, tw_t).yz;
    }
#endif /* ! VIBE_LITE */
#if !defined(VIBE_WATER) && !defined(VIBE_LITE) && !defined(VIBE_BAKE) && !defined(VIBE_MARCH_ONLY)
    if (wt_lens_near) {
        // (a crossing between the eye and the pixel's own place on the lens is behind the glass - unless both are under)
        bool eye_in = ro.y < scene.water_params.y + scene.water_swell.x, thrown = t_water > 0.0 && t_water < kUwLens && !(wt_lens_under && eye_in);
        if (thrown) t_water = -1.0;
        // (this pixel's place on the lens is over the water: what it looks down on begins right behind the glass. In the picture the eye goes under in, the crest before it
        //  was met a few centimetres off, nearer than anything is drawn, and the bare sea bed stood there - a large dark patch over the line, 2026-12-31)
        if (!wt_lens_under && t_water <= 0.0 && (thrown || eye_in) && rd.y < -1e-3) {
            float tl = kUwLens + max(wt_lens_h, 0.004) / -rd.y;
            if (t <= 0.0 || tl < t) t_water = tl;
        }
        if (thrown && t < 0.0 && t_water < 0.0) RM_NO_SURFACE;
    }
#endif
    // Both the depth grid and the ray search now have their final hit.
    // Leave the opaque boat visible. In the split pass also clear its record.
    if (t_water>0.0 && speedboat_dry(ro+rd*t_water,t_water)) RM_NO_SURFACE;
#ifdef VIBE_HIT
    // VIBE_DEBUG_STREAM_EDGE=1 (water_wet bit 2048): for a ground pixel near the stream, WHICH RULE
    // left it dry, into z (the ground pass paints it): 1 beyond the wet reach + 1.5 m, 2 the ground
    // stands above the surface inside the reach, 3 the same in the sinking 1.5 m past the reach,
    // 4 the surface stands over the ground but the walk back started under the water, 5 the
    // crossing was found at the water's edge (|y - surface| >= 8 cm). w = the holding segment.
    float wt_dbg_r = 0.0, wt_dbg_s = 0.0;
#ifndef VIBE_PATCHES_ONLY      /* (VIBE_DEBUG_STREAM_EDGE binds the other build: terrain_water_pass.cpp) */
    if (SW_ON(2048) && t_water <= 0.0 && t > 0.0 && scene.stream_info.x > 1.5) {
        vec3 Pd = ro + rd * t;
        WcAt Ad = wc_stream_at(Pd.xz);
        if (Ad.on) {
            float over = Ad.dist - wc_wet_reach(Ad);
            wt_dbg_s = Ad.seg + 1.0;
            if (over >= 1.5) wt_dbg_r = 1.0;
            else {
                float Sd = wr_stream_surface(Pd.xz);      // (with its relief, as the search sees it)
                if (Sd <= Pd.y + 0.002) wt_dbg_r = over > 0.0 ? 3.0 : 2.0;
                else {
                    float ta = max(0.0, t - (Sd - Pd.y + 2.0) / max(-rd.y, 0.04));
                    vec3 Pa = ro + rd * ta;
                    wt_dbg_r = Pa.y > wr_stream_surface(Pa.xz) ? 5.0 : 4.0;
                }
            }
        }
    }
#endif
    vec4 hit = t_water > 0.0
        ? water_hit_record(t_water, water_y, wt_stream_y, wt_sw_k, wt_fft_k, wt_shore ? water_shore_pack(wt_shore_g) : kNoShore)
        : g_patch_steep <= 0.0 && g_relief_off.y < 0.0 && !SW_ON(2048) ? vec4(t, 4.0 - g_relief_off.y, g_relief_off.xz)
        : vec4(t, 3.0 + 0.5 * g_patch_steep, g_patch_steep > 0.0 && !SW_ON(2048) ? g_patch_n.xz : vec2(wt_dbg_r, wt_dbg_s));
    imageStore(u_water_hit, ivec2(gl_FragCoord.xy), hit);
    if (t_water > 0.0 && scene.water_tiles.w != 0u) {
        ivec2 b = ivec2(gl_FragCoord.xy) / kWaterTile;
        WaterTiles(scene.water_tiles.xy).tile[b.y * water_tiles_columns() + b.x] = scene.water_tiles.w;
    }
    return;
#endif
#endif /* ! VIBE_WATER_PASS && ! VIBE_GROUND */
