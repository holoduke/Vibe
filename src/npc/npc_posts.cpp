// npc_posts.cpp - THE POSTS OF THE POLICE AND THE SOLDIERS (2027-01-01; npc/posts.h has the list). A post's car is a police car of the world
// (Cls::Police) with a crew of two; what it does between calls is here, how it drives to one and stands there is npc_traffic.cpp's.
//
//   posted            it stands on the verge by its road, no lights, its crew beside it. To the rest of the world that is the state every
//                     unit is in at a scene (`call` 2, held for good): the traffic passes it, nobody drives it, the guard keeps off it.
//   sent from it      (World::police_send -> police_go) a place within kPostWalk: the two go there on foot. Further: they run back to the car
//                     and get in (`next_on`, call 3) and only then does it leave (post_leave), siren and lights on.
//   after the call    it drives back (`quiet`: call 1, no siren, like anybody) and stands at its post again (post_arrived). Until then it can
//                     be sent from wherever it is.
//   where it stands   looked for once, when the roads are there: near the place the list says, clear of junctions, mouths, bus stops, walls and
//                     the ways people walk (post_find).
// Every post's car has its number for the whole session; shot empty or taken, it comes back out of sight and drives to its post.
// Tests: tests/test_posts.cpp, [posts].
#include "npc/npc_impl.h"
#include "npc/officer_scene.h"

namespace vibe::npc {

namespace {
constexpr float kPostFar = 330.0f;       // m: its car stands by the road nearest to it, this far off at the most
constexpr float kPostWalk = 60.0f;       // m: to a place this near they go on foot
constexpr float kPostAsphalt = 1.2f;     // m the car's middle stands past the edge of a road that is not the course
constexpr float kCourseHalf = 5.5f;      // m: half the course's asphalt at home
constexpr float kJunctionFar = 48.0f, kJunctionNear = 22.0f;      // m clear of every other road: first this far (turning lanes, zebras), else this
constexpr float kJunctionWide = 115.0f;  // ... by a highway: it is wider that long before a junction
constexpr float kPostAt = 9.0f;          // m from its place: it is there
glm::vec2 way_of(float yaw) { return { std::sin(yaw), -std::cos(yaw) }; }
float flat(glm::vec3 a, glm::vec3 b) { return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)); }
float to_segment(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 d = b - a;
    const float l = glm::dot(d, d);
    return glm::distance(p, a + d * (l > 1e-6f ? std::clamp(glm::dot(p - a, d) / l, 0.0f, 1.0f) : 0.0f));
}
}  // namespace

void World::set_posts(std::vector<Post> posts) {
    if (posts.size() > size_t(kMaxPosts)) posts.resize(size_t(kMaxPosts));
    d_->posts = std::move(posts);
}
const std::vector<Post>& World::posts() const { return d_->posts; }

// May a car stand there, and its crew beside it?
bool World::Impl::post_fits(const Agent& c, glm::vec3 p, glm::vec2 f) const {
    const glm::vec2 r(-f.y, f.x), at(p.x, p.z);
    // (something stands there: seen from the road's own height - the land under a street lies lower, and its paving is no wall)
    const auto built = [&](glm::vec3 q, float w) { q.y = std::max(q.y, p.y); return solid && solid(q, w); };
    for (float a : { -2.6f, 0.0f, 2.6f }) {
        glm::vec3 q(p.x + f.x * a, p.y, p.z + f.y * a);
        if (ground_h) { const float y = ground_h(q.x, q.z); if (std::abs(y - p.y) > 0.7f) { ++post_no[1]; return false; } q.y = y; }
        if (built(q, 1.3f)) { ++post_no[2]; return false; }
    }
    for (float a : { 2.3f, -0.7f }) {
        glm::vec3 q(p.x + r.x * 2.5f + f.x * a, p.y, p.z + r.y * 2.5f + f.y * a);
        if (ground_h) { const float y = ground_h(q.x, q.z); if (std::abs(y - p.y) > 0.9f) { ++post_no[1]; return false; } q.y = y; }
        if (built(q, 0.35f)) { ++post_no[2]; return false; }
    }
    if (built(glm::vec3(p.x + f.x * 6.0f - r.x * 0.8f, p.y, p.z + f.y * 6.0f - r.y * 0.8f), 1.1f)) { ++post_no[2]; return false; }      // (the way out, to the road: a railing's end, a lamp)
    if (space && !space->free(vs_box(vs_key_of(c), p, yaw_of(f), 2.8f, 1.1f))) { ++post_no[3]; return false; }
    for (const Node& n : nodes) {            // (nobody's way runs through it)
        const glm::vec2 a(n.p.x, n.p.z);
        if (std::abs(n.p.y - p.y) > 2.5f || glm::distance(a, at) > 60.0f) continue;
        for (int k : n.adj) { const glm::vec3& b = nodes[size_t(k)].p; if (to_segment(at, a, glm::vec2(b.x, b.z)) < 2.0f) { ++post_no[4]; return false; } }
    }
    return true;
}

