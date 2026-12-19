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
float forest_shelter(uvec4 cover, vec3 delta, float d, float radius) {
    if (d <= radius + 32.f || abs(delta.y) >= d * .30f) return 0.f;
    float a = forest_sector(delta.x,delta.z);
    uint i = uint(a);
    float shade = mix(forest_bin(cover,i),forest_bin(cover,i+1u),fract(a));
    float level = 1.f - smoothstep(.12f,.30f,abs(delta.y)/d);
    return shade * level;
}

#ifdef __cplusplus
inline
#endif
float forest_lod_scale(float shelter, float gap) {
    return 1.f - .39f * shelter * smoothstep(56.f,142.f,gap);
}

// The disc used for the triangle budget includes the bare lower trunk
// and the sky either side of it. Discount that area on small projections.
// Use the stronger discount in shelter, never multiply them together.
#ifdef __cplusplus
inline
#endif
float forest_mesh_detail(float detail, float shelter, float gap, float px) {
    float projected = .32f * (1.f - smoothstep(30.f,85.f,px)) * smoothstep(48.f,112.f,gap);
    float hidden = .42f * shelter * smoothstep(32.f,94.f,gap);
    return max(.03f, detail * (1.f - max(projected,hidden)));
}
