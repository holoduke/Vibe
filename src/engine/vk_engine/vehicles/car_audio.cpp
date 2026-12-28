// Engines, gearboxes, tyres and sirens.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/sound_env.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/car_sound.h"

namespace vibe {
namespace {
int g_roll_clip = 0;
}  // namespace

// ---------------------------------------------------------------------------------------
// CAR SOUND. Every car that runs has an engine (audio.h "ENGINES"; the loops come out of
// an engine simulation - docs/ARCHITECTURE.md "Car sound"): the jeep a flat four, the sports
// car a flat-plane V8 to 9000, the saloon a quiet four-cylinder, the pickup a V6. The player's car, the
// NPC engine's traffic and the cars other players drive: the nearest kVoices of them that can
// be heard sound.
//   speed of the engine: the driven car's own (the physics); any other car's from its road
//     speed through its gears, changed by the rule the driven car's box has
//     (VehicleDesc::shift_up_rpm / shift_down_rpm: each kind of car its own).
//   load: the driver's throttle; another car's from how it gains or loses speed.
//   where it is heard from: the spatialiser's (audio.h "SOUND IN SPACE", sound_space.h) -
//     quieter and duller with the distance down to silence, Doppler, the side it is on, a hill
//     or a wall in the way, the echo of the surroundings. This function only says where each
//     car is, how fast it goes and how loud its engine is beside it.
//   in the cabin (the driver's nearest view): the own engine through 2.4 kHz, everything
//     outside through 1.4 kHz and at less than half (sound_env.cpp: Space::outside_*).
void CarSoundSys::car_audio_tick(float dt) {
    if (!eng.audio_ || !eng.audio_->ok() || dt <= 0.0f) return;
    constexpr size_t kVoices = 8;           // cars heard at once (one that is let go fades out first: a few more may sound meanwhile)
    // What a car is as a source (sound_space.h): full loudness within about 6 m; from outside
    // its top end is gone already beside it (exhaust and body, not the intake the driver hears).
    constexpr sound_space::Shape kCarShape{ 6.0f, 4500.0f };
    // VIBE_LOG_SOUND_CURVE=1: the curves as a table (the one in docs/ARCHITECTURE.md "Sound in space").
    if (static bool told = false; !told && std::getenv("VIBE_LOG_SOUND_CURVE")) {
        told = true;
        for (float d : { 0.0f, 3.0f, 6.0f, 12.0f, 25.0f, 50.0f, 75.0f, 100.0f, 150.0f, 200.0f, 250.0f, 300.0f, 350.0f, 400.0f, 430.0f, 450.0f }) {
            const float g = sound_space::gain(d, kCarShape.ref_m);
            log::infof("[sound-space] curve at %3.0f m: gain %.5f (%6.1f dB), low-pass %4.0f Hz, reverb share %.4f (%6.1f dB); a car passing at 30 m/s there: Doppler %.3f coming, %.3f going", double(d), double(g),
                       g > 0.0f ? 20.0 * std::log10(double(g)) : -999.0, double(sound_space::cutoff_hz(d, kCarShape.top_hz)), double(sound_space::send(g)),
                       g > 0.0f ? 20.0 * std::log10(double(sound_space::send(g))) : -999.0, double(sound_space::doppler(30.0f, 0.0f, d)), double(sound_space::doppler(-30.0f, 0.0f, d)));
        }
    }
    static const float kGain = std::getenv("VIBE_CAR_SOUND_GAIN") ? float(std::atof(std::getenv("VIBE_CAR_SOUND_GAIN"))) : 1.0f;
    static const bool off = std::getenv("VIBE_NO_CAR_SOUND") != nullptr;
    const glm::vec3 eye = eng.player_.eye_position();
    {   // the listener's own speed (Doppler): the camera's, smoothed
        const glm::vec3 v = eng.car_ear_has_ ? (eye - eng.car_ear_last_) / dt : glm::vec3(0.0f);
        eng.car_ear_vel_ += ((glm::length(v) < 150.0f ? v : glm::vec3(0.0f)) - eng.car_ear_vel_) * std::min(1.0f, dt * 6.0f);
        eng.car_ear_last_ = eye; eng.car_ear_has_ = true;
        eng.audio_->set_listener_velocity(eng.car_ear_vel_);
    }
    struct Cand { JeepState* J; float d; bool wanted = true; float rank = 0.0f; const NpcCar* npc = nullptr; };
    std::vector<Cand> cand;
    const bool home = globe::current().home;
    const bool cabin = eng.jeep_ && eng.jeep_->driving && eng.jeep_->cam_mode == 3;      // (the view from the driver's seat)
    { CPU_SCOPE("+ca-env"); eng.sys<SoundEnvSys>().sound_env_tick(dt, cabin); }
    // THE DRIVEN CAR'S VOICE (2026-12-12, engine/car_voice.h): the rules step once a frame for the car the
    // player drives - and go on for it after he gets out, until its engine has run down. What they say is
    // given to its live engine (WorldSound::engine_update's `own`).
    JeepState* own_car = nullptr;
    if (eng.cars_x_) {
        CarTrafficState& X = *eng.cars_x_;
        if (eng.jeep_ && eng.jeep_->driving && X.own_car != eng.jeep_) { X.own_car = eng.jeep_; X.own_eng = car_voice::OwnEngine(); }
        if (X.own_car && std::find(eng.jeep_all_.begin(), eng.jeep_all_.end(), X.own_car) == eng.jeep_all_.end()) X.own_car = nullptr;
        X.own_ctl_on = false;
        if (X.own_car && !X.own_car->tune.electric && home && !off) {
            JeepState& O = *X.own_car;
            const bool at_wheel = O.driving && &O == eng.jeep_;
            const std::string kind = O.dir.substr(O.dir.find_last_of("/\\") + 1);
            const car_voice::Kind k = car_voice::kind_of(kind.c_str(), O.tune.engine_idle_rpm, O.tune.engine_max_rpm, O.tune.shift_time);
            car_voice::In vin;
            if (at_wheel && O.snd_set == -2) O.snd_set = eng.world_sound_->engine_set_load(northbank::sound_set(kind));
            // (the start waits until its live engine runs - else the starter and the catch are missed: a car the player
            //  was not near enough to warm takes about a second; at most 3 s, then it starts on whatever plays)
            if (at_wheel && X.own_eng.phase() == car_voice::OwnEngine::Off && O.snd_set >= 0 && !eng.world_sound_->live_ready(O.snd_set) && X.own_wait < 3.0f) {
                eng.world_sound_->engine_prewarm(O.snd_set); X.own_wait += dt;
            } else if (X.own_eng.phase() != car_voice::OwnEngine::Off) X.own_wait = 0.0f;
            const bool may_start = !(at_wheel && X.own_eng.phase() == car_voice::OwnEngine::Off && O.snd_set >= 0 && !eng.world_sound_->live_ready(O.snd_set) && X.own_wait < 3.0f);
            vin.boosting = O.boosting;
            vin.clutch = O.st.clutch; vin.shaft_load = O.st.shaft_load; vin.shifting = O.st.shifting;
            vin.dt = dt; vin.on = at_wheel && eng.sys<CarCrashSys>().car_engine_health(O) >= .08f && (may_start || X.own_eng.phase() != car_voice::OwnEngine::Off); vin.rpm = O.st.rpm; vin.pedal = std::clamp(O.throttle_in, 0.0f, 1.0f); vin.gear = O.st.gear;
            const car_voice::Out vo = X.own_eng.step(k, vin);
            if (vo.audible) {
                LiveEngine::Control& C = X.own_ctl;
                C.rpm = vo.rpm; C.throttle = vo.throttle; C.spark = vo.spark; C.limiter = vo.limiter; C.starter = vo.starter;
                C.clutch = vin.clutch; C.shaft_load = vin.shaft_load;
                C.spool = vo.spool; C.gate = vo.gate; C.gear = O.st.gear;
                // The driven axle can spin faster than the car is travelling.
                const float* spin = &O.st.wheel_spin[0];
                C.wheel_hz = std::abs(glm::mix(spin[2]+spin[3],spin[0]+spin[1],O.burnout ? 0.f : O.tune.front_drive))/(4.f*3.14159265f);
                C.final_drive = O.tune.final_drive;
                C.pops = vo.pops; C.boost = vo.boost; C.blowoff = vo.blowoff; C.cabin = at_wheel && cabin ? 1.0f : 0.0f;
                X.own_ctl_on = true;
                own_car = &O;
            }
            // VIBE_LOG_OWN_ENGINE=1: ten lines a second of what the rules say (and where in VIBE_AUDIO_RECORD's file that is)
            if (static const bool lg = std::getenv("VIBE_LOG_OWN_ENGINE") != nullptr; lg && vo.audible && (X.own_log -= dt) <= 0.0f) {      // VIBE_LOG_OWN_ENGINE=1: the driven car's engine rules ten times a second (phase, gear, rpm, spark, limiter, pops, boost, cabin) with the recording's sample
                X.own_log = 0.1f;
                log::infof("[own-engine] %s phase %d (%.2f s), gear %d, physics %.0f rpm -> %.0f rpm, pedal %.2f -> throttle %.2f, spark %d, limiter %d, starter %.2f, pops %.2f, boost %.2f, cabin %.0f, %.1f km/h, clutch %.2f, shaft %+.2f, played %llu",
                           kind.c_str(), int(X.own_eng.phase()), double(X.own_eng.phase_time()), O.st.gear, double(O.st.rpm), double(vo.rpm), double(vin.pedal), double(vo.throttle), int(vo.spark), int(vo.limiter),
                           double(vo.starter), double(vo.pops), double(vo.boost), double(X.own_ctl.cabin), double(glm::length(O.st.velocity) * 3.6f), double(vin.clutch), double(vin.shaft_load), static_cast<unsigned long long>(AudioEngine::played_frames()));
            }
        }
    }
    if (home && !off) {
        for (JeepState* c : eng.jeep_all_) {
            c->snd_running = c->posed && (c->driving || (c->net_owner && c->net_driven) || c == own_car);
            if (c->snd_running) cand.push_back({ c, c->driving || c == own_car ? 0.0f : glm::distance(glm::vec3(c->st.body[3]), eye) });
        }
        for (NpcCar& nc : eng.npc_cars_)
            if (nc.agent >= 0 && nc.car->posed && nc.car->snd_running) cand.push_back({ nc.car, glm::distance(glm::vec3(nc.car->st.body[3]), eye), true, 0.0f, &nc });
    }
    // THE PLAYER'S OWN VEHICLE IS ALWAYS SIMULATED LIVE (engine/live_engine.h), never its loops.
    // So that its engine already runs when the player takes the wheel, the engines of the cars
    // within 40 m of the player are warmed (one a kind; warmed, an engine's thread rests).
    if (home && !off)
        for (int pass = 0; pass < 2; ++pass) for (JeepState* c : eng.jeep_all_) {       // (the driven car's first: its script is compiled before the others')
            if (c->tune.electric || !c->posed || c->driving != (pass == 0) || (!c->driving && glm::distance(glm::vec3(c->st.body[3]), eye) > 40.0f)) continue;
            if (c->snd_set == -2) c->snd_set = eng.world_sound_->engine_set_load(northbank::sound_set(c->dir));
            if (c->snd_set >= 0) eng.world_sound_->engine_prewarm(c->snd_set);
        }
    // The nearest kVoices that can be heard at all. A car that has a voice counts as a little
    // nearer than it is: two cars equally far do not take the last voice from each other in turn.
    for (Cand& c : cand) c.rank = c.d * (eng.car_voices_.count(c.J) ? 0.85f : 1.0f);
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.rank < b.rank; });
    // (heard at all: the distance alone leaves it above the floor - twice the floor to be given a voice)
    cand.erase(std::remove_if(cand.begin(), cand.end(), [&](const Cand& c) {
        return sound_space::gain(c.d, kCarShape.ref_m) < (eng.car_voices_.count(c.J) ? 1.0f : 2.0f) * sound_space::kFloor; }), cand.end());
    if (cand.size() > kVoices) cand.resize(kVoices);
    // NOTHING STOPS AT ONCE. A voice whose car is no longer one of the heard (it parked and
    // switched off, a nearer car took its place, it left the reach) is turned down to nothing
    // first (the spatialiser follows its loudness down) and only then let go, once it is under
    // the floor and not mixed any more: a voice cut while it sounds is a click and a hole in
    // the traffic's noise.
    for (auto it = eng.car_voices_.begin(); it != eng.car_voices_.end();) {
        bool keep = false;
        for (const Cand& c : cand) if (c.J == it->first) { keep = true; break; }
        if (keep) { ++it; continue; }
        if (it->first->snd_vol < sound_space::kFloor || !home || off || eng.car_voices_.size() > kVoices + 6) { it->first->snd_vol = 0.0f; eng.world_sound_->engine_stop(it->second);
            if (auto rt = g_roll.find(it->first); rt != g_roll.end()) { eng.world_sound_->source_stop(rt->second); g_roll.erase(rt); }       // (and its tyres)
            it = eng.car_voices_.erase(it); continue; }
        cand.push_back({ it->first, glm::distance(glm::vec3(it->first->st.body[3]), eye), false });
        ++it;
    }
    // Of the others, the nearest three within 150 m are simulated live as well (kept to 200 m;
    // world_sound.h decides whether an engine is to be had), the rest play their loops.
    float nearby=0;
    if (eng.jeep_ && eng.jeep_->driving) for (const Cand& c:cand)
        if (c.wanted && c.J!=eng.jeep_ && c.J->net_owner==cage_car::RaceField::local_owner)
            nearby+=1.f-glm::smoothstep(7.f,32.f,c.d);
    const float field_gain=car_voice::field_gain(nearby);
    int live_left = 3;
    for (const Cand& c : cand) {
        JeepState& J = *c.J;
        const bool electric = J.tune.electric;
        if (!electric) {
            if (J.snd_set == -2) J.snd_set = eng.world_sound_->engine_set_load(northbank::sound_set(J.dir));
            if (J.snd_set < 0) continue;
        }
        auto it = eng.car_voices_.find(&J);
        if (it == eng.car_voices_.end()) {
            const uint32_t h = electric ? eng.world_sound_->electric_start(J.dir == "assets/storm", kCarShape)
                                        : eng.world_sound_->engine_start(J.snd_set, kCarShape);
            if (!h) continue;
            it = eng.car_voices_.emplace(&J, h).first;
            J.snd_has_last = false; J.snd_rpm = electric ? 0.f : 900.0f; J.snd_load = 0.0f; J.snd_vol = 0.0f; J.snd_far = false;
        }
        const bool opponent=J.net_owner==cage_car::RaceField::local_owner && !J.driving;
        const bool has_drive=(electric && J.driving) || (opponent && J.st.clutch>=0 && J.st.rpm>0);
        const bool rear_motor = J.tune.rear_engine;
        const float bay_z = rear_motor ? J.wheel_pos[2].z-.3f : J.wheel_pos[0].z;
        const glm::vec3 pos = glm::vec3(J.st.body * glm::vec4(0, .7f, bay_z, 1));
        const glm::vec3 tail = glm::vec3(J.st.body * glm::vec4(-.38f,.34f,J.wheel_pos[2].z+.62f,1));
        const glm::vec3 intake = glm::vec3(J.st.body * glm::vec4(.45f,.85f,bay_z-.32f,1));
        // How fast it goes. A car of the NPC engine: the speed the NPC engine drives it at, along
        // its nose - exact. (From where it was a frame ago, as for the others, its speed came out
        // up to a quarter wrong for a frame now and then: heard as a flutter in the engine's
        // note and in the Doppler shift.)
        glm::vec3 vel_now = J.snd_has_last ? (pos - J.snd_last) / dt : glm::vec3(0.0f);
        if (c.npc) vel_now = -glm::normalize(glm::vec3(J.st.body[2])) * c.npc->last_speed;
        if (has_drive) vel_now=J.st.velocity;
        const float sp_prev = glm::length(J.snd_vel);
        J.snd_vel += ((glm::length(vel_now) < 120.0f ? vel_now : glm::vec3(0.0f)) - J.snd_vel) * std::min(1.0f, dt * 8.0f);
        J.snd_last = pos; J.snd_has_last = true;
        const float sp = glm::length(J.snd_vel), limit = std::max(J.tune.engine_max_rpm, 1000.0f);
        float rpm_t, load_t;
        const bool voiced = &J == own_car && eng.cars_x_ && eng.cars_x_->own_ctl_on;       // (the driven car's voice: car_voice.h says its rpm and throttle)
        if (voiced) {
            rpm_t = eng.cars_x_->own_ctl.rpm;
            load_t = eng.cars_x_->own_ctl.throttle;
        } else if (has_drive) {
            // The local electric motor and race opponents have real shaft
            // speeds. Wheelspin can decouple RPM from road speed.
            rpm_t=J.st.rpm;
            load_t=std::clamp(std::abs(J.throttle_in),0.f,1.f);
            if (J.st.shifting) load_t*=std::clamp(J.st.clutch,0.f,1.f);
        } else if (J.driving && &J == eng.jeep_) {
            rpm_t = std::max(std::abs(J.st.rpm), J.tune.engine_idle_rpm);
            load_t = std::clamp(J.throttle_in, 0.0f, 1.0f);
        } else {
            // through its gears
            const size_t ng = std::max<size_t>(J.tune.gears.size(), 1);
            auto rpm_in = [&](int g) {
                const float ratio = J.tune.gears.empty() ? 1.5f : J.tune.gears[size_t(std::clamp(g, 0, int(ng) - 1))];
                return sp / (6.2831853f * std::max(J.wheel_radius, 0.2f)) * 60.0f * ratio * J.tune.final_drive;
            };
            J.snd_gear = std::clamp(J.snd_gear, 0, int(ng) - 1);
            // (as a driver changes: early when he is only keeping his speed, late when he is on it)
            const float up = J.tune.shift_up_rpm(J.snd_load), down = J.tune.shift_down_rpm(J.snd_load);
            if (rpm_in(J.snd_gear) > up && J.snd_gear + 1 < int(ng)) ++J.snd_gear;
            else if (rpm_in(J.snd_gear) < down && J.snd_gear > 0) --J.snd_gear;
            rpm_t = std::max(rpm_in(J.snd_gear), J.tune.engine_idle_rpm);
            const float accel = (sp - sp_prev) / dt;
            load_t = std::clamp(0.24f + accel * 0.30f, 0.0f, 1.0f);
        }
        if (!voiced) rpm_t = std::min(rpm_t, limit);
        if (voiced || has_drive) {
            J.snd_gear=std::max(0,J.st.gear-1);
            J.snd_rpm=rpm_t;
            J.snd_load=load_t;
        }
        else {
            J.snd_rpm += (rpm_t - J.snd_rpm) * std::min(1.0f, dt * 7.0f);
            J.snd_load += (load_t - J.snd_load) * std::min(1.0f, dt * 9.0f);
        }
        const bool own = J.driving && &J == eng.jeep_;
        const float d = own ? glm::distance(pos, eye) : c.d;
        // How loud the engine is beside it: its load and its speed, the kind of car. What is heard
        // of that from where the listener is - distance, tone, Doppler, side, a hill in the way,
        // the echo - is the spatialiser's (audio.h "SOUND IN SPACE"; before 2026-11-25's fifth pass
        // this function had its own loudness and low-pass curves against the distance).
        // The car the player drives is not a source in space: the camera's distance is not the
        // driver's. It is in the middle, through the chase view's 12 kHz or the cabin's low-pass.
        float level = 0.62f * (0.50f + 0.50f * J.snd_load) * (0.60f + 0.40f * std::clamp(J.snd_rpm / limit, 0.0f, 1.0f)) * kGain * J.tune.engine_loudness;
        float ridden_hz = 0.0f;
        // (the driver's near field, the loudest layer: sound_space.h kOwnEngine - the same in the seat and the
        // chase views; from the seat through the cabin's low-pass. Never enclosure-muffled: ridden_hz > 0
        // skips what is between - sound_occlusion.h "ENCLOSURES")
        if (own) { level *= sound_space::kOwnEngine; ridden_hz = 12000.0f; if (cabin) ridden_hz = 2400.0f * (0.55f + 0.45f * J.tune.engine_loudness); }
        if (opponent) level*=field_gain;
        const float health = eng.sys<CarCrashSys>().car_engine_health(J);
        float leak = 0;
        if (eng.cdmg_) if (auto* dc = eng.cdmg_->car(J,false)) leak = dc->exhaust_leak;
        if (!c.wanted || (health < .08f && !voiced)) level = 0.0f;
        // A quiet car plays one loop instead of four (the blend is not heard under the others).
        // By loudness, not by distance, and with a margin: the change is made where it is
        // quietest and not back and forth. It is brought up to date every frame all the same -
        // every fourth frame made its fading a staircase.
        if (own) J.snd_far = false; else if (J.snd_vol < 0.006f) J.snd_far = true; else if (J.snd_vol > 0.010f) J.snd_far = false;
        bool live = own;
        if (!electric && !own && c.wanted && live_left > 0) {
            const WorldSound::Sound* ws = eng.world_sound_->find(it->second);
            if (c.d < (ws && ws->live ? 200.0f : 150.0f)) { live = true; --live_left; }
        }
        CPU_SCOPE("+ca-voice");
        // (2026-12-08: a one-time 160 ms "+ca-voice" in a release smoke test - its parts are named, so the next one says where)
        AudioEngine::Heard heard;
        if (electric) {
            const bool reverse = has_drive ? J.st.gear < 0 : glm::dot(J.snd_vel,glm::vec3(J.st.body[2])) > .3f;
            heard = eng.world_sound_->electric_update(it->second,pos,J.snd_vel,J.snd_rpm,J.snd_load,reverse,level,ridden_hz);
        } else { CPU_SCOPE("+ca-engine"); heard = eng.world_sound_->engine_update(it->second, pos, J.snd_vel, J.snd_rpm, J.snd_load, level, ridden_hz, J.snd_far, live, voiced ? &eng.cars_x_->own_ctl : nullptr, tail, intake, 1-health, leak); }       // (simulated as it sounds: live_engine.h)
        J.snd_vol = heard.gain;       // (the loudness its voice has now: followed by the spatialiser, never jumps)
        // ITS TYRES (2026-11-30): a passing car was engine only - at speed it is mostly tyres. A second
        // source at the car (tyre_synth.h make_roll, a loop): silent under 5 m/s, then with the speed
        // to the power 1.7 (tyre noise grows about 10 dB a doubling), a little higher the faster. The
        // driven car has its own (road_synth.h). Let go with the engine's voice.
        if (!own && g_roll_clip >= 0) {
            CPU_SCOPE("+ca-tyres");
            auto rt = g_roll.find(&J);
            const float want = c.wanted && sp > 5.0f ? 0.40f * std::pow(std::min(sp / 30.0f, 1.5f), 1.7f) * kGain * (opponent ? field_gain:1.f) : 0.0f;
            if (rt == g_roll.end() && want > 0.0f) {
                if (g_roll_clip == 0) {
                    const char* path = "assets/sounds/tyre_roll.wav";
                    std::error_code ec;
                    if (!std::filesystem::exists(path, ec)) tyre::write_roll_wav(path);
                    g_roll_clip = std::filesystem::exists(path, ec) ? 1 : -1;
                    if (g_roll_clip > 0) eng.audio_->load_clip(ClipID::TyreRoll, path);
                }
                if (g_roll_clip > 0) if (const uint32_t h = eng.world_sound_->source_start(ClipID::TyreRoll, sound_space::Shape{ 7.0f, 7000.0f }, true, float(g_roll.size() % 4) * 0.9f)) rt = g_roll.emplace(&J, h).first;
            }
            if (rt != g_roll.end()) {
                const AudioEngine::Heard rh = eng.world_sound_->source_update(rt->second, pos, J.snd_vel, want, std::clamp(0.75f + 0.012f * sp, 0.75f, 1.35f));
                if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && eng.frame_number_ % 90 == 0)
                    log::infof("[car-sound] %s tyres: %.0f m, %.1f m/s, level %.3f, heard %.4f (its engine %.4f)", J.dir.c_str(), double(d), double(sp), double(want), double(rh.gain), double(heard.gain));
            }
        }
        if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && eng.frame_number_ % 90 == 0)
            log::infof("[car-sound] %s%s: %.0f m, %.1f m/s, gear %d, %.0f rpm, load %.2f, level %.3f, heard %.4f%s%s, low-pass %.0f Hz", J.dir.c_str(), own ? " (driven)" : "", double(d), double(sp),
                       J.snd_gear + 1, double(J.snd_rpm), double(J.snd_load), double(level), double(heard.gain), J.snd_far ? " far voice" : "", c.wanted ? "" : " fading out", double(heard.cutoff_hz));
        // VIBE_LOG_SOUND_SPACE=1: what is heard of every car that has a voice, six times a second
        // - a pass-by read as numbers (VIBE_LOG_SOUND_SPACE=<n>, n > 1: every n-th frame; 1: every tenth).
        static const int every = [] { const char* e = std::getenv("VIBE_LOG_SOUND_SPACE"); const int n = e ? std::atoi(e) : 0; return !e ? 0 : n > 1 ? n : 10; }();
        if (every > 0 && eng.frame_number_ % every == 0 && !own)
            log::infof("[sound-space] car %p %s: %6.1f m, gain %.5f (%6.1f dB), low-pass %4.0f Hz, doppler %.4f, pan %+.2f, reverb %.5f, blocked %.2f, %.1f m/s%s", static_cast<void*>(&J),
                       J.dir.substr(J.dir.find_last_of("/\\") + 1).c_str(), double(heard.distance), double(heard.gain), heard.gain > 0.0f ? 20.0 * std::log10(double(heard.gain)) : -999.0,
                       double(heard.cutoff_hz), double(heard.doppler), double(heard.pan), double(heard.send), double(heard.occlusion), double(sp), c.wanted ? "" : " (let go)");
    }
    car_tyre_audio(dt);         // (the driven car's tyres: a burnout, a slide)
    eng.sys<PilotSys>().pilot_audio_tick(dt);       // (a piloted aircraft's jet engine: pilot.cpp)
    siren_audio_tick(dt);       // (the sirens: sources of the same spatialiser, after the listener's speed and the surroundings are set)
    // VIBE_LOG_AUDIO_COST=1: every 300 frames, what the mixer cost since the last line (all the
    // engine's sound, on the audio thread) and how many engine voices and loops were in it.
    if (static const bool lg = std::getenv("VIBE_LOG_AUDIO_COST") != nullptr; lg && eng.frame_number_ % 300 == 0) {
        const AudioEngine::MixerCost mc = eng.audio_->mixer_cost_take();
        int voices = 0, loops = 0;
        eng.audio_->engine_counts(voices, loops);
        if (mc.audio_ms > 0.0)
            log::infof("[audio-cost] mixer %.2f ms for %.0f ms of sound = %.3f %% of a core (%.1f us a block, %llu blocks); engine voices %d, loops mixed %d",
                       mc.mix_ms, mc.audio_ms, 100.0 * mc.mix_ms / mc.audio_ms, 1000.0 * mc.mix_ms / double((std::max<uint64_t>)(mc.blocks, 1)), static_cast<unsigned long long>(mc.blocks), voices, loops);
    }
}

