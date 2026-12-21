// THE DIRT TRACK'S RACE (2026-12-06), the first mini game (game/minigame.h): its RULES and its AI DRIVERS, with no
// engine type in them - the track is engine/race_track.h, a car is a place, a heading and a speed.
//
//   LAPS     counted by ORDERED GATES along the course line (`Course`: n gates a lap, the last one is the start /
//            finish line). A gate counts when the car goes through it forwards, on or near the track, as the next
//            one in order. A gate that was passed by (a short cut across the infield, a jump of the nearest point)
//            is MISSED: the lap does not count until the car has gone back and through it. Driving against the lap
//            for a while is WRONG WAY.
//   PLACES   by laps and gates done, then by metres toward the next gate; who has finished is ahead of who has
//            not, in the order they finished.
//   DRIVERS  `drive`: a point ahead on the course line (the way round the half-width ramps, the driver's own line,
//            a step aside for a car ahead), as fast as the bends ahead allow at this driver's pace, braking for
//            them; held up -> backs off and tries again; off the track, on its roof or stuck for too long -> asks
//            to be PUT BACK (`Driver::wants_reset`: the engine sets the car on the line where it last was on the
//            track, standing - the time lost is the penalty). `rubber`: a little pace given or taken by how far
//            the player is behind or ahead.
//
// tests/test_minigame.cpp, tags [minigame] and [minigame][race].
#pragma once

#include "engine/race_track.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::game::race {

constexpr int   kCars = 4;
constexpr float kGateReach = 13.0f;        // a gate counts within this of the centre line (the firm dirt is 5 m either side, its shelf 7.4)
constexpr float kJump = 45.0f;             // the nearest point moved further than this along the lap in one step: a jump, not driving

inline float wrap(float s, float len) { s = std::fmod(s, len); return s < 0.0f ? s + len : s; }
inline float wrap_signed(float ds, float len) { ds = std::fmod(ds, len); if (ds > 0.5f * len) ds -= len; if (ds < -0.5f * len) ds += len; return ds; }

// The lap as the rules see it: its length, where the line is, how many gates.
struct Course {
    float length = 1000.0f, start_s = 0.0f;
    int   gates = 8;
    bool circuit = false;
    float gate_at(int k) const { return length * float(k + 1) / float(gates); }      // metres past the line; gate gates-1 IS the line
    float rel(float s) const { return wrap(s - start_s, length); }
};
inline Course course_of(const race_track::Track& t, int gates = 0) {
    Course c;
    c.length = t.length; c.start_s = race_track::start_s(t);
    c.gates = gates > 0 ? gates : std::clamp(int(std::lround(t.length / 110.0f)), 4, 32);
    return c;
}

// One car's race.
struct Progress {
    bool  has_rel = false;
    float rel = 0.0f;                  // metres past the line where it is now
    bool  started = false;             // it has crossed the line for the first time (the grid is behind the line)
    int   lap = 0;                     // laps done
    int   next_gate = 0;               // the gate it has to go through next
    bool  missed = false;              // it is past that gate without having gone through it
    bool  wrong_way = false;
    float back_m = 0.0f;               // metres driven against the lap since it last went forwards
    float total_t = 0.0f, lap_t = 0.0f, best_lap = 0.0f, last_lap = 0.0f;
    bool  finished = false;
    float finish_t = 0.0f;
    int   resets = 0;                  // times put back on the track
    std::vector<float> lap_times;
    float sector_start = 0, split_delta = 0;
    std::array<float,3> sector{}, best_sector{};
    int split = -1;
    bool has_delta = false;

    // How far it is in the race, for the places: metres from the first crossing of the line; a missed gate holds it.
    float score(const Course& c) const {
        if (!started) return has_rel ? -(c.length - rel) : -c.length;
        const float g0 = next_gate > 0 ? c.gate_at(next_gate - 1) : 0.0f, g1 = c.gate_at(next_gate);
        return float(lap) * c.length + std::clamp(has_rel ? rel : g0, g0, g1);
    }
};

// The timing loops continue across the pit lane. Keep the same longitudinal
// coordinate so entering the pits cannot skip a gate or gain a lap.
inline float timing_offset(const race_track::Track& track,float s,float d) {
    const float pit=race_track::pit_offset(track,s);
    return pit!=0.f && std::abs(d-pit)<=race_track::pit_half_width()+.6f ? d-pit : d;
}

