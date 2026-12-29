#pragma once
// A GUEST'S TURN AT THE LANE (2026-12-29, the owner: "the bowling throw animation. It looks off. It's a wrong weird throw"). It was a clip made from a
// sentence with a hand-drawn way of the arm laid over it: the body walked off from under its own arm. Now one motion does it all (tools/anim/acts_bowling.py,
// people/bowler_pose.h): the ball off the return, four steps and a slide, the ball let go beside the sliding shoe, then what the pins did, and the walk back.
// Here is where he is and what he does at any moment of his lane's clock (party_centre.h roll_at). No engine types; tests: tests/test_party_centre.cpp.
#include "engine/party_centre.h"

namespace vibe::party {
constexpr float kThrowRelease = 2.6f, kThrowS = 4.66f;         // the throw's clip: the ball leaves the hand, the clip is over
constexpr float kTakeLift = 1.0f, kTakeS = 2.56f;              // the ball off the return: both hands have it, he stands with it
constexpr float kRunUp = 3.15f, kBowlerX = -0.22f;             // where he begins: behind the foul line, and to the left of the lane's middle (the arm swings on his right)
constexpr float kBehind = 0.11f;                               // (a body is drawn this far behind its place: net_anim.h eye_back_offset)
constexpr float kTakeReach = 0.52f;                            // ... and the ball he takes lies this far before the body
constexpr float kReturnX = 0.868f, kReturnY = 0.47f;           // the ball return, between a pair's lanes; a ball's middle on it
constexpr float kReturnAt = kSweepAt + 2.6f;                   // the ball is back
constexpr float kBackAt = 10.6f, kBackS = 0.8f, kWalkS = 2.8f, kFaceS = 0.4f, kTakeAt = kBackAt + kBackS + kWalkS + kFaceS, kMarkS = 0.95f;

inline float to_return(int lane) { return lane % 2 ? -1.0f : 1.0f; }      // on which side of the lane the return stands
// The ball on the return, from the lane's foul line: x across, y up, z back from it. It rolls out of the hood when the machine sends it back.
inline glm::vec3 returned(int lane, float t = 1e9f) {
    const float rest = lane % 2 ? 3.30f : 3.415f, u = std::clamp((t - kReturnAt) / 0.9f, 0.0f, 1.0f);
    return { to_return(lane) * (kReturnX - 0.115f), kReturnY, rest + 0.40f * (1.0f - u) * (1.0f - u) };
}
struct Bowler {
    enum class Does : uint8_t { Hold, Throw, Watch, React, Turn, Walk, Take, Carry } does = Does::Hold;
    glm::vec2 at{ kBowlerX, kRunUp };                          // from the foul line: x across, y back from it (during the throw: where he began)
    float yaw = 0.0f, t = 0.0f, speed = 0.0f;                  // 0 looks down the lane; seconds into what he does; m/s
};
// t: the lane's clock; idle: this turn has no ball (a strike before it); more: another ball follows; went: how far the throw took him (x, and down the lane)
inline Bowler bowler_at(float t, int lane, bool idle, bool more, glm::vec2 went) {
    using Does = Bowler::Does;
    const float side = to_return(lane), quarter = 1.5707963f;
    const glm::vec2 mark(kBowlerX, kRunUp), line = mark + glm::vec2(went.x, -went.y);
    const glm::vec3 ball = returned(lane);
    const glm::vec2 rack(ball.x - side * (kTakeReach - kBehind), ball.z), d = rack - line;
    const float home = std::abs(std::atan2(d.x, -d.y));        // (the way back, turned over the side the return is on)
    const auto turned = [&](float a, float b, float from, float s) { return side * (a + (b - a) * ease(from, from + s, t)); };
    Bowler b;
    if (t >= kTakeAt && more) {
        b.at = rack; b.yaw = side * quarter; b.t = t - kTakeAt; b.does = Does::Take;
        if (b.t < kTakeS) return b;
        const float on = kTakeAt + kTakeS, u = ease(on, on + kMarkS, t);
        b.at = glm::mix(rack, mark, u); b.yaw = turned(quarter, 0.0f, on, kMarkS); b.t = t - on;
        b.does = b.t < kMarkS ? Does::Carry : Does::Hold;
        if (b.does == Does::Carry) b.speed = glm::distance(rack, mark) / kMarkS;
        return b;
    }
    if (idle) {
        b.at = rack; b.does = Does::Watch; b.t = t;
        if (more && t > kTakeAt - 0.8f) { b.does = Does::Turn; b.yaw = turned(0.0f, quarter, kTakeAt - 0.8f, 0.7f); }
        return b;
    }
    const float from = kRelease - kThrowRelease, landed = kRelease + kRollS + 0.5f;
    if (t < from) { b.t = t; return b; }
    if (t < from + kThrowS) { b.does = Does::Throw; b.t = t - from; return b; }
    b.at = line;
    if (t < landed) { b.does = Does::Watch; b.t = t - from - kThrowS; return b; }
    if (t < kBackAt) { b.does = Does::React; b.t = t - landed; return b; }
    b.does = Does::Turn; b.t = t - kBackAt;
    if (b.t < kBackS) { b.yaw = turned(0.0f, home, kBackAt, kBackS); return b; }
    if ((b.t -= kBackS) < kWalkS) { b.does = Does::Walk; b.at = glm::mix(line, rack, b.t / kWalkS); b.yaw = side * home; b.speed = glm::length(d) / kWalkS; return b; }
    b.t -= kWalkS; b.at = rack; b.yaw = turned(home, more ? quarter : 0.0f, kBackAt + kBackS + kWalkS, more ? kFaceS : 0.9f);
    if (!more && b.t > 0.9f) b.does = Does::Watch;
    return b;
}
}  // namespace vibe::party
