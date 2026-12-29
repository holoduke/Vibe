#pragma once
// A FILM READ FRAME BY FRAME (2026-12-29; for the screens on the towers of Highmill, vk_engine/places/live_screens.cpp): an .mp4 (H.264)
// decoded by Windows itself (Media Foundation, on the processor), round and round. No Vulkan and no engine types: tests/test_video_play.cpp.
//   std::string err;
//   auto r = video_play::Reader::open("assets/.../dragon.mp4", &err);      // (nullptr: no such file, no decoder in this Windows)
//   while (..) r->next(bytes);                                             // (one frame with its smaller levels: Layout)
// A frame is two planes, as the film has them: the brightness (one byte a pixel) and the colour (two bytes, half the size either way). Both come
// with their whole chain of smaller levels, so that the card has nothing to work out: one copy a frame.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vibe::video_play {

constexpr int kMostSide = 2048;             // (a film larger than this either way is refused)

// Where everything lies in a frame's bytes. Plane 0: brightness, 1 byte. Plane 1: colour, 2 bytes, half the size.
struct Layout {
    struct Level { size_t at = 0; int w = 0, h = 0; };
    std::vector<Level> plane[2];
    size_t bytes = 0;
    Layout() = default;
    Layout(int w, int h);                   // (w, h even)
};
// The levels under the largest one, each half the one above (a box of four).
void fill_levels(const Layout& l, uint8_t* frame);
// What the frame gives off on the whole: linear red, green, blue, 0 .. 1.
struct Mean { float r = 0, g = 0, b = 0; };
Mean mean_of(const Layout& l, const uint8_t* frame);

class Reader {
public:
    static std::unique_ptr<Reader> open(const std::string& path, std::string* err);
    ~Reader();
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    int    width() const { return w_; }
    int    height() const { return h_; }
    double fps() const { return fps_; }
    const Layout& layout() const { return layout_; }
    // The next frame, with its levels, into layout().bytes bytes; after the last one the first. False: the film cannot be read on.
    // All calls from the thread that opened it.
    bool next(uint8_t* frame);
    int  rounds() const { return rounds_; }      // (how often it began again)
private:
    Reader() = default;
    struct Impl;
    std::unique_ptr<Impl> m_;
    int w_ = 0, h_ = 0, rounds_ = 0;
    double fps_ = 24.0;
    Layout layout_;
};

}  // namespace vibe::video_play
