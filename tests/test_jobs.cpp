#include "engine/jobs.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>

// The rules of engine/jobs.h, each one a hitch or a stall when it is broken.

namespace {
// (the workers are joined before the test ends: a thread still running at exit ends the process)
struct Pool { Pool() { jobs::init(); } ~Pool() { jobs::shutdown(); } };
}  // namespace

TEST_CASE("jobs: a waiting thread helps with its own group only", "[jobs]") {
    Pool pool;
    REQUIRE(jobs::worker_count() >= 1);
    // every frame worker is held up, so whatever is queued now stays queued
    std::atomic<bool> release{false};
    std::atomic<int> held{0};
    jobs::Group hold;
    for (int i = 0; i < jobs::worker_count(); ++i)
        jobs::run(hold, [&] { ++held; while (!release.load()) std::this_thread::yield(); });
    while (held.load() < jobs::worker_count()) std::this_thread::yield();

    const std::thread::id me = std::this_thread::get_id();
    std::atomic<bool> foreign_ran{false}, foreign_on_me{false};
    jobs::Group foreign, own;
    jobs::run(foreign, [&] { foreign_on_me = std::this_thread::get_id() == me; foreign_ran = true; });   // queued FIRST
    int own_done = 0;
    for (int i = 0; i < 3; ++i) jobs::run(own, [&] { ++own_done; });

    jobs::wait(own);                       // the workers are held: this thread ran all three itself ...
    REQUIRE(own_done == 3);
    REQUIRE(!foreign_ran.load());          // ... and did not touch the other group's job in front of them

    release = true;
    jobs::wait(hold);
    jobs::wait(foreign);
    REQUIRE(foreign_ran.load());
    REQUIRE(!foreign_on_me.load());
}

TEST_CASE("jobs: a long job runs on its own threads, whatever the frame workers do", "[jobs]") {
    Pool pool;
    REQUIRE(jobs::long_worker_count() >= 1);
    // the frame workers are all busy: a long job still starts
    std::atomic<bool> release{false};
    std::atomic<int> held{0};
    jobs::Group hold;
    for (int i = 0; i < jobs::worker_count(); ++i)
        jobs::run(hold, [&] { ++held; while (!release.load()) std::this_thread::yield(); });
    while (held.load() < jobs::worker_count()) std::this_thread::yield();

    const std::thread::id me = std::this_thread::get_id();
    std::atomic<bool> on_me{true};
    jobs::Group lg;
    jobs::run_long(lg, [&] { on_me = std::this_thread::get_id() == me; });
    jobs::wait(lg);                        // (blocks; never runs it here)
    REQUIRE(!lg.busy());
    REQUIRE(!on_me.load());

    // and a parallel_for on this thread finishes with every worker held: the caller does the work
    std::atomic<int> sum{0};
    jobs::parallel_for(1000, 10, [&](int b, int e) { for (int i = b; i < e; ++i) sum += i; });
    REQUIRE(sum.load() == 999 * 1000 / 2);

    release = true;
    jobs::wait(hold);
}

TEST_CASE("jobs: uneven batches cover each index once and respect the requested grain", "[jobs]") {
    Pool pool;
    const auto caller = std::this_thread::get_id();
    for (int grain : {0, 1, 12, 768}) {
        for (int count : {0, 1, 8, 25, 167, 1537, 11107}) {
            std::vector<std::atomic<int>> seen(count);
            std::atomic<bool> valid{true};
            jobs::parallel_for(count, grain, [&](int first, int end) {
                if (first < 0 || first >= end || end > count) { valid = false; return; }
                if (!first && std::this_thread::get_id() != caller) valid = false;
                if (count >= grain && end - first < grain) valid = false;
                for (int i = first; i < end; ++i) ++seen[i];
            });
            CHECK(valid.load());
            int errors = 0;
            for (auto& visits : seen) errors += visits.load() != 1;
            CHECK(errors == 0);
        }
    }
}

TEST_CASE("jobs: nested batches can finish even when every worker is a caller", "[jobs]") {
    Pool pool;
    jobs::Group outer;
    std::atomic<int> total{0};
    for (int i = 0; i < jobs::worker_count() * 3; ++i)
        jobs::run(outer, [&] {
            jobs::parallel_for(101, 3, [&](int first, int end) { total += end - first; });
        });
    jobs::wait(outer);
    CHECK(total == 101 * jobs::worker_count() * 3);
}

TEST_CASE("jobs: a throwing caller joins the rest of the batch before unwinding", "[jobs]") {
    Pool pool;
    std::atomic<int> finished{0};
    REQUIRE_THROWS_AS(jobs::parallel_for(16, 8, [&](int first, int end) {
        if (first == 0) throw std::runtime_error("caller");
        finished += end - first;
    }), std::runtime_error);
    CHECK(finished == 8);
}

TEST_CASE("jobs: streaming bodies run a few at a time", "[jobs]") {
    Pool pool;
    const int slots = jobs::background_slots();
    REQUIRE(slots >= 2);
    REQUIRE(slots <= 4);
    std::atomic<int> now{0}, peak{0}, done{0};
    std::vector<std::thread> th;
    for (int i = 0; i < 16; ++i)
        th.emplace_back([&] {
            jobs::Background bg;
            const int n = ++now;
            int p = peak.load();
            while (n > p && !peak.compare_exchange_weak(p, n)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            --now;
            ++done;
        });
    for (std::thread& t : th) t.join();
    REQUIRE(done.load() == 16);
    REQUIRE(peak.load() <= slots);
    REQUIRE(peak.load() >= 2);             // (and they do overlap: it is a limit, not a lock)
    REQUIRE(jobs::background_running() == 0);
    REQUIRE(jobs::background_peak() <= slots);
}

TEST_CASE("jobs: nearby geometry gets the next streaming slot", "[jobs]") {
    Pool pool;
    using Job = jobs::Background;
    std::vector<std::thread> holders;
    std::atomic<bool> release{false};
    std::atomic<int> first{0};
    auto wait_until = [](auto predicate) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (!predicate() && std::chrono::steady_clock::now() < limit) std::this_thread::yield();
        return predicate();
    };
    for (int i = 1; i < jobs::background_slots(); ++i)
        holders.emplace_back([&] {
            Job job;
            while (!release) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        });
    auto enter = [&](Job::Priority priority) {
        Job job(priority);
        int expected = 0;
        first.compare_exchange_strong(expected, priority == Job::Nearby ? 1 : 2);
    };
    std::thread far, near_job;
    {
        Job last;
        CHECK(wait_until([] { return jobs::background_running() == jobs::background_slots(); }));
        far = std::thread(enter, Job::Normal);
        CHECK(wait_until([] { return jobs::background_waiting(Job::Normal) == 1; }));
        near_job = std::thread(enter, Job::Nearby);
        CHECK(wait_until([] { return jobs::background_waiting(Job::Nearby) == 1; }));
    }
    near_job.join();
    far.join();
    release = true;
    for (auto& t : holders) t.join();
    CHECK(first.load() == 1);
}
