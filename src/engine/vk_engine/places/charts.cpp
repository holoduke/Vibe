// THE PLANET'S CHARTS: the engine's flat coordinates and the round planet (engine/globe.h). Split out of places/rocket.cpp, where it began.

#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/charts.h"
#include "engine/vk_engine/systems/charter.h"

#include "engine/globe.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/sites.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace vibe {

// ------------------------------------------------------------------ the globe: charts
// (engine/globe.h) The engine's coordinates are a flat chart of part of the planet. Home's
// chart reaches 300 km; beyond it the player is given a chart of their own, re-anchored
// under them every 40 km, and home's is taken up again on the way back.
glm::dvec3 ChartsSys::globe_planet_pos(glm::vec3 p) const {
    return globe::to_planet(globe::current(), double(p.x), double(p.z)) * (globe::kR + double(p.y));
}

// A re-centre by whole tiles is not a movement: the last frame's view (what motion vectors and
// every history are reprojected with), the Hi-Z view the vegetation is culled against, the
// footprints and the ripples are carried into the new coordinates. s: old = new + s.
void ChartsSys::globe_shift_history(glm::dvec2 s) {
    const glm::mat4 T = glm::translate(glm::mat4(1.0f), glm::vec3(float(s.x), 0.0f, float(s.y)));
    eng.prev_view_proj_ = eng.prev_view_proj_ * T;
    eng.last_view_proj_ = eng.last_view_proj_ * T;
    eng.veg_prev_vp_ = eng.veg_prev_vp_ * T;
    eng.veg_cull_prev_vp_ = eng.veg_cull_prev_vp_ * T;
    for (glm::vec4& f : eng.footprints_) { f.x -= float(s.x); f.y -= float(s.y); }
    for (auto& r : eng.water_ripples_) { r.xz.x -= float(s.x); r.xz.y -= float(s.y); }
    eng.sys<RoadFurnitureSys>().hw_shift(s);
    eng.sys<RoadFurnitureSys>().hw_objects_shift(s);
    eng.gpu_decals_shift(s);
    eng.sys<TerrainDataSys>().land_map_shift(s);
}

void ChartsSys::globe_enter(const GlobeChartRef& ref) {
    const globe::Chart old = globe::current();
    const globe::Chart* old_ptr = &globe::current();
    const globe::Chart& nw = ref.c;
    const glm::dvec3 G = globe::to_planet(old, double(eng.player_.position.x), double(eng.player_.position.z));
    const glm::dmat3 fo = globe::frame_at(old, double(eng.player_.position.x), double(eng.player_.position.z));
    const glm::dvec2 np = globe::to_chart(nw, G);
    const glm::dmat3 fn = globe::frame_at(nw, np.x, np.y);
    // the way the player faces, kept on the planet
    const glm::dvec3 fwd = fo[0] * double(std::sin(eng.player_.yaw)) - fo[2] * double(std::cos(eng.player_.yaw));
    eng.player_.yaw = float(std::atan2(glm::dot(fwd, fn[0]), -glm::dot(fwd, fn[2])));
    const glm::dvec3 vel = fo[0] * double(eng.player_.velocity.x) + fo[2] * double(eng.player_.velocity.z);
    eng.player_.velocity.x = float(glm::dot(vel, fn[0])); eng.player_.velocity.z = float(glm::dot(vel, fn[2]));
    eng.player_.position.x = float(np.x); eng.player_.position.z = float(np.y);
    eng.prev_player_position_ = eng.player_.position;
    globe::set_current(nw);
    eng.globe_moved_player_ = true;
    if (eng.env_) eng.env_->shelter.valid = false;  // the same local XZ can now be a different world cell
    eng.sys<PlantsSys>().wv_rechart(old, nw, old_ptr);                        // the streamed woods: the same trees, in the new chart's coordinates
    eng.sys<PackagesSys>().pkg_lists_sync();                                    // the place packages' roofs, pads, grass cuts, beds, walks: carried into the new chart (package_stream.cpp)
    {
        auto tiled = [](const globe::Chart& c) { return c.home || (!c.high && c.site <= 0); };
        if (tiled(old) && tiled(nw)) globe_shift_history(glm::dvec2(nw.tile - old.tile) * globe::kTile);
        else eng.prev_view_proj_valid_ = false;              // (another place in other coordinates: no history)
    }

    eng.near_static_src_[0] = SIZE_MAX;                      // the player's colliders: taken again (a site's exist only in its chart)
    eng.rocket_.cam_yaw = eng.player_.yaw;
    const glm::dvec2 hz = globe::home_az(G);
    if (nw.home != old.home) log::infof("[globe] %s chart, %.0f km from home (%.0f km east, %.0f km south), frame %llu", nw.home ? "home" : "far",
               glm::length(hz) * 0.001, hz.x * 0.001, hz.y * 0.001, static_cast<unsigned long long>(eng.frame_number_));
    else if (std::getenv("VIBE_LOG_HIGHWAY")) log::infof("[globe] re-centred: tile (%d, %d), frame %llu", nw.tile.x, nw.tile.y, static_cast<unsigned long long>(eng.frame_number_));
}

void ChartsSys::globe_go_home() {
    if (globe::current().home) return;
    GlobeChartRef h;
    globe_enter(h);
}

