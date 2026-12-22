// CAR DAMAGE: the cage, the skin bound to it, marks, pieces, the wire (car_damage.h).
#include "engine/car_damage.h"
#include "engine/car_crashfx.h"
#include "engine/car_corner.h"
#include "engine/crumple.h"
#include "engine/car_engine_damage.h"
#include "engine/car_panel_field.h"

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vibe::car_damage {

namespace {
float smooth01(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// The point of triangle abc nearest p (Ericson, Real-Time Collision Detection 5.1.5).
glm::vec3 closest_on_tri(glm::vec3 p, glm::vec3 a, glm::vec3 b, glm::vec3 c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / (d1 - d3));
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float den = 1.0f / (va + vb + vc);
    return a + ab * (vb * den) + ac * (vc * den);
}
int8_t q8(float v) { return int8_t(std::clamp(int(std::lround(v)), -127, 127)); }
uint8_t u8(float v) { return uint8_t(std::clamp(int(std::lround(v)), 0, 255)); }
}  // namespace

const char* piece_name(int p) {
    static const char* n[kPieces] = { "body", "left door", "right door", "front bumper", "rear bumper", "bonnet", "left mirror", "right mirror", "boot lid", "left wing", "right wing", "grille" };
    return p >= 0 && p < kPieces ? n[p] : "?";
}
const char* window_name(int w) {
    static const char* n[kWindows] = { "windscreen", "rear window", "left door's window", "right door's window", "left rear side window", "right rear side window" };
    return w >= 0 && w < kWindows ? n[w] : "?";
}
// (the windscreen is laminated: it takes a few; the others are toughened: one good blow or one shot)
float window_hp(int w) { return crashfx::pane_hp(w); }      // (2026-12-05, crash spectacle: 90 laminated / 30 toughened - they crack first; 60 / 12 before)

int window_of(glm::vec3 c, glm::vec3 n, int piece) {
    if (piece == kDoorL) return kWinDoorL;
    if (piece == kDoorR) return kWinDoorR;
    if (piece == kBoot) return kWinRear;                   // (a tailgate's glass)
    if (piece != kFixed) return -1;                        // (a mirror's, a lamp's)
    const float l = glm::length(n);
    if (l > 1e-6f && std::abs(n.x) > 0.6f * l) return c.x < 0.0f ? kWinSideL : kWinSideR;
    return c.z < 0.0f ? kWinFront : kWinRear;              // (the origin is under mid-wheelbase: the windscreen is ahead of it)
}

float piece_hp(int p) {
    switch (p) {
        case kDoorL: case kDoorR: return 150.0f;
        case kBumperF: case kBumperR: return 90.0f;
        case kGrille: return 56.f;
        case kBonnet: return 110.0f;
        case kBoot: return 120.0f;
        case kWingL: case kWingR: return 120.0f;
        case kMirrorL: case kMirrorR: return 22.0f;
        default: return 1e9f;
    }
}

// ---- PIECES: which part of the skin is which. A rule on the triangle's middle, from the car's
// own numbers (its wheels, its seat, its hull), so it holds for every kind of car without the
// models having to name their parts. The models are one skin with the panel gaps drawn on it.
int piece_of(const Shape& s, glm::vec3 c) {
    const float sx = std::abs(s.seat.x);
    // mirrors: beside the hull, about the driver's eye, ahead of the seat
    if (std::abs(c.x) > s.hull_x + 0.03f && c.y > s.seat.y - 0.45f && c.y < s.seat.y + 0.25f && c.z > s.seat.z - 1.30f && c.z < s.seat.z + 0.10f)
        return c.x < 0.0f ? kMirrorL : kMirrorR;
    // doors: beside the front seat, sill to roof (the old rule: jeep.cpp "THE FRONT DOORS")
    if (s.doors && !(c.y < 0.30f || c.y > 2.4f || c.z < s.seat.z - 1.05f || c.z > s.seat.z + 0.50f)) {
        if (c.x < -(sx + 0.30f)) return kDoorL;
        if (c.x > sx + 0.30f) return kDoorR;
    }
    const float zf = 0.5f * (s.wheel[0].z + s.wheel[1].z), zr = 0.5f * (s.wheel[2].z + s.wheel[3].z);
    const float yb = 0.5f * (s.wheel[0].y + s.wheel[2].y) + 0.55f * s.wheel_r;
    if (c.z < zf - s.wheel_r - 0.12f && c.y < yb) return kBumperF;
    if (s.bonnet_y>yb && c.z<s.lo.z+.19f && c.z<zf-s.wheel_r &&
        c.y>=yb && c.y<s.bonnet_y && std::abs(c.x)<.61f*s.hull_x) return kGrille;
    if (c.z > zr + s.wheel_r + 0.12f && c.y < yb) return kBumperR;
    if (s.bonnet_y > 0.0f && c.z > zf - s.wheel_r - 0.12f && c.z < s.bonnet_end() && c.y > s.bonnet_y - 0.10f &&
        std::abs(c.x) < s.hull_x - 0.04f)
        return kBonnet;
    // the boot: a lid on a deck (its top, and the face behind the rear wheels above the bumper), or a
    // tailgate (the last 0.3 m of the car above the bumper), inside the rear wings' edges
    if (s.boot == 1 && s.boot_y > 0.0f && std::abs(c.x) < s.hull_x - 0.06f && c.y > yb && c.y < s.boot_y + 0.05f &&
        ((c.z > zr + 0.15f && c.y > s.boot_y - 0.10f) || c.z > s.hi.z - 0.18f))
        return kBoot;
    if (s.boot == 2 && std::abs(c.x) < s.hull_x - 0.06f && c.y > yb && c.z > s.hi.z - 0.30f && c.z > zr + s.wheel_r)
        return kBoot;
    // the front wings: the outer side ahead of the doors, over the bumper, under the bonnet's edge
    {
        const float top = s.bonnet_y > 0.0f ? s.bonnet_y - 0.10f : yb + 0.45f;
        if (c.z > zf - s.wheel_r - 0.12f && c.z < s.seat.z - 1.05f && c.y > yb && c.y < top && std::abs(c.x) > s.hull_x - 0.28f)
            return c.x < 0.0f ? kWingL : kWingR;
    }
    return kFixed;
}

float bonnet_top(const Shape& s, const glm::vec3* p, size_t n) {
    const float zf = 0.5f * (s.wheel[0].z + s.wheel[1].z);
    float top = -1.0f;
    for (size_t i = 0; i < n; ++i)
        if (std::abs(p[i].x) < 0.45f && p[i].z > zf - 0.10f && p[i].z < s.bonnet_end() - .05f) top = std::max(top, p[i].y);
    // (a bonnet is no higher than a little over the steering wheel; a flat front's "top" here is its windscreen or roof)
    return (top > 0.0f && top < s.steering_hub.y + 0.30f) ? top : -1.0f;
}

float boot_top(const Shape& s, const glm::vec3* p, size_t n) {
    const float zr = 0.5f * (s.wheel[2].z + s.wheel[3].z);
    float top = -1.0f;
    for (size_t i = 0; i < n; ++i)
        if (std::abs(p[i].x) < 0.45f && p[i].z > zr + 0.15f) top = std::max(top, p[i].y);
    return top;
}

int anchors(const Pieces& pc, int k, glm::vec3 o[4]) {
    if (k <= 0 || k >= kPieces || !pc.has[k]) return 0;
    const glm::vec3 c = pc.c[k], h = pc.h[k], lo = c - h, hi = c + h;
    switch (k) {
        case kGrille:
            o[0]={lo.x,c.y,hi.z}; o[1]={hi.x,c.y,hi.z}; o[2]={c.x,lo.y,c.z}; return 3;
        case kDoorL: case kDoorR:          // two hinges down the front edge, the latch half way up the back edge
            o[0] = { c.x, c.y + 0.3f * h.y, lo.z }; o[1] = { c.x, c.y - 0.5f * h.y, lo.z }; o[2] = { c.x, c.y - 0.1f * h.y, hi.z }; return 3;
        case kBumperF: case kBumperR:      // the crash beam's mounts and the middle clip, across it half way back
            o[0] = { -0.6f * h.x, c.y, c.z }; o[1] = { 0.0f, c.y, c.z }; o[2] = { 0.6f * h.x, c.y, c.z }; return 3;
        case kBonnet:                      // two hinges at the windscreen, the latch at the front in the middle
            o[0] = { -0.7f * h.x, c.y, hi.z }; o[1] = { 0.7f * h.x, c.y, hi.z }; o[2] = { 0.0f, lo.y, lo.z + 0.05f }; return 3;
        case kBoot:                        // two hinges at the top front edge, the latch low at the back
            o[0] = { -0.7f * h.x, hi.y, lo.z }; o[1] = { 0.7f * h.x, hi.y, lo.z }; o[2] = { 0.0f, lo.y + 0.05f, hi.z }; return 3;
        case kWingL: case kWingR: {        // bolted along its top edge (inside) and to the front panel
            const float xi = k == kWingL ? hi.x : lo.x;
            o[0] = { xi, hi.y, hi.z - 0.10f }; o[1] = { xi, hi.y, lo.z + 0.15f }; o[2] = { c.x, c.y, lo.z + 0.05f }; return 3;
        }
        case kMirrorL: o[0] = { hi.x, c.y, c.z }; return 1;
        case kMirrorR: o[0] = { lo.x, c.y, c.z }; return 1;
        default: return 0;
    }
}

// ---- THE CAGE
Cage build_cage(const glm::vec3* p, size_t n, glm::vec3 lo, glm::vec3 hi) {
    Cage c;
    const int S = kStations;
    c.stations = S;
    const float len = std::max(hi.z - lo.z, 0.5f);
    const float half = 0.55f * len / float(S - 1) + 0.03f;
    for (int s = 0; s < S; ++s) {
        const float z = lo.z + 0.05f + (len - 0.10f) * float(s) / float(S - 1);
        float y0 = 1e9f, y1 = -1e9f;
        for (size_t i = 0; i < n; ++i) if (std::abs(p[i].z - z) < half) { y0 = std::min(y0, p[i].y); y1 = std::max(y1, p[i].y); }
        if (y0 > y1) { y0 = lo.y; y1 = hi.y; }
        const float H = std::max(y1 - y0, 0.2f);
        float wl = 0.0f, wu = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            if (std::abs(p[i].z - z) >= half) continue;
            const float ax = std::abs(p[i].x);
            if (p[i].y < y0 + 0.5f * H) wl = std::max(wl, ax);
            else if (p[i].y > y1 - 0.35f * H) wu = std::max(wu, ax);
        }
        if (wl <= 0.0f) wl = std::max(std::abs(lo.x), std::abs(hi.x)) * 0.9f;
        wu = std::clamp(wu, 0.3f * wl, wl);
        const float yl = y0 + 0.15f * H, yu = y1 - 0.04f;
        c.rest.push_back({ -wl, yl, z }); c.rest.push_back({ wl, yl, z });
        c.rest.push_back({ -wu, yu, z }); c.rest.push_back({ wu, yu, z });
    }
    c.pos = c.rest;
    auto beam = [&](int a, int b) {
        Beam bm; bm.a = uint8_t(a); bm.b = uint8_t(b);
        bm.rest0 = bm.rest = std::max(glm::distance(c.rest[size_t(a)], c.rest[size_t(b)]), 0.01f);
        c.beams.push_back(bm);
    };
    for (int s = 0; s < S; ++s) {
        for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) beam(4 * s + i, 4 * s + j);
        if (s + 1 < S) for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) beam(4 * s + i, 4 * (s + 1) + j);
    }
    auto quad = [&](int a, int b, int d, int e) {       // a b at one station, d e the same corners at the next
        c.tris.push_back({ uint8_t(a), uint8_t(b), uint8_t(e) });
        c.tris.push_back({ uint8_t(a), uint8_t(e), uint8_t(d) });
    };
    for (int s = 0; s + 1 < S; ++s) {
        const int k = 4 * s, m = 4 * (s + 1);
        quad(k + 0, k + 2, m + 0, m + 2);     // left side
        quad(k + 1, k + 3, m + 1, m + 3);     // right side
        quad(k + 2, k + 3, m + 2, m + 3);     // top
        quad(k + 0, k + 1, m + 0, m + 1);     // bottom
    }
    for (int s : { 0, S - 1 }) {
        const int k = 4 * s;
        c.tris.push_back({ uint8_t(k + 0), uint8_t(k + 1), uint8_t(k + 3) });
        c.tris.push_back({ uint8_t(k + 0), uint8_t(k + 3), uint8_t(k + 2) });
    }
    return c;
}

static glm::vec3 contact_span(glm::vec3 dir,float half_width) {
    return std::abs(dir.x)>std::abs(dir.z) ? glm::vec3(0,0,half_width):glm::vec3(half_width,0,0);
}

void push(Cage& c, glm::vec3 at, glm::vec3 dir, float depth, float radius, float half_width) {
    if (!c.valid() || depth <= 0.0f || radius <= 0.0f) return;
    // (the distance across the blow counts 0.4: a blow spreads over the face it lands on - a bumper's beam,
    //  a door's skin - and the cage has no points in the middle of a face, only at its corners. Into the
    //  car it counts whole: the far side is not moved by it)
    const auto span=contact_span(dir,half_width);
    for (glm::vec3& q : c.pos) {
        glm::vec3 v = q - at;
        if (half_width>0) v-=glm::clamp(v,-span,span);
        const float al = glm::dot(v, dir);
        const glm::vec3 ac = v - dir * al;
        const float d = std::sqrt(al * al + 0.16f * glm::dot(ac, ac));
        if (d >= radius) continue;
        const float w = 1.0f - d / radius;
        q += dir * (depth * w * w);
    }
}

