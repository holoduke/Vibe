#include <catch2/catch_test_macros.hpp>
#include "engine/speedboat.h"
#include "engine/speedboat_wake.h"
#include "game/level.h"

// Exercise the actual water and particle clipping rule with the same
// frames the draw path packs, including the distance bounds in their w's.
namespace deck_test {
using glm::vec3;
using glm::mix;
using glm::smoothstep;
using std::abs;
using std::max;
using std::pow;
struct Scene { glm::vec4 boat_hulls[3*vibe::speedboat::kHulls]{}; } scene;
#include "../shaders/speedboat_hull.glsl"
}

namespace {
using namespace vibe;
using namespace vibe::speedboat;
constexpr float kDt = 1.0f / 120.0f, kSea = 20.9f;
auto deep = [](float, float) { return Sea{ kSea, {}, -10.0f }; };
struct Run {
    PhysicsWorld world; Boat b;
    Run() { b.berth = { 0, kSea, 0 }; b.go_home(kSea); REQUIRE(b.spawn(world)); }
    template <class S> void go(float s, S&& sea) { for (int i = 0; i < int(s / kDt); ++i) { b.step(world, kDt, sea); world.step(kDt); } }
    float yaw() const { const auto f = b.ahead(); return std::atan2(f.x, -f.z); }
};

TEST_CASE("speedboat: water and foam stay outside the cockpit as the drawn hull heels and pitches", "[boat][wake]") {
    using deck_test::scene;
    using deck_test::speedboat_dry;
    const vec3 eye(2350,22,4460);
    auto dry=[&](vec3 at){return speedboat_dry(at,glm::distance(at,eye));};
    scene={};
    CHECK_FALSE(dry(eye));
    for (int i=0;i<kHulls;++i) {
        Boat b;
        b.place(eye+vec3(i*9.f,-1.5f,-i*8.f),i*1.35f);
        b.body=glm::rotate(b.body,.22f*i,vec3(0,0,1));
        b.body=glm::rotate(b.body,-.11f*i,vec3(1,0,0));
        CHECK_FALSE(dry(b.point({0,0,1})));
        add_drawn_hull(scene.boat_hulls,b.body,eye);
        for (float z:{-.59f,.42f,1.4f,2.61f,3.38f})
            for (float x:{-.76f,0.f,.76f})
                for (float y:{-.02f,.06f,.38f,.76f})
                    CHECK(dry(b.point({x,y,z})));
        CHECK(dry(b.point({0,.91f,-2.5f})));
        CHECK_FALSE(dry(b.point({.78f,.8f,-2.5f}))); // beside the tapered bow
        CHECK_FALSE(dry(b.point({0,0,3.46f})));     // just aft of the transom
        CHECK_FALSE(dry(b.point({0,-.45f,0})));    // below the keel
        for (float x:{-1.19f,1.19f}) CHECK_FALSE(dry(b.point({x,0,0})));
        for (int j=0;j<2;++j) CHECK_FALSE(dry(b.prop_centre(j)));
    }
    CHECK(dry(eye+vec3(0,-1.5f,1))); // filling later frames preserves the nearest one
    scene={};
    add_drawn_hull(scene.boat_hulls,glm::translate(mat4(1.f),eye+vec3(kDrawn+5.f,0,0)),eye);
    CHECK(scene.boat_hulls[0].w==0.f);
}

TEST_CASE("speedboat: hull and propeller couple independently to the water", "[boat][wake]") {
    Boat b;
    WakeSource s{};
    b.id=1; b.v={0,0,-18.f};
    REQUIRE_FALSE(wake_source(b,s)); // tied up
    b.moored=false;
    REQUIRE(wake_source(b,s));
    CHECK(s.hull.w==-1.f);
    CHECK(s.motion.y==-18.f);
    CHECK(s.motion.z==1.f);
    CHECK(s.props[0].z==0.f); // coasting
    CHECK(s.props[1].z==0.f);
    b.v={}; b.push=-.45f; b.swing=.3f; b.rpm=.55f;
    REQUIRE(wake_source(b,s));
    CHECK(s.props[0].z==-.45f);
    CHECK(s.shape.z>0.f);
    CHECK(s.shape.w>0.f);
    b.immersion[0]=b.immersion[1]=0.f;
    CHECK_FALSE(wake_source(b,s));
    b.wet=0.f; b.v={4,2,10};
    CHECK_FALSE(wake_source(b,s)); // airborne
}

TEST_CASE("speedboat: each propeller turns on the shaft of its own steered motor", "[boat]") {
    const auto groups=game::load_mesh_groups(VIBE_SOURCE_DIR "/assets/boats/speedboat.mesh");
    Boat b; b.place({3,5,7},1.24f); b.swing=kSwing; b.push=.7f; b.rpm=.6f; b.moored=false; b.id=1;
    WakeSource s{};
    REQUIRE(wake_source(b,s));
    for (int j=0;j<2;++j) {
        const mat4 motor=motor_pose(j,b.swing);
        const mat4 shaft=prop_pose(j,motor,1.57079633f);
        const auto transform=[](mat4 m, vec3 p){ return vec3(m*glm::vec4(p,1)); };
        CHECK(glm::distance(transform(motor,pin(j)),pin(j))<1e-5f);
        const vec3 centre=transform(b.body*shaft,hub(j));
        CHECK(glm::distance(centre,b.prop_centre(j))<1e-5f);
        CHECK(glm::distance(vec2(centre.x,centre.z),vec2(s.hull)+vec2(s.props[j]))<1e-5f);
        CHECK(glm::distance(vec3((b.body*shaft)[2]),b.shaft_axis())<1e-5f);
        const vec3 tip=transform(shaft,hub(j)+vec3(kBladeRadius,0,0));
        CHECK(std::abs(tip.y-hub(j).y-(j ? -kBladeRadius : kBladeRadius))<1e-5f);
        bool cowl=false, blades=false;
        for (const auto& g:groups) {
            if (g.name==(j ? "motorR.cowl" : "motorL.cowl")) cowl=true;
            if (g.name!=(j ? "propR.steel" : "propL.steel")) continue;
            float radius=0.f, axial=0.f;
            for (const auto& vert:g.mesh.verts) {
                const vec3 q=vert.p-hub(j);
                radius=std::max(radius,glm::length(vec2(q)));
                axial=std::max(axial,std::abs(q.z));
            }
            CHECK(std::abs(radius-kBladeRadius)<.001f);
            CHECK(axial<.08f);
            blades=true;
        }
        CHECK(cowl); CHECK(blades);
    }
}

TEST_CASE("speedboat: neutral, reverse, a dry propeller and a submerged pair at rest", "[boat]") {
    Boat b; b.id=1; b.moored=false; b.rpm=.5f;
    WakeSource s{};
    CHECK(b.shaft_rpm()==0.f);
    CHECK_FALSE(wake_source(b,s));
    b.push=.4f;
    b.sample_props([](float x,float){ return Sea{x<0 ? -1.f : 0.f,{},-5.f}; },true);
    REQUIRE(wake_source(b,s));
    CHECK(s.props[0].z==0.f);
    CHECK(s.props[1].z>0.f);
    CHECK(s.props[1].z*s.shape.w>0.f); // water aft, even at zero hull speed
    const float ahead=b.shaft_rpm();
    CHECK(ahead>0.f);
    b.push=-.4f;
    b.sample_props([](float,float){ return Sea{0,{},-5.f}; },true);
    REQUIRE(wake_source(b,s));
    CHECK(s.props[0].z*s.shape.w<0.f);
    CHECK(s.props[1].z*s.shape.w<0.f);
    CHECK(b.shaft_rpm()==-ahead);
    float phase=advance_shaft(0.f,ahead,kDt);
    CHECK(std::abs(phase)>.01f);
    CHECK(std::abs(advance_shaft(phase,b.shaft_rpm(),kDt))<1e-5f);
    b.sample_props([](float,float){return Sea{0.f,{},.01f};},true);
    CHECK_FALSE(wake_source(b,s));
    CHECK(b.shaft_rpm()<0.f); // free spin
    b.moored=true;
    CHECK(b.shaft_rpm()==0.f);
}

TEST_CASE("speedboat: the wake follows a turn, scrolls with the grid and dies away", "[boat][wake]") {
    WakeArea area;
    const glm::vec2 org(2200.f,4400.f);
    const auto at=[&](int x,int y){return area.mask[(y*32+x)/4][x%4];};
    for (int i=0;i<60;++i) {
        area.begin(.04f);
        const auto p=glm::vec2(8.f+std::max(0,i-30)*.25f,8.f+std::min(i,30)*.25f);
        area.mark(0,org+p*WakeArea::tile);
        area.cover(org);
        REQUIRE(area.active);
        CHECK(at(int(p.x),int(p.y))>0.f);
        CHECK(at(31,31)==0.f);
    }
    CHECK(at(8,8)>0.f);
    CHECK(at(8,15)>0.f);
    area.begin(.05f);
    area.cover(org+glm::vec2(4,0)*WakeArea::tile);
    CHECK(at(4,8)>0.f);
    CHECK(at(11,15)>0.f);
    area.begin(WakeArea::kLast+.1f);
    area.cover(org);
    CHECK_FALSE(area.active);
    CHECK(at(4,8)==0.f);
}

TEST_CASE("speedboat: idle berths sleep before moving and occupied boats", "[boat][physics]") {
    Run r;
    CHECK(r.b.in_range(180,false,false));
    CHECK_FALSE(r.b.in_range(201,false,false));
    int samples=0;
    auto sample=[&](float x,float z) { ++samples; return deep(x,z); };
    for (int i=0;i<120;++i) {
        r.b.step(r.world,kDt,sample,105.f);
        r.world.step(kDt);
    }
    CHECK(samples==15*8);
    CHECK(std::abs(r.b.body[3].y-kSea)<.08f);
    r.b.release(r.world);
    CHECK_FALSE(r.b.in_range(180,false,false));
    CHECK(r.b.in_range(140,false,false));
    CHECK(r.b.in_range(399,false,true));
    CHECK(r.b.in_range(900,true,false));
    r.b.moored=false;
    CHECK(r.b.in_range(399,false,false));
    REQUIRE(r.b.spawn(r.world));
    samples=0;
    for (int i=0;i<120;++i) {
        r.b.step(r.world,kDt,sample,300.f);
        r.world.step(kDt);
    }
    CHECK(samples==60*8);
}

TEST_CASE("speedboat: it floats level on its waterline and stays at its berth", "[boat]") {
    Run r; r.go(8.0f, deep);
    CAPTURE(r.b.body[3].y, r.b.body[0].y, r.b.body[2].y);
    CHECK(std::abs(r.b.body[3].y - kSea) < 0.06f);
    CHECK(std::abs(r.b.body[0].y) < 0.02f);
    CHECK(std::abs(r.b.body[2].y) < 0.05f);
    CHECK(glm::length(vec2(r.b.body[3].x, r.b.body[3].z)) < 0.05f);
}
TEST_CASE("speedboat: flat out it planes at about ninety kilometres an hour, straight and steady", "[boat]") {
    Run r; r.b.moored = false; r.b.in.throttle = 1.0f; r.go(16.0f, deep);
    CAPTURE(r.b.speed(), r.b.body[3].y, r.b.body[2].y, r.b.w.x, r.yaw());
    CHECK(r.b.speed() > 21.0f); CHECK(r.b.speed() < 29.0f);
    CHECK(r.b.body[3].y > kSea + 0.05f);                       // risen
    CHECK(r.b.body[3].y < kSea + 0.6f);
    CHECK(-r.b.body[2].y > -0.02f); CHECK(-r.b.body[2].y < 0.2f);      // the bow a little up
    CHECK(std::abs(r.yaw()) < 0.05f);
    CHECK(std::abs(r.b.w.x) < 0.1f);                           // (no porpoising)
    r.b.in.throttle = 0.0f; r.go(12.0f, deep);
    CHECK(r.b.speed() < 3.0f);
}
TEST_CASE("speedboat: the wheel to the right turns it right, leaning in, both slowly and fast", "[boat]") {
    for (float thr : { 0.3f, 1.0f }) {
        Run r; r.b.moored = false; r.b.in.throttle = thr; r.go(8.0f, deep);
        const float y0 = r.yaw(); r.b.in.steer = 1.0f; r.go(1.5f, deep);
        const float turned = std::remainder(r.yaw() - y0, 6.2831853f);
        CAPTURE(thr, turned, r.b.body[0].y, r.b.speed(), r.b.w.y);
        CHECK(turned > 0.35f); CHECK(turned < 2.6f);
        if (thr == 1.0f) { CHECK(r.b.body[0].y < -0.03f); CHECK(r.b.body[0].y > -0.6f); }      // the right side down
        CHECK(r.b.body[1].y > 0.7f);
        r.go(10.0f, deep); CHECK(r.b.body[1].y > 0.7f);         // (held over: it circles, it does not capsize)
    }
}
TEST_CASE("speedboat: it goes astern, and a beach stops it", "[boat]") {
    Run r; r.b.moored = false; r.b.in.throttle = -1.0f; r.go(6.0f, deep);
    CHECK(r.b.speed() < -1.5f);
    Run s; s.b.moored = false; s.b.in.throttle = 1.0f;
    auto beach = [](float, float z) { return Sea{ kSea, {}, kSea - 6.0f + 0.05f * std::max(0.0f, -z - 60.0f) }; };      // 1 in 20, from 60 m out
    s.go(40.0f, beach);
    CAPTURE(s.b.speed(), s.b.body[3].z, s.b.body[3].y);
    CHECK(std::abs(s.b.speed()) < 1.0f); CHECK(s.b.aground); CHECK(s.b.body[1].y > 0.8f);
    CHECK(s.b.body[3].z > -215.0f);                            // (not up the dunes)
}
TEST_CASE("speedboat: it stays whole over waves and comes upright after a capsize", "[boat]") {
    Run r; r.b.moored = false; r.b.in.throttle = 1.0f;
    auto waves = [](float x, float z) { return Sea{ kSea + 0.35f * std::sin(0.35f * z) + 0.12f * std::sin(0.8f * x), {}, -10.0f }; };
    float top = 0.0f;
    for (int i = 0; i < 40; ++i) { r.go(0.5f, waves); top = std::max(top, r.b.body[3].y - kSea); REQUIRE(r.b.body[1].y > 0.5f); }
    CAPTURE(top, r.b.speed()); CHECK(top < 2.5f); CHECK(r.b.speed() > 12.0f); CHECK(r.b.slam > 0.0f);
    r.b.in = {}; r.go(6.0f, deep);
    r.world.set_body_pose_h(r.b.handle, vec3(r.b.body[3]), glm::angleAxis(3.14f, vec3(0, 0, 1)), true);
    r.go(8.0f, deep); CHECK(r.b.body[1].y > 0.95f);
}
TEST_CASE("speedboat: it does not pass through another boat, and a ship pushes it aside", "[boat]") {
    Run r; Boat o; o.berth = { 0, kSea, -30 }; o.go_home(kSea); o.moored = false; REQUIRE(o.spawn(r.world));
    r.b.moored = false; r.b.in.throttle = 0.5f;
    for (int i = 0; i < 960; ++i) { r.b.step(r.world, kDt, deep); o.step(r.world, kDt, deep); r.world.step(kDt); }
    CHECK(glm::distance(vec3(r.b.body[3]), vec3(o.body[3])) > 1.8f);
    CHECK(o.body[3].z < -31.0f);
    Run s; s.b.moored = false;
    for (int i = 0; i < 1200; ++i) { const float x = -20.0f + 2.0f * float(i) * kDt; s.b.step(s.world, kDt, deep); s.b.keep_out(s.world, kDt, { x, kSea, 0 }, { 10, 5 }, { 2, 0 }); s.world.step(kDt); }
    CHECK(s.b.body[3].x > 7.0f);
}
}

