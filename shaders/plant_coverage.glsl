// Each word describes the lower-left corners of 32 bilinear footprints.
// A crown publishes its whole intersection with a tile in one atomic OR.
#ifdef __cplusplus
#pragma once
#include <algorithm>
#include <cstdint>
namespace vibe::treesun {
using uint = std::uint32_t;
using std::min;
using std::max;
#endif
const int STAMP_SIZE = 2048;
#ifdef __cplusplus
inline
#endif
int stamp_tile(int tx, int ty) {
    return ty * (STAMP_SIZE / 8) + tx;
}
#ifdef __cplusplus
inline
#endif
uint stamp_origin_bit(int x, int y) {
    return 1u << ((y & 3) * 8 + (x & 7));
}
#ifdef __cplusplus
inline
#endif
uint stamp_tile_mask(int tx, int ty, int left, int bottom, int right, int top) {
    // Inclusive bounds. Only called for tiles intersecting the rectangle.
    int x0 = max(left - tx * 8, 0), x1 = min(right - tx * 8, 7);
    int y0 = max(bottom - ty * 4, 0), y1 = min(top - ty * 4, 3);
    uint row = (255u << x0) & (255u >> (7 - x1));
    return (row * 0x01010101u) & (0xffffffffu << (y0 * 8)) & (0xffffffffu >> ((3 - y1) * 8));
}
#ifdef __cplusplus
}
#endif
