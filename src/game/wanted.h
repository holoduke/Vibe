#pragma once
// WANTED (2026-12-10, the owner: "shooting someone gives 3 stars; police hunt you; armed military personnel shoot you").
//
// The rules of a player's wanted level, without an engine (tests/test_wanted.cpp "[wanted]"). The game's side - who
// saw what, the police sent, the HUD - is vk_engine/people/wanted_world.cpp; the armed people's fire is npc/armed.h.
//
//   STARS        0..6. A crime sets a FLOOR: the level is raised to it at once (never lowered by a lesser crime).
//                Shots fired near people: 1. Shots at or near the police or a soldier, or where one of them sees it: 2
//                (they fire back at once). Somebody hurt (struck by the player's car and left alive): 2.
//                Somebody shot or killed: 3. A police officer or a soldier killed: 4. A kill while the level is 3
//                or more already adds one star (to 6).
//                NOBODY SAW IT, NO STARS (2026-12-23): all of these need somebody who sees it, other than the one it is done to. One
//                person hurt or killed counts once, however many bullets or pellets hit. An armed one who is shot at with nobody
//                else about reports it himself, if he is still standing kReportS later.
//   DECAY        Only while no police (car or officer) and no armed soldier sees the player: after kSearchAfter
//                seconds unseen the HUD shows SEARCHING (the stars flash); every kDecayS seconds unseen one star goes.
//                Being seen again starts both clocks afresh.
//   CLEARED      by the player's death, or an ARREST: an officer within kArrestR of a player on foot who keeps still
//                (slower than kArrestStill) for kArrestS seconds (Arrest below). The fine is kFinePerStar a star.
//   UNITS        how many police cars hunt: one a star (units_for).
//   WHO SHOOTS   Officers from kOfficerFireStars, soldiers from kSoldierFireStars.
//                The police alone handle a single star earned entirely by driving offences.
#include <algorithm>
#include <cstdint>
#include <cmath>
#include "npc/response.h"

