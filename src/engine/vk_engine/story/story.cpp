// STORY SCENES: THE CUTSCENE PLAYER (2026-12-10; the rules and the file's grammar: game/story_seq.h; the lizard:
// game/story_lizard.h; docs/ARCHITECTURE.md "Story and cutscenes"). A scene is levels/city/story/<name>.seq. While it plays:
//   - the player's keys are off (story_input); Esc / pad Start / pad B skip it;
//   - the camera is the scene's (story_view, from world_render.cpp compute_frame_view) and the player is carried with it
//     in free flight, unseen, so the world streams, the listener hears and the LODs choose from where the camera is;
//   - the HUD is the cutscene's (HudMode::Cutscene: nothing of the game) - letterbox, fades, title cards (story_hud);
//   - the light, the weather and the camera's look (motion blur, flares, grain, depth of field) are the scene's
//     (story_env after apply_environment; story_dof for post_fx.cpp); everything the player had is given back after;
//   - the settings are not saved (maybe_autosave_settings waits);
//   - actors: a bus on rails is handed to bus_place as one more bus view (the shuttle bus's model, wheels, engine
//     sound with its Doppler: rocket.cpp) and the traffic stops behind it (story_obstacles); the lizard and its
//     stone are props drawn here (story_parts);
//   - seated people (2026-12-11, the bus interior): `player` is the player's own body on a seat (Ritler: his model and
//     outfit, posed by player_body.cpp with the seat's clips, drawn as tps.cpp draws his own body - story_draw_body),
//     `passenger` one of the NPC world's people seated (a view after its own: story_people_views). A seat `@bus r u f`
//     rides with the bus's frame as drawn (rocket.cpp bus_body_frame: tilted on its wheels), and so does a camera key on
//     `@bus`: inside, nothing moves against the bus.
// Hooks: VIBE_STORY=<scene>[:<frame>] plays a scene from that frame (default 60); VIBE_STORY_AT=<seconds> starts it
// that far in; VIBE_LOG_STORY=1 logs the camera and the actors once a second (=2: also the bus and the eye every frame);
// VIBE_STORY_SEG_YAW=1 the bus's old stepped heading on its rails.
#include "engine/resource.h"
#include "engine/stream_director.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/story.h"
#include "engine/vk_engine/story/story_atlas.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/audio.h"
#include "engine/carry_bag.h"
#include "engine/world_sound.h"
#include "engine/gpu_particles.h"
#include "engine/ground_cover.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/globe.h"
#include "engine/terrain.h"
#include "game/film_shot.h"
#include "game/mesh_pack.h"
#include "npc/npc.h"

#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <fstream>
#include <sstream>

#include "engine/tower.h"
#include "engine/world_places.h"

namespace vibe {
void story_read_jeep(std::vector<std::pair<std::string, game::LevelMesh>>& out);

void dress_group(game::LevelMesh& m, const std::string& name);       // rocket.cpp: a model part's material
void resi_read_car_parts(int kind, std::vector<std::pair<std::string, game::LevelMesh>>& out);      // residential.cpp: a car kind whole in its own frame (0 the saloon), one dressed mesh a material

namespace st = game::story;
namespace film = game::film;

namespace {
constexpr float kPreroll = 4.0f;         // black at the start while the place streams in, its grass included (the clock held at 0)
constexpr float kStreamLead = 3.0f;      // (round 10) seconds before a cut to a far place that the streams load round its lens
constexpr float kStreamJump = 25.0f;     // ... "far": the next shot's lens this many metres from this one's (round 15: 200 left the 76 m jump to the coast's fixed shot unwarmed - its rocks came in)
std::string read_text(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
int kind_of(const std::string& k) { return k == "bus" ? 1 : k == "lizard" ? 2 : k == "stone" ? 3 : k == "player" ? 4 : k == "passenger" ? 5 : k == "mark" ? 6 : k == "car" ? 7 : k == "tag" ? 8 : k == "jeep" ? 9 : 0; }
constexpr float kStandEyes = 1.66f;      // (a standing man's eyes over his feet: what a focus on him is set to)
constexpr float kSeatOverFloor = 0.44f;  // (tools/bus/make_bus.py seat(): the cushion's top FL + 0.44 - the player's feet on the floor under it)
// THE FILL (2026-12-11, `look fill <k>`): a film set's bounce card for the stone and the lizard, which the low sun lights
// from behind - a soft, wide light sprite from the camera's side and a little above (shadowed since 2026-12-11), a few metres of reach,
// so it lifts what the lens looks at and nothing of the land; it is never seen itself. Read by lights.cpp
// light_list_gather (story_lights_add), set every frame by story_tick.
struct StoryFill { bool on = false; glm::vec3 pos{0.0f}, aim{0.0f}; float k = 0.0f; };
StoryFill g_fill;
// THE KEY (2026-12-11, liz2, `look key <k>`): a reflector that throws the low sun onto the stone - from the sun's own
// side, 11 degrees up, warm, small (a shadow with an edge), shadowed. The sun itself at 2 - 4 degrees through the
// morning's haze puts next to nothing on the stone's level top (its share goes with the sine of its height), so neither
// a lit side nor the lizard's shadow showed, from whichever side the lens looked; a film crew sets a reflector there.
// Same gate as the fill (the camera within 6 m of the stone); set every frame by story_tick.
StoryFill g_key;
// THE BACK LIGHT (2026-12-11, liz3, a shot's own: `shot <t> back <k> <azimuth> <elevation>`): a second low light for one
// shot, from the side of or behind the subject - it lays the lizard's LONG shadow over the stone where that shot's lens
// sees it, and rims its back. The key comes from the sun's side: from the first camera its shadow falls away behind the
// animal. A narrow beam from 1.7 m, without a highlight (kVlMatte); off while a bus passes the stone.
StoryFill g_back;
// How much of the sun's disc a story scene keeps through the haze (`look sun_disc <k>`, 0 = as the game draws it):
// compose.frag gives back that share of the disc's light the froxel haze took (lens_fx.cpp moon_misc.z). Set by story_tick.
float g_sun_disc = 0.0f;
// THE STRIKE'S LIGHT ON THE GROUND (2026-12-13, round 6): the weather's lightning brightens the SKY; under a closed deck at
// night, in a picture three stops under and with no sky in it, the lamp-lit ground only got darker (the metering saw the
// bright sky). So while a scene's strike flashes, one cold light stands high over what the lens looks at, on the bolt's
// side, with the flash's own flicker (env lightning): the ground, the car and the rain light up blue-white, with shadows.
StoryFill g_strike;
}  // namespace
float story_sun_disc_k() { return g_sun_disc; }
namespace { float g_story_duck = 1.0f; }      // (`duck`: the whole mix x this while a scene says so - pilot.cpp's set_duck takes it in)
float story_duck_k() { return g_story_duck; }

void story_lights_add_() {
    if (g_strike.on && g_strike.k > 0.02f) {
        LightIn L;
        L.pos = g_strike.pos; L.reach = 110.0f; L.falloff = 1.5f; L.size = 0.6f; L.flags = kVlShadow;
        L.col = glm::vec3(0.72f, 0.84f, 1.0f) * (55.0f * g_strike.k);
        light_list_add(L);
    }
    if (!g_fill.on || g_fill.k < 0.01f) return;      // (the key is set with the fill: no fill, no key)
    LightIn L;
    // (2026-12-11, intro3: SHADOWED - "the lizard casts no shadow": a card's light is cast too. The sun at 2 - 3 degrees
    //  lights the stone's top at a grazing angle and its near side not at all, so the lizard's own sun shadow falls where
    //  the lens cannot see it; this soft one, from the camera's side, lays it on the stone behind and under the lizard)
    L.pos = g_fill.pos; L.reach = 3.0f; L.falloff = 2.0f; L.size = 0.45f; L.flags = kVlShadow | kVlFine;
    L.col = glm::vec3(1.0f, 0.90f, 0.76f) * g_fill.k;          // (warm: the sunlit land and road bounce it)
    L.dir = glm::normalize(g_fill.aim - g_fill.pos); L.cos_outer = std::cos(glm::radians(50.0f)); L.cos_inner = std::cos(glm::radians(25.0f));
    light_list_add(L);
    if (g_key.on && g_key.k >= 0.01f) {
        LightIn K;
        K.pos = g_key.pos; K.reach = 6.0f; K.falloff = 2.0f; K.size = 0.05f; K.flags = kVlShadow | kVlFine;
        K.col = glm::vec3(1.0f, 0.70f, 0.40f) * (5.5f * g_key.k);        // (the sun's colour that low)
        K.dir = glm::normalize(g_key.aim - g_key.pos); K.cos_outer = std::cos(glm::radians(50.0f)); K.cos_inner = std::cos(glm::radians(30.0f));
        light_list_add(K);
    }
    if (g_back.on && g_back.k >= 0.01f) {
        // (liz5: built as the key is - 1.7 m off, the same reach and size; the 3.5 m beam lit the stone and laid no shadow of
        //  the lizard to see - but a narrow beam: the stone's top and no more, a wide one lights the ground under itself
        //  brighter than the stone. kVlMatte: no highlight - toward the lens it was a white sheet over the stone's top)
        LightIn K;
        K.pos = g_back.pos; K.reach = 6.0f; K.falloff = 2.0f; K.size = 0.03f; K.flags = kVlShadow | kVlFine | kVlMatte;
        K.col = glm::vec3(1.0f, 0.72f, 0.42f) * (6.5f * g_back.k);
        K.dir = glm::normalize(g_back.aim - g_back.pos); K.cos_outer = std::cos(glm::radians(10.0f)); K.cos_inner = std::cos(glm::radians(6.0f));
        light_list_add(K);
    }
}

bool StorySys::story_active() const { return eng.story_ && eng.story_->active; }

// The ground as drawn from close by (the raymarch's full relief): what the lizard and its stone sit on.
float StorySys::story_ground(float x, float z) const {
    const float wl = eng.rt_.water_level;
    const int oct = std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24);
    const float h = world_ground_height(x, z, wl, oct);
    return h + std::max(0.0f, raymarch_ground_relief(x, z, h, wl));
}

// In a LAN session (somebody is connected, or we are connecting): net::Role Host, Client, Connecting.
static bool in_session(const net::Session* n) { return n && (n->role() == net::Role::Host || n->role() == net::Role::Client || n->role() == net::Role::Connecting); }

const char* StorySys::story_refusal() const {
    st::Busy b;
    b.driving = eng.jeep_driving(); b.riding = eng.jeep_ride_ >= 0; b.flying = eng.sys<PilotSys>().pilot_flying(); b.talking = eng.sys<TalkSys>().talk_active();
    b.seated = eng.sys<RestSys>().seat_busy(); b.in_bed = eng.sys<RestSys>().sleep_busy();
    b.in_session = in_session(eng.net_); b.off_home = !globe::current().home;
    return st::refusal(b);
}

bool StorySys::story_start(const std::string& name) {
    if (story_active()) return false;
    if (const char* why = story_refusal()) { log::warnf("[story] '%s' not started: %s", name.c_str(), why); return false; }
    const std::string path = res::where("asset:story/" + name + ".seq");
    const std::string text = read_text(path);
    if (text.empty()) { log::warnf("[story] %s: not there", path.c_str()); return false; }
    st::Seq seq = st::parse(text);
    for (const auto& e : seq.errors) log::warnf("[story] %s %s", path.c_str(), e.c_str());
    if (seq.shots.empty() || seq.length <= 0.0f) { log::warnf("[story] %s: no shots - not played", path.c_str()); return false; }
    if (!eng.story_) eng.story_ = new StoryState();
    StoryState& S = *eng.story_;
    // (the props' models stay loaded; everything else is this scene's)
    S.seq = std::move(seq); S.name = name;
    eng.sys<PackagesSys>().scene_clear_set(S.seq.clears);      // (`clear`: parked cars and the NPC world's people out of the picture - places/package_stream.cpp)
    S.active = true; S.t = 0.0f; S.preroll = kPreroll; S.ending = false; S.end_k = 0.0f;
    S.next_cue = 0; S.last_shot = -1; S.place_cue_t = -1.0f; S.have_view = false; S.prev_skip = true;
    S.srcs.clear();
    S.typed_heard.clear();             // (2026-12-13: kept from the last showing, the title was typed without its keys the second time)
    // ---- what the player has now, to give back
    if (eng.env_->applied) eng.env_swap_base();
    S.saved_rt = eng.rt_;
    if (eng.env_->applied) eng.env_swap_base();
    for (int i = 0; i < 4; ++i) S.saved_season_w[i] = eng.season_w_[i];
    S.saved_pos = eng.player_.position; S.saved_yaw = eng.player_.yaw; S.saved_pitch = eng.player_.pitch;
    S.saved_fly = eng.fly_mode_; S.saved_holster = eng.holstered_;
    S.saved_wx_cur = eng.wx_site_; S.saved_wx_tgt = eng.wx_tgt_; S.saved_weather_timer = eng.weather_timer_; S.saved_weather_init = eng.weather_init_;
    S.saved_lightning_timer = eng.lightning_timer_; S.saved_ws = eng.env_->ws;
    S.env_i = -1; S.raining = false; S.next_bolt = 0; S.hand = false;
    S.duck = S.duck_to = 1.0f; S.duck_rate = 0.0f;
    eng.fly_mode_ = true; eng.holstered_ = true; eng.player_.velocity = glm::vec3(0.0f);
    // ---- the scene's light and weather: a still clock at its hour, no weather of the game's, its season
    const st::Env& E = S.seq.env;
    if (E.hour >= 0.0f) { eng.rt_.day_night_enabled = true; eng.rt_.day_length_minutes = 0.0f; eng.rt_.time_of_day = E.hour; }
    eng.rt_.weather_enabled = false;
    if (E.dry) {
        // (summer's land without its rain: no snow, no frost, whatever month the game is in. Autumn until 2026-12-11 - its
        //  orange bushes were a bright blob beside the drone's road. Set once: weights held against the clock's season every
        //  frame jittered by a step a frame, and the drone's road went missing from the ground drawn from the air: set once, it is there)
        eng.rt_.season = 1;
        for (int i = 0; i < 4; ++i) eng.season_w_[i] = i == 1 ? 1.0f : 0.0f;
    }
    // ---- the camera profile (look <key> <value>)
    for (const auto& L : S.seq.look) {
        if (L.key == "motion_blur") { eng.rt_.motion_blur = std::clamp(L.v, 0.0f, 2.0f); eng.rt_.motion_blur_camera = true; }
        else if (L.key == "flare") { eng.rt_.lens_flare_enabled = L.v > 0.0f; eng.rt_.lens_flare_strength = L.v; }
        else if (L.key == "sun_glare") eng.rt_.sun_glare_strength = L.v;
        else if (L.key == "glare") eng.rt_.glare_strength = L.v;
        else if (L.key == "grain") eng.rt_.film_grain = L.v;
        else if (L.key == "vignette") eng.rt_.vignette_strength = L.v;
        else if (L.key == "shafts") eng.rt_.sun_shaft_intensity = L.v;
        else if (L.key == "bloom") eng.rt_.bloom_strength = L.v;
        else if (L.key == "exposure") eng.rt_.exposure_comp_ev = L.v;
        else if (L.key == "mist") eng.rt_.lake_mist = std::clamp(L.v, 0.0f, 3.0f);                // (the mist lying on the water and the low land: atmosphere.cpp)
        else if (L.key == "fog_falloff") eng.rt_.fog_height_falloff = std::max(L.v, 0.001f);       // (the height fog thins out by this per metre: lower = a deeper layer)
    }
    // ---- the actors
    S.live.assign(S.seq.actors.size(), StoryState::Live{});
    S.props.clear(); S.has_stone = false;
    // (the marks first: fixed frames that other actors' places are given in, wherever in the file they stand)
    for (size_t i = 0; i < S.seq.actors.size(); ++i) {
        const st::Actor& A = S.seq.actors[i];
        if (kind_of(A.kind) != 6) continue;
        S.live[i].kind = 6; S.live[i].yaw = glm::radians(S.seq.heading + A.yaw);
        S.live[i].pos = story_place(A.at);
        if (A.has_level) S.live[i].pos.y = A.level;
    }
    for (size_t i = 0; i < S.seq.actors.size(); ++i) {
        const st::Actor& A = S.seq.actors[i];
        StoryState::Live& L = S.live[i];
        L.kind = kind_of(A.kind);
        // (in a mark's frame: turned with it)
        const bool in_mark = A.at.actor >= 0 && size_t(A.at.actor) < S.live.size() && S.live[size_t(A.at.actor)].kind == 6 && L.kind != 6;
        L.yaw = (in_mark ? S.live[size_t(A.at.actor)].yaw : glm::radians(S.seq.heading)) + glm::radians(A.yaw);
        L.pos = story_place(A.at);
        if (A.has_level) L.pos.y = A.level;
        L.look = A.look >= 0 ? A.look : int((uint8_t(npc::Dress::Civilian) << 4) | uint8_t(i % 8));      // (a passenger's clothes, face: npc::View::look)
        for (const st::Place& p : A.path) L.path.push_back(story_place(p));
        if (!A.road.empty()) {          // (on rails along a road of the network: its centre line, a lane's width to the right)
            const float dir = A.road_s1 >= A.road_s0 ? 1.0f : -1.0f;
            const int n = std::max(2, int(std::abs(A.road_s1 - A.road_s0) / 4.0f) + 1);
            // (`by <actor>`: the chainages count from the road's point nearest that actor - the road's vertex nearest to it,
            //  and that vertex's own chainage as highway::nearest tells it)
            float s_base = 0.0f;
            if (const int by = A.road_by.empty() ? -1 : S.seq.actor(A.road_by); by >= 0) {
                const glm::vec3 m = S.live[size_t(by)].pos;
                glm::vec3 best(0.0f); float bd = 1e30f;
                if (const std::vector<glm::vec3>* P = highway::road_points(A.road)) for (const glm::vec3& q : *P) { const float d = glm::distance(glm::vec2(q.x, q.z), glm::vec2(m.x, m.z)); if (d < bd) { bd = d; best = q; } }
                float d = 0.0f, h = 0.0f, s = 0.0f; int li = -1;
                if (bd < 1e29f && highway::nearest(best.x, best.z, 6.0f, d, h, s, li) && li == highway::road_line(A.road)) s_base = s;
                else log::warnf("[story] actor %s: road '%s' has no point by '%s'", A.name.c_str(), A.road.c_str(), A.road_by.c_str());
                log::infof("[story] actor %s: road '%s' is nearest '%s' at chainage %.0f, (%.0f, %.1f, %.0f), %.0f m off", A.name.c_str(), A.road.c_str(), A.road_by.c_str(), double(s_base), double(best.x), double(best.y), double(best.z), double(bd));
            }
            for (int k = 0; k < n; ++k) {
                const float s = s_base + A.road_s0 + (A.road_s1 - A.road_s0) * float(k) / float(n - 1);
                glm::vec3 p; glm::vec2 d;
                if (!highway::road_point(A.road, s, p, d)) continue;
                d *= dir;
                L.path.push_back(p + glm::vec3(-d.y, 0.0f, d.x) * A.road_lane);
            }
            if (L.path.size() < 2) log::warnf("[story] actor %s: road '%s' %.0f .. %.0f not found", A.name.c_str(), A.road.c_str(), double(A.road_s0), double(A.road_s1));
            else log::infof("[story] actor %s: its rails from (%.0f, %.1f, %.0f) to (%.0f, %.1f, %.0f)", A.name.c_str(), double(L.path.front().x), double(L.path.front().y), double(L.path.front().z), double(L.path.back().x), double(L.path.back().y), double(L.path.back().z));
        }
        if (L.kind == 2) {
            L.liz = st::Lizard{}; L.liz.pos = L.pos; L.liz.yaw = L.yaw;
            for (const st::Act& X : A.acts) {
                st::LizardAct a; a.t = X.t; a.what = X.what; a.a = X.a; a.b = X.b;
                if (X.has_at) { a.has_at = true; a.at = story_place(X.at); }
                if (X.has_yaw) { a.has_yaw = true; a.yaw = glm::radians(S.seq.heading + X.yaw); }
                L.acts.push_back(a);
            }
            std::stable_sort(L.acts.begin(), L.acts.end(), [](const st::LizardAct& x, const st::LizardAct& y) { return x.t < y.t; });
        }
    }
    story_props_setup();
    // VIBE_STORY_AT=<seconds>: the scene from that far in (its actors stepped there; music and sounds from there on)
    if (static const char* at = std::getenv("VIBE_STORY_AT"); at) {      // VIBE_STORY_AT=<seconds>: a story scene starts that far in (its actors stepped there)
        const float t0 = std::max(0.0f, float(std::atof(at)));
        while (S.next_cue < S.seq.cues.size() && S.seq.cues[S.next_cue].t < t0 - 0.05f) {
            // (a music cue before t0 still starts, from where it would be - only the last one)
            ++S.next_cue;
        }
        for (float u = 0.0f; u < t0; u += 1.0f / 60.0f) { S.t = u; story_actors(1.0f / 60.0f); }
        S.t = t0;
    }
    log::infof("[story] '%s' starts: %.1f s, %zu shots, %zu actors, %zu cues (Esc / pad B skips)", name.c_str(), double(S.seq.length),
               S.seq.shots.size(), S.seq.actors.size(), S.seq.cues.size());
    if (std::string_view o; story_player_outfit(o))
        log::infof("[story] the player wears '%.*s'%s", int(o.size()), o.data(), eng.sys<BodySys>().player_outfit_now() > 0 || o == "own" ? "" : " - not an outfit of his body here: his own");
    return true;
}

// A place of the file in the world now (the scene's frame or an actor's).
glm::vec3 StorySys::story_place(const st::Place& p) const {
    const StoryState& S = *eng.story_;
    if (p.actor >= 0 && size_t(p.actor) < S.live.size()) {
        const StoryState::Live& L = S.live[size_t(p.actor)];
        if (L.kind == 1) return glm::vec3(L.frame * glm::vec4(p.p.x, p.p.y, -p.p.z, 1.0f));      // (a bus: its frame as drawn, tilt and all)
        st::Frame f; f.o = L.kind == 2 ? L.liz.pos : L.pos; f.yaw = L.kind == 2 ? L.liz.yaw : L.yaw;
        return f.at(p.p);
    }
    return st::scene_point(S.seq, p.p, [this](float x, float z) { return story_ground(x, z); });
}

void StorySys::story_stop(bool skipped) {
    if (!story_active()) return;
    StoryState& S = *eng.story_;
    log::infof("[story] '%s' %s at %.1f s", S.name.c_str(), skipped ? "skipped" : "ends", double(S.t));
    S.active = false;
    if (S.name == "intro" && S.hand) {
        S.arrival.phase = st::HotelArrival::FreeWalk;
        eng.reset_inventory({false});
    }
    eng.sys<PackagesSys>().scene_clear_set({});               // (what the scene's `clear` lines kept out is back)
    g_fill.on = false; g_key.on = false; g_back.on = false; g_strike.on = false; g_sun_disc = 0.0f; g_story_duck = 1.0f;
    cover::home().remove("story_stone");
    S.body_av.drawn = false; S.body_have_prev = false;
    // the sounds
    if (eng.audio_) { if (S.music) eng.audio_->music_stop(S.music, skipped ? 0.6f : 2.5f); S.music = 0; }
    for (auto& q : S.srcs) {
        if (q.music_like) { if (eng.audio_) eng.audio_->music_stop(q.id, 0.3f); }
        else if (eng.world_sound_) eng.world_sound_->source_stop(q.id);
    }
    S.srcs.clear();
    // what the player had (the clock and weather driver recomputes its values from them next frame)
    eng.rt_ = S.saved_rt;
    eng.env_->applied = false;
    // (the weather's own state, which a scene's rain took over: as it was)
    eng.wx_cur_ = eng.wx_site_ = S.saved_wx_cur; eng.wx_tgt_ = S.saved_wx_tgt; eng.weather_timer_ = S.saved_weather_timer; eng.weather_init_ = S.saved_weather_init;
    eng.lightning_timer_ = S.saved_lightning_timer; eng.lightning_t_ = -1.0f;
    if (S.raining) eng.env_->ws = S.saved_ws;
    S.raining = false;
    for (int i = 0; i < 4; ++i) eng.season_w_[i] = S.saved_season_w[i];
    eng.player_.position = S.saved_pos; eng.prev_player_position_ = S.saved_pos;
    eng.player_.yaw = S.saved_yaw; eng.player_.pitch = S.saved_pitch; eng.player_.velocity = glm::vec3(0.0f);
    // (`handover <place> [yaw]`: the story has taken him somewhere - he plays on there, on his feet, looking that way;
    //  skipped or played to its end alike. His settings are his own again either way.)
    //  Not when the game is closed or a LAN session cut the scene short: then he is where he was.
    if (S.seq.has_handover && S.hand) {
        const glm::vec3 feet = story_place(S.seq.handover);
        const st::Place& hp = S.seq.handover;
        const float base = hp.actor >= 0 && size_t(hp.actor) < S.live.size() ? S.live[size_t(hp.actor)].yaw : glm::radians(S.seq.heading);
        eng.player_.position = feet + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.03f, 0.0f); eng.prev_player_position_ = eng.player_.position;
        eng.player_.yaw = base + glm::radians(S.seq.handover_yaw); eng.player_.pitch = 0.0f;
        eng.fly_mode_ = false;
        // (the owner, 2026-12-14: "after intro I don't have the military outfit anymore") - he plays on as the scene's player
        // actor was dressed (`outfit uniform`: Ritler's field uniform): that becomes his own choice (player_outfit_set)
        for (size_t i = 0; i < S.live.size(); ++i)
            if (S.live[i].kind == 4 && !S.seq.actors[i].outfit.empty()) {
                const bool has = eng.sys<BodySys>().player_outfit_set(S.seq.actors[i].outfit);
                log::infof("[story] he plays on in his outfit '%s'%s", S.seq.actors[i].outfit.c_str(), has ? "" : " (not on the body he has now)");
            }
        log::infof("[story] the player plays on at (%.1f, %.1f, %.1f)", double(eng.player_.position.x), double(eng.player_.position.y), double(eng.player_.position.z));
    }
    eng.fly_mode_ = S.saved_fly; eng.holstered_ = eng.inventory_.empty() || S.saved_holster;
    eng.prev_view_proj_valid_ = false;         // (a cut back to the game: no history across it)
    eng.prev_menu_key_ = true;                 // (the Esc that skipped does not open the menu as well)
    for (auto& P : S.props) P.drawn = false;
}

