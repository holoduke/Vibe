// water_solver.glsl - what the water's surface takes from the local shallow-water solver round
// the camera (vk_engine/water/water_solver.cpp, shaders/water_solver.comp).
// The stream and active boat wakes also displace the surface. The water takes the height gradient into its normal, its
// velocity into the carried patterns, and its foam - faded out between 0.4 and 0.5 of the window
// from the eye, and where the cell is not the solver's.
//
// The includer declares the render picture and names it before including (after scene_ubo.glsl):
//   #define WS_TEX <sampler2D>   x: the surface over the authored top (m), yz: velocity (m/s),
//                                w: foam (0..1; -1 = not the solver's cell)   (scene binding 54)
#ifndef VIBE_WATER_SOLVER_GLSL
#define VIBE_WATER_SOLVER_GLSL

// The near-water ray refinement and the projected grid must agree. Keep
// this to one filtered tap per iteration. The solver damps the wake at
// the edge of the active region before writing the render texture.
const float WS_WAKE_UP = 0.55, WS_WAKE_DOWN = 0.32;      // (the drawn wake's bounds, m: the ray's search in terrain_rm_main_hit.glsl goes by them)
float ws_wake_height(vec2 p, float weight) {
#ifdef WS_TEX
    if (weight <= 0.0) return 0.0;
    vec2 uv = (p-scene.water_sw.xy)/scene.water_sw.z;
    vec2 edge = abs(uv-vec2(0.5));
    float fade = 1.0-smoothstep(0.40,0.50,max(edge.x,edge.y));
    if (fade <= 0.0) return 0.0;
    return weight * fade * clamp(textureLod(WS_TEX,uv,0.0).x,-WS_WAKE_DOWN,WS_WAKE_UP);
#else
    return 0.0;
#endif
}

struct WsAt {
    float k;        // how much of the solver is used here (0 outside its window / on the sea)
    vec2  grad;     // the surface's slope (rise per metre, x and z) over the authored top's
    vec2  vel;      // its current (m/s)
    float foam;     // its foam
    float dh;       // the surface over the authored top (m)
};

