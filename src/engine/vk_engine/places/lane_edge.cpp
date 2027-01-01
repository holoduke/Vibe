// The edge of a narrow road at a drop: a low dry-stone wall (see lane_edge.h).
//
// WHERE. A station every 2 m of the line. On each side: the fall of the drawn ground from the
// road to the lowest point within 4 m beyond the verge. More than kDrop of fall = a drop, and a
// wall is wanted there; nowhere else. Not on a bridge (it has its parapets), not where another
// road joins or crosses, not where the caller says no (the car park's entrance). A gap of up to
// two stations between two walls is closed, a wall shorter than four stations is none.
//
// WHAT. A wall laid from a photograph of one (2027-01-01; the owner on the rounded blocks that stood here: "I don't like
// them a lot. Can we make better ones. Like photorealistic ones"). tools/rocks/lane_wall.py makes the kit: two lengths of
// 4 m, 2 m high, every stone standing out as the photograph's own depth was measured, and single stones for the top. Here:
// two faces of it along the wall's line, each length one of four (either row, begun at its top or a metre down: their ends
// are all alike), a little thicker toward the foot; from under the stones on top down into the ground - on the side of the
// drop as far as that lies lower, so no bare bank of fill shows; closed at its ends by the same; stones laid across the
// top, one or two to its thickness. What would lie under the ground is not made.
//
// All of it is a function of the line and the metre along it (a hash): a stretch can be made, freed and made again and is
// the same, and two stretches meet without a seam (a triangle belongs to the stretch its middle lies in).
#include "engine/vk_engine/lane_edge.h"
#include "engine/highway.h"
#include "engine/log.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace vibe::lane_edge {

namespace {

constexpr float  kDrop = 1.5f;            // m of fall ...
constexpr float  kWithin = 4.0f;          // ... within this far beyond the verge
constexpr float  kOut = 0.50f;            // the wall's middle, beyond the verge's edge
constexpr size_t kStretch = 60;           // stations a stretch (120 m)
constexpr float  kCarHalf = 0.20f;        // a car's box: half its thickness, and its height
constexpr float  kTop = 0.78f;            // the wall's height over its foot (colliders)
constexpr float  kFace = 0.64f;           // its two faces' height over the foot; the stones on top make the rest
constexpr float  kThick = 0.20f;          // half its thickness under those
constexpr float  kLength = 4.0f, kHigh = 2.0f;      // m: a length of the kit
constexpr int    kTexWall = 98;           // (vk_engine.h kTexLaneWall)

struct St {
    glm::vec3 p; glm::vec2 t; float run; int line;
    uint8_t   want[2] = { 0, 0 };         // a wall on the left (0) / right (1) of the line's direction
    uint8_t   end[2] = { 0, 0 };          // ... and this is the first or last station of one
    glm::vec3 base[2];                    // the wall's foot there (middle of its thickness), at the height of the road's edge
    float     at[2] = { 0.0f, 0.0f };     // m along that line from the road's beginning
    float     low[2][2] = {};             // the drawn ground at the wall's two faces: on the road's side, and on the side of the drop
};
std::vector<St> g_st;
std::vector<collision::AABB> g_walk;
bool g_made = false;

uint32_t hash_u(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed | 1u) {}
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) / 16777216.0f; }
    float in(float a, float b) { return a + (b - a) * (*this)(); }
};

bool seg(size_t i, int sd) {              // a piece of wall from station i to i + 1 on side sd
    return i + 1 < g_st.size() && g_st[i].line == g_st[i + 1].line && g_st[i].want[sd] && g_st[i + 1].want[sd];
}
// A point of the wall's foot line: station i, a share f of the way to the next (f may pass 1
// into the next piece, when there is one).
glm::vec3 foot(size_t i, int sd, float f) {
    while (f > 1.0f && seg(i + 1, sd)) { f -= 1.0f; ++i; }
    return glm::mix(g_st[i].base[sd], g_st[i + 1].base[sd], std::min(f, 1.0f));
}

