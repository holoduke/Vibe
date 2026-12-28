#pragma once
// THE PARTY CENTRE'S PEOPLE AS THEY ARE DRAWN (engine/party_centre.h says who and when; levels/city/code/party_centre.cpp makes their
// views): the clip of assets/character/party_motion.qanim somebody plays and where in it, and what the hands hold - a bowling
// ball on its swing, a cue. Everything follows View::act_t and the club's beat; nothing is remembered here.
#include "engine/party_centre.h"
#include "engine/party_floor.h"
#include "engine/party_hands.h"
#include "npc/npc.h"

#include <glm/gtc/matrix_transform.hpp>

namespace vibe::partyplay {
// View::style of a member of the centre's cast (after the lounge's, engine/solstice.h; posed as Stand)
enum Style : uint8_t { kThrow = 90, kThrowGood, kThrowBad, kWatch, kCheer, kArcade, kPool, kCue, kShake, kTap, kDance, kSway, kDj, kFold, kClasp, kStop, kWave, kServe, kShelf, kWash, kLast = kWash };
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
    case kServe: return { "kimodo_party_bar_tap", -1.0f, -1.0f, 0 };
    case kShelf: case kWash: return { "kimodo_party_arcade_play", -1.0f, -1.0f, 0 };
    case kDance: return { party::kMoves[party::packed_move(v.act_t)].clip, -1.0f, party::packed_share(v.act_t), party::packed_mirror(v.act_t) };      // (engine/party_floor.h pack_move)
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
// the player's own: through his own eyes the ball is held higher and further out - where he sees it - until the arm swings back
inline Hand own_bowler(float t, bool first_person) {
    Hand h = bowler(party::kRelease + t);
    if (first_person) { const glm::vec3 up = (1.0f - party::ease(-1.35f, -0.85f, t)) * glm::vec3(0.02f, 0.24f, -0.14f); h.grip += up; h.ball += up; }
    return h;
}
// ---- behind the bar (model space, his front -z; the counter's top is 1.08 over his feet, its near edge 0.35 before him): the shaker between
// two hands; a glass under the tap, the right hand on its lever; the glass carried out and set down
struct BarNow { glm::vec3 grip[2]{}, fingers[2]{ glm::vec3(0.0f, 0.2f, -1.0f), glm::vec3(0.0f, 0.2f, -1.0f) }, palm[2]{ glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f) }; uint8_t hands = 0; int thing = 0; glm::mat4 M{ 1.0f }; };      // thing: 1 the shaker, 2 a glass
inline BarNow bar(uint8_t style, float t) {
    BarNow b;
    if (style == kShake) {
        const float on = party::ease(0.5f, 1.1f, t) * (1.0f - party::ease(5.9f, 6.5f, t)), w = 6.2831853f * 3.1f * t;
        const glm::vec3 c = glm::mix(glm::vec3(0.04f, 1.22f, -0.36f), glm::vec3(0.13f, 1.40f, -0.31f), on) + on * glm::vec3(0.02f * std::sin(w), 0.035f * std::sin(w + 0.6f), 0.065f * std::sin(w));
        const glm::vec3 up = glm::normalize(glm::mix(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.25f, 0.45f + 0.12f * std::sin(w), -0.86f), on));
        const glm::vec3 x = glm::normalize(glm::cross(up, glm::vec3(0.0f, 0.0f, 1.0f))), z = glm::cross(x, up);
        b.M = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), glm::vec4(c - up * 0.12f, 1.0f));
        b.hands = 3; b.thing = 1; b.grip[0] = c - up * 0.06f + glm::vec3(-0.045f, 0.0f, 0.0f); b.grip[1] = c + up * 0.07f + glm::vec3(0.045f, 0.0f, 0.0f);
    } else if (style == kTap) {
        const float pull = party::ease(0.9f, 1.4f, t) * (1.0f - party::ease(5.4f, 5.9f, t));
        const glm::vec3 g(-0.07f, 1.13f, -0.47f + 0.05f * pull);
        b.hands = 3; b.thing = 2; b.M = glm::translate(glm::mat4(1.0f), g - glm::vec3(0.0f, 0.075f, 0.0f)); b.grip[0] = g + glm::vec3(-0.045f, 0.0f, 0.01f);
        b.grip[1] = glm::vec3(0.07f, 1.52f - 0.03f * pull, -0.51f + 0.10f * pull); b.palm[1] = glm::vec3(-0.6f, -0.2f, -0.7f); b.fingers[1] = glm::vec3(-0.6f, 0.3f, -0.5f);
    } else if (style == kServe) {      // (out over the counter, down, let go, the hand back)
        const float out = party::ease(0.1f, 0.9f, t), back = party::ease(1.5f, 2.2f, t);
        const glm::vec3 g = glm::mix(glm::vec3(0.16f, 1.20f, -0.30f), glm::vec3(0.10f, 1.155f, -0.62f), out);
        b.thing = 2; b.M = glm::translate(glm::mat4(1.0f), g - glm::vec3(0.0f, 0.075f, 0.0f)); b.hands = back < 0.95f ? 2 : 0; b.grip[1] = glm::mix(g + glm::vec3(0.045f, 0.0f, 0.01f), glm::vec3(0.24f, 1.05f, -0.22f), back);
    } else {                           // carried: at the chest
        const glm::vec3 g(0.16f, 1.20f, -0.30f); b.hands = 2; b.thing = 2; b.M = glm::translate(glm::mat4(1.0f), g - glm::vec3(0.0f, 0.075f, 0.0f)); b.grip[1] = g + glm::vec3(0.045f, 0.0f, 0.01f);
    }
    return b;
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