float World::Impl::call_lat(const Agent& c) const {
    if (c.post < 0 || size_t(c.post) >= post_at.size() || !(c.posted || c.quiet)) return kCallLat;
    const PostAt& p = post_at[size_t(c.post)][size_t(post_side[size_t(c.post)])];
    return p.ok && p.course ? p.lat : kCallLat;
}

// Where post `p`'s car stands for who drives `dir` (+1: along the road's line).
World::Impl::PostAt World::Impl::post_find(const Agent& c, const Post& p, int dir, bool course) const {
    PostAt at; at.course = course; at.dir = dir;
    const auto take = [&](glm::vec3 q, glm::vec2 f) { at.ok = true; at.pos = q; at.yaw = yaw_of(f); if (ground_h) at.pos.y = std::max(at.pos.y - 0.3f, std::min(at.pos.y, ground_h(q.x, q.z))); };
    if (course) {
        const float out = graph.empty() || !road.loops.empty() ? kCallLat : kCourseHalf + kPostAsphalt;      // (a quarter's street: at its kerb)
        float s = 0.0f, g = 0.0f, d = 1e9f;
        const float straight = road.loops.empty() ? 0.94f : 0.86f;      // (a quarter's street bends all the way round, and is driven slowly)
        if (!locate(p.at, -1.0f, s, g, d)) return at;
        for (const float apart : { kJunctionWide, kJunctionFar, kJunctionNear + 2.0f })
        for (int k = 0; k < 40 && !at.ok; ++k) {
            const float sk = wrap_s(s + 8.0f * float((k + 1) / 2) * (k & 1 ? 1.0f : -1.0f));
            glm::vec3 q, qa, qb; glm::vec2 w, wa, wb;
            if (!road.at(sk, q, w) || !road.at(wrap_s(sk - 20.0f), qa, wa) || !road.at(wrap_s(sk + 20.0f), qb, wb) || glm::dot(wa, wb) < straight) { ++post_no[0]; continue; }
            if (site && (road_apart(sk, s_in) < 60.0f || road_apart(sk, s_out) < 60.0f)) continue;
            bool clear = road.swing(wrap_s(sk - 15.0f), dir) <= 0.0f && road.swing(wrap_s(sk + 15.0f), dir) <= 0.0f;
            for (const BusStop& b : bus_stops) clear &= road_apart(sk, b.s) > 45.0f;
            if (!graph.empty()) for (size_t i = 0; i < graph.size() && clear; ++i) {      // (no other road comes out there)
                const RoadGraph::Node& n = graph.node(int(i));
                clear = n.line == graph_course || std::abs(n.p.y - q.y) > 5.0f || flat(n.p, q) > apart;
            }
            if (!clear) { ++post_no[0]; continue; }
            const glm::vec2 f = w * float(dir);
            q += glm::vec3(-f.y, 0.0f, f.x) * out;
            if (!post_fits(c, q, f)) continue;
            take(q, f); at.s = sk; at.lat = out;
        }
        return at;
    }
    // (the road points near it, the nearest first: not only the nearest road's - that can be a short ramp with no place beside it)
    std::vector<std::pair<float, int>> by;
    for (size_t i = 0; i < graph.size(); ++i) {
        const RoadGraph::Node& n = graph.node(int(i));
        if (n.line == graph_course || n.line < 0) continue;
        if (const float d = flat(n.p, p.at); d < kPostFar) by.push_back({ d, int(i) });
    }
    std::sort(by.begin(), by.end());
    if (by.size() > 120) by.resize(120);
    for (const float apart : { kJunctionFar, kJunctionNear })
    for (size_t k = 0; k < by.size() && !at.ok; ++k) {
        const int i = by[k].second, line = graph.node(i).line;
        if (dir < 0 && graph.oneway(i)) continue;
        if (i < 1 || size_t(i) + 1 >= graph.size() || graph.node(i).line != line || graph.node(i - 1).line != line || graph.node(i + 1).line != line) continue;
        const RoadGraph::Node& n = graph.node(i);
        bool clear = true;
        const float room = apart > kJunctionNear && graph.half_width(i) > 4.8f ? kJunctionWide : apart;
        for (size_t j = 0; j < graph.size() && clear; ++j) clear = graph.node(int(j)).line == line || std::abs(graph.node(int(j)).p.y - n.p.y) > 5.0f || flat(graph.node(int(j)).p, n.p) > room;
        if (!clear) { ++post_no[0]; continue; }
        const glm::vec2 f = graph.way(i) * float(dir);
        const float lat = graph.half_width(i) + kPostAsphalt;
        const glm::vec3 q = n.p + glm::vec3(-f.y, 0.0f, f.x) * lat;
        if (!post_fits(c, q, f)) continue;
        take(q, f); at.node = i; at.lat = lat;
    }
    return at;
}