// THE KIT (assets/terrain_pbr/lane_wall/lane_wall.bin; read once, by the worker that makes the first stretch).
struct FaceV { float x, y, z, u, v; };                       // m from its left, m from its top, how far it stands out
struct CapV { glm::vec3 p, n; float u, v; };                 // lying on its back: z up; below -1 a share of its height down its side (x 10)
template <class V> struct Piece { std::vector<V> v; std::vector<uint32_t> i; };
struct Kit { std::vector<Piece<FaceV>> face; std::vector<Piece<CapV>> cap; std::vector<glm::vec2> size; };

const Kit& kit() {
    static const Kit k = [] {
        Kit o;
        for (const char* root : { "", "../", "../../" }) {
            std::ifstream f(std::string(root) + "assets/terrain_pbr/lane_wall/lane_wall.bin", std::ios::binary);
            if (!f) continue;
            const std::vector<char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            size_t at = 0; bool ok = b.size() >= 16 && std::memcmp(b.data(), "LWL1", 4) == 0;
            auto take = [&](void* to, size_t n) { ok = ok && at + n <= b.size(); if (ok && n) std::memcpy(to, b.data() + at, n); at += n; };
            auto piece = [&](auto& p) {
                uint32_t n[2] = {}; take(n, sizeof n);
                if (!ok || n[0] > 1000000u || n[1] > 3000000u) { ok = false; return; }
                p.v.resize(n[0]); p.i.resize(n[1]); take(p.v.data(), p.v.size() * sizeof(p.v[0])); take(p.i.data(), p.i.size() * 4);
                for (uint32_t q : p.i) ok = ok && q < n[0];
            };
            uint32_t h[4] = {}; take(h, sizeof h);
            for (uint32_t n = 0; ok && n < h[1]; ++n) piece(o.face.emplace_back());
            for (uint32_t n = 0; ok && n < h[2]; ++n) {
                piece(o.cap.emplace_back());
                glm::vec2 lo(1e9f), hi(-1e9f);
                for (const CapV& q : o.cap.back().v) { lo = glm::min(lo, glm::vec2(q.p)); hi = glm::max(hi, glm::vec2(q.p)); }
                o.size.push_back(hi - lo);
            }
            if (!ok) o = {};
            break;
        }
        if (o.face.empty() || o.cap.empty()) { o = {}; log::errorf("[lane] assets/terrain_pbr/lane_wall/lane_wall.bin is missing or broken: the narrow roads' walls are not drawn"); }
        return o;
    }();
    return k;
}

// A whole wall, from its first station to its last, whatever stretches it runs through.
struct Wall {
    int sd; size_t i0, i1; float s0, s1, sg;
    Wall(size_t i, int side) : sd(side), i0(i), i1(i + 1), sg(side ? 1.0f : -1.0f) {
        while (i0 > 0 && seg(i0 - 1, sd)) --i0;
        while (seg(i1, sd)) ++i1;
        s0 = g_st[i0].at[sd]; s1 = g_st[i1].at[sd];
    }
    struct At { glm::vec3 p, out; glm::vec2 low; };          // its foot, the way off the road, the ground at its two faces
    At operator()(float s) const {
        size_t a = i0, b = i1;
        while (b - a > 1) { const size_t m = (a + b) / 2; (g_st[m].at[sd] <= s ? a : b) = m; }
        const St &p = g_st[a], &q = g_st[b];
        const float f = std::clamp((s - p.at[sd]) / std::max(q.at[sd] - p.at[sd], 0.01f), 0.0f, 1.0f);
        const glm::vec2 t = glm::normalize(glm::mix(p.t, q.t, f));
        return { glm::mix(p.base[sd], q.base[sd], f), glm::vec3(-t.y * sg, 0.0f, t.x * sg),
                 glm::mix(glm::vec2(p.low[sd][0], p.low[sd][1]), glm::vec2(q.low[sd][0], q.low[sd][1]), f) };
    }
    // (laid by eye, not by a string: its top goes up and down a hand's width)
    float top(float s) const { return kFace + 0.022f * std::sin(s * 0.83f + float(i0)) + 0.016f * std::sin(s * 2.1f + 1.7f * float(i0)); }
};
// Half its thickness, `d` under its faces' top; outer: on the side of the drop.
float half_at(float d, bool outer) { return kThick + (outer ? 0.10f : 0.05f) * std::min(d, 2.0f); }

void put(game::LevelMesh& m, glm::vec3 p, glm::vec3 n, float u, float v) {
    m.verts.push_back({ p, n, u, v }); m.bmin = glm::min(m.bmin, p); m.bmax = glm::max(m.bmax, p);
}

