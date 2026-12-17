#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <utility>
#include <vector>

namespace vibe::texstream {

// An unpublished image has only its upload as a user. Once published,
// keep it alive across the descriptor sets still in flight.
struct Retirement {
    uint64_t after_frame;
    std::shared_ptr<std::atomic<bool>> upload{};
    bool ready(uint64_t frame) const {
        return upload ? upload->load(std::memory_order_acquire) : frame >= after_frame;
    }
};

// Destroying the last future from std::async can block. Hold replaced
// reads in the same job budget until their staging can be discarded.
template<class Staged, class Discard>
void reap_reads(std::vector<std::future<Staged>>& reads, bool drain, Discard discard) {
    for (size_t i = 0; i < reads.size();) {
        if (!drain && reads[i].wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++i;
            continue;
        }
        auto staged = reads[i].get();
        discard(staged);
        if (i + 1 != reads.size()) reads[i] = std::move(reads.back());
        reads.pop_back();
    }
}

} // namespace vibe::texstream
