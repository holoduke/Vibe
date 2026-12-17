#include "engine/startup_cache.h"
#include "engine/startup_jobs.h"
#include "engine/terrain_tiles.h"
#include "engine/skin_data.h"
#include "game/partition_mesh.h"
#include "game/mesh_pack.h"
#include "test_tmp.h"
#include <catch2/catch_test_macros.hpp>

using namespace vibe;

TEST_CASE("Startup cache rejects stale, truncated and damaged payloads", "[startup]") {
    startup::Key key;
    key.add(17);
    startup::Entry cache("test",key);
    cache.path = test::tmp_path("startup.bin").string();
    std::vector<uint32_t> input{2,4,8}, actual(3);
    std::vector<unsigned char> extra{3,5,7}, data(3);
    cache.save({input,extra});
    REQUIRE(cache.load({actual,data}));
    CHECK(actual == input);
    CHECK(data == extra);
    auto stale = cache;
    ++stale.key;
    CHECK_FALSE(stale.load({actual,data}));
    CHECK_FALSE(cache.load({actual}));
    std::filesystem::resize_file(cache.path,17);
    CHECK_FALSE(cache.load({actual,data}));
    cache.save({input,extra});
    REQUIRE(cache.load({actual,data}));
    {
        std::fstream f(cache.path,std::ios::in|std::ios::out|std::ios::binary);
        f.seekp(-1,std::ios::end);
        f.put('x');
    }
    REQUIRE_FALSE(cache.load({actual,data}));
}

TEST_CASE("Packed model cache survives extraction and notices changed bytes", "[startup]") {
    auto path = test::tmp_path("stamp.mesh").string();
    auto packed = game::meshpack::packed_path(path.c_str());
    std::ofstream(packed,std::ios::binary) << "abc";
    game::meshcook::Key a,b;
    REQUIRE(game::meshcook::source_key(path.c_str(),a));
    auto t = std::filesystem::last_write_time(packed);
    std::filesystem::last_write_time(packed,t-std::chrono::hours(2));
    REQUIRE(game::meshcook::source_key(path.c_str(),b));
    CHECK(a.time==b.time);
    std::ofstream(packed,std::ios::binary) << "abd";
    std::filesystem::last_write_time(packed,t);
    REQUIRE(game::meshcook::source_key(path.c_str(),b));
    CHECK(a.time!=b.time);
}

TEST_CASE("Vehicle pieces preserve source order and shared corners", "[startup]") {
    game::MeshGroup g;
    g.name="paint";
    g.mesh.verts.resize(5);
    for (int i=0;i<5;++i) g.mesh.verts[i].p = glm::vec3(float(i),0,0);
    g.mesh.idx={0,1,2, 2,3,4, 1,2,0};
    int calls=0;
    auto pieces=game::partition_mesh_groups<3>({g,g},[&](glm::vec3 p){ ++calls; return p.x>2 ? 1:0; });
    CHECK(calls==6);
    REQUIRE(pieces[0].size()==2);
    REQUIRE(pieces[1].size()==2);
    REQUIRE(pieces[2].empty());
    CHECK(pieces[0][0].mesh.idx==std::vector<uint32_t>{0,1,2,1,2,0});
    CHECK(pieces[1][1].name=="paint");
    REQUIRE(pieces[1][1].mesh.verts.size()==3);
    CHECK(pieces[1][1].mesh.verts[0].p.x==2.f);
}

TEST_CASE("Startup queue prioritizes prerequisites and drains after task failure", "[startup]") {
    startup::Queue queue(2,32);
    std::promise<void> release;
    auto go=release.get_future();
    auto gate=queue.submit(0,32,[&]{go.wait();});
    std::vector<int> order;
    auto far=queue.submit(3,32,[&]{order.push_back(3);});
    auto near=queue.submit(1,32,[&]{order.push_back(1);});
    auto error=queue.submit(2,32,[]{throw std::runtime_error("missing asset");});
    release.set_value();
    queue.finish();
    gate.get(); near.get(); far.get();
    CHECK_THROWS_AS(error.get(),std::runtime_error);
    CHECK(order==std::vector<int>{1,3});
    CHECK(queue.submit(0,1,[]{return 7;}).get()==7);
}

TEST_CASE("Startup jobs use spare scratch behind a blocked prerequisite", "[startup]") {
    startup::Queue queue(2,32);
    std::promise<void> release,started;
    auto go=release.get_future();
    auto gate=queue.submit(0,24,[&]{started.set_value();go.wait();});
    started.get_future().wait();
    auto large=queue.submit(1,16,[]{});
    auto small=queue.submit(2,8,[]{return 9;});
    const auto fit=small.wait_for(std::chrono::seconds(2));
    const auto blocked=large.wait_for(std::chrono::seconds(0));
    release.set_value();
    gate.get(); large.get();
    CHECK(small.get()==9);
    CHECK(fit==std::future_status::ready);
    CHECK(blocked==std::future_status::timeout);
}

