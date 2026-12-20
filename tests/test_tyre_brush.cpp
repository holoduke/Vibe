// The brush tyre (src/engine/tyre_brush.h): its curves, its limits, its memory, its standstill; the
// stability helper; and the cage-driven car on it against the tyre before it ("[tyre_bench]": numbers
// printed, the few that must hold checked).
#include "engine/cage_car.h"
#include "engine/car_damage.h"
#include "engine/tyre_brush.h"

#include <catch2/catch_test_macros.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace vibe;

namespace {
const tyre::Surface kRoadS;
// the steady tyre at 20 m/s: across (tan of the slip angle), along (slip ratio)
tyre::Out lat(const tyre::Params& p, float ta, float load = 4000.0f, const tyre::Surface& s = kRoadS) { return tyre::force(p, s, load, 0.0f, ta, 0.0f, 20.0f * ta); }
tyre::Out lon(const tyre::Params& p, float k, float load = 4000.0f, const tyre::Surface& s = kRoadS) { return tyre::force(p, s, load, k, 0.0f, -20.0f * k, 0.0f); }
}  // namespace

TEST_CASE("the brush tyre: no slip, no force", "[tyre]") {
    tyre::Params p;
    const tyre::Out o = tyre::force(p, kRoadS, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(o.fx == 0.0f); CHECK(o.fy == 0.0f); CHECK(o.mz == 0.0f);
    CHECK(o.hold == 1.0f);
    CHECK(o.patch > 0.10f); CHECK(o.patch < 0.35f);
    // no load: nothing, and nothing holds
    const tyre::Out a = tyre::force(p, kRoadS, 0.0f, 0.1f, 0.1f, -2.0f, 2.0f);
    CHECK(a.fx == 0.0f); CHECK(a.fy == 0.0f); CHECK(a.hold == 0.0f);
}

TEST_CASE("the brush tyre: each pure-slip curve rises to a peak and falls after it", "[tyre]") {
    tyre::Params p;
    {   // across
        float peak = 0.0f, at = 0.0f, prev_hold = 1.0f;
        for (int i = 1; i <= 100; ++i) {
            const float ta = 0.01f * float(i);
            const tyre::Out o = lat(p, ta);
            CHECK(o.fy < 0.0f);                                 // (against the patch's speed across)
            CHECK(o.hold <= prev_hold + 1e-6f);                 // (more slip: never more of the patch holding)
            prev_hold = o.hold;
            if (-o.fy > peak) { peak = -o.fy; at = ta; }
        }
        CHECK(at > 0.04f); CHECK(at < 0.20f);                   // (the peak at 2.5 .. 11 degrees)
        CHECK(peak > 0.90f * 4000.0f); CHECK(peak <= 1.0f * 4000.0f + 1.0f);
        CHECK(-lat(p, 1.0f).fy < 0.97f * peak);                 // (sliding flat out: clearly under the peak)
        CHECK(-lat(p, 1.0f).fy > 0.70f * peak);                 // (but a tyre, not ice)
        CHECK(lat(p, 1.0f).hold == 0.0f);
        // (a small slip: the cornering stiffness asked for, within a tenth - the load's hump is not quite the even spread the stiffness is sized by)
        CHECK(-lat(p, 0.01f).fy / (0.01f * 4000.0f) > 0.85f * p.stiff_lat);
        CHECK(-lat(p, 0.01f).fy / (0.01f * 4000.0f) < 1.10f * p.stiff_lat);
    }
    {   // along, driven and braked
        for (float sign : { 1.0f, -1.0f }) {
            float peak = 0.0f, at = 0.0f;
            for (int i = 1; i <= 100; ++i) {
                const float k = 0.01f * float(i);
                const float f = sign * lon(p, sign * k).fx;
                CHECK(f > 0.0f);
                if (f > peak) { peak = f; at = k; }
            }
            CHECK(at > 0.04f); CHECK(at < 0.22f);
            CHECK(peak > 0.90f * 4000.0f);
            CHECK(sign * lon(p, sign * 1.0f).fx < 0.97f * peak);
        }
    }
}

TEST_CASE("the brush tyre: along and across together stay inside the one friction limit", "[tyre]") {
    tyre::Params p;
    const float limit = p.mu * 4000.0f * 1.001f;
    const float pure = -lat(p, 0.10f).fy;
    for (int i = -10; i <= 10; ++i)
        for (int j = -10; j <= 10; ++j) {
            const float k = 0.05f * float(i), ta = 0.05f * float(j);
            const tyre::Out o = tyre::force(p, kRoadS, 4000.0f, k, ta, -20.0f * k, 20.0f * ta);
            CHECK(std::sqrt(o.fx * o.fx + o.fy * o.fy) <= limit);
            CHECK(std::isfinite(o.mz));
        }
    // a wheel spinning or locked holds much less across than one that rolls
    CHECK(-tyre::force(p, kRoadS, 4000.0f, 0.5f, 0.10f, -10.0f, 2.0f).fy < 0.45f * pure);
    CHECK(-tyre::force(p, kRoadS, 4000.0f, -1.0f, 0.10f, 20.0f, 2.0f).fy < 0.25f * pure);
    // and a little slip along costs a little across, not all of it
    CHECK(-tyre::force(p, kRoadS, 4000.0f, 0.03f, 0.10f, -0.6f, 2.0f).fy > 0.80f * pure);
}

TEST_CASE("the brush tyre: more load is more force, a little less than in proportion; stiffness grows with the load", "[tyre]") {
    tyre::Params p;
    auto peak = [&](float load) { float m = 0.0f; for (int i = 1; i <= 60; ++i) m = std::max(m, -lat(p, 0.01f * float(i), load).fy); return m; };
    const float p1 = peak(2000.0f), p2 = peak(4000.0f), p3 = peak(8000.0f);
    CHECK(p2 > 1.75f * p1); CHECK(p2 < 2.0f * p1);
    CHECK(p3 > 1.75f * p2); CHECK(p3 < 2.0f * p2);
    CHECK(-lat(p, 0.01f, 8000.0f).fy > 1.6f * -lat(p, 0.01f, 4000.0f).fy);      // (the longer patch)
    CHECK(tyre::patch_length(p, 8000.0f) > 1.3f * tyre::patch_length(p, 4000.0f));
}

TEST_CASE("the brush tyre: left and right are the same", "[tyre]") {
    tyre::Params p;
    for (float ta : { 0.02f, 0.08f, 0.2f, 0.7f })
        for (float k : { 0.0f, 0.06f, -0.3f }) {
            const tyre::Out a = tyre::force(p, kRoadS, 4000.0f, k, ta, -20.0f * k, 20.0f * ta);
            const tyre::Out b = tyre::force(p, kRoadS, 4000.0f, k, -ta, -20.0f * k, -20.0f * ta);
            CHECK(std::abs(a.fy + b.fy) < 1e-2f);
            CHECK(std::abs(a.fx - b.fx) < 1e-2f);
            CHECK(std::abs(a.mz + b.mz) < 1e-2f);
            CHECK(a.hold == b.hold);
        }
}

TEST_CASE("the brush tyre: the aligning torque turns the wheel toward where it goes, and fades as the patch lets go", "[tyre]") {
    tyre::Params p;
    const tyre::Out small = lat(p, 0.03f), mid = lat(p, 0.08f), gone = lat(p, 0.8f);
    CHECK(small.mz > 0.0f);                                       // (the patch moves toward +y: the heading is turned toward +y)
    CHECK(small.mz / -small.fy > 0.01f);                          // (a lever of centimetres behind the middle)
    CHECK(small.mz / -small.fy < 0.5f * small.patch);
    CHECK(mid.mz / -mid.fy < small.mz / -small.fy);               // (the lever shortens toward the peak)
    CHECK(std::abs(gone.mz) < 0.25f * std::abs(mid.mz) + 1.0f);
}

TEST_CASE("the brush tyre: the slips follow over the relaxation length and end at the steady force", "[tyre]") {
    tyre::Params p;
    tyre::State st;
    tyre::In in;
    in.load = 4000.0f; in.v_lon = 20.0f; in.v_roll = 20.0f; in.v_lat = 1.0f; in.dt = 1.0f / 1440.0f;
    const float steady = lat(p, 0.05f).fy;
    float rolled = 0.0f, at_one = 0.0f;
    tyre::Out o;
    for (int i = 0; i < 1440; ++i) {
        o = tyre::step(p, kRoadS, st, in);
        rolled += in.v_roll * in.dt;
        if (at_one == 0.0f && rolled >= p.relax_lat) at_one = st.tan_a;
    }
    CHECK(at_one > 0.55f * 0.05f); CHECK(at_one < 0.70f * 0.05f);      // (1 - 1/e after one length)
    CHECK(std::abs(st.tan_a - 0.05f) < 1e-4f);
    CHECK(std::abs(o.fy - steady) < 0.01f * std::abs(steady));
    // along: a driven wheel 5 % faster than the road
    st = tyre::State{};
    in.v_lat = 0.0f; in.v_roll = 21.0f;
    for (int i = 0; i < 1440; ++i) o = tyre::step(p, kRoadS, st, in);
    CHECK(std::abs(st.kappa - 1.0f / 21.0f) < 1e-4f);
    CHECK(std::abs(o.fx - lon(p, 1.0f / 21.0f).fx) < 0.02f * o.fx);
    // A long step rolls through four relaxation lengths.
    st = tyre::State{};
    in.v_roll = 20.0f; in.v_lat = 1.0f; in.dt = 0.02f;
    tyre::step(p, kRoadS, st, in);
    CHECK(std::abs(st.tan_a - 0.05f * (1.f - std::exp(-4.f))) < 1e-5f);
}

TEST_CASE("the brush tyre: nothing but numbers at a standstill, and a held car comes to rest", "[tyre]") {
    tyre::Params p;
    for (float dt : { 1.0f / 1440.0f, 1.0f / 120.0f, 1.0f / 30.0f })
        for (float v : { 0.0f, 1e-7f, -1e-4f, 0.3f })
            for (float u : { 0.0f, 1e-7f, -0.2f }) {
                tyre::State st;
                tyre::In in; in.load = 4000.0f; in.v_lon = v; in.v_lat = -v; in.v_roll = u; in.dt = dt;
                for (int i = 0; i < 50; ++i) {
                    const tyre::Out o = tyre::step(p, kRoadS, st, in);
                    REQUIRE(std::isfinite(o.fx)); REQUIRE(std::isfinite(o.fy)); REQUIRE(std::isfinite(o.mz));
                    REQUIRE(std::isfinite(st.kappa)); REQUIRE(std::isfinite(st.tan_a));
                }
            }
    // A quarter of a car (350 kg, its weight 14.2 m/s2 x that) on a locked wheel, pushed along and across by a
    // slope's pull (a third of its weight each way): it gives a few millimetres, then stands - no creep, no shake.
    const float m = 350.0f, load = m * 14.2f, pull = load * 0.33f;
    p.load_ref = load;
    tyre::State st;
    float vx = 0.0f, vy = 0.0f, x = 0.0f, y = 0.0f, late_speed = 0.0f, x1 = 0.0f, y1 = 0.0f;
    const float dt = 1.0f / 1440.0f;
    for (int i = 0; i < 1440 * 6; ++i) {
        tyre::In in; in.load = load; in.v_lon = vx; in.v_lat = vy; in.v_roll = 0.0f; in.dt = dt;
        in.inv_mass_lon = 1.0f / m; in.inv_mass_lat = 1.0f / m;
        const tyre::Out o = tyre::step(p, kRoadS, st, in);
        vx += (o.fx + pull) / m * dt; vy += (o.fy + pull) / m * dt;
        x += vx * dt; y += vy * dt;
        if (i == 1440 * 2) { x1 = x; y1 = y; }
        if (i > 1440 * 2) late_speed = std::max(late_speed, std::sqrt(vx * vx + vy * vy));
    }
    CHECK(std::sqrt(x * x + y * y) < 0.02f);
    CHECK(std::sqrt((x - x1) * (x - x1) + (y - y1) * (y - y1)) < 0.0005f);      // (no creep after it settled)
    CHECK(late_speed < 0.002f);
    // A locked wheel that slid to a stop from 15 m/s holds no bend that pushes the car on afterwards.
    st = tyre::State{};
    vx = 15.0f; x = 0.0f;
    float back = 0.0f;
    for (int i = 0; i < 1440 * 5; ++i) {
        tyre::In in; in.load = load; in.v_lon = vx; in.v_lat = 0.0f; in.v_roll = 0.0f; in.dt = dt; in.inv_mass_lon = 1.0f / m;
        vx += tyre::step(p, kRoadS, st, in).fx / m * dt;
        back = std::min(back, vx);
    }
    CHECK(std::abs(vx) < 0.01f);
    CHECK(back > -0.25f);                                         // (it does not bounce back off the stop)
}

TEST_CASE("Grip builds by distance even when the crash solver changes step size", "[tyre][relaxation]") {
    tyre::Params p;
    p.relax_lat = .16f;
    tyre::In in;
    in.load = p.load_ref;
    for (float speed : {-50.f, 50.f}) {
        in.v_roll = speed;
        in.v_lon = speed - .3f;
        in.v_lat = .45f;
        for (int steps : {1, 2, 8, 32}) {
            tyre::State st;
            in.dt = .002f / steps;
            for (int i = 0; i < steps; ++i) tyre::step(p, kRoadS, st, in);
            CAPTURE(speed, steps);
            CHECK(std::abs(st.kappa - .006f * (1.f - std::exp(-1.f))) < 1.e-7f);
            CHECK(std::abs(st.tan_a - .009f * (1.f - std::exp(-.625f))) < 1.e-7f);
        }
    }
}

TEST_CASE("Wheel lean deflects a rolling tyre without creating slip at rest", "[tyre][camber]") {
    tyre::Params p;
    tyre::In in;
    in.load = p.load_ref;
    in.dt = 1.f / 1440.f;
    for (float speed : {0.f, 20.f, -20.f}) {
        in.v_roll = in.v_lon = speed;
        tyre::State st;
        in.lean = .1f;
        const auto right = tyre::step(p,kRoadS,st,in);
        in.lean = -.1f;
        const auto left = tyre::step(p,kRoadS,st,in);
        CHECK(std::abs(left.fy + right.fy) < 1.e-3f);
        if (speed == 0.f) CHECK(right.fy == 0.f);
        else CHECK(right.fy < -.04f * in.load);
        CHECK(st.tan_a == 0.f);
        CHECK(right.slide_speed == 0.f);
    }
    in.v_roll = 12.f;
    for (int i = 0; i < tyre::kGroundCount; ++i) {
        tyre::State st;
        const auto force = tyre::step(p,tyre::surface_of(i),st,in);
        CHECK(std::hypot(force.fx, force.fy) <= force.grip + .01f);
        CHECK(force.grip <= p.mu * in.load + .01f);
    }
}

TEST_CASE("A loaded strip releases progressively under trail braking", "[tyre][fleetnext]") {
    tyre::Params p;
    for (auto ground:{tyre::kRoad,tyre::kGrass,tyre::kSand}) {
        const auto surface=tyre::surface_of(ground);
        auto sweep=[&](float k) {
            return tyre::force(p,surface,4200,-k,.03f,25.f*k,.75f);
        };
        auto last=sweep(0);
        const float lateral=std::abs(last.fy);
        float forceJump=0,holdJump=0,momentJump=0;
        for (int i=1;i<=2000;++i) {
            const auto o=sweep(.0001f*i);
            forceJump=std::max(forceJump,std::hypot(o.fx-last.fx,o.fy-last.fy));
            holdJump=std::max(holdJump,std::abs(o.hold-last.hold));
            momentJump=std::max(momentJump,std::abs(o.mz-last.mz));
            REQUIRE(std::hypot(o.fx,o.fy)<=o.grip+.005f);
            last=o;
        }
        CAPTURE(ground,forceJump,holdJump,momentJump);
        CHECK(forceJump<20.f);
        CHECK(holdJump<.012f);
        CHECK(momentJump<.8f);
        CHECK(std::abs(last.fy)<.35f*lateral);
    }
}

TEST_CASE("Pressure changes the footprint and turn in at the same wheel load", "[tyre][fleetnext]") {
    const tyre::Params p;
    auto turn=[&](float pressure,float load,int steps) {
        tyre::In in;
        in.v_roll=in.v_lon=20.f;
        in.v_lat=.24f;
        in.pressure=pressure;
        in.load=load;
        in.dt=.004f/steps;
        tyre::State st;
        tyre::Out out;
        for (int i=0;i<steps;++i) out=tyre::step(p,kRoadS,st,in);
        return out;
    };
    const auto soft=turn(.65f,4000,8), hard=turn(1.2f,4000,8);
    CHECK(soft.patch>hard.patch*1.1f);
    CHECK(-soft.fy<-.85f*hard.fy);
    CHECK(soft.mz>0);
    CHECK(hard.mz>0);
    CHECK(-turn(1,8000,8).fy< -2.f*turn(1,4000,8).fy);
    CHECK(std::abs(turn(.65f,4000,1).fy-soft.fy)<.01f);
}

TEST_CASE("A smoked tyre recovers surface grip before its tread cools", "[tyre][fleetnext]") {
    cage_car::Corner c;
    for (int i=0;i<120;++i) c.advance(1.f/120,400,4000,20,false);
    const auto sliding=c.traction();
    const float warm=c.tread;
    CHECK(sliding<.96f);
    CHECK(warm>24.f);
    for (int i=0;i<240;++i) c.advance(1.f/120,0,4000,20,false);
    CHECK(c.tread>24.f+.7f*(warm-24.f));
    CHECK(c.traction()>sliding+.04f);
    c.surface.lift=.6f;
    c.surface.dirt=.7f;
    c.parked(10);
    CHECK(c.surface.lift<.001f);
    CHECK(c.surface.flash<.001f);
    CHECK(c.surface.dirt==.7f);
    c.surface.flash=.9f;
    c.replace_tyre();
    CHECK(c.surface.flash==0.f);
    CHECK(c.surface.dirt==0.f);
}

TEST_CASE("Wet contact follows the wheel's ground path through a skid and loses pressure in the air", "[tyre][wetcar]") {
    auto travel=[](float forward,float roll,float sideways,float wet) {
        cage_car::Corner c;
        for (int i=0;i<60;++i) c.contact_grip(1.f/120,0,wet,forward,roll,sideways,1.f);
        return c;
    };
    const auto straight=travel(30,30,0,1);
    REQUIRE(straight.surface.lift>.3f);
    CHECK(travel(18,30,24,1).surface.lift==straight.surface.lift);
    CHECK(travel(0,0,-30,1).surface.lift==straight.surface.lift);
    CHECK(travel(-30,0,0,1).surface.lift==straight.surface.lift);
    CHECK(travel(0,50,0,1).surface.lift==0);
    CHECK(travel(0,0,30,0).surface.lift==0);
    auto hop=straight;
    hop.surface.dirt=.4f;
    for (int i=0;i<30;++i) hop.contact_grip(1.f/120,0,1,30,30,0,0);
    CHECK(hop.surface.dirt==.4f);
    CHECK(hop.surface.lift<straight.surface.lift*.12f);
    CHECK(hop.surface.lift>0);
    auto single=straight;
    single.surface.drain(.25f);
    CHECK(std::abs(single.surface.lift-hop.surface.lift)<1.e-5f);
}

TEST_CASE("Yaw correction needs opposed grip at both axles", "[tyre][stability]") {
    tyre::WheelGrip wheels[4]{};
    const auto yaw = [&](float ask) { return tyre::limit_yaw(ask, wheels, 2.5f, .0004f); };
    wheels[0] = wheels[1] = {0, 3000, 1};
    CHECK(yaw(4.f) == 0.f);
    wheels[2] = {0, 25, 1};
    CHECK(std::abs(yaw(-4.f) + .025f) < 1.e-5f);
    wheels[2] = {3000, 3000, 1};
    CHECK(yaw(-4.f) == 0.f);
    wheels[2] = {-2400, 3000, 1};
    CHECK(std::abs(yaw(4.f) - 1.8f) < 1.e-5f);
    CHECK(std::abs(yaw(-4.f) + 1.8f) < 1.e-5f);
    wheels[2] = {0, 3000, .5f};
    CHECK(std::abs(yaw(4.f) - 1.5f) < 1.e-5f);
    wheels[3] = {0, 3000, 1};
    CHECK(yaw(4.f) == 4.f);
}

TEST_CASE("Yaw support spends only the lateral force left in the requested direction", "[tyre][stability][gripreserve]") {
    for (float turn : {-1.f,1.f}) {
        tyre::WheelGrip wheels[4]{};
        const auto yaw=[&](float sign) {return tyre::limit_yaw(sign*6.f,wheels,2.5f,.0004f);};
        // 4 kN longitudinal leaves 3 kN lateral. Both axles are
        // already using 2.5 kN of that to turn the same way.
        wheels[0]={4000,5000,1,2500*turn};
        wheels[2]={-4000,5000,1,-2500*turn};
        CHECK(std::abs(yaw(turn)-.5f*turn)<1.e-5f);
        CHECK(std::abs(yaw(-turn)+3.f*turn)<1.e-5f);
        wheels[2].fy=-3000*turn;
        CHECK(yaw(turn)==0.f);
        wheels[3]={0,1000,-.5f,600*turn};
        CHECK(std::abs(yaw(turn)-.2f*turn)<1.e-5f);
        wheels[0].fy=3000*turn;
        CHECK(yaw(turn)==0.f);
    }
}

TEST_CASE("Selective braking shares the yaw correction's grip budget", "[tyre][stability][gripreserve]") {
    for (float turn:{-1.f,1.f}) {
        tyre::WheelGrip wheels[4]{};
        tyre::BrakeReserve reserve;
        const auto yaw=[&](float ask) {
            return tyre::limit_yaw(ask*turn,wheels,2.5f,.0004f,&reserve);
        };
        wheels[0]={-3000,5000,1,1750*turn};
        wheels[2]={-4000,5000,1,-2000*turn};
        // Rear has 1 kN left across the tread. The same 1 kN up
        // front leaves 2.75 kN sideways before braking is applied.
        CHECK(std::abs(yaw(4.f)-turn)<1.e-5f);
        CHECK(std::abs(std::hypot(3000.f+reserve.force[0],2750.f)-5000.f)<.01f);
        CHECK(reserve.force[2]==0.f);
        CHECK(std::abs(yaw(.5f)-turn*.5f)<1.e-5f);
        for (auto f:reserve.force) CHECK(f==0.f);
        wheels[2]={};
        CHECK(yaw(4.f)==0.f);
        for (auto f:reserve.force) CHECK(f==0.f);
    }
}

TEST_CASE("the brush tyre: loose ground bites softer and lets go more, the peak not far lower", "[tyre]") {
    tyre::Params p;
    auto peak = [&](const tyre::Surface& s) { float m = 0.0f; for (int i = 1; i <= 100; ++i) m = std::max(m, -lat(p, 0.01f * float(i), 4000.0f, s).fy); return m; };
    const tyre::Surface& road = tyre::surface_of(tyre::kRoad);
    for (int g : { int(tyre::kGrass), int(tyre::kSand), int(tyre::kSnow), int(tyre::kRock) }) {
        const tyre::Surface& s = tyre::surface_of(g);
        INFO(tyre::ground_name(g));
        CHECK(-lat(p, 0.02f, 4000.0f, s).fy < -lat(p, 0.02f, 4000.0f, road).fy);      // (softer at a small slip)
        CHECK(peak(s) < peak(road));
        CHECK(-lat(p, 1.0f, 4000.0f, s).fy / peak(s) <= -lat(p, 1.0f, 4000.0f, road).fy / peak(road) + 1e-3f);
    }
    CHECK(peak(tyre::surface_of(tyre::kSand)) > 0.65f * peak(road));
    // sand: a heavy wheel gets less out of its load than on the road, and it is held back
    CHECK(peak(tyre::surface_of(tyre::kSand)) / peak(road) > [&] { float a = 0.0f, b = 0.0f; for (int i = 1; i <= 100; ++i) { a = std::max(a, -lat(p, 0.01f * float(i), 9000.0f, tyre::surface_of(tyre::kSand)).fy); b = std::max(b, -lat(p, 0.01f * float(i), 9000.0f, road).fy); } return a / b; }());
    // the two numbers the car is given per wheel find the rows again
    const tyre::Surface a = tyre::surface_from(1.0f, 0.0f), b = tyre::surface_from(0.68f, 0.10f), c = tyre::surface_from(0.74f, 0.07f), flat = tyre::surface_from(0.45f, 0.18f);
    CHECK(a.stiffness == 1.0f); CHECK(a.grip_hold == 1.0f); CHECK(a.grip_slide == 1.0f); CHECK(a.rolling == 0.0f);
    CHECK(std::abs(b.stiffness - tyre::surface_of(tyre::kSand).stiffness) < 1e-4f);
    CHECK(std::abs(b.grip_slide - tyre::surface_of(tyre::kSand).grip_slide) < 1e-4f);
    CHECK(b.rolling == 0.10f);
    CHECK(c.grip_hold > b.grip_hold); CHECK(c.grip_hold < tyre::surface_of(tyre::kGrass).grip_hold);
    CHECK(flat.grip_hold < tyre::surface_of(tyre::kSnow).grip_hold);
    // rolling resistance: against the way it rolls, by the load
    tyre::State st;
    tyre::In in; in.load = 4000.0f; in.v_lon = 10.0f; in.v_roll = 10.0f; in.dt = 1.0f / 1440.0f;
    CHECK(std::abs(tyre::step(p, b, st, in).f_roll + 400.0f) < 1.0f);
    in.v_lon = -10.0f; in.v_roll = -10.0f;
    CHECK(std::abs(tyre::step(p, b, st, in).f_roll - 400.0f) < 1.0f);
}

TEST_CASE("the brush tyre: a wanted peak grip is met", "[tyre]") {
    tyre::Params p;
    p.slide_fade = 0.3f;
    const float share = tyre::peak_share(p);
    CHECK(share > 0.8f); CHECK(share <= 1.0f);
    p.mu = 1.1f / share;
    float m = 0.0f;
    for (int i = 1; i <= 60; ++i) m = std::max(m, -lat(p, 0.01f * float(i)).fy);
    CHECK(std::abs(m / 4000.0f - 1.1f) < 0.01f);
}

TEST_CASE("the stability helper: nothing inside the dead band, only against a turn faster than steered, capped", "[tyre][stability]") {
    tyre::Stability s;
    // (the tail 3 m/s further to +x than the front wheels' line: the car turns about +y faster than steered)
    CHECK(tyre::stability_yaw(s, 0.3f, 0.0f, 0.1f, 20.0f, 1.0f, 4) == 0.0f);          // (inside the band)
    CHECK(tyre::stability_yaw(s, 3.0f, 3.2f, 0.5f, 20.0f, 1.0f, 4) == 0.0f);          // (both axles sliding alike: a clean drift, left alone)
    const float a = tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 20.0f, 1.0f, 4);
    CHECK(a < 0.0f);                                                                  // (against the turn)
    CHECK(tyre::stability_yaw(s, -1.4f, 0.0f, -0.5f, 20.0f, 1.0f, 4) == -a);
    CHECK(std::abs(tyre::stability_yaw(s, 1.6f, 0.0f, 0.5f, 20.0f, 1.0f, 4)) > std::abs(a));
    CHECK(std::abs(tyre::stability_yaw(s, 40.0f, 0.0f, 0.5f, 20.0f, 1.0f, 4)) == s.cap);
    CHECK(std::abs(tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 20.0f, 0.0f, 4)) > 1.3f * std::abs(a));      // (off the throttle: more)
    CHECK(std::abs(tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 20.0f, 1.0f, 2)) == 0.5f * std::abs(a));     // (by the wheels on the ground)
    CHECK(tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 20.0f, 1.0f, 0) == 0.0f);
    CHECK(tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 20.0f, 1.0f, 2.5f) == .625f * a);
    CHECK(tyre::stability_yaw(s, -3.f, 0.f, 0.f, 20.f, 1.f, 4) == 0.f);
    CHECK(tyre::stability_yaw(s, 1.4f, 0.0f, 0.5f, 3.0f, 1.0f, 4) == 0.0f);           // (at a crawl: a doughnut is left alone)
    // the car turns LESS than steered (the nose runs wide; or it is only now turning in): never a turn added
    CHECK(tyre::stability_yaw(s, 0.0f, -3.0f, -0.3f, 20.0f, 1.0f, 4) == 0.0f);
    CHECK(tyre::stability_yaw(s, 0.0f, 3.0f, 0.3f, 20.0f, 1.0f, 4) == 0.0f);
    // the wheel thrown the other way while it still turns: the old turn is taken away
    CHECK(tyre::stability_yaw(s, 0.5f, -2.5f, 0.4f, 20.0f, 1.0f, 4) < 0.0f);
    s.strength = 0.0f;
    CHECK(tyre::stability_yaw(s, 9.0f, 0.0f, 1.0f, 20.0f, 1.0f, 4) == 0.0f);
    CHECK(tyre::kind_stability("muscle") < tyre::kind_stability("saloon"));
    CHECK(tyre::kind_stability(nullptr) == 1.0f);
}

