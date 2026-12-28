// THROUGH TRAFFIC (systems/through_traffic.h): the road for npc::World::set_through.
//
// The pieces of the roads between places come and go with the player (places/package_stream.cpp pkg_road_pieces); the city's own piece,
// from its ring road to where the first of them begins, is a road of the level (engine/highway.h). What hangs together of them near
// the player is one line (npc::through_road), made again when the pieces are others or he is somewhere else on it.
#include "engine/vk_engine/systems/through_traffic.h"
#include "engine/vk_engine/systems/packages.h"

#include "engine/cpu_prof.h"
#include "engine/globe.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "npc/npc.h"
#include "npc/through.h"

#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

namespace vibe {

void ThroughTrafficSys::tick(float dt) {
    look_in_ -= dt;
    npc::World* w = eng.npc_.get();
    if (!w || (look_in_ > 0.0f && w == for_ && serial_ == globe::chart_serial())) return;
    look_in_ = 0.5f;
    CPU_SCOPE("+through-traffic");
    static const bool off = std::getenv("VIBE_NO_THROUGH") != nullptr;      // VIBE_NO_THROUGH=1: the roads between places without their cars (what they cost, by difference)
    static const bool say = std::getenv("VIBE_LOG_THROUGH") != nullptr;     // VIBE_LOG_THROUGH=1: every 5 s how many cars are on the road between places and how long that is
    const bool can = !off && globe::current().home && eng.pkgs_ && highway::ready() && !w->replica();
    const glm::vec3 me = eng.player_.position;
    if (!can) {
        if (on_ || w != for_) w->set_through(nullptr);
        on_ = false; for_ = w; serial_ = globe::chart_serial(); gen_ = ~0ull;
        return;
    }
    const uint64_t gen = eng.sys<PackagesSys>().pkg_lists_gen();
    if (gen != gen_ || w != for_ || serial_ != globe::chart_serial() || glm::distance(me, at_) > 400.0f) {
        gen_ = gen; for_ = w; serial_ = globe::chart_serial(); at_ = me;
        std::vector<npc::RoadPiece> pieces = eng.sys<PackagesSys>().pkg_road_pieces();
        // (the level's roads that lead to one of them)
        if (!pieces.empty())
            for (int li = 1; li < highway::line_count(); ++li) {
                const std::vector<glm::vec3>& p = highway::line_points(li);
                if (highway::line_is_ramp(li) || p.size() < 4) continue;
                bool meets = false;
                for (const npc::RoadPiece& q : pieces) if (q.link)
                    for (const glm::vec3& a : { p.front(), p.back() }) for (const glm::vec3& b : { q.p.front(), q.p.back() })
                        meets = meets || glm::length(glm::vec2(a.x - b.x, a.z - b.z)) < 5.0f;
                if (meets) pieces.push_back({ p, false, false });
            }
        const npc::Road& course = w->road();
        auto road = std::make_shared<npc::ThroughRoad>(npc::through_road(pieces, me, 1500.0f, [&](glm::vec3 q) {
            float best = 1e9f;
            glm::vec3 c; glm::vec2 d;
            if (course.at) for (float s = 0.0f; s < course.length; s += 5.0f) if (course.at(s, c, d)) best = std::min(best, glm::length(glm::vec2(c.x - q.x, c.z - q.z)));
            return best;
        }));
        const bool was = on_;
        on_ = !road->p.empty();
        if (on_ != was || say) {
            static const char* const kEnd[] = { "goes on", "a dead end", "a turning place", "the course" };
            if (on_) log::infof("[through] the road between places near the player: %.0f m of it, from %s to %s, %zu pieces", double(road->length()), kEnd[road->first], kEnd[road->last], pieces.size());
        }
        w->set_through(on_ ? std::move(road) : nullptr);
    }
    if (say && (log_in_ -= 0.5f) <= 0.0f) { log_in_ = 5.0f; if (on_) log::infof("[through] %d cars on it", w->through_count()); }
}

} // namespace vibe
