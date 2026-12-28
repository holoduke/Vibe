#pragma once
// STORY SCENES: THE CUTSCENE SEQUENCER (2026-12-10; the engine side is levels/city/code/story.cpp, the rules are in
// docs/ARCHITECTURE.md "Story and cutscenes"). A scene is a plain-text timeline (levels/city/story/<name>.seq) of timed
// events: camera shots from keyframes, letterbox, fades, text cards, music and sounds, the light and the weather, and
// actors that act on cue. This header holds the file's grammar and every rule that can be stated without the engine:
// the parse, where the camera is at a time, what a card's / a fade's / the letterbox's level is, where an actor on
// rails is, the lizard's pose. No engine types; tests/test_story.cpp [story].
//
// THE SCENE'S FRAME: `anchor x z heading` puts the scene somewhere in the world (heading: degrees, the forward
// direction's yaw - yaw 0 looks along -z, 90 along +x, as the player's). Every place in the file is then
// "right up forward" in metres in that frame, and UP IS ABOVE THE GROUND as drawn at that spot - a scene moved to
// another stretch of road is one line. A place may also be `@actor r u f`: in the actor's own frame at that moment
// (up from the actor's origin) - a camera that follows the bus, a focus on the lizard.
//
// GRAMMAR (one statement per line; # starts a comment; times in seconds from the scene's start):
//   scene <name>                       length <seconds>                anchor <x> <z> <heading deg>
//   env hour <h> sun <elev deg> <azimuth deg from the anchor's forward, + to the right> clouds <0..1> haze <k> dry
//   env at <t> hour .. [sun ..] [clouds ..] [haze ..] [dry] [rain <0..1>] [exposure <EV>]   (2026-12-13, part 2) the light and weather FROM t on
//                                      (a flashback's night and rain, and back: env_now); `rain`: it rains that hard under a closed
//                                      deck and the ground is wet; without `sun` the clock's own sun or moon of that hour;
//                                      `exposure`: the lens's compensation while it is in force (else `look exposure`)
//   lightning <t>                      a strike at t: the sky's flash and a bolt far ahead of the lens (its thunder is a `sound`)
//   handover <place> [yaw <deg>]       where the player stands when the scene is over (default: where he was)
//   look <key> <value> ...             the camera profile: motion_blur, flare, glare, grain, vignette, shafts, bloom,
//                                      exposure (EV), dust (the bus's dust x), fill, key, sun_disc, fog (x), mist (the low
//                                      mist on water and land, 0..3), fog_falloff (1/m)
//   letterbox <t> <aspect | off> [<fade s>]
//   fade <t> <seconds> <black|white|r,g,b> <in|out|flash>    in: from the colour; out: to it; flash: up and back
//   card <t0> <t1> <fade s> [typed <chars/s>] <text ...>  a title card, bottom left above the lower bar; `typed`: it
//                                      appears as if typed - letter by letter behind a cursor, an uneven hand
//                                      (typed_times), a key's click each (the engine: levels/city/story/keys/)
//   shot <t> [handheld <amount>] [smooth] [back <k> <az> <elev>] [key <k>] [fill <k>] [grade <temp> <sat> <split>]     a cut; the keys that follow belong to it. back: this
//                                      shot's own second low light on the stone (strength, where it stands: degrees from the
//                                      anchor's forward + to the right, degrees over the horizon): the subject's long shadow
//                                      key / fill: the key's / the fill's strength in this shot (instead of `look key` / `look fill`)
//                                      (a `focus ` key followed by a `focus ` key: the focus is pulled from a to b between them)
//     key <t> pos <place> look <place> [mm <focal length>] [focus <metres | @actor>] [fstop <N>]
//   music <t> <file> [vol <v>] [fade <s>]                music_stop <t> [fade <s>]
//   music_vol <t> <v> [fade <s>]       the music's volume from t on, eased over s seconds (under a voice-over)
//   duck <t> <g> [fade <s>]            the WHOLE MIX x g from t on, eased over s seconds (round 4: under a voice-over the
//                                      world - the bus's engine, the rain - is too loud; the scene's own sounds are then
//                                      given 1 / g louder by their `vol`, so only the world goes down); 1 again at the end
//   sound <t> <file> [at <place> | follow @actor] [vol <v>] [ref <m>] [loop] [until <t>]   (follow: a moving source, Doppler;
//                                      ref: a placed sound's reference distance - larger carries further)| follow @actor] [vol <v>] [loop] [until <t>]   (follow: a moving source, Doppler)
//   actor <name> <kind> [at <place>] [yaw <deg>] [path <place> <place> ... ] [speed <m/s>] [start <t>] [look <n>]
//         [road <id> <lane m> <from m> <to m> [by <actor>]] [outfit <name>] [gaze <yaw deg> <pitch deg>] [level <y>]
//                                              (on rails along a road of the network: its centre line from chainage
//                                               `from` to `to`, `lane` metres right of it in the way it goes; `by <actor>`: the two
//                                               chainages count from the road's point nearest that actor - a place's own road
//                                               without knowing its metres. `level <y>`: the actor's origin at that height of the
//                                               world instead of on the ground - a `mark` on a place's slab)
//     more kinds (2026-12-13, part 2): `mark` - nothing drawn, a fixed frame for places (`@tower r u f`: with yaw 0 right is east,
//     forward north); `car` - a parked saloon; `tag` - identity tags on their chain, lying on the ground. A bus that has not started yet
//     (before `start`) is not in the scene, as one past its rails' end.
//     kinds: bus (on rails: path or road), lizard, stone, and two SEATED PEOPLE (2026-12-11, the bus interior): `player`
//     (the player's own body, his model and outfit - Ritler) and `passenger` (a person of the NPC world's, `look` its
//     appearance byte: npc::View::look). A seated one's `at` is its SEAT POINT (where the pelvis rests; ` r u f` rides
//     with the bus, its tilt included) and `yaw` is relative to that frame (the bus's heading, or the scene's).
//     `outfit <name>` (2026-12-11, agent uniform; the `player`): the outfit of his identity he wears in the scene - by the
//     .outfits file's name ("uniform": Ritler's field uniform with his name tape); "own" his first. `gaze <yaw> <pitch>`: his
//     head held turned from the start - degrees from his seat's way (+ yaw to his right, + pitch up), shared by the chest,
//     neck, head and eyes (CharacterAnimator's held look); see `act .. gaze` for a turn on cue.
//     act <t> <what> [<numbers>]       the lizard: head <deg> <s> | tongue | walk <m> <s> | dart <turn deg> <m> |
//                                      at <place> [yaw <deg>] | peek <m> <s> | bob <n> <s> (push-ups)
//                                      the player: gaze <yaw deg> <pitch deg> [<s>] - the head turns there over s seconds
//                                      (default kGazeBlend), eased in and out, and holds | gaze off [<s>] - back to the clip's own
//                                      | seat <place> [yaw <deg>] - from t he sits there | stand <place> [yaw <deg>] - from t he
//                                      STANDS there, his feet at the place | walk <m> <s> [moving] - he walks that far ahead in s seconds
//                                      (`moving`: already at his pace at t - a cut on the move; only the stop eased)
//                                      a passenger: lie <place> [yaw <deg>] - from t on the ground there, on the back and still, the feet
//                                      toward the yaw | scared - from t frightened (npc::Mood::Flee's faces) (both 2026-12-26)
//                                      a bus: speed <m/s> [<s>] - its speed changes to that over s seconds (0 stops it: rail_run)
//                                      | doors <0|1> - its doors shut / open
//                                      | dust <k> - the dust in its wake x k from t on (0: none - on a clean road)
//                                      any actor (round 8, a place's doors): lift <shaft> <stop> - the key at that lift stop's doors
//                                      | door <name> open|close - a place's door by its name (the tower's: place_cues)
//   end <t>                            the scene hands over at t (default: length)
//   clear package <id> [cars] [people] while the scene plays, that place package's parked cars are not drawn and not solid,
//                                      and the NPC world's people and cars on its plot are hidden; back when it ends
//   clear box <x> <y> <z> <hx> <hy> <hz> [cars] [people]
//                                      the same for a box in the WORLD (home coordinates: its middle, its half sizes) -
//                                      whatever package's parked cars stand in it. `cars` / `people`: only those
//                                      (neither: both). engine/scene_clear.h says what each means.
// A place is three numbers or `@actor r u f`. Unknown words are errors with their line (Seq::errors).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::game::story {

struct Place {
    int actor = -1;                   // -1: the scene's frame; else an actor's index (its frame at the time)
    std::string actor_name;           // (resolved to `actor` after the parse)
    glm::vec3 p{0.0f};                // right, up, forward (metres)
};

