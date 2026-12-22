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

} // namespace vibe::lights
