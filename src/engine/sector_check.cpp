// A hosted sector looked over: sector_check.h.
#include "engine/sector_check.h"

#include "engine/globe.h"
#include "engine/place_package.h"
#include "engine/region_tile.h"
#include "engine/resource.h"
#include "engine/sector_logic.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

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
            if (const float up = region::sample_raw(tile, float(fa), float(fb)); std::abs(up) > 0.05f) problems.push_back(h.file + ": it moves the ground under the place's middle by " + std::to_string(up).substr(0, 5) + " m - its models stand where the `.places` file levels the land, not on this"); }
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
    if (!p.file_of("roads").empty()) problems.push_back("its roads are not built: a place that comes while the game runs has none yet");
    return true;
}

}  // namespace vibe::sector_check
