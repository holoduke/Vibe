// THE SMALL STONES' PICTURE (2026-12-28; tools/rocks/make_stones.py, loaded by vk_engine/nature/rock_scans.cpp as the layer after the
// scanned cliff walls'): sixteen photo-scanned stones, 4 x 4 - the eight shapes of engine/stone_carpet.h, then each once more in
// another stone's colour and grain. A stone's tile is it seen from above, all round down to near its underside (Lambert's equal-area
// projection of the direction from its middle): no seam, and one picture for all levels of its mesh.
//   p     the point in the stone's own space (its mesh's), tile its picture
//   c     the photograph's colour round its own mean (1 = the mean: the caller has the place's), n: the normal, in the stone's space
// Two reads. False (no pictures: VIBE_NO_ROCK_SCANS, no file): c 1, n outward.
#ifndef STONE_SCAN_GLSL
#define STONE_SCAN_GLSL
#include "rock_pictures.glsl"
bool stone_scan(vec3 p, float tile, out vec3 c, out vec3 n) {
    vec3 d = normalize(p);
    c = vec3(1.0); n = d;
    if (gfx.scan.y < 0.5) return false;
    float q = max(1.0 + d.y, 0.02);
    vec2  uv = clamp(0.5 + 0.5 * d.xz / sqrt(2.0 * q), vec2(0.004), vec2(0.996));
    vec2  at = (uv + vec2(mod(tile, 4.0), floor(tile * 0.25 + 0.01))) * 0.25;
    c = texture(u_scan_col[rp_stones()], at).rgb / 0.22;
    vec2  e = texture(u_scan_nrm[rp_stones()], at).rg * 2.0 - 1.0;
    // the frame round d that turns nowhere but straight below (make_stones.py frame)
    float a = 1.0 / q, b = -d.x * d.z * a;
    n = normalize(vec3(1.0 - d.x * d.x * a, -d.x, b) * e.x + vec3(b, -d.z, 1.0 - d.z * d.z * a) * e.y + d * sqrt(max(1.0 - dot(e, e), 0.01)));
    return true;
}
#endif
