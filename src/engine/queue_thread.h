#pragma once
// queue_thread.h - WHO MAY SUBMIT TO THE VULKAN QUEUES: the frame thread, and only it.
//
// A VkQueue is externally synchronised: two threads in vkQueueSubmit / vkQueuePresentKHR /
// vkQueueWaitIdle on the same queue at once is undefined, and what it does is rare and far from its
// cause (a lost device minutes later). The game has no lock round its queues because it needs none:
// the workers (engine/jobs.h) prepare data, and everything that records and submits runs on the
// thread that made the device. This is the check of that rule:
//
//   queue_thread::claim()        once, by the thread that makes the device (init_vulkan)
//   queue_thread::check("who")   at every submit: one_time_submit, the frame's two submits and its
//                                present, the loader's frame, the async uploads (mesh.cpp), textures,
//                                the sky, the terrain's chunks, the cars' damage
//
// A debug build (no NDEBUG) checks always and stops in assert(). The dev and ship builds check only
// with VIBE_CHECK_QUEUE_THREAD=1 in the environment (one predictable branch a submit otherwise) and
// write the first few offenders to the log file ("[queue-thread] ...") instead of stopping; the run ends
// with one line "[queue-thread-sum] wrong-thread submits: N" (report_at_end), so a clean run reads
// N = 0 and not merely "no line found". Before claim() nothing is checked: tools and unit
// tests that never claim are left alone.

#include <atomic>
#include <cassert>
#include "engine/log.h"
#include <cstdlib>
#include <thread>

namespace vibe::queue_thread {

namespace detail {
inline std::atomic<std::thread::id>& owner() { static std::atomic<std::thread::id> id{}; return id; }
inline std::atomic<int>& faults() { static std::atomic<int> n{ 0 }; return n; }
}  // namespace detail

inline void claim() { detail::owner().store(std::this_thread::get_id()); }
inline void release() { detail::owner().store(std::thread::id{}); }

// True on the claiming thread, and while nobody has claimed.
inline bool is_owner() {
    const std::thread::id o = detail::owner().load();
    return o == std::thread::id{} || o == std::this_thread::get_id();
}

inline bool enabled() {
#ifndef NDEBUG
    return true;
#else
    static const bool on = std::getenv("VIBE_CHECK_QUEUE_THREAD") != nullptr;      // VIBE_CHECK_QUEUE_THREAD=1: a queue submit from another thread than the frame thread is logged (a debug build always checks, and stops)
    return on;
#endif
}

// How many submits came from a wrong thread so far (the unit test; a test run's last log line).
inline int fault_count() { return detail::faults().load(); }

// The rule itself, without the build's switch: false - and counted - when this thread is not the owner.
inline bool check_now(const char* who) {
    if (is_owner()) return true;
    if (detail::faults().fetch_add(1) < 8)
        log::warnf("[queue-thread] %s: a Vulkan queue used from a thread that is not the frame thread", who ? who : "?");      // (the log FILE, not stderr: a test run keeps only the file. log.cpp locks: any thread may call)
    return false;
}

inline void check(const char* who) {
    if (!enabled()) return;
    const bool ok = check_now(who);
    assert(ok && "a Vulkan queue used from a thread that is not the frame thread");
    (void)ok;
}

// The run's last word when the check is on (main, before the log closes): how many submits came from a
// wrong thread. Its tag differs from the offenders' so that a search for "[queue-thread]" finds only those.
inline void report_at_end() {
    if (!enabled()) return;
    const int n = fault_count();
    if (n > 0) log::warnf("[queue-thread-sum] wrong-thread submits: %d", n);
    else log::info("[queue-thread-sum] wrong-thread submits: 0");
}

}  // namespace vibe::queue_thread
