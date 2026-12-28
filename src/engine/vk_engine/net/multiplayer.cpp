// LAN multiplayer, game side: feeds the local player into the net session
// (engine/net/net.h), poses and draws the other players, replays their
// shots, decides hits for the local player's shots, health and respawn.
//
// Other players use the same soldier + pose solver as the local body
// (player_body.cpp): for each of them the solver is run with THEIR state
// swapped in, writing into their own vertex buffer.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/ground.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/limbs.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/air_defence.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/people/eye_contact.h"
#include "game/body_hit.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/vk_engine/internal.h"
#include "game/resume.h"
#include "game/showcase.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/car_entry.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/player/parachute_pose.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/vk_engine/state/jeep.h"      // (the cars' keys: a passenger's car by its key)
#include "engine/vk_engine/state/people.h"    // (a player on a MetaHuman body: kBuildMh)
#include "engine/net/net.h"
#include "engine/net/planet_position.h"
#include "engine/net/crowd_lod.h"
#include "engine/net/net_anim.h"
#include "engine/net/join_state.h"
#include "anim/anim_lod.h"
#include "anim/rook_hold.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "anim/limb_guard.h"

#include <imgui.h>
#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include "engine/vk_engine/player/seat_body.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/fn_part.h"
#include "engine/car_tilt_net.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/world_places.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace vibe {
long long& player_cash();

namespace {
constexpr float kHitDamage = 20.0f;

}  // namespace

void MultiplayerSys::mp_init() {
    // Shared by local deaths and network respawns. Keep the start point on
    // maps without a hospital. This is the walk outside the main ward doors.
    const auto ward = places::home().origin("hospital", glm::vec3(0.0f));
    eng.mp_->spawn = glm::dot(ward, ward) > 1.0f ? ward + glm::vec3(-44.3f, game::Player::kHalfExtents.y + 0.22f, -4.0f) : eng.player_.position;
    // Off for automated runs (--frames / screenshots) unless VIBE_NET=1, and with VIBE_NO_NET.
    const bool automated = eng.opts_.max_frames > 0 || !eng.opts_.screenshot_path.empty();
    if (!automated || std::getenv("VIBE_CFG")) {
        const auto resume=game::Resume::load(kSettingsPath);
        eng.mp_->health=resume.health;
        // The action demo uses its own scripted loadout, independent of Continue.
        if (!showcase::active && (!resume.inventory.starter || resume.inventory.taken)) eng.reset_inventory(resume.inventory);
        if (resume.cash>=0) player_cash()=resume.cash;
    }
    // The local crowd test can only listen on loopback. Normal automated
    // captures remain offline, including machines with LAN settings saved.
    const char* test_port = automated ? std::getenv("VIBE_TEST_NET_HOST") : nullptr; // Loopback listener for net_crowd.sh. Zero chooses a free UDP port.
    if (!test_port && (std::getenv("VIBE_NO_NET") || (automated && !std::getenv("VIBE_NET")))) return;
    const char* bind = std::getenv("VIBE_NET_LISTEN"); // Host the world on this LAN IPv4 address and UDP port without discovery.
    const char* join = std::getenv("VIBE_NET_JOIN"); // Join this LAN IPv4 address and UDP port without discovery or election.
    net::Session::Direct direct{};
    if (test_port) direct = {true, std::string("127.0.0.1:") + test_port};
    else if (bind && join) { log::warn("[net] choose either VIBE_NET_LISTEN or VIBE_NET_JOIN"); return; }
    else if (bind || join) direct = {bind != nullptr, bind ? bind : join};
    const char* cn = std::getenv("COMPUTERNAME");
    eng.net_ = new net::Session();
    if (!eng.net_->start(cn && *cn ? cn : "player", nullptr, test_port || bind || join ? &direct : nullptr)) {
        delete eng.net_; eng.net_ = nullptr; return;
    }
}

void MultiplayerSys::mp_shutdown() {
    if (eng.net_) { eng.net_->stop(); delete eng.net_; eng.net_ = nullptr; }
    eng.mp_->presence.clear();
    eng.mp_->server_epoch = 0;
    for (auto& a : eng.mp_->avatars) {
        a.animator.reset();
        a.id = 0;
    }
}

void MultiplayerSys::mp_feed(const std::string& line) {
    eng.mp_->feed.push_back({ line, 6.0f });
    if (eng.mp_->feed.size() > 5) eng.mp_->feed.erase(eng.mp_->feed.begin());
    log::infof("[net] %s", line.c_str());
}

// Once per frame, after the local body was posed (frame.cpp).
void MultiplayerSys::mp_update(float dt) {
    net_audit(dt);                     // (VIBE_LOG_NET: net_audit.cpp)
    if (!eng.net_) return;
    dt = glm::clamp(dt, 0.0f, 0.1f);
    // (the session's craters - server_world.cpp: what a late joiner is told; one that another machine dug is
    //  dug here when this eye comes near, one a frame)
    {
        std::vector<uint8_t> j;
        while (eng.net_->take_join_state(j)) {
            const size_t used = srv_join_take(j.data(), j.size());
            join_state::Extra x;      // (what else the session changed for good: engine/net/join_state.h)
            if (used > 0 && join_state::read(j.data() + used, j.size() - used, x)) { eng.sys<RoadFurnitureSys>().rbreak_join_apply(x); eng.sys<AirDefenceSys>().air_join_apply(x); }
            else if (used > 0) log::warnf("[net] joined late: the rest of the host's word (%zu bytes) not understood", j.size() - used);
        }
        glm::vec3 cp; float cs = 0.0f;
        if (globe::current().home && srv_crater_due(eng.player_.eye_position(), cp, cs)) eng.sys<GroundSys>().make_crater(cp, cs);
    }
    net::PlayerState ls{};
    ls.px = eng.player_.position.x; ls.py = eng.player_.position.y; ls.pz = eng.player_.position.z;
    ls.vx = eng.player_.velocity.x; ls.vy = eng.player_.velocity.y; ls.vz = eng.player_.velocity.z;
    ls.crouch = eng.player_.crouch_factor;
    // A respawn is told as such (one state long), so nobody slides the body across the map.
    // (held for a moment: states go out 30 times a second, this runs every frame)
    if (glm::length(eng.player_.position - eng.mp_->last_sent_pos) > net::kTeleportDistance + 0.1f * glm::length(eng.player_.velocity)) eng.mp_->teleport_hold = 0.12f;
    eng.mp_->last_sent_pos = eng.player_.position;
    const bool jumped = eng.mp_->teleport_hold > 0.0f;
    eng.mp_->teleport_hold = std::max(0.0f, eng.mp_->teleport_hold - dt);
    ls.flags = uint8_t((eng.player_.on_ground ? net::kFlagGround : 0) | (eng.player_swimming_ ? net::kFlagSwim : 0) | (eng.flashlight_on_ ? net::kFlagTorch : 0) |
                       (eng.body_reload_left_ > 0.0f ? net::kFlagReload : 0) | (eng.body_aim_ ? net::kFlagAim : 0) | (jumped ? net::kFlagTeleport : 0) | (eng.sys<RestSys>().sleep_flag() ? net::kFlagSleep : 0));
    ls.health = uint8_t(glm::clamp(eng.mp_->health, 0.0f, 100.0f));
    // The full ride key identifies the car even when its slot cannot fit in the hint.
    const int held_slot = eng.holstered_ ? 3 : eng.weapon_ == 4 ? 0 : std::min(eng.weapon_,2);
    ls.pistol = !eng.holstered_ && eng.weapon_ == 3;
    ls.weapon = net::held_and_ride(held_slot, eng.jeep_ride_);
    ls.ride_key = eng.jeep_ride_ >= 0 && size_t(eng.jeep_ride_) < eng.jeep_all_.size() ? eng.jeep_all_[size_t(eng.jeep_ride_)]->net_key : 0;      // (protocol 37: which car, by its key - the number above is only a hint)
    // The movement keys: what this player wants, so others can predict starts, stops and turns as the controller will make them.
    ls.move = net::move_bits(eng.last_pin_);
    ls.shot_seq = uint16_t(eng.body_shot_seq_);
    ls.lean = uint8_t(std::lround(glm::clamp(eng.jeep_ride_ >= 0 ? eng.ride_lean_ : 0.0f, 0.0f, 1.0f) * 255.0f));      // (a passenger leaning out: car_entry.cpp)
    ls.body = uint8_t(eng.player_build_ >= kBuildMh && eng.people_ ? (eng.people_->mh_rig[eng.player_build_ - kBuildMh].female ? 2 : 1) : 0);      // (protocol 48: who this player is drawn as - settings player_mh)
    ls.outfit = uint8_t(std::min(eng.sys<BodySys>().player_outfit_now(), 7));      // (protocol 54: which of his identity's outfits he wears - player_outfit_set, a story's `outfit`)
    ls.dance = eng.sys<PartySys>().party_dance_net();           // (dancing in the club: the others see it - PlayerState::dance)
    eng.sys<RestSys>().seat_net(ls);                           // (protocol 53: on a seat - player/seat.cpp)
    // (protocol 56) WHAT THE BODY IS DRIVEN BY: the aim (from the eye to what the crosshair is on), how far that is, the
    // wish of the keys or the stick, aiming, the hips-on-the-aim setting - from the very Drive the own body was posed
    // with this frame (tps.cpp body_drive_local), so the others' copies are driven as it is (net_anim.h)
    {
        body_drive::Drive drv;
        eng.sys<BodySys>().body_drive_local(drv);
        net::drive_to_state(drv, ls);
        if (eng.tps_) net::send_wing(ls,eng.tps_->chute);
    }
    // VIBE_LOG_CAR_TRUTH=1: where this player on foot IS, every frame, on the PC's steady clock (the receiver: SH lines)
    if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr && eng.jeep_ride_ < 0 && !(eng.jeep_ && eng.jeep_->driving)) {      // where this player on foot is, every frame (tools/dev/car_truth.pl, as "car" 900)
        const double wall = (eng.frame_clock_s_ > 0.0 ? eng.frame_clock_s_ : glfwGetTime()) * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
        log::infof("[cartruth] TX %.3f 900 %.3f %.3f %.3f %.2f", wall, double(ls.px), double(ls.py), double(ls.pz), double(std::hypot(ls.vx, ls.vz)));
    }
