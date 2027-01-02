#pragma once
// VIBE_LOG_ODD_MOVES=<metres> (2027-01-02; the owner: "no weird movements"): everybody posed every frame within that distance
// of the eye, measured as DRAWN (the rows that go to the card: every layer, guard and fit is in them), every frame. What looks odd
// to somebody who watches, in numbers:
//   pop    a joint that goes further in one frame than in the one before and the one after (cm, against the body)
//   whip   a hand that is moved faster than an unhurried person does (m/s, against the chest)
//   slide  of heel and toe of both feet the slowest still moves over the ground (m/s over a quarter of a second): nothing is planted
//   spin   the whole body turns faster than somebody can (deg/s); hop: its height jumps (cm in a frame)
//   inside two people stand in the same place
// Every 600 frames the worst of it by what was played: kind, clip, how often, how bad, and one example to go and look at.
#include "engine/log.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe::oddmoves {

inline float radius() {
    static const float r = std::getenv("VIBE_LOG_ODD_MOVES") ? float(std::atof(std::getenv("VIBE_LOG_ODD_MOVES"))) : 0.0f;      // VIBE_LOG_ODD_MOVES=<metres>: jerks, sliding feet, jumps of everybody that near, as drawn, by the clip that played (people/odd_moves.h)
    return r;
}

constexpr int kJoints = 15;
inline const std::array<const char*, kJoints>& names() {
    static const std::array<const char*, kJoints> n{ "Hips", "Spine2", "Head", "LeftArm", "LeftForeArm", "LeftHand", "RightArm", "RightForeArm", "RightHand", "LeftLeg", "LeftFoot", "LeftToeBase", "RightLeg", "RightFoot", "RightToeBase" };
    return n;
}
constexpr int kChest = 1, kHandL = 5, kHandR = 8, kFootL = 10, kToeL = 11, kFootR = 13, kToeR = 14;

struct Who {
    uint64_t frame = 0;
    int      have = 0;                                       // frames in a row
    std::array<std::array<glm::vec3, kJoints>, 4> p{};       // from his place, turned as the world is: [0] the newest
    std::array<glm::vec3, 4> foot{}, ats{};                 // heels and toes in the world; his place, [0] the newest
    std::array<float, 4>     dt{};
    glm::vec3 at{0.0f};
    float     yaw = 0.0f, slid = 0.0f, slid_t = 0.0f, went = 0.0f;
    std::array<std::string, 4> what;
};

struct Sum { int n = 0; float worst = 0.0f; uint32_t id = 0; uint64_t frame = 0; glm::vec3 at{0.0f}; std::string more; };
struct All { std::unordered_map<uint32_t, Who> who; std::map<std::pair<std::string, std::string>, Sum> sums; uint64_t watched = 0, reported = 0; std::map<std::string, uint64_t> played; };
inline All& all() { static All a; return a; }

// VIBE_LOG_ODD_EACH=<n>: the first n of them as they happen as well, each with what was going on in him (`why`)
inline uint32_t one() { static const uint32_t n = std::getenv("VIBE_LOG_ODD_WHO") ? uint32_t(std::atoi(std::getenv("VIBE_LOG_ODD_WHO"))) : 0u; return n; }      // VIBE_LOG_ODD_WHO=<body>: with it, this one's hips, head, elbows and hands in every picture (the body numbers are the same every run)
inline int each() { static const int n = std::getenv("VIBE_LOG_ODD_EACH") ? std::atoi(std::getenv("VIBE_LOG_ODD_EACH")) : 0; return n; }

template <class Why>
void note(const char* kind, const std::string& what, float how, uint32_t id, uint64_t frame, glm::vec3 at, const std::string& more, Why&& why) {
    static std::map<std::string, int> told;
    if (each() > 0 && told[kind] < each()) { ++told[kind]; log::infof("[odd1] frame %llu %s %.1f body %u %s %s | %s", static_cast<unsigned long long>(frame), kind, double(how), id, what.c_str(), more.c_str(), why().c_str()); }
    Sum& s = all().sums[{ kind, what }];
    ++s.n;
    if (how > s.worst) { s.worst = how; s.id = id; s.frame = frame; s.at = at; s.more = more; }
}

