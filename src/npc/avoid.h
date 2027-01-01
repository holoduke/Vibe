#pragma once
// CROWD AVOIDANCE (2026-12-10, navigation round 2; docs/ARCHITECTURE.md "Navigation"): how somebody on foot picks the
// velocity that takes him where he wants to go without walking into the people round him - sampled velocities, the way
// Detour's crowd does it (DetourObstacleAvoidance), as one plain function of numbers (no world): tests/test_nav.cpp.
//
// On a clear path keep the desired pace. Otherwise score a stop, a slower
// step, four shallow turns and two rings of twelve directions. The score
// combines travel error, continuity, predicted contact and a right bias.
// Only moving NPCs share the steering effort. Players can keep their course.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>

namespace vibe::npc {

constexpr int kAvoidNb = 10;                     // neighbours looked at (the nearest)
constexpr float kAvoidRange = 4.0f;              // m: who is nearer than this is a neighbour

constexpr float kPedestrianRadius = .34f;
constexpr float kPlayerRadius = .35f;
constexpr float kPlayerSpace = .17f;             // extra clearance while planning, outside the body

struct AvoidNb {
    glm::vec2 p{0.0f}, v{0.0f};
    float r = kPedestrianRadius;
    int id = -1;
    bool player() const { return id < -1; }  // -1 is unassigned, NPC slots start at zero
};

// Merge both kinds of walkers into the same bounded steering budget.
struct WalkNeighbours {
    AvoidNb items[kAvoidNb];
    float distance2[kAvoidNb];
    int count=0;

    void add(glm::vec3 origin, glm::vec3 feet, glm::vec2 velocity, float radius, int id) {
        const glm::vec2 delta(feet.x-origin.x,feet.z-origin.z);
        const float d2=glm::dot(delta,delta);
        if (!(d2<=kAvoidRange*kAvoidRange && std::abs(feet.y-origin.y)<=1.5f)) return;
        int k=count;
        if (count==kAvoidNb) {
            if (d2>=distance2[kAvoidNb-1]) return;
            --k;
        } else ++count;
        while (k>0 && distance2[k-1]>d2) {
            items[k]=items[k-1];
            distance2[k]=distance2[k-1];
            --k;
        }
        items[k]={{feet.x,feet.z},velocity,radius,id};
        distance2[k]=d2;
    }

