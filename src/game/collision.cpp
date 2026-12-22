#include "game/collision.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vibe::collision {

namespace {
constexpr float kEpsilon = 1e-4f;
}

bool aabb_overlap(const AABB& a, const AABB& b) {
    // Strict: exact face-touching counts as NOT overlapping. Required so the
    // player can rest on the floor without being treated as penetrating it.
    return a.min.x < b.max.x && a.max.x > b.min.x &&
           a.min.y < b.max.y && a.max.y > b.min.y &&
           a.min.z < b.max.z && a.max.z > b.min.z;
}

AABB aabb_translate(const AABB& a, glm::vec3 d) {
    return AABB{ a.min + d, a.max + d };
}

SweepResult sweep_aabb(const AABB& moving, glm::vec3 displacement, const AABB& fixed) {
    if (aabb_overlap(moving, fixed)) {
        return { false, 1.0f, glm::vec3(0.0f) };
    }

    glm::vec3 entry(0.0f);
    glm::vec3 exit(0.0f);

    for (int i = 0; i < 3; ++i) {
        if (std::abs(displacement[i]) < std::numeric_limits<float>::epsilon()) {
            if (moving.max[i] < fixed.min[i] || moving.min[i] > fixed.max[i]) {
                return { false, 1.0f, glm::vec3(0.0f) };
            }
            entry[i] = -std::numeric_limits<float>::infinity();
            exit[i]  =  std::numeric_limits<float>::infinity();
        } else if (displacement[i] > 0.0f) {
            entry[i] = (fixed.min[i] - moving.max[i]) / displacement[i];
            exit[i]  = (fixed.max[i] - moving.min[i]) / displacement[i];
        } else {
            entry[i] = (fixed.max[i] - moving.min[i]) / displacement[i];
            exit[i]  = (fixed.min[i] - moving.max[i]) / displacement[i];
        }
    }

    float entry_time = std::max({ entry.x, entry.y, entry.z });
    float exit_time  = std::min({ exit.x,  exit.y,  exit.z });

    if (entry_time > exit_time || entry_time < 0.0f || entry_time > 1.0f) {
        return { false, 1.0f, glm::vec3(0.0f) };
    }

    glm::vec3 normal(0.0f);
    if (entry.x >= entry.y && entry.x >= entry.z) {
        normal.x = displacement.x > 0.0f ? -1.0f : 1.0f;
    } else if (entry.y >= entry.x && entry.y >= entry.z) {
        normal.y = displacement.y > 0.0f ? -1.0f : 1.0f;
    } else {
        normal.z = displacement.z > 0.0f ? -1.0f : 1.0f;
    }

    return { true, entry_time, normal };
}

namespace {
// Push `pos` out of any world brush it currently penetrates, along the axis
// of smallest penetration. Repeats up to `max_passes` times to escape corners.
glm::vec3 depenetrate(const AABB& player, glm::vec3 pos,
                      std::span<const AABB> world, int max_passes = 4) {
    auto box_at = [&](glm::vec3 p) {
        return aabb_translate(player, p - 0.5f * (player.min + player.max));
    };
    for (int pass = 0; pass < max_passes; ++pass) {
        bool moved = false;
        AABB box = box_at(pos);
        for (const AABB& w : world) {
            int   min_axis = -1;
            float min_pen  = std::numeric_limits<float>::infinity();
            float min_dir  = 0.0f;
            bool  overlap  = true;
            for (int i = 0; i < 3; ++i) {
                float push_pos = w.max[i] - box.min[i];  // distance to clear in +i
                float push_neg = box.max[i] - w.min[i];  // distance to clear in -i
                if (push_pos <= 0.0f || push_neg <= 0.0f) { overlap = false; break; }
                float pen = std::min(push_pos, push_neg);
                if (pen < min_pen) {
                    min_pen  = pen;
                    min_axis = i;
                    min_dir  = (push_pos < push_neg) ? 1.0f : -1.0f;
                }
            }
            if (overlap && min_axis >= 0) {
                pos[min_axis] += min_dir * (min_pen + kEpsilon);
                box = box_at(pos);
                moved = true;
            }
        }
        if (!moved) break;
    }
    return pos;
}

struct Floor {
    float gap;
    size_t index;
};

// Straight down, only the horizontal footprint and the top face matter.
// Ignore surfaces already inside the body, as sweep_aabb does.
Floor floor_below(const AABB& box, std::span<const AABB> world, float max_drop) {
    Floor best{max_drop, world.size()};
    for (size_t i = 0; i < world.size(); ++i) {
        const auto& w = world[i];
        const float gap = box.min.y - w.max.y;
        if (gap < 0.f || gap >= best.gap) continue;
        if (box.max.x <= w.min.x || box.min.x >= w.max.x ||
            box.max.z <= w.min.z || box.min.z >= w.max.z) continue;
        best = {gap, i};
        if (gap == 0.f) break;
    }
    return best;
}
}

