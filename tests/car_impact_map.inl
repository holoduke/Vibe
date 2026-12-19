// Included by test_car_hits.cpp with the production body loader and road.
// The long sweep is opt-in. The output is one line per ordered pair so a
// partial sweep is useful and one combination can be reproduced directly.
namespace impact_map {
struct Shape {
    float cabin=0,base=0;
    void sample(const cage_car::Car& car,const Built& body) {
        cabin=std::max(cabin,car_measure::measure(body.p.nodes,car.nodes(),body.p.d.structure).cabin);
        for (int w=0;w<2;++w) {
            const auto v=glm::vec3(car.wheel(w+2).xf[3]-car.wheel(w).xf[3]);
            base=std::max(base,std::abs(body.wheelbase-glm::dot(v,car.rotation()[2])));
        }
    }
};

struct Trial {
    int yaw;
    float offset;
};
constexpr Trial trials[]={
    {90,0},{135,.7f},{30,-.7f},{180,.7f},{0,0},{120,0},
    {60,0},{0,.8f},{180,0},{90,-.9f},{150,-.7f},{45,.7f},
    {105,-.9f},{75,.9f},{15,.75f},{165,-.75f},{0,-.8f},{180,-.7f}
};
constexpr float speeds[]={24,36,14};

struct Result {
    float depth=0,correction=0,peak=0,up=1,lift=0,impulse=0;
    float dvA=0,dvB=0;
    int resets=0;
    bool finite=true;
    Shape a,b;
};
Result drive(const Built& A,const Built& B,Trial t,float speed,float pace=0) {
    Scene road;
    cage_car::Car a,b;
    const auto turn=glm::rotate(glm::mat4(1),glm::radians(float(t.yaw)),glm::vec3(0,1,0));
    float reach=0;
    for (auto v:B.p.nodes) reach=std::max(reach,(turn*glm::vec4(v,1)).z);
    auto p=glm::vec3(t.offset,0,reach-A.lo.z+.65f);
    const glm::vec3 va(0,0,-speed);
    const auto vb=glm::vec3(turn*glm::vec4(0,0,-pace,0));
    if (pace>0) {
        // Aim at the same offset where the undeformed cars first meet.
        // Aiming at the current position misses a moving target, especially
        // when a long vehicle is crossing the lane. Find the first overlap
        // along z on the four ground-plane body axes and back up both paths.
        for (auto axis:{glm::vec3(0,0,1),glm::vec3(turn[0]),glm::vec3(turn[2])}) {
            if (std::abs(axis.z)<.001f) continue;
            if (axis.z<0) axis=-axis;
            float front=1.e6f,end=-1.e6f;
            for (auto v:A.p.nodes) front=std::min(front,glm::dot(v,axis));
            for (auto v:B.p.nodes) end=std::max(end,glm::dot(glm::vec3(turn*glm::vec4(v,1)),axis));
            p.z=std::min(p.z,(end-front-p.x*axis.x)/axis.z);
        }
        p+=.16f*(vb-va);
    }
    a.init(A.p,glm::translate(glm::mat4(1),p));
    b.init(B.p,turn);
    for (int i=0;i<60;++i) { a.step(kDt,road); b.step(kDt,road); }
    a.start_motion(va,0);
    b.start_motion(vb,0);
    const float energy=a.energy()+b.energy(),yA=a.com().y,yB=b.com().y;
    Result r;
    int first=-1;
    const bool trace=std::getenv("VIBE_IMPACT_TRACE")!=nullptr;
    // Measure for 1.5 s after contact, including the first 100 ms of
    // velocity change. A long vehicle across the road needs extra run-up.
    for (int tick=0;tick<(first<0 ? 240:first+180);++tick) {
        const auto s=a.step_pair(kDt,road,b,road);
        const float e=a.energy()+b.energy();
        if (!a.finite() || !b.finite() || !std::isfinite(e)) { r.finite=false; break; }
        r.peak=std::max(r.peak,e/energy);
        r.depth=std::max(r.depth,s.penetration);
        r.correction+=s.correction;
        r.impulse+=s.impulse;
        if (first<0 && s.impulse>0) first=tick;
        if (first<0) continue;
        r.up=std::min({r.up,a.rotation()[1].y,b.rotation()[1].y});
        r.lift=std::max({r.lift,a.com().y-yA,b.com().y-yB});
        if (tick-first==11) {
            r.dvA=glm::distance(va,a.velocity());
            r.dvB=glm::distance(b.velocity(),vb);
        }
        r.a.sample(a,A);
        r.b.sample(b,B);
        if (trace && (s.contacts || s.penetration>0)) {
            std::printf("[bend] %d",tick-first);
            for (int w=0;w<4;++w)
                std::printf(" %.3f/%.3f",a.corner(w).severity,b.corner(w).severity);
            std::printf("\n");
            std::printf("[touch] %d depth %.4f gap %.4f impulse %.0f normal %.2f %.2f %.2f align %.2f up %.3f %.3f va %.1f %.1f vb %.1f %.1f\n",
                tick-first,s.penetration,s.correction,s.impulse,s.normal.x,s.normal.y,s.normal.z,
                glm::dot(a.rotation()[2],b.rotation()[2]),a.rotation()[1].y,b.rotation()[1].y,
                a.velocity().x,a.velocity().z,b.velocity().x,b.velocity().z);
        }
    }
    r.resets=a.resets()+b.resets();
    return r;
}

Built model(const std::vector<Kind>& fleet,std::string_view name,int tyre) {
    const auto it=std::find_if(fleet.begin(),fleet.end(),[&](const auto& k){return k.dir==name;});
    REQUIRE(it!=fleet.end());
    const auto body=build(it->dir,tyre,&*it);
    REQUIRE(body.real);
    return body;
}
}

