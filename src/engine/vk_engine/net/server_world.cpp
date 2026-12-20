// THE GAME'S SIDE OF THE SERVER MODULE (2026-12-03; src/server/server.h says what the module is).
//
// One server::World in this process. On the HOST, and on a machine that plays alone, the server::Server
// here decides it: the one space of all vehicles is its space (vehicle_space_world.cpp), the lights and the
// booms are stepped by it (signals.cpp, gates.cpp call step_lights / step_gates in their place in the frame),
// the sharks swim in its world (sharks.cpp). Ten times a second the host makes every client its own packet
// (server::ClientRep: what is near THAT client, under a budget) from Server::entities.
// A CLIENT steps nothing of it: the packets go into a server::Replica, and each frame the world as it is
// shown now is put into npc::World::show and into the same server::World (server::show) - the game draws
// from the same places either way.
// Also here: the session's list of craters (every machine digs only near its own eye), what a late joiner is
// told, and the fleets' own bytes sent less often to a client that is far from them.
// VIBE_LOG_NET=1: the line "[netaudit] ... repl ..." once a second (net_audit.cpp).
#include "engine/vk_engine/server_world.h"

#include "engine/log.h"
#include "engine/jobs.h"
#include "engine/net/net.h"
#include "engine/net/car_interest.h"
#include "server/wire.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace vibe {

namespace {
struct Hole { glm::vec3 pos{0.0f}; float size = 0.0f; bool dug = false; };
struct Glue {
    server::World   world;
    server::Server  server{world};
    server::Replica replica;
    std::map<uint32_t, server::ClientRep> reps;
    struct Delivery { server::ClientRep* rep = nullptr; std::vector<uint8_t> packet; };
    std::vector<Delivery> deliveries;
    net::JoinEpochs epochs;
    std::vector<std::pair<uint32_t, server::Viewer>> clients;
    double rep_us = 0.0; uint64_t rep_n = 0; double a_us = 0.0; uint64_t a_n = 0;      // (what the clients' packets cost to make)
    std::vector<server::Ent> ents;
    float  send_acc = 0.0f;
    bool   was_client = false;
    uint32_t server_epoch = 0;
    uint64_t tx_bytes = 0, tx_packets = 0, rx_bytes = 0, rx_packets = 0, damaged = 0, fleet_bytes = 0;
    uint64_t a_tx = 0, a_txp = 0, a_rx = 0, a_rxp = 0, a_fleet = 0;      // (as the audit last saw them)
    std::vector<Hole> holes;
    struct FleetSent { double last = -1e9; uint64_t same = 0; };
    std::map<uint64_t, FleetSent> fleets;
    void forget_client(uint32_t id) {
        reps.erase(id);
        std::erase_if(fleets, [id](const auto& pair) { return uint32_t(pair.first) == id; });
    }
};
Glue& G() { static Glue g; return g; }
Hole* hole_at(Glue& g, glm::vec3 pos) {
    for (Hole& h : g.holes) if (glm::distance(glm::vec2(h.pos.x, h.pos.z), glm::vec2(pos.x, pos.z)) < 2.0f) return &h;
    return nullptr;
}
constexpr size_t kHolesKept = 256;
}  // namespace

server::World&  srv_world() { return G().world; }
server::Server& srv() { return G().server; }

