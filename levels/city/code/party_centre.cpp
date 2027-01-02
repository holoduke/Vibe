// AFTERGLOW, THE PARTY CENTRE (2026-12-22; the owner: "a bowling track, a club with underground disco and bouncers during the
// evening night, a bar restaurant top level"): what lives and moves there. The building is a place package
// (levels/city/places/afterglow, tools/party/make_party.py, streamed as every package); the rules - hours, who is there, the pins,
// the score, the dances - are engine/party_centre.h; how its people are posed people/party_play.h + npc_world.cpp.
//
//   party_tick          every frame: the clock and the club's beat, the lanes (balls, pins, the machine), the show's lamps, the
//                       floor of light and the LED wall, flames, the fountain, the music and the sounds, the player's own game
//   party_people_views  its people, a view each at hotel_cast::party + their line of the rig: hidden when they are not there
//                       at this hour or cannot be seen from this floor. Shots: they make for the doors (`flight`)
//   party_parts         what moves, to draw (signals.cpp signals_parts)
//   party_lights_add    the show's real lamps; party_centre_fx its beams, glints and flames
//   THE SHOW            engine/party_show.h says what is alight on this beat (a look for eight bars, the record's breakdown, build and
//                       drop); here it becomes lamps, strobes, laser beams, black light (what glows: lights.h g_black_light) and the
//                       fog machines' smoke in the smoke volume (club_smoke: smokevol::Inputs `room`)
//   party_use / _hud    BOWLING: a free lane, E takes a ball, the look aims, E again throws with the meter's power; ten frames
// Music: assets/music/afterglow_*.ogg, one room's at a time (decoded when its room is near, freed after); the club's beat is
// the record's own place in it. Hooks: VIBE_NO_PARTY=1 (none of this), VIBE_LOG_PARTY=1, VIBE_TEST_PARTY_BOWL=<frame> (throws),
// VIBE_TEST_PARTY_LOOK=<0..7> (that look of party_show.h alone: sweep red blue flash laser uv strobe smoke; 8: the drop;
// 9: one after the other, 210 frames each from frame 1400), VIBE_TEST_PARTY_DANCE=<frame> (the player dances from then on).
#include "engine/vk_engine.h"
#include "anim/character_animator.h"
#include "engine/vk_engine/systems/hold_on.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/town_work.h"
#include "party_city.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/people/bowler_pose.h"
#include "engine/vk_engine/people/party_play.h"
#include "engine/vk_engine/state/lights.h"
#include "engine/vk_engine/state/package_whole.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/ui/hud_style.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/beach_party.h"
#include "engine/party_comers.h"
#include "engine/party_dj.h"
#include "engine/party_floor.h"
#include "engine/party_show.h"
#include "engine/smoke_volume.h"
#include "engine/globe.h"
#include "engine/gpu_particles.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/solstice.h"
#include "engine/station_music.h"
#include "engine/world_places.h"
#include "engine/world_sound.h"
#include "game/level.h"
#include "npc/crowd.h"
#include "npc/nav_query.h"
#include "engine/vk_engine/state/people.h"
#include "engine/fn_part.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <future>

namespace vibe {
namespace {
using party::Role; using party::Zone;
constexpr float kFloor = 0.305f, kPinsEye = 52.0f;      // (a lane's boards over the plot; pins and balls are drawn from this near)
constexpr float kLowY = -5.40f, kLedY = kLowY + 0.92f;
constexpr int   kDrops = 10;                             // the glints on the mirror ball
const glm::vec3 kLobbyBall{ 24.0f, -2.04f, -36.2f };     // the great ball of the cellar's lobby, its radius (KEEP IN STEP: tools/party/party_balls.py LOBBY_BALL)
constexpr float kLobbyBallR = 0.64f;

struct Music {                                           // one room's records
    using Set = std::vector<station_music::Record>;
    std::future<Set> pending; Set records; station_music::RecordPlayer player;
    int loading = -1, loaded = -1; uint32_t sound = 0; float level = 0.0f;
    void stop(WorldSound& w) { if (sound) w.stream_stop(sound); sound = 0; loaded = -1; level = 0.0f; records.clear(); }
    static std::vector<const char*> files(int room) {      // (0 the club's first hour, 1 the lanes, 2 the roof, 3 the club from nine: techno)
        std::vector<const char*> v;
        if (room == 0) for (const auto& d : party::kWarmUp) v.push_back(d.file);
        else if (room == 3) for (const auto& d : party::kPeak) v.push_back(d.file);
        else v.push_back(room == 1 ? "lanes" : "roof");
        return v;
    }
    void tick(WorldSound& w, int want, glm::vec3 from, float loud, float dt) {
        if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            Set got = pending.get();
            if (loading == want && !got.empty()) {
                if (sound) w.stream_stop(sound);
                sound = 0; records = std::move(got); loaded = loading;
                player.set(&records, size_t(0.05f * float(records.front().rate)), size_t(0.3f * float(records.front().rate)));
            }
            loading = -1;
        }
        if (want >= 0 && loaded != want && !pending.valid() && level < 0.02f) {
            stop(w); loading = want;
            pending = std::async(std::launch::async, [want] {
                jobs::Background bg; Set set;
                for (const char* n : files(want)) {
                    station_music::Record r; r.file = std::string("assets/music/afterglow_") + n + ".ogg"; r.title = n;
                    int ch = 0; std::vector<int16_t> pcm;
                    if (!AudioEngine::decode_file(r.file.c_str(), r.rate, ch, pcm) || pcm.empty() || (!set.empty() && set.front().rate != r.rate)) continue;
                    r.pcm = station_music::mono_loop(pcm, ch, 0, 0);
                    if (!r.pcm.empty()) set.push_back(std::move(r));
                }
                return set;
            });
        }
        if (records.empty()) return;
        if (!sound) sound = w.stream_start("Afterglow", [](void* d, float* out, size_t n) { return static_cast<station_music::RecordPlayer*>(d)->read(out, n); },
                                           &player, records.front().rate, sound_space::Shape{ 12.0f, 16000.0f, 90.0f });
        const float target = want == loaded ? loud : 0.0f;
        level += (target - level) * (1.0f - std::exp(-(target > level ? 2.5f : 6.0f) * dt));
        if (sound) w.stream_update(sound, from, glm::vec3(0.0f), level);
        if (want < 0 && level < 0.004f) stop(w);
    }
};

struct Flight { uint32_t request = 0; std::vector<glm::vec3> path; size_t next = 0; glm::vec3 feet{ 0.0f }; float retry = 0.0f; bool set = false; };
struct Game {                                            // the player's own
    enum class At : uint8_t { None, Aim, Swing, Rolls, Over } at = At::None;      // (Swing: E pressed, the ball still in the hand)
    int lane = -1; party::Score score; party::Rack rack; party::Shot shot; uint32_t standing = 0x3FFu;
    float t = 0.0f, x0 = 0.0f, roll_s = 2.5f, away = 0.0f, meter = 0.0f, run = 0.0f, yaw = 0.0f; glm::vec2 from{ 0.0f }; glm::mat4 ball{ 1.0f }; PlayerBowl shown;      // (run: seconds into the throw's clip, from: where it began, shown: what his body was posed by)
    bool counted = false, by = false; int last = -1; double said = -100.0; std::string say;
};
enum class What : uint8_t { Pin, Stripe, Ball, Sweep, HeadBox, Lens, Mirror, Tile, Column, Ring, Strobe, UvTube, UvPaint, Shaker, Glass, Plate, Knob, Fader, Meter };
struct Use { What what; int n = 0, m = 0; };

struct Centre {
    bool read = false, there = false; glm::vec3 at{ 0.0f }; party::Rig rig; std::vector<char> thrown_on;      // (which lanes a guest bowls on)
    bool whole = false;      // the building is all on the card: until then its cellar hides nothing (party_sealed)
    double beats = 0.0; float hours = 12.0f, night = 0.0f, show = 0.0f, club = 0.0f, hall = 0.0f; Zone eye = Zone::Street; bool indoors = false; float away = 1e9f;
    std::vector<party::Lane> lanes; std::vector<party::Roll> rolls; std::vector<glm::vec3> own; std::vector<bowler_grip::Grip> grip;      // (grip: his fingers on the ball; own: how broad and tall the lane's bowler is drawn)
    std::vector<float> last_t;
    glm::vec3 head_dir[12]{}, head_col[12]{}, head_hit[12]{}, par_col[8]{}, eyep{ 0.0f };
    party::Show now; int record = 0; bool smoking = false;      // (the light show on this beat; the fog machines hold the smoke volume)
    float turn = 0.0f, acc[16]{}; double t = 0.0;
    void* protos = nullptr; void* parts = nullptr; std::vector<Use> use;      // (std::vector<CastleMeshGpu>*: private to the engine)
    Music music; bool clips = false; uint32_t crowd = 0; float crowd_v = 0.0f;
    std::array<Flight, hotel_cast::partySize> flight{}; float alarm = -1.0f; Zone scared = Zone::Hall;
    Game game;
    party::Comers comers; std::vector<int> comer; double comers_t = -1e9;      // (who comes and goes: party_comers.h; whose place of the rig is which of them; when they were last stepped)
    party::Floor floor; party::dj::Desk desk; int dj = -1; double floor_t = -1e9;      // (the dance floor's people, the DJ's controls: party_floor.h, party_dj.h; when they were last stepped)
    bool put_away = false; glm::vec3 let_go{ 0.0f };      // (bowling took the weapon out of the hands: it comes back; where the ball left the hand)
    bool dances = false; int dance_n = 0; float dance_still = 0.0f;      // (the player dances: which move, how long he has been walking off)
};
// How hard the floor goes at it: by the record's part and the look (party_show.h)
party::Energy energy_of(const Centre& P) {
    using party::Energy; using party::Look; using party::Part;
    if (P.now.part == Part::Drop) return P.now.drop_bars < 8 ? Energy::Drop : Energy::High;
    if (P.now.part == Part::Break) return Energy::Low;
    if (P.now.part == Part::Build) return Energy::High;
    return P.now.look == Look::Red || P.now.look == Look::Flash || P.now.look == Look::Strobe || P.now.look == Look::Laser ? Energy::High : Energy::Groove;
}
glm::mat4 dj_stands(const Centre& P) { const party::Cast& c = P.rig.cast[size_t(P.dj)]; return glm::translate(glm::mat4(1.0f), P.at + c.at) * glm::rotate(glm::mat4(1.0f), -c.yaw, glm::vec3(0.0f, 1.0f, 0.0f)); }
Centre& S() { static Centre s; return s; }
bool off() { static const bool o = std::getenv("VIBE_NO_PARTY") != nullptr || std::getenv("VIBE_NO_NPC") != nullptr; return o; }
bool in_plan(glm::vec3 p) { return p.x > -34.2f && p.x < 30.2f && p.z > -50.2f && p.z < -13.8f; }
float lane_x(const Centre& P, int k) { return P.rig.lanes[size_t(k)].x; }
glm::vec3 lane_at(const Centre& P, int k, float x, float down, float up) { return P.at + glm::vec3(lane_x(P, k) + x, kFloor + up, P.rig.lanes[size_t(k)].z - down); }
// a pin: its foot on the boards, tipped about it, lifted by the machine
glm::mat4 pin_at(const Centre& P, int lane, const party::Pin& p, float lift) {
    const glm::vec3 foot = lane_at(P, lane, p.at.x, party::kHeadAt + p.at.y, lift + party::kPinR * 0.9f * std::sin(p.tilt));
    const glm::vec3 axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(p.way.x, 0.0f, -p.way.y));
    glm::mat4 M = glm::translate(glm::mat4(1.0f), foot);
    if (p.tilt > 0.001f && glm::length(axis) > 0.1f) M = glm::rotate(M, p.tilt, glm::normalize(axis));
    return M;
}
// the guests' ball: in the hand, over the line, down the boards, into the pit
// (the film's camera runs down the lane behind the ball: how much a lane's clock is ahead)
double thrown_then(int lane) {
    static const auto told = [] {
        std::pair<int, double> r{ -1, 0.0 }; int k = -1; double at = 0.0;
        if (const char* e = std::getenv("VIBE_TEST_PARTY_ROLL"); e && std::sscanf(e, "%d,%lf", &k, &at) == 2)      // VIBE_TEST_PARTY_ROLL=<lane>,<second of anim_time_>: that lane's guest begins a throw then, and every pin goes over
            for (int i = 0; i < 400; ++i) {
                const double off = double(i) * double(party::kBall) - double(party::roll_at(k, at).t) + 1e-3;
                if (const party::Roll q = party::roll_at(k, at + off); q.ball == 0 && party::fall(0x3FFu, party::shot_of(q.key, 0, 0x3FFu)) == 0u) { r = { k, off }; break; }
            }
        return r;
    }();
    return told.first == lane ? told.second : 0.0;
}
// A GUEST WHO BOWLS: where he is on his turn (engine/party_bowler.h), and the body as it is drawn there
struct Turn { party::Bowler b; glm::vec3 feet{ 0.0f }; glm::mat4 body{ 1.0f }; bool idle = false, more = true; };
Turn guest_turn(const Centre& P, int k, const anim::IAnimationRuntime& rt) {
    const party::Lane& L = P.lanes[size_t(k)]; const party::Roll& r = P.rolls[size_t(k)]; const glm::vec3 own = P.own[size_t(k)];
    const bowler_pose::Take& c = bowler_pose::take(rt, 0); const glm::vec3 end = c.ok() ? own * c.go.back() : glm::vec3(0.0f);
    Turn g; g.idle = L.idle(); g.more = r.ball == 1 || L.after != 0;
    g.b = party::bowler_at(r.t, k, g.idle, g.more, { end.x, -end.z });
    g.feet = P.at + P.rig.lanes[size_t(k)] + glm::vec3(g.b.at.x, 0.0f, g.b.at.y);
    if (g.b.does == party::Bowler::Does::Throw && c.ok()) g.feet += own * c.at(c.go, g.b.t);
    g.body = glm::rotate(glm::translate(glm::mat4(1.0f), g.feet), -g.b.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, party::kBehind));
    return g;
}
bool guest_ball(const Centre& P, int k, const party::Lane& L, const party::Roll& r, const anim::IAnimationRuntime& rt, glm::mat4& M) {
    using Does = party::Bowler::Does;
    const Turn g = guest_turn(P, k, rt); const glm::vec3 own = P.own[size_t(k)], line = P.at + P.rig.lanes[size_t(k)]; const bowler_grip::Grip& grip = P.grip[size_t(k)];
    const bowler_pose::Take& c = bowler_pose::take(rt, 0);
    const auto in_hand = [&](const bowler_pose::Held& h) { M = glm::translate(glm::mat4(1.0f), glm::vec3(g.body * glm::vec4(own * h.ball, 1.0f))) * glm::mat4(glm::mat3(g.body) * h.turn); return true; };
    if (g.b.does == Does::Take) return in_hand(bowler_pose::taken(bowler_pose::take(rt, 1), g.b.t, glm::vec3(0.0f, party::kReturnY, -party::kTakeReach) / own, grip));
    if (g.b.does == Does::Hold || g.b.does == Does::Carry) return in_hand(bowler_pose::swung(c, 0.0f, grip));
    if (g.b.does == Does::Throw && g.b.t < party::kThrowRelease) return in_hand(bowler_pose::swung(c, g.b.t, grip));
    // (on the return: out of the hood, till it is taken - and through a turn without a ball)
    if (g.idle || r.t > party::kReturnAt) {
        const glm::vec3 q = party::returned(k, g.idle ? 1e9f : r.t);
        // (it comes to lie as he will take it)
        const glm::mat4 lies = glm::rotate(glm::mat4(1.0f), -party::to_return(k) * 1.5707963f, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::mat4(bowler_pose::swung(bowler_pose::take(rt, 1), party::kTakeS, grip).turn);
        M = glm::rotate(glm::translate(glm::mat4(1.0f), line + q), (q.z - party::returned(k).z) / party::kBallR, glm::vec3(1.0f, 0.0f, 0.0f)) * lies; return true;
    }
    if (r.t > party::kRelease + party::kRollS + 0.55f) return false;
    // (where it left the hand: the body at that moment)
    const glm::vec3 from = P.at + P.rig.lanes[size_t(k)] + glm::vec3(party::kBowlerX, 0.0f, party::kRunUp + party::kBehind);
    const bowler_pose::Held let_go = bowler_pose::swung(c, party::kThrowRelease, grip);
    const glm::vec3 hand = c.ok() ? from + own * (c.at(c.go, party::kThrowRelease) + let_go.ball) : from + glm::vec3(0.0f, 0.3f, -3.1f);
    const float u = (r.t - party::kRelease) / party::kRollS;
    glm::vec3 p;
    if (u < 1.0f) {
        const float gone = line.z - hand.z, dist = party::kHeadAt - 0.45f, d = gone + (dist - gone) * (0.94f * u + 0.06f * u * u);
        const float x = party::ball_x(L.shot, hand.x - line.x, u);
        const float fly = r.t - party::kRelease, y = std::max(party::kBallR - (std::abs(x) > party::kHalfLane ? 0.07f : 0.0f), hand.y - line.y - 4.9f * fly * fly);
        p = glm::vec3(line.x + x, line.y + y, line.z - d);
    } else {
        if (L.rack.ball.y > party::kDeckEnd) return false;
        p = lane_at(P, k, L.rack.ball.x, party::kHeadAt + L.rack.ball.y, party::kBallR - (L.rack.gutter ? 0.07f : 0.0f));
    }
    M = glm::rotate(glm::translate(glm::mat4(1.0f), p), -(hand.z - p.z) / party::kBallR, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::mat4(let_go.turn);
    return true;
}
const char* say_of(int down, int left, bool first) { return left == 0 ? (first ? "STRIKE" : "SPARE") : down == 0 ? "GUTTER" : nullptr; }
// THE FOG MACHINES (the owner: "a bit of smoke (use fluid dynamics system we have)"): two at the lip of the stage blow into the finest grids of
// the smoke volume (engine/smoke_volume.h), which is the club's while the player is down there - no car can be seen from the cellar. The room
// has no wind and no sun: `room` hands the march the club's own lamps instead (smoke_march.frag "IN A ROOM").
const glm::vec3 kBack[] = { { -1.5f, kLowY + 2.3f, -48.3f }, { 4.0f, kLowY + 2.7f, -48.3f }, { 9.5f, kLowY + 2.3f, -48.3f } }, kBackDir = glm::normalize(glm::vec3(0.0f, -0.05f, 1.0f));      // (the back light: Show::back)
void club_smoke(Centre& P, float dt) {
    smokevol::Inputs& sv = smokevol::inputs();
    // (it thins away over two seconds when the eye leaves or the club shuts, and gathers as slowly: it was gone from one frame to the next)
    static float share = 0.0f; const bool lit = P.there && P.eye == Zone::Club && P.show > 0.02f;
    share = std::clamp(share + (lit ? dt / 1.2f : -dt / 2.0f), 0.0f, 1.0f);
    const bool want = P.there && share > 0.0f && sv.volume && !P.rig.fogs.empty();
    if (want != P.smoking) { sv.floor.clear(); sv.floor_field.clear(); P.smoking = want; }      // (the ground's heights kept for the grids are the car park's, five metres up)
    sv.room.on = want;
    if (!want) return;
    const glm::vec3 mid = P.at + glm::vec3(4.0f, kLowY, -39.9f);      // (the finest grid from behind the machines' mouths to past the floor's middle)
    sv.on = true; sv.boxes.clear(); sv.lamps.clear(); sv.src.clear();
    sv.car = mid; sv.focus = sv.focus_outer = sv.focus_field = mid + glm::vec3(0.0f, 1.3f, 0.0f); sv.floor_y = sv.floor_d = mid.y; sv.floor_n = glm::vec3(0.0f, 1.0f, 0.0f);
    static float mouth[4]{};      // (the light in each machine's mouth: it dies slowly - put out with the blast it took the whole cloud with it)
    static float amount = 0.0f; amount += (P.now.smoke * P.show - amount) * (1.0f - std::exp(-2.0f * dt));
    for (size_t i = 0; i < P.rig.fogs.size() && i < 4; ++i) {
        // (2026-12-23, the owner: "blown from the smoke machine towards the dance floor .. a narrow fast beam, expanding and slower at the
        //  floor".) A free jet out of a 7 cm mouth: 1.5 s of blast every 5 s, the two in turn; then what hangs goes on by itself.
        const double cyc = std::fmod(P.t + 2.5 * double(i), 5.0);
        mouth[i] = cyc < 1.4 ? std::min(1.0f, mouth[i] + dt / 0.12f) : mouth[i] * std::exp(-0.9f * dt);
        if (cyc > 1.7) continue;
        const float blast = float(glm::smoothstep(0.0, 0.10, cyc) * (1.0 - glm::smoothstep(1.4, 1.7, cyc)));
        const float sweep = 0.05f * float(std::sin(P.t * 0.5 + 3.1 * double(i))) + 0.012f * float(std::sin(P.t * 23.0 + double(i))), c = std::cos(sweep), s = std::sin(sweep);
        const glm::vec3 f = P.rig.fogs[i].dir, way = glm::normalize(glm::vec3(f.x * c - f.z * s, f.y + 0.010f * float(std::sin(P.t * 17.0)), f.x * s + f.z * c));
        const float u0 = (11.0f + 7.0f * amount) * blast;
        if (u0 > 1.0f) sv.src.push_back(smokevol::jet_source(P.at + P.rig.fogs[i].at, way, u0, 0.07f, (1.1f + 0.9f * amount) * blast, smokevol::jet_head(11.0f + 7.0f * amount, float(cyc))));
    }
    sv.wheels = int(sv.src.size());
    auto& R = sv.room; R.n = 0;
    const auto lamp = [&](glm::vec3 at, glm::vec3 dir, glm::vec3 col, float outer, float inner, float reach) { if (R.n < smokevol::kRoomLamps && glm::dot(col, col) > 1e-5f) R.lamp[size_t(R.n++)] = { at, reach, dir, std::cos(glm::radians(outer)), col, std::cos(glm::radians(inner)) }; };
    // (a lamp in each machine's mouth, along its blast: the beam is seen from where it leaves)
    for (size_t i = 0; i < P.rig.fogs.size() && i < 4; ++i) lamp(P.at + P.rig.fogs[i].at - P.rig.fogs[i].dir * 0.15f, P.rig.fogs[i].dir, (0.90f * P.now.a + 0.10f * glm::vec3(0.8f, 0.9f, 1.0f)) * (3.5f * P.show * mouth[i]), 26.0f, 6.0f, 9.0f);
    // (the wall behind the booth, low through the smoke: who stands before it is a cut-out)
    for (const glm::vec3& w : kBack) if (P.now.back > 0.01f) lamp(P.at + w, kBackDir, P.now.a * (15.0f * P.now.back * P.show), 64.0f, 22.0f, 27.0f);
    if (P.now.strobe > 0.01f) for (size_t i = 0; i < P.rig.strobes.size(); i += 2) lamp(P.at + P.rig.strobes[i], glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.97f, 0.94f) * (7.0f * P.now.strobe * P.show), 82.0f, 30.0f, 18.0f);
    for (size_t k = 0; k < P.rig.heads.size() && k < 12; ++k) lamp(P.at + P.rig.heads[k], P.head_dir[k], P.head_col[k] * 34.0f, 11.0f, 4.0f, 16.0f);
    for (size_t k = 0; k < P.rig.pars.size() && k < 8; ++k) lamp(P.at + P.rig.pars[k].at, P.rig.pars[k].dir, P.par_col[k] * 6.0f, 44.0f, 14.0f, 14.0f);
    // (what the smoke throws on from cloud to cloud follows the look over half a second: a cloud does not go out like a lamp)
    static glm::vec3 slow{ 0.0f };
    slow += ((P.now.a + P.now.b) * (P.show * (0.05f * P.now.floor + 0.06f * P.now.pars + 0.03f * P.now.laser + 0.035f * P.now.back + 0.02f * P.now.heads)) + glm::vec3(0.16f, 0.03f, 0.9f) * (0.16f * P.now.uv * P.show) - slow) * (1.0f - std::exp(-2.2f * dt));
    R.ambient = slow + glm::vec3(0.30f * P.now.strobe * P.show) + glm::vec3(0.003f, 0.002f, 0.004f);
    R.share = glm::smoothstep(0.0f, 1.0f, share); R.haze = 0.020f + 0.022f * amount;
}
}  // namespace