// The clock is the one the frame's time step was measured with, read at the same moment -
    // not the time it happens to be when this line runs. What is sent is where things are
    // at the frame's time, and others are drawn where they were at a time that advances by
    // exactly this frame's step: a few milliseconds of difference, changing from frame to
    // frame, moved a car at 100 km/h back and forth by 6 - 13 cm on the other screen.
    net::change_chart(ls, globe::current(), true);
    eng.net_->update(eng.frame_clock_s_ > 0.0 ? eng.frame_clock_s_ : glfwGetTime(), ls, !eng.sys<RaceGameSys>().solo_event_active());
    net::PlayerState adjust;
    if (eng.net_->take_correction(adjust) && !jumped && !ls.ride_key && eng.player_.on_ground && !eng.fly_mode_) {
        adjust=net::local_position(adjust);
        const glm::vec3 at(adjust.px,adjust.py,adjust.pz);
        if(glm::distance(at,eng.player_.position)<net::kTeleportDistance) {
            eng.player_.position=eng.prev_player_position_=at;
            eng.player_.velocity={adjust.vx,adjust.vy,adjust.vz};
        }
    }
    // Retire the old connection before applying any replacement's first car.
    // Keep the parked pose and damage. Only the host takes over publishing it.
    const bool host = eng.net_->role() == net::Role::Host;
    std::erase_if(eng.mp_->presence, [&](const auto& member) {
        const auto& [id, old] = member;
        if (eng.net_->player_epoch(id) == old.epoch) return false;
        auto& a = eng.mp_->avatars[old.slot];
        a.id = 0;
        a.drawn = a.present = false;
        eng.mp_->bodies[old.slot] = {};
        eng.mp_->wings[old.slot] = {};
        eng.ar_remote_.erase(id);
        if (eng.centry_) {
            auto entry = eng.centry_->remote.find(id);
            if (entry != eng.centry_->remote.end()) {
                if (auto* car = entry->second.car; car && car != eng.centry_->local.car)
                    car->door_drive[0] = car->door_drive[1] = -1.f;
                eng.centry_->remote.erase(entry);
            }
        }
        // (his aircraft too: nobody flies it, and anybody may board it)
        if (eng.spacejet_) for (auto& f : eng.spacejet_->flights) if (f.flyable && !f.dead && f.owner == id) { f.owner = 0; f.pilot = 0; f.fc.throttle = 0.0f; f.fc.afterburner = false; }
        for (auto* car : eng.jeep_all_) {
            if (car->net_owner != id || car->driving || car->net_mine) continue;
            car->net_owner = 0;
            car->net_mine = host || (eng.mp_->was_host && eng.net_->role() == net::Role::Solo);
            car->net_driven = false;
            car->net_jump = true;
            car->net_send = car->net_prediction_s = 0;
            car->net_contact_since = -1;
            car->st.velocity = car->st.angular_velocity = glm::vec3(0);
            for (float& spin : car->st.wheel_spin) spin = 0;
            car->brake_in = car->throttle_in = 0;
            car->snd_running = false;
            car->body_prev = car->st.body;
        }
        return true;
    });
    eng.mp_->was_host = host;
    if (eng.mp_->server_epoch != eng.net_->server_epoch()) {
        eng.mp_->server_epoch = eng.net_->server_epoch();
        eng.mp_->host_known = eng.mp_->host_tgt_valid = false;
        eng.npc_taken_wait_.clear();
        eng.npc_take_asked_ = 0;
    }
    // A hello can precede the first visible pose by many snapshots. Share the
    // world immediately, and encode it only once for a group joining together.
    std::vector<std::vector<uint8_t>> join;
    for (const auto& p : eng.net_->players()) {
        if (eng.mp_->presence.contains(p.id)) continue;
        const auto slot = std::find_if(eng.mp_->avatars.begin(), eng.mp_->avatars.end(), [](const auto& a) { return !a.id; });
        if (slot == eng.mp_->avatars.end()) continue;
        *slot = MpAvatar{};
        slot->id = p.id;
        slot->fresh_pose = true;
        eng.mp_->presence.emplace(p.id, MultiplayerState::Member{eng.net_->player_epoch(p.id), size_t(slot - eng.mp_->avatars.begin())});
        mp_feed(eng.net_->name_of(p.id) + " joined");
        if (!host) continue;
        if (eng.mp_->world_init) eng.net_->send_world(eng.mp_->world_last, p.id);
        else eng.mp_->world_timer = 0;
        if (!eng.npc_taken_.empty() && eng.npc_taken_resend_ < 0) eng.npc_taken_resend_ = 1.0f;
        if (join.empty()) {
            std::vector<uint8_t> start;
            srv_join_bytes(start);
            join_state::Extra x; eng.sys<AirDefenceSys>().air_join_collect(x); eng.sys<RoadFurnitureSys>().rbreak_join_collect(x);
            join = join_state::pages(std::move(start), x, net::Session::kMaxJoinBytes);
        }
        for (const auto& page : join) eng.net_->send_join_state(p.id, page.data(), page.size());
    }
    eng.sys<CarStreamSys>().jeep_net_receive(dt);              // (and the others' are put where they are now)

    for (auto& f : eng.mp_->feed) f.ttl -= dt;
    eng.mp_->feed.erase(std::remove_if(eng.mp_->feed.begin(), eng.mp_->feed.end(), [](const MpFeed& f) { return f.ttl <= 0.0f; }), eng.mp_->feed.end());
    eng.mp_->hurt = std::max(0.0f, eng.mp_->hurt - dt * 2.5f);

    // VIBE_TEST_WX=<seconds>:<type>: pick that weather type after that many seconds (sync tests).
    if (static const char* tw = std::getenv("VIBE_TEST_WX"); tw) {
        static bool done = false;
        float at = 0.0f; int ty = 0, se = -1;
        if (!done && std::sscanf(tw, "%f:%d:%d", &at, &ty, &se) >= 2 && glfwGetTime() > double(at)) {
            done = true; eng.rt_.weather_enabled = true; eng.rt_.weather_preset = ty; eng.weather_here();
            if (se >= 0) eng.rt_.season = se;            // VIBE_TEST_WX=<seconds>:<type>:<season>
        }
    }
    mp_sync_world(dt);

    // ---- events ----
    // (the diner's jukebox: the host says every 8 s which record began when - station_detail.cpp)
    if (eng.net_->role() == net::Role::Host) {
        static float juke_t = 0.0f;
        if ((juke_t += dt) >= 8.0f) {
            juke_t = 0.0f;
            uint32_t start = 0; int rec = 0;
            eng.sys<PowerStationSys>().juke_now(start, rec);
            net::Event e{}; e.kind = net::Event::Juke; e.from = eng.net_->id(); e.to = start; e.v = float(rec);
            eng.net_->send_event(e);
        }
    }
    for (auto e : eng.net_->take_events()) {
        net::chart_event(e,false);
        if (e.kind == net::Event::Fire) {
            const glm::vec3 o(e.a[0], e.a[1], e.a[2]), d(e.b[0], e.b[1], e.b[2]);
            eng.mp_->remote_shot = true;
            for (const auto& a : eng.mp_->avatars) if (a.id == e.from && a.animator) eng.shot_weapon_offset_ = &a.fire_offset;
            const bool rifle = e.v > 0.5f;                  // (Fire: v = 2 for the Rook, 1 for the rifle, 0 for the legacy laser)
            const bool shotgun = e.v == 2.f;
            const bool pistol = e.v == 3.f;
            eng.mp_->remote_pistol = pistol;
            eng.sys<CombatSys>().fire_projectile(o, d, rifle, shotgun);
            eng.mp_->remote_pistol = false;
            eng.shot_weapon_offset_ = nullptr;
            eng.mp_->remote_shot = false;
            if (eng.audio_ && eng.world_sound_ && shotgun) eng.world_sound_->play_at(ClipID::RookBlast,o,1.f);
            else if (eng.audio_) { if (rifle) eng.sys<CombatSys>().play_rifle_shot(o, false, pistol); else eng.world_sound_->play_at(ClipID::Laser, o, 0.8f); }      // (the rifle: a machine gun, combat.cpp)
            for (auto& a : eng.mp_->avatars) if (a.id == e.from) { a.recoil_t = kRecoilDuration; a.muzzle_t = kMuzzleFlashDuration; a.combat_t = 0.0f; }
            eng.sys<CustodySys>().wanted_shot(e.from, o, d);                      // (WANTED: the host counts a client's shot near people - wanted_world.cpp)
        } else if (e.kind == net::Event::NpcFire || e.kind == net::Event::Wanted) {
            eng.sys<CustodySys>().wanted_event(e);                                // (WANTED: an armed NPC's shot, a level - the host's word: wanted_world.cpp)
        } else if (e.kind == net::Event::Custody) {
            eng.sys<CustodySys>().custody_event(e);                               // (IN CUSTODY: the host's verdict, a client's skip - custody_world.cpp)
        } else if (e.kind == net::Event::PropBreak) {
            eng.sys<RoadFurnitureSys>().rbreak_told(e.to, e.a, e.b, e.v, e.from);           // (a sign, a lamp, a post fell on another machine: roadside_break.cpp)
        } else if (e.kind == net::Event::Juke) {
            if (e.from != eng.net_->id() && e.v >= 0.0f && e.v < 64.0f) eng.sys<PowerStationSys>().juke_told(e.to, int(e.v));
        } else if (e.kind == net::Event::Door) {
            if (eng.net_->role() == net::Role::Host) { const int k = e.to < 0x10000u ? srv_world().door_of(uint16_t(e.to)) : -1; if (k >= 0) srv().use_door(size_t(k)); }       // (a client pressed the key at a door: doors.cpp - by its key)
        } else if (e.kind == net::Event::SharkHit) {
            if (eng.net_->role() == net::Role::Host && e.v > 0.0f && e.v <= 60.0f) sharks_hit_told(e.to, glm::vec3(e.a[0], e.a[1], e.a[2]), e.v);
        } else if (e.kind == net::Event::Crater) {
            // (another machine dug a hole: it is dug here when this eye comes near - server_world.cpp)
            if (e.from != eng.net_->id()) srv_crater_told(glm::vec3(e.a[0], e.a[1], e.a[2]), e.v);
        } else if (e.kind == net::Event::Air) {
            if (e.from != eng.net_->id()) eng.sys<AirDefenceSys>().air_net_event(e);        // (the aircraft players fly: weapons, flares, missiles, damage - air_combat.cpp)
        } else if (e.kind == net::Event::Hit) {
            // (where and from where they were hit: the push their body gets if this kills them)
            for (auto& a : eng.mp_->avatars)
                if (a.id == e.to) {
                    a.hit_pos = glm::vec3(e.a[0], e.a[1], e.a[2]); a.hit_dir = glm::vec3(e.b[0], e.b[1], e.b[2]);
                    a.hit_power = std::min(e.v/kHitDamage,1.35f); a.hit_age = 0.0f;
                    if (e.from != eng.net_->id()) eng.sys<BodySys>().avatar_wound(a,a.hit_pos,a.hit_dir);
                    ++a.hit_seq;
                }
            if (e.to == eng.net_->id() && eng.mp_->health > 0.0f) {
                eng.mp_->health -= e.v;
                ++eng.body_hit_seq_;
                eng.body_hit_dir_ = glm::vec3(e.b[0], e.b[1], e.b[2]);
                eng.mp_->hurt = 1.0f;
                if (eng.audio_) eng.audio_->play_local(ClipID::Impact, 0.8f);
                if (eng.mp_->health <= 0.0f) {
                    net::Event d{}; d.kind = net::Event::Death; d.from = eng.net_->id(); d.to = e.from;
                    eng.net_->send_event(d);
                    mp_feed(eng.net_->name_of(e.from) + " killed " + eng.net_->name_of(eng.net_->id()));
                    // (killed at the wheel: out of the car first - it stays where it is, on its
                    //  wheels with the handbrake on; the view no longer follows it - jeep.cpp)
                    if (eng.jeep_driving() || eng.sys<CarSeatsSys>().car_entry_busy()) eng.jeep_use(true);
                    if (eng.jeep_ride_ >= 0) eng.jeep_use(true);
                    // Respawn where this session started.
                    eng.player_.position = eng.mp_->spawn;
                    eng.player_.velocity = glm::vec3(0.0f);
                    // (and nothing of the life before carried over: the view no longer blends from
                    //  the death spot for a frame, no flying, crouching, step smoothing or reload)
                    eng.prev_player_position_ = eng.player_.position;
                    eng.player_.crouch_factor = 0.0f;
                    eng.player_.step_smooth_offset = 0.0f; eng.player_.step_smooth_vel = 0.0f; eng.player_.step_smooth_prev = 0.0f;
                    eng.player_.on_ground = false;
                    eng.fly_mode_ = false;
                    eng.body_reload_left_ = 0.0f;
                    eng.mp_->health = 100.0f;
                    eng.sys<CustodySys>().wanted_died(eng.net_->id());                // (WANTED: death clears the stars)
                }
            }
        } else if (e.kind == net::Event::Airstrike) {
            eng.sys<SmokeSys>().spawn_airstrike(glm::vec3(e.a[0], e.a[1], e.a[2]), glm::normalize(glm::vec3(e.b[0], e.b[1], e.b[2]) + glm::vec3(1e-5f, 0.0f, 0.0f)), true);
            mp_feed(eng.net_->name_of(e.from) + " called an airstrike");
        } else if (e.kind == net::Event::Death) {
            for (auto& a : eng.mp_->avatars) if (a.id == e.from) a.die = true;      // their body falls where it is (ragdoll.cpp)
            eng.sys<CustodySys>().wanted_died(e.from);                            // (WANTED: the host clears his stars)
            if (e.to == eng.net_->id()) ++eng.mp_->kills;
            mp_feed(eng.net_->name_of(e.to) + " killed " + eng.net_->name_of(e.from));
        } else if (e.kind == net::Event::CarEntry) {
            eng.sys<CarSeatsSys>().car_entry_event(e);                            // another player begins to get into or out of a car (car_entry.cpp)
        } else if (e.kind == net::Event::CarImpact) {
            eng.sys<CarCrashSys>().car_impact_event(e);                           // another machine's car struck an NPC car (car_damage.cpp)
        } else if (e.kind == net::Event::CarTilt) {
            // (crashes round 6: an NPC car struck by another machine's cage tips here as there - engine/car_tilt_net.h; stepped on between)
            car_tilt::State s;
            if (eng.cars_x_ && car_tilt_net::unpack(e.a, e.b, s))
                for (const NpcCar& nc : eng.npc_cars_) if (nc.agent == int(e.to) && nc.car) {
                    CarTilt& T = eng.cars_x_->tilt[nc.car];
                    if (T.c.mass <= 0.0f || T.zmid == 0.0f) { float hx, z0, z1; nc.car->body_box(hx, z0, z1); T.zmid = 0.5f * (z0 + z1); T.c.mass = nc.car->tune.mass; T.c.com_h = nc.car->tune.com_height; T.c.half_track = 0.85f * hx; T.c.half_wb = 0.31f * (z1 - z0); }
                    T.handoff={};
                    T.s = s;
                    if (static const bool lg7 = std::getenv("VIBE_LOG_CRASH4") != nullptr; lg7) log::infof("[crash7] told a struck car's tilt: NPC car %u pitch %+.1f roll %+.1f deg%s", e.to, double(s.pitch * 57.3f), double(s.roll * 57.3f), s.lying ? " (lying)" : "");
                    break;
                }
        } else if (e.kind == net::Event::CarFx) {
            eng.sys<CarCrashSys>().car_crashfx_event(e);                          // a car's wheel off, pane, fire as its owner tells it (car_crashfx.cpp)
        } else if (e.kind == net::Event::Rocket) {
            eng.sys<RocketSys>().rocket_net_event(e);                           // another player's launch (rocket.cpp)
        } else if (e.kind == net::Event::NpcHit || e.kind == net::Event::NpcHold || e.kind == net::Event::NpcCarTake || e.kind == net::Event::NpcCarTaken || e.kind == net::Event::NpcCarPush) {
            eng.sys<InjurySys>().npc_event(e);
        } else if (e.kind == net::Event::Leave) {
            mp_feed("a player left");
        }
    }

    eng.sys<CarSeatsSys>().npc_taken_tick(dt);

    // ---- avatars: one slot per remote player ----
    for (const auto& p : eng.net_->players()) {
        const auto it = eng.mp_->presence.find(p.id);
        if (it == eng.mp_->presence.end()) continue;
        MpAvatar* av = &eng.mp_->avatars[it->second.slot];
        av->present = p.fresh;
        if (!p.fresh) { av->drawn = false; av->fresh_pose = true; continue; }
        av->st = net::local_position(p.state);
        // (the car they ride in: by its key - net_state.h car_index_for; the sender's number is a hint. No car here
        //  with that key: not seated in another car)
        {
            const int hint = (av->st.weapon >> 2) - 1;
            const int ci = net::car_index_for(av->st.ride_key, hint, int(eng.jeep_all_.size()), [&](int i) { return eng.jeep_all_[size_t(i)]->net_key; });
            av->ride = ci >= 0 ? ci + 1 : 0;
        }
        // VIBE_LOG_CAR_TRUTH=1: where a remote player on foot is SHOWN, every frame (the sender's TX lines: mp_update;
        // tools/dev/car_truth.pl, the player as "car" 900)
        if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr && av->ride == 0) {
            const double wall = eng.frame_clock_s_ * 1000.0 + (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count() - glfwGetTime() * 1000.0);
            log::infof("[cartruth] SH %.3f 900 %.3f %.3f %.3f %.2f 0 0", wall, double(av->st.px), double(av->st.py), double(av->st.pz), double(std::hypot(av->st.vx, av->st.vz)));
        }
        av->pistol = av->st.pistol;
        av->st.weapon &= 3;
        if (av->st.weapon == 0) av->st.weapon = 4;
        av->teleported = av->teleported || p.teleported;
    }

}

