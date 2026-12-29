// One space for every vehicle (npc/vehicle_space.h): the outlines, the guard, the look ahead, sirens.
#include "npc/vehicle_space.h"
#include "npc/brain.h"
#include "npc/hit_physics.h"
#include "npc/park_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vibe::npc {

namespace {
constexpr float kCell = 16.0f;
}

glm::vec2 VBox::fwd() const { return glm::vec2(std::sin(yaw), -std::cos(yaw)); }
glm::vec2 VBox::right() const { return glm::vec2(std::cos(yaw), std::sin(yaw)); }

VBox vs_box(uint32_t key, glm::vec3 pos, float yaw, float hl, float hw, float speed, uint8_t flags) {
    VBox b;
    b.c = glm::vec2(pos.x, pos.z); b.y = pos.y; b.yaw = yaw;
    b.hl = std::min(hl, kVsMaxHalf); b.hw = std::min(hw, kVsMaxHalf);
    b.vel = b.fwd() * speed;
    b.key = key; b.flags = flags;
    return b;
}

static inline float gap_with_margin(const VBox& a, const VBox& b, float margin) {
    if (std::abs(a.y - b.y) > kVsHeight) return 1e9f;
    const glm::vec2 d = b.c - a.c;
    // (far apart: no need for the axes)
    const float reach = std::sqrt(a.hl * a.hl + a.hw * a.hw) + std::sqrt(b.hl * b.hl + b.hw * b.hw);
    const float dl = glm::length(d);
    // The circles can prove there is enough room. A smaller circle gap
    // needs the actual body axes before it can rule a manoeuvre out.
    if (dl > reach + margin) return dl - reach;
    // (SOMEBODY ON FOOT IS ROUND, 2026-12-27: as wide whichever way he faces. A square one that turned beside a parked car dug his corner into
    //  it, and the step was refused: he stood between two cars for good)
    const bool ra = (a.flags & kVsPerson) && std::abs(a.hl - a.hw) < 0.01f, rb = (b.flags & kVsPerson) && std::abs(b.hl - b.hw) < 0.01f;
    if (ra && rb) return dl - a.hw - b.hw;
    if (ra || rb) {
        const VBox& o = ra ? b : a;
        const glm::vec2 f = o.fwd(), q(std::abs(glm::dot(d, f)) - o.hl, std::abs(glm::dot(d, glm::vec2(-f.y, f.x))) - o.hw);
        return glm::length(glm::max(q, glm::vec2(0.0f))) + std::min(std::max(q.x, q.y), 0.0f) - (ra ? a.hw : b.hw);
    }
    // Both frames are orthonormal. The four projected radii share
    // just two absolute dot products, even for perpendicular vehicles.
    const glm::vec2 af=a.fwd(), ar(-af.y,af.x), bf=b.fwd(), br(-bf.y,bf.x);
    const float c=std::abs(glm::dot(af,bf)), s=std::abs(glm::dot(af,br));
    const float da=std::max(std::abs(glm::dot(d,af))-a.hl-(b.hl*c+b.hw*s),
                            std::abs(glm::dot(d,ar))-a.hw-(b.hl*s+b.hw*c));
    const float db=std::max(std::abs(glm::dot(d,bf))-b.hl-(a.hl*c+a.hw*s),
                            std::abs(glm::dot(d,br))-b.hw-(a.hl*s+a.hw*c));
    return std::max(da,db);
}

float vs_gap(const VBox& a, const VBox& b) {
    return gap_with_margin(a, b, kVsTrue);
}
float vs_room(const VBox& a, const VBox& b, float upto) {
    return gap_with_margin(a, b, upto);
}

float follow_speed(float gap, float v_lead, float time_gap, float decel, float stand_off) {
    const float vl = std::max(v_lead, 0.0f);
    const float room = gap - stand_off;
    if (room <= 0.0f) return 0.0f;
    const float v_stop = std::sqrt(vl * vl + 2.0f * decel * room);              // (it can still stop behind it, should it stop dead)
    const float v_gap = vl + (room - time_gap * vl) * 0.5f;                       // (closing on the time gap)
    return std::max(0.0f, std::min(v_stop, v_gap));
}

