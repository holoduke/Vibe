// PEDESTRIAN CROSSINGS in the game (2026-12-10; the controller: npc/crossing.h, stepped by the server module with the
// lights - server::Server::step_lights). Here: every `mark crossing` of the places' sidecars (engine/place_marks.h)
// becomes a crossing of srv_world().crossings - the shopping centre's (its two junctions' zebras obey the lights:
// places/signals.cpp), its car park's, the bus stop's over the coast road, the airfield's two -, the bars before the
// zebras as things that stand on the road, the log, and what the navigation asks (a zebra is no road to a walker).
// VIBE_NO_CROSSINGS=1: none (nobody waits at a kerb, no car is held for a walker).
// VIBE_LOG_CROSSINGS=1: every 30 s a line per crossing that was used (walked over, cars held, the longest waits).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/server_world.h"
#include "engine/place_marks.h"
#include "engine/island_traffic.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "engine/airfield.h"
#include "engine/highway.h"
#include "engine/works_depot.h"
#include "engine/log.h"
#include "npc/crossing.h"
#include "npc/npc.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace vibe {

// The marks of a place's sidecar, carried to `base` (the place's origin in the world).


// THE FOURTH ARM of the shopping centre's crossroads on the south highway (2026-12-11, agent "mallx"): the road works
// depot's road leaves the highway's east side where mall/main leaves its west side. Its marks (`access*`: the way out's
// stop line and pole, the zebra and its heads, two corner poles) are in the DEPOT's sidecar, in its frame. None when the
// depot's road is not there (VIBE_NO_WORKS_DEPOT) - the crossroads then runs as a T.
std::vector<place_marks::Mark> depot_arm_marks() {
    if (highway::road_line("works_depot/access") < 0) return {};
    const glm::vec3 base = places::home().origin("works_depot", glm::vec3(works_depot::kOriginX, works_depot::kOriginY, works_depot::kOriginZ));
    return place_marks_read("pkg:works_depot/depot.col", base);
}

bool signals_tower_crossing(npc::CrossingDef& d);      // (places/signals.cpp)

namespace {
struct CrossWorld { bool tried = false; float t_report = 0.0f; std::vector<glm::vec4> rects; };      // (rects: x, z, reach, index - a quick reject for crossing_at)
CrossWorld& CW() { static CrossWorld c; return c; }
}  // namespace

