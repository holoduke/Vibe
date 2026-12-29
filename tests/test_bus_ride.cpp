// Into a bus, on to a seat and out again: npc/bus_ride.h, npc/npc_bus_ride.cpp.
#include <catch2/catch_test_macros.hpp>
#include "npc/bus_ride.h"
#include "npc/npc.h"
#include <set>

using namespace vibe;
namespace br = npc::busride;

TEST_CASE("bus ride: a way to every seat goes through the door and along the aisle, without a jump", "[bus][busride]") {
    constexpr float dt=1.f/60;
    for (const float edge : {2.0f,2.4f}) for (const float top : {.05f,.14f,.24f}) for (int k=0;k<br::kSeats;++k) {
        if (!br::seat_there(k)) continue;
        const br::Kerb kerb{edge,.02f,top};
        const br::Ride rides[]={br::way_in(k,br::queue(k%7,kerb),kerb),br::way_out(k,kerb)};
        for (const bool out : {false,true}) {
            const auto& w=rides[out ? 1 : 0];
            CAPTURE(k,edge,top,out);
            CHECK(w.trip.total()<16);
            CHECK(w.door>0); CHECK(w.clear>=w.door); CHECK(w.clear<=w.trip.total());
            CHECK(std::abs(w.trip.at(w.door).pos.x-.95f)<.12f);      // (in the doorway at that moment, from the front seats too: the next one's turn is counted from it)
            const auto last=w.trip.at(out ? 0 : w.trip.total());
            CHECK(last.seat_lift>0);
            CHECK(glm::distance(last.pos,br::seated(k).pos)<1e-4f);
            npc::Passenger b=w.trip.at(0);
            for (float s=dt;s<w.trip.total();s+=dt) {
                const auto r=w.trip.at(s);
                CAPTURE(s,r.pos.x,r.pos.y,r.pos.z);
                REQUIRE(glm::distance(r.pos,b.pos)<.03f);
                REQUIRE(std::abs(std::remainder(r.yaw-b.yaw,6.2831853f))<.13f);
                REQUIRE(std::abs(r.speed-b.speed)<.08f);
                // Through the side only at the door, on the step there; in it, between the rows and before one's own seat.
                if (std::abs(r.pos.x-1.2f)<.2f) { REQUIRE(std::abs(r.pos.z-br::kDoor)<.33f); REQUIRE(r.pos.y<br::kFloor); }
                if (r.pos.x<.9f) { REQUIRE(r.pos.y>.28f); REQUIRE(r.pos.y<br::kFloor+.01f); }
                if (r.pos.z>-2.2f && r.pos.x<1.2f && r.pos.z<br::before_seat(k).z-.35f) REQUIRE(std::abs(r.pos.x)<.12f);
                b=r;
            }
        }
        // Somebody who walks up to it goes on at his own pace.
        const auto from=br::queue(0,kerb)+glm::vec3(.4f,0,.7f);
        const auto start=br::set_off(k,from,1.2f,kerb);
        const auto w=br::way_in(k,start.from,kerb);
        CHECK(glm::distance(w.trip.at(start.at).pos,from)<.04f);
        CHECK(w.trip.at(start.at).speed>.95f);
    }
}

TEST_CASE("bus ride: a pair of one's own, then a place beside somebody; never a seat twice, nor where the door is", "[bus][busride]") {
    for (uint32_t who=0;who<40;++who) {
        uint32_t taken=0;
        int n=0;
        for (int k;(k=br::pick_seat(taken,who*97+uint32_t(n)))>=0;++n) {
            CAPTURE(who,n,k);
            REQUIRE(br::seat_there(k));
            REQUIRE_FALSE(taken>>k&1u);
            if (n<11) CHECK_FALSE(taken>>(k^1)&1u);
            taken|=1u<<k;
        }
        CHECK(n==22);
    }
}

// The whole of it, by the people of a line of three places.
TEST_CASE("bus ride: they wait for who gets off, step in one by one, sit down each on a seat, and the bus waits for them", "[bus][busride]") {
    npc::Road road;
    road.length=3000;
    const float R=3000/6.2831853f;
    road.at=[R](float s, glm::vec3& pos, glm::vec2& dir) {
        const float a=s/R;
        pos={R*std::sin(a),0,-R*std::cos(a)};
        dir={std::cos(a),std::sin(a)};
        return true;
    };
    npc::World w;
    w.set_road(road);
    std::vector<glm::vec3> hints, dests;
    for (int k=0;k<3;++k) {
        const float a=6.2831853f*float(k)/3;
        hints.push_back({R*std::sin(a),0,-R*std::cos(a)});
        dests.push_back({(R+30)*std::sin(a),0,-(R+30)*std::cos(a)});
    }
    w.set_bus(hints,dests,2);
    w.populate(11);
    constexpr float dt=.1f;      // (npc::kStep)
    std::vector<npc::View> last;
    int in=0, out=0, seated=0, together=0;
    for (int step=0;step<15*60*10;++step) {
        w.update(dt);
        const auto& now=w.state();
        for (size_t b=0;b<now.size();++b) {
            const auto& bus=now[b];
            if (bus.kind!=npc::Kind::Car || !(bus.style&npc::kCarBus)) continue;
            const bool doors=bus.style&npc::kCarBusDoors;
            const auto local=[&](glm::vec3 p) {
                const glm::vec3 d=p-bus.pos;
                const float s=std::sin(bus.yaw), c=std::cos(bus.yaw);
                return glm::vec3(d.x*c+d.z*s,d.y,-d.x*s+d.z*c);
            };
            int doorway=0;
            std::set<int> cushions;
            for (size_t i=0;i<now.size() && last.size()==now.size();++i) {
                const auto& v=now[i]; const auto& p=last[i];
                if (v.kind!=npc::Kind::Person || v.hidden || p.hidden) continue;
                const auto q=local(v.pos);
                if (std::abs(q.x)>1.2f || std::abs(q.z)>4.4f || q.y>2) continue;
                CAPTURE(step*dt,i,b,q.x,q.y,q.z,int(v.pose),int(v.act),doors,bus.speed);
                if (v.pose==npc::Pose::Sit) {
                    ++seated;
                    CHECK(std::abs(q.y-br::kCushion)<.03f);
                    CHECK(cushions.insert(int(std::round((q.x+.85f)/.05f))*1000+int(std::round((q.z+2.2f)/.05f))).second);
                    if (p.pose!=npc::Pose::Sit) { ++in; CHECK(p.act==npc::Act::SitDown); CHECK(std::abs(bus.speed)<.01f); }
                } else {
                    // On his feet in it: it stands, with its doors open, and he does not jump.
                    REQUIRE(std::abs(bus.speed)<.01f);
                    REQUIRE(doors);
                    if (p.pose!=npc::Pose::Sit) REQUIRE(glm::distance(v.pos,p.pos)<.17f);
                    else { ++out; CHECK(v.act==npc::Act::StandUp); }
                    if (q.x>.70f && std::abs(q.z-br::kDoor)<.6f) ++doorway;
                }
            }
            together+=doorway>1;
            // It has closed its doors before it goes.
            if (std::abs(bus.speed)>.1f) CHECK_FALSE(doors);
        }
        last=now;
    }
    REQUIRE(w.sane());
    CAPTURE(in,out,seated,w.bus_census());
    CHECK(in>=20);
    CHECK(out>=15);
    CHECK(together==0);
    CHECK(w.bus_census().find("left behind at the door 0")!=std::string::npos);
}
