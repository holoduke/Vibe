// Uses the same road, 120 Hz clock and asset loaders as test_car_hits.cpp.
#include "engine/live_damage.h"
#include "engine/car_engine_damage.h"
#include "engine/net/debris_rest.h"
#include "engine/car_steering.h"
#include "engine/car_abs.h"
#include "engine/coastal_vans.h"
#include "engine/tyre_brush.h"
#include "game/pad_map.h"
#include <array>

TEST_CASE("A folded wheel makes contact on its shoulder before the bare chassis","[foldedhub][softpair]") {
    auto m=build("jeep");
    auto& d=m.p.d;
    for (auto& p:d.wheel_pos) p.x=p.x<0 ? -1.6f:1.6f;
    const float gap=3.2f+d.wheel_width+.16f;
    for (int direction:{-1,1}) for (int state:{0,1,2}) {
        CAPTURE(direction,state,gap);
        Scene scene;
        cage_car::Car a,b;
        a.init(m.p,glm::translate(glm::mat4(1),{0,4,0}));
        b.init(m.p,glm::translate(glm::mat4(1),{direction*gap,4,0}));
        const int right=direction>0 ? 1:0;
        const float grip[4]={1,1,1,1},drag[4]{};
        PhysicsWorld::WheelFit fit[4]{};
        if (state) fit[right].history.lower=1;
        a.set_surface(grip,drag,fit);
        std::swap(fit[0],fit[1]);
        b.set_surface(grip,drag,fit);
        if (state==2) a.wheel_off(right);
        a.start_motion({float(direction)*3.f,0,0},0);
        const auto hit=a.step_pair(kDt,scene,b,scene);
        CAPTURE(hit.wheel_contacts,hit.impulse);
        CHECK((hit.wheel_contacts>0)==(state==1));
        CHECK(hit.wheel_panel_contacts==0);
        CHECK(a.finite());
        CHECK(b.finite());
        if (state==1) {
            CHECK(direction*b.velocity().x>.005f);
            CHECK(std::abs(a.velocity().x+b.velocity().x-3.f*direction)<.01f);
        }
    }
}

TEST_CASE("An upright keeps the same axle for drawing and contact through a joint failure","[foldedhub][crashparts]") {
    using namespace cage_car;
    Corner c;
    CHECK(c.tread_support(1)==1);
    c.lower=1;
    CHECK(c.supported_scale()==Catch::Approx(.64f));
    CHECK(c.contact_scale(c.supported_scale())==1);
    CHECK(c.tread_support(0)==1);
    CHECK(c.tread_support(.96f)<.4f);
    c.pressure=0;
    CHECK(c.contact_scale(c.supported_scale())==Catch::Approx(.72f));
    c.upper=.99f;
    const float before=c.fold_angle(1);
    c.lower=.989f;
    CHECK(std::abs(c.fold_angle(1)-before)<.05f);
    for (float side:{-1.f,1.f}) for (float phase:{0.f,1.3f,3.8f}) {
        const auto up=glm::vec3(0,1,0),back=glm::vec3(0,0,1);
        const float cant=c.fold_angle(side)-side*.14f;
        const auto wheel=glm::rotate(glm::rotate(glm::mat4(1),.31f,up),cant,back);
        const auto alignment=glm::rotate(glm::rotate(glm::mat4(1),-.08f,up),.23f,back);
        const auto drawn=alignment*Runout::pose(wheel,phase,.6f);
        const auto axle=Runout::contact_axis(.31f,cant,phase,.6f,.08f,-.23f);
        CHECK(glm::distance(axle,glm::vec3(drawn[0]))<.00001f);
    }
}

