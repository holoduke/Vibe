// THE PLAYER ABOARD A TRAIN (systems/train_walk.h; engine/train_cabin.h: what is solid in there; docs/systems/highmill.md "The train"). While one stands at a platform with
// its doors open he walks in as into a room; from then on his step is made in the car's own metres (the cargo ship's deck does the same for whoever is on it:
// levels/city/code/cargo_ship.cpp), so that he stands still when he does nothing, at any speed, and can walk through the whole train. He leaves it by a door that is open.
#include "engine/vk_engine/systems/train_walk.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/sectors.h"

#include "engine/log.h"
#include "engine/platform_carry.h"
#include "engine/train_cabin.h"

#include <cstdlib>

namespace vibe {
namespace { namespace tr = npc::trainride; constexpr float kTick = 1.0f / 120.0f; }

const TrainWalkSys::Line* TrainWalkSys::line() const {
    for (const Line& l : lines_) if (l.id == id_) return &l;
    return nullptr;
}
bool TrainWalkSys::on_foot() const { return !eng.fly_mode_ && !eng.jeep_driving() && eng.jeep_ride_ < 0; }

void TrainWalkSys::carry(float dt) {
    if (!on_) return;
    const Line* l = line();
    // (put somewhere else - a new life, a story's scene -, or in a car of his own: he is not here any more)
    if (!l || !on_foot() || glm::distance(tr::from_car(car(*l, k_, c_, t_), at_), eng.player_.position) > 1.5f) { on_ = false; return; }
    t_ += double(dt);
    was_ = at_;
    eng.player_.position = tr::from_car(car(*l, k_, c_, t_), at_);
}

bool TrainWalkSys::walk(game::Player& p, const game::PlayerInput& in, float dt) {
    if (lines_.empty()) return false;
    const glm::vec3 half(0.0f, 0.9f, 0.0f);
    if (!on_) {
        if (p.vault.active || p.swim_out.active || !on_foot()) return false;
        const double t = eng.sys<SectorsSys>().logic_time();
        for (const Line& l : lines_) for (int k = 0; k < int(l.T.starts.size()) && !on_; ++k) {
            const auto s = l.T.stand(k, t);
            if (s.since < 0.0 || sector_logic::Track::doors(s) < train_cabin::kOpen) continue;
            for (int c = 0; c < l.T.each && !on_; ++c) {
                const glm::mat4 M = car(l, k, c, t);
                if (glm::distance(glm::vec3(M[3]), p.position) > 9.0f) continue;
                const glm::vec3 q = tr::to_car(M, p.position);
                if (!train_cabin::inside(q - half, 1.42f)) continue;
                on_ = true; id_ = l.id; k_ = k; c_ = c; at_ = was_ = q; t_ = t; yaw_ = tr::yaw_of(M);
                log::infof("[train] the player gets on train %d, car %d", k, c);
            }
        }
        if (!on_) return false;
    }
    const Line* l = line();
    if (!l) { on_ = false; return false; }
    const auto s = l->T.stand(k_, t_);
    const float open = s.since >= 0.0 ? sector_logic::Track::doors(s) : 0.0f; const int side = s.stop < 0 ? 0 : -int(l->T.track->side[size_t(s.stop)]);      // (1: to its right)
    const float lo = side < 0 ? open : 0.0f, ro = side > 0 ? open : 0.0f;
    const auto kind = [&](int c) { return l->T.each < 2 ? tr::Car::Middle : c == 0 ? tr::Car::Head : c == l->T.each - 1 ? tr::Car::Tail : tr::Car::Middle; };
    static thread_local std::vector<collision::AABB> all;
    all.clear();
    for (int c = c_ - 1; c <= c_ + 1; ++c) if (c >= 0 && c < l->T.each) train_cabin::car(all, kind(c), float(c_ - c) * train_cabin::kCarLong, lo, ro);
    // (in a doorway that shuts: it does not shut on him - he is drawn in)
    if (open < train_cabin::kOpen && std::abs(at_.x) > .88f) at_.x -= std::copysign(std::min(3.0f * dt, std::abs(at_.x) - .88f), at_.x);

    const glm::mat4 M = car(*l, k_, c_, t_);
    const float turn = tr::yaw_of(M);
    const auto dir = [&](glm::vec3 v, float by) { const float c = std::cos(by), n = std::sin(by); return glm::vec3(c * v.x - n * v.z, v.y, n * v.x + c * v.z); };
    game::Player q = p;
    q.position = at_; q.velocity = dir(p.velocity, -turn); q.yaw = p.yaw - turn; q.vault = {}; q.swim_out = {};
    game::PlayerInput at = in; at.around = nullptr; at.swim = false; at.wade = 0.0f; at.wade_pace = 1.0f;      // (what it knows of the way ahead is the world's)
    game::update_player(q, at, all, dt, all.size());
    at_ = q.position;
    p = q; p.position = tr::from_car(M, at_); p.velocity = dir(q.velocity, turn); p.yaw = q.yaw + turn;
    platform::pending().carry.on = true;      // (the people about do not push him: they are in the world's metres - npc_world.cpp)
    // through to the next car
    for (const int to : { -1, 1 }) if (c_ + to >= 0 && c_ + to < l->T.each && at_.z * float(to) > 0.5f * train_cabin::kCarLong) {
        c_ += to; at_.z -= float(to) * train_cabin::kCarLong; was_.z -= float(to) * train_cabin::kCarLong;
        yaw_ = tr::yaw_of(car(*l, k_, c_, t_));
    }
    if (!train_cabin::inside(at_ - half, open >= train_cabin::kOpen ? 1.60f : 1.45f)) {
        on_ = false;
        log::infof("[train] the player gets off");
    }
    return true;
}

void TrainWalkSys::after(float dt) {
    static thread_local std::vector<PkgLogic> near_;
    near_.clear();
    eng.sys<PackagesSys>().pkg_logic_list(near_);
    size_t n = 0;
    for (const PkgLogic& g : near_) {
        const auto& P = g.place->shared();
        if (P->tracks.empty()) continue;
        if (n == lines_.size()) lines_.emplace_back();
        Line& l = lines_[n++];
        if (l.P != P) { l.P = P; l.T = sector_logic::trains_of(*P); }
        l.id = *g.id; l.X = g.X;
        if (!l.T) --n;
    }
    lines_.resize(n);
    const double now = eng.sys<SectorsSys>().logic_time();
    // VIBE_TEST_TRAIN=<frame>[,<car>]: at that frame the player is put into the nearest train, in the aisle of that car (0 the first; 1)
    if (static const char* e = std::getenv("VIBE_TEST_TRAIN"); e && !on_ && int(eng.frame_number_) == std::atoi(e)) {
        const char* comma = std::strchr(e, ','); float best = 1e9f;
        for (const Line& l : lines_) for (int k = 0; k < int(l.T.starts.size()); ++k) {
            const int c = std::clamp(comma ? std::atoi(comma + 1) : 1, 0, l.T.each - 1);
            const glm::mat4 M = car(l, k, c, now);
            if (const float d = glm::distance(glm::vec3(M[3]), eng.player_.position); d < best) { best = d; on_ = true; id_ = l.id; k_ = k; c_ = c; at_ = was_ = { 0.0f, tr::kFloor + .92f, 0.0f }; t_ = now; yaw_ = tr::yaw_of(M); }
        }
        if (const Line* l = line(); on_ && l) { eng.player_.position = eng.prev_player_position_ = tr::from_car(car(*l, k_, c_, t_), at_); eng.player_.velocity = glm::vec3(0.0f); eng.player_.yaw = yaw_; }
        log::infof("[train] test: the player is put into train %d, car %d", k_, c_);
    }
    if (!on_) return;
    const Line* l = line();
    if (!l || !on_foot()) { on_ = false; return; }
    (void)dt;
    // The places' clock has just gone on, and what is drawn of him lies between his last two ticks (world_render.cpp): both are put where the car was at those moments, so that he
    // is drawn where the train is drawn, to the centimetre, however the ticks fall in the frames.
    const double left = std::clamp(double(eng.physics_accumulator_), 0.0, double(kTick));
    t_ = now + double(kTick) - left;
    eng.player_.position = tr::from_car(car(*l, k_, c_, t_), at_);
    eng.prev_player_position_ = tr::from_car(car(*l, k_, c_, t_ - double(kTick)), was_);
    const float yaw = tr::yaw_of(car(*l, k_, c_, now));
    eng.player_.yaw += std::remainder(yaw - yaw_, 6.2831853f);
    yaw_ = yaw;
}

}  // namespace vibe
