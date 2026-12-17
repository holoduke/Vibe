#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <vector>
#include <glm/glm.hpp>

namespace vibe::clipmap {

// World texels in the new square outside the old one. Half-open XYXY
// rectangles are disjoint before wrapping to physical texture coordinates.
template<class Emit>
void exposed_strips(glm::ivec2 old, glm::ivec2 now, int n, Emit emit) {
    if (now == old || n <= 0) return;
    const auto end = now + n;
    const auto lo = glm::max(old, now);
    const auto hi = glm::min(old + n, end);
    if (lo.x >= hi.x || lo.y >= hi.y) {
        emit(glm::ivec4(now, end));
        return;
    }
    if (now.x < lo.x) emit(glm::ivec4(now.x, now.y, lo.x, end.y));
    if (hi.x < end.x) emit(glm::ivec4(hi.x, now.y, end.x, end.y));
    if (now.y < lo.y) emit(glm::ivec4(lo.x, now.y, hi.x, lo.y));
    if (hi.y < end.y) emit(glm::ivec4(lo.x, hi.y, hi.x, end.y));
}

// Build the exact union in physical texels. A terrain edit, a scroll and
// a scheduled tile can touch the same compression block in one frame.
// Keep the shader and the encoder single-writer even at a wrapped seam.
class Updates {
public:
    struct Rect {
        int level;
        glm::ivec4 box;
        uint32_t width() const { return uint32_t(box.z - box.x); }
        uint32_t height() const { return uint32_t(box.w - box.y); }
    };

    const std::vector<Rect>& rects() const { return rects_; }
    uint32_t texels() const {
        uint32_t n = 0;
        for (const Rect& r : rects_) n += r.width() * r.height();
        return n;
    }
    void clear() { rects_.clear(); }
    void forget(int level) {
        std::erase_if(rects_, [=](const Rect& r) { return r.level == level; });
    }

    // One world rectangle, at most a window wide, in a power-of-two map.
    void wrap(int level, int n, glm::ivec4 r) {
        for (int y = r.y; y < r.w;) {
            const int v = y & (n - 1), h = std::min(n - v, r.w - y);
            for (int x = r.x; x < r.z;) {
                const int u = x & (n - 1), w = std::min(n - u, r.z - x);
                add(level, {u, v, u + w, v + h});
                x += w;
            }
            y += h;
        }
    }

    void add(int level, glm::ivec4 r) {
        if (r.x >= r.z || r.y >= r.w) return;
        insert(level, r);
        while (!pending_.empty()) {
            const auto part = pending_.back();
            pending_.pop_back();
            insert(level, part);
        }
    }

private:
    std::vector<Rect> rects_;
    std::vector<glm::ivec4> pending_;

    void insert(int level, glm::ivec4 r) {
        for (size_t i = 0; i < rects_.size();) {
            const auto a = rects_[i++];
            if (a.level != level) continue;
            const auto b = a.box;
            const int x0 = std::max(r.x, b.x), x1 = std::min(r.z, b.z);
            const int y0 = std::max(r.y, b.y), y1 = std::min(r.w, b.w);
            if (x0 > x1 || y0 > y1) continue;
            if (glm::ivec4(x0, y0, x1, y1) == r) return;
            // Rectangular union, including adjacent tiles with a common edge.
            if ((r.x == b.x && r.z == b.z) || (r.y == b.y && r.w == b.w) ||
                glm::ivec4(x0, y0, x1, y1) == b) {
                r = {std::min(r.x,b.x), std::min(r.y,b.y), std::max(r.z,b.z), std::max(r.w,b.w)};
                rects_[i - 1] = rects_.back();
                rects_.pop_back();
                i = 0;
                continue;
            }
            if (x0 == x1 || y0 == y1) continue;
            // The intersection is already covered. Queue only the remainder.
            if (r.y < y0) pending_.emplace_back(r.x, r.y, r.z, y0);
            if (y1 < r.w) pending_.emplace_back(r.x, y1, r.z, r.w);
            if (r.x < x0) pending_.emplace_back(r.x, y0, x0, y1);
            if (x1 < r.z) pending_.emplace_back(x1, y0, r.z, y1);
            return;
        }
        rects_.push_back({level, r});
    }
};

// Restore just the tiles touched by the previous dynamic casters. Each
// bit represents one column. Coalesce identical adjacent rows before wrap.
template<class Emit>
void restore_tiles(int n, std::span<const glm::ivec4> dirty, Emit emit) {
    if (n <= 0) return;
    const int ts = (n + 63) / 64;
    uint64_t rows[64]{};
    for (const auto& rect : dirty) {
        const auto r = glm::clamp(rect, 0, n);
        if (r.x >= r.z || r.y >= r.w) continue;
        const uint64_t mask = (~uint64_t(0) << (r.x / ts)) &
                              (~uint64_t(0) >> (63 - (r.z - 1) / ts));
        for (int y = r.y / ts; y <= (r.w - 1) / ts; ++y) rows[y] |= mask;
    }
    for (int y = 0, next; y < 64; y = next) {
        next = y + 1;
        while (next < 64 && rows[next] == rows[y]) ++next;
        uint64_t bits = rows[y];
        while (bits) {
            const int x = std::countr_zero(bits);
            const int end = x + std::countr_one(bits >> x);
            emit(glm::ivec4(x * ts, y * ts, std::min(n, end * ts), std::min(n, next * ts)));
            bits = end == 64 ? 0 : bits & (~uint64_t(0) << end);
        }
    }
}

} // namespace vibe::clipmap
