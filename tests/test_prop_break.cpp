// What breaks beside the road (src/engine/prop_break.h): a car's blow on a post (the speed it takes to snap one,
// the momentum and energy of the blow), shots (holes, a weakened post, a lamp put out), the swing on a post, and
// the session's memory of what broke - which streaming must not lose - and its form on the network.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>
#include <fstream>
#include <sstream>
#include <set>

#include "engine/prop_break.h"
#include "engine/prop_fracture.h"
#include "engine/structure_impact.h"
#include "engine/stop_damage.h"
#include "engine/vk_engine/stop_parts.h"

using namespace vibe;
using prop_break::Kind;
using prop_break::Phase;
using prop_break::Source;

TEST_CASE("A car leaves one mark per wall hit and a trail along a continuing scrape", "[break][structure]") {
    structure_impact::Trail trail;
    structure_impact::Mark mark;
    std::vector<PhysicsWorld::VehicleContact> hits(4);
    auto& c=hits[0];
    c.normal={0,0,-1};
    c.point={12,.65f,-7};
    c.fresh=true;
    c.material=ObstacleMaterial::Steel;
    c.closing=2.f;
    CHECK_FALSE(trail.sample(hits,1450,mark));
    c.closing=17.f;
    c.other_car=1;
    CHECK_FALSE(trail.sample(hits,1450,mark));
    c.other_car=0;
    c.normal={0,-1,0};
    CHECK_FALSE(trail.sample(hits,1450,mark));
    c.normal={0,0,-1};
    hits[1]=c;
    hits[1].closing=6.f;
    trail.tick(.016f,&hits);
    REQUIRE(trail.sample(hits,1450,mark));
    CHECK(mark.material==ObstacleMaterial::Steel);
    CHECK(mark.crush>.9f);
    CHECK(mark.normal.z>0.f);
    CHECK(glm::dot(mark.along,mark.normal)==Catch::Approx(0.f));
    CHECK_FALSE(trail.sample(hits,1450,mark));
    c.fresh=false;
    c.closing=0;
    c.slide=19.f;
    c.point.x+=.1f;
    CHECK_FALSE(trail.sample(hits,1450,mark));
    c.point.x+=1.f;
    REQUIRE(trail.sample(hits,1450,mark));
    CHECK(mark.centre.x==Catch::Approx(12.55f));
    CHECK(mark.crush==0.f);
    CHECK(glm::length(mark.along)>.55f);
    hits[1]={};
    trail.tick(.3f,&hits);
    c.point.x+=1.f;
    REQUIRE(trail.sample(hits,1450,mark));
    CHECK(mark.centre==c.point);
    c.point.x+=1.f;
    c.material=ObstacleMaterial::Timber;
    REQUIRE(trail.sample(hits,1450,mark));
    CHECK(mark.centre==c.point);
    CHECK(mark.material==ObstacleMaterial::Timber);
}

TEST_CASE("A moving car catches the tip of a fallen pole but clears a high roof", "[structure][break]") {
    using structure_impact::Sweep;
    const Sweep car{{0,.4f,0},{1,0,0},{0,0,1},1.f,2.f,.03f,1.52f,{0,0,1.5f}};
    glm::mat4 pose(1.f);
    auto sweep=car;
    const PhysStaticBox lamp{{4.3f,.11f,3.2f},{3.6f,.07f,.07f}};
    sweep.test(pose,lamp);
    REQUIRE(sweep.time<1.f);
    CHECK(sweep.time>.65f);
    CHECK(sweep.normal.z==Catch::Approx(1.f));
    CHECK(sweep.point.x==Catch::Approx(.7f));
    CHECK(sweep.point.z==Catch::Approx(2.f));
    sweep.test(pose,{{0,.25f,2.4f},{1,.1f,.1f}});
    CHECK(sweep.time<.25f);
    sweep=car;
    sweep.test(pose,{{0,2.2f,3.2f},{2.25f,.1f,1.2f}});
    CHECK(sweep.time>1.f);
    pose[3].x=.6f;
    sweep.test(pose,lamp);
    CHECK(sweep.time>1.f);
    pose[3].x=0;
    sweep.travel.z=-2.f;
    sweep.test(pose,lamp);
    CHECK(sweep.time>1.f);
    // A tilted box whose axis-aligned bounds cover the corner still misses.
    pose[0]={.707107f,0,-.707107f,0};
    pose[2]={.707107f,0,.707107f,0};
    pose[3]={2.2f,.3f,3.5f,1};
    sweep=car;
    sweep.test(pose,{{0,0,0},{2.f,.1f,.1f}});
    CHECK(sweep.time>1.f);
    pose[3].x=.72f;
    sweep.test(pose,{{0,0,0},{2.f,.1f,.1f}});
    CHECK(sweep.time<1.f);
    CHECK(sweep.normal.x>.6f);
}

