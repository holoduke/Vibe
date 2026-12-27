#pragma once
// THE POLICE STATION'S CARS AND PEOPLE - what is made of the place's ANCHORS (2026-12-13; engine/police_station.h has
// the names, levels/city/places/police_station/police.col the points). No engine types (tests/test_station_play.cpp
// "[station_play]"); the driving is npc_station.cpp (World::set_police_station), the game's side vk_engine/npc_world.cpp.
//
//   THE WAYS (plan). Lines of points along the middle of the lane, the way they are driven, corners rounded:
//     in    entry_in -> along the spine -> left through the car park's gateway (yard_gate_in) -> yard_lane_in
//     out   yard_lane_out -> yard_gate_out -> right on to the spine's other lane -> entry_out
//     way_into(bay)      `in`, on along the car park's lane to abreast of the bay, a quarter turn, nose first into it
//     way_back(bay)      BACKWARDS out of the bay (the rear axle's line): straight back, then an eighth of a turn, so
//                        that the car ends beside the lanes with its nose coming round toward the gate
//     way_out(from)      from where that left it over to the way-out lane and `out`
//   THE BAYS (Bays): police_bay_0..9 and garage_bay_0..2; one car a bay (take / give / owner) - a bay is asked for
//   before a car sets out for it and given back when it has left the plot.
//   THE PEOPLE (site_text): the place's NPC site in the sites' own grammar (npc.cpp parse), made of the anchors: the
//   booking officer behind the desk, officers on their rounds between the door, the desk, the cells' door and the car
//   park, the prison's guards at its gate, its block and its yard, inmates in the yard and in their cells, visitors.
#include "engine/police_station.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::npc::station {

using Anchor = police_station::Anchor;

constexpr float kTurnR = 6.5f;          // m: a corner of the ways is rounded to this
constexpr float kBackR = 5.5f;          // m: the quarter turn backwards out of a bay
constexpr float kRearAxle = 1.35f;      // m: the rear axle behind the car's middle (npc: kWheelbase / 2)
constexpr float kBackDiag = 3.8f;       // m: backwards on along the diagonal, the turn's own length in it
constexpr float kLaneClear = 3.3f;      // m: beside the lane in, clear of a car that drives it

