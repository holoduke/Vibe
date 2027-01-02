#pragma once
// BARK WITH FURROWS near the eye (2027-01-02; shaders/bark_relief.glsl has the story): the switch.
#include <cstdlib>

namespace vibe::bark_relief {

constexpr int kSceneBit = 16777216;      // scene constant rm_perf.flags

inline bool on() {
    static const bool off = std::getenv("VIBE_NO_BARK_RELIEF") != nullptr;      // VIBE_NO_BARK_RELIEF=1: bark is flat under its picture, a trunk's outline smooth - the before picture
    return !off;
}

}  // namespace vibe::bark_relief
