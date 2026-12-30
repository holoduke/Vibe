#include "npc/ground_way.h"
#include <algorithm>
#include <cmath>

namespace vibe::npc {
namespace {
constexpr float kPi = 3.14159265f;
float turned(float from, float to) { return std::remainder(to - from, 2.f * kPi); }
// A line through corners with their bends rounded, a point every kStep; `v` with it.
struct Pen { std::vector<glm::dvec2> p; std::vector<float> v; };
Pen draw(glm::dvec2 from, const std::vector<GroundWay::Corner>& c) {
    Pen out; double left = GroundWay::kStep; glm::dvec2 pen = from;
    const auto run = [&](auto&& where, double len, float v) {
        double s = left;
        for (; s <= len + 1e-9; s += GroundWay::kStep) { out.p.push_back(where(s)); out.v.push_back(v); }
        left = s - len;
    };
    for (size_t i = 0; i < c.size(); ++i) {
        const glm::dvec2 b(c[i].x, c[i].z);
        if (glm::length(b - pen) < 1e-6) continue;
        const glm::dvec2 d1 = glm::normalize(b - pen);
        double cut = 0, angle = 0, r = c[i].r;
        if (i + 1 < c.size() && r > 0) {
            const glm::dvec2 d2 = glm::normalize(glm::dvec2(c[i + 1].x, c[i + 1].z) - b);
            angle = std::atan2(d1.x * d2.y - d1.y * d2.x, glm::dot(d1, d2));
            cut = r * std::tan(std::abs(angle) / 2);
        }
        run([&](double s) { return pen + d1 * s; }, glm::length(b - pen) - cut, c[i].v);
        if (cut > 0) {
            const glm::dvec2 a = b - d1 * cut, side = glm::dvec2(-d1.y, d1.x) * (angle > 0 ? 1.0 : -1.0), mid = a + side * r;
            const auto on = [&](double s) { const double w = s / r; return mid - side * (r * std::cos(w)) + d1 * (r * std::sin(w)); };
            run(on, std::abs(angle) * r, c[i].v);
            pen = on(std::abs(angle) * r);
        } else pen = b;
    }
    return out;
}
}

GroundWay::At GroundWay::point(float s) const {
    if (at.empty()) return {};
    const float u = std::clamp(s / kStep, 0.f, float(at.size() - 1));
    const size_t i = std::min(size_t(u), at.size() > 1 ? at.size() - 2 : 0), j = std::min(i + 1, at.size() - 1);
    const float f = u - float(i);
    const At &a = at[i], &b = at[j];
    return {glm::mix(a.mains, b.mains, double(f)), a.yaw + turned(a.yaw, b.yaw) * f, a.bend + (b.bend - a.bend) * f, a.share + (b.share - a.share) * f, a.v + (b.v - a.v) * f, b.back};
}

GroundWay& GroundWay::forward(const std::vector<Corner>& nose) {
    glm::dvec2 m = at.back().mains; float yaw = at.back().yaw;
    at.back().v = at.size() > 1 ? 0.f : at.back().v;
    const Pen line = draw(m + glm::dvec2(std::sin(double(yaw)), -std::cos(double(yaw))) * double(JetBody::kBase), nose);
    for (size_t i = 0; i < line.p.size(); ++i) {
        const glm::dvec2 d = glm::normalize(line.p[i] - m), to = line.p[i] - d * double(JetBody::kBase);
        const float y = float(std::atan2(d.x, -d.y));
        at.push_back({to, y, turned(yaw, y) / kStep, float(glm::length(to - m)) / kStep, line.v[i], false});
        m = to; yaw = y;
    }
    return *this;
}

GroundWay& GroundWay::back(const std::vector<Corner>& mains) {
    const size_t first = at.size();
    at.back().v = first > 1 ? 0.f : at.back().v;
    const Pen line = draw(at.back().mains, mains);
    float yaw = at.back().yaw;
    for (size_t i = 0; i < line.p.size(); ++i) {
        const glm::dvec2 before = i ? line.p[i - 1] : at[first - 1].mains, d = glm::normalize(line.p[i] - before);
        at.push_back({line.p[i], float(std::atan2(-d.x, d.y)), 0, 1, line.v[i], true});
    }
    // (the tug turns the nose wheel over a few metres, not at once)
    const int n = int(at.size() - first), w = 10;
    std::vector<float> y;
    for (int i = 0; i < n; ++i) {
        const int r = std::min({w, i, n - 1 - i}); float sum = 0;
        for (int k = i - r; k <= i + r; ++k) sum += turned(at[first + size_t(i)].yaw, at[first + size_t(k)].yaw);
        y.push_back(at[first + size_t(i)].yaw + sum / float(2 * r + 1));
    }
    for (int i = 0; i < n; ++i) { auto& a = at[first + size_t(i)]; a.yaw = y[size_t(i)]; a.bend = turned(yaw, a.yaw) / kStep; yaw = a.yaw; }
    return *this;
}

GroundWay& GroundWay::settle(glm::dvec2 mains, float yaw, float over) {
    const glm::dvec2 off = mains - at.back().mains; const float turn = turned(at.back().yaw, yaw);
    const int n = std::min(int(at.size()) - 1, int(over / kStep));
    for (int i = 0; i <= n; ++i) {
        const float u = float(i) / float(std::max(1, n)), w = u * u * (3.f - 2.f * u);
        auto& a = at[at.size() - 1 - size_t(n) + size_t(i)];
        a.mains += off * double(w); a.yaw += turn * w;
    }
    for (size_t i = at.size() - size_t(n); i < at.size(); ++i) { at[i].bend = turned(at[i - 1].yaw, at[i].yaw) / kStep; at[i].share = float(glm::length(at[i].mains - at[i - 1].mains)) / kStep; }
    return *this;
}

GroundWay& GroundWay::done() {
    for (auto& a : at) if (std::abs(a.bend) > 1e-4f) a.v = std::min(a.v, std::sqrt(.95f / std::abs(a.bend)));
    at.back().v = 0;
    for (size_t i = at.size() - 1; i-- > 0;) at[i].v = std::min(at[i].v, std::sqrt(at[i + 1].v * at[i + 1].v + 2.f * .62f * kStep));
    return *this;
}

float GroundWay::find_z(double z, float from) const {
    for (float s = from + kStep; s < length(); s += kStep) if ((nose(s - kStep).y - z) * (nose(s).y - z) <= 0) return s;
    return length();
}

}  // namespace vibe::npc
