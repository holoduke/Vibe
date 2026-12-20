// Real ENet peers for a local, running game. No discovery, remote targets,
// rendering, shared client caches or direct access to the host world.
#include "engine/net/net.h"
#include "server/views.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <thread>

namespace {
using namespace vibe;
struct Observer {
    net::Session net;
    server::Replica replica;
    int snapshots = 0, invalid = 0, reconnects = 0;
    double last_snapshot = -1, max_gap = 0;
    uint32_t epoch = 0;
    void pump(double now, const net::PlayerState& state) {
        net.update(now, state);
        if (net.server_epoch() != epoch) {
            if (epoch) ++reconnects;
            epoch = net.server_epoch();
            replica.clear();
        }
        std::vector<uint8_t> bytes, ack;
        while (net.take_snapshot(bytes)) {
            ack.clear();
            if (!replica.receive(bytes.data(), bytes.size(), ack)) { ++invalid; continue; }
            if (last_snapshot >= 0) max_gap = std::max(max_gap, now - last_snapshot);
            last_snapshot = now;
            ++snapshots;
            if (!ack.empty()) net.send_snapshot_ack(ack.data(), ack.size());
        }
        replica.advance(net.session_ms());
        net.take_events();
        while (net.take_join_state(bytes)) {}
    }
};

int number(const char* text) {
    int n = 0;
    const auto end = text + std::strlen(text);
    auto result = std::from_chars(text, end, n);
    return result.ec == std::errc{} && result.ptr == end ? n : -1;
}

net::PlayerState walker(int i, double now, bool spread, bool away) {
    net::PlayerState p{};
    p.health = 100;
    p.flags = net::kFlagGround;
    p.weapon = 3;
    const float t = float(now) * .85f + i * .29f;
    p.px = 1623.f + float(i % 20 - 10) * 1.24f + .38f * std::sin(t);
    p.py = 42.925f;
    p.pz = 568.f - (i / 20) * 1.65f + .45f * std::cos(t);
    p.vx = .38f * .85f * std::cos(t);
    p.vz = -.45f * .85f * std::sin(t);
    p.yaw = std::atan2(p.vx, -p.vz);
    if (spread || away) {
        // Small groups at the filling station, the airfield, the quarry and the town.
        constexpr float hubs[][3] = {{1623,42.925f,568},{1200,67,-450},{-420,93,390},{1916,49.5f,2715}};
        const auto& hub = hubs[away ? 3 : i % 4];
        p.px += hub[0] - 1623; p.py = hub[1]; p.pz += hub[2] - 568;
    }
    return p;
}
} // namespace