struct CamKey {
    float t = 0.0f;
    Place pos, look;
    float mm = 35.0f;                 // focal length, full-frame equivalent (36 mm wide picture)
    float focus = -1.0f;              // metres; < 0: the distance to `look` (or to focus_actor)
    int focus_actor = -1; std::string focus_name;
    float fstop = 0.0f;               // 0: everything sharp
    float roll = 0.0f;                // degrees, the picture turned about the lens's axis (`roll <deg>`: a camera that falls over)
};

struct Shot {
    float t = 0.0f;
    float handheld = 0.0f;
    bool smooth = false;              // the move eases in at its first key and out at its last
    float back = 0.0f, back_az = 0.0f, back_el = 10.0f;      // this shot's back light on the stone: strength, where it stands (degrees from the anchor's forward, + to the right; over the horizon)
    float key = -1.0f;                // >= 0: the key's strength (`look key`) in this shot
    float fill = -1.0f;               // >= 0: the fill's strength (`look fill`) in this shot
    bool has_grade = false;           // (round 15) `grade <temperature> <saturation> <split tone>`: this shot's colour grade
    float grade_temp = 0.0f, grade_sat = 1.0f, grade_split = 0.0f;      // (temperature -1 cool .. +1 warm; saturation x; split tone 0 .. 1: cool shadows, warm highlights)
    std::vector<CamKey> keys;
};

struct Card { float t0 = 0, t1 = 0, fade = 1; std::string text; float cps = 0; };      // cps > 0: typed
struct Fade { float t = 0, dur = 1; glm::vec3 col{0.0f}; int mode = 0; };       // mode 0 in, 1 out, 2 flash
struct Letterbox { float t = 0; float aspect = 0; float fade = 0; };            // aspect 0: off
struct Cue {
    float t = 0; int kind = 0;        // 0 music, 1 music_stop, 2 sound, 3 music_vol, 4 duck (vol: the mix's gain)
    std::string file; float vol = 1, fade = 0, until = -1, ref = 0; bool loop = false;      // (ref > 0: a placed sound's own reference distance, metres)
    bool positional = false; Place at; int follow = -1; std::string follow_name;
};
struct Act { float t = 0; std::string what; float a = 0, b = 0; Place at; bool has_at = false; float yaw = 0; bool has_yaw = false;
             float c = -1.0f; bool off = false; int n = 0; std::string word; };      // (n: how many numbers the line gave)      // (gaze: a yaw, b pitch, c the blend's seconds (< 0: kGazeBlend); off: the look let go)
struct Actor {
    std::string name, kind;
    Place at; float yaw = 0;          // degrees in the scene's frame
    std::vector<Place> path; float speed = 0, start = 0;
    std::string road; float road_lane = 0, road_s0 = 0, road_s1 = 0;     // on rails along a road (instead of path)
    std::string road_by;                                                // ... its chainages counted from the road's point nearest this actor ("" the road's own metres)
    bool has_level = false; float level = 0;                            // its origin at this height of the world (not on the ground)
    int look = -1;                                                      // a passenger: its appearance (npc::View::look); -1 the scene's choice
    std::string outfit;                                                 // the player: the outfit he wears in the scene ("" his own as he is)
    bool has_gaze = false; float gaze_yaw = 0, gaze_pitch = 0;          // the player: his head held turned from the start (degrees)
    int cast = -1, cast_n = 0;        // `cast woman|man <n>`: a passenger who is the n-th woman or man of that dress, always the same one
    std::vector<Act> acts;
};
struct Env { float hour = -1, sun_elev = -100, sun_az = 0, clouds = -1, haze = -1; bool dry = false; float rain = 0; float t = 0; float exposure = -100; };      // (t: an `env at`'s time)
struct LookKV { std::string key; float v = 0; };

// `clear`: what a scene keeps out of its picture while it plays (engine/scene_clear.h). package "": the box c +- h, in the world.
struct Clear { std::string package; glm::vec3 c{0.0f}, h{0.0f}; bool cars = true, people = true; };

struct Seq {
    std::string name;
    float length = 0, end = -1;
    float ax = 0, az = 0, heading = 0;          // the anchor
    Env env;
    std::vector<Env> envs;                      // `env at <t>`: the light and weather from t on, in time order
    std::vector<float> lightning;               // strikes (seconds)
    std::vector<Clear> clears;                  // `clear`: what is kept out of the picture while the scene plays (engine/scene_clear.h)
    bool has_handover = false; Place handover; float handover_yaw = 0;      // where the player stands after the scene
    std::vector<LookKV> look;
    std::vector<Letterbox> boxes;
    std::vector<Fade> fades;
    std::vector<Card> cards;
    std::vector<Shot> shots;
    std::vector<Cue> cues;
    std::vector<Actor> actors;
    std::vector<std::string> errors;
    float end_t() const { return end >= 0 ? end : length; }
    int actor(const std::string& n) const {
        for (size_t i = 0; i < actors.size(); ++i) if (actors[i].name == n) return int(i);
        return -1;
    }
    float look_v(const char* k, float def) const {
        for (const auto& l : look) if (l.key == k) return l.v;
        return def;
    }
};

// ---- the parse ------------------------------------------------------------------------------------------------
namespace detail {
inline bool num(const std::string& s, float& v) {
    if (s.empty()) return false;
    char* e = nullptr;
    v = std::strtof(s.c_str(), &e);
    return e && *e == 0;
}
// A place from the words at i: "@name r u f" or "r u f". Moves i past it.
inline bool place(const std::vector<std::string>& w, size_t& i, Place& out) {
    Place p;
    if (i < w.size() && !w[i].empty() && w[i][0] == '@') { p.actor_name = w[i].substr(1); ++i; }
    if (i + 3 > w.size()) return false;
    if (!num(w[i], p.p.x) || !num(w[i + 1], p.p.y) || !num(w[i + 2], p.p.z)) return false;
    i += 3; out = p; return true;
}
inline glm::vec3 colour(const std::string& s) {
    if (s == "white") return glm::vec3(1.0f);
    if (s == "black") return glm::vec3(0.0f);
    glm::vec3 c(0.0f); std::sscanf(s.c_str(), "%f,%f,%f", &c.x, &c.y, &c.z);
    return c;
}
}  // namespace detail

