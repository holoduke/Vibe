// The cage and beam maths of car damage (src/engine/car_damage.h).
#include "engine/car_damage.h"
#include "engine/car_service.h"
#include "engine/live_damage.h"
#include "engine/net/net.h"
#include "game/break_action.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

using namespace vibe::car_damage;

namespace {
// A car-shaped cloud of points: a box 1.8 x 1.4 x 4.4 m, its corners and faces sampled.
std::vector<glm::vec3> body_points() {
    std::vector<glm::vec3> p;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k) {
        const glm::vec3 q(-0.9f + 0.18f * float(i), 0.2f + 0.2333f * float(j), -2.2f + 0.2f * float(k));
        const bool face = i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22;
        if (face) p.push_back(q);
    }
    return p;
}
Cage make() {
    const auto p = body_points();
    return build_cage(p.data(), p.size(), glm::vec3(-0.9f, 0.2f, -2.2f), glm::vec3(0.9f, 1.6f, 2.2f));
}
Pieces pieces() {
    Pieces pc;
    pc.has[kBumperF] = true; pc.c[kBumperF] = { 0.0f, 0.4f, -2.15f }; pc.h[kBumperF] = { 0.85f, 0.15f, 0.08f };
    pc.has[kMirrorL] = true; pc.c[kMirrorL] = { -1.0f, 1.0f, -0.6f }; pc.h[kMirrorL] = { 0.08f, 0.06f, 0.1f };
    return pc;
}
}  // namespace

TEST_CASE("Wheel repairs keep disc heat and only a tyre change clears punctures", "[car_damage][strut]") {
    using vibe::WheelHistory;
    State s;
    s.reset(make());
    auto& h=s.history[0];
    h.wear=.4f; h.pressure=0; h.tread=90; h.carcass=65; h.disc=610;
    h.spot.seed(3); h.spot.phase=2.2f;
    h.failures=WheelHistory::burst;
    CHECK(wheel_fault(s,0).severity==0);
    CHECK(driving_damage(s)>.8f);
    h.strut=.55f; h.rod=.25f; h.track_shift=.06f;
    CHECK(wheel_fault(s,0).severity==h.strut);
    CHECK(std::string_view(wheel_fault(s,0).part)=="STRUT");
    CHECK(wheel_fault(s,1).severity==0);
    h.fluid=.1f; h.failures|=WheelHistory::hose|WheelHistory::shaft;
    CHECK(wheel_fault(s,0).severity==1);
    CHECK(std::string_view(wheel_fault(s,0).part)=="HOSE");
    const auto full=repaired_wheel(h,true,34);
    const auto repair=repaired_wheel(h,false,34);
    for (const auto& result:{repair,full}) {
        CHECK(result.valid());
        CHECK(result.strut==0);
        CHECK(result.track_shift==0);
        CHECK(result.rod==0);
        CHECK(result.fluid==1);
        CHECK(result.disc==610);
    }
    CHECK(repair.pressure==0);
    CHECK(repair.failures==WheelHistory::burst);
    CHECK(repair.spot.phase==h.spot.phase);
    CHECK(repair.spot.peak==3);
    CHECK(repair.wear==h.wear);
    CHECK(repair.tread==90);
    CHECK(full.pressure==34.f/30);
    CHECK(full.failures==0);
    CHECK(full.wear==0);
    CHECK(full.spot.peak==0);
    CHECK(full.tread==24);
    h=full;
    CHECK(wheel_fault(s,0).severity==0);
    CHECK(driving_damage(s)==0);
    s.lost=1u<<kWheelBit;
    CHECK(driving_damage(s)==1);
    CHECK(std::string_view(wheel_fault(s,0).part)=="OFF");
}

TEST_CASE("Engine fires cut power as they grow and early water can save the motor", "[car_damage][fleetdamage][fire][live]") {
    State s;
    s.reset(make());
    CHECK(s.fire_health_limit()==1.f);
    REQUIRE(start_fire(s,3.f));
    CHECK(s.fire_health_limit()==1.f);
    CHECK_FALSE(s.cool_engine_fire(0.f));
    auto smoke=s;
    REQUIRE(smoke.cool_engine_fire(1.f));
    CHECK(smoke.fire_health_limit()==1.f);
    vibe::live::age_fire(s,7);
    REQUIRE(s.fire_health_limit()==Catch::Approx(.5f));
    auto rescued=s;
    rescued.flat=0x9;
    REQUIRE(rescued.cool_engine_fire(5.f));
    const auto saved=rescued.fire_health_limit();
    CHECK(saved>=.5f);
    CHECK(saved<.57f);
    rescued.cool_engine_fire(200.f);
    vibe::live::age_fire(rescued,1000);
    CHECK(rescued.fire_health_limit()==saved);
    auto bytes=encode(rescued,6);
    State copy;
    copy.reset(make());
    uint8_t id=0;
    REQUIRE(decode(bytes.data(),bytes.size(),id,copy));
    CHECK(copy.flat==0x9);
    CHECK(copy.fire_health_limit()==saved);
    copy.reset(make());
    CHECK(copy.fire_saved==0);
    CHECK(copy.fire_health_limit()==1.f);
    vibe::live::Writer out;
    vibe::live::damage_fields(out,rescued);
    vibe::live::Reader in(out.bytes);
    vibe::live::damage_fields(in,copy);
    in.end();
    CHECK(copy.flat==0x9);
    CHECK(copy.fire_health_limit()==saved);
    vibe::live::age_fire(s,4);
    CHECK(s.fire_health_limit()==0.f);
    s.cool_engine_fire(200.f);
    vibe::live::age_fire(s,1000);
    CHECK(s.fire_health_limit()==0.f);
}

TEST_CASE("a fuel fire can burn through offline without replaying the blast", "[car_damage][live]") {
    State s;
    s.reset(make());
    s.burn=.75f;
    float age=0;
    vibe::live::advance_heat(s,pieces(),age,5);
    CHECK_FALSE(s.exploded);
    CHECK(s.burn==.875f);
    vibe::live::advance_heat(s,pieces(),age,7);
    REQUIRE(s.exploded);
    CHECK(age==2.f);
    auto shape=s.cage.pos;
    vibe::live::advance_heat(s,pieces(),age,4);
    CHECK(age==6.f);
    CHECK(shape==s.cage.pos);
}

