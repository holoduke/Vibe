#include <catch2/catch_test_macros.hpp>
#include "engine/gannet_boats.h"
#include "../shaders/harbor_waves.glsl"

namespace {
using namespace vibe;
using namespace vibe::gannet;
const vec3 quay{3500,22.2f,830};
constexpr float dt=1.f/120.f;
constexpr float sea=19.9f;
auto calm=[](float,float) { return Surface{sea,{}}; };

TEST_CASE("Gannet moorings droop under gravity and resist extension at the bow and stern", "[gannet][boats]") {
    Fleet fleet(quay);
    for (auto& b:fleet.boats) for (auto& l:b.lines) {
        const auto eye=point(b.body,l.eye);
        const auto anchor=l.pile;
        const auto axis=glm::normalize(eye-anchor);
        const float span=glm::length(eye-anchor);
        REQUIRE(span<l.length);
        for (int j=0;j<240;++j) l.step(dt,eye,{},sea,{});
        CHECK(l.p[links/2].y < (eye.y-anchor.y)*.5f-.14f);
        CHECK(l.tension<100.f);
        const auto taut=anchor+axis*(l.length+.08f);
        const auto resisting=l.step(dt,taut,axis*.5f,sea,{});
        CHECK(glm::dot(resisting,axis)<-5000.f);
        CHECK(glm::length(glm::cross(resisting,glm::normalize(taut-anchor)))<.01f);
        auto returning=l.step(dt,taut,-axis,sea,{});
        CHECK(glm::length(returning)<glm::length(resisting));
        for (int j=0;j<240;++j) l.step(dt,eye,{},sea,{});
        CHECK(l.p[links/2].y < (eye.y-anchor.y)*.5f-.14f);
        CHECK(l.pile==anchor);
    }
}

TEST_CASE("Gannet boats settle at their painted waterline, ride a changing tide and unload", "[gannet][boats][physics]") {
    PhysicsWorld world;
    Fleet fleet(quay);
    const int count=world.body_count();
    auto settle=[&](float level) {
        for (int k=0;k<720;++k) {
            fleet.advance(world,dt,quay,true,[&](float,float){return Surface{level,{}};},{});
            world.step(dt);
        }
        REQUIRE(fleet.active);
        for (auto& b:fleet.boats) {
            CAPTURE(level,b.body[3].y,b.body[0].y,b.body[2].y);
            CHECK(std::abs(b.body[3].y-level)<.03f);
            CHECK(std::abs(b.body[0].y)<.01f);
            CHECK(std::abs(b.body[2].y)<.01f);
        }
    };
    settle(sea);
    CHECK(world.body_count()==count+2);
    settle(sea+.42f);
    settle(sea-.28f);
    fleet.advance(world,dt,quay+vec3(810,0,0),true,calm,{});
    CHECK_FALSE(fleet.active);
    CHECK(world.body_count()==count);
    fleet.advance(world,dt,quay,true,calm,{});
    REQUIRE(fleet.active);
    fleet.advance(world,dt,quay,false,calm,{});
    CHECK(world.body_count()==count);
}

TEST_CASE("A client corrects both hulls and ropes and ignores old harbour updates", "[transport][gannet][boats]") {
    PhysicsWorld world;
    Fleet fleet(quay);
    for (int i=0;i<120;++i) {
        fleet.advance(world,dt,quay,true,calm,{});
        world.step(dt);
    }
    REQUIRE(fleet.active);
    const auto at=fleet.capture(world,1000);
    REQUIRE(at.valid());
    auto next=at;
    for (auto& h:next.hulls) {
        h.pos.x+=.25f;
        h.rope[0][6].y+=.1f;
        h.rope[1][6].y-=.1f;
    }
    fleet.reconcile(world,next,1650,dt);
    for (int i=0;i<2;++i) {
        CHECK(fleet.boats[i].body[3].x==at.hulls[i].pos.x);
        CHECK(fleet.boats[i].lines[0].p[6].y==at.hulls[i].rope[0][6].y);
    }
    fleet.reconcile(world,next,1000,dt);
    for (int i=0;i<2;++i) {
        CHECK(fleet.boats[i].body[3].x>at.hulls[i].pos.x);
        CHECK(fleet.boats[i].body[3].x<next.hulls[i].pos.x);
        CHECK(fleet.boats[i].lines[0].p[6].y>at.hulls[i].rope[0][6].y);
        CHECK(fleet.boats[i].lines[1].p[6].y<at.hulls[i].rope[1][6].y);
    }
    fleet.release(world);
}

TEST_CASE("Gannet waves turn each boat, lines restrain drift and a passenger follows the deck", "[gannet][boats][physics]") {
    PhysicsWorld world;
    Fleet fleet(quay);
    float pitch[2]{},roll[2]{},drift[2]{},rise[2]{},load[2]{},maxGap=0,stretch=0;
    for (int k=0;k<1800;++k) {
        const float t=k*dt;
        auto swell=[&](float x,float z) {
            const float h=.24f*std::sin(.24f*(x-quay.x)+.33f*(z-quay.z)-1.9f*t);
            return Surface{sea+h,{.4f,z<quay.z?.48f:-.48f}};
        };
        fleet.advance(world,dt,quay,true,swell,{5,1});
        REQUIRE(fleet.active);
        for (int i=0;i<2;++i) {
            const auto& b=fleet.boats[i];
            const vec3 d=vec3(b.body[3])-quay-b.berth;
            pitch[i]=std::max(pitch[i],std::abs(b.body[0].y));
            roll[i]=std::max(roll[i],std::abs(b.body[2].y));
            drift[i]=std::max(drift[i],glm::length(vec2(d.x,d.z)));
            rise[i]=std::max(rise[i],std::abs(d.y));
            for (int j=0;j<2;++j) {
                const auto& l=b.lines[j];
                const vec3 eye=point(b.body,l.eye);
                load[i]=std::max(load[i],l.tension);
                stretch=std::max(stretch,glm::distance(l.pile,eye)/l.length-1.f);
                auto last=l.pile-quay;
                for (int n=0;n<links;++n) {
                    const auto m=fleet.rope((2*i+j)*links+n);
                    maxGap=std::max(maxGap,glm::distance(last,vec3(m[3])));
                    last=point(m,{0,segment,0});
                }
                maxGap=std::max(maxGap,glm::distance(last,eye-quay));
                maxGap=std::max(maxGap,glm::distance(last,point(fleet.hull(i),b.berth+l.eye)));
            }
        }
        if (k==1080) {
            auto& b=fleet.boats[0];
            const vec3 spot{4,1.35f,0},feet=point(b.previous,spot);
            platform::Pending ride;
            std::vector<collision::AABB> boxes;
            fleet.walk(boxes,feet+vec3(0,.95f,0),feet,true,ride);
            REQUIRE(ride.carry.on);
            CHECK(glm::distance(feet+ride.carry.move,point(b.body,spot))<.002f);
            const auto top=point(b.body,spot);
            bool stood=false;
            for (auto& q:boxes) if (top.x>q.min.x && top.x<q.max.x && top.z>q.min.z && top.z<q.max.z &&
                                    std::abs(top.y-q.max.y)<.01f) stood=true;
            CHECK(stood);
        }
        world.step(dt);
    }
    for (int i=0;i<2;++i) {
        CAPTURE(i,pitch[i],roll[i],rise[i],drift[i],load[i]);
        REQUIRE(pitch[i]>.01f);
        REQUIRE(roll[i]>.01f);
        CHECK(pitch[i]<.24f);
        CHECK(roll[i]<.34f);
        CHECK(rise[i]>.11f);
        CHECK(rise[i]<.65f);
        CHECK(drift[i]<2.f);
        CHECK(load[i]>2000.f);
    }
    CHECK(maxGap<.001f);
    CHECK(stretch<.18f);
    fleet.release(world);
}
TEST_CASE("Gannet fenders arrest an onshore current before either hull enters the pier", "[gannet][boats][physics]") {
    PhysicsWorld world;
    Fleet fleet(quay);
    auto inward=[](float,float z) { return Surface{sea,{0,z<quay.z?-.85f:.85f}}; };
    float closest[2]{10,10};
    for (int k=0;k<1800;++k) {
        fleet.advance(world,dt,quay,true,inward,{});
        for (int i=0;i<2;++i) {
            const auto& b=fleet.boats[i];
            for (vec3 f:{vec3(-5.3f,1.36f,2.01f),vec3(-2.3f,1.31f,2.24f),vec3(1.6f,1.39f,2.21f)}) {
                const vec3 rail=point(b.body,vec3(b.towardPier*f.x,f.y,b.towardPier*f.z)*b.scale);
                closest[i]=std::min(closest[i],b.towardPier*(b.lines[0].pile.z-rail.z));
            }
        }
        world.step(dt);
    }
    for (float gap:closest) {
        CAPTURE(gap);
        CHECK(gap>.08f);
        CHECK(gap<.46f);
    }
    fleet.release(world);
}
TEST_CASE("Shoreside breakwaters shelter both berths but leave the channel and open sea exposed", "[harbor][boats]") {
    using harbor::harborWaveScale;
    for (float z:{4483.15f,4525.15f}) {
        const float k=harborWaveScale({2263,z});
        CHECK(k>.08f);
        CHECK(k<.2f);
    }
    CHECK(harborWaveScale({2397,4460})>.95f);
    CHECK(harborWaveScale({2397,4500})<.25f);
    CHECK(harborWaveScale({2263,4560})==1.f);
    CHECK(harborWaveScale({2430,4460})==1.f);
    CHECK(harborWaveScale({quay.x,quay.z})==1.f);
    // The station river's mouth: level where the river's surface meets the sea's at any tide, the sea's own waves 200 m out
    // and along the coast, and no step anywhere.
    for (const glm::vec2 m : {glm::vec2{1465,-3090},glm::vec2{1500,-3112},glm::vec2{1440,-3060}}) CHECK(harborWaveScale(m)<.05f);
    CHECK(harborWaveScale({1760,-3180})==1.f);
    CHECK(harborWaveScale({1600,-2860})==1.f);
    CHECK(harborWaveScale({1720,560})==1.f);
    for (float a=-330.f;a<170.f;a+=1.f) for (float c=-225.f;c<225.f;c+=3.f) {
        const glm::vec2 p=glm::vec2{1560,-3130}+a*glm::vec2{.970f,-.243f}+c*glm::vec2{.243f,.970f};
        if (std::abs(harborWaveScale(p)-harborWaveScale(p+glm::vec2{1,0}))>=.03f) { CAPTURE(p.x,p.y); FAIL("A step in the bay's waves"); }
    }
}

TEST_CASE("Port Shoreside yachts ride local waves on their own lines and carry a walker", "[harbor][boats][physics]") {
    const vec3 port{2200.f,24.08f,4470.f};
    PhysicsWorld world;
    Fleet fleet(port,Port::Shoreside);
    const int count=world.body_count();
    float rise[2]{},roll[2]{},pitch[2]{},drift[2]{},separation=0.f,gap=0.f;
    for (int k=0;k<2400;++k) {
        const float t=k*dt;
        auto wave=[&](float x,float z) {
            const float h=.18f*std::sin(.22f*(x-port.x)+.23f*(z-port.z)-1.9f*t);
            return Surface{sea+h,{.15f,.12f}};
        };
        fleet.advance(world,dt,port,true,wave,{4,2});
        REQUIRE(fleet.active);
        for (int i=0;i<2;++i) {
            const auto& b=fleet.boats[i];
            const vec3 offset=vec3(b.body[3])-port-b.berth;
            rise[i]=std::max(rise[i],std::abs(offset.y));
            pitch[i]=std::max(pitch[i],std::abs(b.body[0].y));
            roll[i]=std::max(roll[i],std::abs(b.body[2].y));
            drift[i]=std::max(drift[i],glm::length(vec2(offset.x,offset.z)));
            for (int j=0;j<2;++j) {
                const auto& line=b.lines[j];
                const int first=(2*i+j)*links;
                const auto end=point(fleet.rope(first+links-1),{0,segment,0});
                gap=std::max(gap,glm::distance(vec3(fleet.rope(first)[3]),line.pile-port));
                gap=std::max(gap,glm::distance(end,point(fleet.hull(i),b.berth+line.eye)));
            }
        }
        separation=std::max(separation,std::abs(fleet.boats[0].body[3].y-fleet.boats[1].body[3].y));
        if (k==1080) {
            const auto& b=fleet.boats[0];
            const vec3 spot{-4.f,1.49f,0},feet=point(b.previous,spot);
            platform::Pending ride;
            std::vector<collision::AABB> boxes;
            fleet.walk(boxes,feet+vec3(0,.95f,0),feet,true,ride);
            REQUIRE(ride.carry.on);
            CHECK(glm::distance(feet+ride.carry.move,point(b.body,spot))<.002f);
        }
        world.step(dt);
    }
    for (int i=0;i<2;++i) {
        CAPTURE(i,rise[i],roll[i],pitch[i],drift[i]);
        CHECK(rise[i]>.08f);
        CHECK(rise[i]<.4f);
        CHECK(roll[i]>.01f);
        CHECK(roll[i]<.20f);
        CHECK(pitch[i]>.01f);
        CHECK(pitch[i]<.10f);
        CHECK(drift[i]<1.f);
    }
    CHECK(separation>.12f);
    CHECK(gap<.002f);
    fleet.advance(world,dt,quay,true,calm,{});
    CHECK_FALSE(fleet.active);
    CHECK(world.body_count()==count);
}
TEST_CASE("Distant berths retain swell without Jolt bodies and wake without a pose jump", "[gannet][harbor][boats][physics]") {
    PhysicsWorld world;
    const int initial=world.body_count();
    Fleet f({2200,24.08f,4470},Port::Shoreside);
    f.ship.emplace();
    int samples=0;
    auto wave=[&](float,float){ ++samples; return Surface{sea+.24f,{}}; };
    auto step=[&](vec3 at) { f.advance(world,dt,at,true,wave,{}); world.step(dt); };
    const vec3 dock=f.dock();
    for (int i=0;i<120;++i) step(dock+vec3(300,0,0));
    CHECK(samples==6*3);
    CHECK(f.active);
    CHECK_FALSE(f.simulated);
    CHECK(world.body_count()==initial);
    CHECK(f.ship->transform(f.base)[3].y>.10f);
    CHECK(f.boats[0].body[3].y>sea+.2f);
    step(dock+vec3(175,0,0));
    CHECK_FALSE(f.simulated);
    const auto at=f.ship->body;
    const auto yacht=f.boats[1].body;
    step(f.base+harbor::Ship::origin+vec3(0,0,-140));
    REQUIRE(f.simulated);
    CHECK(world.body_count()==initial+3);
    CHECK(glm::distance(vec3(at[3]),vec3(f.ship->body[3]))<.002f);
    CHECK(glm::distance(vec3(yacht[3]),vec3(f.boats[1].body[3]))<.002f);
    step(dock+vec3(175,0,0));
    CHECK(f.simulated);
    step(dock+vec3(210,0,0));
    CHECK_FALSE(f.simulated);
    CHECK(world.body_count()==initial);
    CHECK(f.ship->transform(f.base)[3].y>.10f);
    samples=0;
    step(dock+vec3(0,950,0));
    CHECK_FALSE(f.active);
    CHECK(f.ship->transform(f.base)==mat4(1));
    CHECK(samples==0);
    step(dock);
    CHECK(world.body_count()==initial+3);
    f.release(world);
    CHECK(world.body_count()==initial);
}

TEST_CASE("Marea rides long swell, filters chop and keeps the deck under the player", "[harbor][boats][physics]") {
    const vec3 port{2200.f,24.08f,4470.f};
    PhysicsWorld world;
    Fleet fleet(port,Port::Shoreside);
    fleet.ship.emplace();
    const int count=world.body_count();
    auto& ship=*fleet.ship;
    auto run=[&](float frequency,float level) {
        float rise=0,roll=0,pitch=0,drift=0;
        for (int k=0;k<2880;++k) {
            auto wave=[&](float x,float z) {
                const float phase=(x-port.x-51.f)*.05f+(z-port.z+46.f)*.035f-frequency*k*dt;
                return Surface{level+.2f*std::sin(phase),{.28f,-.21f}};
            };
            fleet.advance(world,dt,port,true,wave,{4,-2});
            REQUIRE(ship.id);
            world.step(dt);
            if (k<1200) continue;
            const auto displacement=vec3(ship.body[3])-port-harbor::Ship::origin;
            rise=std::max(rise,std::abs(displacement.y-(level-sea)));
            drift=std::max(drift,glm::length(vec2(displacement.x,displacement.z)));
            roll=std::max(roll,std::abs(ship.body[0].y));
            pitch=std::max(pitch,std::abs(ship.body[2].y));
            if (k==1550) {
                const vec3 local{-6.2f,2.2f,10.f};
                const vec3 feet=point(ship.previous,local);
                platform::Pending ride;
                std::vector<collision::AABB> boxes;
                fleet.walk(boxes,feet+vec3(0,.95f,0),feet,true,ride);
                REQUIRE(ride.carry.on);
                CHECK(glm::distance(feet+ride.carry.move,point(ship.body,local))<.002f);
                CHECK(glm::distance(point(ship.transform(port),harbor::Ship::origin+local)+port,
                                    point(ship.body,local))<.002f);
            }
        }
        CAPTURE(rise,roll,pitch,drift,frequency);
        CHECK(drift<.3f);
        CHECK(roll<.03f);
        CHECK(pitch<.02f);
        if (frequency<1.f) {
            CHECK(roll>.002f);
            CHECK(pitch>.002f);
        }
        return rise;
    };
    float swell=run(.7f,sea);
    float chop=run(4.f,sea+.23f);
    CHECK(swell>.1f);
    CHECK(swell<.28f);
    CHECK(chop<swell*.3f);
    CHECK(world.body_count()==count+3);
    fleet.release(world);
    CHECK(world.body_count()==count);
    CHECK(ship.id==0);
}

TEST_CASE("Marea keeps its gangway and lines pinned and releases cargo to the crane", "[harbor][boats]") {
    using harbor::Ship;
    const auto offset=glm::translate(mat4(1),vec3(.11f,.29f,-.17f));
    const auto ship=glm::translate(glm::rotate(glm::translate(offset,Ship::origin),.013f,vec3(0,0,1)),-Ship::origin);
    const auto check=[&](int part,vec3 eye,vec3 post) {
        const auto m=Ship::attachment(ship,part);
        CHECK(glm::distance(point(m,eye),point(ship,eye))<.001f);
        CHECK(glm::distance(point(m,post),post)<.001f);
    };
    check(Ship::gangway,{43.7f,2.32f,-31.5f},{38.8f,.1f,-31.5f});
    check(Ship::first_line,{43.05f,2.45f,-23.945f},{39.2f,.6f,-16});
    check(Ship::first_line+1,{43.05f,2.45f,-24.055f},{39.2f,.6f,-31});
    check(Ship::first_line+2,{43.05f,2.45f,-66.945f},{39.2f,.6f,-61});
    check(Ship::first_line+3,{43.05f,2.45f,-67.055f},{39.2f,.6f,-76});
    const vec3 hook{46.95f,10.48f,-43},anchor{46.95f,18,-43};
    for (int i=0;i<=120;++i) {
        auto pose=harbor_crane::pose(.5f*i);
        const auto load=Ship::transfer(ship,pose,false);
        const auto cable=Ship::transfer(ship,pose,true);
        CHECK(glm::distance(point(cable,hook),point(load,hook))<.001f);
        CHECK(glm::distance(point(cable,anchor),anchor+vec3(pose.travel,0,0))<.001f);
        if (pose.lift==0.f) CHECK(glm::distance(point(load,hook),point(ship,hook))<.001f);
        if (pose.travel!=0.f)
            CHECK(glm::distance(point(load,hook),hook+vec3(pose.travel,pose.lift,0))<.001f);
    }
}
} // namespace
