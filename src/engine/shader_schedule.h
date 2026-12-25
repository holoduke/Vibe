#pragma once

#include <cstdint>
#include <istream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace vibe::vkpipe {
inline constexpr int startup_priority = -100;

struct BuildOrder {
    int priority;
    uint64_t ticket;
    double estimate;

    bool required() const { return priority <= startup_priority; }
    bool operator==(const BuildOrder&) const = default;
    bool operator<(const BuildOrder& other) const {
        if (priority != other.priority) return priority < other.priority;
        // Start long first-frame builds early, while other jobs can still
        // overlap them. Background passes keep their requested order.
        if (required() && estimate != other.estimate) return estimate > other.estimate;
        return ticket < other.ticket;
    }
};

// THE MEMORY OF A BIG BUILD: the driver's compiler takes some 2 - 2.5 GB for one of the landscape's shaders (3 - 5.6 MB of
// SPIR-V) and gives it back when it is done (2026-12-25: three side by side brought a first start from 4.7 to 10.9 GB; before
// the copies of the height formula were taken out of them one alone took 6). So a big one starts beside another only on a
// machine that has the room free. By the shader's size: a first start has no measured times.
inline constexpr uint64_t big_bytes = 2800000;
inline constexpr double big_mb = 3072.0, spare_mb = 4096.0, small_mb = 1536.0;
inline bool is_big(uint64_t spirv_bytes) { return spirv_bytes >= big_bytes; }
// May it start beside the builds that run? `running_big`: how many of those are big (each counted in full: a young one has
// taken little yet). `free_mb`: the machine's free memory, 0 unknown. The first build always starts (not asked here).
// With that much free the budget (what this process may use) does not hold it back.
inline bool starts_beside(bool big, int running_big, double in_use_mb, double budget_mb, double free_mb) {
    if (free_mb >= big_mb * (running_big + 1) + spare_mb) return true;
    if (in_use_mb > 0.0 && in_use_mb + small_mb > budget_mb) return false;
    return !big || running_big == 0;
}
// Seconds, for a shader never timed on this machine.
inline double guess_seconds(uint64_t spirv_bytes) {
    const double mb = double(spirv_bytes) / (1024.0 * 1024.0), s = mb * (is_big(spirv_bytes) ? 20.0 : 12.5);
    return s > 2.0 ? s : 2.0;
}

inline void read_compile_times(std::istream& input, std::unordered_map<std::string, double>& times) {
    std::string line, key;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        double seconds;
        if (row >> key && key.front() != '#' && row >> seconds && seconds > 0.0 && seconds < 3600.0)
            times[key] = seconds;
    }
}
} // namespace vibe::vkpipe
