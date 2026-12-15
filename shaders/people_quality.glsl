#ifndef VIBE_PEOPLE_QUALITY
#define VIBE_PEOPLE_QUALITY
// Shared by the visibility pass, inline shading and the renderer tests.
// The outer red channel sets the last angle that can receive direct light.
bool people_wrap_lit(int material, float cosine) {
    return material == 10 ? cosine > -0.26f :
           (material == 4 || material == 9) && cosine > -0.20f;
}

// Projected radius in pixels of the 9 cm region around a surface.
int people_ao_count(float radius) {
    return radius <= 2.f ? 0 : radius < 5.f ? 6 : radius < 10.f ? 9 : 12;
}
// Follow both the footprint and the distance fade back to the six-step pass.
int people_contact_count(float detail) {
    return detail > .75f ? 10 : detail > .25f ? 8 : 6;
}

int people_filter_count(float radius, int cap) {
    return min(cap, int(ceil(radius)));
}

// Limit normal variance so a sharp crease cannot turn the surface matte.
float people_skin_variance(float cosine) {
    float x = 1.f - cosine;
    return x > 0.f && x < .1f ? x * (1.f - 10.f*x) : 0.f;
}

// The foot skeleton runs above the sole. Fade lifted shoes and reject
// receivers above the foot. The calling shader supplies smoothstep in GLSL.
float people_sole_weight(float gap, float lateral, float radius) {
    float width = radius * 2.4f + 0.035f + 0.25f * max(gap, 0.f);
    return smoothstep(-0.025f, 0.01f, gap) * (1.f - smoothstep(0.08f,0.22f,gap)) *
           (1.f - smoothstep(radius, width, lateral));
}

// A capsule's apparent disc cannot touch the lamp when its centre is
// outside the cone by more than its radius. Keep a margin at tangency.
bool people_miss_cone(float length2, float along, float radius, float sine, float cosine) {
    float limit = radius + along * sine + 0.0001f;
    return (length2 - along * along) * cosine * cosine > limit * limit;
}
#endif
