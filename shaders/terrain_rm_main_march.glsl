#ifdef VIBE_MARCH_ONLY
    {
        // This build IS the low-resolution march: one distance per block of pixels, nothing else.
        bool  air_lo = ro.y > terrainMaxHeight() + 60.0;
        // No further than the nearest object that covers the WHOLE block (the farthest of the
        // depth pre-pass's pixels under it): the full pass does not march behind trees, rocks
        // or walls either - without this the block's ray walked on to the ground behind them.
        float t_lim = t_water_plane;
        float t_obj_far = 1e9;
        {
            float dv = scene.rm_perf.march_div;
            vec2 c = gl_FragCoord.xy * dv * scene.viewport.zw;            // the block's centre
            vec2 o = (dv > 2.5 ? 0.25 * dv : 0.0) * scene.viewport.zw;     // (wider blocks: four gathers)
            vec4 g0 = dz_std(textureGather(u_prepass_depth, c - o, 0));
            float zf = max(max(g0.x, g0.y), max(g0.z, g0.w));
            if (dv > 2.5) {
                vec4 g1 = dz_std(textureGather(u_prepass_depth, c + o, 0)), g2 = dz_std(textureGather(u_prepass_depth, c + vec2(o.x, -o.y), 0)),
                     g3 = dz_std(textureGather(u_prepass_depth, c + vec2(-o.x, o.y), 0));
                zf = max(max(zf, max(max(g1.x, g1.y), max(g1.z, g1.w))),
                         max(max(max(g2.x, g2.y), max(g2.z, g2.w)), max(max(g3.x, g3.y), max(g3.z, g3.w))));
            }
            if (zf < 0.9999999) {
                vec4 Pp = mix(vWNear, vWFar, zf);
                t_obj_far = length(Pp.xyz / Pp.w) * 1.02 + 0.3;
                if (t_lim < 0.0 || t_obj_far < t_lim) t_lim = t_obj_far;
            }
        }
        float tg = 0.0;
        float r = (water_only || air_lo) ? 0.0
                : raymarch_lo(ro, rd, t_lim, 1.68 * scene.viewport.w * scene.rm_perf.march_div * 0.75, tg);
        // (stopped at an object, or at the water: the grass may still stand in front of it)
        if (tg > 1e8 && t_lim > 0.0) tg = 0.0;
        outColor = vec4(r, tg, 0.0, 0.0);
        // The sun's shadow at this block's hit (rm_perf.flags bit 4): march on to the ground, and
        // unless something stands in front of it there, work out the two shadow terms once
        // for the whole block.
        outShadeLo = vec4(0.0);
#ifndef VIBE_MARCH_DISTANCE_ONLY
        // (Not where an object stands in front of the ground - trees, rocks, the castle: the
        // full pass does not shade the ground there either. The depth pre-pass tells, before
        // any marching is done.)
        bool  hidden = t_obj_far < r;
        // (rm_perf.flags bit 8, "start from the low-resolution hit": the hit alone is kept, w = 0.25)
        if ((scene.rm_perf.flags & 12) != 0 && r > 0.0 && r < 1e8 && !hidden) {
            g_rm_no_relief = true;
            float th = raymarch(ro, rd, min(t_lim > 0.0 ? t_lim : 1400.0, 1400.0), r);
            g_rm_no_relief = false;
            if (th > 0.0 && th < 1400.0 && (t_water_plane < 0.0 || th < t_water_plane)) {
                vec3 sun = scene.sun_direction.xyz;
                outShadeLo = vec4(0.0, 0.0, th, 0.25);
                if ((scene.rm_perf.flags & 4) != 0) {
                    // (the baked landscape's normal: enough to tell which way the ground faces
                    // and to lift the shadow rays off it; the point itself a little above the
                    // relief-free hit, where the drawn ground is)
                    vec3 ph = ro + rd * th + vec3(0.0, 0.055 * (1.0 - smoothstep(10.0, 26.0, th)), 0.0);
                    vec3 nh = all(lessThan(abs(ph.xz), vec2(kHeightmapSide * 0.5 - 2.0))) ? meshNormal(ph.xz) : vec3(0.0, 1.0, 0.0);
                    // (well turned from the sun: left to the pixels themselves - none of them
                    // that is lit after all may inherit a block's "no light")
                    if (dot(nh, sun) > -0.30) {
                        float ss = RMDBG(4) ? 0.0 : rm_self_shadow_base(ph, nh, sun);
                        float ds = rm_rt_sun_shadow(ph, dot(nh, sun), sun, ss).x;
                        outShadeLo = vec4(ss, ds, th, 1.0);
                    }
                }
            }
        }
#endif
        return;
    }
#endif