void srv_host_send(net::Session& net, const std::vector<std::pair<uint32_t, server::Viewer>>& clients, npc::World* npc, float dt) {
    Glue& g = G();
    g.was_client = false;
    // Drop old bases before handling ACKs, even between two world ticks.
    // A briefly invisible viewer still owns the same active connection.
    g.epochs.prune([&](uint32_t id) { return net.player_epoch(id); },
                   [&](uint32_t id) { g.forget_client(id); });
    for (const auto& c : clients) {
        if (g.epochs.renewed(c.first, net.player_epoch(c.first))) {
            g.forget_client(c.first);
            log::infof("[server] client %08X joined anew: what he is told begins anew", c.first);
        }
    }
    g.clients = clients;
    g.server.attach(npc);
    if(npc && !npc->replica() && net.checkpoint_due()) net.send_checkpoint(srv().checkpoint(*npc));
    uint32_t from = 0;
    std::vector<uint8_t> m;
    while (net.take_snapshot_ack(from, m)) {
        auto it = g.reps.find(from);
        if (it != g.reps.end() && !it->second.ack(m.data(), m.size())) ++g.damaged;
    }
    g.send_acc += dt;
    if (g.send_acc < 0.1f) return;
    g.send_acc = std::min(g.send_acc - 0.1f, 0.1f);
    if (clients.empty()) return;
    const double now = net.session_ms();
    g.ents.clear();
    g.server.entities(g.ents, uint32_t(now));
    if (npc && !npc->replica()) {
        const auto& views = npc->state();
        net.traffic().follow([&](uint16_t id,uint8_t look,glm::vec3& at) {
            if (id >= views.size()) return false;
            const auto& car = views[id];
            if (car.hidden || car.kind != npc::Kind::Car || car.look != look ||
                (car.style & npc::kCarCarried)) return false;
            at = car.pos;
            return true;
        },[&](int id) {
            // A remote rollover still displaces its driver when the host
            // has no rendering slot for this car.
            npc->kill(id);
        });
        for (const auto& [id,viewer] : clients) net.send_traffic(id,viewer.eye);
    }
    const uint32_t stamp = g.server.stamp_ms(uint32_t(now));
    // VIBE_NET_TRACE_VIEW=<n>[,<n>..]: the host logs those views every step of the world's packets - as the world has them and as the clients are told them (a car that leaps on a client: which of the two leaps)
    static const std::vector<int> trace = [] { std::vector<int> v; if (const char* e = std::getenv("VIBE_NET_TRACE_VIEW")) for (const char* q = e; q && *q;) { v.push_back(std::atoi(q)); q = std::strchr(q, ','); if (q) ++q; } return v; }();
    if (!trace.empty() && npc && !npc->replica()) {
        const std::vector<npc::View>& vs = npc->state();
        for (const server::Ent& e : g.ents) {
            if (e.cls != server::Cls::View || std::find(trace.begin(), trace.end(), int(e.id)) == trace.end() || size_t(e.id) >= vs.size()) continue;
            const npc::View& v = vs[e.id];
            log::infof("[nettrace] t=%u view %d world (%.2f, %.2f, %.2f) yaw %.3f %.2f m/s | told (%.2f, %.2f, %.2f) yaw %.3f %.2f m/s turn %.3f grade %.3f accel %.1f", stamp, int(e.id),
                       double(v.pos.x), double(v.pos.y), double(v.pos.z), double(v.yaw), double(v.speed), double(e.pos.x), double(e.pos.y), double(e.pos.z), double(e.yaw), double(e.speed), double(e.turn), double(e.grade), double(e.accel));
        }
    }
    static const uint32_t kbit = [] { const char* e = std::getenv("VIBE_NET_KBIT"); return e ? uint32_t(std::max(8, std::atoi(e))) : 0u; }();      // VIBE_NET_KBIT=<n>: each client's rate for the world's packets in kbit/s (64 unless set; server/replication.h set_budget)
    // Each viewer has one independent ACK history. Resolve the map on the
    // owning thread before workers read the world. ENet also stays here.
    const auto t0 = std::chrono::steady_clock::now();
    g.deliveries.resize(clients.size());
    for (size_t i = 0; i < clients.size(); ++i) {
        auto [it, fresh] = g.reps.try_emplace(clients[i].first);
        if (fresh && kbit) it->second.set_budget(kbit * 1000u);
        it->second.set_large_session(clients.size() >= 16);
        g.deliveries[i].rep = &it->second;
    }
    auto encode = [&](int first, int end) {
        for (int i = first; i < end; ++i) {
            auto& d = g.deliveries[i];
            if (!d.rep->build(g.ents, clients[i].second, stamp, now, d.packet)) d.packet.clear();
        }
    };
    if (clients.size() >= 16) jobs::parallel_for(int(clients.size()), 8, encode);
    else encode(0, int(clients.size()));
    g.rep_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    g.rep_n += clients.size();
    for (size_t i = 0; i < clients.size(); ++i) {
        const auto& pkt = g.deliveries[i].packet;
        if (pkt.empty()) continue;
        net.send_snapshot(clients[i].first, pkt.data(), pkt.size());
        g.tx_bytes += pkt.size(); ++g.tx_packets;
    }
}

void srv_client_take(net::Session& net, float dt, std::vector<npc::View>& views) {
    Glue& g = G();
    if (!g.was_client || g.server_epoch != net.server_epoch()) {
        g.was_client = true;
        g.server_epoch = net.server_epoch();
        g.replica.clear(); g.reps.clear(); g.world.sharks.s.clear();
        g.clients.clear(); g.fleets.clear(); g.epochs = {};
    }
    std::vector<uint8_t> m, ack;
    while (net.take_snapshot(m)) {
        ack.clear();
        g.rx_bytes += m.size(); ++g.rx_packets;
        if (!g.replica.receive(m.data(), m.size(), ack)) { ++g.damaged; continue; }
        if (!ack.empty()) net.send_snapshot_ack(ack.data(), ack.size());
    }
    const double now = net.session_ms();
    g.replica.advance(now);
    std::vector<server::Shown> sh;
    g.replica.sample(now, server::Cls::View, sh);
    server::views_from_shown(sh, views);
    server::show(g.world, g.replica, now, dt);
}

