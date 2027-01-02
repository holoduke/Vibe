// THE CLIFF WALLS: steep ground round the camera covered with rock-wall pieces (see rock_formations.h, "the cliff walls"). The pieces
// are photo-scanned cliffs (engine/cliff_assets.h; tools/rocks/make_scan_cliffs.py): 13 walls of three sizes, every one built round
// the plane of a 65-degree slope, its relief going back into that plane along its outline, so pieces laid over and beside each other
// meet without a step.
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
//      taller than any piece: at the sample). THE LAYERS (2026-12-28): the rock's beds bend slowly through the land
//      (engine/rock_folds.h); a piece is one whose own beds are at most 26 degrees from them there and is turned on the
//      face by that angle, and which kind of rock it is goes by the bed it lies in - a band of one kind runs along the cliff;
//   4. a piece is laid on the slope: its front down the fall line (yaw, +-7 degrees by hash),
//      tilted from its own 65 degrees to the ground's by up to 15 degrees; then the ground is
//      read at 5 x 5 points of its plane - it is let down until no point of its edge stands
//      more than 0.3 m out of the ground (its edges lie in the plane: what stands out is its
//      relief), and it FITS when its middle is then not buried by more than half its relief,
//      nor standing off the ground, and the block behind it stays in the hill (else smaller);
//   5. every steep sample the piece's face lies over is covered; on to the next;
//   6. THE GAPS: steep samples still bare after that get small pieces (at the sample, then a
//      metre or two beside it, size 0.9 then 0.7, a little more lenient about standing off), so
//      no bare ground shows between the walls of a face;
//   3a. THE MOUNTAINS (2026-12-31): inland a face gets no rows of small walls (they made a dry stone wall of a mountain, and
//      used up every slot within 300 m) but the walls of kVary, laid from the largest its size allows down - up to 80 m wide -, each only where a good part
//      of it covers something new; what is left between them stays the mountain's own ground: ledges, gullies, snow;
//      Each is ROOTED (2026-12-31): its foot let into the hill until the rock that hangs out over it meets the ground, broken rock along it (the apron);
//   3b. beside every road, where it was dug into a hill, faces of CUT rock stand along it, in steps where it is deep (cutting_walls), before all others;
//   7. on the sea cliffs broken rock lies on what is bare even then, from 42 degrees up.
// Nothing stands where the caller says no (roads, buildings, the castle, the station: Env::
// blocked), under water, or on top of a fixed formation.
// Nearby cells stream first. Distant cells share one worker job and one
// copy of the world's keep-out boxes. The main thread assigns the results
// to stable slots until the camera is beyond their release distance.
// The engine draws, traces and collides with the slots as with the fixed list.
#include "engine/stream_director.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/vk_engine/rock_flats.h"
#include "engine/water_course.h"
#include "engine/jobs.h"
#include "engine/climate.h"
#include "engine/globe.h"
#include "engine/terrain.h"
#include "engine/highway.h"
#include "engine/cut_roads.h"
#include "engine/vk_engine/rock_sandstone.h"
#include "engine/sea_cliffs.h"
#include "engine/seg_pack.h"
#include "engine/bruna_vent.h"
#include "engine/cliff_assets.h"
#include "engine/rock_folds.h"
#include "engine/rock_lod.h"
#include "engine/log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace vibe::rockf {

namespace {

constexpr float kCell = 64.0f, kGrid = 2.0f;
constexpr float kLoad = rock_lod::wall_load(false), kHeadlandLoad = rock_lod::wall_load(true);
constexpr float kLeanTan = 0.46630766f;                 // tan 25 degrees: the pieces' plane leans back this much (make_formations.py CLIFF_TL)
constexpr float kNominal = 1.1344640f;                   // 65 degrees: the slope a piece is made for
constexpr float kMaxTilt = 0.2617994f;                   // 15 degrees
constexpr size_t kMaxSlots = 5200;       // (3400 until 2026-12-31: the way ahead needs room of its own - rock_lod.h ahead_distance)
constexpr int kPerCell = 140;
constexpr int kMargin = 8;                               // samples read round the cell (16 m) so a face across its border is measured whole
constexpr int kMinFace = 16;                             // a face of fewer steep samples gets no walls

int g_base = -1, g_end = -1;                             // (the kit's pieces: from .. to, the mountains' walls after them included)
int g_cut_from = -1;                                     // (the faces cut for a road: kCut; -1 without them)
int g_vary_from = -1;                                    // (where those begin; g_end without them)
std::vector<int> g_scree[2];                              // the rock kit's large and medium boulders: scree at the foot of a tall face
enum Rock { kMassive = 0, kBlocks, kSlate };            // sea-worn massive rock; jointed blocks; thin beds
struct Shape { int piece = -1; float W = 1.0f, H = 1.0f, D = 1.0f, rel = 1.0f, sink = 0.0f, climb = 0.0f; int rock = kMassive; };   // D: the block behind the plane; sink: how far behind the plane its outline lies; climb: how its own beds climb to the right (radians)
// WHERE A PIECE HIDES THE GROUND (2026-12-28): how far its rock stands before its plane, a grid over the plane (u along, v up), from
// its coarsest mesh. A scanned wall's outline is a real rock's, not a rectangle's: counted as one it left bare ground beside it.
struct Relief {
    static constexpr int N = 32;
    std::array<float, size_t(N) * N> d;                    // (-1e9: nothing there)
    float at(float u, float v) const {
        if (!(u > 0.0f && u < 1.0f && v > 0.0f && v < 1.0f)) return -1e9f;
        return d[size_t(int(v * float(N))) * N + size_t(int(u * float(N)))];
    }
};
std::vector<Relief> g_relief;                             // (by piece - g_base)
Relief relief_of(const Piece& P) {
    Relief R; R.d.fill(-1e9f);
    const game::LevelMesh m = P.lod[kLevels - 1].whole();
    const glm::vec2 lo(P.bmin.x, 0.0f), size(std::max(P.bmax.x - P.bmin.x, 0.1f), std::max(P.bmax.y, 0.1f));
    const auto pt = [&](uint32_t i) { const glm::vec3 q = m.verts[i].p; return glm::vec3((q.x - lo.x) / size.x * float(Relief::N), q.y / size.y * float(Relief::N), q.z + q.y * kLeanTan); };
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const glm::vec3 a = pt(m.idx[t]), b = pt(m.idx[t + 1]), c = pt(m.idx[t + 2]);
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area < 1e-6f) continue;                        // (turned away from the front)
        const int x0 = std::max(0, int(std::floor(std::min({ a.x, b.x, c.x })))), x1 = std::min(Relief::N - 1, int(std::max({ a.x, b.x, c.x })));
        const int y0 = std::max(0, int(std::floor(std::min({ a.y, b.y, c.y })))), y1 = std::min(Relief::N - 1, int(std::max({ a.y, b.y, c.y })));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area, w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area, w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                float& d = R.d[size_t(y) * Relief::N + size_t(x)];
                d = std::max(d, w0 * a.z + w1 * b.z + w2 * c.z);
            }
    }
    return R;
}
std::vector<Shape> g_shapes[3];                          // by size: large, medium, small
// A face cut for a road (cliff_assets.h kCut): what is known of it to stand it by a line.
struct CutFace { int piece = 0; float W = 1.0f, H = 1.0f; std::vector<glm::vec3> skin, back; };      // (H: its crest; skin: points of the face, back: of the ledge's far edge)
std::vector<CutFace> g_cut;
std::vector<Shape> g_high[2];                             // the mountains' (cliff_assets.h kVary): large, medium
std::vector<Inst> g_slots;
std::vector<uint32_t> g_gen;
std::vector<uint32_t> g_free;
std::unordered_map<uint64_t, std::vector<uint32_t>> g_cells;
size_t g_live = 0;
// THE EDGES (make_cell 8): small rocks, seen from close by only. They are kept with their cell but stand - have slots - only near an
// eye, and out of a store of their own: in the mountains the walls want every slot there is, and far ones went missing for them.
struct Edge { std::vector<Inst> rocks; std::vector<uint32_t> slots; };
std::unordered_map<uint64_t, Edge> g_edges;
size_t g_edge_live = 0;
bool g_edges_new = false;
constexpr size_t kEdgeSlots = 1400;
constexpr float kEdgeSeen = 190.0f, kEdgeNear = kEdgeSeen + 55.0f, kEdgeFree = kEdgeNear + 60.0f;      // m
size_t walls_live() { return g_live - g_edge_live; }

struct CellOut { std::vector<Inst> walls, edge; size_t steep = 0, bare = 0, broken = 0; double ms = 0.0; int why[8] = {}; };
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
Job g_jobs[3];                                            // (one is started and one taken a frame at most: a frame's own work stays what it was)
bool in_work(int cx, int cz) {
    for (const Job& j : g_jobs) if (j.live && !j.stale) for (const Request& c : j.cells) if (c.cx == cx && c.cz == cz) return true;
    return false;
}
bool any_work() { return g_jobs[0].live || g_jobs[1].live || g_jobs[2].live; }
// Cells whose ground changed under them: their walls stand until the new ones are there (until 2026-12-29 they went at once, and as one
// came near the sea cliffs, whose finer ground streams in then, 300 m of them stood bare and got their rock back a block at a time).
std::unordered_set<uint64_t> g_old;
struct Leaving { uint32_t slot; int frames; };
std::vector<Leaving> g_leaving;                           // walls that make way for others, once those have faded in
constexpr int kLeave = 20;                                // frames: the fade (CastleMeshGpu::kPlotFrames) and a few more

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

