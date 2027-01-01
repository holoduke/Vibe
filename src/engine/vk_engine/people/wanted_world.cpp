// WANTED IN THE GAME (2026-12-10, the owner: "shooting someone gives 3 stars; police hunt you; armed military personnel
// shoot you"). Three things, each a thin layer over a module without engine types:
//
//   THE STARS (game/wanted.h). Every player's level, kept by the machine that steps the NPC world (the host, or a game
//   alone): crimes come in through wanted_crime (a person shot: npc_hits.cpp; struck by the player's car: car_hits.cpp;
//   a client's, from its NpcHit event) and wanted_shot (a shot fired - combat.cpp, a client's Fire event: one star when
//   somebody is near enough to hear it, two when it goes at or near the police or a soldier or one of them sees it). Seen: a police car within kCarSees or an armed person who sees the player
//   (npc/armed.h in_view and a clear line). The level decays only unseen; death (wanted_died) or an arrest clears it.
//   A client is told its own level by Event::Wanted; the HUD draws it (ui_gamehud.cpp, under the cash).
//
//   THE HUNT. One police car a star (units_for) - the nearest of the traffic's police cars, taken from the security
//   centre while they hunt (security_world.cpp skips the units wanted_owns_unit names). A unit is sent to the player
//   by the roads with its siren (npc::World::police_send; again when the player has moved on); at its stopping place
//   its officer gets out and runs after the player (police_chase: to 7 m of him, facing him). Too far from its car
//   (the player drove off) it is called back and sent again. From three stars, when the traffic has fewer cars than
//   are wanted, more join it out of sight (npc::World::add_police, at most kMaxAdded; they patrol afterwards). The
//   traffic makes way for the sirens (npc/vehicle_space.h kVsSiren); every police car is in the shared space - no
//   ghosting.
//
//   THE ARMED PEOPLE'S FIRE (npc/armed.h). Every person armed_now says is armed (npc.h role_of, a police officer on foot): a soldier
//   (Dress::Soldier) fires at a player with game::wanted::kSoldierFireStars or more, anybody else armed (an officer)
//   from kOfficerFireStars. A soldier who fires is held where he stands, turned to the player (npc::World::hold) and
//   let go again a few seconds after he last saw him. A shot: a visible tracer from the body's gun (fire_projectile,
//   as a replayed shot - it hits nothing itself), the rifle's sound, the muzzle flash; its hit decided here by
//   armed::hit_chance - this machine's player is hurt at once (wanted_player_hit), another player by Event::Hit to
//   him. Every machine is told the shot (Event::NpcFire) and draws the same.
//   Its muzzle flash (muzzle_of, wanted_flashes: fx.cpp draws it at the drawn rifle's tip) and a warm tracer (combat.cpp
//   Projectile::rifle) on every machine.
//
//   THE FIGHT (npc/combat_ai.h, 2026-12-10). Each armed person's Brain decides where he goes and whether he may fire:
//   cover (picked from npc/nav_query.h cover_candidates - today people/nav_simple.h: collider rays and standing cars),
//   peeking and firing by turns, pinned down by the player's shots passing near him (wanted_shot), flanking, chasing to
//   where he last saw or heard him, searching. npc::World::fight moves him (the host's; replicated as any person's view;
//   crouched = Mood::Hide); let go he walks back to where it took him from. A player's shot within armed::kHearM tells him
//   where it came from.
//
// Hooks: VIBE_LOG_WANTED=1 (every 2 s: each wanted player's level, the units and what they do, the armed who fire),
// VIBE_TEST_WANTED=<frame>,<stars> (the local player's level set at that frame), VIBE_TEST_WANTED_GO=<frame>,<x>,<z>,<yaw>
// (the player put there at that frame), VIBE_WANTED_SHOTS=<frame>,<frame>,... (pictures P_w0.png .. at those frames, with
// --screenshot P.png; VIBE_WANTED_LOOK=1 turns the view to the nearest unit or armed person who fires first),
// VIBE_WANTED_GOD=1 (the NPCs' hits are logged, not taken), VIBE_NO_WANTED=1 (no stars, no hunt, no fire).
#include "engine/impact_audio.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/town_work.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/arrest.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/net/net_anim.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/audio.h"
#include "engine/jingle.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "game/wanted.h"
#include "game/air_support.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/traffic_law.h"
#include "engine/vk_engine/server_world.h"
#include "engine/restricted_areas.h"
#include "engine/vk_engine/state/airfield.h"
#include "npc/armed.h"
#include "npc/security.h"
#include "engine/solstice.h"
#include "npc/combat_ai.h"
#include "npc/officer_motion.h"
#include "engine/vk_engine/people/police_voice.h"
#include "npc/officer_duty.h"
#include "engine/vk_engine/people/nav_simple.h"
#include "npc/npc.h"
#include "engine/fn_part.h"
#include "engine/vk_engine/player/gun_fx_api.h"   // gunfire's look (2026-12-13)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe {

void hud_notice(const char* text, float seconds);      // (ui_gamehud.cpp)
long long& player_cash();                               // (race_game.cpp: the one wallet)

namespace wt = game::wanted;
namespace ar = npc::armed;
namespace law = traffic_law;

namespace {
constexpr float kCarSees = 60.0f;          // a police car sees a player this near (with a clear line)
constexpr float kResend = 30.0f;           // a unit on its way is sent again when the player has moved this far
constexpr float kRecall = 90.0f;           // an officer this far from his car is called back (the player drove off)
constexpr float kFootFrom = 300.0f, kSlowV = 3.0f, kSlowS = 8.0f;   // a unit on its way within kFootFrom of him, slower than kSlowV
                                                                    // for kSlowS (held in traffic): it stops there and its officer runs on
constexpr float kArmyNear = 3200.0f;       // m of road: soldiers at a post this near come from there; further off a reserve near the place is made ready
constexpr float kFarOff = 1500.0f;         // m: nobody nearer than this is on his way: one more car joins out of sight
constexpr int   kMaxAdded = 3;             // police cars added to the traffic by the hunt, at most
constexpr float kAimShow = 2.5f;           // seconds an armed body keeps aiming after it last fired / saw its target
constexpr float kHoldFor = 4.0f;           // seconds a soldier stays held after he last saw his target
constexpr float kFlashS = 0.07f;           // seconds an armed NPC's muzzle flash shows
constexpr float kBusyCallM = 30.0f;        // a player's shot fired this near a busy officer (or passing him) calls him to the fight
constexpr int   kPistolMag = 12;           // an officer's shots before he reloads ...
constexpr float kReloadS = 2.4f;           // ... and how long that takes (no shot meanwhile)

struct Target { uint32_t id = 0; glm::vec3 chest{0.0f}, eye{0.0f}, vel{0.0f}; bool in_car = false, local = false; int driver_slot = -1; };
struct Unit { int id = -1; uint32_t who = 0; glm::vec3 sent{1e9f}; glm::vec3 last{1e9f}; float slow = 0.0f; float reach = 90.0f; };
struct ArmedOne {
    ar::Gun gun; ar::Rng rng; float los_t = 0.0f; uint32_t los_for = 0; float held = 0.0f; bool holding = false;
    ar::Sight sight;                                   // (a clear line to the target lately: several points, through see-through things - armed.h line_seen)
    ar::Wake wake; bool called = false;                // (a busy officer: called to the fight, dropping his task - armed.h busy_officer)
    // THE FIGHT (npc/combat_ai.h): his brain, whether the fight has him (npc::World::fight), the way he follows
    npc::combat::Brain brain; bool fighting = false;
    npc::combat::OfficerMotion motion;
    uint32_t path_req = 0; std::vector<glm::vec3> path; size_t path_i = 0; glm::vec3 path_goal{1e9f};
    bool heard = false; glm::vec3 heard_at{0.0f};      // (gunfire of a player's heard since the last frame: wanted_shot)
    float cov_t = 0.0f; bool covered = true;          // (his cover still between him and the target, looked at 4 times a second)
    npc::combat::State last_st = npc::combat::State::Idle;
    npc::combat::Part last_part = npc::combat::Part::Press;
    float trace_t = 0.0f;                              // (VIBE_LOG_WANTED: an officer's line once a second)
    // AN OFFICER'S DUTY (npc/officer_duty.h): approach, warn at gunpoint, arrest, or the fight; his pistol out or holstered
    npc::duty::Duty duty; bool drawn = false;
    int mag = 0; float reload = 0.0f;                  // (shots since he last reloaded; seconds left of reloading - no shot meanwhile)
    float fired = 1e9f;                                // (seconds since his last shot: npc/squad.h)
    glm::vec3 last_to{0.0f};                           // (the trace's)
    float way_wait = 0.0f, look_t = 0.0f;              // (another thinks his way out this frame: s waited; the next look round for hiding places)
    bool rounding = false;                             // (on his way round his own car's corner)
    glm::vec3 dodge{0.0f}, dodged_at{1e9f}; float dodge_t = 0.0f; int dodges = 0;      // (something thin in his way that the navigation does not know - a lamp post: a step aside, left and right by turns, and on)
    glm::vec3 stuck_at{1e9f}; float stuck_t = 0.0f;    // (told to move and not moving: combat_ai.h Brain::blocked)
};

struct Driving {
    law::Vehicle last{};
    int slot = -1;
    law::SpeedCheck speed;
    double next_ram = 0, next_red = 0;
};
struct Patrol {
    law::Vehicle before{}, now{};
    bool valid = false, present = false;
};
struct WantedState {
    std::unordered_map<uint32_t,Driving> drivers;
    std::vector<Patrol> patrols;
    std::vector<uint8_t> red;
    std::unordered_map<uint32_t,wt::Crime> notice;
    std::vector<npc::World::PoliceUnit> witnesses;
    struct Counted { uint32_t who; int victim; double until; };
    std::vector<Counted> counted;                         // (whom a player has been charged for: once a person, not once a bullet)
    struct Call { uint32_t who; int victim; glm::vec3 from; double at; };
    // WHERE EACH PLAYER WAS SEEN LAST, by anybody, and the hiding places round it they look into together (npc/tactics.h SearchBoard)
    struct SeenAt { glm::vec3 pos{0.0f}, vel{0.0f}; double at = -1e9, since = -1e9; };      // (`since`: in somebody's sight without a break from then on)
    std::unordered_map<uint32_t, SeenAt> seen_at;
    void spot(uint32_t who, glm::vec3 p, glm::vec3 v) {
        SeenAt& s = seen_at[who];
        if (clock - s.at > 1.5) s.since = clock;
        s.pos = p; s.vel = v; s.at = clock;
    }
    std::unordered_map<uint32_t, npc::combat::SearchBoard> boards;
    std::unordered_map<uint32_t, double> shot_at, help;   // (his last shot; until when one more is sent after him: somebody called for help)
    std::vector<npc::combat::Block> blocks;               // (the cars that stand round whoever thinks his way out this frame)
    int ways_left = 0, looks_left = 0;                    // ... one a frame: no frame pays for more
    std::vector<Call> calls;                              // (armed people shot at with nobody else about: their own report, if they live to make it)
    std::unordered_map<uint32_t, wt::State> players;      // (the authority's: every player's level)
    std::unordered_map<uint32_t, wt::Arrest> arrests;
    std::unordered_map<uint32_t, int> told;               // (the level last told to each client, x2 + searching)
    float tell_t = 0.0f;
    wt::State own;                                        // (a client: its own level as told)
    game::support::Report air;
    // Dispatch knows the reported incident and subsequent sightings only.
    std::unordered_map<uint32_t, glm::vec3> report;
    std::vector<Unit> units;                              // police cars on the hunt
    const npc::World* world = nullptr;                    // (whose cars those are)
    std::unordered_map<uint32_t, std::unordered_map<int, float>> road_m;      // how far each unit has to drive to each of them, as last looked up (npc.h police_metres)
    std::vector<npc::SecUnit> sec;                        // (scratch)
    int added = 0; float add_t = 0.0f;
    float hunt_t = 0.0f, seen_t = 0.0f, log_t = 0.0f;
    float hunt_acc = 0.0f;                                // (the time since the last hunt tick: what its clocks count - not a fixed 0.2 s)
    std::vector<Target> targets;                          // (each frame's lists, kept: no allocation a frame)
    std::unordered_map<uint32_t, bool> seen_now;
    std::vector<npc::World::PoliceUnit> pu;
    std::unordered_map<uint32_t, bool> seen;              // (who was seen at the last look)
    std::vector<ArmedOne> armed;                          // (by view number)
    std::vector<float> aim_until; std::vector<glm::vec3> aim_at;      // (by view number: the body aims there - every machine)
    std::vector<float> reload_until;                                  // (by view number: an officer reloads until then - the host's; the body's reload motion, npc_world.cpp)
    struct Flash { glm::vec3 pos{0.0f}, dir{0.0f}; float t = 0.0f; };
    std::vector<Flash> flashes;                           // (the armed NPCs' muzzle flashes now - every machine; fx.cpp draws them)
    bool firing = false;                                  // (an NPC's shot is being made: combat.cpp reports no incident for it)
    double clock = 0.0;
    int shots = 0, hits = 0;
    NavSimple nav;                                        // (npc/nav_query.h for the fight: today's simple one - nav_simple.h)
    npc::combat::OfficerRoutes routes;
    npc::combat::Squad squad;                             // (who fights whom, fires, runs: npc/squad.h)
    std::vector<std::pair<size_t, glm::vec3>> held;       // (the covers taken, by whom: nobody goes to another's)
    std::vector<npc::CoverPoint> covers;                  // (scratch)
    std::vector<int> test_stop;                           // (VIBE_TEST_GO_POLICE with stars, VIBE_TEST_SHOOTOUT: those units stop at once when they are sent)
};
WantedState& ws() { static WantedState s; return s; }
bool off() { static const bool o = std::getenv("VIBE_NO_WANTED") != nullptr; return o; } // VIBE_NO_WANTED=1: no stars, no hunt, no fire
bool lg() { static const bool l = std::getenv("VIBE_LOG_WANTED") != nullptr; return l; } // VIBE_LOG_WANTED=1: every 2 s each wanted player, the units, the shots
bool is_soldier(const npc::View& v) { return npc::dress_of(v.look) == npc::Dress::Soldier; }
bool armed_view(const npc::View& v) { return ar::armed_now(v); }      // (npc/armed.h: npc.h role_of, a police officer on foot)
// THE MUZZLE of an armed NPC's gun: where his flash shows (and his shot leaves - fire_projectile places the tracer by the same
// fire offset). The body's drawn rifle tip when it is drawn, else a little ahead of the eye along the aim. (The peer's
// `bool npc_muzzle(uint32_t agent, glm::vec3& pos, glm::vec3& dir)` is used first at both shots - 2026-12-10, agent cops - this is the fallback.)
template <class Body>
void muzzle_of(const Body* body, glm::vec3 tip, glm::vec3 eye, glm::vec3 aim, glm::vec3& pos, glm::vec3& dir) {
    dir = aim;
    pos = body && body->drawn ? glm::vec3(body->view_inv * body->fire_offset * glm::vec4(tip, 1.0f)) : eye + aim * 0.6f;
}
void add_flash(glm::vec3 pos, glm::vec3 dir, gunfx::Gun gun = gunfx::Gun::Rifle, float floor_y = -1.0e9f) {
    gunfx_shot(pos, dir, gun, false, glm::mat4(1.0f), glm::vec3(0.0f), floor_y);      // (gunfire's look: player/gun_fx.cpp)
    auto& f = ws().flashes;
    if (f.size() >= 32) f.erase(f.begin());
    f.push_back({ pos, dir, kFlashS });
}
}  // namespace

