// npc_hop.cpp - SOMEBODY ON FOOT OVER A ROAD'S RAIL, A LOW WALL OR A FENCE (2027-01-01; the owner: "should we also have jump over low
// obstacle animations. Like barrier of road or other low objects?"). As the player does it (game/vault.h "OVER IT WITHOUT A RUN-UP"): both
// hands on top and over in one hop. Who: police and soldiers after somebody or on their way in a fight, an officer on his way to a place and
// back to his car, whoever runs away. Before, a rail stopped an officer for good, and who ran away went through it.
//   hop_over   asked by whoever is about to take a step that way (8 times a second at the most): one before him, where he goes beyond it, room
//              and nobody on the other side? Then he is on his way over it.
//   hop_step   the way of the take over the ground, until he is down beyond it and goes on. Place and height are the take's (View::mood kOwnFloor);
//              what is drawn: npc_world.cpp, Act::Hop.
// What stands before him is the engine's to say (World::set_barrier; people/security_world.cpp low_barrier). Tests: tests/test_npc.cpp [hop].
#include "npc/npc_impl.h"

namespace vibe::npc {

namespace {
constexpr float kAsk = 0.12f;          // s between two looks at what is before him
constexpr float kQueue = 2.5f;         // s he waits at the most for who is on it just there, or stands where he would come down
}

void World::set_barrier(std::function<bool(glm::vec3, glm::vec2, float, game::VaultPlan&)> f) { d_->barrier = std::move(f); }

bool World::Impl::hop_over(Agent& a, glm::vec2 way, float v, float goal) {
    if (!barrier || a.hop.active || v < 0.5f || goal < 1.3f || a.injury_limit > 0.0f) return false;
    const auto stands = [&] { a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f; return true; };
    if (clock < a.hop_ask) return a.hop_wait > 0.0f && stands();
    a.hop_ask = clock + kAsk;
    const float waited = a.hop_wait;
    a.hop_wait = 0.0f;
    game::VaultPlan p;
    if (std::abs(wrap_pi(yaw_of(way) - a.yaw)) > 1.2f || !barrier(a.pos, way, v, p) || goal * glm::dot(way, p.dir) < p.far_d + 0.8f) return false;
    const glm::vec2 here(a.pos.x, a.pos.z), over = here + p.dir * (0.5f * (p.near_d + p.far_d)), down = here + p.dir * p.way(p.down());
    const uint32_t me = uint32_t(&a - agents.data());
    if (space) {
        foot_near.clear();
        space->around(down, 6.0f, foot_near);
        const VBox land = vs_box(vs_key(VSys::People, me), glm::vec3(down.x, a.pos.y + p.land, down.y), yaw_of(p.dir), 0.35f, 0.35f);
        for (const auto* b : foot_near) if (!(b->flags & kVsPerson) && !vs_stop_line(b->key) && std::abs(b->y - a.pos.y) < kVsHeight && vs_overlap(*b, land, 0.1f)) return false;      // (a car stands there)
    }
    for (const Agent& o : agents) {
        if (&o == &a || o.kind != Kind::Person || o.hidden || o.gone > 0.0f || std::abs(o.pos.y - a.pos.y) > 2.0f) continue;
        const glm::vec2 q(o.pos.x, o.pos.z);
        if (!(glm::distance(q, down) < 0.7f && o.walk_v < 0.5f) && !(o.hop.active && glm::distance(q, over) < 0.9f)) continue;
        if (waited > kQueue) break;
        a.hop_wait = waited + kAsk;
        return stands();
    }
    p.from = a.pos; p.t = 0.0f; p.active = true;
    a.hop = p;
    a.hop_style = a.style; a.hop_item = a.item;
    if (is_police(a.look)) a.item = 0;      // (his pistol in its holster: he needs both hands)
    return hop_step(a, 0.0f);
}

bool World::Impl::hop_step(Agent& a, float dt) {
    game::VaultPlan& h = a.hop;
    const auto done = [&] { h.active = false; a.act = 0; a.act_t = 0.0f; a.style = a.hop_style; a.item = a.hop_item; };
    if (!h.active) { if (a.act == uint8_t(Act::Hop)) { a.act = 0; a.act_t = 0.0f; a.style = 0; } return false; }      // (begun in another process: he stands beyond it or before it)
    if (a.fallen || a.gone > 0.0f || a.hidden) { done(); return false; }
    const game::ClimbTake& c = game::climb_take(h.climb);
    const float was = h.way(h.t), end = h.down() + 0.12f;
    h.t = std::min(h.t + dt, end);
    const float s = h.way(h.t), u = h.t - h.lead;
    a.pos = h.from + glm::vec3(h.dir.x * s, h.floor(h.t) + h.raise(h.t), h.dir.y * s);
    if (ground_h) {      // (down on the ground as it is where he comes down)
        const float g = ground_h(a.pos.x, a.pos.z), on = u < 0.0f ? 1.0f : glm::smoothstep(std::min(c.down1, c.down2) - 0.1f, std::max(c.down1, c.down2), u);
        if (std::abs(g - a.pos.y) < 0.5f) a.pos.y += (g - a.pos.y) * on;
    }
    a.yaw = wrap_pi(a.yaw + std::clamp(wrap_pi(yaw_of(h.dir) - a.yaw), -6.0f * dt, 6.0f * dt));
    a.yaw_rate = 0.0f;
    if (dt > 0.0f) a.speed = a.walk_v = (s - was) / dt;
    if (u < 0.0f) { a.act = 0; a.pose = a.speed > 2.2f ? Pose::Run : Pose::Walk; }      // (the last step up to it)
    else {
        a.pose = Pose::Stand; a.act = uint8_t(Act::Hop); a.act_t = u; a.style = uint8_t(h.climb); a.own_floor = true;
        const glm::vec2 m = h.dir * (0.5f * (h.near_d + h.far_d));
        a.aim = h.from + glm::vec3(m.x, h.top, m.y);
    }
    if (h.t >= end) { done(); a.speed = a.walk_v = c.out; a.pose = c.out > 2.0f ? Pose::Run : Pose::Walk; }
    return true;
}

}  // namespace vibe::npc