void settle(Cage& c, glm::vec3 at, float radius, int iterations, glm::vec3 half_span) {
    if (!c.valid()) return;
    const size_t N = c.pos.size();
    std::vector<uint8_t> pin(N);
    for (size_t i = 0; i < N; ++i) {
        const auto v=c.pos[i]-at;
        pin[i]=glm::length(v-glm::clamp(v,-half_span,half_span))>1.6f*radius;
    }
    // the yield: what is strained past it stays so
    for (Beam& b : c.beams) {
        const float L = glm::distance(c.pos[b.a], c.pos[b.b]);
        const float e = (L - b.rest) / b.rest0;
        if (std::abs(e) > kYield) b.rest = L - (e > 0.0f ? 1.0f : -1.0f) * kYield * b.rest0;
        b.rest = std::clamp(b.rest, 0.5f * b.rest0, 1.5f * b.rest0);
    }
    // ... and the rest springs back
    for (int it = 0; it < iterations; ++it)
        for (const Beam& b : c.beams) {
            const float wa = pin[b.a] ? 0.0f : 1.0f, wb = pin[b.b] ? 0.0f : 1.0f;
            if (wa + wb <= 0.0f) continue;
            const glm::vec3 d = c.pos[b.b] - c.pos[b.a];
            const float L = glm::length(d);
            if (L < 1e-5f) continue;
            const glm::vec3 corr = d * ((L - b.rest) / L * 0.5f);
            c.pos[b.a] += corr * (wa / (wa + wb));
            c.pos[b.b] -= corr * (wb / (wa + wb));
        }
    for (size_t i = 0; i < N; ++i) {
        const glm::vec3 d = c.pos[i] - c.rest[i];
        const float l = glm::length(d);
        if (l > kMaxDisp) c.pos[i] = c.rest[i] + d * (kMaxDisp / l);
    }
}

float max_displacement(const Cage& c) {
    float m = 0.0f;
    for (size_t i = 0; i < c.pos.size() && i < c.rest.size(); ++i) m = std::max(m, glm::distance(c.pos[i], c.rest[i]));
    return m;
}

glm::vec3 on_crushed(const Cage& c, glm::vec3 p) {
    const int S = c.stations;
    if (!c.valid() || S < 2 || c.pos.size() < size_t(4 * S)) return p;
    auto shift = [&](int s) { glm::vec3 m(0.0f); for (int k = 0; k < 4; ++k) m += c.pos[size_t(4 * s + k)] - c.rest[size_t(4 * s + k)]; return 0.25f * m; };
    auto zr = [&](int s) { return c.rest[size_t(4 * s)].z; };
    if (p.z <= zr(0)) return p + shift(0);
    if (p.z >= zr(S - 1)) return p + shift(S - 1);
    int s = 0;
    while (s < S - 2 && p.z > zr(s + 1)) ++s;
    const float t = (p.z - zr(s)) / std::max(zr(s + 1) - zr(s), 1e-4f);
    return p + glm::mix(shift(s), shift(s + 1), t);
}

// ---- THE SKIN
void frames(const Cage& c, bool rest, std::vector<Frame>& out) {
    const std::vector<glm::vec3>& P = rest ? c.rest : c.pos;
    out.resize(c.tris.size());
    for (size_t t = 0; t < c.tris.size(); ++t) {
        const glm::vec3 a = P[c.tris[t][0]], b = P[c.tris[t][1]], d = P[c.tris[t][2]];
        glm::vec3 e1 = b - a;
        e1 = glm::length(e1) > 1e-6f ? glm::normalize(e1) : glm::vec3(1.0f, 0.0f, 0.0f);
        glm::vec3 nn = glm::cross(b - a, d - a);
        nn = glm::length(nn) > 1e-9f ? glm::normalize(nn) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 e2 = glm::cross(nn, e1);
        out[t].o = a;
        out[t].R = glm::mat3(e1, e2, nn);
    }
}

Bind bind_vertex(const Cage& c, const std::vector<Frame>& rf, glm::vec3 p) {
    // The three nearest triangles, weighted so that a weight reaches nothing exactly where its
    // triangle stops being one of the three (1/(d^2+e) less the fourth's): two vertices side by
    // side never jump between different sets of triangles - the bend has no seam, a dent is a
    // rounded crease, not a torn edge (2026-11-27: with plain 1/(d^2+e) the set changed under
    // a vertex and a dented wing showed jagged triangles along those lines).
    Bind b;
    float best[4] = { 1e30f, 1e30f, 1e30f, 1e30f };
    int bi[4] = { 0, 0, 0, 0 };
    for (size_t t = 0; t < c.tris.size(); ++t) {
        const glm::vec3 q = closest_on_tri(p, c.rest[c.tris[t][0]], c.rest[c.tris[t][1]], c.rest[c.tris[t][2]]);
        const float d2 = glm::dot(q - p, q - p);
        if (d2 >= best[3]) continue;
        int k = 3;
        while (k > 0 && d2 < best[k - 1]) { best[k] = best[k - 1]; bi[k] = bi[k - 1]; --k; }
        best[k] = d2; bi[k] = int(t);
    }
    constexpr float kE = 0.05f;
    const float w4 = best[3] < 1e29f ? 1.0f / (best[3] + kE) : 0.0f;
    float ws = 0.0f;
    for (int k = 0; k < 3; ++k) {
        b.t[k] = uint8_t(bi[k]);
        b.w[k] = std::max(0.0f, 1.0f / (best[k] + kE) - w4);
        ws += b.w[k];
        b.l[k] = glm::transpose(rf[size_t(bi[k])].R) * (p - rf[size_t(bi[k])].o);
    }
    if (ws <= 1e-9f) { b.w[0] = 1.0f; b.w[1] = b.w[2] = 0.0f; ws = 1.0f; }      // (all at one distance: the first)
    for (float& w : b.w) w /= ws;
    return b;
}

// Preserve separate depressions along a sliding contact, while leaving
// room for subsequent structural damage and shatter marks on the wire.
bool skin_marks(State& state,const std::vector<car_skin::Dent>& dents) {
    bool changed=false;
    for (const auto& d:dents) {
        if (d.depth<.002f || glm::dot(d.inward,d.inward)<.5f) continue;
        Mark* mark=nullptr;
        for (auto& m:state.marks)
            if (glm::distance(d.point,m.p)<std::max(.24f,.6f*m.r) && glm::dot(m.dir,d.inward)>.5f) {
                mark=&m;
                break;
            }
        if (!mark) {
            if (state.marks.size()>=kMaxMarks/2) continue;
            mark=&state.marks.emplace_back();
            mark->p=d.point;
            mark->dir=glm::normalize(d.inward);
            mark->seed=uint8_t(state.marks.size()*37);
            mark->r=.25f;
        }
        // Quantise like the network representation. Repeated contacts
        // at the same pressure must not cause another full mesh upload.
        const float depth=.002f*std::round(500.f*d.depth);
        if (depth<=mark->dent) continue;
        mark->dent=depth;
        mark->scratch=std::max(mark->scratch,.70f*glm::smoothstep(.004f,.018f,depth));
        changed=true;
    }
    if (changed) ++state.gen;
    return changed;
}

// The same bounded mark list is used for drawing and replication. Paint
// wear may replace lighter scuffs, but must never erase a permanent fold.
static bool add_mark(State& s,const Mark& incoming) {
    if (s.marks.size()<kMaxMarks) {
        s.marks.push_back(incoming);
        return true;
    }
    const auto weight=[](const Mark& m) {
        return m.dent>0.f ? 1.f+10.f*(m.dent+m.shortening)+.1f*m.scratch:m.scratch;
    };
    auto weak=std::min_element(s.marks.begin(),s.marks.end(),
        [&](const Mark& a,const Mark& b){return weight(a)<weight(b);});
    if (weight(incoming)<=weight(*weak)) return false;
    *weak=incoming;
    return true;
}

bool contact_mark(State& state, glm::vec3 point, glm::vec3 inward, float impulse, float slip) {
    if (impulse <= 3.0f || glm::dot(inward,inward)<1e-6f) return false;
    const float load = std::clamp((impulse-3.0f)/85.0f,0.0f,1.0f);
    // The cage carries structural crush. On long bodies the skin between
    // widely spaced uprights can still buckle even when the rails hold.
    float panel=0;
    const auto& cage=state.cage;
    if (cage.valid() && cage.stations>=2 && std::abs(glm::normalize(inward).x)>0.8f) {
        const float span=std::abs(cage.rest.back().z-cage.rest.front().z)/float(cage.stations-1);
        panel=glm::smoothstep(0.8f,1.65f,span);
    }
    const float radius = 0.18f+(0.32f+0.26f*panel)*std::sqrt(load);
    // Sliding work scales with both the tangential speed and the
    // normal impulse. A passing brush leaves a faint scuff even at speed.
    const float rub=load*std::clamp(slip,0.f,25.f);
    const float paint = std::clamp(0.8f*load+0.10f*rub,0.0f,1.0f);
    const float fold = (0.028f+0.052f*panel)*load*load;
    Mark* mark = nullptr;
    for (auto& m : state.marks)
        if (glm::dot(m.dir,glm::normalize(inward))>.50f &&
            glm::distance(m.p,point)<0.65f*std::max(radius,m.r)) { mark=&m; break; }
    if (!mark) {
        Mark m;
        m.p=point;
        m.dir=glm::normalize(inward);
        m.seed=uint8_t((state.marks.size()+1)*37);
        m.r=std::max(m.r,radius);
        m.scratch=paint;
        m.dent=fold;
        if (!add_mark(state,m)) return false;
    } else {
        // Holding a contact for another frame must not deepen it again.
        const auto before=*mark;
        if (fold>=mark->dent) mark->r=std::max(mark->r,radius);
        mark->scratch=std::max(mark->scratch,paint);
        mark->dent=std::max(mark->dent,fold);
        if (*mark==before) return false;
    }
    ++state.gen;
    return true;
}

