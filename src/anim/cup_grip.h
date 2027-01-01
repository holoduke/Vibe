#pragma once
#include "anim/cup_grip_data.h"

#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <iterator>
#include <string_view>

namespace vibe::anim::cup {

// Each build gets five precomputed turns. No solver or vertex queries in the render loop.
// The name guards against a changed cast order. Unknown bodies use the soldier's grip.
inline HandPose pose(int id, std::string_view name, float grasp) {
    const bool known = id >= 0 && size_t(id) < std::size(kContacts) - 1 && name == kContacts[id + 1].name;
    const auto& contact = kContacts[known ? id + 1 : 0];
    HandPose held = kPose;
    for (int f = 0; f < 4; ++f) held.curl[f][0] = .001f * contact.bend[f];
    held.thumb[1] = .001f * contact.bend[4];
    if (grasp >= 1.f) return held;

    // Release on opposite sides of the sleeve. Leaving the thumb at rest would sweep it
    // through the cup as the hand comes off the table.
    HandPose open = held;
    for (auto& f : open.curl) {
        f[0] = std::max(-.14f, f[0] - .36f);
        f[1] *= .4f;
        f[2] *= .4f;
    }
    open.thumb[1] += .18f;
    return mix(open, held, std::max(0.f, grasp));
}

// Recover the item transform from the final skinned right hand after fit, reach limits and
// flinches. A stationary cup on a table stays in its authored frame. Never blend matrix columns.
inline void follow(glm::mat4& item, float weight, glm::vec3 wrist, glm::vec3 middle,
                   glm::vec3 index, glm::vec3 pinky) {
    if (!(weight > 0.f)) return;
    const auto ray = middle - wrist;
    const auto normal = glm::cross(ray, pinky - index);
    if (!(glm::dot(ray, ray) > 1.e-6f && glm::dot(normal, normal) > 1.e-10f)) return;
    const auto f = glm::normalize(ray), n = glm::normalize(normal);
    const glm::mat3 target = glm::mat3(f, n, glm::cross(f, n)) *
                             glm::transpose(glm::mat3(kForward, kPalm, glm::cross(kForward, kPalm)));
    const glm::vec3 center = glm::mix(wrist, middle, .8f) + .028f * n - target * kGrip;
    if (weight >= 1.f) {
        item = glm::mat4(target);
        item[3] = glm::vec4(center, 1.f);
    } else {
        const auto q = glm::normalize(glm::quat_cast(glm::mat3(item)));
        const auto position = glm::mix(glm::vec3(item[3]), center, weight);
        item = glm::mat4_cast(glm::slerp(q, glm::quat_cast(target), weight));
        item[3] = glm::vec4(position, 1.f);
    }
}
}  // namespace vibe::anim::cup
