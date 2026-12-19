// Uses the same road, 120 Hz clock and asset loaders as test_car_hits.cpp.
#include "engine/live_damage.h"
#include "engine/net/debris_rest.h"
#include "engine/car_steering.h"
#include "game/pad_map.h"
#include <array>

namespace {
car_response::SteeringInput controller_input(float x,float dead=.16f,float keys=0) {
    game::PadState pad{};
    pad.lx=x;
    int bindings[game::kCarActCount];
    for (int i=0;i<game::kCarActCount;++i) bindings[i]=game::kCarPad[i].pad;
    const auto mapped=game::car_pad(pad,bindings,dead);
    return car_response::driver_axis(keys,mapped.steer,mapped.steer);
}
}

TEST_CASE("Driver steering applies the chosen dead zone once and holds the requested angle", "[steering][pad]") {
    using namespace car_response;
    for (float dead:{0.f,.08f,.16f,.32f}) {
        CAPTURE(dead);
        CHECK(controller_input(dead,dead).value==0);
        CHECK(controller_input(-dead,dead).value==0);
        CHECK(controller_input(dead+.001f,dead).value>0);
        float last=0;
        for (int i=1;i<=100;++i) {
            const float x=dead+(1-dead)*i/100.f;
            const auto mapped=controller_input(x,dead);
            REQUIRE(mapped.analog);
            REQUIRE(mapped.value>last);
            CHECK(mapped.value==Catch::Approx(game::axis_shape(x,dead,game::kSteerCurve)));
            CHECK(controller_input(-x,dead).value==-mapped.value);
            last=mapped.value;
        }
        CHECK(last==Catch::Approx(1));
    }
    CHECK(controller_input(.20f).value>0);
    CHECK(controller_input(.20f,.16f,-1).value==-1);
    CHECK(driver_axis(0,0,.8f).value==0);
    const auto model=build("saloon",1);
    const auto& d=model.p.d;
    const float peak=cage_car::brush_peak_angle(d);
    for (float v:{0.f,12.f,28.f,42.f}) {
        float duration=1.2f;
        auto angle=[&](SteeringInput s,float across=0.f){
            const auto lock=steering_lock(d,s,duration,kDt,v,across,peak);
            return s.value*cage_car::key_lock(lock);
        };
        const auto stick=controller_input(.82f);
        const float initial=angle(stick);
        for (int i=0;i<240;++i) REQUIRE(angle(stick)==initial);
        CHECK(duration==0);
        CHECK(angle(controller_input(-.82f))==-initial);
        const auto key=controller_input(0,.16f,1);
        const float tap=angle(key);
        for (int i=0;i<240;++i) angle(key);
        const float held=angle(key);
        CHECK(held==Catch::Approx(angle(controller_input(1))));
        if (v>10) {
            CHECK(angle(controller_input(1))>tap);
            CHECK(angle(stick,5)>angle(stick,-5));
        }
    }
}

TEST_CASE("Steering integrates centre crossings and time at the target", "[steering][response]") {
    using namespace car_response;
    for (float speed:{0.f,12.f,34.f}) for (float target:{-.02f,-.5f,0.f,.06f,.8f}) {
        CAPTURE(speed,target);
        float current=.045f;
        const auto still=rack_motion(current,target,speed,-.22f,0);
        CHECK(still.end==current);
        CHECK(still.mean==current);
        const auto whole=rack_motion(current,target,speed,-.22f,1.f/30);
        float mean=0;
        for (int i=0;i<4;++i) {
            const auto part=rack_motion(current,target,speed,-.22f,1.f/120);
            current=part.end;
            mean+=part.mean*.25f;
        }
        CHECK(current==Catch::Approx(whole.end).margin(1.e-6f));
        CHECK(mean==Catch::Approx(whole.mean).margin(1.e-6f));
    }
}

