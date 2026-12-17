// Gunfire's look (engine/gun_fx.h): the flash pool's cap, flash timing, tracer cadence, casing launch bounds.
#include <catch2/catch_test_macros.hpp>

#include "engine/gun_fx.h"
#include "anim/pistol_hold.h"
#include "anim/rook_hold.h"
#include <algorithm>
#include <string_view>

using namespace vibe::gunfx;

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
