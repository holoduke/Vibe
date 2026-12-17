#pragma once
#include <algorithm>
#include <cstdint>

namespace vibe::casing_audio {
constexpr int files = 6;
struct Voice { int sample = -1; float gain = 0.f, pitch = 1.f, cutoff = 0.f; };

struct Bank {
    // A shuffled set of short individual contacts. Keep this RNG independent
    // of ejection physics and weapon spread.
    int bag[files] = {0, 1, 2, 3, 4, 5};
    int left = files;
    uint32_t seed = 0x9656d814u;
    float since_hit = 1.f, since_any = 1.f;

    unsigned next() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    void tick(float dt) { since_hit += dt; since_any += dt; }
    Voice pick(float distance, bool pistol, bool rebound) {
        // A quiet bounce must never suppress a fresh landing in a burst.
        if (distance >= 18.f || (rebound ? since_any < .085f : since_hit < .025f)) return {};
        const bool crowded = since_any < .12f;
        since_any = 0.f;
        if (!rebound) since_hit = 0.f;

        // The last pick of a set stays in slot zero. Exclude it on refill.
        const int i = left ? int(next() % left) : 1 + int(next() % (files - 1));
        if (!left) left = files;
        std::swap(bag[i], bag[--left]);
        const float level = (rebound ? .055f : .25f) * (crowded ? .80f : 1.f);
        const float fade = std::min(1.f, (18.f - distance) / 6.f);
        const float pitch = (pistol ? 1.04f : .95f) + .08f * float(next() % 1000) / 1000.f;
        return {bag[left], level * fade / std::max(distance, 1.f), pitch,
                (rebound ? 6700.f : 10400.f) / (1.f + .035f * distance)};
    }
};
}  // namespace vibe::casing_audio
