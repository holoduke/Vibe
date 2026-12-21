// Project the shift alone. Adding millimetres to world coordinates before
// projection loses subpixel detail, especially on the outlying islands.
vec2 glass_shift_uv(vec2 uv, vec2 texel, vec4 delta, float inv_w) {
    float w = 1.0f / inv_w + delta.w;
    if (w <= 1e-4f) return uv;
    vec2 shift = (0.5f * vec2(delta) - (uv - 0.5f) * delta.w) / w;
    // Ease back to the original ray at the viewport edge. Clamping a bent
    // ray to the last texel stretches one row or column across the glass.
    vec2 margin = min(uv, 1.0f - uv) - 0.5f * texel;
    vec2 room = margin / (2.0f * abs(shift) + texel);
    return uv + shift * clamp(min(room.x, room.y), 0.0f, 1.0f);
}

// Depth is affine in screen space. Evaluate the pane at the four texel
// centres in textureGather order, relative to the original fragment.
vec4 glass_tap_depths(float z, vec2 slope, vec2 offset) {
    float z00 = z + dot(floor(offset), slope);
    return z00 + vec4(slope.y, slope.x + slope.y, slope.x, 0.0f);
}