void deform(const State& s, const std::vector<Frame>& rf, const std::vector<Frame>& nf, const Bind& b,
            glm::vec3 p, glm::vec3 n, glm::vec3& out_p, glm::vec3& out_n, float& scratch) {
    glm::vec3 dp(0.0f), tilt(0.0f);
    scratch = 0.0f;
    float squeeze=0.0f;
    for (const Mark& m : s.marks) {
        squeeze=std::max(squeeze,m.shortening);
        const glm::vec3 v = p - m.p;
        // The press spreads further across the sheet than into it. Use
        // the same ellipse as displace(), including its outer roll-off.
        // Cutting the mesh at a spherical radius left a step across hoods.
        const float d2=glm::dot(v,v);
        if (m.r<=0.f || .5625f*d2>=m.r*m.r) continue;
        const float axial=glm::dot(v,m.dir);
        const auto across=v-m.dir*axial;
        const float reach2=axial*axial+.5625f*glm::dot(across,across);
        if (reach2>=m.r*m.r) continue;
        if (m.dent > 0.0f) {
            // (the blow's own dent with its folds: car_deform.h - until 2026-12-03 a smooth dimple, m.dir x dent x f)
            const car_deform::Impact impact{m.p,m.dir,m.dent,m.r,m.seed,m.shortening};
            const auto displacement = car_deform::displace(impact,p);
            dp += displacement;
            if (m.shortening>0.03f) {
                // Follow the creased surface in the lighting as well as the silhouette.
                constexpr float step=0.004f;
                glm::vec3 slope(0);
                for (int axis=0;axis<3;++axis) {
                    auto q1=p;
                    q1[axis]+=step;
                    slope[axis]=glm::dot(n,car_deform::displace(impact,q1)-displacement)/step;
                }
                tilt -= slope-n*glm::dot(n,slope);
            } else {
                const auto slope=m.dir*axial+.5625f*across;
                const float gradient=4.f*m.dent*glm::dot(n,m.dir)*(1.f-reach2/(m.r*m.r))/(m.r*m.r);
                tilt+=gradient*(slope-n*glm::dot(n,slope));
            }
        }
        const float rs = std::min(m.r, 0.5f);      // (the paint is scratched where it was touched, not over the whole crumple)
        scratch = std::max(scratch, m.scratch * smooth01(rs, 0.4f * rs, std::sqrt(d2)));
    }
    dp = car_deform::hold(s.cell, p, dp);          // (the cabin keeps its shape; a crumple zone gives kMaxCrush at most)
    const glm::vec3 p2 = p + dp;
    const glm::vec3 n2 = glm::normalize(n + tilt);
    if (rf.empty() || nf.size() != rf.size()) { out_p = car_deform::keep_out(s.cell, p, p2); out_n = n2; return; }
    glm::vec3 op(0.0f), on(0.0f);
    for (int k = 0; k < 3; ++k) {
        const Frame& R0 = rf[b.t[k]];
        const Frame& R1 = nf[b.t[k]];
        const glm::vec3 l = b.l[k] + glm::transpose(R0.R) * dp;
        op += b.w[k] * (R1.o + R1.R * l);
        on += b.w[k] * (R1.R * (glm::transpose(R0.R) * n2));
    }
    // At a collapsed rail a triangle's rigid frame can turn inside out and
    // pull the grille through the hood. Interpolate the actual displacement
    // across each four-corner section instead, fading in as the beam yields.
    const auto& c=s.cage;
    if (c.valid() && c.stations>=2 && c.pos.size()>=size_t(4*c.stations)) {
        int j=0;
        while (j+2<c.stations && c.rest[4*j+4].z<p.z) ++j;
        const int lo=4*j;
        const float dz=std::max(0.01f,c.rest[lo+4].z-c.rest[lo].z);
        const float t=std::clamp((p.z-c.rest[lo].z)/dz,0.0f,1.0f);
        // Beam deformation can survive handover without cosmetic contact
        // marks. Use continuous section weights so neighbouring triangles
        // cannot choose opposite frames at a collapsed rail.
        auto bent=[&](int section) {
            float peak=0;
            for (int i=section;i<section+4;++i) {
                const auto d=c.pos[i]-c.rest[i];
                peak=std::max(peak,glm::dot(d,d));
            }
            return std::sqrt(peak);
        };
        squeeze=std::max(squeeze,.09f*smooth01(.01f,.075f,glm::mix(bent(lo),bent(lo+4),t)));
        glm::vec3 dx(0),dy(0);
        auto section=[&](int i,float weight) {
            const auto& a=c.rest[i];
            const float height=std::max(0.01f,c.rest[i+2].y-a.y);
            const float y=std::clamp((p.y-a.y)/height,0.0f,1.0f);
            const float width=std::max(0.01f,-2.0f*glm::mix(a.x,c.rest[i+2].x,y));
            const float x=std::clamp(0.5f+p.x/width,0.0f,1.0f);
            auto d=[&](int k) {return c.pos[i+k]-c.rest[i+k];};
            const auto bottom=glm::mix(d(0),d(1),x),top=glm::mix(d(2),d(3),x);
            dx+=weight*glm::mix(d(1)-d(0),d(3)-d(2),y)/width;
            dy+=weight*(top-bottom)/height;
            return glm::mix(bottom,top,y);
        };
        const auto start=section(lo,1-t);
        const auto end=section(lo+4,t);
        const float blend=smooth01(0.03f,0.09f,squeeze);
        op=glm::mix(op,p2+glm::mix(start,end,t),blend);
        dx.x+=1; dy.y+=1;
        const glm::vec3 dz_axis=glm::vec3(0,0,1)+(end-start)/dz;
        const glm::vec3 normal=glm::cross(dy,dz_axis)*n2.x+glm::cross(dz_axis,dx)*n2.y+glm::cross(dx,dy)*n2.z;
        if (glm::length(normal)>1e-5f) on=glm::mix(on,glm::normalize(normal),blend);
        // A shortened upper rail leaves more sheet than fits between its
        // ends. Buckling follows the difference in shortening of the rails.
        // Weight by height to keep the sill and wheel mounts in place.
        if (c.stations>=5 && (j<2 || j>=c.stations-3)) {
            const bool front=j<2;
            const int end_i=front ? 0 : 4*(c.stations-1);
            const int inner_i=end_i+(front ? 8:-8);
            const float sign=front ? 1.0f:-1.0f;
            const float span=std::abs(c.rest[end_i].z-c.rest[inner_i].z);
            const float z=sign*(p.z-c.rest[end_i].z)/std::max(span,0.01f);
            if (z>0 && z<1) {
                const float side=std::clamp(0.5f+p.x/std::max(0.1f,2*c.rest[end_i+3].x),0.0f,1.0f);
                const int mid_i=(end_i+inner_i)/2;
                // A kink can shorten one bay while stretching the next.
                // Measure the rail itself so rigid rotation adds no folds.
                auto lost=[&](int a,int b,int k) {
                    return std::max(0.f,glm::distance(c.rest[a+k],c.rest[b+k])-
                                        glm::distance(c.pos[a+k],c.pos[b+k]));
                };
                const float al=lost(end_i,mid_i,2),ar=lost(end_i,mid_i,3);
                const float bl=lost(mid_i,inner_i,2),br=lost(mid_i,inner_i,3);
                const float first=glm::mix(al,ar,side),second=glm::mix(bl,br,side);
                const float excess=std::clamp(first+second-.04f,0.f,.35f);
                const float skew=std::clamp((ar+br-al-bl)/std::max(.25f,span),-.45f,.45f);
                const float strain=smooth01(.09f,.30f,excess);
                const float height=glm::mix(c.rest[lo+2].y,c.rest[lo+6].y,t);
                // Spread the bend over the upper panel instead of stretching
                // the thin vertical lip at a hood's outer corners.
                const float bottom=glm::mix(c.rest[lo].y,c.rest[lo+4].y,t);
                const float upper=smooth01(std::max(bottom-.08f,height-.68f),height-.045f,p.y);
                const float rise=blend*upper*std::min(0.18f,0.24f*std::sqrt(excess*std::max(0.0f,2*span-excess)));
                const float outer=std::abs(2.f*side-1.f);
                // The crest follows the more compressed bay across the
                // panel. Leave room on both sides for the reverse folds.
                const float bias=(second-first)/(.07f+first+second);
                const float peak=std::clamp(.435f+.21f*bias-.055f*outer*outer+
                                            .38f*skew*(side-.5f),.22f,.64f);
                const float ramp=z<peak ? z/peak : (1-z)/(1-peak);
                // A second, opposing crease forms behind a fully buckled ridge.
                const float valley=peak+.45f*(1-peak);
                const float width=std::min(glm::mix(.17f,.11f,strain),.43f*(1-peak));
                const float r=std::max(0.f,1-std::abs(z-valley)/width);
                const float trough=.32f*rise*smooth01(.10f,.30f,excess);
                const float ridge=rise*ramp*ramp*glm::mix(1.f,ramp,strain);
                // A short reverse fold on the loaded lip, pinned to zero
                // before the bumper and the main crease. Heights in metres.
                const float lead=.47f*peak;
                const float lip_width=.4f*peak;
                const float q=std::max(0.f,1.f-std::abs(z-lead)/lip_width);
                const float pinch=.14f*rise*strain;
                op.y+=ridge-trough*r*r-pinch*q*q;
                // The folded upper rail flares the wing at the crease.
                // Keep both ends pinned and leave the wheel arch open.
                const float wing=smooth01(.63f,.99f,outer);
                const float flare=std::min(.056f,excess*.19f)*wing*blend*
                    smooth01(bottom,bottom+.28f,p.y);
                const float flare_width=std::min(.24f,peak);
                const float lip=std::max(0.f,1.f-std::abs(z-peak)/flare_width);
                const float lateral=(side<.5f?-1.f:1.f)*flare*(lip*lip-.45f*r*r);
                op.x+=lateral;
                // Chipping follows the outer radius of the bend. Apply to
                // both faces at a shared position so the seam stays closed.
                const float line=std::max(0.f,1.f-std::abs(z-peak)*span/.045f);
                const float crack=std::max(0.f,1.f-std::abs(z-valley)*span/.024f);
                const float coat=std::max(.84f*line,.52f*strain*crack);
                scratch=std::max(scratch,coat*strain*std::max(upper,wing*smooth01(bottom,bottom+.28f,p.y)));
                const float dr=(z<valley ? 1.f:-1.f)/width;
                const float slope=rise*ramp*glm::mix(2.f,3.f*ramp,strain)/(z<peak ? peak:peak-1)
                    -2*trough*r*dr-2*pinch*q*(z<lead ? 1.f:-1.f)/lip_width;
                const float wing_slope=(side<.5f?-1.f:1.f)*flare*
                    (2*lip*(z<peak ? 1.f:-1.f)/flare_width-.9f*r*dr);
                on.z-=(on.y*slope+on.x*wing_slope)*sign/std::max(span,.01f);
                // A lower rail can buckle under an intact bonnet. Form a
                // ridge and a return in its wing, with zero displacement
                // and slope at the two welds of this particular bay.
                if (wing>0 && blend>0) {
                    const float lower=glm::mix(lost(lo,lo+4,0),lost(lo,lo+4,1),side);
                    const float band=smooth01(bottom-.04f,bottom+.14f,p.y)*
                        (1-smooth01(bottom+.24f,bottom+.61f,p.y));
                    const float amount=smooth01(.025f,.24f,lower)*wing*band*blend;
                    const float u=front ? t:1-t;
                    const float v=u*(1-u);
                    const float fold=56*v*v*(1-2*u);
                    const float amp=(side<.5f ? -1.f:1.f)*amount*std::min(.065f,.115f*dz);
                    op.x+=amp*fold;
                    on.z-=on.x*sign*amp*56*v*(2-10*v)/dz;
                    scratch=std::max(scratch,.72f*amount*std::abs(fold));
                }
            }
        }
    }
    out_p = car_deform::keep_out(s.cell, p, op);      // (2026-12-12, round 3: never into the people's room - a door pushed in 0.24 m showed the driver's arm through it)
    out_n = glm::length(on) > 1e-6f ? glm::normalize(on) : n2;
}

float toe(const Cage& c, glm::vec3 wheel) {
    if (!c.valid() || c.stations < 2) return 0.0f;
    int best = 0;
    for (int s = 1; s < c.stations; ++s)
        if (std::abs(c.rest[size_t(4 * s)].z - wheel.z) < std::abs(c.rest[size_t(4 * best)].z - wheel.z)) best = s;
    const int side = wheel.x < 0.0f ? 0 : 1;
    const int other = best > 0 ? best - 1 : best + 1;             // (toward the car's end it is nearer to)
    const size_t i0 = size_t(4 * best + side), i1 = size_t(4 * other + side);
    const float dx = (c.pos[i1].x - c.rest[i1].x) - (c.pos[i0].x - c.rest[i0].x);
    const float dz = c.rest[i1].z - c.rest[i0].z;
    if (std::abs(dz) < 1e-3f) return 0.0f;
    // (the end ahead of the wheel pushed right: the wheel's nose points right)
    const float a = std::atan2(dx, std::abs(dz)) * (dz < 0.0f ? 1.0f : -1.0f);
    return std::clamp(0.3f * a, -0.035f, 0.035f);
}

bool crush_footprint(Cage& c, glm::vec3 n_out, glm::vec3 t, float u0, float u1, float taper, float depth) {
    if (!c.valid() || !(depth > 0.0f) || !(u1 > u0) || glm::dot(n_out, n_out) < 0.5f || glm::dot(t, t) < 0.5f) return false;
    const glm::vec3 n = glm::normalize(n_out), tt = glm::normalize(t);
    float face = -1e9f;
    for (const glm::vec3& r : c.rest) face = std::max(face, glm::dot(r, n));
    bool moved = false;
    for (size_t i = 0; i < c.pos.size(); ++i) {
        const float u = glm::dot(c.rest[i], tt);
        const float d = u < u0 ? u0 - u : (u > u1 ? u - u1 : 0.0f);
        const float f = std::clamp(1.0f - (d - 0.15f) / std::max(taper, 1e-3f), 0.0f, 1.0f);      // (whole 0.15 m beyond the footprint, as the physics - cage_car.cpp kFlat)
        if (f <= 0.0f) continue;
        const float lim = face - depth * f, pr = glm::dot(c.pos[i], n);
        if (pr <= lim) continue;
        c.pos[i] -= n * (pr - lim); moved = true;
    }
    if (moved)
        for (Beam& b : c.beams) b.rest = std::clamp(glm::distance(c.pos[b.a], c.pos[b.b]), 0.5f * b.rest0, 1.5f * b.rest0);
    return moved;
}

bool crush_plane(Cage& c, glm::vec3 n_out, glm::vec3 at, float depth, float reach) {
    if (!c.valid() || !(depth > 0.0f) || glm::dot(n_out, n_out) < 0.5f) return false;
    const glm::vec3 n = glm::normalize(n_out);
    auto across = [&](glm::vec3 p) { const glm::vec3 d = p - at; return glm::length(d - n * glm::dot(d, n)); };
    float face = -1e9f;
    for (const glm::vec3& r : c.rest) if (across(r) < reach) face = std::max(face, glm::dot(r, n));
    if (face < -1e8f) return false;
    const float plane = face - depth;
    bool moved = false;
    for (size_t i = 0; i < c.pos.size(); ++i) {
        if (across(c.rest[i]) >= reach) continue;
        const float pr = glm::dot(c.pos[i], n);
        if (pr <= plane) continue;
        c.pos[i] -= n * (pr - plane); moved = true;
    }
    if (moved)
        for (Beam& b : c.beams) b.rest = std::clamp(glm::distance(c.pos[b.a], c.pos[b.b]), 0.5f * b.rest0, 1.5f * b.rest0);
    return moved;
}

