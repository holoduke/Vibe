// LAN multiplayer session - see net.h for the model.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <enet/enet.h>
#include <iphlpapi.h>

#include "engine/net/net.h"
#include "engine/net/player_authority.h"
#include "engine/net/handoff.h"
#include "engine/net/car_interest.h"
#include "engine/net/debris_rest.h"
#include "engine/net/block_delta.h"
#include "engine/net/version_notice.h"
#include "engine/net/car_clock.h"
#include "engine/net/crash_sync.h"

#include <map>
#include <future>
#include "engine/log.h"

#include <algorithm>
#include <charconv>
#include <unordered_map>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>

namespace vibe::net {

namespace {

#pragma pack(push, 1)
struct Beacon     { char magic[4]; uint8_t ver; uint8_t role; uint8_t nplayers; uint16_t port; uint32_t id; };
// (protocol 60, player_stream.h: kMsgState - a client's own state - and kMsgSnap - the other players' - are this head and
//  the bits of PlayerFeed::build: differences to what the receiver acknowledged, each receiver at his own rate)
struct MsgPsHdr   { uint8_t type; uint32_t t; };
// Per entry: up to 50 header bits, an 18-bit change mask and 3 mode bits.
constexpr size_t kMaxPsBytes = sizeof(MsgPsHdr) + 8 + size_t(kPsSlots) * (sizeof(PackedState) + 9);
static_assert(kMaxPsBytes <= 1200);
constexpr uint8_t kStateWithReceipt = 0x81, kCompactSnap = 0x82;
constexpr uint8_t kTrafficShape = 0x83;
struct MsgEvent   { uint8_t type; Event e; };
struct MsgHello   { uint8_t type; uint32_t id; char name[16]; };
struct MsgWorld   { uint8_t type; WorldState w; };
struct MsgCar     { uint8_t type; uint32_t id; uint32_t t; uint8_t t_frac; PackedCar c; };      // (t_frac: 1/256 ms)
struct MsgPlane   { uint8_t type; uint32_t id; PackedPlane p; };                                // (id: its flyer)
#pragma pack(pop)

// Is this state of a players' car for client `peer` to go to him now (car_interest.h)? A client whose place is not
// known yet gets everything.
static bool car_for_peer(CarInterest& ci, const PsView& eye, uint32_t peer, const PackedCar& c, double now_s) {
    const float x=eye.p[0]-c.p[0], y=eye.p[1]-c.p[1], z=eye.p[2]-c.p[2];
    const float dist=eye.known ? std::sqrt(x*x+y*y+z*z) : 0.f;
    // (where it is and how it stands: the place's three floats and the attitude's four numbers, as they are on the wire)
    // (... and how it looks: its flags but the two that are no look - who drives, a jump - and its own work's byte)
    uint8_t pose[kCarLookBytes];
    car_look_bytes(c.p, c.q, uint8_t(c.flags & kCarLights), c.extra, pose);
    return ci.pass(peer, c.key ? c.key : uint16_t(0xFF00u | c.car), dist, pose, sizeof(pose), (c.flags & kCarDriven) != 0, (c.flags & kCarTeleport) != 0, now_s * 1000.0);
}

static_assert(int(Event::NpcFire) == kEventNpcFire, "car_interest.h names the kind of an armed NPC's shot");

enum : uint8_t { kMsgState = 1, kMsgSnap = 2, kMsgEvent = 3, kMsgHello = 4, kMsgWorld = 5, kMsgCar = 6, kMsgNpc = 7, kMsgCarDamage = 8, kMsgPlane = 9, kMsgMedic = 10, kMsgQuarry = 11, kMsgTaxi = 12, kMsgSnapshot = 13, kMsgSnapshotAck = 14, kMsgJoin = 15, kMsgWorks = 16, kMsgCarClock = 17, kMsgCrash = 18, kMsgSky = 19, kMsgBoats = 20, kMsgAdjust = 21, kMsgStandby = 22 };      // (7 was the whole NPC world as one block: gone with protocol 26)
constexpr uint8_t kVersion = kProtocolVersion;
constexpr uint32_t kDirectHello = 0x56490200u | uint32_t(kVersion);
// Discovery clients offer compact snapshots in ENet's connect data. An
// older LAN host ignores the offer and continues to send ordinary snapshots.
constexpr uint32_t kLanReceipts = 0x56490300u | uint32_t(kVersion);

// VIBE_NET_PORT=<n>: another discovery port (game ports follow it), so test instances on a
// machine or a network do not meet games that are being played.
uint16_t discovery_port() {
    static const uint16_t p = [] { const char* e = std::getenv("VIBE_NET_PORT"); const int v = e ? std::atoi(e) : 0; return uint16_t(v > 1024 && v < 65000 ? v : kDiscoveryPort); }();
    return p;
}
uint16_t game_port() { return uint16_t(discovery_port() == kDiscoveryPort ? kGamePort : discovery_port() + 1); }

}  // namespace

struct Session::Impl {
    bool fixed = false, listener = false, dedicated = false;
    bool offer_receipts = true, send_receipts = false;
    ENetAddress endpoint{};
    std::unordered_map<uint32_t, size_t> by_id;
    std::unordered_map<uint32_t, ENetPeer*> peer_by_id;
    std::vector<PlayerRx::Got> got;
    std::vector<uint32_t> alive;
    std::vector<uint8_t> player_packet;
    struct DamageCopy { std::vector<uint8_t> bytes; double sent = -1e9; uint32_t serial = 0; };
    std::unordered_map<uint16_t, DamageCopy> damage;
    // The last accepted pose stays available between slow parked updates.
    // Restrict the cache to the same number of keys as the remote car list.
    std::unordered_map<uint16_t,MsgCar> poses;
    void remember_car(const MsgCar& m) {
        if (!m.c.key) return;
        if (poses.size() >= 4*kMaxCars && !poses.contains(m.c.key)) {
            const auto oldest = std::min_element(poses.begin(),poses.end(),
                [](const auto& a, const auto& b) { return a.second.t < b.second.t; });
            damage.erase(oldest->first);
            poses.erase(oldest);
        }
        poses[m.c.key] = m;
    }
    TrafficDamage traffic;
    ENetHost* host = nullptr;
    uint16_t  port = 0;
    SOCKET    disc = INVALID_SOCKET;
    ENetPeer* server = nullptr;            // client / connecting: the host
    bool      enet_ok = false;
    double    t0 = -1.0;                   // local origin of the millisecond clock
    double    offset_ms = 0.0;             // client: host clock - local clock (ClockOffset::value)
    bool      have_offset = false;
    ClockOffset clock;
    CarClock car_clock;
    CrashAuthority authority;
    PlayerAuthority players;
    Handoff standby;
    uint32_t standby_id=0, generation=0;
    double next_checkpoint=0;
    uint32_t standby_epoch=0;
    std::shared_ptr<const Handoff::Bytes> base;
    std::future<Handoff::Bytes> encoding;
    Handoff::Bytes sending;
    size_t cursor=0;
    void reset_transfer() {
        standby_id=standby_epoch=0;
        base.reset(); sending.clear(); cursor=0;
        next_checkpoint=0;
    }
    void pump_transfer(double now) {
        if(encoding.valid() && encoding.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            auto bytes=encoding.get();
            if(!standby_id) return;
            sending=std::move(bytes); cursor=0;
            if(sending.empty()) {reset_transfer();return;}
            if(++generation==0) ++generation;
            if(generation==1 || std::getenv("VIBE_LOG_NET"))
                log::infof("[net] standby %08X: %zu bytes from %zu",standby_id,sending.size(),base->size());
        }
        if(sending.empty()) return;
        auto peer=peer_of(standby_id);
        if(!peer || connections.epoch(standby_id)!=standby_epoch) {reset_transfer();return;}
        // Separate reliable sequence from shots and doors. Pace the initial
        // route archive across frames instead of flooding the receiver.
        for(int i=0;i<6 && peer->reliableDataInTransit<60000;++i) {
            Handoff::Header h{generation,uint32_t(cursor),uint32_t(sending.size())};
            uint8_t buf[sizeof(h)+Handoff::page];
            auto n=std::min(Handoff::page,sending.size()-cursor);
            std::memcpy(buf,&h,sizeof(h));
            std::memcpy(buf+sizeof(h),sending.data()+cursor,n);
            send_block(kMsgStandby,buf,sizeof(h)+n,standby_id,true);
            cursor+=n;
            if(cursor==sending.size()) {
                sending.clear(); next_checkpoint=std::max(next_checkpoint,now+.1); break;
            }
        }
    }
    std::vector<uint8_t> promoted;
    PlayerState correction{};
    bool corrected=false;
    std::deque<CrashDecision> crashes;
    uint32_t last_crash=0;
    void reset_crashes() { authority={}; crashes.clear(); last_crash=0; }
    void accept(const CrashDecision& d) {
        if (d.sequence<=last_crash || !d.valid()) return;
        last_crash=d.sequence;
        if (crashes.size()==64) crashes.pop_front();
        crashes.push_back(d);
        static const bool trace=std::getenv("VIBE_LOG_CRASH4")!=nullptr;
        if (trace) log::infof("[netcrash] %u tick %u drivers %u %u closing %.2f impulse %.0f %.0f",d.sequence,d.stamp,d.driver[0],d.driver[1],d.closing,d.impulse[0],d.impulse[1]);
    }
    double    clock_last_ms = 0.0;
    double    next_send = 0.0, next_snap = 0.0, next_beacon = 0.0, next_addr = 0.0;
    double    connect_deadline = 0.0, retry_after = 0.0;
    std::vector<uint32_t> bcast;           // broadcast addresses (network order)
    struct Seen { uint32_t id, ip; uint16_t port; uint8_t role, n; double t; };
    std::vector<Seen> seen;
    double full_until = 0.0;
    // (ev_t0 / ev_n: events this peer sent in the current second - a flood is dropped)
    struct PeerInfo { ENetPeer* peer; uint32_t id; char name[16]; double ev_t0 = 0.0; int ev_n = 0; double rocket_t = -1e9, strike_t = -1e9, last_clock = -1e9; };
    // (rocket_t / strike_t: when this peer last restarted the rocket or called an airstrike - each
    //  restarts a long simulation or adds a flight on every machine, so at most one per 0.4 s)
    std::vector<PeerInfo> peers;           // host: the connected clients
    // (host: who drives each car now - the last machine that sent the car's state with the driven flag,
    //  and when. While somebody drives a car, nobody else's state or damage for it is taken: a client
    //  could put any car anywhere and throw its driver out, or wreck it)
    // (2026-12-05 late, protocol 37: kept by the car's KEY - net_state.h car_key_* - not by its number in a list
    //  each machine builds itself; car_seen: the car's entry, or the stalest one reused)
    struct CarOwner { uint16_t key = 0; uint32_t id = 0; double t = -1e9; bool driven = false; };
    CarOwner car_owner[kMaxPlayers];
    const CarOwner* car_owner_of(uint16_t key) const {
        for (const CarOwner& o : car_owner) if (o.key == key && key != 0) return &o;
        return nullptr;
    }
    bool car_taken_by_other(uint16_t key, uint32_t who, double now, bool driving = false) const {
        const CarOwner* p = car_owner_of(key);
        if (!p) return false;
        const CarOwner& o = *p;
        // Simultaneous entry uses the same lower-id tie break as jeep_net_receive.
        // Parked updates and damage can never displace a driver.
        return o.driven && o.id && o.id != who && now - o.t < 1.0 && (!driving || o.id < who);
    }
    void car_seen(uint16_t key, uint32_t who, bool driven, double now) {
        if (key == 0) return;
        CarOwner* pick = const_cast<CarOwner*>(car_owner_of(key));
        if (!pick) {
            pick = &car_owner[0];
            for (CarOwner& c : car_owner) if (c.t < pick->t) pick = &c;
            if (driven) *pick = CarOwner{}; else return;      // (a car nobody drives needs no entry)
            pick->key = key;
        }
        CarOwner& o = *pick;
        if (driven) { o.id = who; o.t = now; o.driven = true; }
        else if (o.id == who) { o.t = now; o.driven = false; }
    }
    // (2026-12-13, protocol 57 - car_interest.h: which of the players' cars' states are worth each client's bytes)
    CarInterest car_interest;
    // (block_delta.h: the fleets' blocks go as what changed against the block each client got last - by kind and client)
    std::map<uint64_t, std::vector<uint8_t>> fleet_prev;
    void send_fleet(uint8_t type, const uint8_t* data, size_t size, uint32_t to) {
        std::vector<uint8_t> out;
        if (!to) {      // (to everybody: the whole block, and nobody's last one is known any more)
            for (auto it = fleet_prev.begin(); it != fleet_prev.end();) it = uint8_t(it->first >> 32) == type ? fleet_prev.erase(it) : std::next(it);
            block_encode({}, data, size, out);
        } else {
            if (!peer_of(to)) return;      // (not connected yet: nothing goes, nothing is remembered as gone)
            std::vector<uint8_t>& prev = fleet_prev[(uint64_t(type) << 32) | to];
            block_encode(prev, data, size, out);
            prev.assign(data, data + size);
        }
        send_block(type, out.data(), out.size(), to, true);
    }
    void fleet_forget(uint32_t peer) {
        for (auto it = fleet_prev.begin(); it != fleet_prev.end();) it = uint32_t(it->first) == peer ? fleet_prev.erase(it) : std::next(it);
    }
    VersionNotice other_version;           // (a game of another protocol on the network: version_notice.h - in the log once, on the screen while it is there)
    // (player_stream.h, protocol 60 - the players' states: the host's stream to each client and that client's to the host,
    //  by connection; a client's own two; how far each client sees)
    PlayerRoster roster;
    struct PeerStream {
        PlayerFeed tx;
        PlayerRx rx;
        PlayerInterest interest;
        bool compact = false;
        PsView eye;
        uint32_t id = 0;
        TrafficDamage::Viewer traffic;
        glm::vec3 last_probe{};
        bool probed = false;
        double report_since = -1;
        int reports = 0;
    };
    std::map<ENetPeer*, PeerStream> ps;
    PlayerFeed up_tx;
    PlayerRx   up_rx;
    std::map<uint32_t, float> see;
    ConnectionRoster connections;
    uint32_t server_epoch = 0;
    PlayerState local{};
    double    server_now_ms = 0.0;
    double    inherited_ms = 0.0;
    Session::Stats* stats = nullptr;

