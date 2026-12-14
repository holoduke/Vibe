#pragma once
// The movie recorder's rules, without Vulkan or ffmpeg (engine/video_rec.cpp uses them; tests/test_video_rec.cpp
// checks them):
//   - the keys: F6 starts, or continues after a pause; F7 pauses, and a second F7 (while paused) stops and saves;
//   - the clock: the recording's own time, which stands still while paused;
//   - the stamping: a captured picture is stamped with that clock, and the steady-rate video gets it as many times
//     as frames of the output rate are due by then (0 = it came too soon and is dropped, 2+ = the game was slower
//     than the video, or pictures were dropped: the last one is held). Playback speed is real time at any game fps.
#include <cmath>
#include <cstdint>

namespace vibe::video_rec {

enum class State { Idle, Recording, Paused };
enum class Act { None, Start, Pause, Resume, Stop };

// The action of this frame's key edges (pressed this frame). Both at once: F6 wins (nothing is lost by it).
inline Act on_keys(State s, bool f6, bool f7) {
    if (f6) {
        if (s == State::Idle) return Act::Start;
        if (s == State::Paused) return Act::Resume;
        return Act::None;              // (F6 while recording: already recording)
    }
    if (f7) {
        if (s == State::Recording) return Act::Pause;
        if (s == State::Paused) return Act::Stop;
    }
    return Act::None;
}

inline State after(State s, Act a) {
    switch (a) {
        case Act::Start:  return State::Recording;
        case Act::Resume: return State::Recording;
        case Act::Pause:  return State::Paused;
        case Act::Stop:   return State::Idle;
        default:          return s;
    }
}

// The recording's own clock (seconds of real time spent recording; pauses do not count).
struct Clock {
    double banked = 0.0;      // time recorded before the current run
    double run_from = 0.0;    // real time the current run started
    bool running = false;
    void start(double now)  { banked = 0.0; run_from = now; running = true; }
    void pause(double now)  { if (running) { banked += now - run_from; running = false; } }
    void resume(double now) { if (!running) { run_from = now; running = true; } }
    double at(double now) const { return banked + (running ? now - run_from : 0.0); }
};

// The supported output rates: 30 or 60 (anything else goes to the nearer one).
inline int clamp_fps(int fps) { return fps <= 45 ? 30 : 60; }

// How many video frames a picture stamped `t` seconds into the recording fills, when `written` frames are out
// already: frame k shows the time k / fps, so by t the frames 0 .. floor(t * fps) are due.
inline int64_t frames_due(double t, int fps, int64_t written) {
    if (t < 0.0) t = 0.0;
    const int64_t want = int64_t(std::floor(t * double(fps) + 1e-6)) + 1;
    return want > written ? want - written : 0;
}

}  // namespace vibe::video_rec
