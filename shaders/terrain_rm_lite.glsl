// Part of terrain_raymarch.frag: ALL of main() for the "first start" build (VIBE_LITE, terrain_raymarch_lite.frag).
// The game cannot be played before the driver has compiled this one, so its SIZE is what counts: the compiler
// pastes every call in, and one copy of the ground's height formula is most of this shader. So there is ONE
// call of the height and ONE of the stream here, each in a loop that is asked for the next point (2026-12-25:
// before, this build ran the full passes' searches - five of them, some twenty copies, 4.7 MB, two minutes).
// The rule for anything added here: no second call of terrainM_lod, wc_stream_at or anything that calls them.
// The ground is where the full shader puts it: from the patches' depth picture where they draw it (to the
// centimetres the mesh is off the formula), else by a walk along the ray. The loose stones' relief, the swell
// and the swash are left to the full passes.

// The stand-in's water: flat, the sky's colour at a slant.
vec3 lite_water(vec3 pos, vec3 rd) {
    float fres = 0.03 + 0.97 * pow(1.0 - clamp(-rd.y, 0.0, 1.0), 5.0);
    vec3 sky_l = (scene.sky_color.rgb * 0.55 + scene.sun_color.rgb * 0.10) * mix(1.0, 0.35, smoothstep(0.80, 1.0, scene.sky_sh[3].a));      // (a dark deck lies dark on it)
    // (from high up the open sea's blue: by the colour it has at the shore it was a green plain)
    vec3 own = mix(scene.water_color.rgb, vec3(0.012, 0.036, 0.085), rm_air_look(0.0));
    vec3 deep_l = own * (scene.sun_color.rgb * scene.sun_color.a * max(scene.sun_direction.y, 0.0) * 0.6 + scene.sky_color.rgb * 0.5);
    return mix(deep_l, sky_l, fres) * mix(0.96, 1.04, noise2(pos.xz * 0.7 + scene.water_params.w * 0.4));
}

#ifdef VIBE_LITE_WATER
// (terrain_water_lite.frag: that water alone, on the hit pass's record, while the water pass is still being compiled -
//  terrain_water_pass.cpp)
void main() {
    vec4 w = imageLoad(u_water_hit, ivec2(gl_FragCoord.xy));
    if (!water_has_hit(w.y)) discard;
    vec3 rd = normalize(vWFar.xyz / vWFar.w - vWNear.xyz / vWNear.w), pos = scene.camera_pos.xyz + rd * w.x;
    lite_out(pos, lite_water(pos, rd));
}
#else
// What the loop is doing with the height it just got.
const int kLiteWalk = 0, kLiteClose = 1, kLiteNx = 2, kLiteNz = 3;

