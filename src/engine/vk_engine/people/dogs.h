#pragma once
// THE DOGS PEOPLE WALK (2026-12-25; until then a leashed dog was a dozen cylinders in its owner's frame): a labrador on a lead beside
// whoever carries npc::Item::Leash. A body of its own: it keeps beside its owner, walks where it looks, slows, turns and stands by itself, so
// its paws stand still on the ground while they bear (wild_rig.h). While the owner stands it noses about at the end of its lead.
// Plain numbers (tests/test_dogs.cpp); drawn with the wild animals (people/wildlife.cpp), the lead by npc_world.cpp.
//   VIBE_NO_DOGS=1: none.
#include "wild_rig.h"

namespace vibe::dogs {
constexpr int kMax = 4;                                 // dogs shown at once: the nearest
constexpr float kLead = 1.45f, kSeen = 130.0f;          // m of lead between hand and collar; how far off one is drawn
constexpr float kStride = 0.86f, kWalk = 1.15f, kFast = 2.3f;      // m a cycle at a walk; m/s
struct Dog {
    npc::wild::Animal a; uint32_t owner = 0; float stood = 0.0f, wag = 0.0f; bool on = false;
    glm::vec3 grip{ 0.0f }; bool held = false;          // the hand the lead ends in (npc_world.cpp)
};
inline glm::vec3 ahead(float yaw) { return { std::sin(yaw), 0.0f, -std::cos(yaw) }; }      // (a person's yaw)
// One step of it. at, yaw, speed: its owner's. height: the ground.
template <class Height> void step(Dog& d, uint32_t owner, glm::vec3 at, float yaw, float speed, float dt, const Height& height) {
    npc::wild::Animal& a = d.a; const glm::vec3 f = ahead(yaw), r(-f.z, 0.0f, f.x);
    speed = std::abs(speed); d.stood = speed > 0.15f ? 0.0f : d.stood + dt;
    // its place: at the right knee, a little ahead; and once they have stood a while here and there round it
    const float k = float((owner * 37u) % 100u) * 0.01f, t = a.clock;
    glm::vec3 want = at + r * (0.56f + 0.05f * std::sin(t * 0.7f)) + f * (0.18f + 0.12f * std::sin(t * 0.43f + 6.0f * k));
    const float idle = glm::smoothstep(1.5f, 3.0f, d.stood), beat = std::floor(t / 6.5f + k), n = npc::wild::unit(owner, uint32_t(beat) & 0xffffu), q = npc::wild::unit(owner + 7u, uint32_t(beat) & 0xffffu);
    want += idle * (r * (0.35f * n) + f * (0.65f * (q - 0.35f)));
    if (!d.on || d.owner != owner || glm::distance(glm::vec2(a.at.x, a.at.z), glm::vec2(at.x, at.z)) > 4.0f) {
        d = {}; d.on = true; d.owner = owner; a.kind = npc::wild::Dog; a.seed = 7919u * owner + 13u; a.rank = uint8_t(owner % 5u); a.coat = uint8_t((owner / 3u) % 3u); a.cx = int32_t(owner); a.size = 0.95f + 0.08f * k;
        a.clock = 40.0f * k; a.down = 0.0f; a.at = at + r * 0.56f + f * 0.2f; a.yaw = npc::wild::yaw_to(f); want = a.at;
    }
    a.clock += dt;
    // (never through its owner's legs: round them, on the side it is on)
    if (const glm::vec2 c(at.x - a.at.x, at.z - a.at.z), w(want.x - a.at.x, want.z - a.at.z); glm::length(w) > 0.2f) {
        const float L = glm::length(w), along = glm::dot(c, w / L); const glm::vec2 off = w / L * along - c; const float by = glm::length(off);
        if (along > 0.0f && along < L && by < 0.48f) { const glm::vec2 s = by > 0.02f ? off / by : glm::vec2(-w.y, w.x) / L; want = glm::vec3(at.x + 0.74f * s.x, want.y, at.z + 0.74f * s.y); }
    }
    glm::vec3 to = want - a.at; to.y = 0.0f; const float lag = glm::length(to);
    // (it means to be where the owner will be: his own speed and what it lags behind)
    const glm::vec3 v = f * speed + to * 1.6f; float go = glm::length(v); if (speed < 0.15f && lag < (a.speed > 0.05f ? 0.06f : 0.28f)) go = 0.0f;
    const float face = go > 0.05f ? npc::wild::yaw_to(v / std::max(go, 1e-4f)) : a.yaw, off = std::remainder(face - a.yaw, 6.2831853f);
    const float turn = std::clamp(off * 3.5f, -2.4f, 2.4f) * (go > 0.05f ? 1.0f : 0.0f); a.turn += (turn - a.turn) * (1.0f - std::exp(-dt * 9.0f)); a.yaw += a.turn * dt;
    go = std::min(go, kFast) * std::max(0.12f, std::cos(std::min(std::abs(off), 1.5f)));
    a.speed += std::clamp(go - a.speed, -4.0f * dt, 3.0f * dt); if (go == 0.0f && a.speed < 0.02f) a.speed = 0.0f;
    a.at += glm::vec3(-std::sin(a.yaw), 0.0f, -std::cos(a.yaw)) * (a.speed * dt); a.step = std::fmod(a.step + a.speed * dt / (kStride * a.size), 1.0f);
    const float e = 0.24f; const glm::vec3 g(-std::sin(a.yaw), 0.0f, -std::cos(a.yaw));
    const float h0 = height(a.at.x, a.at.z), hf = height(a.at.x + g.x * e, a.at.z + g.z * e), hb = height(a.at.x - g.x * e, a.at.z - g.z * e), s = std::clamp((hf - hb) / (2.0f * e), -0.6f, 0.6f);
    a.at.y = glm::mix(a.at.y, 0.5f * h0 + 0.25f * (hf + hb), std::abs(a.at.y - h0) > 0.5f ? 1.0f : 1.0f - std::exp(-dt * 18.0f));
    a.slope = glm::mix(a.slope, glm::vec2(g.x, g.z) * s, 1.0f - std::exp(-dt * 8.0f));
    // the nose goes to the ground in spells, standing more than walking
    const float sniff = go < 0.1f ? (d.stood > 2.0f && n > 0.45f ? 1.0f : 0.0f) : (std::sin(t * 0.31f + 9.0f * k) > 0.8f ? 0.75f : 0.0f);
    a.down += (sniff - a.down) * (1.0f - std::exp(-dt * 2.2f)); a.up = 1.0f - a.down; d.wag += ((go < 0.1f ? 0.35f + 0.65f * q : 0.6f) - d.wag) * (1.0f - std::exp(-dt * 1.5f)); a.afraid = d.wag;
}
// Where the lead is made fast: the ring on the collar, behind the neck.
inline glm::vec3 collar(const Dog& d) { return wild_rig::point(wild_rig::root_of(d.a) * wild_rig::pose(d.a)[2], glm::vec3(0.0f, 0.652f, -0.262f)); }
} // namespace vibe::dogs