#include "engine/net/net_state.h"
#include "npc/npc.h"
TEST_CASE("speedboat: its state travels among the aircraft and nothing else does", "[boat][net]") {
    static_assert(vibe::net::kMaxBoats == vibe::speedboat::kCount);
    vibe::net::PlaneState s;
    s.fwd[2] = -1.0f; s.up[1] = 1.0f;
    using namespace vibe::speedboat;
    Boat b, copy; b.moored=copy.moored=false;
    for (float gear:{-.45f,0.f,.6f}) for (float steer:{-kSwing,0.f,kSwing}) {
        b.push=gear; b.swing=steer;
        s.flags=vibe::net::kPlanePiloted|b.drive_flags();
        const auto packet=vibe::net::unpack_plane(vibe::net::pack_plane(s));
        CHECK((packet.flags&vibe::net::kPlanePiloted)!=0);
        copy.read_drive(packet.flags);
        CHECK(std::abs(copy.swing-steer)<1e-5f);
        CHECK(std::abs(copy.push-gear)<1e-5f);
    }
    for (int i = 0; i < vibe::net::kMaxBoats; ++i) {
        s.plane = uint8_t(vibe::net::kBoatFirst + i);
        const auto back = vibe::net::unpack_plane(vibe::net::pack_plane(s));
        CHECK(back.plane == s.plane);
        CHECK(vibe::net::plane_is_sane(back));
    }
    s.plane = uint8_t(vibe::net::kBoatFirst + vibe::net::kMaxBoats);
    CHECK_FALSE(vibe::net::plane_is_sane(s));
    s.plane = uint8_t(vibe::net::kBoatFirst - 1);
    CHECK_FALSE(vibe::net::plane_is_sane(s));
}

