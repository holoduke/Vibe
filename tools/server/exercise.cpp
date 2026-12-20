// Run against an isolated test listener. Both clients use the game's transport,
// no access to the server world or to one another's caches.
#include "engine/net/net.h"
#include "server/views.h"
#include "engine/net/air_events.h"
#include "engine/net/join_state.h"
#include "engine/vk_engine/server_world.h"
#include <chrono>
#include <cstdio>
#include <thread>

using namespace vibe;
namespace {
struct Receiver {
    server::Replica replica;
    int fleets=0,frames=0,bad=0,shots=0,hits=0,planes=0,cars=0;
    uint32_t first=0,last=0;
    bool continuous() const {return frames>0 && int32_t(last-first)>5000 && !bad;}
    float boatY=0,ropeY=0,flightX=0;
    bool motion=false,tension=false,sky=false,damage=false;
    void read(net::Session& s,uint32_t driver) {
        std::vector<uint8_t> in,ack;
        if(s.take_medic(in) && !in.empty()) fleets|=1;
        if(s.take_quarry(in) && !in.empty()) fleets|=2;
        if(s.take_taxi(in) && !in.empty()) fleets|=4;
        if(s.take_works(in) && !in.empty()) fleets|=8;
        while(s.take_snapshot(in)) {
            ack.clear();
            if(!replica.receive(in.data(),in.size(),ack)) { ++bad; continue; }
            if(!ack.empty()) s.send_snapshot_ack(ack.data(),ack.size());
            last=uint32_t(s.session_ms());
            if(!frames) first=last;
            ++frames;
        }
        while(s.take_join_state(in)) {
            size_t used=srv_join_take(in.data(),in.size());
            join_state::Extra extra;
            if(!used || !join_state::read(in.data()+used,in.size()-used,extra)) ++bad;
            for(auto p:extra.planes) if(p.plane==0 && std::abs(p.hp-73.f)<.6f) damage=true;
        }
        replica.advance(s.session_ms());
        for(auto& e:s.take_events()) if(e.from==driver) {
            if(e.kind==net::Event::Fire) ++shots;
            if(e.kind==net::Event::Hit && e.to==s.id() && e.v==32) ++hits;
        }
        uint32_t from=0;
        net::PlaneState p;
        while(s.take_plane(p,from)) if(from==driver && p.flags&net::kPlanePiloted) ++planes;
        for(auto& c:s.cars()) if(c.sender==driver && c.fresh && c.key==3101 && c.state.v[0]>1) ++cars;
        if(auto q=s.moorings()) {
            float y=q->hulls[0].pos.y, r=q->hulls[1].rope[1][6].y;
            if(boatY!=0) {motion|=std::abs(y-boatY)>.001f; tension|=std::abs(r-ropeY)>.0001f;}
            boatY=y; ropeY=r;
        }
        if(auto a=s.traffic_sky();a && a->count) {
            auto x=a->flights[0].pos.x;
            sky|=flightX!=0 && std::abs(x-flightX)>.01f;
            flightX=x;
        }
    }
    bool check(int round) const {
        std::printf("[exercise] round=%d frames=%d invalid=%d driving=%d shots=%d hits=%d planes=%d flights=%d hull=%d rope=%d fleets=%d prior_damage=%d\n",
            round,frames,bad,cars,shots,hits,planes,int(sky),int(motion),int(tension),fleets,int(damage));
        std::fflush(stdout);
        return continuous() && cars && shots==1 && hits==1 && planes && sky && motion && tension && fleets==15 && (round==1 || damage);
    }
};
}
int run_exercise(int argc,char** argv) {
    if(argc!=3) {std::puts("vibe_server --exercise <test-listener-IPv4:port>");return 2;}
    const net::Session::Direct target{false,argv[2]};
    net::Session driver;
    if(!driver.start("Driver",nullptr,&target)) return 2;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    auto time=[&]{return std::chrono::duration<double>(Clock::now()-start).count();};
    bool good=true;
    for(int round=1;round<=2;++round) {
        net::Session witness;
        if(!witness.start("Passenger",nullptr,&target)) return 2;
        Receiver rx,source;
        auto begin=time();
        bool fired=false;
        while(time()-begin<7.) {
            const double now=time(),elapsed=now-begin;
            net::PlayerState a,b;
            a.px=3427;a.py=22;a.pz=830;a.flags=net::kFlagGround;
            b=a;b.pz-=8;
            driver.update(now,a); witness.update(now,b);
            source.read(driver,0);rx.read(witness,driver.id());
            if(driver.role()==net::Role::Client && driver.clock_known()) {
                net::CarState car;
                car.key=3101; car.flags=net::kCarDriven;
                car.p[0]=3394+3.f*float(now);car.v[0]=3;car.p[1]=22;car.p[2]=827;
                driver.queue_car(car,now);
                net::PlaneState plane;
                plane.flags=net::kPlanePiloted;plane.throttle=.6f;
                plane.p[0]=3460;plane.p[1]=150;plane.p[2]=200+float(now)*75;plane.v[2]=75;
                driver.send_plane(plane);
                if(!fired && elapsed>2.5 && rx.frames>0 && driver.player_epoch(witness.id())) {
                    net::Event e{};
                    e.from=driver.id();e.kind=net::Event::Fire;
                    e.a[0]=a.px;e.a[1]=a.py+.2f;e.a[2]=a.pz;e.b[2]=-1;e.v=1;
                    driver.send_event(e);
                    e.kind=net::Event::Hit;e.to=witness.id();e.a[2]=b.pz;e.v=32;
                    driver.send_event(e);
                    if(round==1) {
                        net::Event hp{};
                        hp.from=driver.id();hp.kind=net::Event::Air;hp.to=net::EvPlaneHp;hp.v=73;
                        driver.send_event(hp);
                    }
                    fired=true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        good=rx.check(round) && source.continuous() && fired && good;
        witness.stop();
    }
    return good?0:1;
}