game::support::Report wanted_air_report() {
    return off() ? game::support::Report{} : ws().air;
}

// For the other files (no engine needed): what the HUD shows, whether a body aims, who hunts.
void wanted_local(int& stars, bool& searching, uint32_t self, bool authority) {
    WantedState& W = ws();
    if (authority) { auto it = W.players.find(self); stars = it == W.players.end() ? 0 : it->second.stars; searching = it != W.players.end() && it->second.searching(); }
    else { stars = W.own.stars; searching = W.own.unseen > 0.5f; }
}
// The k-th nearest to that place of those who fight, and whom he fights (a test's camera, a test's player).
int wanted_fighter(glm::vec3 round, int k, const std::vector<npc::View>& views, glm::vec3& at) {
    std::vector<std::pair<float, int>> who;
    const WantedState& W = ws();
    for (size_t i = 0; i < W.armed.size() && i < views.size(); ++i)
        if (W.armed[i].fighting && !views[i].hidden) who.push_back({ glm::distance(views[i].pos, round), int(i) });
    if (who.empty()) return -1;
    std::sort(who.begin(), who.end());
    const int i = who[std::min(size_t(std::max(k, 0)), who.size() - 1)].second;
    at = views[size_t(i)].pos;
    return i;
}
bool wanted_npc_aim(int view, glm::vec3& at) {
    WantedState& W = ws();
    if (view < 0 || size_t(view) >= W.aim_until.size() || W.aim_until[size_t(view)] < float(W.clock)) return false;
    at = W.aim_at[size_t(view)];
    return true;
}
float wanted_npc_reload(int view) {
    WantedState& W = ws();
    return view >= 0 && size_t(view) < W.reload_until.size() ? std::max(0.0f, W.reload_until[size_t(view)] - float(W.clock)) : 0.0f;
}
// That player's level set as it is (the authority's; people/custody_world.cpp: cleared at an arrest made by a hook).
void wanted_force(uint32_t who, int stars) {
    wt::State& s = ws().players[who];
    s.clear(); s.stars = std::clamp(stars, 0, wt::kMaxStars);
}
bool wanted_owns_unit(int id) { for (const Unit& u : ws().units) if (u.id == id) return true; return false; }
bool wanted_npc_firing() { return ws().firing; }
// The muzzle flashes of the armed NPCs' shots (fx.cpp): where, which way, how much is left of it (1 .. 0).
void wanted_flashes(const std::function<void(glm::vec3, glm::vec3, float)>& f) {
    for (const auto& x : ws().flashes) f(x.pos, x.dir, std::clamp(x.t / kFlashS, 0.0f, 1.0f));
}

// A line of sight from a to b (the last `margin` metres not looked at): the static world's ray, on through what can be
// seen through - a chain-link fence, a railing (the sidecar's `box .. see`: package_stream.cpp pkg_see_through).
bool CustodySys::sight_clear(glm::vec3 a, glm::vec3 b, float margin) const {
    if (!eng.physics_) return true;
    return ar::line_seen(a, b,
        [&](glm::vec3 p, glm::vec3 u, float len, glm::vec3& hit) {
            if (len <= 0.0f) return false;
            const auto h = eng.physics_->raycast_static(p, u, len);
            if (h.hit) hit = h.position;
            return h.hit;
        },
        [&](glm::vec3 p, glm::vec3 u, float& through) { return eng.sys<PackagesSys>().pkg_see_through(p, u, through); }, margin);
}

// (cars move: the sight's rays do not know them. Only what is near him counts - what he hides behind, not the one the other stands at.)
bool CustodySys::car_hides(glm::vec3 from, glm::vec3 p) const {
    if (!eng.physics_) return false;
    const glm::vec3 d = from - p;
    const float l = glm::length(d);
    if (l < 1.0f) return false;
    const auto h = eng.physics_->raycast_shot(p, d / l, std::min(l - 0.6f, 5.0f));
    return h.hit && eng.sys<CarCrashSys>().car_at(h.position + d / l * 0.05f, 0.15f) != nullptr;
}

int CustodySys::shown(glm::vec3 from, glm::vec3 head, glm::vec3 chest, bool in_car) const {
    const auto clear = [&](glm::vec3 p) { return sight_clear(from, p, 0.12f) && (in_car || !car_hides(from, p)); };
    return (clear(head) ? ar::kShowsHead : 0) | (clear(chest) ? ar::kShowsChest : 0);
}

// ------------------------------------------------------------------------------------------------
// THE STARS
// ------------------------------------------------------------------------------------------------
bool CustodySys::wanted_standing(int view) const {
    if (view < 0 || size_t(view) >= eng.npc_views_.size() || eng.npc_views_[size_t(view)].hidden) return false;
    if (hotel_cast::member(view)) return !solstice::room().cast.at(view).down;
    return view >= npc::kMaxViews || (eng.npc_gone_[view] <= 0.0f && eng.npc_injury_[view].damage < 100);
}

bool CustodySys::wanted_seen(glm::vec3 at, uint32_t who, int victim) {
    glm::vec3 doer = at; bool has = false;
    for (const Target& t : ws().targets) if (t.id == who) { doer = t.chest; has = true; break; }
    const int car = victim >= 0 && size_t(victim) < eng.npc_views_.size() ? int(eng.npc_views_[size_t(victim)].car) : -1;
    auto clear = [&](glm::vec3 a, glm::vec3 b) { return sight_clear(a, b, 0.25f); };
    // (THE NEAREST FIRST, 2027-01-01: in the list's order the sight lines to people streets away were measured before the one to whoever
    //  stood beside it - 5 ms in the picture of the shot. Whether anybody saw it comes out the same.)
    std::vector<std::pair<float, int>> near_first;
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        if (int(i) == victim || int(i) == car || !wanted_standing(int(i))) continue;
        const glm::vec3 d = eng.npc_views_[i].pos - at;
        near_first.push_back({ glm::dot(d, d), int(i) });
    }
    std::sort(near_first.begin(), near_first.end());
    for (const auto& [d2, i] : near_first) {
        const npc::View& v = eng.npc_views_[size_t(i)];
        if (law::bystander_sees(v, at, clear) || (has && law::bystander_sees(v, doer, clear))) {
            if (lg()) log::infof("[wanted] seen by %s %d, %.0f m away", v.kind == npc::Kind::Car ? "the driver of car" : "person", int(i), double(glm::distance(v.pos, at)));
            return true;
        }
    }
    return false;
}

void CustodySys::wanted_crime(uint32_t who, int crime, glm::vec3 at, int victim) {
    if (off() || !eng.npc_ || eng.npc_->replica() || (eng.sys<SectorPeopleSys>().here() && eng.npc_->posts().empty()) || crime < 0 || crime >= int(wt::Crime::kCount)) return;
    const auto offence = wt::Crime(crime);
    if (wt::needs_witness(offence)) {
        // Evaluate this exact event, not the last remembered sighting from a hunt.
        const auto visible = [&](const npc::View& v) {
            return law::sees(v,at+glm::vec3(0,1.1f,0),[&](auto eye,auto p){return sight_clear(eye,p,.12f);});
        };
        auto& units = ws().witnesses;
        units.clear();
        eng.npc_->police_units(units);
        bool seen = false;
        for (const auto& unit : units) {
            if (unit.dead || unit.state==2 || size_t(unit.id)>=eng.npc_views_.size()) continue;
            const auto& v = eng.npc_views_[size_t(unit.id)];
            if (v.kind==npc::Kind::Car && visible(v)) { seen=true; break; }
        }
        if (!seen) for (const auto& v : eng.npc_views_) {
            if (v.kind==npc::Kind::Person && visible(v)) { seen=true; break; }
        }
        if (!seen) {
            if (lg() && offence!=wt::Crime::Speeding)
                log::infof("[wanted] player %u: %s unseen at (%.0f, %.0f)",who,wt::crime_name(offence),double(at.x),double(at.z));
            return;
        }
    }
    if (wt::needs_bystander(offence)) {
        WantedState& W = ws();
        W.counted.erase(std::remove_if(W.counted.begin(), W.counted.end(), [&](const auto& c) { return c.until < W.clock; }), W.counted.end());
        for (const auto& c : W.counted) if (victim >= 0 && c.who == who && c.victim == victim) return;
        // (`at` is where a bullet struck, or the feet of who was run over: looked for at the height of his chest)
        const bool feet = victim >= 0 && size_t(victim) < eng.npc_views_.size() && at.y < eng.npc_views_[size_t(victim)].pos.y + 0.5f;
        if (!wanted_seen(at + glm::vec3(0.0f, feet ? 1.0f : 0.2f, 0.0f), who, victim)) {
            if (lg()) log::infof("[wanted] player %u: %s that nobody saw at (%.0f, %.0f)", who, wt::crime_name(offence), double(at.x), double(at.z));
            return;
        }
        if (victim >= 0) W.counted.push_back({ who, victim, W.clock + 12.0 });
    }
    wt::State& s = ws().players[who];
    const int was = s.stars;
    s.crime(offence);
    if (s.stars>was && wt::driving_offence(offence)) {
        if (!eng.net_ || who==eng.net_->id()) hud_notice(wt::crime_name(offence),2.5f);
        else ws().notice[who]=offence;
    }
    ws().report[who] = at;
    if (offence==wt::Crime::Speeding && s.stars==was) return;
    if (wt::Crime(crime) == wt::Crime::KillArmed) police_voice::note(police_voice::Note::OfficerDown, at);      // (POLICE VOICES: "officer down")
    log::infof("[wanted] player %u: %s at (%.0f, %.0f) - %d star(s)%s", who, wt::crime_name(wt::Crime(crime)), double(at.x), double(at.z), s.stars, s.stars > was ? " (up)" : "");
}

void CustodySys::wanted_shot(uint32_t who, glm::vec3 origin, glm::vec3 dir) {
    if (off() || !eng.npc_ || eng.npc_->replica() || ws().firing) return;
    // A crime when somebody is near enough to hear it (as the security centre's "shots fired"): one star. A shot AT the
    // armed (2026-12-10, the owner: "they are not shooting when I shoot") - its line passing an armed person or a police
    // car, or fired where an armed person or a police car sees it -: two stars at once, so the officers fire back
    // (game/wanted.h State::shot, npc/armed.h shot_passes). Every armed person within armed::kHearM looks all round.
    WantedState& W = ws();
    W.shot_at[who] = W.clock;
    const glm::vec3 d = glm::normalize(dir + glm::vec3(1e-6f, 0.0f, 0.0f));
    auto clear_line = [&](glm::vec3 a, glm::vec3 b) { return sight_clear(a, b, 0.12f); };
    // Whom it is aimed at: his own eyes and ears make no witness. An armed one calls it in himself, if he is still up in a moment (W.calls).
    int victim = -1; float nearest = 1e9f;
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        const glm::vec3 c = v.pos + glm::vec3(0.0f, 1.1f, 0.0f);
        const float dist = glm::distance(c, origin);
        if (v.kind == npc::Kind::Person && !v.hidden && dist < nearest && ar::shot_passes(origin, d, c, 1.0f)) { nearest = dist; victim = int(i); }
    }
    if (victim < 0 && eng.sys<SectorsSys>().on_range(origin)) return;      // (nobody in its way, and fired where one goes to shoot)
    bool heard = false, at_armed = false, his_call = false;
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind == npc::Kind::Car) {      // (a police car: the officers in it)
            if (!(v.style & npc::kCarPolice) || v.hidden) continue;
            const glm::vec3 c = v.pos + glm::vec3(0.0f, 1.0f, 0.0f);
            if (!at_armed && (ar::shot_passes(origin, d, c, ar::kShotNearCarM) || (glm::distance(c, origin) < kCarSees && clear_line(c + glm::vec3(0.0f, 0.3f, 0.0f), origin))))
                at_armed = true;
            continue;
        }
        if (v.kind != npc::Kind::Person || v.hidden) continue;
        const glm::vec3 c = v.pos + glm::vec3(0.0f, 1.2f, 0.0f);
        const float dist = glm::distance(c, origin);
        if (!heard && int(i) != victim && dist < 45.0f && wanted_standing(int(i)) && law::bystander_sees(v, origin, clear_line)) heard = true;
        const bool busy = ar::busy_officer(v);      // (an officer at a scene: a shot near him calls him to the fight - armed.h busy_officer)
        if (!armed_view(v) && !busy) continue;
        bool alert = false;
        if (i < W.armed.size()) {
            ArmedOne& A = W.armed[i];
            alert = A.gun.alert > 0.0f;
            if (dist < ar::kHearM) { A.gun.alert = ar::kAlertS; A.heard = true; A.heard_at = origin - glm::vec3(0.0f, 1.6f, 0.0f); if (W.clock - W.seen_at[who].at > 0.5) W.spot(who, A.heard_at, glm::vec3(0.0f)); }      // (THE FIGHT: he knows where it came from)
            if (ar::shot_passes(origin, d, c, 3.0f)) A.brain.shot_near();      // (under fire: combat_ai.h suppress)
            if (busy && (dist < kBusyCallM || ar::shot_passes(origin, d, c, ar::kShotNearM))) A.called = true;
        }
        if (at_armed) continue;
        if (int(i) == victim) { his_call = true; continue; }
        if (busy && dist < kBusyCallM) { at_armed = true; continue; }      // (fired beside the police at work: at them)
        const ar::Spec& sp = is_soldier(v) ? ar::kSoldier : ar::kOfficer;
        const glm::vec3 eye = v.pos + glm::vec3(0.0f, 1.55f, 0.0f);
        if (ar::shot_passes(origin, d, c, ar::kShotNearM) || (ar::in_view(sp, eye, v.yaw, origin, alert) && clear_line(eye, origin))) at_armed = true;
    }
    if (his_call && !at_armed) {
        bool waits = false;
        for (const auto& c : W.calls) waits = waits || (c.who == who && c.victim == victim);
        if (!waits) W.calls.push_back({ who, victim, origin, W.clock + double(wt::kReportS) });
    }
    if (!heard && !at_armed) return;
    W.report[who] = origin - glm::vec3(0, 1.6f, 0);
    police_voice::note(police_voice::Note::Shot, origin);      // (POLICE VOICES: "shots fired")
    wt::State& s = W.players[who];
    const int was = s.stars;
    if (s.shot(heard, at_armed))
        log::infof("[wanted] player %u: %s at (%.0f, %.0f) - %d star(s) (up from %d)", who, wt::crime_name(at_armed ? wt::Crime::ShotAtArmed : wt::Crime::ShotsFired), double(origin.x), double(origin.z), s.stars, was);
}

void CustodySys::wanted_died(uint32_t who) {
    // A LAN death is also announced to bystanders. Only its owner loses items.
    if (who == (eng.net_ ? eng.net_->id() : 0u)) eng.reset_inventory({false});
    wanted_clear(who);
}

