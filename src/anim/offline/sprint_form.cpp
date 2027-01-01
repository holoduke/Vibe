// A SPRINT'S FORM (raw_clip.h): the generated sprint takes given a runner's height and a runner's free leg.
#include "anim/offline/raw_clip.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim::offline {
namespace {
constexpr float kHigh = 1.00f;      // the hip joints over the ground on average (legs, hip to ankle): filmed 0.90 over the ankle

float s01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// The ankle's height over the ground (legs) at least, `ahead` of the hip (legs, + the way he goes) on its way forward: up behind him, highest
// just behind the hip - the heel by the other knee -, and down in front to where the foot comes down.
float ankle_path(float ahead) {
    constexpr float kTop = 0.44f, kDown = 0.06f;
    return kDown + (kTop - kDown) * s01((ahead + 0.86f) / 0.42f) * (1.0f - s01((ahead + 0.05f) / 0.60f));
}
// What a foot `low` under that height is lifted by: nothing at the line, nearly all of it from a hand under it.
float lift(float low) { return low > 0.0f ? low * low / (low + 0.05f) : 0.0f; }

template <class T> std::vector<T> eased(const std::vector<T>& v, float sigma) {
    std::vector<T> out(v.size());
    const int n = int(v.size()), r = int(std::ceil(3.0f * sigma));
    for (int i = 0; i < n; ++i) {
        T sum{}; float w = 0.0f;
        for (int k = -r; k <= r; ++k) { const float g = std::exp(-0.5f * float(k * k) / (sigma * sigma)); sum += v[size_t(std::clamp(i + k, 0, n - 1))] * g; w += g; }
        out[size_t(i)] = sum * (1.0f / w);
    }
    return out;
}
}  // namespace

