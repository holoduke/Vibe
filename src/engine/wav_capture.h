#pragma once

#include "engine/audio_queue.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <system_error>
#include <thread>

namespace vibe {

// Optional float WAV capture. One producer (device), one writer. Only allocate
// the queue and start the thread for an explicitly requested recording.
class WavCapture {
public:
    ~WavCapture() { finish(); }

    bool start(const char* path, uint32_t channels, uint32_t rate) {
        if (file_ || closing_.load() || !channels || channels > kSamples || !rate) return false;
        channels_ = channels;
        rate_ = rate;
        file_ = std::fopen(path, "wb");
        if (!file_) return false;
        header(0);
        if (!std::ferror(file_)) {
            try {
                writer_ = std::thread(&WavCapture::drain, this);
                return true;
            } catch (const std::system_error&) {}
        }
        std::fclose(file_);
        file_ = nullptr;
        return false;
    }

    // Audio thread only. Advance even on overflow so the writer can fill the gap.
    void push(const float* pcm, uint32_t frames, uint32_t channels, uint32_t rate) {
        if (channels != channels_ || rate != rate_ ||
            !queue_.push(pcm, frames, channels, rate, double(received_) / rate_, 0))
            dropped_ += frames;
        received_ += frames;
    }

    // Stop the device before calling. The final count includes any trailing gap.
    bool finish() {
        if (file_) {
            closing_.store(true, std::memory_order_release);
            writer_.join();
            if (std::fseek(file_, 0, SEEK_SET) == 0) header(uint32_t(written_ * frame_bytes()));
            else failed_ = true;
            if (std::ferror(file_)) failed_ = true;
            if (std::fclose(file_) != 0) failed_ = true;
            file_ = nullptr;
        }
        return !failed_;
    }
    uint64_t dropped_frames() const { return dropped_; }

private:
    static constexpr uint32_t kSamples = 1024;
    AudioQueue<256, kSamples> queue_;
    std::thread writer_;
    std::atomic<bool> closing_{false};
    FILE* file_ = nullptr;
    uint32_t channels_ = 0, rate_ = 0;
    uint64_t received_ = 0, dropped_ = 0, written_ = 0;
    bool failed_ = false;

    uint32_t frame_bytes() const { return channels_ * sizeof(float); }
    void header(uint32_t data) {
        auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, file_); };
        auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, file_); };
        std::fwrite("RIFF", 1, 4, file_); u32(36u + data); std::fwrite("WAVEfmt ", 1, 8, file_);
        u32(16); u16(3); u16(uint16_t(channels_)); u32(rate_); u32(rate_ * frame_bytes());
        u16(uint16_t(frame_bytes())); u16(32);
        std::fwrite("data", 1, 4, file_); u32(data);
    }
    void write(const float* pcm, uint32_t frames) {
        // Classic RIFF sizes are 32-bit. Never wrap the header or split a frame.
        const uint64_t limit = (UINT32_MAX - 36u) / frame_bytes();
        const auto count = (std::min<uint64_t>)(frames, limit - written_);
        const auto n = std::fwrite(pcm, frame_bytes(), size_t(count), file_);
        written_ += n;
        if (n != frames) failed_ = true;
    }
    void pad_to(uint64_t frame) {
        static constexpr float silence[kSamples]{};
        while (written_ < frame && !failed_)
            write(silence, uint32_t((std::min<uint64_t>)(frame - written_, kSamples / channels_)));
    }
    void drain() {
        for (;;) {
            const bool closing = closing_.load(std::memory_order_acquire);
            if (const auto* b = queue_.front()) {
                pad_to(uint64_t(std::llround(b->time * rate_)));
                if (!failed_) write(b->samples.data(), b->frames);
                queue_.pop();
            } else if (closing) {
                pad_to(received_);
                return;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    }
};

}  // namespace vibe
