// The NPC engine: see npc.h. This file: World's public functions, and the site's file, its places and the vehicle
// space of World::Impl (npc/npc_impl.h has the struct and says which file holds the rest).
#include "npc/npc_impl.h"
#include "npc/sports.h"
#include "npc/regional.h"
#include "npc/officer_scene.h"       // (kOfficerDown: THE DRIVER IS THE OFFICER)

namespace vibe::npc {

VBox World::Impl::vs_box_of(const Agent& c) const {
    return vs_box(vs_key_of(c), c.pos, c.yaw, body_of(c).half_l * kVsBodyL, body_of(c).half_w * kVsBodyW, c.speed,
                  uint8_t((c.siren ? kVsSiren : 0) | (c.pose == Pose::Park ? kVsParked : 0)));
}

void World::Impl::vs_publish(const Agent& c) {
    if (!space || c.kind != Kind::Car) return;
    if (c.gone > 0.0f || c.hidden || c.pos.y < -1000.0f) space->drop(vs_key_of(c));
    else space->put(vs_box_of(c));
}

void World::Impl::vs_publish_person(const Agent& a) {
    if (!space || a.kind != Kind::Person) return;
    const uint32_t key = vs_key(VSys::People, uint32_t(&a - agents.data()));
    // (2026-12-04: ... or SEATED in it, cm_state 2 - he was in the space with speed 0 while the bus drove at 19 m/s, and a
    //  car whose next step reached into the bus's tail "struck" two riders at 69 km/h, 3 km from anybody on foot)
    const bool in_bus = a.role == Commuter && (a.cm_state == 2 || a.cm_state == 6 || a.cm_state == 7);
    const bool at_door = a.car >= 0 && (a.act == uint8_t(Act::CarEnter) || a.act == uint8_t(Act::CarExit));
    if (a.hidden || a.gone > 0.0f || a.asleep || in_bus || at_door || a.pos.y < -1000.0f) space->drop(key);
    else {
        VBox b = vs_person(key, a.pos, a.yaw, a.speed);
        b.owner = a.cm_bus >= 0 ? vs_key(VSys::Traffic, uint32_t(a.cm_bus)) : a.car >= 0 ? vs_key(VSys::Traffic, uint32_t(a.car)) : 0u;      // (the bus he boards, the car he came in)
        space->put(b);
    }
}

void World::Impl::keep_out_of_vehicles(Agent& a) {
    if (!space) return;
    // This query runs after the traffic pass, so reuse its scratch storage.
    auto& nb=far_nb;
    space->around(glm::vec2(a.pos.x, a.pos.z), 10.0f, nb);
    const auto car=vs_key(VSys::Traffic, uint32_t(a.car < 0 ? 0xFFFFFF : a.car));
    const auto bus=vs_key(VSys::Traffic, uint32_t(a.cm_bus));
    // Both the push and fallback checks ignore people and our own vehicle.
    // Keep traffic here: walkers still need the final overlap check.
    std::erase_if(nb,[&](const VBox* o) {
        return (o->flags & kVsPerson) || vs_stop_line(o->key) || o->key==car || (a.cm_bus>=0 && o->key==bus) ||
               std::abs(o->y-a.pos.y)>kVsHeight;
    });
    if (nb.empty()) return;
    // (out of one can be into the next: two cars a metre apart, or nose to tail with a hand's breadth between - out of
    //  one by its end is into the other: after three rounds he is put out by their SIDES, past the row)
    for (int pass = 0; pass < 6; ++pass) {
        bool moved=false;
        for (const VBox* o : nb) {
            if (vs_sys(o->key)==VSys::Traffic && a.pose==Pose::Walk) continue;
            const glm::vec2 d = glm::vec2(a.pos.x, a.pos.z) - o->c;
            const float reach=o->hl+o->hw+.6f;
            if (glm::dot(d,d)>reach*reach) continue;
            const glm::vec2 f = o->fwd(), r(-f.y,f.x);
            const float lx = glm::dot(d, r), lz = glm::dot(d, f), hw = o->hw + 0.30f, hl = o->hl + 0.30f;      // (his half width 0.22 and a little: between two cars parked 2.8 m apart there is room for him)
            if (std::abs(lx) >= hw || std::abs(lz) >= hl) continue;
            const glm::vec2 out = (pass >= 3 || hw - std::abs(lx) < hl - std::abs(lz)) ? r * ((lx < 0.0f ? -1.0f : 1.0f) * (hw - std::abs(lx)))
                                                                         : f * ((lz < 0.0f ? -1.0f : 1.0f) * (hl - std::abs(lz)));
            a.pos.x += out.x; a.pos.z += out.y;
            moved=true;
        }
        if (!moved) break;
    }
    // (no room there - a gap between cars too narrow for him: he does not go in, he stays where he was before this step;
    //  his own ways round - the stall rule - take him on another way)
    auto in_any = [&](glm::vec3 p) {
        const auto body=vs_person(0,p,a.yaw);
        for (const VBox* o:nb) if (vs_gap(body,*o)<-0.04f) return true;
        return false;
    };
    const size_t i = size_t(&a - agents.data());
    if (in_any(a.pos) && i < vs_prev.size() && !in_any(vs_prev[i])) { a.pos.x = vs_prev[i].x; a.pos.z = vs_prev[i].z; a.speed = 0.0f; a.walk_v = 0.0f; }
}

int World::Impl::nearest_node(glm::vec3 p, int zone) const {
    int best = -1; float bd = 1e30f;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (zone >= 0 && int(nodes[i].zone) != zone) continue;
        const float d = glm::distance(nodes[i].p, p);
        if (d < bd) { bd = d; best = int(i); }
    }
    return best;
}

std::vector<int> World::Impl::route(int a, int b) const {
    std::vector<int> out;
    if (a < 0 || b < 0) return out;
    if (a == b) { out.push_back(b); return out; }
    std::vector<float> dist(nodes.size(), 1e30f); std::vector<int> from(nodes.size(), -1);
    typedef std::pair<float, int> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    dist[size_t(a)] = 0.0f; q.push({ 0.0f, a });
    while (!q.empty()) {
        const QE e = q.top(); q.pop();
        if (e.first > dist[size_t(e.second)]) continue;
        if (e.second == b) break;
        for (int n : nodes[size_t(e.second)].adj) {
            const float nd = e.first + glm::distance(nodes[size_t(e.second)].p, nodes[size_t(n)].p);
            if (nd < dist[size_t(n)]) { dist[size_t(n)] = nd; from[size_t(n)] = e.second; q.push({ nd, n }); }
        }
    }
    if (from[size_t(b)] < 0) return out;
    for (int n = b; n != a; n = from[size_t(n)]) out.push_back(n);
    return out;
}

bool World::Impl::parse(std::istream& in, uint8_t zone) {
    if (zone == 0) { nodes.clear(); node_of.clear(); seats.clear(); spots.clear(); bays.clear(); stops.clear(); paths.clear(); zones.clear(); no_walk.clear(); worker_zones.clear(); medic_zones.clear(); zone_shoppers.clear(); zone_villagers.clear(); }
    const size_t node0 = nodes.size();
    int cafe_guests = -1;
    bool late = false;
    std::string line;
    std::vector<std::pair<std::string, std::string>> links;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string kw; ls >> kw;
        if (kw.empty() || kw[0] == '#') continue;
        if (kw == "node") {
            Node n; ls >> n.name >> n.p.x >> n.p.y >> n.p.z; n.p = at_site(n.p); n.zone = zone;
            node_of[n.name] = int(nodes.size()); nodes.push_back(n);
        } else if (kw == "link") {
            std::string a, b; ls >> a >> b; links.push_back({ a, b });
        } else if (kw == "seat" || kw == "spot" || kw == "stop") {
            Place p; ls >> p.kind >> p.p.x >> p.p.y >> p.p.z >> p.yaw; p.p = at_site(p.p); p.yaw += turn; p.zone = zone;
            // (and, for some, the point the hands or the eyes go to there)
            if (glm::vec3 q; ls >> q.x >> q.y >> q.z) { p.aim = at_site(q); p.has_aim = true; }
            // (2026-12-05, the owner: "a man sitting inside the little [building] in the car repair center has a strange pose
            //  with arms": a desk seat written without its keyboard point - the depot's, the quarry's, one of the airfield's -
            //  left the aim at the seat itself and the hands were put on the cushion behind his hips. Such a seat's keyboard is
            //  where a desk's is: kDeskReach in front of the seat, kDeskOver above it - desk_aim, npc.h)
            else if (kw == "seat" && p.kind == "desk") { p.aim = desk_aim(p.p, p.yaw); p.has_aim = true; }
            (kw == "seat" ? seats : kw == "spot" ? spots : stops).push_back(p);
        } else if (kw == "bay") {
            Place p; p.kind = "bay"; ls >> p.p.x >> p.p.y >> p.p.z >> p.yaw; p.p = at_site(p.p); p.yaw += turn; bays.push_back(p);
        } else if (kw == "no_walk") {
            NoWalk box;
            if (!(ls >> box.lo.x >> box.lo.y >> box.hi.x >> box.hi.y) ||
                !(box.lo.x < box.hi.x && box.lo.y < box.hi.y)) return false;
            const glm::vec2 offset(origin.x,origin.z);
            if (turn == 0.0f) no_walk.push_back({box.lo+offset,box.hi+offset});
            else {      // (the box round its four corners)
                NoWalk r; r.lo = glm::vec2(1e30f); r.hi = glm::vec2(-1e30f);
                for (int k = 0; k < 4; ++k) { const glm::vec3 c = at_site({ (k & 1) ? box.hi.x : box.lo.x, 0.0f, (k & 2) ? box.hi.y : box.lo.y }); r.lo = glm::min(r.lo, glm::vec2(c.x, c.z)); r.hi = glm::max(r.hi, glm::vec2(c.x, c.z)); }
                no_walk.push_back(r);
            }
        } else if (kw == "path") {
            std::string nm; glm::vec3 p; ls >> nm >> p.x >> p.y >> p.z; paths[nm].push_back(at_site(p));
        } else if (kw == "dress") {             // ("dress worker": everybody of this site in high-vis and a hard hat - the quarry)
            std::string d; ls >> d; if (d == "worker" && zone > 0) worker_zones.push_back(zone);
            if (d == "medic" && zone > 0) medic_zones.push_back(zone);      // ("dress medic": the hospital's own people, in the paramedics' uniform)
        } else if (kw == "post") {              // (a police car's or the soldiers' place by the road: npc/posts.h)
            Post p; std::string err;
            if (!parse_post(ls, p, err)) { clog << "[post] " << err << "\n"; return false; }
            p.at = at_site(p.at);
            if (posts.size() < size_t(kMaxPosts) && std::none_of(posts.begin(), posts.end(), [&](const Post& o) { return o.id == p.id; })) posts.push_back(std::move(p));
        } else if (kw == "cafe") {
            if (!(ls >> cafe_guests) || cafe_guests < 0 || !zone) return false;
        } else if (kw == "late") {              // (a site made after the others: its people come last, so everybody before keeps his number)
            late = true;
        } else if (kw == "shoppers") {          // ("shoppers <n>": that many shoppers walk this site - the shopping centre)
            int n = 0; ls >> n; if (zone > 0 && n > 0) zone_shoppers[zone] = n;
        } else if (kw == "villagers") {         // ("villagers <n>": that many people live there, each behind one of its "porch" spots - npc_village.cpp)
            int n = 0; ls >> n; if (zone > 0 && n > 0) zone_villagers[zone] = std::min(n, 200);
        } else if (kw == "riders") {            // ("riders <n>" and "station <stop>": a platform, and who takes the train there - npc_train_ride.cpp)
            int n = 0; ls >> n; if (zone > 0 && n > 0) zone_riders[zone] = std::min(n, 60);
        } else if (kw == "station") {
            int n = -1; ls >> n; if (zone > 0 && n >= 0) zone_station[zone] = n;
        } else if (kw == "nightlife") {         // ("nightlife <0..1>": that share of its villagers is out by night and sleeps by day)
            float n = 0.0f; ls >> n; if (zone > 0 && n > 0.0f) zone_nightlife[zone] = std::min(n, 1.0f);
        }
    }
    for (const auto& l : links) {
        auto a = node_of.find(l.first), b = node_of.find(l.second);
        if (a == node_of.end() || b == node_of.end()) continue;
        nodes[size_t(a->second)].adj.push_back(b->second); nodes[size_t(b->second)].adj.push_back(a->second);
    }
    for (auto* v : { &seats, &spots, &bays, &stops })
        for (Place& p : *v) if (p.zone == zone) p.node = nearest_node(p.p, zone);
    // (a pump's stop and the spot of the same name: the driver's place beside the car)
    for (Place& p : stops) { auto it = node_of.find(p.kind); if (it != node_of.end()) p.node = it->second; }
    if (zone == 0) { site = !nodes.empty(); home_nodes = int(nodes.size()); return site; }
    // An added site. Which way somebody stands on a spot: toward what is looked at from
    // there, and in a group toward its middle (the spots of a group within 2.5 m).
    Zone z;
    for (Place& p : spots) {
        if (p.zone != zone) continue;
        glm::vec2 to(0.0f);
        // Compile the checkout edges once. The staff and customer
        // anchors may be offset on opposite sides of the same counter.
        if (p.kind=="queue" && p.has_aim) {
            float best=1.01f;
            for (size_t j=0;j<spots.size();++j) {
                const auto& desk=spots[j];
                if (desk.zone!=zone || desk.kind!="clerk" || !desk.has_aim ||
                    glm::distance(p.p,desk.p)>2.85f) continue;
                const float d=glm::distance(p.aim,desk.aim);
                if (d<best) { best=d; p.counter=int(j); }
            }
        }
        if (p.has_aim) to = glm::vec2(p.aim.x - p.p.x, p.aim.z - p.p.z);
        if (p.kind == "group" || p.kind == "coffee") {
            // These edges never move. Keep indices so adding another site
            // can reallocate the spots without invalidating the groups.
            z.gatherings.push_back({int(&p - spots.data()), {}});
            auto& adjacent = z.gatherings.back().neighbours;
            glm::vec2 sum(0.f);
            for (const auto& other : spots) {
                if (&other == &p || other.zone != zone || other.kind != p.kind ||
                    std::abs(other.p.y - p.p.y) > .45f || glm::distance(other.p, p.p) >= 2.5f) continue;
                adjacent.push_back(int(&other - spots.data()));
                sum += glm::vec2(other.p.x - p.p.x, other.p.z - p.p.z);
            }
            if (!adjacent.empty() && (p.kind == "group" || !p.has_aim)) to = sum;
        }
        if (glm::dot(to, to) > 1e-4f) p.yaw = yaw_of(to);
    }
    // Where it is and how far it reaches: its people are there while a player is near.
    if (nodes.size() > node0) {
        z.cafe_guests = cafe_guests;
        z.late = late;
        for (size_t i = node0; i < nodes.size(); ++i) z.centre += nodes[i].p;
        z.centre /= float(nodes.size() - node0);
        for (size_t i = node0; i < nodes.size(); ++i) z.radius = std::max(z.radius, glm::distance(nodes[i].p, z.centre));
        if (zones.size() < size_t(zone)) zones.resize(size_t(zone));
        zones[size_t(zone) - 1] = std::move(z);
    }
    return nodes.size() > node0;
}

float World::Impl::road_s_of(glm::vec3 p) const {
    if (!road.at || road.length <= 0.0f) return 0.0f;
    float best = 0.0f, bd = 1e30f;
    for (float s = 0.0f; s < road.length; s = road.step(s, 4.0f)) {
        glm::vec3 q; glm::vec2 d;
        if (!road.at(s, q, d)) continue;
        const float dd = glm::distance(glm::vec2(q.x, q.z), glm::vec2(p.x, p.z));
        if (dd < bd) { bd = dd; best = s; }
    }
    return best;
}

void World::Impl::link_road() {
    auto in = paths.find("in13"), out = paths.find("out13");
    if (in == paths.end() || out == paths.end() || in->second.empty() || out->second.empty()) return;
    s_in = road_s_of(in->second.front());
    s_out = road_s_of(out->second.back());
    const std::vector<glm::vec3>& way = out->second;
    const float len = poly_len(way);
    for (out_clear = 2.0f; out_clear < std::min(len, 25.0f); out_clear += 0.25f) {
        glm::vec3 d; const glm::vec3 p = poly_at(way, len - out_clear, d);
        glm::vec2 f(d.x, d.z); if (glm::length(f) < 1e-4f) continue;
        f = glm::normalize(f);
        bool clear = true;
        for (const float side : { -1.0f, 1.0f }) {
            const glm::vec3 nose = p + glm::vec3(f.x, 0.0f, f.y) * kOutHalf + glm::vec3(-f.y, 0.0f, f.x) * side;
            float s = 0.0f, off = 0.0f, dist = 0.0f;
            clear &= locate(nose, s_out, s, off, dist) && off > kLane + 1.25f + 0.5f;      // (a bus is 2.5 m wide)
        }
        if (clear) break;
    }
}

