// HDR10 transfer used by compose and its renderer tests. The peak ratio
// can be reduced per pixel for the sky, independently of paper white.
vec3 hdr_display_nits(vec3 mapped, float paper, float peakRatio) {
    float Y = dot(mapped, vec3(0.2126f, 0.7152f, 0.0722f));
    float y = clamp(Y, 0.0f, 1.0f);
    float y4 = y * y; y4 *= y4;
    float Yh = y / max(1.0f - (1.0f - 1.0f / peakRatio) * y4, 1.0f / peakRatio);
    vec3 lin = mapped * (Yh / max(Y, 1e-5f));
    const mat3 to2020 = mat3(0.6274f, 0.0691f, 0.0164f,
                             0.3293f, 0.9195f, 0.0880f,
                             0.0433f, 0.0114f, 0.8956f);
    return max(to2020 * lin, vec3(0.0f)) * paper;
}

// ST 2084 before dithering and quantization.
vec3 hdr_encode_pq(vec3 nits) {
    vec3 Lp = pow(clamp(nits / 10000.0f, 0.0f, 1.0f), vec3(0.1593017578125f));
    return pow((0.8359375f + 18.8515625f * Lp) / (1.0f + 18.6875f * Lp),
               vec3(78.84375f));
}