// The other players: each has an animator of its own, told what the network says about them
// (interpolated ~100 ms in the past). Their pose is reconstructed here from position, velocity,
// view, movement keys, stance, what they hold and their shot counter - no pose data is received.
// Nothing of the local player's state is involved.
void MultiplayerSys::mp_pose_avatars(float dt) {
    if (!eng.net_ || eng.body_bones_.empty() || !eng.anim_set_.ok()) return;
    CPU_SCOPE("remote bodies");
    dt = glm::clamp(dt, 0.0f, 0.1f);
    const glm::vec3 cam = eng.current_frame_view_.eye_pos;
    const float tan_half = eng.current_frame_view_.proj[1][1] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[1][1]) : 0.7f;
    static_assert(kSkinCharacters >= net::kMaxPlayers + 40);
    struct Posed { MpAvatar* a; anim::CharacterAnimationInput in; net::RemoteFrame rf; bool skip; float distance; int mesh_floor; };
    net::CrowdRank visible[net::kMaxPlayers];
    int n_visible = 0;
    static const int kForceLod = std::getenv("VIBE_ANIM_LOD") ? std::atoi(std::getenv("VIBE_ANIM_LOD")) : -1;
    // Keep animation inputs off the frame stack, sized to actual occupants.
    static thread_local std::vector<Posed> posed;
    posed.clear();
    int n_posed = 0;
    int detailed_wings = 0;
    vibe::fn_part([&] {
    for (auto& a : eng.mp_->avatars) {
        a.drawn = false;
        auto& wing = eng.mp_->wings[size_t(&a - eng.mp_->avatars.data())];
        if (wing.id && (!a.id || a.teleported || a.id != wing.id)) wing = {};
        if (!a.id || !a.present) continue;
        a.recoil_t = std::max(0.0f, a.recoil_t - dt);
        a.muzzle_t = std::max(0.0f, a.muzzle_t - dt);
        a.combat_t += dt;
        a.hit_age += dt;
        a.palette_prev = a.fresh_pose ? -1 : a.palette;       // (a pose from nowhere has no motion)
        a.palette = -1;
        if (!a.animator) {
            a.animator = std::make_unique<anim::CharacterAnimator>(eng.anim_set_);
            body_drive::tune_new(*a.animator, eng.anim_set_.db);      // (the player's own tuning, as the own body's animator: anim/player_tuning.h)
            eng.sys<BodySys>().apply_anim_tuning(a.animator->tuning);
            a.fresh_pose = true;
        }
        // Killed: for a moment the body still stands where it was hit and buckles (they themselves
        // are at their spawn already); then it is the physics'. Until then it is posed from the
        // state it had, slowing down.
        static const float kDying = std::getenv("VIBE_DYING") ? float(std::atof(std::getenv("VIBE_DYING"))) : 0.38f;
        if (a.die && a.dying_t < 0.0f && kDying > 0.0f && !a.fresh_pose) { a.die = false; a.dying_t = 0.0f; a.dying_st = a.st; }
        if (a.dying_t >= 0.0f) {
            a.dying_t += dt;
            net::PlayerState& d = a.dying_st;
            const float k = std::exp(-dt * 5.0f);
            d.vx *= k; d.vz *= k;
            if (d.flags & net::kFlagGround) d.vy = 0.0f; else d.vy -= eng.game_.gravity * dt;
            d.px += d.vx * dt; d.py += d.vy * dt; d.pz += d.vz * dt;
            d.flags = uint8_t(d.flags & ~(net::kFlagAim | net::kFlagReload | net::kFlagTeleport));
            if (a.dying_t >= kDying) { a.die = true; }                  // hand over below, with this pose
        }
        const bool dying = a.dying_t >= 0.0f;
        const net::PlayerState& s = dying ? a.dying_st : a.st;
        anim::CharacterAnimationInput in;
        // (2026-12-13, protocol 56) DRIVEN AS HIS OWN THIRD-PERSON BODY (engine/body_drive.h; net_anim.h remote_body_input):
        // the hips to the travel unless aiming or just fired, the chest's twist and the bore to the aim point, the wish as
        // the keys or the stick ask it, the shouldered pose when aiming - and the player's tuning with the walk band
        body_drive::Aim aim;
        net::RemoteFrame rf = net::remote_body_input(eng.mp_->bodies[size_t(&a - eng.mp_->avatars.data())], s, dt, (a.fresh_pose || a.teleported) && !dying, in, &aim);
        body_drive::tune_frame(*a.animator, in.aiming);
        in.body_rest = eng.people_ ? eng.people_->rest_of(eng.sys<BodySys>().player_mh_build(s.body)) : std::span<const glm::vec3>();      // (the gun is held by that body's own arms: character_animator.cpp arms)
        if (a.animator) {                   // (... and the same low ready, hip fire, recoil, sight and muzzle as the own third-person body: tps.cpp)
            const bool rifle_held = (s.weapon & 3) == 2 || s.weapon == 4;
            a.animator->weapon = anim::default_rifle();  // Clear pistol grip and sight offsets, including when a seat changes.
            if (s.weapon == 4) anim::fit_rook(a.animator->weapon);
            else if (s.pistol) eng.sys<BodySys>().held_pistol_def(a.animator->weapon);
            else eng.sys<BodySys>().held_weapon_def(a.animator->weapon, rifle_held, true);      // (2026-12-10: also the fore-end of the gun they hold - tps.cpp)
        }
        if (in.swimming) {      // (the water over them as it is drawn here; well over it they are on their way out: game/swim.h)
            const glm::vec2 wl = eng.sys<RestSys>().swim_surface(rf.eye, glm::vec3(std::sin(in.facing_yaw), 0.0f, -std::cos(in.facing_yaw)));
            if (rf.eye.y - wl.x > 0.85f) in.swimming = false;
            else body_drive::water(in, wl.x, wl.y, rf.eye, glm::vec3(rf.model[3]));
        }
        if (dying) in.dying = glm::clamp(a.dying_t / std::max(kDying, 1e-3f), 0.0f, 1.0f);
        // At the wheel of a car: in its seat, hands on the wheel, as the local driver is posed
        // (player_body.cpp). The car is where its own states put it (jeep_net_receive), so the
        // driver and the car cannot come apart; what is sent as this player's position while
        // driving is their camera, behind the car, and is not used.
        a.seated = false;
        // Getting into or out of a car: the same plan as on their machine (car_entry.cpp; Event::CarEntry)
        in.dt = dt;
        if (glm::mat4 m; !dying && eng.sys<CarSeatsSys>().car_entry_pose(a.id, in, m)) {
            rf.model = m;
            rf.eye = glm::vec3(m * glm::vec4(0.0f, 1.55f, 0.0f, 1.0f));
            rf.view_inv = m; rf.view_inv[3] = glm::vec4(rf.eye, 1.0f);
            a.seated = true;                               // (nothing in their hands)
            const glm::vec3 mid(m * glm::vec4(0.0f, 0.9f, 0.0f, 1.0f));
            a.st.px = mid.x; a.st.py = mid.y; a.st.pz = mid.z;
        }
        anim::CharacterAnimationInput::SeatExtras seat_more;
        if (glm::mat4 hip; !dying && !a.seated && (eng.sys<CarSeatsSys>().jeep_seat_of(a.id, hip, in.seat_hand_l, in.seat_hand_r, in.seat_legs, &seat_more) ||
                                     (a.ride > 0 && eng.sys<CarSeatsSys>().ride_seat_pose(a.ride - 1, float(s.lean) / 255.0f, s.yaw, s.pitch, hip, in.seat_hand_l, in.seat_hand_r, in.seat_legs, &seat_more)))) {
            const anim::IAnimationRuntime& art = *eng.anim_set_.runtime;
            const int hj = art.rig()[anim::Role::Hips];
            const glm::vec3 rest = hj >= 0 ? art.skeleton().rest_pos[size_t(hj)] : glm::vec3(0.0f, 0.95f, 0.0f);
            rf.model = net::player_body_frame(hip) * glm::translate(glm::mat4(1.0f), -rest);      // (their smaller body, its hips on the seat)
            const glm::mat4 inv = glm::inverse(rf.model);
            in.take_seat(seat_more, inv);
            in.seat_hand_l = glm::vec3(inv * glm::vec4(in.seat_hand_l, 1.0f));
            in.seat_hand_r = glm::vec3(inv * glm::vec4(in.seat_hand_r, 1.0f));
            in.seated = true;
            rf.eye = glm::vec3(hip * glm::vec4(0.0f, 0.62f, 0.0f, 1.0f));
            rf.view_inv = hip; rf.view_inv[3] = glm::vec4(rf.eye, 1.0f);
            if (a.ride > 0) { const float l = float(s.lean) / 255.0f; eng.sys<CarSeatsSys>().ride_lean_layer(a.ride - 1, l, l >= a.lean_last, in); a.lean_last = l; }
            a.seated = true;
            // (where a shot finds them: in the seat)
            const glm::vec3 mid(hip * glm::vec4(0.0f, 0.25f, 0.0f, 1.0f));
            a.st.px = mid.x; a.st.py = mid.y; a.st.pz = mid.z;
            // (a passenger leaned out of the window: the gun in the hands along the aim, drawn; a shot finds the
            //  chest out there - car_entry.cpp ride_seat_pose)
            if (a.ride > 0 && s.lean > 128) {
                const glm::vec3 f(std::sin(s.yaw) * std::cos(s.pitch), std::sin(s.pitch), -std::cos(s.yaw) * std::cos(s.pitch));
                glm::vec3 r = glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f));
                r = glm::length(r) > 1e-3f ? glm::normalize(r) : glm::vec3(1.0f, 0.0f, 0.0f);
                rf.eye = glm::vec3(hip * glm::vec4(0.0f, 0.70f, 0.0f, 1.0f));
                rf.view_inv = glm::mat4(glm::vec4(r, 0.0f), glm::vec4(glm::cross(r, f), 0.0f), glm::vec4(-f, 0.0f), glm::vec4(rf.eye, 1.0f));
                a.seated = false;
                const glm::vec3 chest(hip * glm::vec4(0.0f, 0.45f, 0.0f, 1.0f));
                a.st.px = chest.x; a.st.py = chest.y; a.st.pz = chest.z;
            }
        }
        // ON A SEAT (protocol 53: state/player_seat.h seat_from_net; player/seat_body.h): sitting down, seated, lying, getting
        // up as on their own machine - here always the clips and the lying pose (remote players are on motion matching)
        if (!dying && !a.seated) {
            const PlayerSeat ps = seat_from_net(s);
            static std::unordered_map<uint32_t, seat_body::Loop> loops;
            if (ps.active) {
                const anim::IAnimationRuntime& srt = *eng.anim_set_.runtime;
                const int shj = srt.rig()[anim::Role::Hips];
                const glm::vec3 hips_rest = shj >= 0 ? srt.skeleton().rest_pos[size_t(shj)] : glm::vec3(0.0f, 0.95f, 0.0f);
                in.dt = dt;
                const seat_body::Result sr = seat_body::apply(ps, srt, hips_rest, loops[a.id], dt, false, rf.model, in);
                if (sr.posed) {
                    in.held = anim::HeldItem::None; in.aiming = false;
                    if (sr.lying) {
                        rf.eye = glm::vec3(sr.lp.hip * glm::vec4(0.0f, 0.62f, 0.0f, 1.0f));
                        rf.view_inv = sr.lp.hip; rf.view_inv[3] = glm::vec4(rf.eye, 1.0f);
                    }
                }
            } else {
                loops.erase(a.id);
            }
        }
        // DANCING in the club, as on their own machine (player_body.cpp): the dance they chose, on the beat heard here
        if (const PlayerDance pd = eng.sys<PartySys>().party_dance_of(s.dance, a.id); pd.clip && !dying && !a.seated && !(s.seat & 0x80u))
            if (const anim::ClipId id = eng.anim_set_.runtime->find_clip(pd.clip); id >= 0) {
                in.action_clip = id; in.action_time = pd.share * eng.anim_set_.runtime->clip(id).duration; in.action_mirror = false; in.action_in_place = true;
                in.velocity = in.desired_velocity = glm::vec3(0.0f); in.held = anim::HeldItem::None; in.aiming = false; in.has_look_at = false;
            }
        const bool flying = !dying && !a.die && !a.seated && s.wing.active && net::can_show_wing(s);
        const bool detail = flying && detailed_wings < 4 && glm::distance(rf.eye,cam) < (wing.cloth ? 68.f : 55.f);
        if (detail) ++detailed_wings;
        wing.update(flying ? a.id : 0,s,rf.eye,dt,detail);
        if (wing.id) {
            rf.model = parachute_pose::body(wing.flight,rf.eye,game::Player::kBodyEyeHeight*game::Player::kBodyScale);
            in.held = anim::HeldItem::None;
            in.aiming = false;
            parachute_pose::grip(in,rf.model,wing.flight,rf.eye);
            if (static const bool trace = std::getenv("VIBE_LOG_TPS") != nullptr; trace && eng.frame_number_ % 30 == 0)
                log::infof("[chute] peer %u fill %.2f bank %.2f cloth %d",wing.id,s.wing.fill,s.wing.bank,int(detail));
        }
        const glm::vec3 eye = rf.eye;
        const glm::mat4 model = rf.model;

        // Level of detail: by size on screen, whether in view, and whether we are fighting them.
        anim::LodInput li;
        li.distance = glm::length(eye - cam);
        li.screen_height = float(eng.swapchain_extent_.height);
        li.tan_half_fov_y = tan_half;
        {
            const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(eye - glm::vec3(0.0f, 0.7f, 0.0f), 1.0f);
            const float m = 1.25f * c.w + 1.5f;                     // generous: limbs, and what turns into view next frame
            li.in_view = c.w > -1.5f && std::abs(c.x) < m && std::abs(c.y) < m;
        }
        li.combat = a.combat_t < 4.0f;
        li.previous = a.lod;
        a.lod = kForceLod >= 0 ? glm::clamp(kForceLod, 0, 3) : anim::select_lod(li);
        if (a.lod < 3)
            visible[n_visible++] = {net::crowd_priority(li.distance, li.combat || dying, li.previous), a.id, n_posed};

        in.dt = dt;
        const bool reloading = in.reloading;
        if (reloading && !a.was_reloading) ++a.reload_seq;          // a reload began (the flag is state: it survives lost packets)
        a.was_reloading = reloading;
        in.reload_seq = a.reload_seq;
        in.variation = a.id;
        if (a.lod <= 1) {
            if (auto target=eye_contact::nearest(eye,a.id,eng.player_eye_drawn_,eng.mp_->avatars)) {
                in.has_look_at=true;
                in.look_at=glm::vec3(glm::inverse(model)*glm::vec4(*target,1.f));
            }
        }
        in.hit_seq = a.hit_seq;
        in.hit_power = a.hit_power;
        {   // (world -> their model space: +x their right, -z the way the body faces)
            const float sy = std::sin(aim.yaw), cy = std::cos(aim.yaw);
            in.hit_dir = glm::vec3(a.hit_dir.x * cy + a.hit_dir.z * sy, a.hit_dir.y, a.hit_dir.x * sy - a.hit_dir.z * cy);
            in.hit_dir.z = -in.hit_dir.z;
        }
        // (and the bullet's push where it struck: CharacterAnimator::impact_layer)
        in.impact_seq = a.hit_seq;
        in.impact_point = glm::vec3(glm::inverse(model) * glm::vec4(a.hit_pos, 1.0f));
        in.impact_dir = glm::mat3(glm::inverse(model)) * a.hit_dir;
        in.impact_power = a.hit_age < 0.5f ? std::max(a.hit_power, 0.5f) : 0.0f;
        in.teleported = (a.teleported || a.fresh_pose) && !dying;        // (the respawn is not this body's)
        if (a.seated) in.teleported = false;
        a.teleported = false;
        in.lod = a.lod;

        Posed& r = posed.emplace_back();
        ++n_posed;
        r.a = &a;
        r.in = in;
        r.rf = rf;
        r.distance = li.distance;
        r.mesh_floor = 0;
        r.skip = false;
        if (a.lod >= 3) {
            a.pose_rows.clear();
            r.in.dt += a.skip_dt;
            a.skipped = 0;
            a.skip_dt = 0.f;
        }
    }
    });
    std::sort(visible, visible + n_visible);
    int reused = 0;
    for (int i = 0; i < n_visible; ++i) {
        auto& r = posed[visible[i].index];
        auto& a = *r.a;
        const bool reacting = a.combat_t < 4.f || a.dying_t >= 0.f || a.hit_age < .5f || a.die;
        const auto detail = net::crowd_detail(a.lod, kForceLod >= 0 ? 0 : i, r.distance, reacting);
        r.in.lod = a.lod = detail.lod;
        r.mesh_floor = detail.mesh_floor;
        r.skip = !a.fresh_pose && !r.in.teleported && !a.pose_rows.empty() &&
                 net::reuse_pose(detail.period, a.id, eng.frame_number_, a.skipped, a.skip_dt + dt);
        if (r.skip) { ++a.skipped; a.skip_dt += dt; ++reused; }
        else { r.in.dt += a.skip_dt; a.skipped = 0; a.skip_dt = 0.f; }
    }
    // Every animator that has a pose to make this frame, at once (job threads), ...
    {
        PoseJob jobs[net::kMaxPlayers];
        int nj = 0;
        for (int i = 0; i < n_posed; ++i) if (!posed[i].skip) jobs[nj++] = { posed[i].a->animator.get(), &posed[i].in, game::Player::kBodyScale };      // (a player's soldier: net_anim.h player_body_frame)
        eng.sys<BodySys>().pose_update_all(jobs, nj);
    }
    // ... then each taken over in turn: palette, where what they carry is, a death.
    vibe::fn_part([&] {
    for (int pi = 0; pi < n_posed; ++pi) {
        Posed& r = posed[pi];
        MpAvatar& a = *r.a;
        anim::CharacterAnimationInput& in = r.in;
        const net::RemoteFrame& rf = r.rf;
        const net::PlayerState& s = a.dying_t >= 0.0f ? a.dying_st : a.st;
        const glm::vec3 eye = rf.eye;
        const glm::mat4 model = rf.model;
        if (r.skip) {
            a.palette = eng.sys<BodySys>().body_push_rows(a.pose_rows);
        } else {
            // (the limb guard - people/limb_guard.cpp: near and seen, the body alone; the hands on a rifle are left there)
            anim::limb::World lw;
            lw.weight = a.lod < 3 ? eng.sys<LimbsSys>().limb_guard_weight(glm::vec3(model[3]) + glm::vec3(0.0f, 0.9f, 0.0f)) : 0.0f;
            if (in.held != anim::HeldItem::None || in.seated) lw.skip_arms = 3;
            lw.free_feet = in.seated;
            a.build = uint8_t(eng.sys<BodySys>().player_mh_build(s.body));      // (protocol 48: the soldier, or the MetaHuman this player chose - when this machine has its files)
            a.outfit = s.outfit;                             // (protocol 54: ... in the outfit he chose; one this cast has not got is drawn as his first - people_mh_player_look)
            eng.sys<BodySys>().pose_finish(*a.animator, in, a.lod >= 3 ? nullptr : &a.palette, &a.pose_rows, a.build, &lw);
            a.weapon_offset = net::held_offset_scaled(a.animator->weapon_offset());
            a.fire_offset = net::held_offset_scaled(a.animator->weapon_fire_offset());
        }
        if (in.swimming && !r.skip) eng.sys<RestSys>().swim_stroke(*a.animator, model, in.velocity, false);
        a.prev_model = a.fresh_pose ? model : a.model;
        a.fresh_pose = false;
        a.model = model;
        if (a.die) {
            const bool was_dying = a.dying_t >= 0.0f;
            a.dying_t = -1.0f;
            if (was_dying) { a.fresh_pose = true; a.teleported = true; }      // (the living player is somewhere else by now)
            // Killed: this pose, with the speed they had, goes to the physics; the push comes
            // from the shot that did it (if we saw it), at the part of the body it hit.
            a.die = false;
            if (a.lod >= 3) { in.lod = 2; in.dt = 0.0f; eng.sys<BodySys>().pose_character(*a.animator, in, nullptr, nullptr, game::Player::kBodyScale); }       // (unseen: a pose is needed now)
            const bool seen = a.hit_age < 1.0f && glm::dot(a.hit_dir, a.hit_dir) > 0.5f;
            eng.sys<InjurySys>().corpse_spawn(model, glm::mat4(glm::vec4(std::cos(s.yaw), 0.0f, std::sin(s.yaw), 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f),
                                          glm::vec4(-std::sin(s.yaw), 0.0f, std::cos(s.yaw), 0.0f), glm::vec4(eye, 1.0f)),
                         in.velocity, seen ? a.hit_pos : eye - glm::vec3(0.0f, 0.4f, 0.0f),
                         seen ? a.hit_dir : glm::vec3(0.0f), seen ? std::max(a.hit_power, 0.5f) : 0.0f, nullptr, &a);
            a.wounds = {}; a.wound_next = 0;
        }
        a.view_inv = rf.view_inv;          // their camera: where their gun and head are drawn from
        a.eye = eye;
        a.mesh_lod = std::max(r.mesh_floor, eng.sys<BodySys>().body_mesh_lod(eye, a.mesh_lod));
        a.drawn = a.lod < 3 && a.palette >= 0;
    }
    });
    static const bool net_log = std::getenv("VIBE_LOG_NET") != nullptr;
    if (net_log && n_posed && eng.frame_number_ % 60 == 0) {
        int drawn = 0;
        for (const auto& r : posed) drawn += r.a->drawn;
        log::infof("[netcrowd] present=%d visible=%d drawn=%d reused=%d palettes=%u", n_posed, n_visible, drawn, reused, eng.body_palette_used_);
    }
    static const bool anim_log = std::getenv("VIBE_ANIM_LOG") != nullptr;     // (read once: this runs every frame)
    if (anim_log && eng.frame_number_ % 20 == 0) {
        // (what each remote animator is doing: the evidence for a two-instance run)
        for (const auto& a : eng.mp_->avatars) {
            if (!a.id || !a.animator) continue;
            const anim::AnimDebug& d = a.animator->debug();
            log::infof("[anim] remote %u: L%d %s clip %s  speed %.2f rate %.2f  air %s  contact %d%d  pos %.1f %.1f %.1f", a.id, a.lod, d.mode,
                       d.clip >= 0 ? eng.anim_set_.runtime->clip(d.clip).name.c_str() : "-", d.speed, d.rate, anim::air_phase_name(d.air_phase),
                       int(d.contact[0]), int(d.contact[1]), a.st.px, a.st.py, a.st.pz);
            // (2026-12-13, lananim: how the copy is driven - the hips against the aim and the travel, the bore against the
            //  aim point; held against the sender's "[tps] aim:" lines of VIBE_LOG_TPS)
            const body_drive::Drive dv = net::drive_from_state(a.st);
            const body_drive::Facing& fc = eng.mp_->bodies[size_t(&a - eng.mp_->avatars.data())].facing;
            float bore = -1.0f;
            if (dv.aim_dist > 0.0f) {
                const glm::vec3 mz(a.model * glm::vec4(a.animator->muzzle_position(), 1.0f)), md = glm::normalize(glm::mat3(a.model) * a.animator->muzzle_direction());
                bore = glm::degrees(std::acos(glm::clamp(glm::dot(md, glm::normalize(body_drive::aim_point(dv) - mz)), -1.0f, 1.0f)));
            }
            log::infof("[anim] remote %u drive: hips %.0f aim %.0f deg (pitch %.0f, point %.1f m), travel %.0f deg at %.2f m/s, wish %.2f m/s%s%s, on the aim %.2f, %s; bore off the aim point %.1f deg",
                       a.id, double(glm::degrees(fc.body_yaw)), double(glm::degrees(body_drive::wrap_pi(dv.aim_yaw))), double(glm::degrees(dv.aim_pitch)), double(dv.aim_dist),
                       double(glm::degrees(std::atan2(dv.velocity.x, -dv.velocity.z))), double(std::hypot(dv.velocity.x, dv.velocity.z)), double(glm::length(dv.wish)),
                       dv.sprint ? " sprint" : "", dv.aiming ? " AIMING" : "", double(fc.aim_w), fc.faces_view ? "faces the aim" : "faces its travel", double(bore));
        }
    }
    if (anim_log && eng.frame_number_ % 120 == 0) {
        const net::Session::Stats& ns = eng.net_->stats();
        log::infof("[anim] bodies: animation %.3f ms, skinning %.3f ms this frame; levels 0/1/2/3 = %d/%d/%d/%d; net tx %llu B rx %llu B, dup events %u",
                   eng.anim_ms_, eng.skin_ms_, eng.anim_lod_count_[0], eng.anim_lod_count_[1], eng.anim_lod_count_[2], eng.anim_lod_count_[3],
                   static_cast<unsigned long long>(ns.tx_bytes), static_cast<unsigned long long>(ns.rx_bytes), ns.duplicate_events);
    }
}

