#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

namespace vibe::render {

// A slot may be removed and re-used several times before a frame is
// recorded. Copy its final CPU value once. Adjacent runs can share a copy,
// but two edits at opposite ends of the pool must stay separate.
class InstanceChanges {
    std::vector<uint64_t> words_;
    uint32_t first_ = UINT32_MAX;
    uint32_t end_ = 0;
public:
    bool empty() const { return end_ == 0; }
    void mark(uint32_t index) {
        const auto w = index / 64;
        if (w >= words_.size()) words_.resize(w + 1);
        words_[w] |= uint64_t(1) << (index % 64);
        first_ = std::min(first_, w);
        end_ = std::max(end_, w + 1);
    }
    void reset() {
        words_.clear();
        first_ = UINT32_MAX;
        end_ = 0;
    }
    template<class Write>
    void drain(uint32_t limit, Write write) {
        if (!end_) return;
        uint32_t begin = 0, end = 0;
        for (auto w = first_; w < end_; ++w) {
            uint64_t bits = words_[w];
            words_[w] = 0;
            while (bits) {
                const uint32_t bit = std::countr_zero(bits);
                const uint32_t start = w * 64 + bit;
                if (start >= limit) break;
                const uint32_t count = std::countr_one(bits >> bit);
                // Bridge at most 256 bytes of unchanged 32-byte records.
                if (end && start - end > 8) {
                    write(begin, end - begin);
                    end = 0;
                }
                if (!end) begin = start;
                end = std::min(start + count, limit);
                bits = bit + count == 64 ? 0 : bits & (~uint64_t(0) << (bit + count));
            }
        }
        if (end) write(begin, end - begin);
        first_ = UINT32_MAX;
        end_ = 0;
    }
};

// Fixed pages keep previously staged regions valid when a busy streaming
// frame outgrows its first allocation. The slot fence protects their reuse.
constexpr uint64_t upload_page_bytes = 2 * 1024 * 1024;
template<class Copy>
inline void stage_chunks(uint64_t& used, uint64_t bytes, Copy copy) {
    if (!bytes) return;
    used = (used + 15) & ~uint64_t(15);
    uint64_t done = 0;
    while (done < bytes) {
        const auto offset = used % upload_page_bytes;
        const auto n = std::min(bytes - done, upload_page_bytes - offset);
        copy(used / upload_page_bytes, offset, done, n);
        used += n;
        done += n;
    }
}

} // namespace vibe::render