struct PitStop {
    static constexpr float seconds=6.f;
    float stopped=0;
    bool done=false;
    enum Job { Full, Tyres, Fuel, Repair };
    Job job=Full;
    float duration=seconds;
    bool rubber_done=false,fuel_done=false;
    const char* label() const {
        return job==Tyres ? "TYRES":job==Fuel ? "FUEL":job==Repair ? "REPAIR":"FULL";
    }
    float rubber_time() const { return job==Full || job==Tyres ? 3.2f:0.f; }
    float fuel_time=0;
    void plan(float litres,float damage) {
        if (stopped>0 || done) return;
        fuel_time=job==Full || job==Fuel ? 1.2f+std::max(0.f,litres)/3.2f:0.f;
        const float repairs=job==Repair || job==Full ? 2.8f+std::clamp(damage,0.f,1.f)*25:0.f;
        duration=std::max(rubber_time(),fuel_time)+repairs;
    }
    bool step(bool in_box,float speed,float dt) {
        if (!in_box) { stopped=0; done=rubber_done=fuel_done=false; return false; }
        if (done) return false;
        if (speed>.4f) { stopped=0; return false; }
        stopped+=dt;
        done=stopped>=duration;
        return done;
    }
};

// One step for one car: `s` metres along the track's line where it is nearest (race_track::nearest), `d` its
// distance from the line, `on_line`: nearest() found it at all. Returns true in the step it crossed the line and a
// lap counted.
inline bool advance(Progress& p, const Course& c, float s, float d, bool on_line, float dt, int laps) {
    if (p.finished) return false;
    p.total_t += dt; p.lap_t += dt;
    if (!on_line) { p.has_rel = false; return false; }
    const float rel = c.rel(s);
    if (!p.has_rel) { p.has_rel = true; p.rel = rel; return false; }
    const float ds = wrap_signed(rel - p.rel, c.length);
    const float before = p.rel;
    p.rel = rel;
    // wrong way: metres against the lap add up, a few metres forwards clear them
    if (ds < 0.0f) p.back_m -= ds; else if (ds > 0.0f) p.back_m = std::max(0.0f, p.back_m - 4.0f * ds);
    p.wrong_way = p.back_m > 18.0f;
    const bool drove = ds > 0.0f && ds < kJump && std::abs(d) < (c.circuit ? 7.3f : kGateReach);
    bool lap_done = false;
    if (!p.started) {
        // (the first crossing of the line: from the grid behind it)
        if (drove && before > 0.5f * c.length && rel < 0.5f * c.length) {
            p.started = true; p.lap = 0; p.next_gate = 0; p.missed = false;
            // Race time starts at lights out. Flying lap and sector clocks
            // start at the line, including just the fraction past it.
            if (c.circuit) p.lap_t=dt*std::clamp(rel/ds,0.f,1.f);
        }
        return false;
    }
    const float g = c.gate_at(p.next_gate);
    const bool is_line = p.next_gate == c.gates - 1;
    const bool through = is_line ? (before > 0.5f * c.length && rel < 0.5f * c.length) : (before < g && rel >= g);
    if (drove && through) {
        p.missed = false;
        const float carry=c.circuit ? dt*std::clamp((is_line ? rel : rel-g)/ds,0.f,1.f) : 0.f;
        const float crossing=p.lap_t-carry;
        if (c.circuit && c.gates%3==0 && (p.next_gate+1)%(c.gates/3)==0) {
            p.split=p.next_gate/(c.gates/3);
            float& best=p.best_sector[p.split];
            const float elapsed=crossing-p.sector_start;
            p.sector[p.split]=elapsed;
            p.has_delta=best>0.f;
            p.split_delta=p.has_delta ? elapsed-best : 0.f;
            if (!p.has_delta || elapsed<best) best=elapsed;
            p.sector_start=is_line ? 0.f : crossing;
        }
        if (is_line) {
            p.next_gate = 0; ++p.lap; lap_done = true;
            p.last_lap = crossing; p.lap_times.push_back(crossing);
            if (p.best_lap <= 0.0f || crossing < p.best_lap) p.best_lap = crossing;
            p.lap_t = carry;
            if (p.lap >= laps) { p.finished = true; p.finish_t = p.total_t-carry; }
        } else ++p.next_gate;
    } else if (is_line) {
        // over the line by a jump or off the track: missed - until it is back before the line
        if (through) p.missed = true; else if (p.missed && rel > 0.5f * c.length) p.missed = false;
    } else {
        // well past the next gate without having gone through it (a short cut): missed - until it is back before it
        if (rel - g > 25.0f) p.missed = true; else if (rel < g) p.missed = false;
    }
    return lap_done;
}

