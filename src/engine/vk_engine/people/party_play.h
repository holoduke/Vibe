#pragma once
// THE PARTY CENTRE'S PEOPLE AS THEY ARE DRAWN (engine/party_centre.h says who and when; places/party_centre.cpp makes their
// views): the clip of assets/character/party_motion.qanim somebody plays and where in it, and what the hands hold - a bowling
// ball on its swing, a cue. Everything follows View::act_t and the club's beat; nothing is remembered here.
#include "engine/party_centre.h"
#include "npc/npc.h"

#include <glm/gtc/matrix_transform.hpp>

namespace vibe::partyplay {
// View::style of a member of the centre's cast (after the lounge's, engine/solstice.h; posed as Stand)
enum Style : uint8_t { kThrow = 90, kThrowGood, kThrowBad, kWatch, kCheer, kArcade, kPool, kCue, kShake, kTap, kDance, kSway, kDj, kFold, kClasp, kStop, kWave, kLast = kWave };
inline bool at_it(const npc::View& v) {
    return v.kind == npc::Kind::Person && v.id >= npc::kMaxViews && v.style >= kThrow && v.style <= kLast && v.pose == npc::Pose::Stand &&
           v.act == npc::Act::None && npc::mood_of(v.mood) == npc::Mood::Calm;
}
constexpr float kClipRelease = 1.30f;        // (in the throw's clip the body is lowest here: the ball leaves then)
constexpr float kThrowEnds = party::kRelease + 3.25f;
struct Clip { const char* name = nullptr; float t = -1.0f, share = -1.0f; int mirror = -1; };      // t: seconds into it, share: 0..1 of it (neither: its own clock); mirror 0 / 1 (-1: the person's own)
inline Clip clip(const npc::View& v, double beats) {
    switch (v.style) {
    case kThrow: case kThrowGood: case kThrowBad:
        if (v.act_t < kThrowEnds) return { "kimodo_party_bowl_throw_b", std::max(0.02f, v.act_t - party::kRelease + kClipRelease), -1.0f, 1 };
        if (v.style == kThrow || v.act_t > kThrowEnds + 4.0f) return { "kimodo_party_bowl_watch" };
        if (v.style == kThrowBad) return { "kimodo_party_bowl_miss_a", v.act_t - kThrowEnds, -1.0f, 0 };
        return { v.id % 2 ? "kimodo_party_bowl_cheer_a" : "kimodo_party_bowl_cheer_b", v.act_t - kThrowEnds, -1.0f, 0 };
    case kWatch: return { "kimodo_party_bowl_watch" };
    case kCheer: return { v.id % 2 ? "kimodo_party_bowl_cheer_b" : "kimodo_party_bowl_cheer_a", v.act_t, -1.0f, 0 };
    case kArcade: return { "kimodo_party_arcade_play", -1.0f, -1.0f, 0 };
    case kPool: return { "kimodo_party_pool_shot", v.act_t, -1.0f, 0 };
    case kCue: return { "kimodo_party_bowl_watch" };
    case kShake: return { "kimodo_party_bar_shake", -1.0f, -1.0f, 0 };
    case kTap: return { "kimodo_party_bar_tap", -1.0f, -1.0f, 0 };
    case kDance: { const auto d = party::dance(v.id, beats); return { party::kDances[d.clip].clip, -1.0f, d.share }; }
    case kSway: return { "kimodo_party_club_sway", -1.0f, float(beats / 8.0 + double(party::hash01(v.id, 71u)) - std::floor(beats / 8.0 + double(party::hash01(v.id, 71u)))) };
    case kDj: return { long(beats / 64.0) % 2 ? "kimodo_party_dj_mix_b" : "kimodo_party_dj_mix_a", -1.0f, -1.0f, 0 };
    case kFold: return { "kimodo_party_door_fold" };
    case kClasp: return { "kimodo_party_door_clasp" };
    case kStop: return { "kimodo_party_door_stop", v.act_t, -1.0f, 0 };
    case kWave: return { "kimodo_party_door_wave", v.act_t, -1.0f, 0 };
    default: return {};
    }
}

inline glm::mat4 stands(const npc::View& v) { return glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)); }
// ---- the bowler's right hand (model space): where the palm is, how it lies, and the ball in it
struct Hand { glm::vec3 grip{ 0.0f }, fingers{ 0.0f, 0.0f, -1.0f }, palm{ 0.0f, 1.0f, 0.0f }, ball{ 0.0f }; float weight = 0.0f; bool both = false; };
inline Hand bowler(float act_t) {
    const float t = act_t - party::kRelease;
    const party::Swing s = party::swing(t);
    Hand h; h.grip = s.hand; h.weight = s.weight; h.both = s.both;
    const float down = party::ease(-1.2f, -0.8f, t) * (1.0f - party::ease(0.15f, 0.5f, t));      // (at the chest it lies on the palm; on the swing the arm hangs, the palm ahead)
    h.fingers = glm::normalize(glm::mix(glm::vec3(-0.35f, 0.05f, -1.0f), glm::vec3(0.0f, -1.0f, -0.15f), down));
    h.palm = glm::normalize(glm::mix(glm::vec3(0.0f, 1.0f, 0.10f), glm::vec3(0.0f, 0.12f, -1.0f), down));
    h.ball = h.grip + h.palm * (party::kBallR + 0.012f);
    return h;
}
// ---- the cue (model space): a shot over the table's edge, or upright beside who waits
struct CueNow { glm::mat4 M{ 1.0f }; glm::vec3 hand[2]{}; uint8_t hands = 0; };
inline CueNow cue(const npc::View& v, float top) {      // top: the cloth's height over his feet
    CueNow c;
    if (v.style == kCue) {
        c.hands = 2; c.hand[1] = glm::vec3(0.29f, 1.12f, -0.22f);
        c.M = glm::translate(glm::mat4(1.0f), glm::vec3(0.29f, 0.02f, -0.24f));
        return c;
    }
    const float t = std::fmod(v.act_t, 5.967f);
    const float feel = 0.05f * std::sin(t * 5.2f) * party::ease(0.4f, 0.9f, t) * (1.0f - party::ease(2.6f, 2.8f, t));      // (three easy strokes, then the shot)
    const float shot = 0.17f * (-0.7f * party::ease(2.7f, 3.3f, t) * (1.0f - party::ease(3.42f, 3.52f, t)) + party::ease(3.42f, 3.52f, t) * (1.0f - party::ease(4.3f, 5.2f, t)));
    const glm::vec3 bridge(-0.05f, top + 0.075f, -0.70f), butt(0.21f, top + 0.21f, 0.04f);
    const glm::vec3 way = glm::normalize(bridge - butt);
    c.hands = 3; c.hand[0] = bridge - glm::vec3(0.0f, 0.03f, 0.0f); c.hand[1] = butt + way * (feel + shot);
    const glm::vec3 x = glm::normalize(glm::cross(way, glm::vec3(0.0f, 1.0f, 0.0f)));
    c.M = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(way, 0.0f), glm::vec4(glm::cross(x, way), 0.0f), glm::vec4(c.hand[1] - way * 0.32f, 1.0f));      // (its +y runs to the tip)
    return c;
}
}  // namespace vibe::partyplay