TEST_CASE("A bent upright keeps its foot and carries its head with the folded metal", "[break][structure]") {
    using namespace prop_break;
    for (auto k:{Kind::StopPost,Kind::StopSign,Kind::AwningLeg,Kind::LightPole,
                 Kind::LampPost,Kind::SignPlate,Kind::SignBoard}) {
        auto fold=[&](float speed){return frame_fold(k,fracture(k,{}, {0,speed},0),{},{},0.f);};
        CHECK_FALSE(bool(fold(2.f)));
        const auto mild=fold(7.f), hard=fold(28.f);
        const glm::vec3 head(0,2,0);
        CHECK(hard({})==glm::vec3(0));
        CHECK(hard(head).z>mild(head).z);
        CHECK(hard(head).y<2.f);
        CHECK(hard(head).z==Catch::Approx(-fold(-28.f)(head).z));
        CHECK(glm::length(hard({0,hard.crease,0}))==Catch::Approx(hard.reach));
        game::LevelMesh mesh;
        mesh.verts={{{-.04f,0,0},{0,0,1},0,0},{{.04f,0,0},{0,0,1},1,0},
                    {{.04f,2,0},{0,0,1},1,1},{{-.04f,2,0},{0,0,1},0,1}};
        mesh.idx={0,1,2,0,2,3};
        mesh.bmin={-.04f,0,0}; mesh.bmax={.04f,2,0};
        hard.mesh(mesh);
        CHECK(mesh.idx.size()>6);
        std::vector<PhysStaticBox> boxes={{{0,1,0},{.04f,1,.04f}}};
        hard.boxes(boxes);
        REQUIRE(boxes.size()>1);
        CHECK(boxes.size()<=6);
        for (const auto& v:mesh.verts) {
            CHECK(glm::length(v.n)==Catch::Approx(1.f));
            bool inside=false;
            for (const auto& box:boxes)
                inside|=glm::all(glm::lessThanEqual(glm::abs(v.p-box.center),box.half_extents+glm::vec3(.001f)));
            CHECK(inside);
        }
    }
}

TEST_CASE("Fallen canopy and bench bend across the span and come to rest on their new bounds", "[break][structure]") {
    using namespace prop_break;
    for (auto k:{Kind::StopRoof,Kind::StopBench}) {
        const auto& mount=stop_damage::mounts[k==Kind::StopRoof ? stop_damage::Roof:stop_damage::Bench];
        const glm::vec3 h=mount.half, c(0,h.y,0);
        const auto f=fracture(k,h,{0,k==Kind::StopRoof ? .5f:20.f},0);
        const auto fold=frame_fold(k,f,c,h,0.f);
        CHECK(fold(c).y<c.y-.1f);
        CHECK(fold(c+glm::vec3(h.x,0,0)).y==Catch::Approx(c.y));
        std::vector<PhysStaticBox> boxes={{c,h}};
        fold.boxes(boxes);
        REQUIRE(boxes.size()==6);
        PhysicsWorld world;
        const PhysStaticBox floor{{0,-.5f,0},{12,.5f,12}};
        world.add_static_boxes(&floor,1);
        const auto id=world.add_debris_compound(boxes.data(),boxes.size(),{0,2.42f,0},
            {1,0,0,0},spec(k).mass,{.3f,-.35f,0},{0,0,-.5f});
        REQUIRE(id);
        for (int i=0;i<240;++i) world.step(1.f/60.f);
        glm::mat4 pose(1);
        REQUIRE(world.get_body_world_matrix(id,pose));
        float low=1e6f;
        for (const auto& b:boxes)
            low=std::min(low,(pose*glm::vec4(b.center,1)).y-
                glm::dot(glm::abs(glm::vec3(pose[0].y,pose[1].y,pose[2].y)),b.half_extents));
        CHECK(std::abs(low)<.06f);
        CHECK(glm::length(world.get_linear_velocity(id))<.2f);
    }
}

TEST_CASE("Flat pallets use their full depth for inertia and loose pieces carry only their share of mass", "[break]") {
    using namespace prop_break;
    const float spin=strike_spin(Kind::Pallet,11,.08f,.56f,.16f,1.2f);
    CHECK(std::abs(spin)<5.f);
    CHECK(spin==strike_spin(Kind::Pallet,11,.08f,.16f,.16f,1.2f));
    CHECK(std::abs(strike_spin(Kind::Pallet,60,.08f,.56f,.2f))<=24.f);
    const auto whole=car_knock(Kind::Pallet,1200,12);
    const auto piece=car_knock(Kind::Pallet,1200,12,.3f);
    CHECK(piece.car_v>whole.car_v);
    CHECK(piece.dent_speed<whole.dent_speed);
    CHECK(1200.f*(12.f-piece.car_v)==Catch::Approx(.3f*spec(Kind::Pallet).mass*piece.piece_v).margin(.002));
}

