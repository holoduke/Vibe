#include "engine/release_data.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

namespace vibe::release_data {
uint32_t checksum(const void* data, size_t size) {
    return uint32_t(mz_crc32(0, static_cast<const unsigned char*>(data), size));
}
bool inflate(const void* data, size_t size, void* dst, size_t len) {
    if (!len || !size || len > UINT32_MAX || size > UINT32_MAX) return false;
    mz_ulong in = mz_ulong(size), out = mz_ulong(len);
    return mz_uncompress2(static_cast<unsigned char*>(dst), &out,
                          static_cast<const unsigned char*>(data), &in) == MZ_OK &&
           out == len && in == size;
}
bool expand(const std::string& path, std::vector<uint8_t>& bytes) {
    constexpr size_t limit = 512u << 20;
    auto tag = [&](const char* magic) {
        return bytes.size() >= 4 && std::memcmp(bytes.data(), magic, 4) == 0;
    };
    // Only a sibling with the same extension. No paths or chains.
    if (tag("VRF1")) {
        if (bytes.size() <= 8 || bytes.size() > 263) return false;
        uint32_t crc;
        std::memcpy(&crc, bytes.data()+4, 4);
        std::string name(bytes.begin()+8, bytes.end());
        if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") != std::string::npos ||
            name[0] == '.' || std::filesystem::path(name).extension() != std::filesystem::path(path).extension()) return false;
        std::ifstream f(std::filesystem::path(path).parent_path()/name, std::ios::binary | std::ios::ate);
        const std::streamoff n = f.tellg();
        if (n <= 0 || size_t(n) > limit) return false;
        bytes.resize(size_t(n));
        if (!f.seekg(0).read(reinterpret_cast<char*>(bytes.data()), n) ||
            checksum(bytes.data(), bytes.size()) != crc || tag("VRF1")) return false;
    }
    if (!tag("VZ01")) return true;
    if (bytes.size() <= 8) return false;
    uint32_t n;
    std::memcpy(&n, bytes.data()+4, 4);
    if (!n || n > limit || n > (bytes.size()-8)*1100ull) return false;
    std::vector<uint8_t> decoded(n);
    if (!inflate(bytes.data()+8, bytes.size()-8, decoded.data(), n)) return false;
    bytes.swap(decoded);
    return true;
}
}
