// THE NETWORK'S AUDIT (2026-12-03, the owner: "fix all lan things. game state including positions of all
// cars, people, traffic lights should be send").
//
// VIBE_LOG_NET=1: once a second one block of lines "[netaudit] ..." - what THIS machine shows of every
// system that should be the same on every screen, stamped with the session's clock. Run a host and a
// client with it and lay the two logs side by side (docs/ARCHITECTURE.md "The server module": the table
// of what is the same, made from these lines). Also the bytes a second in and out.
//
// The lines:  net     role, players, bytes/s and packets/s out and in, dropped
//             repl    the replication's own counts (server_world.cpp: entities known, sent, in which band)
//             views   the NPC world as drawn: people shown, cars shown, cars that drive; the four driving
//                     cars with the lowest numbers: number, x, z, speed
//             lights  each traffic light: 0 green 1 amber 2 red
//             gates   each boom: its state and how far up
//             sec     the security centre's incidents and the flares on the road
//             taxi    the aircraft that taxi: phase and place
//             sharks  how many, and the first one's place
//             sky     hour of the day, the weather type, the nine weather amounts
//             world   craters, bodies lying, flights (field jets and all), players' cars: place of the first three
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/state/medic.h"
#include "engine/vk_engine/state/quarry.h"
#include "engine/vk_engine/state/spacejets.h"
#include "engine/net/net.h"
#include "engine/log.h"
#include "npc/medic.h"
#include "npc/npc.h"
#include "npc/quarry.h"
#include "server/level.h"
#include "engine/vk_engine/server_world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace vibe {

std::string signals_audit();       // signals.cpp
std::string gates_audit();         // gates.cpp
std::string security_audit();      // security_world.cpp
std::string taxi_audit();          // taxi_world.cpp
std::string sharks_audit();        // sharks.cpp
std::string srv_audit();           // server_world.cpp

bool net_audit_on() { static const bool on = std::getenv("VIBE_LOG_NET") != nullptr; return on; }

