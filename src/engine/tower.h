#pragma once
// THE TOWER'S INSIDE (2026-12-13; docs/ARCHITECTURE.md "The tower's inside"): the lobby's lifts, floor 33, Ritler's
// apartment. The place is DATA - the package levels/city/places/tower, made by tools/tower/make_tower.py +
// tower_inside.py. This header is what code reads of it: its ANCHORS, its LIFTS, and the rule of a ride.
//
// ANCHORS: lines of tower.col, `anchor <name> <x> <y> <z> <yaw>`, in the place's frame (from its `at`; x east, y up,
// z south), yaw in radians, forward = (sin yaw, ., -cos yaw). The names (tests/test_tower.cpp holds each to the model):
//   lobby_door        on the plaza before the entrance, facing in      lobby_inside   inside the doors
//   lobby_desk        before the reception desk                         lobby_mail     before the mail wall
//   lobby_lift        before the story's lift (shaft 3) in the lobby    lobby_lift_b   before the other (shaft 2)
//   lift_car          inside that lift's car at the lobby               lift_car_b
//   floor_car         inside its car at floor 33                        floor_car_b
//   floor_lift        on floor 33's landing before the lift             floor_lift_b
//   corridor_1 .. 3   the way from the landing to the apartment's door
//   apartment_door    in the corridor before Ritler's door, facing it   apartment_inside   a step inside
//   apartment_spawn   where the player stands when this is home         apartment_window   at the glass, looking out
//   dining_entry, dining_lounge, dining_bar, dining_stage (foot of the steps) in the north wing
//   apartment_bed     beside the bed    apartment_desk   at the desk's chair    apartment_sofa   before the sofa
//
// THE LIFT. Each working shaft has TWO CARS that never move: one at the lobby, one at floor 33, the same plan
// kRise apart (tower.col: `lift <shaft> <stop> x y z`, a car's middle on its floor). Whoever stands in a car while
// its doors have shut is CARRIED: after kRideSeconds the game puts him at the same spot of the shaft's other car and
// that car's doors open. Each machine does this for its own player only (two players in one car both go; nothing new
// goes over the wire: the doors are the door system's, a player's place is his own). `step` below is the whole rule;
// levels/city/code/tower.cpp feeds it and does what it says.
//   A TRULY MOVING CAR would need what the engine does not have: a collider that moves and CARRIES - the level's
//   colliders are static boxes, platform_carry.h carries on vehicle bodies only -, for the player, for NPCs and for
//   bodies; a shaft 132 m high with landing doors per floor; the car's place shared between machines (a few bytes: a
//   protocol change). The two-car lift fakes none of that.
// No engine types: tests/test_tower.cpp.
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::tower {

inline constexpr const char* kId = "tower";
inline constexpr glm::vec3 kAt{ 1768.0f, 66.0f, 4096.0f };        // the plot's middle on the terrace (home.places `tower`)
inline constexpr int   kFloor = 33;                                 // the apartment's floor
inline constexpr float kRise = 132.0f;                              // floor 33's slab over the lobby's
inline constexpr float kFloorOver = 0.22f;                          // a finished floor over its slab
inline constexpr int   kStoryShaft = 3;                             // the lift the story rides (lobby_lift / lift_car / floor_car / floor_lift)
inline constexpr float kRideSeconds = 6.0f;                         // doors shut .. the other car
inline constexpr float kShutWait = 0.6f;                            // the doors must have stood shut this long before the car "leaves"
inline constexpr float kOpenWait = 0.8f;                            // arrived: a press at the doors after this long shut (and again)
inline constexpr float kDoorReach = 1.6f;                           // a leaf belongs to a car when its doorway's middle is this near the car's front

// Ground-floor continuation of the car park footpath. Stay to the
// east of reception until clear of its south corner, then approach B.
inline constexpr std::array<glm::vec3,5> kResidentWalk{{
    {-37.f,kFloorOver,0.f}, {-52.5f,kFloorOver,0.f}, {-53.5f,kFloorOver,1.f},
    {-53.5f,kFloorOver,8.f}, {-58.4f,kFloorOver,9.2f}
}};

struct Anchor {
    std::string name;
    glm::vec3 p{0.0f};
    float yaw = 0.0f;
    glm::vec2 fwd() const { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
};
struct Car {
    int shaft = 0, stop = 0;       // stop 0: the lobby, 1: floor 33
    glm::vec3 mid{0.0f};           // its middle, on its floor
    glm::vec3 front() const { return mid + glm::vec3(1.3f, 0.0f, 0.0f); }      // its doorway's middle (the doors face east)
};

inline void each_line(std::string_view text, const char* word, const auto& fn) {
    const size_t wl = std::char_traits<char>::length(word);
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string_view::npos) e = text.size();
        const std::string line(text.substr(at, e - at));
        at = e + 1;
        if (line.compare(0, wl, word) == 0 && line.size() > wl && line[wl] == ' ') fn(line);
    }
}
// Every `anchor` line of the sidecar's text, carried to `base` (the place's `at`).
inline std::vector<Anchor> parse_anchors(std::string_view text, glm::vec3 base) {
    std::vector<Anchor> out;
    each_line(text, "anchor", [&](const std::string& line) {
        char name[64] = {};
        Anchor a; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "anchor %63s %f %f %f %f", name, &x, &y, &z, &a.yaw) != 5) return;
        a.name = name; a.p = base + glm::vec3(x, y, z);
        out.push_back(std::move(a));
    });
    return out;
}
inline const Anchor* find(const std::vector<Anchor>& v, std::string_view name) {
    for (const Anchor& a : v) if (a.name == name) return &a;
    return nullptr;
}
// Every `lift` line: the cars.
inline std::vector<Car> parse_cars(std::string_view text, glm::vec3 base) {
    std::vector<Car> out;
    each_line(text, "lift", [&](const std::string& line) {
        Car c; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "lift %d %d %f %f %f", &c.shaft, &c.stop, &x, &y, &z) != 5) return;
        c.mid = base + glm::vec3(x, y, z);
        out.push_back(c);
    });
    return out;
}
// The car these feet stand in (-1: none): 2.5 m deep, 2.1 m wide, its floor a hand under or over the feet.
inline int car_of(const std::vector<Car>& cars, glm::vec3 feet) {
    for (size_t i = 0; i < cars.size(); ++i) {
        const glm::vec3 d = feet - cars[i].mid;
        if (std::abs(d.x) < 1.2f && std::abs(d.z) < 1.02f && d.y > -0.3f && d.y < 1.0f) return int(i);
    }
    return -1;
}
// The shaft's other car (-1: none).
inline int other_car(const std::vector<Car>& cars, int i) {
    if (i < 0 || size_t(i) >= cars.size()) return -1;
    for (size_t k = 0; k < cars.size(); ++k) if (int(k) != i && cars[k].shaft == cars[size_t(i)].shaft) return int(k);
    return -1;
}
// Where a rider at `feet` in car `from` stands in car `to`: the same spot.
inline glm::vec3 hop(const Car& from, const Car& to, glm::vec3 feet) { return feet + (to.mid - from.mid); }

