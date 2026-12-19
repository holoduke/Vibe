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

TEST_CASE("A rapid arrival receives an unseen crash after the striker has left", "[netint][transport]") {
    namespace damage = vibe::car_damage;
    Session host,driver,observer,late;
    const Session::Loopback h{1,nullptr,40,5}, d{2,&host,40,5}, o{3,&host,40,5}, l{4,&host,40,5};
    REQUIRE(host.start("host",&h));
    REQUIRE(driver.start("driver",&d));
    REQUIRE(observer.start("observer",&o));
    PlayerState farAway,atSite,watch;
    atSite.px=4270.f;
    watch=farAway;
    bool present=true;
    int rolled=0;
    double now=0;
    auto pump=[&](int steps) {
        for (int i=0;i<steps;++i) {
            now+=.01;
            host.update(now,farAway);
            driver.update(now,atSite);
            observer.update(now,watch);
            late.update(now,atSite);
            if (i%10==0) {
                host.traffic().follow([&](uint16_t id,uint8_t look,glm::vec3& at){
                    at={4270,0,0};
                    return present && id==17 && look==28;
                },[&](int id){ CHECK(id==17); ++rolled; });
                for (const auto& p:host.players()) if (p.fresh)
                    host.send_traffic(p.id,{p.state.px,p.state.py,p.state.pz});
            }
            std::this_thread::yield();
        }
    };
    pump(200);
    REQUIRE(visible(host,driver.id()));
    const auto cage=damage::build_cage(nullptr,0,{-1,0,-2},{1,1.5f,2});
    damage::State wreck;
    wreck.reset(cage);
    wreck.cage.pos[0].z+=.36f;
    wreck.lost=1u<<damage::kGrille;
    wreck.windows=3;
    TrafficDamage::Shape s;
    s.at={4270,0,0}; s.id=17; s.look=28;
    s.lying=true; s.roll=1.56f; s.bytes=damage::encode(wreck,0);
    Event impact{};
    impact.kind=Event::CarImpact; impact.to=17; impact.b[0]=1; impact.v=24;
    driver.send_event(impact);
    driver.report_traffic(s);
    pump(50);
    REQUIRE(host.traffic().find(17,28));
    CHECK_FALSE(observer.traffic().find(17,28));
    const auto host_events=host.take_events();
    CHECK(std::any_of(host_events.begin(),host_events.end(),[](auto& e){ return e.kind==Event::CarImpact; }));
    driver.stop();
    pump(50);
    REQUIRE(host.players().size()==1);
    watch=atSite;
    pump(45);
    auto* entry=observer.traffic().find(17,28);
    REQUIRE(entry);
    CHECK(entry->shape.lying);
    CHECK(entry->shape.elapsed(uint32_t(observer.session_ms())) > 1.f);
    CHECK(entry->shape.roll==s.roll);
    damage::State copy;
    copy.reset(cage);
    uint8_t ignored=0;
    REQUIRE(damage::decode(entry->shape.bytes.data(),entry->shape.bytes.size(),ignored,copy));
    CHECK(copy.windows==3);
    CHECK(copy.lost==wreck.lost);
    CHECK(std::abs(copy.cage.pos[0].z-wreck.cage.pos[0].z)<.011f);
    for (const auto& event:observer.take_events()) CHECK(event.kind!=Event::CarImpact);
    REQUIRE(late.start("late",&l));
    pump(100);
    REQUIRE(late.traffic().find(17,28));
    CHECK(rolled==1);
    // A new impact at the site is still delivered to the witnesses.
    late.send_event(impact);
    pump(50);
    const auto live=observer.take_events();
    CHECK(std::count_if(live.begin(),live.end(),[](auto& e){return e.kind==Event::CarImpact;})==1);
    watch=farAway;
    pump(50);
    present=false;
    pump(50);
    CHECK(host.traffic().empty());
    CHECK(late.traffic().empty());
    CHECK(observer.traffic().empty());
    present=true;
    watch=atSite;
    pump(50);
    CHECK(observer.traffic().empty());
}