void lite_main(vec3 ro, vec3 rd, float t_water_plane) {
    // In front of the ground: an object of the pre-pass (as in terrain_rm_main_hit.glsl), or the water's plane.
    float t_obj = 1e9;
    if (pc.emissive.x < 0.0) {
        float zpre = texelFetch(u_prepass_depth, ivec2(gl_FragCoord.xy), 0).r;
        if (dz_std(zpre) < 0.9999999) t_obj = length(rm_relative_from_depth(zpre));
    }
    float t_obj_pad = t_obj < 1500.0 ? t_obj * 1.02 + 0.3 : t_obj;      // (ground that touches an object: the depth test decides)
    float reach = rm_far_limit(ro.y);
    if (reach < 10500.0 && ro.y < brunaCeiling && brunaRay(ro, rd, 10500.0)) reach = 10500.0;
    float range_t = 0.0;
    if (reach < 32000.0 && rangeRay(ro, rd, 32000.0, range_t)) reach = 32000.0;
    float t_end = min(reach, t_obj_pad);
    if (t_water_plane > 0.0) t_end = min(t_end, t_water_plane);
    bool  cone = brunaRay(ro, rd, t_end), range = rangeRay(ro, rd, t_end, range_t);
    float maxH = cone || range ? brunaCeiling : terrainBaseCap();

    // Where the walk begins: at the patches' ground if they drew this pixel, beyond them if they did not.
    float t = 0.05;
    bool  on_mesh = false, walk = true;
    if (pc.tex_params.x < 0.0 && (ro.y <= terrainMaxHeight() + 60.0 || scene.height_origin.z > 1500.0)) {
        float z = texelFetch(u_patch_depth, ivec2(gl_FragCoord.xy), 0).r;
        if (z > 0.0) {
            t = (kPatchNear / z) / max(dot(vec3(pc.mvp[0][3], pc.mvp[1][3], pc.mvp[2][3]), rd), 1e-4);
            on_mesh = t < 0.95 * max(scene.height_origin.z, 1500.0);      // (its outer rim is a skirt: walked)
            if (on_mesh && t > t_end) walk = false;
            if (!on_mesh) t = t * 0.85 - 20.0;
        } else t = max(scene.height_origin.z, 1500.0) * 0.92;
    }
    if (!on_mesh) {
        if (rd.y > -1e-4 && (ro.y > maxH || (rd.y > 0.35 && !cone && !range))) walk = false;
        if (ro.y > maxH && rd.y < 0.0) t = max(t, (ro.y - maxH) / -rd.y);
        if (range && !cone && rd.y >= 0.0 && ro.y > terrainBaseCap()) t = max(t, range_t);
        if (t > t_end) walk = false;
    }

    // THE one loop with the height in it: the walk, the closing in on the crossing, then the slope beside it.
    bool  hit = false;
    vec3  pos = ro + rd * t, nor = vec3(0.0, 1.0, 0.0);
    if (walk) {
        int   mode = on_mesh ? kLiteNx : kLiteWalk, k = 0;
        float ta = t, ha = 1.0, tb = t, hb = -1.0, h0 = pos.y, hx = 0.0;
        bool  mesh_h = on_mesh;                   // (the mesh's point: its own height is still to be asked for)
        float e = max(0.6, t * 0.004);
        vec2  q = pos.xz;
        g_rm_fp_only = true;
        RM_ONE_COPY for (int i = 0; i < 320; ++i) {
            float hq = terrainM_lod(q, t);
            if (mode == kLiteWalk) {
                float h = pos.y - hq;
                if (h <= 0.0012 * t) {
                    hit = true;
                    tb = t; hb = min(h, -1e-4); k = 0;
                    if (h > 0.0 || ta >= t) { h0 = hq; mode = kLiteNx; }
                    else { mode = kLiteClose; t = 0.5 * (ta + tb); }
                } else {
                    if (t >= t_end || (rd.y > 0.0 && pos.y > maxH)) break;
                    ta = t; ha = h;
                    float stride = max(h * 0.55 * (1.0 + min(t * 0.006, 2.5)), 0.0025 * t);
                    if (cone && distance(pos.xz, brunaCentre) < 4400.0) stride = min(stride, max(48.0, h * 0.46));
                    if (range) stride = max(stride, 0.004 * t);
                    if (range && !cone && rd.y > 0.0 && pos.y > terrainBaseCap() && t + stride < range_t) stride = range_t - t;      // (over the plain's ceiling: straight on to the range)
                    t = min(t + stride, t_end);
                }
            } else if (mode == kLiteClose) {
                float h = pos.y - hq;
                if (h > 0.0) { ta = t; ha = h; } else { tb = t; hb = min(h, -1e-4); }
                if (++k >= 5) { h0 = hq; mode = kLiteNx; }
                else t = k < 2 ? 0.5 * (ta + tb) : (ta * hb - tb * ha) / (hb - ha);
            } else if (mode == kLiteNx) {
                if (mesh_h) { h0 = hq; mesh_h = false; hit = true; }
                else { hx = hq; mode = kLiteNz; }
            } else {
                nor = normalize(vec3(h0 - hx, e, h0 - hq));
                break;
            }
            pos = ro + rd * t;
            if (mode >= kLiteNx) e = max(0.6, t * 0.004);
            q = pos.xz + (mode == kLiteNx ? vec2(e, 0.0) : mode == kLiteNz ? vec2(0.0, e) : vec2(0.0));
        }
        g_rm_fp_only = false;
    }
    if (hit && t > t_obj_pad) hit = false;

    // The water: the still plane, or the stream over the bed the ray met (its surface taken as level there).
    float t_water = t_water_plane > 0.0 && t_water_plane < t_obj && (!hit || t_water_plane < t) ? t_water_plane : -1.0;
    if (hit && t_water < 0.0 && scene.stream_info.x > 1.5 && (hydro_mask(pos.xz) & 1u) != 0u) {
        WcAt A = wc_stream_at(pos.xz);
        if (A.on && A.dist < wc_wet_reach(A) && A.surf > pos.y + 0.002)
            t_water = max(t - (A.surf - pos.y) / max(-rd.y, 0.04), 0.05);
    }
    if (!hit && t_water < 0.0) RM_NO_SURFACE;

    vec3 col;
    if (t_water > 0.0) {
        pos = ro + rd * t_water;
        col = lite_water(pos, rd);
    } else {
        const float kCastle = 11.05;            // (the castle's floor owns its square: terrain_rm_main_ground.glsl)
        if (abs(pos.x) < kCastle && abs(pos.z) < kCastle) discard;
        float up = nor.y, wl = scene.water_params.y;
        float v = tile_noise2(pos.xz, 0.06, vec2(0.0)) * 0.6 + tile_noise2(pos.xz, 0.9, vec2(0.0)) * 0.4;
        vec3 alb = mix(vec3(0.120, 0.112, 0.102) * mix(0.8, 1.15, v),
                       mix(vec3(0.040, 0.056, 0.024), vec3(0.075, 0.082, 0.040), v), smoothstep(0.52, 0.74, up) * (1.0 - 0.75 * smoothstep(80.0, 170.0, pos.y + 40.0 * v)));
        alb = mix(alb, vec3(0.27, 0.235, 0.165), (1.0 - smoothstep(wl + 0.3, wl + 1.6, pos.y)) * float(scene.water_params.x > 0.5));
        alb = mix(alb, vec3(0.80, 0.83, 0.88), smoothstep(0.55, 0.75, up) * max(g_snow, smoothstep(250.0, 330.0, rangeClimateY(pos.y, pos.xz) + 40.0 * v)));
        if (!rm_far_chart()) brunaGround(pos, t, brunaField(pos.xz), vec3(1.0), alb, nor);
        float shade_l = 1.0;
        if (rm_dry_on()) {      // (dry country and desert, dry_ground.glsl in short)
            vec4 vr = rm_world_vr4(pos.xz);
            vec3 kinds = cl_kinds(vr.z, vr.w, vr.x);
            alb = dry_grass(alb, vr.z, v - 0.5);
            alb = mix(alb, mix(vec3(0.290, 0.200, 0.126), vec3(0.375, 0.190, 0.104), kinds.y) * mix(0.85, 1.1, v), kinds.z);
            alb = mix(alb, vec3(0.560, 0.388, 0.216), dry_sand_here(pos.xz) * smoothstep(0.50, 0.68, up));
            shade_l = mix(1.0, 1.9, smoothstep(0.50, 0.76, vr.z));
        }
        vec2 ruv, rdir;
        vec2 road = g_far_chart ? vec2(0.0) : roadWeights(pos.xz, ruv, rdir);
        alb = mix(alb, vec3(0.115, 0.095, 0.070), road.y);
        alb = mix(alb, vec3(0.20, 0.20, 0.19) * mix(0.85, 1.1, v), road.x);
        if (!g_far_chart && rm_hw_in(pos.xz)) {      // (the highways' asphalt, ploughed in winter: cars drove over a meadow, or over snow, until the full build came)
            float hd = abs(rm_hw_dh(pos.xz).x), px = max(t * 0.003, 0.05);
            float slush = 0.7 * g_snow * smoothstep(3.2, 5.0, hd + 2.0 * (v - 0.5));
            alb = mix(alb, mix(vec3(0.062, 0.062, 0.063) * mix(0.9, 1.1, v), vec3(0.62, 0.65, 0.70), slush), 1.0 - smoothstep(5.5 - px, 5.5 + px, hd));
        }
        float dif = max(dot(nor, scene.sun_direction.xyz), 0.0) * sun_horizon_lit(u_sun_horizon, pos);
        vec3 lin = dif * scene.sun_color.rgb * scene.sun_color.a + shade_l * (0.45 + 0.35 * up) * scene.sky_color.rgb * 0.75;
        if (FLAT_GROUND) lin = flat_light();        // ("simplest shading")
        col = alb * lin;
        brunaLava(pos, nor, rd, t, col);
    }
    lite_out(pos, col);
}

void main() {
    g_far_chart = scene.globe_info.x > 0.5;
    nf_setup();
    foot_bounds_init();
    vec3  ro = scene.camera_pos.xyz, rd = normalize(vWFar.xyz / vWFar.w - vWNear.xyz / vWNear.w);
    // (the same plane, with the same end toward the horizon, as in terrain_raymarch.frag's main)
    float water_y = scene.water_params.y, tw = -1.0;
    if (scene.water_params.x > 0.5) tw = wl_plane(ro, rd, water_y);
    if (ro.y > 220.0 && tw > rm_far_limit(ro.y) * mix(3.0, 1.0, smoothstep(220.0, 1200.0, ro.y))) tw = -1.0;
    lite_main(ro, rd, tw);
}
#endif /* ! VIBE_LITE_WATER */
