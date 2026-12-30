// A hosted sector looked over: sector_check.h.
#include "engine/sector_check.h"

#include "engine/globe.h"
#include "engine/place_package.h"
#include "engine/region_tile.h"
#include "engine/resource.h"
#include "engine/sector_logic.h"
#include "engine/sector_roads.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>

namespace vibe::sector_check {

bool folder(const std::string& root, const std::string& id, sector::Id sector, std::vector<std::string>& problems) {
    const auto out = [&](std::string why) { problems.push_back(std::move(why)); return false; };
    const res::Blob m = res::read("file:" + root + "/place.pkg");
    if (!m.ok) return out("no place.pkg in " + root);
    place_package::Package p;
    std::string err;
    if (!place_package::parse(m.text(), p, &err)) return out("place.pkg, " + err);
    if (!id.empty() && p.id != id) return out("place.pkg says id " + p.id + ", the register says " + id);
    if (p.plots.size() > kPlotsMost) return out(std::to_string(p.plots.size()) + " plots - the most is " + std::to_string(kPlotsMost));
    if (p.places.empty()) return out("place.pkg names no `places` file: nobody knows where it stands");
    const res::Blob g = res::read("file:" + root + "/" + p.places);
    if (!g.ok) return out(p.places + " is not there");
    places::Registry R;
    if (!R.parse(g.text(), &err)) return out(p.places + ", " + err);
    if (R.all().size() != 1 || R.all()[0].id != p.id) return out(p.places + " must hold one place, `place " + p.id + "`");
    const places::Place& at = R.all()[0];
    if (!at.has_at) return out(p.places + ": the place has no `at` (the middle of it, in home coordinates)");
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, double(at.at.x), double(at.at.z));
    if (sector.valid() && !sector::contains(sector, sector::cell_at(G, sector.level()))) return out("it stands in " + sector::name(sector::cell_at(G, sector.level())) + ", not in " + sector::name(sector) + " where the register has it");
    for (const places::Stamp& s : R.stamps())
        if (std::max(std::max(std::abs(s.box.x - at.at.x), std::abs(s.box.z - at.at.x)), std::max(std::abs(s.box.y - at.at.z), std::abs(s.box.w - at.at.z))) > kGroundMost)
            return out(p.places + ": it reshapes land more than " + std::to_string(int(kGroundMost)) + " m from its middle");
    // its own ground: fine tiles that touch the circle it may reshape, and the coarser copies above those
    if (p.heights.size() > kHeightsMost) return out(std::to_string(p.heights.size()) + " height tiles - the most is " + std::to_string(kHeightsMost));
    const bool only_road = p.plots.empty() && p.models.empty() && p.streams.size() == 1 && p.streams[0].name == "roads";      // (a piece of road between two places: no models stand on it)
    // (a place on a hill of its own making: its levelled square and its tile together lie at the height it stands at - Neo City's lookout)
    const auto stands_at = [&](float up) {
        for (const places::Stamp& s : R.stamps()) if (s.kind == places::Stamp::Flat && s.box.x < at.at.x && s.box.z > at.at.x && s.box.y < at.at.z && s.box.w > at.at.z && std::abs(s.h + up - at.at.y) < 0.6f) return true;
        return false;
    };
    std::vector<sector::Id> fine;
    for (const auto& h : p.heights) if (h.fine) fine.push_back(sector::Id{ h.tile });
    for (const auto& h : p.heights) {
        const sector::Id t{ h.tile };
        if (h.fine ? globe::ground_distance(sector::centre(t), G) - sector::radius_m(t) > double(kGroundMost) : std::none_of(fine.begin(), fine.end(), [&](sector::Id f) { return sector::contains(t, f); }))
            return out(h.file + ": it lies more than " + std::to_string(int(kGroundMost)) + " m from its middle");
        const std::string path = root + "/" + h.file;
        std::error_code e2;
        if (!std::filesystem::is_regular_file(std::filesystem::u8path(path), e2)) continue;
        const res::Blob b = res::read("file:" + path);
        region::Tile tile;
        if (!b.ok || !region::decode(b.bytes.data(), b.bytes.size(), tile) || tile.id != t) return out(h.file + " is no height tile, or a damaged one");
        double fa = 0.0, fb = 0.0;
        if (glm::dvec2 q; h.fine && sector::cell_at(G, t.level(), &q) == t) { fa = q.x; fb = q.y;
            if (const float up = region::sample_raw(tile, float(fa), float(fb)); std::abs(up) > 0.05f && !only_road && !stands_at(up)) problems.push_back(h.file + ": it moves the ground under the place's middle by " + std::to_string(up).substr(0, 5) + " m - its models stand where the `.places` file levels the land, not on this (it is right when its `at` has that height)"); }
    }
    // for its maker: what is missing or not understood
    std::error_code ec;
    for (const std::string& f : p.named_files()) {
        const auto path = std::filesystem::u8path(root + "/" + f);
        if (!std::filesystem::is_regular_file(path, ec)) { if (!p.is_model(f)) return out(f + " is not there"); problems.push_back(f + " is not here (it is fetched when a player comes near)"); }
    }
    for (const std::string& f : p.cols) if (std::filesystem::file_size(std::filesystem::u8path(root + "/" + f), ec) > kColBytesMost) return out(f + " is over " + std::to_string(kColBytesMost >> 20) + " MB");
    if (const std::string f = p.file_of("logic"); !f.empty()) {
        sector_logic::Program L;
        const res::Blob b = res::read("file:" + root + "/" + f);
        if (!sector_logic::parse(b.text(), L, &err)) problems.push_back(f + ", " + err + " - the place comes in without its logic");
        else for (const auto& q : L.props) { bool drawn = false; for (const auto& s : p.streams) drawn = drawn || !s.file.empty(); if (!drawn) problems.push_back(f + ": prop " + q.name + " - the place has no model of its own"); }
    }
    // its roads: made, and of the file as it is now
    const std::string ways = p.file_of("ways"), roads = p.file_of("roads");
    if (!roads.empty() && ways.empty()) problems.push_back(roads + " is not made into roads yet: vibe_sectors roads " + root);
    if (!ways.empty()) {
        std::vector<sector_roads::Line> lines; uint64_t of = 0;
        const res::Blob b = res::read("file:" + root + "/" + ways);
        if (!sector_roads::parse_ways(b.text(), lines, &of, &err)) problems.push_back(ways + ", " + err + " - the place comes in without its roads' floor and cars");
        else if (const res::Blob s = roads.empty() ? res::Blob{} : res::read("file:" + root + "/" + roads); s.ok && sector_roads::source_of(s.text()) != of)
            problems.push_back(roads + " has changed since the roads were made: vibe_sectors roads " + root);
    }
    // its people: a way to walk, a door for who lives there, a seat within reach of a way
    if (const std::string f = p.file_of("nav"); !f.empty()) {
        const res::Blob b = res::read("file:" + root + "/" + f);
        std::istringstream in{ std::string(b.text()) };
        std::vector<glm::vec3> nodes, seats; int doors = 0, living = 0; std::string line, w;
        while (std::getline(in, line)) {
            std::istringstream ls(line); std::string k; glm::vec3 q;
            if (!(ls >> w)) continue;
            if (w == "node") { if (ls >> k >> q.x >> q.y >> q.z) nodes.push_back(q); }
            else if (w == "seat") { if (ls >> k >> q.x >> q.y >> q.z) seats.push_back(q); }
            else if (w == "spot") { ls >> k; doors += k.rfind("porch", 0) == 0; }
            else if (w == "villagers") ls >> living;
        }
        if (nodes.empty()) problems.push_back(f + ": no `node` - nobody can walk there, so nobody comes");
        else {
            if (living > 0 && !doors) problems.push_back(f + ": `villagers` without a `spot porch0`: nobody has a home to live in");
            for (const glm::vec3& s : seats) if (std::none_of(nodes.begin(), nodes.end(), [&](const glm::vec3& n) { return glm::distance(n, s) < 2.0f; })) { problems.push_back(f + ": the seat at " + std::to_string(int(std::lround(s.x))) + " " + std::to_string(int(std::lround(s.z))) + " is more than 2 m from every node: who sits down there slides"); break; }
        }
    }
    return true;
}

}  // namespace vibe::sector_check