TEST_CASE("A rolling chassis stays in contact on a second crossing", "[softpair][tilted]") {
    using namespace impact_map;
    const auto fleet=tuned_fleet();
    struct Pair { const char *a,*b; int trial; int speed=24; };
    const Pair cases[]{
        {"refueller","roller",2},{"refueller","truck",2},{"roller","crashtender",2},
        {"crashtender","truck",2},{"van","tipper",0},{"roller","towtruck",6},
        {"roller","refueller",6},{"refueller","tipper",2},
        {"apex8","ambulance",14},{"pickup","apex8",15},{"van","apex8",15},
        {"hatchback","roller",1,36},{"apex8","bus",9,36},{"apex8","tipper",0,36},
        {"hatchback","roadster",10,36},{"roadster","jeep",10,36},{"jeep","muscle",2,36}
    };
    for (auto p:cases) for (int tyre:{0,1}) {
        CAPTURE(p.a,p.b,p.trial,p.speed,tyre);
        const auto r=drive(model(fleet,p.a,tyre),model(fleet,p.b,tyre),trials[p.trial],float(p.speed));
        std::printf("[tilt] %s %s %.5f m %.5f energy %.3f up\n",p.a,p.b,r.depth,r.peak,r.up);
        REQUIRE(r.finite);
        CHECK(r.resets==0);
        CHECK(r.impulse>2000);
        CHECK(r.peak<1.01f);
        CHECK(r.depth<(p.speed==24 ? .09f:.115f));
        CHECK(r.correction<.3f);
    }
    // The tipper's upper corner catches the roller again as it falls
    // on its side. A ray shifted off that vertex missed four ticks and
    // forced the shells apart by more than 20 cm without an impulse.
    const auto tipped=drive(model(fleet,"roller",1),model(fleet,"tipper",1),{180,-.70f},36.f,9.f);
    CHECK(tipped.finite);
    CHECK(tipped.resets==0);
    CHECK(tipped.up<.50f);
    CHECK(tipped.depth<.09f);
    CHECK(tipped.correction<.16f);
    CHECK(tipped.peak<1.01f);

    // As the roller comes upright the two headings are still changing.
    // A projected end guard used to appear 154 mm inside the other car
    // after a gap as the tilted corners passed each other.
    const auto rebound=drive(model(fleet,"refueller",0),model(fleet,"roller",0),{120,0},36.f);
    CHECK(rebound.finite);
    CHECK(rebound.resets==0);
    CHECK(rebound.up<.85f);
    CHECK(rebound.dvB>15.f);
    CHECK(rebound.depth<.09f);
    CHECK(rebound.peak<1.01f);
}

