// THE PLACES' PAINT FILES (2026-12-11; engine/paint.h, docs/ARCHITECTURE.md "Painted markings"). Every place package
// whose manifest names a paint file (`paint <file>`) ships one the engine's parser takes whole - one mistake and the
// game refuses the file and the place has no markings at all - and whose polygons (fill, hatch) fit the atlas.
#include <catch2/catch_test_macros.hpp>

#include "engine/paint.h"
#include "game/mesh_pack.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

TEST_CASE("paint: every place package's paint file parses whole and bakes", "[paint]") {
    namespace fs = std::filesystem;
    int files = 0;
    for (const auto& dir : fs::directory_iterator("levels/city/places")) {
        if (!dir.is_directory()) continue;
        std::ifstream m(dir.path() / "place.pkg");
        std::string line;
        while (std::getline(m, line)) {
            if (line.rfind("paint ", 0) != 0) continue;
            std::string name = line.substr(6);
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            const fs::path p = dir.path() / name;
            INFO(p.string());
            std::ifstream f(p, std::ios::binary);
            REQUIRE(f.good());
            std::stringstream ss; ss << f.rdbuf();
            paint::File pf;
            std::string err;
            if (!paint::parse(ss.str(), pf, &err)) FAIL(p.string() << ": " << err);
            CHECK(!pf.items.empty());
            int polys = 0;
            for (const paint::Item& it : pf.items) polys += (it.kind == paint::Kind::kFill || it.kind == paint::Kind::kHatch) ? 1 : 0;
            CHECK(polys <= 64);      // (one atlas layer: render/paint.cpp)
            std::vector<paint::Decal> boxes; std::vector<paint::Tile> tiles;
            paint::bake(pf, boxes, tiles);
            CHECK(boxes.size() >= pf.items.size());
            CHECK(int(tiles.size()) == polys);
            ++files;
        }
    }
    CHECK(files >= 6);      // (the tow yard, the airfield, the hospital, the power station, the castle car park, the shopping centre)
}

TEST_CASE("Fuel station markings use surface paint at every model level", "[paint]") {
    const std::string dir = "levels/city/places/service_station/";
    for (const std::string& path : {dir+"forecourt.paint", std::string("levels/city/places/bruna_fuel/stop.paint")}) {
        INFO(path);
        std::ifstream manifest(std::filesystem::path(path).parent_path() / "place.pkg");
        std::string line;
        bool declared = false;
        while (std::getline(manifest,line))
            declared |= line == "paint " + std::filesystem::path(path).filename().string();
        REQUIRE(declared);
        std::ifstream f(path);
        REQUIRE(f.good());
        std::stringstream src;
        std::set<std::string> markings;
        while (std::getline(f,line)) {
            if (line.rfind("line ",0)==0) REQUIRE(markings.insert(line).second);
            src << line << '\n';
        }
        paint::File file;
        std::string error;
        if (!paint::parse(src.str(),file,&error)) FAIL(error);
        if (path.find("bruna_fuel")!=std::string::npos) {
            CHECK(markings.size()==10);
            continue;
        }
        int arrows=0, stop=0, chairs=0, chargers=0, edges=0;
        for (const auto& item:file.items) {
            arrows += item.kind==paint::Kind::kArrow;
            stop += item.kind==paint::Kind::kText && item.text=="STOP";
            chairs += item.kind==paint::Kind::kSymbol && item.sub==int(paint::Symbol::kWheelchair);
            chargers += item.kind==paint::Kind::kSymbol && item.sub==int(paint::Symbol::kEv);
            if (item.kind==paint::Kind::kPolyline) {
                ++edges;
                REQUIRE(item.pts.size()>=3);
                CHECK(std::abs(item.pts.front().y-item.pts.back().y)>.7f);
            }
            for (auto p:item.pts) if (p.x<=26.f) CHECK(std::abs(p.y-.06f)<.001f);
        }
        CHECK(arrows==3);
        CHECK(stop==1);
        CHECK(chairs==1);
        CHECK(chargers==2);
        CHECK(edges==2);
    }
    // The Blender exporter splits a mesh only when it reaches the size limit.
    // Read every part of each level through the same loader as the game.
    for (const char* model:{"gasstation.mesh","service_station_far.mesh"}) {
        INFO(model);
        REQUIRE(game::meshcook::parts_whole((dir+model).c_str()));
        std::vector<game::meshpack::SoupGroup> groups;
        REQUIRE(game::meshpack::read_any((dir+model).c_str(),groups));
        REQUIRE_FALSE(groups.empty());
        for (const auto& group:groups) {
            REQUIRE(group.name!="g_line");
            if (group.name!="g_p_blue" && group.name!="g_p_green") continue;
            // These materials remain on equipment, never on a raised bay.
            for (size_t i=0; i+7<group.v.size(); i+=8) {
                const float x=group.v[i], y=group.v[i+1], z=group.v[i+2];
                if (x>=-3.81f && x<=1.11f && z>=17.49f && z<=27.71f)
                    REQUIRE(std::abs(y-.09f)>.001f);
            }
        }
    }
}

