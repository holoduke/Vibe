// THE STONY STREAM BANKS (engine/river_bank.h, the C++ twin of shaders/river_bank.glsl): the band of bare stone along a
// stream - wider for a wider stream and on the inside of a bend, a seam on a steep outer cut bank, none far out or high up,
// little on slow muddy reaches.
#include "engine/river_bank.h"
#include "engine/cut_bank.h"
#include "game/tri_collision.h"
#include <map>

#include <catch2/catch_test_macros.hpp>

using namespace vibe::rbank;

TEST_CASE("cut banks favour fast outer bends and exposed high shores", "[river_bank]") {
    using namespace vibe::cutbank;
    for (float side : {-1.f,1.f}) {
        float cut=erosion(-side,side,1.8f,2.f,.9f);
        CHECK(cut > .85f);
        CHECK(erosion(side,side,1.8f,2.f,.9f) == 0.f);
        CHECK(erosion(0.f,side,1.8f,2.f,.9f) == 0.f);
        CHECK(erosion(-side,side,1.8f,.45f,.9f) == 0.f);
        CHECK(erosion(-side,side,.48f,2.f,.9f) < cut);
        CHECK(erosion(-.45f*side,side,1.8f,2.f,.9f) < cut);
    }
    CHECK(bluff(2.f,3.2f,.8f) > .7f);
    CHECK(bluff(.3f,3.2f,.8f) == 0.f);
    CHECK(bluff(2.f,.4f,.8f) == 0.f);
    CHECK(bluff(2.f,8.f,.8f) == 0.f);
}

TEST_CASE("each cut bank shows beds of its own, and its shade tells the shader which", "[river_bank]") {
    using namespace vibe::cutbank;
    std::array<float, size_t(kOrders)> first{};
    for (int o=0; o<kOrders; ++o) {
        CHECK(int(std::floor((shade_of(o)-.87f)*50.f+.5f)) == o);      // (cube_main_surfaces.glsl reads it so)
        float in=1.f, out=-1.f; int beds=0; float last=-1.f;
        for (int k=0; k<=120; ++k) {
            const float h=.02f*float(k), b=bed_out(0.f,h,o), i=std::floor(bed_place(0.f,h,o));
            in=std::min(in,b); out=std::max(out,b); beds += i!=last; last=i;
            CHECK(bed_place(0.f,h,o) > 0.f);
        }
        CHECK(out-in > 1.f);                           // some stand out, some are washed back
        CHECK(beds >= 4); CHECK(beds <= 12);
        first[size_t(o)] = bed_place(0.f,0.f,o);
        for (int p=0; p<o; ++p) CHECK(std::abs(first[size_t(o)]-first[size_t(p)]) > .5f);
    }
    for (int p=0; p<kOrders; ++p) for (int q=0; q<p; ++q) CHECK(order_of(p) != order_of(q));
}

TEST_CASE("the player can stand on the turf and move below its projecting rim", "[river_bank]") {
    using namespace vibe::cutbank;
    Survey s{6.f,1.f,1.67f,{}};
    s.line.fill(Section{0.f,0.f,3.55f,3.8f});
    auto m=mesh(s,1);
    vibe::tricol::Mesh collision;
    for (size_t j=0;j<m.idx.size();j+=3)
        collision.add(m.verts[m.idx[j]].p,m.verts[m.idx[j+1]].p,m.verts[m.idx[j+2]].p);
    collision.build();
    const float z=profile(s,.5f)[11].p.z-.14f;
    REQUIRE(z>.3f);
    float height=0.f;
    REQUIRE(vibe::tricol::step_floor({&collision},{},0.f,z,4.f,3.f,.55f,height));
    CHECK(std::abs(height-profile(s,.5f)[11].p.y)<.12f);
    glm::vec3 foot(0,height+.24f,z),head=foot+glm::vec3(0,1.2f,0),velocity(0,-1,0);
    REQUIRE(vibe::tricol::resolve_capsule({&collision},foot,head,.3f,velocity,.55f).ground);
    foot={0,.6f,z}; head=foot+glm::vec3(0,1.2f,0);
    auto before=foot;
    vibe::tricol::resolve_capsule({&collision},foot,head,.25f,velocity,.55f);
    CHECK(foot==before);
}

TEST_CASE("turf overhang and collision share a closed bank following the water", "[river_bank]") {
    using namespace vibe::cutbank;
    Survey s{6.f,.9f,2.4f,{}};
    for (int i=0;i<17;++i) {
        float water=.03f*float(i-8);
        s.line[i]={.2f*std::sin(float(i)),water,water+2.35f,water+2.8f};
    }
    auto face=profile(s,.5f);
    CHECK(face[0].p.y<0.f);
    CHECK(face[9].p.z-face[3].p.z>.7f);
    CHECK(face[11].depth==0.f);
    CHECK(profile(s,0.f)[11].p.y < face[11].p.y);
    s.wear=.14f;
    CHECK(profile(s,.5f)[9].p.z < face[9].p.z);
    s.wear=.9f;
    for (int lod=0;lod<3;++lod) {
        const auto m=mesh(s,lod);
        std::map<std::pair<unsigned,unsigned>,int> edges;
        for (size_t j=0; j<m.idx.size(); j+=3) {
            auto a=m.idx[j], b=m.idx[j+1], c=m.idx[j+2];
            REQUIRE(std::max({a,b,c})<m.verts.size());
            glm::vec3 n=glm::cross(m.verts[b].p-m.verts[a].p,m.verts[c].p-m.verts[a].p);
            REQUIRE(glm::length(n)>1.e-6f);
            ++edges[{a,b}]; ++edges[{b,c}]; ++edges[{c,a}];
        }
        for (const auto& e : edges) {
            REQUIRE(e.second==1);
            REQUIRE(edges.at({e.first.second,e.first.first})==1);
        }
        if (lod==0) continue;
        const auto coarse_fine = coarse(s,0);
        for (unsigned i=0;i<=(64u>>lod);++i) {
            auto& rim=m.verts[i*rows+11];
            CHECK(rim.p == coarse_fine.verts[(i<<lod)*rows+11].p);
            CHECK(m.verts[i*rows+12].n.y > 0.f);
            CHECK(m.verts[i*rows+3].n.z > 0.f);
            CHECK(m.verts[i*rows].u < 0.f);
        }
        for (const auto& v : m.verts) REQUIRE(std::abs(glm::length(v.n)-1.f)<.001f);
    }
}

