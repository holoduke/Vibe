#pragma once
// The table a mirror's rays read a hit's own triangle through: which vertex and index buffer an instance of the ray-traced
// scene has, how its picture lies on it, and for a person their colours. Written with the instances (render/rt.cpp), read
// by shaders/hit_surface.glsl - KEEP THE LAYOUT IN STEP (described there).
#include <glm/glm.hpp>

#include <cstdint>
#include <cstring>
#include <vector>

namespace vibe::hitgeo {

enum Kind : uint32_t { kNone = 0, kByUv = 1, kByPlace = 2, kPerson = 3 };

struct Entry {
    uint64_t vertices = 0, indices = 0;
    uint32_t kind = kNone;
    float    uv_scale = 1.0f;
    uint32_t look = 0;           // the row of the table with a person's first colour
    uint32_t pad = 0;
};
static_assert(sizeof(Entry) == 32);

constexpr uint32_t kLookRows = 6;
constexpr float    kReach = 40.0f;      // only what is this near the eye (m) has an entry: a mirror is looked into from near by

struct Table {
    std::vector<Entry>     entries;      // one for each dynamic instance, in their order
    std::vector<glm::vec4> looks;

    void clear() { entries.clear(); looks.clear(); }
    // Entry of instance `i` (counted from the first dynamic one); those between are left unknown.
    Entry& at(size_t i) {
        if (entries.size() <= i) entries.resize(i + 1);
        return entries[i];
    }
    void person(size_t i, uint64_t vertices, uint64_t indices, const glm::vec4* rows) {
        Entry& e = at(i);
        e.vertices = vertices; e.indices = indices; e.kind = kPerson;
        e.look = uint32_t(looks.size());      // (counted from the first look until `pack`)
        looks.insert(looks.end(), rows, rows + kLookRows);
    }
    // The bytes as the shader reads them. `room` rows at most: what does not fit is left out (nothing known).
    void pack(uint32_t first_instance, size_t room, std::vector<glm::uvec4>& out) {
        out.clear();
        if (room < 2) return;
        size_t n = entries.size();
        if (2 + 2 * n + looks.size() > room) { n = 0; }
        out.resize(2 + 2 * n + (n ? looks.size() : 0), glm::uvec4(0u));
        out[0] = glm::uvec4(first_instance, uint32_t(n), 0u, 0u);
        if (!n) return;
        const uint32_t base = uint32_t(2 + 2 * n);
        for (Entry& e : entries) if (e.kind == kPerson) e.look += base;
        std::memcpy(&out[2], entries.data(), n * sizeof(Entry));
        if (!looks.empty()) std::memcpy(&out[base], looks.data(), looks.size() * sizeof(glm::vec4));
    }
};

inline uint64_t g_address = 0;           // of the buffer on the GPU (0: none) - the shaders get it with the ray scene

}  // namespace vibe::hitgeo
