// Gunfire's look (engine/gun_fx.h): the flash pool's cap, flash timing, tracer cadence, casing launch bounds.
#include <catch2/catch_test_macros.hpp>

#include "engine/gun_fx.h"
#include "engine/gpu_decal_record.h"
#include "engine/wall_impact.h"
#include "engine/car_panel_hit.h"
#include "anim/pistol_hold.h"
#include "anim/rook_hold.h"
#include <algorithm>
#include <string_view>

using namespace vibe::gunfx;

TEST_CASE("gunfx: the wheel arch stays clear and a later panel block can stop the ray", "[gunfx]") {
    namespace bm = vibe::bullet_mark;
    glm::vec3 n{};
    float t = 2.f;
    CHECK_FALSE(bm::tyre({-1,.37f,.37f},{2,0,0},.12f,.4f,t,n));
    CHECK(bm::tyre({-1,.19f,.15f},{2,0,0},.12f,.4f,t,n));
    CHECK(std::abs(t-.44f) < 1e-5f);
    CHECK(bm::tyre({0,1,0},{0,-2,0},.12f,.4f,t,n));
    CHECK(std::abs(t-.30f) < 1e-5f);
    bm::Panel panel;
    panel.positions = {{0,0,0},{0,1,0},{0,0,1},{5,0,0},{5,1,0},{5,0,1}};
    for (int i=0; i<32; ++i) panel.indices.insert(panel.indices.end(), {0,1,2});
    panel.indices.insert(panel.indices.end(), {3,4,5});
    panel.build();
    CHECK(panel.trace({4,.3f,.4f},{5,0,0},t,n));
    CHECK(std::abs(t-.2f) < 1e-5f);
    CHECK_FALSE(panel.trace({4,.3f,.4f},{2,0,0},t,n));
}

TEST_CASE("gunfx: a wall between the eye and the tracer stops the shot", "[gunfx]") {
    using vibe::bullet_mark::blocks_launch;
    const glm::vec3 wall(0,0,-1);
    CHECK(blocks_launch(true,false,wall));
    CHECK_FALSE(blocks_launch(false,false,wall));
    CHECK_FALSE(blocks_launch(true,true,wall));  // a moving prop still needs the physical hit
    CHECK_FALSE(blocks_launch(true,false,{0,1,0}));
}

TEST_CASE("gunfx: facade marks track the shot across raised cladding", "[gunfx]") {
    namespace bm = vibe::bullet_mark;
    const glm::vec3 n(0,0,-1);
    for (float slope : {0.f, .5f, -1.3f, 2.f, 5.f}) {
        const auto dir = glm::normalize(glm::vec3(slope,0,1));
        auto mark = bm::make({},n,dir,bm::Stone,1.f,.5f);
        const auto before = mark;
        bm::project_wall(mark,dir);
        CHECK(glm::dot(bm::wall_normal(mark),n) > .999f);
        CHECK(glm::dot(mark.y,bm::wall_normal(mark)) > 0.f);
        const auto local = [&](glm::vec3 p) {
            const auto v = p-mark.pos;
            const float h = glm::dot(v,n)/glm::dot(mark.y,n);
            return glm::vec2(glm::dot(v-mark.y*h,mark.x)/glm::dot(mark.x,mark.x),h);
        };
        CHECK(glm::length(mark.x-before.x) == 0.f);
        CHECK(glm::length(mark.z-before.z) == 0.f);
        CHECK(std::abs(local({}).x) < .001f);
        CHECK(std::abs(local({}).y) < .62f);
        if (std::abs(slope) <= 2.f) {
            // The fire station tower's brick ribs project 14 cm beyond its box.
            const auto front = local(-dir*(.14f/dir.z));
            CHECK(std::abs(front.x) < .001f);
            CHECK(std::abs(front.y) < .62f);
        }
        CHECK(std::abs((mark.pos+mark.y).x) <= .461f);
        CHECK(local(-n*.12f).y < -1.f);  // no transfer through the wall
    }
    for (auto material : {bm::Paint,bm::Metal,bm::Wood,bm::Asphalt}) {
        auto mark = bm::make({},n,-n,material,1.f,.5f);
        const auto y = mark.y;
        bm::project_wall(mark,-n);
        CHECK(glm::length(mark.y-y)==0.f);
        CHECK(glm::length(mark.pos)==0.f);
    }
}

