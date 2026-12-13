// A BLOCK OF BYTES AS WHAT CHANGED IN IT (2026-12-13, protocol 57; docs/ARCHITECTURE.md "LAN: what each player is told").
// The ambulances, the quarry's lorries, the road works and the aircraft that taxi each go to a client as one block of
// their own bytes, a few times a second - 200 to 600 bytes of which a handful change from one telling to the next (ten
// ambulances stand, one drives). The host now sends each client what changed against the block THAT CLIENT got last:
//   u8 0, the block                                   - the whole of it (the first one, or when that is shorter)
//   u8 1, u16 size, then runs: skip, count, `count` bytes  - bytes kept, bytes that follow (each a number of 7 bits a byte)
// The blocks go reliably and in order, so the client always has the block the changes are against.
// No sockets, no engine types: tests/test_netint.cpp ([netint]).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe::net {

namespace block_delta_detail {
inline void put_n(std::vector<uint8_t>& o, size_t v) { while (v >= 0x80) { o.push_back(uint8_t(v) | 0x80u); v >>= 7; } o.push_back(uint8_t(v)); }
inline bool get_n(const uint8_t* p, size_t n, size_t& at, size_t& v) {
    v = 0;
    for (int sh = 0; sh < 28; sh += 7) {
        if (at >= n) return false;
        const uint8_t b = p[at++];
        v |= size_t(b & 0x7Fu) << sh;
        if (!(b & 0x80u)) return true;
    }
    return false;
}
}  // namespace block_delta_detail

// `cur` as the receiver, who has `prev`, is to be told it. Never longer than 1 + cur's size.
inline void block_encode(const std::vector<uint8_t>& prev, const uint8_t* cur, size_t n, std::vector<uint8_t>& out) {
    using namespace block_delta_detail;
    out.clear();
    if (!prev.empty() && n <= 0xFFFFu) {
        out.push_back(1); out.push_back(uint8_t(n)); out.push_back(uint8_t(n >> 8));
        size_t i = 0;
        while (i < n && out.size() < n + 1) {
            size_t same = i;
            while (same < n && same < prev.size() && cur[same] == prev[same]) ++same;
            if (same >= n) break;                                     // (the rest is as it was)
            // a run of bytes that follow: up to where at least four in a row are as they were again
            size_t end = same, keep = 0;
            while (end < n) {
                if (end < prev.size() && cur[end] == prev[end]) { if (++keep >= 4) { end -= keep - 1; break; } }
                else keep = 0;
                ++end;
            }
            if (end > n) end = n;
            put_n(out, same - i); put_n(out, end - same);
            out.insert(out.end(), cur + same, cur + end);
            i = end;
        }
        if (out.size() < n + 1) return;
        out.clear();
    }
    out.push_back(0);
    out.insert(out.end(), cur, cur + n);
}

// What block_encode wrote, back into the block: `block` is the one the receiver has (the changes are against it) and
// becomes the new one. False: damaged (block is left empty - the next whole one sets it right).
inline bool block_decode(const uint8_t* data, size_t n, std::vector<uint8_t>& block) {
    using namespace block_delta_detail;
    if (!data || n < 1) { block.clear(); return false; }
    if (data[0] == 0) { block.assign(data + 1, data + n); return true; }
    if (data[0] != 1 || n < 3 || block.empty()) { block.clear(); return false; }
    const size_t size = size_t(data[1]) | (size_t(data[2]) << 8);
    std::vector<uint8_t> next(block);
    next.resize(size, 0);
    size_t at = 3, i = 0;
    while (at < n) {
        size_t skip = 0, count = 0;
        if (!get_n(data, n, at, skip) || !get_n(data, n, at, count) || i + skip + count > size || at + count > n) { block.clear(); return false; }
        i += skip;
        for (size_t k = 0; k < count; ++k) next[i + k] = data[at + k];
        i += count; at += count;
    }
    block.swap(next);
    return true;
}

}  // namespace vibe::net
