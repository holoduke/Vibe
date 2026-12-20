// The driven car's voice (engine/car_voice.h) and the road under it (engine/road_synth.h): the rules
// that tell its live engine what to do - start, stop, idle, shifts, limiter, over-run, turbo - and
// what the cabin and the ground do to the sound. Tag [carsnd].
#include "engine/car_voice.h"
#include "engine/car_powertrain_sound.h"
#include "engine/live_engine.h"
#include "engine/northbank_cars.h"
#include <fstream>
#include <filesystem>
#include "engine/road_synth.h"
#include "engine/tyre_voice.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

namespace cv = vibe::car_voice;

namespace {
cv::Kind sporty() { cv::Kind k; k.idle_rpm = 900.0f; k.max_rpm = 7000.0f; k.shift_time = 0.25f; k.pops = 0.9f; return k; }
cv::In at(float rpm, float pedal, int gear, bool on = true) { cv::In i; i.dt = 1.0f / 60.0f; i.on = on; i.rpm = rpm; i.pedal = pedal; i.gear = gear; return i; }
float rms(const std::vector<float>& v, size_t from = 0) { double s = 0.0; for (size_t i = from; i < v.size(); ++i) s += double(v[i]) * v[i]; return float(std::sqrt(s / double(v.size() - from))); }
}

TEST_CASE("every engine sound set has live synthesis and the diesel order covers every cylinder", "[carsnd]") {
    namespace fs = std::filesystem;
    const auto assets = fs::path(VIBE_SOURCE_DIR)/"assets";
    int count = 0;
    for (const auto& file : fs::directory_iterator(assets/"sounds/engines")) {
        if (file.path().extension() != ".txt") continue;
        ++count;
        const auto* m = cv::motor(file.path().string());
        REQUIRE(m);
        INFO(m->kind);
        if (!m->diesel()) {
            REQUIRE(fs::exists(assets/"engine_sim"/(m->kind=="police" ? "saloon.mr" : std::string(m->kind)+".mr")));
            continue;
        }
        cv::Diesel d(*m);
        for (int i=1;i<=d.count;++i) REQUIRE(std::string_view(m->order).find(char('0'+i)) != std::string_view::npos);
        double energy = 0, broken = 0;
        cv::Diesel damaged(*m);
        for (int j=0;j<22050;++j) {
            const auto a=d.sample(m->rated,.85f,.6f,true,0,0);
            const auto b=damaged.sample(m->rated,.85f,.6f,true,.85f,1);
            energy += a.pipe*a.pipe;
            broken += (a.pipe-b.pipe)*(a.pipe-b.pipe);
        }
        REQUIRE(energy>1);
        REQUIRE(energy<22050*.4);
        REQUIRE(broken>1);
        // Unfuelled cylinders still pump air during run-down. Once
        // stationary only resonator decay should remain.
        double pumping=0;
        for (int j=0;j<22050;++j) {
            const float p=d.sample(600,0,0,false,0,0).pipe;
            if (j>=11025) pumping+=p*p;
        }
        REQUIRE(pumping>.0001);
        REQUIRE(pumping<energy*.12);
        for (int j=0;j<22050;++j) d.sample(0,0,0,false,0,0);
        REQUIRE(std::abs(d.sample(0,0,0,false,0,0).pipe)<.001f);
    }
    REQUIRE(count==std::size(cv::motors));
}