void StorySys::story_input(InputFrame& in, float /*dt*/) {
    if (eng.story_ && eng.story_->arrival.phase != st::HotelArrival::Off && !story_active() && eng.state_ == State::Playing) {
        bool moving = false;
        const int stop = eng.sys<TowerSys>().tower_lift_at(&moving);
        if (eng.story_->arrival.exit(stop, moving) && !story_start("general"))
            eng.story_->arrival.phase = st::HotelArrival::FreeWalk;
    }
    // VIBE_STORY=<scene>[:<frame>]: plays that scene at that frame (default 60) - a test, or a start straight into it
    if (static const char* hook = std::getenv("VIBE_STORY"); hook && eng.state_ == State::Playing) {      // VIBE_STORY=<scene>[:<frame>]: plays levels/city/story/<scene>.seq at that frame (default 60)
        static bool done = false;
        std::string s = hook; int at = 60;
        if (const size_t c = s.find(':'); c != std::string::npos) { at = std::atoi(s.c_str() + c + 1); s.resize(c); }
        if (!done && int(eng.frame_number_) >= at) { done = true; story_start(s); }
    }
    if (!story_active()) return;
    StoryState& S = *eng.story_;
    // (somebody joined, or we found a host, while it plays: its clock and weather are not the session's - story_seq.h refusal)
    if (in_session(eng.net_)) { story_stop(true); return; }
    const bool skip = in.menu_key || in.nav.back;
    if (skip && !S.prev_skip) { S.hand = true; story_stop(true); in = InputFrame{}; return; }
    S.prev_skip = skip;
    InputFrame keep{};
    keep.using_pad = in.using_pad; keep.pad_connected = in.pad_connected; keep.screenshot = in.screenshot;
    in = keep;
}

