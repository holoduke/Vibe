#pragma once
// WHAT HAPPENS IN A PLACE (2026-12-27; docs/systems/places.md "Logic"; the owner: "interfaces that respond on the main engine, or
// event subscribers: npc entered area, etc", "so a sector can also contain logic", "send events", "but no slow downs at all").
//
// A place package may name a `logic <file>`: a page of rules that WAIT FOR EVENTS of the game and ASK things of it. It is
// data - nothing to compile, it may come from anybody's server - and it can do only what stands here: it reads no file,
// opens no connection, touches nothing outside its own place. The game announces, the place listens; the place asks, the
// game decides.
//
//   vibe-logic 1                                  the version of this list of events and requests
//   wake 250                                      how near the player must be for the place to be awake (m from its middle, 300)
//   area  yard  disc x z r [low high]             a piece of ground (metres from the place's middle: x east, z south, y up
//   area  gate  box x0 z0 x1 z1 [low high]        over the ground there; from -6 to 40 when no heights are given)
//   area  line  box .. range                      a shooting range's firing line: a shot from there frightens nobody and is no
//                                                 crime (unless somebody stands in its way)
//   target plate box x0 y0 z0 x1 y1 z1            something a shot can hit
//   prop  door  at x y z [axis x|y|z] [hidden]    the parts of the place's models in the set `door`: logic may hide, move, turn them
//         [spin <degrees a second>]               ... and it goes round by itself, by the clock alone: no rule, no steps, awake or not
//   track line [speed <m/s>] [wait <s>]           a closed way through the air or over the ground, driven by the clock alone (a train on its viaduct); its
//     via x y z  x y z stop  ..                   points in a row, as many lines as it takes; `stop [left|right]`: it stands still there for `wait` seconds, and
//                                                 the platform lies on that side of its way
//   prop  car at x y z on line [start <0..1>] [behind <m>] [reach <m>]
//                                                 a part that rides on it: built round `at` with its front to the east; start: how far round it is at
//                                                 the beginning; behind: metres behind the head of its train; reach: from its middle to its axles (5)
//         [door left|right <m>]                   ... and is a leaf of a door on that side: it slides so far along the car (+ to the front) while the train stands
//                                                 at a platform there
//   prop  gate at x y z by line stop <n> slide <x> <y> <z>
//                                                 a door of the platform itself: it slides so far while a train stands at the track's n-th stop (0 the first)
//   keep  best = 0                                a variable that is remembered between sessions
//
//   on enter yard by player                       an event, and what follows from it, up to the next `on`
//     if hour > 20 or hour < 6
//       say "Who goes there?" 4
//     else
//       set visits = visits + 1
//       say "Visit {visits}."
//     end
//     wait 2
//     turn door to 90 in 1.5
//
// EVENTS   start | enter <area> [by player|npc|car|anyone] | leave <area> [by ..] | use <area> "PROMPT" (the player presses Use
//          there) | shot [in <area>] | hit <target> | explosion [in <area>] | every <seconds> | hour <h> | morning | evening |
//          message <name> (sent by this place or another one)
// REQUESTS say "words" [seconds] | title "BIG" ["small"] | task "line" (stands on the screen; "" takes it away) |
//          sound <name> [at x y z] [volume v] | effect smoke|spark|dust|blast at x y z [size s] | show / hide <prop> |
//          move <prop> to x y z [in s] [steady] | turn <prop> to|by <degrees> [in s] [steady] | heal <n> | send <name> [value v] [to "<place id>"]
// STEPS    set v = .. | wait <seconds> | if .. / elseif .. / else / end | while .. / end | repeat <n> / end | stop
// VALUES   numbers, variables, + - * / % ( ), < > <= >= == !=, and or not, random(a, b), min max abs floor sqrt,
//          now (seconds), hour (0..24), night (0..1), rain (0..1), players / npcs / cars in <area>, and of the event itself:
//          value (a message's; a hit's distance in metres), who (0 player, 1 npc, 2 car), x y z (where)
// "{v}" in words is a variable's value.
//
// NO SLOW DOWNS, whatever a file says. It is read once, on a worker, into a list of steps with everything looked up; asking
// whether anybody listens to an event is one bit; a place that is not near the player costs nothing at all. A frame gives
// all places together a fixed number of steps (the caller's) and each its share: what does not fit goes on next frame. A
// rule that runs on for kRunaway steps without waiting is stopped, and a place that does it again and again is put to
// sleep; requests, events and running rules are all counted and bounded. The limits are below.
//
// No engine types: tests/test_sector_logic.cpp. The game's side: vk_engine/places/sector_events.cpp.

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::sector_logic {

constexpr int    kFormat = 1;
constexpr size_t kTextMost = 128u << 10, kStepsMost = 16000, kAreasMost = 64, kTargetsMost = 64, kPropsMost = 160, kRulesMost = 256, kVarsMost = 128, kStringsMost = 512, kTracksMost = 4, kViaMost = 2048;
constexpr int    kStack = 24, kRunsMost = 32, kQueueMost = 48, kInsideMost = 48;
constexpr float  kWake = 300.0f, kWakeMost = 1500.0f;
constexpr uint32_t kRunaway = 60000, kStrikes = 3;      // steps without a wait; how often before the place sleeps
constexpr float  kAsksPerSecond = 30.0f, kAsksBurst = 90.0f;

enum class On : uint8_t { Start, Enter, Leave, Use, Shot, Hit, Explosion, Every, Hour, Morning, Evening, Message, Count };
enum class Who : uint8_t { Player, Npc, Car, Anyone };
enum class Ask : uint8_t { Say, Title, Task, Sound, Effect, Show, Hide, Move, Turn, Heal, Send };

struct Area   { std::string name; bool disc = true; glm::vec4 b{0.0f}; float lo = -6.0f, hi = 40.0f; bool range = false; };      // (disc: x z r)
struct Target { std::string name; glm::vec3 lo{0.0f}, hi{0.0f}; };
// A WAY THAT IS DRIVEN BY THE CLOCK (2026-12-30; Neo City's train): where on it something is follows from the time alone, so any number of cars cost a
// matrix each and every machine of a game sees them in the same place.
struct Track {
    std::string name;
    std::vector<glm::vec3> p; std::vector<double> s;         // its points and the metres to each; the first once more at its end
    std::vector<double> stops;                               // the metres of its stations
    std::vector<int8_t> side;                                // ... and where the platform lies: 1 left, -1 right of the way it drives, 0 not said
    std::vector<float>  starts;                              // where the trains on it are at the beginning, 0..1 of a round, each once (from the props that ride on it)
    float  speed = 14.0f, wait = 14.0f;
    std::vector<std::pair<double, float>> paces;             // (`pace`: from these metres on it may go so fast; before the first as fast as after the last)
    double length = 0.0, round = 0.0;                        // m; the seconds a round takes
    bool   close();                                          // (when all its points are in)
    double metres(double t) const;                           // how far along it is after t seconds (0 .. length)
    glm::vec3 point(double metres) const;                    // round and round
    // Where a train is in its timetable: the stop it stands at or drives to (-1: there are none); how long it has stood there (under 0: so long until it does),
    // and how long until it leaves.
    struct Stand { int stop = -1; double since = 0.0, left = 0.0; };
    Stand  stand(double t) const;
    // How far its doors are open, 0..1: shut a moment after it came to stand, and again before it leaves.
    static float doors(const Stand& s);
    float  gate(int stop, double t) const;                   // ... of any of its trains, at that stop
private:
    // With paces: how it goes, worked out once - its metres every step of the way, how fast it is there, the seconds it has driven until then (its stops not counted).
    struct Run { double m, v, t; };
    std::vector<Run> run_;
    std::vector<double> legs_;                               // the seconds from each stop to the next
    void   work_out();
};
constexpr double kTrackPull = 1.1;                           // m/s2: away from a station and up to it
constexpr double kDoorsAfter = 0.8, kDoorsTake = 1.5, kDoorsBefore = 1.6;      // s: from standing to the doors' first move, a door's way, and shut so long before it leaves
struct Prop   { std::string name; glm::vec3 at{0.0f}; int axis = 1; bool hidden = false; float spin = 0.0f; std::shared_ptr<const Track> on; float start = 0.0f, behind = 0.0f, reach = 5.0f;
                std::shared_ptr<const Track> by; int stop = -1; glm::vec3 slide{0.0f}; int8_t side = 0;      // (`door`: slide.x and side; `by .. stop .. slide`)
                glm::vec3 slid(double t) const;              // how far a door has slid
                bool goes(double t) const; };                // it is on its way by the clock (whatever rides on a track always is)

struct Rule   { On on = On::Start; Who who = Who::Player; int about = -1; float param = 0.0f; int words = -1; uint32_t pc = 0; };
struct Step   { uint8_t op = 0, a = 0; uint16_t b = 0; float f = 0.0f; };

struct Program;
// The trains of a program: its cars (props that ride on its first such track; a door leaf is none), train by train, each from its head to its tail.
struct Trains {
    const Track* track = nullptr; std::vector<int> cars; std::vector<float> starts; int each = 0;      // (each: cars to a train)
    explicit operator bool() const { return track && each > 0; }
    Track::Stand stand(int train, double t) const { return track->stand(t + double(starts[size_t(train)]) * track->round); }
    glm::mat4 car(const Program& P, int train, int car, double t) const;      // in the place's frame: x the way it drives, y up from the rails, z to its right
};
Trains trains_of(const Program& P);

struct Program {
    float wake = kWake;
    std::vector<Area>   areas;
    std::vector<Target> targets;
    std::vector<Prop>   props;
    std::vector<std::shared_ptr<Track>> tracks;
    std::vector<Rule>   rules;
    std::vector<Step>   steps;
    std::vector<std::string> strings, vars;
    std::vector<float>  first;                       // what each variable begins with
    std::vector<char>   kept;
    uint32_t listens = 0;                            // bit (int(On)): some rule waits for it
    uint64_t watched[3] = {};                        // per Who: the areas some rule asks about
    bool hears(On e) const { return (listens >> int(e)) & 1u; }
    int  area_at(std::string_view n) const, target_at(std::string_view n) const, prop_at(std::string_view n) const, var_at(std::string_view n) const;
};
// False: `error` says which line and why. Nothing half read is ever used.
bool parse(std::string_view text, Program& out, std::string* error = nullptr);

struct Now { double t = 0.0; float hour = 12.0f, night = 0.0f, rain = 0.0f; };      // (t: seconds on a clock that never goes back)

struct Request {
    Ask         what = Ask::Say;
    std::string words, more;                         // the text with its values filled in; a sound's, effect's, message's name; send: the place's id
    int         prop = -1;
    bool        placed = false;                      // (it has a place: `at`)
    glm::vec3   at{0.0f};
    float       value = 0.0f, seconds = 0.0f;
};
struct Event { On on = On::Message; Who who = Who::Player; int about = -1; std::string name; float value = 0.0f; glm::vec3 at{0.0f}; };
struct Seen  { uint32_t id = 0; glm::vec3 at{0.0f}; };      // somebody's place, in the place's own frame

// A prop between two poses.
struct Motion {
    glm::vec3 from{0.0f}, to{0.0f}; float a0 = 0.0f, a1 = 0.0f;
    double m0 = 0.0, m1 = 0.0, t0 = 0.0, t1 = 0.0;
    bool shown = true, steady_move = false, steady_turn = false;      // (steady: the same speed all the way, for what goes round and round)
    bool moving(double t) const { return t < m1 || t < t1; }
    glm::vec3 offset(double t) const;                // from where it was built
    float     angle(double t) const;                 // degrees
    glm::mat4 pose(const Prop& p, double t) const;   // what its built geometry (in the place's frame) is carried by
};

class Place {
public:
    explicit Place(std::shared_ptr<const Program> p);
    const Program& program() const { return *p_; }
    const std::shared_ptr<const Program>& shared() const { return p_; }

    // What happens. Each is cheap, and nothing at all when no rule waits for it.
    void post(const Event& e);
    // Who is where: everybody of a kind near the place, now and then (a few times a second). Makes enter and leave of it.
    void look(Who who, const Seen* s, size_t n);
    bool range_at(glm::vec3 p) const;                // a firing line of its is there
    int  offer(glm::vec3 player) const;              // the rule of a `use` area the player stands in (-1: none)
    const std::string& prompt(int rule) const;
    void use(int rule, glm::vec3 at);
    // The first target on the way from a to b: its number, and how far along (0..1). -1: none.
    int  target_on(glm::vec3 a, glm::vec3 b, float& along) const;

    // Runs what is due, at most `steps` of it. What it asks for goes to `out`. Returns the steps it took.
    size_t tick(const Now& now, size_t steps, std::vector<Request>& out);
    bool   busy() const { return !queue_.empty() || ready_; }      // (there is more to do this frame)

    bool               asleep() const { return asleep_; }
    const std::string& why() const { return why_; }
    float              value(std::string_view var) const;
    const std::vector<Motion>& motions() const { return motions_; }
    int                count(Who who, int area) const { return area < 0 ? 0 : int(inside_[int(who)][size_t(area)].size()); }
    std::string        kept() const;                 // its `keep` variables as text ("" none)
    void               restore(std::string_view text);
    uint32_t           dropped() const { return dropped_; }

private:
    struct Run { uint32_t pc = 0; int rule = 0; double wake = 0.0; uint32_t since = 0; uint8_t sp = 0; float st[kStack] = {}; float who = 0.0f, value = 0.0f; glm::vec3 at{0.0f}; };
    struct Due { int rule; Event e; };
    bool step(Run& r, const Now& now, std::vector<Request>& out, size_t& left);      // true: it goes on (waiting or out of steps); false: over
    void start(int rule, const Event& e);
    std::string words(int s) const;

    std::shared_ptr<const Program> p_;
    std::vector<float>  vars_;
    std::vector<Motion> motions_;
    std::vector<uint32_t> inside_[3][kAreasMost];
    std::vector<Due>    queue_;
    std::vector<Run>    runs_;
    std::vector<double> next_;                       // per rule: `every`
    double   last_ = -1.0;
    float    hour_ = -1.0f, night_ = -1.0f, asks_ = kAsksBurst;
    uint32_t strikes_ = 0, dropped_ = 0, dice_ = 0x9E3779B9u;
    size_t   turn_ = 0;
    bool     begun_ = false, ready_ = false, asleep_ = false;
    std::string why_;
};

}  // namespace vibe::sector_logic
