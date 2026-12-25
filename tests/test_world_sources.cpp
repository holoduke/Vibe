// Where the world's parts come from (engine/world_sources.h).
#include <catch2/catch_test_macros.hpp>
#include "engine/world_sources.h"

using namespace vibe;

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
