// The sector register: engine/sector_register.h.
#include "engine/resource.h"
#include "engine/sector_check.h"
#include "engine/sector_register.h"
#include "engine/globe.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace vibe;
namespace sr = vibe::sector_register;

TEST_CASE("register: an address is made whole, and stays with its host", "[sector][register]") {
    CHECK(sr::join("C:/g/assets/sectors/root.sectors", "mill") == "C:/g/assets/sectors/mill");
    CHECK(sr::join("C:/g/assets/sectors/root.sectors", "../places/mill/") == "C:/g/assets/places/mill");
    CHECK(sr::join("C:/g/root.sectors", "D:/mine/mill") == "D:/mine/mill");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "x/mill") == "http://a.example:8080/w/x/mill");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "../mill") == "http://a.example:8080/mill");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "../../mill") == "");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "C:/windows") == "");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "/etc") == "");
    CHECK(sr::join("http://a.example:8080/w/root.sectors", "https://b.example/mill") == "https://b.example/mill");
    CHECK(sr::join("root.sectors", "ftp://b.example/mill") == "");
}

TEST_CASE("register: a file speaks for its own sector only", "[sector][register]") {
    const sector::Id mine = sector::make(2, 6, 32, 31), in = sector::make(2, 9, 258, 250), out = sector::make(2, 9, 10, 10);
    REQUIRE(sector::contains(mine, in));
    const std::string t = "vibe-sectors 1\n# a comment\nplace " + sector::name(in) + " mill 3 mill reach 9000 name \"The old mill\"\nplace " + sector::name(out) + " tower 1 tower\nvillage " + sector::name(in) +
                          " kind coast houses 9 name \"Gull Haven\"\nempty " + sector::name(in) + "\nbranch " + sector::name(sector::make(2, 5, 16, 15)) + "\nbranch " + sector::name(in) + " http://b.example:80/x.sectors\nplace " + sector::name(in) + " ../evil 1 x\nnonsense\n";
    sr::Node n; std::string err;
    REQUIRE(sr::parse(t, "C:/r/root.sectors", mine, n, &err));
    REQUIRE(n.entries.size() == 3);
    CHECK(n.entries[0].id == "mill"); CHECK(n.entries[0].version == 3); CHECK(n.entries[0].from == "C:/r/mill"); CHECK(n.entries[0].reach == 9000.0f); CHECK(n.entries[0].name == "The old mill"); CHECK_FALSE(n.entries[0].hosted());
    CHECK(n.entries[1].wish.kind == settlements::Kind::Coast); CHECK(n.entries[1].wish.houses == 9); CHECK(n.entries[1].wish.name == "Gull Haven"); CHECK(n.entries[1].wish.must);
    CHECK(n.entries[2].what == sr::Entry::Empty);
    REQUIRE(n.branches.size() == 1); CHECK(n.branches[0].file == "http://b.example:80/x.sectors");
    CHECK(n.problems.size() == 4);
    CHECK_FALSE(sr::parse("vibe-sectors 7\n", "r", {}, n, &err));
    CHECK_FALSE(sr::parse("hello\n", "r", {}, n, &err));
}

TEST_CASE("register: a place may hang in space, but not zero metres high", "[sector][register]") {
    const std::string s = "\nplace " + sector::name(sector::make(2, 9, 258, 250));
    sr::Node n; std::string err;
    REQUIRE(sr::parse("vibe-sectors 1" + s + " sat 1 sat high 64000 name \"-\"" + s + " bad 1 bad high 0" + s + " mill 1 mill\n", "C:/r/root.sectors", {}, n, &err));
    REQUIRE(n.entries.size() == 2);
    CHECK(n.entries[0].high == 64000.0f); CHECK(n.entries[1].high == 0.0f); CHECK(n.problems.size() == 1);
}

