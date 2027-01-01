// The roads between places for the rule of the cut rock (cut_roads.h).
#include "engine/cut_roads.h"

#include "engine/sector_bridge.h"
#include "engine/sector_tunnel.h"

#include <algorithm>
#include <cmath>

namespace vibe::cut_roads {

int64_t Near::key(float x, float z, float cell) { return (int64_t(std::floor(x / cell)) << 32) ^ int64_t(uint32_t(int(std::floor(z / cell)))); }

bool road_of(const sector_roads::Line& l, const std::string& id, const std::function<glm::vec3(glm::vec3)>& to, Road& out) {
    if (l.loop || l.p.size() < 4) return false;
    std::vector<float> s(l.p.size(), 0.0f);
    for (size_t i = 1; i < s.size(); ++i) s[i] = s[i - 1] + glm::distance(glm::vec2(l.p[i].x, l.p[i].z), glm::vec2(l.p[i - 1].x, l.p[i - 1].z));
    const float len = s.back();
    if (len < kStep * float(kBlock)) return false;
    const int n = int(std::lround(len / kStep)) + 1;
    out = Road{}; out.id = id;
    out.p.reserve(size_t(n)); out.half.reserve(size_t(n)); out.shut.reserve(size_t(n));
    size_t k = 0;
    for (int i = 0; i < n; ++i) {
        const float u = len * float(i) / float(n - 1);
        while (k + 2 < s.size() && s[k + 1] < u) ++k;
        const float f = std::clamp((u - s[k]) / std::max(s[k + 1] - s[k], 1e-5f), 0.0f, 1.0f);
        const glm::vec3 q = glm::mix(l.p[k], l.p[k + 1], f);
        out.p.push_back(to ? to(q) : q);
        out.half.push_back(l.w.size() == l.p.size() ? glm::mix(l.w[k], l.w[k + 1], f) : l.half);
        bool shut = false;
        for (const sector_roads::Bore& b : l.bores) shut = shut || (u > b.a - kPortalFree && u < b.b + kPortalFree);
        for (const sector_roads::Bridge& b : l.bridges) shut = shut || (u > b.a - kPortalFree && u < b.b + kPortalFree);
        // (where it ends in a street of a place, and no other piece of it goes on)
        shut = shut || (!l.before && u < 24.0f) || (!l.after && len - u < 24.0f);
        out.shut.push_back(shut ? 1 : 0);
    }
    return true;
}

void add(Near& n, const sector_roads::Line& l, const std::string& id, const std::function<glm::vec3(glm::vec3)>& to) {
    Road r;
    if (!road_of(l, id, to, r)) return;
    const int line = -1 - int(n.of.size()), points = int(r.p.size());
    uint32_t lot = 2166136261u;
    for (const char c : id) lot = (lot ^ uint8_t(c)) * 16777619u;
    for (int b = 0; b * kBlock < points - 1; ++b) {
        const glm::vec3& p = r.p[size_t(b * kBlock)];
        n.blocks[Near::key(p.x, p.z, n.cell)].push_back({ line, int(lot % 8191u) * 64 + b, b * kBlock, std::min((b + 1) * kBlock, points - 1) });
    }
    n.at.add(l, 8.0f, to);
    if (std::find(n.ids.begin(), n.ids.end(), id) == n.ids.end()) n.ids.push_back(id);
    n.of.push_back(std::move(r));
}

}  // namespace vibe::cut_roads
