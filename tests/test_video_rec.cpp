// The movie recorder's rules (engine/video_rec_logic.h): F6 / F7 transitions, the clock that stands still while
// paused, and the stamping that keeps the video's speed real at any game frame rate.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/video_rec_logic.h"
#include "engine/audio_queue.h"

#include <cmath>
#include <cstdlib>

using namespace vibe::video_rec;
using vibe::AudioQueue;

TEST_CASE("video rec: F6 starts and continues, F7 pauses then saves", "[video_rec]") {
    State s = State::Idle;
    CHECK(on_keys(s, false, true) == Act::None);          // F7 with nothing recorded: nothing
    CHECK(on_keys(s, false, false) == Act::None);
    REQUIRE(on_keys(s, true, false) == Act::Start);
    s = after(s, Act::Start);
    CHECK(s == State::Recording);
    CHECK(on_keys(s, true, false) == Act::None);          // F6 again: still recording
    REQUIRE(on_keys(s, false, true) == Act::Pause);
    s = after(s, Act::Pause);
    CHECK(s == State::Paused);
    REQUIRE(on_keys(s, true, false) == Act::Resume);
    CHECK(after(s, Act::Resume) == State::Recording);
    REQUIRE(on_keys(s, false, true) == Act::Stop);        // F7 while paused: save
    s = after(s, Act::Stop);
    CHECK(s == State::Idle);
    // both keys in one frame: F6 wins
    CHECK(on_keys(State::Paused, true, true) == Act::Resume);
    CHECK(on_keys(State::Idle, true, true) == Act::Start);
    CHECK(on_keys(State::Recording, true, true) == Act::None);
}

TEST_CASE("video rec: the clock stands still while paused", "[video_rec]") {
    Clock c;
    c.start(100.0);
    CHECK(c.audio_origin() == 100.0);
    CHECK(c.at(102.5) == Catch::Approx(2.5));
    c.pause(103.0);
    CHECK(c.audio_origin() < 0.0);
    CHECK(c.at(110.0) == Catch::Approx(3.0));
    c.pause(111.0);                                        // (twice: no change)
    CHECK(c.at(111.0) == Catch::Approx(3.0));
    c.resume(120.0);
    CHECK(121.0 - c.audio_origin() == Catch::Approx(c.at(121.0)));
    CHECK(c.at(121.0) == Catch::Approx(4.0));
    c.resume(122.0);                                       // (already running: no change)
    CHECK(c.at(122.0) == Catch::Approx(5.0));
    c.start(200.0);                                        // a new recording starts at 0
    CHECK(c.at(200.0) == Catch::Approx(0.0));
}

TEST_CASE("video rec: the output rate is 30 or 60", "[video_rec]") {
    CHECK(clamp_fps(30) == 30);
    CHECK(clamp_fps(60) == 60);
    CHECK(clamp_fps(24) == 30);
    CHECK(clamp_fps(50) == 60);
    CHECK(clamp_fps(0) == 30);
    CHECK(clamp_fps(144) == 60);
}

namespace {
// Pictures every `game_dt` s for `secs` s into a `fps` video: the video frames written.
int64_t run(double game_dt, double secs, int fps, int64_t* dropped = nullptr) {
    int64_t written = 0, drop = 0;
    for (double t = 0.0; t < secs - 1e-9; t += game_dt) {
        const int64_t n = frames_due(t, fps, written);
        if (n == 0) ++drop;
        written += n;
    }
    if (dropped) *dropped = drop;
    return written;
}
}  // namespace

TEST_CASE("video rec: stamping keeps playback at real speed at any game fps", "[video_rec]") {
    CHECK(frames_due(0.0, 60, 0) == 1);                    // the first picture is frame 0
    CHECK(frames_due(0.0, 60, 1) == 0);
    CHECK(frames_due(1.0 / 60.0, 60, 1) == 1);
    CHECK(frames_due(0.1, 30, 1) == 3);                    // a slow frame is held: frames 1..3
    CHECK(frames_due(-1.0, 30, 0) == 1);
    // 5 s of game at different frame rates: always 5 s of video (one frame of rounding)
    for (double game_fps : { 24.0, 45.0, 60.0, 90.0, 144.0, 240.0 }) {
        for (int fps : { 30, 60 }) {
            const int64_t w = run(1.0 / game_fps, 5.0, fps);
            CHECK(double(w) >= 5.0 * fps - double(fps) / game_fps - 1.0);   // (the last game frame's stretch is filled by the next picture)
            CHECK(w <= int64_t(5 * fps) + 1);
        }
    }
    // a faster game than the video: the extra pictures are dropped, none repeated
    int64_t dropped = 0;
    const int64_t w = run(1.0 / 120.0, 2.0, 60, &dropped);
    CHECK(w == 120);
    CHECK(dropped == 120);
}

TEST_CASE("video rec: a pause leaves no gap and no frozen stretch", "[video_rec]") {
    // 1 s recording at 60 game fps, 3 s paused (no pictures), 1 s more: 2 s of video.
    Clock c;
    int64_t written = 0;
    c.start(0.0);
    for (double t = 0.0; t < 1.0 - 1e-9; t += 1.0 / 60.0) written += frames_due(c.at(t), 30, written);
    c.pause(1.0);
    c.resume(4.0);
    int64_t first_after = -1;
    for (double t = 4.0; t < 5.0 - 1e-9; t += 1.0 / 60.0) {
        const int64_t n = frames_due(c.at(t), 30, written);
        if (first_after < 0) first_after = n;
        written += n;
    }
    CHECK(first_after <= 1);                                // (not 3 s of the paused picture)
    CHECK(written >= 59);
    CHECK(written <= 61);
}