int run_crowd(int argc, char** argv) {
    using namespace vibe;
    using Clock = std::chrono::steady_clock;
    const int port = argc > 2 ? number(argv[2]) : 0;
    const int count = argc > 3 ? number(argv[3]) : 200;
    const int seconds = argc > 4 ? number(argv[4]) : 20;
    const bool spread = argc == 6 && std::strcmp(argv[5], "spread") == 0;
    const bool arrival = argc == 6 && std::strcmp(argv[5], "arrival") == 0;
    const bool dedicated = argc == 6 && std::strcmp(argv[5], "dedicated") == 0;
    const int others = dedicated ? count-1 : count;
    if (port < 1 || port > 65535 || count < 1 || count > net::kMaxPlayers - !dedicated || seconds < 6 ||
        seconds > 3600 || argc > 6 || (argc == 6 && !spread && !arrival && !dedicated) ||
        (arrival && (count<2 || seconds<15))) {
        std::puts("vibe_server --crowd <loopback port> [clients=200] [seconds=20] [spread|arrival|dedicated]");
        return 2;
    }
    const net::Session::Direct target{false, "127.0.0.1:" + std::to_string(port)};
    std::vector<std::unique_ptr<Observer>> peers;
    const auto start = Clock::now();
    int tick = 0, good = 0, samples = 0;
    int struck=-1, matching=0;
    uint8_t paint=0;
    bool separated=false, leaked=false;
    double next_report = 1.;
    uint64_t prior_rx = 0, prior_tx = 0;
    for (;;) {
        const double now = std::chrono::duration<double>(Clock::now() - start).count();
        // Ramp joins over two seconds to exercise late arrivals.
        while (int(peers.size()) < std::min(count, 1 + int(now * count / 2.))) {
            auto& peer = peers.emplace_back(std::make_unique<Observer>());
            if (!peer->net.start("Visitor" + std::to_string(peers.size()), nullptr, &target)) return 3;
        }
        // Move the distant witnesses just after a report, without
        // reconnecting them or resetting any observer's world history.
        const bool apart = arrival && next_report <= 10.;
        for (int i = 0; i < int(peers.size()); ++i)
            peers[i]->pump(now, walker(i,now,spread,apart && i>=count/2));
        if (now >= next_report) {
            ++next_report;
            int live = 0, rosters = 0, fresh_min = count, snapshots = 0, bad = 0, observers = 0, reconnects = 0;
            uint64_t rx = 0, tx = 0;
            double gap = 0;
            // Count observers that decoded the same person ID and appearance
            // in each district. Compare positions at their actual display times.
            struct Seen { int n = 0; glm::vec3 first{}; float drift = 0; };
            std::map<uint32_t, Seen> people[4];
            std::vector<server::Shown> shown;
            for (size_t i = 0; i < peers.size(); ++i) {
                auto& p = *peers[i];
                live += p.net.role() == net::Role::Client;
                rosters += int(p.net.players().size()) == others;
                int fresh = 0;
                for (auto& remote : p.net.players()) fresh += remote.fresh;
                fresh_min = std::min(fresh_min, fresh);
                rx += p.net.stats().rx_bytes; tx += p.net.stats().tx_bytes;
                snapshots += p.snapshots; bad += p.invalid;
                reconnects += p.reconnects;
                gap = std::max(gap, p.max_gap);
                shown.clear();
                p.replica.sample(p.net.session_ms(), server::Cls::View, shown);
                bool saw_person = false;
                for (const auto& s : shown) {
                    npc::View view;
                    if (!server::unpack_view(s, view)) { ++bad; continue; }
                    if (arrival && i==0 && struck<0 && view.kind==npc::Kind::Car &&
                        !view.hidden && p.net.traffic().find(s.id,view.look)) {
                        struck=s.id;
                        paint=view.look;
                    }
                    if (view.kind != npc::Kind::Person || view.hidden) continue;
                    saw_person = true;
                    const size_t group = spread ? i%4 : size_t(apart && int(i)>=count/2);
                    auto& seen = people[group][(uint32_t(s.id) << 8) | view.look];
                    if (!seen.n++) seen.first = view.pos;
                    seen.drift = std::max(seen.drift, glm::distance(seen.first, view.pos));
                }
                observers += saw_person && now - p.last_snapshot < 1.2;
            }
            int shared = 0;
            if (arrival) {
                const auto* ref = peers.front()->net.traffic().find(struck,paint);
                int same=0, distant=0;
                for (size_t i=0; i<peers.size(); ++i) {
                    const auto* e=peers[i]->net.traffic().find(struck,paint);
                    if (e && int(i)>=count/2) ++distant;
                    if (e && ref && ref->shape.bytes==e->shape.bytes &&
                        ref->shape.lying==e->shape.lying && ref->shape.roll==e->shape.roll &&
                        ref->shape.pitch==e->shape.pitch) ++same;
                }
                if (apart && distant) leaked=true;
                if (apart && same==count/2 && !distant) separated=true;
                if (!apart) matching = same==count ? matching+1 : 0;
                std::printf("[crowd] crash view=%d matching=%d arrivals=%d apart=%d\n",
                            struck,same,distant,int(apart));
            }
            for (const auto& district : people) {
                int agreement = 0;
                for (const auto& [id, seen] : district)
                    if (seen.drift < .75f) agreement = std::max(agreement, seen.n);
                shared += agreement;
            }
            std::printf("[crowd] t=%.1f connected=%d rosters=%d min_fresh=%d observers=%d shared=%d snapshots=%d bad=%d reconnects=%d gap=%.3f rx=%llu tx=%llu\n",
                now, live, rosters, fresh_min, observers, shared, snapshots, bad, reconnects, gap,
                (unsigned long long)(rx - prior_rx), (unsigned long long)(tx - prior_tx));
            std::fflush(stdout);
            prior_rx = rx; prior_tx = tx;
            if (now >= 5.) {
                ++samples;
                if (live == count && rosters == count && fresh_min == others && observers == count &&
                    shared == count && !bad && !reconnects) ++good;
            }
            if (now >= seconds) break;
        }
        ++tick;
        std::this_thread::sleep_until(start + std::chrono::microseconds(1'000'000LL * tick / 30));
    }
    size_t max_bytes = 0, sum_bytes = 0;
    for (const auto& peer : peers) {
        max_bytes = std::max(max_bytes, peer->replica.history_bytes());
        sum_bytes += peer->replica.history_bytes();
    }
    std::printf("[crowd] history mean=%zu bytes peak=%zu bytes peak_slots=%zu possible_keys=%zu\n",
        sum_bytes / peers.size(), max_bytes, max_bytes / server::Replica::history_stride(),
        size_t(server::Cls::Count) * server::kIdMax);
    std::printf("[crowd] complete samples=%d/%d clients=%d ticks=%d\n", good, samples, count, tick);
    if (arrival && (!separated || leaked || matching<3)) return 1;
    return samples >= 2 && good == samples ? 0 : 1;
}
