#pragma once
// THE INTRO'S LIZARD (2026-12-10, second version 2026-12-11; a story prop, not an NPC: game/story_seq.h
// `actor <name> lizard`, drawn by levels/city/code/story.cpp). The model is 22 parts made by
// tools/story/make_lizard.py, each about its own joint (levels/city/story/lizard/*.mesh); this header poses them from what
// the lizard is doing - pure maths, stepped with the scene's clock, no engine types (tests/test_story.cpp [story]).
// How a lizard moves, and so how this one does: nothing for a while, then something quick. The head SNAPS to a new
// direction (a turn of a fraction of a second, a tiny overshoot) and holds dead still; it walks in short bursts with
// stops between; it runs in a blur and stops dead; a push-up bob (the front legs straighten, the chest goes up and
// down) says "my stone"; the tail swings after the body with a lag that grows to its tip.
//   head <deg> <s>     turns its head (+ to its right) in s seconds (snappy: most of the turn in the first third)
//   tongue             two quick flicks of the tongue (0.5 s)
//   walk <m> <s>       steps forward m metres over s seconds, in bursts (go, stop, go), the trunk swaying with the gait
//   peek <m> <s>       the same, slower and smooth, the head raised (out from under a stone)
//   dart <deg> <m>     turns by deg in a tenth of a second and runs m metres at 2.4 m/s, legs a blur; the tail swings out
//   bob <n> <s>        n push-ups in s seconds
//   at <place> [yaw]   is put there (out of the picture between shots)
// The feet follow the surface under the body (surface(x, z): the ground, or the stone's top - the engine's).
// AS A LIVING ONE MOVES (2026-12-23; the owner: "much better, animation like a real one" - the trunk was one stiff piece and
// each leg another): the trunk BENDS from side to side with its step (spine: a wave standing between the shoulders and the
// hips, the hips' side forward where the hind foot is; the skin follows: lizard_skin); a FOOT STAYS
// where it was set down until the body has gone past it, then is lifted over to its next place (lizard_step THE FEET), the
// elbow and the knee follow from that (two links); it stops in mid-step. At rest it lies down on its belly, breathes at the
// flanks, looks about in small jerks, tilts its head, blinks with the lower lid.
// ON THE SURFACE (2026-12-11, intro3; the owner: "it floats a bit in the air"): the model's origin is its foot plane (the
// feet's soles 0.2 - 0.3 mm over it, the belly 4.6 mm), and the body used to stand level at the height under its middle -
// on the stone's dome the feet, the tail and the head hung in the air past the curve. lizard_pose now lays the trunk on
// the plane through the four feet's surface heights (pitch and roll), never with the belly in the surface, and bends each
// tail segment down (or up) onto the surface under its end. The engine's surface is the stone's own mesh (a height grid of
// its triangles) over the ground as drawn.
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace vibe::game::story {

// The joints (game coordinates of the model: x right, y up, z back - make_lizard.py's, x = X, y = Z, z = -Y).
namespace liz {
constexpr int kBody = 0, kHead = 1, kTongue = 2, kTail1 = 3, kTails = 5, kLegFL = 8, kLegFR = 9, kLegBL = 10, kLegBR = 11,
              kShinFL = 12, kFootFL = 16, kLidL = 20, kLidR = 21, kParts = 22;      // (four shins, four feet in the legs' order)
inline const char* part_file(int i) {
    static const char* n[kParts] = { "body", "head", "tongue", "tail1", "tail2", "tail3", "tail4", "tail5", "leg_fl", "leg_fr", "leg_bl", "leg_br",
                                     "shin_fl", "shin_fr", "shin_bl", "shin_br", "foot_fl", "foot_fr", "foot_bl", "foot_br", "lid_l", "lid_r" };
    return n[i];
}
// (2026-12-11, third lizard: the model is made at the second one's size and scaled by kS - 24.3 cm snout to tail tip,
//  the owner's 20 - 25 cm; make_lizard.py K. Every length below that is the animal's own goes with it.)
constexpr float kS = 0.84f;
inline glm::vec3 g(float X, float Y, float Z) { return glm::vec3(X, Z, -Y) * kS; }
inline glm::vec3 neck()  { return g(0.0f, 0.060f, 0.0190f); }
inline glm::vec3 snout() { return g(0.0f, 0.0905f, 0.0172f); }
inline glm::vec3 tail(int k) {
    static const float y[kTails] = { -0.026f, -0.058f, -0.092f, -0.126f, -0.160f }, z[kTails] = { 0.0118f, 0.0082f, 0.0060f, 0.0047f, 0.0038f };
    return g(0.0f, y[k], z[k]);
}
inline glm::vec3 leg(int k) {           // fl, fr, bl, br
    static const float x[4] = { -0.0115f, 0.0115f, -0.0125f, 0.0125f }, y[4] = { 0.040f, 0.040f, -0.016f, -0.016f }, z[4] = { 0.0140f, 0.0140f, 0.0120f, 0.0120f };
    return g(x[k], y[k], z[k]);
}
inline glm::vec3 knee(int k) {          // elbows, knees
    static const float x[4] = { -0.0250f, 0.0250f, -0.0285f, 0.0285f }, y[4] = { 0.0360f, 0.0360f, -0.0105f, -0.0105f }, z[4] = { 0.0130f, 0.0130f, 0.0126f, 0.0126f };
    return g(x[k], y[k], z[k]);
}
inline glm::vec3 wrist(int k) {         // wrists, ankles
    static const float x[4] = { -0.0280f, 0.0280f, -0.0330f, 0.0330f }, y[4] = { 0.0420f, 0.0420f, -0.0210f, -0.0210f }, z[4] = { 0.0032f, 0.0032f, 0.0026f, 0.0026f };
    return g(x[k], y[k], z[k]);
}
inline glm::vec3 eye(int side) { return g(side ? 0.00802f : -0.00802f, 0.07305f, 0.02282f); }
// THE SPINE'S BEND: `bend` (radians) between the hips' heading and the shoulders' (+ = the front to its left). The frame of
// the trunk at a station (model z) for the straight model's points there.
constexpr float kMid = -0.012f * kS, kHalf = 0.028f * kS;       // (half-way between the girdles; half their distance)
constexpr float kBendMax = 0.56f;
struct Arc { float x, z, a; };                                  // the bent centre line at a station, its heading (+ left)
inline Arc arc(float z, float bend) {
    const auto head = [&](float q) { const float u = std::clamp((kMid - q) / kHalf, -1.0f, 1.0f); return 0.5f * bend * u * (1.5f - 0.5f * u * u); };
    Arc r{ 0.0f, kMid, head(z) };
    constexpr int n = 12; const float d = (z - kMid) / float(n);
    for (int i = 0; i < n; ++i) { const float a = head(kMid + d * (float(i) + 0.5f)); r.x += std::sin(a) * d; r.z += std::cos(a) * d; }
    return r;
}
inline glm::mat4 spine(float z, float bend) {
    const Arc r = arc(z, bend);
    return glm::translate(glm::mat4(1.0f), glm::vec3(r.x, 0.0f, r.z)) * glm::rotate(glm::mat4(1.0f), r.a, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -z));
}
}  // namespace liz