TEST_CASE("Asset preparation shares the machine with shader builds", "[startup]") {
    using namespace startup;
    CHECK(capacity(0,0,0).workers==1);
    CHECK(capacity(16,0,8192).workers==8);
    CHECK(capacity(8,6,8192).workers==1);
    CHECK(capacity(32,0,2600).workers==2);
    CHECK(capacity(32,0,1300).scratch_mib==128);
    Queue queue(2,512,[]{return Limits{1,32};});
    CHECK(queue.submit(1,256,[]{return true;}).get());
}

TEST_CASE("Slow frames throttle publication but never starve an oversized model", "[startup]") {
    startup::FrameBudget b;
    b.begin(32.,1);
    CHECK_FALSE(b.take(4));
    b.begin(32.,3);
    CHECK(b.take(16u<<20));
    CHECK_FALSE(b.take(4));
    b.begin(9.,10);
    CHECK(b.take(2u<<20));
    CHECK_FALSE(b.take(2u<<20));
    b.begin(9.,200);
    CHECK(b.take(1));
    b.start-=std::chrono::milliseconds(2);
    CHECK_FALSE(b.take(1));
}

TEST_CASE("Terrain tile hits preserve both grids and invalidate only changed inputs", "[startup]") {
    const auto path=test::tmp_path("channel.bin");
    std::filesystem::remove(path);
    startup::Key key;
    key.add(17);
    const startup::HeightTile tile{1,1,2,2};
    const std::vector<float> original(16,4.f);
    auto h=original, base=original;
    base[6]=8.f;
    int calls=0;
    auto apply=[&] {
        return tile.apply(key,path.string(),4,h,&base,[&](int x,int z,float v) {
            ++calls;
            return v-float(x+2*z);
        });
    };
    CHECK_FALSE(apply());
    CHECK(calls==5);
    CHECK(h[0]==4.f);
    CHECK(h[5]==1.f);
    CHECK(h[6]==0.f);
    CHECK(base[6]==4.f);
    const auto expected=h;
    auto reset=[&]{ h=original; base=original; base[6]=8.f; calls=0; };
    reset(); h[0]=33.f;
    CHECK(apply());
    CHECK(calls==0);
    CHECK(h[0]==33.f);
    CHECK(h[6]==0.f);
    CHECK(base[6]==4.f);
    reset();
    std::filesystem::resize_file(path,30);
    CHECK_FALSE(apply());
    CHECK(h==expected);
    CHECK(base[6]==4.f);
    reset(); base[6]=7.f;
    CHECK_FALSE(apply());
    CHECK(base[6]==3.f);
    reset(); h[6]=1.f;
    CHECK_FALSE(apply());
    CHECK(h[6]==-3.f);
    reset(); h[6]=1.f; key.add(18);
    CHECK_FALSE(apply());
    CHECK(h[6]==-3.f);
}

TEST_CASE("Deferred skins decode the same rig and reject unsafe indices", "[startup]") {
    std::vector<uint8_t> bytes(16+60+3*40+12);
    std::memcpy(bytes.data(),"QCH1",4);
    uint32_t counts[]{1,3,3},idx[]{0,1,2};
    std::memcpy(bytes.data()+4,counts,12);
    std::memcpy(bytes.data()+bytes.size()-12,idx,12);
    float x=2.5f;
    std::memcpy(bytes.data()+76,&x,4);
    bytes[76+36]=255;
    startup::SkinData mesh;
    REQUIRE(mesh.decode(bytes,2.f,3,3));
    CHECK(mesh.rest[0].position.x==5.f);
    CHECK(mesh.skin[0].normal.y==1.f);
    CHECK(mesh.indices.back()==2);
    CHECK_FALSE(mesh.decode(bytes,2.f,4,3));
    bytes[bytes.size()-4]=3;
    CHECK_FALSE(mesh.decode(bytes,2.f,3,3));
    bytes.pop_back();
    CHECK_FALSE(mesh.decode(bytes,2.f,3,3));
}

TEST_CASE("A face and its geometry use the same available character detail", "[startup]") {
    struct Model { struct { bool vertex_buffer=false; } rest; };
    Model levels[3]{};
    using startup::resident_level;
    CHECK(resident_level(levels,3,0)==-1);
    levels[1].rest.vertex_buffer=true;
    CHECK(resident_level(levels,3,0)==1);
    CHECK(resident_level(levels,3,2)==1);
    CHECK(resident_level(levels,2,2)==-1);
    levels[0].rest.vertex_buffer=true;
    CHECK(resident_level(levels,3,0)==0);
    CHECK(resident_level(levels,3,1)==1);
}