// ---------------------------------------------------------------- the grid
int64_t VehicleSpace::cell(glm::vec2 p) {
    return (int64_t(int32_t(std::floor(p.x / kCell))) << 32) ^ int64_t(uint32_t(int32_t(std::floor(p.y / kCell))));
}
void VehicleSpace::unlink(int slot) {
    auto it = grid_.find(cell_[size_t(slot)]);
    if (it == grid_.end()) return;
    auto& v = it->second;
    const size_t i=cell_index_[slot];
    v[i]=v.back();
    cell_index_[v[i]]=i;
    v.pop_back();
    if (v.empty()) grid_.erase(it);
}
void VehicleSpace::link(int slot) {
    cell_[size_t(slot)] = cell(box_[size_t(slot)].c);
    auto& occupants=grid_[cell_[size_t(slot)]];
    cell_index_[slot]=occupants.size();
    occupants.push_back(slot);
}

void VehicleSpace::set_siren(int slot,bool on) {
    if (on) sirens_.push_back(slot);
    else std::erase(sirens_,slot);
}

void VehicleSpace::put(const VBox& b) {
    if (!std::isfinite(b.c.x) || !std::isfinite(b.c.y) || !std::isfinite(b.yaw)) return;
    // (struck by a vehicle - STRUCK in the header: a body now, no longer in anybody's way)
    if (!struck_.empty() && vs_sys(b.key) == VSys::People && struck_.count(b.key)) {
        auto st = slot_.find(b.key);
        if (st != slot_.end()) remove_slot(st->second);
        return;
    }
    auto it = slot_.find(b.key);
    if (it != slot_.end()) {
        const int s = it->second;
        const int64_t c = cell(b.c);
        if ((box_[s].flags ^ b.flags) & kVsSiren) set_siren(s,b.flags & kVsSiren);
        // (how it bends, from its last two places; held while it stands. Noise in a walker's heading is no bend)
        const VBox was = box_[size_t(s)];
        box_[size_t(s)] = b;
        if (const float m = glm::distance(b.c, was.c); m > 0.02f && m < 3.0f && !(b.flags & kVsPerson))
            box_[size_t(s)].turn = std::clamp(std::remainder(b.yaw - was.yaw, 6.2831853f) / m, -0.25f, 0.25f);
        else box_[size_t(s)].turn = was.turn;
        if (c != cell_[size_t(s)]) { unlink(s); link(s); }
        return;
    }
    int s;
    if (!free_.empty()) { s = free_.back(); free_.pop_back(); box_[size_t(s)] = b; live_[size_t(s)] = 1; }
    else { s = int(box_.size()); box_.push_back(b); cell_.push_back(0); cell_index_.push_back(0); live_.push_back(1); }
    if (b.flags & kVsSiren) set_siren(s,true);
    slot_[b.key] = s;
    link(s);
    ++live_n_;
}
void VehicleSpace::drop(uint32_t key) {
    if (!struck_.empty()) struck_.erase(key);
    auto it = slot_.find(key);
    if (it == slot_.end()) return;
    remove_slot(it->second);
}

