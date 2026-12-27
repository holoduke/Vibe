// A BUS STATION BESIDE THE ROAD (2026-12-27, the owner: "add a bus station in front of the airfield, so the bus stop can be removed",
// "make the bus station larger, more buses can stop"). A place of the bus line (npc_people.cpp "THE BUS") whose two stops are not at the
// course's edge but in a yard of their own (World::set_bus_station): for each of the two ways round a line in and a line out per BAY.
// A bus leaves the course where its line in begins - in the lane that waits to turn -, for the first bay that is free: those of its own
// way's platform before the others (none free: it drives on to its next stop). It drives the line as the police drive theirs off the
// course (OnRoute, npc_traffic.cpp step_route: it follows, stops at red lights and for people), stands in its bay like at any stop - as
// long as it takes to keep the line's buses evenly apart (kStationDwell) -, and drives the line out back into the course.
//
// WHERE ITS LINE CROSSES A LANE - out of its bay over the yard's passing lane, over the side road's lanes in (Cross: from `hold` to `over`
// metres along it) - it asks the car parks' director for that ground (npc/park_director.h) and goes in a gap, or when somebody has let
// it in; from then on it is the bus's until it is over. At the end of the line out it is beside the course's lane: it waits there until
// nobody comes up behind in it.
#include "npc/npc.h"
#include "npc/npc_impl.h"
#include "npc/park_director.h"