void srv_background(net::Session& net,npc::World* npc,float dt) {
    if (!npc || dt<=0) return;
    if (net.role()==net::Role::Client) {
        std::vector<npc::View> shown;
        srv_client_take(net,dt,shown);
        npc->show(shown);
    } else if (net.role()==net::Role::Host) {
        if (npc->replica()) {
            srv_host_gone();
            if (!srv().take_over(*npc,net.take_checkpoint())) return;
        }
        std::vector<std::pair<uint32_t,server::Viewer>> clients;
        std::vector<server::PlayerIn> players;
        for (const auto& peer:net.players()) if (peer.fresh) {
            const auto& s=peer.state;
            server::Viewer v;
            v.eye={s.px,s.py,s.pz}; v.vel={s.vx,s.vy,s.vz};
            v.look={std::sin(s.yaw),-std::cos(s.yaw)};
            clients.emplace_back(peer.id,v);
            server::PlayerIn player;
            player.id=peer.id; player.eye=v.eye; player.look=v.look; player.vel=v.vel;
            player.on_foot=!s.ride_key; player.feet=v.eye-glm::vec3(0,.9f,0);
            player.in_water=(s.flags & net::kFlagSwim)!=0;
            players.push_back(player);
        }
        srv().attach(npc);
        srv().set_players(std::move(players));
        srv().step(dt);
        srv_host_send(net,clients,npc,dt);
    }
}

void srv_host_gone() { G().was_client = false; G().replica.clear(); }

void srv_send_fleet(net::Session& net, int fleet, const std::vector<uint8_t>& bytes, const std::vector<glm::vec3>& where, float near_r) {
    Glue& g = G();
    if (bytes.empty()) return;
    const double now = net.session_ms();
    uint64_t hash = 1469598103934665603ull;
    for (uint8_t b : bytes) { hash ^= b; hash *= 1099511628211ull; }
    for (const auto& c : g.clients) {
        // (how often: every call to a client who can see one of them - within near_r; once a second within
        //  3.5 x that, where they are a dot; every four seconds beyond, only so that it knows what they do
        //  when it comes nearer)
        float d = where.empty() ? 0.0f : 1e9f;
        for (const glm::vec3& p : where) d = std::min(d, glm::distance(glm::vec2(p.x, p.z), glm::vec2(c.second.eye.x, c.second.eye.z)));
        const double every = d < near_r ? 0.0 : d < near_r * 3.5f ? 1000.0 : 4000.0;
        auto& [last, same] = g.fleets[(uint64_t(fleet) << 32) | c.first];
        if (now - last < every && now >= last) continue;
        // (nothing changed - they all stand: told three times, for a lost one, then only every two seconds.
        //  Ten parked ambulances beside a client were 3.3 kB/s of the same bytes.)
        const uint64_t tag = hash << 2;
        if ((same & ~uint64_t(3)) == tag) {
            if ((same & 3u) >= 3u && now - last < 2000.0 && now >= last) continue;
            if ((same & 3u) < 3u) ++same;
        } else same = tag | 1u;
        last = now;
        if (fleet == 0) net.send_medic(bytes.data(), bytes.size(), c.first);
        else if (fleet == 1) net.send_quarry(bytes.data(), bytes.size(), c.first);
        else if (fleet == 3) net.send_works(bytes.data(), bytes.size(), c.first);
        else net.send_taxi(bytes.data(), bytes.size(), c.first);
        g.fleet_bytes += bytes.size() + 1;
    }
}

// ---- the craters ----
bool srv_crater_made(glm::vec3 pos, float size) {
    Glue& g = G();
    if (Hole* h = hole_at(g, pos)) { const bool grew = size > h->size * 1.3f; h->dug = true; if (grew) h->size = size; return grew; }
    g.holes.push_back({ pos, size, true });
    if (g.holes.size() > kHolesKept) g.holes.erase(g.holes.begin());
    return true;
}
void srv_crater_told(glm::vec3 pos, float size) {
    Glue& g = G();
    if (!std::isfinite(pos.x + pos.y + pos.z) || !(size >= 0.6f && size < 100.0f)) return;
    if (Hole* h = hole_at(g, pos)) { if (size > h->size * 1.3f) { h->size = size; h->dug = false; } return; }
    g.holes.push_back({ pos, size, false });
    if (g.holes.size() > kHolesKept) g.holes.erase(g.holes.begin());
}
// (the road works made it good: no machine digs it any more, a late joiner is not told of it)
void srv_crater_filled(glm::vec3 pos) {
    Glue& g = G();
    for (size_t i = g.holes.size(); i-- > 0;) if (glm::distance(glm::vec2(g.holes[i].pos.x, g.holes[i].pos.z), glm::vec2(pos.x, pos.z)) < 6.0f) g.holes.erase(g.holes.begin() + long(i));
}
bool srv_crater_due(glm::vec3 eye, glm::vec3& pos, float& size) {
    for (Hole& h : G().holes) {
        if (h.dug || glm::distance(h.pos, eye) > 340.0f) continue;
        h.dug = true; pos = h.pos; size = h.size;
        return true;
    }
    return false;
}

