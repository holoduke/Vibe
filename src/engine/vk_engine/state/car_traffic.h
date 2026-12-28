#pragma once
// Cars among cars (jeep.cpp, "CARS STRIKE CARS" and "THE MILITARY POLICE"): what is kept from
// frame to frame about cars that were struck, about the police cars' light bars and about their
// sirens. The engine holds a pointer (private_state.cpp makes and frees it).
#include "engine/vk_engine.h"

#include "engine/road_synth.h"
#include "engine/car_garage.h"
#include "engine/tyre_voice.h"
#include "engine/car_voice.h"
#include "engine/car_lamps.h"
#include "engine/live_engine.h"
#include "engine/car_tilt_pose.h"
#include "engine/vk_engine/state/car_horn.h"

#include <memory>
#include <unordered_map>

namespace vibe::cage_car { class Car; }

namespace vibe {

// (crashes round 5) a struck car's pitch and roll (engine/car_tilt.h): from the driven car's cage while it pushes it, then stepped here
// until it settles - or for good, lying on its side or roof. Drawn about the wheel line it tips over (crash_tilt_m, jeep.cpp).
// (round 6: dent / dent_me - the dents drawn of it and of the driven car in this crash, the crush tops them up; sent - when its tilt
//  was last told (Event::CarTilt), -2 no more; ground - a players' car at rest: where it stands on its wheels and its yaw, w < -1e8 not yet)
struct CarTilt { car_tilt::Handoff handoff; car_tilt::State s; car_tilt::Car c; float zmid = 0.0f; uint64_t fed = 0; bool told = false; glm::mat4 plate{1.0f}; float dent = 0.0f, dent_me = 0.0f; float sent = -1.0f; glm::vec4 ground{0.0f, 0.0f, 0.0f, -1e9f};
                 std::shared_ptr<cage_car::Car> cage; float cage_t = 0.0f, cage_in = 0.0f; float vis = 0.0f, cb_drawn = 0.0f; };      // (round 7: its own beam cage for the crash's seconds - jeep.cpp struck_cage_tick; cage_t how long since it was last pushed, cage_in its crush the cage has shown)      // (plate: where the cage has it - its pose while fed: drawn there, round 5)

struct VulkanEngine::CarTrafficState {
    bool parked_far=false;
    garage::Visit garage_visit;
    // All shuttle instances share the same mesh sections, each brakes independently.
    struct ShuttleLamp { size_t part; car_lamps::Section section; };
    std::vector<ShuttleLamp> shuttle_lamps;
    std::vector<car_lamps::BrakeLamp> shuttle_brakes;
    std::unordered_map<const void*, CarTilt> tilt;        // by the car (a JeepState*)
    // A players' car that nobody simulates and that was struck: it slides and turns, less and
    // less (cars_collide). `cool`: not struck again by the same blow. `claim`: this machine
    // took it over a moment ago - what another machine still says of it meanwhile is old.
    struct Shove { glm::vec2 v{0.0f}; float w = 0.0f, cool = 0.0f, claim = 0.0f, loose = 0.0f; };      // (loose: its brakes let go this long yet - npc/car_slide.h)
    std::unordered_map<const void*, Shove> shove;        // by the car (a JeepState*)
    float npc_cool[npc::kMaxViews] = {};      // (round 5: by VIEW number - kMaxViews: a commuter's car is a view past kMaxAgents; it shared a slot with an agent of the traffic)
                               // an NPC car: not pushed again by the same blow (one per agent: it was 100 after the world grew to 200, so agents N and N + 100 shared one)
    int   strikes = 0;                                   // (tests: how many blows this machine has dealt)
    int   test_agent = -1; uint64_t test_until = 0;      // (VIBE_TEST_CRASH: the struck NPC car, tracked in the log until that frame)

    // The police cars' light bars: three drawn parts each (the base, the left lamp, the right
    // lamp), from `first` in jeep_draw_. `agent`: the NPC car it sits on this frame, -1 none.
    struct Bar {
        size_t    first = 0;
        int       agent = -1;
        bool      siren = false;
        bool      blue = false;                          // an ambulance's (npc/medic.h): both lamps blue
        glm::vec3 lamp[2]{};                             // where the two lamps are (world): their glow (jeep_fx)
        bool      lit[2] = { false, false };
    };
    std::vector<Bar> bars;
    float flash_t = 0.0f;
    // The sirens that sound (siren_audio_tick): one source of the spatialiser
    // (AudioEngine::source_*) a police car whose siren is on, BY THE NPC ENGINE'S AGENT - not
    // by the bar, not by whether the car is drawn.
    struct Siren {
        uint32_t  src = 0;
        glm::vec3 pos{0.0f};                             // where it was last frame (an agent's number given to another car: not the same siren)
        float     log_t = 0.0f;                          // VIBE_LOG_TRAFFIC: a line every half second
        int       kind = 0;                              // siren::Kind: which clip it plays
    };
    std::unordered_map<int, Siren> sirens;
    CarHorns horns;                                      // the horns (vehicles/car_horn.cpp)
    int   siren_clip[2] = { 0, 0 };                      // police, ambulance (siren::Kind): 0 not asked for yet, 1 there, -1 none
    bool  siren_test_placed = false;                     // VIBE_TEST_SIREN=stay: the eye was put by the road
    struct AxleSound {
        tyre::Scrub contact;
        tyre::Voice voice;
        uint32_t stream=0;
        float tail=0;
        explicit AxleSound(bool front) : voice(front) {}
    };
    AxleSound tread[2]{AxleSound(true),AxleSound(false)};
    // The driven car's tyres on the ground and the air past it (engine/road_synth.h, car_tyre_audio).
    std::unique_ptr<RoadSynth> road;
    uint32_t road_snd = 0;
    float    road_log = 0.0f;
    // THE DRIVEN CAR'S VOICE (2026-12-12, engine/car_voice.h): the rules that tell its live engine what to do
    // (start, stop, shifts, limiter, pops, turbo), the car they are for (kept through the run-down after
    // getting out), what they said this frame; each wheel's spring a frame ago (a bump: road_synth.h).
    car_voice::OwnEngine own_eng;
    JeepState* own_car = nullptr;
    LiveEngine::Control own_ctl;
    bool     own_ctl_on = false;
    float    own_susp[4] = {}, own_bump_cool[4] = {}, own_susp_t = 0.0f;
    bool     own_susp_has = false;
    float    own_log = 0.0f;
    float    own_wait = 0.0f;                            // (seconds the start has waited for its live engine)
    uint8_t style_was[100] = {};                         // each NPC car's View::style last frame (VIBE_LOG_TRAFFIC: what changed)
};

}  // namespace vibe
