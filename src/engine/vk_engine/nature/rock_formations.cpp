#include <mutex>
#include <unordered_map>
#include <functional>
// Rock formations: the kit's file, and the rule that stands the pieces in the landscape
// (see rock_formations.h).
//
// THE RULE. Everything is found from the ground as it is drawn and from the roads' lines, with
// hashes of where it is - no state, the same list on every PC.
//
// Along a narrow road (every line but the coast highway), a station every 5 m, each side:
//   * a CUT - the ground stands more than 1.4 m over the road 5 m beyond the verge and more
//     than 3 m at 12 m: the cut face is dressed with a buttress (small), a cleft wall, an
//     overhang, a stack or an outcrop, its front 1.6 m beyond the verge, its back in the bank;
//   * the FOOT OF A BANK - the ground lies more than 2.2 m under the road 8 m out: a boulder
//     pile, an outcrop or a small stack where the fall eases (it may stand with its feet in
//     the river's edge);
//   * otherwise now and then an outcrop or a small pile 5 - 14 m from the verge;
//   * two GATES: the arch a third of the way along, its passage along the road, and the
//     leaning pillars two thirds along - on the most level ground beside the road near those
//     places (a metre of unevenness counts as 60 m of road), beside the road, never over it.
// On the home tile's CLIFFS: the ground's slope is read every 16 m, summed over 96 m cells;
// the three steepest cells that lie 240 m apart (not the castle's own rock) are dressed -
// buttresses standing at the cliff's foot, sunk into the face to over half their depth (as tall as the cliff
// there, at most 32 m), overhangs, cleft walls and stacks on the face itself, piles and
// outcrops at its foot.
// Every piece stands upright (its beds level), turned to face down the slope or toward the
// road, and is let into the ground: its ground line lies a little under the LOWEST ground
// anywhere beneath it, so no edge hangs in the air and the contact is everywhere inside the
// blend (cube.frag, rock_form.glsl).
// Nothing stands on a road or within 1.3 m of a verge, on a bridge, in the water, where the
// caller says no (buildings, the car park, the castle), or through another formation.
#include "engine/vk_engine/rock_formations.h"
#include "engine/buried.h"
#include "engine/cliff_assets.h"
#include "engine/slab_beds.h"     // (thick slabs: the bank shelf's smallest scale)
#include "engine/globe.h"
#include "engine/highway.h"
#include "engine/trails.h"
#include "engine/sea_cliffs.h"
#include "engine/rock_rule.h"       // (the rule for rocks in groups: few, apart, low)
#include "engine/bruna_giants.h"    // (the giant boulders: where they came to rest)
#include "engine/airfield.h"
#include "engine/road_clear.h"     // (THE rule that keeps rocks off every road)
#include "engine/water_course.h"
#include "engine/log.h"
#include "engine/seg_pack.h"
#include "engine/jobs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// (engine/terrain.h: the river's course - declared here, that header brings in the Windows
//  macros min and max that the code below does not expect)
#include "engine/river_channel.h"
#include "engine/cut_bank.h"
#include "engine/river_bluff.h"    // (the high cut bank below the race circuit)
namespace vibe { int world_river_course(const glm::vec2*& pts); glm::vec2 world_river_wander(glm::vec2 wp); }

namespace vibe::rockf {

namespace {

std::vector<Piece> g_kit;
std::vector<Inst>  g_inst;
bool g_placed = false;
int  g_why[11] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
int  g_shore_base = -1;                 // the shore kit's first piece (load_kit append), -1 none
int  g_bluff_base = -1;                 // the river bluff's (load_bluff_kit), -1 none
std::vector<bluff::Placed> g_bluff;     // where its pieces stand (lay_bluff)

uint32_t hash_u(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed | 1u) { (*this)(); (*this)(); }
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) / 16777216.0f; }
    float in(float a, float b) { return a + (b - a) * (*this)(); }
};

int find(const char* name) {
    for (size_t i = 0; i < g_kit.size(); ++i) if (g_kit[i].name == name) return int(i);
    return -1;
}

float slope_at(const Ground& g, float x, float z, glm::vec2* down = nullptr) {
    const glm::vec2 d(g(x + 4.0f, z) - g(x - 4.0f, z), g(x, z + 4.0f) - g(x, z - 4.0f));
    const float l = glm::length(d);
    if (down) *down = l > 1e-5f ? -d / l : glm::vec2(1.0f, 0.0f);
    return l / 8.0f;
}

float radius_of(const Piece& P, float s) { return 0.5f * s * std::max(P.bmax.x - P.bmin.x, P.bmax.z - P.bmin.z); }

// One formation, if it may stand there. c: its origin on the plan; `sink`: how far its ground
// line goes under the lowest ground beneath it (a share of its size, plus a hand's width).
// ROCKS BESIDE A ROAD LIE LOWER AND FURTHER APART (2026-12-03, the owner: "some rocks are really sticking out
// with many next to each other"). At a road's cuttings a formation stood every 0.85 of its width + 3 - 14 m:
// buttresses 15 m high and pillars 8 - 10 m, piece on piece, each with its ground line a hand's width under
// the LOWEST ground beneath it - the whole of it over the verge. The rule (engine/rock_rule.h): at least its
// own width of bare bank after each, a fifth to a third of its height let into the bank, the sizes of the
// tall kinds down by 15 %, no layered piece tipped past 26 degrees, and where the beds stand upright a
// stack becomes a boulder, not the upright pillars. VIBE_OLD_ROCKS=1: as before.
const bool kOldRocks = std::getenv("VIBE_OLD_ROCKS") != nullptr;

// How high over its origin a piece's belly is (rock_rule.h belly; m at scale 1), measured once.
float belly_of(int piece) {
    static std::mutex mx;
    static std::unordered_map<int, float> known;
    std::lock_guard<std::mutex> lk(mx);
    const auto it = known.find(piece);
    if (it != known.end()) return it->second;
    const game::LevelMesh m = g_kit[size_t(piece)].lod[1].whole();
    return known[piece] = rockrule::belly(m.verts.size(), [&](size_t i) { return m.verts[i].p; });
}

// The points of a piece's surface, the highest first.
const std::vector<glm::vec3>& points_down(int piece) {
    static std::unordered_map<int, std::vector<glm::vec3>> known;
    const auto [it, fresh] = known.try_emplace(piece);
    if (fresh) {
        const game::LevelMesh m = g_kit[size_t(piece)].lod[kLevels - 1].whole();
        for (const auto& v : m.verts) it->second.push_back(v.p);
        std::sort(it->second.begin(), it->second.end(), [](const glm::vec3& a, const glm::vec3& b) { return a.y > b.y; });
    }
    return it->second;
}

bool try_add(const Env& env, int piece, glm::vec2 c, float yaw, float scale, int why, float sink, bool checks = true, float wade = 0.0f) {
    if (piece < 0) return false;
    // GEOLOGY (2026-11-27): a formation on land follows the region's bedding (structure_at, the
    // same field the cliff walls and the rock's pattern follow). A layered piece (the stack, the
    // outcrop) is turned so its beds' strike runs along its own x and tilted by the dip (up to
    // 45 degrees) - its beds dip as the region's do - and sunk by what the tilt lifts its back,
    // so it grows out of the slope with no underside in the air. Where the beds stand near upright
    // or the rock is massive, layers are wrong: a stack becomes the upright pillars, an outcrop a
    // large boulder. And a face the cliff walls cover (over 55 degrees) keeps no formation of its own.
    float tilt = 0.0f;
    if (why <= 4) {
        if (cliff_base() >= 0 && slope_at(env.ground, c.x, c.y) > cliff_steep_tan()) return false;
        const std::string& nm = g_kit[size_t(piece)].name;
        if (nm == "stack" || nm == "outcrop") {
            const glm::vec3 F = structure_at(c.x, c.y);
            const uint32_t h = hash_u(uint32_t(int(c.x * 4.0f) + 65536), uint32_t(int(c.y * 4.0f) + 65536), 0x6E0Du);
            if (F.z > 0.5f || F.y > glm::radians(70.0f)) {
                if (nm == "stack" && kOldRocks) { const int p = find("pillars"); if (p >= 0) { piece = p; scale *= 0.75f; } }
                else {
                    static const char* kB[4] = { "boulder_l1", "boulder_l2", "boulder_l3", "boulder_l4" };
                    const int p = find(kB[h % 4u]);
                    if (p >= 0) { piece = p; scale = 0.9f + 0.5f * float((h >> 8) & 255u) / 255.0f; if (!kOldRocks && why <= 2) sink += 0.25f; }
                }
            } else {
                yaw = std::atan2(std::cos(F.x), std::sin(F.x)) + (float((h >> 4) & 255u) / 255.0f - 0.5f) * 0.3f;   // (its front down the dip)
                tilt = kOldRocks ? std::min(F.y, glm::radians(45.0f)) * (0.85f + 0.15f * float((h >> 12) & 255u) / 255.0f)
                                 : rockrule::formation_tilt(F.y, float((h >> 12) & 255u) / 255.0f);
            }
        }
    }
    const Piece& P = g_kit[size_t(piece)];
    if (tilt > 0.0f) sink += 0.8f * std::max(-P.bmin.z, P.bmax.z) * std::sin(tilt);     // (the tilt lifts its back by that: into the slope with it)
    const glm::vec2 ax(std::cos(yaw), -std::sin(yaw)), az(std::sin(yaw), std::cos(yaw));
    const float r = radius_of(P, scale);
    if (checks) {
        if (env.blocked && env.blocked(c.x, c.y, r)) return false;
        for (const Inst& o : g_inst) {
            const float ro = radius_of(g_kit[size_t(o.piece)], o.scale);
            if (glm::distance(glm::vec2(o.pos.x, o.pos.z), c) < 0.62f * (r + ro)) return false;
        }
    }
    float low = 1e9f;
    for (int j = 0; j < 5; ++j)
        for (int i = 0; i < 5; ++i) {
            const float u = scale * glm::mix(P.bmin.x, P.bmax.x, float(i) * 0.25f), v = scale * glm::mix(P.bmin.z, P.bmax.z, float(j) * 0.25f);
            const glm::vec2 q = c + ax * u + az * v;
            if (checks) {
                float d, h, s; int ln = 0;
                if (highway::nearest(q.x, q.y, 60.0f, d, h, s, ln)) {
                    const float k = highway::line_width(ln);
                    if (std::abs(d) * k < highway::kVerge * k + 1.3f) return false;
                }
                float dk; if ((highway::deck(q.x, q.y, dk) || highway::ramp_at(q.x, q.y, 14.0f, dk))) return false;
            }
            low = std::min(low, env.ground(q.x, q.y));
        }
    // (not in the water - but a pile at a bank's foot may stand with its feet in it: `wade`)
    // (the water here: the river falls toward the sea, so its level is a field - water_level_off)
    const float wl = env.level ? env.level(c.x, c.y) : env.water;
    const float centre = env.ground(c.x, c.y);
    if (checks && (low < wl + 0.3f - wade || centre < wl + 0.3f - 0.4f * wade)) return false;
    Inst in;
    in.piece = piece; in.yaw = yaw; in.scale = scale; in.why = why; in.tilt = tilt;
    // (the test row stands on the ground under each piece's middle: there it is the piece that is looked at)
    in.pos = glm::vec3(c.x, why == 5 ? centre - 0.25f : low - sink * scale - 0.10f, c.y);
    // (a road's formation: a share of its HEIGHT into the ground - a tall piece more, each its own share)
    if (!kOldRocks && why <= 2) {
        in.pos.y -= rockrule::lane_bury(scale * (P.bmax.y - P.bmin.y), rockrule::hash(c.x, c.y, 6.0f));
        if (P.name == "outcrop" || P.name == "pile" || P.name == "stack")
            in.pos.y = rockrule::shelf_base(in.pos.y, low, centre, scale * P.bmax.y);
    }
    // (a round one up to its belly - not the river's own, whose height goes by the water: place_river_big_rocks)
    if (why != 5 && why != 8 && P.name.rfind("boulder_", 0) == 0) in.pos.y = rockrule::belly_seat(in.pos.y, low, centre, belly_of(piece) * scale, P.bmax.y * scale);
    const glm::mat4 M = transform(in);
    in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 l((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z);
        const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
        in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
    }
    in.reach = glm::clamp((in.hi.y - in.lo.y) / 18.0f, 1.0f, 3.0f);      // (what is tall is seen from far)
    if (!clear_of_roads(in)) return false;
    g_inst.push_back(in);
    ++g_why[why];
    return true;
}

float yaw_of(glm::vec2 front) { return std::atan2(front.x, front.y); }

void place_lanes(const Env& env) {
    const int arch = find("arch"), cleft = find("cleft"), overhang = find("overhang"), stack = find("stack"),
              pillars = find("pillars"), pile = find("pile"), buttress = find("buttress"), outcrop = find("outcrop");
    for (int li = 1; li < highway::line_count(); ++li) {
        const std::vector<glm::vec3>& P = highway::line_points(li);
        if (P.size() < 8) continue;
        const float verge = highway::kVerge * highway::line_width(li);
        struct St { glm::vec3 p; glm::vec2 t; float run; };
        std::vector<St> st;
        float run = 0.0f, since = 1e9f;
        for (size_t i = 1; i + 1 < P.size(); ++i) {
            const float dl = glm::distance(glm::vec2(P[i].x, P[i].z), glm::vec2(P[i - 1].x, P[i - 1].z));
            run += dl; since += dl;
            if (since < 5.0f) continue;
            since = 0.0f;
            st.push_back({ P[i], glm::normalize(glm::vec2(P[i + 1].x - P[i - 1].x, P[i + 1].z - P[i - 1].z) + glm::vec2(1e-6f, 0.0f)), run });
        }
        const float len = run;
        auto rise = [&](const St& s, glm::vec2 nrm, float o) {
            const glm::vec2 q = glm::vec2(s.p.x, s.p.z) + nrm * (verge + o);
            return env.ground(q.x, q.y) - s.p.y;
        };
        auto usable = [&](const St& s) {
            float dk;
            return s.run > 70.0f && s.run < len - 30.0f && !(highway::deck(s.p.x, s.p.z, dk) || highway::ramp_at(s.p.x, s.p.z, 14.0f, dk));
        };
        // -- the gates first (they need the most room) --
        for (int gate = 0; gate < 2; ++gate) {
            const int piece = gate ? pillars : arch;
            if (piece < 0) continue;
            const Piece& G = g_kit[size_t(piece)];
            const float want = len * (gate ? 0.72f : 0.36f), sc = gate ? 0.85f : 0.80f;
            std::vector<std::pair<float, uint32_t>> cand;
            for (size_t i = 0; i < st.size(); ++i)
                for (uint32_t sd = 0; sd < 2; ++sd) {
                    if (!usable(st[i])) continue;
                    const glm::vec2 nrm = glm::vec2(-st[i].t.y, st[i].t.x) * (sd ? 1.0f : -1.0f);
                    // (the most level ground beside the road within reach of the wanted place:
                    //  a metre of unevenness counts as 60 m of road)
                    const float a = std::abs(rise(st[i], nrm, 4.0f)), b = std::abs(rise(st[i], nrm, 10.0f)), c = std::abs(rise(st[i], nrm, 18.0f));
                    const float uneven = std::max(a, std::max(b * 0.8f, c * 0.6f));
                    if (uneven > 4.0f || rise(st[i], nrm, 10.0f) + st[i].p.y < env.water + 0.5f) continue;
                    cand.emplace_back(std::abs(st[i].run - want) + 60.0f * uneven, uint32_t(i) * 2u + sd);
                }
            std::sort(cand.begin(), cand.end());
            for (const auto& cd : cand) {
                const St& s = st[cd.second / 2u];
                const glm::vec2 nrm = glm::vec2(-s.t.y, s.t.x) * ((cd.second & 1u) ? 1.0f : -1.0f);
                const float half = sc * (gate ? 0.5f * (G.bmax.z - G.bmin.z) + 1.0f : std::max(-G.bmin.x, G.bmax.x));
                // (the arch's passage runs along the road; the pillars face it)
                const float yaw = gate ? yaw_of(-nrm) : yaw_of(s.t);
                if (try_add(env, piece, glm::vec2(s.p.x, s.p.z) + nrm * (verge + 2.6f + half), yaw, sc, 3, 0.10f)) break;
            }
        }
        // -- cuts, feet of banks, and a rock here and there --
        for (uint32_t sd = 0; sd < 2; ++sd) {
            float next_cut = 0.0f, next_foot = 0.0f, next_side = 40.0f;
            for (size_t i = 0; i < st.size(); ++i) {
                const St& s = st[i];
                if (!usable(s)) continue;
                const glm::vec2 c(s.p.x, s.p.z), nrm = glm::vec2(-s.t.y, s.t.x) * (sd ? 1.0f : -1.0f);
                Rng r(hash_u(uint32_t(li), uint32_t(i) * 2u + sd, 0x51u));
                const float r5 = rise(s, nrm, 5.0f), r8 = rise(s, nrm, 8.0f), r12 = rise(s, nrm, 12.0f);
                const float pick = r();
                if (r5 > 1.4f && r12 > 3.0f) {
                    if (s.run < next_cut) continue;
                    int piece; float sc;
                    if (pick < 0.30f)      { piece = buttress; sc = glm::clamp((r12 + 5.0f) / 32.0f, 0.26f, 0.45f) * r.in(0.9f, 1.15f); }
                    else if (pick < 0.50f) { piece = cleft;    sc = r.in(0.45f, 0.72f); }
                    else if (pick < 0.68f) { piece = overhang; sc = r.in(0.45f, 0.66f); }
                    else if (pick < 0.85f) { piece = stack;    sc = r.in(0.70f, 1.05f); }
                    else                   { piece = outcrop;  sc = r.in(1.3f, 2.3f); }
                    if (piece < 0) continue;
                    if (!kOldRocks) sc = rockrule::lane_size(sc);
                    const Piece& K = g_kit[size_t(piece)];
                    const glm::vec2 at = c + nrm * (verge + 1.6f + sc * K.bmax.z);
                    const float turn = r.in(-0.18f, 0.18f), gap_u = r.in(0.0f, 1.0f);
                    if (try_add(env, piece, at, yaw_of(-nrm) + turn, sc, 0, 0.12f))
                        next_cut = s.run + (kOldRocks ? sc * (K.bmax.x - K.bmin.x) * 0.85f + 3.0f + 11.0f * gap_u
                                                      : rockrule::lane_gap(sc * (K.bmax.x - K.bmin.x), gap_u));
                } else if (r8 < -2.2f) {
                    if (s.run < next_foot) continue;
                    float o = 12.0f;
                    for (float q = 6.0f; q <= 16.0f; q += 2.0f) if (rise(s, nrm, q + 2.0f) - rise(s, nrm, q) > -0.5f) { o = q + 1.0f; break; }
                    int piece; float sc;
                    if (pick < 0.5f)       { piece = pile;    sc = r.in(0.55f, 1.0f); }
                    else if (pick < 0.85f) { piece = outcrop; sc = r.in(1.2f, 2.4f); }
                    else                   { piece = stack;   sc = r.in(0.5f, 0.8f); }
                    if (piece < 0) continue;
                    o = std::max(o, 2.0f + radius_of(g_kit[size_t(piece)], sc));
                    if (try_add(env, piece, c + nrm * (verge + o), r.in(-3.14f, 3.14f), sc, 1, 0.08f, true, 0.9f)) next_foot = s.run + r.in(22.0f, 55.0f);
                } else if (s.run >= next_side) {
                    const bool big = pick < 0.55f;
                    const int piece = big ? outcrop : pile;
                    const float sc = big ? r.in(1.0f, 2.2f) : r.in(0.45f, 0.8f);
                    if (piece < 0) continue;
                    const float o = r.in(5.0f, 14.0f) + radius_of(g_kit[size_t(piece)], sc);
                    if (try_add(env, piece, c + nrm * (verge + o), r.in(-3.14f, 3.14f), sc, 2, 0.08f)) next_side = s.run + r.in(35.0f, 90.0f);
                }
            }
        }
    }
}

// ---- CLIFF RUNS: the face pieces side by side ------------------------------------------------
// A face piece is 30 m wide at size 1 and its ends match its neighbours' (make_formations.py,
// "the cliff-face family") - when they stand at ONE size, at ONE height, each 96 % of its
// width from the last. So a run is laid out as a whole and its pieces are not let into the
// ground one by one.
constexpr float kFaceW = 30.0f, kFaceH = 45.0f;

// A formation at a given height (a piece of a run, a sea stack).
bool add_fixed(const Env& env, int piece, glm::vec2 c, float y, float yaw, float scale, int why, int look, bool keep_clear = true, float tilt = 0.0f, std::vector<Inst>* out = nullptr) {
    if (piece < 0) return false;
    const Piece& P = g_kit[size_t(piece)];
    const glm::vec2 ax(std::cos(yaw), -std::sin(yaw)), az(std::sin(yaw), std::cos(yaw));
    if (keep_clear) {
        if (env.blocked && env.blocked(c.x, c.y, radius_of(P, scale))) return false;
        for (int j = 0; j < 5; ++j)
            for (int i = 0; i < 5; ++i) {
                const glm::vec2 q = c + ax * (scale * glm::mix(P.bmin.x, P.bmax.x, float(i) * 0.25f)) + az * (scale * glm::mix(P.bmin.z, P.bmax.z, float(j) * 0.25f));
                float d, h, s; int ln = 0;
                if (highway::nearest(q.x, q.y, 60.0f, d, h, s, ln)) {
                    const float k = highway::line_width(ln);
                    if (std::abs(d) * k < highway::kVerge * k + 4.0f) return false;
                }
                float dk; if ((highway::deck(q.x, q.y, dk) || highway::ramp_at(q.x, q.y, 14.0f, dk))) return false;
            }
    }
    Inst in;
    in.piece = piece; in.yaw = yaw; in.scale = scale; in.why = why; in.look = look;
    in.pos = glm::vec3(c.x, y, c.y); in.tilt = tilt;
    const glm::mat4 M = transform(in);
    in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 l((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z);
        const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
        in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
    }
    // (what is tall is seen from far: its levels of detail are held further out)
    in.reach = glm::clamp((in.hi.y - in.lo.y) / 18.0f, 1.0f, 3.0f);
    if (cliff_wall_piece(piece) && scale < 1.0f) in.reach *= std::max(scale, 0.3f);      // (a scan laid small has the triangles of a large one: its fine levels stay as near as it is small)
    if (!clear_of_roads(in)) return false;
    if (out) { out->push_back(in); return true; }      // (a placer that works on several threads: it hands them in itself, in order)
    g_inst.push_back(in);
    ++g_why[why];
    return true;
}

