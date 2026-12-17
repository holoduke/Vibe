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
    static constexpr uint32_t capacity = 32;
    Sample samples[capacity]{};
    uint32_t count = 0, pending = 0;
    double sent_ms = 0, next_ms = 0, received_ms = -1e9, estimate = 0;
    bool waiting = false;

    static constexpr double max_rtt_ms = 500.;
    bool due(double now_ms) {
        // Do not supersede a valid in-flight reply on a slow link.
        if (now_ms < next_ms || (waiting && now_ms-sent_ms <= max_rtt_ms)) return false;
        waiting = true;
        pending = uint32_t(now_ms);
        sent_ms = now_ms;
        if (now_ms - received_ms > 5000.) count = 0;
        // Vary the interval to avoid sampling the same phase of the two
        // frame loops. Fill the window quickly, then return to 1 Hz.
        next_ms = now_ms + (!count ? 350. : count < capacity ? 145. + (pending % 43) : 1000.);
        return true;
    }

    bool accept(uint32_t sent, uint32_t host, double now_ms, double fallback) {
        if (!waiting || sent != pending) return false;
        waiting = false;
        const double rtt = now_ms - sent_ms;
        const double offset = double(host) - .5 * (sent_ms + now_ms);
        if (rtt < 0 || rtt > max_rtt_ms || std::abs(offset - fallback) > 400.) return false;
        if (now_ms - received_ms > 5000.) count = 0;
        samples[count++ % capacity] = {double(host) - sent_ms, now_ms - double(host)};
        received_ms = now_ms;
        // The least queued samples may belong to different exchanges.
        // Average a few early arrivals on each path once enough have
        // arrived. A single unusually early frame then has less weight.
        // Unequal base link delays still bias the result.
        auto floor = [&](double Sample::*path) {
            const auto n = std::min(count,capacity);
            const auto k = 1u + n/12;
            double values[capacity];
            for (uint32_t i=0; i<n; ++i) values[i]=samples[i].*path;
            std::partial_sort(values,values+k,values+n);
            double sum=0;
            for (uint32_t i=0; i<k; ++i) sum+=values[i];
            return sum/k;
        };
        const double target = .5 * (floor(&Sample::outbound) - floor(&Sample::inbound));
        if (count < 4 || std::abs(target-estimate) > 20.) estimate = target;
        else estimate += std::clamp(target-estimate, -2., 2.);
        return true;
    }

    double at(double local_ms, double fallback) const {
        return local_ms + (count && local_ms - received_ms <= 5000. ? estimate : fallback);
    }
};

} // namespace vibe::net
