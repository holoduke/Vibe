#pragma once
#include <cstddef>
#include <array>
#include <cstdint>
#include <stdexcept>

namespace vibe::render {
// Single-queue graph for one recording phase. Imported resources belong to
// earlier phases. Exactly one writer per transient resource, no heap traffic.
using Mask = uint32_t;
struct Pass { const char* name; Mask reads, writes; int mode; };
template<size_t Capacity>
struct Graph {
    std::array<Pass, Capacity> passes{};
    size_t count = 0;
    Mask outputs = 0;
    void add(Pass p) {
        if (count == Capacity) throw std::logic_error("render pass capacity exceeded");
        if (!p.writes || (outputs & p.writes)) throw std::logic_error("missing or duplicate render output");
        outputs |= p.writes;
        passes[count++] = p;
    }
    template<class Emit>
    void record(Mask available, Emit emit) const {
        if (available & outputs) throw std::logic_error("render output also imported");
        Mask pending = outputs;
        for (size_t n = 0; n < count; ++n) {
            bool found = false;
            for (size_t i = 0; i < count; ++i) {
                const Pass& p = passes[i];
                if (!(pending & p.writes) || (p.reads & ~available)) continue;
                emit(p);
                available |= p.writes;
                pending &= ~p.writes;
                found = true;
                break;
            }
            if (!found) throw std::logic_error("missing render input or dependency cycle");
        }
    }
};
}
