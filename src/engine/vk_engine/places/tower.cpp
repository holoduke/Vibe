// THE TOWER'S INSIDE - its behaviour (2026-12-13; engine/tower.h has the rules, docs/ARCHITECTURE.md "The tower's
// inside" the whole): the two-car lifts and the apartment as home. The place itself is the package assets/places/tower.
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
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/resource.h"
#include "engine/tower.h"
#include "engine/world_places.h"
#include "npc/door.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace vibe {

void hud_notice(const char* text, float seconds);      // (ui/ui_gamehud.cpp)

namespace {
struct TowerState {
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
};
TowerState g_tw;
bool log_on() { static const bool on = std::getenv("VIBE_LOG_TOWER") != nullptr; return on; }

void tw_read(TowerState& T) {
    if (T.read) return;
    T.read = true;
    T.at = places::home().origin(tower::kId, tower::kAt);
    const res::Blob b = res::read("pkg:tower/tower.col");
    if (!b.ok) { log::warnf("[tower] its sidecar is not readable (%s): no lifts, no home", b.error.c_str()); return; }
    const std::string text(b.text());
    T.anchors = tower::parse_anchors(text, T.at);
    T.cars = tower::parse_cars(text, T.at);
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
}  // namespace

// The key at one leaf of a stop's doors, if they are shut (the leaf by this machine's number: two riders who arrive
// together press different leaves, and the authority gives the stop's other leaves the same wish).
void VulkanEngine::tower_lift_press(int shaft, int stop) {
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
        const bool client = net_ && net_->role() == net::Role::Client;
        const size_t k = T.leaves[c][(net_ ? size_t(net_->id()) : 0u) % T.leaves[c].size()];
        if (client) {
            net::Event e{}; e.kind = net::Event::Door; e.from = net_->id(); e.to = W.doors[k].key;
            if (e.to != 0xFFFFu) net_->send_event(e);
        } else srv().use_door(k);
        if (log_on()) log::infof("[tower] the key at shaft %d's doors, stop %d (leaf %zu)", shaft, stop, k);
        return;
    }
}

// A SCENE'S CUE BY NAME: `lobby_lift` / `lift_car` (the story's lift at the lobby), `floor_lift` / `floor_car` (at floor 33),
// `apartment_door` - open (true) or shut. The authority sets the leaves' wish; a client presses the key when they differ.
bool VulkanEngine::tower_cue(std::string_view what, bool open) {
    TowerState& T = g_tw;
    tw_read(T);
    if (!T.there) return false;
    tw_leaves(T);
    const std::vector<size_t>* L = nullptr;
    const int stop = (what == "lobby_lift" || what == "lift_car") ? 0 : (what == "floor_lift" || what == "floor_car") ? 1 : -1;
    if (stop >= 0) { for (size_t c = 0; c < T.cars.size(); ++c) if (T.cars[c].shaft == tower::kStoryShaft && T.cars[c].stop == stop) L = &T.leaves[c]; }
    else if (what == "apartment_door") L = &T.flat;
    if (!L || L->empty()) return false;
    if (net_ && net_->role() == net::Role::Client) {
        const server::World& W = srv_world();
        for (size_t k : *L) if ((W.doors[k].st.want != 0) != open) { net::Event e{}; e.kind = net::Event::Door; e.from = net_->id(); e.to = W.doors[k].key; if (e.to != 0xFFFFu) net_->send_event(e); }
    } else tw_wish(*L, open ? 1 : 0);
    if (log_on()) log::infof("[tower] cue: %.*s %s", int(what.size()), what.data(), open ? "open" : "shut");
    return true;
}

int VulkanEngine::tower_lift_at(bool* riding) const {
    const TowerState& T = g_tw;
    if (riding) *riding = T.ride.phase == tower::Ride::Riding;
    return T.ride.car >= 0 && size_t(T.ride.car) < T.cars.size() && T.ride.phase != tower::Ride::Out ? T.cars[size_t(T.ride.car)].stop : -1;
}