// ---- what a late joiner has missed: 'J', 2, the craters (count; each: place in cm, size in cm); then the engine's
//      (engine/net/join_state.h: fallen roadside things, destroyed AA vehicles, the aircraft's damage - multiplayer.cpp) ----
void srv_join_bytes(std::vector<uint8_t>& out) {
    const Glue& g = G();
    out.clear();
    server::Writer w(out);
    w.u8('J'); w.u8(2);
    w.u16(uint32_t(g.holes.size()));
    for (const Hole& h : g.holes) {
        w.s24(server::q_cm(h.pos.x)); w.s24(server::q_cm(h.pos.y)); w.s24(server::q_cm(h.pos.z));
        w.u16(uint32_t(std::clamp(std::lround(h.size * 100.0f), 0L, 65535L)));
    }
}
size_t srv_join_take(const uint8_t* data, size_t n) {
    server::Reader r(data, n);
    if (r.u8() != 'J' || r.u8() != 2) return 0;
    const uint32_t count = r.u16();
    if (!r.ok() || count > kHolesKept || r.left() < size_t(count) * 11) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        glm::vec3 p;
        p.x = server::cm_m(r.s24()); p.y = server::cm_m(r.s24()); p.z = server::cm_m(r.s24());
        const float size = float(r.u16()) * 0.01f;
        srv_crater_told(p, size);
    }
    log::infof("[net] joined late: %u craters of this session told (dug when the eye comes near)", count);
    return n - r.left();
}

std::string srv_audit() {
    Glue& g = G();
    char b[720];
    std::string o;
    if (g.was_client) {
        std::snprintf(b, sizeof(b), "client: %zu entities known, %llu B/s in %llu packets, %llu damaged; %zu holes told",
                      g.replica.known(), (unsigned long long)(g.rx_bytes - g.a_rx), (unsigned long long)(g.rx_packets - g.a_rxp), (unsigned long long)g.damaged, g.holes.size());
        o = b;
    } else if (!g.reps.empty()) {
        std::snprintf(b, sizeof(b), "host: %zu entities in the world, snapshots %llu B/s in %llu packets, fleets %llu B/s;",
                      g.ents.size(), (unsigned long long)(g.tx_bytes - g.a_tx), (unsigned long long)(g.tx_packets - g.a_txp), (unsigned long long)(g.fleet_bytes - g.a_fleet));
        o = b;
        for (const auto& r : g.reps) {
            const server::ClientRep::Stats& s = r.second.stats();
            std::snprintf(b, sizeof(b), " client %u: told %u (near %u, mid %u, far %u), has %u, last packet %u sent %u left out; so far %llu records in %llu packets (%llu motions, %llu slow parts, %llu named; motions of people / cars: new %llu / %llu, place %llu / %llu, heading %llu / %llu, stop-go %llu / %llu, cut %llu / %llu, again %llu / %llu)", r.first, s.relevant, s.band[0], s.band[1], s.band[2], s.known, s.sent, s.waiting,
                          (unsigned long long)s.ents, (unsigned long long)s.packets, (unsigned long long)s.motions, (unsigned long long)s.slows, (unsigned long long)s.names,
                          (unsigned long long)s.why[0][0], (unsigned long long)s.why[0][1], (unsigned long long)s.why[1][0], (unsigned long long)s.why[1][1], (unsigned long long)s.why[2][0], (unsigned long long)s.why[2][1],
                          (unsigned long long)s.why[3][0], (unsigned long long)s.why[3][1], (unsigned long long)s.why[4][0], (unsigned long long)s.why[4][1], (unsigned long long)s.why[5][0], (unsigned long long)s.why[5][1]);
            o += b;
        }
        std::snprintf(b, sizeof(b), " a client's packet costs %.1f us to make", g.rep_n > g.a_n ? (g.rep_us - g.a_us) / double(g.rep_n - g.a_n) : 0.0);
        o += b;
        g.a_us = g.rep_us; g.a_n = g.rep_n;
    }
    g.a_tx = g.tx_bytes; g.a_txp = g.tx_packets; g.a_rx = g.rx_bytes; g.a_rxp = g.rx_packets; g.a_fleet = g.fleet_bytes;
    return o;
}

}  // namespace vibe