int World::Impl::free_place(std::vector<Place>& v, const char* kind, bool random) {
    // (not a place of THE BEACH - a site with sunbeds: its stools and chairs are its own guests', who take them with
    //  free_in_zone. Without this the station's locals began the day on the beach bar's stools, 3 km from home.)
    bool beach[256] = {};
    for (const Place& s : seats) if (s.zone != 0 && s.kind == "sunbed") beach[s.zone] = true;
    std::vector<int> c;
    // (2026-12-10, agent mall2: and no place of ANY added site - free_place serves the first site's people only (the added
    //  sites' take theirs with free_in_zone). The shopping centre's 64 chairs and 38 benches were "free chairs" for the
    //  station's travellers 1 km away, as Shoreside's benches were for its locals.)
    for (size_t i = 0; i < v.size(); ++i) if (v[i].user < 0 && v[i].zone == 0 && !beach[v[i].zone] && (!kind || v[i].kind == kind)) c.push_back(int(i));
    if (c.empty()) return -1;
    return c[size_t(random ? rng.pick(int(c.size())) : 0)];
}

void World::Impl::release(Agent& a) {
    const int me = int(&a - agents.data());
    if (a.seat >= 0 && seats[size_t(a.seat)].user == me) seats[size_t(a.seat)].user = -1;
    if (a.spot >= 0 && spots[size_t(a.spot)].user == me) spots[size_t(a.spot)].user = -1;
    a.seat = a.spot = -1;
}


World::World() : d_(new Impl) {
    d_->brain.config().share_budget = true;
    d_->brain.config().full_background = 96;
}
World::~World() { d_->town_save(true); delete d_; }

bool World::load_site(const std::string& nav_file, glm::vec3 origin) {
    std::ifstream f(nav_file);
    if (!f) return false;
    d_->origin = origin;
    const bool ok = d_->parse(f);
    d_->link_road();
    source_.sites.clear();
    d_->site_files.assign(1,ok ? nav_file : std::string{});
    d_->nav_zones=0;
    if (ok) source_.sites.push_back({ nav_file, origin });
    return ok;
}
bool World::load_site_text(const std::string& text, glm::vec3 origin) {
    std::istringstream f(text);
    d_->origin = origin;
    const bool ok = d_->parse(f);
    d_->link_road();
    source_.sites.clear();
    d_->site_files.assign(1,std::string{});
    d_->nav_zones=0;
    return ok;
}
bool World::add_site(const std::string& nav_file, glm::vec3 origin) {
    std::ifstream f(nav_file);
    if (!f || d_->zones.size() >= 250) return false;
    const glm::vec3 keep = d_->origin;
    d_->origin = origin;
    const bool ok = d_->parse(f, uint8_t(d_->zones.size() + 1));
    d_->origin = keep;
    if (ok) {
        source_.sites.push_back({ nav_file, origin });
        d_->site_files.resize(d_->zones.size()+1);
        d_->site_files.back()=nav_file;
    }
    return ok;
}
bool World::add_site_text(const std::string& text, glm::vec3 origin, float turn) {
    std::istringstream f(text);
    if (d_->zones.size() >= 250) return false;
    const glm::vec3 keep = d_->origin;
    d_->origin = origin; d_->turn = turn; d_->turn_c = std::cos(turn); d_->turn_s = std::sin(turn);
    const bool ok = d_->parse(f, uint8_t(d_->zones.size() + 1));
    d_->origin = keep; d_->turn = 0.0f;
    return ok;
}
void World::set_eyes(const std::vector<glm::vec3>& at) { d_->eyes = at; d_->eye_dirs.clear(); }
void World::set_eye_dirs(const std::vector<glm::vec2>& fwd) { d_->eye_dirs = fwd; }
void World::set_presence(const std::vector<Presence>& players) { d_->presence = players; }
Brain& World::brain() { return d_->brain; }
int World::level(int id) const {
    const Impl& w = *d_;
    if (id >= 0 && size_t(id) < w.aslot.size()) return int(w.brain.level(w.aslot[size_t(id)]));
    if (id >= kMaxAgents && w.commute) return w.commute->level((id - kMaxAgents) / 2);
    return 0;
}
void World::set_road(Road road) { d_->road = std::move(road); d_->road_moved.reset(); d_->link_road(); }
const Road& World::road() const { return d_->road; }