    void player(glm::vec3 origin, glm::vec3 feet, glm::vec2 velocity, uint32_t id) {
        // Only a passing-side hint, never a town partner or an agent index.
        // Keep it stable when another player enters a car or leaves the server.
        add(origin,feet,velocity,kPlayerRadius,-2-int(id%32767u));
    }
};
struct AvoidParams { float horizon = 2.2f, w_des = 2.0f, w_cur = 0.6f, w_side = 0.6f, w_toi = 2.5f; int blocked_side = 0, preferred_side = 0; };

// The first time (>= 0) at which a point at `rel` moving at `v` comes within R of the origin; 1e9 never. Inside already: 0.
inline float avoid_sweep(glm::vec2 rel, glm::vec2 v, float R) {
    const float c = glm::dot(rel, rel) - R * R;
    if (c <= 0.0f) return 0.0f;
    const float a = glm::dot(v, v), b = glm::dot(rel, v);
    if (a < 1e-8f || b >= 0.0f) return 1e9f;     // (not moving toward it)
    const float disc = b * b - a * c;
    if (disc < 0.0f) return 1e9f;
    return (-b - std::sqrt(disc)) / a;
}

// p: where he is; v_cur: his velocity now; v_des: the one he wants (its length his pace); r: his radius; v_max: his
// fastest. nb: the people round him (their places and velocities). The velocity to walk at.
// Cap the actual stride while hips are still turning toward the chosen
// avoidance direction. Only brake for a closing neighbour in front.
inline float stride_limit(glm::vec2 p, glm::vec2 facing, float speed, float radius,
                          const AvoidNb* nb, int n) {
    float limit = speed;
    for (int i = 0; i < n; ++i) {
        const glm::vec2 delta = nb[i].p - p;
        const float ahead = glm::dot(delta, facing);
        if (ahead <= 0.f) continue;
        const float clearance = radius + nb[i].r;
        const float lateral = delta.x * facing.y - delta.y * facing.x;
        if (std::abs(lateral) >= clearance) continue;
        const float gap = ahead - std::sqrt(clearance*clearance - lateral*lateral);
        const float follow = std::max(0.f, glm::dot(nb[i].v, facing));
        limit = std::min(limit, follow + std::max(0.f, gap) / .32f);
    }
    return limit;
}

inline glm::vec2 avoid_velocity(glm::vec2 p, glm::vec2 v_cur, glm::vec2 v_des, float r, float v_max, const AvoidNb* nb, int n, const AvoidParams& P = {}) {
    if (n <= 0 || v_max < 1e-3f) return v_des;
    const float ld = glm::length(v_des);
    if (ld<1e-3f) return v_des;
    const glm::vec2 fwd = v_des / ld;
    const glm::vec2 right(-fwd.y, fwd.x);              // (npc_people.cpp steer_clear's "my right")
    const float inv_v = 1.0f / v_max;
    // A stationary person cannot take half a step for us. Cache the
    // reciprocal share once, and only choose a passing side on a conflict.
    float share[kAvoidNb], radius[kAvoidNb];
    n = std::min(n, kAvoidNb);
    bool blocked = false;
    int pass = -1;
    for (int i=0; i<n; ++i) {
        const glm::vec2 rel=p-nb[i].p;
        // A player can keep their course. Never assume they take half
        // the sidestep as a reciprocal NPC would.
        share[i]=nb[i].player() ? 0.f : std::clamp(glm::length(nb[i].v)*2.f,0.f,1.f);
        // Crossing traffic from the right gets priority. The yielding
        // walker plans around the other person's actual course.
        const float approach=std::clamp(-glm::dot(nb[i].v,fwd)+.5f,0.f,1.f);
        radius[i]=r+nb[i].r+(nb[i].player() ? kPlayerSpace : .05f+.09f*share[i]*approach);
        if (glm::dot(nb[i].v,right)<-.45f && glm::dot(rel,right)<0.f)
            share[i]*=.5f;
        if (glm::dot(rel,v_des-nb[i].v)<0.f &&
            avoid_sweep(rel,v_des-nb[i].v,radius[i])<P.horizon) {
            blocked=true;
            if (pass<0 && nb[i].player() && glm::dot(nb[i].v,nb[i].v)<.09f) pass=i;
        }
    }
    if (!blocked) return v_des;
    // Inside the player's clearance a walker can stop mid-turn. Once
    // velocity drops to zero, preserve the chosen side against the full
    // right-hand bias. Collision time and a blocked side still take priority.
    const int preferred = P.preferred_side==P.blocked_side ? 0 : P.preferred_side;
    const bool tight = pass>=0 && preferred && glm::distance(p,nb[pass].p)<radius[pass]+.035f;
    const float switch_cost = .22f + (tight ? .5f*P.w_side : 0.f);
    glm::vec2 best = v_des; float best_pen = 1e30f;
    auto score = [&](glm::vec2 vc) {
        if (P.blocked_side && glm::dot(vc,right)*float(P.blocked_side)>.001f) return;
        float pen = P.w_des * glm::length(vc - v_des) * inv_v + P.w_cur * glm::length(vc - v_cur) * inv_v;
        if (pen >= best_pen) return;
        float tmin = P.horizon;
        const float lc = glm::length(vc);
        // Waiting for a stationary player to move can deadlock a walker.
        // Prefer a short sidestep when the usual arcs are already too tight.
        if (pass>=0) pen+=1.35f*std::max(0.f,1.f-lc/(.55f*ld));
        for (int i = 0; i < n; ++i) {
            const glm::vec2 rel = p - nb[i].p;                          // (me, seen from him)
            const glm::vec2 vab = vc - nb[i].v + share[i]*(vc-v_cur);
            const float R = radius[i];
            float t = avoid_sweep(rel, vab, R);
            if (t == 0.0f) {                                            // (touching now: only a way apart is free)
                const float sep = glm::dot(vab, rel);
                t = sep >= 0.0f ? 1e9f : 0.0f;
            }
            tmin = std::min(tmin, t);
        }
        // Ties between clear paths used to depend on floating point noise.
        if (preferred && glm::dot(vc,right)*float(preferred)<-.05f) pen+=switch_cost;
        if (lc > 1e-3f) pen += P.w_side * .25f * (1.f - glm::dot(vc / lc, right));
        pen += P.w_toi * (1.0f / (0.1f + tmin / P.horizon));
        if (pen < best_pen) { best_pen = pen; best = vc; }
    };
    score(v_des);
    score(glm::vec2(0.0f));
    // Keep a normal stride for shallow passes, or ease off for a crossing.
    score(v_des*.78f);
    if (pass>=0) {
        const auto rel=p-nb[pass].p;
        const float distance=std::max(.001f,glm::length(rel));
        const auto away=rel/distance;
        const glm::vec2 tangent(-away.y,away.x);
        // Fit a tangent to each side of the player's personal space.
        // This lets a normal stride clear a gap between the sampled angles.
        const float sine=(radius[pass]+.035f)/distance;
        if (sine<1.f) {
            const auto along=-away*std::sqrt(1.f-sine*sine);
            score((along+tangent*sine)*ld);
            score((along-tangent*sine)*ld);
        } else {
            for (float side : {1.f,-1.f})
                score((away*.08f+tangent*side)*(.6f*ld));
        }
    }
    for (float lateral : {.208f,.342f}) {
        const glm::vec2 along = fwd*std::sqrt(1.f-lateral*lateral);
        score((along+right*lateral)*ld);
        score((along-right*lateral)*ld);
    }
    for (int ring = 1; ring <= 2; ++ring) {
        const float s = v_max * float(ring) * 0.5f;
        for (int k = 0; k < 12; ++k) {
            const float a = float(k) * (6.2831853f / 12.0f) + (ring == 1 ? 0.2618f : 0.0f);
            score((fwd * std::cos(a) + right * std::sin(a)) * s);
        }
    }
    return best;
}

// A RUN IN A FIGHT (2027-01-01: two officers at one car stood in each other): along `u` (unit) for `left` metres more, past the
// people at `men`: bent round whoever is less than a shoulder's width off his line, two who meet each to his own left. (0, 0): he
// stops - somebody has his place. As cheap as it can be: a fight's runs are short and straight (npc_people.cpp a.fight).
inline glm::vec2 run_round(glm::vec2 p, glm::vec2 u, float left, const glm::vec2* men, int n) {
    constexpr float kSee = 2.2f, kRoom = 0.85f, kHis = 0.6f;
    const glm::vec2 side(-u.y, u.x);
    float push = 0.0f;
    for (int i = 0; i < n; ++i) {
        const glm::vec2 r = men[i] - p;
        if (left < 1.1f && glm::length(r - u * left) < kHis) return glm::vec2(0.0f);
        const float f = glm::dot(r, u), s = glm::dot(r, side);
        if (f < -0.2f || f > std::min(kSee, left + 0.3f) || std::abs(s) >= kRoom) continue;
        push += (s > 0.0f ? -1.9f : 1.9f) * (1.0f - std::abs(s) / kRoom) * (1.0f - std::max(f, 0.0f) / (kSee * 1.3f));
    }
    return push == 0.0f ? u : glm::normalize(u + side * std::clamp(push, -1.5f, 1.5f));
}

// HE WALKS AND GETS NOWHERE (2027-01-01): a car pushes him back out of itself as far as he stepped. Told his speed, his legs ran on the
// spot. `on` after 0.15 s in which he came less than a third of each step, off again when he gets on.
struct HeldUp {
    glm::vec2 from{ 0.0f };      // where he was before his last step
    float step = 0.0f, t = 0.0f;
    bool on = false;
    bool tick(glm::vec2 now, float dt) {
        if (step > 1e-4f) t = std::clamp(t + (glm::distance(now, from) < 0.35f * step ? dt : -dt), 0.0f, 0.15f);
        if (t >= 0.149f) on = true;
        else if (t <= 0.0f) on = false;
        return on;
    }
    void stepped(glm::vec2 was, float m) { from = was; step = m; }
};

}  // namespace vibe::npc
