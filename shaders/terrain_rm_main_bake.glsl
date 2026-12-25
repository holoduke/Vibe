    // The bake build (terrain_rm_bake.glsl; vk_engine/terrain_bake.cpp): this fragment is a texel of
    // one level of the baked ground texture. model[0] = the window's first world index (x, z),
    // the texel's size, and the distance the level is made for. The texel's world index is the
    // one inside the window that falls on this place in the picture; the eye stands straight
    // above it at the level's distance. No footprints (they change from step to step).
    g_foot_r2 = -1.0;
    ivec2 bake_w0 = ivec2(pc.model[0].xy);
    ivec2 bake_i  = bake_w0 + ((ivec2(gl_FragCoord.xy) - bake_w0) & (kBakeSize - 1));
    vec2  bake_xz = (vec2(bake_i) + 0.5) * pc.model[0].z;
    float t = pc.model[0].w;
    g_bake_cam_d = t;
#ifdef VIBE_SUN_CACHE
    // The ground's cached sun visibility (ground_sun_cache.glsl; vk_engine/ground_sun.cpp): this
    // texel's ground, one ray toward the sun against the still objects - the far ray of
    // rm_rt_sun_shadow, from the same place. model[1].xy: the distances from the eye this level is
    // made for (outside them: 0, "not made" - the terrain pass traces there itself).
    {
        float v = 0.0;
        vec2  dxz = bake_xz - scene.camera_pos.xz;
        if (dot(dxz, dxz) <= pc.model[1].y * pc.model[1].y && scene.sun_direction.y > 0.0) {
            vec3  sp = vec3(bake_xz.x, rm_patch_height(bake_xz, t, false), bake_xz.y);
            float d3 = distance(sp, scene.camera_pos.xyz);
            if (d3 >= pc.model[1].x && d3 <= pc.model[1].y) {
                float e  = max(pc.model[0].z, 0.25);
                float hx = rm_patch_height(bake_xz + vec2(e, 0.0), t, false);
                float hz = rm_patch_height(bake_xz + vec2(0.0, e), t, false);
                vec3  nr = normalize(vec3(sp.y - hx, e, sp.y - hz));
                vec3  L  = scene.sun_direction.xyz;
                vec3  fo = sp + nr * (0.15 + d3 * 0.002) + L * (0.3 + d3 * 0.002);
                g_rq_leaf_solid = adaptive_leaves() && ((scene.rt_flags.x >> 2) & 3) >= 1;
                v = gsc_any_hit(fo, L, max(220.0, tower_sun_reach(fo,L))) ? 1.0 / 255.0 : 1.0;
                if (pc.model[1].z > 0.5) v = 1.0 / 255.0;      // (VIBE_TEST_GROUND_SUN=1: all "shadowed" - to see where it is read)
            }
        }
        outColor = vec4(v, 0.0, 0.0, 1.0);
        return;
    }
#endif
    vec3  rd = vec3(0.0, -1.0, 0.0);
    // The texel's height, and the four beside it for the slope of the surface the patch mesh draws (over a metre or two
    // texels: terrain_raymarch.frag, land_ny) - one copy of the height in the code.
    float bake_le = max(pc.model[0].z * 2.0, 0.5), bake_h = 0.0;
    vec2  bake_sl = vec2(0.0);
    RM_ONE_COPY for (int i = 0; i < 5; ++i) {
        float s = i == 0 ? 0.0 : (i & 1) != 0 ? bake_le : -bake_le;
        float lh = rm_patch_height(bake_xz + (i < 3 ? vec2(s, 0.0) : vec2(0.0, s)), t, false);
        if (i == 0) bake_h = lh; else if (i < 3) bake_sl.x += lh * sign(s); else bake_sl.y += lh * sign(s);
    }
    vec3  ro = vec3(bake_xz.x, bake_h + t, bake_xz.y);
    bool  water_on = scene.water_params.x > 0.5, water_only = false;
    float water_y = scene.water_params.y, t_water = -1.0, t_water_plane = -1.0;
