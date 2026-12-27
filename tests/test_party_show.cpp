// [party] engine/party_show.h: the club's records and its light show.
#include <catch2/catch_test_macros.hpp>

#include "engine/party_show.h"

#include <fstream>
#include <set>
#include <sstream>

using namespace vibe;

TEST_CASE("the club's records are there and their parts are in order", "[party]") {
    for (const auto& d : party::kPeak) {
        REQUIRE(d.brk > 0); REQUIRE(d.brk <= d.build); REQUIRE(d.build < d.drop); REQUIRE(d.drop + 8 <= d.bars); REQUIRE(d.drop % 4 == 0);
        std::ifstream f(std::string("assets/music/afterglow_") + d.file + ".ogg", std::ios::binary); REQUIRE(f.good());
    }
    for (const auto& d : party::kWarmUp) { std::ifstream f(std::string("assets/music/afterglow_") + d.file + ".ogg", std::ios::binary); REQUIRE(f.good()); }
    REQUIRE(!party::peak(20.5f)); REQUIRE(party::peak(21.5f)); REQUIRE(party::peak(2.0f)); REQUIRE(!party::peak(12.0f));
}

TEST_CASE("a techno record shows every kind of light, and its drop everything at once", "[party]") {
    std::set<party::Look> all;
    for (int r = 0; r < 4; ++r) {
        const party::Disc& d = party::kPeak[r]; std::set<party::Look> seen;
        for (double b = 0.0; b < d.bars * 4.0; b += 0.05) {
            const auto s = party::look_at(d, r, b); seen.insert(s.look); all.insert(s.look);
            for (float v : { s.heads, s.pars, s.laser, s.uv, s.strobe, s.smoke, s.still, s.floor, s.back }) { REQUIRE(v >= 0.0f); REQUIRE(v <= 1.001f); }
        }
        REQUIRE(seen.size() >= 6);
        REQUIRE(party::look_at(d, r, d.drop * 4.0 - 0.2).heads == 0.0f);                        // black before the drop
        const auto drop = party::look_at(d, r, d.drop * 4.0 + 0.05);
        REQUIRE(drop.part == party::Part::Drop); REQUIRE(drop.laser == 1.0f); REQUIRE(drop.strobe > 0.5f); REQUIRE(drop.smoke > 0.8f);
        if (d.build > d.brk) { const auto br = party::look_at(d, r, d.brk * 4.0 + 1.0); REQUIRE(br.look == party::Look::Smoke); REQUIRE(br.strobe == 0.0f); REQUIRE(br.still < 0.05f); REQUIRE(br.floor < 0.05f); }      // (dark is dark: only what stands behind the crowd is lit)
    }
    REQUIRE(all.size() == size_t(party::Look::Count));
}

TEST_CASE("the strobe never flashes faster than ten times a second and can be put out", "[party]") {
    for (int r = 0; r < 4; ++r) {
        const party::Disc& d = party::kPeak[r]; const double bps = double(d.bpm) / 60.0; int most = 0, on = 0; float was = 0.0f; std::vector<double> at;
        for (double t = 0.0; t * bps < d.bars * 4.0; t += 0.004) {
            const float k = party::look_at(d, r, t * bps).strobe;
            if (k > 0.05f && was <= 0.05f) { at.push_back(t); ++on; int n = 0; for (size_t i = at.size(); i-- > 0 && t - at[i] < 1.0;) ++n; most = std::max(most, n); }
            was = k;
            REQUIRE(party::look_at(d, r, t * bps, 0.0f).strobe == 0.0f);
        }
        REQUIRE(on > 20); REQUIRE(most <= 10);
    }
}

TEST_CASE("lasers stay over the crowd's heads and in the room", "[party]") {
    std::ifstream f("levels/city/places/afterglow/afterglow.rig"); std::stringstream ss; ss << f.rdbuf(); const auto rig = party::parse(ss.str());
    REQUIRE(rig.lasers.size() == 4); REQUIRE(rig.fogs.size() == 2); REQUIRE(rig.strobes.size() == 4); REQUIRE(rig.tubes.size() == 8);
    const glm::vec3 lo(-10.0f, -5.40f, -49.0f), hi(18.0f, -0.62f, -18.0f); float lowest = 9.0f;
    for (int form = 0; form < 4; ++form) for (int k = 0; k < 4; ++k) for (int i = 0; i < party::kLaserBeams[form]; ++i) for (double b = 0.0; b < 32.0; b += 0.7) {
        const auto r = party::laser_ray(form, k, i, b); REQUIRE(std::abs(glm::length(r.d) - 1.0f) < 1e-3f);
        const auto& box = rig.lasers[size_t(k)]; const glm::vec3 z = box.dir, x = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), z)), y = glm::cross(z, x), d = x * r.d.x + y * r.d.y + z * r.d.z;
        const float t = party::room_hit(box.at, d, lo, hi); REQUIRE(t > 0.3f); REQUIRE(t < 60.0f);
        const glm::vec3 e = box.at + d * t; for (int c = 0; c < 3; ++c) { REQUIRE(e[c] > lo[c] - 0.01f); REQUIRE(e[c] < hi[c] + 0.01f); }
        if (form == 3) lowest = std::min(lowest, e.y);
    }
    REQUIRE(lowest > -5.40f + 1.9f);                                                                                   // the ceiling of light hangs over everybody
}