void CustodySys::wanted_clear(uint32_t who) {
    WantedState& W = ws();
    if (eng.npc_ && !eng.npc_->replica()) {
        auto it = W.players.find(who);
        if (it != W.players.end() && it->second.stars > 0) log::infof("[wanted] player %u died: %d star(s) cleared", who, it->second.stars);
        W.players[who].clear();
        W.report.erase(who);
        std::erase_if(W.calls, [&](const auto& c) { return c.who == who; });
        std::erase_if(W.counted, [&](const auto& c) { return c.who == who; });
        police_voice::note(police_voice::Note::Quiet, glm::vec3(0.0f), who);      // (POLICE VOICES: nothing said about a dead man's stars)
    } else if (!eng.net_ || who == eng.net_->id()) W.own.clear();
    if (who == (eng.net_ ? eng.net_->id() : 0u)) jingle::again(1.0f);      // (this machine's player died or restarted: the tune's "back again" - engine/jingle.h)
}

// This machine's player hit by an NPC's shot: hurt, and with no health left back where the session began (as shot by
// a player: multiplayer.cpp), the stars cleared.
void CustodySys::wanted_player_hit(float dmg, glm::vec3 from, glm::vec3 dir) {
    if (!eng.mp_ || eng.mp_->health <= 0.0f) return;
    static const bool god = std::getenv("VIBE_WANTED_GOD") != nullptr;      // VIBE_WANTED_GOD=1: the NPCs' hits are logged, not taken
    log::infof("[wanted] the player is hit from (%.0f, %.0f, %.0f): %.0f%s, health %.0f", double(from.x), double(from.y), double(from.z), double(dmg), god ? " (not taken: VIBE_WANTED_GOD)" : "", double(eng.mp_->health));
    if (god) return;
    eng.mp_->health -= dmg;
    eng.mp_->hurt = 1.0f;
    ++eng.body_hit_seq_;
    eng.body_hit_dir_ = dir;
    if (eng.view_shake_.trauma < 0.55f) eng.view_shake_add(0.36f, dir, "hit by a shot");
    if (eng.audio_) {      // (his own body: heard from inside, dull)
        static uint32_t take = 0;
        eng.audio_->play_local(ClipID(int(ClipID::ImpactFirst) + impact_audio::Flesh * impact_audio::variants + int(take++ % 3u)), 0.8f, 0.05f);
    }
    eng.sys<InjurySys>().spawn_blood(eng.player_.position + glm::vec3(0.0f, 0.4f, 0.0f), dir, false);
    if (eng.mp_->health > 0.0f) return;
    const uint32_t self = eng.net_ ? eng.net_->id() : 0u;
    if (eng.net_) {
        net::Event d{}; d.kind = net::Event::Death; d.from = self; d.to = self;
        eng.net_->send_event(d);
        eng.sys<MultiplayerSys>().mp_feed(eng.net_->name_of(self) + " was shot down");
    }
    log::infof("[wanted] the player was shot dead");
    hud_notice("WASTED", 3.0f);
    if (eng.jeep_driving() || eng.sys<CarSeatsSys>().car_entry_busy()) eng.jeep_use(true);
    if (eng.jeep_ride_ >= 0) eng.jeep_use(true);
    if (glm::dot(eng.mp_->spawn, eng.mp_->spawn) > 1.0f) {
        eng.player_.position = eng.mp_->spawn;
        eng.player_.velocity = glm::vec3(0.0f);
        eng.prev_player_position_ = eng.player_.position;
        eng.player_.crouch_factor = 0.0f;
        eng.player_.step_smooth_offset = 0.0f; eng.player_.step_smooth_vel = 0.0f; eng.player_.step_smooth_prev = 0.0f;
        eng.player_.on_ground = false;
    }
    eng.fly_mode_ = false;
    eng.body_reload_left_ = 0.0f;
    eng.mp_->health = 100.0f;
    wanted_died(self);
}

// ------------------------------------------------------------------------------------------------
// From the host (a client): a shot of an armed NPC, a level
// ------------------------------------------------------------------------------------------------
void CustodySys::wanted_event(const net::Event& e) {
    if (!eng.net_ || e.from == eng.net_->id() || !eng.npc_ || !eng.npc_->replica()) return;      // (only the host's word, and only to a client)
    WantedState& W = ws();
    if (e.kind == net::Event::Wanted) {
        if (e.to != eng.net_->id()) return;
        const int was = W.own.stars;
        W.own.stars = std::clamp(int(e.v), 0, wt::kMaxStars);
        W.own.unseen = e.b[0] > 0.5f ? 1.0f : 0.0f;
        if (e.b[1] > 0.5f) {      // (arrested: the fine)
            eng.reset_inventory({false});
            player_cash() = std::max(0LL, player_cash() - (long long)(e.b[1]));
            hud_notice("BUSTED", 3.0f);
            jingle::busted(3.2f);      // (engine/jingle.h: the tune's "busted", and "back again" once the caption is gone)
        }
        if (W.own.stars>was && e.b[2]>=float(wt::Crime::RedLight) && e.b[2]<float(wt::Crime::kCount))
            hud_notice(wt::crime_name(wt::Crime(int(e.b[2]))),2.5f);
        if (W.own.stars != was) log::infof("[wanted] the host says: %d star(s)%s", W.own.stars, W.own.unseen > 0.5f ? ", searching" : "");
    } else if (e.kind == net::Event::NpcFire) {
        const int view = int(e.to);
        if (view < 0 || view >= hotel_cast::limit) return;
        const glm::vec3 o(e.a[0], e.a[1], e.a[2]), d(e.b[0], e.b[1], e.b[2]);
        if (glm::dot(d, d) < 1e-6f) {      // (POLICE VOICES: an NpcFire without a way = that officer speaks - a = where he stands, v = npc/police_voice.h pack_said)
            int voice = 0, clip = 0; float after = 0.0f; npc::voice::Line line = npc::voice::Line::Challenge;
            if (npc::voice::unpack_said(e.v, voice, line, clip, after)) police_voice::heard(uint32_t(view), voice, line, clip, after);
            return;
        }
        if (glm::dot(d, d) < 0.5f) return;
        if (W.aim_until.size() < size_t(hotel_cast::limit)) { W.aim_until.assign(size_t(hotel_cast::limit), -1.0f); W.aim_at.assign(size_t(hotel_cast::limit), glm::vec3(0.0f)); }
        W.aim_until[size_t(view)] = float(W.clock) + kAimShow; W.aim_at[size_t(view)] = o + d * 30.0f;
        if (e.v >= 1.5f) {      // (his magazine's last round - the host's word, protocol 60: his body reloads here too, wanted_npc_reload)
            if (W.reload_until.size() < size_t(hotel_cast::limit)) W.reload_until.assign(size_t(hotel_cast::limit), -1.0f);
            W.reload_until[size_t(view)] = float(W.clock) + kReloadS;
            { glm::vec3 mp, md; if (eng.sys<NpcsSys>().npc_muzzle(uint32_t(view), mp, md)) gunfx_reload_begin(uint32_t(view) + 1u, mp - md * 0.14f - glm::vec3(0.0f, 0.07f, 0.0f), glm::vec3(0.0f), kReloadS, gunfx::Gun::Pistol, std::max(eng.sample_terrain_height(mp.x, mp.z), mp.y - 1.8f), false); }      // (his reload's sounds and the dropped magazine: player/gun_fx.cpp)
        }
        MpAvatar* body = nullptr;
        for (MpAvatar& a : eng.npc_bodies_) if (a.id == uint32_t(view) + 1u && a.present) body = &a;
        W.firing = true;
        eng.mp_->remote_shot = true;
        if (body && body->animator) eng.shot_weapon_offset_ = &body->fire_offset;
        const gunfx::Gun gun_kind = body && body->pistol ? gunfx::Gun::Pistol : (size_t(view) < eng.npc_views_.size() && is_soldier(eng.npc_views_[size_t(view)]) ? gunfx::Gun::Soldier : gunfx::Gun::Rifle);      // (a soldier's rifle has its own flash: gun_fx.h)
        gunfx_next_shooter(gun_kind, uint32_t(view));      // (his tracer cadence, his gun: gun_fx.cpp)
        eng.sys<CombatSys>().fire_projectile(body && body->drawn ? body->eye : o, d, true);
        eng.shot_weapon_offset_ = nullptr;
        eng.mp_->remote_shot = false;
        W.firing = false;
        { glm::vec3 mp, md; if (!eng.sys<NpcsSys>().npc_muzzle(uint32_t(view), mp, md)) muzzle_of(body, eng.held_muzzle(true), o, d, mp, md); add_flash(mp, md, gun_kind, std::max(eng.sample_terrain_height(mp.x, mp.z), mp.y - 1.8f)); }      // (the drawn gun's tip: npc_world.cpp npc_muzzle)
        if (eng.audio_) eng.sys<CombatSys>().play_rifle_shot(o, false, body ? body->pistol : (size_t(view) < eng.npc_views_.size() && npc::is_police(eng.npc_views_[size_t(view)].look)));      // (the layers by distance: player/gun_audio.cpp)
        if (body) { body->muzzle_t = kMuzzleFlashDuration; body->recoil_t = kRecoilDuration; }
    }
}