// The driven car's tyre and road streams. Each axle has its own resonances.
void CarSoundSys::car_tyre_audio(float dt) {
    for (auto rt = g_roll.begin(); rt != g_roll.end();)       // (a car whose voice is gone by another way: its tyres too)
        if (!eng.car_voices_.count(static_cast<JeepState*>(const_cast<void*>(rt->first)))) { eng.world_sound_->source_stop(rt->second); rt = g_roll.erase(rt); } else ++rt;
    if (!eng.cars_x_ || !eng.audio_ || !eng.audio_->ok() || dt <= 0.0f) return;
    CarTrafficState& X = *eng.cars_x_;
    static const bool off = std::getenv("VIBE_NO_TYRE_SQUEAL") != nullptr; // VIBE_NO_TYRE_SQUEAL=1: disable tyre scrub and squeal on both axles.
    const bool on = !off && eng.jeep_ && eng.jeep_->driving && eng.jeep_->spawned && globe::current().home;
    // car_damage_tick already reports real blows, peer contacts, landings
    // and missing hits recovered from the speed into a supporting face.
    // A second estimate from total speed loss turned scrapes into crashes.
    if (eng.cdmg_) eng.cdmg_->sound(*eng.world_sound_, *eng.audio_, dt);
    // THE ROAD AND THE WIND (2026-11-30, engine/road_synth.h): the driven car's tyres rolling - by the
    // speed of the wheels that stand on something, rougher off the road (grass, sand, snow, rock) -
    // and the air past it by its speed. A stream that rides with the listener as the engine does:
    // through the cabin's low-pass in the seat (where the wind is most of it), open from outside.
    // Started when the car first moves, silent when it stands. VIBE_NO_ROAD_SOUND=1: none;
    // VIBE_LOG_CAR_SOUND=1: what it is given and what comes out, every 1.5 s.
    {
        static const bool no_road = std::getenv("VIBE_NO_ROAD_SOUND") != nullptr;
        const bool ride = eng.jeep_ && eng.jeep_->driving && eng.jeep_->spawned && globe::current().home && !no_road;
        float roll = 0.0f, wind = 0.0f;
        float ground[RoadSynth::kGrounds] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        if (ride) {
            const JeepState& J = *eng.jeep_;
            const float sp = glm::length(J.st.velocity);
            int down = 0;
            float g[RoadSynth::kGrounds] = {};
            // (car_surface's kinds: 0 road, 1 grass, 2 sand, 3 snow, 4 rock - a dirt road and the quarry's haul road are rock)
            for (int w = 0; w < 4; ++w) if (J.st.wheel_contact[w]) { ++down; g[std::clamp(J.surf_kind[w], 0, int(RoadSynth::kGrounds) - 1)] += 1.0f; }
            if (down) for (int q = 0; q < RoadSynth::kGrounds; ++q) ground[q] = g[q] / float(down);
            roll = std::min(1.0f, sp / 45.0f) * float(down) * 0.25f;
            wind = std::min(1.0f, sp / 60.0f);
            // BUMPS (2026-12-12): a wheel whose spring is compressed faster than 0.5 m/s (a kerb, a joint, a pothole)
            // is a thump in the road stream, by how fast - each wheel at most every 0.08 s
            // (2026-12-28: over a 60th of a second at least - the physics steps on its own clock, and from one short frame to the next a spring stands
            // still or moves two steps at once. From 0.3 m/s a soft one: a rough stretch of road, engine/road_ride.h)
            X.own_susp_t += dt;
            if (!X.own_susp_has || X.own_susp_t >= 0.0165f) {
                for (int w = 0; w < 4; ++w) {
                    X.own_bump_cool[w] = std::max(0.0f, X.own_bump_cool[w] - X.own_susp_t);
                    const float len = J.st.suspension[w];
                    if (X.own_susp_has && X.road && sp > 2.0f && J.st.wheel_contact[w] && X.own_bump_cool[w] <= 0.0f) {
                        const float squeeze = (X.own_susp[w] - len) / X.own_susp_t;
                        if (squeeze > 0.5f) { X.road->bump(std::clamp((squeeze - 0.5f) / 2.5f, 0.05f, 1.0f)); X.own_bump_cool[w] = 0.08f; }
                        else if (squeeze > 0.3f) { X.road->bump(0.05f * (squeeze - 0.2f) / 0.3f); X.own_bump_cool[w] = 0.16f; }
                    }
                    X.own_susp[w] = len;
                }
                X.own_susp_t = 0.0f; X.own_susp_has = true;
            }
        } else X.own_susp_has = false;
        if (!X.road_snd && roll > 0.02f) {
            if (!X.road) X.road = std::make_unique<RoadSynth>();
            X.road_snd = eng.world_sound_->stream_start("road", [](void* u, float* out, size_t n) { return static_cast<RoadSynth*>(u)->read(out, n); }, X.road.get(), RoadSynth::kRate, sound_space::Shape{ 6.0f, 9000.0f });
        }
        if (X.road_snd) {
            const bool cabin = ride && eng.jeep_->cam_mode == 3;
            X.road->roll.store(roll); X.road->wind.store(wind);
            for (int q = 0; q < RoadSynth::kGrounds; ++q) X.road->surf[q].store(ground[q]);
            X.road->wet.store(eng.env_ ? std::clamp(eng.env_->wet, 0.0f, 1.0f) : 0.0f);
            X.road->cabin.store(cabin ? 1.0f : 0.0f);      // (2026-12-12: the cabin's sound is the synth's own - road_synth.h CABIN - no longer a 1.5 kHz low-pass here)
            const glm::vec3 pos = ride ? glm::vec3(eng.jeep_->st.body[3]) : eng.player_.eye_position();
            const float level = ride ? (cabin ? sound_space::kOwnRoadSeat : sound_space::kOwnRoadChase) : 0.0f;       // (set by the meter with the engine: sound_space.h "the driver's own car")
            const AudioEngine::Heard h = eng.world_sound_->stream_update(X.road_snd, pos, ride ? eng.jeep_->st.velocity : glm::vec3(0.0f), level, cabin ? 6000.0f : 9000.0f);
            if (!ride && h.gain < sound_space::kFloor) { eng.world_sound_->stream_stop(X.road_snd); X.road_snd = 0; }
            if (static const bool lg = std::getenv("VIBE_LOG_CAR_SOUND") != nullptr; lg && (X.road_log -= dt) <= 0.0f) {
                X.road_log = 1.5f;
                log::infof("[car-sound] road: roll %.2f, ground road %.2f grass %.2f sand %.2f snow %.2f dirt %.2f, wet %.2f, wind %.2f, cabin %d, level %.2f, out rms %.4f (heard %.4f)", double(roll),
                           double(ground[0]), double(ground[1]), double(ground[2]), double(ground[3]), double(ground[4]), double(X.road->wet.load()), double(wind), int(cabin), double(level), double(X.road->rms.load()), double(h.gain));
            }
        }
    }
    for (int i=0;i<2;++i) {
        auto& axle=X.tread[i];
        const auto input=on ? axle.contact:tyre::Scrub{};
        axle.contact={};
        if (input.rub>.005f || input.squeal>.005f) axle.tail=.42f;
        else axle.tail=std::max(0.f,axle.tail-dt);
        if (axle.tail<=0 || !eng.jeep_) {
            if (axle.stream) { eng.world_sound_->stream_stop(axle.stream); axle.stream=0; }
            continue;
        }
        axle.voice.set(input,eng.env_ ? eng.env_->wet:0.f);
        if (!axle.stream) {
            axle.stream=eng.world_sound_->stream_start(i ? "rear tyres":"front tyres",
                [](void* p,float* out,size_t n){return static_cast<tyre::Voice*>(p)->read(out,n);},
                &axle.voice,tyre::Voice::rate,sound_space::Shape{6.f,9000.f});
            if (!axle.stream) continue;
        }
        const auto& J=*eng.jeep_;
        const auto centre=.5f*(J.wheel_pos[2*i]+J.wheel_pos[2*i+1]);
        const glm::vec3 pos(J.st.body*glm::vec4(centre,1));
        const bool cabin=J.cam_mode==3;
        eng.world_sound_->stream_update(axle.stream,pos,J.st.velocity,cabin ? .78f:1.f,cabin ? 2800.f:9000.f);
    }
}

