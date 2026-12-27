// THE POLICE STATION IN THE GAME (2026-12-13; the owner: police cars that live at the station, people there, an arrest
// that takes the player to it). Three thin layers over modules without engine types:
//
//   THE PLACE'S POINTS. The anchors of the package `police_station` (engine/police_station.h; its sidecar police.col,
//   found by its `res::` name), carried to where the level puts the place. Nothing here names a coordinate.
//
//   ITS CARS AND PEOPLE (police_station_setup, before the NPC world is populated): npc/station_fleet.h makes the ways and
//   the bays of the anchors - npc::World::set_police_station (npc_station.cpp drives them) - and its people are the site
//   assets/police/station_people.nav (station::site_text of the same anchors; a unit test holds the file to them).
//
//   BUSTED (game/custody.h has the rules). The host decides at the arrest (custody_arrest, from wanted_world.cpp) where
//   the player wakes up - the station, or outside the prison from four stars - and tells his machine (net::Event::Custody).
//   His own machine runs it: the moment with the caption (the keys taken, the picture dimmed), the fade, a short look at
//   the booking desk with the officer's line, and he stands outside - hours later (a game alone), his inventory empty,
//   a tenth of his money gone (a thousand at most, shown), his car
//   left behind: in a lane it is reported to the recovery trucks at once (places/tow_yard.cpp tow_yard_hurry).
//
// Hooks: VIBE_TEST_ARREST=<frame>[,<stars>] (the local player is arrested at that frame),
//        VIBE_STATION_TOUR=1 (with --screenshot P.png: pictures P_bays, P_gate, P_busted, P_desk, P_release, P_cells,
//        P_yard, P_prison - the player put where each is seen, a car sent out, arrests made), VIBE_LOG_STATION=1 (every 5 s
//        the police cars' states; every phase of an arrest), VIBE_NO_STATION_PLAY=1 (no cars, no people, an arrest is a fine
//        on the spot as before).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/jingle.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/place_package.h"
#include "engine/police_station.h"
#include "engine/gallery_weapons.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "engine/vk_engine/people/police_voice.h"
#include "engine/vk_engine/player/gun_fx_api.h"
#include "game/custody.h"
#include "game/wanted.h"
#include "npc/npc.h"
#include "npc/station_fleet.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe {

void hud_notice(const char* text, float seconds);      // (ui_gamehud.cpp)
long long& player_cash();                               // (race_game.cpp: the one wallet)
void wanted_force(uint32_t who, int stars);             // (wanted_world.cpp: that player's level set - the authority's)
void tow_yard_hurry(size_t car);                        // (places/tow_yard.cpp: that players' car is due for the recovery truck now)

namespace cu = game::custody;
namespace ps = police_station;

