#include <catch2/catch_test_macros.hpp>
#include "engine/car_damage.h"
#include "engine/net/net.h"
#include <thread>

using namespace vibe::net;

namespace {
bool visible(const Session& session,uint32_t id) {
    for (const auto& p:session.players()) if (p.id==id && p.fresh) return true;
    return false;
}
}

TEST_CASE("ENet keeps an observer in sync through driver replacement, departure and host loss", "[netint][transport]") {
    Session host,observer,driver,replacement;
    const Session::Loopback h{1,nullptr,60,8}, o{3,&host,60,8}, d{2,&host,60,8};
    REQUIRE(host.start("host",&h));
    REQUIRE(observer.start("observer",&o));
    REQUIRE(driver.start("driver",&d));
    PlayerState still;
    still.flags=kFlagGround;
    still.px=15; still.py=3;
    double now=0;
    auto pump=[&](int frames,Session* at_wheel=nullptr) {
        for (int i=0;i<frames;++i) {
            now+=.01;
            if (at_wheel) {
                CarState car;
                car.key=142; car.car=1; car.flags=kCarDriven;
                car.p[0]=at_wheel==&driver ? 18.f:24.f;
                at_wheel->queue_car(car,now);
            }
            for (auto* session:{&host,&observer,&driver,&replacement}) session->update(now,still);
            std::this_thread::yield();
        }
    };
    pump(300,&driver);
    REQUIRE(host.role()==Role::Host);
    REQUIRE(host.players().size()==2);
    REQUIRE(visible(observer,driver.id()));
    REQUIRE(visible(driver,host.id()));
    REQUIRE(observer.cars().size()==1);
    CHECK(observer.cars().front().state.p[0]==18.f);
    const auto epoch=host.player_epoch(driver.id()), seen=observer.player_epoch(driver.id());
    const auto observer_epoch=host.player_epoch(observer.id());
    const std::vector<uint8_t> fleet(640,57), join(2900,31);
    std::vector<uint8_t> bytes;
    host.send_medic(fleet.data(),fleet.size(),driver.id());
    host.send_join_state(driver.id(),join.data(),join.size());
    WorldState weather{};
    weather.weather_on=1; weather.preset=3; weather.time_of_day=17.5f; weather.day_len_min=20;
    host.send_world(weather);

    // Exercise the real format with all mark slots, hub bends, wheel
    // strength and suspension history in the same reliable message.
    namespace damage = vibe::car_damage;
    const auto cage=damage::build_cage(nullptr,0,{-1,0,-2},{1,1.5f,2});
    damage::State wreck;
    wreck.reset(cage);
    wreck.marks.resize(damage::kMaxMarks);
    wreck.marks.back().shortening=.12f;
    wreck.lost=1u<<damage::kGrille;
    for (int w=0;w<4;++w) {
        wreck.hub_bend[w]={.25f,0,.5f};
        wreck.history[w].lower=1;
        wreck.wheel_hp[w]=20;
    }
    const auto encoded=damage::encode(wreck,1);
    REQUIRE(encoded.front()==8);
    REQUIRE(encoded.size()<=Session::kMaxCarDamageBytes);
    driver.send_car_damage(142,encoded.data(),encoded.size());
    pump(50);
    WorldState received{};
    REQUIRE(observer.take_world(received));
    CHECK(received.time_of_day==17.5f);
    CHECK(received.preset==3);
    for (auto* receiver:{&host,&observer}) {
        uint16_t key=0;
        REQUIRE(receiver->take_car_damage(bytes,key));
        CHECK(key==142);
        CHECK(bytes==encoded);
        damage::State copy;
        copy.reset(cage);
        uint8_t hint=0;
        REQUIRE(damage::decode(bytes.data(),bytes.size(),hint,copy));
        CHECK(hint==1);
        CHECK(copy.lost==wreck.lost);
        CHECK(copy.history[0].fold_angle(-1.f)>.97f);
        REQUIRE(copy.marks.size()==damage::kMaxMarks);
        CHECK(copy.marks.back().shortening>.119f);
    }
    REQUIRE(driver.take_medic(bytes));
    CHECK(bytes==fleet);
    REQUIRE(driver.take_join_state(bytes));
    CHECK(bytes==join);

    // Reconnect while the previous socket still exists. Keep both the
    // observer and the stationary avatar's position unchanged.
    REQUIRE(replacement.start("returned",&d));
    pump(300,&replacement);
    REQUIRE(host.players().size()==2);
    CHECK(host.player_epoch(2)!=epoch);
    CHECK(host.player_epoch(3)==observer_epoch);
    CHECK(observer.player_epoch(2)!=seen);
    CHECK(observer.name_of(2)=="returned");
    CHECK(visible(observer,2));
    REQUIRE(observer.cars().size()==1);
    CHECK(observer.cars().front().state.p[0]==24.f);
    driver.stop();
    host.send_medic(fleet.data(),fleet.size(),2);
    pump(50,&replacement);
    REQUIRE(replacement.take_medic(bytes));
    CHECK(bytes==fleet);

    replacement.stop();
    pump(45);
    CHECK(host.player_epoch(2)==0);
    CHECK(observer.player_epoch(2)==0);
    CHECK(host.cars().empty());
    CHECK(observer.cars().empty());
    CHECK(visible(observer,1));
    host.send_world(weather);
    host.send_join_state(3,join.data(),join.size());
    pump(25);
    host.stop();
    pump(60);
    CHECK(observer.role()==Role::Solo);
    CHECK(observer.players().empty());
    CHECK(observer.cars().empty());
    CHECK_FALSE(observer.take_world(received));
    CHECK_FALSE(observer.take_join_state(bytes));
    const auto server=observer.server_epoch();
    REQUIRE(host.start("again",&h));
    REQUIRE(observer.start("observer",&o));
    pump(200);
    CHECK(observer.server_epoch()!=server);
    CHECK(visible(observer,1));
    CHECK(visible(host,3));
}