// ---------------------------------------------------------------------------------------------------
// THE CAR ON IT (the cage-driven car, cage_car.h), against the tyre before it.
namespace {
// A plane through the origin with normal n (a floor, a slope).
struct Plane : cage_car::World {
    glm::vec3 n{ 0.0f, 1.0f, 0.0f };
    void collide(const cage_car::Car& car, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& x : car.nodes_world()) {
            const float h = glm::dot(x, n);
            if (h < 0.03f) { cage_car::Contact c; c.p = x; c.q = x - n * h; c.n = n; c.friction = 0.6f; out.push_back(c); }
        }
    }
    bool ray(glm::vec3 from, glm::vec3 dir, float len, float& t, glm::vec3& nn) override {
        const float dn = glm::dot(dir, n), h = glm::dot(from, n);
        if (dn >= -1e-4f || h < 0.0f) return false;
        t = h / -dn; nn = n;
        return t <= len;
    }
};
// kinds of car, roughly the game's (jeep.cpp init_jeep + npc/car_handling.h): 0 a four-wheel-driven saloon,
// 1 a rear-driven muscle car, 2 a front-driven hatchback, 3 an off-roader on long soft springs, 4 the banger (rear
// drive, limited-slip diff, soft long springs, short gears: jeep.cpp "THE BANGER", npc/car_handling.h).
const char* kKindName[5] = { "saloon 4wd", "muscle rwd", "hatch fwd", "off-roader", "banger rwd" };
cage_car::Params car_params(int kind, int tyre_model) {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k)
        if (i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22)
            pts.push_back({ -0.9f + 0.18f * float(i), 0.2f + 0.2333f * float(j), -2.2f + 0.2f * float(k) });
    const car_damage::Cage cage = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.6f, 2.2f });
    cage_car::Params p;
    p.nodes = cage.rest;
    for (const auto& b : cage.beams) p.beams.push_back({ b.a, b.b });
    p.chassis_k = 2.0e7f; p.chassis_damp = 40.0f;
    auto& d = p.d;
    d.gravity = 14.2f; d.bump_stop = 1.0f; d.load_sensitivity = 0.10f;
    d.wheel_pos[0] = { -0.8f, 0.35f, -1.4f }; d.wheel_pos[1] = { 0.8f, 0.35f, -1.4f };
    d.wheel_pos[2] = { -0.8f, 0.35f, 1.4f };  d.wheel_pos[3] = { 0.8f, 0.35f, 1.4f };
    d.wheel_radius = 0.35f; d.suspension_rest = 0.30f; d.suspension_travel_up = 0.105f; d.suspension_travel_down = 0.105f;
    d.mass = 1500.0f; d.com_height = 0.52f; d.front_weight = 0.54f; d.front_drive = 0.4f;
    d.suspension_hz = 1.70f; d.suspension_damping = 0.58f; d.antiroll = 5500.0f;
    d.engine_torque = 330.0f; d.engine_max_rpm = 6600.0f; d.final_drive = 3.9f;
    d.gears = { 3.5f, 2.1f, 1.45f, 1.05f, 0.82f };
    d.brake_torque = 3400.0f; d.handbrake_torque = 6000.0f; d.grip = 1.06f; d.drag = 0.55f;
    d.slide_drop = 0.12f; d.damping_speed = 0.20f; d.max_steer = 0.56f;
    if (kind == 1) {
        d.mass = 1620.0f; d.com_height = 0.50f; d.front_weight = 0.56f; d.front_drive = 0.0f;
        d.gears = { 2.20f, 1.64f, 1.28f, 1.00f }; d.engine_torque = 490.0f; d.engine_max_rpm = 6000.0f; d.final_drive = 2.90f;      // (2026-12-05: as jeep.cpp)
        d.torque_peak = 0.50f; d.suspension_hz = 1.75f; d.suspension_damping = 0.52f; d.antiroll = 3800.0f;
        d.brake_torque = 3000.0f; d.slide_drop = 0.20f; d.damping_speed = 0.15f; d.downforce = 0.10f; d.drag = 0.58f;
        d.stability = tyre::kind_stability("muscle");
    } else if (kind == 2) {
        d.mass = 1150.0f; d.front_weight = 0.61f; d.front_drive = 1.0f; d.com_height = 0.50f;
        d.engine_torque = 190.0f; d.engine_max_rpm = 6400.0f; d.final_drive = 4.1f;
        d.suspension_hz = 2.0f; d.suspension_damping = 0.60f; d.antiroll = 6500.0f; d.brake_torque = 2600.0f;
    } else if (kind == 3) {
        d.mass = 1900.0f; d.com_height = 0.72f; d.front_weight = 0.55f; d.front_drive = 0.5f;
        d.engine_torque = 420.0f; d.engine_max_rpm = 4800.0f; d.final_drive = 4.3f; d.gears = { 3.8f, 2.2f, 1.45f, 1.0f, 0.78f };
        d.suspension_hz = 1.35f; d.suspension_damping = 0.45f; d.antiroll = 2700.0f; d.long_travel = true;
        d.suspension_travel_up = 0.55f * 0.35f; d.suspension_travel_down = 0.20f * 0.35f; d.suspension_rest = d.suspension_travel_up + 0.06f;
        d.slide_drop = 0.0f; d.flat_slide = 1.0f; d.damping_speed = 0.5f; d.locked_diff = true; d.tyre_node_speed = true;
        d.brake_torque = 4200.0f; d.grip = 0.98f; d.drag = 0.9f;
        d.stability = tyre::kind_stability("suv");
    } else if (kind == 4) {
        d.mass = 1380.0f; d.com_height = 0.55f; d.front_weight = 0.53f; d.front_drive = 0.0f;      // (limited-slip: welded, it stepped out 31 deg on a lift-off)
        d.gears = { 2.64f, 1.75f, 1.30f, 1.00f }; d.engine_torque = 280.0f; d.engine_max_rpm = 6200.0f; d.final_drive = 4.10f; d.torque_peak = 0.55f;      // (2026-12-05: as jeep.cpp)
        d.suspension_hz = 1.40f; d.suspension_damping = 0.46f; d.antiroll = 3000.0f;
        d.suspension_travel_up = 0.50f * 0.35f; d.suspension_travel_down = 0.32f * 0.35f; d.suspension_rest = d.suspension_travel_up + 0.06f;
        d.slide_drop = 0.10f; d.damping_speed = 0.25f; d.brake_torque = 3200.0f; d.handbrake_torque = 7500.0f; d.grip = 1.0f; d.max_steer = 0.60f;
        d.stability = tyre::kind_stability("banger");
    }
    d.tyre_model = tyre_model;
    return p;
}