struct LizardAct { float t = 0; std::string what; float a = 0, b = 0; bool has_at = false; glm::vec3 at{0.0f}; bool has_yaw = false; float yaw = 0; };

struct Lizard {
    // where it is and which way it looks (radians; forward = (sin, 0, -cos))
    glm::vec3 pos{0.0f}; float yaw = 0.0f;
    // what it does now
    int act = -1; float act_t = 0.0f; float moved = 0.0f;
    float head_from = 0, head_to = 0, head_t = 0, head_dur = 0;   // the head's turn (radians)
    float tongue_t = -1.0f;                                      // since the flick began (< 0: in)
    float bob_t = -1.0f, bob_dur = 0.0f; int bob_n = 0;          // the push-ups (< 0: none)
    float phase = 0.0f;                                          // the gait (radians)
    float stride_k = 0.0f;                                       // how much of the gait shows (eased to 0 when it stops)
    float yaw_from = 0, yaw_to = 0;
    float speed = 0.0f;
    float time = 0.0f;
    float tail_yaw[liz::kTails] = {};                            // each tail segment's own heading in the world (it follows the one before)
    bool tail_init = false;
    // the feet (world): where each stands or is on its way to, how high it is lifted, its heading; `air` 0..1 while in the air (< 0: it stands)
    glm::vec3 foot[4] = {}, foot_from[4] = {}; float foot_yaw[4] = {}, yaw_off[4] = {}, air[4] = { -1, -1, -1, -1 }, lift[4] = {};
    bool feet = false;
    float bend = 0.0f, last_yaw = 0.0f, turn = 0.0f;             // the spine's bend; the turn's share of it
    float still = 0.0f, lie = 0.0f;                              // seconds without a step; how far it has lain down
    float breath = 0.0f, effort = 0.0f;                          // the breath's phase, how hard it breathes
    size_t next = 0;                                             // the next act to start
    bool fast = false, peek = false;
};

// A snap: most of the way at once, a hair over, settled (u 0..1).
inline float liz_snap(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    const float e = 1.0f - std::pow(1.0f - u, 4.0f);
    return e + 0.06f * std::sin(u * 3.14159265f) * (1.0f - u);
}