namespace vibe::game::wanted {

constexpr int   kMaxStars = 6;
constexpr int   kMilitaryStars = 4;
constexpr int   kArmourStars = 5;
constexpr int   kFighterStars = 6;
constexpr float kReportS = 1.5f;          // an armed victim's own call for help takes this long
constexpr float kDecayS = 75.0f;          // seconds out of sight a star lasts
constexpr float kSearchAfter = 4.0f;      // seconds unseen before the police are said to be searching
constexpr float kArrestR = 2.8f;          // metres: an officer this near ...
constexpr float kArrestS = 3.0f;          // ... for so many seconds ...
constexpr float kArrestStill = 1.0f;      // ... while the player moves slower than this (m/s) and is on foot
constexpr int   kFinePerStar = 150;       // dollars a star, paid at an arrest
constexpr int   kOfficerFireStars = 2;    // an officer shoots from this level (below it he comes to arrest)
constexpr int   kSoldierFireStars = 1;    // a soldier shoots from this level

enum class Crime : uint8_t {
    ShotsFired = 0,     // a shot fired with people near enough to hear it
    Hurt = 1,           // somebody struck and left alive
    Kill = 2,           // somebody shot or killed
    KillArmed = 3,      // a police officer or a soldier killed
    ShotAtArmed = 4,    // a shot at or near the police or a soldier (its line passing them or a police car), or fired where one sees it
    RedLight, Speeding, AutoTheft, PatrolHit, OfficerHit,
    kCount
};
inline const char* crime_name(Crime c) {
    switch (c) { case Crime::ShotsFired: return "shots fired"; case Crime::Hurt: return "somebody hurt"; case Crime::Kill: return "a kill";
                 case Crime::KillArmed: return "an officer or soldier killed";
                 case Crime::ShotAtArmed: return "shots at the police or soldiers";
                 case Crime::RedLight: return "Running a red light";
                 case Crime::Speeding: return "Reckless speed at a junction";
                 case Crime::AutoTheft: return "Vehicle theft";
                 case Crime::PatrolHit: return "Ramming a police car";
                 case Crime::OfficerHit: return "Striking an officer";
                 default: return "?"; }
}
inline bool needs_witness(Crime c) {
    return c == Crime::RedLight || c == Crime::Speeding || c == Crime::AutoTheft;
}
// These count when anybody else sees them, armed or not (traffic_law.h bystander_sees); the one it is done to does not count.
inline bool needs_bystander(Crime c) {
    return c == Crime::Hurt || c == Crime::Kill || c == Crime::KillArmed;
}
inline bool driving_offence(Crime c) {
    return needs_witness(c) || c == Crime::PatrolHit || c == Crime::OfficerHit;
}
inline int floor_of(Crime c) {
    if (driving_offence(c)) return 1;
    switch (c) { case Crime::ShotsFired: return 1; case Crime::Hurt: return 2; case Crime::Kill: return 3; case Crime::KillArmed: return 4; case Crime::ShotAtArmed: return 2; default: return 0; }
}
// Dispatch distances in metres. A patrol moving away on the ring may have
// to travel far before a legal turn. Keep it available, but ask for a
// nearer inbound car too. Ignore heading when stopped or already close.
inline float dispatch_cost(float distance, float along, float speed, bool assigned) {
    const bool outbound = distance > 90.f && speed > 2.f && along < -0.5f * distance;
    return distance + (outbound ? 800.f : 0.f) - (assigned ? 150.f : 0.f);
}

inline int units_for(int stars) { return std::clamp(stars, 0, kMaxStars); }
inline int units_for(int stars, npc::Response type) {
    const int military = stars >= kMilitaryStars ? 1 : 0;
    const int armour = stars >= kArmourStars ? 2 : 0;
    if (type==npc::Response::MilitaryPolice) return military;
    if (type==npc::Response::Armour) return armour;
    return units_for(stars)-military-armour;
}

// Ground-plane offsets from the last confirmed report, in metres.
struct SearchOffset { float x, z; };
inline SearchOffset search_offset(float lost, int slot, int count) {
    if (lost < kSearchAfter || count < 1) return {};
    // Hold each destination long enough to reach it. Stagger the change so
    // someone is still checking the inner ring while others move outward.
    const int leg = int((lost - kSearchAfter + 0.65f * slot) / 8.f);
    // At six units the old 60 degree step lands exactly on a neighbour
    // whose next leg hasn't started yet. Leave at least 40 degrees there.
    const float step = count>=6 ? .34906585f : 1.04719755f;
    const float angle = 6.2831853f * float(slot) / float(count) + float(leg) * step;
    const float radius = 8.f + 7.f * float((leg + slot) % 3);
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

inline float pursuit_lead(float range, float speed, bool visible) {
    if (!visible || speed < 1.f || range <= 16.f) return 0.f;
    return std::min({(range - 16.f) * .025f, 1.25f, 24.f / speed});
}

struct State {
    int   stars = 0;
    float unseen = 0.0f;       // seconds since the police (or a soldier) last saw the player
    float decay = 0.0f;        // seconds unseen toward the next star lost
    bool traffic_only = false;
    bool police_only() const { return stars == 1 && traffic_only; }
    // A crime. Returns true when the level went up.
    bool crime(Crime c) {
        const int was = stars;
        traffic_only = driving_offence(c) && (was == 0 || traffic_only);
        const bool kill = c == Crime::Kill || c == Crime::KillArmed;
        stars = std::max(stars, floor_of(c));
        if (kill && was >= 3) stars = std::max(stars, was + 1);
        stars = std::min(stars, kMaxStars);
        unseen = 0.0f; decay = 0.0f;      // (a crime is seen by somebody: the search starts from here)
        return stars > was;
    }
    // Every frame: seen by the police or a soldier now?
    void tick(float dt, bool seen) {
        if (stars <= 0) { unseen = decay = 0.0f; return; }
        if (seen) { unseen = decay = 0.0f; return; }
        unseen += dt; decay += dt;
        while (decay >= kDecayS && stars > 0) { decay -= kDecayS; --stars; }
        if (stars == 0) clear();
    }
    // A shot of the player's. heard: somebody near enough to hear it; at_armed: it went at or near the police or a soldier, or
    // one of them saw it fired (ShotAtArmed: two stars at once - the officers fire back). Only heard: one star, and with a
    // level already no more (the search starts again). Returns true when the level went up.
    bool shot(bool heard, bool at_armed) {
        if (at_armed) return crime(Crime::ShotAtArmed);
        if (!heard) return false;
        return crime(Crime::ShotsFired);
    }
    bool searching() const { return stars > 0 && unseen >= kSearchAfter; }
    void clear() { *this = State(); }
};

// AN ARREST: how long an officer has stood by a player who keeps still. tick() true: arrested now (once; it starts again).
struct Arrest {
    float t = 0.0f;
    bool tick(float dt, int stars, float officer_dist, float player_speed, bool on_foot) {
        if (stars <= 0 || !on_foot || officer_dist > kArrestR || player_speed > kArrestStill) { t = 0.0f; return false; }
        t += dt;
        if (t < kArrestS) return false;
        t = 0.0f;
        return true;
    }
};

}  // namespace vibe::game::wanted