// (one cage's outline at a point of the car's frame: how deep the point is inside it, under 0 outside)
static float inside_depth(const Cage& c, glm::vec3 p) {
    const int S = c.stations;
    if (S < 2) return -1.0f;
    auto sz = [&](int s) { float z = 0.0f; for (int k = 0; k < 4; ++k) z += c.pos[size_t(4 * s + k)].z; return 0.25f * z; };
    // (the stations run along z one way or the other)
    const bool up = sz(S - 1) > sz(0);
    const float z0 = up ? sz(0) : sz(S - 1), z1 = up ? sz(S - 1) : sz(0);
    if (p.z <= z0 || p.z >= z1) return -1.0f;
    for (int s = 0; s + 1 < S; ++s) {
        const float za = sz(s), zb = sz(s + 1);
        const float lo = std::min(za, zb), hi = std::max(za, zb);
        if (p.z < lo || p.z > hi || hi - lo < 1e-4f) continue;
        const float t = (p.z - za) / (zb - za);
        glm::vec3 q[4];
        for (int k = 0; k < 4; ++k) q[k] = glm::mix(c.pos[size_t(4 * s + k)], c.pos[size_t(4 * (s + 1) + k)], t);
        // (q: lower left, lower right, upper left, upper right)
        const float ylo = 0.5f * (q[0].y + q[1].y), yhi = 0.5f * (q[2].y + q[3].y);
        if (p.y <= ylo || p.y >= yhi) return -1.0f;
        const float v = (p.y - ylo) / std::max(yhi - ylo, 1e-4f);
        const float xl = glm::mix(q[0].x, q[2].x, v), xr = glm::mix(q[1].x, q[3].x, v);
        if (p.x <= xl || p.x >= xr) return -1.0f;
        return std::min({ p.x - xl, xr - p.x, p.y - ylo, yhi - p.y, p.z - z0, z1 - p.z });
    }
    return -1.0f;
}

float cage_overlap(const Cage& a, const glm::mat4& A, const Cage& b, const glm::mat4& B) {
    if (!a.valid() || !b.valid()) return 0.0f;
    float worst = 0.0f;
    const glm::mat4 ab = glm::inverse(B) * A, ba = glm::inverse(A) * B;
    // (the points of its SURFACE, not only its corners - two equal noses meet corner to corner, their faces in each other: each
    //  section's four edges at quarters, between two stations and at them, and the two end faces on a 3 x 3 grid)
    auto surface = [](const Cage& c, std::vector<glm::vec3>& out) {
        out.clear();
        const int S = c.stations;
        auto P = [&](int s, int k) { return c.pos[size_t(4 * s + k)]; };
        static const int edge[4][2] = { { 0, 1 }, { 2, 3 }, { 0, 2 }, { 1, 3 } };
        for (int s = 0; s < S; ++s)
            for (float t : { 0.0f, 0.5f }) {
                if (s + 1 >= S && t > 0.0f) continue;
                const int s2 = std::min(s + 1, S - 1);
                glm::vec3 q[4]; for (int k = 0; k < 4; ++k) q[k] = glm::mix(P(s, k), P(s2, k), t);
                for (const auto& e : edge) for (float u : { 0.0f, 0.25f, 0.5f, 0.75f }) out.push_back(glm::mix(q[e[0]], q[e[1]], u));
            }
        for (int s : { 0, S - 1 })
            for (float u : { 0.25f, 0.5f, 0.75f }) for (float v : { 0.25f, 0.5f, 0.75f })
                out.push_back(glm::mix(glm::mix(P(s, 0), P(s, 1), u), glm::mix(P(s, 2), P(s, 3), u), v));
    };
    static thread_local std::vector<glm::vec3> pts;
    surface(a, pts);
    for (const glm::vec3& p : pts) worst = std::max(worst, inside_depth(b, glm::vec3(ab * glm::vec4(p, 1.0f))));
    surface(b, pts);
    for (const glm::vec3& p : pts) worst = std::max(worst, inside_depth(a, glm::vec3(ba * glm::vec4(p, 1.0f))));
    return worst;
}

void align_from_bend(State& s, const glm::vec3 wheel[4]) {
    const Cage& c = s.cage;
    if (!c.valid() || c.stations < 2) return;
    for (int w = 0; w < 4; ++w) {
        int best = 0;
        for (int st = 1; st < c.stations; ++st)
            if (std::abs(c.rest[size_t(4 * st)].z - wheel[w].z) < std::abs(c.rest[size_t(4 * best)].z - wheel[w].z)) best = st;
        const int side = wheel[w].x < 0.0f ? 0 : 1;
        const size_t lo = size_t(4 * best + side), hi = size_t(4 * best + 2 + side);
        const float dlo = c.pos[lo].x - c.rest[lo].x, dhi = c.pos[hi].x - c.rest[hi].x;
        const float hgt = std::max(c.rest[hi].y - c.rest[lo].y, 0.2f);
        // (camber +: its top leans to the right - the bottom pushed left of the top)
        const float cam = std::clamp(std::atan2(dhi - dlo, hgt), -car_deform::kMaxCamber, car_deform::kMaxCamber);
        const float t = std::clamp(4.0f * toe(c, wheel[w]), -car_deform::kMaxToe, car_deform::kMaxToe);      // (toe() is the steering's share, 0.3 of the angle: the wheel itself turns by all of it)
        if (std::abs(cam) > std::abs(s.align[w].camber) + 0.005f) s.align[w].camber = cam;
        if (std::abs(t) > std::abs(s.align[w].toe) + 0.005f) s.align[w].toe = t;
    }
}

// The corner can be struck without enough chassis strain to update the
// beams. Keep the alignment in the same damage state as structural bends,
// including after a traffic car leaves the high-detail simulation. Inputs
// are peak bends, so replaying a snapshot cannot break the wheel twice.
bool hub_damage(State& s,const glm::vec3 bends[4],const glm::vec3 wheels[4],const float* arms) {
    bool changed=false;
    for (int w=0;w<4;++w) {
        const auto b=bends[w];
        if (s.lost & (1u<<(kWheelBit+w))) continue;
        if (arms && arms[w]>s.arm_peak[w]) {
            s.arm_peak[w]=arms[w];
            changed=true;
        }
        if (b==glm::vec3(0)) continue;
        const float level=std::min(1.f,glm::length(b));
        auto& current=s.hub_bend[w];
        if (glm::dot(b,b)<=glm::dot(current,current)) continue;
        current=b;
        changed=true;
        const float side=wheels[w].x<0 ? -1.f:1.f;
        auto keep=[&](float& value,float target,float limit) {
            target=std::clamp(target,-limit,limit);
            if (std::abs(target)>std::abs(value)+.002f) { value=target; changed=true; }
        };
        keep(s.align[w].toe,.14f*side*b.z+.065f*b.x,car_deform::kMaxToe);
        keep(s.align[w].camber,.18f*b.x-.055f*side*b.y,car_deform::kMaxCamber);
        const float hp=kWheelHp*(1-.88f*level);
        if (hp<s.wheel_hp[w]-.5f) { s.wheel_hp[w]=hp; changed=true; }
        if (level>.80f && !(s.flat&(1u<<w))) {
            s.flat|=uint8_t(1u<<w);
            changed=true;
        }
    }
    if (changed) ++s.gen;
    return changed;
}

glm::vec3 State::wheel_shift(int w,glm::vec3 centre,float radius) const {
    auto bend=cage_car::hub_shift(hub_bend[w],radius);
    bend.x+=history[w].track_shift;
    if (!cage.valid() || cage.stations<2 || cage.rest.size()<size_t(4*cage.stations)) return bend;
    const auto rail=cage_car::pickup(cage.rest.data(),cage.stations,centre);
    auto displacement=[&](int level) {
        const int a=rail.a+level, b=rail.b+level;
        return glm::mix(cage.pos[a]-cage.rest[a],cage.pos[b]-cage.rest[b],rail.t);
    };
    const auto lower=displacement(0);
    const float damage=std::max(arm_peak[w],cage_car::pickup_strain(lower-displacement(2),radius));
    auto shift=cage_car::rail_shift(lower,damage)+bend;
    shift.y=0; // the pose already carries actual suspension travel
    return shift;
}

// Relative movement of the two rails at the wheel. Translation of a whole
// bay and vertical suspension travel alone cannot cut into the sidewall.
static glm::vec3 arch_shear(const Cage& cage,glm::vec3 centre) {
    if (!cage.valid() || cage.stations<2 || cage.rest.size()<size_t(4*cage.stations)) return {};
    const auto p=cage_car::pickup(cage.rest.data(),cage.stations,centre);
    auto delta=[&](int i) {
        return (cage.pos[i]-cage.rest[i])-(cage.pos[i+2]-cage.rest[i+2]);
    };
    return glm::mix(delta(p.a),delta(p.b),p.t);
}

float State::arch_contact(int w,glm::vec3 centre,float radius) const {
    if (radius<=0 || (lost&(1u<<(kWheelBit+w)))) return 0;
    if (w<2 && (lost&(1u<<(w ? kWingR:kWingL)))) return 0;
    const float side=centre.x<0 ? -1.f:1.f;
    const auto shear=arch_shear(cage,centre)/radius;
    const auto hub=cage_car::hub_shift(hub_bend[w],radius);
    const float outside=side*(hub.x+history[w].track_shift)/radius;
    // Both lips can scrape before the sharp pinch that punctures a tyre.
    const float lip=std::max(-side*shear.x,std::abs(shear.z)*.81f);
    const float offset=std::max(outside,std::abs(hub.z)/radius);
    float contact=std::max(smooth01(.22f,.52f,lip),smooth01(.085f,.225f,offset));
    if (impressions[0].mm && cage.rest.size()==32) {
        // Check the lip over the crown and each shoulder. A narrow
        // dent can reach the tyre before it moves either frame rail.
        const car_lattice::PanelField sheet(cage.rest,impressions);
        for (const float z:{-.72f,0.f,.72f}) {
            const auto p=centre+radius*glm::vec3(0,z==0 ? .92f:.63f,z);
            const auto rail=cage_car::pickup(cage.rest.data(),8,p);
            const auto lo=glm::mix(cage.rest[rail.a],cage.rest[rail.b],rail.t);
            const auto hi=glm::mix(cage.rest[rail.a+2],cage.rest[rail.b+2],rail.t);
            const auto sample=glm::mix(lo,hi,std::clamp((p.y-lo.y)/std::max(.01f,hi.y-lo.y),0.f,1.f));
            const float press=-side*sheet.displacement(sample).x/radius;
            if (press>0) contact=std::max(contact,smooth01(.07f,.25f,press+outside));
        }
    }
    return contact;
}

// Repeated network snapshots and wheel-only changes leave the vertices alone.
// A panel crossing the tear threshold also changes its mesh.
bool State::same_body_mesh(const State& other) const {
    if (cage.pos!=other.cage.pos || marks!=other.marks || impressions!=other.impressions) return false;
    for (int p=1;p<kPieces;++p) {
        const float tear=.35f*piece_hp(p);
        if ((hp[p]<tear)!=(other.hp[p]<tear)) return false;
    }
    return true;
}

void shell_damage(State& s, const glm::vec3 wheel[4], float radius) {
    const Cage& c=s.cage;
    if (!c.valid() || c.stations<2) return;
    align_from_bend(s,wheel);
    for (auto& m:s.marks) {
        if (m.dent<=0.f) continue;
        for (const auto& beam:c.beams) {
            if (beam.rest>=beam.rest0 || beam.rest0<0.01f) continue;
            const auto a=c.rest[beam.a], b=c.rest[beam.b];
            // A strike between pillars loads the span even when neither
            // endpoint is inside the dent. Use rest coordinates throughout.
            const auto span=b-a;
            const float t=std::clamp(glm::dot(m.p-a,span)/std::max(glm::dot(span,span),1e-8f),0.0f,1.0f);
            const float distance=glm::distance(m.p,a+span*t);
            const float reach=std::max(0.65f,m.r+0.35f);
            if (distance>=reach) continue;
            const float along=std::abs(glm::dot(b-a,m.dir))/beam.rest0;
            const float shortening=(beam.rest0-beam.rest)*along*(1.0f-distance/reach);
            m.shortening=std::max(m.shortening,std::min(shortening,0.14f));
        }
    }
    if (radius<=0.0f) return;
    for (int w=0;w<4;++w) {
        const auto bit=uint16_t(1u<<(kWheelBit+w));
        if (s.lost&bit) continue;
        const auto shear=arch_shear(c,wheel[w]);
        const float strain=glm::length(shear)/radius;
        const float remaining=std::clamp((0.85f-strain)/0.60f,0.0f,1.0f);
        s.wheel_hp[w]=std::min(s.wheel_hp[w],remaining*kWheelHp);
        // A wheel forced into the arch can pinch the sidewall before
        // tearing off the hub. Require inward or trailing motion relative
        // to the upper mount. Vertical spring travel alone is harmless.
        const float inward=wheel[w].x<0 ? shear.x:-shear.x;
        const float trailing=w<2 ? shear.z:-shear.z;
        if (remaining<=0.0f) s.lost|=bit;
        else if (inward>.52f*radius || trailing>.64f*radius)
            s.flat|=uint8_t(1u<<w);
    }
}

