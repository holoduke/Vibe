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
    // Walk backward from requested output resources before emitting work.
    // Unused branches (and their transitive producers) never record commands.
    // A logical version is published once at its first reader. The callback
    // must cover all destination stages for that version. A subsequent write
    // to the same physical storage must produce a new logical version.
    template<class Publish, class Emit>
    void record_for(Mask available, Mask requested, Publish publish, Emit emit) const {
        if (available & outputs) throw std::logic_error("render output also imported");
        Mask needed = requested;
        for (size_t n = 0; n < count; ++n) {
            Mask prev = needed;
            for (size_t i = 0; i < count; ++i)
                if (passes[i].writes & needed) needed |= passes[i].reads;
            if (needed == prev) break;
        }
        if (needed & ~(outputs | available)) throw std::logic_error("missing render input");
        Mask pending = outputs & needed;
        Mask published = available;
        while (pending) {
            bool found = false;
            for (size_t i = 0; i < count; ++i) {
                const Pass& p = passes[i];
                if (!(pending & p.writes) || (p.reads & ~available)) continue;
                if (const Mask first_reads = p.reads & ~published) {
                    publish(first_reads);
                    published |= first_reads;
                }
                emit(p);
                available |= p.writes;
                pending &= ~p.writes;
                found = true;
                break;
            }
            if (!found) throw std::logic_error("missing render input or dependency cycle");
        }
    }
    template<class Emit>
    void record_for(Mask available, Mask requested, Emit emit) const {
        record_for(available, requested, [](Mask){}, emit);
    }
    template<class Emit>
    void record(Mask available, Emit emit) const {
        record_for(available, outputs, emit);
    }
};
}