// The places: out[0] is the car in front. Finished cars first, in the order they finished.
template<size_t N=kCars>
inline std::array<int, N> places(const std::array<Progress, N>& p, const Course& c, int n = N) {
    n=std::clamp(n,0,int(N));
    std::array<int, N> o{};
    for (int i = 0; i < int(N); ++i) o[size_t(i)] = i;
    std::stable_sort(o.begin(), o.begin() + n, [&](int a, int b) {
        const Progress& A = p[size_t(a)]; const Progress& B = p[size_t(b)];
        if (A.finished != B.finished) return A.finished;
        if (A.finished) return A.finish_t < B.finish_t;
        return A.score(c) > B.score(c);
    });
    return o;
}
template<size_t N=kCars>
inline int place_of(const std::array<int, N>& order, int car) { for (int i = 0; i < int(N); ++i) if (order[size_t(i)] == car) return i; return N - 1; }
inline const char* place_name(int place) { static const char* k[] = { "1ST", "2ND", "3RD", "4TH", "5TH", "6TH" }; return k[std::clamp(place, 0, 5)]; }

// "1:04.37"
inline std::string time_text(float t) {
    if (t <= 0.0f) return "-:--.--";
    const int cs = int(std::lround(double(t) * 100.0));
    char b[32];
    std::snprintf(b, sizeof(b), "%d:%02d.%02d", cs / 6000, (cs / 100) % 60, cs % 100);
    return b;
}

// ---------------------------------------------------------------------------------------------------------------
// THE AI DRIVERS

struct DriverTune {
    const char* name;
    float pace;          // the share of the grip this driver uses in a bend (0.50 careful .. 0.66 quick; the bench's driver: 0.62)
    float brake;         // ... and under braking (0.36 .. 0.46)
    float line;          // where on the track this driver likes to be (m from the course line, + right)
    float nerve;         // 0 .. 1: how close it follows before it lifts, how late it steps aside
    glm::vec3 colour;    // for the HUD's rows
};
// The three who race the player (the fourth row is whoever sits in the fourth car in a game without a player: tests).
inline const DriverTune& driver_tune(int i) {
    static const DriverTune k[6] = {
        { "RUDI",   0.600f, 0.43f, -1.1f, 0.8f, { 0.95f, 0.75f, 0.15f } },
        { "MARA",   0.575f, 0.41f,  1.0f, 0.5f, { 0.95f, 0.45f, 0.10f } },
        { "DUTCH",  0.545f, 0.39f, -0.3f, 0.3f, { 0.25f, 0.55f, 0.95f } },
        { "OLLIE",  0.520f, 0.38f,  0.6f, 0.2f, { 0.30f, 0.80f, 0.40f } },
        { "JUNO",   0.585f, 0.43f,  0.4f, 0.7f, { 0.69f, 0.47f, 0.96f } },
        { "FINN",   0.565f, 0.42f, -0.5f, 0.6f, { 0.87f, 0.89f, 0.93f } },
    };
    return k[std::clamp(i, 0, 5)];
}

// LIGHT RUBBER-BANDING: the pace's factor from how far (metres of race) the driver is ahead of the player (+) or
// behind (-): up to 6 % slower when more than 150 m ahead, up to 5 % quicker when more than 150 m behind.
inline float rubber_band(float ahead_m) {
    const float x = std::clamp(ahead_m / 150.0f, -1.0f, 1.0f);
    return x > 0.0f ? 1.0f - 0.06f * x : 1.0f - 0.05f * x;
}

struct DriverIn {
    glm::vec3 pos{0.0f};               // the car's centre
    glm::vec3 fwd{0.0f, 0.0f, -1.0f}, right{1.0f, 0.0f, 0.0f};
    glm::vec3 vel{0.0f};
    float up_y = 1.0f;                 // the car's up axis' height: under 0.3 it lies on its side or roof
    int   wheels_down = 4;
    float nose = 2.2f;
    float wheel_damage = 0.f;         // worst running gear or tyre fault, 0..1
    float caution_limit = 0.f;        // m/s under a local yellow or safety car
    bool cooling_down = false;
    float half_width = 1.f;
};
struct Other {
    float s = 0.f, d = 0.f;
    float speed = 0.f;              // signed velocity along the course
    float tail = 2.2f, half_width = 1.f;
    float across = 0.f;             // velocity to the right of the course
};
struct DriverOut { float throttle = 0.0f, steer = 0.0f, brake = 0.0f, hand = 0.0f; };