// THE LAYERS: how the rock's beds climb to the right on this face (radians), and which kind of rock its bed is of. In the white
// sandstone country they are level (its colours are: sandstone_region.glsl sand_strata_key).
constexpr float kMaxRoll = 0.4537856f;                   // 26 degrees
float beds_climb(glm::vec3 p, glm::vec2 down, float angle) {
    return sand_ground(p.x, p.z) > 0.45f ? 0.0f : rock_folds::climb(p.x, p.z, down, angle);
}
int bed_rock(glm::vec3 p) {
    static constexpr int kBeds[7] = { kMassive, kBlocks, kSlate, kMassive, kSlate, kBlocks, kMassive };      // (from below, then again)
    const int k = int(std::floor((p.y - rock_folds::bed(p.x, p.z)) / 13.0f));
    return kBeds[((k % 7) + 7) % 7];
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
// Where a piece hangs out over its foot: of the lower half of the column at `u` (0..1 across it) the point that stands foremost, level
// ground under it (piece coordinates). A wall that leans back all the way down has it at its lowest rock. False: no rock in that column.
bool brow(const Shape& S, float u, glm::vec3& at) {
    const Relief& R = g_relief[size_t(S.piece - g_base)];
    const Piece& P = kit()[size_t(S.piece)];
    const int x = std::clamp(int(u * float(Relief::N)), 0, Relief::N - 1);
    float most = -1e8f;
    for (int y = 0; y < Relief::N / 2; ++y) {
        const float h = (float(y) + 0.5f) / float(Relief::N) * S.H, out = R.d[size_t(y) * Relief::N + size_t(x)] - h * kLeanTan;
        if (out <= most) continue;
        most = out;
        at = glm::vec3(P.bmin.x + u * (P.bmax.x - P.bmin.x), h, out);
    }
    return most > -1e7f;
}
thread_local int t_why[8];                                 // (why pieces did not fit, for VIBE_LOG_CLIFFS: buried, deep, off, back, top, water, kept out, a formation)
bool fit(const Env& env, const Shape& S, glm::vec3 surf, glm::vec2 down, float angle, float scale, uint32_t h, float lax, Inst& in, bool rooted = false) {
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
    in.yaw = std::atan2(down.x, down.y) + (h01(hash_u(h, 7u, 0u)) - 0.5f) * 0.2f;
    in.roll = std::clamp(beds_climb(surf, down, angle) - S.climb, -kMaxRoll, kMaxRoll);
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
    const float sink = S.sink * scale;                   // (its rim is made that far in the ground already)
    const float drop = std::max(0.0f, edge + 0.3f + 0.012f * S.W * scale - sink);     // (off the plane; a wide piece's ends may stand out a little more: its neighbours overlap them)
    const float rel = S.rel * scale;
    float inner[9]; int n = 0;
    for (int b = 1; b < 4; ++b) for (int a = 1; a < 4; ++a) inner[n++] = e[b][a] + drop;
    std::nth_element(inner, inner + 4, inner + 9);
    if (inner[4] > (0.75f + 0.25f * lax) * rel) { ++t_why[0]; return false; }                                         // (its middle would be under the ground)
    if (*std::max_element(inner, inner + 9) > (1.6f + 0.4f * lax) * rel) { ++t_why[1]; return false; }
    if (*std::min_element(inner, inner + 9) < -(0.4f + 0.3f * lax + sink)) { ++t_why[2]; return false; }                 // (its middle would stand off the ground: a pillar, not a skin)
    in.pos.y -= drop / cn;                               // (let down vertically by what brings its edges that far in)
    M = transform(in);
    // ROOTED (2026-12-31, the owner on the wall beside the coast road: "are those nice and blended naturally?"): its foot went back to its
    // plane metres off the ground - a clump stuck on a smooth hill, hanging over the grass. The foot is let into the hill by as much as its
    // rock hangs out there, its top comes forward by most of it: a crag that grows out of the slope, with a ledge above.
    if (rooted)
        for (int turn = 0; turn < 2; ++turn) {
            float out[8]; int k = 0;
            for (int a = 0; a < 8; ++a)
                if (glm::vec3 l; brow(S, 0.10f + 0.80f * float(a) / 7.0f, l)) {
                    const glm::vec3 q = glm::vec3(M * glm::vec4(l, 1.0f));
                    out[k++] = (q.y - env.ground(q.x, q.z)) * cn;
                }
            if (k < 3) break;
            std::sort(out, out + k);
            const float need = std::clamp(out[(k * 3) / 4] - 0.4f, 0.0f, 0.65f * (rel + sink));
            if (need < 0.1f) break;
            in.pos -= glm::vec3(down.x * std::sin(angle), std::cos(angle), down.y * std::sin(angle)) * need;
            in.tilt += std::min(0.6f * need / std::max(S.H * scale, 1.0f), 0.12f);
            M = transform(in);
        }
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
    if (const wc::Course& st = wc::stream(env.water); globe::current().home && !st.pts.empty()) {
        const wc::At A = wc::at(st, glm::vec2(mid.x, mid.z));
        if (A.on && A.big && A.dist < wc::wet_reach(A) + 0.35f * S.W * scale) { ++t_why[5]; return false; }
    }
    const float r = 0.45f * S.W * scale;
    if (env.blocked && env.blocked(mid.x, mid.z, r)) { ++t_why[6]; return false; }
    for (const Inst& o : instances()) {
        if (o.why == 6) continue;                          // (a block fallen from a sea cliff lies before the wall, not in it)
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
    if (globe::current().home && volcano::touches_lava(centre.x,centre.z,1.f+std::hypot(half.x,half.z))) {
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

// 3b. THE ROCK BESIDE A ROAD (2027-01-01, the owner on the castle lane: "this rock walls. I don't like them a lot ... photorealistic ones").
// Its cutting stood as bare ground, a photograph laid on a smooth slope: every placer keeps a piece's whole box three metres off the verge, and
// a cutting begins at it. Here the wall is measured along the road and the scans are laid along it, one beside the other:
//   * every point of the line (2 m), each side: where the ground beyond the verge turns steep (the foot), where it eases (the crest), the drop
//     between them; a wall is where that is over kCutLow;
//   * along a wall one piece after the other, each running into the last: as high as the wall is there and a little over, no piece twice in a
//     row, its beds as near as can be to the rock's own (beds_climb);
//   * its foot in the ground at the wall's foot, its top let down until it lies in the slope; then out of the hill, or into it, until its ROCK (Relief,
//     not its box) is half a metre off the asphalt, as far up as anything drives (the ground's own wall stands on the verge's edge: behind that
//     line there would be nothing to see of it).
// By blocks of the line, each of the cell its first point lies in: the same wherever one comes from.
constexpr float kCutLow = 2.4f, kCutOff = 0.45f, kCutHigh = 5.0f;      // m: a wall; rock off the asphalt; up to this over the road
constexpr float kCutRow = 5.6f;                             // m: a higher wall is laid in rows, for a larger piece's photograph is too coarse for somebody who walks past it
constexpr float kCutFlat = 0.735f;                         // the share of a cut face's width between its two ends (cut_faces.py Face; its width with the joint's wandering)
constexpr int   kCutBlock = 24;                            // points of the line (48 m)
// WHICH ROADS: all of them, where they were cut into a hill (the owner: "make it part of procedural algorithm. There are more places. Like road near race circuit.
// Also cuts through mountains. So algorithm must detect it"). What tells a cutting from a bank of earth is the ground itself: it starts to climb at the verge, by more
// than a third of a right angle, and is over kCutLow high before it eases - a digger leaves earth at less. How far off the middle the rock stands goes by the road's
// width: half a metre off a lane's asphalt, which has no room for more, and behind the verge, the lamps and the signs of a highway.
constexpr float kCutFoot = 0.33f, kCutFootLane = 0.5f;      // m up in half a metre: where a wall begins; beside a lane, whose cutting is the road's own wall on the verge's edge
using CutBlock = cut_roads::Block;                         // kCutBlock points of a lane's line, as many metres of any other
// The blocks of every road by the cell their first point lies in: made once, for asking 33 roads of 12 000 points at every cell would be most of its work.
void cutting_block(const Env& env, const CutBlock& B, std::vector<Inst>& walls);
const std::vector<CutBlock>& cut_blocks(float x0, float z0, const Env* env = nullptr) {
    static const auto key = [](float x, float z) { return cut_roads::Near::key(x, z, kCell); };
    static const auto all = [] {
        std::unordered_map<int64_t, std::vector<CutBlock>> m;
        for (int li = 0; li < highway::line_count(); ++li) {
            if (highway::line_is_ramp(li)) continue;      // (a ramp's surface is a mesh over a shelf)
            const std::vector<glm::vec3>& P = highway::line_points(li);
            const int n = int(P.size());
            if (n < 60) continue;
            const float step = glm::distance(glm::vec2(P[size_t(n / 2)].x, P[size_t(n / 2)].z), glm::vec2(P[size_t(n / 2) + 1].x, P[size_t(n / 2) + 1].z));
            const int block = std::max(int(std::lround(2.0f * float(kCutBlock) / std::max(step, 0.1f))), 4);
            for (int b = 0; b * block < n - 1; ++b) m[key(P[size_t(b * block)].x, P[size_t(b * block)].z)].push_back({ li, b, b * block, std::min((b + 1) * block, n - 1) });
        }
        return m;
    }();
    static const std::vector<CutBlock> none;
    // VIBE_LOG_CUTTINGS=1: where the roads of the whole network are cut into rock: every road with its blocks that got faces, and how long the looking took
    static const bool survey = std::getenv("VIBE_LOG_CUTTINGS") != nullptr;
    if (survey && env) {
        static std::once_flag once;
        std::call_once(once, [&] {
            std::map<int, std::vector<std::pair<int, std::string>>> by;
            const auto t0 = std::chrono::steady_clock::now();
            size_t blocks = 0, faces = 0, rows = 0;
            for (const auto& [k, v] : all)
                for (const CutBlock& B : v) {
                    std::vector<Inst> w; cutting_block(*env, B, w); ++blocks;
                    size_t f = 0; float top = 0.0f;
                    for (const Inst& in : w) if (g_cut_from >= 0 && in.piece >= g_cut_from) ++f; else ++rows;
                    for (const Inst& in : w) top = std::max(top, in.hi.y);
                    if (!f) continue;
                    faces += f;
                    const glm::vec3 p = highway::line_points(B.line)[size_t(B.i0 + B.i1) / 2];
                    char t[96]; std::snprintf(t, sizeof t, "%zu at (%.0f, %.0f) to %.0f m; ", f, double(p.x), double(p.z), double(top - p.y));
                    by[B.line].push_back({ B.b, t });
                }
            log::infof("[cuttings] the network: %zu blocks looked at in %.0f ms: %zu faces of cut rock, %zu walls above them", blocks, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), faces, rows);
            for (auto& [line, v] : by) {
                std::sort(v.begin(), v.end());
                std::string t;
                for (const auto& p : v) t += p.second;
                log::infof("[cuttings] %s (width %.2f), %zu of its blocks: %s", highway::road_id(line).c_str(), double(highway::line_width(line)), v.size(), t.c_str());
            }
        });
    }
    const auto it = all.find(key(x0 + 0.5f * kCell, z0 + 0.5f * kCell));
    return it == all.end() ? none : it->second;
}
// ... and those of the roads between places (engine/cut_roads.h), which come and go.
template <class F> void cut_blocks_of(const Env& env, float x0, float z0, F&& f) {
    if (globe::current().home && highway::ready()) for (const CutBlock& B : cut_blocks(x0, z0, &env)) f(B);
    if (const std::vector<CutBlock>* v = env.roads ? env.roads->in(x0 + 0.5f * kCell, z0 + 0.5f * kCell) : nullptr) for (const CutBlock& B : *v) f(B);
}
void cutting_walls(const Env& env, float x0, float z0, std::vector<Inst>& walls) {
    static const bool off = std::getenv("VIBE_NO_CUT_ROCK") != nullptr;       // the roads' cuttings as bare ground or the hill's own walls, as until 2027-01-01 (to compare)
    if (off) return;
    cut_blocks_of(env, x0, z0, [&](const CutBlock& B) { cutting_block(env, B, walls); });
}
// A road as this rule sees it: where the ground beside it climbs into a wall, and how near to it rock may stand.
struct CutLine {
    struct At { glm::vec2 c{0.0f}, n{0.0f}; float road = 0.0f, foot = 0.0f, deep = 0.0f, low = 0.0f, drop = 0.0f; };      // (foot: m from the line, deep: how far in the crest lies behind it)
    const cut_roads::Road* away;      // (a road between places; else one of the home network)
    const std::vector<glm::vec3>& P;
    int li, n;
    float wide, verge, clear, climbs, least, edge, step, per;      // (of a road between places: to be added to half its width at the point - clear_at ..)
    bool lane;
    CutLine(const Env& env, int line) : away(line < 0 ? &env.roads->of[size_t(-1 - line)] : nullptr), P(away ? away->p : highway::line_points(line)), li(line), n(int(P.size())),
                                        wide(away ? 0.0f : highway::line_width(line)), verge(highway::kVerge * wide), lane(!away && wide < 0.5f && highway::road_id(line) == "castle_lane") {
        clear = lane ? 5.5f * wide + kCutOff : verge + 1.9f; climbs = lane ? kCutFootLane : kCutFoot;
        least = lane ? clear : wide > 0.8f ? clear - 0.4f : 5.5f * wide + 0.9f;      // (no rock nearer: a highway's lamps and signs, a smaller road's posts)
        edge = verge - 0.4f;
        // (the ground beside one of those is level to 1.9 m from the asphalt and climbs slowly from there: sector_roads.cpp bank. Its posts and boards stand within 1.5 m)
        if (away) { clear = 5.5f; least = 1.7f; edge = 1.5f; }
        step = glm::distance(glm::vec2(P[size_t(n / 2)].x, P[size_t(n / 2)].z), glm::vec2(P[size_t(n / 2) + 1].x, P[size_t(n / 2) + 1].z)); per = 1.0f / step;      // (a lane's points lie 2 m apart, a highway's 4)
    }
    float half(int i) const { return away ? away->half[size_t(std::clamp(i, 0, n - 1))] : 0.0f; }
    float clear_at(int i) const { return half(i) + clear; }
    float least_at(int i) const { return half(i) + least; }
    std::string id() const { return away ? away->id : highway::road_id(li); }
    At at(const Env& env, int i, float side, float up) const {      // (up: of the wall from that high on, a row further up)
        i = std::clamp(i, 1, n - 2);
        const float edge = this->edge + half(i);
        At a;
        const glm::vec2 t = glm::normalize(glm::vec2(P[size_t(i) + 1].x - P[size_t(i) - 1].x, P[size_t(i) + 1].z - P[size_t(i) - 1].z) + glm::vec2(1e-6f, 0.0f));
        a.c = glm::vec2(P[size_t(i)].x, P[size_t(i)].z); a.n = glm::vec2(-t.y, t.x) * side; a.road = P[size_t(i)].y;
        float h[30];
        const auto rise = [&](int from, int to) { for (int k = from; k < to; ++k) { const glm::vec2 q = a.c + a.n * (edge + 0.5f * float(k)); h[k] = env.ground(q.x, q.y); } };
        const int within = lane ? 8 : 11;
        rise(0, within + 1);
        int f = 0;
        while (f < within && h[f + 1] - h[f] < climbs) ++f;
        if (f == within) return a;      // (nothing climbs there: most of every road)
        rise(within + 1, 30);
        int c = f + 1;
        while (c < 28 && h[c + 1] - h[c] > 0.72f) ++c;                     // (the sheer part, over 55 degrees: the hill above it is another slope)
        if (h[c] - h[f] < kCutLow) while (c < 28 && h[c + 1] - h[c] > 0.9f * climbs) ++c;
        if (up > 0.0f) {
            const float from = h[f] + up;
            while (f < c && h[f] < from) ++f;
            if (f == c) return a;
        }
        a.foot = edge + 0.5f * float(f); a.deep = 0.5f * float(c - f); a.low = h[f]; a.drop = h[c] - h[f];
        return a;
    }
    // (not at its two ends, where it runs into another road; nor on a bridge, under one, beside a ramp or where it widens for a lane or a bus)
    bool free_road(int i) const {
        if (away) return !away->shut[size_t(std::clamp(i, 0, n - 1))];
        const float way0 = lane ? 70.0f : 24.0f;
        float dk;
        const glm::vec3& p = P[size_t(std::clamp(i, 0, n - 1))];
        return float(i) * step > way0 && float(n - 1 - i) * step > (lane ? 30.0f : 24.0f) && !highway::deck(p.x, p.z, dk) && !highway::ramp_at(p.x, p.z, 14.0f, dk) && highway::bay_widen(p.x, p.z) < 0.1f;
    }
    // How many steps of cut rock stand one above the other on this side from point i0 to i1: none where no wall is; one beside the lane; two beside a road along a
    // hill, whose own rock looks out above them; and all the way up where the road goes through the mountain between sheer sides (over 70 degrees: no hill
    // stands like that by itself).
    int steps(const Env& env, int i0, int i1, float side) const {
        if (lane) return 1;
        bool sheer = false, any = false;
        for (int i = i0; i <= i1 && !sheer; i += 2) { const At a = at(env, i, side, 0.0f); any |= a.drop >= kCutLow; sheer = a.drop > 14.0f && a.drop > 2.75f * a.deep; }
        return sheer ? 6 : any ? 2 : 0;
    }
};
constexpr float kStepUp[] = { 0.0f, kCutRow, 12.0f, 20.5f, 30.0f, 39.5f, 49.0f }, kStepLarge[] = { 1.0f, 1.25f, 1.7f, 1.9f, 1.9f, 1.9f };      // (m over the wall's foot; and how large a face may be drawn that high: who walks there sees it from no nearer)
// The ground the faces stand before, near a cell: the hill's own walls (3a and on) keep off it - great natural blocks hung out over the road from among them.
struct CutStrip { glm::vec2 c, n; float to, top, half; };
void cut_strips(const Env& env, float x0, float z0, std::vector<CutStrip>& out) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            cut_blocks_of(env, x0 + float(dx) * kCell, z0 + float(dz) * kCell, [&](const CutBlock& B) {
                const CutLine L(env, B.line);
                if (L.lane) return;                        // (its one row lies among the hill's own rock)
                for (int sd = 0; sd < 2; ++sd) {
                    const float side = sd ? 1.0f : -1.0f;
                    const int k = L.steps(env, B.i0, B.i1, side), by = std::max(int(std::lround(4.0f * L.per)), 1);
                    for (int i = B.i0; k && i < B.i1; i += by) {
                        const CutLine::At a = L.at(env, i, side, 0.0f);
                        if (a.drop >= 1.6f * kCutLow && L.free_road(i)) out.push_back({ a.c, a.n, a.foot + a.deep + 2.0f, a.low + std::min(kStepUp[k], a.drop), 0.5f * float(by) * L.step + 1.0f });
                    }
                }
            });
}
void cutting_block(const Env& env, const CutBlock& B, std::vector<Inst>& walls) {
    static const bool verbose = std::getenv("VIBE_LOG_CLIFFS") != nullptr;
    const CutLine R(env, B.line);
    using At = CutLine::At;
    const int li = B.line, n = R.n;
    const std::vector<glm::vec3>& P = R.P;
    const bool lane = R.lane;
    const float clear = R.clear_at((B.i0 + B.i1) / 2), step = R.step, per = R.per;
    const auto& taken = R.away && env.beside ? env.beside : env.blocked;
    const auto at = [&](int i, float side, float up) { return R.at(env, i, side, up); };
    const auto free_road = [&](int i) { return R.free_road(i); };
    const std::string id = verbose ? R.id() : std::string();
    // another road, or this one's next bend: no face may stand on its verge
    const auto in_a_road = [&](const glm::vec3& q, float y_road, float own) {
        float d, h, s; int ln = 0;
        // (a road between places, or the next bend of this one: as near as `own`, or behind its verge)
        if (env.roads && env.roads->at.near_edge(q.x, q.z, d, h) && q.y < h + kCutHigh && q.y > h - 0.6f && d < (R.away ? own : 3.1f) - 0.25f) return true;
        if (!globe::current().home || !highway::ready()) return false;
        if (q.y > y_road + kCutHigh || !highway::nearest(q.x, q.z, 40.0f, d, h, s, ln) || q.y > h + kCutHigh || q.y < h - 0.6f) return false;
        const float k = highway::line_width(ln);
        return std::abs(d) * k < (ln == li ? own : k < 0.5f ? 5.5f * k + kCutOff : highway::kVerge * k + 1.9f) - 0.25f;
    };
    // THE FACE ITSELF, as the road's builders left it (the owner: "rocks near castle road are most likely cut when the road was made"): the steep
    // sheared pieces of kCut, one beside the other along ONE line half a metre off the asphalt - not each where the hill would have it -, upright to
    // some 75 degrees, their feet in the verge, their ends one into the next. Each is let down until the ledge behind its crest runs into the slope;
    // where less than two metres of it would be left there is no cutting. What the hill does above it is the natural rock's (the rows below).
    static const bool no_cut = std::getenv("VIBE_NO_ROAD_CUT") != nullptr;      // natural rock beside the castle lane, no cut faces (to compare)
    const int b = B.b, i0 = B.i0, i1 = B.i1;
    const float end = step * float(i1 - i0);
    // (`row`, `from_up`: a cutting deeper than one face is high was dug in steps - the faces of the next row stand on the ledge of the one below, `large` times
    //  as large as somebody beside the road may see them from close by)
    const auto road_cut = [&](float side, int row, float from_up, float large) {
        int last[2] = { -1, -1 };
        float m = 0.0f, last_back = 0.0f, last_off = -1.0f;
        std::vector<std::pair<int, At>> known;             // (the ground is asked for once)
        const auto see = [&](int i) { for (const auto& k : known) if (k.first == i) return k.second; known.push_back({ i, at(i, side, from_up) }); return known.back().second; };
        const auto line = [&](float q) { return std::clamp(i0 + int(std::lround(per * q)), 1, n - 2); };
        // (the line itself so many metres on, not its nearest point: they are two metres apart, and the faces stood with gaps and steps between them)
        const auto on_line = [&](float q) { const float f = std::clamp(float(i0) + per * q, 1.0f, float(n - 2)); const int i = std::min(int(f), n - 3); return glm::mix(P[size_t(i)], P[size_t(i) + 1], f - float(i)); };
        while (m < end) {
            const uint32_t h = hash_u(uint32_t(b) * 64u + uint32_t(m), (side > 0.0f ? 1u : 0u) + 2u * uint32_t(row), 0xC077u);
            if (!lane && last_off > 0.0f && end - m < 2.4f) break;      // (what a smaller last face left: less than one would fit into)
            const At first = see(line(m + 2.0f));
            if (first.drop < kCutLow || !free_road(line(m)) || !free_road(line(m + 7.0f))) { m += 2.0f; last_off = -1.0f; continue; }
            // ONE KIND OF ROCK FOR A HUNDRED METRES: either the finely shattered one (the second photograph) or the two that broke into blocks, turn about.
            // (2027-01-01: all three by chance, and from across a valley the cutting was a row of panels, fine beside coarse)
            const bool fine = h01(hash_u(uint32_t(b / 2), uint32_t(B.line + 64), 0xC071u)) < 0.22f;
            int k = int(h01(hash_u(h, 1u, 1u)) * float(kCutCount)) % kCutCount;
            while (k == last[0] || (k / 2 == 1) != fine || (!fine && (k == last[1] || (last[0] >= 0 && k / 2 == last[0] / 2)))) k = (k + 1) % kCutCount;
            const CutFace& C = g_cut[size_t(k)];
            // as high as the hill is there, the highest as the piece was made
            float drop = 0.0f, foot_off = 0.0f, low = 0.0f, feet = 0.0f;
            for (float q = 1.0f; q < 7.0f; q += 2.0f) { const At a = see(line(m + q)); drop = std::max(drop, a.drop); if (a.drop > 0.5f * kCutLow) { foot_off += a.foot; low += a.low; feet += 1.0f; } }
            if (feet < 1.0f) { m += 2.0f; last_off = -1.0f; continue; }
            // where the wall of the ground begins: the face stands half a metre before it (behind it, in a sheer cutting, nothing of it was to be seen), and
            // goes along with it, never by more than that from one face to the next
            const float clear = R.clear_at(line(m + 2.0f)), least = R.least_at(line(m + 2.0f));
            float off = lane ? clear : std::max(foot_off / feet - (row ? 0.35f + 0.45f * large : 0.5f), least);      // (the larger a face, the deeper its hollows: an upper one lay with half of its rock inside the hill)
            if (!lane && row == 0) off = std::min(off, clear);
            // ONE WALL, NOT A ROW OF PANELS: how far off the road it stands and how steeply, as the ground has it over some twenty metres round the face, so that the next one
            // stands in the same plane. (each by the two metres it began at, and up to half a metre and eight degrees apart: every seven metres an upright edge with its
            // shadow. The owner: "vertical cuts ... looks a bit unnatural")
            float steep = std::atan2(first.drop, std::max(first.deep, 0.5f));
            if (!lane) {
                float w_all = 0.0f, foot_all = 0.0f, steep_all = 0.0f;
                for (float q = -8.0f; q <= 15.0f; q += 2.0f) {
                    const At a = see(line(m + q));
                    const float w = a.drop < 0.5f * kCutLow ? 0.0f : 1.0f - std::abs(q - 3.5f) / 13.0f;
                    w_all += w; foot_all += w * a.foot; steep_all += w * std::atan2(a.drop, std::max(a.deep, 0.5f));
                }
                if (w_all > 0.0f) {
                    off = std::max(foot_all / w_all - (row ? 0.35f + 0.45f * large : 0.5f), least); if (row == 0) off = std::min(off, clear);
                    steep = steep_all / w_all;
                }
            }
            // (the size and the place that leave most of it standing: a smaller face, or one a step further into the hill, has less of a ledge to hide)
            const float most = std::clamp(std::min(0.95f * drop + 0.6f, 6.9f * large * (0.90f + 0.16f * h01(hash_u(h, 2u, 1u)))) / C.H, 0.62f, 1.18f * large);
            Inst in; float in_back = 0.0f, stands = -1e9f, W = C.W, over = 0.0f, best_of = -1e9f;
            for (int trial = 0; trial < 9; ++trial) {
                Inst t;
                t.piece = C.piece; t.why = 11; t.look = 0;
                t.scale = std::max(most * (1.0f - 0.16f * float(trial / 3)), 0.60f);
                if (!lane) {       // (as many as fill what is left of the block, each so much smaller: the last one, moved back to end with it, lay in one plane with its neighbour, and the two came through each other in black combs)
                    const float rest = (end - m) / (kCutFlat * C.W * t.scale);
                    t.scale = std::max(t.scale * rest / std::ceil(rest - 0.02f), 0.60f);
                }
                const float back = lane ? 0.35f * float(trial % 3) : 0.0f, w = C.W * t.scale;
                const float from = std::min(m, end - kCutFlat * w);          // (the last of a block ends with it: the next block begins with one of its own)
                const glm::vec3 l = on_line(from), r = on_line(from + kCutFlat * w), c = on_line(from + 0.5f * kCutFlat * w);
                const glm::vec2 along = glm::normalize(glm::vec2(r.x - l.x, r.z - l.z) + glm::vec2(1e-5f, 0.0f)), nrm = glm::vec2(-along.y, along.x) * side;
                t.yaw = std::atan2(-nrm.x, -nrm.y) + 0.05f * (h01(hash_u(h, 3u, 1u)) - 0.5f);
                t.tilt = (lane ? glm::radians(8.5f) : std::clamp(steep - kNominal + 0.05f, glm::radians(8.5f), glm::radians(17.0f))) + glm::radians((lane ? 3.5f : 1.0f) * h01(hash_u(h, 4u, 1u)));                    // (from the 65 degrees the piece was made for)
                const glm::vec2 right(std::cos(t.yaw), -std::sin(t.yaw));
                t.roll = std::atan2((r.y - l.y) * (glm::dot(right, along) > 0.0f ? 1.0f : -1.0f), kCutFlat * w) + 0.03f * (h01(hash_u(h, 5u, 1u)) - 0.5f);      // (its joints and its crest climb with the road)
                const float y0 = row ? low / feet : c.y;
                t.pos = glm::vec3(c.x + nrm.x * (off + 1.0f), y0 - 0.3f, c.z + nrm.y * (off + 1.0f));
                // out to the line, its foot in the verge
                const float want = off + 0.10f + (lane ? 0.22f : 0.10f) * h01(hash_u(h, 6u, 1u)) + back;
                for (int turn = 0; turn < 2; ++turn) {
                    const glm::mat4 M = transform(t);
                    float nearest = 1e9f;
                    for (const glm::vec3& v : C.skin) {
                        const glm::vec3 q = glm::vec3(M * glm::vec4(v, 1.0f));
                        if (q.y > y0 + kCutHigh || q.y < y0 - 0.4f) continue;
                        float d2 = 1e9f;
                        for (int i = line(from - 4.0f); i < line(from + w + 4.0f); ++i) {
                            const glm::vec2 a(P[size_t(i)].x, P[size_t(i)].z), g = glm::vec2(P[size_t(i) + 1].x, P[size_t(i) + 1].z) - a, e = glm::vec2(q.x, q.z) - a;
                            const glm::vec2 o = e - g * std::clamp(glm::dot(e, g) / std::max(glm::dot(g, g), 1e-6f), 0.0f, 1.0f); d2 = std::min(d2, glm::dot(o, o));
                        }
                        nearest = std::min(nearest, std::sqrt(d2));
                    }
                    if (nearest > 1e8f) break;
                    t.pos.x += nrm.x * (want - nearest); t.pos.z += nrm.y * (want - nearest);
                }
                float foot = 1e9f;
                for (int q = 0; q < 7; ++q) { const glm::vec2 f = glm::vec2(t.pos.x, t.pos.z) + right * ((-0.45f + 0.15f * float(q)) * w); foot = std::min(foot, env.ground(f.x, f.y) - float(q - 3) * 0.15f * w * std::tan(t.roll)); }
                t.pos.y = row ? y0 - 0.9f : foot - 0.25f;       // (an upper one: on the ledge of the one below, not down to the ground before it)
                // down until the ledge's far edge lies in the slope (all but a twentieth of it)
                const glm::mat4 M = transform(t);
                std::vector<float> o;
                for (size_t j = 0; j < C.back.size(); j += std::max<size_t>(C.back.size() / 24, 1)) { const glm::vec3& v = C.back[j]; const glm::vec3 q = glm::vec3(M * glm::vec4(v, 1.0f)); o.push_back(q.y - env.ground(q.x, q.z)); }
                float let = 0.0f;
                if (!o.empty()) { std::sort(o.begin(), o.end()); let = std::max(o[size_t(0.95f * float(o.size() - 1))] + 0.12f, 0.0f); }
                t.pos.y -= let;
                // (it leans: let down, its face would stand as much further back as it leans over that height, a step at either side)
                if (!lane) { const float back_by = let * std::tan(std::max(glm::radians(25.0f) - t.tilt, 0.0f)); t.pos.x -= nrm.x * back_by; t.pos.z -= nrm.y * back_by; }
                const float up = C.H * t.scale - 0.25f - let, good = up - 0.5f * back - (last[0] >= 0 ? 1.6f * std::abs(back - last_back) : 0.0f) - 0.35f * let;      // (one deep in the ground is rock that is drawn for nobody)
                if (good > best_of) { best_of = good; in_back = back; in = t; stands = up; W = w; over = let; }
                if (trial == 0 && let < 0.4f && last_back < 0.3f) break;
            }
            const glm::mat4 M = transform(in);
            const Piece& K = kit()[size_t(in.piece)];
            in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
            for (int q = 0; q < 8; ++q) {
                const glm::vec3 e = glm::vec3(M * glm::vec4((q & 1) ? K.bmax.x : K.bmin.x, (q & 2) ? K.bmax.y : K.bmin.y, (q & 4) ? K.bmax.z : K.bmin.z, 1.0f));
                in.lo = glm::min(in.lo, e); in.hi = glm::max(in.hi, e);
            }
            bool kept = false;
            for (size_t q = 0; q < C.skin.size() && !kept; q += 7) kept = in_a_road(glm::vec3(M * glm::vec4(C.skin[q], 1.0f)), P[size_t(line(m))].y, off - 0.25f - R.half(line(m)));
            for (int q = 0; q < 5 && taken && !kept; ++q) { const glm::vec3 f = glm::vec3(M * glm::vec4((-0.4f + 0.2f * float(q)) * C.W, 0.3f * C.H, -0.3f * C.H * kLeanTan - 0.6f, 1.0f)); kept = taken(f.x, f.z, -1.2f); }
            if (verbose) log::infof("[cuttings] %s block %d side %d CUT %d at %.0f m: wall %.1f m high; %s %.1f m wide (size %.2f) at (%.1f, %.1f, %.1f), let down %.1f m, %.1f m of it stand; %.2f m off, leaning %.1f, turned %.1f%s", id.c_str(), b, side > 0.0f ? 1 : 0, row, double(m), double(drop),
                                    K.name.c_str(), double(W), double(in.scale), double(in.pos.x), double(in.pos.y), double(in.pos.z), double(over), double(stands), double(off), double(glm::degrees(in.tilt)), double(glm::degrees(in.yaw)), kept ? " - kept out" : "");
            if (kept || stands < 1.9f) { m += 2.0f; last_off = -1.0f; continue; }
            in.reach = rock_lod::wall_reach(std::max(C.W, C.H) * in.scale);
            walls.push_back(in);
            last[1] = last[0]; last[0] = k; last_back = in_back; last_off = off;
            m += kCutFlat * W;                             // (its two ends turn back into the hill: the next one's face begins where this one's ends)
        }
    };
    {
        for (int sd = 0; sd < 2; ++sd) {
            const bool cut = !g_cut.empty() && !no_cut;
            const float side = sd ? 1.0f : -1.0f;
            const int steps = cut ? R.steps(env, i0, i1, side) : 1;
            if (!steps) continue;
            for (int k = 0; cut && k < steps; ++k) road_cut(side, k, kStepUp[k], kStepLarge[k]);
            for (int row = cut ? 1 : 0; row < 3; ++row) {
                std::vector<At> w;
                float most = 0.0f;
                for (int i = i0; i <= i1; ++i) { w.push_back(at(i, side, cut ? kStepUp[steps] + float(row - 1) * kCutRow : float(row) * kCutRow)); if (!free_road(i)) w.back().drop = 0.0f; most = std::max(most, w.back().drop); }
                if (most < kCutLow) break;
                const auto wall = [&](float m) { return w[size_t(std::clamp(int(std::lround(m * per)), 0, int(w.size()) - 1))]; };      // (m: metres from the block's start)
                int last[3] = { -1, -1, -1 };
                float m = row % 2 ? 3.0f : 0.0f;
                while (m < end) {
                    const float drop = std::max(wall(m).drop, wall(m + 2.0f).drop);
                    if (drop < kCutLow) { m += 2.0f; continue; }
                    // the pieces that would do, the best first
                    struct Want { const Shape* S; float scale, cost; };
                    std::vector<Want> L;
                    const uint32_t h = hash_u(uint32_t(b) * 64u + uint32_t(m), uint32_t(sd + 2 * row), 0xCA57u);
                    const auto look = [&](const Shape& S) {
                        const float high = std::min(1.12f * drop + 1.1f, kCutRow + 3.4f) * (0.90f + 0.26f * h01(hash_u(h, uint32_t(S.piece), 1u))), scale = high / S.H;
                        if (scale > 1.35f || scale < 0.34f) return;
                        const float W = S.W * scale;
                        float least = drop;
                        for (float q = m; q < m + 0.8f * W; q += 2.0f) least = std::min(least, q <= end ? wall(q).drop : least);
                        const At a = wall(m + 0.4f * W);
                        const float want = beds_climb(glm::vec3(a.c.x + a.n.x * a.foot, a.low, a.c.y + a.n.y * a.foot), -a.n, kNominal);
                        // (a texel of its photograph, cm: one stands a step away from it here)
                        const float texel = 100.0f * W / (kit()[size_t(S.piece)].name[5] == 's' ? 1024.0f : 2048.0f);
                        float cost = h01(hash_u(h, uint32_t(S.piece), 2u)) + 2.0f * std::max(std::abs(want - S.climb) - 0.12f, 0.0f) + 1.6f * std::max(0.55f - least / drop, 0.0f) / 0.55f + (row ? 0.5f : 2.0f) * std::max(texel - 0.55f, 0.0f);
                        for (int k = 0; k < 3; ++k) if (last[k] == S.piece) cost += 1.5f - 0.4f * float(k);
                        L.push_back({ &S, scale, cost });
                    };
                    for (const auto& tier : g_shapes) for (const Shape& S : tier) look(S);
                    for (const auto& tier : g_high) for (const Shape& S : tier) look(S);
                    std::sort(L.begin(), L.end(), [](const Want& a, const Want& b) { return a.cost < b.cost; });
                    Inst best; best.piece = -1; float best_sum = 1e9f, best_w = 0.0f, best_seen = 0.0f;
                    for (size_t k = 0; k < L.size() && k < 6; ++k) {
                        const Shape& S = *L[k].S;
                        const float W = S.W * L[k].scale;
                        const At a = wall(m + 0.4f * W);
                        if (a.drop < 0.6f * kCutLow) continue;
                        Inst in;
                        in.piece = S.piece; in.scale = L[k].scale; in.why = 11; in.look = 0;
                        const glm::vec2 down = -a.n;
                        in.yaw = std::atan2(down.x, down.y) + 0.14f * (h01(hash_u(h, 3u, uint32_t(k))) - 0.5f);
                        const float angle = std::atan2(a.drop, std::max(a.deep, 0.5f));
                        in.tilt = std::clamp(angle - kNominal, -kMaxTilt, 1.3f * kMaxTilt);
                        in.roll = std::clamp(beds_climb(glm::vec3(a.c.x, a.low, a.c.y), down, angle) - S.climb, -0.12f, 0.12f);
                        in.pos = glm::vec3(a.c.x + a.n.x * a.foot, a.low - 0.5f - S.sink * in.scale * 0.5f, a.c.y + a.n.y * a.foot);
                        const Relief& R = g_relief[size_t(S.piece - g_base)];
                        const Piece& K = kit()[size_t(S.piece)];
                        float seen = 0.0f;
                        for (int turn = 0; turn < 4; ++turn) {
                            glm::mat4 M = transform(in);
                            float over = -1e9f;                // (its top over the slope)
                            for (int q = 0; q < 5; ++q) {
                                const glm::vec3 t = glm::vec3(M * glm::vec4((-0.4f + 0.2f * float(q)) * S.W, 0.96f * S.H, -0.96f * S.H * kLeanTan, 1.0f));
                                over = std::max(over, t.y - env.ground(t.x, t.z));
                            }
                            if (over > 0.5f) { in.pos.y -= std::min(over - 0.5f, 1.2f); M = transform(in); }
                            float nearest = 1e9f; int out = 0, all = 0;
                            std::array<float, Relief::N> hang; hang.fill(-1.0f);      // (by column: how far its lowest rock in sight stands over the ground)
                            for (int y = 0; y < Relief::N; ++y)
                                for (int x = 0; x < Relief::N; ++x) {
                                    const float d = R.d[size_t(y) * Relief::N + size_t(x)];
                                    if (d < -1e8f) continue;
                                    const float v = (float(y) + 0.5f) / float(Relief::N) * S.H;
                                    const glm::vec3 q = glm::vec3(M * glm::vec4(glm::mix(K.bmin.x, K.bmax.x, (float(x) + 0.5f) / float(Relief::N)), v, d - v * kLeanTan, 1.0f));
                                    if ((x & 1) && (y & 1)) {
                                        ++all;
                                        if (const float o = q.y - env.ground(q.x, q.z); o > 0.03f) { ++out; if (hang[size_t(x)] < 0.0f) hang[size_t(x)] = o; }
                                    }
                                    if (q.y > a.road + kCutHigh || q.y < a.road - 0.6f) continue;
                                    float d2 = 1e9f, lat = 1e9f;            // (how far off the line: by the point of it nearest)
                                    for (const At& o : w) { const glm::vec2 e(q.x - o.c.x, q.z - o.c.y); if (const float dd = glm::dot(e, e); dd < d2) { d2 = dd; lat = glm::dot(e, o.n); } }
                                    nearest = std::min(nearest, lat);
                                }
                            seen = all ? float(out) / float(all) : 0.0f;
                            // (out of the hill by a metre at most, and only while little of it shows: what is behind it is the block it is made with)
                            float move = seen > (row ? 0.4f : 0.6f) ? 0.0f : turn ? -0.3f : row ? -0.5f : -1.0f;
                            if (nearest < 1e8f) move = std::max(move, clear + 0.25f * h01(hash_u(h, 5u, uint32_t(k))) - nearest);
                            // (and down, where it hangs hollow over its foot: a rock stands on the ground)
                            float gap = 0.0f; int cols = 0;
                            for (const float o : hang) if (o >= 0.0f) { gap += o; ++cols; }
                            const float sag = cols ? std::clamp(gap / float(cols) - 0.35f, 0.0f, 0.9f) : 0.0f;
                            if (std::abs(move) < 0.03f && sag < 0.05f) break;
                            in.pos.x += a.n.x * move; in.pos.z += a.n.y * move; in.pos.y -= sag;
                        }
                        const glm::mat4 M = transform(in);
                        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
                        for (int q = 0; q < 8; ++q) {
                            const glm::vec3 c = glm::vec3(M * glm::vec4((q & 1) ? K.bmax.x : K.bmin.x, (q & 2) ? K.bmax.y : K.bmin.y, (q & 4) ? K.bmax.z : K.bmin.z, 1.0f));
                            in.lo = glm::min(in.lo, c); in.hi = glm::max(in.hi, c);
                        }
                        bool kept = false;                     // (where it stands, not a circle round it: the low wall across the road is no building in its way)
                        for (int q = 0; q < 5 && taken && !kept; ++q) {
                            const glm::vec3 c = glm::vec3(M * glm::vec4((-0.4f + 0.2f * float(q)) * S.W, 0.3f * S.H, -0.3f * S.H * kLeanTan, 1.0f));
                            kept = taken(c.x, c.z, -1.2f);
                        }
                        const float sum = L[k].cost - 3.5f * std::min(seen, 0.65f);
                        if (kept || seen < 0.24f || sum >= best_sum) continue;
                        in.reach = rock_lod::wall_reach(std::max(S.W, S.H) * in.scale);
                        best = in; best_sum = sum; best_w = W; best_seen = seen;
                    }
                    if (best.piece < 0) { m += 2.0f; continue; }
                    if (verbose) {
                        const At a = wall(m + 0.4f * best_w);
                        log::infof("[cuttings] %s block %d side %d row %d at %.0f m: wall %.1f m high, foot %.1f m off; %s %.1f m wide (size %.2f) at (%.1f, %.1f, %.1f): %.0f %% of it shows", id.c_str(), b, sd, row, double(m), double(a.drop), double(a.foot),
                                   kit()[size_t(best.piece)].name.c_str(), double(best_w), double(best.scale), double(best.pos.x), double(best.pos.y), double(best.pos.z), 100.0 * double(best_seen));
                    }
                    walls.push_back(best);
                    last[2] = last[1]; last[1] = last[0]; last[0] = best.piece;
                    m += (best.piece >= g_vary_from ? 0.56f : 0.66f) * best_w;      // (a mountain's wall is ragged: narrower than its box)
                }
            }
        }
    }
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
    struct Smp { glm::vec3 p; glm::vec2 down; float angle; uint32_t key; bool covered, tried; bool high = false; int face = 0; float size = 1.0f; };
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
    static const bool no_high = std::getenv("VIBE_NO_MOUNTAIN_WALLS") != nullptr;      // mountains wear the rows of small walls they had until 2026-12-31
    // (a river's narrow passage, water_course.h At::tight: its walls are dressed as the sea's cliffs are, closely and with broken rock where no wall fits)
    const wc::Course& water = wc::stream(env.water);
    const bool gorge = globe::current().home && wc::narrow_near(water, glm::vec2(x0 + 0.5f * kCell, z0 + 0.5f * kCell), 0.71f * kCell + 34.0f);
    const bool high_here = !gorge && !no_high && !g_high[0].empty() && !in_sea_cliffs(glm::vec3(x0 + 0.5f * kCell, 0.0f, z0 + 0.5f * kCell));
    std::vector<Smp> smp;                                // the cell's own samples on faces big enough
    for (int j = kMargin; j < kMargin + N; ++j)
        for (int i = kMargin; i < kMargin + N; ++i) {
            const int s = idx[size_t(j) * E + i];
            if (s < 0 || comp_n[size_t(comp[size_t(s)])] < kMinFace) continue;
            smp.push_back(all[size_t(s)]);
            smp.back().high = high_here;
            smp.back().face = comp_n[size_t(comp[size_t(s)])];
        }
    out.steep = smp.size();
    // what the faces of a road's cutting stand before is theirs
    if (!smp.empty() && ((globe::current().home && highway::ready()) || env.roads) && cliff_cut_loaded() && !std::getenv("VIBE_NO_ROAD_CUT") && !std::getenv("VIBE_NO_CUT_ROCK")) {
        static thread_local std::vector<CutStrip> strips;
        strips.clear();
        cut_strips(env, x0, z0, strips);
        for (Smp& s : smp)
            for (const CutStrip& t : strips) {
                const glm::vec2 e = glm::vec2(s.p.x, s.p.z) - t.c;
                const float lat = glm::dot(e, t.n);
                if (lat > 0.0f && lat < t.to && s.p.y < t.top && std::abs(glm::dot(e, glm::vec2(-t.n.y, t.n.x))) < t.half) { s.covered = s.tried = true; s.high = false; break; }
            }
    }
    std::sort(smp.begin(), smp.end(), [](const Smp& a, const Smp& b) { return a.key < b.key; });
    // A piece of this size for the rock here: of the bed's own kind if one can be turned to the beds, else any that can.
    const auto pick = [](const Smp& s, int tier, uint32_t h) -> const Shape& {
        const std::vector<Shape>& L = g_shapes[tier];
        const float want = beds_climb(s.p, s.down, s.angle);
        const int rock = bed_rock(s.p);
        const Shape* own[8]; const Shape* any[16]; int n = 0, m = 0;
        for (const Shape& S : L) {
            if (std::abs(want - S.climb) > kMaxRoll) continue;
            if (m < 16) any[m++] = &S;
            if (S.rock == rock && n < 8) own[n++] = &S;
        }
        return n ? *own[h % uint32_t(n)] : m ? *any[h % uint32_t(m)] : L[h % uint32_t(L.size())];
    };
    std::vector<Smp*> fresh;
    fresh.reserve(smp.size());
    const auto cover = [&](const Inst& in, float share = 0.0f) {      // (share: how much of what it covers must be new; 0: rock_lod's rule)
        const glm::mat4 Mi = glm::inverse(transform(in));
        const Piece& P = kit()[size_t(in.piece)];
        const float W = P.bmax.x - P.bmin.x, H = std::max(P.bmax.y, 1.0f);
        const Relief& R = g_relief[size_t(in.piece - g_base)];
        fresh.clear();
        size_t footprint = 0;
        for (Smp& o : smp) {
            const glm::vec3 l = glm::vec3(Mi * glm::vec4(o.p, 1.0f));
            const float off = l.z + l.y * kLeanTan;       // (the ground here, before or behind the piece's plane)
            if (std::abs(off) > .4f * H || R.at((l.x - P.bmin.x) / W, l.y / H) < off + 0.05f) continue;
            ++footprint;
            if (!o.covered) fresh.push_back(&o);
        }
        // Several anchors may lead back to the same face midpoint. Leave
        // narrow gaps for a smaller fit or a glimpse of the native rock.
        if (share > 0.0f ? float(fresh.size()) < std::max(share * float(footprint), 3.0f) : !rock_lod::adds_face(fresh.size(), footprint)) return false;
        for (auto* o : fresh) o->covered = true;
        return true;
    };
    int made = 0;
    const auto scree = [&](const Smp& s, const Face& f) {
        // SCREE: below a tall face, now and then, what has fallen off it - a pile of the rock kit's
        // boulders on the gentler ground at its foot (never on a road, in the water, on a formation)
        if (g_scree[0].empty() || f.drop <= 9.0f) return;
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
    };
    // BROKEN ROCK on the ground's slope: a heap (kind 0, 2, 3) or one block (1), `sunk` of its height in the ground. False: not there.
    const int first_block = g_vary_from - kScanBlocks;
    const auto broken = [&](glm::vec3 at, glm::vec2 down, float angle, int kind, float width, float sunk, uint32_t h, Inst& in) {
        in = Inst{};
        in.piece = first_block + kind; in.why = 11;
        const Piece& P = kit()[size_t(in.piece)];
        const float W = P.bmax.x - P.bmin.x, D = P.bmax.z - P.bmin.z;
        in.scale = width / W;
        in.yaw = std::atan2(down.x, down.y) + 0.9f * (h01(hash_u(h, 2u, 3u)) - 0.5f) + (h01(hash_u(h, 3u, 3u)) < 0.5f ? 3.1415927f : 0.0f);
        const bool turned = std::cos(in.yaw - std::atan2(down.x, down.y)) < 0.0f;
        in.tilt = (turned ? -0.85f : 0.85f) * angle;
        const glm::vec3 up = glm::vec3(transform(in) * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)) / in.scale;
        in.pos = at - up * (sunk * in.scale * P.bmax.y);
        const float r = 0.45f * in.scale * std::max(W, D);
        if ((env.blocked && env.blocked(at.x, at.z, r)) || !clear_of_roads(in)) return false;
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 w = glm::vec3(M * glm::vec4((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        in.reach = rock_lod::wall_reach(in.scale * W);
        return true;
    };
    // THE APRON: broken rock along the foot of a wall, half in the ground, where its rock still hangs out over it: no hard edge against the grass.
    const auto apron = [&](const Shape& S, const Inst& wall, uint32_t h) {
        const float W = S.W * wall.scale;
        const int n = std::clamp(int(W / 6.0f), 1, 3);
        const glm::mat4 M = transform(wall);
        for (int k = 0; k < n && made < kPerCell; ++k) {
            const uint32_t hk = hash_u(h, uint32_t(k), 0xA9F0u);
            glm::vec3 l;
            if (!brow(S, std::clamp((float(k) + 0.15f + 0.7f * h01(hash_u(hk, 1u, 1u))) / float(n), 0.04f, 0.96f), l)) continue;
            glm::vec3 q = glm::vec3(M * glm::vec4(l, 1.0f));
            const auto g = [&](float x, float z) { return env.ground(x, z); };
            if (q.y - g(q.x, q.z) < 2.2f) continue;        // (it goes into the ground there by itself, or as good as)
            const float gx = 0.25f * (g(q.x + 2.0f, q.z) - g(q.x - 2.0f, q.z)), gz = 0.25f * (g(q.x, q.z + 2.0f) - g(q.x, q.z - 2.0f)), sl = std::sqrt(gx * gx + gz * gz);
            if (sl < 0.3f) continue;                       // (level ground: the scree's)
            const glm::vec2 down = glm::vec2(-gx, -gz) / sl;
            q.x += down.x * 0.5f; q.z += down.y * 0.5f; q.y = g(q.x, q.z);
            if (q.y < water_at(env, q.x, q.z) + 0.3f) continue;
            static constexpr int kKind[4] = { 0, 2, 3, 0 };
            Inst in;
            if (!broken(q, down, std::atan(sl), kKind[hk % 4u], std::clamp((0.20f + 0.18f * h01(hash_u(hk, 4u, 1u))) * W, 2.2f, 7.5f), 0.42f, hk, in)) continue;
            out.walls.push_back(in); ++made;
        }
    };
    // 3b. a narrow road's cutting
    cutting_walls(env, x0, z0, out.walls);
    for (const Inst& in : out.walls) { cover(in); ++made; }
    // 3a. the mountains: from the largest down, never the same wall twice within sight of itself
    {
        struct Lay { float scale; int size, most, face; float share; };      // (face: samples - 4 m2 of plan each - a face must have for it)
        static constexpr Lay kLay[] = { { 2.1f, 0, 4, 420, 0.5f }, { 1.65f, 0, 6, 260, 0.45f }, { 1.25f, 0, 9, 140, 0.4f }, { 0.9f, 0, 10, 70, 0.4f }, { 1.1f, 1, 12, 40, 0.4f }, { 0.75f, 1, 12, 0, 0.4f } };
        std::vector<Smp*> high;
        for (Smp& s : smp) if (s.high) { s.tried = true; high.push_back(&s); }
        struct Laid { int piece; glm::vec3 at; };
        std::vector<Laid> laid;
        for (int pass = 0; pass < int(std::size(kLay)) && !high.empty(); ++pass) {
            const Lay& L = kLay[pass];
            int put = 0, tries = 0;
            for (size_t i = 0; i < high.size() && put < L.most && tries < 5 * L.most && made < kPerCell; ++i) {
                const Smp& s = *high[(i + size_t(pass) * 41u) % high.size()];
                if (s.covered || s.face < L.face) continue;
                // (its gentler places stay open here and there, tens of metres at a time: ledges and gullies with the mountain's own ground)
                if (s.angle < 1.09f && rs_vn(glm::vec2(s.p.x, s.p.z) * (1.0f / 31.0f) + glm::vec2(4.7f, -2.1f)) > 0.66f) continue;
                ++tries;
                const uint32_t h = hash_u(s.key, uint32_t(pass), 0x3417u);
                const float want = beds_climb(s.p, s.down, s.angle), scale = L.scale * (0.86f + 0.28f * h01(hash_u(h, 2u, 5u)));
                const Shape* best = nullptr; float most = -1.0f;
                for (const Shape& S : g_high[L.size]) {
                    if (std::abs(want - S.climb) > kMaxRoll) continue;
                    float away = 200.0f;                       // (how far off the last of its kind stands)
                    for (const Laid& o : laid) if (o.piece == S.piece) away = std::min(away, glm::distance(o.at, s.p));
                    const float v = away + 60.0f * h01(hash_u(h, uint32_t(S.piece), 9u));
                    if (v > most) { most = v; best = &S; }
                }
                Inst in;
                if (!best || !fit(env, *best, s.p, s.down, s.angle, scale, h, 0.35f, in, true) || !cover(in, L.share)) continue;
                out.walls.push_back(in); ++made; ++put;
                apron(*best, in, h);
                laid.push_back({ best->piece, s.p });
                if (h01(hash_u(h, 8u, 8u)) < 0.6f) scree(s, measure_face(env, s.p, s.down, st));
            }
        }
    }
    // 3 - 5. the faces, measured, each covered with pieces of its size
    for (Smp& s : smp) {
        if (s.covered || s.tried) continue;
        if (made >= kPerCell) break;
        s.tried = true;
        const Face f = measure_face(env, s.p, s.down, st);
        if (f.drop < 3.0f) continue;                     // (a step, not a face: left to the gap pass if it has neighbours)
        Inst in; bool ok = false;
        // (on a face taller than any piece the rows must not line up into columns: a third of the
        //  anchors start a size down, each piece's size varies, and it is shifted along the contour
        //  by up to a third of its width - the next row's pieces then straddle this row's joints)
        const int first = (f.drop > 30.0f && h01(hash_u(s.key, 5u, 0x77u)) < 0.35f) ? 1 : 0;
        for (int tier = first; tier < 3 && !ok; ++tier) {
            if (g_shapes[tier].empty()) continue;
            const uint32_t h = hash_u(s.key, uint32_t(tier), 0x51u);
            const Shape& S = pick(s, tier, h);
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
        if (h01(hash_u(s.key, 21u, 0x5Cu)) < 0.5f) scree(s, f);
    }
    // 6. the gaps: what is still bare gets a medium piece if one fits (fewer, larger walls: every wall
    //    is a draw of its own - 1400 small ones on the cone at (660, 650) cost ~3 ms), else small ones
    for (Smp& s : smp) {
        if (s.covered || s.high || made >= kPerCell) continue;
        if (g_shapes[2].empty()) break;
        const glm::vec2 t(-s.down.y, s.down.x);
        static const glm::vec2 offs[5] = { {0, 0}, {1.5f, 0}, {-1.5f, 0}, {0, 1.5f}, {0, -1.5f} };   // (along the contour, down the fall line)
        Inst in; bool ok = false;
        for (int k = 0; k < 13 && !ok; ++k) {
            const uint32_t h = hash_u(s.key, uint32_t(k), 0x6A9u);
            if (k < 3) {                                 // (the medium ones first: at the sample, 0.75, 0.6, 0.5)
                if (g_shapes[1].empty()) continue;
                const Shape& S = pick(s, 1, h >> 4);
                ok = fit(env, S, s.p, s.down, s.angle, k == 0 ? 0.75f : k == 1 ? 0.6f : 0.5f, h, 1.0f, in);
                continue;
            }
            const Shape& S = pick(s, 2, h >> 4);
            const int ks = k - 3;
            const glm::vec2 o = t * offs[ks % 5].x + s.down * offs[ks % 5].y;
            const glm::vec2 q(s.p.x + o.x, s.p.z + o.y);
            ok = fit(env, S, glm::vec3(q.x, env.ground(q.x, q.y), q.y), s.down, s.angle, ks < 5 ? 1.25f : 0.9f, h, 1.0f, in);
        }
        if (!ok || !cover(in)) continue;
        out.walls.push_back(in);
        ++made;
    }
    // 7. WHERE NO WALL LIES on the sea cliffs - too gentle for one, bulging, a corner between two - the bare ground showed through as a
    //    smooth patch among the rocks (2026-12-28): broken rock lies there, leaning with the slope.
    if (gorge || in_sea_cliffs(glm::vec3(x0 + 0.5f * kCell, 0.0f, z0 + 0.5f * kCell))) {
        std::vector<Smp> rest;
        for (int j = kMargin; j < kMargin + N; ++j)
            for (int i = kMargin; i < kMargin + N; ++i) {
                const float gx = (hh[size_t(j + 1) * G + i + 2] - hh[size_t(j + 1) * G + i]) / (2.0f * kGrid);
                const float gz = (hh[size_t(j + 2) * G + i + 1] - hh[size_t(j) * G + i + 1]) / (2.0f * kGrid);
                const float sl = std::sqrt(gx * gx + gz * gz), x = gx0 + float(i) * kGrid, z = gz0 + float(j) * kGrid, y = hh[size_t(j + 1) * G + i + 1];
                float size = 1.0f;
                if (sl < 0.90f) continue;      // (42 degrees: from there on the ground is drawn as rock)
                if (gorge) {      // (the walls of the passage only, from close over the water; a brook's in smaller pieces)
                    const wc::At A = wc::at(water, glm::vec2(x, z));
                    if (!A.on || A.tight < 0.3f || y < A.surf + 0.5f) continue;
                    if (!A.big) size = 0.55f;
                } else if (y < water_at(env, x, z) + 2.0f) continue;
                rest.push_back({ glm::vec3(x, y, z), glm::vec2(-gx, -gz) / sl, std::atan(sl), hash_u(uint32_t(int(std::floor(x)) + 65536), uint32_t(int(std::floor(z)) + 65536), 0xB10Cu), false, false });
                rest.back().size = size;
            }
        for (const Inst& in : out.walls) {
            if (in.piece < g_base || in.piece >= g_end) continue;
            const glm::mat4 Mi = glm::inverse(transform(in));
            const Piece& P = kit()[size_t(in.piece)];
            const float W = P.bmax.x - P.bmin.x, H = std::max(P.bmax.y, 1.0f);
            for (Smp& o : rest) {
                const glm::vec3 l = glm::vec3(Mi * glm::vec4(o.p, 1.0f));
                const float off = l.z + l.y * kLeanTan;
                if (std::abs(off) <= .4f * H && g_relief[size_t(in.piece - g_base)].at((l.x - P.bmin.x) / W, l.y / H) >= off + 0.05f) o.covered = true;
            }
        }
        std::sort(rest.begin(), rest.end(), [](const Smp& a, const Smp& b) { return a.key < b.key; });
        for (Smp& s : rest) {
            if (s.covered || made >= kPerCell + 60) continue;
            const uint32_t h = s.key;
            Inst in;
            static constexpr int kKind[8] = { 0, 2, 3, 0, 2, 3, 0, 1 };          // (heaps mostly: one great block has a flat side and stood there like a kite)
            const int kind = kKind[h % 8u];
            if (!broken(s.p, s.down, s.angle, kind, s.size * (kind == 1 ? 1.6f + 1.2f * h01(hash_u(h, 1u, 3u)) : 3.0f + 2.8f * h01(hash_u(h, 1u, 3u))), 0.30f, h, in)) continue;
            const glm::mat4 M = transform(in);
            const Piece& P = kit()[size_t(in.piece)];
            const float W = P.bmax.x - P.bmin.x, D = P.bmax.z - P.bmin.z;
            for (Smp& o : rest) {
                const glm::vec3 l = glm::vec3(glm::inverse(M) * glm::vec4(o.p, 1.0f));
                if (std::abs(l.x) < 0.36f * W && std::abs(l.z) < 0.36f * D && std::abs(l.y) < P.bmax.y) o.covered = true;
            }
            s.covered = true;
            out.walls.push_back(in);
            ++made; ++out.broken;
        }
    }
    // 8. THE EDGE OF A CRAG in the hills (2027-01-01, the owner on the wall beside the coast road: "a bit not part of the mountain"): the walls
    //    ended all at once, in one line against smooth grass, and hung over it here and there. A TOE of broken rock stands under every
    //    foot that still hangs, as high as the gap; and round the whole crag lies a FRINGE of blocks deep in the ground, close and large
    //    at the rock, few and small ten metres off.
    static const bool no_edge = std::getenv("VIBE_NO_CLIFF_EDGE") != nullptr;      // the crags without the broken rock along their edge, as until 2027-01-01 (to compare)
    if (high_here && !no_edge && !out.walls.empty()) {
        struct Rock { Inst in; glm::mat4 inv; const Shape* S; };
        std::vector<Rock> rocks;
        const auto look = [&](const std::vector<Shape>& L, const Inst& in) { for (const Shape& S : L) if (S.piece == in.piece) rocks.push_back({ in, glm::inverse(transform(in)), &S }); };
        for (const Inst& in : out.walls) { for (const auto& L : g_high) look(L, in); for (const auto& L : g_shapes) look(L, in); }
        const auto in_rock = [&](glm::vec3 p, const Rock* but) {
            for (const Rock& K : rocks) {
                if (&K == but || p.x < K.in.lo.x || p.x > K.in.hi.x || p.z < K.in.lo.z || p.z > K.in.hi.z) continue;
                const Piece& P = kit()[size_t(K.in.piece)];
                const glm::vec3 l = glm::vec3(K.inv * glm::vec4(p, 1.0f));
                const float H = std::max(P.bmax.y, 1.0f), off = l.z + l.y * kLeanTan;
                if (std::abs(off) <= .4f * H && g_relief[size_t(K.in.piece - g_base)].at((l.x - P.bmin.x) / (P.bmax.x - P.bmin.x), l.y / H) >= off + 0.05f) return true;
            }
            return false;
        };
        std::vector<Inst> edge;                            
        std::vector<glm::vec3> lie;                        // (x, z, width of what lies there)
        const auto lay = [&](glm::vec3 at, glm::vec2 down, float angle, int kind, float width, float sunk, float apart, uint32_t h) {
            for (const glm::vec3& o : lie) if (glm::distance(glm::vec2(o), glm::vec2(at.x, at.z)) < apart * (o.z + width)) return;
            Inst in;
            if (at.y < water_at(env, at.x, at.z) + 0.3f || !broken(at, down, angle, kind, width, sunk, h, in)) return;
            edge.push_back(in); lie.push_back({ at.x, at.z, width });
        };
        const auto slope = [&](float x, float z) { return glm::vec2(env.ground(x + 1.0f, z) - env.ground(x - 1.0f, z), env.ground(x, z + 1.0f) - env.ground(x, z - 1.0f)) * 0.5f; };
        static constexpr int kKind[8] = { 0, 3, 2, 0, 3, 0, 2, 3 };
        for (const Rock& K : rocks) {
            if (edge.size() >= 40) break;
            const Inst& wall = K.in;
            const glm::mat4 M = transform(wall);
            const int n = std::clamp(int(K.S->W * wall.scale / 3.0f), 2, 6);
            for (int k = 0; k < n; ++k) {
                const uint32_t h = hash_u(uint32_t(int(wall.pos.x * 8.0f) + (1 << 20)), uint32_t(int(wall.pos.z * 8.0f) + (1 << 20)), 0x70Eu + uint32_t(k));
                glm::vec3 l;
                if (!brow(*K.S, (float(k) + 0.2f + 0.6f * h01(h)) / float(n), l)) continue;
                glm::vec3 q = glm::vec3(M * glm::vec4(l, 1.0f));
                const float gap = q.y - env.ground(q.x, q.z);
                if (gap < 0.7f || gap > 7.0f || in_rock(q - glm::vec3(0.0f, 0.55f * gap, 0.0f), &K)) continue;
                const glm::vec2 g = slope(q.x, q.z); const float sl = glm::length(g);
                if (sl < 0.2f) continue;
                q.y = env.ground(q.x, q.z);
                lay(q, -g / sl, std::atan(sl), kKind[h % 8u], std::clamp(1.8f + 1.7f * gap, 2.4f, 8.5f), 0.30f, 0.27f, h);
            }
        }
        // (how far each sample of the cell lies from the rock, over the ground: two sweeps over the 2 m grid)
        std::vector<float> off(size_t(E) * E, 1e9f);
        for (int j = 0; j < E; ++j)
            for (int i = 0; i < E; ++i)
                if (in_rock(glm::vec3(gx0 + float(i) * kGrid, hh[size_t(j + 1) * G + i + 1], gz0 + float(j) * kGrid), nullptr)) off[size_t(j) * E + i] = 0.0f;
        const auto from = [&](int i, int j, int a, int b, float d) { if (a >= 0 && b >= 0 && a < E && b < E) off[size_t(j) * E + i] = std::min(off[size_t(j) * E + i], off[size_t(b) * E + a] + d); };
        for (int j = 0; j < E; ++j) for (int i = 0; i < E; ++i) { from(i, j, i - 1, j, 2.0f); from(i, j, i, j - 1, 2.0f); from(i, j, i - 1, j - 1, 2.83f); from(i, j, i + 1, j - 1, 2.83f); }
        for (int j = E - 1; j >= 0; --j) for (int i = E - 1; i >= 0; --i) { from(i, j, i + 1, j, 2.0f); from(i, j, i, j + 1, 2.0f); from(i, j, i + 1, j + 1, 2.83f); from(i, j, i - 1, j + 1, 2.83f); }
        constexpr float kWide = 11.0f;
        int put = 0;
        for (int step = 0; step < N * N && put < 44; ++step) {
            const int at = (step * 397) % (N * N), i = kMargin + at % N, j = kMargin + at / N;      // (all over the cell, not row by row: 397 is prime to 32 x 32)
            const float d = off[size_t(j) * E + i];
            if (d <= 0.0f || d > kWide) continue;
            const float t = d / kWide;
            glm::vec3 p(gx0 + float(i) * kGrid, 0.0f, gz0 + float(j) * kGrid);
            const uint32_t h = hash_u(uint32_t(int(std::floor(p.x)) + 65536), uint32_t(int(std::floor(p.z)) + 65536), 0xF21Eu);
            if (h01(h) > 0.52f * (1.0f - t) * (1.0f - t) + 0.03f) continue;
            p.x += 1.8f * (h01(hash_u(h, 1u, 1u)) - 0.5f); p.z += 1.8f * (h01(hash_u(h, 2u, 1u)) - 0.5f);
            const glm::vec2 g = slope(p.x, p.z); const float sl = glm::length(g);
            if (sl < 0.35f) continue;                     // (level ground is the scree's)
            p.y = env.ground(p.x, p.z);
            const size_t had = edge.size();
            lay(p, -g / sl, std::atan(sl), kKind[(h >> 9) % 8u], glm::mix(4.6f, 1.2f, std::sqrt(t)) * (0.65f + 0.7f * h01(hash_u(h, 3u, 1u))), 0.46f, 0.22f, h);
            put += int(edge.size() - had);
        }
        out.broken += edge.size();
        out.edge = std::move(edge);
    }
    // 9. THE FLATS at a face's foot and over its crest: old rock lying there (rock_flats.h)
    static const bool no_flats = std::getenv("VIBE_NO_ROCK_FLATS") != nullptr;      // level ground beside a wall without its rocks, as until 2027-01-01 (to compare)
    if (!no_flats) {
        std::vector<glm::vec3> faces;
        for (size_t s = 0; s < all.size(); ++s) if (comp_n[size_t(comp[s])] >= kMinFace) faces.push_back(all[s].p);
        std::vector<const Inst*> stand;
        for (const Inst& in : out.walls) if (in.hi.y - in.lo.y > 2.5f) stand.push_back(&in);
        const float m = float(kMargin) * kGrid;
        for (const Inst& in : instances())
            if (in.piece >= 0 && in.why != 5 && in.why != 8 && in.why != 10 && in.hi.y - in.lo.y > 3.0f && in.lo.x < x0 + kCell + m && in.hi.x > x0 - m && in.lo.z < z0 + kCell + m && in.hi.z > z0 - m) stand.push_back(&in);
        const bool by_face = !faces.empty() || !stand.empty();
        const FlatsGround fg{ hh.data(), G, kGrid, gx0, gz0, kMargin };
        FlatsNear near_face = flats_near(fg, faces, stand);
        const auto land = land_lie::over(gx0, gz0, x0 + kCell + m, z0 + kCell + m, globe::chart_serial(), env.water, globe::current().home,
                                         [&](float x, float z) { return world_drawn_ground_height(x, z, env.water, 6); });
        if (flats_by_land(fg, *land, near_face) || by_face) {
            const size_t had = out.edge.size();
            flats_lay(env, fg, near_face, stand, high_here ? 0.36f : 0.55f, by_face ? 30 : 14, out.edge);
            out.broken += out.edge.size() - had;
        }
    }
    // In the white sandstone country the walls and their scree are that sandstone: its colours from
    // level strata (look 3 -> normal index -12: rock_form.glsl / sandstone_region.glsl sand_strata_key).
    for (auto* L : { &out.walls, &out.edge }) for (Inst& w : *L)
        if (in_sandstone(0.5f * (w.lo + w.hi)) || climate::here(0.5f * (w.lo.x + w.hi.x), 0.5f * (w.lo.z + w.hi.z)).dry > 0.5f) w.look = 3;      // (the deserts' cliffs too)
        else if (in_sea_cliffs(0.5f * (w.lo + w.hi))) w.look = 1;
    for (const Smp& s : smp) if (!s.covered) ++out.bare;
    out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::copy(t_why, t_why + 8, out.why);
    return out;
}

void free_slot(uint32_t s) { g_slots[s].piece = -1; ++g_gen[s]; g_free.push_back(s); --g_live; }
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

float cell_dist(int cx, int cz, glm::vec3 eye) {      // (from the eye and its way ahead, or from a scene's next shot: stream_director.h Second)
    const glm::vec2 m((float(cx) + 0.5f) * kCell, (float(cz) + 0.5f) * kCell);
    const director::Director& dir = director::the();
    const float d = rock_lod::ahead_distance(m.x - eye.x, m.y - eye.z, dir.lead.x, dir.lead.z);
    return dir.second.on ? std::min(d, glm::distance(m, glm::vec2(dir.second.at.x, dir.second.at.z))) : d;
}

}  // namespace

// (strike, dip, how massive: shaders/rock_structure.glsl rs_massive is the third's twin)
glm::vec3 structure_at(float x, float z) {
    const glm::vec2 xz(x, z), g = rock_folds::slope(x, z);
    const glm::vec2 w = glm::vec2(rs_vn(xz * (1.0f / 410.0f) + glm::vec2(3.1f, 7.7f)), rs_vn(xz * (1.0f / 410.0f) + glm::vec2(-11.3f, 2.9f))) - 0.5f;
    const float m = rs_h21(glm::floor((xz + 260.0f * w) * (1.0f / 600.0f)) + glm::vec2(9.0f, -23.0f));
    const float t = std::clamp((m - 0.6f) / 0.15f, 0.0f, 1.0f);
    return glm::vec3(std::atan2(-g.y, -g.x), std::atan(glm::length(g)), t * t * (3.0f - 2.0f * t));
}

static bool file_there(const char* path) { return segpack::file_or_packed_exists(path); }
bool cliff_vary_there() { return file_there(kVaryKit) && file_there(kVaryBake); }
bool cliff_cut_there() { return cliff_vary_there() && file_there(kCutKit) && file_there(kCutBake); }

bool load_cliff_kit(const char* path) {
    if (!load_kit(path, true, &g_base) || g_base < 0) { g_base = -1; return false; }
    // (the mountains' walls, made from these, come right after them; without their file everything is as before them)
    g_vary_from = int(kit().size());
    if (int first = -1; !cliff_vary_there() || !load_kit(kVaryKit, true, &first) || first != g_vary_from || kit().size() != size_t(g_vary_from + kVaryCount)) {
        log::warnf("[cliffs] %s missing or not understood - the mountains wear the small walls (tools/rocks/vary_cliffs.py makes it)", kVaryKit);
        if (kit().size() > size_t(g_vary_from)) drop_kit(size_t(g_vary_from));
    }
    g_cut_from = -1;
    if (g_vary_from + kVaryCount == int(kit().size())) {      // (their numbers follow the mountains': without those there are none)
        const int at = int(kit().size());
        if (int first = -1; cliff_cut_there() && load_kit(kCutKit, true, &first) && first == at && kit().size() == size_t(at + kCutCount)) g_cut_from = at;
        else {
            log::warnf("[cliffs] %s missing or not understood - the castle lane's cutting wears the natural walls (tools/rocks/cut_faces.py makes it)", kCutKit);
            if (kit().size() > size_t(at)) drop_kit(size_t(at));
        }
    }
    g_cut.clear();
    for (int k = 0; g_cut_from >= 0 && k < kCutCount; ++k) {
        CutFace C; C.piece = g_cut_from + k;
        const Piece& P = kit()[size_t(C.piece)];
        C.W = P.bmax.x - P.bmin.x;
        const game::LevelMesh m = P.lod[kLevels - 1].whole();
        for (const auto& v : m.verts) {
            if (v.v < 0.74f) { C.skin.push_back(v.p); C.H = std::max(C.H, v.p.y); }
            else if (v.v > 0.985f && std::abs(v.p.x) < 0.42f * C.W) C.back.push_back(v.p);
        }
        g_cut.push_back(std::move(C));
    }
    g_end = int(kit().size());
    // What each piece is: its kind of rock and how its own beds climb to the right as it was scanned (degrees; measured from its relief).
    static const struct { const char* name; Rock rock; float climb; } what[] = {
        { "scan_l1", kMassive, -4.0f }, { "scan_l2", kBlocks, 5.0f }, { "scan_l3", kSlate, -39.5f }, { "scan_l4", kMassive, -4.0f },
        { "scan_m1", kBlocks, 0.0f }, { "scan_m2", kSlate, 39.5f }, { "scan_m3", kMassive, -3.0f }, { "scan_m4", kBlocks, -6.0f }, { "scan_m5", kMassive, 0.0f },
        { "scan_s1", kSlate, 0.0f }, { "scan_s2", kBlocks, 0.0f }, { "scan_s3", kSlate, -39.5f }, { "scan_s4", kMassive, 0.0f },
    };
    int n = 0;
    g_relief.clear();
    for (size_t p = size_t(g_base); p < kit().size(); ++p) {
        const Piece& P = kit()[p];
        g_relief.push_back(relief_of(P));
        // (a mountain's wall is of the kind it was made from; turned over, its beds climb the other way)
        if (g_cut_from >= 0 && int(p) >= g_cut_from) continue;      // (road_cut's alone)
        const Vary* vary = int(p) >= g_vary_from ? &kVary[p - size_t(g_vary_from)] : nullptr;
        const std::string from = vary ? kit()[size_t(g_base + vary->from)].name : P.name;
        const auto u = std::find_if(std::begin(what), std::end(what), [&](const auto& x) { return from == x.name; });
        if (u == std::end(what)) continue;                   // (the sea stack: no wall)
        const char t = P.name[5];
        const int tier = t == 'l' ? 0 : t == 'm' ? 1 : 2;
        n += !vary;
        Shape S;
        S.piece = int(p);
        S.W = std::max(P.bmax.x - P.bmin.x, 1.0f);
        S.H = std::max(P.bmax.y, 1.0f);
        S.D = std::max(-P.bmin.z - S.H * kLeanTan, 0.5f);
        S.rel = 0.13f * std::min(S.W, S.H) + 0.6f;             // (scan_cliffs_compose.py: how far most of it stands out of the plane)
        S.sink = 0.55f + 0.022f * S.W;                         // (the same)
        S.climb = glm::radians(u->climb);
        S.rock = u->rock;
        if (vary) { S.climb = vary->over ? -S.climb : S.climb; S.sink += 0.9f; g_high[tier].push_back(S); }      // (its outline lies deeper: vary_cliffs.py Bend.sink)
        else g_shapes[tier].push_back(S);
    }
    for (size_t p = 0; p < size_t(g_base); ++p) {
        const std::string& nm = kit()[p].name;
        if (nm.rfind("boulder_l", 0) == 0) g_scree[0].push_back(int(p));
        if (nm.rfind("boulder_m", 0) == 0) g_scree[1].push_back(int(p));
    }
    if (g_scree[1].empty()) g_scree[0].clear();
    log::infof("[cliffs] the cliff kit: %d walls from piece %d, %d for the mountains", n, g_base, (g_cut_from >= 0 ? g_cut_from : g_end) - g_vary_from);
    return n > 0;
}

int cliff_base() { return g_base; }
bool cliff_vary_loaded() { return g_vary_from >= 0 && g_end > g_vary_from; }
bool cliff_cut_loaded() { return g_cut_from >= 0; }
bool cliff_wall_piece(int piece) { return g_base >= 0 && piece >= g_base && piece < g_end; }
bool scanned(int piece) { return cliff_wall_piece(piece) || (piece >= 0 && piece < kBoulders); }
float cliff_steep_tan() { return steep_tan(); }

// THE GROUND CHANGED (2026-12-13, round 2): a height tile came, went or changed (regions.cpp regions_ground_changed) -
// the cells over that box were made on the ground before it (the sea cliffs' tiles stream in after the walls near the
// start were made: walls on the old 40-degree slope). The streamer makes each again, nearest first, and its walls stand until
// then (g_old); a cell being made there now is thrown away when it comes.
void cliff_ground_changed(float x0, float z0, float x1, float z1) {
    auto over = [&](int cx, int cz) { return float(cx) * kCell < x1 && float(cx + 1) * kCell > x0 && float(cz) * kCell < z1 && float(cz + 1) * kCell > z0; };
    for (auto it = g_cells.begin(); it != g_cells.end();) {
        const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
        if (over(cx, cz)) g_old.insert(it->first);
        ++it;
    }
    g_settled = glm::vec2(1e9f);
    for (Job& j : g_jobs) if (j.live) for (auto c : j.cells)
        if (over(c.cx, c.cz)) j.stale = true;
}

static std::shared_ptr<const cut_roads::Near> g_roads;
std::shared_ptr<const cut_roads::Near> cliff_roads() { return g_roads; }
void cliff_roads(std::shared_ptr<const cut_roads::Near> roads) {
    const auto had = std::exchange(g_roads, roads && !roads->of.empty() ? std::move(roads) : nullptr);
    if (!g_roads) return;
    for (const cut_roads::Road& r : g_roads->of) {
        if (had && std::find(had->ids.begin(), had->ids.end(), r.id) != had->ids.end()) continue;      // (beside that one they were made with it)
        for (size_t i = 0; i < r.p.size(); i += 16) cliff_ground_changed(r.p[i].x - 32.0f, r.p[i].z - 32.0f, r.p[i].x + 32.0f, r.p[i].z + 32.0f);
    }
}

// A cell's edge: into slots, or out of them.
static bool edge_stand(Edge& e, bool on) {
    if (on ? !e.slots.empty() || e.rocks.empty() || g_edge_live + e.rocks.size() > kEdgeSlots : e.slots.empty()) return false;
    if (on) for (const Inst& in : e.rocks) { e.slots.push_back(take_slot(in)); ++g_edge_live; }
    else { for (uint32_t s : e.slots) { free_slot(s); --g_edge_live; } e.slots.clear(); }
    return true;
}
// Those near the eye (or the next shot's) stand, the nearest first; those of cells that went, go.
static bool edges_stream(glm::vec3 eye, const director::Second& second) {
    static glm::vec2 last(1e9f);
    const glm::vec2 here(eye.x, eye.z);
    if (!g_edges_new && glm::distance(here, last) < 8.0f) return false;
    last = here; g_edges_new = false;
    bool changed = false;
    std::erase_if(g_edges, [&](auto& e) { if (g_cells.contains(e.first)) return false; changed = edge_stand(e.second, false) || changed; return true; });
    const auto far_off = [&](uint64_t key) {
        const int cx = int(int32_t(uint32_t(key >> 32))), cz = int(int32_t(uint32_t(key & 0xFFFFFFFFu)));
        return std::min(cell_dist(cx, cz, eye), second.on ? cell_dist(cx, cz, second.at) : 1e9f);
    };
    for (auto& [key, e] : g_edges) if (!e.slots.empty() && far_off(key) > kEdgeFree) changed = edge_stand(e, false) || changed;
    for (const float near_ : { 0.45f * kEdgeNear, kEdgeNear })
        for (auto& [key, e] : g_edges) if (e.slots.empty() && !e.rocks.empty() && far_off(key) < near_) changed = edge_stand(e, true) || changed;
    return changed;
}

bool cliff_stream(const CliffEnvFor& env_for, glm::vec3 eye) {
    static const bool off = std::getenv("VIBE_NO_CLIFF_WALLS") != nullptr;
    if (off || g_base < 0 || !env_for) return false;
    static const bool verbose = std::getenv("VIBE_LOG_CLIFFS") != nullptr || std::getenv("VIBE_LOG_ROCKS") != nullptr;
    bool changed = false;
    std::erase_if(g_leaving, [&](Leaving& l) {
        if (--l.frames > 0) return false;
        free_slot(l.slot); return changed = true;
    });
    const glm::vec2 here(eye.x, eye.z);
    const director::Second& second = director::the().second;
    changed = edges_stream(eye, second) || changed;
    if (!any_work() && glm::distance(here, g_settled) < 12.f && g_settled_second == second.key()) return changed;
    for (auto it = g_deferred.begin(); it != g_deferred.end();) {
        const int cx = int(int32_t(it->first >> 32)), cz = int(int32_t(it->first));
        const float d = cell_dist(cx, cz, eye);
        if (walls_live() + kPerCell <= kMaxSlots || d + 32.f < it->second || d > release_range(cx, cz))
            it = g_deferred.erase(it);
        else ++it;
    }
    // Return slots only beyond the visible band and streaming margin.
    for (auto it = g_cells.begin(); it != g_cells.end();) {
        const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
        if (cell_dist(cx, cz, eye) <= release_range(cx, cz)) { ++it; continue; }
        for (uint32_t s : it->second) free_slot(s);
        g_old.erase(it->first);
        changed = changed || !it->second.empty();
        it = g_cells.erase(it);
    }
    // a cell made on the worker: its walls into slots (unless the camera has gone on since)
    for (Job& job : g_jobs) {
        if (!job.live || job.fut.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        job.live = false;
        auto batch = job.fut.get();
        const bool stale = job.stale; job.stale = false;
        for (size_t j = 0; !stale && j < batch.size(); ++j) {
            const auto [cx0, cz0] = job.cells[j];
            const uint64_t key = cell_key(cx0, cz0);
            const float d_new = cell_dist(cx0, cz0, eye);
            const bool again = g_old.contains(key);
            if (d_new > release_range(cx0, cz0) || (g_cells.count(key) && !again)) continue;
            auto& res = batch[j];
            const auto t0 = std::chrono::steady_clock::now();
            // (slots full: the cells farther from the eye than this one give theirs up first - else a
            //  near cliff stayed bare, or half made and never made again, while far ones held the slots;
            //  a cell given up is made again when it is the nearest missing one)
            const size_t standing = again ? g_cells[key].size() : 0, need = res.walls.size() - (std::min)(res.walls.size(), standing);
            if (walls_live() + need > kMaxSlots) {      // (first the ones that were going anyway)
                for (const Leaving& l : g_leaving) free_slot(l.slot);
                changed = changed || !g_leaving.empty();
                g_leaving.clear();
            }
            while (walls_live() + need > kMaxSlots) {
                auto far_it = g_cells.end(); float far_d = d_new;
                for (auto it = g_cells.begin(); it != g_cells.end(); ++it) {
                    const int cx = int(int32_t(uint32_t(it->first >> 32))), cz = int(int32_t(uint32_t(it->first & 0xFFFFFFFFu)));
                    const float d = cell_dist(cx, cz, eye);
                    if (d > far_d && !it->second.empty()) { far_d = d; far_it = it; }
                }
                if (far_it == g_cells.end()) break;
                for (uint32_t s : far_it->second) free_slot(s);
                g_old.erase(far_it->first);
                g_deferred[far_it->first] = far_d;
                g_cells.erase(far_it);
                changed = true;
            }
            g_old.erase(key);
            if (walls_live() + need > kMaxSlots) {
                if (!again) g_deferred[key] = d_new;      // (else: the old ones stay)
                continue;
            }
            Edge& edge = g_edges[key];
            // (made again on the same ground: they stay; else old and new cross over, as the walls do)
            const bool as_was = edge.rocks.size() == res.edge.size() && std::equal(edge.rocks.begin(), edge.rocks.end(), res.edge.begin(), [](const Inst& a, const Inst& b) {
                return a.piece == b.piece && glm::distance(a.pos, b.pos) < .2f && std::abs(a.yaw - b.yaw) < .04f && std::abs(a.scale - b.scale) < .04f; });
            if (!as_was) {
                for (uint32_t s : edge.slots) { g_leaving.push_back({ s, kLeave }); --g_edge_live; }
                edge.slots.clear();
                edge.rocks = std::move(res.edge);
            }
            for (Inst& in : edge.rocks) { const glm::vec3 e = in.hi - in.lo; in.wall_far = std::min(kEdgeSeen, 60.0f * std::max(e.y, 0.5f * std::max(e.x, e.z))); }
            g_edges_new = true;
            auto& cell = g_cells[key];
            std::vector<uint32_t> before = std::move(cell);
            cell.clear();
            size_t kept = 0;
            std::vector<const Inst*> fresh;
            const bool coast = coastal_cell(cx0, cz0);
            for (Inst& in : res.walls) {
                const glm::vec3 extent = in.hi - in.lo;
                const float size = std::max(extent.y, .5f * std::max(extent.x, extent.z));
                in.wall_far = rock_lod::wall_range(size, coast);
                // (one that stood there already, but for a hand's width: nothing is to be seen of it)
                const auto same = std::find_if(before.begin(), before.end(), [&](uint32_t s) {
                    const Inst& w = g_slots[s];
                    return w.piece == in.piece && glm::distance(w.pos, in.pos) < .35f && std::abs(w.yaw - in.yaw) < .04f && std::abs(w.tilt - in.tilt) < .04f && std::abs(w.scale - in.scale) < .04f;
                });
                if (same != before.end()) { cell.push_back(*same); before.erase(same); ++kept; }
                else fresh.push_back(&in);
            }
            // (old and new stand together while the new ones fade in - where there are slots for both: never more than kMaxSlots)
            const bool both = walls_live() + fresh.size() <= kMaxSlots;
            for (uint32_t s : before) { if (both) g_leaving.push_back({ s, kLeave }); else free_slot(s); }
            for (const Inst* in : fresh) cell.push_back(take_slot(*in));
            changed = changed || cell.size() > kept;
            if (verbose && res.steep > 0) {
                log::infof("[cliffs] cell (%d, %d) at %.0f m: %zu steep samples on faces (%zu left bare, %zu heaps laid), %zu walls (%zu stood); made in %.2f ms on the worker, taken in %.3f ms; %zu walls stand; did not fit: buried %d, deep %d, off %d, back %d, top %d, water %d, kept out %d, formation %d",
                           cx0, cz0, double(d_new), res.steep, res.bare, res.broken, cell.size(), kept, res.ms,
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), g_live, res.why[0], res.why[1], res.why[2], res.why[3], res.why[4], res.why[5], res.why[6], res.why[7]);
                for (uint32_t s : cell) {             // (where each stands: a place to look from)
                    const Inst& in = g_slots[s];
                    log::infof("[cliffs]   %s at (%.1f, %.1f, %.1f) front (%.2f, %.2f) tilt %.0f deg size %.2f", kit()[size_t(in.piece)].name.c_str(),
                               double(0.5f * (in.lo.x + in.hi.x)), double(0.5f * (in.lo.y + in.hi.y)), double(0.5f * (in.lo.z + in.hi.z)),
                               double(std::sin(in.yaw)), double(std::cos(in.yaw)), double(glm::degrees(in.tilt)), double(in.scale));
                }
            }
        }
        break;                                             // (the others' next frame)
    }
    Job* idle = nullptr;
    for (Job& j : g_jobs) if (!j.live) idle = &j;
    if (!idle) return changed;
    // Give the nearby cells first use of the worker. Farther away, take
    // adjacent missing cells in the same 128 m square in one pass.
    const int radius = int(std::ceil(kHeadlandLoad / kCell)) + 1;
    auto missing = [](int x, int z) {
        const auto key = cell_key(x, z);
        return (!g_cells.contains(key) || g_old.contains(key)) && !g_deferred.contains(key) && !in_work(x, z);
    };
    float best = 1e30f; int bx = 0, bz = 0;
    // (round the camera first, but every other time round the next shot's place: while the camera flies something is always missing round it)
    static bool turn = false;
    turn = !turn && second.on;
    for (const glm::vec3 from : { turn ? second.at : eye, second.on && !turn ? second.at : eye }) {
    if (best < 1e29f) break;
    const int ex = int(std::floor(from.x / kCell)), ez = int(std::floor(from.z / kCell));
    // (the way ahead's cells too: how many more on each side)
    const glm::vec3 lead = director::the().lead;
    const float way = std::min(1.0f, rock_lod::kLeadMost / std::max(std::hypot(lead.x, lead.z), 1.0f));
    const int ax = int(std::round(lead.x * way / kCell)), az = int(std::round(lead.z * way / kCell));
    for (int dz = -radius + std::min(az, 0); dz <= radius + std::max(az, 0); ++dz)
        for (int dx = -radius + std::min(ax, 0); dx <= radius + std::max(ax, 0); ++dx) {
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
    if (best > 1e29f) { if (!any_work()) { g_settled = here; g_settled_second = second.key(); } return changed; }
    g_settled = glm::vec2(1e9f);
    Job& job = *idle;
    job.cells = {{bx, bz}};
    const int side = best < 224.f ? 1 : 2;
    const int x0 = bx & -side, z0 = bz & -side;
    for (int z = z0; z < z0 + side; ++z)
        for (int x = x0; x < x0 + side; ++x)
            if ((x != bx || z != bz) && missing(x, z) &&
                cell_dist(x, z, eye) <= rock_lod::wall_load(coastal_cell(x, z)))
                job.cells.push_back({x, z});
    const float pad = float(kMargin) * kGrid + 30.0f;
    Env env = env_for(glm::vec2(float(x0) * kCell - pad, float(z0) * kCell - pad),
                      glm::vec2(float(x0 + side) * kCell + pad, float(z0 + side) * kCell + pad));
    if (!env.ground) return changed;
    job.live = true; job.stale = false;
    job.fut = std::async(std::launch::async, [env = std::move(env), cells = job.cells] {
        jobs::Background bg;
        std::vector<CellOut> batch;
        batch.reserve(cells.size());
        for (auto c : cells) batch.push_back(make_cell(env, c.cx, c.cz));
        return batch;
    });
    return changed;
}


// THE CHART WAS LEFT (a jump, a drive into the next one): what is being made reads the ground of a chart the engine is no longer in, so it is
// thrown away when it comes. Nobody waits for it - four cells are up to half a second (2026-12-30: that stood in the first frame of a jump).
void cliff_leave() { for (Job& j : g_jobs) if (j.live) j.stale = true; }

void cliff_rechart(glm::ivec2 tiles, bool drop) {
    cliff_leave();
    g_deferred.clear();
    for (const Leaving& l : g_leaving) free_slot(l.slot);
    g_leaving.clear();
    g_settled = glm::vec2(1e9f);
    if (drop) {
        for (const auto& c : g_cells) for (uint32_t s : c.second) free_slot(s);
        g_cells.clear(); g_old.clear();
        for (auto& e : g_edges) edge_stand(e.second, false);
        g_edges.clear();
        return;
    }
    static_assert(int(globe::kTile) % int(kCell) == 0);      // (a cell of one chart is a cell of the next)
    const glm::ivec2 step = tiles * (int(globe::kTile) / int(kCell));
    const auto moved = [&](uint64_t key) { return cell_key(int(int32_t(uint32_t(key >> 32))) - step.x, int(int32_t(uint32_t(key & 0xFFFFFFFFu))) - step.y); };
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    for (auto& c : g_cells) cells.emplace(moved(c.first), std::move(c.second));
    g_cells = std::move(cells);
    std::unordered_set<uint64_t> old;
    for (uint64_t k : g_old) old.insert(moved(k));
    g_old = std::move(old);
    const glm::vec3 d(float(double(tiles.x) * globe::kTile), 0.0f, float(double(tiles.y) * globe::kTile));
    for (Inst& in : g_slots) if (in.piece >= 0) { in.pos -= d; in.lo -= d; in.hi -= d; }
    std::unordered_map<uint64_t, Edge> edges;
    for (auto& e : g_edges) {
        for (Inst& in : e.second.rocks) { in.pos -= d; in.lo -= d; in.hi -= d; }
        edges.emplace(moved(e.first), std::move(e.second));
    }
    g_edges = std::move(edges); g_edges_new = true;
}

void cliff_wait() {
    for (Job& j : g_jobs) if (j.live) { j.fut.wait(); j.live = false; j.fut = {}; }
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
