#pragma once
// Story scenes (vk_engine/story/story.cpp): their state. vk_engine.h knows only the name (story_); made on first
// use. The rules and the file's grammar: game/story_seq.h, game/story_lizard.h; docs/ARCHITECTURE.md "Story and cutscenes".
#include "engine/vk_engine.h"
#include "engine/vk_engine/settings_types.h"
#include "anim/character_animator.h"   // (MpAvatar holds one: the seated player's drawn body)
#include "game/story_lizard.h"
#include "game/story_seq.h"
#include "game/hotel_arrival.h"
#include "engine/weather_surface.h"
#include "engine/carry_bag.h"

#include <string>
#include <vector>

namespace vibe {

struct VulkanEngine::StoryState {
    game::story::Seq seq;
    std::string name;
    bool active = false;
    game::story::HotelArrival arrival;
    float t = 0.0f;                     // the scene's clock (seconds)
    float preroll = 0.0f;               // black at t = 0 while the place streams in, before the clock runs
    bool ending = false; float end_k = 0.0f;
    // what the player had before (given back at the end)
    RtSettings saved_rt{};
    float saved_season_w[4] = {};
    glm::vec3 saved_pos{0.0f}; float saved_yaw = 0.0f, saved_pitch = 0.0f;
    bool saved_fly = false, saved_holster = false;
    // (2026-12-13, part 2: the weather's own state - a scene with an `env at .. rain` sets it for a while; given back at its
    //  end and whenever the scene's weather is dry again)
    VulkanEngine::Wx saved_wx_cur{}, saved_wx_tgt{};
    float saved_weather_timer = 0.0f, saved_lightning_timer = 0.0f; bool saved_weather_init = false;
    WeatherSurface saved_ws{};
    int env_i = -1;                     // which setting is in force (story_seq.h env_index)
    bool raining = false;               // the scene's weather is rain now (the game's weather state is the scene's)
    size_t next_bolt = 0;               // the next `lightning` line
    bool hand = false;                  // the scene ended or was skipped by the player: its `handover` place is his (not at shutdown)
    // the actors as they are now
    struct Live {
        int kind = 0;                   // 0 other, 1 bus, 2 lizard, 3 stone, 4 the player (seated or standing), 5 a seated passenger, 6 a mark (a frame, nothing drawn), 7 a parked car, 8 a covered shape on the ground
        bool standing = false;          // the player: on his feet (story_seq.h stance_at mode 2) - pos is where his feet are
        bool lying = false, scared = false;      // a passenger: on the ground and still (`act t lie`); frightened (`act t scared`)
        bool rising = false; float rise_u = 0.0f;      // the player: getting up from his seat (`act t stand_up`), 0 .. 1 - player_body.cpp: a seat being left ("scenewalk")
        bool doors = false;             // a bus: its doors are open
        glm::vec3 pos{0.0f}; float yaw = 0.0f; float speed = 0.0f;
        glm::vec3 vel{0.0f};            // ("sceneturn") the player standing: how his feet really move (a step aside is not along his facing)
        glm::mat4 frame{1.0f};          // a bus: its frame as drawn (rocket.cpp bus_body_frame: tilted on its wheels) - what rides in it
        int look = 0;                   // a passenger: npc::View::look
        bool gone = false;              // a bus past the end of its rails: out of the scene (not drawn, not in the traffic's way)
        std::vector<glm::vec3> path;    // world points (a bus on rails)
        game::story::Lizard liz;
        std::vector<game::story::LizardAct> acts;
        float dust_acc = 0.0f;
        game::story::Carry carry;       // the player: the duffel (story_seq.h carry_at; agent "duffel")
        std::string take; float take_t = 0.0f, walked = 0.0f;      // the player: a whole recorded motion now (`act t take`: its clip, "" none) and how far into it; metres of this walk
        glm::vec3 put_at{0.0f}; float put_yaw = 0.0f;       // ... its put_down's place (the bag's bottom) and yaw, world
    };
    // (agent "duffel") THE DUFFEL BAG the player carries (engine/carry_bag.h): its model (assets/props/duffel, loaded on first
    // use), drawn from his posed hand while held, standing where his hand set it down after a put_down
    bool bag_tried = false, bag_shown = false, bag_had = false;
    std::vector<CastleMeshGpu> bag;
    glm::vec3 bag_down{0.0f}; float bag_down_yaw = 0.0f; bool bag_down_set = false;
    carry_bag::Swing bag_swing; float bag_t = -1.0f;      // (duffel3: the bag swings from the hand - engine/carry_bag.h; the scene clock it was last stepped at)
    std::vector<Live> live;
    // the camera
    game::story::CamOut cam;
    int last_shot = -1; uint64_t cut_frame = ~0ull;      // (the shot of the last frame; the frame of the last cut)
    glm::vec3 eye{0.0f}; glm::mat4 view{1.0f}; float fov = 40.0f; bool have_view = false;
    // (round 10) THE STREAMS LEAD THE CUT: within kStreamLead s of a cut to a place far off, the world's streams (game_loop.cpp
    // loop_upkeep, its polls) load round the NEXT shot's lens - the player is put there for them and back at the lens
    // after them (story_stream_lead_end), so the shadows, the ear and the picture stay with this shot
    bool lead = false; glm::vec3 lead_pos{0.0f}, cam_pos{0.0f};
    // sound
    size_t next_cue = 0;
    float  place_cue_t = -1.0f;         // (round 8) the clock up to which the place cues (act lift / act door) are done
    uint32_t music = 0;
    float duck = 1.0f, duck_to = 1.0f, duck_rate = 0.0f;      // the whole mix's gain under the scene (`duck`): now, where it goes, per second
    struct Src { uint32_t id = 0; int follow = -1; glm::vec3 at{0.0f}; float until = -1.0f, vol = 1.0f; bool music_like = false; };
    std::vector<Src> srcs;
    std::vector<size_t> typed_heard;                 // a typed card's letters whose key has been heard (story_tick)
    // keys
    bool prev_skip = true;
    // the props' models (loaded once)
    bool props_tried = false;
    std::vector<CastleMeshGpu> liz_proto[game::story::liz::kParts];
    struct LizardSkin; LizardSkin* liz_skin = nullptr;      // the lizard's bending skin (story/lizard_skin.cpp)
    std::vector<CastleMeshGpu> stone_proto;
    struct PropInst { int actor = -1; std::vector<CastleMeshGpu> parts[game::story::liz::kParts]; std::vector<CastleMeshGpu> stone; std::vector<CastleMeshGpu> rigid; bool drawn = false, tongue = false, lids = false; };      // (rigid: a car, a shroud - placed once)
    // (part 2) a parked car - the game's saloon, whole, one part a material - and a covered shape on the ground (made in code)
    std::vector<CastleMeshGpu> car_proto, jeep_proto, tag_proto;
    std::vector<PropInst> props;
    // the ground round the stone (make_lizard.py pebbles.mesh; story_props_setup lays it): a model per zone, the parts as laid
    std::vector<std::vector<CastleMeshGpu>> dress_proto; std::vector<std::string> dress_names;
    std::vector<CastleMeshGpu> dressing;
    glm::vec3 stone_c{0.0f}; float stone_top = 0.0f; glm::vec2 stone_r{0.18f, 0.14f}; float stone_yaw = 0.0f; bool has_stone = false;
    // the stone's top as a height grid of its own triangles (its frame: x right, z back; 1 cm cells) - what the lizard stands on
    std::vector<float> stone_h; glm::vec2 stone_g0{0.0f}; int stone_nx = 0, stone_nz = 0;
    static constexpr float kStoneCell = 0.01f;
    // the close ground round the stone (2026-12-11, liz3; story_props_setup): a fine mesh of earth laid over the ground as
    // drawn - its model (built once), and its heights (world, 5 mm cells from ground_g0) for what lies or walks on it
    std::vector<CastleMeshGpu> ground_proto;
    std::vector<float> ground_h; glm::vec2 ground_g0{0.0f}; int ground_n = 0;
    static constexpr float kGroundCell = 0.005f, kGroundR = 0.90f;
    // the player's body seated in the scene (kind 4), drawn as a body seen from outside (as tps.cpp draws his own)
    MpAvatar body_av; glm::mat4 body_prev{1.0f}; bool body_have_prev = false;
};

}  // namespace vibe