TEST_CASE("A controller lane change and slalom settle on all three input clocks", "[steering]") {
    const auto model=build("saloon",1);
    struct Result {
        float shift=0,yaw=0,slip=0;
        std::array<float,360> angles{};
    };
    auto drive=[&](int hz,float sign,bool slalom) {
        Scene road;
        cage_car::Car car;
        car.init(model.p,glm::mat4(1));
        for (int i=0;i<120;++i) car.step(kDt,road);
        car.start_motion({0,0,-100/3.6f},0);
        const float x0=car.pose()[3].x;
        Result run;
        for (int i=0;i<360;++i) {
            if (i%(120/hz)==0) {
                const int change=slalom ? 48:60;
                const int release=slalom ? 96:100;
                const auto pad=controller_input(sign*(i<change ? .48f:i<release ? -.48f:0));
                car.input(.15f,0,0,0,.15f,&pad);
            }
            car.step(kDt,road);
            run.angles[i]=car.steer();
            if (i==47) CHECK(sign*car.velocity().x>.5f);
            if (i==95) CHECK(sign*car.angular_velocity().y>.05f);
            run.yaw=std::max(run.yaw,std::abs(car.angular_velocity().y));
            run.slip=std::max(run.slip,std::abs(glm::dot(car.velocity(),car.rotation()[0])));
        }
        run.shift=car.pose()[3].x-x0;
        std::printf("[steering] %s %d Hz sign %.0f shift %.3f m yaw %.3f rad/s slip %.3f m/s settled %.4f rad/s\n",
            slalom ? "slalom":"lane",hz,sign,run.shift,run.yaw,run.slip,car.angular_velocity().y);
        REQUIRE(car.finite());
        CHECK(car.resets()==0);
        if (slalom) CHECK(sign*run.shift<-.3f);
        else CHECK(sign*run.shift>.3f);
        CHECK(run.yaw>.05f);
        CHECK(run.slip<4.f);
        CHECK(std::abs(car.angular_velocity().y)<.05f);
        CHECK(car.steer()==0);
        return run;
    };
    for (bool slalom:{false,true}) {
        const auto ref=drive(120,1,slalom);
        const auto mirrored=drive(120,-1,slalom);
        CHECK(ref.shift==Catch::Approx(-mirrored.shift).margin(.05));
        for (int hz:{30,60}) {
            CAPTURE(hz,slalom);
            for (float sign:{1.f,-1.f}) {
                CAPTURE(sign);
                const auto& expected=sign>0 ? ref:mirrored;
                const auto run=drive(hz,sign,slalom);
                CHECK(run.shift==Catch::Approx(expected.shift).margin(.0001));
                CHECK(run.yaw==Catch::Approx(expected.yaw).margin(.0001));
                CHECK(run.angles==expected.angles);
            }
        }
    }
}

TEST_CASE("Keyboard steering advances on physics ticks and direct control takes over immediately", "[steering]") {
    const auto model=build("saloon",1);
    Scene road;
    cage_car::Car held,repeated;
    for (auto* car:{&held,&repeated}) {
        car->init(model.p,glm::mat4(1));
        for (int i=0;i<120;++i) car->step(kDt,road);
        car->start_motion({0,0,-18.f},0);
    }
    for (int i=0;i<240;++i) {
        const auto key=controller_input(0,.16f,i<180 ? 1.f:i<204 ? -1.f:0.f);
        if (i==0 || i==180 || i==204) held.input(.1f,0,0,0,.1f,&key);
        for (int sample=0;sample<2;++sample) repeated.input(.1f,0,0,0,.1f,&key);
        held.step(kDt,road);
        repeated.step(kDt,road);
        REQUIRE(held.steer()==repeated.steer());
        if (i==100) CHECK(held.steer()<-.1f);
        if (i==203) CHECK(held.steer()>0.f);
    }
    CHECK(held.steer()==0);
    CHECK(glm::distance(held.pose()[3],repeated.pose()[3])<.0001f);
    const float lock=model.p.d.max_steer;
    const auto centre=controller_input(0);
    held.input(0,.08f,0,0,0,&centre);
    held.step(kDt,road);
    CHECK(held.steer()==Catch::Approx(-.08f*lock));
    const auto left=controller_input(-1);
    held.input(0,0,0,0,0,&left);
    held.input(0,.45f,0,0,0);
    for (int i=0;i<8;++i) {
        held.step(kDt,road);
        CHECK(held.steer()==Catch::Approx(-.45f*lock));
    }
    held.input(0,0,0,0,0,&left);
    held.step(kDt,road);
    held.init(model.p,glm::mat4(1));
    held.step(kDt,road);
    CHECK(held.steer()==0);
}

