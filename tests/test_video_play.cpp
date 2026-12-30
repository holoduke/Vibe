// A film read frame by frame (engine/video_play.h) and what a place's manifest says of its films.
#include "engine/facade_glass.h"
#include "engine/place_package.h"
#include "engine/video_play.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace vibe;

TEST_CASE("video play: a frame's levels go down to one pixel, each the mean of the one above", "[video_play]") {
    const video_play::Layout l(1088, 1920);
    REQUIRE(l.plane[0].front().w == 1088);
    REQUIRE(l.plane[1].front().h == 960);
    for (const auto& p : l.plane) { REQUIRE(p.back().w == 1); REQUIRE(p.back().h == 1); REQUIRE(p.size() <= 16); for (const auto& v : p) REQUIRE(v.at % 16 == 0); }
    std::vector<uint8_t> f(l.bytes);
    for (int y = 0; y < 1920; ++y) for (int x = 0; x < 1088; ++x) f[size_t(y) * 1088 + x] = (x ^ y) & 1 ? 200 : 100;
    const auto& c = l.plane[1][0];
    for (size_t i = 0; i < size_t(c.w) * c.h; ++i) { f[c.at + 2 * i] = 40; f[c.at + 2 * i + 1] = 220; }
    video_play::fill_levels(l, f.data());
    REQUIRE(f[l.plane[0][1].at] == 150);
    REQUIRE(f[l.plane[0].back().at] == 150);
    REQUIRE(f[l.plane[1].back().at] == 40);
    REQUIRE(f[l.plane[1].back().at + 1] == 220);
    const video_play::Mean m = video_play::mean_of(l, f.data());
    REQUIRE(m.r > 0.9f);      // (a strong red: Y 0.61, Cr +0.41)
    REQUIRE(m.b < 0.05f);
}

TEST_CASE("video play: every film of the shipped places opens, has light in it and goes round", "[video_play]") {
    int films = 0;
    for (const auto& e : std::filesystem::directory_iterator(VIBE_SOURCE_DIR "/assets/sectors")) {
        const auto pkg = e.path() / "place.pkg";
        if (!std::filesystem::exists(pkg)) continue;
        std::ifstream in(pkg); std::stringstream s; s << in.rdbuf();
        place_package::Package p; std::string err;
        if (!place_package::parse(s.str(), p, &err)) continue;
        const auto named = p.files_of("film");
        for (const auto& m : p.materials) if (facade::film_wall(m.tex)) { INFO(m.name); REQUIRE(size_t(facade::kFilm - m.tex) < named.size()); }
        for (const std::string& f : named) {
            const std::string kit = "pkg:neo_kit/";      // (a film several places show is a kit's)
            const std::string at = f.rfind(kit, 0) == 0 ? std::string(VIBE_SOURCE_DIR "/assets/kits/neo/") + f.substr(kit.size()) : (e.path() / f).string();
            INFO(at);
            REQUIRE(p.is_model(f));      // (fetched when somebody comes near, not with the small files)
            REQUIRE(std::filesystem::file_size(at) < 12u * 1024u * 1024u);
            ++films;
            if (films > 2) continue;
            auto r = video_play::Reader::open(at, &err);
            if (!r && err.find("no Media Foundation") != std::string::npos) return;      // (a Windows without it)
            INFO(err);
            REQUIRE(r);
            std::vector<uint8_t> b(r->layout().bytes);
            float most = 0.0f; int n = 0;
            while (r->rounds() == 0 && n < 2000) { REQUIRE(r->next(b.data())); ++n; if (n % 24 == 1) { const auto m = video_play::mean_of(r->layout(), b.data()); most = std::max(most, std::max(m.r, std::max(m.g, m.b))); } }
            REQUIRE(r->rounds() == 1);
            REQUIRE(n > 60);
            REQUIRE(most > 0.01f);
        }
    }
    REQUIRE(films > 0);
}

TEST_CASE("video play: a file that is no film is refused in words", "[video_play]") {
    std::string err;
    REQUIRE_FALSE(video_play::Reader::open(VIBE_SOURCE_DIR "/CMakeLists.txt", &err));
    REQUIRE_FALSE(err.empty());
}
