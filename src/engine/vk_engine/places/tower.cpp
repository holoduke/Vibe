// THE TOWER'S INSIDE - its behaviour (2026-12-13; engine/tower.h has the rules, docs/ARCHITECTURE.md "The tower's
// inside" the whole): the two-car lifts and the apartment as home. The place itself is the package levels/city/places/tower.
//
//   tower_tick        every frame. THE LIFT: which car this machine's player stands in, how far that car's doors stand
//                     open (the door system's leaves near its front), and tower::step - which says when he is carried
//                     to the shaft's other car (his place moves by the cars' difference: the same spot, 132 m up or
//                     down) and when the key is pressed at the doors he arrived behind. Each machine carries its own
//                     player: two in one car both go, nothing new is told over the wire.
//                     THE DOORS OF ONE STOP MOVE TOGETHER (the authority only): a stop has four leaves - a landing pair
//                     and the car's pair - and the door system moves each leaf by itself (the key at one leaf, a leaf
//                     that shuts itself). When one leaf's wish changes, the stop's other leaves are given the same.
//   tower_lift_press  the key at a stop's doors, for a scene: `tower_lift_press(tower::kStoryShaft, 0)` opens the lobby's.
//   tower_cue         a scene's cue BY NAME - `lobby_lift` / `lift_car`, `floor_lift` / `floor_car`, `apartment_door`: open or shut.
//                     (A scene's standing actor is a cue by himself: see tower_tick.)
//   tower_lift_at     the stop the player's car is at (-1: he is in none), and whether he is being carried.
//   tower_home        the player to the apartment (anchor apartment_spawn). Used by reset_player when the setting
//                     `home_tower` is on, and by the hook.
// A SCENE'S RIDE: walk to `lobby_lift`; tower_lift_press(kStoryShaft, 0); walk to `lift_car`; wait until
// tower_lift_at() says stop 1 and not riding (the doors shut after 5 s, the ride takes 6 s, the doors open); walk to
// `floor_lift`, `corridor_1..3`, `apartment_door` (the door: the door system's, the key or NPC-opens), `apartment_inside`.
// Hooks: VIBE_HOME=tower (the player starts in the apartment), VIBE_LOG_TOWER=1 (every step of a ride),
//        VIBE_TEST_LIFT=<frame> (the player is put in the story's car at the lobby and its doors are pressed shut: a ride).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/tower.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/audio.h"
#include "engine/lift_synth.h"
#include "engine/mesh.h"
#include "engine/world_sound.h"
#include "game/level.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/resource.h"
#include "engine/tower.h"
#include "engine/jobs.h"
#include "engine/solstice.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/station_music.h"
#include <future>
#include "engine/world_places.h"
#include "npc/door.h"

#include <imgui.h>
#include <GLFW/glfw3.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace vibe {

void hud_notice(const char* text, float seconds);      // (ui/ui_gamehud.cpp)