TEST_CASE("A sleeping pair wakes and follows the driver's rack when another car is simulated", "[steering]") {
    const auto model=build("saloon",1);
    Scene road;
    cage_car::Car local,other;
    local.init(model.p,glm::mat4(1));
    other.init(model.p,glm::translate(glm::mat4(1),glm::vec3(6,0,0)));
    const auto centre=controller_input(0);
    local.input(0,0,0,0,0,&centre);
    for (int i=0;i<480 && !(local.asleep() && other.asleep());++i) {
        local.step(kDt,road);
        other.step(kDt,road);
    }
    REQUIRE(local.asleep());
    REQUIRE(other.asleep());
    const auto small=controller_input(.20f);
    local.input(0,0,0,0,0,&small);
    REQUIRE_FALSE(local.asleep());
    local.step_pair(kDt,road,other,road);
    CHECK(local.steer()==Catch::Approx(-small.value*model.p.d.max_steer));
    CHECK(other.steer()==0);
    local.input(0,0,0,0,0,&centre);
    local.step_pair(kDt,road,other,road);
    CHECK(local.steer()==0);
}

TEST_CASE("Wheel history and crushed panels survive ownership changes and old save files", "[drivex][authority]") {
    struct Saved {
        car_damage::State st;
        car_engine::RunningGear running_gear;
        float engine=1,exhaust_leak=0,fire_check_t=0,since_blast=0;
        bool fire_decided=false;
    } original,copy;
    std::vector<glm::vec3> body;
    const auto model=build("jeep",0,nullptr,&body);
    auto shell=car_damage::build_cage(body.data(),body.size(),model.lo,model.hi);
    auto& s=original.st;
    s.reset(shell);
    copy.st.reset(shell);
    const auto old=car_damage::encode(s,3);
    s.marks.resize(car_damage::kMaxMarks);
    for (auto& m:s.marks) {m.r=.35f; m.dir={1,0,0};}
    for (int i=0;i<4;++i) {
        s.hub_bend[i]={.4f,0,.2f};
        s.arm_peak[i]=.6f;
        s.history[i].tread=97.5f;
        s.history[i].wear=.45f;
        s.history[i].failures=WheelHistory::hose;
        s.history[i].track_shift=-.072f;
        s.history[i].lower=.7f;
    }
    for (int i=0;i<10;++i) s.impressions[i]={uint8_t(135+i),uint8_t(77-i)};
    const auto packet=car_damage::encode(s,3);
    REQUIRE(packet[0]==8);
    REQUIRE(packet.size()<=512);
    uint8_t id=0;
    REQUIRE(car_damage::decode(packet.data(),packet.size(),id,copy.st));
    CHECK(copy.st.impressions==s.impressions);
    CHECK(copy.st.history[1].wear==Catch::Approx(.45f).margin(.002));
    CHECK(copy.st.history[3].failures==WheelHistory::hose);
    CHECK(copy.st.history[2].track_shift==Catch::Approx(-.072f));
    for (size_t n=0;n<packet.size();++n) CHECK_FALSE(car_damage::decode(packet.data(),n,id,copy.st));
    auto bad=packet;
    bad.back()=200;
    CHECK_FALSE(car_damage::decode(bad.data(),bad.size(),id,copy.st));
    bad=packet;
    bad[bad.size()-20]=bad[bad.size()-19]=0;
    CHECK_FALSE(car_damage::decode(bad.data(),bad.size(),id,copy.st));
    CHECK(copy.st.impressions==s.impressions);
    REQUIRE(car_damage::decode(old.data(),old.size(),id,copy.st));
    CHECK_FALSE(copy.st.has_history());
    live::Writer out;
    live::car_fields(out,original);
    live::Reader in(out.bytes);
    live::car_fields(in,copy);
    in.end();
    CHECK(copy.st.history[0].wear==.45f);
    CHECK(copy.st.impressions==s.impressions);
    const auto prefix=std::string_view(out.bytes).substr(0,out.bytes.size()-1-4*(9*sizeof(float)+1)-20);
    live::Reader legacy(prefix);
    live::car_fields(legacy,copy);
    legacy.end();
    CHECK_FALSE(copy.st.has_history());

    // Two distinct lock-ups, an uneven temperature profile and a hot
    // disc must survive both a save and the next chassis rebuild.
    auto& hot=s.history[0];
    hot.carcass=61; hot.inner=-7; hot.outer=14; hot.disc=650;
    hot.spot.seed(5);
    hot.spot.rotate(.1f,31.415926f);
    hot.spot.step(kDt,0,20,.32f,2500,3000);
    REQUIRE(hot.spot.loss()>0);
    live::Writer detailed;
    live::car_fields(detailed,original);
    live::Reader now(detailed.bytes);
    live::car_fields(now,copy);
    now.end();
    const auto& restored=copy.st.history[0];
    CHECK(restored.band(0)==hot.band(0));
    CHECK(restored.band(2)==hot.band(2));
    CHECK(restored.carcass==61);
    CHECK(restored.disc==650);
    CHECK(restored.spot.peak==5);
    CHECK(restored.spot.loss()==hot.spot.loss());
    CHECK(restored.spot.phase==hot.spot.phase);
    live::Reader truncated(std::string_view(detailed.bytes).substr(0,detailed.bytes.size()-32));
    CHECK_THROWS(live::car_fields(truncated,copy));
    live::Reader v1(out.bytes);
    live::car_fields(v1,copy);
    v1.end();
    CHECK(copy.st.history[0].wear==.45f);
    CHECK(copy.st.history[0].disc==24);
    CHECK_FALSE(copy.st.history[0].detailed());
}