struct Driver {
    float pass_left=0,pass_lane=0;  // seconds remaining, absolute offset from the course
    float disabled_t=0;
    float lane = 0.0f;                 // metres aside of its own line just now (stepping round somebody)
    float stuck_t = 0.0f, off_t = 0.0f, flip_t = 0.0f, back_t = 0.0f, hold_t = 0.0f;
    int   tries = 0;
    float good_s = 0.0f; bool has_good = false;      // where it last was on the track, going
    bool  wants_reset = false;
    // (for logs and tests)
    float target_v = 0.0f, last_s = 0.0f, last_d = 0.0f;
    bool  on_track = true, pit_lane = false;
    // Keep a disabled car in the collision while it rolls to a stop.
    // Leave time for the rest of the field to react and cap the wait
    // if the car is sliding downhill or being pushed by another car.
    bool slowing_for_repair(bool disabled,float speed,float dt,DriverOut& out) {
        disabled_t=disabled ? std::min(5.f,disabled_t+dt):0.f;
        if (!disabled) return false;
        out={};
        out.brake=glm::smoothstep(.25f,.75f,disabled_t);
        return disabled_t<1.5f || (speed>2.f && disabled_t<5.f);
    }
    float repair_hold() const { return 6.f-disabled_t; }
    void put_back(float hold) { disabled_t = stuck_t = off_t = flip_t = back_t = 0.0f; tries = 0; wants_reset = pit_lane = false; hold_t = hold; lane = pass_left = 0.0f; }
};

// The speed a bend of the line allows `s` metres along, for a sideways acceleration.
inline float corner_speed(const race_track::Track& t, float s, float a_lat) {
    const float k = std::abs(t.curv[std::min(t.curv.size() - 1, size_t(wrap(s, t.length) / race_track::kStep))]);
    return std::sqrt(a_lat / std::max(k, 1e-4f));
}

struct TrafficPlan {
    float line, limit = 1e9f;
    bool rear_clear = true;
};