TEST_CASE("Hard blows split timber at the contact and preserve both faces of the painted board", "[break]") {
    using namespace prop_break;
    const glm::vec3 h(1,.5f,.08f);
    for (auto k:{Kind::Crate,Kind::Pallet,Kind::Hoarding,Kind::FencePanel,Kind::Pickets,Kind::CornerBoard}) {
        CHECK(fracture(k,h,{0,2},0).cut==0);
        CHECK(fracture(k,{.06f,.5f,.06f},{0,25},0).cut==0);
        CHECK(fracture(k,h,{0,18},-.3f).cut<.5f);
        CHECK(fracture(k,h,{0,18},.3f).cut>.5f);
    }
    game::LevelMesh mesh;
    mesh.verts={{{-1,0,0},{0,0,1},0,0},{{1,0,0},{0,0,1},1,0},
                {{1,1,0},{0,0,1},1,1},{{-1,1,0},{0,0,1},0,1}};
    mesh.idx={0,1,2,0,2,3};
    for (float cut:{.27f,.5f,.73f}) {
        float area=0;
        for (bool right:{false,true}) {
            const auto part=broken_half(mesh,2.f*cut-1.f,right);
            const auto b=timber_box({0,.5f,0},h,cut,right);
            CHECK(part.bmin.x==Catch::Approx(b.center.x-b.half_extents.x).margin(.00001));
            CHECK(part.bmax.x==Catch::Approx(b.center.x+b.half_extents.x).margin(.00001));
            for (const auto& v:part.verts) CHECK(v.u==Catch::Approx(.5f+.5f*v.p.x).margin(.00001));
            for (size_t i=0;i<part.idx.size();i+=3) {
                const auto p=part.verts[part.idx[i]].p;
                const auto a=glm::cross(part.verts[part.idx[i+1]].p-p,part.verts[part.idx[i+2]].p-p);
                CHECK(a.z>0.f);
                area+=.5f*a.z;
            }
        }
        CHECK(area==Catch::Approx(2.f));
    }
}

TEST_CASE("Roadside drums buckle on the struck face and a cone folds above its base", "[break]") {
    using namespace prop_break;
    const glm::vec3 h(.3f,.6f,.3f), c(0,.6f,0), front(0,.6f,-.3f), back(0,.6f,.3f);
    for (auto k:{Kind::Barrel,Kind::StopBin,Kind::Cone}) {
        const auto tap=fracture(k,h,{0,2},0), fast=fracture(k,h,{0,21},0);
        CHECK(tap.dent==0.f);
        CHECK(fast.dent==1.f);
        CHECK(fast.cut==0.f);
        CHECK(crush_prop(front,k,fast,c,h).z>front.z);
        if (k!=Kind::Cone) CHECK(crush_prop(back,k,fast,c,h)==back);
        else CHECK(crush_prop({},k,fast,c,h)==glm::vec3(0));
    }
}

TEST_CASE("Bus shelter components have stable IDs and match the rendered model", "[break]") {
    using namespace stop_damage;
    std::ifstream file("assets/bus/stop.mesh");
    REQUIRE(file.good());
    uint32_t found=0;
    int panes=0;
    for (std::string line;std::getline(file,line);) {
        if (line.rfind("mesh ",0)!=0) continue;
        std::istringstream input(line);
        std::string mesh,name;
        int n=0;
        REQUIRE(bool(input>>mesh>>name>>n));
        const auto sep=name.find("__");
        if (sep==std::string::npos) continue;
        Part p=named(name.substr(sep+2));
        REQUIRE(p!=Base);
        found|=bit(p);
        if (name.substr(0,sep)!="g_glass") continue;
        REQUIRE(n==4);
        ++panes;
        REQUIRE(mounts[p].kind==Kind::StopGlass);
        for (int i=0;i<3*n;++i) {
            REQUIRE(bool(std::getline(file,line)));
            std::istringstream vertex(line);
            glm::vec3 v;
            REQUIRE(bool(vertex>>v.x>>v.y>>v.z));
            const auto& a=mounts[p];
            v-=a.foot;
            if (a.side) v={-v.z,v.y,v.x};
            CHECK(std::abs(v.x)<=a.half.x+.001f);
            CHECK(std::abs(v.y-a.half.y)<=a.half.y+.001f);
            CHECK(std::abs(v.z)<=a.half.z);
        }
    }
    CHECK(panes==5);
    CHECK(found==bit(Count)-1u-bit(Base));
    for (unsigned i=1;i<Count;++i) {
        const auto key=id(7,Part(i));
        CHECK(index(key)==7);
        CHECK(part(key)==Part(i));
        CHECK(prop_break::source_of(key)==Source::Shelter);
        prop_break::Told t;
        float zero[3]{};
        REQUIRE(prop_break::unpack(key,zero,zero,2.f,t));
        CHECK(t.id==key);
    }
}