TEST_CASE("unloaded traffic keeps its fire and cooling time across repeated saves", "[car_damage][live]") {
    namespace live = vibe::live;
    State a,b;
    a.reset(make());
    b.reset(make());
    a.burn=.75f; // ten seconds to burn through
    live::Writer out;
    live::damage_fields(out,a);
    auto bytes=out.bytes;
    live::save_parked_time(bytes,0);
    CHECK(bytes==out.bytes);
    CHECK(live::take_parked_time(bytes)==0);
    // Six seconds out of view, two away, another three out of view.
    live::save_parked_time(bytes,6);
    const auto size=bytes.size();
    const auto parked_at=-live::take_parked_time(bytes)-2;
    REQUIRE(bytes==out.bytes);
    live::save_parked_time(bytes,3-parked_at);
    CHECK(bytes.size()==size);
    const auto elapsed=live::take_parked_time(bytes)+1;
    REQUIRE(elapsed==12);
    live::Reader in(bytes);
    live::damage_fields(in,b);
    in.end();
    b.history[0].disc=200.f;
    b.parked(float(elapsed));
    CHECK(b.history[0].disc==Catch::Approx(24.f+176.f*std::exp(-.006f*12)));
    float age=0;
    live::advance_heat(b,pieces(),age,elapsed);
    CHECK(b.exploded);
    CHECK(age==2.f);
}

TEST_CASE("live world keeps sub-millimetre deformation and advances a fire", "[car_damage][live]") {
    State a,b;
    a.reset(make());
    b.reset(make());
    a.cage.pos[3].z+=.1234567f;
    a.cage.beams[1].rest*=.786123f;
    a.hub_bend[2]={.15781f,-.15f,.03f};
    a.lost=17; a.crack[2]=3; a.windows=4;
    a.marks.push_back({});
    a.fire=1; a.fire_age=2.25823f;
    vibe::live::Writer out;
    vibe::live::damage_fields(out,a);
    vibe::live::Reader in(out.bytes);
    vibe::live::damage_fields(in,b);
    in.end();
    CHECK(a.cage.pos==b.cage.pos);
    CHECK(a.cage.beams[1].rest==b.cage.beams[1].rest);
    CHECK(a.hub_bend[2]==b.hub_bend[2]);
    CHECK(a.marks==b.marks);
    CHECK(a.fire_age==b.fire_age);
    CHECK(a.lost==b.lost);
    CHECK(a.windows==b.windows);
    CHECK(a.crack[2]==b.crack[2]);
    vibe::live::age_fire(b,1000);
    CHECK(b.fire==vibe::crashfx::kFireOut);
    b.cage.rest[5].z+=.03f;
    vibe::live::Reader changed(out.bytes);
    CHECK_THROWS(vibe::live::damage_fields(changed,b));
}

TEST_CASE("the cage: 32 points, beams and triangles round the body", "[car_damage]") {
    const Cage c = make();
    REQUIRE(c.rest.size() == 32);
    REQUIRE(c.beams.size() == 8 * 6 + 7 * 16);
    REQUIRE(c.tris.size() == 7 * 8 + 4);
    for (const glm::vec3& q : c.rest) {            // on the body's own outline
        CHECK(std::abs(q.x) <= 0.9f + 1e-4f);
        CHECK(q.y >= 0.2f - 1e-4f); CHECK(q.y <= 1.6f + 1e-4f);
    }
    for (const Beam& b : c.beams) CHECK(b.rest == Catch::Approx(glm::distance(c.rest[b.a], c.rest[b.b])));
}

TEST_CASE("an undamaged car's skin is where it was built", "[car_damage]") {
    State s; s.reset(make());
    std::vector<Frame> rf, nf;
    frames(s.cage, true, rf); frames(s.cage, false, nf);
    for (const glm::vec3& p : body_points()) {
        const Bind b = bind_vertex(s.cage, rf, p);
        CHECK(b.w[0] + b.w[1] + b.w[2] == Catch::Approx(1.0f));
        glm::vec3 op, on; float scr = 1.0f;
        deform(s, rf, nf, b, p, glm::vec3(0.0f, 1.0f, 0.0f), op, on, scr);
        CHECK(glm::distance(op, p) < 1e-4f);
        CHECK(glm::distance(on, glm::vec3(0.0f, 1.0f, 0.0f)) < 1e-4f);
        CHECK(scr == 0.0f);
    }
}

TEST_CASE("A bonnet or boot crease tracks the crushed bay, even without contact marks", "[car_damage][crumple]") {
    for (bool front:{true,false}) {
        State s; s.reset(make());
        auto& c=s.cage;
        const int tip=front ? 0:4*(c.stations-1),step=front ? 4:-4;
        const float dz=c.rest[tip+step].z-c.rest[tip].z;
        const float height=c.rest[tip+2].y;
        std::vector<Frame> rf,nf;
        frames(c,true,rf);
        auto crest=[&](bool inboard) {
            c.pos=c.rest;
            for (int k:{2,3}) {
                c.pos[tip+k].z+=.4f*dz;
                if (inboard) c.pos[tip+step+k].z+=.4f*dz;
            }
            frames(c,false,nf);
            float peak=0,lift=0;
            for (int i=0;i<=100;++i) {
                const float u=.01f*i;
                const glm::vec3 p{0,height,c.rest[tip].z+2*dz*u};
                glm::vec3 op,on; float paint=0;
                deform(s,rf,nf,bind_vertex(c,rf,p),p,{0,1,0},op,on,paint);
                REQUIRE(std::abs(glm::length(on)-1)<1e-4f);
                if (op.y-height>lift) { lift=op.y-height; peak=u; }
            }
            CAPTURE(front,inboard,lift,peak);
            CHECK(lift>.10f);
            CHECK(lift<.19f);
            return peak;
        };
        const float outer=crest(false),inner=crest(true);
        CAPTURE(front,outer,inner);
        CHECK(outer<.36f);
        CHECK(inner>.52f);
    }
}