// Called for explicit removals and temporary removals alike. The caller
// decides whether to retain struck_ until the simulation releases the slot.
void VehicleSpace::remove_slot(int s) {
    const auto key=box_[s].key;
    if (box_[s].flags & kVsSiren) set_siren(s,false);
    unlink(s);
    live_[size_t(s)] = 0;
    free_.push_back(s);
    slot_.erase(key);
    blocked_.erase(key);
    --live_n_;
}
void VehicleSpace::set_slow_zone(uint32_t key, glm::vec3 start, glm::vec3 end, float mps, bool hold_entries) {
    const glm::vec2 d(end.x-start.x, end.z-start.z);
    const float length = glm::length(d);
    if (length < 1.f || mps <= 0.f) { remove_slow_zone(key); return; }
    const SlowZone zone{key, start, d/length, length, (end.y-start.y)/length, mps, hold_entries};
    for (auto& s : slow_zones_) if (s.key == key) { s = zone; return; }
    slow_zones_.push_back(zone);
}
void VehicleSpace::remove_slow_zone(uint32_t key) {
    std::erase_if(slow_zones_, [key](const SlowZone& z) { return z.key == key; });
}
float VehicleSpace::approach_speed(const VBox& car, float desired) const {
    for (const auto& z : slow_zones_) {
        if (!z.hold_entries && desired <= z.mps) continue;
        const auto d = car.c - glm::vec2(z.start.x, z.start.z);
        const float reach = z.length+190.f;
        if (glm::dot(d, d) > reach*reach) continue;
        const float heading = glm::dot(car.fwd(), z.along);
        if (std::abs(heading) < .74f) continue;
        const float s = glm::dot(d, z.along);
        const float to_entry = heading > 0.f ? -s : s - z.length;
        // Release after the tail clears the last cone. Leave crossing
        // streets, parallel roads and traffic above a bridge alone.
        if (to_entry < -z.length-car.hl || to_entry > 190.f) continue;
        if (std::abs(car.y - (z.start.y + s*z.grade)) > kVsHeight) continue;
        const float gap = std::max(0.f, to_entry - car.hl - 6.f);
        if (std::abs(d.x*z.along.y - d.y*z.along.x) > 7.5f+.045f*gap) continue;
        // Hold both approaches while the crew needs the width of the
        // road. Leave a buffer behind the cones. A car already through
        // the line keeps moving so the truck has space to turn.
        const float bumper = to_entry - car.hl;
        const bool wait = z.hold_entries && bumper >= 12.f;
        const float target = wait ? 0.f : z.mps;
        const float braking = wait ? std::max(0.f, bumper - 22.f) : gap;
        desired = std::min(desired, std::sqrt(target*target + 2.f*2.35f*braking));
    }
    return desired;
}

void VehicleSpace::drop_system(VSys sys) {
    std::erase_if(slow_zones_,[sys](const SlowZone& z){ return vs_sys(z.key)==sys; });
    std::vector<uint32_t> keys;
    for (const auto& [k, s] : slot_) if (vs_sys(k) == sys) keys.push_back(k);
    for (uint32_t k : keys) drop(k);
}
const VBox* VehicleSpace::get(uint32_t key) const {
    auto it = slot_.find(key);
    return it == slot_.end() ? nullptr : &box_[size_t(it->second)];
}
VehicleSpace::VehicleSpace() : director_(std::make_unique<ParkDirector>()) {}
VehicleSpace::~VehicleSpace() = default;

void VehicleSpace::clear() {
    director_->clear();
    slow_zones_.clear();
    sirens_.clear(); cell_index_.clear();
    box_.clear(); cell_.clear(); live_.clear(); free_.clear(); slot_.clear(); grid_.clear(); blocked_.clear(); in_way_.clear(); asides_.clear(); strikes_.clear(); struck_.clear(); live_n_ = 0;
}

void VehicleSpace::around(glm::vec2 p, float r, std::vector<const VBox*>& out) const {
    out.clear();
    visit_near(p,r,[&](const VBox* o) { out.push_back(o); return true; });
}

template<class Visit>
bool VehicleSpace::visit_near(glm::vec2 p,float r,Visit visit) const {
    if (!(r>=0.f) || !live_n_ || !std::isfinite(p.x) || !std::isfinite(p.y)) return true;
    const float r2=r*r;
    auto inside=[&](glm::vec2 c){const auto d=c-p; return glm::dot(d,d)<=r2;};
    auto scan_all=[&] {
        for (size_t s=0;s<box_.size();++s)
            if (live_[s] && inside(box_[s].c) && !visit(&box_[s])) return false;
        return true;
    };
    // Avoid overflowing grid coordinates or the cell count on world-wide queries.
    if (r>32*kCell || std::max(std::abs(p.x),std::abs(p.y))>1.e9f) return scan_all();
    const int x0 = int(std::floor((p.x - r) / kCell)), x1 = int(std::floor((p.x + r) / kCell));
    const int z0 = int(std::floor((p.y - r) / kCell)), z1 = int(std::floor((p.y + r) / kCell));
    if ((x1-x0+1)*(z1-z0+1)>4096) return scan_all();
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            auto it = grid_.find((int64_t(int32_t(x)) << 32) ^ int64_t(uint32_t(int32_t(z))));
            if (it == grid_.end()) continue;
            for (int s : it->second) if (inside(box_[size_t(s)].c) && !visit(&box_[size_t(s)])) return false;
        }
    return true;
}