TEST_CASE("The Northbank single-seater uses its own naturally aspirated engine through redline", "[carsnd][racecars]") {
    namespace fs = std::filesystem;
    using namespace vibe::northbank;
    const auto root = fs::path(VIBE_SOURCE_DIR);
    CHECK(is_formula("assets/apex8"));
    CHECK(is_formula("assets\\apex8"));
    CHECK_FALSE(is_formula("assets/comet27"));
    const auto set = sound_set("assets/apex8");
    REQUIRE(set == "assets/sounds/engines/apex8.txt");
    const auto* motor = cv::motor(set);
    REQUIRE(motor);
    CHECK_FALSE(motor->diesel());
    CHECK(motor->rated == formula_redline);
    const auto kind = cv::kind_of("apex8", 1950, formula_redline, .054f);
    CHECK_FALSE(kind.turbo);
    cv::OwnEngine engine;
    for (int i = 0; i < 180; ++i) {
        const auto out = engine.step(kind, at(i < 90 ? 1950.f : formula_redline, 1.f, 7));
        REQUIRE(out.boost == 0.f);
        REQUIRE(out.spool == 0.f);
    }
    std::ifstream loops(root / set);
    int rpm, last = 0;
    std::string on, off;
    while (loops >> rpm >> on >> off) {
        REQUIRE(rpm > last);
        REQUIRE(rpm - last <= (last ? 1100 : 1950));
        for (const auto& file : {on, off}) {
            CHECK(file.find("apex8_") == 0);
            REQUIRE(fs::file_size((root / set).parent_path() / file) > 44100);
        }
        last = rpm;
    }
    CHECK(last >= formula_redline - 100);
}

TEST_CASE("A close race pack leaves room for the driver's engine", "[carsnd]") {
    CHECK(cv::field_gain(0)==1);
    CHECK(cv::field_gain(1)==1);
    CHECK(cv::field_gain(2)<cv::field_gain(1));
    const float five=cv::field_gain(5);
    CHECK(five<cv::field_gain(2));
    CHECK(5*five*five>1);
    CHECK(5*five*five<2);
}

TEST_CASE("The Northbank GT has its own V8 recordings up to the ignition cut", "[carsnd][racecars]") {
    using namespace vibe::northbank;
    namespace fs=std::filesystem;
    const auto set=sound_set("assets/comet27");
    REQUIRE(set=="assets/sounds/engines/comet27.txt");
    const auto* motor=cv::motor(set);
    REQUIRE(motor);
    REQUIRE(motor->rated==gt_redline);
    REQUIRE_FALSE(motor->diesel());
    const auto file=fs::path(VIBE_SOURCE_DIR)/set;
    std::ifstream loops(file);
    int rpm,last=0;
    std::string on,off;
    while (loops>>rpm>>on>>off) {
        REQUIRE(rpm>last);
        REQUIRE(rpm-last<=(last ? 1000:1250));
        REQUIRE(on!=off);
        for (const auto& clip:{on,off}) {
            CHECK(clip.starts_with("comet27_"));
            CHECK(fs::file_size(file.parent_path()/clip)>44100);
        }
        last=rpm;
    }
    CHECK(last>=gt_redline-100);
}

TEST_CASE("Northbank can start live V8s after the Apex V12 has produced sound", "[carsnd][racecars]") {
    using namespace std::chrono_literals;
    using vibe::LiveEngine;
    if (!LiveEngine::available()) SKIP("The optional engine simulator is unavailable");

    // Compilation alone missed the fault. The V12 must run its exhaust simulation
    // before the next car compiles, and both engines must stay alive.
    auto start = [](const char* script) {
        INFO(script);
        auto engine = LiveEngine::create(script);
        REQUIRE(engine);
        engine->drive(2500.f, 0.5f);
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        std::vector<float> samples(512);
        while (!engine->failed() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(10ms);
            if (!engine->ready()) continue;
            engine->read(samples.data(), samples.size());
            if (rms(samples) != 0.f) break;
        }
        REQUIRE_FALSE(engine->failed());
        REQUIRE(engine->ready());
        REQUIRE(std::isfinite(rms(samples)));
        REQUIRE(rms(samples) > 0.f);
        return engine;
    };
    auto apex = start("assets/engine_sim/apex8.mr");
    auto muscle = start("assets/engine_sim/muscle.mr");
    auto gt = start("assets/engine_sim/comet27.mr");
    CHECK(muscle->info().find("red line 6500 rpm")!=std::string::npos);
    CHECK(gt->info().find("red line 8100 rpm")!=std::string::npos);
    gt->drive(7700.f,1.f);
    std::vector<float> block(512);
    const auto deadline=std::chrono::steady_clock::now()+2s;
    while (gt->rpm()<7550 && std::chrono::steady_clock::now()<deadline) {
        gt->read(block.data(),block.size());
        std::this_thread::sleep_for(10ms);
    }
    CHECK(gt->rpm()>7550);
}