TEST_CASE("gunfx: depth writes follow nearby bullet marks and their lifetime", "[gunfx]") {
    using namespace vibe;
    constexpr glm::vec4 planes[4] = {{1,0,0,1},{-1,0,0,1},{0,1,0,1},{0,-1,0,1}};
    GpuDecalRec r{{0,0,10,12},{.16f,0,0,90},{0,.05f,0,0},{0,0,.1f,5},
                  {uint32_t(bullet_mark::kLook + bullet_mark::Paint) | (39u << 8),0,0,0}};
    const glm::vec3 eye(0.f);
    CHECK(r.needs_depth(eye,400,planes));
    CHECK_FALSE(r.needs_depth(eye,300,planes));
    r.c.x = 1.05f;
    CHECK(r.needs_depth(eye,400,planes));
    r.c.x = 1.5f;
    CHECK_FALSE(r.needs_depth(eye,400,planes));
    CHECK_FALSE(r.expired(101.9f));
    CHECK(r.expired(102.1f));
    r.ax.w = 0.f;
    CHECK_FALSE(r.expired(200.f));
    r.c.x = 0;
    r.p.x = 11u | (39u << 8);  // regular tyre decal in the same ring slot
    CHECK_FALSE(r.needs_depth(eye,400,planes));
}

TEST_CASE("gunfx: marks keep a metric frame under grazing hits and moving doors", "[gunfx]") {
    namespace bm = vibe::bullet_mark;
    const glm::vec3 p(0.9f,0.8f,1.3f), n(1,0,0);
    const auto head = bm::make(p,n,-n,bm::Paint,1.f,.7f);
    const auto rake = bm::make(p,n,{-.01f,0,1},bm::Paint,1.f,.7f);
    CHECK(glm::length(head.x) == glm::length(head.z));
    CHECK(glm::length(rake.x) > glm::length(head.x)*1.8f);
    CHECK(glm::length(rake.x) < glm::length(head.x)*2.f);
    CHECK(glm::dot(rake.x,glm::vec3(0,0,1)) > 0.f);
    CHECK(glm::dot(rake.x,rake.y) == 0.f);
    CHECK(glm::dot(rake.z,rake.y) == 0.f);
    const glm::mat4 door(glm::vec4(0,0,1,0),glm::vec4(0,1,0,0),glm::vec4(-1,0,0,0),glm::vec4(32,10,75,1));
    const auto moved = rake.transformed(door);
    CHECK(glm::distance(moved.pos,glm::vec3(30.7f,10.8f,75.9f)) < .0001f);
    CHECK(glm::distance(moved.y,glm::vec3(0,0,.047f)) < .0001f);
    CHECK(moved.seed == rake.seed);
    CHECK(moved.look() == rake.look());
    CHECK(glm::length(bm::make(p,n,-n,bm::Soil,1.f,.7f).z) > glm::length(head.z));
    CHECK(glm::length(bm::make(p,n,-n,bm::Paint,.54f,.7f).z) < glm::length(head.z));
}

TEST_CASE("gunfx: a finite shot finds the nearest panel from either side and passes through open space", "[gunfx]") {
    using vibe::bullet_mark::triangle;
    const glm::vec3 a(0,0,0), b(0,1,0), c(0,0,1), p(-1,.2f,.2f), step(3,0,0);
    glm::vec3 n{};
    float t = 2.f;
    CHECK_FALSE(triangle(p,step*.25f,a,b,c,t,n));
    CHECK_FALSE(triangle(p,{0,1,0},a,b,c,t,n));
    CHECK_FALSE(triangle({-1,.8f,.8f},step,a,b,c,t,n));
    CHECK(t == 2.f);
    REQUIRE(triangle(p,step,c,b,a,t,n));
    CHECK(std::abs(3*t-1.f) < 1e-5f);
    CHECK(glm::dot(n,step) < 0.f);
    CHECK_FALSE(triangle(p-glm::vec3(1,0,0),step,a,b,c,t,n));
    REQUIRE(triangle({.5f,.2f,.2f},-step,a,b,c,t,n));
    CHECK(glm::dot(n,step) > 0.f);
    CHECK(std::abs(3*t-.5f) < 1e-5f);
}