// The cars and their crews (populate: after everybody, so that nobody's number changes). They are nowhere yet: post_tick puts them there.
void World::Impl::posts_make() {
    post_at.clear(); posts_found = false; post_t = 0.0f;
    for (size_t i = 0; i < posts.size() && road.at && road.length > 200.0f && int(agents.size()) + 3 <= kMaxAgents; ++i) {
        const int me = int(agents.size());
        Agent c; c.kind = Kind::Car; c.cs = Cruise; c.pose = Pose::Park; c.look = uint8_t(uint32_t(me) * 7u); c.post = int(i);
        make_driver(c, int(Police));
        c.hidden = true; c.gone = 1e9f; c.posted = true; c.speed = 0.0f;
        c.pos = posts[i].at - glm::vec3(0.0f, 20000.0f, 0.0f); c.rear = c.pos;
        c.officer = me + 1; c.mate = me + 2;
        agents.push_back(c);
        for (int k = 0; k < 2; ++k) {
            Agent a; a.kind = Kind::Person; a.role = Officer; a.hidden = true; a.cm_place = me; a.cm_state = 0; a.cm_seat = k ? 1 : -1; a.pos = c.pos;
            agents.push_back(a);
        }
        post_dress(agents[size_t(me)]);
    }
}

void World::Impl::post_dress(Agent& c) {
    const int me = int(&c - agents.data());
    const Response type = c.post >= 0 && size_t(c.post) < posts.size() ? posts[size_t(c.post)].type : Response::Patrol;
    c.look = type == Response::Armour ? kArmourLook : type == Response::MilitaryPolice ? kMilitaryLook : car_look(kSaloon, uint8_t(me * 7));
    c.accel = type == Response::Armour ? 1.65f : 2.2f; c.gap_t = type == Response::Armour ? 1.65f : 1.3f;
    for (int id : { c.officer, c.mate }) {
        if (id < 0 || size_t(id) >= agents.size()) continue;
        const uint32_t h = uint32_t(id) * 2654435761u >> 24;
        agents[size_t(id)].look = type == Response::Patrol ? uint8_t((h & 0x8Fu) | (uint32_t(Dress::Garrison) << 4) | kLookPolice) : uint8_t(h & 7u);
    }
}

glm::vec3 World::Impl::post_spot(const Agent& c, bool mate) const {
    const glm::vec2 f = way_of(c.yaw), r(-f.y, f.x);
    for (float side : { 2.5f, 1.9f }) {
        glm::vec3 p = c.pos + glm::vec3(r.x, 0.0f, r.y) * side + glm::vec3(f.x, 0.0f, f.y) * (mate ? -0.7f : 2.3f);
        if (ground_h) p.y = ground_h(p.x, p.z);
        if (side < 2.0f || (std::abs(p.y - c.pos.y) < 1.0f && !(solid && solid(p, 0.35f)))) return p;
    }
    return c.pos;
}

bool World::Impl::crew_in(const Agent& c) const {
    for (int id : { c.officer, c.mate }) {
        if (id < 0 || size_t(id) >= agents.size()) continue;
        const Agent& a = agents[size_t(id)];
        if (a.role != Officer || a.cm_place != int(&c - agents.data())) continue;
        if (a.cm_state == kOfficerDown || a.gone > 0.0f) { if (id == c.officer) return false; continue; }      // (nobody at its wheel; the other one: it goes without him)
        if (a.cm_state != 0) return false;
    }
    return true;
}

int World::Impl::post_mine(const Agent& c) const {
    if (c.post < 0 || size_t(c.post) >= post_at.size()) return -1;
    for (int k = 0; k < 2; ++k) if (const PostAt& p = post_at[size_t(c.post)][size_t(k)]; p.ok && flat(p.pos, c.pos) < kPostAt) return k;
    return -1;
}
bool World::Impl::at_post(const Agent& c) const { return post_mine(c) >= 0; }