bool VulkanEngine::tower_home() {
    TowerState& T = g_tw;
    tw_read(T);
    const tower::Anchor* a = tower::find(T.anchors, "apartment_spawn");
    if (!a) return false;
    player_.position = a->p + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.02f, 0.0f);      // (his place is his box's middle, 0.9 m over his feet: put at the anchor itself he stood half in the floor and fell through it)
    player_.velocity = glm::vec3(0.0f);
    prev_player_position_ = player_.position;
    player_.yaw = a->yaw; player_.pitch = 0.0f;
    log::infof("[tower] home: the player stands in the apartment at (%.1f, %.1f, %.1f)", double(a->p.x), double(a->p.y), double(a->p.z));
    return true;
}

void VulkanEngine::tower_tick(float dt) {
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
    // (far from the tower nothing is asked: 400 m from its axis)
    const glm::vec3 axis = T.at + glm::vec3(-52.0f, 0.0f, 0.0f);
    if (glm::length(glm::vec2(player_.position.x - axis.x, player_.position.z - axis.z)) > 400.0f && T.ride.phase == tower::Ride::Out) return;
    tw_leaves(T);
    server::World& W = srv_world();
    const bool client = net_ && net_->role() == net::Role::Client;
    // A STORY SCENE'S ACTOR (the player's body in a scene - Ritler; the automatic doors answer him the same way,
    // doors.cpp): the lifts' and his flat's doors take him as their cue (the authority). Within 2.4 m before a lift's
    // doors they open; once he stands in the car they shut on him; his flat's door opens within 1.8 m of it and
    // shuts when he is 2.6 m past it. `tower_cue` does the same by name, whenever a scene wants it.
    if (!client) {
        if (PlayerSeat ps; story_player_seat(ps)) {
            glm::vec3 v(0.0f);
            if (story_player_stands(v)) {
                const glm::vec3 a = ps.seat_pos;
                const int in = tower::car_of(T.cars, a);
                const bool came_in = in >= 0 && in != T.story_in;      // (shut ONCE as he comes in: a scene's cue may open them again while he is in it - he gets out at floor 33)
                T.story_in = in;
                for (size_t c = 0; c < T.cars.size(); ++c) {
                    const glm::vec3 d = a - T.cars[c].front();
                    if (std::abs(d.y) > 1.5f) continue;
                    if (in == int(c)) { if (came_in) tw_wish(T.leaves[c], 0); }
                    else if (glm::length(glm::vec2(d.x, d.z)) < 2.4f) tw_wish(T.leaves[c], 1);
                }
                if (!T.flat.empty()) { const float d = glm::distance(a, T.flat_mid); if (d < 1.8f) tw_wish(T.flat, 1); else if (d > 2.6f && d < 12.0f) tw_wish(T.flat, 0); }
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
                player_.position = c.mid + glm::vec3(0.0f, game::Player::kHalfExtents.y + 0.02f, 0.0f); player_.velocity = glm::vec3(0.0f); prev_player_position_ = player_.position;
                player_.yaw = 1.5708f;
                tower_lift_press(c.shaft, 0);
            }
        }
    }
    // (while a scene plays the player's body is its camera: no ride - the scene cuts from car to car itself, round 8)
    if (story_active()) { T.ride = tower::Ride{}; return; }
    // THE RIDE of this machine's player
    const int car = tower::car_of(T.cars, player_.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f));      // (his feet)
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
            player_.position = tower::hop(T.cars[size_t(car)], T.cars[size_t(to)], player_.position);
            player_.velocity = glm::vec3(0.0f);
            prev_player_position_ = player_.position;
            T.ride.car = to;
            if (log_on()) log::infof("[tower] arrived: shaft %d, stop %d - the player at (%.1f, %.1f, %.1f)", T.cars[size_t(to)].shaft, T.cars[size_t(to)].stop, double(player_.position.x), double(player_.position.y), double(player_.position.z));
            tower_lift_press(T.cars[size_t(to)].shaft, T.cars[size_t(to)].stop);
        }
    } else if (act == tower::Act::Press && car >= 0) {
        tower_lift_press(T.cars[size_t(car)].shaft, T.cars[size_t(car)].stop);
    }
}

}  // namespace vibe