// The actors one step on (the scene's clock is already at S.t).
void StorySys::story_actors(float dt) {
    StoryState& S = *eng.story_;
    for (size_t i = 0; i < S.live.size(); ++i) {
        StoryState::Live& L = S.live[i];
        const st::Actor& A = S.seq.actors[i];
        if ((L.kind == 1 || L.kind == 9) && L.path.size() >= 2) {          // a bus on rails
            const st::RailRun run = st::rail_run(A, S.t);      // (its speed may change on cue: it pulls up, stands, drives on)
            const float dist = run.dist;
            const st::RailPose r = st::rail_at(L.path, dist);
            float total = 0.0f;
            for (size_t k = 0; k + 1 < L.path.size(); ++k) total += glm::length(glm::vec2(L.path[k + 1].x - L.path[k].x, L.path[k + 1].z - L.path[k].z));
            // (2026-12-14, the owner: "the outside world is moving very jittery" from inside the bus) The rails are a
            //  polyline with a corner every 4 m: the segment's own yaw turned the bus - and the camera riding in it - by a
            //  step at every corner, six times a second at 24 m/s. Its heading is now the line from the rear axle's
            //  point on the rails to the front axle's, as a real vehicle's: continuous through the corners.
            L.pos = r.p; if (L.kind == 1) L.pos.y = eng.sys<CarGroundSys>().car_ground(r.p.x, r.p.z); L.yaw = st::rail_heading(L.path, dist, 3.8f, r.yaw);
            if (static const bool seg = std::getenv("VIBE_STORY_SEG_YAW") != nullptr; seg) L.yaw = r.yaw;      // VIBE_STORY_SEG_YAW=1: the old stepped heading (a comparison)
            L.speed = (dist > 0.0f && dist < total) ? run.speed : 0.0f;
            if (L.kind == 1) L.frame = eng.sys<RocketSys>().bus_body_frame(L.pos, L.yaw, true);
            // (past its rails' end it leaves the scene: a second bus on another stretch is a cut in the journey; and it is
            //  not there before its `start` - 2026-12-13: a later stretch's bus stood on its road from the scene's first second)
            L.gone = dist > total + 0.5f || S.t < A.start;
            L.doors = st::doors_open(A, S.t);
        } else if (L.kind == 2) {
            auto surface = [&](float x, float z) { return story_lizard_surface(x, z); };
            st::lizard_step(L.liz, L.acts, dt, surface);
        }
    }
    for (size_t i = 0; i < S.live.size(); ++i)
        if (StoryState::Live& L = S.live[i]; L.kind == 5 || L.kind == 7 || L.kind == 8) L.gone = !st::shown_at(S.seq.actors[i], S.t);
    // the seated people, after what they ride in: the seat point in its frame, their heading the frame's and their own yaw
    for (size_t i = 0; i < S.live.size(); ++i) {
        StoryState::Live& L = S.live[i];
        if (L.kind != 4 && L.kind != 5) continue;
        const st::Actor& A = S.seq.actors[i];
        // (the player may change seats or stand up on cue: st::stance_at - `act t seat <place>`, `act t stand <place>`, `act t walk <m> <s>`)
        const st::Stance z = st::stance_at(A, S.t);
        // (where a stance puts him: the place, its yaw, standing where he rose - the seat's foot -, the walk so far)
        auto put = [&](const st::Stance& s, glm::vec3& p, float& y, float& v) {
            const st::Place& at = s.at ? s.at->at : A.at;
            const float own_yaw = s.at ? (s.at->has_yaw ? s.at->yaw : 0.0f) : A.yaw;
            p = story_place(at);
            const int on = at.actor;
            const bool rides = on >= 0 && size_t(on) < S.live.size();
            y = (rides ? S.live[size_t(on)].yaw : glm::radians(S.seq.heading)) + glm::radians(own_yaw);
            v = rides ? S.live[size_t(on)].speed : 0.0f;
            const glm::vec3 f(std::sin(y), 0.0f, -std::cos(y));
            if (s.rose) { p.y -= 0.44f; p += f * 0.30f; }      // ("scenewalk": stood up - on the seat's floor, 0.30 m before it: seat_choice.h seated_root)
            if (s.mode == 2) { p += f * s.walked; v = s.speed; }
            // ("sceneturn") the legs after each turn in place, and a turn under way (the shortest way round, eased)
            if (s.mode == 2) {
                const float frame = y - glm::radians(own_yaw);
                for (const st::Stance::Leg& Lg : s.legs) {
                    y = frame + glm::radians(Lg.yaw_deg);
                    p += glm::vec3(std::sin(y), 0.0f, -std::cos(y)) * Lg.walked;
                }
                if (s.turn) {
                    const float a = frame + glm::radians(s.turn_from_deg), b = frame + glm::radians(s.turn->a);
                    const float u = s.turn_u, e = u * u * (3.0f - 2.0f * u);
                    y = a + std::remainder(b - a, 6.2831853f) * e;
                }
            }
        };
        put(z, L.pos, L.yaw, L.speed);
        L.standing = z.mode == 2;
        L.lying = z.lying; L.scared = false;
        for (const st::Act& X : A.acts) L.scared = L.scared || (X.what == "scared" && X.t <= S.t && !z.lying);
        L.rising = z.rising; L.rise_u = z.rise_u;
        L.walked = z.mode == 2 && !z.step && !z.turn && z.legs.empty() ? z.walked : 0.0f;
        L.take.clear();
        if (const st::Act* T = L.kind == 4 && eng.body_animator_ ? st::take_at(A, S.t) : nullptr) {
            // (a recorded motion that ends at its place: back from there by what is left of the clip's own travel)
            if (const anim::ClipId id = eng.anim_set_.runtime->find_clip("kimodo_" + T->word); id >= 0) {
                L.take = "kimodo_" + T->word; L.take_t = S.t - T->t;
                const float dur = eng.anim_set_.runtime->clip(id).duration;
                const glm::vec3 d = eng.body_animator_->action_root(id, dur).t - eng.body_animator_->action_root(id, std::min(L.take_t, dur)).t;
                L.pos -= glm::vec3(std::cos(L.yaw), 0.0f, std::sin(L.yaw)) * d.x + glm::vec3(-std::sin(L.yaw), 0.0f, std::cos(L.yaw)) * d.z;
            }
        }
        // ("duffel") what he carries, and where a put_down sets it
        if (L.kind == 4) {
            L.carry = st::carry_at(A, S.t);
            if (L.carry.put) {
                L.put_at = story_place(L.carry.put->at);
                const int on = L.carry.put->at.actor;
                L.put_yaw = (on >= 0 && size_t(on) < S.live.size() ? S.live[size_t(on)].yaw : glm::radians(S.seq.heading)) + glm::radians(L.carry.put->has_yaw ? L.carry.put->yaw : 0.0f);
            }
            if (L.carry.phase != st::Carry::PuttingDown && L.carry.phase != st::Carry::Down && L.carry.phase != st::Carry::PickingUp) S.bag_down_set = false;
        }
        // ("scenewalk") stepping out: from where he stood to the step's place, eased; facing the way he goes, then the place's yaw
        if (z.step && z.from) {
            glm::vec3 p0, p1; float y0, y1, v0;
            put(*z.from, p0, y0, v0);
            st::Stance to; to.mode = 2; to.at = z.step;
            put(to, p1, y1, v0);
            const float u = z.step_u, e = u * u * (3.0f - 2.0f * u);
            const glm::vec3 d = p1 - p0;
            const float flat = glm::length(glm::vec2(d.x, d.z)), secs = st::step_out_time(*z.step);
            const float yt = flat > 0.05f ? std::atan2(d.x, -d.z) : y0;
            auto turn = [](float a, float b, float k) { return a + std::remainder(b - a, 6.2831853f) * k; };
            const float k_in = std::clamp(u / 0.3f, 0.0f, 1.0f), k_out = std::clamp((u - 0.7f) / 0.3f, 0.0f, 1.0f);
            L.pos = p0 + d * e;
            // ("turnfix", 2026-12-15) facing the way, then the place's yaw - as before "sceneturn". A step aside turned once over the
            // whole step (sceneturn's rule) slid MORE on the LaFAN1 v5 cook and the shipped set at the same seconds (1.8 against
            // 0.5 - 1.6 cm/s over 1.4 s; harness scene_aside14 / scene_aside14_old): taken out. What helps a step with a turn is TIME:
            // over 1.0 s it slid 1.5 - 5.0 cm/s (by the set), over 1.4 s 0.5 - 1.6. The feet are told the way he really moves (L.vel).
            L.yaw = k_out > 0.0f ? turn(yt, y1, k_out * k_out * (3.0f - 2.0f * k_out)) : turn(y0, yt, k_in * k_in * (3.0f - 2.0f * k_in));
            L.speed = secs > 1e-3f ? flat / secs * 6.0f * u * (1.0f - u) : 0.0f;      // (the eased way's pace)
            L.vel = flat > 0.05f ? glm::vec3(d.x, 0.0f, d.z) / flat * L.speed : glm::vec3(0.0f);
        } else L.vel = glm::vec3(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)) * (L.standing ? L.speed : 0.0f);
    }
}

// The close ground round the stone (story_props_setup, liz3): its height at (x, z), or g - the ground as drawn - outside it.
template <class StoryState> static float story_patch_h(const StoryState& S, float x, float z, float g) {      // (a template: the state is the engine's own type)
    if (S.ground_h.empty()) return g;
    const float gx = (x - S.ground_g0.x) / StoryState::kGroundCell, gz = (z - S.ground_g0.y) / StoryState::kGroundCell;
    const int ix = int(std::floor(gx)), iz = int(std::floor(gz));
    if (ix < 0 || iz < 0 || ix + 1 >= S.ground_n || iz + 1 >= S.ground_n) return g;
    const float fx = gx - float(ix), fz = gz - float(iz);
    auto at = [&](int a, int b) { return S.ground_h[size_t(b) * size_t(S.ground_n) + size_t(a)]; };
    return std::max(g, (at(ix, iz) * (1.0f - fx) + at(ix + 1, iz) * fx) * (1.0f - fz) + (at(ix, iz + 1) * (1.0f - fx) + at(ix + 1, iz + 1) * fx) * fz);
}

// What the lizard stands on: the ground as drawn, or the stone's top - its own triangles as a 1 cm height grid
// (story_props_setup), in the stone's frame. (Until 2026-12-11 an ellipsoid's guess of the top: on the real dome the
// lizard stood off it in places - "it floats a bit in the air".)
float StorySys::story_lizard_surface(float x, float z) const {
    const StoryState& S = *eng.story_;
    const float g = story_patch_h(S, x, z, story_ground(x, z));
    if (!S.has_stone || S.stone_h.empty()) return g;
    const glm::vec3 d(x - S.stone_c.x, 0.0f, z - S.stone_c.z);
    const glm::vec3 f(std::sin(S.stone_yaw), 0.0f, -std::cos(S.stone_yaw)), r(std::cos(S.stone_yaw), 0.0f, std::sin(S.stone_yaw));
    const float lx = glm::dot(d, r), lz = -glm::dot(d, f);           // (the model's x right, z back)
    const float gx = (lx - S.stone_g0.x) / StoryState::kStoneCell - 0.5f, gz = (lz - S.stone_g0.y) / StoryState::kStoneCell - 0.5f;
    const int ix = int(std::floor(gx)), iz = int(std::floor(gz));
    if (ix < 0 || iz < 0 || ix + 1 >= S.stone_nx || iz + 1 >= S.stone_nz) return g;
    const float fx = gx - float(ix), fz = gz - float(iz);
    auto at = [&](int a, int b) { return S.stone_h[size_t(b) * size_t(S.stone_nx) + size_t(a)]; };
    const float h00 = at(ix, iz), h10 = at(ix + 1, iz), h01 = at(ix, iz + 1), h11 = at(ix + 1, iz + 1);
    if (h00 < -1.0f || h10 < -1.0f || h01 < -1.0f || h11 < -1.0f) {          // (the stone's edge: the highest of what is there)
        const float m = std::max(std::max(h00, h10), std::max(h01, h11));
        return m < -1.0f ? g : std::max(g, S.stone_c.y + m);
    }
    const float h = (h00 * (1.0f - fx) + h10 * fx) * (1.0f - fz) + (h01 * (1.0f - fx) + h11 * fx) * fz;
    return std::max(g, S.stone_c.y + h);
}

