// The settings file's lines and values (engine/settings_io.h, as vk_engine/core/settings.cpp writes and reads them). 2026-12-14,
// agent "outfit_floor": the player's outfit (player_outfit, a name) is a setting now - "after the intro I don't have the military
// outfit anymore" held only until the next start.
#include "engine/settings_io.h"
#include "engine/autosave.h"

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

TEST_CASE("autosave retries failed edits and world writes even with a moving clock", "[settings][live]") {
    settings_io::Autosave save;
    CHECK_FALSE(save.due(1.f, true, true));
    CHECK_FALSE(save.due(.25f, false, true));
    CHECK(save.due(.25f, false, true));
    SECTION("failed settings replacement while an edit is pending") {
        save.failed();
        CHECK_FALSE(save.due(1.f, false, true));
    }
    SECTION("world writer failed after the settings replacement succeeded") {
        save.saved();
        CHECK_FALSE(save.due(1.f, false, false));
        save.failed();
        CHECK_FALSE(save.due(1.f, false, false));
    }
    CHECK_FALSE(save.due(3.75f, true, true));
    CHECK(save.due(.25f, true, true));
    CHECK(save.due(.1f, false, false)); // still due if busy
    save.saved();
    CHECK_FALSE(save.due(59.f, true, true));
    CHECK(save.due(1.f, true, true));
    save.failed();
    save.saved(); // a successful manual save supersedes the pending retry
    CHECK_FALSE(save.due(6.f, false, false));
}

TEST_CASE("settings preserve distant coordinates, small fractions and the zones brush", "[settings]") {
    const glm::vec3 at{1234567.75f, 19.765432f, -9823.125f};
    CHECK(round_trip("player_pos_x", at.x) == at.x);
    CHECK(round_trip("vector", at) == at);
    CHECK(round_trip("amount", .0012345678f) == .0012345678f);
    enum class Brush { Raise, ZonePaint = 8 };
    auto mode = round_trip("terrain_brush_mode", Brush::ZonePaint);
    CHECK(mode == Brush::ZonePaint);
    CHECK_FALSE(settings_io::parse_value("9", mode));
    CHECK_FALSE(settings_io::parse_value("-1", mode));
    CHECK(mode == Brush::ZonePaint);
    float density = 1.5f;
    CHECK_FALSE(settings_io::parse_value("nan", density));
    CHECK(density == 1.5f);
}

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
