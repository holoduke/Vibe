// WHAT IS BEHIND SOMEBODY WHO SITS (2026-12-31; anim/seat_rest.h): the places' lists of seats say where one sits, not where the seat's back is - and
// a booth's is 12 cm behind that point, a chair's 20, a picnic table's bench has none. The solid things of the world know.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/seat_back.h"
#include "engine/physics_world.h"
#include "npc/npc.h"

#include <cmath>
#include <cstdlib>

namespace vibe {

anim::seatrest::Back SeatBackSys::seat_back(const npc::View& v, bool rides, float dt) {
    namespace sr = anim::seatrest;
    constexpr sr::Back kChair{ 0.20f, 0.17f }, kBox{ 0.12f, 0.0f };      // (a seat in a vehicle; a seat that is one solid box with its back)
    if (v.id >= found_.size()) found_.resize(size_t(v.id) + 64);
    Found& f = found_[v.id];
    const uint32_t frame = uint32_t(eng.frame_number_);
    const float moved = glm::distance(f.at, v.pos);
    const bool fresh = frame - f.frame > 30u || moved > 0.3f;
    if (fresh) f.rides = false;
    if (moved > 1e-3f && !fresh) f.rides = true;                          // (the seat itself moves)
    // (nothing there: once more every two seconds - people sit in a place before its solids are loaded)
    const bool none = !f.rides && f.want.at == sr::kNoBack && f.want.lean == 0.0f;
    f.again = none ? f.again - dt : 0.0f;
    if (fresh || moved > 1e-3f || rides != f.rides || (none && f.again <= 0.0f)) {
        f.again = 2.0f;
        f.rides = f.rides || rides;
        f.want = kChair;
        if (!f.rides && eng.physics_) {
            const glm::vec3 fwd(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
            constexpr float kUp[3] = { 0.20f, 0.34f, 0.48f }, kFrom = 0.06f;
            float d[3]; bool inside = false; int first = -1, last = -1;
            for (int i = 0; i < 3; ++i) {
                const PhysicsWorld::RayHit h = eng.physics_->raycast_static(v.pos + glm::vec3(0.0f, kUp[i], 0.0f) + fwd * kFrom, -fwd, 0.45f + kFrom);
                d[i] = h.hit ? h.distance - kFrom : 1.0f; inside |= h.hit && h.distance < 0.01f;
                if (h.hit) { if (first < 0) first = i; last = i; }
            }
            if (inside) f.want = kBox;
            else if (first < 0) f.want = sr::Back{};
            else {
                const float lean = last > first ? std::clamp((d[last] - d[first]) / (kUp[last] - kUp[first]), 0.0f, 0.35f) : 0.0f;
                f.want = { std::max(d[first] - lean * kUp[first], 0.05f), lean };
            }
            static const bool kLog = std::getenv("VIBE_LOG_SEAT_BACK") != nullptr;      // VIBE_LOG_SEAT_BACK=1: a line for everybody who has sat down - the seat and what is behind it
            if (kLog && (fresh || first >= 0)) log::infof("[seat] person %u (style %d) at (%.2f, %.2f, %.2f): behind him at 20 / 34 / 48 cm up %.2f %.2f %.2f m%s: back at %.2f, leaning %.2f", unsigned(v.id), int(v.style), v.pos.x, v.pos.y, v.pos.z,
                                 double(d[0]), double(d[1]), double(d[2]), inside ? " (one box)" : "", double(f.want.at), double(f.want.lean));
        }
        if (fresh) f.now = f.want;
    }
    f.at = v.pos; f.frame = frame;
    const float k = 1.0f - std::exp(-dt / 0.3f);
    f.now.at += (f.want.at - f.now.at) * k; f.now.lean += (f.want.lean - f.now.lean) * k;
    return f.now;
}

} // namespace vibe