TEST_CASE("A solo event can defer joining and simultaneous drivers agree on one car", "[netint][transport]") {
    Session host,first,second;
    const Session::Loopback h{9,nullptr}, a{3,&host}, b{2,&host};
    REQUIRE(host.start("host",&h));
    REQUIRE(first.start("first",&a));
    PlayerState still;
    double now=0;
    for (int i=0;i<60;++i) {
        now+=.01;
        first.update(now,still,false);
        host.update(now,still);
    }
    REQUIRE(first.role()==Role::Solo);
    REQUIRE(host.role()==Role::Solo);
    auto tick=[&](int count, bool competing) {
        for (int i=0;i<count;++i) {
            now+=.01;
            CarState c;
            c.key=17; c.car=2; c.flags=kCarDriven;
            first.queue_car(c,now);
            if (competing) {
                second.queue_car(c,now);
                host.queue_car(c,now);
            }
            host.update(now,still); first.update(now,still); second.update(now,still);
            std::this_thread::yield();
        }
    };
    tick(200,false);
    REQUIRE(host.cars().size()==1);
    CHECK(host.cars().front().sender==3);
    REQUIRE(second.start("second",&b));
    tick(200,true);
    REQUIRE(host.cars().size()==1);
    REQUIRE(first.cars().size()==1);
    CHECK(host.cars().front().sender==2);
    CHECK(first.cars().front().sender==2);
    CHECK(second.cars().empty());
    CHECK(host.stats().tx_kind[17]>0);
    CHECK(host.stats().tx_kind[1]==0);
    CHECK(host.stats().tx_kind[6]>0);
    uint64_t total=0;
    for (auto bytes:host.stats().tx_kind) total+=bytes;
    CHECK(total==host.stats().tx_bytes);
    second.stop();
    tick(40,false);
    REQUIRE(host.cars().size()==1);
    CHECK(host.cars().front().sender==3);
}