double PartyCity::party_beats() const { return S().beats; }
party::dj::Now PartyCity::party_dj_now() const { const Centre& P = S(); return party::dj::now(P.beats, energy_of(P) == party::Energy::Drop, P.desk); }
bool PartyCity::party_dancing() const { return S().dances; }
// THE PLAYER BOWLS as the guests do (people/bowler_pose.h). While he aims he stands at the mark behind the line, the ball before him in both hands
// (party_steer walks him there; back lets him off); E starts the run-up, `kRunFrom` into the clip - the standing still before it is his aiming.
constexpr float kRunFrom = 0.5f;
constexpr float kHandX = 0.22f;                                   // (how far to his right the ball leaves the hand)
PlayerBowl PartyCity::party_player_bowl() const {
    Game& G = S().game; PlayerBowl b;
    if (!G.by || (G.at != Game::At::Aim && G.at != Game::At::Swing && G.at != Game::At::Rolls)) return G.shown = b;
    b.on = true; b.throws = G.at != Game::At::Aim && G.run < party::kThrowS;
    // (between two ticks of his feet, as he is drawn)
    b.t = G.at == Game::At::Aim ? -party::kThrowRelease : b.throws ? std::max(kRunFrom, G.run - (1.0f / 120.0f) + eng.physics_accumulator_) - party::kThrowRelease : G.t;
    return G.shown = b;
}
void PartyCity::party_bowler_size(int id, glm::vec3 own, const bowler_grip::Grip& grip) {
    Centre& P = S(); const int i = id - hotel_cast::party;
    if (i >= 0 && i < int(P.rig.cast.size()) && P.rig.cast[size_t(i)].role == Role::Bowl && size_t(P.rig.cast[size_t(i)].a) < P.own.size()) { P.own[size_t(P.rig.cast[size_t(i)].a)] = own; P.grip[size_t(P.rig.cast[size_t(i)].a)] = grip; }
}
void PartyCity::party_steer(game::PlayerInput& pin, float dt) {
    Centre& P = S(); Game& G = P.game;
    if (!P.there || !G.by || G.lane < 0 || (G.at != Game::At::Aim && G.at != Game::At::Swing && G.at != Game::At::Rolls)) return;
    const auto still = [&] { pin.fwd = pin.back = pin.left = pin.right = pin.jump = pin.sprint = pin.crawl = false; pin.ax = pin.ay = 0.0f; };
    glm::vec3& at = eng.player_.position; const float c = std::cos(eng.player_.yaw), s = std::sin(eng.player_.yaw);
    if (G.at != Game::At::Aim && G.run < party::kThrowS) {        // the run-up: his feet go as the clip's do
        still(); G.run += dt; eng.player_.yaw += std::remainder(G.yaw - eng.player_.yaw, 6.2831853f) * std::min(1.0f, 7.0f * dt);
        const bowler_pose::Take& k = bowler_pose::take(*eng.anim_set_.runtime, 0); if (!k.ok()) return;
        const glm::vec3 go = game::Player::kBodyScale * (k.at(k.go, G.run) - k.at(k.go, kRunFrom)); const float cy = std::cos(G.yaw), sy = std::sin(G.yaw);
        at.x = G.from.x + cy * go.x - sy * go.z; at.z = G.from.y + sy * go.x + cy * go.z;
        eng.player_.velocity.x = eng.player_.velocity.z = 0.0f;
        return;
    }
    const glm::vec3 d = at - P.at - P.rig.lanes[size_t(G.lane)]; const glm::vec2 keys = pin.move_axis();
    if (G.at == Game::At::Aim && keys.y < -0.5f && c > 0.7f && d.z > party::kRunUp - 0.15f) { G = {}; return; }      // (he walks off)
    glm::vec2 w(0.0f, party::kRunUp - d.z);                       // to the mark; aside as he likes, over his own lane
    if (d.x < -0.62f || d.x > 0.22f) w.x = std::clamp(party::kBowlerX - d.x, -0.4f, 0.4f); else w.x = 0.35f * keys.x * (c > 0.0f ? 1.0f : -1.0f);
    if (std::abs(w.y) < 0.03f) w.y = 0.0f;
    const float far_ = glm::length(w); still();
    if (far_ > 0.02f) { w *= std::clamp(far_ * 2.0f, 0.16f, 0.8f) / far_; pin.ax = w.x * c + w.y * s; pin.ay = w.x * s - w.y * c; }
}
// the ball in the player's hand, in the world, on the body as it was just posed
glm::mat4 PartyCity::player_ball(const PlayerBowl& b, bool first_person) const {
    const auto lies = [](const glm::mat4& body, const bowler_pose::Held& h) {
        const glm::mat3 R(glm::normalize(glm::vec3(body[0])), glm::normalize(glm::vec3(body[1])), glm::normalize(glm::vec3(body[2])));
        return glm::translate(glm::mat4(1.0f), glm::vec3(body * glm::vec4(h.ball, 1.0f))) * glm::mat4(R * h.turn);
    };
    if (!first_person) return lies(eng.body_model_, bowler_pose::swung(bowler_pose::take(*eng.anim_set_.runtime, 0), b.throws ? b.t + party::kThrowRelease : 0.0f, eng.sys<BodySys>().own_grip()));
    const partyplay::Hand h = partyplay::own_bowler(b.t, true);
    return lies(glm::rotate(glm::translate(glm::mat4(1.0f), eng.player_.position - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f)), -eng.player_.yaw, glm::vec3(0.0f, 1.0f, 0.0f)), bowler_pose::seen(h.grip, h.fingers, h.palm, h.weight, h.both, b.t, eng.sys<BodySys>().own_grip()));
}
float aim_x(float x) { return std::clamp(x + kHandX, -0.48f, 0.48f); }      // (where over the line the ball goes, from where he stands)
constexpr int kDanceOrder[] = { 29, 27, 31, 33, 35, 37, 4, 6, 11, 14, 12, 8, 5, 15, 9, 16, 13, 10, 18, 22 }, kDances = int(sizeof(kDanceOrder) / sizeof(kDanceOrder[0]));      // (party_floor.h kMoves: a groove first, the wilder ones as he asks for the next)
uint8_t PartyCity::party_dance_net() const { const Centre& P = S(); return P.dances ? uint8_t(1 + P.dance_n % kDances) : uint8_t(0); }
PlayerDance PartyCity::party_dance_of(uint8_t dance, uint32_t who) const {
    if (!dance || dance > kDances) return {};
    const int m = kDanceOrder[dance - 1]; return { party::kMoves[m].clip, party::move_share(m, who, S().beats) };
}
PlayerDance PartyCity::party_player_dance() const { return party_dance_of(party_dance_net(), 7u); }
// (2026-12-24: who came to go out - the club, the restaurant, the queue at the door; not those who work there)
bool PartyCity::party_dressed(int id) const {
    const Centre& P = S(); const int i = id - hotel_cast::party;
    if (i < 0 || i >= int(P.rig.cast.size()) || i >= hotel_cast::partySize) return false;
    const party::Cast& c = P.rig.cast[size_t(i)];
    return (!party::staff(c.role) || c.role == Role::Dj) && c.role != Role::Bouncer && (c.zone == Zone::Club || c.zone == Zone::Top || c.role == Role::Queue || c.role == Role::Come);
}
bool PartyCity::party_indoors() const { const Centre& P = S(); return P.there && P.indoors; }
// (east of x 21.5 is the foot of the stair up to the street doors: from there the outside may show)
bool PartyCity::party_sealed() const { static const bool no = std::getenv("VIBE_NO_CELLAR_SKIP") != nullptr; const Centre& P = S(); return !no && P.there && P.whole && P.eye == Zone::Club && P.eyep.y - P.at.y < -1.5f && P.eyep.x - P.at.x < 21.5f; }      // VIBE_NO_CELLAR_SKIP=1: the outside is drawn round the club's cellar as before 2026-12-23 (to compare)
float PartyCity::party_cellar_lamps(const glm::vec3& at) const {
    const Centre& P = S(); const glm::vec3 p = at - P.at;
    if (!P.there || P.club < 0.02f || p.y > -0.6f || p.y < -7.0f || p.x < -10.6f || p.x > 18.0f || p.z > -17.6f || p.z < -49.8f) return 1.0f;
    return glm::mix(1.0f, 0.07f + 0.93f * P.now.still, P.show);      // (a dark look is dark: the shelves of the bar were as bright in it as in any other)
}
bool PartyCity::party_crowd() const { const Centre& P = S(); return P.there && (P.eye == Zone::Club || (P.eye == Zone::Top && P.indoors)); }
void PartyCity::party_at_doors(const std::function<void(glm::vec3 pos, glm::vec3 velocity)>& each) const {
    const Centre& P = S();
    if (!P.there || off() || P.alarm >= 0.0f || !party::club_open(P.hours) || P.t - P.comers_t > 1.0) return;
    for (const party::Comers::Now& n : P.comers.now)
        if (n.stop < 0 && n.pos.z > -19.0f && n.pos.z < -9.0f) each(P.at + n.pos, n.speed * glm::vec3(std::sin(n.yaw), 0.0f, -std::cos(n.yaw)));
}
void PartyCity::party_frighten(glm::vec3 at) {
    Centre& P = S();
    if (!P.there || P.alarm >= 0.0f) return;
    const glm::vec3 d = at - P.at;
    if (std::abs(d.x) > 60.0f || d.z < -66.0f || d.z > 24.0f) return;
    P.alarm = 0.0f; P.scared = party::zone_of(d.y - 1.0f);
}

