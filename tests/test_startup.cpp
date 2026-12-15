#include "engine/startup_cache.h"
#include "engine/startup_jobs.h"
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