void StorySys::story_tick(float dt) {
    if (!story_active()) return;
    StoryState& S = *eng.story_;
    float sdt = 0.0f;
    if (S.preroll > 0.0f) {
        S.preroll -= dt;
        if (S.preroll <= 0.0f) log::infof("[story] the clock starts: frame %llu, audio frame %llu", static_cast<unsigned long long>(eng.frame_number_), static_cast<unsigned long long>(AudioEngine::played_frames()));
    }
    else { sdt = dt; S.t += dt; }
    // VIBE_STORY_SHOTS="<s>,<s>,...": pictures <screenshot>_s0.png .. at those seconds of the scene's clock; the last is
    // the --screenshot one and ends the run (before / after stills of a sequence's shots in one run)
    if (static const char* ss = std::getenv("VIBE_STORY_SHOTS"); ss && !eng.opts_.screenshot_path.empty() && S.preroll <= 0.0f) {      // VIBE_STORY_SHOTS="<s>,<s>,...": story pictures <shot>_s0.png .. at those scene seconds; the last ends the run
        static std::vector<float> at; static size_t next = 0;
        if (at.empty()) for (const char* q = ss; q && *q; q = std::strchr(q, ','), q = q ? q + 1 : q) at.push_back(float(std::atof(q)));
        if (next < at.size() && S.t >= at[next]) {
            if (next + 1 == at.size()) {
                eng.opts_.screenshot_after_frames = int(eng.frame_number_) + 1;
                if (eng.opts_.max_frames >= 0) eng.opts_.max_frames = eng.opts_.screenshot_after_frames + 20;
            } else {
                std::string p = eng.opts_.screenshot_path;
                const size_t dot = p.rfind('.');
                eng.pending_screenshot_path_ = p.substr(0, dot) + "_s" + std::to_string(next) + (dot == std::string::npos ? std::string(".png") : p.substr(dot));
                eng.pending_shot_ui_ = true;          // (with the letterbox and the cards, as the last one)
            }
            ++next;
        }
    }
    // VIBE_STORY_FILM="<from>,<to>": with --screenshot <file>.mp4, those seconds of the scene as one film; the last frame ends the run
    if (static const char* sf = std::getenv("VIBE_STORY_FILM"); sf && S.preroll <= 0.0f) {      // VIBE_STORY_FILM="<from s>,<to s>": those scene seconds into the --screenshot .mp4 (60 a second, VIBE_SHOT_CLOCK=1), then the run ends
        static bool begun = false; float a = 0.0f, b = 0.0f;
        if (!begun && std::sscanf(sf, "%f,%f", &a, &b) == 2 && S.t >= a) {
            begun = true;
            eng.opts_.screenshot_after_frames = int(eng.frame_number_) + 1;
            eng.opts_.screenshot_burst = std::max(2, int((b - a) * 60.0f + 0.5f));
            eng.opts_.max_frames = eng.opts_.screenshot_after_frames + eng.opts_.screenshot_burst + 20;
            log::infof("[story] filming from %.3f s, %d frames", double(S.t), eng.opts_.screenshot_burst);
        }
    }
    S.body_av.drawn = false;           // (player_body.cpp poses the seated player after this: story_body_after_pose)
    story_actors(sdt);
    story_weather();
    // ---- cues
    while (S.preroll <= 0.0f && S.next_cue < S.seq.cues.size() && S.seq.cues[S.next_cue].t <= S.t) {
        const st::Cue& Q = S.seq.cues[S.next_cue++];
        if (!eng.audio_) continue;
        if (Q.kind == 0) {
            if (S.music) eng.audio_->music_stop(S.music, 1.0f);
            S.music = eng.audio_->music_start(Q.file, Q.vol, Q.fade);
            log::infof("[story] %.2f s: music %s%s", double(S.t), Q.file.c_str(), S.music ? "" : " (could not be played)");
        } else if (Q.kind == 1) {
            if (S.music) eng.audio_->music_stop(S.music, Q.fade);
            S.music = 0;
        } else if (Q.kind == 3) {
            if (S.music) eng.audio_->music_volume(S.music, Q.vol, Q.fade);
        } else if (Q.kind == 4) {
            S.duck_to = Q.vol; S.duck_rate = Q.fade > 1e-3f ? std::abs(Q.vol - S.duck) / Q.fade : 1e6f;
        } else {
            StoryState::Src q; q.follow = Q.follow; q.until = Q.until; q.vol = Q.vol;
            q.at = Q.positional && Q.follow < 0 ? story_place(Q.at) : glm::vec3(0.0f);
            // (a placed sound is one of the game's clips, by its file's name; anything else plays as it is, unplaced)
            ClipID clip = ClipID::Count;
            const std::string stem = std::filesystem::path(Q.file).stem().string();
            for (int c = 0; c < int(ClipID::Count); ++c) if (eng.audio_->clip_name(ClipID(c)) == stem) { clip = ClipID(c); break; }
            if (Q.positional && clip != ClipID::Count && eng.world_sound_) {
                // (`ref <m>`: heard from further off - the distance within which it is at full loudness; the scene's bus is
                //  heard coming before it is seen)
                sound_space::Shape shape; if (Q.ref > 0.0f) shape.ref_m = Q.ref;
                q.id = eng.world_sound_->source_start(clip, shape, Q.loop);
            } else {
                q.id = eng.audio_->music_start(Q.file, Q.vol, 0.05f); q.music_like = true;
            }
            if (q.id) S.srcs.push_back(q);
            log::infof("[story] %.2f s: sound %s%s", double(S.t), Q.file.c_str(), q.id ? "" : " (could not be played)");
        }
    }
    // ---- a place's lifts and doors on cue (round 8: `act .. lift` / `act .. door`, st::place_cues) - the tower's
    for (const st::PlaceCue& c : st::place_cues(S.seq, S.place_cue_t, S.t)) {
        if (c.lift) eng.sys<TowerSys>().tower_lift_press(c.shaft, c.stop);
        else if (c.press) { if (!eng.sys<TowerSys>().tower_press(c.door)) log::warnf("[story] %.2f s: no button '%s' to press", double(S.t), c.door.c_str()); }      // ("press": the fingertip's contact)
        else if (!eng.sys<TowerSys>().tower_cue(c.door, c.open)) log::warnf("[story] %.2f s: no door '%s' to %s", double(S.t), c.door.c_str(), c.open ? "open" : "close");
        log::infof("[story] %.2f s: %s", double(S.t), c.lift ? "a lift's key" : c.door.c_str());
    }
    S.place_cue_t = S.t;
    S.duck += std::clamp(S.duck_to - S.duck, -S.duck_rate * dt, S.duck_rate * dt);
    g_story_duck = S.duck;
    // ---- a typed card's keys (st::typed_times): one click a letter, the space bar's own for a space - four keys taken by
    //      the letter's place so a word never repeats the same one twice running (levels/city/story/keys/, tools/story/make_keys.pl).
    //      Unplaced and quiet under the score; each is let go after 0.3 s (music_stop frees it). A scene started part way
    //      (VIBE_STORY_AT) hears no burst of the letters already typed.
    if (S.typed_heard.size() != S.seq.cards.size()) {
        S.typed_heard.resize(S.seq.cards.size());
        for (size_t c = 0; c < S.seq.cards.size(); ++c) S.typed_heard[c] = st::typed_count(S.seq.cards[c], S.t);
    }
    for (size_t c = 0; c < S.seq.cards.size(); ++c) {
        const st::Card& C = S.seq.cards[c];
        if (C.cps <= 0.0f) continue;
        const size_t n = st::typed_count(C, S.t);
        for (size_t& k = S.typed_heard[c]; k < n; ++k) {
            if (!eng.audio_) continue;
            static const char* const kKeys[4] = { "assets/story/keys/key_1.wav", "assets/story/keys/key_2.wav", "assets/story/keys/key_3.wav", "assets/story/keys/key_4.wav" };
            const bool space = C.text[k] == ' ';
            const char* file = space ? "assets/story/keys/space.wav" : kKeys[(k * 7u + (k >> 2)) & 3u];
            StoryState::Src q; q.until = S.t + 0.3f; q.music_like = true;
            q.id = eng.audio_->music_start(file, space ? 0.30f : 0.26f, 0.0f);
            if (q.id) S.srcs.push_back(q);
        }
    }
    for (size_t i = 0; i < S.srcs.size();) {
        StoryState::Src& q = S.srcs[i];
        if (q.until >= 0.0f && S.t >= q.until) {
            if (q.music_like) eng.audio_->music_stop(q.id, 0.4f); else eng.world_sound_->source_stop(q.id);
            S.srcs.erase(S.srcs.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (!q.music_like && eng.world_sound_) {
            glm::vec3 p = q.at, v(0.0f);
            if (q.follow >= 0 && size_t(q.follow) < S.live.size()) {
                const StoryState::Live& L = S.live[size_t(q.follow)];
                p = L.pos + glm::vec3(0.0f, 0.6f, 0.0f);
                v = glm::vec3(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)) * L.speed;
            }
            eng.world_sound_->source_update(q.id, p, v, q.vol);
        }
        ++i;
    }
    // ---- the camera
    const float W = float(std::max(eng.render_extent_.width, 1u)), H = float(std::max(eng.render_extent_.height, 1u));
    auto resolve = [this](const st::Place& p) { return story_place(p); };
    S.cam = st::camera_at(S.seq, S.t, resolve, [&](int a) {
        if (a < 0 || size_t(a) >= S.live.size()) return 10.0f;
        const StoryState::Live& L = S.live[size_t(a)];
        // (the lizard: its EYE - 6 cm ahead of its origin; head-on at close range the trunk's distance left the face soft)
        const glm::vec3 p = L.kind == 2 ? L.liz.pos + glm::vec3(std::sin(L.liz.yaw), 0.0f, -std::cos(L.liz.yaw)) * (0.075f * st::liz::kS) + glm::vec3(0.0f, 0.018f, 0.0f)
                           : ((L.kind == 4 || L.kind == 5) && L.standing) ? L.pos + glm::vec3(0.0f, kStandEyes, 0.0f)      // (standing: his eyes over his feet)
                           : (L.kind == 4 || L.kind == 5) ? L.pos + glm::vec3(0.0f, 0.74f, 0.0f)      // (seated: the eyes over the seat)
                           : L.pos + glm::vec3(0.0f, 1.2f, 0.0f);
        return glm::length(p - S.cam.eye);
    });
    if (S.cam.valid) {
        if (S.cam.shot != S.last_shot) { eng.prev_view_proj_valid_ = false; S.last_shot = S.cam.shot; S.cut_frame = eng.frame_number_; }    // (a cut: no history across it)
        // (round 15) a shot's own colour grade (`shot .. grade <temp> <sat> <split>`), else the player's own (saved_rt)
        if (const st::Shot* gs = S.cam.shot >= 0 && size_t(S.cam.shot) < S.seq.shots.size() ? &S.seq.shots[size_t(S.cam.shot)] : nullptr; gs && gs->has_grade) {
            eng.rt_.grade_temperature = gs->grade_temp; eng.rt_.grade_saturation = gs->grade_sat; eng.rt_.grade_split_tone = gs->grade_split;
        } else {
            eng.rt_.grade_temperature = S.saved_rt.grade_temperature; eng.rt_.grade_saturation = S.saved_rt.grade_saturation; eng.rt_.grade_split_tone = S.saved_rt.grade_split_tone;
        }
        glm::vec3 eye = S.cam.eye, fwd = S.cam.target - S.cam.eye;
        fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
        float roll = glm::radians(S.cam.roll);
        if (S.cam.handheld > 0.0f) {
            const film::Drift d = film::drift(S.t, S.cam.handheld);
            fwd = film::forward_of(film::yaw_of(fwd) + d.yaw, film::pitch_of(fwd) + d.pitch);
            eye += d.shift; roll += d.roll;
        }
        S.eye = eye;
        S.view = glm::lookAt(eye, eye + fwd, glm::vec3(0.0f, 1.0f, 0.0f));
        if (roll != 0.0f) S.view = glm::rotate(glm::mat4(1.0f), roll, glm::vec3(0.0f, 0.0f, 1.0f)) * S.view;
        S.fov = st::fov_of_mm(S.cam.mm, W / H);
        S.have_view = true;
        // the player goes with the camera, unseen: the world streams, the ear hears, the LODs choose from here
        eng.player_.position = eye - glm::vec3(0.0f, eng.player_.eye_offset_y() - eng.player_.step_smooth_offset, 0.0f);
        const director::Second had = director::the().second;
        director::the().second.on = false;
        director::the().cinema = true;
        // (round 10, the owner: "the first drone shot ... you see popping in of objects like rocks. Preload?") Within
        // kStreamLead s of a cut to a lens more than kStreamJump m off, the streams load round the next shot's first lens AS WELL (stream_director.h Second)
        // (the cut into the coast drone shot jumped 3.5 km: the road's mesh, the cliff, the posts and the grass came in over
        // 1.5 s of the shot). The player stays at this shot's lens (he was moved to the next one until 2026-12-26, and this shot's rocks went out).
        if (const size_t nx = size_t(S.cam.shot + 1); S.cam.shot >= 0 && nx < S.seq.shots.size() && S.seq.shots[nx].t - S.t < kStreamLead) {
            const st::CamOut n = st::camera_at(S.seq, S.seq.shots[nx].t + 0.001f, resolve);
            if (n.valid && glm::distance(n.eye, eye) > kStreamJump) {
                director::the().second = { true, had.on && glm::distance(had.at, n.eye) < 10.0f ? had.at : n.eye };      // (a lens that goes with a moving man: not another place every frame)
            }
        }
        eng.prev_player_position_ = eng.player_.position;
        eng.player_.velocity = glm::vec3(0.0f);
        eng.player_.yaw = film::yaw_of(fwd); eng.player_.pitch = film::pitch_of(fwd);
    }
    // ---- the bus's dust: sand off the verge whirled up in its wake (look dust <x>)
    if (gpup::on()) {
        const float dust_k = S.seq.look_v("dust", 1.0f);
        for (size_t li = 0; li < S.live.size(); ++li) {
            StoryState::Live& L = S.live[li];
            const float own_k = st::act_value(S.seq.actors[li], "dust", S.t, 1.0f);      // (`act t dust <k>`: none on a clean road)
            if (own_k <= 0.0f) continue;
            if (L.kind != 1 || L.speed < 4.0f || glm::distance(L.pos, S.eye) > 120.0f || sdt <= 0.0f) continue;
            const glm::vec3 f(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)), r(std::cos(L.yaw), 0.0f, std::sin(L.yaw));
            const float rate = 110.0f * dust_k * own_k * glm::smoothstep(4.0f, 20.0f, L.speed);
            if (const uint32_t n = gpup::take_rate(L.dust_acc, rate, sdt)) {
                for (int side = -1; side <= 1; side += 2) {
                    gpup::Burst b; b.kind = gpup::Dust; b.count = std::max(1u, n / 2);
                    b.pos = L.pos - f * 5.2f + r * (1.25f * float(side)) + glm::vec3(0.0f, 0.25f, 0.0f);
                    b.pos_jit = glm::vec3(0.6f, 0.2f, 1.4f);
                    b.vel = f * (L.speed * 0.30f) + r * (1.4f * float(side)) + glm::vec3(0.0f, 1.1f, 0.0f);
                    // (2026-12-11: a thin, pale cloud that thins out. 0.30 dense sandy puffs living 5.5 s piled up into
                    //  an orange blob in the drone's view - the low sun's forward glow on a near-opaque mass. Each puff
                    //  is lighter now and greyer, and lives shorter: the cloud is thick at the wheels only)
                    b.vel_jit = 1.6f; b.size = 0.55f; b.size_jit = 0.45f; b.life = 3.6f; b.life_jit = 0.4f;
                    b.color = glm::vec3(0.60f, 0.56f, 0.50f); b.opacity = 0.13f;
                    b.floor_y = story_ground(b.pos.x, b.pos.z) - 0.05f;
                    gpup::emit(b);
                }
            }
        }
    }
    story_props_place();
    g_sun_disc = std::clamp(S.seq.look_v("sun_disc", 0.0f), 0.0f, 1.0f);
    // (the strike's light: last frame's flash level - the driver runs after this - 30 m over the lens's target, toward the bolt)
    g_strike.on = S.raining && S.cam.valid && eng.env_->lightning > 0.02f && eng.lightning_t_ >= 0.0f;
    if (g_strike.on) {
        glm::vec3 to = eng.lightning_pos_ - S.cam.target; to.y = 0.0f;
        to = glm::length(to) > 1.0f ? glm::normalize(to) : glm::vec3(1.0f, 0.0f, 0.0f);
        g_strike.k = std::min(eng.env_->lightning, 1.4f);
        g_strike.pos = S.cam.target + glm::vec3(0.0f, 30.0f, 0.0f) + to * 18.0f;
    }
    // the fill on the stone and the lizard while the camera is near them (look fill)
    g_fill.on = false; g_key.on = false; g_back.on = false;
    // (a shot may set the fill's and the key's strength for itself: `shot <t> fill <k> key <k>`)
    const st::Shot* sh = S.cam.shot >= 0 && size_t(S.cam.shot) < S.seq.shots.size() ? &S.seq.shots[size_t(S.cam.shot)] : nullptr;
    if (const float fk = sh && sh->fill >= 0.0f ? sh->fill : S.seq.look_v("fill", 0.0f); fk > 0.0f && S.has_stone && glm::distance(S.eye, S.stone_c) < 6.0f) {
        glm::vec3 to_cam = S.eye - S.stone_c; to_cam.y = 0.0f;
        to_cam = glm::length(to_cam) > 1e-3f ? glm::normalize(to_cam) : glm::vec3(0.0f, 0.0f, 1.0f);
        g_fill.on = true; g_fill.k = fk;
        g_fill.aim = S.stone_c + glm::vec3(0.0f, S.stone_top * 0.7f, 0.0f);
        g_fill.pos = g_fill.aim + to_cam * 1.1f + glm::vec3(0.0f, 0.55f, 0.0f);
        // (liz5: a shot may set the key's strength for itself - `shot <t> key <k>`: two low lights from two sides fill each
        //  other's shadows, so the shot that shows the lizard's shadow turns the key down and leaves one light to cast it)
        if (const float kk = sh && sh->key >= 0.0f ? sh->key : S.seq.look_v("key", 0.0f); kk > 0.0f) {      // (the key: from the sun's side, 11 degrees over the stone's top)
            glm::vec3 sun = eng.env_->sun_dir; sun.y = 0.0f;
            sun = glm::length(sun) > 1e-3f ? glm::normalize(sun) : glm::vec3(1.0f, 0.0f, 0.0f);
            g_key.on = true; g_key.k = kk;
            g_key.aim = S.stone_c + glm::vec3(0.0f, S.stone_top * 0.9f, 0.0f);
            g_key.pos = g_key.aim + sun * 1.7f + glm::vec3(0.0f, 0.33f, 0.0f);
        }
        // (not while a bus is passing: the light stands where the bus drives - the bus takes the low light off the stone as it would)
        bool bus_by = false;
        for (const StoryState::Live& L : S.live) bus_by = bus_by || (L.kind == 1 && glm::distance(L.pos, S.stone_c) < 9.0f);
        if (S.cam.shot >= 0 && size_t(S.cam.shot) < S.seq.shots.size() && S.seq.shots[size_t(S.cam.shot)].back > 0.0f && !bus_by) {      // (this shot's back light)
            const st::Shot& H = S.seq.shots[size_t(S.cam.shot)];
            const float a = glm::radians(S.seq.heading + H.back_az), e = glm::radians(H.back_el);
            g_back.on = true; g_back.k = H.back;
            g_back.aim = S.stone_c + glm::vec3(0.0f, S.stone_top * 0.9f, 0.0f);
            g_back.pos = g_back.aim + glm::vec3(std::sin(a) * std::cos(e), std::sin(e), -std::cos(a) * std::cos(e)) * 1.7f;
        }
    }
    // (2026-12-13, part 2) A SHOT'S FILL ON THE STANDING PLAYER: `shot <t> fill <k>` away from the stone lights the man the
    // lens looks at - the same bounce card, from the lens's side and a little above his head, while the lens is within 8 m
    // of him. Only when the shot asks: the scene's `look fill` is the stone's.
    if (!g_fill.on && sh && sh->fill > 0.0f) {
        for (const StoryState::Live& L : S.live) {
            if (L.kind != 4 || !L.standing || glm::distance(S.eye, L.pos) > 8.0f) continue;
            const glm::vec3 head = L.pos + glm::vec3(0.0f, kStandEyes - 0.06f, 0.0f);
            glm::vec3 to_cam = S.eye - head; to_cam.y = 0.0f;
            to_cam = glm::length(to_cam) > 1e-3f ? glm::normalize(to_cam) : glm::vec3(0.0f, 0.0f, 1.0f);
            g_fill.on = true; g_fill.k = sh->fill; g_fill.aim = head;
            g_fill.pos = head + to_cam * 1.5f + glm::vec3(0.0f, 0.35f, 0.0f);
        }
        // (... and with neither the stone nor the man near: what the lens looks at - the flashback's shape on the ground)
        if (!g_fill.on && S.cam.valid && glm::distance(S.eye, S.cam.target) < 8.0f) {
            glm::vec3 to_cam = S.eye - S.cam.target; to_cam.y = 0.0f;
            to_cam = glm::length(to_cam) > 1e-3f ? glm::normalize(to_cam) : glm::vec3(0.0f, 0.0f, 1.0f);
            g_fill.on = true; g_fill.k = sh->fill; g_fill.aim = S.cam.target;
            g_fill.pos = S.cam.target + to_cam * 1.6f + glm::vec3(0.0f, 0.9f, 0.0f);
        }
    }
    if (static const char* lg = std::getenv("VIBE_LOG_STORY"); lg) {      // VIBE_LOG_STORY=1: a story scene logs its camera and actors once a second (=2: also the first bus and the eye every frame)
        if (std::atoi(lg) == 2) {
            static glm::vec3 pe(0.0f), pb(0.0f); static float py = 0.0f;
            for (const StoryState::Live& L : S.live) if (L.kind == 1 && !L.gone) {
                log::infof("[story] f dt %.4f t %.3f bus d %.4f dyaw %.5f eye d %.4f", double(dt), double(S.t), double(glm::distance(L.pos, pb)), double(std::remainder(L.yaw - py, 6.2831853f)), double(glm::distance(S.eye, pe)));
                pb = L.pos; py = L.yaw; pe = S.eye; break;
            }
        }
        static float acc = 0.0f; acc += dt;
        if (acc >= 1.0f) {
            acc = 0.0f;
            log::infof("[story] t %.2f shot %d eye (%.2f, %.2f, %.2f) mm %.0f focus %.2f f/%.1f", double(S.t), S.cam.shot, double(S.eye.x), double(S.eye.y), double(S.eye.z),
                       double(S.cam.mm), double(S.cam.focus), double(S.cam.fstop));
            {      // (where the sun is in the picture: degrees right of and above the lens's axis)
                const glm::vec3 sd = glm::normalize(eng.env_->sun_dir);
                const glm::vec3 vs = glm::vec3(S.view * glm::vec4(sd, 0.0f));
                log::infof("[story]   the sun %.1f deg right, %.1f deg up of the axis (elevation %.1f)", double(glm::degrees(std::atan2(vs.x, -vs.z))), double(glm::degrees(std::atan2(vs.y, -vs.z))), double(eng.rt_.sun_pitch_deg));
            }
            for (size_t i = 0; i < S.live.size(); ++i) {
                const StoryState::Live& L = S.live[i];
                const glm::vec3 p = L.kind == 2 ? L.liz.pos : L.pos;
                log::infof("[story]   %s at (%.2f, %.2f, %.2f) speed %.1f", S.seq.actors[i].name.c_str(), double(p.x), double(p.y), double(p.z), double(L.kind == 2 ? L.liz.speed : L.speed));
            }
        }
    }
    if (S.t >= S.seq.end_t()) { S.hand = true; story_stop(false); }
}