namespace vibe::npc {

namespace { constexpr float kBusPace = 12.5f; }      // m/s round the course, its stops counted in
namespace { float length_of(const std::vector<glm::vec3>& p) { float l = 0.0f; for (size_t i = 1; i < p.size(); ++i) l += glm::distance(p[i - 1], p[i]); return l; } }

void World::set_bus_station(int place, BusStation s) {
    if (place < 0) return;
    if (d_->bus_stations.size() <= size_t(place)) d_->bus_stations.resize(size_t(place) + 1);
    d_->bus_stations[size_t(place)] = std::move(s);
}

float World::bus_every() const { return d_->road.length / (kBusPace * float(std::max(d_->bus_n, 1))); }
std::vector<World::BusDue> World::bus_due(int place) const {
    std::vector<BusDue> out;
    if (place < 0 || place >= d_->bus_places() || d_->is_replica) return out;
    for (const Agent& c : d_->agents) {
        if (!c.bus || c.gone > 0.0f) continue;
        const int stop = d_->bus_stop_of(place, c.dir); const Impl::BusStop& st = d_->bus_stops[size_t(stop)];
        BusDue d; glm::vec3 p;
        if (d_->road.at(d_->wrap_s(st.s), p, d.way)) d.way *= float(c.dir);
        const bool on_line = c.cs == OnRoute && c.bus_next == stop && (c.call_route == Impl::kBusIn || c.call_route == Impl::kBusAt);
        if (on_line) if (const BusStation::Line* L = d_->station_line(c)) { d.placed = true; d.bay = L->in.back(); }
        if (on_line && c.call_route == Impl::kBusAt) { d.here = true; d.s = std::max(c.bus_wait, 0.0f); }
        else if (on_line) d.s = (c.path_len - c.along) / 6.0f + d_->kStationDwell;
        else d.s = d_->wrap_s((st.s - c.s) * float(c.dir)) / kBusPace + d_->kStationDwell;
        out.push_back(d);
    }
    return out;
}

// The stop of a place with a station, on the way `dir` round: false when the place has none (or none this way).
bool World::Impl::station_stop(BusStop& st) const {
    st.lines.clear();
    if (st.place < 0 || size_t(st.place) >= bus_stations.size()) return false;
    const BusStation& S = bus_stations[size_t(st.place)];
    glm::vec3 kerb(0.0f), first(0.0f); int homes = 0;
    for (const BusStation::Line& L : S.line) {
        if (L.in.size() < 2 || L.out.size() < 2) continue;
        float s = 0.0f, off = 0.0f, dist = 1e9f; glm::vec3 p; glm::vec2 d;
        if (!locate(L.in.front(), -1.0f, s, off, dist) || dist > 12.0f || !road.at(wrap_s(s), p, d)) continue;
        const glm::vec3 w = L.in[1] - L.in[0];
        if ((glm::dot(glm::vec2(w.x, w.z), d) > 0.0f ? 1 : -1) != st.dir) continue;
        if (st.lines.empty()) {
            const glm::vec3 e = L.out[1] - L.out[0];
            st.s = s; st.bay = 0.0f; st.fwd = glm::normalize(glm::vec2(e.x, e.z));
            first = L.in.back();
        }
        st.lines.push_back(&L);
        if (L.home) { kerb += L.in.back(); ++homes; }
    }
    if (st.lines.empty()) return false;
    st.kerb = (homes ? kerb / float(homes) : first) + glm::vec3(-st.fwd.y, 0.0f, st.fwd.x) * S.kerb;      // (the middle of its platform)
    st.kerb.y = S.top - 0.14f;                       // (stop_floor: the platform's top is so much above it)
    return true;
}

// The bay a bus of the station makes for, stands in or has just left: read off where its line ends, where it stands, where its line began.
const World::BusStation::Line* World::Impl::station_line(const Agent& c) const {
    if (size_t(c.bus_next) >= bus_stops.size()) return nullptr;
    const glm::vec3 at = c.path.empty() || c.call_route == kBusAt ? c.pos : c.call_route == kBusIn ? c.path.back() : c.path.front();
    const BusStation::Line* best = nullptr; float bd = 1e30f;
    for (const BusStation::Line* L : bus_stops[size_t(c.bus_next)].lines) if (const float d = glm::distance(L->in.back(), at); d < bd) { bd = d; best = L; }
    return best;
}

// Nobody makes for it or stands in it (another bus; whatever somebody has left there).
bool World::Impl::station_bay_free(const Agent& c, const BusStation::Line& L) const {
    const glm::vec3 b = L.in.back(), e = L.out[1] - L.out[0];
    for (const Agent& o : agents) {
        if (&o == &c || !o.bus || o.gone > 0.0f || o.cs != OnRoute || o.call_route < kBusIn || (o.call_route == kBusOut && o.along > 16.0f)) continue;
        if (const BusStation::Line* l = station_line(o); l && glm::distance(l->in.back(), b) < 1.0f) return false;
    }
    return !space || space->free(vs_box(vs_key_of(c), b, yaw_of(glm::normalize(glm::vec2(e.x, e.z))), vs_box_of(c).hl, vs_box_of(c).hw), 0.4f);
}

// On the course, `to` metres before its line in: true, it has left the course.
bool World::Impl::station_enter(Agent& c, int stop, float to) {
    const BusStop& st = bus_stops[size_t(stop)];
    if (st.lines.empty() || to > std::max(1.5f, std::abs(c.speed) * 0.12f) || c.ov || c.turning || c.round_on) return false;
    const BusStation::Line* L = nullptr;
    for (const BusStation::Line* l : st.lines) if (station_bay_free(c, *l)) { L = l; break; }
    if (!L) { c.bus_last = stop; return false; }      // (full: it does not wait on the road for a bay)
    route_set(c, L->in, 1, 0.0f, false);
    c.call_route = kBusIn; c.bus_next = stop; c.bus_held = 0.0f; c.still_t = c.jam = c.held = 0.0f; c.route_lat = 0.0f;
    return true;
}

// What its own rules allow on the line it drives (step_route asks): v.
float World::Impl::station_speed(Agent& c, float v, float dt) {
    const BusStation::Line* line = station_line(c);
    if (!line) return v;
    const BusStation::Line& L = *line;
    if (c.call_route == kBusAt) return 0.0f;
    const bool in = c.call_route == kBusIn;
    const float left = c.path_len - c.along, sp = std::abs(c.speed);
    const std::vector<BusStation::Cross>& X = in ? L.cross_in : L.cross_out;
    // (metres of the line itself: its way in began where it was when it left the course)
    const float at = in ? length_of(L.in) - left : c.along, yard = X.empty() ? 1e9f : X[in ? 0 : std::min<size_t>(1, X.size() - 1)].over;
    if (in) v = std::min(v, left < 20.0f ? 4.0f : at > yard - 14.0f ? 6.0f : 12.0f);
    else v = std::min(v, c.along < 14.0f ? 3.5f : at < yard ? 5.5f : 12.0f);
    if (space && !X.empty()) {
        ParkDirector& D = space->director();
        const uint32_t me = vs_key_of(c);
        size_t k = 0;
        while (k < X.size() && at >= X[k].over) ++k;
        const ParkDirector::Ground* mine = D.find(me);
        // (what it was given for the crossing before this one is behind it)
        if (mine && (k == X.size() || std::abs(mine->driven - (at - X[k].hold)) > 2.0f)) { D.release(me); mine = nullptr; }
        if (k < X.size()) {
            const BusStation::Cross x = X[k];
            const bool joins = !in && k == 2;      // (into the through lane, where its own runs out: at the road's pace, so it asks as far off as it takes to stop)
            const float before = x.hold - at;
            const auto ground = [&] {
                std::vector<glm::vec3> p;
                for (float d = x.hold; ; d += 1.0f) { glm::vec3 t; p.push_back(poly_at(c.path, std::min(c.along + std::min(d, x.over) - at, c.path_len), t)); if (d >= x.over) break; }
                // (over the road: its true width, which the traffic's outline of it is not, and a hand's breadth - who waits there stands clear of its corners as it swings round)
                const bool yard = !in && k == 0;
                return ParkDirector::sweep(p, false, vs_box_of(c).hl + (yard ? 0.0f : 0.3f), yard ? vs_box_of(c).hw : 1.5f);
            };
            if (mine && mine->moving) D.moving(me, -before, ground);
            else if (before < (joins ? sp * sp / 3.6f + 8.0f : ParkDirector::kAsk)) {
                const float stops_in = sp * sp / 4.0f + 0.6f;
                // (out of its bay: only when all of that ground is empty, as out of any bay. Into the road: in a gap, or when somebody lets it in)
                if (!D.ask(me, std::max(before, 0.0f), ground, in || k > 0)) v = std::min(v, std::sqrt(2.0f * 1.8f * std::max(before - 0.3f, 0.0f)));
                else if (before < stops_in) D.moving(me, -before, ground);
            }
            // (the crossing after this one is not its own yet)
            for (size_t j = k + 1; j < X.size(); ++j) v = std::min(v, std::sqrt(2.0f * 1.8f * std::max(X[j].hold - at - 0.3f, 0.0f)));
        }
    }
    return v;
}

// Each step on its lines, after it has moved.
void World::Impl::station_step(Agent& c, float dt) {
    const BusStation::Line* L = station_line(c);
    if (!L) { c.call_route = 4; return; }            // (no such station any more: back to the course)
    BusStop& st = bus_stops[size_t(c.bus_next)];
    const float left = c.path_len - c.along;
    if (c.call_route == kBusIn) {
        if (left > 0.7f || std::abs(c.speed) > 0.3f) return;
        if (space) space->director().release(vs_key_of(c));
        c.call_route = kBusAt; c.speed = 0.0f; c.route_held = 0.0f;
        // when it goes: one after another, a lap's share apart
        const float apart = road.length / (kBusPace * float(std::max(bus_n, 1)));
        st.due = std::clamp(st.due + apart, clock + kStationDwell, clock + kStationHold);
        c.bus_wait = st.due - clock; c.bus_dwell = 0.0f; c.bus_at = c.bus_next;
    } else if (c.call_route == kBusAt) {
        c.speed = 0.0f; c.route_held = 0.0f;
        if (bus_stands(c, dt)) return;
        bus_depart(c);
        route_set(c, L->out, 1, 0.0f, false);
        c.call_route = kBusOut; c.bus_push = 0.0f;
    } else if (left < 4.0f) {
        float s = 0.0f, g = 0.0f, d = 1e9f;
        if (!locate(c.pos, -1.0f, s, g, d)) return;
        if (space) space->director().release(vs_key_of(c));
        c.dir = st.dir; c.s = s; c.lat = g * float(c.dir) - road.swing(s, c.dir); c.lat_cmd = std::clamp(c.lat, -kLane, kLane + 2.0f);
        c.cs = Cruise; c.call_route = 0; c.decided = true; c.reverse = false; c.ov = 0; c.held = c.jam = c.bus_held = c.bus_push = 0.0f; c.path.clear();
    }
}

}  // namespace vibe::npc