namespace {
// Decode only the current set, and only while close to the hotel. The mixer
// reads immutable PCM until stream_stop has returned.
struct SolsticeMusic {
    using Set = std::vector<station_music::Record>;
    std::future<Set> pending;
    Set records;
    station_music::RecordPlayer player;
    int loading=-1, loaded=-1;
    uint32_t sound=0;
    float level=0;
    void stop(WorldSound& audio) {
        if (sound) audio.stream_stop(sound);
        sound=0; loaded=-1; level=0; records.clear();
    }
    void tick(WorldSound& audio,glm::vec3 eye,bool quiet,float dt) {
        auto& hall=solstice::room;
        const glm::vec3 p=eye-hall.origin;
        const auto d=glm::length(p-glm::clamp(p,glm::vec3(.3f,0,-16.7f),glm::vec3(24.6f,6,-.36f)));
        const int want=d<32.f ? int(hall.evening) : -1;
        if (loaded!=want && loaded>=0) stop(audio);
        if (pending.valid() && pending.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            Set result=pending.get();
            if (loading==want) {
                records=std::move(result); loaded=loading;
                log::infof("[solstice] %zu %s tracks",records.size(),loaded?"live":"lounge");
                if (!records.empty()) {
                    int rate=records.front().rate;
                    player.set(&records,size_t(.35f*rate),size_t(.26f*rate));
                }
            }
        }
        if (want<0) return;
        if (loaded!=want && !pending.valid()) {
            loading=want;
            pending=std::async(std::launch::async,[want] {
                jobs::Background bg;
                Set set;
                for (int i=1;i<=5;++i) {
                    station_music::Record r;
                    r.file=std::string("assets/music/solstice_")+(want?"live":"lounge")+std::to_string(i)+".ogg";
                    int channels=0;
                    std::vector<int16_t> pcm;
                    if (!AudioEngine::decode_file(r.file.c_str(),r.rate,channels,pcm) || pcm.empty() ||
                        (!set.empty() && set.front().rate!=r.rate)) continue;
                    r.pcm=station_music::mono_loop(pcm,channels,0,0);
                    if (!r.pcm.empty()) set.push_back(std::move(r));
                }
                return set;
            });
        }
        if (records.empty()) return;
        if (!sound) sound=audio.stream_start("Solstice",[](void* data,float* out,size_t n) {
            return static_cast<station_music::RecordPlayer*>(data)->read(out,n);
        },&player,records.front().rate,sound_space::Shape{10.f,15500.f,45.f});
        const float target=quiet?0.f:(want?.68f:.49f)*(1.f-glm::smoothstep(0.f,6.f,d));
        level+=(target-level)*(1.f-std::exp(-5.f*dt));
        if (sound) audio.stream_update(sound,hall.at(12,want?14.f:8.f,2.4f),glm::vec3(0),level);
        if (want && sound) {
            constexpr float bpm[]={96,104,88,112,100};
            hall.beat=player.seconds()*bpm[std::clamp(player.now(),0,4)]/60.;
        }
    }
};


struct TowerState {
    SolsticeMusic music;
    bool read = false, there = false;
    glm::vec3 at{0.0f};
    std::vector<tower::Anchor> anchors;
    std::vector<tower::Car> cars;
    std::vector<std::vector<size_t>> leaves;      // per car: its doors (indices of srv_world().doors)
    std::vector<std::vector<uint8_t>> wish;       // ... each leaf's wish as last seen (the authority's sync)
    std::vector<size_t> flat;                     // the leaves of Ritler's door
    glm::vec3 flat_mid{0.0f};                     // ... its doorway's middle
    size_t doors_seen = 0;
    tower::Ride ride;
    long frame = 0;
    bool home_done = false, test_done = false;
    int story_in = -1;                            // the car the scene's actor stood in last frame (round 8: shut once, as he comes in)
    int scene_car = -1; float scene_t = 0.0f;     // (tower2) the car the scene's actor was shut in, and since when: its ride as the indicators show it
    // THE SIGNS AND BUTTONS (2026-12-13, "tower2")
    std::vector<tower::Sign> signs;
    std::vector<tower::Button> buttons;
    int floor_of_shaft[8] = {};                   // where each shaft's car "is" (the floor its indicators show when no ride): the stop whose doors opened last
    int look = -1;                                // the button the eye looks at
    double said_t = -100.0; const char* said = "";     // (a word on the prompt for a moment: "NOT IN SERVICE")
    float hum_env = 0.0f;
    uint32_t hum = 0;
    std::unique_ptr<LiftHum> hum_synth;
    bool arrived_chime = false;
    void* parts = nullptr;                        // std::vector<VulkanEngine::CastleMeshGpu>: per sign kGlyphs (below), then one label per labelled button
    bool parts_tried = false;
    std::vector<int> label_of;                    // per button: its label's part (-1 none)
    // ("press") THE BUTTONS' LIGHTS and the anchors a scene's finger presses
    std::vector<tower::ButtonAnchor> btn_anchors;
    std::vector<tower::Lamp> lamps;               // per button
    std::vector<int> lamp_part;                   // per button: its lit face's part
    // ("press2") a scene's ride's length (its cut to the other car), and the doors cued by name (held against nearness)
    float scene_len = tower::kRideSeconds;
    bool scene_done = false;                      // (its end has set the shaft's floor)
    std::vector<tower::DoorCue> car_cue;          // per car
    tower::DoorCue flat_cue;
};
// A scene's ride starts in car `c`; `next`: seconds until the scene next places the actor (its cut to the other car; < 0 none).
void scene_ride(TowerState& T, int c, float next) {
    T.scene_car = c; T.scene_t = 0.0f; T.scene_done = false;
    T.scene_len = next > 0.3f ? std::min(next, tower::kRideSeconds) : tower::kRideSeconds;
}
constexpr int kTens = 3, kUnits = 11, kGlyphs = kTens + kUnits + 2;      // a sign's parts: tens "1" "2" "3", units "L" "0".."9", the arrows up, down
TowerState g_tw;
bool log_on() { static const bool on = std::getenv("VIBE_LOG_TOWER") != nullptr; return on; }

void tw_read(TowerState& T) {
    if (T.read) return;
    T.read = true;
    T.at = places::home().origin(tower::kId, tower::kAt);
    const res::Blob b = res::read("pkg:tower/tower.col");
    if (!b.ok) { if (!res::no_level()) log::warnf("[tower] its sidecar is not readable (%s): no lifts, no home", b.error.c_str()); return; }
    const std::string text(b.text());
    T.anchors = tower::parse_anchors(text, T.at);
    T.cars = tower::parse_cars(text, T.at);
    T.signs = tower::parse_signs(text, T.at);
    T.buttons = tower::parse_buttons(text, T.at);
    T.btn_anchors = tower::parse_button_anchors(text, T.at);
    T.lamps.assign(T.buttons.size(), tower::Lamp{});
    T.there = !T.cars.empty();
    log::infof("[tower] %zu anchors, %zu lift cars (%s)", T.anchors.size(), T.cars.size(), T.there ? "two cars a shaft, 132 m apart" : "no lifts");
}
// Which leaves of the door system are each car's (when the doors' list has changed: a package hung late).
void tw_leaves(TowerState& T) {
    const server::World& W = srv_world();
    if (W.doors.size() == T.doors_seen && !T.leaves.empty()) return;
    T.doors_seen = W.doors.size();
    T.leaves.assign(T.cars.size(), {});
    T.wish.assign(T.cars.size(), {});
    for (size_t c = 0; c < T.cars.size(); ++c) {
        const glm::vec3 f = T.cars[c].front();
        for (size_t k = 0; k < W.doors.size(); ++k) {
            const glm::vec3 d = W.doors[k].mid - f;
            if (std::abs(d.y) < 1.5f && glm::length(glm::vec2(d.x, d.z)) < tower::kDoorReach && !(W.doors[k].def.flags & door::kLocked)) {
                T.leaves[c].push_back(k); T.wish[c].push_back(W.doors[k].st.want);
            }
        }
    }
    // Ritler's door: the unlocked swing leaves between the anchors apartment_door and apartment_inside
    T.flat.clear();
    const tower::Anchor* a0 = tower::find(T.anchors, "apartment_door"); const tower::Anchor* a1 = tower::find(T.anchors, "apartment_inside");
    if (a0 && a1) {
        T.flat_mid = 0.5f * (a0->p + a1->p);
        for (size_t k = 0; k < W.doors.size(); ++k) {
            const glm::vec3 d = W.doors[k].mid - T.flat_mid;
            if (W.doors[k].def.kind == door::Kind::Swing && !(W.doors[k].def.flags & door::kLocked) && std::abs(d.y) < 1.5f && glm::length(glm::vec2(d.x, d.z)) < 1.6f) T.flat.push_back(k);
        }
    }
}
// The authority gives these leaves one wish.
void tw_wish(const std::vector<size_t>& leaves, uint8_t want) {
    for (size_t k : leaves) { door::State& s = srv_world().doors[k].st; if (s.want != want) { s.want = want; s.held = 0.0f; } }
}
float tw_open(const TowerState& T, int car) {
    float o = 0.0f;
    for (size_t k : T.leaves[size_t(car)]) o = std::max(o, srv_world().doors[k].st.open);
    return o;
}
int floor_at(int stop) { return stop == 0 ? 0 : tower::kFloor; }
// What a shaft's indicators show now: the floor, and the arrow (+1 up, -1 down, 0 none). This machine's own ride counts
// the floors; otherwise the floor where the shaft's doors opened last.
int tw_shown(const TowerState& T, int shaft, int& arrow) {
    arrow = 0;
    if (T.scene_car >= 0 && size_t(T.scene_car) < T.cars.size() && T.cars[size_t(T.scene_car)].shaft == shaft && T.scene_t < T.scene_len) {      // (a scene's ride: the actor's car shut on him)
        const int from = floor_at(T.cars[size_t(T.scene_car)].stop), to = floor_at(1 - T.cars[size_t(T.scene_car)].stop);
        arrow = to > from ? 1 : -1;
        return tower::ride_floor(from, to, T.scene_t, T.scene_len);
    }
    if (T.ride.phase == tower::Ride::Riding && T.ride.car >= 0 && size_t(T.ride.car) < T.cars.size() && T.cars[size_t(T.ride.car)].shaft == shaft) {
        const int from = floor_at(T.cars[size_t(T.ride.car)].stop), to = floor_at(1 - T.cars[size_t(T.ride.car)].stop);
        arrow = to > from ? 1 : -1;
        return tower::ride_floor(from, to, T.ride.t);
    }
    return T.floor_of_shaft[size_t(shaft) & 7u];
}
glm::vec3 eye_fwd(float yaw, float pitch) { return glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)); }

