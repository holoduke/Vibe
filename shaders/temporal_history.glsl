// Both temporal passes compare the original history with the variance
// box. A quiet neighbourhood rejects an old highlight faster than a busy one.
float history_confidence(vec3 history, vec3 clipped, vec3 lo, vec3 hi) {
    float gap = length(history - clipped) / (length((hi - lo) * 0.5f) + 1e-3f);
    return 1.0f - 0.85f * smoothstep(0.5f, 2.0f, gap);
}

// Work in the buffer's precision. In reversed Z, 1 - (1 - z) used
// to quantize both sides of a distant silhouette.
float history_depth_gap(float a, float b) {
    float nearest = max(abs(a - DZ_CLEAR), abs(b - DZ_CLEAR));
    return abs(a - b) / max(nearest, 1e-5f);
}