TEST_CASE("Tyre scrub warns before sliding and distinguishes lock-up from power", "[carsnd]") {
    using vibe::tyre::Scrub;
    CHECK(Scrub::contact(false,.4f,10,20,0).rub==0);
    CHECK(Scrub::contact(true,.4f,.3f,.6f,.3f).rub==0);
    CHECK(Scrub::contact(true,.06f,3,50,52).rub==0);
    const auto near_limit=Scrub::contact(true,.14f,3.5f,25,25);
    CHECK(near_limit.rub>0);
    CHECK(near_limit.squeal==0);
    const auto slide=Scrub::contact(true,.34f,9,25,25);
    const auto lock=Scrub::contact(true,0,0,25,0);
    const auto spin=Scrub::contact(true,0,0,0,25);
    CHECK(slide.squeal==1);
    CHECK(lock.lock==1);
    CHECK(lock.spin==0);
    CHECK(spin.spin==1);
    CHECK(spin.lock==0);
    auto axle=near_limit;
    axle.include(lock);
    axle.include(near_limit);
    CHECK(axle.lock==1);

    auto render=[](bool front,Scrub input,float wet=0.f) {
        vibe::tyre::Voice voice(front);
        std::vector<float> samples(22050);
        voice.set(input,wet);
        voice.read(samples.data(),samples.size());
        for (const float x:samples) if (!std::isfinite(x) || std::abs(x)>=.75f) FAIL("invalid or clipped tyre sample");
        return samples;
    };
    const auto front=render(true,slide);
    const float warning=rms(render(true,near_limit));
    CHECK(warning>.002f);
    CHECK(warning<.5f*rms(front));
    CHECK(rms(front)<.10f);
    CHECK(rms(render(true,slide,1))<rms(front));
    CHECK(rms(render(false,{}))==0);
    // Measure energy in the expected resonance bands of the two axles.
    auto band=[](const std::vector<float>& samples,float hz) {
        cv::Biquad f;
        f.band(hz,10,44100);
        double sum=0;
        for (float x:samples) { const float y=f.run(x); sum+=y*y; }
        return sum;
    };
    const auto rear=render(false,slide);
    CHECK(band(front,1050)>band(front,870));
    CHECK(band(rear,870)>band(rear,1050));
    CHECK(band(render(true,lock),930)>band(render(true,spin),930));
    vibe::tyre::Voice voice(true);
    std::vector<float> samples(front.size());
    voice.set(slide,0);
    voice.read(samples.data(),137);
    voice.read(samples.data()+137,samples.size()-137);
    CHECK(samples==front);
    voice.set({},0);
    voice.read(samples.data(),samples.size());
    CHECK(rms(samples,19000)<.0002f);
}

TEST_CASE("turbo carries speed through a lift and vents under sustained load", "[carsnd]") {
    cv::Turbo t;
    for (int i=0;i<180;++i) t.step(1.f/60,1,1,true);
    REQUIRE(t.gate>.2f);
    const float spin=t.rotor, boost=t.pressure;
    t.step(.05f,1,0,true);
    REQUIRE(t.rotor/spin>t.pressure/boost);
    for (int i=0;i<180;++i) t.step(1.f/60,.22f,0,true);
    REQUIRE(t.pressure<.001f);
    cv::OwnEngine e; e.run_now();
    auto input=at(4800,.8f,3);
    const auto k=sporty();
    input.boosting=true;
    for (int i=0;i<80;++i) e.step(k,input);
    REQUIRE(e.step(k,input).boost>.7f);
    input.boosting=false;
    for (int i=0;i<180;++i) e.step(k,input);
    REQUIRE(e.step(k,input).boost<.01f);
}

