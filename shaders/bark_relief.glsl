#ifndef VIBE_BARK_RELIEF_GLSL
#define VIBE_BARK_RELIEF_GLSL
// BARK WITH FURROWS (2027-01-02). A trunk, limb or root near the eye is a smooth tube with a photograph on it. Here a pixel's line of sight goes on
// INTO the wood, down to where the bark scan's height says its surface is (bark_look_in), and the pixel takes its picture and its normal there:
// plates stand before furrows, and slide over them as one walks past.
//
// The tube is ROUND, and so is the way of the sight: toward the outline it dips under the surface and comes out again behind. Where it meets no
// bark on that way the pixel is open - the trees' depth pass (veg_depth.frag) leaves it out, and the trunk has the rough outline of its plates.
// The colour pass draws where the depth is EQUAL, so it follows by itself.
//
// (Tried first: moving the pixels in screen space as the masonry and the scanned rocks are. A picture as fine as bark's, moved a pixel here and
//  two there, came out as a comb of lines, and where the wood turns its side to the eye one pixel was smeared over ten.)
// Shared with C++ (tests/test_bark_relief.cpp): the way of the sight, without the pictures.
const float kBarkReliefFar  = 22.0;      // metres: no furrows beyond
const float kBarkOutlineFar = 12.0;      // metres: a smooth outline beyond (a plate is under a pixel high)

// How deep bark is cut, by the girth of what it grows on (metres round it: one repeat of the scan): a finger's width on an old trunk, next to
// nothing on a twig.
float bark_depth(float girth) { return min(0.016f * girth, 0.030f); }

// How far under a round surface the sight is after `s` metres. nv: the cosine between the surface's normal and the way back to the eye;
// bend: the square of the part of the sight that goes across the limb, over the limb's radius (0: a flat face).
float bark_under(float s, float nv, float bend) { return s * (nv - 0.5f * bend * s); }

// How long the sight can go: until it is `cut` deep, or - negative - until it comes out again without having been that deep.
float bark_way(float cut, float nv, float bend) {
    float d = nv * nv - 2.0f * bend * cut;
    return d >= 0.0f ? 2.0f * cut / max(nv + sqrt(d), 1e-4f) : -2.0f * nv / max(bend, 1e-6f);
}

#if !defined(__cplusplus) && defined(NM_HEIGHT_GLSL)
// (nm_height.glsl before this. The 5th and the 90th percentile of the scan's height: 0 the bottom of a furrow, 1 a plate)
float bark_scan_h(vec2 uv, vec2 gx, vec2 gy) { return clamp((nm_ground_h_grad(16, uv, gx, gy) - 0.263) / 0.372, 0.0, 1.0); }

// Moves uv to where the line of sight meets the bark; h: the height there. gx, gy: the picture's own steps a pixel; px, py: the same in metres along
// the wood; V: toward the eye; round_k: 1 on a tube, 0 on a flat face. False: the sight meets no bark and goes on past the limb.
// (gx, gy come back finer toward the outline: what one sees there is the sides of the plates, not the wood edge-on)
bool bark_look_in(inout vec2 uv, inout vec2 gx, inout vec2 gy, vec3 px, vec3 py, vec3 n, vec3 V, float dist, float most, float round_k, out float h) {
    h = 1.0;
    float det = gx.x * gy.y - gx.y * gy.x;
    if (abs(det) < 1e-14) return true;
    vec3  T = (px * gy.y - py * gx.y) / det, B = (py * gx.x - px * gy.x) / det;      // metres for one repeat of the picture: round the limb, and along it
    float t2 = max(dot(T, T), 1e-9), b2 = max(dot(B, B), 1e-9);
    float girth = sqrt(t2), nv = clamp(dot(V, n), 0.0, 1.0), slant = sqrt(1.0 - nv * nv);
    float pixel = max(min(length(px), length(py)), 1e-6);
    float cut = min(bark_depth(girth), most) * smoothstep(0.35, 0.8, dist) * (1.0 - smoothstep(0.65 * kBarkReliefFar, kBarkReliefFar, dist));
    cut *= smoothstep(0.5, 1.2, cut * slant / pixel);              // (what would move the picture by less than a pixel is left)
    vec2  hx = gx * 1.5, hy = gy * 1.5;                            // (the height a little coarser than the picture)
    if (cut * slant < 0.3 * pixel) { h = bark_scan_h(uv, hx, hy); return true; }
    float va = dot(V, B), across = clamp(1.0 - va * va / b2, 0.0, 1.0);
    float bend = round_k * across * 6.2831853 / girth;
    if (round_k <= 0.0) nv = max(nv, 0.25);
    float finer = mix(1.0, min(max(nv, 0.05) / 0.35, 1.0), round_k * smoothstep(0.5, 1.5, cut / pixel));
    gx.x *= finer; gy.x *= finer; hx.x *= finer; hy.x *= finer;
    h = bark_scan_h(uv, hx, hy);
    float way = bark_way(cut, nv, bend), s = abs(way);
    vec3  go = n * dot(V, n) - V;                                   // along the wood, for a metre of sight
    vec2  go_uv = vec2(dot(go, T) / t2, dot(go, B) / b2);
    int   steps = clamp(int(s * slant / pixel * 0.6) + 2, 3, 14);
    float was = 1.0 - h, before = 0.0;                             // (was: how far above the bark the sight was a step ago)
    if (was <= 0.0) return true;
    for (int i = 1; i <= steps; ++i) {
        float at = s * float(i) / float(steps), h1 = bark_scan_h(uv + go_uv * at, hx, hy);
        float above = 1.0 - bark_under(at, nv, bend) / cut - h1;
        if (above <= 0.0 || (i == steps && way > 0.0)) {
            at = mix(before, at, above < 0.0 ? was / max(was - above, 1e-4) : 1.0);
            uv += go_uv * at;
            h = clamp(1.0 - bark_under(at, nv, bend) / cut, 0.0, 1.0);
            return true;
        }
        was = above; before = at;
    }
    return false;
}
#endif

#endif