// One person, one frame, in the frame's serial part. `rows`: the pose as it goes to the card (three rows a bone), `rest`: the joints it
// turns about, `bone`: the joints of names() among them (-1: none), `what`: what plays; `hurried`: runs, fights, falls, dances.
template <class Why>
void person(uint32_t id, std::span<const glm::vec4> rows, std::span<const glm::vec3> rest, const std::array<int, kJoints>& bone, const glm::mat4& model, float dt, uint64_t frame,
                   const std::string& what, bool hurried, bool carried, Why&& why) {
    if (dt < 1e-4f || frame < 150) return;      // (the world settles)
    All& A = all();
    Who& w = A.who[id];
    if (w.frame + 1 != frame) w = Who{};
    w.frame = frame;
    std::array<glm::vec3, kJoints> now{};
    const glm::mat3 turn(model);
    for (int k = 0; k < kJoints; ++k) {
        const int b = bone[size_t(k)];
        if (b < 0 || size_t(b) * 3 + 2 >= rows.size() || size_t(b) >= rest.size()) return;
        const glm::vec4 q(rest[size_t(b)], 1.0f);
        now[size_t(k)] = turn * glm::vec3(glm::dot(rows[size_t(b) * 3], q), glm::dot(rows[size_t(b) * 3 + 1], q), glm::dot(rows[size_t(b) * 3 + 2], q));
    }
    const glm::vec3 at(model[3]);
    const float yaw = std::atan2(model[2][0], model[2][2]);
    ++A.watched; ++A.played[what];
    for (int k = 3; k > 0; --k) { w.p[size_t(k)] = w.p[size_t(k - 1)]; w.dt[size_t(k)] = w.dt[size_t(k - 1)]; w.what[size_t(k)] = w.what[size_t(k - 1)]; w.ats[size_t(k)] = w.ats[size_t(k - 1)]; }
    w.p[0] = now; w.dt[0] = dt; w.what[0] = what; w.ats[0] = at;
    if (one() && id == one()) {
        std::string s;
        for (const int k : { 0, 2, 4, kHandL, 7, kHandR, kFootL, kFootR }) { char b[64]; const glm::vec3 q = at + now[size_t(k)]; std::snprintf(b, sizeof b, " | %s %.3f %.3f %.3f", names()[size_t(k)], double(std::fmod(q.x, 10.0f)), double(std::fmod(q.y, 10.0f)), double(std::fmod(q.z, 10.0f))); s += b; }
        log::infof("[oddwho] frame %llu %s%s | %s", static_cast<unsigned long long>(frame), what.c_str(), s.c_str(), why().c_str());
    }
    const std::string change = w.have >= 2 && w.what[2] != what ? " (from " + w.what[2] + ")" : w.have >= 1 && w.what[1] != what ? " (from " + w.what[1] + ")" : "";
    const float even = dt * 60.0f;                            // (a longer frame moves things further)
    if (w.have >= 3) {
        float worst = 0.0f; int which = 0;
        for (int k = 0; k < kJoints; ++k) {
            const size_t j = size_t(k);
            auto p = [&](int f) { return w.p[size_t(f)][j] + (k > 2 && k < 9 ? -w.p[size_t(f)][kChest] : w.ats[size_t(f)]); };      // (arms against the chest, the rest in the world: a new place the pose makes up for is no jump)
            const float d0 = glm::distance(p(2), p(3)) / w.dt[2], d1 = glm::distance(p(1), p(2)) / w.dt[1], d2 = glm::distance(p(0), p(1)) / w.dt[0];
            const float over = (d1 - std::max(d0, d2)) / 60.0f;
            if (over > worst) { worst = over; which = k; }
        }
        if (worst > (hurried ? 0.035f : 0.012f)) note("pop", w.what[1], worst * 100.0f, id, frame, at, std::string(names()[size_t(which)]) + change, why);
    }
    if (w.have >= 1) {
        const float h = std::max(glm::distance(now[kHandL] - now[kChest], w.p[1][kHandL] - w.p[1][kChest]), glm::distance(now[kHandR] - now[kChest], w.p[1][kHandR] - w.p[1][kChest])) / dt;
        if (!hurried && h > 2.2f) note("whip", what, h, id, frame, at, change, why);
        float dy = yaw - w.yaw;
        dy -= 6.2831853f * std::round(dy / 6.2831853f);
        if (const float s = glm::degrees(std::abs(dy)) / dt; s > (hurried ? 720.0f : 260.0f)) note("spin", what, s, id, frame, at, change, why);
        if (const float u = std::abs(at.y - w.at.y); !carried && u > 0.045f * even) note("hop", what, u * 100.0f, id, frame, at, change, why);
    }
    const std::array<glm::vec3, 4> foot{ at + now[kFootL], at + now[kToeL], at + now[kFootR], at + now[kToeR] };
    if (w.have >= 1 && !carried) {
        float least = 1e9f;
        for (size_t k = 0; k < 4; ++k) least = std::min(least, glm::length(glm::vec2(foot[k].x - w.foot[k].x, foot[k].z - w.foot[k].z)));
        w.slid += least; w.slid_t += dt; w.went += glm::length(glm::vec2(at.x - w.at.x, at.z - w.at.z));
        if (w.slid_t >= 0.25f) {
            const float v = w.slid / w.slid_t;
            if (v > (w.went / w.slid_t > 2.2f ? 1.2f : 0.16f)) note("slide", what, v, id, frame, at, "going " + std::to_string(w.went / w.slid_t).substr(0, 4) + " m/s" + change, why);
            w.slid = w.slid_t = w.went = 0.0f;
        }
    }
    w.foot = foot; w.at = at; w.yaw = yaw;
    ++w.have;
}

