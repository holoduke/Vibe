#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace vibe::car_lattice {
constexpr int rings=8, width=16, count=rings*width+32;
struct Impression {
    uint8_t node=0, mm=0;
    bool operator==(const Impression&) const = default;
};
// The ten deepest local dents fit the remaining space of a 512-byte
// vehicle update even when all marks, windows and hubs are present.
using Record=std::array<Impression,10>;
inline bool valid(const Record& record) {
    for (size_t i=0;i<record.size();++i) {
        const auto r=record[i];
        if (r.node>=count || r.mm>115 || (!r.mm && r.node)) return false;
        if (i && r.mm && !record[i-1].mm) return false;
        if (r.mm) for (size_t j=0;j<i;++j) if (record[j].node==r.node) return false;
    }
    return true;
}
}
