#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <unordered_map>

namespace vibe {

// Writes and exact queries run under the upload mutex. Most TLAS entries
// refer to long-finished uploads. Rule them out without taking that mutex.
// A bucket counts distinct handles, including colliding ones. Repeated
// submissions of the same handle stay pending until the last fence retires.
class PendingHandles {
    std::unordered_map<uint64_t, uint32_t> refs_;
    std::array<std::atomic<uint32_t>, 4096> buckets_{};
    static uint32_t bucket(uint64_t h) { return uint32_t((h * 0x9e3779b97f4a7c15ULL) >> 52); }
public:
    void insert(uint64_t h) {
        if (++refs_[h] == 1) buckets_[bucket(h)].fetch_add(1, std::memory_order_release);
    }
    void erase(uint64_t h) {
        const auto it = refs_.find(h);
        if (it != refs_.end() && --it->second == 0) {
            refs_.erase(it);
            buckets_[bucket(h)].fetch_sub(1, std::memory_order_release);
        }
    }
    bool maybe_pending(uint64_t h) const {
        return buckets_[bucket(h)].load(std::memory_order_acquire) != 0;
    }
    bool count(uint64_t h) const { return refs_.count(h) != 0; }
    size_t size() const { return refs_.size(); }
};

} // namespace vibe
