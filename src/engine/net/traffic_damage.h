#pragma once

#include "npc/limits.h"
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace vibe::net {

// Local graphics slots are recycled. A traffic car keeps its current crushed
// shape in the session under its world view ID, regardless of who draws it.
class TrafficDamage {
public:
    static constexpr float reach = 900.f; // prefetch before the 700 m model pool
    static constexpr size_t max_bytes = 512;
    struct Shape {
        uint16_t id = 0;
        uint8_t look = 0;
        glm::vec3 at{};
        float pitch = 0, roll = 0;
        bool lying = false;
        uint32_t stamp = 0; // session time, assigned by the host
        float elapsed(uint32_t now) const {
            return float(std::max(0,int32_t(now-stamp))) * .001f;
        }
        std::vector<uint8_t> bytes;
    };
    struct Entry {
        Shape shape;
        uint32_t version = 0;
        const void* applied = nullptr;
    };
    struct Viewer { std::unordered_map<uint16_t,uint32_t> sent; };

    // Sample the local physics owner for a short time after contact. A final
    // sample catches hinges and wheels which let go after the initial crush.
    void touch(int id, double now) {
        if (id >= 0 && id < npc::kMaxViews) local_[id].until = now + 1.5;
    }
    bool due(int id, double now) {
        auto it = local_.find(id);
        if (it == local_.end() || now < it->second.next) return false;
        if (now >= it->second.until) local_.erase(it);
        else it->second.next = now + .15;
        return true;
    }
    bool recording() const { return !local_.empty(); }
    bool recording(int id) const { return local_.contains(id); }
    bool empty() const { return known_.empty(); }
    void release(int id) {
        local_.erase(id);
        if (auto it = known_.find(id); it != known_.end()) it->second.applied = nullptr;
    }
    Entry* find(int id, uint8_t look) {
        auto it = known_.find(id);
        return it != known_.end() && it->second.shape.look == look ? &it->second : nullptr;
    }

    // The host checks a report against its own current vehicle, including
    // when it has no model nearby. The reporter cannot set a world position.
    void submit(Shape s) {
        if (valid(s)) pending_[s.id] = std::move(s);
    }
    template<class Lookup, class Overturned>
    void follow(Lookup lookup, Overturned overturned) {
        for (auto it = known_.begin(); it != known_.end();) {
            auto& s = it->second.shape;
            glm::vec3 at;
            if (!lookup(s.id,s.look,at) || glm::distance(at,s.at) > 60.f) it = known_.erase(it);
            else { s.at = at; ++it; }
        }
        for (auto& [id,s] : pending_) {
            glm::vec3 at;
            if (!lookup(id,s.look,at) || glm::distance(at,s.at) > 60.f) continue;
            s.at = at;
            const auto* old = find(id,s.look);
            if (s.lying && (!old || !old->shape.lying)) overturned(id);
            receive(std::move(s));
        }
        pending_.clear();
    }
    void receive(Shape s) {
        if (!valid(s)) return;
        auto& e = known_[s.id];
        if (e.version && e.shape.look == s.look && e.shape.bytes == s.bytes &&
            e.shape.lying == s.lying && e.shape.pitch == s.pitch && e.shape.roll == s.roll) {
            e.shape.at = s.at;
            return;
        }
        if (++version_ == 0) ++version_;
        e = {std::move(s), version_, nullptr};
    }
    void remove(uint16_t id) { known_.erase(id); }
    // Reliable delivery. A silent wreck needs no further traffic. Retire
    // only for clients that received it, even if they have since moved away.
    template<class Send>
    void deliver(Viewer& v, glm::vec3 eye, Send send, bool all=false) const {
        if (known_.empty() && v.sent.empty()) return;
        std::erase_if(v.sent, [&](const auto& pair) {
            if (known_.contains(pair.first)) return false;
            Shape clear;
            clear.id = pair.first;
            send(clear);
            return true;
        });
        int left = 6;
        for (const auto& [id,e] : known_) {
            if (!all && glm::distance(eye,e.shape.at) > reach) continue;
            auto& sent = v.sent[id];
            if (sent == e.version) continue;
            send(e.shape);
            sent = e.version;
            if (!--left) break;
        }
    }
    // Header followed by the normal car_damage::encode bytes. A header
    // without damage is a withdrawal only the host can send.
    static constexpr size_t header = 28;
    static size_t write(const Shape& s, uint8_t* out) {
        out[0] = uint8_t(s.id); out[1] = uint8_t(s.id >> 8);
        out[2] = s.look; out[3] = uint8_t(s.lying);
        std::memcpy(out+4, &s.at.x, 12);
        std::memcpy(out+16, &s.pitch, 4);
        std::memcpy(out+20, &s.roll, 4);
        std::memcpy(out+24, &s.stamp, 4);
        if (!s.bytes.empty()) std::memcpy(out+header,s.bytes.data(),s.bytes.size());
        return header + s.bytes.size();
    }
    static bool read(const uint8_t* in, size_t n, Shape& s) {
        if (n < header || n > header + max_bytes || in[3] > 1) return false;
        s.id = uint16_t(in[0] | (in[1] << 8));
        s.look = in[2]; s.lying = in[3] != 0;
        std::memcpy(&s.at.x,in+4,12);
        std::memcpy(&s.pitch,in+16,4);
        std::memcpy(&s.roll,in+20,4);
        std::memcpy(&s.stamp,in+24,4);
        s.bytes.assign(in+header,in+n);
        return s.id < npc::kMaxViews && (s.bytes.empty() || valid(s));
    }
private:
    static bool valid(const Shape& s) {
        return s.id < npc::kMaxViews && std::abs(s.at.x) < 2e6f && std::abs(s.at.y) < 2e6f &&
            std::abs(s.at.z) < 2e6f && std::abs(s.pitch) <= 1.f && std::abs(s.roll) <= 3.2f &&
            s.bytes.size() >= 18 && s.bytes.size() <= max_bytes;
    }
    struct Sampling { double until = 0, next = 0; };
    uint32_t version_ = 0;
    std::unordered_map<int,Sampling> local_;
    std::unordered_map<int,Entry> known_;
    std::unordered_map<int,Shape> pending_;
};

} // namespace vibe::net
