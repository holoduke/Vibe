#pragma once
// MALLARDS on calm fresh water (2026-12-27). Pure rules (tests/test_ducks.cpp); drawn by vk_engine/places/ducks.cpp, the models
// tools/outdoor/make_ducks.py. The land is cut in squares of kCell metres; a square's own number says whether a family lives there and
// what it is: a pair, a few drakes and hens, or a hen with her ducklings. Where it swims is looked for near the eye: a round of water,
// deep enough and slow (find_step, a few places a frame). Within it every bird's way is a sum of the shared clock, so nothing is kept
// but who has been frightened: they swim off from whoever comes near, and fly up from the second distance or a shot; ducklings and
// their mother never fly, they hurry away over the water.
#include "engine/sailing.h"
#include <functional>

namespace vibe::ducks {
using glm::vec2;
using glm::vec3;
constexpr float kCell = 95.0f, kIn = 150.0f, kOut = 190.0f;
constexpr int   kFamilies = 5, kMost = 8, kTries = 26;
constexpr float kNear = 45.0f;                   // m: nearer than this every bird rides its own bit of water, further a family has one level, asked for four times a second
constexpr float kShy = 15.0f, kFlee = 6.5f;      // m from the nearest bird: they swim off, they fly up
struct Water { float y = 0.0f, deep = -1.0f, flow = 0.0f; };      // the surface, m of water under it (< 0: land, or no fresh water), m/s
using WaterAt = std::function<Water(vec2)>;
using GroundAt = std::function<float(vec2)>;

inline float hash(int x, int z, int k) { uint32_t h = uint32_t(x) * 374761393u + uint32_t(z) * 668265263u + uint32_t(k) * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return float(h & 0xffffffu) / 16777216.0f; }
enum Sort : uint8_t { Drake, Hen, Duckling };
struct Family { bool there = false; int count = 0; bool young = false; Sort sort[kMost]{}; float seed = 0; };
inline Family of(int cx, int cz) {
    Family f; const float roll = hash(cx, cz, 0); if (roll > 0.72f) return f;
    f.there = true; f.seed = 100.0f * hash(cx, cz, 1); f.young = roll < 0.24f;
    f.count = f.young ? 5 + int(3.99f * hash(cx, cz, 2)) : roll < 0.48f ? 2 : 3 + int(3.99f * hash(cx, cz, 2));
    f.count = std::min(f.count, kMost);
    for (int i = 0; i < f.count; ++i) f.sort[i] = f.young ? (i ? Duckling : Hen) : i == 0 ? Drake : i == 1 ? Hen : hash(cx, cz, 10 + i) < 0.6f ? Drake : Hen;
    return f;
}
// A round of water to live on: try number `n` of kTries in the square; the radius it found (0: none).
inline float find_step(int cx, int cz, int n, const WaterAt& water, vec2& home) {
    home = (vec2(float(cx), float(cz)) + vec2(hash(cx, cz, 40 + n), hash(cx, cz, 80 + n))) * kCell;
    const Water m = water(home); if (m.deep < 0.45f || m.flow > 0.75f) return 0.0f;
    for (float r : { 9.0f, 6.0f, 4.0f }) {
        bool ok = true;
        for (int i = 0; i < 10 && ok; ++i) { const float a = 0.6283185f * float(i); const Water w = water(home + r * vec2(std::cos(a), std::sin(a))); ok = w.deep > 0.28f && w.flow < 0.95f && std::abs(w.y - m.y) < 0.09f; }
        if (ok) return r;
    }
    return 0.0f;
}
inline float turns(float hz) { return 2.0f * sailing::kPi / 3600.0f * std::max(1.0f, std::round(hz * 3600.0f / (2.0f * sailing::kPi))); }      // (rad/s near hz, a whole number of turns in the clock's hour)
// The first bird's way over its round: 0.25 m/s or so, with a stop now and then.
inline float way(const Family& f, float t) { const float w = turns(0.16f); const float a = t * w + f.seed; return t + 0.92f * std::cos(a) / w; }
inline vec2 lead(const Family& f, float r, float u) {
    const float A = 0.40f * r, w = 0.27f / A;
    return A * vec2(std::sin(u * turns(w) + f.seed), std::sin(u * turns(0.77f * w) + 1.7f * f.seed)) + 0.12f * r * vec2(std::sin(u * turns(2.3f * w) + 2.0f * f.seed), std::cos(u * turns(1.9f * w) + f.seed));
}
// Bird i's place in the round (m from its middle): ducklings in a line behind their mother, the others about the first one.
inline vec2 place(const Family& f, int i, float r, float t) {
    const float s = f.seed + 13.7f * float(i);
    if (i == 0) return lead(f, r, way(f, t));
    if (f.sort[i] == Duckling) {
        // (behind on the same way; where she stops they close up round her)
        const vec2 p = lead(f, r, way(f, t - 1.0f - 1.05f * float(i)));
        return p + 0.16f * vec2(std::sin(t * turns(0.9f) + s), std::cos(t * turns(0.7f) + 2.0f * s)) + 0.20f * vec2(std::cos(2.4f * float(i)), std::sin(2.4f * float(i)));
    }
    const float a = 2.1f * float(i) + f.seed, ring = (0.13f + 0.05f * float(i % 3)) * r;
    return lead(f, r, way(f, t - 2.0f - 1.5f * float(i % 3))) + ring * vec2(std::cos(a), std::sin(a)) + 0.07f * r * vec2(std::sin(t * turns(0.21f) + s), std::cos(t * turns(0.17f) + 1.3f * s));
}
// What it does with itself: head under and tail up for its food, or a look round.
struct Act { float up_end = 0, look = 0, preen = 0; };
inline Act act(const Family& f, int i, float t) {
    Act a; const float len = 7.0f + 3.0f * float(i % 3), q = t / len + 0.37f * float(i) + f.seed; const int k = int(std::floor(q)); const float in = (q - float(k)) * len;
    const float roll = hash(k, i * 31 + int(f.seed * 7.0f), 5);
    const auto hold = [&](float from, float to, float e) { return sailing::smooth(from, from + e, in) * (1.0f - sailing::smooth(to - e, to, in)); };
    if (roll < 0.26f && f.sort[i] != Duckling) a.up_end = hold(1.0f, 4.6f, 0.7f);
    else if (roll > 0.86f) a.preen = hold(0.8f, 5.5f, 0.6f);
    a.look = 0.55f * std::sin(t * turns(0.8f) + float(i)) * sailing::smooth(0.1f, 0.5f, std::sin(t * turns(0.31f) + 2.0f * float(i) + f.seed));
    return a;
}

struct Bird { vec3 at{ 0 }; float yaw = 0, pitch = 0, roll = 0; float head_yaw = 0, head_pitch = 0; bool flying = false; float flap = 0; float size = 1; Sort sort = Drake; bool on = false; float water = 0, wants = 0; };
struct Live {                                    // a family near the eye
    bool on = false; int cx = 0, cz = 0; Family f; vec2 home{}; float r = 0, y = 0;
    vec2 off{ 0 }, off_v{ 0 };                   // how far they have swum from their round
    float alarm = 0, away = -1;                  // heads up 0..1; s since they flew up (-1: on the water)
    float out = 0; vec2 dir{ 1, 0 };             // the way they fly
    Bird b[kMost]; vec3 fly_v[kMost]{};
    float ring = 0, asked = 1e9f, under = 0, before = 0, bank = 1e9f, steer = 0; bool stuck = false; int turn = 0;                // asked: s since the water under a far family was asked for
};
struct World {
    Live live[kFamilies];
    struct Known { int cx = 1 << 30, cz = 0, n = 0; float r = -1; vec2 home{}; float quiet = 0; } known[64]; int next = 0;
    vec3 noise{ 0 }; float loud = 0;
    void scare(vec3 at, float reach) { if (reach > loud) { noise = at; loud = reach; } }
    bool flew = false; vec3 flew_at{ 0 };        // (this step: for the sound)