// ---- A CAR'S DAMAGE
void State::reset(const Cage& built) {
    jammed=0;
    cage = built;
    cage.pos = cage.rest;
    for (Beam& b : cage.beams) b.rest = b.rest0;
    marks.clear();
    for (int p = 0; p < kPieces; ++p) hp[p] = piece_hp(p);
    lost = 0;
    windows = 0;
    for (int w = 0; w < kWindows; ++w) win_hp[w] = window_hp(w);
    for (float& h : wheel_hp) h = kWheelHp;
    for (auto& h:history) h={};
    impressions={};
    for (auto& bend:hub_bend) bend=glm::vec3(0);
    for (auto& arm:arm_peak) arm=0;
    flat = 0; burn = 0.0f; exploded = false;
    for (int w = 0; w < kWindows; ++w) { crack[w] = 0; crack_uv[w][0] = crack_uv[w][1] = 0; crack_seed[w] = 0; }
    fire = 0; fire_age = 0.0f; fire_total = false; fire_saved = 0; tumble = 0.0f;
    for (car_deform::Align& a : align) a = car_deform::Align{};      // (the cell is the car's own: kept)
    given.assign(cage.pos.size(), 0.0f);
    given_beam.assign(cage.beams.size(), 0.0f);
    gen = 0;
}

static bool impact_mark(State& s,glm::vec3 p,glm::vec3 inward,float radius,float scratch,float dent) {
    Mark* near=nullptr;
    float best=1e9f;
    for (auto& m:s.marks) {
        if (glm::dot(m.dir,inward)<=.50f) continue;
        const float d=glm::distance(m.p,p);
        const float reach=dent>0 ? .6f*std::max(m.r,radius):.75f*std::min(.5f,m.r);
        if (d<reach && d<best) { best=d; near=&m; }
    }
    if (!near) {
        Mark m;
        m.p=p; m.dir=inward; m.r=radius; m.scratch=scratch; m.dent=std::min(dent,kMaxDent);
        m.seed=uint8_t((int(std::lround(p.x*37.f))*73+int(std::lround(p.y*41.f))*19+
                        int(std::lround(p.z*29.f))*131+int(s.marks.size())*7)&0xFF);
        return add_mark(s,m);
    }
    const Mark before=*near;
    if (dent>0.f) {
        // A scuff has no structural weight. A fresh crease starts at
        // the actual impact even if the paint there was already worn.
        const float weight=near->dent>0.f ? std::min(.5f,dent/(near->dent+dent)):1.f;
        near->p=glm::mix(near->p,p,weight);
        near->dir=glm::normalize(glm::mix(near->dir,inward,weight));
        near->r=near->dent>0.f ? std::min(1.2f,std::max(near->r,radius)+.01f):radius;
        near->dent=std::min(kMaxDent,near->dent+(before.dent>0.f ? .7f:1.f)*dent);
    } else if (near->dent==0.f) {
        // Keep a trail of stationary scuffs as the contact moves.
        near->r=std::max(near->r,radius);
    }
    near->scratch=std::min(1.f,near->scratch+.6f*scratch);
    return *near!=before;
}

uint16_t hit(State& s, const Pieces& pc, glm::vec3 p, glm::vec3 n_in, float closing, float slide, float toughness, bool bend, float half_width) {
    if (!s.cage.valid()) return 0;
    closing = std::max(closing, 0.0f); slide = std::max(slide, 0.0f);
    toughness = std::max(toughness, 0.2f);
    if (glm::length(n_in) < 1e-4f) return 0;
    n_in = glm::normalize(n_in);
    // At a corner the contact can straddle two faces. Fade the measured
    // span there. A roof, floor or single point retains its local response.
    const float face=std::max(std::abs(n_in.x),std::abs(n_in.z));
    const float width=std::max(0.f,half_width)*glm::smoothstep(.90f,.98f,face);
    const auto span=contact_span(n_in,width);
    auto nearest=[&](glm::vec3 site) { return p+glm::clamp(site-p,-span,span); };
    bool changed = false;
    // the cage: from a blow at more than 9 km/h
    // A BLOW FROM ABOVE ON THE ROOF (landing on it, 2026-11-28): the roof is held only by its pillars, thin
    // beside the floor pan and the sills, and they give - it comes down kRoofCrush times as far as a blow
    // elsewhere would push in (a 3 m drop: ~0.35 m, was ~0.15). Still a dent of the cage, settled like any.
    float roof_top = -1e9f;
    for (size_t i = 2; i < s.cage.rest.size(); i += 4) roof_top = std::max({ roof_top, s.cage.rest[i].y, s.cage.rest[i + 1 < s.cage.rest.size() ? i + 1 : i].y });
    const bool roof_blow = n_in.y < -0.6f && p.y > roof_top - 0.35f;
    // Once both sides of the bumper are loaded, a severe end impact
    // can keep folding the rails. Bound the extra travel by the car's
    // own crumple zone. A narrow or offset strike retains a local dent.
    float limit=.50f;
    const float axial=closing*std::abs(n_in.z);
    if (bend && axial>20.f && width>std::abs(p.x) && std::abs(n_in.z)>.90f) {
        const float nose=s.cage.rest.front().z, tail=s.cage.rest.back().z;
        const float zone=crumple::end_length(tail-nose);
        if (n_in.z>0 ? p.z<nose+zone:p.z>tail-zone) {
            const float overlap=smooth01(0.f,.30f,width-std::abs(p.x));
            limit+=overlap*smooth01(20.f,32.f,axial)*(std::min(zone,.75f)-limit);
        }
    }
    const float crush=std::min(limit,std::max(0.f,closing-2.5f)*.04f/toughness);
    float roof_depth = 0.0f;
    if (closing > 2.5f && bend) {
        const float depth=roof_blow ? std::min(.55f,(closing-2.5f)*.04f*kRoofCrush/toughness):crush;
        if (roof_blow) roof_depth = depth;
        // (2026-11-27, late: 1 + 0.05 x closing up to 1.8 m reached half the car - a blow at the nose moved
        //  the doors' points. Now 0.75 + 0.035 x closing, at most 1.5 m: the cage's points are 0.6 m apart)
        const float r = std::clamp(0.75f + 0.035f * closing, 0.75f, 1.5f);
        if (roof_blow) {
            // (the roof comes down as a panel on its pillars: its points - the upper two of every station - by
            //  how near they are across it, counted 0.4 as any blow across its face, reaching 2 m; the sills not)
            for (size_t i = 2; i < s.cage.pos.size(); i += ((i % 4) == 2 ? 1 : 3)) {
                const glm::vec3 v = s.cage.pos[i] - p;
                const float d = 0.4f * glm::length(v - n_in * glm::dot(v, n_in)) / 2.0f;
                if (d < 1.0f) s.cage.pos[i] += n_in * (depth * (1.0f - d) * (1.0f - d));
            }
        } else {
            push(s.cage, p, n_in, depth, r, width);
        }
        settle(s.cage, p, r, 40, span);
        // THE CABIN KEEPS ITS SHAPE (2026-12-03): the cage's points round the people give kCabinCage level at
        // most - a T-bone at 60 km/h pushed the door half a metre into the seat. The roof may still come down.
        if (s.cell.valid)
            for (size_t i = 0; i < s.cage.pos.size(); ++i) {
                const glm::vec3 r0 = s.cage.rest[i];
                if (r0.z < s.cell.lo.z || r0.z > s.cell.hi.z) continue;
                glm::vec3 d = s.cage.pos[i] - r0;
                const float l = std::sqrt(d.x * d.x + d.z * d.z);
                if (l > kCabinCage) { d.x *= kCabinCage / l; d.z *= kCabinCage / l; s.cage.pos[i] = r0 + d; }
            }
        changed = true;
    }
    // a mark: its own dent and the paint scratched
    const float scr = std::min(1.0f, (slide > 1.2f ? 0.18f + 0.05f * slide : 0.0f) + (closing > 1.5f ? 0.06f * closing : 0.0f));
    // (2026-12-03, the crumple field: the blow's own dent is car_deform's - by the speed, reaching further the
    //  harder it is, with folds - where it was 7 cm at most in a dimple of half a metre)
    const float dent = kDentShare * car_deform::crush_depth(closing, toughness);
    if (scr > 0.02f || dent > 0.002f) {
        const float mr = std::max(std::clamp(0.14f + 0.012f * slide + 0.02f * closing, 0.14f, 0.5f), dent > 0.02f ? car_deform::crush_radius(closing) : 0.0f);
        changed|=impact_mark(s,p,n_in,mr,scr,dent);
        // Scuff the measured footprint without applying the blow again
        // at each sample. A post leaves only the original local mark.
        const float paint_radius=std::min(.5f,mr);
        if (width>.75f*paint_radius) {
            const int count=int(std::clamp(std::round(width/paint_radius),1.f,4.f));
            for (int i=1;i<=count;++i) {
                const auto offset=span*(float(i)/count);
                for (float side:{-1.f,1.f})
                    changed|=impact_mark(s,p+offset*side,n_in,paint_radius,scr,0.f);
            }
        }
    }
    // THE WINDOWS near the blow lose their strength (within 0.4 m of the glass's box); a crushed roof bursts the
    // glass under it - the windscreen and the side windows (the rear one too when it comes down far)
    auto box_d = [](glm::vec3 q, glm::vec3 c, glm::vec3 h) { return glm::length(glm::max(glm::abs(q - c) - h, glm::vec3(0.0f))); };
    if (roof_blow && closing > 2.5f && !bend) roof_depth = std::min(0.55f, (closing - 2.5f) * 0.04f * kRoofCrush / toughness);      // (a simulated cage: as hard on the glass)
    // (2026-12-05, CRASH SPECTACLE - engine/car_crashfx.h pane_cost: a pane CRACKS first - the laminated windscreen into a
    //  web that stays in, a toughened window crazed - and goes when its strength is gone; a door or pillar pushed in
    //  cracks the glass in it from further away; a blow while the car tumbles costs 2.5 times. Where it was first struck
    //  is kept (crack_uv, crack_seed): the web is drawn round it - glass.frag "A CRACKED CAR WINDOW")
    float zmid = 0.0f;
    if (!s.cage.rest.empty()) { float z0 = 1e9f, z1 = -1e9f; for (const glm::vec3& q : s.cage.rest) { z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); } zmid = 0.5f * (z0 + z1); }
    const bool rolled = s.tumble > 0.5f;
    for (int w = 0; w < kWindows; ++w) {
        if (!pc.whas[w] || (s.windows & (1u << w))) continue;
        const auto touch=nearest(pc.wc[w]);
        const float d = box_d(touch, pc.wc[w], pc.wh[w]);
        const bool same_side = w >= kWinDoorL && (touch.x < 0.0f) == (pc.wc[w].x < 0.0f) && std::abs(touch.z - pc.wc[w].z) < pc.wh[w].z + 0.6f;
        float cost = crashfx::pane_cost(w, closing, d, same_side, p.z < zmid, rolled);
        // (a crushed roof: the toughened glass under it bursts; the windscreen cracks right across and is pushed out only
        //  when the roof comes down far; the rear window holds a little longer)
        if (roof_depth > (w == kWinRear ? 0.22f : 0.10f)) cost = w == kWinFront && roof_depth < 0.30f ? std::max(cost, 0.85f * s.win_hp[w]) : 1e6f;
        if (cost <= 0.0f) continue;
        if (s.crack[w] == 0) {      // (the first blow: where on the pane - its box's long axes - and the web's seed)
            const glm::vec3 lo = pc.wc[w] - pc.wh[w], ext = glm::max(2.0f * pc.wh[w], glm::vec3(1e-3f));
            const glm::vec3 q = glm::clamp((touch - lo) / ext, glm::vec3(0.0f), glm::vec3(1.0f));
            s.crack_uv[w][0] = u8(255.0f * (w >= kWinDoorL ? q.z : q.x));
            s.crack_uv[w][1] = u8(255.0f * q.y);
            s.crack_seed[w] = uint8_t(crashfx::hash(uint32_t(std::lround(p.x * 97.0f) * 131 + std::lround(p.y * 89.0f) * 31 + std::lround(p.z * 83.0f)) + uint32_t(w)) & 0xFFu);
        }
        s.win_hp[w] -= cost;
        changed = true;
        if (s.win_hp[w] <= 0.0f) { s.win_hp[w] = 0.0f; s.windows |= uint8_t(1u << w); }
        s.crack[w] = std::max(s.crack[w], crashfx::crack_level(w, s.win_hp[w]));
    }
    // A hard blow must reach the engine end and point into the bay.
    if (closing >= crashfx::kFireFrontHit && s.fire == crashfx::kNoFire && s.cage.valid()) {
        float z0 = 1e9f, z1 = -1e9f;
        for (const glm::vec3& q : s.cage.rest) { z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
        const float into=pc.rear_engine ? -1.f:1.f;
        if (into*(p.z-pc.engine_z(z0,z1,.33f))<0.f && closing*into*n_in.z>=crashfx::kFireFrontHit &&
            car_engine::reaches_block(s.cage.rest,pc.rear_engine,p,n_in,crush,span.x))
            start_fire(s,crashfx::ignite_delay(uint32_t(s.gen)*7u+uint32_t(closing*10.f)));
    }
    // THE WHEELS: a blow over 8 m/s within 0.45 m of a wheel's tyre takes its strength (as the square of how
    // near); at none it is torn off its suspension
    uint16_t wheels_off = 0;
    if (pc.wheel_r > 0.0f && closing > 8.0f)
        for (int w = 0; w < 4; ++w) {
            const uint16_t bit = uint16_t(1u << (kWheelBit + w));
            if (s.lost & bit) continue;
            const float d=car_deform::tyre_distance(nearest(pc.wheel[w])-pc.wheel[w],pc.tyre_radius(w),pc.tyre_width(w))/.45f;
            if (d >= 1.0f) continue;
            s.wheel_hp[w] -= (closing - 8.0f) * 14.0f * (1.0f - d * d) / toughness * crashfx::wheel_blow_factor(n_in);      // (on its face, along the axle: 1.6 x - crashfx)
            changed = true;
            if (s.wheel_hp[w] <= 0.0f) { s.wheel_hp[w] = 0.0f; s.lost |= bit; wheels_off |= bit; }
        }
    // THE WHEELS' ALIGNMENT (2026-12-03, car_deform.h knock): a blow over 18 km/h near a wheel bends what holds it
    if (pc.wheel_r > 0.0f)
        for (int w = 0; w < 4; ++w)
            if (!(s.lost & (1u << (kWheelBit + w))) && car_deform::knock(s.align[w],pc.wheel[w],pc.tyre_radius(w),
                    nearest(pc.wheel[w]),n_in,closing,toughness,pc.tyre_width(w))) changed=true;
    // THE PIECES WHOSE HINGES, LATCH OR MOUNTS ARE NEAR IT lose hit points; at none they come off. (Until
    // 2026-11-27, late, a blow within 0.7 m of a piece's BOX cost it - and a door's box runs from the
    // wheel arch to behind the seat, sill to roof, so blows almost anywhere on the car took the doors'
    // points. A blow on the panel itself dents it where it is; only what holds it lets go.)
    uint16_t off = 0;
    // (the blow reaches as far in as it crushes the car: what holds a piece within kAnchorReach of the line
    //  from where it landed to where the crush stopped takes it)
    auto reach = [&](glm::vec3 a) {
        const auto from=nearest(a);
        const float t=std::clamp(glm::dot(a-from,n_in),0.f,crush);
        return glm::distance(a,from+n_in*t);
    };
    // Sliding against the paint cannot tear off a sound mount by
    // repeatedly reporting the same contact. Shear needs compression.
    const float shear=.05f*std::max(slide-4.f,0.f)*glm::smoothstep(2.f,4.f,closing);
    const float dmg=(10.f*std::max(closing-2.f,0.f)+shear)/toughness;
    if (dmg > 0.0f)
        for (int k = 1; k < kPieces; ++k) {
            if (!pc.has[k] || (s.lost & (1u << k))) continue;
            glm::vec3 a[4];
            const int na = anchors(pc, k, a);
            float w = 0.0f;
            for (int i = 0; i < na; ++i) { const float q = reach(a[i]) / kAnchorReach; w = std::max(w, 1.0f - q * q); }
            if (w <= 0.0f) continue;
            s.hp[k] -= dmg * w;
            changed = true;
            if (s.hp[k] <= 0.0f) { s.hp[k] = 0.0f; s.lost |= uint16_t(1u << k); off |= uint16_t(1u << k); }
        }
    off |= wheels_off;
    if (changed) ++s.gen;
    return off;
}

