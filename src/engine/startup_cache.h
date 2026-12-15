#pragma once
// Derived CPU data only. Callers supply the version, every input and exact
// output sizes. A miss (including partial files) must regenerate every byte.
#include "engine/cache_dir.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include <filesystem>
#include <fstream>
#include <type_traits>
#include <vector>

namespace vibe::startup {
inline std::atomic<unsigned> hits{}, misses{}, writes{};
inline std::atomic<uint64_t> bytes_read{};
inline bool enabled() {
    static const bool on = !std::getenv("VIBE_NO_STARTUP_CACHE");
    return on;
}
struct Key {
    uint64_t value = 14695981039346656037ull;
    void bytes(const void* ptr, size_t size) {
        auto p = static_cast<const unsigned char*>(ptr);
        value = (value ^ size) * 1099511628211ull;
        while (size >= 8) {
            uint64_t word;
            std::memcpy(&word, p, 8);
            value = (value ^ word) * 1099511628211ull;
            value ^= value >> 32;
            size -= 8;
            p += 8;
        }
        while (size--) value = (value ^ *p++) * 1099511628211ull;
    }
    template<class T> void add(const T& t) {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
        bytes(&t, sizeof(t));
    }
    template<class T> void add(const std::vector<T>& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(v.data(), v.size()*sizeof(T));
    }
};
struct Block {
    void* data;
    size_t size;
    template<class T> Block(std::vector<T>& v) : data(v.data()), size(v.size()*sizeof(T)) {
        static_assert(std::is_trivially_copyable_v<T>);
    }
};
struct Entry {
    std::string path;
    uint64_t key;
    Entry(const char* type, Key k) : path(cache_path("startup/") + type + "-" + std::to_string(k.value) + ".bin"), key(k.value) {}
    using Blocks = std::initializer_list<Block>;
    bool load(Blocks blocks) const {
        if (!enabled()) return false;
        ++misses;
        std::ifstream f(path, std::ios::binary);
        uint64_t header[2];
        if (!f.read(reinterpret_cast<char*>(header),sizeof(header)) || header[0] != key) return false;
        Key check;
        size_t bytes = 0;
        for (auto b : blocks) {
            if (b.size && !f.read(static_cast<char*>(b.data), b.size)) return false;
            check.bytes(b.data,b.size);
            bytes += b.size;
        }
        if (header[1] != check.value || f.peek() != EOF) return false;
        --misses;
        ++hits;
        bytes_read += bytes;
        return true;
    }
    void save(Blocks blocks) const {
        if (!enabled()) return;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(),ec);
        if (ec) return;
        const auto tmp = path + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
        std::ofstream f(tmp,std::ios::binary);
        if (!f) return;
        Key check;
        for (auto b : blocks) check.bytes(b.data,b.size);
        uint64_t header[]{key,check.value};
        f.write(reinterpret_cast<const char*>(header), sizeof(header));
        for (auto b : blocks) if (b.size) f.write(static_cast<const char*>(b.data),b.size);
        f.close();
        if (f) {
            std::filesystem::rename(tmp,path,ec);
            if (!ec) { ++writes; return; }
        }
        std::filesystem::remove(tmp,ec);
    }
};
} // namespace vibe::startup
