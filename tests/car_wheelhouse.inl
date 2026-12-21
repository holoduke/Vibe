// Use the full wall contact path so a front or rear impact can
// close both edges of an opening without ever hitting a hub directly.
namespace wheelhouse_map {
struct Run {
    float closure[4]{},bend[4]{},lowPressure[4]{1,1,1,1};
    float energy=0;
    int resets=0;
    bool finite=true;
};
void launch(cage_car::Car& car,Scene& wall,const Built& m,float speed,float angle,bool rear) {
    wall.wall=false;
    car.init(m.p,glm::mat4(1));
    for (int i=0;i<60;++i) car.step(kDt,wall);
    wall.wall=true;
    wall.wall_p.z=rear ? m.hi.z+1.5f:m.lo.z-1.5f;
    const float sign=rear ? -1.f:1.f;
    wall.wall_n={std::sin(glm::radians(angle)),0,sign*std::cos(glm::radians(angle))};
    car.start_motion(glm::vec3(0,0,-sign*speed),0);
}
Run drive(const Built& m,float speed,float angle,bool rear) {
    Scene wall;
    cage_car::Car car;
    launch(car,wall,m,speed,angle,rear);
    cage_car::Wheelhouse arch[4];
    for (int w=0;w<4;++w) arch[w].bind(m.p.nodes,8,m.p.d.wheel_pos[w],m.p.d.wheel_radius);
    const float initial=car.energy();
    Run r;
    for (int step=0;step<180;++step) {
        car.step(kDt,wall);
        if (!car.finite()) { r.finite=false; break; }
        r.energy=std::max(r.energy,car.energy()/initial);
        const auto nodes=car.nodes();
        for (int w=0;w<4;++w) {
            r.closure[w]=std::max(r.closure[w],arch[w].closure(nodes));
            r.bend[w]=std::max(r.bend[w],car.corner(w).severity);
            r.lowPressure[w]=std::min(r.lowPressure[w],car.corner(w).pressure);
        }
    }
    r.resets=car.resets();
    return r;
}

// The game consumes permanent deformation as it renders. A headless
// simulation should follow exactly the same trajectory without doing so.
struct ReplayCheck {
    int exports=0, firstDifference=-1;
    float divergence=0;
    bool stable=true, duplicate=false;
};
ReplayCheck replay(const Built& m,float speed,float angle,bool rear,int ticks,int period) {
    Scene wall;
    cage_car::Car a,b;
    for (auto* car:{&a,&b}) launch(*car,wall,m,speed,angle,rear);
    std::vector<glm::vec3> saved;
    std::vector<float> rest;
    ReplayCheck r;
    for (int i=0;i<ticks;++i) {
        if (i==180) wall.wall=false;
        for (auto* car:{&a,&b}) {
            if (i>=180) car->input(.5f,.2f*std::sin(i*.03f),0,0,.5f);
            car->step(kDt,wall);
        }
        if (i%period==0 && b.take_bent(saved,rest)) {
            ++r.exports;
            r.duplicate|=b.take_bent(saved,rest);
        }
        if (!a.finite() || !b.finite() || a.resets() || b.resets()) {
            r.stable=false;
            break;
        }
        if (r.firstDifference<0 && (a.com()!=b.com() || a.velocity()!=b.velocity() ||
                a.energy()!=b.energy() || a.nodes()!=b.nodes())) r.firstDifference=i;
        r.divergence=std::max(r.divergence,glm::distance(a.com(),b.com()));
    }
    return r;
}
}

TEST_CASE("Reading the dent for rendering cannot change the car's path", "[arch][shapeexport]") {
    for (const auto& model:tuned_fleet()) {
        if (std::string_view(model.dir)!="hatchback") continue;
        const auto m=build(model.dir,0,&model);
        REQUIRE(m.real);
        for (int period:{1,4}) {
            const auto r=wheelhouse_map::replay(m,34,24,false,360,period);
            CAPTURE(period,r.exports,r.divergence);
            CHECK(r.stable);
            CHECK(r.exports>0);
            CHECK_FALSE(r.duplicate);
            CHECK(r.firstDifference==-1);
        }
        return;
    }
    FAIL("No hatchback in the test fleet");
}

TEST_CASE("Saved dents and reused cars start without a pending damage export", "[arch][shapeexport]") {
    const auto m=build("hatchback");
    REQUIRE(m.real);
    Scene wall;
    cage_car::Car car;
    auto crash=[&] {
        wheelhouse_map::launch(car,wall,m,34,0,false);
        for (int i=0;i<80;++i) car.step(kDt,wall);
    };
    std::vector<glm::vec3> saved;
    std::vector<float> rest;
    crash();
    REQUIRE(car.take_bent(saved,rest));
    const auto original=saved;
    crash();
    car.set_shape(rest,saved);
    CHECK_FALSE(car.take_bent(saved,rest));
    CHECK(saved==original);
    CHECK(car.finite());
    CHECK(car.corner(0).severity>0);
    crash();
    car.init(m.p,glm::mat4(1));
    CHECK_FALSE(car.take_bent(saved,rest));
    CHECK(car.corner(0).severity==0);
    CHECK(car.arm_damage(0)==0);
}

