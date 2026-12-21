#include <catch2/catch_test_macros.hpp>
#include "npc/npc.h"
#include "npc/sports.h"
#include "npc/station_fleet.h"
#include "server/views.h"
#include <cstring>

namespace {
namespace sp=vibe::npc::sports;
namespace npc=vibe::npc;
TEST_CASE("Tennis playback stays on the server rally over the loop boundary", "[sports][server]") {
    using namespace vibe::server;
    npc::View player;
    player.style=sp::court+2;
    player.aim={1635.f,66.22f,4081.25f};
    player.act_t=11.85f;
    player.pos=sp::position(player.aim,0,player.style,player.act_t);
    Ent e;
    pack_view(player,e);
    Shown s; s.cls=Cls::View; s.id=e.id; s.has_dyn=true; s.pos=e.pos; s.yaw=e.yaw;
    s.slow_n=e.slow_n; std::memcpy(s.slow,e.slow,kSlowMax);
    s.slow_tick=e.slow_tick; s.slow_age=.47f;
    npc::View result;
    REQUIRE(unpack_view(s,result));
    CHECK(std::abs(result.act_t-.32f)<.001f);
    CHECK(glm::distance(result.pos,sp::position(player.aim,0,player.style,.32f))<.01f);
    // At the far end of the volley drill the player is several metres
    // forward of their station. Reconstruct both coordinates from the clock.
    player.yaw=3.14159265f;
    player.aim={1656.f,66.22f,4056.75f};
    player.act_t=4.2f;
    player.pos=sp::position(player.aim,player.yaw,player.style,player.act_t);
    pack_view(player,e);
    std::memcpy(s.slow,e.slow,kSlowMax);
    s.pos=e.pos; s.yaw=e.yaw; s.slow_tick=e.slow_tick; s.slow_age=.22f;
    REQUIRE(unpack_view(s,result));
    auto expected=sp::position(player.aim,player.yaw,player.style,4.42f);
    CHECK(glm::distance(result.pos,expected)<.01f);
    CHECK(result.pos.z>player.aim.z+5.f);
    for (const auto style:{sp::resting,sp::court_rest}) {
        player.style=style;
        pack_view(player,e);
        std::memcpy(s.slow,e.slow,kSlowMax);
        REQUIRE(unpack_view(s,result));
        CHECK(sp::in_kit(result.style));
        CHECK_FALSE(sp::active(result.style));
        CHECK(sp::court_kit(result.style)==(style==sp::court_rest));
    }
}

TEST_CASE("West Court rallies clear the net, bounce in court and meet the return", "[sports]") {
    for (int c=sp::court;c<sp::court+3;++c) for (int i=0;i<sp::count(c);++i) {
        const float t=i*sp::interval(c);
        auto s=sp::strike(c,i);
        if (!sp::swings(s.kind)) continue;
        const auto first=sp::hit(c,i);
        CAPTURE(c,i);
        REQUIRE(glm::distance(first,sp::ball(c,t))<.0001f);
        if (sp::bounced(c,i)) {
            const auto bounce=sp::ball(c,t+sp::bounce_time(c,i));
            REQUIRE(std::abs(bounce.y-sp::radius)<.00001f);
            REQUIRE(std::abs(bounce.x)<4.115f);
            REQUIRE(std::abs(bounce.z)<11.88f);
            REQUIRE(bounce.z*first.z<0.f);
            if (s.kind==sp::Shot::Serve) {
                CHECK(bounce.x*first.x<0.f);
                CHECK(std::abs(bounce.z)<6.4f);
            }
        } else {
            auto next=sp::strike(c,i+1);
            CHECK((next.kind==sp::Shot::Volley || next.kind==sp::Shot::Smash));
        }
        for (int j=0;j<=180;++j) {
            const auto ball=sp::ball(c,t+sp::interval(c)*j/180.f);
            REQUIRE(ball.y>=sp::radius-.00001f);
            if (std::abs(ball.z)<.15f) REQUIRE(ball.y>1.12f);
            if (!sp::bounced(c,i)) REQUIRE(ball.y>.65f);
        }
    }
    REQUIRE(std::abs(sp::blend(11.9f,.1f,.5f))<.001f);
}

TEST_CASE("Tennis drills keep a continuous ball through the catch, toss and loop", "[sports]") {
    for (int c=sp::court;c<=sp::net_court;++c) {
        float speed=0;
        auto prev=sp::ball(c,0);
        for (int i=1;i<=1440;++i) {
            const float t=i/120.f;
            auto p=sp::ball(c,t);
            speed=std::max(speed,glm::distance(p,prev)*120.f);
            prev=p;
        }
        CAPTURE(c);
        CHECK(speed<23.f);
    }
    constexpr int c=sp::serve_court;
    CHECK(glm::distance(sp::ball(c,9.f),sp::hit(c,6))<.0001f);
    CHECK(sp::ball(c,sp::release+.45f).y>sp::hit(c,0).y+.13f);
    CHECK(sp::ball(c,sp::loop-.04f).y>sp::hit(c,0).y);
}

TEST_CASE("West Court streams real gym members and three synchronized pairs", "[sports][npc]") {
    const glm::vec3 origin(1606,66.2f,4096);
    npc::World w;
    REQUIRE(w.load_site_text("node a 0 0 0\nnode b 10 0 0\nlink a b\n",glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/assets/places/sports/sports.nav",origin));
    w.set_ground([](float,float){return 66.2f;},[](float,float){return true;});
    w.set_time_of_day(14.f);
    w.populate(10,0);
    w.set_eyes({origin+glm::vec3(40,1,1)});
    std::vector<npc::View> views;
    for (int step=0;step<320;++step) {
        w.update(.05f);
        if (step<20) continue;
        w.views(views);
        int counts[6]{};
        float phase=-1;
        for (const auto& v:views) {
            if (v.hidden || v.kind!=npc::Kind::Person || !sp::active(v.style)) continue;
            CAPTURE(step,v.id,int(v.style),v.pos.x,v.pos.y,v.pos.z);
            ++counts[v.style-sp::treadmill];
            if (phase<0) phase=v.act_t;
            REQUIRE(std::abs(v.act_t-phase)<.001f);
            REQUIRE(glm::distance(sp::position(v.aim,v.yaw,v.style,v.act_t),v.pos)<.02f);
            if (v.style==sp::treadmill) REQUIRE(std::abs(v.pos.y-origin.y-.285f)<.005f);
        }
        CAPTURE(step,counts[0],counts[1],counts[2],counts[3],counts[4],counts[5]);
        REQUIRE(counts[0]==3);
        for (int i=1;i<6;++i) REQUIRE(counts[i]==2);
    }
    int player=-1;
    for (const auto& v:views) if (v.style==sp::court && !v.hidden) player=v.id;
    REQUIRE(w.hold(player,true,origin));
    auto players=[&](int court) {
        int n=0;
        w.views(views);
        for (const auto& v:views) if (!v.hidden && v.kind==npc::Kind::Person && v.style==court) ++n;
        return n;
    };
    for (int i=0;i<20;++i) w.update(.1f);
    CHECK(players(sp::court)==0);
    CHECK(players(sp::court_rest)==2);
    CHECK(players(sp::court+1)==2);
    REQUIRE(w.hold(player,false));
    for (int i=0;i<120;++i) w.update(.1f);
    CHECK(players(sp::court)==2);
}
TEST_CASE("West Court and roadside dining rooms still fill with island traffic and every site loaded", "[sports][npc][cafes]") {
    npc::World w;
    w.configure_town("",{},0);
    const std::string root=VIBE_SOURCE_DIR "/assets/";
    REQUIRE(w.load_site(root+"places/service_station/gasstation.nav",glm::vec3(0)));
    int index=0;
    for (auto file:{"office/office.nav","launch_site/site.nav","launch_gate/gate.nav","airfield/airfield.nav",
                   "quarry/quarry.nav","works_depot/depot.nav","shoreside/shoreside.nav","beach/beach.nav",
                   "power_station/station.nav","spotting/spotting.nav","mall/mall.nav","harbor/harbor.nav",
                   "quayside/quayside.nav","hospital/people.nav"}) {
        INFO(file);
        REQUIRE(w.add_site(root+"places/"+file,glm::vec3(1000.f*++index,0,0)));
    }
    REQUIRE(w.add_site(root+"police/station_people.nav",{15000,0,0}));
    REQUIRE(w.add_site(root+"places/gallery/gallery.nav",{16000,0,0}));
    REQUIRE(w.add_site(root+"places/recycling/recycling.nav",{17000,0,0}));
    REQUIRE(w.add_site(root+"places/gannet/gannet.nav",{18000,0,0}));
    const glm::vec3 club(1606,66.2f,4096);
    REQUIRE(w.add_site(root+"places/sports/sports.nav",club));
    const std::vector<glm::vec3> cafes{{-1827,56,175},{1188,61.07f,-2222},{2029,33.92f,4810}};
    size_t site=0;
    for (std::string id:{"poppy_cafe","pine_ember","tide_club"})
        REQUIRE(w.add_site(root+"places/"+id+"/"+id+".nav",cafes[site++]));
    npc::Road road;
    road.length=12000.f;
    road.at=[](float s,glm::vec3& p,glm::vec2& d) {
        p={s,0,0}; d={1,0}; return true;
    };
    w.set_road(road);
    npc::station::Setup station;
    station.plan.ok=true;
    station.cars=10;
    station.plan.bays.resize(station.cars);
    w.set_police_station(station);
    w.set_run_path({{0,0,5},{1200,0,5}});
    w.set_ground([](float,float){return 66.2f;},[](float,float){return true;});
    std::vector<glm::vec3> stops{{100,0,0},{500,0,0},{900,0,0},{2000,0,0}};
    w.set_bus(stops,stops,3);
    npc::BeachCarSetup beach;
    beach.length=70;
    beach.way_in={{-30,0,0},{0,0,0}};
    beach.way_out={{0,0,0},{30,0,0}};
    for (int i=0;i<12;++i) beach.bays.emplace_back(5,0,-12-4*i,0);
    w.set_beach_cars(beach);
    w.populate(20261124u);
    w.set_eyes({club});
    for (int i=0;i<20;++i) w.update(.1f);
    int active=0;
    for (const auto& v:w.state())
        if (!v.hidden && v.kind==npc::Kind::Person && sp::active(v.style)) ++active;
    CAPTURE(w.agent_count());
    CHECK(active==13);
    CHECK(w.agent_count()<npc::kMaxAgents);
    for (auto cafe:cafes) {
        CAPTURE(cafe.x);
        w.set_eyes({cafe});
        for (int i=0;i<20;++i) w.update(.1f);
        int people=0, seated=0;
        for (const auto& v:w.state()) {
            if (v.hidden || v.kind!=npc::Kind::Person || glm::distance(v.pos,cafe)>10.f) continue;
            ++people;
            if (v.pose==npc::Pose::Sit) ++seated;
        }
        CHECK(people==4); // A pair of diners, one clerk and one waiter.
        CHECK(seated==2);
    }
}
} // namespace