// ---- THE WIRE: header, cage points, marks, alignment, glass, fire and optional wheel damage.
static constexpr size_t kGlassFireTail = 11 + 4 * size_t(kWindows) + 4;
// The six window bits leave two scale flags for tall roofs and long
// overhangs. Keep 25 mm resolution on each axis that fits at that scale.
static_assert(kWindows==6);
static constexpr uint8_t kTallMarks=0x40,kLongMarks=0x80,kPaneBits=0x3f;
static glm::vec3 mark_step(uint8_t flags) {
    return {.025f,(flags&kTallMarks) ? .05f:.025f,(flags&kLongMarks) ? .0625f:.025f};
}
std::vector<uint8_t> encode(const State& s, uint8_t car) {
    std::vector<uint8_t> o;
    // Format 6 already describes intact and missing wheels. Low bits add
    // strength and peak arm strain, high bits add three signed bend values.
    uint8_t mask = 0;
    for (int w = 0; w < 4; ++w) {
        if (s.lost & (1u << (kWheelBit + w))) continue;
        if (s.wheel_hp[w] < kWheelHp || s.arm_peak[w] > 0) mask |= uint8_t(1u << w);
        if (s.hub_bend[w] != glm::vec3(0)) mask |= uint8_t(16u << w);
    }
    const bool history=s.has_history();
    bool thermal=false;
    for (const auto& w:s.history) thermal|=w.detailed();
    o.reserve(8 + kPieces + 3 * s.cage.pos.size() + 11 * s.marks.size() + kGlassFireTail +
              (history ? 93:mask ? 33:0));
    o.push_back(thermal ? 9 : history ? 8 : mask ? 7 : 6); o.push_back(car);
    o.push_back(uint8_t(s.gen & 0xFF)); o.push_back(uint8_t(s.gen >> 8));
    o.push_back(uint8_t(s.lost & 0xFF)); o.push_back(uint8_t(s.lost >> 8));
    uint8_t flags=s.windows&kPaneBits;
    for (const auto& m:s.marks) {
        if (std::abs(m.p.y)>127.f*.025f) flags|=kTallMarks;
        if (std::abs(m.p.z)>127.f*.025f) flags|=kLongMarks;
    }
    const auto step=mark_step(flags);
    o.push_back(flags);
    // Keep the ten health bytes of versions 2-8. Grille clips wear locally,
    // and their release is carried by the previously unused lost bit 11.
    for (int k = 1; k < kGrille; ++k) o.push_back(u8(s.hp[k] / piece_hp(k) * 255.0f));
    o.push_back(uint8_t(std::min<size_t>(s.cage.pos.size(), 255)));
    for (size_t i = 0; i < s.cage.pos.size() && i < 255; ++i) {
        const glm::vec3 d = (s.cage.pos[i] - s.cage.rest[i]) * 100.0f;
        o.push_back(uint8_t(q8(d.x))); o.push_back(uint8_t(q8(d.y))); o.push_back(uint8_t(q8(d.z)));
    }
    o.push_back(uint8_t(s.marks.size()));
    for (const Mark& m : s.marks) {
        for (int axis=0;axis<3;++axis) o.push_back(uint8_t(q8(m.p[axis]/step[axis])));
        o.push_back(uint8_t(q8(m.dir.x * 127.0f))); o.push_back(uint8_t(q8(m.dir.y * 127.0f))); o.push_back(uint8_t(q8(m.dir.z * 127.0f)));
        o.push_back(u8(m.r * 100.0f)); o.push_back(u8(m.scratch * 255.0f)); o.push_back(u8(m.dent * 500.0f));      // (format 5: 2 mm steps - to 0.51 m)
        // Older receivers ignore the spare byte after the seed.
        o.push_back(m.seed); o.push_back(u8(m.shortening * 1000.f));
    }
    // (format 4: the shots' - the flat tyres, the burn, blown up)
    // Rounding a warm tank up to the ignition byte would start a fire on the receiver.
    uint8_t heat = u8(s.burn * 255.f);
    if (s.burn < crashfx::kFuelIgnition && heat == u8(crashfx::kFuelIgnition * 255.f)) --heat;
    o.push_back(s.packed_flat()); o.push_back(heat); o.push_back(s.exploded ? 1 : 0);
    // (format 5: the wheels' alignment)
    for (const car_deform::Align& a : s.align) { o.push_back(uint8_t(q8(a.toe / car_deform::kMaxToe * 127.0f))); o.push_back(uint8_t(q8(a.camber / car_deform::kMaxCamber * 127.0f))); }
    // (format 6, 2026-12-05: the panes' cracks, where each was first struck and its seed; the fire's stage, its age in quarter
    //  seconds from -60 s, whether it spreads - engine/car_crashfx.h)
    for (int w = 0; w < kWindows; ++w) { o.push_back(s.crack[w]); o.push_back(s.crack_uv[w][0]); o.push_back(s.crack_uv[w][1]); o.push_back(s.crack_seed[w]); }
    {
        const int q = std::clamp(int(std::lround((s.fire_age + 60.0f) * 4.0f)), 0, 65535);
        o.push_back(s.fire); o.push_back(uint8_t(q & 0xFF)); o.push_back(uint8_t(q >> 8)); o.push_back(s.fire_total ? 1 : 0);
    }
    if (mask || history) {
        o.push_back(mask);
        for (int w = 0; w < 4; ++w) {
            if (mask & (1u << w)) {
                o.push_back(u8(s.wheel_hp[w] * (255.f / kWheelHp)));
                o.push_back(u8(s.arm_peak[w] * 255.f));
            }
            if (mask & (16u << w)) for (int k = 0; k < 3; ++k) {
                const auto q = uint16_t(std::lround(s.hub_bend[w][k] * 32767.f));
                o.push_back(uint8_t(q)); o.push_back(uint8_t(q >> 8));
            }
        }
    }
    if (history) for (const auto& w:s.history) {
        o.push_back(u8(w.tread-24));
        o.push_back(u8(w.wear*255));
        o.push_back(u8(w.pressure*200));
        o.push_back(u8(w.fluid*255));
        if (thermal) {
            // Same ten bytes per corner, even with 24 dents and every
            // suspension damaged. Keep fractional link strain below 100%.
            auto link=[](float v) { return v>=1 ? 15:std::min(14,int(v*15+.5f)); };
            auto diff=[](float v) { return int(std::round(std::copysign(std::sqrt(std::abs(v)*.8f),v)))+7; };
            o.push_back(uint8_t(link(w.lower)+16*link(w.upper)));
            o.push_back(uint8_t(link(w.rod)+16*link(w.strut)));
            o.push_back(uint8_t(diff(w.inner)+16*diff(w.outer)));
            o.push_back(u8(w.carcass-24));
        } else {
            o.push_back(u8(w.lower*255));
            o.push_back(u8(w.upper*255));
            o.push_back(u8(w.rod*255));
            o.push_back(u8(w.strut*255));
        }
        o.push_back(u8(128.f+500.f*w.track_shift));
        o.push_back(uint8_t(w.failures | (thermal ? u8(w.spot.peak*31/11)<<3:0)));
    }
    if (history) for (auto r:s.impressions) {
        o.push_back(r.node);
        o.push_back(r.mm);
    }
    return o;
}