inline Seq parse(const std::string& text) {
    using detail::num; using detail::place;
    Seq S;
    std::istringstream in(text);
    std::string line;
    int ln = 0;
    auto err = [&](const std::string& m) { S.errors.push_back("line " + std::to_string(ln) + ": " + m); };
    while (std::getline(in, line)) {
        ++ln;
        if (auto h = line.find('#'); h != std::string::npos) line.resize(h);
        std::istringstream ls(line);
        std::vector<std::string> w; std::string t;
        while (ls >> t) w.push_back(t);
        if (w.empty()) continue;
        const std::string& k = w[0];
        float a = 0, b = 0, c = 0;
        if (k == "scene" && w.size() >= 2) S.name = w[1];
        else if (k == "length" && w.size() >= 2 && num(w[1], a)) S.length = a;
        else if (k == "end" && w.size() >= 2 && num(w[1], a)) S.end = a;
        else if (k == "anchor" && w.size() >= 4 && num(w[1], a) && num(w[2], b) && num(w[3], c)) { S.ax = a; S.az = b; S.heading = c; }
        else if (k == "env") {
            // (`env at <t> ..`: from t on - a whole setting of its own, not laid over the scene's first)
            Env timed; size_t i = 1;
            const bool at = w.size() >= 3 && w[1] == "at";
            if (at) { if (!num(w[2], timed.t)) { err("env at: needs a time"); continue; } i = 3; }
            Env& E = at ? timed : S.env;
            for (; i < w.size(); ++i) {
                if (w[i] == "hour" && i + 1 < w.size() && num(w[i + 1], a)) { E.hour = a; ++i; }
                else if (w[i] == "sun" && i + 2 < w.size() && num(w[i + 1], a) && num(w[i + 2], b)) { E.sun_elev = a; E.sun_az = b; i += 2; }
                else if (w[i] == "clouds" && i + 1 < w.size() && num(w[i + 1], a)) { E.clouds = a; ++i; }
                else if (w[i] == "haze" && i + 1 < w.size() && num(w[i + 1], a)) { E.haze = a; ++i; }
                else if (w[i] == "rain" && i + 1 < w.size() && num(w[i + 1], a)) { E.rain = std::clamp(a, 0.0f, 1.0f); ++i; }
                else if (w[i] == "exposure" && i + 1 < w.size() && num(w[i + 1], a)) { E.exposure = a; ++i; }
                else if (w[i] == "dry") E.dry = true;
                else err("env: unknown '" + w[i] + "'");
            }
            if (at) S.envs.push_back(timed);
        } else if (k == "lightning" && w.size() >= 2 && num(w[1], a)) S.lightning.push_back(a);
        else if (k == "clear") {      // clear package <id> [cars] [people] | clear box <x> <y> <z> <hx> <hy> <hz> [cars] [people]
            Clear C; size_t i = 0;
            if (w.size() >= 3 && w[1] == "package") { C.package = w[2]; i = 3; }
            else if (w.size() >= 8 && w[1] == "box" && num(w[2], C.c.x) && num(w[3], C.c.y) && num(w[4], C.c.z) && num(w[5], C.h.x) && num(w[6], C.h.y) && num(w[7], C.h.z)
                     && C.h.x > 0.0f && C.h.y > 0.0f && C.h.z > 0.0f) i = 8;
            if (i == 0) err("clear package <id> [cars] [people] | clear box <x> <y> <z> <hx> <hy> <hz> [cars] [people]");
            else {
                bool cars = false, people = false, ok = true;
                for (; i < w.size(); ++i) { if (w[i] == "cars") cars = true; else if (w[i] == "people") people = true; else { err("clear: unknown '" + w[i] + "'"); ok = false; } }
                if (cars || people) { C.cars = cars; C.people = people; }
                if (ok) S.clears.push_back(C);
            }
        }
        else if (k == "handover") {
            size_t i = 1;
            if (!place(w, i, S.handover)) { err("handover: needs a place"); continue; }
            S.has_handover = true;
            if (i + 1 < w.size() && w[i] == "yaw") num(w[i + 1], S.handover_yaw);
        } else if (k == "look") {
            for (size_t i = 1; i + 1 < w.size(); i += 2) {
                if (!num(w[i + 1], a)) { err("look: " + w[i] + " needs a number"); break; }
                S.look.push_back({ w[i], a });
            }
        } else if (k == "letterbox" && w.size() >= 3 && num(w[1], a)) {
            Letterbox L; L.t = a;
            if (w[2] != "off" && !num(w[2], L.aspect)) { err("letterbox: aspect or off"); continue; }
            if (w.size() >= 4) num(w[3], L.fade);
            S.boxes.push_back(L);
        } else if (k == "fade" && w.size() >= 5 && num(w[1], a) && num(w[2], b)) {
            Fade F; F.t = a; F.dur = std::max(b, 1e-3f); F.col = detail::colour(w[3]);
            F.mode = w[4] == "in" ? 0 : w[4] == "out" ? 1 : w[4] == "flash" ? 2 : -1;
            if (F.mode < 0) { err("fade: in, out or flash"); continue; }
            S.fades.push_back(F);
        } else if (k == "card" && w.size() >= 5 && num(w[1], a) && num(w[2], b) && num(w[3], c)) {
            Card C; C.t0 = a; C.t1 = b; C.fade = c;
            size_t i0 = 4;
            if (w.size() >= 7 && w[4] == "typed") {
                if (!num(w[5], C.cps) || C.cps <= 0.0f) { err("card: typed <chars per second>"); continue; }
                i0 = 6;
            }
            for (size_t i = i0; i < w.size(); ++i) C.text += (i > i0 ? " " : "") + w[i];
            S.cards.push_back(C);
        } else if (k == "shot" && w.size() >= 2 && num(w[1], a)) {
            Shot H; H.t = a;
            for (size_t i = 2; i < w.size(); ++i) {
                if (w[i] == "handheld" && i + 1 < w.size() && num(w[i + 1], b)) { H.handheld = b; ++i; }
                else if (w[i] == "smooth") H.smooth = true;
                else if (w[i] == "back" && i + 3 < w.size() && num(w[i + 1], b) && num(w[i + 2], H.back_az) && num(w[i + 3], H.back_el)) { H.back = b; i += 3; }
                else if (w[i] == "key" && i + 1 < w.size() && num(w[i + 1], b) && b >= 0.0f) { H.key = b; ++i; }
                else if (w[i] == "fill" && i + 1 < w.size() && num(w[i + 1], b) && b >= 0.0f) { H.fill = b; ++i; }
                else if (w[i] == "grade" && i + 3 < w.size() && num(w[i + 1], H.grade_temp) && num(w[i + 2], H.grade_sat) && num(w[i + 3], H.grade_split)) {
                    H.has_grade = H.grade_temp >= -1.0f && H.grade_temp <= 1.0f && H.grade_sat >= 0.0f && H.grade_sat <= 2.0f && H.grade_split >= 0.0f && H.grade_split <= 1.0f;
                    if (!H.has_grade) err("shot grade: <temperature -1..1> <saturation 0..2> <split tone 0..1>");
                    i += 3;
                }
                else err("shot: unknown '" + w[i] + "'");
            }
            S.shots.push_back(H);
        } else if (k == "key" && w.size() >= 2 && num(w[1], a)) {
            if (S.shots.empty()) { err("key before any shot"); continue; }
            CamKey K; K.t = a;
            bool ok = true, has_pos = false, has_look = false;
            for (size_t i = 2; i < w.size() && ok;) {
                const std::string& x = w[i++];
                if (x == "pos") { ok = place(w, i, K.pos); has_pos = true; }
                else if (x == "look") { ok = place(w, i, K.look); has_look = true; }
                else if (x == "mm" && i < w.size()) ok = num(w[i++], K.mm);
                else if (x == "fstop" && i < w.size()) ok = num(w[i++], K.fstop);
                else if (x == "roll" && i < w.size()) ok = num(w[i++], K.roll);
                else if (x == "focus" && i < w.size()) {
                    if (!w[i].empty() && w[i][0] == '@') K.focus_name = w[i++].substr(1);
                    else ok = num(w[i++], K.focus);
                } else ok = false;
            }
            if (!ok || !has_pos || !has_look) { err("key: needs pos <place> look <place> [mm N] [focus F] [fstop N] [roll deg]"); continue; }
            S.shots.back().keys.push_back(K);
        } else if (k == "music" && w.size() >= 3 && num(w[1], a)) {
            Cue Q; Q.t = a; Q.kind = 0; Q.file = w[2];
            for (size_t i = 3; i + 1 < w.size(); i += 2) {
                if (w[i] == "vol") num(w[i + 1], Q.vol); else if (w[i] == "fade") num(w[i + 1], Q.fade); else err("music: unknown '" + w[i] + "'");
            }
            S.cues.push_back(Q);
        } else if (k == "music_stop" && w.size() >= 2 && num(w[1], a)) {
            Cue Q; Q.t = a; Q.kind = 1;
            if (w.size() >= 4 && w[2] == "fade") num(w[3], Q.fade);
            S.cues.push_back(Q);
        } else if ((k == "music_vol" || k == "duck") && w.size() >= 3 && num(w[1], a) && num(w[2], b)) {
            Cue Q; Q.t = a; Q.kind = k == "duck" ? 4 : 3; Q.vol = k == "duck" ? std::clamp(b, 0.05f, 1.0f) : b;
            if (w.size() >= 5 && w[3] == "fade") num(w[4], Q.fade);
            S.cues.push_back(Q);
        } else if (k == "sound" && w.size() >= 3 && num(w[1], a)) {
            Cue Q; Q.t = a; Q.kind = 2; Q.file = w[2];
            bool ok = true;
            for (size_t i = 3; i < w.size() && ok;) {
                const std::string& x = w[i++];
                if (x == "at") { ok = place(w, i, Q.at); Q.positional = true; }
                else if (x == "follow" && i < w.size() && w[i][0] == '@') { Q.follow_name = w[i++].substr(1); Q.positional = true; }
                else if (x == "vol" && i < w.size()) ok = num(w[i++], Q.vol);
                else if (x == "until" && i < w.size()) ok = num(w[i++], Q.until);
                else if (x == "ref" && i < w.size()) ok = num(w[i++], Q.ref) && Q.ref > 0.0f;
                else if (x == "loop") Q.loop = true;
                else ok = false;
            }
            if (!ok) { err("sound: <t> <file> [at <place> | follow @actor] [vol v] [ref m] [loop] [until t]"); continue; }
            S.cues.push_back(Q);
        } else if (k == "actor" && w.size() >= 3) {
            Actor A; A.name = w[1]; A.kind = w[2];
            bool ok = true;
            for (size_t i = 3; i < w.size() && ok;) {
                const std::string& x = w[i++];
                if (x == "at") ok = place(w, i, A.at);
                else if (x == "yaw" && i < w.size()) ok = num(w[i++], A.yaw);
                else if (x == "speed" && i < w.size()) ok = num(w[i++], A.speed);
                else if (x == "start" && i < w.size()) ok = num(w[i++], A.start);
                else if (x == "look" && i < w.size()) { float v = 0; ok = num(w[i++], v) && v >= 0.0f && v < 256.0f; A.look = int(v); }
                else if (x == "outfit" && i < w.size()) A.outfit = w[i++];
                else if (x == "cast" && i + 1 < w.size() && (w[i] == "woman" || w[i] == "man")) { A.cast = w[i] == "woman" ? 1 : 0; float n = 0; ok = num(w[i + 1], n) && n >= 0.0f; A.cast_n = int(n); i += 2; }
                else if (x == "gaze" && i + 2 <= w.size()) { ok = num(w[i], A.gaze_yaw) && num(w[i + 1], A.gaze_pitch); A.has_gaze = ok; i += 2; }
                else if (x == "road" && i + 4 <= w.size()) {
                    A.road = w[i]; ok = num(w[i + 1], A.road_lane) && num(w[i + 2], A.road_s0) && num(w[i + 3], A.road_s1); i += 4;
                    if (ok && i + 1 < w.size() && w[i] == "by") { A.road_by = w[i + 1]; i += 2; }
                }
                else if (x == "level" && i < w.size()) { ok = num(w[i++], A.level); A.has_level = ok; }
                else if (x == "path") {
                    Place p;
                    while (i < w.size() && w[i] != "speed" && w[i] != "start" && w[i] != "yaw" && w[i] != "at" && w[i] != "road" && w[i] != "look"
                           && w[i] != "outfit" && w[i] != "gaze" && w[i] != "level") {
                        if (!place(w, i, p)) { ok = false; break; }
                        A.path.push_back(p);
                    }
                } else ok = false;
            }
            if (!ok) { err("actor: <name> <kind> [at <place>] [yaw deg] [path <place>...] [road id lane from to [by actor]] [speed m/s] [start t] [look n] [cast woman|man n] [outfit name] [gaze yaw pitch] [level y]"); continue; }
            S.actors.push_back(A);
        } else if (k == "act" && w.size() >= 3 && num(w[1], a)) {
            if (S.actors.empty()) { err("act before any actor"); continue; }
            Act X; X.t = a; X.what = w[2];
            size_t i = 3;
            if (X.what == "at" || X.what == "seat" || X.what == "lie" || X.what == "stand" || X.what == "step_out" || X.what == "put_down" || X.what == "take") {
                if (X.what == "take") { if (i >= w.size()) { err("act take: <clip> <place> [yaw <deg>] <s>"); continue; } X.word = w[i++]; }
                if (!place(w, i, X.at)) { err("act " + X.what + ": needs a place"); continue; }
                X.has_at = true;
                if (i + 1 < w.size() && w[i] == "yaw" && num(w[i + 1], X.yaw)) X.has_yaw = true;
                // (step_out <place> [yaw <deg>] [<s>]: its seconds - "scenewalk")
                if (const size_t j = X.has_yaw ? i + 2 : i; (X.what == "step_out" || X.what == "put_down" || X.what == "take") && j < w.size() && num(w[j], X.a)) X.n = 1;
                if (X.what == "take" && (X.n < 1 || X.a < 0.1f)) { err("act take: <clip> <place> [yaw <deg>] <s>"); continue; }
            } else if (X.what == "carry") {          // (carry duffel: the bag in his right hand - agent "duffel", carry_at below)
                // (duffel4: [left|right] - the hand, right when not said; X.a 1 right, 0 left)
                const bool hand_ok = i + 1 == w.size() || (i + 2 == w.size() && (w[i + 1] == "left" || w[i + 1] == "right"));
                if (i >= w.size() || w[i] != "duffel" || !hand_ok) { err("act carry: duffel [left|right]"); continue; }
                X.word = w[i]; X.a = i + 2 == w.size() && w[i + 1] == "left" ? 0.0f : 1.0f; X.n = 1;
            } else if (X.what == "door") {           // (door <name> open|close: a door of a place by its name, on cue - the tower's)
                if (i + 2 != w.size() || (w[i + 1] != "open" && w[i + 1] != "close")) { err("act door: <name> open|close"); continue; }
                X.word = w[i]; X.a = w[i + 1] == "open" ? 1.0f : 0.0f; X.n = 1;
            } else if (X.what == "press") {          // (press <button anchor> [<s>]: a finger on a tower button - agent "press", press_at below)
                if (i >= w.size() || i + 2 < w.size() || (i + 1 < w.size() && (!num(w[i + 1], X.a) || X.a < 0.3f))) { err("act press: <button anchor> [<s> >= 0.3]"); continue; }
                X.word = w[i]; X.n = i + 1 < w.size() ? 1 : 0;
            } else if (X.what == "lift") {           // (lift <shaft> <stop>: the key at that stop's doors)
                if (i + 2 != w.size() || !num(w[i], X.a) || !num(w[i + 1], X.b)) { err("act lift: <shaft> <stop>"); continue; }
                X.n = 2;
            } else if (X.what == "gaze") {           // (gaze <yaw> <pitch> [<s>] | gaze off [<s>])
                bool ok = true;
                if (i < w.size() && w[i] == "off") { X.off = true; ++i; }
                else { ok = i + 2 <= w.size() && num(w[i], X.a) && num(w[i + 1], X.b); i += 2; }
                if (ok && i < w.size()) ok = num(w[i++], X.c) && X.c >= 0.0f;
                if (!ok || i < w.size()) { err("act gaze: <yaw deg> <pitch deg> [<s>] or off [<s>]"); continue; }
            } else {
                if (i < w.size() && num(w[i], X.a)) { ++i; ++X.n; }
                if (i < w.size() && num(w[i], X.b)) { ++i; ++X.n; }
                // (round 10: `walk <m> <s> moving` - already walking at t, at his pace from the first frame: a cut on the move)
                if (X.what == "walk" && i < w.size() && w[i] == "moving") { X.word = w[i]; ++i; }
            }
            S.actors.back().acts.push_back(X);
        } else err("unknown statement '" + k + "'");
    }
    // names -> indices
    auto res = [&](Place& p) {
        if (p.actor_name.empty()) return;
        p.actor = S.actor(p.actor_name);
        if (p.actor < 0) S.errors.push_back("no actor '" + p.actor_name + "'");
    };
    for (auto& H : S.shots) for (auto& K : H.keys) {
        res(K.pos); res(K.look);
        if (!K.focus_name.empty() && (K.focus_actor = S.actor(K.focus_name)) < 0) S.errors.push_back("no actor '" + K.focus_name + "'");
    }
    for (auto& Q : S.cues) {
        res(Q.at);
        if (!Q.follow_name.empty() && (Q.follow = S.actor(Q.follow_name)) < 0) S.errors.push_back("no actor '" + Q.follow_name + "'");
    }
    for (auto& A : S.actors) {
        res(A.at); for (auto& p : A.path) res(p); for (auto& X : A.acts) res(X.at);
        if (!A.road_by.empty() && S.actor(A.road_by) < 0) S.errors.push_back("no actor '" + A.road_by + "'");
    }
    if (S.has_handover) res(S.handover);
    std::stable_sort(S.envs.begin(), S.envs.end(), [](const Env& x, const Env& y) { return x.t < y.t; });
    std::sort(S.lightning.begin(), S.lightning.end());
    for (auto& H : S.shots) {
        std::stable_sort(H.keys.begin(), H.keys.end(), [](const CamKey& x, const CamKey& y) { return x.t < y.t; });
        if (H.keys.empty()) S.errors.push_back("shot at " + std::to_string(H.t) + " has no keys");
    }
    std::stable_sort(S.shots.begin(), S.shots.end(), [](const Shot& x, const Shot& y) { return x.t < y.t; });
    std::stable_sort(S.cues.begin(), S.cues.end(), [](const Cue& x, const Cue& y) { return x.t < y.t; });
    if (S.length <= 0) S.errors.push_back("no length");
    return S;
}

