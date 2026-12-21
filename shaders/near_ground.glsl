#ifndef VIBE_NEAR_GROUND_GLSL
#define VIBE_NEAR_GROUND_GLSL
// RGB8 UNORM, 12.12 fixed point in metres from -64. Keep in step with
// engine/near_ground.h. Row zero stores the origin and marker as raw bytes.
float near_ground_height(vec3 rgb) {
    return dot(rgb,vec3(255.*16.,255./16.,255./4096.))-64.;
}
bool g_nf_lawns = false;
bool near_ground_marker(vec4 marker) {
    bool ok = all(lessThan(abs(marker.rgb * 255.0 - vec3(77,123,201)), vec3(0.5)));
    g_nf_lawns = ok && marker.a > 0.5;
    return ok;
}
// Read the actual byte. Linear filtering between a cut and wild grass
// would tag a thin strip of every paved edge as a lawn.
bool near_planted(float alpha) { return abs(alpha * 255.0 - 221.0) < 0.5; }
bool near_lawn(sampler2D ground, vec2 cell) {
    if (!g_nf_lawns) return false;
    return near_planted(texelFetch(ground, ivec2(floor(cell + 0.5)), 0).a);
}
#endif