// THE SEA CLIFF (2026-12-13: engine/sea_cliffs.h). The land itself is the cliff now - a ground feature that
// raises the coast south-east of home into sandstone faces 20 - 56 m high with the clifftop behind them, and the
// cliff walls (rock_cliffs.cpp) dress its steep ground. Until then this placed a row of white face meshes on a
// 40-degree slope: their tops stood over the land behind them (a wall with nothing behind it). What is left here is
// what the ground cannot be, all of scanned rock (engine/cliff_assets.h) and in the sea cliff's look (look 1), the same on every PC:
//   SEA STACKS and an ARCH on the shelf off the face, remnants of the cliff, each with a stump beside it and what broke off it round its foot;
//   LEDGES: cliff walls laid almost flat - the worn beds of the shelf, that rise out of the shallows here and there;
//   ROCKFALLS: a heap against the cliff, burst blocks before it, the greatest ones rolled furthest, into the water;
//   single blocks between;
//   and the RIM: crags along the cliff's edge that jut out over the drop.
void place_coast(const Env& env) {
    const int stack = find(kScanStack), arch = find("arch");
    const int heap = find("scan_b1"), great = find("scan_b2"), burst = find("scan_b3"), worn = find("scan_b4");
    const int ledge[4] = { find("scan_m1"), find("scan_m3"), find("scan_m4"), find("scan_m5") };
    if (stack < 0 || heap < 0 || great < 0 || burst < 0 || worn < 0) return;
    auto at = [&](float z, float u, glm::vec2& p, float& yaw) {      // (a point u metres inland of the face's foot at z; yaw facing the sea)
        const float m = sea_cliffs::line_m(z), k = std::sqrt(1.0f + m * m);
        p = glm::vec2(sea_cliffs::line_x(z) + sea_cliffs::off(z) - u * k, z);
        yaw = yaw_of(glm::normalize(glm::vec2(1.0f, -m)));
    };
    auto tall = [&](int piece) { return std::max(g_kit[size_t(piece)].bmax.y - g_kit[size_t(piece)].bmin.y, 1.0f); };
    // (the rule again: the same if its tiles are in, and right if they are not yet - this runs at start-up)
    auto bed = [&](glm::vec2 p) { return sea_cliffs::ground(env.ground(p.x, p.y), p.x, p.y); };
    Rng r(0xC0A57u);
    int n_stack = 0, n_ledge = 0, n_block = 0;
    // broken rock lies sunk by a quarter of its height (its zero: scan_cliffs_compose.py)
    auto lay = [&](int piece, glm::vec2 p, float size) {
        const float g = bed(p);
        if (g < sea_cliffs::kWater - 5.0f) return;                    // (past the shelf's edge)
        if (add_fixed(env, piece, p, g - 0.05f * size * tall(piece), r.in(-3.14f, 3.14f), size, 6, 1)) ++n_block;
    };
    auto block = [&]() { const float k = r(); return k < 0.40f ? great : k < 0.75f ? worn : burst; };
    glm::vec2 p; float yaw;
    // 1. the stacks: one in every 140 - 220 m of coast, 20 - 32 m off the face
    float z = -2330.0f + 60.0f * r();
    for (int k = 0; z < -1470.0f; ++k, z += r.in(140.0f, 220.0f)) {
        const float H = sea_cliffs::height(z);
        if (H < 14.0f || sea_cliffs::cove(z) > 0.3f) continue;
        const int piece = (k == 2 && arch >= 0) ? arch : stack;
        at(z, -r.in(20.0f, 32.0f), p, yaw);
        const float sc = (piece == arch ? 0.55f : r.in(0.46f, 0.80f)) * H / tall(piece), h = sc * tall(piece);
        if (!add_fixed(env, piece, p, bed(p) - 0.09f * h, yaw + r.in(-0.7f, 0.7f), sc, 6, 1, true, piece == stack ? r.in(-0.07f, 0.07f) : 0.0f)) continue;
        ++n_stack;
        const Piece& S = g_kit[size_t(piece)];
        const float R = 0.23f * sc * (S.bmax.x - S.bmin.x + S.bmax.z - S.bmin.z);
        for (int j = 0; j < 13; ++j) {
            const float a = 6.2831853f * (float(j) + r.in(-0.35f, 0.35f)) / 13.0f;
            const int b = j % 4 == 0 ? heap : block();
            lay(b, p + glm::vec2(std::cos(a), std::sin(a)) * (R * r.in(0.95f, 1.12f) + r.in(0.0f, 4.0f)), b == heap ? r.in(0.6f, 1.0f) : r.in(0.35f, 1.05f));
        }
        // (what is left of the next one)
        const float side = r() < 0.5f ? -1.0f : 1.0f;
        glm::vec2 q; float yq;
        at(z + side * (R + r.in(8.0f, 15.0f)), -r.in(22.0f, 36.0f), q, yq);
        const float ss = r.in(0.34f, 0.50f) * sc;
        if (add_fixed(env, stack, q, bed(q) - 0.22f * ss * tall(stack), r.in(-3.14f, 3.14f), ss, 6, 1, true, r.in(0.10f, 0.26f))) ++n_stack;
        for (int j = 0; j < 4; ++j) { const float a = r.in(0.0f, 6.28f); lay(block(), q + glm::vec2(std::cos(a), std::sin(a)) * r.in(5.0f, 9.0f), r.in(0.35f, 0.8f)); }
    }
    // 2. the ledges: a wall leans back 25 degrees; laid down until it lies along the bed there, its rim - where its rock goes into the
    //    slope it was made for - under the bed all round, its relief standing out of it
    for (z = -2345.0f; z < -1455.0f; z += r.in(17.0f, 32.0f)) {
        const int piece = ledge[size_t(r() * 4.0f) % 4];
        const float sc = r.in(0.75f, 1.25f), u = -r.in(20.0f, 42.0f), turn = r.in(-0.4f, 0.4f), dip = r.in(0.0f, 0.05f);
        if (piece < 0 || sea_cliffs::height(z) < 8.0f) continue;
        at(z, u, p, yaw);
        const Piece& P = g_kit[size_t(piece)];
        const float run = sc * P.bmax.y / 0.906f;                                             // (up its slope, foot to top)
        const glm::vec2 out(std::sin(yaw + turn), std::cos(yaw + turn)), across(out.y, -out.x);
        const float rise = std::atan2(bed(p - out * run) - bed(p), run) + dip;
        float y = 1e9f;
        for (int j = 0; j <= 4; ++j) for (int i = 0; i <= 4; ++i) {                           // (the rim's points: over the bed by the least of them)
            if (i % 4 && j % 4) continue;
            const float v = run * float(j) * 0.25f;
            y = std::min(y, bed(p + across * (sc * glm::mix(P.bmin.x, P.bmax.x, float(i) * 0.25f)) - out * (v * std::cos(rise))) - v * std::sin(rise));
        }
        if (add_fixed(env, piece, p, y - 0.1f, yaw + turn, sc, 6, 1, true, rise - glm::radians(65.0f))) ++n_ledge;
    }
    // 3. the rockfalls
    for (z = -2335.0f; z < -1465.0f; z += r.in(34.0f, 72.0f)) {
        const float H = sea_cliffs::height(z);
        if (H < 12.0f || sea_cliffs::cove(z) > 0.5f) continue;
        const float k = glm::clamp(H / 40.0f, 0.55f, 1.2f) * r.in(0.8f, 1.2f), w = 6.0f + 6.0f * k;
        const auto some = [&](int n, int piece, float wide, float u0, float u1, float s0, float s1) {
            for (int j = 0; j < n; ++j) { at(z + w * wide * r.in(-1.0f, 1.0f), -r.in(u0, u1), p, yaw); lay(piece >= 0 ? piece : block(), p, r.in(s0, s1)); }
        };
        some(r() < 0.5f ? 1 : 2, heap, 0.5f, 0.5f, 4.0f, 0.75f * k, 1.1f * k);
        some(2, burst, 0.8f, 5.0f, 13.0f, 0.7f * k, 1.1f * k);
        some(1, heap, 0.7f, 11.0f, 18.0f, 0.55f * k, 0.9f * k);
        some(2, great, 1.0f, 13.0f, 28.0f, 0.8f * k, 1.35f * k);
        some(1, worn, 1.0f, 16.0f, 32.0f, 0.8f * k, 1.3f * k);
        some(7, -1, 1.3f, 2.0f, 34.0f, 0.22f, 0.50f);
    }
    // 4. single blocks between them
    for (z = -2345.0f; z < -1455.0f; z += r.in(7.0f, 15.0f)) {
        const float u = -r.in(1.0f, 36.0f), size = r.in(0.22f, 0.70f);
        if (sea_cliffs::height(z) < 6.0f) continue;
        at(z, u, p, yaw); lay(block(), p, size);
    }
    // 5. THE RIM (2026-12-28, "a bit of overhang would be cool at some parts, near the outlook"): the cliff's edge is a broken row of crags - a
    //    hard bed standing out over the softer one under it, turf on top. The ground is a heightfield and rounds off into the drop; until
    //    then the walls stopped short of it and a smooth dome was the cliff's top. Small ones side by side, a great one now and then
    //    where the cliff is high, and three at Raven Point's terrace.
    const int crag[2] = { find("scan_k2"), find("scan_k3") };
    constexpr float kCragTop = 13.1f, kCragOut[2] = { 8.0f, 6.6f }, kCragWide[2] = { 1.45f, 0.95f };      // (scan_cliffs_compose.py CRAGS, CRAG_TOP)
    int n_rim = 0;
    if (crag[0] >= 0 && crag[1] >= 0) {
        Rng q(0xC4A6u);
        const auto edge = [&](float at_z, float in) { glm::vec2 e; float y; at(at_z, sea_cliffs::face_run(sea_cliffs::height(at_z)) + in, e, y); return e; };
        const auto rim = [&](float at_z, int k, float sc, float out, float over) {      // (out: how much of it stands out past the edge; over: its top over the ground there)
            const glm::vec2 along = glm::normalize(edge(at_z + 5.0f, 0.0f) - edge(at_z - 5.0f, 0.0f)), sea(along.y, -along.x);
            const float R = sc * kCragOut[k];
            const glm::vec2 c = edge(at_z, 0.0f) - sea * (R * (1.0f - out));
            const bool raven = russet_point::on_terrace(at_z);
            if (add_fixed(env, crag[k], c, bed(c - sea * (0.4f * R)) + over - sc * kCragTop, yaw_of(sea) + q.in(-0.22f, 0.22f), sc, 6, 1, !raven)) ++n_rim;
        };
        for (z = -2350.0f; z < -1450.0f;) {
            const float H = sea_cliffs::height(z);
            if (H < 13.0f || sea_cliffs::cove(z) > 0.45f || russet_point::on_terrace(z)) { z += 4.0f; continue; }
            const int k = q() < 0.55f ? 0 : 1;
            const bool great = H > 27.0f && q() < 0.24f;
            const float sc = std::min(great ? q.in(0.85f, 1.15f) : q.in(0.42f, 0.72f), 0.045f * H);
            const float half = 0.5f * sc * kCragOut[k] * 2.0f * kCragWide[k];
            z += 0.72f * half;
            rim(z, k, sc, great ? q.in(0.60f, 0.74f) : q.in(0.40f, 0.62f), q.in(-0.25f, 0.12f));      // (their tops as high as the turf behind)
            z += 0.72f * half + (q() < 0.18f ? q.in(3.0f, 9.0f) : 0.0f);
        }
        rim(russet_point::kZ - 14.0f, 1, 1.00f, 0.66f, -0.45f);
        rim(russet_point::kZ + 1.0f, 0, 1.12f, 0.66f, -0.45f);
        rim(russet_point::kZ + 17.0f, 1, 0.95f, 0.62f, -0.45f);
    }
    log::infof("[rocks] sea cliff: %d stacks, stumps and arches on the shelf, %d ledges, %d blocks and heaps, %d crags along the edge", n_stack, n_ledge, n_block, n_rim);
}

// A CRAG BAND on an inland cliff: three face pieces in the dark rock along the contour at the
// foot of the area's steepest ground, as tall as the slope rises behind them (at most 40 m),
// their backs in the slope.
void place_band(const Env& env, glm::vec2 at) {
    const int faces[4] = { find("face_a"), find("face_b"), find("face_c"), find("face_cave") };
    if (faces[0] < 0 || faces[1] < 0 || faces[2] < 0) return;
    glm::vec2 down;
    slope_at(env.ground, at.x, at.y, &down);
    glm::vec2 foot = at;
    for (int k = 0; k < 16; ++k) { foot += down * 3.0f; if (slope_at(env.ground, foot.x, foot.y) < 0.5f) break; }
    const float tall = env.ground(foot.x - down.x * 30.0f, foot.y - down.y * 30.0f) - env.ground(foot.x, foot.y);
    if (tall < 12.0f) return;
    const float sc = glm::clamp(tall / kFaceH, 0.35f, 0.9f), step = kFaceW * sc * 0.96f;
    const glm::vec2 t(-down.y, down.x), base = foot - down * (4.0f * sc);
    float low = 1e9f;
    for (int k = -1; k <= 1; ++k)
        for (float o = -0.5f; o <= 0.5f; o += 0.25f) { const glm::vec2 q = base + t * ((float(k) + o) * step) + down * (5.0f * sc); low = std::min(low, env.ground(q.x, q.y)); }
    for (int k = -1; k <= 1; ++k)
        add_fixed(env, faces[size_t(hash_u(uint32_t(int(at.x) + 4096), uint32_t(k + 2), 3u) % 3u + (k == 0 ? 1u : 0u)) % 4u], base + t * (float(k) * step), low - 0.8f * sc, yaw_of(down), sc, 7, 0);
}

void place_cliffs(const Env& env) {
    const int cleft = find("cleft"), overhang = find("overhang"), stack = find("stack"),
              pile = find("pile"), buttress = find("buttress"), outcrop = find("outcrop");
    constexpr float kR = 960.0f, kCell = 96.0f;
    constexpr int kN = int(2.0f * kR / kCell);
    std::vector<float> score(size_t(kN * kN), 0.0f);
    for (float z = -kR + 8.0f; z < kR; z += 16.0f)
        for (float x = -kR + 8.0f; x < kR; x += 16.0f) {
            if (env.ground(x, z) < env.water + 1.0f) continue;
            const float sl = slope_at(env.ground, x, z);
            if (sl > 0.8f) score[size_t(int((z + kR) / kCell) * kN + int((x + kR) / kCell))] += sl - 0.8f;
        }
    std::vector<std::pair<float, int>> order;
    for (int i = 0; i < kN * kN; ++i) if (score[size_t(i)] > 0.0f) order.emplace_back(-score[size_t(i)], i);
    std::sort(order.begin(), order.end());
    std::vector<glm::vec2> areas;
    for (const auto& o : order) {
        const glm::vec2 c(-kR + (float(o.second % kN) + 0.5f) * kCell, -kR + (float(o.second / kN) + 0.5f) * kCell);
        if (glm::length(c) < 170.0f) continue;                       // (the castle's own rock)
        bool far_enough = true;
        for (const glm::vec2& a : areas) if (glm::distance(a, c) < 240.0f) far_enough = false;
        if (!far_enough) continue;
        areas.push_back(c);
        log::infof("[rocks] cliff area %zu round (%.0f, %.0f): steepness %.1f", areas.size(), double(c.x), double(c.y), double(-o.first));
        if (areas.size() >= 3) break;
    }
    for (size_t ai = 0; ai < areas.size(); ++ai) {
        const glm::vec2 ac = areas[ai];
        struct Cand { uint32_t key; glm::vec2 p; };
        std::vector<Cand> cand;
        float steepest = 0.0f;
        for (float z = ac.y - 62.0f; z <= ac.y + 62.0f; z += 5.0f)
            for (float x = ac.x - 62.0f; x <= ac.x + 62.0f; x += 5.0f) steepest = std::max(steepest, slope_at(env.ground, x, z));
        const float thr = std::max(0.80f, 0.68f * steepest);
        {   // (a crag band where the area is steepest - before the single pieces, which then keep off it)
            glm::vec2 top = ac; float ts = 0.0f;
            for (float z = ac.y - 62.0f; z <= ac.y + 62.0f; z += 5.0f)
                for (float x = ac.x - 62.0f; x <= ac.x + 62.0f; x += 5.0f) { const float sl = slope_at(env.ground, x, z); if (sl > ts) { ts = sl; top = glm::vec2(x, z); } }
            // (not where the cliff walls cover the steep ground - rock_cliffs.cpp: a band and single pieces
            //  stood on the crest as teeth; the walls are the rock of the face now, the feet keep their scree)
            if (!std::getenv("VIBE_NO_CRAG_BANDS") && cliff_base() < 0) place_band(env, top);
        }
        for (float z = ac.y - 62.0f; z <= ac.y + 62.0f; z += 5.0f)
            for (float x = ac.x - 62.0f; x <= ac.x + 62.0f; x += 5.0f)
                if (slope_at(env.ground, x, z) > thr) cand.push_back({ hash_u(uint32_t(int(x) + 4096), uint32_t(int(z) + 4096), 0xC1u), glm::vec2(x, z) });
        std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.key < b.key; });
        int made = 0, feet = 0;
        for (const Cand& cd : cand) {
            if (made >= 13) break;
            Rng r(cd.key);
            glm::vec2 down;
            slope_at(env.ground, cd.p.x, cd.p.y, &down);
            const float pick = r();
            // the foot of the face under this point
            glm::vec2 foot = cd.p;
            for (int k = 0; k < 16; ++k) { foot += down * 3.0f; if (slope_at(env.ground, foot.x, foot.y) < 0.5f) break; }
            const float tall = env.ground(foot.x - down.x * 28.0f, foot.y - down.y * 28.0f) - env.ground(foot.x, foot.y);
            const float yaw = yaw_of(down) + r.in(-0.25f, 0.25f);
            bool ok = false;
            if (cliff_base() >= 0) {}
            else if (pick < 0.34f && tall > 8.0f && buttress >= 0) {
                const float sc = glm::clamp(tall * 1.15f / 32.0f, 0.32f, 1.0f);
                ok = try_add(env, buttress, foot - down * (sc * g_kit[size_t(buttress)].bmax.z * 0.55f), yaw, sc, 4, 0.10f);
            } else if (pick < 0.52f) ok = try_add(env, overhang, cd.p, yaw, r.in(0.8f, 1.3f), 4, 0.10f);
            else if (pick < 0.68f)   ok = try_add(env, cleft, cd.p, yaw, r.in(0.7f, 1.1f), 4, 0.10f);
            else if (pick < 0.86f)   ok = try_add(env, stack, cd.p, yaw, r.in(0.9f, 1.5f), 4, 0.10f);
            else                     ok = try_add(env, outcrop, cd.p, yaw, r.in(1.6f, 2.8f), 4, 0.10f);
            if (ok) ++made;
            if (feet < 5 && r() < 0.5f && cliff_base() < 0) {      // (with the cliff walls their own scree of boulders stands at the feet: rock_cliffs.cpp)
                const glm::vec2 side(-down.y, down.x);
                const bool big = r() < 0.5f;
                if (try_add(env, big ? pile : outcrop, foot + down * r.in(2.0f, 9.0f) + side * r.in(-25.0f, 25.0f), r.in(-3.14f, 3.14f), big ? r.in(0.6f, 1.1f) : r.in(1.2f, 2.4f), 4, 0.08f)) ++feet;
            }
        }
    }
}

}  // namespace

const std::vector<Piece>& kit() { return g_kit; }

void Lod::set(game::LevelMesh&& m) {
    mesh.pack(m.verts, m.idx);
    std::vector<game::LevelVertex>().swap(m.verts); std::vector<uint32_t>().swap(m.idx);
    look = std::move(m);
}
game::LevelMesh Lod::whole() const {
    game::LevelMesh m = look;
    mesh.unpack(m.verts, m.idx);
    return m;
}
bool placed() { return g_placed; }
const std::vector<Inst>& instances() { return g_inst; }
size_t take_out(const std::function<bool(const Inst&)>& gone) {
    size_t n = 0;
    for (Inst& in : g_inst) if (in.piece >= 0 && gone(in)) { in.piece = -1; ++n; }
    return n;
}

int shore_base() { return g_shore_base; }
bool load_bluff_kit(const char* path) {
    int base = -1;
    if (!load_kit(path, true, &base) || int(g_kit.size()) - base != bluff::kPieces) return false;
    g_bluff_base = base;
    return true;
}
bool bluff_covers(float x, float z, float r) { return !g_bluff.empty() && bluff::covers(g_bluff, glm::vec2(x, z), r); }
bool no_collider(const Inst& in) {
    return in.why == 10 && std::max(in.hi.x - in.lo.x, in.hi.z - in.lo.z) < 0.6f;
}

bool load_kit(const char* path, bool append, int* base) {
    const size_t keep = append ? g_kit.size() : 0;
    if (!append) { g_kit.clear(); g_shore_base = -1; }
    // (the file, or in a release its packed copy unpacked to the same bytes - engine/seg_pack.h)
    std::vector<uint8_t> bytes;
    if (!segpack::read_file_or_packed(path, bytes)) return false;
    size_t at = 0;
    auto rd = [&](void* dst, size_t size, size_t n) -> size_t {
        const size_t k = size ? std::min(n, (bytes.size() - at) / size) : 0;
        if (k) std::memcpy(dst, bytes.data() + at, k * size);
        at += k * size;
        return k;
    };
    std::vector<std::array<game::LevelMesh, kLevels>> read;      // (packed together below, on all cores)
    const bool wood_ok = append;          // (the shore kit's driftwood: wood, not the rock scan)
    char magic[4]; uint32_t count = 0;
    bool ok = rd(magic, 1, 4) == 4 && std::memcmp(magic, "RKF2", 4) == 0 && rd(&count, 4, 1) == 1 && count < 64;
    for (uint32_t pi = 0; ok && pi < count; ++pi) {
        Piece P;
        char name[25] = {}; uint32_t levels = 0;
        ok = rd(name, 1, 24) == 24 && rd(&levels, 4, 1) == 1 && levels == uint32_t(kLevels);
        P.name = name;
        std::array<game::LevelMesh, kLevels> levels_read;
        for (int l = 0; ok && l < kLevels; ++l) {
            uint32_t nv = 0, ni = 0; float bb[6];
            ok = rd(&nv, 4, 1) == 1 && rd(&ni, 4, 1) == 1 && rd(bb, 4, 6) == 6 && nv < 4000000u && ni < 12000000u;
            if (!ok) break;
            game::LevelMesh& m = levels_read[size_t(l)];
            static_assert(sizeof(game::LevelVertex) == 32, "the file's vertex is the engine's");
            m.verts.resize(nv); m.idx.resize(ni);
            ok = rd(m.verts.data(), sizeof(game::LevelVertex), nv) == nv && rd(m.idx.data(), 4, ni) == ni;
            m.bmin = glm::vec3(bb[0], bb[1], bb[2]); m.bmax = glm::vec3(bb[3], bb[4], bb[5]);
            // (the rock material: the landscape's rock scan laid on by world position - cube.frag,
            //  rock_form.glsl; normal index -9 says "a rock formation")
            m.tex_albedo = 7; m.tex_normal = -9; m.triplanar = true; m.uv_scale = 0.30f;
            m.fallback = glm::vec3(0.34f, 0.32f, 0.29f);
            m.ssdm = 0.075f;                                   // the scan's stones and ribs stand out this far (m)
            if (P.name.rfind("scan_", 0) == 0) m.ssdm = 0.0f;       // (a scanned cliff wall: its relief is its own - rock_scans.cpp)
            if (wood_ok && P.name.rfind("drift", 0) == 0) {
                // (bleached driftwood: the weathered timber laid on by world position, pale grey)
                m.tex_albedo = 17; m.tex_normal = -1; m.uv_scale = 0.6f;
                m.fallback = glm::vec3(0.62f, 0.59f, 0.54f);
                m.ssdm = 0.0f;
            }
            if (l == 0) { P.bmin = m.bmin; P.bmax = m.bmax; }
        }
        float g[4]; uint32_t n[3];
        ok = ok && rd(g, 4, 4) == 4 && rd(n, 4, 3) == 3 && n[0] * n[1] * n[2] < 4000000u;
        if (ok) {
            P.org = glm::vec3(g[0], g[1], g[2]); P.cell = g[3]; P.n = glm::ivec3(int(n[0]), int(n[1]), int(n[2]));
            P.solid.resize(size_t(n[0]) * n[1] * n[2]);
            ok = rd(P.solid.data(), 1, P.solid.size()) == P.solid.size();
        }
        if (ok) { g_kit.push_back(std::move(P)); read.push_back(std::move(levels_read)); }
    }
    if (!ok) { g_kit.resize(keep); return false; }
    std::vector<uint8_t>().swap(bytes);
    jobs::parallel_for(int(read.size()), 1, [&](int a, int b) {
        for (int i = a; i < b; ++i) for (int l = 0; l < kLevels; ++l) g_kit[keep + size_t(i)].lod[l].set(std::move(read[size_t(i)][size_t(l)]));
    });
    if (append && g_kit.size() > keep) { if (base) *base = int(keep); else g_shore_base = int(keep); }
    return !g_kit.empty();
}

void drop_kit(size_t from) { if (from < g_kit.size()) g_kit.resize(from); }