TEST_CASE("Shelter glazing fails locally and a second corner releases the canopy", "[break]") {
    using namespace stop_damage;
    prop_break::State glass,steel;
    CHECK(prop_break::shot(glass,Kind::StopGlass,false).falls);
    CHECK_FALSE(prop_break::shot(steel,Kind::StopPost,false).falls);
    CHECK(released(bit(PaneC))==0);
    CHECK(released(bit(FrontL))==bit(EndL));
    CHECK(released(bit(RearR))==(bit(EndR)|bit(Map)|bit(PaneC)|bit(PaneR)));
    CHECK(prop_break::car_strike(Kind::StopGlass,1450,1.2f).breaks);
    CHECK_FALSE(prop_break::car_strike(Kind::StopPost,1450,1.2f).breaks);
    CHECK(prop_break::car_strike(Kind::StopPost,1450,12.f).breaks);
    CHECK_FALSE(overlaps(Roof,2.42f,0.f,1.9f));
    CHECK(overlaps(Roof,2.42f,0.f,3.2f));
    CHECK_FALSE(overlaps(Bin,.14f,1.4f,3.2f));
    for (unsigned a=FrontL;a<=RearR;++a) for (unsigned b=a+1;b<=RearR;++b) {
        const uint32_t lost=bit(Part(a))|bit(Part(b));
        const uint32_t more=released(lost);
        CHECK((more&bit(Roof))!=0);
        CHECK((more&(bit(Bench)|bit(Bin)|bit(Sign)|bit(Lamp)))==0);
        CHECK(released(more|lost)==0);
    }
}

TEST_CASE("A broken section of pickets leaves the adjoining fence standing", "[break]") {
    prop_break::State hit;
    for (int i=0;i<3;++i) CHECK_FALSE(prop_break::shot(hit,Kind::Pickets,false).falls);
    CHECK(prop_break::shot(hit,Kind::Pickets,false).falls);
    CHECK_FALSE(prop_break::car_strike(Kind::Pickets,1450,.4f).breaks);
    CHECK(prop_break::car_strike(Kind::Pickets,1450,2.f).breaks);
    prop_break::Session session;
    const uint32_t id=prop_break::make_id(Source::TrackBoard,12);
    REQUIRE(session.fall(id));
    CHECK_FALSE(session.solid_for_cars(id));
    CHECK(session.solid_for_cars(id+1));
    CHECK(session.solid_for_cars(id-1));
}

TEST_CASE("A rotated shelter loses only the broken pane for walking and ragdolls", "[break][physics]") {
    namespace stops=roadside::stops;
    namespace sd=stop_damage;
    auto& session=prop_break::session();
    const auto saved=session;
    stops::reset();
    glm::mat4 m(1.f);
    m[0]={.6f,0,.8f,0}; m[2]={-.8f,0,.6f,0}; m[3]={1640.f,36.f,-500.f,1.f};
    stops::place(0,m);
    const auto key=sd::id(0,sd::PaneC);
    const auto* pane=stops::find(key);
    REQUIRE(pane);
    const glm::vec3 at=pane->o+glm::vec3(0,1.3f,0);
    auto blocked=[&]() {
        std::vector<collision::AABB> boxes;
        stops::walk(at,boxes);
        for (const auto& b:boxes)
            if (glm::all(glm::greaterThanEqual(at,b.min)) && glm::all(glm::lessThanEqual(at,b.max))) return true;
        return false;
    };
    auto present=[&](uint32_t id) {
        std::vector<PhysicsWorld::CorpseCar> bodies;
        stops::ragdoll(at,bodies);
        for (const auto& b:bodies) if (b.key==id) return true;
        return false;
    };
    CHECK(blocked());
    CHECK(present(key));
    CHECK(session.fall(key));
    CHECK_FALSE(blocked());
    CHECK_FALSE(present(key));
    CHECK(present(sd::id(0,sd::PaneR)));
    CHECK(present(sd::id(0,sd::Bench)));
    CHECK_FALSE(stops::find(sd::id(1,sd::PaneC)));
    session=saved;
    stops::reset();
}

