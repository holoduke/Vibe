// npc_step.cpp - The NPC engine's step: each agent's level of simulation (the brain), a car's step, the commuters' step, what is shown.
// (World::Impl's functions of this subject; the struct, its state and the map of the files: npc/npc_impl.h.)
#include "npc/npc_impl.h"
#include "npc/sports.h"
#include "npc/tow_rule.h"
#include "npc/truck_recovery.h"
#include "npc/pedestrian_contact.h"
#include "npc/shop_hours.h"
#include <string_view>
#include <unordered_set>

namespace vibe::npc { int g_crash_pieces = 0, g_crash_stops = 0; void crash_slide_counts(int& pieces, int& stops) { pieces = g_crash_pieces; stops = g_crash_stops; } }

namespace vibe::npc {

bool World::Impl::far_plain(const Agent& c) const {
    return c.cs == Cruise && c.gone <= 0.0f && !c.bus && c.cls != Police && !c.siren && c.ov == 0 && c.yield <= 0.0f && c.spook <= 0.0f && c.jam <= 0.0f && c.held <= 0.0f
        && c.far_hold <= 0.0f && std::abs(c.lat - kLane) < 0.4f && std::abs(c.lat_cmd - kLane) < 0.05f && !c.driverless && c.shaken <= 0.0f && !c.turning && !c.round_on
        && !c.man.on && !c.man_ticket && c.call == 0 && c.call_route == 0;
}

void World::Impl::car_need(const Agent& c, Lod& floor, Lod& ceil) const {
    if (c.gone > 0.0f) { ceil = Lod::Far; return; }                                       // (not in the world: a timer)
    if (glm::dot(c.knock, c.knock) > 1e-4f || std::abs(c.knock_w) > 1e-3f) { floor = Lod::Full; return; }      // (struck: it slides)
    switch (c.cs) {
    case Parked: ceil = Lod::Far; return;
    case Waiting: ceil = Lod::Medium; return;                                             // (at a pump, in a bay: it waits for its people)
    case OnPath: case OnRoute: floor = Lod::Full; return;                                 // (on the site's ways, a police car off the course: to the decimetre)
    default: break;
    }
    if (c.driverless) { if (std::abs(c.speed) < 0.05f) ceil = Lod::Far; else floor = Lod::Full; return; }
    // (a manoeuvre, a call, a bus at its stop with people at its door: every step)
    if (c.cs == Approach || c.turning || c.round_on || c.man.on || c.man_ticket || c.call || c.call_route || c.shaken > 0.0f || (c.bus && (c.bus_wait > 0.0f || c.bus_at >= 0))) { floor = Lod::Full; return; }
    floor = far_plain(c) ? Lod::Far : Lod::Medium;
}

void World::Impl::person_need(const Agent& a, Lod& floor, Lod& ceil, glm::vec3& at) const {
    if (a.asleep || a.gone > 0.0f) { ceil = Lod::Far; return; }
    if (a.clearing_pad || (pad.active && !a.hidden && pad.contains(a.pos))) { floor = Lod::Full; return; }
    if (a.mood != Mood::Calm || a.fear > 0.0f || a.taken || a.traffic_step.active() || a.aside > 0.0f || a.role == Officer) { floor = Lod::Full; return; }
    if (a.hidden) {                                                                       // (in a car: where the car is)
        if (a.car >= 0 && size_t(a.car) < agents.size()) at = agents[size_t(a.car)].pos;
        if (a.role == Commuter) floor = Lod::Medium;
        return;
    }
    if (a.role == Commuter || a.role == Runner || (a.role == Hiker && a.hk_on) || a.leave > 0.0f) { floor = Lod::Medium; return; }
    if (a.act != 0 || a.pose == Pose::Walk || a.pose == Pose::Run || !a.route.empty() || a.walk_v > 0.01f || std::abs(a.yaw_rate) > 0.2f) floor = Lod::Medium;      // (yaw_rate: turning round where he stands - not left half way round)
}

void World::Impl::brain_place() {
    brain.set_eyes(eyes, eye_dirs);
    while (aslot.size() < agents.size()) aslot.push_back(brain.add(agents[aslot.size()].kind == Kind::Car ? Brain::Kind::Car : Brain::Kind::Person));
    while (zone_slot.size() < zones.size()) zone_slot.push_back(brain.add(Brain::Kind::Site));
    for (size_t z = 0; z < zones.size(); ++z) brain.place(zone_slot[z], zones[z].centre, Lod::Far, Lod::Full, zones[z].radius);
    for (size_t i = 0; i < agents.size(); ++i) {
        const Agent& a = agents[i];
        Lod floor = Lod::Far, ceil = Lod::Full;
        glm::vec3 at = a.pos;
        if (a.kind == Kind::Car) car_need(a, floor, ceil); else person_need(a, floor, ceil, at);
        brain.place(aslot[i], at, floor, ceil, 0.f, a.asleep && a.kind==Kind::Person);
    }
    if (commute) commute->brain_place();
}

// (a plan - npc/walk_path.h - that was not followed in a step is dropped: whatever he does now, it is not that walk)
void World::Impl::step_person_at(Agent& a, float dt) {
    a.ped = false;
    auto one = [&](float h) { a.wp_used = false; step_person(a, h); if (a.wp_on && !a.wp_used) drop_plan(a); };
    if (dt <= 0.25f) { one(dt); return; }
    const bool moving = a.act != 0 || a.pose == Pose::Walk || a.pose == Pose::Run || !a.route.empty() || a.walk_v > 0.01f || a.role == Commuter || a.role == Runner
        || a.role == Hiker || a.role == Officer || a.taken || a.aside > 0.0f || a.leave > 0.0f;
    if (!moving) { one(dt); return; }
    const int n = int(std::ceil(dt / 0.2f - 1e-3f));
    for (int k = 0; k < n; ++k) one(dt / float(n));
}

bool World::Impl::cruise_far(Agent& c, float dt) {
    const int me = int(&c - agents.data());
    glm::vec3 lp; glm::vec2 lf;
    if (!lane_at(c, c.s, lp, lf, 0.0f)) return false;
    {   // (where along the road it is - as the whole step does)
        const glm::vec2 rel(c.pos.x - lp.x, c.pos.z - lp.z);
        c.s = wrap_s(c.s + glm::dot(rel, lf) * float(c.dir));
        c.lat = glm::dot(rel, glm::vec2(-lf.y, lf.x));
    }
    const float me_v = std::abs(c.speed);
    const float reach = me_v * dt + c.accel * dt * dt + me_v * me_v / (2.0f * 2.4f) + 100.0f;
    for (const Thing& t : things) {
        if (t.key == me) continue;
        const Rel r = rel_of(c, t);
        if (t.siren && std::abs(r.gc) < 300.0f) return false;
        if (r.gc < -40.0f || r.gc > reach) continue;
        if (r.lat > -0.4f - t.hw) return false;                    // (on my side of the middle, or over it: mine to deal with)
    }
    for (const glm::vec3& wk : all_w) if (std::abs(wk.x - c.pos.x) < reach && std::abs(wk.z - c.pos.z) < reach) return false;
    for (const Closed& cl : closed) { const float d = sdiff(cl.s, c.s) * float(c.dir); if (cl.dir == c.dir && d > -10.0f && d < reach + 260.0f) return false; }
    for (const ExtClosed& cl : ext_closed) { const float d = sdiff(cl.s, c.s) * float(c.dir); if (cl.dir == c.dir && d > -10.0f && d < reach + 260.0f) return false; }
    if (space && space->siren_near(glm::vec2(c.pos.x, c.pos.z), 300.0f, vs_key_of(c))) return false;
    if (space) {                                                   // (PEOPLE FIRST: anybody on foot near the stretch it would drive - the whole rules look out for him)
        const glm::vec2 mid = glm::vec2(c.pos.x, c.pos.z) + glm::vec2(lf.x, lf.y) * (0.5f * reach);
        space->around(mid, 0.5f * reach + 25.0f, far_nb);
        for (const VBox* o : far_nb) if (o->flags & kVsPerson) return false;
    }
    if (c.dir > 0 && site) {                                       // (the service station: the whole step makes up its mind, kDecide before the way in)
        float to_in = (s_in - c.s) * float(c.dir);
        if (to_in < 0.0f) to_in += road.length;
        if (to_in > kDecide + 30.0f && to_in < road.length - 30.0f) c.decided = false;
        if (!c.decided && to_in < kDecide + reach) return false;
    }
    // the timers of the whole step that run while it cruises
    c.ov_cool = std::max(0.0f, c.ov_cool - dt); c.round_cool = std::max(0.0f, c.round_cool - dt);
    c.visit = 0.0f; c.lead_key = -1; c.lead_gap = 0.0f; c.round_t = 0.0f; c.hard = false; c.reverse = false;
    float s = c.s, sp = me_v, ok_s = c.s, ok_sp = me_v, since_guard = 0.0f;
    bool held = false;
    const glm::vec3 g_pos = c.pos, g_rear = c.rear; const float g_yaw = c.yaw;
    glm::vec3 p = c.pos; glm::vec2 f = lf;
    const int steps = std::max(1, int(dt / 0.1f + 0.5f));
    const float h = dt / float(steps);
    const float cruise=road_conditions(me).speed(c.v_want);
    for (int i = 0; i < steps && !held; ++i) {
        float v = cruise;
        // (a bend ahead: down to the speed it can be taken at, in good time - as the whole step)
        for (float d : { 25.0f, 50.0f, 80.0f, 120.0f, 170.0f, 230.0f, 300.0f }) {
            if (d > 40.0f + sp * sp / 4.4f) break;
            glm::vec3 p0, p1; glm::vec2 d0, d1;
            if (!road.at(wrap_s(s + (d - 8.0f) * float(c.dir)), p0, d0) || !road.at(wrap_s(s + (d + 8.0f) * float(c.dir)), p1, d1)) break;
            const float kappa = std::abs(d0.x * d1.y - d0.y * d1.x) / 16.0f;
            if (kappa < 1e-4f) continue;
            v = std::min(v, std::sqrt(c.side / kappa + 2.0f * 2.2f * std::max(d - 14.0f, 0.0f)));
        }
        sp = std::max(0.0f, sp + std::clamp(v - sp, -kBrake * h, c.accel * h));
        s = wrap_s(s + sp * h * float(c.dir));
        since_guard += sp * h;
        if (since_guard >= 4.0f || i + 1 == steps) {
            since_guard = 0.0f;
            if (!lane_at(c, s, p, f, kLane)) { held = true; break; }
            c.pos = p; c.yaw = yaw_of(f);
            if (!space || space->may_move(vs_box_of(c))) { ok_s = s; ok_sp = sp; }
            else held = true;
        }
    }
    if (held) { sp = 0.0f; c.far_hold = 3.0f; } else sp = ok_sp;
    if (!lane_at(c, ok_s, p, f, kLane)) { c.pos = g_pos; c.rear = g_rear; c.yaw = g_yaw; return false; }
    c.s = ok_s; c.pos = p; c.yaw = yaw_of(f); c.speed = sp; c.steer = 0.0f;
    c.lat = c.lat_cmd = kLane;
    c.rear = c.pos - glm::vec3(f.x, 0.0f, f.y) * (kWheelbase * 0.5f);
    c.pose = Pose::Drive;
    if (space) { space->note_blocked(vs_key_of(c), held, dt); vs_publish(c); }
    return true;
}

void World::Impl::step_car(Agent& c, float dt) {
    // THE BRAIN (npc/brain.h): a second at once (FAR) - carried along if it is alone on its stretch (cruise_far), else
    // the whole rules in fifths of a second (they are written for short steps: a second's move in one piece is
    // further than the car looks ahead). A fifth (MEDIUM) and a tenth (FULL): the whole rules as they are.
    if (dt > 0.25f && c.gone <= 0.0f && (c.cs == Cruise || c.cs == Approach || c.cs == OnPath || c.cs == OnRoute)) {
        c.far_hold = std::max(0.0f, c.far_hold - dt);
        if (far_plain(c) && cruise_far(c, dt)) return;
        const int n = int(std::ceil(dt / 0.2f - 1e-3f));
        for (int k = 0; k < n; ++k) step_car(c, dt / float(n));
        c.far_hold = std::max(c.far_hold, 3.0f);
        return;
    }
    if (dt <= 0.25f) c.far_hold = std::max(0.0f, c.far_hold - dt);
    if (c.b_car && beach_car_step(c, dt)) return;      // (THE BEACH GUESTS' CARS, npc_beach.cpp: at home, standing in its bay, taken - the driving is OnPath's, below)
    if (c.gone > 0.0f) { c.gone -= dt; if (c.gone <= 0.0f) { respawn(c); c.hidden = c.gone > 0.0f; } return; }
    if (c.spook > 0.0f) { c.spook -= dt; if (c.spook <= 0.0f && c.v_base > 0.0f) { c.v_want = c.v_base; c.v_base = 0.0f; } }      // (THE CROWD: a shot near - for a while faster on the road)
    const int me = int(&c - agents.data());
    // Struck (push_car): it slides and turns, less and less.
    c.crash_hold = std::max(0.0f, c.crash_hold - dt);
    if (glm::dot(c.knock, c.knock) > 1e-4f || std::abs(c.knock_w) > 1e-3f) {
        // (2026-12-12, round 3: in pieces of at most 0.3 m - a step of 0.1 s at 22 m/s went 2 m, over a rail; the static
        //  world stops it - car_slide::slide_blocked; on its lane the driver steers along it while he brakes - steer_back)
        const int n = std::clamp(int(std::ceil(glm::length(c.knock) * dt / 0.3f)), 1, 12);
        const float h = dt / float(n);
        for (int k = 0; k < n && (glm::dot(c.knock, c.knock) > 1e-4f || std::abs(c.knock_w) > 1e-3f); ++k) {
            const glm::vec3 p0 = c.pos; const float y0 = c.yaw;
            c.pos.x += c.knock.x * h; c.pos.z += c.knock.y * h;
            c.yaw = wrap_pi(c.yaw + c.knock_w * h);
            if (c.cs == Cruise || c.cs == Approach) {
                glm::vec3 lp; glm::vec2 lf;
                if (lane_at(c, c.s, lp, lf, 0.0f)) c.yaw = wrap_pi(car_slide::steer_back(c.yaw, yaw_of(lf), c.knock_w, c.knock_loose, h));
            }
            const glm::vec2 f0(std::sin(y0), -std::cos(y0)), f1(std::sin(c.yaw), -std::cos(c.yaw));
            // (2026-12-09: never into anything - the guard, as for the commuters' cars; it stops there)
            // (crashes round 5: a car the driven car's cage is pushing - crash_hold - is not stopped at a players' car by the guard: in a head-on its
            //  momentum carries it INTO the striker, the cage's contact holds the two apart, and the guard zeroed its whole slide - the struck
            //  1700 kg estate stood where it was hit instead of going on at ~5 m/s)
            uint32_t blk = 0;
            const bool held = c.crash_hold > 0.0f;
            const bool guard_stops = space && !space->may_move(vs_box_of(c), &blk, [held](const VBox& o) { return held && vs_sys(o.key) == VSys::Player; });
            if (held) { ++g_crash_pieces; if (guard_stops) ++g_crash_stops; }      // (counted for the engine's VIBE_LOG_CRASH4 trace: crash_slide_counts)
            if (guard_stops || ((car_slide::slide_blocked(solid, p0, f0, c.pos, f1) || car_slide::kerb_blocked(ground_h, p0, f0, c.pos, f1)))) {      // (2026-12-13: nor up a kerb or a bank - kerb_blocked)
                c.pos = p0; c.yaw = y0; c.knock = glm::vec2(0.0f); c.knock_w = 0.0f;
            }
            const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
            c.rear = c.pos - glm::vec3(f.x, 0.0f, f.y) * (kWheelbase * 0.5f);
            // (it rolls along its axis while its brakes are let go, scrubs across it: npc/car_slide.h)
            car_slide::step(c.knock, c.knock_w, f, c.knock_loose, h);
        }
    }
    // Its driver was shot (World::kill): it rolls to a stop where it is going (the branches
    // below, with no speed asked for); once it stands the others get out, and two minutes
    // later it is cleared away - nothing may stand for good.
    if (c.regional) {
        // Keep the displaced shuttle until it stops and the player leaves the apron.
        if (glm::dot(c.knock,c.knock)<=1e-4f && std::abs(c.knock_w)<=1e-3f && !watched(c.pos,200.f))
            c.shaken=std::max(0.f,c.shaken-dt);
        return;
    }
    const bool ordinary=!c.bus && !c.b_car && c.cls!=Police && !c.siren && !c.call && !c.call_route && !c.out;
    const bool driving=ordinary && !c.driverless && c.crash_hold<=0.f &&
        (c.cs==Cruise || c.cs==Approach || (c.cs==OnPath && c.leaving));
    auto& progress=c.recovery_watch;
    if (!c.driverless) progress.sample(c.pos,dt,driving);
    if (c.driverless && (std::abs(c.speed) < 0.05f || c.cs == Waiting || c.cs == Parked)) {
        c.speed = 0.0f; c.pose = Pose::Park;
        if (c.abandoned <= 0.0f) { put_out(c); progress={}; }
        c.abandoned += dt;
        // Count the traffic planner's unsuccessful attempts before the
        // driver left. A moving wreck must finish its slide first.
        const bool truck_due = car_kind(c.look) == kTruck && c.cs == Cruise &&
            c.crash_hold <= 0.0f && glm::length(c.knock) < 0.1f &&
            truck_wreck_due(glm::distance(c.still_p,c.pos) <= 2.0f ? c.still_t : 0.0f, c.abandoned);
        const bool settled=c.crash_hold<=0.f && glm::dot(c.knock,c.knock)<.01f && std::abs(c.knock_w)<.05f;
        if (!settled) progress.unseen=0.f;
        else if (cleared_wrecks.size()<32 &&
                 recover_wreck(progress,dt,c.abandoned,120.f,c.pos,brain,space,truck_due)) {
            cleared_wrecks.push_back(me);
            car_leaves(c,20.f);
        }
        return;
    }
    c.visit = (c.cs == OnPath || c.cs == Waiting) ? c.visit + dt : 0.0f;
    // A closed queue may have no head. After a longer grace period remove
    // one unseen obstruction, including an approach or a failed reverse.
    if (driving && progress.elapsed>40.f) {
        const bool quiet=progress.quiet(dt,road_unseen(brain,c.pos));
        const bool queue=c.cs==Cruise && c.lead_key>=0 && c.lead_gap<20.f;
        const bool trapped=recovery::stranded(progress.elapsed,c.speed,queue,c.shaken>0.f);
        // Keep the earlier exits for an empty car physically blocked on
        // the road, or a finished visit trapped in a narrow parking aisle.
        const bool empty=c.riders[0]<0 && c.riders[1]<0 && c.riders[2]<0;
        const bool blocked=c.cs==Cruise && empty &&
            (c.jam>kJamLeave || (space && space->blocked_for(vs_key_of(c))>60.f));
        const bool aisle=c.cs==OnPath && c.bay>=0 && c.stuck>60.f;
        if (quiet && (trapped || ((blocked || aisle) && !watched(c.pos,250.f))) &&
            brain.recovery_zones.claim(c.pos,brain.steps())) {
            clog << "[recovery] traffic " << me << " stalled for " << int(progress.elapsed) << " s\n";
            car_leaves(c,40.f);
            return;
        }
    }
    switch (c.cs) {
    case Parked: c.speed = 0.0f; c.pose = Pose::Park; break;
    case Cruise: case Approach: {
        // Where along the road it is: the place on its lane beside it (its own wheels took it
        // there - round the inside of a bend that is fewer metres than round the outside).
        // (and how far right of the centre line)
        glm::vec3 lp; glm::vec2 lf;
        if (!lane_at(c, c.s, lp, lf, 0.0f)) break;
        {
            const glm::vec2 rel(c.pos.x - lp.x, c.pos.z - lp.z);
            c.s = wrap_s(c.s + glm::dot(rel, lf) * float(c.dir));
            c.lat = glm::dot(rel, glm::vec2(-lf.y, lf.x));
        }
        // the others on the road: behind the one in front, past it when that can be done (THE TRAFFIC)
        // (turning round in the road: three moves within the asphalt - TURNING ROUND IN THE ROAD)
        if (c.round_on) {
            const int r = c.turning ? 0 : round_planned(c, dt);
            if (r == 1 && c.round_key == kRecoverPass) planner.turns().hold(vs_key_of(c), planner.now());
            else if (r == 1) planner.passages().hold(vs_key_of(c));
            if (r == 1) { c.pos.y = lp.y; c.pose = Pose::Drive; break; }
            if (c.man.on) { planner.show(vs_key_of(c), nullptr); c.man.end(); }
            if (c.man_ticket) { planner.cancel(c.man_ticket); c.man_ticket = 0; }
            if (c.round_key == kRecoverPass) {
                // A failed attempt to rejoin traffic says nothing about the road being closed.
                // Keep the pass active and let the next attempt see a fresh snapshot of the gap.
                planner.turns().drop(vs_key_of(c));
                c.round_on = false; c.round_st = 0; c.round_t = 0.0f; c.round_cool = 3.0f;
                c.reverse = false; c.speed = 0.0f; c.lat_cmd = c.lat;
                if (r == 2) {
                    if (c.ov) ++n_given_up;
                    c.ov = 0; c.ov_hole = false; c.ov_cool = 5.0f; c.held = 0.0f;
                    c.jam = 0.0f; c.still_t = 0.0f; c.still_p = c.pos;
                }
                break;
            }
            if (r == 0) planner.passages().yield(vs_key_of(c));
            // (THE JAM LADDER's last rung: parked off the lane - it is left there, driverless; no place: it waits and looks again)
            if (c.park_on) {
                c.park_on = false;
                if (r == 2) {
                    c.driverless = true; c.speed = 0.0f; ++n_parked;
                    if (planner.logging()) { char b[160]; std::snprintf(b, sizeof(b), "[jam] traffic %d parked off the lane at (%.0f, %.0f) and is left there", me, double(c.pos.x), double(c.pos.z)); planner.say(b); }
                }
                else if (c.park_fail < 255) ++c.park_fail;      // (no way to a place off the lane: counted - npc_traffic's "cannot move at all")
                c.park_cool = r == 2 ? 30.0f : 12.0f;
                c.round_on = false; c.round_st = 0; c.round_t = 0.0f; c.round_cool = r == 2 ? 5.0f : 30.0f; c.ov = 0; c.held = 0.0f; c.lat_cmd = c.lat; c.reverse = false;
                break;
            }
            if (r == 0 && !c.turning && c.round_key >= 0) {
                bool have = false;
                const int me_i = int(&c - agents.data());
                for (Closed& cl : closed) if (cl.key == c.round_key && cl.dir == c.dir) { cl.t = 90.0f; if (cl.car != me_i) { ++cl.fails; cl.car = me_i; } have = true; }
                if (!have) {
                    Closed cl{ c.round_key, c.round_at_s, c.dir, 90.0f }; cl.car = me_i;
                    glm::vec3 q; glm::vec2 qd;
                    if (road.at(wrap_s(c.round_at_s), q, qd)) { cl.p = glm::vec2(q.x, q.z); cl.d = qd * float(c.dir); closed.push_back(cl); }
                }
            }
            c.round_on = false; c.round_st = 0; c.round_t = 0.0f; c.round_cool = r == 2 ? 5.0f : 45.0f; c.ov = 0; c.held = 0.0f; c.lat_cmd = c.lat; c.reverse = false;
            if (r == 2) {
                c.jam = 0.0f; ++n_rounded;
                // (WHAT it went round - the road's point where the thing stood - and the way it drove: Manoeuvre::note_round)
                glm::vec3 q; glm::vec2 qd;
                if (road.at(wrap_s(c.round_at_s), q, qd)) planner.note_round(glm::vec2(q.x, q.z), qd * float(c.dir));
                else planner.note_round(glm::vec2(c.pos.x, c.pos.z));
            }
        }
        if (c.turning && c.turn.on) {
            if (space) planner.turns().hold(vs_key_of(c), planner.now());      // (its turn token while it turns)
            glm::vec3 cp; glm::vec2 cd;
            if (road.at(wrap_s(c.s), cp, cd) && turn_on(c, glm::vec2(cp.x, cp.z), cd * float(c.dir), kTurnHalf, dt)) { c.pos.y = lp.y; break; }
            c.turning = false; c.turn.on = false;
        }
        float lat_want = kLane;
        float v = traffic(c, dt, lat_want);
        if (c.cs == OnRoute) break;  // a connecting road around stationary traffic
        // Keep a route change or a bus stop from taking over while the planner starts.
        if (c.round_on && c.round_key == kRecoverPass) { c.speed = 0.0f; c.pos.y = lp.y; break; }
        if (c.call) v = police_on_call(c, dt, v, lat_want);      // (THE POLICE ON A CALL)
        if (c.bus) v = bus_speed(c, v, dt, lat_want);
        // (an island in the middle: the lanes run further out beside it, and nobody passes over the middle there - World::set_islands)
        if (!islands.empty()) if (const float ip = island_push(c.s); ip > 0.0f) lat_want = std::max(lat_want, kLane + ip);
        // (PEOPLE FIRST. Until 2026-12-04 not for a car with its siren on, "whom everybody hears" - and twice in two
        //  runs a police car at 20 m/s went through the people who walk from the bus to their work across the highway
        //  at (1675, 720): two and three struck at once. A siren clears CARS out of the way; for people it brakes.)
        if (space) {
            // (at the station's mouths and on its way in: slower for them, never stopped by this rule - there its own people
            //  stand at its doors and those of the car behind, and the site's look makes them step aside; stopped here it
            //  stood for good among them with the whole course behind it)
            const bool mouth = c.cs != Cruise || (site && (std::abs(sdiff(c.s, s_in)) < 40.0f || std::abs(sdiff(c.s, s_out)) < 40.0f));
            v = std::min(v, std::max(people_step(c.ppl_look, c.ppl_cap, c.ppl_held, *space, vs_box_of(c), glm::vec2(std::sin(c.yaw), -std::cos(c.yaw)), std::abs(c.speed), dt), mouth ? 1.2f : 0.0f));
        }
        float to_in = (s_in - c.s) * float(c.dir);
        if (to_in < 0.0f) to_in += road.length;
        if (c.dir > 0 && site) {
            if (to_in > kDecide + 30.0f && to_in < road.length - 30.0f) c.decided = false;
            if (!c.decided && c.cs == Cruise && to_in < kDecide) {
                c.decided = true;
                // (not the police, and nobody who is out passing somebody)
                if (c.cls != Police && !c.bus && c.ov == 0 && rng.chance(0.38f) && kCarKind[car_kind(c.look)].station) plan_visit(c);      // (a truck does not fit)
            }
            // (off the throttle and on the brake in good time: 7 m/s where it turns in)
            if (c.cs == Approach) v = std::min(v, std::sqrt(49.0f + 2.0f * 1.9f * to_in));
        }
        if (c.cs == Approach && !c.driverless && (to_in <= std::abs(c.speed) * dt + 0.5f || to_in > road.length - 20.0f)) {
            if (visit_accessible(c)) { begin_leg(c); break; }
            // Something took the space during the approach. Stay in lane
            // and keep the decision until the next lap, with the same riders.
            release_visit(c);
            c.legs.clear(); c.legs_rev.clear();
            c.cs=Cruise; c.decided=true;
        }
        const float look = std::clamp(std::abs(c.speed) * 0.75f, 5.0f, 30.0f);
        WalkerPass::Aim pass;
        if (space && (!walkers.empty() || c.walker_pass.active()) && c.cs == Cruise &&
            !c.driverless && !c.bus && !c.call && !c.turning && !c.ov && !c.round_on &&
            c.shaken <= 0.f && lat_want == kLane && kCarKind[car_kind(c.look)].half_l <= 3.2f) {
            const auto lane = [&](float ds, glm::vec3& p, glm::vec2& d) {
                const float s = wrap_s(c.s + ds * float(c.dir));
                if (site && (std::abs(sdiff(s, s_in)) < 12.f || std::abs(sdiff(s, s_out)) < 12.f)) return false;
                return (islands.empty() || island_push(s) <= 0.f) && lane_at(c, s, p, d);
            };
            pass = c.walker_pass.step(*space, vs_box_of(c), walkers, dt, look, lane, solid);
            lat_want += pass.shift;
            v = std::min(v, pass.speed);
        } else c.walker_pass.reset();
        // Keep stopping for everyone except a player already clear of our flank.
        // (his lane ahead, every 3 m, found once and only when somebody is near)
        glm::vec2 ahead[31]; int n_ahead = -1;
        for (int i = 0; i < int(all_w.size()); ++i) {
            if (i == pass.clear) continue;
            const glm::vec3& wk = all_w[i];
            if (std::abs(wk.x - c.pos.x) > 95.0f || std::abs(wk.z - c.pos.z) > 95.0f || std::abs(wk.y - c.pos.y) > 4.0f) continue;
            if (n_ahead < 0)
                for (n_ahead = 0; n_ahead < 31; ++n_ahead) {
                    glm::vec3 q; glm::vec2 qf;
                    if (!lane_at(c, c.s + 3.0f * float(n_ahead) * float(c.dir), q, qf, c.lat_cmd)) break;
                    ahead[n_ahead] = glm::vec2(q.x, q.z);
                }
            for (int k = 0; k < n_ahead; ++k)
                if (glm::distance(ahead[k], glm::vec2(wk.x, wk.z)) < 2.3f) { v = std::min(v, walker_speed(3.0f * float(k))); break; }
        }
        // (a bend ahead: down to the speed it can be taken at, in good time - the faster the
        //  driver, the further he has to look)
        {
            const float side = c.siren ? std::max(c.side, 5.0f) : c.side, sp = std::abs(c.speed);
            for (float d : { 25.0f, 50.0f, 80.0f, 120.0f, 170.0f, 230.0f, 300.0f }) {
                if (d > 40.0f + sp * sp / 4.4f) break;
                glm::vec3 p0, p1; glm::vec2 d0, d1;
                if (!road.at(wrap_s(c.s + (d - 8.0f) * float(c.dir)), p0, d0) || !road.at(wrap_s(c.s + (d + 8.0f) * float(c.dir)), p1, d1)) break;
                const float kappa = std::abs(d0.x * d1.y - d0.y * d1.x) / 16.0f;
                if (kappa < 1e-4f) continue;
                v = std::min(v, std::sqrt(side / kappa + 2.0f * 2.2f * std::max(d - 14.0f, 0.0f)));
            }
        }
        if (c.driverless || c.shaken > 0.0f) v = 0.0f;
        c.shaken = std::max(0.0f, c.shaken - dt);
        c.hard = !c.driverless && v < std::abs(c.speed) - 3.0f;                 // (far too fast for what is ahead: everything the brakes have)
        // (where it steers to moves across the road no faster than a driver changes lanes)
        {
            const float rate = (c.ov == 1 && c.ov_hole) ? 2.2f : c.ov ? std::clamp(0.6f + 0.07f * std::abs(c.speed), 1.0f, 1.7f) : std::clamp(0.3f + 0.06f * std::abs(c.speed), 0.4f, 1.3f);
            // (a bus into or out of its bay steers across as briskly as a bus does: the bay is only so long)
            const float rate_b = pass.steering ? WalkerPass::shift_rate :
                (c.bus && std::abs(lat_want - c.lat_cmd) > 1.2f) ? std::max(rate, 1.2f) : rate;
            c.lat_cmd += std::clamp(lat_want - c.lat_cmd, -rate_b * dt, rate_b * dt);
        }
        // (it looks further ahead the faster it goes: at 40 m/s seventeen metres is under half a second)
        glm::vec3 tp; glm::vec2 tf;
        if (!lane_at(c, c.s + look * float(c.dir), tp, tf, c.lat_cmd)) break;
        c.reverse = false;
        drive(c, tp, v, dt);
        c.hard = false;
        c.pos.y = lp.y + (tp.y - lp.y) * std::min(1.0f, std::abs(c.speed) * dt / look);
        c.pose = (c.driverless || c.call_out) ? Pose::Park : Pose::Drive;      // (a police car whose officer is out at a scene: nobody at the wheel)
        break; }
    case OnPath: {
        // How far along its line it is: the nearest point of it, never backwards.
        const glm::vec3 ref = c.reverse ? c.rear : c.pos;
        for (int k = 0; k < 60 && c.along < c.path_len; ++k) {
            glm::vec3 d0;
            const glm::vec3 a = poly_at(c.path, c.along, d0), b = poly_at(c.path, std::min(c.along + 0.2f, c.path_len), d0);
            const glm::vec2 da(a.x - ref.x, a.z - ref.z), db(b.x - ref.x, b.z - ref.z);
            if (glm::dot(db, db) >= glm::dot(da, da)) break;
            c.along = std::min(c.along + 0.2f, c.path_len);
        }
        const float left = c.path_len - c.along;
        const bool last = c.leaving && c.legs.empty() && !c.b_car;          // the way out to the road: it does not stop at its end (a beach guest's car does: beach_car_end)
        float v = c.reverse ? 1.8f : c.b_car ? beach_car_speed(c) : kSiteSpeed;
        if (last) v = std::min(9.0f, kSiteSpeed + std::max(0.0f, 14.0f - left) * 0.35f);
        else v = std::min(v, std::sqrt(2.0f * 1.2f * std::max(left, 0.0f)) + 0.25f);
        if (c.spook > 0.0f && c.v_base <= 0.0f) v = 0.0f;      // (THE CROWD: a shot near - it stops where it is, the driver ducks)
        // (nor into somebody on foot: it waits - a car's people excepted, they are at its doors)
        // (2026-12-01, "no ghosting. Never.": somebody it has waited for three seconds steps off its way, to the side he
        //  is nearer, clear of its outline - step_person "STEPPING ASIDE". After 20 s this rough look - a straight 8 m box
        //  ahead, which also meets people beside a curving way, sat on a bench - gives way to the exact one: THE GUARD
        //  (npc/vehicle_space.h; this world's people are in the space) lets it roll only where its outline touches nobody.
        //  Until then it drove on THROUGH whoever stood there.)
        for (Agent& o : agents) {
            if (o.kind != Kind::Person || o.hidden || o.car == me) continue;
            const glm::vec2 to(o.pos.x - c.pos.x, o.pos.z - c.pos.z);
            const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw)), r(std::cos(c.yaw), std::sin(c.yaw));
            const float ahead = glm::dot(to, f) * (c.reverse ? -1.0f : 1.0f);
            if (ahead > 0.0f && ahead < 8.0f && std::abs(to.x * f.y - to.y * f.x) < 1.55f && c.stuck < 20.0f) {
                v = std::min(v, std::max(0.0f, (ahead - 3.6f) * 0.9f));
                if (std::abs(c.speed) < 0.2f && c.stuck > 3.0f && o.aside <= 0.0f && o.pose != Pose::Sit && o.act == 0 && o.gone <= 0.0f) {
                    const float lat = glm::dot(to, r);
                    o.aside_dir = lat >= 0.0f ? r : -r;
                    o.aside_go = std::max(0.0f, 1.55f + 0.5f - std::abs(lat));
                    o.aside = 6.0f;
                }
            }
        }
        // (nor into a player on foot: the same - after 20 s the guard, the players on foot being in the space)
        for (const glm::vec3& wk : all_w) {
            if (std::abs(wk.y - c.pos.y) > 4.0f) continue;
            const glm::vec2 to(wk.x - c.pos.x, wk.z - c.pos.z);
            const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
            const float ahead = glm::dot(to, f) * (c.reverse ? -1.0f : 1.0f);
            if (ahead > 0.0f && ahead < 8.0f && std::abs(to.x * f.y - to.y * f.x) < 1.55f && c.stuck < 20.0f)
                v = std::min(v, std::max(0.0f, (ahead - 3.6f) * 0.9f));
        }
        if (c.driverless) v = 0.0f;
        // (not into another car on the site)
        for (const Agent& o : agents) {
            if (&o == &c || o.kind != Kind::Car || o.cs == Cruise || o.cs == Approach || o.cs == Parked) continue;
            const glm::vec2 to(o.pos.x - c.pos.x, o.pos.z - c.pos.z);
            const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
            const float ahead = glm::dot(to, f) * (c.reverse ? -1.0f : 1.0f);
            const float side = std::abs(to.x * f.y - to.y * f.x);
            const bool yield = o.cs == OnPath ? int(&o - agents.data()) < me && side < 1.7f : side < 1.2f;
            if (ahead > 0.5f && ahead < 8.0f && yield && c.stuck < 20.0f)
                v = std::min(v, std::max(0.0f, (ahead - 5.5f) * 1.0f));
        }
        // (nor into a commuter's car: they use the station's parking aisle too - npc/commute.h)
        if (commute) {
            std::vector<glm::vec4> cn; commute->cars_near(c.pos, 10.0f, cn);
            const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
            for (const glm::vec4& o : cn) {
                const glm::vec2 to(o.x - c.pos.x, o.y - c.pos.z);
                const float ahead = glm::dot(to, f) * (c.reverse ? -1.0f : 1.0f);
                if (ahead > 0.5f && ahead < 8.0f && std::abs(to.x * f.y - to.y * f.x) < 1.7f && c.stuck < 20.0f) v = std::min(v, std::max(0.0f, (ahead - 5.5f) * 1.0f));
            }
        }
        // (out on to the road: not in front of a car that is nearly there)
        if (last && left < 16.0f && left > 5.0f && c.stuck < 20.0f) {
            for (const Agent& o : agents) {
                if (o.kind != Kind::Car || (o.cs != Cruise && o.cs != Approach) || o.dir <= 0) continue;
                float gap = s_out - o.s;
                if (gap < -25.0f) gap += road.length;
                if (gap > -25.0f && gap < std::abs(o.speed) * 4.0f + 10.0f) v = std::min(v, std::max(0.0f, (left - 6.0f) * 0.8f));
            }
        }
        // (stood for twenty seconds: it goes, whoever is there - nothing may stand for good)
        c.stuck = std::abs(c.speed) < 0.15f && left > 0.5f ? c.stuck + dt : std::max(0.0f, c.stuck - dt * 4.0f);
        const float look = c.reverse ? 2.0f : std::clamp(std::abs(c.speed) * 0.7f, 1.9f, 8.0f);
        float straighten = 0.0f;
        if (!last && !c.reverse && left < 7.0f) {              // (the last metres to where it will stand)
            glm::vec3 d1;
            poly_at(c.path, std::min(c.along + 0.8f, c.path_len), d1);
            straighten = std::clamp(1.1f * wrap_pi(yaw_of(glm::vec2(d1.x, d1.z)) - c.yaw), -0.35f, 0.35f) * (1.0f - left / 7.0f);
        }
        drive(c, line_at(c.path, c.along + look, c.path_len), v, dt, straighten);
        { glm::vec3 d0; c.pos.y = poly_at(c.path, c.along, d0).y; }
        c.pose = c.driverless ? Pose::Park : Pose::Drive;
        if (!c.driverless && left <= (last ? 0.6f : 0.12f)) {
            if (c.b_car && c.legs.empty()) { beach_car_end(c); }      // (THE BEACH GUESTS' CARS: in its bay, or up at the highway)
            else if (!c.leaving) { arrive(c); }
            else if (!c.legs.empty()) { begin_leg(c); }
            else {                                   // back on the road
                c.cs = Cruise; c.s = s_out; c.leaving = false; c.decided = true; c.reverse = false;
                c.lat = c.lat_cmd = kLane; c.ov = 0; c.held = 0.0f;
                release_visit(c);
            }
        }
        break; }
    case OnRoute: step_route(c, dt); break;       // (THE POLICE OFF THE COURSE)
    case Waiting: {
        c.speed = 0.0f; c.pose = Pose::Park;
        c.wait -= dt;
        if (c.out <= 0 && c.wait <= 0.0f) {
            // (a car at the near stop of a lane waits for the far stop to clear)
            bool blocked = false;
            if (c.stop >= 0 && stops[size_t(c.stop)].kind.back() == 'a') {
                std::string far = stops[size_t(c.stop)].kind; far.back() = 'b';
                for (const Place& s : stops) if (s.kind == far && s.user >= 0 && s.user != me && agents[size_t(s.user)].cs == Waiting) blocked = true;
            }
            // Neighbouring bays share the run-up. Let the first car clear it
            // before backing a second car towards the first one.
            if (c.bay >= 0 && !c.b_car && !c.legs_rev.empty() && c.legs_rev.back()) {
                for (const Place& bay : bays) {
                    if (bay.user < 0 || bay.user == me) continue;
                    const Agent& other = agents[size_t(bay.user)];
                    if (other.cs == OnPath && other.leaving && glm::distance(other.pos, c.pos) < 12.0f) {
                        blocked = true;
                        break;
                    }
                }
            }
            if (!blocked && !c.legs.empty()) { c.leaving = true; begin_leg(c); }
            else if (c.legs.empty()) { c.cs = Parked; }
        }
        break; }
    }
}

