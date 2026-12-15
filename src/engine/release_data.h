#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace vibe::release_data {
// Staged assets retain their logical names. Raw developer assets still work.
bool expand(const std::string& path, std::vector<uint8_t>& bytes);
bool inflate(const void* data, size_t size, void* dst, size_t len);
uint32_t checksum(const void* data, size_t size);
}