// One length of the kit as a face: `at(x, d, z, p, n)` says where the point x along it, d under its top and z out of it
// lies (and moves x and d back to the face's edges), false = under the ground. `own(x)`: is a triangle with its middle
// there this stretch's. `turned`: the picture runs the other way.
template <class AtF, class Own>
void face(game::LevelMesh& m, const Piece<FaceV>& f, float from, bool turned, const AtF& at, const Own& own) {
    std::vector<uint32_t> id(f.v.size());
    for (float lift = -from; lift < 3.0f; lift += kHigh) {           // (the picture over again under itself)
        std::fill(id.begin(), id.end(), 0xFFFFFFFFu);
        bool any = false;
        for (size_t t = 0; t + 2 < f.i.size(); t += 3) {
            const FaceV* q[3] = { &f.v[f.i[t]], &f.v[f.i[t + 1]], &f.v[f.i[t + 2]] };
            if (std::max({ q[0]->y, q[1]->y, q[2]->y }) + lift <= 0.0f || !own((q[0]->x + q[1]->x + q[2]->x) / 3.0f)) continue;
            glm::vec3 p[3], n[3]; float x[3], d[3]; bool in = false;
            for (int k = 0; k < 3; ++k) { x[k] = q[k]->x; d[k] = q[k]->y + lift; in |= at(x[k], d[k], q[k]->z, p[k], n[k]); }
            if (!in || glm::length(glm::cross(p[1] - p[0], p[2] - p[0])) < 1e-7f) continue;
            uint32_t v[3];
            for (int k = 0; k < 3; ++k) {
                uint32_t& w = id[f.i[t + size_t(k)]];
                if (w == 0xFFFFFFFFu) { w = uint32_t(m.verts.size()); put(m, p[k], n[k], q[k]->u + (x[k] - q[k]->x) / kLength, q[k]->v + (d[k] - lift - q[k]->y) / (2.0f * kHigh)); }
                v[k] = w;
            }
            m.idx.insert(m.idx.end(), { v[0], turned ? v[2] : v[1], turned ? v[1] : v[2] });
            any = true;
        }
        if (!any && lift >= 0.0f) break;
    }
}

// A stone on the top: `size` m along `ax` and along `az` (level, square to each other), `high` m high, standing on p.
void cap(game::LevelMesh& m, const Kit& K, uint32_t seed, glm::vec3 p, glm::vec3 ax, glm::vec3 az, glm::vec2 size, float high) {
    Rng r(seed);
    // (of three, the one whose shape fits the place best; lying either way round)
    size_t best = 0; bool across = false; float fit = 1e9f;
    for (int k = 0; k < 3; ++k) {
        const size_t c = std::min(size_t(r() * float(K.cap.size())), K.cap.size() - 1);
        for (int w = 0; w < 2; ++w) {
            const glm::vec2 d = w ? glm::vec2(K.size[c].y, K.size[c].x) : K.size[c];
            const float e = std::abs(std::log((size.x / d.x) / (size.y / d.y)));
            if (e < fit) { fit = e; best = c; across = w != 0; }
        }
    }
    const glm::vec2 d = K.size[best];
    const float yaw = r.in(-0.10f, 0.10f) + (r() < 0.5f ? 3.14159265f : 0.0f), cy = std::cos(yaw), sy = std::sin(yaw), tx = r.in(-0.07f, 0.07f), tz = r.in(-0.07f, 0.07f);
    const glm::vec3 X = ax * cy + az * sy, Z = az * cy - ax * sy, up = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + X * tx + Z * tz);
    // (the stone's own x and y on the wall: a turn by a right angle keeps its outside out)
    const glm::vec3 ex = (across ? Z * (size.y / d.x) : X * (size.x / d.x)), ey = (across ? X * (size.x / d.y) : -Z * (size.y / d.y));
    const float thick = 0.5f * (glm::length(ex) + glm::length(ey));
    const glm::vec3 nx = glm::normalize(ex), ny = glm::normalize(ey);
    const bool turned = glm::dot(glm::cross(nx, ny), up) < 0.0f;
    const uint32_t b = uint32_t(m.verts.size());
    for (const CapV& q : K.cap[best].v) {
        const float y = q.p.z < -1.0f ? high * (1.0f + 0.1f * q.p.z) : high + q.p.z * thick;
        put(m, p + ex * q.p.x + ey * q.p.y + up * y, glm::normalize(nx * q.n.x + ny * q.n.y + up * q.n.z), q.u, q.v);
    }
    const std::vector<uint32_t>& I = K.cap[best].i;
    for (size_t t = 0; t + 2 < I.size(); t += 3) m.idx.insert(m.idx.end(), { b + I[t], b + I[t + (turned ? 2 : 1)], b + I[t + (turned ? 1 : 2)] });
}

}  // namespace

