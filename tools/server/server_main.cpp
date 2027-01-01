// vibe_server: THE SERVER MODULE WITHOUT A GAME ROUND IT (src/server/server.h). No window, no Vulkan, no
// sound or renderer. Use --listen for the live world and --crowd for loopback observers.
//   vibe_server --listen <IPv4:port> [seconds]
//   vibe_server --exercise <IPv4:port>
//   vibe_server --traffic <days> [seed] [near|far] [log]       (months of traffic, no clock: traffic_sim.cpp)
//
//   vibe_server [level file] [seconds=60] [clients=2] [realtime|mix]
//
// `mix` (2026-12-13, the interest round - docs/ARCHITECTURE.md "LAN: what each player is told"): the pretended
// clients are one who STANDS at the busiest place, one who DRIVES the course at 28 m/s, one who FLIES a circle of
// 1.5 km at 300 m over it, and so on in turn; at the end each one's bytes a second (the first five seconds - the
// join - apart), what his packets cost the host to make, and how far what he is shown is from the world.
//
// WITH A LEVEL FILE (levels/city/world/home.server.level, written by the game with VIBE_DUMP_LEVEL - server/level.h;
// run from the game's folder, the nav files are read from assets/): THE GAME'S OWN coast road, service
// station, pavilion, launch pad, gates' guards, airfield, quarry and quarter with their people, the junction's
// lights and the seven booms, populated with the game's seed. Each pretended client stands at one of the places.
// WITHOUT:
// It builds a SMALL WORLD OF ITS OWN (a ring road, a service station's people and cars, one junction with
// lights, one gate), steps it twenty times a second and makes every pretended client - each walks its own
// circle - its packets exactly as the game's host does (ClientRep), takes them in on a Replica and prints
// once a simulated second what each was told and the bytes. `realtime`: a second takes a second.
// The live listener also assembles the island's traffic, fleets, aircraft and
// harbour from the game assets. The offline benchmark uses just the level.
#include "engine/service_sites.h"
#include "engine/bus_line.h"
#include "engine/island_traffic.h"
#include "engine/highway.h"
#include "engine/highway_net.h"
#include "city_roads.h"
#include "engine/terrain.h"
#include "server/level.h"
#include "engine/vk_engine/server_world.h"
#include "server/server.h"
#include "server/views.h"
#include "engine/net/player_interest.h"
#include "npc/cost.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace vibe;
using namespace vibe::server;