// After apply_environment: the scene's sun, clouds and haze over what the clock and weather made.
void StorySys::story_env() {
    if (!story_active()) return;
    const StoryState& S = *eng.story_;
    const st::Env& E = st::env_now(S.seq, S.t);      // (the scene's own, or the last `env at` whose time has come)
    if (E.sun_elev > -90.0f) {
        eng.rt_.sun_pitch_deg = E.sun_elev;
        eng.rt_.sun_yaw_deg = 180.0f - (S.seq.heading + E.sun_az);       // (rt_.sun_yaw_deg: 0 = +z; the scene's heading: 0 = -z)
        const float p = glm::radians(eng.rt_.sun_pitch_deg), y = glm::radians(eng.rt_.sun_yaw_deg);
        eng.env_->sun_dir = glm::vec3(std::cos(p) * std::sin(y), std::sin(p), std::cos(p) * std::cos(y));
    }
    if (E.clouds >= 0.0f) eng.rt_.cloud_coverage = E.clouds;
    if (E.haze >= 0.0f) eng.env_->haze_k = E.haze;
    if (const float fog = S.seq.look_v("fog", -1.0f); fog >= 0.0f) eng.rt_.fog_density *= fog;
    if (E.dry) { eng.env_->snow = 0.0f; eng.env_->snowfall = 0.0f; eng.env_->rain = 0.0f; eng.env_->wet = 0.0f; }
    // (rain: the ground is wet from its first frame - the surfaces' own step takes minutes of rain to get there)
    if (E.rain > 0.0f) { eng.env_->wet = 1.0f; eng.env_->ws.film = 1.0f; eng.env_->ws.puddle = std::max(eng.env_->ws.puddle, 0.75f * E.rain); eng.env_->ws.dry_air = eng.env_->ws.dry_sun = 0.0f; }
}

// THE SCENE'S LIGHT AND WEATHER AT ITS CLOCK (2026-12-13, part 2: a flashback is a night of rain inside a dry morning).
// When another setting comes into force (story_seq.h env_index) the clock is put at its hour; while its `rain` is on, the
// game's weather is the scene's - a closed deck, that much rain, wind, no strikes of its own - held every frame (the driver
// would wander off to a type of its own choosing); dry again, the weather's state is what the player had. A `lightning`
// line is the driver's own strike (environment.cpp: the sky's flicker, fx.cpp: the bolt), 700 m ahead of the lens and to
// its right. Called from story_tick, before apply_environment of the same frame.
void StorySys::story_weather() {
    StoryState& S = *eng.story_;
    const int ei = st::env_index(S.seq, S.t);
    const st::Env& E = ei < 0 ? S.seq.env : S.seq.envs[size_t(ei)];
    if (ei != S.env_i) {
        S.env_i = ei;
        if (E.hour >= 0.0f) { eng.rt_.day_night_enabled = true; eng.rt_.day_length_minutes = 0.0f; eng.rt_.time_of_day = E.hour; }
        eng.rt_.exposure_comp_ev = E.exposure > -50.0f ? E.exposure : S.seq.look_v("exposure", S.saved_rt.exposure_comp_ev);
        eng.env_->sky_init = false;      // (the sky's eased direction starts at the new hour's, not on its way there)
        const bool rain = E.rain > 0.0f;
        if (!rain && S.raining) { eng.wx_cur_ = eng.wx_site_ = S.saved_wx_cur; eng.wx_tgt_ = S.saved_wx_tgt; eng.env_->ws = S.saved_ws; eng.rt_.weather_enabled = false; }
        S.raining = rain;
        log::infof("[story] %.2f s: the light and weather: hour %.1f%s", double(S.t), double(eng.rt_.time_of_day), rain ? ", rain" : "");
    }
    if (S.raining) {
        Wx w; w.cover = 1.0f; w.overcast = 1.0f; w.rain = E.rain; w.thunder = 0.0f; w.wind = 0.55f; w.fog = 0.12f;
        eng.rt_.weather_enabled = true; eng.rt_.weather_preset = -1; eng.rt_.weather_manual = -1.0f;
        eng.wx_cur_ = eng.wx_site_ = eng.wx_tgt_ = w; eng.weather_init_ = true; eng.weather_timer_ = 1.0e6f; eng.lightning_timer_ = 1.0e6f;
    }
    while (S.next_bolt < S.seq.lightning.size() && S.seq.lightning[S.next_bolt] <= S.t) {
        if (S.t - S.seq.lightning[S.next_bolt] < 0.5f && S.have_view) {      // (a scene started part way does not strike for what is past)
            const glm::vec3 f = glm::vec3(std::sin(eng.player_.yaw), 0.0f, -std::cos(eng.player_.yaw)), r(std::cos(eng.player_.yaw), 0.0f, std::sin(eng.player_.yaw));
            // (round 6: the driver's own flash whole - its peak, two flickers, 0.6 s. That it read as day in round 2 was the
            //  scene's exposure: the flashback is now 3 stops under, and the strike is a cold flash in a dark picture)
            eng.lightning_t_ = 0.0f; eng.lightning_seed_ = S.next_bolt % 2 ? 0.5f : 0.75f;
            eng.lightning_pos_ = S.eye + f * 700.0f + r * (S.next_bolt % 2 ? -260.0f : 220.0f);
            eng.lightning_pos_.y = std::max(eng.sample_terrain_height(eng.lightning_pos_.x, eng.lightning_pos_.z), eng.rt_.water_level);
            log::infof("[story] %.2f s: lightning", double(S.t));
        }
        ++S.next_bolt;
    }
}

// Depth of field: the lens's own blur (a thin lens of the shot's focal length and f-number, sharp at its focus).
// Returns 1 when on; radius: the largest blur (half-size pixels), aperture: the coc's scale (post_fx.cpp g.dof).
float StorySys::story_dof(float& focus, float& aperture, float& radius, float out_height) const {
    if (!story_active() || !eng.story_->have_view || eng.story_->cam.fstop <= 0.0f) return 0.0f;
    const StoryState& S = *eng.story_;
    focus = S.cam.focus;
    // (the circle of a point at infinity, in half-size pixels as a radius; the gather's reach is capped - beyond it
    //  everything far is equally soft, which is how a long lens wide open looks anyway)
    const float inf_r = st::coc_inf_share(S.cam.mm, S.cam.fstop, focus) * out_height * 0.25f;
    const float cap = 16.0f * out_height / 1080.0f;      // (64 spiral taps: dof_gather.comp)
    radius = std::max(1.0f, std::min(inf_r, cap));
    aperture = std::max(1.0f, inf_r / radius);
    return 1.0f;
}
float StorySys::story_blur_reach() const { return story_active() ? eng.story_->seq.look_v("blur_reach", 1.0f) : 1.0f; }

bool StorySys::story_cut_now() const { return story_active() && eng.story_->cut_frame == eng.frame_number_; }

bool StorySys::story_view(glm::vec3& eye, glm::mat4& view, float& fov) const {
    if (!story_active() || !eng.story_->have_view) return false;
    eye = eng.story_->eye; view = eng.story_->view; fov = eng.story_->fov;
    return true;
}

// One more bus among the NPC world's (bus_place draws it with the shuttle's model, its wheels and its engine).
void StorySys::story_bus_views(std::vector<npc::View>& views) const {
    if (!story_active()) return;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 1) continue;
        npc::View v;
        // (a bus that is not in the scene - not started, or past its rails - keeps its place among the buses, hidden: the
        //  next stretch's bus would else take over its slot and with it its last frame's place - a streak across the picture)
        v.hidden = L.gone;
        v.id = 0xFFFE; v.kind = npc::Kind::Car; v.style = uint8_t(npc::kCarBus | (L.doors ? npc::kCarBusDoors : 0));
        v.pos = L.pos; v.yaw = L.yaw; v.speed = L.speed;
        views.push_back(v);
    }
}
// THE SEATED PASSENGERS (kind 5): people of the NPC world's kind, seated (npc::Pose::Sit: the seat's top at pos), as views
// after all of its own (from npc::kMaxViews on, as the ambulances' - medic_world.cpp): the people's renderer poses and
// dresses them as anyone seated (npc_world.cpp). Called after the NPC world's systems added theirs.
void StorySys::story_people_views(std::vector<npc::View>& views) const {
    if (!story_active()) return;
    bool any = false;
    for (const StoryState::Live& L : eng.story_->live) any = any || L.kind == 5 || L.kind == 8;
    if (!any) return;
    npc::View none;
    none.kind = npc::Kind::Person; none.hidden = true; none.car = npc::kNoCar; none.pos = glm::vec3(0.0f, -20000.0f, 0.0f);
    while (views.size() < size_t(npc::kMaxViews)) { none.id = uint16_t(views.size()); views.push_back(none); }
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 5 && L.kind != 8) continue;
        npc::View v;
        v.id = uint16_t(views.size());
        v.kind = npc::Kind::Person; v.pose = npc::Pose::Sit; v.style = std::getenv("VIBE_OLD_PASSENGERS") ? uint8_t(0) : npc::kStyleRider;      // ("passenger": riding - hands on the lap; VIBE_OLD_PASSENGERS=1 as before 2026-12-14)
        v.look = uint8_t(L.look); v.car = npc::kNoCar; v.hidden = L.gone;
        const st::Actor& A = eng.story_->seq.actors[size_t(&L - eng.story_->live.data())];
        if (A.cast >= 0) {
            const uint8_t dress = uint8_t(npc::dress_of(v.look));
            for (uint32_t p = (60000u << 8 | v.look) + 1u, n = 0; p < (64000u << 8); p += 256u)      // (the low byte stays the look: it says staff or guest)
                if (people_look(p, dress).female == (A.cast == 1) && int(n++) == A.cast_n) { v.cast = p; break; }
        }
        v.pos = L.pos; v.aim = L.pos; v.yaw = L.yaw; v.speed = 0.0f;
        if (L.kind == 8) {
            v.hidden = true;      // (nobody: only its place in the row - the riders' faces go by theirs)
            v.pose = npc::Pose::Stand;
            v.style = 0;
            v.look = uint8_t(npc::Dress::Civilian) << 4;
        } else if (L.lying) {
            v.pose = npc::Pose::Sit; v.style = 6; v.still = true;      // (as on a towel - and nothing moves)
        } else if (L.standing) {
            if (L.scared) v.mood = uint8_t(npc::Mood::Flee);
            v.speed = L.speed;
            v.pose = L.speed > .02f ? npc::Pose::Walk : npc::Pose::Stand;
            v.style = 0;
            if (eng.story_->name == "general" && (L.look == 1 || L.look == 6))
                v.escort_time = eng.story_->t;
        }
        views.push_back(v);
    }
}

