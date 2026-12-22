// WHAT FRIENDS DO TOGETHER ON THE BEACH (2026-12-22; the owner: "better behaviour, little groups, various activities").
// npc/beach_life.h is the pure part (the kinds, the games' clock and paths); this is who goes along.
//
// Day guests come with friends (three to a car, those on foot by threes too). When one of them thinks of something to
// do, he may PROPOSE AN OUTING: a kind whose places are free and for which enough friends can come. The friends are
// CALLED: each ends what he does within seconds (a sitter gets up as anybody does) and walks there. Who is there first
// stands and waits with the others. When all have come - or after a while those who have - it BEGINS, runs its time and
// ends for all together. Who has to go home, is frightened or is spoken to drops out; a game that lacks a player stops.
// The stay itself is a plain Stand task on the outing's spot, held open by the outing: everything that can happen to
// somebody who stands (the crowd, a player's word, his hours) goes on as for everybody.
#include "npc/npc_impl.h"

#include <cstdlib>

namespace vibe::npc {
namespace bl = beachlife;

int World::Impl::beach_friends(const Agent& a) const {
    return a.b_num >= beachday::kCarKey ? int(a.b_num) : 900 + int(a.b_num) / 3;
}

bool World::Impl::beach_free(const Agent& a) const {
    return a.kind == Kind::Person && a.role == Bather && a.b_who == uint8_t(beachday::Day) && a.b_out < 0 && !a.b_away && !a.b_leave && !a.asleep &&
           !a.hidden && !a.fallen && !a.talk_hold && a.gone <= 0.0f && a.pose != Pose::Drive && a.act == 0 && a.b_st == 0 && a.mood == Mood::Calm && beach_here(a);
}

// A free set of a kind's places (they stand together in beach.nav, in order), one of those there are.
bool World::Impl::beach_places(uint8_t zone, int kind, int (&out)[bl::kMost]) {
    const bl::Rule& R = bl::kRules[kind];
    std::vector<int> all, open;
    for (size_t i = 0; i < spots.size(); ++i) if (spots[i].zone == zone && bl::belongs(kind, spots[i].kind)) all.push_back(int(i));
    for (size_t k = 0; k + size_t(R.places) <= all.size(); k += size_t(R.places)) {
        bool free = true;
        for (int j = 0; j < R.places; ++j) free = free && spots[size_t(all[k + size_t(j)])].user < 0;
        for (const BeachOuting& o : outings) for (int j = 0; j < bl::kMost; ++j) if (o.kind == kind && o.spot[j] == all[k]) free = false;
        if (free) open.push_back(int(k));
    }
    if (open.empty()) return false;
    const int k = open[size_t(zrng.pick(int(open.size())))];
    for (int j = 0; j < R.places; ++j) out[j] = all[size_t(k + j)];
    return true;
}

bool World::Impl::beach_propose(Agent& a, bool there) {
    if (!beach_free(a)) return false;
    const int me = int(&a - agents.data()), key = beach_friends(a);
    int busy = 0;                    // (half the guests at something at most: the others lie in the sun, swim, stand at the bar)
    for (const Agent& o : agents) busy += o.zone == a.zone && o.b_out >= 0 ? 1 : 0;
    if (busy >= bl::kBusy && !std::getenv("VIBE_TEST_BEACH_FULL")) return false;
    std::vector<int> mine{ me }, others;
    for (size_t i = 0; i < agents.size(); ++i) {
        const Agent& o = agents[i];
        if (int(i) == me || o.zone != a.zone || !beach_free(o)) continue;
        // (nobody is called across half the bay for a game)
        if (o.role == Bather && beach_friends(o) == key) mine.push_back(int(i));
        else if (glm::distance(o.pos, a.pos) < 45.0f) others.push_back(int(i));
    }
    // which one: by weight, of those that can be done now
    int best = -1, places[bl::kMost]{}; float sum = 0.0f;
    for (int k = 0; k < bl::kKinds; ++k) {
        const bl::Rule& R = bl::kRules[k];
        if (hours < R.from || hours > R.to || fair < R.fair) continue;
        if (int(mine.size()) + (R.strangers ? int(others.size()) : 0) < R.least) continue;
        int p[bl::kMost]{};
        if (!beach_places(a.zone, k, p)) continue;
        const float w = R.weight * (beach_last[k] == 0.0 ? 4.0f : std::clamp(float(clock - beach_last[k]) / 240.0f, 0.02f, 4.0f));
        sum += w;
        if (zrng.uni() * sum < w) { best = k; std::copy(std::begin(p), std::end(p), std::begin(places)); }
    }
    if (best < 0) return false;
    const bl::Rule& R = bl::kRules[best];
    if (R.strangers) {
        std::sort(others.begin(), others.end(), [&](int x, int y) { return glm::distance(agents[size_t(x)].pos, a.pos) < glm::distance(agents[size_t(y)].pos, a.pos); });
        for (int o : others) if (int(mine.size()) < R.places) mine.push_back(o);
    }
    int slot = -1;
    for (size_t i = 0; i < outings.size(); ++i) if (outings[i].kind < 0) { slot = int(i); break; }
    if (slot < 0) { slot = int(outings.size()); outings.emplace_back(); }
    BeachOuting O;
    O.kind = best; O.zone = a.zone; O.n = std::min(int(mine.size()), R.places);
    O.length = std::getenv("VIBE_TEST_BEACH_FULL") ? 1e6f : zrng.range(R.from_s, R.to_s);
    for (int j = 0; j < R.places; ++j) O.spot[j] = places[j];
    for (int j = 0; j < O.n; ++j) {
        const int w = mine[size_t(j)];
        Agent& o = agents[size_t(w)];
        O.who[j] = w; o.b_out = slot;
        spots[size_t(places[j])].user = w;
        if (there) {                    // (the site has just woken: they have been at it for a while)
            if (o.seat >= 0 && seats[size_t(o.seat)].user == w) seats[size_t(o.seat)].user = -1;
            if (o.spot >= 0 && o.spot != places[j] && spots[size_t(o.spot)].user == w) spots[size_t(o.spot)].user = -1;
            const Place& s = spots[size_t(places[j])];
            o.seat = -1; o.spot = places[j]; o.route.clear();
            o.pos = s.p; o.yaw = s.yaw; o.at_node = s.node; o.pose = Pose::Stand; o.style = 0; o.act_t = 0.0f;
            std::vector<Task> plan; plan_stay(o, plan, false, places[j], 600.0f, Pose::Stand);
            o.tasks.assign(1, plan.back());
            continue;
        }
        if (w == me || o.tasks.empty()) continue;
        Task cur = o.tasks.back();
        if (cur.type == Sit) { cur.time = std::min(cur.time, zrng.range(2.0f, 11.0f)); o.tasks.assign(1, cur); }
        else if (cur.type == Stand) { cur.time = std::min(cur.time, zrng.range(0.6f, 5.0f)); o.tasks.assign(1, cur); }
        else { release(o); spots[size_t(places[j])].user = w; o.tasks.clear(); o.route.clear(); }
    }
    beach_last[best] = std::max(double(clock), 1e-3);
    outings[size_t(slot)] = O;
    return true;
}

// He belongs to an outing: the way to his place in it, and the stay there.
bool World::Impl::beach_outing_plan(Agent& a, std::vector<Task>& plan) {
    if (a.b_out < 0 || size_t(a.b_out) >= outings.size()) return false;
    const BeachOuting& O = outings[size_t(a.b_out)];
    const int me = int(&a - agents.data());
    for (int j = 0; j < O.n; ++j) {
        if (O.kind < 0 || O.who[j] != me) continue;
        a.spot = O.spot[j]; spots[size_t(a.spot)].user = me;
        plan_stay(a, plan, false, a.spot, 600.0f, Pose::Stand);
        return true;
    }
    a.b_out = -1;
    return false;
}

void World::Impl::beach_drop(BeachOuting& O, int j) {
    const int w = O.who[j];
    Agent& a = agents[size_t(w)];
    if (a.b_out >= 0 && &outings[size_t(a.b_out)] == &O) a.b_out = -1;
    const int place = O.spot[j];
    if (!a.tasks.empty() && a.tasks.back().type == Stand && a.tasks.back().a == place) {
        // (up from the sand first; from a game a moment's breath)
        Task& t = a.tasks.back();
        t.time = t.pose == Pose::Work && bl::down(t.style) ? bl::kUp + zrng.range(0.0f, 5.0f) : zrng.range(0.5f, 3.0f);
    } else if (a.spot == place && !a.tasks.empty()) { release(a); a.tasks.clear(); a.route.clear(); }
    else if (spots[size_t(place)].user == w) spots[size_t(place)].user = -1;
    for (int k = j; k + 1 < O.n; ++k) { O.who[k] = O.who[k + 1]; std::swap(O.spot[k], O.spot[k + 1]); }
    --O.n;
}

void World::Impl::beach_outings(float dt) {
    for (BeachOuting& O : outings) {
        if (O.kind < 0) continue;
        const bl::Rule& R = bl::kRules[O.kind];
        O.t += dt;
        int there = 0;
        bool lost = false;
        for (int j = O.n; j-- > 0;) {
            const Agent& a = agents[size_t(O.who[j])];
            if (a.b_out < 0 || &outings[size_t(a.b_out)] != &O || a.role != Bather || a.b_away || a.b_leave || a.asleep || a.hidden || a.fallen ||
                a.talk_hold || a.gone > 0.0f || a.mood != Mood::Calm) { beach_drop(O, j); lost = true; }
        }
        for (int j = 0; j < O.n; ++j) {
            const Agent& a = agents[size_t(O.who[j])];
            there += !a.tasks.empty() && a.tasks.back().type == Stand && a.tasks.back().a == O.spot[j] ? 1 : 0;
        }
        const bool game = O.kind == bl::Volley || O.kind == bl::Disc;
        bool over = O.n < (game ? R.least : 1) || (game && lost);
        if (!O.on) {
            if (there == O.n && O.n >= R.least) { O.on = true; O.t = 0.0f; }
            else if (O.t > bl::kWait) {
                for (int j = O.n; j-- > 0;) {
                    const Agent& a = agents[size_t(O.who[j])];
                    if (a.tasks.empty() || a.tasks.back().type != Stand || a.tasks.back().a != O.spot[j]) beach_drop(O, j);
                }
                if (O.n >= R.least) { O.on = true; O.t = 0.0f; } else over = true;
            }
        } else if (O.t > O.length) over = true;
        if (O.on && !over && O.kind == bl::Stroll) {
            // side by side at one pace, along the water and back; they wait for whoever stands in their way
            const Place& s = spots[size_t(O.spot[0])];
            const glm::vec2 to(s.aim.x - s.p.x, s.aim.z - s.p.z);
            const float len = glm::length(to);
            const glm::vec2 d = to / std::max(len, 0.1f) * O.dir;
            bool barred = false;
            for (int j = 0; j < O.n && !barred; ++j) {
                const Agent& a = agents[size_t(O.who[j])];
                const glm::vec3 q = a.pos + glm::vec3(d.x, 0.0f, d.y) * 1.1f;
                barred = watched(q, 0.8f);
                for (const Agent& o : agents) {
                    if (barred || o.kind != Kind::Person || o.hidden || o.zone != O.zone || o.b_out == a.b_out) continue;
                    barred = glm::distance(o.pos, q) < 0.7f;
                }
            }
            if (O.turn > 0.0f) O.turn -= dt;
            O.v += std::clamp((barred || O.turn > 0.0f ? 0.0f : bl::kStrollPace) - O.v, -2.0f * dt, 1.2f * dt);
            O.s += O.dir * O.v * dt;
            if (O.s >= len && O.dir > 0.0f) { O.s = len; O.dir = -1.0f; O.turn = bl::kTurn; O.v = 0.0f; }
            if (O.s <= 0.0f && O.dir < 0.0f) over = true;
        }
        if (over) { while (O.n > 0) beach_drop(O, O.n - 1); O = BeachOuting{}; }
    }
}

// One of an outing at his place (step_task Stand). true: he has been stepped.
bool World::Impl::beach_play(Agent& a, float dt) {
    if (a.role != Bather || a.tasks.empty()) return false;
    Task& t = a.tasks.back();
    const bool mine = a.b_out >= 0 && size_t(a.b_out) < outings.size() && outings[size_t(a.b_out)].kind >= 0;
    if (mine) {
        BeachOuting& O = outings[size_t(a.b_out)];
        if (t.a < 0 || size_t(t.a) >= spots.size() || a.spot != t.a) return false;
        const Place& s = spots[size_t(t.a)];
        t.time = std::max(t.time, 5.0f);                       // (the outing ends the stay)
        const float phase = sports::phase(clock * bl::kClockRate);
        const uint8_t style = bl::style_of(O.kind, s.kind);
        if (!O.on) { t.pose = Pose::Stand; t.style = O.n > 1 ? 6 : 0; return false; }
        if (O.kind == bl::Stroll) {
            const glm::vec2 u = glm::normalize(glm::vec2(s.aim.x - s.p.x, s.aim.z - s.p.z)), d = u * O.dir;
            const glm::vec3 at(s.p.x + u.x * O.s, s.p.y, s.p.z + u.y * O.s);
            a.pos += glm::clamp(at - a.pos, glm::vec3(-1.6f * dt), glm::vec3(1.6f * dt));
            turn_to(a, yaw_of(d), dt);
            a.speed = a.walk_v = O.v; a.pose = O.v > 0.06f ? Pose::Walk : Pose::Stand; a.style = a.pose == Pose::Stand ? 6 : 0;
            return true;
        }
        if (bl::game(style)) {
            // (into the game when the clock has him near his base: nobody jumps to where the rally wants him)
            if (a.style != style && (glm::length(bl::root(style, bl::time(s.yaw, phase))) > 0.05f || std::abs(std::remainder(a.yaw - s.yaw, 6.2831853f)) > 0.12f ||
                                     glm::distance(glm::vec2(a.pos.x, a.pos.z), glm::vec2(s.p.x, s.p.z)) > 0.25f)) {
                if (a.style >= bl::kHit && a.style <= bl::kDisc) a.style = 2;
                t.pose = Pose::Stand; t.style = 2;
                bool arrived = false;
                if (glm::distance(glm::vec2(a.pos.x, a.pos.z), glm::vec2(s.p.x, s.p.z)) > 0.2f) { walk_toward(a, s.p, dt, arrived, 0.1f); return true; }
                return false;
            }
            a.style = style; a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
            a.aim = s.p; a.yaw = s.yaw; a.pos = bl::position(s.p, s.yaw, style, phase);
            return true;
        }
        t.pose = bl::pose_of(O.kind); t.style = style;
    } else if (t.pose == Pose::Stand && bl::game(t.style)) { t.style = 0; t.time = std::min(t.time, 1.0f); return false; }
    if (t.pose != Pose::Work || !bl::down(t.style)) return false;
    // DOWN ON THE SAND: the way down, the stay, the way up. View::act_t says where in it (beach_life.h)
    if (!turn_to(a, t.yaw, dt)) { a.pose = Pose::Stand; a.style = 0; a.speed = a.walk_v = 0.0f; return true; }
    if (a.pose != Pose::Work || a.style != t.style) a.act_t = 0.0f;
    a.pose = Pose::Work; a.style = t.style; a.speed = a.walk_v = 0.0f;
    if (t.has_aim) a.aim = t.aim;
    if (!mine) t.time -= dt;
    a.act_t = t.time < bl::kUp ? bl::kRise + (bl::kUp - t.time) : std::min(a.act_t + dt, 6.0f);
    if (t.time <= 0.0f) { a.act_t = 0.0f; a.pose = Pose::Stand; a.style = 0; a.tasks.pop_back(); if (a.tasks.empty()) release(a); }
    return true;
}

// The site has just woken (a player came near): the day is going on - a few outings are under way.
void World::Impl::beach_outings_wake(uint8_t zone) {
    static const bool kAll = std::getenv("VIBE_TEST_BEACH_FULL") != nullptr;      // VIBE_TEST_BEACH_FULL=1: when the player comes near, one outing of every kind is under way on the beach (pictures)
    for (int k = 0; k < (kAll ? 14 : 4); ++k) {
        std::vector<int> c;
        for (size_t i = 0; i < agents.size(); ++i) if (agents[i].zone == zone && beach_free(agents[i])) c.push_back(int(i));
        if (c.size() < (kAll ? 2u : 8u)) return;                               // (the others stay as they are: most lie in the sun)
        beach_propose(agents[size_t(c[size_t(zrng.pick(int(c.size())))])], true);
    }
}

}  // namespace vibe::npc
