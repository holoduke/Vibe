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