void World::populate(uint32_t seed, int traffic) {
    Impl& w = *d_;
    w.shoreZone=-1;
    for (size_t z=1;z<w.site_files.size();++z) {
        const auto& file=w.site_files[z];
        if (file.ends_with("shoreside/shoreside.nav") || file.ends_with("shoreside\\shoreside.nav"))
            w.shoreZone=int(z);
    }
    w.town_begin(seed,w.shoreZone>=0 ? w.site_files[w.shoreZone] : std::string{});
    w.rng.s = seed ? seed : 1u;
    w.shuttle=-1;
    // Keep the shuttle and both manifests together even on a full island.
    // Allocate them in the usual order to preserve existing agent IDs.
    // (`gate`: the hall of another airport that the charter flies to. Its people are a world of their own, places/sector_people.cpp: the same
    // passengers are in both, and whoever sits in the cabin sees them sit there from the one airport to the other)
    const bool airport=std::any_of(w.spots.begin(),w.spots.end(),[](const Place& p){return p.kind=="marshal";});
    const bool charter=airport || std::any_of(w.spots.begin(),w.spots.end(),[](const Place& p){return p.kind=="gate";});
    const int crowdLimit=kTownSlots-(charter ? 1+Regional::passengers : 0);
    w.recoveries.clear();
    w.suspended.clear(); w.handoff.clear();
    w.agents.clear(); w.steps = 0; w.acc = 0.0f; w.is_replica = false;
    w.matches.clear(); w.outings.clear(); std::fill(std::begin(w.beach_last), std::end(w.beach_last), 0.0);
    w.brain.clear(); w.aslot.clear(); w.zone_slot.clear(); w.shown.clear(); w.car_shown.clear(); w.shown_step = -1; w.n_show_cut = w.n_show_held = w.n_show_real = 0;      // (THE BRAIN: everybody's slot anew - the commuters' with them, Commute::populate)
    w.n_overtakes = w.n_given_up = 0; w.obs_at.clear(); w.things.clear();
    for (auto* v : { &w.seats, &w.spots, &w.bays, &w.stops }) for (Place& p : *v) p.user = -1;
    auto person = [&](Role role) -> Agent* {
        if (int(w.agents.size()) >= crowdLimit) return nullptr;
        Agent a; a.kind = Kind::Person; a.role = role; a.look = dressed(uint8_t(w.rng.pick(256)), role);
        w.agents.push_back(a); return &w.agents.back();
    };
    w.srng.s = (seed ? seed : 1u) * 1664525u + 1013904223u; if (!w.srng.s) w.srng.s = 1u;
    if (w.site) {
        // ---- the staff, at their places from the start
        for (Role r : { Cashier, Cook, Cook, Server }) {
            Agent* a = person(r); if (!a) break;
            const char* kind = r == Cashier ? "cashier" : r == Cook ? "cook" : "serve";
            const int s = w.free_place(w.spots, kind);
            if (s >= 0) { a->pos = w.spots[size_t(s)].p; a->yaw = w.spots[size_t(s)].yaw; a->at_node = w.spots[size_t(s)].node; }
        }
        // ---- the locals: each has a seat outside that is "his", and starts on a seat somewhere
        std::vector<int> begun;      // (the shop's places somebody begins at: two on one place would push each other into the shelves)
        for (int i = 0; i < 14; ++i) {
            Agent* a = person(Local); if (!a) break;
            const int me = int(a - w.agents.data());
            // (THE SHOP, npc_shop.cpp: one of them works at its coffee counter, eight are its customers, each beginning
            //  somewhere else in a visit - so the shop is under way from the first moment)
            if (w.shop_open() && i % 5 != 0 && i <= 11) {
                a->barista = i == 1; a->patron = !a->barista; a->visit_out = a->patron;
                const int at = w.shop_pick(w.spots, { a->barista ? "barista" : i % 4 == 3 ? "queue" : "browse" }, glm::vec3(0.0f));
                if (at >= 0) { w.spots[size_t(at)].user = me; begun.push_back(at); a->pos = w.spots[size_t(at)].p; a->yaw = w.spots[size_t(at)].yaw; a->at_node = w.spots[size_t(at)].node; }
                if (a->barista) a->look = dressed(a->look, Clerk);
                continue;
            }
            a->home_seat = w.free_place(w.seats, i % 2 ? "picnic" : "bench");
            const char* kinds[4] = { "booth", "stool", "picnic", "chair" };
            const int s = w.free_place(w.seats, kinds[i % 4]);
            if (s >= 0) {
                w.seats[size_t(s)].user = me; a->seat = s;
                a->pos = w.seats[size_t(s)].p; a->yaw = w.seats[size_t(s)].yaw; a->pose = Pose::Sit; a->at_node = w.seats[size_t(s)].node;
                Task st; st.type = Sit; st.a = s; st.p = a->pos; st.yaw = a->yaw; st.time = w.rng.range(20.0f, 200.0f);
                a->tasks.push_back(st);
            } else if (!w.nodes.empty()) {
                const int n = w.rng.pick(w.home_nodes);
                a->pos = w.nodes[size_t(n)].p; a->at_node = n;
            }
        }
        for (int at : begun) w.spots[size_t(at)].user = -1;
        // ---- cars that stand parked (in the bays the visiting cars do not use)
        const auto aisle = w.paths.find("aisle");
        int parked = 0;
        for (size_t i = 0; i < w.bays.size() && parked < 5; ++i) {
            const bool visitors = aisle != w.paths.end() && !aisle->second.empty() &&
                                  w.bays[i].p.z > std::min(aisle->second.front().z, aisle->second.back().z) + kBayRunUp &&
                                  w.bays[i].p.z < std::max(aisle->second.front().z, aisle->second.back().z) - 1.0f;
            if (visitors || i % 2 == 0) continue;          // (the bays visitors can turn into are left to them)
            if (int(w.agents.size()) >= crowdLimit) break;
            Agent c; c.kind = Kind::Car; c.cs = Parked; c.pose = Pose::Park; c.look = uint8_t(w.rng.pick(256));
            { int k = car_kind_pick(float((uint32_t(c.look) * 2654435761u) >> 24 & 255u) / 256.0f); if (!kCarKind[k].station) k = kPickup; c.look = car_look(k, c.look); }      // (the traffic's mix; nothing too long for a bay)
            c.pos = w.bays[i].p; c.yaw = w.bays[i].yaw; c.bay = int(i);
            c.rear = c.pos - glm::vec3(std::sin(c.yaw), 0.0f, -std::cos(c.yaw)) * 1.35f;
            w.bays[i].user = int(w.agents.size());
            w.agents.push_back(c); ++parked;
        }
    }
    // ---- the traffic: spread round the course, half each way; those that pass the site on
    //      their right carry people who may get out there
    if (w.road.at && w.road.length > 100.0f) {
        const int n = std::max(traffic, 0);
        for (int i = 0; i < n && int(w.agents.size()) < crowdLimit; ++i) {
            Agent c; c.kind = Kind::Car; c.cs = Cruise; c.pose = Pose::Drive; c.look = uint8_t(w.rng.pick(256));
            c.dir = i % 2 && !w.road.one_way ? -1 : 1;
            c.s = w.road.loops.empty() ? w.road.length * (float(i) + w.rng.range(0.1f, 0.9f)) / float(n) : w.road.part((float(i / 2) + w.rng.range(0.1f, 0.9f)) / float((n + 1) / 2));      // (several circuits: each way spread over all of them)
            // The island fills every agent slot before the end of populate.
            // Assign patrols in the existing traffic, one per sector with
            // the same seeded position jitter as civilian cars.
            const bool island = w.stn_on && n >= 24 && w.road.length >= 8000.0f;
            const bool patrol = island ? (i + 1) * 8 / n != i * 8 / n : (i == 5 || i == 12);
            w.make_driver(c, patrol ? int(Police) : i == 8 ? int(Speeder) : -1); c.speed = c.v_want;
            w.agents.push_back(c);
            const int ci = int(w.agents.size()) - 1;
            if (c.dir > 0 && w.site && c.cls != Police) {
                const int riders = 1 + (w.rng.chance(0.5f) ? 1 : 0) + (w.rng.chance(0.2f) ? 1 : 0);
                for (int r = 0; r < riders; ++r) {
                    Agent* p = person(Traveller); if (!p) break;
                    p->hidden = true; p->car = ci; p->car_seat = r;
                    w.agents[size_t(ci)].riders[r] = int(p - w.agents.data());
                }
            }
            w.car_on_road(w.agents[size_t(ci)]);
        }
    }
    // ---- the soldiers on the run: two squads of six, two abreast, apart on the way
    if (w.run_len > 60.0f) {
        // Spread the same twelve runners along the island route in pairs.
        const bool pairs = w.stn_on && w.run_len > 600.0f;
        static const bool column = std::getenv("VIBE_TEST_SQUAD") != nullptr;      // VIBE_TEST_SQUAD=1: the runners as one column of twelve, two abreast (the trailer)
        for (int q = 0; q < (column ? 1 : pairs ? 6 : 2); ++q)
            for (int i = 0; i < (column ? 12 : pairs ? 2 : 6); ++i) {
                Agent* a = person(Runner); if (!a) break;
                a->run_dir = (q & 1) ? -1 : 1;
                a->run_s = std::clamp(w.run_len * (column ? 0.35f : pairs ? (float(q) + 0.5f) / 6.0f : (q ? 0.72f : 0.18f)) - float(a->run_dir) * float(i / 2) * 1.9f, 3.0f, w.run_len - 3.0f);
                a->run_side = (i % 2) ? 1.25f : 0.35f;
                a->pose = Pose::Run;
                w.step_runner(*a, 0.0f);
                glm::vec3 dir; poly_at(w.run_path, a->run_s, dir);
                a->yaw = yaw_of(glm::vec2(dir.x, dir.z) * float(a->run_dir));
            }
    }
    // ---- the police cars' officers (THE POLICE ON A CALL): hidden in their cars. Made BEFORE the added sites'
    //      people (they were made after them, 2026-12-03: an added site then gave every officer another number,
    //      which is what "npc: an added site's people ..." in tests/test_npc.cpp caught).
    for (size_t i = 0, n0 = w.agents.size(); i < n0 && int(w.agents.size()) < crowdLimit; ++i) {
        if (w.agents[i].kind != Kind::Car || w.agents[i].cls != Police) continue;
        Agent a; a.kind = Kind::Person; a.role = Officer; a.hidden = true; a.cm_place = int(i); a.cm_state = 0;
        a.look = uint8_t(((uint32_t(i) * 2654435761u >> 24) & 0x8Fu) | (uint32_t(Dress::Garrison) << 4) | kLookPolice);      // (kLookPolice: drawn in a police uniform - npc.h is_police, 2026-12-09)
        a.pos = w.agents[i].pos;
        w.agents[i].officer = int(w.agents.size());
        w.agents.push_back(a);
    }
    // THE POLICE STATION'S OWN CARS (npc_station.cpp; World::set_police_station): standing in its bays, each with its
    // officer. Made before the added sites' people (the world is full: whoever is made last is who the limit leaves out - not these); a world without a station is number for number what it was. The open bays 1, 4, 7 .., every third car in
    // a garage place; the first leaves on patrol after three quarters of a minute, the others after it.
    if (w.stn_on) {
        const std::vector<station::Bay>& sb = w.stn.plan.bays;
        w.stn_bays.resize(sb.size());
        int open = 0; for (const station::Bay& b : sb) open += b.garage ? 0 : 1;
        for (int k = 0; k < w.stn.cars && int(w.agents.size()) + 2 <= crowdLimit; ++k) {
            const int me = int(w.agents.size());
            int bay = -1;
            if (k % 3 == 2) bay = w.stn_bays.take(me, sb, true);
            else {
                const int want = open > 0 ? (1 + 3 * (k - k / 3)) % open : -1;
                if (want >= 0 && size_t(want) < sb.size() && !sb[size_t(want)].garage && w.stn_bays.owner[size_t(want)] < 0) { w.stn_bays.owner[size_t(want)] = me; bay = want; }
                else bay = w.stn_bays.take(me, sb);
            }
            if (bay < 0) break;
            Agent c; c.kind = Kind::Car; c.look = uint8_t(uint32_t(me) * 7u);
            w.make_driver(c, int(Police));
            c.cs = OnRoute; c.pose = Pose::Park; c.depot = 3; c.call_route = 8; c.speed = 0.0f; c.decided = true;
            c.pos = sb[size_t(bay)].p; c.yaw = sb[size_t(bay)].yaw;
            c.rear = c.pos - glm::vec3(std::sin(c.yaw), 0.0f, -std::cos(c.yaw)) * (Impl::kWheelbase * 0.5f);
            c.depot_t = station::rest_s(me) - (45.0f + 80.0f * float(k));
            w.agents.push_back(c);
            Agent a; a.kind = Kind::Person; a.role = Officer; a.hidden = true; a.cm_place = me; a.cm_state = 0;
            a.look = uint8_t(((uint32_t(me) * 2654435761u >> 24) & 0x8Fu) | (uint32_t(Dress::Garrison) << 4) | kLookPolice);
            a.pos = c.pos;
            w.agents[size_t(me)].officer = int(w.agents.size());
            w.agents.push_back(a);
        }
    }
    // ---- the people of the added sites (THE ADDED SITES): made last, so that everybody else
    //      has the number he had without them; asleep until a player comes near (wake_zones).
    w.zrng.s = (seed ? seed : 1u) * 2654435761u + 0x51ED270Bu; if (!w.zrng.s) w.zrng.s = 1u;
    for (Impl::Zone& z : w.zones) z.awake = false;
    auto populate_zone = [&](size_t zi, int limit) {
        const uint8_t zone = uint8_t(zi + 1);
        auto of_kind = [&](std::vector<Place>& v, const char* kind) {
            std::vector<int> c;
            for (size_t i = 0; i < v.size(); ++i) if (v[i].zone == zone && v[i].kind == kind) c.push_back(int(i));
            return c;
        };
        auto shuffled = [&](std::vector<int> c) {
            for (size_t i = c.size(); i > 1; --i) std::swap(c[i - 1], c[size_t(w.zrng.pick(int(i)))]);
            return c;
        };
        auto add = [&](Role role, int seat, int spot) {
            if (int(w.agents.size()) >= limit) return;
            Agent a; a.kind = Kind::Person; a.role = role; a.look = dressed(uint8_t(w.zrng.pick(256)), role);
            if (std::find(w.worker_zones.begin(), w.worker_zones.end(), zone) != w.worker_zones.end()) a.look = uint8_t((a.look & 0x8F) | (uint8_t(Dress::Worker) << 4));
            if (std::find(w.medic_zones.begin(), w.medic_zones.end(), zone) != w.medic_zones.end()) a.look = uint8_t((a.look & 0x8F) | (uint8_t(Dress::Medic) << 4));
            a.zone = zone; a.home_seat = seat; a.home_spot = spot; a.hidden = true; a.asleep = true;
            a.pos = w.zones[zi].centre;
            w.agents.push_back(a);
        };
        // at the desks: rather more than half of them taken; three round the meeting table; two on the way
        const std::vector<int> desks = shuffled(of_kind(w.seats, "desk")), meet = shuffled(of_kind(w.seats, "meet"));
        for (size_t i = 0; i < desks.size() && i < (desks.size() * 11 + 10) / 20; ++i) add(Desk, desks[i], -1);
        for (size_t i = 0; i < meet.size() && i < 3; ++i) add(Desk, meet[i], -1);
        if (!desks.empty()) for (int i = 0; i < 2; ++i) add(Floater, -1, -1);
        // outside: every group but one, most of those who look up, half of the apron's edge, half of the things to see to
        // (a site where people LIVE - `villagers` - has nobody else about: its groups, its views and its work are theirs - npc_village.cpp)
        const bool lived_in = w.zone_villagers.count(zone) != 0 || w.zone_riders.count(zone) != 0;
        const std::vector<int> group = of_kind(w.spots, "group"), watch = shuffled(of_kind(w.spots, "watch")),
                               edge = shuffled(of_kind(w.spots, "edge")), tech = shuffled(of_kind(w.spots, "tech"));
        // (an airbase - a site with guards - has no visitors: its groups are ground crew who talk)
        const std::vector<int> guard = of_kind(w.spots, "guard");
        const bool base = !guard.empty();
        const bool no_visitors = lived_in || !of_kind(w.seats, "sunbed").empty();      // (THE BEACH, below: its people keep hours - no visitors who are always there)
        for (size_t i = 0; i < group.size() && !no_visitors; ++i) if (i / 3 != 2) add(base ? Crew : Visitor, -1, group[i]);
        for (size_t i = 0; i < watch.size() && !no_visitors && i < (watch.size() * 2 + 2) / 3; ++i) add(Visitor, -1, watch[i]);
        for (size_t i = 0; i < edge.size() && !lived_in && i < edge.size() / 2; ++i) add(Visitor, -1, edge[i]);
        for (size_t i = 0; i < tech.size() && !lived_in && i < tech.size() / 2; ++i) add(Crew, -1, tech[i]);
        for (const char* trade : { "weld", "fit", "paint" })      // (the harbour's trades: one of the crew to each two places, at least one)
            { const auto at = of_kind(w.spots, trade); for (size_t i = 0; !lived_in && i < (at.size() + 1) / 2; ++i) add(Crew, -1, at[i]); }
        // the airfield: a guard at each of the gate's posts but one; pilots in a third of the
        // briefing room's seats (a briefing on); two more on the way between the buildings
        for (size_t i = 0; i + 1 < guard.size(); ++i) add(Guard, -1, guard[i]);
        // A dedicated sentry post is always staffed. Unlike the airfield's
        // guard spots it needs neither an off-duty slot nor visiting staff.
        for (int spot : of_kind(w.spots, "sentry")) add(Guard, -1, spot);
        const std::vector<int> brief = shuffled(of_kind(w.seats, "brief"));
        for (size_t i = 0; i < brief.size() && i < brief.size() / 3; ++i) add(Pilot, brief[i], -1);
        // (only where there is somewhere to go: a gate or a power station has guards and no rooms - the two stood in each other on its first
        //  node, in the middle of the road, for good. They keep their numbers, for the saves and for everybody made after them; 2026-12-31)
        if (base) for (int i = 0; i < 2; ++i) {
            const size_t me = w.agents.size(); add(Floater, -1, -1);
            bool any = false; for (const char* k : { "rail", "window", "coffee", "wall", "terrace", "point" }) any |= !of_kind(w.spots, k).empty();
            if (w.agents.size() > me) w.agents.back().no_place = !any;
        }
        // a squad at physical training: one on every "drill" spot
        for (int sp : of_kind(w.spots, "drill")) add(Drill, -1, sp);
        // THE POLICE STATION AND THE PRISON (2026-12-13; npc/station_fleet.h site_text - its spots are made of the place's
        // anchors): the booking officer, a guard on every post, two officers on their rounds; four inmates in the yard and two
        // who keep to their cells (its visitors are the "watch" spots' - above)
        for (int sp : of_kind(w.spots, "cop_desk")) add(Copper, -1, sp);
        for (int sp : of_kind(w.spots, "cop_post")) add(Copper, -1, sp);
        if (!of_kind(w.spots, "cop_walk").empty()) for (int i = 0; i < 2; ++i) add(Copper, -1, -1);
        {
            const std::vector<int> yard = of_kind(w.spots, "inmate"), cells = of_kind(w.spots, "inmate_cell");
            for (size_t i = 0; i < yard.size() && i < 4; ++i) add(Inmate, -1, yard[i]);
            for (int sp : of_kind(w.spots,"inmate_gym")) add(Inmate,-1,sp);
            for (size_t i = 0; i < cells.size() && i < 2; ++i) add(Inmate, -1, cells[i]);
        }
        // THE SPOTTERS' VIEWPOINT (2026-12-07, levels/city/places/spotting): the caravan's vendor, a spotter on three places in four
        // at the fence and on every ladder and the step
        for (int sp : of_kind(w.spots, "gallery")) {
            w.zones[zi].daytime_gallery = true;
            add(GalleryGuest,-1,sp);
        }
        for (int sp : of_kind(w.spots, "vendor")) add(Vendor, -1, sp);
        {
            const std::vector<int> fence = shuffled(of_kind(w.spots, "spotter")), high = of_kind(w.spots, "spotter_hi");
            for (size_t i = 0; i < fence.size() && i < (fence.size() * 3 + 3) / 4; ++i) add(Spotter, -1, fence[i]);
            for (int sp : high) add(Spotter, -1, sp);
        }
        // THE SHOPPING CENTRE (2026-12-10, agent mall2): a clerk at every till ("clerk" spots - a shop's counter, the
        // food court's, the cafe's, the supermarket's checkouts), and the site's shoppers, each beginning at a place to
        // look at goods ("browse") of his own
        for (int sp : of_kind(w.spots, "clerk")) add(Clerk, -1, sp);
        const auto servers=of_kind(w.spots,"waiter");
        for (int sp : servers) add(Clerk,-1,sp);
        if (!servers.empty()) {
            // Cafe chairs come in table order so a pair arrives together.
            auto chairs=of_kind(w.seats,"chair");
            const int guests=w.zones[zi].cafe_guests;
            if (guests<0) chairs=shuffled(std::move(chairs));
            for (int j=0;j<std::min(guests<0 ? 8 : guests,int(chairs.size()));++j)
                add(Shopper,chairs[size_t(j)],-1);
        }
        if (auto ns = w.zone_shoppers.find(zone); ns != w.zone_shoppers.end()) {
            const std::vector<int> browse = shuffled(of_kind(w.spots, "browse"));
            for (int i = 0; i < ns->second; ++i) add(Shopper, -1, browse.empty() ? -1 : browse[size_t(i) % browse.size()]);
        }
        // THE BEACH (npc/beach_day.h): a site with sunbeds has a bartender, a lifeguard, the day's guests (two in
        // three with a sunbed of their own) and the bar's evening guests - each there in his own hours.
        if (const std::vector<int> beds = shuffled(of_kind(w.seats, "sunbed")); !beds.empty()) {
            const std::vector<int> barman = of_kind(w.spots, "barman"), lifeguard = of_kind(w.spots, "lifeguard"), stools = shuffled(of_kind(w.seats, "stool"));
            int num = 0;
            // (THE GUESTS' CARS, npc/beach_cars.h: as many as there are bays for, their agents after the site's people)
            const beachcars::Park park{ w.bcars.mouth, w.bcars.into, w.bcars.length };
            int n_cars = 0;
            if (w.bcars.way_in.size() >= 2 && w.bcars.way_out.size() >= 2)
                for (const glm::vec4& b : w.bcars.bays) if (beachcars::usable(park, glm::vec3(b)) && n_cars < beachday::kCars) ++n_cars;
            std::vector<std::vector<int>> riders(size_t(std::max(n_cars, 0)));
            auto bather = [&](beachday::Who who, int seat, int spot, int car = -1) {
                const size_t n0 = w.agents.size();
                add(Bather, seat, spot);
                if (w.agents.size() > n0) {
                    Agent& a = w.agents.back();
                    a.b_who = uint8_t(who); a.b_num = uint16_t(car >= 0 ? beachday::kCarKey + uint32_t(car) : uint32_t(num));
                    // (how the renderer tells them apart - npc.h Dress::Beach: bit 7 the staff, bit 3 the bartender)
                    // (2026-12-09, agent cast2: a guest's bit 3 says where he is seen - set the bar's evening guests and the DJ, clear the
                    //  day's: the renderer's SCENES, player_body.cpp - swimwear by day, a summer dress at the bar)
                    const bool bar_guest = who == beachday::Evening || who == beachday::Dj;
                    a.look = uint8_t(who == beachday::Barman ? (a.look | 0x88) : who == beachday::Lifeguard ? ((a.look | 0x80) & ~0x08)
                                   : bar_guest ? ((a.look & 0x7F) | 0x08) : (a.look & 0x77));
                    if (car >= 0) riders[size_t(car)].push_back(int(n0));
                }
                ++num;
            };
            if (!barman.empty()) bather(beachday::Barman, -1, barman[0]);
            if (!lifeguard.empty()) bather(beachday::Lifeguard, -1, lifeguard[0]);
            for (int i = 0; i < beachday::kDayGuests; ++i) bather(beachday::Day, i < int(beds.size()) && i < beachday::kDayGuests * 2 / 3 ? beds[size_t(i)] : -1, -1, beachday::car_of(beachday::Day, i, n_cars));
            for (int i = 0; i < beachday::kEveningGuests; ++i) bather(beachday::Evening, i < int(stools.size()) ? stools[size_t(i)] : -1, -1, beachday::car_of(beachday::Evening, i, n_cars));
            // (THE EVENING's DJ, after the guests: their numbers - and with them their hours - stay what they were)
            if (const std::vector<int> dj = of_kind(w.spots, "dj"); !dj.empty()) bather(beachday::Dj, -1, dj[0]);
            for (int k = 0; k < n_cars && int(w.agents.size()) < limit; ++k) {
                if (riders[size_t(k)].empty()) continue;
                Agent c; c.kind = Kind::Car; c.cs = Parked; c.pose = Pose::Park; c.hidden = true; c.zone = zone;
                c.b_car = true; c.b_who = uint8_t(beachday::car_who(k)); c.b_num = uint16_t(beachday::kCarKey + uint32_t(k));
                c.look = uint8_t(w.zrng.pick(256));
                { int kd = car_kind_pick(float((uint32_t(c.look) * 2654435761u) >> 24 & 255u) / 256.0f); if (!kCarKind[kd].station) kd = kSaloon; c.look = car_look(kd, c.look); }      // (a family's car: nothing too long for a bay)
                c.pos = w.bcars.way_in.front() - glm::vec3(0.0f, 20000.0f, 0.0f); c.rear = c.pos;
                const int me = int(w.agents.size());
                for (size_t r = 0; r < riders[size_t(k)].size() && r < 3; ++r) { c.riders[r] = riders[size_t(k)][r]; w.agents[size_t(c.riders[r])].b_ride = me; w.agents[size_t(c.riders[r])].car_seat = int(r); }
                w.agents.push_back(c);
            }
        }
        w.add_villagers(zi, limit);
        w.add_riders(zi, limit);
    };
    for (size_t zi=0; zi<w.zones.size(); ++zi)
        if (w.zones[zi].cafe_guests<0 && !w.zones[zi].late) populate_zone(zi,crowdLimit);
    // THE ISLANDS: their places along the road (the course's point nearest each)
    w.islands.clear();
    if (w.road.at && w.road.length > 200.0f)
        for (size_t i = 0; i < w.island_hint.size(); ++i) {
            float best = 1e18f, bs = 0.0f;
            for (float s = 0.0f; s < w.road.length; s += 1.0f) {
                glm::vec3 p; glm::vec2 d;
                if (!w.road.at(s, p, d)) continue;
                const float q = (p.x - w.island_hint[i].x) * (p.x - w.island_hint[i].x) + (p.z - w.island_hint[i].z) * (p.z - w.island_hint[i].z);
                if (q < best) { best = q; bs = s; }
            }
            if (best < 4.0f * 4.0f) w.islands.push_back(glm::vec2(bs, i < w.island_reach.size() ? w.island_reach[i] : 6.0f));
        }
    // THE BUS: its stops laid out on the road - at each place one on either side (the point of the
    // course nearest the hint; the kerb 3.4 m right of the lane's middle as that side's bus
    // drives, on the verge); `bus_n` buses each way, spread round the course; the commuters
    // half at each place to begin with, at the stop for their way.
    w.bus_stops.clear();
    if (w.road.at && w.road.length > 200.0f && w.bus_n > 0 && w.bus_hint.size() >= 2) {
        w.hrng.s = (seed ? seed : 1u) * 2891336453u + 747796405u;
        for (size_t i = 0; i < w.bus_hint.size(); ++i) {
            float best = 1e18f, bs = 0.0f; glm::vec3 bp(0.0f); glm::vec2 bd(0.0f, -1.0f);
            for (float s = 0.0f; s < w.road.length; s += 2.0f) {
                glm::vec3 p; glm::vec2 d;
                if (!w.road.at(s, p, d)) continue;
                const float q = (p.x - w.bus_hint[i].x) * (p.x - w.bus_hint[i].x) + (p.z - w.bus_hint[i].z) * (p.z - w.bus_hint[i].z);
                if (q < best) { best = q; bs = s; bp = p; bd = d; }
            }
            for (int dir : { 1, -1 }) {
                Impl::BusStop st; st.dir = dir; st.place = int(i);
                st.fwd = bd * float(dir);
                // (the two stops of a place stand 24 m apart along the road: each a little before the place as its bus comes)
                st.s = w.wrap_s(bs - 12.0f * float(dir));
                glm::vec3 p = bp; glm::vec2 d = bd;
                w.road.at(st.s, p, d);
                st.fwd = d * float(dir);
                st.bay = i < w.bus_bay.size() ? std::max(w.bus_bay[i], 0.0f) : 0.0f;
                st.kerb = p + glm::vec3(-st.fwd.y, 0.0f, st.fwd.x) * (kLane + 1.0f + 2.4f + st.bay);
                if (w.ground_h) st.kerb.y = w.ground_h(st.kerb.x, st.kerb.z);
                w.station_stop(st);
                st.dest = i < w.bus_dest.size() ? w.bus_dest[i] : st.kerb;
                w.bus_stops.push_back(st);
            }
        }
        for (int i = 0; i < 2 * w.bus_n && int(w.agents.size()) < crowdLimit; ++i) {
            Agent c; c.kind = Kind::Car; c.cs = Cruise; c.pose = Pose::Drive; c.dir = i % 2 ? -1 : 1; c.bus = true;
            c.look = car_look(kTruck, uint8_t(w.hrng.pick(256)));
            c.cls = Slow; c.v_want = 15.0f; c.accel = 1.1f; c.side = 2.0f; c.gap_t = 1.9f; c.patience = 1e9f;
            // (the first of each way begins just short of the first place's stop: a bus soon after the game starts)
            c.s = w.wrap_s(w.bus_stops[size_t(w.bus_stop_of(0, c.dir))].s - float(c.dir) * (30.0f + w.road.length * float(i / 2) / float(w.bus_n)));
            c.speed = 0.0f;
            w.car_on_road(c);
            w.agents.push_back(c);
        }
        static const bool no_riders = std::getenv("VIBE_NO_BUS_RIDERS") != nullptr;      // VIBE_NO_BUS_RIDERS=1: nobody waits at the bus stops or rides (a film that wrecks one)
        for (int i = 0; !no_riders && i < 7 * int(w.bus_hint.size()) && int(w.agents.size()) < crowdLimit; ++i) {
            Agent a; a.kind = Kind::Person; a.role = Commuter; a.look = dressed(uint8_t(w.hrng.pick(256)), Commuter);
            a.cm_place = i % int(w.bus_hint.size());
            w.commuter_plan(a);
            a.pos = a.cm_spot; a.yaw = yaw_of(-w.bus_stops[size_t(a.cm_stop)].fwd);
            w.agents.push_back(a);
        }
    }
    // The hikers (step_hiker): made LAST, with their own chances; not there until a player is.
    if (w.ground_h && w.hikers) {
        w.hrng.s = (seed ? seed : 1u) * 747796405u + 2891336453u;
        for (int i = 0; i < 14 && int(w.agents.size()) < crowdLimit; ++i) {
            Agent a; a.kind = Kind::Person; a.role = Hiker; a.look = dressed(uint8_t(w.hrng.pick(256)), Hiker);
            a.hidden = true; a.hk_wait = 0.7f * float(i); a.pos = glm::vec3(0.0f, -20000.0f, 0.0f);
            if (i >= 14 - Impl::kCampers && !w.camps.empty()) a.hk_camper = i - (14 - Impl::kCampers);
            else if (!w.trails.empty()) w.trail_begin(a, i);
            w.agents.push_back(a);
        }
    }
    // Allocate permanent identities at the field, before the first snapshot.
    if (charter && w.agents.size()+1+Regional::passengers<=kTownSlots) {
        w.shuttle=int(w.agents.size());
        for (int i=0;i<=Regional::passengers;++i) {
            Agent a; a.regional=true; a.hidden=true; a.pos={1318,66.04f,-509};
            a.look=dressed(uint8_t(i*31+1), Commuter);
            if (!i && airport) { a.kind=Kind::Car; a.pose=Pose::Drive; a.bus=true; a.look=car_look(kTruck,0); a.cs=Parked; }
            w.agents.push_back(a);
        }
    }
    if (!w.residents) {
        std::vector<int> locals;
        for (size_t i=0;i<w.agents.size();++i)
            if (w.agents[i].zone==w.shoreZone && w.agents[i].role==Local) locals.push_back(int(i));
        // Preserve the established slots of other sites and traffic. Reuse
        // Shoreside visitors first, then fill up to one walker per entrance.
        int entrances=0, counter=-1;
        for (size_t j=0;j<w.spots.size();++j) if (w.spots[j].zone==w.shoreZone) {
            entrances+=w.spots[j].kind.starts_with("porch");
            if (w.spots[j].kind=="grocer") counter=int(j);
        }
        if (entrances && w.population.housing.beds()) {
            // Assign existing walkers before forming parties, even at the agent cap.
            for (size_t j=0;j<w.agents.size() && int(locals.size())<entrances;++j) {
                auto& a=w.agents[j];
                if (a.zone!=w.shoreZone || a.role!=Visitor || a.kind!=Kind::Person) continue;
                a.role=Local; a.home_spot=-1;
                locals.push_back(int(j));
            }
            while (int(locals.size())<entrances && w.agents.size()<kTownSlots) {
                Agent a; a.kind=Kind::Person; a.role=Local; a.zone=uint8_t(w.shoreZone);
                a.look=dressed(uint8_t(w.population.key(int(w.agents.size()))),Visitor);
                a.hidden=a.asleep=true; a.pos=w.zones[a.zone-1].centre;
                locals.push_back(int(w.agents.size())); w.agents.push_back(a);
            }
        }
        w.population.assign_homes(locals);
        for (int id:locals) {
            auto& a=w.agents[id];
            const auto address=w.population.address(id);
            if (address<100000) continue;
            const auto number=std::to_string((address-100000)/100);
            const auto porch="porch"+number, bed="mattress"+number;
            for (size_t j=0;j<w.spots.size();++j) if (w.spots[j].zone==a.zone) {
                if (w.spots[j].kind==porch) a.porch=int(j);
                if (w.spots[j].kind==bed) a.mattress=int(j);
            }
            if (id==locals.front()) a.home_spot=counter;
        }
    }
    // Append athletes after the other sites, buses, shuttle and residents.
    // Existing saves keep their agent numbers and the same random stream.
    auto athlete=[&](int spot,int partner) {
        Agent a;
        a.kind=Kind::Person; a.role=Athlete;
        a.look=dressed(uint8_t(w.population.key(int(w.agents.size()))),Athlete);
        a.zone=w.spots[spot].zone; a.home_spot=spot; a.tennis_partner=partner;
        a.hidden=a.asleep=true;
        a.pos=w.zones[a.zone-1].centre;
        w.agents.push_back(a);
    };
    for (size_t zi=0;zi<w.zones.size();++zi) {
        int opposite[3]{-1,-1,-1};
        for (int i=0;i<int(w.spots.size()) && w.agents.size()<kTownSlots;++i) {
            const auto& spot=w.spots[i];
            if (spot.zone!=zi+1) continue;
            const auto style=sports::station(spot.kind);
            if (!style || sports::fishing(style)) continue;
            if (!sports::tennis(style)) { athlete(i,-1); continue; }
            // A court needs both players, even near the agent limit.
            int& other=opposite[style-sports::court];
            if (other<0) { other=i; continue; }
            int first=int(w.agents.size());
            if (first+2<=kTownSlots && sports::side(spot.yaw)!=sports::side(w.spots[other].yaw)) {
                athlete(other,first+1);
                athlete(i,first);
            }
            other=-1;
        }
    }
    // Append roadside dining after the court pairs. This preserves existing
    // residents, hikers, bus passengers and athletes and their saved IDs.
    for (size_t zi=0; zi<w.zones.size(); ++zi)
        if (w.zones[zi].cafe_guests>=0 && !w.zones[zi].late) populate_zone(zi,kTownSlots);
    // Keep every existing resident's slot. Only field complete teams.
    for (int i=0;i<int(w.spots.size());++i) {
        const auto& spot=w.spots[i];
        const auto field=football::station(spot.kind);
        if (!field || !spot.zone) continue;
        football::Match match(int(w.agents.size()),field,spot.p,seed^uint32_t(i));
        if (match.first+2*match.side>kTownSlots) continue;
        for (int j=0;j<2*match.side;++j) athlete(i,-1);
        w.matches.push_back(match);
    }
    // Append the pier crew after the teams to preserve prior agent numbers.
    for (int i=0;i<int(w.spots.size()) && w.agents.size()<kTownSlots;++i)
        if (w.spots[i].zone && sports::fishing(sports::station(w.spots[i].kind))) athlete(i,-1);
    for (size_t zi=0; zi<w.zones.size(); ++zi)
        if (w.zones[zi].late) populate_zone(zi,kTownSlots);
    // Stable cohorts of adjacent slots with the same site and activity set.
    for (int i=0;i<int(w.agents.size());) {
        const auto& a=w.agents[i];
        if (!a.zone || (a.role!=Shopper && a.role!=Visitor && a.role!=Floater)) { ++i; continue; }
        const int type=int(w.population.key(i)%4);
        const int count=type==1 ? 3 : type ? 2 : 1;
        int end=i+1;
        while (end<i+count && end<int(w.agents.size()) && w.agents[end].zone==a.zone &&
               w.agents[end].role==a.role) ++end;
        if (end-i==count && count>1)
            for (int j=i;j<end;++j) w.population.parties[j]={i,end-1,town::Group(type)};
        i=end;
    }
    w.population.pair_hearts();
    auto& pop=w.population;
    if (w.residential_tower)
        pop.commuters=std::clamp(pop.stats.population-kTownSlots,0,w.n_commuters);
    for (int i=0;i<int(w.agents.size());++i) {
        const auto& a=w.agents[i];
        if (a.kind!=Kind::Person) continue;
        switch (a.role) {
        case Cashier: case Cook: case Server: case Desk: case Crew: case Guard:
        case Pilot: case Officer: case Vendor: case Clerk: case Copper:
            pop.staff[i]=true; break;
        case Local: pop.staff[i]=a.barista || (a.porch>=0 && a.home_spot>=0); break;
        default: break;
        }
    }
    for (auto& a:w.agents) if (a.kind==Kind::Person) w.town_bind(a);
    w.through_make();      // (after everybody: nobody's number changes)
    w.posts_make();        // (THE POSTS: npc_posts.cpp - and these after them)
    // The commuters (npc/commute.h): their own generator; the rest of the world is step for step what it is without them.
    if (w.commute) w.commute->populate((seed ? seed : 1u) * 2246822519u + 3266489917u, w.n_commuters);
    if (w.commute) w.commute->resume(w.population);
    w.snapshot(w.cur); w.prev = w.cur;
}

