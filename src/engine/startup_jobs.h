#pragma once
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

namespace vibe::startup {
// Startup only. Producers are independent and return CPU data. Consumers
// join their own prerequisites at the point of use on the render thread.
// Bound concurrent scratch space separately from retained asset memory.
class Queue {
    struct Work { int priority; unsigned mib; std::function<void()> run; };
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Work> pending_;
    std::vector<std::thread> workers_;
    unsigned limit_, used_ = 0;
    bool closed_ = false;
    void worker() {
        for (;;) {
            std::unique_lock lock(mutex_);
            ready_.wait(lock,[&] {
                if (pending_.empty()) return closed_;
                return pending_.front().mib <= limit_-used_;
            });
            if (pending_.empty()) return;
            auto next = std::move(pending_.front());
            pending_.pop_front();
            used_ += next.mib;
            lock.unlock();
            next.run();
            lock.lock();
            used_ -= next.mib;
            ready_.notify_all();
        }
    }
public:
    explicit Queue(unsigned count, unsigned scratch_mib=512) : limit_(std::max(1u,scratch_mib)) {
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
// Explicit lifetime: a failed device creation must also drain the CPU jobs.
inline std::unique_ptr<Queue> preparation;
} // namespace vibe::startup
