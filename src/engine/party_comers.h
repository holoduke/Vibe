#pragma once
// WHO COMES AND GOES AT THE CLUB (2026-12-31; no engine types; tests/test_party_centre.cpp, [comers])
//
// The way in had its ceiling of mirror balls and nobody under it: everybody of the rig stands, sits or dances where he is. These
// go out for the evening: they stand on the plaza with their friends, go in between the two at the door, down the stair with a hand
// on its rail, leave a coat or look up at the great ball in the lobby, and stay a while in the hall; then the same way up and out.
//
// Alone or in twos. Each has three STOPS in the rig (`cast come`: the plaza; `stop <party> <slot> <1|2> x y z yaw s`: the lobby, the
// hall - tools/party/party_rooms.py who_comes) and a way from each to the next, walked by the clock (npc/timed_way.h). Every
// party's round is kRound long and all have the same paces, so they never catch up with one another; everybody keeps to the
// right, so those who come down meet those who go up without a sidestep. A player in the way is gone round, or waited for:
// the party's own clock stands still meanwhile, and the evening on the plaza is that much shorter.
#include "engine/party_centre.h"
#include "npc/handholds.h"
#include "npc/timed_way.h"

namespace vibe::party {

// The stair from the street doors to the cellar's lobby (tools/party/party_shell.py stair() with CS, FL and LOW): from the plot's middle.
inline npc::handholds::Flight club_stair() {
    npc::handholds::Flight f;
    f.top = { 24.2f, 0.30f, -18.4f }; f.down = { 0.0f, -1.0f };
    f.treads = 32; f.landing = 16; f.land = 1.3f; f.going = (10.4f - 1.3f) / 32.0f; f.riser = 5.7f / 33.0f;
    f.half = 1.80f; f.rail = 1.75f; f.rail_h = 0.95f;
    return f;
}

struct Comers {
    static constexpr float kRound = 240.0f, kTurn = 0.9f;      // s; how long he takes to turn to his friends, or to his way again
    static constexpr float kStride = 1.10f, kDown = 0.50f, kUp = 0.47f;      // m/s over the ground (on the stair: 1.7 treads a second)
    struct Body {
        int cast = 0, party = 0, slot = 0; bool two = false;
        glm::vec3 at[3]{}; float yaw[3]{}, stay[3]{};
        npc::TimedWay way[3];                                   // from stop k to the next
    };
    struct Now { glm::vec3 pos{ 0.0f }; float yaw = 0.0f, speed = 0.0f, in = 0.0f, left = 0.0f; int stop = 0; };      // stop: -1 on his way; in, left: seconds into it and to its end
    struct Party { float late = 0.0f, go = 1.0f, side = 0.0f, held = 0.0f; };      // held: s he has waited for another party; not for ever: two who wait for one another would stand there all night
    std::vector<Body> body; std::vector<Now> now; std::vector<Party> party;

    static float wrap(float a) { return std::remainder(a, 6.2831853f); }
    static float turned(float a, float b, float u) { u = std::clamp(u, 0.0f, 1.0f); return wrap(a + wrap(b - a) * u * u * (3.0f - 2.0f * u)); }

