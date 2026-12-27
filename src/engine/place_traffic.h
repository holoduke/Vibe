#pragma once
// THE TRAFFIC OF A PLACE AS DATA (2026-12-27; the owner: "we need to have this system on all places. Rocket, industrial zone,
// bars etc", and "a system where we don't need to recompile the game").
//
// A place that people drive to says so in a file of its package, named in the manifest: `traffic <file>`. Nothing in code
// names the place. The file tells who comes and when, by which road, the ways round its car park, which of its bays the
// visitors may use and how they walk to the door; the commuters' roads (island_traffic.cpp commute_setup) take it in after
// their own lanes, so its cars drive, park, wait and walk by the same rules and the same director as everywhere.
//
//   vibe-traffic 1
//   name <words>                          what the logs call it
//   for <word> ..                         what people come for: shop meal company visit, or a hobby (outings.h kWords)
//   open <hour> <hour>                    when (past midnight: 17 26)
//   stay <s> <s>                          how long, in seconds of the game's clock
//   weight <w>                            how often it is chosen among the places that offer the same (1)
//   staff <n> [civilian|office|technician|medic|worker] [later <hours>] [nights]
//                                         how many of the island's drivers work there; their shift begins so much later than others'
//   road <id> <offset> [speed <m/s>]      the road of the network that leads here (a package's own: <package>/<name>), and how
//                                         far a lane lies right of its middle ..
//   line <offset> [speed <m/s>] : x y z  x y z ..
//                                         .. or its own line in the plot's frame, from the public road to the place
//   from course | south | <road id> [<offset>]    the road it leaves
//   level <y>                             the height of the ways and walks below (a bay has its own)
//   way <name> <m/s> [gives [<rank>]] [back <way>] : <point> ..
//                                         a one-way lane: `in` (the road's lane in, only first), `out` (its lane out, only
//                                         last), `x z`, and `r<m>`: the corners after it are rounded so much (5). `back`: in an aisle
//                                         with one end, the lane by which the cars of that way's bays leave. `gives`: it gives way
//                                         where it meets another; of two that do, the higher rank waits (0: never two of one rank)
//   walk : x z  x z ..                    from the bays to the door; the last point is inside. `y<h>`: the points after it are so high
//   stand : x z  x z ..                   there is no door: where visitors stand while they are here, one for each bay, at the end of
//                                         the walk and looking the way they came
//   take <x0> <z0> <x1> <z1>              the bays of the sidecar (`bay` lines) in this box are for visitors - those the package's
//                                         own parked cars leave empty (package_levels.h bay_taken)
//   clear <x0> <z0> <x1> <z1>             no parked car of the package here (a tight corner the ways need)
//   others <first> <step>                 every so many-th bay has somebody else's car (the players' own)
//
// Pure: text in, lanes out. tests/test_place_traffic.cpp holds every shipped file to its place's colliders.
#include "npc/npc.h"

#include <glm/glm.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace vibe::place_traffic {

using Line = std::vector<glm::vec3>;
struct Way {
    std::string name, back;
    float speed = 4.0f;
    bool gives = false, in = false, out = false;
    int rank = 0;
    std::vector<glm::vec3> pts;             // x, z, the corner's radius
};
struct Traffic {
    npc::outings::Site site;
    std::string road, parent = "course";
    float offset = 1.75f, parent_offset = 1.9f, road_speed = 11.0f, level = 0.02f;
    Line line;                              // (its own road, in the plot's frame)
    std::vector<Way> ways;
    std::vector<std::vector<glm::vec3>> walks;      // (in the plot's frame)
    std::vector<glm::vec3> stands;
    std::vector<glm::vec4> take, clear;     // x0, z0, x1, z1
    std::vector<glm::ivec2> strangers;      // `others`: first, step
    bool cleared(glm::vec2 p) const;
    bool others(int bay) const { for (const glm::ivec2 o : strangers) if (bay >= o.x && (bay - o.x) % o.y == 0) return true; return false; }
};
bool parse(std::string_view text, Traffic& out, std::string* error = nullptr);

// A bay of the sidecar, in the plot's frame, and whether a parked car of the package stands in it.
struct Bay { glm::vec3 p; float yaw; bool car; };

// A line through `pts` with rounded corners, points at most 3 m apart (x, z, radius of the corner at that point).
Line rounded(const std::vector<glm::vec3>& pts, float y);
// One way of the place in the world; `in`, `out`: the road's lanes.
Line way_line(const Way& w, glm::vec3 base, float level, const Line& in, const Line& out);
// The place's lanes, bays, walks and site, after what the setup has. `road`: its road from the parent's side to the place; `near_a`,
// `near_b`: the parent road's two lanes. The number of bays visitors got.
int append(npc::CommuteSetup& S, const Traffic& T, const std::string& id, glm::vec3 base, const std::vector<Bay>& bays, const Line& road, const Line& near_a, const Line& near_b);

// The place `id`'s file (nullptr: it has none, or it cannot be read - said once). Any thread.
const Traffic* of(std::string_view id);
// A bay of the package `id` that is kept free of its own parked cars.
bool kept_clear(std::string_view id, glm::vec3 in_plot);
// Every place with a traffic file, on the roads of the network, in the order of their ids (a place added later comes last in a
// save's eyes only if its lanes are: npc.h CommuteSetup::layouts).
void append_all(npc::CommuteSetup& S);

}  // namespace vibe::place_traffic