void MultiplayerSys::draw_remote_players(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!eng.net_) return;
    const float sv_recoil = eng.recoil_timer_, sv_muzzle = eng.muzzle_flash_timer_;
    const int sv_weapon = eng.weapon_; const bool sv_flash = eng.flashlight_on_;
    for (auto& a : eng.mp_->avatars) {
        if (!a.id || !a.drawn) continue;
        // (a player who flies an aircraft is in its cockpit: not drawn standing there - pilot.cpp)
        bool flying = false;
        if (eng.spacejet_)
            for (const auto& f : eng.spacejet_->flights)
                if (f.flyable && !f.dead && f.pilot == 2 && f.owner == a.id) flying = true;
        if (flying) continue;
        // What they hold, as replicated: the laser gun, the tablet or the rifle (a torch is not drawn for others).
        eng.recoil_timer_ = a.recoil_t; eng.muzzle_flash_timer_ = a.muzzle_t; eng.weapon_ = a.st.weapon == 4 || a.st.weapon <= 2 ? a.st.weapon : 0; eng.flashlight_on_ = false;
        a.unarmed = (a.st.weapon & 3) == 3;      // (weapon 3: empty hands - game/weapon_select.h)
        eng.mp_->draw = &a;
        eng.sys<PropsSys>().draw_viewmodel(cmd, vp, a.view_inv);
        eng.mp_->draw = nullptr;
    }
    eng.recoil_timer_ = sv_recoil; eng.muzzle_flash_timer_ = sv_muzzle; eng.weapon_ = sv_weapon; eng.flashlight_on_ = sv_flash;
}