// THE PLAYER SEATED (kind 4): his own body on a chair's seat (state/player_seat.h), seated from the start - player_body.cpp
// poses it with the seat's clips (seat_body.cpp) where the scene puts it, not where the camera is.
bool StorySys::story_player_seat(PlayerSeat& out) const {
    if (!story_active()) return false;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 4) continue;
        out = PlayerSeat{};
        // (on his feet - `act t stand <place>`: no seat is active, seat_pos is where his feet are: story_player_stands)
        out.active = !L.standing; out.kind = 0; out.seat_pos = L.pos; out.seat_yaw = L.yaw; out.phase = 1.0f;
        out.leaving = L.rising; out.leave_phase = L.rise_u;      // ("scenewalk": `act t stand_up` - seat_body.cpp plays the stand_up clip as a seat is left)
        return true;
    }
    return false;
}
// ... the duffel ("duffel": `act t carry duffel`, `put_down`, `pick_up` - player_body.cpp puts his hand on it, engine/carry_bag.h).
// base: where it stands or is to stand (its bottom), yaw its length's way - where his hand really set it, once it did.
bool StorySys::story_player_carry(int& phase, float& u, glm::vec3& base, float& yaw, int* hand, float* sw) const {
    if (!story_active()) return false;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 4) continue;
        if (L.carry.phase == st::Carry::None) return false;
        phase = L.carry.phase; u = L.carry.u;
        if (hand) *hand = L.carry.hand;
        if (sw) *sw = L.carry.sw;
        const bool real = eng.story_->bag_down_set && L.carry.phase != st::Carry::PuttingDown;
        base = real ? eng.story_->bag_down : L.put_at; yaw = real ? eng.story_->bag_down_yaw : L.put_yaw;
        return true;
    }
    return false;
}
// ... his whole motion now, if a recording has it: a `take`, or - at his full pace with the bag in the left hand - the walk made
// with it, its time by the metres walked, so the feet stay where they stand.
int StorySys::story_player_clip(float& time) const {
    if (!story_active() || !eng.body_animator_) return -1;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 4) continue;
        const auto& rt = *eng.anim_set_.runtime;
        if (!L.take.empty()) { time = L.take_t; return rt.find_clip(L.take); }
        if (L.carry.phase != st::Carry::InHand || L.carry.hand != 0 || L.carry.sw >= 0.0f || !L.standing || L.walked <= 0.0f || L.speed < 1.25f) return -1;
        const anim::ClipId id = rt.find_clip("kimodo_bag_walk");
        if (id < 0) return -1;
        const float dur = rt.clip(id).duration, far_ = std::abs(eng.body_animator_->action_root(id, dur).t.z);
        if (far_ < 1.0f) return -1;
        time = std::fmod(L.walked / far_, 1.0f) * dur;
        return id;
    }
    return -1;
}
// ... pressing a button ("press": `act t press <button>`, st::press_at) - the button's face point and normal (the tower's
// anchor), the press's share u and its seconds; player_body.cpp hands it to the animator (engine/press_motion.h).
bool StorySys::story_player_press(glm::vec3& p, glm::vec3& n, float& u, float& secs) const {
    if (!story_active()) return false;
    for (size_t i = 0; i < eng.story_->live.size(); ++i) {
        if (eng.story_->live[i].kind != 4) continue;
        const st::Press pr = st::press_at(eng.story_->seq.actors[i], eng.story_->t);
        if (!pr.act || !eng.sys<TowerSys>().tower_button_anchor(pr.act->word, p, n)) return false;
        u = pr.u; secs = st::press_time(*pr.act);
        return true;
    }
    return false;
}
// ... a scene whose player body presses buttons: the story lift's doors are the buttons', not his nearness's (places/tower.cpp)
bool StorySys::story_player_presses() const {
    if (!story_active()) return false;
    for (size_t i = 0; i < eng.story_->live.size(); ++i) if (eng.story_->live[i].kind == 4 && st::presses(eng.story_->seq.actors[i])) return true;
    return false;
}
// ... ("press2") seconds until the scene next places him (st::next_place_in; -1 none): a lift ride's length in a scene
float StorySys::story_player_next_place() const {
    if (!story_active()) return -1.0f;
    for (size_t i = 0; i < eng.story_->live.size(); ++i) if (eng.story_->live[i].kind == 4) return st::next_place_in(eng.story_->seq.actors[i], eng.story_->t);
    return -1.0f;
}
bool StorySys::story_player_stands(glm::vec3& vel) const {
    if (!story_active()) return false;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 4) continue;
        vel = L.standing ? L.vel : glm::vec3(0.0f);      // ("sceneturn": how his feet really move - a step aside is not along his facing)
        return L.standing;
    }
    return false;
}
// ... in the outfit the scene gives him (`outfit uniform`: player_outfit_now picks it up while the scene plays)
bool StorySys::story_player_outfit(std::string_view& name) const {
    if (!story_active()) return false;
    for (size_t i = 0; i < eng.story_->live.size(); ++i)
        if (eng.story_->live[i].kind == 4 && !eng.story_->seq.actors[i].outfit.empty()) { name = eng.story_->seq.actors[i].outfit; return true; }
    return false;
}
// ... and his head held turned (`gaze`, `act t gaze ..`: st::gaze_at) - player_body.cpp hands it to the animator's held look
bool StorySys::story_player_look(float& yaw, float& pitch, float& w) const {
    if (!story_active()) return false;
    for (size_t i = 0; i < eng.story_->live.size(); ++i) {
        if (eng.story_->live[i].kind != 4) continue;
        const st::Gaze g = st::gaze_at(eng.story_->seq.actors[i], eng.story_->t);
        yaw = g.yaw; pitch = g.pitch; w = g.w;
        return g.w > 0.0f;
    }
    return false;
}
// ... posed (player_body.cpp): his body as a body seen from outside, with its head (tps.cpp tps_after_pose's way)
void StorySys::story_body_after_pose(float yaw) {
    if (!story_active()) return;
    StoryState& S = *eng.story_;
    MpAvatar& a = S.body_av;
    a.own = true; a.id = 0;
    a.palette = eng.body_palette_; a.palette_prev = eng.body_palette_prev_;
    a.prev_model = S.body_have_prev ? S.body_prev : eng.body_model_;
    a.model = eng.body_model_;
    S.body_prev = eng.body_model_; S.body_have_prev = true;
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), r(std::cos(yaw), 0.0f, std::sin(yaw));
    a.eye = glm::vec3(eng.body_model_[3]) + glm::vec3(0.0f, 1.25f, 0.0f);
    a.view_inv = glm::mat4(glm::vec4(r, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-f, 0.0f), glm::vec4(a.eye, 1.0f));
    a.weapon_offset = eng.body_weapon_offset_; a.fire_offset = eng.body_fire_offset_;
    a.mesh_lod = 0; a.person = 0; a.build = uint8_t(eng.player_build_); a.outfit = uint8_t(eng.sys<BodySys>().player_outfit_now());
    glm::vec3 walk(0.0f);
    a.corpse = false; a.seated = !story_player_stands(walk); a.unarmed = true; a.face_pack = 0.0f;
    a.drawn = eng.body_palette_ >= 0; a.present = true;
    story_bag_place(yaw);
}

// ("duffel") THE BAG: its model once (assets/props/duffel: a part a material, coloured as duffel.txt says, levels of detail as
// every mesh part has them), then each frame its frame - from his posed right hand while held, on the floor once set down.
void StorySys::story_bag_place(float yaw) {
    StoryState& S = *eng.story_;
    int phase = 0, hand = 1; float u = 0.0f, put_yaw = 0.0f, sw = -1.0f; glm::vec3 put(0.0f);
    S.bag_shown = false;
    if (!story_player_carry(phase, u, put, put_yaw, &hand, &sw) || !eng.body_animator_) { S.bag_had = false; return; }
    if (!S.bag_tried) {
        S.bag_tried = true;
        std::map<std::string, glm::vec3> colour;
        if (FILE* f = std::fopen("assets/props/duffel/duffel.txt", "r")) {
            char line[256], nm[64]; float r, g, b;
            while (std::fgets(line, sizeof(line), f)) if (std::sscanf(line, "colour %63s %f %f %f", nm, &r, &g, &b) == 4) colour[nm] = glm::vec3(r, g, b);
            std::fclose(f);
        }
        for (auto& g : game::load_mesh_groups("assets/props/duffel/duffel.mesh")) {
            dress_group(g.mesh, g.name);
            const auto it = colour.find(g.name);
            const glm::vec3 c = it != colour.end() ? it->second : glm::vec3(0.1f);
            g.mesh.tex_albedo = g.mesh.tex_normal = -1; g.mesh.tint = c; g.mesh.fallback = c;
            std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(g.mesh) };
            eng.sys<PackagesSys>().build_mesh_part_blas(one);
            S.bag.push_back(one[0]);
        }
        if (S.bag.empty()) log::warnf("[story] assets/props/duffel/duffel.mesh missing (blender -b --python tools/props/make_duffel.py)");
    }
    if (S.bag.empty()) return;
    namespace cb = carry_bag;
    const bool held = phase == st::Carry::InHand || (phase == st::Carry::PuttingDown && cb::put_down(u).held) || (phase == st::Carry::PickingUp && cb::attached_pick(u));
    glm::mat4 M;
    if (held) {
        // (duffel4: from the hand it is in - the right or the left; switching, from the one hand and then the other)
        auto palm_mid = [&](int k) {
            // (2026-12-25: the hand that is DRAWN - his body's own hand is 8 cm from wrist to knuckle, the animator's 11.5, and the bag hung 3 cm under the fist.
            //  Placed right after his pose was pushed - tps_after_pose -, so the scratch joints are his)
            const auto& H = eng.anim_set_.hand[k]; const int hd = eng.anim_set_.runtime->rig()[k ? anim::Role::RightHand : anim::Role::LeftHand], kn = H.finger[1][0];
            if (H.ok && hd >= 0 && kn >= 0 && size_t(std::max(hd, kn)) < std::min(eng.body_Pb_.size(), eng.body_R_.size()))
                return cb::grip_of_hand(eng.body_Pb_[size_t(hd)], eng.body_R_[size_t(hd)] * H.a0, eng.body_R_[size_t(hd)] * H.n0, glm::distance(eng.body_Pb_[size_t(hd)], eng.body_Pb_[size_t(kn)]));
            return cb::grip_in_hand(*eng.body_animator_, eng.anim_set_, k);
        };
        glm::vec3 pm = palm_mid(hand);
        int sx_hand = hand;
        if (sw >= 0.0f) {
            const cb::SwitchPose sp = cb::switch_pose(cb::side_hold(eng.anim_set_, 1 - hand), cb::side_hold(eng.anim_set_, hand), sw);
            const glm::vec3 a = palm_mid(1 - hand) - (cb::hand_on_handle(glm::vec3(0.0f), true)), b = pm - cb::hand_on_handle(glm::vec3(0.0f), false);
            pm = glm::mix(a, b, sp.to_w);
            if (sp.to_w < 0.5f) sx_hand = 1 - hand;
        }
        const glm::vec3 grip = glm::vec3(eng.body_model_ * glm::vec4(pm, 1.0f));
        float by = yaw;
        if (phase == st::Carry::PuttingDown) by = yaw + std::remainder(put_yaw - yaw, 6.2831853f) * cb::put_down(u).reach;
        if (phase == st::Carry::PickingUp) by = yaw + std::remainder(put_yaw - yaw, 6.2831853f) * cb::pick_up(u).reach;
        // (duffel3) it swings: a pendulum from the handles, stepped on the scene's clock; bending to the floor it settles
        float settle = phase == st::Carry::PuttingDown ? cb::put_down(u).reach : phase == st::Carry::PickingUp ? cb::pick_up(u).reach : 0.0f;
        if (sw >= 0.0f) settle = 0.8f * std::sin(3.14159265f * sw);      // (switching: calmed while it is in front of him)
        const float sdt = S.bag_t >= 0.0f ? std::clamp(S.t - S.bag_t, 0.0f, 0.1f) : 0.0f;
        if (S.bag_t < 0.0f || S.t < S.bag_t) S.bag_swing.reset();      // (first held frame, or the clock went back: at rest)
        S.bag_t = S.t;
        const glm::vec3 r(std::cos(yaw), 0.0f, std::sin(yaw));
        const float sx = cb::side_x(sx_hand);
        const float out_from_middle = sw >= 0.0f ? 1.0f : glm::dot(grip - glm::vec3(eng.body_model_[3]), r) * sx;      // (in front of him while switching: no leg in the way)
        cb::step(S.bag_swing, grip, by, out_from_middle, sdt, settle, sx);
        M = cb::bag_frame_swung(grip, by, S.bag_swing, sx);
        if (phase == st::Carry::PuttingDown) {        // (where it will stand when the hand lets go: under the hand, on the place's floor)
            S.bag_down = glm::vec3(grip.x, put.y, grip.z); S.bag_down_yaw = by; S.bag_down_set = true;
        }
    } else { S.bag_t = -1.0f; }
    if (!held) M = S.bag_down_set ?cb::bag_on_floor(S.bag_down, S.bag_down_yaw) : cb::bag_on_floor(put, put_yaw);
    for (CastleMeshGpu& g : S.bag) {
        g.xf_prev = S.bag_had ? g.xf : M; g.xf = M;
        g.bmin = glm::vec3(M[3]) - glm::vec3(1.0f); g.bmax = glm::vec3(M[3]) + glm::vec3(1.0f);
    }
    S.bag_had = S.bag_shown = true;
}
bool StorySys::story_draw_body(VkCommandBuffer cmd, const glm::mat4& vp) {
    if (!story_active() || !eng.story_->body_av.drawn) return false;
    PlayerSeat ps;
    if (!story_player_seat(ps)) return false;
    eng.mp_->draw = &eng.story_->body_av;
    eng.sys<PropsSys>().draw_viewmodel(cmd, vp, eng.story_->body_av.view_inv);
    eng.mp_->draw = nullptr;
    return true;
}

// The traffic stops behind (and keeps clear of) a bus on rails: it is not one of the NPC world's.
void StorySys::story_obstacles(std::vector<npc::Obstacle>& obs) const {
    if (!story_active()) return;
    for (const StoryState::Live& L : eng.story_->live) {
        if (L.kind != 1 || L.gone) continue;
        npc::Obstacle o;
        o.id = 60000u; o.pos = L.pos; o.yaw = L.yaw; o.vel = glm::vec3(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)) * L.speed;
        o.half_w = 1.3f; o.half_l = 6.2f;
        obs.push_back(o);
    }
}

