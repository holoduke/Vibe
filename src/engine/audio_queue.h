#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace vibe {

// Single producer (device callback), single consumer (file writer).
// Preserve timestamps through a full queue. The writer can then insert a gap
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

}  // namespace vibe