// THE INDICATORS' DIGITS: seven-segment glyphs as small lit quads on an indicator's face (a face: its middle, the
// viewer's right and up, its normal).
struct Face { glm::vec3 o, r, u, n; };
Face face_of(glm::vec3 c, glm::vec2 n2) {
    Face f;
    f.n = glm::normalize(glm::vec3(n2.x, 0.0f, n2.y));
    f.u = glm::vec3(0.0f, 1.0f, 0.0f);
    f.r = glm::normalize(glm::cross(-f.n, f.u));
    f.o = c + f.n * 0.003f;
    return f;
}
void face_quad(game::LevelMesh& m, const Face& f, float u0, float v0, float u1, float v1) {
    const glm::vec3 p[4] = { f.o + f.r * u0 + f.u * v0, f.o + f.r * u1 + f.u * v0, f.o + f.r * u1 + f.u * v1, f.o + f.r * u0 + f.u * v1 };
    const uint32_t i0 = uint32_t(m.verts.size());
    for (const glm::vec3& q : p) { m.verts.push_back({ q, f.n, q.x, q.y }); m.bmin = glm::min(m.bmin, q); m.bmax = glm::max(m.bmax, q); }
    if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), f.n) > 0.0f) m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
    else m.idx.insert(m.idx.end(), { i0, i0 + 2, i0 + 1, i0, i0 + 3, i0 + 2 });
}
void face_tri(game::LevelMesh& m, const Face& f, glm::vec2 a, glm::vec2 b, glm::vec2 c) {
    const glm::vec3 p[3] = { f.o + f.r * a.x + f.u * a.y, f.o + f.r * b.x + f.u * b.y, f.o + f.r * c.x + f.u * c.y };
    const uint32_t i0 = uint32_t(m.verts.size());
    for (const glm::vec3& q : p) { m.verts.push_back({ q, f.n, q.x, q.y }); m.bmin = glm::min(m.bmin, q); m.bmax = glm::max(m.bmax, q); }
    if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), f.n) > 0.0f) m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2 });
    else m.idx.insert(m.idx.end(), { i0, i0 + 2, i0 + 1 });
}
// One character in the cell whose lower left is (u, v), ch high: its lit segments.
void glyph(game::LevelMesh& m, const Face& f, char c, float u, float v, float ch) {
    const float cw = ch * 0.56f, t = ch * 0.14f, g = t * 0.18f, h2 = 0.5f * ch;
    const int bits = tower::seven_segments(c);
    const float R[7][4] = {
        { t + g, ch - t, cw - t - g, ch },                 // a
        { cw - t, h2 + g, cw, ch - t - g },                 // b
        { cw - t, t + g, cw, h2 - g },                      // c
        { t + g, 0.0f, cw - t - g, t },                     // d
        { 0.0f, t + g, t, h2 - g },                         // e
        { 0.0f, h2 + g, t, ch - t - g },                    // f
        { t + g, h2 - 0.5f * t, cw - t - g, h2 + 0.5f * t } // g
    };
    for (int s = 0; s < 7; ++s) if (bits & (1 << s)) face_quad(m, f, u + R[s][0], v + R[s][1], u + R[s][2], v + R[s][3]);
}
// A lit thing's look: an amber glow (lit by day as by night), no texture.
void glow_dress(game::LevelMesh& m) {
    m.tex_albedo = m.tex_normal = -1;
    m.tint = glm::vec3(1.0f, 0.78f, 0.42f); m.fallback = m.tint;
    m.emissive = glm::vec3(2.4f, 1.55f, 0.45f);
    m.full_emissive = true; m.lit_by_day = true;
    m.relief = 0.0f;
}
// A sign's layout: the arrow's cell, the tens and the units (u from the face's middle), the characters' height.
struct Layout { float ch, ua, ut, uu, v0; };
Layout layout_of(const tower::Sign& s) {
    const float k = 0.55f + 0.25f + 0.56f * 2.0f + 0.22f;      // (the row's width in character heights)
    Layout L;
    L.ch = std::min(s.h * 0.70f, s.w * 0.90f / k);
    const float left = -0.5f * k * L.ch;
    L.ua = left; L.ut = left + 0.80f * L.ch; L.uu = L.ut + 0.78f * L.ch;
    L.v0 = -0.5f * L.ch;
    return L;
}
}  // namespace

