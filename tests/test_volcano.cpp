#include "engine/volcano.h"
#include "engine/terrain.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>

using namespace vibe;

TEST_CASE("Bruna: the saved site is inside the crater and the slopes feather into the island", "[volcano]") {
    using namespace volcano;
    REQUIRE(textures().size() == field_bytes + 4*tile*tile);
    const auto floor = sample(x,z);
    REQUIRE(floor.weight == 1.f);
    CHECK(floor.height > 1700);
    CHECK(floor.height < 1810);
    CHECK(sample(x-56,z-28).height < floor.height);
    CHECK(std::abs(world_ground_height(x,z,20.9f,9)-floor.height) < .02f);
    CHECK(world_forest(x,z,floor.height,1.f,20.9f)==0.f);
    float peak=0, low=1e5f;
    for (int i=0;i<180;i++) {
        const float a=i*0.034906585f, dx=std::cos(a), dz=std::sin(a);
        float crest=0;
        for (int r=150;r<280;r+=3) crest=std::max(crest,sample(x+r*dx,z+r*dz).height);
        peak=std::max(peak,crest); low=std::min(low,crest);
        REQUIRE(sample(x+3900*dx,z+3900*dz).weight==0.f);
    }
    CAPTURE(peak,low);
    // The highest sampled point is two kilometres over the island's water datum.
    const float top = world_ground_height(-2961,3153,20.9f,9);
    CHECK(std::abs(top-20.9f-2000.f)<.1f);
    CHECK(peak>2010.f);
    CHECK(peak<=top+.01f);
    CHECK(low>1900);
    CHECK(sample(-930,1360).weight==0.f); // Westvale yard
    CHECK(sample(0,0).weight==0.f);
}

TEST_CASE("Bruna: asphalt is continuous from the ring road to the summit turnaround", "[volcano]") {
    REQUIRE(!volcano::route().empty());
    float px=0,pz=0,prev=0,length=0,max_grade=0,max_error=0,edge_error=0;
    int count=0;
    for (const auto& point : volcano::route()) {
        const float x=point.x,y=point.y,z=point.z;
        const auto p=volcano::sample(x,z);
        REQUIRE(p.weight==1.f);
        REQUIRE(p.road<1.6f);
        // The ring owns the first few metres. Beyond the tie-in, the
        // final ground including river cuts and place stamps must agree.
        if (count >= 6) {
            CAPTURE(count,x,y,z);
            REQUIRE(std::abs(world_ground_height(x,z,20.9f,9)-y)<.10f);
        }
        max_error=std::max(max_error,std::abs(p.height-y));
        if (count++) {
            const float dx=x-px,dz=z-pz,d=std::hypot(dx,dz);
            REQUIRE(d>.1f);
            REQUIRE(d<13.f);
            length+=d;
            max_grade=std::max(max_grade,std::abs(p.height-prev)/d);
            for(float q : {-3.5f,3.5f}) {
                auto side=volcano::sample(x+dz*q/d,z-dx*q/d);
                edge_error=std::max(edge_error,std::abs(side.height-p.height));
                REQUIRE(side.road<volcano::half_width);
            }
        }
        px=x; pz=z; prev=p.height;
    }
    CAPTURE(length,prev,max_grade,max_error,edge_error);
    CHECK(length>30000.f);
    CHECK(prev>1890.f);
    CHECK(max_grade<.16f);
    CHECK(max_error<.10f);
    CHECK(edge_error<.28f);
}
