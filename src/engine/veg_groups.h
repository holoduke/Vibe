#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace vibe::veggroups {
constexpr uint32_t width = 128;
struct Box {
    glm::vec4 lo{0}, hi{0};
    // Enclose every possible sphere in veg_cull.comp, including the 35%
    // far-tree growth and vertical stretch. Empty blocks keep lo.w == 0.
    void add(glm::vec4 base, float height, float radius, float stretch) {
        if (base.w <= 0.f) return;
        const float y = stretch > 0 ? stretch : 1.f;
        const float h = height * .5f * base.w * y;
        const float r = radius * base.w * std::max(y, 1.f) * 1.35f + .7f;
        const auto a = glm::vec3(base) + glm::vec3(0, std::min(h, 1.35f*h), 0) - r;
        const auto b = glm::vec3(base) + glm::vec3(0, std::max(h, 1.35f*h), 0) + r;
        lo = glm::vec4(lo.w ? glm::min(glm::vec3(lo), a) : a, 1);
        hi = glm::vec4(hi.w ? glm::max(glm::vec3(hi), b) : b, 1);
    }
};
static_assert(sizeof(Box) == 32);

// An async dispatch reads only this view and the bounds of its slot.
// The synchronous path also reads the changing terrain depth pyramid.
struct AsyncView {
    std::array<glm::vec4, 6> planes{};
    glm::vec4 eye_range{};
    uint32_t groups = 0;
    bool operator==(const AsyncView&) const = default;
};

struct Cache {
    std::vector<Box> boxes;
    // CPU only. Excludes rocks, bushes and garden plants.
    using TreeMask = std::array<uint32_t,width/32>;
    std::vector<TreeMask> trees;
    // Keep tree ids in a wider radius than the shelter calculation. A streamed
    // replacement can change either the old or the new end of a tree's move.
    struct Nearby {
        std::vector<uint32_t> ids;
        glm::vec2 centre{0};
        float radius = 0.f;
        void invalidate(const Box& box, const TreeMask& mask) {
            if (radius > 0.f && mask != TreeMask{} &&
                centre.x >= box.lo.x-radius && centre.x <= box.hi.x+radius &&
                centre.y >= box.lo.z-radius && centre.y <= box.hi.z+radius) radius = 0.f;
        }
    } nearby;
    std::vector<uint8_t> dirty;
    uint32_t previous_count = 0;
    void reset() { boxes.clear(); trees.clear(); dirty.clear(); nearby.radius = 0.f; previous_count = 0; }
    void mark_tree(uint32_t i) { trees[i/width][(i%width)/32] |= 1u << (i%32); }
    void touch(uint32_t slot) {
        if (slot / width < dirty.size()) dirty[slot / width] = 1;
    }
    template<class Add, class Changed> void refresh(uint32_t count, Add add, Changed changed) {
        const uint32_t n = (count + width - 1) / width;
        if (n != boxes.size()) {
            nearby.radius = 0.f;
            boxes.resize(n);
            trees.resize(n);
            dirty.assign(n, 1);
        } else if (count != previous_count && n) {
            dirty.back() = 1;
        }
        previous_count = count;
        for (uint32_t g = 0; g < n; ++g) {
            if (!dirty[g]) continue;
            Box b{};
            nearby.invalidate(boxes[g],trees[g]);
            trees[g] = {};
            for (uint32_t i = g * width; i < std::min(count, (g + 1) * width); ++i) add(b, i);
            boxes[g] = b;
            nearby.invalidate(b,trees[g]);
            dirty[g] = 0;
            changed(g);
        }
    }
    template<class Add> void refresh(uint32_t count, Add add) {
        refresh(count, add, [](uint32_t) {});
    }
};
}