// The key at one leaf of a stop's doors, if they are shut (the leaf by this machine's number: two riders who arrive
// together press different leaves, and the authority gives the stop's other leaves the same wish).
void TowerSys::tower_lift_press(int shaft, int stop) {
    TowerState& T = g_tw;
    tw_read(T);
    if (!T.there) return;
    tw_leaves(T);
    for (size_t c = 0; c < T.cars.size(); ++c) {
        if (T.cars[c].shaft != shaft || T.cars[c].stop != stop || T.leaves[c].empty()) continue;
        const server::World& W = srv_world();
        bool any = false;
        for (size_t k : T.leaves[c]) any = any || W.doors[k].st.want != 0;
        if (any) return;                                    // (opening or open already)
        const bool client = eng.net_ && eng.net_->role() == net::Role::Client;
        const size_t k = T.leaves[c][(eng.net_ ? size_t(eng.net_->id()) : 0u) % T.leaves[c].size()];
        if (client) {
            net::Event e{}; e.kind = net::Event::Door; e.from = eng.net_->id(); e.to = W.doors[k].key;
            if (e.to != 0xFFFFu) eng.net_->send_event(e);
        } else srv().use_door(k);
        if (log_on()) log::infof("[tower] the key at shaft %d's doors, stop %d (leaf %zu)", shaft, stop, k);
        return;
    }
}

// A SCENE'S CUE BY NAME: `lobby_lift` / `lift_car` (the story's lift at the lobby), `floor_lift` / `floor_car` (at floor 33),
// `apartment_door` - open (true) or shut. The authority sets the leaves' wish; a client presses the key when they differ.
bool TowerSys::tower_cue(std::string_view what, bool open) {
    TowerState& T = g_tw;
    tw_read(T);
    if (!T.there) return false;
    tw_leaves(T);
    const std::vector<size_t>* L = nullptr;
    const int stop = (what == "lobby_lift" || what == "lift_car") ? 0 : (what == "floor_lift" || what == "floor_car") ? 1 : -1;
    if (T.car_cue.size() != T.cars.size()) T.car_cue.assign(T.cars.size(), tower::DoorCue{});
    tower::DoorCue* cue = nullptr;
    if (stop >= 0) { for (size_t c = 0; c < T.cars.size(); ++c) if (T.cars[c].shaft == tower::kStoryShaft && T.cars[c].stop == stop) { L = &T.leaves[c]; cue = &T.car_cue[c]; } }
    else if (what == "apartment_door") { L = &T.flat; cue = &T.flat_cue; }
    if (!L || L->empty()) return false;
    if (cue) tower::door_cue(*cue, open);      // (press2: held against the actor's nearness - tower::door_rule)
    if (eng.net_ && eng.net_->role() == net::Role::Client) {
        const server::World& W = srv_world();
        for (size_t k : *L) if ((W.doors[k].st.want != 0) != open) { net::Event e{}; e.kind = net::Event::Door; e.from = eng.net_->id(); e.to = W.doors[k].key; if (e.to != 0xFFFFu) eng.net_->send_event(e); }
    } else tw_wish(*L, open ? 1 : 0);
    if (log_on()) log::infof("[tower] cue: %.*s %s", int(what.size()), what.data(), open ? "open" : "shut");
    return true;
}

int TowerSys::tower_lift_at(bool* riding) const {
    const TowerState& T = g_tw;
    if (riding) *riding = T.ride.phase == tower::Ride::Riding;
    return T.ride.car >= 0 && size_t(T.ride.car) < T.cars.size() && T.ride.phase != tower::Ride::Out ? T.cars[size_t(T.ride.car)].stop : -1;
}

bool TowerSys::tower_home() {
    TowerState& T = g_tw;
    tw_read(T);
    const tower::Anchor* a = tower::find(T.anchors, "apartment_spawn");
    if (!a) return false;
    eng.player_.position = a->p + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.02f, 0.0f);      // (his place is his box's middle, 0.9 m over his feet: put at the anchor itself he stood half in the floor and fell through it)
    eng.player_.velocity = glm::vec3(0.0f);
    eng.prev_player_position_ = eng.player_.position;
    eng.player_.yaw = a->yaw; eng.player_.pitch = 0.0f;
    log::infof("[tower] home: the player stands in the apartment at (%.1f, %.1f, %.1f)", double(a->p.x), double(a->p.y), double(a->p.z));
    return true;
}