TEST_CASE("Only the wing above a buckled lower rail forms a return fold", "[car_damage][crumple]") {
    State s; s.reset(make());
    auto& c=s.cage;
    std::vector<Frame> rf,nf;
    frames(c,true,rf);
    auto sample=[&](float u,int side) {
        const glm::vec3 p=glm::mix(c.rest[side],c.rest[4+side],u)+glm::vec3(0,.20f,0);
        glm::vec3 op,on; float paint=0;
        deform(s,rf,nf,bind_vertex(c,rf,p),p,{side ? 1.f:-1.f,0,0},op,on,paint);
        REQUIRE(std::abs(glm::length(on)-1)<1e-4f);
        return op.x-p.x;
    };
    c.pos[0].z+=.25f;
    frames(c,false,nf);
    CHECK(sample(.27f,0)<-.04f);
    CHECK(sample(.73f,0)>.04f);
    CHECK(std::abs(sample(1,0))<1e-4f);
    CHECK(std::abs(sample(1.27f,0))<1e-4f);
    CHECK(std::abs(sample(.27f,1))<1e-4f);
    c.pos[0]=c.rest[0]+glm::vec3(0,0,.01f);
    frames(c,false,nf);
    CHECK(std::abs(sample(.27f,0))<.001f);
}

TEST_CASE("the skin goes with the cage: moved whole, turned whole", "[car_damage]") {
    State s; s.reset(make());
    std::vector<Frame> rf, nf;
    frames(s.cage, true, rf);
    const glm::vec3 p(0.9f, 0.9f, 0.4f);
    const Bind b = bind_vertex(s.cage, rf, p);
    for (glm::vec3& q : s.cage.pos) q += glm::vec3(0.3f, -0.1f, 0.05f);
    frames(s.cage, false, nf);
    glm::vec3 op, on; float scr;
    deform(s, rf, nf, b, p, glm::vec3(1.0f, 0.0f, 0.0f), op, on, scr);
    CHECK(glm::distance(op, p + glm::vec3(0.3f, -0.1f, 0.05f)) < 1e-4f);
    // a quarter turn about y: the vertex and its normal turn with it
    for (size_t i = 0; i < s.cage.pos.size(); ++i) { const glm::vec3 r = s.cage.rest[i]; s.cage.pos[i] = glm::vec3(r.z, r.y, -r.x); }
    frames(s.cage, false, nf);
    deform(s, rf, nf, b, p, glm::vec3(1.0f, 0.0f, 0.0f), op, on, scr);
    CHECK(glm::distance(op, glm::vec3(p.z, p.y, -p.x)) < 1e-3f);
    CHECK(glm::distance(on, glm::vec3(0.0f, 0.0f, -1.0f)) < 1e-3f);
}

TEST_CASE("a blow dents the cage for good where it lands, and nowhere else", "[car_damage]") {
    State s; s.reset(make());
    const Cage built = s.cage;
    const glm::vec3 at(0.0f, 0.8f, -2.2f);                 // head on, the nose
    hit(s, pieces(), at, glm::vec3(0.0f, 0.0f, 1.0f), 14.0f, 0.0f);
    float nose = 0.0f, tail = 0.0f;
    for (size_t i = 0; i < 4; ++i) nose = std::max(nose, glm::distance(s.cage.pos[i], built.rest[i]));
    for (size_t i = 28; i < 32; ++i) tail = std::max(tail, glm::distance(s.cage.pos[i], built.rest[i]));
    CHECK(nose > 0.03f);                                   // the nose is pushed in ...
    CHECK(nose <= kMaxDisp + 1e-4f);
    CHECK(tail < 1e-5f);                                   // ... the tail is where it was
    for (size_t i = 0; i < 4; ++i) CHECK(s.cage.pos[i].z > built.rest[i].z - 1e-4f);      // (in, not out)
    // the dent is plastic: settled again with nothing pushing, it stays
    const std::vector<glm::vec3> after = s.cage.pos;
    settle(s.cage, at, 1.0f);
    for (size_t i = 0; i < after.size(); ++i) CHECK(glm::distance(after[i], s.cage.pos[i]) < 0.01f);
    // and some beam has a new rest length
    bool yielded = false;
    for (const Beam& b : s.cage.beams) yielded |= std::abs(b.rest - b.rest0) > 0.01f;
    CHECK(yielded);
}

TEST_CASE("a touch does not dent; a scrape scratches", "[car_damage]") {
    State s; s.reset(make());
    hit(s, pieces(), glm::vec3(0.9f, 0.8f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), 1.5f, 0.0f);
    CHECK(max_displacement(s.cage) < 1e-6f);
    hit(s, pieces(), glm::vec3(0.9f, 0.8f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), 0.2f, 9.0f);
    REQUIRE(!s.marks.empty());
    CHECK(s.marks.back().scratch > 0.3f);
    CHECK(max_displacement(s.cage) < 1e-6f);
    // the same scrape on: one mark, deeper, not a new one each time
    const size_t n = s.marks.size();
    for (int i = 0; i < 20; ++i) hit(s, pieces(), glm::vec3(0.9f, 0.8f, 0.02f * float(i)), glm::vec3(-1.0f, 0.0f, 0.0f), 0.2f, 9.0f);
    CHECK(s.marks.size() <= n + 1);
    CHECK(s.marks.size() <= size_t(kMaxMarks));
}

TEST_CASE("A sliding wall leaves a trail without wearing through the mirror mount", "[car_damage][wallslide][repeatdamage]") {
    State s;
    s.reset(make());
    const auto pc=pieces();
    const glm::vec3 normal(1,0,0);
    auto scrape=[&](float z) { return hit(s,pc,{-.92f,1.f,z},normal,.4f,29.f); };
    for (int i=0;i<80;++i) CHECK(scrape(-.6f)==0);
    CHECK(s.hp[kMirrorL]==piece_hp(kMirrorL));
    REQUIRE(s.marks.size()==1);
    const auto revision=s.gen;
    scrape(-.6f);
    CHECK(s.gen==revision);
    for (int i=1;i<=40;++i) scrape(-.6f+.045f*i);
    REQUIRE(s.marks.size()>2);
    CHECK(s.marks.front().p.z==Catch::Approx(-.6f));
    CHECK(s.marks.back().p.z>.85f);
    CHECK(max_displacement(s.cage)==0);
    CHECK(s.lost==0);
    for (const auto& m:s.marks) CHECK(m.dent==0);
    // A real strike after the rub can still snap the attachment.
    CHECK((hit(s,pc,{-.92f,1.f,-.6f},normal,7.f,29.f)&(1u<<kMirrorL))!=0);
}