// THE SHOPPING CENTRE (2026-12-11, agent "mall5"; tools/mall/make_mall.py writes mall.paint with the model): its markings
// are paint - what the car park and its roads need is in the file, and no model of the package still carries a
// white or blue line as triangles (`line`, `line_b`; `line_y` stays: the studded strips at dropped kerbs and the dock
// doors' yellow edges are things, not paint).
TEST_CASE("paint: the shopping centre's markings are paint, in no model", "[paint]") {
    const std::string dir = "levels/city/places/mall/";
    std::ifstream f(dir + "mall.paint", std::ios::binary);
    REQUIRE(f.good());
    std::stringstream ss; ss << f.rdbuf();
    paint::File pf; std::string err;
    if (!paint::parse(ss.str(), pf, &err)) FAIL(err);
    int lines = 0, zebras = 0, arrows = 0, chairs = 0, polys = 0;
    for (const paint::Item& it : pf.items) {
        lines += it.kind == paint::Kind::kLine || it.kind == paint::Kind::kPolyline;
        zebras += it.kind == paint::Kind::kZebra;
        arrows += it.kind == paint::Kind::kArrow;
        chairs += it.kind == paint::Kind::kSymbol && it.sub == int(paint::Symbol::kWheelchair);
        polys += it.kind == paint::Kind::kFill || it.kind == paint::Kind::kHatch;
        if (it.kind == paint::Kind::kZebra) { CHECK(it.stripe == 0.5f); CHECK(it.length >= 3.0f); CHECK(it.width >= 2.0f); }
    }
    CHECK(lines >= 300);      // (312 bay lines, the stop and give-way lines, the walkway's edges)
    CHECK(zebras == 13);      // (five over the walkway's aisles, the doors, the west gate; the two roads' mouths, the main gate, the highway's north arm, the depot's arm, the bus stop)
    CHECK(arrows >= 24);      // (a pair in every half aisle twice over, the roads')
    CHECK(chairs >= 4);       // (the blue bays by the doors)
    CHECK(polys == 5);        // (the walkway's four hatched stretches, the dock's hatch)
    for (const char* name : { "mall.mesh", "mall_far.mesh" }) {
        std::ifstream m(dir + name);
        REQUIRE(m.good());
        std::string line;
        while (std::getline(m, line)) {
            if (line.rfind("mesh ", 0) != 0) continue;
            INFO(name << ": " << line);
            const size_t dot = line.find('.');
            const std::string mat = dot == std::string::npos ? std::string() : line.substr(dot + 1, line.find_first_of("@ ", dot) - dot - 1);
            CHECK(mat != "line");
            CHECK(mat != "line_b");
        }
    }
}