bool World::set_commute(const CommuteSetup& setup, int commuters) {
    Impl& w = *d_;
    w.commute.reset(); w.n_commuters = 0; w.residential_tower=false;
    if (commuters <= 0 || !w.road.at) return false;
    // (a lane with no points named "site:a+b": the site's own ways of those names, one after the other)
    CommuteSetup s = setup;
    for (CommuteLane& L : s.lanes) {
        if (!L.pts.empty() || L.name.rfind("site:", 0) != 0) continue;
        std::string rest = L.name.substr(5);
        for (size_t at = 0; at <= rest.size();) {
            const size_t plus = rest.find('+', at);
            const std::string nm = rest.substr(at, plus == std::string::npos ? std::string::npos : plus - at);
            auto it = w.paths.find(nm);
            if (it != w.paths.end()) L.pts.insert(L.pts.end(), it->second.begin(), it->second.end());
            if (plus == std::string::npos) break;
            at = plus + 1;
        }
    }
    // (a lane with no points named "site-turn:a": a left turn into the site's way `a` from the road's far lane -
    //  across the near one; the site's ways are made for the near lane only)
    for (CommuteLane& L : s.lanes) {
        if (!L.pts.empty() || L.name.rfind("site-turn:", 0) != 0) continue;
        auto it = w.paths.find(L.name.substr(10));
        if (it == w.paths.end() || it->second.size() < 3) continue;
        std::vector<glm::vec3> P = it->second;
        float sp = 0.0f, goff = 0.0f, dist = 0.0f;
        if (!w.locate(P[0], -1.0f, sp, goff, dist) || dist > 12.0f) continue;
        const int opp = goff > 0.0f ? -1 : 1;                  // (the path begins on the near side: the far lane drives the other way)
        glm::vec3 c0; glm::vec2 d0;
        if (!w.road.at(w.wrap_s(sp - float(opp) * 30.0f), c0, d0)) continue;
        const glm::vec2 f0 = d0 * float(opp);
        const glm::vec3 a = c0 + glm::vec3(-f0.y, 0.0f, f0.x) * kLane;
        // (into the path a few metres in, the way it runs there)
        float u = 0.0f; size_t k = 1;
        for (; k + 1 < P.size(); ++k) { u += glm::distance(P[k - 1], P[k]); if (u > 14.0f) break; }      // (where the way has turned off the road: its direction there is the smoothed lane's)
        const glm::vec3 b = P[k];
        const glm::vec2 tb = glm::normalize(glm::vec2(P[k + 1 < P.size() ? k + 1 : k].x - P[k - 1].x, P[k + 1 < P.size() ? k + 1 : k].z - P[k - 1].z));
        const float len = glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z));
        for (int i = 0; i <= 24; ++i) {
            const float x = float(i) / 24.0f, x2 = x * x, x3 = x2 * x;
            const glm::vec2 q = (2.0f * x3 - 3.0f * x2 + 1.0f) * glm::vec2(a.x, a.z) + (x3 - 2.0f * x2 + x) * f0 * len + (-2.0f * x3 + 3.0f * x2) * glm::vec2(b.x, b.z) + (x3 - x2) * tb * len;
            L.pts.push_back(glm::vec3(q.x, glm::mix(a.y, b.y, x), q.y));
        }
    }
    auto c = std::make_unique<Commute>();
    const bool ok = c->build(s, w.road, kLane);
    w.commute = std::move(c);                 // (kept even when not usable: its log says why)
    w.commute->set_land(w.land);
    if (w.solid) w.commute->set_solid(w.solid);
    w.residential_tower=ok && setup.residential_tower;
    w.n_commuters = ok ? std::min(commuters, kMaxCommuters) : 0;
    return ok;
}
void World::set_regional(const Regional& f, bool there) {
    Impl& w=*d_;
    if (w.is_replica || w.shuttle<0 || size_t(w.shuttle+Regional::passengers)>=w.agents.size()) return;
    if (!there) {
        for (int i=1;i<=Regional::passengers;i++) { Agent& a=w.agents[size_t(w.shuttle+i)]; if (a.gone<=0) { a.hidden=true; a.own_floor=false; } }
        return;
    }
    Agent& bus=w.agents[size_t(w.shuttle)];      // (at the other airport nobody: they walk)
    // The flight timetable owns the shuttle only while it is in service.
    // Rejoining it during a slide pulls a struck bus back through the car.
    if (bus.kind==Kind::Car && bus.gone<=0 && bus.shaken<=0) {
        bus.hidden=false; bus.pos=f.shuttle(); bus.yaw=Regional::pi-f.shuttle_angle();
        bus.bus_wait=f.doors() ? 1.f : 0.f;
        bus.speed=f.shuttle_speed();
    }
    // Aboard a shuttle that something has moved, they are where it is now.
    const glm::vec3 stop=f.shuttle();
    const float turned=bus.yaw-(Regional::pi-f.shuttle_angle());
    const auto carried=[&](glm::vec3 p) {
        const glm::vec3 d=p-stop;
        const float s=std::sin(turned), c=std::cos(turned);
        return bus.pos+glm::vec3(d.x*c-d.z*s,d.y,d.x*s+d.z*c);
    };
    const bool noBus=bus.hidden || bus.gone>0;
    for (int i=0;i<Regional::passengers;i++) {
        const size_t who=size_t(w.shuttle+1+i);
        Agent& a=w.agents[who];
        if (a.gone>0) { a.own_floor=false; continue; }
        const bool visiting=f.phase==Regional::Stand;
        Regional::Itinerary way;
        if (visiting) way=f.itinerary(i);
        const auto r=visiting ? f.rider(way,i,f.t) : f.rider(i);
        a.hidden=!r.visible || (r.aboard && noBus);
        if (a.hidden) {
            a.act=uint8_t(Act::None); a.act_t=0; a.style=0; a.own_floor=false;
            w.passenger_ahead(who,[&](float) { return r; });
            continue;
        }
        const auto world=[&](Passenger q) {
            if (q.aboard) { q.pos=carried(q.pos); q.feet=carried(q.feet); q.aim=carried(q.aim); q.yaw+=turned; }
            return q;
        };
        w.passenger_put(a,world(r));
        w.passenger_ahead(who,[&](float t) { return world(visiting ? f.rider(way,i,f.t+t) : r); });
    }
}

