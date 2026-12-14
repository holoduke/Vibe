#pragma once
// THE GROUND UNDER A BODY AND ITS CAPSULE'S SUPPORT (2026-12-14, agent "outfit_floor"; vk_engine/player_body.cpp). The ground lookup
// the animator and the motion planner are given (VulkanEngine::anim_ground_height: the terrain, the paved pads and pavements, the
// collider boxes near the player) has gaps where a floor is not one box - a doorway between two slabs, a lift's threshold, a
// window, a shaft - and there it gives what lies below: on floor 33 of the tower the terrain 132 m down. More than kSupportDrop
// under the height the player's capsule stands on, the lookup is not believed: that support is the ground there. A step down
// (the controller's 0.45 m) is believed; a real fall is a fall (the support lapses when the capsule leaves it - player_body.cpp).
namespace vibe::ground {

constexpr float kSupportDrop = 0.5f;
constexpr float kNoSupport = -1e30f;

inline float with_support(float looked_up, float support) { return looked_up < support - kSupportDrop ? support : looked_up; }

}  // namespace vibe::ground