TEST_CASE("A broken front joint scrubs only the loaded shoulder and keeps braking stable","[foldedhub][arch]") {
    for (const auto& model:tuned_fleet()) {
        const std::string_view name=model.dir;
        if (name!="apex8" && name!="saloon") continue;
        const auto m=build(model.dir,1,&model);
        for (int w:{0,1}) for (bool lower:{true,false}) {
            CAPTURE(name,w,lower);
            Scene road;
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            const float grip[4]={1,1,1,1},drag[4]{};
            PhysicsWorld::WheelFit fit[4]{};
            if (lower) fit[w].history.lower=1;
            else fit[w].history.upper=1;
            car.set_surface(grip,drag,fit);
            for (int i=0;i<90;++i) car.step(kDt,road);
            const auto start=car.corner(w);
            car.start_motion({0,0,-18.f},0);
            float peak=0,load=0;
            for (int i=0;i<120;++i) {
                car.step(kDt,road);
                peak=std::max(peak,std::abs(car.velocity().y));
                load+=car.wheel(w).load*kDt;
            }
            const auto end=car.corner(w);
            const auto speed=glm::length(car.velocity());
            car.input(0,0,.7f,0,0);
            for (int i=0;i<120;++i) car.step(kDt,road);
            const float braking=speed-glm::length(car.velocity());
            std::printf("[foldedhub] %s %d lower %d load %.1f heat %.3f / %.3f wear %.5f / %.5f peak %.2f decel %.2f\n",
                        model.dir,w,int(lower),load,end.inner,end.outer,end.wear-start.wear,car.corner(w^1).wear,peak,braking);
            CHECK(car.finite());
            CHECK(car.resets()==0);
            CHECK(load>0.f);
            CHECK(end.wear>start.wear);
            if (lower) CHECK(end.outer>end.inner);
            else CHECK(end.inner>end.outer);
            CHECK(peak<1.f);
            CHECK(braking>1.f);
        }
    }
}

TEST_CASE("A loose steering joint trails a rolling tyre only under load","[foldedhub][steering]") {
    for (int hz:{30,120,240}) {
        CAPTURE(hz);
        cage_car::Corner corner;
        corner.tie=1;
        auto move=[&](float speed,float load) {
            for (int i=0;i<hz;++i) corner.caster(1.f/hz,4,speed,load);
            return corner.toe;
        };
        CHECK(move(10,0)==0);
        CHECK(move(0,1)==0);
        const auto forward=move(10,1);
        CHECK(forward==Catch::Approx(std::atan2(4.f,11.f)).margin(.004f));
        CHECK(move(-10,1)==Catch::Approx(-forward).margin(.006f));
        CHECK(move(10,0)==Catch::Approx(-forward).margin(.01f));
    }
}

TEST_CASE("Opposed front rails share a full impact and fold locally on an offset","[nosepair][headon][softpair]") {
    const auto fleet=tuned_fleet();
    for (const auto& k:fleet) {
        const std::string_view name=k.dir;
        if (name!="apex8" && name!="saloon" && name!="jeep" && name!="comet27") continue;
        const auto m=build(k.dir,0,&k);
        REQUIRE(m.real);
        float previous=0;
        for (const float closing:{12.f,33.33f,55.f}) for (const float offset:{0.f,-.85f,.85f}) {
            if (offset!=0 && closing!=33.33f) continue;
            CAPTURE(name,closing,offset);
            Scene road;
            cage_car::Car a,b;
            a.init(m.p,glm::mat4(1));
            const auto pose=glm::translate(glm::mat4(1),{offset,0,2*m.lo.z-.65f});
            b.init(m.p,glm::rotate(pose,glm::radians(180.f),glm::vec3(0,1,0)));
            for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
            a.start_motion({0,0,-.5f*closing},0);
            b.start_motion({0,0,.5f*closing},0);
            float pulse=0,sum=0,spin=0,rise=0,rebound=0;
            glm::vec3 mark(0);
            const float height=a.com().y;
            for (int i=0;i<72;++i) {
                const auto hit=offset<0 ? b.step_pair(kDt,road,a,road):a.step_pair(kDt,road,b,road);
                sum+=hit.impulse;
                if (hit.impulse>pulse) {
                    pulse=hit.impulse;
                    mark={hit.skin_a.x,hit.skin_b.x,hit.point.x};
                }
                spin=std::max({spin,std::abs(a.angular_velocity().y),std::abs(b.angular_velocity().y)});
                rise=std::max({rise,a.com().y-height,b.com().y-height});
                rebound=std::max(rebound,a.velocity().z-b.velocity().z);
            }
            auto rail=[&](cage_car::Car& c) {
                std::vector<glm::vec3> bent;
                std::vector<float> rest;
                if (!c.take_bent(bent,rest)) return glm::vec2(0);
                return car_engine::radiator_crush(m.p.nodes,bent);
            };
            const auto x=rail(a),y=rail(b);
            std::printf("[nosepair] %s %.1f offset %.2f rails %.3f %.3f / %.3f %.3f spin %.2f rise %.2f rebound %.2f pulse %.0f sum %.0f mark %.2f %.2f at %.2f\n",
                        k.dir,closing,offset,x.x,x.y,y.x,y.y,spin,rise,rebound,pulse,sum,mark.x,mark.y,mark.z);
            REQUIRE(a.finite());
            REQUIRE(b.finite());
            CHECK(a.resets()+b.resets()==0);
            REQUIRE(sum>0);
            CHECK(rise<.12f);
            CHECK(rebound<.10f*closing);
            CHECK(std::abs(mark.z-.5f*offset)<.10f);
            if (offset==0) {
                CHECK(std::abs(mark.x)<.10f);
                CHECK(std::abs(mark.y)<.10f);
                CHECK(spin<.30f);
                CHECK(glm::distance(x,y)<.055f);
                const float crush=.25f*(x.x+x.y+y.x+y.y);
                CHECK(crush>previous);
                previous=crush;
            } else {
                // Both local right axes point towards the loaded corner
                // for a positive offset. Swap solver order on the mirror.
                CHECK(mark.x*offset>.08f);
                CHECK(mark.y*offset>.08f);
                CHECK((x.y-x.x)*offset>.045f);
                CHECK((y.y-y.x)*offset>.045f);
            }
        }
    }
}

