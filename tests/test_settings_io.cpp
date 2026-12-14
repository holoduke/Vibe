// The settings file's lines and values (engine/settings_io.h, as vk_engine/core/settings.cpp writes and reads them). 2026-12-14,
// agent "outfit_floor": the player's outfit (player_outfit, a name) is a setting now - "after the intro I don't have the military
// outfit anymore" held only until the next start.
#include "engine/settings_io.h"

#include <catch2/catch_test_macros.hpp>

#include <sstream>
#include <string>

using namespace vibe;

namespace {
template <class T> T round_trip(const char* key, const T& v) {
    std::ostringstream o;
    o << key << " = ";
    settings_io::write_value(o, v);
    o << "\n";
    std::istringstream in(o.str());
    std::string line, k, val;
    REQUIRE(std::getline(in, line));
    REQUIRE(settings_io::split_line(line, k, val));
    CHECK(k == key);
    T back{};
    REQUIRE(settings_io::parse_value(val, back));
    return back;
}
}  // namespace

TEST_CASE("settings file: the player's outfit round-trips by its name; empty stays empty", "[settings]") {
    CHECK(round_trip<std::string>("player_outfit", "uniform") == "uniform");
    CHECK(round_trip<std::string>("player_outfit", "").empty());                  // (his first outfit)
    CHECK(round_trip<std::string>("player_outfit", "field uniform") == "field uniform");      // (a name with a space)
    // the other kinds as before
    CHECK(round_trip<int>("player_mh", 2) == 2);
    CHECK(round_trip<bool>("minimap", true));
    CHECK(round_trip<float>("gravity", 25.5f) == 25.5f);
    // a comment and a blank line are no settings
    std::string k, v;
    CHECK_FALSE(settings_io::split_line("# player_outfit = uniform", k, v));
    CHECK_FALSE(settings_io::split_line("   ", k, v));
}
