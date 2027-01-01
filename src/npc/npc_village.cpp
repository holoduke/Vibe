// npc_village.cpp - THE PEOPLE OF A PLACE FROM OUTSIDE (2026-12-28; docs/systems/hosting-a-sector.md "Its people"; the engine's
// half: vk_engine/places/sector_people.cpp). A hosted place has a small World of its own, made when a player comes near and
// thrown away when he has gone; home's is not touched by it. What such a world needs beside what every site has:
//   shift()       the ground under it gets other coordinates (a chart far from home is anchored anew: engine/globe.h) while
//                 its people stand before the player - everything that is a place moves by the same whole number of tiles
//   villagers     `villagers <n>` in a site's .nav: people who LIVE there. Each has a door ("porch.." spots, in turn), and the
//                 day of a resident (npc_people.cpp think_zone: at home, on the bench, a word with a neighbour, the garden).
//   nightlife     `nightlife <share>`: so many of them have that day eight hours later (hours_of).
// Tests: [village] in tests/test_npc_village.cpp.
#include "npc/npc_impl.h"

namespace vibe::npc {

// The site's residents, made with the zone's other people (World::populate). They come after them: their numbers are the site's last.
void World::Impl::add_villagers(size_t zi, int limit) {
    const uint8_t zone = uint8_t(zi + 1);
    const auto want = zone_villagers.find(zone);
    if (want == zone_villagers.end()) return;
    std::vector<int> doors;
    for (size_t i = 0; i < spots.size(); ++i) if (spots[i].zone == zone && spots[i].kind.starts_with("porch")) doors.push_back(int(i));
    if (doors.empty()) return;
    // (what there is to do: the first of them have it for their work, one place each)
    std::vector<int> work;
    for (size_t i = 0; i < spots.size(); ++i)
        if (spots[i].zone == zone) for (const char* k : { "tech", "sweep", "weld", "fit", "paint" }) if (spots[i].kind == k) work.push_back(int(i));
    for (int k = 0; k < want->second && int(agents.size()) < limit; ++k) {
        Agent a;
        a.kind = Kind::Person; a.role = Local; a.zone = zone;
        a.look = dressed(uint8_t(zrng.pick(256)), Visitor);
        a.porch = doors[size_t(k) % doors.size()];
        if (size_t(k) < work.size()) a.home_spot = work[size_t(k)];
        a.hidden = a.asleep = true;
        a.pos = zones[zi].centre;
        agents.push_back(a);
    }
}

// `nightlife <share>` in a site's .nav: that share of who lives there keeps everybody's day, eight hours later.
float World::Impl::hours_of(const Agent& a) const {
    if (a.porch < 0 || zone_nightlife.empty()) return hours;
    const auto n = zone_nightlife.find(a.zone);
    if (n == zone_nightlife.end() || float((uint32_t(&a - agents.data()) * 2654435761u) >> 24) >= 256.0f * n->second) return hours;
    return hours < 8.0f ? hours + 16.0f : hours - 8.0f;
}

// Who is out when a player comes near does not begin his day on his doorstep: half of them are where it has taken them, a third are
// on the way somewhere, the others just come out.
void World::Impl::already_out(Agent& a) {
    const uint32_t h = (uint32_t(&a - agents.data()) * 2246822519u) >> 24;
    if (h < 136u) {
        std::vector<Task> plan; think_zone(a, plan);
        for (Task& t : plan) {
            if (t.type != Sit && t.type != Stand) continue;
            const bool sit = t.type == Sit;
            if (t.a < 0 || size_t(t.a) >= (sit ? seats.size() : spots.size())) break;
            const Place& s = sit ? seats[size_t(t.a)] : spots[size_t(t.a)];
            if (s.kind.starts_with("porch")) break;
            a.pos = s.p; a.yaw = s.yaw; a.pose = sit ? Pose::Sit : Pose::Stand; a.at_node = s.node;
            t.time *= zrng.range(0.25f, 1.0f);
            a.tasks.push_back(t);
            return;
        }
        release(a);
    } else if (h < 222u) {
        std::vector<int> c;
        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].zone == a.zone) c.push_back(int(i));
        if (!c.empty()) { a.at_node = c[size_t(zrng.pick(int(c.size())))]; a.pos = nodes[size_t(a.at_node)].p; }
    }
}

