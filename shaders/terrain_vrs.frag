#version 460
#extension GL_GOOGLE_include_directive : require
#include "depth_conv.glsl"

// The ground's shading rate, worked out after the native hit pass in frame.cpp.
// One texel of the rate image per tile of pixels (8 x 8 or 16 x 16, the
// device's choice), written every frame.
//
// A tile is shaded once per 2 x 2 pixels where ALL the ground in it is near the camera, and at
// full rate everywhere else:
//   - Far ground and every outline (a ridge against the sky, a bump in front of the valley
//     behind it) keep every pixel: that is where a coarse rate shows as steps, and a far pixel
//     is cheap anyway (no close relief, few shadow steps).
//   - Near ground is where the cost is (relief, stones, shadow detail: about three times a far
//     pixel's) and where a surface feature covers many pixels.
// The distance "near" ends at grows with the camera's speed (pc.color.z): ground that crosses
// the screen quickly is not seen sharply.
//
// Read native hits directly. Patch terrain does not need a march prepass
// just for shading rate. Sky, water and occluders keep the whole tile fine.

layout(location = 0) out uint outRate;

#include "scene_ubo.glsl"

layout(push_constant) uniform PC {
    mat4 mvp;
    mat4 model;
    mat4 prev_mvp;
    vec4 color;        // x, y: a rate texel's size in pixels; z: "near" ends here (m)
    vec4 emissive;
    vec4 tex_params;
    vec4 grass_params;
} pc;

layout(set = 0, binding = 64, rgba32f) uniform readonly image2D u_hits;
void main() {
    vec2 stepPx = pc.color.xy * scene.viewport.xy / pc.emissive.xy;
    vec2 start = floor(gl_FragCoord.xy) * stepPx;
    ivec2 a = max(ivec2(floor(start)) - 1, ivec2(0));
    ivec2 b = min(ivec2(ceil(start + stepPx)), ivec2(scene.viewport.xy) - 1);
    if (any(greaterThan(a, b))) { outRate = 0u; return; }
    float tmin = 1e9, tmax = 0.0;
    for (int y = a.y; y <= b.y; ++y)
        for (int x = a.x; x <= b.x; ++x) {
            vec2 hit = imageLoad(u_hits, ivec2(x, y)).xy;
            if (hit.y < 2.5 || !(hit.x > 0.0 && hit.x < pc.color.z)) {
                outRate = 0u;
                return;
            }
            tmin = min(tmin, hit.x);
            tmax = max(tmax, hit.x);
            if (tmax >= tmin * 1.35 + 0.4) { outRate = 0u; return; }
        }
    // 2 x 2 (VkFragmentShadingRate texel: log2 width << 2 | log2 height) where everything in the
    // tile is near and of one piece - the far end no more than a third beyond the near end.
    outRate = 5u;
}
