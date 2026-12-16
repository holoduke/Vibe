#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::render {

// A SceneUBO snapshot only. Keep the simulation's circular buffer and
// heading/depth intact. The shader takes the deepest overlapping print.
inline glm::vec4 pack_footprints(const glm::vec4 (&source)[32], glm::vec4 (&packed)[32],
                                glm::vec4 (&boxes)[4]) {
    glm::vec2 sum(0.0f);
    int count = 0;
    for (const auto& f : source) {
        if (!(f.w > 0.0f)) continue;
        const glm::vec2 p(f);
        auto& box = boxes[count / 8];
        if (count % 8 == 0) box = glm::vec4(p, p);
        else box = glm::vec4(glm::min(glm::vec2(box), p), glm::max(glm::vec2(box.z, box.w), p));
        packed[count++] = f;
        sum += p;
    }
    if (count == 0) return {0, 0, -1, 0};

    // Keep the original enclosing circle for bake eligibility and the
    // beach rim. Each box covers the shader's squared distance cutoff 0.06.
    const glm::vec2 centre = sum / float(count);
    float r2 = 0;
    for (int i = 0; i < count; ++i) {
        const glm::vec2 d = glm::vec2(packed[i]) - centre;
        r2 = std::max(r2, glm::dot(d, d));
    }
    for (int i = 0; i < (count + 7) / 8; ++i)
        boxes[i] += glm::vec4(-0.25f, -0.25f, 0.25f, 0.25f);
    const float r = std::sqrt(r2) + 0.35f;
    return glm::vec4(centre, r * r, float(count));
}

} // namespace vibe::render