void TowerSys::tower_tick(float dt) {
    TowerState& T = g_tw;
    ++T.frame;
    if (T.frame < 3) return;                               // (the places and the packages are in by then)
    tw_read(T);
    if (!T.home_done && T.frame >= 8) {                    // VIBE_HOME=tower: he starts at home
        T.home_done = true;
        const char* h = std::getenv("VIBE_HOME");
        if (h && std::string(h) == "tower") tower_home();
    }
    if (!T.there) return;
    auto& hall=solstice::room;
    hall.origin=T.at+glm::vec3(-54,.22f,-5.8f);
    hall.nearby=glm::distance(eng.player_.position,hall.at(12,8,1))<48.f;
    hall.evening=solstice::live(eng.rt_.time_of_day);
    hall.beat+=dt*1.6;
    if (eng.world_sound_) T.music.tick(*eng.world_sound_,eng.player_.eye_position(),eng.sys<StorySys>().story_active() || hall.alarm >= 0,dt);
    // (far from the tower nothing is asked: 400 m from its axis)
    const glm::vec3 axis = T.at + glm::vec3(-52.0f, 0.0f, 0.0f);
    if (glm::length(glm::vec2(eng.player_.position.x - axis.x, eng.player_.position.z - axis.z)) > 400.0f && T.ride.phase == tower::Ride::Out) return;
    tw_leaves(T);
    server::World& W = srv_world();
    const bool client = eng.net_ && eng.net_->role() == net::Role::Client;
    // A STORY SCENE'S ACTOR (the player's body in a scene - Ritler; the automatic doors answer him the same way,
    // doors.cpp): the lifts' and his flat's doors take him as their cue (the authority). Within 2.4 m before a lift's
    // doors they open; once he stands in the car they shut on him; his flat's door opens within 1.8 m of it and
    // shuts when he is 2.6 m past it. `tower_cue` does the same by name, whenever a scene wants it.
    if (!client) {
        if (PlayerSeat ps; eng.sys<StorySys>().story_player_seat(ps)) {
            glm::vec3 v(0.0f);
            if (eng.sys<StorySys>().story_player_stands(v)) {
                const glm::vec3 a = ps.seat_pos;
                // ("press") a scene in which he presses the buttons: the story lift's doors and its ride are theirs (tower_press)
                const bool by_buttons = eng.sys<StorySys>().story_player_presses();
                const int in = by_buttons ? -1 : tower::car_of(T.cars, a);
                const bool came_in = in >= 0 && in != T.story_in;      // (shut ONCE as he comes in: a scene's cue may open them again while he is in it - he gets out at floor 33)
                T.story_in = in;
                if (came_in && (T.scene_car < 0 || T.cars[size_t(T.scene_car)].shaft != T.cars[size_t(in)].shaft || T.scene_t > T.scene_len + 2.0f)) scene_ride(T, in, eng.sys<StorySys>().story_player_next_place());      // (tower2: the car's indicators count his ride - the scene cuts to the other car itself, "press2": when it says)
                // (press2) a door cued by name holds against his nearness (tower::door_rule): open until he has passed, shut until he comes back
                if (T.car_cue.size() != T.cars.size()) T.car_cue.assign(T.cars.size(), tower::DoorCue{});
                for (size_t c = 0; c < T.cars.size(); ++c) {
                    const glm::vec3 d = a - T.cars[c].front();
                    if (std::abs(d.y) > 1.5f || (by_buttons && T.cars[c].shaft == tower::kStoryShaft)) continue;
                    const float dist = glm::length(glm::vec2(d.x, d.z));
                    const int prox = in == int(c) ? (came_in ? 0 : -1) : dist < 2.4f ? 1 : -1;
                    const int w = tower::door_rule(T.car_cue[c], dist, 2.4f, 3.0f, prox);
                    if (w >= 0) tw_wish(T.leaves[c], uint8_t(w));
                }
                if (!T.flat.empty()) {
                    const float d = glm::distance(a, T.flat_mid);
                    const int w = tower::door_rule(T.flat_cue, d, 1.8f, 2.6f, d < 1.8f ? 1 : (d > 2.6f && d < 12.0f) ? 0 : -1);
                    if (w >= 0) tw_wish(T.flat, uint8_t(w));
                }
            }
        }
    }
    // ONE STOP'S LEAVES MOVE TOGETHER (the authority): a leaf whose wish changed gives it to the others
    if (!client) {
        for (size_t c = 0; c < T.cars.size(); ++c) {
            int changed = -1;
            for (size_t i = 0; i < T.leaves[c].size(); ++i) if (W.doors[T.leaves[c][i]].st.want != T.wish[c][i]) { changed = int(W.doors[T.leaves[c][i]].st.want); break; }
            if (changed >= 0)
                for (size_t k : T.leaves[c]) { door::State& s = W.doors[k].st; if (s.want != uint8_t(changed)) { s.want = uint8_t(changed); s.held = 0.0f; } }
            for (size_t i = 0; i < T.leaves[c].size(); ++i) T.wish[c][i] = W.doors[T.leaves[c][i]].st.want;
        }
    }
    // VIBE_TEST_LIFT=<frame>: into the story's car at the lobby, its doors opened (they shut by themselves: a ride)
    if (!T.test_done) {
        static const char* tl = std::getenv("VIBE_TEST_LIFT");
        if (tl && T.frame >= std::atol(tl)) {
            T.test_done = true;
            for (const tower::Car& c : T.cars) if (c.shaft == tower::kStoryShaft && c.stop == 0) {
                eng.player_.position = c.mid + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.02f, 0.0f); eng.player_.velocity = glm::vec3(0.0f); eng.prev_player_position_ = eng.player_.position;
                eng.player_.yaw = 1.5708f;
                tower_lift_press(c.shaft, 0);
            }
        }
    }
    // (while a scene plays the player's body is its camera: no ride - the scene cuts from car to car itself, round 8)
    // (tower2: the indicators, the buttons and the hum below go on in a scene - only the ride itself is not this machine's then)
    const bool scene = eng.sys<StorySys>().story_active();
    if (!scene) { T.scene_car = -1; T.car_cue.assign(T.cars.size(), tower::DoorCue{}); T.flat_cue = tower::DoorCue{}; }      // (press2: a cue is the scene's - gone with it)
    if (scene) { T.ride = tower::Ride{}; if (T.scene_car >= 0) T.scene_t += dt; }
    if (scene && T.scene_car >= 0 && !T.scene_done && T.scene_t >= T.scene_len) {      // (press2: arrived - the shaft "is" at the other stop until its doors say otherwise)
        T.scene_done = true;
        T.floor_of_shaft[size_t(T.cars[size_t(T.scene_car)].shaft) & 7u] = floor_at(1 - T.cars[size_t(T.scene_car)].stop);
    }
    else {
    // THE RIDE of this machine's player
    const int car = tower::car_of(T.cars, eng.player_.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f));      // (his feet)
    const float open = car >= 0 ? tw_open(T, car) : 0.0f;
    const int was = T.ride.phase;
    const tower::Act act = tower::step(T.ride, car, open, dt);
    if (was != tower::Ride::Riding && T.ride.phase == tower::Ride::Riding) {
        const bool up = T.cars[size_t(T.ride.car)].stop == 0;
        hud_notice(up ? "LIFT - GOING UP TO FLOOR 33" : "LIFT - GOING DOWN TO THE LOBBY", tower::kRideSeconds);
        if (log_on()) log::infof("[tower] the doors are shut: shaft %d leaves stop %d", T.cars[size_t(T.ride.car)].shaft, T.cars[size_t(T.ride.car)].stop);
    }
    if (act == tower::Act::Hop) {
        const int to = tower::other_car(T.cars, car);
        if (to >= 0) {
            eng.player_.position = tower::hop(T.cars[size_t(car)], T.cars[size_t(to)], eng.player_.position);
            eng.player_.velocity = glm::vec3(0.0f);
            eng.prev_player_position_ = eng.player_.position;
            T.ride.car = to;
            T.floor_of_shaft[size_t(T.cars[size_t(to)].shaft) & 7u] = floor_at(T.cars[size_t(to)].stop);
            if (eng.audio_ && eng.world_sound_) eng.world_sound_->play_at(ClipID::Beep, eng.player_.eye_position() + glm::vec3(0.0f, 0.6f, 0.0f), 0.30f, 0.0f, 0.0f);      // (the arrival's chime)
            if (log_on()) log::infof("[tower] arrived: shaft %d, stop %d - the player at (%.1f, %.1f, %.1f)", T.cars[size_t(to)].shaft, T.cars[size_t(to)].stop, double(eng.player_.position.x), double(eng.player_.position.y), double(eng.player_.position.z));
            tower_lift_press(T.cars[size_t(to)].shaft, T.cars[size_t(to)].stop);
        }
    } else if (act == tower::Act::Press && car >= 0) {
        tower_lift_press(T.cars[size_t(car)].shaft, T.cars[size_t(car)].stop);
    }
    }
    // THE INDICATORS (2026-12-13, "tower2"): a shaft's car "is" where its doors opened last; this machine's ride counts.
    for (size_t c = 0; c < T.cars.size(); ++c)
        if (!T.leaves[c].empty() && tw_open(T, int(c)) > 0.3f) T.floor_of_shaft[size_t(T.cars[c].shaft) & 7u] = floor_at(T.cars[c].stop);
    // ("press") THE BUTTONS' LIGHTS: a call (or a car's own-floor button) out when its stop's doors stand open, a car's other-floor
    // button when the ride is over (tower::lamp_step)
    for (size_t i = 0; i < T.buttons.size() && i < T.lamps.size(); ++i) {
        if (!T.lamps[i].on) continue;
        const tower::Button& b = T.buttons[i];
        int c = -1;
        for (size_t k = 0; k < T.cars.size(); ++k) if (T.cars[k].shaft == b.shaft && T.cars[k].stop == b.stop) c = int(k);
        const bool open = c >= 0 && !T.leaves[size_t(c)].empty() && tw_open(T, c) > 0.3f;
        auto rides = [&](int car, float t, float len) { return car >= 0 && size_t(car) < T.cars.size() && T.cars[size_t(car)].shaft == b.shaft && t < len; };
        const bool riding = (T.ride.phase == tower::Ride::Riding && rides(T.ride.car, T.ride.t, tower::kRideSeconds)) || (scene && rides(T.scene_car, T.scene_t, T.scene_len));
        tower::lamp_step(T.lamps[i], b.kind == 0 || b.floor == b.stop, open, riding, dt);
    }
    if (!T.parts_tried && !T.signs.empty()) {
        T.parts_tried = true;
        // The entire display set enters reach together. Record all its tiny
        // vertex and index copies in one submission on the graphics queue.
        GpuAsyncBatch uploads(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
        auto* P = new std::vector<CastleMeshGpu>();
        P->reserve(T.signs.size() * kGlyphs + 2 * T.buttons.size());
        auto part = [&](game::LevelMesh& m) {
            if (m.idx.empty()) { m.verts.push_back({ glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.0f, 0.0f }); m.idx = { 0, 0, 0 }; m.bmin = m.bmax = glm::vec3(0.0f); }      // (a blank: never drawn)
            glow_dress(m);
            P->push_back(eng.sys<PackagesSys>().make_mesh_part(m));
        };
        for (const tower::Sign& s : T.signs) {
            const Face f = face_of(s.c, s.n);
            const Layout L = layout_of(s);
            for (int k = 0; k < kTens; ++k) { game::LevelMesh m; glyph(m, f, char('1' + k), L.ut, L.v0, L.ch); part(m); }
            for (int k = 0; k < kUnits; ++k) { game::LevelMesh m; glyph(m, f, k == 0 ? 'L' : char('0' + k - 1), L.uu, L.v0, L.ch); part(m); }
            for (int d = 0; d < 2; ++d) {
                game::LevelMesh m;
                const float a0 = L.ua, a1 = L.ua + 0.55f * L.ch, am = 0.5f * (a0 + a1), lo = L.v0 + 0.1f * L.ch, hi = L.v0 + 0.9f * L.ch;
                if (d == 0) face_tri(m, f, { a0, lo }, { a1, lo }, { am, hi }); else face_tri(m, f, { a0, hi }, { am, lo }, { a1, hi });
                part(m);
            }
        }
        // the car panel's labels beside its two served buttons: "L" and "33"
        T.label_of.assign(T.buttons.size(), -1);
        for (size_t i = 0; i < T.buttons.size(); ++i) {
            const tower::Button& b = T.buttons[i];
            if (b.kind != 1 || b.floor < 0) continue;
            Face f = face_of(b.c, b.n);
            f.o -= f.r * 0.075f;                                        // (left of the button)
            game::LevelMesh m;
            const float ch = 0.036f, cw = ch * 0.56f;
            if (b.floor == 0) glyph(m, f, 'L', -cw, -0.5f * ch, ch);
            else { glyph(m, f, '3', -2.0f * cw - 0.006f, -0.5f * ch, ch); glyph(m, f, '3', -cw, -0.5f * ch, ch); }
            T.label_of[i] = int(P->size());
            part(m);
        }
        // ("press") each button's lit face: an amber square just over its face (the call plate's 6 cm, the panel's 8 cm), brighter than the digits
        // (2026-12-14, "duffel4": the key itself is the place mesh's unlit steel `g_key` - place.pkg; it only lights through this)
        T.lamp_part.assign(T.buttons.size(), -1);
        for (size_t i = 0; i < T.buttons.size(); ++i) {
            const tower::Button& b = T.buttons[i];
            Face f = face_of(b.c, b.n);
            f.o += f.n * 0.002f;
            const float h = b.kind == 0 ? 0.027f : 0.036f;
            game::LevelMesh m;
            face_quad(m, f, -h, -h, h, h);
            T.lamp_part[i] = int(P->size());
            part(m);
            P->back().emissive = glm::vec4(2.2f, 1.5f, 0.48f, P->back().emissive.w);
        }
        T.parts = P;
        log::infof("[tower] the lifts: %zu floor indicators, %zu buttons (%zu parts of digits)", T.signs.size(), T.buttons.size(), P->size());
    }
    // THE BUTTONS: the one the eye looks at (E presses it: tower_use)
    T.look = -1;
    if (!eng.jeep_driving() && eng.state_ == State::Playing)
        T.look = tower::pick_button(T.buttons, eng.player_.eye_position(), eye_fwd(eng.player_.yaw, eng.player_.pitch));
    // THE HUM while this machine's player rides (a stream of the world's sound: engine/lift_synth.h), eased in and out
    const bool riding = T.ride.phase == tower::Ride::Riding || (scene && T.scene_car >= 0 && T.scene_t < T.scene_len);
    T.hum_env += ((riding ? 1.0f : 0.0f) - T.hum_env) * std::min(1.0f, dt * 2.5f);
    if (riding && !T.hum && eng.audio_ && eng.world_sound_) {
        if (!T.hum_synth) T.hum_synth = std::make_unique<LiftHum>();
        T.hum = eng.world_sound_->stream_start("lift", [](void* u, float* out, size_t n) { return static_cast<LiftHum*>(u)->read(out, n); }, T.hum_synth.get(), LiftHum::kRate, sound_space::Shape{ 3.0f, 3000.0f });
    }
    if (T.hum) {
        const float t = T.ride.phase == tower::Ride::Riding ? T.ride.t : T.scene_t;
        T.hum_synth->speed.store(riding ? std::clamp(std::min(t, (T.ride.phase == tower::Ride::Riding ? tower::kRideSeconds : T.scene_len) - t), 0.0f, 1.0f) : 0.0f);
        eng.world_sound_->stream_update(T.hum, eng.player_.eye_position() + glm::vec3(0.0f, 0.7f, 0.0f), glm::vec3(0.0f), 0.6f * T.hum_env);
        if (!riding && T.hum_env < 0.01f) { eng.world_sound_->stream_stop(T.hum); T.hum = 0; }
    }
}