// The driver the game puts between the keys and the car (jeep.cpp jeep_tick): the steering lock the tyres can
// use at this speed, and the traction control that eases the throttle while a driven wheel spins.
struct Driver {
    cage_car::Car car;
    Plane world;
    float tc = 1.0f, steer = 0.0f, t = 0.0f;
    static constexpr float dt = 1.0f / 120.0f;
    void init(int kind, int tyre_model) { car.init(car_params(kind, tyre_model), glm::mat4(1.0f)); for (int i = 0; i < 120; ++i) car.step(dt, world); }
    glm::vec3 fwd() const { return -car.rotation()[2]; }
    float speed() const { return glm::length(car.velocity()); }
    float v_fwd() const { return glm::dot(car.velocity(), fwd()); }
    float yaw_rate() const { return glm::dot(car.angular_velocity(), car.rotation()[1]); }
    float beta_deg() const { return glm::degrees(std::atan2(glm::dot(car.velocity(), car.rotation()[0]), std::max(v_fwd(), 0.5f))); }
    float heading() const { const glm::vec3 f = fwd(); return std::atan2(f.x, -f.z); }
    float lock_share() const {       // (a key held long: all the tyres give)
        const auto& d = car.params().d;
        const float a_grip = (9.81f * d.grip + d.downforce * speed() * speed() / d.mass) * 1.02f;
        return std::clamp((std::atan(2.8f * a_grip / std::max(speed() * speed(), 1.0f)) + 0.085f) / d.max_steer, 0.05f, 1.0f);
    }
    // keys: throttle -1..1 (under 0: the brake), steer -1..1 (a key: as far as the lock allows), handbrake
    void drive(float throttle, float steer_key, float hand, bool traction = true) {
        const auto& d = car.params().d;
        const float want = steer_key * lock_share();
        const float rate = 3.4f / (1.0f + speed() / 25.0f) * (std::abs(want) < std::abs(steer) ? 2.0f : 1.0f);
        steer += std::clamp(want - steer, -dt * rate, dt * rate);
        float slip = 0.0f;
        for (int w = 0; w < 4; ++w) if (car.wheel(w).contact && (w >= 2 ? d.front_drive < 0.95f : d.front_drive > 0.05f)) slip = std::max(slip, car.wheel(w).slip);
        const float cut = (!traction || hand > 0.5f || speed() < 4.0f) ? 1.0f : std::clamp(1.0f - (slip - 0.22f) * 2.2f, 0.40f, 1.0f);
        tc += (cut - tc) * std::min(1.0f, dt * (cut < tc ? 30.0f : 6.0f));
        const float f = throttle > 0.0f ? throttle * tc : 0.0f;
        car.input(f, steer, throttle < 0.0f ? -throttle : 0.0f, hand, std::max(throttle, 0.0f));
        car.step(dt, world);
        t += dt;
    }
    // hold a speed (m/s) with the throttle
    float hold(float v) const { return std::clamp(0.25f + (v - v_fwd()) * 0.5f, 0.0f, 1.0f); }
    void reach(float v, float limit_s = 40.0f) { const float t0 = t; while (v_fwd() < v && t - t0 < limit_s) drive(1.0f, 0.0f, 0.0f); }
};

