// WILD ANIMALS OF THE OPEN LAND (2026-12-23, the owner: "more super realistic wildlife; procedural, part of the ai system,
// nothing tracked, works in a massive world with little memory and cpu"): red deer, hares and crows.
//
// WHERE THEY ARE IS A SUM, NOT A LIST. The land is cut in squares of kCell metres; a square's own number says whether a
// group lives there, what it is, how many, how big each, and - with the hour - where in the square it stands
// (group_of). Nothing is kept of a square nobody is near: come back, and the same herd grazes there, a little further on.
// Within kIn metres of the eye a group is made real, one square a frame; past kOut it is forgotten. At most
// kAnimals live at once, in one fixed block of memory, on any size of world.
// WHAT THEY DO: graze with now and then a head up, walk on together, stop and stare at whoever comes near
// (kReact's first distance), and run from the second: the herd together, away from it, round water, roads and walls;
// a hare in zigzags; crows go up as a flock, circle and come down elsewhere. A shot or a blast sends everything off (scare).
// Plain numbers, nothing of the engine: the ground, the land's kind and the view come in as functions (tests/test_wildlife.cpp,
// [wild]). Posed by people/wild_rig.h, drawn by people/wildlife.cpp.
// THE SAME FOR EVERY PLAYER (2026-12-23), with nothing sent: a calm animal follows its PLAN (plan_of: where it grazes and when it
// looks up are sums of its square, its number and the session's clock `now`), so two machines have it in the same place from the moment
// it is there. What frightens it - the players, people, cars, shots - is the same on both; once calm again it walks back to its plan.
#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <span>