void MultiplayerSys::net_audit(float dt) {
    // VIBE_DUMP_LEVEL=<path>: THE LEVEL AS THE SERVER MODULE NEEDS IT, written once the world stands (the road,
    // the sites, the lights, the booms - server/level.h). `vibe_server <path>` then runs the real station, road,
    // lights and booms with no window. The file in the repository: levels/city/world/home.server.level - write it
    // again when a road, a site, a light or a gate moved.
    if (static const char* dump = std::getenv("VIBE_DUMP_LEVEL"); dump && eng.npc_ && !eng.npc_->replica()) {
        static bool done = false;
        if (!done && eng.frame_number_ > 300 && !srv_world().lights.empty() && !srv_world().gates.empty()) {
            done = true;
            const server::Level l = server::level_of(*eng.npc_, srv_world(), eng.rt_.water_level);
            const bool ok = server::save_level(l, dump);
            log::infof("[server] the level for the server module %s %s: the course %zu points (%.0f m), %zu sites, %zu junctions, %zu lights, %zu booms",
                       ok ? "written to" : "COULD NOT BE WRITTEN to", dump, l.road.size(), double(l.road_step) * double(l.road.size()), l.sites.size(), l.junctions.size(), l.lights.size(), l.gates.size());
        }
    }
    // VIBE_SHOT_AT_MS=<ms>: the picture at that moment of the SESSION's clock (the host's, as every machine
    // knows it), once this machine hosts somebody or has joined - a host and a client photograph the same
    // moment (build/trshot/lan_pair.sh). The run ends right after.
    // (2026-12-13, lananim) VIBE_SHOT_AT_MS=<ms>,<ms>,..,<ms>: a picture at each of those moments - the earlier ones as
    // <the --screenshot path>_1.png, _2.png, .. (the path's own picture is the last moment's, and ends the run)
    static const std::vector<double> shot_list = [] {
        std::vector<double> v;
        if (const char* e = std::getenv("VIBE_SHOT_AT_MS")) for (const char* q = e; q && *q;) { v.push_back(std::atof(q)); q = std::strchr(q, ','); if (q) ++q; }
        return v;
    }();
    if (shot_list.size() > 1 && eng.net_ && !eng.opts_.screenshot_path.empty()) {
        static size_t next = 0;
        const net::Role r = eng.net_->role();
        if (next + 1 < shot_list.size() && (r == net::Role::Host || r == net::Role::Client) && eng.net_->clock_known() && eng.net_->session_ms() >= shot_list[next] && eng.pending_screenshot_path_.empty()) {
            ++next;
            std::string p = eng.opts_.screenshot_path;
            const size_t dot = p.rfind('.');
            p.insert(dot == std::string::npos ? p.size() : dot, "_" + std::to_string(next));
            eng.pending_screenshot_path_ = p;
            log::infof("[netaudit] picture %zu at session time %.0f ms", next, eng.net_->session_ms());
        }
    }
    if (static const double shot_at = shot_list.empty() ? -1.0 : shot_list.back(); shot_at > 0.0 && eng.net_) {
        static bool done = false;
        const net::Role r = eng.net_->role();
        if (!done && (r == net::Role::Host || r == net::Role::Client) && eng.net_->clock_known() && eng.net_->session_ms() >= shot_at) {
            done = true;
            eng.opts_.screenshot_after_frames = int(eng.frame_number_) + 2;
            eng.opts_.max_frames = int(eng.frame_number_) + 40;
            log::infof("[netaudit] the picture at session time %.0f ms", eng.net_->session_ms());
        }
    }
    if (!net_audit_on()) return;
    // THE PICTURE'S OWN CHECK, every frame, on a host as on a client (the host's numbers are what a client's
    // are held against): a car that is somewhere else than its speed allows since the last frame (a JUMP:
    // more than 3 x speed x dt + 1.5 m), and two cars of which one drives whose middles are within 1.5 m (ONE
    // IN THE OTHER). Counted per second, said in the "picture" line.
    static int jumps = 0, inside = 0;
    static float worst_jump = 0.0f;
    // (... and a remote PLAYER who is somewhere else than his velocity allows since the last frame - more than 3 x speed x dt
    //  + 0.25 m - or who stands for a frame while his velocity says he goes: the players' stream, engine/net/player_stream.h)
    static int p_jumps = 0, p_stalls = 0;
    static float p_worst = 0.0f, p_way = 0.0f;
    if (eng.net_) {
        struct PWas { uint32_t id; glm::vec3 pos; uint32_t frame; };
        static std::vector<PWas> pwas;
        for (const auto& p : eng.net_->players()) {
            if (!p.fresh) continue;
            const glm::vec3 at(p.state.px, p.state.py, p.state.pz);
            const float sp = glm::length(glm::vec3(p.state.vx, p.state.vy, p.state.vz));
            PWas* w = nullptr;
            for (PWas& x : pwas) if (x.id == p.id) w = &x;
            if (!w) { pwas.push_back({ p.id, at, 0u }); w = &pwas.back(); }
            else if (w->frame + 1 == uint32_t(eng.frame_number_) && dt > 0.0f && !p.teleported) {
                const float d = glm::distance(at, w->pos);
                p_way += d;
                if (d > 3.0f * sp * dt + 0.25f) { ++p_jumps; p_worst = std::max(p_worst, d); }
                if (sp > 1.0f && d < 0.1f * sp * dt) ++p_stalls;
            }
            w->pos = at; w->frame = uint32_t(eng.frame_number_);
        }
    }
    static char worst_who[96] = "";
    {
        struct Was { glm::vec3 pos; uint32_t frame; };
        static std::vector<Was> was;
        if (was.size() < eng.npc_views_.size()) was.resize(eng.npc_views_.size(), Was{ glm::vec3(0.0f), 0u });
        static std::vector<const npc::View*> near_cars;
        near_cars.clear();
        const glm::vec3 eye = eng.player_.eye_position();
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& v = eng.npc_views_[i];
            if (v.hidden || v.kind != npc::Kind::Car) continue;
            Was& w = was[i];
            if (w.frame + 1 == uint32_t(eng.frame_number_) && dt > 0.0f && glm::distance(v.pos, eye) < 1000.0f) {      // (within sight: the fleets' cars far off are told every four seconds)
                const float d = glm::distance(v.pos, w.pos);
                if (d > 3.0f * std::abs(v.speed) * dt + 1.5f) {
                    ++jumps;
                    // (the first hundred, each: which car, from where to where, in how long - with VIBE_NET_TRACE_VIEW on the host: whose leap it is)
                    if (static int said = 0; said < 100) { ++said; log::infof("[netaudit] t=%u jump: car %d %.1f m in %.1f ms, (%.1f, %.1f) -> (%.1f, %.1f), %.1f m/s, %.0f m from the eye", eng.net_ ? eng.net_->render_time_ms() : 0u, int(v.id), double(d), double(dt) * 1000.0, double(w.pos.x), double(w.pos.z), double(v.pos.x), double(v.pos.z), double(v.speed), double(glm::distance(v.pos, eye))); }
                    if (d > worst_jump) { worst_jump = d; std::snprintf(worst_who, sizeof(worst_who), "car %d, %.0f m from the eye, %.1f m/s, pose %d", int(v.id), double(glm::distance(v.pos, eye)), double(v.speed), int(v.pose)); }
                }
            }
            w.pos = v.pos; w.frame = uint32_t(eng.frame_number_);
            if (glm::distance(v.pos, eye) < 400.0f) near_cars.push_back(&v);
        }
        for (size_t a = 0; a < near_cars.size(); ++a)
            for (size_t b = a + 1; b < near_cars.size(); ++b) {
                const npc::View& x = *near_cars[a]; const npc::View& y = *near_cars[b];
                if (x.pose != npc::Pose::Drive && y.pose != npc::Pose::Drive) continue;
                if (glm::distance(x.pos, y.pos) < 1.5f) ++inside;
            }
    }
    static float acc = 0.0f;
    static net::Session::Stats last{};
    acc += dt;
    if (acc < 1.0f) return;
    const float secs = acc; acc = 0.0f;
    const uint32_t t = eng.net_ ? eng.net_->render_time_ms() : 0u;
    if (eng.net_) {
        const net::Session::Stats s = eng.net_->stats();
        if (s.tx_bytes < last.tx_bytes || s.rx_bytes < last.rx_bytes) last = {};
        log::infof("[netaudit] t=%u net role=%s players=%zu tx %.0f B/s %.0f pk/s rx %.0f B/s %.0f pk/s dropped states %u events %u",
                   t, eng.net_->role_name(), eng.net_->players().size() + 1,
                   double(s.tx_bytes - last.tx_bytes) / secs, double(s.tx_packets - last.tx_packets) / secs,
                   double(s.rx_bytes - last.rx_bytes) / secs, double(s.rx_packets - last.rx_packets) / secs, s.dropped_states, s.dropped_events);
        // (what the sent bytes are: by kind of message, bytes a second)
        static constexpr const char* kKind[] = { "?", "player", "players", "events", "hello", "world", "cars", "-", "dents", "planes", "ambulances", "lorries", "taxiing", "snapshots", "acks", "join", "works", "car-clock", "crashes" };
        static_assert(std::size(kKind) == std::size(s.tx_kind));
        std::string by;
        for (size_t k = 0; k < std::size(kKind); ++k) if (s.tx_kind[k] != last.tx_kind[k]) { char b[48]; std::snprintf(b, sizeof(b), " %s %.0f", kKind[k], double(s.tx_kind[k] - last.tx_kind[k]) / secs); by += b; }
        log::infof("[netaudit] t=%u sent B/s by kind:%s", t, by.c_str());
        // (the players' states, per client - player_stream.h: packets, bytes and states so far, and those by his band)
        for (const auto& p : eng.net_->players()) {
            uint64_t st[7];
            if (eng.net_->player_feed_stats(p.id, st))
                log::infof("[netaudit] players' states to %08X so far: %llu packets, %llu B, %llu states (near %llu, mid %llu, far %llu, beyond %llu)", p.id,
                           (unsigned long long)st[0], (unsigned long long)st[1], (unsigned long long)st[2], (unsigned long long)st[3], (unsigned long long)st[4], (unsigned long long)st[5], (unsigned long long)st[6]);
        }
        last = s;
    }
    if (const std::string r = srv_audit(); !r.empty()) log::infof("[netaudit] t=%u repl %s", t, r.c_str());
    {
        int people = 0, cars = 0, driving = 0;
        std::string first;
        int listed = 0;
        for (const npc::View& v : eng.npc_views_) {
            if (v.hidden) continue;
            if (v.kind == npc::Kind::Person) { ++people; continue; }
            ++cars;
            if (v.pose != npc::Pose::Drive) continue;
            ++driving;
            if (listed < 4) { char b[96]; std::snprintf(b, sizeof(b), " #%d (%.1f, %.1f) %.1f m/s", int(v.id), double(v.pos.x), double(v.pos.z), double(v.speed)); first += b; ++listed; }
        }
        log::infof("[netaudit] t=%u views %zu: people %d cars %d driving %d;%s", t, eng.npc_views_.size(), people, cars, driving, first.c_str());
        log::infof("[netaudit] t=%u picture: %d jumps of a car this second (the worst %.1f m: %s), %d frames x pairs of cars one in the other (within 400 m)", t, jumps, double(worst_jump), jumps ? worst_who : "-", inside);
        if (eng.net_ && !eng.net_->players().empty()) log::infof("[netaudit] t=%u players: %d jumps of a player this second (the worst %.2f m), %d frames he stood while his velocity said he went; %.1f m gone", t, p_jumps, double(p_worst), p_stalls, double(p_way));
        p_jumps = 0; p_stalls = 0; p_worst = 0.0f; p_way = 0.0f;
        jumps = 0; inside = 0; worst_jump = 0.0f;
        int amb = 0, lor = 0;
        if (eng.medic_) amb = int(eng.medic_->units.size());
        if (eng.quarry_) lor = int(eng.quarry_->units.size());
        std::string u;
        if (eng.medic_ && !eng.medic_->units.empty()) { char b[96]; std::snprintf(b, sizeof(b), " ambulance 0 phase %d (%.1f, %.1f)", int(eng.medic_->units[0].phase), double(eng.medic_->units[0].pos.x), double(eng.medic_->units[0].pos.z)); u += b; }
        if (eng.quarry_ && !eng.quarry_->units.empty()) { char b[96]; std::snprintf(b, sizeof(b), " lorry 0 phase %d (%.1f, %.1f)", int(eng.quarry_->units[0].phase), double(eng.quarry_->units[0].pos.x), double(eng.quarry_->units[0].pos.z)); u += b; }
        log::infof("[netaudit] t=%u fleets ambulances %d lorries %d;%s", t, amb, lor, u.c_str());
    }
    log::infof("[netaudit] t=%u lights %s", t, signals_audit().c_str());
    log::infof("[netaudit] t=%u gates %s", t, gates_audit().c_str());
    log::infof("[netaudit] t=%u sec %s", t, security_audit().c_str());
    log::infof("[netaudit] t=%u taxi %s", t, taxi_audit().c_str());
    log::infof("[netaudit] t=%u sharks %s", t, sharks_audit().c_str());
    {
        const float* c = &eng.wx_cur_.cover;
        log::infof("[netaudit] t=%u sky hour %.3f type %d season %d; %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f", t, double(eng.rt_.time_of_day), eng.rt_.weather_preset, eng.rt_.season,
                   double(c[0]), double(c[1]), double(c[2]), double(c[3]), double(c[4]), double(c[5]), double(c[6]), double(c[7]), double(c[8]));
    }
    {
        int bodies = 0, flights = 0;
        for (const Corpse& c : eng.corpses_) if (c.rag) ++bodies;
        if (eng.spacejet_) for (const auto& f : eng.spacejet_->flights) if (!f.dead) ++flights;
        std::string cars;
        for (size_t i = 0; i < eng.jeep_all_.size() && i < 3; ++i) {
            const JeepState& J = *eng.jeep_all_[i];
            if (!J.loaded || !J.posed) continue;
            char b[64]; std::snprintf(b, sizeof(b), " car %zu (%.1f, %.1f)", i, double(J.st.body[3].x), double(J.st.body[3].z)); cars += b;
        }
        log::infof("[netaudit] t=%u world craters %zu bodies %d flights %d players' cars %zu;%s", t, eng.craters_.size(), bodies, flights, eng.jeep_all_.size(), cars.c_str());
    }
}

}  // namespace vibe
