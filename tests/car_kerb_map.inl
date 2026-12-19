// Included by test_car_hits.cpp. Move the obstacle through a whole
// physics tick to catch hits that depend on the sampling phase.
namespace kerb_map {
struct Run {
    float jump=0,vertical=0,ratio=0,load=0,lead=0,exit=0,bend=0,opposite=0;
    int resets=0,trips=0;
    bool finite=true;
};
Run drive(const Built& m,float rise,float speed,float phase,bool reverse=false,float psi=0,bool trace=false) {
    Scene world;
    cage_car::Car car;
    car.init(m.p,glm::rotate(glm::mat4(1),glm::radians(reverse ? 90.f:-90.f),glm::vec3(0,1,0)));
    if (psi>0) {
        TrackSetup tune;
        tune.active=true;
        tune.psi=psi;
        car.track_setup(tune,0);
    }
    for (int i=0;i<70;++i) car.step(kDt,world);
    car.start_motion(glm::vec3(speed,0,0),0);
    const int first=reverse ? 2:0;
    const auto& w=car.wheel(first);
    const float energy=car.energy(),base=w.len,staticLoad=std::max(1.f,w.load);
    world.step_x=w.xf[3].x+m.p.d.wheel_radius+(4.f+phase)*kDt*speed;
    world.step_h=rise;
    Run r;
    for (int i=0;i<125;++i) {
        const float was=w.len;
        const float ahead=world.step_x-w.xf[3].x;
        car.step(kDt,world);
        if (!car.finite()) { r.finite=false; break; }
        r.jump=std::max(r.jump,std::abs(w.len-was));
        if (ahead>0 && w.xf[3].x<world.step_x && w.len<base-.004f)
            r.lead=std::max(r.lead,world.step_x-w.xf[3].x);
        r.vertical=std::max(r.vertical,std::abs(car.velocity().y));
        r.ratio=std::max(r.ratio,car.energy()/energy);
        r.load=std::max(r.load,w.load/staticLoad);
        if (trace) {
            const auto& back=car.wheel(first^2);
            std::printf("[kerbtick] %d x %.3f %.3f E %.5f v %.3f %.3f y %.4f F %.2f %.2f len %.3f %.3f spin %.2f %.2f hits %zu\n",
                i,w.xf[3].x-world.step_x,back.xf[3].x-world.step_x,car.energy()/energy,
                car.velocity().x,car.velocity().y,car.com().y,
                w.load/staticLoad,back.load/staticLoad,w.len,back.len,w.spin,back.spin,car.hits().size());
        }
        if (car.com().x<world.step_x) {
            r.bend=std::max(r.bend,car.corner(first).severity);
            r.opposite=std::max(r.opposite,car.corner(first^2).severity);
        }
    }
    r.trips=car.trips();
    r.exit=car.velocity().x;
    r.resets=car.resets();
    return r;
}
}

TEST_CASE("The wheel follows a ledge but ignores a smooth change of gradient", "[kerbroll][car_drive]") {
    using cage_car::Kerb;
    const glm::vec3 origin(0),up(0,1,0),ahead(0,0,-1);
    auto query=[&](auto height) {
        return Kerb::find(origin,up,ahead,.36f,.20f,
            [&](glm::vec3 p,glm::vec3,float,float& t,glm::vec3& n) {
                t=p.y-height(-p.z);
                n=up;
                return true;
            });
    };
    CHECK(query([](float){return 0.f;}).height==0);
    CHECK(query([](float x){return .26f*x;}).height==0);
    CHECK(query([](float x){return x>.18f ? .4f:0.f;}).height==0);
    const auto lip=query([](float x){return x>.18f ? .12f:0.f;});
    CHECK(lip.height==Catch::Approx(.12f).margin(.001));
    CHECK(lip.at(-ahead,.36f).lift==0);
    CHECK(lip.at(ahead,.36f).lift==lip.height);
    for (float direction:{1.f,-1.f}) {
        float climb=0;
        const int steps=12;
        const float dx=.6f/steps*direction;
        for (int j=0;j<steps;++j) {
            const auto x=(-.3f*direction+j*dx)*ahead;
            const auto patch=lip.roll(x,.36f,dx);
            climb+=patch.slope*dx;
        }
        CHECK(climb==Catch::Approx(direction*lip.height).margin(.0001));
    }
    CHECK(lip.pinch(.36f,1.f,4.f)==0);
    CHECK(lip.pinch(.36f,.84f,20.f)>lip.pinch(.36f,1.f,20.f));
}

