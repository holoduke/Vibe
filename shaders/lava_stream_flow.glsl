// Where the flank streams run (lava_streams.glsl: the traced paths): the nearest one to a point, metres from the vent.
// The CPU (terrain, rocks, plants, lights) and the shaders read the same functions.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::volcano::streams {
using namespace glm;
#define STREAM_FN inline
#else
#define STREAM_FN
#endif
#include "lava_streams.glsl"
// Where the two long tables lie for the shaders: beside the relief in the volcano's picture (binding 81: columns 2049 - 2304 below the survey are
// free), one float per texel, lowest byte in r; volcano.cpp field_for_upload writes them. As constants they were copied into every pixel's own
// memory at each use, up to 511 KB (2026-12-26: the device was lost).
const int kStreamTexX = 2049, kStreamTexZ = 2305, kStreamTexWide = 256;
const int kStreamPathTexel = 3 * kStreams * kStreamBlocks, kStreamTexels = kStreamPathTexel + 4 * kStreams * kStreamNodes;
#ifdef __cplusplus
inline vec3 streamBlock(int i) { return kBlockBound[i]; }
inline vec4 streamNode(int i) { return kStreamPath[i]; }
#else
float streamTexel(int t) {
    uvec4 b = uvec4(texelFetch(u_bruna, ivec2(kStreamTexX + t % kStreamTexWide, kStreamTexZ + t / kStreamTexWide), 0) * 255. + .5);
    return uintBitsToFloat(b.r | (b.g << 8) | (b.b << 16) | (b.a << 24));
}
vec3 streamBlock(int i) { int t = 3 * i; return vec3(streamTexel(t), streamTexel(t + 1), streamTexel(t + 2)); }
vec4 streamNode(int i) { int t = kStreamPathTexel + 4 * i; return vec4(streamTexel(t), streamTexel(t + 1), streamTexel(t + 2), streamTexel(t + 3)); }
#endif
struct LavaStream {
    float edge;      // m to the liquid's edge, negative on it; 1000: none near
    float along;     // m down the stream
    float side;      // m from the middle, signed
    float level;     // the liquid's height (m)
    float width;     // half the width here (m)
    float fall;      // how far it drops a metre
    vec2 dir;        // downstream
    int seg;         // the piece of the path it was read from (its first node)
};
STREAM_FN LavaStream lavaStream(vec2 d) {
    LavaStream r = LavaStream(1000.f, 0.f, 0.f, 0.f, 0.f, 0.f, vec2(1.f, 0.f), 0);
    for (int k = 0; k < kStreams; ++k) {
        vec2 c = d - vec2(kStreamBound[k].x, kStreamBound[k].y);
        if (dot(c, c) > kStreamBound[k].z * kStreamBound[k].z) continue;
        for (int i = 0; i + 1 < kStreamNodes; ++i) {
            if (i % kStreamBlock == 0) {          // (a stretch none of which is near is passed over whole)
                vec3 b = streamBlock(k * kStreamBlocks + i / kStreamBlock);
                vec2 o = d - vec2(b.x, b.y);
                if (dot(o, o) > b.z * b.z) { i += kStreamBlock - 1; continue; }
            }
            vec4 a = streamNode(k * kStreamNodes + i), b = streamNode(k * kStreamNodes + i + 1);
            if (a.w + b.w <= 0.f) continue;
            vec2 o = d - vec2(a.x, a.y), v = vec2(b.x, b.y) - vec2(a.x, a.y);
            float len = max(length(v), .01f);
            float u = clamp(dot(o, v) / (len * len), 0.f, 1.f);
            // (full width soon after it comes out: a mouth, not a point)
            float w = mix(a.w, b.w, u);
            if (a.w <= 0.f) w = b.w * smoothstep(0.f, .45f, u);
            if (b.w <= 0.f) w = a.w * smoothstep(0.f, .45f, 1.f - u);
            float e = length(o - u * v) - w;
            if (e >= r.edge) continue;
            vec2 t = v / len;
            r = LavaStream(e, (float(i) + u) * kStreamStep, o.y * t.x - o.x * t.y, mix(a.z, b.z, u), max(w, .5f), (a.z - b.z) / len, t, k * kStreamNodes + i);
        }
    }
    return r;
}
#undef STREAM_FN
#ifdef __cplusplus
} // namespace vibe::volcano::streams
#endif