void World::Impl::step_commute() {
    { cost::Scope cs_(cost::Planner); planner.tick(); }      // (the plans that wait: so many nodes a step, in turn)
    if (!commute || commute->count() == 0) return;
    c_others.clear();
    for (const Agent& a : agents) {
        if (a.kind != Kind::Car || a.gone > 0.0f || a.hidden) continue;
        Commute::Other o; o.pos = a.pos;
        o.vel = glm::vec2(std::sin(a.yaw), -std::cos(a.yaw)) * a.speed;
        o.hl = kCarKind[car_kind(a.look)].half_l; o.hw = kCarKind[car_kind(a.look)].half_w;
        if (a.cs == Cruise || a.cs == Approach) { o.course = true; o.s = a.s; o.goff = a.lat * float(a.dir); o.v_s = a.speed * float(a.dir); }
        c_others.push_back(o);
    }
    for (const Obstacle& ob : obstacles) {
        Commute::Other o; o.pos = ob.pos; o.vel = {ob.vel.x, ob.vel.z};
        o.hl = ob.half_l; o.hw = ob.half_w; o.hole = ob.hole;
        c_others.push_back(o);
    }
    commute->set_brain(&brain);
    commute->set_space(space);
    commute->set_planner(&planner);
    commute->step(kStep, c_others, walkers, hours);
    for (int left=commute->take_deliveries();left>0 && !zone_shoppers.empty();--left) {
        const auto dest=std::min_element(zone_shoppers.begin(),zone_shoppers.end(),[&](auto& a,auto& b){
            auto priority=[&](int z) {
                return population.shops[z].stock-(population.continuity.delayed(z,population.minute) ? 12 : 0);
            };
            return priority(a.first)<priority(b.first);
        });
        population.supply(dest->first,clock);
    }
}

