#pragma once
// NAV QUERY (2026-12-10): what the armed NPCs' fight (npc/combat_ai.h) asks of the world's navigation - a path, a walkable
// line, a clear line of sight, cover near a place. The calls are shaped for a navigation system that answers on its own
// thread: a path is REQUESTED now and its answer is picked up in a later frame (path_ready), so a navmesh with async
// queries (tiles, moving obstacles) plugs in behind this without a change to the fight.
//
// Today's implementation (vk_engine/people/nav_simple.cpp): straight lines with one detour round what the colliders
// say is in the way, and cover found by rays against the colliders plus the cars standing near. No engine types here.
#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::npc {

// A place to take cover at: where to stand (the feet), the way from there to what covers him (unit, level), and how
// high that is: a low thing (a low wall, a car's body) covers him crouched and he stands to fire over it; a high one
// (a building's corner, a wall) covers him standing and he steps out sideways to fire.
struct CoverPoint {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 0.0f, -1.0f};
    bool      low = true;
    bool      over = true; // a low one: he can rise and fire over it (not a van's tail: round its corner only)
    float     top = 1.0f;  // ... and how high it is (m)
    glm::vec3 step{0.0f};  // lateral offset to a visible, walkable point next to tall cover, or past a car's corner
    float round = 0.0f;    // a trunk: how far from its middle he stands; he keeps it between them as the threat goes round (0: not round)
    int vehicle = -1;      // view ID for cover that can drive away
};

// The places behind a tree's trunk (its middle at the ground, its radius): twelve round it, each facing the trunk.
inline void trunk_cover(glm::vec3 mid, float radius, std::vector<CoverPoint>& out) {
    constexpr int kRound = 12;
    const float off = radius + 0.38f;
    for (int k = 0; k < kRound; ++k) {
        const float a = float(k) * (6.2831853f / float(kRound));
        CoverPoint p;
        p.normal = glm::vec3(std::sin(a), 0.0f, -std::cos(a));
        p.pos = mid - p.normal * off;
        p.low = false;
        p.round = off;
        out.push_back(p);
    }
}

// BEHIND A CAR (2027-01-01): not in the middle of its side, where the cabin is as high as he is, but crouched behind a wheel - the
// bonnet or the boot before him to fire over, the corner half a metre off to lean round. Eight places, two at each side and two at
// each end. `mid` its middle on the ground, hl / hw half its length and width, bonnet / boot how high they are (over kFireOver:
// a van's, he fires round the corner only).
constexpr float kFireOver = 1.30f;
constexpr int kCoverPlayersCar = 1000000, kCoverParkedCar = 2000000;      // CoverPoint::vehicle of a players' car (+ its number), of one that is a place's
inline void car_cover(glm::vec3 mid, float yaw, float hl, float hw, float bonnet, float boot, int vehicle, std::vector<CoverPoint>& out) {
    const glm::vec3 f(std::sin(yaw), 0.0f, -std::cos(yaw)), r(std::cos(yaw), 0.0f, std::sin(yaw));
    for (int e = 1; e >= -1; e -= 2)
        for (int s = 1; s >= -1; s -= 2)
            for (int end = 0; end < 2; ++end) {
                const glm::vec3 along = f * float(e), beside = r * float(s);
                CoverPoint p;
                p.pos = mid + (end ? along * (hl + 0.48f) + beside * (hw - 0.42f) : beside * (hw + 0.48f) + along * (hl - 0.50f));
                p.normal = end ? -along : -beside;
                p.step = (end ? beside : along) * 0.62f;
                p.top = e > 0 ? bonnet : boot;
                p.over = p.top <= kFireOver;
                p.vehicle = vehicle;
                out.push_back(p);
            }
}

// Does it stand between him and somebody that way (unit, level)? At a car's corner only until the line passes the corner.
inline bool covers(const CoverPoint& c, glm::vec2 to) {
    const float d = c.normal.x * to.x + c.normal.z * to.y;
    const bool past = c.vehicle >= 0 && c.step.x * to.x + c.step.z * to.y > 0.0f;
    return d >= (c.round > 0.0f ? 0.93f : past ? 0.77f : 0.35f);
}

class NavQuery {
public:
    virtual ~NavQuery() = default;
    // A path for somebody `agent_radius` wide from `from` to `to` (feet). Returns a request number (never 0); the path is
    // picked up by path_ready in a later frame.
    virtual uint32_t request_path(glm::vec3 from, glm::vec3 to, float agent_radius) = 0;
    // True once the request is answered: `out` the points from the start to the end (empty: no way there). The request
    // is forgotten after it is answered. False: not yet (or no such request).
    virtual bool path_ready(uint32_t id, std::vector<glm::vec3>& out) = 0;
    // Can somebody walk straight from a to b (feet)?
    virtual bool raycast_walkable(glm::vec3 a, glm::vec3 b) = 0;
    // Is there a mesh at p, so that raycast_walkable's answer is the ground's and not a guess? (A simple query: its answer is all there is.)
    virtual bool meshed(glm::vec3) { return true; }
    // Nothing solid between two points (eyes, a chest)?
    virtual bool line_clear(glm::vec3 a, glm::vec3 b) = 0;
    // Cover within `radius` of `center` (feet), appended to `out`.
    virtual void cover_candidates(glm::vec3 center, float radius, std::vector<CoverPoint>& out) = 0;
};

}  // namespace vibe::npc