    static Comers make(const Rig& rig) {
        Comers c;
        for (int i = 0; i < int(rig.cast.size()); ++i) {
            const Cast& w = rig.cast[size_t(i)]; if (w.role != Role::Come) continue;
            Body b; b.cast = i; b.party = w.a; b.slot = w.b; b.at[0] = w.at; b.yaw[0] = w.yaw;
            int found = 0;
            for (const Stop& s : rig.stops) if (s.party == w.a && s.slot == w.b && s.which >= 1 && s.which <= 2) { b.at[s.which] = s.at; b.yaw[s.which] = s.yaw; b.stay[s.which] = s.stay; ++found; }
            if (found != 2) continue;
            if (w.a >= int(c.party.size())) c.party.resize(size_t(w.a) + 1);
            c.body.push_back(b);
        }
        for (Body& b : c.body) {
            const Body* first = nullptr;                          // (who goes in a pair goes abreast: the second takes the first one's seconds)
            for (const Body& o : c.body) if (o.party == b.party && &o != &b) { b.two = true; if (o.slot == 0) first = &o; }
            for (int k = 0; k < 3; ++k) lay(b, k, first);
        }
        // The doors are for one party at a time: who goes home waits in the hall until those who are coming have gone by.
        const float apart = kRound / float(std::max<size_t>(c.party.size(), 1));
        const auto door = [](const npc::TimedWay& w) { glm::vec2 s(1e9f, -1e9f); for (float t = 0.0f; t < w.total(); t += 0.1f) { const float z = w.step(t).pos.z; if (z < -5.0f && z > -17.0f) s = { std::min(s.x, t), std::max(s.y, t) }; } return s; };
        for (Body& b : c.body) if (b.slot == 0) {
            const glm::vec2 in = door(b.way[0]), out = door(b.way[2]);
            const float from = b.way[0].total() + b.stay[1] + b.way[1].total() + b.stay[2] + out.x, len = out.y - out.x;
            const float free0 = in.y + 1.5f, free1 = in.x + apart - 1.5f - len;      // (between one party's coming and the next one's)
            const float at = from - free0, whole = std::floor(at / apart) * apart, late = at - whole;
            const float room = std::max(free1 - free0, 0.0f);
            if (late > room) b.stay[2] += late - room < 0.6f * apart ? room - late : apart - late;      // (a little sooner, or a little later)
        }
        for (Body& b : c.body) {
            if (b.slot) for (const Body& o : c.body) if (o.party == b.party && o.slot == 0) b.stay[2] = o.stay[2];
            b.stay[0] = kRound - b.stay[1] - b.stay[2] - b.way[0].total() - b.way[1].total() - b.way[2].total();
        }
        c.now.resize(c.body.size());
        return c;
    }
    // His way from stop k: the first of a pair at the paces below, the other one in the same seconds from corner to corner.
    static void lay(Body& b, int k, const Body* first) {
        const float s = float(b.two && k == 2 ? 1 - b.slot : b.slot);      // (0 the one on the right: going home that is the other one, who turned round has his friend on the other side)
        npc::TimedWay& w = b.way[k];
        const auto to = [&](float x, float y, float z, float pace) {
            if (first) w.by({ x, y, z }, first->way[k].when[w.n] - first->way[k].when[w.n - 1]); else w.to({ x, y, z }, pace);
        };
        constexpr float F = -5.4f, U = 0.30f, S = 0.18f;          // the cellar's floor, the foyer's, the plaza's
        static const npc::handholds::Flight f = club_stair();
        const float head = f.top.z + 0.5f * f.going, land0 = f.top.z - (float(f.landing) - 0.5f) * f.going, land1 = land0 - f.land, foot = f.top.z - (float(f.treads) + 0.5f) * f.going - f.land;
        const float land_y = U - f.riser * float(f.landing);
        const float down = 25.49f - 0.72f * s, up = 22.91f + 0.72f * s, in = 24.72f - 0.62f * s, out = 23.42f + 0.60f * s;      // (x: the rail side of the stair and the inner one; the door's two halves)
        w.begin(b.at[k]);
        if (k == 0) {
            if (b.at[0].x < 22.5f) to(24.5f - 0.6f * s, S, -2.6f - 0.7f * s, kStride);      // (round the end of the queue)
            to(in, S, -7.4f, kStride); to(in, S, -13.95f, kStride); to(in, U, -14.35f, 0.95f);
            to(down, U, -16.7f, kStride); to(down, U, head, 0.75f); to(down, land_y, land0, kDown); to(down, land_y, land1, 0.74f); to(down, F, foot, kDown);
            to(down, F, -30.1f, 0.95f); to(24.9f - 0.5f * s, F, -31.3f - 0.1f * s, kStride);
            to(b.at[1].x, F, b.at[1].z, kStride);
        } else if (k == 1) {
            if (b.at[2].x < 18.2f) {                              // through the portal: the right half of it
                to(20.4f, F, -36.1f + 0.7f * s, kStride); to(18.9f, F, -35.00f + 0.62f * s, kStride); to(17.3f, F, -34.95f + 0.62f * s, kStride);
            }
            to(b.at[2].x, F, b.at[2].z, 1.0f);
        } else {
            if (b.at[2].x < 18.2f) { to(17.2f, F, -32.95f - 0.62f * s, 1.0f); to(19.2f, F, -32.93f - 0.62f * s, kStride); }
            to(22.2f + 0.5f * s, F, -31.2f - 0.4f * s, kStride); to(up, F, -30.1f, kStride);
            to(up, F, foot, 0.75f); to(up, land_y, land1, kUp); to(up, land_y, land0, 0.70f); to(up, U, head, kUp);
            to(up, U, -16.7f, 0.95f); to(out, U, -14.35f, kStride); to(out, S, -13.95f, 0.95f); to(out, S, -7.4f, kStride);
            if (b.at[0].x < 22.5f) to(23.2f + 0.5f * s, S, -3.0f + 0.7f * s, kStride);
            to(b.at[0].x, S, b.at[0].z, kStride);
        }
    }

