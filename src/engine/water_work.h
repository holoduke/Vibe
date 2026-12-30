#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <cstdint>

namespace vibe::water_work {

// Two 64-bit candidate sets per std140 vector, in river_piers_fill order.
// Keep the per-pixel reach test too. This is only an upper bound on its support.
struct PierGrid {
    glm::vec4 domain; // origin xz, inverse cell size, maximum covered current
    glm::uvec4 cells[128];
};
static_assert(sizeof(PierGrid) == 129 * 16);

template <class Radius>
inline void fill(PierGrid& grid, const glm::vec4 (&piers)[64], int count, glm::vec2 eye, float cell, float w, Radius&& radius_of) {
    const glm::vec2 origin = (glm::floor(eye / cell) - 8.f) * cell;
    grid.domain = {origin, 1.f / cell, w};
    std::fill_n(grid.cells, 128, glm::uvec4(0));
    for (int i = 0; i < count; ++i) {
        const glm::vec2 p = glm::vec2(piers[i]) - origin;
        const float radius = radius_of(i);
        const glm::ivec2 lo(glm::clamp(glm::floor((p - radius) / cell), 0.f, 16.f));
        const glm::ivec2 hi(glm::clamp(glm::floor((p + radius) / cell), -1.f, 15.f));
        for (int y = lo.y; y <= hi.y; ++y) {
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::vec2 d = glm::max(glm::abs(p - (glm::vec2(x, y) + 0.5f) * cell) - 0.5f * cell, glm::vec2(0));
                if (glm::dot(d, d) > radius * radius) continue;
                grid.cells[y * 8 + x / 2][2 * (x & 1) + (i >> 5)] |= 1u << (i & 31);
            }
        }
    }
}

inline void build(PierGrid& grid, const glm::vec4 (&piers)[64], int count, glm::vec2 eye) {
    constexpr float max_speed = 4.5f;
    // wt_obstacles: the foam term dominates for every radius and current.
    // Pad by 25 cm to include FP round-off at cell boundaries.
    fill(grid, piers, count, eye, 32.f, max_speed, [&](int i) { return 2.f * (std::max(piers[i].z, 0.2f) * (6.f + 4.f * max_speed) + 4.f) + 0.25f; });
}

// The stones that can lift the stream's surface at a place (water_relief.glsl wr_relief): each by its own current and
// a few metres only, so in small cells. The search for the surface asks this some six times a pixel.
inline float relief_reach(float radius, float current) {
    return 2.f * std::max(radius, 0.12f) + 3.f * std::clamp(6.2832f * current * current / 9.81f, 0.6f, 4.f) + 1.f;
}
inline void build_relief(PierGrid& grid, const glm::vec4 (&piers)[64], const glm::vec4 (&current)[16], int count, glm::vec2 eye) {
    fill(grid, piers, count, eye, 8.f, 1.f, [&](int i) { return relief_reach(piers[i].z, current[i >> 2][i & 3]) + 0.1f; });
}

// For meshHeight only. Each component bounds every bilinear sample in
// the cell and the entire quadrant ahead in that direction. Component bits
// are x negative (1) and z negative (2). The shader never skips a march step.
inline void reflection_bounds(std::array<float, 1024>& out, const float* heights, int width) {
    constexpr int side = 16;
    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            // Normalised texture coordinates sample at uv * width - 0.5.
            // Include both neighbours at either edge, also on non-divisible maps.
            const int x0 = std::max(0, x * width / side - 2);
            const int x1 = std::min(width, (x + 1) * width / side + 2);
            const int z0 = std::max(0, z * width / side - 2);
            const int z1 = std::min(width, (z + 1) * width / side + 2);
            glm::vec4 high(std::numeric_limits<float>::lowest());
            for (int j = z0; j < z1; ++j) {
                const float* row = heights + j * width;
                int i = x0;
                for (; i + 4 <= x1; i += 4)
                    high = glm::max(high, glm::vec4(row[i], row[i+1], row[i+2], row[i+3]));
                for (; i < x1; ++i) high.x = std::max(high.x, row[i]);
            }
            const float top = std::max({high.x, high.y, high.z, high.w});
            std::fill_n(out.data() + 4 * (z * side + x), 4, top + 0.25f);
        }
    }
    for (int q = 0; q < 4; ++q) {
        for (int j = 0; j < side; ++j) {
            const int z = (q & 2) ? j : side - 1 - j;
            for (int i = 0; i < side; ++i) {
                const int x = (q & 1) ? i : side - 1 - i;
                const int k = 4 * (z * side + x) + q;
                if (i) out[k] = std::max(out[k], out[k + ((q & 1) ? -4 : 4)]);
                if (j) out[k] = std::max(out[k], out[k + ((q & 2) ? -64 : 64)]);
            }
        }
    }
}

// Keep entire 8x8 blocks together, including at 4K. A scattered subset
// of lanes within each subgroup would still execute the expensive path.
struct HistoryLayout {
    uint32_t blocks_per_row;
    uint32_t stride;
    uint64_t bytes;
};
inline HistoryLayout history_layout(uint32_t width, uint32_t height) {
    constexpr uint32_t bytes_per_block = 8 * 8 * 32; // std430 WaterRecord
    constexpr uint32_t limit = (96u << 20) / bytes_per_block;
    const uint32_t columns = (width + 7) / 8;
    const uint64_t count = uint64_t(columns) * ((height + 7) / 8);
    const auto stride = uint32_t(std::max<uint64_t>(1, (count + limit - 1) / limit));
    return {columns, stride, ((count + stride - 1) / stride) * bytes_per_block};
}

struct View {
    glm::vec3 eye{};
    glm::mat3 basis{1.f};
    glm::vec2 projection{};
    glm::uvec2 size{};
    glm::vec3 sun{};
    glm::vec2 softness{};
    uint32_t upload = 0;
    uint64_t frame = 0;
    bool low_res = false;
};

inline bool continuous(const View& a, const View& b) {
    return b.frame == a.frame + 1 && a.size == b.size && a.low_res == b.low_res &&
           a.upload == b.upload && a.eye == b.eye && a.basis == b.basis &&
           a.projection == b.projection && a.softness == b.softness &&
           glm::distance(a.sun, b.sun) < 0.00001f;
}

} // namespace vibe::water_work