// Weather + clock are one shared state. Whoever changes it (a weather
// button, the clock) tells the host; the host tells everybody, at once and
// again every second. Every machine then runs the same transition from the
// same moment (environment.cpp eases toward the same targets at the same rate).
void MultiplayerSys::mp_sync_world(float dt) {
    auto snapshot = [&]() {
        net::WorldState w{};
        w.weather_on = eng.rt_.weather_enabled; w.day_night = eng.rt_.day_night_enabled;
        w.preset = int8_t(eng.rt_.weather_preset); w.manual = eng.rt_.weather_manual;
        w.season = int8_t(eng.rt_.season); w.transition_s = eng.rt_.weather_transition_s;
        w.time_of_day = eng.rt_.time_of_day; w.day_len_min = eng.rt_.day_length_minutes; w.change_min = eng.rt_.weather_change_minutes;
        const float* t = &eng.wx_tgt_.cover; const float* c = &eng.wx_site_.cover;
        for (int i = 0; i < 9; ++i) { w.tgt[i] = t[i]; w.cur[i] = c[i]; }
        w.at[0] = eng.rt_.weather_at_x; w.at[1] = eng.rt_.weather_at_z;
        return w;
    };
    auto same_choice = [](const net::WorldState& a, const net::WorldState& b) {
        return a.weather_on == b.weather_on && a.day_night == b.day_night && a.preset == b.preset && a.manual == b.manual && a.at[0] == b.at[0] && a.at[1] == b.at[1] &&
               a.season == b.season && a.transition_s == b.transition_s &&
               a.day_len_min == b.day_len_min && a.change_min == b.change_min;
    };
    const bool host = eng.net_->role() == net::Role::Host, client = eng.net_->role() == net::Role::Client;
    if (!client) eng.mp_->host_tgt_valid = false;
    // (2026-12-05 late: THIS MACHINE'S OWN WORLD. A client's settings file keeps what it had before the session -
    //  mp_world_swap_own puts it in place while the file is written - and it comes back when the session ends)
    if (!client && !host && eng.mp_->own_valid) {
        const net::WorldState& o = eng.mp_->own;
        eng.rt_.weather_enabled = o.weather_on != 0;
        if (eng.rt_.weather_preset != o.preset) eng.wx_last_preset_ = -2;
        eng.rt_.weather_preset = o.preset; eng.rt_.weather_manual = o.manual; eng.rt_.season = o.season; eng.rt_.weather_at_x = o.at[0]; eng.rt_.weather_at_z = o.at[1];
        eng.rt_.weather_transition_s = o.transition_s; eng.rt_.weather_change_minutes = o.change_min;
        if (eng.mp_->own_clock_taken) { eng.rt_.day_night_enabled = o.day_night != 0; eng.rt_.day_length_minutes = o.day_len_min; eng.rt_.time_of_day = o.time_of_day; }
        eng.mp_->own_valid = eng.mp_->own_clock_taken = eng.mp_->host_known = false;
        eng.mp_->world_last = snapshot();
        log::infof("[net] the session is over: this machine's own weather and clock again");
    }
    // ---- incoming ----
    net::WorldState in{};
    if (eng.net_->take_world(in)) {
        const net::WorldTake take = net::world_take(client, in);      // (the host's clock only if it has one running: net.h)
        if (client && !eng.mp_->own_valid) { eng.mp_->own = snapshot(); eng.mp_->own_valid = true; }      // (before the host's is taken: what the settings file keeps)
        if (client) { eng.mp_->host_last = in; eng.mp_->host_known = true; eng.mp_->own_clock_taken = eng.mp_->own_clock_taken || take.clock; }
        net::WorldState seen = in;                                    // (what of it is taken: a clock not taken is no change)
        if (!take.clock) { seen.day_night = eng.mp_->world_last.day_night; seen.day_len_min = eng.mp_->world_last.day_len_min; }
        const bool choice_changed = !eng.mp_->world_init || !same_choice(seen, eng.mp_->world_last);
        eng.rt_.weather_enabled = in.weather_on != 0;
        if (take.clock) eng.rt_.day_night_enabled = in.day_night != 0;
        if (eng.rt_.weather_preset != in.preset) eng.wx_last_preset_ = -2;      // start that type (and its clock turn) here too
        eng.rt_.weather_preset = in.preset; eng.rt_.weather_manual = in.manual; eng.rt_.weather_at_x = in.at[0]; eng.rt_.weather_at_z = in.at[1];
        eng.rt_.season = in.season; eng.rt_.weather_transition_s = in.transition_s;
        if (take.clock) eng.rt_.day_length_minutes = in.day_len_min;
        eng.rt_.weather_change_minutes = in.change_min;
        if (client) {
            // The clock: follow the host unless a weather type is turning it right now (both turn it the same way).
            const float d = std::fmod(in.time_of_day - eng.rt_.time_of_day + 36.0f, 24.0f) - 12.0f;
            if (take.clock && eng.wx_clock_target_ < 0.0f && !choice_changed && std::abs(d) > 0.01f) eng.rt_.time_of_day = in.time_of_day;
            float* t = &eng.mp_->host_tgt.cover; float* c = &eng.wx_site_.cover;
            float worst = 0.0f;
            for (int i = 0; i < 9; ++i) { t[i] = in.tgt[i]; worst = std::max(worst, std::abs(c[i] - in.cur[i])); }
            eng.mp_->host_tgt_valid = true;
            if (worst > 0.12f && !choice_changed) for (int i = 0; i < 9; ++i) c[i] = in.cur[i];     // joined late or drifted: take the sky of the host
        } else {
            eng.rt_.time_of_day = in.time_of_day;      // host: a request (the clock set by hand included)
        }
        eng.mp_->world_last = snapshot();
        eng.mp_->world_init = true;
        if (host) { eng.net_->send_world(eng.mp_->world_last); eng.mp_->world_timer = 1.0f; }    // pass the request on now
        return;
    }
    // ---- outgoing ----
    const net::WorldState now_w = snapshot();
    // (the clock was set by hand: more than it can have moved by itself)
    const float moved = std::abs(std::fmod(now_w.time_of_day - eng.mp_->world_last.time_of_day + 36.0f, 24.0f) - 12.0f);
    const bool clock_set = eng.mp_->world_init && eng.wx_clock_target_ < 0.0f && moved > 0.25f;
    const bool changed = eng.mp_->world_init && (!same_choice(now_w, eng.mp_->world_last) || clock_set);
    eng.mp_->world_timer -= dt;
    if (host && (changed || eng.mp_->world_timer <= 0.0f)) { eng.net_->send_world(now_w); eng.mp_->world_timer = 1.0f; }
    else if (client && changed) eng.net_->send_world(net::world_request(now_w, eng.mp_->host_last, eng.mp_->host_known));      // (the host's clock fields while it has none running: net_state.h world_request)
    eng.mp_->world_last = now_w;
    eng.mp_->world_init = true;
}