namespace {
npc::Road ring_road() {
    npc::Road r;
    r.length = 2000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float R = 2000.0f / 6.2831853f;
        const float a = s / R;
        pos = glm::vec3(40.0f + R - R * std::cos(a), 0.0f, R * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}
const char* kSite =
    "node w_a -6 0 0\nnode w_b -6 0 10\nnode shop -12 0 10\nnode till -14 0 6\nnode fc 3 0 0\nnode pump13a 10 0 -3\nnode pump13b 10 0 2\n"
    "link w_a w_b\nlink w_b shop\nlink shop till\nlink w_a fc\nlink fc pump13a\nlink fc pump13b\n"
    "seat booth -13 0.5 12 0\nseat booth -13 0.5 13 3.1416\nseat stool -15 0.8 11 1.57\nseat picnic -8 0.5 -6 0\nseat bench -7 0.5 -8 0\nseat chair -14 0.5 14 0\n"
    "spot browse -12 0 8 0\nspot browse -11 0 8 0\nspot pay -14 0 6 1.57\nspot cashier -16 0 6 -1.57\nspot cook -18 0 12 0\nspot serve -16 0 12 0\n"
    "bay -1.25 0 -4 -1.5708\nbay -1.25 0 0 -1.5708\nbay -1.25 0 4 -1.5708\n"
    "stop pump13a 13 0 -2.4 3.1416\nstop pump13b 13 0 2.4 3.1416\n"
    "path in13 38.1 0 -16\npath in13 30 0 -6\npath in13 22 0 -8\npath in13 14 0 -8\npath in13 13 0 -2.4\n"
    "path mid13 13 0 -2.4\npath mid13 13 0 2.4\n"
    "path out13 13 0 2.4\npath out13 14 0 9\npath out13 24 0 8\npath out13 30 0 6\npath out13 38.1 0 17\n"
    "path inpark 38.1 0 -16\npath inpark 30 0 -6\npath inpark 20 0 -12\npath inpark 4 0 -12\npath inpark 3.3 0 -9\n"
    "path aisle 3.3 0 -9\npath aisle 3.3 0 9\n"
    "path outpark 3.3 0 9\npath outpark 8 0 12\npath outpark 24 0 9\npath outpark 30 0 6\npath outpark 38.1 0 17\n";

struct Client {
    uint32_t  id = 0;
    ClientRep rep;
    Replica   rx;
    size_t    bytes = 0, packets = 0;
    glm::vec3 eye{0.0f}, vel{0.0f};
    glm::vec2 look{0.0f};
    int       mode = 0;                          // 0 stands, 1 drives the course, 2 flies
    size_t    join_bytes = 0, run_bytes = 0, peak = 0, sec_bytes = 0;      // the first five seconds, the rest, the worst second
    double    cpu_us = 0.0; size_t builds = 0;
    double    err_sum = 0.0, err_max = 0.0; size_t err_n = 0;      // what he is shown against the world (m, within 150 m of him)
    size_t    told_sum = 0, told_n = 0;
};
}  // namespace

int run_exercise(int argc,char** argv);
int run_crowd(int argc, char** argv);
int run_listener(int argc, char** argv, npc::World& world);
int run_traffic(int argc, char** argv, npc::World& world);

int main(int argc, char** argv) {
    vibe::highway::net::planned_by(vibe::highway::plan_city_roads);
    if (argc > 1 && std::strcmp(argv[1], "--exercise") == 0) return run_exercise(argc,argv);
    if (argc > 1 && std::strcmp(argv[1], "--crowd") == 0) return run_crowd(argc, argv);
    // (a first argument that names a level file: the game's own level - server/level.h)
    const bool months = argc>1 && std::strcmp(argv[1],"--traffic")==0;
    const bool live = months || (argc>1 && std::strcmp(argv[1],"--listen")==0);
    const char* level_path = live ? "levels/city/world/home.server.level" : argc > 1 && std::strstr(argv[1], ".level") ? argv[1] : nullptr;
    const int a0 = level_path ? 2 : 1;
    const double seconds = argc > a0 ? std::atof(argv[a0]) : 60.0;
    const int n_clients = argc > a0 + 1 ? std::max(1, std::min(std::atoi(argv[a0 + 1]), net::kMaxPlayers)) : 2;
    const bool realtime = argc > a0 + 2 && std::strcmp(argv[a0 + 2], "realtime") == 0;
    const bool mix = argc > a0 + 2 && std::strcmp(argv[a0 + 2], "mix") == 0;

    npc::World npcw;
    World& w = srv_world();
    Server& srv = vibe::srv();
    npc::Road course = ring_road();        // (what the driving clients of `mix` follow)
    std::vector<glm::vec3> spots;          // where the pretended clients are: the station, a junction, a gate ...
    if (level_path) {
        Level l; std::string why;
        if (!load_level(l, level_path)) { std::printf("%s is not a level of this version (write it again: VIBE_DUMP_LEVEL=%s with the game)\n", level_path, level_path); return 1; }
        if (!build_level(l, npcw, w, &why)) { std::printf("the level could not be built: %s (run from the game's folder)\n", why.c_str()); return 1; }
        if (live) {
            highway::build(l.water_level);
            auto height=[water=l.water_level](float x,float z){return world_ground_height(x,z,water,9);};
            npcw.set_ground(height,[height,water=l.water_level](float x,float z) {
                if(height(x,z)<water+.35f || world_highway_distance(x,z)<9.f) return false;
                const float dx=height(x+1.5f,z)-height(x-1.5f,z);
                const float dz=height(x,z+1.5f)-height(x,z-1.5f);
                return dx*dx+dz*dz<4.41f;
            });
            npc_commute_set(npcw,l.water_level);
            npcw.set_crossings(&w.crossings);      // (who walks asks before he steps on to a zebra)
            npc_beach_cars_set(npcw);
            npc_bus_set(npcw,height);
        }
        // (where police and soldiers stand by: the file beside the level, home.posts - npc/posts.h. The game reads it too: both count the same people)
        if (std::string f = level_path; f.ends_with(".server.level")) {
            f.replace(f.size() - 13, 13, ".posts");
            std::ifstream in(f); std::stringstream text; text << in.rdbuf();
            std::vector<npc::Post> posts; std::string err;
            if (!npc::parse_posts(text.str(), posts, err)) { std::printf("%s: %s\n", f.c_str(), err.c_str()); return 1; }
            npcw.set_posts(std::move(posts));
        }
        npcw.configure_town("",{},0); // Match the game census without writing a player save.
        npcw.populate(20261124u + (months && argc > 3 ? uint32_t(std::atoi(argv[3])) - 1u : 0u));          // (the game's own seed)
        if (live) npcw.set_road_lines(service_sites::police_lines());      // (the police drive every road, and their posts stand where they stand in the game)
        course = level_road(l);
        for (const auto& s : l.sites) spots.push_back(s.second);
        for (const LightHead& h : l.lights) spots.push_back(h.foot);
        for (const GateBar& g : l.gates) spots.push_back(g.bar);
        std::printf("vibe_server: the level %s - the course %.0f m, %zu sites, %zu junctions, %zu lights, %zu booms\n", level_path,
                    double(l.road_step) * double(l.road.size()), l.sites.size(), l.junctions.size(), l.lights.size(), l.gates.size());
        if (spots.empty() || w.lights.size() < 2 || w.gates.empty()) { std::printf("the level has no site, lights or gate\n"); return 1; }
    } else {
    if (!npcw.load_site_text(kSite, glm::vec3(0.0f))) { std::printf("the built-in site did not load\n"); return 1; }
    npcw.set_road(ring_road());
    npcw.populate(7);
    npc::TcJunction J; J.name = "junction"; J.centre = glm::vec2(500.0f, 500.0f); J.n_phase = 2;
    { npc::TcApproach a; a.name = "main"; a.stop = glm::vec2(502.0f, 482.0f); a.dir = glm::vec2(0.0f, 1.0f); a.phase = 0; J.app.push_back(a); }
    { npc::TcApproach a; a.name = "side"; a.stop = glm::vec2(482.0f, 498.0f); a.dir = glm::vec2(1.0f, 0.0f); a.phase = 1; J.app.push_back(a); }
    const int ji = w.centre.add(J);
    for (int a = 0; a < 2; ++a) {
        LightHead h; h.junction = ji; h.approach = a;
        h.bar = a == 0 ? glm::vec3(502.0f, 0.0f, 484.0f) : glm::vec3(484.0f, 0.0f, 498.0f);
        h.yaw = a == 0 ? 3.14159265f : 1.5707963f; h.foot = h.bar;
        w.lights.push_back(h);
    }
    { GateBar g; g.name = "gate"; g.g.at = glm::vec2(700.0f, 700.0f); g.g.dir = glm::vec2(0.0f, 1.0f); g.g.check_s = 1.0f; g.bar = glm::vec3(700.0f, 0.0f, 700.0f); g.yaw = 3.14159265f; w.gates.push_back(g); }
    }
    srv.attach(&npcw);
    if (months) return run_traffic(argc,argv,npcw);
    if (live) return run_listener(argc,argv,npcw);

    std::vector<Client> clients(static_cast<size_t>(n_clients));
    for (int i = 0; i < n_clients; ++i) { clients[size_t(i)].id = uint32_t(i + 1); clients[size_t(i)].mode = mix ? i % 3 : 0; }
    std::printf("vibe_server: the server module alone - %d agents, %zu lights, %zu gates, %d clients, %.0f s%s\n",
                npcw.agent_count(), w.lights.size(), w.gates.size(), n_clients, seconds, realtime ? " in real time" : "");

    const float dt = 0.05f;
    std::vector<Ent> ents;
    // `mix`: TRAFFIC ON THE COURSE that is not the NPC world's (the level file has no commuters yet): kTraffic cars, both
    // ways, each at its own pace that swells and ebbs - what a client on the highway and one in the air are told about.
    constexpr int kTraffic = 160;
    constexpr uint16_t kTrafficId = 2000;
    struct Tcar { float s = 0.0f, v = 0.0f; glm::vec3 pos{0.0f}; float yaw = 0.0f, turn = 0.0f, grade = 0.0f; bool have = false; };
    std::vector<Tcar> traffic(mix && !std::getenv("VIBE_SERVER_NO_TRAFFIC") ? size_t(kTraffic) : 0u);      // (VIBE_SERVER_NO_TRAFFIC=1: the NPC world alone)
    for (size_t i = 0; i < traffic.size(); ++i) traffic[i].s = course.length * float(i) / float(kTraffic);
    std::vector<uint8_t> pk, ack;
    // VIBE_SERVER_FOG=<metres>: every client sees that far (replication.h see_of_visibility: haze and fog shrink what he is told)
    const float fog_see = std::getenv("VIBE_SERVER_FOG") ? see_of_visibility(float(std::atof(std::getenv("VIBE_SERVER_FOG")))) : 1.0f;
    // `mix`: THE PLAYERS' STATES (engine/net/player_stream.h, protocol 60): every client is a player the others are told of,
    // thirty times a second, each by how near he is to the one told - the bytes with net.cpp's head of five.
    std::vector<net::PlayerFeed> ps_tx(static_cast<size_t>(n_clients));
    std::vector<net::PlayerRx> ps_rx(static_cast<size_t>(n_clients));
    std::vector<size_t> ps_bytes(static_cast<size_t>(n_clients), 0);
    std::vector<net::PlayerInterest> interest(clients.size());
    net::PlayerRoster roster;
    net::PlayerInterest::Selection selection;
    std::vector<uint8_t> body;
    std::vector<net::PlayerRx::Got> got;
    std::vector<uint32_t> alive;
    std::vector<double> last(clients.size()*clients.size(),0.);
    double worst_gap=0., stream_us=0.;
    size_t peak_bytes=0, ticks=0;
    double ps_next = 0.0;
    double t = 0.0, next_line = 1.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int step = 0; t < seconds; ++step, t += double(dt)) {
        // (VIBE_LOG_NPC_COST=1: every ten simulated seconds what each NPC system cost a step and the agents per level of
        //  simulation - npc/cost.h, npc/brain.h; the levels follow the pretended clients)
        {
            static const bool cost_on = [] { const bool e = std::getenv("VIBE_LOG_NPC_COST") != nullptr; npc::cost::enable(e); return e; }();
            std::string line;
            if (cost_on && npc::cost::end_frame(line, 200)) std::printf("%s\n", line.c_str());
        }
        // the clients: the first stands by the station, the others walk circles further and further out
        std::vector<PlayerIn> players;
        for (int i = 0; i < n_clients; ++i) {
            Client& c = clients[size_t(i)];
            const float r = 30.0f + 150.0f * float(i), a = float(t) * 0.05f + float(i);
            c.eye = glm::vec3(r * std::cos(a), 1.7f, r * std::sin(a));
            // (the game's level: each client walks a 30 m circle round its own spot - the station, the pavilion, ...)
            if (!spots.empty()) c.eye = spots[size_t(i) % spots.size()] + glm::vec3(30.0f * std::cos(a), 1.7f, 30.0f * std::sin(a));
            c.look = glm::vec2(-std::sin(a), std::cos(a));
            c.vel = glm::vec3(0.0f);
            if (mix) {
                const glm::vec3 home = spots.empty() ? glm::vec3(0.0f) : spots[size_t(i / 3) % spots.size()];
                if (c.mode == 0) { c.eye = home + glm::vec3(6.0f * std::cos(a), 1.7f, 6.0f * std::sin(a)); }
                else if (c.mode == 1) {
                    // (the course at 28 m/s, each driver a stretch further on)
                    glm::vec3 p0; glm::vec2 d0;
                    const float s0 = std::fmod(28.0f * float(t) + 700.0f * float(i), course.length);
                    if (course.at(s0, p0, d0)) { c.eye = p0 + glm::vec3(0.0f, 1.2f, 0.0f); c.look = d0; c.vel = glm::vec3(d0.x, 0.0f, d0.y) * 28.0f; }
                } else {
                    // (a circle of 1.5 km at 300 m over the place, 70 m/s)
                    const float w = 70.0f / 1500.0f, b = float(t) * w + float(i);
                    c.eye = home + glm::vec3(1500.0f * std::cos(b), 300.0f, 1500.0f * std::sin(b));
                    c.look = glm::vec2(-std::sin(b), std::cos(b)); c.vel = glm::vec3(c.look.x, 0.0f, c.look.y) * 70.0f;
                }
            }
            PlayerIn p; p.id = c.id; p.eye = c.eye; p.on_foot = c.mode == 0; p.feet = c.eye - glm::vec3(0.0f, 1.7f, 0.0f);
            p.look = c.look; p.vel = c.vel;
            players.push_back(p);
        }
        srv.set_players(players);
        for (; mix && ps_next < t + double(dt); ps_next += 1.0 / 30.0) {
            const float ahead = float(ps_next - t);
            const auto begin=std::chrono::steady_clock::now();
            roster.clear();
            for (const Client& c : clients) {
                net::PlayerState st;
                const glm::vec3 p = c.eye + c.vel * ahead;
                st.px = p.x; st.py = p.y; st.pz = p.z; st.vx = c.vel.x; st.vy = c.vel.y; st.vz = c.vel.z;
                st.yaw = std::atan2(c.look.x, -c.look.y); st.flags = c.mode == 0 ? net::kFlagGround : 0;
                net::PsView v; v.known = true;
                v.p[0] = p.x; v.p[1] = p.y; v.p[2] = p.z; v.v[0] = c.vel.x; v.v[1] = c.vel.y; v.v[2] = c.vel.z; v.yaw = st.yaw;
                v.see = std::clamp((c.mode == 2 ? see_of_height(300.0f) : 1.0f) * fog_see, kSeeMin, kSeeMax);
                roster.add({c.id, uint32_t(ps_next*1000.), net::pack_state(st)}, v);
            }
            roster.finish();
            for (size_t i = 0; i < clients.size(); ++i) {
                interest[i].select(roster,clients[i].id,selection);
                if (!ps_tx[i].build(ps_next*1000., uint32_t(ps_next*1000.), selection.eye,
                                    selection.subjects, selection.count, false, 0, body)) continue;
                peak_bytes=std::max(peak_bytes,body.size()+5);
                if (t >= 5.0) ps_bytes[i] += body.size() + 5;
                if (!ps_rx[i].read(body.data(),body.size(),uint32_t(ps_next*1000.),got,alive)) {
                    std::fprintf(stderr,"player packet failed to decode for client %zu\n",i+1);
                    return 2;
                }
                ps_tx[i].acked(ps_rx[i].ack());
                for (uint32_t id:alive) {
                    if (!id || id>clients.size() || id==clients[i].id) return 2;
                    double& seen=last[i*clients.size()+id-1];
                    worst_gap=std::max(worst_gap,ps_next-seen);
                    seen=ps_next;
                }
            }
            ++ticks;
            stream_us+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
        }
        srv.set_time_of_day(8.0f + float(t) / 3600.0f);
        srv.step(dt);
        const std::string log = srv.take_log();
        if (!log.empty()) std::printf("%s", log.c_str());
        if (step % 2 == 0) {                              // (ten packets a second, as the game's host)
            const uint32_t now = uint32_t(t * 1000.0);
            ents.clear();
            srv.entities(ents, now);
            if (const char* tr = std::getenv("VIBE_SERVER_TRACE")) {      // (VIBE_SERVER_TRACE=<view>: that view's motion as it goes out, every step; -1: the fastest car's)
                static int who = std::atoi(tr);
                if (who < 0 && t > 20.0) { float best = 3.0f; for (const Ent& e : ents) if (e.cls == Cls::View && e.sub && std::abs(e.speed) > best) { best = std::abs(e.speed); who = e.id; } }
                for (const Ent& e : ents) if (e.cls == Cls::View && int(e.id) == who)
                    std::printf("TRACE %u t %u pos %.2f %.2f %.2f yaw %.4f pace %.2f (view %.2f) turn %.3f grade %.3f\n", unsigned(e.id), srv.stamp_ms(now), e.pos.x, e.pos.y, e.pos.z, e.yaw, e.speed, npcw.state()[e.id].speed, e.turn, e.grade);
            }
            for (size_t i = 0; i < traffic.size(); ++i) {
                Tcar& c = traffic[i];
                const float dir = i % 2 ? 1.0f : -1.0f, step = 2.0f * dt;
                c.v = 20.0f + float((i * 7) % 11) + 3.0f * std::sin(float(t) * 0.3f + float(i));
                c.s = std::fmod(c.s + dir * c.v * step + course.length, course.length);
                glm::vec3 p; glm::vec2 d;
                if (!course.at(c.s, p, d)) continue;
                p += glm::vec3(-d.y, 0.0f, d.x) * (1.8f * dir);
                const float yaw = std::atan2(d.x * dir, -d.y * dir);
                // (how it turns and climbs, from the last step to this - as views.cpp measures the NPC world's)
                if (c.have) {
                    float w = yaw - c.yaw;
                    while (w > 3.14159265f) w -= 6.2831853f;
                    while (w < -3.14159265f) w += 6.2831853f;
                    c.turn = w / step;
                    const float along = (p.x - c.pos.x) * std::sin(yaw) - (p.z - c.pos.z) * std::cos(yaw);
                    c.grade = std::abs(along) > 0.05f ? std::clamp((p.y - c.pos.y) / along, -0.31f, 0.31f) : 0.0f;
                }
                c.pos = p; c.yaw = yaw; c.have = true;
                npc::View v;
                v.id = uint16_t(kTrafficId + i); v.kind = npc::Kind::Car; v.pose = npc::Pose::Drive; v.pos = p; v.yaw = yaw; v.speed = c.v; v.look = uint8_t(i * 5);
                Ent e; pack_view(v, e);
                e.turn = c.turn; e.grade = c.grade;
                // (its pace swells and ebbs evenly: where that is an acceleration - views.h kAccelMin - it is told as one, protocol 60)
                if (const float acc = 0.9f * std::cos(float(t) * 0.3f + float(i)); std::abs(acc) >= kAccelMin) e.accel = acc;
                ents.push_back(e);
            }
            const uint32_t stamp = srv.stamp_ms(now);
            for (Client& c : clients) {
                pk.clear(); ack.clear();
                const auto c0 = std::chrono::steady_clock::now();
                Viewer who; who.eye = c.eye; who.vel = c.vel; who.look = c.look;
                who.see = c.mode == 2 ? see_of_height(300.0f) : 1.0f;        // (the flier is 300 m over the place)
                if (fog_see < 1.0f) who.see = std::clamp(who.see * fog_see, kSeeMin, kSeeMax);
                const bool any = c.rep.build(ents, who, stamp, double(now), pk);
                c.cpu_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - c0).count(); ++c.builds;
                if (!any || pk.empty()) continue;
                c.bytes += pk.size(); ++c.packets;
                (t < 5.0 ? c.join_bytes : c.run_bytes) += pk.size(); c.sec_bytes += pk.size();
                if (c.rx.receive(pk.data(), pk.size(), ack) && !ack.empty()) c.rep.ack(ack.data(), ack.size());
            }
        }
        if (t >= next_line) {
            next_line += 1.0;
            // what each is shown against the world as it is now (people and cars within 150 m of him)
            for (Client& c : clients) {
                if (t >= 5.0) c.peak = std::max(c.peak, c.sec_bytes);
                c.sec_bytes = 0;
                c.told_sum += c.rep.stats().relevant; ++c.told_n;
                std::vector<Shown> sh;
                const double now = t * 1000.0;
                c.rx.advance(now);
                c.rx.sample(now, Cls::View, sh);
                for (const Shown& s : sh) {
                    if (s.has_dyn && s.id >= kTrafficId && size_t(s.id - kTrafficId) < traffic.size()) {
                        const Tcar& tc = traffic[size_t(s.id - kTrafficId)];
                        if (glm::distance(tc.pos, c.eye) > 150.0f) continue;
                        const double e = double(glm::distance(tc.pos, s.pos));
                        c.err_sum += e; c.err_max = std::max(c.err_max, e); ++c.err_n;
                        continue;
                    }
                    if (!s.has_dyn || s.id >= npcw.state().size()) continue;
                    const npc::View& v = npcw.state()[s.id];
                    if (view_absent(v) || glm::distance(v.pos, c.eye) > 150.0f) continue;
                    const double e = double(glm::distance(v.pos, s.pos));
                    c.err_sum += e; c.err_max = std::max(c.err_max, e); ++c.err_n;
                }
            }
            if (mix) continue;
            std::printf("t %5.0f s  %zu entities; lights %d %d; gate %d;", t, ents.size(), w.light(w.lights[0]), w.light(w.lights[1]), int(w.gates[0].g.st));
            for (Client& c : clients) {
                const ClientRep::Stats& s = c.rep.stats();
                std::printf("  client %u: told %u (near %u mid %u far %u) %zu B/s", c.id, s.relevant, s.band[0], s.band[1], s.band[2], c.bytes);
                c.bytes = 0; c.packets = 0;
            }
            std::printf("\n");
        }
        if (realtime) std::this_thread::sleep_until(t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(t + double(dt))));
    }
    if (mix) {
        static const char* kMode[3] = { "stands", "drives", "flies" };
        double all = 0.0, cpu = 0.0;
        for (Client& c : clients) {
            const double run = double(c.run_bytes) / std::max(1.0, seconds - 5.0);
            all += run; cpu += c.cpu_us / double(std::max<size_t>(1, c.builds));
            std::printf("client %u %-6s: told %4zu on average; the join (5 s) %6zu B; then %6.0f B/s (%5.1f kbit/s), the worst second %5zu B; a packet costs the host %5.1f us; shown %5.2f m off on average, %5.1f m at worst (%zu samples)\n",
                        c.id, kMode[c.mode], c.told_sum / std::max<size_t>(1, c.told_n), c.join_bytes, run, run * 8.0 / 1000.0, c.peak,
                        c.cpu_us / double(std::max<size_t>(1, c.builds)), c.err_n ? c.err_sum / double(c.err_n) : 0.0, c.err_max, c.err_n);
        }
        for (Client& c : clients) {
            const ClientRep::Stats& s = c.rep.stats();
            std::printf("client %u: %llu records in %llu packets (%llu motions, %llu slow parts, %llu named); motions of people / cars: new %llu / %llu, place %llu / %llu, heading %llu / %llu, stop-go %llu / %llu, cut %llu / %llu, again %llu / %llu\n", c.id,
                        (unsigned long long)s.ents, (unsigned long long)s.packets, (unsigned long long)s.motions, (unsigned long long)s.slows, (unsigned long long)s.names,
                        (unsigned long long)s.why[0][0], (unsigned long long)s.why[0][1], (unsigned long long)s.why[1][0], (unsigned long long)s.why[1][1], (unsigned long long)s.why[2][0], (unsigned long long)s.why[2][1],
                        (unsigned long long)s.why[3][0], (unsigned long long)s.why[3][1], (unsigned long long)s.why[4][0], (unsigned long long)s.why[4][1], (unsigned long long)s.why[5][0], (unsigned long long)s.why[5][1]);
        }
        std::printf("all %d clients: %.0f B/s out of the host; the replication %.1f us a tick (ten a second)\n", n_clients, all, cpu);
        for (size_t i=0; i<clients.size(); ++i)
            for (size_t j=0; j<clients.size(); ++j) if (i!=j)
                worst_gap=std::max(worst_gap,seconds-last[i*clients.size()+j]);
        std::printf("player stream for %d clients including decode and ack, %.1f us/tick, largest packet %zu B, longest presence gap %.3f s\n",
                    n_clients,stream_us/double(std::max<size_t>(1,ticks)),peak_bytes,worst_gap);
        if (peak_bytes>1200 || worst_gap>=2.) return 2;
        double ps_all = 0.0;
        for (size_t i = 0; i < clients.size(); ++i) {
            const net::PlayerFeed::Stats& s = ps_tx[i].stats();
            const double run = double(ps_bytes[i]) / std::max(1.0, seconds - 5.0);
            ps_all += run;
            std::printf("client %u %-6s: the other %d players' states %6.0f B/s (as whole states thirty a second: %d B/s); %llu states told - near %llu, mid %llu, far %llu, beyond %llu\n", clients[i].id, kMode[clients[i].mode], n_clients - 1,
                        run, 30 * (6 + 56 * (n_clients - 1)), (unsigned long long)s.records, (unsigned long long)s.by_band[0], (unsigned long long)s.by_band[1], (unsigned long long)s.by_band[2], (unsigned long long)s.by_band[3]);
        }
        std::printf("all %d clients: the players' states %.0f B/s out of the host (as whole states: %d B/s)\n", n_clients, ps_all, n_clients * 30 * (6 + 56 * (n_clients - 1)));
    }
    std::printf("vibe_server: done; the NPC world took %d steps and is %s\n", npcw.step_count(), npcw.sane() ? "sane" : "NOT sane");
    return npcw.sane() ? 0 : 1;
}