namespace vibe::npc::wild {
enum Kind : uint8_t { Deer, Hare, Crow, kKinds, Dog = kKinds };      // (Dog: no wild animal - those on a lead have the same body, people/dogs.h)
enum Mode : uint8_t { Graze, Walk, Alert, Flee, Settle };
constexpr int kAnimals = 24;
constexpr float kCell = 150.0f, kIn = 190.0f, kOut = 250.0f;
struct React { float look, run, walk, flee, stride, run_stride; };      // m, m, m/s, m/s, m a cycle, m a cycle
constexpr React kReact[kKinds] = { { 52.0f, 27.0f, 0.95f, 11.5f, 1.30f, 4.3f }, { 24.0f, 11.0f, 0.55f, 12.5f, 0.42f, 2.3f }, { 17.0f, 9.0f, 0.32f, 10.5f, 0.17f, 1.0f } };

struct Animal {
    glm::vec3 at{}, vel{}, goal{};
    glm::vec2 slope{};
    float yaw = 0, turn = 0, speed = 0, step = 0, run = 0;     // (run 0..1: how much of its gait is the gallop)
    float down = 1, up = 0, clock = 0, wait = 0, size = 1, afraid = 0, check = 0, steer = 0;      // down: the head at the grass; up: alert
    float air = 0, flap = 0, bank = 0, climb = 0, spread = 0;  // the crow's: 0 on the ground .. 1 flying
    uint32_t seed = 1, group = 1; int32_t cx = 0, cz = 0;
    glm::vec2 home{}; uint32_t place = 0xffffffffu;            // its group's place and number (plan_of), the last stay it could not get to
    Kind kind = Deer; Mode mode = Graze; uint8_t coat = 0, rank = 0; bool stag = false, active = false;
    float random() { seed = 1664525u * seed + 1013904223u; return float(seed >> 8) / 16777216.0f; }
};
struct Group { int count = 0; Kind kind = Deer; glm::vec2 at{}; uint32_t seed = 0; };
struct Land { float y = 0; float wood = 0; bool ok = false; };               // the ground's height, how wooded, whether an animal can stand there
struct Threat { glm::vec3 at{}; float reach = 1.0f; };                       // (reach x the distances of kReact: a car's 1.5)
using LandAt = std::function<Land(float, float)>;
using HeightAt = std::function<float(float, float)>;
using Clear = std::function<bool(glm::vec3, glm::vec3)>;

inline uint32_t mix_bits(uint32_t a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; return a ^ (a >> 16); }
inline uint32_t cell_seed(int32_t x, int32_t z) { return mix_bits(uint32_t(x) * 73856093u ^ mix_bits(uint32_t(z) * 19349663u + 77u)) | 1u; }
inline float unit(uint32_t s, uint32_t k) { return float(mix_bits(s + k * 0x9e3779b9u) >> 8) / 16777216.0f; }
inline bool dark(float hour) { return hour < 6.6f || hour > 20.2f; }
inline glm::vec3 ahead(float yaw) { return { -std::sin(yaw), 0.0f, -std::cos(yaw) }; }
inline float yaw_to(glm::vec3 d) { return std::atan2(-d.x, -d.z); }
inline float turn_by(float a, float b) { return std::remainder(b - a, 6.2831853f); }

// The group of a square at an hour of the day (count 0: none). It wanders over its square in the course of the day.
inline Group group_of(int32_t cx, int32_t cz, float hour) {
    Group g; g.seed = cell_seed(cx, cz);
    const float roll = unit(g.seed, 1);
    if (roll < 0.17f) { g.kind = Deer; g.count = 3 + int(unit(g.seed, 2) * 4.0f); }
    else if (roll < 0.40f) { g.kind = Hare; g.count = 1 + int(unit(g.seed, 2) * 2.4f); }
    else if (roll < 0.62f) { g.kind = Crow; g.count = 4 + int(unit(g.seed, 2) * 5.0f); }
    if (g.kind == Crow && dark(hour)) g.count = 0;
    const float a = 6.2831853f * (unit(g.seed, 3) + hour / 24.0f * (unit(g.seed, 4) < 0.5f ? 2.0f : -3.0f)), r = kCell * (0.12f + 0.20f * unit(g.seed, 5));
    g.at = (glm::vec2(cx, cz) + 0.5f) * kCell + r * glm::vec2(std::cos(a), std::sin(a));
    return g;
}

// What animal k of a group does at `now` (s, the session's clock): in turns of some 14 to 26 s a place of its own near the group's, and in
// two of five a look round for a moment. `place`: which stay it is, `look`: the seconds left of the look round (0: grazing).
struct Plan { glm::vec2 at{}; uint32_t place = 0; float look = 0; };
inline Plan plan_of(const Group& g, int k, double now) {
    const uint32_t s = mix_bits(g.seed + uint32_t(k) * 977u); const double len = 14.0 + 12.0 * unit(s, 21), t = now / len + 64.0 * unit(s, 22);
    Plan p; p.place = uint32_t(int64_t(std::floor(t))); const float in = float((t - std::floor(t)) * len); const uint32_t h = mix_bits(s ^ p.place * 0x9e3779b9u);
    const float R = g.kind == Deer ? 4.0f + 2.6f * float(k) : g.kind == Hare ? 6.0f * float(k) : 1.0f + 1.3f * float(k), r = (g.kind == Deer ? 6.0f : g.kind == Hare ? 4.0f : 1.6f) * (0.4f + unit(h, 1));
    const float a = 6.2831853f * unit(s, 23), b = 6.2831853f * unit(h, 2);
    p.at = g.at + R * glm::vec2(std::cos(a), std::sin(a)) + r * glm::vec2(std::cos(b), std::sin(b));
    const float from = float(len) * (0.60f + 0.15f * unit(h, 3)), hold = 1.2f + 2.2f * unit(h, 4);
    if (unit(h, 5) < 0.42f && in >= from && in < from + hold) p.look = from + hold - in;
    return p;
}

struct World {
    std::array<Animal, kAnimals> a{};
    double now = 0;                                          // the session's clock (s): people/wildlife.cpp sets it every frame; left alone it runs by itself
    int look = 0; bool fresh = true; glm::vec3 was{ 1e9f };
    glm::vec3 noise{}; float loud = 0.0f;                    // a shot, a blast: heard within `loud` metres at the next step
    struct Quiet { int32_t x = 1 << 30, z = 0; float left = 0; } quiet[8]; int q = 0;      // squares just run from: nobody comes back for two minutes

    int alive() const { int n = 0; for (const Animal& b : a) n += b.active; return n; }
    void scare(glm::vec3 at, float reach) { if (reach > loud) { noise = at; loud = reach; } }

