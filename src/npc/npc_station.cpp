// npc_station.cpp - THE POLICE STATION (2026-12-13): the police cars' home. npc/station_fleet.h has the geometry (the ways
// made of the place's anchors, one car a bay); this file drives them. Tests: tests/test_station_play.cpp, [station_play].
//
// A police car's `depot` (npc_impl.h Agent):
//   0  on its beat (the course, a call).  Its patrol's clock runs while it cruises; when that is over (station::patrol_s,
//      or after a hunt - depot_due) it asks for a bay and is sent home: depot_go.
//   1  on its way home: THE POLICE OFF THE COURSE's own call (call 1, call_route 1 then 2) - without the siren, and its
//      way does not end at the road's end: the plot's way into its bay is added to it (depot_add_way).
//   2  past the road's end, on the plot (it answers no call from here).
//   3  in its bay (call_route 8): it stands, nobody at the wheel, until its rest is over (station::rest_s) or it is
//      called (World::police_send - the nearest unit to a wanted player is often one in its bay).
//   4  backing out (call_route 9; the rear axle follows station::way_back).
//   5  driving out (call_route 10): station::way_out to the road's end, and from there by the roads - to the call
//      (then call_route 2, as any call off the course), or to its beat (call_route 4, as any way back).
// NO GHOSTING: every metre of it is step_route's driving - what is on its way is followed or waited for (the shared
// space's sweep), the guard has the last word; the ways run along the lanes' middles and through the gateway, so no
// fence is crossed (the test holds them to the place's colliders).
#include "npc/npc_impl.h"

namespace vibe::npc {

namespace {
void append(std::vector<glm::vec3>& path, const std::vector<glm::vec3>& more) {
    for (const glm::vec3& q : more)
        if (path.empty() || glm::distance(glm::vec2(q.x, q.z), glm::vec2(path.back().x, path.back().z)) > 0.4f) path.push_back(q);
}
// The last `cut` metres off a way (it keeps 12 m at least).
void trim_end(std::vector<glm::vec3>& p, float cut) {
    float len = poly_len(p);
    const float keep = std::max(len - cut, std::min(len, 12.0f));
    while (p.size() > 2 && len > keep) {
        const float last = glm::distance(p[p.size() - 2], p.back());
        if (len - last < keep) { p.back() = glm::mix(p[p.size() - 2], p.back(), (keep - (len - last)) / std::max(last, 1e-3f)); break; }
        len -= last; p.pop_back();
    }
}
}  // namespace

void World::set_police_station(const station::Setup& setup) {
    Impl& w = *d_;
    w.stn = setup;
    w.stn_on = setup.plan.ok && !setup.plan.bays.empty();
    w.stn_bays.resize(setup.plan.bays.size());
    w.stn_node = w.stn_beat = -1;
}

void World::station_cars(std::vector<StationCar>& out) const {
    out.clear();
    const Impl& w = *d_;
    for (size_t i = 0; i < w.agents.size(); ++i) {
        const Agent& a = w.agents[i];
        if (a.kind != Kind::Car || a.cls != Police) continue;
        StationCar s; s.id = int(i); s.depot = a.depot; s.bay = w.stn_bays.of(int(i)); s.pos = a.pos; s.yaw = a.yaw;
        out.push_back(s);
    }
}

bool World::station_shift(int id) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.cls != Police) return false;
    if (c.depot == 3) c.depot_t = 1e6f; else c.depot_due = true;
    return true;
}

// Once a step: the road points the station hangs on; whose patrol is over.
void World::Impl::station_tick(float dt) {
    if (!stn_on || graph.empty()) return;
    if (stn_node < 0) {
        float d = 1e9f;
        const int n = graph.nearest(stn.plan.road_end, &d);
        if (n < 0 || d > 30.0f) { stn_node = -2; return; }      // (no road comes to the plot: the cars stay where they are)
        stn_node = n;
        float best = 1e18f;
        for (size_t i = 0; i < graph.size(); ++i) {
            const RoadGraph::Node& g = graph.node(int(i));
            if (g.line != graph_course) continue;
            const float q = glm::distance(g.p, stn.plan.road_end);
            if (q < best) { best = q; stn_beat = int(i); }
        }
    }
    if (stn_node < 0 || stn_beat < 0) return;
    for (size_t i = 0; i < agents.size(); ++i) {
        Agent& c = agents[i];
        if (c.kind != Kind::Car || c.cls != Police || c.post >= 0) continue;      // (a post's car has its post)
        const int me = int(i);
        if (c.gone > 0.0f || c.driverless || c.hidden) { if (c.depot || stn_bays.of(me) >= 0) depot_drop(c); continue; }
        if (c.depot != 0) continue;
        if (stn_bays.of(me) >= 0) stn_bays.give(me);
        if (c.cs != Cruise || c.call != 0 || c.turning || c.out > 0) continue;
        if (c.officer >= 0 && size_t(c.officer) < agents.size() && !agents[size_t(c.officer)].hidden) continue;      // (its officer is out)
        c.depot_t += dt;
        if (c.depot_t < station::patrol_s(me) && !c.depot_due) continue;
        if (!depot_go(c)) c.depot_t = std::max(0.0f, station::patrol_s(me) - 20.0f);      // (no bay free, no way: asked again in 20 s)
    }
}

bool World::Impl::depot_go(Agent& c) {
    const int me = int(&c - agents.data());
    std::vector<int> path; bool partial = false;
    const int from = graph.nearest(c.pos);
    if (from < 0 || !graph.route_toward(from, stn_node, path, partial) || partial || path.size() < 2) return false;
    if (stn_bays.take(me, stn.plan.bays) < 0) return false;
    c.depot = 1; c.depot_due = false; c.depot_call = false; c.depot_t = 0.0f;
    c.call = 1; c.call_t = 0.0f; c.call_pos = stn.plan.road_end; c.call_hold = 0.0f; c.call_rad = 0.0f; c.chase = false;
    c.siren = false; c.lights = false;
    c.call_route = 1; c.call_node = stn_node; c.call_off = 0.0f; c.route_look = 0.0f; c.call_slow = false;
    return true;
}

