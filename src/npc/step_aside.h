// WHERE SOMEBODY ON FOOT GOES WHO IS ASKED TO STEP ASIDE (VehicleSpace::take_asides): the nearest place he can walk to in one straight line
// that is out of that vehicle's way - off the ground of its turn (npc/park_director.h) when it is on one, else off the 5 m before and
// behind it -, off every other ground somebody turns on, and clear of whatever stands there. Rather on the way he faces, and always along
// and across the vehicles about him as well: between two parked cars there is a hand's breadth to spare, and only straight on is a way out.
// (Until 2026-12-27 the 5 m before the car counted also when it was turning into its bay: he stood between the bay and the car beside it,
//  the car's nose at his side, and there was nowhere he was allowed to go. Both stood there for the rest of the day.)
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "npc/escape_path.h"
#include "npc/park_director.h"

namespace vibe::npc {

struct StepAside {
    const VehicleSpace& space; uint32_t self; glm::vec3 at; const VBox& car;
    EscapePath path; const ParkDirector::Ground* turn;
    StepAside(const VehicleSpace& s, uint32_t key, glm::vec3 p, const VBox& v) : space(s), self(key), at(p), car(v), path(&s, key, p), turn(s.director().find(v.key)) {
        if (turn && !turn->moving) turn = nullptr;
    }
    bool good(glm::vec3 to, float room = 0.0f) const {
        VBox b = vs_person(self, to, 0.0f);
        const glm::vec2 d = b.c - car.c;
        if (turn ? ParkDirector::on(*turn, b, room) : std::abs(glm::dot(d, car.right())) < car.hw + 0.4f && std::abs(glm::dot(d, car.fwd())) < car.hl + 5.0f) return false;
        if (space.director().driven_on(b, room)) return false;
        const int n = int(glm::distance(at, to) / 0.15f) + 1;
        for (int i = 1; i <= n; ++i) if (!path.clear(glm::mix(at, to, float(i - 1) / float(n)), glm::mix(at, to, float(i) / float(n)))) return false;
        return true;
    }
    bool find(float yaw, glm::vec3& out) const {
        std::vector<float> ways;
        for (int i = 0; i < 12; ++i) ways.push_back(yaw + 0.5235988f * float(i));
        for (const VBox* o : path.nearby)
            if (!(o->flags & kVsPerson) && vs_gap(vs_person(self, at, 0.0f), *o) < 1.5f) for (int i = 0; i < 4; ++i) ways.push_back(std::atan2(o->fwd().x, -o->fwd().y) + 1.5707963f * float(i));
        const auto off = [&](float a) { return std::abs(std::remainder(a - yaw, 6.2831853f)); };
        std::stable_sort(ways.begin(), ways.end(), [&](float a, float b) { return off(a) < off(b); });
        // (none: once more with less to spare. Between two bays there is a gap he just fits in, and the ground of the car that turned into
        //  the one took 2 cm too much of it: he stood at its flank, and the car park with them. 2026-12-29)
        for (const float room : { 0.0f, ParkDirector::kRoom - 0.05f })
            for (const float r : { 0.5f, 0.9f, 1.4f, 2.0f, 2.7f, 3.5f, 4.5f })
                for (const float a : ways) {
                    const glm::vec3 to = at + glm::vec3(std::sin(a), 0.0f, -std::cos(a)) * r;
                    if (good(to, room)) { out = to; return true; }
                }
        return false;
    }
};

}  // namespace vibe::npc