TEST_CASE("Suspension arcs, hydraulic circuit, worn tyre and countersteer", "[drivex][tyre]") {
    cage_car::Corner c;
    CHECK(c.water_grip(0,40,1)==1);
    const float wet=c.water_grip(1,26,1);
    CHECK(wet<c.water_grip(1,5,1));
    c.wear=.87f;
    CHECK(c.water_grip(1,26,1)<wet);
    c.tread=210;
    c.advance(kDt,0,3800,32,false);
    CHECK((c.failures & WheelHistory::burst)!=0);
    c.load_links({0,0,1.1f});
    CHECK(c.lower==1);
    CHECK(c.upper==0);
    CHECK((c.failures & WheelHistory::shaft)!=0);
    c.hydraulics(.5f,1);
    CHECK(c.fluid<.6f);
    c.load_links({1.2f,0,0});
    CHECK(c.rod==1);
    c.load_links({0,1.2f,0});
    CHECK(c.strut==1);
    cage_car::Upright left,right;
    left.step(.001f,.085f,-1,.36f,20,{});
    right.step(.001f,.085f,1,.36f,20,{});
    CHECK(left.camber==-right.camber);
    CHECK(right.camber<0);
    CHECK(left.offset==-right.offset);
    CHECK(cage_car::drift_assist(-.2f,6,22,.95f,1)<.5f);
    CHECK(cage_car::drift_assist(.2f,6,22,.95f,1)==1);
    CHECK(cage_car::drift_assist(-.2f,6,22,0,1)==1);
}

