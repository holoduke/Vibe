#pragma once
// THE DANCE FLOOR'S LIFE (2026-12-22, the owner: "much more variation in dancing people - rotating, walking, looking at each other,
// smiling; not robots", "show people in groups too"). Plain logic; levels/city/code/party_centre.cpp steps it while the eye is in the club and
// makes the views from it. Tests: tests/test_party_floor.cpp [party][floor]. All in the plot's plan (x, z), metres.
//
//   THE GROUPS   the rig's `dance` people are dealt into twos, threes, fours, fives and a few on their own; each group has a middle and
//                its people stand round it, closer for two than for five. The middles are pushed apart until no ring meets another.
//   A GOAL       where somebody wants to stand, which way to face and whom to look at now - from the beat, nothing remembered: most of
//                the time his place in the ring, facing the others; the ring turns a place on every 64 beats; now and then two face
//                each other, one goes into the middle and the rest clap, the whole group turns to the booth, somebody spins round,
//                walks to the bar and comes back with a glass, or joins the next group for a while.
//   THE STEP     a body follows its goal: a small shift while dancing, a walk when it is further off; round others, round the columns,
//                and out of the way of the player.
//   THE MOVES    kMoves; which one is by the light show's part (Energy) and the person's own phrase of 16 beats. Hands go up only at a
//                drop, a third of the floor (2026-12-09, the owner: "many NPCs are waving with their arms or pointing in the air").
#include "engine/party_centre.h"