void PartyCity::party_people_views(std::vector<npc::View>& views, float dt) {
    Centre& P = S();
    if (!P.there || off() || views.empty()) return;
    hotel_cast::pad(views, hotel_cast::party);
    npc::NavQuery* nav = P.alarm >= 0.0f ? eng.sys<TownWorkSys>().nav_query() : nullptr;
    const glm::vec3 eye = P.eyep - P.at;
    int asked = 0;
    // THE DANCE FLOOR (engine/party_floor.h): stepped while the eye is in the club; who comes in finds it as it would be by now
    std::vector<int> dancer(P.rig.cast.size(), -1);
    const party::Energy energy = energy_of(P);
    if (P.eye == Zone::Club && !P.floor.body.empty()) {
        for (size_t k = 0; k < P.floor.body.size(); ++k) dancer[size_t(P.floor.body[k].cast)] = int(k);
        const glm::vec3 me = eng.player_.position - P.at; const bool here = me.y < -2.0f && me.x > P.floor.lo.x - 7.0f && me.x < P.floor.hi.x + 5.0f;
        if (P.t - P.floor_t > 1.0) P.floor.place(P.beats, energy);
        else P.floor.step(P.beats, dt, energy, glm::vec3(me.x, me.z, here ? (P.dances ? 0.85f : 0.62f) : 0.0f), P.dances);
        P.floor_t = P.t;
    }
    // WHO COMES AND GOES (engine/party_comers.h): by the clock, and round the player who stands in their way
    if (P.alarm < 0.0f && !P.comers.body.empty()) {
        const glm::vec3 me = eng.player_.position - glm::vec3(0.0f, 0.9f, 0.0f) - P.at;
        if (P.t - P.comers_t > 1.0) P.comers.place(P.t); else P.comers.step(P.t, dt, me, !eng.jeep_driving());
        P.comers_t = P.t;
    }
    // (the stair's shaft and its lobby are one room to the eye: who is on the stair sees who stands at its foot, and the other way about)
    const bool on_stair = eye.x > 18.0f && eye.x < 30.2f && eye.z < -14.0f && eye.z > -29.5f && eye.y < 3.5f, at_door = P.eye == Zone::Street && glm::distance(eye, glm::vec3(24.0f, 1.8f, -14.0f)) < 14.0f, sealed = party_sealed();
    for (int i = 0; i < int(P.rig.cast.size()) && i < hotel_cast::partySize; ++i) {
        const party::Cast& c = P.rig.cast[size_t(i)];
        npc::View v;
        v.id = uint16_t(views.size()); v.kind = npc::Kind::Person; v.car = npc::kNoCar;
        v.pos = P.at + c.at; v.aim = P.at + c.aim; v.yaw = c.yaw; v.pose = npc::Pose::Stand;
        const uint32_t w = uint32_t(i) * 2654435761u >> 7;
        // who can be seen from where the eye is: the cellar only from the cellar, a floor's people not through its ceiling
        const bool seen = P.eye == Zone::Club ? c.zone == Zone::Club
                        : c.zone != Zone::Club && !(P.indoors && P.eye == Zone::Top && c.zone == Zone::Hall) && !(P.indoors && P.eye == Zone::Hall && c.zone == Zone::Top && c.at.x > -11.0f);
        v.hidden = !seen || !party::there(c, i, P.hours);
        if (on_stair && c.zone == Zone::Club && c.at.x > 18.2f && c.at.z < -28.8f) v.hidden = !party::there(c, i, P.hours);
        v.look = uint8_t(0x20 | int(w & 15u));      // (who dressed up - party_dressed - wears the "club" rows of wear.txt; until 2026-12-24 a third of them came in office wear and a third as they walk the street)
        if (party::staff(c.role) && c.role != Role::Dj) v.look = uint8_t((c.zone == Zone::Hall ? 0xC8 : 0xC0) | int(w & 7u));      // (the hall: the shops' staff outfit; club and restaurant: black, npc.h is_house_staff)
        if (c.role == Role::Bouncer) {      // two different broad men: the first of the eight looks who is one, and is not the other
            static int who[2] = { -1, -1 }, face[2] = { -2, -2 }; const int s = c.a ? 1 : 0;
            for (int k = 0; k < 8 && who[s] < 0; ++k) {
                const PersonLook L = people_look((uint32_t(v.id) << 8 | 0xC0u | uint32_t(k)) + 1u, uint8_t(npc::Dress::Office));
                if (!L.female && L.mh != face[1 - s]) { who[s] = k; face[s] = L.mh; }
            }
            v.look = uint8_t(0xC0 | (who[s] < 0 ? 2 + s : who[s]));
        }
        const float own = 40.0f * party::hash01(uint32_t(i), 81u);
        using namespace partyplay;
        switch (c.role) {
        case Role::Clerk: v.pose = npc::Pose::Work; v.style = 1; break;
        case Role::Chef: v.pose = npc::Pose::Work; v.style = 0; break;
        case Role::Waiter: v.style = 0; break;
        case Role::Watch: case Role::Sit: v.pose = npc::Pose::Sit; v.style = 0; break;
        case Role::Dine: v.pose = npc::Pose::Sit; v.style = uint8_t(w % 5u < 3u ? 2 : 3); if (c.zone == Zone::Club || c.aim.y - c.at.y > 0.325f || i % 2) { v.style = 0; v.item = uint8_t(npc::Item::Cup); v.aim.y -= 0.10f; } break;      // (on a stool, and below: a drink before them, `aim` where it stands)
        case Role::Arcade: v.style = kArcade; break;
        case Role::Pool: v.style = kPool; v.act_t = std::fmod(eng.anim_time_ + own, 5.967f * 3.0f); if (v.act_t > 5.967f) v.style = kCue; break;      // (a shot, then a look at what it did)
        case Role::Cue: v.style = kCue; break;
        case Role::Dj: {      // (a young man of the cast: the first look that is one)
            static int look = -1;
            for (int k = 0; k < 32 && look < 0; ++k) {      // (2026-12-24: in the club's clothes as well - a dark shirt; he stood there in shorts and slippers)
                const PersonLook L = people_look((uint32_t(v.id) << 8 | uint32_t(0x20 | (k & 15) | (k >> 4 & 1) << 7)) + 1u, uint8_t(npc::Dress::Civilian) | kDressClub);
                if (!L.female && (L.mh == 2 || L.mh == 42 || L.mh == 43 || L.mh == 47)) look = 0x20 | (k & 15) | (k >> 4 & 1) << 7;
            }
            if (look >= 0) v.look = uint8_t(look);
            v.style = kDj; break; }
        case Role::Shake: {      // (a round of its own behind the bar: engine/party_centre.h barman_at)
            const party::Barman b = party::barman_at(party::bar_clock(i, P.t));
            v.pos += glm::vec3(std::cos(c.yaw), 0.0f, std::sin(c.yaw)) * b.along; v.yaw = c.yaw + b.turn; v.act_t = b.t;
            v.aim = v.pos + glm::vec3(std::sin(v.yaw), 1.25f, -std::cos(v.yaw));
            if (b.doing == party::Bar::Walk) { v.pose = npc::Pose::Walk; v.speed = b.speed; v.style = 0; if (b.glass) v.item = uint8_t(npc::Item::Cup); }
            else v.style = b.doing == party::Bar::Shake ? kShake : b.doing == party::Bar::Draw ? kTap : b.doing == party::Bar::Serve ? kServe : b.doing == party::Bar::Shelf ? kShelf : uint8_t(7);      // (7: on his way round he only looks where he is going - he took up a posture for that half second)
            if (b.doing == party::Bar::Serve) v.aim.y = v.pos.y + (b.t < 1.4f ? 1.1f : 1.45f);
            break; }
        case Role::Fresh: {      // (2026-12-24, the owner: "females at gents wc and males at women wc": a look drawn by chance; now the first of the 32 of the room's own sex, from the person's own on)
            static int look[4] = { -1, -1, -1, -1 }, face[4] = { -2, -2, -2, -2 }; int& own_look = look[c.a & 3];      // (and not the face of the one beside)
            for (int n = 0; n < 32 && own_look < 0; ++n) {
                const uint32_t k = (w + uint32_t(n)) & 31u, l = 0x20u | (k & 15u) | (k >> 4) << 7;
                const PersonLook L = people_look((uint32_t(v.id) << 8 | l) + 1u, uint8_t(npc::Dress::Civilian) | kDressClub);
                if (L.female == party::ladies(c) && L.mh != face[(c.a & 3) ^ 1]) { own_look = int(l); face[c.a & 3] = L.mh; }
            }
            if (own_look >= 0) v.look = uint8_t(own_look);
            v.style = c.a % 3 == 0 ? kWash : uint8_t(1); break; }

        case Role::Tap: v.style = kTap; break;
        case Role::Come: {
            const int k = P.comer[size_t(i)]; if (k < 0) { v.hidden = true; break; }
            const party::Comers::Body& b = P.comers.body[size_t(k)]; const party::Comers::Now& n = P.comers.now[size_t(k)];
            static constexpr uint8_t kManner[8] = { 0, 1, 6, 7, 8, 9, 14, 15 };      // (no hands in the pockets and no phone on a stair with a rail: npc.h `look % 8`)
            v.look = uint8_t(0x20 | kManner[w & 7u] | (w >> 3 & 1u) << 7);
            v.pos = P.at + n.pos; v.yaw = n.yaw; v.aim = v.pos + glm::vec3(3.0f * std::sin(n.yaw), 1.45f, -3.0f * std::cos(n.yaw));
            const bool below = n.pos.y < -0.8f;
            v.hidden = !party::there(c, i, P.hours) || (P.eye == Zone::Club ? sealed && !below : on_stair || at_door ? false : below || P.eye != Zone::Street);
            if (n.stop < 0 && n.speed > 0.12f) { v.pose = npc::Pose::Walk; v.speed = n.speed; v.style = 0; break; }
            const bool two = std::any_of(P.comers.body.begin(), P.comers.body.end(), [&](const auto& o) { return o.party == b.party && o.slot != b.slot; });
            if (n.stop < 0) { v.style = 0; break; }
            if (n.stop == 1 && n.pos.z > -39.5f) { v.style = 7; v.aim = P.at + kLobbyBall; break; }      // (under the great ball: a look up at it)
            if (n.stop == 1) { v.style = 0; break; }                                                      // (at the cloakroom's counter)
            v.style = two ? uint8_t(6) : n.stop == 0 ? uint8_t(3) : kSway;
            break; }
        case Role::Dance: {
            v.style = kDance; const int k = dancer[size_t(i)]; if (k < 0) break;
            const party::Floor::Body& b = P.floor.body[size_t(k)]; const party::Goal& g = b.goal; const uint32_t who_ = uint32_t(i);
            v.pos.x = P.at.x + b.at.x; v.pos.z = P.at.z + b.at.y; v.yaw = b.yaw + g.spin;
            const bool off_floor = b.at.x < -1.1f || b.at.x > 9.1f || b.at.y > -28.5f || b.at.y < -38.7f;
            v.pos.y = P.at.y + (off_floor ? kLowY : c.at.y);
            if (g.look >= 0) { const glm::vec2 o = P.floor.body[size_t(g.look)].at; v.aim = P.at + glm::vec3(o.x, c.at.y + 1.58f, o.y); }
            else if (g.look == -3) v.aim = P.eyep + glm::vec3(0.0f, -0.05f, 0.0f);
            else if (g.look == -1) v.aim = P.at + glm::vec3(P.floor.booth.x, kLowY + 2.1f, P.floor.booth.y);
            else v.aim = v.pos + glm::vec3(2.0f * std::sin(v.yaw), 1.35f, -2.0f * std::cos(v.yaw));
            if (b.walks && b.go > 0.18f) { v.pose = npc::Pose::Walk; v.speed = b.go; v.style = 0; if (g.doing == party::Doing::Drink) v.item = uint8_t(npc::Item::Cup); break; }
            if (g.doing == party::Doing::Bar) { v.style = 6; break; }
            const int m = g.doing == party::Doing::Clap ? party::pick(party::Kind::Clap, 0.0f) : g.doing == party::Doing::Drink ? (party::hash01(who_, 143u) < 0.5f ? 0 : 2) : party::move_of(who_, P.beats, energy, party::peak(P.hours));
            if (g.doing == party::Doing::Drink) v.item = uint8_t(npc::Item::Cup);
            v.act_t = party::pack_move(m, party::hash01(who_ * 17u + uint32_t(long(P.beats / 32.0) & 0xFFFF), 141u) < 0.5f, party::move_share(m, who_, P.beats));
            break; }
        case Role::Sway: v.style = i % 4 == 3 ? kSway : uint8_t(6); if (i % 3 != 1) v.item = uint8_t(npc::Item::Cup); break;      // (in twos, threes and fours round a table: tools/party/party_dj.py)
        case Role::View: v.style = i % 2 ? uint8_t(6) : uint8_t(1); break;
        case Role::Queue: v.style = i % 3 == 0 ? uint8_t(3) : i % 3 == 1 ? uint8_t(6) : uint8_t(1); break;
        case Role::Bouncer: {      // the pair on the door: arms folded, hands clasped, now and then a hand up - and for a guest a nod inside
            const float t = std::fmod(eng.anim_time_ + own, 31.0f);
            const bool guest = glm::distance(P.eyep, v.pos) < 4.5f;
            v.style = c.a == 0 ? kFold : kClasp;
            if (c.a == 1 && t < 4.9f) { v.style = kStop; v.act_t = t; }
            if (c.a == 0 && t > 6.0f && t < 9.9f) { v.style = kWave; v.act_t = t - 6.0f; }
            if (guest) { const glm::vec3 d = P.eyep - v.pos; v.yaw = std::atan2(d.x, -d.z); }
            break; }
        case Role::Bowl: {
            const size_t k = size_t(std::clamp(c.a, 0, int(P.lanes.size()) - 1));
            if (k >= P.lanes.size()) break;
            const party::Lane& L = P.lanes[k]; const party::Roll& r = P.rolls[k];
            const bool good = L.after == 0 && !L.idle(), poor = party::count(L.before & ~L.after) < 5; const float landed = party::kRelease + party::kRollS + 0.5f;
            if (c.b == 0 && eng.anim_set_.runtime) {
                using Does = party::Bowler::Does;
                const Turn g = guest_turn(P, int(k), *eng.anim_set_.runtime);
                v.pos = g.feet; v.yaw = g.b.yaw; v.act_t = g.b.t;
                switch (g.b.does) {
                case Does::Hold: v.style = kThrow; v.act_t = 0.0f; break;
                case Does::Throw: v.style = kThrow; break;
                case Does::React: v.style = good ? kCheer : poor ? kMiss : kWatch; break;
                case Does::Take: v.style = kTake; break;
                case Does::Carry: v.style = kCarry; v.act_t = 0.0f; v.pose = npc::Pose::Walk; v.speed = g.b.speed; break;
                case Does::Walk: v.style = 0; v.act_t = 0.0f; v.pose = npc::Pose::Walk; v.speed = g.b.speed; break;
                case Does::Turn: v.style = 0; v.act_t = 0.0f; break;      // (a stand's clock says what he passes the time with, npc/pastime.h: half a second into the turn he had a cigarette)
                default: v.style = kWatch; break;
                }
                if (g.b.does == Does::Take) v.aim = P.at + P.rig.lanes[k] + party::returned(int(k)); else if (g.b.does >= Does::Turn) v.aim = v.pos + glm::vec3(3.0f * std::sin(v.yaw), 1.4f, -3.0f * std::cos(v.yaw));
            }
            else { v.style = kWatch; if (good && r.t > landed && r.t < landed + 3.9f) { v.style = kCheer; v.act_t = r.t - landed; } }
            break; }
        default: break;
        }
        // A SHOT: whoever is on that floor (and in the street) makes for the plaza; who finds no way keeps down
        if (P.alarm >= 0.0f && !v.hidden && ((c.role == Role::Come ? party::zone_of(v.pos.y - P.at.y) : c.zone) == P.scared || c.zone == Zone::Street)) {
            Flight& f = P.flight[size_t(i)];
            const float t = P.alarm - 0.1f * float((i * 7) % 16);
            if (t > 0.0f) {
                const bool sat = v.pose == npc::Pose::Sit;
                const float floor = c.zone == Zone::Club ? kLowY : c.zone == Zone::Top ? 5.9f : c.zone == Zone::Hall ? 0.3f : 0.18f;
                const glm::vec3 seat = v.pos, start = c.role == Role::Come ? v.pos : P.at + glm::vec3(c.at.x, floor, c.at.z) - glm::vec3(std::sin(c.yaw), 0.0f, -std::cos(c.yaw)) * (sat ? 0.55f : 0.0f);
                const glm::vec3 goal = P.at + glm::vec3(c.zone == Zone::Club || c.zone == Zone::Street ? 20.0f + 0.7f * float(i % 9) : -6.0f + 1.1f * float(i % 12), 0.18f, 4.0f + 1.2f * float(i % 5));
                if (nav && f.path.empty()) {
                    if (!f.request && t >= f.retry && asked < 3) { f.request = nav->request_path(start, goal, 0.3f); ++asked; }
                    if (f.request && nav->path_ready(f.request, f.path)) {
                        f.request = 0; f.retry = t + 3.0f;
                        if (f.path.size() < 2 || glm::distance(f.path.back(), goal) > 6.0f || glm::distance(f.path.front(), start) > 2.0f) f.path.clear();
                        else { f.feet = f.path.front(); f.next = 1; }
                    }
                }
                v.item = 0; v.style = 0; v.pose = npc::Pose::Stand; v.pos = f.path.empty() ? start : f.feet;
                v.mood = uint8_t(f.path.empty() ? npc::Mood::Hide : npc::Mood::Flee);
                if (sat && t < 1.4f) { v.mood = uint8_t(npc::Mood::Flee); v.pos = start; v.act = npc::Act::StandUp; v.act_t = t * npc::kActTime[int(npc::Act::StandUp)] / 1.4f; v.aim = seat; }
                else if (!f.path.empty()) {
                    float left = std::min(dt, 0.1f) * (3.0f + 0.2f * float(i % 4));
                    while (f.next < f.path.size() && left > 0.0f) {
                        const glm::vec3 leg = f.path[f.next] - f.feet; const float len = glm::length(leg);
                        if (len <= left) { f.feet = f.path[f.next++]; left -= len; continue; }
                        f.feet += leg * (left / len); left = 0.0f; v.yaw = std::atan2(leg.x, -leg.z); v.pose = npc::Pose::Run; v.speed = 3.2f;
                    }
                    v.pos = f.feet;
                    if (f.next >= f.path.size()) v.hidden = P.alarm > 14.0f;      // (gone, once out of the way)
                }
            }
        }
        views.push_back(v);
    }
    solstice::room().cast.update(views, dt, true, true);
    if (P.alarm >= 0.0f && (P.alarm += dt) > 75.0f && glm::distance(eye, glm::vec3(0.0f, 0.0f, -25.0f)) > 60.0f) { P.alarm = -1.0f; P.flight = {}; }      // (calm again, once nobody looks)
}

