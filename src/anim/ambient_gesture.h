#pragma once

#include "anim/person_style.h"

namespace vibe::anim::ambient {

// Keep the activity selected between beats. A character arriving mid-cycle
// waits for the next beat instead of everyone starting as a crowd streams in.
struct Cue {
    Gesture gesture;
    uint32_t sequence;
};

inline Cue cue(Gesture kind, uint32_t id, double now) {
    const uint32_t seed = (id * 2654435761u) ^ (uint32_t(kind) * 2246822519u);
    const double period = (kind == Gesture::Counter ? 9.0 : kind == Gesture::BrushOff ? 17.0 : 12.0)
                        + double((seed >> 8) & 7u) * 0.65;
    const double cycle = now / period + double(seed >> 16) / 65536.0;
    const uint32_t beat = uint32_t(cycle);
    const double elapsed = (cycle - beat) * period;
    // The opening is long enough to catch even a throttled nearby pose.
    const uint32_t token = (uint32_t(kind) << 24) | (beat & 0x00ffffffu);
    return {kind, elapsed < 0.7 ? token : 0u};
}

}  // namespace vibe::anim::ambient
