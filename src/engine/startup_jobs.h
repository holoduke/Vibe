#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

namespace vibe::startup {
struct Limits {
    unsigned workers, scratch_mib;
};
// Leave space for the main thread and the driver. On a constrained
// machine a single prerequisite always makes progress, even when its
// estimate exceeds the available scratch budget. Zero RAM means unknown.
constexpr Limits capacity(unsigned cores, unsigned competing, unsigned free_mib) {
    unsigned slots = std::clamp(cores/2,1u,8u);
    slots = std::min(slots,cores > competing+1 ? cores-competing-1 : 1u);
    if (free_mib && free_mib < 2048) return {1,128};
    if (free_mib && free_mib < 4096) return {std::min(slots,2u),256};
    return {slots,512};
}

// Startup only. Producers are independent and return CPU data. Consumers
// join their own prerequisites at the point of use on the render thread.
// Bound concurrent scratch space separately from retained asset memory.
class Queue {
    struct Work { int priority; unsigned mib; std::function<void()> run; };
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Work> pending_;
    std::vector<std::thread> workers_;
    unsigned limit_, used_ = 0, running_ = 0;
    std::function<Limits()> capacity_;
    bool closed_ = false;
    // A large allocation can block the front while a worker has room for a
    // smaller job. Bound bypasses to avoid starving a large prerequisite.
    unsigned bypassed_ = 0;
    auto runnable() {
        if (pending_.empty() || !running_) return pending_.begin();
        const auto cap = capacity_ ? capacity_() : Limits{~0u,limit_};
        if (running_ >= cap.workers || used_ >= cap.scratch_mib) return pending_.end();
        auto fit = [&](const Work& w) { return w.mib <= std::min(cap.scratch_mib,limit_) - used_; };
        if (bypassed_ >= 4 && !pending_.empty() && !fit(pending_.front())) return pending_.end();
        return std::find_if(pending_.begin(), pending_.end(), fit);
    }
    void worker() {
        for (;;) {
            std::unique_lock lock(mutex_);
            auto it = pending_.end();
            ready_.wait(lock,[&] {
                if (pending_.empty()) return closed_;
                it = runnable();
                return it != pending_.end();
            });
            if (pending_.empty()) return;
            bypassed_ = it == pending_.begin() ? 0 : bypassed_ + 1;
            auto next = std::move(*it);
            pending_.erase(it);
            ++running_;
            used_ += next.mib;
            lock.unlock();
            next.run();
            lock.lock();
            --running_;
            used_ -= next.mib;
            ready_.notify_all();
        }
    }
public:
    explicit Queue(unsigned count, unsigned scratch_mib=512, std::function<Limits()> capacity={})
        : limit_(std::max(1u,scratch_mib)), capacity_(std::move(capacity)) {
        try {
            for (unsigned i=0; i<std::max(1u,count); ++i) workers_.emplace_back([this]{ worker(); });
        } catch (...) { finish(); throw; }
    }
    template<class F> auto submit(int priority, unsigned mib, F fn) {
        auto task = std::make_shared<std::packaged_task<std::invoke_result_t<F>()>>(std::move(fn));
        auto result = task->get_future();
        std::unique_lock lock(mutex_);
        if (closed_) { lock.unlock(); (*task)(); return result; }
        auto it = std::find_if(pending_.begin(),pending_.end(),[&](const Work& w){ return priority<w.priority; });
        pending_.insert(it,Work{priority,std::min(mib,limit_),[task]{ (*task)(); }});
        ready_.notify_all();
        return result;
    }
    void finish() {
        { std::lock_guard lock(mutex_); closed_ = true; }
        ready_.notify_all();
        for (auto& t : workers_) t.join();
        workers_.clear();
    }
    ~Queue() { finish(); }
};
// Render-thread publication budget shared across asset types. Process at
// least one unit periodically even when a slow GPU is limiting the frame.
struct FrameBudget {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start{};
    size_t bytes = 0, cap = 0;
    unsigned items = 0, limit = 0;
    int micros = 0;
    void begin(double previous_ms, uint64_t frame) {
        bytes = items = 0;
        const bool busy = previous_ms > 23.0;
        const bool opening = frame < 90 || previous_ms > 16.7;
        cap = (busy ? 1u : opening ? 3u : 8u) << 20;
        limit = busy ? unsigned(frame % 3 == 0) : opening ? 3 : 8;
        micros = busy ? 250 : opening ? 600 : 1300;
        start = Clock::now();
    }
    bool take(size_t estimate) {
        if (items >= limit) return false;
        if (items && (bytes + estimate > cap || Clock::now()-start >= std::chrono::microseconds(micros)))
            return false;
        ++items;
        bytes += estimate;
        return true;
    }
};
// Explicit lifetime: a failed device creation must also drain the CPU jobs.
inline std::unique_ptr<Queue> preparation;
} // namespace vibe::startup
