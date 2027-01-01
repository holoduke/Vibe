#pragma once
// The NPC engine: up to a hundred people and cars that live a small life of their own.
//
// It knows nothing of drawing, physics, Vulkan or the network. It is given
//   * a SITE: a text file of where one can walk (nodes and links), sit (seats), stand and do
//     something (spots), park (bays), stop at a pump (stops) and drive (paths) - written by the
//     script that models the place (tools/gasstation/make_gasstation.py -> gasstation.nav);
//   * a ROAD: a closed course, as a function from metres along it to a point and a direction;
// and from a seed it makes its people and cars and steps them in fixed steps:
//   people   staff who work their shift, locals who sit outside and wander in for something,
//            travellers who arrive in a car, fill up, pay, perhaps eat, and drive on;
//   cars     traffic round the course in both directions (each keeps to its right-hand lane and
//            follows the car in front at a time gap and overtakes it when the other lane is free:
//            npc.cpp "THE TRAFFIC"); some of those that pass the site pull in - to a pump or to a
//            parking bay - wait for their people and leave again; a few stand parked.
//
// MULTIPLAYER. One machine is the AUTHORITY: it calls update(). It serialises the state a few
// times a second (serialize(): 31 bytes a view, wire format 8 - no bones or clips: place, heading, speed, pose, act, style, mood); the others apply() what they receive and
// call update() too, which for them only moves the clock that views() blends two states with.
// Nothing here depends on frame rate or on who is watching: the same seed and the same number
// of steps give the same world (tests/test_npc.cpp).
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include "game/traffic_step.h"
#include "game/fall.h"

#include "npc/crowd.h"
#include "npc/unease.h"
#include "npc/pedestrian_cue.h"
#include "npc/town.h"
#include "npc/outings.h"
#include "npc/limits.h"
#include "npc/posts.h"
#include "npc/response.h"
#include "npc/road_graph.h"
#include "npc/walk_ahead.h"
#include "npc/train_ride.h"

