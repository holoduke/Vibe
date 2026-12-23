#pragma once
// WHICH BOXES STAND NEAR A PLACE (2026-12-23): the world's colliders sorted into squares of 32 m, once, for whoever asks "is there
// something solid here?" - the traffic, the manoeuvre planner (people/security_world.cpp). It was a list of the boxes round the last
// place asked: agents in two places threw each other's list away at every question, and each time every collider was read again.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>
namespace vibe {
template <class Box> class BoxGrid {
public:
    static constexpr float kCell = 32.0f, kLargest = 800.0f;      // (wider than that is ground, not a thing in the way)
    void clear() { boxes_.clear(); cells_.clear(); seen_.clear(); turn_ = 0; }
    void add(const Box& b) {
        if (!(b.max.x - b.min.x <= kLargest) || !(b.max.z - b.min.z <= kLargest) || !(b.max.x >= b.min.x) || !(b.max.z >= b.min.z)) return;
        const uint32_t i = uint32_t(boxes_.size());
        boxes_.push_back(b); seen_.push_back(0);
        for (int z = cell(b.min.z); z <= cell(b.max.z); ++z) for (int x = cell(b.min.x); x <= cell(b.max.x); ++x) cells_[key(x, z)].push_back(i);
    }
    // f(box) for every box whose ground plan meets the rectangle, each once; f returns true to stop: then so does this.
    template <class F> bool visit(float x0, float z0, float x1, float z1, F&& f) {
        if (++turn_ == 0) { std::fill(seen_.begin(), seen_.end(), 0u); turn_ = 1; }
        for (int z = cell(z0); z <= cell(z1); ++z) for (int x = cell(x0); x <= cell(x1); ++x) {
            const auto it = cells_.find(key(x, z));
            if (it == cells_.end()) continue;
            for (uint32_t i : it->second) {
                if (seen_[i] == turn_) continue;
                seen_[i] = turn_;
                const Box& b = boxes_[i];
                if (b.max.x < x0 || b.min.x > x1 || b.max.z < z0 || b.min.z > z1) continue;
                if (f(b)) return true;
            }
        }
        return false;
    }
    size_t size() const { return boxes_.size(); }
private:
    static int cell(float v) { return int(std::floor(v / kCell)); }
    static uint64_t key(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }
    std::vector<Box> boxes_;
    std::vector<uint32_t> seen_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
    uint32_t turn_ = 0;
};
}  // namespace vibe