void PartyCity::party_tick(float dt) {
    Centre& P = S();
    if (!P.read) {
        P.read = true;
        if (off() || !place_package::record("afterglow")) return;
        const auto* site = places::home().find("afterglow");
        const auto* pk = place_package::open("afterglow");
        if (!site || !site->has_at || !pk) return;
        const res::Blob b = res::read(pk->uri("afterglow.rig"));
        if (!b.ok) { log::warnf("[party] afterglow.rig missing - the party centre stands empty"); return; }
        P.rig = party::parse(b.text()); P.at = site->at;
        static const bool none_comes = std::getenv("VIBE_NO_COMERS") != nullptr;      // nobody comes and goes at the club (party_comers.h; to measure)
        P.comers = none_comes ? party::Comers{} : party::Comers::make(P.rig); P.comer.assign(P.rig.cast.size(), -1); for (size_t k = 0; k < P.comers.body.size(); ++k) P.comer[size_t(P.comers.body[k].cast)] = int(k);
        P.floor = party::Floor::make(P.rig); P.floor.bar_lo = { -5.45f, -36.9f }; P.floor.bar_hi = { -5.15f, -27.8f };      // (along the bar, behind its stools: tools/party/party_club.py)
        for (const glm::vec2 c : { glm::vec2(-2.6f, -27.0f), glm::vec2(10.6f, -27.0f), glm::vec2(-2.6f, -40.2f), glm::vec2(10.6f, -40.2f) }) P.floor.block.push_back(glm::vec3(c, 0.62f));
        for (const glm::vec2 c : { glm::vec2(12.9f, -30.2f), glm::vec2(13.2f, -35.6f), glm::vec2(-4.5f, -26.0f), glm::vec2(6.6f, -25.4f), glm::vec2(1.2f, -24.9f) }) P.floor.block.push_back(glm::vec3(c, 0.32f));      // (the standing tables)
        P.floor.room_lo = { -5.6f, -41.6f }; P.floor.room_hi = { 11.6f, -26.6f };           // (the four columns with their shelves)
        for (size_t k = 0; k < P.rig.cast.size(); ++k) if (P.rig.cast[k].role == Role::Dj) P.dj = int(k);
        P.lanes.resize(P.rig.lanes.size()); P.rolls.resize(P.rig.lanes.size()); P.own.assign(P.rig.lanes.size(), glm::vec3(1.0f)); P.grip.assign(P.rig.lanes.size(), {}); P.last_t.assign(P.rig.lanes.size(), 0.0f); P.thrown_on.assign(P.rig.lanes.size(), 0);
        for (const auto& c : P.rig.cast) if (c.role == Role::Bowl && c.b == 0 && size_t(c.a) < P.thrown_on.size()) P.thrown_on[size_t(c.a)] = 1;
        if (int(P.rig.cast.size()) > hotel_cast::partySize) log::warnf("[party] %zu people in the rig, room for %d", P.rig.cast.size(), hotel_cast::partySize);
        log::infof("[party] %zu people, %zu lanes, %zu show lamps", P.rig.cast.size(), P.rig.lanes.size(), P.rig.heads.size() + P.rig.pars.size());
    }
    if (P.rig.cast.empty()) return;
    P.eyep = eng.player_.eye_position();
    const glm::vec3 e = P.eyep - P.at;
    P.away = glm::length(glm::max(glm::abs(glm::vec3(e.x + 2.0f, 0.0f, e.z + 32.0f)) - glm::vec3(32.0f, 0.0f, 18.0f), glm::vec3(0.0f)));
    P.there = globe::current().home && P.away < 190.0f;
    P.whole = P.there && package_whole("afterglow");
    using Parts = std::vector<CastleMeshGpu>;
    Parts* protos = static_cast<Parts*>(P.protos); Parts* parts = static_cast<Parts*>(P.parts);
    { auto stair = party::club_stair(); stair.top += P.at; eng.sys<HoldOnSys>().flight("afterglow", P.there ? &stair : nullptr); }
    if (!P.there) {
        if (P.smoking) club_smoke(P, dt);
        lights::black_light() = 0.0f;
        if (protos && P.away > 320.0f) { eng.sys<PackagesSys>().destroy_mesh_parts(*protos); delete protos; delete parts; P.protos = P.parts = nullptr; P.use.clear(); }
        if (eng.world_sound_) { if (P.music.sound) P.music.stop(*eng.world_sound_); if (P.crowd) eng.world_sound_->source_stop(P.crowd); P.crowd = 0; }
        P.game = {};
        return;
    }
    P.t += double(dt); P.hours = eng.rt_.time_of_day;
    if (static const char* th = std::getenv("VIBE_TEST_PARTY_HOUR"); th) P.hours = float(std::atof(th));      // VIBE_TEST_PARTY_HOUR=<h>: the hour the party centre's guests and lamps keep, whatever the sky's clock says (the film: a night goes over while they bowl)
    P.indoors = in_plan(e) && (e.x > -11.0f || e.y < party::kUpstairs);
    P.eye = in_plan(e) && e.y < 0.1f ? Zone::Club : in_plan(e) && e.y > party::kUpstairs ? Zone::Top : in_plan(e) ? Zone::Hall : Zone::Street;
    P.night = eng.env_ && eng.env_->night >= 0.0f ? eng.env_->night : 1.0f - glm::smoothstep(4.0f, 16.0f, eng.rt_.sun_pitch_deg);
    const auto toward = [dt](float& v, float want, float s) { v += glm::clamp(want - v, -dt / s, dt / s); };
    toward(P.club, party::club_open(P.hours) ? 1.0f : 0.0f, 3.0f); toward(P.hall, party::hall_open(P.hours) ? 1.0f : 0.0f, 3.0f);
    P.show = P.alarm > 2.0f ? 0.25f * P.club : P.club;
    // ---- the music: the room the listener is in; at the street door the club's, low
    if (eng.world_sound_) {
        const glm::vec3 door = P.at + glm::vec3(24.0f, 1.6f, -14.6f);
        const bool story = eng.sys<StorySys>().story_active();
        int room = -1; float loud = 0.0f; glm::vec3 from = P.eyep;
        auto nearest = [&](int kind) { float b = 1e9f; for (const auto& [p, k] : P.rig.speakers) if (k == kind) if (const float d = glm::distance(P.at + p, P.eyep); d < b) { b = d; from = P.at + p; } };
        if (P.eye == Zone::Club) { if (P.club > 0.5f) { room = party::peak(P.hours) ? 3 : 0; loud = 0.95f; nearest(0); } }
        else if (P.indoors && P.eye == Zone::Hall) { if (P.hall > 0.5f) { room = 1; loud = 0.42f; nearest(1); } }
        else if (P.eye == Zone::Top) { if (P.hall > 0.5f) { room = 2; loud = 0.42f; nearest(2); } }
        else if (P.club > 0.5f && glm::distance(P.eyep, door) < 34.0f) { room = party::peak(P.hours) ? 3 : 0; loud = 0.22f; from = door; }
        else if (P.hall > 0.5f && P.away < 40.0f) { room = 2; loud = 0.16f; nearest(2); }
        if (P.alarm > 1.5f && (room == 0 || room == 3)) loud = 0.0f;
        P.music.tick(*eng.world_sound_, story ? -1 : room, from, loud, dt);
        const bool club = (P.music.loaded == 0 || P.music.loaded == 3) && P.music.sound;
        const party::Disc& disc = party::disc(club && P.music.loaded == 3, club ? P.music.player.now() : 0);
        P.record = club ? P.music.player.now() + (P.music.loaded == 3 ? 0 : 1) : 0;
        // (a video capture goes slower than the sound card: by the player's seconds the floor danced several times too fast in the film)
        static const bool film = std::getenv("VIBE_SHOT_CLOCK") != nullptr;
        P.beats = club ? (film ? double(eng.anim_time_) : P.music.player.seconds()) * double(disc.bpm) / 60.0 : double(eng.anim_time_) * 122.0 / 60.0;
        if (film && club && eng.frame_number_ % 60 == 0) log::infof("[party] film: frame %llu, beat %.3f at %.1f a minute", static_cast<unsigned long long>(eng.frame_number_), P.beats, double(disc.bpm));      // (a cut on the beat)
        static const int asked = [] { const char* v = std::getenv("VIBE_TEST_PARTY_LOOK"); return v ? std::atoi(v) : -1; }(); const int forced = asked == 9 ? std::clamp((int(eng.frame_number_) - 1400) / 210, 0, 8) : asked;
        const float strobe = std::clamp(eng.rt_.club_strobe * 0.01f, 0.0f, 1.0f);
        P.now = forced == 8 ? party::look_at(party::kPeak[0], 0, 44.0 * 4.0 + std::fmod(P.beats, 16.0), strobe) : party::look_at(disc, P.record, P.beats, strobe, forced);
        if (!P.clips && eng.audio_ && P.away < 60.0f) {
            static const std::pair<ClipID, const char*> kFiles[] = { { ClipID::PartyStrike, "strike" }, { ClipID::PartyPins, "pins" }, { ClipID::PartyRoll, "roll" }, { ClipID::PartyDrop, "drop" },
                                                                     { ClipID::PartyMachine, "machine" }, { ClipID::PartyReturn, "return" }, { ClipID::PartyCrowd, "crowd" } };
            for (const auto& [id, n] : kFiles) eng.audio_->load_clip(id, std::string("assets/sounds/party/") + n + ".ogg");
            P.clips = true;
        }
        const float full = P.eye == Zone::Street ? 0.0f : party::attendance(P.eye, P.hours);
        const float want = !P.clips || P.alarm >= 0.0f ? 0.0f : full * (P.eye == Zone::Club ? 0.0f : 0.42f);      // (none in the club, 2026-12-23, the owner: "I hear people cheering in the club, its ugly": the music is all one hears there)
        P.crowd_v += (want - P.crowd_v) * std::min(1.0f, 2.0f * dt);
        if (P.crowd_v > 0.01f && !P.crowd) P.crowd = eng.world_sound_->source_start(ClipID::PartyCrowd, { 12.0f, 9000.0f, 60.0f }, true, 0.0f);
        if (P.crowd) { if (P.crowd_v > 0.008f) eng.world_sound_->source_update(P.crowd, P.eyep + glm::vec3(std::sin(float(P.t) * 0.07f) * 5.0f, 0.4f, std::cos(float(P.t) * 0.07f) * 5.0f), {}, P.crowd_v, 1.0f); else { eng.world_sound_->source_stop(P.crowd); P.crowd = 0; } }
    }
    // ---- the DJ's controls follow his hands; the player dances until he walks off
    if (P.eye == Zone::Club) party::dj::step(P.desk, P.beats, dt, energy_of(P) == party::Energy::Drop);
    static const int dance_from = [] { const char* v = std::getenv("VIBE_TEST_PARTY_DANCE"); return v ? std::atoi(v) : 0; }();      // VIBE_TEST_PARTY_DANCE=<frame>: the player dances from then on (E on the club's floor)
    if (dance_from && int(eng.frame_number_) == dance_from) P.dances = true;
    if (P.dances) {
        const float go = glm::length(glm::vec2(eng.player_.velocity.x, eng.player_.velocity.z));
        P.dance_still = go > 0.6f ? P.dance_still + dt : 0.0f;
        if (P.dance_still > 0.12f || P.eye != Zone::Club || P.alarm >= 0.0f || eng.state_ != State::Playing) P.dances = false;
    }
    // ---- the lanes
    const glm::vec3 mid = P.at + glm::vec3(-21.6f, 1.0f, -36.0f);
    const bool hall_near = P.eye != Zone::Club && glm::distance(P.eyep, mid) < kPinsEye;
    vibe::fn_part([&] {
    for (size_t k = 0; k < P.lanes.size(); ++k) {
        P.rolls[k] = party::roll_at(int(k), double(eng.anim_time_) + thrown_then(int(k)));
        const party::Roll& r = P.rolls[k];
        const bool played = P.thrown_on[k] && P.hall > 0.5f && P.alarm < 0.0f && party::there(party::Cast{ Role::Bowl, Zone::Hall, {}, 0, {}, int(k), 0 }, 0, P.hours);
        if (!hall_near || !played) { P.last_t[k] = r.t; if (!played) { P.lanes[k].key = ~0u; P.lanes[k].ball = 0; P.lanes[k].before = P.lanes[k].after = 0x3FFu; P.lanes[k].rack.set(); } continue; }
        P.lanes[k].follow(r); P.lanes[k].rack.to(r.t - party::kRelease - party::kRollS);
        const auto passed = [&](float at) { return P.last_t[k] < at && r.t >= at && r.t - P.last_t[k] < 0.5f; };
        if (eng.world_sound_ && P.clips && !P.lanes[k].idle() && P.eye == Zone::Hall) {
            const int down = party::count(P.lanes[k].before & ~P.lanes[k].after);
            if (passed(party::kRelease + 0.16f)) { eng.world_sound_->play_at(ClipID::PartyDrop, lane_at(P, int(k), 0.0f, 0.6f, 0.1f), 0.55f); eng.world_sound_->play_at(ClipID::PartyRoll, lane_at(P, int(k), 0.0f, 7.0f, 0.1f), 0.8f); }
            if (passed(party::kRelease + party::kRollS) && down > 0) eng.world_sound_->play_at(down >= 8 ? ClipID::PartyStrike : ClipID::PartyPins, lane_at(P, int(k), 0.0f, party::kHeadAt, 0.3f), down >= 8 ? 1.15f : 0.8f, 0.07f, 0.1f);
        }
        if (eng.world_sound_ && P.clips && P.eye == Zone::Hall) {
            if (passed(party::kSweepAt - 0.4f)) eng.world_sound_->play_at(ClipID::PartyMachine, lane_at(P, int(k), 0.0f, party::kHeadAt, 0.8f), 0.45f);
            if (passed(party::kSweepAt + 2.6f) && k % 2 == 0) eng.world_sound_->play_at(ClipID::PartyReturn, lane_at(P, int(k), 0.87f, -3.4f, 0.5f), 0.5f);
        }
        P.last_t[k] = r.t;
    }
    });
    // ---- the player's game
    Game& G = P.game;
    if (static const char* tb = std::getenv("VIBE_TEST_PARTY_BOWL"); tb && int(eng.frame_number_) >= std::atoi(tb) && eng.frame_number_ % 90 == 0) { const bool took = party_use(); const glm::vec3 d = eng.player_.position - P.at; log::infof("[party] bowl: %s, lane %d, state %d, player at (%.2f %.2f %.2f) of the plot", took ? "yes" : "no", P.game.lane, int(P.game.at), double(d.x), double(d.y), double(d.z)); }
    vibe::fn_part([&] {
    if (G.at != Game::At::None) {
        const glm::vec3 foot = eng.player_.position - lane_at(P, G.lane, 0.0f, 0.0f, 0.0f);
        const bool by = std::abs(foot.x) < 3.2f && foot.z > -1.5f && foot.z < 7.5f && std::abs(foot.y) < 2.5f;
        G.away = by ? 0.0f : G.away + dt; G.by = by;
        G.t += dt; G.meter = 0.5f - 0.5f * std::cos(G.t * 2.6f);
        if (G.at == Game::At::Swing && G.run >= party::kThrowRelease) {
            P.let_go = glm::vec3(G.ball[3]); G.t = 0.0f; G.at = Game::At::Rolls;
            if (eng.world_sound_ && P.clips) { eng.world_sound_->play_at(ClipID::PartyDrop, lane_at(P, G.lane, 0.0f, 0.5f, 0.1f), 0.7f); eng.world_sound_->play_at(ClipID::PartyRoll, lane_at(P, G.lane, 0.0f, 5.0f, 0.1f), 1.0f); }
        }
        if (G.at == Game::At::Rolls) {
            const float hit = G.t - G.roll_s;
            if (hit > 0.0f && hit - dt <= 0.0f && eng.world_sound_ && P.clips) {
                const int down = party::count(G.standing & ~party::fall(G.standing, G.shot));
                if (down) eng.world_sound_->play_at(down >= 8 ? ClipID::PartyStrike : ClipID::PartyPins, lane_at(P, G.lane, 0.0f, party::kHeadAt, 0.3f), 1.2f);
            }
            if (hit > 0.0f) G.rack.to(hit);
            if (hit > party::kFallS && !G.counted) {
                G.counted = true;
                const uint32_t left = G.rack.standing(); const bool first = G.standing == 0x3FFu; const int down = party::count(G.standing & ~left);
                G.score.add(down); G.last = down; G.standing = left; G.said = glfwGetTime();
                const char* s = say_of(down, party::count(left), first); G.say = s ? s : std::to_string(down) + (down == 1 ? " PIN" : " PINS");
                if (eng.world_sound_ && P.clips) eng.world_sound_->play_at(ClipID::PartyMachine, lane_at(P, G.lane, 0.0f, party::kHeadAt, 0.8f), 0.6f);
            }
            if (hit > party::kFallS + 5.0f) {
                const auto now = G.score.now();
                if (now.left == 10) G.standing = 0x3FFu;
                G.rack.set(G.standing); G.at = G.score.over() ? Game::At::Over : Game::At::Aim; G.t = 0.0f;
            }
        }
        if (G.away > 6.0f) G = {};
    }
    });
    // (the weapon away while he bowls, back in the hands when he leaves the lane)
    if (G.at != Game::At::None && G.by) {
        if (!eng.holstered_) { eng.holstered_ = true; P.put_away = true; }
        eng.flashlight_on_ = false;
    } else if (P.put_away) { P.put_away = false; eng.holstered_ = eng.inventory_.empty(); }
    // ---- the show
    const glm::vec3 floor_mid = P.at + glm::vec3(4.0f, kLowY, -33.6f);
    const float phase = float(P.beats - std::floor(P.beats)); const long bar = long(P.beats / 4.0);
    const bool below = P.eye == Zone::Club || (P.away < 12.0f && glm::distance(P.eyep, P.at + glm::vec3(24.2f, 1.0f, -20.0f)) < 12.0f);
    const int nh = int(std::min(P.rig.heads.size(), size_t(12)));
    for (int k = 0; k < nh; ++k) {
        const auto a = party::head_aim(P.now, k, nh, P.beats);
        const glm::vec3 at = P.at + P.rig.heads[size_t(k)];
        glm::vec3 f = floor_mid - at; f.y = 0.0f; f = glm::length(f) > 0.3f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f);
        const float c = std::cos(a.pan), s = std::sin(a.pan); const glm::vec3 fh(f.x * c - f.z * s, 0.0f, f.x * s + f.z * c);
        const glm::vec3 want = glm::normalize(fh * std::sin(a.tilt) - glm::vec3(0.0f, std::cos(a.tilt), 0.0f));      // (a head turns there: it does not jump)
        P.head_dir[k] = glm::dot(P.head_dir[k], P.head_dir[k]) < 0.5f ? want : glm::normalize(P.head_dir[k] + (want - P.head_dir[k]) * (1.0f - std::exp(-11.0f * dt)));
        P.head_col[k] = (P.now.look == party::Look::Sweep ? party::colour(int(bar / 2) + k / 2) : k % 2 ? P.now.b : P.now.a) * (P.show * P.now.heads * party::head_level(P.now, k, P.beats));
        const float t = std::min((at.y - floor_mid.y) / std::max(-P.head_dir[k].y, 0.12f), 16.0f);
        P.head_hit[k] = at + P.head_dir[k] * t;
    }
    for (size_t k = 0; k < P.rig.pars.size() && k < 8; ++k) P.par_col[k] = (P.now.look == party::Look::Sweep ? party::colour(int(bar / 4) + int(k) + 1) : k % 2 ? P.now.b : P.now.a) * (P.show * P.now.pars);
    lights::black_light() = P.eye == Zone::Club ? P.now.uv * P.show : 0.0f;
    club_smoke(P, dt);
    P.turn = float(std::fmod(P.t * 0.42, 6.283185307));
    // ---- flames on the terrace, the fountain
    vibe::fn_part([&] {
    if (gpup::on() && dt > 0.0f && P.away < 90.0f) {
        if (P.hall > 0.1f && P.eye != Zone::Club)
            for (size_t i = 0; i < P.rig.fires.size() && i < 4; ++i)
                if (const uint32_t n = gpup::take_rate(P.acc[i], 22.0f * P.hall, dt)) {
                    gpup::Burst b; b.kind = gpup::Flame; b.count = n; b.pos = P.at + P.rig.fires[i] + glm::vec3(0.0f, 0.05f, 0.0f); b.pos_jit = glm::vec3(0.30f, 0.03f, 0.12f);
                    b.vel = glm::vec3(0.0f, 0.95f, 0.0f); b.vel_jit = 0.18f; b.size = 0.10f; b.size_jit = 0.4f; b.life = 0.55f; b.life_jit = 0.35f; b.color = glm::vec3(1.0f, 0.48f, 0.12f); b.opacity = 1.5f; b.floor_y = b.pos.y - 0.5f;
                    gpup::emit(b);
                }
        if (P.eye == Zone::Street || P.eye == Zone::Top)
            for (size_t i = 0; i < P.rig.jets.size() && i < 8; ++i)
                if (const uint32_t n = gpup::take_rate(P.acc[4 + i], 46.0f, dt)) {
                    const glm::vec3 c = P.at + P.rig.jets[i]; glm::vec3 in = P.at + P.rig.fountain - c; in.y = 0.0f; in = glm::length(in) > 0.1f ? glm::normalize(in) : in;
                    const float beat = 0.85f + 0.15f * float(std::sin(P.t * 0.9 + 0.785 * double(i)));
                    gpup::Burst b; b.kind = gpup::Spray; b.count = n; b.pos = c; b.pos_jit = glm::vec3(0.02f); b.vel = in * (1.45f * beat) + glm::vec3(0.0f, 4.1f * beat, 0.0f); b.vel_jit = 0.10f;
                    b.size = 0.035f; b.life = 1.0f; b.color = glm::vec3(0.86f, 0.92f, 0.96f); b.opacity = 0.75f; b.floor_y = P.at.y + 0.45f;
                    gpup::emit(b);
                }
    }
    });
    // ---- what moves: a mesh each, drawn from copies of its record
    vibe::fn_part([&] {
    if (!protos && P.away < 90.0f) {
        const auto* pk = place_package::open("afterglow");
        auto groups = game::load_mesh_groups(res::resolve("pkg:afterglow/afterglow_dyn.mesh").c_str());
        protos = new Parts; parts = new Parts; P.protos = protos; P.parts = parts; P.use.clear();
        auto add = [&](const CastleMeshGpu& g, Use u) { parts->push_back(g); parts->back().articulated = true; P.use.push_back(u); };
        for (auto& g : groups) {
            const std::string n = g.name.substr(g.name.find('.') + 1, g.name.find('@') == std::string::npos ? std::string::npos : g.name.find('@') - g.name.find('.') - 1);
            game::LevelMesh& m = g.mesh;
            static const place_package::Material kPlain{ "", -1, glm::vec3(0.5f), glm::vec3(0.0f), 1.0f };
            const auto* mt = pk ? pk->material(n) : nullptr; const place_package::Material mat = mt ? *mt : kPlain;
            m.tex_albedo = m.tex_normal = mat.tex; m.tint = mat.tint; m.fallback = mat.tex >= 0 ? mat.tint * 0.5f : mat.tint; m.relief = 0.0f; m.clean = true;
            const int digits = n.empty() ? -1 : int(n.find_first_of("0123456789")); const int num = digits > 0 ? std::atoi(n.c_str() + digits) : 0;
            const bool tile = n.rfind("tile", 0) == 0, eq = n.rfind("eq", 0) == 0, ring = n.rfind("ring", 0) == 0;
            const bool strobe = n.rfind("strobe", 0) == 0, tube = n == "uvt", glow = n == "uva" || n == "uvb" || n == "uvc", meter = n.rfind("dj_vu", 0) == 0, dj = !meter && n.rfind("dj_", 0) == 0;
            const auto paint = [&](int tex, glm::vec3 c) { m.tex_albedo = m.tex_normal = tex; m.tint = m.fallback = c; };
            if (n == "pin") paint(-6, { 0.90f, 0.88f, 0.83f }); else if (n == "pin_r") paint(-6, { 0.62f, 0.02f, 0.03f });
            else if (n == "headbox" || n == "core" || n == "sweep") paint(-1, { 0.03f, 0.03f, 0.034f }); else if (n == "mirror") paint(-8, { 0.92f, 0.93f, 0.95f });
            else if (dj) {      // (the turntables' and the players' parts: tools/party/party_dj.py moving_dj)
                if (n == "dj_plate") paint(-2, glm::vec3(0.10f, 0.10f, 0.11f)); else if (n == "dj_rim") paint(-4, glm::vec3(0.62f, 0.63f, 0.65f)); else if (n == "dj_spin") paint(-4, glm::vec3(0.80f));
                else if (n == "dj_vinyl") paint(-6, glm::vec3(0.008f)); else if (n == "dj_label") paint(-1, glm::vec3(0.78f, 0.20f, 0.05f)); else if (n == "dj_sticker") paint(-1, glm::vec3(0.90f, 0.80f, 0.10f));
                else paint(-1, n == "dj_knob" || n == "dj_fader" || n == "dj_mat" ? glm::vec3(0.035f) : n == "dj_ink" ? glm::vec3(0.05f) : glm::vec3(0.80f));
            }
            else if (n == "shaker") paint(-4, { 0.76f, 0.77f, 0.79f }); else if (n == "glass_beer") paint(-6, { 0.62f, 0.27f, 0.03f }); else if (n == "glass_foam") paint(-1, { 0.90f, 0.86f, 0.76f });
            else if (glow) { paint(-1, n == "uva" ? glm::vec3(0.62f, 0.12f, 0.05f) : n == "uvb" ? glm::vec3(0.12f, 0.50f, 0.08f) : glm::vec3(0.55f, 0.12f, 0.42f)); m.full_emissive = m.lit_by_day = true; }
            else if (tile) { paint(-1, glm::vec3(0.24f)); m.full_emissive = m.lit_by_day = true; }      // (frosted glass: the lamps' light and the dancers' shadows lie on it)
            else if (n == "head_lens" || n == "sweep_l" || eq || ring || strobe || tube || meter) { paint(-1, glm::vec3(0.05f)); m.full_emissive = m.lit_by_day = true; }
            m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
            for (auto& v : m.verts) { v.u /= mat.tile; v.v /= mat.tile; if (tile || eq || ring || strobe || tube || glow || meter) v.p += P.at; m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
            protos->push_back(eng.sys<PackagesSys>().make_mesh_part(m)); const CastleMeshGpu& G0 = protos->back(); const int L = int(P.lanes.size());
            if (n == "pin" || n == "pin_r") { for (int k = 0; k < L; ++k) for (int i = 0; i < 10; ++i) add(G0, { n == "pin" ? What::Pin : What::Stripe, k, i }); }
            else if (n.rfind("ball_", 0) == 0 || n == "hole") { const int col = n == "hole" ? -1 : n[5] - 'a'; for (int k = 0; k < L; ++k) if (col < 0 || k % 4 == col) add(G0, { What::Ball, k, 0 }); }
            else if (n == "sweep" || n == "sweep_l") { for (int k = 0; k < L; ++k) add(G0, { What::Sweep, k, n == "sweep_l" }); }
            else if (n == "headbox" || n == "head_lens") { for (int k = 0; k < nh; ++k) add(G0, { n == "headbox" ? What::HeadBox : What::Lens, k, 0 }); }
            else if (n == "shaker" || n == "glass_beer" || n == "glass_foam") { for (int k = 0; k < int(P.rig.cast.size()); ++k) if (P.rig.cast[size_t(k)].role == Role::Shake) add(G0, { n == "shaker" ? What::Shaker : What::Glass, k, 0 }); }
            else if (meter) add(G0, { What::Meter, num, 0 });
            else if (n == "dj_plate" || n == "dj_mark" || n == "dj_dot") { for (int k = 2; k < party::dj::kDecks; ++k) add(G0, { What::Plate, k, n == "dj_mark" }); }
            else if (n == "dj_rim" || n == "dj_mat" || n == "dj_vinyl" || n == "dj_label" || n == "dj_spin" || n == "dj_ink" || n == "dj_sticker" || n == "dj_dots") { for (int k = 0; k < 2; ++k) add(G0, { What::Plate, k, 0 }); }
            else if (n == "dj_knob" || n == "dj_knobm") { for (int k = 0; k < party::dj::kKnobs; ++k) add(G0, { What::Knob, k, 0 }); }
            else if (n == "dj_fader" || n == "dj_faderm") { for (int k = 0; k < party::dj::kFaders; ++k) add(G0, { What::Fader, k, 0 }); }
            else if (n == "mirror" || n == "core") { add(G0, { What::Mirror, 0, 0 }); add(G0, { What::Mirror, 1, 0 }); }
            else if (tile) add(G0, { What::Tile, num, 0 }); else if (eq) add(G0, { What::Column, num, 0 }); else if (ring) add(G0, { What::Ring, num, 0 }); else if (strobe) add(G0, { What::Strobe, num, 0 }); else if (tube) add(G0, { What::UvTube, 0, 0 }); else if (glow) add(G0, { What::UvPaint, n[2] - 'a', 0 });
        }
        if (std::getenv("VIBE_LOG_PARTY")) log::infof("[party] %zu moving meshes, %zu parts", protos->size(), parts->size());
    }
    });
    if (!parts) return;
    std::vector<glm::mat4> balls(P.lanes.size(), glm::mat4(0.0f));
    for (const auto& c : P.rig.cast)
        if (hall_near && c.role == Role::Bowl && c.b == 0 && size_t(c.a) < P.lanes.size() && P.lanes[size_t(c.a)].key != ~0u) { glm::mat4 M; if (eng.anim_set_.runtime && guest_ball(P, c.a, P.lanes[size_t(c.a)], P.rolls[size_t(c.a)], *eng.anim_set_.runtime, M)) balls[size_t(c.a)] = M; }
    if ((G.at == Game::At::Aim || G.at == Game::At::Swing) && G.lane >= 0 && G.shown.on) {
        G.ball = player_ball(G.shown, !eng.sys<BodySys>().tps_active()); balls[size_t(G.lane)] = G.ball;
    } else if (G.at == Game::At::Rolls && G.lane >= 0) {
        const float hit = G.t - G.roll_s, k = std::clamp(G.t / G.roll_s, 0.0f, 1.0f); const glm::vec3 from = P.let_go - lane_at(P, G.lane, 0.0f, 0.0f, 0.0f);
        // (from the hand: on at the speed it has, down as it falls, over to the line it was aimed along)
        const float x = hit < 0.0f ? glm::mix(from.x, G.x0 + (G.shot.x - G.x0) * k, glm::smoothstep(0.0f, 0.3f, k)) : G.rack.ball.x, d = hit < 0.0f ? -from.z + (party::kHeadAt - 0.45f + from.z) * k : party::kHeadAt + G.rack.ball.y;
        const bool gut = std::abs(x) > party::kHalfLane;
        const float up = std::max(party::kBallR - (gut ? 0.07f : 0.0f), from.y - 4.9f * G.t * G.t);
        if (d < party::kHeadAt + party::kDeckEnd) balls[size_t(G.lane)] = glm::rotate(glm::translate(glm::mat4(1.0f), lane_at(P, G.lane, gut ? std::copysign(0.64f, x) : x, d, up)), -(d + from.z) / party::kBallR, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::mat4(glm::mat3(G.ball));
    }
    vibe::fn_part([&] {
    for (size_t i = 0; i < parts->size() && i < P.use.size(); ++i) {
        CastleMeshGpu& p = (*parts)[i]; const Use u = P.use[i];
        const glm::mat4 was = p.xf; bool show = true, placed = true; glm::vec3 glow(0.0f); bool lit = false; float r = 0.5f;
        const bool mine = u.n == G.lane && G.at != Game::At::None, sweep = P.now.look == party::Look::Sweep;
        switch (u.what) {
        case What::Pin: case What::Stripe: {
            show = hall_near; if (!show) break;
            const party::Lane& L = P.lanes[size_t(u.n)]; const party::Pin* pin = &L.rack.pin[size_t(u.m)];
            float t = L.key == ~0u ? 0.0f : P.rolls[size_t(u.n)].t; bool up = pin->up;
            const uint32_t after = mine ? G.rack.standing() : L.after; const int ball = L.ball;
            party::Pin fresh; fresh.at = party::spot(u.m);
            if (mine) { pin = &G.rack.pin[size_t(u.m)]; up = pin->up; t = G.at == Game::At::Rolls ? party::kRelease + party::kRollS + (G.t - G.roll_s) : 0.0f; }
            const auto m = party::machine_at(t); const bool stands = (after >> u.m) & 1u;
            // (the machine: what still stands is lifted off, the bar sweeps the rest into the pit, and what the next ball meets is set down)
            const bool new_rack = mine ? (G.score.now().left == 10 && G.counted) : ball == 1 || L.after == 0;
            float lift = 0.0f;
            if (t > party::kSweepAt) {
                if (new_rack) { if (m.cleared) { pin = &fresh; up = true; lift = m.lift; } else if (stands && up) lift = 0.0f; }
                else if (stands && up) lift = m.lift;
                else if (m.cleared) up = false;
            }
            show = up; if (!show) break;
            p.xf = pin_at(P, u.n, *pin, lift);
            if (!m.cleared && m.back > 0.0f && !(stands && !new_rack)) { const float bar_z = P.at.z + P.rig.lanes[size_t(u.n)].z - (party::kHeadAt - 0.35f + 1.6f * m.back); if (p.xf[3].z > bar_z - 0.1f) p.xf[3].z = bar_z - 0.1f; if (m.back > 0.96f) show = false; }
            r = 0.42f; break; }
        case What::Ball: show = balls[size_t(u.n)][3].w > 0.5f; if (show) p.xf = balls[size_t(u.n)]; r = 0.13f; break;
        case What::Sweep: {
            show = hall_near; if (!show) break;
            const party::Lane& L = P.lanes[size_t(u.n)];
            const float t = mine ? (G.at == Game::At::Rolls ? party::kRelease + party::kRollS + (G.t - G.roll_s) : 0.0f) : L.key == ~0u ? 0.0f : P.rolls[size_t(u.n)].t;
            const auto m = party::machine_at(t);
            p.xf = glm::translate(glm::mat4(1.0f), lane_at(P, u.n, 0.0f, party::kHeadAt - 0.35f + 1.6f * m.back, 0.55f * (1.0f - m.down)));
            if (u.m) { glow = glm::vec3(1.0f, 0.25f, 0.05f) * (0.4f + 2.2f * m.down); lit = true; }
            r = 0.7f; break; }
        case What::HeadBox: case What::Lens: {
            show = below; if (!show) break;
            const glm::vec3 y = -P.head_dir[u.n]; glm::vec3 x = glm::cross(y, glm::vec3(0.0f, 0.0f, 1.0f)); x = glm::length(x) > 1e-3f ? glm::normalize(x) : glm::vec3(1.0f, 0.0f, 0.0f);
            p.xf = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(glm::cross(x, y), 0.0f), glm::vec4(P.at + P.rig.heads[size_t(u.n)], 1.0f));
            if (u.what == What::Lens) { glow = P.head_col[u.n] * 9.0f; lit = true; }
            r = 0.4f; break; }
        case What::Shaker: case What::Glass: {
            const party::Cast& c = P.rig.cast[size_t(u.n)];
            show = P.eye == c.zone && party::there(c, u.n, P.hours) && P.alarm < 0.0f; if (!show) break;
            const party::Barman b = party::barman_at(party::bar_clock(u.n, P.t));
            const uint8_t style = b.doing == party::Bar::Shake ? partyplay::kShake : b.doing == party::Bar::Draw ? partyplay::kTap : b.doing == party::Bar::Serve ? partyplay::kServe : uint8_t(0);
            show = style != 0; if (!show) break;
            const partyplay::BarNow h = partyplay::bar(style, b.t);
            show = h.thing == (u.what == What::Shaker ? 1 : 2); if (!show) break;
            const float yaw = c.yaw + b.turn; const glm::vec3 at = P.at + c.at + glm::vec3(std::cos(c.yaw), 0.0f, std::sin(c.yaw)) * b.along;
            p.xf = glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * h.M;
            if (style == partyplay::kTap) { const float full = 0.12f + 0.88f * party::ease(1.2f, 5.6f, b.t); p.xf = p.xf * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, full, 1.0f)); }
            r = 0.2f; break; }
        case What::Plate: show = below && P.dj >= 0; if (!show) break; p.xf = dj_stands(P) * glm::translate(glm::mat4(1.0f), party::dj::deck_at(u.n)) * glm::rotate(glm::mat4(1.0f), P.desk.turn[u.n], glm::vec3(0.0f, 1.0f, 0.0f)); r = 0.15f; if (u.m) { glow = party::colour(u.n + 1) * 1.6f; lit = true; } break;
        case What::Knob: show = below && P.dj >= 0; if (!show) break; p.xf = dj_stands(P) * glm::translate(glm::mat4(1.0f), party::dj::knob_at(u.n)) * glm::rotate(glm::mat4(1.0f), party::dj::knob_turn(P.desk.knob[u.n]), glm::vec3(0.0f, 1.0f, 0.0f)); r = 0.04f; break;
        case What::Fader: show = below && P.dj >= 0; if (!show) break; p.xf = dj_stands(P) * glm::translate(glm::mat4(1.0f), party::dj::fader_at(u.n, P.desk.fader[u.n])) * glm::rotate(glm::mat4(1.0f), u.n == 4 ? 1.5707963f : 0.0f, glm::vec3(0.0f, 1.0f, 0.0f)); r = 0.04f; break;
        case What::Meter: {      // ten lamps a channel: how loud it is, as far as its fader is up
            show = below; placed = false; const int ch = u.n / 10, k = u.n % 10; const float loud = P.show * P.desk.fader[ch] * (0.45f + 0.55f * beachparty::pulse(phase, 0.30f)) * (0.85f + 0.15f * party::hash01(uint32_t(P.t * 18.0) * 4u + uint32_t(ch), 142u));
            glow = (k > 8 ? glm::vec3(1.0f, 0.05f, 0.03f) : k > 6 ? glm::vec3(1.0f, 0.55f, 0.04f) : glm::vec3(0.10f, 1.0f, 0.22f)) * (float(k) < 10.0f * loud ? 2.6f : 0.03f); lit = true; break; }
        case What::Mirror: show = below; p.xf = u.n ? glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), P.at + kLobbyBall), P.turn, glm::vec3(0.0f, 1.0f, 0.0f)), glm::vec3(kLobbyBallR / P.rig.ball.w)) : glm::rotate(glm::translate(glm::mat4(1.0f), P.at + glm::vec3(P.rig.ball)), P.turn, glm::vec3(0.0f, 1.0f, 0.0f)); r = 0.7f; break;
        case What::Tile: {      // the floor: on the beat four tiles in ten flash up in the look's colour; as each goes out it is frosted glass again, and the lamps' light and the dancers' shadows lie on it
            show = below; placed = false; const long b = long(P.beats); const float h = party::hash01(uint32_t(b & 0xFFFF) * 8u + uint32_t(u.n), 91u), k = h < 0.42f ? beachparty::pulse(phase, 0.16f) * P.show * P.now.floor : 0.0f;
            if (k > 0.18f) glow = (sweep ? party::colour(int(bar) + u.n % 3) : u.n % 3 ? P.now.a : P.now.b) * (1.5f * k);
            lit = true; break; }
        case What::Column: {
            show = below; const float k = P.show > 0.02f ? std::max(0.03f, P.show * party::column(u.n, 24, P.beats)) : 0.03f; const float y = P.at.y + kLedY;
            p.xf = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, y, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, k, 1.0f)) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -y, 0.0f));
            const float f = float(u.n) / 23.0f; glow = glm::mix(sweep ? party::colour(int(bar / 4)) : P.now.a, sweep ? party::colour(int(bar / 4) + 1) : P.now.b, f) * ((0.01f + 0.99f * P.now.floor + 0.55f * P.now.back) * (0.25f + 1.9f * k) * std::max(P.show, 0.05f)); lit = true; placed = false; break; }
        case What::Ring: { show = below; placed = false; const float q = float(P.beats) * 0.5f + float(u.n) * 0.33f; glow = (sweep ? party::colour(int(bar / 2) + u.n + 2) : u.n % 2 ? P.now.a : P.now.b) * (P.show * P.now.floor * (0.5f + 2.2f * beachparty::pulse(q - std::floor(q), 0.2f)) + 0.05f); lit = true; break; }
        case What::Strobe: { show = below; placed = false; glow = glm::vec3(1.0f, 0.98f, 0.95f) * (0.02f + 26.0f * P.now.strobe * P.show); lit = true; break; }
        case What::UvTube: { show = below; placed = false; glow = glm::vec3(0.20f, 0.04f, 1.0f) * (0.03f + 3.2f * P.now.uv * P.show); lit = true; break; }
        case What::UvPaint: {      // cord, tape and paint that glow under the black light
            static const glm::vec3 c[] = { { 1.0f, 0.26f, 0.02f }, { 0.24f, 1.0f, 0.06f }, { 1.0f, 0.10f, 0.62f } };
            show = below; placed = false; glow = c[std::clamp(u.n, 0, 2)] * (0.015f + 3.6f * P.now.uv * P.show); lit = true; break; }
        }
        p.show_m = show ? 0.0f : -1.0f;                      // (party_parts leaves those out)
        const bool jump = glm::distance(glm::vec3(was[3]), glm::vec3(p.xf[3])) > 1.2f;      // (a new ball, a new rack: no streak across the screen)
        p.xf_prev = jump ? p.xf : was;
        if (lit) p.emissive = glm::vec4(glow, glm::dot(glow, glm::vec3(1.0f)) > 0.004f ? 2.0f : 0.0f);
        if (placed) { const glm::vec3 c(p.xf[3]); p.bmin = c - glm::vec3(r); p.bmax = c + glm::vec3(r); }
    }
    });
}