bool World::Impl::locate_own(const Agent& c, glm::vec3 p, float& s, float& goff, float& d) const {
    if (road.loops.empty() || !road.at) return locate(p, -1.0f, s, goff, d);
    const auto& l = road.loop_of(c.s);
    float best = l.from, bd = 1e30f;
    const auto probe = [&](float at) { glm::vec3 q; glm::vec2 w; if (road.at(wrap_s(at), q, w)) if (const float x = flat(q, p); x < bd) { bd = x; best = at; } };
    for (float at = l.from; at < l.from + l.length; at += 10.0f) probe(at);
    for (float at = best - 5.0f, e = best + 5.0f; at <= e; at += 1.0f) probe(at);
    glm::vec3 q; glm::vec2 w;
    if (!road.at(wrap_s(best), q, w)) return false;
    const glm::vec2 rel(p.x - q.x, p.z - q.z);
    s = wrap_s(best + glm::dot(rel, w)); goff = glm::dot(rel, glm::vec2(-w.y, w.x)); d = bd;
    return true;
}

// Standing there from now on.
void World::Impl::post_hold(Agent& c) {
    const glm::vec2 f = way_of(c.yaw), r(-f.y, f.x);
    c.posted = true; c.quiet = false; c.next_on = false; c.chase = false; c.depot_due = false;
    c.call = 2; c.call_t = 0.0f; c.call_hold = 1e9f; c.call_rad = 0.0f; c.call_walks = false;
    c.call_pos = c.pos + glm::vec3(r.x, 0.0f, r.y) * 8.0f + glm::vec3(f.x, 0.0f, f.y) * 2.0f;      // (which way they walk round the car: step_officer)
    c.siren = false; c.lights = false;
}

// Put there, out of nothing: when the world is made, and where nobody sees it.
void World::Impl::post_put(Agent& c, const PostAt& p) {
    const glm::vec2 f = way_of(p.yaw);
    c.hidden = false; c.gone = 0.0f; c.driverless = false; c.abandoned = 0.0f; c.pose = Pose::Park; c.speed = 0.0f; c.reverse = false; c.ov = 0; c.turning = false; c.turn.on = false;
    c.pos = p.pos; c.yaw = p.yaw; c.steer = 0.0f; c.rear = c.pos - glm::vec3(f.x, 0.0f, f.y) * (kWheelbase * 0.5f);
    if (p.course) { c.cs = Cruise; c.call_route = 0; c.s = p.s; c.dir = p.dir; c.lat = c.lat_cmd = p.lat; c.call_s = p.s; }
    else {
        c.cs = OnRoute; c.call_route = 3; c.call_node = p.node; c.route_lat = c.route_lat_to = 0.0f; c.route_held = 0.0f;
        c.path = { c.pos - glm::vec3(f.x, 0.0f, f.y) * 8.0f, c.pos }; c.path_len = poly_len(c.path); c.along = c.path_len;
    }
    post_hold(c);
    c.show_snap = true;
    for (int id : { c.officer, c.mate }) if (id >= 0 && size_t(id) < agents.size()) crew_put(c, agents[size_t(id)]);
}

// One of them, standing by it.
void World::Impl::crew_put(const Agent& c, Agent& a) {
        a.gone = 0.0f; a.hidden = false; a.car = -1; a.act = 0; a.act_t = 0.0f; a.item = a.manner = a.style = 0; a.mood = Mood::Calm; a.gun_out = false;
        a.fight = a.fight_back = a.talk_hold = false; a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
        a.pos = a.cm_spot = post_spot(c, a.cm_seat == 1); a.yaw = wrap_pi(c.yaw - 1.5707963f);
        a.cm_state = 3; a.cm_leg = 1; a.cm_t = float(int(&a - agents.data()) % 17); a.show_snap = true;
}

void World::Impl::post_arrived(Agent& c) {
    if (planner.logging()) { char b[120]; std::snprintf(b, sizeof(b), "[post] unit %d is at its post again: %s", int(&c - agents.data()), posts[size_t(c.post)].name.c_str()); planner.say(b); }
    post_hold(c);
}

