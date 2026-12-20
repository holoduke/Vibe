#version 460
#include "depth_conv.glsl"
#include "finite.glsl"
#include "temporal_history.glsl"

// Temporal AA + spatial à-trous denoise.
//
//   spatial_filtered = a-trous(current, depth)
//                       — 5x5 cross-bilateral, weighted by depth + luminance
//                         distance to the center pixel.
//   final            = spatial_filtered  ×  (1 - alpha)  +
//                      variance_clip(reprojected_history)  ×  alpha
//
// Variance clipping replaces the original min/max neighborhood clamp: history
// is clamped to mean ± k·stddev of the 3x3 current-frame box. Less aggressive
// than the min/max box, dramatically reduces edge flicker on sub-pixel-
// jittered static views, and tolerates the natural variance of HDR pixels
// without false rejection.

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D current_color;
layout(set = 0, binding = 1) uniform sampler2D history_color;
layout(set = 0, binding = 2) uniform sampler2D current_depth;

layout(set = 0, binding = 3) uniform TaaUBO {
    vec4 viewport;          // x: w, y: h, z: 1/w, w: 1/h
    vec4 params;            // x: history_blend, y: depth_reject_threshold,
                            // z: history_valid (0/1), w: spatial_strength
    mat4 inv_vp;            // current frame
    mat4 prev_vp;           // previous frame (the difference of the two sub-pixel offsets taken out)
    vec4 eye;               // xyz: the eye, w: switches (frame.cpp write_pass_ubos), bits below
} taa;
// taa.eye.w: 1 = water keeps less history, 2 = VIBE_NAN_SHOW, 4 = the projection carries the sub-pixel
// offset AND the sky is already in the colour (the sky is resolved like everything else, and a
// history inside the box weighs kInBoxHistory).
const float kInBoxHistory = 0.95;     // (0.9 until it was seen: standing in fine grass the picture still crawled, a tenth of each new sample showing)

// Per-pixel screen-space motion vector written by cube.frag at location=1
// of the world pass. Encodes current_uv - prev_uv: dynamic surfaces get
// correct reprojection because cube.vert applied per-instance prev_model.
// Sky pixels (no fragment runs) keep the cleared (0, 0), which means
// "history at the same pixel" — fine because the sky is procedural and
// view-direction-driven by compose anyway.
layout(set = 0, binding = 4) uniform sampler2D motion_color;
// The G-buffer: a water pixel (material 8, gbuffer1.b = 0.66: terrain_rm_main_water.glsl) keeps
// less history - its motion vector is the surface's, but what it shows (the mirror, the moving
// waves) does not move with the surface. The reference game's fresh-sample term for water,
// 1 / (1 + 0.001 d^2): near water nearly all fresh, far water the usual history.
layout(set = 0, binding = 5) uniform sampler2D gbuf0;
layout(set = 0, binding = 6) uniform sampler2D gbuf1;

const float kAtrousKernel[5] = float[](0.0625, 0.25, 0.375, 0.25, 0.0625);

float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// The history read with a Catmull-Rom filter (five bilinear taps: the nine of the optimised
// form without its corners). A history that is read between texels every frame - a slow pan -
// loses sharpness with every plain bilinear read, the more the heavier it weighs; this filter
// keeps it. At a texel centre it returns that texel exactly (temporal_history.glsl
// history_cubic_weights). Its negative lobes can ring: the caller clips the result to the
// neighbourhood box as it does anyway.
vec4 history_catmull_rom(sampler2D tex, vec2 uv, vec2 size) {
    vec2 p = uv * size;
    vec2 c = floor(p - 0.5) + 0.5;
    vec2 f = p - c;
    vec4 wx = history_cubic_weights(f.x), wy = history_cubic_weights(f.y);
    vec2 w0 = vec2(wx.x, wy.x), w1 = vec2(wx.y, wy.y), w2 = vec2(wx.z, wy.z), w3 = vec2(wx.w, wy.w);
    vec2 w12 = w1 + w2;
    vec2 t0 = (c - 1.0) / size, t3 = (c + 2.0) / size, t12 = (c + w2 / w12) / size;
    vec4 r = textureLod(tex, vec2(t12.x, t0.y), 0.0) * (w12.x * w0.y)
           + textureLod(tex, vec2(t0.x, t12.y), 0.0) * (w0.x * w12.y)
           + textureLod(tex, vec2(t12.x, t12.y), 0.0) * (w12.x * w12.y)
           + textureLod(tex, vec2(t3.x, t12.y), 0.0) * (w3.x * w12.y)
           + textureLod(tex, vec2(t12.x, t3.y), 0.0) * (w12.x * w3.y);
    float wsum = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / wsum, vec4(0.0));
}

