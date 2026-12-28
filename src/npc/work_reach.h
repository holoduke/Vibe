#pragma once
// WHAT SOMEBODY AT WORK HAS BEFORE HIS HANDS (2026-12-28). The places where a technician sees to something ("tech" in the sites'
// .nav files) were written a comfortable distance off the thing, 1 to 3 m: he stood there and worked in thin air. As he gets to
// such a place he looks once for what is solid ahead of him: near enough - as he is; a few steps off - up to it first; nothing
// there - he looks it over with empty hands instead (npc_people.cpp Stand). Tests: tests/test_work_life.cpp.
#include <glm/glm.hpp>

namespace vibe::npc::workreach {

constexpr float kMost = 3.2f;       // metres ahead that count as what he came for
constexpr float kStand = 0.52f;     // his feet to its side: the hands' work is 45 - 55 cm before the hips (tools/anim/acts_work.py)
constexpr float kNear = 0.80f;      // up to here nothing needs to be done about it

// Metres from the feet to the first solid thing ahead, at the knees, the belt or the chest; below 0: nothing within `most`.
// clear(a, b): nothing solid between two points.
template <class Clear>
float solid_ahead(glm::vec3 feet, glm::vec3 ahead, float most, Clear&& clear) {
    float best = -1.0f;
    for (const float up : { 0.55f, 1.05f, 1.40f }) {
        const glm::vec3 from = feet + glm::vec3(0.0f, up, 0.0f);
        float open = 0.0f, shut = best < 0.0f ? most : best;
        if (clear(from, from + ahead * shut)) continue;
        for (int i = 0; i < 7; ++i) { const float mid = 0.5f * (open + shut); (clear(from, from + ahead * mid) ? open : shut) = mid; }
        best = shut;
    }
    return best;
}

enum class Do : unsigned char { Stay, StepUp, LookOnly };
struct Plan { Do what = Do::Stay; glm::vec3 to{ 0.0f }; };

// walk(a, b): one can walk straight there.
template <class Clear, class Walk>
Plan plan(glm::vec3 feet, glm::vec3 ahead, Clear&& clear, Walk&& walk) {
    const float d = solid_ahead(feet, ahead, kMost, clear);
    if (d < 0.0f) return { Do::LookOnly, feet };
    if (d <= kNear) return { Do::Stay, feet };
    // (as near as one gets: a kerb, a barrier or the mesh's own margin may keep him a little off)
    for (float on = d - kStand; d - on <= kNear + 0.15f; on -= 0.1f)
        if (on > 0.0f && walk(feet, feet + ahead * on)) return { Do::StepUp, feet + ahead * on };
    return { Do::LookOnly, feet };
}

}  // namespace vibe::npc::workreach