// save_settings, before and after the file is written: a client's own weather and clock (what it had before the
// session) change places with the host's it shows - the file never keeps the host's world. Called twice: back again.
void MultiplayerSys::mp_world_swap_own() {
    if (!eng.mp_ || !eng.mp_->own_valid) return;
    net::WorldState& o = eng.mp_->own;
    bool on = eng.rt_.weather_enabled; eng.rt_.weather_enabled = o.weather_on != 0; o.weather_on = on;
    int pr = eng.rt_.weather_preset; eng.rt_.weather_preset = o.preset; o.preset = int8_t(pr);
    std::swap(eng.rt_.weather_manual, o.manual);
    std::swap(eng.rt_.weather_at_x, o.at[0]); std::swap(eng.rt_.weather_at_z, o.at[1]);
    int se = eng.rt_.season; eng.rt_.season = o.season; o.season = int8_t(se);
    std::swap(eng.rt_.weather_transition_s, o.transition_s);
    std::swap(eng.rt_.weather_change_minutes, o.change_min);
    if (eng.mp_->own_clock_taken) {
        bool dn = eng.rt_.day_night_enabled; eng.rt_.day_night_enabled = o.day_night != 0; o.day_night = dn;
        std::swap(eng.rt_.day_length_minutes, o.day_len_min);
        std::swap(eng.rt_.time_of_day, o.time_of_day);
    }
}