// THE SIREN'S SOUND: a source of the one spatialiser (audio.h "A SOURCE": source_start /
// source_update / source_stop), as the engines are - the distance law down to silence, the
// air's low-pass, Doppler, the side it is on, a hill in the way, the echo, the cabin. This
// function only says where each siren is, how fast it moves and how loud it is beside it.
//   whose: every police car of the NPC engine whose siren is on (View::style, the same on
//     every machine), BY ITS AGENT NUMBER and from the NPC world's own place and speed -
//     whether a car model is lent to it or not (only the nearest 15 cars within 700 m are
//     drawn; a siren carries a kilometre: sound_space::kSirenShape).
//   starts: when it comes within hearing (the gain is 0 there: out of silence) or is switched
//     on (the spatialiser brings it up in a tenth of a second).
//   stops: switched off, the car taken or gone - source_stop fades it where it was and frees
//     it; driven out of hearing - it has faded to nothing by the distance law before that.
// The clips (engine/siren_synth.h, 16 s: the police's wail and yelp, the ambulance's two-tone hi-lo) loop;
// each car begins at another place in its clip. Tracked files: assets/sounds/siren_police.wav, siren_ambulance.wav.
// (Before 2026-11-25 this was a tracked voice a roof-bar slot with its own law - half at 40 m,
// by the square of the distance: 41 dB down at 300 m - that only sounded while the car was
// drawn and changed car when the bars were dealt out anew.)
// Called from car_audio_tick, every frame.
void CarSoundSys::siren_audio_tick(float dt) {
    if (!eng.cars_x_ || !eng.audio_ || !eng.audio_->ok() || dt <= 0.0f) return;
    CarTrafficState& X = *eng.cars_x_;
    static const bool off = std::getenv("VIBE_NO_SIREN") != nullptr;
    static const bool lg = std::getenv("VIBE_LOG_TRAFFIC") != nullptr;
    static const float kGain = std::getenv("VIBE_SIREN_GAIN") ? float(std::atof(std::getenv("VIBE_SIREN_GAIN"))) : 1.0f;
    constexpr float kLevel = 0.55f;                     // how loud it is beside the car (1 = the clip as written)
    const sound_space::Shape S = sound_space::kSirenShape;
    const uint8_t kOn = npc::kCarPolice | npc::kCarSiren;
    auto sounds = [&](const npc::View& v) { return v.kind == npc::Kind::Car && !v.hidden && ((v.style & kOn) == kOn || ((v.style & npc::kCarAmbulance) && (v.style & npc::kCarSiren) && std::abs(v.speed) > 0.5f)); };      // (an ambulance's only while it drives out: at a case its lamps flash, the siren is off - npc/medic.h)
    // VIBE_TEST_SIREN=stay: once, the eye is put 12 m beside the nearest police car that drives
    // with its siren on, and stays there (with VIBE_TEST_HOLD) - the car drives away: the fade
    // read as numbers (VIBE_LOG_TRAFFIC).
    if (static const bool stay = std::getenv("VIBE_TEST_SIREN") && std::string(std::getenv("VIBE_TEST_SIREN")) == "stay"; stay && !X.siren_test_placed && eng.frame_number_ > 30) {
        int best = -1; float bd = 1e18f;
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& v = eng.npc_views_[i];
            if (!sounds(v) || v.speed < 15.0f) continue;
            const float d = glm::distance(v.pos, eng.player_.position);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best >= 0) {
            const npc::View& v = eng.npc_views_[size_t(best)];
            eng.player_.position = v.pos + glm::vec3(std::cos(v.yaw), 0.0f, std::sin(v.yaw)) * 12.0f + glm::vec3(0.0f, 1.2f, 0.0f);
            eng.player_.velocity = glm::vec3(0.0f);
            eng.prev_player_position_ = eng.player_.position;
            eng.globe_moved_player_ = true;                 // (VIBE_TEST_HOLD holds this place now)
            X.siren_test_placed = true;
            log::infof("[traffic] siren test: the eye stands at (%.1f, %.1f, %.1f), 12 m beside police car %d that drives %.1f m/s", eng.player_.position.x, eng.player_.position.y, eng.player_.position.z, best, double(v.speed));
            return;                                     // (the listener is there from the next frame)
        }
    }
    // (the two sounds: the police's wail and yelp, the ambulance's two-tone - engine/siren_synth.h; tracked files,
    //  written here only when one is missing; loaded the first time a siren of that kind is to be heard)
    auto clip_of = [](int kind) { return kind == 1 ? ClipID::SirenAmbulance : ClipID::Siren; };
    auto clip_ready = [&](int kind) {
        int& st = X.siren_clip[kind];
        if (st == 0) {
            const siren::Kind k = kind == 1 ? siren::Kind::Ambulance : siren::Kind::Police;
            const char* path = siren::siren_path(k);
            std::error_code ec;
            const bool made = !std::filesystem::exists(path, ec) && siren::write_siren_wav(path, k);
            st = std::filesystem::exists(path, ec) ? 1 : -1;
            if (st > 0) eng.audio_->load_clip(clip_of(kind), path);
            log::infof("[traffic] the %s siren's sound: %s%s", kind == 1 ? "ambulance" : "police", st > 0 ? path : "could not be written - none", made ? " (made now: 16 s, engine/siren_synth.h)" : "");
        }
        return st > 0;
    };
    const glm::vec3 eye = eng.player_.eye_position();
    std::vector<uint8_t> seen(eng.npc_views_.size(), 0);       // (every view: the ambulances' come after the NPC world's - medic_world.cpp)
    if (!off && globe::current().home) {
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& v = eng.npc_views_[i];
            if (!sounds(v)) continue;
            const glm::vec3 pos = v.pos + glm::vec3(0.0f, 1.5f, 0.0f);      // (the roof)
            const float d = glm::distance(pos, eye);
            auto it = X.sirens.find(int(i));
            // (an agent's number that now belongs to another car somewhere else: not this siren
            // moved - the old one fades where it was, the new one comes up where it is)
            if (it != X.sirens.end() && glm::distance(pos, it->second.pos) > 60.0f) { eng.world_sound_->source_stop(it->second.src); X.sirens.erase(it); it = X.sirens.end(); }
            if (it == X.sirens.end()) {
                if (d >= S.hear_m) continue;
                const int kind = (v.style & npc::kCarAmbulance) ? 1 : 0;
                if (!clip_ready(kind)) continue;
                const uint32_t h = eng.world_sound_->source_start(clip_of(kind), S, true, float(i % 7) * 2.3f);
                if (!h) continue;
                CarTrafficState::Siren s; s.src = h; s.kind = kind;
                it = X.sirens.emplace(int(i), s).first;
                if (lg) log::infof("[traffic] siren of police car %d: begins to sound, %.0f m from the eye", int(i), double(d));
            } else if (d > S.hear_m + 60.0f) {          // (silent since hear_m: let go, with a margin so that it is not started and stopped at the edge)
                eng.world_sound_->source_stop(it->second.src);
                X.sirens.erase(it);
                if (lg) log::infof("[traffic] siren of police car %d: out of hearing, %.0f m from the eye", int(i), double(d));
                continue;
            }
            seen[i] = true;
            CarTrafficState::Siren& s = it->second;
            s.pos = pos;
            // (its speed: the NPC engine's own, along its nose - exact, as for the engines' sound)
            const glm::vec3 vel = glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)) * v.speed;
            const AudioEngine::Heard heard = eng.world_sound_->source_update(s.src, pos, vel, kLevel * kGain, 1.0f);
            s.log_t -= dt;
            if (lg && s.log_t <= 0.0f) {
                s.log_t += 0.5f; if (s.log_t < 0.0f) s.log_t = 0.5f;
                bool drawn = false;
                for (const NpcCar& nc : eng.npc_cars_) if (nc.agent == int(i)) { drawn = true; break; }
                log::infof("[traffic] siren of police car %d: %6.1f m from the eye, gain %.5f (%6.1f dB), low-pass %4.0f Hz, pitch x%.4f, pan %+.2f, reverb %.5f, blocked %.2f, %.1f m/s, car %s", int(i), double(heard.distance),
                           double(heard.gain), heard.gain > 0.0f ? 20.0 * std::log10(double(heard.gain)) : -999.0, double(heard.cutoff_hz), double(heard.doppler), double(heard.pan), double(heard.send),
                           double(heard.occlusion), double(v.speed), drawn ? "drawn" : "not drawn");
            }
        }
    }
    // (the players' ambulances with the siren on - car_work_tick: key 100000 + its number in jeep_all_)
    std::vector<int> pseen;
    if (!off && globe::current().home && X.siren_clip[1] >= 0)
        for (size_t pi = 0; pi < eng.jeep_all_.size(); ++pi) {
            const JeepState& J = *eng.jeep_all_[pi];
            if (!J.posed || !J.siren || dir_kind(J.dir) != npc::kAmbulance) continue;
            const glm::vec3 pos = glm::vec3(J.st.body[3]) + glm::vec3(0.0f, 1.5f, 0.0f);
            const int key = 100000 + int(pi);
            auto it = X.sirens.find(key);
            if (it == X.sirens.end()) {
                if (glm::distance(pos, eye) >= S.hear_m) continue;
                if (!clip_ready(1)) continue;
                const uint32_t h = eng.world_sound_->source_start(clip_of(1), S, true, float(pi % 7) * 2.3f);
                if (!h) continue;
                CarTrafficState::Siren s; s.src = h; s.kind = 1;
                it = X.sirens.emplace(key, s).first;
            }
            pseen.push_back(key);
            it->second.pos = pos;
            eng.world_sound_->source_update(it->second.src, pos, J.st.velocity, kLevel * kGain, 1.0f);
        }
    // (switched off, taken, gone, another part of the planet: it fades out where it was)
    for (auto it = X.sirens.begin(); it != X.sirens.end();) {
        if ((it->first >= 0 && size_t(it->first) < seen.size() && seen[size_t(it->first)]) || std::find(pseen.begin(), pseen.end(), it->first) != pseen.end()) { ++it; continue; }
        eng.world_sound_->source_stop(it->second.src);
        if (lg) log::infof("[traffic] siren of police car %d: off", it->first);
        it = X.sirens.erase(it);
    }
}

}  // namespace vibe
