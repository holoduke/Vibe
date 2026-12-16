#include <catch2/catch_test_macros.hpp>
#include "engine/footsteps.h"
using namespace vibe::footsteps;

TEST_CASE("Walking alternates samples without frame rate dependence", "[steps]") {
    for (int fps : {30,60,120}) {
        Cadence c;
        int a=-1,b=-1,count=0;
        for (int i=0;i<fps*10;++i) {
            int v=c.advance(1.5f,1.f/fps,true);
            if (v<0) continue;
            REQUIRE(v<variants);
            REQUIRE(v!=a);
            REQUIRE(v!=b);
            a=b; b=v; ++count;
        }
        REQUIRE(count==21);
        REQUIRE(c.advance(0,.1f,false)==-1);
        REQUIRE(c.distance==0);
    }
}
TEST_CASE("Built surfaces override natural ground for footsteps", "[steps]") {
    CHECK(surface(true,0,1,1,1)==Paving);
    CHECK(surface(false,1,1,1,1)==Floor);
    CHECK(surface(false,0,1,1,1)==Snow);
    CHECK(surface(false,0,1,1,0)==Sand);
    CHECK(surface(false,0,3,.6f,0)==Gravel);
    CHECK(surface(false,0,3,1,0)==Grass);
}
