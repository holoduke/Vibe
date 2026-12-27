// CAR HORNS (2026-12-26). When a driver of the traffic sounds his: npc/horn.h. This file says what he sees - a player
// on foot or a player's car in his lane, a red light or a queue that excuses it - and plays it from the car
// (engine/horn_synth.h: three horns, made here); a players' car sounds its own while its driver holds the vehicle
// function key, G (car_taking.cpp car_work_tick; JeepState::siren, which goes over the network as it did for an
// ambulance's siren). Every machine works the traffic's horns out for itself: nothing on the network.
// Who hears one near looks round (npc_world.cpp, the look layer: CarHorns::heard); who walks right in front of the car
// makes haste (World::horn, on the machine that steps the people).
// Hooks: VIBE_NO_HORN=1 none; VIBE_LOG_HORN=1 says who sounds it at whom (2: every near driver once a second); VIBE_TEST_HORN=1 the driven car's is held.
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/car_sound.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/horn_synth.h"
#include "engine/platform_carry.h"
#include "engine/vk_engine/state/multiplayer.h"

namespace vibe {
namespace {

// A horn: full loudness within some 10 m, clearly there at 150 m, gone at 450 m; it starts and stops at once.
constexpr sound_space::Shape kHornShape{ 9.0f, 7500.0f, 450.0f, 0.03f, 80.0f, false, true };
constexpr float kNear = 90.0f;              // m from the eye: drivers further off are not looked at
constexpr size_t kMostVoices = 5;

carhorn::Kind horn_of(int show_kind) {
    switch (show_kind) {
    case npc::kTruck: case npc::kTipper: case npc::kBus: case npc::kTow: case npc::kRoller: return carhorn::Kind::Truck;
    case npc::kHatchback: case npc::kEstate: case npc::kRoadster: return carhorn::Kind::Small;
    default: return carhorn::Kind::Large;
    }
}

}  // namespace

void CarSoundSys::car_horn_tick(float dt) {
    if (!eng.cars_x_ || dt <= 0.0f) return;
    CPU_SCOPE("+uk-horns");
    CarHorns& H = eng.cars_x_->horns;
    static const bool off = std::getenv("VIBE_NO_HORN") != nullptr, lg = std::getenv("VIBE_LOG_HORN") != nullptr;
    static const bool held = std::getenv("VIBE_TEST_HORN") != nullptr;
    for (CarHorns::Heard& h : H.heard) h.t -= dt;
    std::erase_if(H.heard, [](const CarHorns::Heard& h) { return h.t <= 0.0f; });
    for (auto& kv : H.voices) kv.second.live = false;
    const glm::vec3 eye = eng.player_.eye_position();
    const bool here = !off && globe::current().home;

    size_t sounding = 0;
    for (const auto& kv : H.voices) sounding += kv.second.src != 0;
    // One horn this frame: `on` while it sounds.
    auto sound = [&](int key, carhorn::Kind k, glm::vec3 pos, glm::vec3 vel, float yaw, bool on, float level) {
        auto it = H.voices.find(key);
        if (it == H.voices.end()) {
            if (!on || glm::distance(pos, eye) > kHornShape.hear_m || (key < 100000 && sounding >= kMostVoices)) return false;
            it = H.voices.emplace(key, CarHorns::Voice{}).first;
            it->second.kind = int(k);
        }
        CarHorns::Voice& V = it->second;
        V.live = true;
        V.since += dt;
        const bool begins = on && !V.on;
        if (begins) {
            H.heard.push_back({ pos, npc::horn::kLook, V.since > npc::horn::kEarRest ? 0.65f : 0.2f, ++H.seq });
            V.since = 0.0f;
            if (eng.npc_ && !eng.npc_->replica()) eng.npc_->horn(pos, yaw);
        }
        V.on = on;
        V.quiet = on ? 0.0f : V.quiet + dt;
        if (eng.audio_ && eng.audio_->ok()) {
            int& st = H.clip[V.kind];
            if (st == 0) {
                const carhorn::Kind kind = carhorn::Kind(V.kind);
                const char* path = carhorn::path(kind);
                std::error_code ec;
                if (!std::filesystem::exists(path, ec)) siren::write_wav(path, carhorn::make(kind));
                st = std::filesystem::exists(path, ec) ? 1 : -1;
                if (st > 0) eng.audio_->load_clip(ClipID(int(ClipID::HornSmall) + V.kind), path);
            }
            if (st > 0 && !V.src && on) V.src = eng.world_sound_->source_start(ClipID(int(ClipID::HornSmall) + V.kind), kHornShape, true, float(key % 9) * 0.31f);
            // (each car's a little higher or lower: no two alike)
            if (V.src) eng.world_sound_->source_update(V.src, pos, vel, on ? level : 0.0f, 0.95f + 0.1f * float((uint32_t(key) * 2654435761u) >> 24) / 255.0f);
        }
        return begins;
    };

    // WHO MAY BE IN A DRIVER'S WAY: the players on foot, the players' cars.
    struct InWay { glm::vec2 p; float y, v, yaw; const JeepState* car; };
    static std::vector<InWay> way;
    way.clear();
    if (here && !eng.sys<StorySys>().story_active()) {
        const float half = game::Player::kHalfExtents.y;
        if (!eng.jeep_driving() && eng.jeep_ride_ < 0 && !eng.fly_mode_ && !platform::pending().carry.on)
            way.push_back({ { eng.player_.position.x, eng.player_.position.z }, eng.player_.position.y - half, 0.0f, 0.0f, nullptr });
        if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars)
            if (a.id && a.present && !a.seated && a.ride == 0 && !a.corpse) way.push_back({ { a.st.px, a.st.pz }, a.st.py - half, 0.0f, 0.0f, nullptr });
        for (const JeepState* J : eng.jeep_all_) {
            if (!J->loaded || !J->posed) continue;
            const glm::vec3 c(J->st.body[3]);
            if (glm::distance(c, eye) > kNear + 30.0f) continue;
            const glm::vec3 f = -glm::vec3(J->st.body[2]);
            way.push_back({ { c.x, c.z }, c.y, glm::length(J->st.velocity), std::atan2(f.x, -f.z), J });
        }
    }