glm::mat4 transform(const Inst& in) {
    glm::mat4 M = glm::translate(glm::mat4(1.0f), in.pos);
    M = glm::rotate(M, in.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    if (in.tilt != 0.0f) M = glm::rotate(M, in.tilt, glm::vec3(1.0f, 0.0f, 0.0f));      // (the cliff walls: rock_cliffs.cpp)
    if (in.roll != 0.0f) M = glm::rotate(M, in.roll, kWallOut);
    return glm::scale(M, glm::vec3(in.scale));
}

// THE KEEP-CLEAR TEST every rock placer goes through last (see rock_formations.h).
bool clear_of_roads(const Inst& in, float margin, glm::vec3* where) {
    static const bool off = std::getenv("VIBE_ROCK_NO_ROAD_GATE") != nullptr;
    if (off && !where) return true;
    if (in.piece < 0 || size_t(in.piece) >= g_kit.size()) return true;
    const Piece& P = g_kit[size_t(in.piece)];
    const glm::mat4 M = transform(in);
    // (the road system lies in home's coordinates; the piece in the chart's)
    const globe::Ring& rg = globe::ring_now();
    const bool away = !globe::current().home;
    if (away && !rg.on) return true;
    const glm::vec3 ext = (P.bmax - P.bmin) * in.scale;
    const int nx = std::clamp(int(std::ceil(ext.x / 3.0f)), 2, 10), nz = std::clamp(int(std::ceil(ext.z / 3.0f)), 2, 10), ny = ext.y > 6.0f ? 3 : 2;
    // (2026-12-11: a COLUMN of the box at a time - the levels' points across it, and the height the column spans. It
    //  was point by point, each point's own height against the road's window (h - 0.4 .. h + 5): a piece let into the
    //  ground by more than 0.4 m whose next level stood 5 m or more over the road had no point in the window - a rock
    //  across the asphalt was "not in the way". engine/road_clear.h: the rule.)
    bool hit = false, hit_point = false;          // (hit_point: what the old point-by-point test said)
    glm::vec3 at(0.0f);
    for (int j = 0; j <= nz && !hit_point; ++j)
        for (int i = 0; i <= nx && !hit_point; ++i) {
            glm::vec3 w[3];
            float y_lo = 1e9f, y_hi = -1e9f;
            for (int k = 0; k < ny; ++k) {
                const glm::vec3 l(glm::mix(P.bmin.x, P.bmax.x, float(i) / float(nx)), glm::mix(P.bmin.y, P.bmax.y, float(k) / float(ny - 1)), glm::mix(P.bmin.z, P.bmax.z, float(j) / float(nz)));
                w[k] = glm::vec3(M * glm::vec4(l, 1.0f));
                y_lo = std::min(y_lo, w[k].y); y_hi = std::max(y_hi, w[k].y);
                if (away) { const glm::dvec2 h = rg.to_home(glm::dvec2(w[k].x, w[k].z)); w[k].x = float(h.x); w[k].z = float(h.y); }
            }
            for (int k = 0; k < ny && !hit_point; ++k) {
                // (every line of the road system, by its own width: the coast highway, its side roads and junction
                //  mouths, the castle lane, the package roads - carriageway and verge, plus the margin; only what spans
                //  from just under the surface to 5 m over it: a root under the road or a rock on the cut's top is not
                //  in the way)
                if (!road_clear::on_road(w[k].x, w[k].z, 0.0f, y_lo, y_hi, margin)) continue;
                if (!hit) { hit = true; at = w[k]; }
                if (road_clear::on_road(w[k].x, w[k].z, 0.0f, w[k].y, w[k].y, margin)) { hit_point = true; at = w[k]; }
            }
        }
    if (!hit) return true;
    if (where) *where = at;
    if (!hit_point) {
        // (one the old test let stand: counted, and its place logged - the first few)
        if (!where) {
            road_clear::count(road_clear::kColumn);
            if (road_clear::removed(road_clear::kColumn) <= 24)
                log::infof("[rocks] on a road (seen by the column test): %s (why %d) at (%.1f, %.1f, %.1f), its point (%.1f, %.1f, %.1f)%s", P.name.c_str(), in.why,
                           double(in.pos.x), double(in.pos.y), double(in.pos.z), double(at.x), double(at.y), double(at.z), road_clear::keep() ? " (kept: VIBE_ROCKS_ON_ROADS)" : "");
        }
        if (road_clear::keep()) return true;
    }
    return false;
}

// ROCKS IN THE WATER: boulders and small piles standing in the stream's rapids and below its
// steps, and some in the river near its banks (never in the middle: a swimmer always has a
// way). By rule along the courses (engine/water_course.h; the river's polyline and its bend),
// the same on every PC. The water shader parts the current round each (water_fx.cpp
// river_piers: pillow, wake, eddies). Sized so that they stand 0.3 - 1.2 m out of the water.
void place_water_rocks(const Env& env) {
    const int pile = find("pile"), outcrop = find("outcrop");
    if (pile < 0 && outcrop < 0) return;
    auto add = [&](int piece, glm::vec2 c, float water_y, float out_of_water, float max_r, float yaw) {
        if (piece < 0) return false;
        const Piece& P = g_kit[size_t(piece)];
        const float bed = env.ground(c.x, c.y);
        const float depth = water_y - bed;
        if (depth < 0.15f) return false;
        const float sink = 0.25f;
        float sc = (depth + out_of_water + sink) / std::max(P.bmax.y, 0.1f);
        sc = std::min(sc, max_r / std::max(radius_of(P, 1.0f), 0.1f));
        if (sc < 0.08f) return false;
        if (sc * P.bmax.y - sink - 0.1f - depth < 0.12f) return false;         // (it must stand out of the water: too deep here for its size)
        // (stood on the lowest ground under it, it may end under water: then a size larger, as
        //  far as it may be, and then not here)
        const float sc_max = max_r / std::max(radius_of(P, 1.0f), 0.1f);
        for (int tries = 0; tries < 3; ++tries) {
            if (!try_add(env, piece, c, yaw, sc, 8, sink / sc, true, 1000.0f)) return false;
            const float top = g_inst.back().pos.y + sc * P.bmax.y;
            if (top >= water_y + 0.15f) return true;
            g_inst.pop_back(); --g_why[8];
            const float sc2 = sc + (water_y + 0.15f + out_of_water - top) / std::max(P.bmax.y, 0.1f);
            if (sc2 > sc_max) return false;
            sc = sc2;
        }
        return false;
    };
    // The same, tried from `c` outward along `side` (toward a bank) until the water is shallow
    // enough for a rock of that size to stand out of it.
    auto add_toward_bank = [&](int piece, glm::vec2 c, glm::vec2 side, float span, float water_y, float out_of_water, float max_r, float yaw) {
        for (int k = 0; k <= 8; ++k)
            if (add(piece, c + side * (span * float(k) / 8.0f), water_y, out_of_water, max_r, yaw)) return true;
        return false;
    };
    // The stream: below every step a boulder or two, and now and then one in a run.
    const wc::Course& st = wc::stream(env.water);
    if (st.ok) {
        for (size_t i = 1; i + 1 < st.pts.size(); ++i) {
            if (!wc::joined(st, int(i) - 1) || !wc::joined(st, int(i))) continue;      // (within one course)
            const glm::vec4 A = st.pts[i - 1], B = st.pts[i], C = st.pts[i + 1];
            const glm::vec2 d = glm::normalize(glm::vec2(C) - glm::vec2(B)), nrm(-d.y, d.x);
            Rng r(hash_u(uint32_t(i), 0x57AE11u, 9u));
            const float drop_in = A.z - B.z, run = (B.z - C.z) / std::max(glm::distance(glm::vec2(B), glm::vec2(C)), 1.0f);
            const float hw = std::abs(B.w);
            if (B.w < 0.0f && drop_in > 0.05f) {      // (a step ends at B: water_course.h)
                const int n = 1 + (r() < 0.5f ? 1 : 0);
                for (int k = 0; k < n; ++k) {
                    const float sd = r() < 0.5f ? -1.0f : 1.0f;
                    const glm::vec2 c = glm::vec2(B) + d * r.in(1.2f, 3.5f) + nrm * (sd * hw * r.in(0.0f, 0.5f));
                    add_toward_bank(r() < 0.6f ? outcrop : pile, c, nrm * sd, hw * 1.3f, B.z, r.in(0.2f, 0.7f), std::min(0.6f * hw + 0.8f, 2.6f), r.in(-3.14f, 3.14f));
                }
            } else if (run > 0.01f && r() < 0.5f) {
                const float sd = r() < 0.5f ? -1.0f : 1.0f;
                const glm::vec2 c = glm::vec2(B) + d * r.in(0.0f, 4.0f) + nrm * (sd * hw * r.in(0.3f, 0.6f));
                add_toward_bank(outcrop, c, nrm * sd, hw * 1.0f, B.z, r.in(0.15f, 0.5f), std::min(0.55f * hw + 0.6f, 2.2f), r.in(-3.14f, 3.14f));
            }
        }
    }
    // The river: every ~50 m a chance of one near a bank (the outer third of its channel), more
    // where it is narrow; none within 35 m of a bridge or the castle's lake.
    {
        const glm::vec2* rp = nullptr;
        const int rn = world_river_course(rp);
        auto world_of = [](glm::vec2 q) { glm::vec2 w = q; for (int k = 0; k < 6; ++k) w = q - world_river_wander(w); return w; };
        float s = 0.0f;
        int idx = 0;
        for (int i = 0; i + 1 < rn; ++i) {
            const glm::vec2 a = rp[i], b = rp[i + 1];
            const float len = glm::distance(a, b);
            for (float u = std::fmod(50.0f - std::fmod(s, 50.0f), 50.0f); u < len; u += 50.0f, ++idx) {
                const float along = s + u;
                if (along < 140.0f || along > 2050.0f) continue;              // (not on home's lake; not in the tidal mouth)
                Rng r(hash_u(uint32_t(idx), 0x41BE2u, 17u));
                if (r() > 0.55f) continue;
                const glm::vec2 qd = (b - a) / len;
                const glm::vec2 q = a + qd * u;
                const glm::vec2 w = world_of(q);
                if (glm::distance(w, glm::vec2(43.4f, 297.4f)) < 45.0f) continue;      // (the stone bridge and its pool)
                bool near_bridge = false;
                for (float ox = -35.0f; ox <= 35.0f && !near_bridge; ox += 7.0f)
                    for (float oz = -35.0f; oz <= 35.0f && !near_bridge; oz += 7.0f) { float dk; if ((highway::deck(w.x + ox, w.y + oz, dk) || highway::ramp_at(w.x + ox, w.y + oz, 14.0f, dk))) near_bridge = true; }
                if (near_bridge) continue;
                const float hw = 7.0f + 9.0f * glm::smoothstep(1450.0f, 1900.0f, w.x);
                const glm::vec2 nrm(-qd.y, qd.x);
                // (in the bent coordinate: across the channel, then back to the world)
                const float sd = r() < 0.5f ? -1.0f : 1.0f;
                const glm::vec2 c = world_of(q + nrm * (sd * hw * r.in(0.85f, 1.0f)));
                const glm::vec2 out = glm::normalize(world_of(q + nrm * (sd * (hw + 4.0f))) - world_of(q + nrm * (sd * hw)));
                const int n = r() < 0.35f ? 2 : 1;
                for (int k = 0; k < n; ++k)
                    add_toward_bank(r() < 0.5f ? outcrop : pile, c + glm::vec2(r.in(-2.5f, 2.5f), r.in(-2.5f, 2.5f)) * float(k), out, 9.0f, env.water, r.in(0.3f, 1.0f), r.in(1.8f, 3.0f), r.in(-3.14f, 3.14f));
            }
            s += len;
        }
    }
}

// BOULDERS ALONG THE RIVER: small, medium and large water-worn stones (kit pieces boulder_s*,
// _m*, _l*) on both banks, by formula - the same on every PC. Every 7 m of the river's course
// and on each side:
//   * a cluster, or nothing: a slow noise along the river (a few hundred metres per swell)
//     decides how stony that stretch is (0.15 .. 0.8 chance), so there are stony reaches and
//     clean ones, not an even sprinkle;
//   * a cluster is one stone plus up to three smaller ones round it within 2.5 m;
//   * its size by chance: 12 % large, 33 % medium, the rest small - fewer large ones where the
//     channel is narrow; each stone 0.8 .. 1.25 x its piece, turned any way, a quarter of it in
//     the ground;
//   * where: across the bank from the water's edge (85 % of the half-width) to 5 m up the bank
//     - the large ones keep to the edge (their feet may stand in the water), the small ones
//     scatter further up;
//   * not on home's lake, not in the tidal mouth, not near a bridge, not on a road or a building
//     (try_add's checks).
void place_river_boulders(const Env& env) {
    std::vector<int> S, M, L;
    for (int k = 1; k <= 4; ++k) {
        int i;
        if ((i = find(("boulder_s" + std::to_string(k)).c_str())) >= 0) S.push_back(i);
        if ((i = find(("boulder_m" + std::to_string(k)).c_str())) >= 0) M.push_back(i);
        if ((i = find(("boulder_l" + std::to_string(k)).c_str())) >= 0) L.push_back(i);
    }
    std::vector<int> Wn;
    for (const char* w : { "worn_whale1", "worn_whale2", "worn_shelf1", "worn_shelf2" }) if (const int i = find(w); i >= 0) Wn.push_back(i);
    log::infof("[rocks] river boulders: %zu small, %zu medium, %zu large pieces in the kit", S.size(), M.size(), L.size());
    if (S.empty() && M.empty() && L.empty()) return;
    auto pick = [&](Rng& r, float big_ok) -> int {
        const float u = r();
        const std::vector<int>* set = (u < 0.12f * big_ok && !L.empty()) ? &L : (u < 0.45f && !M.empty()) ? &M : (!S.empty() ? &S : (!M.empty() ? &M : &L));
        return (*set)[size_t(r() * float(set->size())) % set->size()];
    };
    const glm::vec2* rp = nullptr;
    const int rn = world_river_course(rp);
    auto world_of = [](glm::vec2 q) { glm::vec2 w = q; for (int k = 0; k < 6; ++k) w = q - world_river_wander(w); return w; };
    float s = 0.0f;
    int idx = 0;
    for (int i = 0; i + 1 < rn; ++i) {
        const glm::vec2 a = rp[i], b = rp[i + 1];
        const float len = glm::distance(a, b);
        if (len < 1e-3f) continue;
        const glm::vec2 qd = (b - a) / len, nrm(-qd.y, qd.x);
        for (float u = std::fmod(7.0f - std::fmod(s, 7.0f), 7.0f); u < len; u += 7.0f, ++idx) {
            const float along = s + u;
            if (along < 140.0f || along > 2050.0f) continue;                      // (not on home's lake; not in the tidal mouth)
            const glm::vec2 q = a + qd * u;
            const glm::vec2 w0 = world_of(q);
            if (glm::distance(w0, glm::vec2(43.4f, 297.4f)) < 40.0f) continue;     // (the stone bridge and its pool)
            {
                bool near_bridge = false; float dk;
                for (float ox = -25.0f; ox <= 25.0f && !near_bridge; ox += 5.0f)
                    for (float oz = -25.0f; oz <= 25.0f && !near_bridge; oz += 5.0f) if ((highway::deck(w0.x + ox, w0.y + oz, dk) || highway::ramp_at(w0.x + ox, w0.y + oz, 14.0f, dk))) near_bridge = true;
                if (near_bridge) continue;
            }
            const float hw = 7.0f + 9.0f * glm::smoothstep(1450.0f, 1900.0f, w0.x);  // (the channel's half-width, as place_water_rocks)
            // how stony this reach is: a slow swell along the river
            const float sw = 0.5f + 0.5f * std::sin(along * 0.011f + 1.3f) * std::cos(along * 0.0047f + 0.4f);
            const float chance = 0.15f + 0.65f * sw * sw;
            for (int side = 0; side < 2; ++side) {
                Rng r(hash_u(uint32_t(idx), 0xB0D1E5u, uint32_t(side) + 3u));
                if (r() > chance) continue;
                const float sd = side == 0 ? -1.0f : 1.0f;
                // the water's edge on this side: out from the river's line until the ground stands
                // above the water (the channel is wider than its nominal half-width in places)
                const glm::vec2 qa = q + qd * r.in(-3.0f, 3.0f);
                float edge = -1.0f;
                for (float e = 0.5f * hw; e < 70.0f; e += 0.5f) {
                    const glm::vec2 wq = world_of(qa + nrm * (sd * e));
                    if (env.ground(wq.x, wq.y) > (env.level ? env.level(wq.x, wq.y) : env.water) + 0.12f) { edge = e; break; }
                }
                if (edge < 0.0f) continue;
                // the size: fewer large where the channel is narrow (its real width: the edge found)
                int piece = pick(r, glm::smoothstep(5.0f, 11.0f, edge));
                bool large = std::find(L.begin(), L.end(), piece) != L.end();
                // (now and then a worn whaleback or bank shelf instead of a large boulder: the river's own
                //  smooth, banded rock - the worn kit, make_formations.py --set worn)
                if (large && !Wn.empty() && r() < 0.45f) piece = Wn[size_t(r() * float(Wn.size())) % Wn.size()];
                const Piece& P = g_kit[size_t(piece)];
                const bool small = std::find(S.begin(), S.end(), piece) != S.end();
                // across the bank from there: the large at the edge (feet in the water), the small further up
                const float up = large ? r.in(-0.6f, 1.2f) : (small ? r.in(0.4f, 5.0f) : r.in(0.0f, 3.0f));
                const glm::vec2 c = world_of(qa + nrm * (sd * (edge + up)));
                const bool worn = std::find(Wn.begin(), Wn.end(), piece) != Wn.end();
                float sc = worn ? r.in(0.45f, 0.75f) : r.in(0.8f, 1.25f);      // (a whaleback is 8 m long at 1)
                // (2026-12-14: a bank shelf no smaller than thick slabs allow - engine/slab_beds.h)
                if (g_kit[size_t(piece)].name.rfind("worn_shelf", 0) == 0) sc = std::max(sc, slabrock::shelf_min_scale());
                const float wade = large ? 1.2f : (small ? 0.0f : 0.4f);        // (how far below the water the footprint may reach: try_add)
                if (!try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 9, 0.25f * P.bmax.y, true, wade)) {
                    if (std::getenv("VIBE_LOG_ROCKS")) log::infof("[rocks] boulder refused at (%.1f, %.1f): ground %.2f, water %.2f, wade %.1f, blocked %d", double(c.x), double(c.y), double(env.ground(c.x, c.y)), double(env.level ? env.level(c.x, c.y) : env.water), double(wade), env.blocked ? int(env.blocked(c.x, c.y, radius_of(P, sc))) : -1);
                    continue;
                }
                // the smaller ones round it
                const int kids = int(r() * 3.999f);
                for (int k = 0; k < kids; ++k) {
                    const int pk = S.empty() ? piece : S[size_t(r() * float(S.size())) % S.size()];
                    const float ang = r.in(-3.14f, 3.14f), dist = r.in(0.9f, 2.5f) * (large ? 1.6f : 1.0f);
                    const glm::vec2 ck = c + glm::vec2(std::cos(ang), std::sin(ang)) * dist;
                    try_add(env, pk, ck, r.in(-3.14f, 3.14f), r.in(0.7f, 1.2f), 9, 0.25f * g_kit[size_t(pk)].bmax.y, true, 0.2f);
                }
            }
        }
        s += len;
    }
}

// BIG ROCKS IN THE RIVER (2026-11-27, the owner: "put some big rocks in the bigger river that stick
// out of the water at some places", then "properly big", then "many many more"): the river kit's
// stones (make_formations.py --set river: river_tall1..3 upright, river_round1/2, river_block1,
// river_slab1; without that kit the rock kit's boulder_l*) along the channel's world centre line
// (river_channel.h world_river_centre) from the castle to the mouth, by formula - the same on every PC:
//   * a station every 6 m of the course; how stony it is: riffles over pools (the channel's P), the
//     bends, within ~45 m of a rapid, and a slow swell along the course (stony reaches and clean ones);
//     pools get a third;
//   * at a station a BOULDER GARDEN (5 - 12 stones in an oval 5 - 11 m round a point, longer along the
//     flow; chance 0.16 x how stony) or else a single or a pair (0.39 x): clustered, not sprinkled;
//   * each 1.5 - 7 m across (a garden's first 3.5 - 7); half the big ones standing well out the tall
//     upright shapes; standing WELL out (0.6 - 2.5 m), JUST AWASH (top -0.15 .. +0.2 m) or, out over
//     the channel's edge or in shallows, HALF ON THE BANK / bar; always a tenth of it under the bed (a
//     small stone in deep water sits on the bed, under);
//   * SPACING (a player was wedged in a 1.2 m slot between two): two big stones either touch as one
//     mass (centres under 0.75 x the two radii) or leave 2 m at least between them;
//   * not within 40 m of a bridge's deck or 60 m of the stone bridge's pool, not on a road (try_add);
//   * why 8: obstacles for the current and walls / round stones in the solver's bed (river_pier_add),
//     collide as every formation, drawn by the formations' LODs.
// VIBE_NO_RIVER_BIG_ROCKS=1: none. Log `[rocks] big river rocks: N rocks ..., G gardens ...`.
void place_river_big_rocks(const Env& env) {
    std::vector<int> T, R;
    for (int k = 1; k <= 3; ++k) { const int i = find(("river_tall" + std::to_string(k)).c_str()); if (i >= 0) T.push_back(i); }
    for (const char* nm : { "river_round1", "river_round2", "river_block1", "river_slab1" }) { const int i = find(nm); if (i >= 0) R.push_back(i); }
    if (R.empty()) for (int k = 1; k <= 4; ++k) { const int i = find(("boulder_l" + std::to_string(k)).c_str()); if (i >= 0) R.push_back(i); }
    if (R.empty()) R = T;
    if (T.empty()) T = R;
    if (R.empty()) return;
    // (a narrow slot between two big stones: neither one mass nor 2 m apart)
    auto spacing_ok = [&](glm::vec2 c, float rad) {
        for (const Inst& o : g_inst) {
            if (o.why != 8 && o.why != 9) continue;
            const float ro = radius_of(g_kit[size_t(o.piece)], o.scale);
            if (ro < 0.6f) continue;
            const float d = glm::distance(c, glm::vec2(o.pos.x, o.pos.z));
            if (d > rad + ro + 2.0f || d < 0.75f * (rad + ro)) continue;
            return false;
        }
        return true;
    };
    int rocks = 0, gardens = 0, out_n = 0, awash_n = 0, bank_n = 0;
    // mode 0 well out, 1 awash, 2 half on the bank
    auto add_rock = [&](Rng& r, glm::vec2 c, float D, int mode) -> bool {
        const float wl = env.level ? env.level(c.x, c.y) : env.water;
        const float bed = env.ground(c.x, c.y);
        const float depth = wl - bed;
        if (depth < 0.15f) mode = 2;
        if (mode == 2 && depth > 1.2f) mode = 1;
        if (bed > wl + 1.5f) return false;                                              // (up on the bank: not the river's)
        const bool tall = mode == 0 && D > 2.5f && r() < 0.5f;
        const std::vector<int>& set = tall ? T : R;
        const int piece = set[size_t(r() * float(set.size())) % set.size()];
        const Piece& P = g_kit[size_t(piece)];
        float sc = D / std::max(2.0f * radius_of(P, 1.0f), 0.05f);
        if (tall) sc = std::clamp((std::max(depth, 0.0f) + r.in(0.8f, 2.5f)) / 0.85f, 3.0f, 7.0f) / std::max(P.bmax.y, 0.5f);
        float H = sc * P.bmax.y;
        const float top = mode == 0 ? wl + r.in(0.6f, 2.5f) : mode == 1 ? wl + r.in(-0.15f, 0.2f) : std::max(bed, wl) + 0.6f * H;
        if (mode == 0 && top - H > bed - 0.1f * H) {                                     // (too small to stand that far out here: larger, up to 7 m)
            const float need = (top - bed) / (0.9f * std::max(P.bmax.y, 0.05f));
            if (need * 2.0f * radius_of(P, 1.0f) <= 7.0f) { sc = std::max(sc, need); H = sc * P.bmax.y; }
        }
        float py = top - H;
        if (py > bed - 0.1f * H) py = bed - 0.15f * H;                                   // (it sits on the bed - under the water)
        const float rad = radius_of(P, sc);
        if (!spacing_ok(c, rad)) return false;
        if (!try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 8, 0.15f * P.bmax.y, true, 1000.0f)) return false;
        Inst& in = g_inst.back();
        in.tilt = tall ? r.in(-0.12f, 0.12f) : r.in(-0.25f, 0.25f);
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int kk = 0; kk < 8; ++kk) {
            const glm::vec3 l((kk & 1) ? P.bmax.x : P.bmin.x, (kk & 2) ? P.bmax.y : P.bmin.y, (kk & 4) ? P.bmax.z : P.bmin.z);
            const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        const float dy = py - in.pos.y;
        in.pos.y += dy; in.lo.y += dy; in.hi.y += dy;
        ++rocks;
        if (in.hi.y > wl + 0.5f) ++out_n; else if (in.hi.y > wl - 0.2f) ++awash_n;
        if (mode == 2) ++bank_n;
        return true;
    };
    std::string at;
    int idx = 0;
    for (float s = 160.0f; s < 2300.0f; s += 6.0f, ++idx) {
        glm::vec2 dir;
        const glm::vec2 c0 = world_river_centre(s, &dir);
        if (glm::distance(c0, glm::vec2(43.4f, 297.4f)) < 60.0f) continue;               // (the stone bridge and its pool)
        RiverChannel ch;
        if (!world_river_channel(c0.x, c0.y, ch) || ch.pool > 0.05f) continue;
        Rng r(hash_u(uint32_t(idx), 0xB16B0Cu, 37u));
        float rk = 0.0f;
        for (const float rp : { 700.0f, 1250.0f, 1800.0f }) rk = std::max(rk, 1.0f - glm::smoothstep(10.0f, 45.0f, std::abs(s - rp)));
        const float swell = 0.5f + 0.5f * std::sin(s * 0.013f + 0.7f) * std::cos(s * 0.0051f + 2.1f);
        const float riffle = 1.0f - glm::clamp(ch.P, 0.0f, 1.0f);
        float dens = (0.25f + 0.75f * riffle) * (0.35f + 0.65f * swell) + 0.6f * rk + 0.3f * std::min(std::abs(ch.b), 1.0f);
        dens = std::min(dens, 1.4f) * (ch.P > 0.7f ? 0.33f : 1.0f);
        const float u = r();
        const bool garden = u < 0.16f * dens, few = !garden && u < 0.55f * dens;
        if (!garden && !few) continue;
        {
            bool near_bridge = false;
            for (float ox = -40.0f; ox <= 40.0f && !near_bridge; ox += 8.0f)
                for (float oz = -40.0f; oz <= 40.0f && !near_bridge; oz += 8.0f) { float dk; if ((highway::deck(c0.x + ox, c0.y + oz, dk) || highway::ramp_at(c0.x + ox, c0.y + oz, 14.0f, dk))) near_bridge = true; }
            if (near_bridge) continue;
        }
        const glm::vec2 nrm(-dir.y, dir.x);
        const float W = std::clamp(ch.W, 4.0f, 20.0f);
        if (garden) {
            const glm::vec2 gc = c0 + nrm * (r.in(-0.75f, 0.75f) * W) + dir * r.in(-3.0f, 3.0f);
            const float Rg = r.in(5.0f, 11.0f);
            const int n = 5 + int(r() * 7.99f);
            int got = 0;
            for (int k = 0; k < n; ++k)
                for (int tries = 0; tries < 5; ++tries) {
                    const float a = r.in(-3.14159f, 3.14159f), rr = std::sqrt(r()) * Rg;
                    const glm::vec2 c = (k == 0 && tries == 0) ? gc : gc + dir * (std::cos(a) * rr * 1.3f) + nrm * (std::sin(a) * rr * 0.8f);
                    const float D = k == 0 ? r.in(3.5f, 7.0f) : (r() < 0.5f ? r.in(1.5f, 3.0f) : r.in(2.5f, 5.0f));
                    const float lat = std::abs(glm::dot(c - c0, nrm));
                    const float um = r();
                    const int mode = lat > 0.95f * W ? 2 : (um < 0.55f ? 0 : (um < 0.85f ? 1 : 2));
                    if (add_rock(r, c, D, mode)) { ++got; break; }
                }
            if (got > 0) {
                ++gardens;
                if (gardens <= 16) { char b[48]; std::snprintf(b, sizeof(b), " (%.0f, %.0f) s %.0f x%d", double(gc.x), double(gc.y), double(s), got); at += b; }
            }
        } else {
            const int n = r() < 0.35f ? 2 : 1;
            const glm::vec2 c1 = c0 + nrm * (r.in(-1.05f, 1.05f) * W) + dir * r.in(-3.0f, 3.0f);
            for (int k = 0; k < n; ++k) {
                const float a = r.in(-3.14159f, 3.14159f);
                const glm::vec2 c = k == 0 ? c1 : c1 + glm::vec2(std::cos(a), std::sin(a)) * r.in(3.5f, 7.0f);
                const float lat = std::abs(glm::dot(c - c0, nrm));
                const float um = r();
                add_rock(r, c, r.in(1.5f, 6.0f), lat > 0.95f * W ? 2 : (um < 0.6f ? 0 : (um < 0.85f ? 1 : 2)));
            }
        }
    }
    log::infof("[rocks] big river rocks: %d rocks (%d well out of the water, %d awash, %d half on the bank), %d gardens, the first at%s",
               rocks, out_n, awash_n, bank_n, gardens, at.c_str());
}

