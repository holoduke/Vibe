// BITS ON THE WIRE (2026-12-13, protocol 57: docs/ARCHITECTURE.md "LAN: what each player is told").
// A writer and a reader that pack values of any width (1..32 bits) one after the other, lowest bit first.
// The reader never runs past the end: after that every value is 0 and ok() is false.
// (src/server/: no engine types - tests/test_netint.cpp, [netint])
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe::server {

class BitWriter {
   public:
    explicit BitWriter(std::vector<uint8_t>& b) : b_(b) {}
    ~BitWriter() { flush(); }
    void put(uint32_t v, int bits) {
        if (bits <= 0) return;
        if (bits < 32) v &= (1u << bits) - 1u;
        acc_ |= uint64_t(v) << n_;
        n_ += bits; total_ += size_t(bits);
        while (n_ >= 8) { b_.push_back(uint8_t(acc_)); acc_ >>= 8; n_ -= 8; }
    }
    void put_s(int32_t v, int bits) { put(uint32_t(v), bits); }      // (two's complement in `bits`)
    void flag(bool f) { put(f ? 1u : 0u, 1); }
    // The last byte is filled with zero bits. Call before the buffer is used (the destructor does it too).
    void flush() { if (n_ > 0) { b_.push_back(uint8_t(acc_)); acc_ = 0; n_ = 0; } }
    size_t bits() const { return total_; }
    // The buffer's size in bytes if it were flushed now.
    size_t bytes() const { return b_.size() + (n_ > 0 ? 1u : 0u); }

   private:
    std::vector<uint8_t>& b_;
    uint64_t acc_ = 0;
    int      n_ = 0;
    size_t   total_ = 0;
};

class BitReader {
   public:
    BitReader(const uint8_t* p, size_t n) : p_(p), n_bits_(n * 8) {}
    bool ok() const { return ok_; }
    size_t left() const { return ok_ ? n_bits_ - at_ : 0; }      // bits
    uint32_t get(int bits) {
        if (bits <= 0) return 0;
        if (at_ + size_t(bits) > n_bits_) { ok_ = false; at_ = n_bits_; return 0; }
        uint64_t v = 0;
        int got = 0;
        while (got < bits) {
            const size_t byte = at_ >> 3;
            const int off = int(at_ & 7), take = bits - got < 8 - off ? bits - got : 8 - off;
            v |= uint64_t((p_[byte] >> off) & ((1u << take) - 1u)) << got;
            got += take; at_ += size_t(take);
        }
        return uint32_t(v);
    }
    int32_t get_s(int bits) {
        const uint32_t v = get(bits);
        if (bits <= 0 || bits >= 32) return int32_t(v);
        const uint32_t sign = 1u << (bits - 1);
        return int32_t((v ^ sign) - sign);
    }
    bool flag() { return get(1) != 0; }

   private:
    const uint8_t* p_;
    size_t n_bits_, at_ = 0;
    bool ok_ = true;
};

// A signed value fits `bits` bits of two's complement.
inline bool fits_s(int32_t v, int bits) { return v >= -(int32_t(1) << (bits - 1)) && v < (int32_t(1) << (bits - 1)); }

}  // namespace vibe::server
