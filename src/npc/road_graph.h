#pragma once
// THE ROAD GRAPH (2026-12-01): every road of the world as one network to plan a drive on - the
// course, the castle lane, the south highway, its interchange's ramps, the side roads to the tower
// and the hospital (src/engine/highway.cpp lines) - for whatever has to get from one place to
// another by road and not just round the course (npc/medic.h: the ambulances, npc/quarry.h: the lorries).
//
// It is given the lines as plain point lists (no engine, no globe, no physics: vibe_core) and makes
//   nodes   the lines' points, thinned to about `step` metres;
//   edges   along each line (both ways, or only in its own order for a one-way line), and at every
//           line's open end that TOUCHES another road (its end point within the two asphalt half
//           widths + 1.5 m of the other's centre line, and within 3.5 m in height: a flyover is not
//           met) a TURN for each way along the other road that is not a U-turn: a curve sampled every
//           ~1.5 m from the end along a cubic Bezier whose tangents meet at the foot of the end on the
//           other's centre line, to a point on it 10 m (a square T) .. 30 m (a merge) from the foot -
//           the drawn junction's own shape, so a route never leaves the asphalt (2026-12-01: before,
//           an end was joined to the nearest NODE of any line within 25 m, else 160 m - the side roads'
//           far ends at their car parks' gates were joined across the land to the highway 70 m away,
//           and a T was a square corner that the drives' smoothing cut over the verge). An end that
//           touches the other road's END is joined straight to it (a road that goes on as another).
//           An end that touches nothing stays open: no joins by nearness across the land.
// route() is Dijkstra over the lengths; lane_points() turns a route into points on the right-hand
// lane (each line's own lane offset: a one-lane ramp drives on its middle; along a turn the offset
// goes over from the one road's to the other's).
// off_road() is the check (tests, VIBE_LOG_MEDIC): how far any edge comes outside every road's asphalt.
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::npc {

class RoadGraph {
public:
    struct LineIn {
        std::vector<glm::vec3> pts;
        bool  closed = false;          // the last point joins the first (the course)
        bool  oneway = false;          // only in the order of its points (a ramp)
        float lane = 1.8f;             // metres from the middle to the right-hand lane's middle
        float half_w = 3.0f;           // the asphalt's half width (m): where a road can be met, the check
        // NOT A ROAD BUT A WAY (2026-12-27, the hotel's junction): how one drives through a junction with several lanes each way,
        // from one road's lane to another's. A route that has both its ends on its way takes these points between them (lane_points).
        bool  way = false;
    };
    struct Node { glm::vec3 p{0.0f}; int line = -1; float lane = 1.8f; };

    void build(const std::vector<LineIn>& lines, float step = 8.0f);
    bool empty() const { return nodes_.empty(); }
    size_t size() const { return nodes_.size(); }
    int    lines() const { return int(lines_.size()); }      // (a node with a line past these is of a turn from one road on to another)
    const Node& node(int i) const { return nodes_[size_t(i)]; }
    // The node nearest to p (on the ground plan); -1 when there are none. `d`: how far.
    int  nearest(glm::vec3 p, float* d = nullptr) const;
    // The shortest way from node `from` to node `to` (both in it); false when there is none.
    // An optional obstruction excludes road segments within its radius for this search only.
    struct Obstruction { glm::vec3 at; float radius; };
    bool route(int from, int to, std::vector<int>& path, float* length = nullptr,
               const Obstruction* avoid = nullptr) const;
    // The same, but when `to` cannot be reached by legal edges, the way to the reachable road point nearest to it
    // (`partial` true; logged). Never a step off the roads: a vehicle with no legal way stops at the end of this
    // and waits / gives its job on (medic.cpp, quarry.cpp) - it does not drive across the land. False only for bad nodes.
    bool route_toward(int from, int to, std::vector<int>& path, bool& partial, float* length = nullptr) const;
    // The way the line runs at node i (unit), whether it is driven that way only, and half its asphalt's width.
    glm::vec2 way(int i) const;
    bool  oneway(int i) const { const int l = nodes_[size_t(i)].line; return l >= 0 && size_t(l) < lines_.size() && lines_[size_t(l)].oneway; }
    float half_width(int i) const { const int l = nodes_[size_t(i)].line; return l >= 0 && size_t(l) < lines_.size() ? lines_[size_t(l)].half_w : 3.0f; }
    // HOW FAR IT IS TO ONE PLACE from every road point (m; 1e9: no way): one search outward from it, whoever asks - and as many points at a
    // time as `step` is given, so that no frame waits for it. step: true when it is done.
    class Reach {
    public:
        int  to = -1; bool done = false;
        std::vector<float> m;
        void start(const RoadGraph& g, int node);
        bool step(const RoadGraph& g, int nodes);
    private:
        std::vector<std::pair<float, int>> q_;
    };
    // The route's points moved onto the right-hand lane (a car's way along it).
    std::vector<glm::vec3> lane_points(const std::vector<int>& path) const;
    // How many separate pieces the network is in (tests, logs: 1 is what it should be).
    int  components() const;
    int  joins() const { return joins_; }              // (line ends joined to another road)
    int  turns() const { return turns_; }              // (turn curves made at them)
    // Every edge sampled every `step` m: the most any sample lies outside the asphalt of every line
    // (metres beyond the nearest edge; 0 when all are on a road), and where.
    float off_road(glm::vec3* where = nullptr, float step = 1.0f) const;
    // How far p lies outside the asphalt of every line (metres; negative: that far inside the nearest edge).
    float off_road_at(glm::vec3 p) const;
    // A line per line end: joined to what, where, which turns (logs).
    const std::string& describe_joins() const { return join_log_; }
    // Routes planned and how they went (logs: VIBE_LOG_MEDIC, VIBE_LOG_ROADFIT, and a warning for every route that could
    // not be found): route() counts them; a step against a one-way line is counted as `backwards` (0 by construction -
    // the check). take_route_log() hands over the lines written since the last call (no legal route from .. to ..).
    int  routes() const { return routes_; }
    int  no_routes() const { return no_route_; }
    int  backwards_steps() const { return backwards_; }
    std::string take_route_log() const { std::string s; s.swap(route_log_); return s; }
    // Steps of `path` that go against a one-way line's order.
    int  backwards(const std::vector<int>& path) const;

private:
    struct Edge { int to; float len; };
    struct Ln { std::vector<glm::vec3> pts; bool closed = false; float half_w = 3.0f; bool oneway = false; };
    std::vector<Node> nodes_;
    std::vector<std::vector<Edge>> adj_, back_;        // (back_: who leads to it)
    std::vector<Ln> lines_;
    std::vector<std::vector<glm::vec3>> ways_;         // (LineIn::way)
    void take_ways(std::vector<glm::vec3>& lane) const;
    int joins_ = 0, turns_ = 0;
    std::string join_log_;
    mutable int routes_ = 0, no_route_ = 0, backwards_ = 0;
    mutable std::string route_log_;
};

}  // namespace vibe::npc