// E at the button the eye looks at: a landing's call opens that stop's doors; in the car the other floor's shuts them
// (and the car leaves once they stand shut), its own floor's opens them; a floor the lift does not serve says so.
bool TowerSys::tower_use() {
    TowerState& T = g_tw;
    if (eng.sys<StorySys>().story_active()) return false;
    if (T.look < 0 || size_t(T.look) >= T.buttons.size()) return false;
    return tower_button(T.look, false);
}

// ("press") A SCENE'S FINGER on a button anchor: that button lights and does what E on it does.
bool TowerSys::tower_press(std::string_view name) {
    TowerState& T = g_tw;
    tw_read(T);
    const tower::ButtonAnchor* a = tower::find_button(T.btn_anchors, name);
    if (!a) return false;
    const int i = tower::button_of(T.buttons, a->p);
    if (i < 0) return false;
    return tower_button(i, true);
}
bool TowerSys::tower_button_anchor(std::string_view name, glm::vec3& p, glm::vec3& n) const {
    TowerState& T = g_tw;
    tw_read(T);
    const tower::ButtonAnchor* a = tower::find_button(T.btn_anchors, name);
    if (!a) return false;
    p = a->p; n = a->n;
    return true;
}

// A button pressed (E, or a scene's finger: by_scene): a landing's call opens that stop's doors; in the car the other floor's
// shuts them (and the car leaves once they stand shut - in a scene its indicators count the ride: the scene cuts to the
// other car itself), its own floor's opens them; a floor the lift does not serve says so. It lights (tower::Lamp).
bool TowerSys::tower_button(int bi, bool by_scene) {
    TowerState& T = g_tw;
    if (bi < 0 || size_t(bi) >= T.buttons.size()) return false;
    const tower::Button& b = T.buttons[size_t(bi)];
    if (eng.audio_ && eng.world_sound_) eng.world_sound_->play_at(ClipID::Beep, b.c, 0.12f, 0.0f, 0.0f);      // (the button's click)
    if (!by_scene) T.said_t = glfwGetTime();
    if (b.floor >= 0 || b.kind == 0) { if (T.lamps.size() != T.buttons.size()) T.lamps.assign(T.buttons.size(), tower::Lamp{}); tower::lamp_press(T.lamps[size_t(bi)]); }
    int c = -1;
    for (size_t k = 0; k < T.cars.size(); ++k) if (T.cars[k].shaft == b.shaft && T.cars[k].stop == b.stop) c = int(k);
    if (c < 0) return true;
    tw_leaves(T);
    const server::World& W = srv_world();
    bool open = false;
    for (size_t k : T.leaves[size_t(c)]) open = open || W.doors[k].st.want != 0;
    if (by_scene && b.kind == 1 && b.floor >= 0 && b.floor != b.stop) scene_ride(T, c, eng.sys<StorySys>().story_player_next_place());      // (a scene's ride: the indicators count it)
    if (b.kind == 0 || b.floor == b.stop) {
        T.said = open ? "THE LIFT IS HERE" : "";
        if (!open) tower_lift_press(b.shaft, b.stop);
    } else if (b.floor < 0) {
        T.said = "NOT IN SERVICE";
    } else {
        T.said = b.floor == 0 ? "GOING DOWN" : "GOING UP";
        // (the doors shut now - the authority sets their wish, a client presses the key at each that is not shut)
        if (open) {
            if (eng.net_ && eng.net_->role() == net::Role::Client) {
                for (size_t k : T.leaves[size_t(c)]) if (W.doors[k].st.want != 0) { net::Event e{}; e.kind = net::Event::Door; e.from = eng.net_->id(); e.to = W.doors[k].key; if (e.to != 0xFFFFu) eng.net_->send_event(e); }
            } else tw_wish(T.leaves[size_t(c)], 0);
        }
        // (he stands in this car: it leaves when they stand shut, even if he came in through shut doors)
        if (tower::car_of(T.cars, eng.player_.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f)) == c && T.ride.phase != tower::Ride::Riding) {
            T.ride.phase = tower::Ride::In; T.ride.car = c; T.ride.armed = true; T.ride.t = 0.0f;
        }
    }
    if (log_on()) log::infof("[tower] button: shaft %d stop %d kind %d floor %d (%s)", b.shaft, b.stop, b.kind, b.floor, T.said);
    return true;
}

