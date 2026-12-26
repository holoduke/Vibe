// ---- Screen march before the hardware ray (scene.lp_flags bit 32; light_port.cpp) ----
// The reference game marches 16 steps over the depth picture before it traces a ray; where the
// march hits, the light there is last frame's lit picture at that point. What the traced
// scene lacks - grass, small plants, the screen-space-displaced relief - shows in reflections
// and bounce light that way, and the ray is saved. The march skips its first 3 pixels (the
// surface it starts on) and a hit must lie in front of the march by less than 1.5 steps'
// change of depth (+ 1 % of the distance).
// Before the include: `scene`, `pc` (inv_vp, prev_vp), `u_depth`, `u_motion`, depth_conv.glsl, contact_shadow.glsl (lp_view_depth).
layout(set = 0, binding = 28) uniform sampler2D u_lp_prev_lit;
bool lp_screen_march(vec3 ro, vec3 rd, float len, float jit, out vec3 rad) {
    rad = vec3(0.0);
    vec4 c0 = scene.lp_vp * vec4(ro, 1.0);
    vec4 c1 = scene.lp_vp * vec4(ro + rd * len, 1.0);
    const float kNear = 0.06;
    if (c0.w < kNear) return false;
    if (c1.w < kNear) c1 = mix(c0, c1, (c0.w - kNear) / (c0.w - c1.w));
    vec2 sz = vec2(textureSize(u_depth, 0));
    vec2 s0 = (c0.xy / c0.w * 0.5 + 0.5) * sz;
    const int kSteps = 16;
    float thick = abs(c1.w - c0.w) * (1.5 / float(kSteps)) + 0.01 * c0.w;
    for (int i = 0; i < kSteps; ++i) {
        float t = (float(i) + jit) / float(kSteps);
        vec4 c = mix(c0, c1, t);
        vec2 uv = (c.xy / c.w) * 0.5 + 0.5;
        if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) return false;
        if (distance(uv * sz, s0) < 3.0) continue;
        float hit_depth = texelFetch(u_depth, ivec2(uv * sz), 0).r;
        float zs = dz_std(hit_depth);
        if (zs >= 0.9999999) continue;
        float dz = c.w - lp_view_depth(zs);
        if (dz > 0.0 && dz < thick) {
            vec4 w4 = pc.inv_vp * vec4(uv * 2.0 - 1.0, hit_depth, 1.0);
            vec4 pp = pc.prev_vp * vec4(w4.xyz / w4.w, 1.0);
            if (pp.w < 1e-3) return false;
            vec2 puv = (pp.xy / pp.w) * 0.5 + 0.5;
            // (2026-12-12: what was hit may move on its own - a bus's seat seen from inside the bus: where its motion vector
            //  says it was, not where that point of the world was)
            vec2 hmv = texelFetch(u_motion, ivec2(uv * sz), 0).rg;
            if (hmv != vec2(0.0)) puv = uv - hmv - scene.restir_params.zw;
            if (puv.x <= 0.0 || puv.y <= 0.0 || puv.x >= 1.0 || puv.y >= 1.0) return false;
            rad = min(textureLod(u_lp_prev_lit, puv, 0.0).rgb, vec3(64.0));
            return true;
        }
    }
    return false;
}