SprintForm sprint_form(const SkeletonDef& s, RawClip& c) {
    SprintForm out;
    const int legs[2][3] = { { s.find("LeftUpLeg"), s.find("LeftLeg"), s.find("LeftFoot") }, { s.find("RightUpLeg"), s.find("RightLeg"), s.find("RightFoot") } };
    const int n = c.frames, hips = s.find("Hips");
    if (n < 8 || hips <= 0 || c.contact.size() != size_t(n) * 2) return out;
    for (const auto& l : legs) if (l[0] < 0 || l[1] < 0 || l[2] < 0) return out;
    const float rate = c.info.sample_rate;
    std::vector<glm::quat> rot;
    std::vector<glm::vec3> pos;
    std::vector<glm::vec3> root(static_cast<size_t>(n)), hip[2], ank[2];
    std::vector<float> high(static_cast<size_t>(n));
    float leg = 0.0f, ground = 1e9f;
    for (int f = 0; f < n; ++f) {
        clip_fk(s, c, f, rot, pos);
        root[size_t(f)] = pos[0];
        for (int k = 0; k < 2; ++k) { hip[k].push_back(pos[size_t(legs[k][0])]); ank[k].push_back(pos[size_t(legs[k][2])]); }
        high[size_t(f)] = 0.5f * (hip[0].back().y + hip[1].back().y);
        ground = std::min({ ground, ank[0].back().y, ank[1].back().y });
        if (!f) leg = glm::distance(pos[size_t(legs[0][0])], pos[size_t(legs[0][1])]) + glm::distance(pos[size_t(legs[0][1])], pos[size_t(legs[0][2])]);
    }
    ground -= 0.045f;      // (an ankle stands that high)
    std::vector<glm::vec3> go(static_cast<size_t>(n));
    for (int f = 0; f < n; ++f) { const int a = std::max(f - 1, 0), b = std::min(f + 1, n - 1); go[size_t(f)] = (root[size_t(b)] - root[size_t(a)]) * (rate / float(b - a)); go[size_t(f)].y = 0.0f; }
    go = eased(go, 0.10f * rate);
    const std::vector<float> mean = eased(high, 0.16f * rate);
    std::vector<float> share(static_cast<size_t>(n)), up(static_cast<size_t>(n));
    for (int f = 0; f < n; ++f) {
        share[size_t(f)] = s01((glm::length(go[size_t(f)]) - 4.0f) / 1.5f);
        up[size_t(f)] = share[size_t(f)] * std::clamp(kHigh * leg + ground - mean[size_t(f)], 0.0f, 0.16f * leg);
    }
    up = eased(up, 0.10f * rate);
    std::vector<float> rise[2], heel[2];
    for (int k = 0; k < 2; ++k) {
        rise[k].resize(size_t(n)); heel[k].resize(size_t(n));
        std::vector<float> ahead(static_cast<size_t>(n));
        for (int f = 0; f < n; ++f) {
            const float v = glm::length(go[size_t(f)]);
            const glm::vec3 way = v > 0.3f ? go[size_t(f)] / v : glm::vec3(0.0f, 0.0f, -1.0f);
            ahead[size_t(f)] = glm::dot(ank[k][size_t(f)] - hip[k][size_t(f)], way) / leg;
        }
        for (int f = 0; f < n; ++f) {
            const int a = std::max(f - 1, 0), b = std::min(f + 1, n - 1);
            const float comes = s01((ahead[size_t(b)] - ahead[size_t(a)]) * rate / float(b - a) / 1.5f);      // (on its way forward; at both ends of it the path is at the ground)
            if (!c.contact[size_t(f) * 2 + size_t(k)])
                rise[k][size_t(f)] = share[size_t(f)] * comes * leg * lift(ankle_path(ahead[size_t(f)]) - (ank[k][size_t(f)].y - ground) / leg);
        }
        rise[k] = eased(rise[k], 0.8f);
        for (int f = 0; f < n; ++f) {      // (where the leg ends, standing or just off: the heel comes up, the foot stays where it is)
            const glm::vec3 h = hip[k][size_t(f)] + glm::vec3(0.0f, up[size_t(f)], 0.0f), t = ank[k][size_t(f)] + glm::vec3(0.0f, rise[k][size_t(f)], 0.0f);
            const float most = 0.985f * leg, flat = std::min(glm::length(glm::vec2(t.x - h.x, t.z - h.z)), 0.90f * most);
            heel[k][size_t(f)] = std::max(h.y - std::sqrt(most * most - flat * flat) - t.y, 0.0f) * share[size_t(f)];
        }
        const std::vector<float> soft = eased(heel[k], 0.7f);
        for (int f = 0; f < n; ++f) heel[k][size_t(f)] = std::max(heel[k][size_t(f)], soft[size_t(f)]);
    }
    for (int f = 0; f < n; ++f) {
        if (share[size_t(f)] <= 0.0f && up[size_t(f)] <= 1e-5f) continue;
        c.at(f, hips).t.y += up[size_t(f)];
        out.raised = std::max(out.raised, up[size_t(f)]);
        const float v = glm::length(go[size_t(f)]);
        const glm::vec3 way = v > 0.3f ? go[size_t(f)] / v : glm::vec3(0.0f, 0.0f, -1.0f), right = glm::normalize(glm::cross(way, glm::vec3(0.0f, 1.0f, 0.0f)));
        for (int k = 0; k < 2; ++k) {
            const int A = legs[k][0], B = legs[k][1], C = legs[k][2];
            clip_fk(s, c, f, rot, pos);
            const glm::quat own = c.at(f, C).r;
            solve_leg(s, c, f, A, B, C, ank[k][size_t(f)] + glm::vec3(0.0f, rise[k][size_t(f)] + heel[k][size_t(f)], 0.0f), rot, pos);
            out.lifted = std::max(out.lifted, rise[k][size_t(f)]);
            if (c.contact[size_t(f) * 2 + size_t(k)]) out.heel = std::max(out.heel, heel[k][size_t(f)]);
            // the foot: lifted, it goes with the shin as it did; on its toes, it tips forward over them
            const float with = std::clamp(rise[k][size_t(f)] / 0.06f, 0.0f, 1.0f);
            if (with > 0.0f) { glm::quat q = own; if (glm::dot(q, c.at(f, C).r) < 0.0f) q = -q; c.at(f, C).r = glm::normalize(glm::slerp(c.at(f, C).r, q, with)); }
            if (heel[k][size_t(f)] > 1e-4f) {
                clip_fk(s, c, f, rot, pos);
                const glm::quat tip = glm::angleAxis(-std::asin(std::min(heel[k][size_t(f)] / 0.16f, 0.8f)), right);
                c.at(f, C).r = glm::normalize(glm::inverse(rot[size_t(B)]) * tip * rot[size_t(C)]);
            }
        }
    }
    return out;
}

}  // namespace vibe::anim::offline