// Plan once for the nearest car in our path. All the other cars still
// constrain the available space, regardless of the order of the field.
inline TrafficPlan plan_traffic(Driver& driver, const race_track::Track& track, const DriverTune& tune,
                                const DriverIn& in, const race_track::Near& here, const std::vector<Other>& others,
                                float speed, float braking, bool follow, bool single_file, float dt) {
    const float edge = std::max(0.f, race_track::half_width(track) - in.half_width - .45f);
    driver.pass_left = follow || single_file || driver.pit_lane ? 0.f : std::max(0.f, driver.pass_left - dt);
    TrafficPlan plan{driver.pass_left > 0 ? driver.pass_lane : tune.line};
    if (driver.pit_lane) plan.limit = 16.f;
    float left = -edge, right = edge, nearest = 1e9f;
    const Other* lead = nullptr;
    float pass_reach = 0.f;
    for (const auto& car : others) {
        const float ahead = wrap_signed(car.s - here.s, track.length);
        const float side = car.d - here.d;
        const float width = car.half_width + in.half_width;
        const float gap = ahead - (in.nose + car.tail + .2f);
        if (ahead <= 0.f && -ahead < 8.f + std::max(0.f, car.speed) && std::abs(side) < width + .6f)
            plan.rear_clear = false;
        if (driver.pit_lane) {
            if (ahead > 0.f && ahead < 30.f && std::abs(car.d - race_track::pit_offset(track, car.s)) < 2.6f)
                plan.limit = std::min(plan.limit, std::max(0.f, car.speed + .6f * (gap - 3.f)));
            continue;
        }
        // Keep both cars' space until the rear wing is clear, including
        // when a defensive line or the pass timer changes mid-overlap.
        if (std::abs(ahead) < in.nose + car.tail + 1.8f && std::abs(side) > .6f) {
            if (side > 0.f) right = std::min(right, car.d - width - .55f);
            else left = std::max(left, car.d + width + .55f);
        }
        if (ahead <= 0.f) continue;
        const float closing = std::max(0.f, speed - car.speed);
        const float reach = std::max(10.f + .9f * speed, 8.f + 2.5f * closing);
        const float stopping = closing * closing / (2.f * braking);
        if (ahead > reach && gap > stopping + .4f * speed + 4.f) continue;
        // Both approaches funnel onto one strip of level dirt beside a
        // jump. Establish a gap before the two steering targets converge.
        if (single_file && ahead > .5f && car.speed > .5f && std::abs(car.d) <= edge + 1.f) {
            const float room = 1.5f + .3f * speed;
            plan.limit = std::min(plan.limit, std::max(0.f, car.speed + .65f * (gap - room)));
            continue;
        }
        if (ahead >= nearest) continue;
        const float drift = car.across * std::clamp(gap / std::max(1.f, closing), 0.f, .8f);
        const float clearance = width + .4f;
        if (std::min(side, side + drift) > clearance || std::max(side, side + drift) < -clearance) continue;
        if (gap < 0.f && std::abs(side) > .6f) continue;
        if (car.speed > speed + 1.f && gap > 2.f) continue;
        nearest = ahead;
        pass_reach = reach;
        lead = &car;
    }
    if (driver.pit_lane) { driver.lane = 0.f; plan.line = tune.line; return plan; }
    if (lead) {
        const float gap = nearest - (in.nose + lead->tail + .2f);
        const float closing = std::max(0.f, speed - lead->speed);
        const float width = in.half_width + lead->half_width;
        const float t = std::clamp(gap / std::max(1.f, closing), 0.f, .8f);
        const float future = lead->d + lead->across * t;
        const bool queue = follow && lead->speed > 2.f;
        // A fast approach to a wreck can require several seconds to
        // brake. Check for an escape before committing to that stop.
        auto clear = [&](float lane) {
            if (lane < left || lane > right) return false;
            if (lane > std::min(lead->d, future) - width - .5f &&
                lane < std::max(lead->d, future) + width + .5f) return false;
            const float duration = std::clamp(.45f + std::abs(lane - here.d) / 2.2f, 1.25f, 2.5f);
            for (const auto& q : others) {
                if (&q == lead) continue;
                const float now = wrap_signed(q.s - here.s, track.length);
                const float then = now + (q.speed - speed) * duration;
                const float room = in.nose + q.tail + 1.5f;
                if (std::max(now, then) < -room || std::min(now, then) > nearest + room) continue;
                const float end = q.d + q.across * .8f;
                const float margin = in.half_width + q.half_width + .35f;
                if (std::max(q.d, end) > std::min(here.d, lane) - margin &&
                    std::min(q.d, end) < std::max(here.d, lane) + margin) return false;
            }
            return true;
        };
        const float to_left = std::max(-edge, std::min(lead->d, future) - width - 1.f);
        const float to_right = std::min(edge, std::max(lead->d, future) + width + 1.f);
        const bool prefer_left = std::abs(lead->d - here.d) > .5f ? here.d < lead->d : future > 0.f;
        float lane = prefer_left ? to_left : to_right;
        bool pass = false;
        if (!queue) {
            if (driver.pass_left > 0 && clear(driver.pass_lane)) { lane = driver.pass_lane; pass = true; }
            else if (clear(lane)) pass = true;
            else { lane = prefer_left ? to_right : to_left; pass = clear(lane); }
        }
        if (!pass) {
            driver.pass_left = 0.f;
            plan.line = here.d;
            const float space = 2.f + speed * (queue ? std::max(.4f, in.wheel_damage * .55f) : .32f - .16f * tune.nerve);
            const float match = lead->speed + .55f * (gap - space);
            const float stop = lead->speed + std::sqrt(2.f * braking * std::max(0.f, gap - 2.f - .25f * speed));
            plan.limit = std::min(plan.limit, std::max(0.f, std::min(match, stop)));
        } else if (nearest <= pass_reach) {
            plan.line = driver.pass_lane = lane;
            driver.pass_left = 1.35f;
            // Do not assume the car is already in its new lane. Leave
            // enough time to steer the remaining distance on the tyres.
            const float sign = lane < future ? -1.f : 1.f;
            const float move = std::max(0.f, width + .25f - sign * (here.d - future));
            const float time = .35f + .3f * (1.f - tune.nerve) + move / 2.2f;
            plan.limit = std::min(plan.limit, std::max(2.f, lead->speed + std::max(0.f, gap - 1.f) / time));
        }
    }
    plan.line = left <= right ? std::clamp(plan.line, left, right) : std::clamp(here.d, -edge, edge);
    return plan;
}

