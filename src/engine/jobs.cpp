#include "engine/frame_jobs.h"
#include "engine/log.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstdint>
#include <immintrin.h>
#include <deque>
#include <exception>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace jobs {

namespace {

struct Job {
    std::function<void()> fn;
    Group*                group = nullptr;
};

// One queue per kind of work: a frame worker never takes a long job, a long worker never a frame job.
struct Lane {
    std::mutex               mutex;
    std::condition_variable  cv;
    std::deque<Job>          queue;
    // A waiter that found no work only needs another scan after a submission.
    std::atomic<uint64_t>    submitted{0};
    std::vector<std::thread> workers;
};

Lane       g_frame, g_long;
std::mutex g_state;                 // init / shutdown
bool       g_stop = false;
bool       g_started = false;

// The streaming slots (jobs::Background).
std::mutex              g_bg_mutex;
std::condition_variable g_bg_cv[2];
int                     g_bg_waiting[2]{};
int                     g_bg_slots = 4, g_bg_usual = 4;
int                     g_bg_running = 0;
int                     g_bg_peak = 0;

// VIBE_LOG_JOBS=1: how much of the machine the frame uses - what the workers, the long jobs and the streaming bodies ran for, and how long the
// threads that wait for frame jobs stood idle (report(), once every 300 frames). Off, a job costs nothing more.
const bool            g_count_on = std::getenv("VIBE_LOG_JOBS") != nullptr;      // VIBE_LOG_JOBS=1: every 300 frames how long the frame's workers, long jobs and streaming ran per frame, and how long the frame waited for them
std::atomic<uint64_t> g_ran_ns[3]{}, g_idle_ns{0}, g_jobs_run{0};
struct Count {
    std::atomic<uint64_t>* to;
    std::chrono::steady_clock::time_point t0;
    explicit Count(std::atomic<uint64_t>& t) : to(g_count_on ? &t : nullptr) { if (to) t0 = std::chrono::steady_clock::now(); }
    ~Count() { if (to) to->fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()), std::memory_order_relaxed); }
};

// A job that throws is logged and counted as done: on a worker the exception used to end the
// process (std::terminate, nothing in the log); on the main thread (helping in wait) `pending`
// was never counted down and the next wait on that group spun for ever.
void execute(Job& j) {
    try {
        j.fn();
    } catch (const std::exception& e) {
        vibe::log::errorf("[jobs] a job threw: %s", e.what());
    } catch (...) {
        vibe::log::errorf("[jobs] a job threw (not a std::exception)");
    }
    j.group->pending.fetch_sub(1, std::memory_order_acq_rel);
}

// A queued frame job of THIS group (the helping thread takes no other).
bool try_pop_own(Group& g, Job& out, uint64_t& missed) {
    if (missed == g_frame.submitted.load(std::memory_order_acquire)) return false;
    std::lock_guard<std::mutex> lk(g_frame.mutex);
    for (auto it = g_frame.queue.begin(); it != g_frame.queue.end(); ++it)
        if (it->group == &g) {
            out = std::move(*it);
            g_frame.queue.erase(it);
            return true;
        }
    missed = g_frame.submitted.load(std::memory_order_relaxed);
    return false;
}

void worker_loop(Lane* lane, bool low) {
    std::optional<LowPriority> lp;
    if (low) lp.emplace();
    // A FRAME WORKER RUNS ABOVE NORMAL PRIORITY (2026-12-10): the frame thread waits for its jobs, so a worker that
    // another program's threads keep off its core (a compiler on every core) holds the whole frame up for as long as
    // Windows leaves it waiting - the people's animation, 8 jobs a batch, took 12 - 90 ms a frame in a crowd while
    // builds ran. A frame worker only ever runs short jobs and sleeps between them, so it takes nothing from anybody.
    // VIBE_JOBS_NORMAL_PRIORITY=1: at normal priority, as before (to compare).
#ifdef _WIN32
    static const bool normal = std::getenv("VIBE_JOBS_NORMAL_PRIORITY") != nullptr;      // VIBE_JOBS_NORMAL_PRIORITY=1: the frame's job workers at normal priority, as before 2026-12-10 (to compare)
    if (!low && !normal) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> lk(lane->mutex);
            lane->cv.wait(lk, [lane] { return g_stop || !lane->queue.empty(); });
            if (lane->queue.empty()) break;   // stop requested and drained
            j = std::move(lane->queue.front());
            lane->queue.pop_front();
        }
        if (g_count_on && !low) g_jobs_run.fetch_add(1, std::memory_order_relaxed);
        Count ran(g_ran_ns[low ? 1 : 0]);
        execute(j);
    }
}

