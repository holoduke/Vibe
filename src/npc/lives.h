#pragma once
// A LIFE OF ONE'S OWN (2026-12-26; the owner: "NPCs should have their own life. Goals, work, relationships").
//
// Nobody steers the residents from above. Each has a GOAL he works at for days, and PEOPLE he is something to; both bend
// what he does with his free hours (Population::day), what he spends his money on, whom he talks to and what about.
//
// THE GOAL (Aim, saved with his life): taken in the evening, from what his day was like and what kind of person he is
// (choose); a little further every evening (Population::live, one step a day inside settle: the same after a month
// away as after a month of minutes); reached or let go, it leaves something behind - a thing he saved for, a better job,
// a skill, a pace.
//
// THE PEOPLE are not a table that has to be kept in step on both sides: what two people are to each other on a day is a
// FUNCTION of the two and the day (chapter): two slow waves of their own round how well they suit each other. Both sides
// and every machine get the same answer, at any time, and nothing is saved. It rises and falls: they meet, go out, are a
// couple, have a bad patch, part - some never part, some never begin. What really happens between them in the streets
// (a row, a favour: History) stays what it was and comes first.
// Numbers only: tests/test_lives.cpp ([lives]).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::npc::town {

enum class Goal : uint8_t { None, Save, Career, MakeUp, Company, Love, Master, Fit, Unwind, Count };
enum class Kin : uint8_t { Stranger, Known, Friend, Family, Date, Partner, Strain, Ex, Rival };
enum class Thing : uint8_t { Bicycle, Camera, Guitar, Trip, Car, Count };

struct Aim {
    int goal = 0, since = -1, progress = 0;         // what for, from which day, 0 .. 100
    int reached = 0, dropped = 0;                   // how many goals so far, and how many let go
    int savings = 0, rank = 0, skill = 0, fitness = 0, owns = 0;     // rank 0 .. 3; skill and fitness 0 .. 100; owns: a bit for each Thing
    Goal what() const { return Goal(goal); }
    bool has(Thing t) const { return (owns >> int(t)) & 1; }
    bool master() const { return skill >= 100; }
};

constexpr int kCost[int(Thing::Count)] = { 30, 40, 50, 60, 120 };
// The next thing he saves for: his own order of wishes; a car comes last. Thing::Count: he has it all.
inline Thing wish(uint32_t key, const Aim& a) {
    for (int k = 0; k < 4; ++k) { const int t = int((key >> 13) + uint32_t(k)) % 4; if (!((a.owns >> t) & 1)) return Thing(t); }
    return a.has(Thing::Car) ? Thing::Count : Thing::Car;
}

// What a goal is chosen from, at the end of a day.
struct Evening {
    bool worked = false, employed = false, met = false;     // today; in general; somebody he knows, today
    bool row = false;                                       // an unfinished quarrel with somebody
    bool alone = false;                                     // nobody he goes out with, but somebody it could be
    int cash = 0, stress = 0, age = 30, friends = 0;
    Kin heart = Kin::Stranger;                              // what that somebody is to him today
    float confidence = .5f, sociability = .5f, discipline = .5f, curiosity = .5f, empathy = .5f;
    uint32_t luck = 0;                                      // the day's own number
};

inline float chance(uint32_t luck, int salt) {
    uint32_t x = luck ^ (uint32_t(salt) * 0x9e3779b9u); x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return float(x >> 16) / 65535.0f;
}

inline Goal choose(const Evening& e, const Aim& a) {
    float best = 0.0f; Goal goal = Goal::None;
    auto offer = [&](Goal g, bool possible, float score) { score += 0.55f * chance(e.luck, int(g)); if (possible && score > best) { best = score; goal = g; } };
    offer(Goal::MakeUp, e.row, 0.7f + 0.8f * e.empathy);
    offer(Goal::Unwind, e.stress >= 7, 0.6f + 0.08f * float(e.stress));
    offer(Goal::Save, e.employed && !(a.owns == (1 << int(Thing::Count)) - 1), 0.40f + 0.35f * e.discipline);
    offer(Goal::Career, e.employed && a.rank < 3, 0.25f + 0.35f * e.confidence + 0.30f * e.discipline - 0.10f * float(a.rank));
    offer(Goal::Company, true, 0.15f + 0.60f * e.sociability - 0.15f * float(e.friends));
    offer(Goal::Love, e.alone, 0.35f + 0.30f * (e.sociability + e.confidence));
    offer(Goal::Master, a.skill < 100, 0.25f + 0.50f * e.curiosity);
    offer(Goal::Fit, a.fitness < 60 && e.age < 66, 0.15f + 0.50f * e.discipline);
    return goal;
}