namespace vibe::game { struct VaultPlan; }
namespace vibe::npc {
struct Regional;
struct PadClearance;
// (crashes round 5) slide pieces of cars held by a crash, and how many the vehicle space refused - since start (VIBE_LOG_CRASH4 trace)
void crash_slide_counts(int& pieces, int& stops);

// (kMaxAgents, kMaxCommuters, kMaxViews: npc/limits.h - what other modules size their tables by)
constexpr uint16_t kNoCar = 0xFFFF;            // View::car: none
constexpr float kStep = 0.1f;                  // seconds a step
constexpr float kTakeSpeed = 1.5f;             // m/s: a car no faster than this can be taken (take_car)
enum class Kind : uint8_t { Person = 0, Car = 1 };
enum class Pose : uint8_t {
    Stand = 0,        // a person standing idle
    Walk  = 1,
    Sit   = 2,        // on a seat: `pos` is the seat's top, `yaw` the way it faces
    Work  = 3,        // standing, busy with the hands (a till, a pump's nozzle, a stove)
    Drive = 4,        // a car that moves
    Park  = 5,        // a car that stands
    Run   = 6,        // a person running (the soldiers on the road)
};

// Something a person does once, over a fixed time (the renderer plays a clip over it):
enum class Act : uint8_t { None = 0, SitDown = 1, StandUp = 2, CarEnter = 3, CarExit = 4,
                         PutDown = 5, PickUp = 6, Hop = 7 };     // (what is carried, set down at View::aim / taken up from it)
constexpr float kActTime[8] = { 0.0f, 3.2f, 2.6f, 3.6f, 3.4f, 1.7f, 1.6f, 2.0f };      // seconds each takes (Hop, over a rail or a fence - npc_hop.cpp -: View::style is which take, game/vault.h ClimbKind, View::aim the barrier's top)

// WHAT PEOPLE CARRY (View::item: the low four bits are in the hands, the high four what this person
// has set down where it is - on the table in front of its seat, on its desk, on the floor beside
// it: item_place). The renderer has the meshes and the holds (npc_world.cpp "WHAT THEY CARRY").
enum class Item : uint8_t { None = 0, Box = 1, Clipboard = 2, Cup = 3, Bag = 4, Toolbox = 5, Phone = 6, Tablet = 7, Binoculars = 8, Camera = 9, Leash = 12,      // (8, 9: the spotters', 2026-12-07)
                          Rifle = 10, Pistol = 11 };      // (guns, 2026-12-10: an officer with one in his hands is armed - npc/armed.h gun_in_hands; the renderer draws its own weapon)
// Where somebody sets a thing down from where it is: `pos` / `yaw` of a seat (its top, the way it
// faces) or of where it stands. kind: 0 the floor beside (a spot), 1 the table in front of a
// seat (or the counter in front of a stool), 2 a desk (`desk_keys`: the keyboard's middle),
// 3 the seat beside (a bench).
inline glm::vec3 item_place(glm::vec3 pos, float yaw, int kind, glm::vec3 desk_keys = glm::vec3(0.0f)) {
    const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    switch (kind) {
    case 1: return pos + fwd * 0.40f + right * 0.16f + glm::vec3(0.0f, 0.30f, 0.0f);
    case 2: return desk_keys + right * 0.34f + fwd * 0.04f + glm::vec3(0.0f, -0.012f, 0.0f);
    case 3: return pos + right * 0.42f;
    default: return pos + right * 0.42f + fwd * 0.10f;
    }
}

// What a renderer needs of one agent, blended to the present moment.
// View::style of a CAR: what kind it is and what it is doing (bits).
constexpr uint8_t kCarPolice = 1, kCarSiren = 2, kCarOvertaking = 4, kCarBus = 8, kCarBusDoors = 16;      // (kCarBus: the shuttle bus - drawn as one, bus.cpp)

constexpr uint8_t kCarLights = 64;             // a police car at a scene: its light bar flashes, the siren is silent (npc.cpp THE POLICE ON A CALL)
constexpr uint8_t kCarAmbulance = 32;          // an ambulance of npc/medic.h (its light bar flashes blue while kCarSiren is set: vk_engine/medic_world.cpp)
constexpr uint8_t kCarCarried = 128;           // (2026-12-05) a wreck on a recovery truck's winch or bed (npc/works.h Tow): drawn where `pos` says
                                               //  (its body's origin, not laid on the ground), nose up by `aim.x` radians; no lamps, no engine

// Something on or by the road that is not this world's: a player's car, driven or left standing.
// The traffic keeps behind it, stops for it, and goes round it when the other lane is free.
struct Obstacle {
    uint32_t  id = 0;                 // the same thing has the same number from call to call
    glm::vec3 pos{0.0f};
    float     yaw = 0.0f;             // as a View's
    glm::vec3 vel{0.0f};
    float     half_w = 1.02f, half_l = 2.35f;
    bool      hole = false;       // a hole in the road (npc/hazard.h): it stands for good, and is gone round over the verge and the grass when the asphalt beside it is not enough
};

struct View {
    uint16_t  id = 0;            // (< kMaxViews; two bytes since the commuters, 2026-12-01)
    Kind      kind = Kind::Person;
    Pose      pose = Pose::Stand;
    uint8_t   look = 0;          // which of the person's or the car's appearances (the renderer's to map)
    bool      hidden = false;    // a person inside a car
    uint16_t  car = kNoCar;      // a person: the car (a view's id) it came in - it sits in it while hidden; kNoCar none
    uint8_t   seat = 0;          // ... and on which seat: 0 the driver's, 1 beside, 2 behind
    glm::vec3 pos{0.0f};
    Act       act = Act::None;   // a person: what it is in the middle of doing (it stands at `pos` meanwhile) ...
    uint32_t  cast = 0;               // a story scene's person: who it is to look at (people_look's number), whatever its place in the row; 0: by id and look
    float     escort_time = -1.f; // Seconds into the hotel escort scene for its two guards.
    float     act_t = 0.0f;      // ... for how long already (seconds; kActTime says how long it takes)
    uint8_t   style = 0;         // a person: which way of sitting / standing / working (below): the renderer's clip. A car: kCarPolice, kCarSiren, kCarOvertaking
    glm::vec3 aim{0.0f};         // ... and the seat it is sitting down on or getting up from (a car's seat: `car`, `seat`)
    float     yaw = 0.0f;        // radians; 0 looks toward -z, as the player's
    float     speed = 0.0f;      // m/s (negative: a car reversing)
    uint8_t   item = 0;          // a person: what it carries (low four bits) and has set down (high four): Item
    town::Cue civic{};
    game::TrafficPose traffic{};
    game::RecoveryCue recovery{};
    social::Cue pedestrian{};     // local animation and diagnostics, not on the wire
    bool      still = false;     // a story scene's person lying dead (style 6): no breath, no shift of a hand or a knee (not on the wire)
    glm::vec2 tilt{0.0f};        // a person sitting in something that leans: its nose up, its right side down (radians; not on the wire)
    uint8_t   mood = 0;          // a person: THE CROWD (npc/crowd.h) - Mood in the low three bits, its manner in the next three (mood_of, manner_of)
};

// The road: a closed course of `length` metres. at(s) gives the centre line's point and its
// unit direction (x, z) for increasing s; s wraps.
// View::style. Sitting: 0 plain, 1 at the bar (a high stool), 2 eating at a table, 3 talking at a
// table, 4 working at a desk (View::aim: the middle of its keyboard). Standing: 0 plain, 1 arms
// crossed, 2 hands on the hips, 3 at a phone, 4 looking far, 5 pointing at something (View::aim:
// a colleague's screen), 6 talking with whoever stands near, 7 looking at something (View::aim:
// the rocket, the hall below). Working: 0 at a machine (a till's buttons, a tank's valves), 1 a
// cashier, 2 at a pump.
// How somebody walks: `look % 8` - 0, 6 and 7 plainly, 1 briskly, 2 and 5 at ease, 3 a hand or both in the
// pockets, 4 at a phone - and how fast that is, of the plain pace.
constexpr float kPace[8] = { 1.0f, 1.02f, 0.85f, 0.80f, 0.80f, 0.74f, 1.0f, 1.0f };      // (near the paces the clips were made at: npc/walk_ways.h, which of them it is)
constexpr int kSeatHeightCm[2] = { 45, 75 };      // a chair's seat above its floor, a bar stool's
// A desk seat's keyboard when its site's file names none (2026-12-05): a desk's top is 0.76 m over the floor, a chair's
// seat 0.46 - the keyboard 0.30 over the seat and 0.70 m before it (the airfield writes 0.75; the depot's cabin desk 0.66).
constexpr float kDeskReach = 0.70f, kDeskOver = 0.30f;
inline glm::vec3 desk_aim(glm::vec3 seat, float yaw) { return seat + glm::vec3(std::sin(yaw) * kDeskReach, kDeskOver, -std::cos(yaw) * kDeskReach); }
// HOW SOMEBODY IS DRESSED: bits 4..6 of a person's `look` (set from the role when the person is made;
// the renderer picks the outfit, face and colours from it and the person's number - npc_world.cpp,
// player_body.cpp people_look). 0 a soldier in full kit (the runners), 1 a soldier off duty or at
// the base, 2 a civilian, 3 a technician, 4 somebody of the office.
enum class Dress : uint8_t { Soldier = 0, Garrison = 1, Civilian = 2, Technician = 3, Office = 4,
                             Medic = 5,        // (a paramedic of npc/medic.h: a high-vis jacket and green trousers with reflective bands)
                             Worker = 6,       // (the quarry's: a high-vis orange jacket with bands, work trousers, a hard hat - a site's "dress worker")
                             Beach = 7 };      // (Shoreside's beach: swimwear, some a shirt or a summer dress. Bit 7 of `look` set: its staff - bit 3 clear the lifeguard, set the bartender; player_body.cpp people_look)
inline Dress dress_of(uint8_t look) { return Dress((look >> 4) & 7); }
// A POLICE OFFICER (2026-12-09, agent cast2): Dress::Garrison with bits 7 and 3 of `look` both set (npc.cpp makes the
// police cars' officers so; dressed() never gives another garrison person both). The renderer draws a police uniform.
constexpr uint8_t kLookPolice = 0x88;
inline bool is_police(uint8_t look) { return dress_of(look) == Dress::Garrison && (look & kLookPolice) == kLookPolice; }
// A PILOT (2026-12-10, agent kit): Dress::Garrison with bit 7 set and bit 3 clear (dressed() gives a Pilot that pair and no
// other garrison person bit 7). The renderer draws a pilot's shirt when the cast has one. The look byte goes over the wire
// as before: no protocol change (an older build draws him as the garrison off duty).
constexpr uint8_t kLookPilot = 0x80;
inline bool is_pilot(uint8_t look) { return dress_of(look) == Dress::Garrison && (look & kLookPolice) == kLookPilot; }
// THE SHOPS' STAFF (2026-12-10, agent "castfix"; the owner's tour: "clerks and food-court staff have no staff clothes"): Dress::Office
// with the same two bits set (dressed() gives them to a Clerk and to no other office person). The renderer draws the staff outfit
// (engine/mh_people.h kCtxShop). The byte goes over the wire as before: no protocol change.
inline bool is_shop_staff(uint8_t look) { return dress_of(look) == Dress::Office && (look & kLookPolice) == kLookPolice; }
// A HIKER (2026-12-25; the owner: "people walking in the forest should wear hiking clothing and gear"): Dress::Civilian with both bits
// (dressed() gives them to a Hiker and to no other civilian). Drawn in wear.txt's "hike" rows with a rucksack (people/hiker_gear.cpp).
inline bool is_hiker(uint8_t look) { return dress_of(look) == Dress::Civilian && (look & kLookPolice) == kLookPolice; }
// A NIGHT PLACE'S OWN PEOPLE (2026-12-22, the party centre: door, bars, kitchen): Dress::Office with bit 7 set and bit 3 clear (dressed() gives bit 7
// to no office person but a Clerk). Black shirts: engine/mh_people.h kCtxHouse.
inline bool is_house_staff(uint8_t look) { return dress_of(look) == Dress::Office && (look & kLookPolice) == 0x80; }
// THE DRIVER A CAR'S VIEW STANDS FOR (2026-12-10, agent "cops"; the owner: "some police men are dressed as civilians"): who is
// drawn at a car's wheel when the NPC engine has no person of his own there is made from the CAR's look byte - random bits, so a
// police car's driver came out as the garrison off duty, in civilian clothes, nearly always. A police car's driver is an officer
// (the police look); any other car's keeps the car's byte, as before. npc_world.cpp (the person's number), tests [npc][police].
inline uint8_t driver_look(uint8_t car_look, uint8_t car_style) {
    if ((car_style & kCarPolice) && response_of(car_look)!=Response::Patrol)
        return uint8_t(car_look & 7u); // full military kit
    return (car_style & kCarPolice) ? uint8_t((car_look & 0x0Fu) | (uint8_t(Dress::Garrison) << 4) | kLookPolice) : car_look;
}

// ARMED GUARDS (2026-12-09, agent cast2; the owner: "military guards with guns at all checkpoints"). A guard (the
// sites' "guard" spots: the airbase's gate, the launch site's gate, the power station's lock and fence) stands at his
// post at alert, the rifle at low ready, turned toward a player who comes near (the renderer). View::style kStyleGuard.
constexpr uint8_t kStyleGuard = 15;
// Pose::Work, what the hands do beside 0 (seeing to a thing), 1 (a till), 2 (a pump): the harbour's trades (2026-12-22).
constexpr uint8_t kWorkWeld = 3, kWorkFit = 4, kWorkPaint = 5;
// (THE BEACH, 2026-12-22: Work 6 .. 9 and Stand 18 .. 20 are its guests' - npc/beach_life.h)
// (2026-12-14, agent "passenger") Sitting, style kStyleRider: a passenger riding in a vehicle (a story scene's bus - story.cpp
// story_people_views): the hands rest on the thighs and stay there; only small shifts (the renderer: npc_world.cpp).
constexpr uint8_t kStyleRider = 7;
constexpr uint8_t kStyleOperator = 8;      // sitting at a machine's controls (the harbour's forklifts and crane: levels/city/code/harbor_life.cpp)
// WHO IS ARMED - for whoever hooks behaviour to it (firing AI, a challenge at the gate). Derived from what every machine
// already has of a person (Kind, pose, the look's dress, the crowd's mood): no extra byte on the wire.
//   Guard   a soldier who is not running: at a post (style kStyleGuard), or on his way to it; armed
//   Patrol  a soldier on the run (the runners on the road); armed unless he flees
enum class NpcRole : uint8_t { None = 0, Guard = 1, Patrol = 2 };
struct NpcRoleOf { NpcRole role = NpcRole::None; bool armed = false; };
inline NpcRoleOf role_of(const View& v) {
    if (v.kind != Kind::Person || v.hidden || dress_of(v.look) != Dress::Soldier) return {};
    if (v.pose == Pose::Run) return { NpcRole::Patrol, mood_of(v.mood) != Mood::Flee };
    return { NpcRole::Guard, true };
}

struct Road {
    float length = 0.0f;
    std::function<bool(float s, glm::vec3& pos, glm::vec2& dir)> at;
    // WHERE A LANE LIES FURTHER OUT (2026-12-27, the airbase's junction: a lane to wait in before a left turn lies between the
    // road's middle and the lane that goes straight on): the lane of who drives `dir` (+1: along s) lies `push` metres further from
    // the middle over `full` metres either side of `s`, eased in and out over `taper`. All of this world's own traffic counts its
    // place across the road from the lane it has THERE (npc_traffic.cpp rel_of), so nothing else has to know.
    struct Swing { float s = 0.0f; int dir = 1; float full = 0.0f, taper = 1.0f, push = 0.0f; };
    std::vector<Swing> swings;
    // A SMALL PLACE'S OWN ROAD (2026-12-28; engine/sector_roads.h): `limit` m/s its drivers keep to (0: as fast as each likes; with
    // a limit nobody speeds and there are no patrols). `one_way`: the course is driven along s only - a road with two ends is one
    // course there and back, each half beside the other: nobody overtakes on it or turns round in it.
    float limit = 0.0f;
    bool  one_way = false;
    // SEVERAL CIRCUITS IN ONE COURSE (2026-12-30; a city whose quarters have a street of their own each: roads_along): every one is a stretch of s
    // that closes in itself, with kApart of nothing behind it. Who drives on one stays on it: `wrap` brings an s that is a little past its
    // end back to its beginning, and one before its beginning to its end. None named: one circuit, 0 .. length, as every road is else.
    struct Loop { float from = 0.0f, length = 0.0f; };
    static constexpr float kApart = 4000.0f;
    std::vector<Loop> loops;
    const Loop& loop_of(float s) const { size_t i = 0; while (i + 1 < loops.size() && s >= loops[i].from + loops[i].length + 0.5f * kApart) ++i; return loops[i]; }
    float wrap(float s) const {
        if (length <= 0.0f) return 0.0f;
        const Loop l = loops.empty() ? Loop{ 0.0f, length } : loop_of(s);
        s = std::fmod(s - l.from, l.length);
        return (s < 0.0f ? s + l.length : s) + l.from;
    }
    // a - b along it, the short way round; on two circuits: no way at all
    float between(float a, float b) const {
        if (length <= 0.0f) return 0.0f;
        const Loop l = loops.empty() ? Loop{ 0.0f, length } : loop_of(b);
        if (!loops.empty() && loop_of(a).from != l.from) return 1.0e6f;
        float d = std::fmod(a - b, l.length);
        if (d > 0.5f * l.length) d -= l.length;
        if (d < -0.5f * l.length) d += l.length;
        return d;
    }
    // the place u (0 .. 1) of all there is to drive on
    float part(float u) const {
        if (loops.empty()) return length * u;
        float all = 0.0f; for (const Loop& l : loops) all += l.length;
        u *= all;
        for (const Loop& l : loops) { if (u < l.length) return l.from + u; u -= l.length; }
        return loops.back().from;
    }
    // the next place to look at after s, looking along all of it in steps
    float step(float s, float by) const { s += by; if (!loops.empty()) { const Loop& l = loop_of(s); if (s >= l.from + l.length) return &l == &loops.back() ? length : (&l + 1)->from; if (s < l.from) return l.from; } return s; }
    float swing(float s, int dir) const {
        float out = 0.0f;
        for (const Swing& w : swings) {
            if (w.dir != dir) continue;
            float d = std::abs(std::fmod(s - w.s, length));
            d = std::min(d, length - d);
            if (d >= w.full + w.taper) continue;
            const float t = std::max(d - w.full, 0.0f) / w.taper;
            out = std::max(out, w.push * (1.0f - t * t * (3.0f - 2.0f * t)));
        }
        return out;
    }
};

// A course through points (the last is the first: npc_village.cpp), driven at `limit` m/s.
Road road_along(const std::vector<glm::vec3>& points, float limit, bool one_way);
// Several of them in one world (Road::loops), each a course through points as above; all of one kind.
Road roads_along(const std::vector<std::vector<glm::vec3>>& courses, float limit, bool one_way);

// THE COMMUTERS' ROADS (World::set_commute; npc/commute.h). The course (the Road above) is in it by
// itself: both its directions, a lane kLane (1.9 m) right of the centre line. Everything else is given
// as ONE-WAY LANES: points in the order they are driven, along the middle of the lane, at the height of
// its surface. How lanes join is found from where they begin and end (commute.cpp "THE GRAPH"):
//   * a lane that begins on or beside another lane (within 9 m, running the same way) leaves it there:
//     a diverge (a slip road, a turn) - with a lane change blended in when it begins off that lane;
//   * a lane that ends on or beside another lane runs into it there: a merge (or a turn into it);
//   * `attach` false: its own ends are not joined to anything (main roads, a home's lanes - others
//     join THEM).
// `minor`: who drives it gives way where it meets or crosses another lane (a slip road, a turn across a
// road, an aisle into the car park's way out); the conflicts are found from the lanes' geometry.
struct CommuteLane {
    std::string            name;          // (logs: the route's lanes by name)
    std::vector<glm::vec3> pts;
    float                  v_max = 14.0f;  // m/s
    bool                   minor = false;
    bool                   attach = true;
    // WHO GOES FIRST AMONG LANES THAT GIVE WAY (2026-12-12): where two `minor` lanes cross, the one with the higher
    // rank gives way and the other does not (a turn out of a side road waits for a turn off the main road into it);
    // equal ranks: each gives way to the other, as before - never give two turns of one mouth the same rank.
    int                    rank = 0;
    // SEVERAL LANES FOR ONE WAY (2026-12-27, the hotel's gates): lanes of one `bank` (> 0) lead to the same place side by side;
    // each trip is planned through one of them, the next trip through the next (commute.cpp plan).
    int                    bank = 0;
};
// Does a lane (minor, rank) give way where it meets or crosses another (o_minor, o_rank)? Of two lanes never both
// unless they are minor and of one rank.
inline bool commute_gives_way(bool minor, int rank, bool o_minor, int o_rank) { return minor && !(o_minor && o_rank > rank); }
struct CommuteSetup {
    std::vector<CommuteLane> lanes;
    // A HOME: where its commuters' cars come from and go back to. They leave by the start of `out_lane`
    // and come back to the end of `in_lane` (the garage, not modelled: there a car that is home leaves
    // the world as soon as nobody is near to see it go; meanwhile it stands, and those behind it queue).
    // A retired home retains its index for saved journeys and seeded
    // assignments. Its replacement is another home with a garage.
    // `every` (> 0): a home made after the others. It has no share of the draw - that would give every driver of an older save
    // another home - but every nth of the tower's drivers, once all are given theirs, lives here instead.
    struct Home { std::string name; int out_lane = -1, in_lane = -1; float share = 1.0f; int redirect = -1; int every = 0; };
    std::vector<Home> homes;
    // THE CAR PARK at the tower: its bays (the middle of the bay, the way a car stands in it nose
    // first, the aisle lane it is reached from), the walk from the car park to the lobby (a line of
    // points: a driver walks from his bay to the aisle, along the aisle to this line, along it to its
    // end) and where people go in (the last point: they are inside there).
    // A HOME'S OWN CAR PARK (2026-12-07, the airfield's staff car park): a bay with `home` >= 0 belongs to that
    // home, not to the tower. A commuter of a home that has such bays drives home INTO one of them, gets out and
    // walks to his door (`walk` >= 0: the line walks[walk], ending inside the door; -1: `walk` above) and is home;
    // his car stands there until nobody sees it, then it is gone. He leaves home the same way round: out of the
    // door to a car standing in a free bay (put there unseen) - or, when none can be, from the garage as before.
    // `work` is the place's number in `sites`: 0 the tower, 1 the shopping centre, 2 the power station, 3 Northbank, then the
    // packages that bring their own traffic (engine/place_traffic.h). A commuter
    // is given one of them for good (work_share: how many of every hundred go to each; a place without bays gets nobody)
    // and parks only in its bays. `aisle_out`: the lane he backs out onto and leaves by when it is not the aisle he came in
    // by (a dead-end aisle with a lane each way). `via_aisle`: with a walk of his own he still goes from his door to the
    // aisle and along it to that walk (the tower's way), not straight to its nearest point (a footpath behind the rows).
    struct Bay { glm::vec3 p{0.0f}; float yaw = 0.0f; int aisle = -1; int home = -1; int walk = -1; int aisle_out = -1; int work = 0; bool via_aisle = false; };
    std::vector<outings::Site> sites = outings::first_sites();
    std::vector<float>     work_share;
    bool residential_tower=false;
    std::vector<Bay>       bays;
    std::vector<glm::vec4> standing;      // x, y, z, yaw: bays among them where others' cars stand (a turn keeps clear of these too)
    // How many bays earlier versions had: their saves are still good. The bays after those are free then, and a car that stood in one
    // of a table of another length (a place came or went) is at home.
    std::vector<int>       layouts;
    std::vector<glm::vec3> walk;
    std::vector<std::vector<glm::vec3>> walks;
    // Fixed destinations for the last drivers. Appending staff keeps older
    // drivers, their parking reservations and the first lanes in save order.
    std::vector<int> staff;
};

namespace station { struct Setup; }      // (npc/station_fleet.h: the police station's plan and how many cars live there)

// THE BEACH GUESTS' CARS (World::set_beach_cars; npc/beach_cars.h has the geometry, npc_beach.cpp the driving).
struct BeachCarSetup {
    std::vector<glm::vec3> way_in, way_out;      // highway -> the car park's mouth; the mouth -> highway
    std::vector<glm::vec3> walk;                 // who comes on foot: from the quarter's gate up the road's edge to where they appear and go (out of sight of the quarter)
    glm::vec3 mouth{0.0f}; glm::vec2 into{0.0f, -1.0f}; float length = 0.0f;      // the car park's aisle (beachcars::Park)
    std::vector<glm::vec4> bays;                 // x, y, z, yaw: the bays the guests' cars may stand in
};

struct CoverPoint;      // npc/nav_query.h

struct Aid;            // (npc/handholds.h)

class World {
public:
    World();
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // The site file, placed at `origin`. False (and no site) when it cannot be read.
    bool load_site(const std::string& nav_file, glm::vec3 origin);
    // The same from text (tests).
    bool load_site_text(const std::string& text, glm::vec3 origin);
    // ANOTHER SITE beside the first (after load_site, before populate): its nodes, seats and
    // spots - the pavilion by the launch pad, the pad itself. It has people of its own
    // (npc.cpp "THE ADDED SITES"), who are only there while a player is near it (set_eyes):
    // nobody near, they are hidden and cost nothing. A link in its file may name a node of a
    // site read before it. No cars. False (and nothing added) when it cannot be read.
    bool add_site(const std::string& nav_file, glm::vec3 origin);
    // A LINE THAT RUNS BY THE CLOCK (npc/train_ride.h): where its trains are at any moment, and the moment the next views() are for - to be said each frame
    // before update().
    void set_train(trainride::Line l);
    void train_clock(double t);
    bool add_site_text(const std::string& text, glm::vec3 origin, float turn = 0.0f);      // (turn: the whole site turned by so much, + from north to east as every yaw here)
    // A PLACE FROM OUTSIDE (npc_village.cpp). shift: the ground under this world gets other coordinates, `d` further (a chart far
    // from home anchored anew) - everything in it that is a place moves along, and it goes on step for step. False, and nothing is
    // moved: a world with home's machinery in it (commuters, buses, the road network) or one that follows another machine.
    bool shift(glm::vec3 d);
    void set_hikers(bool on);                 // (before populate) false: nobody roams the land round it (default true, with set_ground)
    // Where the players are, on foot or not (the authority's, given every frame): what decides
    // whether an added site's people are there.
    void set_eyes(const std::vector<glm::vec3>& at);
    PadClearance& launch_pad();
    bool launch_clear() const;
    // Where each of them looks (x, z, unit; zero = not known): the commuters' garages let a car come and go behind
    // a player's back (npc/commute.cpp seen). After set_eyes, the same count.
    void set_eye_dirs(const std::vector<glm::vec2>& fwd);
    // The players on foot as those near see them: a gun in the hands, aimed at whom, always behind whom (npc/unease.h).
    void set_presence(const std::vector<Presence>& players);
    // THE BRAIN (npc/brain.h): the one scheduler of every agent's level of simulation - this world's people and cars,
    // its sites, the commuters. It decides from where the players are and look (set_eyes, set_eye_dirs; none given:
    // everybody in full detail, every step - the tests' world). brain().set_on(false): the same with players.
    class Brain& brain();
    // The level of simulation of the agent with that view number now: 0 full, 1 medium, 2 far (npc::Lod).
    int level(int id) const;
    void set_road(Road road);
    // THE ROADS BETWEEN PLACES (npc/through.h, npc_through.cpp): how many cars there are for them (before populate; they are the last of
    // its agents and nowhere until a road is given), the road there is round the players now (none: null), and, when the player goes
    // over from another world to this one, that one's cars on the road as they are.
    void set_through_cars(int n);
    void set_through(std::shared_ptr<const struct ThroughRoad> road);
    void take_through(World& from);
    int  through_count() const;                    // how many of them are about now
    // WHAT THIS WORLD WAS PUT TOGETHER FROM: every nav file with its origin in the order given (the first:
    // load_site) and the soldiers' run - for the level's file the headless server reads (server/level.h).
    struct Source { std::vector<std::pair<std::string, glm::vec3>> sites; std::vector<glm::vec3> run; };
    const Source& source() const { return source_; }
    const Road& road() const;                      // (as set_road gave it)
    // Makes the people and the cars. Call after the site and the road are set.
    // The way the soldiers run, there and back (before populate; empty: none).
    void set_run_path(std::vector<glm::vec3> pts);
    // THE OPEN LAND (before populate; without it there are no hikers): the ground's height at
    // (x, z), and whether somebody on foot can be there - not water, a cliff, a road or a roof.
    // Hikers (npc.cpp step_hiker) walk the country round the players by these two alone.
    void set_ground(std::function<float(float, float)> height, std::function<bool(float, float)> walkable);
    // THE WALKING TRAILS (before populate; engine/trails.h `lines`): with these the hikers keep to them and nobody crosses the wild.
    void set_trails(std::vector<std::vector<glm::vec2>> lines);
    // THE HIKERS' CAMPS (before populate; engine/camps.h): a fire's place and the seats round it (x, z, yaw; `top` over the ground). The last
    // four hikers are campers: they sit at whichever camp is nearest to a player, and nowhere when none is near.
    struct Camp { glm::vec2 fire; std::vector<glm::vec3> seats; };
    void set_camps(std::vector<Camp> camps, float top);
    // THE SHUTTLE BUS (before populate, after set_road and set_ground; npc.cpp "THE BUS"): `stops`
    // are places near the road where it halts (it drives the course one way, round and round),
    // `dests` where the people who get out at each go to do their work before they come back
    // for the next bus; `buses` of them, spread round the course.
    // `bays`: per place, how far its kerb stands back from where it would at the lane's edge - a bus bay that deep
    // (0 or missing: none): the bus pulls into it, stands out of the lane, and lets the lane's traffic by before it leaves.
    void set_bus(std::vector<glm::vec3> stops, std::vector<glm::vec3> dests, int buses, std::vector<float> bays = {});
    // THE WAY BETWEEN A PLACE'S STOPS AND WHERE ITS RIDERS GO (2026-12-10, the shopping centre's stop: 235 m of pavement and
    // two zebras from its doors): lines of points, each from beside one of the place's two stops to the destination. A
    // rider who got out walks the line that begins nearest his stop, and back along the one that ends nearest the stop he
    // leaves from. `inside`: at its end he is indoors (not in the world) for his stay. Without it: straight there, as before.
    void set_bus_routes(int place, std::vector<std::vector<glm::vec3>> routes, bool inside);
    void set_bus_shops(int place);      // the place where who wants to shop gets out (npc/outings.h)
    // A STATION INSTEAD OF A PLACE'S TWO STOPS (2026-12-27, before populate; npc_bus_station.cpp): bays in a yard of its own. For each of
    // the two ways round and each bay a line in - from the course's lane to the bay, its last point the bus's middle as it stands - and
    // a line out, back into the lane; the bay a bus would rather have first. `home`: a bay on the platform this way's riders wait on.
    struct BusStation {
        struct Cross { float hold = 0.0f, over = 0.0f; };      // metres along a line: where its middle waits before a lane it has to cross, and where it is over it
        struct Line { std::vector<glm::vec3> in, out; std::vector<Cross> cross_in, cross_out; bool home = true; };      // (crosses: in order along the line)
        std::vector<Line> line;
        float kerb = 2.0f;              // m from the bus's middle to the platform's edge as the riders count it, on its right
        float top = 0.0f;               // the platform's level
    };
    void set_bus_station(int place, BusStation s);
    // THE NEXT BUSES of a place with a station, for its boards (levels/city/code/bus_boards.cpp): which way each goes on, in how many seconds it leaves
    // (its way round so far off at the line's own pace, and its stay), whether it stands there, and - once it has one - its bay.
    // A replica knows none of it. `bus_every`: seconds between two of one way.
    struct BusDue { glm::vec2 way{0.0f}; float s = 0.0f; bool here = false, placed = false; glm::vec3 bay{0.0f}; };
    std::vector<BusDue> bus_due(int place) const;
    float bus_every() const;
    // ISLANDS IN THE COURSE'S MIDDLE (2026-12-10; before populate): a refuge at `at` reaching `reach` metres along the road
    // either way. Beside one both lanes run kIslandPush further out (eased in over kIslandEase m) and nobody drives over the
    // middle there: a bus 2.5 m wide passed the shopping centre's 1.2 m refuge with 5 cm to spare.
    void set_islands(std::vector<glm::vec3> at, std::vector<float> reach);
    // A stop as it was laid out (after populate): the middle of its kerb edge on the verge and
    // the yaw of the road's direction there. False: no such stop.
    bool bus_stop(int i, glm::vec3& kerb, float& yaw, bool* station = nullptr) const;      // (station: it stands in a yard of its own - set_bus_station)
    // Surface shared by commuters and the animator's individual foot probes.
    float bus_floor(glm::vec2 point, float ground) const;
    // The step and the floor of a bus that stands with its doors open, for a foot at height footY; `under` anywhere else.
    float bus_step(glm::vec2 point, float footY, float under) const;
    // What somebody at `pos` who looks `yaw` can hold on to in a bus that stands with its doors open, and the places for the feet
    // in its doorway (npc/handholds.h). False: no such bus there.
    bool bus_aid(glm::vec3 pos, float yaw, Aid& out) const;
    // VIBE_LOG_BUS: one line a bus - where, how fast, the stop it stands at and for how long yet,
    // what is in front of it, who it waits for.
    std::string bus_census() const;