// The edge-aware filter and variance clip use the same 5x5 neighbourhood.
// Accumulate both from one fetch per neighbour. Seed the centre explicitly
// so it contributes exactly once even along a clamped image boundary.
vec3 neighbourhood(ivec2 ip, vec3 center, float center_d, bool spatial, bool temporal,
                   out vec3 mn_out, out vec3 mx_out, out vec3 mn3_out, out vec3 mx3_out) {
    vec3 mean = center, mean_sq = center * center;
    // (the least and the most of the 3x3 round the pixel: the box the heavy in-box history is tested against)
    mn3_out = center; mx3_out = center;
    float center_l = lum(center);
    float wsum = kAtrousKernel[2] * kAtrousKernel[2];
    vec3 sum = center * wsum;
    ivec2 last = ivec2(taa.viewport.xy) - 1;
    for (int j = -2; j <= 2; ++j) {
        for (int i = -2; i <= 2; ++i) {
            if (i == 0 && j == 0) continue;
            ivec2 q = clamp(ip + ivec2(i, j), ivec2(0), last);
            vec3 c = finite_clamp(texelFetch(current_color, q, 0).rgb, 16.0);
            if (temporal) {
                mean += c;
                mean_sq += c * c;
                if (abs(i) <= 1 && abs(j) <= 1) { mn3_out = min(mn3_out, c); mx3_out = max(mx3_out, c); }
            }
            if (spatial) {
                float d = texelFetch(current_depth, q, 0).r;
                float xd = (d - center_d) * 200.0;
                float xl = (lum(c) - center_l) * 3.5;
                float wk = kAtrousKernel[i + 2] * kAtrousKernel[j + 2];
                float w = wk / ((1.0 + xd * xd) * (1.0 + xl * xl));
                sum += c * w;
                wsum += w;
            }
        }
    }
    mean *= 1.0 / 25.0;
    mean_sq *= 1.0 / 25.0;
    vec3 stddev = sqrt(max(vec3(0.0), mean_sq - mean * mean));
    // Tighter gamma (1.25 vs the 1.5σ Salvi/Karis default) — works because
    // the 5x5 window already gives a wider, more representative
    // distribution. Less false rejection ⇒ less edge flicker.
    const float gamma = 1.25;
    mn_out = mean - stddev * gamma;
    mx_out = mean + stddev * gamma;
    return sum / wsum;
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    vec2 uv = gl_FragCoord.xy * taa.viewport.zw;
    int  switches = int(taa.eye.w + 0.5);
    bool water_fresh = (switches & 1) != 0, nan_show = (switches & 2) != 0, jittered = (switches & 4) != 0;

    vec3 mn, mx, mn3, mx3;
    vec4 current = texelFetch(current_color, ip, 0);
    vec3 cur_raw = finite_clamp(current.rgb, 16.0);
    // Alpha = sky transmittance left by the FX pass (1 = untouched sky);
    // passed through unfiltered so compose can blend the sky under smoke.

    float z_buf = texelFetch(current_depth, ip, 0).r;
    float curr_d = dz_std(z_buf);
    bool center_sky = curr_d >= 0.9999999;
    // Zero geometry before interpolation, including post-processing at
    // display resolution. Alpha then carries coverage times transmission.
    float cur_a = center_sky && !non_finite(current.a) ? clamp(current.a, 0.0, 1.0) : 0.0;
    float a_mn = cur_a, a_mx = cur_a;
    if (center_sky) {
        // Only sky uses transmission. Keep silhouettes out of clean sky
        // before any spatial filtering, including fast pans and resets.
        ivec2 last = textureSize(current_depth, 0) - 1;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                ivec2 q = clamp(ip + ivec2(dx, dy), ivec2(0), last);
                if (dz_std(texelFetch(current_depth, q, 0).r) < 0.9999999) continue;
                float a = texelFetch(current_color, q, 0).a;
                a_mn = min(a_mn, a);
                a_mx = max(a_mx, a);
            }
        // (clean sky needs no history - unless the picture is jittered: then the sky's stars and
        //  clouds are in the colour at a different sub-pixel position every frame and must be
        //  resolved like any other pixel, or they hop)
        if (a_mn > 0.999 && !nan_show && !jittered) {
            outColor = vec4(cur_raw, cur_a);
            return;
        }
    }

    // Read motion early so spatial strength can be modulated by it.
    vec2 motion = texelFetch(motion_color, ip, 0).rg;
    // Sky has no fragment that writes motion (cleared to 0): reproject it
    // as a direction at infinity so FX over the sky (smoke, contrails)
    // doesn't smear while the camera turns.
    if (center_sky && taa.params.z > 0.5) {
        vec4 wf  = taa.inv_vp * vec4(uv * 2.0 - 1.0, dz_buf(1.0), 1.0);
        vec3 dir = wf.xyz / wf.w - taa.eye.xyz;
        vec4 pc  = taa.prev_vp * vec4(dir, 0.0);
        if (pc.w > 1e-6) motion = uv - (pc.xy / pc.w * 0.5 + 0.5);
    }
    if (non_finite(motion.x) || non_finite(motion.y)) {
        outColor = vec4(cur_raw, cur_a);
        return;
    }
    float motion_pix = length(motion * taa.viewport.xy);

    // Spatial à-trous adds a constant low-pass blur to the input. When
    // still, that blur is masked by TAA's super-sampling accumulation;
    // when moving, the spatial filter is the largest remaining blur
    // contributor. Fade it out for moving pixels — at 3.5+ px/frame
    // (a typical mouse turn) we drop spatial to ~25% of slider strength.
    // Same smoothstep is used for the alpha blend below — compute once.
    // Drop history FAST under motion: full history below 0.5 px/frame
    // (still -> denoise), none by 3.5 px/frame. Was 8.0, which kept
    // substantial history through any normal strafe/turn and smeared
    // moving features for ~10+ frames (the ghosting). Tighter = sharper
    // and ghost-free in motion at the cost of a little RT noise that the
    // eye doesn't track while the camera moves anyway.
    float motion_factor = 1.0 - history_motion_fade(motion_pix);
    float spatial_falloff = mix(1.0, 0.25, motion_factor);
    float strength = clamp(taa.params.w, 0.0, 1.0) * spatial_falloff;
    bool spatial = strength > 0.02;
    vec2 prev_uv = uv - motion;
    bool temporal = taa.params.z >= 0.5 && ((motion_factor < 1.0 && taa.params.x > 0.0) || nan_show)
                    && all(greaterThanEqual(prev_uv, vec2(0.0))) && all(lessThanEqual(prev_uv, vec2(1.0)));
    vec3 cur = cur_raw;
    if (spatial || temporal) {
        vec3 filtered = neighbourhood(ip, cur_raw, z_buf, spatial, temporal, mn, mx, mn3, mx3);
        if (spatial) cur = mix(cur_raw, filtered, strength);
    }
    if (!temporal) {
        outColor = vec4(cur, cur_a);
        return;
    }

    // (jittered: the history weighs up to 0.9, so a read between texels must not blur it - temporal_history.glsl)
    vec4 history = jittered ? history_catmull_rom(history_color, prev_uv, taa.viewport.xy)
                            : textureLod(history_color, prev_uv, 0.0);
    vec3 hist = history.rgb;
    // Match the neighbourhood input cap so a corrupt history value can
    // never re-poison the next frame (the filter already caps the
    // current frame; if hist is also bounded the loop is safe).
    hist = finite_clamp(hist, 16.0);
    vec3 hist_clamped = clamp(hist, mn, mx);

    // Velocity-adaptive history blend. Constant high-feedback (0.95)
    // is great when the camera is still — TAA reduces RT noise. But
    // during motion the history must be bilinearly reprojected, which
    // adds a sub-pixel blur every frame; with 95% feedback that blur
    // locks in for ~20 frames. The "blurry while moving, sharp when
    // still" complaint.
    //
    // Solution: drop alpha smoothly toward ZERO as motion grows.
    // < 0.5 px/frame keeps full feedback (still pixels denoise
    // normally); 3.5+ px/frame uses NO history so bilinear reprojection
    // can't blur the current frame. The cost is a tiny pop of RT noise
    // when you start moving — much less objectionable than smear.
    float base_alpha = clamp(taa.params.x, 0.0, 0.98);
    // ANTI-ALIASING (2026-12-19). The comment above is from the time the projection stood still: then
    // the history only smoothed ray-tracing noise and 0.3 was plenty. With the sub-pixel offset on
    // (there ARE per-pixel motion vectors, and they no longer carry the offset) every frame samples
    // each pixel at another position, and only a heavy history adds those up to an anti-aliased
    // edge: 0.9, but ONLY for a history that lies inside this frame's neighbourhood box - what is
    // inside the box cannot show as a ghost, it is a colour this frame has there. Outside the box
    // the weight is the plain one and every rejection below applies unchanged; the motion fade is
    // the same too (no history from 3.5 px a frame).
    // SEEN MOVING (2026-12-20, a strafe past the substation's lattice and wires): with the 5x5 box and
    // 0.9 at any speed under the fade, a thin dark bar kept a second copy of itself two pixels behind
    // (the bar's colour IS inside a 5x5 box that still holds the bar) and everything in slow motion
    // went soft. So the heavy weight is for the standing picture only: all of it under a quarter pixel
    // of motion a frame, none from 1.25 (history_in_box_weight), and the box it is tested against is
    // the least and the most of the 3x3 - a trail can be no longer than one pixel, where it is the
    // edge's own anti-aliasing. In motion the weight is the plain one, as it was before the offset.
    if (jittered) base_alpha = history_base_weight(base_alpha, history_in_box_weight(kInBoxHistory, motion_pix),
                                                   hist, clamp(hist, mn3, mx3), mn3, mx3);
    float alpha = mix(base_alpha, 0.0, motion_factor);
    // Stale-history rejection (colour disocclusion). The velocity-adaptive
    // alpha above only protects pixels that carry MOTION VECTORS; it is
    // blind to features that move WITHOUT them - the camera-attached
    // viewmodel (zero motion by design) and shadows / GI sweeping across
    // STATIC floor pixels (motion 0). Those blended the full 55% history
    // and smeared: "the gun ghosts when strafing", the moving-crate
    // shadow trails. Detect it from how far the reprojected history sat
    // OUTSIDE the current 5x5 neighbourhood box: heavy clamping means the
    // history is stale, so drop its weight. A static converged pixel sits
    // INSIDE the box (no clamping) and keeps full history -> still denoised
    // and stable. RT noise stays within the box too, so it isn't rejected.
    alpha *= history_confidence(hist, hist_clamped, mn, mx);

    // Depth disocclusion rejection (the real "gun ghosts on strafe" fix).
    // History is fetched at prev_uv. Sample the CURRENT depth THERE: if a
    // much nearer surface occupies that location now - e.g. the
    // camera-attached gun, which stays put on screen while the camera
    // strafes - then the history colour at prev_uv belongs to that
    // occluder, not to this pixel (background just revealed from behind
    // the gun's edge). Reject it, and the gun stops smearing onto the
    // revealed background. Same mechanism kills moving-shadow edge trails.
    // Uses only the current depth buffer (no prev-depth image needed): the
    // occluder is static-on-screen so it's still there this frame. A
    // relative gap is robust to the depth convention + normal camera
    // motion (same-surface reprojection gives ~0 gap -> untouched, so
    // static and smooth-tracked pixels are unaffected).
    float dgap = history_depth_gap(z_buf, textureLod(current_depth, prev_uv, 0.0).r);
    // Threshold high (0.55): only a LARGE relative depth gap counts as a
    // disocclusion. The gun(near)-vs-background(far) gap is ~0.95; fine
    // foreground detail (grass blade to blade) stays well under it, so it
    // keeps its temporal denoise and doesn't shimmer in motion.
    float reject_t = clamp(taa.params.y, 0.55, 0.91);   // depth_reject_threshold
    float disoccl  = smoothstep(reject_t, 0.92, dgap);
    alpha *= (1.0 - disoccl);
    // Water: the fresh-sample term (above, at the G-buffer bindings). Switch bit 1 of taa.eye.w clear: off (VIBE_NO_WATER_TAA).
    if (water_fresh) {
        float material = texelFetch(gbuf0, ip, 0).a;
        if (int(material * 255.0 + 0.5) == 8 && abs(texelFetch(gbuf1, ip, 0).b - 0.66) < 0.015) {
            vec4  wf = taa.inv_vp * vec4(uv * 2.0 - 1.0, z_buf, 1.0);
            float d  = length(wf.xyz / wf.w - taa.eye.xyz);
            float fresh = 1.0 / (1.0 + 0.001 * d * d);
            alpha *= 1.0 - 0.85 * fresh;
        }
    }

    vec3 blended = mix(cur, hist_clamped, alpha);

    // Sky transmittance follows the same temporal blend as the colour so
    // compose's sky reconstruction stays consistent at smoke edges.
    float hist_a = center_sky && !non_finite(history.a) ? history.a : cur_a;
    // Clamp history alpha to the current SKY neighbourhood. Geometry
    // pixels carry a different alpha, so a sky pixel just revealed behind
    // a moving silhouette used to inherit the object's alpha from
    // history -> compose added (almost) no sky there and a dark rim
    // trailed every object edge against the sky while moving.
    if (center_sky) hist_a = clamp(hist_a, a_mn, a_mx);
    // Last-line NaN/Inf guard: one bad sample (via the spatial filter or
    // the raw centre) would otherwise live forever in history + bloom.
    // (by its bits: isnan() may be folded away by a compiler that assumes finite maths - finite.glsl)
    blended = finite_clamp(blended, 64.0);
    // VIBE_NAN_SHOW (switch bit 2 of taa.eye.w): where this frame's lit picture is not a finite number, red.
    if (nan_show && non_finite(current.rgb)) blended = vec3(16.0, 0.0, 0.0);
    outColor = vec4(blended, mix(cur_a, hist_a, alpha));
}
