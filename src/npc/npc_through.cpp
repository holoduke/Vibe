// THROUGH TRAFFIC: the driving (npc/through.h). A few cars at the end of the world's list (World::set_through_cars) that are nowhere until
// a player is by the road between two places. They drive as whoever is off the course does (step_route: they follow what is before
// them, brake for bends and for people), a stretch of lane at a time.
#include "npc/npc_impl.h"
#include "npc/queue_reroute.h"
#include "npc/tow_rule.h"
#include "npc/turn_round.h"

#include "engine/sector_roads.h"

namespace vibe::npc {
namespace {
constexpr float kStretch = 320.0f, kNext = 150.0f;           // m of lane it is given at a time; and when the next is asked for
constexpr float kFrom = 1150.0f, kFromMost = 1550.0f;        // m along the road from the player where one appears
constexpr float kFar = 1750.0f;                              // m from everybody: gone again
constexpr float kPlain = 900.0f;                             // m: this far off it may appear before his eyes (a few pixels)
constexpr float kBy = 900.0f;                                // m from the road at which a player still is `by` it
constexpr float kMouth = 8.5f, kMeets = 12.0f;               // m from the course's middle: where one waits; a road's end this near meets it
constexpr float kDead = 9.0f;                                // m before a dead end

glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }
glm::vec2 right_of(glm::vec2 d) { return { -d.y, d.x }; }
glm::vec3 beside(glm::vec3 p, glm::vec2 d, float m) { const glm::vec2 r = right_of(d); return { p.x + r.x * m, p.y, p.z + r.y * m }; }
float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
// From a to b round the corner k.
void corner(std::vector<glm::vec3>& out, glm::vec3 a, glm::vec3 k, glm::vec3 b) {
    for (int i = 1; i <= 10; ++i) { const float t = 0.1f * float(i), q = 1.0f - t; out.push_back(q * q * a + 2.0f * q * t * k + t * t * b); }
}
}  // namespace