TEST_CASE("the close bank has relief and keeps the ground the feet are on", "[river_bank]") {
    using namespace vibe::cutbank;
    Survey s{6.f,.9f,2.4f,{}};
    s.line.fill(Section{0.f,0.f,2.6f,2.9f});
    float in=0.f, out=0.f, tongue_lo=9.f, tongue_hi=-9.f;
    for (int i=20;i<=80;++i) {
        const float t=float(i)*.01f;
        const auto plain=profile(s,t);
        const auto close_up=relief(s,t);
        // where one stands is where the collision mesh is
        CHECK(std::abs(close_up[face_rows-1].p.y-plain[11].p.y) < .02f);
        CHECK(std::abs(close_up[face_rows-1].p.z-plain[11].p.z) < .30f);
        CHECK(close_up[face_rows].p == plain[12].p);
        CHECK(close_up[0].p.y < 0.f);
        // the bare face: beds, rills and clods stand out and in by more than a hand's breadth
        for (unsigned j=1;j+1<face_rows;++j) {
            const auto& p=close_up[j];
            if (p.p.y<.3f || p.depth<.5f) continue;
            // against the straight line between its neighbours at half a metre
            const float bed=bed_out((2.f*t-1.f)*s.half,p.p.y);
            in=std::min(in,bed); out=std::max(out,bed);
        }
        float lip=-9.f;
        for (unsigned j=face_rows/2;j<face_rows;++j) lip=std::max(lip,close_up[j].p.z);
        tongue_lo=std::min(tongue_lo,lip); tongue_hi=std::max(tongue_hi,lip);
    }
    CHECK(in < -.6f);
    CHECK(out > .6f);
    CHECK(tongue_hi-tongue_lo > .25f);                 // no ruled edge
    const auto m=close(s);
    CHECK(m.verts.size() < 34000);
    int stones=0, roots=0;
    for (const auto& v : m.verts) { stones += v.v<-5.f; roots += v.v==-2.f; }
    CHECK(stones > 200);
    CHECK(roots > 200);
}

TEST_CASE("river bank: band width by stream size and bend side", "[river_bank]") {
    CHECK(width(2.0f, 0.0f, 1.0f) > width(0.6f, 0.0f, 1.0f));
    CHECK(width(1.0f, 1.0f, 1.0f) > 1.5f * width(1.0f, 0.0f, 1.0f));      // the gravel bar
    CHECK(width(1.0f, -1.0f, 0.6f) < 0.45f);                              // a steep outer cut bank: a seam
    CHECK(width(1.0f, 0.0f, 1.0f) >= 0.5f);
    CHECK(width(3.0f, 1.0f, 1.0f) <= 5.0f);
    CHECK(flood(1.0f, 1.0f) > flood(1.0f, 0.0f));
}

TEST_CASE("river bank: where the stones are and where the grass may grow", "[river_bank]") {
    const float fast = 1.4f;
    CHECK(stony(0.3f, 0.2f, 1.0f, 0.0f, fast, 1.0f, 0.5f) > 0.9f);        // at the waterline
    CHECK(stony(-0.2f, -0.1f, 1.0f, 0.0f, fast, 1.0f, 0.5f) > 0.5f);      // a few out in the water
    CHECK(stony(-2.0f, -0.6f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);     // not across the bed
    CHECK(stony(4.0f, 0.5f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);       // the grass starts above the band
    CHECK(stony(0.5f, 2.0f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);       // over the flood line
    CHECK(stony(3.0f, 0.4f, 1.0f, 1.0f, fast, 1.0f, 0.5f) > 0.5f);        // the inside of a bend reaches further
    CHECK(stony(1.8f, 0.4f, 1.0f, -1.0f, fast, 1.0f, 0.5f) == 0.0f);      // the outside does not
    CHECK(stony(0.3f, 0.2f, 1.0f, -1.0f, 0.75f, 1.0f, 0.5f) < 0.35f);     // slow water on the outside: mud, reeds
    CHECK(stony(9.5f, 0.2f, 1.0f, 0.0f, fast, 1.0f, 0.5f) == 0.0f);
}

TEST_CASE("river bank: the ragged edge moves the band's end", "[river_bank]") {
    CHECK(stony(2.0f, 0.3f, 1.0f, 0.0f, 1.4f, 1.0f, 1.0f) > stony(2.0f, 0.3f, 1.0f, 0.0f, 1.4f, 1.0f, 0.0f));
    CHECK(speed_of(0.0f) < 0.76f);
    CHECK(speed_of(0.1f) > 1.0f);
}