TEST_CASE("A tyre history cannot repair a link crushed by the restored body", "[arch][handover]") {
    cage_car::Corner joint;
    joint.restore({0,0,.98f});
    REQUIRE(joint.lower==1.f);
    WheelHistory h;
    h.tread=76;
    h.pressure=.35f;
    h.rod=.8f;
    h.strut=.7f;
    h.failures=WheelHistory::burst;
    joint.seed(h);
    CHECK(joint.tread==76);
    CHECK(joint.pressure==.35f);
    CHECK(joint.lower==1.f);
    CHECK(joint.rod==.8f);
    CHECK(joint.damper>=.7f);
    CHECK(joint.failures==(WheelHistory::hose|WheelHistory::shaft|WheelHistory::burst));
    joint.replace_tyre(1.f);
    CHECK(joint.lower==1.f);
    CHECK(joint.failures==(WheelHistory::hose|WheelHistory::shaft));
}

namespace wheelhouse_map {
struct Rest {
    float rise=0,peak=0,slide=0,spin=0,end=0,ratio=0,downhill=0;
    float lateSpeed=0,lateSpin=0;
};
Rest park(const Built& m,float speed,float angle,bool rear,float grade=0.f,int ticks=360) {
    Scene road;
    cage_car::Car car;
    launch(car,road,m,speed,angle,rear);
    std::vector<glm::vec3> saved;
    std::vector<float> rest;
    for (int i=0;i<180;++i) {
        car.step(kDt,road);
        car.take_bent(saved,rest);
    }
    REQUIRE(car.finite());
    CHECK(car.resets()==0);
    PhysicsWorld::WheelFit fit[4]{};
    for (int w=0;w<4;++w) {
        fit[w].history=car.corner(w);
        fit[w].hub_bend=car.corner(w).bend;
        fit[w].arm_peak=car.arm_damage(w);
    }
    cage_car::Car parked;
    road.wall=false;
    auto pose=glm::mat4(1);
    if (grade!=0) {
        road.step_x=-40.f;
        road.step_w=80.f;
        road.step_h=road.step_w*grade;
        pose=glm::translate(pose,glm::vec3(0,road.height(0),0));
        pose=glm::rotate(pose,std::atan(grade),glm::vec3(0,0,1));
        pose=glm::rotate(pose,glm::radians(90.f),glm::vec3(0,1,0));
    }
    parked.init(m.p,pose);
    if (!saved.empty()) parked.set_shape(rest,saved);
    const float grip[4]={1,1,1,1},drag[4]{};
    parked.set_surface(grip,drag,fit);
    for (int w=0;w<4;++w) {
        CHECK(parked.corner(w).severity+.0001f>=car.corner(w).severity);
        CHECK(parked.corner(w).lower>=fit[w].history.lower);
        CHECK(parked.corner(w).upper>=fit[w].history.upper);
        CHECK(parked.corner(w).strut>=fit[w].history.strut);
    }
    Rest r;
    const auto initial=parked.com();
    const float energy=parked.energy();
    for (int i=0;i<ticks;++i) {
        parked.step(kDt,road);
        const auto pos=parked.com()-initial;
        if (i>=360) {
            r.lateSpeed=std::max(r.lateSpeed,glm::length(parked.velocity()));
            r.lateSpin=std::max(r.lateSpin,glm::length(parked.angular_velocity()));
        }
        r.slide=std::max(r.slide,glm::length(glm::vec2(pos.x,pos.z)));
        r.rise=std::max(r.rise,pos.y);
        r.peak=std::max(r.peak,glm::length(parked.velocity()));
        r.spin=std::max(r.spin,glm::length(parked.angular_velocity()));
        r.ratio=std::max(r.ratio,parked.energy()/energy);
    }
    r.end=glm::length(parked.velocity());
    r.downhill=initial.x-parked.com().x;
    CHECK(parked.finite());
    CHECK(parked.resets()==0);
    return r;
}
}

