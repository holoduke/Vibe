#pragma once

#include "engine/clipmap_scroll.h"
#include <algorithm>
#ifdef __APPLE__
#include <cstdlib>
#endif

namespace vibe::bake_tiles {

// Each 2048-square level has 8 x 8 physical tiles. World scrolling wraps
// in the texture, so an unchanged tile keeps its address after a move.
struct Level {
    glm::ivec2 c{0};
    uint64_t pending = ~uint64_t{0};

    bool ready() const { return pending == 0; }
    bool full_redraw() const { return pending == ~uint64_t{0}; }

    void invalidate(glm::ivec4 box, int tile) {
        const int x0 = box.x / tile, x1 = (box.z - 1) / tile;
        const int row = ((2 << x1) - 1) & ~((1 << x0) - 1);
        for (int y = box.y / tile; y <= (box.w - 1) / tile; ++y)
            pending |= uint64_t(row) << (y * 8);
    }
};

// WHAT A TILE COSTS ON THIS CARD, HERE (2026-12-30): beside a paved place with many layers a tile of the finest levels takes 6 ms and
// more, in open land a tenth of that. A fill counted in tiles alone made every frame for a third of a second after coming home 25 - 38 ms
// long. So the card's own time of the last frames sets how many tiles the next may draw; what is not there yet is worked out per pixel.
struct Pace {
    static constexpr float kBudgetMs = 6.0f;
    float tile_ms = 0.0f;       // a whole tile's, as measured (0: not yet)
    void measured(float ms, uint32_t texels, int tile) {
        const uint32_t area = uint32_t(tile * tile);
        if (texels < area) return;      // (thin strips say little about a tile)
        const float one = ms * float(area) / float(texels);
        tile_ms = one > tile_ms ? one : tile_ms + (one - tile_ms) * 0.2f;
    }
#ifdef __APPLE__      // (schedule() has this GPU's own, lower limit: both together filled the ground half as fast, and what is not there yet costs more)
    int tiles() const { return 16; }
#else
    int tiles() const { return tile_ms > 0.0f ? std::clamp(int(kBudgetMs / tile_ms), 1, 16) : 16; }
#endif
    // The two levels before the feet, which come last: a tile a frame where nothing waits for them (level ground is read from the
    // coarser one meanwhile). But a steep bank right before the eye is worked out per pixel until both are whole, 3 to 13 ms of
    // every frame for 128 frames: then as many tiles as make up a good half of what the ground costs, four at most.
    float ground_ms = 0.0f;     // the ground's own pass, the last frames
    void ground(float ms) { ground_ms += (ms - ground_ms) * 0.3f; }
    int near_tiles() const { return tile_ms > 0.0f ? std::clamp(int(0.6f * ground_ms / tile_ms), 1, 4) : 1; }
};

// Keep small edits and motion strips exact. On a jump, defer the biggest
// level first, retaining all tiles outside its exposed strips. A partially
// updated level cannot be sampled. Coarser levels become usable first.
inline int schedule(clipmap::Updates& updates, std::span<Level> levels, int first,
                    int tile, bool flying, int most_tiles = 16) {
    const uint32_t area = uint32_t(tile * tile);
    // A move large enough to expose most of a level can also refresh
    // shadows and visibility in this frame. Save headroom on that frame.
#ifdef __APPLE__
    static const int kFew = [] { const char* e = std::getenv("VIBE_BAKE_TILES"); return e ? std::max(1, std::atoi(e)) : 1; }();
    const int move_limit = flying ? kFew : 2 * kFew;
#else
    const int move_limit = flying ? 4 : 8;
#endif
    uint32_t texels = updates.texels();
    const bool jump = texels > move_limit * area;
    while (texels > move_limit * area) {
        int largest = -1;
        uint32_t most = 0;
        for (int l = first; l < int(levels.size()); ++l) {
            uint32_t count = 0;
            for (const auto& r : updates.rects())
                if (r.level == l) count += r.width() * r.height();
            if (count > most) { largest = l; most = count; }
        }
        // Avoid turning ordinary thin scroll strips into whole rows of tiles.
        if (most <= 2 * area) break;
        for (const auto& r : updates.rects())
            if (r.level == largest) levels[largest].invalidate(r.box, tile);
        updates.forget(largest);
        texels -= most;
    }

#ifdef __APPLE__      // (a laptop's GPU: a jump's fill takes longer, and no frame of it is four times as long)
    const int limit = std::min(most_tiles, flying ? kFew : (jump ? move_limit : 4 * kFew));
#else
    const int limit = std::min(most_tiles, flying ? 4 : (jump ? move_limit : 16));
#endif
    int spent = int((texels + area - 1) / area);
    for (int l = int(levels.size()) - 1; l >= first; --l) {
        auto& pending = levels[l].pending;
        // The four finest levels shade substantially more material per texel (near a road or a paved yard 9 ms a frame at
        // eight tiles, for half a second after every jump); the coarser ones are read meanwhile, so these may take twice as long.
#ifdef __APPLE__
        const int cap = l < 4 ? std::min(limit, kFew) : limit;
#else
        const int cap = l < 4 ? std::min(limit, 4) : limit;
#endif
        while (pending) {
            if (spent >= cap) return 0;
            const int i = std::countr_zero(pending);
            const int x = (i % 8) * tile, y = (i / 8) * tile;
            updates.add(l, {x, y, x + tile, y + tile});
            pending &= pending - 1;
            ++spent;
        }
    }
    return std::max(0, limit - spent);
}

// Where a box of texels is cut when `left` may be drawn this frame: the row its first slice ends at (z1: it fits whole).
// Whole rows of 4 x 4 blocks, at least one, so a wide box always gets on.
inline int slice_end(int x0, int x1, int z0, int z1, int left) {
    const int rows = std::max(left / std::max(x1 - x0, 1), 4);
    return z1 - z0 <= rows ? z1 : std::min(z1, std::max((z0 + rows) & ~3, (z0 & ~3) + 4));
}

} // namespace vibe::bake_tiles