TEST_CASE("drivetrain responds to shaft speed, lash, clutch and damage", "[carsnd]") {
    cv::Mechanics m; m.prepare(80);
    m.update(1,1,0);
    REQUIRE(m.sample(0,0,4,0,0,0)==0);
    m.update(1,0,6);
    REQUIRE(m.shock>0);
    m.update(2,.6f,6);
    REQUIRE(m.slip>0);
    float wear=0, motion=0;
    for (int i=0;i<44100;++i) {
        const float v=m.sample(1800,6,4,.6f,0,0);
        motion+=v*v;
    }
    REQUIRE(motion>0);
    REQUIRE(m.slip<.001f);
    for (int i=0;i<44100;++i) {
        const float v=m.sample(1800,6,4,.6f,.9f,0);
        wear+=v*v;
    }
    REQUIRE(wear>motion);
    REQUIRE(m.exhaust(.1f,1)>.15f);
}

TEST_CASE("sound follows clutch bite, negative torque and fuel restoration", "[carsnd]") {
    cv::OwnEngine e; e.run_now();
    const auto k=sporty();
    auto in=at(5500,1,1);
    in.clutch=1; in.shaft_load=.85f;
    e.step(k,in);
    in.gear=2; in.shifting=true; in.clutch=0; in.shaft_load=0;
    for (int i=0;i<24;++i) CHECK(e.step(k,in).throttle==0);
    in.clutch=.5f;
    CHECK(e.step(k,in).throttle==.5f);
    in.clutch=1; in.shifting=false; in.pedal=0; in.shaft_load=-.1f;
    CHECK(e.step(k,in).spark);
    for (int i=0;i<12;++i) e.step(k,in);
    CHECK_FALSE(e.step(k,in).spark);
    in.rpm=1350;
    CHECK_FALSE(e.step(k,in).spark);
    in.rpm=1100;
    CHECK(e.step(k,in).spark);
    in.rpm=5000;
    for (int i=0;i<12;++i) e.step(k,in);
    in.pedal=.2f;
    CHECK(e.step(k,in).spark);
    in.rpm=11000;
    CHECK(e.step(k,in).rpm<=k.max_rpm);
    cv::Mechanics m; m.prepare(100);
    m.update(2,.8f,10,1,.6f);
    m.update(2,0,10,0,0);
    CHECK(m.shock==0);
    m.update(2,0,10,1,-.12f);
    CHECK(m.shock==1);
    CHECK(m.braking>.6f);
}

TEST_CASE("the engine is started by its starter, catches and settles to its idle", "[carsnd]") {
    cv::OwnEngine e;
    const cv::Kind k = sporty();
    cv::Out o = e.step(k, at(900.0f, 0.0f, 0, false));
    REQUIRE_FALSE(o.audible);                                   // (nobody at the wheel: silent)
    o = e.step(k, at(900.0f, 0.0f, 0));
    REQUIRE(e.phase() == cv::OwnEngine::Cranking);
    // cranking: no spark, the starter whines, the crank at about 200 rpm
    float t = 0.0f, top = 0.0f;
    while (e.phase() == cv::OwnEngine::Cranking && t < 2.0f) { o = e.step(k, at(900.0f, 0.0f, 0)); t += 1.0f / 60.0f; if (e.phase() == cv::OwnEngine::Cranking) { REQUIRE_FALSE(o.spark); REQUIRE(o.rpm < 260.0f); REQUIRE(o.rpm > 150.0f); } }
    REQUIRE(t >= cv::kCrankS - 0.05f);
    REQUIRE(t < cv::kCrankS + 0.1f);
    // the catch: spark on, a flare over the idle, then the idle
    while (e.phase() == cv::OwnEngine::Catching) { o = e.step(k, at(900.0f, 0.0f, 0)); REQUIRE(o.spark); top = std::max(top, o.rpm); }
    REQUIRE(top > 1.4f * k.idle_rpm);
    REQUIRE(top < 1.7f * k.idle_rpm);
    for (int i = 0; i < 120; ++i) o = e.step(k, at(900.0f, 0.0f, 0));
    REQUIRE(e.phase() == cv::OwnEngine::Running);
    REQUIRE(std::abs(o.rpm - 900.0f) < 0.03f * 900.0f);       // (the idle, wandering a little)
}