glm::vec3 ThroughRoad::at(float u, glm::vec2& dir) const {
    dir = { 0.0f, -1.0f };
    if (p.size() < 2) return p.empty() ? glm::vec3(0.0f) : p[0];
    u = std::clamp(u, 0.0f, length());
    const size_t i = size_t(std::clamp<ptrdiff_t>(std::upper_bound(s.begin(), s.end(), u) - s.begin() - 1, 0, ptrdiff_t(p.size()) - 2));
    const glm::vec2 d = flat(p[std::min(i + 2, p.size() - 1)]) - flat(p[i ? i - 1 : 0]);
    if (glm::dot(d, d) > 1e-8f) dir = glm::normalize(d);
    return glm::mix(p[i], p[i + 1], std::clamp((u - s[i]) / std::max(s[i + 1] - s[i], 1e-4f), 0.0f, 1.0f));
}
glm::vec3 ThroughRoad::lane(float u, int way) const {
    glm::vec2 d; const glm::vec3 q = at(u, d);
    return beside(q, d * float(way), kLane);
}
bool ThroughRoad::find(glm::vec3 q, float& u, float& off) const {
    if (p.size() < 2) return false;
    size_t best = 0; float bd = 1e30f;
    for (size_t i = 0; i < p.size(); ++i) { const glm::vec2 d = flat(p[i]) - flat(q); const float dd = glm::dot(d, d); if (dd < bd) { bd = dd; best = i; } }
    off = 1e30f;
    for (size_t i = best ? best - 1 : 0; i < std::min(best + 1, p.size() - 1); ++i) {
        const glm::vec2 a = flat(p[i]), b = flat(p[i + 1]), ab = b - a;
        const float t = std::clamp(glm::dot(flat(q) - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f), d = glm::distance(flat(q), a + ab * t);
        if (d < off) { off = d; u = glm::mix(s[i], s[i + 1], t); }
    }
    return true;
}
float ThroughRoad::stop(int way) const {
    const End e = way > 0 ? last : first;
    const float m = e == Turns ? sector_roads::kTurnOut : e == Dead ? kDead : e == Joins ? (way > 0 ? mouth_last : mouth_first) : 0.0f;
    return way > 0 ? length() - m : m;
}
std::vector<glm::vec3> ThroughRoad::ahead(float u, int way, float metres) const {
    using sector_roads::kTurnIn, sector_roads::kTurnR;
    std::vector<glm::vec3> v;
    const bool  round = (way > 0 ? last : first) == Turns;
    const float end = stop(way), w = float(way), far = (end - u) * w - (round ? kTurnIn : 0.0f);
    for (float d = 0.0f; d < std::min(metres, far); d += 4.0f) v.push_back(lane(u + w * d, way));
    if (metres <= far) return v;
    if (!round) { v.push_back(lane(end, way)); return v; }
    // (the course the places' own cars drive there, sector_roads::course: out to the right, a half circle to the left, in again)
    const auto side = [&](float x, float k) { glm::vec2 d; const glm::vec3 q = at(end + w * x, d); v.push_back(beside(q, d * w, k * (kLane + kTurnR * ease((x + kTurnIn) / kTurnIn)))); };
    glm::vec2 d; const glm::vec3 C = at(end, d); d *= w;
    for (float x = -kTurnIn; x < -0.5f; x += 1.4f) side(x, 1.0f);
    for (int k = 0; k <= 12; ++k) { const float t = kPi * float(k) / 12.0f, r = kTurnR + kLane; v.push_back(beside(C + glm::vec3(d.x, 0.0f, d.y) * (r * std::sin(t)), d, r * std::cos(t))); }
    for (float x = -1.4f; x > -kTurnIn + 0.5f; x -= 1.4f) side(x, -1.0f);
    for (float x = kTurnIn; x < kTurnIn + kNext + 30.0f && (w > 0.0f ? end - x > 0.0f : end + x < length()); x += 4.0f) v.push_back(lane(end - w * x, -way));
    return v;
}

ThroughRoad through_road(const std::vector<RoadPiece>& pieces, glm::vec3 at, float reach, const std::function<float(glm::vec3)>& joins) {
    ThroughRoad r;
    int from = -1; float bd = reach * reach;
    for (size_t k = 0; k < pieces.size(); ++k) if (pieces[k].link && pieces[k].p.size() > 3)
        for (const glm::vec3& q : pieces[k].p) { const glm::vec2 d = flat(q) - flat(at); if (glm::dot(d, d) < bd) { bd = glm::dot(d, d); from = int(k); } }
    if (from < 0) return r;
    // a piece's points from that end on; at a turning place from its middle on
    const auto from_end = [&](const RoadPiece& q, bool back) {
        std::vector<glm::vec3> v = q.p;
        if (back) std::reverse(v.begin(), v.end());
        if (!q.turns) return v;
        float m = 0.0f; size_t i = 1;
        for (; i + 2 < v.size() && m < sector_roads::kTurnOut; ++i) m += glm::distance(flat(v[i - 1]), flat(v[i]));
        v.erase(v.begin(), v.begin() + ptrdiff_t(i - 1));
        return v;
    };
    std::vector<uint8_t> used(pieces.size(), 0); used[size_t(from)] = 1;
    r.p = pieces[size_t(from)].p;
    for (const bool front : { false, true }) {
        if (front) std::reverse(r.p.begin(), r.p.end());
        int tip = from;
        for (;;) {
            const RoadPiece& T = pieces[size_t(tip)];
            std::vector<glm::vec3> end = r.p;                       // (as it is where it meets another: cut off at the turning place's middle)
            if (T.turns) { std::reverse(end.begin(), end.end()); end = from_end({ end, true, false }, false); std::reverse(end.begin(), end.end()); }
            if (end.size() < 4) break;
            const glm::vec2 q = flat(end.back()), d = glm::normalize(q - flat(end[end.size() - 4]));
            int next = -1; float best = -1e9f; std::vector<glm::vec3> on;
            for (size_t k = 0; k < pieces.size(); ++k) if (!used[k] && pieces[k].p.size() > 3) for (const bool back : { false, true }) {
                std::vector<glm::vec3> v = from_end(pieces[k], back);
                const bool wide = T.turns || pieces[k].turns;
                if (v.size() < 4 || glm::distance(flat(v[0]), q) > (wide ? sector_roads::kTurnOut + 3.0f : 5.0f) || std::abs(v[0].y - end.back().y) > 2.5f) continue;
                const float straight = glm::dot(glm::normalize(flat(v[3]) - flat(v[0])), d);
                if (straight < (wide ? -0.3f : 0.3f) || straight <= best) continue;
                best = straight; next = int(k); on = std::move(v);
            }
            if (next < 0) break;
            r.p = std::move(end);
            for (const glm::vec3& v : on) if (glm::distance(flat(v), flat(r.p.back())) > 0.4f) r.p.push_back(v);
            used[size_t(next)] = 1; tip = next;
        }
        const RoadPiece& T = pieces[size_t(tip)];
        const float j = joins ? joins(r.p.back()) : 1e9f;
        ThroughRoad::End& e = front ? r.first : r.last;
        e = j <= kMeets ? ThroughRoad::Joins : T.turns ? ThroughRoad::Turns : T.link ? ThroughRoad::Open : ThroughRoad::Dead;
        if (e == ThroughRoad::Joins) (front ? r.mouth_first : r.mouth_last) = std::max(kMouth - j, 0.0f);
    }
    std::reverse(r.p.begin(), r.p.end());
    r.s.assign(r.p.size(), 0.0f);
    for (size_t i = 1; i < r.p.size(); ++i) r.s[i] = r.s[i - 1] + glm::distance(flat(r.p[i]), flat(r.p[i - 1]));
    if (r.length() < 200.0f) return {};
    return r;
}

// ---------------------------------------------------------------- the world's part

void World::set_through_cars(int n) { d_->thru_want = std::clamp(n, 0, 12); }

void World::set_through(std::shared_ptr<const ThroughRoad> road) {
    Impl& w = *d_;
    w.through = road && !road->p.empty() ? std::move(road) : nullptr;
    w.thru_still = false;
    for (int e = 0; e < 2; ++e) {
        w.thru_join[e] = -1.0f;
        if (!w.through || (e ? w.through->last : w.through->first) != ThroughRoad::Joins) continue;
        float s = 0.0f, g = 0.0f, d = 0.0f;
        if (w.locate(e ? w.through->p.back() : w.through->p.front(), -1.0f, s, g, d) && d < kMeets + 1.0f) w.thru_join[e] = w.wrap_s(s);
    }
}

void World::take_through(World& from) {
    Impl &w = *d_, &o = *from.d_;
    for (int k = 0; k < std::min(w.thru_n, o.thru_n); ++k) {
        Agent &a = o.agents[size_t(o.thru_first + k)], &b = w.agents[size_t(w.thru_first + k)];
        if (a.gone > 0.0f || a.cs != OnRoute || a.call_route != Impl::kThrough || a.driverless || b.gone <= 0.0f) continue;
        b = a; b.show_snap = true; b.man = {}; b.man_ticket = 0;
        o.car_leaves(a, 1.0f);
    }
}

int World::through_count() const {
    int n = 0;
    for (int k = 0; k < d_->thru_n; ++k) n += d_->agents[size_t(d_->thru_first + k)].gone <= 0.0f;
    return n;
}

void World::Impl::through_make() {
    thru_first = int(agents.size()); thru_n = 0; thru_rng.s = 0x51A7u;
    for (; thru_n < thru_want && agents.size() < size_t(kMaxAgents); ++thru_n) {
        Agent c; c.kind = Kind::Car; c.cs = Parked; c.pose = Pose::Park; c.hidden = true; c.gone = 1.0f;
        c.pos = c.rear = glm::vec3(0.0f, -20000.0f, 0.0f);
        agents.push_back(c);
    }
}

// Somebody new at the wheel: kind of car, how fast he takes this road.
void World::Impl::through_driver(Agent& c) {
    c = Agent();
    c.kind = Kind::Car; c.look = uint8_t(thru_rng.pick(256)); c.pose = Pose::Drive; c.decided = true; c.show_snap = true;
    const float r = thru_rng.uni();
    const int cls = r < 0.18f ? int(Slow) : r < 0.80f ? int(Normal) : int(Fast);
    std::swap(rng, thru_rng);                       // (the others' chances stay what they are without this traffic)
    make_driver(c, cls);
    std::swap(rng, thru_rng);
    const float v = (through ? through->limit : 19.0f) * (cls == Slow ? 0.72f : cls == Fast ? 1.12f : 0.95f) * thru_rng.range(0.94f, 1.06f);
    c.v_want = std::min(v, kCruise * kCarKind[car_kind(c.look)].v_max);
}

bool World::Impl::through_clear(const Agent& c, glm::vec3 p, float yaw) const {
    for (const glm::vec3& e : eyes) {
        const float d = glm::distance(e, p);
        if (d < 350.0f || (d < kPlain && brain.seen(p, kPlain))) return false;
    }
    return !space || space->free(vs_box(vs_key_of(c), p, yaw, 4.0f, 1.1f), 25.0f);
}

bool World::Impl::through_put(Agent& c, float u, int way) {
    glm::vec2 d; through->at(u, d); d *= float(way);
    const glm::vec3 p = through->lane(u, way);
    if (!through_clear(c, p, yaw_of(d))) return false;
    through_driver(c);
    c.pos = p; c.yaw = yaw_of(d); c.rear = p - glm::vec3(d.x, 0.0f, d.y) * (kWheelbase * 0.5f);
    c.speed = 0.85f * c.v_want;
    route_set(c, through->ahead(u, way, kStretch), 1, 0.0f, false);
    c.call_route = kThrough;
    return true;
}

// The next stretch of its lane, when there is more of it than it has.
bool World::Impl::through_next(Agent& c) {
    float u = 0.0f, off = 0.0f;
    if (!through || !through->find(c.pos, u, off) || off > 12.0f) return false;
    glm::vec2 d; through->at(u, d);
    const int way = glm::dot(d, glm::vec2(std::sin(c.yaw), -std::cos(c.yaw))) >= 0.0f ? 1 : -1;
    const float left = c.path_len - c.along, room = (through->stop(way) - u) * float(way);
    const bool round = (way > 0 ? through->last : through->first) == ThroughRoad::Turns;
    if (round ? room < sector_roads::kTurnIn + 6.0f : room < left + 20.0f) return false;      // (it is going round; or it has all there is)
    const float v = c.speed, lat = c.route_lat, lat_to = c.route_lat_to, held = c.route_held;
    route_set(c, through->ahead(u + 6.0f * float(way), way, kStretch), 0, 0.0f, false);
    c.call_route = kThrough; c.speed = v; c.route_lat = lat; c.route_lat_to = lat_to; c.route_held = held;
    return true;
}

// At its road's end. Before the course it waits for a gap and drives into the near lane; at a dead end it turns round.
void World::Impl::through_end(Agent& c, float left) {
    if (!through || left > 26.0f || c.path.size() < 2) return;
    glm::vec3 e3; const glm::vec3 A = poly_at(c.path, c.path_len, e3);
    const glm::vec2 f = glm::normalize(glm::vec2(e3.x, e3.z) + glm::vec2(1e-6f, 0.0f));
    const int e = glm::distance(flat(A), flat(through->p.back())) < glm::distance(flat(A), flat(through->p.front())) ? 1 : 0;
    const ThroughRoad::End what = e ? through->last : through->first;
    if (glm::distance(flat(A), flat(through->lane(through->stop(e ? 1 : -1), e ? 1 : -1))) > 6.0f) return;      // (its path ends elsewhere)
    if (what == ThroughRoad::Dead) {
        if (left > 0.7f || std::abs(c.speed) > 0.2f) return;
        glm::vec2 d; const glm::vec3 m = through->at(through->stop(e ? 1 : -1), d);
        c.turn_p = flat(m); c.turn_d = f; c.turn_half = 4.4f; c.turn_lane = kLane;
        c.turn.begin(yaw_of(-f), -1); c.turn_blocked = false; c.turn_adv = 0.0f; c.speed = 0.0f; c.call_route = kThroughTurn;
        return;
    }
    if (what != ThroughRoad::Joins || thru_join[e] < 0.0f) return;
    glm::vec3 m; glm::vec2 rd;
    if (!road.at(thru_join[e], m, rd)) return;
    const int way = glm::dot(rd, right_of(f)) > 0.0f ? 1 : -1;
    const glm::vec2 t = rd * float(way);
    const glm::vec3 on = beside(m, t, kLane);
    // (who is in that lane, or comes along it from the left)
    if (space) {
        static thread_local std::vector<const VBox*> near_;
        near_.clear(); space->around(flat(on), 130.0f, near_);
        const uint32_t me = vs_key_of(c);
        for (const VBox* b : near_) {
            if (b->key == me || std::abs(b->y - on.y) > kVsHeight) continue;
            const glm::vec2 r = flat(on) - b->c;
            const float come = glm::dot(r, t), aside = std::abs(glm::dot(r, right_of(t))), v = glm::dot(b->vel, t);
            if (aside < 3.2f + 0.04f * std::abs(come) && come > -14.0f && come < std::max(12.0f, 5.0f * v)) return;
        }
    }
    std::vector<glm::vec3> pts;
    for (float u = c.along + 5.0f; u < c.path_len - 1.0f; u += 4.0f) { glm::vec3 x; pts.push_back(poly_at(c.path, u, x)); }
    const auto lane = [&](float ahead) { glm::vec3 q; glm::vec2 qd; road.at(wrap_s(thru_join[e] + ahead * float(way)), q, qd); return beside(q, qd * float(way), kLane); };
    pts.push_back(A);
    corner(pts, A, on + glm::vec3(t.x, 0.0f, t.y) * glm::dot(flat(A) - flat(on), t), lane(10.0f));
    for (float a = 14.0f; a < 48.0f; a += 4.0f) pts.push_back(lane(a));
    const float v = c.speed;
    route_set(c, pts, 0, 0.0f, false);
    c.speed = v; c.call_route = 4; c.back_still_p = c.pos; c.back_still_t = 0.0f;      // (step_route: at the course again, one of the traffic)
}

// Somebody who comes along the course and turns off on to the road between the places: put on it out of sight ...
bool World::Impl::through_from_course(Agent& c, int e) {
    glm::vec3 m; glm::vec2 rd, out;
    if (thru_join[e] < 0.0f || !road.at(thru_join[e], m, rd)) return false;
    through->at(through->stop(e ? 1 : -1), out);
    if (e) out = -out;
    const int way = glm::dot(right_of(rd), out) > 0.0f ? 1 : -1;      // (a right turn: across nobody's lane)
    for (int k = 0; k < 6; ++k) {
        const float s = wrap_s(thru_join[e] - float(way) * thru_rng.range(280.0f, 1100.0f));
        glm::vec3 p; glm::vec2 d;
        if (!road.at(s, p, d)) return false;
        d *= float(way);
        if (!through_clear(c, beside(p, d, kLane), yaw_of(d))) continue;
        through_driver(c);
        c.cs = Cruise; c.dir = way; c.s = s; c.speed = 0.8f * c.v_want; c.thru_off = true;
        car_on_road(c);
        return true;
    }
    return false;
}
// ... slows down for the turn, and takes it.
void World::Impl::through_turn_off(Agent& c, float& v) {
    float best = 1e9f; int e = -1;
    for (int k = 0; k < 2; ++k) if (through && thru_join[k] >= 0.0f) { const float d = sdiff(thru_join[k], c.s) * float(c.dir); if (std::abs(d) < std::abs(best)) { best = d; e = k; } }
    if (e < 0 || best < 4.0f) { c.thru_off = false; return; }      // (past it: one of the traffic)
    if (best < 260.0f) v = std::min(v, std::sqrt(2.0f * 1.6f * std::max(best - 13.0f, 0.0f)) + 4.6f);
    if (best > 13.0f || c.ov || c.turning || c.round_on || std::abs(c.speed) > 7.5f) return;
    const int way = e ? -1 : 1;
    const float u = through->stop(e ? 1 : -1) + 7.0f * float(way);
    const glm::vec3 B = through->lane(u, way);
    const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
    std::vector<glm::vec3> pts;
    corner(pts, c.pos, c.pos + glm::vec3(f.x, 0.0f, f.y) * glm::dot(flat(B) - flat(c.pos), f), B);
    const std::vector<glm::vec3> on = through->ahead(u + 4.0f * float(way), way, kStretch);
    pts.insert(pts.end(), on.begin(), on.end());
    const float speed = c.speed;
    route_set(c, pts, 0, 0.0f, false);
    c.speed = speed; c.call_route = kThrough; c.thru_off = false;
}

// Twice a second: who is far behind is gone, and somebody else comes from where the player will meet him.
void World::Impl::through_tick(float dt) {
    if (!thru_n || (thru_look -= dt) > 0.0f) return;
    constexpr float kLook = 0.5f;
    thru_look = kLook;
    const auto off = [&](glm::vec3 p) { float d = 1e9f; for (const glm::vec3& e : eyes) d = std::min(d, glm::distance(e, p)); return d; };
    int idle = -1;
    for (int k = 0; k < thru_n; ++k) {
        Agent& c = agents[size_t(thru_first + k)];
        if (c.gone > 0.0f) { c.gone = std::max(1.0f, c.gone - kLook); if (c.gone <= 1.0f && idle < 0) idle = thru_first + k; continue; }
        if (c.driverless || c.call) continue;                         // (what becomes of a wreck: step_car)
        const float d = off(c.pos);
        const bool on = c.cs == OnRoute;
        if (on && !through ? !brain.seen(c.pos, kPlain) || d > kPlain : d > kFar || (on ? c.route_held > 45.0f : d > 600.0f && !c.thru_off) && road_unseen(brain, c.pos) && !brain.watched(c.pos, 250.0f)) car_leaves(c, 1.0f);
    }
    if (!through || eyes.empty()) { thru_still = false; return; }
    // (the player nearest the road)
    float u = 0.0f, by = kBy;
    for (const glm::vec3& e : eyes) { float x = 0.0f, o = 0.0f; if (through->find(e, x, o) && o < by) { by = o; u = x; } }
    if (by >= kBy) { thru_still = false; return; }
    const float v = thru_still ? (u - thru_u) / kLook : 0.0f;
    thru_v = std::abs(v) > 90.0f ? 0.0f : thru_v + (v - thru_v) * 0.3f;
    thru_u = u; thru_still = true;
    if (idle < 0 || (thru_wait -= kLook) > 0.0f) return;
    thru_wait = 1.0f;
    const bool drives = std::abs(thru_v) > 6.0f;
    int side = drives && thru_rng.chance(0.8f) ? (thru_v > 0.0f ? 1 : -1) : thru_rng.chance(0.5f) ? 1 : -1;      // (from before him, mostly, when he drives)
    int way = -side;
    if (drives && side * thru_v > 0.0f && thru_rng.chance(0.3f)) way = side;      // (somebody he catches up with)
    const float at = u + float(side) * thru_rng.range(kFrom, kFromMost);
    const float end = through->stop(side);
    bool put = false;
    if ((end - at) * float(side) > 220.0f) put = through_put(agents[size_t(idle)], at, way);
    else if (const int e = side > 0 ? 1 : 0; (e ? through->last : through->first) == ThroughRoad::Joins) put = through_from_course(agents[size_t(idle)], e);
    if (put) thru_wait = thru_rng.range(4.0f, 16.0f);
}

}  // namespace vibe::npc
