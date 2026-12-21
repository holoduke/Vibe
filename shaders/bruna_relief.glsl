// The patch vertices, view rays, wheels and the ground under objects all
// sample the same quarter-metre relief. Coordinates are in the home chart.
#ifdef __cplusplus
#pragma once
#include <glm/glm.hpp>
namespace vibe::volcano::relief {
using glm::vec2;
using glm::dot;
using glm::fract;
using glm::smoothstep;
#define BRUNA_FN inline
#else
#define BRUNA_FN
#endif

const int brunaSurveySide = 2305;
const int brunaFineX = 2048;
const int brunaFineZ = 512;
const int brunaRows = brunaSurveySide + brunaFineZ + 1;
const float brunaStep = 0.25f;
const float brunaRange = 0.92f;

BRUNA_FN float brunaGain(vec2 relative, float height, float road) {
    // The survey distance includes the parking apron and fuel stop. Keep
    // their surfaces and the channel of molten lava exactly as surveyed.
    vec2 vent = relative + vec2(56.f,28.f);
    return smoothstep(7.f,15.f,road) * smoothstep(64.f,108.f,height)
         * smoothstep(104.f*104.f,126.f*126.f,dot(vent,vent))
         * (1.f-smoothstep(1017.f,1020.f,height));
}
BRUNA_FN vec2 brunaFineXY(vec2 relative, float height) {
    // Turn the lattice off the survey axes and bend it along the contours.
    vec2 metres = vec2(.8f*relative.x+.6f*relative.y, .8f*relative.y-.6f*relative.x)
                + vec2(.11f,-.19f)*height;
    vec2 size = vec2(brunaFineX,brunaFineZ);
    return fract(metres/(size*brunaStep))*size;
}

#undef BRUNA_FN
#ifdef __cplusplus
} // namespace vibe::volcano::relief
#endif
