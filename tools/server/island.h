#pragma once
#include "engine/flight_coast.h"
#include "engine/gannet_boats.h"
#include "engine/net/net.h"
#include "engine/terrain.h"
#include "engine/volcano.h"
#include "engine/world_places.h"

namespace vibe::server {
// No camera or renderer. Aircraft follow the same scheduled sorties as
// the game host, with a waypoint tracker in place of its visual controller.
class Island {
    using V = glm::vec3;
    static constexpr uint32_t seed=0x5EEDA1u;
    static constexpr float datum=20.9f;
    static float ground(float x,float z) { return world_ground_height(x,z,datum,9); }
    game::air::Coast coast=flight_coast(datum,ground);
    game::air::Clock clock;
    struct Point { V pos; float speed; };
    struct Flight {
        net::AmbientFlight f{};
        std::vector<Point> route;
        size_t next=1;
        float bank=0;
        bool landing=false;
        void add(V p,float v) { route.push_back({p,v}); }
        void launch(uint32_t id) {
            f.id=id; f.pos=route[0].pos; f.speed=route[0].speed;
            f.forward=glm::normalize(route[1].pos-f.pos);
            f.up={0,1,0}; f.scale=1; f.gear=f.base?0.f:1.f;
        }
        bool advance(float dt) {
            if (next>=route.size()) return false;
            const auto& goal=route[next];
            const V d=goal.pos-f.pos;
            float distance=glm::length(d);
            const V forward=distance>.001f?d/distance:f.forward;
            const float turn=glm::cross(f.forward,forward).y;
            bank+=(glm::clamp(turn*2.f,-.62f,.62f)-bank)*dt*2.f;
            const float steer=std::min(1.f,dt*(f.base?4.f:1.55f));
            f.forward=glm::normalize(glm::mix(f.forward,forward,steer));
            V side=glm::cross(f.forward,V(0,1,0));
            if (glm::length(side)<.001f) side={1,0,0};
            side=glm::normalize(side);
            f.up=glm::normalize(glm::cross(side,f.forward)+side*bank);
            f.speed+=std::clamp(goal.speed-f.speed,-5.f*dt,6.f*dt);
            f.pos+=f.forward*f.speed*dt;
            if (f.base) {
                const bool onStrip=f.pos.y-airfield::level(f.pos.x)<3;
                f.phase=landing?(onStrip?5:4):(onStrip?1:2);
                const bool down=landing ? next>1 || distance<900 : onStrip;
                f.gear=glm::clamp(f.gear+(down?-1.f:1.f)*dt*.48f,0.f,1.f);
                if (onStrip) f.pos.y=airfield::level(f.pos.x)+1.55f;
            }
            if (distance<std::max(4.f,f.speed*(f.base?.34f:1.28f))) ++next;
            return next<route.size();
        }
    };
    std::vector<Flight> flights;
    uint32_t serial=0;
    double airTime=0;
    void launch(const game::air::Sortie& s) {
        using namespace game::air;
        for(int i=0;i<s.group && flights.size()<20;++i) {
            Flight v;
            const auto offset=V(-36.f*i,7.f*i,(i%2?1.f:-1.f)*i*33.f);
            auto add=[&](glm::vec2 p,float h,float speed) {
                // Sample along the approach so the new mountain is visible to the pilot.
                v.add(V(p.x,ground(p.x,p.y)+h,p.y)+offset,speed);
            };
            auto strip=[&](float x,float h,float speed) {
                v.add({x,airfield::level(x)+1.55f+h,airfield::kRwyZ},speed);
            };
            if(s.kind==Kind::Patrol) {
                auto path=patrol_route(coast,s.seed,false);
                if(path.wps.empty()) return;
                add(path.spawn,path.agl,path.speed);
                for(const auto& w:path.wps) add(w.xz,w.agl,path.speed);
                add(path.wps.back().xz+path.exit_dir*5200.f,path.agl+490,path.speed);
            } else if(s.kind==Kind::Arrive) {
                v.f.base=1; v.landing=true;
                add(arrival_spawn(coast,s.seed),780,137);
                strip(-2050,245,109); strip(350,0,74); strip(1280,0,9);
            } else {
                v.f.base=1;
                strip(230,0,15); strip(910,0,94); strip(2020,255,124);
                auto path=departure_route(coast,s.seed);
                for(const auto& w:path.wps) add(w.xz,w.agl,path.speed);
            }
            // Raise only the crossing legs over Bruna. Keep both runway ends grounded.
            for(size_t j=1;j<v.route.size();++j) {
                const auto a=v.route[j-1].pos, b=v.route[j].pos;
                const int n=std::max(1,int(glm::distance(a,b)/80));
                float crest=0;
                for(int k=0;k<=n;++k) {
                    const auto p=glm::mix(a,b,float(k)/n);
                    const auto q=volcano::sample(p.x,p.z);
                    if(q.weight>.1f) crest=std::max(crest,q.height);
                }
                if(crest>200) {
                    for(auto index:{j-1,j}) v.route[index].pos.y=std::max(v.route[index].pos.y,crest+280);
                }
            }
            v.launch(++serial);
            flights.push_back(std::move(v));
            if(s.kind!=Kind::Patrol) break;
        }
    }
    const V quay=places::home().origin("gannet",{3500,22.2f,830});
    PhysicsWorld world;
    gannet::Fleet boats{quay};
    double elapsed=0,sendAt=0;
    std::vector<game::air::Sortie> sorties;
public:
    Island() {
        // Put a patrol on station before opening the listener.
        launch(game::air::sortie(seed,game::air::kPatrol,0,game::air::density(2).patrol_s));
    }
    ~Island() {boats.release(world);}
    void tick(net::Session& session,const net::WorldState& weather) {
        constexpr float step=1.f/120.f;
        game::air::due(seed,2,airTime,clock,sorties);
        for(auto& s:sorties) if(s.stream!=game::air::kPatrol || s.k) launch(s);
        sorties.clear();
        airTime+=.05;
        std::erase_if(flights,[](Flight& f){return !f.advance(.05f);});
        const float strength=weather.weather_on?std::clamp(weather.cur[4],0.f,1.f):.17f;
        const glm::vec2 wind=glm::vec2(.8f,.6f)*(3.f+12.f*strength);
        for(int i=0;i<6;++i) {
            elapsed+=1./120.;
            // A sheltered harbour. Deep-water swell and shorter wind chop drive
            // the eight sampling points of each hull, including with no viewers.
            boats.advance(world,step,quay,true,[&](float x,float z){
                const float a=.31f*(x-quay.x)+.16f*(z-quay.z)-float(1.85*elapsed);
                const float b=.36f*(x-quay.x)-.61f*(z-quay.z)-float(2.64*elapsed);
                const float swell=(.09f+.18f*strength)*(std::sin(a)+.32f*std::sin(b));
                return gannet::Surface{datum-1.f+swell,wind*.017f};
            },wind);
            world.step(step);
        }
        if(elapsed+.0001<sendAt) return;
        sendAt=elapsed+.1;
        const double ms=session.session_ms();
        net::AirTraffic sky;
        sky.stamp=uint32_t(ms); sky.seed=seed;
        for(auto& f:flights) sky.flights[sky.count++]=f.f;
        session.send_traffic(sky);
        if(boats.active) session.send_moorings(boats.capture(world,ms),quay+V(-73,0,0));
    }
};
}