// WHERE A CAR IS SHOWN (npc/car_show.h, 2026-12-13). Until now a car went through show() below like everybody: from
// where it was shown to where it was, over its own interval - a step and more BEHIND the car (the player's car met an
// outline 2 m from the car), and at the coarse levels cut to its true place 1 - 4 times a second (the stretch longer
// than the rule allowed; its lagging outline in the TRUE outline of the car that followed it - every queue): 20 - 40 m
// at a go, then standing, then moving on. Now a car stepped in this step is shown at its own place at the step's end, and
// between its own steps it is that car carried on along the way it was measured to go, what its next step corrects eased
// out: evenly, where it is, at every level. View::speed is the pace it is SHOWN at (the way shown in the step).
// NEVER SHOWN IN ANOTHER VEHICLE (2026-12-07) stays: where what is shown is not the car's own, guarded place (carried on
// past it, a correction not eased out yet) and its outline would meet another vehicle's, it is held where it was shown
// for the step - and put at its own place if it cannot stay there either.
void World::Impl::show_car(View& v, size_t i, bool stepped, int every, bool tick) {
    if (car_shown.size() <= i) car_shown.resize(i + 1);
    car_show::State& s = car_shown[i];
    if (v.hidden) { s.have = false; s.hidden = true; if (i < agents.size()) agents[i].show_snap = false; return; }
    bool snap = false;
    if (i < agents.size() && agents[i].show_snap) { snap = true; agents[i].show_snap = false; }
    if (!tick && s.have && !s.hidden && !snap) { v.pos = s.at; v.yaw = s.yaw_at; v.speed = s.spd; return; }      // (asked between two steps: as it is shown)
    bool cut = !s.have || s.hidden;
    const bool moved = v.pos != s.p || v.yaw != s.yaw;
    if (!cut && (stepped || moved)) cut = !car_show::anchor(s, v.pos, v.yaw, v.speed, float(std::max<int>(s.lead, 1)) * kStep);
    s.hidden = false;
    const glm::vec3 was = s.at; const float was_yaw = s.yaw_at;
    if (cut) { car_show::begin(s, v.pos, v.yaw, v.speed); ++n_show_cut; }
    // (begun anew, or struck hard - push_car: from where it IS; the blend of views() from the step before likewise)
    if (!tick) { if (cut || snap) { s.at = v.pos; s.yaw_at = v.yaw; } v.speed = s.spd = cut ? v.speed : s.spd; return; }
    if (cut || snap) {
        s.at = v.pos - s.back; s.yaw_at = car_show::wrap(v.yaw - s.back_yaw);
        if (i < prev.size() && !prev[i].hidden) { prev[i].pos = s.at; prev[i].yaw = s.yaw_at; }
    }
    car_show::advance(s, every >= 5);
    if (space && glm::distance(s.at, v.pos) > 0.3f) {
        const uint32_t self = i < agents.size() ? vs_key_of(agents[i]) : vs_key(VSys::Commute, uint32_t((i - size_t(kMaxAgents)) / 2));
        const CarKindInfo& ck = kCarKind[car_kind(v.look)];
        // (a car that is itself stepped once a second has its outline in the space where it was at its last step - up to a
        //  second and 25 m behind where it is and is shown: no car is held for that. In the game's first run a car far off was
        //  held 25 times a second for the stale outline of the car before it. What is published every step - every car near a
        //  player, the other systems' vehicles, the players' - is where it is.)
        auto stale = [&](uint32_t key) {
            const VSys sys = vs_sys(key);
            const size_t view = sys == VSys::Traffic ? size_t(vs_index(key)) : sys == VSys::Commute ? size_t(kMaxAgents) + 2 * size_t(vs_index(key)) : ~size_t(0);
            return view < car_shown.size() && car_shown[view].have && car_shown[view].lead > 2;      // (not stepped for more than two steps: FAR)
        };
        auto meets = [&](glm::vec3 p, float yaw) {
            const VBox me = vs_box(self, p, yaw, ck.half_l * kVsBodyL, ck.half_w * kVsBodyW);
            space->around(glm::vec2(p.x, p.z), std::max(me.hl, me.hw) + kVsMaxHalf * 1.42f + 0.5f, far_nb);
            for (const VBox* o : far_nb) if (o->key != self && !(o->flags & kVsPerson) && !stale(o->key) && vs_gap(me, *o) < -0.05f) return true;
            return false;
        };
        if (meets(s.at, s.yaw_at)) {
            if (!cut && !snap && !meets(was, was_yaw)) { s.at = was; s.yaw_at = was_yaw; ++n_show_held; }
            else { s.at = v.pos; s.yaw_at = v.yaw; ++n_show_real; }
        }
    }
    {   // (the pace it is shown at: what the picture, the sound and the other machines carry it on by)
        const glm::vec2 d(s.at.x - was.x, s.at.z - was.z);
        const float sp = glm::length(d) / kStep;
        if (cut) s.spd = v.speed;
        else s.spd = sp < 0.02f ? 0.0f : (d.x * std::sin(s.yaw_at) - d.y * std::cos(s.yaw_at) < 0.0f ? -sp : sp);
    }
    v.pos = s.at; v.yaw = s.yaw_at; v.speed = s.spd;
}