// THE RAPIDS' LEDGES (2026-11-27, the owner: "rapids still read flat"): a drop needs a reason - at
// each of the river's three rapids the bed steps down 0.31 m (terrain.cpp river_drop) and a line of
// ledge rocks lies across it at the brink: the kit's large / medium boulders on their flat side, 2 -
// 3.5 m across, every ~3 m from 0.85 of the half width on one side to the other, a third of the
// places left open (the water pours through the gaps in tongues); their tops from 0.1 m under the
// water above the brink to 0.25 m over it. Where the LEVEL drops (water_level.glsl wl_drop: the
// world point's metres down the polyline), not the channel's own station - the two differ by
// metres. why 8 (obstacles for the current and the solver; under the surface a round stone the
// water runs over). VIBE_NO_RAPID_LEDGES=1: none.
void place_rapid_ledges(const Env& env) {
    std::vector<int> L;
    for (const char* nm : { "boulder_l1", "boulder_l3", "boulder_m1", "boulder_m4", "boulder_m3" }) { const int i = find(nm); if (i >= 0) L.push_back(i); }
    if (L.empty()) return;
    const glm::vec2* rp = nullptr;
    const int rn = world_river_course(rp);
    auto level_along = [&](glm::vec2 p) {
        float d2 = 1e12f, along = 0.0f, cum = 0.0f;
        for (int i = 0; i + 1 < rn; ++i) {
            const glm::vec2 a = rp[i], ab = rp[i + 1] - a;
            const float len = glm::length(ab);
            const float u = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
            const glm::vec2 dv = p - (a + ab * u);
            if (glm::dot(dv, dv) < d2) { d2 = glm::dot(dv, dv); along = cum + u * len; }
            cum += len;
        }
        return along;
    };
    int n = 0;
    for (const float s0 : { 700.0f, 1250.0f, 1800.0f }) {
        float best = 1e9f, sc_ = s0;
        for (float s = s0 - 40.0f; s <= s0 + 40.0f; s += 0.5f) {
            const float e = std::abs(level_along(world_river_centre(s)) - (s0 + 0.5f));
            if (e < best) { best = e; sc_ = s; }
        }
        glm::vec2 dir;
        const glm::vec2 c0 = world_river_centre(sc_, &dir);
        RiverChannel ch;
        const float W = world_river_channel(c0.x, c0.y, ch) ? std::clamp(ch.W, 4.0f, 18.0f) : 8.0f;
        const glm::vec2 nrm(-dir.y, dir.x);
        const glm::vec2 up = c0 - dir * 4.0f;
        const float lv_up = env.level ? env.level(up.x, up.y) : env.water;
        Rng r(hash_u(uint32_t(s0), 0x1ED6Eu, 7u));
        for (float t = -0.85f * W; t <= 0.85f * W; t += r.in(2.6f, 3.6f)) {
            if (r() < 0.33f) continue;                                                  // (a gap: a tongue pours through)
            const glm::vec2 c = c0 + nrm * t + dir * r.in(-0.8f, 0.8f);
            const int piece = L[size_t(r() * float(L.size())) % L.size()];
            const Piece& P = g_kit[size_t(piece)];
            const float bed = env.ground(c.x, c.y);
            const float top = lv_up + r.in(-0.10f, 0.25f);
            if (top - bed < 0.2f) continue;
            const float sc = r.in(2.0f, 3.5f) / std::max(2.0f * radius_of(P, 1.0f), 0.05f);
            const float H = sc * P.bmax.y;
            if (top - H > bed - 0.08f) continue;                                         // (too deep for it: it would float)
            if (!try_add(env, piece, c, yaw_of(dir) + r.in(-0.5f, 0.5f), sc, 8, 0.1f * P.bmax.y, true, 1000.0f)) continue;
            Inst& in = g_inst.back();
            const float dy = (top - H) - in.pos.y;
            in.pos.y += dy; in.lo.y += dy; in.hi.y += dy;
            ++n;
        }
    }
    log::infof("[rocks] rapid ledges: %d rocks across the river's three rapids", n);
}

// BOULDERS IN THE STREAM (the owner: "more boulders, small and medium, in the small river"): along
// the whole course (engine/water_course.h), by formula - the same on every PC. A station every
// 1.6 m of the course; at each a chance (higher in fast water: runs and sheets 0.55, pools 0.3,
// the boiling foot of a step 0.7) of one stone, now and then with a smaller one beside it:
//   * SIZE (across): 70 % small 0.3 - 0.8 m, 30 % medium 0.8 - 1.5 m (fewer medium where the
//     channel is narrow); the piece from the river boulders (boulder_s* / _m*) or the shore kit's
//     large cobbles (cobble_l*);
//   * WHERE across: anywhere in the channel (to 0.95 of its half width), most toward the banks;
//   * HOW HIGH: its top from 0.25 m UNDER the surface (a quarter of them: the water humps over
//     them - the stream's surface relief, water_course.glsl wc_relief) to half its size out of it;
//     always let 10 % into the bed;
//   * not on a fall's face (its lip and the chute right below are kept clear), not within 0.62 x
//     the two radii of another formation (try_add), not past the mouth (the river's level).
// why 8 (the rocks in the water): each is an obstacle for the current and the solver's bed
// (rock_formations_gpu.cpp -> water_fx.cpp river_pier_add with its top: a submerged one is a
// round stone the water runs over, not a wall). VIBE_NO_STREAM_BOULDERS=1: none.
void place_stream_boulders(const Env& env) {
    const wc::Course& st = wc::stream(env.water);
    if (!st.ok || st.pts.size() < 3) return;
    std::vector<int> S, M;
    for (int k = 1; k <= 4; ++k) {
        int i;
        if ((i = find(("boulder_s" + std::to_string(k)).c_str())) >= 0) S.push_back(i);
        if ((i = find(("boulder_m" + std::to_string(k)).c_str())) >= 0) M.push_back(i);
    }
    if (g_shore_base >= 0)
        for (int i = g_shore_base; i < int(g_kit.size()); ++i)
            if (g_kit[size_t(i)].name.rfind("cobble_l", 0) == 0) { S.push_back(i); M.push_back(i); }
    if (S.empty() && M.empty()) return;
    if (S.empty()) S = M;
    if (M.empty()) M = S;
    int placed = 0, under = 0, tried = 0;
    float s_along = 0.0f;
    const size_t n = st.pts.size();
    for (size_t k = 0; k + 2 < n; ++k) {           // (the last segment runs into the river)
        if (!wc::joined(st, int(k)) || !wc::joined(st, int(k) + 1)) continue;      // (... each course's)
        const glm::vec4 A = st.pts[k], B = st.pts[k + 1];
        const float L = glm::distance(glm::vec2(A), glm::vec2(B));
        if (L < 0.5f) continue;
        for (float u = std::fmod(1.6f - std::fmod(s_along, 1.6f), 1.6f); u < L; u += 1.6f) {
            const glm::vec2 c0 = glm::mix(glm::vec2(A), glm::vec2(B), u / L);
            Rng r(hash_u(uint32_t((s_along + u) * 4.0f), 0x5B01D3u, 21u));
            const wc::At W = wc::at(st, c0);
            if (!W.on) continue;
            if (W.surf < (env.level ? env.level(c0.x, c0.y) : env.water) + 0.3f) continue;                                    // (the mouth)
            if (W.drop > 0.05f && u > L - std::min(0.5f * W.drop, 2.0f) - 1.8f) continue; // (a fall's lip and face)
            const float sp = wc::flow_speed(W);
            const float chance = (W.big ? 0.25f : 1.0f) * (W.foot > 0.2f ? 0.7f : glm::mix(0.3f, 0.55f, glm::smoothstep(0.8f, 1.6f, sp)));      // (a river is deep: a stone every ten metres, more in its rapids)
            if (r() > chance) continue;
            const int stones = r() < 0.3f ? 2 : 1;
            for (int j = 0; j < stones; ++j) {
                ++tried;
                const bool medium = j == 0 && r() < 0.30f * glm::smoothstep(1.2f, 2.5f, W.half_w);
                const std::vector<int>& set = medium ? M : S;
                const int piece = set[size_t(r() * float(set.size())) % set.size()];
                const Piece& P = g_kit[size_t(piece)];
                // across: toward the banks more often (|x|^0.6), never quite at the bank's foot
                const float ax = r.in(-1.0f, 1.0f);
                const float lat = (ax < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(ax), 0.6f) * 0.95f * W.half_w;
                const glm::vec2 c = c0 + glm::vec2(-W.dir.y, W.dir.x) * lat + W.dir * (j > 0 ? r.in(-1.2f, 1.2f) : 0.0f) +
                                    glm::vec2(-W.dir.y, W.dir.x) * (j > 0 ? r.in(-0.9f, 0.9f) : 0.0f);
                const wc::At Wc = wc::at(st, c);
                if (!Wc.on || Wc.dist > Wc.half_w) continue;
                const float bed = env.ground(c.x, c.y);
                const float depth = Wc.surf - bed;
                if (depth < 0.08f) continue;                                            // (dry here)
                // its size: a quarter of them lie under the surface (the water humps over them); the rest
                // stand out of it - in a deep pool a small stone could not, so it is made as large as it
                // must be (up to the medium's 1.5 m; deeper than that it lies under too)
                const float aspect = std::max(P.bmax.y, 0.05f) / std::max(2.0f * radius_of(P, 1.0f), 0.05f);   // (height / across)
                bool sub = r() < 0.25f;
                float D = medium ? r.in(0.8f, 1.5f) : r.in(0.3f, 0.8f) * (j > 0 ? 0.7f : 1.0f);
                const float out = r.in(0.05f, 0.35f);
                if (!sub) {
                    const float need = (depth + out + 0.12f) / 0.9f / aspect;          // (the across that stands `out` over the water, a tenth buried)
                    if (need > 1.5f) sub = true; else D = std::max(D, need);
                }
                const float sc = D / std::max(2.0f * radius_of(P, 1.0f), 0.05f);
                const float H = sc * P.bmax.y;                                          // (its height over its ground line)
                const float top = Wc.surf + (sub ? -r.in(0.05f, 0.25f) : out);
                // pos.y = low - sink * sc - 0.10 (try_add), top = pos.y + H: the sink that puts the top
                // there, at least 10 % of the piece in the bed
                const float sink = std::max((bed - 0.10f - (top - H)) / sc, 0.10f * P.bmax.y);
                if (try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 8, sink, true, 1000.0f)) {
                    // (try_add stands it on the LOWEST ground under its footprint - in the channel that
                    //  lies well under the bed at its middle, and nearly every stone ended under the
                    //  water: lifted to the top wanted, as long as a tenth of it stays in the ground)
                    Inst& in = g_inst.back();
                    // (the limit is the bed under its middle, 15 % of it below: at its edge, over the channel's
                    //  curve, it may stand a little clear of the lowest ground - under the water)
                    const float dz = std::min(top - in.hi.y, bed - 0.15f * H - in.pos.y);
                    if (dz > 0.0f) { in.pos.y += dz; in.lo.y += dz; in.hi.y += dz; }
                    ++placed;
                    if (g_inst.back().hi.y < Wc.surf) ++under;
                }
            }
        }
        s_along += L;
    }
    // STONES IN THE EDGE OF A FALL (2026-12-31): the ledge a brook goes over was bare from bank to bank. Two to four blocks stand in
    // it, their tops clear of the water, and the sheet parts below them (water_spray.cpp water_fall_curtains).
    int edge = 0;
    std::vector<int> T;
    for (const char* nm : { "boulder_l1", "boulder_l2", "boulder_l3", "boulder_l4" }) if (const int i = find(nm); i >= 0) T.push_back(i);
    for (size_t k = 0; k + 1 < n; ++k) {
        const glm::vec4 A = st.pts[k], B = st.pts[k + 1];
        const float drop = A.z - B.z, L = glm::distance(glm::vec2(A), glm::vec2(B)), hw = std::abs(B.w);
        if (!wc::joined(st, int(k)) || B.w >= 0.0f || drop <= 1.2f || hw > 7.0f || hw < 1.2f || L < 2.0f) continue;
        const glm::vec2 d = (glm::vec2(B) - glm::vec2(A)) / L, side(-d.y, d.x);
        Rng r(hash_u(uint32_t(int(B.x * 4.0f) + 65536), uint32_t(int(B.y * 4.0f) + 65536), 0x11F5u));
        const bool r0 = r() < 0.5f;
        // ONE IN A BROOK'S FALL, in a wide one two: a boulder bedded in the ledge, its head over the water and its brow through the
        // sheet; and at the foot what fell off it before. (Whole boulders only: stacks and pillars stood in it like posts.)
        const std::function<bool(glm::vec2, float, float, int)> rock = [&](glm::vec2 c, float top, float across, int under_it) {
            const Piece& P = g_kit[size_t(T[size_t(r() * float(T.size())) % T.size()])];
            const float sc = across / std::max(2.0f * radius_of(P, 1.0f), 0.05f), H = sc * P.bmax.y;
            if (!try_add(env, int(&P - g_kit.data()), c, r.in(-3.14f, 3.14f), sc, 8, 0.0f, false)) return false;
            Inst& in = g_inst.back();
            const float dz = top - in.hi.y;
            in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
            if (!clear_of_roads(in)) { g_inst.pop_back(); --g_why[8]; return false; }
            ++edge;
            // (the ledge falls away under it: what it lies on, a wider one, a little further out and to a side - nothing hangs)
            if (top - H > env.ground(c.x, c.y) - 0.05f && under_it > 0) rock(c + d * r.in(0.10f, 0.35f) + side * (r.in(-0.22f, 0.22f) * across), top - 0.62f * H, across * r.in(1.05f, 1.25f), under_it - 1);
            return true;
        };
        for (int i = 0; i < (hw > 3.4f ? 2 : 1) && !T.empty(); ++i) {
            const float lat = (i == 0 ? r.in(0.15f, 0.45f) : -r.in(0.60f, 0.95f)) * (r0 ? 1.0f : -1.0f) * hw, up = r.in(0.10f, 0.40f);
            const float big = std::min(r.in(0.75f, 1.0f) * drop, 0.7f * hw);
            float al = 0.0f, fl = 0.0f; wc::lip_at(st, int(k), lat, al, fl);
            rock(glm::vec2(A) + d * (al + 0.35f) + side * lat, A.z + up, std::max(big, 1.2f), 2);
            if (r() < 0.75f) rock(glm::vec2(A) + d * (al + fl + r.in(0.5f, 1.3f)) + side * (lat + r.in(-0.35f, 0.35f) * hw), B.z + r.in(0.15f, 0.55f), r.in(1.0f, 1.0f + 0.4f * drop), 1);
        }
        const int many = std::clamp(int(hw * 0.7f + r() * 1.4f), 1, 4);
        for (int i = 0; i < many; ++i) {
            // (one to each stretch of it, nearer its ends than its middle or not, never in the middle of the water)
            const float lat = ((float(i) + r.in(0.15f, 0.85f)) / float(many) * 2.0f - 1.0f) * 0.95f * hw;
            float al = 0.0f, fl = 0.0f; wc::lip_at(st, int(k), lat, al, fl);
            // (where the ledge under it is highest in the last metre and a half: right at the edge the ground's one-metre cells fall away already)
            glm::vec2 c(0.0f); float bed = -1e9f;
            for (float back = 0.1f; back < 1.55f; back += 0.2f) {
                const glm::vec2 q = glm::vec2(A) + d * (al - back) + side * lat;
                if (const float g = env.ground(q.x, q.y); g > bed + 0.06f) { bed = g; c = q; }
            }
            const std::vector<int>& set = r() < 0.6f ? M : S;
            const int piece = set[size_t(r() * float(set.size())) % set.size()];
            const Piece& P = g_kit[size_t(piece)];
            // (as large as it takes to stand on the ledge and reach out of the water, up to two metres across)
            const float top = A.z - wc::lip_sag(st, int(k), lat) + r.in(0.12f, 0.45f);
            const float across = std::max(2.0f * radius_of(P, 1.0f), 0.05f), sc = std::max(r.in(0.75f, 1.0f + 0.10f * std::min(hw, 5.0f)) / across, (top - bed + 0.12f) / std::max(P.bmax.y, 0.05f)), H = sc * P.bmax.y;
            if (sc * across > 2.6f || !try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 8, 0.0f, true, 1000.0f)) continue;      // (too low to stand on the ledge and reach out of the water)
            Inst& in = g_inst.back();
            const float dz = top - in.hi.y;
            in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
            ++edge;
        }
    }
    log::infof("[rocks] stream boulders: %d placed of %d tried (%d under the surface), %zu small / %zu medium pieces; %d in the edges of falls", placed, tried, under, S.size(), M.size(), edge);
}