// Its way by the roads is set (route_off_course): the plot's part after it.
void World::Impl::depot_add_way(Agent& c) {
    const int me = int(&c - agents.data());
    const int bay = stn_bays.of(me);
    const std::vector<glm::vec3> way = bay >= 0 ? station::way_into(stn.plan, bay) : std::vector<glm::vec3>();
    if (way.size() < 2) { depot_drop(c); return; }
    c.depot_road = c.path_len;
    append(c.path, way);
    c.path_len = poly_len(c.path);
    c.call_walks = false;
}

void World::Impl::depot_in_bay(Agent& c) {
    c.depot = 3; c.depot_t = 0.0f; c.depot_call = false;
    c.call = 0; c.call_route = 8; c.siren = false; c.lights = false; c.call_out = false; c.call_walks = false;
    c.speed = 0.0f; c.reverse = false; c.route_held = 0.0f; c.route_lat = c.route_lat_to = 0.0f;
    c.siren_t = 120.0f;
}

void World::Impl::depot_back(Agent& c) {
    const int me = int(&c - agents.data());
    const int bay = stn_bays.of(me);
    std::vector<glm::vec3> back = bay >= 0 ? station::way_back(stn.plan, bay) : std::vector<glm::vec3>();
    if (back.size() < 2) { c.depot_t = 0.0f; return; }
    back.front() = glm::vec3(c.rear.x, back.front().y, c.rear.z);      // (from where its rear axle really is)
    c.path = std::move(back); c.path_len = poly_len(c.path); c.along = 0.0f;
    c.reverse = true; c.speed = 0.0f; c.depot = 4; c.call_route = 9; c.route_held = 0.0f; c.depot_t = 0.0f;
}

void World::Impl::depot_out(Agent& c) {
    std::vector<glm::vec3> way = station::way_out(stn.plan, c.pos, c.yaw);
    c.reverse = false; c.speed = 0.0f;
    if (way.size() < 2) { depot_drop(c); c.call_route = 0; car_leaves(c, 30.0f); return; }
    c.depot_road = poly_len(way);                               // (here: where the plot's part ENDS)
    // (from the road's end by the roads: to the call, or to its beat)
    std::vector<int> path; bool partial = false;
    int to = stn_beat;
    if (c.depot_call) { const int tn = graph.nearest(c.depot_cpos); if (tn >= 0) to = tn; }
    if (graph.route_toward(stn_node, to, path, partial) && path.size() >= 2) {
        std::vector<glm::vec3> pts = graph.lane_points(path);
        if (c.depot_call) {
            const float off_road = glm::distance(glm::vec2(graph.node(to).p.x, graph.node(to).p.z), glm::vec2(c.depot_cpos.x, c.depot_cpos.z));
            trim_end(pts, off_road < 9.0f ? c.depot_coff : 6.0f);
        }
        append(way, pts);
    }
    c.path = std::move(way); c.path_len = poly_len(c.path); c.along = 0.0f;
    c.depot = 5; c.call_route = 10; c.route_held = 0.0f; c.route_home = stn_beat; c.depot_t = 0.0f; c.call_node = to;
    c.route_lat = c.route_lat_to = 0.0f;
    if (c.depot_call) {
        c.call = 1; c.call_pos = c.depot_cpos; c.call_hold = c.depot_chold; c.call_node = to; c.call_off = c.depot_coff;
        c.siren = true; c.lights = false; c.call_walks = false;
    }
}

void World::Impl::depot_drop(Agent& c) {
    const int me = int(&c - agents.data());
    stn_bays.give(me);
    const uint8_t was = c.depot;
    c.depot = 0; c.depot_call = false; c.depot_due = false; c.depot_t = 0.0f;
    if (was == 1 && c.call == 1) {      // (on its way home: that call is over)
        c.call = 0; c.siren = false;
        if (c.cs == OnRoute && c.gone <= 0.0f && !c.driverless) route_back(c); else c.call_route = 0;
    } else if (was >= 2 && c.call_route >= 8) c.call_route = 0;
}

// step_route's part for a car that has to do with the station. True: the step is done (it stands in its bay).
bool World::Impl::depot_step(Agent& c, float dt) {
    const int me = int(&c - agents.data());
    switch (c.depot) {
    case 1:
        if (c.call_route == 2 && c.along > c.depot_road) c.depot = 2;
        break;
    case 3: {
        c.speed = 0.0f; c.pose = Pose::Park; c.hard = false;
        if (space) vs_publish(c);
        c.depot_t += dt;
        if (c.call == 1) c.depot_call = true;
        if (c.depot_call || c.depot_t > station::rest_s(me)) {
            // (not while the lane behind it is taken: the sweep of step_route would hold it half out of its bay)
            depot_back(c);
        }
        return c.depot == 3; }
    case 5:
        if (c.along > c.depot_road) {      // (off the plot: one of the road's again)
            stn_bays.give(me);
            c.depot = 0; c.depot_due = c.depot_call; c.depot_call = false; c.depot_t = 0.0f;
            if (c.call == 1) c.call_route = 2;
            else if (c.call_node != stn_beat) route_back(c);      // (its call was called off on the plot: its way led there - to its beat from here)
            else { c.call_route = 4; c.back_still_p = c.pos; c.back_still_t = 0.0f; }
        }
        break;
    default: break;
    }
    return false;
}

}  // namespace vibe::npc