    Known* know(int cx, int cz) { for (auto& k : known) if (k.cx == cx && k.cz == cz) return &k; return nullptr; }

    // size of a bird by its sort, and one a little more than another
    static float big(const Live& L, int i) { return (L.f.sort[i] == Duckling ? 0.38f : L.f.sort[i] == Hen ? 0.94f : 1.0f) * (0.96f + 0.08f * hash(i, int(L.f.seed * 9.0f), 3)); }

    void step(float dt, float t, vec3 eye, const std::vector<vec3>& feared, const WaterAt& water, const GroundAt& ground, bool instant = false) {
        flew = false;
        for (auto& k : known) k.quiet = std::max(0.0f, k.quiet - dt);
        const vec2 e(eye.x, eye.z); const int ex = int(std::floor(e.x / kCell)), ez = int(std::floor(e.y / kCell)), R = int(std::ceil(kIn / kCell));
        // ---- look for water in the squares round the eye: a few places a frame
        int budget = instant ? 100000 : 3;
        for (int z = -R; z <= R && budget > 0; ++z) for (int x = -R; x <= R && budget > 0; ++x) {
            const int cx = ex + x, cz = ez + z; if (!of(cx, cz).there) continue;
            Known* k = know(cx, cz);
            if (!k) { k = &known[next]; next = (next + 1) % 64; *k = {}; k->cx = cx; k->cz = cz; }
            while (k->r < 0 && budget > 0) { --budget; vec2 h; if (const float r = find_step(cx, cz, k->n, water, h); r > 0) { k->r = r; k->home = h; } else if (++k->n >= kTries) k->r = 0; }
        }
        // ---- who is near comes to life
        for (auto& k : known) {
            if (k.cx == 1 << 30 || k.r <= 0 || k.quiet > 0 || glm::distance(k.home, e) > kIn) continue;
            bool have = false; Live* spare = nullptr; for (auto& L : live) { if (L.on && L.cx == k.cx && L.cz == k.cz) have = true; if (!L.on && !spare) spare = &L; }
            if (have || !spare) continue;
            *spare = {}; spare->on = true; spare->cx = k.cx; spare->cz = k.cz; spare->f = of(k.cx, k.cz); spare->home = k.home; spare->r = k.r; spare->y = water(k.home).y;
        }
        for (auto& L : live) {
            if (!L.on) continue;
            if (glm::distance(L.home + L.off, e) > kOut && L.away < 0) { L.on = false; continue; }
            // ---- fear
            float near_m = 1e9f; vec2 from(0);
            for (const vec3& p : feared) for (int i = 0; i < L.f.count; ++i) { const float d = L.b[i].on && std::abs(p.y - L.b[i].at.y) < 9.0f ? glm::distance(vec2(p.x, p.z), vec2(L.b[i].at.x, L.b[i].at.z)) : 1e9f; if (d < near_m) { near_m = d; from = vec2(p.x, p.z); } }
            const bool shot = loud > 0 && glm::distance(vec2(noise.x, noise.z), L.home + L.off) < loud; if (shot) from = vec2(noise.x, noise.z);
            const bool shy = near_m < kShy || shot;
            L.alarm += ((shy ? 1.0f : 0.0f) - L.alarm) * std::min(1.0f, dt * (shy ? 4.0f : 0.4f));
            vec2 off_dir = L.home + L.off - from; off_dir = glm::length(off_dir) > 0.1f ? glm::normalize(off_dir) : vec2(1, 0);
            if (L.away < 0 && !L.f.young && (shot || near_m < kFlee)) {
                L.away = 0; L.asked = 1e9f; L.dir = off_dir; flew = true; flew_at = { L.home.x + L.off.x, L.y, L.home.y + L.off.y };
                for (int i = 0; i < L.f.count; ++i) L.fly_v[i] = { 0, 0, 0 };
            }
            if (L.away >= 0) { fly(L, dt, t, ground); if (L.away > 26.0f || glm::distance(vec2(L.b[0].at.x, L.b[0].at.z), e) > 330.0f) { if (Known* k = know(L.cx, L.cz)) k->quiet = 150.0f; L.on = false; } continue; }
            // ---- on the water: away from whoever comes, back when it is quiet
            const float hurry = L.f.young && near_m < kFlee * 1.3f ? 1.7f : 0.75f;
            const vec2 want = shy && near_m < 1e8f ? off_dir * hurry : shot ? off_dir * 1.7f : -L.off * std::min(1.0f, 0.22f / std::max(glm::length(L.off), 0.22f));
            L.off_v += (want - L.off_v) * std::min(1.0f, dt * 1.6f);
            // (never against the bank: the whole of their round has to stay water; else along it)
            const auto fits = [&](vec2 o) { for (int i = 0; i < 6; ++i) { const float a = 1.0471976f * float(i); const Water w = water(L.home + o + 0.80f * L.r * vec2(std::cos(a), std::sin(a))); if (w.deep < 0.22f || std::abs(w.y - L.y) > 0.6f) return false; } return true; };
            if (glm::length(L.off_v) > 0.02f) {
                // (the bank is looked at five times a second, as far ahead as they get until the next look and a little more)
                const auto along = [&](float a) { const float c = std::cos(a), s = std::sin(a); return vec2(c * L.off_v.x - s * L.off_v.y, s * L.off_v.x + c * L.off_v.y); };
                if ((L.bank += dt) > 0.2f) { L.bank = 0; L.stuck = true; for (float a : { 0.0f, 0.9f, -0.9f, 1.5f, -1.5f }) if (fits(L.off + along(a) * 0.5f)) { L.steer = a; L.stuck = false; break; } }
                if (!L.stuck) L.off += along(L.steer) * dt; else L.off_v *= std::max(0.0f, 1.0f - 6.0f * dt);
            }
            const bool close = glm::distance(L.home + L.off, e) < kNear;
            if ((L.asked += dt) > 0.25f) { L.asked = 0; const float y = water(L.home + L.off).y; L.y += (y - L.y) * (std::abs(y - L.y) > 0.3f ? 1.0f : 0.5f); }
            for (int i = 0; i < L.f.count; ++i) swim(L, i, dt, t, close && (!L.b[i].on || (i + L.turn) % 3 == 0) ? &water : nullptr, close);
            ++L.turn;      // (each bird asks for its water every third frame)
        }
        loud = 0;
    }
    static void swim(Live& L, int i, float dt, float t, const WaterAt* water, bool close) {
        Bird& b = L.b[i]; const vec2 p = L.home + L.off + place(L.f, i, L.r, t), q = place(L.f, i, L.r, t + 0.4f) - place(L.f, i, L.r, t - 0.4f), v = q / 0.8f + L.off_v;
        const float speed = glm::length(v);
        if (!close) b.water = L.y; else if (water) b.wants = (*water)(p).y; if (close) b.water = !b.on ? b.wants : b.water + (b.wants - b.water) * std::min(1.0f, dt * 18.0f);
        const float y = b.water, yaw = speed > 0.02f ? std::atan2(v.x, -v.y) : b.yaw;
        if (!b.on) b.yaw = yaw;
        b.yaw += std::remainder(yaw - b.yaw, 2.0f * sailing::kPi) * std::min(1.0f, dt * (0.6f + 5.0f * std::min(speed, 0.6f)));
        const Act a = act(L.f, i, t); const float calm = 1.0f - L.alarm, up = a.up_end * calm;
        b.sort = L.f.sort[i]; b.size = big(L, i); b.flying = false; b.flap = 0; b.on = true;
        b.pitch = -1.38f * up + (0.02f * std::sin(t * turns(1.9f) + 3.0f * float(i)) + 0.05f * std::min(speed, 1.5f)) * (1.0f - up) + 0.05f * up * std::sin(t * turns(5.0f) + float(i));
        b.roll = 0.03f * std::sin(t * turns(1.4f) + 2.0f * float(i));
        b.at = { p.x, y + (0.006f * std::sin(t * turns(2.2f) + float(i)) + 0.01f * up) * b.size, p.y };
        const float nod = 0.10f * std::min(speed * 2.5f, 1.0f) * std::sin(t * turns(6.5f + float(i % 3)) + float(i));      // (the head goes with the paddling)
        b.head_yaw = (a.look * (1.0f - a.preen) + 2.35f * a.preen) * calm * (1.0f - up); b.head_pitch = (nod - 0.55f * a.preen * calm) * (1.0f - up) - 0.45f * up + 0.12f * L.alarm;
    }
    static void fly(Live& L, float dt, float t, const GroundAt& ground) {
        L.away += dt; const float turn = 0.10f * (hash(L.cx, L.cz, 7) - 0.5f) * 2.0f * std::max(0.0f, L.away - 3.0f); const vec2 d(std::cos(turn) * L.dir.x - std::sin(turn) * L.dir.y, std::sin(turn) * L.dir.x + std::cos(turn) * L.dir.y);
        // (the land under them and 35 m ahead: one bird asks for all, ten times a second)
        if ((L.asked += dt) > 0.1f) { L.asked = 0; const vec2 p(L.b[0].at.x, L.b[0].at.z); L.under = ground(p); L.before = ground(p + d * 35.0f); }
        for (int i = 0; i < L.f.count; ++i) {
            Bird& b = L.b[i]; const float s = L.away - 0.12f * float(i) - 0.25f * hash(i, L.cx, 8); if (s < 0) continue;      // (one after the other)
            const vec2 side(-d.y, d.x), aim = d + 0.10f * float(i % 2 ? i + 1 : -i) * side * (1.0f - sailing::smooth(1.0f, 4.0f, s));
            const float go = 3.0f + 13.5f * sailing::smooth(0.0f, 2.6f, s); const float over = b.at.y - L.under, ahead_ = L.before;
            const float want = std::max(over < 12.0f ? 3.6f : 0.6f, (ahead_ + 14.0f - b.at.y) * 0.45f), climb = std::min(want, 6.5f) * sailing::smooth(0.0f, 0.5f, s);      // (mallards go up steeply)
            const vec3 v(aim.x * go, climb, aim.y * go); vec3& u = L.fly_v[i]; u += (v - u) * std::min(1.0f, dt * 3.2f); b.at += u * dt; b.at.y = std::max(b.at.y, L.under + 0.3f);
            const float yaw = std::atan2(u.x, -u.z); if (glm::length(vec2(u.x, u.z)) > 0.5f) b.yaw += std::remainder(yaw - b.yaw, 2.0f * sailing::kPi) * std::min(1.0f, dt * 8.0f);
            b.flying = true; b.pitch = 0.85f * (1.0f - sailing::smooth(0.4f, 2.2f, s)) + 0.10f; b.roll = 0.0f; b.head_yaw = 0; b.head_pitch = -0.55f - 0.5f * b.pitch;      // (the neck stretched out ahead)
            b.flap = 0.12f + 0.95f * std::sin(t * 2.0f * sailing::kPi * 8.0f + 1.9f * float(i));
        }
    }
};
}  // namespace vibe::ducks