TEST_CASE("Saloon supports resist cabin intrusion and retain panel failure", "[drivex][crashparts]") {
    const auto m=build("saloon");
    car_lattice::Lattice panels;
    panels.init(m.p.nodes,m.p.d.mass,m.p.d.structure);
    REQUIRE(panels.size()==160);
    CHECK(panels.links()+m.p.beams.size()>=600);
    CHECK(panels.links()+m.p.beams.size()<=1500);
    panels.strike(134,360);
    panels.strike(3*16+1,360);
    CHECK(panels.depth(134)>panels.depth(3*16+1));
    CHECK(panels.depth(150)==0);
    panels.strike(134,7000);
    for (int i=0;i<400;++i) panels.advance(.001f);
    CHECK(panels.torn()>0);
    CHECK(panels.energy()==0);
    const auto saved=panels.record();
    panels.init(m.p.nodes,m.p.d.mass,m.p.d.structure);
    panels.restore(saved);
    CHECK(panels.depth(134)==Catch::Approx(.115f));
    CHECK(panels.energy()==0);
}

TEST_CASE("Vehicle handovers preserve running gear through repeated rebuilds", "[drivex]") {
    const auto m=build("jeep");
    Scene scene;
    const float grip[]{1,1,1,1},drag[4]{};
    auto run=[&](float brake) {
        cage_car::Car car;
        PhysicsWorld::WheelFit fit[4]{};
        fit[0].history.wear=.6f;
        fit[0].history.tread=80;
        fit[1].history.failures=WheelHistory::hose;
        fit[0].impressions[0]={137,56};
        for (int pass=0;pass<50;++pass) {
            CAPTURE(pass,brake);
            car.init(m.p,glm::mat4(1));
            car.set_surface(grip,drag,fit);
            CHECK(car.corner(0).tread==fit[0].history.tread);
            CHECK(car.corner(0).carcass==fit[0].history.carcass);
            CHECK(car.corner(0).pressure==fit[0].history.pressure);
            CHECK(car.corner(0).wear==fit[0].history.wear);
            CHECK(car.corner(0).disc==fit[0].history.disc);
            CHECK(car.corner(1).fluid==fit[1].history.fluid);
            car.start_motion({0,0,-12},0);
            car.input(0,0,brake,0,0);
            for (int i=0;i<30;++i) {
                car.set_surface(grip,drag,fit);
                car.step(kDt,scene);
            }
            REQUIRE(car.finite());
            REQUIRE(car.resets()==0);
            CHECK(car.panels().record()[0].mm==56);
            CHECK(car.corner(0).wear>=fit[0].history.wear);
            CHECK(car.corner(1).fluid<=fit[1].history.fluid);
            for (int w=0;w<4;++w) fit[w].history=car.corner(w);
        }
        if (brake>0) CHECK(car.corner(1).fluid==0);
        return fit[0].history;
    };
    // The hot tread loses heat to the cold carcass and air throughout
    // both runs. Compare braking to coasting over the same time.
    const auto rolling=run(0);
    auto stopped=run(.4f);
    CHECK(stopped.tread>rolling.tread);
    CHECK(stopped.carcass>24);
    CHECK(stopped.wear>rolling.wear);
    const float warm=stopped.tread,wear=stopped.wear;
    stopped.parked(60);
    CHECK(stopped.tread==Catch::Approx(24+(warm-24)*std::exp(-.54f)));
    CHECK(stopped.wear==wear);
}