TEST_CASE("A pooled crash survives re-entry, follows a slide and retires on reuse", "[netint][transport]") {
    TrafficDamage cache;
    TrafficDamage::Shape s;
    s.id=vibe::npc::kMaxAgents+4;
    s.stamp=0xfffffff0u;
    CHECK(s.elapsed(84u)>.099f);
    CHECK(s.elapsed(s.stamp-10)==0.f);
    s.at={2000,0,0};
    s.look=4;
    s.bytes.resize(32,1);
    auto position=s.at;
    auto lookup=[&](uint16_t id,uint8_t look,glm::vec3& at){
        at=position;
        return id==s.id && look==s.look;
    };
    auto follow=[&]{cache.follow(lookup,[](int){});};
    TrafficDamage::Viewer nearViewer,farViewer;
    int restores=0,clears=0;
    auto sent=[&](const auto& shape){ if(shape.bytes.empty()) ++clears; else ++restores; };
    auto bad=s;
    bad.at.x+=500;
    cache.submit(bad);
    follow();
    CHECK(cache.empty());
    cache.submit(s);
    follow();
    auto* entry=cache.find(s.id,s.look);
    REQUIRE(entry);
    entry->applied=&entry;
    cache.release(s.id);
    CHECK_FALSE(entry->applied);
    cache.deliver(nearViewer,position,sent);
    cache.deliver(farViewer,{},sent);
    CHECK(restores==1);
    position.x+=15;
    cache.submit(s);
    follow();
    cache.deliver(nearViewer,position,sent);
    CHECK(restores==1);
    CHECK(cache.find(s.id,s.look)->shape.at.x==position.x);
    s.bytes[5]++;
    cache.submit(s);
    follow();
    cache.deliver(nearViewer,position,sent);
    cache.deliver(farViewer,position,sent);
    CHECK(restores==3);
    position.x+=2000;
    follow();
    cache.deliver(nearViewer,position,sent);
    cache.deliver(farViewer,{},sent);
    CHECK(clears==2);
    CHECK(cache.empty());
    CHECK(nearViewer.sent.empty());
}

TEST_CASE("Arriving by a stopped player's wreck does not wait for a parked heartbeat", "[netint][transport]") {
    Session host,observer;
    const Session::Loopback h{1,nullptr},o{2,&host};
    REQUIRE(host.start("host",&h));
    REQUIRE(observer.start("observer",&o));
    double now=0;
    PlayerState farAway,watch;
    auto pump=[&](int frames) {
        for (int i=0;i<frames;++i) {
            now+=.01;
            host.update(now,farAway);
            observer.update(now,watch);
            std::this_thread::yield();
        }
    };
    pump(120);
    CarState car;
    car.car=1; car.key=142; car.p[0]=4200.f;
    host.queue_car(car,now);
    pump(20);
    REQUIRE(observer.cars().size()==1);
    // Both positions are inside a single far-view send interval.
    car.p[0]=4230.f;
    host.queue_car(car,now);
    const uint8_t shell[]={6,1,7,0,8,0,3};
    host.send_car_damage(142,shell,sizeof(shell));
    pump(18);
    CHECK(observer.cars().front().state.p[0]==4200.f);
    std::vector<uint8_t> data;
    uint16_t key=0;
    REQUIRE(observer.take_car_damage(data,key));
    watch.px=4220.f;
    pump(30);
    REQUIRE(observer.cars().size()==1);
    CHECK(observer.cars().front().state.p[0]==4230.f);
    REQUIRE(observer.take_car_damage(data,key));
    CHECK(key==142);
    CHECK(data==std::vector<uint8_t>(shell,shell+sizeof(shell)));
    pump(30);
    CHECK_FALSE(observer.take_car_damage(data,key));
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