TEST_CASE("A folded side keeps its separating plane between angular samples", "[softpair][outline]") {
    // Two long sides only 8 mm apart. A 5 degree grid sees overlap on
    // every axis. Upper and lower rows project onto the same corners.
    const glm::vec3 u(1,0,0),v=glm::normalize(glm::vec3(0,.15f,1));
    const auto up=glm::cross(u,v);
    const auto side=glm::normalize(v-.061f*u);
    const auto along=glm::normalize(u+.061f*v);
    glm::vec3 points[32];
    for (int i=0;i<32;++i) {
        const float reach=(i<4 || i>=28) ? 1.f:.89f;
        points[i]=along*(1.5f*(i/4)-5.25f)+side*((i&1) ? reach:-reach)+up*float(i&2);
    }
    const auto shift=2.008f*side;
    auto overlaps=[&](glm::vec3 axis) {
        CHECK(glm::length(axis)==Catch::Approx(1.f).margin(1.e-5));
        float lo=1.e6f,hi=-1.e6f;
        for (auto p:points) {
            lo=std::min(lo,glm::dot(p,axis));
            hi=std::max(hi,glm::dot(p,axis));
        }
        return hi-lo>=std::abs(glm::dot(shift,axis));
    };
    for (int i=0;i<180;i+=5) {
        const float t=glm::radians(float(i));
        CHECK(overlaps(u*std::cos(t)+v*std::sin(t)));
    }
    CHECK_FALSE(car_edge::outline_axes(points,32,u,v,overlaps));
    std::reverse(std::begin(points),std::end(points));
    CHECK_FALSE(car_edge::outline_axes(points,32,u,v,overlaps));
}

TEST_CASE("A glancing blow stays on the loaded rails through rebound", "[softpair][outline]") {
    using namespace impact_map;
    struct Hit {
        const char *a,*b;
        Trial approach;
        int tyre;
        float speed,target,maxDepth,maxCorrection;
    };
    const Hit cases[]{
        {"apex8","muscle",{165,-.75f},1,14,9,.060f,.04f},
        {"apex8","estate",{165,-.75f},1,14,9,.065f,.05f},
        {"ambulance","comet27",{165,-.75f},0,24,9,.075f,.10f},
        {"towtruck","refueller",{135,.70f},1,14,9,.060f,.13f},
        {"muscle","refueller",{120,0},0,36,0,.065f,.18f},
        {"refueller","estate",{0,.80f},0,36,0,.065f,.19f},
        {"pickup","apex8",{60,0},1,36,0,.075f,.22f},
        {"bus","apex8",{90,-.90f},0,36,9,.085f,.48f},
        {"refueller","apex8",{90,0},0,36,0,.085f,.40f},
        {"roller","apex8",{90,-.90f},0,36,0,.085f,.42f}
    };
    const auto fleet=tuned_fleet();
    for (const auto& c:cases) {
        const auto a=model(fleet,c.a,c.tyre),b=model(fleet,c.b,c.tyre);
        // The original failures sat on grid headings. Also approach
        // from either side of each heading, between the sampled axes.
        for (int delta:{0,-2,2}) {
            const Trial t{c.approach.yaw+delta,c.approach.offset};
            CAPTURE(c.a,c.b,t.yaw,t.offset,c.tyre,c.speed,c.target);
            const auto r=drive(a,b,t,c.speed,c.target);
            REQUIRE(r.finite);
            CHECK(r.resets==0);
            CHECK(r.impulse>5000);
            CHECK(r.peak<1.01f);
            CHECK(r.dvA>1.f);
            CHECK(r.dvB>1.f);
            CHECK(r.depth<(delta==0 ? c.maxDepth:.090f));
            if (delta==0) CHECK(r.correction<c.maxCorrection);
        }
    }
}