TEST_CASE("the idle wanders a little and only at idle", "[carsnd]") {
    cv::OwnEngine e; e.run_now();
    const cv::Kind k = sporty();
    float lo = 1e9f, hi = 0.0f;
    for (int i = 0; i < 600; ++i) { const cv::Out o = e.step(k, at(900.0f, 0.0f, 0)); lo = std::min(lo, o.rpm); hi = std::max(hi, o.rpm); }
    REQUIRE(hi - lo > 0.005f * 900.0f);                         // it moves
    REQUIRE(lo > 900.0f * (1.0f - cv::kWander - 0.001f));     // ... within +-2.5 %
    REQUIRE(hi < 900.0f * (1.0f + cv::kWander + 0.001f));
    for (int i = 0; i < 60; ++i) { const cv::Out o = e.step(k, at(3000.0f, 0.5f, 1)); REQUIRE(o.rpm == 3000.0f); }     // (on the road: the physics' rpm exactly)
}

TEST_CASE("switched off it runs down to nothing in about a second, then is silent", "[carsnd]") {
    cv::OwnEngine e; e.run_now();
    const cv::Kind k = sporty();
    cv::Out o = e.step(k, at(2500.0f, 0.0f, 1));
    float t = 0.0f, prev = 3000.0f;
    o = e.step(k, at(2500.0f, 0.0f, 1, false));
    REQUIRE(e.phase() == cv::OwnEngine::Stopping);
    while (o.audible && t < 5.0f) {
        REQUIRE_FALSE(o.spark);
        REQUIRE(o.rpm <= prev * 1.2f + 1.0f);
        prev = o.rpm;
        o = e.step(k, at(2500.0f, 0.0f, 1, false)); t += 1.0f / 60.0f;
    }
    REQUIRE_FALSE(o.audible);
    REQUIRE(t > 0.7f); REQUIRE(t < 2.0f);
    REQUIRE(e.phase() == cv::OwnEngine::Off);
}

TEST_CASE("a change up takes the throttle off and cuts the spark with the pedal down; a change down blips", "[carsnd]") {
    cv::OwnEngine e; e.run_now();
    const cv::Kind k = sporty();
    for (int i = 0; i < 10; ++i) e.step(k, at(6000.0f, 1.0f, 1));
    int cut = 0, lifted = 0, frames = 0;
    for (int i = 0; i < 30; ++i) {
        const cv::Out o = e.step(k, at(4200.0f, 1.0f, 2));
        if (!o.spark) ++cut;
        if (o.throttle < 0.5f) ++lifted;
        ++frames;
    }
    const float frame = 1.0f / 60.0f;
    REQUIRE(float(cut) * frame > 0.05f);                        // (the first third of 0.25 s)
    REQUIRE(float(cut) * frame < 0.12f);
    REQUIRE(float(lifted) * frame > 0.10f);
    REQUIRE(float(lifted) * frame < 0.25f);
    // easy (pedal half): lift, but no cut
    cv::OwnEngine e2; e2.run_now();
    for (int i = 0; i < 10; ++i) e2.step(k, at(3000.0f, 0.4f, 1));
    for (int i = 0; i < 30; ++i) REQUIRE(e2.step(k, at(2000.0f, 0.4f, 2)).spark);
    // down: the throttle blipped open with the foot off
    float blip = 0.0f;
    for (int i = 0; i < 20; ++i) blip = std::max(blip, e2.step(k, at(2500.0f, 0.0f, 1)).throttle);
    REQUIRE(blip > 0.5f);
}