TEST_CASE("A released canopy falls from its mounts onto the ground under gravity", "[break][physics]") {
    namespace stops=roadside::stops;
    namespace sd=stop_damage;
    stops::reset();
    stops::place(0,glm::mat4(1.f));
    const auto& boxes=stops::kit[sd::Roof].boxes;
    REQUIRE(boxes.size()==1);
    PhysicsWorld world;
    const PhysicsWorld::StaticBox floor{{0,-.5f,0},{12,.5f,12}};
    world.add_static_boxes(&floor,1);
    const auto body=world.add_debris_compound(boxes.data(),boxes.size(),sd::mounts[sd::Roof].foot,
        {1,0,0,0},prop_break::spec(Kind::StopRoof).mass,{.4f,-.35f,0},{0,0,-.5f});
    REQUIRE(body!=0);
    glm::mat4 pose(1.f);
    REQUIRE(world.get_body_world_matrix(body,pose));
    CHECK(pose[3].y==Catch::Approx(2.42f).margin(.001));
    for (int i=0;i<12;++i) world.step(1.f/60.f);
    REQUIRE(world.get_body_world_matrix(body,pose));
    CHECK(pose[3].y<2.1f);
    CHECK(std::abs(pose[0].y)>.025f);
    for (int i=0;i<180;++i) world.step(1.f/60.f);
    REQUIRE(world.get_body_world_matrix(body,pose));
    CHECK(std::abs(pose[3].y)<.08f);
    CHECK(glm::length(world.get_linear_velocity(body))<.2f);
    stops::reset();
}

TEST_CASE("a car snaps a post only above the speed that pays its energy", "[break]") {
    const float M = 1450.0f;
    // a street lamp holds a car to ~33 km/h, a sign to ~7, a plastic post to under 2
    CHECK(prop_break::hold_speed(Kind::LampPost, M) * 3.6f == Catch::Approx(32.8f).margin(1.0f));
    CHECK(prop_break::hold_speed(Kind::SignPlate, M) * 3.6f < 8.0f);
    CHECK(prop_break::hold_speed(Kind::MarkerPost, M) * 3.6f < 2.0f);
    CHECK(prop_break::hold_speed(Kind::Bale, M) == 0.0f);           // (loose on the ground: only pushed)
    CHECK_FALSE(prop_break::car_strike(Kind::LampPost, M, 25.0f / 3.6f).breaks);
    CHECK(prop_break::car_strike(Kind::LampPost, M, 25.0f / 3.6f).car_v == Catch::Approx(25.0f / 3.6f));
    CHECK(prop_break::car_strike(Kind::LampPost, M, 60.0f / 3.6f).breaks);
    // a heavier car snaps the lamp at a lower speed
    CHECK(prop_break::hold_speed(Kind::LampPost, 3000.0f) < prop_break::hold_speed(Kind::LampPost, M));
}

TEST_CASE("a lamp post at 60 km/h is a big hit, a marker post nearly nothing", "[break]") {
    const float M = 1450.0f, v = 60.0f / 3.6f;
    const prop_break::Strike lamp = prop_break::car_strike(Kind::LampPost, M, v);
    const prop_break::Strike mark = prop_break::car_strike(Kind::MarkerPost, M, v);
    const prop_break::Strike sign = prop_break::car_strike(Kind::SignPlate, M, v);
    // the lamp: down to 40 - 48 km/h, dented as by a solid blow of some 10 m/s
    CHECK(lamp.car_v * 3.6f > 40.0f);
    CHECK(lamp.car_v * 3.6f < 48.0f);
    CHECK(lamp.dent_speed > 8.0f);
    // the marker post: under half a km/h, no dent worth the name
    CHECK((v - mark.car_v) * 3.6f < 0.5f);
    CHECK(mark.dent_speed < 1.5f);
    // a sign: a km/h or two
    CHECK((v - sign.car_v) * 3.6f < 3.0f);
    CHECK(sign.car_v < v);
    // the loose part leaves faster than the car goes on (it is thrown ahead of it, not run over at once)
    CHECK(lamp.piece_v > lamp.car_v);
    CHECK(mark.piece_v > mark.car_v);
}

TEST_CASE("the blow keeps momentum and makes no energy", "[break]") {
    for (Kind k : { Kind::MarkerPost, Kind::SignPlate, Kind::SignBoard, Kind::LampPost, Kind::CornerBoard, Kind::Bale })
        for (float M : { 900.0f, 1450.0f, 2600.0f })
            for (float kmh : { 40.0f, 60.0f, 90.0f, 130.0f }) {
                const float v = kmh / 3.6f, m = prop_break::spec(k).mass;
                const prop_break::Strike s = prop_break::car_strike(k, M, v);
                if (!s.breaks) continue;
                // the car lost at least the momentum the piece got (the rest went into the ground through the post's foot)
                CHECK(M * (v - s.car_v) >= m * s.piece_v - 1e-2f * M);
                // what moves after has no more energy than the car had, and the car lost at least the post's energy
                CHECK(0.5f * M * s.car_v * s.car_v + 0.5f * m * s.piece_v * s.piece_v <= 0.5f * M * v * v + 1.0f);
                CHECK(s.absorbed >= prop_break::spec(k).energy - 1.0f);
                CHECK(s.car_v >= 0.0f);
            }
}