// The local player fired (called from fire_projectile).

void MultiplayerSys::mp_on_local_fire(glm::vec3 origin, glm::vec3 dir, bool rifle) {
    if (!eng.net_ || eng.mp_->remote_shot) return;
    net::Event e{};
    e.kind = net::Event::Fire; e.from = eng.net_->id();
    e.a[0] = origin.x; e.a[1] = origin.y; e.a[2] = origin.z;
    e.b[0] = dir.x; e.b[1] = dir.y; e.b[2] = dir.z;
    e.v = eng.weapon_ == 3 ? 3.0f : eng.weapon_ == 4 ? 2.0f : rifle ? 1.0f : 0.0f;                     // which gun: the others draw and hear it
    net::chart_event(e,true);
    eng.net_->send_event(e);
}

// A local bolt moved from a to b this tick: did it pass through another
// player? Tested against where that player is DRAWN on this machine - what
// the shooter aimed at - so a hit on screen is a hit.
bool MultiplayerSys::mp_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit) {
    if (!eng.net_ || !(glm::dot(b-a,b-a)>1e-10f)) return false;
    MpAvatar* target = nullptr;
    bodyhit::Contact closest;
    for (auto& av : eng.mp_->avatars) {
        if (!av.id || !av.present || av.die || av.dying_t >= 0.f) continue;
        const glm::vec3 c(av.st.px,av.st.py,av.st.pz);
        const glm::vec3 margin(av.ride > 0 ? 4.f : 1.65f);
        float t = 0.f;
        if (!collision::segment_aabb(a,b,c-margin,c+margin,t) || t > closest.fraction) continue;
        bodyhit::Shape shape;
        if (!eng.sys<BodySys>().avatar_shape(av,shape)) {
            const bool seated = av.ride > 0;
            const auto origin = seated ? av.eye-glm::vec3(0,.76f,0) : c-glm::vec3(0,game::Player::kHalfExtents.y,0);
            shape.fallback(origin,av.st.yaw,seated,0.f,float(av.st.crouch));
        }
        const auto contact = shape.trace(a,b);
        if (contact.fraction < closest.fraction) { closest=contact; target=&av; }
    }
    if (!target) return false;
    auto& av = *target;
    const bodyhit::Site site{closest.zone};
    hit = glm::mix(a,b,closest.fraction);
    const auto bd = glm::normalize(b-a);
    net::Event e{};
    e.kind = net::Event::Hit; e.from = eng.net_->id(); e.to = av.id; e.v = float(site.player_damage());
    e.a[0] = hit.x; e.a[1] = hit.y; e.a[2] = hit.z;
    e.b[0] = bd.x; e.b[1] = bd.y; e.b[2] = bd.z;
    eng.sys<BodySys>().avatar_wound(av,hit,bd,site);
    av.hit_pos = hit; av.hit_dir = bd; av.hit_power = std::min(e.v/kHitDamage,1.35f); av.hit_age = 0.f; av.combat_t = 0.f;
    ++av.hit_seq;
    net::chart_event(e,true);
    eng.net_->send_event(e);
    eng.mp_->hitmark = .25f;
    return true;
}

