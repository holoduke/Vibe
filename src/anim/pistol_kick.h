#pragma once
// A PISTOL'S SHOT IN THE HANDS (2027-01-01). From a filmed shot (30 pictures a second, a soldier side on - docs/systems/gameplay.md
// "Measured on real film"): the muzzle flips up 30 degrees about the wrists within 0.06 s and is most of the way back at 0.12 s; the
// straight arms go up slower, 5.5 degrees about the shoulders at 0.15 s, and are down again at 0.43 s. The head does not move.
// Until then the gun tipped 6 degrees for a tenth of a second and the arms stood still.
#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace vibe::anim::pistol {

constexpr float kKickFor = 0.44f;      // s until it is over

inline float kick_ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
// x: the wrists' flip, y: the arms' rise, each 0 .. 1, t seconds after the shot
inline glm::vec2 kick(float t) {
    if (t <= 0.0f || t >= kKickFor) return glm::vec2(0.0f);
    const float flip = t < 0.055f ? kick_ease(t / 0.055f) : t < 0.125f ? 1.0f - 0.72f * kick_ease((t - 0.055f) / 0.070f) : 0.28f * (1.0f - kick_ease((t - 0.125f) / 0.240f));
    const float rise = t < 0.140f ? kick_ease(t / 0.140f) : t < 0.190f ? 1.0f : 1.0f - kick_ease((t - 0.190f) / 0.250f);
    return { flip, rise };
}

}  // namespace vibe::anim::pistol