TEST_CASE("A wall first reached inside a step records the approach speed once","[wallslide][baydamage][impactfaces]") {
    struct Wall : Scene {
        float gap=.12f;
        void collide(const cage_car::Car& car,std::vector<cage_car::Contact>& out) override {
            cage_car::Contact c;
            c.ground=false;
            c.p=car.com()-glm::vec3(0,0,2);
            c.n={0,0,1};
            c.q=c.p-gap*c.n;
            c.depth=-gap;
            out.push_back(c);
        }
    } road;
    const auto model=build("saloon");
    for (float gap:{.01f,.05f,.12f,.22f,.33f}) {
        CAPTURE(gap);
        cage_car::Car car;
        car.init(model.p,glm::mat4(1));
        car.start_motion({0,0,-32},0);
        road.gap=gap;
        car.step(kDt,road);
        if (gap>32*kDt) {
            CHECK(car.hits().empty());
            continue;
        }
        REQUIRE(car.hits().size()==1);
        CHECK(car.hits().front().fresh);
        CHECK(car.hits().front().closing==Catch::Approx(32).margin(.1));
        car.hits().clear();
        road.gap=0;
        car.step(kDt,road);
        REQUIRE(car.hits().size()==1);
        CHECK_FALSE(car.hits().front().fresh);
        CHECK(car.finite());
    }
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    car.start_motion({42,0,-1.2f},0);
    road.gap=.08f;
    car.step(kDt,road);
    CHECK(car.hits().empty());
}

TEST_CASE("A fast broad impact uses more rail travel after the initial fold","[baydamage][impactcurve]") {
    const auto model=build("saloon");
    for (bool aft:{false,true}) {
        const auto& rest=model.cage.rest;
        const float into=aft ? -1.f:1.f;
        const size_t end=aft ? rest.size()-4:0;
        auto crush=[&](float speed,float x,float width) {
            car_damage::State s;
            s.reset(model.cage);
            const glm::vec3 point(x,rest[end].y,rest[end].z-.05f*into);
            car_damage::hit(s,{},point,{0,0,into},speed,0,1,true,width);
            car_engine::RunningGear gear;
            const auto d=car_engine::assess(rest,s.cage.pos,aft,gear);
            for (int i=0;i<2;++i) {
                const auto next=(aft ? end-4:4)+i;
                CHECK(into*(s.cage.pos[next].z-s.cage.pos[end+i].z)>0);
            }
            return d.bay;
        };
        const float fast=crush(24,.24f,.6f);
        const float severe=crush(32,.24f,.6f);
        CAPTURE(aft,fast,severe);
        CHECK(fast>crush(16,.24f,.6f));
        CHECK(severe>fast+.04f);
        CHECK(car_engine::health(severe,severe)<car_engine::kDead);
        CHECK(crush(32,.65f,.2f)==Catch::Approx(crush(24,.65f,.2f)));
        CHECK(crush(32,0,0)==Catch::Approx(crush(24,0,0)));
    }
}