TEST_CASE("gunfx: the flash pool never grows past its cap and writes over the oldest", "[gunfx]") {
    Ring<Flash, 8> r;
    Rng rng;
    for (int i = 0; i < 50; ++i) r.push(make_flash(glm::vec3(float(i), 0, 0), glm::vec3(0, 0, -1), Gun::Rifle, rng));
    REQUIRE(r.count() == 8);
    REQUIRE(Ring<Flash, 8>::capacity() == 8);
    r.each([](Flash& f) { f.age = 1.0f; });
    r.reap([](const Flash& f) { return f.age >= style_of(f.gun).life_s; });
    REQUIRE(r.count() == 0);
    r.push(Flash{});
    REQUIRE(r.count() == 1);
}

TEST_CASE("gunfx: a flash is 2-4 frames, pistol quicker than rifle, full at once and gone at its end", "[gunfx]") {
    for (Gun g : { Gun::Rifle, Gun::Pistol, Gun::Shotgun }) {
        const Style& s = style_of(g);
        REQUIRE(s.life_s >= 1.5f / 60.0f);
        REQUIRE(s.life_s <= 4.0f / 60.0f);
        REQUIRE(flash_k(0.0f, s.life_s) == 1.0f);
        REQUIRE(flash_k(s.life_s, s.life_s) == 0.0f);
        REQUIRE(flash_k(s.life_s * 0.5f, s.life_s) > 0.2f);
        REQUIRE(flash_k(s.life_s * 0.5f, s.life_s) < 0.8f);
    }
    REQUIRE(style_of(Gun::Pistol).life_s < style_of(Gun::Rifle).life_s);
    REQUIRE(style_of(Gun::Pistol).core_r < style_of(Gun::Rifle).core_r);
    REQUIRE(style_of(Gun::Shotgun).tongue_w > style_of(Gun::Rifle).tongue_w);
}

TEST_CASE("gunfx: tracer cadence - every n-th round full, the rest dimmed", "[gunfx]") {
    Style s = style_of(Gun::Rifle);
    s.tracer_every = 3; s.tracer_dim = 0.2f;
    Cadence c;
    int full = 0;
    for (int i = 0; i < 30; ++i) { const float k = c.next(s); if (k == 1.0f) ++full; else REQUIRE(k == 0.2f); }
    REQUIRE(full == 10);
    Cadence p; for (int i = 0; i < 20; ++i) REQUIRE(p.next(style_of(Gun::Pistol)) == 0.0f);      // (a pistol: no tracers)
    Cadence r; int tr = 0; for (int i = 0; i < 20; ++i) if (r.next(style_of(Gun::Rifle)) > 0.0f) ++tr;
    REQUIRE(tr >= 4); REQUIRE(tr <= 7);      // (a rifle: every 3rd - 5th round)
}

TEST_CASE("gunfx: a casing goes out to the right, up, and lands within a believable distance", "[gunfx]") {
    Rng rng;
    const glm::vec3 right(1, 0, 0), up(0, 1, 0), fwd(0, 0, -1);
    for (int i = 0; i < 200; ++i) {
        const glm::vec3 v = casing_launch(right, up, fwd, rng);
        REQUIRE(v.x > 2.0f);
        REQUIRE(v.x < 3.7f);
        REQUIRE(v.y > 1.0f);
        REQUIRE(v.z > 0.0f);                                // (a little back, toward the shooter)
        const float d = casing_rest_distance(v, 1.4f);      // (from shoulder height)
        REQUIRE(d > 0.8f);
        REQUIRE(d < 3.5f);
    }
}