namespace {
// The audio thread's blocks (`block` samples each, every block/rate s of the SOUND CARD's clock - `clock_scale` of
// real time - delivered with up to `jitter_s` of jitter) through audio_align.
struct AudioRun { int64_t written = 0; int64_t pads = 0, skips = 0; };
AudioRun play_audio(double secs, int rate, int block, double clock_scale, double jitter_s) {
    AudioRun r;
    uint32_t seed = 12345;
    for (double t = 0.0; t < secs; t += double(block) / rate * clock_scale) {
        seed = seed * 1664525u + 1013904223u;
        const double j = (double(seed >> 8) / double(1u << 24) - 0.5) * 2.0 * jitter_s;   // (bursty delivery)
        const AudioFix f = audio_align(t + j, block, rate, r.written);
        r.written += f.pad + (block - f.skip);
        if (f.pad) ++r.pads;
        if (f.skip) ++r.skips;
    }
    return r;
}
}  // namespace

TEST_CASE("video rec: the sound is placed by the recording clock", "[video_rec]") {
    {   // on time, bursty by +-8 ms: nothing is added or cut (no clicks), and it lasts as long as the clock
        const AudioRun r = play_audio(60.0, 48000, 480, 1.0, 0.008);
        CHECK(r.pads == 0);
        CHECK(r.skips == 0);
        CHECK(std::llabs(r.written - 60 * 48000) <= 960);
    }
    {   // the first block 0.5 s into the recording (a hitch): silence first
        const AudioFix f = audio_align(0.5, 480, 48000, 0);
        CHECK(f.pad == 24000);
        CHECK(f.skip == 0);
    }
    {   // blocks ahead of the clock: their heads are cut, never more than the block
        const AudioFix f = audio_align(1.0, 480, 48000, 48000 + 4800);
        CHECK(f.skip == 480);
        const AudioFix g = audio_align(1.0, 4800, 48000, 48000 + 2400);
        CHECK(g.skip == 2400);
    }
    // the sound card's clock 0.1 % slow or fast against real time, 10 minutes: the sound stays on the clock
    for (double scale : { 0.999, 1.001 }) {
        const double secs = 600.0;
        const AudioRun r = play_audio(secs, 48000, 480, scale, 0.004);
        CHECK(std::abs(double(r.written) / 48000.0 - secs) < 0.04);
        CHECK(r.pads + r.skips > 0);
    }
}

TEST_CASE("video rec: the sound is padded to the video's length", "[video_rec]") {
    CHECK(audio_tail(3600, 60, 48000, int64_t(48000) * 59) == 48000);
    CHECK(audio_tail(3600, 60, 48000, int64_t(48000) * 60) == 0);
    CHECK(audio_tail(3600, 60, 48000, int64_t(48000) * 61) == 0);       // (longer: left as it is - a block at most)
    CHECK(audio_tail(900, 30, 44100, 0) == int64_t(30) * 44100);
}

TEST_CASE("video rec: multichannel blocks wrap and a full queue drops whole callbacks", "[video_rec]") {
    AudioQueue<3,8> q;
    const float samples[]={1,2,3,4,5,6,7,8,9,10,11,12};
    REQUIRE(q.front()==nullptr);
    REQUIRE(q.push(samples,4,3,48000,1.5,7));
    const auto* first=q.front();
    REQUIRE(first);
    CHECK(first->channels==3);
    CHECK(first->session==7);
    CHECK(first->frames==2);
    CHECK(first->samples[5]==6);
    // Neither a partial packet nor overwriting a packet the feeder is writing.
    CHECK_FALSE(q.push(samples,4,3,48000,2.0,7));
    CHECK(first->samples[0]==1);
    q.pop();
    REQUIRE(q.push(samples,6,2,48000,2.1,7));
    REQUIRE(q.front());
    CHECK(q.front()->time==Catch::Approx(1.5+2.0/48000));
    CHECK(q.front()->samples[0]==7);
    q.pop();
    REQUIRE(q.front());
    CHECK(q.front()->frames==4);
    q.pop();
    REQUIRE(q.front());
    CHECK(q.front()->samples[0]==9);
    CHECK(q.front()->frames==2);
    q.pop();
    CHECK_FALSE(q.front());
}

TEST_CASE("video rec: a stall longer than the sound queue keeps the next block on time", "[video_rec]") {
    AudioQueue<1,4> q;
    const float samples[]={.1f,.2f,.3f,.4f};
    REQUIRE(q.push(samples,2,2,48000,0.,1));
    CHECK_FALSE(q.push(samples,2,2,48000,.5,1));
    q.pop();
    REQUIRE(q.push(samples,2,2,48000,15.,1));
    const auto* b=q.front();
    REQUIRE(b);
    const auto fix=audio_align(b->time,b->frames,b->rate,2);
    CHECK(fix.pad==15*48000-2);
    CHECK(fix.skip==0);
    q.clear();
    CHECK_FALSE(q.front());
    REQUIRE(q.push(samples,2,2,48000,0.,2));
    CHECK(q.front()->session==2);
    CHECK(q.front()->time==0.);
}
