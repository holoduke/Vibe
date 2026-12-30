// WHO TAKES THE TRAIN (2026-12-30; npc/train_ride.h has the ways, tests/test_train_ride.cpp; docs/systems/highmill.md "Who rides")
//
// `riders <n>` and `station <k>` in a platform's .nav: n people whose day is the line, beginning at its k-th stop. One comes out of the lift,
// waits - by a doorway, on the bench, looking over the city - gets on when the doors are open and everybody who gets off is out of them, sits down,
// rides to another stop, gets off there and goes home by that lift; a while later somebody else comes out of it.
//
// ON THE PLATFORM (tr 0) he is one of the site's people as any other: think_rider only says what he does next. BEHIND THE LIFT (tr 1) he is not
// there. IN THE TRAIN (tr 2 getting on, 3 in his seat, 4 getting off) his place follows from the line's clock alone (rider_place): the same
// in a step of the world and in a frame between two of them (World::views), wherever the car is by then. Nothing pushes him and nothing frightens
// him there. Where nobody is near a platform its people get on and off without being seen.
#include "npc/npc_impl.h"

namespace vibe::npc {

using namespace trainride;

void World::set_train(Line l) {
    Impl& w = *d_;
    w.train = std::move(l);
    w.train_taken.assign(size_t(std::max(0, w.train.trains) * kCarsMost), 0u);
}
void World::train_clock(double t) { d_->train_t = t; }

void World::Impl::add_riders(size_t zi, int limit) {
    const uint8_t zone = uint8_t(zi + 1);
    const auto want = zone_riders.find(zone);
    if (want == zone_riders.end() || !zone_station.count(zone)) return;
    for (int k = 0; k < want->second && int(agents.size()) < limit; ++k) {
        Agent a;
        a.kind = Kind::Person; a.role = Visitor; a.zone = zone; a.rider = true;
        a.look = dressed(uint8_t(zrng.pick(256)), Visitor);
        a.hidden = a.asleep = true; a.tr = 1; a.tr_t = zrng.range(0.f, 60.f);
        a.pos = zones[zi].centre;
        agents.push_back(a);
    }
}

int World::Impl::station_of(const Agent& a) const { const auto s = zone_station.find(a.zone); return s == zone_station.end() ? -1 : s->second; }
int World::Impl::spot_in(uint8_t zone, const char* kind) const {
    for (size_t i = 0; i < spots.size(); ++i) if (spots[i].zone == zone && spots[i].kind.starts_with(kind)) return int(i);
    return -1;
}

// Behind the lift, out of sight, until the next one comes out of it. By night there are fewer.
void World::Impl::rider_home(Agent& a, float least, float most) {
    release(a); drop_plan(a); a.tasks.clear(); a.route.clear();
    const float h = hours_of(a); const auto quiet = zone_nightlife.find(a.zone);
    const bool night = h < 6.f || h > 23.f;
    a.tr = 1; a.tr_home = false; a.hidden = true; a.own_floor = false; a.act = 0; a.act_t = 0; a.item = a.placed = 0; a.speed = a.walk_v = 0; a.pose = Pose::Stand; a.style = 0;
    a.tr_t = zrng.range(least, most) * (night ? 1.f / std::clamp(quiet == zone_nightlife.end() ? .3f : quiet->second, .1f, 1.f) : 1.f);
}
void World::Impl::rider_out(Agent& a) {
    const int door = spot_in(a.zone, "porch");
    if (door < 0) return;
    const Place& p = spots[size_t(door)];
    a.look = dressed(uint8_t(zrng.pick(256)), Visitor); a.item = uint8_t(zrng.chance(.35f) ? Item::Phone : zrng.chance(.2f) ? Item::Bag : Item::None);
    a.pos = p.p; a.yaw = p.yaw; a.at_node = p.node; a.hidden = false; a.tr = 0; a.tr_home = false; a.mood = Mood::Calm; a.show_snap = true;
}

// Its site wakes: most of them are out there already, where their waiting has taken them (nobody sees it begin).
void World::Impl::rider_start(Agent& a) {
    a.tr = 0; a.tr_home = false; a.hidden = false;
    const float r = zrng.uni();
    if (r < .3f || spot_in(a.zone, "porch") < 0) { rider_home(a, 1.f, 45.f); return; }
    std::vector<Task> plan; think_rider(a, plan);
    for (Task& t : plan) if (t.type == Sit || t.type == Stand) {
        const bool sit = t.type == Sit;
        const Place& s = sit ? seats[size_t(t.a)] : spots[size_t(t.a)];
        a.pos = s.p; a.yaw = s.yaw; a.pose = sit ? Pose::Sit : Pose::Stand; a.at_node = s.node;
        if (sit) { a.item = a.placed = 0; }
        t.time *= zrng.range(.4f, 1.f);
        a.tasks.push_back(t);
        return;
    }
    rider_home(a, 1.f, 20.f);
}

// s until the next train stands at that stop (0: it does); far: none is on its last leg to it.
float World::Impl::next_train(int stop) const {
    constexpr float far = 60.f;
    if (!train) return far;
    float best = far;
    for (int k = 0; k < train.trains; ++k) if (const Standing s = train.stand(k, line_now()); s.stop == stop && s.left > 9.0) best = std::min(best, float(std::max(0.0, -s.since)));
    return best;
}

void World::Impl::think_rider(Agent& a, std::vector<Task>& plan) {
    const int me = int(&a - agents.data()), door = spot_in(a.zone, "porch");
    if (a.tr_home && door >= 0) {      // (home: into the lift, and gone)
        if (glm::distance(a.pos, spots[size_t(door)].p) < .9f) { rider_home(a, 12.f, 70.f); return; }
        plan_stay(a, plan, false, door, .5f, Pose::Stand);
        return;
    }
    const float due = next_train(station_of(a)), r = zrng.uni();
    // (by a doorway when one is about to come; else now and then on the bench or at the glass, and to the doorway in time)
    if (due > 24.f && r < .62f) {
        const float t = due < 60.f ? due - 9.f : zrng.range(16.f, 40.f);
        if (r < .30f && zone_sit(a, plan, free_in_zone(seats, "bench", a.zone), std::max(t - 5.f, 10.f), std::max(t - 4.f, 11.f))) return;
        if (zone_stand(a, plan, r < .44f ? "group" : "terrace", t - 1.f, t)) return;
    }
    // (the free doorway nearest to him, mostly: not everybody at one end)
    int best = -1; float most = 1e9f;
    for (size_t i = 0; i < spots.size(); ++i) if (spots[i].zone == a.zone && spots[i].user < 0 && spots[i].kind == "trainside")
        if (const float d = glm::distance(spots[i].p, a.pos) + zrng.range(0.f, 16.f); d < most) { most = d; best = int(i); }
    if (best < 0) { zone_stand(a, plan, r < .5f ? "group" : "terrace", 6.f, 14.f); return; }
    spots[size_t(best)].user = me; a.spot = best;
    plan_stay(a, plan, false, best, 400.f, Pose::Stand);
}

// ---------------------------------------------------------------------------------------------- aboard
double World::Impl::line_now() const { return train_t + double(kStep) - double(acc); }      // (what this step makes is seen so much later: views())
uint32_t& World::Impl::car_taken(const Agent& a) { return train_taken[size_t(a.tr_train) * size_t(kCarsMost) + size_t(a.tr_car)]; }

// Where somebody who is aboard is at a moment of the line's clock.
World::Impl::Placed World::Impl::rider_place(const Agent& a, double t) const {
    const glm::mat4 M = train.car(a.tr_train, a.tr_car, t);
    const float s = float(std::max(0.0, t - a.tr_at));
    Passenger r = a.tr == 3 ? seated(a.tr_seat) : a.tr == 2 ? way_in(a.tr_seat, a.tr_door, a.tr_side, a.tr_from).trip.at(s) : way_out(a.tr_seat, a.tr_door, a.tr_side).trip.at(s);
    if (a.tr == 2 && s < .7f) r.yaw = a.tr_yaw + std::remainder(r.yaw - a.tr_yaw, 6.2831853f) * SeatTrip::ease(s / .7f);      // (from how he stood there)
    Placed q;
    q.pos = from_car(M, r.pos); q.yaw = wrap_pi(r.yaw + trainride::yaw_of(M)); q.speed = r.speed;
    if (r.progress < 1) {
        q.pos = from_car(M, r.feet); q.aim = from_car(M, r.aim);
        q.act = r.rising ? Act::StandUp : Act::SitDown; q.act_t = kActTime[int(q.act)] * r.progress;
    } else if (r.seat_lift > 0) { q.pos.y += r.seat_lift; q.pose = Pose::Sit; q.style = kStyleRider; }
    else q.pose = q.speed > .05f ? Pose::Walk : Pose::Stand;
    return q;
}
void World::Impl::rider_put(Agent& a, double t) {
    const Placed q = rider_place(a, t);
    a.pos = q.pos; a.yaw = q.yaw; a.speed = a.walk_v = q.speed; a.pose = q.pose; a.act = uint8_t(q.act); a.act_t = q.act_t; a.style = q.style;
    if (q.act != Act::None) a.aim = q.aim;
    a.own_floor = true; a.hidden = false;
    if (a.tr == 3) { passenger_ahead(size_t(&a - agents.data()), [&](float) { return seated(a.tr_seat); }); return; }
    const glm::mat4 M = train.car(a.tr_train, a.tr_car, t); const float turn = trainride::yaw_of(M);
    const SeatTrip trip = a.tr == 2 ? way_in(a.tr_seat, a.tr_door, a.tr_side, a.tr_from).trip : way_out(a.tr_seat, a.tr_door, a.tr_side).trip;
    passenger_ahead(size_t(&a - agents.data()), [&](float ahead) {      // (the car stands while anybody walks in it)
        Passenger r = trip.at(float(t - a.tr_at) + ahead); r.pos = from_car(M, r.pos); r.feet = from_car(M, r.feet); r.yaw += turn; return r; });
}
void World::Impl::rider_views(std::vector<View>& out) const {
    if (!train) return;
    for (size_t i = 0; i < agents.size() && i < out.size(); ++i) {
        const Agent& a = agents[i];
        if (!a.rider || a.tr < 2 || out[i].hidden) continue;
        const Placed q = rider_place(a, train_t); View& v = out[i];
        v.pos = q.pos; v.yaw = q.yaw; v.speed = q.speed; v.pose = q.pose; v.act = q.act; v.act_t = q.act_t; v.style = q.style;
        if (q.act != Act::None) v.aim = q.aim;
    }
}
void World::Impl::rider_seat(Agent& a, int k, int c, uint32_t salt) {      // (in a seat of that car from now on; tr stays 0 when it is full)
    a.tr_train = int8_t(k); a.tr_car = int8_t(c);
    const int s = pick_seat(car_taken(a), salt, train.kind(c), int(salt & 1u));
    if (s < 0) return;
    car_taken(a) |= 1u << s; a.tr_seat = int8_t(s); a.tr = 3; a.tr_home = false; a.asleep = a.hidden = false; a.own_floor = true;
}
int World::Impl::ride_to(int from) {      // (one of the other stops, the next ones more often)
    const int n = int(zone_station.size());
    return n < 2 ? from : (from + 1 + std::min(n - 2, int(float(n - 1) * zrng.uni() * zrng.uni() * 1.3f))) % n;
}

void World::Impl::train_tick() {
    if (!train || zone_station.empty()) return;
    const double t = line_now();
    Standing at[kTrainsMost]; const int n = std::min(train.trains, kTrainsMost);
    for (int k = 0; k < n; ++k) at[k] = train.stand(k, t);
    const auto zone_at = [&](int stop) { for (const auto& [z, s] : zone_station) if (s == stop) return z; return uint8_t(0); };
    const auto awake = [&](uint8_t z) { return z && size_t(z) <= zones.size() && zones[size_t(z) - 1].awake; };
    if (!train_begun) {      // (trains that run already are not empty)
        train_begun = true;
        for (Agent& a : agents) if (a.rider && a.tr < 2 && zrng.chance(.4f)) {
            release(a); a.tasks.clear();
            const int k = zrng.pick(n), c = zrng.pick(train.cars);
            rider_seat(a, k, c, uint32_t(&a - agents.data()) * 7919u);
            if (a.tr == 3) a.tr_to = int8_t(ride_to(std::max(at[k].stop, 0)));
        }
    }
    const auto out_at = [&](Agent& a, uint8_t z) {      // (off the train: one of that platform's people from now on)
        if (a.tr >= 2 && a.tr_seat >= 0) car_taken(a) &= ~(1u << a.tr_seat);
        a.tr_seat = -1; a.tr = 0; a.own_floor = false; a.zone = z ? z : a.zone; a.at_node = -1; a.tasks.clear(); a.route.clear(); a.act = 0; a.act_t = 0; a.style = 0;
    };
    // One doorway: who is in it or about to be.
    struct Door { bool leaving = false; double next = -1e9; };
    const auto door_of = [&](int k, int c, int d, const Agent* not_him) {
        Door q;
        for (const Agent& o : agents) {
            if (!o.rider || &o == not_him || o.tr < 2 || o.tr_train != k || o.tr_car != c || o.gone > 0) continue;
            if (o.tr == 3) { if (o.tr_to == at[k].stop && near_door(o.tr_seat) == d) q.leaving = true; continue; }
            if (o.tr_door != d) continue;
            const Ride r = o.tr == 2 ? way_in(o.tr_seat, d, o.tr_side, o.tr_from) : way_out(o.tr_seat, d, o.tr_side);
            if (o.tr == 4 && t - o.tr_at < double(r.clear)) q.leaving = true;
            q.next = std::max(q.next, o.tr_at + double(r.door + kApart));
        }
        return q;
    };
    for (Agent& a : agents) {
        if (!a.rider) continue;
        const uint32_t me = uint32_t(&a - agents.data());
        if (a.tr >= 2 && (a.fallen || a.gone > 0.f || a.taken || a.fight)) { out_at(a, 0); continue; }      // (somebody else's business now)
        if (a.gone > 0.f || a.fallen) continue;
        if (a.tr < 2 && a.asleep) {      // (nobody is near this platform: on when a train stands there, and nobody sees how)
            if ((a.tr_t -= kStep) > 0.f) continue;
            const int st = station_of(a);
            for (int k = 0; k < n && a.tr < 2; ++k) if (at[k].stop == st && at[k].since > 5.0 && at[k].left > 2.0) {
                rider_seat(a, k, int(me % uint32_t(train.cars)), me * 7919u + uint32_t(steps));
                if (a.tr == 3) a.tr_to = int8_t(ride_to(st));
                break;
            }
            if (a.tr < 2) { a.tr_t = 3.f; continue; }
        }
        if (a.tr == 1) { if (!a.asleep && (a.tr_t -= kStep) <= 0.f) rider_out(a); continue; }
        if (a.tr == 0) {      // he waits by a doorway: in, when it is his turn
            if (a.asleep || a.spot < 0 || a.tasks.empty() || a.tasks.back().type != TaskType::Stand || spots[size_t(a.spot)].kind != "trainside") continue;
            if (a.mood != Mood::Calm || a.talk_hold || a.taken || a.fight || a.act || a.tr_home) continue;
            const int st = station_of(a);
            for (int k = 0; k < n; ++k) {
                const Standing& s = at[k];
                if (s.stop != st || s.doors < .97f || !s.side) continue;
                int c = -1, d = 0; float near_ = 2.6f; glm::vec3 from(0.f);
                for (int q = 0; q < train.cars * 2; ++q) {
                    const glm::vec3 p = to_car(train.car(k, q / 2, t), a.pos);
                    if (const float e = std::abs(p.z - door_z(q & 1)); e < near_ && p.x * float(s.side) > kSide && std::abs(p.x) < 6.f) { near_ = e; c = q / 2; d = q & 1; from = p; }
                }
                if (c < 0) break;
                a.tr_train = int8_t(k); a.tr_car = int8_t(c);
                const int seat = pick_seat(car_taken(a), me * 31u + uint32_t(steps), train.kind(c), d);
                if (seat < 0) break;
                const Ride r = way_in(seat, d, s.side, from); const Door q = door_of(k, c, d, &a);
                if (q.leaving || t + double(r.door) < q.next || double(r.trip.total()) + .4 > s.left || double(r.door) + 3.4 > s.left) break;
                release(a); drop_plan(a); a.tasks.clear(); a.route.clear();
                car_taken(a) |= 1u << seat; a.tr_seat = int8_t(seat); a.tr_door = int8_t(d); a.tr_side = int8_t(s.side); a.tr_from = from; a.tr_yaw = wrap_pi(a.yaw - trainride::yaw_of(train.car(k, c, t)));
                a.tr = 2; a.tr_at = t; a.tr_to = int8_t(ride_to(st)); a.item = 0; a.placed = 0;
                break;
            }
            if (a.tr != 2) continue;
        }
        const Standing& s = at[a.tr_train];
        if (a.tr == 2 && t - a.tr_at >= double(way_in(a.tr_seat, a.tr_door, a.tr_side, a.tr_from).trip.total())) { a.tr = 3; a.tr_at = t; }
        if (a.tr == 3 && s.stop == a.tr_to && s.since > .5 && s.side) {
            const uint8_t z = zone_at(s.stop);
            if (!awake(z)) {      // (nobody is near that platform)
                if (s.since < 4.0) { rider_put(a, t); continue; }
                out_at(a, z); a.asleep = a.hidden = true; a.tr_t = zrng.range(20.f, 90.f);
                if (z) a.pos = zones[size_t(z) - 1].centre;
                continue;
            }
            const int d = near_door(a.tr_seat); const Ride r = way_out(a.tr_seat, d, s.side); const Door q = door_of(a.tr_train, a.tr_car, d, &a);
            if (double(r.door) + 3.2 < s.left && t + double(r.door) >= q.next) { a.tr = 4; a.tr_at = t; a.tr_door = int8_t(d); a.tr_side = int8_t(s.side); }
            else if (double(r.door) + 3.2 >= s.left) a.tr_to = int8_t(ride_to(s.stop));      // (too late: he gets off further on)
        }
        rider_put(a, t);
        if (a.tr == 4 && t - a.tr_at >= double(way_out(a.tr_seat, a.tr_door, a.tr_side).trip.total())) { out_at(a, zone_at(s.stop)); a.tr_home = true; }
    }
}

}  // namespace vibe::npc