// THE LIFTS' SIGNS AND BUTTONS (2026-12-13, "tower2"; tower.col `liftsign` / `liftbtn`, written by tower_inside.py).
// A sign is a floor indicator's face: over the landing doors (kind 0), over the car's doors inside (1), on the car's
// panel (2). A button: the call plate on a landing (kind 0: it opens that stop's doors) or one of the car's panel
// (1: `floor` the stop it asks for - its own stop opens the doors, the other shuts them and the car "leaves"; -1 a
// floor the lift does not serve). n: the way the face looks (x, z).
struct Sign {
    int shaft = 0, stop = 0, kind = 0;
    glm::vec3 c{0.0f};
    glm::vec2 n{1.0f, 0.0f};
    float w = 0.5f, h = 0.15f;
};
struct Button {
    int shaft = 0, stop = 0, kind = 0, floor = -1;
    glm::vec3 c{0.0f};
    glm::vec2 n{1.0f, 0.0f};
};
inline std::vector<Sign> parse_signs(std::string_view text, glm::vec3 base) {
    std::vector<Sign> out;
    each_line(text, "liftsign", [&](const std::string& line) {
        Sign s; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "liftsign %d %d %d %f %f %f %f %f %f %f", &s.shaft, &s.stop, &s.kind, &x, &y, &z, &s.n.x, &s.n.y, &s.w, &s.h) != 10) return;
        s.c = base + glm::vec3(x, y, z);
        out.push_back(s);
    });
    return out;
}
inline std::vector<Button> parse_buttons(std::string_view text, glm::vec3 base) {
    std::vector<Button> out;
    each_line(text, "liftbtn", [&](const std::string& line) {
        Button b; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "liftbtn %d %d %d %d %f %f %f %f %f", &b.shaft, &b.stop, &b.kind, &b.floor, &x, &y, &z, &b.n.x, &b.n.y) != 9) return;
        b.c = base + glm::vec3(x, y, z);
        out.push_back(b);
    });
    return out;
}
inline constexpr float kButtonReach = 1.6f;      // the eye this near a button's face ...
inline constexpr float kButtonAim = 0.09f;       // ... and its line of sight passing this near it (m)
// The button the eye looks at (-1: none): in front of its face, within reach, the line of sight passing it closer than
// kButtonAim - the nearest to the line wins. fwd: the eye's direction (unit).
inline int pick_button(const std::vector<Button>& v, glm::vec3 eye, glm::vec3 fwd) {
    int best = -1; float bd = kButtonAim;
    for (size_t i = 0; i < v.size(); ++i) {
        const glm::vec3 to = v[i].c - eye;
        const float along = glm::dot(to, fwd);
        if (along <= 0.05f || glm::length(to) > kButtonReach) continue;
        if (glm::dot(glm::vec2(-to.x, -to.z), v[i].n) <= 0.0f) continue;        // (behind its face)
        const float miss = glm::length(to - fwd * along);
        if (miss < bd) { bd = miss; best = int(i); }
    }
    return best;
}
// BUTTON ANCHORS (2026-12-13, agent "press"; tower.col `button <name> x y z nx ny nz`): a point on a lift button's face and
// the face's outward normal, for a scene's body to press with a finger (`act t press <name>`: engine/press_motion.h). The
// story's lift (kStoryShaft): lobby_call (the landing's call plate in the lobby), car_button_33 / car_button_L (the panel in
// its car at the lobby), floor_call (the landing's at floor 33), car33_button_L / car33_button_33 (the panel in its car
// there). Each sits on one of the `liftbtn` lines (button_of finds it: the light and what a press does are that button's).
struct ButtonAnchor {
    std::string name;
    glm::vec3 p{0.0f}, n{1.0f, 0.0f, 0.0f};
};
inline std::vector<ButtonAnchor> parse_button_anchors(std::string_view text, glm::vec3 base) {
    std::vector<ButtonAnchor> out;
    each_line(text, "button", [&](const std::string& line) {
        char name[64] = {};
        ButtonAnchor a; float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(line.c_str(), "button %63s %f %f %f %f %f %f", name, &x, &y, &z, &a.n.x, &a.n.y, &a.n.z) != 7) return;
        a.name = name; a.p = base + glm::vec3(x, y, z);
        a.n = glm::length(a.n) > 1e-4f ? glm::normalize(a.n) : glm::vec3(1.0f, 0.0f, 0.0f);
        out.push_back(std::move(a));
    });
    return out;
}
inline const ButtonAnchor* find_button(const std::vector<ButtonAnchor>& v, std::string_view name) {
    for (const ButtonAnchor& a : v) if (a.name == name) return &a;
    return nullptr;
}
// The `liftbtn` an anchor is on (-1: none within 2 cm).
inline int button_of(const std::vector<Button>& v, glm::vec3 p) {
    int best = -1; float bd = 0.02f;
    for (size_t i = 0; i < v.size(); ++i) if (const float d = glm::distance(v[i].c, p); d < bd) { bd = d; best = int(i); }
    return best;
}
// Where to stand to press it with the right hand: `out` in front of the face, a little to the button's left (seen from
// the body), facing it. yaw: radians, forward = (sin, ., -cos). Feet at `floor_y`.
inline glm::vec3 press_spot(const ButtonAnchor& a, float floor_y, float& yaw, float out = 0.42f, float aside = 0.22f) {
    const glm::vec2 n = glm::length(glm::vec2(a.n.x, a.n.z)) > 1e-4f ? glm::normalize(glm::vec2(a.n.x, a.n.z)) : glm::vec2(1.0f, 0.0f);
    const glm::vec2 fwd = -n, right(-fwd.y, fwd.x);              // (forward (fx, fz): his right is (-fz, fx))
    yaw = std::atan2(fwd.x, -fwd.y);
    const glm::vec2 q = glm::vec2(a.p.x, a.p.z) + n * out - right * aside;
    return glm::vec3(q.x, floor_y, q.y);
}
// A BUTTON'S LIGHT: lit at the press (the fingertip's contact, or E); a landing call goes out when its stop's doors stand
// open (the lift has come - at once if they were open), a car's floor button when the ride it started is over (seen
// riding, then not), or after kLampMax if no ride came.
inline constexpr float kLampMax = 20.0f;
struct Lamp {
    bool on = false, rode = false;
    float t = 0.0f;
};
inline void lamp_press(Lamp& l) { l = Lamp{}; l.on = true; }
// call: a landing's call button; open: its stop's doors stand open; riding: the shaft's ride (this machine's or a scene's) goes on.
inline void lamp_step(Lamp& l, bool call, bool open, bool riding, float dt) {
    if (!l.on) return;
    l.t += dt;
    if (call) { if (open) l = Lamp{}; }
    else { if (riding) l.rode = true; else if (l.rode) l = Lamp{}; }
    if (l.t > kLampMax) l = Lamp{};
}

