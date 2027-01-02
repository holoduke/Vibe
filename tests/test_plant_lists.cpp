#include "engine/forest_floor.h"
#include "engine/road_debris.h"
#include "../shaders/road_debris.glsl"
#include "../shaders/forest_floor.glsl"
#include "engine/plant_lists.h"
#include "../shaders/plant_lists.glsl"

#include <catch2/catch_test_macros.hpp>

// The small plants' packed lists (engine/plant_lists.h): the room a list starts with and how it grows.

using namespace vibe::plant_lists;

TEST_CASE("plant lists: a list starts with a share of its worst case, in whole granules, never more", "[plants][plant_lists]") {
    CHECK(start_room(0, 0.25f) == 0u);                      // (no plant and no GPU-placed room: no room)
    CHECK(start_room(100, 0.25f) == 100u);                  // (a granule would be more than the worst case)
    CHECK(start_room(4000, 0.25f) == 1024u);                // (at least one granule)
    CHECK(start_room(150000, 0.25f) == 37888u);             // (37500 rounded up to whole granules)
    CHECK(start_room(150000, 1.0f) == 150000u);
    CHECK(start_room(150000, 2.0f) == 150000u);
    CHECK(start_room(10000, 0.0f) == 1024u);
}

TEST_CASE("plant lists: a list that missed records grows to hold them and more, up to its worst case", "[plants][plant_lists]") {
    CHECK(grown_room(1024, 0, 100000) == 1024u);            // (nothing missed: as it is)
    const uint32_t r = grown_room(10240, 5000, 100000);
    CHECK(r >= 10240u + 5000u);                             // (what it needed fits)
    CHECK(r % kGranule == 0u);
    CHECK(grown_room(10240, 1, 100000) >= 15360u);          // (at least half as much again: few steps)
    CHECK(grown_room(90000, 50000, 100000) == 100000u);     // (never past the worst case)
    CHECK(grown_room(100000, 7, 100000) == 100000u);
    // (before it is full: over 7/8 it grows though nothing was missed yet, under that it stays)
    CHECK(next_room(8192, 7168, 0, 100000) == 8192u);
    CHECK(next_room(8192, 7169, 0, 100000) == 12288u);
    CHECK(next_room(8192, 8192, 900, 100000) == grown_room(8192, 900, 100000));
    CHECK(next_room(8192, 8192, 0, 8192) == 8192u);
    // repeated growth reaches any demand in a few steps
    uint32_t room = start_room(150000, 0.05f);
    int steps = 0;
    while (room < 150000u && steps < 20) { room = grown_room(room, 1, 150000); ++steps; }
    CHECK(room == 150000u);
    CHECK(steps <= 10);
}

TEST_CASE("plant lists: the command buffer's layout", "[plants][plant_lists]") {
    STATIC_CHECK(PL_CAP0 == PL_DRAWS * 5);                  // (the rooms right after the indirect commands)
    STATIC_CHECK(PL_MISS0 == PL_CAP0 + PL_DRAWS);
    STATIC_CHECK(PL_TILE0 == PL_MISS0 + PL_DRAWS);
    STATIC_CHECK(PL_TILES % 32 == 0);
    STATIC_CHECK(PL_WORDS == PL_TILE0 + PL_TILES * (PL_TILES / 32));      // (a bit a tile)
}

TEST_CASE("Road debris gathers at the shoulder and respects surface type", "[plants][plant_lists]") {
    int lanes=0, verge=0, quiet=0, autumn=0, summer=0, centre_trash=0, dirt_trash=0;
    int paving=0, corners=0;
    for (int i=0; i<100; ++i) for (int j=0; j<100; ++j) {
        float roll=(i+.5f)*.01f, material=(j+.5f)*.01f;
        int centre=road_pick(2.f,false,.7f,0,1,roll,material);
        int edge=road_pick(5.5f,false,.7f,0,1,roll,material);
        int track=road_pick(5.5f,true,.7f,0,1,roll,material);
        lanes+=centre>=0;
        verge+=edge>=0;
        quiet+=road_pick(5.5f,false,.7f,0,0,roll,material)>=0;
        summer+=edge==1;
        autumn+=road_pick(5.5f,false,.7f,1,1,roll,material)==1;
        centre_trash+=centre!=-1 && centre!=1 && centre!=6;
        dirt_trash+=track==5 || track>=18;
        paving+=paving_pick(0,1,roll,material)>=0;
        corners+=paving_pick(1,1,roll,material)>=0;
    }
    CHECK(centre_trash==0);
    CHECK(dirt_trash==0);
    CHECK(lanes>0);
    CHECK(verge>lanes*10);
    CHECK(verge>quiet*2);
    CHECK(autumn>summer);
    CHECK(corners>paving*3);
    CHECK(road_pick(5.5f,false,0,0,1,0,.84f)==19);
    CHECK(road_pick(5.5f,false,0,0,1,0,.90f)==18);
    CHECK(road_pick(5.5f,false,0,0,1,0,.99f)==5);
}