Road road_along(const std::vector<glm::vec3>& points, float limit, bool one_way) {
    struct Way { std::vector<glm::vec3> p; std::vector<float> s; };
    auto w = std::make_shared<Way>();
    for (const glm::vec3& q : points) {
        const float d = w->p.empty() ? 0.0f : glm::distance(glm::vec2(q.x, q.z), glm::vec2(w->p.back().x, w->p.back().z));
        if (!w->p.empty() && d < 0.02f) continue;
        w->s.push_back(w->p.empty() ? 0.0f : w->s.back() + d); w->p.push_back(q);
    }
    Road r;
    if (w->p.size() < 4) return r;
    r.length = w->s.back(); r.limit = limit; r.one_way = one_way;
    r.at = [w, L = r.length](float s, glm::vec3& pos, glm::vec2& dir) {
        s = std::fmod(s, L); if (s < 0.0f) s += L;
        const size_t n = w->p.size() - 1;      // (pieces; the last point is the first)
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(w->s.begin(), w->s.end(), s) - w->s.begin() - 1, 0, ptrdiff_t(n) - 1));
        const float t = std::clamp((s - w->s[i]) / (w->s[i + 1] - w->s[i]), 0.0f, 1.0f);
        pos = glm::mix(w->p[i], w->p[i + 1], t);
        // (its way turns evenly from one piece's to the next's)
        const auto way = [&](size_t k) { const glm::vec3 d = w->p[k % n + 1] - w->p[k % n]; return glm::normalize(glm::vec2(d.x, d.z)); };
        const glm::vec2 here = way(i), other = t < 0.5f ? way(i + n - 1) : way(i + 1);
        dir = glm::normalize(glm::mix(here, 0.5f * (here + other), std::abs(2.0f * t - 1.0f)));
        return true;
    };
    return r;
}

Road roads_along(const std::vector<std::vector<glm::vec3>>& courses, float limit, bool one_way) {
    auto all = std::make_shared<std::vector<Road>>();
    for (const auto& c : courses) if (Road r = road_along(c, limit, one_way); r.at) all->push_back(std::move(r));
    if (all->empty()) return {};
    if (all->size() == 1) return all->front();
    Road out;
    out.limit = limit; out.one_way = one_way;
    float s = 0.0f;
    for (const Road& r : *all) { out.loops.push_back({ s, r.length }); out.length = s + r.length; s = out.length + Road::kApart; }
    out.at = [all, loops = out.loops](float at, glm::vec3& pos, glm::vec2& dir) {
        size_t i = 0; while (i + 1 < loops.size() && at >= loops[i].from + loops[i].length + 0.5f * Road::kApart) ++i;
        return (*all)[i].at(at - loops[i].from, pos, dir);
    };
    return out;
}

void World::set_hikers(bool on) { d_->hikers = on; }

