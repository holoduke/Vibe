#pragma once
// macOS only. A constant table that a shader reads by a computed index (`const vec2 kTrack[33]`) is, in SPIR-V, a local
// array the whole table is stored into before the read. The PC drivers see through it. The translation to Metal does
// so only for a local that is never stored to; any other is a real copy into each thread's memory at each read, which
// made the grass placement alone take 470 ms a frame on an M3 Pro (2026-12-28).
// constant_tables(): a local array whose every store is of one and the same constant gets that constant as its
// initializer and loses the stores. What the shader computes is the same.
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace vibe::mac {

inline std::vector<uint32_t> constant_tables(std::span<const uint32_t> in, int* changed = nullptr) {
    enum : uint32_t { kName = 5, kTypeArray = 28, kTypePointer = 32, kConstantComposite = 44, kVariable = 59, kLoad = 61,
                      kStore = 62, kAccessChain = 65, kInBoundsAccessChain = 66, kDecorate = 71, kFunctionStorage = 7 };
    struct Table { uint32_t value = 0; bool ok = true; };
    constexpr size_t kHeader = 5;
    std::vector<uint32_t> same(in.begin(), in.end());
    if (changed) *changed = 0;
    if (in.size() < kHeader || in[0] != 0x07230203u) return same;

    std::unordered_map<uint32_t, uint32_t> pointee;      // pointer type -> what it points to
    std::unordered_map<uint32_t, bool> arrays, constants;
    std::unordered_map<uint32_t, Table> tables;           // the local arrays
    std::unordered_map<uint32_t, uint32_t> element_of;    // a pointer into one -> the array
    const auto each = [&](auto&& f) {
        for (size_t at = kHeader; at < in.size();) {
            const uint32_t words = in[at] >> 16;
            if (!words || at + words > in.size()) return false;
            f(in[at] & 0xFFFFu, in.subspan(at, words));
            at += words;
        }
        return true;
    };
    const bool whole = each([&](uint32_t op, std::span<const uint32_t> w) {
        if (op == kTypeArray) arrays[w[1]] = true;
        else if (op == kTypePointer && w[2] == kFunctionStorage) pointee[w[1]] = w[3];
        else if (op == kConstantComposite) constants[w[2]] = true;
        else if (op == kVariable && w[3] == kFunctionStorage) {
            const auto p = pointee.find(w[1]);
            if (p != pointee.end() && arrays.count(p->second)) tables[w[2]] = { w.size() > 4 ? w[4] : 0u, true };
        }
    });
    if (!whole || tables.empty()) return same;
    const auto refuse = [&](uint32_t id) {
        if (const auto t = tables.find(id); t != tables.end()) t->second.ok = false;
        if (const auto e = element_of.find(id); e != element_of.end()) tables[e->second].ok = false;
    };
    each([&](uint32_t op, std::span<const uint32_t> w) {
        if (op == kName || op == kDecorate || op == kVariable) return;
        if (op == kLoad) return;      // (reading is what a table is for)
        if (op == kStore) {
            if (const auto t = tables.find(w[1]); t != tables.end()) {
                if (!constants.count(w[2]) || (t->second.value && t->second.value != w[2])) t->second.ok = false;
                t->second.value = w[2];
            } else refuse(w[1]);
            return;
        }
        if ((op == kAccessChain || op == kInBoundsAccessChain) && tables.count(w[3])) { element_of[w[2]] = w[3]; return; }
        for (size_t i = 1; i < w.size(); ++i) refuse(w[i]);      // (any other use, or a number that looks like one: left alone)
    });

    std::vector<uint32_t> out(in.begin(), in.begin() + kHeader);
    out.reserve(in.size() + tables.size());
    each([&](uint32_t op, std::span<const uint32_t> w) {
        const uint32_t id = op == kVariable ? w[2] : op == kStore ? w[1] : 0u;
        const auto t = id ? tables.find(id) : tables.end();
        if (t == tables.end() || !t->second.ok || !t->second.value) { out.insert(out.end(), w.begin(), w.end()); return; }
        if (op == kStore) return;
        out.insert(out.end(), { (5u << 16) | kVariable, w[1], w[2], w[3], t->second.value });
        if (changed) ++*changed;
    });
    return out;
}

// The depth pass and the colour pass draw the same triangles with different vertex shaders, and the second one only
// keeps a pixel at exactly the first one's depth. Metal rounds the two alike only when the position is marked invariant.
inline std::vector<uint32_t> invariant_position(std::vector<uint32_t> in) {
    enum : uint32_t { kDecorate = 71, kMemberDecorate = 72, kBuiltIn = 11, kPosition = 0, kInvariant = 18 };
    constexpr size_t kHeader = 5;
    std::vector<uint32_t> out(in.begin(), in.begin() + long(in.size() < kHeader ? in.size() : kHeader));
    out.reserve(in.size() + 8);
    for (size_t at = kHeader; at < in.size();) {
        const uint32_t words = in[at] >> 16, op = in[at] & 0xFFFFu;
        if (!words || at + words > in.size()) return in;
        const uint32_t* w = &in[at];
        out.insert(out.end(), w, w + words);
        if (op == kDecorate && words == 4 && w[2] == kBuiltIn && w[3] == kPosition) out.insert(out.end(), { (3u << 16) | kDecorate, w[1], kInvariant });
        if (op == kMemberDecorate && words == 5 && w[3] == kBuiltIn && w[4] == kPosition) out.insert(out.end(), { (4u << 16) | kMemberDecorate, w[1], w[2], kInvariant });
        at += words;
    }
    return out;
}

}  // namespace vibe::mac