// THE STATION RIVER'S STONES AND WOOD (2026-12-24, second round; `river` courses of home.streams): blocks fallen out of the bedrock
// lie along the face and in the boil of each of its falls, boulders along the foot of its banks, and what the floods brought
// down is stranded on its gravel islands and the insides of its bends. VIBE_NO_STREAM_BOULDERS=1: none of the stones.
void place_river_falls(const Env& env) {
    const wc::Course& st = wc::stream(env.water);
    std::vector<int> B, D;
    for (const char* kind : { "boulder_m", "boulder_l" })
        for (int k = 1; k <= 4; ++k)
            if (const int i = find((kind + std::to_string(k)).c_str()); i >= 0) B.push_back(i);
    for (const char* n : { "drift_log", "drift_limb", "drift_log", "drift_stick1", "drift_stick2" })
        if (const int i = find(n); i >= 0) D.push_back(i);
    std::vector<int> L4;
    for (const char* nm : { "boulder_l1", "boulder_l2", "boulder_l3", "boulder_l4" }) if (const int i = find(nm); i >= 0) L4.push_back(i);
    std::vector<int> F4 = L4;
    for (const char* nm : { "buttress", "outcrop", "pile", "stack", "pillars" }) if (const int i = find(nm); i >= 0) F4.push_back(i);
    for (const int p : F4) log::infof("[rocks] a fall's rock: %s, %.1f m across, %.1f m high", g_kit[size_t(p)].name.c_str(), double(2.0f * radius_of(g_kit[size_t(p)], 1.0f)), double(g_kit[size_t(p)].bmax.y));
    int stones = 0, wood = 0, trunks = 0, crag = 0;
    for (const wc::Run& R : st.runs) {
        if (!R.big()) continue;
        for (int k = R.first; k < R.last; ++k) {
            const glm::vec4 P0 = st.pts[size_t(k)], P1 = st.pts[size_t(k) + 1];
            const glm::vec2 a(P0), ab = glm::vec2(P1) - a;
            const float L = glm::length(ab), hw = std::abs(P1.w), drop = P0.z - P1.z;
            if (L < 1.0f || P1.z < env.water + 0.5f) continue;
            const glm::vec2 d = ab / L, n(-d.y, d.x);
            Rng r(hash_u(uint32_t(k - R.first), uint32_t(R.last - R.first), 0x57A7u));
            auto put = [&](glm::vec2 c, float across, float out_of_water) {
                if (B.empty()) return;
                const int piece = B[size_t(r() * float(B.size())) % B.size()];
                const Piece& P = g_kit[size_t(piece)];
                const float sc = across / std::max(2.0f * radius_of(P, 1.0f), 0.05f), H = sc * P.bmax.y;
                const wc::At A = wc::at(st, c);
                if (!A.on) return;
                const float bed = env.ground(c.x, c.y);
                if (!try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 8, 0.12f * P.bmax.y, true, 1000.0f)) return;
                Inst& in = g_inst.back();
                // (its top where it is wanted, as long as a seventh of it stays in the ground under its middle)
                const float want = std::max(A.surf, bed) + out_of_water * H, dz = std::clamp(want - in.hi.y, -0.45f * H, std::max(bed - 0.15f * H - in.pos.y, 0.0f));
                in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
                ++stones;
            };
            // THE FALL'S ROCK ITSELF (the carved ground alone is a smooth stump with its picture drawn out down its sides): blocks
            // piled over each crag and up the walls on either hand, from the pool to the upper water. They overlap on purpose.
            auto block = [&](glm::vec2 c, float hi, float across) {
                if (L4.empty()) return;
                const int piece = L4[size_t(r() * float(L4.size())) % L4.size()];
                const float sc = across / std::max(2.0f * radius_of(g_kit[size_t(piece)], 1.0f), 0.05f);
                if (!try_add(env, piece, c, r.in(-3.14f, 3.14f), sc, 8, 0.0f, false)) return;
                Inst& in = g_inst.back();
                const float dz = hi - in.hi.y;
                in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
                if (!clear_of_roads(in)) { g_inst.pop_back(); --g_why[8]; return; }
                ++crag;
            };
            // ONE piece from lo to hi, `wide` across: of the kit's formations the one whose own shape comes nearest to it (round
            // blocks one on another looked like a cairn somebody had piled).
            // (where none is tall enough at that width, another stands under it, turned its own way: no crag hangs over a bare stump)
            std::function<void(glm::vec2, float, float, float, float)> fitted = [&](glm::vec2 c, float lo, float hi, float wide, float yaw) {
                const float H = hi - lo;
                int best = -1; float bs = 1e9f;
                for (const int p : F4) {
                    const Piece& P = g_kit[size_t(p)];
                    const float sc = H / std::max(P.bmax.y, 0.1f), miss = std::abs(std::log(std::max(2.0f * radius_of(P, sc), 0.05f) / wide)) + 0.35f * r();
                    if (miss < bs) { bs = miss; best = p; }
                }
                if (best < 0 || H < 0.5f) return;
                const Piece& P = g_kit[size_t(best)];
                const float sc = std::clamp(H / std::max(P.bmax.y, 0.1f), 0.9f * wide / (2.0f * radius_of(P, 1.0f)), 1.7f * wide / (2.0f * radius_of(P, 1.0f)));
                if (!try_add(env, best, c, yaw, sc, 8, 0.0f, false)) return;
                Inst& in = g_inst.back();
                const float dz = hi - in.hi.y;
                in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
                if (!clear_of_roads(in)) { g_inst.pop_back(); --g_why[8]; return; }
                ++crag;
                const float next = hi - 0.72f * sc * P.bmax.y;
                if (next > lo + 0.6f) fitted(c + glm::vec2(r.in(-0.08f, 0.08f), r.in(-0.08f, 0.08f)) * wide, lo, next, wide * r.in(1.02f, 1.18f), yaw + r.in(0.8f, 2.4f));
            };
            if (P1.w < 0.0f && drop > 0.9f) {
                wc::Crag C[4];
                const int nc = wc::river_crags(st, k, C);
                for (int i = 0; i < nc; ++i) {
                    const glm::vec2 cn(-C[i].d.y, C[i].d.x);
                    const float wide = std::clamp(2.2f * C[i].rx, 1.8f, 8.0f);
                    fitted(C[i].p + C[i].d * (0.10f * C[i].ra), P1.z - 0.4f, C[i].top + 0.06f * wide, wide, yaw_of(C[i].d) + r.in(-0.35f, 0.35f));
                    block(C[i].p - C[i].d * (0.45f * C[i].ra), C[i].top + r.in(0.02f, 0.10f) * wide, wide * r.in(0.75f, 1.0f));
                    // (what has come off it, at one side of its foot)
                    block(C[i].p + C[i].d * (0.95f * C[i].ra) + cn * (C[i].rx * r.in(-0.9f, 0.9f)), P1.z + r.in(0.25f, 0.7f), wide * r.in(0.35f, 0.55f));
                }
                for (const float side : { -1.0f, 1.0f }) {
                    float al = 0.0f, fl = 0.0f; wc::lip_at(st, k, side * hw, al, fl);
                    const float wide = std::clamp(1.15f * drop, 2.4f, 6.5f);
                    // (the ledge the river falls over runs on into the bank on either hand: rock along its line, not a cut face of earth)
                    for (int row = 0; row <= 5; ++row) {
                        // (the steepest place along the flow out here: the step in the ground wanders as the lip does, and further)
                        const glm::vec2 q0 = a + n * (side * (hw + 1.0f + float(row) * 0.62f * wide));
                        float at_s = -1.0f, best = 0.0f;
                        for (float on = 0.0f; on <= L + 4.0f; on += 0.8f) {
                            const glm::vec2 u = q0 + d * (on - 1.2f), v = q0 + d * (on + 1.2f);
                            if (const float g = env.ground(u.x, u.y) - env.ground(v.x, v.y); g > best) { best = g; at_s = on; }
                        }
                        if (best < 1.5f) continue;      // (a bank, no wall)
                        const glm::vec2 c = q0 + d * (at_s + 0.3f);
                        const float hi = env.ground(c.x - 2.6f * d.x, c.y - 2.6f * d.y) + r.in(0.0f, 0.4f), lo = env.ground(c.x + 2.6f * d.x, c.y + 2.6f * d.y) - 0.4f;
                        if (hi - lo > 1.0f) fitted(c, lo, hi, wide * r.in(0.95f, 1.25f), yaw_of(d) + r.in(-0.35f, 0.35f));
                    }
                    for (float on = al - 0.35f * wide; on < al + fl + 0.6f * wide; on += r.in(0.60f, 0.80f) * wide) {
                        const glm::vec2 q = a + d * on;
                        const wc::At E = wc::at(st, q + n * (side * hw));
                        if (!E.on) continue;
                        const float down = std::clamp((on - al - fl) / (0.6f * wide), 0.0f, 1.0f);      // (the wall steps down below the fall)
                        fitted(q + n * (side * (wc::wet_reach(E) + r.in(0.10f, 0.28f) * wide)), P1.z - 0.4f, glm::mix(P0.z + r.in(0.0f, 0.5f), P1.z + 0.5f * drop, down), wide * r.in(0.85f, 1.2f), yaw_of(-n * side) + r.in(-0.4f, 0.4f));
                    }
                }
            }
            const bool pools = R.pools.y > 0.0f && float(k - R.first) >= R.pools.x && float(k - R.first) < R.pools.y;      // (its sills are place_river_pools')
            if (P1.w < 0.0f && drop > 0.8f && !pools) {
                const int many = int((4.0f + 1.4f * std::min(drop, 6.0f)) * std::clamp(hw / 14.0f, 0.6f, 1.4f));
                for (int i = 0; i < many; ++i) {
                    const float lat = r.in(-1.05f, 1.05f) * hw;
                    float al = 0.0f, fl = 0.0f; wc::lip_at(st, k, lat, al, fl);
                    const float on = r() < 0.3f ? r.in(-2.0f, 0.5f) : fl + r.in(0.8f, 9.0f);      // (a few on the lip, most below the face)
                    put(a + d * (al + on) + n * lat, r.in(1.3f, 2.6f) + 1.6f * r() * std::min(drop / 5.0f, 1.0f), r.in(0.25f, 0.65f));
                }
            }
            for (const float side : { -1.0f, 1.0f }) {
                if (r() > 0.55f) continue;
                const glm::vec2 c0 = a + d * r.in(0.0f, L);
                const wc::At A = wc::at(st, c0 + n * side);
                if (!A.on) continue;
                put(c0 + n * (side * (wc::wet_reach(A) + r.in(-1.8f, 1.2f))), r.in(0.9f, 2.4f), r.in(0.35f, 0.7f));
            }
            // A TREE THE BANK LET GO: on the outside of a bend, where the river eats its bank, a whole trunk with its root wad lies
            // half under along the edge (the kit's log is 3.2 m: here 6 to 9), its roots upstream as the current turns them.
            if (const int trunk = find("drift_log"); trunk >= 0) {
                const float luck = r(), on = r.in(0.15f, 0.85f), size = r.in(1.9f, 2.8f), turn = r.in(-0.5f, 0.5f), in_water = r.in(1.2f, 3.0f);
                const wc::At M = wc::at(st, a + ab * on);
                if (M.on && std::abs(M.bend) > 0.30f && luck < 0.45f && P1.w > 0.0f && P0.w > 0.0f) {
                    const float side = M.bend > 0.0f ? -1.0f : 1.0f;
                    const wc::At E = wc::at(st, a + ab * on + n * side);
                    const glm::vec2 c = a + ab * on + n * (side * (wc::wet_reach(E) - 0.35f - in_water));
                    if (E.on && env.ground(c.x, c.y) < E.surf - 0.25f && try_add(env, trunk, c, std::atan2(d.x, d.y) + 1.5708f + turn, size, 10, 0.0f, true, 1000.0f)) {
                        Inst& in = g_inst.back();
                        const float dz = E.surf + 0.10f * size - 0.5f * (in.lo.y + in.hi.y);      // (it floats at half its height, held by its roots)
                        in.pos.y += dz; in.lo.y += dz; in.hi.y += dz;
                        ++trunks;
                    }
                }
            }
            // the wood: on an island's back, or some way up the inside of a bend
            for (int i = 0; i < 12 && !D.empty(); ++i) {
                const glm::vec2 c = a + d * r.in(0.0f, L) + n * (r.in(-1.0f, 1.0f) * (hw + 7.0f));
                const float turn = r.in(-0.7f, 0.7f), size = r.in(0.9f, 1.5f), luck = r();
                const int piece = D[size_t(r() * float(D.size())) % D.size()];
                const wc::At A = wc::at(st, c);
                if (!A.on) continue;
                const float e = A.dist - wc::wet_reach(A), in_bend = A.bend * (A.lat >= 0.0f ? 1.0f : -1.0f);
                const bool island = wc::river_island(st, c, 0.12f);
                if (!island && !(e > 0.0f && e < 5.0f && in_bend > 0.15f && luck < 0.7f)) continue;
                const float g = env.ground(c.x, c.y);
                if (g < A.surf + 0.08f || g > A.surf + 1.4f) continue;
                if (try_add(env, piece, c, std::atan2(d.x, d.y) + 1.5708f + turn, size, 10, 0.0f, true, 1000.0f)) {
                    Inst& in = g_inst.back();
                    const float dz = g - 0.03f - in.pos.y;      // (it lies on the gravel, not in it)
                    if (dz > 0.0f && dz < 0.5f) { in.pos.y += dz; in.lo.y += dz; in.hi.y += dz; }
                    ++wood;
                }
            }
        }
    }
    log::infof("[rocks] the level's rivers: %d blocks and boulders, %d pieces of driftwood, %d fallen trunks, %d blocks in the falls' own rock", stones, wood, trunks, crag);
}

// Sample the same dry/wet boundary as the gravel bars. Rank sites before
// fitting so two neighbouring cuts cannot claim the same stretch of bank.
enum class BankKind { river, stream, shore, big };      // (big: a `river` course of home.streams)
struct BankSite {
    glm::vec2 p, up;
    float water, wear, half;
    BankKind kind;
    uint32_t seed;
};

void bank_candidate(std::vector<BankSite>& sites, const Env& env, const wc::Course& streams,
                    glm::vec2 c, glm::vec2 up, float s, bool stream, uint32_t seed) {
    auto height = [&](float d) {
        glm::vec2 p = c + up*d;
        return env.ground(p.x,p.y)-s;
    };
    if (sea_cliffs::zone(c.x,c.y)>.05f) return;
    float rise = height(3.5f);
    if (rise < .78f || rise > 7.f) return;
    Rng rng(seed);
    float exposure = rng();
    BankKind kind;
    float wear;
    RiverChannel ch;
    if (stream) {
        auto a = wc::at(streams,c);
        if (!a.on || a.last-a.first < 3 || a.drop > .1f || a.slope > .14f) return;
        int k = std::clamp(int(a.seg),a.first,a.last-1);
        int l = std::max(k-1,a.first), r = std::min(k+1,a.last-1);
        auto pt = [&](int i) { return glm::vec2(streams.pts[size_t(i)]); };
        auto u = pt(l+1)-pt(l), v = pt(r+1)-pt(r);
        float span = std::max(2.f,.5f*glm::distance(pt(l),pt(r+1)));
        // (a river's own measure of its bend, water_course.cpp: it turns over hundreds of metres, to a brook's eye not at all)
        float bend = a.big ? 1.4f*a.bend : 12.f*std::atan2(u.x*v.y-u.y*v.x,glm::dot(u,v))/span;
        wear = cutbank::erosion(bend,a.lat,wc::flow_speed(a),rise,exposure);
        kind = a.big ? BankKind::big : BankKind::stream;
    } else if (world_river_channel(c.x,c.y,ch) && std::abs(ch.y) < ch.W+8.f) {
        if (ch.pool > .05f || std::abs(ch.y) < ch.W*.45f) return;
        wear = cutbank::erosion(ch.b,ch.y,ch.U*(1.f+.6f*std::abs(ch.b)),rise,exposure);
        kind = BankKind::river;
    } else {
        // A broad body of water against a bank with enough relief to fail.
        wear = cutbank::bluff(-std::max(height(-6.f),height(-14.f)),rise,exposure);
        kind = BankKind::shore;
    }
    if (wear < .13f || rng() > .34f+.55f*wear) return;
    float half = kind == BankKind::stream ? rng.in(3.2f,5.4f) : rng.in(4.5f,8.5f);
    sites.push_back({c,up,s,wear,half,kind,seed});
}

void place_banks(std::vector<BankSite>& sites, const Env& env) {
    std::stable_sort(sites.begin(),sites.end(),[](const auto& a, const auto& b){return a.wear>b.wear;});
    std::vector<BankSite> accepted;
    int counts[4]{};
    for (const auto& site : sites) {
        const int kind = int(site.kind);
        if (counts[kind] >= (site.kind == BankKind::big ? 56 : 24)) continue;
        bool overlap = false;
        for (const auto& old : accepted)
            if (glm::distance(old.p,site.p) < old.half+site.half+6.f) { overlap=true; break; }
        if (overlap) continue;
        const glm::vec2 front = -site.up, along(front.y,-front.x);
        // A newly exposed face can share the same hydraulic conditions
        // as a mature notch. Vary its age independently of site ranking.
        float maturity=.34f+.66f*float((site.seed>>8)&255u)/255.f;
        cutbank::Survey bank{site.half,site.wear*maturity,float(site.seed%10000u)*.01f,{},cutbank::order_of(int(g_kit.size()))};
        bool valid = true;
        for (int i=0; i<=16; ++i) {
            glm::vec2 p = site.p + along * (bank.half*(float(i)/8.f-1.f));
            float wl = site.water;
            if (site.kind == BankKind::stream || site.kind == BankKind::big) {
                const auto a = wc::at(wc::stream(env.water),p);
                if (!a.on || std::abs(a.surf-wl) > .65f || a.drop>.1f) {valid=false; break;}
                wl = a.surf;
            } else if (env.level) wl = env.level(p.x,p.y);
            auto ground = [&](float z) { glm::vec2 v = p+front*z; return env.ground(v.x,v.y); };
            float dry=-2.6f, wet=3.0f;
            if (ground(dry)<wl+.35f || ground(wet)>wl-.08f) {valid=false; break;}
            for (int j=0;j<7;++j) {
                float m=.5f*(dry+wet);
                if (ground(m)>wl) dry=m; else wet=m;
            }
            float edge = .5f*(dry+wet);
            float rise = ground(edge-3.1f)-wl, back=ground(edge-4.8f)-wl;
            // (a terrace behind it, not a hillside: on bare falling scree its turf was a green slab stuck to the slope)
            if (back-rise>1.5f) {valid=false; break;}
            if (rise<.6f || rise>6.f || back<.7f ||
                (i && std::abs(edge-bank.line[i-1].edge)>1.3f)) {valid=false; break;}
            if (i%2==0) {
                glm::vec2 centre=p+front*(edge-1.8f);
                // Reject the full bridge footprint even where the deck sits
                // high enough to pass the normal road clearance test.
                float d,y,along_road;
                int line=0;
                if ((env.blocked && env.blocked(centre.x,centre.y,3.8f)) ||
                    (highway::nearest(centre.x,centre.y,60.f,d,y,along_road,line) &&
                     (std::abs(d)-highway::kVerge)*highway::line_width(line)<4.f) ||
                    highway::deck(centre.x,centre.y,y) || highway::ramp_at(centre.x,centre.y,14.f,y)) {
                    valid=false; break;
                }
            }
            float crest = glm::clamp(.66f*rise+.19f*back+.17f+.3f*bank.wear,.85f,4.7f);
            float water = wl-site.water;
            bank.line[i]={edge,water,crest+water,back+water};
        }
        if (!valid) continue;
        Piece piece;
        piece.name = site.kind==BankKind::river ? "cut_river" : site.kind==BankKind::stream || site.kind==BankKind::big ? "cut_stream" : "cut_shore";
        game::LevelMesh nearest=cutbank::mesh(bank,0);
        piece.bmin=nearest.bmin;
        piece.bmax=nearest.bmax;
        Inst in;
        in.piece=int(g_kit.size());
        in.why=13;
        in.yaw=yaw_of(front);
        in.pos={site.p.x,site.water,site.p.y};
        in.wall_far=540.f;
        in.lo=glm::vec3(1e9f); in.hi=-in.lo;
        const glm::mat4 M=transform(in);
        for (const auto& v : nearest.verts) {
            glm::vec3 w=glm::vec3(M*glm::vec4(v.p,1.f));
            in.lo=glm::min(in.lo,w); in.hi=glm::max(in.hi,w);
        }
        g_kit.push_back(std::move(piece));
        if (!clear_of_roads(in)) {g_kit.pop_back(); continue;}
        g_kit.back().lod[0].set(std::move(nearest));
        for (int l=1;l<kLevels;++l) g_kit.back().lod[l].set(cutbank::mesh(bank,l));
        g_inst.push_back(in);
        accepted.push_back(site);
        ++counts[kind];
    }
    log::infof("[rocks] eroded banks: %d river, %d stream, %d shore, %d on the level's rivers from %zu sites",counts[0],counts[1],counts[2],counts[3],sites.size());
}

// Locate banks independently of the optional cobble kit. The coarse
// search brackets the waterline, then the survey resolves it per column.
void survey_banks(const Env& env, std::vector<BankSite>& banks) {
    const auto& stc = wc::stream(env.water);
    auto height = [&](glm::vec2 p){return env.ground(p.x,p.y);};
    for (int j=-1008;j<=1008;j+=6)
        for (int i=-1008;i<=1008;i+=6) {
            glm::vec2 c{float(i),float(j)};
            float h=height(c);
            if (h>env.water+3.f || h<env.water-4.f) continue;
            float wl=env.level?env.level(c.x,c.y):env.water;
            for (int axis=0;axis<2;++axis) {
                glm::vec2 next=c+(axis?glm::vec2(0,6):glm::vec2(6,0));
                if ((h<wl)==(height(next)<wl)) continue;
                glm::vec2 a=c,b=next;
                for (int k=0;k<4;++k) {
                    glm::vec2 m=.5f*(a+b);
                    if ((h<wl)==(height(m)<wl)) a=m; else b=m;
                }
                glm::vec2 p=.5f*(a+b);
                glm::vec2 x(1.5f,0),z(0,1.5f);
                glm::vec2 up(height(p+x)-height(p-x),height(p+z)-height(p-z));
                if (glm::length(up)<.5f) continue;
                bank_candidate(banks,env,stc,p,glm::normalize(up),wl,false,hash_u(uint32_t(i),uint32_t(j),uint32_t(axis)+0x357Du));
            }
        }
    for (int k=0; k+1<int(stc.pts.size()); ++k) {
        auto run=wc::run_of(stc,k);
        if (k<=run.first || k+1>=run.last) continue;
        glm::vec2 a(stc.pts[k]), b(stc.pts[k+1]);
        if (glm::distance(a,b)<.1f) continue;
        glm::vec2 across=glm::normalize(glm::vec2(a.y-b.y,b.x-a.x));
        for (float sign : {-1.f,1.f}) {
            glm::vec2 up=across*sign;
            glm::vec2 mid=.5f*(a+b);
            auto at=wc::at(stc,mid+up*.25f);
            if (!at.on) continue;
            glm::vec2 p=mid+up*(wc::wet_reach(at)-.35f);
            if (!at.big) { bank_candidate(banks,env,stc,p,up,at.surf,true,hash_u(uint32_t(k),sign>0?1u:0u,0xCE11u)); continue; }
            // (a river's segment is some 37 m long: a try every 7 m of it. Its number goes by its own course)
            const int n = std::max(1,int(glm::distance(a,b)/7.f));
            for (int i=0;i<n;++i) {
                const glm::vec2 c=a+(b-a)*((float(i)+.5f)/float(n));
                const auto w=wc::at(stc,c+up*.25f);
                if (!w.on || !w.big) continue;
                bank_candidate(banks,env,stc,c+up*(wc::wet_reach(w)-.35f),up,w.surf,true,hash_u(uint32_t((k-run.first)*16+i),uint32_t(run.last-run.first)*2u+(sign>0?1u:0u),0xCE12u));
            }
        }
    }
    // Continue down the main channel beyond the home height grid.
    for (float station=1460.f; station<2250.f; station+=4.f) {
        glm::vec2 dir;
        glm::vec2 p=world_river_centre(station,&dir);
        RiverChannel ch;
        if (p.x<1000.f || !world_river_channel(p.x,p.y,ch) || std::abs(ch.b)<.22f) continue;
        glm::vec2 up=glm::vec2(-dir.y,dir.x)*(ch.b>0.f?-1.f:1.f);
        glm::vec2 c=p+up*ch.W;
        float wl=env.level?env.level(c.x,c.y):env.water;
        bank_candidate(banks,env,stc,c,up,wl,false,hash_u(uint32_t(station),1u,0x357Du));
    }
}

