// Both temporal passes compare the original history with the variance
// box. A quiet neighbourhood rejects an old highlight faster than a busy one.
float history_confidence(vec3 history, vec3 clipped, vec3 lo, vec3 hi) {
    float gap = length(history - clipped) / (length((hi - lo) * 0.5f) + 1e-3f);
    return 1.0f - 0.85f * smoothstep(0.5f, 2.0f, gap);
}

// The built-in TAA's weight of a history that lies INSIDE the box (tested as it stands here:
// tests/test_render_streaming.cpp compiles this file). Inside the box
// the history cannot differ visibly from what this frame shows around the pixel, so it may weigh
// `in_box` (0.9): that is what lets the sixteen sub-pixel positions add up to an anti-aliased edge.
// Half a box diagonal outside it is back at the plain weight `base`, and history_confidence takes it
// down from there. in_box = 0: the rule is off.
float history_base_weight(float base, float in_box, vec3 history, vec3 clipped, vec3 lo, vec3 hi) {
    float gap = length(history - clipped) / (length((hi - lo) * 0.5f) + 1e-3f);
    return mix(max(in_box, base), base, smoothstep(0.0f, 0.5f, gap));
}

// ... and only while the picture all but stands (seen moving, 2026-12-20: at 0.9 a slow strafe went soft
// and thin bars kept a copy of themselves behind them): all of `in_box` under a quarter pixel of motion
// a frame, none of it from 1.25 pixels - from there the weight is the plain one.
float history_in_box_weight(float in_box, float motion_px) {
    return in_box * (1.0f - smoothstep(0.25f, 1.25f, motion_px));
}

// The motion fade both weights go through in taa.frag: all of the history under half a pixel of
// motion a frame, none from 3.5 pixels.
float history_motion_fade(float motion_px) { return 1.0f - smoothstep(0.5f, 3.5f, motion_px); }

// The four weights of a Catmull-Rom read at the fraction f between two texels (taa.frag
// history_catmull_rom). They add up to 1; at f = 0 they are (0, 1, 0, 0): a history read at a texel
// centre - every pixel of a still picture - is that texel exactly.
vec4 history_cubic_weights(float f) {
    return vec4(f * (-0.5f + f * (1.0f - 0.5f * f)),
                1.0f + f * f * (-2.5f + 1.5f * f),
                f * (0.5f + f * (2.0f - 1.5f * f)),
                f * f * (-0.5f + 0.5f * f));
}

// Work in the buffer's precision. In reversed Z, 1 - (1 - z) used
// to quantize both sides of a distant silhouette.
float history_depth_gap(float a, float b) {
    float nearest = max(abs(a - DZ_CLEAR), abs(b - DZ_CLEAR));
    return abs(a - b) / max(nearest, 1e-5f);
}