TEST_CASE("a pole struck at the bumper turns its top back over the car", "[break]") {
    // struck under its middle: a positive spin about up x n, larger the lower the blow
    const float low = prop_break::strike_spin(Kind::LampPost, 12.0f, 4.4f, 0.5f, 8.0f);
    const float high = prop_break::strike_spin(Kind::LampPost, 12.0f, 4.4f, 3.0f, 8.0f);
    CHECK(low > high);
    CHECK(high > 0.0f);
    CHECK(prop_break::strike_spin(Kind::LampPost, 12.0f, 4.4f, 4.4f, 8.0f) == Catch::Approx(0.0f));
    CHECK(low < 6.0f);           // (a share of a free rod's: the post is not struck in an instant)
}

TEST_CASE("shots: holes in plates, a weakened post falls, a lamp goes dark", "[break]") {
    prop_break::State reflector;
    CHECK_FALSE(prop_break::shot(reflector, Kind::ReflectorPost, true).falls);
    CHECK_FALSE(prop_break::shot(reflector, Kind::ReflectorPost, true).falls);
    CHECK(prop_break::shot(reflector, Kind::ReflectorPost, true).falls);      // (three in a plastic post)
    prop_break::State sign;
    for (int i = 0; i < 30; ++i) CHECK_FALSE(prop_break::shot(sign, Kind::SignPlate, false).falls);     // (holes in a plate never fell it)
    CHECK(prop_break::shot(sign, Kind::SignPlate, false).hole);
    for (int i = 0; i < 7; ++i) CHECK_FALSE(prop_break::shot(sign, Kind::SignPlate, true).falls);
    CHECK(prop_break::shot(sign, Kind::SignPlate, true).falls);               // (eight in its steel post)
    prop_break::State lamp;
    for (int i = 0; i < 100; ++i) CHECK_FALSE(prop_break::shot(lamp, Kind::LampPost, true).falls);     // (8 m of steel: bullets do not fell it)
    CHECK(prop_break::shot(lamp, Kind::LampPost, false, true).dark);
    CHECK(lamp.dark);
    CHECK_FALSE(prop_break::shot(lamp, Kind::LampPost, false, true).dark);    // (dark once)
}

TEST_CASE("a sign kicked by a bullet swings and comes to rest", "[break]") {
    prop_break::Swing sw;
    // a bullet 2.3 m up the post: 3.6 x 2.3 kg m2/s about the foot; 0.3 m off the post: a turn
    prop_break::swing_kick(sw, Kind::SignPlate, glm::vec2(3.6f * 2.3f, 0.0f), 3.6f * 0.3f);
    float peak = 0.0f, peak_t = 0.0f;
    for (int i = 0; i < 60; ++i) { prop_break::swing_step(sw, Kind::SignPlate, 1.0f / 60.0f); peak = std::max(peak, std::abs(sw.a.x)); peak_t = std::max(peak_t, std::abs(sw.t)); }
    CHECK(peak > 0.003f);        // a visible twitch at the plate (a few mm at 2 m) ...
    CHECK(peak < 0.05f);         // ... not a flail
    CHECK(peak_t > 0.02f);       // the plate turns on its post (a few degrees)
    CHECK(peak_t < 0.3f);
    for (int i = 0; i < 60 * 6; ++i) prop_break::swing_step(sw, Kind::SignPlate, 1.0f / 60.0f);
    CHECK(std::abs(sw.a.x) < 0.1f * peak);
    CHECK(std::abs(sw.t) < 0.1f * peak_t);
    // a long frame is as stable as many short ones
    prop_break::Swing a, b;
    prop_break::swing_kick(a, Kind::SignPlate, glm::vec2(8.0f, 0.0f), 1.0f); b = a;
    prop_break::swing_step(a, Kind::SignPlate, 0.1f);
    for (int i = 0; i < 25; ++i) prop_break::swing_step(b, Kind::SignPlate, 0.004f);
    CHECK(a.a.x == Catch::Approx(b.a.x).margin(1e-4f));
    CHECK(std::isfinite(a.t));
}

