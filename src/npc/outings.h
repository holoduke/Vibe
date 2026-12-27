#pragma once
// WHERE SOMEBODY GOES IN HIS FREE HOURS, AND HOW (2026-12-26; the owner: "a NPC could have a destination. Walk or car.
// Internal route planner").
//
// No central brain: everybody decides for himself, from his own day (town.h Day: hungry, short of food, whom he is with,
// what he works at - npc/lives.h), and asks here what there is to go to. What is shared is only the way there: the
// drivers' planner over all the lanes (npc/commute.cpp plan), the sites' graphs and meshes for who walks.
//
// The places a car can go to are the car parks the commuters have (npc.h CommuteSetup::Bay::work). A driver off duty
// asks now and then (Commute::update_drivers hands him the answer); he walks to his car, drives, parks, is inside for a
// while and drives home again - or straight on to his work when his shift begins.
// Numbers only: tests/test_lives.cpp ([outings]).
#include "npc/town.h"

namespace vibe::npc::outings {

enum Site : int { None = -1, Tower = 0, Shops = 1, Circuit = 3 };       // (as CommuteSetup::Bay::work; 2, the power station, has no visitors)

struct Hours { float from, to; };
inline Hours hours(int site) { return site == Shops ? Hours{ 8.5f, 20.0f } : site == Circuit ? Hours{ 10.0f, 19.0f } : Hours{ 8.0f, 22.0f }; }
inline bool open(int site, float hour) { const Hours h = hours(site); return hour >= h.from && hour < h.to; }
// How many of the drivers may be out for themselves at once: few while the others drive to work and home - nobody goes to the
// shops for fun through the evening's queue (2026-12-26: with 28 out at 17 h the way out of Shoreside stood twice as often).
inline int most_out(float hour) { return (hour >= 6.5f && hour < 9.5f) || (hour >= 15.5f && hour < 18.0f) ? 6 : 28; }

constexpr int kWindow = 60;             // game minutes one decision holds
constexpr float kCarWalk = 900.0f;      // m: further than this nobody walks who has a car (rain: a third of it)

// By what does he go so far? (`wet`: 0 dry .. 1 pouring)
enum class By : uint8_t { Foot, Car, Bus };
inline By travel(float metres, bool has_car, bool bus, float wet) {
    const float far_ = kCarWalk * (1.0f - 0.66f * std::clamp(wet, 0.0f, 1.0f));
    if (metres <= far_) return By::Foot;
    return has_car ? By::Car : bus ? By::Bus : By::Foot;
}

// Where the driver `id` would like to go to now; None: he stays in. The same answer all through one window: whoever
// asks ten times does not go out ten times as often. `base`: the site he lives or works at (never an outing).
inline int wish(const town::Population& p, int id, float hour, float fair, int base) {
    if (id < 0 || id >= p.stats.population || p.minute < 0) return None;
    if (p.on_duty(id, p.minute / 1440, hour) || p.on_leave(id, p.minute) || p.limping(id)) return None;
    const uint32_t luck = town::hash(p.key(id) ^ uint32_t(p.minute / kWindow) * 0x2f6eu);
    const auto day = p.day(id, hour, fair);
    if (day.sleeping || day.intent == town::Intent::Home || day.intent == town::Intent::Work || day.intent == town::Intent::Recover) return None;
    const auto c = p.character(id);
    // (how often: somebody who likes company twice as often as somebody who does not; in the rain less, but for food)
    float urge = 0.18f + 0.22f * c.sociability;
    int to = None;
    switch (day.intent) {
    case town::Intent::Shop: to = Shops; urge = 0.8f; break;
    case town::Intent::Meal: to = luck & 1 ? Shops : Tower; break;
    case town::Intent::Social: to = (luck & 3) == 0 ? Circuit : (luck & 3) == 1 ? Shops : Tower; urge += 0.15f; break;
    case town::Intent::Hobby:
        to = day.hobby == town::Hobby::Cycling || day.hobby == town::Hobby::Football || day.hobby == town::Hobby::Photography ? Circuit :
             day.hobby == town::Hobby::Dancing || day.hobby == town::Hobby::Jazz ? Tower : Shops;
        break;
    default: return None;                               // (tired: he stays in)
    }
    if (day.goal == town::Goal::Save && to != None && day.intent != town::Intent::Shop) urge *= 0.5f;       // (it all costs money)
    if (day.intent != town::Intent::Shop) urge *= 0.5f + 0.5f * std::clamp(fair, 0.0f, 1.0f);
    if (to == base) to = base == Tower ? Shops : Tower;
    if (float((luck >> 8) & 0xffffu) / 65535.0f >= urge || !open(to, hour) || !open(to, hour + 0.4f)) return None;
    return to;
}

// WHO HAS NO CAR RIDES THE BUS (2026-12-27; npc_people.cpp commuter_plan - it was a draw): the line's places are numbered 0 .. n - 1,
// `shops` the one with the shops (-1: none). Each has one place he lives by and one he works by, for good (neither the shops,
// while there are others).
inline int stop_of(const town::Population& p, int id, bool home, int n, int shops) {
    if (n < 2) return 0;
    const bool some = shops >= 0 && n > 2;                   // (the shops are nobody's home or work)
    const int m = some ? n - 1 : n;
    const uint32_t key = p.key(p.household(id));
    const int h = int(town::hash(key ^ 0x0b05u) % uint32_t(m));
    const int k = home ? h : (h + 1 + int(town::hash(p.key(id) ^ 0x0b06u) % uint32_t(std::max(m - 1, 1)))) % m;
    return some && k >= shops ? k + 1 : k;
}
// Where the resident `id` wants to be now.
inline int ride_to(const town::Population& p, int id, float hour, float fair, int n, int shops) {
    const auto day = p.day(id, hour, fair);
    if (day.sleeping) return stop_of(p, id, true, n, shops);
    switch (day.intent) {
    case town::Intent::Work: return stop_of(p, id, false, n, shops);
    case town::Intent::Shop: return shops >= 0 && open(Shops, hour) ? shops : stop_of(p, id, true, n, shops);
    case town::Intent::Meal: return shops >= 0 && open(Shops, hour) && (town::hash(p.key(id) ^ uint32_t(p.minute / 1440)) & 1) ? shops : stop_of(p, id, day.routine != town::Routine::Work, n, shops);
    case town::Intent::Social: {                             // (to whom he goes out with, else to a friend, else where people are)
        const int with = p.partner(id, std::max(0, p.minute) / 1440), friend_ = int(p.history[size_t(id)].friend_id) - 1;
        const int host = with >= 0 ? with : friend_ >= 0 && friend_ < p.stats.population ? friend_ : p.club[size_t(id)];
        if (host >= 0) return stop_of(p, host, true, n, shops);
        return int(town::hash(p.key(id) ^ uint32_t(p.minute / 240)) % uint32_t(n)); }
    case town::Intent::Hobby: return int(town::hash(uint32_t(day.hobby) * 77u + uint32_t(p.minute / 1440)) % uint32_t(n));      // (where that is done today: all who like it go there)
    default: return stop_of(p, id, true, n, shops);
    }
}

// How long he stays there, in seconds of the game's clock (work_stay's kind: npc/commute.cpp).
inline float stay(int site, uint32_t luck) { const float r = town::chance(luck, 5); return site == Shops ? 90.0f + 170.0f * r : site == Circuit ? 180.0f + 300.0f * r : 140.0f + 240.0f * r; }

}  // namespace vibe::npc::outings