// THE SHORE KIT along the banks (assets/shore/shore.rockf, a second kit: load_kit append; the
// reference game places its bank layer's stones and wood by its layer's placement groups - here
// one rule over every bank of the home tile, the same on every PC):
//   * the banks are found on a 1.5 m grid of the home tile: a dry cell (the ground over the water
//     there - the level, or the stream's surface) beside a wet one is a waterline cell;
//   * the current there: the stream's own speed (water_course.h flow_speed); the river's by its
//     bend (inside slow, outside fast, a straight reach between); a lake (no river within 35 m)
//     still water;
//   * COBBLES in clumps of 1 - 4 within 1.2 m, from 0.3 m into the water to 1.5 m up the bank:
//     a clump in up to 55 % of the cells where the water runs fast, 12 % where it is still,
//     fewer on steep banks; the sizes sorted - large ones (35 - 70 cm) by fast water at the
//     line, medium ones there and a little up, small ones everywhere and furthest up;
//   * DRIFTWOOD on slow banks and lake shores (1.2 % of the cells), 0.5 - 2.5 m up the bank and
//     over the water by 15 cm at least, along the bank: a log, a limb or sticks;
//   * SHINGLE SLABS at the edge of fast reaches (3 % of the cells where it runs over 1.2 m/s);
//   * not on roads, buildings, bridges (env.blocked, the highways' decks), not through a rock
//     formation or another shore piece, not under 0.3 m of water; let into the ground 2 cm under
//     its lowest point (the pieces carry their own roots).
// Reeds where the bank is slow: the river plants (river_plants.h) stand there already.
// VIBE_NO_SHORE_KIT=1: none (and the kit is not loaded). Its pieces have why 10.
void place_shore(const Env& env) {
    if (g_shore_base < 0 || std::getenv("VIBE_NO_SHORE_KIT")) return;
    std::vector<int> CS, CM, CL, SH;
    int log_p = -1, limb = -1, st1 = -1, st2 = -1;
    for (int i = g_shore_base; i < int(g_kit.size()); ++i) {
        const std::string& n = g_kit[size_t(i)].name;
        if (n.rfind("cobble_s", 0) == 0) CS.push_back(i);
        else if (n.rfind("cobble_m", 0) == 0) CM.push_back(i);
        else if (n.rfind("cobble_l", 0) == 0) CL.push_back(i);
        else if (n.rfind("shingle", 0) == 0) SH.push_back(i);
        else if (n == "drift_log") log_p = i;
        else if (n == "drift_limb") limb = i;
        else if (n == "drift_stick1") st1 = i;
        else if (n == "drift_stick2") st2 = i;
    }
    if (CS.empty() && CM.empty() && CL.empty()) return;
    // the river's middle every 7 m within the home tile, with its bend (river_plants.h's stations)
    struct Mid { glm::vec2 p; float bend; glm::vec2 dir; };
    std::vector<Mid> mids;
    {
        const glm::vec2* rp = nullptr;
        const int rn = world_river_course(rp);
        std::vector<glm::vec2> m;
        for (int i = 0; i + 1 < rn; ++i) {
            const float len = glm::distance(rp[i], rp[i + 1]);
            for (float u = 0.0f; u < len; u += 7.0f) { const glm::vec2 c = glm::mix(rp[i], rp[i + 1], u / std::max(len, 1e-3f)); m.push_back(c - world_river_wander(c)); }
        }
        for (size_t i = 2; i + 2 < m.size(); ++i) {
            if (std::abs(m[i].x) > 1060.0f || std::abs(m[i].y) > 1060.0f) continue;
            const glm::vec2 d0 = m[i] - m[i - 2], d1 = m[i + 2] - m[i];
            const float l0 = glm::length(d0), l1 = glm::length(d1);
            const float bend = (l0 > 1.0f && l1 > 1.0f) ? (d0.x * d1.y - d0.y * d1.x) / (l0 * l1) * 30.0f / (0.5f * (l0 + l1)) : 0.0f;
            mids.push_back({ m[i], bend, glm::normalize(m[i + 2] - m[i - 2] + glm::vec2(1e-5f, 0.0f)) });
        }
    }
    const wc::Course& stc = wc::stream(env.water);
    glm::vec4 sbox(1e9f, 1e9f, -1e9f, -1e9f);
    for (const glm::vec4& B : stc.box) { sbox.x = std::min(sbox.x, B.x); sbox.y = std::min(sbox.y, B.y); sbox.z = std::max(sbox.z, B.z); sbox.w = std::max(sbox.w, B.w); }
    // the ground and the water surface on the grid
    constexpr float kC = 1.5f, kHalf = 1015.0f;
    const int N = int(2.0f * kHalf / kC);
    std::vector<float> G(size_t(N) * N), S(size_t(N) * N);
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const float x = -kHalf + (float(i) + 0.5f) * kC, z = -kHalf + (float(j) + 0.5f) * kC;
            const float g = env.ground(x, z);
            G[size_t(j) * N + i] = g;
            float s = (env.level && g < env.water + 2.0f) ? env.level(x, z) : env.water;      // (the sea and the lower river stand under the datum: water_fx.cpp water_level_off)
            if (stc.ok && x > sbox.x && z > sbox.y && x < sbox.z && z < sbox.w && g > env.water - 0.5f) s = std::max(s, wc::stream_surface(glm::vec2(x, z), env.water));
            S[size_t(j) * N + i] = s;
        }
    // what stands already (the formations), on an 8 m grid
    std::vector<std::vector<int>> big(size_t(256) * 256);
    auto bcell = [](float v) { return std::clamp(int((v + 1024.0f) / 8.0f), 0, 255); };
    for (size_t k = 0; k < g_inst.size(); ++k) {
        const Inst& o = g_inst[k];
        for (int bz = bcell(o.lo.z - 1.0f); bz <= bcell(o.hi.z + 1.0f); ++bz)
            for (int bx = bcell(o.lo.x - 1.0f); bx <= bcell(o.hi.x + 1.0f); ++bx) big[size_t(bz) * 256 + bx].push_back(int(k));
    }
    // the shore pieces placed so far, on a 1 m grid (hashed)
    std::vector<std::vector<int>> own(size_t(1) << 16);
    auto okey = [](int x, int z) { return (uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u) & 0xFFFFu; };
    auto free_at = [&](glm::vec2 c, float r) {
        for (int k : big[size_t(bcell(c.y)) * 256 + bcell(c.x)]) {
            const Inst& o = g_inst[size_t(k)];
            if (c.x > o.lo.x - r && c.x < o.hi.x + r && c.y > o.lo.z - r && c.y < o.hi.z + r) return false;
        }
        const int cx = int(std::floor(c.x)), cz = int(std::floor(c.y)), reach = int(std::ceil(r + 1.7f));
        for (int dz = -reach; dz <= reach; ++dz)
            for (int dx = -reach; dx <= reach; ++dx)
                for (int k : own[okey(cx + dx, cz + dz)]) {
                    const Inst& o = g_inst[size_t(k)];
                    const float ro = radius_of(g_kit[size_t(o.piece)], o.scale);
                    if (glm::distance(glm::vec2(o.pos.x, o.pos.z), c) < 0.8f * (r + ro)) return false;
                }
        return true;
    };
    auto add = [&](int piece, glm::vec2 c, float yaw, float sc, float surf, bool dry) {
        if (piece < 0) return false;
        const Piece& P = g_kit[size_t(piece)];
        const float r = radius_of(P, sc);
        if (!free_at(c, r)) return false;
        if (env.blocked && env.blocked(c.x, c.y, r)) return false;
        float dk; if ((highway::deck(c.x, c.y, dk) || highway::ramp_at(c.x, c.y, 14.0f, dk))) return false;
        { float d, h, s; int ln = 0;
          if (highway::nearest(c.x, c.y, 30.0f, d, h, s, ln) && std::abs(d) < highway::kVerge * highway::line_width(ln) + 0.8f + r) return false; }
        const glm::vec2 ax(std::cos(yaw), -std::sin(yaw)), az(std::sin(yaw), std::cos(yaw));
        float low = 1e9f;
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                const glm::vec2 q = c + ax * (sc * glm::mix(P.bmin.x, P.bmax.x, float(i) * 0.5f)) + az * (sc * glm::mix(P.bmin.z, P.bmax.z, float(j) * 0.5f));
                low = std::min(low, env.ground(q.x, q.y));
            }
        if (low < surf - 0.3f) return false;                                  // (under 0.3 m of water: the bed's own stones)
        if (dry && low < surf + 0.15f) return false;
        Inst in;
        in.piece = piece; in.yaw = yaw; in.scale = sc; in.why = 10;
        in.pos = glm::vec3(c.x, low - 0.02f, c.y);
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 l((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z);
            const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        in.reach = 1.0f;
        if (!clear_of_roads(in)) return false;
        own[okey(int(std::floor(c.x)), int(std::floor(c.y)))].push_back(int(g_inst.size()));
        g_inst.push_back(in);
        ++g_why[10];
        return true;
    };
    auto pick = [](Rng& r, const std::vector<int>& v) { return v.empty() ? -1 : v[size_t(r() * float(v.size())) % v.size()]; };
    int cells = 0, n_cob = 0, n_wood = 0, n_sh = 0;
    for (int j = 1; j + 1 < N; ++j)
        for (int i = 1; i + 1 < N; ++i) {
            const size_t at = size_t(j) * N + i;
            if (G[at] < S[at]) continue;                                     // (a wet cell)
            const float s = S[at];
            if (G[at] > s + 0.6f) continue;
            bool edge = false;
            for (int k = 0; k < 4 && !edge; ++k) {
                const size_t nb = size_t(j + (k == 2) - (k == 3)) * N + size_t(i + (k == 0) - (k == 1));
                edge = G[nb] < S[nb];
            }
            if (!edge) continue;
            ++cells;
            const glm::vec2 c(-kHalf + (float(i) + 0.5f) * kC, -kHalf + (float(j) + 0.5f) * kC);
            Rng r(hash_u(uint32_t(i), uint32_t(j), 0x5E0EEu));
            // up the bank, and how steep
            glm::vec2 up(G[at + 1] - G[at - 1], G[at + size_t(N)] - G[at - size_t(N)]);
            const float slope = glm::length(up) / (2.0f * kC);
            up = glm::length(up) > 1e-4f ? glm::normalize(up) : glm::vec2(1.0f, 0.0f);
            const glm::vec2 along(-up.y, up.x);
            // the current
            float speed;
            const bool in_stream = s > (env.level ? env.level(c.x, c.y) : env.water) + 0.02f;
            float bar = 0.0f;           // (the inside of a river bend: a point bar - gravel and cobbles)
            RiverChannel rch;
            if (in_stream) {
                speed = wc::flow_speed(wc::at(stc, c));
            } else if (world_river_channel(c.x, c.y, rch) && rch.pool < 0.5f) {
                // (2026-11-27: the natural channel, terrain.h - the section's speed, faster on the
                //  outside of a bend, slower on the inside, where the point bar is)
                const float ab = std::abs(rch.b), yt = -rch.b * 0.42f * rch.W;
                const bool inner = (rch.y - yt) * rch.b > 0.0f;
                speed = rch.U * (inner ? glm::mix(0.9f, 0.45f, ab) : glm::mix(0.9f, 1.6f, ab));
                bar = inner ? glm::smoothstep(0.25f, 0.7f, ab) : 0.0f;
            } else {
                float bd = 1e9f; const Mid* bm = nullptr;
                for (const Mid& m : mids) { const float d = glm::distance(m.p, c); if (d < bd) { bd = d; bm = &m; } }
                if (!bm || bd > 35.0f) speed = 0.15f;                       // (a lake)
                else {
                    // which side of the bend: the course turns toward +nrm when bend > 0 - that
                    // side is the inside (slow), the other the outside (fast)
                    const glm::vec2 nrm(-bm->dir.y, bm->dir.x);
                    const float sd = glm::dot(c - bm->p, nrm) >= 0.0f ? 1.0f : -1.0f;
                    const float turn = std::clamp(bm->bend * sd, -1.0f, 1.0f);
                    speed = 0.8f - 0.5f * glm::smoothstep(0.15f, 0.6f, turn) + 0.6f * glm::smoothstep(0.15f, 0.6f, -turn);
                }
            }
            const float fast = glm::smoothstep(0.4f, 1.5f, speed);
            const float steep = glm::smoothstep(0.6f, 1.1f, slope);
            // -- cobbles --
            if (r() < (glm::mix(0.12f, 0.55f, fast) + 0.40f * bar) * (1.0f - 0.8f * steep)) {
                const int n = 1 + int(r() * 3.99f) + int(bar * 2.0f * r());
                const float o0 = r.in(-0.3f, 1.2f + 2.5f * bar);          // (a bar's cobbles lie further up it)
                for (int k = 0; k < n; ++k) {
                    const float o = o0 + r.in(-0.3f, 0.5f) * float(k > 0);
                    const glm::vec2 q = c + up * o + along * r.in(-1.2f, 1.2f) * float(k > 0) + along * r.in(-0.6f, 0.6f);
                    const float u = r();
                    const bool at_line = o < 0.4f;
                    int p;
                    if (u < 0.40f * fast * float(at_line) && !CL.empty()) p = pick(r, CL);
                    else if (u < 0.35f + 0.25f * fast * float(o < 0.8f) && !CM.empty()) p = pick(r, CM);
                    else p = pick(r, CS.empty() ? CM : CS);
                    if (add(p, q, r.in(-3.14f, 3.14f), r.in(0.8f, 1.2f), s, false)) ++n_cob;
                }
            }
            // -- driftwood (slow banks, lake shores) --
            if (speed < 0.6f && steep < 0.5f && r() < 0.012f) {
                const float u = r();
                const int p = u < 0.15f ? log_p : (u < 0.45f ? limb : (u < 0.75f ? st1 : st2));
                const glm::vec2 q = c + up * r.in(0.5f, 2.5f);
                const float yaw = std::atan2(along.x, along.y) + r.in(-0.5f, 0.5f) + (r() < 0.5f ? 3.14159f : 0.0f);
                if (add(p, q, yaw, r.in(0.85f, 1.15f), s, true)) ++n_wood;
            }
            // -- shingle slabs (the edge of fast reaches) --
            if (speed > 1.2f && !SH.empty() && r() < 0.03f) {
                if (add(pick(r, SH), c + up * r.in(-0.2f, 0.5f), r.in(-3.14f, 3.14f), r.in(0.8f, 1.2f), s, false)) ++n_sh;
            }
        }
    log::infof("[rocks] shore kit: %d waterline cells, %d cobbles, %d driftwood, %d shingle slabs", cells, n_cob, n_wood, n_sh);
}

// BY THE RIVER, WATER-WORN (2026-11-28, the owner: "near the river the rocks can be much much
// smoother, carved by the river, with horizontal marks from millions of years of erosion"; "still
// a bit too much sticking out"). After everything is placed: a formation that stands by water
// (water within 18 m of it) becomes its worn twin from the worn kit (make_formations.py --set
// worn) - the outcrop, the stack and the arch their own worn versions, upright pieces a scoured
// pillar, the rest a whaleback or a bank shelf, scaled to the same size - and is sunk deeper by
// a fifth of its height. Nothing happens without the worn kit.
bool by_water(const Env& env, glm::vec2 c, float reach) {
    if (!env.level) return false;
    for (float r : { 0.0f, 0.35f * reach, 0.7f * reach, reach })
        for (int k = 0; k < (r > 0.0f ? 12 : 1); ++k) {
            const float a = float(k) * 0.5235988f;
            const glm::vec2 q = c + glm::vec2(std::cos(a), std::sin(a)) * r;
            if (env.level(q.x, q.y) > env.ground(q.x, q.y) + 0.05f) return true;
        }
    return false;
}

