// A lookup by barycentrics, independent of the opacity hardware's storage
// order. Row y has 2*(n-y)-1 triangles. Exact diagonal ties use the lower
// triangle. Guard the outer edges where a component can equal one.
#ifdef __cplusplus
#pragma once
#include <algorithm>
#include <cstdint>
namespace vibe::forest_omm {
using uint = std::uint32_t;
using std::min;
using std::max;
inline
#endif
uint forest_surface_index(float u, float v, uint n) {
    float x = max(u,0.0f)*float(n), y = max(v,0.0f)*float(n);
    uint row = min(uint(y),n-1u), col = min(uint(x),n-1u-row);
    bool inverted = row+col+1u < n && x-float(col)+y-float(row) > 1.0f;
    return row*(2u*n-row) + 2u*col + (inverted ? 1u : 0u);
}
#ifdef __cplusplus
}
#endif