void PartyCity::party_parts(std::vector<const CastleMeshGpu*>& out) const {
    const Centre& P = S();
    if (!P.there || !P.parts) return;
    for (const CastleMeshGpu& p : *static_cast<const std::vector<CastleMeshGpu>*>(P.parts)) if (p.show_m >= 0.0f) out.push_back(&p);
}

void PartyCity::party_destroy() {
    Centre& P = S();
    using Parts = std::vector<CastleMeshGpu>;
    if (eng.world_sound_) P.music.stop(*eng.world_sound_);
    if (Parts* protos = static_cast<Parts*>(P.protos)) { eng.sys<PackagesSys>().destroy_mesh_parts(*protos); delete protos; delete static_cast<Parts*>(P.parts); }
    P.protos = P.parts = nullptr;
}

// THE SHOW'S REAL LAMPS: from the cellar only (nobody else sees them) - the moving heads, the washes and the strobes, each with
// a shadow ray (what only fills the room - the light the walls throw back, the floor's glow - has none), the mirror ball's specks, the floor's and the LED wall's own light - and the terrace's fires.
void PartyCity::party_lights_add_all(glm::vec3 eye, float night) const {
    const Centre& P = S();
    if (!P.there) return;
    LightIn L;
    // what a mirror ball throws round its room (`half`: the room's half sides about the ball; light_list.glsl vl_specks): some hundreds of specks, one lamp, summed exactly - no shadow ray
    const auto specks = [&](glm::vec3 at, glm::vec3 half, float reach, float k, float turn) {
        L = LightIn{}; L.pos = at; L.dir = half; L.reach = reach; L.falloff = 0.8f; L.size = 0.02f; L.cos_inner = turn; L.col = glm::vec3(1.0f, 0.96f, 0.92f) * k; L.flags = kVlSprite | kVlSpecks; light_list_add(L);
    };
    if (P.eye == Zone::Club && P.show > 0.02f) {
        for (size_t k = 0; k < P.rig.heads.size() && k < 12; ++k) {
            L = LightIn{}; L.pos = P.at + P.rig.heads[k] + P.head_dir[k] * 0.3f; L.dir = P.head_dir[k]; L.reach = 16.0f; L.falloff = -4.0f; L.size = 0.05f;
            L.cos_outer = std::cos(glm::radians(11.0f)); L.cos_inner = std::cos(glm::radians(6.0f)); L.col = P.head_col[k] * 46.0f; L.flags = kVlShadow; light_list_add(L);
        }
        for (size_t k = 0; k < P.rig.pars.size() && k < 8; ++k) {
            L = LightIn{}; L.pos = P.at + P.rig.pars[k].at + P.rig.pars[k].dir * 0.35f; L.dir = P.rig.pars[k].dir; L.reach = 14.0f; L.falloff = -4.0f; L.size = 0.12f;
            L.cos_outer = std::cos(glm::radians(42.0f)); L.cos_inner = std::cos(glm::radians(18.0f)); L.col = P.par_col[k] * 24.0f; L.flags = kVlShadow; light_list_add(L);
        }
        // what the washes and the heads throw back from the walls and the ceiling: the whole room in the look's colour
        if (const float w = P.show * (1.0f * P.now.pars + 0.35f * P.now.heads + 0.28f * P.now.laser); w > 0.01f)
            for (int i = 0; i < 6; ++i) { L = LightIn{}; L.pos = P.at + glm::vec3(-5.0f + 9.0f * float(i % 3), kLowY + 2.9f, i < 3 ? -24.0f : -42.0f); L.reach = 13.0f; L.falloff = 1.4f; L.size = 2.0f;
                L.col = (P.now.look == party::Look::Sweep ? party::colour(int(long(P.beats / 16.0)) + i % 3) : i % 2 ? P.now.b : P.now.a) * ((P.now.look == party::Look::Sweep ? 1.9f : 0.6f) * w); L.flags = kVlSprite; light_list_add(L); }
        specks(P.at + glm::vec3(P.rig.ball), glm::vec3(14.0f, 6.0f, 15.9f), 20.0f, 2.4f * P.show, P.turn);
        const float ph = float(P.beats - std::floor(P.beats)); const long bar = long(P.beats / 4.0);
        for (int i = 0; i < 4; ++i) {
            L = LightIn{}; L.pos = P.at + glm::vec3(i & 1 ? 6.5f : 1.5f, kLowY + 0.25f, i & 2 ? -36.1f : -31.1f); L.reach = 5.5f; L.falloff = 1.6f; L.size = 1.2f;
            L.col = (P.now.look == party::Look::Sweep ? party::colour(int(bar) + i % 3) : i % 2 ? P.now.a : P.now.b) * (P.show * P.now.floor * (0.5f + 0.9f * beachparty::pulse(ph, 0.2f))); L.flags = kVlSprite; light_list_add(L);
        }
        for (int i = 0; i < 3; ++i) { L = LightIn{}; L.pos = P.at + glm::vec3(-0.5f + 4.5f * float(i), kLedY + 1.6f, -48.6f); L.reach = 8.0f; L.falloff = 1.6f; L.size = 1.4f; L.col = (0.01f + 0.99f * P.now.floor) * (P.now.look != party::Look::Sweep ? P.now.a : party::colour(int(bar / 4) + (i > 1))) * (P.show * (0.7f + 1.1f * beachparty::pulse(ph, 0.3f))); L.flags = kVlSprite; light_list_add(L); }
        for (const glm::vec3& w : kBack) if (P.now.back > 0.01f) {
            L = LightIn{}; L.pos = P.at + w; L.dir = kBackDir; L.reach = 27.0f; L.falloff = -4.0f; L.size = 0.4f; L.cos_outer = std::cos(glm::radians(66.0f)); L.cos_inner = std::cos(glm::radians(30.0f));
            L.col = P.now.a * (26.0f * P.now.back * P.show); L.flags = kVlShadow; light_list_add(L);
        }
        // the strobes: white, hard, each with a shadow ray, so that people stand still in it as cut-outs
        if (P.now.strobe > 0.01f)
            for (size_t i = 0; i < P.rig.strobes.size() && i < 4; ++i) {
                L = LightIn{}; L.pos = P.at + P.rig.strobes[i]; L.dir = glm::normalize(glm::vec3(0.0f, -1.0f, i < 2 ? -0.25f : 0.25f)); L.reach = 22.0f; L.falloff = -4.0f; L.size = 0.25f;
                L.cos_outer = std::cos(glm::radians(80.0f)); L.cos_inner = std::cos(glm::radians(50.0f)); L.col = glm::vec3(1.0f, 0.97f, 0.94f) * (20.0f * P.now.strobe * P.show); L.flags = kVlShadow; light_list_add(L);
            }
        // the black light: next to nothing for the eye - a deep violet -; what it makes glow the lighting pass adds (deferred_lighting.frag BLACK LIGHT)
        if (P.now.uv > 0.01f)
            for (const glm::vec3& t : P.rig.tubes) { L = LightIn{}; L.pos = P.at + t; L.reach = 10.0f; L.falloff = 1.5f; L.size = 0.7f; L.col = glm::vec3(0.16f, 0.02f, 1.0f) * (6.5f * P.now.uv * P.show); L.flags = kVlSprite; light_list_add(L); }
        // the lasers' own light where the fans strike the room: a little of their colour on the walls and the crowd
        if (P.now.laser > 0.01f)
            for (size_t i = 0; i < P.rig.lasers.size() && i < 4; ++i) { L = LightIn{}; L.pos = P.at + glm::vec3(P.rig.lasers[i].at.x * 1.6f - 2.4f, kLowY + 3.2f, -21.5f); L.reach = 8.0f; L.falloff = 1.5f; L.size = 1.2f; L.col = (i < 2 ? P.now.a : P.now.b) * (1.3f * P.now.laser * P.show); L.flags = kVlSprite; light_list_add(L); }
    }
    // The club's still light: amber over the bar, violet in the booths, on the stair, in the lobby and the toilets - each with a shadow ray and no highlight, a
    // soft pool each, so that a guest away from the lit floor is a person and not a black shape. Up the stair they are seen from the street door.
    if (P.club > 0.02f && (P.eye == Zone::Club || glm::distance(eye, P.at + glm::vec3(24.0f, 0.0f, -18.0f)) < 14.0f)) {
        struct Still { glm::vec3 at; float reach, k; glm::vec3 col; bool glint = false; };      // (glint: under the mirror balls - their panes catch the lamp itself)
        static const std::vector<Still> kStill = [] {
            std::vector<Still> v; const glm::vec3 amber(1.0f, 0.62f, 0.30f), violet(0.62f, 0.26f, 1.0f), pink(1.0f, 0.28f, 0.58f), blue(0.24f, 0.42f, 1.0f);
            for (int i = 0; i < 5; ++i) v.push_back({{-5.9f, kLowY + 2.5f, -27.4f - 3.1f * float(i)}, 5.0f, 6.5f, amber});                 // the guests at the bar
            for (int i = 0; i < 3; ++i) v.push_back({{-8.6f, kLowY + 2.6f, -28.6f - 5.0f * float(i)}, 4.0f, 5.5f, amber});                 // who works behind it
            for (int i = 0; i < 6; ++i) v.push_back({{-6.4f + 4.2f * float(i), kLowY + 2.3f, -20.4f}, 4.6f, 3.0f, i % 2 ? pink : violet});   // the booths under the painting
            for (const float z : {-21.8f, -25.4f, -39.0f, -42.4f}) v.push_back({{16.4f, kLowY + 2.3f, z}, 4.6f, 3.0f, z > -30.0f ? violet : pink});
            for (const glm::vec2 p : {glm::vec2(12.6f, -32.0f), glm::vec2(-3.6f, -25.4f), glm::vec2(4.0f, -25.2f), glm::vec2(-3.8f, -41.6f)}) v.push_back({{p.x, kLowY + 3.4f, p.y}, 6.5f, 2.6f, blue});
            for (int i = 0; i < 3; ++i) v.push_back({{24.2f, 1.9f - 1.9f * float(i), -20.4f - 3.6f * float(i)}, 5.5f, 3.2f, i == 1 ? pink : violet, true});      // the way down
            v.push_back({{4.0f, kLowY + 3.3f, -45.0f}, 3.6f, 5.0f, glm::vec3(0.95f, 0.72f, 0.80f)}); for (const float x : {1.2f, 6.8f}) v.push_back({{x, kLowY + 3.0f, -47.6f}, 3.6f, 4.0f, amber});                                            // the DJ
            v.push_back({{24.0f, kLowY + 3.0f, -32.5f}, 7.0f,  7.0f, violet, true}); v.push_back({{21.6f, kLowY + 2.7f, -40.4f}, 7.0f, 9.0f, amber, true}); v.push_back({{27.4f, kLowY + 2.6f, -35.0f},  6.0f, 6.5f, pink, true});
            v.push_back({{20.4f, kLowY + 2.8f, -43.6f}, 5.0f, 5.0f, amber}); v.push_back({{25.0f, kLowY + 2.8f, -43.6f}, 5.0f, 5.0f, amber});      // the coats
            for (int i = 0; i < 3; ++i) for (const float x : {20.2f, 28.0f}) v.push_back({{x, kLowY + 2.5f, -19.9f - 3.1f * float(i)}, 5.0f, 1.35f, glm::vec3(1.0f, 0.93f, 0.84f)});      // the toilets (white marble: at 3.6 the walls burnt out)
            for (const float x : {20.0f, 28.0f}) v.push_back({{x, kLowY + 2.5f, -27.7f}, 3.0f, 1.6f, glm::vec3(1.0f, 0.93f, 0.84f)});
            for (const float x : {20.4f, 27.2f}) v.push_back({{x, 3.2f, -16.2f}, 5.5f, 6.0f, x < 24.0f ? pink : violet});                                                            // the foyer at the street
            v.push_back({{27.0f, kLowY + 3.0f, -42.6f}, 5.0f, 4.0f, amber});                                                                                                        // the corner seats
            return v;
        }();
        for (const Still& s : kStill) { L = LightIn{}; L.pos = P.at + s.at; L.reach = s.reach; L.falloff = 1.5f; L.size = 0.12f; L.col = s.col * (s.k * P.club * (s.at.x > 18.2f ? 1.0f : s.at.x < -5.0f && s.at.z < -26.0f ? std::max(P.now.still, 0.20f) : s.at.z < -44.0f ? std::max(P.now.still, 0.10f) : P.now.still)); L.flags = kVlShadow | (s.glint ? 0u : kVlMatte); light_list_add(L); }
        // (the shaft's own glow: the balls' shadows on its walls are deep, not black)
        for (int i = 0; i < 4; ++i) { L = LightIn{}; L.pos = P.at + glm::vec3(24.2f, 1.6f - 1.45f * float(i), -19.6f - 2.6f * float(i)); L.reach = 3.4f; L.falloff = 1.2f; L.size = 0.8f; L.col = glm::vec3(0.62f, 0.30f, 0.95f) * (0.75f * P.club); L.flags = kVlSprite | kVlMatte; light_list_add(L); }
        // THE RIVER OF MIRROR BALLS over the way in (2026-12-31, tools/party/party_balls.py): specks from the great ball round the lobby, from two on the stair, from the foyer's
        specks(P.at + kLobbyBall, glm::vec3(5.85f, 6.0f, 6.05f), 12.0f, 4.0f * P.club, P.turn);
        specks(P.at + glm::vec3(24.2f, -0.35f, -26.0f), glm::vec3(1.82f, 6.0f, 2.9f), 8.0f, 3.0f * P.club, -0.8f * P.turn + 1.0f);
        specks(P.at + glm::vec3(24.2f, 1.95f, -20.7f), glm::vec3(1.82f, 5.0f, 2.4f), 8.0f, 3.0f * P.club, 0.9f * P.turn + 2.0f);
        specks(P.at + glm::vec3(24.2f, 4.2f, -16.2f), glm::vec3(5.85f, 5.0f, 2.1f), 10.0f, 3.0f * P.club, -P.turn);
    }
    // Shut (2026-12-23): the cleaners' light - plain warm lamps under the ceiling. It was all but black by day, and what little light there was came out in rags.
    if (P.club < 0.98f && P.eye == Zone::Club) {
        const float w = 1.0f - P.club;
        const auto work = [&](glm::vec3 at, float reach, float k) {
            L = LightIn{}; L.pos = P.at + at; L.reach = reach; L.falloff = 1.5f; L.size = 0.25f; L.col = glm::vec3(1.0f, 0.86f, 0.68f) * (k * w); L.flags = kVlShadow | kVlMatte; light_list_add(L);
        };
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) work({ -4.4f + 8.4f * float(i), kLowY + 3.3f, -23.0f - 7.2f * float(j) }, 11.0f, 9.0f);
        for (const glm::vec3 q : { glm::vec3(24.0f, kLowY + 2.9f, -32.5f), glm::vec3(23.0f, kLowY + 2.8f, -42.0f), glm::vec3(24.2f, 0.0f, -24.0f) }) work(q, 8.0f, 6.0f);
        for (const glm::vec3 q : { glm::vec3(20.2f, kLowY + 2.5f, -23.0f), glm::vec3(28.0f, kLowY + 2.5f, -23.0f) }) work(q, 8.0f, 1.9f);      // (white marble)
    }
    // The street door by night: one warm lamp high over the carpet (it throws the queue's shadows) and the portal's violet on the paving.
    if (P.club > 0.02f && night > 0.1f && glm::distance(eye, P.at + glm::vec3(24.0f, 2.0f, -9.0f)) < 90.0f) {
        L = LightIn{}; L.pos = P.at + glm::vec3(24.0f, 5.0f, -8.6f); L.dir = glm::normalize(glm::vec3(0.0f, -1.0f, 0.12f)); L.reach = 12.0f; L.falloff = -4.0f; L.size = 0.18f;
        L.cos_outer = std::cos(glm::radians(52.0f)); L.cos_inner = std::cos(glm::radians(24.0f)); L.col = glm::vec3(1.0f, 0.74f, 0.50f) * (9.0f * night); L.flags = kVlShadow; light_list_add(L);
        for (const float x : {22.0f, 26.0f}) { L = LightIn{}; L.pos = P.at + glm::vec3(x, 1.7f, -9.6f); L.reach = 5.0f; L.falloff = 1.5f; L.size = 0.8f; L.col = glm::vec3(0.66f, 0.28f, 1.0f) * (2.2f * night); L.flags = kVlSprite; light_list_add(L); }
    }
    if (P.eye != Zone::Club && P.hall > 0.05f && glm::distance(eye, P.at) < 160.0f)
        for (size_t i = 0; i < P.rig.fires.size(); ++i) { L = LightIn{}; L.pos = P.at + P.rig.fires[i] + glm::vec3(0.0f, 0.45f, 0.0f); L.reach = 8.0f; L.falloff = -1.8f; L.size = 0.2f; L.col = glm::vec3(1.0f, 0.46f, 0.14f) * ((2.0f + 5.0f * night) * P.hall * beachparty::flicker(200u + uint32_t(i), P.t * 0.8)); L.flags = kVlSprite; light_list_add(L); }
}

