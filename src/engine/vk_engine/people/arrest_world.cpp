// THE ARREST AS IT IS SEEN (2027-01-01; systems/arrest.h, game/arrest_scene.h). Between the moment an officer has a player (people/wanted_world.cpp's
// arrest clock) and the word BUSTED (people/custody_world.cpp): his hands go up, he turns his back, the nearest officer puts his pistol away, walks
// up behind him and closes the cuffs on him; the others keep theirs on him till then. Who walks where is the host's (wanted_world.cpp asks
// of_unit / of_officer); the player's own body, the camera and the officer's hands are every machine's own. Nobody near on foot: none of it.
// VIBE_NO_ARREST_SCENE=1: the caption at once, as before.
#include "engine/vk_engine/systems/arrest.h"

#include "anim/character_animator.h"
#include "engine/log.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/world_sound.h"
#include "npc/armed.h"
#include "npc/npc.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdlib>

namespace vibe {

namespace as = game::arrest;

namespace {
float turn(float from, float to, float k) { return from + float(std::remainder(to - from, 6.2831853)) * k; }
float flat(glm::vec3 a, glm::vec3 b) { return glm::distance(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)); }
glm::mat4 frame_at(glm::vec3 feet, float yaw) {
    return glm::rotate(glm::translate(glm::mat4(1.0f), feet), -yaw, glm::vec3(0.0f, 1.0f, 0.0f));
}
}  // namespace

bool ArrestSys::begin(uint32_t who, bool mine, glm::vec3 feet, float yaw) {
    static const bool off = std::getenv("VIBE_NO_ARREST_SCENE") != nullptr;      // VIBE_NO_ARREST_SCENE=1: an arrest goes to its caption at once, without the cuffs (as before 2027-01-01, to compare)
    if (off || !eng.npc_) return false;
    Held h; h.who = who; h.mine = mine; h.feet = feet; h.yaw0 = h.yaw1 = yaw;
    float best = 8.0f;
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Person || v.hidden || v.car != npc::kNoCar || !npc::is_police(v.look) || v.act != npc::Act::None || v.pose == npc::Pose::Sit || std::abs(v.pos.y - feet.y) > 1.2f) continue;
        const int unit = eng.npc_->replica() ? -1 : eng.npc_->officer_car(int(i));
        if (!eng.npc_->replica() && unit < 0) continue;      // (only a car's officer can be told where to go)
        if (const float d = flat(v.pos, feet); d < best) { best = d; h.officer = int(i); h.unit = unit; }
    }
    if (h.officer < 0) return false;
    const glm::vec3 from = eng.npc_views_[size_t(h.officer)].pos;
    h.yaw1 = std::atan2(feet.x - from.x, -(feet.z - from.z));
    h.sc.begin();
    if (mine) {
        clicked_[0] = clicked_[1] = false; cut_ = !(eng.tps_ && eng.tps_->on); cam_ = -1;
        // (the first place for the camera that sees him, with room behind it)
        const glm::vec3 chest = feet + glm::vec3(0.0f, 1.3f, 0.0f);
        for (int k = 0; k < 6 && cam_ < 0; ++k)
            for (float t : { 0.0f, 8.0f }) {
                const as::Camera c = as::camera(k, t);
                const float a = h.yaw1 + glm::radians(c.turn);
                const glm::vec3 e = feet + glm::vec3(std::sin(a) * c.dist, c.up, -std::cos(a) * c.dist), on = glm::normalize(e - chest);
                if (e.y < eng.sample_terrain_height(e.x, e.z) + 0.5f || !eng.sys<CustodySys>().sight_clear(chest, e + on * 0.35f, 0.0f) || eng.sys<CustodySys>().car_hides(e, chest)) break;
                if (t > 0.0f) cam_ = k;
            }
    }
    std::erase_if(held, [&](const Held& o) { return o.who == who; });
    held.push_back(h);
    log::infof("[arrest] player %u: officer %d (car %d) %.1f m off puts the cuffs on him%s", who, h.officer, h.unit, double(best), mine ? (cam_ < 0 ? ", seen from the game's own camera" : ", on film") : "");
    return true;
}