void World::ride_along(const Regional& f, std::vector<View>& shown) const {
    const Impl& w=*d_;
    if (w.is_replica || w.shuttle<0) return;
    // (who they are does not go by their number here: it is another one in the people of the other airport, and the same eight sit there)
    for (int i=0;i<Regional::passengers;i++)
        if (const size_t who=size_t(w.shuttle+1+i); who<shown.size() && shown[who].id==who && shown[who].kind==Kind::Person)
            shown[who].cast=((640u+uint32_t(i))<<8 | shown[who].look)+1u;
    if (!f.moving()) return;
    for (int i=0;i<Regional::passengers;i++) {
        const size_t who=size_t(w.shuttle+1+i);
        if (who>=shown.size() || who>=w.agents.size() || shown[who].id!=who || shown[who].hidden || w.agents[who].gone>0) continue;
        const auto r=f.rider(i);
        if (!r.visible) { shown[who].hidden=true; continue; }
        View& v=shown[who];
        v.pos=r.pos+f.turn*glm::vec3(0,r.seat_lift,0);
        v.yaw=wrap_pi(r.yaw); v.pose=Pose::Sit; v.style=kStyleRider; v.speed=0;
        v.tilt={f.pitch,f.roll};
    }
}

void World::set_time_of_day(float hours) {
    if (!std::isfinite(hours)) return;
    d_->hours=std::clamp(hours,0.f,23.99999f);
    d_->population.observe(d_->hours);
}
void World::set_fair_weather(float fair) { d_->fair = fair; }
void World::set_roofs(std::function<bool(glm::vec3)> over) { d_->roof_over = std::move(over); }
void World::horn(glm::vec3 pos, float yaw) {
    if (d_->is_replica) return;
    for (Agent& a : d_->agents)
        if (a.kind == Kind::Person && a.pose == Pose::Walk && !a.hidden && a.mood == Mood::Calm && std::abs(a.pos.y - pos.y) < 3.0f &&
            horn::ahead({ pos.x, pos.z }, yaw, { a.pos.x, a.pos.z }, 0.0f, 14.0f, 2.4f) >= 0.0f) a.scurry = d_->clock + horn::kScurry;
}
void World::set_beach_cars(const BeachCarSetup& setup) { d_->bcars = setup; }
World::BeachCount World::beach_count() const {
    BeachCount c;
    for (const Agent& a : d_->agents) {
        if (a.kind == Kind::Car && a.b_car && !a.hidden && a.gone <= 0.0f) { ++c.cars; if (a.cs == OnPath) ++c.cars_driving; }
        if (a.kind != Kind::Person || a.role != Bather || a.asleep) continue;
        if (a.b_away) ++c.away; else if (a.b_leave) ++c.leaving; else { ++c.here; if (a.pose == Pose::Sit) ++c.sitting; if (a.b_out >= 0) { ++c.together; c.playing += beachlife::game(a.style) ? 1 : 0; } }
    }
    return c;
}
std::string World::commute_log() { return d_->commute ? d_->commute->take_log() : std::string(); }
std::string World::commute_census() const { return d_->commute ? d_->commute->census() : std::string(); }
World::CommuteCount World::commute_count() const { return d_->commute ? d_->commute->counts() : CommuteCount{}; }
bool World::commute_route(const std::string& through, std::vector<glm::vec4>& pts) const { return d_->commute && d_->commute->route(through, pts); }

void World::set_bus(std::vector<glm::vec3> stops, std::vector<glm::vec3> dests, int buses, std::vector<float> bays) { d_->bus_hint = std::move(stops); d_->bus_dest = std::move(dests); d_->bus_n = buses; d_->bus_bay = std::move(bays); }
void World::set_islands(std::vector<glm::vec3> at, std::vector<float> reach) { d_->island_hint = std::move(at); d_->island_reach = std::move(reach); }
float World::Impl::island_push(float s) const {
    float p = 0.0f;
    for (const glm::vec2& I : islands) {
        const float d = std::abs(sdiff(s, I.x)) - I.y;
        p = std::max(p, d <= 0.0f ? kIslandPush : kIslandPush * std::max(0.0f, 1.0f - d / kIslandEase));
    }
    return p;
}
void World::set_bus_routes(int place, std::vector<std::vector<glm::vec3>> routes, bool inside) {
    if (place < 0) return;
    if (d_->bus_routes.size() <= size_t(place)) { d_->bus_routes.resize(size_t(place) + 1); d_->bus_inside.resize(size_t(place) + 1, 0); }
    d_->bus_routes[size_t(place)] = std::move(routes); d_->bus_inside[size_t(place)] = inside ? 1 : 0;
}
void World::set_bus_shops(int place) { d_->bus_shops = place; }
bool World::bus_stop(int i, glm::vec3& kerb, float& yaw, bool* station) const {
    if (i < 0 || size_t(i) >= d_->bus_stops.size()) return false;
    kerb = d_->bus_stops[size_t(i)].kerb; yaw = yaw_of(d_->bus_stops[size_t(i)].fwd);
    if (station) *station = !d_->bus_stops[size_t(i)].lines.empty();
    return true;
}
std::string World::bus_census() const {
    std::ostringstream o;
    o.setf(std::ios::fixed); o.precision(1);
    const auto& ag = d_->agents;
    o << "[bus] left behind at the door " << d_->n_bus_left_behind << ", put on past a hold-up out of sight " << d_->n_bus_pushed << '\n';
    for (size_t i = 0; i < ag.size(); ++i) {
        const Agent& b = ag[i];
        if (!b.bus) continue;
        int seated = 0; for (int k = 0; k < 32; ++k) seated += (b.bus_seats >> k) & 1u;
        o << "[bus] " << i << " s " << b.s << " dir " << b.dir << " v " << b.speed << " cs " << int(b.cs) << " at " << b.bus_at << " wait " << b.bus_wait
          << " dwell " << b.bus_dwell << " last " << b.bus_last << " seats " << seated << " lead " << b.lead_key << " gap " << b.lead_gap << " jam " << b.jam << " gone " << b.gone;
        for (size_t j = 0; j < ag.size(); ++j) {
            const Agent& p = ag[j];
            if (p.role == Commuter && p.cm_bus == int(i) && (p.cm_state == 1 || p.cm_state == 6 || p.cm_state == 7))
                o << " | holds " << j << " st " << int(p.cm_state) << " t " << p.cm_t << " gone " << p.gone << (p.hidden ? " hidden" : "") << " door " << glm::distance(p.pos, d_->bus_door_out(b));
        }
        o << '\n';
    }
    return o.str();
}
void World::set_ground(std::function<float(float, float)> height, std::function<bool(float, float)> walkable) { d_->ground_h = std::move(height); d_->ground_ok = std::move(walkable); }

void World::set_trails(std::vector<std::vector<glm::vec2>> lines) {
    d_->trails.clear();
    for (auto& l : lines) {
        if (l.size() < 2) continue;
        Impl::Trail t; t.p = std::move(l); t.s.push_back(0.f);
        for (size_t i = 1; i < t.p.size(); ++i) t.s.push_back(t.s.back() + glm::distance(t.p[i - 1], t.p[i]));
        if (t.s.back() > 60.f) d_->trails.push_back(std::move(t));
    }
}

void World::set_camps(std::vector<Camp> camps, float top) { d_->camps = std::move(camps); d_->camp_top = top; }

void World::set_run_path(
std::vector<glm::vec3> pts) { source_.run = pts; d_->run_path = std::move(pts); d_->run_len = poly_len(d_->run_path); }

bool World::kill(int id) {
    Impl& w = *d_;
    if (!w.is_replica && w.commute && id >= kMaxAgents) { const bool ok = w.commute->kill(id - kMaxAgents); if (ok) w.snapshot(w.cur); return ok; }
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& a = w.agents[size_t(id)];
    if (a.gone > 0.0f) return false;
    if (a.kind == Kind::Car) {
        // The driver of a car that has nobody of this world at its wheel (the traffic the other
        // way). One with a driver of its own: that one is shot under his own number.
        if (a.driverless || a.pose != Pose::Drive) return false;
        for (int r : a.riders) if (r >= 0 && w.agents[size_t(r)].hidden && w.agents[size_t(r)].car_seat == 0) return false;
        a.driverless = true; a.abandoned = 0.0f; a.pose = Pose::Park;
        w.snapshot(w.cur);
        return true;
    }
    if (a.hidden && a.car < 0) return false;
    w.release(a);
    if (a.car >= 0) {
        Agent& c = w.agents[size_t(a.car)];
        if (a.hidden) {
            // (in the car: with its driver dead it rolls to a stop - step_car)
            for (int& r : c.riders) if (r == id) r = -1;
            if (a.car_seat == 0 && !c.driverless) { c.driverless = true; c.abandoned = 0.0f; c.pose = Pose::Park; }
        } else {
            // (its car does not wait for it)
            for (int& r : c.riders) if (r == id) { r = -1; if (c.out > 0) --c.out; }
        }
    }
    // (THE DRIVER IS THE OFFICER, 2026-12-13: a police car's officer shot out of his car - the car has nobody now. It stands
    //  empty where it is, its call over, and is cleared as any car whose driver was shot; never a new driver in view.)
    if (a.role == Officer && a.cm_place >= 0 && size_t(a.cm_place) < w.agents.size()) {
        Agent& pc = w.agents[size_t(a.cm_place)];
        // (one of the two of a post's crew: the other one takes the wheel from now on)
        if (const int m = pc.mate; pc.officer == id && m >= 0 && size_t(m) < w.agents.size() && w.agents[size_t(m)].gone <= 0.0f && w.agents[size_t(m)].cm_state != kOfficerDown) {
            std::swap(pc.officer, pc.mate); w.agents[size_t(m)].cm_seat = -1; a.cm_seat = 1;
        } else if (pc.kind == Kind::Car && pc.officer == id && !pc.driverless) { pc.driverless = true; pc.abandoned = 0.0f; pc.pose = Pose::Park; }
    }
    const bool runner = a.role == Runner;
    // (THE CROWD: who sees him fall is frightened - a Fall where he stood)
    if (!a.hidden) { Threat t; t.pos = a.pos; t.loud = crowd::kFallDb; t.kind = ThreatKind::Fall; w.threats_in.push_back(t); w.falls.push_back({ a.pos, w.clock }); }
    a.mood = Mood::Calm; a.fear = 0.0f; a.taken = false; a.body = 0; a.ring = -1; a.rising = false;
    // (shot IN A FIGHT or while held: the fight has him no more - step_person's fight branch comes before the count to
    // somebody new, and World::fight lets nobody go who is hidden: he would never be replaced, his car never have him back)
    a.fight = a.fight_back = a.fight_homed = false; a.fight_v = 0.0f; a.talk_hold = false;
    a.tasks.clear(); a.route.clear(); a.act = 0; a.car = -1; a.hidden = true; a.speed = 0.0f;
    a.gone = runner ? 1e9f : 75.0f;
    if (a.role == Officer) a.cm_state = kOfficerDown;                // (a soldier who fell is not replaced)
    a.pos.y -= 20000.0f;                           // (out of everybody's way)
    w.snapshot(w.cur);
    return true;
}

bool World::hold(int id, bool on, glm::vec3 face, float lasts) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& a = w.agents[size_t(id)];
    if (a.kind != Kind::Person || a.hidden) return false;
    a.talk_hold = on; a.talk_to = face; a.talk_left = lasts;
    return true;
}

bool World::fight(int id, bool on, glm::vec3 to, float speed, bool crouch, glm::vec3 face, uint8_t stance, bool through) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& a = w.agents[size_t(id)];
    if (a.kind != Kind::Person || a.hidden || a.gone > 0.0f) return false;
    if (!on) {
        if (!a.fight) return true;
        a.fight = false; a.fight_v = 0.0f; a.manner = 0;
        if (a.mood == Mood::Hide) a.mood = Mood::Calm;
        a.fight_back = a.fight_homed && a.role != Officer;      // (an officer: his car's call has him at once)
        a.fight_homed = false;
        return true;
    }
    if (!a.fight && !a.fight_back) { a.fight_home = a.pos; a.fight_home_yaw = a.yaw; a.fight_home_style = a.style; a.fight_homed = true; }
    else if (a.fight_back) a.fight_homed = true;      // (taken again on his way back: home is still where it was)
    a.fight = true; a.fight_back = false;
    if (Item(a.item & 15) == Item::Phone || Item(a.item & 15) == Item::Cup || Item(a.item & 15) == Item::Clipboard) a.item = uint8_t(a.item & 0xF0u);      // (a busy officer called to the fight puts his phone away: npc/armed.h busy_officer)
    a.fight_to = to; a.fight_v = std::max(speed, 0.0f); a.fight_crouch = crouch; a.fight_face = face; a.fight_stance = stance; a.fight_through = through;
    return true;
}

bool World::can_take_car(int id) const {
    const Impl& w = *d_;
    // (a commuter's car: its view number from kMaxAgents - npc/commute.h can_take)
    if (!w.is_replica && id >= kMaxAgents && id < kMaxViews) return w.commute && w.commute->can_take(id - kMaxAgents);
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    const Agent& c = w.agents[size_t(id)];
    // (whatever it is doing and whoever sits in it: a car that stands, or barely rolls - the shuttle bus too: bus_taken)
    return c.kind == Kind::Car && c.gone <= 0.0f && std::abs(c.speed) <= kTakeSpeed;
}

void World::set_walkers(const std::vector<glm::vec3>& feet, const std::vector<WalkerMotion>& motion) {
    d_->walkers = feet;
    auto& out=d_->walker_motion;
    out.resize(feet.size());
    for (size_t i=0;i<feet.size();++i) {
        out[i]=motion.size()==feet.size() ? motion[i] : WalkerMotion{uint32_t(i),{}};
        auto& v=out[i].velocity;
        const float speed=glm::length(v);
        if (!std::isfinite(speed)) v={};
        else if (speed>10.f) v*=10.f/speed;
    }
}
void World::set_obstacles(const std::vector<Obstacle>& obs) { d_->obstacles = obs; }
void World::set_scene_clear(const std::vector<SceneClear>& boxes) { d_->scene_clear = boxes; }
void World::set_nav(NavQuery* nav) { d_->nav = nav; }
void World::set_cover_spots(std::function<void(glm::vec3, float, std::vector<CoverPoint>&)> spots) { d_->cover_spots = std::move(spots); }
void World::set_floor(std::function<float(glm::vec3)> solid_top) { d_->floor_top = std::move(solid_top); }
bool World::nav_site(const std::string& nav_file, bool on) {
    for (size_t i = 0; i < d_->site_files.size() && i < 64; ++i)
        if (!nav_file.empty() && d_->site_files[i] == nav_file) { if (on) d_->nav_zones |= 1ull << i; else d_->nav_zones &= ~(1ull << i); return true; }
    return false;
}
std::string World::walk_state(int id) const {
    const Impl& w = *d_;
    if (id < 0 || size_t(id) >= w.agents.size()) return "no agent (a commuter or a replica's)";
    const Agent& a = w.agents[size_t(id)];
    static const char* tn[] = { "GoNode", "GoPoint", "Sit", "Stand", "EnterCar", "DoAct" };
    char b[320];
    if (a.kind == Kind::Car) {
        std::snprintf(b, sizeof(b), "cs %d s %.1f dir %d lat %.2f v %.1f, behind %d at %.1f m, stood %.0f s, held %.0f s, jam %.0f, on foot before it %d, overtaking %d, manoeuvre %d", int(a.cs), double(a.s), int(a.dir), double(a.lat), double(a.speed),
                      a.lead_key, double(a.lead_gap), double(a.still_t), double(a.held), double(a.jam), int(a.walker_pass.active()), int(a.ov), int(a.man_st));
        return b;
    }
    const char* way = "other";
    int step = -1;
    if (a.fight || a.fight_back) way = "fight";
    else if (!a.tasks.empty()) {
        const Task& t = a.tasks.back(); step = int(t.step);
        if (t.type == GoNode) way = !a.nav_pts.empty() ? (a.nav_i + 1u >= a.nav_pts.size() && a.nav_tail ? "navmesh last bit off the mesh" : "navmesh") : t.step == 1 ? "navmesh waiting" : "site graph";
        else if (t.type == GoPoint) way = "GoPoint (to a seat or spot)";
    }
    std::snprintf(b, sizeof(b), "role %d zone %d task %s step %d way '%s' corner %d of %d crowd %d node %d own height %.3f aside %.1f, mood %d taken %d gone %.0f act %d talk %d%s", int(a.role), int(a.zone),
                  a.tasks.empty() ? "none" : tn[std::min<int>(int(a.tasks.back().type), 5)], step, way, int(a.nav_i), int(a.nav_pts.size()), int(a.crowd), int(a.at_node), double(a.pos.y), double(a.aside),
                  int(a.mood), int(a.taken), double(a.gone), int(a.act), int(a.talk_hold), a.hidden ? " hidden" : a.asleep ? " asleep" : "");
    return b;
}
World::NavCount World::nav_count() {
    NavCount n = d_->nav_n; n.walking = 0;
    n.crowd = d_->crowd_n; n.crowd_calls = d_->crowd_calls;
    n.crowd_us = d_->crowd_steps ? float(d_->crowd_ns / 1000.0 / d_->crowd_steps) : 0.0f;
    n.walk_plans = d_->walk_plans;
    n.walk_us = d_->crowd_steps ? float(d_->walk_ns / 1000.0 / d_->crowd_steps) : 0.0f;      // (crowd_steps: the world's steps since)
    d_->crowd_ns = 0.0; d_->crowd_steps = 0; d_->crowd_calls = 0;
    d_->walk_ns = 0.0; d_->walk_plans = 0; d_->walk_calls = 0;
    for (const Agent& a : d_->agents) n.walking += a.kind == Kind::Person && !a.nav_pts.empty();
    return n;
}
void World::set_space(VehicleSpace* space) {
    if (d_->space && d_->space != space) d_->space->drop_system(VSys::Traffic);
    d_->space = space;
    d_->planner.set_space(space);
}

