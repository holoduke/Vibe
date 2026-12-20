#pragma once
#include "engine/airfield.h"
#include "engine/world_places.h"
#include "game/air_traffic.h"

namespace vibe {
// One survey for both hosts. Eight consecutive wet samples exclude canals.
template<class Height>
game::air::Coast flight_coast(float water, Height height) {
    std::vector<glm::vec2> pts;
    for (const places::Place& p : places::home().all()) {
        if (p.id == "home_tile") continue;
        glm::vec2 c(0.0f);
        if (p.has_at) c = glm::vec2(p.at.x, p.at.z);
        else if (p.shape == places::Shape::Rect) c = glm::vec2(0.5f * (p.a.x + p.a.z), 0.5f * (p.a.y + p.a.w));
        else if (p.shape == places::Shape::Disc) c = glm::vec2(p.a.x, p.a.y);
        else continue;
        pts.push_back(c);
    }
    pts.push_back(glm::vec2(0.5f * (airfield::kRwyX0 + airfield::kRwyX1), airfield::kRwyZ));
    pts.push_back(glm::vec2(0.0f));                      // (the castle)
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const glm::vec2& p : pts) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
    game::air::Coast C;
    C.mid = 0.5f * (lo + hi);
    float r = 0.0f;
    for (const glm::vec2& p : pts) r = std::max(r, glm::distance(p, C.mid));
    C.area_r = std::clamp(r, 1500.0f, 8000.0f);
    C.d.assign(24, -1.0f);

    for (int i = 0; i < 24; ++i) {
        const glm::vec2 d = C.dir(i);
        int wet = 0;
        for (float s = 100.0f; s < 20000.0f; s += 50.0f) {
            const glm::vec2 p = C.mid + d * s;
            if (height(p.x, p.y) < water - 1.0f) { if (++wet >= 8) { C.d[size_t(i)] = s - 350.0f; break; } }
            else wet = 0;
        }
    }
    return C;
}
}