bool ArrestSys::tick(float dt) {
    bool done = false;
    for (Held& h : held) {
        float d = -1.0f;
        if (eng.npc_ && h.officer >= 0 && size_t(h.officer) < eng.npc_views_.size()) {
            const npc::View& v = eng.npc_views_[size_t(h.officer)];
            if (!v.hidden && v.kind == npc::Kind::Person && npc::is_police(v.look)) d = flat(v.pos, h.feet); else h.officer = -1;
        }
        if (h.sc.tick(dt, d) && h.mine) done = true;
        if (!h.mine) continue;
        for (int k = 0; k < 2; ++k)
            if (h.sc.cuffed(k) && !clicked_[k]) {
                clicked_[k] = true;
                if (eng.world_sound_) eng.world_sound_->play_at(ClipID::Door6, glm::vec3(body_ * glm::vec4(as::wrist(as::held(k, 1.0f)), 1.0f)), 0.8f, 0.04f, 0.05f);
            }
    }
    // (the others' - the host's list: kept until they have been taken away on their own machines)
    std::erase_if(held, [](const Held& h) { return !h.mine && h.sc.done && h.sc.t > h.sc.there + as::kCuffedS + 3.5f; });
    return done;
}

void ArrestSys::end(uint32_t who) { std::erase_if(held, [&](const Held& h) { return h.who == who; }); }

const ArrestSys::Held* ArrestSys::of_unit(int unit, uint32_t was_after) const {
    for (const Held& h : held) if (unit >= 0 && (h.unit == unit || (h.who == was_after && !h.sc.done))) return &h;
    return nullptr;
}

const ArrestSys::Held* ArrestSys::of_officer(int view, glm::vec3 pos, int unit, bool& contact) const {
    for (const Held& h : held) {
        contact = view == h.officer;
        if (contact || (unit >= 0 && flat(pos, h.feet) < 30.0f)) return &h;
    }
    return nullptr;
}

bool ArrestSys::body_yaw(float& yaw) const {
    const Held* h = mine();
    if (!h) return false;
    yaw = turn(h->yaw0, h->yaw1, h->sc.turned());
    return true;
}

void ArrestSys::player_pose(anim::CharacterAnimationInput& in, const glm::mat4& model) {
    const Held* h = mine();
    if (!h) return;
    body_ = model;
    // (a shoulder's height against the 1.43 m the places are made for)
    if (static const int arm = eng.sys<BodySys>().body_bone("LeftArm"); arm >= 0 && size_t(arm) < in.body_rest.size()) tall_ = std::clamp(in.body_rest[size_t(arm)].y / 1.43f, 0.8f, 1.2f);
    const float up = h->sc.up();
    in.held = anim::HeldItem::None; in.aiming = false; in.first_person = false; in.has_look_at = false; in.fidgets = 0.0f;
    in.gesture = anim::Gesture::None; in.velocity = in.desired_velocity = glm::vec3(0.0f); in.turn_start = 0.25f;
    in.head_look_aim = false; in.head_look_w = 0.6f * h->sc.turned(); in.head_look_yaw = h->sc.since() > 0.0f ? 0.35f * as::ease(h->sc.since()) : 0.0f; in.head_look_pitch = -0.16f * as::ease(h->sc.since());      // (over his shoulder, a little down)
    in.hold_hands = 3; in.hold_halflife = 0.09f; in.hold_exact = false; in.hold_lean = 0.0f;
    for (int k = 0; k < 2; ++k) {
        const float s = k ? 1.0f : -1.0f;
        as::Hand p = as::held(k, h->sc.down(k));
        if (up < 1.0f) {      // (up from his sides, out and before him)
            const glm::vec3 a(0.27f * s, 0.84f, -0.06f), m(0.52f * s, 1.20f, -0.40f);
            p.grip = glm::mix(glm::mix(a, m, up), glm::mix(m, p.grip, up), up);
            p.fingers = glm::normalize(glm::mix(glm::vec3(0.08f * s, -1.0f, -0.12f), p.fingers, as::ease(up * 1.15f)) + glm::vec3(0.0f, 0.0f, -1.2f * up * (1.0f - up)));
            p.palm = glm::normalize(glm::mix(glm::vec3(-s, 0.0f, 0.1f), p.palm, up));
        }
        in.hold_grip[k] = p.grip * tall_; in.hold_fingers[k] = p.fingers; in.hold_palm[k] = p.palm; in.hold_elbow[k] = p.elbow; in.hold_curl[k] = p.curl;
        in.hold_hang[k] = 0.0f; in.hold_tuck[k] = 0.0f; in.hold_point[k] = false; in.hold_grasp[k] = 0;
    }
}

