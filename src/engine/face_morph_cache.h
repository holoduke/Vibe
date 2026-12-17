#pragma once

#include "engine/face_morph_data.h"
#include <cstddef>
#include <cstring>

namespace vibe::facemorph {

// Keep only the nearest drawable faces. The talking player's negative
// distance takes priority. Break ties deterministically across draw orders.
template<class Candidate, std::size_t N>
void consider(Candidate (&list)[N], int& count, Candidate value) {
    int pos = count;
    while (pos > 0) {
        const auto& last = list[pos - 1];
        if (last.d2 < value.d2 || (last.d2 == value.d2 && last.id <= value.id)) break;
        if (pos < int(N)) list[pos] = last;
        --pos;
    }
    if (pos == int(N)) return;
    list[pos] = value;
    if (count < int(N)) ++count;
}

// One key per physical output region in the in-flight ring. The shader
// also writes the previous position for motion, so both poses matter.
struct Region {
    int head = -1;
    float scale = 0;
    float current[kWeights]{}, previous[kWeights]{};

    bool update(int h, float s, const float (&now)[kWeights], const float (&prev)[kWeights]) {
        if (head == h && scale == s &&
            std::memcmp(current, now, sizeof(current)) == 0 &&
            std::memcmp(previous, prev, sizeof(previous)) == 0) return false;
        head = h;
        scale = s;
        std::memcpy(current, now, sizeof(current));
        std::memcpy(previous, prev, sizeof(previous));
        return true;
    }
};

} // namespace vibe::facemorph