// ---------------------------------------------------------------- the players
void VehicleSpace::set_eyes(const std::vector<glm::vec3>& at, const std::vector<glm::vec2>& dirs) { eyes_ = at; eye_dirs_ = dirs; }
// (the brain's rule - npc/brain.h: one for every system)
bool VehicleSpace::seen(glm::vec3 p, float r) const { return Brain::sees(eyes_, eye_dirs_, p, r); }

// ---------------------------------------------------------------- the guard
bool VehicleSpace::may_move(const VBox& to, uint32_t* blocker, const std::function<bool(const VBox&)>& skip) const {
    const VBox* cur = get(to.key);
    const float radius=std::max(to.hl,to.hw)+kVsMaxHalf*1.42f+0.5f;
    return visit_near(to.c,radius,[&](const VBox* o) {
        if (o->key == to.key) return true;
        if (o->owner && o->owner == to.key) return true;          // (its own people at its door)
        if (skip && skip(*o)) return true;                        // (what this one may overlap: the caller's rule)
        const float g = vs_gap(to, *o);
        // (past a PARKED car it may brush - 4 cm, under what the check counts: pulling into a bay between two, the
        //  car's corner swings across the line, and a stop there for good was the car park's jam - the stuck log)
        if (g >= ((o->flags & kVsParked) && !(o->flags & kVsPerson) && !(to.flags & kVsPerson) ? -0.04f : 0.0f)) return true;
        if (cur) {
            // (in it already - put there, or it came into this one: it may stand, or move OUT of it; not stay in it
            //  on the move - two cars in each other driving on together would be a ghost for good)
            //  (OUT: its middle further from the other's - the depth along the shallowest axis is no measure: two in
            //  one place driving on along their lane keep that depth across it)
            const float g0 = vs_gap(*cur, *o);
            const bool still = glm::distance(cur->c, to.c) < 1e-3f && std::abs(std::remainder(cur->yaw - to.yaw, 6.2831853f)) < 1e-4f;
            //  - and no deeper: a car backing out swung its nose further into the next one while its middle went away)
            //  (2026-12-05, OR shallower: two commuters stood in each other's corners in the forest jam; each one's way out
            //  - forward and to the side, round the other's corner - first brought its middle a little nearer the other's,
            //  so each was refused for good, 96 plans in a row. A move that leaves them less deep in each other is a move
            //  OUT; two driving on side by side keep the same depth, so they are still refused.)
            if (g0 < 0.0f && (still || (g >= g0 - 1e-4f && (g > g0 + 2e-4f || glm::distance(to.c, o->c) > glm::distance(cur->c, o->c) + 1e-4f)))) return true;
        }
        // STRUCK (the header): a vehicle that could not have stopped for him
        if (strikes_on_ && (o->flags & kVsPerson) && !(to.flags & (kVsPerson | kVsPhysical)) &&
            (vs_sys(o->key) == VSys::Walker || (vs_sys(o->key) == VSys::People && vs_index(o->key) < strike_limit_))) {
            const bool npc_person = vs_sys(o->key) == VSys::People;
            if (struck_.count(o->key)) { if (npc_person) return true; }
            else {
                const glm::vec2 from = cur ? cur->c : to.c;
                glm::vec2 n = o->c - from;
                const float L = glm::length(n);
                n = L > 1e-4f ? n / L : to.fwd();
                const float closing = hit::speed_at_contact(glm::dot(to.vel - o->vel, n), cur ? vs_gap(*cur, *o) : 0.0f);
                if (closing >= hit::kKnockSpeed) {
                    strikes_.push_back({ o->key, to.key, o->c, o->y, to.vel, closing });
                    if (notes_.size() < 64) notes_.push_back(strikes_.back());
                    struck_.insert(o->key);
                    if (npc_person) return true;
                }
            }
        }
        if (blocker) *blocker = o->key;
        if ((o->flags & kVsPerson) && vs_sys(o->key) == VSys::People && !(to.flags & kVsPerson)) asides_[o->key] = to.key;      // (he is asked to step aside)
        return false;
    });
}
void VehicleSpace::unstrike(uint32_t person) { struck_.erase(person); }
bool VehicleSpace::free(const VBox& b, float margin) const {
    return visit_near(b.c,std::max(b.hl,b.hw)+kVsMaxHalf*1.42f+margin+0.5f,[&](const VBox* o) {
        return o->key==b.key || (o->owner && o->owner==b.key) || !(gap_with_margin(b,*o,margin)<margin);
    });
}
void VehicleSpace::note_blocked(uint32_t key, bool blocked, float dt) {
    if (blocked) blocked_[key] += dt;
    else if (!blocked_.empty()) blocked_.erase(key);
}
void VehicleSpace::take_asides(uint32_t lo, uint32_t hi, std::vector<std::pair<uint32_t, uint32_t>>& out) {
    out.clear();
    for (auto it = asides_.begin(); it != asides_.end();) {
        const uint32_t i = vs_index(it->first);
        if (i >= lo && i < hi) { out.push_back(*it); it = asides_.erase(it); }
        else ++it;
    }
}
float VehicleSpace::blocked_for(uint32_t key) const {
    auto it = blocked_.find(key);
    return it == blocked_.end() ? 0.0f : it->second;
}