void PartyCity::party_centre_fx(glm::vec3 eye, const std::function<void(glm::vec3, glm::vec3, float, float, float, float, glm::vec3)>& beam, const std::function<void(glm::vec3, float, glm::vec3)>& blob) const {
    const Centre& P = S();
    if (!P.there) return;
    if (P.eye == Zone::Club && P.show > 0.02f) {
        for (size_t k = 0; k < P.rig.heads.size() && k < 12; ++k) {
            const glm::vec3 a = P.at + P.rig.heads[k] + P.head_dir[k] * 0.3f, b = P.head_hit[k]; const float len = glm::distance(a, b); if (len < 0.5f) continue;
            const glm::vec3 m = glm::mix(a, b, 0.45f); const float w = len * 0.13f;
            beam(a, m, 0.07f, 0.07f + 0.45f * w, 0.9f, 0.45f, P.head_col[k]); beam(m, b, 0.07f + 0.45f * w, 0.07f + w, 0.45f, 0.14f, P.head_col[k]); blob(a, 0.15f, P.head_col[k] * 1.5f);
        }
        for (size_t k = 0; k < P.rig.pars.size() && k < 8; ++k) { const glm::vec3 a = P.at + P.rig.pars[k].at; beam(a, a + P.rig.pars[k].dir * 4.0f, 0.12f, 1.7f, 0.30f, 0.0f, P.par_col[k]); }
        // THE LASERS: thin beams from four boxes over the DJ to whatever the room puts in their way, a bright core in a faint sleeve, a spot at the end
        if (P.now.laser > 0.01f)
            for (size_t k = 0; k < P.rig.lasers.size() && k < 4; ++k) {
                const auto& box = P.rig.lasers[k]; const glm::vec3 z = box.dir, x = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), z)), y = glm::cross(z, x);
                const glm::vec3 col = (k < 2 ? P.now.a : P.now.b) * (P.now.laser * P.show); const int n = party::kLaserBeams[P.now.form & 3]; const glm::vec3 a = P.at + box.at;
                for (int i = 0; i < n; ++i) {
                    const party::Ray r = party::laser_ray(P.now.form, int(k), i, P.beats); if (r.level < 0.02f) continue;
                    const glm::vec3 d = x * r.d.x + y * r.d.y + z * r.d.z; const float t = party::room_hit(box.at, d, glm::vec3(-10.0f, kLowY, -49.0f), glm::vec3(18.0f, -0.62f, -18.0f)); if (t < 0.3f) continue;
                    // (in three pieces, cut where it passes the eye: each end as wide as a pixel or so is there)
                    const glm::vec3 b = a + d * t; const float c = std::clamp(glm::dot(eye - a, d), 0.1f * t, 0.9f * t); const glm::vec3 p[4] = { a, a + d * (0.5f * c), a + d * c, b };
                    for (int q = 0; q < 3; ++q) {
                        const float w0 = 0.006f + 0.0011f * glm::distance(eye, p[q]), w1 = 0.006f + 0.0011f * glm::distance(eye, p[q + 1]);
                        beam(p[q], p[q + 1], w0, w1, 3.0f * r.level, 3.0f * r.level, col + glm::vec3(0.10f * r.level * P.now.laser * P.show)); beam(p[q], p[q + 1], 7.0f * w0, 7.0f * w1, 0.16f * r.level, 0.16f * r.level, col);
                    }
                    if (P.now.form != 3 || i % 3 == 0) blob(b - d * 0.03f, 0.05f, col * (2.4f * r.level));
                }
                blob(a, 0.10f, col * 3.0f);
            }
        if (P.now.strobe > 0.01f) for (const glm::vec3& t : P.rig.strobes) for (int q = 0; q < 4; ++q) blob(P.at + t, 0.45f * float(1 << q) , glm::vec3(1.0f, 0.98f, 0.95f) * (0.20f * P.now.strobe * P.show / float(1 + 2 * q)));
        const glm::vec3 bc = P.at + glm::vec3(P.rig.ball);
        for (int i = 0; i < 6; ++i) {
            const auto d = beachparty::ball_speck(i, kDrops, float(std::fmod(P.t * 1.7 + 1.1 * i, 6.283185307))); const glm::vec3 n = glm::normalize(glm::vec3(d.x, std::abs(d.y) - 0.3f, d.z));
            const float tw = std::max(0.0f, glm::dot(glm::normalize(eye - bc), n)); blob(bc + n * P.rig.ball.w, 0.04f + 0.07f * tw * tw, glm::vec3(1.0f, 0.96f, 0.92f) * (P.show * (0.3f + 2.6f * tw * tw * tw)));
        }
    }
    if (P.eye != Zone::Club && P.hall > 0.05f)
        for (size_t i = 0; i < P.rig.fires.size(); ++i) {
            const glm::vec3 c = P.at + P.rig.fires[i]; const float k = P.hall * beachparty::flicker(200u + uint32_t(i), P.t * 0.8);
            blob(c + glm::vec3(0.0f, 0.14f, 0.0f), 0.20f, glm::vec3(2.2f, 0.8f, 0.14f) * k); blob(c + glm::vec3(0.0f, 0.28f, 0.0f), 0.7f, glm::vec3(0.22f, 0.08f, 0.02f) * k);
        }
}

