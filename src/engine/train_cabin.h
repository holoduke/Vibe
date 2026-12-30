#pragma once
// WHAT IS SOLID INSIDE A TRAIN'S CAR (2026-12-30; no engine types; tests/test_train_ride.cpp; who walks there: vk_engine/places/train_walk.cpp)
//
// The player walks about in a moving car as on a floor that stands still: his step is made in the car's own metres, against these boxes, and he is then where the car is.
// The metres are npc/train_ride.h's (x right, y up from the rails, z back), the measures tools/planet/neo_train.py's: keep in step.
#include "game/collision.h"
#include "npc/train_ride.h"

#include <vector>

namespace vibe::train_cabin {

constexpr float kCarLong = 11.6f;      // from one car's middle to the next one's
constexpr float kOpen = .6f;           // a door so far open lets him through

// One car whose middle lies `ahead` metres before the frame's: into `out`. open: how far its doors are, on its left and its right.
inline void car(std::vector<collision::AABB>& out, npc::trainride::Car kind, float ahead, float left, float right) {
    using namespace npc::trainride;
    const bool cab = kind != Car::Middle; const float turn = kind == Car::Tail ? -1.f : 1.f, end = cab ? 3.96f : 5.60f, f = kFloor;
    // x0, x1: along the car, forward (of a car with its cab in front); z0, z1: to its right
    const auto put = [&](float x0, float x1, float y0, float y1, float z0, float z1) {
        x0 = ahead + turn * x0; x1 = ahead + turn * x1;
        out.push_back({ { std::min(z0, z1), y0, -std::max(x0, x1) }, { std::max(z0, z1), y1, -std::min(x0, x1) } });
    };
    put(-5.60f, end, f - .20f, f, -1.33f, 1.33f); put(-5.60f, end, 3.06f, 3.30f, -1.33f, 1.33f);
    for (const float s : { -1.f, 1.f }) {
        const float open = s < 0 ? left : right;
        put(-5.60f, -kDoor - .62f, f, 3.06f, s * 1.20f, s * 1.33f); put(-kDoor + .62f, kDoor - .62f, f, 3.06f, s * 1.20f, s * 1.33f); put(kDoor + .62f, end, f, 3.06f, s * 1.20f, s * 1.33f);
        for (const float d : { -kDoor, kDoor }) { if (open < kOpen) put(d - .62f, d + .62f, f, 3.06f, s * 1.20f, s * 1.33f); else put(d - .62f, d + .62f, 2.80f, 3.06f, s * 1.20f, s * 1.33f); }
        // benches with the panes at their ends, the cupboards beside the way through
        put(-2.30f, 2.30f, f, 1.62f, s * .66f, s * 1.20f); put(-5.04f, -3.88f, f, 1.62f, s * .66f, s * 1.20f); put(-5.56f, -5.04f, f, 2.90f, s * .62f, s * 1.20f);
        if (!cab) { put(3.88f, 5.04f, f, 1.62f, s * .66f, s * 1.20f); put(5.04f, 5.56f, f, 2.90f, s * .62f, s * 1.20f); }
        // the way through to the next car
        put(-5.80f, -5.54f, f, 2.90f, s * .48f, s * 1.20f); if (!cab) put(5.54f, 5.80f, f, 2.90f, s * .48f, s * 1.20f);
    }
    put(-5.81f, -5.56f, f - .20f, f, -.60f, .60f);
    if (cab) put(3.96f, 4.20f, f, 3.06f, -1.33f, 1.33f); else put(5.56f, 5.81f, f - .20f, f, -.60f, .60f);
    // (the platform before an open side: he steps over the gap in this frame, and is one of the world's walkers from there)
    if (left >= kOpen) put(-5.60f, 5.60f, f - .20f, f, -6.f, -1.33f);
    if (right >= kOpen) put(-5.60f, 5.60f, f - .20f, f, 1.33f, 6.f);
}

// Is somebody whose feet are at p (in the car's metres) in it, or in one of its doorways? `most`: how far to the side still counts.
inline bool inside(glm::vec3 p, float most) {
    return std::abs(p.z) < 5.81f && std::abs(p.x) < most && p.y > npc::trainride::kFloor - .4f && p.y < npc::trainride::kFloor + 1.6f;
}

}  // namespace vibe::train_cabin