bool World::push_car(int id, glm::vec3 dv, float spin, bool crash) {
    Impl& w = *d_;
    if (w.is_replica || id < 0) return false;
    if (id >= kMaxAgents) return w.commute ? w.commute->push(id - kMaxAgents, dv, spin, crash) : false;      // (a commuter's car: views from kMaxAgents on)
    if (size_t(id) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.gone > 0.0f || !std::isfinite(dv.x + dv.z + spin)) return false;
    glm::vec2 d(dv.x, dv.z);
    const float hit = glm::length(d);
    if (hit > 30.0f) d *= 30.0f / hit;
    const glm::vec2 f(std::sin(c.yaw), -std::cos(c.yaw));
    const bool driving = c.cs == Cruise || c.cs == Approach || c.cs == OnPath || c.cs == OnRoute;
    if (c.regional && (hit>.001f || std::abs(spin)>.001f)) {
        // This scripted vehicle is parked as far as the road driver is concerned.
        // Transfer its actual speed once, then let the ordinary slide handle the hit.
        d+=f*c.speed;
        c.speed=0;
        c.bus_wait=0;
        c.shaken=2.f;
    } else if (driving && std::abs(c.speed) > 1.5f && (car_slide::crash_of(hit) || crash)) {
        // A REAL CRASH WHILE IT DRIVES (2026-12-12, round 2, the owner): the blow went into its driver's speed and the driver
        // then braked to a stand on its lane - a car struck from the side at 50 km/h drove straight on as if on rails, one
        // struck head-on stopped dead. Now its own motion and the blow are one slide: it goes where the two together take it,
        // the driver stamps on the brake (car_slide's braked slide, as a parked car struck), and it stands shaken a while.
        d += f * c.speed;                                 // (its speed is signed: under 0 it backs)
        c.speed = 0.0f;
    } else if (driving && std::abs(c.speed) > 1.5f) {
        // (what goes along it is its speed; a car that reverses is not thrown forward. 2026-12-09: what the blow takes
        //  past a stand is not lost - a car struck head-on is thrown back, it does not stop dead - it slides)
        const float along = glm::dot(d, f);
        const float to = c.speed + along;
        if (c.reverse ? to <= 0.0f : to >= 0.0f) { c.speed = to; d -= f * along; }
        else { d += f * (to - along); c.speed = 0.0f; }       // (stopped, and the rest of the blow along it slides it on)
    } else if (driving) {
        // (standing or at a crawl - waiting at a light, in a queue, leaned on by a player: the blow is all slide, its
        //  driver's speed nothing; it rolls with its brakes let go a moment - npc/car_slide.h)
        c.speed = 0.0f;
    }
    if ((car_slide::crash_of(hit) || crash)) c.show_snap = true;      // (round 3: it is drawn where it is at the blow - show())
    c.knock_loose = car_slide::rule().loose_time;
    if (crash) c.crash_hold = 1.5f;
    c.knock += d;
    c.knock_w = std::clamp(c.knock_w + spin, -2.5f, 2.5f);
    if (hit > 3.0f && (c.cs == Cruise || c.cs == Approach)) c.shaken = std::max(c.shaken, std::min(2.0f + hit * 0.4f, 7.0f));
    if (c.ov == 1) c.ov = 2;
    return true;
}

// WRECKS ON THE ROADS (npc.h, 2026-12-05).
void World::wrecks(std::vector<Wreck>& out) const {
    out.clear();
    const Impl& w = *d_;
    if (w.is_replica) return;
    for (size_t i = 0; i < w.agents.size(); ++i) {
        const Agent& c = w.agents[i];
        if (c.kind != Kind::Car || !c.driverless || c.gone > 0.0f || c.hidden || c.abandoned < 5.0f) continue;
        Wreck r; r.view = int(i); r.pos = c.pos; r.yaw = c.yaw; r.look = c.look;
        r.hl = Impl::body_of(c).half_l; r.hw = Impl::body_of(c).half_w;
        out.push_back(r);
    }
    if (w.commute) {
        std::vector<Wreck> cw;
        w.commute->wrecks(cw);
        for (Wreck& r : cw) { r.view += kMaxAgents; out.push_back(r); }
    }
}
void World::wrecks_cleared(std::vector<int>& out) {
    out.clear();
    Impl& w = *d_;
    out.swap(w.cleared_wrecks);
    if (w.commute) { std::vector<int> cw; w.commute->wrecks_cleared(cw); for (int v : cw) out.push_back(v + kMaxAgents); }
}
void World::commute_lanes(std::vector<std::vector<glm::vec3>>& out) const { out.clear(); if (d_->commute) d_->commute->lanes(out); }
bool World::tow_wreck(int view) {
    Impl& w = *d_;
    if (w.is_replica || view < 0) return false;
    if (view >= kMaxAgents) return w.commute ? w.commute->tow(view - kMaxAgents) : false;
    if (size_t(view) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(view)];
    if (c.kind != Kind::Car || !c.driverless || c.gone > 0.0f) return false;
    w.car_leaves(c, 60.0f);
    w.snapshot(w.cur);
    return true;
}

// ROOM FOR A TALK AT THE BAR (npc.h keep_stools).
int World::keep_stools(glm::vec3 at, float r, int except) {
    Impl& w = *d_;
    int asked = 0;
    if (w.is_replica || (r <= 0.0f && w.keep_r <= 0.0f)) return 0;
    w.keep_at = at; w.keep_r = r;
    for (size_t i = 0; i < w.seats.size(); ++i) {
        Place& s = w.seats[i];
        const bool in = r > 0.0f && s.kind == "stool" && std::abs(s.p.y - at.y) < 1.6f && glm::distance(glm::vec2(s.p.x, s.p.z), glm::vec2(at.x, at.z)) < r;
        if (!in) { if (s.user == Impl::kSeatKept) s.user = -1; continue; }
        asked += clear_seat_(i, Impl::kSeatKept, except);
    }
    return asked;
}

// Whoever of this world sits on seat i, or is on his way to it, is asked to leave it; a free seat is marked `marker` (nobody's:
// taken for every choice). 1: somebody was asked by this call. (keep_stools, set_player_seats)
int World::clear_seat_(size_t i, int marker, int except) {
    Impl& w = *d_;
    Place& s = w.seats[i];
    if (s.user < 0) { s.user = marker; return 0; }
    if (s.user >= int(w.agents.size()) || s.user == except || w.agents[size_t(s.user)].talk_hold) return 0;
    Agent& a = w.agents[size_t(s.user)];
    if (a.kind != Kind::Person || a.seat != int(i) || a.tasks.empty() || a.act != 0) return 0;      // (in the middle of sitting down or getting up: next time)
    Task& t = a.tasks.back();
    if (t.type == Sit && a.pose == Pose::Sit) { const int n = t.time > 0.0f ? 1 : 0; t.time = 0.0f; return n; }      // (he gets up now, as he would have later - and his next seat is another)
    if (a.pose != Pose::Sit) { a.tasks.clear(); a.route.clear(); w.release(a); s.user = marker; return 1; }          // (on his way to it: he thinks again)
    return 0;
}

// THE PLAYERS' SEATS (npc.h seat_list, set_player_seats).
void World::seat_list(std::vector<SeatInfo>& out) const {
    const Impl& w = *d_;
    out.clear();
    out.reserve(w.seats.size());
    for (const Place& s : w.seats) {
        SeatInfo i;
        i.kind = s.kind; i.p = s.p; i.yaw = s.yaw;
        i.taken = s.user >= 0 && s.user < int(w.agents.size());
        i.player = s.user == Impl::kSeatPlayer;
        out.push_back(std::move(i));
    }
}
int World::set_player_seats(const std::vector<int>& held) {
    Impl& w = *d_;
    if (w.is_replica) return 0;
    int asked = 0;
    for (size_t i = 0; i < w.seats.size(); ++i) {
        Place& s = w.seats[i];
        const bool in = std::find(held.begin(), held.end(), int(i)) != held.end();
        if (!in) { if (s.user == Impl::kSeatPlayer) s.user = -1; continue; }
        if (s.user == Impl::kSeatPlayer) continue;
        if (s.user == Impl::kSeatKept) { s.user = Impl::kSeatPlayer; continue; }      // (kept for a talk: the player's now)
        asked += clear_seat_(i, Impl::kSeatPlayer, -1);
    }
    return asked;
}

// THE POLICE ON A CALL (npc.h).
void World::set_solid(std::function<bool(glm::vec3, float)> solid) { d_->solid = std::move(solid); if (d_->commute) d_->commute->set_solid(d_->solid); }
Manoeuvre& World::planner() { return d_->planner; }
void World::set_land(const PlanLand& land) { d_->land = land; d_->planner.set_land(land); if (d_->commute) d_->commute->set_land(land); }
void World::set_traffic_centre(TrafficCentre* centre) { d_->centre = centre; if (d_->commute) d_->commute->set_centre(centre); }
void World::set_crossings(Crossings* crossings) { d_->crossings = crossings; if (d_->commute) d_->commute->set_crossings(crossings); }
int  World::roads_closed() const { return d_->commute ? d_->commute->roads_closed() : 0; }
void World::set_road_lines(const std::vector<RoadGraph::LineIn>& lines) {
    Impl& w = *d_;
    w.graph.build(lines);
    w.reach = {}; w.unit_node.clear();
    w.graph_course = -1;
    for (size_t i = 0; i < lines.size(); ++i) if (lines[i].closed) { w.graph_course = int(i); break; }
}
template<class Sim>
static bool dispatch_lane(Sim& w, glm::vec3 near, float back, int& dir, float& at, bool staged = false) {
    if (!w.road.at) return false;
    float s = 0.0f, g = 0.0f, d = 1e9f;
    if (!w.locate(near, -1.0f, s, g, d) || d > 600.0f) return false;
    // (NO GHOSTING: only where its lane is free of every vehicle and person in the shared space, and out of the players'
    //  sight - a car never appears in view or inside another. Tried at a few distances, both ways.)
    dir=0; at=0.f;
    for (int k = 0; k < 8 && dir == 0; ++k) {
        const int dk = (k & 1) ? -1 : 1;
        const float sk = w.wrap_s(s - float(dk) * (back + (staged ? 9.0f : 60.0f) * float(k / 2)));
        glm::vec3 p; glm::vec2 rd;
        if (!w.road.at(sk, p, rd)) continue;
        const glm::vec2 fw = rd * float(dk), right(-fw.y, fw.x);
        p += glm::vec3(right.x, 0.0f, right.y) * kLane;
        if (w.space) {
            if (!staged && w.space->seen(p, 220.0f)) continue;
            if (!w.space->free(vs_box(vs_key(VSys::Traffic, 0xFFFFF0u), p, yaw_of(fw), 2.85f, 1.2f))) continue;
        }
        bool clear = true;
        for (const Agent& o : w.agents) if (o.kind == Kind::Car && o.gone <= 0.0f && glm::distance(o.pos, p) < 14.0f) { clear = false; break; }
        if (clear) { dir = dk; at = sk; }
    }
    return dir!=0;
}

bool World::equip_police(int id, Response type, const glm::vec3* report, bool staged) {
    Impl& w = *d_;
    if (w.is_replica || id<0 || size_t(id)>=w.agents.size()) return false;
    Agent& c=w.agents[size_t(id)];
    if (c.kind!=Kind::Car || c.cls!=Police || c.post>=0 || c.driverless || c.gone>0.f || c.hidden ||
        c.call || c.out || c.cs!=Cruise || (c.depot && c.depot!=3) ||
        c.officer<0 || size_t(c.officer)>=w.agents.size()) return false;
    Agent& crew=w.agents[size_t(c.officer)];
    if (crew.role!=Officer || !crew.hidden || crew.cm_state!=0 || crew.gone>0.f ||
        (!staged && w.space && w.space->seen(c.pos,220.f))) return false;
    // The full island can have no free agent slots. Refit an unseen
    // reserve car and its own driver together, keeping their network IDs.
    c.look=type==Response::Armour ? kArmourLook : type==Response::MilitaryPolice ?
        kMilitaryLook : car_look(kSaloon,uint8_t(id*7u));
    crew.look=type==Response::Patrol ? driver_look(c.look,kCarPolice) :
        uint8_t((uint32_t(id)*2654435761u >> 24) & 7u);
    c.accel=type==Response::Armour ? 1.65f : 2.2f;
    c.gap_t=type==Response::Armour ? 1.65f : 1.3f;
    if (report && !c.depot && !c.ov && glm::distance(c.pos,*report)>570.f) {
        int dir=0;
        float at=0.f;
        if (dispatch_lane(w,*report,type==Response::Armour ? 320.f : 260.f,dir,at)) {
            c.s=at; c.dir=dir; c.speed=kCruise*.65f;
            c.reverse=false; c.call_route=0; c.chase=false;
            c.lat=c.lat_cmd=kLane;
            w.car_on_road(c);
            crew.pos=c.pos;
            // Between traffic steps the display cache would otherwise
            // return the old patrol position for the first dispatch.
            c.show_snap=crew.show_snap=true;
            w.snapshot(w.cur);
            w.prev[size_t(id)]=w.cur[size_t(id)];
            w.prev[size_t(c.officer)]=w.cur[size_t(c.officer)];
        }
    }
    return true;
}

void World::police_units(std::vector<PoliceUnit>& out, bool include_military) const {
    out.clear();
    const Impl& w = *d_;
    for (size_t i = 0; i < w.agents.size(); ++i) {
        const Agent& a = w.agents[i];
        if (a.kind != Kind::Car || a.cls != Police) continue;
        PoliceUnit u; u.id = int(i); u.pos = a.pos; u.state = a.call;
        u.post = a.post; u.posted = a.posted;
        if (a.posted) u.state = a.next_on ? 1 : 0;              // (at its post it is free; sent from it, its crew runs to the car)
        else if (a.quiet) u.state = 0;                          // (on its way back there: free as well)
        u.type=response_of(a.look);
        if (!include_military && u.type!=Response::Patrol) continue;
        u.able = a.gone <= 0.0f && !a.driverless && !a.hidden && (a.cs == Cruise || a.cs == Approach || a.cs == OnRoute)
                 && a.depot != 2 && !(a.depot >= 4 && !a.depot_call);      // (THE POLICE STATION: not while it drives to its bay or out to its beat on the plot)
        u.dead = a.gone > 0.0f || a.driverless || (a.officer >= 0 && size_t(a.officer) < w.agents.size() && w.agents[size_t(a.officer)].gone > 0.0f);
        out.push_back(u);
    }
}
bool World::police_send(int id, glm::vec3 pos, float hold_s, float stand_off, float radius) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.cls != Police || c.gone > 0.0f || c.driverless || (c.call != 0 && c.call != 1 && !c.posted)) return false;
    // FROM ITS POST (npc_posts.cpp): on foot to a place close by; else its crew gets in first, and then it leaves (Impl::post_leave).
    if (c.posted) {
        if (c.call != 2 && !c.next_on) return false;
        if (glm::distance(glm::vec2(pos.x, pos.z), glm::vec2(c.pos.x, c.pos.z)) < 60.0f && std::abs(pos.y - c.pos.y) < 8.0f) { w.post_afoot(c, pos, hold_s, radius); return true; }
        if (!w.police_can(c, pos)) return false;
        c.next_pos = pos; c.next_hold = hold_s; c.next_off = stand_off; c.next_rad = radius;
        if (!c.next_on) { c.next_on = true; c.call = 3; c.call_t = 0.0f; c.chase = false; }
        return true;
    }
    if (c.quiet) {                            // (on its way back to one: from where it is)
        c.quiet = false;
        if (w.police_go(c, pos, hold_s, stand_off, radius)) return true;
        c.quiet = true;
        return false;
    }
    // THE POLICE STATION (npc_station.cpp): a car in its bay leaves for the call from there (backing out, through the gate, by
    // the roads); one on the plot's ways answers none; one on its way home turns to the call from where it is.
    if (c.depot >= 3) {
        if (c.depot != 3 && !c.depot_call) return false;
        c.depot_call = true; c.depot_cpos = pos; c.depot_chold = hold_s; c.depot_coff = std::max(stand_off, 8.0f);
        c.call_rad = std::max(radius, 0.0f); c.chase = false;
        if (c.call == 0) { c.call = 1; c.call_t = 0.0f; }
        return true;
    }
    if (c.depot == 2) return false;
    if (c.depot == 1) w.depot_drop(c);
    return w.police_go(c, pos, hold_s, stand_off, radius);
}
bool World::Impl::police_can(const Agent& c, glm::vec3 pos) const {
    float s = 0.0f, g = 0.0f, d = 1e9f;
    if (locate_own(c, pos, s, g, d) && d <= 600.0f) return true;
    return graph.nearest(pos, &d) >= 0 && d < 700.0f;
}
bool World::Impl::police_go(Agent& c, glm::vec3 pos, float hold_s, float stand_off, float radius) {
    c.call_rad = std::max(radius, 0.0f);      // (its officer stops clear of it - npc/officer_scene.h)
    c.chase = false;
    float s = 0.0f, g = 0.0f, d = 1e9f;
    const bool near_course = locate_own(c, pos, s, g, d) && d <= 600.0f;
    // THE POLICE OFF THE COURSE (2026-12-03): the road point nearest the place, on the whole network. Another road's
    // (and clearly nearer than the course): the car drives there by the roads - Impl::route_off_course.
    if (c.cs == OnRoute) return route_retarget(c, pos, hold_s, stand_off);      // (off the course already - on a call, or on its way back: from where it is)
    if (c.cs == Cruise && !graph.empty()) {
        float dn = 1e9f;
        const int tn = graph.nearest(pos, &dn);
        if (tn >= 0 && dn < 700.0f && graph.node(tn).line != graph_course && (!near_course || dn + 15.0f < d)) {
            c.call = 1; c.call_t = 0.0f; c.call_pos = pos; c.call_hold = hold_s; c.siren = true; c.lights = false;
            c.call_route = 1; c.call_node = tn; c.call_off = std::max(stand_off, 8.0f); c.route_look = 0.0f; c.call_slow = false;
            return true;
        }
    }
    if (!near_course) return false;                                        // (nowhere near a road it can drive now)
    c.call_route = 0;
    // (it stops `stand_off` short of the place, from whichever side it comes: the place is ahead of it one way or the other)
    const float ahead = sdiff(s, c.s) * float(c.dir);
    const int dir_then = ahead >= -25.0f || road.one_way ? c.dir : -c.dir;
    c.call = 1; c.call_t = 0.0f; c.call_pos = pos; c.call_hold = hold_s;
    c.call_s = wrap_s(s - float(dir_then) * std::max(stand_off, 8.0f));
    c.siren = true; c.lights = false;
    return true;
}
bool World::course_sees(int id) const {
    for (const auto& t : d_->things) if (t.key == id) return true;
    return false;
}