    // THE COMMUTERS (before populate, after set_road; npc/commute.h): their roads, their homes and
    // the tower's car park, and how many (0: none; at most kMaxCommuters). False (and none) when the
    // roads do not make a network that reaches the car park from every home and back.
    bool set_commute(const CommuteSetup& setup, int commuters);
    // A resident count of zero uses the home map housing inventory. Explicit counts support simulations.
    bool save_now();
    void driven_car(uint32_t car);
    void road_incident(int victim, float closing, bool fatal, uint32_t driver, uint32_t car);
    void configure_town(std::string path, town::Parallel parallel={}, int residents=10000);
    void set_cold(float cold);
    // Whether a roof is over a place: in the rain (set_fair_weather) whoever walks in the open walks faster.
    void set_roofs(std::function<bool(glm::vec3)> over);
    // A horn sounded at `pos` by a car that looks along `yaw` (npc/horn.h): who walks right in front of it makes haste.
    void horn(glm::vec3 pos, float yaw);
    void set_street_conditions(float puddles,const std::vector<glm::vec3>& works);
    void local_player(glm::vec3 feet,bool seated,bool driving);
    // Local driver only. A null seat ends the ride.
    int companion_slot(bool riding) const;
    void companion_ride(const glm::mat4* seat,std::vector<View>& shown);
    town::Contact contact(int slot,int resident) const;
    bool interact(int slot,int resident,town::Interaction action);
    town::Stats town_stats() const;
    const town::Windows& windows() const;
    void sample_frame(float dt);
    void set_time_of_day(float hours);
    void set_regional(const Regional& service, bool there = true);      // (there: its coordinates are this world's)
    void ride_along(const Regional& service, std::vector<View>& shown) const;      // who sits in its cabin is where it is this frame, not at the last step, and leans as it leans
    // THE BEACH (engine/beach.h): how fine the day is, 1 = fine .. 0 = rain or a storm - on a bad day few come.
    void set_fair_weather(float fair);
    // ... and the cars some of its guests come in (npc/beach_cars.h; before populate): the way in from the highway to the
    // car park's mouth and the way out again (points along the lane's middle, as driven), the car park, the bays they may
    // use. Without it everybody comes on foot.
    void set_beach_cars(const BeachCarSetup& setup);
    // ... and its census, for a log: who is on the sand or the deck now, who is on the way home, who is at home.
    struct BeachCount { int here = 0, leaving = 0, away = 0, sitting = 0, together = 0, playing = 0; int cars = 0, cars_driving = 0; };
    BeachCount beach_count() const;
    // Logs of the commuters (VIBE_LOG_COMMUTE): what has happened since the last call (routes planned,
    // cars stuck), and a census - how many are where, how many wait, the step's cost.
    std::string commute_log();
    std::string commute_census() const;
    struct CommuteCount { int total = 0, home = 0, driving = 0, parked = 0, walking = 0, inside = 0, waiting = 0, stuck = 0, close = 0, off_road = 0, wrong_way = 0, trips = 0; };
    CommuteCount commute_count() const;
    // A route through the named lane as the commuters would drive it, from 300 m before it to 300 m
    // after it (or "tower": from the first home to the car park; "home": back): points with the speed
    // the planner allows in w. Tests drive it (VIBE_TEST_DRIVE). False: no such lane or no way.
    bool commute_route(const std::string& through, std::vector<glm::vec4>& pts) const;
    // `traffic`: how many cars drive the road (tests make their own with add_car).
    void populate(uint32_t seed, int traffic = 26);
    std::string moving() const;
    // Freeze traffic now. The returned encoder can run after the world is gone.
    std::function<std::string()> capture_moving() const;
    bool restore_moving(const std::string& data, double game_minutes=0, double seconds=0);
    // One more car on the road (tests and scenarios; the authority's, after populate): `s` metres
    // along it, `dir` +1 / -1, wanting to drive `cruise` m/s. `style`: kCarPolice and kCarSiren.
    // Its number, or -1.
    int  add_car(float s, int dir, float cruise, uint8_t style = 0);
    // SHOT (the authority's): that person is dead - gone from the world (the renderer has the
    // body), and after a while somebody new walks on to the site. Somebody on foot, on a seat or
    // IN A CAR; and `id` may be a car that drives with nobody of this world at its wheel (the
    // traffic the other way): then it is that car's driver. A car whose driver is shot rolls to
    // a stop on its lane (pose Park from that moment: no driver is shown), whoever else is in it
    // gets out, and two minutes later it is cleared away (the traffic gets another). False:
    // nobody there to shoot.
    bool kill(int id);
    // TAKEN (the authority's): a car that stands or barely rolls (kTakeSpeed) is the player's now
    // - it leaves this world; later another joins the traffic. Whoever sits in it is put out
    // beside it, its people who are out on foot stay behind: at the site they go about as the
    // locals do, out on the road they stand there a while and are gone. False: not a car that
    // can be taken now (it drives, or it is gone).
    bool take_car(int id);
    bool can_take_car(int id) const;
    // TALKING (the authority's; 2026-12-07, vk_engine/people/talk.cpp): that person stops where it is, stands and
    // turns to `face` (a player's head) and does nothing else until let go (on = false) - then its day goes on from
    // where it stopped. False: not a person of this world.
    bool hold(int id, bool on, glm::vec3 face = glm::vec3(0.0f), float lasts = 0.0f);      // lasts > 0: let go by itself after so many seconds unless asked again (a client's talk: Event::NpcHold)
    // ROOM FOR A TALK AT THE BAR (the authority's; 2026-12-10, the owner: a seated guest sat right beside the player
    // and overlapped his arm in the reverse shot): the stools within `r` of `at` are KEPT - whoever sits on one gets
    // up now and finds another seat, whoever is on his way to one thinks again, nobody takes one - until another
    // call moves the place or ends it (r = 0). The game calls it every frame while a talk runs, and while the player
    // stands still within reach of somebody he can talk to.
    int  keep_stools(glm::vec3 at, float r, int except = -1);      // (except: the one he talks to - a guest on a stool stays on it; returns how many were asked to leave a stool by this call)
    // THE PLAYERS' SEATS (2026-12-10; vk_engine/player/seat.cpp, game/seat_choice.h): every seat of the sites read, as this
    // world's people use them - a player sits on the same ones (no second list). `p`: the seat's top, `yaw` the way the seated
    // face (a View's, seated). `taken`: an agent of this world sits on it or is on his way to it (the authority's knowledge - a
    // replica's are all free: it asks its views); `player`: a player holds it (set_player_seats). A kept stool is free for a player.
    struct SeatInfo { std::string kind; glm::vec3 p{0.0f}; float yaw = 0.0f; bool taken = false, player = false; };
    void seat_list(std::vector<SeatInfo>& out) const;
    // The seats the players sit on or are on their way to (indices of seat_list; the authority's, every frame): whoever of this
    // world sits on one gets up now and finds another seat, whoever is on his way to one thinks again, nobody takes one (the
    // keep_stools rule); a seat no longer listed is free again. Returns how many were asked to leave a seat by this call.
    int  set_player_seats(const std::vector<int>& held);
    // IN A FIGHT (the authority's; 2026-12-10, npc/combat_ai.h, vk_engine/people/wanted_world.cpp): that person is the fight's -
    // he goes straight to `to` at `speed` m/s (0: stands; over the open land, round nothing solid: what stops him stops him),
    // crouched (Mood::Hide) or not, turned to `face` while he stands. on = false lets him go: he walks back to where the
    // fight took him from and his day goes on (a police officer: at once - his car's call has him). False: not a person
    // on foot of this world.
    // Reserve a pedestrian's current task while physics owns the body.
    bool fall(int id, unsigned look);
    bool get_up(int id, unsigned look, glm::vec3 feet, float yaw, game::RecoveryCue cue);
    void leave_fallen(int id, unsigned look);
    bool avoid_car(int id, const game::TrafficStep& move);
    void injury_pace(int id, float metres_per_second);  // zero releases the limit
    // (stance: combat::Stance, how he holds himself - it travels in View::mood; through: `to` is a point on his way, he does not slow down for it)
    bool fight(int id, bool on, glm::vec3 to = glm::vec3(0.0f), float speed = 0.0f, bool crouch = false, glm::vec3 face = glm::vec3(0.0f), uint8_t stance = 0, bool through = false);
    // The authority supplies the same feet to traffic and pedestrians. Motion
    // entries follow feet in order. Position-only callers describe stationary players.
    struct WalkerMotion { uint32_t id; glm::vec2 velocity; };
    void set_walkers(const std::vector<glm::vec3>& feet, const std::vector<WalkerMotion>& motion = {});
    // The players' cars near the road (the authority's, given every frame): see Obstacle.
    void set_obstacles(const std::vector<Obstacle>& obs);
    // A STORY SCENE'S CLEAR BOXES (2026-12-13; engine/scene_clear.h): while the list is not empty, the people (`people`)
    // and the cars (`cars`) of this world that are in one of the boxes are HIDDEN in views() - what is drawn, heard and
    // met. Nothing is taken out of the world: they go on living, their numbers and their ids on the network stay, and
    // with an empty list they are there again where they are by then. The scene's machine only (scenes are solo):
    // state(), serialize() and the steps know nothing of it.
    struct SceneClear { glm::vec3 lo{0.0f}, hi{0.0f}; bool cars = true, people = true; };
    void set_scene_clear(const std::vector<SceneClear>& boxes);
    void clear_scene_clear() { set_scene_clear({}); }
    // THE SHARED SPACE (npc/vehicle_space.h; null - the default, and the tests' - none): this world's cars and the
    // commuters' are registered in it every step, are never moved into anything in it (the guard: whatever the
    // rules of the road say, nothing passes through another vehicle, a player's car or a player on foot), make
    // way for any siren in it, and are put somewhere only where it is free.
    void set_space(class VehicleSpace* space);
    // NAVMESH PATHS (2026-12-10; src/nav, docs/ARCHITECTURE.md "Navigation"). The people of the site read from `nav_file` (an
    // add_site / load_site file, as given) walk where they go - to a seat, a spot, a node - by a path of the navmesh: asked of
    // `nav` when they set out (answered a step or more later: they stand meanwhile), followed corner by corner with their own
    // steering. No answer within a second, or no way (`nav` says none: no mesh there): the site's graph, as before.
    // nav null (the default, the tests' world): nobody does. False: no such site file.
    void set_nav(class NavQuery* nav);
    // The top of a solid thing under somebody's feet at `feet` (a slab, a deck, a step: within a step up and down of it),
    // or npc::kNoSolid (npc/foot_height.h): a walker on a navmesh path stands on it or on the ground (set_ground),
    // whichever is under him on his level - path_height. Unset: the ground only.
    void set_floor(std::function<float(glm::vec3 feet)> solid_top);
    // Places to hide within r of a person (npc/nav_query.h CoverPoint): who runs from a shot may get behind one.
    void set_cover_spots(std::function<void(glm::vec3, float, std::vector<CoverPoint>&)> spots);
    // What moves somebody on foot now, in words (logs: VIBE_LOG_NPC_FLOAT=walk): his task, the kind of way, his own height.
    std::string walk_state(int id) const;
    bool nav_site(const std::string& nav_file, bool on = true);
    // How many walks went by the navmesh, by the graph after the navmesh gave no way, by the graph after no answer (logs).
    // crowd: how many walk in the crowd now (crowd avoidance: the nearest 64 to a player), crowd_us: what their avoidance cost
    // a step of the world since the last call (the game thread's microseconds), crowd_calls: velocities picked since then.
    // walk_plans / walk_us: ways planned as curves since the last call, and what planning, following and WalkAhead cost a step
    // of the world (microseconds; npc/walk_path.h)
    struct NavCount { int paths = 0, no_way = 0, late = 0, walking = 0, crowd = 0, crowd_calls = 0; float crowd_us = 0.0f; int walk_plans = 0; float walk_us = 0.0f; };
    NavCount nav_count();
    // WALK AHEAD (npc/walk_ahead.h - how to read it): where walker `id` (View::id) will be over the next 1.4 s along his planned
    // way, and where it stops. Any thread, no lock. False: a replica (a client), no such walker, or none written yet; n == 0:
    // no plan now. `lag`: seconds the views() of this frame are behind the samples' t = 0.
    bool walk_ahead(uint16_t id, WalkAhead& out, WalkStop* stop = nullptr, float* lag = nullptr) const;
    // STRUCK (the authority's): something hit that car - its velocity changes by `dv` (world,
    // m/s) and it turns by `spin` (rad/s). What goes along the car changes its speed, the rest
    // slides it sideways and dies away; after a hard knock its driver stands a few seconds
    // before he drives on. A parked car is shoved and stays where it comes to rest.
    // `crash` (crashes round 4): a crash handed over in pieces, frame by frame (the cage pushes it over the crush) - each piece
    // is taken as a crash (its driver's speed goes into the slide) however small.
    bool push_car(int id, glm::vec3 dv, float spin, bool crash = false);
    // WRECKS ON THE ROADS (2026-12-05, the authority's; npc/works.h recovery trucks): the cars that stand for good -
    // a commuter's wreck, a car of the traffic whose driver is gone - by their view number; tow_wreck takes one out of
    // its system at once (the recovery truck on whose winch it is shows it from then on). A driverless car of the
    // traffic is no longer cleared away after two minutes in sight: it waits for the truck (unseen it goes as before).
    struct Wreck { int view = -1; glm::vec3 pos{0.0f}; float yaw = 0.0f, hl = 2.35f, hw = 1.0f; uint8_t look = 0; };
    void wrecks(std::vector<Wreck>& out) const;
    bool tow_wreck(int view);
    // (2026-12-10) the wrecks that were taken off the road UNSEEN since last asked (far from every player:
    // npc/tow_rule.h tow_may_clear), by their view numbers - the game stands them in the tow yard.
    void wrecks_cleared(std::vector<int>& out);
    // The commuters' lanes (the tower's side road and car park, the station's ways ...): each one's points in the
    // order it is driven - the recovery trucks add those off the highway's lines to their road graph. Empty: none yet.
    void commute_lanes(std::vector<std::vector<glm::vec3>>& out) const;
    // THE POLICE ON A CALL (2026-12-03; the authority's; the security centre orders it: npc/security.h). The police
    // cars of the traffic: where each is, what it does (0 patrol, 1 on its way to a call, 2 at the scene, 3 leaving
    // it) and whether it can be sent now. police_send: that car drives to `pos` with its siren - round in the road
    // if the place is behind it - stops `stand_off` metres short of it on the edge of the road with its lights on,
    // its officer gets out and holds the scene for `hold_s`, then they drive on. False: not a police car that can
    // go, or the place is nowhere near its road. police_release: the call is over now (on its way: it patrols
    // again; at the scene: the officer gets back in).
    // dead: its driver or its officer was shot (or the car is gone) - it answers no call until somebody new has it.
    // post: which post is its own (-1: a car of the beat); posted: it stands there (state 0: it can be sent).
    struct PoliceUnit { int id = -1; glm::vec3 pos{0.0f}; uint8_t state = 0; bool able = false, dead = false; Response type = Response::Patrol; int post = -1; bool posted = false; };
    void police_units(std::vector<PoliceUnit>& out, bool include_military = false) const;
    bool equip_police(int id, Response type, const glm::vec3* report=nullptr, bool staged=false);      // (staged: a test's - in view too)
    // THE POLICE OFF THE COURSE (2026-12-03): every road as one network (npc/road_graph.h - the lines the ambulances
    // and the lorries plan on; the closed one is the course). With it police_send takes a place on ANY road: the car
    // leaves the course where its way does, drives there by the roads, stops at the road point nearest the place (its
    // officer walks the rest when it is near and the way is clear), and drives back afterwards. Without it: the
    // course only, as before.
    void set_road_lines(const std::vector<RoadGraph::LineIn>& lines);
    bool police_send(int id, glm::vec3 pos, float hold_s, float stand_off, float radius = 0.0f);      // (radius: how big the thing is - its officer stops clear of it: npc/officer_scene.h)
    void police_release(int id);
    bool course_sees(int id) const;         // is car `id` among what the course's drivers look at (also one on a planned way of its own: npc_traffic.cpp build_things)
    // THE HUNT (2026-12-10, game/wanted.h): a police car whose officer is out at a scene (state 2) is given where its
    // target is now - the officer runs after it and stands a few metres off it, facing it, as long as he is given
    // new places (the scene is held meanwhile). police_release ends it. False: not a unit at a scene.
    bool police_chase(int id, glm::vec3 pos, float near = 7.0f, bool walk = false);      // (near: where the officer stops - 2 m to arrest him; walk: the last metres at a walk, his pistol on him - npc/officer_duty.h WARN)
    // AN OFFICER'S PISTOL (2026-12-13, npc/officer_duty.h): out - Item::Pistol in his hands, what every machine draws and
    // aims - or back in its holster (his hands free). Only a police car's officer who is out of his car, with nothing else
    // in his hands. False: nobody like that.
    bool officer_gun(int id, bool out);
    // The police car a person is the officer of (its number), or -1.
    int officer_car(int id) const;      // (... either of the two of a post's crew)
    // A UNIT HELD UP ON ITS WAY (in traffic, near the player): it stops where it is and is at its scene - its officer gets
    // out (police_chase then sends him on foot). False: not a unit on its way.
    bool police_stop(int id);
    // ONE MORE POLICE CAR (the hunt's reinforcement): on the course `back` metres behind the road point nearest `near`
    // (driving toward it), with an officer in it; a patrol car of the traffic from then on. Its number, or -1 (no road
    // near, or no spot out of sight). IN A FULL WORLD (the usual case) no car is made: the farthest police car that
    // cruises unseen, idle or on its way along the course, is moved to that spot instead (uncalled: send it again).
    int  add_police(glm::vec3 near, float back, bool staged = false);      // (staged: a test's or a film's - in view too, as near as `back` says)
    // THE POLICE STATION (2026-12-13; npc/station_fleet.h, npc_station.cpp; before populate, after set_road): the police cars'
    // home. `cars` more police cars are made standing in its bays; every police car of the traffic drives there when its
    // patrol is over (its bay asked for first: one car a bay), stands a while, backs out and drives back to its beat - by
    // the roads (set_road_lines) to `plan.road_end`, on the plot along the plan's ways. A car in its bay answers a call
    // from there (police_send). None of it without the road network.
    void set_police_station(const station::Setup& setup);
    // THE POSTS (2027-01-01; npc/posts.h, npc_posts.cpp): before populate. Each is a police car or a soldiers' car with a crew of two that
    // stands by its road until it is sent (police_send: they get in and drive off; to a place close by they go on foot), and comes back. A place
    // from outside brings its own with its people (`post` lines of its nav). posts(): all there are.
    void set_posts(std::vector<Post> posts);
    const std::vector<Post>& posts() const;
    // How far each of these units has to drive to `to`, by the roads (m; 1e9: it cannot get there). False: not known yet, ask again next step -
    // the roads are searched once for a place, whatever the number of units, a little at a time.
    bool police_metres(glm::vec3 to, const std::vector<PoliceUnit>& units, std::vector<float>& out);
    // What each police car has to do with the station: 0 nothing (on its beat), 1 on its way home, 2 on the plot driving
    // to its bay, 3 in its bay, 4 backing out of it, 5 driving out to the road. `bay`: the one it has (-1: none).
    struct StationCar { int id = -1; uint8_t depot = 0; int bay = -1; glm::vec3 pos{0.0f}; float yaw = 0.0f; };
    void station_cars(std::vector<StationCar>& out) const;
    // Tests and hooks: that car's shift is over now (a patrol car drives home, one in its bay leaves). False: not a police car.
    bool station_shift(int id);
    // What stands off the road within r of a place (a tree, a rock, a wall): a car that goes round a hole in the
    // road over the verge and the grass (npc/hazard.h) keeps out of it. Unset: only the ground's level is looked at.
    void set_solid(std::function<bool(glm::vec3 p, float r)> solid);
    // A rail, a low wall or a fence before somebody who stands at `feet` and goes `way` (unit) at `v` m/s: the plan over it (game/vault.h
    // find_climb), or false (npc_hop.cpp). Unset: nobody goes over anything.
    void set_barrier(std::function<bool(glm::vec3 feet, glm::vec2 way, float v, game::VaultPlan& plan)> barrier);
    // THE MANOEUVRE PLANNER (npc/manoeuvre.h): the one every vehicle system of the world asks for a way round what
    // stands, a turn in the road, a way back onto its route; stepped with this world (so many nodes a step). Other
    // systems (the ambulances, the lorries) are given it by the host. set_land: what the planner needs to know of
    // the land off the roads - what stands there, the ground's height, the water (the game: security_world.cpp).
    class Manoeuvre& planner();
    void set_land(const struct PlanLand& land);
    // The traffic centre that is told of closed roads (Commute::set_centre), and how many are closed now.
    void set_traffic_centre(class TrafficCentre* centre);
    // THE CROSSINGS (npc/crossing.h; null: none): whoever walks asks them before he steps off a kerb on to a zebra, and
    // crosses briskly once he is let (the people of the sites, the bus's riders, the commuters' drivers).
    void set_crossings(class Crossings* crossings);
    int  roads_closed() const;
    // Tests: every police car's siren on (and it stays on), or off.
    void set_sirens(bool on);