bool decode(const uint8_t* d, size_t n, uint8_t& car, State& s) {
    if (!d || n < 7 + size_t(kGrille) || (d[0] < 2 || d[0] > 9)) return false;
    const size_t tail = d[0] >= 6 ? kGlassFireTail : d[0] >= 5 ? 11 : d[0] >= 4 ? 3 : 0;
    size_t at = 1;
    const uint8_t id = d[at++];
    const uint16_t gen = uint16_t(d[at] | (d[at + 1] << 8)); at += 2;
    const uint16_t lost = uint16_t(d[at] | (d[at + 1] << 8)); at += 2;
    const uint8_t flags=d[0]>=3 ? d[at++]:0;
    const uint8_t windows=flags&kPaneBits;
    const auto step=mark_step(flags);
    float hp[kPieces]{};
    for (int k = 1; k < kGrille; ++k) hp[k] = float(d[at++]) / 255.0f * piece_hp(k);
    hp[kGrille]=piece_hp(kGrille);
    const size_t np = d[at++];
    if (np != s.cage.rest.size() || n < at + 3 * np + 1) return false;
    std::vector<glm::vec3> pos(np);
    for (size_t i = 0; i < np; ++i, at += 3)
        pos[i] = s.cage.rest[i] + glm::vec3(float(int8_t(d[at])), float(int8_t(d[at + 1])), float(int8_t(d[at + 2]))) * 0.01f;
    const size_t nm = d[at++];
    size_t end = at + 11 * nm + tail;
    if (nm > size_t(kMaxMarks) || n < end) return false;
    // Validate the entire extension before changing any part of the old car.
    glm::vec3 bends[4]{};
    float strength[4]{}, arms[4]{};
    if (d[0] == 7 && (end == n || !d[end])) return false;
    if (d[0]>=8 && end==n) return false;
    const uint8_t mask = d[0] >= 7 ? d[end++] : 0;
    for (int w = 0; w < 4; ++w) {
        if (lost & (1u << (kWheelBit + w))) {
            if (mask & (17u << w)) return false;
            continue;
        }
        strength[w] = kWheelHp;
        if (mask & (1u << w)) {
            if (n - end < 2) return false;
            strength[w] = std::max(.01f, float(d[end++]) * (kWheelHp / 255.f));
            arms[w] = float(d[end++]) / 255.f;
        }
        if (mask & (16u << w)) {
            if (n - end < 6) return false;
            for (int k = 0; k < 3; ++k, end += 2)
                bends[w][k] = float(int16_t(d[end] | (d[end + 1] << 8))) / 32767.f;
            const float length = glm::length(bends[w]);
            // Rounding three components adds at most sqrt(3)/2 quantisation steps.
            if (length > 1.f + .87f / 32767.f) return false;
            if (length > 1.f) bends[w] /= length;
        }
    }
    WheelHistory history[4]{};
    car_lattice::Record impressions{};
    if (d[0]>=8) {
        if (n-end!=40+2*impressions.size()) return false;
        for (auto& h:history) {
            h.tread=24.f+d[end++];
            h.wear=d[end++]/255.f;
            h.pressure=d[end++]/200.f;
            h.fluid=d[end++]/255.f;
            if (d[0]==9) {
                const int arms=d[end++], links=d[end++], bands=d[end++];
                auto diff=[](int v){ return std::clamp(float((v-7)*std::abs(v-7))*1.25f,-60.f,60.f); };
                if ((bands&15)==15 || (bands>>4)==15) return false;
                h.lower=(arms&15)/15.f; h.upper=(arms>>4)/15.f;
                h.rod=(links&15)/15.f; h.strut=(links>>4)/15.f;
                h.inner=diff(bands&15); h.outer=diff(bands>>4);
                h.carcass=24.f+d[end++];
            } else {
                h.lower=d[end++]/255.f;
                h.upper=d[end++]/255.f;
                h.rod=d[end++]/255.f;
                h.strut=d[end++]/255.f;
            }
            h.track_shift=(int(d[end++])-128)/500.f;
            h.failures=d[end++];
            if (d[0]==9) { h.spot.seed((h.failures>>3)*(11.f/31)); h.failures&=7; }
            if (!h.valid()) return false;
        }
        for (auto& r:impressions) {r.node=d[end++]; r.mm=d[end++];}
        if (!car_lattice::valid(impressions)) return false;
    }
    if (end != n) return false;
    s.impressions=impressions;
    for (int w=0;w<4;++w) s.history[w]=history[w];
    car = id;
    s.marks.clear();
    for (size_t i = 0; i < nm; ++i, at += 11) {
        Mark m;
        m.p = glm::vec3(float(int8_t(d[at])), float(int8_t(d[at + 1])), float(int8_t(d[at + 2]))) * step;
        const glm::vec3 dir = glm::vec3(float(int8_t(d[at + 3])), float(int8_t(d[at + 4])), float(int8_t(d[at + 5])));
        m.dir = glm::length(dir) > 1.0f ? glm::normalize(dir) : glm::vec3(0.0f, 0.0f, 1.0f);
        m.r = std::max(0.02f, float(d[at + 6]) * 0.01f); m.scratch = float(d[at + 7]) / 255.0f; m.dent = float(d[at + 8]) * (d[0] >= 5 ? 0.002f : 0.001f);
        m.seed = d[0] >= 5 ? d[at + 9] : 0;
        m.shortening = d[0] >= 6 ? .001f * std::min(140,int(d[at+10])) : 0.f;
        s.marks.push_back(m);
    }
    if (tail) { s.unpack_flat(d[at]); s.burn = float(d[at + 1]) / 255.0f; s.exploded = d[at + 2] != 0; }
    if (tail >= 11)
        for (int w = 0; w < 4; ++w) {
            s.align[w].toe = float(int8_t(d[at + 3 + 2 * size_t(w)])) / 127.0f * car_deform::kMaxToe;
            s.align[w].camber = float(int8_t(d[at + 4 + 2 * size_t(w)])) / 127.0f * car_deform::kMaxCamber;
        }
    uint8_t crack[kWindows]{}, cuv[kWindows][2]{}, cseed[kWindows]{};
    uint8_t fire = 0; float fire_age = 0.0f; bool fire_total = false;
    if (d[0] >= 6) {      // (format 6: the cracks and the fire)
        size_t k = at + 11;
        for (int w = 0; w < kWindows; ++w, k += 4) { crack[w] = d[k]; cuv[w][0] = d[k + 1]; cuv[w][1] = d[k + 2]; cseed[w] = d[k + 3]; }
        fire = d[k] <= 3 ? d[k] : 0; fire_age = float(int(d[k + 1]) | (int(d[k + 2]) << 8)) * 0.25f - 60.0f; fire_total = d[k + 3] != 0;
    }
    s.cage.pos = pos;
    // (the beams take the shape as it is: if this machine gets the car and strikes it again,
    //  it bends on from here)
    for (Beam& b : s.cage.beams) b.rest = std::clamp(glm::distance(pos[b.a], pos[b.b]), 0.5f * b.rest0, 1.5f * b.rest0);
    s.lost = lost;
    for (int w = 0; w < 4; ++w) {
        s.hub_bend[w] = bends[w];
        s.wheel_hp[w] = strength[w];
        s.arm_peak[w] = arms[w];
    }
    s.hp[0] = piece_hp(0);
    s.windows = windows;
    for (int w = 0; w < kWindows; ++w) s.win_hp[w] = (windows & (1u << w)) ? 0.0f : crashfx::hp_of_crack(w, crack[w]);
    for (int w = 0; w < kWindows; ++w) { s.crack[w] = crack[w]; s.crack_uv[w][0] = cuv[w][0]; s.crack_uv[w][1] = cuv[w][1]; s.crack_seed[w] = cseed[w]; }
    if (d[0] >= 6) { s.fire = fire; s.fire_age = fire_age; s.fire_total = fire_total; }
    for (int k = 1; k < kPieces; ++k) s.hp[k] = (lost & (1u << k)) ? 0.0f : std::max(hp[k], 0.01f);
    s.gen = gen;
    return true;
}

}  // namespace vibe::car_damage

namespace vibe::car_damage {

uint16_t overload(State& s, const Pieces& pc, const std::vector<glm::vec3>& points, const std::vector<float>& over, float hp_per_m, const std::vector<float>* per_beam) {
    uint16_t off = 0;
    bool changed = false;
    // BY THE BEAMS A PIECE IS BOLTED TO (2026-12-04, round 5). By points, a mount took the yield of every cage point
    // within 0.6 m - all the beams that meet there, whichever way they run. The cage is coarse (its stations 0.7 m
    // apart, four corners each), so a hinge took the yield of a corner it is not fixed to: the bonnet's hinge at the
    // cowl that of the struck side's A-pillar corner (0.36 m off) in a side hit, a short car's door hinges that of
    // its crushed nose. A mount sits on the structure: it takes a beam's yield only where the beam passes it - within
    // kMountReach of the beam's line - and each beam's first kBeamGive of yield, in all, costs nothing.
    if (per_beam && per_beam->size() == s.cage.beams.size() && points.size() == s.cage.pos.size()) {
        if (s.given_beam.size() != per_beam->size()) s.given_beam.assign(per_beam->size(), 0.0f);
        for (size_t b = 0; b < per_beam->size(); ++b) {
            const float yb = (*per_beam)[b];
            if (yb <= 0.0f) continue;
            const float was = s.given_beam[b];
            s.given_beam[b] += yb;
            // (counted at both its ends, as by points: the same metres, the same hp_per_m)
            const float counted = 2.0f * (std::max(0.0f, s.given_beam[b] - kBeamGive) - std::max(0.0f, was - kBeamGive));
            if (counted <= 0.0f) continue;
            // (a beam across the inside - corner to opposite corner of the box - is not one a piece can be bolted to:
            //  it stands for the cage's stiffness against shear, and passes the cowl in a side hit)
            const int ca = s.cage.beams[b].a, cb = s.cage.beams[b].b;
            const bool end_face = ca / 4 == cb / 4 && (ca / 4 == 0 || ca / 4 == s.cage.stations - 1);
            if (((ca % 4) ^ (cb % 4)) == 3 && !end_face) continue;
            const glm::vec3 p0 = points[size_t(ca)], p1 = points[size_t(cb)];
            const glm::vec3 d = p1 - p0;
            const float dd = std::max(glm::dot(d, d), 1e-8f);
            // (a beam crumples where it was struck: at the end that was pushed in. Across the car the cowl's beam is
            //  shortened by a side hit at the struck end - the far side's door hinges, at its other end, keep theirs.
            //  e0, e1: each end's share by the square of how far it moved from where it was built, 1 each when they
            //  moved alike. Round 6: by the joints' yield, until then, the far end took a third - the cross beams'
            //  own yield is counted at both their ends - and the far side's door and wing lost 26 - 30 % in a 60 km/h
            //  side hit; by the distance moved, linearly, still 15 - 20 %: the car's frame is fitted to all its
            //  points, so the far side, which did not move, shows the crush's drift - 1.5 cm against 9)
            const glm::vec3 m0 = p0 - s.cage.rest[size_t(ca)], m1 = p1 - s.cage.rest[size_t(cb)];
            const float o0 = glm::dot(m0, m0), o1 = glm::dot(m1, m1);
            const float e0 = o0 + o1 > 1e-6f ? 2.0f * o0 / (o0 + o1) : 1.0f, e1 = 2.0f - e0;
            for (int k = 1; k < kPieces; ++k) {
                if (!pc.has[k] || (s.lost & (1u << k))) continue;
                glm::vec3 a[4];
                const int na = anchors(pc, k, a);
                float w = 0.0f;
                for (int j = 0; j < na; ++j) {
                    const float t = std::clamp(glm::dot(a[j] - p0, d) / dd, 0.0f, 1.0f);
                    w = std::max(w, (1.0f - glm::distance(a[j], p0 + d * t) / kMountReach) * (e0 + (e1 - e0) * t));
                    // A blow through the side peels the brackets off
                    // the pillar. The lever is the inward displacement
                    // of the supporting metal relative to the bracket
                    // depth. Limit the leverage once the panel folds.
                    if (k==kWingL || k==kWingR || k==kDoorL || k==kDoorR) {
                        const auto r0=s.cage.rest[ca],dr=s.cage.rest[cb]-r0;
                        const float u=std::clamp(glm::dot(a[j]-r0,dr)/std::max(1.e-8f,glm::dot(dr,dr)),0.f,1.f);
                        const float side=a[j].x<0 ? -1.f:1.f;
                        const auto movement=glm::mix(m0,m1,u);
                        const float intrusion=-side*movement.x-std::abs(movement.z);
                        const float peel=glm::smoothstep(.015f,.075f,intrusion);
                        const float weld=std::max(0.f,1.f-glm::distance(a[j],r0+dr*u)/kMountReach);
                        w=std::max(w,4.f*peel*weld*glm::mix(e0,e1,u));
                    }
                }
                if (w <= 0.0f) continue;
                // (a hinged piece - a door, the bonnet, the boot lid - hangs from a pillar or the cowl by hinges and
                //  a latch: pushed through it, across its face, it tears off; crushed along its face it jams, which
                //  the hinges carry. So it counts as far as the beam's crushed end was pushed across its face (from
                //  where it was built, cos squared): not a short car's doors next to its crushed nose, nor a bonnet
                //  over a cowl shortened by a side hit. A bolted panel - bumper, wing - takes it whichever way)
                const bool door = k == kDoorL || k == kDoorR, lid = k == kBonnet || k == kBoot;
                if (door || lid) {
                    const glm::vec3 m = e0 * (p0 - s.cage.rest[size_t(ca)]) + e1 * (p1 - s.cage.rest[size_t(cb)]);
                    const float mm = glm::dot(m, m);
                    const float c = mm > 1e-8f ? (door ? m.x : m.y) / std::sqrt(mm) : 0.0f;
                    w *= c * c;
                }
                s.hp[k] -= hp_per_m * counted * w;
                changed = true;
                if (s.hp[k] <= 0.0f) { s.hp[k] = 0.0f; s.lost |= uint16_t(1u << k); off |= uint16_t(1u << k); }
            }
        }
        // Interpolate local mount travel from the four rails. Compare spans
        // so that rigid motion alone cannot unlatch a door or crack a pane.
        const auto& c=s.cage;
        auto moved=[&](glm::vec3 p) {
            int i=0;
            while (i+8<c.stations*4 && c.rest[i+4].z<p.z) i+=4;
            auto frac=[](float x,float a,float b) { return std::clamp((x-a)/std::max(.01f,b-a),0.f,1.f); };
            auto section=[&](int j) {
                auto row=[&](int k) {
                    const float t=frac(p.x,c.rest[k].x,c.rest[k+1].x);
                    return glm::mix(c.pos[k]-c.rest[k],c.pos[k+1]-c.rest[k+1],t);
                };
                return glm::mix(row(j),row(j+2),frac(p.y,c.rest[j].y,c.rest[j+2].y));
            };
            return p+glm::mix(section(i),section(i+4),frac(p.z,c.rest[i].z,c.rest[i+4].z));
        };
        auto stretch=[&](glm::vec3 a,glm::vec3 b) {
            return glm::distance(moved(a),moved(b))-glm::distance(a,b);
        };
        if (c.valid() && c.stations>=2 && c.pos.size()>=size_t(4*c.stations)) {
            for (int k : {kDoorL,kDoorR,kBonnet,kBoot,kBumperF,kBumperR,kGrille}) {
                glm::vec3 a[4];
                if ((s.lost&(1u<<k)) || anchors(pc,k,a)!=3) continue;
                const bool bumper=k==kBumperF || k==kBumperR;
                const float tear=stretch(a[0],a[bumper?2:1]);
                const float pull=std::max(stretch(a[0],a[2]),stretch(a[1],a[2]));
                if ((k==kDoorL || k==kDoorR) && (pull<-.11f || (pull<-.065f && tear<-.08f)) && !s.loose(k)) {
                    const uint8_t bit=uint8_t(1u<<(k-kDoorL));
                    if (!(s.jammed&bit)) { s.jammed|=bit; changed=true; }
                }
                const float unzip=glm::smoothstep(.095f,.24f,std::max(tear,pull));
                if (tear>.24f || (k==kGrille && (tear>.075f || tear<-.12f)) ||
                    (bumper && unzip>=1 && s.loose(k))) {
                    s.hp[k]=0;
                    off|=uint16_t(1u<<k);
                    s.lost|=off;
                    changed=true;
                } else if (bumper && std::abs(stretch(a[0],a[1])-stretch(a[1],a[2]))>.17f &&
                           s.hp[k]>.23f*piece_hp(k)) {
                    s.hp[k]=.23f*piece_hp(k); // one end hangs from the surviving bracket
                    changed=true;
                } else if (unzip>0) {
                    // Stretch breaks successive welds. Unloading the seam
                    // cannot reattach it or keep deducting the same work.
                    const float residual=piece_hp(k)*(1-.91f*unzip);
                    if (residual<s.hp[k]) { s.hp[k]=residual; changed=true; }
                }
            }
            for (int w=0;w<kWindows;++w) {
                if (!pc.whas[w] || (s.windows&(1u<<w))) continue;
                const auto p=pc.wc[w], h=pc.wh[w];
                const glm::vec3 across=w>=kWinDoorL ? glm::vec3(0,0,h.z):glm::vec3(h.x,0,0);
                const glm::vec3 up(0,h.y,w==kWinFront?h.z:w==kWinRear?-h.z:0);
                const float left=std::abs(stretch(p-across-up,p+across+up));
                const float right=std::abs(stretch(p+across-up,p-across+up));
                const float strain=std::max(left,right);
                const float hp=window_hp(w)*(1-smooth01(.045f,w==kWinFront?.26f:.15f,strain));
                if (hp>=s.win_hp[w]) continue;
                if (!s.crack[w]) {
                    s.crack_uv[w][0]=left>right?24:231;
                    s.crack_uv[w][1]=24;
                    s.crack_seed[w]=uint8_t(crashfx::hash(s.gen+w*977u));
                }
                s.win_hp[w]=hp;
                s.crack[w]=std::max(s.crack[w],crashfx::crack_level(w,hp));
                if (hp<=0) s.windows|=uint8_t(1u<<w);
                changed=true;
            }
        }
        if (changed) ++s.gen;
        return off;
    }
    // (only the yield round a piece's hinges, latch or mounts costs it - falling off as 1 - d / 0.6 m. Until
    //  2026-11-27, late, every point within 0.3 m of a piece's box did: the doors' boxes held half the
    //  cage's points, and a hard crash anywhere strains the long beams the whole length of the car)
    // THE GIVE (2026-12-04, round 4): a piece's mounts take some bend before they let go. A 60 km/h hit side-on into a
    // wall yields every beam of the cage a little - the far side's and the far ends' mass is pulled along through
    // them - 0.3 - 0.8 at each of the 32 points; all of it was counted, and every piece came off, the bumpers and the
    // bonnet at the far ends with the struck side's doors. Where the car was struck the yield is 2 - 3 and more. So the
    // first kMountGive of each point's yield, in all its hits, costs nothing.
    if (s.given.size() != points.size()) s.given.assign(points.size(), 0.0f);
    for (size_t i = 0; i < points.size() && i < over.size(); ++i) {
        if (over[i] <= 0.0f) continue;
        const float was = s.given[i];
        s.given[i] += over[i];
        const float counted = std::max(0.0f, s.given[i] - kMountGive) - std::max(0.0f, was - kMountGive);
        if (counted <= 0.0f) continue;
        for (int k = 1; k < kPieces; ++k) {
            if (!pc.has[k] || (s.lost & (1u << k))) continue;
            glm::vec3 a[4];
            const int na = anchors(pc, k, a);
            float w = 0.0f;
            for (int j = 0; j < na; ++j) w = std::max(w, 1.0f - glm::distance(a[j], points[i]) / 0.6f);
            if (w <= 0.0f) continue;
            s.hp[k] -= hp_per_m * counted * w;
            changed = true;
            if (s.hp[k] <= 0.0f) { s.hp[k] = 0.0f; s.lost |= uint16_t(1u << k); off |= uint16_t(1u << k); }
        }
    }
    if (changed) ++s.gen;
    return off;
}

}  // namespace vibe::car_damage

