#pragma once
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <span>
#include <vector>

namespace vibe::ptlas {

using Instance = VkAccelerationStructureInstanceKHR;
using Write = VkPartitionedAccelerationStructureWriteInstanceDataNV;
inline constexpr uint32_t page_size = 512;
constexpr uint32_t page_count(uint32_t capacity) { return (capacity + page_size-1) / page_size; }

// The source list has stable slot IDs. Each page has a separate partition
// for the moving section, so character poses cannot dirty a forest page.
struct Ranges {
    uint32_t static_end, vegetation_end, props_end, parts_end;
    bool moving(uint32_t i) const {
        return (i >= vegetation_end && i < props_end) || i >= parts_end;
    }
    uint32_t partition(uint32_t i) const { return (i / page_size)*2 + unsigned(moving(i)); }
};

// Many models are authored in world space with the same identity transform.
// Use actual bounds for those, and the placement origin for plants.
inline uint64_t cell(float x, float z) {
    auto coord = [](float t) {
        return uint32_t(int32_t(std::floor(std::clamp(t, -1.e9f, 1.e9f) / 24.f)));
    };
    return uint64_t(coord(x)) << 32 | coord(z);
}

// Assign a compact spatial leaf to each occupied cell. A full cell spills
// into the next bin. Limit probes and always reserve one fallback partition
// per slot page, even in a dense city or after teleporting to a new chart.
struct Spatial {
    struct Bin { uint64_t cell; uint32_t count; };
    std::vector<Bin> bins;
    std::vector<uint64_t> part_cells;
    uint32_t first = 0;
    uint32_t init(uint32_t capacity, uint32_t max_partitions) {
        first = 2*page_count(capacity);
        bins.clear();
        part_cells.clear();
        if (first >= max_partitions) return first;
        bins.resize(std::min(max_partitions-first, 48*page_count(capacity)));
        part_cells.resize(capacity);
        return first + uint32_t(bins.size());
    }
    uint32_t pick(uint32_t slot, const Instance& item, Ranges ranges) {
        const uint32_t fallback = ranges.partition(slot);
        if (bins.empty() || ranges.moving(slot) || slot < ranges.static_end || !item.mask) return fallback;
        const auto& m = item.transform.matrix;
        const auto key = slot < ranges.vegetation_end ? cell(m[0][3],m[2][3]) : part_cells[slot];
        uint32_t h = (uint32_t(key >> 32)*73856093u ^ uint32_t(key)*19349663u) % uint32_t(bins.size());
        for (int probe=0; probe<12; ++probe) {
            auto& bin = bins[h];
            if (!bin.count || (bin.cell == key && bin.count < page_size)) {
                bin.cell = key;
                ++bin.count;
                return first + h;
            }
            if (++h == bins.size()) h = 0;
        }
        return fallback;
    }
};

struct Changes {
    std::vector<Instance> previous;
    Spatial spatial;
    std::vector<uint32_t> partitions;
    // Only the four common flags have the same meaning for PTLAS.
    // Distant leaf coverage is encoded in the map itself for this path.
    uint32_t collect(std::span<const Instance> source, Ranges ranges, Write* output) {
        uint32_t written = 0;
        std::fill(spatial.bins.begin(), spatial.bins.end(), Spatial::Bin{});
        if (source.size() > partitions.size()) partitions.resize(source.size());
        for (uint32_t i=0; i<source.size(); ++i) {
            const auto& item = source[i];
            const uint32_t partition = spatial.pick(i, item, ranges);
            // Refit-in-place geometry can have the same address and transform
            // but different bounds. Always rewrite terrain and moving objects.
            if (i >= ranges.static_end && !ranges.moving(i) && i < previous.size() &&
                partitions[i]==partition && !std::memcmp(&previous[i],&item,sizeof(item))) continue;
            Write w{};
            w.instanceIndex = i;
            partitions[i] = w.partitionIndex = partition;
            w.transform = item.transform;
            w.instanceID = item.instanceCustomIndex;
            w.instanceMask = item.mask;
            w.instanceFlags = item.flags & 15u;
            w.instanceContributionToHitGroupIndex = item.instanceShaderBindingTableRecordOffset;
            w.accelerationStructure = item.mask ? item.accelerationStructureReference : 0;
            output[written++] = w;
        }
        // Unmentioned slots survive an incremental build. Retire the entire
        // truncated tail explicitly, including on a transition to no instances.
        for (uint32_t i=uint32_t(source.size()); i<previous.size(); ++i) {
            Write w{};
            w.instanceIndex = i;
            w.partitionIndex = partitions[i];
            output[written++] = w;
        }
        previous.assign(source.begin(),source.end());
        partitions.resize(source.size());
        return written;
    }
};
} // namespace vibe::ptlas
