#pragma once
// WHERE THE FEET GO ON A STAIR NOBODY MEASURED (2026-12-28; no engine types; tests/anim/test_footholds.cpp)
//
// A passenger's treads are known: his way over the stair is a line in a file (npc/handholds.h). The player goes where he likes, at the
// pace he likes, and there are stairs all over the world. Here they are found under his way, from the ground's height alone, and
// one place after another is put down on them for anim/footholds.h: a tread at a time at a walk, two at a run.
//
//   what is a stair   at least two risers of 8 to 32 cm the same way, 17 to 65 cm apart, alike. Not a kerb, not rubble, not a hill
//   the next place    is chosen as the foot is about to leave for it and then stays: a change of pace or of the way shows in the ones after it
//   letting go        he stands still, turns off or round, or the stair is over: Footholds::n is 0 and the ordinary walk has the feet
//
// pace(): what a stair leaves of his speed. Nobody climbs at 4 m/s: legs go up at four to four and a half steps a second at most.
#include "anim/footholds.h"

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::anim {

class StairWalk {
public:
    static constexpr float kWalk = 3.f, kCadence = 4.3f, kSprint = 5.1f;      // steps a second at most
    static constexpr int   kMost = 2;                            // treads a step at most (three were tried: legs thrown about at 50 to 80 rad/s)

    struct In {
        float     dt = 0.f;
        glm::vec3 pos{0.f};                      // the feet, world
        glm::vec2 vel{0.f};                      // over the ground, m/s
        glm::vec2 facing{0.f, -1.f};             // unit
        float     wish = 0.f;                    // the pace he asks for, m/s, before the stair takes its share of it
        bool      walking = true;                // on the ground, upright, nothing else has the legs
        bool      arms = true;                   // nothing in his hands: they swing with the legs
    };
    struct Flight { bool any = false; float d = 0.f, rise = 0.f, run = 0.f; };      // metres to its first riser, a riser (below 0: down), a tread

    // `ground(x, z, y)`: the height a foot would stand at there, for one who stands at `y` close by (a tread is asked for from the one before
    // it: from the feet alone those further up are out of reach, and what lies under them was given).
    template <class Ground> const Footholds& update(const In& in, Ground&& ground) {
        const float v = glm::length(in.vel);
        wish_ = std::max(in.wish, .5f);
        rest_ = std::max(rest_ - in.dt, 0.f);
        if (!in.walking || v < .30f) { stop(); look_ = 0.f; flight_ = {}; return feet_; }
        const glm::vec2 way = in.vel / v;
        if (glm::dot(way, in.facing) < .55f) { stop(); return feet_; }      // (sideways or backwards: the walk's own feet)
        if (feet_.n) {
            const float on = glm::dot(way, line_);
            const float a = std::atan2(line_.x * way.y - line_.y * way.x, on), most = 5.f * in.dt;
            if (on < .35f) { stop(); return feet_; }
            const float t = std::clamp(a, -most, most), c = std::cos(t), s = std::sin(t);
            line_ = glm::normalize(glm::vec2(line_.x * c - line_.y * s, line_.x * s + line_.y * c));
            go_on(in, v, ground);
            return feet_;
        }
        look_ -= v * in.dt;
        if (rest_ > 0.f || look_ > 0.f) return feet_;
        look_ = .08f;                            // (again after eight centimetres)
        flight_ = find(in.pos, way, ground);
        if (flight_.any && flight_.d < reach(v) * 1.5f + .25f) begin(in, v, way, ground);
        return feet_;
    }
    // The share of a wished pace that is left on this stair. `wish`: m/s.
    float pace(float wish) const {
        if (!feet_.n && !(flight_.any && flight_.d < .15f * wish)) return 1.f;
        return std::min(climbs(wish, feet_.n ? run_ : flight_.run) / std::max(wish, .1f), 1.f);
    }
    int  treads_a_step() const { return feet_.n ? m_ : 0; }
    void stop() {
        if (feet_.n) rest_ = .25f;               // (its feet are let go of first: footholds_layer.cpp)
        feet_.n = 0; m_ = 0;
    }

    // The first two risers under a line, if they are a stair's.
    template <class Ground> static Flight find(glm::vec3 pos, glm::vec2 way, Ground&& ground) {
        constexpr float kStep = .05f, kFar = 1.9f;
        Flight f;
        float was = ground(pos.x, pos.z, pos.y), edge = -1.f, up = 0.f;
        float at = 0.f, h0 = was;
        for (float d = kStep; d <= kFar; d += kStep) {
            const float h = ground(pos.x + way.x * d, pos.z + way.y * d, was), dh = h - was;
            was = h;
            if (std::abs(dh) < .06f) { if (std::abs(h - h0) > .05f && edge < 0.f) h0 = h; continue; }
            if (std::abs(dh) > .34f) return f;       // (a wall, a drop: no stair beyond it is of interest)
            if (edge < 0.f || d - edge < .11f) {     // (a riser that lies across two samples is one)
                if (edge >= 0.f && dh * up < 0.f) return f;
                up = edge < 0.f ? dh : up + dh; edge = edge < 0.f ? d : edge; at = edge;
                if (std::abs(up) > .34f) return f;
                continue;
            }
            const float run = d - at;
            if (dh * up < 0.f || std::abs(up) < .08f || run < .17f || run > .65f) return f;
            // (the second riser may lie across two samples too: what follows counts with it)
            float rise = dh;
            { const float e = d + kStep, more = ground(pos.x + way.x * e, pos.z + way.y * e, h) - h; if (more * dh > 0.f && std::abs(more) < .34f && std::abs(dh + more) < .34f) rise += more; }
            if (std::abs(std::abs(rise) - std::abs(up)) > .055f || std::abs(rise) < .08f) return f;
            f.any = true; f.d = at - .5f * kStep; f.rise = up; f.run = run;
            return f;
        }
        return f;
    }

private:
    Footholds feet_;
    glm::vec2 line_{0.f, -1.f};          // the way walked, turned after his at 5 rad/s
    Flight    flight_;
    float     run_ = .3f, look_ = 0.f, rest_ = 0.f;
    int       m_ = 0;                    // treads a step
    bool      over_ = false;             // no more risers ahead

    float     wish_ = 1.f;

    // How fast legs go over treads of this length for that wish: a tread a step, or two.
    static float climbs(float wish, float run) {
        const float t = std::clamp(run, .22f, .40f);
        return std::min(wish, wish <= 2.2f ? t * kWalk : 2.f * t * (wish <= 4.6f ? kCadence : kSprint));
    }
    static float reach(float v) { return std::clamp(v / kCadence, .30f, .95f); }
    static float down_of(int m) { return m <= 1 ? .62f : .50f; }
    int  want() const {
        const float m = climbs(wish_, run_) / ((wish_ <= 4.6f ? kCadence : kSprint) * std::max(run_, .15f));
        int n = std::clamp(int(std::ceil(m - .12f)), 1, kMost);
        if (m_ && n < m_ && m > float(m_ - 1) - .30f) n = m_;      // (it does not go to and fro between two)
        while (n > 1 && float(n) * std::abs(flight_.rise) > .60f) --n;
        return n;
    }
    template <class Ground> void begin(const In& in, float v, glm::vec2 way, Ground&& ground) {
        feet_ = {};
        line_ = way; feet_.way = way;
        run_ = flight_.run; over_ = false;
        m_ = want();
        feet_.down = down_of(m_);
        // The first place: on the floor just before the first riser - left to the walk, that foot came down with its toes in it -, or on the
        // first tread when that is too near for a step to it (half a step to it, and the foot was drawn over the floor).
        const float gap = std::max(run_ * float(m_), reach(v));
        const float before = flight_.d - .20f;
        const float d = std::max(before > .75f * gap ? before : flight_.d + run_ * (float(m_) - .5f), .12f);
        const glm::vec2 p = glm::vec2(in.pos.x, in.pos.z) + way * d;
        feet_.add({ p.x, ground(p.x, p.y, in.pos.y), p.y });
        if (!next(v, ground)) { feet_.n = 0; return; }
        next(v, ground);
        feet_.u = std::min(feet_.where(in.pos), .55f);
    }
    // One more place after the last one: `m_` treads on, or a step's length on the level.
    template <class Ground> bool next(float v, Ground&& ground) {
        if (feet_.n >= Footholds::kMax) return false;
        const glm::vec3 from = feet_.at[feet_.n - 1];
        constexpr float kStep = .025f;
        const float level = std::max(reach(v), run_), reach_to = std::max(level, run_ * float(m_)) + .55f;
        float was = from.y, start = -1e9f;               // where the tread that is being crossed began
        int   crossed = 0; float last_edge = -1.f;
        const auto at = [&](float d) { return glm::vec2(from.x, from.z) + line_ * d; };
        const auto put = [&](float d) { const glm::vec2 p = at(d); feet_.add({ p.x, ground(p.x, p.y, was), p.y }); return true; };
        for (float d = kStep; d <= reach_to; d += kStep) {
            const glm::vec2 p = at(d);
            const float h = ground(p.x, p.y, was), dh = h - was;
            was = h;
            const bool riser = std::abs(dh) > .05f;
            if (riser && d - last_edge > .09f) {
                if (std::abs(dh) > .5f) return level < d - .2f ? put(level) : false;      // (an edge, a wall)
                if (crossed == m_ && start > -1e8f) return put(.5f * (start + d - kStep));      // (the m-th tread is this wide: its middle)
                if (crossed == 0 && level < d - .18f && d - .18f > run_ * 1.25f) return put(std::min(level, d - .18f));      // (a landing, with room for a step before its end)
                ++crossed; start = d; last_edge = d;
                continue;
            }
            if (riser) { last_edge = d; start = d; continue; }
            if (crossed == m_ && start > -1e8f && d - start > .62f) return put(start + .5f * run_);      // (the floor at the end of the stair)
        }
        if (crossed == 0) { over_ = true; return feet_.n < 2 ? put(level) : false; }
        return put(start + std::min(.5f * run_, .5f * (reach_to - start)));
    }
    template <class Ground> void go_on(const In& in, float v, Ground&& ground) {
        feet_.way = line_;
        // (what he stands on stays; the place a foot is on its way to comes with him to the side, till it is half way there)
        const float w = feet_.where(in.pos);
        feet_.u = w;
        feet_.arms += std::clamp((in.arms ? m_ == 1 ? .32f : .55f : 0.f) - feet_.arms, -1.5f * in.dt, 1.5f * in.dt);
        const int coming = int(std::floor(w + feet_.down)) + 1;
        const glm::vec2 side(-line_.y, line_.x), p(in.pos.x, in.pos.z);
        for (int k = std::max(coming, 0); k < feet_.n; ++k) {
            const float off = glm::dot(p - glm::vec2(feet_.at[k].x, feet_.at[k].z), side), part = 1.f - std::exp(-in.dt * 9.f);
            feet_.at[k].x += side.x * off * part; feet_.at[k].z += side.y * off * part;
        }
        // (off the line of the ones he has stood on by more than a step's width: he has been pushed, or turns on the spot)
        if (const int k = std::clamp(int(std::lround(w)), 0, feet_.n - 1); std::abs(glm::dot(p - glm::vec2(feet_.at[k].x, feet_.at[k].z), side)) > .45f) { stop(); return; }
        while (!over_ && feet_.n < int(std::floor(w)) + 4) {
            m_ = want();
            feet_.down += std::clamp(down_of(m_) - feet_.down, -.4f * in.dt, .4f * in.dt);
            if (feet_.n >= Footholds::kMax - 1) {      // (the oldest two go: an even number, a foot keeps its places)
                for (int k = 2; k < feet_.n; ++k) feet_.at[k - 2] = feet_.at[k];
                feet_.n -= 2; feet_.u -= 2.f;
                return;
            }
            if (!next(v, ground)) { over_ = true; break; }
        }
        if (feet_.u > float(feet_.n) + footholds::kPast) stop();
    }
};

}  // namespace vibe::anim
