// Water above the sea: courses with their own surface height (water_course.h; GPU twin
// shaders/water_course.glsl - keep the two in step).
#include "engine/water_course.h"
#include "engine/resource.h"
#include "engine/globe.h"
#include "engine/log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <mutex>

namespace vibe {
float world_river_distance(float x, float z);       // (engine/terrain.h - not included: it pulls in Vulkan, and the unit tests link this file alone)
}

namespace vibe::wc {

namespace {
thread_local bool t_building = false;       // (laying out the stream reads the ground formula, which carves the stream)

inline float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

// 1D value noise from an integer hash (water_course.glsl wc_n1: the same bits).
float n1(float x) {
    const float fl = std::floor(x), f = x - fl;
    auto h = [](int32_t i) { uint32_t v = uint32_t(i) * 0x9E3779B1u; v ^= v >> 15; v *= 0x85EBCA6Bu; v ^= v >> 13; return float(v >> 8) * (1.0f / 16777216.0f); };
    const int32_t i = int32_t(fl);
    const float u = f * f * (3.0f - 2.0f * f);
    return h(i) + (h(i + 1) - h(i)) * u;
}
// The hash at a whole number (wc_h1).
static float h1(int i) { return n1(float(i)); }
// The same over a plane (wc_n2).
static float n2(float x, float y) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int i = int(fx) + 4099 * int(fy);
    const float u = sstep(0.0f, 1.0f, x - fx), v = sstep(0.0f, 1.0f, y - fy);
    return glm::mix(glm::mix(h1(i), h1(i + 1), u), glm::mix(h1(i + 4099), h1(i + 4100), u), v);
}

// The course holding point k (water_course.glsl wc_stream_at keeps the same ranges: scene.stream_crange).
Run run_of(const Course& c, int k) {
    for (const Run& r : c.runs)
        if (k >= r.first && k <= r.last) return r;
    Run r;
    r.first = 0; r.last = (std::max)(int(c.pts.size()) - 1, 0);
    r.box0 = 0; r.nbox = int(c.box.size());
    r.depth0 = c.depth0; r.depth1 = c.depth1;
    return r;
}
bool joined(const Course& c, int k) {
    if (k < 0 || size_t(k) + 1 >= c.pts.size()) return false;
    return k + 1 <= run_of(c, k).last;
}

// The surface along segment k (0..1) of its length L, `lat` metres across from its centre
// line, and its fall per metre there. A STEP (the point at the segment's end has w < 0): level
// above it - the pool -, the drop over fl metres at the lower end, the lip not straight: it lies
// up to 0.9 m further up or down from place to place across the stream (n1 of `lat`). Else a
// run: the surface falls evenly.
// How far along a step's segment k the point wp is, measured to the plane through its foot joint along the
// joint's bisector (water_course.glsl wc_fall_x, keep in step: a point beside the pool on a bend's outer side
// projected onto the face's segment ahead of its lip, and the seam's blend raised the pool into peaks).
glm::vec2 shape_of(const Run& R, float seg, float hw, float over) {      // (water_course.glsl wc_shape, keep in step)
    if (R.shape.x <= 0.0f) return glm::vec2(0.0f);
    const float x = hw / glm::mix(R.shape.x, R.shape.y, std::clamp((seg - float(R.first)) / float((std::max)(R.last - R.first, 1)), 0.0f, 1.0f));
    return glm::vec2(1.0f - sstep(R.shape.z, 1.5f * R.shape.z, x), sstep(R.shape.w, 1.16f * R.shape.w, x) * sstep(1.2f, 3.4f, over));      // (not in the last metres of fall to the sea, where it widens into its mouth)
}
bool narrow_near(const Course& c, glm::vec2 wp, float r) {
    for (const Run& R : c.runs)
        if (R.shape.x > 0.0f && wp.x > R.bb.x - r && wp.y > R.bb.y - r && wp.x < R.bb.z + r && wp.y < R.bb.w + r)
            for (int k = R.first; k <= R.last; ++k)
                if (glm::distance(glm::vec2(c.pts[size_t(k)]), wp) < r && shape_of(R, float(k), std::abs(c.pts[size_t(k)].w), 1e3f).x > 0.5f) return true;
    return false;
}
float fall_x(const Course& c, const Run& R, int k, glm::vec2 wp, float u, float L) {
    if (k + 2 > R.last) return u * L;
    const glm::vec2 P1(c.pts[size_t(k) + 1].x, c.pts[size_t(k) + 1].y);
    const glm::vec2 da = glm::normalize(P1 - glm::vec2(c.pts[size_t(k)].x, c.pts[size_t(k)].y) + glm::vec2(1e-6f, 0.0f));
    const glm::vec2 db = glm::normalize(glm::vec2(c.pts[size_t(k) + 2].x, c.pts[size_t(k) + 2].y) - P1 + glm::vec2(1e-6f, 0.0f));
    const glm::vec2 bis = glm::normalize(da + db + glm::vec2(1e-5f, 0.0f));
    return std::clamp(L + glm::dot(wp - P1, bis) / (std::max)(glm::dot(bis, da), 0.5f), 0.0f, L);
}

// A FALL'S LIP across the width (water_course.glsl wc_fall_lip, keep in step): where the face begins (a, m along the segment)
// and how long it is (fl). j: the segment counted from its own course's first point.
// A RIVER'S (hw over 7 m, 2026-12-24 second round; the owner: "the banks, the water, the looks"): fifty metres of water do not
// go over one even weir. The lip runs slantwise across the river and wanders by several metres, set back in the middle; parts
// of it plunge, others run down a chute several metres long; and bedrock stands in it (river_rock).
static void fall_lip(int j, float lat, float hw, float drop, float L, float& a, float& fl) {
    const float x = std::clamp(lat / (std::max)(hw, 0.5f), -1.0f, 1.0f), kj = float(j);
    if (hw > 7.0f) {
        const float chute = sstep(0.46f, 0.70f, n1(lat * 0.13f + kj * 9.1f));
        fl = glm::mix(std::clamp(0.30f * drop, 0.6f, 1.2f) * glm::mix(0.75f, 1.3f, n1(lat * 0.9f + kj * 5.3f)), (std::min)(0.34f * L, 1.0f + 2.2f * drop), chute);
        const float diag = 2.0f * n1(kj * 3.77f + 0.5f) - 1.0f;
        a = L * (0.46f + 0.20f * diag * x - 0.10f * (1.0f - x * x) + 0.26f * (n1(lat * 0.15f + kj * 3.17f) - 0.5f)) + 2.2f * (n1(lat * 0.55f + kj * 7.1f) - 0.5f);
        a = std::clamp(a, 0.5f, (std::max)(L - fl - 1.0f, 0.5f));
        return;
    }
    fl = (std::min)(drop > 1.2f ? std::clamp(0.35f * drop, 0.6f, 1.3f) : std::clamp(drop * 0.5f, 0.4f, 2.0f), 0.6f * L);
    fl *= glm::mix(0.75f, 1.3f, n1(lat * 1.4f + kj * 5.3f));
    fl = (std::min)(fl, 0.6f * L);
    const float shift = 1.3f * (n1(lat * 0.6f + kj * 3.17f) - 0.5f) * 2.0f + 0.45f * (n1(lat * 1.9f + kj * 7.1f) - 0.5f) * 2.0f;
    const float hs = (std::min)(0.25f * L, 0.5f + 0.3f * drop) * (1.0f - x * x);
    a = std::clamp(L - fl - 0.9f + shift - hs, 0.5f, (std::max)(L - fl - 0.02f, 0.5f));
}
// THE LIP SAGS (2026-12-31, the owner: "looks not so nice eh, the water"). It bends in the plan, but every metre of it lay at one
// height: a ruled line, a weir. Water draws down before it goes over, deepest where most of it goes: notches of up to 0.45 m (a
// river's 0.6 m) in the last metre and a half before the face, given back on the way down it. The bed follows, as it hangs under
// the surface; the thrown sheet leaves from there (water_spray.cpp). A small step has none. (water_course.glsl wc_lip_sag, keep in step)
static float lip_dip(int j, float lat, bool big, float drop) {
    if (drop <= 1.2f) return 0.0f;
    const float n = n1(big ? lat * 0.36f + float(j) * 2.3f : lat * 0.85f + float(j) * 2.3f);
    return (std::min)(0.16f * drop, big ? 0.6f : 0.45f) * sstep(0.25f, 0.75f, n);
}
// How much of the dip there is at x, for a face that begins at a (nothing at the segment's own start).
static float dip_at(float x, float a, bool big) { return sstep(a - (std::min)(big ? 2.5f : 1.5f, a), a, x); }
// A CHUTE IS A STAIR OF LEDGES (2026-12-24, fourth round: "waterfalls better looking"): water down a slope of bedrock does not slide
// on one smooth ramp, it drops from ledge to ledge, each at its own height from place to place, and bursts on every one. 0..1 down
// the face at t. (water_course.glsl wc_cascade, keep in step)
static float cascade(float drop, float t, float lat, float kj) {
    // (no ledge runs far: two to four metres of it, then the next stands at another height, or there is none. In step from bank to
    //  bank they were ruled lines across the fall)
    const float n = std::clamp(std::floor(drop / 1.5f + 0.5f) + 1.0f, 2.0f, 5.0f);
    const float v = t * n + 3.4f * n1(lat * 0.42f + kj * 4.7f) + 1.1f * n1(lat * 1.25f + kj * 2.9f), r = v - std::floor(v);
    const float k = sstep(0.0f, 0.22f, t) * (1.0f - sstep(0.78f, 1.0f, t)) * 0.50f * sstep(2.0f, 3.4f, drop) * sstep(0.30f, 0.62f, n1(lat * 0.63f + 1.7f * t + kj * 6.1f));
    return t + k * (r * r * r * (r * (6.0f * r - 15.0f) + 10.0f) - r) / n;
}
// How much of a face is a chute (fl: its length; a plunge's is 1.6 m at most).
static float chute_of(float fl) { return sstep(1.8f, 3.2f, fl); }
// The index a fall's noises go by: a brook's points as they lie in the scene block (as ever), a river's from its own first
// point - the road builder (rivers()) and the game (all the streams) must cut the same ground.
static int lip_index(const Run& R, int k) { return R.big() ? k - R.first : k; }

float seg_surface(const Course& c, const Run& R, int k, float u, float L, float lat, float& slope, const glm::vec2* wp = nullptr, float* calm = nullptr) {
    const float s0 = c.pts[size_t(k)].z, s1 = c.pts[size_t(k) + 1].z, drop = s0 - s1;
    if (c.pts[size_t(k) + 1].w < 0.0f && drop > 0.05f) {
        // (a real fall - over 1.2 m - drops nearly sheer: its face 0.35 x its height, 0.6 - 1.3 m.
        //  2026-11-28: its lip set back in the middle - a horseshoe -, wandering at two sizes, the
        //  water arcing out further in some tongues; the face easing into the pool. water_course.glsl
        //  wc_fall_lip / wc_fall_shape, keep in step)
        float a = 0.0f, fl = 0.0f;
        fall_lip(lip_index(R, k), lat, std::abs(c.pts[size_t(k) + 1].w), drop, L, a, fl);
        const float fx = wp ? fall_x(c, R, k, *wp, u, L) : u * L;
        const float t = std::clamp((fx - a) / fl, 0.0f, 1.0f);
        if (calm) *calm = fx < a ? sstep(0.05f, 1.1f, a - fx) : sstep(0.0f, 0.9f, fx - a - fl);      // (water_course.glsl wc_lip_calm)
        if (drop > 1.2f) {
            const float dip = lip_dip(lip_index(R, k), lat, std::abs(c.pts[size_t(k) + 1].w) > 7.0f, drop) * dip_at(fx, a, std::abs(c.pts[size_t(k) + 1].w) > 7.0f);
            slope = drop * (3.2f * t - 1.8f * t * t) / fl;
            // (the pool below the face is level. 2026-12-31: a brook's too - its slope stayed the face's to the segment's end, and the falling water's
            //  look lay on the pool as a band with two ruled edges)
            slope *= 1.0f - sstep(0.0f, R.big() ? 0.8f : 0.45f, fx - a - fl);
            const float plain = t * t * (1.6f - 0.6f * t), ck = R.big() ? chute_of(fl) : 0.0f;
            if (ck > 0.0f) {
                const float kj = float(lip_index(R, k)), e = 0.01f, t0 = (std::max)(t - e, 0.0f), t1 = (std::min)(t + e, 1.0f);
                if (t > 0.0f && t < 1.0f) slope = glm::mix(slope, (std::max)(drop * (cascade(drop, t1, lat, kj) - cascade(drop, t0, lat, kj)) / (t1 - t0) / fl, 0.5f * drop / fl), ck);
                const float y = glm::mix(plain, cascade(drop, t, lat, kj), ck);
                return s0 - drop * y - dip * (1.0f - y);
            }
            return s0 - drop * plain - dip * (1.0f - plain);
        }
        slope = drop * 6.0f * t * (1.0f - t) / fl;
        return s0 - drop * t * t * (3.0f - 2.0f * t);
    }
    slope = drop / (std::max)(L, 1e-3f);
    return s0 - drop * u;
}

// The channel's depth under the surface at point k: deep in pools and runs (the course's depth0 at
// the spring .. depth1 at the mouth), a thin sheet of 0.38 m where the water runs down steep ground
// (water_course.glsl wc_depth_pt: the same).
static float seg_slope(const Course& c, const Run& R, int j) {
    if (j < R.first || j >= R.last) return 0.0f;
    if (c.pts[size_t(j) + 1].w < 0.0f) return 0.0f;                    // (a step: its pool is deep)
    return (c.pts[size_t(j)].z - c.pts[size_t(j) + 1].z) / (std::max)(glm::distance(glm::vec2(c.pts[size_t(j)]), glm::vec2(c.pts[size_t(j) + 1])), 1e-3f);
}
float depth_pt(const Course& c, const Run& R, int k) {
    const float sheet = sstep(0.06f, 0.12f, (std::max)(seg_slope(c, R, k - 1), seg_slope(c, R, k)));
    return glm::mix(glm::mix(R.depth0, R.depth1, float(k - R.first) / float((std::max)(R.last - R.first, 1))), (std::min)(0.38f, R.depth0), sheet);
}

static At seg_at(const Course& c, const Run& R, glm::vec2 wp, int bk, float bu, float best);
// How hard a RIVER turns at point k, -1 .. 1 (> 0: toward the left of the flow, +lat; 1 = a radius of 120 m or
// less), 0 at its ends. (water_course.glsl wc_bend_pt: the same.)
static float bend_pt(const Course& c, const Run& R, int k) {
    if (k <= R.first || k >= R.last) return 0.0f;
    const glm::vec2 a = glm::vec2(c.pts[size_t(k)]) - glm::vec2(c.pts[size_t(k) - 1]), b = glm::vec2(c.pts[size_t(k) + 1]) - glm::vec2(c.pts[size_t(k)]);
    const float la = (std::max)(glm::length(a), 1e-3f), lb = (std::max)(glm::length(b), 1e-3f);
    return std::clamp(120.0f * (a.x * b.y - a.y * b.x) / (la * lb) / (0.5f * (la + lb)), -1.0f, 1.0f);
}
At at(const Course& c, glm::vec2 wp) {
    At r;
    if (!c.ok) return r;
    float best = 1e18f, bkey = 1e18f, near2 = 1e18f;      // (near2: to the nearest segment, whichever holds wp)
    int bk = -1; float bu = 0.0f; int br = -1;
    float bkey2 = 1e18f, bu2 = 0.0f; int bk2 = -1;      // (the runner-up: blended with at the seam)
    float wkey = 1e18f, wu = 0.0f, okey = 1e18f, ou = 0.0f; int wk = -1, ok = -1;
    float bkey4 = 1e18f;      // (the fourth's key: the blend's width ends there)
    float bkey3 = 1e18f, bu3 = 0.0f; int bk3 = -1;      // (the third: the other reach across a bend, when the runner-up is this reach's next segment)
    // The segment that holds wp is the one wp lies DEEPEST inside the reach of (its distance less an
    // estimate of its reach), not merely the nearest (water_course.glsl wc_stream_at, keep in step):
    // where two segments' nearest regions met (a bend, the course doubling back) the nearest one's
    // reach could end while the other's water stood there, and the water was cut along the straight
    // line between the regions. VIBE_NO_STREAM_SEAM_FIX=1: the nearest, as before.
    static const bool reach_pick = [] { const char* e = std::getenv("VIBE_NO_STREAM_SEAM_FIX"); return !(e && *e && *e != '0'); }();
    // (course by course - its own box first: away from every course a point costs one test per course)
    const int nruns = c.runs.empty() ? 1 : int(c.runs.size());
    for (int ri = 0; ri < nruns; ++ri) {
        const Run R = c.runs.empty() ? run_of(c, 0) : c.runs[size_t(ri)];
        if (wp.x < R.bb.x || wp.y < R.bb.y || wp.x > R.bb.z || wp.y > R.bb.w) continue;
        const float inv_n = 1.0f / float((std::max)(R.last - R.first, 1));
        float rkey = 1e18f, ru = 0.0f; int rk = -1;      // (this course's nearest)
        for (int j = 0; j < R.nbox; ++j) {
            const glm::vec4 B = c.box[size_t(R.box0 + j)];
            if (wp.x < B.x || wp.y < B.y || wp.x > B.z || wp.y > B.w) continue;
            const int k0 = R.first + j * kSegsPerBox;
            for (int k = k0; k < (std::min)(k0 + kSegsPerBox, R.last); ++k) {
                const glm::vec2 a(c.pts[size_t(k)].x, c.pts[size_t(k)].y), ab = glm::vec2(c.pts[size_t(k) + 1].x, c.pts[size_t(k) + 1].y) - a;
                const float u = std::clamp(glm::dot(wp - a, ab) / (std::max)(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                const glm::vec2 dv = wp - (a + ab * u);
                const float d2 = glm::dot(dv, dv);
                near2 = (std::min)(near2, d2);
                float key = d2;
                if (reach_pick) {
                    const float ra = glm::mix(std::abs(c.pts[size_t(k)].w), std::abs(c.pts[size_t(k) + 1].w), u) +
                                     1.18f * glm::mix(R.depth0, R.depth1, (float(k - R.first) + u) * inv_n) + 0.35f;
                    key = std::sqrt(d2) - ra;
                }
                if (key < rkey) { rkey = key; rk = k; ru = u; }
                if (key < bkey) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = bkey; bk2 = bk; bu2 = bu; bkey = key; best = d2; bk = k; bu = u; br = ri; }
                else if (key < bkey2) { bkey4 = bkey3; bkey3 = bkey2; bk3 = bk2; bu3 = bu2; bkey2 = key; bk2 = k; bu2 = u; }
                else if (key < bkey3) { bkey4 = bkey3; bkey3 = key; bk3 = k; bu3 = u; }
                else if (key < bkey4) bkey4 = key;
            }
        }
        // (the nearest of ANOTHER course than the one that holds wp: two valleys side by side, below)
        if (rkey < wkey) { okey = wkey; ok = wk; ou = wu; wkey = rkey; wk = rk; wu = ru; }
        else if (rkey < okey) { okey = rkey; ok = rk; ou = ru; }
    }
    if (bk < 0) return r;
    const Run R = c.runs.empty() ? run_of(c, 0) : c.runs[size_t(br)];
    if ((R.big() ? best : near2) > R.reach * R.reach) return r;      // (a brook's side ends 40 m from the course, one round line)
    r = seg_at(c, R, wp, bk, bu, best);
    r.key = reach_pick ? bkey : 0.0f;
    // (A RIVER's valley is wide: on the inside of a bend the segments' regions meet at an angle, and what goes by the way along
    //  - the ramp, the bend, the noises' place - jumped there: a thin step up the whole slope. Blended over all the segments
    //  within 12 m of the nearest, by how much further they are: the same from either side. water_course.glsl, the same)
    if (r.big) {
        float d[5], u5[5], dm = 1e18f;
        for (int i = 0; i < 5; ++i) {
            const int k = bk - 2 + i;
            d[i] = 1e18f; u5[i] = 0.0f;
            if (k < R.first || k >= R.last) continue;
            const glm::vec2 a(c.pts[size_t(k)]), ab = glm::vec2(c.pts[size_t(k) + 1]) - a;
            u5[i] = std::clamp(glm::dot(wp - a, ab) / (std::max)(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            d[i] = glm::distance(wp, a + ab * u5[i]);
            dm = (std::min)(dm, d[i]);
        }
        float ws = 0.0f, sg = 0.0f, rp = 0.0f, bd = 0.0f, hw = 0.0f;
        for (int i = 0; i < 5; ++i) {
            const int k = bk - 2 + i;
            const float w = 1.0f - sstep(0.0f, 12.0f, d[i] - dm);
            if (w <= 0.0f) continue;
            ws += w; sg += w * (float(k) + u5[i]);
            rp += w * glm::mix(c.pts[size_t((std::max)(k - 1, R.first))].z, c.pts[size_t(k)].z, u5[i]);
            bd += w * glm::mix(bend_pt(c, R, k), bend_pt(c, R, k + 1), u5[i]);
            hw += w * glm::mix(std::abs(c.pts[size_t(k)].w), std::abs(c.pts[size_t(k) + 1].w), u5[i]);
        }
        r.sseg = sg / ws; r.ramp = rp / ws; r.bend = bd / ws;
        if (R.shape.x > 0.0f) {      // (its width jumped up there too, and with it a wall 14 m high. water_course.glsl, the same)
            // (the segment that holds wp is the one whose WATER is nearest, so where two widths meet the distance to the line jumps by as
            //  much as they differ. What is even is how far off the water wp is: the distance goes by that)
            hw /= ws;
            r.dist = (std::max)(r.dist + (hw - r.half_w) * (1.0f - sstep(R.reach - 20.0f, R.reach - 1.0f, r.dist)), 0.0f);
            r.half_w = hw;
        }
    }
    if (size_t(bk) + 1 < c.rocky.size()) r.rocky = glm::mix(float(c.rocky[size_t(bk)]), float(c.rocky[size_t(bk) + 1]), bu);
    // (the seam: within 1.2 m of where the next segment's region begins the two surfaces are blended,
    //  half and half on the seam - one continuous surface; water_course.glsl wc_stream_at, the same)
    r.surf1 = r.surf2 = r.surf;
    // (the bank likewise: by how far wp is PAST it, seen from each segment - its width goes by the place along the course, and that
    //  jumps up the inside of a bend: a tear in the bank there, a step in the water's edge, 2026-12-29)
    const auto side_w = [](const At& A) { return A.half_w * (0.85f + 0.4f * n1(A.seg * 0.7f + (A.lat >= 0.0f ? 37.0f : 0.0f))); };
    const auto past = [&](const At& A, int k, float u) { return glm::distance(wp, glm::mix(glm::vec2(c.pts[size_t(k)]), glm::vec2(c.pts[size_t(k) + 1]), u)) - side_w(A); };
    r.bank = side_w(r);
    if (reach_pick && bk2 >= 0 && bkey2 - bkey < 1.2f) {
        const At o = seg_at(c, run_of(c, bk2), wp, bk2, bu2, best);
        // (and the third: on a winding stair three segments' regions meet beside each joint, and where the runner-up
        //  changed from one to the other the surface jumped by up to a third of a metre. Weights 1, w2, w3, each to
        //  nothing 1.2 m from its seam. water_course.glsl, the same)
        // (the width ends where a FOURTH region begins: a segment has no weight left when it changes places with the fourth)
        const float wide = std::clamp(bkey4 - bkey, 1e-3f, 1.2f);
        const float w2 = 1.0f - sstep(0.0f, wide, bkey2 - bkey);
        const bool third = bk3 >= 0 && bkey3 - bkey < 1.2f;
        const float w3 = third ? 1.0f - sstep(0.0f, wide, bkey3 - bkey) : 0.0f;
        const At p = third ? seg_at(c, run_of(c, bk3), wp, bk3, bu3, best) : At{};
        const float ws = 1.0f / (1.0f + w2 + w3);
        // Keep the displacement envelope continuous as the closest reach
        // changes. A wave must not switch on in one sample below the fall.
        r.surf = (r.surf + w2 * o.surf + w3 * p.surf) * ws;
        r.relief = (r.relief + w2 * o.relief + w3 * p.relief) * ws;
        r.foot = (r.foot + w2 * o.foot + w3 * p.foot) * ws;
        r.sslope = (r.sslope + w2 * o.sslope + w3 * p.sslope) * ws;
        r.bank = r.dist - (r.dist - r.bank + w2 * past(o, bk2, bu2) + (third ? w3 * past(p, bk3, bu3) : 0.0f)) * ws;
        if (!r.big && R.shape.x > 0.0f) r.half_w = (r.half_w + w2 * (o.first == r.first ? o.half_w : r.half_w) + w3 * (p.first == r.first ? p.half_w : r.half_w)) * ws;      // (its shape follows its width)
        if (!r.big) r.depth = (r.depth + w2 * (o.first == r.first ? o.depth : r.depth) + w3 * (p.first == r.first ? p.depth : r.depth)) * ws;
    }
    // (the bank between two reaches: only one that is not a neighbour - two segments meeting at a step
    //  differ by its drop too; the runner-up, or else the third. water_course.glsl, the same)
    if (reach_pick) {
        const int ko = (bk2 >= 0 && std::abs(bk2 - bk) >= 3) ? bk2 : ((bk3 >= 0 && std::abs(bk3 - bk) >= 3) ? bk3 : -1);      // (three segments apart at least: an ordinary bend's inside touches the segment two on)
        const float keyo = ko == bk2 ? bkey2 : bkey3;
        // (TWO VALLEYS SIDE BY SIDE - a river's two arms at the range's foot, one 21 m over the other: toward the line between
        //  them the lower one's side climbs to the higher one's level, or the ground stood in a sheer wall along that line)
        if (ok >= 0 && r.big && okey - bkey < 25.0f) {
            const Run Ro = run_of(c, ok);
            const float o = glm::mix(c.pts[size_t((std::max)(ok - 1, Ro.first))].z, c.pts[size_t(ok)].z, ou);
            r.open = sstep(0.0f, 25.0f, okey - bkey);
            r.ramp = glm::mix((std::max)(r.ramp, o), r.ramp, r.open);
            r.bend *= r.open;
        }
        if (ko >= 0 && keyo - bkey < 1.6f) {
            const float uo = ko == bk2 ? bu2 : bu3;
            const glm::vec2 ao(c.pts[size_t(ko)].x, c.pts[size_t(ko)].y), bo(c.pts[size_t(ko) + 1].x, c.pts[size_t(ko) + 1].y);
            const float Lo = glm::distance(ao, bo);
            const glm::vec2 dov = (bo - ao) / (std::max)(Lo, 1e-4f);
            float slo = 0.0f;
            r.seam = keyo - bkey;
            r.surf2 = seg_surface(c, run_of(c, ko), ko, uo, Lo, glm::dot(wp - ao, glm::vec2(-dov.y, dov.x)), slo, &wp);
        }
    }
    const glm::vec2 form = shape_of(R, r.big ? r.sseg : r.seg, r.half_w, r.surf - c.pts[size_t(R.last)].z);
    if (R.pools.y > R.pools.x) { const float s = r.sseg - float(R.first); r.pool = sstep(R.pools.x, R.pools.x + 1.2f, s) * (1.0f - sstep(R.pools.y - 1.2f, R.pools.y, s)); }
    r.tight = form.x * (1.0f - r.pool); r.broad = form.y * (1.0f - r.pool);
    // the way it flows, smooth across the joint nearer the point (water_course.glsl WcAt.fdir, the same rule)
    r.fdir = r.dir; r.fx = r.seg * R.seg_m; r.fy = r.lat;
    {
        const int ja = bu < 0.5f ? bk - 1 : bk;
        if (ja >= R.first && ja + 2 <= R.last) {
            const glm::vec2 A0(c.pts[size_t(ja)]), J(c.pts[size_t(ja) + 1]), B1(c.pts[size_t(ja) + 2]);
            const float La = (std::max)(glm::distance(A0, J), 1e-3f), Lb = (std::max)(glm::distance(J, B1), 1e-3f);
            const glm::vec2 da = (J - A0) / La, db = (B1 - J) / Lb;
            const glm::vec2 bis = glm::normalize(da + db + glm::vec2(1e-5f, 0.0f));
            const float Rr = (std::min)(4.0f, 0.45f * (std::min)(La, Lb));
            const float w = sstep(-Rr, Rr, glm::dot(wp - J, bis));
            r.fdir = glm::normalize(glm::mix(da, db, w) + glm::vec2(1e-5f, 0.0f));
            r.fx = glm::mix(float(ja) + glm::dot(wp - A0, da) / La, float(ja + 1) + glm::dot(wp - J, db) / Lb, w) * R.seg_m;
            r.fy = glm::mix(glm::dot(wp - A0, glm::vec2(-da.y, da.x)), glm::dot(wp - J, glm::vec2(-db.y, db.x)), w);
        }
    }
    return r;
}

// The boil below a RIVER's fall (water_course.glsl wc_river_foot): measured from where the face lands - its lip lies
// anywhere along the segment - on into the next segment, dying over some 9 m.
static float river_foot(const Course& c, const Run& R, int k, float u, float L, float lat, glm::vec2 wp) {
    float best = 0.0f;
    for (int j = 0; j < 2; ++j) {
        const int f = k - j;
        if (f < R.first || f >= R.last || c.pts[size_t(f) + 1].w >= 0.0f) continue;
        const float drop = c.pts[size_t(f)].z - c.pts[size_t(f) + 1].z;
        if (drop <= 0.05f) continue;
        const float Lf = j == 0 ? L : glm::distance(glm::vec2(c.pts[size_t(f)]), glm::vec2(c.pts[size_t(f) + 1]));
        float a = 0.0f, fl = 0.0f;
        fall_lip(f - R.first, lat, std::abs(c.pts[size_t(f) + 1].w), drop, Lf, a, fl);
        const float d = (j == 0 ? fall_x(c, R, f, wp, u, L) : Lf + u * L) - a - fl;
        const float end = Lf - a - fl + (j == 0 ? 30.0f : L);
        best = (std::max)(best, std::exp(-(std::max)(d, 0.0f) / 9.0f) * sstep(0.0f, 1.2f, d) * (std::min)(drop / 1.6f, 1.0f) * (1.0f - sstep(end - 8.0f, end, d)));
    }
    return best;
}

// The stream as segment bk alone sees it at wp (bu: wp's projection on it, best: the squared
// distance; water_course.glsl wc_seg_at). at() takes the nearest segment.
static At seg_at(const Course& c, const Run& R, glm::vec2 wp, int bk, float bu, float best) {
    At r;
    float cum = 0.0f, bcum = 0.0f;
    for (int k = R.first; k < bk; ++k) cum += glm::distance(glm::vec2(c.pts[size_t(k)].x, c.pts[size_t(k)].y), glm::vec2(c.pts[size_t(k) + 1].x, c.pts[size_t(k) + 1].y));
    bcum = cum;
    const glm::vec2 a(c.pts[size_t(bk)].x, c.pts[size_t(bk)].y), b(c.pts[size_t(bk) + 1].x, c.pts[size_t(bk) + 1].y);
    const float L = glm::distance(a, b);
    r.on = true;
    r.first = R.first; r.last = R.last;
    r.dist = std::sqrt(best);
    const glm::vec2 dirv = (b - a) / (std::max)(L, 1e-4f);
    r.lat = glm::dot(wp - a, glm::vec2(-dirv.y, dirv.x));
    r.seg = float(bk) + (std::min)(bu, 0.9999f);      // (water_course.glsl: never the next segment's number)
    float calm = 1.0f;
    r.surf = seg_surface(c, R, bk, bu, L, r.lat, r.slope, &wp, &calm);
    {
        const float drop = c.pts[size_t(bk)].z - c.pts[size_t(bk) + 1].z;
        r.drop = (c.pts[size_t(bk) + 1].w < 0.0f && drop > 0.05f) ? drop : 0.0f;
        if (r.drop > 0.0f) r.relief = (1.0f - sstep(0.3f, 0.8f, r.slope)) * calm;
    }
    r.sslope = glm::mix((std::max)(seg_slope(c, R, bk - 1), seg_slope(c, R, bk)), (std::max)(seg_slope(c, R, bk), seg_slope(c, R, bk + 1)), bu);
    r.half_w = glm::mix(std::abs(c.pts[size_t(bk)].w), std::abs(c.pts[size_t(bk) + 1].w), bu);
    // (the boiling pool at a step's foot: the first metres of the segment after a step)
    // (fading out before its segment ends - the next has none: no line where it stopped; water_course.glsl the same)
    r.foot = R.big() ? river_foot(c, R, bk, bu, L, r.lat, wp)
                     : (bk > R.first && c.pts[size_t(bk)].w < 0.0f) ? std::exp(-bu * L / 4.0f) * sstep(0.0f, 1.2f, bu * L) * (std::min)((c.pts[size_t(bk) - 1].z - c.pts[size_t(bk)].z) / 1.2f, 1.0f) * (1.0f - sstep((std::max)(L - 2.5f, 0.5f), L, bu * L)) : 0.0f;
    r.depth = glm::mix(depth_pt(c, R, bk), depth_pt(c, R, bk + 1), bu);
    r.along = bcum + bu * L;
    r.dir = (b - a) / (std::max)(L, 1e-4f);
    r.reach = R.reach; r.big = R.big();
    if (r.big) { r.bend = glm::mix(bend_pt(c, R, bk), bend_pt(c, R, bk + 1), bu); r.ramp = glm::mix(c.pts[size_t((std::max)(bk - 1, R.first))].z, c.pts[size_t(bk)].z, bu); }
    return r;
}

// The channel's half width at the bed on this side (the banks wander in and out by up to a third
// of the width, each side its own way: no straight-walled trench).
static float bank_hw(const At& A) {
    if (!A.big) return A.bank;
    const float side = A.lat >= 0.0f ? 37.0f : 0.0f;
    // (a river's shore: its width breathes over 50 m, with coves and points of some 12 m and nicks of 4 m in it)
    const float q = A.sseg - float(A.first), small = std::clamp(A.half_w / 20.0f, 0.35f, 1.0f);
    return A.half_w * (0.85f + 0.4f * n1(q * 0.7f + side)) + small * (4.2f * (n1(q * 3.1f + 2.0f * side + 5.0f) - 0.5f) + 1.6f * (n1(q * 8.3f + side + 71.0f) - 0.5f));
}
// How far from the centre line the water can reach: the bank's foot, plus the bank (rising 0.55 a
// metre from 0.65 x depth under the surface) up to the surface, plus a margin. Beyond it nothing
// is water; within it the ground decides (it stands above the surface where the bank has risen
// out of the water: carve).
static float wet_reach(const At& A, float hw) { return hw + 0.65f * A.depth / 0.55f + 0.35f; }
float wet_reach(const At& A) {
    return wet_reach(A, bank_hw(A));
}

// BEDROCK IN A RIVER'S FALLS (water_course.glsl wc_river_rock, keep in step): up to four humps of it across each, long the way
// the water runs, their tops from a little under the upper water to a metre over it - the river goes down between them in
// several threads. The ground's height there, -1e9 away from them.
static float river_rock(const Course& c, const Run& R, glm::vec2 wp, float seg) {
    float g = -1e9f;
    const int k0 = int(seg);
    for (int k = (std::max)(k0 - 1, R.first); k <= (std::min)(k0 + 1, R.last - 1); ++k) {
        const glm::vec4 P0 = c.pts[size_t(k)], P1 = c.pts[size_t(k) + 1];
        const float drop = P0.z - P1.z;
        if (P1.w >= 0.0f || drop < 0.9f) continue;
        const float L = (std::max)(glm::distance(glm::vec2(P0), glm::vec2(P1)), 1e-3f), hw = -P1.w;
        const glm::vec2 d = (glm::vec2(P1) - glm::vec2(P0)) / L, e = wp - glm::vec2(P0);
        const float al = glm::dot(e, d), ac = glm::dot(e, glm::vec2(-d.y, d.x));
        const int j = k - R.first;
        const float diag = 2.0f * n1(float(j) * 3.77f + 0.5f) - 1.0f;
        for (int i = 0; i < 4; ++i) {
            const int s = 5000 + j * 32 + i * 8;
            if (h1(s) < 0.22f) continue;
            const float x = ((float(i) + 0.5f) * 0.5f - 1.0f + 0.30f * (h1(s + 1) - 0.5f)) * 0.95f;
            const float rx = hw * (0.09f + 0.13f * h1(s + 2)), ra = rx * (1.3f + 1.1f * h1(s + 3));
            const float da = al - L * (0.46f + 0.20f * diag * x - 0.10f * (1.0f - x * x)) - 6.0f * (h1(s + 4) - 0.35f), dl = ac - x * hw;
            // (the ground is only the core: rock_formations.cpp stands a crag of river_crags' full size over it)
            const float q = glm::length(glm::vec2(da / ra, dl / rx)) / 0.62f + 0.30f * (n1(da * 0.9f + float(i) * 7.0f + 300.0f) + n1(dl * 1.1f + float(i) * 5.0f + 340.0f) - 1.0f);
            if (q >= 1.2f) continue;
            const float top = P0.z + (std::min)(drop, 3.0f) * (0.40f * h1(s + 5) - 0.12f) - 0.5f, low = P1.z - 1.5f;
            g = (std::max)(g, top - 0.35f * q - (top - low) * sstep(0.55f, 1.2f, q));
        }
    }
    return g;
}
// GRAVEL ISLANDS (water_course.glsl wc_river_bar): in the wide quiet reaches a long low bar some 80 m by 12 every now and then,
// off the middle, a boat's width of deep water on either side. How high the ground is over the water's surface there.
static float river_bar(const Course& c, const At& A) {
    const float s = A.sseg - float(A.first);
    const int cell = int(std::floor(s / 7.0f)), id = 9000 + cell * 8;
    if (cell < 1 || h1(id) < 0.42f) return -1e9f;
    const float sc = float(cell) * 7.0f + 3.5f + 1.6f * (h1(id + 1) - 0.5f);
    const int k0 = A.first + int(sc) - 2, k1 = k0 + 5;
    if (k1 > A.last - 4) return -1e9f;
    for (int k = k0; k <= k1; ++k) if (c.pts[size_t(k)].w < 19.0f) return -1e9f;      // (a narrow reach, or a fall ends there: < 0)
    const float ds = (s - sc) / (0.9f + 0.5f * h1(id + 2));
    if (std::abs(ds) > 1.6f) return -1e9f;
    const float w = (4.2f + 3.2f * h1(id + 3)) * (1.0f - 0.30f * ds);      // (blunt upstream, drawn out below)
    const float dl = (A.fy - 0.75f * A.half_w * (h1(id + 4) - 0.5f)) / w + 0.35f * (n1(s * 2.7f + 500.0f) - 0.5f);
    const float q = ds * ds + dl * dl + 0.30f * (n1(s * 9.0f + 520.0f) - 0.5f);
    const float top = 0.45f + 0.45f * h1(id + 5);
    return top - (top + 1.3f) * q - 3.0f * (A.broad + A.pool);      // (none on a gravel flat: that has bars of its own)
}
// A NARROW PASSAGE'S WALL (water_course.glsl wc_river_wall, keep in step): how high the side stands over the water, e metres out from its
// edge. A foot of fallen rock of no even width, a wall of 66 degrees, a ledge at no even height, a wall again - up to where the land is. Steep
// enough for the photographed cliffs to lie on it (rock_cliffs.cpp).
static float river_wall(float q, float sd, float e) {
    const float o = e - (0.8f + 5.0f * n1(q * 0.83f + sd + 300.0f) + 2.2f * n1(q * 3.1f + sd + 320.0f));
    const float T = 7.0f + 8.0f * n1(q * 0.61f + sd + 340.0f), ledge = 1.5f + 5.0f * n1(q * 1.3f + sd + 360.0f), on = o - T / 2.3f;
    return 0.16f * (std::min)(e, 6.0f) + (std::min)(2.3f * (std::max)(o, 0.0f), T) + 0.12f * std::clamp(on, 0.0f, ledge) + 2.3f * (std::max)(on - ledge, 0.0f);
}
// A GRAVEL FLAT'S BED (water_course.glsl wc_river_flat, keep in step): how high the stones stand over the water. Long low bars, awash at their
// ends; one thread of deep water winds through them from side to side (a boat gets by: 1.9 m, 13 m wide), a shallower one goes its own way.
static float river_flat(const At& A, float q) {
    // (made for a river 30 m half wide: a smaller one's bars and threads are as much smaller)
    const float m = std::clamp(A.half_w / 30.0f, 0.45f, 1.0f), y = A.fy / m, hw = A.half_w / m;
    const float d0 = std::abs(y - 0.60f * hw * (2.0f * n1(q * 0.47f + 600.0f) - 1.0f)), d1 = std::abs(y - 0.85f * hw * (2.0f * n1(q * 0.39f + 640.0f) - 1.0f));
    float H = -0.53f + 1.15f * n2(q * 1.7f, y * 0.10f + 50.0f) + 0.30f * n2(q * 5.1f, y * 0.30f + 90.0f);
    H = glm::mix((std::min)(H, -0.7f), H, sstep(2.0f, 6.0f, d1));
    return m * glm::mix(-1.9f, H, sstep(6.5f, 14.0f, d0)) - 5.0f * (1.0f - A.broad);
}
// THE GROUND OF A POOL (At::pool; water_course.glsl wc_river_pool, keep in step): how high it stands over the water. Tables of rock in two steps,
// a hand and an arm high, flat enough on top for grass, rather by the banks than in the middle; a deep way winds through.
static float river_pool(const At& A, float q) {
    const float hw = A.half_w, y = A.fy, d0 = std::abs(y - 0.45f * hw * (2.0f * n1(q * 0.55f + 700.0f) - 1.0f));
    const float H = -0.98f + 1.30f * n2(q * 1.15f, y * 0.05f + 150.0f) + 0.40f * n2(q * 3.7f, y * 0.14f + 190.0f) + 0.38f * sstep(0.60f, 1.0f, std::abs(y) / hw);
    const float land = 0.30f * sstep(0.0f, 0.05f, H) + 0.34f * sstep(0.17f, 0.23f, H) + 0.5f * (std::max)(H, 0.0f), bed = (std::max)(4.0f * H - 0.30f, -1.9f);
    return glm::mix(-1.9f, glm::mix(bed, land, sstep(-0.03f, 0.02f, H)), sstep(5.0f, 11.0f, d0)) - 5.0f * (1.0f - A.pool);
}
// THE SILL OF ROCK a pool ends at (wc_river_sill, keep in step): the ground's height by the lip of that `fall`, -1e9 elsewhere. It rises
// slowly out of the pool, stands a hand to two over it, steps down on the far side; the gap in it lies anywhere but at the banks.
static float river_sill(const Course& c, const At& A, glm::vec2 wp) {
    const int k = int(A.seg), j = k - A.first;
    if (A.pool <= 0.0f || k < A.first || k >= A.last || c.pts[size_t(k) + 1].w >= 0.0f) return -1e9f;
    const glm::vec4 P0 = c.pts[size_t(k)], P1 = c.pts[size_t(k) + 1];
    const float L = (std::max)(glm::distance(glm::vec2(P0), glm::vec2(P1)), 1e-3f), hw = -P1.w, drop = P0.z - P1.z;
    float a = 0.0f, fl = 0.0f;
    fall_lip(j, A.lat, hw, drop, L, a, fl);
    const float x = fall_x(c, run_of(c, k), k, wp, A.seg - float(k), L) - a;
    if (x < -16.0f || x > 13.0f) return -1e9f;
    const float gap = std::abs(A.lat - 0.55f * hw * (2.0f * h1(7000 + j) - 1.0f)) + 2.4f * (n1(x * 0.45f + float(j) * 7.0f + 860.0f) - 0.5f), g = sstep(3.2f + 3.0f * h1(7100 + j), 7.4f + 3.0f * h1(7100 + j), gap);
    const float top = 0.18f + 0.60f * n1(A.lat * 0.10f + float(j) * 3.3f + 800.0f) + 0.22f * n1(A.lat * 0.47f + float(j) * 5.1f + 830.0f);
    const float back = (std::max)(-x - 1.5f, 0.0f);
    const float rock = P0.z + top - 0.11f * back - 0.9f * sstep(4.0f, 13.0f, back) - 0.45f * (drop + top + 0.9f) * sstep(0.0f, 0.8f, x) - 0.55f * (drop + top + 0.9f) * sstep(fl + 0.7f, fl + 1.9f, x);
    const float way = A.surf - 0.38f - 0.9f * sstep(1.5f, 9.0f, back) - 0.6f * sstep(fl, fl + 3.0f, x);
    return glm::mix((std::min)(way, rock), rock, g) - 4.0f * sstep(11.0f, 16.0f, -x) - 3.0f * sstep(8.0f, 13.0f, x) - 5.0f * (1.0f - A.pool) - 0.10f * (std::max)(A.dist - 1.25f * hw, 0.0f);
}
// A BROOK'S GRAVEL FLAT (water_course.glsl wc_brook_flat, keep in step): the same, small - bars of cobbles a few metres long, one thread of the
// brook's own water winding between them.
static float brook_flat(const At& A) {
    const float q = A.fx * 0.125f, d0 = std::abs(A.fy - 0.55f * A.half_w * (2.0f * n1(q * 0.21f + 600.0f) - 1.0f));
    const float H = -0.34f + 0.72f * n2(q * 0.55f, A.fy * 0.30f + 50.0f) + 0.18f * n2(q * 1.7f, A.fy * 0.9f + 90.0f);
    return glm::mix(-0.8f * A.depth, H, sstep(0.9f, 2.3f, d0)) - 3.0f * (1.0f - A.broad);
}
glm::vec2 lip_point(const Course& c, int k, float lat, float past) {
    const glm::vec2 P0(c.pts[size_t(k)]), P1(c.pts[size_t(k) + 1]), da = glm::normalize(P1 - P0 + glm::vec2(1e-6f, 0.0f)), n(-da.y, da.x);
    float a = 0.0f, fl = 0.0f, skew = 0.0f;
    lip_at(c, k, lat, a, fl);
    if (k + 2 <= run_of(c, k).last) {
        const glm::vec2 db = glm::normalize(glm::vec2(c.pts[size_t(k) + 2]) - P1 + glm::vec2(1e-6f, 0.0f)), bis = glm::normalize(da + db + glm::vec2(1e-5f, 0.0f));
        skew = glm::dot(n, bis) / (std::max)(glm::dot(bis, da), 0.5f);      // (fall_x)
    }
    return P0 + da * (a + past - lat * skew) + n * lat;
}
void lip_at(const Course& c, int k, float lat, float& a, float& fl) {
    const glm::vec4 P0 = c.pts[size_t(k)], P1 = c.pts[size_t(k) + 1];
    fall_lip(lip_index(run_of(c, k), k), lat, std::abs(P1.w), P0.z - P1.z, glm::distance(glm::vec2(P0), glm::vec2(P1)), a, fl);
}
float lip_sag(const Course& c, int k, float lat) {
    const float hw = std::abs(c.pts[size_t(k) + 1].w);
    return lip_dip(lip_index(run_of(c, k), k), lat, hw > 7.0f, c.pts[size_t(k)].z - c.pts[size_t(k) + 1].z);
}
int river_crags(const Course& c, int k, Crag out[4]) {      // (river_rock's own numbers)
    const Run R = run_of(c, k);
    if (!R.big() || k < R.first || k >= R.last) return 0;
    const glm::vec4 P0 = c.pts[size_t(k)], P1 = c.pts[size_t(k) + 1];
    const float drop = P0.z - P1.z;
    if (P1.w >= 0.0f || drop < 0.9f) return 0;
    const float L = (std::max)(glm::distance(glm::vec2(P0), glm::vec2(P1)), 1e-3f), hw = -P1.w;
    const glm::vec2 d = (glm::vec2(P1) - glm::vec2(P0)) / L, n(-d.y, d.x);
    const int j = k - R.first;
    const float diag = 2.0f * n1(float(j) * 3.77f + 0.5f) - 1.0f;
    int m = 0;
    for (int i = 0; i < 4; ++i) {
        const int s = 5000 + j * 32 + i * 8;
        if (h1(s) < 0.22f) continue;
        const float x = ((float(i) + 0.5f) * 0.5f - 1.0f + 0.30f * (h1(s + 1) - 0.5f)) * 0.95f;
        Crag& C = out[m++];
        C.d = d;
        C.rx = hw * (0.09f + 0.13f * h1(s + 2)); C.ra = C.rx * (1.3f + 1.1f * h1(s + 3));
        C.p = glm::vec2(P0) + d * (L * (0.46f + 0.20f * diag * x - 0.10f * (1.0f - x * x)) + 6.0f * (h1(s + 4) - 0.35f)) + n * (x * hw);
        C.top = P0.z + (std::min)(drop, 3.0f) * (0.40f * h1(s + 5) - 0.12f);
    }
    return m;
}
bool river_bedrock(const Course& c, glm::vec2 wp) {
    const At A = at(c, wp);
    return A.on && A.big && A.dist < 1.3f * A.half_w + 4.0f && river_rock(c, run_of(c, A.first), wp, A.seg) > A.surf - 0.3f;
}
bool river_island(const Course& c, glm::vec2 wp, float over) {
    const At A = at(c, wp);
    if (!A.on || !A.big || A.dist > A.half_w * 0.9f) return false;
    return river_bar(c, A) > over;
}

// A RIVER'S CROSS-SECTION (2026-12-24, `river` in home.streams; water_course.glsl wc_river_carve: keep in step). A brook's
// trapezoid is wrong for fifty metres of water: here the bed is a bowl whose deepest part lies toward the OUTSIDE of a
// bend, under a cut bank 1.8 m high; the inside runs out of the water as a gravel bar; on the straights a low bank. Beyond
// it the valley's side climbs gently, then steeply from 26 m out: a flat country keeps its own ground, a hill in the way
// is cut as a gorge. Where the land lies under the water a broad natural levee holds it, 1 in 10 down into the land.
static float river_carve(const Course& c, const At& A, float h, glm::vec2 wp) {
    const float W = wet_reach(A) - 0.35f;                                  // (the waterline)
    const float in = std::clamp(A.bend * (A.lat >= 0.0f ? 1.0f : -1.0f), -1.0f, 1.0f) * sstep(0.0f, 6.0f, std::abs(A.lat));
    const float ins = (std::max)(in, 0.0f), out = (std::max)(-in, 0.0f);
    const float x = (std::min)(A.dist / W, 1.0f), e = (std::max)(A.dist - W, 0.0f);
    float cap = A.surf - A.depth * (1.0f + 0.45f * A.tight) * (1.0f - std::pow(x, 2.6f - 1.4f * ins + 3.0f * out + 2.0f * A.tight));
    const float bowl = cap;
    // (the valley's side goes by the RAMP, not by the water: it stepped down with every fall, a seam of blocks up the gorge's
    //  wall at each. And it is no planed cutting: spurs and gullies some 15 - 40 m apart, each side its own)
    const float up = (std::max)(A.ramp - A.surf, 0.0f) * sstep(2.0f, 16.0f, e), sd = A.lat >= 0.0f ? 211.0f : 97.0f, q = A.sseg - float(A.first);
    const float spur = 0.6f * n1(q * 0.9f + sd) + 0.4f * n1(q * 2.3f + sd + 40.0f);
    const float lip = (0.5f + 1.3f * out - 0.42f * ins) * (0.65f + 0.7f * n1(q * 4.1f + sd + 9.0f));      // (the bank's edge: high here, slumped there)
    cap += lip * (1.0f - std::exp(-1.2f * e)) + 0.05f * e + 0.23f * (std::max)(e - 9.0f * ins, 0.0f) + 0.22f * (std::max)(e - 14.0f, 0.0f) + A.open * (0.65f + 0.6f * spur) * (std::max)(e - 40.0f + 26.0f * spur, 0.0f) + up;
    if (A.tight > 0.0f) cap = glm::mix(cap, bowl + river_wall(q, sd, e) + up, A.tight);
    const float lo = (std::min)(cap, h), kr = std::clamp(2.0f * (lo - A.surf), 0.0f, 5.0f - 3.5f * A.tight);
    float r = lo;
    if (kr >= 1e-4f) {
        const float t = std::clamp(0.5f + 0.5f * (cap - h) / kr, 0.0f, 1.0f);
        r = glm::mix(cap, h, t) - kr * t * (1.0f - t);
    }
    const float k = sstep(1.2f, 3.4f, A.surf - c.pts[size_t(A.last)].z);      // (no levee across the mouth, or across an arm's join: it sinks away over the last metres of fall - no spit out into the bay)
    r = (std::max)(r, (std::min)(cap, A.surf + up + 0.6f - 0.10f * (std::max)(e - 10.0f, 0.0f)) - 3.0f * (1.0f - k)
                       - 20.0f * (1.0f - sstep(0.2f, 1.2f, A.surf - c.pts[size_t(A.last)].z)));      // (and none at all out in the bay: 3 m down it was a straight-edged shelf on the sea's floor)
    if (A.dist < 1.3f * A.half_w + 4.0f) r = (std::max)(r, river_rock(c, run_of(c, A.first), wp, A.seg));
    if (A.dist < W) r = (std::max)(r, A.surf + river_bar(c, A));
    if (A.broad > 0.0f && e < 9.0f) r = (std::max)(r, A.surf + river_flat(A, q) - 0.14f * e);
    if (A.pool > 0.0f && e < 16.0f) r = (std::max)(r, (std::max)(A.surf + river_pool(A, q) - 0.14f * e, river_sill(c, A, wp)));
    return glm::mix(r, h, sstep(A.reach - 25.0f, A.reach, A.dist));
}

// The channel: a bed `depth` under the surface across the channel's width, banks rising 0.55 m a
// metre and 1 m a metre from 2.5 m out, met by the land in a rounding (a smooth minimum - the
// carve only ever lowers the ground). (As wm_river's valley, smaller.)
// The rounding is at most 4 m but never deeper than half the height of the meeting point above
// the water: a fixed 4 m rounding dug the ground up to 1 m below BOTH the bank and the land, i.e.
// under the stream's surface (a sheet is only 0.22 m deep) - the water then reached out to where
// its footprint stopped and ended there in a straight cut wall, a slab floating over its banks.
// With this rule the ground is never under the surface where both the bank and the land are above
// it, so the water's edge is the bank's.
// THE BANK THAT HOLDS THE WATER (2026-11-26, the owner's "hard straight edges where the stream's
// water stops"): where the land beside the channel lies LOWER than the stream's surface (a stream
// running across a slope: its downhill side; a sheet on steep ground), the carve - which only
// lowers - left that land under the surface, and the water reached out over it to its footprint's
// end (wet_reach) and stopped there in a straight line parallel to the course. Now the channel's
// own bank profile (cap) is built up there to 0.15 m over the surface at the reach and falls off
// 0.5 m a metre beyond it into the land: the water's edge is the bank's, wandering with it. Not at
// the mouth (within 0.2 - 0.6 m of the last point's surface): no dam across the confluence.
// (water_course.glsl wc_bank_lift: keep the two in step.)
static float bank_lift(const Course& c, const At& A, float hw, float cap) {
    const float k = sstep(0.2f, 0.6f, A.surf - c.pts[size_t(A.last)].z);
    if (k <= 0.0f) return -1e9f;
    const float top = A.surf + 0.15f - 0.5f * (std::max)(A.dist - wet_reach(A, hw) - 1.0f, 0.0f);      // (flat for 1 m past the reach: the ground grid is up to 1 m - bilinear between the bank and the land the edge sank under the water)
    return (std::min)(cap, top) - (1.0f - k) * 1.0f;      // (fading: sunk a metre - under the land)
}
// THE CARVE RUNS OUT INTO THE LAND (2026-11-27, the owner's "a clear cut in the mountain"): the
// valley's side rose about 1 m a metre to some 37 m over the water at the carve's reach (kBoxPad,
// 40 m), and there the carve simply stopped - wherever the land stood higher than that within
// 40 m it was cut down to the side's height and stood up again, sheer, along a line 40 m from the
// course (a 20 m wall west of the old spring, where the course crossed a spur). Now the side
// climbs ever faster from 24 m out (as wm_river's rim), and over the last 6 m the carve fades to
// the land itself: the ground is continuous at the reach whatever the land does there.
// (water_course.glsl wc_stream_carve: the same.)
static float rim_rise(float e) { const float r = (std::max)(e - 24.0f, 0.0f); return 0.25f * r * r; }
static float reach_fade(float dist) { return sstep(kBoxPad - 6.0f, kBoxPad, dist); }
// THE VALLEY'S SIDE IS OF ONE PIECE (2026-12-29, a black crack down the hillside inside a bend of the brook by the castle):
// past the water's reach the side was shaped by the ONE segment that holds the point, and up the slope inside a bend that
// segment - its bank's width and depth - changes from one place of the course to another a few metres on: a step of
// up to 0.9 m, straight up the slope. There all the segments about as near count, by how much further they are; the
// span grows with the distance from the water. Within the water's reach nothing changes; the
// level the side stands on goes over to the points' own a few metres up (falls make no steps in the side). (water_course.glsl wc_blend_side: keep
// the two in step - the drawn ground is the shader's carve plus what the height grid differs from the CPU's.)
// Returns the distance to the nearest point of the course, for the side's end.
static float blend_side(const Course& c, glm::vec2 wp, At& A, float& hw) {
    if (A.key <= 0.0f) return A.dist;
    const float span = 1.2f + 0.3f * A.key;
    glm::vec4 sum(0.0f);
    float ws = 0.0f, dmin = A.dist, tight = 0.0f;
    const int nruns = c.runs.empty() ? 1 : int(c.runs.size());
    for (int ri = 0; ri < nruns; ++ri) {
        const Run R = c.runs.empty() ? run_of(c, 0) : c.runs[size_t(ri)];
        if (R.big() || wp.x < R.bb.x || wp.y < R.bb.y || wp.x > R.bb.z || wp.y > R.bb.w) continue;
        const float inv_n = 1.0f / float((std::max)(R.last - R.first, 1));
        for (int k = R.first; k < R.last; ++k) {
            if ((k - R.first) % kSegsPerBox == 0) {
                const glm::vec4 B = c.box[size_t(R.box0 + (k - R.first) / kSegsPerBox)];
                if (wp.x < B.x || wp.y < B.y || wp.x > B.z || wp.y > B.w) { k += kSegsPerBox - 1; continue; }
            }
            const glm::vec4 P = c.pts[size_t(k)], Q = c.pts[size_t(k) + 1];
            const glm::vec2 a(P), ab = glm::vec2(Q) - a;
            const float u = std::clamp(glm::dot(wp - a, ab) / (std::max)(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            const float d = glm::distance(wp, a + ab * u), half = glm::mix(std::abs(P.w), std::abs(Q.w), u);
            const float key = d - (half + 1.18f * glm::mix(R.depth0, R.depth1, (float(k - R.first) + u) * inv_n) + 0.35f);      // (at()'s)
            dmin = (std::min)(dmin, d);
            const float w = 1.0f - sstep(0.0f, span, key - A.key);
            if (w <= 0.0f) continue;
            const float lat = glm::dot(wp - a, glm::vec2(-ab.y, ab.x)) / (std::max)(glm::length(ab), 1e-4f);
            const float q = (float(k) + u) * 0.7f;
            const float bank = half * (0.85f + 0.4f * glm::mix(n1(q), n1(q + 37.0f), sstep(-2.5f, 2.5f, lat)));      // (bank_hw's; round the course's ends the two sides meet)
            sum += w * glm::vec4(d, bank, glm::mix(depth_pt(c, R, k), depth_pt(c, R, k + 1), u), glm::mix(P.z, Q.z, u));
            tight += w * shape_of(R, float(k) + u, half, 0.0f).x;      // (how narrow it is there: a cleft's wall is metres higher than the side beside it)
            ws += w;
        }
    }
    if (ws <= 0.0f) return dmin;
    sum /= ws;
    const float in = sstep(0.0f, 0.6f, A.key);
    A.dist = glm::mix(A.dist, sum.x, in);
    hw = glm::mix(hw, sum.y, in);
    A.depth = glm::mix(A.depth, sum.z, in);
    A.tight = glm::mix(A.tight, tight / ws, in);
    A.surf = glm::mix(A.surf, sum.w, sstep(0.5f, 6.0f, A.key));
    return dmin;
}
float carve(const Course& c, float h, glm::vec2 wp) {
    At A = at(c, wp);
    if (!A.on) return h;
    if (A.big) return river_carve(c, A, h, wp);
    float hw = bank_hw(A);
    const float from = blend_side(c, wp, A, hw);
    const float e = (std::max)(A.dist - hw, 0.0f);
    const float bed = A.surf - A.depth * (1.0f - 0.35f * sstep(0.5f, 1.0f, A.dist / (std::max)(hw, 0.1f)));
    float cap = bed + e * 0.55f + (std::max)(e - 2.5f, 0.0f) * 0.45f + rim_rise(e);
    // (a narrow passage: the sides stand up out of the water at 60 degrees, some 6 m of them; a flat: bars over the bed. water_course.glsl, the same)
    if (A.tight > 0.0f) cap += A.tight * std::clamp(1.2f * (e - 0.5f - 1.6f * n2(0.30f * wp.x, 0.30f * wp.y)), 0.0f, 4.5f + 2.0f * n2(0.09f * wp.x + 80.0f, 0.09f * wp.y));      // (by the place, not by the segment: no step where one hands over to the next)
    const float kr = std::clamp(2.0f * ((std::min)(cap, h) - A.surf), 0.0f, 4.0f - 2.6f * A.tight);
    float r = (std::min)(cap, h);
    if (kr >= 1e-4f) {
        const float t = std::clamp(0.5f + 0.5f * (cap - h) / kr, 0.0f, 1.0f);
        r = glm::mix(cap, h, t) - kr * t * (1.0f - t);
    }
    if (A.broad > 0.0f && e < 5.0f) r = (std::max)(r, A.surf + brook_flat(A) - 0.14f * e);
    // THE BANK BETWEEN TWO REACHES (2026-11-28; water_course.glsl wc_stream_carve, the same): where the
    // course doubles back and two reaches more than 35 cm apart in level lie side by side, a narrow
    // bank just over the higher water - the two surfaces met in a straight line, a sliver of water
    // standing between them
    if (A.seam < 1.6f && std::abs(A.surf1 - A.surf2) > 0.35f)
        r = (std::max)(r, glm::mix(r, (std::max)(A.surf1, A.surf2) + 0.2f, (1.0f - sstep(0.7f, 1.6f, A.seam)) * sstep(0.35f, 0.6f, std::abs(A.surf1 - A.surf2))));
    return glm::mix((std::max)(r, bank_lift(c, A, hw, cap)), h, reach_fade(from));
}

int clear_fall_beds(const Course& st, std::vector<float>& heights, int stride, glm::vec2 origin, float cell) {
    if (stride < 2 || heights.size() < size_t(stride) * stride || !(cell > 0.f)) return 0;
    int adjusted = 0;
    // The one-metre cells can bridge a nearly vertical drop. Test the
    // reconstructed bed inside the channel at quarter-cell intervals.
    // Record only the largest clearance deficit at each corner and
    // leave the reference heights intact so rendering sees the cut too.
    for (int k = 1; k < int(st.pts.size()); ++k) {
        const glm::vec4 f = st.pts[size_t(k)];
        if (f.w >= 0.f || st.pts[size_t(k-1)].z - f.z < 1.f || !joined(st, k-1)) continue;
        const int radius = int(std::ceil((std::abs(f.w) + 5.f) / cell));
        const int x0 = std::max(0, int((f.x - origin.x) / cell) - radius);
        const int z0 = std::max(0, int((f.y - origin.y) / cell) - radius);
        const int x1 = std::min(stride-1, x0 + radius*2 + 1);
        const int z1 = std::min(stride-1, z0 + radius*2 + 1);
        if (x1 <= x0 || z1 <= z0) continue;
        const int side = x1-x0+1;
        std::vector<float> cut(size_t(side) * size_t(z1-z0+1), 0.f);
        for (int z=z0; z<z1; ++z) for (int x=x0; x<x1; ++x) {
            const size_t i = size_t(z)*stride+x;
            float deficit = 0.f;
            for (int b=1; b<=3; ++b) for (int a=1; a<=3; ++a) {
                const float u = .25f*a, v = .25f*b;
                const glm::vec2 p(origin.x+(float(x)+u)*cell, origin.y+(float(z)+v)*cell);
                const auto water = at(st,p);
                if (!water.on || water.dist > water.half_w || std::abs(water.seg-float(k)) > 1.05f) continue;
                const float y = glm::mix(glm::mix(heights[i], heights[i+1], u),
                                         glm::mix(heights[i+stride], heights[i+stride+1], u), v);
                // (0.32 m, 2026-12-31: with 0.16 the ground's own relief let a fold of it through the sheet, a dark sliver)
                deficit = std::max(deficit, y-water.surf+.32f);
            }
            if (deficit <= .001f) continue;
            const size_t c = size_t(z-z0)*side+(x-x0);
            for (int offset : {0, 1, side, side+1}) cut[c+offset] = std::max(cut[c+offset], deficit);
        }
        for (int z=z0; z<=z1; ++z) for (int x=x0; x<=x1; ++x) {
            const float dy = cut[size_t(z-z0)*side+(x-x0)];
            if (dy <= 0.f) continue;
            const glm::vec2 p(origin.x+float(x)*cell, origin.y+float(z)*cell);
            const auto water = at(st,p);
            if (!water.on || water.dist > water.half_w) continue;
            heights[size_t(z)*stride+x] -= std::min(1.25f,dy);      // (0.8 m and the lip's own notches, 0.45: lip_dip)
            ++adjusted;
        }
    }
    return adjusted;
}

// ---- The streams -----------------------------------------------------------------------------
// Their guide lines are the level's data: levels/city/world/home.streams (the first, from the hillside east
// of the castle, and the small rivers that came after it - the file says where and why). Each is laid
// along the lowest ground near its guide line, with a slow sideways wander for its bends.
namespace { Course g_stream; }

const Course& stream(float) { return g_stream; }

std::vector<CourseDef> parse_courses(const std::string& text, std::string* err) {
    std::vector<CourseDef> out;
    size_t pos = 0;
    int line_no = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1; ++line_no;
        if (const size_t h = line.find('#'); h != std::string::npos) line.resize(h);
        char w[64] = { 0 };
        if (std::sscanf(line.c_str(), " %63s", w) != 1) continue;
        const std::string key = w;
        const char* rest = line.c_str() + line.find(key) + key.size();
        bool ok = true;
        if (key == "stream" || key == "river") {
            char nm[64] = { 0 };
            ok = std::sscanf(rest, " %63s", nm) == 1;
            if (ok) { out.emplace_back(); out.back().name = nm; }
        } else if (out.empty()) ok = false;
        else {
            CourseDef& D = out.back();
            float a = 0.0f, b = 0.0f, c = 0.0f;
            int n = 0;
            if (key == "point") { ok = std::sscanf(rest, "%f %f", &a, &b) == 2; if (ok) D.guide.push_back(glm::vec2(a, b)); }
            else if (key == "width") { ok = std::sscanf(rest, "%f %f", &a, &b) == 2 && a > 0.0f && b > 0.0f; if (ok) { D.hw0 = a; D.hw1 = b; } }
            else if (key == "depth") { ok = std::sscanf(rest, "%f %f", &a, &b) == 2 && a > 0.0f && b > 0.0f; if (ok) { D.depth0 = a; D.depth1 = b; } }
            else if (key == "wander") { ok = std::sscanf(rest, "%f %f %f", &a, &b, &c) == 3 && c > 0.5f; if (ok) { D.wander = a; D.wander_steep = b; D.wave = c; } }
            else if (key == "search") { ok = std::sscanf(rest, "%f", &a) == 1 && a >= 0.0f; if (ok) D.search = a; }
            else if (key == "points") { ok = std::sscanf(rest, "%d", &n) == 1 && n >= 2; if (ok) D.points = (std::min)(n, kMaxCoursePts - 8); }
            else if (key == "reach") { ok = std::sscanf(rest, "%f", &a) == 1 && a > kBoxPad; if (ok) D.reach = a; }
            else if (key == "shaped") { n = std::sscanf(rest, "%f %f", &a, &b); ok = n == 2 ? a > 0.0f && b > 0.0f : n < 1; if (ok) D.shaped = n == 2 ? glm::vec2(a, b) : glm::vec2(1.0f); }
            else if (key == "pools") { ok = std::sscanf(rest, "%f %f", &a, &b) == 2 && a >= 0.0f && b > a; if (ok) D.pools = glm::vec2(a, b); }
            else if (key == "at") {      // (a river's point: x z level half width [fall | boulders])
                float hw = 0.0f; char fall[16] = { 0 };
                const int got = std::sscanf(rest, "%f %f %f %f %15s", &a, &b, &c, &hw, fall);
                const bool falls = got == 5 && std::string(fall) == "fall", rocky = got == 5 && std::string(fall) == "boulders";
                ok = got >= 4 && hw > 0.0f && (got == 4 || falls || rocky) && (D.given.empty() || c <= D.given.back().z);
                if (ok) { D.given.push_back(glm::vec4(a, b, c, falls ? -hw : hw)); D.rocky.push_back(rocky ? 1 : 0); D.guide.push_back(glm::vec2(a, b)); if (D.given.size() == 1) D.hw0 = hw; D.hw1 = hw; }
            }
            else if (key == "falls") { ok = std::sscanf(rest, "%d", &n) == 1 && n >= 0; if (ok) D.falls = n; }
            else ok = false;
        }
        if (!ok && err) *err += "line " + std::to_string(line_no) + ": " + line + "\n";
    }
    // (a course needs two points of its guide line)
    out.erase(std::remove_if(out.begin(), out.end(), [&](const CourseDef& D) {
        if (D.guide.size() >= 2) return false;
        if (err) *err += "stream " + D.name + ": fewer than two points\n";
        return true; }), out.end());
    return out;
}

// A RIVER appended to c as the file gives it: no ground is asked.
static bool add_river(Course& c, const CourseDef& D) {
    const int n = int(D.given.size()), base = int(c.pts.size()), box0 = int(c.box.size());
    const int nbox = (n - 1 + kSegsPerBox - 1) / kSegsPerBox;
    if (n < 2 || base + n > kMaxPts || box0 + nbox > kMaxBoxes || int(c.runs.size()) >= kMaxCourses) {
        log::warnf("[stream] river %s: no room in the scene block (%d points before it) - left out", D.name.c_str(), base);
        return false;
    }
    c.pts.insert(c.pts.end(), D.given.begin(), D.given.end());
    c.rocky.resize(size_t(base), 0);
    c.rocky.insert(c.rocky.end(), D.rocky.begin(), D.rocky.end());
    Run R;
    if (D.shaped.x > 0.0f) R.shape = glm::vec4(D.shaped, 0.50f, 1.18f);
    R.pools = D.pools;
    R.first = base; R.last = base + n - 1; R.box0 = box0; R.nbox = nbox; R.depth0 = D.depth0; R.depth1 = D.depth1; R.reach = D.reach;
    R.bb = glm::vec4(1e9f, 1e9f, -1e9f, -1e9f);
    float len = 0.0f;
    for (int b = 0; b < nbox; ++b) {
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (int k = base + b * kSegsPerBox; k <= (std::min)(base + (b + 1) * kSegsPerBox, R.last); ++k) { lo = (glm::min)(lo, glm::vec2(c.pts[size_t(k)])); hi = (glm::max)(hi, glm::vec2(c.pts[size_t(k)])); }
        const glm::vec4 B(lo - glm::vec2(R.reach), hi + glm::vec2(R.reach));
        c.box.push_back(B);
        R.bb = glm::vec4((std::min)(R.bb.x, B.x), (std::min)(R.bb.y, B.y), (std::max)(R.bb.z, B.z), (std::max)(R.bb.w, B.w));
    }
    for (int i = base + 1; i <= R.last; ++i) len += glm::distance(glm::vec2(c.pts[size_t(i - 1)]), glm::vec2(c.pts[size_t(i)]));
    R.seg_m = len / float(n - 1);
    c.runs.push_back(R);
    log::infof("[stream] river %s: %d points, %.0f m, from (%.0f, %.1f, %.0f) to (%.0f, %.1f, %.0f)", D.name.c_str(), n, double(len), double(D.given.front().x), double(D.given.front().z),
               double(D.given.front().y), double(D.given.back().x), double(D.given.back().z), double(D.given.back().y));
    return true;
}

namespace {
struct RiverFile { Course c; std::string text; };
const RiverFile& river_file() {
    static const RiverFile F = [] {
        RiverFile f;
        std::ifstream in(res::where("asset:world/home.streams"), std::ios::binary);
        const std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        for (const CourseDef& D : parse_courses(all)) {
            if (D.given.empty()) continue;
            add_river(f.c, D);
            f.text += D.name + (D.shaped.x > 0.0f ? " shaped " + std::to_string(D.shaped.x) + " " + std::to_string(D.shaped.y) + " " : " ") + (D.pools.y > 0.0f ? "pools " + std::to_string(D.pools.x) + " " + std::to_string(D.pools.y) + " " : "") + std::to_string(D.reach) + " " + std::to_string(D.depth0) + " " + std::to_string(D.depth1);
            for (const glm::vec4& p : D.given) f.text += " " + std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.z) + " " + std::to_string(p.w);
        }
        f.c.ok = !f.c.runs.empty();
        return f;
    }();
    return F;
}
}  // namespace
const Course& rivers() { return river_file().c; }
const std::string& rivers_text() { return river_file().text; }

// One course laid out over the ground and appended to c (its points, boxes and run). `ci`: its place
// in the file, which seeds its noise (the first course's numbers are those of the one stream before).
static bool lay_course(Course& c, const CourseDef& D, int ci, float wl0, const std::function<float(float, float)>& ground_fn,
                       const std::function<float(float, float)>& level, const std::function<bool(float, float)>& keep) {
    float wl = wl0;      // (the level where the stream meets the river: set once its mouth is known, below)
    {
        // (2026-11-27, the owner's "make the river longer": it now rises ~150 m further up, in the
        //  gentle valley that comes down from the north-east (675, 88; about 105 m) to where it began)
        // (2026-11-27, the owner's "a clear cut in the mountain": from (590, 134) the course went on
        //  WEST, up over the spur to the old spring at (540, 148) and down its far side - the water,
        //  which only falls, ran level at the hollow's 79.6 m through ground up to 98 m, an 18 m
        //  trench whose 40 m carve sliced the 140 m hillside beside it into a 20 m wall. Now it
        //  follows the hollow's own valley straight south, the lowest ground of the height plan
        //  (VIBE_LOG_CUT grid): 80 m at (580, 160), 72 at (568, 184), 66 at (592, 208), into the old
        //  course at (586, 238).)
        //  (the guide line: levels/city/world/home.streams, `stream castle_brook`)
        const std::vector<glm::vec2>& C = D.guide;
        const int nc = int(C.size());
        // Catmull-Rom through the control points, as close as the scene block's points allow (about
        // every 5 - 6 m: the bends below are tighter than 8 m points could follow).
        float guide_len = 0.0f;
        for (int i = 0; i + 1 < nc; ++i) guide_len += glm::distance(C[i], C[i + 1]);
        const float spacing = (std::max)(4.0f, guide_len / float((std::max)(D.points, 2)));
        std::vector<glm::vec2> P;
        for (int i = 0; i + 1 < nc; ++i) {
            const glm::vec2 p0 = C[(std::max)(i - 1, 0)], p1 = C[i], p2 = C[i + 1], p3 = C[(std::min)(i + 2, nc - 1)];
            const int steps = (std::max)(1, int(std::round(glm::distance(p1, p2) / spacing)));
            for (int s = 0; s < steps; ++s) {
                const float t = float(s) / float(steps), t2 = t * t, t3 = t2 * t;
                P.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
            }
        }
        P.push_back(C[nc - 1]);
        // Its bends: along the guide line the stream takes the hollow of the ground - at every
        // point the lowest place within 14 m to either side, held to the previous point's choice
        // (momentum) and pulled toward a gentle S that grows where the slope is steep (a stream
        // does not run straight down the fall line: it swings across it). Smoothed twice.
        {
            const size_t n0 = P.size();
            std::vector<float> off(n0, 0.0f);
            float s = 0.0f, prev_o = 0.0f;
            for (size_t i = 1; i + 1 < n0; ++i) {
                s += glm::distance(P[i - 1], P[i]);
                const glm::vec2 d = glm::normalize(P[i + 1] - P[i - 1]), nrm(-d.y, d.x);
                const float steep = std::abs(ground_fn(P[i - 1].x, P[i - 1].y) - ground_fn(P[i + 1].x, P[i + 1].y)) / (std::max)(glm::distance(P[i - 1], P[i + 1]), 1.0f);
                // (2026-11-27, the owner's "make the river longer with some more bends": the S is tighter and
                //  wider - a 66 m wave with a 29 m one on it, 6.5 - 10 m either way - sought within 20 m and
                //  pulled to harder; it was a 163 m wave of 4 - 11 m within 14 m: the stream ran nearly straight)
                const float S = (D.wander + D.wander_steep * sstep(0.06f, 0.25f, steep)) * (std::sin(s / D.wave) + 0.3f * std::sin(s / (D.wave * (4.6f / 10.5f)) + 1.0f)) * sstep(0.0f, 25.0f, s) * (1.0f - sstep(guide_len - 30.0f, guide_len - 8.0f, s));      // (straight into the confluence)
                float best = 1e9f, bo = 0.0f;
                for (float o = -D.search; o <= D.search; o += 1.0f) {
                    const glm::vec2 q = P[i] + nrm * o;
                    const float score = ground_fn(q.x, q.y) + 0.05f * (o - S) * (o - S) + 0.015f * (o - prev_o) * (o - prev_o);
                    if (score < best) { best = score; bo = o; }
                }
                off[i] = bo; prev_o = bo;
            }
            for (int pass = 0; pass < 1; ++pass) {
                std::vector<float> o2 = off;
                for (size_t i = 1; i + 1 < n0; ++i) o2[i] = 0.25f * off[i - 1] + 0.5f * off[i] + 0.25f * off[i + 1];
                off = o2;
            }
            std::vector<glm::vec2> Q = P;
            for (size_t i = 1; i + 1 < n0; ++i) {
                const glm::vec2 d = glm::normalize(P[i + 1] - P[i - 1]), nrm(-d.y, d.x);
                Q[i] = P[i] + nrm * off[i];
            }
            P = Q;
        }
        // On into the river: on along the last direction until well inside the river's channel.
        {
            const glm::vec2 d = glm::normalize(P.back() - P[P.size() - 2]);
            glm::vec2 q = P.back();
            for (int i = 0; i < 12 && world_river_distance(q.x, q.y) > -4.0f; ++i) { q += d * 4.0f; }
            P.push_back(q);
        }
        if (int(P.size()) > kMaxCoursePts) P.resize(size_t(kMaxCoursePts));
        if (level) wl = level(P.back().x, P.back().y);
        const int n = int(P.size());
        auto ground = [&](glm::vec2 p) { return ground_fn(p.x, p.y); };
        // The profile. Where the ground is steep (> ~8 %) the water FOLLOWS ITS BED - one sloped
        // sheet a few tens of cm deep (the reference game's rule: a rapid or a fall is the same
        // water tilted, running faster); its depth is in water_course.h depth_at. Where the
        // ground is gentle: runs that fall up to 6 %, pools, and small steps (0.3 - 1 m) where a
        // run is not enough. At most two real falls (2 - 3 m), only at a natural ledge (the ground
        // dropping more than 2 m within one segment between gentler stretches). The width
        // wanders (0.75 - 1.25 x), wider in the pool above a step, narrower below it. w < 0 marks
        // a point that ends a step.
        float prev = 1e9f;
        int falls = 0, big_falls = 0; float fall_max = 0.0f;
        std::vector<bool> stepped(size_t(n), false);
        std::vector<float> S(size_t(n), wl), HW(size_t(n), 1.0f), G(size_t(n), 0.0f);
        // ITS REACHES (2026-12-31, the owner: "also do this at the smaller rivers"): here and there a cleft where the hillside is steep, a flat of
        // cobbles where the valley is level, a stretch with blocks along both banks; its own quiet self between them. Where they come goes
        // by the ground's fall and the place's hash, never where a road, a trail or a building is near (`keep`).
        std::vector<float> wide(size_t(n), 0.0f);      // (0: its own width)
        std::vector<uint8_t> rocky(size_t(n), 0);
        if (D.shaped.x > 0.0f) {
            int last = 0;
            std::string told;
            for (int i = 4; i + 9 < n;) {
                const int id = 40000 + 512 * ci + 4 * i;
                const float u = h1(id), fall = (ground(P[size_t(i)]) - ground(P[size_t(i) + 5])) / (std::max)(glm::distance(P[size_t(i)], P[size_t(i) + 5]), 1.0f);
                const float w0 = glm::mix(D.hw0, D.hw1, float(i) / float(n - 1));
                int kind = 0;      // (1 a narrow passage, 2 a flat, 3 blocks)
                if (fall > 0.10f) kind = u < 0.45f && w0 > 2.5f ? 1 : u < 0.92f ? 3 : 0;
                else kind = u < 0.50f ? 2 : u < 0.88f ? 3 : 0;
                if (kind == last) kind = kind == 3 ? 0 : 3;
                const int len = (kind == 1 ? 6 : kind == 2 ? 5 : 4) + int(4.0f * h1(id + 1)), e = (std::min)(i + len, n - 5);
                bool free = e - i >= 3;
                for (int j = i - 1; j <= e + 1 && free && keep; ++j) free = !keep(P[size_t(j)].x, P[size_t(j)].y);
                if (!free) { ++i; last = 0; continue; }
                for (int j = i; j <= e; ++j) {
                    const int end = (std::min)(j - i, e - j);
                    if (kind == 1) wide[size_t(j)] = end == 0 ? 0.60f : end == 1 ? 0.50f : 0.36f + 0.05f * h1(id + 2 + j);
                    if (kind == 2) wide[size_t(j)] = end == 0 ? 1.45f : 2.05f + 0.25f * h1(id + 2 + j);
                    if (kind == 3) rocky[size_t(j)] = 1;
                }
                if (kind) told += (told.empty() ? "" : ", ") + std::string(kind == 1 ? "narrow" : kind == 2 ? "flat" : "blocks") + " " + std::to_string(i) + "-" + std::to_string(e);
                last = kind;
                i = e + 2 + int(3.0f * h1(id + 3));
            }
            log::infof("[stream] %s, its reaches by points: %s", D.name.c_str(), told.empty() ? "none" : told.c_str());
        }
        for (int i = 0; i < n; ++i) {
            const float f = float(i) / float(n - 1);
            // (2026-11-26: 1.5 x wider along its whole course, the owner's "a little wider" - it was
            //  4 - 5 m across at the rapid; everything else - the carve, the reach, the boulders, the
            //  solver's bed, the grass's clearance - follows the half widths)
            HW[size_t(i)] = glm::mix(D.hw0, D.hw1, f) * (0.75f + 0.5f * n1(float(i) * 0.43f + 11.0f + 97.0f * float(ci)));
            if (wide[size_t(i)] > 0.0f) HW[size_t(i)] = glm::mix(D.hw0, D.hw1, f) * wide[size_t(i)];
            const float hw = HW[size_t(i)];
            const glm::vec2 d = glm::normalize(P[(std::min)(i + 1, n - 1)] - P[(std::max)(i - 1, 0)]), nrm(-d.y, d.x);
            float gmin = 1e9f;
            // (across the banks and 4 m up and down the course: between two points the ground beside a
            //  bend can lie lower than at either - the water stood above it there, a floating sheet)
            for (float a : { -4.0f, 0.0f, 4.0f })
                for (float o : { -(hw + 9.0f), -(hw + 6.0f), -(hw + 3.0f), -(hw + 1.0f), -hw * 0.5f, 0.0f, hw * 0.5f, hw + 1.0f, hw + 3.0f, hw + 6.0f, hw + 9.0f })
                    gmin = (std::min)(gmin, ground(P[size_t(i)] + d * a + nrm * o));
            G[size_t(i)] = gmin;
        }
        for (int i = 1; i + 1 < n; ++i) G[size_t(i)] = (std::min)(G[size_t(i)], 0.25f * G[size_t(i - 1)] + 0.5f * G[size_t(i)] + 0.25f * G[size_t(i + 1)]);
        for (int i = 0; i < n; ++i) {
            const float g = G[size_t(i)];
            float s;
            if (i == 0) s = g - 0.6f;
            else {
                const float L = (std::max)(glm::distance(P[size_t(i - 1)], P[size_t(i)]), 1.0f);
                const float gs = (G[size_t(i - 1)] - g) / L;                          // the ground's fall here
                const float gs_next = i + 1 < n ? (g - G[size_t(i + 1)]) / (std::max)(glm::distance(P[size_t(i)], P[size_t(i + 1)]), 1.0f) : 0.0f;
                if (gs > 0.25f && G[size_t(i - 1)] - g > 2.0f && gs_next < 0.12f && big_falls < D.falls && prev - (g - 0.15f) > 1.8f) {
                    // a ledge: a real fall
                    s = (std::max)(prev - (std::min)(prev - (g - 0.15f), 3.0f), wl);
                    stepped[size_t(i)] = true; ++big_falls;
                } else if (gs > 0.08f) {
                    s = (std::min)(prev, g - 0.12f);                                    // the sheet: the bed lifted
                } else {
                    const float req = g - 0.6f;
                    s = prev - (std::min)(0.06f * L, (std::max)(prev - req, 0.0f));      // the run
                    if (s > req + 0.02f) {                                                // not enough: a small step
                        const uint32_t hh = uint32_t(i) * 2654435761u ^ (0x5EA11u + uint32_t(ci) * 0x9E37u);
                        const float r2 = float((hh >> 4) & 0xFFF) / 4095.0f;
                        s = prev - (std::min)((std::max)(0.3f + 0.7f * r2, prev - req), 1.0f);
                        stepped[size_t(i)] = prev - s > 0.05f;
                    }
                }
                s = (std::max)(s, wl);
            }
            if (i >= n - 2) { s = wl; stepped[size_t(i)] = false; }          // (the confluence: the river's level, no step)
            if (stepped[size_t(i)]) {
                ++falls; fall_max = (std::max)(fall_max, prev - s);
                if (prev - s > 1.0f) {      // (where the waterfalls are: test views, VIBE_TEST_AT_STREAM)
                    float al = 0.0f; for (int j = 1; j <= i; ++j) al += glm::distance(P[size_t(j - 1)], P[size_t(j)]);
                    log::infof("[stream] %s: a fall of %.1f m at point %d, %.0f m down the course (%.0f, %.0f)", D.name.c_str(), double(prev - s), i, double(al), double(P[size_t(i)].x), double(P[size_t(i)].y));
                }
            }
            prev = s;
            S[size_t(i)] = s;
        }
        if (std::getenv("VIBE_LOG_STREAM"))
            for (int i = 0; i < n; ++i)
                log::infof("[stream] %s point %3d (%.0f, %.0f): lowest ground round it %.2f, centre %.2f, water %.2f", D.name.c_str(), i, double(P[size_t(i)].x), double(P[size_t(i)].y), double(G[size_t(i)]), double(ground(P[size_t(i)])), double(S[size_t(i)]));
        // (it must fit the scene block with the courses before it)
        const int base = int(c.pts.size()), box0 = int(c.box.size());
        const int nbox = (n - 1 + kSegsPerBox - 1) / kSegsPerBox;
        if (n < 2 || base + n > kMaxPts || box0 + nbox > kMaxBoxes || int(c.runs.size()) >= kMaxCourses) {
            log::infof("[stream] %s: no room in the scene block (%d points, %d boxes, %zu courses before it) - left out", D.name.c_str(), base, box0, c.runs.size());
            return false;
        }
        for (int i = 0; i < n; ++i) {
            float hw = HW[size_t(i)];
            if (i + 1 < n && stepped[size_t(i + 1)] && wide[size_t(i)] <= 0.0f) hw *= 1.3f;              // (the pool above a step)
            if (stepped[size_t(i)] && wide[size_t(i)] <= 0.0f) hw *= 0.8f;                               // (the chute below it)
            c.pts.push_back(glm::vec4(P[size_t(i)], S[size_t(i)], stepped[size_t(i)] ? -hw : hw));
        }
        c.rocky.resize(size_t(base), 0);
        c.rocky.insert(c.rocky.end(), rocky.begin(), rocky.end());
        Run R;
        R.first = base; R.last = base + n - 1; R.box0 = box0; R.nbox = nbox; R.depth0 = D.depth0; R.depth1 = D.depth1;
        if (D.shaped.x > 0.0f) R.shape = glm::vec4(D.hw0, D.hw1, 0.42f, 1.75f);
        R.bb = glm::vec4(1e9f, 1e9f, -1e9f, -1e9f);
        for (int b = 0; b < nbox; ++b) {
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (int k = base + b * kSegsPerBox; k <= (std::min)(base + (b + 1) * kSegsPerBox, R.last); ++k) { lo = (glm::min)(lo, glm::vec2(c.pts[size_t(k)])); hi = (glm::max)(hi, glm::vec2(c.pts[size_t(k)])); }
            const glm::vec4 B(lo - glm::vec2(kBoxPad), hi + glm::vec2(kBoxPad));
            c.box.push_back(B);
            R.bb = glm::vec4((std::min)(R.bb.x, B.x), (std::min)(R.bb.y, B.y), (std::max)(R.bb.z, B.z), (std::max)(R.bb.w, B.w));
        }
        c.runs.push_back(R);
        float len = 0.0f;
        for (int i = base + 1; i <= R.last; ++i) len += glm::distance(glm::vec2(c.pts[size_t(i - 1)]), glm::vec2(c.pts[size_t(i)]));
        log::infof("[stream] %s: %d points, %.0f m, from (%.0f, %.1f, %.0f) to (%.0f, %.1f, %.0f), %d steps (highest %.1f m)", D.name.c_str(), n, double(len),
                   double(c.pts[size_t(base)].x), double(c.pts[size_t(base)].z), double(c.pts[size_t(base)].y), double(c.pts.back().x), double(c.pts.back().z), double(c.pts.back().y), falls, double(fall_max));
    }
    return true;
}

void build_streams(const std::vector<CourseDef>& defs, float wl0, const std::function<float(float, float)>& ground_fn, const std::function<float(float, float)>& level, const std::function<bool(float, float)>& keep) {
    Course& c = g_stream;
    c = Course{};
    t_building = true;      // (the ground formula carves no stream while they are laid out over it)
    for (size_t i = 0; i < defs.size(); ++i) { if (defs[i].given.empty()) lay_course(c, defs[i], int(i), wl0, ground_fn, level, keep); else add_river(c, defs[i]); }
    t_building = false;
    if (!c.runs.empty()) { c.depth0 = c.runs[0].depth0; c.depth1 = c.runs[0].depth1; }
    c.ok = !c.runs.empty();
}

float carve_stream(float h, glm::vec2 wp, float wl) {
    if (t_building) return h;
    if (!globe::current().home) return h;
    return carve(stream(wl), h, wp);
}

float stream_surface(glm::vec2 wp, float wl) {
    if (t_building || !globe::current().home) return -1e9f;
    const At A = at(stream(wl), wp);
    // Past the reach the surface sinks 1 m per metre for 1.5 m (water_course.glsl wc_stream_surface,
    // keep in step): the water ends where it meets the ground, through the 8 cm depth fade, not in
    // a straight cut along the reach over land at about the surface height.
    const float over = A.on ? A.dist - wet_reach(A) : 1e9f;
    if (over > 1.5f) return -1e9f;
    return A.surf - (std::max)(over, 0.0f);
}

// The current's speed (m/s) at A - the water shader's (terrain_rm_main_water.glsl, the stream's
// speed): the reference game's rule, 0.75 m/s on the level + 3 x the sine of the surface's fall -
// a step's own slope on its face, else the runs' slope smoothed across the points -, slower
// toward the banks.
float flow_speed(const At& A) {
    const float sl = A.drop > 0.01f ? A.slope : A.sslope;
    const float sn = sl / std::sqrt(1.0f + sl * sl);
    return (std::min)((A.big ? kRiverPace + 0.9f * A.tight + 0.35f * A.broad - 0.55f * A.pool : 0.75f + 0.6f * A.tight + 0.4f * A.broad) + 3.0f * sn, 4.5f) * (1.0f - 0.5f * sstep(0.4f, 1.0f, A.dist / (std::max)(A.half_w, 0.1f)));
}

glm::vec2 stream_flow(glm::vec2 wp, float wl) {
    if (t_building || !globe::current().home) return glm::vec2(0.0f);
    const At A = at(stream(wl), wp);
    if (!A.on || A.dist > wet_reach(A)) return glm::vec2(0.0f);
    return A.dir * flow_speed(A);
}

float stream_distance(glm::vec2 wp, float wl) {
    if (t_building || !globe::current().home) return 1e9f;
    const At A = at(stream(wl), wp);
    return A.on ? A.dist - (wet_reach(A) + 0.1f) : 1e9f;
}
float stream_room(glm::vec2 wp, float wl) {
    const float d = stream_distance(wp, wl);
    if (d <= 0.0f || d > 10.0f) return d;
    const At A = at(stream(wl), wp);
    return A.on ? d - 8.0f * A.rocky * std::clamp(A.half_w / 20.0f, 0.2f, 1.0f) : d;
}

}  // namespace vibe::wc

namespace vibe::wc {
// The point `along` metres down the course and `side` metres across it (left of the flow > 0),
// and the water's surface there (the test hook VIBE_TEST_AT_STREAM, game_loop.cpp).
bool point_along(const Course& c, float along, float side, glm::vec2& p, float& surf, int course) {
    if (!c.ok || c.pts.size() < 2) return false;
    if (!c.runs.empty() && (course < 0 || course >= int(c.runs.size()))) return false;
    const Run R = c.runs.empty() ? run_of(c, 0) : c.runs[size_t(course)];
    float cum = 0.0f;
    for (int k = R.first; k < R.last; ++k) {
        const glm::vec2 a(c.pts[size_t(k)].x, c.pts[size_t(k)].y), b(c.pts[size_t(k) + 1].x, c.pts[size_t(k) + 1].y);
        const float L = glm::distance(a, b);
        if (cum + L >= along || k + 1 == R.last) {
            const float u = std::clamp((along - cum) / (std::max)(L, 1e-3f), 0.0f, 1.0f);
            const glm::vec2 d = (b - a) / (std::max)(L, 1e-3f);
            p = glm::mix(a, b, u) + glm::vec2(-d.y, d.x) * side;
            float sl = 0.0f;
            surf = seg_surface(c, R, k, u, L, side, sl, &p);
            return true;
        }
        cum += L;
    }
    return false;
}
}  // namespace vibe::wc