TEST_CASE("A second contact loads the damaged rail and the weakened lamp base", "[drivex]") {
    using namespace prop_break;
    const float first=rail_stroke(0,0,24000);
    CHECK(first>rail_stroke(0,1,24000));
    CHECK(rail_stroke(first,0,24000)>first);
    CHECK(rail_stroke(first,0,1)==Catch::Approx(first));
    Session state;
    constexpr auto kind=prop_break::Kind::LampPost;
    CHECK_FALSE(car_strike(kind,1500,8).breaks);
    constexpr auto id=prop_break::make_id(prop_break::Source::Lamp,103);
    CHECK(net::prop_rest(id|net::kRestFlag));
    CHECK_FALSE(net::prop_rest(id));
    CHECK_FALSE(net::prop_rest(kRailSet));
    const auto weak=state.strain_post(id,48000);
    CHECK(car_strike(kind,1500,8,state.panel_strength(id)).breaks);
    CHECK(state.panel_strength(id-1)==1);
    const auto rail=set_id(kRailSet,150,first);
    REQUIRE(state.apply_set(rail));
    REQUIRE(state.apply_set(set_id(kRailSet,150,rail_stroke(first,0,24000))));
    Session peer;
    state.each_set([&](uint32_t word){CHECK(peer.apply_set(word));});
    CHECK_FALSE(peer.apply_set(rail));
    CHECK_FALSE(peer.apply_set(weak));
    CHECK_FALSE(peer.apply_set(kRailSet | 0x00ff0001u));
    CHECK(peer.rail(150)==state.rail(150));
    CHECK(peer.panel_strength(id)==state.panel_strength(id));
    state.clear();
    CHECK(state.panel_strength(id)==1);
}

TEST_CASE("The loaded axle gains weight and water and a leaking hose extend a stop", "[drivex]") {
    auto stop=[](float water,float wear,bool leak) {
        const auto m=build("saloon",1);
        Scene road;
        cage_car::Car car;
        car.init(m.p,glm::mat4(1));
        PhysicsWorld::WheelFit fit[4]{};
        for (auto& f:fit) {f.water=water; f.history.wear=wear;}
        if (leak) {fit[0].history.failures=WheelHistory::hose; fit[0].history.fluid=0;}
        const float grip[]{1,1,1,1},drag[4]{};
        car.set_surface(grip,drag,fit);
        for (int i=0;i<100;++i) car.step(kDt,road);
        const float rest=car.wheel(0).load+car.wheel(1).load;
        car.start_motion({0,0,-100/3.6f},0);
        car.input(0,0,1,0,0);
        float distance=0,front=0;
        for (int i=0;i<1440 && glm::length(car.velocity())>.35f;++i) {
            distance+=glm::length(car.velocity())*kDt;
            car.step(kDt,road);
            front=std::max(front,car.wheel(0).load+car.wheel(1).load);
        }
        REQUIRE(car.finite());
        CHECK(front>rest);
        CHECK(glm::length(car.velocity())<.4f);
        return distance;
    };
    const float dry=stop(0,0,false),wet=stop(1,0,false),worn=stop(1,.75f,false),damaged=stop(0,0,true);
    std::printf("[braking] 100 km/h to rest: dry %.2f wet %.2f wet worn %.2f hose %.2f m\n",dry,wet,worn,damaged);
    CHECK(wet>dry);
    CHECK(worn>wet);
    CHECK(damaged>dry);
}

TEST_CASE("A locked wheel keeps its skid damage through a rebuild until tyre service", "[drivex][stint]") {
    auto model=build("saloon",1);
    Scene road;
    const float grip[]{1,1,1,1},drag[4]{};
    auto brake=[&](float abs) {
        model.p.abs=abs;
        cage_car::Car car;
        car.init(model.p,glm::mat4(1));
        car.set_surface(grip,drag);
        for (int i=0;i<60;++i) car.step(kDt,road);
        car.start_motion({0,0,-28},0);
        car.input(0,0,1,0,0);
        for (int i=0;i<120;++i) car.step(kDt,road);
        WheelHistory history[4];
        car_lattice::Record dents{};
        REQUIRE(car.read_history(history,dents));
        REQUIRE(car.finite());
        int worst=0;
        for (int w=1;w<4;++w) if (history[w].spot.peak>history[worst].spot.peak) worst=w;
        const auto& scar=history[worst].spot;
        PhysicsWorld::WheelFit fit[4]{};
        for (int w=0;w<4;++w) fit[w].history=history[w];
        car.init(model.p,glm::mat4(1));
        car.set_surface(grip,drag,fit);
        const auto& rebuilt=car.corner(worst);
        CHECK(rebuilt.spot.peak==scar.peak);
        CHECK(rebuilt.spot.loss()==scar.loss());
        CHECK(rebuilt.disc==history[worst].disc);
        car.tyre_service();
        CHECK(rebuilt.spot.peak==0);
        CHECK(rebuilt.spot.loss()==0);
        CHECK(rebuilt.disc==history[worst].disc);
        return scar.peak;
    };
    const float locked=brake(0),controlled=brake(1);
    std::printf("[lockup] saloon at 28 m/s, one second braking, ABS off %.3f on %.3f mm\n",locked,controlled);
    CHECK(locked>.1f);
    CHECK(controlled<locked);
}