TEST_CASE("speedboat: Gannet Rock's two lie inside its piers, bows to the channel, in reach of the boards", "[boat][gannet]") {
    using namespace vibe::speedboat;
    int n = 0;
    for (const Berth& q : kBerth) {
        if (q.port.x != kGannet.x) continue;
        ++n;
        // (tools/gannet/make_gannet.py pier: 14.23 .. 17.77 m either side of the quay's middle, its piles' inner faces at 14.05, 32 m out from x -51)
        CHECK(std::abs(q.z) + 0.5f * kBeam < 14.05f);
        CHECK(14.4f - std::abs(q.z) < kReach);
        CHECK(q.x + 0.5f * kLength + 0.7f < -61.0f);       // clear of the slipway
        CHECK(q.x - 0.5f * kLength > -83.0f);
        Boat b; b.berth = q.at(); b.berth_yaw = q.yaw; b.go_home(19.9f);
        CHECK(b.ahead().x < -0.99f);
        CHECK(beside(b.body, { q.at().x, 21.4f + 1.6f, q.port.z + (q.z > 0 ? 14.6f : -14.6f) }) < kReach);
    }
    CHECK(n == 2);
}

TEST_CASE("speedboat: the one at the river jetty lies along its north side, in reach of the boards", "[boat][river_jetty]") {
    using namespace vibe::speedboat;
    const Berth& q = kBerth[kCount - 1];
    REQUIRE(q.port.x == kRiver.x);
    // (tools/river_jetty/make_river_jetty.py: boards 19 m out, 1.1 m either side, the piles' outer faces at 1.33)
    CHECK(-q.z - .5f * kBeam > 1.33f);
    CHECK(q.x + .5f * kLength < 19.f);
    Boat b; b.berth = q.at(); b.berth_yaw = q.yaw; b.go_home(19.9f);
    CHECK(b.ahead().x > .99f);
    CHECK(beside(b.body, { q.at().x, kRiver.y + 1.6f, kRiver.z - .8f }) < kReach);
    for (int i = 0; i + 1 < kCount; ++i) CHECK(glm::distance(kBerth[i].at(), q.at()) > 2.f * kDrawn);      // (never more than kHulls about one place)
}

