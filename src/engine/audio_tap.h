#pragma once
// A tap on the game's final mix (engine/audio.cpp timed_data_callback: after the limiter, as it goes to the device):
// the movie recorder (engine/video_rec.cpp) records the game's own sound with it - nothing else on the PC.
// The function runs ON THE AUDIO THREAD for every block: it must not block, allocate or lock.
#include <cstdint>

namespace vibe {

using MixTap = void (*)(const float* interleaved, uint32_t frames, uint32_t channels, uint32_t rate);
void audio_set_mix_tap(MixTap tap);   // nullptr: none

}  // namespace vibe
