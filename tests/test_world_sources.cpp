// Where the world's parts come from (engine/world_sources.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/resource.h"
#include "engine/world_sources.h"

using namespace vibe;
namespace ws = vibe::world_sources;

TEST_CASE("the list of the world's sources: folders, a remote, places left out", "[sources]") {
    const auto s = world_sources::parse("\xEF\xBB\xBF# mine\r\nfolder D:\\my worlds\\north\\\r\n\r\n  folder \"extra\"\r\nremote https://example.org/world/\r\nwithout gallery");
    CHECK(s.problems.empty());
    REQUIRE(s.folders.size() == 2);
    CHECK(s.folders[0] == "D:/my worlds/north");
    CHECK(s.folders[1] == "extra");
    CHECK(s.remote == "https://example.org/world");
    CHECK(s.leaves_out("gallery"));
    CHECK_FALSE(s.leaves_out("gall"));
}

TEST_CASE("a mistake in the list costs that line only", "[sources]") {
    const auto s = world_sources::parse("fodler a\nfolder\nremote ftp://x\nremote file:///C:/w\nremote file:///C:/v\nfolder b");
    CHECK(s.problems.size() == 4);
    CHECK(s.problems.front().rfind("line 1:", 0) == 0);
    CHECK(s.remote == "file:///C:/w");
    REQUIRE(s.folders.size() == 1);
    CHECK(s.folders[0] == "b");
    CHECK(world_sources::parse("").folders.empty());
}

TEST_CASE("sources: the level's own folder, or none", "[sources][level]") {
    CHECK(ws::parse("level D:\\worlds\\city\\\n").level == "D:/worlds/city");
    CHECK(ws::parse("level none").level == "none");
    CHECK(ws::parse("remote http://a").level.empty());
    const auto two = ws::parse("level a\nlevel b");
    CHECK(two.level == "a"); CHECK(two.problems.size() == 1);

    // where a file of the level is
    const std::string own = res::level_root();      // (levels/city, from wherever the tests run)
    CHECK(own.substr(own.size() - 11) == "levels/city"); CHECK_FALSE(res::no_level());
    CHECK(res::where("asset:world/home.places") == own + "/world/home.places"); CHECK(res::exists("asset:world/home.places"));
    CHECK(res::where("asset:church/graves.mesh") == own + "/church/graves.mesh");
    CHECK(res::where("asset:tex/x.png") == "assets/tex/x.png");
    res::set_level("worlds/city");      // (another one, with no level.txt: world, places and story)
    CHECK(res::where("asset:world/home.places") == "worlds/city/world/home.places");
    CHECK(res::where("assets/places/tower/tower.nav") == "worlds/city/places/tower/tower.nav");
    CHECK(res::where("asset:places") == "worlds/city/places");
    CHECK(res::where("assets/story/x.seq") == "worlds/city/story/x.seq");
    CHECK(res::where("assets/worldly/x") == "assets/worldly/x");
    CHECK(res::where("assets/tex/x.png") == "assets/tex/x.png");
    CHECK_FALSE(res::no_level());
    res::set_level("none");
    CHECK(res::no_level());
    CHECK_FALSE(res::exists("asset:world/home.places"));
    CHECK_FALSE(res::exists("assets/story/lizard/stone.mesh"));
    res::set_level("");
    CHECK(res::where("asset:world/home.places") == own + "/world/home.places"); CHECK_FALSE(res::no_level());
}