void push(Lane& lane, Group& g, std::function<void()>&& fn) {
    if (lane.workers.empty()) {             // pool not running: do it now
        g.pending.fetch_add(1, std::memory_order_acq_rel);
        Job j{ std::move(fn), &g };
        execute(j);
        return;
    }
    {
        std::lock_guard<std::mutex> lk(lane.mutex);
        lane.queue.push_back(Job{ std::move(fn), &g });
        g.pending.fetch_add(1, std::memory_order_acq_rel);
        lane.submitted.fetch_add(1, std::memory_order_release);
    }
    lane.cv.notify_one();
}

// Queue publication and wakeups belong to the lane. The range partition
// below only determines how many helpers to request and what they run.
void enqueue_helpers(Group& group, int helpers, const std::function<void()>& run_ranges) {
    {
        std::lock_guard<std::mutex> lk(g_frame.mutex);
        // Publish the whole batch together. Nothing can consume a partial
        // batch or keep a reference to this stack if allocation fails.
        const auto before = g_frame.queue.size();
        try {
            for (int i = 0; i < helpers; ++i)
                g_frame.queue.push_back(Job{ run_ranges, &group });
        } catch (...) {
            while (g_frame.queue.size() > before) g_frame.queue.pop_back();
            throw;
        }
        group.pending.store(helpers, std::memory_order_relaxed);
        g_frame.submitted.fetch_add(1, std::memory_order_release);
    }
    if (helpers == worker_count()) g_frame.cv.notify_all();
    else for (int i = 0; i < helpers; ++i) g_frame.cv.notify_one();
}

}  // namespace

void init() {
    std::lock_guard<std::mutex> lk(g_state);
    if (g_started) return;
    g_started = true;
    g_stop = false;
    // Leave the main thread and one core for the driver / audio / OS; more
    // than 6 workers does not pay for jobs this small.
    const int hc = static_cast<int>(std::thread::hardware_concurrency());
    const int n = std::clamp(hc - 2, 1, 6);
    g_frame.workers.reserve(n);
    for (int i = 0; i < n; ++i) g_frame.workers.emplace_back(worker_loop, &g_frame, false);
    // Long jobs are rare and do not wait for each other's result: two threads.
    const int nl = hc >= 8 ? 2 : 1;
    g_long.workers.reserve(nl);
    for (int i = 0; i < nl; ++i) g_long.workers.emplace_back(worker_loop, &g_long, true);
    // Streaming bodies at once: three eighths of the machine, 2 .. 6 (each may use several threads of its own).
    {
        std::lock_guard<std::mutex> bl(g_bg_mutex);
        g_bg_slots = g_bg_usual = std::clamp(3 * hc / 8, 2, 6);      // (six of sixteen: a quarter brought in 113 files in 1.4 s instead of 2.2 s, no frame longer for it - 2026-12-30)
    }
}

void shutdown() {
    {
        std::lock_guard<std::mutex> lk(g_state);
        if (!g_started) return;
    }
    {   // (the flag is read under each lane's mutex)
        std::scoped_lock lk(g_frame.mutex, g_long.mutex);
        g_stop = true;
    }
    g_frame.cv.notify_all();
    g_long.cv.notify_all();
    for (auto& t : g_frame.workers) t.join();
    for (auto& t : g_long.workers) t.join();
    g_frame.workers.clear();
    g_long.workers.clear();
    std::lock_guard<std::mutex> lk(g_state);
    g_started = false;
}