MoveResult slide_move(const AABB& player, glm::vec3 position, glm::vec3 velocity,
                      std::span<const AABB> world, float dt, int max_iterations,
                      size_t static_count) {
    if (static_count > world.size()) static_count = world.size();
    // Maximum height of a vertical step the player can climb without jumping.
    // Walking into a riser ≤ kStepHeight: the player is automatically lifted
    // onto the step's top surface. Walking into a wall ≥ kStepHeight: blocked
    // as before. 0.45 m matches a generous flight of stairs (~30 cm steps
    // with margin) without letting the player walk up boxes meant as cover.
    constexpr float kStepHeight = 0.45f;

    auto box_at = [&](glm::vec3 p) {
        return aabb_translate(player, p - 0.5f * (player.min + player.max));
    };

    struct SweepHit { float t; glm::vec3 n; size_t idx; };
    auto best_sweep = [&](AABB swept_box, glm::vec3 displacement) {
        SweepHit best{1.0f, glm::vec3(0.0f), static_cast<size_t>(-1)};
        // Broadphase: build the AABB enclosing the entire swept volume
        // (swept_box ∪ swept_box+displacement), then test each world
        // AABB against it cheaply before doing the full sweep_aabb.
        // sweep_aabb itself is ~30 cycles per call; aabb_overlap is ~6.
        // With ~190 brushes × 60 dyn_props × 4 iters × 6 ticks the
        // skip rate dominates the tick cost.
        AABB env;
        env.min = glm::min(swept_box.min, swept_box.min + displacement);
        env.max = glm::max(swept_box.max, swept_box.max + displacement);
        for (size_t i = 0; i < world.size(); ++i) {
            if (!aabb_overlap(env, world[i])) continue;
            SweepResult r = sweep_aabb(swept_box, displacement, world[i]);
            if (!r.hit || r.t > best.t) continue;
            // A foundation and its sill can share a front face. Use the
            // full blocking height regardless of the order of the boxes.
            // A pushable at the same face always blocks an automatic step.
            if (r.t < best.t || (best.idx < static_count && r.normal.y == 0.f &&
                best.n == r.normal && (i >= static_count || world[i].max.y > world[best.idx].max.y)))
                best = {r.t, r.normal, i};
        }
        return best;
    };

    position = depenetrate(player, position, world);
    glm::vec3 remaining = velocity * dt;
    glm::vec3 pos = position;
    bool grounded = false;
    float step_amount = 0.0f;

    for (int iter = 0; iter < max_iterations; ++iter) {
        if (glm::dot(remaining, remaining) < kEpsilon * kEpsilon) break;

        AABB swept_box = box_at(pos);
        SweepHit hit = best_sweep(swept_box, remaining);
        float earliest_t = hit.t;
        glm::vec3 hit_normal = hit.n;
        bool any_hit = earliest_t < 1.0f;
        bool hit_static = any_hit && hit.idx < static_count;

        if (!any_hit) {
            // Free travel — no skin offset.
            pos += remaining;
            remaining = glm::vec3(0.0f);
            break;
        }

        // Climb only the riser that blocked us. Lifting by the full step
        // allowance jams low curbs under ceilings and can skip a second
        // obstacle. Sweep up, across and down onto a static support.
        // A rising jump is still a jump at high tick rates. Downward
        // travel includes gravity while walking but excludes a long fall.
        const bool is_horiz_move = remaining.y <= 0.f && remaining.y > -.30f;
        const float rise = hit_static ? world[hit.idx].max.y - swept_box.min.y : 0.f;
        if (is_horiz_move && std::abs(hit_normal.y) < 0.5f &&
            rise > 0.f && rise + step_amount <= kStepHeight) {
            const float lift = rise + kEpsilon;
            const glm::vec3 up(0.f, lift, 0.f);
            const glm::vec3 horizontal(remaining.x, 0.f, remaining.z);
            const auto lifted = box_at(pos + up);
            if (lifted.min.y >= world[hit.idx].max.y && best_sweep(swept_box, up).t == 1.f) {
                const auto across = best_sweep(lifted, horizontal);
                const float travel = across.t == 1.f ? 1.f : std::max(0.f, across.t - kEpsilon);
                if (travel > earliest_t) {
                    const auto stepped = pos + up + horizontal * travel;
                    const auto floor = floor_below(box_at(stepped), world, lift);
                    if (floor.index < static_count && floor.gap < lift - kEpsilon) {
                        auto landed = stepped;
                        landed.y -= std::max(0.f, floor.gap - kEpsilon);
                        step_amount += landed.y - pos.y;
                        pos = landed;
                        grounded = true;
                        velocity.y = 0.f;
                        // Let the next iteration handle a second riser or slide
                        // along the next wall with the unspent horizontal motion.
                        remaining = horizontal * (1.f - travel);
                        continue;
                    }
                }
            }
        }

        // Move up to (but not into) the contact, leaving a small skin distance.
        float move_t = std::max(0.0f, earliest_t - kEpsilon);
        pos += remaining * move_t;

        if (hit_normal.y > 0.7f) grounded = true;

        // Slide: project remaining displacement onto the contact plane.
        glm::vec3 leftover = remaining * (1.0f - earliest_t);
        float into_plane = glm::dot(leftover, hit_normal);
        leftover -= hit_normal * into_plane;
        remaining = leftover;

        // Cancel velocity component into the surface so subsequent frames don't
        // re-accumulate into it.
        float vel_into = glm::dot(velocity, hit_normal);
        if (vel_into < 0.0f) velocity -= hit_normal * vel_into;
    }

    return { pos, velocity, grounded, step_amount };
}

float step_down(const AABB& player, glm::vec3 position, std::span<const AABB> world, float max_drop) {
    const AABB box = aabb_translate(player, position - 0.5f * (player.min + player.max));
    const auto floor = floor_below(box, world, max_drop);
    if (floor.index == world.size()) return -1.f;
    return std::max(0.f, floor.gap - max_drop * kEpsilon);
}

} // namespace vibe::collision
