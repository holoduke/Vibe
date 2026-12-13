#pragma once
// HOW FAR A POSE LEANS BACK AND LOOKS UP (2026-12-13, agent "leanback"; docs/animation/lafan.md "Leaning back"). From the joints'
// model-space places alone (the model's forward is -z), each less the skeleton's own at rest:
//   trunk_back     hips -> neck against the vertical, degrees (+ back)
//   face_up        the head -> the mid-eyes against the horizontal, degrees (+ up)
//   face_on_chest  face_up plus the chest's own tilt back (Spine2 -> neck): the face against the chest
//   hips_behind    the hips behind the middle of the feet, cm (+ behind)
// vibe_animgait lean and tests/anim/test_gait.cpp [lean] use it.
#include "anim/skeleton_def.h"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace vibe::anim {

struct LeanNumbers { float trunk_back = 0, face_up = 0, face_on_chest = 0, hips_behind = 0; };

inline LeanNumbers lean_raw(const std::vector<glm::vec3>& P, const Rig& rig, int eye_l, int eye_r) {
    auto at = [&](Role r) { return P[size_t(rig[r])]; };
    const glm::vec3 t = at(Role::Neck) - at(Role::Hips), c = at(Role::Neck) - at(Role::Spine2);
    const glm::vec3 eyes = eye_l >= 0 && eye_r >= 0 ? 0.5f * (P[size_t(eye_l)] + P[size_t(eye_r)]) : at(Role::Head) + glm::vec3(0.0f, 0.05f, -0.1f);
    const glm::vec3 e = eyes - at(Role::Head);
    LeanNumbers n;
    n.trunk_back = glm::degrees(std::atan2(t.z, t.y));
    n.face_up = glm::degrees(std::atan2(e.y, std::sqrt(e.x * e.x + e.z * e.z)));      // (against the horizontal whichever way the head turns)
    n.face_on_chest = glm::degrees(std::atan2(c.z, c.y));       // (the chest's tilt here; lean_of adds the face)
    const glm::vec3 feet = 0.5f * (at(Role::LeftFoot) + at(Role::RightFoot));
    n.hips_behind = (at(Role::Hips).z - feet.z) * 100.0f;
    return n;
}

// `rest`: lean_raw of the rest pose.
inline LeanNumbers lean_of(const std::vector<glm::vec3>& P, const Rig& rig, int eye_l, int eye_r, const LeanNumbers& rest) {
    const LeanNumbers r = lean_raw(P, rig, eye_l, eye_r);
    LeanNumbers n;
    n.trunk_back = r.trunk_back - rest.trunk_back;
    n.face_up = r.face_up - rest.face_up;
    n.face_on_chest = n.face_up + (r.face_on_chest - rest.face_on_chest);
    n.hips_behind = r.hips_behind - rest.hips_behind;
    return n;
}

}  // namespace vibe::anim