TEST_CASE("the limiter bounces only with the pedal down at the top", "[carsnd]") {
    cv::OwnEngine e; e.run_now();
    const cv::Kind k = sporty();
    REQUIRE_FALSE(e.step(k, at(6000.0f, 1.0f, 1)).limiter);
    REQUIRE(e.step(k, at(6900.0f, 1.0f, 1)).limiter);
    REQUIRE(e.step(k, at(6800.0f, 1.0f, 1)).limiter);          // (hysteresis)
    REQUIRE_FALSE(e.step(k, at(6900.0f, 0.2f, 1)).limiter);
}

TEST_CASE("Heavy and commercial engines hold rated speed without ignition cuts", "[carsnd]") {
    for (auto name : {"truck","tipper","towtruck","bus","refueller","crashtender","roller","tug","van","ambulance"}) {
        CAPTURE(name);
        const auto k = cv::kind_of(name,600,3000,0.65f);
        cv::OwnEngine e; e.run_now();
        cv::Out o;
        for (int i=0;i<180;++i) {
            o=e.step(k,at(i<30 ? 2600.0f : 3100.0f,1,1));
            CHECK(o.spark);
            CHECK_FALSE(o.limiter);
            CHECK(o.pops==0);
            CHECK(o.rpm<=3000);
            if (i==29) CHECK(o.throttle==1);
            if (i==30) CHECK(o.throttle>0.88f);
        }
        CHECK(o.rpm>2900);
        CHECK(o.throttle>0.35f);
        CHECK(o.throttle<0.65f);
        const auto shift=e.step(k,at(2100,1,2));
        CHECK(shift.spark);
        CHECK(shift.throttle>0);
        CHECK(shift.throttle<o.throttle);
        for (int i=0;i<90;++i) o=e.step(k,at(2200,1,2));
        CHECK(o.throttle>0.99f);
        CHECK(e.step(k,at(2200,0,2)).throttle==0);
    }
}

TEST_CASE("Road limiter ignores short peaks and resets on lift while sports cars cut immediately", "[carsnd]") {
    for (int hz : {30,60,120}) {
        cv::OwnEngine e; e.run_now();
        const auto k=cv::kind_of("saloon",750,6000,0.3f);
        auto input=at(6000,1,2);
        input.dt=1.0f/hz;
        for (int i=0;i<hz/10;++i) CHECK_FALSE(e.step(k,input).limiter);
        for (int i=0;i<hz/10;++i) e.step(k,input);
        CHECK(e.step(k,input).limiter);
        input.pedal=0;
        CHECK_FALSE(e.step(k,input).limiter);
        input.pedal=1;
        CHECK_FALSE(e.step(k,input).limiter);
        cv::OwnEngine sports; sports.run_now();
        CHECK(sports.step(cv::kind_of("sportscar",750,6000,0.3f),input).limiter);
    }
}

TEST_CASE("pops follow a lift at high revs, never at low revs, and not from a diesel", "[carsnd]") {
    const cv::Kind k = sporty();
    cv::OwnEngine e; e.run_now();
    for (int i = 0; i < 20; ++i) e.step(k, at(6000.0f, 1.0f, 2));
    float most = 0.0f; int frames = 0;
    for (int i = 0; i < 180; ++i) { const float p = e.step(k, at(6000.0f - 15.0f * float(i), 0.0f, 2)).pops; most = std::max(most, p); if (p > 0.05f) ++frames; }
    REQUIRE(most > 0.4f);
    REQUIRE(float(frames) / 60.0f < cv::kOverrunS + 0.1f);
    cv::OwnEngine low; low.run_now();
    for (int i = 0; i < 20; ++i) low.step(k, at(2000.0f, 1.0f, 2));
    for (int i = 0; i < 60; ++i) REQUIRE(low.step(k, at(2000.0f, 0.0f, 2)).pops == 0.0f);
    const cv::Kind diesel = cv::kind_of("bus", 600.0f, 2800.0f, 0.4f);
    REQUIRE(diesel.pops == 0.0f);
    REQUIRE(diesel.turbo);
    REQUIRE_FALSE(cv::kind_of("muscle", 700.0f, 6000.0f, 0.3f).turbo);
}