TEST_CASE("A damaged axle settles after a heavy hit","[wreckrest][damagedride]") {
    int count=0;
    for (const auto& model:tuned_fleet()) {
        const std::string_view name=model.dir;
        if (name!="pickup" && name!="roller" && name!="apex8") continue;
        for (int tyre:{0,1}) {
            auto m=build(model.dir,tyre,&model);
            REQUIRE(m.real);
            auto settle=[&](bool drum) {
                const auto r=wheelhouse_map::park(m,name=="pickup" ? 34.f:42.f,
                        name=="apex8" ? 24.f:0.f,name=="roller",0.f,960);
                CAPTURE(name,tyre,drum,r.lateSpeed,r.lateSpin,r.slide);
                std::printf("[wreckrest] %s tyre %d drum %d late peak %.5f m/s %.5f rad/s\n",
                            model.dir,tyre,int(drum),r.lateSpeed,r.lateSpin);
                CHECK(r.lateSpeed<.05f);
                CHECK(r.lateSpin<.05f);
                ++count;
            };
            settle(false);
            if (name=="roller") {
                // In addition to the fleet fixture, use the short strut
                // and half-drum inertia of the drivable road roller.
                auto& d=m.p.d;
                d.wheel_mass=400.f;
                d.wheel_width=.75f;
                d.suspension_rest=.06f;
                d.grip=.75f;
                settle(true);
            }
        }
    }
    REQUIRE(count==8);
}

TEST_CASE("Bent mounts do not drive a parked vehicle but gravity still can", "[arch][handover][foldedhub]") {
    for (const auto& model:tuned_fleet()) {
        if (std::string_view(model.dir)!="towtruck") continue;
        for (int tyre:{0,1}) {
            const auto m=build(model.dir,tyre,&model);
            REQUIRE(m.real);
            const auto flat=wheelhouse_map::park(m,10.f,0.f,false);
            const auto slope=wheelhouse_map::park(m,10.f,0.f,false,.08f);
            CAPTURE(tyre,flat.slide,flat.end,slope.downhill,slope.end);
            CHECK(flat.slide<.08f);
            CHECK(flat.end<.05f);
            CHECK(slope.downhill>1.f);
            CHECK(slope.end>.5f);
        }
        return;
    }
    FAIL("No tow truck in the test fleet");
}

TEST_CASE("A toppled drum support cannot propel a parked wreck", "[arch][handover]") {
    for (const auto& model:tuned_fleet()) {
        if (std::string_view(model.dir)!="roller") continue;
        for (int tyre:{0,1}) {
            const auto m=build(model.dir,tyre,&model);
            REQUIRE(m.real);
            for (float angle:{0.f,24.f,-24.f}) {
                CAPTURE(tyre,angle);
                const auto r=wheelhouse_map::park(m,42,angle,false);
                CAPTURE(r.peak,r.end,r.slide,r.ratio);
                CHECK(r.rise<.10f);
                CHECK(r.slide<2.5f);
                CHECK(r.ratio<1.10f);
            }
        }
        return;
    }
    FAIL("No roller in the test fleet");
}

TEST_CASE("Returning to a damaged car at rest across the fleet", "[.parkmap]") {
    for (const auto& model:tuned_fleet()) for (int tyre:{0,1}) {
        const auto m=build(model.dir,tyre,&model);
        REQUIRE(m.real);
        for (bool rear:{false,true}) for (float angle:{0.f,24.f,-24.f})
            for (float speed:{10.f,18.f,25.f,34.f,42.f}) {
                CAPTURE(model.dir,tyre,rear,angle,speed);
                const auto r=wheelhouse_map::park(m,speed,angle,rear);
                std::printf("[parkmap] %s %d %d %.0f %.0f %.5f %.5f %.5f %.5f %.5f %.5f\n",
                    model.dir,tyre,int(rear),angle,speed,r.rise,r.peak,r.slide,r.spin,r.end,r.ratio);
                CHECK(r.rise<.10f);
                CHECK(r.slide<2.5f);
            }
        std::fflush(stdout);
    }
}

TEST_CASE("Post-impact steering with different damage sampling rates across the fleet", "[.shapemap]") {
    for (const auto& model:tuned_fleet()) for (int tyre:{0,1}) {
        const auto m=build(model.dir,tyre,&model);
        REQUIRE(m.real);
        for (bool rear:{false,true}) for (float angle:{0.f,24.f,-24.f})
            for (float speed:{18.f,34.f}) for (int period:{1,4}) {
                CAPTURE(model.dir,tyre,rear,angle,speed,period);
                const auto r=wheelhouse_map::replay(m,speed,angle,rear,720,period);
                std::printf("[shapemap] %s %d %d %.0f %.0f %d %d %d %.6f\n",
                    model.dir,tyre,int(rear),angle,speed,period,r.exports,r.firstDifference,r.divergence);
                CHECK(r.stable);
                CHECK_FALSE(r.duplicate);
                CHECK(r.firstDifference==-1);
            }
        std::fflush(stdout);
    }
}