TEST_CASE("A corner can tear the radiator before crushing the engine across the fleet","[baydamage][fleetdamage]") {
    for (const auto& model:tuned_fleet()) {
        CAPTURE(model.dir);
        const auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        const auto& rest=m.cage.rest;
        const bool aft=m.p.d.rear_engine;
        const size_t end=aft ? rest.size()-4:0;
        const size_t mount=aft ? end-4:4;
        const glm::vec3 inward(0,0,aft ? -1.f:1.f);
        struct Result { float health,leak; bool fire; };
        // Same closing speed and toughness to isolate shape and impact location.
        auto hit=[&](glm::vec3 p,glm::vec3 n,float span=0.f,float speed=20.f) {
            car_damage::State s;
            s.reset(m.cage);
            car_damage::Pieces parts;
            parts.rear_engine=aft;
            car_damage::hit(s,parts,p,n,speed,0,1,true,span);
            car_engine::RunningGear gear;
            const auto d=car_engine::assess(rest,s.cage.pos,aft,gear);
            return Result{car_engine::health(d.bay,d.shell),gear.leak,s.fire!=0};
        };
        auto face=rest[end];
        face.x=0;
        const auto light=hit(face,inward,1.8f,30.f/3.6f);
        CHECK(light.health==1);
        CHECK(light.leak==0);
        CHECK(hit(face,inward,0,26).fire);
        const auto wall=hit(face,inward,1.8f);
        CHECK(wall.health<.9f);
        if (aft) CHECK(wall.leak==0);
        else CHECK(wall.leak>.4f);
        for (int i=0;i<2;++i) {
            CAPTURE(i);
            auto offset=face;
            offset.x=.8f*rest[mount+i].x;
            CHECK_FALSE(hit(offset,inward,0,26).fire);
            CHECK(hit(offset,inward,std::abs(offset.x),26).fire);
            const auto corner=hit(rest[end+i],inward);
            const auto high=hit(rest[end+2+i],inward);
            CHECK(corner.health>wall.health+.1f);
            CHECK(high.health>.9f);
            CHECK(hit(rest[mount+i],{i ? -1.f:1.f,0,0}).health<car_engine::kSmoke);
            if (!aft) CHECK(corner.leak>.02f);
        }
    }
}

TEST_CASE("A leaking radiator allows a lift before permanent engine damage","[thermaldrive][car_engine]") {
    car_engine::RunningGear gear;
    gear.leak=.12f;
    gear.coolant=.23f;
    gear.heat=.45f;
    auto coasting=gear, neutral=gear, idling=gear;
    float pushed=.83f,saved=pushed;
    REQUIRE(gear.motor_power()<1.f);
    REQUIRE(gear.alert().label);
    CHECK_FALSE(gear.alert().urgent);
    for (int i=0;i<20*120;++i) {
        saved=coasting.step(kDt,true,0,30,saved,.5f);
        neutral.step(kDt,true,0,30,saved);
        idling.step(kDt,true,0,0,saved);
        pushed=gear.step(kDt,true,1,30,pushed);
    }
    CHECK(saved==.83f);
    CHECK(coasting.motor_power()==1.f);
    CHECK(coasting.heat<neutral.heat);
    CHECK(neutral.heat<idling.heat);
    CHECK(coasting.coolant>gear.coolant);
    CHECK(gear.alert().urgent);
    CHECK(gear.motor_power()<.7f);
    for (int i=0;i<5*120;++i) pushed=gear.step(kDt,true,1,30,pushed);
    REQUIRE(pushed>car_engine::kDead);
    CHECK(pushed<saved);
    const auto parked=gear.step(100,false,0,0,pushed);
    CHECK(parked==pushed);
    CHECK(gear.heat==0);
    CHECK(gear.motor_power()==1.f);
    CHECK(gear.repair_need()>=gear.leak);
}