// Called off, or done on foot beside its car: to their places again, nobody gets in.
bool World::Impl::post_resume(Agent& c) {
    if (c.post < 0 || c.call != 3 || c.next_on || c.driverless || !at_post(c)) return false;
    const glm::vec2 f = way_of(c.yaw), r(-f.y, f.x);
    post_hold(c);
    c.call_t = 2.0f;
    for (int id : { c.officer, c.mate }) {
        if (id < 0 || size_t(id) >= agents.size()) continue;
        Agent& a = agents[size_t(id)];
        if (a.cm_state != 2 && a.cm_state != 3 && a.cm_state != 4) continue;      // (in it, or at its door: he sits down and gets out again)
        a.cm_spot = post_spot(c, a.cm_seat == 1); a.cm_state = 2; a.cm_t = 0.0f; a.mood = Mood::Calm; a.manner = a.style = a.item = 0; a.gun_out = false;
        a.cm_leg = glm::dot(glm::vec2(a.pos.x - c.pos.x, a.pos.z - c.pos.z), r) > 1.0f ? 1 : 0;
    }
    return true;
}

// To a place close by, from where they stand: on foot (the car stays, its lights on).
void World::Impl::post_afoot(Agent& c, glm::vec3 pos, float hold_s, float radius) {
    const glm::vec2 f = way_of(c.yaw), r(-f.y, f.x), to(pos.x - c.pos.x, pos.z - c.pos.z);
    c.posted = false; c.next_on = false; c.chase = false; c.call_walks = false;
    c.call = 2; c.call_t = 1.6f; c.call_hold = hold_s; c.call_pos = pos; c.call_rad = std::max(radius, 0.0f);
    c.lights = true; c.siren = false;
    for (int id : { c.officer, c.mate }) {
        if (id < 0 || size_t(id) >= agents.size()) continue;
        Agent& a = agents[size_t(id)];
        if (a.cm_state != 2 && a.cm_state != 3 && a.cm_state != 4) continue;      // (in it, or at its door: he gets out as at any scene)
        a.cm_spot = scene_goal(c, a.pos, a.cm_seat == 1); a.cm_state = 2; a.cm_t = 0.0f; a.mood = Mood::Calm; a.manner = a.style = 0; a.item = a.gun_out ? uint8_t(Item::Pistol) : uint8_t(0);
        const float there = glm::dot(to, r), he = glm::dot(glm::vec2(a.pos.x - c.pos.x, a.pos.z - c.pos.z), r);
        a.cm_leg = there * he > 0.0f && std::abs(there) > 1.6f ? 1 : 2;           // (past the car's nose or its tail when it is on the other side)
    }
}

// Where he stands at the scene: toward the place as far as a person can walk, the second of a crew a little beside the first.
glm::vec3 World::Impl::scene_goal(const Agent& c, glm::vec3 from, bool mate) const {
    const auto on_ground = [&](glm::vec3 p) { p.y = ground_h ? ground_h(p.x, p.z) : c.pos.y; return p; };
    glm::vec3 at = c.call_pos;
    if (mate) { const glm::vec2 d(at.x - from.x, at.z - from.z); if (const float l = glm::length(d); l > 1.0f) at += glm::vec3(-d.y, 0.0f, d.x) * (1.7f / l); }
    return on_ground(officer_goal(from, at, c.call_rad, [&](glm::vec3 p, glm::vec3 prev) {
        const float y = ground_h ? ground_h(p.x, p.z) : p.y, y0 = ground_h ? ground_h(prev.x, prev.z) : prev.y;
        if (std::abs(y - y0) > kOfficerStep) return false;
        return !(solid && solid(glm::vec3(p.x, y, p.z), 0.35f));
    }));
}

// Its place in the world again (respawn): at its post, as soon as nobody sees it come. False: it has none, it patrols.
bool World::Impl::post_again(Agent& c) {
    if (!posts_found || c.post < 0 || size_t(c.post) >= post_at.size()) return false;
    const auto& P = post_at[size_t(c.post)];
    const PostAt& p = P[size_t(post_side[size_t(c.post)])];
    if (!p.ok) return false;
    const glm::vec2 f = way_of(p.yaw);
    if (watched(p.pos, 250.0f) || (space && !space->free(vs_box(vs_key_of(c), p.pos, yaw_of(f), 2.8f, 1.1f)))) { c.gone = 5.0f; c.hidden = true; return true; }
    Agent n; n.kind = Kind::Car; n.post = c.post; n.officer = c.officer; n.mate = c.mate; n.look = c.look; n.post_cool = 5.0f;
    c = n;
    make_driver(c, int(Police));
    for (int id : { c.officer, c.mate }) if (id >= 0 && size_t(id) < agents.size()) agents[size_t(id)].cm_seat = id == c.mate ? 1 : -1;
    post_dress(c);
    post_put(c, p);
    return true;
}

