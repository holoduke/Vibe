// THE SERVICE STATION'S SHOP (2026-12-26; the owner: "people in the fuel station are when entering all standing still").
// Before, somebody "in the shop" was a local or a driver sent to ONE place at a shelf, who stood there in a plain waiting
// stance for up to half a minute and went away, and a "pay" point where everybody stood on top of each other. Now a VISIT:
//   in by the door - one to three shelves (looks at the goods, takes something off the shelf, sometimes puts it back) or the
//   coffee machine - the queue - the till - one in three sits down in the cafe with a cup - out, a while outside, in again.
// The places are the site file's (gasstation.nav, written by tools/gasstation/shop_kit.py shop_nav): spots "browse" (with
// the point on the shelf as aim), "brew" (the coffee machine one serves oneself), "queue" (in order: the first is at the
// till), "cashier", "barista"; seats "cafe" (stools at the window and the long table) and "lounge" (soft chairs), "bistro" (a chair at a table).
// Its chances come from a generator of its own (srng). Tests: tests/test_station_shop.cpp, [station_shop].
#include "npc/npc_impl.h"

#include <algorithm>

namespace vibe::npc {
namespace {
constexpr uint8_t kStyleLook = 7;      // (looks at the spot's aim, close by: the renderer's shelf gestures)
}

bool World::Impl::shop_open() const {
    for (const Place& p : spots) if (p.zone == 0 && p.kind == "queue") return true;
    return false;
}

void World::Impl::shop_visit(Agent& a, int stops) {
    a.shop_at = Agent::Browse; a.visit_left = uint8_t(std::clamp(stops, 0, 6)); a.visit_slot = -1; a.visit_goods = false;
}

// A free place of these kinds in the shop, not the one he comes from; -1: none.
int World::Impl::shop_pick(const std::vector<Place>& v, std::initializer_list<const char*> kinds, glm::vec3 from) {
    std::vector<int> c;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].zone != 0 || v[i].user >= 0 || glm::distance(v[i].p, from) < 0.8f) continue;
        for (const char* k : kinds) if (v[i].kind == k) { c.push_back(int(i)); break; }
    }
    return c.empty() ? -1 : c[size_t(srng.pick(int(c.size())))];
}

// The queue's places in their order; the last one that is taken (-1: nobody waits).
int World::Impl::queue_end(std::vector<int>& line) const {
    line.clear();
    int last = -1;
    for (size_t i = 0; i < spots.size(); ++i) if (spots[i].zone == 0 && spots[i].kind == "queue") {
        if (spots[i].user >= 0) last = int(line.size());
        line.push_back(int(i));
    }
    return last;
}

// The next thing of a visit. False: it is over (the person's own plans go on).
bool World::Impl::plan_visit(Agent& a, std::vector<Task>& plan) {
    const int me = int(&a - agents.data());
    auto look = [&](const Place& pl, float t) {
        Task st; st.type = Stand; st.p = pl.p; st.yaw = pl.yaw; st.time = t; st.style = kStyleLook; st.aim = pl.aim; st.has_aim = pl.has_aim;
        return st;
    };
    auto reach = [&](const Place& pl, Act act) {
        Task d; d.type = DoAct; d.a = int(act); d.p = pl.aim; d.yaw = pl.yaw; plan.push_back(d);
    };
    if (a.shop_at == Agent::Browse) {
        if (a.visit_left > 0) {
            --a.visit_left;
            const bool brew = srng.chance(0.22f);
            int i = brew ? shop_pick(spots, { "brew" }, a.pos) : -1;
            if (i < 0) i = shop_pick(spots, { "browse" }, a.pos);
            if (i >= 0) {
                spots[size_t(i)].user = me; a.spot = i;
                const Place& pl = spots[size_t(i)];
                plan_stay(a, plan, false, i, 0.0f, Pose::Stand);
                plan.pop_back();
                const bool coffee = pl.kind == "brew";
                plan.push_back(look(pl, coffee ? srng.range(6.0f, 10.0f) : srng.range(2.5f, 6.0f)));
                if (pl.has_aim && !a.item && srng.chance(coffee ? 1.0f : 0.7f)) {      // (off the shelf - and, now and then, back)
                    reach(pl, Act::PickUp);
                    plan.push_back(look(pl, srng.range(1.5f, 4.0f)));
                    if (!coffee && srng.chance(0.3f)) reach(pl, Act::PutDown); else a.visit_goods = true;
                }
                return true;
            }
        }
        a.shop_at = a.visit_goods || srng.chance(0.75f) ? Agent::Queue : Agent::After;
        a.visit_slot = -1;
    }
    if (a.shop_at == Agent::Queue) {
        std::vector<int> line;
        const int last = queue_end(line);
        const int slot = a.visit_slot > 0 ? a.visit_slot - 1 : a.visit_slot == 0 ? -1 : last + 1;
        if (slot >= 0 && slot < int(line.size()) && spots[size_t(line[size_t(slot)])].user < 0) {
            const int i = line[size_t(slot)];
            const Place& pl = spots[size_t(i)];
            spots[size_t(i)].user = me; a.spot = i;
            if (a.visit_slot > 0 && glm::distance(a.pos, pl.p) < 1.6f && (!nav || nav->raycast_walkable(a.pos, pl.p))) { Task ap; ap.type = GoPoint; ap.p = pl.p; plan.push_back(ap); }      // (one place on: a step or two, straight)
            else { plan_stay(a, plan, false, i, 0.0f, Pose::Stand); plan.pop_back(); }
            a.visit_slot = int8_t(slot);
            Task st; st.type = Stand; st.a = i; st.p = pl.p; st.yaw = pl.yaw; st.aim = pl.aim; st.has_aim = pl.has_aim;
            st.time = slot == 0 ? srng.range(7.0f, 13.0f) : 40.0f; st.style = slot == 0 ? kStyleLook : uint8_t(0);
            plan.push_back(st);
            if (slot == 0) reach(pl, Act::PickUp);                               // (what he bought, over the counter)
            return true;
        }
        if (a.visit_slot < 0 && slot >= int(line.size())) {      // (the queue is full: another look round first)
            a.shop_at = Agent::Browse; a.visit_left = 1;
            const int i = shop_pick(spots, { "browse" }, a.pos);
            if (i >= 0) { spots[size_t(i)].user = me; a.spot = i; plan_stay(a, plan, false, i, 0.0f, Pose::Stand); plan.pop_back(); plan.push_back(look(spots[size_t(i)], srng.range(4.0f, 9.0f))); return true; }
        }
        a.shop_at = Agent::After;
    }
    if (a.shop_at == Agent::After) {
        a.shop_at = Agent::Leave;
        const bool paid = a.visit_slot == 0;
        if (paid) { const float r = srng.uni(); a.item = uint8_t(r < 0.45f ? Item::Bag : r < 0.92f ? Item::Cup : Item::None); }
        if (srng.chance(a.role == Traveller ? 0.12f : 0.45f)) {
            const int i = shop_pick(seats, { "cafe", "lounge", "bistro" }, a.pos);
            if (i >= 0) {
                seats[size_t(i)].user = me; a.seat = i;
                if (paid) a.item = uint8_t(Item::Cup);
                plan_stay(a, plan, true, i, srng.range(45.0f, 130.0f), Pose::Sit);
                return true;
            }
        }
    }
    a.shop_at = Agent::NoVisit; a.visit_slot = -1;
    return false;
}