TEST_CASE("Thermal shutdown follows load and fluid loss at different frame rates","[thermaldrive][car_engine]") {
    auto fail=[](int hz,float load) {
        car_engine::RunningGear gear;
        gear.strain(.46f,0,0);
        float hp=1;
        bool warned=false;
        for (int i=0;i<240*hz;++i) {
            hp=gear.step(1.f/hz,true,load,24,hp);
            if (hp<car_engine::kDead) {
                CHECK(warned);
                CHECK(gear.coolant==0);
                CHECK(gear.step(120,false,0,0,hp)<car_engine::kDead);
                return float(i+1)/hz;
            }
            warned|=gear.alert().urgent;
        }
        return 0.f;
    };
    const float full=fail(120,1),gentle=fail(120,.15f);
    CHECK(full>35);
    CHECK(full<80);
    CHECK(gentle>full*1.7f);
    CHECK(fail(30,1)==Catch::Approx(full).margin(.1f));
    CHECK(fail(240,1)==Catch::Approx(full).margin(.1f));
    std::printf("[thermaldrive] full throttle %.2fs, 15 percent %.2fs\n",full,gentle);

    car_engine::RunningGear parked;
    parked.leak=.8f;
    parked.oil_leak=.6f;
    parked.heat=.76f;
    parked.coolant=.09f;
    parked.oil=.25f;
    CHECK(parked.alert().urgent);
    auto active=parked;
    const auto a=parked.step(22,false,0,0,.7f);
    float b=.7f;
    for (int i=0;i<22*120;++i) b=active.step(kDt,false,0,0,b);
    CHECK(a==b);
    CHECK(parked.heat==Catch::Approx(active.heat).margin(.0002));
    CHECK(parked.oil==Catch::Approx(active.oil).margin(.0002));
    CHECK(parked.bearing==0);
    CHECK(parked.step(200,false,0,0,a)==a);
    CHECK(parked.oil==0);
    CHECK(parked.repair_need()==1);
    CHECK(parked.bearing==0);
    CHECK(parked.step(kDt,true,0,0,a)==0);
    parked={};
    CHECK_FALSE(parked.alert().label);
    CHECK(parked.repair_need()==0);
}

TEST_CASE("Engine and radiator damage follow their own supports","[baydamage][car_engine]") {
    const auto cage=car_damage::build_cage(nullptr,0,{-1,0,-2},{1,1.4f,2});
    const auto& rest=cage.rest;
    for (bool aft:{false,true}) {
        CAPTURE(aft);
        car_engine::RunningGear gear;
        auto pos=rest;
        const size_t end=aft ? rest.size()-4:0;
        const size_t mount=aft ? end-4:4;
        const float into=aft ? -1.f:1.f;
        auto inspect=[&] { return car_engine::assess(rest,pos,aft,gear); };
        for (auto& p:pos) p+=glm::vec3(.55f,.34f,-.9f);
        CHECK(inspect().shell<1e-5f);
        CHECK(inspect().bay<1e-5f);
        CHECK(gear.leak==0);
        CHECK(gear.power(0)==1);
        pos=rest;
        pos[end].z-=into*.5f;
        CHECK(inspect().bay==0);
        pos=rest;
        // The first 40 cm of a high roof collapse clear the block.
        for (int i=0;i<2;++i) pos[mount+i+2].y-=.4f;
        CHECK(inspect().bay==0);
        for (int i=0;i<2;++i) pos[mount+i+2].y-=.5f;
        CHECK(inspect().bay>.4f);
        pos=rest;
        // The nose can break away while the power unit gets trapped.
        for (int i=0;i<2;i++) pos[mount+i].z+=into*.51f;
        const auto trapped=inspect();
        CHECK(car_engine::health(trapped.bay,trapped.shell)<car_engine::kDead);
        CHECK(gear.gearbox==1);
        pos=rest;
        CHECK(inspect().bay==0);
        CHECK(gear.gearbox==1);
    }
    for (int i=0;i<2;++i) {
        auto pos=rest;
        pos[i].z+=.45f;
        car_engine::RunningGear gear;
        const auto d=car_engine::assess(rest,pos,true,gear);
        CHECK(d.bay==0);
        CHECK(gear.leak>.5f);
        const auto source=car_engine::radiator_outlet(rest,pos,{});
        CHECK(source.x*rest[i].x>0);
        CHECK(source.z>rest[i].z);
        CHECK(source.z<rest[4].z);
        const float leak=gear.leak;
        car_engine::assess(rest,rest,true,gear);
        CHECK(gear.leak==leak);
        gear.step(5,true,1,18);
        CHECK(gear.coolant<.95f);
    }
}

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

