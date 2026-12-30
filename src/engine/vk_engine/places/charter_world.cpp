// THE CHARTER IN THE WORLD (systems/charter.h; how they fly: npc/charter.h; docs/systems/charter.md): the three aircraft stepped once a frame with what home's
// field has to say, the player who boards one, rides in it - leaning as it leans, pushed as it pushes - and gets off at the other end; tyre smoke and the jolt of a landing.
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/multiplayer.h"

#include "engine/globe.h"
#include "engine/gpu_particles.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/world_sound.h"
#include "npc/airfield_service.h"

#include <glm/gtc/matrix_transform.hpp>
#include <cstdlib>
#include <cstring>

namespace vibe {
namespace {
using R = npc::Regional;
using J = npc::CharterJet;
constexpr const char* kPhase[] = { "away", "approach", "go-around", "touchdown", "turn", "backtrack", "exit", "apron", "passenger transfer", "pushback", "line up", "take-off", "climb", "cruise" };
// VIBE_TEST_CHARTER=<jet>,<home|neo|tohome|toneo|outhome|outneo>,<n>[,aboard|left|right]: one of them (0 .. 2) stands there with its visit's clock at n s, has n metres to taxi before it takes off there, or flies there, n metres along its way (under 0: so many before its end); `aboard`, `left`, `right`: the player in it, on his feet or in a seat
int test_place(npc::CharterLine& L, int& filmed) {      // 1, 2: he sits, left or right
    static bool done = false;
    if (done) return 0;
    done = true;
    if (const char* e = std::getenv("VIBE_TEST_REGIONAL")) { L.jet[0].park(R::Home, 0); L.jet[0].t = float(std::atof(e)); }      // VIBE_TEST_REGIONAL=<s>: the aircraft at home's stand, so far into its visit
    const char* e = std::getenv("VIBE_TEST_CHARTER");
    if (!e) return 0;
    int k = 0; char what[16] = "", on[16] = ""; float n = 0.0f;
    if (std::sscanf(e, "%d,%15[a-z],%f,%15s", &k, what, &n, on) < 3) return 0;
    filmed = std::clamp(k, 0, npc::CharterLine::kJets - 1);
    J& j = L.jet[filmed];
    if (!std::strcmp(what, "home")) { for (J& o : L.jet) if (&o != &j && o.field == R::Home && o.state == J::Parked) o.park(R::Neo, 0); j.park(R::Home, 0); j.t = n; }
    else if (!std::strcmp(what, "neo")) { int g = 0; for (J& o : L.jet) if (&o != &j && o.field == R::Neo && o.state == J::Parked) g = (o.gate + 1) % R::gates; j.park(R::Neo, g); j.t = n; }
    else if (!std::strncmp(what, "out", 3)) {
        const R::Field f = !std::strcmp(what, "outhome") ? R::Home : R::Neo;
        for (J& o : L.jet) if (&o != &j && o.field == R::Home && f == R::Home && o.state == J::Parked) o.park(R::Neo, 0);
        j.park(f, f == R::Home ? 0 : 2); j.state = J::TaxiOut; j.t = 20.0f; j.body.n1[0] = j.body.n1[1] = npc::JetBody::kIdle;
        j.s = std::max(0.1f, npc::CharterMap::the().field[f].out[size_t(j.gate)].length() - n);
    }
    else { j.to = !std::strcmp(what, "tohome") ? R::Home : R::Neo; j.gate = j.to == R::Home ? 0 : 2; if (j.to == R::Home) for (J& o : L.jet) if (&o != &j && o.field == R::Home) o.park(R::Neo, 0); j.fly(n < 0.0f ? npc::CharterMap::the().field[j.to].arrive.length() + n : n); }
    if (on[0]) { j.passenger = true; j.aisle = 0.4f; }
    return !std::strcmp(on, "left") ? 1 : !std::strcmp(on, "right") ? 2 : 0;
}
}

bool CharterSys::step(float dt, npc::TaxiSim* taxi, bool occupied, bool blocked) {
    if (taxi) dt = turn_.share(eng.frame_number_, true, dt);
    if (!here() || (eng.net_ && eng.net_->role() == net::Role::Client)) return false;
    if (const int s = test_place(line, filmed)) { line.choose(eng.player_.position); take_seat(s == 2); seat_k_ = 1.0f; }
    const glm::vec3 at = eng.player_.position;
    for (J& j : line.jet) j.visitor = !j.passenger && j.aboard(at);
    // Over the land the wind the weather has, a little of it: the clouds' own is a gale.
    line.wind = eng.wind_vel_ * 0.45f;
    bool theirs = false;
    if (taxi) theirs = npc::step_charter(line, *taxi, dt, occupied, blocked);
    else line.step(std::clamp(dt, 0.0f, 0.5f));
    if (dozing()) doze(dt);
    line.choose(at);
    frame(dt);
    return theirs;
}
void CharterSys::tick(float dt) {
    boards_tick(dt);
    if (!tried_) make();
    if (const float mine = turn_.share(eng.frame_number_, false, dt); mine > 0.0f) step(mine, nullptr, false, false);
}

void CharterSys::frame(float dt) {
    const glm::vec3 eye = eng.player_.eye_position();
    static const bool lg = std::getenv("VIBE_LOG_CHARTER") != nullptr;      // VIBE_LOG_CHARTER=1: every second how each of them flies
    for (int k = 0; k < npc::CharterLine::kJets; ++k) {
        J& j = line.jet[k];
        const auto& b = j.body;
        for (int s = 0; s < 2; ++s) {      // (a fan as fast as one can see it turn; faster, the picture's own sixty a second would make it stand or run back)
            const float n = b.n1[s];
            fan_[k][s] = std::fmod(fan_[k][s] + (s ? 1.0f : -1.0f) * std::min(30.0f * n, 11.0f + 5.0f * n) * dt, 6.2831853f);
        }
        if (phase_[k] != int(j.phase)) {
            if (phase_[k] >= 0) log::infof("[charter] GH-08 %d: %s at (%.0f, %.0f, %.0f)%s", k + 1, kPhase[j.phase], double(j.p.x), double(j.p.y), double(j.p.z), j.passenger ? ", the player aboard" : "");
            phase_[k] = int(j.phase);
        }
        const float d = glm::distance(j.p, eye);
        // The wheels are spun up by the runway: that smokes, and is heard.
        const bool down = b.leg[1].down || b.leg[2].down, landed = j.state == J::Flying && down && !touched_[k] && j.phase == R::Roll;
        touched_[k] = down;
        if (landed) log::infof("[charter] GH-08 %d touches down: %.1f m/s, sinking %.2f m/s, nose %.1f deg up, %.1f m off the line", k + 1, double(j.v), double(j.pilot.touch_sink), double(glm::degrees(b.pitch())),
                                 double(npc::CharterMap::the().field[j.to].runway.of(b.cg).y));
        if (landed && eng.world_sound_ && d < 1500.0f) {
            eng.world_sound_->play_effect(ClipID::TyreSqueal, j.world({ 0, 0, 1.7f }), 0.55f, 1.28f, 0.0f, 0.0f);
            eng.world_sound_->play_effect(ClipID::Land, j.world({ 0, 0, 1.7f }), 0.9f, 0.62f, 0.0f, 0.0f);
        }
        if (d < 900.0f && j.state == J::Flying) for (int l = 0; l < 3; ++l) {
            const auto& L = b.leg[l];
            if (!L.down || L.slip < 6.0f) continue;
            const float load = std::clamp(L.load / 30000.0f, 0.1f, 1.2f);
            if (const uint32_t n = gpup::take_rate(smoke_[k][l], (l ? 300.0f : 110.0f) * load, dt)) {
                gpup::Burst q; q.kind = gpup::TyreSmoke; q.apart = true; q.count = n;
                q.pos = L.at + glm::vec3(0, 0.12f, 0) - j.velocity * (0.5f * dt); q.pos_jit = glm::vec3(0.30f, 0.10f, 0.30f) + glm::abs(j.velocity) * (0.5f * dt);
                q.vel = j.velocity * 0.16f + glm::vec3(0, 0.55f, 0); q.vel_jit = 1.5f; q.size = 0.34f; q.size_jit = 0.6f; q.life = 2.4f; q.life_jit = 0.6f;
                q.color = glm::vec3(0.50f, 0.51f, 0.54f); q.opacity = 0.34f; q.floor_y = L.at.y;
                gpup::emit(q);
            }
        }
        if (j.passenger && landed) eng.view_shake_add(std::clamp(0.10f + 0.28f * j.pilot.touch_sink, 0.0f, 0.5f), glm::vec3(0, -1, 0), "touchdown");
        if (static float t[npc::CharterLine::kJets]{}; lg && (t[k] -= dt) <= 0.0f) {
            t[k] = 1.0f;
            log::infof("[charter] %d %s x %.0f y %.1f z %.0f v %.1f vy %.2f nose %.1f bank %.1f n1 %.2f flap %.2f gear %.2f legs %.3f %.3f %.3f left %.0f t %.0f", k + 1, kPhase[j.phase], double(j.p.x), double(j.p.y), double(j.p.z), double(j.v),
                       double(j.velocity.y), double(glm::degrees(j.pitch)), double(glm::degrees(j.roll)), double(j.n1[0]), double(b.flap), double(b.gear), double(b.leg[0].squat), double(b.leg[1].squat), double(b.leg[2].squat), double(std::min(j.left(), 1.0e6)), double(j.t));
        }
    }
    // Who is aboard goes with it: his heading turns with the cabin's, and the seat's give throws him about a little.
    const int k = line.aboard();
    if (k >= 0) {
        const J& j = line.jet[k];
        if (rode_ == k) eng.player_.yaw += std::remainder(j.yaw - yaw_, 6.2831853f);
        yaw_ = j.yaw;
        // (a body that is pushed lags behind the cabin: a spring, critically damped, a hand's width at most)
        const glm::vec3 want = glm::clamp(-j.body.push * glm::vec3(0.010f, 0.0045f, 0.011f), glm::vec3(-0.055f), glm::vec3(0.055f));
        for (float left = std::min(dt, 0.1f); left > 0.0f; left -= 0.008f) { const float h = std::min(left, 0.008f); nudge_v_ += (70.0f * (want - nudge_) - 13.0f * nudge_v_) * h; nudge_ += nudge_v_ * h; }
        eng.player_.velocity = {};
        eng.player_.on_ground = true;
        eng.player_.step_smooth_offset = eng.player_.step_smooth_prev = 0.0f;
        since_ += dt;
        if (const bool offers = can_doze() || can_jump(); offers != offered_) { offered_ = offers; since_ = 0.0f; }
        seat_k_ = std::clamp(seat_k_ + (seated() ? dt : -dt) / 0.9f, 0.0f, 1.0f);
        const glm::vec3 up(0, R::deck + 0.9f + eng.player_.eye_offset_y(), j.aisle);
        eng.player_.position = j.world(glm::mix(up, seat_eye_, R::ease(seat_k_)) + nudge_) - glm::vec3(0, eng.player_.eye_offset_y(), 0);
        eng.prev_player_position_ = eng.player_.position;
    } else { nudge_ = nudge_v_ = glm::vec3(0.0f); seat_ = -1; seat_k_ = doze_ = since_ = 0.0f; }
    rode_ = k;
}

bool CharterSys::use(bool pressed) {
    if (static const char* e = std::getenv("VIBE_TEST_CHARTER_USE"); e)      // VIBE_TEST_CHARTER_USE=<frame>,<frame>..: the use key on those frames, for the charter only
        for (const char* p = e; p; p = std::strchr(p, ',') ? std::strchr(p, ',') + 1 : nullptr) pressed |= std::atoi(p) == int(eng.frame_number_);
    R& r = seen();
    if (r.passenger && ((eng.mp_ && eng.mp_->health <= 0.f) || !here() || (eng.net_ && eng.net_->role() == net::Role::Client))) r.passenger = false;
    if (!pressed || !here() || !(r.passenger || (eng.player_.on_ground && (!eng.net_ || eng.net_->role() != net::Role::Client) && r.inside(eng.player_.position)))) return false;
    if (dozing()) return true;
    if ((can_doze() || can_jump()) && since_ > kPrompt) { since_ = 0.0f; return true; }      // (what the key does is said again before it does it)
    if (can_doze()) { doze_ = 1e-3f; return true; }
    if (can_jump()) {
        r.jump(eng.player_.position, eng.player_.velocity);
        eng.prev_player_position_ = eng.player_.position;
        eng.player_.on_ground = false;
    } else if (r.passenger && r.phase == R::Stand) {
        r.passenger = false;
        r.t = std::min(r.t, R::visit - 2);
        eng.player_.position = eng.prev_player_position_ = r.p + glm::vec3(0, R::deck + 0.9f, r.aisle);
    } else if (!r.passenger && r.board(eng.player_.position)) {
        eng.holstered_ = true;
        eng.player_.traversal = {};
        eng.player_.velocity = {};
        eng.player_.crouch_factor = 0;
        yaw_ = r.yaw; rode_ = line.aboard(); since_ = 0.0f; seat_ = -1;
    }
    return true;
}

// The nearest free seat on that side (the other passengers have every second row, left and right in turn).
void CharterSys::take_seat(bool right) {
    float best = 1e9f;
    for (int row = 0; row < 9; ++row) {
        const float z = -3.88f + 0.73f * float(row);
        if (row % 2 == 0 && row / 2 < R::seats && (row / 2 % 2 == 0) == right) continue;
        if (const float d = std::abs(z - seen().aisle); d < best) { best = d; seat_ = 2 * row + int(right); seat_eye_ = glm::vec3(right ? 0.70f : -0.70f, R::deck + 1.10f, z - 0.10f); }
    }
    since_ = 0.0f;
}

void CharterSys::sit(const game::PlayerInput& in, float dt) {
    R& r = seen();
    const float ahead = in.ay + float(in.fwd) - float(in.back), side = in.ax + float(in.right) - float(in.left);
    const bool crouch = in.crawl && !crouch_was_;
    crouch_was_ = in.crawl;
    if (seated()) {
        if (!dozing() && (crouch || (seat_k_ >= 1.0f && std::abs(ahead) > 0.6f))) { seat_ = -1; since_ = 0.0f; }
    } else if (crouch) take_seat(std::sin(eng.player_.yaw - r.yaw) >= 0.0f);
    else if (seat_k_ <= 0.0f) r.walk(ahead, side, eng.player_.yaw, dt);
    eng.player_.crouch_factor = 0.0f;
    eng.player_.velocity = {};
    eng.player_.on_ground = true;
    eng.player_.step_smooth_offset = eng.player_.step_smooth_prev = 0;
}

// HE DOZES OFF: his eyes shut, the flight goes on fast until it begins to come down, he wakes up there - and the day is as much later.
bool CharterSys::can_doze() const {
    const npc::CharterJet& j = line.jet[line.shown];
    return seated() && !dozing() && j.passenger && j.state == npc::CharterJet::Flying && j.left() > 16000.0 && (j.phase == R::Cruise || j.phase == R::Climb) && j.above > 150.0f;
}
float CharterSys::dark_eyes() const { return doze_ <= 0.0f ? 0.0f : doze_ < 2.0f ? R::ease(doze_ / 1.6f) : 1.0f - R::ease((doze_ - 2.0f) / 1.8f); }
void CharterSys::doze(float dt) {
    const int k = line.aboard();
    if (k < 0) { doze_ = 0.0f; return; }
    const npc::CharterJet& j = line.jet[k];
    if (doze_ < 1.8f || doze_ >= 2.0f) { if ((doze_ += dt) > 4.0f) doze_ = 0.0f; doze_ = doze_ >= 1.8f && doze_ < 2.0f ? 1.8f : doze_; return; }
    float slept = 0.0f;
    for (int n = 0; n < 8 && j.state == npc::CharterJet::Flying && j.left() > 11500.0; ++n) { line.step(0.5f); slept += 0.5f; }      // (some four hundred times as fast: a second of dark)
    if (eng.rt_.day_night_enabled) eng.rt_.time_of_day = std::fmod(eng.rt_.time_of_day + slept * 24.0f / (60.0f * std::max(eng.rt_.day_length_minutes, 1.0f)), 24.0f);
    if (slept <= 0.0f) doze_ = 2.0f;
}
bool CharterSys::holds_chart(double x, double z, double m) const { return aboard() || std::hypot(x - double(R::neo.x), z - double(R::neo.z)) < m; }

glm::mat3 CharterSys::cabin_tilt() const {
    const R& r = seen();
    return glm::mat3_cast(r.turn * glm::angleAxis(r.yaw, glm::vec3(0, 1, 0)));      // (upright and looking the way it looks, to how it is)
}
void CharterSys::lean(glm::mat4& view, glm::vec3 eye) const {
    if (!aboard()) return;
    view = view * glm::translate(glm::mat4(1.0f), eye) * glm::mat4(glm::transpose(cabin_tilt())) * glm::translate(glm::mat4(1.0f), -eye);
}

}  // namespace vibe