TEST_CASE("gunfx: a magazine counts down, stops the gun when empty, the laser is not counted", "[gunfx]") {
    Ammo a(mag_size(Gun::Rifle));
    REQUIRE(a.size == 30);
    for (int i = 0; i < 30; ++i) { REQUIRE(a.can_fire()); a.shot(); }
    REQUIRE(a.empty());
    REQUIRE(!a.can_fire());
    a.shot();
    REQUIRE(a.left == 0);
    a.refill();
    REQUIRE(a.full());
    Ammo l(mag_size(Gun::Laser));
    REQUIRE(!l.counted());
    for (int i = 0; i < 100; ++i) l.shot();
    REQUIRE(l.can_fire());
}

TEST_CASE("gunfx: a reload's steps come once each, in order, whatever the frame rate", "[gunfx]") {
    for (Gun gun : { Gun::Rifle, Gun::Pistol }) {
        const bool pistol = gun == Gun::Pistol;
        vibe::anim::WeaponDef weapon;
        if (pistol) vibe::anim::pistol::configure_reload(weapon);
        const float total = weapon.reload_time;
        const auto times = vibe::anim::reload_times(weapon);
        CHECK(reload_step_at(ReloadStep::MagOut, pistol) == times.mag_out);
        CHECK(reload_step_at(ReloadStep::Grab, pistol) == times.grab);
        CHECK(reload_step_at(ReloadStep::MagIn, pistol) == times.mag_in);
        CHECK(reload_step_at(ReloadStep::Bolt, pistol) == times.chamber);
        for (float dt : { 1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 240.0f, .20f }) {
            uint32_t seen = 0;
            int next = 0;
            for (float t = 0.f; t < total; t += dt) {
                const uint32_t m = reload_steps(t, t + dt, total, pistol);
                REQUIRE((m & seen) == 0);
                for (int i = 0; i < 5; ++i) if (m & (1u << i)) {
                    REQUIRE(i == next);
                    ++next;
                    const int clip = reload_clip(gun, ReloadStep(i));
                    if (i == int(ReloadStep::Done)) {
                        REQUIRE(clip == -1);
                        continue;
                    }
                    REQUIRE(clip == i + (pistol ? 4 : 0));
                    const std::string_view name = reload_clips[clip];
                    REQUIRE(name.starts_with("reload_pistol_") == pistol);
                    constexpr std::string_view ends[] = {"mag_out", "pouch", "mag_in", "bolt"};
                    REQUIRE(name.ends_with(ends[i]));
                }
                seen |= m;
            }
            REQUIRE(seen == 0x1Fu);
        }
    }
    REQUIRE(reload_step_at(ReloadStep::MagOut) == 0.18f);   // (the animator's rifle phase ends: docs/animation/reload.md)
    REQUIRE(reload_step_at(ReloadStep::MagIn, true) == 0.88f);
}