// ---------------------------------------------------------------- the look along a way
VehicleSpace::Hit VehicleSpace::sweep(const VBox& self, const std::function<bool(float, glm::vec2&, float&)>& at, float range, float step,
                                      float horizon, const std::function<bool(const VBox&)>& skip, float from) const {
    Hit h;
    // (the candidates once: everything within reach of the whole look, moving ones swept along their way)
    // The projected outline and its reach are invariant across path samples.
    struct Candidate { VBox box; float reach; };
    // (this thread's own list, kept from look to look: thousands of looks a second)
    static thread_local std::vector<Candidate> spare;
    struct Kept { std::vector<Candidate> v = std::move(spare); Kept() { v.clear(); } ~Kept() { spare = std::move(v); } } kept;
    auto& cand = kept.v;
    const float radius=range+kVsMaxHalf*2.f+45.f*std::max(horizon,0.f);
    const float rs=std::sqrt(self.hl*self.hl+self.hw*self.hw);
    visit_near(self.c,radius,[&](const VBox* o) {
        if (o->key==self.key || (skip && skip(*o))) return true;
        VBox b = *o;
        if (horizon > 0.0f && glm::dot(b.vel, b.vel) > 0.09f) {
            const glm::vec2 D = b.vel * horizon;
            b.c += 0.5f * D;
            b.hl += 0.5f * std::abs(glm::dot(D, b.fwd()));
            b.hw += 0.5f * std::abs(glm::dot(D, b.right()));
        }
        cand.push_back({b,rs+std::sqrt(b.hl*b.hl+b.hw*b.hw)});
        return true;
    });
    if (cand.empty()) return h;
    step = std::max(step, 0.25f);
    for (float d = from; d <= range + 1e-3f; d += step) {
        VBox s = self;
        if (!at(d, s.c, s.yaw)) break;
        for (const auto& [o,reach] : cand) {
            if (glm::distance(o.c,s.c)>reach) continue;
            if (vs_gap(s, o) >= 0.0f) continue;
            h.hit = true; h.d = d; h.key = o.key; h.flags = o.flags;
            h.v_along = glm::dot(o.vel, s.fwd());
            return h;
        }
    }
    return h;
}

