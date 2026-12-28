// THE CLIFF WALLS: steep ground round the camera covered with rock-wall pieces (see
// rock_formations.h, "the cliff walls"). The pieces are the cliff kit
// (tools/rocks/make_formations.py --set cliffs -> assets/cliffs/cliffs.rockf, a third kit after
// the rock kit and the shore kit): 24 walls in four kinds of rock (layered sandstone, blocky
// granite, fractured slate, rounded weathered rock), three sizes, two shapes each - every one
// built round the plane of a 65-degree slope, its relief going back into that plane along all
// four edges, so pieces laid over and beside each other meet without a step.
//
// THE RULE, per 64 m cell, from the ground as it is drawn (no state; the same on every PC):
//   1. the ground's height every 2 m over the cell and 16 m round it; a sample is STEEP where
//      its slope is over 55 degrees (VIBE_CLIFF_SLOPE=<degrees>) and it is above the water;
//   2. the steep samples are joined into FACES (8-neighbours); a face of under 12 samples (about
//      50 m2) is a small steep spot, not a cliff - it gets nothing (no lone islands);
//   3. the steep samples of the cell in an order by hash of their place; at the first one not yet
//      covered the face is MEASURED: up and down its fall line while it stays steep (its drop
//      and the point half way down it) and along its contour (its width). The piece is chosen by
//      that size: the largest whose height, scaled 0.65 - 1.4, spans the drop and whose width
//      the face holds; it is laid with the middle of its plane at the face's middle (a face
//      taller than any piece: at the sample), its kind of rock by the 384 m region it lies in;
//   4. a piece is laid on the slope: its front down the fall line (yaw, +-7 degrees by hash),
//      tilted from its own 65 degrees to the ground's by up to 15 degrees; then the ground is
//      read at 5 x 5 points of its plane - it is let down until no point of its edge stands
//      more than 0.3 m out of the ground (its edges lie in the plane: what stands out is its
//      relief), and it FITS when its middle is then not buried by more than half its relief,
//      nor standing off the ground, and the block behind it stays in the hill (else smaller);
//   5. every steep sample the piece's face lies over is covered; on to the next;
//   6. THE GAPS: steep samples still bare after that get small pieces (at the sample, then a
//      metre or two beside it, size 0.9 then 0.7, a little more lenient about standing off), so
//      no bare ground shows between the walls of a face.
// Nothing stands where the caller says no (roads, buildings, the castle, the station: Env::
// blocked), under water, or on top of a fixed formation.
// Nearby cells stream first. Distant cells share one worker job and one
// copy of the world's keep-out boxes. The main thread assigns the results
// to stable slots until the camera is beyond their release distance.
// The engine draws, traces and collides with the slots as with the fixed list.
#include "engine/stream_director.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/water_course.h"
#include "engine/jobs.h"
#include "engine/highway.h"
#include "engine/vk_engine/rock_sandstone.h"
#include "engine/sea_cliffs.h"
#include "engine/bruna_vent.h"
#include "engine/headland_assets.h"
#include "engine/rock_lod.h"
#include "engine/log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <unordered_map>

