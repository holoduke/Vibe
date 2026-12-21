#ifndef VIBE_NEAR_GROUND_GLSL
#define VIBE_NEAR_GROUND_GLSL
// RGB8 UNORM, 12.12 fixed point in metres from -64. Keep in step with
// engine/near_ground.h. Row zero stores the origin and marker as raw bytes.
float near_ground_height(vec3 rgb) {
    return dot(rgb,vec3(255.*16.,255./16.,255./4096.))-64.;
}
#endif