WsAt ws_at(vec2 p) {
    WsAt r;
    r.k = 0.0; r.grad = vec2(0.0); r.vel = vec2(0.0); r.foam = 0.0; r.dh = 0.0;
#ifdef WS_TEX
    if (scene.water_sw.w < 0.5) return r;
    float L = scene.water_sw.z;
    vec2 uv = (p - scene.water_sw.xy) / L;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return r;
    vec2 de = abs(p - scene.camera_pos.xz);
    float k = 1.0 - smoothstep(0.4 * L, 0.5 * L, max(de.x, de.y));      // (smoothstep: a linear fade kinked the surface's slope at the window's edge - a straight line across the water, 2026-11-28)
    if (k <= 0.0) return r;
    vec4 c = textureLod(WS_TEX, uv, 0.0);
    if (c.w < 0.0) k *= clamp(1.0 + c.w, 0.0, 1.0);          // (next to cells that are not the solver's)
    if (k <= 0.0) return r;
    float tx = 1.0 / float(textureSize(WS_TEX, 0).x);
    // (2026-11-27, the owner's "hard line between quiet water and foam": the fade above is one cell
    //  (0.2 m) - the solver's foam, slope and current ended in a line where its cells end (the sea, the
    //  home tile's edge, a dry bar). Four taps 4 cells out: faded over ~1.6 m instead)
    {
        float e4 = 0.0;
        e4 += clamp(1.0 + textureLod(WS_TEX, uv + vec2(4.0 * tx, 0.0), 0.0).w, 0.0, 1.0);
        e4 += clamp(1.0 + textureLod(WS_TEX, uv - vec2(4.0 * tx, 0.0), 0.0).w, 0.0, 1.0);
        e4 += clamp(1.0 + textureLod(WS_TEX, uv + vec2(0.0, 4.0 * tx), 0.0).w, 0.0, 1.0);
        e4 += clamp(1.0 + textureLod(WS_TEX, uv - vec2(0.0, 4.0 * tx), 0.0).w, 0.0, 1.0);
        k *= smoothstep(0.0, 1.0, 0.25 * e4);
        if (k <= 0.0) return r;
    }
    float cell = L * tx;
    // (2026-11-29: the reference blurs the solver's height - a 9-tap Gaussian, sigma ~2 cells - before the
    //  water takes its slope; here it was one-cell central differences of the raw height, and bow waves and
    //  pile-ups mirrored in cell-sized facets and speckles. Four bilinear taps at the corners 1.5 cells out,
    //  each the mean of 2 x 2 cells, give the slope over a ~4-cell footprint - a box-blurred gradient - at
    //  the same four fetches.)
    vec2 app = textureLod(WS_TEX, uv + vec2( 1.5,  1.5) * tx, 0.0).xw, amp = textureLod(WS_TEX, uv + vec2(-1.5,  1.5) * tx, 0.0).xw;
    vec2 apm = textureLod(WS_TEX, uv + vec2( 1.5, -1.5) * tx, 0.0).xw, amm = textureLod(WS_TEX, uv + vec2(-1.5, -1.5) * tx, 0.0).xw;
    float hpp = app.x, hmp = amp.x, hpm = apm.x, hmm = amm.x;
    r.k = k;
    r.grad = vec2((hpp + hpm) - (hmp + hmm), (hpp + hmp) - (hpm + hmm)) / (2.0 * 3.0 * cell);
    r.grad *= 1.0 / max(1.0, length(r.grad) / 0.6);          // (a cell-sized spike at a stone's face is not a facet)
    r.vel = c.yz;
    // (2026-12-26: a boat's white water showed the solver's cells as blocks: mostly the mean of the same four taps)
    r.foam = 0.3 * max(c.w, 0.0) + 0.175 * (max(app.y, 0.0) + max(amp.y, 0.0) + max(apm.y, 0.0) + max(amm.y, 0.0));
    r.dh = c.x;
#endif
    return r;
}

// Only the surface over the authored top (m), faded like ws_at: one tap (the wet band on the banks).
float ws_dh(vec2 p) {
#ifdef WS_TEX
    if (scene.water_sw.w < 0.5) return 0.0;
    float L = scene.water_sw.z;
    vec2 uv = (p - scene.water_sw.xy) / L;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 0.0;
    vec2 de = abs(p - scene.camera_pos.xz);
    float k = 1.0 - smoothstep(0.4 * L, 0.5 * L, max(de.x, de.y));      // (smoothstep: a linear fade kinked the surface's slope at the window's edge - a straight line across the water, 2026-11-28)
    vec4 c = textureLod(WS_TEX, uv, 0.0);
    // (2026-11-28, the owner's straight line across the pool: next to cells that are not the solver's its
    //  height was dropped to nothing in one cell - a step in the surface, drawn as a line by the light. Faded
    //  as ws_at fades its terms: over ~1.6 m from four taps four cells out)
    if (k <= 0.0) return 0.0;
    if (c.w < 0.0) k *= clamp(1.0 + c.w, 0.0, 1.0);
    float tx = 1.0 / float(textureSize(WS_TEX, 0).x);
    float e4 = 0.0;
    e4 += clamp(1.0 + textureLod(WS_TEX, uv + vec2(4.0 * tx, 0.0), 0.0).w, 0.0, 1.0);
    e4 += clamp(1.0 + textureLod(WS_TEX, uv - vec2(4.0 * tx, 0.0), 0.0).w, 0.0, 1.0);
    e4 += clamp(1.0 + textureLod(WS_TEX, uv + vec2(0.0, 4.0 * tx), 0.0).w, 0.0, 1.0);
    e4 += clamp(1.0 + textureLod(WS_TEX, uv - vec2(0.0, 4.0 * tx), 0.0).w, 0.0, 1.0);
    k *= smoothstep(0.0, 1.0, 0.25 * e4);
    return c.x * k;
#else
    return 0.0;
#endif
}

#endif