// ---------------------------------------------------------------- bowling
namespace {
int lane_near(const Centre& P, glm::vec3 p) {      // a lane nobody bowls on, from its approach
    if (!P.there || P.hall < 0.5f || P.alarm >= 0.0f) return -1;
    for (int k = 0; k < int(P.rig.lanes.size()); ++k) {
        const glm::vec3 d = p - P.at - P.rig.lanes[size_t(k)];
        if (std::abs(d.x) < 0.85f && d.z > -0.3f && d.z < 4.4f && std::abs(d.y) < 1.2f && !P.thrown_on[size_t(k)]) return k;
    }
    return -1;
}
}  // namespace

static bool on_dance_floor(const Centre& P, glm::vec3 p) { const glm::vec3 d = p - P.at; return P.club > 0.5f && P.alarm < 0.0f && d.y < -2.0f && d.x > -1.6f && d.x < 9.6f && d.z < -28.0f && d.z > -39.2f; }
bool PartyCity::party_use() {
    Centre& P = S(); Game& G = P.game;
    if (!P.there || (eng.jeep_ && eng.jeep_->driving)) return false;
    if (on_dance_floor(P, eng.player_.position)) { if (P.dances) ++P.dance_n; P.dances = true; P.dance_still = 0.0f; return true; }      // (dance; again: the next move)
    const int near_lane = lane_near(P, eng.player_.position);
    if (G.at == Game::At::None || G.at == Game::At::Over) {
        if (near_lane < 0) return false;
        G = {}; G.lane = near_lane; G.at = Game::At::Aim; G.rack.set(); return true;
    }
    if (near_lane != G.lane) return false;
    if (G.at != Game::At::Aim) return true;
    const glm::vec3 f = eng.player_.forward(); const glm::vec3 d = eng.player_.position - P.at - P.rig.lanes[size_t(G.lane)];
    if (std::abs(d.z - party::kRunUp) > 0.35f) return true;      // (still on his way to the mark)
    const float angle = std::clamp(std::atan2(f.x, -f.z), -0.10f, 0.10f);
    G.run = kRunFrom; G.yaw = angle; G.from = { eng.player_.position.x, eng.player_.position.z };
    G.x0 = aim_x(d.x + std::tan(angle) * party::kRunUp); G.shot.angle = angle; G.shot.speed = 5.6f + 3.6f * G.meter;
    G.shot.x = std::clamp(G.x0 + std::tan(angle) * party::kHeadAt, -1.2f, 1.2f);
    G.roll_s = party::kHeadAt / G.shot.speed; G.rack.set(G.standing); G.rack.roll(G.shot); G.t = 0.0f; G.counted = false; G.at = Game::At::Swing;
    return true;
}