namespace vibe::party {

// ------------------------------------------------------------------ the moves
enum class Kind : uint8_t { Calm, Groove, Hard, Hands, Spin, Clap, Drink, Trance, Techno, Jump };
struct Move { const char* clip; int beats; Kind kind; };
constexpr Move kMoves[] = {
    // (dancer_*, 2026-12-31: real dancers' steps, eight beats each, danced to 110 .. 135 beats a minute - tools/anim/dance_takes.py - in place of the loops made from text)
    { "kimodo_party_club_sway", 8, Kind::Calm }, { "dancer_house_easy", 8, Kind::Calm }, { "dancer_house_walk", 8, Kind::Calm }, { "dancer_hips", 8, Kind::Calm },
    { "kimodo_party_club_groove", 20, Kind::Groove }, { "kimodo_party_club_snap", 13, Kind::Groove }, { "dancer_house_side", 8, Kind::Groove }, { "dancer_sway", 8, Kind::Groove },
    { "dancer_side", 8, Kind::Groove }, { "dancer_cross", 8, Kind::Groove }, { "dancer_bounce", 8, Kind::Groove },
    { "kimodo_party_club_bounce", 19, Kind::Hard }, { "kimodo_party_club_shuffle", 7, Kind::Hard }, { "kimodo_party_club_stomp", 21, Kind::Hard }, { "dancer_swing", 8, Kind::Hard },
    { "dancer_knee", 8, Kind::Hard }, { "dancer_lunge", 8, Kind::Hard }, { "dancer_wide", 8, Kind::Hard },
    { "dance_jump_hands", 4, Kind::Hands }, { "dance_clap_overhead", 4, Kind::Hands }, { "dance_disco_point", 4, Kind::Hands }, { "dance_wave_sway", 4, Kind::Hands },
    { "dance_spin", 4, Kind::Spin }, { "dance_side_clap", 8, Kind::Clap }, { "dance_drink_bounce", 4, Kind::Drink },
    // THE TECHNO HOURS' (2026-12-23, the owner: "dance moves much more techno style"): made with feet, hips and hands given on every beat, so that a
    // foot comes down on the kick (tools/anim/kimodo_techno.py); two takes of each
    { "kimodo_party_tech_trance_a", 16, Kind::Trance }, { "kimodo_party_tech_trance_b", 16, Kind::Trance }, { "kimodo_party_tech_side_a", 16, Kind::Techno }, { "kimodo_party_tech_side_b", 16, Kind::Techno },
    { "kimodo_party_tech_stomp_a", 16, Kind::Techno }, { "kimodo_party_tech_stomp_b", 16, Kind::Techno }, { "kimodo_party_tech_running_a", 16, Kind::Techno }, { "kimodo_party_tech_running_b", 16, Kind::Techno },
    { "kimodo_party_tech_pound_a", 16, Kind::Techno }, { "kimodo_party_tech_pound_b", 16, Kind::Techno }, { "kimodo_party_tech_kick_a", 16, Kind::Techno }, { "kimodo_party_tech_kick_b", 16, Kind::Techno },
    { "kimodo_party_tech_low_a", 16, Kind::Techno }, { "kimodo_party_tech_low_b", 16, Kind::Techno }, { "kimodo_party_tech_jump_a", 16, Kind::Jump }, { "kimodo_party_tech_jump_b", 16, Kind::Jump } };
constexpr int kMoveN = int(sizeof(kMoves) / sizeof(kMoves[0]));
enum class Energy : uint8_t { Low, Groove, High, Drop };
constexpr double kPhrase = 16.0;
inline double own_beat(uint32_t who) { return 4.0 * std::floor(double(hash01(who, 101u)) * 4.0) + 160.0; }      // (his phrases start on a bar of his own)
inline int pick(Kind k, float h) {
    int n = 0; for (const Move& m : kMoves) if (m.kind == k) ++n;
    int at = std::min(int(h * float(n)), n - 1);
    for (int i = 0; i < kMoveN; ++i) if (kMoves[i].kind == k && at-- == 0) return i;
    return 0;
}
inline int move_of(uint32_t who, double beats, Energy e, bool techno = false) {
    const uint32_t ph = uint32_t(long(std::floor((beats + own_beat(who)) / kPhrase)) & 0xFFFF);
    const float h = hash01(who * 131u + ph, 102u), g = hash01(who * 131u + ph, 103u);
    if (techno) switch (e) {
    case Energy::Low: return pick(h < 0.70f ? Kind::Trance : h < 0.85f ? Kind::Calm : Kind::Techno, g);
    case Energy::Groove: return pick(h < 0.16f ? Kind::Trance : h < 0.22f ? Kind::Groove : Kind::Techno, g);
    case Energy::High: return pick(h < 0.05f ? Kind::Trance : h < 0.97f ? Kind::Techno : Kind::Spin, g);
    default: return pick(h < 0.40f ? Kind::Jump : Kind::Techno, g);
    }
    switch (e) {
    case Energy::Low: return pick(h < 0.72f ? Kind::Calm : Kind::Groove, g);
    case Energy::Groove: return pick(h < 0.20f ? Kind::Calm : h < 0.78f ? Kind::Groove : Kind::Hard, g);
    case Energy::High: return pick(h < 0.06f ? Kind::Calm : h < 0.42f ? Kind::Groove : h < 0.93f ? Kind::Hard : Kind::Spin, g);
    default: return pick(h < 0.34f ? Kind::Hands : Kind::Hard, g);
    }
}
// How far through its loop (0..1) a move is on this beat, a hair late or early by the person.
inline float move_share(int move, uint32_t who, double beats) {
    const double span = double(kMoves[move].beats) * (kMoves[move].beats <= 4 ? 2.0 : 1.0);      // (the shared clips were cooked two beats to the second: at a club's pace half time)
    const double at = (beats + 0.07 * double(hash01(who, 63u) - 0.5f) + 4.0 * std::floor(double(hash01(who, 64u)) * 4.0)) / span;
    return float(at - std::floor(at));
}
// (into one float for View::act_t and back: the move, played left for right, how far)
inline float pack_move(int move, bool mirror, float share) { return float(move * 2 + (mirror ? 1 : 0)) + std::clamp(share, 0.0f, 0.999f); }
inline int packed_move(float v) { return std::clamp(int(v) / 2, 0, kMoveN - 1); }
inline bool packed_mirror(float v) { return int(v) & 1; }
inline float packed_share(float v) { return v - std::floor(v); }

// ------------------------------------------------------------------ the floor
enum class Doing : uint8_t { Dance, Clap, Bar, Drink };
struct Goal { glm::vec2 at{ 0.0f }; float yaw = 0.0f, spin = 0.0f; int look = -1; Doing doing = Doing::Dance; };      // look: a body of the floor, -1 the booth, -2 where he faces
inline float yaw_to(glm::vec2 d) { return std::atan2(d.x, -d.y); }
inline float wrap(float a) { return a - 6.2831853f * std::floor((a + 3.14159265f) / 6.2831853f); }

struct Floor {
    struct Group { glm::vec2 at{ 0.0f }; int first = 0, n = 1; };
    struct Body { int cast = 0, group = 0, slot = 0; glm::vec2 at{ 0.0f }, v{ 0.0f }; float yaw = 0.0f; bool walks = false; Goal goal; float go = 0.0f, stuck = 0.0f, rest = 0.0f; };      // go: how fast he really gets on (m/s); stuck: how long he has walked without; rest: seconds he stays where he is after that
    std::vector<Group> groups; std::vector<Body> body;
    std::vector<glm::vec3> block;                       // (x, z, radius) that nobody walks through: columns, who stands beside the floor
    glm::vec2 lo{ 0.0f }, hi{ 0.0f }, booth{ 0.0f };
    glm::vec2 room_lo{ -1e9f }, room_hi{ 1e9f };        // nobody goes outside this (the walls, the stage)
    glm::vec2 bar_lo{ 0.0f }, bar_hi{ 0.0f };           // the line people stand on at the bar
    static float ring(int n) { return n <= 1 ? 0.0f : 0.30f + 0.14f * float(n); }