TEST_CASE("speedboat: one boards from the jetty over it, not from the next berth", "[boat]") {
    using namespace vibe::speedboat;
    glm::mat4 body(1.0f);      // (lying along z, the jetty's edge 1.85 m from her keel and 4.2 m over the water)
    CHECK(beside(body, { 2.4f, 4.2f, 0.0f }) < kReach);
    CHECK(beside(body, { 2.4f, 5.9f, 2.0f }) < kReach);      // (measured to the eye)
    CHECK(beside(body, { 2.4f, 3.2f, 9.0f }) > kReach);
    CHECK(beside(body, { 2.4f, 9.0f, 0.0f }) > kReach);
}

TEST_CASE("the harbour has its trades at work: a welder, a fitter, a painter", "[npc][harbor]") {
    using namespace vibe;
    npc::World w;
    w.configure_town("", {}, 0);
    REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav", glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/harbor/harbor.nav", glm::vec3(1000, 0, 0)));
    w.populate(20261222u);
    w.set_time_of_day(11.0f);
    int seen[3]{};
    for (int i = 0; i < 60 * 600; ++i) {
        w.set_eyes({ glm::vec3(1030, 2, -30) });
        w.update(1.0f / 60.0f);
        if (i % 60) continue;
        for (const auto& v : w.state()) if (!v.hidden && v.kind == npc::Kind::Person && v.pose == npc::Pose::Work && v.style >= npc::kWorkWeld && v.style <= npc::kWorkPaint) ++seen[v.style - npc::kWorkWeld];
    }
    CAPTURE(seen[0], seen[1], seen[2]);
    CHECK(seen[0] > 20); CHECK(seen[1] > 20); CHECK(seen[2] > 20); CHECK(seen[0] + seen[1] + seen[2] > 600);
    CHECK(w.sane());
}