struct Bench {
    float t100 = -1.0f, top = 0.0f, brake_m = 0.0f, brake_g = 0.0f;
    float corner_g = 0.0f, corner_beta = 0.0f, corner_gain = 0.0f;        // steady, full lock on the key at 60 km/h
    float power_beta = 0.0f; bool power_spun = false;                      // full throttle at full lock from 40 km/h
    float lane_beta = 0.0f, lane_settle = 0.0f;                            // a quick left-right at 100 km/h
    float hand_yaw = 0.0f, hand_turn = 0.0f;                               // the handbrake at 70 km/h on the lock
    float lift_beta = 0.0f;                                                // lifting off in a bend at 90 km/h
    float swing_beta = 0.0f, swing_roll = 0.0f, swing_end = 0.0f;         // the lock thrown left and right every 1.2 s from 60 km/h, throttle 0.45 (the game's VIBE_TEST_JEEP_PERF)
    float us_per_step = 0.0f;
    bool  finite = true;
};
Bench bench(int kind, int tyre_model) {
    Bench b;
    {   // 0-100, the top speed, the brakes
        Driver D; D.init(kind, tyre_model);
        // (the cost of a step: the BEST of chunks of 200 steps - 2026-12-09: the mean over the whole run failed the
        //  check below whenever other builds or games ran on the machine; the quickest chunk is the code's own cost)
        auto t0 = std::chrono::steady_clock::now();
        int steps = 0;
        double best = 1e30;
        const float ts = D.t;
        while (D.t - ts < 45.0f) {
            D.drive(1.0f, 0.0f, 0.0f); ++steps;
            if (b.t100 < 0.0f && D.speed() * 3.6f >= 100.0f) b.t100 = D.t - ts;
            if (steps % 200 == 0) {
                const auto t1 = std::chrono::steady_clock::now();
                best = std::min(best, std::chrono::duration<double, std::micro>(t1 - t0).count() / 200.0);
                t0 = t1;
            }
        }
        b.us_per_step = float(best < 1e29 ? best : 0.0);
        b.top = D.speed() * 3.6f;
        b.finite = b.finite && D.car.finite();
    }
    {
        Driver D; D.init(kind, tyre_model);
        D.reach(100.0f / 3.6f + 0.6f);
        while (D.v_fwd() > 100.0f / 3.6f) D.drive(0.0f, 0.0f, 0.0f);
        const glm::vec3 p0(D.car.pose()[3]);
        const float t0 = D.t, v0 = D.speed();
        while (D.speed() > 0.3f && D.t - t0 < 12.0f) D.drive(-1.0f, 0.0f, 0.0f);
        b.brake_m = glm::distance(glm::vec3(D.car.pose()[3]), p0);
        b.brake_g = v0 / std::max(D.t - t0, 0.01f) / 9.81f;
        b.finite = b.finite && D.car.finite();
    }
    {   // steady on the lock at 60 km/h
        Driver D; D.init(kind, tyre_model);
        const float v = 60.0f / 3.6f;
        D.reach(v);
        const float t0 = D.t;
        float g = 0.0f, beta = 0.0f, gain = 0.0f; int n = 0;
        while (D.t - t0 < 8.0f) {
            D.drive(D.hold(v), 1.0f, 0.0f);
            if (D.t - t0 > 4.0f) {
                g += std::abs(D.yaw_rate()) * D.speed() / 9.81f; beta += D.beta_deg();
                gain += std::abs(D.yaw_rate()) / std::max(D.speed() * std::tan(std::abs(D.steer) * D.car.params().d.max_steer) / 2.8f, 1e-3f); ++n;
            }
        }
        b.corner_g = g / float(n); b.corner_beta = beta / float(n); b.corner_gain = gain / float(n);
        b.finite = b.finite && D.car.finite();
    }
    {   // the foot down on the lock from 40 km/h
        Driver D; D.init(kind, tyre_model);
        D.reach(40.0f / 3.6f);
        const float t0 = D.t;
        while (D.t - t0 < 5.0f) { D.drive(1.0f, 1.0f, 0.0f); b.power_beta = std::max(b.power_beta, std::abs(D.beta_deg())); }
        b.power_spun = b.power_beta > 50.0f;
        b.finite = b.finite && D.car.finite();
    }
    {   // left-right at 100 km/h, then hands off
        Driver D; D.init(kind, tyre_model);
        const float v = 100.0f / 3.6f;
        D.reach(v);
        const float t0 = D.t;
        float last_busy = 0.0f;
        while (D.t - t0 < 6.0f) {
            const float tt = D.t - t0;
            D.drive(D.hold(v), tt < 0.6f ? 1.0f : tt < 1.2f ? -1.0f : 0.0f, 0.0f);
            b.lane_beta = std::max(b.lane_beta, std::abs(D.beta_deg()));
            if (tt > 1.2f && (std::abs(D.yaw_rate()) > 0.04f || std::abs(D.beta_deg()) > 1.0f)) last_busy = tt - 1.2f;
        }
        b.lane_settle = last_busy;
        b.finite = b.finite && D.car.finite();
    }
    {   // the handbrake on the lock at 70 km/h, 1.2 s
        Driver D; D.init(kind, tyre_model);
        D.reach(70.0f / 3.6f);
        const float t0 = D.t, h0 = D.heading();
        float turned = 0.0f, hp = h0;
        while (D.t - t0 < 1.6f) {
            D.drive(0.0f, 1.0f, D.t - t0 > 0.3f ? 1.0f : 0.0f);
            b.hand_yaw = std::max(b.hand_yaw, std::abs(D.yaw_rate()));
            turned += std::abs(std::remainder(D.heading() - hp, 6.2831853f)); hp = D.heading();
        }
        b.hand_turn = glm::degrees(turned);
        b.finite = b.finite && D.car.finite();
    }
    {   // lifting off in a bend at 90 km/h
        Driver D; D.init(kind, tyre_model);
        const float v = 90.0f / 3.6f;
        D.reach(v);
        const float t0 = D.t;
        while (D.t - t0 < 5.0f) {
            const float tt = D.t - t0;
            D.drive(tt < 2.5f ? D.hold(v) : 0.0f, 1.0f, 0.0f);
            if (tt > 2.5f) b.lift_beta = std::max(b.lift_beta, std::abs(D.beta_deg()));
        }
        b.finite = b.finite && D.car.finite();
    }
    {   // the lock thrown left and right from 60 km/h
        Driver D; D.init(kind, tyre_model);
        D.reach(60.0f / 3.6f);
        const float t0 = D.t;
        while (D.t - t0 < 4.8f) {
            D.drive(0.45f, std::fmod(D.t - t0, 2.4f) < 1.2f ? 1.0f : -1.0f, 0.0f);
            b.swing_beta = std::max(b.swing_beta, std::abs(D.beta_deg()));
            b.swing_roll = std::max(b.swing_roll, glm::degrees(std::acos(std::clamp(D.car.rotation()[1].y, -1.0f, 1.0f))));
        }
        b.swing_end = D.speed() * 3.6f;
        b.finite = b.finite && D.car.finite();
    }
    return b;
}