    static Floor make(const Rig& rig) {
        Floor f; std::vector<int> who;
        f.lo = glm::vec2(1e9f); f.hi = glm::vec2(-1e9f);
        for (int i = 0; i < int(rig.cast.size()); ++i) {
            const Cast& c = rig.cast[size_t(i)]; const glm::vec2 p(c.at.x, c.at.z);
            if (c.role == Role::Dance) { who.push_back(i); f.lo = glm::min(f.lo, p); f.hi = glm::max(f.hi, p); }
            else if (c.role == Role::Sway) f.block.push_back(glm::vec3(p, 0.35f));
            else if (c.role == Role::Dj) f.booth = p;
        }
        if (who.empty()) return f;
        static constexpr int size[] = { 3, 2, 4, 1, 3, 5, 2, 3, 4, 1, 2 };
        for (size_t k = 0, g = 0; k < who.size(); ++g) {
            Group G; G.first = int(k); G.n = std::min(size[g % 11], int(who.size() - k));
            G.at = glm::mix(f.lo, f.hi, glm::vec2(0.08f + 0.84f * hash01(uint32_t(g), 111u), 0.08f + 0.84f * hash01(uint32_t(g), 112u)));
            for (int s = 0; s < G.n; ++s, ++k) { Body b; b.cast = who[k]; b.group = int(f.groups.size()); b.slot = s; f.body.push_back(b); }
            f.groups.push_back(G);
        }
        for (int it = 0; it < 400; ++it)                // (apart, and in from the edge)
            for (size_t a = 0; a < f.groups.size(); ++a) {
                Group& A = f.groups[a]; const float ra = ring(A.n);
                for (size_t b = a + 1; b < f.groups.size(); ++b) {
                    Group& B = f.groups[b]; glm::vec2 d = B.at - A.at; float l = glm::length(d); const float min = ra + ring(B.n) + 0.86f;
                    if (l >= min) continue;
                    if (l < 1e-3f) { d = glm::vec2(1.0f, 0.3f * float(b)); l = glm::length(d); }
                    d *= 0.25f * (min - l) / l; A.at -= d; B.at += d;
                }
                A.at = glm::clamp(A.at, f.lo + 0.6f * ra, f.hi - 0.6f * ra);
            }
        return f;
    }