TEST_CASE("ABS follows wheel recovery in both directions and keeps grip for the tail", "[trailbrake]") {
    using namespace car_response;
    for (float dir:{-1.f,1.f}) {
        const float h=1.f/1440.f;
        const auto pressure=[&](float start,float end) {
            const BrakeSample sample{dir*start,dir/100.f,2.f};
            return sample.pressure(.6f,dir*end,.1f,h,1.f,true);
        };
        CHECK(pressure(90,90)==Catch::Approx(.6f));
        CHECK(pressure(94,92)<.6f); // already slowing quickly before reaching target slip
        CHECK(pressure(86,88)>.6f); // recovering from a skid
        CHECK(pressure(100,0)==.05f);
        CHECK(pressure(0,100)==1.f);
        CHECK(braking_slip(.1f,true,dir*.075f,0)==.1f);
        const float front=braking_slip(.1f,true,dir*.075f,dir*.12f);
        const float rear=braking_slip(.1f,false,0,dir*.12f);
        CHECK(rear<front);
        CHECK(front<braking_slip(.1f,true,0,dir*.12f));
        CHECK(braking_slip(.04f,false,0,dir*.12f)==.02f);
    }
}

TEST_CASE("Lifting off the brake in the air clears the previous ABS intervention", "[trailbrake]") {
    auto model=build("saloon",1);
    model.p.abs=1.f;
    Scene road;
    cage_car::Car car;
    car.init(model.p,glm::mat4(1));
    const float grip[]{.5f,.5f,.5f,.5f},drag[4]{};
    car.set_surface(grip,drag);
    for (int i=0;i<60;++i) car.step(kDt,road);
    car.start_motion({0,0,-28},0);
    car.input(0,0,1,0,0);
    for (int i=0;i<24;++i) car.step(kDt,road);
    TrackSetup setup;
    Stint report;
    car.track_setup(setup,0,&report);
    REQUIRE(report.brake_release>.1f);
    road.step_x=-100.f;
    road.step_h=-2.f;
    car.input(0,0,0,0,0);
    car.step(kDt,road);
    for (int w=0;w<4;++w) REQUIRE_FALSE(car.wheel(w).contact);
    car.track_setup(setup,0,&report);
    CHECK(report.brake_release==0.f);
}