TEST_CASE("a turbo spools with load, and a lift with boost up blows off; no turbo, no boost", "[carsnd]") {
    cv::Kind k = cv::kind_of("truck", 600.0f, 3000.0f, 0.4f);
    cv::OwnEngine e; e.run_now();
    float b = 0.0f;
    for (int i = 0; i < 120; ++i) b = e.step(k, at(2600.0f, 1.0f, 2)).boost;
    REQUIRE(b > 0.7f);
    const cv::Out o = e.step(k, at(2600.0f, 0.0f, 2));
    REQUIRE(o.blowoff == 1u);
    cv::OwnEngine n; n.run_now();
    const cv::Kind na = sporty();
    for (int i = 0; i < 120; ++i) REQUIRE(n.step(na, at(6000.0f, 1.0f, 2)).boost == 0.0f);
}

TEST_CASE("from the seat the exhaust is dull and the boom is there; outside it is bright", "[carsnd]") {
    // a buzzy exhaust (200 Hz pulses with their overtones) and an intake hum: the share over 2 kHz, outside and in
    const float sr = 44100.0f;
    auto run = [&](float cabin) {
        cv::CabinShaper c; c.prepare(sr); c.c = cabin;
        vibe::car_voice::Biquad hp, hp2; hp.high(2000.0f, 0.707f, sr); hp2.high(2000.0f, 0.707f, sr);
        std::vector<float> all, high;
        for (int i = 0; i < 44100; ++i) {
            const float t = float(i) / sr;
            const float ex = std::fmod(t * 200.0f, 1.0f) < 0.1f ? 0.5f : -0.05f;
            const float v = c.run(ex, 0.1f * std::sin(6.2831853f * 90.0f * t), cabin, 0.0f);
            all.push_back(v); high.push_back(hp2.run(hp.run(v)));
        }
        return std::make_pair(rms(all, 4410), rms(high, 4410));
    };
    const auto out = run(0.0f), in = run(1.0f);
    REQUIRE(in.second / in.first < 0.25f * (out.second / out.first));       // (the highs: a quarter of their share at most)
    REQUIRE(in.first > 0.3f * out.first);                                    // (not silent)
}

TEST_CASE("the road: gravel is rougher than asphalt, a wet road hisses, the cabin is duller", "[carsnd]") {
    auto take = [](float road, float dirt, float wet, float cabin) {
        auto* r = new vibe::RoadSynth();
        r->roll.store(0.6f); r->wind.store(0.4f); r->wet.store(wet); r->cabin.store(cabin);
        r->surf[vibe::RoadSynth::Road].store(road); r->surf[vibe::RoadSynth::Dirt].store(dirt);
        std::vector<float> v(44100 * 2);
        r->read(v.data(), v.size());
        vibe::car_voice::Biquad hp; hp.band(3500.0f, 0.7f, 44100.0f);
        std::vector<float> h(v.size());
        for (size_t i = 0; i < v.size(); ++i) h[i] = hp.run(v[i]);
        const float a = rms(v, 22050), b = rms(h, 22050);
        delete r;
        return std::make_pair(a, b);
    };
    const auto asphalt = take(1.0f, 0.0f, 0.0f, 0.0f), gravel = take(0.0f, 1.0f, 0.0f, 0.0f), wet = take(1.0f, 0.0f, 1.0f, 0.0f), seat = take(1.0f, 0.0f, 0.0f, 1.0f);
    REQUIRE(gravel.first > 1.5f * asphalt.first);
    REQUIRE(wet.second > 1.5f * asphalt.second);
    REQUIRE(seat.second < 0.5f * asphalt.second);
    REQUIRE(asphalt.first > 0.0f);
}