    bool settle(int32_t cx, int32_t cz, glm::vec3 eye, float hour, float nearest, const LandAt& land) {
        for (const Animal& b : a) if (b.active && b.cx == cx && b.cz == cz) return false;
        for (const Quiet& s : quiet) if (s.left > 0 && s.x == cx && s.z == cz) return false;
        const Group g = group_of(cx, cz, hour);
        if (!g.count) return false;
        const float d = glm::distance(g.at, glm::vec2(eye.x, eye.z));
        if (d < nearest || d > kIn) return false;
        const Land l = land(g.at.x, g.at.y);
        // (deer keep near the woods, hares and crows to the open)
        if (!l.ok || std::abs(l.y - eye.y) > 90.0f || (g.kind == Deer ? l.wood > 0.85f : l.wood > 0.45f)) return false;
        int made = 0;
        for (int k = 0; k < g.count; ++k) {
            Animal* s = nullptr;
            for (Animal& b : a) if (!b.active) { s = &b; break; }
            if (!s) break;
            Animal b; b.seed = mix_bits(g.seed + uint32_t(k) * 977u) | 1u; b.kind = g.kind; b.cx = cx; b.cz = cz; b.rank = uint8_t(k);
            const glm::vec2 p = plan_of(g, k, now).at; b.home = g.at; b.group = g.seed;
            const Land m = land(p.x, p.y);
            if (!m.ok) continue;
            b.at = b.goal = { p.x, m.y, p.y }; b.yaw = b.random() * 6.2831853f; b.clock = b.random() * 60.0f; b.wait = 1.0f + 7.0f * b.random();
            b.stag = g.kind == Deer && k == 0 && unit(g.seed, 6) < 0.6f;
            b.size = g.kind == Deer ? (b.stag ? 1.06f : k > 2 && b.random() < 0.4f ? 0.70f : 0.90f + 0.07f * b.random()) : 0.92f + 0.16f * b.random();
            b.coat = uint8_t(b.stag ? 2 : g.kind == Crow ? (unit(g.seed, 7) < 0.35f ? 1 : 0) : b.random() < 0.4f ? 1 : 0); b.active = true;
            *s = b; ++made;
        }
        return made > 0;
    }

    void tick(float dt, glm::vec3 eye, float hour, std::span<const Threat> threats, const LandAt& land, const Clear& clear, const HeightAt& height) {
        dt = std::clamp(dt, 0.0f, 0.1f); now += dt;
        if (glm::distance(eye, was) > 120.0f) fresh = true;       // (a start, a jump across the map: the land is peopled at once)
        was = eye;
        for (Quiet& s : quiet) s.left -= dt;
        const int32_t ex = int32_t(std::floor(eye.x / kCell)), ez = int32_t(std::floor(eye.z / kCell));
        if (fresh) {
            for (Animal& b : a) if (b.active && glm::distance(b.at, eye) > kOut) b.active = false;
            for (int k = 0; k < 25; ++k) settle(ex + (k + 12) % 25 % 5 - 2, ez + (k + 12) % 25 / 5 - 2, eye, hour, 34.0f, land);
            fresh = false;
        } else {      // (one square a frame, never in sight close by)
            look = (look + 1) % 25; settle(ex + look % 5 - 2, ez + look / 5 - 2, eye, hour, 120.0f, land);
        }
        for (Animal& b : a) if (b.active) step(b, dt, eye, hour, threats, land, clear, height);
        loud = 0.0f;
    }

    void run_from(Animal& b, glm::vec3 from) {
        if (b.mode != Flee) {
            quiet[size_t(q)] = { b.cx, b.cz, 120.0f }; q = (q + 1) % 8;
            // (one goes, all go - each a moment later)
            for (Animal& c : a) if (c.active && &c != &b && c.cx == b.cx && c.cz == b.cz && c.mode != Flee && c.afraid <= 0) { c.afraid = 0.12f + 0.5f * c.random(); c.goal = from; }
        }
        b.mode = Flee; b.wait = (b.kind == Crow ? 7.0f : 5.0f) + 4.0f * b.random(); b.goal = from; b.check = 0; b.afraid = 0;
    }

