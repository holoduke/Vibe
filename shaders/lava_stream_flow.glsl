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
                vec3 b = kBlockBound[k * kStreamBlocks + i / kStreamBlock];
                vec2 o = d - vec2(b.x, b.y);
                if (dot(o, o) > b.z * b.z) { i += kStreamBlock - 1; continue; }
            }
            vec4 a = kStreamPath[k * kStreamNodes + i], b = kStreamPath[k * kStreamNodes + i + 1];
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