int worker_count() { return static_cast<int>(g_frame.workers.size()); }
int long_worker_count() { return static_cast<int>(g_long.workers.size()); }
void background_rush(bool on) {
    static bool now = false;      // (the main thread only)
    if (on == now) return;
    now = on;
    {
        std::lock_guard<std::mutex> lk(g_bg_mutex);
        g_bg_slots = on ? 2 * g_bg_usual : g_bg_usual;
    }
    for (auto& cv : g_bg_cv) cv.notify_all();
}
int background_slots() { std::lock_guard<std::mutex> lk(g_bg_mutex); return g_bg_slots; }
int background_running() { std::lock_guard<std::mutex> lk(g_bg_mutex); return g_bg_running; }
int background_peak() { std::lock_guard<std::mutex> lk(g_bg_mutex); return g_bg_peak; }

void run(Group& g, std::function<void()> fn) { push(g_frame, g, std::move(fn)); }
void run_long(Group& g, std::function<void()> fn) { push(g_long, g, std::move(fn)); }

void wait(Group& g) {
    // Help with the group's own queued jobs instead of sleeping; once none is queued the rest are already on
    // workers, and frame jobs finish within microseconds - so the waiting thread KEEPS ITS CORE (2026-12-10): it
    // spins (pause) for up to 2 ms since it last had something to do before it gives the core away. It used to
    // yield after 64 empty turns, a few hundred nanoseconds: on a machine whose cores are all taken (a build
    // beside the game) the yield hands the frame thread's core to another program for a whole time slice, and the
    // sleep after it lasts to the next timer tick - the people's animation (a batch of 8 on the workers, 1 ms of
    // work a frame in all) took 10 - 50 ms a frame in a crowd, every recording section the same way.
    // A long job (shutdown waits for one) is slept on, as before. VIBE_JOBS_OLD_WAIT=1: the old wait (to compare).
    Count idle_time(g_idle_ns);      // (less what it ran itself, below)
    static const bool old_wait = std::getenv("VIBE_JOBS_OLD_WAIT") != nullptr;      // VIBE_JOBS_OLD_WAIT=1: a thread that waits for its frame jobs yields after 64 turns, as before 2026-12-10 (to compare)
    if (!g.busy()) return;
    uint64_t missed = UINT64_MAX;
    int spins = 0;
    auto idle_since = std::chrono::steady_clock::now();
    while (g.busy()) {
        Job j;
        if (try_pop_own(g, j, missed)) {
            execute(j); spins = 0;
            const auto now = std::chrono::steady_clock::now();
            if (g_count_on) g_idle_ns.fetch_sub(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now - idle_since).count()), std::memory_order_relaxed);
            idle_since = now;
            continue;
        }
        if (old_wait) {
            if (++spins < 64) { /* spin */ }
            else if (spins < 4096) std::this_thread::yield();
            else std::this_thread::sleep_for(std::chrono::microseconds(200));
            continue;
        }
        const auto idle = std::chrono::steady_clock::now() - idle_since;
        if (idle < std::chrono::milliseconds(2)) { for (int k = 0; k < 16 && g.busy(); ++k) _mm_pause(); }
        else if (idle < std::chrono::milliseconds(20)) std::this_thread::yield();
        else std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
}

void parallel_for(int count, int grain, const std::function<void(int, int)>& fn) {
    if (count <= 0) return;
    grain = std::max(grain, 1);
    const int participants = worker_count() + 1;
    const int available = count / grain;
    if (available < 2 || participants == 1) { fn(0, count); return; }

    // Bound queue traffic by the pool size. For an uneven workload (poses,
    // ground samples) a runner can claim more ranges while another is busy.
    const int helpers = std::min(available, participants) - 1;
    const int ranges = std::min(available, participants * 4);
    const int width = count / ranges, extra = count % ranges;
    std::atomic<int> next{1};  // reserve the first range for the caller
    auto drain = [&] {
        for (;;) {
            const int i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= ranges) return;
            const int b = i * width + std::min(i, extra);
            fn(b, b + width + (i < extra));
        }
    };

    FrameJobs batch;
    enqueue_helpers(batch.group, helpers, [&drain] { drain(); });
    fn(0, width + (extra != 0));
    drain();
    // batch joins before drain and the range cursor leave scope.
}

