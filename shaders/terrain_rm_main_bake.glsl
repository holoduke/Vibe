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
    // LEVEL GROUND BESIDE A WALL (2027-01-01). Within that distance of a rock wall the mean of both sides made a slope of it: the strip was worked out
    // per pixel, a quarter of what the ground cost along a road's cutting. It takes its own side's slope (land_slope, terrain_rm_height_tex.glsl)
    // where that is next to level; a point on the face itself has neither side so. How far off the wall is, is then searched for along both
    // axes, eight heights more (the rise half a metre away says nothing: beside a sheer wall it is all or none): g_wall_foot, g_wall_near.
    // (2027-01-02: a wall is a rise of 6 in 10, whatever the texel. It was 30 cm over two texels: on the far levels, 4 to 30 m, any swell
    //  of the land was a wall, and all ground from a few hundred metres on lay up to 42 % too dark. The strip is half a metre wide: a coarser
    //  texel has the share of it that lies in it, and from 1 m a texel on none.)
    {
        vec4  hs = vec4(0.0);                                // (left, right, back, front)
        vec2  wd = vec2(1e3), up = vec2(0.0);                // (along x and z: how far to where it rises; to which side, 0 none)
        float lo = 0.0, hi = 0.0;
        RM_ONE_COPY for (int i = 0; i < 13; ++i) {
            int  ax = i < 5 ? (i + 1) / 2 - 1 : (i - 5) / 4, st = i - 5 - 4 * ax;
            float s = i == 0 ? 0.0 : (i & 1) != 0 ? bake_le : -bake_le;
            if (i == 5) {
                vec2 own = land_slope(hs, bake_h, bake_le);
                bake_sl = hs.yw - hs.xz;
                if (dot(own, own) >= 0.09) break;
                bake_sl = own * (2.0 * bake_le);
                vec2 a = hs.xz - bake_h, b = hs.yw - bake_h;
                up = mix(vec2(0.0), mix(vec2(-1.0), vec2(1.0), greaterThan(b, a)), greaterThan(max(a, b), vec2(0.60 * bake_le)));
                if (up == vec2(0.0) || bake_le > 1.5) { up = vec2(0.0); break; }
            }
            if (i >= 5) {
                if (up[ax] == 0.0) continue;
                if (st == 0) { lo = 0.0; hi = bake_le; }
                s = up[ax] * 0.5 * (lo + hi);
            }
            float lh = rm_patch_height(bake_xz + (i == 0 || ax == 0 ? vec2(s, 0.0) : vec2(0.0, s)), t, false);
            if (i == 0) bake_h = lh;
            else if (i < 5) hs[(i - 1) ^ 1] = lh;            // (the odd steps are the far sides)
            else { if (lh > bake_h + 0.5 * bake_le) hi = 0.5 * (lo + hi); else lo = 0.5 * (lo + hi); if (st == 3) wd[ax] = hi; }
        }
        if (up != vec2(0.0)) {
            // (what lies there reaches out a hand here, two feet there)
            float d = inversesqrt(dot(1.0 / wd, 1.0 / wd)) / bake_le;
            float n = 0.45 * tile_noise2(bake_xz, 0.8, vec2(37.0)) + 0.35 * tile_noise2(bake_xz, 2.7, vec2(5.0)) + 0.20 * tile_noise2(bake_xz, 9.0, vec2(71.0));
            float in_it = 0.5 / bake_le;
            g_wall_foot = in_it * smoothstep(-0.12, 0.12, 0.88 - d - 1.5 * clamp(n - 0.42, 0.0, 0.45));
            g_wall_near = in_it * max(1.0 - d, 0.0);
        }
    }
    vec3  ro = vec3(bake_xz.x, bake_h + t, bake_xz.y);
    bool  water_on = scene.water_params.x > 0.5, water_only = false;
    float water_y = scene.water_params.y, t_water = -1.0, t_water_plane = -1.0;
