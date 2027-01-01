#pragma once
#include <cstdint>

namespace vibe::lights {

// Nodes are emitted parent first. Each skip link points to the first
// item after this subtree in the original left-first traversal. Negative
// child codes are lights, so their links go in the idle grid index array.
template<class Node>
inline void link_tree(Node* nodes, int count, uint32_t* leaf_next, int root, int end) {
    auto link = [&](int child, int next) {
        if (child < 0) leaf_next[-child-1] = uint32_t(next);
        else nodes[child].kids.w = next;
    };
    link(root, end);
    for (int i = 0; i < count; ++i) {
        const auto& kids = nodes[i].kids;
        link(kids.x, kids.y);
        link(kids.y, kids.w);
    }
}

// WHICH LIGHTS REACH A PLACE (2027-01-01). A grid of squares round the eye (from above: no height test), each with the short list of the
// lights whose reach touches it, in the tree's own order: a surface asks those few and does not walk the tree, and where none reaches it
// knows so at one look. cell: x the first entry in ref, y how many; kReachWalk where the list would be longer than `most` (walk the tree).
// ref is filled from `first` up to `room`. Returns whether a light reaches beyond the grid: outside it the tree has the answer then.
// light: anything with pos_reach (xyz, w the reach in metres).
constexpr uint32_t kReachWalk = 0xffffffffu;
template<class Light, class Cell>
inline bool list_reach(const Light* light, int count, Cell* cell, int side, float corner_x, float corner_z, float step,
                       uint32_t* ref, uint32_t first, uint32_t room, uint32_t most) {
    const float span = step * float(side);
    bool beyond = false;
    const auto each = [&](auto&& take) {
        for (int l = 0; l < count; ++l) {
            const float r = light[l].pos_reach.w + 0.1f;
            const float x = light[l].pos_reach.x - corner_x, z = light[l].pos_reach.z - corner_z;
            if (x - r < 0.0f || z - r < 0.0f || x + r > span || z + r > span) beyond = true;
            if (x + r < 0.0f || z + r < 0.0f || x - r > span || z - r > span) continue;
            const auto at = [&](float v) { const int c = int(v / step); return c < 0 ? 0 : c >= side ? side - 1 : c; };
            const auto gap = [&](float v, int c) { const float a = float(c) * step; return v < a ? a - v : v > a + step ? v - a - step : 0.0f; };
            for (int iz = at(z - r); iz <= at(z + r); ++iz)
                for (int ix = at(x - r); ix <= at(x + r); ++ix) {
                    const float dx = gap(x, ix), dz = gap(z, iz);
                    if (dx * dx + dz * dz <= r * r) take(cell[iz * side + ix], uint32_t(l));
                }
        }
    };
    for (int i = 0; i < side * side; ++i) cell[i] = Cell(0u);
    each([](Cell& c, uint32_t) { ++c.y; });
    uint32_t next = first;
    for (int i = 0; i < side * side; ++i) {
        if (!cell[i].y) continue;
        if (cell[i].y > most || next + cell[i].y > room) { cell[i].y = kReachWalk; continue; }
        cell[i].x = next; next += cell[i].y; cell[i].y = 0;
    }
    each([&](Cell& c, uint32_t l) { if (c.y != kReachWalk) ref[c.x + c.y++] = l; });
    return beyond;
}

} // namespace vibe::lights
