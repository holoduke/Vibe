// What people do while they stand about (npc/pastime.h).
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include "npc/beach_life.h"
#include "server/views.h"
#include "npc/pastime.h"
using namespace vibe::npc;
namespace npc = vibe::npc;

TEST_CASE("a pastime survives the wire", "[npc][pastime]") {
    for (int k = 1; k < pastime::kKinds; ++k) {
        const float t = float(uint8_t(std::lround(pastime::code(pastime::Kind(k)) * 20.0f))) * 0.05f;
        CHECK(pastime::of(t) == k);
    }
    CHECK(pastime::of(0.0f) == pastime::None);
}

TEST_CASE("most people just stand, some smoke, few search", "[npc][pastime]") {
    int n = 0, by[pastime::kKinds]{};
    for (uint32_t who = 0; who < 400; ++who)
        for (double t = 0; t < 2000; t += 5.0) { ++n; ++by[pastime::now(who, t, { true, false, true, false, true })]; }
    const auto share = [&](int k) { return double(by[k]) / n; };
    CHECK(share(pastime::None) > 0.60);
    const double smoke = share(pastime::SmokeA) + share(pastime::SmokeB);
    CHECK(smoke > 0.05); CHECK(smoke < 0.18);
    const double search = share(pastime::SearchGround) + share(pastime::SearchSquat) + share(pastime::Pockets);
    CHECK(search > 0.002); CHECK(search < 0.04);
}

TEST_CASE("nobody smokes indoors and a jogger only rests", "[npc][pastime]") {
    for (uint32_t who = 0; who < 300; ++who)
        for (double t = 0; t < 800; t += 3.0) {
            const auto in = pastime::now(who, t, { false, false, false, true, true });
            CHECK_FALSE(pastime::smoking(in));
            const auto jog = pastime::now(who, t, { true, true, true, false, true });
            CHECK((jog == pastime::None || jog >= pastime::JogRest || jog == pastime::TieShoe));
        }
}

TEST_CASE("another machine sees the pastime begin and end", "[npc][pastime][net]") {
    npc::View v; v.id = 7; v.kind = npc::Kind::Person; v.pose = npc::Pose::Stand; v.pos = glm::vec3(10, 2, 5);
    const auto over = [](const npc::View& in, float age, vibe::server::Ent& e) {
        vibe::server::pack_view(in, e);
        vibe::server::Shown s; s.id = e.id; s.cls = e.cls; s.slow_n = e.slow_n; s.slow_tick = e.slow_tick; s.slow_age = age;
        std::copy(std::begin(e.slow), std::end(e.slow), std::begin(s.slow));
        s.has_dyn = true; s.pos = in.pos; s.yaw = in.yaw;
        npc::View out; REQUIRE(vibe::server::unpack_view(s, out));
        return out;
    };
    vibe::server::Ent none, some;
    CHECK(over(v, 0.0f, none).act_t == 0.0f);
    for (int k = 1; k < pastime::kKinds; ++k) {
        v.act_t = pastime::code(pastime::Kind(k));
        const auto got = over(v, 3.0f, some);
        CHECK(pastime::of(got.act_t) == k);
        CHECK(got.item == 0);
        CHECK(std::memcmp(none.slow, some.slow, sizeof none.slow) != 0);      // (a change: so it is sent)
    }
    v.style = npc::beachlife::kHit; v.act_t = 5.0f;                          // (a ball game runs on between two tellings)
    CHECK(std::abs(over(v, 1.0f, some).act_t - (5.0f + npc::beachlife::kClockRate)) < 0.06f);
}