TEST_CASE("The rolling contact loads the leading axle in either direction", "[kerbroll][car_drive]") {
    for (const auto& spec:tuned_fleet()) {
        const auto m=build(spec.dir,0,&spec);
        REQUIRE(m.real);
        if (std::string_view(spec.dir)=="roller") {
            for (float phase:{0.f,.25f,.50f,.75f}) {
                CAPTURE(phase);
                const auto up=kerb_map::drive(m,.18f,14,phase);
                const auto down=kerb_map::drive(m,-.12f,5,phase);
                CHECK(up.finite);
                CHECK(down.finite);
                CHECK(up.ratio<1.005f);
                CHECK(down.ratio<1.005f);
            }
        }
        for (bool reverse:{false,true}) {
            CAPTURE(spec.dir,reverse);
            const auto r=kerb_map::drive(m,.12f,5,.25f,reverse);
            CHECK(r.finite);
            CHECK(r.resets==0);
            CHECK(r.trips==0);
            CHECK(r.lead>.08f);
            CHECK(r.jump<.075f);
            CHECK(r.ratio<1.02f);
            CHECK(r.exit>0);
            CHECK(r.bend==0);
            CHECK(r.opposite==0);
            if (std::string_view(spec.dir)!="hatchback") continue;
            for (float phase:{0.f,.25f,.50f,.75f}) {
                CAPTURE(phase);
                const auto hit=kerb_map::drive(m,.18f,36,phase,reverse);
                CHECK(hit.finite);
                CHECK(hit.ratio<1.01f);
                CHECK(hit.trips==0);
                CHECK(hit.bend>.3f);
                CHECK(hit.opposite==0);
            }
        }
    }
}

TEST_CASE("Kerb crossings at four sampling phases for each fleet suspension", "[.kerbmap]") {
    const bool reverse=std::getenv("VIBE_KERB_REVERSE")!=nullptr;
    const char* trace=std::getenv("VIBE_KERB_TRACE");
    float psi=0;
    if (const char* q=std::getenv("VIBE_KERB_PSI")) {
        REQUIRE(std::sscanf(q,"%f",&psi)==1);
        REQUIRE(psi>=25);
        REQUIRE(psi<=34);
    }
    std::printf("Kerb sweep, reverse %d, setup pressure %.1f (0 for default)\n",int(reverse),psi);
    for (const auto& spec:tuned_fleet()) for (int tyre:{0,1}) {
        if (trace && std::string_view(spec.dir)!=trace) continue;
        const auto m=build(spec.dir,tyre,&spec);
        REQUIRE(m.real);
        for (float speed:{5.f,14.f,25.f,36.f}) for (float rise:{.06f,.12f,.18f,-.12f})
            for (int shift=0;shift<4;++shift) {
                CAPTURE(spec.dir,tyre,speed,rise,shift);
                const auto r=kerb_map::drive(m,rise,speed,.25f*shift,reverse,psi,trace!=nullptr);
                std::printf("[kerbmap] %s %d %.0f %.2f %d %.4f %.4f %.4f %.3f %.4f %.3f %.4f %.4f %d %d %d\n",
                    spec.dir,tyre,speed,rise,shift,r.jump,r.vertical,r.ratio,r.load,r.lead,r.exit,
                    r.bend,r.opposite,r.trips,r.resets,int(r.finite));
                CHECK(r.finite);
                CHECK(r.resets==0);
            }
        std::fflush(stdout);
    }
}
