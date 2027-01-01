#pragma once
// A PHONE IN A HAND (2027-01-01; the owner: "Look man holding phone. Super ugly": a black block on a fist, at the belly). The thing itself - a slab with round
// corners in a case of its owner's colour, its lenses, a lit screen - and how a hand has it: measured on people (docs/animation/standing.md "At a phone"), six in ten hold it
// in one hand with the little finger under its lower edge, the other three round the far edge and the thumb over the glass; 34 cm from the eyes, the elbow bent 99 degrees.
// The grips: anim/phone_grip.h.
#include "anim/phone_grip.h"
#include "engine/mesh.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::phone {

struct Model {
    struct Part { uint32_t first = 0, count = 0; };
    std::vector<Vertex> v; std::vector<uint32_t> i;
    Part shell, lenses, glass, page, marks, land, shutter;
    // a slab with round corners and a bevelled edge, its middle at c
    void slab(glm::vec3 c, float w, float h, float t, float r, float bevel, int n = 6) {
        struct Ring { float in, z; glm::vec2 nz; }; const float b = bevel;
        const Ring rings[6] = { { b, -0.5f * t, { 0.0f, -1.0f } }, { b, -0.5f * t, { 0.35f, -0.94f } }, { 0.0f, -0.5f * t + b, { 0.94f, -0.35f } }, { 0.0f, 0.5f * t - b, { 0.94f, 0.35f } }, { b, 0.5f * t, { 0.35f, 0.94f } }, { b, 0.5f * t, { 0.0f, 1.0f } } };
        const uint32_t base = uint32_t(v.size()), N = uint32_t(4 * (n + 1));
        for (const Ring& g : rings) for (int k = 0; k < 4; ++k) for (int a = 0; a <= n; ++a) {
            const float u = (float(k) + float(a) / float(n)) * 1.5707963f, cs = std::cos(u), sn = std::sin(u); const glm::vec2 mid((k == 0 || k == 3 ? 1.0f : -1.0f) * (0.5f * w - r), (k < 2 ? 1.0f : -1.0f) * (0.5f * h - r));
            v.push_back({ c + glm::vec3(mid.x + (r - g.in) * cs, mid.y + (r - g.in) * sn, g.z), glm::normalize(glm::vec3(g.nz.x * cs, g.nz.x * sn, g.nz.y)), {} });
        }
        for (uint32_t k = 1; k + 1 < N; ++k) { i.insert(i.end(), { base, base + k + 1, base + k }); const uint32_t f = base + 5 * N; i.insert(i.end(), { f, f + k, f + k + 1 }); }
        for (uint32_t g = 1; g < 4; ++g) for (uint32_t k = 0; k < N; ++k) { const uint32_t p = base + g * N + k, q = base + g * N + (k + 1) % N; i.insert(i.end(), { p, q, q + N, p, q + N, p + N }); }
    }
    Part since(uint32_t& at) { const Part p{ at, uint32_t(i.size()) - at }; at = uint32_t(i.size()); return p; }
    Model() {
        uint32_t at = 0; const float back = -0.5f * kThick, front = 0.5f * kThick;
        slab({}, kWide, kHigh, kThick, 0.0115f, 0.0016f);
        slab({ 0.0165f, 0.0540f, back - 0.0009f }, 0.034f, 0.036f, 0.0026f, 0.009f, 0.0007f, 4); shell = since(at);      // (seen from behind: the upper left corner)
        for (const glm::vec2 o : { glm::vec2(0.0245f, 0.0620f), glm::vec2(0.0245f, 0.0460f), glm::vec2(0.0090f, 0.0540f) }) slab({ o.x, o.y, back - 0.0026f }, 0.0125f, 0.0125f, 0.0016f, 0.0062f, 0.0004f, 4);
        lenses = since(at);
        slab({ 0.0f, 0.0f, front }, kWide - 0.0032f, kHigh - 0.0032f, 0.0006f, 0.0100f, 0.0002f); glass = since(at);
        slab({ 0.0f, 0.0f, front + 0.0003f }, kWide - 0.0062f, kHigh - 0.0062f, 0.0004f, 0.0085f, 0.0001f); page = since(at);
        const float z = front + 0.0006f;      // (what somebody reads: a name on top, a few messages)
        slab({ 0.0f, 0.0640f, z }, 0.040f, 0.0050f, 0.0002f, 0.0024f, 0.00005f, 2);
        struct Line { float y, h, w; bool mine; }; for (const Line l : { Line{ 0.046f, 0.016f, 0.042f, false }, Line{ 0.028f, 0.010f, 0.034f, true }, Line{ 0.008f, 0.020f, 0.046f, false }, Line{ -0.014f, 0.010f, 0.028f, true }, Line{ -0.028f, 0.010f, 0.038f, true } })
            slab({ (l.mine ? 1.0f : -1.0f) * (0.5f * (kWide - 0.0062f) - 0.0035f - 0.5f * l.w), l.y, z }, l.w, l.h, 0.0002f, 0.0035f, 0.00005f, 3);
        marks = since(at);
        slab({ -0.0165f, 0.004f, z }, 0.0325f, kHigh - 0.032f, 0.0002f, 0.0008f, 0.00005f, 2); land = since(at);      // (taking a picture, the phone on its side: the land under the sky ..)
        slab({ 0.0f, -0.0645f, z }, 0.0105f, 0.0105f, 0.0002f, 0.0052f, 0.00005f, 4); shutter = since(at);              // (.. and the knob)
    }
};
inline const Model& model() { static const Model m; return m; }

// Its case, and what is on its screen: its owner's.
inline glm::vec3 shell_of(uint32_t who) {
    constexpr glm::vec3 kShell[8] = { { 0.020f, 0.021f, 0.024f }, { 0.055f, 0.075f, 0.130f }, { 0.60f, 0.58f, 0.54f }, { 0.11f, 0.16f, 0.12f }, { 0.020f, 0.021f, 0.024f }, { 0.42f, 0.22f, 0.22f }, { 0.20f, 0.19f, 0.20f }, { 0.26f, 0.045f, 0.040f } };
    return kShell[(who * 2654435761u) >> 29];
}
inline glm::vec3 page_of(uint32_t who) { return ((who * 2246822519u) >> 30) ? glm::vec3(0.50f, 0.53f, 0.58f) : glm::vec3(0.030f, 0.036f, 0.050f); }      // (a light page, or a dark one)
inline glm::vec3 marks_of(uint32_t who) { return ((who * 2246822519u) >> 30) ? glm::vec3(0.20f, 0.36f, 0.62f) : glm::vec3(0.34f, 0.40f, 0.50f); }

}  // namespace vibe::phone
