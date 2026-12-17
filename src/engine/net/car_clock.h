#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vibe::net {

// Car timestamps are sampled on simulation frames. A transport's own RTT
// misses time waiting in application queues on either side. Use a short
// echo through the same unreliable channel as the cars, in both directions.
// A host that doesn't answer simply leaves the shared snapshot clock in use.
struct CarClock {
    struct Sample { double outbound, inbound; };
    static constexpr uint32_t capacity = 16;
    Sample samples[capacity]{};
    uint32_t count = 0, pending = 0;
    double sent_ms = 0, next_ms = 0, received_ms = -1e9, estimate = 0;
    bool waiting = false;

    bool due(double now_ms) {
        if (now_ms < next_ms) return false;
        waiting = true;
        pending = uint32_t(now_ms);
        sent_ms = now_ms;
        if (now_ms - received_ms > 5000.) count = 0;
        next_ms = now_ms + (count < 10 ? 350. : 1000.);
        return true;
    }

    bool accept(uint32_t sent, uint32_t host, double now_ms, double fallback) {
        if (!waiting || sent != pending) return false;
        waiting = false;
        const double rtt = now_ms - sent_ms;
        const double offset = double(host) - .5 * (sent_ms + now_ms);
        if (rtt < 0 || rtt > 500 || std::abs(offset - fallback) > 400.) return false;
        if (now_ms - received_ms > 5000.) count = 0;
        samples[count++ % capacity] = {double(host) - sent_ms, now_ms - double(host)};
        received_ms = now_ms;
        // The least queued probe and reply may belong to different
        // exchanges. Each minimum includes the same clock offset with
        // opposite sign. Unequal base link delays still bias the result.
        Sample best = samples[0];
        for (uint32_t i=1; i<std::min(count,capacity); ++i) {
            best.outbound = std::min(best.outbound, samples[i].outbound);
            best.inbound  = std::min(best.inbound, samples[i].inbound);
        }
        const double target = .5 * (best.outbound - best.inbound);
        if (count < 4 || std::abs(target-estimate) > 20.) estimate = target;
        else estimate += std::clamp(target-estimate, -2., 2.);
        return true;
    }

    double at(double local_ms, double fallback) const {
        return local_ms + (count && local_ms - received_ms <= 5000. ? estimate : fallback);
    }
};

} // namespace vibe::net
