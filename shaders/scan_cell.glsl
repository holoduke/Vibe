#ifndef VIBE_SCAN_CELL_GLSL
#define VIBE_SCAN_CELL_GLSL
#ifdef __cplusplus
#include <glm/glm.hpp>
namespace vibe::rock_lod {
using glm::vec2;
using glm::abs;
using glm::fract;
using glm::max;
inline
#endif
// Layout noise displaces a cell by at most 0.15 per axis. In its interior
// neither the cell nor any blend weight can change. Leave rounding headroom.
bool scanNeedsWarp(vec2 cell, bool seams) {
    vec2 d = abs(fract(cell) - 0.5f);
    return max(d.x, d.y) >= (seams ? 0.259f : 0.349f);
}
#ifdef __cplusplus
}
#endif
#endif
