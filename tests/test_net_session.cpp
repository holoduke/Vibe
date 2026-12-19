#include <catch2/catch_test_macros.hpp>
#include "engine/car_damage.h"
#include "engine/net/net.h"
#include "engine/net/crowd_lod.h"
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

TEST_CASE("Direct sessions join only the configured host and keep an intact roster after a middle slot leaves", "[transport]") {
    Session host, a, b, c;
    for (const char* invalid : {"127.0.0.1", "127.0.0.1:0", "127.0.0.1:65536", "127.0.0.1:35x", "0.0.0.0:1234"}) {
        const Session::Direct dest{false, invalid};
        REQUIRE_FALSE(a.start("invalid", nullptr, &dest));
    }
    const Session::Direct bind{true, "127.0.0.1:0"};
    REQUIRE(host.start("host", nullptr, &bind));
    REQUIRE(host.port() != 0);
    const Session::Direct join{false, "127.0.0.1:" + std::to_string(host.port())};
    REQUIRE(a.start("a", nullptr, &join));
    REQUIRE(b.start("b", nullptr, &join));
    REQUIRE(c.start("c", nullptr, &join));
    double now = 0;
    auto run = [&] {
        for (int i = 0; i < 160; ++i) {
            now += .01;
            host.update(now, {});
            a.update(now, {});
            b.update(now, {});
            c.update(now, {});
        }
    };
    run();
    REQUIRE(host.players().size() == 3);
    REQUIRE(a.players().size() == 3);
    REQUIRE(visible(c, b.id()));
    b.stop();
    run();
    REQUIRE(host.players().size() == 2);
    REQUIRE(visible(a, c.id()));
    const uint8_t bytes[] = {7, 8, 9};
    host.send_snapshot(c.id(), bytes, sizeof(bytes));
    run();
    std::vector<uint8_t> payload;
    REQUIRE(c.take_snapshot(payload));
    CHECK(payload == std::vector<uint8_t>{7, 8, 9});
    CHECK_FALSE(a.take_snapshot(payload));
    host.stop();
    run();
    CHECK(a.role() != Role::Host);
    CHECK(c.role() != Role::Host);
    CHECK(a.players().empty());
    CHECK(c.players().empty());
}

TEST_CASE("Crowd detail limits full cost without removing any of 200 visible players", "[transport][interest]") {
    int counts[4]{}, updates[3]{};
    for (int i = 0; i < 200; ++i) {
        auto d = crowd_detail(0, i, 30.f, false);
        ++counts[d.lod];
        int skips = 0, refreshed = 0;
        for (int frame = 0; frame < 3; ++frame) {
            if (reuse_pose(d.period, i + 1, frame, skips, .016f * (skips + 1))) ++skips;
            else { skips = 0; ++refreshed; ++updates[frame]; }
        }
        CHECK(refreshed >= 1);
    }
    CHECK(counts[0] == 12);
    CHECK(counts[1] == 24);
    CHECK(counts[2] == 164);
    CHECK(counts[3] == 0);
    for (int u : updates) CHECK(u < 110);
    CHECK(crowd_detail(3, 0, 3.f, false).lod == 3);
    CHECK(crowd_detail(0, 199, 6.f, true).lod == 0);
    CHECK_FALSE(reuse_pose(3, 2, 0, 0, .08f));
}

TEST_CASE("Direct rotating names decode without a previous occupant after loss and sequence wrap", "[transport][interest]") {
    PlayerFeed feed, ordinary;
    PlayerRx rx;
    std::vector<uint8_t> bytes, full;
    std::vector<PlayerRx::Got> got;
    std::vector<uint32_t> alive;
    size_t wire = 0, legacy = 0;
    for (uint32_t t = 0; t < 540; ++t) {
        PlayerFeed::Subject subjects[kPsSlots]{};
        for (int j = 0; j < kPsSlots; ++j) {
            PlayerState p;
            p.px = 1600.f + j * 2.f;
            p.py = 42.925f;
            p.pz = 520.f + .01f * float(t);
            p.vx = j == 3 ? 250.f : .154f;
            p.vz = .30f;
            p.weapon = uint8_t(j % 4);
            p.body = uint8_t(j % 5);
            p.shot_seq = uint16_t(t);
            p.flags = kFlagGround;
            subjects[j] = {1 + (t * kPsSlots + j) % 200, t * 33, pack_state(p), true, true};
        }
        REQUIRE(feed.build(t * 33., t * 33, {}, subjects, kPsSlots, false, 0, bytes, true));
        REQUIRE(ordinary.build(t * 33., t * 33, {}, subjects, kPsSlots, false, 0, full));
        wire += bytes.size(); legacy += full.size();
        if (t % 9 == 0) continue;
        REQUIRE(rx.read(bytes.data(), bytes.size(), t * 33, got, alive, true));
        REQUIRE(got.size() == kPsSlots);
        for (int j = 0; j < kPsSlots; ++j) {
            const auto& s = subjects[j];
            CHECK(got[j].id == s.id);
            CHECK(got[j].s.shot_seq == t);
            CHECK(got[j].s.body == s.s.body);
            CHECK(std::abs(got[j].s.p[2] - s.s.p[2]) < .001f);
            CHECK(std::abs(got[j].s.v[0] - s.s.v[0]) < .002f);
        }
        feed.acked(rx.ack());
        ordinary.acked(rx.ack());
    }
    CHECK(wire < legacy * .8);
}

TEST_CASE("A lost rotation is refreshed once without mistaking missing ACKs for lost states", "[transport][interest]") {
    PlayerFeed feed;
    PlayerRx rx;
    PlayerInterest interest;
    PlayerRoster roster;
    for (uint32_t i = 1; i <= 201; ++i) {
        PlayerState p;
        p.px = float(i);
        roster.add({i, 1, pack_state(p)});
    }
    roster.finish();
    std::vector<uint8_t> bytes;
    std::vector<PlayerRx::Got> got;
    std::vector<uint32_t> alive, lost, requested;
    auto repair = [&](uint32_t id) { requested.push_back(id); interest.missed(id); };
    for (int tick = 0; tick < 264; ++tick) {
        PlayerInterest::Selection selection;
        interest.select(roster, 1, selection);
        REQUIRE(selection.count == kPsSlots);
        for (int j = 0; j < selection.count; ++j) {
            const auto& s = selection.subjects[j];
            if (tick == 255 && s.rotating) lost.push_back(s.id);
            if (tick > 257) std::erase(lost, s.id);
        }
        REQUIRE(feed.build(33. * tick, 33 * tick, selection.eye, selection.subjects,
                           selection.count, false, 0, bytes, true));
        if (tick == 255) continue;  // packet 0 after sequence wrap
        REQUIRE(rx.read(bytes.data(), bytes.size(), 33 * tick, got, alive, true));
        if (tick == 254 || tick == 256) continue;  // only the ACK was lost
        feed.acked(rx.ack(), rx.arrivals(), repair);
        feed.acked(rx.ack(), rx.arrivals(), repair);
        if (tick == 257) {
            REQUIRE_FALSE(lost.empty());
            std::sort(lost.begin(), lost.end());
            std::sort(requested.begin(), requested.end());
            CHECK(requested == lost);
        }
    }
    CHECK(lost.empty());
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