TEST_CASE("Scratches and small scorches cannot reshape an earlier fold", "[car_damage][repeatdamage]") {
    State s;
    s.reset(make());
    const glm::vec3 point(.9f,.75f,.2f),inward(-1,0,0);
    hit(s,{},point,inward,14.f,0.f);
    REQUIRE(s.marks.size()==1);
    const Mark crease=s.marks.front();
    for (int i=0;i<70;++i) hit(s,{},point+glm::vec3(0,0,.1f),inward,0.f,30.f);
    shot(s,{},point,inward);
    REQUIRE(s.marks.size()==1);
    CHECK(s.marks.front().p==crease.p);
    CHECK(s.marks.front().r==crease.r);
    CHECK(s.marks.front().dent==crease.dent);
    CHECK(s.marks.front().scratch>crease.scratch);
    // Reversing the order keeps the dent at the blow, too.
    s.reset(make());
    hit(s,{},point+glm::vec3(0,0,.1f),inward,0.f,30.f);
    hit(s,{},point,inward,14.f,0.f);
    REQUIRE(s.marks.size()==1);
    CHECK(s.marks.front().p==point);
    CHECK(s.marks.front().dent==crease.dent);
}

TEST_CASE("The paint follows the loaded span without duplicating crush", "[car_damage][repeatdamage][impactfaces]") {
    for (bool side:{true,false}) {
        const glm::vec3 centre=side ? glm::vec3(.9f,.6f,0):glm::vec3(0,.6f,-2.2f);
        const glm::vec3 along=side ? glm::vec3(0,0,1):glm::vec3(1,0,0);
        const glm::vec3 inward=side ? glm::vec3(-1,0,0):glm::vec3(0,0,1);
        const float reach=side ? 1.4f:.8f;
        State wall,post;
        wall.reset(make());
        post.reset(make());
        hit(wall,{},centre,inward,11,6,1,true,reach);
        hit(post,{},centre,inward,11,6);
        REQUIRE(post.marks.size()==1);
        REQUIRE(wall.marks.size()>1);
        CHECK(wall.marks[0].dent==post.marks[0].dent);
        for (size_t i=1;i<wall.marks.size();++i) CHECK(wall.marks[i].dent==0);
        const auto packet=encode(wall,2);
        State replica;
        replica.reset(make());
        uint8_t id=0;
        REQUIRE(decode(packet.data(),packet.size(),id,replica));
        auto paint=[&](const State& state,float offset) {
            glm::vec3 pos,normal;
            float scratch=0;
            deform(state,{},{},{},centre+along*offset,-inward,pos,normal,scratch);
            return scratch;
        };
        for (float end:{-reach,reach}) {
            CHECK(paint(post,end)==0.f);
            CHECK(paint(wall,end)>.5f);
            CHECK(paint(replica,end)>.5f);
        }
        for (int i=-10;i<=10;++i) {
            const float offset=reach*float(i)*.1f;
            CHECK(paint(wall,offset)>.5f);
            CHECK(paint(replica,offset)>.5f);
        }
    }
}

TEST_CASE("Full mark storage keeps structural dents ahead of paint wear", "[car_damage][repeatdamage]") {
    State s;
    s.reset(make());
    Mark dent;
    dent.p={0,.6f,-2};
    dent.dent=.12f;
    dent.r=.6f;
    s.marks.assign(kMaxMarks,dent);
    const auto old=s.marks;
    hit(s,{}, {.9f,.4f,.5f},{-1,0,0},0,40);
    CHECK(s.marks==old);
    CHECK(s.gen==0);
    shot(s,{}, {.9f,.4f,.5f},{-1,0,0});
    CHECK(s.marks==old);
    s.marks.back().dent=0;
    s.marks.back().scratch=1;
    hit(s,{}, {.9f,.4f,.5f},{-1,0,0},8,0);
    REQUIRE(s.marks.size()==kMaxMarks);
    CHECK(s.marks.back().dent>0);
    CHECK(s.marks.back().p.x==.9f);
    CHECK(s.marks.front()==dent);
}