    // Body `i` at second `t` of its round (0: he leaves the plaza).
    Now at(size_t i, float t) const {
        const Body& b = body[i];
        for (int leg = 0; leg < 3; ++leg) {
            const npc::TimedWay& w = b.way[leg]; const float all = w.total();
            if (t < all) { const auto s = w.step(t); return { s.pos, w.facing(t), glm::length(s.velocity), t, all - t, -1 }; }
            t -= all;
            const int k = (leg + 1) % 3; const npc::TimedWay &come = w, &go = b.way[k];
            if (t < b.stay[k]) {
                Now n{ b.at[k], b.yaw[k], 0.0f, t, b.stay[k] - t, k };
                if (t < kTurn) n.yaw = turned(come.facing(come.total()), b.yaw[k], t / kTurn);
                else if (t > b.stay[k] - kTurn) n.yaw = turned(go.facing(0.0f), b.yaw[k], (b.stay[k] - t) / kTurn);
                return n;
            }
            t -= b.stay[k];
        }
        return { b.at[0], b.yaw[0], 0.0f, 0.0f, 0.0f, 0 };
    }
    float clock(int p, double t) const {      // where a party is in its round
        const double c = t + double(kRound) * double(p) / double(std::max<size_t>(party.size(), 1)) - double(party[size_t(p)].late);
        return float(c - std::floor(c / double(kRound)) * double(kRound));
    }
    // As they are at `t`, nobody in anybody's way.
    void place(double t) {
        for (Party& p : party) p = {};
        for (size_t i = 0; i < body.size(); ++i) now[i] = at(i, clock(body[i].party, t));
    }
    // `player`: his feet from the plot's middle; `here`: he is on foot thereabouts.
    void step(double t, float dt, glm::vec3 player, bool here) {
        dt = std::min(dt, 0.1f);
        const auto way = [](const Now& n) { return glm::vec2(std::sin(n.yaw), -std::cos(n.yaw)); };
        for (size_t k = 0; k < party.size(); ++k) {
            Party& p = party[k]; float go = 1.0f, side = 0.0f; bool still = true, behind = false;
            for (size_t i = 0; i < body.size(); ++i) {
                if (body[i].party != int(k)) continue;
                const Now& n = now[i]; still = still && n.stop >= 0;
                if (n.stop >= 0) continue;
                const glm::vec2 f = way(n), r(-f.y, f.x);
                if (here && std::abs(player.y - n.pos.y) < 1.3f) {
                    const glm::vec2 d(player.x - n.pos.x, player.z - n.pos.z); const float ahead = glm::dot(d, f), beside = glm::dot(d, r);
                    if (ahead > -0.25f && ahead < 1.9f && std::abs(beside - (side - p.side)) < 0.70f) {      // (round him, to the side with the more room)
                        const float to = p.side + (beside > 0.0f ? beside - 0.70f : beside + 0.70f);
                        if (std::abs(to) > std::abs(side)) side = to;
                    }
                    if (ahead > 0.0f && ahead < 0.62f && std::abs(beside) < 0.42f) go = 0.0f;
                }
                for (size_t j = 0; j < body.size(); ++j) {
                    const Now& o = now[j]; if (body[j].party == int(k) || o.stop >= 0 || std::abs(o.pos.y - n.pos.y) > 1.3f) continue;
                    const glm::vec2 d(o.pos.x - n.pos.x, o.pos.z - n.pos.z); const float ahead = glm::dot(d, f);
                    if (ahead > 0.0f && ahead < 0.85f && std::abs(glm::dot(d, r)) < 0.45f && (glm::dot(way(o), f) > 0.3f || body[j].party < int(k))) behind = true;
                }
            }
            p.held = std::clamp(p.held + (behind ? dt : -0.5f * dt), 0.0f, 3.0f);
            if (behind && p.held < 2.0f) go = 0.0f;
            p.go += std::clamp(go - p.go, -3.0f * dt, 1.6f * dt);
            p.late += dt * (1.0f - p.go);
            if (still && p.late > 0.0f) p.late = std::max(0.0f, p.late - 0.8f * dt);      // (made up for where they stand)
            p.side += std::clamp(std::clamp(side, -0.85f, 0.85f) - p.side, -0.55f * dt, 0.55f * dt);
        }
        for (size_t i = 0; i < body.size(); ++i) {
            const Party& p = party[size_t(body[i].party)];
            Now n = at(i, clock(body[i].party, t)); n.speed *= p.go;
            if (n.stop < 0 && p.side != 0.0f) {
                const glm::vec2 f = way(n); const float share = std::min(std::min(n.in, n.left), 1.5f) / 1.5f;      // (none at a stop's own place)
                n.pos.x += -f.y * p.side * share; n.pos.z += f.x * p.side * share;
                if (n.pos.z < -13.6f && n.pos.z > -29.2f) n.pos.x = std::clamp(n.pos.x, n.pos.z > -14.6f ? 23.15f : 22.86f, n.pos.z > -14.6f ? 24.85f : 25.54f);
            }
            now[i] = n;
        }
    }
};

}  // namespace vibe::party