struct Bay { glm::vec3 p{0.0f}; float yaw = 0.0f; bool garage = false; };
inline glm::vec2 fwd_of(float yaw) { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
inline glm::vec3 v3(glm::vec2 p, float y) { return glm::vec3(p.x, y, p.y); }
inline glm::vec2 v2(glm::vec3 p) { return glm::vec2(p.x, p.z); }

// Where two lines meet (p + a t, q + b u); false: parallel.
inline bool meet(glm::vec2 p, glm::vec2 a, glm::vec2 q, glm::vec2 b, glm::vec2& out) {
    const float den = a.x * b.y - a.y * b.x;
    if (std::abs(den) < 1e-5f) return false;
    const float t = ((q.x - p.x) * b.y - (q.y - p.y) * b.x) / den;
    out = p + a * t;
    return true;
}

// A line of points with its corners rounded to arcs of radius r (less where a leg is short), a point every ~0.6 m of arc.
inline std::vector<glm::vec3> rounded(const std::vector<glm::vec3>& p, float r) {
    if (p.size() < 3) return p;
    std::vector<glm::vec3> out; out.push_back(p.front());
    float used = 0.0f;                                    // (of the leg before this corner: the last corner's tangent)
    for (size_t i = 1; i + 1 < p.size(); ++i) {
        const glm::vec2 a = v2(p[i - 1]), b = v2(p[i]), c = v2(p[i + 1]);
        const float la = glm::distance(a, b), lc = glm::distance(b, c);
        if (la < 1e-3f || lc < 1e-3f) continue;
        const glm::vec2 d0 = (b - a) / la, d1 = (c - b) / lc;
        const float cosang = std::clamp(glm::dot(d0, d1), -1.0f, 1.0f), ang = std::acos(cosang);
        if (ang < 0.05f) { out.push_back(p[i]); used = 0.0f; continue; }
        // (the tangent length of an arc of radius r in this corner: what the leg before has left, half the leg after - all of it at the end)
        const float tl = std::min({ r * std::tan(0.5f * ang), la - used, i + 2 < p.size() ? 0.5f * lc : lc });
        used = tl;
        const float rr = tl / std::tan(0.5f * ang);
        const glm::vec2 s = b - d0 * tl, e = b + d1 * tl;
        const float side = d0.x * d1.y - d0.y * d1.x > 0.0f ? 1.0f : -1.0f;
        const glm::vec2 centre = s + glm::vec2(-d0.y, d0.x) * (side * rr);
        const int n = std::max(2, int(std::ceil(rr * ang / 0.6f)));
        const float a0 = std::atan2(s.y - centre.y, s.x - centre.x);
        for (int k = 0; k <= n; ++k) {
            const float t = float(k) / float(n), aa = a0 + side * ang * t;
            const glm::vec2 q = k == n ? e : centre + glm::vec2(std::cos(aa), std::sin(aa)) * rr;
            out.push_back(v3(q, glm::mix(p[i].y, p[i].y, t)));
        }
    }
    out.push_back(p.back());
    return out;
}
inline float length_of(const std::vector<glm::vec3>& p) { float L = 0.0f; for (size_t i = 1; i < p.size(); ++i) L += glm::distance(p[i - 1], p[i]); return L; }

struct Plan {
    bool ok = false;
    std::vector<Bay> bays;                      // police_bay_0.. first, then garage_bay_0..
    std::vector<glm::vec3> in, out;             // (corners not yet rounded: way_into / way_out round them)
    glm::vec3 road_end{0.0f};                   // between entry_in and entry_out: where the public road ends
    glm::vec2 lane_in_p{0.0f}, lane_in_d{0.0f, -1.0f}, lane_out_p{0.0f}, lane_out_d{0.0f, 1.0f};      // the car park's two lanes
    float y = 0.0f;
};

inline Plan plan(const std::vector<Anchor>& A) {
    Plan P;
    const auto get = [&](const char* n) { return police_station::find(A, n); };
    const Anchor *ei = get("entry_in"), *eo = get("entry_out"), *s0 = get("spine_station"), *s1 = get("spine_prison"),
                 *gi = get("yard_gate_in"), *go = get("yard_gate_out"), *li = get("yard_lane_in"), *lo = get("yard_lane_out");
    if (!ei || !eo || !s0 || !s1 || !gi || !go || !li || !lo) return P;
    for (int i = 0; i < 64; ++i) { const Anchor* b = get(police_station::numbered("police_bay", i).c_str()); if (!b) break; P.bays.push_back({ b->p, b->yaw, false }); }
    for (int i = 0; i < 64; ++i) { const Anchor* b = get(police_station::numbered("garage_bay", i).c_str()); if (!b) break; P.bays.push_back({ b->p, b->yaw, true }); }
    if (P.bays.empty()) return P;
    P.y = ei->p.y;
    P.road_end = 0.5f * (ei->p + eo->p);
    P.lane_in_p = v2(gi->p); P.lane_in_d = glm::normalize(v2(li->p) - v2(gi->p));
    P.lane_out_p = v2(lo->p); P.lane_out_d = glm::normalize(v2(go->p) - v2(lo->p));
    // (the corner off the spine into the gateway, and the one out of it on to the spine's other lane)
    glm::vec2 c_in, c_out;
    if (!meet(v2(ei->p), ei->fwd(), v2(gi->p), P.lane_in_d, c_in) || !meet(v2(eo->p), eo->fwd(), v2(go->p), P.lane_out_d, c_out)) return P;
    P.in = { ei->p, s0->p, s1->p, v3(c_in, P.y), gi->p, li->p };
    P.out = { lo->p, go->p, v3(c_out, P.y), eo->p };
    P.ok = true;
    return P;
}

// What World::set_police_station is given: the plan, and how many police cars are made standing in its bays.
struct Setup { Plan plan; int cars = 4; };

// Into that bay, nose first, from the public road's end: its last point is the bay's middle.
inline std::vector<glm::vec3> way_into(const Plan& P, int bay) {
    std::vector<glm::vec3> w = P.in;
    if (!P.ok || bay < 0 || size_t(bay) >= P.bays.size()) return {};
    const Bay& b = P.bays[size_t(bay)];
    glm::vec2 x;
    if (!meet(P.lane_in_p, P.lane_in_d, v2(b.p), fwd_of(b.yaw), x)) return {};
    if (glm::dot(x - v2(w.back()), P.lane_in_d) < 1.0f) w.pop_back();      // (abreast of the bay before the lane's own end: straight from the gateway)
    w.push_back(v3(x, P.y));
    w.push_back(b.p);
    return rounded(w, kTurnR);
}

// Backwards out of that bay: the line its REAR AXLE's middle follows, from where that is in the bay - straight back
// along the bay's own line, then an eighth of a turn away from the gate (the car's nose comes round toward it). It ends
// beside the way-out lane (`lat` metres left of it, the way that is driven): clear of the lane in when the bay lies
// beyond that. The same room north of every bay: 3.5 m (the car park's fence is 6.6 m from its first bay).
inline std::vector<glm::vec3> way_back(const Plan& P, int bay) {
    if (!P.ok || bay < 0 || size_t(bay) >= P.bays.size()) return {};
    const Bay& b = P.bays[size_t(bay)];
    const glm::vec2 e = -fwd_of(b.yaw), n = -P.lane_out_d, g = glm::normalize(e + n);
    const glm::vec2 L(P.lane_out_d.y, -P.lane_out_d.x);                        // left of the way-out lane
    const auto lat_of = [&](glm::vec2 p) { return glm::dot(p - P.lane_out_p, L); };
    const float lat_b = lat_of(v2(b.p)), lat_in = lat_of(P.lane_in_p);
    const bool beyond_in = lat_in > 0.0f ? lat_b > lat_in : lat_b < lat_in;     // (the lane in lies between the way out and the bay)
    const float want = beyond_in ? lat_in + (lat_in > 0.0f ? 1.0f : -1.0f) * (kLaneClear + 0.95f) : (lat_in > 0.0f ? 2.8f : -2.8f);
    const float el = glm::dot(e, L);
    if (std::abs(el) < 0.3f) return {};
    const float s = (want - glm::dot(g, L) * (kBackDiag - kRearAxle) - lat_b) / el;
    if (s < kRearAxle + 2.0f) return {};
    const glm::vec2 corner = v2(b.p) + e * s, r0 = v2(b.p) + e * kRearAxle;
    return rounded({ v3(r0, b.p.y), v3(corner, b.p.y), v3(corner + g * kBackDiag, b.p.y) }, kBackR);
}

// From where the backing left it (`pos`: the car's middle; `yaw`: the way it stands) over to the way-out lane and on
// to the public road's end.
inline std::vector<glm::vec3> way_out(const Plan& P, glm::vec3 pos, float yaw) {
    if (!P.ok) return {};
    std::vector<glm::vec3> w; w.push_back(pos);
    const glm::vec2 d = P.lane_out_d, L(d.y, -d.x);
    const glm::vec2 a = v2(pos) + fwd_of(yaw) * 4.2f;
    w.push_back(v3(a, pos.y));
    const float along = glm::dot(a - P.lane_out_p, d) + std::max(2.0f * std::abs(glm::dot(a - P.lane_out_p, L)), 6.0f);
    w.push_back(v3(P.lane_out_p + d * along, pos.y));
    for (size_t i = 0; i < P.out.size(); ++i) {
        if (i + 1 < P.out.size() && glm::dot(v2(P.out[i]) - P.lane_out_p, d) <= along + 1.0f) continue;      // (a point of the lane it has passed already)
        w.push_back(P.out[i]);
    }
    return rounded(w, kTurnR);
}

// ONE CAR A BAY.
struct Bays {
    std::vector<int> owner;                                    // per bay: the car that has it (-1: free)
    void resize(size_t n) { owner.assign(n, -1); }
    int  of(int car) const { for (size_t i = 0; i < owner.size(); ++i) if (owner[i] == car) return int(i); return -1; }
    // A free bay for that car (the one it has already, if any): the open bays first, lowest number - `garage` first when asked.
    int  take(int car, const std::vector<Bay>& bays, bool garage_first = false) {
        if (const int have = of(car); have >= 0) return have;
        for (int pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < owner.size() && i < bays.size(); ++i)
                if (owner[i] < 0 && (bays[i].garage == garage_first) == (pass == 0)) { owner[i] = car; return int(i); }
        return -1;
    }
    void give(int car) { for (int& o : owner) if (o == car) o = -1; }
    int  taken() const { int n = 0; for (int o : owner) n += o >= 0 ? 1 : 0; return n; }
    bool sane() const { for (size_t i = 0; i < owner.size(); ++i) for (size_t j = i + 1; j < owner.size(); ++j) if (owner[i] >= 0 && owner[i] == owner[j]) return false; return true; }
};

// THE SHIFTS: how long a car patrols before it drives home, and how long it stands in its bay - by its number, so that
// they do not all come and go together (and the same on every run).
inline float patrol_s(int car) { return 300.0f + float((uint32_t(car) * 2654435761u >> 20) % 240u); }
inline float rest_s(int car) { return 200.0f + float((uint32_t(car) * 2246822519u >> 20) % 220u); }

// THE PLACE'S PEOPLE, as a site file's text in the place's own frame (`A` parsed with base 0). The kinds (npc.cpp):
//   cop_desk   the booking officer's place behind the desk          cop_walk   where an officer on his rounds stops
//   cop_post   a prison guard's post                                inmate     a place in the exercise yard
//   inmate_cell  in a cell of the block (cells kPrisonPlayerCells.. - the first ones are the players')
//   watch      where a visitor waits
inline std::string site_text(const std::vector<Anchor>& A, int player_cells = 2) {
    std::string t = "# the police station's people (npc/station_fleet.h site_text: made of the place's anchors - do not edit)\n";
    char b[200];
    const auto get = [&](const std::string& n) { return police_station::find(A, n); };
    std::vector<std::string> nodes;
    const auto node = [&](const char* name, glm::vec3 p) { std::snprintf(b, sizeof(b), "node %s %.3f %.3f %.3f\n", name, double(p.x), double(p.y), double(p.z)); t += b; nodes.push_back(name); };
    const auto link = [&](const char* a, const char* c) {
        if (std::find(nodes.begin(), nodes.end(), a) == nodes.end() || std::find(nodes.begin(), nodes.end(), c) == nodes.end()) return;
        std::snprintf(b, sizeof(b), "link %s %s\n", a, c); t += b; };
    const auto spot = [&](const char* kind, glm::vec3 p, float yaw) { std::snprintf(b, sizeof(b), "spot %s %.3f %.3f %.3f %.4f\n", kind, double(p.x), double(p.y), double(p.z), double(yaw)); t += b; };
    const auto ahead = [](const Anchor& a, float m, float right = 0.0f) { const glm::vec2 f = a.fwd(); return a.p + glm::vec3(f.x * m - f.y * right, 0.0f, f.y * m + f.x * right); };
    // ---- the graph: the anchors people walk between, as nodes; the plain ways as links (the navmesh has the real ones)
    static const char* kNodes[] = { "station_release", "station_door", "station_lobby", "booking_desk", "station_cells_door", "visitor_strip", "spine_station",
        "spine_prison", "spine_yard", "yard_gate_in", "yard_lane_in", "prison_gate", "prison_sally", "prison_gate_inner", "prison_block_door",
        "prison_block_lobby", "prison_yard_gate", "prison_yard", "prison_visitors_door", "release" };
    for (const char* n : kNodes) if (const Anchor* a = get(n)) node(n, a->p);
    static const char* kLinks[][2] = { { "station_release", "station_door" }, { "station_door", "station_lobby" }, { "station_lobby", "booking_desk" },
        { "station_lobby", "station_cells_door" }, { "station_release", "visitor_strip" }, { "station_release", "spine_station" }, { "visitor_strip", "spine_station" },
        { "spine_station", "spine_prison" }, { "spine_prison", "spine_yard" }, { "spine_yard", "yard_gate_in" }, { "yard_gate_in", "yard_lane_in" },
        { "spine_prison", "prison_gate" }, { "spine_prison", "release" }, { "release", "prison_visitors_door" },
        { "prison_sally", "prison_gate_inner" }, { "prison_gate_inner", "prison_block_door" }, { "prison_block_door", "prison_block_lobby" },
        { "prison_gate_inner", "prison_yard_gate" }, { "prison_yard_gate", "prison_yard" } };
    for (const auto& l : kLinks) link(l[0], l[1]);
    // ---- the station: the booking officer; where the officers on their rounds stop
    if (const Anchor* a = get("booking_officer")) spot("cop_desk", a->p, a->yaw);
    if (const Anchor* a = get("station_door")) spot("cop_walk", ahead(*a, -1.2f, 1.6f), a->yaw + 3.1416f);
    if (const Anchor* a = get("station_lobby")) spot("cop_walk", ahead(*a, 0.3f, -1.5f), a->yaw);
    if (const Anchor* a = get("booking_desk")) spot("cop_walk", ahead(*a, -0.9f, 1.1f), a->yaw);
    if (const Anchor* a = get("station_cells_door")) spot("cop_walk", ahead(*a, -0.6f), a->yaw);
    if (const Anchor* a = get("yard_lane_in")) { spot("cop_walk", ahead(*a, 2.0f, 5.0f), a->yaw + 1.5708f); spot("cop_walk", ahead(*a, 10.0f, 4.0f), a->yaw - 1.5708f); }
    if (const Anchor* a = get("station_release")) spot("cop_walk", ahead(*a, 1.5f, 2.5f), a->yaw);
    // ---- the prison: a guard before the vehicle lock, one at the block's door, one by the yard's gate
    if (const Anchor* a = get("prison_gate")) spot("cop_post", ahead(*a, -2.35f, 2.6f), a->yaw + 3.1416f);
    if (const Anchor* a = get("prison_block_door")) spot("cop_post", ahead(*a, -1.5f, 1.8f), a->yaw + 3.1416f);
    if (const Anchor* a = get("prison_yard_gate")) spot("cop_post", ahead(*a, -2.0f, 1.5f), a->yaw);
    // ---- the inmates: in the yard (round the court's middle), and in the block's cells that are not the players'
    if (const Anchor* a = get("prison_yard")) {
        static const float kYard[6][3] = { { 0.0f, 0.0f, 0.0f }, { 3.5f, 2.0f, 2.2f }, { -3.0f, 3.0f, -1.0f }, { 5.0f, -3.0f, 3.6f }, { -5.5f, -2.5f, 0.6f }, { 1.0f, -5.0f, -2.4f } };
        for (const auto& o : kYard) spot("inmate", ahead(*a, o[0], o[1]), a->yaw + o[2]);
        // Free exercise pads just inside the east side of the court.
        for (float m : {9.f,5.f}) spot("inmate_gym", ahead(*a,m,6.45f),a->yaw+1.5708f);
    }
    for (int i = player_cells; i < 64; ++i) {
        const Anchor* a = get(police_station::numbered("prison_cell", i));
        if (!a) break;
        spot("inmate_cell", a->p, a->yaw);
    }
    // ---- visitors: before the prison's visitors' door, in the station's lobby, on the plaza
    if (const Anchor* a = get("prison_visitors_door")) spot("watch", ahead(*a, -0.8f, 0.9f), a->yaw);
    if (const Anchor* a = get("station_lobby")) spot("watch", ahead(*a, 1.2f, 1.6f), a->yaw);
    if (const Anchor* a = get("station_release")) spot("watch", ahead(*a, 3.0f, -2.0f), a->yaw + 3.1416f);
    return t;
}

}  // namespace vibe::npc::station