// A SCENE'S CUED DOOR (2026-12-14, "press2"). The scene's actor is a cue by himself (levels/city/code/tower.cpp: a door opens as he
// comes near and shuts as he is past it); a cue BY NAME (tower_cue, `act t door <name> open|close`) must not be undone by
// that the next frame (the intro's flat door, cued open at 91.4 with him 3 m off, was shut again at once - he walked into
// it and it opened 1.1 s late). A cued OPEN holds until he has passed through - come within `near_r`, then gone beyond
// `far_r` - or a cued close; a cued CLOSE holds until a cued open, or until he, having been beyond `far_r`, comes within
// `near_r` again. Without a cue the nearness rule stands (prox: 1 open, 0 shut, -1 nothing). Returns the wish.
struct DoorCue { int want = -1; bool came = false, gone = false; };
inline void door_cue(DoorCue& c, bool open) { c = DoorCue{}; c.want = open ? 1 : 0; }
inline int door_rule(DoorCue& c, float d, float near_r, float far_r, int prox) {
    if (c.want == 1) {
        if (d < near_r) c.came = true;
        if (c.came && d > far_r) { c = DoorCue{}; return prox; }
        return 1;
    }
    if (c.want == 0) {
        if (d > far_r) c.gone = true;
        if (c.gone && d < near_r) { c = DoorCue{}; return prox; }
        return 0;
    }
    return prox;
}