// One step of dt seconds. acts sorted by time; surface(x, z) the height it stands on.
void lizard_step(Lizard& L, const std::vector<LizardAct>& acts, float dt, const std::function<float(float, float)>& surface);      // (story_lizard.cpp)

// The trunk's frame on the surface: the plane through the surface under its four feet (pitch, roll), its belly clear of
// the surface under its middle. fwd / right: its heading (level); lift: over the foot plane.
inline glm::mat4 liz_on_surface(glm::vec3 pos, glm::vec3 fwd, glm::vec3 right, float lift, const std::function<float(float, float)>& surface) {
    float h[4];
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 j = liz::leg(k);
        const float out = ((k % 2 == 0) ? -0.010f : 0.010f) * liz::kS;                       // (the toes spread out past the shoulder)
        const glm::vec3 p = pos + right * (j.x + out) - fwd * j.z;
        h[k] = surface(p.x, p.z);
    }
    const float fz = -liz::leg(0).z, bz = -liz::leg(2).z;                        // (the shoulders 4 cm ahead, the hips 1.6 cm behind)
    const float wid = 2.0f * (liz::leg(1).x + 0.010f * liz::kS);
    const float front = 0.5f * (h[0] + h[1]), back = 0.5f * (h[2] + h[3]), left = 0.5f * (h[0] + h[2]), rgt = 0.5f * (h[1] + h[3]);
    const float pitch = std::clamp(std::atan2(front - back, fz - bz), -0.45f, 0.45f);
    const float roll = std::clamp(std::atan2(rgt - left, wid), -0.45f, 0.45f);
    float y = back + (front - back) * (-bz) / (fz - bz);                           // (the plane at the origin)
    // (the belly - 4.6 mm over the foot plane - never in the surface: under the middle and under the chest)
    y = std::max(y, surface(pos.x, pos.z) - 0.0035f * liz::kS);
    const glm::vec3 c = pos + fwd * (0.02f * liz::kS);
    y = std::max(y, surface(c.x, c.z) - 0.0035f * liz::kS - std::sin(pitch) * 0.02f * liz::kS);
    glm::mat4 B(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(pos.x, y + lift, pos.z, 1.0f));
    return B * glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1.0f), roll, glm::vec3(0, 0, 1));
}

// The tongue's pitch against the head (radians, + up) for a head with the world matrix H: it points kTongueDown under
// the level in the world, never more than 40 degrees under the head's own axis and never over it.
// (make_lizard.py tongue_rel is the same rule, for its pictures.)
constexpr float kLizTongueDown = 0.12f;         // 7 degrees
inline float liz_tongue_pitch(const glm::mat4& H) {
    const glm::vec3 f = glm::normalize(glm::vec3(H * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
    const float head = std::asin(std::clamp(f.y, -1.0f, 1.0f));
    return std::clamp(-kLizTongueDown - head, glm::radians(-40.0f), 0.0f);
}

// The parts' matrices (world) for the lizard as it is, and how far the tongue is out (0 .. 1).
// (bend: the spine's; lid: how far the eyes are shut; throat: how far it is pumped out, 0 .. 1)
struct LizardPose { glm::mat4 part[liz::kParts]; float tongue = 0.0f; float bend = 0.0f; float lid = 0.0f; float throat = 0.0f; };
LizardPose lizard_pose(const Lizard& L, const std::function<float(float, float)>& surface = {});      // (story_lizard.cpp)

// ONE SKIN (2026-12-23; the owner: "improve animations and looks of the lizard" - head, trunk and five tail pieces were stiff
// tubes pushed into each other: a step at the neck, a round stump at the hips). The seven parts share their rings at the cuts;
// each frame every vertex follows its station along the animal, and near a joint the frames of both sides are mixed.
// skin part i (0 .. 6): kBody, kHead, kTail1 ..; its joint, in the straight model
constexpr int kLizSkins = 2 + liz::kTails;
inline int liz_skin_part(int i) { return i < 2 ? i : liz::kTail1 + i - 2; }
inline glm::vec3 liz_skin_joint(int i) { return i == 0 ? glm::vec3(0.0f) : i == 1 ? liz::neck() : liz::tail(i - 2); }
glm::mat4 lizard_station(const LizardPose& P, float z);      // straight model -> world, at the station z
struct LizVertex { glm::vec3 p, n; };
// The vertices of skin part i (about its joint, as the file has them), bent, in the part's own frame of this pose.
void lizard_skin(const LizardPose& P, int i, const std::vector<LizVertex>& rest, std::vector<LizVertex>& out);

}  // namespace vibe::game::story
