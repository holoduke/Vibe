#pragma once

#include <glm/vec2.hpp>
#include <algorithm>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace vibe::vehicle_ground {

constexpr int samples = 128;
constexpr float spacing = 2.f;
constexpr float kerb_blend = 1.5f;
constexpr float half_extent = .5f * float(samples - 1) * spacing;
constexpr float usable = half_extent - 12.f; // keep room for the wheelbase and one step of motion

inline bool covers(glm::vec2 centre, glm::vec2 pos) {
    const auto d = pos - centre;
    return d.x > -usable && d.x < usable && d.y > -usable && d.y < usable;
}

// The same source description is used for prefetch, adoption and refresh.
// Only the frame thread touches this. Workers get a snapshot of the inputs.
struct Source {
    glm::vec2 centre{};
    int line = -1;
    float water = 0;
    uint32_t chart = 0;
    std::size_t pads = 0;
    uint64_t lists = 0;
    bool dirty = false;

    bool current(const Source& want) const {
        return !dirty && chart == want.chart && line == want.line && water == want.water &&
               pads == want.pads && lists == want.lists;
    }
    bool matches(const Source& want) const { return current(want) && centre == want.centre; }

    void edited(float x0, float z0, float x1, float z1) {
        if (x0 <= centre.x + half_extent && x1 >= centre.x - half_extent &&
            z0 <= centre.y + half_extent && z1 >= centre.y - half_extent) dirty = true;
    }
};

// The order matters at overlapping ramps. Keep the extra sample and the
// kerb blend used by patch_rows, including pads just outside the last row.
template<class Pad>
struct CachedSource : Source {
    std::vector<Pad> local;

    static std::vector<Pad> select(glm::vec2 c, const std::vector<Pad>& all) {
        constexpr float radius = half_extent + spacing + kerb_blend;
        std::vector<Pad> out;
        for (const Pad& p : all)
            if (p.x0 <= c.x + radius && p.x1 >= c.x - radius &&
                p.z0 <= c.y + radius && p.z1 >= c.y - radius) out.push_back(p);
        return out;
    }

    void capture(const Source& want, const std::vector<Pad>& all) {
        static_cast<Source&>(*this) = want;
        local = select(centre, all);
    }

    // Package arrival changes the global pad list. Preserve a valid patch
    // and any in-flight work if its own samples still have identical inputs.
    void check_pads(const Source& want, const std::vector<Pad>& all) {
        if (dirty || (lists == want.lists && pads == want.pads)) return;
        const auto next = select(centre, all);
        const auto same = [](const Pad& a, const Pad& b) {
            return a.x0 == b.x0 && a.x1 == b.x1 && a.z0 == b.z0 &&
                   a.z1 == b.z1 && a.h0 == b.h0 && a.h1 == b.h1;
        };
        dirty = !std::equal(local.begin(), local.end(), next.begin(), next.end(), same);
        lists = want.lists;
        pads = want.pads;
    }
};

} // namespace vibe::vehicle_ground