// THE FLOOR AN INDICATOR SHOWS during a ride of kRideSeconds from `from_floor` to `to_floor`: still for the first and
// last second (the car starts and stops), the floors counted evenly between - a car at about 7 m/s.
// (2026-12-14, "press2") A RIDE OF ANY LENGTH (`len`: a scene's cut to the other car comes when the scene says - the intro's
// is 2.6 s): the still ends are a sixth of it (1 s of the 6 s ride), the counting scaled to fit between, so the indicator
// shows the target floor when the car arrives, however long the ride.
inline float ride_hold(float len) { return std::min(1.0f, len / 6.0f); }
inline int ride_floor(int from_floor, int to_floor, float t, float len = kRideSeconds) {
    len = std::max(len, 0.05f);
    const float h = ride_hold(len);
    const float k = std::clamp((t - h) / std::max(len - 2.0f * h, 1e-3f), 0.0f, 1.0f);
    return from_floor + int(std::lround(float(to_floor - from_floor) * k));
}
// A floor's text on a two-digit indicator: the lobby "L", else the number.
inline void floor_text(int floor, char out[3]) {
    out[2] = 0;
    if (floor <= 0) { out[0] = ' '; out[1] = 'L'; return; }
    floor = std::min(floor, 99);
    out[0] = floor >= 10 ? char('0' + floor / 10) : ' ';
    out[1] = char('0' + floor % 10);
}
// Which of the seven segments (bit 0 = a, the top, clockwise to f, g the middle) light a character: digits, 'L', ' '.
inline int seven_segments(char c) {
    static const int kDigit[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
    if (c >= '0' && c <= '9') return kDigit[c - '0'];
    if (c == 'L') return 0x38;
    return 0;
}

// ONE RIDER'S RIDE (each machine: its own player).
struct Ride {
    enum Phase : int { Out = 0, In = 1, Riding = 2, Arrived = 3 };
    int   phase = Out;
    int   car = -1;         // the car he is in (Riding: the one he left from)
    bool  armed = false;    // he has seen this car's doors open while in it: when they shut, it leaves
    float t = 0.0f;
};
enum class Act : int { None = 0, Hop = 1, Press = 2 };      // Hop: put him in the other car now; Press: the key at this car's doors
// car: the car his feet are in now (-1 none); doors: how far that car's doors stand open (0 shut .. 1, the widest leaf).
inline Act step(Ride& r, int car, float doors, float dt) {
    if (r.phase == Ride::Riding) {                       // (a ride goes on whatever he does: he is in a shut car)
        r.t += dt;
        if (r.t < kRideSeconds) return Act::None;
        if (car != r.car) { r = Ride{}; return Act::None; }      // (he got out all the same - a door forced, a fall: no hop)
        r.phase = Ride::Arrived; r.t = 0.0f; r.armed = false;
        return Act::Hop;
    }
    if (car < 0) { r = Ride{}; return Act::None; }
    if (r.phase == Ride::Out || (r.phase == Ride::In && car != r.car)) { r.phase = Ride::In; r.car = car; r.armed = doors > 0.5f; r.t = 0.0f; return Act::None; }
    if (r.phase == Ride::Arrived) {
        r.car = car;
        if (doors > 0.5f) { r.phase = Ride::In; r.armed = true; r.t = 0.0f; return Act::None; }
        r.t += dt;
        if (doors <= 0.02f && r.t >= kOpenWait) { r.t = 0.0f; return Act::Press; }
        return Act::None;
    }
    // In: wait for the doors to have opened once, then to stand shut
    if (doors > 0.5f) { r.armed = true; r.t = 0.0f; return Act::None; }
    if (!r.armed || doors > 0.02f) { r.t = 0.0f; return Act::None; }
    r.t += dt;
    if (r.t >= kShutWait) { r.phase = Ride::Riding; r.t = 0.0f; }
    return Act::None;
}

}  // namespace vibe::tower