void ArrestSys::officer_pose(const npc::View& v, const glm::mat4& model, anim::CharacterAnimationInput& in) const {
    const Held* h = nullptr;
    for (const Held& o : held) if (o.officer == int(v.id)) h = &o;
    if (!h || h->sc.t < as::kHolsterAt + 0.75f) return;
    const float d = flat(v.pos, h->feet);
    if (d > 1.5f || in.held != anim::HeldItem::None) return;
    const float yaw = turn(h->yaw0, h->yaw1, h->sc.turned());
    const glm::mat4 his = h->mine ? body_ : frame_at(h->feet, yaw);
    const glm::mat4 to = glm::inverse(model) * his;
    const float tall = h->mine ? tall_ : 1.0f;
    in.fidgets = 0.0f; in.gesture = anim::Gesture::None; in.layer_clip = anim::kNoClip; in.has_look_at = true;
    in.look_at = glm::vec3(to * glm::vec4(0.0f, 1.05f * tall, 0.15f, 1.0f)); in.look_weight = 5.0f;
    in.hold_hands = 3; in.hold_halflife = 0.11f; in.hold_exact = false; in.hold_posed = false;
    for (int k = 0; k < 2; ++k) {
        const as::Hand p = as::officer(k, h->sc, d);
        in.hold_grip[k] = glm::vec3(to * glm::vec4(p.grip * glm::vec3(tall, tall, 1.0f), 1.0f));
        in.hold_fingers[k] = glm::normalize(glm::mat3(to) * p.fingers); in.hold_palm[k] = glm::normalize(glm::mat3(to) * p.palm); in.hold_elbow[k] = glm::mat3(to) * p.elbow;
        in.hold_curl[k] = p.curl; in.hold_hang[k] = 0.0f; in.hold_tuck[k] = 0.0f; in.hold_point[k] = false; in.hold_grasp[k] = 0;
    }
}

int ArrestSys::cuffs(glm::mat4 out[2]) const {
    const Held* h = mine();
    if (!h) return 0;
    int n = 0;
    for (int k : { 1, 0 }) {
        if (!h->sc.cuffed(k)) continue;
        // (round the drawn wrist: a third of a hand up the forearm)
        const int hand = eng.sys<BodySys>().body_bone(k ? "RightHand" : "LeftHand"), fore = eng.sys<BodySys>().body_bone(k ? "RightForeArm" : "LeftForeArm");
        if (!eng.body_animator_ || hand < 0 || fore < 0 || size_t(std::max(hand, fore)) >= eng.body_animator_->model().size()) continue;
        const glm::vec3 w(body_ * glm::vec4(glm::vec3(eng.body_animator_->model()[size_t(hand)][3]), 1.0f)), e(body_ * glm::vec4(glm::vec3(eng.body_animator_->model()[size_t(fore)][3]), 1.0f));
        const glm::vec3 y = glm::normalize(w - e), x = glm::normalize(glm::cross(y, glm::vec3(0.31f, 0.17f, 0.93f))), z = glm::cross(x, y);
        out[n++] = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(w - y * 0.022f, 1.0f));
    }
    return n;
}

bool ArrestSys::view(glm::vec3& eye, glm::mat4& view, float& fov) {
    const Held* h = mine();
    if (!h || cam_ < 0) return false;
    const as::Camera c = as::camera(cam_, h->sc.t);
    const float a = h->yaw1 + glm::radians(c.turn), k = cut_ ? 1.0f : as::ease(h->sc.t / 1.3f);
    const glm::vec3 to = h->feet + glm::vec3(std::sin(a) * c.dist, c.up, -std::cos(a) * c.dist), at = h->feet + glm::vec3(0.0f, 1.22f, 0.0f) - 0.25f * glm::vec3(std::sin(h->yaw1), 0.0f, -std::cos(h->yaw1)) * k;
    // (from the game's own camera: round him, not through him)
    const glm::vec3 from = eye - at, aim = to - at;
    const float ra = glm::length(from), rb = glm::length(aim), ya = std::atan2(from.x, -from.z), yb = std::atan2(aim.x, -aim.z);
    const float y = turn(ya, yb, k), r = glm::mix(std::max(ra, 0.1f), rb, k), p = glm::mix(std::asin(std::clamp(from.y / std::max(ra, 0.1f), -1.0f, 1.0f)), std::asin(aim.y / rb), k);
    const glm::vec3 was = -glm::vec3(view[0][2], view[1][2], view[2][2]);
    eye = at + r * glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
    const glm::vec3 look = glm::normalize(glm::mix(was, glm::normalize(at - eye), cut_ ? 1.0f : as::ease(h->sc.t / 0.9f)) + glm::vec3(1e-5f));
    const glm::dvec3 e(eye);
    view = glm::mat4(glm::lookAt(e, e + glm::dvec3(look), glm::dvec3(0.0, 1.0, 0.0)));
    fov = glm::mix(fov, 40.0f, k);
    return true;
}

} // namespace vibe