namespace vibe::car_damage {

bool window_shot(State& s, int w) {
    if (w < 0 || w >= kWindows || (s.windows & (1u << w))) return false;
    s.win_hp[w] -= w == kWinFront ? 31.0f : 1e6f;          // (the windscreen holds two, the third goes through; the others burst)
    if (s.crack[w] == 0) { s.crack_uv[w][0] = s.crack_uv[w][1] = 128; s.crack_seed[w] = uint8_t(crashfx::hash(uint32_t(s.gen) + uint32_t(w) * 977u) & 0xFFu); }
    s.crack[w] = std::max(s.crack[w], crashfx::crack_level(w, std::max(s.win_hp[w], 0.0f)));
    ++s.gen;
    if (s.win_hp[w] > 0.0f) return false;
    s.win_hp[w] = 0.0f;
    s.windows |= uint8_t(1u << w);
    return true;
}

uint16_t explode(State& s, const Pieces& pc) {
    if (s.exploded) return 0;
    s.exploded = true;
    s.burn = 1.0f;
    uint16_t off = 0;
    for (int k = 1; k < kPieces; ++k)
        if (pc.has[k] && !(s.lost & (1u << k))) { s.hp[k] = 0.0f; s.lost |= uint16_t(1u << k); off |= uint16_t(1u << k); }
    // (two wheels go - the front left and the rear right: the wreck sits down crooked; the tyres all burn flat)
    for (int w : { 0, 3 }) {
        const uint16_t bit = uint16_t(1u << (kWheelBit + w));
        if (pc.wheel_r > 0.0f && !(s.lost & bit)) { s.wheel_hp[w] = 0.0f; s.lost |= bit; off |= bit; }
    }
    s.flat = 0x0F;
    for (int w = 0; w < kWindows; ++w) { s.win_hp[w] = 0.0f; s.crack[w] = 255; }
    s.windows = uint8_t((1u << kWindows) - 1u);
    // the cage blown out from inside: the roof up, the sides out (a push from the middle, outward everywhere)
    if (s.cage.valid()) {
        glm::vec3 c(0.0f);
        for (const glm::vec3& p : s.cage.rest) c += p;
        c /= float(s.cage.rest.size());
        for (size_t i = 0; i < s.cage.pos.size(); ++i) {
            glm::vec3 d = s.cage.rest[i] - c;
            d.y = std::max(d.y, 0.0f) * 1.5f;
            const float l = glm::length(d);
            if (l > 1e-3f) s.cage.pos[i] += d / l * (0.10f + 0.06f * float(i % 3));
        }
        for (Beam& b : s.cage.beams) b.rest = glm::distance(s.cage.pos[b.a], s.cage.pos[b.b]);
    }
    ++s.gen;
    return off;
}

float State::fuel_health_limit() const {
    // Fuel starvation stops the engine before ignition. Keep it above the
    // separate destroyed-engine threshold that can start a crash fire.
    return exploded ? 0.f : 1.f - .95f * std::min(1.f, burn / .50f);
}

ShotOut shot(State& s, const Pieces& pc, glm::vec3 p, glm::vec3 dir, float toughness, float scale) {
    ShotOut out;
    if (!s.cage.valid() || s.exploded) return out;
    toughness = std::max(toughness, 0.2f);
    dir = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0.0f, 0.0f, 1.0f);
    // a scorch with a small dent of its own (the mark's scratch is the burnt paint, its dent the softened panel)
    {
        const float mr = 0.12f;
        Mark* close_by = nullptr;
        float nd = 1e9f;
        for (Mark& m : s.marks) {
            const float d = glm::distance(m.p, p);
            if (d < 0.6f * std::max(m.r, mr) && d < nd) { nd = d; close_by = &m; }
        }
        if (close_by) {
            if (close_by->r<.35f) close_by->r=std::min(.35f,close_by->r+.015f);
            close_by->scratch = std::min(1.0f, close_by->scratch + 0.35f);
            if (close_by->dent<.06f) close_by->dent=std::min(.06f,close_by->dent+.006f/toughness);
        } else {
            Mark m; m.p = p; m.dir = dir; m.r = mr; m.scratch = 0.55f; m.dent = 0.008f / toughness;
            add_mark(s,m);
        }
    }
    // a tyre: within the wheel's radius of its centre, across the tyre's width (no heat: it is not the bay or the tank)
    bool on_wheel = false;
    if (pc.wheel_r > 0.0f)
        for (int w = 0; w < 4; ++w) {
            if (s.lost & (1u << (kWheelBit + w))) continue;
            const glm::vec3 d = p - pc.wheel[w];
            const float width=pc.tyre_width(w)>0.f ? pc.tyre_width(w):.60f;
            const float radius=pc.tyre_radius(w);
            if (car_deform::tyre_distance(d,radius,width)<radius*.05f) {
                on_wheel = true;
                if (!(s.flat & (1u << w))) { s.flat |= uint8_t(1u << w); out.tyre = w; }
                break;
            }
        }
    // a piece whose hinge, latch or mount the shot lands next to (a mirror goes at once, a door takes several)
    for (int k = 1; k < kPieces; ++k) {
        if (!pc.has[k] || (s.lost & (1u << k))) continue;
        glm::vec3 a[4];
        const int na = anchors(pc, k, a);
        float w = 0.0f;
        for (int i = 0; i < na; ++i) w = std::max(w, 1.0f - glm::distance(a[i], p) / 0.25f);
        if (w <= 0.0f) continue;
        s.hp[k] -= 14.0f * w / toughness;
        if (s.hp[k] <= 0.0f) { s.hp[k] = 0.0f; s.lost |= uint16_t(1u << k); out.off |= uint16_t(1u << k); }
    }
    // The engine occupies its end of the chassis. Keep the low tank
    // region separate from the power unit.
    float z0 = 1e9f, z1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (const glm::vec3& q : s.cage.rest) { z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    const float lz = std::max(z1 - z0, 0.5f);
    const float bay_edge=pc.engine_z(z0,z0+lz,.33f);
    out.bay=!on_wheel && (pc.rear_engine ? p.z>bay_edge:p.z<bay_edge);
    out.tank=!on_wheel && !out.bay && p.z>z0+(pc.rear_engine ? .45f:.62f)*lz && p.y<y0+.45f*(y1-y0);
    // Approximate projectile mass from relative size. A whole spread of
    // twelve .54-scale pellets deposits just under two rifle rounds of heat.
    // Once lit, only time advances the fire, even under sustained gunfire.
    if ((out.bay || out.tank) && s.burn < crashfx::kFuelIgnition) {
        const float rounds = out.bay ? 30.f : 24.f;
        const float mass = std::max(0.f, scale * scale * scale);
        s.burn += crashfx::kFuelIgnition * mass / (rounds * toughness);
        if (s.burn >= crashfx::kFuelIgnition - 1e-6f) {
            s.burn = crashfx::kFuelIgnition;
            out.ignited = true;
        }
    }
    ++s.gen;
    return out;
}

}  // namespace vibe::car_damage

namespace vibe::car_damage {

uint16_t corner_landing(State& s, float vn, unsigned mask, float toughness) {
    int down = 0;
    for (int w = 0; w < 4; ++w) if (mask & (1u << w)) ++down;
    const float cost = crashfx::corner_landing_cost(vn, down, toughness);
    if (cost <= 0.0f) return 0;
    uint16_t off = 0;
    for (int w = 0; w < 4; ++w) {
        const uint16_t bit = uint16_t(1u << (kWheelBit + w));
        if (!(mask & (1u << w)) || (s.lost & bit)) continue;
        s.wheel_hp[w] -= cost;
        if (s.wheel_hp[w] <= 0.0f) { s.wheel_hp[w] = 0.0f; s.lost |= bit; off |= bit; }
    }
    ++s.gen;
    return off;
}

float State::fire_health_limit() const {
    if (fire==crashfx::kNoFire) return 1.f;
    if (fire_saved) return float(fire_saved)/15.f;
    return 1.f-crashfx::smooth(0.f,crashfx::kFireGrow,fire_age);
}

bool State::cool_engine_fire(float litres) {
    if (litres<=0.f || (fire!=crashfx::kBurning && fire!=crashfx::kSmoulder)) return false;
    const bool total=fire_total;
    const auto saved=fire_saved;
    // Only the first water application moves the fire from growth to
    // die-down. Round up so that quantization cannot add damage.
    if (fire_age<crashfx::kFireGrow)
        fire_saved=uint8_t(std::ceil(15.f*fire_health_limit()));
    crashfx::cool_fire(fire_age,fire_total,litres);
    if (total==fire_total && saved==fire_saved) return false;
    ++gen;
    return true;
}

bool start_fire(State& s, float delay) {
    if (s.fire != crashfx::kNoFire) return false;
    s.fire = crashfx::kSmoulder;
    s.fire_saved = 0;
    s.fire_age = -std::max(delay, 0.0f);
    ++s.gen;
    return true;
}

bool landing(State& s, float dv, unsigned mask, float toughness, float hp_per_ms) {
    bool changed = false;
    for (int w = 0; w < 4; ++w)
        if ((mask & (1u << w)) && !(s.lost & (1u << (kWheelBit + w))) &&
            car_deform::knock_landing(s.align[w], (w & 1) == 0, dv, toughness, uint8_t(s.gen * 31u + unsigned(w)))) {
            changed = true;
            // (2026-12-05, car_landing.h: the wheel loses strength by the knock too - never to nothing in one landing)
            if (hp_per_ms > 0.0f) s.wheel_hp[w] = std::max(std::min(s.wheel_hp[w], 0.25f * kWheelHp), s.wheel_hp[w] - (dv - car_deform::kLandingKnock) * hp_per_ms / std::max(toughness, 0.2f));
        }
    if (changed) ++s.gen;
    return changed;
}

}  // namespace vibe::car_damage
