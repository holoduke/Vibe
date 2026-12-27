// DRIVING ON A SITE'S OWN WAYS (2026-12-27; the owner: "we need to have this system on all places"): the fuel station's pumps and
// parking, the beach's car park, whatever place comes next. A car of this world on such a way (npc_step.cpp OnPath) drives by the car
// parks' director (npc/park_director.h) like every commuter:
//   - the next metres of its way are its CLAIM: as far as it needs to stop, no further than the first thing on it. Nobody claims what is claimed,
//     so where two ways run together whoever is there first goes first, and the other waits clear of him;
//   - the turn into its bay, and backing out of one, is a GROUND: all of it at once, or it waits before it (Waiting: in its bay);
//   - somebody on foot is waited for; after kPatient s it creeps up to him, and the guard asks him to step aside.
// Until now: a look straight ahead of 8 m, who counts as on its way by hand-made widths, and after 20 s none of it any more. Two cars
// at neighbouring bays stood nose to tail for each other for twenty minutes, and the whole aisle behind them.
#include "npc/npc_impl.h"
#include "npc/bay_turn.h"
#include "npc/beach_cars.h"
#include "npc/park_director.h"

namespace vibe::npc {

namespace {
constexpr float kAxles = 2.7f;            // m (World::Impl::kWheelbase)
constexpr float kPatient = 3.0f;         // s it stands for somebody on foot before it creeps up to him
constexpr float kClear = 0.10f;          // m a turn keeps from who is parked beside it, at the least
constexpr float kMouth = 9.0f;           // m of the street before the beach's car park that go with its aisle: there the way in crosses the way out
constexpr float kMouthOut = 12.0f;       // ... and of the way out, from where it bends off
constexpr float kCreep = 0.8f;           // m/s
constexpr float kTurnSpeed = 1.8f;       // m/s into a bay and out of it
constexpr float kLineSpeed = 3.0f;       // ... and on the rest of its ground: the aisle, the corner at its mouth
constexpr float kSoft = 1.2f;            // m/s2 it brakes with on a site
constexpr float kGapTime = 4.0f;         // s to the next car on the road when it pulls out; less and less while it waits, to kGapLeast
constexpr float kGapLeast = 2.2f;

// The first `len` metres of a way, and the last.
std::vector<glm::vec3> head(const std::vector<glm::vec3>& path, float len) {
    std::vector<glm::vec3> out{ path.front() };
    for (size_t i = 1; i < path.size() && len > 0.0f; ++i) {
        const float l = glm::distance(path[i - 1], path[i]);
        out.push_back(l > len ? glm::mix(path[i - 1], path[i], len / l) : path[i]);
        len -= l;
    }
    return out;
}
std::vector<glm::vec3> tail(std::vector<glm::vec3> path, float len) {
    std::reverse(path.begin(), path.end());
    path = head(path, len);
    std::reverse(path.begin(), path.end());
    return path;
}
typedef std::vector<ParkDirector::Step> Steps;
Steps turn_in(const VBox& car, const std::vector<glm::vec3>& path, float len) { return ParkDirector::sweep(tail(path, len), false, car.hl, car.hw, kAxles); }
Steps drive_off(const VBox& car, const std::vector<glm::vec3>& way, float len, float after) {
    Steps s = ParkDirector::sweep(head(way, len), false, car.hl, car.hw, kAxles);
    for (auto& p : s) p.s += after;
    return s;
}
// Backwards out along `back`, and on along the first `len` metres of `way`.
Steps turn_out(const VBox& car, std::vector<glm::vec3> back, const std::vector<glm::vec3>* way, float len) {
    const float after = poly_len(back);
    std::reverse(back.begin(), back.end());
    Steps s = ParkDirector::sweep(back, true, car.hl, car.hw, kAxles);
    if (way && len > 0.0f) { const Steps on = drive_off(car, *way, len, after); s.insert(s.end(), on.begin(), on.end()); }
    return s;
}
}

// Its outline when it has driven d metres more of its way.
VBox World::Impl::site_box(const Agent& c, float d) const {
    const VBox now = vs_box_of(c);
    const glm::vec3 p = line_at(c.path, c.along + d, c.path_len);
    const glm::vec3 dir = line_at(c.path, c.along + d + 0.6f, c.path_len) - line_at(c.path, c.along + d - 0.6f, c.path_len);      // (not the piece's own: it turns from one to the next in a jerk)
    glm::vec2 t(dir.x, dir.z); const float l = glm::length(t);
    t = l > 1e-3f ? t / l : now.fwd();
    if (c.reverse) t = -t;
    return vs_box(now.key, p, yaw_of(t), now.hl, now.hw);
}

// How fast it may go (v at most): what is before it, whose ground it comes to, its own turn, the road it pulls out on to.
float World::Impl::site_speed(Agent& c, float v, float dt) {
    const float to_end = c.path_len - c.along;
    const bool own_line = c.reverse || (c.leaving ? c.along < c.exit_len : to_end < c.turn_len);
    if (own_line) v = std::min(v, c.reverse || (!c.leaving && to_end < c.bay_len) ? kTurnSpeed : kLineSpeed);
    // (also when it came to stand against something: back on to its line from there, as the commuters do)
    const bool astray = c.line_on && (glm::length(c.line_off) > 0.05f || std::abs(c.line_yaw) > 0.05f);
    c.line_on = (own_line || astray || (space && space->blocked_for(vs_key_of(c)) > 1.0f)) && (c.line_on || on_line(c));
    if (!c.leaving && c.turn_len > 0.0f) v = std::min(v, std::sqrt(kTurnSpeed * kTurnSpeed + 2.0f * kSoft * std::max(c.path_len - c.along - c.bay_len, 0.0f)));      // (at its turn no faster than it turns)
    if (!space) return v;
    ParkDirector& D = space->director();
    const uint32_t key = vs_key_of(c);
    const VBox now = vs_box_of(c);
    const float left = c.path_len - c.along, stops = c.speed * c.speed / (2.0f * kSoft);
    const float turn_at = !c.leaving && c.turn_len > 0.0f ? left - c.turn_len : 1e9f;
    const bool backs = c.reverse, off = c.leaving && !backs && c.along < c.exit_len;      // (backwards out of its bay; and what goes with that)
    const auto to_speed = [](float room) { return std::sqrt(2.0f * kSoft * std::max(room, 0.0f)); };
    if (backs) D.moving(key, c.along, [&] { return turn_out(now, c.path, c.legs.empty() ? nullptr : &c.legs.back(), c.exit_len); });
    else if (c.leaving && c.exit_len > 0.0f && !off) { D.release(key); c.exit_len = 0.0f; }
    else if (off) D.moving(key, c.back_len + c.along, [&] { return drive_off(now, c.path, c.exit_len, c.back_len); });
    else if (turn_at < ParkDirector::kAsk) {
        // (its turn is chosen when it asks, and again if somebody has come or gone beside its bay before it sets off)
        const ParkDirector::Ground* mine = D.find(key);
        if (turn_at > 0.0f && mine && mine->given && !mine->moving && lot_changed(c, false)) { D.release(key); mine = nullptr; }
        if (turn_at > 0.0f && !mine) lot_in(c);
        const auto ground = [&] { return turn_in(now, c.path, c.turn_len); };
        if (turn_at <= 0.0f || (D.ask(key, turn_at, ground) && turn_at < stops + 0.6f)) D.moving(key, -turn_at, ground);
        else if (!D.find(key)->given) v = std::min(v, to_speed(turn_at - 0.6f));
    }
    bool turns = backs || off || turn_at <= 0.0f;
    float want = std::min(stops + 3.5f, backs || !c.leaving ? left : left + 6.0f);
    // OUT ON TO THE ROAD: the way from where its nose is still clear of the lane to where it is in it is a ground, as any way over a road. It goes when
    // nobody is nearly there, of any system (the longer it waits, the shorter the gap it takes), or when somebody has let it in; from then on it
    // is its own. (Until 2026-12-27 it looked for a gap only, and who did not move was nobody: a bus braked for its nose, which it
    // took for a gap - and stood beside the bus, each in the other's way, and the coast road behind them.)
    const float before = left - (out_clear + now.hl - kOutHalf);
    if (c.leaving && c.legs.empty() && !c.b_car && !off && before < ParkDirector::kAsk) {
        const auto ground = [&] { return turn_in(now, c.path, left - std::max(before, 0.0f)); };
        const ParkDirector::Ground* mine = D.find(key);
        if (mine && mine->moving) D.moving(key, -before, ground);
        else {
            const float t = std::max(kGapLeast, kGapTime - 0.04f * c.held);
            std::vector<const VBox*> near; space->around(now.c, 75.0f, near);
            bool comes = false;
            for (const VBox* o : near) {
                if (comes || o->key == key || (o->flags & (kVsPerson | kVsParked)) || std::abs(o->y - now.y) > 4.0f) continue;
                const float speed = glm::length(o->vel);
                float s = 0.0f, side = 0.0f, dist = 0.0f;
                if (speed < 1.0f || !locate(glm::vec3(o->c.x, o->y, o->c.y), s_out, s, side, dist) || side < 0.3f || side > kLane + 2.0f) continue;
                const float gap = sdiff(s_out, s);
                comes = gap > -4.0f && gap < speed * t + 6.0f;
            }
            const bool given = D.ask(key, std::max(before, 0.0f), ground, true);      // (who stands on it, or is about to be there, is the director's to see)
            c.held = comes || !given ? c.held + dt : c.held;
            if (given && !comes && before < stops + 0.6f) D.moving(key, -before, ground);
            else if (!given || comes) { v = std::min(v, to_speed(before)); want = std::min(want, std::max(before, 0.0f)); }      // (and claims none of the road)
        }
        turns |= D.find(key)->moving;
    }
    const bool creeps = c.site_wait > kPatient;
    uint32_t by = 0;
    ParkDirector::Mind mind{ c.site_told };
    const float room = D.claim(mind, now, want, turns, creeps, dt, *space, [&](float d) { return site_box(c, d); }, &by);
    c.site_told = mind.waited;
    const bool person = by && (vs_sys(by) == VSys::People || vs_sys(by) == VSys::Walker);
    if (room < 1e8f) v = std::min(v, to_speed(room));
    if (creeps) v = std::min(v, kCreep);
    c.site_wait = person || (creeps && std::abs(c.speed) < 0.3f) ? c.site_wait + dt : std::max(0.0f, c.site_wait - 0.5f * dt);
    return v;
}

// THE TURN IS DRIVEN ON ITS LINE (as the commuters' - Commute on_its_line): it was chosen a hand's breadth clear of who is parked beside it, and
// a car steered after it cuts its corners by more. What it is off the line when it begins goes in a metre or two.
bool World::Impl::on_line(Agent& c) const {
    const VBox on = site_box(c, 0.0f);
    c.line_off = glm::vec2(c.pos.x, c.pos.z) - on.c; c.line_yaw = wrap_pi(c.yaw - on.yaw);
    return glm::length(c.line_off) < 1.5f && std::abs(c.line_yaw) < 0.7f;
}
void World::Impl::drive_line(Agent& c, float v, float dt) {
    const glm::vec3 pos = c.pos, rear = c.rear; const float yaw = c.yaw, along = c.along; const glm::vec2 off = c.line_off; const float off_yaw = c.line_yaw;
    float sp = std::abs(c.speed);
    sp = std::max(0.0f, sp + std::clamp(v - sp, -3.0f * dt, 1.4f * dt));
    c.along = std::min(c.along + sp * dt, c.path_len);
    const float keep = std::exp(-sp * dt / 1.2f);
    const VBox on = site_box(c, 0.0f);
    if (const float l = glm::length(c.line_off); l > 1e-4f) c.line_off *= std::max(keep, 1.0f - 0.35f * sp * dt / l);      // (no more sideways than a car's nose goes)
    c.pos.x = on.c.x + c.line_off.x; c.pos.z = on.c.y + c.line_off.y;
    const float most = sp * dt / bay_turn::kRadius;          // (no tighter than a car park's tightest turn)
    c.yaw = wrap_pi(yaw + std::clamp(wrap_pi(on.yaw + c.line_yaw * keep - yaw), -most, most));
    c.line_yaw = wrap_pi(c.yaw - on.yaw);
    const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
    c.rear = c.pos - glm::vec3(f.x, 0.0f, f.y) * (kWheelbase * 0.5f);
    // (the wheels as they'd stand for this bend)
    const float bend = sp > 0.05f && dt > 0.0f ? wrap_pi(c.yaw - yaw) / (sp * dt) * (c.reverse ? -1.0f : 1.0f) : 0.0f;
    c.steer += std::clamp((sp > 0.05f ? std::clamp(std::atan(kWheelbase * bend), -kMaxSteer, kMaxSteer) : c.steer) - c.steer, -kSteerRate * dt, kSteerRate * dt);
    c.speed = c.reverse ? -sp : sp;
    if (!space) return;
    const bool ok = space->may_move(vs_box_of(c));
    space->note_blocked(vs_key_of(c), !ok, dt);
    if (!ok) { c.pos = pos; c.rear = rear; c.yaw = yaw; c.along = along; c.line_off = off; c.line_yaw = off_yaw; c.speed = 0.0f; }
    vs_publish(c);
}

// In its bay, everybody in: may it back out? (asked every step until it may)
bool World::Impl::site_backs(Agent& c) {
    if (!space || c.legs.empty() || !c.legs_rev.back()) return true;
    // (clear of who stands beside it now, not of who did when it came)
    const ParkDirector::Ground* mine = space->director().find(vs_key_of(c));
    if (mine && mine->given && lot_changed(c, true)) { space->director().release(vs_key_of(c)); mine = nullptr; }
    if (!mine) lot_out(c);
    const auto ground = [&] { return turn_out(vs_box_of(c), c.legs.back(), c.legs.size() > 1 ? &c.legs[c.legs.size() - 2] : nullptr, c.exit_len); };
    if (!space->director().ask(vs_key_of(c), 0.0f, ground)) return false;
    space->director().moving(vs_key_of(c), 0.0f, ground);
    c.back_len = poly_len(c.legs.back());
    return true;
}
void World::Impl::site_done(const Agent& c) { if (space) { space->director().release(vs_key_of(c)); space->director().unclaim(vs_key_of(c)); } }

// THE CAR PARKS this world's cars use: the fuel station's (in at one end of its aisle, out at the other) and the beach's (one aisle for both
// ways, with a dead end: who leaves backs toward the end of it).
World::Impl::Lot World::Impl::lot_of(const Agent& c) const {
    Lot P;
    if (c.b_car) {
        const beachcars::Park park{ bcars.mouth, bcars.into, bcars.length };
        P.in = { park.mouth, beachcars::at(park, park.length, 0.0f, park.mouth.y) };
        P.out = { P.in[1], bcars.way_out.empty() ? P.in[0] : bcars.way_out.front() };      // (the way out bends off before the mouth)
        for (const glm::vec4& b : bcars.bays) {
            Place p; p.kind = "bay"; p.p = glm::vec3(b); p.yaw = b.w; P.bays.push_back(p); P.open.push_back(beachcars::usable(park, p.p));
        }
        P.way_in = &bcars.way_in; P.way_out = &bcars.way_out;
        return P;
    }
    const auto aisle = paths.find("aisle"), in = paths.find("inpark"), out = paths.find("outpark");
    if (aisle == paths.end() || aisle->second.size() < 2 || in == paths.end() || out == paths.end()) return P;
    P.in = P.out = aisle->second; P.way_in = &in->second; P.way_out = &out->second; P.bays = bays;
    const float z0 = std::min(P.in.front().z, P.in.back().z), z1 = std::max(P.in.front().z, P.in.back().z);
    for (const Place& b : bays) P.open.push_back(b.p.z > z0 + kBayRunUp && b.p.z < z1 - 1.0f);
    return P;
}
int World::Impl::lot_user(const Agent& c, size_t bay) const { return !c.b_car ? bays[bay].user : bay < bcar_user.size() ? bcar_user[bay] : -1; }
void World::Impl::lot_take(Agent& c, int bay) {
    const int me = int(&c - agents.data());
    if (c.b_car) {
        if (bcar_user.size() != bcars.bays.size()) bcar_user.assign(bcars.bays.size(), -1);
        if (c.b_bay >= 0 && bcar_user[size_t(c.b_bay)] == me) bcar_user[size_t(c.b_bay)] = -1;
        if ((c.b_bay = bay) >= 0) bcar_user[size_t(bay)] = me;
        return;
    }
    if (c.bay >= 0 && bays[size_t(c.bay)].user == me) bays[size_t(c.bay)].user = -1;
    if ((c.bay = bay) >= 0) bays[size_t(bay)].user = me;
}
// A free bay he can turn into and back out of beside who stands there now, any of them; else any free one (-1: none).
int World::Impl::lot_pick(const Agent& c, const Lot& P) {
    int other = -1;
    const size_t n = P.bays.size(), first = n ? size_t(rng.pick(int(n))) : 0, step = n % 7 ? 7 : 5;      // (all of them, not one after its neighbour)
    for (size_t i = 0; i < n; ++i) {
        const size_t b = (first + i * step) % n;
        if (!P.open[b] || lot_user(c, b) >= 0 || !visit_clear(c, P.bays[b])) continue;
        float in = 0.0f, out = 0.0f;
        bay_way(c, P.bays[b], P.in, in);
        if (in >= kClear) bay_way(c, P.bays[b], P.out, out);
        if (std::min(in, out) >= kClear) return int(b);
        if (other < 0) other = int(b);
    }
    return other;
}
// The way to his bay: in from the road, the aisle, the turn. Made when he sets out and again before he turns in: others have come and gone.
void World::Impl::lot_in(Agent& c) {
    const Lot P = lot_of(c);
    const int mine = c.b_car ? c.b_bay : c.bay;
    if (mine < 0 || !P.way_in) return;
    float room = 0.0f;
    std::vector<glm::vec3> curve = bay_way(c, P.bays[size_t(mine)], P.in, room, &c.lot_seen);
    if (room < kClear) {
        if (const int b = lot_pick(c, P); b >= 0) { lot_take(c, b); curve = bay_way(c, P.bays[size_t(b)], P.in, room, &c.lot_seen); }
    }
    std::vector<glm::vec3> path = *P.way_in;
    path.insert(path.end(), curve.begin(), curve.end());
    c.path = smooth(path); c.path_len = poly_len(c.path);
    c.bay_len = c.turn_len = poly_len(smooth(curve)); c.exit_len = 0.0f;
    // (one aisle for both ways: from the corner of the street before it to his bay is one ground, and so is the way out)
    if (c.b_car) c.turn_len += glm::distance(curve.front(), P.in.front()) + kMouth;
}
// From his bay back to the road.
void World::Impl::lot_out(Agent& c) {
    const Lot P = lot_of(c);
    const int mine = c.b_car ? c.b_bay : c.bay;
    c.legs.clear(); c.legs_rev.clear(); c.exit_len = 0.0f;
    if (mine < 0 || !P.way_out) return;
    float room = 0.0f;
    const std::vector<glm::vec3> curve = bay_way(c, P.bays[size_t(mine)], P.out, room, &c.lot_seen);
    push_leg(c, std::vector<glm::vec3>(curve.rbegin(), curve.rend()), true);
    std::vector<glm::vec3> way{ curve.front() };
    const float aisle = glm::distance(curve.front(), P.out.back());
    if (aisle > 1.0f) way.push_back(P.out.back());
    way.insert(way.end(), P.way_out->begin(), P.way_out->end());
    push_leg(c, way);
    if (c.b_car) c.exit_len = aisle + kMouthOut;
}

// Who is parked round bay b, for a car that comes to it along the aisle (`t`). `next`: which of them in the bay just past it. Returned: them as one number.
uint32_t World::Impl::parked_by(const Agent& c, const Place& b, glm::vec2 t, std::vector<VBox>& beside, int& next) const {
    uint32_t all = 1;
    beside.clear(); next = -1;
    if (!space) return all;
    const uint32_t me = vs_key_of(c);
    std::vector<const VBox*> near; space->around(glm::vec2(b.p.x, b.p.z), 13.0f, near);
    for (const VBox* o : near) {
        const glm::vec2 d = o->c - glm::vec2(b.p.x, b.p.z);
        const float s = glm::dot(d, t);
        if (!(o->flags & kVsParked) || (o->flags & kVsPerson) || o->key == me || std::abs(o->y - b.p.y) > 2.0f || s < -11.0f || s > 4.0f) continue;
        if (s > 0.5f && glm::length(d) < 3.2f) next = int(beside.size());
        beside.push_back(*o); all += o->key * 2654435761u;
    }
    return all;
}
// Has somebody come or gone round its bay since its turn was chosen?
bool World::Impl::lot_changed(const Agent& c, bool out) const {
    const Lot P = lot_of(c);
    const int mine = c.b_car ? c.b_bay : c.bay;
    if (mine < 0 || (out ? P.out : P.in).size() < 2) return false;
    glm::vec3 dir; poly_at(out ? P.out : P.in, 0.0f, dir);
    std::vector<VBox> beside; int next;
    return parked_by(c, P.bays[size_t(mine)], glm::normalize(glm::vec2(dir.x, dir.z)), beside, next) != c.lot_seen;
}

// The way into bay b from the aisle, clear of the cars that stand there now (npc/bay_turn.h). `room`: how clear. `seen`: who they are.
std::vector<glm::vec3> World::Impl::bay_way(const Agent& c, const Place& b, const std::vector<glm::vec3>& aisle, float& room, uint32_t* seen) const {
    glm::vec3 dir; const glm::vec3 a0 = aisle.front(); poly_at(aisle, 0.0f, dir);
    const glm::vec2 t = glm::normalize(glm::vec2(dir.x, dir.z)), nose(std::sin(b.yaw), -std::cos(b.yaw)), to(b.p.x - a0.x, b.p.z - a0.z);
    const float u = glm::dot(to, t);
    const VBox me = vs_box_of(c);
    std::vector<VBox> beside; int next = -1;
    const uint32_t who = parked_by(c, b, t, beside, next);
    if (seen) *seen = who;
    const auto at = [&](float off, glm::vec3& p, glm::vec2& d) { if (u - off < 0.0f) return false; p = a0 + glm::vec3(t.x, 0.0f, t.y) * (u - off); p.y = b.p.y; d = t; return true; };
    const bay_turn::Turn w = bay_turn::choose(at, std::min(6.0f, u), b.p, nose, me.hl, me.hw, beside, next, kWheelbase);
    room = w.room;
    glm::vec3 p; glm::vec2 d;
    if (!at(w.off, p, d)) { p = a0; d = t; }
    return bay_turn::way(p, d, b.p, nose, w);
}

// ON FOOT: a step before the ground of somebody's turn, or before a car that has waited long enough for people who keep coming by, he does as he
// is told - or not (ParkDirector::Mind). Who is in it already walks on.
bool World::Impl::let_by(Agent& a, float dt) {
    const bool was = a.held_back; a.held_back = false;
    if (!space || a.hidden || a.gone > 0.0f || a.act || a.aside > 0.0f || a.mood != Mood::Calm || a.role == Runner || a.cm_bus >= 0 || !(was || a.pose == Pose::Walk)) return false;
    const ParkDirector& D = space->director();
    if (!D.anything_near(glm::vec2(a.pos.x, a.pos.z), 2.0f)) return false;
    const uint32_t key = vs_key(VSys::People, uint32_t(&a - agents.data()));
    const VBox now = vs_person(key, a.pos, a.yaw, 0.0f);
    VBox to = now; to.c += now.fwd();
    ParkDirector::Mind mind{ a.site_told };
    a.held_back = D.waits(mind, a.car >= 0 ? vs_key(VSys::Traffic, uint32_t(a.car)) : key, now, to, dt);
    a.site_told = mind.waited;
    if (a.held_back) { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; if (a.wp_on) drop_plan(a); }      // (his way is made anew from where he stands)
    return a.held_back;
}

}  // namespace vibe::npc