// ---------------------------------------------------------------- sirens
float VehicleSpace::siren_for(const VBox& me, float range, float lat, bool* behind, float* siren_speed) const {
    if (sirens_.empty()) return -1.f;
    float best=-1.f;
    bool best_moving=false;
    const glm::vec2 mf=me.fwd();
    auto consider=[&](const VBox* s) {
        if (!(s->flags & kVsSiren) || s->key == me.key || std::abs(s->y - me.y) > kVsHeight) return true;
        const glm::vec2 sf = s->fwd(), rel = me.c - s->c;
        const float along = glm::dot(rel, sf);                     // (how far ahead of it along its way)
        const float side = std::abs(rel.x * sf.y - rel.y * sf.x);
        if (side > lat) return true;
        // Hold the shoulder until the rear of the emergency vehicle has
        // cleared our bumper, including its overhang as the two roads bend.
        const float overlap = s->hl + std::abs(glm::dot(mf,sf))*me.hl +
                              std::abs(glm::dot(me.right(),sf))*me.hw;
        if (along < -overlap - .75f) return true;
        const float same = glm::dot(sf, mf);
        const bool from_behind = same > 0.3f;
        if (!from_behind && same > -0.3f) return true;                  // (across its way: not on it)
        const float d = glm::length(rel);
        // A stopped beacon must not mask a responder coming up the queue.
        const float speed = glm::length(s->vel);
        const bool moving = speed > .5f;
        if (best < 0.f || (moving != best_moving ? moving : d < best)) {
            best = d;
            best_moving = moving;
            if (behind) *behind = from_behind;
            if (siren_speed) *siren_speed = speed;
        }
        return true;
    };
    if (sirens_.size()==1) {
        const auto& s=box_[sirens_.front()];
        if (glm::distance(s.c,me.c)<=range) consider(&s);
    } else {
        // Preserve the original tie order for equally distant vehicles.
        visit_near(me.c,range,consider);
    }
    return best;
}
bool VehicleSpace::siren_near(glm::vec2 p, float r, uint32_t self, float min_speed) const {
    for (int i : sirens_) {
        const auto& b = box_[i];
        if (b.key != self && glm::dot(b.vel, b.vel) >= min_speed * min_speed && glm::distance(b.c, p) <= r) return true;
    }
    return false;
}

// ---------------------------------------------------------------- checks
int VehicleSpace::overlaps(std::vector<std::pair<uint32_t, uint32_t>>* out, float depth) const {
    int n = 0;
    std::vector<const VBox*> nb;
    for (size_t s = 0; s < box_.size(); ++s) {
        if (!live_[s] || (box_[s].flags & kVsPerson)) continue;
        const VBox& a = box_[s];
        around(a.c, std::sqrt(a.hl * a.hl + a.hw * a.hw) + kVsMaxHalf * 1.42f, nb);
        for (const VBox* b : nb) {
            const bool person = (b->flags & kVsPerson) != 0;                                  // (a vehicle in somebody on foot counts too - each such pair once, from the vehicle)
            if (!person && b->key <= a.key) continue;
            if (person && b->owner == a.key) continue;                                      // (his own car, its crew, the bus he boards)
            if (vs_sys(a.key) == VSys::Player && vs_sys(b->key) == VSys::Player) continue;      // (the players' own cars: the physics')
            if (vs_gap(a, *b) < -depth) { ++n; if (out) out->push_back({ a.key, b->key }); }
        }
    }
    return n;
}
std::string VehicleSpace::name(uint32_t key) {
    static const char* k[] = { "?", "traffic", "commuter", "ambulance", "lorry", "player car", "player on foot", "person", "hole", "aircraft", "works" };
    const int s = int(vs_sys(key));
    char b[48];
    std::snprintf(b, sizeof(b), "%s %u", s >= 0 && s < 11 ? k[s] : "?", vs_index(key));
    return b;
}

}  // namespace vibe::npc