TEST_CASE("Steer around a hazard after full braking starts", "[trailbrake]") {
    Scene road;
    auto models=tuned_fleet();
    models.insert(models.end(),{{"bries","car.json",2170},{"storm","car.json",2550}});
    for (const auto& model:models) {
        const std::string kind=model.dir;
        const bool race=kind=="apex8" || kind=="comet27";
        const bool electric=kind=="bries" || kind=="storm";
        if (!race && !electric && kind!="saloon" && kind!="muscle" && kind!="hatchback" &&
            kind!="estate" && kind!="suv") continue;
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        auto& d=m.p.d;
        if (race) northbank::race_tune(d,kind=="apex8");
        if (electric) coastal_vans::tune(d,kind=="storm");
        if (kind=="muscle") d.front_drive=0.f;
        if (kind=="hatchback") d.front_drive=1.f;
        d.stability=tyre::kind_stability(model.dir);
        float straight=0,right=0;
        for (float grip:{1.f,.55f}) for (float side:{0.f,1.f,-1.f}) {
            CAPTURE(kind,grip,side);
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            const float surface[]{grip,grip,grip,grip},drag[4]{};
            car.set_surface(surface,drag);
            if (race) {
                TrackSetup setup;
                setup.active=true;
                car.track_setup(setup,0);
            }
            for (int i=0;i<60;++i) car.step(kDt,road);
            // Same rack angle for every wheelbase. Begin steering 150 ms
            // after hitting the brakes, hold, then unwind by one second.
            car.start_motion({0,0,-28},0);
            float distance=0,avoid=0,speed=0,peak=0,slip=0,tail=0;
            for (int i=0;i<960 && glm::length(car.velocity())>.35f;++i) {
                const float steer=glm::smoothstep(.15f,.30f,i*kDt)*(1.f-glm::smoothstep(.8f,1.f,i*kDt));
                car.input(0,side*.075f*steer/d.max_steer,1,0,0);
                distance+=glm::length(car.velocity())*kDt;
                car.step(kDt,road);
                const auto v=glm::transpose(car.rotation())*car.velocity();
                if (-v.z>6) {
                    peak=std::max(peak,std::abs(std::atan2(v.x,-v.z)));
                    for (int w=0;w<4;++w) if (car.wheel(w).load>200)
                        slip=std::max(slip,1.f-car.wheel(w).spin*d.wheel_radius/(-v.z));
                    if (i>=180) tail=std::max(tail,std::abs(car.angular_velocity().y));
                }
                if (i==119) { avoid=car.com().x; speed=glm::length(car.velocity()); }
            }
            REQUIRE(car.finite());
            REQUIRE(car.resets()==0);
            CHECK(glm::length(car.velocity())<=.35f);
            CAPTURE(avoid,speed,distance,peak,slip,tail);
            CHECK(slip<.25f);
            if (side==0) {
                straight=distance;
                CHECK(std::abs(avoid)<.025f);
                CHECK(distance<(grip==1 ? (race ? 26.f:38.f):(race ? 47.f:73.f)));
            } else {
                CHECK(side*avoid>(grip==1 ? 1.18f:.65f));
                CHECK(distance<1.25f*straight);
                CHECK(peak<(grip==1 ? .075f:.12f));
                CHECK(tail<(grip==1 ? .09f:.2f));
                if (side>0) right=avoid;
                else CHECK(std::abs(right+avoid)<.04f);
            }
            std::printf("[trail] %s %.2f %.0f x %.3f speed %.3f distance %.3f peak %.4f slip %.3f tail %.4f\n",
                        model.dir,grip,side,avoid,speed,distance,peak,slip,tail);
        }
    }
}

TEST_CASE("Delayed countersteer arrests a spin without a second slide across the fleet", "[spincatch][steering]") {
    for (const auto& model:tuned_fleet()) {
        auto m=build(model.dir,1,&model);
        REQUIRE(m.real);
        auto& d=m.p.d;
        const std::string kind=model.dir;
        const bool race=kind=="apex8" || kind=="comet27";
        if (race) northbank::race_tune(d,kind=="apex8");
        d.stability=tyre::kind_stability(model.dir);
        const auto recover=[&](float speed,float sign,bool pad) {
            CAPTURE(kind,speed,sign,pad);
            Scene road;
            cage_car::Car car;
            car.init(m.p,glm::mat4(1));
            for (int i=0;i<80;++i) car.step(kDt,road);
            // The tail is already out by 11 degrees. Allow 117 ms for
            // the driver to react, correct for 433 ms, then let go.
            car.start_motion({sign*speed*.20f,0,-speed},sign*1.20f);
            float peak=0,opposite=0,rotating=0;
            for (int i=0;i<240;++i) {
                if (i==0 || i==14 || i==66) {
                    const float key=sign*(i==0 ? -1.f:i==14 ? 1.f:0.f);
                    const auto axis=pad ? controller_input(.92f*key):car_response::SteeringInput{key,false};
                    car.input(0,0,0,0,0,&axis);
                }
                car.step(kDt,road);
                const auto v=glm::transpose(car.rotation())*car.velocity();
                const float beta=sign*glm::degrees(std::atan2(v.x,-v.z));
                peak=std::max(peak,beta);
                opposite=std::min(opposite,beta);
                if (i==48) rotating=sign*glm::dot(car.angular_velocity(),car.rotation()[1]);
            }
            CAPTURE(peak,opposite,rotating);
            CHECK(car.finite());
            CHECK(car.resets()==0);
            CHECK(car.steer()==0.f);
            CHECK(peak<(speed>30.f ? 50.f:43.f));
            CHECK(opposite> -4.f);
            if (kind=="saloon" && speed<30.f) {
                CHECK(rotating<.75f);
                CHECK(peak<35.f);
            }
            return peak;
        };
        const float speed=kind=="roller" ? 6.f:24.f;
        recover(speed,1.f,false);
        recover(speed,-1.f,true);
        if (race || kind=="saloon" || kind=="sportscar" || kind=="muscle") {
            const float left=recover(35.f,1.f,false);
            const float right=recover(35.f,-1.f,false);
            CAPTURE(kind,left,right);
            CHECK(std::abs(left-right)<1.f);
        }
    }
}

