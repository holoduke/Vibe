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
#include <cstddef>
#include <vector>

namespace vibe::npc::car_pool {

// Entry k (a standing-pool model lent to a car that now moves): it becomes a moving-pool model and stays lent.
// Returns the free entry that went to the standing pool in its place (-1: none was free - the pools are one
// model apart until a car is let go).
template <class E, class KindOf>
int hand_over_to_moving(std::vector<E>& pool, size_t k, KindOf kind_of) {
    if (k >= pool.size() || !pool[k].still) return -1;
    pool[k].still = false;
    int other = -1;
    for (size_t i = 0; i < pool.size(); ++i) {
        if (i == k || pool[i].still || pool[i].agent >= 0) continue;
        if (kind_of(pool[i]) == kind_of(pool[k])) { other = int(i); break; }
        if (other < 0) other = int(i);
    }
    if (other >= 0) pool[size_t(other)].still = true;
    return other;
}

}  // namespace vibe::npc::car_pool