// ---- the HUD: the letterbox, fades, title cards -------------------------------------------------------------------
void StorySys::story_hud() {
    if (!story_active()) return;
    const StoryState& S = *eng.story_;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float W = disp.x, H = disp.y, s = hud::scale(H);
    const float bar = st::bar_share(st::letterbox_aspect(S.seq, S.t, W / H), W / H) * H;
    if (bar > 0.5f) {
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, bar), IM_COL32(0, 0, 0, 255));
        dl->AddRectFilled(ImVec2(0.0f, H - bar), ImVec2(W, H), IM_COL32(0, 0, 0, 255));
    }
    // title cards: small and calm, bottom left inside the picture, above the lower bar
    for (const st::Card& C : S.seq.cards) {
        const float a = st::card_alpha(C, S.t);
        if (a <= 0.003f) continue;
        ImFont* f = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
        const float px = 25.0f * s;
        const ImVec2 sz = f->CalcTextSizeA(px, 1e9f, 0.0f, C.text.c_str());
        const ImVec2 p(W * 0.055f, H - bar - sz.y - H * 0.045f);
        // (a typed card: the letters typed so far, then the cursor - a bar solid while keys come, blinking once they stop;
        //  the whole line's place is kept, so it does not move as it grows)
        const size_t n = st::typed_count(C, S.t);
        const char* end = C.text.c_str() + n;
        // (a soft shadow, no box)
        dl->AddText(f, px, ImVec2(p.x + 1.5f * s, p.y + 1.5f * s), IM_COL32(0, 0, 0, int(120.0f * a)), C.text.c_str(), end);
        dl->AddText(f, px, p, IM_COL32(236, 232, 224, int(235.0f * a)), C.text.c_str(), end);
        if (C.cps > 0.0f) {
            const std::vector<float> T = st::typed_times(C);
            const float last = n > 0 ? C.t0 + T[n - 1] : C.t0;
            const bool typing = n < T.size() && S.t - last < 0.45f;
            const bool on = typing || std::fmod(S.t - last, 1.06f) < 0.53f;
            if (on) {
                const float x = p.x + f->CalcTextSizeA(px, 1e9f, 0.0f, C.text.c_str(), end).x + 2.0f * s;
                dl->AddRectFilled(ImVec2(x + 1.5f * s, p.y + 0.12f * sz.y + 1.5f * s), ImVec2(x + 1.5f * s + 2.0f * s, p.y + 0.95f * sz.y + 1.5f * s), IM_COL32(0, 0, 0, int(120.0f * a)));
                dl->AddRectFilled(ImVec2(x, p.y + 0.12f * sz.y), ImVec2(x + 2.0f * s, p.y + 0.95f * sz.y), IM_COL32(236, 232, 224, int(235.0f * a)));
            }
        }
    }
    // fades (black at the start while the place streams in)
    glm::vec3 col(0.0f);
    float k = st::fade_level(S.seq, S.t, col);
    if (S.preroll > 0.0f) { k = 1.0f; col = glm::vec3(0.0f); }
    if (k > 0.002f)
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(int(col.r * 255.0f), int(col.g * 255.0f), int(col.b * 255.0f), int(std::min(k, 1.0f) * 255.0f)));
}

// ---- the props: the lizard (ten parts) and its stone (tools/story/make_lizard.py) ------------------------------------
void StorySys::story_props_setup() {
    StoryState& S = *eng.story_;
    if (!S.props_tried) {
        S.props_tried = true;
        auto load = [&](const std::string& file, std::vector<CastleMeshGpu>& out) {
            for (auto& g : game::load_mesh_groups(file.c_str())) {
                dress_group(g.mesh, g.name);
                std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(g.mesh) };
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                out.push_back(one[0]);
            }
            if (out.empty()) log::warnf("[story] %s missing (blender -b --python tools/story/make_lizard.py)", file.c_str());
        };
        for (int k = 0; k < st::liz::kParts; ++k) load(std::string("assets/story/lizard/") + st::liz::part_file(k) + ".mesh", S.liz_proto[k]);
        // (2026-12-11, liz2: THE LIZARD IS DRAWN WHOLE, never a coarser level. Its skin's texture has a seam down the belly's
        //  middle - the atlas's round runs 0 .. 0.5 there, two vertices at one place - and the levels' simplifier joins what
        //  lies at one place (mesh_lod.cpp: permissive, and its welded fallback): the triangles across the seam then run
        //  the whole round of the atlas, the back's dark pattern in a ragged line down the chin and belly - the "crack" of
        //  the peek shot, where the long lens had picked a level. 165 k triangles of a prop seen in close-up only.)
        for (int k = 0; k < st::liz::kParts; ++k) for (CastleMeshGpu& g : S.liz_proto[k]) g.lod_levels = 0;
        load("assets/story/lizard/stone.mesh", S.stone_proto);
        // the ground round the stone: one model per zone of pebbles.mesh (`p3`, `g1`, `t0` - a tuft is two groups)
        for (auto& g : game::load_mesh_groups("assets/story/lizard/pebbles.mesh")) {
            const std::string zone = g.name.substr(0, g.name.find('.'));
            dress_group(g.mesh, g.name);
            std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(g.mesh) };
            eng.sys<PackagesSys>().build_mesh_part_blas(one);
            size_t z = 0;
            while (z < S.dress_names.size() && S.dress_names[z] != zone) ++z;
            if (z == S.dress_names.size()) { S.dress_names.push_back(zone); S.dress_proto.emplace_back(); }
            S.dress_proto[z].push_back(one[0]);
        }
        // (2026-12-13, part 2: the flashback's car park) A PARKED CAR: the game's saloon as the places' parked cars are made
        // (residential.cpp: body and wheels in the car's own frame, front -z, its origin on the ground), in a dark blue paint.
        {
            std::vector<std::pair<std::string, game::LevelMesh>> parts;
            resi_read_car_parts(0, parts);
            for (auto& pr : parts) {
                if (pr.first == "s_paint") pr.second.tint = pr.second.fallback = glm::vec3(0.035f, 0.050f, 0.085f);
                std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(pr.second) };
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                S.car_proto.push_back(one[0]);
            }
            if (S.car_proto.empty()) log::warnf("[story] the saloon's model is missing (assets/saloon)");
        }
        // ... and WHAT IS LEFT OF HER: Lieutenant Laura's identity tags on their chain, on the wet ground beside her car
        // (2026-12-23, the owner: no covered shape - tools/story/make_tag.py)
        load("assets/story/tag/tag.mesh", S.tag_proto);
        for (CastleMeshGpu& g : S.tag_proto) g.lod_levels = 0;
        // the skin's and the stone's pictures (scene binding 79: story/story_atlas.h)
        story_atlas::load(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, eng.scene_desc_set_);
        // (its top as a height grid of its own triangles: what the lizard stands on - story_lizard_surface)
        {
            std::vector<glm::vec3> tri;
            for (auto& g : game::load_mesh_groups("assets/story/lizard/stone.mesh"))
                for (size_t k = 0; k + 2 < g.mesh.idx.size(); k += 3)
                    for (size_t c = 0; c < 3; ++c) tri.push_back(g.mesh.verts[g.mesh.idx[k + c]].p);
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& p : tri) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
            if (!tri.empty()) {
                const float cs = StoryState::kStoneCell;
                S.stone_g0 = glm::vec2(lo.x, lo.z);
                S.stone_nx = int((hi.x - lo.x) / cs) + 2; S.stone_nz = int((hi.z - lo.z) / cs) + 2;
                S.stone_h.assign(size_t(S.stone_nx) * size_t(S.stone_nz), -1e9f);
                for (size_t k = 0; k + 2 < tri.size(); k += 3) {
                    const glm::vec3 a = tri[k], b = tri[k + 1], c = tri[k + 2];
                    const float den = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
                    if (std::abs(den) < 1e-12f) continue;
                    const int x0 = std::max(0, int((std::min({ a.x, b.x, c.x }) - lo.x) / cs) - 1), x1 = std::min(S.stone_nx - 1, int((std::max({ a.x, b.x, c.x }) - lo.x) / cs) + 1);
                    const int z0 = std::max(0, int((std::min({ a.z, b.z, c.z }) - lo.z) / cs) - 1), z1 = std::min(S.stone_nz - 1, int((std::max({ a.z, b.z, c.z }) - lo.z) / cs) + 1);
                    for (int iz = z0; iz <= z1; ++iz)
                        for (int ix = x0; ix <= x1; ++ix) {
                            const float px = lo.x + (float(ix) + 0.5f) * cs, pz = lo.z + (float(iz) + 0.5f) * cs;
                            const float w0 = ((b.z - c.z) * (px - c.x) + (c.x - b.x) * (pz - c.z)) / den;
                            const float w1 = ((c.z - a.z) * (px - c.x) + (a.x - c.x) * (pz - c.z)) / den;
                            const float w2 = 1.0f - w0 - w1;
                            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
                            float& h = S.stone_h[size_t(iz) * size_t(S.stone_nx) + size_t(ix)];
                            h = std::max(h, w0 * a.y + w1 * b.y + w2 * c.y);
                        }
                }
            }
        }
    }
    for (size_t i = 0; i < S.live.size(); ++i) {
        const StoryState::Live& L = S.live[i];
        if (L.kind != 2 && L.kind != 3 && L.kind != 7 && L.kind != 8 && L.kind != 9) continue;
        StoryState::PropInst P; P.actor = int(i);
        if (L.kind == 2) for (int k = 0; k < st::liz::kParts; ++k) P.parts[k] = S.liz_proto[k];
        else if (L.kind == 9) {
            if (S.jeep_proto.empty()) {
                std::vector<std::pair<std::string, game::LevelMesh>> parts;
                story_read_jeep(parts);
                for (auto& [mat, mesh] : parts) {
                    if (mat == "s_paint") mesh.tint = mesh.fallback = glm::vec3(.085f,.105f,.068f);
                    std::vector<CastleMeshGpu> one{eng.sys<PackagesSys>().make_mesh_part(mesh)};
                    eng.sys<PackagesSys>().build_mesh_part_blas(one);
                    S.jeep_proto.push_back(one.front());
                }
            }
            P.rigid = S.jeep_proto;
        }
        else if (L.kind == 7 || L.kind == 8) {
            // (a car, the tags: where the file puts it - its place's own height, on a place's slab - turned by its yaw)
            P.rigid = L.kind == 7 ? S.car_proto : S.tag_proto;
            const glm::vec3 f(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)), r(std::cos(L.yaw), 0.0f, std::sin(L.yaw));
            const glm::mat4 M(glm::vec4(r, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-f, 0.0f), glm::vec4(L.pos, 1.0f));
            for (CastleMeshGpu& g : P.rigid) { g.xf = g.xf_prev = M; g.bmin = L.pos - glm::vec3(3.0f); g.bmax = L.pos + glm::vec3(3.0f); }
        }
        else {
            P.stone = S.stone_proto;
            // (where the lizard can stand on it: its middle, its top over the ground, its half sizes)
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const auto& g : S.stone_proto) { lo = glm::min(lo, g.bmin); hi = glm::max(hi, g.bmax); }
            S.has_stone = !S.stone_proto.empty();
            S.stone_c = glm::vec3(L.pos.x, story_ground(L.pos.x, L.pos.z), L.pos.z);
            S.stone_top = S.has_stone ? hi.y : 0.0f;
            S.stone_r = S.has_stone ? glm::vec2(std::max(hi.x, -lo.x), std::max(hi.z, -lo.z)) * 0.92f : glm::vec2(0.1f);
            S.stone_yaw = L.yaw;
            // (liz5: NO GRASS OF THE GROUND'S OWN round the stone - the turf's clumps stood through the close ground as flat
            //  grey and striped patches of a few centimetres; engine/ground_cover.h, given back in story_stop)
            if (S.has_stone) cover::home().set("story_stone", { cover::Strip{ glm::vec2(S.stone_c.x, S.stone_c.z), glm::vec2(S.stone_c.x + 0.01f, S.stone_c.z), StoryState::kGroundR + 0.1f } });
        }
        S.props.push_back(std::move(P));
    }
    // THE GROUND ROUND THE STONE (2026-12-11, agent "lizard"; the owner: "in that shot the ground must be super high detail").
    // The long lens sees the ground at the stone's distance as sharp as the lizard, and the ground as drawn is a texture
    // on a heightfield there. So the stone brings a little set of its own: pebbles (1 - 6 cm), patches of gravel along the
    // road's verge, tufts of green and dry grass - make_lizard.py pebbles.mesh, the scan's surface (-39) - laid round it
    // on the ground as drawn, each tilted to the ground under it. Kept off the asphalt (highway::nearest: d < 5.5), out of
    // the cameras' lines to the stone (every shot whose camera stands within 6 m of it) and out of the lizard's way (its
    // acts run through once here: no pebble where it walks or runs). Same seed: the same set every time.
    [&] {
        S.dressing.clear();
        if (!S.has_stone || S.dress_proto.empty()) return;
        const glm::vec3 c = S.stone_c;
        // (2026-12-11, liz3) THE CLOSE GROUND. The opening looks at a hand's width of ground at the stone's foot from a metre,
        // a third of a millimetre a pixel: the ground as drawn is a texture of centimetres there (blotches), lit by the
        // ground's own rule. So within 90 cm of the stone a fine mesh of earth lies over it: 5 mm cells, a few millimetres
        // of its own relief (three scales of noise - the low light draws it), the scan's surface at 0.12 mm a texel
        // (l_soil, -39), lit and shadowed as the stone and the pebbles are. Its rim sinks under the ground as drawn.
        {
            const float cs = StoryState::kGroundCell, R = StoryState::kGroundR;
            const int n = 2 * int(R / cs) + 1;
            S.ground_n = n; S.ground_g0 = glm::vec2(c.x, c.z) - cs * float(n / 2);
            const float cc = 0.025f; const int nc = int(2.0f * R / cc) + 3;          // (the ground as drawn, sampled every 2.5 cm)
            std::vector<float> G(size_t(nc) * size_t(nc));
            for (int j = 0; j < nc; ++j) for (int i = 0; i < nc; ++i) G[size_t(j) * size_t(nc) + size_t(i)] = story_ground(S.ground_g0.x + float(i) * cc, S.ground_g0.y + float(j) * cc);
            auto hash = [](int a, int b) { uint32_t h = uint32_t(a) * 0x9E3779B1u ^ uint32_t(b) * 0x85EBCA77u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; return float(h & 0xFFFFu) / 65535.0f; };
            auto noise = [&](float x, float z) {
                const float fx0 = std::floor(x), fz0 = std::floor(z);
                const int i = int(fx0), j = int(fz0);
                float u = x - fx0, v = z - fz0; u = u * u * (3.0f - 2.0f * u); v = v * v * (3.0f - 2.0f * v);
                return (hash(i, j) * (1.0f - u) + hash(i + 1, j) * u) * (1.0f - v) + (hash(i, j + 1) * (1.0f - u) + hash(i + 1, j + 1) * u) * v - 0.5f;
            };
            S.ground_h.assign(size_t(n) * size_t(n), 0.0f);
            for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
                const float lx = float(i - n / 2) * cs, lz = float(j - n / 2) * cs;
                const float u = float(i) * cs / cc, v = float(j) * cs / cc;
                const int iu = int(u), iv = int(v); const float fu = u - float(iu), fv = v - float(iv);
                auto g = [&](int a, int b) { return G[size_t(b) * size_t(nc) + size_t(a)]; };
                const float base = (g(iu, iv) * (1.0f - fu) + g(iu + 1, iv) * fu) * (1.0f - fv) + (g(iu, iv + 1) * (1.0f - fu) + g(iu + 1, iv + 1) * fu) * fv;
                const float bump = 0.0050f * noise(lx / 0.060f + 7.3f, lz / 0.060f + 1.9f) + 0.0032f * noise(lx / 0.023f + 3.1f, lz / 0.023f + 8.7f) + 0.0018f * noise(lx / 0.011f, lz / 0.011f);
                const float rr = std::sqrt(lx * lx + lz * lz);
                float rim = std::clamp((rr - (R - 0.12f)) / 0.12f, 0.0f, 1.0f); rim = rim * rim * (3.0f - 2.0f * rim);
                float far_k = std::clamp((rr - 0.35f) / 0.25f, 0.0f, 1.0f); far_k = far_k * far_k * (3.0f - 2.0f * far_k);      // (higher away from the stone: there the ground as drawn came through at 3 cm too)
                S.ground_h[size_t(j) * size_t(n) + size_t(i)] = base + (0.040f + 0.020f * far_k + bump) * (1.0f - rim) - 0.03f * rim;      // (4 cm over the ground as worked out here: the ground as DRAWN stands up to a centimetre and more over that in places - at 8 mm grey islands of it came through)
            }
            if (S.ground_proto.empty()) {
                game::LevelMesh m;
                std::vector<int> id(size_t(n) * size_t(n), -1);
                auto H = [&](int a, int b) { return S.ground_h[size_t(std::clamp(b, 0, n - 1)) * size_t(n) + size_t(std::clamp(a, 0, n - 1))]; };
                for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
                    const float lx = float(i - n / 2) * cs, lz = float(j - n / 2) * cs;
                    if (lx * lx + lz * lz > R * R) continue;
                    game::LevelVertex v;
                    v.p = glm::vec3(lx, H(i, j) - c.y, lz);
                    v.n = glm::normalize(glm::vec3(H(i - 1, j) - H(i + 1, j), 2.0f * cs, H(i, j - 1) - H(i, j + 1)));
                    v.u = lx; v.v = lz;
                    id[size_t(j) * size_t(n) + size_t(i)] = int(m.verts.size());
                    m.verts.push_back(v);
                }
                for (int j = 0; j + 1 < n; ++j) for (int i = 0; i + 1 < n; ++i) {
                    const int a = id[size_t(j) * size_t(n) + size_t(i)], b = id[size_t(j) * size_t(n) + size_t(i + 1)];
                    const int d = id[size_t(j + 1) * size_t(n) + size_t(i)], e = id[size_t(j + 1) * size_t(n) + size_t(i + 1)];
                    if (a < 0 || b < 0 || d < 0 || e < 0) continue;
                    // (front faces: cross(b - a, c - a) up - x to the right, z toward the viewer)
                    m.idx.insert(m.idx.end(), { uint32_t(a), uint32_t(d), uint32_t(b), uint32_t(b), uint32_t(d), uint32_t(e) });
                }
                dress_group(m, "gp.l_soil");
                std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                one[0].lod_levels = 0;
                S.ground_proto.push_back(one[0]);
            }
            for (CastleMeshGpu g : S.ground_proto) {
                g.xf = g.xf_prev = glm::translate(glm::mat4(1.0f), c);
                g.bmin = c - glm::vec3(R + 0.05f); g.bmax = c + glm::vec3(R + 0.05f);
                S.dressing.push_back(g);
            }
        }
        // the cameras' lines of sight to the stone
        std::vector<std::pair<glm::vec2, glm::vec2>> sight;
        std::vector<glm::vec2> cams;                 // (the close cameras' places, each once)
        for (const auto& sh : S.seq.shots)
            for (const auto& k : sh.keys) {
                // (a camera in the scene's frame or in the stone's own - `pos @stone r u f`; one that rides something is not here)
                if (k.pos.actor >= 0 && (size_t(k.pos.actor) >= S.live.size() || S.live[size_t(k.pos.actor)].kind != 3)) continue;
                const glm::vec3 e = story_place(k.pos);
                const glm::vec2 e2(e.x, e.z);
                if (glm::length(e2 - glm::vec2(c.x, c.z)) >= 6.0f) continue;
                bool had = false;
                for (const glm::vec2& q : cams) had = had || glm::length(q - e2) < 0.05f;
                if (had) continue;
                cams.push_back(e2);
                sight.push_back({ e2, glm::vec2(c.x, c.z) });
            }
        // (2026-12-11, liz2) THE SUN'S WAY TO THE STONE is kept clear as the cameras' lines are: a tuft of 15 cm at a sun of
        // 4 degrees lays two metres of shadow - over the stone and the lizard the shot is lit for. Three lines, the stone's width.
        if (S.seq.env.sun_elev > -90.0f && S.seq.env.sun_elev < 20.0f) {
            const float sy = glm::radians(S.seq.heading + S.seq.env.sun_az);
            const glm::vec2 sd(std::sin(sy), -std::cos(sy)), sx(-sd.y, sd.x);
            for (int k = -1; k <= 1; ++k) sight.push_back({ glm::vec2(c.x, c.z) + sd * 2.2f + sx * (0.2f * float(k)), glm::vec2(c.x, c.z) + sx * (0.2f * float(k)) });
        }
        // the lizard's way (its acts, run through)
        std::vector<glm::vec2> way;
        for (const auto& L : S.live) {
            if (L.kind != 2) continue;
            st::Lizard z = L.liz;
            auto surface = [&](float x, float zz) { return story_lizard_surface(x, zz); };
            for (float t = 0.0f; t < S.seq.length; t += 1.0f / 30.0f) { st::lizard_step(z, L.acts, 1.0f / 30.0f, surface); way.push_back(glm::vec2(z.pos.x, z.pos.z)); }
        }
        auto seg_d = [](glm::vec2 p, glm::vec2 a, glm::vec2 b) {
            const glm::vec2 ab = b - a; const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
            return glm::length(p - (a + ab * t));
        };
        std::vector<int> peb, grav, tuft;
        for (int i = 0; i < int(S.dress_names.size()); ++i) {
            const char k = S.dress_names[size_t(i)][0];
            (k == 'p' ? peb : k == 'g' ? grav : tuft).push_back(i);
        }
        uint32_t rng = 0x5EEDu;
        auto rnd = [&rng] { rng = rng * 1664525u + 1013904223u; return float(rng >> 8) / 16777216.0f; };
        const float sy = std::sin(S.stone_yaw), cy = std::cos(S.stone_yaw);
        auto in_stone = [&](glm::vec2 p, float m) {            // (inside the stone's footprint, m its margin)
            const glm::vec2 d(p.x - c.x, p.y - c.z);
            const glm::vec2 l(d.x * cy + d.y * sy, -d.x * sy + d.y * cy);
            const glm::vec2 r = S.stone_r / 0.92f + m;
            return (l.x * l.x) / (r.x * r.x) + (l.y * l.y) / (r.y * r.y) < 1.0f;
        };
        auto put = [&](int proto, glm::vec2 p, float clear, bool on_asphalt_ok, bool tall) {
            float d = 1e9f, h = 0.0f, s = 0.0f;
            if (highway::nearest(p.x, p.y, 20.0f, d, h, s) && d < (on_asphalt_ok ? 5.2f : 5.55f)) return false;
            if (tall) for (const auto& L : sight) if (seg_d(p, L.first, L.second) < clear + 0.10f && glm::length(p - L.second) > 0.20f) return false;      // (gravel and small pebbles stay under the line)
            for (const glm::vec2& w : way) if (glm::length(p - w) < clear + 0.05f) return false;
            // on the ground as drawn, tilted to it
            const float e = 0.04f;
            auto gh = [&](float x, float z) { return story_patch_h(S, x, z, story_ground(x, z)); };      // (the close ground's own height where it lies)
            const float y0 = gh(p.x, p.y);
            const glm::vec3 n = glm::normalize(glm::vec3(story_ground(p.x - e, p.y) - story_ground(p.x + e, p.y), 2.0f * e, story_ground(p.x, p.y - e) - story_ground(p.x, p.y + e)));
            const float yaw = rnd() * 6.2831853f;
            const glm::vec3 f0(std::sin(yaw), 0.0f, -std::cos(yaw));
            const glm::vec3 r = glm::normalize(glm::cross(f0, n)), f = glm::cross(n, r);
            const glm::mat4 M(glm::vec4(r, 0.0f), glm::vec4(n, 0.0f), glm::vec4(-f, 0.0f), glm::vec4(p.x, y0 - 0.003f, p.y, 1.0f));
            for (CastleMeshGpu g : S.dress_proto[size_t(proto)]) {
                g.xf = g.xf_prev = M;
                g.bmin = glm::vec3(p.x, y0, p.y) - glm::vec3(0.4f); g.bmax = glm::vec3(p.x, y0, p.y) + glm::vec3(0.4f);
                S.dressing.push_back(g);
            }
            return true;
        };
        // gravel along the verge first (it lies under the rest), then pebbles, then the tufts
        for (int i = 0, n = 0; i < 60 && n < 10 && !grav.empty(); ++i) {
            const float a = rnd() * 6.2831853f, rr = 0.35f + 1.5f * rnd();
            const glm::vec2 p(c.x + std::cos(a) * rr, c.z + std::sin(a) * rr);
            float d = 1e9f, h, s;
            if (!highway::nearest(p.x, p.y, 20.0f, d, h, s) || d > 7.5f) continue;
            if (in_stone(p, 0.05f)) continue;
            if (put(grav[size_t(n) % grav.size()], p, 0.0f, true, false)) ++n;
        }
        for (int i = 0, n = 0; i < 400 && n < 46 && !peb.empty(); ++i) {
            const float a = rnd() * 6.2831853f, rr = 0.26f + 1.6f * std::sqrt(rnd());
            const glm::vec2 p(c.x + std::cos(a) * rr, c.z + std::sin(a) * rr);
            if (in_stone(p, 0.02f)) continue;
            // (more small ones than big: the kit's order is by size)
            const int k = std::min(int(peb.size()) - 1, int(rnd() * rnd() * float(peb.size())));
            if (put(peb[size_t(k)], p, 0.03f + 0.004f * float(k), false, k >= 8)) ++n;
        }
        for (int i = 0, n = 0; i < 300 && n < 34 && !tuft.empty(); ++i) {
            const float a = rnd() * 6.2831853f, rr = 0.30f + 1.7f * std::sqrt(rnd());
            const glm::vec2 p(c.x + std::cos(a) * rr, c.z + std::sin(a) * rr);
            if (in_stone(p, 0.03f)) continue;
            if (put(tuft[size_t(n) % tuft.size()], p, 0.10f, false, true)) ++n;
        }
        // (2026-12-11, liz2) THE CLOSE CAMERAS' FOREGROUND: the scatter above is thin (four pebbles a square metre) and a long
        // lens sees a hand's width of ground - by chance, bare ground as drawn. So at the stone's foot on each close camera's
        // side: a patch of gravel and a dozen small pebbles, within the 60 cm the lens sees there (small ones only: nothing
        // stands in the line to the stone).
        for (size_t ci = 0; ci < cams.size(); ++ci) {
            const glm::vec2 c2(c.x, c.z);
            glm::vec2 u = cams[ci] - c2;
            const float far_m = glm::length(u);
            if (far_m < 0.5f) continue;
            u /= far_m;
            const glm::vec2 s(-u.y, u.x);
            float foot = 0.10f;
            while (foot < 0.6f && in_stone(c2 + u * foot, 0.0f)) foot += 0.02f;
            // (liz3: four patches of grit, overlapping, from the stone's foot outward - the earth between the pebbles is strewn)
            for (int k = 0; k < 4 && !grav.empty(); ++k)
                put(grav[(ci + size_t(k)) % grav.size()], c2 + u * (foot + (k == 3 ? 0.02f : 0.14f)) + s * (k == 3 ? 0.05f : 0.17f * float(k - 1)), 0.0f, true, false);
            for (int i = 0, n = 0; i < 80 && n < 22 && !peb.empty(); ++i) {
                const glm::vec2 p = c2 + u * (foot + 0.02f + 0.36f * rnd()) + s * ((rnd() - 0.5f) * 0.60f);
                if (in_stone(p, 0.02f)) continue;
                const int k = std::min(int(peb.size()) - 1, int(rnd() * 7.0f));
                if (put(peb[size_t(k)], p, 0.0f, false, false)) ++n;
            }
        }
        log::infof("[story] the ground round the stone: %zu parts", S.dressing.size());
    }();
}