    // THE CROWD (npc/crowd.h; npc.cpp "THE CROWD"). The authority's; a replica ignores them.
    // A shot, a blast, a crash: everybody near hears it (and sees it) and is frightened by it - taken in
    // at the next step. (kill() makes a Fall of its own where the person stood.)
    void threat(const Threat& t);
    // What is between a threat and somebody's ear: the dB it takes (the game: the sound environment's
    // probe, engine/sound_occlusion.h). Without it every line is clear.
    void set_hearing(std::function<float(glm::vec3 from, glm::vec3 ear)> loss_db);
    void set_cover(std::function<bool(glm::vec3 threat,glm::vec3 head)> obscured);
    // The bodies lying in the world now (the game's ragdolls; the same id for the same body): a new one
    // is somebody fallen - after a while the curious gather round it; one no longer there is taken away
    // - they go back to their day.
    // `wreck`: a car that stands where it crashed (npc/crash_sites.h) - looked at as well, by fewer, sooner, from the side of
    // the road and not for as long (crowd.h "A WRECK"); nobody is frightened by it.
    struct Body { uint32_t id = 0; glm::vec3 pos{0.0f}; bool wreck = false; };
    void set_bodies(const std::vector<Body>& bodies);
    // Where paramedics are (and their stretchers): those round a body make room for them.
    void set_make_room(const std::vector<glm::vec3>& pts);
    struct CrowdCount { int calm = 0, alert = 0, fleeing = 0, hiding = 0, gathering = 0, bodies = 0, threats = 0, cars_spooked = 0, commuters_running = 0; };
    CrowdCount crowd_count() const;
    // The crowd's events since the last call (threats heard, moods changed, gatherings): a line each.
    std::string crowd_log();