    // A BAD LINK, FOR TESTS: VIBE_NET_LAG=<ms> - everything this machine sends leaves that much later;
    // VIBE_NET_LOSS=<percent> - that share of what it sends unreliably never leaves.
    struct Held { ENetPeer* peer; std::vector<uint8_t> data; bool reliable; double due; };
    std::deque<Held> held;
    void forget_peer(ENetPeer* peer) {
        ps.erase(peer);
        std::erase_if(held, [peer](const Held& h) { return h.peer == peer; });
    }
    double lag_s = 0.0, now_s = 0.0;
    int    loss_pct = 0;
    uint32_t loss_rng = 0x1234567u;
    bool peer_alive(ENetPeer* p) const {
        if (p == server) return true;
        for (const auto& pi : peers) if (pi.peer == p) return true;
        return false;
    }
    void send_now(ENetPeer* p, const void* data, size_t len, bool reliable) {
        ENetPacket* pk = enet_packet_create(data, len, reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
        if (pk && enet_peer_send(p, reliable ? (len && *static_cast<const uint8_t*>(data)==kMsgStandby ? 2 : 1) : 0, pk) < 0) { enet_packet_destroy(pk); return; }
    }
    void send(ENetPeer* p, const void* data, size_t len, bool reliable) {
        if (!p) return;
        if (stats) {
            stats->tx_bytes += len;
            ++stats->tx_packets;
            static_assert(std::size(Session::Stats{}.tx_kind) == kMsgCrash + 1);
            const auto type = len ? static_cast<const uint8_t*>(data)[0] : 0;
            const auto kind = type == kCompactSnap ? kMsgSnap : type == kStateWithReceipt ? kMsgState :
                              type == kTrafficShape ? kMsgCarDamage : type;
            stats->tx_kind[kind <= kMsgCrash ? kind : 0] += len;
        }
        if (!reliable && loss_pct > 0) {
            loss_rng ^= loss_rng << 13; loss_rng ^= loss_rng >> 17; loss_rng ^= loss_rng << 5;
            if (int(loss_rng % 100u) < loss_pct) return;
        }
        if (lag_s > 0.0) { held.push_back({ p, std::vector<uint8_t>(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + len), reliable, now_s + lag_s }); return; }
        send_now(p, data, len, reliable);
    }
    void flush_held() {
        while (!held.empty() && held.front().due <= now_s) {
            if (peer_alive(held.front().peer)) send_now(held.front().peer, held.front().data.data(), held.front().data.size(), held.front().reliable);
            held.pop_front();
        }
    }
    ENetPeer* peer_of(uint32_t id) const {
        auto it = peer_by_id.find(id);
        return it == peer_by_id.end() ? nullptr : it->second;
    }
    // (a block of the host's own bytes behind a type byte: to one client, or to all)
    void send_block(uint8_t type, const uint8_t* data, size_t size, uint32_t to, bool reliable) {
        std::vector<uint8_t> buf(1 + size);
        buf[0] = type;
        std::memcpy(buf.data() + 1, data, size);
        if (to) send(peer_of(to), buf.data(), buf.size(), reliable);
        else send_all(buf.data(), buf.size(), reliable);
    }
    void send_all(const void* data, size_t len, bool reliable, ENetPeer* except = nullptr) {
        for (auto& pi : peers) if (pi.peer != except) send(pi.peer, data, len, reliable);
    }
    // NPC impulses are inputs to the host simulation. Only nearby machines
    // play live impacts. An arrival gets the current shell from TrafficDamage.
    void relay(const MsgEvent& m, ENetPeer* except = nullptr) {
        if (m.e.kind == Event::NpcCarPush) return;
        if (m.e.kind != Event::CarImpact && m.e.kind != Event::CarTilt) {
            send_all(&m,sizeof(m),true,except);
            return;
        }
        float site[3]{local.px,local.py,local.pz};
        if (except) {
            const auto from = ps.find(except);
            if (from == ps.end() || !from->second.eye.known) return;
            std::memcpy(site,from->second.eye.p,sizeof(site));
        }
        for (const auto& peer : peers) {
            if (peer.peer == except || !peer.id) continue;
            const auto& eye = ps.at(peer.peer).eye;
            if (eye.known && !event_is_far(site,eye.p[0],eye.p[1],eye.p[2]))
                send(peer.peer,&m,sizeof(m),true);
        }
    }
    // First sight or a rapid approach. Do not wait for the next parked
    // heartbeat. Keep original timestamps so newer live motion always wins.
    void arrival(ENetPeer* peer, PeerStream& viewer, bool all=false) {
        if ((!all && !viewer.eye.known) || poses.empty()) return;
        const auto& xyz = viewer.eye.p;
        const glm::vec3 at(xyz[0],xyz[1],xyz[2]);
        if (!all && viewer.probed && glm::distance(at,viewer.last_probe) < 40.f) return;
        for (const auto& [key,pose] : poses) {
            if (pose.id == viewer.id) continue;
            const auto& p = pose.c.p;
            const glm::vec3 pos(p[0],p[1],p[2]);
            if (!all && (glm::distance(pos,at) > TrafficDamage::reach ||
                (viewer.probed && glm::distance(pos,viewer.last_probe) <= TrafficDamage::reach))) continue;
            MsgCar current = pose;
            current.c.flags |= kCarTeleport;
            send(peer,&current,sizeof(current),true);
            auto it = damage.find(key);
            if (it == damage.end()) continue;
            const auto& bytes = it->second.bytes;
            uint8_t packet[3+kMaxCarDamageBytes]{kMsgCarDamage,uint8_t(key),uint8_t(key>>8)};
            std::memcpy(packet+3,bytes.data(),bytes.size());
            send(peer,packet,3+bytes.size(),true);
        }
        viewer.last_probe = at;
        viewer.probed = true;
    }
    void refresh_broadcast() {
        bcast.clear();
        bcast.push_back(0xFFFFFFFFu);
        ULONG sz = 16 * 1024;
        std::vector<uint8_t> buf(sz);
        const ULONG fl = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
        ULONG r = GetAdaptersAddresses(AF_INET, fl, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz);
        if (r == ERROR_BUFFER_OVERFLOW) {
            buf.resize(sz);
            r = GetAdaptersAddresses(AF_INET, fl, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &sz);
        }
        if (r != NO_ERROR) return;
        for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
                if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
                const uint32_t ip = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr;
                const uint32_t pl = u->OnLinkPrefixLength;
                if (pl == 0 || pl >= 31) continue;
                const uint32_t mask = htonl(~((1u << (32 - pl)) - 1u));
                const uint32_t b = ip | ~mask;
                if (std::find(bcast.begin(), bcast.end(), b) == bcast.end()) bcast.push_back(b);
            }
        }
    }
};

Session::Session() : d_(new Impl) { d_->stats = &stats_; }
Session::~Session() { stop(); delete d_; }

const char* Session::role_name() const {
    switch (role_) {
    case Role::Solo:       return "searching";
    case Role::Connecting: return "joining";
    case Role::Client:     return "joined";
    case Role::Host:       return "hosting";
    default:               return "off";
    }
}

std::string Session::name_of(uint32_t id) const {
    if (id == id_) return name_;
    for (const auto& p : players_) if (p.id == id) return p.name.empty() ? "player" : p.name;
    return "player";
}

uint32_t Session::ping_ms() const {
    return (role_ == Role::Client && d_->server) ? d_->server->roundTripTime : 0u;
}

uint16_t Session::port() const { return d_->host ? d_->port : 0; }

