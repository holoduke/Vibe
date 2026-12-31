#pragma once
// THE BACK OF WHAT ONE SITS ON (2026-12-31). The seated clips lean back as the chair of the take did, and what lies over them - a standing
// take's upper body, talking or listening - on a pelvis tipped back goes further still: the neck 20 - 33 cm behind the hips. A diner's booth
// has its back 12 cm behind the seat's point: a guest "sat back" right through it, the head behind the bench. So the trunk is brought up to
// what is there: the pelvis, the small of the back, the chest and the neck each no further than the back's own surface; on a stool or a
// bench without a back nobody leans on nothing. Used by CharacterAnimator::seat_rest_layer (life_layers.cpp). Tests: tests/anim/test_free_arms.cpp [seatlean].
#include <algorithm>
#include <cmath>

namespace vibe::anim::seatrest {

// How far behind the joints the body's own back is (m): pelvis and small of the back, chest, neck.
constexpr float kLow = 0.115f, kChest = 0.105f, kNeck = 0.065f;
constexpr float kHipsOver = 0.10f;      // the hips' joint over the seat (npc_world.cpp action_hips)
constexpr float kNoBack = 0.17f;        // a seat without a back: how far behind its point the trunk may be, straight up
constexpr float kHipsDeep = 0.155f;     // the hips' joint before a back: nearer than this the hips come forward
constexpr float kMostTurn = 0.60f;      // radians, a joint

struct Back { float at = kNoBack, lean = 0.0f; };      // metres behind the seat's point at the seat's height; the tangent it leans back with

// The surface at `y` metres over the seat, behind the seat's point.
inline float surface(const Back& b, float y) { return b.at + b.lean * std::max(y, 0.0f); }

// x where positive, 0 where negative, round the corner within `soft` (no sudden start as a clip leans into the back).
inline float over(float x, float soft) { return x <= -soft ? 0.0f : x >= soft ? x : (x + soft) * (x + soft) / (4.0f * soft); }

// How far a bone from (y, z) to (y + dy, z + dz) - up, back; from the seat's point - turns forward (radians) so that its end is no further back
// than `flesh` before the surface.
inline float turn(const Back& b, float y, float z, float dy, float dz, float flesh) {
    const float len = std::sqrt(dy * dy + dz * dz);
    if (len < 1e-3f || dy <= 0.0f) return 0.0f;
    const float room = surface(b, y + dy) - flesh - z, now = std::atan2(dz, dy), most = std::asin(std::clamp(room / len, -0.7f, 0.95f));
    return std::min(over(now - most, 0.02f), kMostTurn);
}
}  // namespace vibe::anim::seatrest