TEST_CASE("Rook opens before ejection, seats two shells, then locks", "[gunfx][rook]") {
    namespace r = vibe::rook;
    vibe::anim::WeaponDef w;
    vibe::anim::fit_rook(w);
    REQUIRE(w.break_action);
    REQUIRE(player_slot(4) == Gun::Shotgun);
    Ammo a(mag_size(Gun::Shotgun));
    REQUIRE(a.left == 2);
    a.shot(); a.shot();
    REQUIRE(a.empty());
    const glm::vec3 fore = w.grip_l - w.grip_r;
    REQUIRE(glm::distance(r::hand(0,fore,{}),fore) < .0001f);
    REQUIRE(glm::distance(r::hand(1,fore,{}),fore) < .0001f);
    REQUIRE(r::opened(r::eject) > .99f);
    REQUIRE(r::opened(r::lock) < .01f);
    REQUIRE(r::socket(r::eject,0).y > r::mouth.y);
    for (int side : {-1,1}) {
        const auto press = r::hand(r::seat,fore,{});
        REQUIRE(glm::distance(r::shell_base(r::seat,side,press),r::socket(r::seat,side)) < .0001f);
        REQUIRE(glm::distance(r::socket(0,side),r::socket(1,side)) < .0001f);
    }
    for (float dt : {.004f,.016f,.076f,.26f}) {
        uint32_t seen=0;
        for (float t=0;t<w.reload_time;t+=dt) {
            uint32_t m=reload_steps(t,t+dt,w.reload_time,false,true);
            REQUIRE((m & seen)==0);
            seen |= m;
        }
        REQUIRE(seen==31u);
    }
    for (int i=0;i<4;++i) {
        const int c=reload_clip(Gun::Shotgun,ReloadStep(i));
        REQUIRE(c==8+i);
        CHECK(std::string_view(reload_clips[c]).starts_with("rook_"));
    }
    for (glm::vec3 d : {glm::vec3(0,0,-1),glm::vec3(0,1,0)}) {
        for (int i=1;i<r::pellets;++i) {
            glm::vec3 p=r::direction(d,i,.64f);
            CHECK(std::abs(glm::length(p)-1.f)<.00001f);
            CHECK(glm::dot(d,p)>.997f);
            CHECK(glm::dot(d,p)<1.f);
        }
    }
}

TEST_CASE("gunfx: a casing lands in under a second from shoulder height", "[gunfx]") {
    Rng rng;
    for (int i = 0; i < 50; ++i) {
        const float t = casing_land_time(casing_launch(glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, -1), rng), 1.4f);
        REQUIRE(t > 0.5f);
        REQUIRE(t < 0.95f);
    }
}

TEST_CASE("gunfx: a ricochet only at a grazing angle, never head-on", "[gunfx]") {
    for (int i = 0; i <= 100; ++i) {
        const float u = float(i) / 100.0f;
        REQUIRE(!ricochets(0.5f, u));          // (30 degrees)
        REQUIRE(!ricochets(1.0f, u));          // (head-on)
    }
    int n = 0;
    for (int i = 0; i < 100; ++i) n += ricochets(0.05f, float(i) / 100.0f) ? 1 : 0;
    REQUIRE(n > 30);
    REQUIRE(n < 90);
}

TEST_CASE("gunfx: a casing and a magazine fall, bounce low, never sink, and come to rest", "[gunfx]") {
    for (bool mag : { false, true }) {
        Bit b; b.mag = mag; b.floor_y = 0.0f; b.pos = glm::vec3(0.0f, 1.4f, 0.0f);
        b.vel = mag ? glm::vec3(0.0f, -0.5f, 0.0f) : glm::vec3(2.8f, 1.6f, 0.5f); b.spin = 30.0f;
        float top_after_first = 0.0f; int heard = 0;
        for (int i = 0; i < 600; ++i) {
            if (bit_step(b, 1.0f / 120.0f)) ++heard;
            REQUIRE(b.pos.y >= b.floor_y);
            if (b.bounces >= 1) top_after_first = std::max(top_after_first, b.pos.y);
        }
        REQUIRE(b.resting);
        REQUIRE(top_after_first < 0.12f);          // (a low hop, not a ball's bounce)
        REQUIRE(heard <= 2);
        if (!mag) REQUIRE(glm::length(glm::vec2(b.pos.x, b.pos.z)) < 4.0f);
    }
}

TEST_CASE("by day a gun's flash is small, one shot in four shows a real one; in the dark every one is whole", "[gunfx]") {
    int big = 0; float sum = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const float rot = 6.2831853f * (float(i) + 0.5f) / 400.0f, d = day_size(rot, 1.0f);
        REQUIRE(day_size(rot, 0.0f) == 1.0f);
        REQUIRE(d > 0.25f); REQUIRE(d < 0.75f);
        REQUIRE(day_size(rot, 0.5f) > d);
        big += d > 0.6f; sum += d;
    }
    REQUIRE(big == 100);
    REQUIRE(sum / 400.0f < 0.50f);
    REQUIRE(day_light(0.0f) == 1.0f); REQUIRE(day_light(1.0f) < 0.3f);
}