TEST_CASE("A wheel reacts across the two lips only while the arch is closing", "[wheelhouse][arch]") {
    std::array<glm::vec3,32> rest{};
    std::array<float,32> inv{};
    for (int i=0;i<32;++i) {
        rest[i]={i%2 ? .8f:-.8f,i%4<2 ? .15f:1.05f,(i/4-3)*.65f};
        inv[i]=1.f/(i+2);
    }
    cage_car::Wheelhouse opening;
    opening.bind(rest,8,{-.8f,.42f,0},.4f);
    REQUIRE(opening.radius>0);
    CHECK(opening.width==Catch::Approx(.92));
    auto turn=glm::rotate(glm::mat4(1),1.2f,glm::normalize(glm::vec3(3,-1,2)));
    auto x=rest;
    for (auto& p:x) p=glm::vec3(turn*glm::vec4(p,1))+glm::vec3(5,2,-3);
    CHECK(opening.closure(x)<.00001f);
    x=rest;
    for (auto& p:x) p.z*=.75f;
    const auto dent=x;
    CHECK(opening.closure(x)==Catch::Approx(.575).margin(.00001));
    WheelHistory flat;
    flat.pressure=0;
    CHECK(opening.solve(rest,x,inv,.02f,flat)==0);
    CHECK(opening.solve(dent,x,inv,.02f,{})==0);
    CHECK(x==dent);
    REQUIRE(opening.solve(rest,x,inv,.02f,{})>0);
    CHECK(opening.closure(x)<opening.closure(dent));
    glm::vec3 sum(0),moment(0);
    for (int i=0;i<32;++i) {
        const auto impulse=(x[i]-dent[i])/inv[i];
        sum+=impulse;
        moment+=glm::cross(dent[i],impulse);
        if (i%2) CHECK(x[i]==dent[i]);
    }
    CHECK(glm::length(sum)<.00001f);
    CHECK(glm::length(moment)<.00001f);

    cage_car::Corner joint;
    opening.trap(joint,1.f,true);
    const auto original=joint.bend;
    CHECK(original.z>.4f);
    opening.trap(joint,.6f,true);
    CHECK(joint.bend==original);
    opening.trap(joint,1.3f,false);
    CHECK(joint.bend.z>original.z);
}

TEST_CASE("A crushed wheel opening damages the loaded axle and preserves the far one", "[wheelhouse][arch]") {
    for (const auto& model:tuned_fleet()) {
        if (std::string_view(model.dir)!="hatchback") continue;
        const auto m=build(model.dir,0,&model);
        REQUIRE(m.real);
        for (bool rear:{false,true}) for (float angle:{24.f,-24.f}) {
            CAPTURE(rear,angle);
            const int near=(rear ? 2:0)+(angle<0 ? 1:0);
            const auto gentle=wheelhouse_map::drive(m,5,angle,rear);
            const auto hard=wheelhouse_map::drive(m,34,angle,rear);
            CHECK(gentle.finite);
            CHECK(hard.finite);
            CHECK(hard.energy<1.005f);
            CHECK(hard.resets==0);
            CHECK(hard.closure[near]>.7f);
            CHECK(hard.bend[near]>.2f);
            CHECK(hard.bend[near]>hard.bend[near^1]);
            CHECK(hard.bend[near^2]==0);
            CHECK(hard.bend[near^3]==0);
            CHECK(gentle.bend[near]==0);
        }
        return;
    }
    FAIL("No hatchback in the test fleet");
}

TEST_CASE("Wheel opening intrusion during frontal, rear and oblique wall hits", "[.archmap]") {
    for (const auto& model:tuned_fleet()) {
        const auto m=build(model.dir,0,&model);
        REQUIRE(m.real);
        for (bool rear:{false,true}) for (float angle:{0.f,24.f,-24.f})
            for (float speed:{5.f,10.f,18.f,25.f,34.f,42.f}) {
                CAPTURE(model.dir,rear,angle,speed);
                const auto r=wheelhouse_map::drive(m,speed,angle,rear);
                const int a=rear ? 2:0,b=rear ? 0:2;
                std::printf("[archmap] %s %d %.0f %.0f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.5f %d %d\n",
                    model.dir,int(rear),angle,speed,r.closure[a],r.closure[a+1],r.bend[a],r.bend[a+1],
                    r.lowPressure[a],r.lowPressure[a+1],std::max(r.closure[b],r.closure[b+1]),
                    std::max(r.bend[b],r.bend[b+1]),r.energy,r.resets,int(r.finite));
                CHECK(r.finite);
                CHECK(r.resets==0);
            }
        std::fflush(stdout);
    }
}