void World::Impl::show(View& v, size_t i, bool stepped, int every, bool tick) {
    if (v.kind==Kind::Person && football::playing(v.style)) return;
    if (shown.size() <= i) shown.resize(i + 1);
    Shown& s = shown[i];
    const bool sit = v.pose == Pose::Sit;
    if (tick && s.since<30000) ++s.since;
    const bool moved = v.pos != s.to || v.yaw != s.yaw_to;
    if ((tick && stepped) || moved || !s.have || v.hidden!=s.hidden || sit!=s.sit || uint8_t(v.act)!=s.act || v.kind!=s.kind || (i<agents.size() && agents[i].show_snap)) {
        const float f0 = std::min(1.0f, float(s.k) / float(std::max<int>(s.n, 1)));
        const glm::vec3 now = glm::mix(s.from, s.to, f0);
        const float yaw_now = wrap_pi(s.yaw_from + wrap_pi(s.yaw_to - s.yaw_from) * f0);
        const float dt_own = float(std::max<int>(s.since, 1)) * kStep;
        // (2026-12-12, crashes round 2: a car that SLIDES after a blow moves while its driver's speed - v.speed - is 0: it was
        //  shown crawling after its true place at the walking pace of the catch-up below, then cut across 8 m and more in one
        //  frame. The speed it was seen to make since the last step counts too - up to 40 m/s: a car put elsewhere is no slide.)
        const float seen_v = s.have ? glm::distance(v.pos, s.to) / dt_own : 0.0f;
        //  And a car stopped dead (the guard held it a hand before another vehicle) is caught up at the pace it went, not at a
        //  walk: it was shown 3 m behind its true place for half a second, and a player's car met that lagging outline.
        const float spd_now = std::max(std::abs(v.speed), seen_v < 40.0f ? seen_v : 0.0f);
        const float spd = std::max(spd_now, s.spd);
        s.spd = spd_now;
        const float jump = std::max(8.0f, spd * dt_own * 1.5f + 2.0f);
        // (2026-12-12, crashes round 3: a car struck hard is drawn where it IS at once - the blow is where the driven car met it;
        //  drawn a step or more behind it looked struck from metres away. The blend of views() from the step before is cut too.)
        bool snap = false;
        if (i < agents.size() && agents[i].show_snap) { snap = true; agents[i].show_snap = false; if (i < prev.size()) { prev[i].pos = v.pos; prev[i].yaw = v.yaw; } }
        const bool cut = snap || !s.have || v.hidden || s.hidden || v.kind != s.kind || (v.kind == Kind::Person && (uint8_t(v.act) != s.act || sit != s.sit)) || glm::distance(v.pos, s.to) > jump;
        const bool lag = s.k < s.n;                            // (what is shown had not arrived where the agent was)
        if (cut || (every <= 1 && s.since <= 1 && !lag)) { s.from = s.to = v.pos; s.yaw_from = s.yaw_to = v.yaw; s.n = 1; s.k = 1; }
        else {
            int n = std::max(every, int(s.since));
            if (lag) n = std::max(n, int(std::ceil(glm::distance(now, v.pos) / (1.25f * std::max(spd, 0.5f) * kStep + 0.05f))));
            s.from = now; s.yaw_from = yaw_now; s.to = v.pos; s.yaw_to = v.yaw;
            s.n = int16_t(std::clamp(n, 1, 60)); s.k = 1;
        }
        if (stepped || !s.have) s.since = 0;
        s.have = true;
    } else if (tick && s.k < s.n) ++s.k;
    s.hidden = v.hidden; s.kind = v.kind; s.act = uint8_t(v.act); s.sit = sit;
    if (s.n > 1) {
        const float f = std::min(1.0f, float(s.k) / float(s.n));
        const glm::vec3 shown_p = glm::mix(s.from, s.to, f);
        const float shown_y = wrap_pi(s.yaw_from + wrap_pi(s.yaw_to - s.yaw_from) * f);
        // NEVER SHOWN IN ANOTHER VEHICLE (2026-12-07, the owner: "some cars can ghost through other cars. tow trucks for
        // example"). A car stepped every few steps (THE BRAIN: MEDIUM 0.2 s, FAR 1 s) is shown moving over its interval
        // from where it was toward where it is - behind its true place by up to a second. Every vehicle of the other
        // systems (a recovery truck, an ambulance, a lorry, a player's car) is shown where it IS: one that came up behind
        // such a car, at its gap to the true place, was drawn through the lagging one. The one space knows every
        // vehicle's true outline: a car whose shown outline would overlap another vehicle's is shown where it is.
        bool clash = false;
        if (space && v.kind == Kind::Car && !v.hidden && f < 1.0f && glm::distance(shown_p, s.to) > 0.3f) {
            const uint32_t self = i < agents.size() ? vs_key_of(agents[i]) : vs_key(VSys::Commute, uint32_t((i - size_t(kMaxAgents)) / 2));
            const CarKindInfo& ck = kCarKind[car_kind(v.look)];
            const VBox me = vs_box(self, shown_p, shown_y, ck.half_l * kVsBodyL, ck.half_w * kVsBodyW);
            std::vector<const VBox*> nb;
            space->around(glm::vec2(shown_p.x, shown_p.z), std::max(me.hl, me.hw) + kVsMaxHalf * 1.42f + 0.5f, nb);
            for (const VBox* o : nb) if (o->key != self && !(o->flags & kVsPerson) && vs_gap(me, *o) < -0.05f) { clash = true; break; }
        }
        if (clash) { s.from = s.to; s.yaw_from = s.yaw_to; s.k = s.n; }      // (snapped: from here on it is shown where it is)
        else { v.pos = shown_p; v.yaw = shown_y; }
    }
}