// ------------------------------------------------------------------------------------------------
// Every frame
// ------------------------------------------------------------------------------------------------
void CustodySys::wanted_tick(float dt) {
    if (off() || !eng.npc_ || dt <= 0.0f) return;
    WantedState& W = ws();
    W.clock += double(dt);
    if (W.world != eng.npc_.get()) { W.world = eng.npc_.get(); W.units.clear(); W.road_m.clear(); }      // (another place's people: places/sector_people.cpp)
    police_voice::tick(eng.world_sound_.get(), eng.npc_views_, eng.player_.eye_position(), eng.player_.forward(), eng.car_ear_vel_, dt, eng.frame_number_);      // (POLICE VOICES: the speakers follow their officers - every machine)
    if (W.armed.size() < size_t(hotel_cast::limit)) {
        W.armed.resize(size_t(hotel_cast::limit));
        for (size_t i = 0; i < W.armed.size(); ++i) { W.armed[i].rng.s = uint32_t(i) * 2654435761u + 0x9E3779B9u; W.armed[i].brain.rng = uint32_t(i) * 0x85EBCA6Bu + 0x27D4EB2Fu; }
    }
    if (W.aim_until.size() < size_t(hotel_cast::limit)) { W.aim_until.assign(size_t(hotel_cast::limit), -1.0f); W.aim_at.assign(size_t(hotel_cast::limit), glm::vec3(0.0f)); }
    for (MpAvatar& a : eng.npc_bodies_) { a.muzzle_t = std::max(0.0f, a.muzzle_t - dt); a.recoil_t = std::max(0.0f, a.recoil_t - dt); }
    for (auto& f : W.flashes) f.t -= dt;
    W.flashes.erase(std::remove_if(W.flashes.begin(), W.flashes.end(), [](const WantedState::Flash& f) { return f.t <= 0.0f; }), W.flashes.end());
    const bool authority = !eng.npc_->replica();
    const uint32_t self = eng.net_ ? eng.net_->id() : 0u;
    // ---- an armed one shot at with nobody else about: his own report
    for (size_t i = 0; i < W.calls.size();) {
        const auto c = W.calls[i];
        if (c.at > W.clock) { ++i; continue; }
        W.calls.erase(W.calls.begin() + ptrdiff_t(i));
        if (!authority || !wanted_standing(c.victim)) continue;
        W.report[c.who] = c.from - glm::vec3(0.0f, 1.6f, 0.0f);
        police_voice::note(police_voice::Note::Shot, c.from);
        if (W.players[c.who].shot(false, true)) log::infof("[wanted] player %u: shot at person %d, who called it in - %d star(s)", c.who, c.victim, W.players[c.who].stars);
    }

    // ---- the test hooks: a level, a place, pictures
    if (static const char* tw = std::getenv("VIBE_TEST_WANTED"); tw && authority) {      // VIBE_TEST_WANTED=<frame>,<stars>: the local player's level set at that frame
        int at = 0, st = 3; std::sscanf(tw, "%d,%d", &at, &st);
        static bool done = false;      // (from that frame on, once: a frame the tick did not run is not missed - guns3)
        if (!done && int(eng.frame_number_) >= at) { done = true; wt::State& s = W.players[self]; s.clear(); s.stars = std::clamp(st, 0, wt::kMaxStars); log::infof("[wanted] test: %d star(s) at frame %d", s.stars, at); }
    }
    static const char* const go_to = std::getenv("VIBE_TEST_WANTED_GO");      // VIBE_TEST_WANTED_GO=<frame>,<x>,<z>,<yaw>[/<frame>,...]: the player put there at that frame; more of them: then there (seen, and gone)
    for (const char* tg = go_to; tg; ) {
        int at = 0; float x = 0.0f, z = 0.0f, yaw = 0.0f;
        if (std::sscanf(tg, "%d,%f,%f,%f", &at, &x, &z, &yaw) >= 3 && int(eng.frame_number_) == at) {
            if (eng.jeep_driving() || eng.jeep_ride_ >= 0) eng.jeep_use(true);
            eng.player_.position = glm::vec3(x, eng.sys<CarGroundSys>().car_ground(x, z) + game::Player::kHalfExtents.y + 0.15f, z);
            eng.player_.velocity = glm::vec3(0.0f); eng.prev_player_position_ = eng.player_.position; eng.player_.yaw = yaw; eng.player_.pitch = 0.0f;
            log::infof("[wanted] test: the player put at (%.0f, %.1f, %.0f) at frame %d", double(x), double(eng.player_.position.y), double(z), at);
        }
        tg = std::strchr(tg, '/');
        if (tg) ++tg;
    }
    // VIBE_TEST_GO_POLICE=<frame>[,<aside m>]: at that frame the local player's stars go and he is put that far (12 m) to the
    // right of the first police unit, facing it (with VIBE_TEST_INCIDENT_NEAR_POLICE: a scene beside him)
    // VIBE_TEST_GO_POLICE=<frame>,<aside m>,<stars>[,<ahead m>]: ... and he has that many stars at once, <ahead m> further along the
    // car's way; the unit stops where it is when the hunt sends it, so its officer gets out beside him (2026-12-13)
    if (static const char* tp = std::getenv("VIBE_TEST_GO_POLICE"); tp && authority) {      // VIBE_TEST_GO_POLICE=<frame>[,<aside m>[,<stars>[,<ahead m>]]]: the player put beside the first police unit; with stars: wanted at once, and that unit stops there
        int at = 0, tst = 0; float aside = 12.0f, ahead = 0.0f;
        if (std::sscanf(tp, "%d,%f,%d,%f", &at, &aside, &tst, &ahead) >= 1 && int(eng.frame_number_) == at) {
            std::vector<npc::World::PoliceUnit> pu;
            eng.npc_->police_units(pu);
            if (!pu.empty()) {
                W.players[self].clear();
                const npc::View* cv = size_t(pu[0].id) < eng.npc_views_.size() ? &eng.npc_views_[size_t(pu[0].id)] : nullptr;
                const float yaw = cv ? cv->yaw : 0.0f;
                const glm::vec3 right(std::cos(yaw), 0.0f, std::sin(yaw));
                const glm::vec3 p = pu[0].pos + right * aside + glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)) * ahead;
                if (eng.jeep_driving() || eng.jeep_ride_ >= 0) eng.jeep_use(true);
                eng.player_.position = glm::vec3(p.x, eng.sys<CarGroundSys>().car_ground(p.x, p.z) + game::Player::kHalfExtents.y + 0.15f, p.z);
                eng.player_.velocity = glm::vec3(0.0f); eng.prev_player_position_ = eng.player_.position;
                const glm::vec3 d = pu[0].pos - p;
                eng.player_.yaw = std::atan2(d.x, -d.z); eng.player_.pitch = -0.05f;
                eng.globe_moved_player_ = true;      // (VIBE_TEST_HOLD holds this place now)
                log::infof("[wanted] test: stars cleared, the player put %.0f m beside police unit %d at (%.0f, %.0f) at frame %d", double(aside), pu[0].id, double(p.x), double(p.z), at);
                // (a third number: that many stars at once, and that unit stops where it is the moment the hunt sends it - its officer gets out beside him)
                if (tst > 0) { W.players[self].stars = std::clamp(tst, 0, wt::kMaxStars); W.test_stop.push_back(pu[0].id); log::infof("[wanted] test: %d star(s), unit %d is to stop beside him", tst, pu[0].id); }
            }
        }
    }
    // (a shoot-out in the street, staged: so many patrol cars on the road round the player, the nearest that far off, and his level)
    if (static const char* so = std::getenv("VIBE_TEST_SHOOTOUT"); so && authority) {      // VIBE_TEST_SHOOTOUT=<frame>,<cars>,<stars>[,<metres>[,<soldiers>]]: at that frame so many patrol cars stop on the road round the player (the last so many of them with soldiers), and he has that many stars
        static int next = 0; static bool stars_on = false;
        int at = 0, cars = 3, st = 3, mil = 0; float off = 30.0f; std::sscanf(so, "%d,%d,%d,%f,%d", &at, &cars, &st, &off, &mil);
        if (int(eng.frame_number_) >= at + 2 * next && next < cars) {
            const int id = eng.npc_->add_police(eng.player_.position, off + 9.0f * float(next / 2), true);
            const bool army = id >= 0 && next >= cars - mil && eng.npc_->equip_police(id, npc::Response::MilitaryPolice, nullptr, true);
            if (id >= 0) W.test_stop.push_back(id);
            log::infof("[wanted] test: %s car %d of %d: unit %d", army ? "soldiers'" : "patrol", next + 1, cars, id);
            ++next;
        }
        if (next >= cars && !stars_on) { stars_on = true; wt::State& s = W.players[self]; s.clear(); s.stars = std::clamp(st, 0, wt::kMaxStars); }
    }
    // VIBE_TEST_WANTED_SCENE=<stars>,<frames>: the local player's level set that many frames after an officer busy at a scene
    // (armed.h busy_officer) is first within 150 m of him; VIBE_WANTED_SHOTS' frames then count from that first sight.
    static int shot_base = 0;
    if (static const char* ts = std::getenv("VIBE_TEST_WANTED_SCENE"); ts && authority) {
        static int st = 2, after = 1200, seen_at = -1; static bool parsed = false, done = false;
        if (!parsed) { parsed = true; std::sscanf(ts, "%d,%d", &st, &after); shot_base = -100000000; }
        if (seen_at < 0) {
            for (const npc::View& v : eng.npc_views_)
                if (ar::busy_officer(v) && glm::distance(v.pos, eng.player_.position) < 150.0f) {
                    seen_at = int(eng.frame_number_); shot_base = seen_at;
                    log::infof("[wanted] test: an officer busy at a scene %.0f m from the player at frame %d", double(glm::distance(v.pos, eng.player_.position)), seen_at);
                    break;
                }
        } else if (!done && int(eng.frame_number_) >= seen_at + after) {
            done = true;
            wt::State& s = W.players[self]; s.clear(); s.stars = std::clamp(st, 0, wt::kMaxStars);
            log::infof("[wanted] test: %d star(s) at frame %d (the scene's)", s.stars, int(eng.frame_number_));
        }
    }
    vibe::fn_part([&] {
    if (static const char* sh = std::getenv("VIBE_WANTED_SHOTS"); sh && !eng.opts_.screenshot_path.empty()) {      // VIBE_WANTED_SHOTS=<frame>,<frame>,...: pictures P_w0.png .. at those frames
        static std::vector<int> at0; static std::vector<char> abs0;      // (a frame written a<n>: that frame itself, not counted from VIBE_TEST_WANTED_SCENE's)
        if (at0.empty()) for (const char* q = sh; q && *q; q = std::strchr(q, ','), q = q ? q + 1 : q) { abs0.push_back(*q == 'a'); at0.push_back(std::atoi(*q == 'a' ? q + 1 : q)); }
        std::vector<int> at = at0;
        for (size_t k = 0; k < at.size(); ++k) if (!abs0[k]) at[k] += shot_base;
        static const bool look = std::getenv("VIBE_WANTED_LOOK") != nullptr;      // VIBE_WANTED_LOOK=1: before each picture the view turns to the nearest unit or armed person who fires (or an officer busy at a scene)
        for (size_t k = 0; k < at.size(); ++k) {
            if (look && int(eng.frame_number_) == at[k] - 2) {
                const glm::vec3 eye = eng.player_.eye_position();
                float best = 1e9f; glm::vec3 to(0.0f);
                // (the nearest of the first kind there is within 400 m: one who fires, an officer busy at a scene, a police car)
                int kind_best = 9;
                for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
                    const npc::View& v = eng.npc_views_[i];
                    const bool firing = i < W.aim_until.size() && W.aim_until[i] >= float(W.clock);
                    const int kind = firing ? 0 : (ar::busy_officer(v) || (v.kind == npc::Kind::Person && !v.hidden && npc::is_police(v.look))) ? 1 : (v.kind == npc::Kind::Car && !v.hidden && (v.style & npc::kCarPolice)) ? 2 : 9;
                    const float d = glm::distance(v.pos, eye);
                    if (kind == 9 || d > 400.0f || kind > kind_best || (kind == kind_best && d >= best)) continue;
                    kind_best = kind; best = d; to = v.pos + glm::vec3(0.0f, kind == 0 ? 1.4f : 0.8f, 0.0f);
                }
                const bool any_firing = kind_best == 0;
                if (best < 400.0f) {
                    const glm::vec3 d = glm::normalize(to - eye);
                    eng.player_.yaw = std::atan2(d.x, -d.z); eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
                    log::infof("[wanted] test: the view turned to what hunts, %.0f m away%s", double(best), any_firing ? " (one who fires)" : "");
                }
            }
            if (int(eng.frame_number_) == at[k]) {
                std::string p = eng.opts_.screenshot_path;
                const size_t dot = p.rfind('.');
                eng.pending_screenshot_path_ = p.substr(0, dot) + "_w" + std::to_string(k) + (dot == std::string::npos ? std::string(".png") : p.substr(dot));
                eng.pending_shot_ui_ = true;      // (with the HUD: the stars)
            }
        }
    }
    });
    if (!authority) {
        if (W.own.stars<wt::kFighterStars) W.air={};
        else if (!W.air.active || W.own.unseen<.5f)
            W.air={self,{eng.player_.position.x,eng.player_.position.z},true};
        return;
    }

    // ---- the players, as targets
    std::vector<Target>& targets = W.targets;
    targets.clear();
    {
        Target t; t.id = self; t.local = true; t.eye = eng.player_.eye_position(); t.chest = t.eye - glm::vec3(0.0f, 0.3f, 0.0f) - 0.5f * eng.player_.peek_offset();
        t.vel = eng.player_.velocity; t.in_car = eng.jeep_driving() || eng.jeep_ride_ >= 0;
        if (eng.jeep_driving()) for (size_t i=0;i<eng.jeep_all_.size();++i)
            if (eng.jeep_all_[i]==eng.jeep_) { t.driver_slot=int(i); break; }
        if (eng.mp_->health > 0.0f) targets.push_back(t);
    }
    if (eng.net_)
        for (const MpAvatar& a : eng.mp_->avatars) {
            if (!a.id || !a.present || a.die || a.st.health == 0) continue;
            Target t; t.id = a.id; t.eye = net::drive_from_state(a.st).eye; t.chest = t.eye - glm::vec3(0.0f, 0.3f, 0.0f);
            t.vel = glm::vec3(a.st.vx, a.st.vy, a.st.vz);
            // (ride_key names the car of a PASSENGER only: a client at the wheel counted as on foot - hit as easily as a
            //  man in the open, arrested while he sat in his stopped car. The car he drives is his on the network.)
            t.in_car = a.st.ride_key != 0;
            for (size_t i=0;i<eng.jeep_all_.size();++i) {
                const JeepState& J=*eng.jeep_all_[i];
                if (!ar::drives(J.net_owner,J.net_driven,a.id)) continue;
                t.in_car=true;
                if (!a.st.ride_key && J.net_prediction_s>=0.f && !J.net_jump) t.driver_slot=int(i);
                break;
            }
            targets.push_back(t);
        }
    const bool driving_tick = globe::current().home && std::any_of(targets.begin(),targets.end(),
        [](const Target& t){ return t.driver_slot>=0; });
    // Share the current patrol roster with dispatch. A witness query has its
    // own scratch space and cannot invalidate a driver's collision check.
    auto& pu = W.pu;
    pu.clear();
    if (driving_tick || W.hunt_t <= dt) eng.npc_->police_units(pu,true);
    // Only the authority tracks drivers. The bumper and windscreen follow
    // the car even in chase view, where the player's eye is several metres back.
    vibe::fn_part([&] {
        for (auto it=W.drivers.begin();it!=W.drivers.end();) {
            const bool driving=std::any_of(targets.begin(),targets.end(),[&](const Target& t){
                return t.id==it->first && t.driver_slot==it->second.slot;
            });
            if (!driving) it=W.drivers.erase(it); else ++it;
        }
        if (!driving_tick) {
            W.drivers.clear();
            W.patrols.clear();
            W.red.clear();
            return;
        }

        auto vehicle=[](const JeepState& car) {
            law::Vehicle v;
            float lo,hi;
            car.body_box(v.box.hx,lo,hi);
            const auto& b=car.st.body;
            const auto p=b*glm::vec4(0,0,.5f*(lo+hi),1);
            v.box.hz=.5f*(hi-lo);
            v.box.c={p.x,p.z};
            v.box.az={b[2].x,b[2].z};
            v.box.ax={b[0].x,b[0].z};
            v.velocity={car.st.velocity.x,car.st.velocity.z};
            v.height=p.y;
            return v;
        };

        // Remember the previous pair of footprints. A patrol catching up
        // from behind or hitting a parked car is not the driver's offence.
        for (auto& p:W.patrols) {
            if (p.present) p.before=p.now;
            p.valid=p.present;
            p.present=false;
        }
        for (const auto& u:pu) {
            if (u.dead || u.state==2 || size_t(u.id)>=eng.npc_views_.size()) continue;
            const auto& v=eng.npc_views_[size_t(u.id)];
            if (v.hidden || v.kind!=npc::Kind::Car || !(v.style & npc::kCarPolice)) continue;
            if (W.patrols.size()<=size_t(u.id)) W.patrols.resize(size_t(u.id)+1);
            auto& p=W.patrols[size_t(u.id)];
            p.present=true;
            const glm::vec2 f(std::sin(v.yaw),-std::cos(v.yaw));
            p.now.box={{v.pos.x,v.pos.z},{-f.y,f.x},-f,.94f,2.32f};
            p.now.height=v.pos.y;
            p.now.velocity=f*v.speed;
        }
        for (const auto& proxy:eng.npc_cars_) {
            if (size_t(proxy.agent)>=W.patrols.size() || !proxy.car->posed) continue;
            auto& p=W.patrols[size_t(proxy.agent)];
            if (!p.present) continue;
            auto actual=vehicle(*proxy.car);
            actual.velocity=p.now.velocity;
            p.now=actual;
        }

        const auto& world=srv_world();
        const auto& lights=world.lights;
        const auto& junctions=world.centre.junctions();
        W.red.resize(lights.size());
        for (Target& t:targets) {
            if (t.driver_slot<0) continue;
            const auto& car=*eng.jeep_all_[size_t(t.driver_slot)];
            if (!car.posed || car.st.body[1].y<.45f) { W.drivers.erase(t.id); continue; }
            const auto now=vehicle(car);
            t.vel=car.st.velocity;
            t.eye=now.position()+glm::vec3(0,1.3f,0);
            t.chest=t.eye-glm::vec3(0,.3f,0);
            auto& d=W.drivers[t.id];
            if (d.slot!=t.driver_slot || !law::continuous(d.last,now,dt)) {
                d={}; d.slot=t.driver_slot; d.last=now; continue;
            }
            if (W.clock>=d.next_ram && glm::dot(d.last.velocity,d.last.velocity)>=16.f) {
                for (const auto& u:pu) {
                    if (size_t(u.id)>=W.patrols.size()) continue;
                    const auto& p=W.patrols[size_t(u.id)];
                    if (!p.present || !p.valid || !law::continuous(p.before,p.now,dt)) continue;
                    if (!law::rammed(d.last,now,p.before,p.now)) continue;
                    wanted_crime(t.id,int(wt::Crime::PatrolHit),now.position());
                    d.next_ram=W.clock+3.;
                    break;
                }
            }

            bool in_zone=false;
            for (size_t k=0;k<lights.size();++k) {
                const auto& l=lights[k];
                if (l.kind==2 || size_t(l.junction)>=junctions.size() || std::abs(l.bar.y-now.height)>2.6f) continue;
                const auto& junction=junctions[size_t(l.junction)];
                if (size_t(l.approach)>=junction.app.size()) continue;
                const auto& a=junction.app[size_t(l.approach)];
                const glm::vec2 offset=now.box.c-a.stop;
                if (glm::dot(offset,offset)>55.f*55.f) continue;
                // Stay on the road into or out of this junction. A parallel
                // road, overpass or car park is outside the monitored lane.
                if (std::abs(glm::dot(offset,glm::vec2(-a.dir.y,a.dir.x)))<=a.half &&
                    std::abs(glm::dot(now.velocity,a.dir))>=.85f*glm::length(now.velocity)) in_zone=true;
                if (W.clock<d.next_red || !W.red[k]) continue;
                const bool red=world.centre.light(l.junction,l.approach)==2;
                if (law::ran_red(d.last,now,a.stop,a.dir,a.half,l.bar.y,true,red)) {
                    wanted_crime(t.id,int(wt::Crime::RedLight),now.position());
                    d.next_red=W.clock+2.;
                }
            }
            if (d.speed.check(dt,glm::length(now.velocity),in_zone))
                wanted_crime(t.id,int(wt::Crime::Speeding),now.position());
            d.last=now;
        }
        for (size_t k=0;k<lights.size();++k) {
            const auto& l=lights[k];
            W.red[k]=l.kind!=2 && world.centre.light(l.junction,l.approach)==2;
        }
    });
    auto stars_of = [&](uint32_t id) { auto it = W.players.find(id); return it == W.players.end() ? 0 : it->second.stars; };
    auto clear_line = [&](glm::vec3 a, glm::vec3 b) { return sight_clear(a, b, 0.12f); };

    // ---- THE ARMED PEOPLE: who sees whom, who fires
    W.nav.phys = eng.physics_.get(); W.nav.views = &eng.npc_views_;
    if (!W.nav.ground) W.nav.ground = [this](float x, float z) { return eng.sys<CarGroundSys>().car_ground(x, z); };
    W.nav.tick();
    // (the navmesh when there is one - people/nav_glue.cpp, src/nav: paths round what stands, cover from its tiles; it asks
    //  W.nav itself where it has no tile. VIBE_NO_NAV=1: W.nav alone, as before)
    npc::NavQuery& Q = eng.sys<TownWorkSys>().nav_query() ? *eng.sys<TownWorkSys>().nav_query() : static_cast<npc::NavQuery&>(W.nav);
    std::unordered_map<uint32_t, bool>& seen_now = W.seen_now;
    seen_now.clear();
    // Public car parks, the visitor approach, and flights above the strip stay legal.
    if (globe::current().home) for (const Target& t : targets) {
        if (t.local && (eng.fly_mode_ || eng.sys<PilotSys>().pilot_flying() || eng.sys<CharterSys>().aboard())) continue;
        const int level = restricted_areas::stars(t.eye);
        if (!level) continue;
        auto& state = W.players[t.id];
        if (state.stars < level) {
            state.stars = level;
            state.traffic_only = false;
            state.unseen = state.decay = 0.f;
            W.report[t.id] = t.eye - glm::vec3(0.f,1.6f,0.f);
        }
        seen_now[t.id] = true;
    }
    W.routes.begin();
    W.squad.begin();
    W.ways_left = W.looks_left = 1;
    W.held.clear();
    for (size_t i = 0; i < W.armed.size(); ++i)
        if (W.armed[i].fighting && W.armed[i].brain.has_cover) W.held.push_back({ i, W.armed[i].brain.cover_at.pos });
    vibe::fn_part([&] {
    for (size_t i = 0; i < eng.npc_views_.size() && i < W.armed.size(); ++i) {
        const bool atDoor = hotel_cast::guard(int(i));
        if (i>=npc::kMaxViews && !atDoor) continue;
        const npc::View& v = eng.npc_views_[i];
        ArmedOne& A = W.armed[i];
        // (crouched behind cover - Mood::Hide - is the fight's own: npc::World::fight; the crowd's hiding is not)
        // (an officer busy at a scene - armed.h busy_officer - is one of them, but keeps his task until he is called)
        const bool at_task = ar::busy_officer(v);      // (in the fight already, his view may show the task a frame longer)
        const bool busy = !A.fighting && at_task;
        const bool over = v.act == npc::Act::Hop;      // (going over a rail, npc_hop.cpp: still after him, but he neither aims nor fires)
        const bool able = (armed_view(v) || at_task || over) && v.pose != npc::Pose::Sit && (v.act == npc::Act::None || over)
                          && npc::mood_of(v.mood) != npc::Mood::Flee && (A.fighting || npc::mood_of(v.mood) != npc::Mood::Hide);
        const bool soldier = is_soldier(v);
        const int unit=soldier ? eng.npc_->officer_car(int(i)) : -1;
        const auto crew=unit>=0 && size_t(unit)<eng.npc_views_.size() ?
            npc::response_of(eng.npc_views_[size_t(unit)].look) : npc::Response::Patrol;
        A.sight.tick(dt);
        const ar::Spec& sp = soldier ? ar::kSoldier : ar::kOfficer;
        const int from = soldier ? wt::kSoldierFireStars : wt::kOfficerFireStars;
        // (the nearest wanted player within his reach: in range to fire, twice that to go after him - THE FIGHT)
        const Target* tg = nullptr; float td = 1e9f;
        if (able)
            for (const Target& t : targets) {
                const int st = stars_of(t.id);
                if (st <= 0 || (soldier && W.players.at(t.id).police_only())) continue;
                if (crew!=npc::Response::Patrol && !wt::units_for(st,crew)) continue;
                const float d = glm::distance(t.chest, v.pos);
                if (d < td && d <= sp.range * 2.0f) { td = d; tg = &t; }
            }
        glm::vec3 eye = v.pos + glm::vec3(0.0f, 1.55f, 0.0f);
        if (const auto& b = A.brain; A.fighting && b.st == npc::combat::State::Fire && b.has_cover && b.up && b.aside) {      // (leaning out: he looks past the corner)
            const float l = glm::length(b.cover_at.step);
            if (l > 0.01f) eye += b.cover_at.step * (npc::combat::kLeanOut / l);
        }
        // ---- A BUSY OFFICER (armed.h busy_officer): his task goes on until he is called - a player he would fire at near
        //      him, or a shot near him (wanted_shot) - and then he drops it after his reaction time and joins the fight
        if (busy) {
            const bool called = A.called || (tg && stars_of(tg->id) >= from);
            A.called = false;
            const bool was = A.wake.on;
            if (!A.wake.tick(called, dt, A.rng)) continue;
            if (!was) {
                A.gun.alert = ar::kAlertS;                     // (he looks round for him now)
                if (tg && W.report.count(tg->id)) { A.heard = true; A.heard_at = W.report.at(tg->id); }
                if (lg()) log::infof("[wanted] officer %zu drops his task at the scene and joins the fight", i);
            }
            if (!called && !(tg && stars_of(tg->id) >= from)) { A.wake.reset(); A.heard = false; continue; }      // (nobody to fight after all: his task goes on)
        } else if (!A.fighting) A.wake.reset();
        // ---- SIGHT: in his view, and a clear line to the target's head or chest - through a fence's mesh (sight_clear) -
        //      looked at 4 times a second, a clear look remembered kSightMemoryS (armed.h Sight)
        bool sees = false;
        if (tg) {
            if (A.los_for != tg->id) { A.los_for = tg->id; A.los_t = 0.0f; A.sight.forget(); }
            if (ar::in_view(sp, eye, v.yaw, tg->chest, A.gun.alert > 0.0f)) {
                A.los_t -= dt;
                if (A.los_t <= 0.0f) {
                    A.los_t = 0.25f;
                    A.sight.looked(shown(eye, tg->eye, tg->chest, tg->in_car) != 0);
                }
                sees = A.sight.seen();
            }
            if (sees) { seen_now[tg->id] = true; W.spot(tg->id, tg->eye - glm::vec3(0.0f, 1.6f, 0.0f), tg->vel); }
        }
        const bool hostile = tg && stars_of(tg->id) >= from;
        // ---- AN OFFICER'S DUTY (npc/officer_duty.h, 2026-12-13; the owner: officers "are not shooting or doing anything"):
        //      below the level officers fire from he does not just walk up and stand - within 16 m his pistol is out and on
        //      the player, he calls, comes the last metres at a walk and holds him there (the arrest's clock ends it); from that
        //      level the fight has him, the pistol out. Nobody wanted: back in its holster. What the pistol is (in his hands or
        //      holstered) is Item::Pistol in his view - every machine draws it from that.
        const bool cop = !soldier && v.kind == npc::Kind::Person && !v.hidden && npc::is_police(v.look) && v.car == npc::kNoCar && !busy;
        if (A.reload > 0.0f) A.reload -= dt;
        if (cop) {
            npc::duty::In di;
            di.stars = tg ? stars_of(tg->id) : 0; di.fire_from = from; di.sees = sees;
            // (officer_duty.h's distances are flat, as the arrest's clock's: chest to feet read 2.55 m at the 2.2 m he stops at and
            //  3.0 m with a kerb between - over kArrestM, so he never said "under arrest" before the bust. A height apart beyond
            //  a step's still counts: a floor above is not at arm's length.)
            di.dist = tg ? std::hypot(glm::distance(glm::vec2(tg->chest.x, tg->chest.z), glm::vec2(v.pos.x, v.pos.z)), std::max(0.0f, std::abs(tg->chest.y - 1.2f - v.pos.y) - 0.6f)) : td;
            if (tg) { di.speed = glm::length(glm::vec2(tg->vel.x, tg->vel.z)); di.can_arrest = !tg->in_car || (tg->local && di.speed < npc::duty::kStillV); }
            const npc::duty::Do was = A.duty.st;
            npc::duty::Out du = A.duty.tick(di, dt);
            glm::vec3 aim_at = tg ? tg->chest : glm::vec3(0.0f);
            // (AN ARREST UNDER WAY, systems/arrest.h: he who puts the cuffs on holsters his pistol first, the others keep theirs on the man till he has them on)
            bool contact = false;
            if (const ArrestSys::Held* h = eng.sys<ArrestSys>().held.empty() || di.stars > 0 ? nullptr : eng.sys<ArrestSys>().of_officer(int(i), v.pos, eng.npc_->officer_car(int(i)), contact)) {
                du.gun_out = du.aim = !h->sc.done && !(contact && h->sc.holsters());
                aim_at = h->feet + glm::vec3(0.0f, 1.25f, 0.0f);
            }
            if (du.gun_out != A.drawn || (du.gun_out && !ar::gun_in_hands(v.item))) { if (eng.npc_->officer_gun(int(i), du.gun_out)) A.drawn = du.gun_out; }
            if (du.aim && !over && (tg || aim_at != glm::vec3(0.0f)) && v.pose != npc::Pose::Run) { W.aim_until[i] = std::max(W.aim_until[i], float(W.clock) + 0.3f); W.aim_at[i] = aim_at; }
            if (tg && du.call) police_voice::note(police_voice::Note::Call, glm::vec3(tg->in_car ? 1.0f : 0.0f, 0.0f, 0.0f), uint32_t(i));      // (POLICE VOICES: his challenge, his "you're under arrest")
            if (tg && du.arrest_call) police_voice::note(police_voice::Note::ArrestCall, v.pos, uint32_t(i));
            if (tg && tg->local) {
                if (du.call) hud_notice(tg->in_car ? "POLICE! STOP THE CAR!" : "POLICE! STAND STILL!", 2.5f);
                if (du.arrest_call) hud_notice("DON'T MOVE - YOU ARE UNDER ARREST", 2.5f);
            }
            if (lg() && du.what != was) log::infof("[wanted] officer %zu: duty %s -> %s (%.1f m, %d star(s), sees %d, pistol %s)", i, npc::duty::name(was), npc::duty::name(du.what), double(tg ? td : -1.0f), di.stars, int(sees), du.gun_out ? "out" : "holstered");
        } else if (A.duty.st != npc::duty::Do::Idle || A.drawn) {
            // (in his car again, busy, gone. The car's step puts the pistol away for one who gets in; one who goes back to his
            //  task at a scene kept it in his hands - notes and pointing with a pistol - until told here: 2026-12-13)
            if (A.drawn && !A.fighting) eng.npc_->officer_gun(int(i), false);
            A.duty = npc::duty::Duty(); A.drawn = false;
        }
        // ---- THE FIGHT (npc/combat_ai.h): where he goes, whether he may fire now
        npc::combat::Sense se;
        se.hostile = able && hostile;
        se.mobile_officer=cop; se.run_fire = true; se.soldier = soldier;
        if (const auto s = tg ? W.shot_at.find(tg->id) : W.shot_at.end(); s != W.shot_at.end()) se.quiet = float(W.clock - s->second);
        A.fired += dt;
        if (tg && A.fighting) {
            const glm::vec3 at = sees || !A.brain.known ? tg->eye - glm::vec3(0.0f, 1.6f, 0.0f) : A.brain.last;
            se.team = W.squad.look(int(i), tg->id, v.pos, &at);
            // (room only where he can walk; else the other one steps aside)
            if (glm::dot(se.team.room, se.team.room) > 0.0f && !Q.raycast_walkable(v.pos, v.pos + 1.3f * se.team.room)) se.team.room = glm::vec3(0.0f);
        }
        // (ON THE RADIO: another further off, or a car, has had him in sight for a moment - kRadioS to say it: he knows where)
        if (tg && A.fighting && !sees && !se.team.told)
            if (const auto s = W.seen_at.find(tg->id); s != W.seen_at.end() && W.clock - s->second.at < 0.5 && W.clock - s->second.since > double(npc::combat::kRadioS)) { se.team.told = true; se.team.told_at = s->second.pos; }
        se.sees = sees; se.me = v.pos; se.range = sp.range;
        if (tg) se.target = tg->eye - glm::vec3(0.0f, 1.6f, 0.0f);
        se.heard = A.heard; se.heard_at = A.heard_at; A.heard = false;
        if (tg && A.brain.has_cover && A.brain.in_cover(v.pos) && (A.cov_t -= dt) <= 0.0f) {      // (is his cover still between them?)
            A.cov_t = 0.25f;
            // Check the resting spot even while stepping out. Cars are dynamic
            // and absent from the static sight query.
            const auto& c = A.brain.cover_at;
            if (c.vehicle >= npc::kCoverPlayersCar) {
                const size_t id = size_t(c.vehicle - npc::kCoverPlayersCar);
                const glm::vec3 to = tg->eye - c.pos;
                const bool there = c.vehicle >= npc::kCoverParkedCar || (id < eng.jeep_all_.size() && eng.jeep_all_[id]->loaded && glm::distance(glm::vec3(eng.jeep_all_[id]->st.body[3]), c.pos) < 4.5f);
                A.covered = there && npc::covers(c, glm::normalize(glm::vec2(to.x, to.z)));
            } else if (c.vehicle >= 0) {
                const size_t id = size_t(c.vehicle);
                A.covered = id < eng.npc_views_.size() && !eng.npc_views_[id].hidden &&
                    std::abs(eng.npc_views_[id].speed) < 0.5f && glm::distance(eng.npc_views_[id].pos, c.pos) < 4.5f &&
                    npc::covers(c, glm::normalize(glm::vec2(tg->eye.x - c.pos.x, tg->eye.z - c.pos.z)));
            } else A.covered = !Q.line_clear(tg->eye, c.pos + glm::vec3(0.0f, c.low ? 0.6f : 1.4f, 0.0f));
        }
        se.covered = A.covered;
        // ---- HE IS LOST: the hiding places round where he was seen last, one for each who searches (npc/tactics.h SearchBoard)
        if (tg && A.fighting && !sees && (A.brain.st == npc::combat::State::Search || (A.brain.st == npc::combat::State::Fire && A.brain.unseen > npc::combat::kLostS - 0.5f))) vibe::fn_part([&] {
            const auto s = W.seen_at.find(tg->id);
            if (s == W.seen_at.end() || W.clock - s->second.at < 1.5) return;
            npc::combat::SearchBoard& B = W.boards[tg->id];
            if (B.began != s->second.at) B.trail(s->second.pos, s->second.vel, s->second.at);
            if (W.looks_left > 0 && B.wants_places(W.clock)) {
                --W.looks_left;
                const float r = B.reach(W.clock);
                W.covers.clear();
                eng.sys<TownWorkSys>().cover_spots(B.last, r, W.covers);
                B.add(W.covers, r, [&](glm::vec3 p) { return !Q.line_clear(eye, p + glm::vec3(0.0f, 0.7f, 0.0f)); });
                if (lg()) log::infof("[wanted] search for player %u: %zu place(s) to hide within %.0f m of (%.1f, %.1f), %d not looked into", tg->id, B.places.size(), double(r), double(B.last.x), double(B.last.z), B.open());
            }
            if ((A.look_t -= dt) <= 0.0f) {
                A.look_t = 0.2f;
                B.look(int(i), v.pos, glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), [&](glm::vec3 a, glm::vec3 b) { return Q.line_clear(a, b); });
            }
            if (const int k = B.next(int(i), v.pos, W.clock); k >= 0) {
                se.look = true; se.look_face = B.places[size_t(k)].at; se.look_at = npc::combat::look_from(B.places[size_t(k)], v.pos);
            }
        });
        // The two hotel posts are rendered locally. They have no navigation agent to move.
        npc::combat::Order od = atDoor ? npc::combat::Order{} : A.brain.tick(se, dt);
        if (od.looked && tg) W.boards[tg->id].done(int(i));
        if (A.brain.calls_help) {      // (hurt, and alone: one unit more than his level has, for a while)
            A.brain.calls_help = false;
            if (tg) {
                W.help[tg->id] = W.clock + 45.0;
                const int car = eng.npc_->officer_car(int(i));
                centre().help(car, soldier ? npc::Response::MilitaryPolice : npc::Response::Patrol, v.pos);
                log::infof("[wanted] %s %zu is hurt and alone: he falls back and calls for help", soldier ? "soldier" : "officer", i);
            }
        }
        if (od.want_cover) {
            W.covers.clear();
            eng.sys<TownWorkSys>().cover_spots(v.pos, npc::combat::kCoverRadius, W.covers);
            if (!eng.sys<TownWorkSys>().nav_query()) Q.cover_candidates(v.pos, npc::combat::kCoverRadius, W.covers);
            // (only a cover he can see the player from when he is up: combat_ai.h pick_cover_seen - the eye over it, through a fence)
            const glm::vec3 seen_at = tg ? tg->chest : se.target + glm::vec3(0.0f, 1.2f, 0.0f);
            std::erase_if(W.covers,[&](const npc::CoverPoint& c) {
                for (const auto& [who, at] : W.held) if (who != i && glm::dot(at - c.pos, at - c.pos) < 4.0f) return true;
                return A.brain.was_at(c.pos) || (cop && !W.routes.available(c.pos));
            });
            glm::vec3 step(0.0f); float top = 1.0f; bool over = true;
            const int k = npc::combat::pick_cover_seen(W.covers, v.pos, se.target, sp.range, A.brain.flank, A.brain.avoid(),
                [&](const npc::CoverPoint& c) {
                    namespace cb = npc::combat;
                    const glm::vec3 eye = c.pos + glm::vec3(0.0f, 1.55f, 0.0f);
                    const glm::vec3 low(0.0f, cb::eye_of(cb::Stance::LowLeft), 0.0f);
                    // (out past a corner: his feet take `way`, the lean adds the rest)
                    const auto leans_out = [&](glm::vec3 way, glm::vec3 up) {
                        return clear_line(c.pos + way + glm::normalize(way) * cb::kLeanOut + up, seen_at) && Q.line_clear(c.pos + glm::vec3(0.0f, 0.5f, 0.0f), c.pos + way + glm::vec3(0.0f, 0.5f, 0.0f));
                    };
                    step = glm::vec3(0.0f); top = c.top; over = false;
                    if (c.vehicle >= 0) {      // (cars are not in the sight lines: what else stands in the way of each)
                        over = c.over && clear_line(c.pos + glm::vec3(0.0f, cb::eye_of(cb::over(c.top)), 0.0f), seen_at);
                        if (leans_out(c.step, low)) step = c.step;
                        return over || glm::dot(step, step) > 0.0f;
                    }
                    if (c.low) {      // (a wall, a planter: how far he must rise to see over it, and whether it ends beside him)
                        for (float h : { 1.0f, 1.2f, 1.45f }) if (clear_line(c.pos + glm::vec3(0.0f, cb::eye_of(cb::over(h)), 0.0f), seen_at)) { top = h; over = true; break; }
                        const glm::vec3 side(-c.normal.z, 0.0f, c.normal.x);
                        for (float d : { 0.6f, -0.6f })
                            if (glm::dot(step, step) == 0.0f && leans_out(d * side, low) && Q.raycast_walkable(c.pos, c.pos + d * side)) step = d * side;
                        return over || glm::dot(step, step) > 0.0f;
                    }
                    // A doorway or a corner needs two distinct poses, with a
                    // clear, short walk between them. Never peek through a wall.
                    if (clear_line(eye, seen_at)) return false;
                    const glm::vec3 side(-c.normal.z, 0.0f, c.normal.x);
                    for (float d : {0.60f, -0.60f, 0.85f, -0.85f}) {
                        const glm::vec3 offset = d * side;
                        if (leans_out(offset, glm::vec3(0.0f, 1.55f, 0.0f)) && Q.raycast_walkable(c.pos, c.pos + offset)) {
                            step = offset;
                            return true;
                        }
                    }
                    return false;
                }, se.team.side, A.brain.closer, A.brain.back);
            if (k >= 0) { W.covers[size_t(k)].step = step; W.covers[size_t(k)].top = top; W.covers[size_t(k)].over = over; }
            A.brain.cover(k >= 0 ? &W.covers[size_t(k)] : nullptr);
            if (k >= 0) W.held.push_back({ i, W.covers[size_t(k)].pos });
            A.covered = true; A.cov_t = 0.0f;
            if (lg()) log::infof("[wanted] %s %zu: %zu cover place(s) round him, %s%s%s; %d with him, %d firing, %d running", soldier ? "soldier" : "officer", i, W.covers.size(), k < 0 ? "none: fights where he stands" : W.covers[size_t(k)].round > 0.0f ? "takes a tree" : W.covers[size_t(k)].vehicle >= 0 ? "takes a car" : "takes one", A.brain.flank ? " (a flank)" : "", A.brain.closer ? " (closer)" : "", se.team.mates, se.team.covering, se.team.running);
            od = A.brain.tick(se, 0.0f);
        }
        if (cop) {
            if (A.brain.has_cover) W.routes.goals.push_back(A.brain.cover_at.pos);
            A.motion.update(od,se,A.brain.in_cover(v.pos),uint32_t(i),dt,W.routes,
                [&](glm::vec3 from,glm::vec3 to) { return Q.raycast_walkable(from,to); },tg ? tg->id : 0u);
        } else A.motion={};
        // VIBE_TEST_DASH=<frame>,<metres>,<x>,<z>: from that frame on every officer in the fight runs to and fro between two places that far
        // apart, across the player's view of (x, z), the next one 5 m behind; at each end he is down, comes up (over his cover, round its
        // left, its right, standing: by turns), goes down again (to film how he runs, stops, kneels and rises). Of each four ways the
        // third he walks, aiming and firing, the fourth he runs at the player, firing.
        static const char* dash = std::getenv("VIBE_TEST_DASH");
        static float dash_m = 8.0f, dash_x = 0.0f, dash_z = 0.0f; static int dash_from = -1;
        if (dash && dash_from < 0) std::sscanf(dash, "%d,%f,%f,%f", &dash_from, &dash_m, &dash_x, &dash_z);
        if (dash && cop && od.fight && int(eng.frame_number_) >= dash_from) vibe::fn_part([&] {
            namespace cb = npc::combat;
            struct Run { size_t who; int leg = 0; float there = 0.0f; };
            static std::vector<Run> runs;
            size_t n = 0;
            while (n < runs.size() && runs[n].who != i) ++n;
            if (n == runs.size()) runs.push_back({ i });
            Run& r = runs[n];
            const glm::vec2 mid(dash_x, dash_z), to_me = glm::normalize(glm::vec2(eng.player_.position.x, eng.player_.position.z) - mid), side(-to_me.y, to_me.x);
            static const glm::vec2 kTo[4] = { { -0.5f, 0.0f }, { 0.5f, 0.0f }, { -0.5f, 0.0f }, { 0.15f, 0.95f } };      // (across, toward the player)
            const glm::vec2 at = mid - to_me * (5.0f * float(n)) + (side * kTo[r.leg & 3].x + to_me * kTo[r.leg & 3].y) * dash_m;
            od.go = glm::vec3(at.x, v.pos.y, at.y); od.sidestep = false; od.may_fire = od.blind = false; od.speed = cb::kSprintV;
            od.move = glm::distance(at, glm::vec2(v.pos.x, v.pos.z)) > 0.3f && r.there <= 0.0f;
            const bool walks = (r.leg & 3) == 2;
            if (r.leg & 2 && od.move) { od.speed = walks ? cb::kWalkV : cb::kRunV; od.may_fire = true; }
            od.face = eng.player_.position;
            const cb::Stance by_turn[4] = { cb::Stance::Over, cb::Stance::LowLeft, cb::Stance::LowRight, cb::Stance::None };
            od.stance = walks && od.move ? cb::Stance::None : by_turn[r.leg & 3]; od.crouch = !(walks && od.move);
            if (!od.move) {
                r.there += dt;
                const bool up = r.there > 1.2f && r.there < 2.7f;
                od.crouch = !up;
                od.may_fire = up;
                if (r.there > 3.5f) { ++r.leg; r.there = 0.0f; }
            }
            A.path.clear(); A.path_req = 0; A.path_goal = od.go; A.path_i = 0;
        });
        vibe::fn_part([&] {
        if (od.fight) {
            if (A.holding) { eng.npc_->hold(int(i), false); A.holding = false; }
            glm::vec3 to = v.pos;
            if (od.move) {
                // (the way: asked of the nav query when the goal moved, followed point by point; straight on meanwhile)
                // Short open-area legs were already checked for walkability.
                if (A.motion.moving || od.sidestep) {
                    A.path_goal=glm::vec3(1e9f);
                    A.path.clear();
                    A.path_req=0;
                } else if (!A.rounding && glm::distance(od.go, A.path_goal) > 1.5f) {
                    // (THE WAY THAT IS SEEN LEAST - npc/tactics.h pick_way: behind what stands there, not across the open. One of them a
                    //  frame thinks; who finds none that way asks the navigation.)
                    const bool thinks = tg && npc::combat::flat_dist(v.pos, od.go) > 5.0f;
                    if (thinks && W.ways_left <= 0 && A.way_wait < 0.2f) A.way_wait += dt;
                    else {
                        A.way_wait = 0.0f; A.path_goal = od.go; A.path.clear(); A.path_req = 0; A.path_i = 0;
                        if (thinks && W.ways_left > 0) {
                            --W.ways_left;
                            W.blocks.clear();
                            eng.sys<TownWorkSys>().standing_cars(0.5f * (v.pos + od.go), 0.5f * npc::combat::flat_dist(v.pos, od.go) + 20.0f, W.blocks);
                            npc::combat::WithBlocks N(Q, W.blocks);
                            npc::combat::Way w = npc::combat::pick_way(v.pos, od.go, sees ? tg->eye : A.brain.last + glm::vec3(0.0f, 1.55f, 0.0f), N, W.nav.ground);
                            if (w.ok) { A.path = std::move(w.p); A.path_i = 1; }
                            if (lg()) log::infof("[wanted] %s %zu: way (%.1f, %.1f) to (%.1f, %.1f): %.0f m over %zu point(s), %.0f m of it in his sight%s", soldier ? "soldier" : "officer", i, double(v.pos.x), double(v.pos.z), double(od.go.x), double(od.go.z), double(w.length), A.path.size(), double(w.open), w.ok ? "" : " - none found, the navigation's");
                        }
                        if (A.path.empty()) A.path_req = Q.request_path(v.pos, od.go, 0.35f);
                    }
                }
                if (A.path_req && Q.path_ready(A.path_req, A.path)) { A.path_req = 0; A.path_i = A.path.size() > 1 ? 1 : 0; }
                while (A.path_i + 1 < A.path.size() && glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(A.path[A.path_i].x, A.path[A.path_i].z)) < 0.8f) ++A.path_i;
                to = !od.sidestep && A.path_i < A.path.size() ? A.path[A.path_i] : od.go;
                // (AN OFFICER'S OWN CAR IN THE WAY - npc/officer_duty.h way_round_box: round its nearer end, not on the spot against it)
                A.rounding = false;
                if (cop) {
                    const int car = eng.npc_->officer_car(int(i));
                    if (car >= 0 && size_t(car) < eng.npc_views_.size() && !eng.npc_views_[size_t(car)].hidden) {
                        const npc::View& cv = eng.npc_views_[size_t(car)];
                        const auto& ck = npc::kCarKind[npc::car_kind(cv.look)];
                        glm::vec3 via;
                        if (glm::distance(cv.pos, v.pos) < 12.0f) {
                            // Stay on the same local route until reaching the car.
                            // Resuming an older nav path at the bumper can turn
                            // the officer back towards the door he just left.
                            if (A.brain.has_cover && A.brain.cover_at.vehicle == car && npc::combat::flat_dist(od.go, A.brain.cover_at.pos) < 3.0f) to = od.go;      // (on his way to it - not when he runs elsewhere past it)
                            if (npc::duty::way_round_box(v.pos, od.go, cv.pos, cv.yaw, ck.half_l - 0.05f, ck.half_w - 0.12f, via)) {
                                // (the way he had was made from where he was: past the corner it led him back, and he went to and fro
                                //  between the two every picture, half a metre a second. From here a new one.)
                                to = via; A.rounding = true;
                                A.path.clear(); A.path_req = 0; A.path_i = 0; A.path_goal = glm::vec3(1e9f);
                            }
                            if (lg() && A.stuck_t > 1.15f)
                                log::infof("[wanted] path officer %zu: car %.1f %.1f yaw %.2f via %.1f %.1f goal %.1f %.1f",
                                    i, cv.pos.x, cv.pos.z, cv.yaw, to.x, to.z, od.go.x, od.go.z);
                        }
                    }
                }
                // (BARRED: told to move and a second on the spot - combat_ai.h Brain::blocked: he fights from here)
                if (glm::distance(v.pos, A.stuck_at) > 0.4f) { A.stuck_at = v.pos; A.stuck_t = 0.0f; }
                else A.stuck_t += dt;
                if (glm::distance(v.pos, A.dodged_at) > 4.0f) A.dodges = 0;
                if ((A.dodge_t -= dt) > 0.0f) to = A.dodge;
                else if (A.stuck_t > 0.6f && A.dodges < 4 && !A.rounding && !od.sidestep) {
                    glm::vec2 d(to.x - v.pos.x, to.z - v.pos.z);
                    if (const float l = glm::length(d); l > 0.9f) {
                        d /= l;
                        const float side = (A.dodges & 1) == (int(i) & 1) ? 1.0f : -1.0f, wide = A.dodges < 2 ? 0.9f : 1.7f;
                        if (!A.dodges) A.dodged_at = v.pos;
                        ++A.dodges; A.stuck_t = 0.0f;
                        A.dodge = v.pos + glm::vec3(-d.y * side - 0.25f * d.x, 0.0f, d.x * side - 0.25f * d.y) * wide; A.dodge_t = 0.35f + wide / std::max(od.speed, 1.0f);
                        to = A.dodge;
                        if (lg()) log::infof("[wanted] %s %zu steps aside at (%.1f, %.1f): something in his way", soldier ? "soldier" : "officer", i, double(v.pos.x), double(v.pos.z));
                    }
                }
                if (A.stuck_t > 1.2f) {
                    A.stuck_t = 0.0f; A.brain.blocked(cop); A.motion.blocked(); A.path_goal = glm::vec3(1e9f);
                    if (tg && A.brain.st == npc::combat::State::Search) if (const auto b = W.boards.find(tg->id); b != W.boards.end()) b->second.give_up(int(i));
                    if (lg()) log::infof("[wanted] %s %zu is barred on his way at (%.1f, %.1f)", soldier ? "soldier" : "officer", i, double(v.pos.x), double(v.pos.z));
                }
            } else { A.path_goal = glm::vec3(1e9f); A.path.clear(); A.path_req = 0; A.stuck_at = glm::vec3(1e9f); A.stuck_t = 0.0f; }
            A.last_to = to;
            if (eng.npc_->fight(int(i), true, to, od.move ? od.speed : 0.0f, od.crouch, od.face, uint8_t(od.stance),
                                 od.move && glm::distance(glm::vec2(to.x, to.z), glm::vec2(od.go.x, od.go.z)) > 0.4f) && !A.fighting) {
                A.fighting = true;
                if (lg()) log::infof("[wanted] %s %zu joins the fight", soldier ? "soldier" : "officer", i);
            }
        } else if (A.fighting) {
            eng.npc_->fight(int(i), false);
            A.fighting = false; A.path.clear(); A.path_req = 0; A.path_goal = glm::vec3(1e9f);
            if (lg()) log::infof("[wanted] %s %zu leaves the fight", soldier ? "soldier" : "officer", i);
        }
        });
        // (THE TRACE of every officer on foot near a wanted player, once a second: what he is, what he knows, what he does)
        if (lg() && (soldier || npc::is_police(v.look)) && glm::distance(v.pos, eng.player_.position) < 150.0f && !v.hidden && v.kind == npc::Kind::Person && (A.trace_t -= dt) <= 0.0f) {
            A.trace_t = 1.0f;
            log::infof("[wanted] trace %s %zu: at (%.1f, %.1f) pose %d act %d mood %d item %d car %d | armed %d able %d target %d (%.1f m, %d star) sees %d hostile %d | brain %s fighting %d move %d may_fire %d | aim %d | to %.1f %.1f goal %.1f %.1f stance %d",
                       soldier ? "soldier" : "officer", i, double(v.pos.x), double(v.pos.z), int(v.pose), int(v.act), int(npc::mood_of(v.mood)), int(v.item & 15), int(v.car), int(armed_view(v)), int(able), tg ? 1 : 0, double(tg ? td : -1.0f), tg ? stars_of(tg->id) : 0, int(sees), int(hostile),
                       npc::combat::state_name(od.st), int(A.fighting), int(od.move), int(od.may_fire), int(W.aim_until[i] >= float(W.clock)), double(A.last_to.x), double(A.last_to.z), double(od.go.x), double(od.go.z), int(od.stance));
        }
        if (lg() && A.fighting && od.st != A.last_st) { log::infof("[wanted] %s %zu: %s", soldier ? "soldier" : "officer", i, npc::combat::state_name(od.st)); }
        if (lg() && A.fighting && se.team.part != A.last_part) { log::infof("[wanted] %s %zu: his part: %s", soldier ? "soldier" : "officer", i, npc::combat::part_name(se.team.part)); A.last_part = se.team.part; }
        A.last_st = od.st;
        const auto& wound = atDoor ? solstice::room().cast.at(int(i)).injury : eng.npc_injury_[i];
        const bool crawling = wound.person(v.id,v.look) && wound.gait.low > .1f;
        if (tg && A.fighting) W.squad.post({ int(i), tg->id, v.pos, sees, (sees || od.suppress) && A.fired < npc::combat::kFiringS, od.move && !od.sidestep, sees ? se.target : A.brain.known ? A.brain.last : se.target, wound.person(v.id, v.look) ? std::min(1.0f, float(wound.damage) / 100.0f) : 0.0f, A.brain.unseen });
        const bool fire = A.gun.tick(sp, dt, !crawling && !over && (sees || (tg && (od.blind || od.suppress))) && hostile && (!A.fighting || od.may_fire) && A.reload <= 0.0f, A.rng);
        if (fire && !soldier && A.mag + 1 >= kPistolMag) { if (W.reload_until.size() < size_t(hotel_cast::limit)) W.reload_until.assign(size_t(hotel_cast::limit), -1.0f); W.reload_until[i] = float(W.clock) + kReloadS; }      // (the body's reload motion)
        if (fire && !soldier && ++A.mag >= kPistolMag) { A.mag = 0; A.reload = kReloadS; { glm::vec3 mp, md; if (eng.sys<NpcsSys>().npc_muzzle(uint32_t(i), mp, md)) gunfx_reload_begin(uint32_t(i) + 1u, mp - md * 0.14f - glm::vec3(0.0f, 0.07f, 0.0f), glm::vec3(0.0f), kReloadS, gunfx::Gun::Pistol, std::max(eng.sample_terrain_height(mp.x, mp.z), mp.y - 1.8f), false); } police_voice::note(police_voice::Note::Reload, v.pos, uint32_t(i)); if (lg()) log::infof("[wanted] officer %zu reloads", i); }      // (an officer's magazine: a pause, no shot)
        if (sees && hostile) {
            if (!over && (!A.fighting || !od.move || od.sidestep || od.may_fire)) { W.aim_until[i] = float(W.clock) + kAimShow; W.aim_at[i] = tg->chest; }      // (his body faces the target; running from it: the way he runs)
            else W.aim_until[i] = -1.0f;
            A.held = kHoldFor;
            // (out of the fight - it has nobody now -: a soldier stands and turns to him; an officer on the hunt is turned by his own step: police_chase)
            if (!A.fighting) {
                if (soldier && !atDoor && !A.holding && eng.npc_->hold(int(i), true, tg->eye)) A.holding = true;
                else if (A.holding) eng.npc_->hold(int(i), true, tg->eye);
            }
        } else if (A.holding && (A.held -= dt) <= 0.0f) { eng.npc_->hold(int(i), false); A.holding = false; }
        if (od.blind && tg && hostile) { W.aim_until[i] = float(W.clock) + 0.25f; W.aim_at[i] = tg->chest; }      // (only the gun is up: it points where he knows him)
        if (od.ready && !sees && tg && hostile) { W.aim_until[i] = float(W.clock) + 0.25f; W.aim_at[i] = od.face + glm::vec3(0.0f, 1.15f, 0.0f); }      // (he expects him there)
        if (!fire || !tg) continue;
        A.fired = 0.0f;
        // ---- a shot: hit or miss, the tracer, the sound, the flash; the others told
        const float speed = glm::length(glm::vec2(tg->vel.x, tg->vel.z));
        bool hit = A.rng.next() < ar::hit_chance(sp, td, speed, tg->in_car, A.gun.seen) * (A.fighting ? od.aim_k : 1.0f);      // (suppressed: worse - combat_ai.h)
        MpAvatar* body = nullptr;
        for (MpAvatar& a : eng.npc_bodies_) if (a.id == uint32_t(i) + 1u && a.present) body = &a;
        const glm::vec3 fwd(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
        glm::vec3 o = (body && body->drawn) ? body->eye : eye + fwd * 0.3f;
        if (glm::vec3 mp, md; od.blind && eng.sys<NpcsSys>().npc_muzzle(uint32_t(i), mp, md)) o = mp;      // (from his gun: his eye is behind the car)
        const int shows = shown(o, tg->eye, tg->chest, tg->in_car);      // (armed.h: his cover stops it)
        const bool at_cover = shows == 0 && !od.suppress;
        if (hit && ar::shown_k(shows) < 1.0f) hit = A.rng.next() < ar::shown_k(shows);
        glm::vec3 d = ar::shot_dir(o, ar::shown_at(shows, tg->eye, tg->chest), hit || at_cover, A.rng);
        if (od.suppress) {      // (at the place where he was, over what he is behind: nobody is seen, nobody is hit)
            hit = false;
            const glm::vec3 to = od.face + glm::vec3(1.6f * (A.rng.next() - 0.5f), 1.05f + 0.7f * A.rng.next(), 1.6f * (A.rng.next() - 0.5f));
            d = glm::normalize(to - o + glm::vec3(1e-5f, 0.0f, 0.0f));
            if (!Q.line_clear(o, o + d * std::min(4.0f, glm::distance(o, to)))) continue;      // (not into the wall before him)
        }
        ++W.shots; W.hits += hit ? 1 : 0;
        // (the others armed near him hear it: they look all round - a guard with his back to the road turns)
        for (size_t j = 0; j < eng.npc_views_.size() && j < W.armed.size(); ++j)
            if (j != i && armed_view(eng.npc_views_[j]) && glm::distance(eng.npc_views_[j].pos, v.pos) < 80.0f) W.armed[j].gun.alert = ar::kAlertS;
        W.firing = true;
        eng.mp_->remote_shot = true;
        if (body && body->animator && body->drawn) eng.shot_weapon_offset_ = &body->fire_offset;
        const gunfx::Gun gun_kind = body && body->pistol ? gunfx::Gun::Pistol : (size_t(i) < eng.npc_views_.size() && is_soldier(eng.npc_views_[size_t(i)]) ? gunfx::Gun::Soldier : gunfx::Gun::Rifle);      // (a soldier's rifle has its own flash: gun_fx.h)
        gunfx_next_shooter(gun_kind, uint32_t(i));      // (his tracer cadence, his gun: gun_fx.cpp)
        eng.sys<CombatSys>().fire_projectile(o, d, true);
        eng.shot_weapon_offset_ = nullptr;
        eng.mp_->remote_shot = false;
        W.firing = false;
        { glm::vec3 mp, md; if (!eng.sys<NpcsSys>().npc_muzzle(uint32_t(i), mp, md)) muzzle_of(body, eng.held_muzzle(true), o, d, mp, md); add_flash(mp, md, gun_kind, std::max(eng.sample_terrain_height(mp.x, mp.z), mp.y - 1.8f)); }      // (the drawn gun's tip: npc_world.cpp npc_muzzle)
        if (eng.audio_) eng.sys<CombatSys>().play_rifle_shot(o, false, cop);      // (the layers by distance: player/gun_audio.cpp)
        if (body) { body->muzzle_t = kMuzzleFlashDuration; body->recoil_t = kRecoilDuration; }
        if (eng.net_) {
            net::Event e{}; e.kind = net::Event::NpcFire; e.from = self; e.to = uint32_t(i);
            e.a[0] = o.x; e.a[1] = o.y; e.a[2] = o.z; e.b[0] = d.x; e.b[1] = d.y; e.b[2] = d.z; e.v = hit ? 1.0f : 0.0f;
            // (protocol 60: + 2 - it was his magazine's last round: the clients' bodies of him reload as the host's does)
            if (i < W.reload_until.size() && W.reload_until[i] >= float(W.clock) + kReloadS - 0.01f) e.v += 2.0f;
            eng.net_->send_event(e);
        }
        if (lg()) log::infof("[wanted] %s %zu fires at player %u, %.0f m: %s", soldier ? "soldier" : "officer", i, tg->id, double(td), hit ? "HIT" : od.suppress ? "where he was" : at_cover ? "his cover" : "miss");
        if (!hit) continue;
        if (tg->local) wanted_player_hit(sp.damage, o, d);
        else if (eng.net_) {
            net::Event h{}; h.kind = net::Event::Hit; h.from = tg->id; h.to = tg->id;      // (his own machine hurts him; from = himself: nobody's kill - sharks.cpp does the same)
            h.a[0] = tg->chest.x; h.a[1] = tg->chest.y; h.a[2] = tg->chest.z; h.b[0] = d.x; h.b[1] = d.y; h.b[2] = d.z;
            h.v = glm::clamp(sp.damage, 1.0f, net::kMaxHitDamage);
            eng.net_->send_event(h);
        }
    }
    });

    // ---- THE HUNT, five times a second: the police cars that hunt, seen by them, arrests
    // (its clocks - the arrest, a unit held in traffic, the next car added, a unit's speed - count the time that really
    //  passed since the last tick: with a fixed 0.2 s they ran slow by a frame a tick, an arrest at 30 fps took a sixth longer)
    W.hunt_t -= dt; W.hunt_acc += dt;
    const bool hunt_now = W.hunt_t <= 0.0f;
    const float hdt = std::clamp(W.hunt_acc, 0.01f, 1.0f);
    if (hunt_now) {
        W.hunt_t = 0.2f; W.hunt_acc = 0.0f;
        W.add_t -= hdt;  // once per dispatch tick, shared by all players
        // (seen by a police car: near, with a clear line - it is the officers' eyes too while they sit in it)
        for (const Target& t : targets)
            for (const auto& u : pu)
                if (!u.dead && u.state != 2 && glm::distance(u.pos, t.eye) < kCarSees && sight_clear(u.pos + glm::vec3(0.0f, 1.3f, 0.0f), t.eye, 0.12f)) { seen_now[t.id] = true; break; }
        // A short visual sweep per pass. The aircrew cannot follow a
        // hidden player or keep the pursuit alive through a roof.
        if (eng.spacejet_ && W.air.active)
            for (const Target& t : targets) {
                if (t.id!=W.air.player || stars_of(t.id)<wt::kFighterStars || seen_now.count(t.id)) continue;
                for (const auto& f : eng.spacejet_->flights) {
                    if (f.dead || f.destroying || !game::support::can_spot(f.pos,f.fwd,t.eye)) continue;
                    const auto* route=eng.spacejet_->route_of(f.leader_id ? f.leader_id : f.id);
                    if (route && route->support && !route->leaving && route->subject==t.id &&
                        sight_clear(f.pos,t.eye,.12f)) {
                        seen_now[t.id]=true;
                        if (lg()) log::infof("[wanted] fighter %u reports player %u",f.id,t.id);
                        break;
                    }
                }
            }
        W.seen = seen_now;
        for (const Target& t : targets) {
            if (stars_of(t.id) <= 0) { W.report.erase(t.id); continue; }
            if (W.seen.count(t.id)) W.spot(t.id, t.eye - glm::vec3(0.0f, 1.6f, 0.0f), t.vel);      // (a car's crew saw him: who is on foot hears it)
            if (W.seen.count(t.id) || !W.report.count(t.id))
                W.report[t.id] = t.eye - glm::vec3(0.0f, 1.6f, 0.0f);
        }
    }
    for (auto& [id, s] : W.players) s.tick(dt, W.seen.count(id) > 0);
    if (std::none_of(W.players.begin(), W.players.end(), [](const auto& p) { return p.second.stars > 0; })) W.added = 0;      // (a new hunt, new reinforcements)
    vibe::fn_part([&] {
    if (hunt_now) {
        // which units hunt whom: the nearest ones to each wanted player, units_for(stars) of them
        std::vector<Unit> keep;
        std::vector<int> taken;
        W.air={};
        for (const Target& t : targets) {
            const int st = stars_of(t.id);
            if (st <= 0) continue;
            const glm::vec3 report = W.report.at(t.id);
            if (st>=wt::kFighterStars && !W.air.active) W.air={t.id,{report.x,report.z},true};
            const auto asked = W.help.find(t.id);
            const int want = std::min(wt::kMaxStars, wt::units_for(st) + (asked != W.help.end() && asked->second > W.clock ? 1 : 0));
            using Response=npc::Response;
            std::vector<std::pair<float, npc::World::PoliceUnit*>> cand;
            // (THE CLOSEST, BY THE ROADS: a car a street away across the river is not near)
            auto& road_m = W.road_m[t.id];
            if (std::vector<float> m; eng.npc_->police_metres(report, pu, m)) for (size_t k = 0; k < pu.size(); ++k) road_m[pu[k].id] = m[k];
            for (auto& u : pu) {
                if (std::find(taken.begin(), taken.end(), u.id) != taken.end()) continue;
                const bool ours = std::any_of(W.units.begin(), W.units.end(), [&](const Unit& previous) {
                    return previous.id == u.id && previous.who == t.id;
                });
                if (u.dead) continue;                           // (its driver or its officer shot: it hunts nobody - its place is another unit's, and it is let go below)
                if (!ours && !u.able) continue;
                const glm::vec3 delta = report - u.pos;
                float along = 0.f, speed = 0.f;
                if (size_t(u.id) < eng.npc_views_.size() && u.state <= 1) {
                    const auto& car = eng.npc_views_[size_t(u.id)];
                    along = delta.x * std::sin(car.yaw) - delta.z * std::cos(car.yaw);
                    speed = car.speed;
                }
                float away = glm::length(delta);
                if (const auto m = road_m.find(u.id); u.state < 2 && m != road_m.end()) {
                    if (m->second > 1e8f && !ours) continue;      // (no road goes there from where it is)
                    if (m->second < 1e8f) away = std::max(away, npc::SecurityCentre::cost(m->second, u.posted));
                }
                cand.push_back({wt::dispatch_cost(away, along, speed, ours), &u});
            }
            std::sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) {
                return a.first!=b.first ? a.first<b.first : a.second->id<b.second->id;
            });
            // Fill specialist seats first. Keep deployed teams on their own
            // call and only draw replacements from idle, unseen reserves.
            int sent=0;
            float closest=1e9f;
            auto assign=[&](auto& entry) {
                Unit un; un.id = entry.second->id; un.who = t.id;
                for (const Unit& o : W.units) if (o.id == un.id && o.who == t.id) un = o;
                keep.push_back(un); taken.push_back(un.id);
                closest=std::min(closest,entry.first);
                entry.second=nullptr;
                ++sent;
            };
            for (Response type : {Response::MilitaryPolice,Response::Armour}) {
                int need=wt::units_for(st,type);
                // (the soldiers of the posts, when they can be there in two minutes; else a reserve is made ready; else those after all)
                const auto real=[&](float within) {
                    for (auto& e : cand) {
                        if (!need) break;
                        if (!e.second || e.second->type!=type || e.first>within) continue;
                        assign(e);
                        --need;
                    }
                };
                real(kArmyNear);
                for (auto& e : cand) {
                    if (!need) break;
                    auto* u=e.second;
                    if (!u || u->state || u->type!=Response::Patrol || glm::distance(u->pos,report)<220.f ||
                        !eng.npc_->equip_police(u->id,type,&report)) continue;
                    u->type=type;
                    u->pos=eng.npc_->state()[size_t(u->id)].pos;
                    e.first=glm::distance(u->pos,report);
                    log::infof("[wanted] %d stars, %s unit %d mobilised for player %u",st,npc::response_name(type),u->id,t.id);
                    assign(e);
                    --need;
                }
                real(1e9f);
            }
            for (auto& e : cand) {
                if (sent==want) break;
                if (e.second && e.second->type==Response::Patrol) assign(e);
            }
            // (fewer than wanted from three stars, or no inbound unit within the dispatch budget: one more joins the traffic out of
            //  sight - a new car, or in a full world a far one brought near - every 6 s at most)
            const bool far_off = closest > kFarOff;
            if (((sent < want && st >= 3) || far_off) && W.added < kMaxAdded && W.add_t <= 0.0f) {
                W.add_t = 6.0f;
                const int id = eng.npc_->add_police(report, 275.0f);
                if (id >= 0) { ++W.added; log::infof("[wanted] a police car more joins the hunt: unit %d (%d added)", id, W.added); }
                else log::infof("[wanted] no police car could be added (no free road out of sight, or the world is full)");
            }
        }
        // released: those no longer wanted (an arrest under way: its officer goes up behind the man first, a car near it stays till he has the cuffs on)
        for (const Unit& o : W.units)
            if (std::find(taken.begin(), taken.end(), o.id) == taken.end()) {
                if (const ArrestSys::Held* h = eng.sys<ArrestSys>().of_unit(o.id, o.who)) {
                    if (h->unit == o.id) eng.npc_->police_chase(o.id, h->feet, h->sc.comes() ? game::arrest::kBehind : npc::duty::kStopM, true);
                    keep.push_back(o); continue;
                }
                eng.npc_->police_release(o.id); if (lg()) log::infof("[wanted] unit %d is let go", o.id); }
        for (auto& u : pu)
            if (!u.state && u.type!=npc::Response::Patrol && std::find(taken.begin(),taken.end(),u.id)==taken.end() &&
                eng.npc_->equip_police(u.id,npc::Response::Patrol)) u.type=npc::Response::Patrol;
        W.units = keep;
        // (and all of it on the radio: npc/radio.h)
        npc::units_of(pu, W.sec);
        for (const Target& t : targets) {
            std::vector<int> on;
            for (const Unit& un : W.units) if (un.who == t.id) on.push_back(un.id);
            const auto at = W.report.find(t.id);
            centre().hunt(t.id, stars_of(t.id), W.seen.count(t.id) > 0, at != W.report.end() ? at->second : t.eye, W.sec, on);
        }
        vibe::fn_part([&] {
        for (Unit& un : W.units) {
            const Target* t = nullptr;
            for (const Target& x : targets) if (x.id == un.who) t = &x;
            const npc::World::PoliceUnit* u = nullptr;
            for (const auto& x : pu) if (x.id == un.id) u = &x;
            if (!t || !u || stars_of(un.who) <= 0) continue;      // (none left: kept for an arrest under way - above)
            glm::vec3 feet = W.report.at(t->id);
            const float lost = W.players[t->id].unseen;
            // Search different sectors on foot around the last report. Reacquisition
            // overrides these waypoints on the next dispatch update.
            const bool searching = lost >= wt::kSearchAfter;
            if (u->state == 2 && searching) {
                int slot = 0, count = 0;
                for (const Unit& other : W.units) {
                    if (other.who != un.who) continue;
                    for (const auto& peer : pu) if (peer.id == other.id && peer.state == 2) {
                        ++count;
                        if (other.id < un.id) ++slot;
                        break;
                    }
                }
                const auto offset = wt::search_offset(lost, slot, count);
                feet += glm::vec3(offset.x, 0.f, offset.z);
            } else if (u->state < 2 && W.seen.count(t->id)) {
                const glm::vec3 motion(t->vel.x, 0.f, t->vel.z);
                feet += motion * wt::pursuit_lead(glm::distance(u->pos, feet), glm::length(motion), true);
            }
            const float stand_off=u->type==npc::Response::Armour ? 22.f : 10.f;
            switch (u->state) {
            case 0:
                if (eng.npc_->police_send(un.id, feet, 900.0f, stand_off)) { un.sent = feet; log::infof("[wanted] unit %d sent after player %u, %.0f m away (%s)", un.id, un.who, double(glm::distance(u->pos, feet)),npc::response_name(u->type)); }
                if (std::find(W.test_stop.begin(), W.test_stop.end(), un.id) != W.test_stop.end() && eng.npc_->police_stop(un.id)) { std::erase(W.test_stop, un.id); un.reach = 200.0f; log::infof("[wanted] test: unit %d stops where it is", un.id); }
                break;
            case 1: {
                const float d = glm::distance(u->pos, feet);
                const float v = un.last.x < 1e8f ? glm::distance(glm::vec2(u->pos.x, u->pos.z), glm::vec2(un.last.x, un.last.z)) / hdt : 99.0f;
                un.last = u->pos;
                un.slow = d < kFootFrom && v < kSlowV ? un.slow + hdt : 0.0f;
                if (un.slow >= kSlowS && eng.npc_->police_stop(un.id)) {
                    un.reach = d + 40.0f; un.slow = 0.0f;
                    log::infof("[wanted] unit %d held in traffic %.0f m off: it stops, its officer runs on", un.id, double(d));
                } else if (glm::distance(un.sent, feet) > kResend && eng.npc_->police_send(un.id, feet, 900.0f, stand_off)) un.sent = feet;
                break;
            }
            case 2:
                if (glm::distance(u->pos, W.report.at(t->id)) > std::max(kRecall, un.reach)) { eng.npc_->police_release(un.id); un.sent = glm::vec3(1e9f); un.reach = kRecall; }
                else {
                    // (below the level officers fire from he comes to arrest him: to npc/officer_duty.h kStopM, the last metres at a walk with the pistol on him)
                    bool walk = false;
                    for (size_t k = 0; k < eng.npc_views_.size() && k < W.armed.size(); ++k)
                        if (eng.npc_->officer_car(int(k)) == un.id) { walk = W.armed[k].duty.st == npc::duty::Do::Warn || W.armed[k].duty.st == npc::duty::Do::Arrest; break; }
                    const float stop = searching ? 1.5f : (stars_of(un.who) >= wt::kOfficerFireStars ? 7.0f : npc::duty::kStopM);
                    eng.npc_->police_chase(un.id, feet, stop, searching ? glm::distance(u->pos, feet) < 5.f : walk);
                }
                break;
            default: break;
            }
        }
        });
        // ARRESTS: an officer (armed, not a soldier) beside a player who keeps still
        for (const Target& t : targets) {
            const int st = stars_of(t.id);
            float od = 1e9f;
            if (st > 0)
                for (const npc::View& v : eng.npc_views_)
                    if (armed_view(v) && !is_soldier(v)) {
                        const auto eye = v.pos + glm::vec3(0, 1.55f, 0);
                        const float distance = glm::distance(eye, t.eye);
                        if (distance < 8.f && distance < od && sight_clear(eye, t.eye, .1f)) od = distance;
                    }
            // (in a car that stands - this machine's player: arrested through the door, 1.5 m of car between them, and taken out of it)
            const float tv = glm::length(glm::vec2(t.vel.x, t.vel.z));
            const bool in_stood_car = t.in_car && t.local && tv < npc::duty::kStillV;
            if (!W.arrests[t.id].tick(hdt, st, od - (in_stood_car ? 1.5f : 0.0f), tv, !t.in_car || in_stood_car)) continue;
            if (in_stood_car && (eng.jeep_driving() || eng.jeep_ride_ >= 0)) eng.jeep_use(true);
            log::infof("[wanted] player %u ARRESTED with %d star(s)", t.id, st);
            W.players[t.id].clear();
            police_voice::note(police_voice::Note::Arrested, t.eye);      // (POLICE VOICES: "you're under arrest", then the report to the dispatcher)
            // (BUSTED, people/custody_world.cpp: he wakes up outside the police station - his weapons and some of his money gone)
            if (!t.local && eng.net_) {
                net::Event e{}; e.kind = net::Event::Wanted; e.from = self; e.to = t.id; e.v = 0.0f;
                eng.net_->send_event(e); W.told[t.id] = 0;
            }
            custody_arrest(t.id, st, t.eye);
        }
    }
    });
    // ---- POLICE VOICES (people/police_voice.cpp "THE MOMENTS"): what the officers call out, from who is wanted and where;
    //      the clients are told each line that begins (an NpcFire without a way - wanted_event)
    {
        static std::vector<police_voice::Suspect> sus; static std::vector<police_voice::Told> told;
        sus.clear(); told.clear();
        for (const Target& t : targets) {
            police_voice::Suspect s; s.id = t.id; s.feet = t.eye - glm::vec3(0.0f, 1.6f, 0.0f); s.vel = t.vel; s.in_car = t.in_car; s.fire_from = wt::kOfficerFireStars;
            if (const auto it = W.players.find(t.id); it != W.players.end()) { s.stars = it->second.stars; s.searching = it->second.searching(); }
            sus.push_back(s);
        }
        police_voice::watch(eng.npc_views_, sus, dt, told);
        if (eng.net_)
            for (const police_voice::Told& x : told) {
                net::Event e{}; e.kind = net::Event::NpcFire; e.from = self; e.to = x.view;
                // (a = where he stands: the host sends an NpcFire only to the clients near its place - npc/police_voice.h pack_said)
                if (x.view < eng.npc_views_.size()) { const glm::vec3 at = eng.npc_views_[x.view].pos; e.a[0] = at.x; e.a[1] = at.y; e.a[2] = at.z; }
                e.v = npc::voice::pack_said(x.say.voice, x.line, x.say.clip, x.after_s);
                eng.net_->send_event(e);
            }
    }
    // ---- the clients told their level (when it changes, and every 3 s while they have one)
    if (eng.net_) {
        W.tell_t -= dt;
        const bool again = W.tell_t <= 0.0f;
        if (again) W.tell_t = 3.0f;
        for (const Target& t : targets) {
            if (t.local) continue;
            const wt::State& s = W.players[t.id];
            const int code = s.stars * 2 + (s.searching() ? 1 : 0);
            auto it = W.told.find(t.id);
            if (it != W.told.end() && it->second == code && !(again && s.stars > 0)) continue;
            W.told[t.id] = code;
            net::Event e{}; e.kind = net::Event::Wanted; e.from = self; e.to = t.id; e.v = float(s.stars); e.b[0] = s.searching() ? 1.0f : 0.0f;
            if (const auto reason=W.notice.find(t.id); reason!=W.notice.end()) {
                if (s.police_only()) e.b[2]=float(reason->second);
                W.notice.erase(reason);
            }
            eng.net_->send_event(e);
        }
    }
    if (lg() && hunt_now && (W.log_t -= 0.2f) <= 0.0f) {
        W.log_t = 2.0f;
        for (const auto& [id, s] : W.players) {
            if (s.stars <= 0) continue;
            std::string us;
            for (const Unit& un : W.units) {
                if (un.who != id) continue;
                for (const auto& x : pu) if (x.id == un.id) { char b[96]; std::snprintf(b, sizeof(b), " unit %d %s %.0f m off", un.id, x.state == 0 ? "patrols" : x.state == 1 ? "on its way" : x.state == 2 ? "at him" : "leaving", double(glm::distance(x.pos, targets.empty() ? x.pos : targets[0].eye))); us += b; }
            }
            int engaged = 0;
            for (size_t i = 0; i < W.aim_until.size(); ++i) engaged += W.aim_until[i] >= float(W.clock) ? 1 : 0;
            log::infof("[wanted] player %u: %d star(s), %s%.0f s unseen; %d armed aiming; shots %d, hits %d; health %.0f;%s", id, s.stars, s.searching() ? "SEARCHING, " : "", double(s.unseen), engaged, W.shots, W.hits, double(eng.mp_->health), us.empty() ? " no unit yet" : us.c_str());
        }
    }
}

}  // namespace vibe
