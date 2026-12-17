// The hit image is native even when shading is reduced. Discarding a grid
// sample (sky, water, plants, castle floor) leaves zero distance in the grid.
// All of the native depth, motion and material coverage is reconstructed
// from the ORIGINAL hit. Only HDR and relief are shared.
vec2 grid_phase(bool temporal) {
    if (!temporal) return vec2(0);
    int f = scene.rt_flags.w & 3;
    return (vec2(f & 1, f >> 1) - 0.5) * 0.5;
}
#ifdef VIBE_REDUCED
ivec2 grid_sample() {
    vec2 grid = max(floor(scene.viewport.xy * abs(pc.grass_params.w) + 0.5), vec2(1));
    // Match grid_resolve's operation order. A UV round trip can snap a
    // sample one pixel left when a half-resolution boundary is integral.
    vec2 stepPx = scene.viewport.xy / grid;
    vec2 native = (gl_FragCoord.xy + grid_phase(pc.grass_params.w < 0.0)) * stepPx;
    return clamp(ivec2(native), ivec2(0), ivec2(scene.viewport.xy) - 1);
}
#else
layout(set = 0, binding = 9) uniform sampler2D u_grid_color;
layout(set = 0, binding = 10) uniform sampler2D u_grid_distance;
bool grid_resolve(float t, vec3 pos) {
    ivec2 extent = textureSize(u_grid_color, 0);
    vec2 uv = gl_FragCoord.xy * scene.viewport.zw;
    vec2 phase = grid_phase((int(pc.grass_params.w) & 8) != 0);
    ivec2 base = ivec2(floor(uv * vec2(extent) - 0.5 - phase));
    // The writer snaps to native texel centres. Account for the alternating
    // one- and two-pixel gaps at 75% and the asymmetric footprint at 50%.
    vec2 stepPx = scene.viewport.xy / vec2(extent);
    vec2 lo = floor((vec2(base) + 0.5 + phase) * stepPx);
    vec2 hi = floor((vec2(base) + 1.5 + phase) * stepPx);
    vec2 f = clamp((floor(gl_FragCoord.xy) - lo) / max(hi - lo, vec2(1)), 0.0, 1.0);
    float sum = 0.0;
    vec4 result = vec4(0);
    for (int i = 0; i < 4; ++i) {
        ivec2 off = ivec2(i & 1, i >> 1);
        ivec2 q = clamp(base + off, ivec2(0), extent - 1);
        float other = texelFetch(u_grid_distance, q, 0).x;
        // A foreground blade or cliff must not pull the background through.
        // Fall back to the native shader when this is an isolated surface.
        float d = abs(t - other) / (0.04 + 0.025 * t);
        if (!(other > 0.0 && d < 1.0)) continue;
        vec2 axis = mix(1.0 - f, f, vec2(off));
        float w = axis.x * axis.y * (1.0 - d * d);
        result += w * texelFetch(u_grid_color, q, 0);
        sum += w;
    }
    // A native fallback does derivative work and shares rays within its
    // quad. Keep all four lanes active if even one needs that path.
    bool ready = sum >= 0.25 || g_rm_dead;
    bvec4 qready = bvec4(subgroupQuadBroadcast(ready, 0u), subgroupQuadBroadcast(ready, 1u),
                         subgroupQuadBroadcast(ready, 2u), subgroupQuadBroadcast(ready, 3u));
    if (!all(qready)) return false;
    if (g_rm_dead) return true;
    result /= sum;
    vec4 clip = pc.mvp * vec4(pos, 1);
    vec4 prev = pc.prev_mvp * vec4(pos, 1);
    gl_FragDepth = dz_cap(clip.z / max(clip.w, 1e-4), 0.999989);
    outColor = vec4(result.rgb, 1.0);
    outGBuffer0 = vec4(clamp(result.rgb, vec3(0), vec3(1)), 8.0 / 255.0);
    outGBuffer1 = vec4(0.5, 0.5, 0.7 + 0.3 * result.a, 0.0);
    outMotion = clip.w > 0.0 && prev.w > 0.0
              ? 0.5 * (clip.xy / clip.w - prev.xy / prev.w) - scene.restir_params.zw : vec2(0);
    return true;
}
#endif