// ---- a seated person's held look (2026-12-11, agent uniform) -----------------------------------------------------------
// Where the player actor's head is held at t: its weight (0 the clip's own head, 1 held) and the turn (degrees from his seat's
// way; + yaw right, + pitch up). From the actor's `gaze` (held from the start) and its `act t gaze ..` lines in time order: each
// eases from where the look is at its time to its own over its seconds (smoothstep); from nothing (weight 0) only the weight
// eases in - the turn is the new one's. The animator adds the head's own weight and speed on top (CharacterAnimator).
constexpr float kGazeBlend = 1.2f;            // seconds a look takes to come in, change or go, unless the act says
struct Gaze { float w = 0.0f, yaw = 0.0f, pitch = 0.0f; };
inline float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
inline Gaze gaze_at(const Actor& A, float t) {
    Gaze from, to;
    if (A.has_gaze) { to.w = 1.0f; to.yaw = A.gaze_yaw; to.pitch = A.gaze_pitch; }
    from = to;
    float t0 = -1e9f, dur = 1.0f;
    std::vector<const Act*> acts;
    for (const Act& X : A.acts) if (X.what == "gaze") acts.push_back(&X);
    std::stable_sort(acts.begin(), acts.end(), [](const Act* x, const Act* y) { return x->t < y->t; });
    auto at = [&](float tt) {
        const float u = dur > 1e-4f ? smooth01((tt - t0) / dur) : (tt >= t0 ? 1.0f : 0.0f);
        Gaze g; g.w = from.w + (to.w - from.w) * u; g.yaw = from.yaw + (to.yaw - from.yaw) * u; g.pitch = from.pitch + (to.pitch - from.pitch) * u;
        return g;
    };
    for (const Act* X : acts) {
        if (X->t > t) break;
        Gaze now = at(X->t), next;
        next.w = X->off ? 0.0f : 1.0f;
        next.yaw = X->off ? now.yaw : X->a;
        next.pitch = X->off ? now.pitch : X->b;
        if (now.w < 1e-3f) { now.yaw = next.yaw; now.pitch = next.pitch; }      // (from nothing: only the weight comes in)
        from = now; to = next; t0 = X->t; dur = X->c >= 0.0f ? X->c : kGazeBlend;
    }
    return at(t);
}