// A car of the players' stands within `m` of a place in home's coordinates.
bool ChartsSys::car_by(double x, double z, double m) const {
    for (const JeepState* J : eng.jeep_all_)
        if (J && J->loaded && J->posed && J->st.body[3].y > -1000.0f && std::hypot(double(J->st.body[3].x) - x, double(J->st.body[3].z) - z) < m) return true;
    return false;
}

void ChartsSys::globe_update() {
    eng.sys<SitesSys>().update_sites();                 // which sites are near, and the one whose content is loaded (sites.cpp)
    const globe::Chart& c = globe::current();
    const double up = double(eng.player_.position.y) - double(eng.rt_.water_level);       // (height over the water: which kind of wandering chart)
    const double x = double(eng.player_.position.x), z = double(eng.player_.position.z);
    double rh;                      // metres from home (the hand-over near the ground: along either axis, globe::near_home)
    if (c.home) {
        rh = std::hypot(x, z);
        // Home's chart: always near home; further out only high above the ground, where its
        // large coordinates do no harm (engine/globe.h, "Small coordinates").
        // VIBE_TEST_NEAR_CHART=1: leave home's chart 3 km out already (the same place in both kinds of chart, for comparing).
        static const bool test_near = std::getenv("VIBE_TEST_NEAR_CHART") != nullptr;
        // (and at the wheel: the jeep's physics is in home's coordinates - jeep.cpp)
        if (globe::near_home(x, z, test_near ? 3000.0 : globe::kHomeNear) || ((up > globe::kHighDown || eng.jeep_driving()) && rh < globe::kHomeReach)) return;
        // BESIDE HIS CAR (2026-12-28): it stands in home's coordinates and is drawn in no other chart - who drove to a village 20 km
        // out and got out of it saw it vanish. On foot he stays in home's chart while it is in sight.
        if (rh < globe::kHomeReach && (car_by(x, z, 900.0) || eng.sys<PackagesSys>().pkg_traffic_by(x, z, 900.0))) return;      // (... and round a hosted place with traffic: its cars are cars like his)
        // AT AN AIRCRAFT'S CONTROLS: home's chart, however far and however low (2026-12-01, the owner
        // flying: "trees suddenly disappearing and appearing again ... multiple times"). The aircraft
        // is flown in home's coordinates and is not carried into another chart (pilot.cpp) - under
        // 900 m, 12 km out, the player was put into a near chart and pulled back by the aircraft
        // the next frame: a change of chart EVERY frame (1 600 in a few seconds of a test flight),
        // each one dropping what the woods' generators had under way - no trees at all out there,
        // and everything that follows the chart laid out again each time.
        if (eng.sys<PilotSys>().pilot_flying()) return;
        if (eng.sys<CharterSys>().holds_chart(x, z, 3200.0)) return;      // (the charter flies in home's coordinates too, and stands in them at the other end)
    } else {
        const glm::dvec3 G = globe::to_planet(c, x, z);
        const glm::dvec2 ha = globe::home_az(G);
        rh = glm::length(ha);
        static const bool test_near2 = std::getenv("VIBE_TEST_NEAR_CHART") != nullptr;
        if (globe::near_home(ha.x, ha.y, test_near2 ? 2500.0 : globe::kHomeNearBack) || (rh < globe::kHomeBack && up > globe::kHighUp)) { globe_go_home(); return; }
        if (rh < globe::kHomeBack && c.site <= 0) { const glm::dvec2 hp = globe::to_chart(globe::Chart{}, G); if (car_by(hp.x, hp.y, 700.0) || (up < globe::kHighDown && eng.sys<CharterSys>().holds_chart(hp.x, hp.y, 2600.0)) || (up < globe::kHighDown && eng.sys<PackagesSys>().pkg_traffic_by(hp.x, hp.y, 700.0))) { globe_go_home(); return; } }      // (back to his car)
        // A site's own chart (engine/globe.h): taken up near the site, kept until well away.
        if (c.site > 0 && globe::ground_distance(G, globe::site(c.site).G) < globe::kSiteLeave) return;     // (fixed: never re-anchored)
        if (eng.site_near_ > 0 && eng.site_near_ != c.site && eng.site_near_dist_ < globe::kSiteReach) {
            GlobeChartRef sc; sc.c = globe::site(eng.site_near_).chart;
            globe_enter(sc);
            log::infof("[globe] %s: its chart, %.1f km away", globe::site(eng.site_near_).name.c_str(), eng.site_near_dist_ * 0.001);
            return;
        }
        if (c.site <= 0) {
            // A wandering chart is kept while the player is near its anchor and at the height
            // its kind is for (engine/globe.h, "Small coordinates").
            if (c.high) {
                const double lx = x - c.org.x, lz = z - c.org.y;
                if (lx * lx + lz * lz < globe::kFarReach * globe::kFarReach && up > globe::kHighDown) return;
            } else {
                const double lz = z - globe::kNearOffZ;
                if (std::max(std::abs(x), std::abs(lz)) < globe::kNearReach && up < globe::kHighUp) return;
            }
        }
        // (otherwise: a site was left, or the chart has been outrun or outclimbed - a new one under the player)
    }
    GlobeChartRef nw;
    // (near the ground the small-coordinate kind; with some margin either way, so that a chart
    // is not taken up only to be dropped at the next step)
    const bool want_high = up > 0.5 * (globe::kHighUp + globe::kHighDown) && rh >= globe::kHomeBack;      // (high above the ground near home: home's chart, above)
    nw.c = want_high ? globe::high_chart(c, x, z) : globe::near_chart(c, x, z);
    globe_enter(nw);
}

} // namespace vibe