    Goal goal_of(int i, double beats, Energy e) const {
        const Body& b = body[size_t(i)]; const Group& G = groups[size_t(b.group)]; const uint32_t w = uint32_t(b.cast), gw = uint32_t(b.group) + 500u;
        const auto slot_at = [&](int slot, double R) {
            const double k = beats / 64.0 + double(hash01(gw, 113u)), whole = std::floor(k), on = double(ease(0.86f, 1.0f, float(k - whole)));      // (the ring turns a place on)
            const double a = 6.283185307 * (double(slot) + (whole + on) * (b.group % 2 ? 1.0 : -1.0)) / double(std::max(G.n, 1)) + 6.283185307 * double(hash01(gw, 114u)) + 0.35 * std::sin(beats * 0.0981747 + double(b.group));
            return G.at + glm::vec2(float(std::cos(a) * R), float(std::sin(a) * R));
        };
        const double R = double(ring(G.n)) * (1.0 + 0.10 * std::sin(beats * 0.3926991 + 1.7 * double(b.group)));
        Goal g; g.at = slot_at(b.slot, R);
        glm::vec2 face = G.n > 1 ? G.at - g.at : booth - g.at;
        const double own = beats + own_beat(w), in16 = own - kPhrase * std::floor(own / kPhrase), gb = beats + own_beat(gw) * 2.0, in32 = gb - 32.0 * std::floor(gb / 32.0);
        const uint32_t p16 = uint32_t(long(std::floor(own / kPhrase)) & 0xFFFF), p32 = uint32_t(long(std::floor(gb / 32.0)) & 0xFFFF);
        const float mode = hash01(gw * 977u + p32, 115u);
        // whom he looks at: another of the group for eight beats, then the next
        if (G.n > 1) { const uint32_t p8 = uint32_t(long(std::floor(own / 8.0)) & 0xFFFF); const int o = 1 + int(hash01(w * 61u + p8, 116u) * float(G.n - 1)); g.look = G.first + (b.slot + std::min(o, G.n - 1)) % G.n; }
        if (G.n > 1 && G.n % 2 == 0 && mode < 0.30f) { const int o = b.slot ^ 1; g.look = G.first + o; face = slot_at(o, R) - g.at; }                      // two and two
        else if (G.n >= 3 && mode < 0.52f && in32 > 3.0 && in32 < 27.0) {                                                                                      // one in the middle, the rest clap
            const int star = int(hash01(gw * 977u + p32, 117u) * float(G.n)) % G.n;
            if (b.slot == star) { g.at = G.at; g.spin = 6.2831853f * float(in32 / 12.0); }
            else { g.look = G.first + star; g.doing = Doing::Clap; g.at = slot_at(b.slot, R * 1.18); }
        } else if (mode > (e == Energy::Drop ? 0.55f : 0.86f)) { face = booth - g.at; g.look = -1; }                                                          // all to the booth
        if (G.n == 1) { const double a = own * 0.0490874; g.at = G.at + 0.40f * glm::vec2(float(std::cos(a)), float(std::sin(a))); g.look = hash01(w * 61u + p16, 118u) < 0.5f ? -1 : -2; face = glm::vec2(float(std::sin(a * 0.7)), float(-std::cos(a * 0.7))); }
        g.yaw = yaw_to(face) + 0.38f * float(std::sin(own * 0.7853982 + 6.28 * double(hash01(w, 119u)))) + 0.30f * (hash01(w * 7u + p16, 120u) - 0.5f);
        if (g.doing == Doing::Dance && hash01(w * 7u + p16, 121u) < 0.20f) g.spin += (hash01(w * 7u + p16, 122u) < 0.5f ? 1.0f : -1.0f) * 6.2831853f * ease(8.0f, 11.0f, float(in16));      // round once
        // away for 64 beats: to the bar (and a glass in the hand for the 64 after), or to another group
        const double o64 = beats + 64.0 * double(hash01(w, 123u)) + 640.0; const long s64 = long(std::floor(o64 / 64.0));
        const auto trip = [&](long s) { return hash01(w * 389u + uint32_t(s & 0xFFFF), 124u); };
        if (trip(s64) < 0.07f && bar_hi.y > bar_lo.y) {
            g.at = glm::mix(bar_lo, bar_hi, glm::vec2(hash01(w, 125u), (float(i) + 0.5f) / float(body.size()))); g.yaw = yaw_to(glm::vec2(-1.0f, 0.12f)); g.spin = 0.0f; g.look = -2; g.doing = Doing::Bar;
        } else if (trip(s64) > 0.90f && groups.size() > 1) {
            const size_t o = (size_t(b.group) + 1 + size_t(hash01(w * 389u + uint32_t(s64 & 0xFFFF), 126u) * float(groups.size() - 1))) % groups.size(); const Group& O = groups[o];
            const float a = 6.2831853f * hash01(w * 389u + uint32_t(s64 & 0xFFFF), 127u);
            g.at = glm::clamp(O.at + (ring(O.n) + 0.50f) * glm::vec2(std::cos(a), std::sin(a)), lo - 0.4f, hi + 0.4f); g.yaw = yaw_to(O.at - g.at); g.look = O.first; g.doing = Doing::Dance;
        } else if (trip(s64 - 1) < 0.07f) g.doing = Doing::Drink;
        return g;
    }