void PartyCity::party_hud() {
    Centre& P = S(); const Game& G = P.game;
    if (eng.state_ != State::Playing || !P.there || (eng.jeep_ && eng.jeep_->driving)) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 D = ImGui::GetIO().DisplaySize; const float s = hud::scale(D.y);
    ImFont* fs = eng.font_hud_ ? eng.font_hud_ : ImGui::GetFont(); const std::string key = eng.sys<HudSys>().bind_label(Action::Use);
    if (on_dance_floor(P, eng.player_.position)) { hud::key_prompt(dl, fs, s, D.x * 0.5f, D.y * (P.dances ? 0.90f : 0.62f), key.c_str(), P.dances ? "NEXT MOVE" : "DANCE"); return; }
    if (G.at == Game::At::None) { if (lane_near(P, eng.player_.position) >= 0) hud::key_prompt(dl, fs, s, D.x * 0.5f, D.y * 0.62f, key.c_str(), "BOWL"); return; }
    // the sheet: ten frames, their balls, the running total
    const float w = 74.0f * s, h = 74.0f * s, x0 = D.x * 0.5f - 5.0f * w, y0 = 26.0f * s; const auto now = G.score.now();
    hud::panel(dl, ImVec2(x0 - 10 * s, y0 - 8 * s), ImVec2(x0 + 10 * w + 10 * s, y0 + h + 8 * s), s);
    size_t b = 0; const auto& B = G.score.balls;
    for (int f = 0; f < 10; ++f) {
        const float x = x0 + float(f) * w; const bool cur = f == now.frame && !G.score.over();
        if (cur) dl->AddRectFilled(ImVec2(x + 2 * s, y0), ImVec2(x + w - 2 * s, y0 + h), hud::fade(hud::kText, 0.12f), 5 * s);
        char num[8]; std::snprintf(num, sizeof(num), "%d", f + 1); hud::text_c(dl, fs, 14 * s, x + w * 0.5f, y0 + 2 * s, hud::kMute, num);
        std::string mark; const int most = f == 9 ? 3 : 2; int first = -1;
        for (int k = 0; k < most && b < B.size(); ++k, ++b) {
            const int n = B[b]; const bool strike = n == 10 && first < 0, spare = first >= 0 && first + n == 10;
            if (!mark.empty()) mark += "  ";
            mark += strike ? "X" : spare ? "/" : n == 0 ? "-" : std::to_string(n);
            if (strike && f < 9) { ++b; break; }
            first = strike || spare ? -1 : first < 0 ? n : -1;
            if (f == 9 && k == 1 && B[b - 1] + n < 10) { ++b; break; }
        }
        if (!mark.empty()) { hud::text_c(dl, fs, 20 * s, x + w * 0.5f, y0 + 18 * s, hud::kSoft, mark.c_str()); if (f < now.frame || G.score.over()) { std::snprintf(num, sizeof(num), "%d", G.score.total(f + 1)); hud::text_c(dl, fs, 24 * s, x + w * 0.5f, y0 + 42 * s, hud::kText, num); } }
    }
    if (glfwGetTime() - G.said < 3.2) hud::text_c(dl, fs, 64 * s, D.x * 0.5f, D.y * 0.24f, G.say == "STRIKE" || G.say == "SPARE" ? hud::kGood : hud::kText, G.say.c_str(), float(std::min(1.0, 3.2 - (glfwGetTime() - G.said))));
    if (G.at == Game::At::Over) { char t[64]; std::snprintf(t, sizeof(t), "FINAL SCORE %d", G.score.total()); hud::message(dl, fs, s, D.x * 0.5f, D.y * 0.34f, t, hud::kText); hud::key_prompt(dl, fs, s, D.x * 0.5f, D.y * 0.62f, key.c_str(), "PLAY AGAIN"); return; }
    if (G.at != Game::At::Aim) return;
    // the lane from above with where the ball would go, and the power
    const float lw = 46 * s, lh = 250 * s, lx = D.x * 0.5f + 330 * s, ly = D.y * 0.74f - lh;
    hud::panel(dl, ImVec2(lx - 14 * s, ly - 34 * s), ImVec2(lx + lw + 44 * s, ly + lh + 14 * s), s);
    dl->AddRectFilled(ImVec2(lx, ly - 24 * s), ImVec2(lx + lw, ly + lh), IM_COL32(196, 150, 96, 150));
    const auto px = [&](float x) { return lx + lw * 0.5f + x / party::kHalfLane * lw * 0.5f; };
    const auto py = [&](float d) { return ly + lh - d / party::kHeadAt * lh; };
    for (int i = 0; i < 10; ++i) if ((G.standing >> i) & 1u) { const auto q = party::spot(i); dl->AddCircleFilled(ImVec2(px(q.x), ly - q.y * 20 * s), 3.2f * s, hud::kText); }
    const glm::vec3 f = eng.player_.forward(); const float ang = std::clamp(std::atan2(f.x, -f.z), -0.10f, 0.10f), bx = aim_x(eng.player_.position.x - P.at.x - lane_x(P, G.lane) + std::tan(ang) * party::kRunUp);
    float d1 = party::kHeadAt; if (const float e = std::abs(bx + std::tan(ang) * d1); e > party::kHalfLane && std::abs(ang) > 1e-4f) d1 = std::min(d1, (party::kHalfLane - std::copysign(1.0f, ang) * bx) / std::tan(std::abs(ang)));
    dl->AddLine(ImVec2(px(bx), py(0.0f)), ImVec2(px(bx + std::tan(ang) * d1), py(d1)), hud::kGood, 2.0f * s); dl->AddCircleFilled(ImVec2(px(bx), py(0.0f)), 5.0f * s, IM_COL32(210, 40, 60, 255));
    dl->AddRectFilled(ImVec2(lx + lw + 16 * s, ly), ImVec2(lx + lw + 28 * s, ly + lh), hud::kLine); dl->AddRectFilled(ImVec2(lx + lw + 16 * s, ly + lh * (1.0f - G.meter)), ImVec2(lx + lw + 28 * s, ly + lh), hud::mix(hud::kGood, hud::kBad, G.meter));
    hud::key_prompt(dl, fs, s, D.x * 0.5f, D.y * 0.62f, key.c_str(), "THROW");
}
}  // namespace vibe
