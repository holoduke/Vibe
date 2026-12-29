// macOS only: no film decoder yet (engine/video_play.cpp reads films through Windows' Media Foundation). The screens on
// the towers take this as "no decoder" and stay without a film (vk_engine/places/live_screens.cpp).
#include "engine/video_play.h"

namespace vibe::video_play {
struct Reader::Impl {};
Reader::~Reader() = default;
std::unique_ptr<Reader> Reader::open(const std::string&, std::string* err) {
    if (err) *err = "no film decoder on macOS yet";
    return nullptr;
}
bool Reader::next(uint8_t*) { return false; }
Mean mean_of(const Layout&, const uint8_t*) { return {}; }      // (never reached: no frame is ever read)
}  // namespace vibe::video_play