// A car left on a slope (tilted about z: across the car; about x: along it), the handbrake and brake on: how far
// it moves in 5 s after it has settled, and how fast it still shakes.
void slope_hold(int kind, int tyre_model, float deg, bool across, float& moved, float& shake) {
    Plane w;
    const float a = glm::radians(deg);
    w.n = across ? glm::vec3(-std::sin(a), std::cos(a), 0.0f) : glm::vec3(0.0f, std::cos(a), std::sin(a));
    cage_car::Car car;
    car.init(car_params(kind, tyre_model), glm::rotate(glm::mat4(1.0f), a, across ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
    car.input(0.0f, 0.0f, 1.0f, 1.0f, 0.0f);
    for (int i = 0; i < 240; ++i) car.step(1.0f / 120.0f, w);
    const glm::vec3 p0(car.pose()[3]);
    shake = 0.0f;
    for (int i = 0; i < 600; ++i) { car.step(1.0f / 120.0f, w); if (!car.asleep()) shake = std::max(shake, glm::length(car.velocity())); }
    moved = glm::distance(glm::vec3(car.pose()[3]), p0);
    REQUIRE(car.finite());
}
}  // namespace

TEST_CASE("Countersteering unloads the old contact patch continuously", "[tyre][catchslide]") {
    tyre::Params p;
    for (float sign:{-1.f,1.f}) {
        float last=0;
        // The elastic deflection still points one way while actual
        // slip passes through zero in the opposite direction.
        for (int i=0;i<=250;++i) {
            const auto o=tyre::force(p,kRoadS,p.load_ref,0,.7f*sign,0,-.001f*i*sign);
            if (i==0) CHECK(o.fy*sign<-.8f*p.load_ref);
            else REQUIRE(std::abs(o.fy-last)<.02f*p.load_ref);
            if (i==125) CHECK(std::abs(o.fy)<1.f);
            if (i==250) CHECK(o.fy*sign>.8f*p.load_ref);
            last=o.fy;
        }
    }
}

TEST_CASE("The loaded shoulder contributes more of the tyre's grip", "[tyre][catchslide]") {
    cage_car::Corner c;
    c.tread=120;
    c.inner=55;
    c.outer=-55;
    const auto hot=c.traction(.1f),flat=c.traction(0),cool=c.traction(-.1f);
    CHECK(hot<flat);
    CHECK(cool>flat);
    std::swap(c.inner,c.outer);
    CHECK(std::abs(c.traction(-.1f)-hot)<1.e-5f);
    c.inner=c.outer=0;
    CHECK(c.traction(.1f)==c.traction(-.1f));
}

TEST_CASE("Overrun fades continuously at maintenance throttle and idle", "[tyre][catchslide]") {
    const auto drag=[](float pedal,float rpm) {
        return car_response::overrun(pedal,rpm,900,6500);
    };
    CHECK(drag(0,900)==0);
    CHECK(drag(0,4000)>drag(0,1200));
    CHECK(drag(0,4000)>drag(.05f,4000));
    CHECK(drag(.10f,4000)==0);
    CHECK(std::abs(drag(.049f,4000)-drag(.051f,4000))<.004f);
}

TEST_CASE("Differential ramps transfer momentum without adding energy", "[tyre][catchslide]") {
    for (float torque:{-1600.f,0.f,1600.f}) for (float dt:{.0007f,.005f,.033f})
        for (float left:{-50.f,0.f,12.f,20.f,40.f}) for (float right:{-7.f,0.f,12.f,23.f}) {
            const float il=1.5f,ir=2.f;
            const auto j=car_response::diff_impulse(dt,left-right,1/il+1/ir,40,2.2f,torque,torque<0);
            const float l=left-j/il,r=right+j/ir;
            CAPTURE(torque,dt,left,right);
            CHECK(std::abs((il*l+ir*r)-(il*left+ir*right))<.00002f);
            CHECK(il*l*l+ir*r*r<=il*left*left+ir*right*right+.001f);
            CHECK((l-r)*(left-right)>=-.0001f);
        }
    const auto transfer=[](float ratio,bool coast) {
        return car_response::diff_impulse(.001f,15.f,1.f,0,ratio,1500,coast);
    };
    CHECK(transfer(1,false)==0);
    CHECK(transfer(2,false)>transfer(2,true));
    CHECK(transfer(4,false)>transfer(2,false));
}

TEST_CASE("Centre torque bias cannot shift flywheel inertia between coasting axles", "[tyre][catchslide]") {
    auto run=[](float ratio) {
        Driver d;
        auto p=car_params(0,1);
        p.d.engine_torque=0;
        p.d.lsd_center=ratio;
        d.car.init(p,glm::mat4(1));
        for (int i=0;i<60;++i) d.car.step(d.dt,d.world);
        // A shove moves the chassis before it spins the wheels up.
        // The front axle is on tarmac and the rear is on slippery ground.
        const float grip[]{1,1,.25f,.25f},drag[4]{};
        d.car.set_surface(grip,drag);
        // Keep the clutch engaged. Engine torque was set to zero above.
        d.car.input(.1f,0,0,0,.1f);
        d.car.impulse({0,0,-8.3f*p.d.mass},d.car.com());
        float split=0;
        for (int i=0;i<27;++i) {
            d.car.step(d.dt,d.world);
            const float f=d.car.wheel(0).spin,r=d.car.wheel(2).spin;
            if (r>1) split=std::max(split,f/r);
        }
        REQUIRE(split>1.6f);
        REQUIRE(d.car.clutch()==1);
        return glm::vec3(d.v_fwd(),d.car.wheel(0).spin,d.car.wheel(2).spin);
    };
    const auto low=run(1.6f),high=run(20.f);
    CHECK(glm::distance(low,high)<1.e-4f);
}

TEST_CASE("A shove from rest and a moving handover engage the clutch differently", "[tyre][catchslide]") {
    Driver pushed,moving;
    pushed.init(0,1);
    moving.init(0,1);
    pushed.car.impulse({0,0,-8.f*pushed.car.params().d.mass},pushed.car.com());
    moving.car.start_motion({0,0,-8},0);
    const auto energy=moving.car.energy();
    moving.drive(0,0,0);
    CHECK(moving.car.clutch()==1);
    CHECK(moving.car.energy()<=energy*1.001f);
    for (int i=0;i<12;++i) pushed.drive(0,0,0);
    CHECK(pushed.car.clutch()==0);
    CHECK(pushed.v_fwd()>7.f);
    for (int i=0;i<72;++i) pushed.drive(0,0,0);
    CHECK(pushed.car.clutch()==1);
}

TEST_CASE("A loaded race differential hooks up on a split surface", "[tyre][catchslide]") {
    auto run=[](float ratio) {
        Driver d;
        d.init(1,1);
        TrackSetup setup;
        setup.active=true;
        setup.preload=setup.tc=0;
        setup.differential=ratio;
        d.car.track_setup(setup,0);
        const float grip[]{1,1,.2f,1},drag[4]{};
        d.car.set_surface(grip,drag);
        d.car.start_motion({0,0,-12},0);
        float split=0;
        Stint live;
        for (int i=0;i<60;++i) {
            d.drive(1,0,0,false);
            split+=std::abs(d.car.wheel(2).spin-d.car.wheel(3).spin);
            d.car.track_setup(setup,0,&live);
            for (const auto& wheel:live.tyre)
                REQUIRE(std::hypot(wheel.along,wheel.across)<=1.0001f);
        }
        CHECK(live.tyre[3].along>0);
        const float speed=d.v_fwd();
        d.car.wheel_off(2);
        d.drive(0,0,0);
        d.car.track_setup(setup,0,&live);
        CHECK(live.tyre[2].along==0);
        CHECK(live.tyre[2].across==0);
        return glm::vec2(split/60.f,speed);
    };
    const auto open=run(1),plate=run(3);
    CAPTURE(open.x,plate.x,open.y,plate.y);
    CHECK(plate.x<open.x);
    CHECK(plate.y>open.y);
}

TEST_CASE("Stability follows grip on the actual chassis and releases a lifted axle", "[tyre][stability]") {
    const auto correction = [](float rear, bool airborne) {
        Driver d;
        d.init(0, 1);
        const float grip[4]{1,1,rear,rear}, drag[4]{};
        d.car.set_surface(grip, drag);
        if (airborne) { d.car.wheel_off(2); d.car.wheel_off(3); }
        d.car.start_motion({0,0,-22.f}, 1.8f);
        d.drive(0,0,0);
        CHECK(d.car.finite());
        CHECK(d.car.wheel(0).load + d.car.wheel(1).load > 0);
        return d.car.stability_now();
    };
    const float dry = correction(1.f,false), slick = correction(.2f,false);
    const float lifted = correction(1.f,true);
    CAPTURE(dry, slick, lifted);
    CHECK(dry < -1.f);
    CHECK(slick < 0.f);
    CHECK(std::abs(slick) < .5f * std::abs(dry));
    CHECK(lifted == 0.f);
}

TEST_CASE("Spin recovery brakes the outside wheels through working circuits", "[tyre][stability][gripreserve]") {
    for (float turn:{-1.f,1.f}) {
        const auto recover=[&](bool pressure) {
            Driver d;
            d.init(0,1);
            PhysicsWorld::WheelFit fit[4]{};
            const float grip[4]{1,1,1,1},drag[4]{};
            // Either front hose drains the diagonally opposite rear.
            if (!pressure) fit[0].history.fluid=fit[1].history.fluid=0;
            d.car.set_surface(grip,drag,fit);
            d.car.start_motion({0,0,-22.f},turn*1.8f);
            d.drive(0,0,0);
            const int outside=turn>0 ? 1:0;
            const auto heat=[&](int side) {
                return d.car.corner(side).disc+d.car.corner(side+2).disc-48.f;
            };
            CAPTURE(turn,pressure);
            CHECK(heat(1-outside)==0.f);
            CHECK((heat(outside)>0.f)==pressure);
            CHECK(d.car.stability_now()*turn<0.f);
            return glm::vec2(d.speed(),turn*d.yaw_rate());
        };
        const auto failed=recover(false), working=recover(true);
        CHECK(working.x<failed.x);
        CHECK(working.y<failed.y);
    }
}

TEST_CASE("Bent front wheels pull the moving chassis toward their lean", "[tyre][camber]") {
    for (float side : {-1.f, 1.f}) {
        Driver d;
        d.init(0, 1);
        d.car.start_motion({0,0,-20.f},0);
        const float grip[4]{1,1,1,1}, drag[4]{};
        PhysicsWorld::WheelFit fit[4]{};
        fit[0].camber = fit[1].camber = side * .14f;
        d.car.set_surface(grip,drag,fit);
        for (int i = 0; i < 60; ++i) d.drive(.1f, 0, 0);
        CAPTURE(side, d.heading(), d.yaw_rate());
        CHECK(d.car.finite());
        CHECK(side * d.heading() > .003f);
        CHECK(side * d.heading() < .10f);
    }
}

TEST_CASE("the brush tyre under the cage car: it stands, sleeps, drives, turns the way it is steered and stops", "[tyre][cage_car]") {
    Driver D; D.init(0, 1);
    REQUIRE(D.car.brush());
    for (int w = 0; w < 4; ++w) CHECK(D.car.wheel(w).contact);
    CHECK(D.speed() < 0.08f);
    D.car.input(0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    for (int i = 0; i < 600; ++i) D.car.step(Driver::dt, D.world);
    CHECK(D.car.asleep());
    for (int i = 0; i < 360; ++i) D.drive(1.0f, 0.0f, 0.0f);
    CHECK(D.v_fwd() > 8.0f);
    CHECK(std::abs(D.beta_deg()) < 1.0f);                         // (straight)
    for (int i = 0; i < 120; ++i) D.drive(0.4f, 1.0f, 0.0f);
    CHECK(D.yaw_rate() < -0.1f);                                  // (steered right: clockwise seen from above)
    CHECK(D.car.tyre_hold(0) < 1.0f);                             // (the outer front tyre works: part of its patch slides)
    for (int i = 0; i < 480; ++i) D.drive(-1.0f, 0.0f, 0.0f);
    CHECK(D.speed() < 0.5f);
    REQUIRE(D.car.finite());
    // the tyre before it is still there, and says every patch holds
    Driver O; O.init(0, 0);
    CHECK(!O.car.brush());
    for (int i = 0; i < 240; ++i) O.drive(1.0f, 0.0f, 0.0f);
    CHECK(O.v_fwd() > 5.0f);
}

TEST_CASE("the car on the brush tyre against the tyre before it: the numbers", "[tyre][tyre_bench]") {
    std::printf("\n[tyre_bench] kind        tyre   0-100  top    brake 100-0     on the lock at 60        foot down   left-right at 100   handbrake at 70     lift-off  step\n");
    std::printf("[tyre_bench]                    s      km/h   m      g        g     slip deg  yaw gain  slip deg    slip deg  settle s  rad/s  turned deg  slip deg  us\n");
    for (int kind = 0; kind < 5; ++kind) {
        Bench r[2];
        for (int m = 0; m < 2; ++m) {
            r[m] = bench(kind, m);
            const Bench& b = r[m];
            std::printf("[tyre_bench] %-11s %-6s %5.2f  %5.1f  %5.1f  %4.2f     %4.2f  %+6.1f    %4.2f      %5.1f%s     %5.1f     %4.2f      %4.2f   %6.1f      %5.1f     %5.1f\n",
                        kKindName[kind], m ? "brush" : "before", double(b.t100), double(b.top), double(b.brake_m), double(b.brake_g), double(b.corner_g), double(b.corner_beta), double(b.corner_gain),
                        double(b.power_beta), b.power_spun ? "*" : " ", double(b.lane_beta), double(b.lane_settle), double(b.hand_yaw), double(b.hand_turn), double(b.lift_beta), double(b.us_per_step));
            CHECK(b.finite);
            std::printf("[tyre_bench]   the lock thrown left and right from 60: slip up to %.1f deg, roll up to %.1f deg, %.0f km/h at the end\n", double(b.swing_beta), double(b.swing_roll), double(b.swing_end));
        }
        // what must hold for the brush tyre to be the default: as controllable as the tyre before it
        INFO(kKindName[kind]);
        CHECK(r[1].t100 > 0.0f);
        CHECK(r[1].us_per_step < r[0].us_per_step * 1.5f + 30.0f);      // (no dearer to simulate - loosely: the machine is shared)
        CHECK(r[1].t100 < r[0].t100 * 1.10f + 0.3f);
        CHECK(r[1].top > r[0].top * 0.97f);
        CHECK(r[1].brake_m < r[0].brake_m * 1.10f);
        CHECK(r[1].corner_g > r[0].corner_g * 0.92f);
        CHECK(r[1].power_beta < std::max(r[0].power_beta * 1.25f, 12.0f));      // (the foot down on the lock: it steps out no further)
        CHECK(r[1].lane_settle < 1.0f);
        // (2026-12-04, the soft tyre: a key's left-right at 100 may slide up to 12 degrees and lifting off at the limit
        //  may step the tail out to 25 (more for a car that did before) - the reference game's car slides 11.7 and 32 there
        //  (tests/test_car_compare.cpp); the limits of 7 and 5 were the stiff tyre's, that hardly slid at all. Still: it
        //  settles within the second above, and it never spins.)
        CHECK(r[1].lane_beta < 12.0f);
        CHECK(r[1].lift_beta < std::max(r[0].lift_beta * 1.25f, 25.0f));
        CHECK(r[1].hand_turn > 0.9f * r[0].hand_turn);            // (the handbrake still turns the car)
    }
    std::printf("[tyre_bench] slope hold (handbrake + brake, 5 s after settling): moved m / fastest shake m/s\n");
    for (int m = 0; m < 2; ++m) {
        float mv[4], sh[4];
        slope_hold(0, m, 15.0f, true, mv[0], sh[0]);
        slope_hold(0, m, 15.0f, false, mv[1], sh[1]);
        slope_hold(3, m, 25.0f, true, mv[2], sh[2]);
        slope_hold(3, m, 25.0f, false, mv[3], sh[3]);
        std::printf("[tyre_bench] %-6s saloon 15 deg across %.3f / %.3f, along %.3f / %.3f; off-roader 25 deg across %.3f / %.3f, along %.3f / %.3f\n", m ? "brush" : "before",
                    double(mv[0]), double(sh[0]), double(mv[1]), double(sh[1]), double(mv[2]), double(sh[2]), double(mv[3]), double(sh[3]));
        if (m == 1) for (int i = 0; i < 4; ++i) { CHECK(mv[i] < 0.10f); CHECK(sh[i] < 0.06f); }
    }
    {   // the grounds: the peak across and what is left sliding flat out, as shares of the road's peak
        tyre::Params p;
        auto peak = [&](const tyre::Surface& s) { float m = 0.0f; for (int i = 1; i <= 100; ++i) m = std::max(m, -lat(p, 0.01f * float(i), 4000.0f, s).fy); return m; };
        const float road = peak(tyre::surface_of(tyre::kRoad));
        std::printf("[tyre_bench] grounds (peak / sliding, of the road's peak):");
        for (int g = 0; g < tyre::kGroundCount; ++g) std::printf(" %s %.2f / %.2f;", tyre::ground_name(g), double(peak(tyre::surface_of(g)) / road), double(-lat(p, 1.0f, 4000.0f, tyre::surface_of(g)).fy / road));
        std::printf("\n");
    }
    // the tyre alone: time for a step
    {
        tyre::Params p; tyre::State st; tyre::In in;
        in.load = 4000.0f; in.v_lon = 20.0f; in.v_roll = 20.6f; in.v_lat = 1.2f; in.dt = 1.0f / 1440.0f;
        float sum = 0.0f;
        const int N = 2000000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < N; ++i) { in.v_lat = 1.2f + 0.2f * float(i & 7); sum += tyre::step(p, kRoadS, st, in).fy; }
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / double(N);
        std::printf("[tyre_bench] one tyre step: %.0f ns (checksum %.0f)\n", ns, double(sum));
        CHECK(ns < 2000.0);
    }
}
