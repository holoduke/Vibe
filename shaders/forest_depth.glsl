// Shared by the CPU diagnostics and veg_cull.comp. Map the four sides of
// a diamond to 16 world directions without atan or a seam at north.
#ifdef __cplusplus
inline
#endif
float forest_sector(float x, float z) {
    float t = abs(z) / max(abs(x) + abs(z), .001f);
    if (x < 0.f) t = 2.f - t;
    if (z < 0.f) t = 4.f - t;
    return 4.f * t;
}

#ifdef __cplusplus
inline
#endif
float forest_bin(uvec4 cover, uint i) {
    return float((cover[(i >> 2u) & 3u] >> ((i & 3u) * 8u)) & 255u) / 255.f;
}

// Keep the first rows, steep views and silhouettes above the canopy.
// Only change mesh cost and the handover to the same tree's baked image.
#ifdef __cplusplus
inline
#endif
float forest_lod_scale(uvec4 cover, vec3 delta, float d, float radius) {
    if (d <= radius + 56.f || abs(delta.y) >= d * .30f) return 1.f;
    float a = forest_sector(delta.x,delta.z);
    uint i = uint(a);
    float shade = mix(forest_bin(cover,i),forest_bin(cover,i+1u),fract(a));
    float behind = smoothstep(56.f,142.f,d-radius);
    float level = 1.f - smoothstep(.12f,.30f,abs(delta.y)/d);
    return 1.f - .39f * shade * behind * level;
}