void World::police_release(int id) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.cls != Police || c.call == 0) return;
    c.chase = false;
    if (c.posted) { c.next_on = false; return; }      // (at its post: police_leaves has its crew stay)
    if (c.quiet) return;
    if (c.depot >= 3) { if (c.call == 1) { c.call = 0; c.siren = false; c.siren_t = 90.0f; c.depot_call = false; } return; }      // (THE POLICE STATION: called off in its bay or on the plot - it stays, or drives out to its beat)
    if (c.depot == 1) return;                 // (on its way home: nobody's call)
    if (w.stn_on && c.post < 0) c.depot_due = true;         // (after a call it drives home, when a bay is free)
    if (c.call == 1) { c.call = 0; c.siren = false; c.siren_t = 90.0f; if (c.cs == OnRoute) w.route_back(c); else c.call_route = 0; }
    else if (c.call == 2) { c.call = 3; c.call_t = 0.0f; }
}

// THE HUNT (npc.h): the unit at its scene follows a player - its officer runs after him (step_officer).
bool World::police_chase(int id, glm::vec3 pos, float near, bool walk) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.cls != Police || c.gone > 0.0f || c.call != 2 || c.posted || !std::isfinite(pos.x + pos.y + pos.z)) return false;
    c.chase_near = std::clamp(near, 0.45f, 30.0f);      // (under 1.5: right up to him, to put the cuffs on - engine/vk_engine/systems/arrest.h)
    c.chase_walk = walk;
    c.chase = true; c.call_pos = pos; c.call_t = std::min(c.call_t, 1.6f);      // (held while it is given places; 1.6: its officer still gets out)
    return true;
}
bool World::officer_gun(int id, bool out) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& a = w.agents[size_t(id)];
    if (a.kind != Kind::Person || (a.role != Officer && a.role != Copper) || a.hidden || a.gone > 0.0f || a.car >= 0) return false;      // (Copper: the police station's officers on foot)
    if (!out) a.gun_out = false;
    if (a.hop.active) { a.gun_out = out; a.hop_item = out ? uint8_t(Item::Pistol) : uint8_t(0); return true; }      // (over a rail, both hands on it: when he is down - npc_hop.cpp)
    const Item h = Item(a.item & 15);
    if (h != Item::None && h != Item::Pistol) return false;      // (a phone in his hand: his task's - the fight puts it away first)
    a.gun_out = out;
    a.item = uint8_t((a.item & 0xF0u) | (out ? uint8_t(Item::Pistol) : uint8_t(0)));
    return true;
}
int World::officer_car(int id) const {
    const Impl& w = *d_;
    if (id < 0 || size_t(id) >= w.agents.size()) return -1;
    const Agent& a = w.agents[size_t(id)];
    return a.kind == Kind::Person && a.role == Officer && a.cm_place >= 0 && size_t(a.cm_place) < w.agents.size() ? a.cm_place : -1;
}
bool World::police_stop(int id) {
    Impl& w = *d_;
    if (w.is_replica || id < 0 || size_t(id) >= w.agents.size()) return false;
    Agent& c = w.agents[size_t(id)];
    if (c.kind != Kind::Car || c.cls != Police || c.gone > 0.0f || c.driverless || c.call != 1 || c.depot || c.quiet) return false;      // (c.depot: on the station's ways - npc_station.cpp)
    c.call = 2; c.call_t = 0.0f; c.siren = false; c.lights = true;      // (it brakes where it is: police_on_call wants 0 at a scene)
    c.call_route = c.call_route == 2 ? 3 : 0;                            // (one off the course: at its scene there, as on arriving)
    return true;
}
int World::add_police(glm::vec3 near, float back, bool staged) {
    Impl& w = *d_;
    if (w.is_replica || !w.road.at) return -1;
    int dir=0;
    float at=0.f;
    if (!dispatch_lane(w,near,back,dir,at,staged)) return -1;
    if (int(w.agents.size()) + 2 > kTownSlots) {      // (no more cars on the road than there were: the numbers above are the posts')
        // THE WORLD IS FULL (the usual case): the farthest police car that cruises with nobody on a call, its officer in
        // it, out of every player's sight, is taken off the road where it was and put on this spot - unseen both ends.
        int best = -1; float far = staged ? 200.0f : 2.0f * back;
        for (size_t i = 0; i < w.agents.size(); ++i) {
            const Agent& c = w.agents[i];
            if (c.kind != Kind::Car || c.cls != Police || c.gone > 0.0f || c.driverless || (c.call != 0 && c.call != 1) || c.cs != Cruise || c.out > 0 || c.depot || c.post >= 0) continue;      // (one on its way along the course too: uncalled, the hunt sends it again)
            if (response_of(c.look)!=Response::Patrol || c.officer < 0 || size_t(c.officer) >= w.agents.size() || !w.agents[size_t(c.officer)].hidden) continue;
            if (!staged && w.space && w.space->seen(c.pos, 220.0f)) continue;
            const float dn = glm::distance(c.pos, near);
            if (dn > far) { far = dn; best = int(i); }
        }
        if (best < 0) return -1;
        Agent& c = w.agents[size_t(best)];
        c.s = at; c.dir = dir; c.speed = kCruise * 0.5f; c.v_want = kCruise; c.reverse = false; c.siren = false; c.call = 0; c.call_route = 0; c.chase = false;
        w.car_on_road(c);
        w.agents[size_t(c.officer)].pos = c.pos;
        w.snapshot(w.cur); w.prev = w.cur;
        return best;
    }
    const int id = add_car(at, dir, kCruise, kCarPolice);
    if (id < 0) return -1;
    Agent a; a.kind = Kind::Person; a.role = Officer; a.hidden = true; a.cm_place = id; a.cm_state = 0;
    a.look = uint8_t(((uint32_t(id) * 2654435761u >> 24) & 0x8Fu) | (uint32_t(Dress::Garrison) << 4) | kLookPolice);      // (in a police uniform: npc.h is_police)
    a.pos = w.agents[size_t(id)].pos;
    w.agents[size_t(id)].officer = int(w.agents.size());
    w.agents.push_back(a);
    w.snapshot(w.cur); w.prev = w.cur;
    return id;
}

void World::set_sirens(bool on) {
    for (Agent& a : d_->agents) if (a.kind == Kind::Car && a.cls == Police) { a.siren = on; a.siren_t = 1e9f; }
}

int World::add_car(float s, int dir, float cruise, uint8_t style) {
    Impl& w = *d_;
    if (w.is_replica || int(w.agents.size()) >= kMaxAgents || !w.road.at) return -1;
    Agent c; c.kind = Kind::Car; c.cs = Cruise; c.pose = Pose::Drive; c.look = uint8_t(w.agents.size() * 7u);
    c.dir = dir < 0 ? -1 : 1; c.s = w.wrap_s(s); c.decided = true;
    w.make_driver(c, (style & kCarPolice) ? int(Police) : int(Normal));
    c.v_want = cruise; c.speed = cruise; c.patience = 1.5f;
    if (cruise > kCruise * 1.6f) { c.cls = Speeder; c.accel = 3.6f; c.side = 6.0f; c.gap_t = 0.7f; c.patience = 0.5f; }
    if (style & kCarSiren) { c.siren = true; c.siren_t = 1e9f; } else if (c.cls == Police) c.siren_t = 1e9f;
    w.agents.push_back(c);
    w.car_on_road(w.agents.back());
    w.snapshot(w.cur); w.prev = w.cur;
    return int(w.agents.size()) - 1;
}

World::Traffic World::traffic() const {
    const Impl& w = *d_;
    Traffic t; t.overtakes = w.n_overtakes; t.given_up = w.n_given_up;
    for (const Agent& a : w.agents) {
        if (a.kind != Kind::Car || a.gone > 0.0f || (a.cs != Cruise && a.cs != Approach)) continue;
        t.overtaking += a.ov ? 1 : 0; t.slow += a.cls == Slow ? 1 : 0; t.speeders += a.cls == Speeder ? 1 : 0;
        t.police += a.cls == Police ? 1 : 0; t.sirens += a.siren ? 1 : 0;
        t.fastest = std::max(t.fastest, std::abs(a.speed));
    }
    return t;
}

bool World::take_car(int id) {
    if (!can_take_car(id)) return false;
    Impl& w = *d_;
    if (id >= kMaxAgents) { const bool ok = w.commute->take(id - kMaxAgents); w.snapshot(w.cur); return ok; }      // (a commuter's car)
    Agent& c = w.agents[size_t(id)];
    if (c.bus) w.bus_taken(c);      // (the shuttle: its riders out by the door now; the service runs one bus fewer until it comes back)
    w.put_out(c);
    // (a car taken from its people frightens them and those near - THE CROWD: they run from it; 2026-12-01 "drive every car")
    { Threat t; t.pos = c.pos; t.kind = ThreatKind::Crash; t.loud = 120.0f; w.threats_in.push_back(t); }
    w.car_leaves(c, c.bus ? w.kBusTakenFor : 150.0f);
    w.snapshot(w.cur);
    return true;
}

void World::update(float frame_dt) {
    Impl& w = *d_;
    w.acc += std::clamp(frame_dt, 0.0f, 0.5f);
    if (w.is_replica) return;
    while (w.acc >= kStep) {
        w.acc -= kStep;
        // The simulation reads cur (e.g. commuter occupancy). Only rotate
        // buffers once the step is complete, before interpolation anchors.
        w.step();
        w.prev.swap(w.cur);
        { cost::Scope cs_(cost::Space); w.snapshot(w.cur); }
    }
}

void World::views(std::vector<View>& out) const {
    const Impl& w = *d_;
    out = w.cur;
    const float gap = w.is_replica ? std::max(w.replica_gap, 0.05f) : kStep;
    const float t = std::clamp(w.acc / gap, 0.0f, 1.0f);
    for (size_t i = 0; i < out.size() && i < w.prev.size(); ++i) {
        const View& a = w.prev[i]; View& b = out[i];
        // (appeared, or moved in one go: no blend. 2026-12-01: what a car drives in one gap is no jump - a
        //  replica's gap is a quarter second, and a speeder at 47 m/s drives 12 m in it: it went in steps)
        const float jump = std::max(8.0f, std::abs(b.speed) * gap * 1.5f + 2.0f);
        if (a.kind != b.kind || a.hidden != b.hidden || glm::distance(a.pos, b.pos) > jump) continue;
        // (a person who begins or ends an act, or sits down or gets up, is not blended between the two: the place a
        //  view gives means something else on each side - where it stands, the seat - and the renderer's clip and
        //  warp follow the act. Blended, a body that had just sat down slid from where it stood on to the seat with
        //  the seat's clip on it, hips at 10 - 28 m/s - 2026-12-02, VIBE_LOG_NPC_ANIM)
        if (b.kind == Kind::Person && (a.act != b.act || (a.pose == Pose::Sit) != (b.pose == Pose::Sit))) continue;
        if (b.kind==Kind::Person && (a.traffic.weight>0 || b.traffic.weight>0))
            b.traffic=game::TrafficPose::blend(a.traffic,b.traffic,t);
        b.pos = glm::mix(a.pos, b.pos, t);
        b.yaw = wrap_pi(a.yaw + wrap_pi(b.yaw - a.yaw) * t);
        b.speed = a.speed + (b.speed - a.speed) * t;
        if (a.civic.resident==b.civic.resident && a.civic.reaction==b.civic.reaction) {
            if (a.civic.performing==b.civic.performing && b.civic.phase>=a.civic.phase &&
                b.civic.phase-a.civic.phase<.25f)
                b.civic.phase=glm::mix(a.civic.phase,b.civic.phase,t);
            if (a.civic.payment>0 && b.civic.payment>0)
                b.civic.payment=glm::mix(a.civic.payment,b.civic.payment,t);
            b.civic.stair=glm::mix(a.civic.stair,b.civic.stair,t);
        }
        if (a.act == b.act && b.act != Act::None) b.act_t = a.act_t + (b.act_t - a.act_t) * t;
        if (b.kind==Kind::Person && b.act==Act::None && a.style==b.style && football::playing(b.style)) {
            // A restart places a fresh ball at the spot. Do not send it
            // flying across the field or interpolate from a conversation.
            if (football::action(a.act_t)!=football::Move::Rest && glm::distance(a.aim,b.aim)<24.f*gap+.1f)
                b.aim=glm::mix(a.aim,b.aim,t);
            b.act_t=football::blend(a.act_t,b.act_t,t);
        }
        if (b.kind == Kind::Person && b.pose == Pose::Stand && a.pose == Pose::Stand && b.act == Act::None && a.style == b.style && beachlife::game(b.style)) {
            b.act_t = sports::blend(a.act_t, b.act_t, t);
            b.pos = beachlife::position(b.aim, b.yaw, b.style, b.act_t);
        }
        // (down on the sand: the way down and up run on between two states)
        if (b.kind == Kind::Person && b.pose == Pose::Work && a.pose == Pose::Work && a.style == b.style && beachlife::down(b.style) && b.act_t >= a.act_t && b.act_t - a.act_t < 2.0f)
            b.act_t = a.act_t + (b.act_t - a.act_t) * t;
        if (b.kind==Kind::Person && b.act==Act::None && a.style==b.style && sports::active(b.style)) {
            b.act_t=sports::blend(a.act_t,b.act_t,t);
            b.pos=sports::position(b.aim,b.yaw,b.style,b.act_t);
        }
    }
    w.rider_views(out);      // (who is in the train is where the train is now: npc_train_ride.cpp)
    // A STORY SCENE'S CLEAR BOXES (set_scene_clear): who stands or drives in one is not shown - hidden as somebody who is
    // not in the world (a person: in no car). Only here: the world itself goes on as it is.
    if (!w.scene_clear.empty())
        for (View& v : out) {
            if (v.hidden) continue;
            const bool car = v.kind == Kind::Car;
            for (const SceneClear& c : w.scene_clear)
                if ((car ? c.cars : c.people) && v.pos.x >= c.lo.x && v.pos.x <= c.hi.x && v.pos.y >= c.lo.y && v.pos.y <= c.hi.y && v.pos.z >= c.lo.z && v.pos.z <= c.hi.z) {
                    v.hidden = true; if (!car) v.car = kNoCar;
                    break;
                }
        }
}