TEST_CASE("Only a driver correcting a growing spin gets a faster rack", "[steering][spincatch]") {
    using namespace car_response;
    auto d=build("saloon",1).p.d;
    for (float sign:{-1.f,1.f}) {
        auto rate=[&](float steer,float slip,float yaw,float speed,float pedal=0.f) {
            float held=0;
            const auto k=steering_lock(d,{sign*steer,true},held,kDt,speed,sign*slip,cage_car::brush_peak_angle(d));
            return recovery_rate(d,k,speed,sign*yaw,pedal);
        };
        const float full=rate(1,7,1.3f,30);
        REQUIRE(full>1.5f);
        CHECK(full<=1.90f);
        CHECK(rate(.3f,7,1.3f,30)>1.f);
        CHECK(rate(.3f,7,1.3f,30)<full);
        CHECK(rate(1,7,1.3f,30,.6f)<full);
        CHECK(rate(1,7,1.3f,30,1)==1.f);
        CHECK(rate(0,7,1.3f,30)==1.f);
        CHECK(rate(-1,7,1.3f,30)==1.f);
        CHECK(rate(1,7,-1.3f,30)==1.f);
        CHECK(rate(1,7,.3f,30)==1.f);
        CHECK(rate(1,1,1.3f,30)==1.f);
        CHECK(rate(1,7,1.3f,4)==1.f);
        CHECK(rate(1,7,1.3f,-30)==1.f);
        // A reversal across zero still integrates the angle during the
        // tick. The driver sets the target even with the faster response.
        const auto whole=rack_motion(-sign*.09f,sign*.15f,30,sign*.23f,1.f/30,full);
        float current=-sign*.09f,mean=0;
        for(int i=0;i<4;i++) {
            const auto part=rack_motion(current,sign*.15f,30,sign*.23f,kDt,full);
            current=part.end;
            mean+=part.mean*.25f;
        }
        CHECK(sign*current>0);
        CHECK(whole.end==Catch::Approx(current).margin(1.e-6f));
        CHECK(whole.mean==Catch::Approx(mean).margin(1.e-6f));
        CHECK(rack_motion(sign*.14f,sign*.15f,30,sign*.23f,kDt,full).end==Catch::Approx(sign*.15f));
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

TEST_CASE("Wheel history and crushed panels survive ownership changes and old save files", "[drivex][authority][thermaldrive]") {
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
    auto& gear=original.running_gear;
    gear.coupling=.81f;
    gear.bearing=.65f;
    gear.leak=.7f;
    gear.heat=.42f;
    gear.axle_twist(0,.35f);
    gear.axle_twist(1,.41f);
    live::Writer worn;
    live::car_fields(worn,original);
    live::Reader loaded(worn.bytes);
    live::car_fields(loaded,copy);
    loaded.end();
    CHECK(copy.running_gear.motor_power()==gear.motor_power());
    for (int w=0;w<4;++w) CHECK(copy.running_gear.transmission(w)==gear.transmission(w));
    CHECK(copy.st.history[0].disc==650);
    live::Reader short_record(std::string_view(worn.bytes).substr(0,worn.bytes.size()-1));
    CHECK_THROWS(live::car_fields(short_record,copy));
    live::Reader previous(detailed.bytes);
    live::car_fields(previous,copy);
    previous.end();
    CHECK(copy.running_gear.motor_power()==1);
    CHECK(copy.running_gear.transmission(2)==1);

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
