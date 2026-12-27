#include "engine/net/net.h"
#include "engine/vk_engine/server_world.h"
#include "engine/net/join_state.h"
#include "engine/net/air_events.h"
#include "engine/prop_break.h"
#include "engine/jobs.h"
#include "server/launch_pad.h"
#include "island.h"
#include "services.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <thread>

using namespace vibe;
namespace {
volatile std::sig_atomic_t stopping = 0;
void interrupt(int) { stopping = 1; }

struct Changes {
    server::LaunchPad launch;
    std::map<uint32_t,join_state::Prop> props;
    std::map<uint8_t,float> aircraft;
    std::vector<glm::vec3> destroyed;
    void air(const net::Event& e) {
        const auto what=e.to&255u;
        uint8_t plane=uint8_t(e.to>>8);
        if(what==net::EvPlaneHp && plane<net::kMaxPlanes) {
            if(e.v>=99.5f) aircraft.erase(plane);
            else aircraft[plane]=std::clamp(e.v,0.f,100.f);
        } else if(what==net::EvAaDown && destroyed.size()<join_state::kMaxAa) {
            glm::vec3 at(e.a[0],e.a[1],e.a[2]);
            for(auto p:destroyed) if(glm::distance(p,at)<1.f) return;
            destroyed.push_back(at);
        }
    }
    void receive(const net::Event& e, npc::World& npc, server::Services& services) {
        if(e.kind==net::Event::Air) air(e);
        else if (e.kind==net::Event::Rocket) launch.receive(npc,e.a[0],e.a[1]);
        else if (e.kind==net::Event::Door && e.to<=65535) {
            const int door=srv_world().door_of(uint16_t(e.to));
            if (door>=0) srv().use_door(size_t(door));
        } else if (e.kind==net::Event::Crater) {
            glm::vec3 at(e.a[0],e.a[1],e.a[2]);
            srv_crater_told(at,e.v);
            services.crater(at,e.v);
        } else if (e.kind==net::Event::NpcHit && e.to<npc.state().size()) {
            const auto v=npc.state()[e.to];
            if(v.id!=e.to || v.hidden || v.pos.y<-19000.f) return;
            if(std::abs(e.v)<1.f && glm::distance(v.pos,glm::vec3(e.a[0],e.a[1],e.a[2]))>6.f) return;
            if(npc.kill(int(e.to))) services.casualty(v.pos);
        } else if (e.kind==net::Event::SharkHit && e.v>0 && e.v<=60.f) {
            auto& sea=srv_world().sharks;
            for(size_t i=0;i<sea.s.size();++i) if(sea.s[i].id==e.to) {
                npc::shark::hurt(sea,int(i),e.v,{e.a[0],e.a[1],e.a[2]});
                npc::shark::scare(sea,sea.s[i].pos,40.f);
                break;
            }
        } else if (e.kind==net::Event::PropBreak) {
            prop_break::Told t;
            if (!prop_break::unpack(e.to,e.a,e.b,e.v,t)) return;
            auto& p=props[t.id];
            p.id=t.id;
            if (t.why==3) p.dark=true;
            else p.fallen=true;
        } else if (e.kind==net::Event::NpcCarPush && e.to<npc::kMaxViews) {
            if (e.to>=npc::kMaxAgents && ((e.to-npc::kMaxAgents)&1u)) return;
            glm::vec3 dv(e.a[0],0,e.a[2]);
            if (!std::isfinite(glm::length(dv)+e.b[0])) return;
            if (glm::length(dv)>30.f) dv=glm::normalize(dv)*30.f;
            npc.push_car(int(e.to),dv,std::clamp(e.b[0],-2.5f,2.5f),e.v==1.f);
        }
    }
    void join(net::Session& session, uint32_t id) const {
        std::vector<uint8_t> first;
        srv_join_bytes(first);
        join_state::Extra extra;
        extra.aa_down=destroyed;
        for(auto [id,hp]:aircraft) extra.planes.push_back({id,hp});
        for (auto& [key,p]:props) extra.props.push_back(p);
        for (auto& page:join_state::pages(std::move(first),extra,net::Session::kMaxJoinBytes))
            session.send_join_state(id,page.data(),page.size());
    }
};
}

int run_listener(int argc, char** argv, npc::World& world) {
    char* end=nullptr;
    const auto duration=argc==4 ? std::strtol(argv[3],&end,10) : 0;
    net::Session session;
    const net::Session::Direct target{true,argc>2 ? argv[2] : "",true};
    if (argc<3 || argc>4 || (end && (*end || duration<=0)) || !session.start("Server",nullptr,&target)) {
        std::fprintf(stderr,"Usage: vibe_server --listen IPv4:port [seconds]\n");
        return 2;
    }
    std::signal(SIGINT,interrupt);
    jobs::init();
    std::printf("[server] listening on UDP port %u\n",unsigned(session.port()));
    std::fflush(stdout);
    Changes changes;
    server::Services services;
    server::Island island;
    std::map<uint32_t,uint32_t> seen;
    net::WorldState weather{};
    weather.preset=-1; weather.day_night=1; weather.time_of_day=12;
    weather.day_len_min=120; weather.change_min=10; weather.transition_s=5;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    double next=0, announce=0;
    while (!stopping) {
        const double now=std::chrono::duration<double>(Clock::now()-start).count();
        if (duration && now>=duration) break;
        session.update(now,{});
        if (session.take_world(weather)) announce=0;
        for (const auto& event:session.take_events()) changes.receive(event,world,services);
        std::erase_if(seen,[&](auto& p){return !session.player_epoch(p.first);});
        for (const auto& p:session.players()) {
            auto& epoch=seen[p.id];
            if (epoch==session.player_epoch(p.id)) continue;
            epoch=session.player_epoch(p.id);
            changes.join(session,p.id);
            session.send_world(weather,p.id);
        }
        if (now>=announce) {
            session.send_world(weather);
            announce=now+1;
        }
        if (now>=next) {
            constexpr float dt=.05f;
            changes.launch.step(world,dt);
            services.obstacles();
            next=std::max(next+dt,now-.1);
            if (weather.day_night && weather.day_len_min>0)
                weather.time_of_day=std::fmod(weather.time_of_day+dt*.4f/weather.day_len_min,24.f);
            if (weather.weather_on) for(int i=0;i<9;++i)
                weather.cur[i]+=(weather.tgt[i]-weather.cur[i])*std::min(1.f,dt/std::max(.05f,weather.transition_s));
            island.tick(session);
            srv().set_time_of_day(weather.time_of_day);
            std::vector<server::CarIn> cars;
            for (const auto& c:session.cars()) if (c.fresh) {
                const auto& s=c.state;
                server::CarIn car;
                car.index=c.key; car.c={s.p[0],s.p[1],s.p[2]}; car.vel={s.v[0],s.v[2]};
                const glm::vec3 f=glm::quat(s.q[3],s.q[0],s.q[1],s.q[2])*glm::vec3(0,0,-1);
                car.yaw=std::atan2(f.x,-f.z);
                cars.push_back(car);
            }
            srv().set_cars(std::move(cars));
            srv_background(session,&world,dt);
            services.publish(session);
            srv().take_log();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    session.stop();
    jobs::shutdown();
    return 0;
}