bool made() { return g_made; }
const std::vector<collision::AABB>& walker_boxes() { return g_walk; }

void make(const Ground& ground, const std::function<bool(float, float)>& no_wall) {
    g_made = true;
    g_st.clear(); g_walk.clear();
    if (std::getenv("VIBE_NO_LANE_ROCKS")) return;
    for (int li = 1; li < highway::line_count(); ++li) {
        if (highway::line_is_ramp(li)) continue;      // (a ramp: no walls of its own)
        if (std::abs(highway::line_width(li) - highway::kCutK) < 0.005f) continue;      // (a cut track: its fill is earth at 1 : 1.5, no blocks or boulders - cut_track.h carve)
        const std::vector<glm::vec3>& P = highway::line_points(li);
        const float verge = highway::kVerge * highway::line_width(li);
        const size_t first = g_st.size();
        float run = 0.0f, since = 1e9f;
        for (size_t i = 1; i + 1 < P.size(); ++i) {
            const float dl = glm::distance(glm::vec2(P[i].x, P[i].z), glm::vec2(P[i - 1].x, P[i - 1].z));
            run += dl; since += dl;
            if (since < 2.0f) continue;
            since = 0.0f;
            St s; s.p = P[i]; s.run = run; s.line = li;
            s.t = glm::normalize(glm::vec2(P[i + 1].x - P[i - 1].x, P[i + 1].z - P[i - 1].z) + glm::vec2(1e-6f, 0.0f));
            g_st.push_back(s);
        }
        const size_t last = g_st.size();
        for (int sd = 0; sd < 2; ++sd) {
            const float sg = sd ? 1.0f : -1.0f;
            for (size_t i = first; i < last; ++i) {
                St& s = g_st[i];
                const glm::vec2 c(s.p.x, s.p.z), nrm(-s.t.y * sg, s.t.x * sg);
                const glm::vec2 b = c + nrm * (verge + kOut);
                // the wall's foot: level with the road's edge (the shelf)
                s.base[sd] = glm::vec3(b.x, s.p.y - 0.06f, b.y);
                s.at[sd] = i > first ? g_st[i - 1].at[sd] + glm::distance(g_st[i - 1].base[sd], s.base[sd]) : 0.0f;
                for (int k = 0; k < 2; ++k) { const glm::vec2 q = b + nrm * (k ? 0.32f : -0.25f); s.low[sd][k] = ground(q.x, q.y); }
                // THE RULE: how far the ground falls within kWithin beyond the verge
                float low = 1e9f;
                for (float o = 1.0f; o <= kWithin + 0.01f; o += 1.0f) { const glm::vec2 q = c + nrm * (verge + o); low = std::min(low, ground(q.x, q.y)); }
                if (s.p.y - low < kDrop) continue;
                float d, h, al; int ln = 0;
                if (!highway::nearest(c.x, c.y, 4.0f, d, h, al, ln) || ln != li) continue;       // (where this road meets a wider one)
                float dk; if (highway::deck(c.x, c.y, dk) || highway::deck(b.x, b.y, dk)) continue;   // (on a bridge)
                if (highway::slip_lane_at(b.x, b.y, 7.0f)) continue;                             // (a slip lane leaves or joins here)
                if (highway::distance(b.x, b.y) < highway::kVerge + 0.4f) continue;             // (on a road: another, or this one again round a hairpin)
                if (no_wall && (no_wall(b.x, b.y) || no_wall(c.x, c.y))) continue;
                s.want[sd] = 1;
            }
            auto W = [&](size_t i) -> uint8_t& { return g_st[i].want[sd]; };
            // (a gap of one or two stations is closed - unless it is one that must stay open)
            auto open = [&](size_t i) {
                const St& s = g_st[i]; float dk;
                return highway::deck(s.p.x, s.p.z, dk) || (no_wall && (no_wall(s.base[sd].x, s.base[sd].z) || no_wall(s.p.x, s.p.z)));
            };
            for (size_t i = first + 1; i + 1 < last; ++i) {
                if (W(i) || !W(i - 1) || open(i)) continue;
                if (W(i + 1)) W(i) = 1;
                else if (i + 2 < last && W(i + 2) && !open(i + 1)) { W(i) = 1; W(i + 1) = 1; }
            }
            // (a wall under four stations long is none)
            for (size_t i = first; i < last;) {
                if (!W(i)) { ++i; continue; }
                size_t j = i; while (j < last && W(j)) ++j;
                if (j - i < 4) for (size_t k = i; k < j; ++k) W(k) = 0;
                else { g_st[i].end[sd] = 1; g_st[j - 1].end[sd] = 1; }
                i = j;
            }
        }
    }
    // Solid for a walker: upright boxes half a metre along the wall.
    int pieces = 0; float metres = 0.0f;
    for (int sd = 0; sd < 2; ++sd)
        for (size_t i = 0; i + 1 < g_st.size(); ++i) {
            if (!seg(i, sd)) continue;
            ++pieces; metres += glm::distance(g_st[i].base[sd], g_st[i + 1].base[sd]);
            for (int k = 0; k < 4; ++k) {
                const glm::vec3 a = foot(i, sd, float(k) * 0.25f), b = foot(i, sd, float(k + 1) * 0.25f);
                const glm::vec3 lo = glm::min(a, b) - glm::vec3(0.24f, 0.3f, 0.24f), hi = glm::max(a, b) + glm::vec3(0.24f, kTop, 0.24f);
                g_walk.push_back({ lo, hi });
            }
        }
    log::infof("[lane] dry-stone wall where the ground falls more than %.1f m within %.0f m of the verge: %.0f m of it in %d pieces (%zu stations)",
               double(kDrop), double(kWithin), double(metres), pieces, g_st.size());
    if (std::getenv("VIBE_LOG_LANE")) {
        for (int sd = 0; sd < 2; ++sd)
            for (size_t i = 0; i < g_st.size();) {
                if (!g_st[i].want[sd]) { ++i; continue; }
                size_t j = i; while (j + 1 < g_st.size() && seg(j, sd)) ++j;
                log::infof("[lane] wall, %s side: %.0f m, from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)", sd ? "right" : "left", double(g_st[j].run - g_st[i].run),
                           double(g_st[i].base[sd].x), double(g_st[i].base[sd].y), double(g_st[i].base[sd].z), double(g_st[j].base[sd].x), double(g_st[j].base[sd].y), double(g_st[j].base[sd].z));
                i = j + 1;
            }
    }
}

