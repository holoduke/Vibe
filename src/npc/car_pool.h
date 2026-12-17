#pragma once
// THE CAR THAT DRIVES OFF IS THE CAR THAT STOOD THERE (2026-12-14, the owner: "sometimes cars change when pedestrians
// step in"). Plain logic, no engine (tests/test_car_pool.cpp, tag [carpool]).
//
// The shown NPC cars come from two pools of models (jeep.cpp npc_cars_init / npc_cars_place): one for cars that
// stand (posed once, never moved) and one for cars that move. A parked car - a commuter's in its bay - is lent a
// model of the standing pool. When its owner had got in and it backed out, it stopped "standing": its model was let
// go and another one was picked from the moving pool - with that model's damage reset, and, when every moving model
// of its kind was lent already, of ANOTHER KIND (the pick falls back to any free model). The car the walker reached
// turned into a different car as it drove off.
//
// Now the lent model stays with its car: the entry itself joins the moving pool, and a free model of the moving pool
// (of the same kind when there is one) takes its place in the standing pool, so both pools keep their sizes.
// Entry: anything with `int agent; bool still;` and a kind given by `kind_of(entry)`.
#include "npc/npc.h"
#include <algorithm>
#include <cstddef>
#include <vector>

namespace vibe::npc::car_pool {

// The shuttle renderer indexes *all* bus views, including hidden ones. Only
// visible traffic within reach gets a physical chassis. Keep the two identities
// together through the distance sort, since a shuttle's look is a truck's.
struct Request {
    float distance;
    int agent, shuttle_slot;
};

inline std::vector<Request> requests(const std::vector<View>& views,glm::vec3 eye,float reach,bool have_bus) {
    std::vector<Request> out;
    int next_bus=0;
    for (size_t i=0;i<views.size();++i) {
        const auto& v=views[i];
        if (v.kind!=Kind::Car) continue;
        const int slot=(v.style&kCarBus) ? next_bus++ : -1;
        if (v.hidden || (slot>=0 && !have_bus)) continue;
        const float d=glm::distance(v.pos,eye);
        if (d<reach) out.push_back({d,int(i),slot});
    }
    std::sort(out.begin(),out.end(),[](const Request& a,const Request& b) {
        return a.distance==b.distance ? a.agent<b.agent : a.distance<b.distance;
    });
    return out;
}

// Entry k (a standing-pool model lent to a car that now moves): it becomes a moving-pool model and stays lent.
// Returns the free entry that went to the standing pool in its place (-1: none was free - the pools are one
// model apart until a car is let go).
struct AnyModel { template<class E> bool operator()(const E&) const { return true; } };
template <class E, class KindOf, class Available = AnyModel>
int hand_over_to_moving(std::vector<E>& pool, size_t k, KindOf kind_of, Available available = {}) {
    if (k >= pool.size() || !pool[k].still) return -1;
    pool[k].still = false;
    int other = -1;
    for (size_t i = 0; i < pool.size(); ++i) {
        if (i == k || pool[i].still || pool[i].agent >= 0 || !available(pool[i])) continue;
        if (kind_of(pool[i]) == kind_of(pool[k])) { other = int(i); break; }
        if (other < 0) other = int(i);
    }
    if (other >= 0) pool[size_t(other)].still = true;
    return other;
}

}  // namespace vibe::npc::car_pool