    void place(double beats, Energy e) { for (size_t i = 0; i < body.size(); ++i) { Body& b = body[i]; b.goal = goal_of(int(i), beats, e); b.at = b.goal.at; b.v = glm::vec2(0.0f); b.yaw = b.goal.yaw; b.walks = false; b.go = b.stuck = b.rest = 0.0f; } }

    // `player`: x, z, and how wide a berth he gets (0: not on this floor); `joins`: he dances, and whoever is beside him turns to him.
    void step(double beats, float dt, Energy e, glm::vec3 player, bool joins) {
        dt = std::min(dt, 0.05f);
        for (size_t i = 0; i < body.size(); ++i) {
            Body& b = body[i]; b.goal = goal_of(int(i), beats, e);
            const glm::vec2 me(player.x, player.y); const float mine = player.z > 0.0f ? glm::distance(b.at, me) : 1e9f;
            if (joins && mine < 2.0f && b.goal.doing != Doing::Bar) { b.goal.yaw = yaw_to(me - b.at) + 0.25f * float(std::sin(beats * 0.7853982 + double(i))); b.goal.look = -3; }
            const glm::vec2 d = b.goal.at - b.at; const float l = glm::length(d);
            // (2026-12-23, the owner: "sometimes people walk against a wall on the dance floor": who walks and does not get on for half a
            //  second stands and dances where he is for a while, then tries again - by then the way is another)
            b.stuck = b.walks && b.go < 0.22f ? b.stuck + dt : std::max(0.0f, b.stuck - 2.0f * dt); b.rest = std::max(0.0f, b.rest - dt);
            if (b.stuck > 0.5f) { b.stuck = 0.0f; b.rest = 3.0f + 3.0f * hash01(uint32_t(b.cast), 128u); }
            b.walks = b.rest <= 0.0f && (b.walks ? l > 0.14f : l > 0.62f);
            glm::vec2 want = b.walks ? d / l * std::min(1.15f, 0.35f + l) : l > 1e-3f && b.rest <= 0.0f ? d / l * std::min(0.25f, 1.2f * l) : glm::vec2(0.0f);
            glm::vec2 push(0.0f);
            const auto avoid = [&](glm::vec2 at, float room, float share) {
                const glm::vec2 r = b.at - at; const float q = glm::length(r); if (q < 1e-4f || q > room + 0.7f) return;
                const glm::vec2 n = r / q;
                if (b.walks && glm::dot(want, n) < -0.1f && glm::length(b.goal.at - at) > 0.3f) { const glm::vec2 t(-n.y, n.x); want += t * ((glm::dot(t, want) >= 0.0f ? 1.0f : -1.0f) * 1.3f * (1.0f - std::max(q - room, 0.0f) / 0.7f)); }      // (round it, on the side he is on already)
                if (q < room) push += n * ((room - q) * share);
            };
            for (size_t j = 0; j < body.size(); ++j) if (j != i) avoid(body[j].at, b.walks || body[j].walks ? 0.66f : 0.80f, 0.5f);      // (arm's length between two who dance; in passing a shoulder's)
            for (const glm::vec3& c : block) avoid(glm::vec2(c), c.z + 0.28f, 1.0f);
            if (player.z > 0.0f) avoid(me, player.z, 1.0f);
            const float top = b.walks ? 1.3f : 0.3f; if (const float s = glm::length(want); s > top) want *= top / s;
            b.v += (want - b.v) * (1.0f - std::exp(-7.0f * dt));
            glm::vec2 out = push * std::min(1.0f, 8.0f * dt); if (const float s = glm::length(out); s > 1.6f * dt) out *= 1.6f * dt / s;
            const glm::vec2 was = b.at; b.at = glm::clamp(b.at + b.v * dt + out, room_lo, room_hi);
            b.go += (glm::length(b.at - was) / std::max(dt, 1e-4f) - b.go) * (1.0f - std::exp(-9.0f * dt));
            const float aim = b.walks && b.go > 0.2f ? yaw_to(b.v) : b.goal.yaw, turn = wrap(aim - b.yaw) * (1.0f - std::exp(-5.0f * dt)), most = 4.5f * dt;
            b.yaw = wrap(b.yaw + std::clamp(turn, -most, most));
        }
    }
};
}  // namespace vibe::party