    // Authority: steps the world in fixed steps for the time passed. Replica: moves its clock.
    void update(float frame_dt);
    void views(std::vector<View>& out) const;
    // The AGENT'S OWN place at its last step (the simulation's, moved in steps) - for logs and tests. What is shown
    // (views) is that car carried on evenly to the present moment (npc/car_show.h, 2026-12-13): the picture, the body the
    // player's car meets and the outline of a blow all use views() - until then they used this, and the body jumped ten
    // times a second. False: none (a replica has no "now").
    bool view_now(int id, View& out) const;
    // What is shown of the cars (npc/car_show.h), since the world was populated: begun anew where the car is (it appeared, or
    // was put somewhere else), held for a step / put at the car's own place because the shown outline met another vehicle's.
    struct ShowCount { int begun = 0, held = 0, put = 0; };
    ShowCount show_count() const;
    // The state after the last step, not blended (tests).
    const std::vector<View>& state() const;

    // The whole state, for the other machines (authority) / taking it in (replica: from then on
    // this world only follows).
    void serialize(std::vector<uint8_t>& out) const;
    bool apply(const uint8_t* data, size_t size);
    // A replica shown as told (protocol 26: src/server - the client's Replica has already put every view where it
    // is at this moment; nothing is blended here). From then on a replica, as after apply().
    void show(const std::vector<View>& now);
    bool replica() const;
    std::vector<uint8_t> save_handoff() const;
    bool resume_authority(const std::vector<uint8_t>& checkpoint = {});