inline void report(uint64_t frame) {
    All& A = all();
    if (frame % 600 != 0 || A.reported == frame) return;
    A.reported = frame;
    std::vector<const std::pair<const uint32_t, Who>*> near_;
    for (const auto& e : A.who) if (e.second.frame + 2 >= frame) near_.push_back(&e);
    for (size_t i = 0; i < near_.size(); ++i) for (size_t k = i + 1; k < near_.size(); ++k) {
        const glm::vec3 d = near_[i]->second.at - near_[k]->second.at;
        if (const float l = glm::length(glm::vec2(d.x, d.z)); l < 0.34f && std::abs(d.y) < 0.9f) note("inside", near_[i]->second.what[0], (0.34f - l) * 100.0f, near_[i]->first, frame, near_[i]->second.at, "and " + std::to_string(near_[k]->first) + ", " + near_[k]->second.what[0], [] { return std::string(); });
    }
    std::vector<std::pair<std::pair<std::string, std::string>, Sum>> v(A.sums.begin(), A.sums.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first.first != b.first.first ? a.first.first < b.first.first : a.second.worst * float(std::min(a.second.n, 20)) > b.second.worst * float(std::min(b.second.n, 20)); });
    log::infof("[odd] frame %llu: %llu people-frames watched", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(A.watched));
    std::string kind; int shown = 0;
    for (const auto& [k, s] : v) {
        if (k.first != kind) { kind = k.first; shown = 0; }
        if (++shown > 14) continue;
        log::infof("[odd] %-6s %5.1f x%-4d of %llu  %s: body %u frame %llu at (%.1f %.1f %.1f) %s", k.first.c_str(), double(s.worst), s.n, static_cast<unsigned long long>(A.played[k.second]), k.second.c_str(), s.id,
                   static_cast<unsigned long long>(s.frame), double(s.at.x), double(s.at.y), double(s.at.z), s.more.c_str());
    }
}

}  // namespace vibe::oddmoves