// ---- the light and weather at a time (2026-12-13, part 2: the flashback's night and rain) --------------------------------
// Which setting is in force at t: -1 the scene's own `env`, else the last `env at` whose time has come.
inline int env_index(const Seq& S, float t) {
    int k = -1;
    for (size_t i = 0; i < S.envs.size(); ++i) if (S.envs[i].t <= t) k = int(i);
    return k;
}
inline const Env& env_now(const Seq& S, float t) { const int k = env_index(S, t); return k < 0 ? S.env : S.envs[size_t(k)]; }

// ---- a bus's way along its rails (part 2: it pulls up at the tower, stands, drives on) -------------------------------------
// How far along its rails it is at t and how fast: `speed` from `start` on (before `start`: a negative distance - it is
// not in the scene yet), and each `act t speed <v> [<s>]` changes the speed to v evenly over s seconds (at once without s).
struct RailRun { float dist = 0.0f, speed = 0.0f; };
inline RailRun rail_run(const Actor& A, float t) {
    RailRun r; r.speed = A.speed; r.dist = (t - A.start) * A.speed;
    if (t <= A.start) return r;
    std::vector<const Act*> acts;
    for (const Act& X : A.acts) if (X.what == "speed" && X.t >= A.start) acts.push_back(&X);
    if (acts.empty()) return r;
    std::stable_sort(acts.begin(), acts.end(), [](const Act* x, const Act* y) { return x->t < y->t; });
    float tc = A.start, v = A.speed, d = 0.0f;
    for (size_t i = 0; i < acts.size(); ++i) {
        const Act& X = *acts[i];
        if (t <= X.t) break;
        d += v * (X.t - tc); tc = X.t;
        // (the change runs to its end, or to the next act's time when that comes first)
        const float full = X.n >= 2 ? std::max(X.b, 0.0f) : 0.0f;
        const float end = std::min({ X.t + full, t, i + 1 < acts.size() ? acts[i + 1]->t : 1e30f });
        if (full > 1e-4f) {
            const float u = (end - X.t) / full, v1 = v + (X.a - v) * u;
            d += 0.5f * (v + v1) * (end - X.t);
            v = v1;
        } else v = X.a;
        tc = end;
    }
    r.dist = d + v * (t - tc); r.speed = v;
    return r;
}
// The last `act t <what> <a>` of an actor whose time has come: its number, or def (a bus's `dust`).
inline float act_value(const Actor& A, const char* what, float t, float def) {
    float last = -1e30f, v = def;
    for (const Act& X : A.acts) if (X.what == what && X.t <= t && X.t >= last) { last = X.t; v = X.a; }
    return v;
}
// A bus's doors at t: open after an `act t doors 1`, shut after `doors 0` (and before any).
inline bool doors_open(const Actor& A, float t) {
    float last = -1e30f; bool open = false;
    for (const Act& X : A.acts) if (X.what == "doors" && X.t <= t && X.t >= last) { last = X.t; open = X.a > 0.5f; }
    return open;
}

// ---- the player actor: seated, standing, walking (part 2: Ritler on the pavement at the tower) ----------------------------
// What he does at t: seated at the actor's own `at` (mode 0), seated where an `act t seat <place>` puts him (1), or STANDING
// where an `act t stand <place>` puts him (2) - `at` is that act. Standing, each `act t walk <m> <s>` since takes him m
// metres ahead in s seconds: `walked` so far, `speed` now (he starts and stops over kWalkEase seconds, not at once).
constexpr float kWalkEase = 0.6f;
// (2026-12-13, agent "scenewalk") GETTING UP AND STEPPING OUT: `act t stand_up [<s>]` - from his seat (the actor's own `at` or
// an `act seat`) he rises over s seconds (kStandUpTime: the seat path's own stand_up clip, weight forward, push up - story.cpp
// hands it to player_body.cpp as a seat being left); then he STANDS where he rose (`rose`: the seat's foot, 0.30 m before it
// on its floor - story.cpp). `act t step_out <place> [yaw <deg>] [<s>]` - standing, he goes to that place over s seconds
// (kStepOutTime): facing the way he goes, turned to the place's yaw at the end, his height eased between the two (the bus's
// door steps). Stepping out from where he stands now: `from` is the stance before it (story.cpp works its place out).
constexpr float kStandUpTime = 1.2f, kStepOutTime = 1.6f;
struct Stance {
    int mode = 0; const Act* at = nullptr; float walked = 0.0f, speed = 0.0f;
    bool rising = false; float rise_u = 0.0f;           // (mode 0 / 1: getting up, 0 .. 1)
    bool rose = false;                                    // (mode 2: standing where he rose from `at`'s seat)
    const Act* step = nullptr; float step_u = 0.0f;       // (mode 2: stepping out to step->at, 0 .. 1 - over; then at = step)
    std::shared_ptr<Stance> from;                         // (stepping out: where from)
    // (2026-12-14, agent "sceneturn") TURNS IN PLACE: `act t turn <yaw> [<s>]` - standing, he turns to that yaw (degrees, the place's
    // frame, as a `stand`'s) over s seconds (turn_time: 0.45 s and 0.55 s more for each 90 degrees) on the spot - the animator's
    // turn in place steps his feet round. Walks after it go the new way: `legs` - each turn begins a leg (its yaw, metres walked);
    // the walks before the first turn are `walked`, along the place's own yaw.
    struct Leg { float yaw_deg = 0.0f, walked = 0.0f; };
    std::vector<Leg> legs;
    bool lying = false;                                   // (`lie`: on the back on the ground at the place, the feet toward the yaw, and still)
    const Act* turn = nullptr; float turn_u = 0.0f;       // (turning now, 0 .. 1)
    bool turn_from_own = true; float turn_from_deg = 0.0f; // (... from the place's own yaw, or a turned one)
};
inline float stand_up_time(const Act& X) { return X.n >= 1 && X.a > 0.05f ? X.a : kStandUpTime; }
inline float step_out_time(const Act& X) { return X.n >= 1 && X.a > 0.05f ? X.a : kStepOutTime; }
inline float turn_time(const Act& X, float from_deg) {
    if (X.n >= 2 && X.b > 0.05f) return X.b;
    return 0.45f + 0.55f * std::abs(std::remainder(X.a - from_deg, 360.0f)) / 90.0f;
}
inline Stance stance_at(const Actor& A, float t) {
    Stance z;
    std::vector<const Act*> acts;
    for (const Act& X : A.acts)
        if ((X.what == "seat" || X.what == "lie" || X.what == "stand" || X.what == "walk" || X.what == "stand_up" || X.what == "step_out" || X.what == "turn" || X.what == "take") && X.t <= t) acts.push_back(&X);
    std::stable_sort(acts.begin(), acts.end(), [](const Act* x, const Act* y) { return x->t < y->t; });
    for (const Act* X : acts) {
        if (X->what == "seat" || X->what == "lie") { z = Stance{}; z.mode = 1; z.at = X; z.lying = X->what == "lie"; }
        else if (X->what == "stand" || X->what == "take") { z = Stance{}; z.mode = 2; z.at = X; }
        else if (X->what == "stand_up") {
            if (z.mode == 2) continue;                    // (already on his feet)
            const float u = (t - X->t) / stand_up_time(*X);
            if (u < 1.0f) { z.rising = true; z.rise_u = std::max(u, 0.0f); }
            else { const Act* seat = z.at; z = Stance{}; z.mode = 2; z.at = seat; z.rose = true; }
        } else if (X->what == "step_out") {
            if (z.mode != 2) continue;                    // (stepping out is from his feet)
            const float u = (t - X->t) / step_out_time(*X);
            if (u < 1.0f) { auto from = std::make_shared<Stance>(z); from->step = nullptr; z.from = from; z.step = X; z.step_u = std::max(u, 0.0f); z.speed = 0.0f; }
            else { z = Stance{}; z.mode = 2; z.at = X; }
        }
        else if (X->what == "turn") {
            if (z.mode != 2 || z.step) continue;          // (a turn is on his feet, standing)
            const float own = z.at ? (z.at->has_yaw ? z.at->yaw : 0.0f) : A.yaw;
            const float from = z.legs.empty() ? own : z.legs.back().yaw_deg;
            const float u = (t - X->t) / turn_time(*X, from);
            if (u < 1.0f) { z.turn = X; z.turn_u = std::max(u, 0.0f); z.turn_from_own = z.legs.empty(); z.turn_from_deg = from; z.speed = 0.0f; }
            else { z.turn = nullptr; Stance::Leg L; L.yaw_deg = X->a; z.legs.push_back(L); }
        }
        else if (z.mode == 2 && X->a > 0.0f && X->b > 1e-3f) {
            // (`moving`: no start - at his pace from t, only the stop eased; m = vc (s - e/2))
            const bool mv = X->word == "moving";
            const float m = X->a, s = X->b, e = std::min(kWalkEase, 0.5f * s), vc = m / (mv ? s - 0.5f * e : s - e), u = t - X->t;
            float d = m, v = 0.0f;
            if (mv && u < s - e) { d = vc * u; v = vc; }
            else if (mv && u < s) { d = m - 0.5f * vc * (s - u) * (s - u) / e; v = vc * (s - u) / e; }
            else if (u < e) { d = 0.5f * vc * u * u / e; v = vc * u / e; }
            else if (u < s - e) { d = vc * (u - 0.5f * e); v = vc; }
            else if (u < s) { d = m - 0.5f * vc * (s - u) * (s - u) / e; v = vc * (s - u) / e; }
            (z.legs.empty() ? z.walked : z.legs.back().walked) += d; z.speed = v;
        }
    }
    return z;
}

