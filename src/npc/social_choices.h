#pragma once

#include "npc/town.h"
#include <glm/glm.hpp>

namespace vibe::npc::social {

// One visit per player approach. A camera, a passing car and the floor
// above the resident aren't opportunities to improve their opinion.
struct Visit {
    uint32_t player = 0;
    float since = 0, last = -10.f, greeted = -10.f;
    bool answered = false;
    glm::vec3 target{};

    bool same(uint32_t id, float now) const { return id == player && now - last < .25f; }

    bool notice(glm::vec3 delta, glm::vec2 velocity, float yaw, uint32_t id, float now) const {
        const float d2 = delta.x * delta.x + delta.z * delta.z;
        if (std::abs(delta.y) > .65f || d2 > 16.f) return false;
        if (same(id, now) && answered) return true;
        if (d2 > 2.8f * 2.8f || glm::dot(velocity, velocity) > 1.65f * 1.65f) return false;
        const float ahead = delta.x * std::sin(yaw) - delta.z * std::cos(yaw);
        return d2 < .58f * .58f || ahead > .32f * std::sqrt(d2);
    }

    bool ready(uint32_t id, glm::vec3 feet, float now, float sociability, bool crowded) {
        if (!same(id, now)) {
            player = id;
            since = now;
            answered = false;
            greeted = -10.f;
        }
        last = now;
        target = feet + glm::vec3(0, 1.55f, 0);
        return !answered && now - since >= (crowded ? .38f : 1.05f - .55f * sociability);
    }
};

// Both sides have a preference. A previous argument can be resolved,
// while a tired or wary resident is less inclined to approach a stranger.
inline float interest(const town::History& h, uint32_t other, float energy, float caution) {
    const bool friendOf = h.friend_id == other;
    const bool familiar = friendOf || h.life.companion == int(other);
    const float unfinished = h.contact == other ? 1.2f + .1f * h.affinity : 0.f;
    return unfinished + .75f * friendOf + .65f * (h.life.companion == int(other)) -
           (familiar ? .15f : .85f) * (1.f - energy + caution);
}

inline float company(const town::Population& p, int a, int b) {
    if (size_t(a) >= p.history.size() || size_t(b) >= p.history.size()) return 1.f;
    const auto& x = p.history[a];
    const auto& y = p.history[b];
    const bool companion = x.life.companion == b + 1 || y.life.companion == a + 1;
    const bool friends = x.friend_id == uint32_t(b + 1) || y.friend_id == uint32_t(a + 1);
    const bool coworkers = size_t(a) < p.colleagues.size() && p.colleagues[a] == b;
    const auto hobby = p.hobby(a);
    const bool common = hobby != town::Hobby::Other && hobby == p.hobby(b);
    const auto kin = p.kin(a, b, std::max(0, p.minute) / 1440);          // (npc/lives.h)
    const bool tension = x.pending == town::Story::Dispute && x.contact == uint32_t(b + 1);
    return 1.f + 2.f * companion + 1.5f * friends + .6f * coworkers + .5f * common - .8f * tension +
           (tension ? 0.f : 1.4f * town::drawn(kin));
}

// Set once when the pair agrees to talk. The answer uses the same clock
// and the next line of the same exchange, even when the initiator changes.
struct Conversation {
    bool opens = false;
    float reply = 0, finish = 0;

    bool speaking(float elapsed) const { return opens == (elapsed < reply); }
    float turn(float elapsed) const { return elapsed < reply ? elapsed : elapsed - reply; }
    uint8_t line(float elapsed, uint8_t first) const {
        if (!speaking(elapsed) || elapsed >= finish) return 0;
        return uint8_t(first + (opens ? 0 : 1));
    }
};

inline Conversation conversation(const town::Character& a, const town::Character& b,
                                 uint32_t keyA, uint32_t keyB, uint32_t meeting,
                                 bool familiar, town::Story story) {
    const auto initiative = [&](const town::Character& p, uint32_t key) {
        const float variation = float(town::hash(key ^ meeting) >> 16) / 65535.f;
        const float motive = story == town::Story::Dispute ? p.aggression :
                             story == town::Story::Apology ? p.empathy : p.sociability;
        return .4f * p.confidence + .35f * motive + .4f * variation;
    };
    const float x = initiative(a, keyA), y = initiative(b, keyB);
    const bool opens = x == y ? keyA < keyB : x > y;
    const auto& listener = opens ? b : a;
    const float pause = familiar ? .10f : .35f;
    const float reply = 3.25f + pause + .45f * listener.patience;
    return {opens, reply, reply + 3.65f + .55f * (opens ? a.patience : b.patience)};
}

}  // namespace vibe::npc::social
