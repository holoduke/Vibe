// Where a haircut begins: hair_line.h.
#include "engine/hair_line.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::hair_line {
namespace {
constexpr float kCell = 0.026f;                      // radians: two and a half millimetres on the skin
constexpr int   kAcross = 128, kUp = 64, kDown = 8;  // cells: 95 degrees to either side of the nose, 12 below the eyes to 84 above
constexpr float kFull = 0.002f, kNone = 0.015f;      // metres from the line: bare skin's neighbour, as thick as anywhere

bool hair(float u) { return u >= 80.0f && u < 84.0f; }
}

int mark(std::vector<Vertex>& v, const std::vector<uint32_t>& indices, float scale) {
    if (!std::any_of(v.begin(), v.end(), [](const Vertex& p) { return hair(p.uv.x); })) return 0;
    const glm::vec3 middle = glm::vec3(0.0f, 1.775f, -0.030f) * scale;
    const auto cell = [&](const glm::vec3& p) {
        const glm::vec3 d = p - middle;
        return glm::ivec2(int(std::floor(std::atan2(d.x, -d.z) / kCell)) + kAcross / 2, int(std::floor(std::atan2(d.y, std::hypot(d.x, d.z)) / kCell)) + kDown);
    };
    const auto inside = [](glm::ivec2 c) { return c.x >= 0 && c.y >= 0 && c.x < kAcross && c.y < kUp; };
    std::vector<uint8_t> is(size_t(kAcross * kUp), 0);      // 1: hair, 2: the bare face
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        const Vertex &a = v[indices[f]], &b = v[indices[f + 1]], &c = v[indices[f + 2]];
        if (!hair(a.uv.x) || std::min({ a.position.z, b.position.z, c.position.z }) > middle.z + 0.03f * scale) continue;
        const float longest = std::max({ glm::length(a.position - b.position), glm::length(b.position - c.position), glm::length(c.position - a.position) });
        const int n = std::clamp(int(std::ceil(longest / (0.002f * scale))), 1, 40);
        for (int i = 0; i <= n; ++i) for (int j = 0; i + j <= n; ++j) {
            const float s = float(i) / float(n), t = float(j) / float(n);
            const glm::ivec2 at = cell(a.position + (b.position - a.position) * s + (c.position - a.position) * t);
            if (inside(at)) is[size_t(at.y * kAcross + at.x)] = 1;
        }
    }
    // ---- the bare face: what can be reached from between the eyes (a parting is not the edge of the hair)
    std::vector<glm::ivec2> go{ { kAcross / 2, kDown } };
    if (is[size_t(kDown * kAcross + kAcross / 2)] != 0) return 0;      // (hair before the eyes: no line to be seen)
    std::vector<glm::vec3> line;
    is[size_t(kDown * kAcross + kAcross / 2)] = 2;
    while (!go.empty()) {
        const glm::ivec2 c = go.back(); go.pop_back();
        bool edge = false;
        for (const glm::ivec2 step : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
            const glm::ivec2 d = c + step;
            if (!inside(d)) continue;
            uint8_t& what = is[size_t(d.y * kAcross + d.x)];
            if (what == 0) { what = 2; go.push_back(d); }
            else if (what == 1) edge = true;
        }
        if (!edge) continue;
        const float a = (float(c.x - kAcross / 2) + 0.5f) * kCell, e = (float(c.y - kDown) + 0.5f) * kCell;
        line.push_back({ std::sin(a) * std::cos(e), std::sin(e), -std::cos(a) * std::cos(e) });
    }
    if (line.empty()) return 0;
    int near_it = 0;
    for (Vertex& p : v) {
        if (!hair(p.uv.x) || !inside(cell(p.position))) continue;
        const glm::vec3 d = glm::normalize(p.position - middle);
        float most = -1.0f;
        for (const glm::vec3& l : line) most = std::max(most, glm::dot(l, d));
        const float away = std::acos(std::clamp(most, -1.0f, 1.0f)) * 0.105f, t = std::clamp((kNone - away) / (kNone - kFull), 0.0f, 1.0f);
        const float len = glm::length(p.normal);
        if (t <= 0.0f || len < 1e-6f) continue;
        p.normal *= (1.0f + 4.0f * t * t * (3.0f - 2.0f * t)) / len;
        ++near_it;
    }
    return near_it;
}
}
