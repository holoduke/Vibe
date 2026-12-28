// Every level has the player's place of its own in the one settings file (engine/level_swap.h).
#include <catch2/catch_test_macros.hpp>

#include "engine/level_swap.h"

using namespace vibe;

namespace {
const char* kCfg = "# Vibe settings\nexposure = 1.2\nplayer_pos_x = 1754.7\nplayer_pos_y = 199.1\nplayer_pos_z = 3956\nplayer_yaw = 0.5\nplayer_pitch = -0.1\n"
                   "resume_v1 = 80 3 77 1 2 3 0 1 250\nfov = 80\n";
}

TEST_CASE("a level's name is its folder's", "[level_swap]") {
    CHECK(level_swap::name_of("levels/city") == "city");
    CHECK(level_swap::name_of("D:\\my worlds\\Old Mill\\") == "old_mill");
    CHECK(level_swap::name_of("none") == "none");
    CHECK(level_swap::name_of("") == "city");
}

TEST_CASE("the same level again changes nothing in the settings", "[level_swap]") {
    CHECK(level_swap::settle(kCfg, "city", "").from.empty());      // (a file from before there were levels is the city's)
    CHECK(level_swap::settle(kCfg, "city", "").cfg == kCfg);
}

TEST_CASE("another level for the first time: the same spot, on its own ground, without the car", "[level_swap]") {
    const auto r = level_swap::settle(kCfg, "none", "");
    CHECK(r.from == "city"); CHECK(r.first);
    CHECK(r.cfg.find("player_pos_x = 1754.7\n") != std::string::npos);
    CHECK(r.cfg.find("player_pos_y = -100\n") != std::string::npos);
    CHECK(r.cfg.find("199.1") == std::string::npos);
    CHECK(r.cfg.find("resume_v1") == std::string::npos);
    CHECK(r.cfg.find("exposure = 1.2\n") != std::string::npos); CHECK(r.cfg.find("fov = 80\n") != std::string::npos);      // (the settings are for all levels)
    CHECK(r.cfg.find("level = none\n") != std::string::npos);
    CHECK(r.aside.find("player_pos_y = 199.1\n") != std::string::npos); CHECK(r.aside.find("resume_v1 = 80 3") != std::string::npos);
}

TEST_CASE("there and back: he stands where he stood, his car and money with him", "[level_swap]") {
    const auto there = level_swap::settle(kCfg, "none", "");
    std::string walked = there.cfg;      // (he walks a little, and the game saves)
    walked.replace(walked.find("1754.7"), 6, "1800.0");
    const auto back = level_swap::settle(walked, "city", there.aside);
    CHECK(back.from == "none"); CHECK_FALSE(back.first);
    CHECK(back.cfg.find("player_pos_x = 1754.7\n") != std::string::npos);
    CHECK(back.cfg.find("player_pos_y = 199.1\n") != std::string::npos);
    CHECK(back.cfg.find("resume_v1 = 80 3 77 1 2 3 0 1 250\n") != std::string::npos);
    CHECK(back.cfg.find("1800.0") == std::string::npos);
    CHECK(back.cfg.find("level = city\n") != std::string::npos); CHECK(back.cfg.find("level = none") == std::string::npos);
    const auto again = level_swap::settle(back.cfg, "none", back.aside);
    CHECK(again.cfg.find("player_pos_x = 1800.0\n") != std::string::npos); CHECK_FALSE(again.first);
}

TEST_CASE("a settings file with Windows line ends", "[level_swap]") {
    const auto r = level_swap::settle("fov = 80\r\nplayer_pos_x = 5\r\nlevel = none\r\n", "city", "player_pos_x = 7\n");
    CHECK(r.from == "none"); CHECK(r.aside == "player_pos_x = 5\n");
    CHECK(r.cfg == "fov = 80\nplayer_pos_x = 7\nlevel = city\n");
}