size_t stretch_count() { return g_st.size() < 2 ? 0 : (g_st.size() - 1) / kStretch + 1; }
glm::vec3 stretch_middle(size_t c) { return g_st[std::min(c * kStretch + kStretch / 2, g_st.size() - 1)].p; }
bool stretch_has_wall(size_t c) {
    for (size_t i = c * kStretch; i < std::min((c + 1) * kStretch, g_st.size()); ++i) if (seg(i, 0) || seg(i, 1)) return true;
    return false;
}

void build_stretch(size_t c, const Ground&, std::vector<game::LevelMesh>& out) {
    const Kit& K = kit();
    if (K.face.empty()) return;
    game::LevelMesh m, top;                // (its faces; the stones on top, which the weather has made darker)
    size_t caps = 0;
    const size_t first = c * kStretch, last = std::min((c + 1) * kStretch, g_st.size());
    for (int sd = 0; sd < 2; ++sd)
        for (size_t i = first; i < last; ++i) {
            if (!seg(i, sd)) continue;
            size_t j = i; while (j < last && seg(j, sd)) ++j;            // (from station i to station j: what this stretch has of the wall)
            const Wall W(i, sd);
            const float a = i == W.i0 ? -1e9f : g_st[i].at[sd], b = j == W.i1 ? 1e9f : g_st[j].at[sd];
            const auto mine = [&](float s) { return s >= a && s < b; };
            const uint32_t key = hash_u(uint32_t(W.i0), uint32_t(sd), 71u);
            const int n0 = int(std::floor((std::max(a, W.s0) - 0.5f) / kLength)), n1 = int(std::floor((std::min(b, W.s1) + 0.5f) / kLength));
            for (int n = n0; n <= n1; ++n) {
                const float s0 = float(n) * kLength;
                // -- its two faces --
                for (int o = 0; o < 2; ++o) {
                    const uint32_t h = hash_u(key, uint32_t(n + 4096), uint32_t(o));
                    // (right as one sees it from before the face: does the line run that way?)
                    const Wall::At w = W(s0 + 0.5f * kLength);
                    const glm::vec3 to = o ? w.out : -w.out, right = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), to);
                    const glm::vec3 on = W(s0 + 2.5f).p - W(s0 + 1.5f).p;
                    face(m, K.face[(h >> 4) % K.face.size()], (h >> 9) & 1u ? 1.0f : 0.0f, glm::dot(right, on) < 0.0f,
                         [&](float& x, float& d, float z, glm::vec3& p, glm::vec3& nn) {
                             const float s = std::clamp(s0 + x, W.s0, W.s1); x = s - s0; d = std::max(d, 0.0f);
                             const Wall::At q = W(s); const float y = q.p.y + W.top(s) - d;
                             const glm::vec3 out1 = o ? q.out : -q.out;
                             z *= glm::smoothstep(0.0f, 0.07f, std::min(s - W.s0, W.s1 - s));       // (its corners are square)
                             p = q.p + out1 * (half_at(d, o != 0) + z); p.y = y;
                             nn = glm::normalize(out1 + glm::vec3(0.0f, o ? 0.10f : 0.05f, 0.0f));
                             return y > q.low[o] - 0.10f;
                         },
                         [&](float x) { return mine(s0 + x); });
                }
                // -- what shows between the stones on top --
                for (int k = 0; k < 8; ++k) {
                    const float q0 = std::max(s0 + 0.5f * float(k), W.s0), q1 = std::min(s0 + 0.5f * float(k + 1), W.s1);
                    if (q1 - q0 < 0.02f || !mine(0.5f * (q0 + q1))) continue;
                    const uint32_t v = uint32_t(m.verts.size());
                    for (float s : { q0, q1 }) for (float x : { -1.0f, 1.0f }) {
                        const Wall::At w = W(s);
                        put(m, w.p + w.out * (x * (kThick - 0.01f)) + glm::vec3(0.0f, W.top(s) - 0.012f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), (s - s0) / kLength, 0.25f + 0.1f * x);
                    }
                    const bool t = glm::cross(m.verts[v + 1].p - m.verts[v].p, m.verts[v + 2].p - m.verts[v].p).y < 0.0f;
                    m.idx.insert(m.idx.end(), { v, t ? v + 2 : v + 1, t ? v + 1 : v + 2, v + 1, t ? v + 2 : v + 3, t ? v + 3 : v + 2 });
                }
                // -- the stones on top: places of 22 to 37 cm along it, one stone across or two --
                Rng r(hash_u(key, uint32_t(n + 4096), 9u));
                float place[20]; int count = 0; float sum = 0.0f;
                while (sum < kLength && count < 20) { place[count] = r.in(0.22f, 0.37f); sum += place[count++]; }
                float s = s0;
                for (int k = 0; k < count; ++k) {
                    const float l = place[k] * kLength / sum, sm = s + 0.5f * l; s += l;
                    const uint32_t seed = hash_u(key, uint32_t(n + 4096) * 32u + uint32_t(k), 10u);
                    if (sm - 0.35f * l < W.s0 || sm + 0.35f * l > W.s1 || !mine(sm)) continue;
                    Rng q(seed);
                    const Wall::At w = W(sm);
                    const glm::vec3 along = glm::normalize(W(std::min(sm + 0.2f, W.s1)).p - W(std::max(sm - 0.2f, W.s0)).p);
                    const glm::vec3 foot = w.p + glm::vec3(0.0f, W.top(sm) - 0.05f, 0.0f);
                    const float wide = 2.0f * kThick + q.in(0.05f, 0.11f), high = q.in(0.14f, 0.21f);
                    if (q() < 0.42f) { cap(top, K, seed + 1u, foot + w.out * q.in(-0.02f, 0.02f), along, w.out, glm::vec2(l * 1.20f, wide * 1.04f), high); ++caps; }
                    else {
                        const float one = wide * q.in(0.42f, 0.58f), two = wide - one;
                        cap(top, K, seed + 2u, foot - w.out * (0.5f * two), along, w.out, glm::vec2(l * q.in(1.10f, 1.26f), one * 1.18f), high);
                        cap(top, K, seed + 3u, foot + w.out * (0.5f * one), along, w.out, glm::vec2(l * q.in(1.10f, 1.26f), two * 1.18f), high * q.in(0.8f, 1.1f));
                        caps += 2;
                    }
                }
            }
            // -- its two ends, closed with the same --
            for (int e = 0; e < 2; ++e) {
                if (e ? j != W.i1 : i != W.i0) continue;
                const float s = e ? W.s1 : W.s0;
                const Wall::At w = W(s);
                const glm::vec3 along = glm::normalize(W(std::min(s + 0.3f, W.s1)).p - W(std::max(s - 0.3f, W.s0)).p) * glm::vec3(1.0f, 0.0f, 1.0f), to = e ? along : -along;
                const uint32_t h = hash_u(key, 5u, uint32_t(e));
                const float mid = 0.6f + float((h >> 8) % 1000u) * 0.0028f;
                face(m, K.face[(h >> 4) % K.face.size()], (h >> 20) & 1u ? 1.0f : 0.0f, glm::dot(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), to), w.out) < 0.0f,
                     [&](float& x, float& d, float z, glm::vec3& p, glm::vec3& nn) {
                         d = std::max(d, 0.0f);
                         const float q = std::clamp(x - mid, -half_at(d, false), half_at(d, true)), y = w.p.y + W.top(s) - d; x = mid + q;
                         z *= glm::smoothstep(0.0f, 0.07f, std::min(q + half_at(d, false), half_at(d, true) - q));
                         p = w.p + w.out * q + to * z; p.y = y; nn = to;
                         return y > std::min(w.low.x, w.low.y) - 0.10f;
                     },
                     [&](float x) { return std::abs(x - mid) < 0.5f; });
            }
            i = j;
        }
    if (std::getenv("VIBE_LOG_LANE")) log::infof("[lane] stretch %zu: %zu triangles, %zu stones on top", c, (m.idx.size() + top.idx.size()) / 3, caps);
    top.tint = glm::vec3(0.84f, 0.82f, 0.77f);
    for (game::LevelMesh* p : { &m, &top }) {
        if (p->idx.empty()) continue;
        p->tex_albedo = p->tex_normal = kTexWall; p->fallback = glm::vec3(0.48f, 0.45f, 0.40f);
        out.push_back(std::move(*p));
    }
}

