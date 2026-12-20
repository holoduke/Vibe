// Start-up and frame safety rules that are plain logic: the device limits the game needs
// (engine/device_limits.h) and who may submit to the Vulkan queues (engine/queue_thread.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/device_limits.h"
#include "engine/queue_thread.h"
#include "engine/log.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>

using namespace vibe;

TEST_CASE("device limits: a card that holds the scene block and the push constants passes", "[render]") {
    const device_limits::Need need{ 42528, 256 };
    CHECK(device_limits::problem(65536, 256, need).empty());            // the usual desktop numbers
    CHECK(device_limits::problem(42528, 256, need).empty());            // exactly enough is enough
    CHECK(device_limits::problem(0xFFFFFFFFu, 4096, need).empty());
}

TEST_CASE("device limits: too small a limit is named, with both numbers", "[render]") {
    const device_limits::Need need{ 42528, 256 };
    const std::string ubo = device_limits::problem(16384, 256, need);   // what Vulkan promises everywhere
    CHECK(ubo.find("maxUniformBufferRange") != std::string::npos);
    CHECK(ubo.find("16384") != std::string::npos);
    CHECK(ubo.find("42528") != std::string::npos);
    CHECK(ubo.find("maxPushConstantsSize") == std::string::npos);
    const std::string push = device_limits::problem(65536, 128, need);
    CHECK(push.find("maxPushConstantsSize") != std::string::npos);
    CHECK(push.find("128") != std::string::npos);
    CHECK(push.find("maxUniformBufferRange") == std::string::npos);
    const std::string both = device_limits::problem(16384, 128, need);
    CHECK(both.find("maxUniformBufferRange") != std::string::npos);
    CHECK(both.find("maxPushConstantsSize") != std::string::npos);
}

TEST_CASE("queue thread: only the claiming thread may submit", "[render]") {
    // (nobody has claimed: everything passes - tools and tests without a device)
    queue_thread::release();
    CHECK(queue_thread::is_owner());
    bool other = false;
    std::thread([&] { other = queue_thread::is_owner(); }).join();
    CHECK(other);

    queue_thread::claim();
    CHECK(queue_thread::is_owner());
    const int before = queue_thread::fault_count();
    CHECK(queue_thread::check_now("test, the owner"));
    CHECK(queue_thread::fault_count() == before);
    bool passed = true, owner = true;
    std::thread([&] { owner = queue_thread::is_owner(); passed = queue_thread::check_now("test, a worker"); }).join();
    CHECK_FALSE(owner);
    CHECK_FALSE(passed);
    CHECK(queue_thread::fault_count() == before + 1);
    queue_thread::release();
}

TEST_CASE("queue thread: an offender is named in the log FILE", "[render]") {
    // (a test run keeps only the log file: a report on stderr would be read as a clean run)
    namespace fs = std::filesystem;
    const fs::path p = fs::temp_directory_path() / "vibe_test_queue_thread.txt";
    std::error_code ec;
    fs::remove(p, ec);
    log::open(p.string());
    queue_thread::claim();
    std::thread([] { queue_thread::check_now("test, logged worker"); }).join();
    queue_thread::release();
    bool found = false;
    {
        std::ifstream f(p);
        std::string s;
        while (std::getline(f, s))
            if (s.find("[queue-thread] test, logged worker") != std::string::npos && s.find("WARN") != std::string::npos) found = true;
    }
    log::close();
    CHECK(found);
    fs::remove(p, ec);
    fs::remove(fs::path(p.string() + ".prev"), ec);
    fs::remove(fs::path(p.string() + ".prev2"), ec);
}