bool World::shift(glm::vec3 d) {
    Impl& w = *d_;
    // (home's own machinery - commuters, buses, the road network, the beach's cars - is never carried: that world stays in home's coordinates)
    if (w.is_replica || w.commute || w.bus_n > 0 || !w.bus_stops.empty() || !w.graph.empty() || !w.bcars.bays.empty()) return false;
    if (d == glm::vec3(0.0f)) return true;
    const glm::vec2 d2(d.x, d.z);
    const auto all = [&](std::vector<glm::vec3>& v) { for (glm::vec3& p : v) p += d; };

    // ---- the site
    w.origin += d;
    for (Node& n : w.nodes) n.p += d;
    for (auto* v : { &w.seats, &w.spots, &w.bays, &w.stops }) for (Place& p : *v) { p.p += d; p.aim += d; }
    for (auto& [name, p] : w.paths) all(p);
    for (Impl::Zone& z : w.zones) z.centre += d;
    for (NoWalk& b : w.no_walk) { b.lo += d2; b.hi += d2; }
    for (Impl::Trail& t : w.trails) for (glm::vec2& p : t.p) p += d2;
    for (World::Camp& c : w.camps) { c.fire += d2; for (glm::vec3& s : c.seats) { s.x += d.x; s.y += d.z; } }      // (a seat: x, z, yaw)
    for (football::Match& m : w.matches) m.origin += d;
    all(w.run_path); all(w.work_sites); all(w.island_hint);
    w.through = nullptr;      // (its road is given again in the new coordinates)
    // (the road is a function: wrapped once, the sum of all the shifts kept beside it)
    if (w.road.at) {
        if (!w.road_moved) {
            w.road_moved = std::make_shared<glm::vec3>(0.0f);
            w.road.at = [at = std::move(w.road.at), off = w.road_moved](float s, glm::vec3& p, glm::vec2& dir) { if (!at(s, p, dir)) return false; p += *off; return true; };
        }
        *w.road_moved += d;
    }
    // ---- who is near, what lies and stands about
    all(w.eyes); all(w.walkers); all(w.make_room); all(w.vs_prev); all(w.peds); all(w.all_w);
    for (Presence& p : w.presence) p.pos += d;
    for (Obstacle& o : w.obstacles) o.pos += d;
    for (World::SceneClear& c : w.scene_clear) { c.lo += d; c.hi += d; }
    for (Impl::BodyAt& b : w.bodies) b.pos += d;
    for (Impl::Src& s : w.srcs) s.p += d;
    for (Threat& t : w.threats_in) t.pos += d;
    for (auto& f : w.falls) f.first += d;
    for (Impl::Closed& c : w.closed) c.p += d2;
    for (Post& p : w.posts) p.at += d;
    for (auto& two : w.post_at) for (Impl::PostAt& p : two) p.pos += d;
    w.keep_at += d; w.local_feet += d; w.companion.target += d;
    w.obs_at.clear(); w.hide_spots.clear(); w.flee_heard_from = glm::vec3(1.0e9f); w.flee_heard_step = -1;
    w.brain.shift(d2);

    // ---- the people and the cars. A walk that was planned (npc/walk_path.h), a path asked of the navmesh and a manoeuvre are planned
    //      again from where they are: they are made in a step or two, and each is a curve in the old coordinates.
    for (Agent& a : w.agents) {
        w.drop_plan(a);
        a.nav_req = 0; a.nav_pts.clear(); a.nav_i = 0; a.nav_wait = a.nav_stuck = 0.0f; a.nav_best = 1e9f; a.nav_tail = false;
        a.man = {}; a.man_ticket = 0; a.man_st = 0;
        a.pos += d; a.aim += d; a.from += d; a.rear += d; a.hk_goal += d2; a.hk_was += d2; a.cm_spot += d; a.cm_work += d;
        a.talk_to += d; a.fight_to += d; a.fight_face += d; a.fight_home += d; a.threat += d; a.safe += d; a.ped_at += d;
        a.call_pos += d; a.call_walk += d; a.depot_cpos += d; a.still_p += d; a.back_still_p += d; a.turn_p += d2; a.turn_fail_p += d2;
        a.recovery_watch.anchor += d2;
        for (Task& t : a.tasks) { t.p += d; t.aim += d; }
        all(a.path);
        for (auto& leg : a.legs) all(leg);
    }
    // ---- what is shown: the same picture, moved
    for (auto* v : { &w.prev, &w.cur, &w.handoff }) for (View& q : *v) { q.pos += d; q.aim += d; }
    for (Impl::Shown& s : w.shown) { s.from += d; s.to += d; }
    for (car_show::State& s : w.car_shown) { s.p += d; s.at += d; }
    if (w.space) { w.space->drop_system(VSys::Traffic); w.space->drop_system(VSys::People); }
    return true;
}

}  // namespace vibe::npc