    void step(Animal& b, float dt, glm::vec3 eye, float hour, std::span<const Threat> threats, const LandAt& land, const Clear& clear, const HeightAt& height) {
        const React& R = kReact[b.kind];
        const float away_m = glm::distance(b.at, eye);
        if (away_m > kOut) { b.active = false; return; }
        b.clock += dt; b.wait -= dt;
        // ---- who is near
        float near_k = 1e9f; glm::vec3 who{};
        for (const Threat& t : threats) { const float d = glm::distance(b.at, t.at) / t.reach; if (d < near_k) { near_k = d; who = t.at; } }
        const float nerve = 0.85f + 0.3f * unit(b.seed ^ 5u, b.rank);
        if (loud > 0 && glm::distance(b.at, noise) < loud) run_from(b, noise);
        else if (b.afraid > 0 && (b.afraid -= dt) <= 0) run_from(b, b.goal);
        else if (b.mode != Flee && b.mode != Settle && near_k < R.run * nerve) run_from(b, who);
        else if (b.mode == Graze || b.mode == Walk) {
            if (near_k < R.look * nerve) { b.mode = Alert; b.wait = 2.5f + 3.0f * b.random(); }
        }
        if (b.kind == Crow && (b.mode == Flee || b.mode == Settle || b.air > 0)) { fly(b, dt, threats, land, height); return; }
        float want = 0.0f, face = b.yaw;
        switch (b.mode) {
        case Graze:
            // (by its plan: a head up every so often - never the whole herd at once -, then on a few metres, with the others)
            if (b.wait <= 0) {
                Group g; g.kind = b.kind; g.at = b.home; g.seed = b.group; const Plan p = plan_of(g, b.rank, now);
                if (p.look > 0) { b.mode = Alert; b.wait = p.look; break; }
                b.wait = 0.25f;
                if (p.place == b.place || glm::distance(p.at, glm::vec2(b.at.x, b.at.z)) < 0.6f * R.stride + 0.1f) break;
                b.goal = { p.at.x, b.at.y, p.at.y };
                if (land(p.at.x, p.at.y).ok) { b.mode = Walk; b.wait = 9.0f; } else b.place = p.place;
            }
            break;
        case Walk: {
            glm::vec3 d = b.goal - b.at; d.y = 0;
            const float l = glm::length(d);
            if (l < 0.25f * R.stride + 0.05f || b.wait <= 0) { b.mode = Graze; b.wait = l < R.stride ? 0.25f : 1.5f; break; }      // (a long way back after a fright: with stops)
            face = yaw_to(d); want = R.walk * std::min(1.0f, 0.35f + l / R.stride) * std::max(0.15f, 1.0f - std::abs(turn_by(b.yaw, face)));
            // (a hare goes in hops, with a stop between)
            if (b.kind == Hare && std::sin(b.clock * 2.6f) < -0.15f) want = 0.0f;
            break; }
        case Alert:
            if (near_k < R.look * nerve * 1.15f) { b.wait = std::max(b.wait, 0.8f); if (std::abs(turn_by(b.yaw, yaw_to(who - b.at))) > 1.25f) face = yaw_to(who - b.at); }
            else if (b.wait <= 0) { b.mode = Graze; b.wait = 0.5f; }
            break;
        case Flee: {
            glm::vec3 away = b.at - b.goal; away.y = 0; away = glm::length(away) > 0.1f ? glm::normalize(away) : ahead(b.yaw);
            if ((b.check -= dt) <= 0) {      // (five ways to go, looked at four times a second: the open one nearest to straight away)
                b.check = 0.22f + 0.06f * b.random();
                float best = -1e9f; const float base = yaw_to(away);
                for (int k = 0; k < 7; ++k) {
                    const float w = base + (k == 0 ? 0.0f : (k & 1 ? 1.0f : -1.0f) * 0.42f * float((k + 1) / 2)), L = b.kind == Deer ? 9.0f : 5.0f;
                    const glm::vec3 p = b.at + ahead(w) * L; const Land m = land(p.x, p.z);
                    float s = -0.5f * std::abs(turn_by(base, w)) - 0.35f * std::abs(turn_by(b.yaw, w)) + 0.2f * (b.kind == Deer ? m.wood : 0.0f) - 1.2f * std::abs(m.y - b.at.y) / L;
                    if (!m.ok) s -= 5.0f;
                    if (clear && away_m < 120.0f && !clear(b.at + glm::vec3(0, 0.5f, 0), glm::vec3(p.x, m.y + 0.5f, p.z))) s -= 3.0f;
                    if (s > best) { best = s; b.steer = w; }
                }
                if (b.kind == Hare) b.steer += 0.75f * std::sin(b.clock * 3.1f);
            }
            face = b.steer; want = R.flee * (0.85f + 0.2f * unit(b.seed, b.rank));
            if (b.wait <= 0 && near_k > R.look * 1.3f) { b.mode = Alert; b.wait = 2.0f + 3.0f * b.random(); }
            else if (b.wait <= 0) { b.wait = 2.0f; b.goal = who; }
            break; }
        case Settle: b.mode = Graze; break;
        }
        const bool running = b.mode == Flee;
        // ---- it moves: the speed comes and goes at an animal's pace, the turn needs way
        b.speed += std::clamp(want - b.speed, -(running ? 14.0f : 3.0f) * dt, (running ? 16.0f : 1.8f) * dt);
        const float rate = running ? 3.6f : b.mode == Alert ? 1.6f : 1.4f, off = turn_by(b.yaw, face);
        const float w = std::clamp(off * 4.0f, -rate, rate) * (b.speed > 0.05f || std::abs(off) > 0.15f ? 1.0f : 0.0f);
        b.turn += (w - b.turn) * (1.0f - std::exp(-dt * 9.0f)); b.yaw += b.turn * dt;
        b.vel = ahead(b.yaw) * b.speed; b.at += b.vel * dt;
        b.run += ((b.speed > 2.6f ? 1.0f : 0.0f) - b.run) * (1.0f - std::exp(-dt * 7.0f));
        const float turn_step = b.speed < 0.2f ? std::abs(b.turn) * 0.22f : 0.0f;      // (turning on the spot it steps round)
        b.step += dt * (b.speed + turn_step) / glm::mix(R.stride, R.run_stride, b.run) / b.size;
        ground(b, height, away_m < 70.0f, dt);
        const float down = b.mode == Graze ? 1.0f : b.mode == Walk && b.kind != Hare ? 0.45f : 0.0f;
        b.down += (down - b.down) * (1.0f - std::exp(-dt * (b.mode == Alert ? 7.0f : 2.4f)));
        b.up += ((b.mode == Alert || running ? 1.0f : 0.0f) - b.up) * (1.0f - std::exp(-dt * 6.0f));
        (void)hour;
    }
    static void ground(Animal& b, const HeightAt& h, bool lean, float dt) {
        b.at.y = h(b.at.x, b.at.z);
        if (!lean) return;                                   // (its lean on the slope: seen close by only)
        const float e = b.kind == Deer ? 0.55f : 0.18f;
        const glm::vec2 s = glm::clamp(glm::vec2(h(b.at.x + e, b.at.z) - h(b.at.x - e, b.at.z), h(b.at.x, b.at.z + e) - h(b.at.x, b.at.z - e)) / (2.0f * e), glm::vec2(-0.8f), glm::vec2(0.8f));
        b.slope += (s - b.slope) * (1.0f - std::exp(-dt * 10.0f));
    }