namespace {
constexpr const char* kPeopleNav = "assets/police/station_people.nav";

struct Custody {
    bool tried = false, ok = false;
    std::vector<ps::Anchor> anchors;                    // (world)
    glm::vec3 at{0.0f};
    // ---- this machine's player
    cu::Run own;
    long long fine = 0;                                 // what was taken at the last release (the notice)
    std::string line; float line_left = 0.0f;           // the officer's words under the picture
    float log_t = 0.0f;
    // ---- the tour (VIBE_STATION_TOUR)
    int tour = 0; float tour_t = 0.0f; int tour_car = -1;
    int left_car = -1;                                  // his car at the arrest (jeep_all_'s number): the recovery truck is told when he has been taken away
};
Custody& cs() { static Custody c; return c; }
bool off() { static const bool o = std::getenv("VIBE_NO_STATION_PLAY") != nullptr; return o; }      // VIBE_NO_STATION_PLAY=1: no police cars or people at the station, an arrest is a fine on the spot
bool lg() { static const bool l = std::getenv("VIBE_LOG_STATION") != nullptr; return l; }            // VIBE_LOG_STATION=1: every 5 s the police cars' states at the station; every phase of a custody

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
// The place's anchors, where the level has the place. False: no such package (or switched off).
bool load() {
    Custody& C = cs();
    if (C.tried) return C.ok;
    C.tried = true;
    if (off() || std::getenv("VIBE_NO_PLACE_PACKAGES") || place_package::hook_names(std::getenv("VIBE_NO_PLACE"), ps::kId)) return false;
    const std::string col = res::resolve(std::string("pkg:") + ps::kId + "/police.col");
    if (col.empty()) { log::warnf("[station] the package %s has no police.col: no cars, no people, no custody there", ps::kId); return false; }
    C.at = places::home().origin(ps::kId, ps::kAt);
    C.anchors = ps::parse_anchors(slurp(col), C.at);
    C.ok = ps::find(C.anchors, "booking_desk") && ps::find(C.anchors, "station_release") && ps::find(C.anchors, "release") && ps::find(C.anchors, "station_cell_0") && ps::find(C.anchors, "prison_cell_0");
    log::infof("[station] %zu anchors of %s at (%.0f, %.1f, %.0f)%s", C.anchors.size(), ps::kId, double(C.at.x), double(C.at.y), double(C.at.z), C.ok ? "" : " - the custody's points are missing: an arrest is a fine on the spot");
    return C.ok;
}
const char* booking_line(const cu::Verdict& v) {
    return v.where == cu::Where::Prison ? "\"Weapons on the desk. Next time you stay in there - the prison is next door.\""
                                        : "\"Name? ... Weapons on the desk, and the fine. You are free to go.\"";
}
}  // namespace

// ------------------------------------------------------------------------------------------------
// For the other files (no engine needed)
// ------------------------------------------------------------------------------------------------
bool custody_holds() { return cs().own.held(); }
bool custody_active() { return cs().own.active(); }
// What the HUD shows of it (ui_gamehud.cpp). False: nothing.
struct CustodyHud { float black = 0.0f, dim = 0.0f; std::string title, clock, prompt, line; };
bool custody_hud(CustodyHud& h) {
    const Custody& C = cs();
    if (!C.own.active() && C.line_left <= 0.0f) return false;
    h.black = C.own.black(); h.dim = C.own.dim();
    if (C.line_left > 0.0f) h.line = C.line;
    if (C.own.ph == cu::Phase::Busted || C.own.ph == cu::Phase::FadeOut) h.title = "BUSTED";
    return true;
}

// The place's cars and people, given to the NPC world before it is populated (npc_world.cpp).
void police_station_setup(npc::World& w) {
    if (!load()) return;
    Custody& C = cs();
    if (!w.add_site(kPeopleNav, C.at)) log::warnf("[station] %s missing - nobody at the police station", kPeopleNav);
    npc::station::Setup S;
    S.plan = npc::station::plan(C.anchors);
    S.cars = 10;
    if (!S.plan.ok) { log::warnf("[station] the ways' anchors are missing (entry_*, spine_*, yard_gate_*, yard_lane_*, police_bay_*): no police car lives at the station"); return; }
    w.set_police_station(S);
    log::infof("[station] the police cars' home: %zu bays, %d cars standing in them, the road's end at (%.0f, %.0f)", S.plan.bays.size(), S.cars, double(S.plan.road_end.x), double(S.plan.road_end.z));
}
const char* police_station_nav() { return kPeopleNav; }      // (nav_glue.cpp: its people walk by the place's navmesh)

// ------------------------------------------------------------------------------------------------
// The arrest (the authority's; wanted_world.cpp, the hook)
// ------------------------------------------------------------------------------------------------
bool VulkanEngine::station_weapon_origin(glm::vec3& origin) const {
    if (!load()) return false;
    origin = cs().at;
    return true;
}

