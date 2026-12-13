// THE PLAYERS' CARS, PER CLIENT (2026-12-13, protocol 57; docs/ARCHITECTURE.md "LAN: what each player is told").
// A machine sends the state of each car it simulates 30 times a second while it moves and once a second while it
// stands, and the host passed every one of them on to everybody: 64 parked cars were 3.4 kB/s to every client
// wherever he stood, a car driven on the other side of the map 1.6 kB/s. The host now asks, per client and car,
// whether this state is worth his bytes:
//   * by how far the car is from that client: every state within kCarNear, ten a second within kCarMid, two a
//     second within kCarFar, one in two seconds beyond (he still knows where it is when he comes nearer - and the
//     map shows it);
//   * a car that stands as it stood (the same place and attitude as the state he last got, nobody driving): told
//     three times - for a lost one - and then every five seconds only.
// A state that is no movement (a jump: kCarTeleport) and a change of who drives always goes.
// No sockets, no engine types: tests/test_netint.cpp ([netint]).
#pragma once

#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace vibe::net {

constexpr float  kCarNear = 400.0f, kCarMid = 1200.0f, kCarFar = 3000.0f;
constexpr double kCarStandMs = 5000.0;
inline double car_interval_ms(float dist) { return dist < kCarNear ? 0.0 : dist < kCarMid ? 95.0 : dist < kCarFar ? 480.0 : 1950.0; }

class CarInterest {
   public:
    // Is this state of car `key` for client `peer` to be sent now? `dist`: from that client to the car; `pose`: the
    // bytes that say where it is and how it stands (place and attitude); `driven`: somebody drives it; `always`: a
    // jump. Remembers that it went when it says yes.
    bool pass(uint32_t peer, uint16_t key, float dist, const void* pose, size_t pose_n, bool driven, bool always, double now_ms) {
        Rec& r = m_[(uint64_t(peer) << 16) | key];
        uint32_t h = 2166136261u;
        const uint8_t* p = static_cast<const uint8_t*>(pose);
        for (size_t i = 0; i < pose_n; ++i) { h ^= p[i]; h *= 16777619u; }
        h = (h << 1) | (driven ? 1u : 0u);
        const bool same = r.told && h == r.hash;
        const double age = now_ms - r.last_ms;
        bool go = always || !r.told || driven != r.driven || age < 0.0;
        if (!go) {
            if (same && !driven) go = r.same < 3 ? age >= car_interval_ms(dist) : age >= kCarStandMs;
            else go = age >= car_interval_ms(dist);
        }
        if (!go) return false;
        r.same = same ? uint8_t(r.same < 3 ? r.same + 1 : 3) : 1;
        r.hash = h; r.last_ms = now_ms; r.told = true; r.driven = driven;
        return true;
    }
    void forget(uint32_t peer) {
        for (auto it = m_.begin(); it != m_.end();) it = uint32_t(it->first >> 16) == peer ? m_.erase(it) : std::next(it);
    }
    size_t size() const { return m_.size(); }

   private:
    struct Rec { double last_ms = -1e12; uint32_t hash = 0; uint8_t same = 0; bool told = false, driven = false; };
    std::unordered_map<uint64_t, Rec> m_;
};

// EVENTS ONLY FOR WHO IS NEAR. An event that decides nothing - an armed NPC's shot (Event::NpcFire: a tracer,
// a flash, a bang; its hit is an Event::Hit of its own) - goes only to the clients within kEventNear of where it
// happened. Everything else (a death, a crater, a car taken, a door, stars) goes to everybody as before: it is state.
constexpr float kEventNear = 1500.0f;
constexpr int kEventNpcFire = 20;      // (net_state.h Event::NpcFire - net.cpp checks it)
inline bool event_near_only(int kind) { return kind == kEventNpcFire; }
inline bool event_is_far(const float at[3], float px, float py, float pz) {
    const float dx = at[0] - px, dy = at[1] - py, dz = at[2] - pz;
    return dx * dx + dy * dy + dz * dz > kEventNear * kEventNear;
}

}  // namespace vibe::net