// `act t take <clip> <place> [yaw <deg>] <s>` (2026-12-25, the owner: off the bus with the bag "is too robot like"): a whole
// recorded motion - the clip `kimodo_<clip>` - from t for s seconds, that ENDS standing at the place, facing the yaw; from then
// on he stands there. Where he is on the way is the clip's own travel (story.cpp).
inline const Act* take_at(const Actor& A, float t) {
    const Act* at = nullptr;
    for (const Act& X : A.acts) if (X.what == "take" && X.t <= t && t < X.t + X.a && (!at || X.t >= at->t)) at = &X;
    return at;
}

// ---- what he carries (2026-12-13, agent "duffel") -------------------------------------------------------------------
// `act t carry duffel` - from t the duffel bag is in his right hand by its handles (engine/carry_bag.h: the hand at his side,
// the trunk a little away from the weight). `act t put_down <place> [yaw <deg>] [<s>]` - standing, he bends, sets it on the
// floor at that place (its bottom at the place's height, its length along the yaw) and straightens over s seconds
// (kPutDownTime); it then stands there. `act t pick_up [<s>]` - he bends, takes it by its handles, straightens (kPickUpTime).
// The place should be beside his right foot (0.4 - 0.5 m to his right): he does not walk to it. Out of order (put_down with
// nothing in hand, pick_up with nothing down) an act changes nothing.
// (2026-12-14, "duffel4") `act t carry duffel [left|right]` - in that hand (right when not said); `act t switch_hands [<s>]` -
// over s seconds (kSwitchTime) the bag comes in front of him, the other hand takes the handles, the first lets go and it hangs
// at the other side. Put the put_down place beside the carrying hand's foot. (`act t press` uses the right hand: carry left.)
constexpr float kPutDownTime = 1.8f, kPickUpTime = 1.6f, kSwitchTime = 0.8f;
struct Carry {
    enum Phase { None, InHand, PuttingDown, Down, PickingUp };
    int phase = None; float u = 0.0f;                     // (PuttingDown / PickingUp: 0 .. 1)
    int hand = 1;                                         // (duffel4) the hand it is in: 1 right, 0 left (switching: the hand it goes to)
    float sw = -1.0f;                                     // (duffel4) switching hands (`switch_hands`): 0 .. 1, else < 0
    const Act* put = nullptr;                             // (PuttingDown / Down / PickingUp: the put_down - where it goes)
};
inline float put_down_time(const Act& X) { return X.n >= 1 && X.a > 0.05f ? X.a : kPutDownTime; }
inline float pick_up_time(const Act& X) { return X.n >= 1 && X.a > 0.05f ? X.a : kPickUpTime; }
inline float switch_time(const Act& X) { return X.n >= 1 && X.a > 0.05f ? X.a : kSwitchTime; }
inline Carry carry_at(const Actor& A, float t) {
    Carry c;
    std::vector<const Act*> acts;
    for (const Act& X : A.acts) if ((X.what == "carry" || X.what == "put_down" || X.what == "pick_up" || X.what == "switch_hands") && X.t <= t) acts.push_back(&X);
    std::stable_sort(acts.begin(), acts.end(), [](const Act* x, const Act* y) { return x->t < y->t; });
    for (const Act* X : acts) {
        if (X->what == "carry") { c = Carry{}; c.phase = Carry::InHand; c.hand = X->a > 0.5f ? 1 : 0; }
        else if (X->what == "switch_hands") {
            if (c.phase != Carry::InHand || c.sw >= 0.0f) continue;          // (only from a hand, not while bending or switching)
            const float u = (t - X->t) / switch_time(*X);
            c.hand = 1 - c.hand;
            if (u < 1.0f) c.sw = std::max(u, 0.0f);
        }
        else if (X->what == "put_down") {
            if (c.phase != Carry::InHand || c.sw >= 0.0f) continue;
            const float u = (t - X->t) / put_down_time(*X);
            c.put = X; c.phase = u < 1.0f ? Carry::PuttingDown : Carry::Down; c.u = u < 1.0f ? std::max(u, 0.0f) : 0.0f;
        } else if (X->what == "pick_up") {
            if (c.phase != Carry::Down) continue;
            const float u = (t - X->t) / pick_up_time(*X);
            if (u < 1.0f) { c.phase = Carry::PickingUp; c.u = std::max(u, 0.0f); }
            else { const int h = c.hand; c = Carry{}; c.phase = Carry::InHand; c.hand = h; }
        }
    }
    return c;
}

// ---- pressing a button (2026-12-13, agent "press") ------------------------------------------------------------------
// `act t press <button anchor> [<s>]` - standing, he presses that tower button (engine/tower.h ButtonAnchor: lobby_call,
// car_button_33, car_button_L, floor_call, car33_button_L, car33_button_33) with the index finger of his near hand over s
// seconds (kPressTime, at least 0.3): the hand comes up, the fingertip goes to the button along its normal, rests there
// 0.15 s, goes back (engine/press_motion.h). At the contact (press_contact) the button lights and does what E on it does
// (levels/city/code/tower.cpp tower_press). He does not walk to it: stand him within reach first, facing it, the button a little to
// his right (tower::press_spot: 0.42 m out, 0.22 m aside). Not while walking. A scene with a press in it takes the story
// lift's doors off the actor's proximity cue (the buttons open and shut them).
constexpr float kPressTime = 0.9f, kPressIn = 0.42f;        // (kPressIn: the share of the press at the contact - press_motion.h kIn)
inline float press_time(const Act& X) { return X.n >= 1 && X.a >= 0.3f ? X.a : kPressTime; }
inline float press_contact(const Act& X) { return kPressIn * press_time(X); }
struct Press { const Act* act = nullptr; float u = 0.0f; };      // (act null: none now)
inline Press press_at(const Actor& A, float t) {
    Press p;
    for (const Act& X : A.acts)
        if (X.what == "press" && X.t <= t && t < X.t + press_time(X) && (!p.act || X.t >= p.act->t)) { p.act = &X; p.u = (t - X.t) / press_time(X); }
    return p;
}
// (2026-12-14, "press2") Seconds from t until the scene next PLACES this actor (`at`, `seat`, `stand`, `step_out` after t;
// -1 none) - a lift ride's length in a scene: the cut to the other car (levels/city/code/tower.cpp counts the floors to fit it).
inline float next_place_in(const Actor& A, float t) {
    float best = -1.0f;
    for (const Act& X : A.acts)
        if ((X.what == "at" || X.what == "seat" || X.what == "lie" || X.what == "stand" || X.what == "step_out" || X.what == "take") && X.t > t + 1e-4f && (best < 0.0f || X.t - t < best)) best = X.t - t;
    return best;
}
inline bool presses(const Actor& A) { for (const Act& X : A.acts) if (X.what == "press") return true; return false; }