// Once the places and the lights are there (signals_tick): every crossing of the world.
void crossings_setup() {
    CrossWorld& W = CW();
    if (W.tried) return;
    W.tried = true;
    if (std::getenv("VIBE_NO_CROSSINGS")) return;      // VIBE_NO_CROSSINGS=1: no crossing is controlled - nobody waits at a kerb, no car is held for a walker
    npc::Crossings& X = srv_world().crossings;
    const npc::TrafficCentre& centre = srv_world().centre;
    // (the zebras at the shopping centre's lights: over its roads - the walkers go with the public road's green - and, at the
    //  crossroads, over the highway's north arm - they go with the side roads' greens - and over the depot's arm)
    auto junction_of = [&](const std::string& src, const std::string& name, uint32_t& walk) {
        walk = npc::kCxWalkSide;
        std::string want;
        if (src == "mall") want = name == "main" ? "mall-main" : name == "west" ? "mall-west" : name == "main:north" ? "mall-main" : "";
        else if (src == "works_depot" && name == "access") want = "mall-main";
        if (name == "main:north") walk = npc::kCxWalkMain;
        if (want.empty()) return -1;
        for (size_t j = 0; j < centre.junctions().size(); ++j) if (centre.junctions()[j].name == want) return int(j);
        return -1;
    };
    struct Src { const char* id; const char* uri; glm::vec3 fallback; };
    const Src srcs[] = {
        { "mall", "pkg:mall/mall.col", glm::vec3(0.0f) },
        { "airfield", "pkg:airfield/airfield.col", glm::vec3(airfield::kOriginX, airfield::kLevel, airfield::kOriginZ) },
        { "works_depot", nullptr, glm::vec3(0.0f) },      // (depot_arm_marks: its arm of the crossroads)
    };
    for (const Src& s : srcs) {
        if (std::getenv("VIBE_NO_PLACE_PACKAGES") || place_package::hook_names(std::getenv("VIBE_NO_PLACE"), s.id)) continue;
        std::vector<place_marks::Mark> marks;
        if (s.uri) {
            const glm::vec3 base = places::home().origin(s.id, s.fallback);
            if (base == glm::vec3(0.0f)) continue;
            marks = place_marks_read(s.uri, base);
        } else marks = depot_arm_marks();
        for (const place_marks::Mark& m : marks) {
            if (m.kind != "crossing") continue;
            npc::CrossingDef d;
            d.name = m.name; d.c = m.p; d.walk = m.fwd(); d.across = m.a; d.width = m.b; d.refuge = m.refuge;
            d.junction = junction_of(s.id, m.name, d.walk_phases);
            // (its painted stop lines, where the place marks them under the crossing's name: the bus stop's)
            const glm::vec2 road(d.walk.y, -d.walk.x);
            for (const place_marks::Mark& l : marks) {
                if (l.kind != "stopline" || l.name != m.name || d.junction >= 0) continue;
                const float al = glm::dot(glm::vec2(l.p.x - m.p.x, l.p.z - m.p.z), road), h = glm::dot(l.fwd(), road);
                if (std::abs(al) < d.width * 0.5f || std::abs(al) > 12.0f) continue;
                d.line[h > 0.0f ? 0 : 1] = std::abs(al);
            }
            const int i = X.add(d);
            W.rects.push_back(glm::vec4(d.c.x, d.c.z, 0.5f * (d.across + d.width) + 1.0f, float(i)));
            log::infof("[crossing] %s:%s at (%.1f, %.1f, %.1f): %.1f m over the road, %.1f m wide%s%s", s.id, d.name.c_str(), double(d.c.x), double(d.c.y), double(d.c.z), double(d.across), double(d.width),
                       d.junction >= 0 ? (d.walk_phases == npc::kCxWalkMain ? ", with the junction's lights (walk with the side roads' green)" : ", with the junction's lights") : ", a zebra", d.refuge ? ", an island in its middle" : "");
        }
    }
    // (the crossing over the tower road's mouth: laid by code with the tower's lights - places/signals.cpp, engine/signal_plan.h)
    {
        npc::CrossingDef d;
        if (signals_tower_crossing(d)) {
            const int i = X.add(d);
            W.rects.push_back(glm::vec4(d.c.x, d.c.z, 0.5f * (d.across + d.width) + 1.0f, float(i)));
            log::infof("[crossing] tower:%s at (%.1f, %.1f, %.1f): %.1f m over the road, %.1f m wide, with the junction's lights", d.name.c_str(), double(d.c.x), double(d.c.y), double(d.c.z), double(d.across), double(d.width));
        }
    }
    log::infof("[crossing] %d crossings", X.count());
}

// (signals_obstacles) the bars that are down before the zebras, as things that stand on the road
void crossings_obstacles(std::vector<npc::Obstacle>& obs) {
    const std::vector<npc::CrossingBar>& B = srv_world().crossings.bars();
    for (size_t k = 0; k < B.size(); ++k) {
        if (!B[k].down) continue;
        npc::Obstacle o;
        o.id = server::kCrossBarObstacle + uint32_t(k); o.pos = B[k].pos; o.yaw = B[k].yaw; o.half_w = B[k].half_w; o.half_l = 0.35f;
        obs.push_back(o);
    }
}

// (signals_space) the log
void crossings_report(float dt) {
    CrossWorld& W = CW();
    npc::Crossings& X = srv_world().crossings;
    if (X.count() == 0) return;
    static const bool lg = std::getenv("VIBE_LOG_CROSSINGS") != nullptr;      // VIBE_LOG_CROSSINGS=1: every 30 s a line per crossing that was used - walked over, cars held, the longest waits, stuck
    W.t_report += dt;
    if (W.t_report < 30.0f) return;
    const std::string r = X.report(W.t_report);
    W.t_report = 0.0f;
    if (!lg) return;
    size_t a = 0;
    while (a < r.size()) { size_t e = r.find('\n', a); if (e == std::string::npos) e = r.size(); log::infof("[crossing] %s", r.substr(a, e - a).c_str()); a = e + 1; }
}

// Is (x, z) on a zebra? (nav_glue.cpp: a road's asphalt there is no road area to a walker - paths route over zebras)
bool crossing_at(float x, float z) {
    const CrossWorld& W = CW();
    for (const glm::vec4& r : W.rects) {
        if (std::abs(x - r.x) > r.z || std::abs(z - r.y) > r.z) continue;
        const npc::CrossingDef& d = srv_world().crossings.def(int(r.w));
        const glm::vec2 rel(x - d.c.x, z - d.c.z), road(d.walk.y, -d.walk.x);
        if (std::abs(glm::dot(rel, d.walk)) < d.across * 0.5f + 1.0f && std::abs(glm::dot(rel, road)) < d.width * 0.5f + 0.3f) return true;
    }
    return false;
}

}  // namespace vibe