game::WeaponPickup VulkanEngine::weapon_pickup_focus() const {
    if (state_ != State::Playing || terrain_edit_mode_ || fly_mode_ || cs().own.active()) return {};
    const auto eye = player_.eye_position(), look = player_.forward();
    game::WeaponPickup pick;
    if (const auto* gallery = places::home().find("gallery"); gallery && gallery->has_at) {
        const auto camera = tps_active() ? tps_camera_pos() : eye;
        pick.slot = gallery_weapons::aimed_weapon(eye - gallery->at, look, inventory_, camera - eye);
        pick.range = pick.slot != 0;
    }
    glm::vec3 origin;
    if (!pick.range && station_weapon_origin(origin)) pick.slot = ps::aimed_weapon(eye-origin, look);
    if (!inventory_.available(pick.slot, pick.range) || story_active() || talk_active() || seat_busy() ||
        sleep_busy() || jeep_driving() || jeep_ride_ >= 0 || pilot_flying() || sys<SpeedboatsSys>().boat_driving()) return {};
    return pick;
}

bool VulkanEngine::weapon_pickup_use() {
    const auto pick = weapon_pickup_focus();
    const int w = pick.slot;
    if (!inventory_.take(w, pick.range)) return false;
    weapon_ = w;
    holstered_ = flashlight_on_ = airstrike_click_ = false;
    body_reload_left_ = fire_cooldown_ = recoil_timer_ = muzzle_flash_timer_ = 0.f;
    auto& ammo = gunfx_player_ammo(gunfx::player_slot(w));
    ammo.left = ammo.size;
    log::infof("[%s] picked up slot %d, %d rounds, inventory %u", pick.range ? "gallery" : "station",
               w, int(ammo.left), inventory_.slots());
    return true;
}

void VulkanEngine::custody_arrest(uint32_t who, int stars, glm::vec3 at) {
    const uint32_t self = net_ ? net_->id() : 0u;
    const bool local = who == self;
    if (!load()) {      // (no station in this world: a fine on the spot, as it was)
        const long long fine = (long long)(game::wanted::kFinePerStar) * stars;
        if (local) { reset_inventory({false}); player_cash() = std::max(0LL, player_cash() - fine); hud_notice("BUSTED", 3.0f); jingle::busted(3.2f); }
        else if (net_) { net::Event e{}; e.kind = net::Event::Wanted; e.from = self; e.to = who; e.v = 0.0f; e.b[1] = float(fine); net_->send_event(e); }
        return;
    }
    const cu::Verdict v = cu::decide(stars);
    log::infof("[custody] player %u arrested at (%.0f, %.0f) with %d star(s): he wakes up %s", who, double(at.x), double(at.z), stars,
               v.where == cu::Where::Prison ? "outside the PRISON" : "outside the police station");
    if (local) custody_begin_local(v);
    else if (net_) {
        net::Event e{}; e.kind = net::Event::Custody; e.from = self; e.to = who; e.v = 1.0f;
        e.a[0] = float(int(v.where)); e.b[2] = float(v.stars);
        net_->send_event(e);
    }
}

// This machine's player: the sequence begins (the host's own player, or a client told by the host).
void VulkanEngine::custody_begin_local(const cu::Verdict& v) {
    reset_inventory({false});
    Custody& C = cs();
    if (!load()) return;
    if (jeep_driving() || jeep_ride_ >= 0 || car_entry_busy()) jeep_use(true);
    // (his car left in a lane: the recovery truck is called as soon as he is gone - on the authority; a client's waits its two minutes)
    C.left_car = -1;
    if (jeep_ && npc_ && !npc_->replica()) {
        for (size_t i = 0; i < jeep_all_.size(); ++i)
            if (jeep_all_[i] == jeep_ && jeep_->posed && glm::distance(glm::vec3(jeep_->st.body[3]), player_.position) < 80.0f) C.left_car = int(i);
    }
    C.own.begin(v);
    jingle::busted();      // (engine/jingle.h: the signature tune's "busted" with the caption; "back again" at the release)
    fly_mode_ = false;
    player_.velocity = glm::vec3(0.0f);
}