// ---- a place's lifts and doors on cue (2026-12-13, round 8: the tower) -------------------------------------------------
// `act <t> lift <shaft> <stop>` (the key at that stop's doors) and `act <t> door <name> open|close` (a door of the place by
// its name - the tower's `lobby_lift`, `lift_car`, `floor_lift`, `floor_car`, `apartment_door`), under any actor. The engine
// asks each frame for those whose time it has just passed: t0 < t <= t1, in time order.
// (agent "press") `act <t> press <button>`: its CONTACT is a cue too - press = true, door = the button anchor's name.
struct PlaceCue { float t = 0.0f; bool lift = false; int shaft = 0, stop = 0; std::string door; bool open = false; bool press = false; };
inline std::vector<PlaceCue> place_cues(const Seq& S, float t0, float t1) {
    std::vector<PlaceCue> out;
    for (const Actor& A : S.actors) for (const Act& X : A.acts) {
        if (!(X.t > t0 && X.t <= t1)) continue;
        if (X.what == "lift" && X.n == 2) { PlaceCue c; c.t = X.t; c.lift = true; c.shaft = int(std::lround(X.a)); c.stop = int(std::lround(X.b)); out.push_back(c); }
        else if (X.what == "door" && !X.word.empty()) { PlaceCue c; c.t = X.t; c.door = X.word; c.open = X.a > 0.5f; out.push_back(c); }
    }
    for (const Actor& A : S.actors) for (const Act& X : A.acts) {
        if (X.what != "press" || X.word.empty()) continue;
        const float tc = X.t + press_contact(X);
        if (tc > t0 && tc <= t1) { PlaceCue c; c.t = tc; c.press = true; c.door = X.word; out.push_back(c); }
    }
    std::stable_sort(out.begin(), out.end(), [](const PlaceCue& x, const PlaceCue& y) { return x.t < y.t; });
    return out;
}

// ---- levels at a time -----------------------------------------------------------------------------------------

// WHEN A SCENE MAY NOT START (2026-12-13 review). A scene takes the player's camera, clock, weather and season for
// its length and gives them back at its end; that is only his to give while he is on foot, alone, on home's chart:
//   - at a wheel, a passenger, at an aircraft's controls, in a talk, on a seat, in a bed: those hold the body and read keys
//     of their own (a seat's ran before the scene's and could stand him up mid-scene);
//   - in a LAN session: the scene's hour, season and still weather went to every player as the world's (the host sends
//     them, a client's are taken as a request), and the others saw his body fly with the camera;
//   - away from home: the scene's anchor is a place of home's chart - its numbers meant somewhere else there.
// The text is for the menu's toast (after the command's name), nullptr = it may start.
struct Busy { bool driving = false, riding = false, flying = false, talking = false, seated = false, in_bed = false, in_session = false, off_home = false; };
inline const char* refusal(const Busy& b) {
    if (b.flying)                 return "NOT AT AN AIRCRAFT'S CONTROLS - LAND AND GET OUT FIRST";
    if (b.driving || b.riding)    return "NOT FROM A CAR - GET OUT FIRST";
    if (b.talking)                return "NOT DURING A TALK";
    if (b.seated || b.in_bed)     return "STAND UP FIRST";
    if (b.in_session)             return "NOT IN A LAN GAME - IT WOULD CHANGE EVERY PLAYER'S TIME AND WEATHER";
    if (b.off_home)               return "ONLY FROM THE HOME ISLAND";
    return nullptr;
}

// A TYPED CARD (2026-12-11, the intro's title): the cursor stands alone for kTypedLead s, then the letters come. When
// each one comes, in seconds from the card's t0: an uneven hand round 1 / cps - each key 0.6 .. 1.4 of the beat (a
// fixed hash of its place, so every showing is the same), a little longer before a capital, and a breath after a
// number ends and after a dash (where a typist looks at what comes next).
constexpr float kTypedLead = 0.5f, kTypedNumberPause = 0.38f, kTypedDashPause = 0.32f;
inline std::vector<float> typed_times(const Card& c) {
    std::vector<float> out;
    const float beat = 1.0f / std::max(c.cps, 0.1f);
    float t = kTypedLead;
    auto digit = [](char ch) { return ch >= '0' && ch <= '9'; };
    for (size_t i = 0; i < c.text.size(); ++i) {
        if (i > 0) {
            uint32_t h = uint32_t(i) * 2654435761u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            float dt = beat * (0.6f + 0.8f * float(h & 1023u) / 1023.0f);
            const char p = c.text[i - 1], ch = c.text[i];
            if (ch >= 'A' && ch <= 'Z') dt += 0.25f * beat;                       // (the shift key)
            if (digit(p) && !digit(ch)) dt += kTypedNumberPause;
            if (p == '-') dt += kTypedDashPause;
            t += dt;
        }
        out.push_back(t);
    }
    return out;
}
// How many of a card's letters show at t (all of an untyped card's).
inline size_t typed_count(const Card& c, float t) {
    if (c.cps <= 0.0f) return c.text.size();
    const std::vector<float> T = typed_times(c);
    size_t n = 0;
    while (n < T.size() && c.t0 + T[n] <= t) ++n;
    return n;
}
// A card's opacity at t (a typed one comes in quickly - its cursor first - and goes by its fade).
inline float card_alpha(const Card& c, float t) {
    if (t <= c.t0 || t >= c.t1) return 0.0f;
    const float f = std::max(c.fade, 1e-3f);
    const float fi = c.cps > 0.0f ? 0.2f : f;
    return smooth01((t - c.t0) / fi) * smooth01((c.t1 - t) / f);
}
// How much of the colour covers the picture at t (the strongest fade wins), and which colour.
inline float fade_level(const Seq& S, float t, glm::vec3& col) {
    float best = 0.0f;
    for (const auto& F : S.fades) {
        const float u = (t - F.t) / F.dur;
        float k = 0.0f;
        if (F.mode == 0) k = u < 0.0f ? (t < F.t ? 1.0f : 0.0f) : 1.0f - smooth01(u);   // (before an "in": still covered)
        else if (F.mode == 1) {
            k = u <= 0.0f ? 0.0f : smooth01(u);
            // (2026-12-13: an "out" holds the colour until a later "in" begins - the scene goes on after a dip to black or white)
            for (const auto& G : S.fades) if (G.mode == 0 && G.t >= F.t && t >= G.t) k = 0.0f;
        }
        else k = (u <= 0.0f || u >= 1.0f) ? 0.0f : (u < 0.12f ? smooth01(u / 0.12f) : 1.0f - smooth01((u - 0.12f) / 0.88f));
        if (F.mode == 0 && F.t > 0.05f && t < F.t) k = 0.0f;                                // (a later "in" only covers from its out)
        if (k > best) { best = k; col = F.col; }
    }
    return best;
}
// The black bars: the picture's aspect they cut to at t (0: none); eased between settings over each one's fade.
inline float letterbox_aspect(const Seq& S, float t, float screen_aspect) {
    float cur = 0.0f;
    for (const auto& L : S.boxes) {
        if (t < L.t) break;
        const float to = L.aspect, from = cur;
        const float u = L.fade > 0.0f ? smooth01((t - L.t) / L.fade) : 1.0f;
        const float a0 = from > 0.0f ? from : screen_aspect, a1 = to > 0.0f ? to : screen_aspect;
        cur = a0 + (a1 - a0) * u;
        if (to <= 0.0f && u >= 1.0f) cur = 0.0f;
    }
    return cur;
}
// The height of each bar as a share of the screen's height.
inline float bar_share(float cut_aspect, float screen_aspect) {
    if (cut_aspect <= screen_aspect) return 0.0f;
    return 0.5f * (1.0f - screen_aspect / cut_aspect);
}

