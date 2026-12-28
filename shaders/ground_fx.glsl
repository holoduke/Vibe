// ground_fx.glsl - the block of the ground's object effects (vk_engine/ground_fx.cpp; state
// vk_engine/state/ground_fx.h GroundFxGpu - keep the two layouts the same):
//   * the paste of meshes into the ground at their contact line (ground_paste.glsl, cube.frag),
//   * the colour of placed objects on the far ground ("large scale detail": a top-down capture
//     round the camera, ground_lsd.glsl, the terrain pass).
// The scene set has it at binding 60.
#ifndef GROUND_FX_GLSL
#define GROUND_FX_GLSL
layout(std430, set = 0, binding = 60) readonly buffer GroundFxB {
    vec4 paste;      // x 1 = on, y the baked ground's level-0 distance t0 (0 = not readable), z its first level in use, w the zone's near height (m)
    vec4 lsd;        // x 1 = on, y z the capture window's corner (world x, z), w its size (m)
    vec4 lsd_fade;   // x fade in from (m), y full by (m), z 1 = VIBE_TEST_DEBRIS (the debris magenta: scatter.frag), w 1 = VIBE_TEST_LSD
    vec4 rock;       // the rock kit's bake (rock_breaker.glsl): x pieces with a bake, y switches, z the breaker's first layer, w the layers' size
    vec4 scan;       // the scanned cliff walls (rock_breaker.glsl rk_scan): x first piece, y how many (0: none), z how many with a picture of their own, w its size
} gfx;

#endif