TEST_CASE("Selector damage loses top gears while the car is moving", "[drivex]") {
    const auto model=build("saloon",1);
    Scene road;
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    for (int i=0;i<60;++i) car.step(kDt,road);
    car.start_motion({0,0,-34},0);
    car.input(1,0,0,0,1);
    for (int i=0;i<180;++i) car.step(kDt,road);
    REQUIRE(car.gear()>1);
    PhysicsWorld::WheelFit fit[4]{};
    for (auto& f:fit) {f.gearbox=.8f; f.transmission=.2f;}
    const float grip[]{1,1,1,1},drag[4]{};
    car.set_surface(grip,drag,fit);
    for (int i=0;i<120;++i) car.step(kDt,road);
    CHECK(car.gear()==1);
    CHECK(car.finite());
    CHECK(car.resets()==0);
}

TEST_CASE("Compare fleet compression with and without local panel dynamics", "[.drivexfleet]") {
    const auto striker=build("jeep");
    const auto fleet=tuned_fleet();
    REQUIRE(fleet.size()==std::size(car_structure::fleet));
    for (const auto& model:fleet) {
        const auto target=build(model.dir,0,&model);
        REQUIRE(target.real);
        for (const int kmh:{30,60,100,150}) for (bool pinned:{false,true}) for (bool detail:{false,true}) {
            CAPTURE(model.dir,kmh,pinned,detail);
            auto a0=striker.p,b0=target.p;
            a0.panel_dynamics=b0.panel_dynamics=detail;
            Scene road;
            cage_car::Car a,b;
            const float z=striker.lo.z-target.hi.z-.6f;
            a.init(a0,glm::mat4(1));
            b.init(b0,glm::translate(glm::mat4(1),{0,0,z}));
            if (detail) REQUIRE(b.panels().size()==160);
            road.wall=pinned;
            road.wall_p.z=z+target.lo.z-.035f;
            for (int i=0;i<45;++i) {a.step(kDt,road); b.step(kDt,road);}
            a.start_motion({0,0,-kmh/3.6f},0);
            const float start=a.energy()+b.energy();
            float peak=0,depth=0,impulse=0,lift=0;
            const float y=a.wheel(2).xf[3].y;
            for (int i=0;i<120;++i) {
                const auto hit=a.step_pair(kDt,road,b,road);
                peak=std::max(peak,(a.energy()+b.energy())/start);
                depth=std::max(depth,hit.penetration);
                impulse+=hit.impulse;
                lift=std::max(lift,a.wheel(2).xf[3].y-y);
            }
            int mm=0;
            for (auto r:b.panels().record()) mm=std::max(mm,int(r.mm));
            std::printf("[drivex] %s %d %d %d %.5f %.5f %.4f %d %.1f\n",model.dir,kmh,int(pinned),int(detail),peak,depth,lift,mm,impulse);
            CHECK(impulse>0);
            CHECK(a.finite());
            CHECK(b.finite());
            CHECK(a.resets()+b.resets()==0);
            CHECK(peak<1.10f);
            if (detail) CHECK(depth<.10f);
        }
    }
}