// The crew sits and it is asked for: off.
void World::Impl::post_leave(Agent& c) {
    const float left = c.call_t;
    c.next_on = false; c.posted = false; c.quiet = false; c.call = 0; c.lights = false; c.back_still_t = 0.0f;
    if (police_go(c, c.next_pos, c.next_hold, c.next_off, c.next_rad)) return;
    post_hold(c);                            // (no way there: it stays. The centre sees a free unit again)
    c.call_t = left;
}

// The way to its post by the roads: on the side of the road it comes up, if a car can stand there; `ease`: how far beside the lane it ends.
bool World::Impl::post_way(const Agent& c, int from, std::vector<int>& path, float& ease) const {
    path.clear(); ease = 1.5f;
    if (c.post < 0 || size_t(c.post) >= post_at.size() || from < 0) return false;
    const auto& P = post_at[size_t(c.post)];
    bool fits = false;
    for (int k = 0; k < 2; ++k) {
        bool partial = false; std::vector<int> q;
        if (!P[size_t(k)].ok || P[size_t(k)].node < 0 || (fits && k)) continue;
        if (!graph.route_toward(from, P[size_t(k)].node, q, partial) || partial || q.size() < 2) continue;
        const glm::vec3 d = graph.node(q.back()).p - graph.node(q[q.size() - 2]).p;
        const bool its = (glm::dot(glm::vec2(d.x, d.z), graph.way(q.back())) >= 0.0f) == (k == 0);
        if (its || path.empty()) { path = std::move(q); fits = its; ease = its ? P[size_t(k)].lat - graph.node(path.back()).lane : 1.5f; }
    }
    return path.size() >= 2;
}

// Nothing to do and not at its post: there.
bool World::Impl::post_back(Agent& c) {
    if (c.post < 0 || size_t(c.post) >= post_at.size() || c.driverless) return false;
    const auto& P = post_at[size_t(c.post)];
    if (!P[0].ok && !P[1].ok) return false;
    const auto set_out = [&](const PostAt& p) {
        c.call = 1; c.call_t = 0.0f; c.call_pos = p.pos; c.call_hold = 1e9f; c.call_off = 0.0f; c.call_rad = 0.0f; c.call_walks = false; c.call_slow = false; c.chase = false;
        c.quiet = true; c.posted = false; c.siren = false; c.lights = false; c.call_out = false; c.post_cool = 20.0f;
    };
    if (P[0].course || P[1].course) {
        if (c.cs != Cruise) return false;      // (off the course: back on to it first - route_back)
        const PostAt& p = P[size_t(post_side[size_t(c.post)])];
        if (std::abs(sdiff(p.s, c.s)) > 1e5f) return false;      // (another circuit)
        set_out(p); c.call_s = p.s; c.post_dir = p.dir; c.call_route = 0;
        return true;
    }
    const PostAt& p = P[0].ok ? P[0] : P[1];
    if (c.cs == Cruise) { set_out(p); c.call_node = p.node; c.call_route = 1; c.route_look = 0.0f; c.post_dir = 0; return true; }
    if (c.cs != OnRoute) return false;
    std::vector<int> path; float ease = 0.0f;
    if (!post_way(c, graph.nearest(c.pos), path, ease)) return false;
    set_out(p); c.call_node = path.back(); c.post_dir = 0;
    route_go(c, graph.lane_points(path), 0.0f, ease);
    return true;
}

// Off along `pts` from where it stands - round in the road first, if that way begins behind it.
void World::Impl::route_go(Agent& c, const std::vector<glm::vec3>& pts, float cut, float ease) {
    const glm::vec2 f = way_of(c.yaw), me(c.pos.x, c.pos.z);
    const auto at = [&](size_t i) { return glm::vec2(pts[i].x, pts[i].z); };
    size_t first = 0;
    while (first + 1 < pts.size() && glm::dot(at(first) - me, f) < 3.0f && glm::dot(at(first + 1) - at(first), f) > 0.0f) ++first;
    const size_t j = std::min(first + 2, pts.size() - 1);
    const glm::vec2 d = at(j) - at(0);
    if (std::abs(c.speed) < 0.5f && glm::dot(d, f) < 0.2f * glm::length(d) && glm::distance(me, c.turn_fail_p) > 10.0f) {
        const RoadGraph::Node& n = graph.node(graph.nearest(c.pos));
        c.turn_p = glm::vec2(n.p.x, n.p.z); c.turn_d = f; c.turn_half = n.lane + 2.3f;
        if (turn_fits(2.0f * c.turn_half, 2.0f * body_of(c).half_l)) {
            c.turn.begin(yaw_of(glm::normalize(d + glm::vec2(1e-6f, 0.0f))), -1); c.turn_blocked = false; c.turn_adv = 0.0f; c.call_route = 5; c.cs = OnRoute; c.speed = 0.0f;
            c.turn_lane = n.lane; if (c.man_st == 3) c.man_st = 0;
            return;
        }
    }
    route_set(c, pts, first, cut, ease);
    c.call_route = 2;
}

