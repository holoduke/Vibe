#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::impact_audio {
enum Surface { Dirt, Metal, Plastic, Stone, Wood, Concrete, Sand, Glass, Asphalt, Water,
    Flesh, Head, Vest, Panel, Ricochet, Tyre, Count };      // (somebody hit; a car's sheet metal, its tyre; a bullet that flies on)
constexpr int variants = 5;
constexpr int files = Count * variants;
constexpr const char* names[Count] = {"earth","metal","plastic","stone","wood","concrete","sand","glass","asphalt","water",
    "flesh","head","vest","panel","ricochet","tyre"};
// What somebody hit sounds like: the skull, a plate carrier over the trunk, else flesh through cloth.
inline Surface body(bool head, bool trunk, bool plated) { return head ? Head : trunk && plated ? Vest : Flesh; }
struct Voice { int sample; float gain, pitch, delay, cutoff; };

// Each surface has its own shuffle bag and cooldown. A burst of fragments
// at one point cannot crowd out a different material in the same frame.
struct Bank {
    unsigned used[Count]{}, last[Count]{};
    float wait[Count]{};
    uint32_t seed = 0x5bb5d493u;
    unsigned next() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    void tick(float dt) { for (float& t : wait) t = std::max(0.f, t - dt); }
    Voice pick(Surface m, float d, float incidence) {
        if (d >= 190.f || wait[m] > 0.f) return {-1,0,1,0,0};
        wait[m] = .022f;
        constexpr unsigned full = (1u << variants) - 1;
        if (used[m] == full) used[m] = 0;
        unsigned v = next() % variants;
        while ((used[m] & (1u << v)) || (!used[m] && last[m] == v + 1))
            v = (v + 1) % variants;
        used[m] |= 1u << v;
        last[m] = v + 1;
        constexpr float trim[Count] = {.72f,.96f,.80f,.93f,.87f,.9f,.62f,.85f,.85f,.74f,
                                           .92f,.95f,.95f,.96f,.42f,.80f};
        const float h = std::clamp(incidence, 0.f, 1.f);
        const float air = std::min(1.f, (190.f - d) / 55.f);
        const float level = trim[m] * (.68f + .32f*h) * air / (1.f + .041f*d);
        const float pitch = .95f + .08f * float(next() % 1000) / 1000.f + .055f*(1.f-h);
        return {int(m)*variants + int(v), level, pitch, d / 343.f, 17800.f / (1.f + .026f*d)};
    }
};
}
