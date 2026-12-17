// Uses the same road, 120 Hz clock and asset loaders as test_car_hits.cpp.
#include "engine/live_damage.h"
#include "engine/net/debris_rest.h"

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
    cage_car::Car car;
    PhysicsWorld::WheelFit fit[4]{};
    fit[0].history.wear=.6f;
    fit[0].history.tread=80;
    fit[1].history.failures=WheelHistory::hose;
    fit[0].impressions[0]={137,56};
    const float grip[]{1,1,1,1},drag[4]{};
    for (int pass=0;pass<50;++pass) {
        car.init(m.p,glm::mat4(1));
        car.set_surface(grip,drag,fit);
        car.start_motion({0,0,-12},0);
        car.input(0,0,.4f,0,0);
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
    // Repeated braking dissipates heat into the tread. Cool it only
    // after parking, keeping wear across the entire stop.
    const float warm=car.corner(0).tread,wear=car.corner(0).wear;
    CHECK(warm>80);
    fit[0].history.parked(60);
    CHECK(fit[0].history.tread==Catch::Approx(24+(warm-24)*std::exp(-.54f)));
    CHECK(fit[0].history.wear==wear);
    CHECK(car.corner(1).fluid==0);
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
    REQUIRE(fleet.size()==21);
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