TEST_CASE("the session remembers what broke whatever is streamed", "[break]") {
    prop_break::Session S;
    const uint32_t lamp = prop_break::make_id(Source::Lamp, 4711), sign = prop_break::make_id(Source::RoadSign, 12), post = prop_break::make_id(Source::TrackPost, 3);
    CHECK(prop_break::source_of(lamp) == Source::Lamp);
    CHECK(prop_break::index_of(lamp) == 4711u);
    CHECK(lamp != prop_break::make_id(Source::Reflector, 4711));
    CHECK(S.standing_whole(lamp));
    CHECK(S.find(lamp) == nullptr);
    const uint32_t g0 = S.gen();
    CHECK(S.loosen(sign));
    CHECK_FALSE(S.loosen(sign));
    CHECK(S.phase(sign) == Phase::Loose);
    CHECK_FALSE(S.standing_whole(sign));
    CHECK(S.fall(lamp));
    CHECK_FALSE(S.fall(lamp));               // (told again - by another machine: nothing new)
    CHECK(S.dark(lamp));
    CHECK(S.gen() > g0);
    S.rest(lamp, glm::vec3(10.0f, 2.0f, -5.0f), glm::quat(0.7071f, 0.7071f, 0.0f, 0.0f));
    for (int i = 0; i < 50; ++i) S.add_hole(sign, { glm::vec3(0.01f * float(i), 2.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f) });
    // the piece is freed (out of sight) and made again (back near): what the session says is unchanged
    const prop_break::State* st = S.find(lamp);
    REQUIRE(st);
    CHECK(st->phase == Phase::Fallen);
    CHECK(st->rest_known);
    CHECK(st->rest_p.x == Catch::Approx(10.0f));
    CHECK(S.find(sign)->holes.size() == prop_break::kMaxHoles);      // (the oldest give way)
    CHECK(S.find(sign)->holes.back().p.x == Catch::Approx(0.49f));
    CHECK(S.phase(post) == Phase::Intact);
    CHECK(S.fallen() == 1);
    // a fallen one shot again: a hole, nothing else
    prop_break::State& ls = S.at(lamp);
    const prop_break::ShotOut o = prop_break::shot(ls, Kind::LampPost, true);
    CHECK_FALSE(o.falls);
    CHECK(ls.phase == Phase::Fallen);
}

TEST_CASE("a fall on the network: packed and read back, nonsense refused", "[break]") {
    prop_break::Told t; t.id = prop_break::make_id(Source::StopSign, 7); t.v = glm::vec3(12.0f, 1.0f, -3.0f); t.spin = glm::vec3(0.0f, 0.0f, 2.5f); t.why = 0;
    uint32_t to = 0; float a[3], b[3], v = -1.0f;
    prop_break::pack(t, to, a, b, v);
    prop_break::Told r;
    REQUIRE(prop_break::unpack(to, a, b, v, r));
    CHECK(r.id == t.id);
    CHECK(r.v.x == Catch::Approx(12.0f));
    CHECK(r.spin.z == Catch::Approx(2.5f));
    CHECK(r.why == 0);
    CHECK(r.cut==0.f);
    t.id=prop_break::make_id(Source::TrackBoard,5);
    t.cut=.32f;
    prop_break::pack(t,to,a,b,v);
    REQUIRE(prop_break::unpack(to,a,b,v,r));
    CHECK(r.why==0);
    CHECK(r.cut==t.cut);
    a[0] = 1e9f;
    CHECK_FALSE(prop_break::unpack(to, a, b, v, r));
    a[0] = 12.0f;
    CHECK_FALSE(prop_break::unpack(prop_break::make_id(Source(9), 1), a, b, v, r));
    CHECK_FALSE(prop_break::unpack(to, a, b, 7.0f, r));
}

// 2026-12-05 (the owner: "signs when hitting it makes the car almost stop"): what each kind costs a car at 50 and
// 100 km/h - by its mass and what snaps its post, nothing more. A sign or a plastic post a km/h or two, a big board
// several, a steel street lamp a third of the speed at 50; a loose bale is pushed (a quarter of a tonne).
TEST_CASE("the speed a car loses on each kind, at 50 and 100 km/h", "[break]") {
    const float M = 1450.0f;
    struct Band { Kind k; float lo50, hi50, lo100, hi100; };      // km/h lost
    const Band bands[] = {
        { Kind::MarkerPost,    0.0f, 0.5f,  0.0f, 0.5f },
        { Kind::ReflectorPost, 0.0f, 0.5f,  0.0f, 0.5f },
        { Kind::SignPlate,     0.5f, 2.5f,  0.5f, 2.5f },      // (50: 1.1 km/h; 100: 1.5)
        { Kind::CornerBoard,   0.3f, 2.0f,  0.3f, 2.0f },      // (plywood on two stakes: 50: 0.9; 100: 1.5)
        { Kind::SignBoard,     3.0f, 8.0f,  4.0f, 9.0f },      // (50: 5.5; 100: 7.0)
        { Kind::LampPost,     12.0f, 22.0f, 12.0f, 22.0f },    // (50: 16.5; 100: 16.4)
        { Kind::Bale,          5.0f, 10.0f, 10.0f, 20.0f },    // (pushed: 50: 7.7; 100: 15.4)
    };
    for (const Band& b : bands) {
        for (int i = 0; i < 2; ++i) {
            const float kmh = i ? 100.0f : 50.0f;
            const prop_break::Strike s = prop_break::car_strike(b.k, M, kmh / 3.6f);
            INFO(prop_break::spec(b.k).name << " at " << kmh << " km/h: the car keeps " << s.car_v * 3.6f << " km/h");
            REQUIRE(s.breaks);
            const float lost = kmh - s.car_v * 3.6f;
            CHECK(lost >= (i ? b.lo100 : b.lo50));
            CHECK(lost <= (i ? b.hi100 : b.hi50));
            CHECK(s.car_v * 3.6f > 0.6f * kmh);                          // (nothing beside the road "almost stops" a car at these speeds)
        }
    }
    // no big damage from a sign or a post: its dent is that of a touch, not a crash
    CHECK(prop_break::car_strike(Kind::SignPlate, M, 100.0f / 3.6f).dent_speed < 3.0f);
    CHECK(prop_break::car_strike(Kind::ReflectorPost, M, 100.0f / 3.6f).dent_speed < 1.5f);
}