void place_river_worn(const Env& env) {
    const int w_out = find("worn_outcrop"), w_stack = find("worn_stack"), w_arch = find("worn_arch");
    const int w_pil[2] = { find("worn_pillar1"), find("worn_pillar2") };
    const int w_low[4] = { find("worn_whale1"), find("worn_whale2"), find("worn_shelf1"), find("worn_shelf2") };
    if (w_out < 0 || w_low[0] < 0) return;
    int swapped = 0;
    int thin_shelves = 0;       // (shelves that would have been thin plates: whalebacks)
    for (Inst& in : g_inst) {
        if (in.why == 5 || in.why == 6) continue;                    // (not the test row, not the sea cliff)
        const std::string& nm = g_kit[size_t(in.piece)].name;
        if (nm.rfind("worn_", 0) == 0 || nm.rfind("boulder_", 0) == 0) continue;
        const bool big_river = nm.rfind("river_", 0) == 0;          // (the big rocks standing in the river: in the water, always)
        if (!big_river && !by_water(env, glm::vec2(in.pos.x, in.pos.z), 18.0f)) continue;
        const uint32_t h = hash_u(uint32_t(int(in.pos.x * 4.0f) + 65536), uint32_t(int(in.pos.z * 4.0f) + 65536), 0x57E1u);
        int to = -1;
        if (nm == "outcrop") to = w_out;
        else if (nm == "stack") to = w_stack;
        else if (nm == "arch") to = w_arch;
        else if (nm == "pillars") to = w_pil[h & 1u];
        else if (nm == "cleft" || nm == "overhang" || nm == "pile" || nm == "buttress") to = w_low[(h >> 1) & 3u];
        // (the big river rocks: the tall ones scoured pillars, the slab a shelf, the rest whalebacks)
        else if (big_river) to = nm.rfind("river_tall", 0) == 0 ? w_pil[h & 1u] : nm.rfind("river_slab", 0) == 0 ? w_low[2 + (h & 1u)] : w_low[h & 1u];
        if (to < 0) continue;
        const Piece& A = g_kit[size_t(in.piece)];
        const float ea = std::max(A.bmax.x - A.bmin.x, A.bmax.z - A.bmin.z);
        auto fit = [&](int p) { const Piece& Q = g_kit[size_t(p)]; return glm::clamp(ea / std::max(std::max(Q.bmax.x - Q.bmin.x, Q.bmax.z - Q.bmin.z), 0.1f), 0.5f, 2.5f); };
        float k = fit(to);
        // (2026-12-14, the owner: "the horizontal slabs of rock near river are too thin ... more as one piece": a bank
        //  shelf that would come out with thin stacked slabs is a whaleback instead - engine/slab_beds.h shelf_ok)
        if ((to == w_low[2] || to == w_low[3]) && !slabrock::shelf_ok(in.scale * fit(to))) { to = w_low[h & 1u]; k = fit(to);
            if (++thin_shelves <= 8) log::infof("[rocks] a thin bank shelf at (%.1f, %.1f, %.1f) is a whaleback instead", double(in.pos.x), double(in.pos.y), double(in.pos.z)); }
        const Piece& B = g_kit[size_t(to)];
        if (big_river && nm.rfind("river_tall", 0) == 0) k = glm::clamp(A.bmax.y / std::max(B.bmax.y, 0.1f), 0.5f, 2.5f);      // (a tall stone keeps its height)
        const float top_was = in.pos.y + in.scale * A.bmax.y;
        in.piece = to;
        in.scale *= k;
        in.tilt = 0.0f;                                               // (the worn rock lies level: the water levelled it)
        // (its top where the old one's was, less a fifth of its height: it sticks out less)
        in.pos.y = top_was - 1.2f * in.scale * B.bmax.y;
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 l((c & 1) ? B.bmax.x : B.bmin.x, (c & 2) ? B.bmax.y : B.bmin.y, (c & 4) ? B.bmax.z : B.bmin.z);
            const glm::vec3 w = glm::vec3(M * glm::vec4(l, 1.0f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        in.reach = glm::clamp((in.hi.y - in.lo.y) / 18.0f, 1.0f, 3.0f);
        ++swapped;
    }
    log::infof("[rocks] %d formations by the river made water-worn", swapped);
    log::infof("[rocks] %d thin bank shelves laid as whalebacks", thin_shelves);
}

// ROCKS IN THE SEA (2026-12-01, the owner: "a few realistic boulders and rocks in the ocean, also near
// the shore"; the kit: make_formations.py --set sea -> assets/rocks/sea.rockf, a seventh kit). Along the
// open shore near home (the same search as the sea cliff's): about one shore point in five gets a
// boulder or a group 3 - 16 m out from the waterline, one in fourteen a skerry or a crag 35 - 130 m out
// with a boulder or two beside it. A piece's z = 0 is its water line: it stands at the sea's level, and
// only where its root (2.5 m and more under it, x size) reaches the bed - else it is made larger, up to
// a limit, or left out. Not within reach of another formation (the sea cliff, its stacks), a road, a
// bridge or a building. VIBE_NO_SEA_ROCKS=1: none.
// SHARP BLOCKS ALONG THE RIVERS (2026-12-31, the owner: "at some parts of the river can we have big sharp boulders at both sides. Scattered and
// piled up ... Not at all places"; "also do this at the smaller rivers"). Where a course's points are marked (Course::rocky; the marks:
// tools/dev/river_reaches.pl, a brook's own water_course.cpp lay_course), and at the foot of a narrow passage's walls: a great block at the
// water's edge, others leaning on it and on one another, a heap of rubble here and there, gaps between - all of it broken rock from the cliff
// kit's scans, as large as the river is wide. EACH ONE RESTS on what lies under it: `Pile` keeps how high the blocks so far stand.
struct Pile {
    float cell = 0.3f;
    std::unordered_map<int64_t, float> top;
    static int64_t key(int i, int j) { return (int64_t(i) << 32) ^ int64_t(uint32_t(j)); }
    float at(const Env& env, int i, int j) const {
        const auto it = top.find(key(i, j));
        const float g = env.ground((float(i) + 0.5f) * cell, (float(j) + 0.5f) * cell);
        return it == top.end() ? g : std::max(g, it->second);
    }
    float at(const Env& env, glm::vec2 p) const { return at(env, int(std::floor(p.x / cell)), int(std::floor(p.y / cell))); }
    // One block as heights over its cells: its underside and its top (1e9 / -1e9 where it is not).
    struct Shape {
        int i0 = 0, j0 = 0, n = 0, m = 0;
        std::vector<float> low, high;
        bool has(int i, int j) const { return i >= 0 && j >= 0 && i < n && j < m && low[size_t(j * n + i)] < 1e8f; }
    };
    Shape shape(const Inst& in) const {
        const game::LevelMesh& L = mesh_of(in.piece);
        const glm::mat4 M = transform(in);
        std::vector<glm::vec3> v(L.verts.size());
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (size_t k = 0; k < v.size(); ++k) {
            v[k] = glm::vec3(M * glm::vec4(L.verts[k].p, 1.0f));
            lo = glm::min(lo, glm::vec2(v[k].x, v[k].z)); hi = glm::max(hi, glm::vec2(v[k].x, v[k].z));
        }
        Shape S;
        S.i0 = int(std::floor(lo.x / cell)); S.j0 = int(std::floor(lo.y / cell));
        S.n = int(std::floor(hi.x / cell)) - S.i0 + 1; S.m = int(std::floor(hi.y / cell)) - S.j0 + 1;
        S.low.assign(size_t(S.n * S.m), 1e9f); S.high.assign(size_t(S.n * S.m), -1e9f);
        for (size_t k = 0; k + 2 < L.idx.size(); k += 3) {
            const glm::vec3 a = v[L.idx[k]], b = v[L.idx[k + 1]] - a, c = v[L.idx[k + 2]] - a;
            const float area = b.x * c.z - b.z * c.x;
            if (std::abs(area) < 1e-5f) continue;
            // (the cells whose middle can lie in it: most triangles have none)
            const int x0 = int(std::ceil((a.x + std::min({ 0.0f, b.x, c.x })) / cell - 0.5f)), x1 = int(std::floor((a.x + std::max({ 0.0f, b.x, c.x })) / cell - 0.5f));
            const int z0 = int(std::ceil((a.z + std::min({ 0.0f, b.z, c.z })) / cell - 0.5f)), z1 = int(std::floor((a.z + std::max({ 0.0f, b.z, c.z })) / cell - 0.5f));
            for (int j = z0; j <= z1; ++j)
                for (int i = x0; i <= x1; ++i) {
                    const float dx = (float(i) + 0.5f) * cell - a.x, dz = (float(j) + 0.5f) * cell - a.z;
                    const float s = (dx * c.z - dz * c.x) / area, t = (b.x * dz - b.z * dx) / area;
                    if (s < 0.0f || t < 0.0f || s + t > 1.0f) continue;
                    const size_t q = size_t((j - S.j0) * S.n + i - S.i0);
                    const float y = a.y + s * b.y + t * c.y;
                    S.low[q] = std::min(S.low[q], y); S.high[q] = std::max(S.high[q], y);
                }
        }
        return S;
    }
    static const game::LevelMesh& mesh_of(int piece) {      // (one copy per kind of block, not one per block)
        static std::unordered_map<int, game::LevelMesh> kept;
        const auto it = kept.find(piece);
        return it != kept.end() ? it->second : kept.emplace(piece, g_kit[size_t(piece)].lod[kCollisionLevel].whole()).first->second;
    }
    void add(const Shape& S, float down) {
        for (int j = 0; j < S.m; ++j)
            for (int i = 0; i < S.n; ++i)
                if (S.has(i, j)) { float& h = top.try_emplace(key(i + S.i0, j + S.j0), -1e9f).first->second; h = std::max(h, S.high[size_t(j * S.n + i)] - down); }
    }
    // How far the block's UNDERSIDE stands off what lies under it (m; below 0: let in all over), all but the worst twentieth of it and
    // but its outermost cells: a stone is round at its rim.
    float hangs(const Env& env, const Shape& S) const {
        std::vector<float> gap;
        const int every = std::max(1, int(std::sqrt(float(S.n * S.m) / 130.0f)));      // (the land's height is dear: a hundred places under a block, whatever its size)
        for (int j = 0; j < S.m; j += every)
            for (int i = 0; i < S.n; i += every)
                if (S.has(i, j) && S.has(i - 1, j) && S.has(i + 1, j) && S.has(i, j - 1) && S.has(i, j + 1)) gap.push_back(S.low[size_t(j * S.n + i)] - at(env, i + S.i0, j + S.j0));
        if (gap.empty()) return 0.0f;
        const size_t n = gap.size() - 1 - gap.size() / 20;
        std::nth_element(gap.begin(), gap.begin() + ptrdiff_t(n), gap.end());
        return gap[n];
    }
};
// One block `across` wide with its middle at c, resting on the ground and the blocks under it, `sunk` of its height let in. false: not there.
struct Laid { int down = 0, none = 0; float worst = 0.0f; };      // (let down to rest; left out as it would go under; the furthest let down)
bool lay_block(const Env& env, const wc::Course& st, Pile& pile, int piece, glm::vec2 c, float across, float sunk, float lean, float yaw, std::vector<Inst>& out, Laid& L, float out_of_water = 0.12f) {
    const Piece& P = g_kit[size_t(piece)];
    const float sc = across / std::max(2.0f * radius_of(P, 1.0f), 0.05f), H = sc * (P.bmax.y - P.bmin.y);
    float low = 1e9f, sum = 0.0f;
    for (int i = 0; i < 9; ++i) {
        const float t = 0.7853982f * float(i), y = pile.at(env, i == 8 ? c : c + glm::vec2(std::cos(t), std::sin(t)) * (0.34f * across));
        low = std::min(low, y); sum += y / 9.0f;
    }
    const wc::At A = wc::at(st, c);
    Inst t;
    t.piece = piece; t.yaw = yaw; t.scale = sc; t.tilt = lean;
    t.pos = glm::vec3(c.x, glm::mix(low, sum, 0.5f) - sc * P.bmin.y - sunk * H, c.y);
    // (let down until its underside lies on the bank or on the blocks under it; one that would go under for the most part is left out)
    const Pile::Shape shape = pile.shape(t);
    const float down = std::max(pile.hangs(env, shape) + 0.01f * across, 0.0f);
    if (down > 0.45f * H) { ++L.none; return false; }
    if (down > 0.0f) { ++L.down; L.worst = std::max(L.worst, down); }
    const float y = t.pos.y - down;
    if (!A.on || y + sc * P.bmax.y < A.surf + out_of_water) return false;      // (it stands out of the water or is not there)
    if (trails::home().within(c.x, c.y, trails::kHalf + 0.55f * across)) return false;
    if (!add_fixed(env, piece, c, y, t.yaw, sc, 8, 0, true, lean, &out)) return false;
    pile.add(shape, down);
    return true;
}
void place_river_blocks(const Env& env) {
    const wc::Course& st = wc::stream(env.water);
    const int heap = find("scan_b1"), great = find("scan_b2"), burst = find("scan_b3"), worn = find("scan_b4");
    if (!st.ok || heap < 0 || great < 0 || burst < 0 || worn < 0) return;
    for (int piece : { heap, great, burst, worn }) Pile::mesh_of(piece);
    const auto t0 = std::chrono::steady_clock::now();
    // One stretch after another without a gap in it is one piece of work: its blocks lie on one another, no two stretches' do. All cores take part.
    struct Stretch { const wc::Run* run; int a, b; float along; std::vector<Inst> out; int great = 0, lean = 0, heap = 0; Laid fate{}; };
    std::vector<Stretch> work;
    for (const wc::Run& R : st.runs) {
        float along = 0.0f;
        bool on = false;
        for (int k = R.first; k < R.last; ++k) {
            const glm::vec4 &p = st.pts[size_t(k)], &q = st.pts[size_t(k) + 1];
            const bool here = (size_t(k) < st.rocky.size() && st.rocky[size_t(k)]) || wc::shape_of(R, float(k), std::abs(p.w), 1e3f).x >= 0.5f;
            if (here && !on) work.push_back({ &R, k, k, along, {} });
            if (here) work.back().b = k + 1;
            on = here;
            along += glm::length(glm::vec2(q) - glm::vec2(p));
        }
    }
    jobs::parallel_for(int(work.size()), 1, [&](int begin, int end) { for (int w = begin; w < end; ++w) {
        Stretch& S = work[size_t(w)];
        const wc::Run& R = *S.run;
        float along = S.along;
        Pile pile;
        pile.cell = R.big() ? 0.3f : 0.12f;
        for (int k = S.a; k < S.b; ++k) {
            const glm::vec2 a(st.pts[size_t(k)]), ab = glm::vec2(st.pts[size_t(k) + 1]) - a;
            const float L = glm::length(ab), hw = std::abs(st.pts[size_t(k)].w), from = along;
            along += L;
            const bool marked = size_t(k) < st.rocky.size() && st.rocky[size_t(k)];
            const float tight = wc::shape_of(R, float(k), hw, 1e3f).x;
            if (L < 0.5f || (!marked && tight < 0.5f)) continue;
            const glm::vec2 d = ab / L, n(-d.y, d.x);
            const float m = R.big() ? std::clamp(0.25f + 0.75f * (tight > 0.5f ? 1.9f : 1.0f) * hw / 20.0f, 0.5f, 1.0f) : std::clamp(0.20f + 0.055f * hw, 0.30f, 0.48f);
            Rng r(hash_u(uint32_t(k), uint32_t(int(a.x) + 65536), 0xB10C5u));
            const auto lay = [&](int piece, glm::vec2 c, float across, float sunk, float lean) { return lay_block(env, st, pile, piece, c, across, sunk, lean, r.in(-3.14f, 3.14f), S.out, S.fate); };
            const float step = 7.5f * m;
            for (float u = r.in(0.0f, 0.5f) * step; u < L; u += step * r.in(0.75f, 1.25f))
                for (const float side : { -1.0f, 1.0f }) {
                    const float thick = wc::n1((from + u) / (26.0f * m) + (side > 0.0f ? 37.0f : 0.0f) + 0.17f * float(k - R.first));
                    if (r() > (marked ? glm::smoothstep(0.22f, 0.50f, thick) : 0.40f)) continue;      // (a clump here, a gap there)
                    const glm::vec2 q = a + d * u;
                    const wc::At E = wc::at(st, q + n * (side * 0.6f * hw));
                    if (!E.on || E.drop > 0.6f) continue;
                    const float edge = wc::wet_reach(E);
                    // (in a narrow passage at the wall's foot, half in the water; else from the shallows to well up the bank, most at the edge)
                    const float x = r.in(-1.0f, 1.0f), out = marked ? (x < 0.0f ? 5.0f : 8.0f) * x * std::abs(x) * m : r.in(-1.2f, 1.6f);
                    const glm::vec2 c = q + n * (side * (edge + out));
                    const float big = m * r.in(3.0f, 6.2f) * (r() < 0.14f ? 1.35f : 1.0f);
                    const float pick = r();
                    if (!lay(pick < 0.42f ? great : pick < 0.75f ? burst : worn, c, big, r.in(0.24f, 0.40f), r.in(-0.24f, 0.24f))) continue;
                    ++S.great;
                    const int others = marked ? 1 + int(4.0f * r()) : int(2.4f * r());
                    for (int j = 0; j < others; ++j) {
                        const float w = r.in(-3.14f, 3.14f), s2 = big * r.in(0.30f, 0.62f);
                        if (lay(r() < 0.6f ? great : r() < 0.6f ? burst : worn, c + glm::vec2(std::cos(w), std::sin(w)) * (0.5f * big + r.in(-0.35f, 0.40f) * s2), s2, r.in(0.18f, 0.34f), r.in(-0.45f, 0.45f))) ++S.lean;
                    }
                    if (r() < 0.34f) {      // (rubble between them)
                        const float w = r.in(-3.14f, 3.14f);
                        if (lay(heap, c + glm::vec2(std::cos(w), std::sin(w)) * (0.75f * big), big * r.in(0.9f, 1.4f), 0.24f, 0.0f)) ++S.heap;
                    }
                }
        }
    } });
    int n_great = 0, n_lean = 0, n_heap = 0, n_down = 0, n_none = 0;
    float worst = 0.0f;
    for (const Stretch& S : work) {
        g_inst.insert(g_inst.end(), S.out.begin(), S.out.end());
        g_why[8] += int(S.out.size());
        n_great += S.great; n_lean += S.lean; n_heap += S.heap; n_down += S.fate.down; n_none += S.fate.none; worst = std::max(worst, S.fate.worst);
    }
    log::infof("[rocks] sharp blocks along the rivers: %d great ones, %d leaning on them, %d heaps (%d let down to rest, the furthest %.1f m; %d left out; %.0f ms)", n_great, n_lean, n_heap, n_down, worst, n_none,
               std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

// ROCK AT THE POOLS (2026-12-31, after the owner's picture of a river under a mountain; wc::At::pool): smooth, low rock along the sills the pools
// are held by, but for their gaps, and here and there along the shores of the banks and the islands; now and then a great round one up the
// bank. Laid as the sharp blocks are: each rests on what lies under it.
void place_river_pools(const Env& env) {
    const wc::Course& st = wc::stream(env.water);
    std::vector<int> low, great;
    for (const char* nm : { "worn_whale1", "worn_whale2", "scan_b4" }) if (const int i = find(nm); i >= 0) low.push_back(i);
    for (const char* nm : { "giant_whole", "giant_slab", "scan_b4" }) if (const int i = find(nm); i >= 0) great.push_back(i);
    if (!st.ok || low.empty()) return;
    const auto t0 = std::chrono::steady_clock::now();
    int n_sill = 0, n_shore = 0, n_great = 0;
    Laid fate;
    for (const wc::Run& R : st.runs) {
        if (R.pools.y <= R.pools.x) continue;
        Pile pile;
        std::vector<glm::vec3> shore;      // (what stands so far: x, z, half its width)
        const auto free_at = [&](glm::vec2 p, float half, float lap) {
            for (const glm::vec3& o : shore) if (glm::distance(p, glm::vec2(o)) < lap * (half + o.z)) return false;
            return true;
        };
        for (int k = R.first + int(R.pools.x); k < R.first + int(R.pools.y); ++k) {
            const glm::vec4 P0 = st.pts[size_t(k)], P1 = st.pts[size_t(k) + 1];
            const glm::vec2 a(P0), ab = glm::vec2(P1) - a;
            const float L = std::max(glm::length(ab), 0.5f), hw = std::abs(P1.w);
            const glm::vec2 d = ab / L, n(-d.y, d.x);
            Rng r(hash_u(uint32_t(k), uint32_t(int(a.x) + 65536), 0x9001u));
            const auto lay = [&](int piece, glm::vec2 c, float across, float sunk, float lean, float yaw) {
                if (!lay_block(env, st, pile, piece, c, across, sunk, lean, yaw, g_inst, fate, 0.05f)) return false;
                ++g_why[8];
                shore.push_back(glm::vec3(c, 0.5f * across));
                return true;
            };
            // The sill: one beside the other along the lip, over its edge, wherever the ground stands out of the upper water.
            if (P1.w < 0.0f)
                for (float x = -1.5f * hw + r.in(0.0f, 3.0f); x < 1.5f * hw;) {
                    const float across = r.in(4.5f, 10.5f);
                    const glm::vec2 c = wc::lip_point(st, k, x, r.in(-1.2f, 0.9f));
                    x += across * r.in(0.55f, 1.05f);
                    if (r() < 0.16f || env.ground(c.x, c.y) < P0.z + 0.10f || env.ground(c.x, c.y) > P0.z + 1.6f) continue;
                    if (lay(low[size_t(r() * float(low.size())) % low.size()], c, across, r.in(0.42f, 0.58f), r.in(-0.06f, 0.06f), std::atan2(-n.y, n.x) + r.in(-0.5f, 0.5f))) ++n_sill;
                }
            // The shores: places where the ground comes out of the water within a step or two; some reaches of shore have rock, others grass to the water.
            for (int t = 0; t < 320; ++t) {
                const glm::vec2 c = a + d * (r() * L) + n * (r.in(-1.0f, 1.0f) * (1.35f * hw + 7.0f));
                const float across = r.in(3.0f, 9.0f) * (r() < 0.25f ? 1.4f : 1.0f), pick = r(), sunk = r.in(0.36f, 0.58f), yaw = r.in(-3.14f, 3.14f), some = r();
                const wc::At A = wc::at(st, c);
                if (!A.on || A.pool < 0.6f || A.drop > 0.3f) continue;
                const float g = env.ground(c.x, c.y) - A.surf;
                if (g < -0.45f || g > 0.40f) continue;
                if (glm::smoothstep(0.30f, 0.52f, wc::n1(A.fx * 0.045f + (A.fy > 0.0f ? 31.0f : 0.0f) + std::abs(A.fy) * 0.06f)) < some || !free_at(c, 0.5f * across, 0.62f)) continue;
                if (!lay(low[size_t(pick * float(low.size())) % low.size()], c, across, sunk, 0.0f, yaw)) continue;
                ++n_shore;
                // (it goes on along the water in smaller ones, each touching the last)
                glm::vec2 at = c;
                float was = across;
                for (int j = 0, more = int(3.6f * r()); j < more; ++j) {
                    const float next = was * r.in(0.45f, 0.85f), way = std::atan2(A.fdir.y, A.fdir.x) + (some < 0.5f ? 0.0f : 3.14159f) + r.in(-0.6f, 0.6f);
                    if (next < 1.6f) break;
                    at += glm::vec2(std::cos(way), std::sin(way)) * (0.42f * (was + next));
                    was = next;
                    const float pick2 = r(), sunk2 = r.in(0.36f, 0.56f), yaw2 = r.in(-3.14f, 3.14f), gn = env.ground(at.x, at.y) - A.surf;
                    if (gn < -0.7f || gn > 0.8f || !free_at(at, 0.5f * next, 0.55f)) continue;
                    if (lay(low[size_t(pick2 * float(low.size())) % low.size()], at, next, sunk2, 0.0f, yaw2)) ++n_shore;
                }
            }
            // A great one up the bank.
            for (const float side : { -1.0f, 1.0f }) {
                const float some = r(), u = r() * L, up = r.in(5.0f, 17.0f), across = r.in(5.5f, 11.0f), yaw = r.in(-3.14f, 3.14f), pick = r(), sunk = r.in(0.25f, 0.42f);
                if (some > 0.40f || great.empty()) continue;
                const glm::vec2 q = a + d * u, c = q + n * (side * (wc::wet_reach(wc::at(st, q + n * (side * 0.6f * hw))) + up));
                if (free_at(c, 0.5f * across, 0.9f) && lay(great[size_t(pick * float(great.size())) % great.size()], c, across, sunk, 0.0f, yaw)) ++n_great;
            }
        }
    }
    log::infof("[rocks] the river's pools: %d rocks along their sills, %d by the shores, %d great ones up the banks (%d left out; %.0f ms)", n_sill, n_shore, n_great, fate.none,
               std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

void place_sea_rocks(const Env& env, std::vector<BankSite>& banks) {
    const int bo[3] = { find("sea_boulder1"), find("sea_boulder2"), find("sea_boulder3") };
    const int skerry = find("sea_skerry"), crag = find("sea_crag"), group = find("sea_group");
    if (bo[0] < 0 || bo[1] < 0 || bo[2] < 0) return;
    auto level = [&](glm::vec2 p) { return env.level ? env.level(p.x, p.y) : env.water; };
    constexpr float kX0 = 900.0f, kX1 = 3700.0f, kZ0 = -2600.0f, kZ1 = 3400.0f, kStep = 28.0f;
    const int nx = int((kX1 - kX0) / kStep), nz = int((kZ1 - kZ0) / kStep);
    std::vector<float> hh(size_t(nx * nz));
    for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) hh[size_t(j * nx + i)] = env.ground(kX0 + float(i) * kStep, kZ0 + float(j) * kStep);
    const float wl = env.water;
    const size_t first = g_inst.size();
    int n_near = 0, n_far = 0;
    // one rock: in the water, its root on the bed, clear of what stands already
    auto put = [&](int piece, glm::vec2 p, float sc, float sc_max, Rng& r) {
        if (piece < 0) return false;
        const Piece& P = g_kit[size_t(piece)];
        const float lv = level(p), depth = lv - env.ground(p.x, p.y);
        if (depth < 0.25f) return false;                                        // (on the beach: the shore kit's place)
        const float need = (depth + 0.3f) / std::max(-P.bmin.y, 0.5f);          // (the size at which its root reaches the bed)
        if (need > sc_max) return false;
        sc = std::max(sc, need);
        const float rad = radius_of(P, sc);
        for (size_t k = 0; k < g_inst.size(); ++k) {
            const Inst& o = g_inst[k];
            const float gap = k >= first ? 0.6f * rad : rad + 6.0f;              // (its own kind may lean on each other)
            if (p.x > o.lo.x - gap && p.x < o.hi.x + gap && p.y > o.lo.z - gap && p.y < o.hi.z + gap) return false;
        }
        return add_fixed(env, piece, p, lv - r.in(0.0f, 0.25f) * sc, r.in(-3.14f, 3.14f), sc, 8, 0);
    };
    for (int j = 1; j + 1 < nz; ++j)
        for (int i = 1; i + 1 < nx; ++i) {
            const float h = hh[size_t(j * nx + i)];
            if (h < wl + 0.3f) continue;
            if (!(hh[size_t(j * nx + i - 1)] < wl - 0.2f || hh[size_t(j * nx + i + 1)] < wl - 0.2f || hh[size_t((j - 1) * nx + i)] < wl - 0.2f || hh[size_t((j + 1) * nx + i)] < wl - 0.2f)) continue;
            // the waterline near this point and the way inland
            const glm::vec2 guess(kX0 + float(i) * kStep, kZ0 + float(j) * kStep);
            const glm::vec2 g(env.ground(guess.x + 10.0f, guess.y) - env.ground(guess.x - 10.0f, guess.y), env.ground(guess.x, guess.y + 10.0f) - env.ground(guess.x, guess.y - 10.0f));
            if (glm::length(g) < 1e-4f) continue;
            const glm::vec2 in = glm::normalize(g), t(-in.y, in.x);
            float at = 1e9f, fa = env.ground(guess.x - in.x * 48.0f, guess.y - in.y * 48.0f) - wl;
            for (float b = -44.0f; b <= 48.0f; b += 4.0f) {
                const float fb = env.ground(guess.x + in.x * b, guess.y + in.y * b) - wl;
                if (fa < 0.0f && fb >= 0.0f) { at = b - 4.0f * fb / std::max(fb - fa, 1e-3f); break; }
                fa = fb;
            }
            if (at > 1e8f) continue;
            const glm::vec2 q = guess + in * at;
            // (the open sea, not the river or a pond: water still 120 m and 220 m out)
            if (env.ground(q.x - in.x * 120.0f, q.y - in.y * 120.0f) > wl - 1.0f || env.ground(q.x - in.x * 220.0f, q.y - in.y * 220.0f) > wl - 1.0f) continue;
            // Reuse the open-water test and the coastal contour. Resolve
            // the actual sea line below the inland water datum, skipping
            // the high chalk walls and the shallow sandy flats.
            float sea = level(q);
            for (float offset : {-9.f,0.f,9.f}) {
                glm::vec2 p = q + t*offset;
                glm::vec2 a=p-in*10.f, b=p+in*10.f;
                if (env.ground(a.x,a.y)>sea-.12f || env.ground(b.x,b.y)<sea+1.f) continue;
                for (int k=0;k<6;++k) {
                    glm::vec2 m=.5f*(a+b);
                    if (env.ground(m.x,m.y)>sea) b=m; else a=m;
                }
                glm::vec2 edge=.5f*(a+b);
                glm::vec2 up;
                slope_at(env.ground,edge.x,edge.y,&up);
                if (glm::dot(-up,in)<.72f) continue;
                bank_candidate(banks,env,wc::stream(env.water),edge,-up,sea,false,
                               hash_u(uint32_t(i),uint32_t(j),0x51A0u+uint32_t(offset+9.f)));
            }
            Rng r(hash_u(uint32_t(i), uint32_t(j), 0x5EA20Cu));
            const float u = r();
            if (u < 0.20f) {
                // near the shore: a boulder, now and then two or a group
                const glm::vec2 p = q - in * r.in(3.0f, 16.0f) + t * r.in(-9.0f, 9.0f);
                const bool grp = group >= 0 && r() < 0.22f;
                if (put(grp ? group : bo[size_t(r() * 3.0f) % 3], p, grp ? r.in(0.6f, 1.0f) : r.in(0.45f, 1.05f), 1.6f, r)) {
                    ++n_near;
                    if (r() < 0.45f && put(bo[size_t(r() * 3.0f) % 3], p + glm::vec2(std::cos(r.in(0.0f, 6.28f)), std::sin(r.in(0.0f, 6.28f))) * r.in(3.5f, 8.0f), r.in(0.3f, 0.6f), 1.2f, r)) ++n_near;
                }
            } else if (u < 0.27f) {
                // out in the sea: a skerry or a crag, a boulder or two beside it
                // (as far out as the bed lets it stand: from the distance drawn, nearer by 8 m at a time)
                const float out0 = r.in(35.0f, 130.0f), side = r.in(-12.0f, 12.0f), sc0 = r.in(0.9f, 1.7f);
                const int big = (r() < 0.5f && crag >= 0) ? crag : skerry >= 0 ? skerry : bo[1];
                glm::vec2 p(0.0f);
                bool stood = false;
                for (float o = out0; o >= 18.0f && !stood; o -= 8.0f) { p = q - in * o + t * side; stood = put(big, p, sc0, 3.6f, r); }
                if (stood) {
                    ++n_far;
                    for (int k = 0; k < 2; ++k)
                        if (r() < 0.6f && put(bo[size_t(r() * 3.0f) % 3], p + glm::vec2(std::cos(r.in(0.0f, 6.28f)), std::sin(r.in(0.0f, 6.28f))) * r.in(9.0f, 20.0f), r.in(0.6f, 1.3f), 3.0f, r)) ++n_far;
                }
            }
        }
    log::infof("[rocks] sea rocks: %d near the shore, %d out in the sea", n_near, n_far);
    if (std::getenv("VIBE_LOG_SEA_ROCKS"))
        for (size_t k = first; k < g_inst.size(); ++k)
            log::infof("[rocks]   %s at (%.0f, %.1f, %.0f) x %.2f", g_kit[size_t(g_inst[k].piece)].name.c_str(), double(g_inst[k].pos.x), double(g_inst[k].pos.y), double(g_inst[k].pos.z), double(g_inst[k].scale));
}

// THE GIANT BOULDERS (2026-12-24: engine/giant_boulders.h, bruna_giants.h; the kit: make_formations.py --set giants, an
// eighth kit). The volcano's own list, and a smaller one below the other steep mountains round home, made the same way on
// the ground as it is drawn. VIBE_NO_GIANT_BOULDERS=1: none.
void place_giants(const Env& env) {
    int piece[giants::KindCount];
    for (int k = 0; k < giants::KindCount; ++k) if ((piece[k] = find(giants::name(k))) < 0) return;
    const auto t0 = std::chrono::steady_clock::now();
    static const bool verbose = std::getenv("VIBE_LOG_ROCKS") != nullptr;
    const auto stand = [&](const giants::Boulder& b) {
        const Piece& P = g_kit[size_t(piece[b.kind])];
        const float r = b.size * giants::reach(b.kind);
        const float wl = env.level ? env.level(b.at.x, b.at.y) : env.water;
        if (env.ground(b.at.x, b.at.y) < wl + 1.f) return false;
        if (env.blocked && env.blocked(b.at.x, b.at.y, r)) return false;
        for (const Inst& o : g_inst)
            if (o.why != 14 && b.at.x > o.lo.x - r && b.at.x < o.hi.x + r && b.at.y > o.lo.z - r && b.at.y < o.hi.z + r) return false;
        Inst in;
        in.piece = piece[b.kind]; in.yaw = b.yaw; in.tilt = b.tilt; in.scale = b.size; in.why = 14;
        if (giants::fresh(b)) in.look = b.kind == giants::Split ? 4 : 5;
        in.pos = glm::vec3(b.at.x, giants::seat(env.ground, b, -P.bmin.y), b.at.y);
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 w = glm::vec3(M * glm::vec4((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z, 1.f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        in.reach = glm::clamp((in.hi.y - in.lo.y) / 9.f, 1.f, 3.f);         // (one alone on an open slope: its near level is held further out)
        if (!clear_of_roads(in, 2.f)) return false;
        if (verbose && (in.look >= 4 || b.size > 1.4f))
            log::infof("[rocks]   %s x %.2f at (%.0f, %.1f, %.0f) yaw %.2f%s", giants::name(b.kind), double(b.size), double(in.pos.x), double(in.pos.y), double(in.pos.z), double(in.yaw), in.look >= 4 ? " fresh" : "");
        g_inst.push_back(in);
        return true;
    };
    int cone = 0, else_where = 0;
    for (const giants::Boulder& b : volcano::giant_boulders()) cone += stand(b);
    const auto start = [&](giants::Rng& r, glm::vec2& p) {
        p = glm::vec2(r.in(-5200.f, 5200.f), r.in(-5200.f, 5200.f));
        if (volcano::sample(p.x, p.y, false).weight > 0.f) return false;
        const float wl = env.level ? env.level(p.x, p.y) : env.water;
        return env.ground(p.x, p.y) > wl + 45.f && glm::length(giants::fall_line(env.ground, p, 8.f)) > .55f;
    };
    const auto free = [&](glm::vec2 p, float) {
        return volcano::sample(p.x, p.y, false).weight <= 0.f && env.ground(p.x, p.y) > (env.level ? env.level(p.x, p.y) : env.water) + 2.f;
    };
    for (const giants::Boulder& b : giants::place({ 8, 34, 40, 0x6E11u, 5, 140, .35f }, env.ground, start, free)) else_where += stand(b);
    log::infof("[rocks] giant boulders: %d on the volcano, %d below other mountains (%.0f ms)", cone, else_where,
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

// THE CASTLE'S ISLAND (2026-12-26, the owner: "the base of the castle is too square"; its ground: engine/castle_island.h): the rock it
// stands on shows along the water - big boulders in twos and threes, their feet in the lake, open grassy shore between them, a few
// further out just over the surface. Not where the causeway comes ashore before the gate.
void place_castle_shore(const Env& env) {
    if (env.ground(0.0f, 24.0f) < env.water) return;      // (no such island in this level)
    const int bo[3] = { find("sea_boulder1"), find("sea_boulder2"), find("sea_boulder3") }, group = find("sea_group"), outcrop = find("outcrop");
    Rng r(0xCA571Eu);
    int n = 0;
    for (int c = 0; c < 17; ++c) {
        const float a0 = 6.2831853f * (float(c) + r.in(-0.35f, 0.35f)) / 17.0f, big = r.in(0.34f, 0.62f);
        const int many = 2 + int(r() * 3.0f);
        for (int k = 0; k < many; ++k) {
            const float a = a0 + (k ? r.in(-0.13f, 0.13f) : 0.0f), out = r.in(-1.6f, 2.2f) + (k == 3 ? 3.0f : 0.0f), s = k ? big * r.in(0.35f, 0.75f) : big, yaw = r.in(-3.14f, 3.14f), pick = r();
            const glm::vec2 d(std::cos(a), std::sin(a));
            if (d.y > 0.45f && d.x > -0.85f && d.x < 0.42f) continue;      // (the causeway and the gate's own shore)
            float t = 45.0f;
            while (t > 15.0f && env.ground(d.x * t, d.y * t) < env.water) t -= 0.25f;
            const glm::vec2 p = d * (t + out);
            const float g = env.ground(p.x, p.y);
            const int piece = k == 0 && pick < 0.3f ? group : k == 0 && pick < 0.5f ? outcrop : bo[size_t(pick * 100.0f) % 3];
            if (add_fixed(env, piece, p, std::max(g - 0.25f * s, env.water - 1.5f * s), yaw, s, 8, 0, false)) ++n;
        }
    }
    log::infof("[rocks] the castle's island: %d boulders along its shore", n);
}

// THE RIVER'S BLUFF below the race circuit (2026-12-25: engine/river_bluff.h - the rule; make_formations.py --set banks - the
// pieces, with their level beds). Found from the river: at every station beside the circuit the ground is followed inland, and
// where it climbs a wall onto level ground the plain's edge is traced from there. Laid out before every other formation, so that
// they, the cliff walls and the scree keep off it (bluff_covers).
void lay_bluff(const Env& env) {
    g_bluff.clear();
    if (g_bluff_base < 0) return;
    const auto t0 = std::chrono::steady_clock::now();
    const wc::Course& C = wc::stream(env.water);
    std::vector<std::vector<glm::vec2>> lines;
    for (const wc::Run& run : C.runs) {
        if (!run.big()) continue;
        for (int k = run.first; k < run.last; ++k) {
            const glm::vec2 a(C.pts[size_t(k)]), b(C.pts[size_t(k + 1)]);
            const float len = glm::length(b - a);
            if (len < 1.0f || !bluff::beside_circuit(0.5f * (a + b), 260.0f)) continue;
            const glm::vec2 t = (b - a) / len;
            for (float d = 0.0f; d < len; d += 20.0f)
                for (const float side : { 1.0f, -1.0f }) {
                    const glm::vec2 p = a + t * d, up = glm::vec2(-t.y, t.x) * side;
                    for (float e = C.pts[size_t(k)].w + 18.0f; e < 130.0f; e += 2.0f) {
                        const glm::vec2 q = p + up * e, foot = q - up * 17.0f, back = q + up * 14.0f;
                        const float h = env.ground(q.x, q.y);
                        if (h - env.ground(foot.x, foot.y) < 14.0f || std::abs(env.ground(back.x, back.y) - h) > 0.8f) continue;
                        // (the circuit's own plain, and the circuit behind it: not the hills across the river)
                        const float plain = bluff::kPlain;
                        if (std::abs(h - plain) > 1.6f || glm::dot(up, glm::vec2(640.0f, -4000.0f) - q) <= 0.0f) continue;
                        bool known = false;
                        for (const auto& L : lines) for (const glm::vec2& v : L) if (glm::length(v - q) < 45.0f) { known = true; break; }
                        if (known) break;
                        std::vector<glm::vec2> L = bluff::trace(env.ground, q, plain);
                        if (L.size() >= 24) {
                            const std::vector<bluff::Placed> P = bluff::lay(env.ground, L, plain);
                            for (const bluff::Placed& x : P) g_bluff.push_back(x);
                            log::infof("[rocks] river bluff: the plain's edge at %.2f m from (%.0f, %.0f) to (%.0f, %.0f), %zu pieces", double(plain), double(L.front().x), double(L.front().y),
                                       double(L.back().x), double(L.back().y), P.size());
                            lines.push_back(std::move(L));
                        }
                        break;
                    }
                }
        }
    }
    log::infof("[rocks] river bluff: %zu pieces (%.0f ms)", g_bluff.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

void place_bluff() {
    static const bool verbose = std::getenv("VIBE_LOG_ROCKS") != nullptr;
    for (const bluff::Placed& b : g_bluff) {
        Inst in;
        in.piece = g_bluff_base + b.piece; in.why = 15; in.look = 6; in.yaw = b.yaw;
        in.pos = glm::vec3(b.at.x, b.y, b.at.y);
        const Piece& P = g_kit[size_t(in.piece)];
        const glm::mat4 M = transform(in);
        in.lo = glm::vec3(1e9f); in.hi = glm::vec3(-1e9f);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 w = glm::vec3(M * glm::vec4((k & 1) ? P.bmax.x : P.bmin.x, (k & 2) ? P.bmax.y : P.bmin.y, (k & 4) ? P.bmax.z : P.bmin.z, 1.f));
            in.lo = glm::min(in.lo, w); in.hi = glm::max(in.hi, w);
        }
        in.reach = 1.6f;
        // (its deck runs back under the plain's turf: only the part from the edge on may not reach a road)
        bool road = false;
        const glm::vec2 o(std::sin(b.yaw), std::cos(b.yaw)), t(o.y, -o.x);
        for (int i = 0; i <= 10 && !road; ++i)
            for (int j = 0; j <= 6 && !road; ++j) {
                const glm::vec2 q = b.at + t * (bluff::kHalf * (float(i) * 0.2f - 1.0f)) + o * (3.0f * float(j));
                road = road_clear::on_road(q.x, q.y, 0.0f, b.y, b.y + bluff::kH + 0.3f, 0.5f);
            }
        if (road) { log::warnf("[rocks] river bluff: a piece at (%.0f, %.0f) left out - a road runs there", double(b.at.x), double(b.at.y)); continue; }
        if (verbose) log::infof("[rocks]   %s at (%.1f, %.1f, %.1f) yaw %.2f", P.name.c_str(), double(in.pos.x), double(in.pos.y), double(in.pos.z), double(in.yaw));
        g_inst.push_back(in);
    }
}

// GANNET ROCK (2026-12-24, the owner: the rocks at the General's island are "too cartoony"). Its rock was a mesh of jointed columns of its own;
// now its steep ground (levels/city/places/gannet/gannet.places) carries the cliff walls every other cliff has, and what the ground cannot
// be stands here: sea stacks off its open sides, blocks fallen into the surf at the cliffs' feet, armour stone along the two moles.
void place_gannet(const Env& env) {
    const glm::vec2 o(3500.0f, 830.0f);
    if (env.ground(o.x + 45.0f, o.y) < env.water + 10.0f) return;      // (no such island in this level)
    const float wl = env.level ? env.level(o.x + 160.0f, o.y) : env.water;
    const int bo[3] = { find("sea_boulder1"), find("sea_boulder2"), find("sea_boulder3") };
    const int crag = find("sea_crag"), group = find("sea_group"), pile = find("pile"), outcrop = find("outcrop");
    int stacks = 0, blocks = 0, armour = 0;
    // 1. the skerries: x east, z south of the quay's middle, size. What is left of the rock further out: one big crag, two lower ones
    //    leaning on it, half drowned (the sea stacks of the coast have a flat cap that looks like a table from a boat beside them).
    constexpr float kStacks[7][3] = { { 146, -40, 2.5f }, { 153, 22, 1.7f }, { 118, 88, 2.2f }, { 34, 128, 1.9f }, { 66, -124, 2.6f }, { 40, -140, 1.5f }, { -52, 112, 1.6f } };
    for (int k = 0; k < 7; ++k) {
        const glm::vec2 p = o + glm::vec2(kStacks[k][0], kStacks[k][1]);
        const float s = kStacks[k][2];
        if (env.ground(p.x, p.y) > wl - 0.5f) continue;
        if (add_fixed(env, crag, p, wl - 1.1f * s, 1.3f * float(k), s, 8, 0, false)) ++stacks;
        for (int j = 0; j < 2; ++j) {
            const float a = 2.1f * float(k) + 2.6f * float(j);
            const glm::vec2 q = p + glm::vec2(std::cos(a), std::sin(a)) * (3.6f * s);
            add_fixed(env, j ? group : bo[k % 3], q, wl - (j ? 0.5f : 1.5f) * s, a, 0.75f * s, 8, 0, false);
        }
    }
    // 2. the blocks: all round, where the water meets the rock
    Rng r(0x6A22E7u);
    for (int k = 0; k < 150; ++k) {
        const float a = 6.2831853f * (float(k) + r.in(-0.4f, 0.4f)) / 150.0f;
        const glm::vec2 d(std::cos(a), std::sin(a));
        float t = 190.0f;
        while (t > 40.0f && env.ground(o.x + 22.0f + d.x * t, o.y + d.y * t) < wl) t -= 1.0f;
        const glm::vec2 edge = o + glm::vec2(22.0f, 0.0f) + d * t;
        const float out = r.in(-1.0f, 6.0f), pick = r(), sc = r.in(0.55f, 1.25f), yaw = r.in(-3.14f, 3.14f);
        if (t < 41.0f || (edge.x < o.x - 24.0f && std::abs(edge.y - o.y) < 38.0f)) continue;      // (the harbour)
        const glm::vec2 p = edge + d * out;
        const float g = env.ground(p.x, p.y);
        const int piece = pick < 0.45f ? bo[size_t(pick * 100.0f) % 3] : pick < 0.62f ? crag : pick < 0.80f ? group : pick < 0.92f ? pile : outcrop;
        const float s = (piece == pile || piece == outcrop) ? 0.8f * sc + 0.3f : sc;
        if (add_fixed(env, piece, p, std::min(std::max(g + 0.8f * s, wl - 1.6f * s), g + 2.2f * s), yaw, s, 8, 0, false)) ++blocks;
    }
    // 3. the armour of the moles: two courses of big stones on their outer sides, the lower one further out
    const auto course = [&](glm::vec2 a, glm::vec2 b, glm::vec2 side) {
        const float L = glm::distance(a, b); const glm::vec2 t = (b - a) / L;
        for (int row = 0; row < 2; ++row)
            for (float x = 0.8f + 1.3f * float(row); x < L; x += r.in(2.3f, 3.2f)) {
                const glm::vec2 p = o + a + t * x + side * (3.1f + 2.7f * float(row) + r.in(-0.3f, 0.4f));
                if (add_fixed(env, bo[size_t(r() * 3.0f) % 3], p, wl - (row ? 1.9f : 0.5f) + r.in(-0.4f, 0.4f), r.in(-3.14f, 3.14f), r.in(0.58f, 0.92f), 8, 0, false)) ++armour;
            }
    };
    course({ -108.0f, -26.0f }, { -50.0f, -26.0f }, { 0.0f, -1.0f });
    course({ -100.0f, 26.0f }, { -50.0f, 26.0f }, { 0.0f, 1.0f });
    course({ -106.0f, -28.0f }, { -106.0f, -13.0f }, { -1.0f, 0.0f });
    course({ -98.0f, 28.0f }, { -98.0f, 13.0f }, { -1.0f, 0.0f });
    // 4. the broken edges: over the whole island, every 6 m. At the brow of a steep face rock breaks through the turf, and on slopes too
    //    gentle for the cliff walls ribs of it stand out. Each piece reaches down to the lowest ground under it: no underside shows.
    const int big[4] = { find("boulder_l1"), find("boulder_l2"), find("boulder_l3"), find("boulder_l4") };
    int brows = 0, ribs = 0;
    for (int j = -22; j <= 20; ++j)
        for (int i = -10; i <= 23; ++i) {
            const glm::vec2 p = o + glm::vec2(float(i) * 6.0f + r.in(-2.6f, 2.6f), float(j) * 6.0f + r.in(-2.6f, 2.6f));
            const float pick = r(), size = r(), turn = r.in(-0.6f, 0.6f), g = env.ground(p.x, p.y);
            if (g < wl + 1.0f) continue;
            glm::vec2 down(0.0f, 1.0f);
            const float m = slope_at(env.ground, p.x, p.y, &down);
            float drop = 0.0f;
            for (int k = 0; k < 8; ++k) {
                const glm::vec2 d(std::cos(0.7854f * float(k)), std::sin(0.7854f * float(k)));
                if (const float h = g - env.ground(p.x + 7.0f * d.x, p.y + 7.0f * d.y); h > drop) { drop = h; if (m < 0.7f) down = d; }
            }
            const bool brow = m < 0.7f && drop > 5.0f, slope = m >= 0.7f && m < 1.6f;
            if ((!brow || pick > 0.72f) && (!slope || pick > 0.55f)) continue;
            int piece; float s;
            if (brow) {
                piece = pick < 0.26f ? outcrop : pick < 0.42f ? crag : pick < 0.50f ? pile : big[size_t(pick * 100.0f) % 4];
                s = piece == outcrop ? 0.55f + 0.5f * size : piece == crag ? 0.75f + 0.6f * size : piece == pile ? 0.5f + 0.4f * size : 0.8f + 0.9f * size;
            } else {
                piece = pick < 0.20f ? crag : pick < 0.38f ? outcrop : big[size_t(pick * 100.0f) % 4];
                s = piece == crag ? 1.0f + 0.8f * size : 0.9f + 0.8f * size;
            }
            if (piece < 0) continue;
            const Piece& P = g_kit[size_t(piece)];
            const glm::vec2 c = p + down * (brow ? 1.6f : 0.0f);
            const float yaw = yaw_of(down) + turn, rad = 0.36f * s * std::max(P.bmax.x - P.bmin.x, P.bmax.z - P.bmin.z);
            float low = env.ground(c.x, c.y);
            for (int k = 0; k < 8; ++k) low = std::min(low, env.ground(c.x + rad * std::cos(0.7854f * float(k)), c.y + rad * std::sin(0.7854f * float(k))));
            const float y = std::max(low - s * P.bmin.y - 0.2f, env.ground(c.x, c.y) - 0.80f * s * P.bmax.y);
            if (y + s * P.bmin.y > low + 0.4f || y + s * P.bmax.y < env.ground(c.x, c.y) + 0.35f) continue;      // (its foot in the air, or all of it buried)
            if (add_fixed(env, piece, c, std::min(y, env.ground(c.x, c.y) - 0.15f * s * P.bmax.y), yaw, s, 8, 0)) ++(brow ? brows : ribs);
        }
    log::infof("[rocks] Gannet Rock: %d skerries, %d blocks in the surf, %d armour stones, %d on the brows, %d on the slopes", stacks, blocks, armour, brows, ribs);
}

void place(const Env& env) {
    g_placed = true;
    g_inst.clear();
    for (int& w : g_why) w = 0;
    if (g_kit.empty()) return;
    // VIBE_TEST_ROCKS=x,z: the whole kit in a row from there, along the hillside, fronts down the slope.
    if (const char* e = std::getenv("VIBE_TEST_ROCKS")) {
        float x = 0.0f, z = 0.0f;
        if (std::sscanf(e, "%f,%f", &x, &z) == 2)
            for (size_t i = 0; i < g_kit.size(); ++i) {
                // (along the contour, so that all of them stand at about one height on a hillside;
                //  each faces down the slope)
                const Piece& P = g_kit[i];
                glm::vec2 down;
                slope_at(env.ground, x, z, &down);
                const glm::vec2 along(-down.y, down.x);
                x += along.x * -P.bmin.x; z += along.y * -P.bmin.x;
                try_add(env, int(i), glm::vec2(x, z), yaw_of(down), 1.0f, 5, 0.0f, false);
                x += along.x * (P.bmax.x + 5.0f); z += along.y * (P.bmax.x + 5.0f);
            }
    }
    if (!std::getenv("VIBE_NO_RIVER_BLUFF")) lay_bluff(env);      // (VIBE_NO_RIVER_BLUFF=1: without the bluff below the race circuit)
    if (!std::getenv("VIBE_NO_LANE_FORMATIONS")) place_lanes(env);
    if (!std::getenv("VIBE_NO_CLIFF_FORMATIONS")) place_cliffs(env);
    if (!std::getenv("VIBE_NO_SEA_CLIFF")) place_coast(env);
    if (!std::getenv("VIBE_NO_WATER_ROCKS")) place_water_rocks(env);
    if (!std::getenv("VIBE_NO_RIVER_BOULDERS")) place_river_boulders(env);
    if (!std::getenv("VIBE_NO_RAPID_LEDGES")) place_rapid_ledges(env);
    if (!std::getenv("VIBE_NO_RIVER_BIG_ROCKS")) place_river_big_rocks(env);
    if (!std::getenv("VIBE_NO_STREAM_BOULDERS")) { place_stream_boulders(env); place_river_falls(env); }
    if (!std::getenv("VIBE_NO_WORN_ROCKS")) place_river_worn(env);
    if (!std::getenv("VIBE_NO_RIVER_BLOCKS")) { place_river_blocks(env); place_river_pools(env); }      // (VIBE_NO_RIVER_BLOCKS=1: without the sharp blocks along the rivers)
    place_castle_shore(env);
    if (!std::getenv("VIBE_NO_GANNET_ROCKS")) place_gannet(env);      // (VIBE_NO_GANNET_ROCKS=1: without its stacks, blocks and armour stone)
    place_shore(env);
    std::vector<BankSite> banks;
    survey_banks(env,banks);
    if (!std::getenv("VIBE_NO_SEA_ROCKS")) place_sea_rocks(env,banks);
    place_banks(banks,env);
    if (!std::getenv("VIBE_NO_GIANT_BOULDERS")) place_giants(env);
    place_bluff();
    // THE LAST WORD (2026-12-11): every formation as it finally stands is asked again - a placer moves or swaps a piece
    // after its own test (place_river_worn: a pile by the water becomes a whaleback up to 2.5 times as wide, in the same
    // place; the stream's boulders are lowered or turned after try_add) - and what reaches a road is taken out.
    // And one that ended up WHOLLY UNDER THE GROUND is taken out too (2026-12-29, the owner: "we don't have hidden objects under
    // terrain"; engine/buried.h): 178 of 5200 were, each with its collider, its place in the ray scene and its share of every frame.
    {
        size_t keep = 0, sunk = 0;
        const auto depth = [&](const glm::vec3& p) { return env.ground(p.x, p.z) - p.y; };
        for (size_t k = 0; k < g_inst.size(); ++k) {
            const Inst& in = g_inst[k];
            if (in.why != 5 && buried::wholly(depth, points_down(in.piece), transform(in))) {
                ++sunk;
                if (in.why >= 0 && in.why < 11) --g_why[in.why];
                continue;
            }
            glm::vec3 w(0.0f);
            if (in.why != 5 && in.why != 15 && !clear_of_roads(in, road_clear::kMargin, &w)) {      // (15: asked by its own measure, place_bluff)
                road_clear::count(road_clear::kFormations);
                if (road_clear::removed(road_clear::kFormations) <= 24)
                    log::infof("[rocks] on a road: formation %s (why %d) at (%.1f, %.1f, %.1f), its point (%.1f, %.1f, %.1f)%s", g_kit[size_t(in.piece)].name.c_str(), in.why,
                               double(in.pos.x), double(in.pos.y), double(in.pos.z), double(w.x), double(w.y), double(w.z), road_clear::keep() ? " (kept: VIBE_ROCKS_ON_ROADS)" : "");
                if (!road_clear::keep()) { if (in.why >= 0 && in.why < 11) --g_why[in.why]; continue; }
            }
            g_inst[keep++] = in;
        }
        g_inst.resize(keep);
        log::infof("[rocks] %zu left out: wholly under the ground", sunk);
    }
    log::infof("[rocks] %zu formations: %d at cuts beside a road, %d at the foot of a bank, %d beside a road, %d gates, %d on cliffs, %d in crag bands, %d of the sea cliff, %d in the test row",
               g_inst.size(), g_why[0], g_why[1], g_why[2], g_why[3], g_why[4], g_why[7], g_why[6], g_why[5]);
    log::infof("[rocks] %d in the water (the stream's steps and rapids, the river's banks)", g_why[8]);
    log::infof("[rocks] %d boulders along the river's banks", g_why[9]);
    if (std::getenv("VIBE_LOG_ROCKS")) {
        static const char* why[16] = { "cut", "foot", "roadside", "gate", "cliff", "test", "seacliff", "band", "water", "boulder", "shore", "wall", "sandstone", "bank", "giant", "bluff" };
        for (const Inst& in : g_inst)
            log::infof("[rocks] %-8s %-8s at (%.1f, %.1f, %.1f) yaw %.2f size %.2f: %.1f x %.1f m, %.1f m high", why[in.why], g_kit[size_t(in.piece)].name.c_str(),
                       double(in.pos.x), double(in.pos.y), double(in.pos.z), double(in.yaw), double(in.scale),
                       double(in.hi.x - in.lo.x), double(in.hi.z - in.lo.z), double(in.hi.y - in.pos.y));
    }
}

// The triangles a piece collides with: its middle level of detail (a few centimetres from the
// drawn one near by), in the piece's own axes, three corners each.
void collision_triangles(int piece, std::vector<glm::vec3>& out) {
    out.clear();
    if (piece < 0 || size_t(piece) >= g_kit.size()) return;
    const game::LevelMesh m = g_kit[size_t(piece)].lod[kCollisionLevel].whole();
    out.reserve(m.idx.size());
    for (size_t k = 0; k + 2 < m.idx.size(); k += 3)
        for (int c = 0; c < 3; ++c) out.push_back(m.verts[m.idx[k + size_t(c)]].p);
}

void collision_mesh(const Inst& in, tricol::Mesh& out) {
    out = tricol::Mesh{};
    if (in.piece < 0 || size_t(in.piece) >= g_kit.size()) return;
    const game::LevelMesh m = g_kit[size_t(in.piece)].lod[kCollisionLevel].whole();
    const glm::mat4 M = transform(in);
    std::vector<glm::vec3> w(m.verts.size());
    for (size_t i = 0; i < m.verts.size(); ++i) w[i] = glm::vec3(M * glm::vec4(m.verts[i].p, 1.0f));
    out.v.reserve(m.idx.size()); out.n.reserve(m.idx.size() / 3);
    for (size_t k = 0; k + 2 < m.idx.size(); k += 3) out.add(w[m.idx[k]], w[m.idx[k + 1]], w[m.idx[k + 2]]);
    out.build(2.0f);
}

}  // namespace vibe::rockf