void MultiplayerSys::mp_hud() {
    // The hit marker: four ticks round the crosshair for a quarter of a second after a shot
    // of yours landed - on another player, an aircraft or a vehicle (also without a network).
    if (eng.mp_->hitmark > 0.0f && eng.imgui_initialized_) {
        const ImVec2 dsz = ImGui::GetIO().DisplaySize;
        const ImVec2 c(dsz.x * 0.5f, dsz.y * 0.5f);
        const float k = dsz.y / 1080.0f, a = glm::clamp(eng.mp_->hitmark / 0.12f, 0.0f, 1.0f);
        const ImU32 col = IM_COL32(255, 80, 60, int(255.0f * a));
        for (float sx : { -1.0f, 1.0f }) for (float sy : { -1.0f, 1.0f })
            ImGui::GetForegroundDrawList()->AddLine(ImVec2(c.x + sx * 6.0f * k, c.y + sy * 6.0f * k),
                                                    ImVec2(c.x + sx * 13.0f * k, c.y + sy * 13.0f * k), col, 2.0f * k);
    }
    eng.mp_->hitmark = std::max(0.0f, eng.mp_->hitmark - ImGui::GetIO().DeltaTime);
    if (!eng.net_) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    // A GAME OF ANOTHER VERSION ON THE NETWORK (engine/net/version_notice.h, protocol 60): said on the screen of both
    // while it is there - the two never join, and until now only the log said why each kept "searching".
    if (const std::string vn = eng.net_->version_notice(); !vn.empty()) {
        const float wrap = std::min(disp.x * 0.7f, 900.0f);
        const ImVec2 ns = ImGui::CalcTextSize(vn.c_str(), nullptr, false, wrap);
        const ImVec2 n0((disp.x - ns.x) * 0.5f, 64.0f);
        dl->AddRectFilled(ImVec2(n0.x - 12.0f, n0.y - 8.0f), ImVec2(n0.x + ns.x + 12.0f, n0.y + ns.y + 8.0f), IM_COL32(40, 10, 0, 200), 5.0f);
        dl->AddRect(ImVec2(n0.x - 12.0f, n0.y - 8.0f), ImVec2(n0.x + ns.x + 12.0f, n0.y + ns.y + 8.0f), IM_COL32(255, 150, 60, 230), 5.0f);
        dl->AddText(nullptr, 0.0f, n0, IM_COL32(255, 215, 170, 255), vn.c_str(), nullptr, wrap);
    }
    const int others = int(eng.net_->players().size());
    char line[160];
    if (!others && eng.net_->role()==net::Role::Client) {
        std::snprintf(line, sizeof(line), "LAN: connected  |  1 player  |  ping %u ms", eng.net_->ping_ms());
    } else if (others > 0) {
        if (eng.net_->role() == net::Role::Client)
            std::snprintf(line, sizeof(line), "LAN: %s  |  %d players  |  ping %u ms  |  kills %d", eng.net_->role_name(), others + 1, eng.net_->ping_ms(), eng.mp_->kills);
        else
            std::snprintf(line, sizeof(line), "LAN: %s  |  %d players  |  kills %d", eng.net_->role_name(), others + 1, eng.mp_->kills);
    } else {
        std::snprintf(line, sizeof(line), "LAN: %s for other players...", eng.net_->role_name());
    }
    const ImVec2 ts = ImGui::CalcTextSize(line);
    const ImVec2 p0(disp.x - ts.x - 26.0f, 22.0f);
    dl->AddRectFilled(ImVec2(p0.x - 8.0f, p0.y - 4.0f), ImVec2(p0.x + ts.x + 8.0f, p0.y + ts.y + 4.0f), IM_COL32(0, 0, 0, 120), 4.0f);
    dl->AddText(p0, others > 0 ? IM_COL32(150, 255, 170, 255) : IM_COL32(220, 220, 220, 200), line);
    float y = p0.y + ts.y + 12.0f;
    for (const auto& f : eng.mp_->feed) {
        const ImVec2 fs = ImGui::CalcTextSize(f.text.c_str());
        dl->AddText(ImVec2(disp.x - fs.x - 18.0f, y), IM_COL32(255, 255, 255, int(255.0f * glm::clamp(f.ttl, 0.0f, 1.0f))), f.text.c_str());
        y += fs.y + 3.0f;
    }
    if (others > 0) {
        if (eng.mp_->hurt > 0.0f)
            dl->AddRect(ImVec2(0, 0), disp, IM_COL32(255, 30, 20, int(170.0f * eng.mp_->hurt)), 0.0f, 0, 28.0f);
        // Name tags over the other players.
        const glm::mat4 vpm = eng.current_frame_view_.vp;
        for (const auto& a : eng.mp_->avatars) {
            if (!a.id || !a.drawn) continue;
            const glm::vec4 c = vpm * glm::vec4(a.eye + glm::vec3(0.0f, 0.38f, 0.0f), 1.0f);
            if (c.w < 0.3f) continue;
            const ImVec2 sp((c.x / c.w * 0.5f + 0.5f) * disp.x, (c.y / c.w * 0.5f + 0.5f) * disp.y);
            char tag[64];
            std::snprintf(tag, sizeof(tag), "%s  %d", eng.net_->name_of(a.id).c_str(), int(a.st.health));
            const ImVec2 tsz = ImGui::CalcTextSize(tag);
            dl->AddText(ImVec2(sp.x - tsz.x * 0.5f + 1.0f, sp.y - tsz.y + 1.0f), IM_COL32(0, 0, 0, 200), tag);
            dl->AddText(ImVec2(sp.x - tsz.x * 0.5f, sp.y - tsz.y), IM_COL32(255, 235, 150, 255), tag);
        }
    }
}

}  // namespace vibe