// ------------------------------------------------------------------------------------------------
// The keys (vk_engine.cpp, after the story's)
// ------------------------------------------------------------------------------------------------
void VulkanEngine::custody_input(InputFrame& in, float /*dt*/) {
    Custody& C = cs();
    if (!C.own.active()) return;
    // (empty hands: no weapon picked, nothing fired)
    holstered_ = true;
    in.weapon1 = in.weapon2 = in.weapon3 = in.weapon4 = in.weapon5 = in.holster = in.weapon_next = in.weapon_prev = false; in.wheel = 0;
    in.fire = in.fire_held = in.alt_fire_held = in.reload = false;
    if (C.own.held()) {
        in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
        in.move_x = in.move_y = 0.0f;
        in.edit_key = in.fly_key = in.home_key = in.vehicle_key = in.map_key = false;
    }
}

// ------------------------------------------------------------------------------------------------
// From the network (multiplayer.cpp): the host tells this client that its player was arrested
// ------------------------------------------------------------------------------------------------
void VulkanEngine::custody_event(const net::Event& e) {
    if (!net_ || !npc_ || e.kind != net::Event::Custody || !npc_->replica()) return;      // (the host's word, to a client)
    if (e.to != net_->id() || e.from == net_->id()) return;
    const cu::Verdict v = cu::decide(std::clamp(int(e.b[2]), 1, 5));      // (the same rule from the same stars: where he wakes up)
    log::infof("[custody] the host says: arrested with %d star(s) - %s", v.stars, v.where == cu::Where::Prison ? "outside the prison" : "outside the police station");
    custody_begin_local(v);
}

// ------------------------------------------------------------------------------------------------
// Every frame (fx.cpp, after wanted_tick)
// ------------------------------------------------------------------------------------------------
void VulkanEngine::custody_tick(float dt) {
    if (!npc_ || dt <= 0.0f) return;
    Custody& C = cs();
    const bool authority = !npc_->replica();
    const uint32_t self = net_ ? net_->id() : 0u;
    if (C.line_left > 0.0f) C.line_left -= dt;
    if (C.ok && state_ == State::Playing)
        if (const auto* gate = ps::find(C.anchors, "prison_gate"))
            police_voice::gate_warning(gate->p, player_.eye_position());
    if (static const char* ta = std::getenv("VIBE_TEST_ARREST"); ta && authority) {      // VIBE_TEST_ARREST=<frame>[,<stars>]: the local player is arrested at that frame with that many stars (1; from 4: he wakes up outside the prison)
        static bool done = false;
        int at = 600, st = 1; std::sscanf(ta, "%d,%d", &at, &st);
        if (!done && int(frame_number_) >= at && state_ == State::Playing) {
            done = true;
            wanted_force(self, 0);
            police_voice::note(police_voice::Note::Arrested, player_.eye_position());
            custody_arrest(self, std::clamp(st, 1, 5), player_.position);
        }
    }
    custody_tour(dt);
    // ---- this machine's player
    if (C.own.active()) {
        const cu::Phase was = C.own.ph;
        const cu::Verdict v = C.own.v;
        const cu::Step s = C.own.tick(dt);
        if (lg() && C.own.ph != was) log::infof("[custody] this player: %s -> %s", cu::phase_name(was), cu::phase_name(C.own.ph));
        auto put = [&](const ps::Anchor* a, const char* what) {
            if (!a) return;
            player_.position = a->p + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.06f, 0.0f);
            player_.velocity = glm::vec3(0.0f); prev_player_position_ = player_.position;
            player_.yaw = a->yaw; player_.pitch = 0.0f;
            player_.crouch_factor = 0.0f; player_.step_smooth_offset = 0.0f; player_.step_smooth_vel = 0.0f; player_.step_smooth_prev = 0.0f;
            player_.on_ground = false;
            globe_moved_player_ = true;
            log::infof("[custody] the player put at %s (%.1f, %.1f, %.1f)", what, double(a->p.x), double(a->p.y), double(a->p.z));
        };
        if (s.to_desk) {
            put(ps::find(C.anchors, "booking_desk"), "the booking desk");
            if (C.left_car >= 0) { tow_yard_hurry(size_t(C.left_car)); C.left_car = -1; }
        }
        if (s.say) { C.line = booking_line(v); C.line_left = cu::kBookingS - cu::kBlackS - 0.4f; }
        if (s.to_release) {
            put(ps::find(C.anchors, v.where == cu::Where::Prison ? "release" : "station_release"), v.where == cu::Where::Prison ? "the prison's release point" : "the station's plaza");
            C.fine = cu::fine_of(player_cash());
            player_cash() = std::max(0LL, player_cash() - C.fine);
            jingle::again(cu::kBlackS);      // (the tune's "back again" as the picture comes back)
            // (hours pass - in a game alone; with others the clock is everybody's)
            const float before = rt_.time_of_day;
            if (!net_) rt_.time_of_day = cu::hour_after(rt_.time_of_day);
            log::infof("[custody] released %s: $%lld taken, inventory empty, %05.2f h -> %05.2f h", v.where == cu::Where::Prison ? "outside the prison" : "outside the station", C.fine, double(before), double(rt_.time_of_day));
        }
        if (s.done) {
            char b[120];
            std::snprintf(b, sizeof(b), "ITEMS CONFISCATED    -    $%lld TAKEN", C.fine);
            hud_notice(b, 7.0f);
        }
    }
    if (!authority) return;
    if (lg() && (C.log_t -= dt) <= 0.0f) {
        C.log_t = 5.0f;
        std::vector<npc::World::StationCar> sc;
        npc_->station_cars(sc);
        std::string s;
        static const char* kWhat[] = { "on its beat", "on its way home", "on the plot, to its bay", "in its bay", "backing out", "driving out" };
        for (const auto& c : sc) { char b[96]; std::snprintf(b, sizeof(b), " [%d: %s%s%d (%.0f, %.0f)]", c.id, kWhat[std::min<int>(c.depot, 5)], c.bay >= 0 ? ", bay " : " ", c.bay, double(c.pos.x), double(c.pos.z)); s += b; }
        log::infof("[station] police cars:%s", s.empty() ? " none" : s.c_str());
    }
}