TEST_CASE("Impact map of fleet crossings, offsets and mass ratios", "[.impactmap]") {
    using namespace impact_map;
    int begin=0,count=1,onlyA=-1,onlyB=-1,tyre=1;
    if (const char* q=std::getenv("VIBE_IMPACT_TYRE"))
        REQUIRE(std::sscanf(q,"%d",&tyre)==1);
    REQUIRE(tyre>=0);
    REQUIRE(tyre<=1);
    float pace=0;
    if (const char* q=std::getenv("VIBE_IMPACT_PACE"))
        REQUIRE(std::sscanf(q,"%f",&pace)==1);
    REQUIRE(pace>=0);
    if (const char* q=std::getenv("VIBE_IMPACT_RANGE"))
        REQUIRE(std::sscanf(q,"%d,%d",&begin,&count)==2);
    if (const char* q=std::getenv("VIBE_IMPACT_PAIR"))
        REQUIRE(std::sscanf(q,"%d,%d",&onlyA,&onlyB)==2);
    REQUIRE(begin>=0);
    REQUIRE(count>0);
    REQUIRE(count<=int(std::size(speeds)*std::size(trials))-begin);
    const auto fleet=tuned_fleet();
    std::vector<Built> bodies[2];
    auto run=[&](int mode,int i,int j,float target,int compound) {
        CAPTURE(mode,i,j,compound,target);
        REQUIRE(mode>=0);
        REQUIRE(mode<int(std::size(speeds)*std::size(trials)));
        const auto trial=trials[mode%std::size(trials)];
        const float speed=speeds[mode/std::size(trials)];
        REQUIRE(target>=0);
        REQUIRE(target<speed);
        REQUIRE(compound>=0);
        REQUIRE(compound<=1);
        auto& models=bodies[compound];
        if (models.empty()) for (auto& k:fleet) {
            models.push_back(build(k.dir,compound,&k));
            REQUIRE(models.back().real);
            REQUIRE(models.back().p.nodes.size()==32);
        }
        CAPTURE(fleet[i].dir,fleet[j].dir);
        const auto r=drive(models[i],models[j],trial,speed,target);
        std::printf("[impact] %d %d %d %s %s %.0f %d %.2f %.5f %.5f %.5f %.4f %.4f %.1f %.3f %.3f %.4f %.4f %.4f %.4f %d %d %.3f %d\n",
            mode,i,j,fleet[i].dir,fleet[j].dir,speed,trial.yaw,trial.offset,
            r.depth,r.correction,r.peak,r.up,r.lift,r.impulse,r.dvA,r.dvB,
            r.a.cabin,r.b.cabin,r.a.base,r.b.base,r.resets,int(r.finite),target,compound);
        CHECK(r.finite);
        CHECK(r.resets==0);
        CHECK(r.impulse>0);
    };
    // A selection of prior output rows can mix both tyres and target speeds.
    // Verify the vehicle names and approach so a changed fleet or trial order
    // cannot quietly replay a different crash.
    if (const char* path=std::getenv("VIBE_IMPACT_REPLAY")) {
        std::ifstream log(path,std::ios::binary);
        REQUIRE(log.is_open());
        // Windows PowerShell redirects stdout as UTF-16LE. The impact
        // records use only ASCII characters, even in a wide log.
        const bool wide=log.peek()==0xff;
        int replayed=0;
        std::string line;
        while (std::getline(log,line)) {
            if (wide) {
                line.erase(std::remove(line.begin(),line.end(),'\0'),line.end());
                if (line.rfind("\xff\xfe",0)==0) line.erase(0,2);
            } else if (line.rfind("\xef\xbb\xbf",0)==0) line.erase(0,3);
            if (line.rfind("[impact] ",0)!=0) continue;
            CAPTURE(line);
            std::istringstream row(line);
            std::string tag,a,b;
            int mode,i,j,yaw,compound;
            float speed,offset,target;
            row>>tag>>mode>>i>>j>>a>>b>>speed>>yaw>>offset;
            // The fourteen measurements belong to the previous run.
            float metric;
            for (int k=0;k<14;++k) row>>metric;
            row>>target>>compound;
            REQUIRE(!row.fail());
            REQUIRE((row>>std::ws).eof());
            REQUIRE(size_t(i)<fleet.size());
            REQUIRE(size_t(j)<fleet.size());
            REQUIRE(a==fleet[i].dir);
            REQUIRE(b==fleet[j].dir);
            REQUIRE(size_t(mode)<std::size(speeds)*std::size(trials));
            REQUIRE(speed==speeds[mode/std::size(trials)]);
            REQUIRE(yaw==trials[mode%std::size(trials)].yaw);
            REQUIRE(offset==trials[mode%std::size(trials)].offset);
            run(mode,i,j,target,compound);
            ++replayed;
        }
        REQUIRE(log.eof());
        REQUIRE(replayed>0);
        return;
    }
    REQUIRE(onlyA>=-1);
    REQUIRE(onlyB>=-1);
    REQUIRE(onlyA<int(fleet.size()));
    REQUIRE(onlyB<int(fleet.size()));
    for (int mode=begin;mode<begin+count;++mode) {
        for (int i=0;i<int(fleet.size());++i) if (onlyA<0 || onlyA==i) {
            for (int j=0;j<int(fleet.size());++j) if (onlyB<0 || onlyB==j)
                run(mode,i,j,pace,tyre);
            std::fflush(stdout);
        }
    }
}
