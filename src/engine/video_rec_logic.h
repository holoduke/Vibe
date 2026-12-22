#pragma once
// The movie recorder's rules, without Vulkan or ffmpeg (engine/video_rec.cpp uses them; tests/test_video_rec.cpp
// checks them):
//   - the keys: F6 starts, or continues after a pause; F7 pauses, and a second F7 (while paused) stops and saves;
//   - the clock: the recording's own time, which stands still while paused;
//   - the stamping: a captured picture is stamped with that clock, and the steady-rate video gets it as many times
//     as frames of the output rate are due by then (0 = it came too soon and is dropped, 2+ = the game was slower
//     than the video, or pictures were dropped: the last one is held). Playback speed is real time at any game fps.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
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
    // Publish in a single atomic store. A negative origin mutes a paused clock.
    double audio_origin() const { return running ? run_from - banked : -1.0; }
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

// The sound's place in the video. The game's mix comes in blocks (the audio thread, in bursts); a block whose first
// sample belongs at recording time `t` should start at sample round(t * rate). `written` samples (a sample = one
// frame of all channels) are out already. Within `tol_s` of that, the block goes on as it is (the bursts' jitter is
// not corrected: no clicks); later than that, `pad` samples of silence first (a pause's start, dropped blocks, the
// audio clock slower than real time); earlier, the block's first `skip` samples are left out (the audio clock fast).
// Video and sound are both placed by the recording clock, so a dropped video frame never moves the sound.
struct AudioFix { int64_t pad = 0; int64_t skip = 0; };
inline AudioFix audio_align(double t, int64_t block, int rate, int64_t written, double tol_s = 0.03) {
    if (t < 0.0) t = 0.0;
    const int64_t want = int64_t(std::llround(t * double(rate)));
    const int64_t d = want - written;
    const int64_t tol = int64_t(tol_s * double(rate));
    AudioFix f;
    if (d > tol) f.pad = d;
    else if (d < -tol) f.skip = -d < block ? -d : block;
    return f;
}

// Silence to add at the end so the sound lasts as long as the video (`video_frames` at `fps`).
inline int64_t audio_tail(int64_t video_frames, int fps, int rate, int64_t written) {
    const int64_t want = int64_t(std::llround(double(video_frames) / double(fps) * double(rate)));
    return want > written ? want - written : 0;
}

// Single producer (device callback), single consumer (encoder feeder).
// Preserve timestamps through a full queue. The feeder can then insert a gap
// of any length without asking the callback to manufacture silence.
template<size_t Slots, size_t Samples>
class AudioQueue {
public:
    struct Block {
        double time;
        uint32_t frames, channels, rate, session;
        std::array<float,Samples> samples;
    };

    bool push(const float* src, uint32_t frames, uint32_t channels, uint32_t rate,
              double time, uint32_t session) {
        if (!channels || channels>Samples || !rate) return false;
        const size_t per=Samples/channels;
        const size_t needed=(size_t(frames)+per-1)/per;
        size_t w=write_.load(std::memory_order_relaxed);
        if (needed>Slots-(w-read_.load(std::memory_order_acquire))) return false;
        for (size_t offset=0;offset<frames;offset+=per) {
            Block& b=data_[w++%Slots];
            b.time=time+double(offset)/rate;
            b.frames=uint32_t(std::min(per,frames-offset));
            b.channels=channels;
            b.rate=rate;
            b.session=session;
            std::copy_n(src+offset*channels,size_t(b.frames)*channels,b.samples.data());
        }
        write_.store(w,std::memory_order_release);
        return true;
    }

    // The returned block stays valid until pop(), including during a slow write.
    const Block* front() const {
        const auto r=read_.load(std::memory_order_relaxed);
        return r==write_.load(std::memory_order_acquire) ? nullptr : &data_[r%Slots];
    }
    void pop() { read_.fetch_add(1,std::memory_order_release); }
    void clear() { read_.store(write_.load(std::memory_order_acquire),std::memory_order_release); }

private:
    std::array<Block,Slots> data_;
    std::atomic<size_t> read_{0},write_{0};
};

}  // namespace vibe::video_rec