TEST_CASE("pieces lose hit points by the blows near them and come off", "[car_damage]") {
    State s; s.reset(make());
    const Pieces pc = pieces();
    // a mirror goes at a modest blow
    const uint16_t off = hit(s, pc, glm::vec3(-1.0f, 1.0f, -0.6f), glm::vec3(1.0f, 0.0f, 0.0f), 7.0f, 0.0f);
    CHECK((off & (1u << kMirrorL)) != 0);
    CHECK((s.lost & (1u << kMirrorL)) != 0);
    CHECK(s.hp[kBumperF] == piece_hp(kBumperF));           // the bumper is far from it
    // the bumper takes a few
    int blows = 0;
    while (!(s.lost & (1u << kBumperF)) && blows < 20) { hit(s, pc, glm::vec3(0.0f, 0.4f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 6.0f, 0.0f); ++blows; }
    CHECK(blows > 1);
    CHECK(blows < 20);
    CHECK(s.loose(kBumperF));
}

TEST_CASE("a crash bends the wheels' alignment only mildly", "[car_damage]") {
    State s; s.reset(make());
    const glm::vec3 wheel(-0.8f, 0.35f, -1.4f);
    CHECK(toe(s.cage, wheel) == 0.0f);
    for (int i = 0; i < 6; ++i) hit(s, pieces(), glm::vec3(-0.9f, 0.5f, -1.9f), glm::vec3(1.0f, 0.0f, 0.3f), 20.0f, 0.0f);
    const float t = toe(s.cage, wheel);
    CHECK(std::abs(t) > 0.0f);
    CHECK(std::abs(t) <= 0.035f + 1e-6f);
}

TEST_CASE("the wire carries a car's damage and nothing else", "[car_damage]") {
    State a; a.reset(make());
    hit(a, pieces(), glm::vec3(0.0f, 0.8f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 12.0f, 3.0f);
    hit(a, pieces(), glm::vec3(-1.0f, 1.0f, -0.6f), glm::vec3(1.0f, 0.0f, 0.0f), 8.0f, 0.0f);
    const std::vector<uint8_t> w = encode(a, vibe::net::kMaxCars - 1);
    CHECK(w.size() < 400);
    State b; b.reset(make());
    uint8_t car = 0;
    REQUIRE(decode(w.data(), w.size(), car, b));
    CHECK(car == vibe::net::kMaxCars - 1);
    CHECK(b.lost == a.lost);
    CHECK(b.gen == a.gen);
    REQUIRE(b.marks.size() == a.marks.size());
    for (size_t i = 0; i < a.cage.pos.size(); ++i) CHECK(glm::distance(a.cage.pos[i], b.cage.pos[i]) < 0.01f);
    for (size_t i = 0; i < a.marks.size(); ++i) {
        CHECK(glm::distance(a.marks[i].p, b.marks[i].p) < 0.02f);
        CHECK(std::abs(a.marks[i].scratch - b.marks[i].scratch) < 0.01f);
    }
    // damaged or cut short: refused
    CHECK(!decode(w.data(), w.size() - 1, car, b));
    std::vector<uint8_t> bad = w; bad[0] = 8;
    CHECK(!decode(bad.data(), bad.size(), car, b));
    State other; other.cage.rest.resize(12); other.cage.pos.resize(12);
    CHECK(!decode(w.data(), w.size(), car, other));
}

TEST_CASE("Remote pickup travel follows a folded rail and a bent knuckle", "[car_damage][hubstrike]") {
    State a; a.reset(make());
    const glm::vec3 centre(-.8f,.34f,-1.3f);
    const auto intact=a;
    a.hub_bend[0]={.6f,.2f,.15f};
    a.wheel_hp[0]=29;
    a.flat=1;
    CHECK(a.same_body_mesh(intact));
    const auto shift=a.wheel_shift(0,centre,.34f);
    CHECK(shift.x==Catch::Approx(.6f*.3f*.34f));
    for (size_t i=0;i<a.cage.pos.size();i+=4) a.cage.pos[i]+=glm::vec3(.11f,.06f,.09f);
    const auto moved=a.wheel_shift(0,centre,.34f);
    CHECK(moved.x>shift.x+.025f);
    CHECK(moved.z>shift.z+.02f);
    CHECK(moved.y==0);
    CHECK(a.wheel_shift(1,{.8f,.34f,-1.3f},.34f)==glm::vec3(0));
    CHECK_FALSE(a.same_body_mesh(intact));
    const auto packet=encode(a,1);
    State b=intact;
    uint8_t id=0;
    REQUIRE(decode(packet.data(),packet.size(),id,b));
    CHECK(glm::distance(b.wheel_shift(0,centre,.34f),moved)<.00001f);
    const auto previous=b;
    REQUIRE(decode(packet.data(),packet.size(),id,b));
    CHECK(b.same_body_mesh(previous));
    b.marks.emplace_back();
    CHECK_FALSE(b.same_body_mesh(previous));
    b.marks.clear();
    b.hp[kBumperF]=.25f*piece_hp(kBumperF);
    CHECK_FALSE(b.same_body_mesh(previous));
}

TEST_CASE("Driver handover keeps the tyre profile and flat spot in a full damage packet", "[car_damage][stint]") {
    State a; a.reset(make());
    a.marks.resize(kMaxMarks);
    for (int i=0;i<4;i++) {
        a.wheel_hp[i]=23; a.arm_peak[i]=.65f;
        a.hub_bend[i]={.4f,.1f,.2f};
        auto& h=a.history[i];
        h.tread=95; h.carcass=73; h.inner=20; h.outer=-5;
        h.lower=.56f; h.rod=1; h.spot.seed(6.f); h.failures=vibe::WheelHistory::shaft;
    }
    const auto bytes=encode(a,2);
    REQUIRE(bytes.front()==9);
    CHECK(bytes.size()<=vibe::net::Session::kMaxCarDamageBytes);
    State b; b.reset(make());
    uint8_t id=0;
    CHECK_FALSE(decode(bytes.data(),bytes.size()-1,id,b));
    REQUIRE(decode(bytes.data(),bytes.size(),id,b));
    for (auto& h:b.history) {
        CHECK(h.band(0)==115);
        CHECK(h.band(2)==90);
        CHECK(h.carcass==73);
        CHECK(h.failures==vibe::WheelHistory::shaft);
        CHECK(std::abs(h.spot.peak-6.f)<.2f);
        CHECK(h.rod==1);
        CHECK(std::abs(h.lower-.56f)<.04f);
        h.parked(60);
        CHECK(h.carcass<73);
    }
}

TEST_CASE("Long and tall vehicles keep their marks and window bits in the damage packet", "[car_damage][fleetdamage]") {
    State a;
    a.reset(make());
    a.windows=0x3f;
    a.marks.resize(kMaxMarks);
    for (auto& m:a.marks) m.p={.875f,1.25f,2.5f};
    const auto compact=encode(a,1);
    REQUIRE(compact[6]==0x3f);
    const auto first=compact.size()-11*kMaxMarks-(11+4*kWindows+4);
    CHECK(compact[first]==35);
    CHECK(compact[first+1]==50);
    CHECK(compact[first+2]==100);
    for (int axes:{0,1,2,3}) {
        CAPTURE(axes);
        auto& m=a.marks.front();
        m.p={.875f,(axes&1) ? 4.12f:1.25f,(axes&2) ? -6.48f:2.5f};
        a.marks.back().p={-.875f,m.p.y,-m.p.z};
        const auto packet=encode(a,1);
        CHECK(packet.size()==compact.size());
        CHECK(packet[6]==(0x3f|(axes<<6)));
        State copy;
        copy.reset(make());
        uint8_t id=0;
        REQUIRE(decode(packet.data(),packet.size(),id,copy));
        CHECK(copy.windows==0x3f);
        REQUIRE(copy.marks.size()==kMaxMarks);
        for (size_t i=0;i<copy.marks.size();++i) {
            const auto delta=glm::abs(a.marks[i].p-copy.marks[i].p);
            CHECK(delta.x<=.0126f);
            CHECK(delta.y<=.0251f);
            CHECK(delta.z<=.0313f);
        }
        REQUIRE(decode(compact.data(),compact.size(),id,copy));
        CHECK(copy.marks.front().p==glm::vec3(.875f,1.25f,2.5f));
    }
}

TEST_CASE("A full wreck fits the damage channel with all four wheel mounts", "[car_damage][hubstrike]") {
    State a; a.reset(make());
    a.marks.resize(kMaxMarks);
    a.marks[0].shortening=.0987f;
    a.marks.back().shortening=.14f;
    a.crack[2]=81; a.fire=2; a.fire_age=12.25f; a.flat=9;
    const auto legacy=encode(a,19);
    REQUIRE(legacy.front()==6);
    for (int w=0;w<4;++w) {
        a.hub_bend[w]=glm::normalize(glm::vec3(w-1.6f,.63f,2-w))*(1.f-.13f*w);
        a.wheel_hp[w]=17.125f+32.f*w;
        a.arm_peak[w]=.95f-.18f*w;
    }
    const auto full=encode(a,19);
    REQUIRE(full.front()==7);
    REQUIRE(full.size()==legacy.size()+33);
    CHECK(full.size()<=vibe::net::Session::kMaxCarDamageBytes);
    State b; b.reset(make());
    uint8_t id=0;
    REQUIRE(decode(full.data(),full.size(),id,b));
    CHECK(id==19);
    REQUIRE(b.marks.size()==kMaxMarks);
    CHECK(b.marks.front().shortening==Catch::Approx(.099f));
    CHECK(b.marks.back().shortening==Catch::Approx(.14f));
    CHECK(b.fire_age==a.fire_age);
    CHECK(b.crack[2]==a.crack[2]);
    CHECK(b.flat==a.flat);
    for (int w=0;w<4;++w) {
        CHECK(glm::length(b.hub_bend[w])<=1.000001f);
        CHECK(glm::distance(b.hub_bend[w],a.hub_bend[w])<.00003f);
        CHECK(std::abs(b.wheel_hp[w]-a.wheel_hp[w])<.30f);
        CHECK(std::abs(b.arm_peak[w]-a.arm_peak[w])<.002f);
    }

    // Rejected snapshots must not replace any previous wheel or body data.
    b.marks.clear(); b.gen=65535; id=32;
    const auto old=b.hub_bend[0];
    for (size_t n=0;n<full.size();++n) CHECK_FALSE(decode(full.data(),n,id,b));
    auto bad=full;
    bad.push_back(0);
    CHECK_FALSE(decode(bad.data(),bad.size(),id,b));
    bad=full;
    for (int k=0;k<3;++k) {
        bad[bad.size()-6+2*k]=255;
        bad[bad.size()-5+2*k]=127;
    }
    CHECK_FALSE(decode(bad.data(),bad.size(),id,b));
    bad=full;
    bad[5]|=0x80; // both present and detached
    CHECK_FALSE(decode(bad.data(),bad.size(),id,b));
    CHECK(id==32);
    CHECK(b.marks.empty());
    CHECK(b.gen==65535);
    CHECK(b.hub_bend[0]==old);
    REQUIRE(decode(legacy.data(),legacy.size(),id,b));
    REQUIRE(b.marks.size()==kMaxMarks);
    CHECK(b.marks.front().shortening==Catch::Approx(.099f));
    for (int w=0;w<4;++w) {
        CHECK(b.hub_bend[w]==glm::vec3(0));
        CHECK(b.arm_peak[w]==0);
        CHECK(b.wheel_hp[w]==kWheelHp);
    }
}

TEST_CASE("Wheel strength, a bent hub and a detached wheel travel independently", "[car_damage][hubstrike]") {
    State a; a.reset(make());
    const auto base=encode(a,1).size();
    a.wheel_hp[0]=.08f;
    a.hub_bend[1]={-.12f,.1f,.42f};
    a.lost=uint16_t(1u<<(kWheelBit+2));
    a.hub_bend[2]={.5f,-.2f,.4f};
    const auto p=encode(a,1);
    REQUIRE(p.size()==base+9);
    State b; b.reset(make());
    uint8_t id=0;
    REQUIRE(decode(p.data(),p.size(),id,b));
    CHECK(b.wheel_hp[0]>0);
    CHECK(b.wheel_hp[0]<.3f);
    CHECK(b.wheel_hp[1]==kWheelHp);
    CHECK(glm::distance(b.hub_bend[1],a.hub_bend[1])<.00003f);
    CHECK(b.hub_bend[2]==glm::vec3(0));
    CHECK(b.wheel_hp[2]==0);
    CHECK(b.lost==a.lost);
    CHECK(b.wheel_hp[3]==kWheelHp);
}

TEST_CASE("car shots puncture tyres, disable the engine and leave time to escape a fire", "[car_damage]") {
    State s; s.reset(make());
    Pieces pc = pieces();
    pc.wheel_r = 0.34f;
    pc.wheel[0] = { -0.8f, 0.34f, -1.45f }; pc.wheel[1] = { 0.8f, 0.34f, -1.45f };
    pc.wheel[2] = { -0.8f, 0.34f, 1.45f }; pc.wheel[3] = { 0.8f, 0.34f, 1.45f };
    // The flank takes local damage and stays cold.
    ShotOut o = shot(s, pc, { -0.9f, 0.9f, 0.2f }, { 1.0f, 0.0f, 0.0f });
    CHECK(o.tyre < 0); CHECK(!o.bay); CHECK(!o.ignited);
    REQUIRE(s.marks.size() == 1);
    CHECK(s.marks[0].scratch > 0.3f);
    CHECK(max_displacement(s.cage) < 1e-6f);
    for (int i=0; i<100; ++i) shot(s,pc,{-.9f,.9f,.2f},{1,0,0});
    CHECK(s.burn == 0.f);
    // the front left tyre
    o = shot(s, pc, { -0.9f, 0.40f, -1.45f }, { 1.0f, 0.0f, 0.0f });
    CHECK(o.tyre == 0);
    CHECK(s.flat == 1u);
    for (int i=0; i<20; ++i) shot(s,pc,{-.9f,.4f,-1.45f},{1,0,0});
    CHECK(s.burn == 0.f);
    CHECK(s.fuel_health_limit() == 1.f);
    auto engine_hit = [&] { return shot(s,pc,{0,1.2f,-1.9f},{0,-1,0}); };
    for (int n=1; n<=30; ++n) {
        o = engine_hit();
        REQUIRE(o.bay);
        CHECK(o.ignited == (n==30));
        if (n==12) {
            CHECK(s.fuel_health_limit() < vibe::car_engine::kSmoke);
            CHECK(s.fuel_health_limit() > vibe::car_engine::kDead);
        }
        if (n==25) {
            CHECK(s.fuel_health_limit() < vibe::car_engine::kDead);
            CHECK(s.fuel_health_limit() > vibe::crashfx::kFireDeadHealth);
            CHECK(s.burn < vibe::crashfx::kFuelIgnition);
        }
    }
    REQUIRE(s.burn == vibe::crashfx::kFuelIgnition);
    float age=0;
    vibe::live::advance_heat(s,pc,age,8);
    const float halfway=s.burn;
    for (int i=0; i<80; ++i) CHECK_FALSE(engine_hit().ignited);
    CHECK(s.burn == halfway);
    vibe::live::advance_heat(s,pc,age,7.9);
    REQUIRE_FALSE(s.exploded);
    vibe::live::advance_heat(s,pc,age,.2);
    REQUIRE(s.exploded);
    CHECK(s.fuel_health_limit() == 0.f);
    CHECK((s.lost & (1u << kBumperF)));
    CHECK((s.lost & (1u << (kWheelBit + 0))));
    CHECK(s.windows == uint8_t((1u << kWindows) - 1u));
    CHECK(max_displacement(s.cage) > 0.05f);
    CHECK(explode(s, pc) == 0);                     // (once)
    // the wire carries it
    const std::vector<uint8_t> w = encode(s, 3);
    State b; b.reset(make());
    uint8_t car = 0;
    REQUIRE(decode(w.data(), w.size(), car, b));
    CHECK(b.exploded); CHECK(b.flat == s.flat); CHECK(b.burn == Catch::Approx(1.0f).margin(0.01f));
}

TEST_CASE("pellets share the heat of a volley and reinforced cars take longer to ignite", "[car_damage]") {
    State s; s.reset(make());
    const auto pc=pieces();
    auto tank_hit = [&](float scale, float toughness=1.f) {
        return shot(s,pc,{0,.45f,1.5f},{0,0,-1},toughness,scale);
    };
    for (int i=0; i<vibe::rook::pellets; ++i) REQUIRE(tank_hit(.54f).tank);
    const float volley=s.burn;
    CHECK_FALSE(s.exploded);
    s.reset(make());
    tank_hit(1.f);
    CHECK(volley > s.burn);
    CHECK(volley < 2.f*s.burn);
    for (int n=2; n<=24; ++n) CHECK(tank_hit(1.f).ignited == (n==24));
    CHECK_FALSE(s.exploded);
    s.reset(make());
    for (int i=0; i<24; ++i) tank_hit(1.f,2.f);
    CHECK(s.burn == Catch::Approx(vibe::crashfx::kFuelIgnition*.5f));
    s.reset(make());
    for (int i=0; i<24; ++i) tank_hit(.8f);
    CHECK(s.burn < vibe::crashfx::kFuelIgnition);
}

TEST_CASE("network heat preserves which side of ignition the tank is on", "[car_damage]") {
    State s,b;
    s.reset(make());
    b.reset(make());
    for (const float heat : {vibe::crashfx::kFuelIgnition-.001f, vibe::crashfx::kFuelIgnition}) {
        s.burn=heat;
        const auto packet=encode(s,3);
        uint8_t id=0;
        REQUIRE(decode(packet.data(),packet.size(),id,b));
        CHECK((b.burn>=vibe::crashfx::kFuelIgnition)==(heat>=vibe::crashfx::kFuelIgnition));
    }
}

TEST_CASE("the pieces' rule finds bumpers, bonnet, mirrors and doors", "[car_damage]") {
    Shape s;
    s.lo = { -1.0f, 0.15f, -2.35f }; s.hi = { 1.0f, 1.45f, 2.5f }; s.hull_x = 0.93f;
    s.wheel[0] = { -0.8f, 0.34f, -1.45f }; s.wheel[1] = { 0.8f, 0.34f, -1.45f };
    s.wheel[2] = { -0.8f, 0.34f, 1.45f }; s.wheel[3] = { 0.8f, 0.34f, 1.45f };
    s.wheel_r = 0.34f; s.seat = { -0.37f, 1.0f, 0.03f }; s.steering_hub = { -0.37f, 0.85f, -0.4f };
    s.bonnet_y = 0.80f;
    CHECK(piece_of(s, { 0.0f, 0.35f, -2.25f }) == kBumperF);
    CHECK(piece_of(s, { 0.0f, 0.35f, 2.45f }) == kBumperR);
    CHECK(piece_of(s, { 0.0f, 0.78f, -1.4f }) == kBonnet);
    CHECK(piece_of(s, { -1.0f, 0.95f, -0.5f }) == kMirrorL);
    CHECK(piece_of(s, { 1.0f, 0.95f, -0.5f }) == kMirrorR);
    CHECK(piece_of(s, { -0.9f, 0.7f, 0.0f }) == kDoorL);
    CHECK(piece_of(s, { 0.0f, 1.4f, 0.3f }) == kFixed);   // the roof
    CHECK(piece_of(s, { 0.0f, 0.65f, -2.25f }) == kGrille);
    CHECK(piece_of(s, { 0.80f, 0.65f, -2.25f }) == kFixed); // the lamps beside the grille
    CHECK(piece_of(s, { -0.80f, 0.65f, -2.25f }) == kFixed);
}

// ---- what is behind a piece that came off (engine/car_inner_parts.h, 2026-12-09): a few real parts, never out of
// the car's outline - within the piece's bounds across and along the car, under a lid's lowest point, never past a
// bumper's face.
#include "engine/car_inner_parts.h"

TEST_CASE("inner parts: real parts behind each piece, none sticking out of the outline", "[car_damage]") {
    using namespace vibe;
    car_inner::In base;
    base.wheel[0] = { -0.78f, 0.33f, -1.35f }; base.wheel[1] = { 0.78f, 0.33f, -1.35f };
    base.wheel[2] = { -0.78f, 0.33f, 1.35f };  base.wheel[3] = { 0.78f, 0.33f, 1.35f };
    base.wheel_r = 0.33f; base.wheel_w = 0.21f;
    struct P { int piece; glm::vec3 lo, hi; };
    const P pieces[] = {
        { car_damage::kBumperF, { -0.90f, 0.18f, -2.35f }, { 0.90f, 0.55f, -2.05f } },
        { car_damage::kBumperR, { -0.90f, 0.20f,  2.05f }, { 0.90f, 0.58f,  2.35f } },
        { car_damage::kBonnet,  { -0.75f, 0.78f, -2.05f }, { 0.75f, 0.98f, -0.85f } },
        { car_damage::kBoot,    { -0.70f, 0.86f,  1.40f }, { 0.70f, 1.02f,  2.20f } },
        { car_damage::kWingL,   { -0.92f, 0.40f, -2.05f }, { -0.70f, 0.90f, -0.85f } },
        { car_damage::kWingR,   {  0.70f, 0.40f, -2.05f }, {  0.92f, 0.90f, -0.85f } },
        { car_damage::kDoorL,   { -0.93f, 0.35f, -0.80f }, { -0.86f, 1.05f,  0.30f } },
        { car_damage::kDoorR,   {  0.86f, 0.35f, -0.80f }, {  0.93f, 1.05f,  0.30f } },
    };
    for (const P& p : pieces) {
        INFO("piece " << car_damage::piece_name(p.piece));
        car_inner::In in = base; in.piece = p.piece; in.lo = p.lo; in.hi = p.hi;
        const car_inner::Mesh m = car_inner::build(in);
        REQUIRE(!m.empty());
        CHECK(m.idx.size() % 3 == 0);
        const bool lid = p.piece == car_damage::kBonnet || p.piece == car_damage::kBoot;
        const bool bumper = p.piece == car_damage::kBumperF || p.piece == car_damage::kBumperR;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& q : m.p) { lo = glm::min(lo, q); hi = glm::max(hi, q); }
        CHECK(lo.x >= p.lo.x - 1e-4f);
        CHECK(hi.x <= p.hi.x + 1e-4f);
        CHECK(hi.y <= (lid ? p.lo.y : p.hi.y) + 1e-4f);
        if (bumper) {      // (into the body behind it at most a quarter metre; never past its face)
            if (p.piece == car_damage::kBumperF) { CHECK(lo.z >= p.lo.z - 1e-4f); CHECK(hi.z <= p.hi.z + 0.25f); }
            else { CHECK(hi.z <= p.hi.z + 1e-4f); CHECK(lo.z >= p.lo.z - 0.25f); }
        } else { CHECK(lo.z >= p.lo.z - 1e-4f); CHECK(hi.z <= p.hi.z + 1e-4f); }
        if (lid) CHECK(lo.y >= p.lo.y - 0.6f);      // (not down through the floor)
        for (const glm::vec3& nn : m.n) CHECK(std::abs(glm::length(nn) - 1.0f) < 1e-3f);
    }
    car_inner::In mirror = base; mirror.piece = car_damage::kMirrorL; mirror.lo = { -1.0f, 1.0f, -0.9f }; mirror.hi = { -0.9f, 1.1f, -0.8f };
    CHECK(car_inner::build(mirror).empty());
}

// 2026-12-13: the fire's flames, embers, smoke and light are placed by the box as built; on_crushed moves them with
// the cage, so after a front crush of d they burn inside the crumpled nose, not in the air ahead of it.
TEST_CASE("on_crushed: the fire's points stay behind a crushed nose", "[car_damage][crashfx]") {
    const glm::vec3 lo(-0.9f, 0.2f, -2.2f), hi(0.9f, 1.6f, 2.2f);
    const float len = hi.z - lo.z;
    const float spots[] = { 0.05f, 0.10f, 0.12f, 0.17f, 0.18f, 0.22f, 0.25f, 0.30f };      // (car_crashfx.cpp: grille, open bay, under the nose, light, embers, bonnet edge)
    for (float d : { 0.1f, 0.3f, 0.5f }) {
        Cage c = make();
        for (int s = 0; s < c.stations; ++s) {      // (the front crumples: d at the nose, fading over the first three stations)
            const float k = std::max(0.0f, 1.0f - float(s) / 3.0f);
            for (int q = 0; q < 4; ++q) c.pos[size_t(4 * s + q)].z += d * k;
        }
        float nose = 1e9f;
        for (int q = 0; q < 4; ++q) nose = std::min(nose, c.pos[size_t(q)].z);
        for (float f : spots) {
            const glm::vec3 p = on_crushed(c, glm::vec3(0.0f, 1.0f, lo.z + f * len));
            CHECK(p.z >= nose - 0.06f);                         // (inside the crushed front, within the grille's own margin)
            CHECK(p.z >= lo.z + f * len + 0.5f * d * (f < 0.2f ? 1.0f : 0.0f) - 1e-4f);      // (and moved back with it)
        }
        CHECK(on_crushed(c, glm::vec3(0.0f, 1.0f, hi.z - 0.1f)).z == Catch::Approx(hi.z - 0.1f));      // (the tail is untouched)
    }
    // a real blow at the nose, as the crash does it
    Cage c = make();
    push(c, glm::vec3(0.0f, 0.7f, lo.z), glm::vec3(0.0f, 0.0f, 1.0f), 0.4f, 1.0f);
    settle(c, glm::vec3(0.0f, 0.7f, lo.z), 1.0f);
    float nose = 1e9f;
    for (int q = 0; q < 4; ++q) nose = std::min(nose, c.pos[size_t(q)].z);
    for (float f : spots) CHECK(on_crushed(c, glm::vec3(0.0f, 1.0f, lo.z + f * len)).z >= nose - 0.06f);
    // a rear hit moves the back end forward and leaves the nose
    Cage r = make();
    for (int q = 0; q < 4; ++q) r.pos[size_t(4 * (r.stations - 1) + q)].z -= 0.4f;
    CHECK(on_crushed(r, glm::vec3(0.0f, 1.0f, lo.z + 0.05f * len)).z == Catch::Approx(lo.z + 0.05f * len));
    CHECK(on_crushed(r, glm::vec3(0.0f, 1.0f, hi.z)).z == Catch::Approx(hi.z - 0.4f));
}

// Seen on film, 2027-01-01: shots over the bonnet broke the windscreen - its box reaches half a metre ahead of its upper edge.
TEST_CASE("a round over the bonnet does not go through the raked windscreen", "[car_damage][glass]") {
    namespace cd = vibe::car_damage;
    const glm::vec3 lo(-0.6f, 0.95f, -0.95f), hi(0.6f, 1.40f, -0.25f);      // (the nose at -z: its foot is ahead, its top behind)
    CHECK_FALSE(cd::pane_crossed(cd::kWinFront, lo, hi, { 0.6f, 1.25f, -0.80f }, { -0.6f, 1.25f, -0.80f }));      // across, over its foot
    CHECK(cd::pane_crossed(cd::kWinFront, lo, hi, { 0.0f, 1.20f, -0.95f }, { 0.0f, 1.15f, -0.25f }));             // in from ahead
    CHECK(cd::pane_crossed(cd::kWinFront, lo, hi, { 0.3f, 1.40f, -0.60f }, { 0.3f, 0.95f, -0.60f }));             // down through it
    CHECK_FALSE(cd::pane_crossed(cd::kWinRear, lo + glm::vec3(0, 0, 1.6f), hi + glm::vec3(0, 0, 1.6f), { 0.6f, 1.30f, 1.20f }, { -0.6f, 1.30f, 1.20f }));
    CHECK(cd::pane_crossed(cd::kWinDoorL, lo, hi, { 0.6f, 1.25f, -0.80f }, { -0.6f, 1.25f, -0.80f }));            // (a side window stands upright: its box is the pane)
}