// ---- frames ---------------------------------------------------------------------------------------------------
// A frame in the world: origin, forward (level unit), right, and the yaw (radians; forward = (sin, 0, -cos)).
struct Frame {
    glm::vec3 o{0.0f}; float yaw = 0.0f;
    glm::vec3 fwd() const { return glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)); }
    glm::vec3 right() const { return glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw)); }
    glm::vec3 at(glm::vec3 rup) const { return o + right() * rup.x + glm::vec3(0.0f, rup.y, 0.0f) + fwd() * rup.z; }
};
inline Frame anchor_frame(const Seq& S) { Frame f; f.o = glm::vec3(S.ax, 0.0f, S.az); f.yaw = glm::radians(S.heading); return f; }

using GroundFn = std::function<float(float, float)>;   // the ground's height as drawn at (x, z)

// The world point of a scene-frame place: up is above the ground there.
inline glm::vec3 scene_point(const Seq& S, glm::vec3 rup, const GroundFn& ground) {
    const Frame f = anchor_frame(S);
    glm::vec3 p = f.at(glm::vec3(rup.x, 0.0f, rup.z));
    p.y = (ground ? ground(p.x, p.z) : 0.0f) + rup.y;
    return p;
}

// ---- an actor on rails: the polyline's point at a distance --------------------------------------------------------
struct RailPose { glm::vec3 p{0.0f}; float yaw = 0.0f; float dist = 0.0f; bool moving = false; };
inline RailPose rail_at(const std::vector<glm::vec3>& pts, float dist) {
    RailPose r; r.dist = dist;
    if (pts.empty()) return r;
    if (pts.size() == 1) { r.p = pts[0]; return r; }
    float d = std::max(dist, 0.0f);
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::vec3 a = pts[i], b = pts[i + 1];
        const float L = glm::length(glm::vec2(b.x - a.x, b.z - a.z));
        if (d <= L || i + 2 == pts.size()) {
            const float u = L > 1e-4f ? std::min(d / L, 1.0f) : 0.0f;
            r.p = a + (b - a) * u;
            r.yaw = std::atan2(b.x - a.x, -(b.z - a.z));
            return r;
        }
        d -= L;
    }
    return r;
}

// A vehicle's heading on the rails at `dist`: from the point `half_wb` behind to the point `half_wb` ahead (its axles).
// Continuous through the polyline's corners, where rail_at's segment yaw steps. `fallback` if the chord is degenerate.
inline float rail_heading(const std::vector<glm::vec3>& pts, float dist, float half_wb, float fallback) {
    const glm::vec3 a = rail_at(pts, dist - half_wb).p, b = rail_at(pts, dist + half_wb).p;
    const float dx = b.x - a.x, dz = b.z - a.z;
    return dx * dx + dz * dz > 1e-6f ? std::atan2(dx, -dz) : fallback;
}

// `act <t> show <0|1>`: whether an actor is in the picture at t. Before its first one: the other way about (never told: there).
inline bool shown_at(const Actor& A, float t) {
    bool any = false, v = true;
    for (const Act& X : A.acts) {
        if (X.what != "show") continue;
        if (X.t > t + 1e-6f) { if (!any) return X.a < 0.5f; break; }
        v = X.a > 0.5f; any = true;
    }
    return v;
}

// ---- the camera at a time -----------------------------------------------------------------------------------------
struct CamOut {
    bool valid = false;
    glm::vec3 eye{0.0f}, target{0.0f};
    float mm = 35.0f, focus = 10.0f, fstop = 0.0f, handheld = 0.0f, roll = 0.0f;
    int shot = -1;                                  // which shot (a change = a cut)
};
// Catmull-Rom of four values at u.
template <class T> inline T cr(const T& p0, const T& p1, const T& p2, const T& p3, float u) {
    const float u2 = u * u, u3 = u2 * u;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
}
// `resolve` turns a key's place into a world point at the time (the engine knows the ground and the actors).
inline CamOut camera_at(const Seq& S, float t, const std::function<glm::vec3(const Place&)>& resolve,
                        const std::function<float(int)>& actor_focus_dist = {}) {
    CamOut o;
    int si = -1;
    for (size_t i = 0; i < S.shots.size(); ++i) if (S.shots[i].t <= t + 1e-6f) si = int(i);
    if (si < 0) si = 0;
    if (S.shots.empty() || S.shots[size_t(si)].keys.empty()) return o;
    const Shot& H = S.shots[size_t(si)];
    const auto& K = H.keys;
    float tt = t;
    if (H.smooth && K.size() >= 2) {
        const float a = K.front().t, b = K.back().t;
        if (b > a) {
            const float x = std::clamp((t - a) / (b - a), 0.0f, 1.0f);
            tt = a + (b - a) * (x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f));
        }
    }
    size_t i = 0;
    while (i + 1 < K.size() && K[i + 1].t <= tt) ++i;
    const size_t i0 = i > 0 ? i - 1 : i, i1 = i, i2 = std::min(i + 1, K.size() - 1), i3 = std::min(i + 2, K.size() - 1);
    const float span = K[i2].t - K[i1].t;
    const float u = span > 1e-5f ? std::clamp((tt - K[i1].t) / span, 0.0f, 1.0f) : 0.0f;
    const glm::vec3 P0 = resolve(K[i0].pos), P1 = resolve(K[i1].pos), P2 = resolve(K[i2].pos), P3 = resolve(K[i3].pos);
    const glm::vec3 L0 = resolve(K[i0].look), L1 = resolve(K[i1].look), L2 = resolve(K[i2].look), L3 = resolve(K[i3].look);
    o.eye = cr(P0, P1, P2, P3, u);
    o.target = cr(L0, L1, L2, L3, u);
    o.mm = std::max(1.0f, cr(K[i0].mm, K[i1].mm, K[i2].mm, K[i3].mm, u));
    o.fstop = std::max(0.0f, K[i1].fstop + (K[i2].fstop - K[i1].fstop) * u);
    auto fdist = [&](const CamKey& k, glm::vec3 eye, glm::vec3 look) {
        if (k.focus_actor >= 0 && actor_focus_dist) return actor_focus_dist(k.focus_actor);
        return k.focus > 0.0f ? k.focus : glm::length(look - eye);
    };
    // (pulled evenly in 1 / distance, as a focus ring turns: in metres a pull from 0.2 m to a bus at 90 m was over in two pictures)
    {
        const float a = std::max(0.05f, fdist(K[i1], P1, L1)), b = std::max(0.05f, fdist(K[i2], P2, L2));
        o.focus = 1.0f / (1.0f / a + (1.0f / b - 1.0f / a) * u);
    }
    // (a key that follows an actor holds it to the next key - unless the next key follows ANOTHER actor: then the focus
    //  is PULLED from the one to the other between the two keys, eased, and even in 1 / distance as a lens's ring is -
    //  from a lizard at 1 m to a bus at 100 m the half-way point is 2 m, not 50)
    if (K[i1].focus_actor >= 0 && actor_focus_dist) {
        const float d1 = std::max(0.05f, actor_focus_dist(K[i1].focus_actor));
        if (K[i2].focus_actor >= 0 && K[i2].focus_actor != K[i1].focus_actor) {
            const float d2 = std::max(0.05f, actor_focus_dist(K[i2].focus_actor)), e = u * u * (3.0f - 2.0f * u);
            o.focus = 1.0f / (1.0f / d1 + (1.0f / d2 - 1.0f / d1) * e);
        } else o.focus = d1;
    }
    o.handheld = H.handheld;
    o.roll = K[i1].roll + (K[i2].roll - K[i1].roll) * u;
    o.shot = si;
    o.valid = true;
    return o;
}

// The vertical field of view (degrees) of a focal length on a full-frame (36 mm wide) picture of the given aspect.
inline float fov_of_mm(float mm, float aspect) {
    const float h = 2.0f * std::atan(18.0f / std::max(mm, 1.0f));
    return glm::degrees(2.0f * std::atan(std::tan(h * 0.5f) / std::max(aspect, 0.1f)));
}
// The blur of a thin lens: the diameter (as a share of the picture's height) of the circle that a point at infinity
// makes when the lens (focal length mm, f-number N) is focused at `focus` metres.
inline float coc_inf_share(float mm, float fstop, float focus) {
    if (fstop <= 0.0f) return 0.0f;
    const float F = mm * 0.001f;
    const float c = F * F / (fstop * std::max(focus - F, 1e-3f));    // metres on the sensor
    return c / 0.024f;                                                // (a 24 mm high picture)
}

}  // namespace vibe::game::story