bool TowerSys::tower_button_looked() const { return g_tw.look >= 0; }

void TowerSys::tower_hud() {
    const TowerState& T = g_tw;
    if (eng.state_ != State::Playing || eng.sys<StorySys>().story_active() || T.look < 0 || size_t(T.look) >= T.buttons.size()) return;
    const tower::Button& b = T.buttons[size_t(T.look)];
    const char* what = b.kind == 0 ? "CALL THE LIFT" : b.floor < 0 ? "NOT IN SERVICE" : b.floor == 0 ? "LOBBY" : "FLOOR 33";
    if (glfwGetTime() - T.said_t < 1.5 && T.said[0]) what = T.said;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* fs = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont();
    hud::key_prompt(dl, fs, hud::scale(io.DisplaySize.y), io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.62f, eng.sys<HudSys>().bind_label(Action::Use).c_str(), what);
}

void TowerSys::tower_parts(std::vector<const CastleMeshGpu*>& out) const {
    const TowerState& T = g_tw;
    if (!T.parts) return;
    const auto& P = *static_cast<const std::vector<CastleMeshGpu>*>(T.parts);
    const glm::vec3 eye = eng.player_.eye_position();
    for (size_t i = 0; i < T.signs.size(); ++i) {
        const tower::Sign& s = T.signs[i];
        if (std::abs(s.c.y - eye.y) > 5.0f || glm::distance(s.c, eye) > 30.0f) continue;
        int arrow = 0;
        const int fl = tw_shown(T, s.shaft, arrow);
        char tx[3]; tower::floor_text(fl, tx);
        const size_t base = i * size_t(kGlyphs);
        if (tx[0] >= '1' && tx[0] <= '3') out.push_back(&P[base + size_t(tx[0] - '1')]);
        out.push_back(&P[base + kTens + (tx[1] == 'L' ? 0u : size_t(tx[1] - '0' + 1))]);
        if (arrow != 0) out.push_back(&P[base + kTens + kUnits + (arrow > 0 ? 0u : 1u)]);
    }
    for (size_t i = 0; i < T.label_of.size() && i < T.buttons.size(); ++i)
        if (T.label_of[i] >= 0 && glm::distance(T.buttons[i].c, eye) < 8.0f) out.push_back(&P[size_t(T.label_of[i])]);
    for (size_t i = 0; i < T.lamp_part.size() && i < T.lamps.size(); ++i)      // ("press") the lit buttons
        if (T.lamps[i].on && T.lamp_part[i] >= 0 && glm::distance(T.buttons[i].c, eye) < 30.0f) out.push_back(&P[size_t(T.lamp_part[i])]);
}

void TowerSys::tower_destroy() {
    TowerState& T = g_tw;
    if (eng.world_sound_) T.music.stop(*eng.world_sound_);
    solstice::room={};
    if (T.hum && eng.world_sound_) eng.world_sound_->stream_stop(T.hum);
    T.hum = 0;
    if (T.parts) {
        auto* P = static_cast<std::vector<CastleMeshGpu>*>(T.parts);
        eng.sys<PackagesSys>().destroy_mesh_parts(*P);
        delete P; T.parts = nullptr;
    }
}

}  // namespace vibe
