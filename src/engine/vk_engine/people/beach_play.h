#pragma once
// THE BEACH'S FRIENDS AS THEY ARE DRAWN (npc/beach_life.h says what they do): which of the clips of
// assets/character/beach_motion.qanim somebody plays and where in it, where he looks, and the volleyball and the flying
// disc. Everything follows View::act_t (the games' one clock, or how far down on the sand) - nothing is remembered here.
#include "npc/beach_life.h"
#include "sports_kit.h"

#include <glm/gtc/matrix_transform.hpp>

#include <span>

namespace vibe::beachplay {
namespace bl = npc::beachlife;

struct Clip { const char* name = nullptr; float t = -1.0f; };      // (t < 0: the loop's own clock)
inline bool at_it(const npc::View& v) {
    return v.kind == npc::Kind::Person && v.act == npc::Act::None && npc::mood_of(v.mood) == npc::Mood::Calm &&
           ((v.pose == npc::Pose::Stand && bl::game(v.style)) || (v.pose == npc::Pose::Work && v.style >= bl::kSplash && v.style <= bl::kRing));
}
inline Clip clip(const npc::View& v) {
    if (v.pose == npc::Pose::Stand) {
        static const char* kGame[] = { "kimodo_beach_hit", "kimodo_beach_set", "kimodo_beach_disc" };
        return { kGame[v.style - bl::kHit], bl::time(v.yaw, v.act_t) };
    }
    static const char* kSplashes[] = { "kimodo_beach_splash_a", "kimodo_beach_splash_b", "kimodo_beach_splash_c" };
    static const char* kRings[] = { "kimodo_beach_ring_a", "kimodo_beach_ring_b", "kimodo_beach_ring_c", "kimodo_beach_ring_d" };
    static const char* kCastles[] = { "kimodo_beach_castle_a", "kimodo_beach_castle_b" };
    if (v.style == bl::kSplash) return { kSplashes[v.id % 3u] };
    if (v.style == bl::kCream) return { "kimodo_beach_cream" };
    const bool ring = v.style == bl::kRing;
    if (v.act_t >= bl::kRise) return { ring ? "kimodo_beach_ring_up" : "kimodo_beach_castle_up", v.act_t - bl::kRise };
    if (v.act_t < bl::kDown) return { ring ? "kimodo_beach_ring_down" : "kimodo_beach_castle_down", v.act_t };
    return { ring ? kRings[v.id % 4u] : kCastles[v.id % 2u] };
}

// Do all four of a court's players play? Then the ball is in the air - in the world.
inline bool ball(std::span<const npc::View> views, const npc::View& v, glm::vec3& at) {
    if (v.style != bl::kHit && v.style != bl::kSet) return false;
    const glm::vec3 c = bl::court_centre(v.aim, v.yaw, v.style);
    int n = 0;
    for (const npc::View& o : views)
        n += at_it(o) && !o.hidden && o.pose == npc::Pose::Stand && (o.style == bl::kHit || o.style == bl::kSet) && glm::distance(bl::court_centre(o.aim, o.yaw, o.style), c) < 1.5f ? 1 : 0;
    // (the court's frame is that of the side that faces -z)
    at = c + bl::ball(v.act_t);
    return n == 4;
}
inline const npc::View* partner(std::span<const npc::View> views, const npc::View& v) {
    const glm::vec3 there = bl::from_base(v.aim, v.yaw, glm::vec3(0.0f, 0.0f, bl::kDiscApart));
    for (const npc::View& o : views)
        if (o.id != v.id && at_it(o) && !o.hidden && o.pose == npc::Pose::Stand && o.style == bl::kDisc && glm::distance(glm::vec2(o.aim.x, o.aim.z), glm::vec2(there.x, there.z)) < 1.5f) return &o;
    return nullptr;
}
// The disc on its way from `from` to `to`: spinning, banked a little, a flat bow to the thrower's right.
inline glm::mat4 disc_flying(const npc::View& from, const npc::View& to, float k) {
    const glm::vec3 a = bl::from_base(from.aim, from.yaw, bl::kDiscOut), b = bl::from_base(to.aim, to.yaw, bl::kDiscIn);
    const glm::vec3 right(std::cos(from.yaw), 0.0f, std::sin(from.yaw));
    const float bow = 4.0f * k * (1.0f - k);
    const glm::vec3 p = glm::mix(a, b, k) + right * (0.55f * bow) + glm::vec3(0.0f, 0.42f * bow, 0.0f);
    const glm::vec3 fwd = glm::normalize(b - a);
    return glm::translate(glm::mat4(1.0f), p) * glm::rotate(glm::mat4(1.0f), 0.30f * (1.0f - 1.6f * k), fwd) * glm::rotate(glm::mat4(1.0f), k * 48.0f, glm::vec3(0.0f, 1.0f, 0.0f));
}
// ... and in a hand (model space): its edge between the fingers and the thumb.
inline glm::mat4 disc_held(glm::vec3 wrist, glm::vec3 knuckle) {
    const glm::vec3 y = glm::normalize(knuckle - wrist);
    glm::vec3 n = glm::vec3(0.0f, 1.0f, 0.0f) - y * y.y;
    n = glm::dot(n, n) > 0.02f ? glm::normalize(n) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 x = glm::cross(y, n);
    return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(n, 0.0f), glm::vec4(glm::cross(x, n), 0.0f), glm::vec4(knuckle + y * 0.145f, 1.0f));
}

// Where somebody looks (world), or false: the ball, the disc, whoever talks in the ring, the sand between the hands.
inline bool look(std::span<const npc::View> views, const npc::View& v, double now, glm::vec3& at) {
    if (v.pose == npc::Pose::Stand) {
        if (v.style != bl::kDisc) return ball(views, v, at);
        const npc::View* o = partner(views, v);
        if (!o) return false;
        const float mine = bl::flight(bl::time(v.yaw, v.act_t)), theirs = bl::flight(bl::time(o->yaw, v.act_t));
        at = mine >= 0.0f ? glm::vec3(disc_flying(v, *o, mine)[3]) : theirs >= 0.0f ? glm::vec3(disc_flying(*o, v, theirs)[3]) : o->pos + glm::vec3(0.0f, 1.5f, 0.0f);
        return true;
    }
    if (v.style != bl::kRing && v.style != bl::kSplash) return false;
    const npc::View* with[bl::kMost]; int n = 0;
    for (const npc::View& o : views) if (n < bl::kMost && at_it(o) && !o.hidden && o.style == v.style && o.pose == v.pose && glm::distance(o.pos, v.pos) < 4.5f) with[n++] = &o;
    if (n < 2) return false;
    const uint32_t slot = uint32_t(now / 5.5);
    const npc::View* who = with[(slot * 2654435761u >> 13) % uint32_t(n)];
    if (who->id == v.id) who = with[(slot + 1u + v.id) % uint32_t(n)];
    if (who->id == v.id) return false;
    at = who->pos + glm::vec3(0.0f, v.style == bl::kRing ? 0.78f : 1.5f, 0.0f);
    return true;
}
}  // namespace vibe::beachplay