namespace vibe::rockf {

namespace {

constexpr float kCell = 64.0f, kGrid = 2.0f;
constexpr float kLoad = rock_lod::wall_load(false), kHeadlandLoad = rock_lod::wall_load(true);
constexpr float kLeanTan = 0.46630766f;                 // tan 25 degrees: the pieces' plane leans back this much (make_formations.py CLIFF_TL)
constexpr float kNominal = 1.1344640f;                   // 65 degrees: the slope a piece is made for
constexpr float kMaxTilt = 0.2617994f;                   // 15 degrees
constexpr size_t kMaxSlots = 3400;
constexpr int kPerCell = 140;
constexpr int kMargin = 8;                               // samples read round the cell (16 m) so a face across its border is measured whole
constexpr int kMinFace = 16;                             // a face of fewer steep samples gets no walls

int g_base = -1;
std::vector<int> g_scree[2];                              // the rock kit's large and medium boulders: scree at the foot of a tall face
struct Shape { int piece = -1; float W = 1.0f, H = 1.0f, D = 1.0f, rel = 1.0f; bool cut = false; };   // D: the block behind the plane
enum Kind { kVert = 0, kCol = 1, kDipL = 2, kDipR = 3, kMass = 4, kLayer = 5, kCoast, kCut, kKinds };
std::vector<Shape> g_shapes[kKinds][3];                       // kind of wall (Kind) x size
std::vector<Inst> g_slots;
std::vector<uint32_t> g_gen;
std::vector<uint32_t> g_free;
std::unordered_map<uint64_t, std::vector<uint32_t>> g_cells;
size_t g_live = 0;

struct CellOut { std::vector<Inst> walls; size_t steep = 0; double ms = 0.0; int why[8] = {}; };
struct Request { int cx, cz; };
struct Job {
    bool live = false, stale = false;
    std::vector<Request> cells;
    std::future<std::vector<CellOut>> fut;
};
// A cell denied slots at long range must be reconsidered as it approaches.
std::unordered_map<uint64_t, float> g_deferred;
glm::vec2 g_settled(1e9f);
glm::vec4 g_settled_second(0.0f);      // (the next shot's eye it was settled with)
Job g_job;
bool g_dropped = false;                                   // (cliff_ground_changed gave cells up: the slots changed)

uint32_t hash_u(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
float h01(uint32_t h) { return float(h >> 8) / 16777216.0f; }

// THE STRUCTURE FIELD - the CPU twin of shaders/rock_structure.glsl (keep the two in step): per
// region of rock (~600 m cells, their borders bent by a slow noise) the bedding's strike and dip
// and how massive the rock is.
float rs_fract(float x) { return x - std::floor(x); }
float rs_h21(glm::vec2 p) {
    glm::vec3 p3(rs_fract(p.x * 0.1031f), rs_fract(p.y * 0.1031f), rs_fract(p.x * 0.1031f));
    const float d = p3.x * (p3.y + 33.33f) + p3.y * (p3.z + 33.33f) + p3.z * (p3.x + 33.33f);
    p3 += glm::vec3(d);
    return rs_fract((p3.x + p3.y) * p3.z);
}
float rs_vn(glm::vec2 p) {
    const glm::vec2 i(std::floor(p.x), std::floor(p.y));
    glm::vec2 f = p - i;
    f = f * f * (3.0f - 2.0f * f);
    const float a = rs_h21(i), b = rs_h21(i + glm::vec2(1, 0)), c = rs_h21(i + glm::vec2(0, 1)), d = rs_h21(i + glm::vec2(1, 1));
    return glm::mix(glm::mix(a, b, f.x), glm::mix(c, d, f.x), f.y);
}

// THE KIND OF WALL for a face: the region's beds as they cross this face (their trace's angle
// from the level on the face, in the piece's own axes - make_formations.py's `rake`) and how
// massive the rock is: upright grain -> ribs and buttresses (vert) or jointed pillars (col,
// massive); 20 - 62 degrees -> tilted strata running down to the left (dipl) or right (dipr);
// beds near level on the face (it runs along the strike) -> massive rounded rock with fracture
// lines (mass) - never shelves of level slabs.
int kind_at(glm::vec3 p, glm::vec2 down, float angle) {
    const glm::vec3 F = structure_at(p.x, p.z);
    const glm::vec3 nb(std::sin(F.y) * std::cos(F.x), std::cos(F.y), std::sin(F.y) * std::sin(F.x));
    const glm::vec3 nf(down.x * std::sin(angle), std::cos(angle), down.y * std::sin(angle));        // (the face's outward normal)
    const float yaw = std::atan2(down.x, down.y);
    const glm::vec3 e1(std::cos(yaw), 0.0f, -std::sin(yaw));                                         // (the piece's own x on the face)
    const glm::vec3 e2 = glm::normalize(glm::cross(nf, e1)) * (glm::cross(nf, e1).y >= 0.0f ? 1.0f : -1.0f);   // (up the face)
    glm::vec3 T = glm::cross(nb, nf);
    const float tl = glm::length(T);
    if (tl < 0.2f) return F.z > 0.5f ? kCol : kMass;                                                 // (the beds lie along the face)
    T /= tl;
    float rake = glm::degrees(std::atan2(-glm::dot(T, e2), glm::dot(T, e1)));                         // (make_formations.py: the trace (cos, -sin))
    if (rake > 90.0f) rake -= 180.0f;
    if (rake <= -90.0f) rake += 180.0f;
    const float ar = std::abs(rake);
    if (ar >= 62.0f) return F.z > 0.5f ? kCol : kVert;
    if (ar >= 20.0f) return F.z > 0.5f ? kCol : (rake > 0.0f ? kDipR : kDipL);
    return kMass;
}

// THE KIND BY THE FACE'S HEIGHT (2026-11-28, the owner on a river bank: "super spiky rocks, like the
// tail of a dinosaur - make realistic formations, layers on top of each other, not sticking out so
// much"). A low face - a bank, a road cut - is spanned by one piece; upright ribs and jointed pillars
// laid side by side along it stood as a row of teeth. Below 14 m the layered beds (kLayer: near-level,
// wider than tall, low relief); below 24 m no upright grain - the tilted strata, or the layers where the
// rock is massive. The upright kinds are kept for the tall faces of the mountains. (`drop` < 0: not
// measured - the gap pass's small pieces: never upright ones.)
// HIGH ON A MOUNTAIN (`high`, 2026-12-23) the layers are not used: laid on a long slope only their shelves' edges came out of
// it, a ladder of level slats in the snow. Massive rock with fracture lines stands there instead.
constexpr float kHighRock = 220.0f;      // m
int kind_for_face(int geo, float drop, uint32_t h, bool high) {
    if (high && drop < 24.0f && !g_shapes[kMass][2].empty()) return (geo == kDipL || geo == kDipR) && drop >= 14.0f ? geo : kMass;
    if (g_shapes[kLayer][2].empty()) return geo;                                   // (an older kit without the layers)
    if (drop < 0.0f) return (geo == kVert || geo == kCol || geo == kMass) ? kLayer : geo;
    if (drop < 14.0f) return kLayer;
    if (drop < 24.0f) {
        if (geo == kMass) return kLayer;
        if (geo == kVert || geo == kCol) return (h & 1u) ? kDipL : kDipR;
    }
    return geo;
}

// The white sandstone country (rock_sandstone.h sand_ground): its faces get the layered kind of wall
// and the sandstone's look (2026-12-01).
bool in_sandstone(glm::vec3 p) { return sand_ground(p.x, p.z) > 0.45f; }
// The sea cliffs (engine/sea_cliffs.h, 2026-12-13): their own sea-cut walls in the coastal look
// (look 1 -> normal index -10: rock_form.glsl rf_chalk_colour, the greywacke of sea_cliffs.glsl).
bool in_sea_cliffs(glm::vec3 p) { return sea_cliffs::zone(p.x, p.z) > 0.5f; }

uint64_t cell_key(int cx, int cz) { return (uint64_t(uint32_t(cx)) << 32) | uint64_t(uint32_t(cz)); }

float steep_tan() {
    static const float t = [] {
        float deg = 55.0f;
        if (const char* e = std::getenv("VIBE_CLIFF_SLOPE")) deg = std::clamp(float(std::atof(e)), 30.0f, 85.0f);
        return std::tan(glm::radians(deg));
    }();
    return t;
}

float water_at(const Env& env, float x, float z) { return env.level ? env.level(x, z) : env.water; }

// One piece laid on the slope at `surf` (see THE RULE, 4). False when it does not fit there.
// `lax`: 0 for a face's pieces, 1 for the gap pass - its middle may stand further off the ground and be
// buried deeper (on a face that bulges - a cone, a spur - a flat piece only meets it at its middle or
// its edges: the rock of the ground shows through the middle rather than a bare gap beside it).
thread_local int t_why[8];                                 // (why pieces did not fit, for VIBE_LOG_CLIFFS: buried, deep, off, back, top, water, kept out, a formation)
bool fit(const Env& env, const Shape& S, glm::vec3 surf, glm::vec2 down, float angle, float scale, uint32_t h, float lax, Inst& in) {
    // The face UNDER THE PIECE, not at one point: its fall line and slope from a plane through the
    // ground at 3 x 3 points of its footprint (a point on a bulge or near a ridge leans the piece
    // wrong; the plane through its span sits it on the face as a whole).
    {
        const glm::vec2 t(-down.y, down.x), c(surf.x, surf.z);
        const float hu = 0.4f * S.W * scale, hv = 0.3f * S.H * scale;
        float gu = 0.0f, gv = 0.0f;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const glm::vec2 q = c + t * (float(i) * hu) + down * (float(j) * hv);
                const float g = env.ground(q.x, q.y);
                gu += g * float(i); gv += g * float(j);
            }
        gu /= 6.0f * hu; gv /= 6.0f * hv;                 // (least squares on the grid: sum i^2 = 6)
        const glm::vec2 grad = t * gu + down * gv;
        const float sl = glm::length(grad);
        if (sl > 0.84f) { down = -grad / sl; angle = std::atan(sl); }       // (steeper than 40 degrees over its span)
    }
    in = Inst{};
    in.piece = S.piece; in.scale = scale; in.why = 11; in.look = 0;
    in.yaw = std::atan2(down.x, down.y) + (h01(hash_u(h, 7u, 0u)) - 0.5f) * (S.cut ? 0.044f : 0.2f);
    in.tilt = std::clamp(angle - kNominal, -kMaxTilt, kMaxTilt);
    in.pos = glm::vec3(0.0f);
    glm::mat4 M = transform(in);
    in.pos = surf - glm::vec3(M * glm::vec4(0.0f, 0.5f * S.H, -0.5f * S.H * kLeanTan, 1.0f));
    M = transform(in);
    // (how far the ground is in front of the plane, measured ALONG ITS NORMAL - the vertical gap on a
    //  65-degree face is 2.4 times that, and the relief and the tolerances are sizes off the plane)
    const float cn = std::cos(kNominal + in.tilt);
    float e[5][5], edge = -1e9f;
    for (int b = 0; b < 5; ++b)
        for (int a = 0; a < 5; ++a) {
            const float u = (-0.45f + 0.225f * float(a)) * S.W, v = (0.1f + 0.2f * float(b)) * S.H;
            const glm::vec3 q = glm::vec3(M * glm::vec4(u, v, -v * kLeanTan, 1.0f));
            const float g = env.ground(q.x, q.z);
            e[b][a] = (g - q.y) * cn;
            if (a == 0 || a == 4 || b == 0 || b == 4) edge = std::max(edge, -e[b][a]);
        }
    const float drop = std::max(0.0f, edge + 0.3f + 0.012f * S.W * scale);     // (off the plane; a wide piece's ends may stand out a little more: its neighbours overlap them)
    const float rel = S.rel * scale;
    float inner[9]; int n = 0;
    for (int b = 1; b < 4; ++b) for (int a = 1; a < 4; ++a) inner[n++] = e[b][a] + drop;
    std::nth_element(inner, inner + 4, inner + 9);
    if (inner[4] > (0.75f + 0.25f * lax) * rel) { ++t_why[0]; return false; }                                         // (its middle would be under the ground)
    if (*std::max_element(inner, inner + 9) > (1.6f + 0.4f * lax) * rel) { ++t_why[1]; return false; }
    if (*std::min_element(inner, inner + 9) < -(0.4f + 0.3f * lax)) { ++t_why[2]; return false; }                 // (its middle would stand off the ground: a pillar, not a skin)
    // The Northbank cutting has a steep, nearly planar face. Tuck the
    // shelves into it horizontally so the projecting ledges follow the
    // bank, including at the lip where a vertical shift barely helps.
    if (S.cut) in.pos -= glm::vec3(down.x, 0.0f, down.y) * (0.15f * rel);
    in.pos.y -= drop / cn;                               // (let down vertically by what brings its edges that far in)
    M = transform(in);
    // The block behind the plane must stay in the hill: on a ridge or a bulge its back and its
    // ends would come out behind (bumps on the skyline).
    for (int b = 0; b < 3; ++b)
        for (int a = 0; a < 3; ++a)
            for (int k = 0; k < 2; ++k) {
                const float u = (-0.5f + 0.5f * float(a)) * S.W, v = (0.05f + 0.45f * float(b)) * S.H;
                const glm::vec3 q = glm::vec3(M * glm::vec4(u, v, -v * kLeanTan - (k ? 0.95f : 0.4f) * S.D, 1.0f));
                if (env.ground(q.x, q.z) < q.y - 0.2f) { ++t_why[3]; return false; }
            }
    for (int a = 0; a < 3; ++a) {                                                    // (and its top edge in the slope)
        const float u = (-0.45f + 0.45f * float(a)) * S.W, v = 0.98f * S.H;
        const glm::vec3 q = glm::vec3(M * glm::vec4(u, v, -v * kLeanTan, 1.0f));
        if (env.ground(q.x, q.z) < q.y - 0.4f) { ++t_why[4]; return false; }
    }
    const glm::vec3 mid = glm::vec3(M * glm::vec4(0.0f, 0.5f * S.H, -0.5f * S.H * kLeanTan, 1.0f));
    if (env.ground(mid.x, mid.z) < water_at(env, mid.x, mid.z) + 0.3f) { ++t_why[5]; return false; }
    // (nor in a river's falls: its sheer face is water - slabs stuck out through the curtain. 2026-12-24)
    if (const wc::Course& st = wc::stream(env.water); !st.pts.empty()) {
        const wc::At A = wc::at(st, glm::vec2(mid.x, mid.z));
        if (A.on && A.big && A.dist < wc::wet_reach(A) + 0.35f * S.W * scale) { ++t_why[5]; return false; }
    }
    const float r = 0.45f * S.W * scale;
    if (env.blocked && env.blocked(mid.x, mid.z, r)) { ++t_why[6]; return false; }
    for (const Inst& o : instances()) {
        const float ro = 0.5f * std::max(o.hi.x - o.lo.x, o.hi.z - o.lo.z);
        if (glm::distance(glm::vec2(0.5f * (o.lo.x + o.hi.x), 0.5f * (o.lo.z + o.hi.z)), glm::vec2(mid.x, mid.z)) < 0.42f * (r + ro)) { ++t_why[7]; return false; }
    }
    if (!clear_of_roads(in)) { ++t_why[6]; return false; }      // (the road system: the one test every rock placer goes through - rock_formations.h)
    const Piece& P = kit()[size_t(S.piece)];
    in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 l((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z);
        const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
        in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
    }
    // A cliff anchored high on the crater wall can still overhang the
    // molten surface. Check its projected bounds after fitting the mesh.
    const auto centre=.5f*(in.lo+in.hi), half=.5f*(in.hi-in.lo);
    if (volcano::touches_lava(centre.x,centre.z,1.f+std::hypot(half.x,half.z))) {
        ++t_why[6];
        return false;
    }
    // Keep fine detail on the large silhouette for longer. Let the much
    // smaller infill use its normal bake sooner, even on the same hillside.
    in.reach = rock_lod::wall_reach(std::max(S.W, S.H) * scale);
    return true;
}

// The face round a steep point (THE RULE, 3): up and down its fall line while it stays steep,
// and along its contour.
struct Face { float drop = 0.0f, width = 0.0f; glm::vec3 mid{0.0f}; glm::vec2 foot{0.0f}; };
Face measure_face(const Env& env, glm::vec3 p, glm::vec2 down, float st) {
    const glm::vec2 p2(p.x, p.z);
    const auto g = [&](glm::vec2 q) { return env.ground(q.x, q.y); };
    const auto rise = [&](glm::vec2 q) { return 0.5f * (g(q - down) - g(q + down)); };     // (per metre, up the fall line)
    float up = 0.0f, dn = 0.0f;
    for (int k = 1; k <= 60; ++k) { if (rise(p2 - down * float(k)) < 0.75f * st) break; up = float(k); }
    for (int k = 1; k <= 60; ++k) { if (rise(p2 + down * float(k)) < 0.75f * st) break; dn = float(k); }
    const glm::vec2 top = p2 - down * (up + 0.5f), foot = p2 + down * (dn + 0.5f);
    Face f;
    const float yt = g(top), yf = g(foot);
    f.drop = std::max(yt - yf, 0.0f);
    // the point half way down (by height)
    const float ym = 0.5f * (yt + yf);
    glm::vec2 best = p2; float bd = 1e9f;
    for (float s = -up; s <= dn + 0.01f; s += 1.0f) {
        const glm::vec2 q = p2 + down * s;
        const float d = std::abs(g(q) - ym);
        if (d < bd) { bd = d; best = q; }
    }
    f.mid = glm::vec3(best.x, g(best), best.y);
    // its width along the contour, through that middle
    const glm::vec2 t(-down.y, down.x);
    const auto steep = [&](glm::vec2 q) {
        const float gx = 0.5f * (g(q + glm::vec2(1, 0)) - g(q - glm::vec2(1, 0))), gz = 0.5f * (g(q + glm::vec2(0, 1)) - g(q - glm::vec2(0, 1)));
        return gx * gx + gz * gz > 0.5625f * st * st;
    };
    float a = 0.0f, b = 0.0f;
    for (int k = 2; k <= 40; k += 2) { if (!steep(best + t * float(k))) break; a = float(k); }
    for (int k = 2; k <= 40; k += 2) { if (!steep(best - t * float(k))) break; b = float(k); }
    f.foot = foot;
    f.width = a + b + 2.0f;
    return f;
}

CellOut make_cell(const Env& env, int cx, int cz) {
    const auto t0 = std::chrono::steady_clock::now();
    std::fill(t_why, t_why + 8, 0);
    CellOut out;
    const float x0 = float(cx) * kCell, z0 = float(cz) * kCell;
    constexpr int N = int(kCell / kGrid);
    constexpr int E = N + 2 * kMargin;                   // the samples looked at (the cell and its margin)
    constexpr int G = E + 2;                             // ... with one more ring for the slope
    const float gx0 = x0 - float(kMargin) * kGrid, gz0 = z0 - float(kMargin) * kGrid;
    std::vector<float> hh(size_t(G) * G);
    for (int j = 0; j < G; ++j)
        for (int i = 0; i < G; ++i) hh[size_t(j) * G + i] = env.ground(gx0 + float(i - 1) * kGrid, gz0 + float(j - 1) * kGrid);
    const float st = steep_tan();
    // 1. steep samples
    struct Smp { glm::vec3 p; glm::vec2 down; float angle; uint32_t key; bool covered, tried; bool cut = false; };
    std::vector<int> idx(size_t(E) * E, -1);
    std::vector<Smp> all;
    for (int j = 0; j < E; ++j)
        for (int i = 0; i < E; ++i) {
            const float gx = (hh[size_t(j + 1) * G + i + 2] - hh[size_t(j + 1) * G + i]) / (2.0f * kGrid);
            const float gz = (hh[size_t(j + 2) * G + i + 1] - hh[size_t(j) * G + i + 1]) / (2.0f * kGrid);
            const float sl = std::sqrt(gx * gx + gz * gz);
            if (sl < st) continue;
            const float x = gx0 + float(i) * kGrid, z = gz0 + float(j) * kGrid, y = hh[size_t(j + 1) * G + i + 1];
            if (y < water_at(env, x, z) + 0.5f) continue;
            idx[size_t(j) * E + i] = int(all.size());
            all.push_back({ glm::vec3(x, y, z), glm::vec2(-gx, -gz) / sl, std::atan(sl),
                            hash_u(uint32_t(int(std::floor(x * 0.5f + 0.5f)) + 65536), uint32_t(int(std::floor(z * 0.5f + 0.5f)) + 65536), 0xC11Fu), false, false });
        }
    // 2. faces: 8-connected steep samples; small ones get nothing
    std::vector<int> comp(all.size(), -1), comp_n;
    {
        std::vector<int> stack;
        for (int j = 0; j < E; ++j)
            for (int i = 0; i < E; ++i) {
                const int s0 = idx[size_t(j) * E + i];
                if (s0 < 0 || comp[size_t(s0)] >= 0) continue;
                const int c = int(comp_n.size());
                comp_n.push_back(0);
                comp[size_t(s0)] = c;
                stack.assign(1, j * E + i);
                while (!stack.empty()) {
                    const int q = stack.back(); stack.pop_back();
                    ++comp_n[size_t(c)];
                    const int qi = q % E, qj = q / E;
                    for (int dj = -1; dj <= 1; ++dj)
                        for (int di = -1; di <= 1; ++di) {
                            const int ni = qi + di, nj = qj + dj;
                            if (ni < 0 || nj < 0 || ni >= E || nj >= E) continue;
                            const int s = idx[size_t(nj) * E + ni];
                            if (s < 0 || comp[size_t(s)] >= 0) continue;
                            comp[size_t(s)] = c;
                            stack.push_back(nj * E + ni);
                        }
                }
            }
    }
    std::vector<Smp> smp;                                // the cell's own samples on faces big enough
    for (int j = kMargin; j < kMargin + N; ++j)
        for (int i = kMargin; i < kMargin + N; ++i) {
            const int s = idx[size_t(j) * E + i];
            if (s >= 0 && comp_n[size_t(comp[size_t(s)])] >= kMinFace) smp.push_back(all[size_t(s)]);
        }
    out.steep = smp.size();
    // Only the two banks of the approach road get the shallow strata.
    // Keep this out of the expensive retry loop for the face and gaps.
    const int access = smp.empty() ? -1 : highway::road_line("northbank/access");
    // Include anchors just above the crest. Reject distant cells before
    // querying individual samples. The road is sampled every four metres.
    constexpr float reach = highway::kBlend + 10.f;
    const auto near_cut = [&] {
        const float margin = reach * highway::line_width(access) + 4.f;
        const auto& road = highway::line_points(access);
        return std::any_of(road.begin(), road.end(), [&](glm::vec3 p) {
            return p.x >= x0 - margin && p.x <= x0 + kCell + margin &&
                   p.z >= z0 - margin && p.z <= z0 + kCell + margin;
        });
    };
    if (access >= 0 && !g_shapes[kCut][2].empty() && near_cut()) {
        for (auto& s : smp) {
            float d, height, along;
            int line;
            s.cut = highway::nearest(s.p.x, s.p.z, reach, d, height, along, line) &&
                    line == access && s.p.y > height + 1.0f;
        }
    }
    std::sort(smp.begin(), smp.end(), [](const Smp& a, const Smp& b) { return a.key < b.key; });
    const auto shapes = [](int geo, int tier) -> const std::vector<Shape>& {
        if (geo == kCoast && g_shapes[kCoast][tier].empty()) geo = kLayer;
        return !g_shapes[geo][tier].empty() ? g_shapes[geo][tier] : g_shapes[0][tier];
    };
    std::vector<Smp*> fresh;
    fresh.reserve(smp.size());
    const auto cover = [&](const Inst& in) {
        const glm::mat4 Mi = glm::inverse(transform(in));
        const Piece& P = kit()[size_t(in.piece)];
        const float W = P.bmax.x - P.bmin.x, H = std::max(P.bmax.y, 1.0f);
        fresh.clear();
        size_t footprint = 0;
        for (Smp& o : smp) {
            const glm::vec3 l = glm::vec3(Mi * glm::vec4(o.p, 1.0f));
            if (std::abs(l.x) > .43f*W || l.y < .055f*H || l.y > .925f*H || std::abs(l.z + l.y*kLeanTan) > .4f*H) continue;
            ++footprint;
            if (!o.covered) fresh.push_back(&o);
        }
        // Several anchors may lead back to the same face midpoint. Leave
        // narrow gaps for a smaller fit or a glimpse of the native rock.
        if (!rock_lod::adds_face(fresh.size(), footprint)) return false;
        for (auto* o : fresh) o->covered = true;
        return true;
    };
    int made = 0;
    // 3 - 5. the faces, measured, each covered with pieces of its size
    for (Smp& s : smp) {
        if (s.covered || s.tried) continue;
        if (made >= kPerCell) break;
        s.tried = true;
        const Face f = measure_face(env, s.p, s.down, st);
        if (f.drop < 3.0f) continue;                     // (a step, not a face: left to the gap pass if it has neighbours)
        const int geo = s.cut ? kCut : in_sea_cliffs(s.p) ? kCoast : in_sandstone(s.p) ? kLayer : kind_for_face(kind_at(s.p, s.down, s.angle), f.drop, hash_u(s.key, 13u, 0x4Bu), s.p.y > kHighRock);
        Inst in; bool ok = false;
        // (on a face taller than any piece the rows must not line up into columns: a third of the
        //  anchors start a size down, each piece's size varies, and it is shifted along the contour
        //  by up to a third of its width - the next row's pieces then straddle this row's joints)
        const int first = (f.drop > 30.0f && h01(hash_u(s.key, 5u, 0x77u)) < 0.35f) ? 1 : 0;
        for (int tier = first; tier < 3 && !ok; ++tier) {
            const std::vector<Shape>& L = shapes(geo, tier);
            if (L.empty()) continue;
            const uint32_t h = hash_u(s.key, uint32_t(tier), 0x51u);
            const Shape& S = L[h % uint32_t(L.size())];
            const float want = f.drop * (1.0f + 0.12f * h01(hash_u(h, 3u, 1u))) / S.H;   // (a little over the drop: its edges go back into the plane)
            if (want < 0.65f && tier < 2) continue;      // (the face is lower than this size)
            const bool tall = want > 1.4f;               // (taller than the piece: laid near the sample, others cover the rest)
            const float scale = tall ? 0.9f + 0.5f * h01(hash_u(h, 4u, 1u)) : std::clamp(want, 0.65f, 1.4f);
            if (S.W * scale > 1.35f * f.width + 4.0f && tier < 2) continue;     // (and narrower)
            glm::vec3 at = f.mid;
            if (tall) {
                const glm::vec2 t(-s.down.y, s.down.x);
                const glm::vec2 q = glm::vec2(s.p.x, s.p.z) + t * ((h01(hash_u(h, 6u, 1u)) - 0.5f) * 0.66f * S.W * scale);
                at = glm::vec3(q.x, env.ground(q.x, q.y), q.y);
            }
            ok = fit(env, S, at, s.down, s.angle, scale, h, 0.0f, in) ||
                 fit(env, S, s.p, s.down, s.angle, scale * 0.85f, hash_u(h, 9u, 2u), 0.0f, in) ||
                 (scale > 1.0f && fit(env, S, s.p, s.down, s.angle, 0.85f, hash_u(h, 11u, 2u), 0.0f, in));   // (a bulging face: a narrower one of the size)
        }
        if (!ok || !cover(in)) continue;
        out.walls.push_back(in);
        ++made;
        // SCREE: below a tall face, now and then, what has fallen off it - a pile of the rock kit's
        // boulders on the gentler ground at its foot (never on a road, in the water, on a formation)
        if (!g_scree[0].empty() && f.drop > 9.0f && h01(hash_u(s.key, 21u, 0x5Cu)) < 0.5f)
          for (int b = 0; b < 4 && made < kPerCell; ++b) {
            // (one large boulder and three medium ones, scattered over a few metres of the foot)
            const uint32_t hp = hash_u(s.key, 22u + uint32_t(b), 0x5Cu);
            const std::vector<int>& kinds = g_scree[b == 0 ? 0 : 1];
            const glm::vec2 tc(-s.down.y, s.down.x);
            const glm::vec2 q = f.foot + s.down * (1.5f + 5.0f * h01(hp)) + tc * ((h01(hash_u(hp, 5u, 6u)) - 0.5f) * 7.0f);
            const float gy = env.ground(q.x, q.y);
            const float sl = std::abs(env.ground(q.x + 1.0f, q.y) - env.ground(q.x - 1.0f, q.y)) + std::abs(env.ground(q.x, q.y + 1.0f) - env.ground(q.x, q.y - 1.0f));
            Inst pi;
            pi.piece = kinds[hp % uint32_t(kinds.size())]; pi.why = 11; pi.look = 0; pi.tilt = 0.0f;
            pi.scale = 0.8f + 0.6f * h01(hash_u(hp, 1u, 2u));
            pi.yaw = 6.2831853f * h01(hash_u(hp, 3u, 4u));
            const Piece& P = kit()[size_t(pi.piece)];
            pi.pos = glm::vec3(q.x, gy - 0.3f * pi.scale * P.bmax.y, q.y);
            const float r = 0.5f * pi.scale * std::max(P.bmax.x - P.bmin.x, P.bmax.z - P.bmin.z);
            bool clear = sl < 2.0f * 0.9f && gy > water_at(env, q.x, q.y) + 0.3f && !(env.blocked && env.blocked(q.x, q.y, r));      // (under ~42 degrees)
            for (const Inst& o : instances())
                if (clear && glm::distance(glm::vec2(0.5f * (o.lo.x + o.hi.x), 0.5f * (o.lo.z + o.hi.z)), q) < r + 0.4f * std::max(o.hi.x - o.lo.x, o.hi.z - o.lo.z)) clear = false;
            if (clear && (volcano::touches_lava(q.x,q.y,1.f+r) || !clear_of_roads(pi))) clear = false;
            if (clear) {
                const glm::mat4 M = transform(pi);
                pi.lo = glm::vec3(1e9f); pi.hi = glm::vec3(-1e9f);
                for (int k = 0; k < 8; ++k) {
                    const glm::vec3 l((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z);
                    const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
                    pi.lo = glm::min(pi.lo, w); pi.hi = glm::max(pi.hi, w);
                }
                out.walls.push_back(pi);
                ++made;
            }
        }
    }
    // 6. the gaps: what is still bare gets a medium piece if one fits (fewer, larger walls: every wall
    //    is a draw of its own - 1400 small ones on the cone at (660, 650) cost ~3 ms), else small ones
    for (Smp& s : smp) {
        if (s.covered || made >= kPerCell) continue;
        const int geo = s.cut ? kCut : in_sea_cliffs(s.p) ? kCoast : in_sandstone(s.p) ? kLayer : kind_for_face(kind_at(s.p, s.down, s.angle), -1.0f, 0u, s.p.y > kHighRock);
        const std::vector<Shape>& L = shapes(geo, 2);
        const std::vector<Shape>& Lm = shapes(geo, 1);
        if (L.empty()) break;
        const glm::vec2 t(-s.down.y, s.down.x);
        static const glm::vec2 offs[5] = { {0, 0}, {1.5f, 0}, {-1.5f, 0}, {0, 1.5f}, {0, -1.5f} };   // (along the contour, down the fall line)
        Inst in; bool ok = false;
        for (int k = 0; k < 13 && !ok; ++k) {
            const uint32_t h = hash_u(s.key, uint32_t(k), 0x6A9u);
            if (k < 3) {                                 // (the medium ones first: at the sample, 0.75, 0.6, 0.5)
                if (Lm.empty()) continue;
                const Shape& S = Lm[(h >> 4) % uint32_t(Lm.size())];
                ok = fit(env, S, s.p, s.down, s.angle, k == 0 ? 0.75f : k == 1 ? 0.6f : 0.5f, h, 1.0f, in);
                continue;
            }
            const Shape& S = L[(h >> 4) % uint32_t(L.size())];
            const int ks = k - 3;
            const glm::vec2 o = t * offs[ks % 5].x + s.down * offs[ks % 5].y;
            const glm::vec2 q(s.p.x + o.x, s.p.z + o.y);
            ok = fit(env, S, glm::vec3(q.x, env.ground(q.x, q.y), q.y), s.down, s.angle, ks < 5 ? 1.25f : 0.9f, h, 1.0f, in);
        }
        if (!ok || !cover(in)) continue;
        out.walls.push_back(in);
        ++made;
    }
    // In the white sandstone country the walls and their scree are that sandstone: its colours from
    // level strata (look 3 -> normal index -12: rock_form.glsl / sandstone_region.glsl sand_strata_key).
    for (Inst& w : out.walls)
        if (in_sandstone(0.5f * (w.lo + w.hi))) w.look = 3;
        else if (in_sea_cliffs(0.5f * (w.lo + w.hi))) w.look = 1;
    out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::copy(t_why, t_why + 8, out.why);
    return out;
}

uint32_t take_slot(const Inst& in) {
    uint32_t s;
    if (!g_free.empty()) { s = g_free.back(); g_free.pop_back(); }
    else { s = uint32_t(g_slots.size()); g_slots.emplace_back(); g_gen.push_back(0u); }
    g_slots[s] = in;
    ++g_gen[s];
    ++g_live;
    return s;
}

// The shore is a narrow line of cells. Fetch it early on the approach
// across empty water, beyond the normal inland streaming radius.
bool coastal_cell(int cx, int cz) {
    const float z = (float(cz) + .5f) * kCell;
    if (z < -2440.0f || z > -1360.0f) return false;
    return std::abs((float(cx) + .5f) * kCell - sea_cliffs::line_x(z)) < 100.0f;
}
float release_range(int cx, int cz) { return rock_lod::wall_free(coastal_cell(cx, cz)); }

float cell_dist(int cx, int cz, glm::vec3 eye) {      // (from the eye, or from a scene's next shot: stream_director.h Second)
    const glm::vec2 m((float(cx) + 0.5f) * kCell, (float(cz) + 0.5f) * kCell);
    return director::the().second.nearest(eye, [&](glm::vec3 e) { return glm::distance(m, glm::vec2(e.x, e.z)); });
}

}  // namespace

glm::vec3 structure_at(float x, float z) {
    const glm::vec2 xz(x, z);
    const glm::vec2 w = glm::vec2(rs_vn(xz * (1.0f / 410.0f) + glm::vec2(3.1f, 7.7f)), rs_vn(xz * (1.0f / 410.0f) + glm::vec2(-11.3f, 2.9f))) - 0.5f;
    const glm::vec2 c = glm::floor((xz + 260.0f * w) * (1.0f / 600.0f));
    const float a = rs_h21(c + glm::vec2(17.0f, 31.0f)), b = rs_h21(c + glm::vec2(-41.0f, 5.0f)), m = rs_h21(c + glm::vec2(9.0f, -23.0f));
    const float dip = a < 0.33f ? glm::radians(glm::mix(78.0f, 90.0f, a / 0.33f)) : glm::radians(glm::mix(22.0f, 75.0f, (a - 0.33f) / 0.67f));
    const float t = std::clamp((m - 0.6f) / 0.15f, 0.0f, 1.0f);
    return glm::vec3(b * 6.2831853f, dip, t * t * (3.0f - 2.0f * t));
}

bool load_cliff_kit(const char* path) {
    if (!load_kit(path, true, &g_base) || g_base < 0) { g_base = -1; return false; }
    if (headlands_available() && !load_kit(kHeadlandKit, true)) {
        log::warnf("[cliffs] invalid coastal mesh kit, falling back to layered walls");
    }
    if (cutting_available() && !load_kit(kCuttingKit, true)) {
        log::warnf("[cliffs] invalid road cutting kit, using the mountain walls");
    }
    static const char* geos[kKinds] = { "vert", "col", "dipl", "dipr", "mass", "layer", "coast", "cut" };      // (Kind)
    int n = 0;
    for (size_t p = size_t(g_base); p < kit().size(); ++p) {
        const Piece& P = kit()[p];
        if (P.name.rfind("cliff_", 0) != 0) continue;
        for (int g = 0; g < kKinds; ++g) {
            const std::string pre = std::string("cliff_") + geos[g] + "_";
            if (P.name.rfind(pre, 0) != 0 || P.name.size() < pre.size() + 1) continue;
            const char t = P.name[pre.size()];
            const int tier = t == 'l' ? 0 : t == 'm' ? 1 : t == 's' ? 2 : -1;
            if (tier < 0) continue;
            Shape S;
            S.piece = int(p);
            S.W = std::max(P.bmax.x - P.bmin.x, 1.0f);
            S.H = std::max(P.bmax.y, 1.0f);
            S.D = std::max(-P.bmin.z - S.H * kLeanTan, 0.5f);
            // The eroded ribs on the headlands rise farther off the plane.
            S.rel = (g == kCoast ? 0.145f : 0.10f) * std::min(S.W, S.H) + 0.6f;                      // (make_formations.py cliff_blockout: what stands out of the plane)
            S.cut = g == kCut;
            g_shapes[g][tier].push_back(S);
            ++n;
        }
    }
    for (size_t p = 0; p < size_t(g_base); ++p) {
        const std::string& nm = kit()[p].name;
        if (nm.rfind("boulder_l", 0) == 0) g_scree[0].push_back(int(p));
        if (nm.rfind("boulder_m", 0) == 0) g_scree[1].push_back(int(p));
    }
    if (g_scree[1].empty()) g_scree[0].clear();
    log::infof("[cliffs] the cliff kit: %d walls from piece %d", n, g_base);
    return n > 0;
}

int cliff_base() { return g_base; }
float cliff_steep_tan() { return steep_tan(); }

// THE GROUND CHANGED (2026-12-13, round 2): a height tile came, went or changed (regions.cpp regions_ground_changed) -
// the cells over that box were made on the ground before it (the sea cliffs' tiles stream in after the walls near the
// start were made: walls on the old 40-degree slope). Their walls go; the streamer makes each again, nearest first; a
// cell being made there now is thrown away when it comes.
void cliff_ground_changed(float x0, float z0, float x1, float z1) {
    auto over = [&](int cx, int cz) { return float(cx) * kCell < x1 && float(cx + 1) * kCell > x0 && float(cz) * kCell < z1 && float(cz + 1) * kCell > z0; };
    for (auto it = g_cells.begin(); it != g_cells.end();) {
        const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
        if (!over(cx, cz)) { ++it; continue; }
        for (uint32_t s : it->second) { g_slots[s].piece = -1; ++g_gen[s]; g_free.push_back(s); --g_live; }
        g_dropped = g_dropped || !it->second.empty();
        it = g_cells.erase(it);
    }
    g_settled = glm::vec2(1e9f);
    if (g_job.live) for (auto c : g_job.cells)
        if (over(c.cx, c.cz)) g_job.stale = true;
}

bool cliff_stream(const CliffEnvFor& env_for, glm::vec3 eye) {
    static const bool off = std::getenv("VIBE_NO_CLIFF_WALLS") != nullptr;
    if (off || g_base < 0 || !env_for) return false;
    static const bool verbose = std::getenv("VIBE_LOG_CLIFFS") != nullptr || std::getenv("VIBE_LOG_ROCKS") != nullptr;
    bool changed = false;
    if (g_dropped) { changed = true; g_dropped = false; }
    const glm::vec2 here(eye.x, eye.z);
    const director::Second& second = director::the().second;
    if (!g_job.live && glm::distance(here, g_settled) < 12.f && g_settled_second == second.key()) return changed;
    for (auto it = g_deferred.begin(); it != g_deferred.end();) {
        const int cx = int(int32_t(it->first >> 32)), cz = int(int32_t(it->first));
        const float d = cell_dist(cx, cz, eye);
        if (g_live + kPerCell <= kMaxSlots || d + 32.f < it->second || d > release_range(cx, cz))
            it = g_deferred.erase(it);
        else ++it;
    }
    // Return slots only beyond the visible band and streaming margin.
    for (auto it = g_cells.begin(); it != g_cells.end();) {
        const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
        if (cell_dist(cx, cz, eye) <= release_range(cx, cz)) { ++it; continue; }
        for (uint32_t s : it->second) { g_slots[s].piece = -1; ++g_gen[s]; g_free.push_back(s); --g_live; }
        changed = changed || !it->second.empty();
        it = g_cells.erase(it);
    }
    // a cell made on the worker: its walls into slots (unless the camera has gone on since)
    if (g_job.live) {
        if (g_job.fut.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return changed;
        g_job.live = false;
        auto batch = g_job.fut.get();
        const bool stale = g_job.stale; g_job.stale = false;
        for (size_t j = 0; !stale && j < batch.size(); ++j) {
            const auto [cx0, cz0] = g_job.cells[j];
            const uint64_t key = cell_key(cx0, cz0);
            const float d_new = cell_dist(cx0, cz0, eye);
            if (d_new > release_range(cx0, cz0) || g_cells.count(key)) continue;
            auto& res = batch[j];
            const auto t0 = std::chrono::steady_clock::now();
            // (slots full: the cells farther from the eye than this one give theirs up first - else a
            //  near cliff stayed bare, or half made and never made again, while far ones held the slots;
            //  a cell given up is made again when it is the nearest missing one)
            while (g_live + res.walls.size() > kMaxSlots) {
                auto far_it = g_cells.end(); float far_d = d_new;
                for (auto it = g_cells.begin(); it != g_cells.end(); ++it) {
                    const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
                    const float d = cell_dist(cx, cz, eye);
                    if (d > far_d && !it->second.empty()) { far_d = d; far_it = it; }
                }
                if (far_it == g_cells.end()) break;
                for (uint32_t s : far_it->second) { g_slots[s].piece = -1; ++g_gen[s]; g_free.push_back(s); --g_live; }
                g_deferred[far_it->first] = far_d;
                g_cells.erase(far_it);
                changed = true;
            }
            if (g_live + res.walls.size() > kMaxSlots) {
                g_deferred[key] = d_new;
                continue;
            }
            auto& cell = g_cells[key];
            const bool coast = coastal_cell(cx0, cz0);
            for (Inst& in : res.walls) {
                const glm::vec3 extent = in.hi - in.lo;
                const float size = std::max(extent.y, .5f * std::max(extent.x, extent.z));
                in.wall_far = rock_lod::wall_range(size, coast);
                cell.push_back(take_slot(in));
            }
            changed = changed || !cell.empty();
            if (verbose && res.steep > 0) {
                log::infof("[cliffs] cell (%d, %d): %zu steep samples on faces, %zu walls; made in %.2f ms on the worker, taken in %.3f ms; %zu walls stand; did not fit: buried %d, deep %d, off %d, back %d, top %d, water %d, kept out %d, formation %d",
                           cx0, cz0, res.steep, cell.size(), res.ms,
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), g_live, res.why[0], res.why[1], res.why[2], res.why[3], res.why[4], res.why[5], res.why[6], res.why[7]);
                for (uint32_t s : cell) {             // (where each stands: a place to look from)
                    const Inst& in = g_slots[s];
                    log::infof("[cliffs]   %s at (%.1f, %.1f, %.1f) front (%.2f, %.2f) tilt %.0f deg size %.2f", kit()[size_t(in.piece)].name.c_str(),
                               double(0.5f * (in.lo.x + in.hi.x)), double(0.5f * (in.lo.y + in.hi.y)), double(0.5f * (in.lo.z + in.hi.z)),
                               double(std::sin(in.yaw)), double(std::cos(in.yaw)), double(glm::degrees(in.tilt)), double(in.scale));
                }
            }
        }
    }
    // Give the nearby cells first use of the worker. Farther away, take
    // adjacent missing cells in the same 128 m square in one pass.
    const int radius = int(std::ceil(kHeadlandLoad / kCell)) + 1;
    auto missing = [](int x, int z) {
        const auto key = cell_key(x, z);
        return !g_cells.contains(key) && !g_deferred.contains(key);
    };
    float best = 1e30f; int bx = 0, bz = 0;
    for (const glm::vec3 from : { eye, second.on ? second.at : eye }) {
    if (best < 1e29f) break;      // (round the camera first)
    const int ex = int(std::floor(from.x / kCell)), ez = int(std::floor(from.z / kCell));
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dx = -radius; dx <= radius; ++dx) {
            const int cx = ex + dx, cz = ez + dz;
            const float d = cell_dist(cx, cz, eye);
            if (d > kHeadlandLoad) continue;
            const bool coast = coastal_cell(cx, cz);
            if (!coast && d > kLoad) continue;
            // Across open water, load the known line of rock before scanning
            // hundreds of empty seabed cells. Nearby ground still wins.
            const float score = coast && d > 240.f ? 240.f + (d - 240.f) * .22f : d;
            if (score >= best || !missing(cx, cz)) continue;
            best = score; bx = cx; bz = cz;
        }
    }
    if (best > 1e29f) { g_settled = here; g_settled_second = second.key(); return changed; }
    g_settled = glm::vec2(1e9f);
    g_job.cells = {{bx, bz}};
    const int side = best < 224.f ? 1 : 2;
    const int x0 = bx & -side, z0 = bz & -side;
    for (int z = z0; z < z0 + side; ++z)
        for (int x = x0; x < x0 + side; ++x)
            if ((x != bx || z != bz) && missing(x, z) &&
                cell_dist(x, z, eye) <= rock_lod::wall_load(coastal_cell(x, z)))
                g_job.cells.push_back({x, z});
    const float pad = float(kMargin) * kGrid + 30.0f;
    Env env = env_for(glm::vec2(float(x0) * kCell - pad, float(z0) * kCell - pad),
                      glm::vec2(float(x0 + side) * kCell + pad, float(z0 + side) * kCell + pad));
    if (!env.ground) return changed;
    g_job.live = true;
    g_job.fut = std::async(std::launch::async, [env = std::move(env), cells = g_job.cells] {
        jobs::Background bg;
        std::vector<CellOut> batch;
        batch.reserve(cells.size());
        for (auto c : cells) batch.push_back(make_cell(env, c.cx, c.cz));
        return batch;
    });
    return changed;
}

CliffEnvFor& worker_env() { static CliffEnvFor f; return f; }

void cliff_wait() {
    if (g_job.live) { g_job.fut.wait(); g_job.live = false; g_job.fut = {}; }
}

size_t guests_set(const std::string& owner, const std::vector<Guest>& rocks) {
    static std::unordered_map<std::string, std::vector<uint32_t>> stand;
    if (const auto was = stand.find(owner); was != stand.end()) {
        for (uint32_t s : was->second) { g_slots[s].piece = -1; ++g_gen[s]; g_free.push_back(s); --g_live; }
        stand.erase(was);
    }
    std::vector<uint32_t> mine;
    for (const Guest& g : rocks) {
        const auto at = std::find_if(kit().begin(), kit().end(), [&](const Piece& p) { return p.name == g.piece; });
        if (at == kit().end()) continue;
        Inst in; in.piece = int(at - kit().begin()); in.pos = g.pos; in.yaw = g.yaw; in.tilt = g.tilt; in.scale = g.size;
        in.why = 14;      // (a shade of its own, as the giant boulders have)
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 w = glm::vec3(M * glm::vec4(c & 1 ? at->bmax.x : at->bmin.x, c & 2 ? at->bmax.y : at->bmin.y, c & 4 ? at->bmax.z : at->bmin.z, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        const glm::vec3 e = in.hi - in.lo;
        in.wall_far = rock_lod::wall_range(std::max(e.y, 0.5f * std::max(e.x, e.z)), false);
        mine.push_back(take_slot(in));
    }
    const size_t n = mine.size();
    if (n) stand[owner] = std::move(mine);
    return n;
}

const std::vector<Inst>& cliff_slots() { return g_slots; }
const std::vector<uint32_t>& cliff_slot_gen() { return g_gen; }

}  // namespace vibe::rockf