// Twice a second: the posts are found when the roads are there; who has nothing to do sets out for his.
void World::Impl::post_tick(float dt) {
    if (posts.empty() || (post_t += dt) < 0.5f) return;
    const float waited = post_t;
    if (!posts_found) {
        // (the city's roads are given a moment after its people are made: a world with a course only is not kept waiting)
        post_wait += waited; post_t = 0.0f;
        if (graph.empty() && road.loops.empty() && road.limit <= 0.0f && post_wait < 5.0f) return;
        if (post_at.size() != posts.size()) { post_at.assign(posts.size(), {}); post_side.assign(posts.size(), 0); post_next = 0; }
        post_t = 0.5f;                       // (one of them a step: looking round each is a fair piece of work)
        for (posts_found = true; size_t(post_next) < agents.size(); ++post_next) {
            Agent& c = agents[size_t(post_next)];
            if (c.kind != Kind::Car || c.post < 0 || size_t(c.post) >= posts.size()) continue;
            Post& p = posts[size_t(c.post)];
            if (ground_h) p.at.y = ground_h(p.at.x, p.at.z);
            auto& P = post_at[size_t(c.post)];
            // (by the course, or by another road that is clearly nearer)
            float s = 0.0f, g = 0.0f, d = 1e9f, dn = 1e9f;
            const bool by = locate(p.at, -1.0f, s, g, d) && d < kPostFar;
            if (!graph.empty()) for (size_t i = 0; i < graph.size(); ++i) if (graph.node(int(i)).line != graph_course) dn = std::min(dn, flat(graph.node(int(i)).p, p.at));
            const bool course = by && d < dn + 4.0f;
            for (int& n : post_no) n = 0;
            for (int k = 0; k < 2; ++k) if (!(k && course && road.one_way)) P[size_t(k)] = post_find(c, p, k ? -1 : 1, course);
            const auto off = [&](const PostAt& q) { return q.ok ? flat(q.pos, p.at) : 1e9f; };
            const int k = off(P[1]) < off(P[0]) ? 1 : 0;
            post_side[size_t(c.post)] = k;
            char b[280];
            if (!P[size_t(k)].ok) { std::snprintf(b, sizeof(b), "[post] %s: no place by the road for its car - it patrols (%s %d m; no: junction or bend %d, ground %d, built %d, taken %d, footway %d)", p.name.c_str(), course ? "the course," : "a road,", int(course ? d : dn), post_no[0], post_no[1], post_no[2], post_no[3], post_no[4]); c.gone = 1.0f; }
            else {
                std::snprintf(b, sizeof(b), "[post] %s: unit %d (%s) stands at (%.1f, %.1f, %.1f), %s", p.name.c_str(), int(&c - agents.data()), response_name(p.type), double(P[size_t(k)].pos.x), double(P[size_t(k)].pos.y), double(P[size_t(k)].pos.z), course ? "the course" : "another road");
                if (c.gone > 1e8f) post_put(c, P[size_t(k)]);
            }
            clog << b << "\n";
            ++post_next; posts_found = false;
            break;
        }
        return;
    }
    post_t = 0.0f;
    for (Agent& c : agents) {
        // (one of the two was shot: another has come, when nobody was there to see it)
        if (c.kind == Kind::Car && c.posted && !c.next_on && c.gone <= 0.0f)
            for (int id : { c.officer, c.mate })
                if (id >= 0 && size_t(id) < agents.size() && agents[size_t(id)].cm_state == kOfficerDown && agents[size_t(id)].gone <= 0.0f && !watched(c.pos, 250.0f)) crew_put(c, agents[size_t(id)]);
        if (c.kind != Kind::Car || c.post < 0 || c.posted || c.gone > 0.0f || c.hidden || c.driverless || c.call != 0 || c.depot || c.turning || c.ov || (c.cs != Cruise && c.cs != OnRoute)) continue;
        if (!crew_in(c) || (c.post_cool -= waited) > 0.0f) continue;
        if (c.cs == Cruise && !post_back(c)) c.post_cool = 30.0f;
    }
}

