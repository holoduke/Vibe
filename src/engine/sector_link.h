#pragma once
// A ROAD FROM ONE SECTOR TO ANOTHER (2026-12-28; docs/systems/hosting-a-sector.md "A road to another place"; the owner: "it should be
// possible to have roads connected to another sector").
//
// Two places have a road each; `vibe_sectors link <register's folder> <place> <place>` joins an end of the one to an end of the other:
// it looks for a way over the land between them (find_way: level ground, no water, round villages and other places), lays one road
// along it, at both roads' heights where it meets them, and cuts it into PIECES of about 1.3 km. A piece is an ordinary place package
// that is nothing but a road (sector_roads_make.h's files), in the sector it lies in, named by a `road` line of the register. So a road
// of any length costs a player the two or three pieces near him, and whoever looks after the register looks after the roads between
// the places in it: neither place changes, neither maker has to do anything.
//
// THE GROUND under it is shared out among the pieces sample by sample: each brings what lies nearest to its own stretch, the height
// tiles of all that are loaded are added up (region_tile.h Guest), and so it is whole across every joint.
//
// find_way is pure: tests/test_sector_link.cpp.
#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace vibe::sector_link {

constexpr double kPiece = 1300.0, kLongest = 60000.0;      // m
constexpr float  kWidth = 6.5f;

// The way from a to b (metres east and south on one flat map), a point every 50 m or so, closer in the bends at its ends, smoothed; its first and last leave along `da` and
// arrive along `db` (unit; the way out of the road that is joined). `height`: the land; `shut`: no road there.
struct Ask {
    glm::dvec2 a{0.0}, b{0.0}, da{0.0}, db{0.0};
    std::function<double(double, double)> height;
    std::function<bool(double, double)>   shut;
    double water = -1e9;                          // the land has to lie this high at least
};
bool find_way(const Ask& q, std::vector<glm::dvec2>& out, std::string* error = nullptr);

struct Made { int pieces = 0; double metres = 0.0, straight = 0.0; size_t bytes = 0; std::vector<std::string> said; };
// `from`, `to`: `<place>` or `<place>:<road>` or `<place>:<road>:first|last` (the end that lies best is taken, the road cars drive on first).
// `free`: land that is to stay free of it, for what will be built there: discs, x and z in home coordinates and how far round (m).
// `id`: the link's own name ("": `<place>-<place>`); its pieces go to <folder>/<id>/<n>, their lines into <folder>/root.sectors.
// `via`: points it has to go through (home coordinates), on the way `deg` (0 north, 90 east), over the ground of `place` where one is named: a hill of a place's own with a view.
// `straight`: dead straight there from the point before it (`deg` is not asked then).
// `keep` (the first only): the link as it lies in the folder now stays, metre for metre, to where it comes nearest to that point: another end for a long road, and its mountain as it was.
struct Via { double x = 0.0, z = 0.0, deg = 0.0; std::string place; bool straight = false, keep = false; };
bool make(const std::string& folder, const std::string& from, const std::string& to, std::string id, float water_level, Made& out, std::string* error = nullptr, const std::vector<glm::dvec3>& free = {}, const std::vector<Via>& via = {});

}  // namespace vibe::sector_link