// Who stands about with nothing to do: waiting, resting, looking out. The styles from 5 up are doing something already.
bool World::Impl::idles(const Agent& a) const {
    switch (a.role) {
    case Hiker: return a.hk_on;
    case Commuter: return a.style<=2;
    case Officer: case Runner: case Athlete: case Bather: case Drill: return false;
    default: break;
    }
    const auto dress=dress_of(a.look);
    return a.style<=4 && dress!=Dress::Soldier && dress!=Dress::Beach && !is_police(a.look) && !is_shop_staff(a.look);
}
// Under the sky: out on the land, at a bus stop, or on a spot that only the open has.
bool World::Impl::in_open(const Agent& a) const {
    if (a.role==Hiker || a.role==Commuter) return true;
    static const std::unordered_set<std::string_view> open{"rail","edge","terrace","spotter","spotter_hi","sentry","tech","watch","porch"};
    return a.spot>=0 && size_t(a.spot)<spots.size() && open.count(spots[size_t(a.spot)].kind) && !shop::inside(a.pos) &&
           ground_h && std::abs(ground_h(a.pos.x,a.pos.z)-a.pos.y)<.6f;
}

void World::Impl::snapshot(std::vector<View>& out) {
    out.resize(agents.size());
    for (size_t i = 0; i < agents.size(); ++i) {
        const Agent& a = agents[i];
        View& v = out[i];
        v.id = uint16_t(i); v.kind = a.kind; v.pose = a.pose; v.look = a.look; v.hidden = a.hidden;
        v.pos = a.pos; v.yaw = a.yaw; v.speed = a.speed;
        v.car = (a.kind == Kind::Person && a.car >= 0 && !a.fallen) ? uint16_t(a.car) : kNoCar; v.seat = uint8_t(a.car_seat);
        v.act = Act(a.act); v.act_t = a.act_t; v.aim = a.aim; v.style = a.style;
        if (a.role == Bather && !a.act && v.pose == Pose::Stand && beachlife::game(v.style)) v.act_t = sports::phase(clock * beachlife::kClockRate);
        if (a.role==Athlete && !a.act && sports::active(v.style)) {
            if (a.mood==Mood::Calm && !a.fallen && !a.fight && v.pose==Pose::Stand) v.act_t=sports::phase(clock*sports::clock_rate(v.style));
            else v.style=sports::resting;
            if (a.tennis_partner>=0 && !sports::tennis(agents[size_t(a.tennis_partner)].style))
                v.style=sports::resting;
        }
        if (a.role==Athlete && !v.style && !a.act) v.style=sports::resting;
        // Pausing a rally removes the racket animation, but keeps both
        // players in the same clothes and on the same rigs on every peer.
        if (a.role==Athlete && a.tennis_partner>=0 && v.style==sports::resting)
            v.style=sports::court_rest;
        // Anglers wear street clothes, even when interrupted or returning to the pier.
        if (a.role==Athlete && v.style==sports::resting && a.home_spot>=0 &&
            sports::fishing(sports::station(spots[size_t(a.home_spot)].kind))) v.style=0;
        v.item = uint8_t((a.item & 15) | (a.placed << 4));
        // WHAT HE DOES WHILE HE STANDS ABOUT (npc/pastime.h): from his number and the clock, for whoever has his hands free
        if (a.kind==Kind::Person && !a.act && v.pose==Pose::Stand && !v.item && a.mood==Mood::Calm && !a.fallen && !a.hidden &&
            !a.fight && !a.taken && !a.talk_hold && a.walk_v<.01f && idles(a)) {
            const float hour=std::fmod(hours,24.f);
            const bool night=hour<6.5f || hour>21.f;
            v.act_t=pastime::code(pastime::now(uint32_t(i)*131u+a.look,double(clock),
                {in_open(a),jogs(a),a.role==Hiker,night,!night}));
        }
        v.civic=a.civic;
        // A uniform, a sleeping pose or an interruption can suspend
        // conversations. Keep the person's identity through those changes.
        if (a.kind==Kind::Person && !v.civic.resident && a.resident>=0 &&
            a.resident<population.stats.population) {
            v.civic.resident=uint32_t(a.resident+1);
            v.civic.home=population.address(a.resident);
            v.civic.job=population.job(a.resident);
            v.civic.atHome=a.indoors && a.visiting<0;
        }
        v.traffic=a.traffic_step.pose();
        v.recovery={};
        v.pedestrian = a.crowd && !a.hidden && a.mood==Mood::Calm && clock-a.mind.updated<.35f
            ? a.mind.cue : social::Cue{};
        v.mood = a.kind == Kind::Person ? mood_byte(a.mood, a.manner) : 0;
        if (a.kind==Kind::Person && a.convalescent) v.mood|=0x40;
        if (a.kind == Kind::Car) v.style = uint8_t((a.cls == Police ? kCarPolice : 0) | (a.siren ? kCarSiren : 0) | (a.ov ? kCarOvertaking : 0) | (a.bus ? kCarBus : 0) | (a.bus && a.bus_wait > 0.0f ? kCarBusDoors : 0) | (a.lights ? kCarLights : 0));
    }
    // (the commuters: from number kMaxAgents on, the numbers between unused - hidden)
    if (commute && commute->count() > 0) {
        View none; none.hidden = true; none.pos = glm::vec3(0.0f, -20000.0f, 0.0f);
        for (size_t i = out.size(); i < size_t(kMaxAgents); ++i) { none.id = uint16_t(i); out.push_back(none); }
        out.resize(size_t(kMaxAgents));
        commute->views(out, kMaxAgents);
        if (!population.continuity.people.empty())
            for (size_t i=kMaxAgents+1;i<out.size();i+=2)
                if (population.limping(kMaxAgents+int((i-kMaxAgents)/2))) out[i].mood|=0x40;
    }
    // (what is shown of each: a car carried on from its last step - show_car; somebody on foot over his own interval)
    // Only walkers who actually fell need a clock. A second knockdown,
    // removal or slot change invalidates the first recovery immediately.
    std::erase_if(recoveries,[&](const Recovery& r) {
        if (size_t(r.id)>=out.size()) return true;
        auto& v=out[r.id];
        if (v.hidden || v.kind!=Kind::Person || v.look!=r.look) return true;
        auto cue=r.cue;
        cue.elapsed=float(steps-r.step)*kStep;
        if (!cue.active()) return true;
        v.recovery=cue;
        return false;
    });
    static const bool car_show_old = std::getenv("VIBE_CAR_SHOW_OLD") != nullptr;      // VIBE_CAR_SHOW_OLD=1: cars shown as before 2026-12-13 (behind the car, over its interval, cut at the coarse levels) - to compare
    const bool tick = steps != shown_step;
    shown_step = steps;
    for (size_t i = 0; i < out.size(); ++i) {
        const bool car = out[i].kind == Kind::Car && !car_show_old;
        if (i < agents.size()) {
            const bool st = i < aslot.size() && brain.due(aslot[i]); const int every = i < aslot.size() ? brain.every(aslot[i]) : 1;
            if (car) show_car(out[i], i, st, every, tick); else show(out[i], i, st, every, tick);
        }
        else if (i >= size_t(kMaxAgents) && commute) {
            int every = 1; const bool st = commute->shown(int(i - size_t(kMaxAgents)) / 2, every);
            if (car) show_car(out[i], i, st, every, tick); else show(out[i], i, st, every, tick);
        }
    }
}

