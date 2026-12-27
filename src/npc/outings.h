#pragma once
// WHERE SOMEBODY GOES IN HIS FREE HOURS, AND HOW (2026-12-26; the owner: "a NPC could have a destination. Walk or car.
// Internal route planner").
//
// No central brain: everybody decides for himself, from his own day (town.h Day: hungry, short of food, whom he is with,
// what he works at - npc/lives.h), and asks here what there is to go to. What is shared is only the way there: the
// drivers' planner over all the lanes (npc/commute.cpp plan), the sites' graphs and meshes for who walks.
//
// The places a car can go to are the car parks the commuters have (npc.h CommuteSetup::Bay::work, `sites`: what people come
// for, when, for how long - the first four are written here, the others in their packages: engine/place_traffic.h). A driver off duty
// asks now and then (Commute::update_drivers hands him the answer); he walks to his car, drives, parks, is inside for a
// while and drives home again - or straight on to his work when his shift begins.
// Numbers only: tests/test_lives.cpp ([outings]).
#include "npc/town.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace vibe::npc::outings {

enum : int { None = -1, Tower = 0, Shops = 1, Power = 2, Circuit = 3, kFirst = 4 };       // (as CommuteSetup::Bay::work; from kFirst on: the packages' own)

// WHAT PEOPLE COME FOR: one bit each; the hobbies in the order of town::Hobby.
constexpr uint32_t kShop = 1, kMeal = 2, kCompany = 4, kVisit = 8;       // (kVisit: to see somebody who is ill, or a doctor)
constexpr uint32_t hobby_bit(town::Hobby h) { return 16u << uint32_t(h); }
struct Word { const char* word; uint32_t bit; };
inline constexpr Word kWords[] = {
    { "shop", kShop }, { "meal", kMeal }, { "company", kCompany }, { "visit", kVisit },
    { "cycling", hobby_bit(town::Hobby::Cycling) }, { "photography", hobby_bit(town::Hobby::Photography) }, { "dancing", hobby_bit(town::Hobby::Dancing) },
    { "jazz", hobby_bit(town::Hobby::Jazz) }, { "gardening", hobby_bit(town::Hobby::Gardening) }, { "hiking", hobby_bit(town::Hobby::Hiking) },
    { "painting", hobby_bit(town::Hobby::Painting) }, { "football", hobby_bit(town::Hobby::Football) }, { "other", hobby_bit(town::Hobby::Other) } };

struct Site {
    std::string name;
    uint32_t what = 0;                  // the bits above; 0: nobody but its staff comes
    float from = 8.0f, to = 22.0f;      // open (`to` past midnight: 26)
    float stay0 = 140.0f, stay1 = 380.0f;       // s of the game's clock
    float weight = 1.0f;                // how often it is chosen among the places that offer the same
    int   staff = 0;                    // so many of the island's drivers work here (a package's: taken from the hotel's, so that a new place makes no new cars)
    uint8_t dress = 1;                  // what they wear: 0 their own clothes, 1 the office's, 2 a technician's, 3 a paramedic's, 4 the yard's
    float later = 0.0f;                 // their shift begins so many hours after the others'
    bool  nights = false;               // ... and is as long at night
    bool  outside = false;              // there is no door to go in at: who comes stands about in the open while he is there
    bool open(float hour) const { return (hour >= from && hour < to) || hour + 24.0f < to; }
};
// The first four, by code: the hotel and its tower, the shopping centre, the power station, Northbank.
inline const std::vector<Site>& first_sites() {
    using H = town::Hobby;
    static const std::vector<Site> S = {
        { "tower", kMeal | kCompany | hobby_bit(H::Dancing) | hobby_bit(H::Jazz), 8.0f, 22.0f, 140.0f, 380.0f, 1.0f, 0, 1 },
        { "shopping centre", kShop | kMeal | kCompany | hobby_bit(H::Gardening) | hobby_bit(H::Hiking) | hobby_bit(H::Painting) | hobby_bit(H::Other), 8.5f, 20.0f, 90.0f, 260.0f, 1.0f, 0, 1 },
        { "power station", 0, 0.0f, 24.0f, 360.0f, 1200.0f, 1.0f, 0, 2, 0.0f, true },
        { "Northbank", kCompany | hobby_bit(H::Cycling) | hobby_bit(H::Football) | hobby_bit(H::Photography), 10.0f, 19.0f, 180.0f, 480.0f, 1.0f, 0, 2 } };
    return S;
}
inline bool open(int site, float hour) { return site >= 0 && size_t(site) < first_sites().size() && first_sites()[size_t(site)].open(hour); }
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
inline int wish(const town::Population& p, int id, float hour, float fair, int base, const std::vector<Site>& sites = first_sites()) {
    if (id < 0 || id >= p.stats.population || p.minute < 0) return None;
    if (p.on_duty(id, p.minute / 1440, hour) || p.on_leave(id, p.minute) || p.limping(id)) return None;
    const uint32_t luck = town::hash(p.key(id) ^ uint32_t(p.minute / kWindow) * 0x2f6eu);
    const auto day = p.day(id, hour, fair);
    if (day.sleeping || day.intent == town::Intent::Home || day.intent == town::Intent::Work || day.intent == town::Intent::Recover) return None;
    const auto c = p.character(id);
    // (how often: somebody who likes company twice as often as somebody who does not; in the rain less, but for food)
    float urge = 0.18f + 0.22f * c.sociability;
    uint32_t want = 0;
    switch (day.intent) {
    case town::Intent::Shop: want = kShop; urge = 0.8f; break;
    case town::Intent::Meal: want = kMeal; break;
    case town::Intent::Social: want = kCompany; urge += 0.15f; break;
    case town::Intent::Hobby: want = hobby_bit(day.hobby); break;
    default: return None;                               // (tired: he stays in)
    }
    // (somebody he is close to is ill: he goes to see him; and now and then anybody has to see a doctor)
    const int with = p.partner(id, p.minute / 1440), friend_ = size_t(id) < p.history.size() ? int(p.history[size_t(id)].friend_id) - 1 : -1;
    if ((with >= 0 && p.on_leave(with, p.minute)) || (friend_ >= 0 && friend_ < p.stats.population && p.on_leave(friend_, p.minute))) { want = kVisit; urge = 0.6f; }
    else if ((luck >> 26) == 7u) { want = kVisit; urge = 0.5f; }
    if (day.goal == town::Goal::Save && want > kShop && want != kVisit) urge *= 0.5f;       // (it all costs money)
    if (want != kShop && want != kVisit) urge *= 0.5f + 0.5f * std::clamp(fair, 0.0f, 1.0f);
    if (float((luck >> 8) & 0xffffu) / 65535.0f >= urge) return None;
    // of the places that offer it, open now and for a while yet, one: each as often as its weight
    const auto fits = [&](size_t s) { return int(s) != base && (sites[s].what & want) && sites[s].open(hour) && sites[s].open(std::fmod(hour + 0.4f, 24.0f)); };
    float all = 0.0f;
    for (size_t s = 0; s < sites.size(); ++s) if (fits(s)) all += sites[s].weight;
    float r = town::chance(luck, 9) * all;
    int to = None;
    for (size_t s = 0; s < sites.size(); ++s) if (fits(s)) { to = int(s); if ((r -= sites[s].weight) <= 0.0f) break; }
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
inline float stay(const Site& s, uint32_t luck) { return s.stay0 + (s.stay1 - s.stay0) * town::chance(luck, 5); }

}  // namespace vibe::npc::outings