void StorySys::story_props_place() {
    StoryState& S = *eng.story_;
    for (auto& P : S.props) {
        const StoryState::Live& L = S.live[size_t(P.actor)];
        const bool was = P.drawn;
        if (L.kind == 9) {
            P.drawn = !L.gone;
            const float c = std::cos(L.yaw), s = std::sin(L.yaw);
            const glm::mat4 m({c,0, s,0}, {0,1,0,0}, {-s,0,c,0}, glm::vec4(L.pos,1));
            for (auto& g : P.rigid) {
                g.xf_prev = was ? g.xf : m;
                g.xf = m;
                g.bmin = L.pos - glm::vec3(3);
                g.bmax = L.pos + glm::vec3(3);
            }
            continue;
        }
        if (L.kind == 7 || L.kind == 8) { P.drawn = !L.gone; continue; }      // (placed once: story_props_setup; `act .. show`)
        if (L.kind == 2) {
            const st::LizardPose pose = st::lizard_pose(L.liz, [this](float x, float z) { return story_lizard_surface(x, z); });
            P.lids = pose.lid > 0.03f;
            for (int k = 0; k < st::liz::kParts; ++k)
                for (CastleMeshGpu& g : P.parts[k]) {
                    g.xf_prev = was ? g.xf : pose.part[k]; g.xf = pose.part[k];
                    g.bmin = L.liz.pos - glm::vec3(0.4f); g.bmax = L.liz.pos + glm::vec3(0.4f);
                }
            P.tongue = pose.tongue > 0.04f;
            story_lizard_skin(P.parts, pose);
        } else {
            const glm::vec3 f(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)), r(std::cos(L.yaw), 0.0f, std::sin(L.yaw));
            const glm::mat4 M(glm::vec4(r, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-f, 0.0f), glm::vec4(S.stone_c, 1.0f));
            for (CastleMeshGpu& g : P.stone) { g.xf = g.xf_prev = M; g.bmin = S.stone_c - glm::vec3(0.5f); g.bmax = S.stone_c + glm::vec3(0.5f); }
        }
        P.drawn = true;
    }
}

void StorySys::story_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!story_active()) return;
    for (const auto& P : eng.story_->props) {
        if (!P.drawn) continue;
        for (int k = 0; k < st::liz::kParts; ++k) {
            if (k == st::liz::kTongue && !P.tongue) continue;
            if (k >= st::liz::kLidL && !P.lids) continue;
            for (const CastleMeshGpu& g : P.parts[k]) out.push_back(&g);
        }
        for (const CastleMeshGpu& g : P.stone) out.push_back(&g);
        for (const CastleMeshGpu& g : P.rigid) out.push_back(&g);
    }
    // (the ground round the stone: with the stone)
    bool stone_drawn = false;
    for (const auto& P : eng.story_->props) stone_drawn = stone_drawn || (P.drawn && !P.stone.empty());
    if (stone_drawn) for (const CastleMeshGpu& g : eng.story_->dressing) out.push_back(&g);
    if (eng.story_->bag_shown) for (const CastleMeshGpu& g : eng.story_->bag) out.push_back(&g);      // ("duffel": the bag he carries or set down)
}

}  // namespace vibe
// (lights.cpp declares it at file scope)
void story_lights_add() { vibe::story_lights_add_(); }
float story_sun_disc() { return vibe::story_sun_disc_k(); }
float story_duck() { return vibe::story_duck_k(); }              // (pilot.cpp declares it at file scope)      // (lens_fx.cpp declares it at file scope)