void World::Impl::step() {
    cost::note_step();
    {   // THE BRAIN: where everybody is and what his state allows; who is stepped in this step, and with how much time
        cost::Scope cs_(cost::Brain);
        brain_place();
        brain.begin_step();
        if (cost::on()) { const Brain::Counts& bc = brain.counts(); cost::note_levels(bc.level[0], bc.level[1], bc.level[2], bc.level[3], bc.full_unseen); }
    }
    { cost::Scope cs_(cost::Space);
    build_things();
    peds.clear();                                             // (those on foot near the road, as each said at his own last step - THE BRAIN: not everybody is stepped in every step)
    for (const Agent& a : agents) if (a.kind == Kind::Person && a.ped) peds.push_back(a.ped_at);
    all_w = walkers; all_w.insert(all_w.end(), peds.begin(), peds.end());
    for (auto& a : agents) if (a.regional && a.gone>0) a.gone=std::max(0.f,a.gone-kStep);
    for (const Agent& a : agents) vs_publish(a);              // (where each car stands now: npc/vehicle_space.h)
    if (space) {                                              // (somebody the guard kept a vehicle - any system's - from touching steps off its way)
        std::vector<std::pair<uint32_t, uint32_t>> as;
        space->take_asides(0u, uint32_t(agents.size()), as);
        for (const auto& [pk, vk] : as) {
            Agent& o = agents[vs_index(pk)];
            const VBox* v = space->get(vk);
            if (!v || o.kind != Kind::Person || o.hidden || o.aside > 0.0f || o.pose == Pose::Sit || o.act != 0) continue;
            const float lat = glm::dot(glm::vec2(o.pos.x, o.pos.z) - v->c, v->right());
            if (o.traffic_step.active()) continue;
            const float speed=glm::length(v->vel);
            if (speed>.6f) {
                o.traffic_step=hit::avoidance(vs_index(pk),v->vel/speed,v->right(),lat,v->hw,speed,false);
                continue;
            }
            o.aside_dir = lat >= 0.0f ? v->right() : -v->right();
            o.aside_go = std::max(0.0f, v->hw + 0.7f - std::abs(lat));
            o.aside = 5.0f;
        }
    }
    }
    { cost::Scope cs_(cost::Traffic);
    station_tick(kStep);      // (THE POLICE STATION, npc_station.cpp: whose patrol is over)
    for (size_t i = 0; i < agents.size(); ++i) { Agent& a = agents[i]; if (a.kind == Kind::Car && (!a.regional || (a.shaken>0 && a.gone<=0)) && brain.due(aslot[i])) { step_car(a, brain.dt(aslot[i])); vs_publish(a); } }
    }
    { cost::Scope cs_(cost::Commuters); step_commute(); }
    wake_zones();
    if (space) { vs_prev.resize(agents.size()); for (size_t i = 0; i < agents.size(); ++i) vs_prev[i] = agents[i].pos; }      // (where everybody stood before this step: keep_out_of_vehicles)
    { cost::Scope cs_(cost::Crowd); crowd_threats(); crowd_unease(); crowd_tick(kStep); crowd_gather(); }      // (THE CROWD)
    cost::Scope cs_(cost::People);
    people_grid.reset();
    // The scheduler is fixed for this tick. Reuse its due set across the
    // movement and separation passes, in the original slot order.
    std::array<uint16_t,kMaxAgents> due;
    size_t count=0;
    for (size_t i=0;i<agents.size();++i) {
        const Agent& a=agents[i];
        if (a.kind==Kind::Person && brain.due(aslot[i])) due[count++]=uint16_t(i);
        // Dormant districts have no bodies in the steering grid. A newly
        // awake zone has already been materialised by wake_zones().
        if (a.kind==Kind::Person && a.hidden && a.asleep) continue;
        people_grid.move(int(i),a.pos);
    }
    grid_ready=true;
    { cost::Scope measure(cost::Town); town_tick(); }
    crowd_pick(); ++crowd_steps;                              // (CROWD AVOIDANCE: who is in the crowd - npc_people.cpp)
    cars_now.clear();                                         // (the cars a walker on his planned way keeps an eye on: follow_plan)
    for (size_t i = 0; i < agents.size(); ++i) if (agents[i].kind == Kind::Car && !agents[i].hidden && agents[i].gone <= 0.0f) cars_now.push_back(uint32_t(i));
    for (size_t j=0;j<count;++j) {
        const size_t i=due[j];
        Agent& a=agents[i];
        if (a.regional) continue;
        step_person_at(a,brain.dt(aslot[i]));
        people_grid.move(int(i),a.pos);
    }
    beach_outings(kStep);
    step_football();
    // A walker can meet somebody who stood up later in the same step.
    auto aboard=[](const Agent& a) {
        return a.role==Commuter && (a.cm_state==6 || a.cm_state==7);
    };
    for (size_t j=0;j<count;++j) {
        Agent& a=agents[due[j]];
        if (!a.hidden && a.gone<=0.f && a.pose==Pose::Walk && !aboard(a)) keep_apart(a);
    }
    grid_ready=false;
    if (space) {
        for (size_t j=0;j<count;++j) {
            Agent& a=agents[due[j]];
            if (!a.hidden && a.gone<=0.f && !a.asleep && a.pose!=Pose::Sit && !aboard(a) &&
                (!a.act || a.act==uint8_t(Act::PutDown) || a.act==uint8_t(Act::PickUp)))
                keep_out_of_vehicles(a);
        }
    }
    // Include sleeping people here to remove stale vehicle and path entries.
    for (size_t i=0;i<agents.size();++i) {
        Agent& a=agents[i];
        if (a.kind!=Kind::Person) continue;
        if (!no_walk.empty() && !a.hidden && a.gone<=0.f && !a.fallen && !aboard(a))
            respect_no_walk(a);
        if (space) vs_publish_person(a);
        if (brain.due(aslot[i]) || (a.asleep && i<ahead_set.size() && ahead_set[i])) publish_ahead(i);
    }
    ++steps;
}

}  // namespace vibe::npc