// One step of a driver. `grip_g`: what the tyres hold on this ground in m/s2 (the dirt's grip x the car's gravity);
// `pace_k`: the rubber band's factor (and a test's); `others`: the other cars near.
inline DriverOut drive(Driver& D, const race_track::Track& T, const DriverTune& tune, const DriverIn& in, const std::vector<Other>& others,
                       float grip_g, float pace_k, float dt, bool asphalt=false) {
    DriverOut o;
    const float hw = race_track::half_width(T);
    const float speed = glm::length(glm::vec2(in.vel.x, in.vel.z));
    race_track::Near nr;
    const bool found = race_track::nearest(T, in.pos.x, in.pos.z, 80.0f, nr);
    // Pick up the separated lane from the service apron. Stay with it
    // through the taper, even where it overlaps the racing surface.
    const float pit=asphalt && found ? race_track::pit_offset(T,nr.s):0.f;
    const float lane_half=race_track::pit_half_width();
    const float across=(nr.d-pit)*(pit<0.f ? -1.f:1.f);
    // Cars against the racing side of the wall still want the track.
    const bool enter=std::abs(pit)>hw+2.f*lane_half && across>=-lane_half-.6f;
    D.pit_lane=pit!=0.f && (D.pit_lane || enter) && std::abs(across)<lane_half+8.f;
    D.on_track = found && (D.pit_lane || std::abs(nr.d) < hw + 2.5f);
    if (found) { D.last_s = nr.s; D.last_d = nr.d; }
    // WHAT GOES WRONG, and for how long
    D.flip_t = in.up_y < 0.35f ? D.flip_t + dt : 0.0f;
    D.off_t = (!found || (!D.pit_lane && std::abs(nr.d) > hw + 9.0f)) ? D.off_t + dt : std::max(0.0f, D.off_t - 2.0f * dt);
    if (D.on_track && speed > 4.0f && in.up_y > 0.8f && in.wheels_down >= 3) { D.good_s = nr.s; D.has_good = true; D.tries = 0; }
    if (D.flip_t > 3.0f || D.off_t > 5.0f || !found) D.wants_reset = true;
    if (D.wants_reset) { o.brake = 1.0f; return o; }
    if (D.hold_t > 0.0f) { D.hold_t -= dt; o.brake = 1.0f; o.hand = 1.0f; return o; }       // (just put back: the time lost)
    // THE LINE: the way round the ramps, the driver's own line, a step aside
    // Account for damaged running gear when planning braking and turn-in.
    // The car itself still has to make the stop on its remaining grip.
    const float damage=std::clamp(in.wheel_damage,0.f,1.f);
    grip_g*=1.f-.48f*damage;
    const bool follow=damage>.45f || in.caution_limit>0 || in.cooling_down;
    if (in.cooling_down) pace_k=std::min(pace_k,.92f);
    const float a_lat = grip_g * tune.pace * pace_k, a_brake = grip_g * tune.brake * pace_k;
    const float look = D.pit_lane ? 14.f : std::max(7.0f, (asphalt ? .68f : .55f) * speed);
    const float wr = race_track::way_round(T, nr.s + look);
    const bool single_file = !asphalt && !others.empty() &&
        (std::abs(wr) > .3f || std::abs(race_track::way_round(T, nr.s + look + 16.f)) > .3f);
    const auto traffic = plan_traffic(D, T, tune, in, nr, others, speed, std::max(1.f, a_brake), follow, single_file, dt);
    const float cap_v = traffic.limit, want_lane = traffic.line - tune.line;
    D.lane += std::clamp(want_lane - D.lane, -2.2f * dt, 2.2f * dt);
    glm::vec2 ad;
    glm::vec3 tgt = race_track::at(T, nr.s + look, &ad);
    {
        // (beside a ramp the way round is the line: the driver's own line and the step aside only where it leaves room)
        float off = wr + (std::abs(wr) > 0.3f ? std::clamp(D.lane, -0.5f, 0.5f) : tune.line + D.lane);
        off = std::clamp(off, -(hw - 1.2f), hw - 1.2f);
        if (D.pit_lane) off=race_track::pit_offset(T,nr.s+look);
        tgt.x += -ad.y * off; tgt.z += ad.x * off;
    }
    const glm::vec2 to = glm::vec2(tgt.x - in.pos.x, tgt.z - in.pos.z);
    const float tl = glm::length(to);
    const glm::vec2 tn = tl > 1e-3f ? to / tl : glm::vec2(in.fwd.x, in.fwd.z);
    const float err = std::atan2(glm::dot(tn, glm::vec2(in.right.x, in.right.z)), glm::dot(tn, glm::vec2(in.fwd.x, in.fwd.z)));
    // THE SPEED the bends ahead allow, braking counted in
    float vt = 1e9f;
    // On a descent some of the brakes' work has to absorb the height lost.
    // Look far enough ahead to brake from the end of the long straight.
    const float horizon=asphalt ? std::clamp(speed*speed/(2.f*std::max(2.f,a_brake))+50.f,130.f,430.f) : 110.f;
    for (float a=0.f; a<horizon; a+=2.f) {
        const float cv=corner_speed(T,nr.s+a,a_lat);
        const float dh=asphalt ? race_track::at(T,nr.s+a).y-in.pos.y : 0.f;
        const float work=std::max(0.f,a_brake*a+9.81f*dh);
        vt=std::min(vt,std::sqrt(cv*cv+2.f*work));
    }
    // Keep speed over a jump with a straight landing. Where a bend begins
    // on the landing, set the take-off speed while the tyres still have
    // grip. At the landing use at most 85% of the available lateral
    // acceleration so the car can settle while it starts to turn.
    if (!asphalt && cap_v > 1e8f) {
        for (const auto& lip : race_track::lips(T)) {
            const float distance = wrap(lip.s - nr.s, T.length);
            if (distance >= 45.f) continue;
            float launch = 1e9f;
            for (float a = 0.f; a <= 36.f; a += 2.f)
                launch = std::min(launch, corner_speed(T, lip.s + a, 0.85f * grip_g));
            // Finish slowing before the suspension loads on the ramp.
            vt = std::sqrt(launch * launch + 2.f * a_brake * std::max(0.f, distance - 12.f));
            break;
        }
    }
    vt = std::min(vt, cap_v);
    if (in.caution_limit>0) vt=std::min(vt,in.caution_limit);
    if (damage>.45f) vt=std::min(vt,16.f+65.f*(1.f-damage));
    // (far off its line, or pointing away from it: gently)
    if (std::abs(err) > 0.9f) vt = std::min(vt, 7.0f);
    if (!D.on_track) vt = std::min(vt, 11.0f);
    D.target_v = vt;
    // HELD UP: no speed with the throttle open -> back off a little with the wheels turned the other way, then again
    if (!traffic.rear_clear || cap_v <= 1.2f) D.back_t = 0.f;
    if (D.back_t > 0.0f) {
        D.back_t -= dt;
        o.throttle = -0.7f; o.steer = std::clamp(-err * 2.0f, -1.0f, 1.0f);
        return o;
    }
    D.stuck_t = (speed < 1.2f && cap_v > 1.2f) ? D.stuck_t + dt : 0.0f;
    if (D.stuck_t > 2.2f) {
        D.stuck_t = 0.0f;
        if (++D.tries > 3) { D.wants_reset = true; o.brake = 1.0f; return o; }
        if (traffic.rear_clear) D.back_t = 1.5f;
    }
    o.throttle = speed < vt ? 1.0f : 0.0f;
    o.brake = speed > vt + 1.5f ? std::clamp((speed - vt) * 0.25f, 0.35f, 1.0f) : 0.0f;
    if (cap_v<.1f) { o.throttle=0.f; o.brake=1.f; }
    o.steer = std::clamp(err * 2.2f, -1.0f, 1.0f);
    // (in the air: hands off, level)
    if (in.wheels_down == 0) { o.steer *= 0.3f; o.brake = 0.0f; }
    return o;
}

// Where a car that asked to be put back goes: on the course line (the way round a ramp), `back` metres before where
// it last was on the track going - or where it is nearest now, when it never was.
inline float put_back_s(const Driver& D, const race_track::Track& T, float back = 6.0f) {
    return wrap((D.has_good ? D.good_s : D.last_s) - back, T.length);
}

}  // namespace vibe::game::race