TEST_CASE("register: only the branch the player is in is read, and a silent host holds nothing up", "[sector][register]") {
    // a register of the whole planet: every level-3 sector a file, in each every level-6 one another - 24 576 files in all
    std::map<std::string, int> asked;
    bool silent = false;
    std::string extra;
    const auto read = [&](const std::string& a, std::string& text, bool& gone, std::string* err) {
        ++asked[a];
        if (silent) { if (err) *err = "no answer"; return false; }
        text = "vibe-sectors 1\n";
        const std::string f = a.substr(a.find_last_of('/') + 1);
        sector::Id id;
        if (f == "root.sectors") { for (int F = 0; F < 6; ++F) for (int i = 0; i < 8; ++i) for (int j = 0; j < 8; ++j) text += "branch " + sector::name(sector::make(F, 3, i, j)) + "\n"; return true; }
        if (!sector::parse(f.substr(0, f.find('.')), id)) { gone = true; return false; }
        if (id.level() == 3) { for (uint32_t i = 0; i < 8; ++i) for (uint32_t j = 0; j < 8; ++j) text += "branch " + sector::name(sector::make(id.face(), 6, id.i() * 8 + i, id.j() * 8 + j)) + "\n"; return true; }
        for (uint32_t i = 0; i < 8; ++i) for (uint32_t j = 0; j < 8; ++j) { const std::string s = sector::name(sector::make(id.face(), 9, id.i() * 8 + i, id.j() * 8 + j)); text += "place " + s + " p" + s + " 1 http://h.example:8000/" + s + "\n"; }
        return true;
    };
    sr::Register R(read);
    R.add_source("mem");
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, 900000.0, -400000.0);
    std::vector<sr::Entry> e;
    R.around(G, 25000.0, 10.0, e);
    INFO(asked.size() << " files read, " << e.size() << " entries");
    CHECK(asked.size() <= 13); CHECK(e.size() >= 4); CHECK(e.size() <= 16);
    const sr::Entry* here = sr::of_sector(e, sector::cell_at(G, 9));
    REQUIRE(here); CHECK(here->hosted()); CHECK(here->id == "p" + sector::name(sector::cell_at(G, 9)));
    // the same place again: nothing is read; much later: read again
    const size_t n = R.reads();
    e.clear(); R.around(G, 25000.0, 60.0, e); CHECK(R.reads() == n); CHECK(e.size() >= 4);
    // the hosts fall silent: what they said still counts, and they are asked less and less often
    silent = true;
    const size_t had = e.size();
    double t = 10.0 + sr::kFresh;
    for (int k = 0; k < 600; ++k, t += 1.0) { e.clear(); R.around(G, 25000.0, t, e); REQUIRE(e.size() == had); }
    CHECK(R.reads() - n < asked.size() * 20);
    // a flight round the planet keeps a bounded number of them
    silent = false;
    for (int k = 0; k < 400; ++k) { e.clear(); const double a = 0.015708 * k; R.around(glm::dvec3(std::sin(a) * 0.8, std::cos(a), std::sin(a) * 0.6), 25000.0, 1e6 + k, e); }
    CHECK(R.held() <= sr::kNodesMost);
}

// The game's own register: everything it names comes in, and its maker has nothing left to put right.
TEST_CASE("the game's own register of sectors", "[sector][register]") {
    std::string text, err; bool gone = false;
    const std::string root = res::where("asset:sectors") + "/root.sectors";
    REQUIRE(sector_register::read_address(root, text, gone, &err));
    sector_register::Node n;
    REQUIRE(sector_register::parse(text, root, {}, n, &err));
    CHECK(n.problems.empty());
    for (const sector_register::Entry& e : n.entries) if (e.what == sector_register::Entry::Place) {
        std::vector<std::string> p;
        const bool ok = sector_check::folder(e.from, e.id, e.sector, p);
        std::string all; for (const std::string& s : p) all += s + "\n";
        INFO(e.id << ": " << all);
        CHECK(ok); CHECK(p.empty());
    }
}