bool Session::start(const std::string& player_name, const Loopback* local, const Direct* direct) {
    stop();
    stats_ = {};
    event_seq_ = 0;
    d_->retry_after = d_->next_addr = d_->next_beacon = 0;
    d_->lag_s = 0; d_->loss_pct = 0;
    d_->loss_rng = 0x1234567u;
    if (local && (!local->id || (local->host && !local->host->d_->host))) return false;
    name_ = player_name.substr(0, 15);
    if (enet_initialize() != 0) { log::warn("[net] enet_initialize failed"); return false; }
    d_->enet_ok = true;
    d_->full_until = 0.0;
    d_->fixed = direct != nullptr;
    d_->offer_receipts = !local || !local->legacy_lan;
    d_->listener = direct && direct->listen;
    d_->dedicated = d_->listener && direct->dedicated;
    if (direct) {
        const auto& address = direct->address;
        const auto colon = address.find(':');
        unsigned port = 0;
        if (local || colon == std::string::npos || colon == 0 || colon > 15) { stop(); return false; }
        const char* end = address.data() + address.size();
        const auto parsed = std::from_chars(address.data() + colon + 1, end, port);
        if (parsed.ec != std::errc{} || parsed.ptr != end || port > 65535 || (!port && !direct->listen) ||
            enet_address_set_host_ip(&d_->endpoint, address.substr(0, colon).c_str()) != 0 ||
            d_->endpoint.host == ENET_HOST_BROADCAST || (!direct->listen && d_->endpoint.host == ENET_HOST_ANY)) {
            log::warn("[net] expected an IPv4 address and UDP port");
            stop(); return false;
        }
        d_->endpoint.port = uint16_t(port);
    }
    std::random_device rd;
    do { id_ = (uint32_t(rd()) << 1) ^ uint32_t(rd()) ^ uint32_t(GetTickCount64()); } while (id_ == 0);
    // (VIBE_NET_ID=<n>: this id - tests: of two instances the lower one hosts)
    if (const char* e = std::getenv("VIBE_NET_ID"); e && std::atoi(e) > 0) id_ = uint32_t(std::atoi(e));
    if (local) id_ = local->id;

    const bool client_only = (direct && !direct->listen) || (local && local->host);
    for (uint16_t k = 0; k < (direct ? 1 : 8) && !d_->host; ++k) {
        ENetAddress a;
        a.host = local ? htonl(INADDR_LOOPBACK) : ENET_HOST_ANY;
        a.port = local ? 0 : uint16_t(game_port() + k);
        if (direct) a = direct->listen ? d_->endpoint : ENetAddress{ENET_HOST_ANY, 0};
        // Reserve one transport slot for a full-room reply, even when
        // all 240 players are remote.
        d_->host = enet_host_create(&a, client_only ? 1 : kMaxPlayers + int(d_->dedicated), 3, 0, 0);
        if (d_->host) d_->port = d_->host->address.port;
        if (d_->host) {
            // (enet allows 32 MB packets and 32 MB queued per peer by default: one peer could make us
            //  allocate that much. The largest message is what a late joiner is told.)
            d_->host->maximumPacketSize  = kMaxJoinBytes + 64;
            d_->host->maximumWaitingData = 256 * 1024;
            // A tick with 200 clients can arrive as one burst between frames.
            if (!client_only) {
                enet_socket_set_option(d_->host->socket, ENET_SOCKOPT_RCVBUF, 2 * 1024 * 1024);
                enet_socket_set_option(d_->host->socket, ENET_SOCKOPT_SNDBUF, 2 * 1024 * 1024);
            }
        }
    }
    if (!d_->host) { log::warn("[net] no free game port"); stop(); return false; }

    if (local && local->host) {
        const auto& host = *local->host;
        d_->seen.push_back({host.id(), htonl(INADDR_LOOPBACK), host.d_->port, 1, 1, 0});
    }
    if (!local && !direct) d_->disc = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (d_->disc != INVALID_SOCKET) {
        BOOL yes = TRUE;
        setsockopt(d_->disc, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
        setsockopt(d_->disc, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
        sockaddr_in sa{}; sa.sin_family = AF_INET; sa.sin_addr.s_addr = INADDR_ANY; sa.sin_port = htons(discovery_port());
        if (bind(d_->disc, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) != 0) {
            log::warnf("[net] discovery bind failed (%d)", WSAGetLastError());
            closesocket(d_->disc); d_->disc = INVALID_SOCKET;
        } else {
            u_long nb = 1; ioctlsocket(d_->disc, FIONBIO, &nb);
        }
    }
    role_ = d_->dedicated ? Role::Host : Role::Solo;
    d_->t0 = -1.0; d_->inherited_ms=0;
    if (const char* e = std::getenv("VIBE_NET_LAG")) d_->lag_s = std::clamp(std::atof(e), 0.0, 2000.0) * 0.001;
    if (const char* e = std::getenv("VIBE_NET_LOSS")) d_->loss_pct = std::clamp(std::atoi(e), 0, 90);
    if (local) {
        d_->lag_s = std::clamp(local->lag_ms, 0, 2000) * .001;
        d_->loss_pct = std::clamp(local->loss_pct, 0, 90);
        d_->loss_rng ^= id_;
    }
    if (d_->lag_s > 0.0 || d_->loss_pct > 0) log::infof("[net] a bad link for tests: what this machine sends leaves %.0f ms late, %d %% of the unreliable is lost", d_->lag_s * 1000.0, d_->loss_pct);
    log::infof("[net] started: id %08X, game port %u, discovery %s", id_, unsigned(d_->port),
               d_->disc != INVALID_SOCKET ? "on" : "OFF");
    return true;
}

void Session::stop() {
    if (d_->host) {
        if (d_->server) enet_peer_disconnect_now(d_->server, 0);
        for (auto& pi : d_->peers) enet_peer_disconnect_now(pi.peer, 0);
        enet_host_flush(d_->host);
        enet_host_destroy(d_->host);
        d_->host = nullptr;
    }
    if (d_->disc != INVALID_SOCKET) { closesocket(d_->disc); d_->disc = INVALID_SOCKET; }
    if (d_->enet_ok) { enet_deinitialize(); d_->enet_ok = false; }
    d_->peers.clear(); d_->other_version = VersionNotice();
    to_solo("session closed");
    d_->promoted.clear();
    role_ = Role::Off;
}

RemotePlayer& Session::player(uint32_t id) {
    auto [it, added] = d_->by_id.try_emplace(id, players_.size());
    if (!added) return players_[it->second];
    players_.emplace_back();
    players_.back().id = id;
    return players_.back();
}

void Session::remove_player(uint32_t id) {
    d_->connections.disconnected(id);
    gate_.forget(id);
    d_->peer_by_id.erase(id);
    if (auto it = d_->by_id.find(id); it != d_->by_id.end()) {
        const size_t slot = it->second;
        d_->by_id.erase(it);
        players_.erase(players_.begin() + ptrdiff_t(slot));
        for (size_t i = slot; i < players_.size(); ++i) d_->by_id[players_[i].id] = i;
    }
    std::erase_if(cars_, [id](const RemoteCar& c) { return c.sender == id; });
    std::erase_if(d_->poses,[id](const auto& pair) { return pair.second.id == id; });
    std::erase_if(planes_in_, [id](const InPlane& p) { return p.from == id; });
    std::erase_if(acks_in_, [id](const InAck& a) { return a.from == id; });
    std::erase_if(d_->crashes, [id](const CrashDecision& c) { return c.driver[0] == id || c.driver[1] == id; });
    for (auto& owner : d_->car_owner) if (owner.id == id) owner = {};
    for (auto& peer : d_->ps) { peer.second.tx.forget(id); peer.second.interest.forget(id); }
    d_->authority.forget(id);
    d_->players.forget(id);
    if(id==d_->standby_id) d_->reset_transfer();
    d_->see.erase(id);
    d_->car_interest.forget(id);
    d_->fleet_forget(id);
}

void Session::add_snap(uint32_t id, uint32_t t, const PlayerState& s, double now, bool thin) {
    if (id == 0 || id == id_) return;
    RemotePlayer& p = player(id);
    p.last_rx = now;
    // A repeat may be older than several predicted samples. Reject it
    // before rewinding their queue or changing the measured arrival delay.
    if (!p.buf.snaps.empty() && t <= p.carry.t0 && p.carry.t0 - t < 5000u) return;
    ps_carry_told(p.carry, p.buf.snaps, t);      // (what was carried on for that time and after makes way for what he was told)
    if (!p.buf.add(t, s, uint32_t(std::max(0.0, d_->server_now_ms)))) { ++stats_.dropped_states; return; }
    // (carried on by the velocity he was TOLD with - not the vertical one the buffer makes of two heights on the ground: that
    //  is right for its quarter second, and a kerb or a ledge carried on for a whole one was 14 m up or down, 2026-12-13)
    if (thin) p.buf.snaps.back().s.vy = s.vy;
    ps_carry_begin(p.carry, thin, t, s);
}

uint32_t Session::player_epoch(uint32_t id) const { return d_->connections.epoch(id); }
uint32_t Session::join_serial() const { return d_->connections.serial(); }
uint32_t Session::server_epoch() const { return d_->server_epoch; }

void Session::set_player_see(uint32_t id, float see) { if (id && std::isfinite(see)) d_->see[id] = see; }

bool Session::player_feed_stats(uint32_t id, uint64_t out[7]) const {
    for (const auto& pi : d_->peers) {
        if (pi.id != id || !id) continue;
        const auto it = d_->ps.find(pi.peer);
        if (it == d_->ps.end()) return false;
        const PlayerFeed::Stats& st = it->second.tx.stats();
        out[0] = st.packets; out[1] = st.bytes; out[2] = st.records;
        for (int k = 0; k < 4; ++k) out[3 + k] = st.by_band[k];
        return true;
    }
    return false;
}

std::string Session::version_notice() const {
    if (d_->now_s < d_->full_until) return "Session full. Retrying...";
    return d_->other_version.text(int(kVersion), d_->now_s);
}

bool Session::add_car(uint32_t sender, double t, const CarState& s, double now) {
    if (!player_epoch(sender) || sender == id_ || s.car >= kMaxCars) return false;
    if (!car_is_sane(s)) { ++stats_.dropped_states; return false; }
    RemoteCar* rc = nullptr;
    for (auto& c : cars_) if (s.key ? c.key == s.key : (c.key == 0 && c.car == s.car)) rc = &c;      // (by its key: protocol 37)
    if (!rc) {
        // (one entry a key - and keys come off the wire: a bound, else a client sending ever new keys grew this list,
        //  looped over every frame, without end. Full: the entry heard from longest ago makes way. 2026-12-05 review)
        constexpr size_t kMaxRemoteCars = 4 * size_t(kMaxCars);
        if (cars_.size() >= kMaxRemoteCars) {
            rc = &*std::min_element(cars_.begin(), cars_.end(), [](const RemoteCar& a, const RemoteCar& b) { return a.last_rx < b.last_rx; });
            *rc = RemoteCar{};
        } else { cars_.emplace_back(); rc = &cars_.back(); }
        rc->key = s.key;
    }
    // Another machine has taken the car over: its states are stamped by the same clock, but
    // nothing of the old sender's is to be blended into them.
    if (rc->sender != sender) {
        rc->buf.forget_sender();
        rc->last_now_ms = rc->shown_ms = 0;
        rc->sender = sender;
    }
    // VIBE_LOG_NET_CAR=1: is each state where the last one, its time stamp and the two velocities
    // say it should be? (the evidence when a car moves unevenly on another screen)
    if (static const bool lg = std::getenv("VIBE_LOG_NET_CAR") != nullptr; lg && !rc->buf.snaps.empty()) {
        const CarBuffer::Snap& a = rc->buf.snaps.back();
        const double gap = (t - a.t) * 0.001;
        double d2 = 0.0, va = 0.0, vb = 0.0;
        for (int k = 0; k < 3; ++k) { d2 += double(s.p[k] - a.s.p[k]) * double(s.p[k] - a.s.p[k]); va += double(a.s.v[k]) * a.s.v[k]; vb += double(s.v[k]) * s.v[k]; }
        const double off = std::sqrt(d2) - 0.5 * (std::sqrt(va) + std::sqrt(vb)) * gap;
        if (std::abs(off) > 0.01) log::infof("[net] car %d: state %.2f ms after the last is %.3f m off its velocity (%.2f ms at this speed)", int(s.car), gap * 1000.0, off, off / std::max(std::sqrt(vb), 0.1) * 1000.0);
    }
    if (static const char* lv = std::getenv("VIBE_LOG_NET_CAR"); lv && lv[0] == '2')
        log::infof("[net] RX %.3f %.4f %.4f %.4f %.3f %.3f %.3f", t, double(s.p[0]), double(s.p[1]), double(s.p[2]), double(s.v[0]), double(s.v[1]), double(s.v[2]));
    // Arrival age must use the same clock as presentation. Measuring
    // against the old offset here adds its entire skew as a second lead.
    const double car_now = role_ == Role::Client
        ? d_->car_clock.at((now - d_->t0)*1000.+d_->inherited_ms, d_->offset_ms) : d_->server_now_ms;
    if (rc->buf.add(t, s, std::max(0.0, car_now))) {
        rc->car = s.car;
        rc->last_rx = now;
        if (role_==Role::Host) d_->authority.record(sender,t,s,car_now);
        return true;
    }
    ++stats_.dropped_states;
    return false;
}

static void carry_players(std::vector<RemotePlayer>& players, uint32_t session_now);

void Session::interpolate(double session_now_ms, double now) {
    const uint32_t session_now = uint32_t(std::max(0.0, session_now_ms));
    const double car_now = role_ == Role::Client
        ? d_->car_clock.at(session_now_ms - d_->offset_ms, d_->offset_ms) : session_now_ms;
    for (auto& c : cars_) {
        c.fresh = !c.buf.snaps.empty();
        c.age = now - c.last_rx;
        const double passed = c.last_now_ms > 0.0 ? car_now - c.last_now_ms : 0.0;
        c.last_now_ms = car_now;
        // (2026-12-05: at the present, carried on from the newest state - net_state.h CarBuffer::present; it was
        //  advance_delay's 100 - 500 ms in the past, 3 - 15 m behind at 30 m/s)
        static const bool delayed = std::getenv("VIBE_NET_CAR_DELAYED") != nullptr;      // VIBE_NET_CAR_DELAYED=1: remote cars shown in the past, between two states, as before 2026-12-05 (to compare)
        if (delayed) c.shown_ms = std::max(0.0, car_now - c.buf.advance_delay(passed));
        const CarBuffer::Sample s = delayed ? c.buf.sample(c.shown_ms) : c.buf.present(car_now, passed, &c.shown_ms);
        c.extrapolated = s.extrapolated;
        if (!s.valid) continue;
        c.state = s.s;
        c.teleported = s.teleported;
    }
    carry_players(players_, session_now);
    for (auto& p : players_) {
        p.fresh = !p.buf.snaps.empty() && (now - p.last_rx) < 2.0;
        const double passed = p.last_now_ms > 0.0 ? session_now_ms - p.last_now_ms : 0.0;
        p.last_now_ms = session_now_ms;
        // (2026-12-05 late: at the present, as a car - net_state.h SnapBuffer::present; it was delay_ms()'s 100 - 500 ms in
        //  the past, 0.7 m and more behind at a sprint)
        static const bool delayed = std::getenv("VIBE_NET_PLAYER_DELAYED") != nullptr;      // VIBE_NET_PLAYER_DELAYED=1: remote players on foot shown in the past, between two states, as before 2026-12-05 (to compare)
        const uint32_t delay = p.buf.delay_ms();
        if (delayed) p.shown_ms = double(session_now > delay ? session_now - delay : 0u);
        const SnapBuffer::Sample s = delayed ? p.buf.sample(uint32_t(p.shown_ms)) : p.buf.present(session_now_ms, passed, &p.shown_ms);
        if (!s.valid) continue;
        p.state = s.s;
        p.teleported = s.teleported;
    }
}

// (split from interpolate: a player the host tells seldom is carried on between two tellings - player_stream.h PsCarry)
static void carry_players(std::vector<RemotePlayer>& players, uint32_t session_now) {
    for (RemotePlayer& p : players) {
        uint32_t t = 0; PlayerState s;
        while (ps_carry_next(p.carry, session_now, uint32_t(std::clamp(p.buf.lag_ms, 0.0f, 500.0f)) + 30u, t, s)) {
            p.buf.snaps.push_back({ t, s }); ++p.carry.n_syn;      // (not through add(): it is no arrival - the lag and the clock are the told states')
            while (p.buf.snaps.size() > 64) p.buf.snaps.pop_front();
        }
    }
}

void Session::to_solo(const char* why) {
    if (role_ != Role::Solo && role_ != Role::Off) log::infof("[net] back to searching (%s)", why);
    d_->server = nullptr;
    d_->standby={}; d_->reset_transfer();
    d_->corrected=false; d_->players={};
    d_->have_offset = false;
    d_->offset_ms = d_->clock_last_ms = 0;
    d_->clock.reset(); d_->car_clock = {};
    d_->next_send = d_->next_snap = 0;
    have_sky_=have_boats_=false;
    d_->held.clear(); d_->connections.clear(); d_->see.clear(); d_->seen.clear();
    d_->car_interest = {};
    for (auto& owner : d_->car_owner) owner = {};
    cars_.clear(); car_queue_.clear();
    d_->reset_crashes();
    players_.clear();
    d_->by_id.clear();
    d_->peer_by_id.clear();
    d_->damage.clear();
    d_->poses.clear();
    d_->traffic = {};
    gate_.clear();
    medic_.clear(); quarry_.clear(); works_.clear(); taxi_.clear(); medic_new_ = quarry_new_ = works_new_ = taxi_new_ = false;      // (block_delta.h: the next host's first block is a whole one)
    d_->fleet_prev.clear();
    d_->ps.clear(); d_->up_tx = PlayerFeed(); d_->up_rx = PlayerRx();      // (the next host's stream begins anew)
    car_dmg_in_.clear(); planes_in_.clear(); snaps_in_.clear(); acks_in_.clear(); joins_in_.clear(); world_new_ = false;      // (the old host's damage, people and world are not applied after a rejoin)
    role_ = Role::Solo;
}

uint32_t Session::standby() const {
    if(role_!=Role::Host || d_->fixed) return 0;
    uint32_t id=0;
    for(const auto& p:d_->peers) if(p.id && (!id || p.id<id)) id=p.id;
    return id;
}
bool Session::checkpoint_due() const {
    auto id=standby();
    auto peer=d_->peer_of(id);
    return id && peer && !d_->encoding.valid() && d_->sending.empty() &&
        (id!=d_->standby_id || player_epoch(id)!=d_->standby_epoch || d_->now_s>=d_->next_checkpoint)
        && peer->reliableDataInTransit<16384;
}
void Session::send_checkpoint(std::vector<uint8_t> state) {
    auto id=standby();
    if(!checkpoint_due() || state.empty() || state.size()>Handoff::limit) return;
    if(id!=d_->standby_id || player_epoch(id)!=d_->standby_epoch) {
        if(auto* former=d_->peer_of(d_->standby_id)) {
            const uint8_t revoke=kMsgStandby;
            d_->send(former,&revoke,1,true);
        }
        d_->reset_transfer();
        auto* peer=d_->peer_of(id);
        d_->arrival(peer,d_->ps[peer],true);
    }
    d_->standby_id=id;
    d_->standby_epoch=player_epoch(id);
    d_->next_checkpoint=d_->now_s+1.;
    auto next=std::make_shared<const Handoff::Bytes>(std::move(state));
    d_->encoding=std::async(std::launch::async,[prev=d_->base,next] {
        static const Handoff::Bytes first;
        return Handoff::encode(*next,prev?*prev:first);
    });
    d_->base=next;
}
std::vector<uint8_t> Session::take_checkpoint() {
    std::vector<uint8_t> out;
    out.swap(d_->promoted); return out;
}
bool Session::take_correction(PlayerState& s) {
    if(!d_->corrected) return false;
    s=d_->correction; d_->corrected=false; return true;
}

void Session::send_event(Event e) {
    if (!d_->host) return;
    if (npc_quiet_ && (e.kind == Event::NpcHit || e.kind == Event::NpcHold || e.kind == Event::NpcCarPush || e.kind == Event::NpcFire)) return;
    e.t = uint32_t(std::max(0.0, d_->server_now_ms));
    e.seq = ++event_seq_;
    // (VIBE_LOG_CAR_TRUTH: a shot leaves - on the PC's steady clock; take_events logs when another copy plays it)
    if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr && e.kind == Event::Fire)
        log::infof("[shottruth] TX %.3f %u %u", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(), unsigned(id_), unsigned(e.seq));
    MsgEvent m{ kMsgEvent, e };
    // (an armed NPC's shot is a tracer, a flash and a bang - nothing that decides anything: only to the clients who can
    //  see or hear it, car_interest.h event_near_only. The hit, if any, goes to its player as an Event::Hit of its own.)
    if (role_ == Role::Host && event_near_only(e.kind)) {
        for (auto& po : d_->peers) {
            const auto& eye = d_->ps[po.peer].eye;
            const bool away = eye.known && event_has_place(e.a) && event_is_far(e.a, eye.p[0], eye.p[1], eye.p[2]);
            if (!away) d_->send(po.peer, &m, sizeof(m), true);
        }
        return;
    }
    if (role_ == Role::Host) d_->relay(m);
    else if (role_ == Role::Client) d_->send(d_->server, &m, sizeof(m), true);
}

void Session::car_geometry(uint16_t key,const CrashGeometry& shape) {
    if (role_==Role::Host) d_->authority.geometry(key,shape);
    for (auto& car:cars_) if (car.key==key) {
        car.buf.set_centre(shape.centre_y,shape.centre_z);
        break;
    }
}
bool Session::take_crash(CrashDecision& out) {
    if (d_->crashes.empty()) return false;
    out=d_->crashes.front(); d_->crashes.pop_front();
    return true;
}
double Session::car_time_ms() const {
    return role_==Role::Client ? d_->car_clock.at((d_->now_s-d_->t0)*1000.+d_->inherited_ms, d_->offset_ms) : d_->server_now_ms;
}
void Session::queue_car(const CarState& c, double now) {
    if (!d_->host || d_->t0 < 0.0) return;
    if (role_ == Role::Client && !d_->have_offset) return;
    const double local_ms = (now - d_->t0) * 1000.0 + d_->inherited_ms;
    const bool driving = (c.flags & kCarDriven) != 0;
    if (role_==Role::Host) {
        if (d_->car_taken_by_other(c.key,id_,now,driving)) return;
        if (driving) d_->car_seen(c.key,id_,true,now);
        d_->authority.record(id_,local_ms,c,local_ms);
    }
    if (driving) {
        // A stored parked pose must not take the car back when we step out.
        std::erase_if(cars_, [&](const RemoteCar& other) {
            if (other.key != c.key || (!c.key && other.car != c.car)) return false;
            return !(other.state.flags & kCarDriven) || other.age > 3 || id_ < other.sender;
        });
    }
    car_queue_.push_back({ c, std::max(0.0, role_ == Role::Client ? d_->car_clock.at(local_ms, d_->offset_ms) : local_ms) });
}

void Session::send_traffic(const AirTraffic& a) {
    if (role_==Role::Host && a.valid(a.bytes()))
        d_->send_block(kMsgSky,reinterpret_cast<const uint8_t*>(&a),a.bytes(),0,false);
}

void Session::send_moorings(const Moorings& b, glm::vec3 harbour) {
    if (role_!=Role::Host || !b.valid()) return;
    for (const auto& p:players_) {
        const auto& s=p.state;
        if (p.fresh && glm::distance(harbour,glm::vec3(s.px,s.py,s.pz))<900.f)
            d_->send_block(kMsgBoats,reinterpret_cast<const uint8_t*>(&b),sizeof(b),p.id,false);
    }
}

void Session::send_world(const WorldState& w, uint32_t to) {
    if (!d_->host) return;
    MsgWorld m{ kMsgWorld, w };
    if (role_ == Role::Host) {
        m.w.request = 0;
        if (to) d_->send(d_->peer_of(to), &m, sizeof(m), true);
        else d_->send_all(&m, sizeof(m), true);
    }
    else if (role_ == Role::Client) { m.w.request = 1; d_->send(d_->server, &m, sizeof(m), true); }
}

void Session::send_snapshot(uint32_t to, const uint8_t* data, size_t size) {
    if (!d_->host || role_ != Role::Host || !to || !data || size == 0 || size > kMaxSnapshotBytes) return;
    d_->send_block(kMsgSnapshot, data, size, to, false);
}

bool Session::take_snapshot(std::vector<uint8_t>& out) {
    if (snaps_in_.empty()) return false;
    out = std::move(snaps_in_.front());
    snaps_in_.pop_front();
    return true;
}

void Session::send_snapshot_ack(const uint8_t* data, size_t size) {
    if (!d_->host || role_ != Role::Client || !data || size == 0 || size > 64) return;
    uint8_t buf[65];
    buf[0] = kMsgSnapshotAck;
    std::memcpy(buf + 1, data, size);
    d_->send(d_->server, buf, 1 + size, false);
}

bool Session::take_snapshot_ack(uint32_t& from, std::vector<uint8_t>& out) {
    if (acks_in_.empty()) return false;
    from = acks_in_.front().from; out = std::move(acks_in_.front().data);
    acks_in_.pop_front();
    return true;
}

void Session::send_join_state(uint32_t to, const uint8_t* data, size_t size) {
    if (!d_->host || role_ != Role::Host || !to || !data || size == 0 || size > kMaxJoinBytes) return;
    d_->send_block(kMsgJoin, data, size, to, true);
}

bool Session::take_join_state(std::vector<uint8_t>& out) {
    if (joins_in_.empty()) return false;
    out = std::move(joins_in_.front());
    joins_in_.pop_front();
    return true;
}

double Session::session_ms() const { return std::max(0.0, d_->server_now_ms); }
bool Session::clock_known() const { return role_ != Role::Client || d_->have_offset; }

void Session::send_medic(const uint8_t* data, size_t size, uint32_t to) {
    if (!d_->host || role_ != Role::Host || !data || size == 0 || size > kMaxMedicBytes) return;
    d_->send_fleet(kMsgMedic, data, size, to);
}

bool Session::take_medic(std::vector<uint8_t>& out) {
    if (!medic_new_) return false;
    medic_new_ = false;
    out = medic_;
    return true;
}

void Session::send_works(const uint8_t* data, size_t size, uint32_t to) {
    if (!d_->host || role_ != Role::Host || !data || size == 0 || size > kMaxMedicBytes) return;
    d_->send_fleet(kMsgWorks, data, size, to);
}

bool Session::take_works(std::vector<uint8_t>& out) {
    if (!works_new_) return false;
    works_new_ = false;
    out = works_;
    return true;
}

void Session::send_quarry(const uint8_t* data, size_t size, uint32_t to) {
    if (!d_->host || role_ != Role::Host || !data || size == 0 || size > kMaxMedicBytes) return;
    d_->send_fleet(kMsgQuarry, data, size, to);
}

bool Session::take_quarry(std::vector<uint8_t>& out) {
    if (!quarry_new_) return false;
    quarry_new_ = false;
    out = quarry_;
    return true;
}

void Session::send_taxi(const uint8_t* data, size_t size, uint32_t to) {
    if (!d_->host || role_ != Role::Host || !data || size == 0 || size > kMaxMedicBytes) return;
    d_->send_fleet(kMsgTaxi, data, size, to);
}

bool Session::take_taxi(std::vector<uint8_t>& out) {
    if (!taxi_new_) return false;
    taxi_new_ = false;
    out = taxi_;
    return true;
}

TrafficDamage& Session::traffic() { return d_->traffic; }

void Session::report_traffic(TrafficDamage::Shape shape) {
    if (shape.bytes.empty() || shape.bytes.size() > TrafficDamage::max_bytes) return;
    shape.stamp = uint32_t(session_ms());
    if (role_ == Role::Host) d_->traffic.submit(std::move(shape));
    else if (role_ == Role::Client) {
        uint8_t packet[1 + TrafficDamage::header + TrafficDamage::max_bytes]{kTrafficShape};
        const auto n = TrafficDamage::write(shape,packet+1);
        d_->send(d_->server,packet,n+1,true);
    }
}

void Session::send_traffic(uint32_t to, glm::vec3 eye) {
    if (role_ != Role::Host) return;
    auto* peer = d_->peer_of(to);
    auto it = d_->ps.find(peer);
    if (it == d_->ps.end()) return;
    d_->traffic.deliver(it->second.traffic,eye,[&](const TrafficDamage::Shape& s) {
        uint8_t packet[1 + TrafficDamage::header + TrafficDamage::max_bytes]{kTrafficShape};
        const auto n = TrafficDamage::write(s,packet+1);
        d_->send(peer,packet,n+1,true);
    },to==d_->standby_id);
}

void Session::send_car_damage(uint16_t key, const uint8_t* data, size_t size) {
    if (!d_->host || !data || size == 0 || size > kMaxCarDamageBytes) return;
    uint8_t buf[3 + kMaxCarDamageBytes];
    buf[0] = kMsgCarDamage; buf[1] = uint8_t(key & 0xFF); buf[2] = uint8_t(key >> 8);      // (protocol 37: the car by its key)
    std::memcpy(buf + 3, data, size);
    if (role_ == Role::Host) {
        // A join wave triggers a resend of every damaged car on every hello.
        // Repeated identical records are already reliable for earlier peers.
        // Still broadcast changes and the delayed 1.25 s repair refresh.
        auto& copy = d_->damage[key];
        if (copy.serial != join_serial() && d_->now_s - copy.sent < 1.0 &&
            copy.bytes.size() == size && std::memcmp(data, copy.bytes.data(), size) == 0) {
            for (const auto& peer : d_->peers) {
                if (peer.id && int32_t(player_epoch(peer.id) - copy.serial) > 0)
                    d_->send(peer.peer, buf, 3 + size, true);
            }
        } else {
            copy.bytes.assign(data, data + size);
            copy.sent = d_->now_s;
            d_->send_all(buf, 3 + size, true);
        }
        copy.serial = join_serial();
    }
    else if (role_ == Role::Client) d_->send(d_->server, buf, 3 + size, true);
}

void Session::send_plane(const PlaneState& s) {
    if (!d_->host || !plane_is_sane(s)) return;
    MsgPlane m{ kMsgPlane, id_, pack_plane(s) };
    const bool sure = (s.flags & kPlaneCrashed) != 0;      // (told once: must arrive, or the wreck hangs in the air there)
    if (role_ == Role::Host) d_->send_all(&m, sizeof(m), sure);
    else if (role_ == Role::Client) d_->send(d_->server, &m, sizeof(m), sure);
}

bool Session::take_plane(PlaneState& out, uint32_t& from) {
    if (planes_in_.empty()) return false;
    out = planes_in_.front().s; from = planes_in_.front().from;
    planes_in_.pop_front();
    return true;
}

bool Session::take_car_damage(std::vector<uint8_t>& out, uint16_t& key) {
    if (car_dmg_in_.empty()) return false;
    const std::vector<uint8_t>& m = car_dmg_in_.front();      // ([key lo][key hi][car_damage::encode's])
    key = uint16_t(m[0] | (m[1] << 8));
    out.assign(m.begin() + 2, m.end());
    car_dmg_in_.pop_front();
    return true;
}

bool Session::take_world(WorldState& out) {
    if (!world_new_) return false;
    world_new_ = false;
    out = world_;
    return true;
}

std::vector<Event> Session::take_events() {
    std::vector<Event> out;
    const uint32_t now_ms = uint32_t(std::max(0.0, d_->server_now_ms));
    // (a shot waits for the moment its shooter is SHOWN at - since 2026-12-05 the present, as the bodies: the flash comes
    //  with the raised gun, not 0.1 s after it. Somebody not known yet: the delayed moment, as before)
    gate_.release([&](uint32_t from) {
        for (const auto& p : players_) if (p.id == from && p.shown_ms > 0.0) return uint32_t(p.shown_ms);
        return now_ms > kInterpDelayMs ? now_ms - kInterpDelayMs : 0u;
    }, out);
    if (static const bool tr = std::getenv("VIBE_LOG_CAR_TRUTH") != nullptr; tr)
        for (const Event& e : out) if (e.kind == Event::Fire)
            log::infof("[shottruth] SH %.3f %u %u", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(), unsigned(e.from), unsigned(e.seq));
    return out;
}

void Session::update(double now, const PlayerState& local, bool allow_join) {
    if (!d_->host) return;
    if (d_->t0 < 0.0) d_->t0 = now;
    d_->local = local;
    d_->now_s = now;
    d_->flush_held();
    if(!d_->standby.finish(false)) ++stats_.dropped_states;
    if(d_->encoding.valid() || !d_->sending.empty()) d_->pump_transfer(now);
    double local_ms = (now - d_->t0) * 1000.0 + d_->inherited_ms;
    d_->server_now_ms = role_ == Role::Client ? local_ms + d_->offset_ms : local_ms;
    if(role_==Role::Host && !d_->dedicated) d_->players.local(id_,local,now);

    // ---- transport ----
    ENetEvent ev;
    // Apply reliable join pages in order. Let the caller drain a batch
    // before dispatching more, including later live events on this channel.
    while (joins_in_.size() < 12 && enet_host_service(d_->host, &ev, 0) > 0) {
        switch (ev.type) {
        case ENET_EVENT_TYPE_CONNECT:
            // Reliable roster traffic briefly raises RTT on large joins.
            // Re-evaluate the throttle well inside the two-second visibility lease.
            if (d_->fixed) {
                enet_peer_throttle_configure(ev.peer, 500, 4, 1);
                enet_peer_ping_interval(ev.peer, 200);
            }
            if (ev.peer == d_->server) {
                d_->full_until = 0.0;
                role_ = Role::Client;
                d_->promoted.clear(); d_->standby={};
                ++d_->server_epoch;
                d_->car_clock = {};
                d_->have_offset = false;
                d_->up_tx = PlayerFeed(); d_->up_rx = PlayerRx();
                d_->send_receipts = d_->fixed;
                enet_peer_timeout(ev.peer, 0, 2000, 4000);
                MsgHello h{ kMsgHello, id_, {} };
                std::strncpy(h.name, name_.c_str(), sizeof(h.name) - 1);
                d_->send(ev.peer, &h, sizeof(h), true);
                log::info("[net] joined a host");
            } else if ((!d_->fixed || (d_->listener && ev.data == kDirectHello)) &&
                       ((allow_join && role_ == Role::Solo) || role_ == Role::Host) && int(d_->peers.size()) < kMaxPlayers - !d_->dedicated) {
                enet_peer_timeout(ev.peer, 0, 2000, 4000);
                // Tell the newcomer who is here.
                MsgHello me{ kMsgHello, id_, {} };
                std::strncpy(me.name, name_.c_str(), sizeof(me.name) - 1);
                if (!d_->dedicated) d_->send(ev.peer, &me, sizeof(me), true);
                for (auto& pi : d_->peers) {
                    if (!pi.id) continue;
                    MsgHello h{ kMsgHello, pi.id, {} };
                    std::memcpy(h.name, pi.name, sizeof(h.name));
                    d_->send(ev.peer, &h, sizeof(h), true);
                }
                d_->peers.push_back({ ev.peer, 0u, {}, 0.0, 0, -1e9, -1e9 });
                auto& stream = d_->ps[ev.peer];
                stream = Impl::PeerStream();
                stream.compact = d_->fixed || (d_->offer_receipts && ev.data == kLanReceipts);
                if (role_ != Role::Host) log::info("[net] now hosting");
                role_ = Role::Host;
            } else {
                const bool full = role_ == Role::Host && int(d_->peers.size()) >= kMaxPlayers - !d_->dedicated;
                const bool mismatch=d_->listener && ev.data!=kDirectHello;
                enet_peer_disconnect_now(ev.peer,mismatch ? kDirectHello : full ? 1u : 0u);
            }
            break;
        case ENET_EVENT_TYPE_RECEIVE: {
            const uint8_t* data = ev.packet->data;
            const size_t len = ev.packet->dataLength;
            const uint8_t type = len ? data[0] : 0;
            stats_.rx_bytes += len; ++stats_.rx_packets;
            if (type==kMsgCrash && len==1+sizeof(CrashDecision) && role_==Role::Client && ev.peer==d_->server) {
                CrashDecision hit;
                std::memcpy(&hit,data+1,sizeof(hit));
                const double age=car_time_ms()-hit.stamp;
                if (age>=-120 && age<=800) d_->accept(hit);
            } else if (type == kMsgCarClock && len == 5 && role_ == Role::Host) {
                for (auto& pi : d_->peers) if (pi.peer == ev.peer && pi.id && now - pi.last_clock >= .1) {
                    pi.last_clock = now;
                    uint8_t reply[9];
                    const auto stamp = uint32_t(local_ms + .5);
                    std::memcpy(reply, data, 5);
                    std::memcpy(reply + 5, &stamp, 4);
                    d_->send(ev.peer, reply, sizeof(reply), false);
                    break;
                }
            } else if (type == kMsgCarClock && len == 9 && role_ == Role::Client && ev.peer == d_->server) {
                uint32_t sent, host;
                std::memcpy(&sent, data + 1, 4);
                std::memcpy(&host, data + 5, 4);
                const double previous = d_->car_clock.at(local_ms, d_->offset_ms);
                if (d_->car_clock.accept(sent,host,local_ms,d_->offset_ms) &&
                    (d_->car_clock.count==1 || std::abs(d_->car_clock.at(local_ms,d_->offset_ms)-previous) > 10.)) {
                    for (auto& c : cars_) c.buf.clock.forget();
                }
            } else if ((type == kStateWithReceipt || (!d_->fixed && type == kMsgState)) && len > sizeof(MsgPsHdr) &&
                       len <= kMaxPsBytes && role_ == Role::Host) {
                // (a client's own state, as differences to what this host acknowledged - player_stream.h; a client speaks only for itself)
                MsgPsHdr h; std::memcpy(&h, data, sizeof(h));
                const bool receipt = type == kStateWithReceipt;
                const size_t head = sizeof(h) + (receipt ? sizeof(uint16_t) : 0);
                const auto it = d_->ps.find(ev.peer);
                if (len > head && it != d_->ps.end() && it->second.id && (!receipt || it->second.compact)) {
                    Impl::PeerStream& S = it->second;
                    auto& got = d_->got; auto& alive = d_->alive;
                    if (!S.rx.read(data + head, len - head, h.t, got, alive)) ++stats_.dropped_states;
                    else {
                        if (S.rx.peer_ack_ok() && receipt) {
                            ++stats_.receipts_received;
                            uint16_t arrivals;
                            std::memcpy(&arrivals, data + sizeof(h), sizeof(arrivals));
                            S.tx.acked(S.rx.peer_ack(), arrivals,
                                [&](uint32_t id) { S.interest.missed(id); },
                                [&](uint32_t id) { S.interest.confirmed(id,now); });
                        } else if (S.rx.peer_ack_ok()) S.tx.acked(S.rx.peer_ack());
                        player(S.id).last_rx = now;
                        if(got.empty()) d_->players.heartbeat(S.id,now);
                        for (const auto& g : got) if (g.id == S.id) {
                            auto s=unpack_state(g.s);
                            const auto& buf=player(g.id).buf.snaps;
                            if(!buf.empty() && int32_t(g.t-buf.back().t)<=0) continue;
                            if(!state_is_sane(s)) {++stats_.dropped_states; continue;}
                            if(d_->players.move(g.id,s,now)) {
                                auto adjusted=pack_state(s);
                                d_->send_block(kMsgAdjust,reinterpret_cast<const uint8_t*>(&adjusted),sizeof(adjusted),g.id,true);
                            }
                            add_snap(g.id,g.t,s,now);
                        }
                    }
                }
            } else if ((type == kMsgSnap || (type == kCompactSnap && d_->offer_receipts)) &&
                       len > sizeof(MsgPsHdr) && len <= kMaxPsBytes && ev.peer == d_->server) {
                MsgPsHdr h; std::memcpy(&h, data, sizeof(h));
                {
                    const double cand = double(h.t) + 0.5 * double(ev.peer->roundTripTime) - local_ms;
                    if (!d_->have_offset) d_->clock.reset();
                    d_->clock.add(cand, d_->have_offset ? local_ms - d_->clock_last_ms : 0.0);      // (net_state.h ClockOffset: why not a running average)
                    d_->clock_last_ms = local_ms;
                    d_->offset_ms = d_->clock.value;
                    d_->have_offset = true;
                    // (the session's now with the clock just learnt: the players' states below are timed by it. With the one
                    //  of before - the first snapshot: no clock at all, this machine's own start - a state seemed to come a
                    //  minute early, and a player shown at the present was carried on as far as he could go: 2026-12-05)
                    d_->server_now_ms = local_ms + d_->offset_ms;
                    // (the other players: who the host still hears from, and the states it finds worth this client's bytes)
                    auto& got = d_->got; auto& alive = d_->alive;
                    if (d_->up_rx.read(data + sizeof(h), len - sizeof(h), h.t, got, alive, type == kCompactSnap)) {
                        // Wait for a successfully decoded compact packet before
                        // extending the client header on a discovery connection.
                        if (type == kCompactSnap) {
                            d_->send_receipts = true;
                            ++stats_.compact_received;
                        }
                        if (d_->up_rx.peer_ack_ok()) d_->up_tx.acked(d_->up_rx.peer_ack());
                        for (const auto& g : got) if (player_epoch(g.id)) add_snap(g.id, g.t, unpack_state(g.s), now, g.thin);
                        for (uint32_t id : alive) if (player_epoch(id)) {
                            RemotePlayer& p = player(id);
                            p.last_rx = now;
                            if (p.buf.snaps.empty()) {
                                if (const auto* e = d_->up_rx.latest(id)) add_snap(id, e->t, unpack_state(e->s), now, false);
                            }
                        }
                    } else ++stats_.dropped_states;
                }
            } else if (type == kMsgCar && len == sizeof(MsgCar)) {
                MsgCar m; std::memcpy(&m, data, sizeof(m));
                if (role_ == Role::Host) {
                    // from a client, about a car it simulates: taken, and passed on to the others at once
                    for (auto& pi : d_->peers)
                        if (pi.peer == ev.peer && pi.id == m.id && !d_->car_taken_by_other(m.c.key, m.id, now, (m.c.flags & kCarDriven) != 0)) {
                            if (!add_car(m.id, double(m.t) + double(m.t_frac) / 256.0, unpack_car(m.c), now)) break;
                            d_->car_seen(m.c.key, m.id, (m.c.flags & kCarDriven) != 0, now);
                            d_->remember_car(m);
                            for (auto& po : d_->peers) if (po.peer != ev.peer && (po.id==d_->standby_id || car_for_peer(d_->car_interest, d_->ps[po.peer].eye, po.id, m.c, now))) d_->send(po.peer, &m, sizeof(m), false);
                        }
                } else if (ev.peer == d_->server) {
                    const double stamp = double(m.t) + double(m.t_frac) / 256.0;
                    // The ordered arrival copy can trail an unreliable
                    // live update, even after a change of driver.
                    const bool old = ev.channelID == 1 && std::any_of(cars_.begin(),cars_.end(),
                        [&](const RemoteCar& c) { return c.key == m.c.key && !c.buf.snaps.empty() &&
                            c.buf.snaps.back().t >= stamp; });
                    if (!old && add_car(m.id,stamp,unpack_car(m.c),now) && !d_->fixed) d_->remember_car(m);
                }
            } else if (type == kMsgEvent && len == sizeof(MsgEvent)) {
                MsgEvent m; std::memcpy(&m, data, sizeof(m));
                // WHO SENT IT: a client speaks only for itself - the host writes the sender's id
                // over `from` (a client could name anybody: kill, heal, make leave) and drops a
                // flood; a client takes events only from the host. Leave comes only from the host
                // (it sends one when a peer disconnects). Nonsense values are dropped everywhere.
                bool ok = event_is_sane(m.e);
                if (role_ == Role::Host) {
                    Impl::PeerInfo* src = nullptr;
                    for (auto& pi : d_->peers) if (pi.peer == ev.peer) src = &pi;
                    if (!src || src->id == 0 || m.e.kind == Event::Leave) ok = false;
                    else {
                        if (now - src->ev_t0 >= 1.0) { src->ev_t0 = now; src->ev_n = 0; }
                        if (++src->ev_n > kMaxEventsPerSecond) ok = false;
                        double* heavy = m.e.kind == Event::Rocket ? &src->rocket_t : m.e.kind == Event::Airstrike ? &src->strike_t : nullptr;
                        if (heavy) { if (now - *heavy < 0.4) ok = false; else *heavy = now; }
                        m.e.from = src->id;
                        if (m.e.kind==Event::PropBreak && prop_rest(m.e.to)) ok=false;
                        if (m.e.kind == Event::NpcCarTaken || m.e.kind == Event::NpcFire || m.e.kind == Event::Wanted || m.e.kind == Event::Custody) ok = false;      // (the host's own word - a client could give anybody stars and a fine)
                        if (m.e.kind == Event::CarFx && d_->car_taken_by_other(uint16_t(m.e.to >> 16), src->id, now)) ok = false;      // (a car's crash spectacle: told by the one who drives it)
                    }
                    if(ok) {
                        float closing=0;
                        if(m.e.kind==Event::Hit) {
                            const glm::vec3 at(m.e.a[0],m.e.a[1],m.e.a[2]);
                            for(const auto& c:cars_) if(c.sender==m.e.from && c.fresh && (c.state.flags&kCarDriven)) {
                                const auto& car=c.state;
                                glm::vec3 point(car.p[0],car.p[1],car.p[2]), v(car.v[0],car.v[1],car.v[2]);
                                float age=std::clamp(glm::dot(at-point,v)/std::max(1.f,glm::dot(v,v)),0.f,.3f);
                                if(glm::distance(point+age*v,at)<4.f)
                                    closing=std::max(closing,glm::dot(v,glm::vec3(m.e.b[0],m.e.b[1],m.e.b[2])));
                            }
                        }
                        ok=d_->players.accept(m.e,now,closing);
                    }
                } else if (ev.peer != d_->server) ok = false;
                if (!ok) { ++stats_.dropped_events; enet_packet_destroy(ev.packet); break; }
                if (m.e.kind == Event::Leave) remove_player(m.e.from);
                // (a duplicate or a stale repeat is neither played nor passed on)
                if (gate_.push(m.e)) { if (role_ == Role::Host) d_->relay(m,ev.peer); }
                else ++stats_.duplicate_events;
            } else if (type == kTrafficShape && len > 1) {
                TrafficDamage::Shape shape;
                if (!TrafficDamage::read(data+1,len-1,shape)) ++stats_.dropped_states;
                else if (role_ == Role::Client && ev.peer == d_->server) {
                    if (shape.bytes.empty()) d_->traffic.remove(shape.id);
                    else d_->traffic.receive(std::move(shape));
                } else if (role_ == Role::Host && !shape.bytes.empty()) {
                    if (auto it = d_->ps.find(ev.peer); it != d_->ps.end() && it->second.id) {
                        auto& stream = it->second;
                        if (now-stream.report_since >= 1.) { stream.report_since=now; stream.reports=0; }
                        const auto& p = stream.eye.p;
                        if (++stream.reports <= 48 && stream.eye.known &&
                            glm::distance(shape.at,glm::vec3(p[0],p[1],p[2])) < 350.f) {
                            shape.stamp = uint32_t(session_ms());
                            d_->traffic.submit(std::move(shape));
                        }
                    }
                }
            } else if (type == kMsgCarDamage && len > 3 && len <= 3 + kMaxCarDamageBytes) {
                // (what is in it is car_damage::decode's to check; the host passes a client's on)
                bool dmg_ok = true;
                if (role_ == Role::Host) {
                    uint32_t who = 0;
                    for (auto& pi : d_->peers) if (pi.peer == ev.peer) who = pi.id;
                    dmg_ok = who != 0 && len > 3 && !d_->car_taken_by_other(uint16_t(data[1] | (data[2] << 8)), who, now);      // (data[1..2] the car's key, then car_damage::encode's)
                    if (dmg_ok) {
                        const auto key = uint16_t(data[1] | (data[2] << 8));
                        if (d_->poses.contains(key)) {
                            auto& copy = d_->damage[key];
                            copy.bytes.assign(data+3,data+len);
                            copy.serial = join_serial();
                            copy.sent = now;
                        }
                        d_->send_all(data, len, true, ev.peer);
                    }
                } else {
                    dmg_ok = ev.peer == d_->server && len > 3;
                    const auto key=uint16_t(data[1]|(data[2]<<8));
                    if(dmg_ok && !d_->fixed && d_->poses.contains(key)) d_->damage[key].bytes.assign(data+3,data+len);
                }
                if (dmg_ok && car_dmg_in_.size() < 256) car_dmg_in_.emplace_back(data + 1, data + len);
            } else if (ev.peer==d_->server && type==kMsgAdjust && len==1+sizeof(PackedState)) {
                PackedState p;
                std::memcpy(&p,data+1,sizeof(p));
                auto s=unpack_state(p);
                if(state_is_sane(s)) {d_->corrected=true;d_->correction=s;}
            } else if (ev.peer==d_->server && type==kMsgStandby && !d_->fixed) {
                if(len==1) d_->standby={};
                else if(!d_->standby.append(data+1,len-1,now,true)) ++stats_.dropped_states;
            } else if (ev.peer == d_->server && type == kMsgSky && len>1 && len<=1+sizeof(AirTraffic)) {
                AirTraffic a{};
                std::memcpy(&a,data+1,len-1);
                if (a.valid(len-1) && (!have_sky_ || int32_t(a.stamp-sky_.stamp)>0)) {
                    sky_=a; have_sky_=true;
                }
            } else if (ev.peer == d_->server && type == kMsgBoats && len==1+sizeof(Moorings)) {
                Moorings b{};
                std::memcpy(&b,data+1,sizeof(b));
                if (b.valid() && (!have_boats_ || int32_t(b.stamp-boats_.stamp)>0)) {
                    boats_=b; have_boats_=true;
                }
            } else if (type == kMsgPlane && len == sizeof(MsgPlane)) {
                // (an aircraft's state from its flyer: a client speaks only for itself - the host writes the
                //  sender's id over it and passes it on; a client takes them only from the host)
                MsgPlane m; std::memcpy(&m, data, sizeof(m));
                const PlaneState ps = unpack_plane(m.p);
                bool ok = plane_is_sane(ps);
                if (role_ == Role::Host) {
                    uint32_t who = 0;
                    for (auto& pi : d_->peers) if (pi.peer == ev.peer) who = pi.id;
                    ok = ok && who != 0;
                    m.id = who;
                    if (ok) d_->send_all(&m, sizeof(m), (ps.flags & kPlaneCrashed) != 0, ev.peer);
                } else ok = ok && ev.peer == d_->server && player_epoch(m.id);
                if (ok && m.id != id_ && planes_in_.size() < 256) planes_in_.push_back({ ps, m.id });
            } else if (type == kMsgSnapshot && len > 1 && len <= 1 + kMaxSnapshotBytes) {
                // (only the host's word counts; what is in it is server::Replica::receive's to check)
                if (ev.peer == d_->server && snaps_in_.size() < 64) snaps_in_.emplace_back(data + 1, data + len);
            } else if (type == kMsgSnapshotAck && len > 1 && len <= 65 && role_ == Role::Host) {
                const auto it = d_->ps.find(ev.peer);
                const uint32_t who = it == d_->ps.end() ? 0u : it->second.id;
                if (who && acks_in_.size() < 4 * kMaxPlayers) acks_in_.push_back({ who, std::vector<uint8_t>(data + 1, data + len) });
            } else if (type == kMsgJoin && len > 1 && len <= 1 + kMaxJoinBytes) {
                if (ev.peer == d_->server) joins_in_.emplace_back(data + 1, data + len);
            } else if (type == kMsgMedic && len > 1 && len <= 4 + kMaxMedicBytes) {
                if (ev.peer == d_->server) medic_new_ = block_decode(data + 1, len - 1, medic_);      // (only the host's; npc::Medic::apply checks it)
            } else if (type == kMsgQuarry && len > 1 && len <= 4 + kMaxMedicBytes) {
                if (ev.peer == d_->server) quarry_new_ = block_decode(data + 1, len - 1, quarry_);     // (only the host's; npc::Quarry::apply checks it)
            } else if (type == kMsgWorks && len > 1 && len <= 4 + kMaxMedicBytes) {
                if (ev.peer == d_->server) works_new_ = block_decode(data + 1, len - 1, works_);       // (only the host's; npc::Works::apply checks it)
            } else if (type == kMsgTaxi && len > 1 && len <= 4 + kMaxMedicBytes) {
                if (ev.peer == d_->server) taxi_new_ = block_decode(data + 1, len - 1, taxi_);         // (only the host's; npc::TaxiSim::apply checks it)
            } else if (type == kMsgWorld && len == sizeof(MsgWorld)) {
                MsgWorld m; std::memcpy(&m, data, sizeof(m));
                // host: only requests from clients; client: only from the host
                if (world_is_sane(m.w) && ((role_ == Role::Host && m.w.request == 1) || (ev.peer == d_->server && m.w.request == 0))) { world_ = m.w; world_new_ = true; }
            } else if (type == kMsgHello && len == sizeof(MsgHello)) {
                MsgHello m; std::memcpy(&m, data, sizeof(m));
                m.name[sizeof(m.name) - 1] = 0;
                // (host: once per peer, and not an id somebody has already - taking another's id
                //  let a client move that player and make him "leave"; client: only from the host.
                //  Never more players than there is room for.)
                bool ok = m.id && m.id != id_ && (players_.size() < kMaxPlayers || std::any_of(players_.begin(), players_.end(), [&](const RemotePlayer& p) { return p.id == m.id; }));
                Impl::PeerInfo* src = nullptr;
                if (role_ == Role::Host) {
                    // (2026-12-03: the SAME machine back on a new connection while its old one has not timed out
                    //  yet - a client that lost the host for a moment while both loaded: the hello was refused,
                    //  then the old connection timed out and "the player left", and the live one stayed nameless
                    //  for ever: the client saw the host, the host no client. The old connection is let go.)
                    ENetPeer* stale = nullptr;
                    for (auto& pi : d_->peers) {
                        if (pi.peer == ev.peer) src = &pi;
                        else if (pi.id == m.id) { if (pi.peer && pi.peer->address.host == ev.peer->address.host) stale = pi.peer; else ok = false; }
                    }
                    if (!src || src->id != 0) ok = false;
                    if (ok && stale) {
                        enet_peer_disconnect_now(stale, 0);
                        d_->forget_peer(stale);
                        d_->peers.erase(std::remove_if(d_->peers.begin(), d_->peers.end(), [&](const Impl::PeerInfo& pi) { return pi.peer == stale; }), d_->peers.end());
                        src = nullptr;
                        for (auto& pi : d_->peers) if (pi.peer == ev.peer) src = &pi;
                        log::infof("[net] %08X is back on a new connection: the old one is let go", m.id);
                        if (!src) ok = false;
                    }
                } else if (ev.peer != d_->server) ok = false;
                if (ok) {
                    if (player_epoch(m.id)) remove_player(m.id);
                    d_->connections.connected(m.id);
                    RemotePlayer& rp = player(m.id);
                    rp.name = m.name;
                    rp.last_rx = now;
                    if (src) {
                        d_->peer_by_id[m.id] = ev.peer;
                        d_->ps[ev.peer].id = m.id;
                        src->id = m.id; std::memcpy(src->name, m.name, sizeof(src->name));
                        d_->send_all(&m, sizeof(m), true, ev.peer);
                        log::infof("[net] %s joined", m.name);
                    }
                } else {
                    log::warnf("[net] a hello was refused (id %08X)", m.id);
                }
            }
            enet_packet_destroy(ev.packet);
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT:
            if (ev.peer == d_->server) {
                if (ev.data == 1) d_->full_until = now + 5.0;
                if (d_->fixed && (ev.data & 0xFFFFFF00u)==(kDirectHello & 0xFFFFFF00u) && ev.data!=kDirectHello)
                    d_->other_version.seen(1,int(ev.data & 255),now);
                d_->standby.finish(true);
                const bool promote=role_==Role::Client && !d_->fixed && now-d_->standby.received<8.0 && !d_->standby.complete.empty();
                if(promote) {
                    d_->promoted=std::move(d_->standby.complete);
                    // Preserve session time across machines with different uptimes.
                    d_->inherited_ms+=d_->offset_ms;
                    local_ms+=d_->offset_ms;
                }
                auto traffic=promote?std::move(d_->traffic):TrafficDamage{};
                auto poses=promote?std::move(d_->poses):decltype(d_->poses){};
                auto damage=promote?std::move(d_->damage):decltype(d_->damage){};
                to_solo(role_ == Role::Connecting ? "could not join" : "host left");
                if(promote) {
                    role_=Role::Host;
                    d_->next_beacon=0;
                    d_->traffic=std::move(traffic); d_->damage=std::move(damage);
                    for(auto& [key,m]:poses) {
                        m.id=id_; m.t=uint32_t(local_ms); m.t_frac=0;
                        m.c.flags=uint8_t((m.c.flags&~kCarDriven)|kCarTeleport);
                        d_->remember_car(m);
                    }
                    log::infof("[net] taking over %zu bytes and %zu vehicles",d_->promoted.size(),poses.size());
                }
                d_->retry_after = now + (promote?.15:1.0);
            } else {
                for (size_t i = 0; i < d_->peers.size(); ++i) {
                    if (d_->peers[i].peer != ev.peer) continue;
                    const uint32_t pid = d_->peers[i].id;
                    d_->peers.erase(d_->peers.begin() + ptrdiff_t(i));
                    d_->forget_peer(ev.peer);
                    if (role_ == Role::Host && !d_->dedicated && d_->peers.empty()) to_solo("everybody left");
                    if (pid) {
                        MsgEvent m{ kMsgEvent, {} };
                        m.e.kind = Event::Leave; m.e.from = pid;
                        d_->send_all(&m, sizeof(m), true);
                        gate_.push(m.e);
                        remove_player(pid);
                    }
                    break;
                }
            }
            break;
        default: break;
        }
    }

    // ---- discovery ----
    if (d_->disc != INVALID_SOCKET) {
        for (;;) {
            Beacon b; sockaddr_in from{}; int fl = sizeof(from);
            const int n = recvfrom(d_->disc, reinterpret_cast<char*>(&b), sizeof(b), 0, reinterpret_cast<sockaddr*>(&from), &fl);
            if (n <= 0) break;
            // (A GAME OF ANOTHER PROTOCOL: not joined, not hosted for - and said, once per game, so nobody waits for it)
            // (... and on the SCREEN of both while it is there: version_notice.h, Session::version_notice - protocol 60)
            if (n == sizeof(b) && std::memcmp(b.magic, "VIBE", 4) == 0 && b.ver != kVersion && b.id != id_ && b.id != 0 && d_->other_version.seen(b.id, int(b.ver), now)) {
                log::warnf("[net] a game of another version is on the network (id %08X speaks protocol %d, this one %d): refused - it is not joined and cannot join; both need the same release", b.id, int(b.ver), int(kVersion));
            }
            if (n != sizeof(b) || std::memcmp(b.magic, "VIBE", 4) != 0 || b.ver != kVersion || b.id == id_ || b.id == 0) continue;
            bool found = false;
            for (auto& s : d_->seen) if (s.id == b.id) { s = { b.id, from.sin_addr.s_addr, b.port, b.role, b.nplayers, now }; found = true; }
            if (!found && d_->seen.size() < kMaxPlayers) {     // (a LAN machine making up ids could grow this without end)
                d_->seen.push_back({ b.id, from.sin_addr.s_addr, b.port, b.role, b.nplayers, now });
                log::infof("[net] found another game on the network (id %08X)", b.id);
            }
        }
        if (static const bool fake = std::getenv("VIBE_TEST_NET_NOTICE") != nullptr; fake) d_->other_version.seen(0xFFFF0001u, int(kVersion) + 1, now);      // VIBE_TEST_NET_NOTICE=1: as if a game of a newer version were on the network (a picture of the notice with one copy)
        d_->seen.erase(std::remove_if(d_->seen.begin(), d_->seen.end(), [&](const Impl::Seen& s) { return now - s.t > 3.0; }),
                       d_->seen.end());
        if (now >= d_->next_addr) { d_->refresh_broadcast(); d_->next_addr = now + 5.0; }
        if ((allow_join || role_ != Role::Solo) && now >= d_->next_beacon) {
            d_->next_beacon = now + 0.5;
            Beacon b{ { 'V', 'I', 'B', 'E' }, kVersion,
                      uint8_t(role_ == Role::Solo ? 0 : (role_ == Role::Host ? 1 : 2)),
                      uint8_t(players_.size() + 1), d_->port, id_ };
            for (uint32_t addr : d_->bcast) {
                sockaddr_in to{}; to.sin_family = AF_INET; to.sin_addr.s_addr = addr; to.sin_port = htons(discovery_port());
                sendto(d_->disc, reinterpret_cast<const char*>(&b), sizeof(b), 0, reinterpret_cast<sockaddr*>(&to), sizeof(to));
            }
        }
    }

    // ---- election: who hosts ----
    if (allow_join && role_ == Role::Solo && now >= d_->retry_after && !d_->listener) {
        const Impl::Seen* best = nullptr;
        for (const auto& s : d_->seen) {
            if (!available_room(s.role, s.n, s.id, id_)) continue;
            if (!best || s.role > best->role || (s.role == best->role && s.id < best->id)) best = &s;
        }
        if (best || d_->fixed) {
            ENetAddress a = d_->fixed ? d_->endpoint : ENetAddress{best->ip, best->port};
            const uint32_t offer = d_->fixed ? kDirectHello : (d_->offer_receipts ? kLanReceipts : 0u);
            d_->server = enet_host_connect(d_->host, &a, 3, offer);
            if (d_->server) {
                role_ = Role::Connecting;
                d_->connect_deadline = now + 3.0;
                if (d_->fixed) log::infof("[net] joining configured host on port %u", unsigned(a.port));
                else log::infof("[net] joining %08X", best->id);
            }
        }
    } else if (role_ == Role::Connecting && now > d_->connect_deadline) {
        if (d_->server) enet_peer_reset(d_->server);
        to_solo("no answer");
        d_->retry_after = now + 1.0;
    }

    if (role_==Role::Host) d_->authority.update(local_ms,[&](const CrashDecision& hit) {
        uint8_t bytes[1+sizeof(hit)]={kMsgCrash};
        std::memcpy(bytes+1,&hit,sizeof(hit));
        for (const auto& peer:d_->peers) {
            if (!peer.id) continue;
            const bool driver=peer.id==hit.driver[0] || peer.id==hit.driver[1];
            if (!driver) {
                if (!hit.closing) continue;
                const auto& eye=d_->ps[peer.peer].eye;
                if (eye.known && std::hypot(eye.p[0]-hit.point[0],eye.p[2]-hit.point[2])>kCarNear) continue;
            }
            d_->send(peer.peer,bytes,sizeof(bytes),true);
        }
        if (hit.closing || hit.driver[0]==id_ || hit.driver[1]==id_) d_->accept(hit);
    });

    // ---- send ----
    if (role_ == Role::Client && d_->have_offset && d_->car_clock.due(local_ms)) {
        uint8_t probe[5] = { kMsgCarClock };
        std::memcpy(probe + 1, &d_->car_clock.pending, 4);
        d_->send(d_->server, probe, sizeof(probe), false);
    }
    if (role_ == Role::Client && d_->have_offset && now >= d_->next_send) {
        d_->next_send = std::max(d_->next_send + kSendInterval, now - kSendInterval);
        // (its own state: what changed against what the host acknowledged, or nothing but a beat - player_stream.h)
        const uint32_t t = uint32_t(std::max(0.0, local_ms + d_->offset_ms));
        const PlayerFeed::Subject me{ id_, t, pack_state(local), true };
        auto& body = d_->player_packet;
        if (d_->up_tx.build(now * 1000.0, t, PsView{}, &me, 1, d_->up_rx.ack_ok(), d_->up_rx.ack(), body)) {
            uint8_t buf[kMaxPsBytes];
            const MsgPsHdr h{ uint8_t(d_->send_receipts ? kStateWithReceipt : kMsgState), t };
            std::memcpy(buf, &h, sizeof(h));
            size_t head = sizeof(h);
            if (d_->send_receipts) {
                const uint16_t arrivals = d_->up_rx.arrivals();
                std::memcpy(buf + head, &arrivals, sizeof(arrivals));
                head += sizeof(arrivals);
            }
            if (head + body.size() <= sizeof(buf)) {
                std::memcpy(buf + head, body.data(), body.size());
                d_->send(d_->server, buf, head + body.size(), false);
            }
        }
    }
    // The cars this machine simulates (queue_car).
    if ((role_ == Role::Client && d_->have_offset) || role_ == Role::Host) {
        for (const QueuedCar& qc : car_queue_) {
            const double ts = qc.t_ms;
            MsgCar m{ kMsgCar, id_, uint32_t(ts), uint8_t((ts - std::floor(ts)) * 256.0), pack_car(qc.s) };
            if (role_ == Role::Host) {
                const bool driving = (m.c.flags & kCarDriven) != 0;
                if (d_->car_taken_by_other(m.c.key,id_,now,driving)) continue;
                d_->car_seen(m.c.key, id_, driving, now);
                d_->remember_car(m);
            }
            if (role_ == Role::Host) { for (auto& po : d_->peers) if ((po.id==d_->standby_id || car_for_peer(d_->car_interest, d_->ps[po.peer].eye, po.id, m.c, now))) d_->send(po.peer, &m, sizeof(m), false); }
            else d_->send(d_->server, &m, sizeof(m), false);
        }
    }
    car_queue_.clear();
    if (role_ == Role::Host && now >= d_->next_snap) {
        // (2026-12-03: thirty a second - the rate the clients' own states arrive at; it was sixty, every
        //  second one a repeat - and to each client WITHOUT its own state, which it threw away: with two
        //  players 5.7 kB/s became 1.5)
        d_->next_snap = std::max(d_->next_snap + kSendInterval, now - kSendInterval);
        // (2026-12-13, protocol 60 - player_stream.h: to each client what HE needs of the others - every state of who is
        //  near him, in his car or in his sights, fewer of who is further, one in two seconds of who is out of his sight -
        //  and of a state only what changed against what he acknowledged. With two players standing 1.86 kB/s became 0.1.)
        auto& roster = d_->roster;
        roster.clear();
        if (!d_->dedicated) roster.add({id_, uint32_t(local_ms), pack_state(local)});
        for (const auto& p : players_) {
            if (!p.fresh || p.buf.snaps.empty()) continue;
            PsView eye;
            eye.known = true;
            eye.p[0]=p.state.px; eye.p[1]=p.state.py; eye.p[2]=p.state.pz;
            eye.v[0]=p.state.vx; eye.v[1]=p.state.vy; eye.v[2]=p.state.vz;
            eye.yaw=p.state.yaw; eye.pitch=p.state.pitch; eye.ride_key=p.state.ride_key;
            const auto it = d_->see.find(p.id);
            if (it!=d_->see.end()) eye.see=it->second;
            const auto& snap = p.buf.snaps.back();
            roster.add({p.id, snap.t, pack_state(snap.s)}, eye);
        }
        roster.finish();
        PlayerInterest::Selection selection;
        auto& body = d_->player_packet;
        body.reserve(kMaxPsBytes);
        for (auto& pi : d_->peers) {
            if (!pi.id) continue;
            Impl::PeerStream& S = d_->ps[pi.peer];
            S.interest.select(roster, pi.id, selection, S.compact ? now : -1.);
            S.eye=selection.eye;
            d_->arrival(pi.peer,S);
            if (!S.tx.build(now * 1000.0, uint32_t(local_ms), S.eye, selection.subjects, selection.count,
                            S.rx.ack_ok(), S.rx.ack(), body, S.compact)) continue;
            uint8_t buf[kMaxPsBytes];
            const MsgPsHdr h{ uint8_t(S.compact ? kCompactSnap : kMsgSnap), uint32_t(local_ms) };
            std::memcpy(buf, &h, sizeof(h));
            if (sizeof(h) + body.size() > sizeof(buf)) continue;
            std::memcpy(buf + sizeof(h), body.data(), body.size());
            d_->send(pi.peer, buf, sizeof(h) + body.size(), false);
        }
    }
    enet_host_flush(d_->host);

    // ---- remote players at the render time ----
    // Reliable hello/leave owns membership. Sparse updates only affect freshness.
    const double server_now = role_ == Role::Client ? local_ms + d_->offset_ms : local_ms;
    d_->server_now_ms = server_now;
    static const bool players_delayed = std::getenv("VIBE_NET_PLAYER_DELAYED") != nullptr;      // (as interpolate)
    render_t_ = uint32_t(std::max(0.0, server_now - (players_delayed ? double(kInterpDelayMs) : 0.0)));      // (the players are shown at the present: SnapBuffer::present)
    interpolate(std::max(0.0, server_now), now);
}

}  // namespace vibe::net