enum class Turn : uint8_t { On, Reached, Dropped };
// One evening further. `cash` is his purse: what he puts aside comes out of it, never what he needs for food and the rent.
inline Turn further(Aim& a, const Evening& e, int day, uint32_t key, int& cash) {
    const int days = day - a.since;
    a.fitness = std::max(0, a.fitness - 1);
    auto gain = [&](float n) { a.progress = std::clamp(a.progress + int(n), 0, 100); return a.progress >= 100; };
    switch (a.what()) {
    case Goal::None: return Turn::Dropped;
    case Goal::Save: {
        const Thing t = wish(key, a);
        if (t == Thing::Count) return Turn::Dropped;
        const int aside = std::clamp((cash - 34) / 2, 0, 9);
        cash -= aside; a.savings += aside;
        a.progress = std::min(100, a.savings * 100 / kCost[int(t)]);
        if (a.savings >= kCost[int(t)]) { a.savings -= kCost[int(t)]; a.owns |= 1 << int(t); return Turn::Reached; }
        return days > 40 ? Turn::Dropped : Turn::On; }
    case Goal::Career:
        if (gain(e.worked ? 7.0f + 9.0f * e.discipline - 0.5f * float(e.stress) : 0.0f)) { a.rank = std::min(3, a.rank + 1); return Turn::Reached; }
        return days > 35 ? Turn::Dropped : Turn::On;
    case Goal::MakeUp:
        if (!e.row) return Turn::Reached;
        gain(12.0f);
        return days > 7 ? Turn::Dropped : Turn::On;
    case Goal::Company:
        if (gain(e.met ? 30.0f + 25.0f * e.sociability : 0.0f)) return Turn::Reached;
        return days > 12 ? Turn::Dropped : Turn::On;
    case Goal::Love:
        if (e.heart == Kin::Partner) return Turn::Reached;
        a.progress = std::max(a.progress, e.heart == Kin::Date ? 60 : 15);
        return days > 14 || !e.alone ? Turn::Dropped : Turn::On;
    case Goal::Master:
        a.skill = std::min(100, a.skill + int((e.worked ? 1.0f : 2.0f) + 3.0f * e.curiosity));
        a.progress = a.skill;
        return a.skill >= 100 ? Turn::Reached : days > 20 ? Turn::Dropped : Turn::On;      // (what he can do he keeps: the next time he goes on from there)
    case Goal::Fit:
        a.fitness = std::min(100, a.fitness + 5 + int(7.0f * e.discipline));
        a.progress = std::min(100, a.fitness * 100 / 80);
        return a.fitness >= 80 ? Turn::Reached : days > 25 ? Turn::Dropped : Turn::On;
    case Goal::Unwind:
        if (e.stress <= 2) return Turn::Reached;
        gain(20.0f);
        return days > 8 ? Turn::Dropped : Turn::On;
    default: return Turn::Dropped;
    }
}

// ---- two people
// How close two people are on a day, -1 .. 1 or so: how well they suit each other, whether it clicked (for good: most
// of it - so that some stay together for years and others never begin), and two slow waves of their own.
inline float closeness(uint32_t pair, float suit, float day) {
    const float a = 6.2831853f * chance(pair, 11), b = 6.2831853f * chance(pair, 12);
    return suit + 1.7f * (chance(pair, 13) - 0.42f) + 0.12f * std::sin(day * (6.2831853f / 13.0f) + a) + 0.30f * std::sin(day * (6.2831853f / 47.0f) + b);
}
constexpr float kCouple = 0.45f, kDating = 0.12f;
// What two who could be a couple are to each other on that day.
inline Kin chapter(uint32_t pair, float suit, int day) {
    const float now = closeness(pair, suit, float(day));
    if (now >= kCouple) return Kin::Partner;
    int ago = 99;                                   // when they were last a couple
    for (int k = 1; k <= 12 && ago == 99; ++k) if (closeness(pair, suit, float(day - k)) >= kCouple) ago = k;
    if (now >= kDating) return ago <= 5 ? Kin::Strain : Kin::Date;
    return ago <= 12 ? Kin::Ex : Kin::Stranger;
}
// ... and two who work together or do the same thing in their free time.
inline Kin company_of(uint32_t pair, float suit, int day) {
    const float now = closeness(pair, suit, float(day));
    return now >= 0.40f ? Kin::Friend : now <= -0.62f ? Kin::Rival : Kin::Known;
}

inline bool together(Kin k) { return k == Kin::Date || k == Kin::Partner || k == Kin::Strain; }
// How much rather he talks to that one than to a stranger standing as near, in metres.
inline float drawn(Kin k) {
    switch (k) {
    case Kin::Partner: return 1.3f; case Kin::Date: return 1.1f; case Kin::Family: return 0.8f; case Kin::Friend: return 0.6f;
    case Kin::Strain: return 0.3f; case Kin::Known: return 0.2f; case Kin::Ex: return -0.9f; case Kin::Rival: return -1.2f;
    default: return 0.0f;
    }
}

// What he says of his goal to somebody who asks how his day is; nullptr: nothing. `n`: one way or another of saying it.
const char* goal_words(const Aim& a, uint32_t key, int n);      // (lives.cpp)

}  // namespace vibe::npc::town