TEST_CASE("Small debris stays grounded and preserves its material at all three LODs", "[plants][plant_lists]") {
    using namespace vibe;
    for (int part : {21,25,26,51,52}) {
        size_t previous=10000;
        for (int lod=0; lod<3; ++lod) {
            CAPTURE(part,lod);
            std::vector<Vertex> v;
            std::vector<uint32_t> ix;
            if (part==25) road_debris::can(v,ix,lod);
            else if (part==26) road_debris::gravel(v,ix,lod);
            else road_debris::sheet(v,ix,part,lod);
            REQUIRE(!ix.empty());
            REQUIRE(ix.size()%3==0);
            CHECK(ix.size()<previous);
            previous=ix.size();
            float lowest=1;
            for (const auto& vert:v) {
                CHECK(int(vert.uv.x+.5f)==part);
                CHECK(glm::length(vert.position)<.20f);
                CHECK(std::abs(glm::length(vert.normal)-1.f)<.001f);
                lowest=std::min(lowest,vert.position.y);
            }
            CHECK(lowest<.005f);
            CHECK(lowest>-.005f);
            for (auto index:ix) REQUIRE(index<v.size());
        }
    }
}

TEST_CASE("Woodland ground objects keep their material boundaries and fit the culling spheres", "[plants][plant_lists]") {
    using namespace vibe;
    STATIC_CHECK(PL_DRAWS == (PL_ROCK_FIRST + PL_ROCK_COUNT)*3+8);
    for (int kind=0;kind<PL_FLOOR_COUNT;++kind) {
        size_t previous=10000;
        for (int lod=0;lod<3;++lod) {
            CAPTURE(kind,lod);
            std::vector<Vertex> v;
            std::vector<uint32_t> ix;
            forest_floor::build(v,ix,kind,lod);
            REQUIRE(!ix.empty());
            REQUIRE(ix.size()%3==0);
            CHECK(ix.size()<previous);
            previous=ix.size();
            float bottom=1, top=-1;
            bool leaves=false, petals=false, fruit=false;
            for (const auto& vert : v) {
                bottom=std::min(bottom,vert.position.y);
                top=std::max(top,vert.position.y);
                REQUIRE(glm::length(vert.position-glm::vec3(0,floor_centre(kind),0))<=floor_radius(kind));
                REQUIRE(std::abs(glm::length(vert.normal)-1.f)<0.001f);
                REQUIRE(vert.uv.x>=41.f);
                REQUIRE(vert.uv.x<50.5f);
                leaves |= int(vert.uv.x)==48;
                petals |= int(vert.uv.x)==49;
                fruit |= int(vert.uv.x)==50;
            }
            CHECK(leaves==(kind==5 || kind==6));
            CHECK(petals==(kind==5));
            CHECK(fruit==(kind==6));
            CHECK(bottom<0.035f);
            CHECK(top>0.06f);
            for (size_t t=0;t<ix.size();t+=3) {
                for (int j=0;j<3;++j) REQUIRE(ix[t+j]<v.size());
                const auto& a=v[ix[t]];
                const auto& b=v[ix[t+1]];
                const auto& c=v[ix[t+2]];
                REQUIRE(int(a.uv.x)==int(b.uv.x));
                REQUIRE(int(a.uv.x)==int(c.uv.x));
                REQUIRE(glm::length(glm::cross(b.position-a.position,c.position-a.position))>1.e-9f);
            }
        }
    }
}


TEST_CASE("Woodland colonies use leaf drift sites and respect shade and season", "[plants][plant_lists]") {
    int flowers=0, berries=0, fallen=0;
    for (int i=0;i<100;++i) {
        const float roll=(i+.5f)*.01f;
        const int spring=floor_pick(1,0,0,0,1,0,false,false,roll,.31f);
        const int autumn=floor_pick(1,0,0,0,1,1,false,false,roll,.31f);
        flowers+=spring==5;
        berries+=spring==6;
        fallen+=autumn==3;
        CHECK(spring>=2);
        CHECK(autumn>=2);
        CHECK(floor_pick(1,1,0,0,1,0,false,false,roll,.31f)==3);
        CHECK(floor_pick(1,0,0,0,1,0,false,false,roll,.86f)==-1);
    }
    CHECK(flowers>50);
    CHECK(berries>0);
    CHECK(fallen>50);
    CHECK(floor_pick(1,0,0,0,1,0,true,false,.22f,.17f)==6);
    CHECK(floor_pick(1,0,0,0,.4f,0,false,false,.35f,.2f)==5);
    CHECK(floor_pick(1,0,0,0,.6f,0,false,false,.7f,.2f)==6);
    CHECK(floor_pick(1,0,0,.24f,1,0,true,false,.22f,.17f)==3);
}

TEST_CASE("Woodland placement respects canopy, trunk clearance and soil stability", "[plants][plant_lists]") {
    auto pick=[](float cover,float root,float slope2,float bend,bool anchor) {
        return floor_pick(cover,root,slope2,bend,1.f,0.f,false,anchor,0.02f,0.92f);
    };
    CHECK(pick(1,0,0,0,true)==0);
    CHECK(pick(1,0,0,0,false)==-1);
    CHECK(pick(0,0,0,0,true)==-1);
    CHECK(pick(1,1,0,0,true)==-1);
    CHECK(pick(1,0,0.4f,0,true)==-1);
    CHECK(pick(1,0,0,0.4f,true)==-1);
    CHECK(floor_pick(1,0,0,0,1,0,false,true,0.1f,0.4f)==1);
    CHECK(floor_pick(1,0,0,0,1,0,false,false,0.94f,0.5f)==2);
    CHECK(floor_pick(1,0,0,0,1,1,false,false,0.2f,0.6f)==3);
    CHECK(floor_pick(1,0,0,0,1,0,false,false,0.2f,0.6f)==-1);
    CHECK(floor_pick(1,0,0,0,1,1,true,false,0.2f,0.6f)==-1);
    CHECK(floor_pick(1,0,0,0,1,0,false,false,0.2f,0.01f)==4);
}