bool World::view_now(int id, View& out) const {
    const Impl& w = *d_;
    // A REPLICA HAS NO "NOW" (2026-12-13 review): its newest state (cur) is where the car WILL be drawn when the blend
    // from the state before gets there - up to the gap between two states ahead of the picture (5 m at 20 m/s and four
    // states a second). Given out as "where it is", a client's driven car hit the air before the car it saw. A client's
    // outline for the blows is the drawn one, as before the crash rounds.
    if (w.is_replica || id < 0 || size_t(id) >= w.cur.size()) return false;
    out = w.cur[size_t(id)];
    // (the agent's own place, not even what the step shows: show() lets what is drawn catch up over a few steps - a car the
    //  guard stopped dead stood 1.9 m further on than its view)
    if (size_t(id) < w.agents.size()) { out.pos = w.agents[size_t(id)].pos; out.yaw = w.agents[size_t(id)].yaw; }
    return true;
}

World::ShowCount World::show_count() const { return { d_->n_show_cut, d_->n_show_held, d_->n_show_real }; }

void World::serialize(std::vector<uint8_t>& out) const {
    const Impl& w = *d_;
    // (wire format 7, 2026-12-01: numbers in two bytes; a view that is not in the world - a car not out, somebody not
    //  there and in no car - is not sent: the header says how many views there are and how many follow)
    auto absent = [](const View& v) { return v.hidden && (v.kind == Kind::Car || v.car == kNoCar); };
    size_t sent = 0; for (const View& v : w.cur) sent += absent(v) ? 0 : 1;
    out.assign(7 + sent * sizeof(Wire), 0);
    out[0] = 'N'; out[1] = 'P'; out[2] = 8;
    out[3] = uint8_t(w.cur.size() & 255); out[4] = uint8_t(w.cur.size() >> 8); out[5] = uint8_t(sent & 255); out[6] = uint8_t(sent >> 8);
    size_t at = 0;
    for (size_t i = 0; i < w.cur.size(); ++i) {
        const View& v = w.cur[i];
        if (absent(v)) continue;
        Wire r;
        r.id = v.id; r.bits = uint8_t(uint8_t(v.kind) | (uint8_t(v.pose) << 1) | ((v.seat & 3) << 4) | (v.hidden ? 0x80 : 0)); r.look = v.look; r.car = v.car;
        r.act = uint8_t(uint8_t(v.act) | (v.style << 3)); r.act_t = uint8_t(std::clamp(std::lround(v.act_t * 20.0f), 0L, 255L));
        for (int k = 0; k < 3; ++k) r.aim[k] = int16_t(std::clamp(std::lround((v.aim[k] - v.pos[k]) * 100.0f), -32000L, 32000L));      // (centimetres from where it stands)
        r.x = v.pos.x; r.y = v.pos.y; r.z = v.pos.z;
        r.item = v.item; r.mood = v.mood;
        r.yaw = int16_t(std::lround(wrap_pi(v.yaw) * 10000.0f));
        r.speed = int8_t(std::clamp(std::lround(v.speed * 2.0f), -127L, 127L));      // (halves of a m/s: to 63 m/s - a speeder passing drives 47)
        std::memcpy(out.data() + 7 + (at++) * sizeof(Wire), &r, sizeof(Wire));
    }
}

bool World::apply(const uint8_t* data, size_t size) {
    Impl& w = *d_;
    if (!data || size < 7 || data[0] != 'N' || data[1] != 'P' || data[2] != 8) return false;
    const size_t n = size_t(data[3]) | (size_t(data[4]) << 8), sent = size_t(data[5]) | (size_t(data[6]) << 8);
    if (n > size_t(kMaxViews) || sent > n || size != 7 + sent * sizeof(Wire)) return false;
    std::vector<View> in(n);
    for (size_t i = 0; i < n; ++i) { in[i].id = uint16_t(i); in[i].hidden = true; in[i].pos = glm::vec3(0.0f, -20000.0f, 0.0f); }      // (those not sent: not in the world)
    for (size_t k = 0; k < sent; ++k) {
        Wire r; std::memcpy(&r, data + 7 + k * sizeof(Wire), sizeof(Wire));
        if (r.id >= n) return false;
        View& v = in[r.id];
        v.id = r.id; v.kind = Kind(r.bits & 1); v.pose = Pose((r.bits >> 1) & 7); v.hidden = (r.bits & 0x80) != 0; v.look = r.look; v.car = r.car; v.seat = uint8_t((r.bits >> 4) & 3);
        v.act = Act(r.act & 7); v.item = r.item; v.mood = r.mood; v.style = uint8_t(r.act >> 3); v.act_t = float(r.act_t) * 0.05f;
        v.pos = glm::vec3(r.x, r.y, r.z); v.yaw = float(r.yaw) * 0.0001f; v.speed = float(r.speed) * 0.5f;
        v.aim = v.pos + glm::vec3(float(r.aim[0]), float(r.aim[1]), float(r.aim[2])) * 0.01f;
        if (!std::isfinite(v.pos.x) || !std::isfinite(v.pos.y) || !std::isfinite(v.pos.z) || uint8_t(v.pose) > uint8_t(Pose::Run)) return false;
    }
    if (!w.is_replica) { w.town_save(true); w.is_replica = true; w.suspended.swap(w.agents); w.handoff=w.cur; w.prev = in; }
    else {
        std::vector<View> now; views(now);          // (carry on from where the blend stands)
        w.prev = now.size() == in.size() ? now : in;
        w.replica_gap = std::clamp(w.acc, 0.05f, 1.0f);
    }
    w.handoff = in;
    w.cur = std::move(in);
    w.acc = 0.0f;
    return true;
}

void World::show(const std::vector<View>& now) {
    Impl& w = *d_;
    if (!w.is_replica) { w.town_save(true); w.is_replica = true; w.suspended.swap(w.agents); w.handoff=w.cur; }
    for (const auto& v:now) {
        if (v.id>=w.suspended.size() || v.id>=w.handoff.size() || v.pos.y<=-19000.f ||
            w.suspended[v.id].kind!=v.kind) continue;
        w.handoff[v.id]=v;
    }
    w.cur = now; w.prev = now; w.acc = 0.0f;
}

const std::vector<View>& World::state() const { return d_->cur; }

bool World::walk_ahead(uint16_t id, WalkAhead& out, WalkStop* stop, float* lag) const {
    const Impl& w = *d_;
    if (w.is_replica || id >= uint16_t(kMaxAgents)) return false;
    WalkStop st;
    if (!w.ahead_slots[id].read(out, st)) return false;
    if (stop) *stop = st;
    if (lag) *lag = std::clamp(kStep - w.acc, 0.0f, kStep);      // (views() blends prev -> cur by acc / kStep)
    return true;
}
bool World::replica() const { return d_->is_replica; }

bool World::resume_authority(const std::vector<uint8_t>& checkpoint) {
    auto& w=*d_;
    if (!w.is_replica || w.suspended.empty()) return false;
    const bool restored=!checkpoint.empty() && w.restore_handoff(checkpoint);
    w.agents.swap(w.suspended);
    w.is_replica=false;
    const auto& states=w.handoff.empty()?w.cur:w.handoff;
    if(!restored) for (const auto& v:states) {
        if (v.id>=w.agents.size() || v.pos.y<=-19000.f || w.agents[v.id].kind!=v.kind) continue;
        auto& a=w.agents[v.id];
        a.pos=v.pos; a.yaw=v.yaw; a.speed=v.speed; a.pose=v.pose;
        a.look=v.look; a.hidden=v.hidden; a.style=v.style; a.show_snap=true;
        if (a.kind==Kind::Car) {
            a.rear=a.pos-glm::vec3(std::sin(a.yaw),0,-std::cos(a.yaw))*(Impl::kWheelbase*.5f);
            if (w.road.at && w.road.length>1.f) a.s=w.road_s_of(a.pos);
        } else {
            a.item=v.item & 15; a.placed=v.item >> 4;
            a.car=v.car<w.agents.size() && w.agents[v.car].kind==Kind::Car ? int(v.car) : -1;
            a.car_seat=v.seat;
        }
    }
    w.handoff.clear();
    w.snapshot(w.cur);
    w.prev=w.cur;
    w.acc=0;
    return true;
}
int World::agent_count() const { return int(d_->cur.size()); }
int World::step_count() const { return d_->steps; }

World::Census World::census() const {
    Census c;
    for (const View& v : d_->cur) {
        if (v.kind == Kind::Person) {
            ++c.people;
            if (v.hidden) ++c.hidden;
            else if (v.pose == Pose::Sit) ++c.sitting;
            else if (v.pose == Pose::Walk) ++c.walking;
        } else {
            if (v.hidden && d_->thru_n && &v - d_->cur.data() >= d_->thru_first && &v - d_->cur.data() < d_->thru_first + d_->thru_n) continue;      // (nowhere now: npc_through.cpp)
            ++c.cars;
            if (v.pose == Pose::Drive) ++c.cars_moving;
        }
    }
    for (const Agent& a : d_->agents) if (a.kind == Kind::Car && (a.cs == OnPath || a.cs == Waiting || a.cs == Parked)) { ++c.cars_at_site; c.longest_visit = std::max(c.longest_visit, a.visit); }
    for (const Agent& a : d_->agents) if (a.kind == Kind::Person && a.asleep) { ++c.asleep; --c.hidden; }
    return c;
}

std::string World::describe_site() const {
    std::ostringstream o;
    constexpr const char* names[] = { "cruise", "approach", "on-path", "waiting", "parked", "on-route" };
    static_assert(std::size(names) == OnRoute + 1);
    for (size_t i = 0; i < d_->agents.size(); ++i) {
        const Agent& a = d_->agents[i];
        if (a.kind != Kind::Car || a.cs == Cruise) continue;
        o << "car " << i << " " << (a.cs < std::size(names) ? names[a.cs] : "unknown") << " at (" << a.pos.x << ", " << a.pos.z << ") v " << a.speed << " along " << a.along << "/" << a.path_len
          << " legs " << a.legs.size() << " out " << a.out << " stop " << a.stop << " bay " << a.bay << " stuck " << a.stuck << (a.leaving ? " leaving" : "") << (a.reverse ? " reverse" : "") << '\n';
    }
    return o.str();
}

bool World::sane() const {
    const Impl& w = *d_;
    for (const View& v : w.cur)
        if (!std::isfinite(v.pos.x) || !std::isfinite(v.pos.y) || !std::isfinite(v.pos.z) || !std::isfinite(v.yaw) || !std::isfinite(v.speed)) return false;
    // (a held place is held by the agent that says so)
    for (size_t i = 0; i < w.agents.size(); ++i) {
        const Agent& a = w.agents[i];
        if (a.seat >= 0 && w.seats[size_t(a.seat)].user != int(i)) return false;
        if (a.kind == Kind::Car && a.stop >= 0 && w.stops[size_t(a.stop)].user != int(i)) return false;
        if (a.kind == Kind::Car && a.bay >= 0 && w.bays[size_t(a.bay)].user != int(i)) return false;
    }
    std::vector<int> seen;
    for (const Place& s : w.seats) if (s.user >= 0 && s.user < int(w.agents.size())) { if (std::find(seen.begin(), seen.end(), s.user) != seen.end()) return false; seen.push_back(s.user); }      // (a kept stool's or a player's seat is nobody's: several may be)
    return int(w.cur.size()) <= kMaxViews;
}

}  // namespace vibe::npc

namespace vibe::npc {
std::string World::describe_road() const {
    std::ostringstream o;
    const Impl& w = *d_;
    for (const auto& [id, at] : w.obs_at) {
        o << "obstacle " << id << " at (" << at.pos.x << ", " << at.pos.z << ") s " << at.s << " right of the centre " << at.goff << (at.near_road ? "" : " (off the road)") << '\n';
        if (!at.near_road) continue;
        for (size_t i = 0; i < w.agents.size(); ++i) {
            const Agent& a = w.agents[i];
            if (a.kind != Kind::Car || a.gone > 0.0f || (a.cs != Cruise && a.cs != Approach) || std::abs(w.sdiff(a.s, at.s)) > 300.0f) continue;
            o << "  car " << i << " s " << a.s << " dir " << a.dir << " right " << a.lat << " v " << a.speed << " lead " << a.lead_key << " gap " << a.lead_gap
              << " held " << a.held << " jam " << a.jam << " out " << int(a.ov) << (a.turning ? " turning" : "") << '\n';
        }
    }
    return o.str();
}
}  // namespace vibe::npc

// ---------------------------------------------------------------- THE CROWD: the world's side (npc/crowd.h)
namespace vibe::npc {
void World::threat(const Threat& t) {
    if (d_->is_replica || !std::isfinite(t.pos.x + t.pos.y + t.pos.z + t.loud)) return;
    d_->threats_in.push_back(t);
}
void World::set_cover(std::function<bool(glm::vec3,glm::vec3)> obscured) { d_->cover=std::move(obscured); }
void World::set_hearing(std::function<float(glm::vec3, glm::vec3)> loss_db) { d_->hearing = std::move(loss_db); }
void World::set_bodies(const std::vector<Body>& in) {
    Impl& w = *d_;
    if (w.is_replica) return;
    w.falls.erase(std::remove_if(w.falls.begin(), w.falls.end(), [&](const auto& f) { return w.clock - f.second > 40.0f; }), w.falls.end());
    for (Impl::BodyAt& b : w.bodies) b.seen = false;
    for (const Body& n : in) {
        if (!std::isfinite(n.pos.x + n.pos.y + n.pos.z)) continue;
        Impl::BodyAt* hit = nullptr;
        for (Impl::BodyAt& b : w.bodies) if (b.id == n.id) { hit = &b; break; }
        if (hit) { hit->pos = n.pos; hit->seen = true; continue; }
        Impl::BodyAt b; b.id = n.id; b.pos = n.pos; b.t0 = w.clock; b.delay = crowd::gather_delay(n.id); b.last_shot = w.clock; b.next = 0.0f; b.seen = true;
        if (n.wreck) {
            b.wreck = true; b.delay = crowd::wreck_delay(n.id); w.bodies.push_back(b);
            w.clog << "wreck " << n.id << " at (" << int(n.pos.x) << ", " << int(n.pos.z) << "): somebody may come and look after " << int(b.delay) << " s\n";
            continue;
        }
        w.bodies.push_back(b);
        // (somebody fell: who sees it is frightened - unless kill() said so already for this one)
        bool told = false;
        for (const auto& f : w.falls) if (glm::distance(glm::vec2(f.first.x, f.first.z), glm::vec2(n.pos.x, n.pos.z)) < 6.0f) { told = true; break; }
        if (!told) { Threat t; t.pos = n.pos; t.loud = crowd::kFallDb; t.kind = ThreatKind::Fall; w.threats_in.push_back(t); }
        w.clog << "body " << n.id << " at (" << int(n.pos.x) << ", " << int(n.pos.z) << "): the curious come after " << int(b.delay) << " s of quiet\n";
    }
    for (const Impl::BodyAt& b : w.bodies)
        if (!b.seen) {
            int n = 0;
            for (const Agent& a : w.agents) n += (a.mood == Mood::Gather && a.body == b.id) ? 1 : 0;
            w.clog << "body " << b.id << " taken away: " << n << " who stood round it go back to their day\n";
        }
    w.bodies.erase(std::remove_if(w.bodies.begin(), w.bodies.end(), [](const Impl::BodyAt& b) { return !b.seen; }), w.bodies.end());
}
void World::set_make_room(const std::vector<glm::vec3>& pts) { d_->make_room = pts; }
World::CrowdCount World::crowd_count() const {
    const Impl& w = *d_;
    CrowdCount c;
    if (w.is_replica) {
        for (const View& v : w.cur) {
            if (v.kind != Kind::Person || v.hidden) continue;
            switch (mood_of(v.mood)) { case Mood::Calm: ++c.calm; break; case Mood::Alert: ++c.alert; break; case Mood::Flee: ++c.fleeing; break; case Mood::Hide: ++c.hiding; break; case Mood::Gather: ++c.gathering; break; }
        }
        return c;
    }
    for (const Agent& a : w.agents) {
        if (a.kind == Kind::Car) { c.cars_spooked += a.spook > 0.0f && a.gone <= 0.0f ? 1 : 0; continue; }
        if (a.hidden || a.asleep || a.gone > 0.0f) continue;
        switch (a.mood) { case Mood::Calm: ++c.calm; break; case Mood::Alert: ++c.alert; break; case Mood::Flee: ++c.fleeing; break; case Mood::Hide: ++c.hiding; break; case Mood::Gather: ++c.gathering; break; }
    }
    c.bodies = int(w.bodies.size()); c.threats = w.n_threats;
    c.commuters_running = w.commute ? w.commute->running() : 0;
    return c;
}
std::string World::crowd_log() { std::string s = d_->clog.str(); d_->clog.str(""); d_->clog.clear(); return s; }
}  // namespace vibe::npc