    // THE CROWS IN THE AIR: up off the ground with hard strokes, round with the flock, gliding between strokes, down where nobody is.
    void fly(Animal& b, float dt, std::span<const Threat> threats, const LandAt& land, const HeightAt& height) {
        const uint32_t cs = cell_seed(b.cx, b.cz);
        if (b.air <= 0) { b.vel = ahead(b.yaw) * 1.5f + glm::vec3(0, 2.6f, 0); b.speed = 0; }
        b.air = std::min(1.0f, b.air + dt * 5.0f);
        glm::vec3 mid{}, dir{}; int n = 0;
        for (const Animal& c : a) if (c.active && c.cx == b.cx && c.cz == b.cz && c.air > 0) { mid += c.at; dir += c.vel; ++n; }
        if (n) { mid /= float(n); dir /= float(n); }
        const float g = height(b.at.x, b.at.z), high = b.at.y - g;
        if (b.mode == Flee && b.wait <= 0) {
            // where the flock comes down: the same place for all of them, off everybody's way
            const float t = 6.2831853f * unit(cs, 11u + uint32_t(int64_t(now / 12.0))); const glm::vec3 p = mid + 40.0f * glm::vec3(std::cos(t), 0, std::sin(t)) + 5.0f * glm::vec3(unit(b.seed, 1) - 0.5f, 0, unit(b.seed, 2) - 0.5f);
            bool safe = land(p.x, p.z).ok;
            for (const Threat& c : threats) safe = safe && glm::distance(c.at, p) > 2.2f * kReact[Crow].look * c.reach;
            if (safe) { b.goal = p; b.mode = Settle; } else b.wait = 1.0f + b.random();
        }
        glm::vec3 want;
        if (b.mode == Settle) {
            glm::vec3 d = b.goal - b.at; d.y = 0; const float l = glm::length(d);
            const float gy = height(b.goal.x, b.goal.z);
            want = l > 0.3f ? d / l * std::clamp(l * 0.55f, 1.2f, 9.5f) : glm::vec3(0);
            want.y = std::clamp((gy + std::min(14.0f, l * 0.30f) - b.at.y) * 1.2f, -3.4f, 2.0f);
            if (high < 0.12f && l < 2.5f) { b.mode = Graze; b.air = 0; b.at.y = g; b.speed = 0; b.wait = 2.0f + 5.0f * b.random(); b.vel = {}; b.cx = int32_t(std::floor(b.at.x / kCell)); b.cz = int32_t(std::floor(b.at.z / kCell)); b.home = { b.goal.x, b.goal.z }; b.down = 0; return; }
        } else {
            const float turn = (unit(cs, 9) < 0.5f ? 1.0f : -1.0f); glm::vec3 c = b.at - b.goal; c.y = 0;
            const float r = std::max(1.0f, glm::length(c)); c /= r;
            want = (c * std::clamp((26.0f - r) * 0.12f, -1.0f, 1.0f) + glm::vec3(-c.z, 0, c.x) * turn * 0.8f) * 10.0f;
            want += (mid - b.at) * 0.22f + (dir - b.vel) * 0.25f + 2.2f * glm::vec3(std::sin(b.clock * 1.3f + float(b.rank)), 0.4f * std::sin(b.clock * 0.9f + 2.0f * float(b.rank)), std::cos(b.clock * 1.1f + 1.7f * float(b.rank)));
            want.y += std::clamp((15.0f + 1.4f * float(b.rank % 5) - high) * 0.6f, -2.0f, 4.2f);
        }
        for (const Animal& c : a) if (c.active && &c != &b && c.kind == Crow && c.air > 0) { const glm::vec3 d = b.at - c.at; const float l = glm::length(d); if (l < 1.6f && l > 1e-3f) want += d / l * (1.6f - l) * 5.0f; }
        const glm::vec3 acc = glm::clamp((want - b.vel) * 1.9f, glm::vec3(-9.0f), glm::vec3(9.0f));
        b.vel += acc * dt; b.at += b.vel * dt; b.at.y = std::max(b.at.y, g + 0.02f);
        const float flat = glm::length(glm::vec2(b.vel.x, b.vel.z)); b.speed = flat;
        const float was_yaw = b.yaw; if (flat > 0.3f) b.yaw += std::clamp(turn_by(b.yaw, yaw_to(b.vel)), -5.0f * dt, 5.0f * dt);
        b.turn = turn_by(was_yaw, b.yaw) / std::max(dt, 1e-4f);
        b.bank += (std::clamp(b.turn * 0.45f, -0.8f, 0.8f) - b.bank) * (1.0f - std::exp(-dt * 5.0f));
        b.climb += (std::atan2(b.vel.y, std::max(flat, 1.5f)) - b.climb) * (1.0f - std::exp(-dt * 6.0f));
        // (strokes: hard on the way up and just before the feet touch, else a few and a glide)
        const float hard = std::clamp(std::max(b.vel.y * 0.5f, b.mode == Settle && high < 2.5f ? 1.0f : 0.0f), 0.0f, 1.0f);
        const float beat = std::max(hard, glm::smoothstep(-0.35f, 0.15f, std::sin(b.clock * 1.15f + 2.4f * float(b.rank))));
        b.spread += (beat - b.spread) * (1.0f - std::exp(-dt * 6.0f)); b.flap = std::fmod(b.flap + dt * (3.6f + 1.8f * hard) * std::max(b.spread, 0.12f), 1.0f);
        b.slope = {}; b.down = 0; b.up = 1; b.run = 0;
    }
};
}  // namespace vibe::npc::wild