// ------------------------------------------------------------------------------------------------
// VIBE_STATION_TOUR=1: the pictures of the whole of it in one run
// ------------------------------------------------------------------------------------------------
void VulkanEngine::custody_tour(float dt) {
    static const bool on = std::getenv("VIBE_STATION_TOUR") != nullptr && !opts_.screenshot_path.empty();      // VIBE_STATION_TOUR=1: with --screenshot P.png the pictures P_bays, P_gate, P_busted, P_desk, P_release, P_cells, P_yard, P_prison are made in one run
    if (!on || !npc_ || npc_->replica() || state_ != State::Playing || !load()) return;
    Custody& C = cs();
    const uint32_t self = net_ ? net_->id() : 0u;
    C.tour_t += dt;
    auto shot = [&](const char* name) {
        std::string p = opts_.screenshot_path;
        const size_t dot = p.rfind('.');
        pending_screenshot_path_ = p.substr(0, dot) + "_" + name + (dot == std::string::npos ? std::string(".png") : p.substr(dot));
        pending_shot_ui_ = true;
        log::infof("[station] tour: picture %s", pending_screenshot_path_.c_str());
    };
    // (the player put `back` metres behind an anchor and `side` to its right, `up` over the ground, looking at `look`)
    auto stand = [&](glm::vec3 eye_feet, glm::vec3 look) {
        if (jeep_driving() || jeep_ride_ >= 0) jeep_use(true);
        player_.position = eye_feet + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.06f, 0.0f);
        player_.velocity = glm::vec3(0.0f); prev_player_position_ = player_.position;
        const glm::vec3 d = glm::normalize(look - player_.eye_position());
        player_.yaw = std::atan2(d.x, -d.z); player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
        player_.on_ground = false; fly_mode_ = false;
        globe_moved_player_ = true;
    };
    auto A = [&](const char* n) { const ps::Anchor* a = ps::find(C.anchors, n); return a ? a->p : C.at; };
    auto next = [&]() { ++C.tour; C.tour_t = 0.0f; };
    switch (C.tour) {
    case 0:      // the car park: from beside the lane in, the bays before him
        if (frame_number_ < 200) { C.tour_t = 0.0f; break; }
        wanted_force(self, 0);
        stand(A("yard_lane_in") + glm::vec3(-9.0f, 0.0f, -6.0f), A("police_bay_4") + glm::vec3(0.0f, 0.6f, 0.0f));
        next(); break;
    case 1:
        if (C.tour_t > 12.0f) { shot("bays"); next(); }
        break;
    case 2: {    // a car sent out; he stands inside the gateway, looking up the lane
        if (C.tour_t < 0.5f) break;
        std::vector<npc::World::StationCar> sc;
        npc_->station_cars(sc);
        for (const auto& c : sc) if (c.depot == 3 && C.tour_car < 0) { C.tour_car = c.id; npc_->station_shift(c.id); }
        stand(A("yard_gate_out") + glm::vec3(-7.0f, 0.0f, 9.0f), A("yard_gate_out") + glm::vec3(0.0f, 0.8f, -3.0f));
        next(); break; }
    case 3: {
        std::vector<npc::World::StationCar> sc;
        npc_->station_cars(sc);
        bool at_gate = false;
        for (const auto& c : sc) if (c.id == C.tour_car && c.depot == 5 && glm::distance(glm::vec2(c.pos.x, c.pos.z), glm::vec2(A("yard_gate_out").x, A("yard_gate_out").z)) < 3.5f) at_gate = true;
        if (at_gate || C.tour_t > 100.0f) { shot("gate"); next(); }
        break; }
    case 4:      // an arrest: one star - the station
        if (C.tour_t < 1.0f) break;
        custody_arrest(self, 1, player_.position);
        next(); break;
    case 5:
        if (C.own.ph == cu::Phase::Busted && C.own.t > 1.2f) { shot("busted"); next(); }
        break;
    case 6:
        if (C.own.ph == cu::Phase::Booking && C.own.t > cu::kBlackS + cu::kFadeS + 1.2f) { shot("desk"); next(); }
        break;
    case 7:
        if (!C.own.active() && C.tour_t > 3.0f) {
            // (turned round: the station behind him)
            const glm::vec3 d = glm::normalize(A("station_door") + glm::vec3(0.0f, 2.2f, 0.0f) - player_.eye_position());
            player_.yaw = std::atan2(d.x, -d.z); player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            shot("release"); next();
        }
        break;
    case 8:      // the holding cells' corridor
        if (C.tour_t < 9.0f) break;      // (the notice of the release has gone)
        stand(A("station_cells_door"), A("station_cell_1") + glm::vec3(0.0f, 1.2f, 0.0f));
        next(); break;
    case 9:
        if (C.tour_t > 6.0f) { shot("cells"); next(); }
        break;
    case 10:     // the prison's yard, from its gate
        stand(A("prison_yard_gate") + glm::vec3(1.5f, 0.0f, 1.0f), A("prison_yard") + glm::vec3(0.0f, 1.0f, 0.0f));
        next(); break;
    case 11:
        if (C.tour_t > 10.0f) { shot("yard"); next(); }
        break;
    case 12:     // arrested with four stars: outside the prison
        custody_arrest(self, 4, player_.position);
        next(); break;
    case 13:
        if (!C.own.active() && C.tour_t > 3.0f) {
            const glm::vec3 d = glm::normalize(A("prison_gate") + glm::vec3(0.0f, 2.5f, 4.0f) - player_.eye_position());
            player_.yaw = std::atan2(d.x, -d.z); player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            shot("prison"); next();
        }
        break;
    case 14:     // the tour is over: the run ends (a run with a frame limit)
        if (C.tour_t > 1.5f) { if (opts_.max_frames >= 0) opts_.max_frames = int(frame_number_) + 30; log::infof("[station] tour: done"); next(); }
        break;
    default: break;
    }
}

}  // namespace vibe