void car_boxes(glm::vec3 at, float reach, std::vector<PhysicsWorld::OrientedBox>& out) {
    for (int sd = 0; sd < 2; ++sd) {
        const float sg = sd ? 1.0f : -1.0f;
        for (size_t i = 0; i + 1 < g_st.size(); ++i) {
            const St& s = g_st[i];
            if (std::abs(s.p.x - at.x) > reach || std::abs(s.p.z - at.z) > reach || !seg(i, sd)) continue;
            const glm::vec3 a = s.base[sd], b = g_st[i + 1].base[sd];
            const glm::vec3 d = b - a;
            const float len = glm::length(glm::vec2(d.x, d.z));
            if (len < 0.5f || len > 6.0f) continue;
            // (as the highway's rail - highway_furniture.cpp hw_rail_boxes: 40 cm thick, grown
            //  away from the road from the wall's face, each box a hand's width into the next)
            const glm::vec3 nout(-s.t.y * sg, 0.0f, s.t.x * sg);
            out.push_back({ 0.5f * (a + b) + glm::vec3(0.0f, 0.5f * kTop, 0.0f) + nout * (kCarHalf - 0.24f), glm::vec3(kCarHalf, 0.5f * kTop + 0.1f, 0.5f * len + 0.10f), std::atan2(d.x, d.z) });
        }
    }
}

}  // namespace vibe::lane_edge