// The box of a thing a car can snap is out of the car's way before the car can meet it, whatever the next frame does.
TEST_CASE("a post is out of the car's way before the longest next frame can bring the car to it", "[break]") {
    for (float kmh : { 10.0f, 50.0f, 100.0f, 160.0f, 250.0f }) {
        const float v = kmh / 3.6f;
        // the next frame's physics: at most kMaxTicksNext steps of 1/120 s (game_loop.cpp caps it), and the cage's
        // contact query looks (v + 5) x step x 1.5 ahead of each step
        const float worst = v * prop_break::kPhysTick * float(prop_break::kMaxTicksNext) + (v + 5.0f) * prop_break::kPhysTick * 1.5f;
        CHECK(prop_break::clear_reach(v) > worst);
        // and more than the old rule's 2.5 frames of 60 Hz (a 40 ms hitch beat that: the car met the box at full speed)
        CHECK(prop_break::clear_reach(v) > v * 2.5f / 60.0f + 0.12f);
    }
    // ...but not absurdly far: under 2.5 m at 100 km/h
    CHECK(prop_break::clear_reach(100.0f / 3.6f) < 2.5f);
}

TEST_CASE("a car that braked after its way was cleared stops against the post and pushes it over", "[break]") {
    const float M = 1450.0f, v = 1.5f;      // (below a sign's 2.0 m/s)
    REQUIRE_FALSE(prop_break::car_strike(Kind::SignPlate, M, v).breaks);
    const prop_break::Strike s = prop_break::car_push_over(Kind::SignPlate, M, v);
    CHECK(s.breaks);
    CHECK(s.car_v == 0.0f);
    CHECK(s.piece_v <= 0.6f);
    CHECK(s.absorbed == Catch::Approx(0.5f * M * v * v));
    CHECK(s.dent_speed < 1.5f);
}

TEST_CASE("the session: what a car is about to snap is out of the cars' boxes until it falls or is left", "[break]") {
    prop_break::Session S;
    const uint32_t sign = prop_break::make_id(Source::RoadSign, 3), lamp = prop_break::make_id(Source::Lamp, 9);
    CHECK(S.solid_for_cars(sign));
    S.set_car_clear(sign, true);
    S.set_car_clear(sign, true);
    CHECK(S.car_cleared().size() == 1);
    CHECK_FALSE(S.solid_for_cars(sign));
    CHECK(S.solid_for_cars(lamp));
    CHECK(S.standing_whole(sign));           // (still drawn whole: only its box is out of the way)
    S.set_car_clear(sign, false);
    CHECK(S.solid_for_cars(sign));
    S.fall(lamp);
    CHECK_FALSE(S.solid_for_cars(lamp));
}

TEST_CASE("Shoreside garden walls are separate removable panels", "[break][residential]") {
    std::ifstream in("assets/places/shoreside/street.col");
    REQUIRE(in.good());
    std::set<std::string> seen;
    for (std::string line; std::getline(in,line);) {
        if (line.find(" timber_panel")==std::string::npos) continue;
        REQUIRE(seen.insert(line).second);
        std::istringstream ss(line);
        float x,y,z,a,b,c;
        std::string kind;
        REQUIRE(bool(ss>>kind>>x>>y>>z>>a>>b>>c));
        REQUIRE(kind=="box");
        CHECK(std::min(a-x,c-z)==Catch::Approx(.128f).margin(.001));
        CHECK(std::max(a-x,c-z)<3.0f);
        CHECK(b-y==Catch::Approx(1.68f));
    }
    REQUIRE(seen.size()>=280);
    CHECK(prop_break::car_strike(Kind::FencePanel,1450,12).breaks);
}