LowPriority::LowPriority() {
#ifdef _WIN32
    // (VIBE_NO_LOW_PRIORITY=1: the loaders at normal priority, as before 2026-12-01 - to compare)
    static const bool off = std::getenv("VIBE_NO_LOW_PRIORITY") != nullptr;
    if (off) return;
    const HANDLE t = GetCurrentThread();
    old_ = GetThreadPriority(t);
    if (old_ != THREAD_PRIORITY_ERROR_RETURN && old_ > THREAD_PRIORITY_BELOW_NORMAL)
        set_ = SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL) != 0;
#endif
}

LowPriority::~LowPriority() {
#ifdef _WIN32
    if (set_) SetThreadPriority(GetCurrentThread(), old_);
#endif
}

bool thread_is_low() {
#ifdef _WIN32
    const int p = GetThreadPriority(GetCurrentThread());
    return p != THREAD_PRIORITY_ERROR_RETURN && p < THREAD_PRIORITY_NORMAL;
#else
    return false;
#endif
}

void end_frame() {
    if (!g_count_on) return;
    static int frames = 0;
    static auto t0 = std::chrono::steady_clock::now();
    static double cpu0 = 0.0, own0 = 0.0;
    if (++frames < 300) return;
    const double wall = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    double cpu = 0.0, own = 0.0;
#ifdef _WIN32
    const auto ms = [](const FILETIME& a, const FILETIME& b) { return 1e-4 * (double(uint64_t(a.dwHighDateTime) << 32 | a.dwLowDateTime) + double(uint64_t(b.dwHighDateTime) << 32 | b.dwLowDateTime)); };
    FILETIME c, e, k, u;
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) cpu = ms(k, u);
    if (GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) own = ms(k, u);
#endif
    const auto take = [&](std::atomic<uint64_t>& v) { return double(v.exchange(0, std::memory_order_relaxed)) * 1e-6 / frames; };
    const double fr = take(g_ran_ns[0]), lo = take(g_ran_ns[1]), bg = take(g_ran_ns[2]), idle = take(g_idle_ns);
    vibe::log::infof("[jobs] ms a frame of %.2f: the frame's thread %.2f, frame jobs %.2f on %d workers (%.0f jobs; the frame stood waiting for them %.2f), long jobs %.2f, streaming %.2f; the whole game %.2f cores of %d",
                     wall / frames, (own - own0) / frames, fr, worker_count(), double(g_jobs_run.exchange(0)) / frames, idle, lo, bg, (cpu - cpu0) / wall, int(std::thread::hardware_concurrency()));
    t0 = std::chrono::steady_clock::now(); cpu0 = cpu; own0 = own; frames = 0;
}

int background_waiting(Background::Priority priority) {
    std::lock_guard<std::mutex> lk(g_bg_mutex);
    return g_bg_waiting[priority];
}

Background::Background(Priority priority) {
    std::unique_lock<std::mutex> lk(g_bg_mutex);
    ++g_bg_waiting[priority];
    g_bg_cv[priority].wait(lk, [priority] {
        return g_bg_running < g_bg_slots && (priority == Nearby || !g_bg_waiting[Nearby]);
    });
    --g_bg_waiting[priority];
    ++g_bg_running;
    g_bg_peak = std::max(g_bg_peak, g_bg_running);
    if (g_count_on) t0_ = std::chrono::steady_clock::now();
}

Background::~Background() {
    if (g_count_on) g_ran_ns[2].fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0_).count()), std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(g_bg_mutex);
    --g_bg_running;
    g_bg_cv[g_bg_waiting[Nearby] ? Nearby : Normal].notify_one();
}

}  // namespace jobs