// Somebody whose day is the shop (Agent::patron: half of the station's locals): outside a while, then a visit again.
void World::Impl::plan_patron(Agent& a, std::vector<Task>& plan) {
    if (a.visit_out) {
        a.visit_out = false;
        // (what he carried is gone when he comes in again - not in front of somebody's eyes)
        if (!brain.watched(a.pos, 15.0f)) a.item = 0;
        shop_visit(a, 1 + srng.pick(3));
        if (plan_visit(a, plan)) return;
    }
    a.visit_out = true;
    const bool night = hours < 6.0f || hours >= 22.0f;
    const float stay = srng.range(12.0f, 45.0f) * (night ? 2.0f : 1.0f);
    const int i = srng.chance(0.4f) ? shop_pick(seats, { "bench" }, a.pos) : -1;
    if (i >= 0) { seats[size_t(i)].user = int(&a - agents.data()); a.seat = i; plan_stay(a, plan, true, i, stay, Pose::Sit); return; }
    // (somewhere on the walk in front: nobody stands on another's node for long)
    static const char* kOut[] = { "w_s", "w_mid", "smoke", "w_n", "gap_w" };
    const auto it = node_of.find(kOut[srng.pick(5)]);
    if (it == node_of.end()) return;
    Task go; go.type = GoNode; go.a = it->second; plan.push_back(go);
    Task st; st.type = Stand; st.p = nodes[size_t(it->second)].p; st.yaw = srng.range(-kPi, kPi); st.time = stay * 0.6f; st.style = uint8_t(srng.pick(5)); plan.push_back(st);
}

// Behind the coffee counter: from the machine to the pastries to the hatch, a quarter of a minute each.
void World::Impl::plan_barista(Agent& a, std::vector<Task>& plan) {
    const int i = shop_pick(spots, { "barista" }, a.pos);
    if (i < 0) return;
    spots[size_t(i)].user = int(&a - agents.data()); a.spot = i;
    plan_stay(a, plan, false, i, srng.range(12.0f, 26.0f), Pose::Stand);
    plan.back().style = 12; plan.back().aim = spots[size_t(i)].aim; plan.back().has_aim = spots[size_t(i)].has_aim;
}

// Standing in the queue: on as soon as the place in front is free.
bool World::Impl::queue_moves(const Agent& a) const {
    if (a.shop_at != Agent::Queue || a.visit_slot <= 0 || a.spot < 0) return false;
    std::vector<int> line;
    queue_end(line);
    return size_t(a.visit_slot - 1) < line.size() && spots[size_t(line[size_t(a.visit_slot - 1)])].user < 0;
}
}  // namespace vibe::npc