// One of them at the post: looks up the road and down it, at the other one; now and then the radio. A soldier stands as a guard does.
void World::Impl::post_watch(Agent& a, const Agent& c, float dt) {
    const bool mate = a.cm_seat == 1, soldier = dress_of(a.look) == Dress::Soldier;
    const uint32_t h = uint32_t(&a - agents.data()) * 2654435761u;
    a.cm_t += dt; a.pose = Pose::Stand; a.speed = a.walk_v = 0.0f;
    const float u = a.cm_t / (9.0f + float(h >> 28) * 0.5f) + float(h >> 24 & 15u);
    const int beat = int(u) % 8;
    static constexpr float kLook[8] = { 0.0f, 0.75f, 0.2f, -0.85f, 0.0f, 0.5f, -0.3f, -0.9f };
    float yaw = c.yaw - 1.5707963f + kLook[beat];                // (toward the road, over the car)
    const Agent* o = nullptr;
    if (const int id = mate ? c.officer : c.mate; id >= 0 && size_t(id) < agents.size()) o = &agents[size_t(id)];
    if (beat == (mate ? 4 : 2) && o && !o->hidden && flat(o->pos, a.pos) < 6.0f) yaw = yaw_of(glm::vec2(o->pos.x - a.pos.x, o->pos.z - a.pos.z));
    const bool phone = !soldier && !a.gun_out && beat == 6 && int(u) / 8 % 2 == int(mate);
    a.mood = phone ? Mood::Gather : Mood::Calm; a.manner = phone ? kRingPhone : uint8_t(0);
    a.item = a.gun_out ? uint8_t(Item::Pistol) : phone ? uint8_t(Item::Phone) : uint8_t(0);
    a.style = soldier ? kStyleGuard : phone ? uint8_t(3) : uint8_t(0);
    a.aim = a.pos + glm::vec3(std::sin(yaw), 1.4f, -std::cos(yaw)) * 3.0f;
    turn_to(a, yaw, dt);
}

// HOW FAR EACH HAS TO DRIVE (npc.h). The roads are searched from the place outward, a little each step, so that no step waits for it.
bool World::police_metres(glm::vec3 to, const std::vector<PoliceUnit>& units, std::vector<float>& out) {
    Impl& w = *d_;
    out.assign(units.size(), 1e9f);
    if (w.graph.empty() || !w.road.loops.empty()) {
        float s = 0.0f, g = 0.0f, d = 1e9f;
        float from = -1.0f;                                      // (the circuit s is on: each has its own nearest point to the place)
        for (size_t i = 0; i < units.size(); ++i) {
            if (units[i].id < 0 || size_t(units[i].id) >= w.agents.size()) continue;
            const Agent& c = w.agents[size_t(units[i].id)];
            const float its = w.road.loops.empty() ? 0.0f : w.road.loop_of(c.s).from;
            if (its != from) { from = its; if (!w.locate_own(c, to, s, g, d)) d = 1e9f; }
            if (d > 600.0f) continue;
            float m = w.sdiff(s, c.s) * float(c.dir);
            if (std::abs(m) > 1e5f) continue;                    // (another circuit: no way at all)
            if (w.road.one_way && m < 0.0f) m += w.road.loops.empty() ? w.road.length : w.road.loop_of(c.s).length;
            out[i] = std::abs(m);
        }
        return true;
    }
    const int node = w.graph.nearest(to);
    if (node < 0) return true;
    int k = -1;
    for (int i = 0; i < 2; ++i) if (w.reach[size_t(i)].to >= 0 && flat(w.graph.node(node).p, w.graph.node(w.reach[size_t(i)].to).p) < 40.0f) k = i;
    if (k < 0) { k = w.reach_i ^= 1; w.reach[size_t(k)].start(w.graph, node); }
    RoadGraph::Reach& R = w.reach[size_t(k)];
    if (!R.done && !R.step(w.graph, 4000)) return false;
    if (w.unit_node.size() < w.agents.size()) w.unit_node.resize(w.agents.size(), { glm::vec3(1e9f), -1 });
    for (size_t i = 0; i < units.size(); ++i) {
        if (units[i].id < 0 || size_t(units[i].id) >= w.unit_node.size()) continue;
        auto& [at, n] = w.unit_node[size_t(units[i].id)];       // (every road point is looked at for it: again only when it is somewhere else)
        if (n < 0 || flat(at, units[i].pos) > 25.0f) { at = units[i].pos; n = w.graph.nearest(at); }
        if (n >= 0) out[i] = R.m[size_t(n)] + flat(w.graph.node(n).p, units[i].pos);
    }
    return true;
}

}  // namespace vibe::npc