    int    agent_count() const;
    int    step_count() const;
    // For tests and logs: how many people sit, walk; how many cars stand at the site.
    struct Census {
        int people = 0, sitting = 0, walking = 0, hidden = 0, cars = 0, cars_at_site = 0, cars_moving = 0;
        int asleep = 0;                  // people of added sites nobody is near (not counted as hidden)
        float longest_visit = 0.0f;      // seconds the car that has been at the site longest (not the parked ones) has been there
    };
    Census census() const;
    // The traffic: overtakes begun, how many of them were given up (somebody came), the kinds of
    // driver on the road now, sirens on, and the fastest car's speed.
    struct Traffic { int overtakes = 0, given_up = 0, overtaking = 0, slow = 0, speeders = 0, police = 0, sirens = 0; float fastest = 0.0f; };
    Traffic traffic() const;
    // True when no seat, spot, bay or stop is held by two agents and no number is not finite.
    bool   sane() const;
    // One line a car at the site (what it is doing): for logs and for finding what stands still.
    std::string describe_site() const;
    // The players' cars and bodies the traffic knows (where along the road, how far right of its
    // centre line) and every car within 300 m of one: what holds it up and for how long (A JAM). Logs.
    std::string describe_road() const;

private:
    struct Impl;
    Impl* d_;
    int clear_seat_(size_t i, int marker, int except);      // (keep_stools, set_player_seats: whoever is on seat i or on his way to it leaves it)
    Source source_;
};

}  // namespace vibe::npc