    // THE TRAFFIC'S DRIVERS.
    if (H.drivers.size() < eng.npc_views_.size()) H.drivers.resize(eng.npc_views_.size());
    static std::vector<npc::Obstacle> bars;          // (the red lights' bars, a zebra's, a gate's: asked for when somebody is in a way)
    bool have_bars = false;
    auto barred = [&](glm::vec2 c, float yaw, float to) {
        if (!have_bars) { bars.clear(); eng.sys<RoadFurnitureSys>().signals_obstacles(bars); have_bars = true; }
        for (const npc::Obstacle& o : bars) if (npc::horn::ahead(c, yaw, { o.pos.x, o.pos.z }, 0.0f, to, 2.6f) >= 0.0f) return true;
        return false;
    };
    auto queue_ahead = [&](const InWay& w) {
        for (const npc::View& o : eng.npc_views_)
            if (o.kind == npc::Kind::Car && !o.hidden && std::abs(o.speed) < 2.5f && std::abs(o.pos.y - w.y) < 3.0f && npc::horn::ahead(w.p, w.yaw, { o.pos.x, o.pos.z }, 2.0f, 13.0f, 1.8f) >= 0.0f) return true;
        for (const InWay& o : way)
            if (o.car && o.car != w.car && o.v < 2.5f && std::abs(o.y - w.y) < 3.0f && npc::horn::ahead(w.p, w.yaw, o.p, 2.0f, 13.0f, 1.8f) >= 0.0f) return true;
        return false;
    };
    // (another car of the traffic between him and it: that one is held up, he stands in a queue)
    auto car_between = [&](size_t me, glm::vec2 c, float yaw, float to) {
        for (size_t j = 0; j < eng.npc_views_.size(); ++j)
            if (const npc::View& o = eng.npc_views_[j]; j != me && o.kind == npc::Kind::Car && !o.hidden && npc::horn::ahead(c, yaw, { o.pos.x, o.pos.z }, 2.0f, to, 1.8f) >= 0.0f) return true;
        return false;
    };
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Car) continue;
        CarHorns::Driver& D = H.drivers[i];
        const glm::vec3 d = v.pos - eye;
        const bool near_ = here && !way.empty() && !v.hidden && v.pose == npc::Pose::Drive && glm::dot(d, d) < kNear * kNear
                        && !(v.style & (npc::kCarPolice | npc::kCarAmbulance | npc::kCarCarried | npc::kCarSiren));
        if (!near_ || (D.near_ && glm::distance(v.pos, D.at) > 25.0f)) { D.near_ = false; D.d = {}; if (!near_) continue; }      // (far off, or a number that is another car now)
        D.near_ = true; D.at = v.pos;
        const bool bus = (v.style & npc::kCarBus) != 0;
        const float half_l = npc::kCarKind[bus ? npc::kBus : npc::car_kind(v.look)].half_l, sp = std::abs(v.speed);
        const glm::vec2 c(v.pos.x, v.pos.z);
        npc::horn::Seen s;
        s.speed = v.speed;
        const InWay* who = nullptr;
        for (const InWay& w : way) {
            if (std::abs(w.y - v.pos.y) > 2.5f) continue;
            const float nose = half_l + (w.car ? 2.3f : 0.0f);
            // (the traffic stops up to some ten metres short of what stands in its way, and for what stands half in it)
            const float a = npc::horn::ahead(c, v.yaw, w.p, half_l * 0.5f, nose + 12.0f + 1.5f * sp, sp < npc::horn::kCreep ? (w.car ? 2.7f : 2.0f) : (w.car ? 1.9f : 1.5f));
            if (a < 0.0f) continue;
            const bool blocks = sp < npc::horn::kCreep && w.v < 1.0f && !car_between(i, c, v.yaw, a), close = sp > 0.5f && w.v < sp - 1.5f;
            if (!blocks && !close) continue;
            if (barred(c, v.yaw, a + 14.0f) || (w.car && queue_ahead(w))) continue;
            s.blocked |= blocks; s.close |= close; who = &w;
        }
        // (the driver behind one who has sounded it twice joins in, in his own time)
        float patience = npc::jam_patience(uint32_t(i));
        if (!s.blocked && sp < npc::horn::kCreep && !way.empty())
            for (size_t j = 0; j < eng.npc_views_.size() && !s.blocked; ++j) {
                if (j == i || !H.drivers[j].near_ || H.drivers[j].d.n < 2 || std::cos(eng.npc_views_[j].yaw - v.yaw) < 0.7f) continue;
                if (npc::horn::ahead(c, v.yaw, { eng.npc_views_[j].pos.x, eng.npc_views_[j].pos.z }, 2.0f, 11.0f, 1.6f) >= 0.0f) { s.blocked = true; patience *= 1.7f; }
            }
        if (static const bool all = lg && std::atoi(std::getenv("VIBE_LOG_HORN")) > 1; all && eng.frame_number_ % 60 == 0 && glm::length(d) < 45.0f && !way.empty()) {
            const glm::vec2 q = way.back().p - c, f2(std::sin(v.yaw), -std::cos(v.yaw));
            log::infof("[horn] ... car %d at %.1f m/s: the last player's thing %.1f m ahead, %.1f m beside its line (blocked %d, close %d, stood %.1f s, %d blasts)", int(i), double(v.speed), double(glm::dot(q, f2)), double(q.x * -f2.y + q.y * f2.x), int(s.blocked), int(s.close), double(D.d.stood), D.d.n);
        }
        const bool on = npc::horn::step(D.d, s, patience, dt);
        if (!on && !H.voices.count(int(i))) continue;
        const glm::vec3 f(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
        const bool begins = sound(int(i), horn_of(bus ? npc::kBus : npc::car_show_kind(v.look)), v.pos + f * half_l + glm::vec3(0.0f, 0.6f, 0.0f), f * v.speed, v.yaw, on, 0.42f);
        if (lg && begins)
            log::infof("[horn] car %d (%s) at %.1f m/s, %.0f m from the eye: %s%s, blast %d", int(i), npc::kCarKind[npc::car_kind(v.look)].dir, double(v.speed), double(glm::length(d)),
                       s.blocked ? "held up" : "braked", who ? who->car ? " by a player's car" : " by a player on foot" : " (joins in)", D.d.n);
    }

    // THE PLAYERS' CARS: held.
    for (size_t pi = 0; here && pi < eng.jeep_all_.size(); ++pi) {
        JeepState& J = *eng.jeep_all_[pi];
        const int kind = dir_kind(J.dir);
        if (kind == npc::kAmbulance) continue;                       // (its G is the siren: car_audio.cpp)
        if (J.siren && !J.driving && J.net_owner == 0) J.siren = false;      // (left with the hand still on it)
        const int key = 100000 + int(pi);
        const bool on = (J.siren || (held && &J == eng.jeep_ && J.driving)) && J.posed;
        if (!on && !H.voices.count(key)) continue;
        const glm::vec3 f = -glm::vec3(J.st.body[2]);
        if (sound(key, horn_of(kind), glm::vec3(J.st.body[3]) + f * 1.9f, J.st.velocity, std::atan2(f.x, -f.z), on, 0.42f) && lg)
            log::infof("[horn] a player's car %s sounds its horn", J.dir.c_str());
    }

    // (done, gone, another part of the planet: let go)
    for (auto it = H.voices.begin(); it != H.voices.end();) {
        CarHorns::Voice& V = it->second;
        if (V.live && V.quiet < (V.src ? 1.0f : npc::horn::kEarRest)) { ++it; continue; }
        if (V.live && V.src) { eng.world_sound_->source_stop(V.src); V.src = 0; ++it; continue; }      // (its voice goes; when it last sounded is kept a while)
        if (V.src && eng.audio_) eng.world_sound_->source_stop(V.src);
        it = H.voices.erase(it);
    }
}

}  // namespace vibe
