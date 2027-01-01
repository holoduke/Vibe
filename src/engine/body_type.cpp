// Bodies of many shapes (body_type.h).
#include "engine/body_type.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::bodytype {
namespace {

float sat(float x) { return std::clamp(x, 0.0f, 1.0f); }
float ss(float a, float b, float x) { const float t = sat((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
// A swelling round c, `below` and `above` wide (metres to 1/e).
float bell(float y, float c, float below, float above) { const float d = (y - c) / (y < c ? below : above); return std::exp(-d * d); }

// The nearest place on a limb of two bones: 0 at its root, 1 at the middle joint, 2 at its end; and the way out from it, square to the bone.
struct OnLimb { float t, away; glm::vec3 out; };
OnLimb on_limb(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 p) {
    OnLimb r{ 0.0f, 1e9f, glm::vec3(0.0f) };
    for (int k = 0; k < 2; ++k) {
        const glm::vec3 from = k ? b : a, way = (k ? c : b) - from;
        const float t = sat(glm::dot(p - from, way) / glm::dot(way, way));
        const glm::vec3 d = p - (from + way * t);
        const float away = glm::length(d);
        if (away >= r.away) continue;
        r.t = float(k) + t; r.away = away;
        const glm::vec3 u = glm::normalize(way), flat = d - u * glm::dot(d, u);
        r.out = flat / std::max(glm::length(flat), 0.012f);
    }
    return r;
}

}  // namespace

Type of(uint32_t person, bool woman, float girth, float grey, Trade trade) {
    auto share = [&](uint32_t salt) {
        uint32_t h = person ^ salt;
        h ^= h >> 16; h *= 0x7feb352du;
        h ^= h >> 15; h *= 0x846ca68bu;
        return float((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
    };
    auto between = [&](float a, float b, uint32_t salt) { return a + (b - a) * share(salt); };
    Type t;
    // how heavy he is to be, against a middling body
    const float u = share(0x6a09e667u), v = share(0xbb67ae85u);
    float want = u < 0.24f ? -0.85f + 0.55f * v : u < 0.60f ? -0.30f + 0.65f * v : u < 0.85f ? 0.35f + 0.55f * v : 0.90f + 0.70f * v;
    want += 0.25f * grey;
    t.muscle = woman ? between(0.0f, 0.25f, 0x3c6ef372u) : between(0.0f, 0.55f, 0x3c6ef372u);
    if (share(0xa54ff53au) > 0.88f) t.muscle += woman ? 0.25f : 0.40f;
    switch (trade) {
    case Trade::Soldier: want = between(-0.35f, 0.15f, 0x510e527fu); t.muscle = between(0.35f, 1.0f, 0x9b05688cu); break;
    case Trade::Police:  want = std::clamp(want, -0.35f, 0.85f); t.muscle = between(0.2f, 0.75f, 0x9b05688cu); break;
    case Trade::Worker:  want = std::clamp(want + 0.1f, -0.25f, 1.20f); t.muscle = between(0.3f, 0.85f, 0x9b05688cu); break;
    case Trade::Sport:   want = between(-0.50f, 0.10f, 0x510e527fu); t.muscle = between(0.2f, 0.8f, 0x9b05688cu); break;
    case Trade::Beach:   want *= 0.80f; break;
    case Trade::Civilian: break;
    }
    if (woman) t.muscle *= 0.6f;
    // what this body of the cast has of it already
    const float own = std::clamp((girth - (woman ? 0.93f : 1.09f)) / 0.20f, -0.6f, 1.0f);
    t.fat = std::clamp(want - 0.55f * own, -1.0f, 1.6f);
    t.belly = woman ? between(0.45f, 1.05f, 0x1f83d9abu) : between(0.65f, 1.30f, 0x1f83d9abu);
    t.hips = woman ? between(0.90f, 1.45f, 0x5be0cd19u) : between(0.40f, 0.80f, 0x5be0cd19u);
    t.bust = woman ? between(0.45f, 1.30f, 0xcbbb9d5du) : 0.35f;
    return t;
}

glm::vec3 pad(const Type& t, const Joints& j, glm::vec3 p) {
    const float side = p.x < 0.0f ? -1.0f : 1.0f;
    p.x = std::abs(p.x);
    const float fat = t.fat > 0.0f ? t.fat : 0.42f * t.fat, mus = t.muscle, y = p.y;
    // THE TRUNK, out from an upright axis through its middle (the front is -z)
    const float mid = glm::mix(j.hips.z, j.chest.z, sat((y - j.hips.y) / (j.chest.y - j.hips.y))) + 0.008f;
    const glm::vec2 d(p.x, p.z - mid);
    const float r = glm::length(d);
    const glm::vec2 u = d / std::max(r, 0.03f);
    const float front = std::max(-u.y, 0.0f), back = std::max(u.y, 0.0f), flank = u.x * u.x;
    const float waist = j.hips.y + 0.09f, bosom = j.chest.y + 0.015f, blades = j.chest.y + 0.09f;
    float a = fat * (0.048f * t.belly * bell(y, waist - 0.015f * std::max(fat, 0.0f), 0.125f, 0.185f) * std::pow(front, 1.35f)
                   + 0.029f * bell(y, waist - 0.01f, 0.12f, 0.16f) * flank
                   + 0.014f * bell(y, waist + 0.03f, 0.10f, 0.22f) * back
                   + 0.022f * t.hips * bell(y, j.hips.y - 0.07f, 0.12f, 0.12f) * (flank + 0.35f * front)
                   + 0.027f * t.hips * bell(y, j.hips.y - 0.08f, 0.085f, 0.10f) * back * std::sqrt(back)
                   + 0.020f * t.bust * bell(y, bosom, 0.075f, 0.075f) * front * front
                   + 0.012f * bell(y, bosom + 0.02f, 0.14f, 0.15f));
    a += mus * (0.011f * bell(y, blades - 0.045f, 0.065f, 0.075f) * front * front
              + 0.012f * bell(y, blades - 0.055f, 0.13f, 0.09f) * (flank + 0.7f * back)
              - 0.006f * bell(y, waist, 0.07f, 0.09f) * (1.0f - sat(t.fat)));
    a = a > 0.0f ? 0.085f * std::tanh(a / 0.085f) : a;             // (the heaviest belly: 7 cm more)
    a *= ss(0.0f, 0.05f, r);
    glm::vec3 trunk(u.x * a, 0.0f, u.y * a);
    trunk.y += (0.012f * mus + 0.006f * std::max(fat, 0.0f)) * bell(p.x, 0.075f, 0.05f, 0.05f) * bell(y, j.neck.y - 0.055f, 0.05f, 0.05f);      // (from the neck to the shoulder)
    const float wide = glm::length(glm::vec2(p.x / 0.155f, d.y / 0.112f)) - 1.0f;
    const float over = std::max(std::max(y - j.neck.y + 0.03f, j.hips.y - 0.07f - y), 0.0f), beside = std::max(wide, 0.0f) * 0.13f;
    const float far_trunk = over + beside > 0.0f ? std::sqrt(over * over + beside * beside) : wide * 0.06f;
    // AN ARM AND A LEG, out from their bones
    const OnLimb arm = on_limb(j.shoulder, j.elbow, j.wrist, p), leg = on_limb(j.thigh, j.knee, j.ankle, p);
    const float aw = fat * (0.013f * (1.0f - ss(0.55f, 1.25f, arm.t)) + 0.0060f * (1.0f - ss(1.10f, 1.85f, arm.t)))
                   + mus * (0.011f * bell(arm.t, 0.10f, 0.25f, 0.22f) + 0.0095f * bell(arm.t, 0.52f, 0.28f, 0.30f) + 0.0070f * bell(arm.t, 1.22f, 0.16f, 0.26f));
    const float lw = fat * (0.021f * (1.0f - ss(0.15f, 1.05f, leg.t)) + 0.0085f * bell(leg.t, 1.32f, 0.5f, 0.28f) + 0.0035f * (1.0f - ss(1.35f, 1.85f, leg.t)))
                   + mus * (0.0085f * bell(leg.t, 0.45f, 0.32f, 0.35f) + 0.0075f * bell(leg.t, 1.28f, 0.17f, 0.26f));
    glm::vec3 to_arm = arm.out * aw, to_leg = leg.out * lw;
    if (to_leg.x < 0.0f) to_leg.x *= glm::mix(0.30f, 0.75f, ss(0.8f, 1.2f, leg.t));      // (the thighs have each other on the inside)
    // THE NECK
    const glm::vec3 nape(0.0f, std::clamp(y, j.neck.y - 0.02f, 1.68f), glm::mix(j.neck.z + 0.01f, -0.045f, sat((y - j.neck.y) / 0.10f)));
    const glm::vec2 nd(p.x, p.z - nape.z);
    const float nr = glm::length(nd), nw = (0.0095f * fat + 0.0080f * mus) * (1.0f - ss(1.600f, 1.665f, y));
    const glm::vec3 neck(nd.x / std::max(nr, 0.02f) * nw, 0.0f, nd.y / std::max(nr, 0.02f) * nw);
    const float far_neck = std::sqrt(std::pow(std::max(nr - 0.060f, 0.0f), 2.0f) + std::pow(y - nape.y, 2.0f)) + (nr < 0.060f ? (nr - 0.060f) * 0.5f : 0.0f);
    // each place by what it is nearest to, one going over into the next
    const float far[4] = { far_trunk, arm.away - 0.045f, leg.away - 0.075f, far_neck };
    const float least = std::min(std::min(far[0], far[1]), std::min(far[2], far[3]));
    float w[4], sum = 0.0f;
    for (int k = 0; k < 4; ++k) sum += w[k] = std::exp(-(far[k] - least) / 0.022f);
    glm::vec3 m = (trunk * w[0] + to_arm * w[1] + to_leg * w[2] + neck * w[3]) / sum;
    m *= ss(0.085f, 0.16f, y);                                    // (the shoes)
    m *= 1.0f - ss(1.625f, 1.680f, y);                            // (the head)
    return glm::vec3(m.x * side, m.y, m.z);
}

void bake(const Type& t, const Joints& j, std::span<uint32_t> out) {
    std::fill(out.begin(), out.end(), 0u);
    if (!t.any() || out.size() < kBodyBox.texels()) return;
    std::vector<glm::vec3> f(kBodyBox.texels());
    for (int z = 0, i = 0; z < kBodyBox.n[2]; ++z)
        for (int y = 0; y < kBodyBox.n[1]; ++y)
            for (int x = 0; x < kBodyBox.n[0]; ++x, ++i) {
                f[size_t(i)] = pad(t, j, facemix::place(kBodyBox, x, y, z));
                if (x == 0) f[size_t(i)].x = 0.0f;
            }
    facemix::fit_spline(kBodyBox, f, out);
}

}  // namespace vibe::bodytype
