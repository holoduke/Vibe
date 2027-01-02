// The people and cars that live at the service station and on the coast highway.
//
// What they do is the NPC engine's business (src/npc: no drawing, no physics, no network in
// it). This file gives it its site and its road, steps it, and shows what it says:
//   * people as the soldiers other players are - the same animator, skinned mesh and draw
//     (multiplayer.cpp mp_pose_avatars is the pattern) - walking, standing, or sitting with the
//     animator's seat pose. The frame reserves space for these NPCs alongside a full player roster.
//   * cars as cars without physics (jeep.cpp npc_cars_place: a body matrix and rolling wheels,
//     as another machine's car is shown).
#include "game/showcase.h"
#include "npc/walking_pair.h"
#include "game/body_hit.h"
#include "engine/vk_engine/people/cast_lineup.h"
#include "engine/vk_engine/people/phone_prop.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/stances.h"
#include "npc/stand_pick.h"
#include "engine/vk_engine/systems/sound_env.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/hold_on.h"
#include "engine/vk_engine/systems/arrest.h"
#include "engine/vk_engine/systems/seat_back.h"
#include "engine/vk_engine/systems/through_traffic.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/combat.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/town_work.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/limbs.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/beach.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/systems/doors.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/yachts.h"
#include "engine/race_seat.h"
#include "engine/vk_engine/state/airfield.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/net/net.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/state/npc_dying.h"
#include "engine/vk_engine/state/pose_job.h"
#include "anim/fall_reaction.h"
#include "anim/vehicle_impact.h"
#include "anim/character_animator.h"
#include "anim/stagger.h"
#include "anim/hit_takes.h"
#include "anim/ambient_gesture.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/highway.h"
#include "engine/lying_pose.h"
#include "engine/platform_carry.h"
#include "engine/vk_engine/state/car_entry.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/airfield.h"
#include "engine/bus_line.h"
#include "engine/gate_sites.h"
#include "engine/quarry.h"
#include "engine/works_depot.h"
#include "engine/power_station.h"
namespace vibe { extern thread_local const glm::mat4* t_lying_log; }      // (VIBE_LOG_LYING: player_body.cpp)
#include "engine/world_places.h"
#include "engine/place_package.h"
#include "engine/place_fetch.h"
#include "engine/resource.h"
#include "engine/level_swap.h"
#include "engine/spotting.h"
#include "engine/vk_engine/people/gallery_pose.h"
#include "engine/vk_engine/people/eye_contact.h"
#include "engine/vk_engine/people/dogs.h"
#include "engine/vk_engine/people/fishing_kit.h"
#include "engine/vk_engine/people/beach_play.h"      // (friends on the beach: their clips, the ball, the disc)
#include "engine/vk_engine/people/tennis_pose.h"
#include "engine/vk_engine/people/bowler_pose.h"
#include "anim/cup_grip.h"
#include "engine/vk_engine/people/party_play.h"      // (the party centre's guests and staff: their clips, the bowler's hand, the cue)
#include "engine/vk_engine/people/cat_draw.h"
#include "engine/mall_park.h"
#include "engine/place_marks.h"
#include "engine/residential.h"
#include "engine/beach.h"
#include "npc/beach_cars.h"
#include "engine/vk_engine/state/environment.h"
#include "engine/net/net_anim.h"
#include "engine/terrain.h"
#include "engine/log.h"
#include "engine/cpu_prof.h"
#include "engine/frame_jobs.h"
#include "engine/fn_part.h"      // (npc_pose is cut into parts: it was 250 s of the optimiser as one function)
#include "anim/anim_lod.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine/state/sway.h"
#include "engine/vk_engine/state/car_horn.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "npc/crash_sites.h"
#include "engine/sway.h"
#include "engine/vk_engine/state/car_damage.h"     // (THE CROWD: a crash heard - CarDamageState::crash_seq)
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/vk_engine/people/npc_reaction.h"
#include "engine/loop_time.h"
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include "npc/cover_stance.h"
#include "npc/npc.h"
#include "engine/town_voice.h"
#include "engine/tower.h"
#include "engine/vk_engine/state/works.h"
#include "npc/pastime.h"
#include "npc/stand_life.h"
#include "npc/work_life.h"
#include "npc/walk_ways.h"
#include "npc/seat_life.h"
#include "npc/armed.h"
#include "npc/cost.h"
#include "npc/brain.h"
#include "npc/road_table.h"
#include "engine/npc_feet.h"
#include "npc/hit_physics.h"
#include "npc/still_hold.h"                          // (a step that is none)
#include "engine/vk_engine/ground_close.h"
#include "engine/vk_engine/npc_anim_log.h"
#include "engine/vk_engine/npc_walk_trace.h"
#include "engine/vk_engine/people/limb_world.h"
#include "engine/vk_engine/people/odd_moves.h"
#include "engine/vk_engine/people/talk_arms_log.h"
#include "engine/talk_calm.h"
#include "anim/limb_guard.h"
#include "anim/pistol_hold.h"
#include "engine/held_muzzle.h"
#include "engine/npc_future.h"                         // (the NPC bodies' way ahead: THE WAY AHEAD FOR THE BODY)

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

#include "engine/vk_engine/state/beach_party.h"      // (the beach bar's evening: the beat its dancers follow)
#include "engine/solstice.h"
#include "engine/vk_engine/state/medic.h"
#include "engine/bar_crowd.h"                         // (the bar's crowd: dance clips on the beat, groups that talk)
#include "engine/vk_engine/state/talk.h"              // (the person talked to: people/talk.cpp)
#include "engine/trails.h"
#include "engine/camps.h"
#include "npc/face_life.h"                            // (resting faces, moments, chats)
#include "npc/hand_habits.h"                          // (what people do with both hands)
#include "engine/beach_dress.h"                       // (a beach guest's clothes on the way home)

namespace vibe {

void police_station_setup(npc::World& w);      // (people/custody_world.cpp)

static npc::gallery::Session gallery_session;
static glm::vec3 gallery_origin{};
static street_cats::Colony street_colony;
static street_cats::Renderer street_cat_renderer;
void destroy_street_cats(VmaAllocator allocator) {
    street_cat_renderer.destroy(allocator);
    street_colony={};
}
static float g_npc_hours = 12.0f;                     // (the hour the NPC world was told last: npc_tick)
// (DRESSED FOR THE WAY HOME, npc_pose: each beach day guest's state by view number, and the look byte it is for - -1 none)
static beachdress::State g_bd_state[npc::kMaxViews];
static int16_t g_bd_look[npc::kMaxViews];
[[maybe_unused]] static const bool g_bd_init = [] { std::fill(std::begin(g_bd_look), std::end(g_bd_look), int16_t(-1)); return true; }();

bool wanted_npc_aim(int view, glm::vec3& at);      // (people/wanted_world.cpp: an armed person who fires aims there)
float wanted_npc_reload(int view);                 // (... seconds left of an officer's reload, 0: none - the host's)


void road_fit_log(const std::vector<npc::View>& views);      // (medic_world.cpp: VIBE_LOG_ROADFIT)
void views_overlap_check(const std::vector<npc::View>& views, glm::vec3 eye);      // (vehicle_space_world.cpp: VIBE_LOG_OVERLAP_DRAWN)

// THE FACES (2026-11-29, the owner: "fix faces as well. we need at least 20 emotions"). A face had
// a blink, eyes that look and a jaw that drops when hit. Now it has an expression: one of the
// 22 below, chosen every several seconds by what its owner is doing, eased from the last. An
// expression is eight numbers: five shape the mouth, the cheeks and the brows' inner ends in
// the vertex shader (cube_skin.vert: the head's rest pose reshaped round landmarks every face
// shares), three go to the face's bones (jaw, brows, lids: CharacterAnimationInput face_*).
//   smile (-1 mouth corners down .. 1 up), wide (-1 pursed .. 1 stretched), furrow (-1 the inner
//   brows up: worry .. 1 down and together: anger), cheek (0 .. 1 raised), nose (0 .. 1 wrinkled,
//   the upper lip lifted), jaw (radians open), brow (-1 .. 1 raised), lid (-1 wide .. 1 nearly shut)
// VIBE_NPC_FACE=<n>[,<step>[,<frames each>]]: everybody wears expression n (to look at them); with a step n + step x his number: they side by
// side; with frames four further every so many.
namespace {
struct Emotion { const char* name; float smile, wide, furrow, cheek, nose, jaw, brow, lid; };
constexpr Emotion kEmotions[] = {
    { "neutral",     0.00f,  0.00f,  0.00f, 0.0f, 0.0f, 0.00f,  0.0f,  0.00f },
    { "content",     0.28f,  0.05f,  0.00f, 0.2f, 0.0f, 0.00f,  0.1f,  0.05f },
    { "happy",       0.65f,  0.20f,  0.00f, 0.6f, 0.0f, 0.02f,  0.2f,  0.18f },
    { "laughing",    0.92f,  0.28f,  0.00f, 0.85f, 0.10f, 0.155f, 0.15f, 0.20f },
    { "amused",      0.42f,  0.00f,  0.00f, 0.3f, 0.0f, 0.00f,  0.4f,  0.10f },
    { "sad",        -0.65f, -0.10f, -0.80f, 0.0f, 0.0f, 0.00f,  0.0f,  0.25f },
    { "grieving",   -1.00f,  0.10f, -1.00f, 0.4f, 0.1f, 0.08f,  0.0f,  0.45f },
    { "angry",      -0.35f, -0.15f,  1.00f, 0.1f, 0.4f, 0.00f, -0.5f,  0.28f },
    { "furious",    -0.20f,  0.35f,  1.00f, 0.3f, 1.0f, 0.18f, -0.7f,  0.12f },
    { "surprised",   0.00f, -0.10f, -0.20f, 0.0f, 0.0f, 0.20f,  1.0f, -1.00f },
    { "afraid",     -0.30f,  0.55f, -0.70f, 0.0f, 0.0f, 0.10f,  0.8f, -1.00f },
    { "disgusted",  -0.45f, -0.05f,  0.50f, 0.3f, 1.0f, 0.02f, -0.3f,  0.32f },
    { "scornful",    0.26f, -0.05f,  0.12f, 0.15f, 0.20f, 0.00f, 0.20f, 0.30f },      // (one corner of the mouth drawn in and up: face_person.h `one`)
    { "bored",      -0.15f,  0.00f,  0.00f, 0.0f, 0.0f, 0.00f, -0.2f,  0.48f },
    { "tired",      -0.10f,  0.00f, -0.20f, 0.0f, 0.0f, 0.04f, -0.3f,  0.68f },
    { "focused",    -0.05f, -0.15f,  0.45f, 0.0f, 0.0f, 0.00f, -0.2f,  0.20f },
    { "worried",    -0.28f,  0.00f, -0.75f, 0.0f, 0.0f, 0.00f,  0.3f,  0.00f },
    { "in pain",    -0.30f,  0.55f,  0.85f, 0.9f, 0.6f, 0.10f, -0.4f,  0.80f },
    { "suspicious", -0.10f, -0.10f,  0.50f, 0.2f, 0.1f, 0.00f, -0.3f,  0.50f },
    { "proud",       0.30f,  0.00f,  0.00f, 0.1f, 0.0f, 0.00f,  0.3f,  0.12f },
    { "pensive",    -0.05f, -0.55f,  0.20f, 0.0f, 0.0f, 0.00f,  0.1f,  0.10f },
    { "shouting",   -0.10f,  0.35f,  0.60f, 0.2f, 0.3f, 0.36f, -0.2f,  0.00f },
};
constexpr int kEmotionN = int(sizeof(kEmotions) / sizeof(kEmotions[0]));
enum { kENeutral, kEContent, kEHappy, kELaughing, kEAmused, kESad, kEGrieving, kEAngry, kEFurious, kESurprised, kEAfraid, kEDisgusted,
       kEScornful, kEBored, kETired, kEFocused, kEWorried, kEPain, kESuspicious, kEProud, kEPensive, kEShouting };

// Which expression somebody wears now: by what they are doing, a new one every 5 - 11 s (each at
// moments of their own).
int npc_emotion(const npc::View& v, uint32_t id, double now, bool player_close, uint32_t moment) {
    static const int kForce = std::getenv("VIBE_NPC_FACE") ? std::atoi(std::getenv("VIBE_NPC_FACE")) : -1;      // (above)
    static const int kStep = kForce >= 0 && std::strchr(std::getenv("VIBE_NPC_FACE"), ',') ? std::atoi(std::strchr(std::getenv("VIBE_NPC_FACE"), ',') + 1) : 0;
    static const int kEach = kStep && std::strchr(std::strchr(std::getenv("VIBE_NPC_FACE"), ',') + 1, ',') ? std::atoi(std::strrchr(std::getenv("VIBE_NPC_FACE"), ',') + 1) : 0;
    if (kForce >= 0) return int((uint32_t(kForce) + uint32_t(kStep) * (id % 4u) + (kEach > 0 ? 4u * (uint32_t(now * 60.0 + 0.5) / uint32_t(kEach)) : 0u)) % uint32_t(kEmotionN));
    const double period = 5.0 + double(id % 7u);
    const uint32_t slot = npc::mood_of(v.mood) == npc::Mood::Calm ? moment : uint32_t((now + double(id) * 2.3) / period);      // (calm: npc/face_life.h's moments)
    uint32_t h = (slot * 2654435761u) ^ (id * 2246822519u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    auto pick = [&](std::initializer_list<int> l) { return *(l.begin() + (h >> 8) % uint32_t(l.size())); };
    const npc::Dress dress = npc::Dress((v.look >> 4) & 7u);
    if (v.act == npc::Act::CarExit || v.act == npc::Act::CarEnter) return kEFocused;
    // (THE CROWD: frightened faces - running, hiding, startled; round a body, shocked)
    if (v.kind == npc::Kind::Person && npc::armed::gun_in_hands(v.item)) return pick({ kEFocused, kESuspicious, kEFocused });      // (a gun in the hands: at work - an officer smiled over his sights, 2026-12-13)
    switch (npc::mood_of(v.mood)) {
    case npc::Mood::Flee: return pick({ kEShouting, kEWorried, kEPain, kESurprised });
    case npc::Mood::Hide: return pick({ kEWorried, kEPain, kEWorried });
    case npc::Mood::Alert: return pick({ kESurprised, kEWorried, kESuspicious });
    case npc::Mood::Gather: return pick({ kEWorried, kESurprised, kEPensive, kEDisgusted, kEWorried });
    default: break;
    }
    if (beachplay::at_it(v)) {
        if (v.pose == npc::Pose::Stand) return pick({ kEFocused, kEHappy, kEFocused, kEShouting, kEContent });
        if (v.style == npc::beachlife::kSplash) return pick({ kELaughing, kEHappy, kELaughing, kESurprised });
        if (v.style == npc::beachlife::kRing) return pick({ kEContent, kEHappy, kELaughing, kEAmused, kENeutral, kEHappy, kESurprised });
        return pick({ kEContent, kEFocused, kEHappy, kEAmused });
    }
    if (partyplay::at_it(v)) {      // (the party centre: a good evening - and the DJ at his desk)
        if (v.style == partyplay::kDance) return pick({ kEHappy, kELaughing, kEHappy, kEAmused, kEContent, kELaughing, kEProud, kEHappy });
        if (v.style == partyplay::kDj) return pick({ kEContent, kEFocused, kEHappy, kEAmused });
        if (v.style == partyplay::kSway || v.style == partyplay::kCheer) return pick({ kEHappy, kELaughing, kEContent });
    }
    if (v.pose == npc::Pose::Run) return pick({ kEFocused, kETired, kEFocused, kEPain });      // (at part strength, for a moment: face_life.h)
    if (v.pose == npc::Pose::Drive) return pick({ kENeutral, kEFocused, kEBored, kEContent });
    if (v.pose == npc::Pose::Sit && (v.style == 1 || v.style == 2 || v.style == 3)) return pick({ kEContent, kEHappy, kEAmused, kEContent, kEPensive, kEHappy });
    if (v.pose == npc::Pose::Sit && (v.style == 5 || v.style == 6)) return pick({ kEContent, kEContent, kEPensive, kEHappy, kETired });      // (in the sun)
    if (v.pose == npc::Pose::Sit && v.style == 4) return pick({ kEFocused, kEFocused, kENeutral, kEBored, kETired, kEPensive, kEWorried });
    if (v.pose == npc::Pose::Sit) return pick({ kENeutral, kEBored, kETired, kEPensive, kEContent });
    if (v.pose == npc::Pose::Work) return pick({ kEFocused, kEFocused, kENeutral, kEDisgusted, kETired });
    if (v.pose == npc::Pose::Stand && v.style == 6) return pick({ kEContent, kEHappy, kEAmused, kEProud, kESurprised, kEPensive, kEContent });
    if (v.pose == npc::Pose::Stand && v.style == 5) return pick({ kEFocused, kEShouting, kEProud, kEAngry });
    if (v.pose == npc::Pose::Stand && v.style == 13) return pick({ kEHappy, kELaughing, kEContent, kEHappy, kEAmused, kEProud });      // (dancing at the beach bar)
    if (v.pose == npc::Pose::Stand && v.style == 8) return pick({ kEFocused, kEPain, kETired });               // (the drill squad)
    if (dress == npc::Dress::Soldier) return player_close ? pick({ kESuspicious, kENeutral, kEFocused }) : pick({ kENeutral, kEBored, kEFocused, kESuspicious });
    if (player_close) return pick({ kEContent, kEContent, kEAmused, kEPensive, kEHappy });
    if (v.pose == npc::Pose::Walk) return pick({ kEContent, kEPensive, kEBored, kEContent, kEFocused });
    return pick({ kEContent, kEBored, kEPensive, kEContent });
}

// Eases an avatar's face toward an expression and packs the mouth's part for the shader: four
// values of 6 bits (smile, wide, furrow as -1 .. 1; cheek and nose as 3 bits each), plus 1.
inline float face_pack_of(float smile, float wide, float furrow, float cheek, float nose) {
    auto s6 = [](float x) { return float(int(std::clamp(x * 0.5f + 0.5f, 0.0f, 1.0f) * 63.0f + 0.5f)); };
    auto u3 = [](float x) { return float(int(std::clamp(x, 0.0f, 1.0f) * 7.0f + 0.5f)); };
    return 1.0f + s6(smile) + 64.0f * s6(wide) + 4096.0f * s6(furrow) + 262144.0f * (u3(cheek) + 8.0f * u3(nose));
}
// ... and with whom he chats (npc/face_life.h): the calm one nearest to him who has nobody nearer himself; -1: nobody. Looked for four times a second.
int chat_mate(const std::vector<npc::View>& views, size_t me, uint64_t frame) {
    static int16_t mate[npc::kMaxViews]; static uint32_t seen[npc::kMaxViews];
    if (me >= size_t(npc::kMaxViews)) return -1;
    const auto fits = [&](const npc::View& o) {
        return o.kind == npc::Kind::Person && !o.hidden && o.act == npc::Act::None && npc::mood_of(o.mood) == npc::Mood::Calm &&
               (o.pose == npc::Pose::Sit || o.pose == npc::Pose::Stand || o.pose == npc::Pose::Work);
    };
    const uint32_t tick = uint32_t(frame / 15u) + 1u;
    if (seen[me] != tick) {
        const auto nearest = [&](size_t i) {
            int best = -1; float bd = 2.5f * 2.5f;
            for (size_t k = 0; k < views.size(); ++k) {
                if (k == i || !fits(views[k])) continue;
                const glm::vec3 d = views[k].pos - views[i].pos; const float d2 = glm::dot(d, d);
                if (d2 < bd && std::abs(d.y) < 1.0f) { bd = d2; best = int(k); }
            }
            return best;
        };
        seen[me] = tick; mate[me] = -1;
        if (fits(views[me])) if (const int o = nearest(me); o >= 0 && nearest(size_t(o)) == int(me)) mate[me] = int16_t(o);
    }
    return size_t(std::max<int>(mate[me], 0)) < views.size() ? mate[me] : -1;
}
// Is the one who sits here in a bus (a row stands right before his knees)? Looked for four times a second.
bool on_bus(const std::vector<npc::View>& views, size_t me, uint64_t frame) {
    static uint8_t is[npc::kMaxViews]; static uint32_t seen[npc::kMaxViews];
    if (me >= size_t(npc::kMaxViews)) return false;
    const uint32_t tick = uint32_t(frame / 15u) + 1u;
    if (seen[me] != tick) {
        seen[me] = tick; is[me] = 0;
        for (const npc::View& c : views) {
            if (c.kind != npc::Kind::Car || !(c.style & npc::kCarBus) || c.hidden) continue;
            const glm::vec3 d = views[me].pos - c.pos; const float s = std::sin(c.yaw), k = std::cos(c.yaw);
            if (std::abs(d.y) < 3.0f && std::abs(d.x * k + d.z * s) < 1.5f && std::abs(d.x * s - d.z * k) < 8.0f) { is[me] = 1; break; }
        }
    }
    return is[me] != 0;
}
template <class Av> void face_toward(Av& a, const Emotion& e, float dt, bool speaks = false) {
    const float want[8] = { e.smile, e.wide, e.furrow, e.cheek, e.nose, e.jaw, e.brow, e.lid };
    const float k = 1.0f - std::exp(-dt / 0.28f);
    const float quick = speaks ? 1.0f - std::exp(-dt / 0.045f) : k;      // (syllables: the jaw and the lips)
    for (int i = 0; i < 8; ++i) a.face[i] += (want[i] - a.face[i]) * (i == 1 || i == 5 ? quick : k);
    a.face_pack = face_pack_of(a.face[0], a.face[1], a.face[2], a.face[3], a.face[4]);
}
// (the talk's moods are named by game/dialog.h kMoods, in this table's order)
static_assert(kEmotionN == game::dialog::kMoodN, "game/dialog.h kMoods follows kEmotions");
}


}
#include "engine/island_traffic.h"
namespace vibe {

namespace {
constexpr int   kNpcBodies = 128;          // room for the nearest NPC bodies posed and drawn: everybody in the party centre's cellar (112; 2026-12-23, the owner: "draw distance of people in the club is not long enough") ...
constexpr size_t kNpcBodiesOut = 128;      // ... and how many of them anywhere but in the party centre (2027-01-02, the owner: "we need many people and still high fps": it was 40 - a busy square lost everybody past the nearest 40)
constexpr float kNpcBodyReach = 260.0f;    // metres from the eye (150 until 2027-01-02; who is under kNpcLeastPx tall is not drawn whatever the distance)
constexpr float kNpcLeastPx = 5.0f;        // pixels: how small on the screen somebody is still shown. It was 14 - a hundred metres off at full HD -: people far down a street came and went before one's eyes
constexpr float kNpcSpeckPx = 14.0f;       // ... and under this he is posed one frame in four
constexpr float kNpcCarBodyReach = 90.0f; // ... for those who sit in a car
}

// WHAT THEY CARRY (npc.h Item; docs/ARCHITECTURE.md "What people carry"). The NPC engine says what
// somebody has in the hands and what it has set down where it is, and when it sets a thing down
// or takes it up (acts PutDown / PickUp, at View::aim). Here: the things themselves - small meshes
// put together from the box and the cylinder - and how each is held. A HOLD is the item's frame in
// the body's model space (from the chest, last frame's) and, for each hand that holds it, the
// grip: the middle of the palm, the way the fingers point, the way the palm faces - which the
// animator's hold layer (anim/hold_layer.cpp) takes the arm to, last of everything. So the arm
// swing of a walk, a clip's arms, the seat pose keep the hand that is free; the other is on the
// cup, the box, the bag. What the hand does WITH it is moved here: the cup to the mouth now and
// then, the board and the tablet up to be read (and the head looks at them), the box down on
// the table and up again.
namespace carry {

struct Piece { int mesh; glm::vec3 at, size, color; float glow; };      // mesh: 0 the box, 1 the cylinder (size: radius, half height, radius)
struct Thing { const Piece* p; int n; };
constexpr Piece kBox[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.40f, 0.28f, 0.30f }, { 0.36f, 0.24f, 0.12f }, 0.0f },
                           { 0, { 0.0f, 0.141f, 0.0f }, { 0.06f, 0.004f, 0.302f }, { 0.55f, 0.48f, 0.34f }, 0.0f } };
constexpr Piece kClipboard[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.23f, 0.32f, 0.006f }, { 0.30f, 0.20f, 0.11f }, 0.0f },
                                 { 0, { 0.0f, -0.012f, 0.004f }, { 0.21f, 0.27f, 0.002f }, { 0.80f, 0.80f, 0.78f }, 0.0f },
                                 { 0, { 0.0f, 0.14f, 0.007f }, { 0.09f, 0.03f, 0.008f }, { 0.55f, 0.56f, 0.58f }, 0.0f } };
constexpr Piece kCup[] = { { 1, { 0.0f, 0.0f, 0.0f }, { 0.040f, 0.055f, 0.040f }, { 0.75f, 0.72f, 0.66f }, 0.0f },
                           { 1, { 0.0f, -0.005f, 0.0f }, { 0.042f, 0.022f, 0.042f }, { 0.30f, 0.17f, 0.08f }, 0.0f },
                           { 1, { 0.0f, 0.058f, 0.0f }, { 0.043f, 0.005f, 0.043f }, { 0.05f, 0.05f, 0.05f }, 0.0f } };
constexpr Piece kBag[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.30f, 0.34f, 0.13f }, { 0.48f, 0.36f, 0.22f }, 0.0f },
                           { 0, { -0.06f, 0.21f, 0.0f }, { 0.012f, 0.10f, 0.012f }, { 0.40f, 0.30f, 0.18f }, 0.0f },
                           { 0, { 0.06f, 0.21f, 0.0f }, { 0.012f, 0.10f, 0.012f }, { 0.40f, 0.30f, 0.18f }, 0.0f },
                           { 0, { 0.0f, 0.255f, 0.0f }, { 0.13f, 0.012f, 0.012f }, { 0.40f, 0.30f, 0.18f }, 0.0f } };
constexpr Piece kToolbox[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.20f, 0.20f, 0.46f }, { 0.55f, 0.05f, 0.03f }, 0.0f },
                               { 0, { 0.0f, 0.103f, 0.0f }, { 0.205f, 0.01f, 0.465f }, { 0.08f, 0.08f, 0.08f }, 0.0f },
                               { 0, { 0.0f, 0.17f, -0.10f }, { 0.02f, 0.13f, 0.02f }, { 0.06f, 0.06f, 0.06f }, 0.0f },
                               { 0, { 0.0f, 0.17f, 0.10f }, { 0.02f, 0.13f, 0.02f }, { 0.06f, 0.06f, 0.06f }, 0.0f },
                               { 0, { 0.0f, 0.23f, 0.0f }, { 0.03f, 0.025f, 0.22f }, { 0.06f, 0.06f, 0.06f }, 0.0f } };
constexpr Piece kPhone[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.074f, 0.154f, 0.009f }, { 0.02f, 0.02f, 0.022f }, 0.0f },
                             { 0, { 0.0f, 0.0f, 0.0047f }, { 0.068f, 0.146f, 0.001f }, { 0.10f, 0.14f, 0.20f }, 0.35f } };
// (what goes with a pastime - npc/pastime.h; the renderer's own numbers, never on the wire: npc::Item ends at 12)
constexpr uint8_t kCigaretteItem = 13, kPhoneAtEar = 14, kPhoneCamera = 15;
constexpr Piece kCigarette[] = { { 1, { 0.0f, 0.0f, 0.0f }, { 0.0040f, 0.027f, 0.0040f }, { 0.86f, 0.85f, 0.82f }, 0.0f },
                                 { 1, { 0.0f, -0.036f, 0.0f }, { 0.0041f, 0.011f, 0.0041f }, { 0.62f, 0.36f, 0.15f }, 0.0f },
                                 { 1, { 0.0f, 0.0295f, 0.0f }, { 0.0042f, 0.0032f, 0.0042f }, { 1.0f, 0.26f, 0.05f }, 2.2f } };
constexpr Piece kTablet[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.25f, 0.175f, 0.008f }, { 0.12f, 0.12f, 0.13f }, 0.0f },
                              { 0, { 0.0f, 0.0f, 0.0042f }, { 0.23f, 0.155f, 0.001f }, { 0.12f, 0.17f, 0.24f }, 0.30f } };
// (2026-12-07, the spotters' viewpoint: binoculars - two barrels along the frame's +y, which the hold turns forward - and a camera
//  with its lens the same way)
constexpr Piece kBinoculars[] = { { 1, { -0.034f, 0.0f, 0.0f }, { 0.024f, 0.065f, 0.024f }, { 0.05f, 0.05f, 0.055f }, 0.0f },
                                  { 1, { 0.034f, 0.0f, 0.0f }, { 0.024f, 0.065f, 0.024f }, { 0.05f, 0.05f, 0.055f }, 0.0f },
                                  { 0, { 0.0f, -0.015f, 0.0f }, { 0.05f, 0.05f, 0.022f }, { 0.08f, 0.085f, 0.09f }, 0.0f },
                                  { 1, { -0.034f, 0.068f, 0.0f }, { 0.026f, 0.006f, 0.026f }, { 0.02f, 0.03f, 0.05f }, 0.15f },
                                  { 1, { 0.034f, 0.068f, 0.0f }, { 0.026f, 0.006f, 0.026f }, { 0.02f, 0.03f, 0.05f }, 0.15f } };
constexpr Piece kCamera[] = { { 0, { 0.0f, 0.0f, 0.0f }, { 0.14f, 0.075f, 0.10f }, { 0.03f, 0.03f, 0.032f }, 0.0f },
                              { 0, { 0.035f, 0.0f, 0.062f }, { 0.05f, 0.05f, 0.025f }, { 0.04f, 0.04f, 0.042f }, 0.0f },
                              { 1, { 0.0f, 0.10f, 0.0f }, { 0.036f, 0.065f, 0.036f }, { 0.06f, 0.06f, 0.065f }, 0.0f },
                              { 1, { 0.0f, 0.168f, 0.0f }, { 0.038f, 0.004f, 0.038f }, { 0.02f, 0.03f, 0.06f }, 0.2f } };
inline bool has_handle(uint8_t item) {
    return npc::Item(item)==npc::Item::Bag || npc::Item(item)==npc::Item::Toolbox;
}
inline Thing thing(uint8_t item) {
    switch (npc::Item(item)) {
    case npc::Item::Box: return { kBox, 2 };
    case npc::Item::Clipboard: return { kClipboard, 3 };
    case npc::Item::Cup: return { kCup, 3 };
    case npc::Item::Bag: return { kBag, 4 };
    case npc::Item::Toolbox: return { kToolbox, 5 };
    case npc::Item::Phone: return { kPhone, 2 };
    case npc::Item::Tablet: return { kTablet, 2 };
    case npc::Item::Binoculars: return { kBinoculars, 5 };
    case npc::Item::Camera: return { kCamera, 4 };
    case npc::Item(kCigaretteItem): return { kCigarette, 3 };
    case npc::Item(kPhoneAtEar): case npc::Item(kPhoneCamera): return { kPhone, 2 };
    default: return { nullptr, 0 };
    }
}
// How far its bottom is below its middle (what it stands on, set down).
inline float half_height(uint8_t item) {
    switch (npc::Item(item)) {
    case npc::Item::Box: return 0.14f; case npc::Item::Cup: return 0.055f; case npc::Item::Bag: return 0.17f;
    case npc::Item::Toolbox: return 0.10f; default: return 0.004f;      // (a board, a tablet, a phone lie flat)
    }
}

struct Hold {
    glm::mat4 M{1.0f};          // the item, model space
    uint8_t   hands = 0;        // 1 left, 2 right
    glm::vec3 grip[2]{}, fingers[2]{}, palm[2]{};
    float     curl[2]{ 1.0f, 1.0f };
    bool      read = false;     // the head looks at it
    const anim::HandPose* pose = nullptr;      // the right hand's fingers round it, when they are known (null: closed by `curl`)
    const anim::HandPose* pose_left = nullptr;
    glm::vec3 elbow{0.0f};      // where the right elbow points (0: out and down)
};

inline glm::mat4 frame(glm::vec3 p, float pitch) {
    return glm::translate(glm::mat4(1.0f), p) * glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f));
}
inline void grip(Hold& h, int side, glm::vec3 at, glm::vec3 fingers, glm::vec3 palm, float curl) {
    h.hands |= uint8_t(1u << side);
    h.grip[side] = glm::vec3(h.M * glm::vec4(at, 1.0f));
    h.fingers[side] = glm::normalize(glm::mat3(h.M) * fingers);
    h.palm[side] = glm::normalize(glm::mat3(h.M) * palm);
    h.curl[side] = curl;
}

// How `item` is carried by somebody whose chest (Spine2) is at C in model space (+x right, +y up,
// -z forward). drink: 0 .. 1, how far a cup is on its way to the mouth; look: 0 .. 1, how far a
// board, a tablet or a phone is up to be read.
// (the mouth of the 54 heads of the cast is 1.5 cm under the head's joint and 12 before it - until 2027-01-02 a cup came up to the collarbone: both from the
//  chest's joint, for who is far off, and from the head's joint, for who is seen. A cup by its rim, tipped 0.62; a cigarette by its filter.)
constexpr glm::vec3 kCupAtMouth{ 0.0f, 0.39f, -0.25f }, kSmokeAtMouth{ 0.012f, 0.415f, -0.21f };
constexpr glm::vec3 kCupAtLips{ 0.0f, -0.041f, -0.190f }, kSmokeAtLips{ 0.010f, -0.018f, -0.150f };
inline Hold carried(uint8_t item, glm::vec3 C, float drink, float look) {
    Hold h;
    switch (npc::Item(item)) {
    case npc::Item::Box:
        h.M = frame(C + glm::vec3(0.0f, -0.36f, -0.31f), 0.0f);
        grip(h, 0, { -0.205f, -0.03f, 0.03f }, { 0.0f, 0.15f, -1.0f }, { 1.0f, 0.0f, 0.0f }, 0.7f);
        grip(h, 1, { 0.205f, -0.03f, 0.03f }, { 0.0f, 0.15f, -1.0f }, { -1.0f, 0.0f, 0.0f }, 0.7f);
        break;
    case npc::Item::Cup: {
        const glm::vec3 low = C + glm::vec3(0.17f, -0.30f, -0.23f), mouth = C + kCupAtMouth;
        const float d = drink * drink * (3.0f - 2.0f * drink);
        h.M = frame(glm::mix(low, mouth, d), 0.62f * d);
        grip(h, 1, anim::cup::kGrip, anim::cup::kForward, anim::cup::kPalm, .9f);
        break; }
    case npc::Item(kCigaretteItem): {      // (between two fingers: by the hip, up to the lips and down again; its filter end toward him)
        const glm::vec3 low = C + glm::vec3(0.27f, -0.36f, -0.15f), mouth = C + kSmokeAtMouth;
        const float d = drink * drink * (3.0f - 2.0f * drink);
        glm::vec3 at = glm::mix(low, mouth, d); at += glm::vec3(0.05f, 0.0f, -0.10f) * std::sin(d * 3.14159f);
        h.M = frame(at, glm::mix(-0.9f, -1.45f, d));
        h.hands = 2;
        h.grip[1] = at + glm::mix(glm::vec3(0.0f, 0.065f, 0.035f), glm::vec3(0.052f, -0.050f, -0.012f), d);
        h.fingers[1] = glm::normalize(glm::mix(glm::vec3(-0.10f, -0.90f, -0.45f), glm::vec3(-0.45f, 0.88f, 0.10f), d));
        h.palm[1] = glm::normalize(glm::mix(glm::vec3(-1.0f, 0.0f, 0.1f), glm::vec3(-0.25f, -0.10f, 1.0f), d));
        h.curl[1] = 0.32f;
        break; }
    case npc::Item(kPhoneAtEar): {
        const glm::vec3 low = C + glm::vec3(0.16f, -0.28f, -0.20f), ear = C + glm::vec3(0.098f, 0.335f, -0.050f);
        const float l = look * look * (3.0f - 2.0f * look);
        const glm::vec3 at = glm::mix(low, ear, l) + glm::vec3(0.06f, 0.0f, -0.12f) * std::sin(l * 3.14159f);
        h.M = frame(at, glm::mix(-0.5f, 0.42f, l)) * glm::rotate(glm::mat4(1.0f), -1.45f * l, glm::vec3(0.0f, 1.0f, 0.0f));
        grip(h, 1, phone::kGrip, phone::kFingers, phone::kPalm, 0.55f); h.pose = &phone::kHand; h.elbow = glm::mix(phone::kElbow, glm::vec3(1.9f, -1.0f, 0.05f), l);      // (the same hand round it)
        break; }
    case npc::Item(kPhoneCamera): {         // (lying in both hands, up before the face, its picture toward him)
        const float l = look * look * (3.0f - 2.0f * look);
        h.M = frame(glm::mix(C + glm::vec3(0.02f, -0.22f, -0.26f), C + glm::vec3(0.0f, 0.39f, -0.41f), l), glm::mix(-0.75f, -0.05f, l)) *
              glm::rotate(glm::mat4(1.0f), 1.5708f * l, glm::vec3(0.0f, 0.0f, 1.0f));
        h.hands = 3;
        for (int s = 0; s < 2; ++s) grip(h, s, phone::kSideGrip[s], phone::kSideFingers[s], phone::kSidePalm[s], 0.45f);
        h.pose = &phone::kSideHand[1]; h.pose_left = &phone::kSideHand[0]; h.elbow = glm::vec3(0.55f, -1.0f, 0.10f);
        h.read = true;
        break; }
    case npc::Item::Leash:
        h.M = frame(C + glm::vec3(.29f,-.37f,-.23f),0);
        grip(h,1,{0,0,0},{0,-1,0},{-1,0,0},.86f);
        break;
    case npc::Item::Bag:
        // The narrow edge faces forward, leaving space for the knee to bend.
        h.M = glm::rotate(frame(C+glm::vec3(.31f,-.78f,.03f),0.f),glm::radians(90.f),glm::vec3(0,1,0));
        grip(h, 1, {0,.255f,0}, {0,-1,-.28f}, {0,0,-1}, 1.f);
        break;
    case npc::Item::Toolbox:
        h.M = frame(C + glm::vec3(0.255f, -0.79f, 0.0f), 0.0f);
        grip(h, 1, { 0.0f, 0.23f, 0.0f }, { -0.30f, -0.20f, -1.0f }, { -1.0f, 0.0f, 0.0f }, 1.0f);
        break;
    case npc::Item::Phone: {
        const float l = look * look * (3.0f - 2.0f * look);
        h.M = frame(glm::mix(C + glm::vec3(0.16f, -0.32f, -0.12f), C + phone::kRead, l), glm::mix(-0.2f, phone::kLean, l)) * glm::rotate(glm::mat4(1.0f), 0.10f, glm::vec3(0.0f, 0.0f, 1.0f));
        grip(h, 1, phone::kGrip, phone::kFingers, phone::kPalm, 0.75f); h.pose = &phone::kHand; h.elbow = phone::kElbow;
        h.read = l > 0.5f;
        break; }
    case npc::Item::Binoculars:
    case npc::Item::Camera: {
        // (up to the eyes in both hands, the barrels or the lens forward - the frame's +y turned to -z; lowered, in the
        //  right hand at the waist)
        const float l = look * look * (3.0f - 2.0f * look);
        const bool cam = item == uint8_t(npc::Item::Camera);
        const glm::vec3 eyes = C + glm::vec3(cam ? 0.035f : 0.0f, 0.43f, cam ? -0.10f : -0.16f), low = C + glm::vec3(0.17f, -0.30f, -0.12f);
        h.M = frame(glm::mix(low, eyes, l), glm::mix(-0.6f, -1.5708f, l));
        if (l > 0.5f) {
            grip(h, 0, { cam ? -0.02f : -0.058f, cam ? 0.10f : 0.01f, cam ? -0.045f : 0.0f }, { 0.0f, 0.0f, 1.0f }, { cam ? 0.0f : 1.0f, cam ? 0.0f : 0.0f, cam ? 1.0f : 0.0f }, 0.8f);
            grip(h, 1, { cam ? 0.075f : 0.058f, cam ? 0.0f : 0.01f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f }, 0.85f);
        } else grip(h, 1, { cam ? 0.075f : 0.058f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f }, 0.85f);
        break; }
    case npc::Item::Tablet:
    case npc::Item::Clipboard: {
        // (held on the left forearm, the board's lower left corner in the hand; up to be read)
        const float l = look * look * (3.0f - 2.0f * look);
        const bool tab = item == uint8_t(npc::Item::Tablet);
        h.M = frame(glm::mix(C + glm::vec3(-0.16f, -0.36f, -0.16f), C + glm::vec3(-0.03f, -0.13f, -0.30f), l), glm::mix(-0.35f, -0.85f, l));
        grip(h, 0, { tab ? -0.105f : -0.095f, tab ? -0.05f : -0.11f, -0.012f }, { 0.55f, 0.45f, 0.0f }, { 0.0f, 0.0f, 1.0f }, 0.65f);
        h.read = l > 0.5f;
        break; }
    default: break;
    }
    return h;
}

// The item set down at `place` (model space: where its bottom is), standing upright; a board, a
// tablet or a phone lying flat.
inline glm::mat4 set_down(uint8_t item, glm::vec3 place) {
    const bool flat = item == uint8_t(npc::Item::Clipboard) || item == uint8_t(npc::Item::Tablet) || item == uint8_t(npc::Item::Phone);
    glm::mat4 M = glm::translate(glm::mat4(1.0f), place + glm::vec3(0.0f, half_height(item), 0.0f));
    if (flat) M = M * glm::rotate(glm::mat4(1.0f), -1.5708f, glm::vec3(1.0f, 0.0f, 0.0f));
    return M;
}

// What each shown body carries this frame (draw_npc_bodies draws it): the item and its frame in
// the body's model space; and each body's chest last frame.
struct Shown { bool draw = false, breathes = false; bool disc = false, disc_was = false; glm::mat4 disc_M{1.0f}, disc_P{1.0f}; float cup_lift=0; float stride=0, pace=0, wag=0; float phone=-1.0f; bool drumming=false; uint8_t cue=0; glm::mat4 cue_M{1.0f}; glm::mat4 sticks[2]{glm::mat4(1),glm::mat4(1)}; uint8_t item = 0; glm::mat4 M{1.0f}; uint32_t id = 0; glm::vec3 chest{0.0f}; float turn = 0.0f; glm::mat4 head{1.0f}, head_drawn{1.0f}; bool chest_ok = false;
               sports_pose::Gear kit, previous_kit;
               sports_pose::FootballBlend football;
               uint8_t tool = 0; bool tool_ok = false; glm::mat4 T[2]{ glm::mat4(1.0f), glm::mat4(1.0f) }; };      // tool: 1 broom, 2 rake, 3 the marshaller's wands (T: where, model space, from the posed hands)
// TOOLS (2026-11-29): a broom, a rake - a shaft through both hands down to the ground, its
// origin the ground end, +y up the shaft - and a marshaller's wand, its origin in the fist.
constexpr Piece kBroom[] = { { 1, { 0.0f, 0.74f, 0.0f }, { 0.014f, 0.74f, 0.014f }, { 0.45f, 0.33f, 0.18f }, 0.0f },
                             { 0, { 0.0f, 0.045f, 0.0f }, { 0.36f, 0.05f, 0.06f }, { 0.50f, 0.10f, 0.06f }, 0.0f },
                             { 0, { 0.0f, -0.03f, 0.0f }, { 0.35f, 0.10f, 0.045f }, { 0.62f, 0.52f, 0.30f }, 0.0f } };
constexpr Piece kRake[] = { { 1, { 0.0f, 0.80f, 0.0f }, { 0.013f, 0.80f, 0.013f }, { 0.45f, 0.33f, 0.18f }, 0.0f },
                            { 0, { 0.0f, 0.03f, 0.0f }, { 0.42f, 0.02f, 0.02f }, { 0.10f, 0.10f, 0.11f }, 0.0f },
                            { 0, { 0.0f, -0.01f, 0.03f }, { 0.42f, 0.06f, 0.008f }, { 0.10f, 0.10f, 0.11f }, 0.0f } };
constexpr Piece kWand[] = { { 1, { 0.0f, 0.0f, 0.0f }, { 0.017f, 0.07f, 0.017f }, { 0.03f, 0.03f, 0.03f }, 0.0f },
                            { 1, { 0.0f, 0.24f, 0.0f }, { 0.022f, 0.17f, 0.022f }, { 0.95f, 0.30f, 0.03f }, 0.6f } };

// ... the harbour's (2026-12-22): a welder's torch, a fitter's hammer, a painter's roller - the origin in the right fist.
constexpr Piece kTorch[] = { { 1, { 0.0f, 0.02f, 0.0f }, { 0.017f, 0.09f, 0.017f }, { 0.05f, 0.05f, 0.055f }, 0.0f },
                             { 1, { 0.0f, 0.17f, 0.0f }, { 0.008f, 0.07f, 0.008f }, { 0.60f, 0.42f, 0.22f }, 0.0f },
                             { 1, { 0.0f, 0.245f, 0.0f }, { 0.004f, 0.012f, 0.004f }, { 0.75f, 0.90f, 1.0f }, 4.0f } };
constexpr Piece kHammer[] = { { 1, { 0.0f, 0.09f, 0.0f }, { 0.014f, 0.19f, 0.014f }, { 0.44f, 0.29f, 0.15f }, 0.0f },
                              { 0, { 0.0f, 0.28f, 0.0f }, { 0.026f, 0.030f, 0.070f }, { 0.20f, 0.21f, 0.23f }, 0.0f },
                              { 1, { 0.0f, -0.07f, 0.0f }, { 0.018f, 0.05f, 0.018f }, { 0.05f, 0.05f, 0.05f }, 0.0f } };
constexpr Piece kRoller[] = { { 1, { 0.0f, 0.05f, 0.0f }, { 0.014f, 0.11f, 0.014f }, { 0.70f, 0.12f, 0.05f }, 0.0f },
                              { 1, { 0.0f, 0.25f, 0.0f }, { 0.005f, 0.10f, 0.005f }, { 0.55f, 0.56f, 0.58f }, 0.0f },
                              { 0, { 0.0f, 0.36f, 0.0f }, { 0.110f, 0.026f, 0.026f }, { 0.62f, 0.10f, 0.055f }, 0.0f } };

}  // namespace carry
static glm::mat4 g_dj_desk(1.0f); static uint32_t g_dj_id = 0;      // (the shown body that is the DJ: npc_pose finds him, draw_npc_bodies puts his headphones on)
static carry::Shown g_carry_shown[kNpcBodies];      // (per shown body: npc_pose fills it, draw_npc_bodies draws it)
// AN OFFICER'S HOLSTER (2026-12-13; the owner: "their pistol is floating"): per shown body 0 none, 1 the holster with the
// pistol in it, 2 the holster empty (the pistol is in his hands). On the right hip, carried by the pelvis' own joint -
// npc_pose fills it, draw_npc_bodies draws it.
static uint8_t g_holster[kNpcBodies] = {};
// (THE WAY AHEAD FOR THE BODY - npc_pose: what it costs, VIBE_LOG_NPC_TURN)
struct TurnCost { uint64_t log_frame = 0; double ns = 0.0; uint64_t n = 0, planned = 0; double upd_ms = 0.0; uint64_t upd_n = 0, searches = 0; };
static TurnCost g_turn_cost;
static uint32_t g_turn_searches[kNpcBodies] = {};

// The reaction loses support at d.hand. Transfer the pose and the recent
// movement of each body part to physics, which handles the fall and landing.
namespace {
// Captures supply the stance and root travel. The reaction keys drive the
// individual joints on top of them. Live uses the current stride or seat.
enum ShotFit { kFitNone, kFitPush, kFitTowardShooter, kFitLegSide, kFitSpin, kFitSideHit };
struct ShotSource { const char* name; ShotFit fit; glm::vec3 travel; };
constexpr ShotSource shot_source(anim::reaction::Base base) {
    using enum anim::reaction::Base;
    switch (base) {
    case Head:  return {"shot_head",  kFitNone,          {0,0,0}};
    case Front: return {"shot_front", kFitPush,          {0,0,1}};
    case Back:  return {"shot_back",  kFitPush,          {0,0,-1}};
    case Side:  return {"shot_side",  kFitSideHit,       {.6f,0,.8f}};
    case Gut:   return {"shot_gut",   kFitTowardShooter, {0,0,-1}};
    case Spin:  return {"shot_spin",  kFitSpin,          {0,0,0}};
    case Knees: return {"shot_knees", kFitTowardShooter, {0,0,-1}};
    case Leg:   return {"shot_leg",   kFitLegSide,       {1,0,0}};
    case Walk:  return {"shot_walk",  kFitPush,          {0,0,1}};
    case Live:  return {"live",       kFitNone,          {0,0,0}};
    }
    return {"live",kFitNone,{0,0,0}};
}
}

bool NpcsSys::dying_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy, bool close) {
    const glm::vec3 d = b - a;
    const float dd = glm::dot(d, d);
    NpcDying* who = nullptr; bodyhit::Zone zone = bodyhit::Zone::None; float first = 2.0f;
    for (NpcDying& n : eng.npc_dying_) {
        if (n.fresh || !n.have_prev || n.av.pose_rows.empty()) continue;
        const glm::vec3 o = n.parts_prev[0] - a;
        const glm::vec3 off = o - d * std::clamp(glm::dot(o, d) / std::max(dd, 1e-8f), 0.0f, 1.0f);
        bodyhit::Shape shape;
        if (glm::dot(off, off) > 4.0f || !eng.sys<BodySys>().avatar_shape(n.av, shape)) continue;
        const auto c = shape.trace(a, b);
        if (c.fraction < first) { first = c.fraction; zone = c.zone; who = &n; }
    }
    if (!who || first > 1.0f || zone == bodyhit::Zone::None) return false;
    hit = a + d * first;
    const glm::vec3 dir = glm::normalize(d);
    const bodyhit::Site site{ zone, heavy, close };
    who->hit_pos = hit; who->hit_dir = dir; who->hit_part = bodyhit::rag_part(zone); who->release = who->t;
    const bool burst = who->av.head_damage.strike(site);
    if (!burst) eng.sys<BodySys>().avatar_wound(who->av, hit, dir, site, true);
    who->av.loss.strike(site);
    eng.sys<InjurySys>().body_hit_sound(hit, site, false);
    eng.sys<InjurySys>().spawn_blood(hit, dir, true, site, burst);
    return true;
}

void NpcsSys::npc_dying_pose(float dt) {
    if (eng.npc_dying_.empty() || eng.body_bones_.empty() || !eng.anim_set_.ok()) { eng.npc_dying_.clear(); return; }
    dt = glm::clamp(dt, 1e-4f, 0.1f);
    const anim::IAnimationRuntime& rtm = *eng.anim_set_.runtime;
    for (size_t i = 0; i < eng.npc_dying_.size();) {
        NpcDying& d = eng.npc_dying_[i];
        if (d.fresh) { d.fresh = false; ++i; continue; }      // (posed this frame already, as it stood)
        const auto& take = anim::reaction::takes[d.in.fall_take % anim::reaction::count];
        const float over = std::min(d.hand, std::max(d.release, d.t + 1e-4f));
        const float step = std::min(dt,over-d.t);
        d.t += step;
        anim::CharacterAnimationInput in = d.in;
        in.dt = step;
        in.fall_phase = d.t/d.hand;
        if (d.clip >= 0) {
            in.action_clip = d.clip;
            in.action_time = d.in.fall_take >= anim::reaction::count ? std::min(d.t, rtm.clip(d.clip).duration)      // (a motion of its own: anim/hit_takes.h)
                                                                             : std::min(take.end*in.fall_phase,rtm.clip(d.clip).duration);
            in.action_in_place = false; in.action_warp = false; in.action_warp_full = false;
            in.action_warp_from_start = false; in.action_end_at_origin = false;
            in.action_mirror = d.mirror;
            in.velocity = in.desired_velocity = glm::vec3(0.0f);
            in.injury = {};
        } else if (d.running) {
            // Continue the stride while support fails. Do not sample the
            // airborne shot_run capture or apply its travel a second time.
            const auto v = hit::shot_start_velocity(d.in.velocity,false);
            const auto offset = glm::vec3(v.x,0,v.z)*(d.t*(1.f-.22f*in.fall_phase));
            d.model[3] = d.model0[3]+glm::vec4(offset,0);
            in.position += offset;
            in.velocity = in.desired_velocity = v*(1.f-.44f*in.fall_phase);
            if (in.action_clip>=0) {
                const float length = rtm.clip(in.action_clip).duration;
                if (length>.001f) in.action_time=std::fmod(in.action_time+d.t,length);
                in.action_in_place=true;
            }
        }
        in.has_look_at = false; in.teleported = false;
        in.traffic={}; in.arms_over_clip=false; in.rest_hands=in.hold_hands=0;
        in.aiming=false; in.reloading=false; in.held=anim::HeldItem::None;
        face_toward(d.av, kEmotions[kEPain], std::max(dt, 1e-3f));          // (shot: the face of it)
        in.face_jaw = std::max(d.av.face[5], 0.0f); in.face_brow = d.av.face[6]; in.face_lid = d.av.face[7];
        // (of the life layers only the posture stays; what was going on lets go by itself)
        in.life_on_clip = false; in.fidgets = 0.0f; in.layer_clip = anim::kNoClip;
        in.lod = std::min(d.av.lod, 1);
        // (turned the way the shot pushed, over the first third of a second: about where it stood)
        if (std::abs(d.turn) > 1e-3f) {
            const glm::vec3 o(d.model0[3]);
            const float k = glm::smoothstep(0.0f, 0.35f, d.t);
            d.model = glm::translate(glm::mat4(1.0f), o) * glm::rotate(glm::mat4(1.0f), d.turn * k, glm::vec3(0.0f, 1.0f, 0.0f)) *
                      glm::translate(glm::mat4(1.0f), -o) * d.model0;
        }
        d.av.palette_prev = d.av.palette;
        d.av.palette = -1;
        // ON THE BODY IT IS DRAWN WITH (2026-12-09, the owner: "when shooting someone the person is flying through the air").
        // The reaction was posed with pose_character: the SOLDIER's joints (build 0) - and drawn with the person's own
        // mesh. On a build the skin hung off the wrong joints for the whole reaction (0.4 - 1.8 s), and a MetaHuman's own
        // rows (twists, the spine's and neck's joints between) were never written: whatever lay in the palette there - the
        // body lay stretched out flat in the air a metre up until the physics took it. Now as the living pose is made
        // (npc_pose): on its build, the limb guard on. VIBE_TEST_DYING_BUILD0=1: as before, to show the fault.
        {
            static const bool kBuild0 = std::getenv("VIBE_TEST_DYING_BUILD0") != nullptr;
            static const anim::limb::World kAlone{};
            PoseJob job{ d.av.animator.get(), &in, 1.0f };
            eng.sys<BodySys>().pose_update_all(&job, 1);
            // (SWAY, review 2026-12-10: in the outfit it wears, carried by the body - key 0, as ragdoll.cpp. Without a context the
            //  rows of loose cloth were the identity's FIRST outfit's: a uniform's or a dress's were zero or another person's)
            SwayCtx sway_c;
            if (eng.sys<LimbsSys>().sway_ctx(0, d.av.build, d.av.person, d.av.dress, d.model, 0.0f, false, sway_c)) eng.sway_pending_ = &sway_c;
            if (kBuild0) eng.sys<BodySys>().pose_finish(*d.av.animator, in, &d.av.palette, &d.av.pose_rows);
            else eng.sys<BodySys>().pose_finish(*d.av.animator, in, &d.av.palette, &d.av.pose_rows, d.av.build, eng.sys<LimbsSys>().limb_guard_weight(glm::vec3(d.model[3]) + glm::vec3(0.0f, 0.9f, 0.0f)) > 0.0f ? &kAlone : nullptr);
            eng.sway_pending_ = nullptr;
        }
        glm::vec3 now[kCorpseParts];
        const bool have = eng.sys<InjurySys>().corpse_part_centres(d.model, now);
        if (have && d.hit_part < 0) {        // (the part the shot struck, in the first pose: it is followed from here)
            float best = 1e9f;
            for (int k = 0; k < kCorpseParts; ++k) { const float dd = glm::distance(now[k], d.hit_pos); if (dd < best) { best = dd; d.hit_part = k; } }
        }
        // Each part's velocity, every frame: a step longer than a body moves in a frame is a jump of the pose and hands on the
        // frame before's; upward and in all no faster than a body that buckles (npc/hit_physics.h handover_velocity - was
        // (now - prev) / dt capped at 7 m/s: a pose that jumped in the last frame threw every part at the cap).
        glm::vec3 vel[kCorpseParts];
        {
            int jumps = 0;
            for (int k = 0; k < kCorpseParts; ++k) {
                bool j = false;
                vel[k] = d.have_prev && have ? hit::handover_velocity(now[k], d.parts_prev[k], step, d.vel_prev[k], d.have_vel, &j) : glm::vec3(0.0f);
                if (!j && d.have_vel) vel[k]=glm::mix(d.vel_prev[k],vel[k],1.f-std::exp(-step/.032f));
                jumps += j;
            }
            static const bool log_fly = std::getenv("VIBE_LOG_RAG_FLY") != nullptr;
            if (jumps && log_fly)
                log::warnf("[rag-fly] the reaction's pose jumped: %d of %d parts moved more than %.0f cm in one frame, %.2f s into %s (lod %d, dt %.3f), the pelvis %.2f m",
                           jumps, kCorpseParts, double(hit::kPoseJump * 100.0f), double(d.t), take.name, int(d.av.lod), double(step), double(glm::distance(now[0], d.parts_prev[0])));
            if (d.have_prev && have && !jumps) { for (int k = 0; k < kCorpseParts; ++k) d.vel_prev[k] = vel[k]; d.have_vel = true; }
        }
        if (d.t >= over-.00001f || !have) {
            // The physics' from here: every part goes on as the clip moved it (as above), and the shot itself adds nothing -
            // the reaction was the clip.
            glm::mat4 vi = d.view_inv;
            if (have) vi[3] = glm::vec4(now[2], 1.0f);        // (the head, where it is now)
            // (and the shot's own push, on the part it struck as that part is now: the fall goes on the way it was driven)
            const glm::vec3 at = have && d.hit_part >= 0 ? now[d.hit_part] : d.hit_pos;
            d.av.prev_model = d.av.model;      // (what was drawn last frame, with d.av.palette_prev: the body keeps its look and motion)
            // (2026-12-03: the bullet's own momentum, one bullet's - npc/hit_physics.h; d.knock was a share of a hand-picked shove)
            CorpseBlow bl; bl.walk = glm::length(glm::vec2(d.in.velocity.x, d.in.velocity.z));
            eng.sys<InjurySys>().corpse_spawn(d.model, vi, glm::vec3(0.0f), at, d.hit_dir, 1.0f, vel, &d.av, &bl);
            eng.npc_dying_.erase(eng.npc_dying_.begin() + ptrdiff_t(i));
            continue;
        }
        for (int k = 0; k < kCorpseParts; ++k) d.parts_prev[k] = now[k];
        d.have_prev = true;
        d.av.prev_model = d.av.model; d.av.model = d.model;
        d.av.eye = now[2];
        d.av.view_inv = d.view_inv; d.av.view_inv[3] = glm::vec4(now[2], 1.0f);
        d.av.mesh_lod = eng.sys<BodySys>().body_mesh_lod(d.av.eye, d.av.mesh_lod);
        d.av.drawn = d.av.palette >= 0;
        ++i;
    }
}

// The top of a solid thing under somebody's feet (a slab, a deck, a step: from a step over them to a step under), or
// npc::kNoSolid. One ray for the feet that are drawn (npc_feet_on_ground_impl) and the walkers of the NPC world (set_floor).
static float npc_solid_under(const PhysicsWorld* physics, glm::vec3 feet) {
    if (!physics) return npc::kNoSolid;
    const PhysicsWorld::RayHit h = physics->raycast(feet + glm::vec3(0.0f, npc::kFootProbeUp, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), npc::kFootProbeUp + npc::kFootReach);
    return h.hit && h.distance > 0.03f && !h.dynamic ? h.position.y : npc::kNoSolid;
}

// WHAT A WORLD OF PEOPLE ASKS THE GAME: what somebody hears of a blast, what hides him from it, whether there is a roof over him, what
// he stands on. Home's asks it, and so does a hosted place's (places/sector_people.cpp); every question is about the player's chart.
void NpcsSys::npc_wire(npc::World& w) {
    if (eng.npc_bodies_.empty()) eng.npc_bodies_ = std::vector<MpAvatar>(size_t(kNpcBodies));      // (whoever is drawn close by has one: home's, or a place's on a level without people of its own)
    // THE CROWD (npc/crowd.h): what is between a threat and somebody's ear - the sound environment's
    // probe (sound_env.cpp: the land, buildings, solids, trees), less what belongs to the listener's own
    // place (the player's car cabin or room is not the NPC's). The mean of its two bands, dB.
    w.set_hearing([this](glm::vec3 from, glm::vec3 ear) {
        const sound_occl::Result r = eng.sys<SoundEnvSys>().sound_occlusion(ear, from);
        float lo = r.lo_db, hi = r.hi_db;
        if (r.what & sound_occl::kInCabin) { lo -= sound_occl::kCabinClosed.lo_db; hi -= sound_occl::kCabinClosed.hi_db; }
        if (r.what & sound_occl::kInRoom) { lo -= sound_occl::kRoom.lo_db; hi -= sound_occl::kRoom.hi_db; }
        return std::max(0.0f, 0.5f * (lo + hi));
    });
    w.set_cover([this](glm::vec3 threat,glm::vec3 head) {
        const auto ray=threat-head;
        const float length=glm::length(ray);
        // Leave both ends clear. A muzzle or impact resting against a
        // wall should not make every point on its own side count as cover.
        if (!eng.physics_ || length<1.f) return false;
        const auto dir=ray/length;
        return eng.physics_->raycast_static(head+dir*.1f,dir,length-.45f).hit;
    });
    w.set_roofs([this](glm::vec3 p) {
        for (const auto* list : { &eng.shelters_, &eng.site_shelters_ })
            for (const Shelter& s : *list) if (p.x > s.lo.x && p.x < s.hi.x && p.z > s.lo.y && p.z < s.hi.y && p.y < s.top) return true;
        return false;
    });
    // (the open land as those on foot know it: its height, and where one can be - above the water, not on a slope of more than about
    //  35 degrees, not within 9 m of a highway's middle, not under a roof)
    w.set_ground(
        [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); },       // (the ground, and the paved pads laid on it with their edges as they are seen: jeep.cpp)
        [this](float x, float z) {
            const float h = eng.sample_terrain_height(x, z);
            if (h < eng.rt_.water_level + 0.35f) return false;
            const float e = 1.5f;
            const float gx = eng.sample_terrain_height(x + e, z) - eng.sample_terrain_height(x - e, z);
            const float gz = eng.sample_terrain_height(x, z + e) - eng.sample_terrain_height(x, z - e);
            if (gx * gx + gz * gz > (2.0f * e * 0.70f) * (2.0f * e * 0.70f)) return false;
            if (world_highway_distance(x, z) < 9.0f) return false;
            for (const Shelter& s : eng.shelters_)
                if (x > s.lo.x - 2.0f && x < s.hi.x + 2.0f && z > s.lo.y - 2.0f && z < s.hi.y + 2.0f) return false;
            return true;
        });
    // (what a walker on a navmesh path stands on beside the ground: the same ray as npc_feet_on_ground_impl's)
    w.set_floor([this](glm::vec3 feet) { return npc_solid_under(eng.physics_.get(), feet); });
}

// The open land as the NPC world's hikers know it (npc.h set_ground): the ground's height, and
// where somebody on foot can be - above the water, not on a slope of more than about 35 degrees,
// not within 9 m of a highway's middle, not under a roof (a building).
void NpcsSys::npc_set_ground() {

    if (!eng.npc_) return;
    {   // (the walking trails: the hikers keep to them)
        std::vector<std::vector<glm::vec2>> ways;
        for (const auto& l : trails::lines(trails::home())) { ways.emplace_back(); for (const auto& [x, z] : l) ways.back().emplace_back(x, z); }
        eng.npc_->set_trails(std::move(ways));
        std::vector<npc::World::Camp> camping;      // (and those who camp by them: engine/camps.h)
        for (const camps::Camp& c : camps::home()) { camping.push_back({ { c.x, c.z }, {} }); for (const camps::Seat& s : c.seats) camping.back().seats.push_back({ s.x, s.z, s.yaw }); }
        eng.npc_->set_camps(std::move(camping), camps::kSeatTop);
    }
    npc_bus_set(*eng.npc_, [this](float x, float z) { return eng.sys<CarGroundSys>().car_ground(x, z); });      // (the shuttle bus: engine/bus_line.cpp)
}

// THE FEET'S HEIGHT (2026-12-04, npc/foot_height.h: "people floating a bit above the ground. like 10 or 20 cm").
// The simulation's height says which level somebody is on; here everybody who stands, walks, works or runs
// within 150 m of the eye is put on what lies under them: the ground people stand on (people_ground) or the
// top of a solid thing under the feet. One place for everybody of the NPC world - the people of a site's
// file no longer stand at the height the file's author guessed for the ground beside the model.
// VIBE_NO_FOOT_GROUND=1: as before (to compare).
// THE LAND CLOSE UP (2026-12-04, second round; npc/foot_height.h, vk_engine/ground_close.h): who stands on open
// land within the close relief's reach (26 m of the eye at home; 60 m away from home, where the drawn land has
// more octaves than the nine people walk on) stands on the land AS DRAWN there - the mean under the footprint,
// worked out again only when he has moved 3 cm or the eye a metre (`close`: (x, z, what people stand on there,
// metres from the eye) -> the drawn land, or kNoSolid where that is not the land). VIBE_NO_FOOT_RELIEF=1: without.
static void npc_feet_on_ground_impl(std::vector<npc::View>& views, float dt, const glm::vec3& eye, const PhysicsWorld* physics,
                                    const std::function<float(float, float)>& ground,
                                    const std::function<float(float, float, float, float)>& close) {
    static const bool off = std::getenv("VIBE_NO_FOOT_GROUND") != nullptr, no_relief = std::getenv("VIBE_NO_FOOT_RELIEF") != nullptr;
    if (off) return;
    static NpcFeet feet;
    feet.place(views, dt, eye, !no_relief && bool(close),
               [physics](glm::vec3 p) { return npc_solid_under(physics, p); }, ground, close);
}

void NpcsSys::npc_tick(float dt) {
    // VIBE_LOG_NPC_COST=1 (npc/cost.h): every 600 frames what each NPC system cost a frame, mean and worst, and the
    // agents per level of simulation. A frame of the meter runs from here to here (=<n>: every n frames).
    {
        static const int every = [] { const char* e = std::getenv("VIBE_LOG_NPC_COST"); const int v = e ? std::atoi(e) : 0; npc::cost::enable(e != nullptr); return v > 1 ? v : 600; }();
        std::string line;
        if (npc::cost::end_frame(line, every)) log::infof("%s", line.c_str());
    }
    static_assert(sizeof(eng.npc_gone_) / sizeof(eng.npc_gone_[0]) >= size_t(npc::kMaxViews) && sizeof(eng.npc_nodriver_) / sizeof(eng.npc_nodriver_[0]) >= size_t(npc::kMaxViews), "a place for every agent");
    // Made once the road and the station are there (the road is built on another thread).
    if (!eng.npc_) {
        static const bool no_npc = std::getenv("VIBE_NO_NPC") != nullptr;
        if (!highway::ready() || eng.station_pos_ == glm::vec3(0.0f) || no_npc) return;
        eng.npc_ = std::make_unique<npc::World>();
        gallery_session={};
        gallery_origin=places::home().origin("gallery",glm::vec3(0.f));
        const bool scripted=eng.opts_.max_frames>0 || !eng.opts_.screenshot_path.empty() || eng.opts_.autodemo_seconds>0;
        eng.npc_->configure_town(showcase::active || (scripted && !std::getenv("VIBE_CFG")) ? std::string{} : level_swap::save_path(kSettingsPath,".town"),jobs::parallel_for,0);
        npc_wire(*eng.npc_);
        if (!eng.npc_->load_site(res::resolve("assets/places/service_station/gasstation.nav"), eng.station_pos_))
            log::warnf("[npc] assets/places/service_station/gasstation.nav missing - no people at the station (blender -b --python tools/gasstation/make_gasstation.py)");
        npc::Road road;
        road.length = highway::course_length();
        // (the course is points 20 m apart: the direction is taken over a car length, so that
        //  a car turns through a bend instead of at its corners)
        road.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
            glm::vec3 a, b; glm::vec2 d;
            if (!highway::point_along(s, pos, dir) || !highway::point_along(s - 5.0f, a, d) || !highway::point_along(s + 5.0f, b, d)) return false;
            const glm::vec2 ab(b.x - a.x, b.z - a.z);
            if (glm::dot(ab, ab) > 1e-4f) dir = glm::normalize(ab);
            pos.y -= highway::cross_fall(1.9f);
            return true;
        };
        road.swings = gate_junction::swings<npc::Road::Swing>(road.at, road.length);      // (the lane past the airbase's junction)
        eng.npc_->set_road(npc::road_table(road));      // (a table of it, a sample a metre: npc/road_table.h - the function above is 2 us a question)
        // The pavilion by the launch pad and the pad itself: people of their own, who are only
        // there while a player is near (npc.cpp "THE ADDED SITES"). VIBE_NO_CROWD=1: without them.
        vibe::fn_part([&] {
        if (!std::getenv("VIBE_NO_CROWD") && eng.launch_site_placed_) {
            const bool office = eng.office_pos_ != glm::vec3(0.0f) && eng.npc_->add_site(res::resolve("assets/places/office/office.nav"), eng.office_pos_);
            const bool pad = eng.npc_->add_site(res::resolve("assets/places/launch_site/site.nav"), eng.launch_pad_);
            if (!office) log::warnf("[npc] assets/places/office/office.nav missing - nobody in the pavilion (blender -b --python tools/office/make_office.py)");
            if (!pad) log::warnf("[npc] assets/places/launch_site/site.nav missing - nobody on the launch pad");
            // the launch site's gate (rocket.cpp place_parking): its guards
            if (eng.launch_gate_ != glm::vec3(0.0f) && !eng.npc_->add_site(res::resolve("assets/places/launch_gate/gate.nav"), eng.launch_gate_)) log::warnf("[npc] assets/places/launch_gate/gate.nav missing - nobody at the launch site's gate");
            // The airfield's people (tools/airfield/make_airfield.py writes its nav): guards at the gate,
            // ground crew, pilots in the briefing room. VIBE_NO_AIRFIELD=1: none.
            if (!std::getenv("VIBE_NO_AIRFIELD") && !eng.npc_->add_site(res::resolve("assets/places/airfield/airfield.nav"), glm::vec3(airfield::kOriginX, airfield::kLevel, airfield::kOriginZ)))
                log::warnf("[npc] the package airfield's airfield.nav missing - nobody on the airfield");
            // The quarry's workers (tools/quarry/make_quarry.py writes its nav; "dress worker": high-vis and hard hats).
            if (!std::getenv("VIBE_NO_QUARRY") && !eng.npc_->add_site(res::resolve("assets/places/quarry/quarry.nav"), glm::vec3(quarry::kOriginX, quarry::kF, quarry::kOriginZ)))
                log::warnf("[npc] assets/places/quarry/quarry.nav missing - nobody at the quarry");
            // The road works depot's people (tools/works/make_depot.py writes its nav; "dress worker"). VIBE_NO_WORKS_DEPOT=1: none.
            if (!std::getenv("VIBE_NO_WORKS_DEPOT") && !eng.npc_->add_site(res::resolve("assets/places/works_depot/depot.nav"), places::home().origin("works_depot", glm::vec3(works_depot::kOriginX, works_depot::kOriginY, works_depot::kOriginZ))))
                log::warnf("[npc] assets/places/works_depot/depot.nav missing - nobody at the road works depot");
            // Shoreside's residents (tools/residential/make_shoreside.py writes its nav): on the green's benches, standing
            // talking, walking the pavements - there only while a player is near, as every added site's. VIBE_NO_SHORESIDE=1: none.
            if (!std::getenv("VIBE_NO_SHORESIDE") && !eng.npc_->add_site(res::resolve("assets/places/shoreside/shoreside.nav"), places::home().origin("shoreside", glm::vec3(resi::kOriginX, resi::kOriginY, resi::kOriginZ))))
                log::warnf("[npc] assets/places/shoreside/shoreside.nav missing - nobody in the residential quarter");
            // The beach's people (tools/beach/make_beach.py writes its nav; npc/beach_day.h: who is there at which hour). VIBE_NO_BEACH=1: none.
            if (!std::getenv("VIBE_NO_BEACH") && !eng.npc_->add_site(res::resolve("assets/places/beach/beach.nav"), places::home().origin("beach", glm::vec3(beach::kOriginX, beach::kOriginY, beach::kOriginZ))))
                log::warnf("[npc] assets/places/beach/beach.nav missing - nobody on the beach");
            // The power station's guards and staff (tools/power/make_station.py writes its nav): soldiers at the gate's lock,
            // under the guard towers and along the ring road inside the fence. VIBE_NO_POWER=1: none.
            // LAST: a site's people are made in the order the sites are added - everybody else keeps the number he had.
            if (!std::getenv("VIBE_NO_POWER") && !eng.npc_->add_site(res::resolve("assets/places/power_station/station.nav"), places::home().origin("power_station")))
                log::warnf("[npc] the package power_station's station.nav missing - nobody at the power station");
            // THE SPOTTERS' VIEWPOINT (2026-12-07; a place package, levels/city/places/spotting - its nav is the package's): the caravan's
            // vendor, spotters with binoculars and cameras at the fence and on the ladders, people at the tables. After the power
            // station: everybody before keeps his number. VIBE_NO_SPOTTING=1 (or no packages): none.
            if (!std::getenv("VIBE_NO_SPOTTING") && !std::getenv("VIBE_NO_PLACE_PACKAGES")) {
                const std::string nav = res::resolve("pkg:spotting/spotting.nav");
                if (nav.empty() || !eng.npc_->add_site(nav, places::home().origin(spotting::kId, spotting::kAt))) log::warnf("[npc] the spotters' viewpoint's nav (pkg:spotting/spotting.nav) missing - nobody there");
            }
            // THE SHOPPING CENTRE (2026-12-10, agent mall2; a place package, levels/city/places/mall - tools/mall/make_mall.py writes its nav):
            // clerks at the tills of its shops, the food court and the checkouts, shoppers from shop to shop, in the queues, at the
            // tables. After the viewpoint: everybody before keeps his number. VIBE_NO_PLACE=mall (or no packages): none.
            if (!std::getenv("VIBE_NO_PLACE_PACKAGES") && !place_package::hook_names(std::getenv("VIBE_NO_PLACE"), "mall")) {
                const std::string nav = res::resolve("pkg:mall/mall.nav");
                const glm::vec3 at = places::home().origin("mall", glm::vec3(0.0f));
                if (nav.empty() || at == glm::vec3(0.0f) || !eng.npc_->add_site(nav, at)) log::warnf("[npc] the shopping centre's nav (pkg:mall/mall.nav) missing - nobody there");
            }
            if (!std::getenv("VIBE_NO_PLACE_PACKAGES")) {
                for (const char* site:{"harbor","quayside"}) {
                    if (place_package::hook_names(std::getenv("VIBE_NO_PLACE"),site) || !place_package::record(site)) continue;
                    const auto nav=res::resolve(std::string("pkg:")+site+"/"+site+".nav");
                    const auto origin=places::home().origin(site,glm::vec3(0));
                    if (nav.empty() || origin==glm::vec3(0) || !eng.npc_->add_site(nav,origin))
                        log::warnf("[npc] missing people navigation for %s",site);
                }
            }
            // THE HOSPITAL'S STAFF (2026-12-10, agent "castfix"; the owner's tour: "hospital walkers are civilians, no medic"): the
            // hospital had no people of its own - paramedics only with an ambulance on a call. levels/city/places/hospital/people.nav (written by
            // hand): two groups on the walkway under the emergency entrance's canopy, "dress medic". After the shopping centre:
            // everybody before keeps his number. VIBE_NO_HOSPITAL=1: none.
            if (!std::getenv("VIBE_NO_HOSPITAL") && place_package::record("hospital")) {
                const glm::vec3 at = places::home().origin("hospital", glm::vec3(0.0f));
                if (at == glm::vec3(0.0f) || !eng.npc_->add_site(res::resolve("assets/places/hospital/people.nav"), at)) log::warnf("[npc] assets/places/hospital/people.nav missing - no staff at the hospital");
            }
            // THE POLICE STATION AND THE PRISON (2026-12-13, agent stationplay; people/custody_world.cpp): its people (the site
            // assets/police/station_people.nav, made of the package's anchors) and its police cars' home (npc_station.cpp). After
            // the hospital: everybody before keeps his number. VIBE_NO_STATION_PLAY=1 / VIBE_NO_PLACE=police_station: none.
            police_station_setup(*eng.npc_);
            eng.sys<CustodySys>().security_posts(*eng.npc_);
            for (const char* id : {"gallery", "recycling", "gannet", "sports", "poppy_cafe", "pine_ember", "tide_club", "bruna_anglers", "russet_point"}) {
                if (!place_package::record(id) || place_package::hook_names(std::getenv("VIBE_NO_PLACE"), id)) continue;
                const auto* site = places::home().find(id);
                const auto path = res::resolve(std::string("pkg:") + id + "/" + id + ".nav");
                if (site && site->has_at && (path.empty() || !eng.npc_->add_site(path, site->at)))
                    log::warnf("[npc] missing people navigation for %s", id);
            }
            // THE PEOPLE OF PLACES FROM OUTSIDE (2026-12-25; engine/world_sources.h): the lists above name the game's own places. One from
            // worlds/, a listed folder or a remote brings its people with its `nav` line. Last: everybody before keeps his number.
            if (!std::getenv("VIBE_NO_PLACE_PACKAGES"))
                for (const place_package::Record& r : place_package::records()) {
                    if (!place_fetch::from_outside(r.id) || (place_fetch::remote_package(r.root) && place_fetch::have(r.root, r.version) == place_fetch::kNothing)) continue;
                    const place_package::Package* p = place_package::open(r.id);
                    const places::Place* at = p ? places::home().find(r.id) : nullptr;
                    const std::string nav = p ? p->file_of("nav") : std::string();
                    if (nav.empty() || !at || !at->has_at) continue;
                    glm::vec3 o = at->at;
                    if (at->at_stored) o.y = eng.sample_terrain_height(o.x, o.z);
                    if (eng.npc_->add_site(res::resolve(p->uri(nav)), o)) log::infof("[npc] %s brings its own people (%s)", r.id.c_str(), nav.c_str());
                    else log::warnf("[npc] %s: its nav %s is not used", r.id.c_str(), nav.c_str());
                }
        }
        });
        // The soldiers' run: from the launch pad along the coast road (on its edge, the side the
        // castle lane leaves it) and up the lane to the castle's car park - and back.
        if (highway::line_count() > 1 && !std::getenv("VIBE_NO_RUNNERS")) {
            const std::vector<glm::vec3>& C = highway::line_points(0);
            const std::vector<glm::vec3>& L = highway::line_points(1);
            if (C.size() > 8 && L.size() > 2) {
                const int nC = int(C.size());
                auto nearest_i = [&](glm::vec2 q) { int b = 0; float bd = 1e18f; for (int i = 0; i < nC; ++i) { const float d = glm::distance(q, glm::vec2(C[size_t(i)].x, C[size_t(i)].z)); if (d < bd) { bd = d; b = i; } } return b; };
                const int ia = nearest_i(glm::vec2(1600.0f, 830.0f)), ib = nearest_i(glm::vec2(L.front().x, L.front().z));
                const int fwd = (ib - ia + nC) % nC, step = fwd <= nC - fwd ? 1 : -1, count = std::min(fwd, nC - fwd);
                const float edge = std::max(0.5f * highway::line_width(0) - 1.5f, 2.6f);
                auto beside = [&](int i, float sgn) {
                    const glm::vec3 a = C[size_t((i - step + nC) % nC)], b = C[size_t((i + step + nC) % nC)];
                    const glm::vec2 d = glm::normalize(glm::vec2(b.x - a.x, b.z - a.z) + glm::vec2(1e-6f, 0.0f));
                    glm::vec3 p = C[size_t(i)] + glm::vec3(-d.y, 0.0f, d.x) * (edge * sgn);
                    p.y -= highway::cross_fall(edge);
                    return p;
                };
                const float sgn = glm::distance(beside(ib, 1.0f), L.front()) < glm::distance(beside(ib, -1.0f), L.front()) ? 1.0f : -1.0f;
                std::vector<glm::vec3> run;
                for (int k = 0; k <= count; ++k) run.push_back(beside((ia + step * k + nC * 4) % nC, sgn));
                for (const glm::vec3& p : L) run.push_back(p);
                float len = 0.0f; for (size_t i = 1; i < run.size(); ++i) len += glm::distance(run[i - 1], run[i]);
                log::infof("[npc] the soldiers' run: %zu points, %.0f m, from (%.0f, %.0f) to (%.0f, %.0f)", run.size(), double(len), run.front().x, run.front().z, run.back().x, run.back().z);
                eng.npc_->set_run_path(std::move(run));
            }
        }
        npc_set_ground();
        npc_commute_set(*eng.npc_, eng.rt_.water_level);
        npc_beach_cars_set(*eng.npc_);
        eng.npc_->set_through_cars(ThroughTrafficSys::kCars);
        eng.npc_->populate(20261124u);
        eng.live_traffic();
        if (std::getenv("VIBE_TEST_SIREN")) eng.npc_->set_sirens(true);      // (tests: every police car's siren on, and it stays on)
        // VIBE_NPC_WARM=<seconds>: so much of their life has passed already when the game starts
        // (tests: to be there at a chosen moment). With VIBE_LOG_NPC the moments a car turns in
        // to the station are logged on the way.
        if (const char* warm = std::getenv("VIBE_NPC_WARM")) {
            int at_site = eng.npc_->census().cars_at_site;
            const int steps = int(std::atof(warm) / npc::kStep);
            for (int i = 0; i < steps; ++i) {
                eng.npc_->update(npc::kStep);
                const int now = eng.npc_->census().cars_at_site;
                if (now > at_site && std::getenv("VIBE_LOG_NPC")) log::infof("[npc] warm: a car turns in at %.1f s", double(i) * double(npc::kStep));
                at_site = now;
                if (std::getenv("VIBE_LOG_NPC"))                 // (and the moments somebody begins to sit down, get up, get in or out)
                    for (const npc::View& v : eng.npc_->state())
                        if (v.kind == npc::Kind::Person && v.act != npc::Act::None && v.act_t < npc::kStep * 1.5f)
                            log::infof("[npc] warm: person %d begins act %d at %.1f s, at (%.1f, %.1f, %.1f) yaw %.2f", int(v.id), int(v.act), double(i) * double(npc::kStep), v.pos.x, v.pos.y, v.pos.z, v.yaw);
            }
        }
        eng.npc_bodies_ = std::vector<MpAvatar>(size_t(kNpcBodies));
        const npc::World::Census c = eng.npc_->census();
        log::infof("[npc] %d agents: %d people (%d in cars), %d cars; road %.0f m, %d police cars in road traffic", eng.npc_->agent_count(), c.people, c.hidden, c.cars, double(highway::course_length()), eng.npc_->traffic().police);
    }
    // The local view has left home. Keep serving the island to players
    // who stayed behind, using their home coordinates for interest.
    // ... and at a hosted place or a village its own people are there instead of home's (eng.npc_: places/sector_people.cpp).
    const bool guest = eng.sys<SectorPeopleSys>().here();
    if (guest) { if (npc::World* const home = eng.sys<SectorPeopleSys>().home_world(); home && eng.net_ && eng.net_->shared()) srv_background(*eng.net_, home, dt); }
    else if (!globe::current().home) {
        if (eng.net_ && eng.net_->shared()) srv_background(*eng.net_,eng.npc_.get(),dt);
        eng.npc_views_.clear();
        eng.sys<CarStreamSys>().npc_cars_place(eng.npc_views_,dt);
        for (MpAvatar& a : eng.npc_bodies_) a.drawn=false;
        return;
    }
    // Multiplayer: the host's world is the world. A client takes in what the host sends and
    // only follows it (npc::World::apply makes it a replica); the host - and a machine that
    // plays alone - steps its own and tells the clients four times a second. A client that
    // has to take over resumes its agents at their most recently received poses.
    const net::Role role = eng.net_ ? eng.net_->role() : net::Role::Off;
    // (2026-12-03, protocol 26: THE SERVER MODULE - src/server, server_world.cpp. The host no longer sends the
    //  whole world as one block: each client gets its own packets of what is near it, with the lights, the
    //  booms and the sharks; a client shows them a little in the past, between two states, and steps nothing.)
    vibe::fn_part([&] {
    if (guest) return;            // (a place's people are this machine's own)
    if (role == net::Role::Client) {
        static std::vector<npc::View> shown;
        eng.sys<RoadFurnitureSys>().signals_setup();                               // (the lights and the booms stand on a client too; the host says how)
        srv_client_take(*eng.net_, dt, shown);
        eng.npc_->show(shown);
        eng.sys<DoorsSys>().gates_space(srv().space(), -1.0f);
    } else if (eng.npc_->replica()) {
        srv_host_gone();           // (what the old host told is forgotten: the next one's packets count anew)
        // The populated island was suspended in World::show. Rebuilding the
        // commuter graph here would throw away the driver and bay tables.
        const int before=eng.npc_->step_count();
        const bool resumed=srv().take_over(*eng.npc_,eng.net_?eng.net_->take_checkpoint():std::vector<uint8_t>{});
        if (!resumed) { eng.npc_->set_through_cars(ThroughTrafficSys::kCars); eng.npc_->populate(20261124u); }
        log::infof("[npc] host left, %s, simulation tick %d -> %d",resumed?"resumed":"initialized world",before,eng.npc_->step_count());
    } else if (role == net::Role::Host) {
        // (2026-12-13, protocol 57: WHO each client is for the replication - server/replication.h Viewer: where he is and
        //  how he moves, where he looks, the point his crosshair is on, and how far he sees: high over the ground further)
        std::vector<std::pair<uint32_t, server::Viewer>> cl;
        if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.present) {
            server::Viewer w;
            w.eye = glm::vec3(a.st.px, a.st.py, a.st.pz);
            w.vel = glm::vec3(a.st.vx, a.st.vy, a.st.vz);
            w.look = glm::vec2(std::sin(a.st.yaw), -std::cos(a.st.yaw));
            if (a.st.aim_dist > 0.0f) {
                const float cp = std::cos(a.st.pitch);
                w.has_aim = true;
                w.aim = w.eye + glm::vec3(std::sin(a.st.yaw) * cp, std::sin(a.st.pitch), -std::cos(a.st.yaw) * cp) * a.st.aim_dist;
            }
            // (... and in haze or fog less far: the air as the renderer draws it - the weather and the hour are the host's
            //  for everybody; the fog volume's reference height is a metre over the water, atmosphere.cpp)
            w.see = server::see_of(a.st.py - world_ground_height(a.st.px, a.st.pz, eng.rt_.water_level, 5),
                                   server::visibility_m(eng.env_->haze_k, eng.rt_.fog_density, eng.rt_.fog_height_falloff, a.st.py - (eng.rt_.water_level + 1.0f)));
            eng.net_->set_player_see(a.id, w.see);      // (the other players are told to him as far as he sees: engine/net/player_stream.h)
            cl.push_back({ a.id, w });
        }
        { npc::cost::Scope cs_(npc::cost::Replication); srv_host_send(*eng.net_, cl, eng.npc_.get(), dt); }
    }
    });
    // (VIBE_NPC_FAST=<n>: n times as fast - to watch an hour of their life in minutes)
    // (VIBE_NPC_FAST_UNTIL=<frame>: only up to that frame, then at their own pace - a capture of people who are
    //  already where their day takes them)
    static const float kFastSet = std::getenv("VIBE_NPC_FAST") ? float(std::atof(std::getenv("VIBE_NPC_FAST"))) : 1.0f;      // VIBE_NPC_FAST=<n>: n times as fast - to watch an hour of their life in minutes
    static const int kFastUntil = std::getenv("VIBE_NPC_FAST_UNTIL") ? std::atoi(std::getenv("VIBE_NPC_FAST_UNTIL")) : -1;      // VIBE_NPC_FAST_UNTIL=<frame>: VIBE_NPC_FAST only up to that frame (captures)
    const float kFast = (kFastUntil < 0 || int(eng.frame_number_) < kFastUntil) ? kFastSet : 1.0f;
    // The players on foot, for the machine that steps the world: its cars do not drive into
    // them (npc::World::set_walkers) - which is also how a car on the road is made to stop, to
    // be taken. (VIBE_NPC_NO_WALKERS=1: the cars see nobody, as before.)
    vibe::fn_part([&] {
    if (!eng.npc_->replica()) {
        static const bool kNoWalkers = std::getenv("VIBE_NPC_NO_WALKERS") != nullptr;
        std::vector<glm::vec3> feet;
        std::vector<npc::World::WalkerMotion> motion;
        const float half = game::Player::kHalfExtents.y;
        const auto* const others = eng.mp_ && !guest ? &eng.mp_->avatars : nullptr;      // (the other players are told in home's coordinates)
        if (!kNoWalkers) {
            // (who stands ON a vehicle and goes with it - engine/platform_carry.h - is not somebody in the road: the car
            //  under him braked for him, and crawled at 1.2 m/s for as long as he stood on its roof; 2026-12-04)
            if (!eng.jeep_driving() && eng.jeep_ride_ < 0 && !eng.fly_mode_ && !platform::pending().carry.on) {
                feet.push_back(eng.player_.position - glm::vec3(0.0f, half, 0.0f));
                motion.push_back({eng.net_ ? eng.net_->id() : 0u,{eng.player_.velocity.x,eng.player_.velocity.z}});
            }
            if (others) for (const MpAvatar& a : *others)
                if (a.id && a.present && !a.seated && a.ride == 0 && !a.corpse) {
                    feet.push_back(glm::vec3(a.st.px, a.st.py - half, a.st.pz));
                    motion.push_back({a.id,{a.st.vx,a.st.vz}});
                }
        }
        eng.npc_->set_walkers(feet,motion);
        // (and where every player is, on foot or not: the people of the pavilion and the pad are
        //  there while one of them is near)
        std::vector<glm::vec3> eyes;
        eyes.push_back(eng.player_.position);
        std::vector<glm::vec2> eye_dirs;
        eye_dirs.push_back(glm::vec2(std::sin(eng.player_.yaw), -std::cos(eng.player_.yaw)));
        if (others) for (const MpAvatar& a : *others) if (a.id && a.present) { eyes.push_back(glm::vec3(a.st.px, a.st.py, a.st.pz)); eye_dirs.push_back(glm::vec2(std::sin(a.st.yaw), -std::cos(a.st.yaw))); }
        eng.npc_->set_eyes(eyes);
        eng.npc_->set_eye_dirs(eye_dirs);
        {   // (the players on foot as those near see them - npc/unease.h; not in a scene of the story)
            static std::vector<npc::Presence> seen_;
            seen_.clear();
            if (!eng.sys<StorySys>().story_active() && !eng.sys<TalkSys>().talk_active()) {
                if (!eng.jeep_driving() && eng.jeep_ride_ < 0 && !eng.fly_mode_)
                    seen_.push_back({ eng.player_.position - glm::vec3(0.0f, half, 0.0f), eye_dirs[0], { eng.player_.velocity.x, eng.player_.velocity.z }, eng.gun_in_hand(), eng.body_aim_, eng.player_.pitch });
                if (others) for (const MpAvatar& a : *others)
                    if (a.id && a.present && !a.seated && a.ride == 0 && !a.corpse)
                        seen_.push_back({ glm::vec3(a.st.px, a.st.py - half, a.st.pz), glm::vec2(std::sin(a.st.yaw), -std::cos(a.st.yaw)), { a.st.vx, a.st.vz },
                                          (a.st.weapon & 3u) == 0u || (a.st.weapon & 3u) == 2u, (a.st.flags & net::kFlagAim) != 0, a.st.pitch });
            }
            eng.npc_->set_presence(seen_);
        }
        if (!guest) eng.sys<RoadFurnitureSys>().signals_tick(dt);                      // (traffic lights: signals.cpp)
        eng.sys<CarCrashSys>().npc_feed_obstacles();                  // (and the players' cars: the traffic keeps behind them and goes round them - jeep.cpp)
        { npc::cost::Scope cs_(npc::cost::Space); eng.sys<TownWorkSys>().vspace_tick(feet, eyes, eye_dirs); }     // (one space for every vehicle: the players' cars and feet in it, every system given it - vehicle_space_world.cpp)
        // THE CROWD (npc/crowd.h): the bodies that lie (every ragdoll - the NPC world's dead, the players',
        // the soldiers'; the same body keeps its number) and the paramedics there, twice a second; a crash heard.
        static float crowd_feed = 0.0f;
        static npc::CrashSites crashes;
        if ((crowd_feed -= dt) <= 0.0f) {
            crowd_feed = 0.5f;
            std::vector<npc::World::Body> bodies;
            for (const Corpse& c : eng.corpses_) {
                if (!c.rag) continue;
                glm::vec3 p = c.p0[0]; glm::quat q = c.q0[0];
                if (eng.physics_) eng.physics_->ragdoll_part(c.rag, 0, p, q);
                bodies.push_back({ c.rag, p });
            }
            // (A WRECK is looked at too: a car that stands where it crashed - npc/crash_sites.h)
            crashes.tick(0.5f, [&](glm::vec3 p, glm::vec3& at) {
                float bd = 9.0f;
                for (const JeepState* J : eng.jeep_all_)
                    if (J->loaded && J->posed && glm::length(J->st.velocity) < 0.7f)
                        if (const glm::vec3 c(J->st.body[3]); glm::distance(c, p) < bd) { bd = glm::distance(c, p); at = c; }
                for (const npc::View& v : eng.npc_views_)
                    if (v.kind == npc::Kind::Car && !v.hidden && std::abs(v.speed) < 0.5f && glm::distance(v.pos, p) < bd) { bd = glm::distance(v.pos, p); at = v.pos; }
                return bd < 9.0f;
            });
            for (const npc::CrashSites::Site& s : crashes.sites) {
                bool fallen = false;      // (somebody lies there: they gather round him)
                for (const npc::World::Body& b : bodies) fallen = fallen || (!b.wreck && glm::distance(b.pos, s.pos) < 14.0f);
                if (npc::CrashSites::seen(s) && !fallen) bodies.push_back({ s.id, s.pos, true });
            }
            eng.npc_->set_bodies(bodies);
            std::vector<glm::vec3> room;
            // (the ambulances' paramedics - medic_views: from npc::kMaxViews on - not the hospital's own staff, who wear the same uniform)
            for (size_t vi = size_t(npc::kMaxViews); vi < eng.npc_views_.size(); ++vi) { const npc::View& v = eng.npc_views_[vi]; if (v.kind == npc::Kind::Person && !v.hidden && npc::dress_of(v.look) == npc::Dress::Medic) room.push_back(v.pos); }
            eng.npc_->set_make_room(room);
        }
        if (static uint32_t crash_seen = 0; eng.cdmg_ && eng.cdmg_->crash_seq != crash_seen) {
            crash_seen = eng.cdmg_->crash_seq;
            eng.npc_->threat(npc::Threat{ eng.cdmg_->crash_p, npc::crowd::kCrashDb, npc::ThreatKind::Crash });
            crashes.blow(eng.cdmg_->crash_p, eng.cdmg_->crash_v);
        }
    }
    });
    // (VIBE_LOG_NPC: what the world's steps and the bodies' poses cost, as a mean over 300 frames)
    static double cost_step = 0.0, cost_pose = 0.0;
    const auto t_step = std::chrono::steady_clock::now();
    // VIBE_TEST_BEACH=<hour>[,<fair 0..1>[,<hours a minute>]]: the hour the NPC world is told (the beach's people keep hours: npc/beach_day.h) whatever the sky's clock says, how fine the day is, and how fast that hour runs on from there (0: it stands) - a morning's arrivals or an evening's leaving in one test run
    static const char* kBeachTest = std::getenv("VIBE_TEST_BEACH");
    float npc_hours = eng.rt_.time_of_day, npc_fair = 1.0f - glm::clamp(eng.env_->rain * 1.5f, 0.0f, 1.0f);
    if (kBeachTest) {
        static float ran = 0.0f;
        float h = 0.0f, fw = 1.0f, rate = 0.0f; const int n = std::sscanf(kBeachTest, "%f,%f,%f", &h, &fw, &rate);
        ran += dt * rate / 60.0f;
        if (n >= 1) npc_hours = std::fmod(h + ran, 24.0f);
        if (n >= 2) npc_fair = fw;
    }
    {
        std::vector<glm::vec3> sites;
        if (eng.works_ && globe::current().home && !guest) for (const auto& unit:eng.works_->units)
            if (unit.job && unit.cones) sites.push_back(unit.hole);
        eng.npc_->set_street_conditions(eng.env_->ws.puddle,sites);
    }
    const auto* entry=eng.sys<CarSeatsSys>().car_entry_busy() && eng.centry_->local.guest>=0 ? &eng.centry_->local : nullptr;
    eng.npc_->local_player(eng.player_.position-glm::vec3(0,game::Player::kHalfExtents.y,0),eng.sys<RestSys>().seat_busy(),entry || eng.jeep_driving() || eng.jeep_ride_>=0);
    eng.npc_->sample_frame(eng.last_frame_dt_);
    eng.npc_->set_cold(std::clamp((8.f-eng.env_->temp_c)/12.f,0.f,1.f));
    eng.npc_->set_fair_weather(npc_fair);            // (few come to the beach in the rain)
    eng.npc_->set_regional(eng.sys<CharterSys>().seen(), globe::current().home);
    eng.npc_->set_time_of_day(npc_hours);            // (the commuters' day: npc/commute.h; the beach's: npc/beach_day.h)
    g_npc_hours = npc_hours;                     // (and what the beach's guests wear on the way home: npc_pose, engine/beach_dress.h)
    vibe::fn_part([&] {
    if (static const bool lg_beach = std::getenv("VIBE_LOG_BEACH") != nullptr; lg_beach && eng.frame_number_ % 120 == 0) {
        const npc::World::BeachCount bc = eng.npc_->beach_count();
        log::infof("[beach] %.2f h, fair %.2f: %d on the beach (%d sitting), %d on the way home, %d at home; %d of their cars in the world (%d driving)", npc_hours, npc_fair, bc.here, bc.sitting, bc.leaving, bc.away, bc.cars, bc.cars_driving);
        {   // (THE EVENING: the track, its beat, and what the bar's people do - dancing, at the counter, under the thatch, at the fires)
            const BeachPartyNow& P = eng.sys<BeachSys>().beach_party_now();
            int dance = 0, talk = 0, look = 0, sit = 0, walk = 0, cups = 0, all = 0;
            glm::vec3 sp(0.0f); eng.sys<BeachSys>().beach_sound_place(sp);
            for (const npc::View& v : eng.npc_views_) {
                if (v.hidden || v.kind != npc::Kind::Person || npc::dress_of(v.look) != npc::Dress::Beach || glm::distance(v.pos, sp) > 34.0f) continue;
                ++all; if (v.item & 15) ++cups;
                if (v.pose == npc::Pose::Sit) ++sit; else if (v.pose == npc::Pose::Walk) ++walk; else if (v.style == 13) ++dance; else if (v.style == 6) ++talk; else ++look;
            }
            log::infof("[beach] party %.2f h: %s%s%s, beat %.1f at %.1f bpm, level %.2f, energy %.2f; at the bar %d: %d dancing, %d talking, %d standing, %d sitting, %d walking; %d with a glass", npc_hours,
                       beachparty::slot_name(P.slot), P.title[0] ? " - " : "", P.title, P.beat.beats, double(P.beat.bpm), double(P.level), double(P.energy), all, dance, talk, look, sit, walk, cups);
        }
        // (... and who is on the quarter's terrace - the car park, the street: every person and car there, what it does)
        const float ty = places::home().origin("shoreside", glm::vec3(resi::kOriginX, resi::kOriginY, resi::kOriginZ)).y;
        for (const npc::View& v : eng.npc_views_)
            if (!v.hidden && std::abs(v.pos.y - ty) < 1.5f && v.pos.x > resi::kBox[0] - 20.0f && v.pos.x < resi::kBox[2] && v.pos.z < resi::kBox[1] + 40.0f && (npc::dress_of(v.look) == npc::Dress::Beach || v.kind == npc::Kind::Car))
                log::infof("[beach]   %s %d at %.1f %.1f: pose %d style %d act %d speed %.1f yaw %.2f", v.kind == npc::Kind::Car ? "car" : "person", int(v.id), v.pos.x, v.pos.z, int(v.pose), int(v.style), int(v.act), v.speed, v.yaw);
    }
    });
    // (the server module steps it - server::Server::step_npc; a client's only moves its clock)
    // VIBE_NPC_BRAIN=0: the brain (npc/brain.h) switched off - every agent in full detail every step, as before it
    // (the "before" of a before/after: VIBE_LOG_NPC_COST).
    if (static const bool brain_off = std::getenv("VIBE_NPC_BRAIN") && std::atoi(std::getenv("VIBE_NPC_BRAIN")) == 0; brain_off) eng.npc_->brain().set_on(false);
    auto& simulation = srv();
    if (!guest) simulation.attach(eng.npc_.get());
    if (!guest) simulation.set_time_of_day(npc_hours);
    jobs::FrameJobs traffic;
    jobs::run(traffic.group, [this, guest, &simulation, seconds = dt * kFast] {
        CPU_SCOPE("+npc-sim");
        if (!guest) simulation.step_npc(seconds);
        else for (float left = seconds; left > 1e-5f; left -= 0.1f) eng.npc_->update(std::min(left, 0.1f));      // (as Server::step_npc)
    });
    { glm::vec3 sp(0.0f); const bool there = eng.sys<BeachSys>().beach_sound_place(sp) && globe::current().home && !guest; const double ses = eng.net_ && eng.net_->role() != net::Role::Off && eng.net_->clock_known() ? eng.net_->session_ms() * 0.001 : -1.0;
      eng.sys<BeachSys>().beach_music_tick(eng.world_sound_.get(), there, sp, eng.player_.eye_position(), npc_hours, npc_fair, ses, dt); }      // (the bar's music: levels/city/code/beach_music.cpp)
    for (float& t : eng.npc_nodriver_) t = std::max(0.0f, t - dt);
    { CPU_SCOPE("+npc-sim-wait"); jobs::wait(traffic.group); }
    eng.sys<BeachSys>().beach_party_tick(dt);
    { CPU_SCOPE("+party"); eng.sys<PartySys>().party_tick(dt); }      // (the party centre: levels/city/code/party_centre.cpp)
    // VIBE_LOG_COMMUTE=1: the commuters' routes as they are planned, cars stuck, and every 600 frames a census
    if (static const bool lc = std::getenv("VIBE_LOG_COMMUTE") != nullptr; !eng.npc_->replica()) {
        const std::string cl = eng.npc_->commute_log();       // (taken every frame, logged or not)
        if (lc) {
            std::istringstream ls(cl);
            for (std::string line; std::getline(ls, line);) log::infof("%s", line.c_str());
            if (eng.frame_number_ % 600 == 0) {
                log::infof("%s", eng.npc_->commute_census().c_str());
                // (the models lent: to cars that move, to cars that stand - jeep.cpp npc_cars_place - and how many cars stand within 700 m)
                int lent[2] = { 0, 0 }, pool[2] = { 0, 0 }, stand = 0;
                for (const NpcCar& c : eng.npc_cars_) { ++pool[c.still ? 1 : 0]; if (c.agent >= 0) ++lent[c.still ? 1 : 0]; }
                for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Car && !v.hidden && v.pose == npc::Pose::Park && glm::distance(v.pos, eng.player_.eye_position()) < 700.0f) ++stand;
                log::infof("[commute] car models lent: %d of %d to cars that move, %d of %d to cars that stand; %d cars stand within 700 m", lent[0], pool[0], lent[1], pool[1], stand);
            }
        }
    }
    cost_step += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_step).count();
    if (eng.npc_->replica()) eng.npc_->views(eng.npc_views_);
    for (auto& c:eng.corpses_) if (c.fallen>=0 && eng.sys<InjurySys>().corpse_get_up(c,dt)) {
        eng.physics_->remove_ragdoll(c.rag);
        c.rag=0;
        c.fallen=-1;
        c.av.drawn=false;
    }
    if (!eng.npc_->replica()) eng.npc_->views(eng.npc_views_);
    if (globe::current().home) eng.npc_->ride_along(eng.sys<CharterSys>().seen(), eng.npc_views_);
    // No remote passengers or scripted occupants in a free-roam solo car.
    glm::mat4 passenger(1);
    bool seatAvailable=false;
    if (entry) {
        glm::vec3 entryLeft,entryRight; float entryLegs;
        seatAvailable=eng.sys<CarSeatsSys>().jeep_passenger_seat(entry->car_index,passenger,entryLeft,entryRight,entryLegs);
    } else if (eng.jeep_driving() && eng.jeep_ride_<0 && !eng.sys<StorySys>().story_active() && (!eng.net_ || eng.net_->role()==net::Role::Off || eng.net_->role()==net::Role::Solo)) {
        const auto car=std::find(eng.jeep_all_.begin(),eng.jeep_all_.end(),eng.jeep_);
        glm::vec3 left,right;
        float legs;
        seatAvailable=car!=eng.jeep_all_.end() && eng.sys<CarSeatsSys>().jeep_passenger_seat(int(car-eng.jeep_all_.begin()),passenger,left,right,legs)
            && glm::distance(glm::vec3(passenger[3]),eng.player_.position)>.55f;
    }
    eng.npc_->companion_ride(seatAvailable ? &passenger : nullptr,eng.npc_views_);
    if (entry && entry->guest==eng.npc_->companion_slot(true) && size_t(entry->guest)<eng.npc_views_.size()) {
        auto& v=eng.npc_views_[entry->guest];
        const auto& f=entry->passengerFrame;
        if (!f.seated) {
            v.pos=glm::vec3(entry->car->st.body*glm::vec4(f.feet,1));
            v.yaw+=f.yaw;
            v.speed=f.speed;
            v.pose=f.speed>.05f ? npc::Pose::Walk : npc::Pose::Stand;
            if (f.clip) {
                v.act=f.clip==1 ? npc::Act::CarEnter : npc::Act::CarExit;
                v.act_t=f.clip_k*npc::kActTime[int(v.act)];
            }
        }
    }
    eng.sys<CarSeatsSys>().people_entry(eng.npc_views_, dt);
    {
        const npc::View* performer=nullptr;
        static const bool muted=std::getenv("VIBE_NO_STREET_MUSIC") || std::getenv("VIBE_NO_BEACH_DANCE");
        if (!muted && !eng.sys<StorySys>().story_active() && !eng.sys<TalkSys>().talk_active())
            for (const auto& guest:eng.npc_views_) if (guest.civic.performing && !guest.hidden &&
                glm::distance(guest.pos,eng.player_.position)<25.f) { performer=&guest; break; }
        town_voice::performance(eng.world_sound_.get(),performer ? performer->pos+glm::vec3(0,1.55f,0) :
            glm::vec3(0),performer ? performer->civic.phase : -1.f);
    }
    if (eng.people_ && eng.world_sound_) {
        static_assert(int(ClipID::TennisFirst)-int(ClipID::FootballFirst)==football_audio::files);
        static_assert(int(ClipID::BoatIdle)-int(ClipID::TennisFirst)==tennis_audio::files);
        const auto ear=eng.player_.eye_position();
        const auto club=places::home().origin("sports",glm::vec3(1e6f));
        auto tennis_female=[](const npc::View& v) {
            const auto dress=uint8_t(npc::dress_of(v.look))|kDressSport|kDressCourt;
            return people_look(((uint32_t(v.id)<<8)|v.look)+1u,uint8_t(dress)).female;
        };
        eng.people_->tennis.tick(dt,ear,club,eng.npc_views_,tennis_female,[&](const tennis_audio::Event& e) {
            const float d=glm::distance(ear,e.at);
            eng.world_sound_->play_effect(ClipID(int(ClipID::TennisFirst)+e.file),e.at,e.gain,e.rate,
                                      d/343.f,17500.f/(1.f+d*.043f));
        });
        eng.people_->match_calls.advance(dt);
        auto female=[](const npc::View& v) {
            return people_look(((uint32_t(v.id)<<8)|v.look)+1u,kDressPitch|(v.seat&3)).female;
        };
        for (int i=0;i<2;++i) {
            auto& m=eng.people_->matches[i];
            const auto centre=club+glm::vec3(-44,.016f,i?55.5f:-12.f);
            m.pitch.tick(dt,ear,centre,i!=0,eng.npc_views_,female,[&](football_audio::Event e) {
                if (e.cue>=football_audio::Offer && !eng.people_->match_calls.accept(e.file)) return;
                const auto clip=ClipID(int(ClipID::FootballFirst)+e.file);
                if (e.cue==football_audio::Bed) {
                    if (m.ambience) eng.world_sound_->source_stop(m.ambience);
                    m.source=e.at;
                    m.ambience=eng.world_sound_->source_start(clip,{22.f,6200.f,e.range},false);
                    return;
                }
                const float d=glm::distance(ear,e.at);
                const float ref=e.cue==football_audio::Goal ? 15.f:e.cue==football_audio::Studs ? 3.f:7.f;
                const float level=e.cue>=football_audio::Offer ? .80f : 1.f;
                const float gain=e.gain*level*(1.f-glm::smoothstep(.68f*e.range,e.range,d))/std::sqrt(1.f+d*d/(ref*ref));
                const float rate=1.f+(m.pitch.random()-.5f)*(e.cue>=football_audio::Offer?.035f:.085f);
                eng.world_sound_->play_effect(clip,e.at,gain,rate,d/343.f,16500.f/(1.f+d*.034f));
            });
            if (m.ambience) {
                if (m.pitch.awake) eng.world_sound_->source_update(m.ambience,m.source,glm::vec3(0),.48f);
                else { eng.world_sound_->source_stop(m.ambience); m.ambience=0; }
            }
        }
    }
    // The arcade is a performance only. It never creates combat events.
    street_colony.tick(dt,eng.player_.eye_position(),eng.npc_views_,eng.rt_.water_level,
        [this](float x,float z) { return eng.sys<CarGroundSys>().people_ground(x,z); },
        [this](glm::vec3 from,glm::vec3 to) {return eng.sys<CustodySys>().sight_clear(from,to,.08f);});
    // VIBE_TEST_CAT=<x>,<z>,<yaw>,<coat 0..2>,<pose 0..2>: inspect the groom standing, sitting or walking in place.
    vibe::fn_part([&] {
    if (static const char* test=std::getenv("VIBE_TEST_CAT"); test) {
        float x,z,yaw;
        unsigned coat,action;
        if (std::sscanf(test,"%f,%f,%f,%u,%u",&x,&z,&yaw,&coat,&action)==5) {
            auto& cat=street_colony.cats[0];
            static float clock=0;
            clock+=dt;
            cat={};
            cat.active=true;
            cat.at=cat.goal=cat.home=glm::vec3(x,eng.sys<CarGroundSys>().people_ground(x,z),z);
            // The held camera normally cannot get closer than standing height.
            eng.player_.position.y=cat.at.y+.392f-eng.player_.eye_offset_y();
            eng.prev_player_position_.y=eng.player_.position.y;
            eng.current_frame_view_=eng.compute_frame_view();
            cat.rest=1.f;
            cat.yaw=yaw;
            cat.coat=coat%3;
            cat.clock=clock;
            cat.sit=action==1?1.f:0.f;
            cat.speed=action==2?.65f:0.f;
            cat.step=glm::fract(clock*cat.speed/.432f);
            static bool seen=false;
            if (!seen) log::infof("[cats] preview at %.3f %.3f %.3f",double(x),double(cat.at.y),double(z));
            seen=true;
        }
    }
    });
    // Stop the whole line when a player or pedestrian is in front of the
    // benches. Check everyone before emitting a cue, regardless of view order.
    vibe::fn_part([&] {
    {
        std::array<const npc::View*,6> guests{};
        size_t count=0;
        bool blocked=false;
        if (npc::gallery::open(npc_hours)) {
            for (size_t i=0;i<eng.npc_views_.size();++i) {
                const auto& guest=eng.npc_views_[i];
                if (guest.hidden || guest.kind!=npc::Kind::Person) continue;
                const auto p=guest.pos-gallery_origin;
                if (npc::gallery::downrange(p)) blocked=true;
                if (guest.style!=npc::gallery::style || guest.pose!=npc::Pose::Stand ||
                    guest.act!=npc::Act::None || !npc::gallery::at_bays(p)) continue;
                if (npc::mood_of(guest.mood)!=npc::Mood::Calm ||
                    (i<npc::kMaxViews && (eng.npc_gone_[i]>0.f || eng.npc_injury_[i].person(guest.id,guest.look)))) {
                    blocked=true;
                    continue;
                }
                if (count<guests.size()) guests[count++]=&guest;
            }
        }
        if (count) {
            blocked |= npc::gallery::downrange(eng.player_.position-gallery_origin);
            if (eng.mp_) for (const auto& a:eng.mp_->avatars)
                if (a.id && a.present && npc::gallery::downrange(glm::vec3(a.st.px,a.st.py,a.st.pz)-gallery_origin))
                    blocked=true;
        }
        gallery_session.step(dt,count!=0,blocked);
        for (size_t i=0;i<count;++i)
            if (gallery_session.fired(guests[i]->id))
                eng.sys<CombatSys>().play_rifle_shot(guests[i]->pos+glm::vec3(0,1.4f,0),false);
    }
    });
    // VIBE_LOG_CAR_SHOW=1: how evenly the cars are shown (npc/car_show.h) - every 5 s, per band of distance from the eye (to 300 m, to 900 m, beyond): the cars seen, the frames in which one went further than its pace allows (a LEAP: over 1.5 times its pace and half a metre), the largest
    vibe::fn_part([&] {
    if (static const bool lg = std::getenv("VIBE_LOG_CAR_SHOW") != nullptr; lg && dt > 0.0f) {
        static std::vector<glm::vec3> was; static std::vector<float> was_v; static std::vector<uint8_t> had;
        static int leaps[3] = { 0, 0, 0 }, seen[3] = { 0, 0, 0 }, frames = 0; static float worst[3] = { 0.0f, 0.0f, 0.0f }, t_acc = 0.0f; static int worst_id[3] = { -1, -1, -1 };
        if (was.size() < eng.npc_views_.size()) { was.resize(eng.npc_views_.size()); was_v.resize(eng.npc_views_.size(), 0.0f); had.resize(eng.npc_views_.size(), 0); }
        const glm::vec3 eye = eng.player_.eye_position();
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& v = eng.npc_views_[i];
            const bool on = v.kind == npc::Kind::Car && !v.hidden && v.pos.y > -1000.0f;
            if (on && had[i]) {
                const float far_m = glm::distance(v.pos, eye);
                const int b = far_m < 300.0f ? 0 : far_m < 900.0f ? 1 : 2;
                const float d = glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(was[i].x, was[i].z));
                ++seen[b];
                if (d > std::max(std::abs(v.speed), was_v[i]) * dt * 1.5f + 0.5f) { ++leaps[b]; if (d > worst[b]) { worst[b] = d; worst_id[b] = int(i); } }
            }
            had[i] = on ? 1 : 0; was[i] = v.pos; was_v[i] = std::abs(v.speed);
        }
        ++frames; t_acc += dt;
        if (t_acc >= 5.0f) {
            const npc::World::ShowCount sc = eng.npc_->show_count();
            log::infof("[carshow] %.1f s, %d frames: cars shown a frame to 300 m / to 900 m / beyond %d / %d / %d; leaps %d / %d / %d; the largest %.1f m (view %d) / %.1f m (view %d) / %.1f m (view %d); the world: %d begun anew, %d held a step, %d put at their place",
                       double(t_acc), frames, seen[0] / std::max(frames, 1), seen[1] / std::max(frames, 1), seen[2] / std::max(frames, 1), leaps[0], leaps[1], leaps[2],
                       double(worst[0]), worst_id[0], double(worst[1]), worst_id[1], double(worst[2]), worst_id[2], sc.begun, sc.held, sc.put);
            for (int b = 0; b < 3; ++b) { leaps[b] = seen[b] = 0; worst[b] = 0.0f; worst_id[b] = -1; }
            frames = 0; t_acc = 0.0f;
        }
    }
    });
    { CPU_SCOPE("+npc-feet");
    npc_feet_on_ground_impl(eng.npc_views_, dt, eng.player_.eye_position(), eng.physics_.get(), [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); },
                            [this](float x, float z, float stand, float ed) {      // (the land as drawn from close by: vk_engine/ground_close.h)
                                return ground_close(x, z, stand, eng.sample_terrain_height(x, z), eng.rt_.water_level, std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24), ed);
                            }); }

    // (shot or taken a moment ago, and this copy of the host's world has not heard yet)
    vibe::fn_part([&] {
    for (size_t i = 0; i < eng.npc_views_.size() && i < size_t(npc::kMaxViews); ++i) {
        auto& wound = eng.npc_injury_[i];
        const auto& walker=eng.npc_views_[i];
        if (walker.recovery.serial && eng.npc_->replica() && !walker.hidden && eng.npc_gone_[i]<=0 && !wound.hits) {
            const bool joining=wound.recovery_serial!=walker.recovery.serial;
            wound.follow(walker.id,walker.look,walker.recovery);
            if (joining && std::getenv("VIBE_LOG_HITS"))
                log::infof("[recover] %d joined recovery %u at %.2f s face %d side %.0f limp %.2f",
                    int(i),unsigned(walker.recovery.serial),walker.recovery.elapsed,int(walker.recovery.face),
                    wound.gait.side,wound.gait.rise.limp);
        }
        if (wound.active()) {
            const auto& person = eng.npc_views_[i];
            const float previous_quiet = wound.quiet;
            wound.tick(dt);
            if (person.kind == npc::Kind::Person) {
                if (!wound.person(person.id,person.look)) wound = {};
                const bool on_foot = wound.active() && !person.hidden && person.pose != npc::Pose::Sit;
                if (on_foot && wound.hits==1 && previous_quiet > 15.f && wound.quiet <= 15.f)
                    npc_reaction(eng.world_sound_.get(),person,reactions::Cue::Groan,
                                 person.pos+glm::vec3(0,glm::mix(1.48f,.4f,wound.prone()),0));
                if (on_foot) wound.travel(person.pos.x,person.pos.z,dt);
                else wound.tracking = false;
                eng.npc_->injury_pace(int(i),!on_foot ? 0.f : wound.reeling>0.f ? .01f : wound.gait.pace());
            }
        }
        if (eng.npc_gone_[i] <= 0.0f) continue;
        eng.npc_gone_[i] -= dt;
        npc::View& v = eng.npc_views_[i];
        v.hidden = true; v.car = npc::kNoCar; v.pos.y -= 20000.0f;
    }
    });
    { CPU_SCOPE("+npc-crowd"); npc_crowd_show(dt); }
    // THE AMBULANCES (medic_world.cpp, npc/medic.h): stepped as fast as the NPC world, their cars and
    // paramedics after its views (from npc::kMaxViews on), their stretchers
    // (none of these is at a hosted place: they are home's, and stand in home's coordinates)
    if (!guest) {
    { CPU_SCOPE("+npc-medic"); eng.sys<InjurySys>().medic_tick(dt, kFast); }
    eng.sys<InjurySys>().medic_views(eng.npc_views_);
    eng.sys<InjurySys>().medic_place_stretchers();
    // THE QUARRY'S LORRIES (quarry.cpp, npc/quarry.h): the same way, after the ambulances' views
    { CPU_SCOPE("+npc-quarry"); eng.sys<PowerStationSys>().quarry_tick(dt, kFast); }
    eng.sys<TownWorkSys>().vspace_check();                        // (VIBE_LOG_OVERLAP: vehicles whose outlines overlap - vehicle_space_world.cpp)
    eng.sys<PowerStationSys>().quarry_views(eng.npc_views_);
    // THE ROAD WORKS' TEAMS (works_world.cpp, npc/works.h): after the lorries' views
    { CPU_SCOPE("+npc-works"); eng.sys<TownWorkSys>().works_tick(dt, kFast); }
    eng.sys<TownWorkSys>().works_views(eng.npc_views_);
    eng.sys<RaceGameSys>().minigame_views(eng.npc_views_);            // (the race's drivers and pit crew: levels/city/code/race_game.cpp)
    eng.sys<StorySys>().story_people_views(eng.npc_views_);
    eng.sys<YachtsSys>().harbor_people_views(eng.npc_views_);      // (levels/city/code/harbor_life.cpp: who drives the port's machines)
    }
    // The hotel door team stays at the two posts and luggage carts.
    // Append after service vehicles so their network IDs never change.
    const auto hotel = places::home().origin("tower", glm::vec3(1768,66,4096));
    const bool hotelVisible = !guest && (glm::distance(eng.player_.position,hotel)<110.f || eng.sys<StorySys>().story_active() || solstice::room().nearby);
    vibe::fn_part([&] {
    if (hotelVisible) {
        hotel_cast::pad(eng.npc_views_,hotel_cast::first);
        auto staff = [&](float x, float z, float yaw, uint8_t look, bool porter) {
            npc::View v{};
            v.id = uint16_t(eng.npc_views_.size());
            v.kind = npc::Kind::Person;
            v.pose = porter ? npc::Pose::Work : npc::Pose::Stand;
            if (!porter) {
                v.style=npc::kStyleGuard;
                glm::vec3 aim;
                if (wanted_npc_aim(int(v.id),aim)) yaw=std::atan2(aim.x-hotel.x-x,hotel.z+z-aim.z);
            }
            v.car = npc::kNoCar;
            v.pos = v.aim = hotel + glm::vec3(x,.22f,z);
            v.look = look;
            v.yaw = yaw;
            eng.npc_views_.push_back(v);
        };
        staff(-27.65f, -2.35f, 1.8f, 2, false);
        staff(-27.65f,  2.35f, 1.3f, 5, false);
        staff(-24.6f, -4.1f, 0.f, 72, true);
        staff(-24.6f,  4.1f, 3.14159f, 73, true);
    }
    });
    if (!guest) solstice::room().guests(eng.npc_views_, solstice::room().alarm >= 0 ? eng.sys<TownWorkSys>().nav_query() : nullptr, dt);
    // Keep the lift approaches and the central path to the Garden clear.
    // Append after the story and lounge casts so their animation IDs stay stable.
    vibe::fn_part([&] {
    if (!eng.sys<StorySys>().story_active() && hotelVisible) {
        hotel_cast::pad(eng.npc_views_,hotel_cast::lobby);
        auto guest=[&](float x,float z,float yaw,uint8_t look,bool seated=false) {
            npc::View v{};
            v.id=uint16_t(eng.npc_views_.size());
            v.kind=npc::Kind::Person;
            v.car=npc::kNoCar;
            v.pos=v.aim=hotel+glm::vec3(x,seated?.78f:.22f,z);
            v.pose=seated ? npc::Pose::Sit : npc::Pose::Stand;
            v.style=seated ? 0 : uint8_t(look%3);
            v.look=look; v.yaw=yaw;
            eng.npc_views_.push_back(v);
        };
        guest(-57.52f,-3,1.57f,67); guest(-57.52f,3,1.57f,69);
        guest(-55.08f,-3,-1.57f,34);
        guest(-58.62f,29.3f,1.57f,70); guest(-58.62f,34.7f,1.57f,73);
        guest(-56.15f,29.3f,-1.57f,38); guest(-56.12f,34.75f,-1.57f,66);
        guest(-51.5f,37.7f,1.36f,37); guest(-50.25f,37.4f,-1.79f,75);
        guest(-44.15f,28.1f,1.57f,65,true); guest(-39.65f,28.1f,-1.57f,42,true);
        guest(-39.65f,37.21f,-1.57f,71,true);
        // Before the doors: two who have just met, three who are off to dinner, a couple and one more waiting for a taxi
        // at the kerb (x -21.75). Clear of the luggage carts, the ropes and the way to the passenger door.
        hotel_cast::pad(eng.npc_views_,hotel_cast::terrace);
        auto facing=[&](float x,float z,float tx,float tz,uint8_t look) { guest(x,z,std::atan2(tx-x,z-tz),look); };
        facing(-24.95f,9.25f,-24.05f,9.75f,34); facing(-24.05f,9.75f,-24.95f,9.25f,69);
        facing(-25.3f,-10.3f,-24.5f,-10.1f,39); facing(-24.25f,-9.55f,-24.8f,-10.4f,72); facing(-24.4f,-10.95f,-24.7f,-10.0f,41);
        facing(-22.75f,13.1f,-15.f,11.4f,36); facing(-22.8f,13.95f,-15.f,12.6f,44);
        facing(-22.7f,-14.6f,-15.f,-16.8f,67);
    }
    });
    if (!guest) {
    solstice::room().cast.update(eng.npc_views_,dt,hotelVisible);
    eng.sys<PartySys>().party_people_views(eng.npc_views_, dt);      // (the party centre's guests and staff: after the hotel's, whose numbers they never move)
    eng.sys<OutdoorSys>().outdoor_people(eng.npc_views_);              // (who is aboard and about: places/outdoor.cpp)
    eng.sys<PowerStationSys>().quarry_place_loads();
    eng.sys<TownWorkSys>().works_place();
    }
    cast_lineup(int(eng.frame_number_), eng.player_.position - glm::vec3(0.0f, 0.9f, 0.0f), eng.player_.yaw, eng.npc_views_);      // (VIBE_TEST_LINEUP: people/cast_lineup.cpp)
    road_fit_log(eng.npc_views_);      // (VIBE_LOG_ROADFIT: medic_world.cpp)
    views_overlap_check(eng.npc_views_, eng.player_.eye_position());      // (VIBE_LOG_OVERLAP_DRAWN: vehicle_space_world.cpp)
    { CPU_SCOPE("+npc-cars"); eng.sys<CarStreamSys>().npc_cars_place(eng.npc_views_, dt, kFast); }
    { CPU_SCOPE("+npc-hits"); npc::cost::Scope cs_(npc::cost::Hits); eng.sys<CarCrashSys>().car_hits_tick(dt); }                     // (cars that strike people: car_hits.cpp)
    // VIBE_LOG_NPC_SMOOTH=1: how evenly the NPC cars' drawn bodies move (2026-12-01, "the ambulances and the
    // lorries move in steps"): per shown car that drives, the drawn speed (the body's ground-plan move over the
    // VIBE_LOG_PILE=1 (2026-12-04, "a car parked with dozens of people inside"): every 5 s, every car of the
    // views that has more than one person in a seat, or three or more people standing within its outline.
    if (static const bool lp = std::getenv("VIBE_LOG_PILE") != nullptr; lp && eng.frame_number_ % 300 == 0) {
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& c = eng.npc_views_[i];
            if (c.kind != npc::Kind::Car || c.hidden) continue;
            int seat[4] = { 0, 0, 0, 0 }, on = 0;
            for (const npc::View& p : eng.npc_views_) {
                if (p.kind != npc::Kind::Person) continue;
                if (p.hidden) { if (p.car == i) ++seat[p.seat & 3]; }
                else if (glm::distance(glm::vec2(p.pos.x, p.pos.z), glm::vec2(c.pos.x, c.pos.z)) < 1.6f && std::abs(p.pos.y - c.pos.y) < 3.0f) ++on;
            }
            if (seat[0] > 1 || seat[1] > 1 || seat[2] > 1 || on >= 3)
                log::infof("[pile] car %d (look %d, pose %d) at %.0f %.0f %.0f: seats %d %d %d, %d on foot inside its outline", int(i), int(c.look), int(c.pose), c.pos.x, c.pos.y, c.pos.z, seat[0], seat[1], seat[2], on);
        }
    }
    // VIBE_LOG_STUCK=1 (2026-12-04, "cars stuck inside the exit ramp at the big interchange"): every NPC car shown
    // that (a) has stood for 40 s (said every 30 s while it stands: where, on which road, how far its height is
    // from the road's surface there), or (b) moves on a ramp or a road more than 0.5 m over or under its surface.
    vibe::fn_part([&] {
    if (static const bool ls = std::getenv("VIBE_LOG_STUCK") != nullptr; ls && highway::ready()) {
        struct St { float stand = 0.0f, said = 0.0f, off_said = 0.0f; glm::vec3 at{0.0f}; };
        static std::vector<St> st;
        if (st.size() < eng.npc_views_.size()) st.resize(eng.npc_views_.size());
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& c = eng.npc_views_[i];
            St& S = st[i];
            if (c.kind != npc::Kind::Car || c.hidden) { S = St{}; continue; }
            const bool still = glm::distance(S.at, c.pos) < 0.6f;
            if (!still) { S.at = c.pos; S.stand = 0.0f; S.said = 0.0f; } else S.stand += dt;
            float rh = 0.0f, d = 0.0f, h = 0.0f, sm = 0.0f; int line = -1;
            const bool ramp = highway::ramp_at(c.pos.x, c.pos.z, 1.0f, rh);
            const bool road = highway::nearest(c.pos.x, c.pos.z, 30.0f, d, h, sm, line);
            const int on = highway::on_line(c.pos.x, c.pos.z, c.pos.y);
            // (the surface it should be on: the ramp's when that is the nearer in height, else the road's)
            float surf = road ? h : c.pos.y;
            if (ramp && (!road || std::abs(rh - c.pos.y) < std::abs(surf - c.pos.y))) surf = rh;
            const float off = c.pos.y - surf;
            S.off_said = std::max(0.0f, S.off_said - dt);
            if (!still && (ramp || (road && std::abs(d) < 5.5f)) && std::abs(off) > 0.5f && S.off_said <= 0.0f) {
                S.off_said = 5.0f;
                log::infof("[stuck] car %d (look %d, style %d) MOVES %.1f m/s at %.1f %.2f %.1f: %+.2f m off the surface (ramp %d at %.2f, road line %d at %.2f, %.1f m from its middle, on_line %d)", int(i), int(c.look), int(c.style), double(c.speed), c.pos.x, c.pos.y, c.pos.z, double(off), int(ramp), double(rh), line, double(h), double(d), on);
            }
            if (S.stand >= 40.0f && S.stand - S.said >= 30.0f) {
                S.said = S.stand;
                int riders = 0;
                for (const npc::View& p : eng.npc_views_) if (p.kind == npc::Kind::Person && p.hidden && p.car == i) ++riders;
                log::infof("[stuck] car %d (look %d, style %d, %d inside) STANDS %.0f s at %.1f %.2f %.1f yaw %.2f: %+.2f m off the surface (ramp %d at %.2f, road line %d at %.2f, %.1f m from its middle, on_line %d)", int(i), int(c.look), int(c.style), riders, double(S.stand), c.pos.x, c.pos.y, c.pos.z, double(c.yaw), double(off), int(ramp), double(rh), line, double(h), double(d), on);
            }
        }
    }
    });
    // (2026-12-12: npc_cars_place and road_fit_log stood here a SECOND time - two changes each added the call. Placed twice a
    //  frame every bus's and car's "last frame's place" was this frame's: no motion of its own in its motion vectors, so a
    //  bus seen from inside while it drives was blurred and smeared as the land that rushes by, and wheels spun twice as fast)
    // VIBE_LOG_NPC_SMOOTH=1: how evenly the NPC cars' drawn bodies move (2026-12-01, "the ambulances and the
    // lorries move in steps"): per shown car that drives, the drawn speed (the body's ground-plan move over the
    // frame's dt) over 120 frames - its mean, spread (std / mean) and least and most; a car in steps has a
    // spread near 1 or more and frames that do not move at all.
    vibe::fn_part([&] {
    if (static const bool ls = std::getenv("VIBE_LOG_NPC_SMOOTH") != nullptr; ls && dt > 1e-4f) {
        struct Acc { int agent = -1; glm::vec2 last{0.0f}; double s = 0.0, ss = 0.0; float lo = 1e9f, hi = 0.0f; int n = 0; };
        static std::vector<Acc> acc;
        acc.resize(eng.npc_cars_.size());
        for (size_t k = 0; k < eng.npc_cars_.size(); ++k) {
            const NpcCar& c = eng.npc_cars_[k]; Acc& A = acc[k];
            const glm::vec2 p(c.last.x, c.last.z);          // (where npc_cars_place put the body this frame: its view's place)
            const bool drives = c.agent >= 0 && size_t(c.agent) < eng.npc_views_.size() && eng.npc_views_[size_t(c.agent)].pose == npc::Pose::Drive && std::abs(eng.npc_views_[size_t(c.agent)].speed) > 2.0f;
            if (c.agent != A.agent || !drives) { A = Acc(); A.agent = drives ? c.agent : -1; A.last = p; continue; }
            const float v = glm::distance(p, A.last) / dt;
            A.last = p; A.s += v; A.ss += double(v) * v; A.lo = std::min(A.lo, v); A.hi = std::max(A.hi, v); ++A.n;
        }
        if (eng.frame_number_ % 120 == 0) {
            for (size_t k = 0; k < acc.size(); ++k) {
                Acc& A = acc[k];
                if (A.n < 30) continue;
                const npc::View& v = eng.npc_views_[size_t(A.agent)];
                const double m = A.s / A.n, sd = std::sqrt(std::max(0.0, A.ss / A.n - m * m));
                const int kind = npc::car_kind(v.look);
                log::infof("[npc-smooth] car %d (%s) at %.0f m: drawn speed mean %.2f m/s, spread %.3f, least %.2f, most %.2f over %d frames (its speed %.1f)", A.agent,
                           kind == npc::kAmbulance ? "ambulance" : kind == npc::kTipper ? "tipper" : (v.style & npc::kCarBus) ? "bus" : "car",
                           double(glm::distance(v.pos, eng.player_.eye_position())), m, m > 1e-3 ? sd / m : 0.0, double(A.lo), double(A.hi), A.n, double(v.speed));
                const int agent = A.agent; A = Acc(); A.agent = agent; A.last = glm::vec2(eng.npc_cars_[k].last.x, eng.npc_cars_[k].last.z);
            }
        }
    }
    });
    eng.sys<CarSeatsSys>().police_place(dt);                          // (the police cars' light bars and sirens; VIBE_LOG_TRAFFIC - jeep.cpp)
    {
        const auto t_pose = std::chrono::steady_clock::now();
        { CPU_SCOPE("+npc-pose"); npc_pose(dt); }
        cost_pose += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_pose).count();
    }
    npc_dying_pose(dt);                    // (blood_update: frame.cpp, every frame whatever the NPC world does)
    // VIBE_LOG_NPC_FLOAT=1 (2026-11-30; 2026-12-04 rewritten after "i still see sometimes people floating a bit above
    // the ground. like 10 or 20 cm"): every 300 frames, for everybody shown who stands or walks, the height of the
    // feet (where the body is placed) over WHAT IS DRAWN UNDER THEM - the higher of the ground as drawn from close by
    // (ground_drawn: every octave and the close relief) and the top of a solid thing within a step of the feet (a
    // slab, a pavement, a floor: a ray down through the physics world). A line each for those more than 4 cm off,
    // naming the class: `land` (on the terrain) or `floor` (on something built), `home` (inside the home tile) or
    // `away`; then the count and the worst of each class.
    // =walk (2026-12-10, "NPCs sometimes walk inside the ground"): instead, EVERY frame, everybody who walks within 60 m of
    // the eye; every 600 frames one line - how many looks, the mean distance of the feet from what is under them, the
    // lowest and the highest - and from the start. VIBE_NO_PATH_FLOOR=1 walks the navmesh paths as before, to compare.
    struct WalkOff { long n = 0; double sum = 0.0; float lo = 0.0f, hi = 0.0f; };
    static WalkOff wk, wk_all;
    static const bool walk_only = [] { const char* e = std::getenv("VIBE_LOG_NPC_FLOAT"); return e && std::string(e) == "walk"; }();
    if (walk_only && eng.frame_number_ % 600 == 599 && wk.n) {
        wk_all.n += wk.n; wk_all.sum += wk.sum; wk_all.lo = std::min(wk_all.lo, wk.lo); wk_all.hi = std::max(wk_all.hi, wk.hi);
        log::infof("[npc-float] walkers within 60 m: %ld looks, mean %.3f m off, lowest %+.3f, highest %+.3f; since the start %ld looks, mean %.3f, lowest %+.3f, highest %+.3f",
                   wk.n, wk.sum / double(wk.n), double(wk.lo), double(wk.hi), wk_all.n, wk_all.sum / double(wk_all.n), double(wk_all.lo), double(wk_all.hi));
        wk = WalkOff{};
    }
    vibe::fn_part([&] {
    if (static const bool lf = std::getenv("VIBE_LOG_NPC_FLOAT") != nullptr; lf && (walk_only || eng.frame_number_ % 300 == 0)) {
        const auto ground_drawn = [&](float x, float z) { const float h = eng.sample_terrain_height(x, z); return h + std::max(0.0f, raymarch_ground_relief(x, z, h, eng.rt_.water_level)); };
        struct Cls { int n = 0, off = 0; float lo = 0.0f, hi = 0.0f; };
        Cls cls[4];
        const char* cname[4] = { "land home", "land away", "floor home", "floor away" };
        vibe::fn_part([&] {
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            const npc::View& v = eng.npc_views_[i];
            if (v.kind != npc::Kind::Person || v.hidden || (v.pose != npc::Pose::Walk && v.pose != npc::Pose::Stand)) continue;
            if (glm::distance(v.pos, eng.player_.eye_position()) > 120.0f) continue;
            const float drawn = eng.sys<CarGroundSys>().people_ground(v.pos.x, v.pos.z), relief = ground_drawn(v.pos.x, v.pos.z) - eng.sample_terrain_height(v.pos.x, v.pos.z);      // (what people stand on - the land WITHOUT its close relief, as the player, and the paved places; the relief drawn over it is named apart)
            float floor_y = -1e9f;
            if (eng.physics_) {
                const PhysicsWorld::RayHit h = eng.physics_->raycast(v.pos + glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 1.2f);
                if (h.hit && h.distance > 0.03f && !h.dynamic) floor_y = h.position.y;
            }
            const bool on_floor = floor_y > drawn + 0.03f && (!walk_only || floor_y - v.pos.y <= npc::kStepUp);      // (=walk: furniture he brushes - a sunbed's end, 0.43 m - is not his floor)
            // (2026-12-04, second round: on open land, against the land AS DRAWN from close by under the middle of
            //  the body - ground_close.h; the feet rest on the mean under the footprint, so single stones show here)
            const float ed = glm::distance(v.pos, eng.player_.eye_position());
            const float seen = ground_close(v.pos.x, v.pos.z, drawn, eng.sample_terrain_height(v.pos.x, v.pos.z), eng.rt_.water_level, std::clamp(eng.rt_.terrain_raymarch_octaves, 4, 24), ed);
            const float under = on_floor ? floor_y : (seen > kGroundNotLand * 0.5f && ed < 60.0f ? seen : drawn), d = v.pos.y - under;
            const bool home = std::abs(v.pos.x) < 1022.0f && std::abs(v.pos.z) < 1022.0f;
            if (walk_only) {
                if (v.pose == npc::Pose::Walk && ed < 60.0f) {
                    ++wk.n; wk.sum += std::abs(d); wk.lo = std::min(wk.lo, d); wk.hi = std::max(wk.hi, d);
                    if (std::abs(d) > 0.10f && eng.frame_number_ % 15 == 0)
                        log::infof("[npc-float] walker %zu at (%.2f, %.3f, %.2f) %+.3f m: people_ground %.3f, solid top %.3f, close land %.3f, terrain %.3f, formula %.3f; %s", i, v.pos.x, v.pos.y, v.pos.z, double(d),
                                   double(drawn), double(floor_y), double(seen), double(eng.sample_terrain_height(v.pos.x, v.pos.z)), double(world_ground_height(v.pos.x, v.pos.z, eng.rt_.water_level, 9)), eng.npc_ ? eng.npc_->walk_state(int(i)).c_str() : "");
                }
                continue;
            }
            Cls& c = cls[(on_floor ? 2 : 0) + (home ? 0 : 1)];
            ++c.n; c.lo = std::min(c.lo, d); c.hi = std::max(c.hi, d);
            if (std::abs(d) > 0.04f) {
                ++c.off;
                log::infof("[npc-float] person %zu (%s, pose %d style %d) at (%.1f, %.3f, %.1f): feet %+.3f m over what is under them (ground people stand on %.3f, solid top %.3f, close relief drawn there %.3f, 9-octave land %.3f)",
                           i, cname[(on_floor ? 2 : 0) + (home ? 0 : 1)], int(v.pose), int(v.style), v.pos.x, v.pos.y, v.pos.z, double(d), double(drawn), double(floor_y > -1e8f ? floor_y : 0.0f),
                           double(relief), double(world_ground_height(v.pos.x, v.pos.z, eng.rt_.water_level, 9)));
            }
        }
        });
        for (int k = 0; k < 4; ++k)
            if (cls[k].n) log::infof("[npc-float] %s: %d of %d more than 4 cm off; lowest %+.3f, highest %+.3f m", cname[k], cls[k].off, cls[k].n, double(cls[k].lo), double(cls[k].hi));
    }
    });
    // VIBE_TEST_NPC_KILL=<frame>[,<skip>[,<first zone>]]: optionally cycle
    // through the actual posed hit capsules of the six closest bodies.
    vibe::fn_part([&] {
    if (static const char* tk = std::getenv("VIBE_TEST_NPC_KILL"); tk) {
        int at = 0, skip = 0, first = 0; std::sscanf(tk, "%d,%d,%d", &at, &skip, &first);
        if (int(eng.frame_number_) == at) {
            std::vector<std::pair<float, int>> who;
            for (const MpAvatar& a : eng.npc_bodies_) if (a.present && a.id >= 1 && a.id <= uint32_t(npc::kMaxViews) && a.id <= eng.npc_views_.size() && !eng.npc_views_[a.id - 1].hidden) who.push_back({ glm::distance(a.eye, eng.current_frame_view_.eye_pos), int(a.id) - 1 });
            std::sort(who.begin(), who.end());
            int tested = 0;
            for (size_t i = size_t(skip); i < who.size() && tested < 6; ++i) {
                const npc::View& v = eng.npc_views_[size_t(who[i].second)];
                glm::vec3 target = v.pos + glm::vec3(0.0f, v.pose == npc::Pose::Sit ? 0.45f : 1.25f, 0.0f);
                bodyhit::Site site;
                if (first>=1 && first<=int(bodyhit::Zone::RightFoot)) {
                    for (const auto& a : eng.npc_bodies_) if (a.present && a.id==unsigned(v.id)+1) {
                        bodyhit::Shape shape;
                        if (!eng.sys<BodySys>().avatar_shape(a,shape)) break;
                        const int zone=1+(first-1+tested)%int(bodyhit::Zone::RightFoot);
                        const auto& part=shape.parts[zone];
                        target=(part.a+part.b)*.5f;
                        site.zone=bodyhit::Zone(zone);
                        break;
                    }
                    // Hidden and distant bodies may have no joint rows. Never
                    // substitute a chest hit in a test of a specific limb.
                    if (site.zone==bodyhit::Zone::None) continue;
                }
                ++tested;
                log::infof("[npc] test: person %d (pose %d style %d, speed %.1f) at %.1f m", who[i].second, int(v.pose), int(v.style), v.speed, double(who[i].first));
                eng.sys<InjurySys>().npc_hit(who[i].second,target,glm::normalize(target-eng.current_frame_view_.eye_pos),false,site);
            }
        }
    }
    });
    // VIBE_SHOT_FRAMES=<f>,<f>,...: a picture at each of those frames besides the --screenshot one - <shot>_f<f>.png (a fall,
    // frame by frame, in one run)
    if (static const char* sf = std::getenv("VIBE_SHOT_FRAMES"); sf && !eng.opts_.screenshot_path.empty()) {
        for (const char* q = sf; q && *q; q = std::strchr(q, ','), q = q ? q + 1 : q)
            if (std::atoi(q) == int(eng.frame_number_)) {
                const std::string& p = eng.opts_.screenshot_path;
                const size_t dot = p.rfind('.');
                eng.pending_screenshot_path_ = p.substr(0, dot) + "_f" + std::to_string(eng.frame_number_) + (dot == std::string::npos ? std::string(".png") : p.substr(dot));
            }
    }
    // VIBE_TEST_CAR_KILL=<frame>: at that frame the car being driven nearest the eye is wrecked where it
    // is - tests of how the others get past it (npc/commute.cpp PASSING WHAT STANDS FOR GOOD).
    if (static const int ck = std::getenv("VIBE_TEST_CAR_KILL") ? std::atoi(std::getenv("VIBE_TEST_CAR_KILL")) : -1; ck >= 0 && int(eng.frame_number_) == ck && eng.npc_ && !eng.npc_->replica()) {
        int best = -1; float bd = 1e9f;
        // The views appended for service vehicles have no World::kill target.
        for (size_t i = 0; i < std::min(eng.npc_views_.size(), size_t(npc::kMaxViews)); ++i) {
            const npc::View& v = eng.npc_views_[i];
            if (v.kind != npc::Kind::Car || v.hidden || v.pose != npc::Pose::Drive) continue;
            const float d = glm::distance(v.pos, eng.current_frame_view_.eye_pos);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best >= 0) { const bool ok = eng.npc_->kill(best); log::infof("[npc] test: car %d at (%.0f, %.0f), %.0f m off, wrecked: %s", best, eng.npc_views_[size_t(best)].pos.x, eng.npc_views_[size_t(best)].pos.z, double(bd), ok ? "yes" : "no"); }
    }
    // VIBE_NPC_CAM=<who>[,<metres>[,<degrees>[,<height>]]]: the eye is put beside somebody and
    // stays with them (tests and captures; use it with VIBE_TEST_HOLD). <who>: bar, table (eat,
    // talk), counter, bartender, look, pair (walking companions), walk or walk<0..7> (the way of walking), run, driver (a car that
    // drives), car<k> (a driving car of kind k, npc/car_kinds.h), mh<k> (somebody on foot drawn as the cast's identity k), bus (the shuttle bus), desk, point, group, watch, tech (the pavilion's and the pad's people), id<n>
    // (w-<who>: a woman who fits - the builds' captures, player_body.cpp people_look.) The
    // nearest to where the game started that fits. <degrees>: 0 looks them
    // in the face, 90 from their right side, 180 from behind; <height> above their feet.
    // A fifth number, <aim>: the height over the feet the eye looks at (default 1.05, sitting
    // 0.95; 1.6 for a face close up).
    // VIBE_NPC_CAM_AT=<frame>:<spec>;<frame>:<spec>..: from each frame the eye is with that VIBE_NPC_CAM spec (several people
    // in one run: a guard, then an officer ...; 2026-12-10, agent "cops")
    static std::string cam_spec;
    const char* nc = std::getenv("VIBE_NPC_CAM");
    bool spec_changed = false;
    if (static const char* at = std::getenv("VIBE_NPC_CAM_AT"); at) {      // VIBE_NPC_CAM_AT=<frame>:<spec>;<frame>:<spec>..: VIBE_NPC_CAM specs by frame (several people in one run)
        std::string cur; std::stringstream ss(at); std::string t;
        while (std::getline(ss, t, ';')) { const size_t c = t.find(':'); if (c != std::string::npos && int(eng.frame_number_) >= std::atoi(t.c_str())) cur = t.substr(c + 1); }
        if (cur != cam_spec) { cam_spec = cur; spec_changed = true; }
        nc = cam_spec.empty() ? nc : cam_spec.c_str();
    }
    if (nc) {
        char who[32] = { 0 }; float dist = 3.0f, ang = 35.0f, up = 1.45f, aim = -1.0f;
        std::sscanf(nc, "%31[^,],%f,%f,%f,%f", who, &dist, &ang, &up, &aim);
        // VIBE_NPC_CAM_MOVE=<degrees a second>,<metres a second>,<from frame>[,<metres a second up>]: from that
        // frame the eye goes round them, comes closer (negative) or backs off, rises (captures)
        if (static const char* mv = std::getenv("VIBE_NPC_CAM_MOVE"); mv) {      // VIBE_NPC_CAM_MOVE=<deg/s>,<m/s>,<from frame>[,<m/s up>]: the VIBE_NPC_CAM eye moves (captures)
            float da = 0.0f, dd = 0.0f, from = 0.0f, du = 0.0f;
            std::sscanf(mv, "%f,%f,%f,%f", &da, &dd, &from, &du);
            const float t = std::max(float(eng.frame_number_) - from, 0.0f) / 60.0f;
            ang += da * t; dist = std::max(dist + dd * t, 0.4f); up += du * t;
        }
        const bool woman = std::strncmp(who, "w-", 2) == 0;
        const bool heavy = std::strncmp(who, "h-", 2) == 0;      // (h-<who>: a man of the heavy build - the limb guard's captures)
        const std::string w(woman || heavy ? who + 2 : who);
        static int held = -1;
        if (spec_changed) held = -1;
        // VIBE_TEST_NPC_INJURY=first,second[,height[,zone]] hits the camera subject twice. A zone traces to the animated part.
        static const char* wound_test = std::getenv("VIBE_TEST_NPC_INJURY");
        auto fits = [&](const npc::View& v) {
            if (wound_test && held >= 0 && held < npc::kMaxViews && v.id == held &&
                !v.hidden && eng.npc_injury_[held].person(v.id,v.look)) return true;
            if (woman && (v.kind != npc::Kind::Person || !people_look(((uint32_t(v.id)) << 8 | uint32_t(v.look)) + 1u, uint8_t(npc::dress_of(v.look))).female)) return false;
            if (heavy && (v.kind != npc::Kind::Person || eng.sys<BodySys>().people_body_build(((uint32_t(v.id)) << 8 | uint32_t(v.look)) + 1u, uint8_t(npc::dress_of(v.look))) != 2)) return false;
            if (w == "carin" || w == "carout") return v.kind == npc::Kind::Person && eng.sys<CarSeatsSys>().people_entering(v.id) == (w == "carin" ? 1 : 2) && glm::distance(v.pos, eng.player_.position) < 250.0f;      // (somebody getting into or out of a car: the eye stands beside that car)
            if (v.kind == npc::Kind::Car && w == "bus") return (v.style & npc::kCarBus) != 0 && !v.hidden;     // (the shuttle bus, moving or at a stop)
            // (the car the eye is with stays the one, also once its driver was shot and it rolls to a stop)
            if (v.kind==npc::Kind::Car && (w=="mp" || w=="armour"))
                return !v.hidden && (v.style & npc::kCarPolice) &&
                    v.look==(w=="mp" ? npc::kMilitaryLook : npc::kArmourLook);
            if (v.kind == npc::Kind::Car && w == "driver" && held >= 0 && size_t(held) < eng.npc_views_.size() && &v == &eng.npc_views_[size_t(held)]) return !v.hidden;
            if (v.kind == npc::Kind::Car) return v.pose == npc::Pose::Drive && std::abs(v.speed) > 3.0f && (w == "driver" || (w.rfind("car", 0) == 0 && w.size() > 3 && npc::car_kind(v.look) == std::atoi(w.c_str() + 3)) || (w == "police" && (v.style & npc::kCarPolice)) || (w == "passing" && (v.style & npc::kCarOvertaking)));
            if (v.hidden) return false;
            if (w.rfind("id", 0) == 0) return int(v.id) == std::atoi(w.c_str() + 2);
            // (mh<k>: somebody on foot drawn as the cast's identity k - assets/people_mh/cast.txt; 2026-12-10, agent "shoulder")
            if (w.size() > 2 && w.rfind("mh", 0) == 0 && std::isdigit(static_cast<unsigned char>(w[2])))
                return v.kind == npc::Kind::Person && v.car == npc::kNoCar && v.pose != npc::Pose::Sit && people_look(((uint32_t(v.id)) << 8 | uint32_t(v.look)) + 1u, uint8_t(npc::dress_of(v.look))).mh == std::atoi(w.c_str() + 2);
            if (w == "bartender") return v.kind == npc::Kind::Person && (v.pose == npc::Pose::Stand || v.pose == npc::Pose::Work) && v.style == 12;    // (the beach bar's: face close-ups, VIBE_FACE_CAM)
            // (somebody at work by his clothes: the shops' staff, a technician - wear.txt `shop`, `tech`)
            if (w == "clerk") return v.kind == npc::Kind::Person && v.car == npc::kNoCar && npc::is_shop_staff(uint8_t(v.look));
            if (w == "cup") return v.kind == npc::Kind::Person && v.pose == npc::Pose::Stand && v.item == uint8_t(npc::Item::Cup) && (v.id == held || std::abs(v.speed) < 0.1f);      // (somebody with a cup in his hand)
            if (w == "technician") return v.kind == npc::Kind::Person && v.car == npc::kNoCar && npc::dress_of(v.look) == npc::Dress::Technician;
            if (w == "worker") return v.kind == npc::Kind::Person && v.car == npc::kNoCar && npc::dress_of(v.look) == npc::Dress::Worker;
            if (v.act != npc::Act::None) return false;
            if (w == "bar") return v.pose == npc::Pose::Sit && v.style == 1;
            if (w == "table") return v.pose == npc::Pose::Sit && (v.style == 2 || v.style == 3);
            if (w == "eat") return v.pose == npc::Pose::Sit && v.style == 2;
            if (w == "talk") return v.pose == npc::Pose::Sit && v.style == 3;
            if (w == "counter") return v.pose == npc::Pose::Work && v.style == 1;
            if (w == "look") return v.pose == npc::Pose::Stand && v.style > 0 && v.style < 5;
            if (w.rfind("seat", 0) == 0) return v.pose == npc::Pose::Sit && v.style == 0 && !on_bus(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_) && (w.size() == 4 || (chat_mate(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_) >= 0 && int(v.id % 4) == std::atoi(w.c_str() + 4)));      // (a plain chair or bench; seat<k>: with company, the id's last two bits k)
            if (w == "desk") return v.pose == npc::Pose::Sit && v.style == 4;
            if (w == "sunbed") return v.pose == npc::Pose::Sit && v.style == 5;        // (lying on a sunbed / on a towel: the beach)
            if (w == "towel") return v.pose == npc::Pose::Sit && v.style == 6;
            if (w == "point") return v.pose == npc::Pose::Stand && v.style == 5;
            if (w == "group") return v.pose == npc::Pose::Stand && v.style == 6;
            if (w == "dance") return v.pose == npc::Pose::Stand && v.style == 13;      // (the beach bar's dance floor)
            if (w == "dj") return v.pose == npc::Pose::Stand && v.style == partyplay::kDj;      // (the club's DJ: dj,1.35,15,1.85,1.1 looks down on the hands)
            if (w.rfind("club", 0) == 0) return v.pose == npc::Pose::Stand && v.style == partyplay::kDance && (w.size() == 4 || int(v.id % 8) == std::atoi(w.c_str() + 4));      // (club<k>: a dancer of the club, the id's last three bits k)
            if (w == "group2" && v.pose == npc::Pose::Stand && v.style == 6) {      // (one of a group: another stands within reach - the bar's groups)
                int near_ones = 0;
                for (const npc::View& o : eng.npc_views_) if (&o != &v && o.kind == npc::Kind::Person && !o.hidden && o.pose == npc::Pose::Stand && o.style == 6 && glm::distance(o.pos, v.pos) < barcrowd::kGroupReach) ++near_ones;
                return near_ones >= 2;
            }
            if (w == "watch") return v.pose == npc::Pose::Stand && v.style == 7;
            if (w == "tech") return v.pose == npc::Pose::Work && v.style == 0 && v.car == npc::kNoCar && glm::distance(v.pos, eng.launch_pad_) < 120.0f;
            if (w == "wait") return v.pose == npc::Pose::Stand && v.style == 0;          // (at a bus stop)
            if (w == "run") return v.pose == npc::Pose::Run;
            if (w == "jog") return v.pose == npc::Pose::Run && npc::dress_of(v.look) != npc::Dress::Soldier && !npc::armed::armed_now(v);      // (a jogger, somebody who runs for a bus)
            if (w == "hiker") return v.kind == npc::Kind::Person && !v.hidden && npc::is_hiker(v.look);      // (somebody on a trail: THE HIKERS)
            if (w == "homeward") return v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Walk && v.id < npc::kMaxViews && g_bd_look[v.id] >= 0 && g_bd_state[v.id].street;      // (a beach day guest on the way home in street clothes: engine/beach_dress.h)
            if (w == "guard") return v.style == npc::kStyleGuard && npc::dress_of(v.look) == npc::Dress::Soldier && v.car == npc::kNoCar;      // (a guard at his post: ARMED GUARDS)
            if (w == "officer") return npc::is_police(v.look) && v.car == npc::kNoCar && v.pose != npc::Pose::Sit;      // (a police officer on foot)
            if (w == "armed") return npc::armed::armed_now(v);
            if (w=="pair") return v.pose==npc::Pose::Walk &&
                (v.pedestrian.intent==npc::social::Intent::Together || v.civic.reaction==npc::town::Reaction::Pair);
            if (w.rfind("walk", 0) == 0) return v.pose == npc::Pose::Walk && std::abs(v.speed) > 0.3f && (w.size() == 4 || int(v.look % 8) == std::atoi(w.c_str() + 4));
            return false;
        };
        // VIBE_NPC_CAM_STAY=1: once that person is gone (shot: VIBE_TEST_NPC_KILL) the eye stays where it was - no jump to another
        static bool had_one = false;
        static const bool cam_stay = std::getenv("VIBE_NPC_CAM_STAY") != nullptr;
        if (cam_stay && had_one && (held < 0 || size_t(held) >= eng.npc_views_.size() || !fits(eng.npc_views_[size_t(held)]))) held = -1;
        else if (held < 0 || size_t(held) >= eng.npc_views_.size() || !fits(eng.npc_views_[size_t(held)])) {
            held = -1; float bd = 1e18f;
            for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
                if (!fits(eng.npc_views_[i])) continue;
                const float d = glm::distance(eng.npc_views_[i].pos, eng.player_.position);
                if (d < bd) { bd = d; held = int(i); }
            }
            if (held >= 0) {
                const npc::View& v = eng.npc_views_[size_t(held)];
                log::infof("[npc] the eye goes to %s %d (id %d, pose %d style %d look %d) at (%.1f, %.1f, %.1f) yaw %.2f", v.kind == npc::Kind::Car ? "car" : "person", held, int(v.id), int(v.pose), int(v.style), int(v.look), v.pos.x, v.pos.y, v.pos.z, v.yaw);
            }
        }
        if (held >= 0) {
            had_one = true;
            const npc::View& v = eng.npc_views_[size_t(held)];
            if (wound_test && held < npc::kMaxViews && v.kind == npc::Kind::Person) {
                int first=-1, second=-1, target=0;
                float height=.52f;
                std::sscanf(wound_test,"%d,%d,%f,%d",&first,&second,&height,&target);
                if (int(eng.frame_number_) == first || int(eng.frame_number_) == second) {
                    const auto eye = eng.current_frame_view_.eye_pos;
                    if (target > 0 && target <= int(bodyhit::Zone::RightFoot)) {
                        for (const auto& av : eng.npc_bodies_) {
                            if (!av.present || av.id != uint32_t(v.id)+1u) continue;
                            bodyhit::Shape shape;
                            if (!eng.sys<BodySys>().avatar_shape(av,shape)) { log::infof("[npc] no pose for injury test"); break; }
                            const auto& part = shape.parts[target];
                            const auto at = glm::mix(part.a,part.b,.5f);
                            glm::vec3 hit{};
                            const bool found = eng.sys<InjurySys>().npc_bolt_hits(eye,at,hit,true);
                            log::infof("[npc] swept test target %d found %d at (%.2f %.2f %.2f)",target,int(found),at.x,at.y,at.z);
                            break;
                        }
                    } else {
                        const glm::vec3 hit = v.pos + glm::vec3(.12f*std::cos(v.yaw),height,.12f*std::sin(v.yaw));
                        eng.sys<InjurySys>().npc_hit(held,hit,glm::normalize(hit-eye),true);
                    }
                    log::infof("[npc] injury test %d: style %d, hit %d, crawl %d",held,int(eng.npc_injury_[held].gait.style),eng.npc_injury_[held].hits,int(eng.npc_injury_[held].gait.crawl_style));
                }
            }
            const bool sits = v.kind == npc::Kind::Person && v.pose == npc::Pose::Sit;
            glm::vec3 feet = v.pos;
            if (sits) feet.y -= float(npc::kSeatHeightCm[v.style == 1 ? 1 : 0]) * 0.01f;
            const float a = v.yaw + glm::radians(ang);
            glm::vec3 eye = feet + glm::vec3(std::sin(a) * dist, up, -std::cos(a) * dist);
            glm::vec3 d = glm::normalize(feet + glm::vec3(0.0f, aim > 0.0f ? aim : (sits ? 0.95f : 1.05f), 0.0f) - eye);
            if (std::strncmp(who, "car", 3) == 0 && (who[3] == 'i' || who[3] == 'o'))      // (carin, carout)
                for (const NpcCar& c : eng.npc_cars_) if (c.agent == int(v.car) && c.car->posed) {
                    const float out = (v.seat & 1) ? 1.0f : -1.0f;
                    eye = glm::vec3(c.car->st.body * glm::vec4(out * dist, up, dist * 0.75f, 1.0f));
                    d = glm::normalize(glm::vec3(c.car->st.body * glm::vec4(out * 0.9f, 0.8f, -0.1f, 1.0f)) - eye);
                }
            // VIBE_FACE_CAM=<metres>[,<degrees>[,<up>]] (with VIBE_NPC_CAM choosing who): the eye in front of that person's FACE as it
            // is drawn - from the head's pose, not the agent's yaw - looking at the point between the eyes and the mouth; no
            // collision (fly mode). <degrees>: round the head, + to the person's left; <up>: metres above that point. Face close-ups.
            if (static const char* fc = std::getenv("VIBE_FACE_CAM"); fc && v.kind == npc::Kind::Person) {      // VIBE_FACE_CAM=<m>[,<deg>[,<up>]]: with VIBE_NPC_CAM, the eye face-on before that person's face, no collision
                float fd = 0.6f, fa = 0.0f, fu = 0.0f;
                std::sscanf(fc, "%f,%f,%f", &fd, &fa, &fu);
                if (static const char* ft = std::getenv("VIBE_FACE_CAM_TURN"); ft) {      // VIBE_FACE_CAM_TURN=<deg>,<frames>[,<from frame>]: the face cam steps that far round the head every <frames> frames (one run, every side: the hair sheets)
                    float step = 90.0f; int every = 300, from = 0;
                    std::sscanf(ft, "%f,%d,%d", &step, &every, &from);
                    fa += step * float(std::max(int(eng.frame_number_) - from, 0) / std::max(every, 1));
                }
                const int hb = eng.sys<BodySys>().body_bone("Head"), el = eng.sys<BodySys>().body_bone("LeftEye"), er = eng.sys<BodySys>().body_bone("RightEye");
                bool face_found = false;
                for (const MpAvatar& av : eng.npc_bodies_) {
                    if (av.id != uint32_t(v.id) + 1u || av.pose_rows.size() < eng.body_bones_.size() * 3 || hb < 0 || el < 0 || er < 0) continue;
                    const PersonLook lk = people_look(av.person, av.dress);
                    const glm::mat4 M = av.model * glm::scale(glm::mat4(1.0f), glm::vec3(lk.width, lk.height, lk.width));
                    // (the rows carry THIS BODY's rest pose - a build's own joints, as talk.cpp talk_head_of: 2026-12-09, a MetaHuman's
                    //  eyes were taken from the soldier's rest joints)
                    const bool built = av.build > 0 && av.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[av.build].size() > size_t(std::max({ hb, el, er }));
                    auto rest_of = [&](int bone) { return built ? eng.people_->build_joints[av.build][size_t(bone)] : eng.body_bones_[size_t(bone)].head; };
                    auto posed = [&](int bone, glm::vec3 p) {      // (a rest-pose point carried by a bone's palette rows, then into the world)
                        const glm::vec4* r = &av.pose_rows[size_t(bone) * 3];
                        const glm::vec4 q(p, 1.0f);
                        return glm::vec3(M * glm::vec4(glm::dot(r[0], q), glm::dot(r[1], q), glm::dot(r[2], q), 1.0f));
                    };
                    const glm::vec3 eyes = 0.5f * (posed(el, rest_of(el)) + posed(er, rest_of(er)));
                    const glm::vec3 hp = rest_of(hb);
                    // (the face looks toward -z in the rest pose - cube_skin.vert; its up is +y)
                    // (level: the head's facing on the ground plane - a head bent over the counter put the eye under the chin)
                    glm::vec3 fwd = posed(hb, hp + glm::vec3(0.0f, 0.0f, -0.1f)) - posed(hb, hp);
                    fwd.y = 0.0f;
                    fwd = glm::dot(fwd, fwd) > 1e-8f ? glm::normalize(fwd) : glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                    const glm::vec3 upv(0.0f, 1.0f, 0.0f);
                    const glm::vec3 target = eyes - upv * 0.035f;
                    const float ra = glm::radians(fa);
                    const glm::vec3 side = glm::normalize(glm::cross(upv, fwd));          // (the person's left)
                    eye = target + (fwd * std::cos(ra) + side * std::sin(ra)) * fd + glm::vec3(0.0f, fu, 0.0f);
                    d = glm::normalize(target - eye);
                    eng.fly_mode_ = true;
                    face_found = true;
                    if (eng.frame_number_ % 300 == 0) log::infof("[face] face cam on person %u (build %d): face at (%.2f, %.2f, %.2f), %.2f m over its feet, looking (%.2f, %.2f, %.2f)", av.id - 1u, int(av.build), target.x, target.y, target.z, double(target.y - av.model[3].y), fwd.x, fwd.y, fwd.z);      // (every 5 s)
                    break;
                }
                if (!face_found && eng.frame_number_ % 300 == 0) log::warnf("[face] face cam: person %d has no posed body drawn - the eye stays at VIBE_NPC_CAM's", int(v.id));
            }
            eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
            eng.player_.velocity = glm::vec3(0.0f);
            eng.player_.yaw = std::atan2(d.x, -d.z);
            eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            eng.prev_player_position_ = eng.player_.position;
            eng.globe_moved_player_ = true;                    // (VIBE_TEST_HOLD holds this place now)
        }
    }
    vibe::fn_part([&] {
    if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg && eng.frame_number_ % 300 == 0) {
        const npc::World::Census c = eng.npc_->census();
        int drawn = 0; for (const MpAvatar& a : eng.npc_bodies_) drawn += a.drawn ? 1 : 0;
        {
            int lent = 0, present = 0, lod3 = 0, nopal = 0; float near_car = 1e9f, near_man = 1e9f;
            for (const NpcCar& c : eng.npc_cars_) lent += c.agent >= 0 ? 1 : 0;
            for (const MpAvatar& a : eng.npc_bodies_) { present += a.present ? 1 : 0; lod3 += (a.present && a.lod >= 3) ? 1 : 0; nopal += (a.present && a.palette < 0) ? 1 : 0; }
            for (const npc::View& v : eng.npc_views_) { const float d = glm::distance(v.pos, eng.current_frame_view_.eye_pos); if (v.kind == npc::Kind::Car) near_car = std::min(near_car, d); else if (!v.hidden) near_man = std::min(near_man, d); }
            for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Walk) log::infof("[npc]   walker %d at %.1f %.1f %.1f yaw %.2f speed %.2f", int(v.id), v.pos.x, v.pos.y, v.pos.z, v.yaw, v.speed);
            for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Person && !v.hidden && v.pose != npc::Pose::Walk) log::infof("[npc]   person %d pose %d style %d at %.1f %.1f %.1f yaw %.2f", int(v.id), int(v.pose), int(v.style), v.pos.x, v.pos.y, v.pos.z, v.yaw);
            for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Car && v.pose == npc::Pose::Drive && glm::distance(v.pos, eng.current_frame_view_.eye_pos) < 500.0f) log::infof("[npc]   driving car %d at %.1f %.1f %.1f yaw %.2f speed %.1f (frame %llu)", int(v.id), v.pos.x, v.pos.y, v.pos.z, v.yaw, v.speed, static_cast<unsigned long long>(eng.frame_number_));
            { std::istringstream ds(eng.npc_->describe_site()); std::string ln; while (std::getline(ds, ln)) log::infof("[npc]   %s", ln.c_str()); }
            log::infof("[npc] shown: car slots %zu lent %d, nearest car %.0f m; bodies present %d (level 3: %d, no palette: %d), nearest person %.0f m; bones %zu anim %d",
                       eng.npc_cars_.size(), lent, double(near_car), present, lod3, nopal, double(near_man), eng.body_bones_.size(), int(eng.anim_set_.ok()));
        }
        log::infof("[npc] people %d: sitting %d walking %d in cars %d, not there (nobody near their site) %d, drawn %d | cars %d: at the station %d (longest %.0f s)%s",
                   c.people, c.sitting, c.walking, c.hidden, c.asleep, drawn, c.cars, c.cars_at_site, double(c.longest_visit), eng.npc_->replica() ? " - following the host" : "");
        log::infof("[npc] cost: the world's steps %.3f ms a frame, the bodies' poses %.3f ms a frame (%d agents, %d bodies; mean of 300 frames)", cost_step / 300.0, cost_pose / 300.0, eng.npc_->agent_count(), drawn);
        cost_step = cost_pose = 0.0;
    }
    });
}

// A ROUND PAST SOMEBODY'S HEAD (2027-01-01; npc/cover_stance.h): every machine makes it of the shots it sees. Whether he goes on firing is
// the fight's own affair (combat_ai.h shot_near).
static float g_duck[kNpcBodies] = {};
void NpcsSys::shot_past(glm::vec3 origin, glm::vec3 dir) {
    const float l = glm::length(dir);
    if (!(l > 1e-4f)) return;
    for (size_t i = 0; i < eng.npc_bodies_.size() && i < size_t(kNpcBodies); ++i) {
        const MpAvatar& a = eng.npc_bodies_[i];
        if (!a.id || !a.drawn || a.corpse || a.unarmed) continue;
        const float off = npc::combat::passes_by(origin, dir / l, a.eye);
        if (off >= 0.0f && off < npc::combat::kDuckNear) g_duck[i] = npc::combat::kDuckFor;
    }
}

void NpcsSys::npc_pose(float dt) {
    for (MpAvatar& a : eng.npc_bodies_) { a.present = false; a.drawn = false; }
    if (eng.npc_views_.empty() || eng.body_bones_.empty() || !eng.anim_set_.ok()) return;
    dt = glm::clamp(dt, 0.0f, 0.1f);
    const glm::vec3 cam = eng.current_frame_view_.eye_pos;
    const glm::vec3 player_eye = eng.player_eye_drawn_;
    const float tan_half = eng.current_frame_view_.proj[1][1] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[1][1]) : 0.7f;

    // ---- a step that is none: who stands keeps standing until he really goes (npc/still_hold.h)
    static std::vector<npc::StillHold> still;
    still.resize(eng.npc_views_.size());
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) still[i].update(eng.npc_views_[i], dt);

    // ---- who is shown: the nearest people on foot, and those in the cars that are shown - the
    //      driver and whoever sits beside him. A car that drives has a driver: where the engine
    //      has nobody at its wheel (the traffic the other way carries no people of its own),
    //      one is shown all the same.
    struct Who { float d; int view; int car; int seat; uint32_t id; float first = 0.0f; };      // (first: in which order, when there are more than can be shown)
    cpuprof::Lap lap;
    static std::vector<Who> near_;                  // (kept between frames: no allocation per frame)
    static std::vector<uint8_t> has_driver;
    near_.clear();
    has_driver.assign(eng.npc_views_.size(), 0);
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Person) continue;
        if (v.car < eng.npc_views_.size() && v.seat == 0) has_driver[v.car] = 1;
        const float d = glm::distance(v.pos, cam);
        if (!v.hidden && v.pose==npc::Pose::Sit && v.style==race_seat::style && v.car==npc::kNoCar) {
            if (d<kNpcBodyReach) near_.push_back({d,int(i),race_seat::fleet_base+v.seat,0,uint32_t(v.id)+1u});
            continue;
        }
        if (!v.hidden) { if (d < kNpcBodyReach) near_.push_back({ d, int(i), -1, 0, uint32_t(v.id) + 1u }); }
        else if (v.car < eng.npc_views_.size() && v.seat < 2 && d < kNpcCarBodyReach) near_.push_back({ d, int(i), int(v.car), int(v.seat), uint32_t(v.id) + 1u });
    }
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Car || has_driver[i] || v.pose != npc::Pose::Drive) continue;
        if (i < size_t(npc::kMaxViews) && eng.npc_nodriver_[i] > 0.0f) continue;      // (that driver was shot a moment ago: npc_hit)
        const float d = glm::distance(v.pos, cam);
        if (d < kNpcCarBodyReach) near_.push_back({ d, int(i), int(i), 0, hotel_cast::driverBase + uint32_t(v.id) });
    }
    // (VIBE_NPC_NO_RIDERS=1: nobody in the cars - to compare a picture with and without them)
    if (static const bool none = std::getenv("VIBE_NPC_NO_RIDERS") != nullptr; none)
        near_.erase(std::remove_if(near_.begin(), near_.end(), [](const Who& w) { return w.car >= 0; }), near_.end());
    std::sort(near_.begin(), near_.end(), [](const Who& a, const Who& b) { return a.d < b.d; });
    static const size_t kTestMost = std::getenv("VIBE_NPC_BODIES") ? size_t(std::clamp(std::atoi(std::getenv("VIBE_NPC_BODIES")), 1, kNpcBodies)) : size_t(0);      // VIBE_NPC_BODIES=<n>: at most so many people shown (40: as before 2027-01-02)
    if (const size_t most = kTestMost ? kTestMost : eng.sys<PartySys>().party_crowd() ? size_t(kNpcBodies) : kNpcBodiesOut; near_.size() > most) {
        // (who is behind the camera gives way to who is in the picture: he counts as half as far again and ten metres more. Still there close by: his shadow is, and the camera turns)
        for (Who& w : near_) { const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(eng.npc_views_[size_t(w.view)].pos + glm::vec3(0.0f, 0.9f, 0.0f), 1.0f); w.first = c.w > 0.0f && std::abs(c.x) < 1.15f * c.w + 1.0f ? w.d : 1.5f * w.d + 10.0f; }
        std::nth_element(near_.begin(), near_.begin() + ptrdiff_t(most), near_.end(), [](const Who& a, const Who& b) { return a.first < b.first; });
        near_.resize(most);
        std::sort(near_.begin(), near_.end(), [](const Who& a, const Who& b) { return a.d < b.d; });
    }
    // ---- a body each: the one it had last frame, or a free one (which starts afresh)
    static std::vector<int> body_of;
    body_of.assign(near_.size(), -1);
    for (size_t k = 0; k < near_.size(); ++k) {
        const uint32_t id = near_[k].id;
        for (size_t b = 0; b < eng.npc_bodies_.size(); ++b) if (eng.npc_bodies_[b].id == id) { body_of[k] = int(b); eng.npc_bodies_[b].present = true; break; }
    }
    for (MpAvatar& a : eng.npc_bodies_) if (!a.present) a.id = 0;
    anim::ActivationBudget activations;
    for (size_t k = 0; k < near_.size(); ++k) {
        if (body_of[k] >= 0) continue;
        const auto& candidate=eng.npc_views_[size_t(near_[k].view)];
        const auto screen=eng.current_frame_view_.vp*glm::vec4(candidate.pos+glm::vec3(0,.8f,0),1.f);
        const bool visible=screen.w>0 && std::abs(screen.x)<screen.w+1.f && std::abs(screen.y)<screen.w+1.f;
        if (candidate.act==npc::Act::None && !npc::is_police(candidate.look) &&
            !activations.admit(near_[k].d,visible)) continue;
        vibe::fn_part([&] {
        for (size_t b = 0; b < eng.npc_bodies_.size(); ++b) {
            MpAvatar& a = eng.npc_bodies_[b];
            if (a.id) continue;
            a.id = near_[k].id;
            a.present = true; a.fresh_pose = true; a.unarmed = true;
            a.hit_seq=0; a.hit_age=1e9f; a.hit_power=0.f;
            a.palette = a.palette_prev = -1; a.pose_rows.clear(); a.wounds = {}; a.wound_next = 0; a.shot_result = MpAvatar::ShotResult::None; a.shot_site = {}; a.lod = 0; a.skipped = 0; a.skip_dt = 0.0f;
            if (a.animator) a.animator->reset();
            body_of[k] = int(b);
            break;
        }
        });
    }

    // ---- the animators' inputs
    struct Posed { MpAvatar* a; anim::CharacterAnimationInput in; net::RemoteFrame rf; bool skip; int view = -1; bool person = false; anim::limb::World lw; bool cloth; int stride = -1, athlete = -1; bool platform = false; PoseJobWork* work = nullptr; };
    std::vector<Posed> posed;
    std::vector<anim::impact::Parts> strides;
    posed.reserve(near_.size());
    const anim::IAnimationRuntime& art = *eng.anim_set_.runtime;
    const int hj = art.rig()[anim::Role::Hips];
    const glm::vec3 rest = hj >= 0 ? art.skeleton().rest_pos[size_t(hj)] : glm::vec3(0.0f, 0.95f, 0.0f);
    // A small local list shared by the pose jobs. Do not iterate over
    // every building's doors per body, or touch live door state in a job.
    std::array<glm::vec3,16> latch{};
    int nLatch=0;
    for (const auto& entry:srv_world().doors) {
        if (nLatch==int(latch.size())) break;
        if (entry.st.by_npc && glm::distance(entry.mid,cam)<16.f &&
            door::handle_target(entry.def,entry.st,latch[nLatch])) ++nLatch;
    }
    static double life_now = 0.0;                  // (this machine's own clock for what is only looks)
    life_now += double(dt);
    if (npc_walk_trace::file()) npc_walk_trace::others(eng.npc_views_, eng.player_.eye_position(), life_now);
    // THE BAR'S CROWD (2026-12-07; engine/bar_crowd.h, docs/animation/actions.md "Dancing" and "Groups at the bar"):
    // worked out once a frame for the people shown. Who dances on the floor (style 13) gets a dance clip of the
    // set's (dance_*, cooked to the beat) and a place in it from the track's beat; who stands with others at the
    // beach bar (style 6, beach dress) belongs to a group - turned to its middle, talking by turns, listening,
    // laughing, a toast, a greeting for who has just come. Nothing of it is sent: every machine works it out
    // from the same views and beat. bc_dance / bc_role: one per near_ entry (clip -1 / Doing::Alone: none).
    static std::vector<barcrowd::DanceNow> bc_dance;
    static std::vector<barcrowd::Role> bc_role;
    static std::vector<uint32_t> bc_wave;      // (a wave to give: its gesture number, 0 none)
    static std::vector<uint8_t> bc_leave;      // (has just left a group)
    static std::vector<barcrowd::Member> bc_mem;
    static std::vector<barcrowd::Dancer> bc_dan;
    static std::vector<int> bc_mk, bc_dk;
    static float bc_stood[npc::kMaxViews] = {};
    static uint32_t bc_seen[npc::kMaxViews] = {};
    static uint32_t bc_frame = 0;
    ++bc_frame;
    bc_dance.assign(near_.size(), barcrowd::DanceNow{});
    bc_role.assign(near_.size(), barcrowd::Role{});
    vibe::fn_part([&] {
    {
        static const bool kNoClips = std::getenv("VIBE_NO_DANCE_CLIPS") != nullptr;      // (the bar's people as before: the procedural dance, the talking hand)
        static const bool kNoDance = std::getenv("VIBE_NO_BEACH_DANCE") != nullptr;
        const bool have_dances = !kNoClips && art.find_clip(barcrowd::kDances[0].name) >= 0;
        const bool have_talk = !kNoClips && art.find_clip("grp_listen") >= 0;
        const BeachPartyNow& P = eng.sys<BeachSys>().beach_party_now();
        bc_mem.clear(); bc_dan.clear(); bc_mk.clear(); bc_dk.clear();
        vibe::fn_part([&] {
        for (size_t k = 0; k < near_.size(); ++k) {
            if (near_[k].car >= 0) continue;
            const npc::View& v = eng.npc_views_[size_t(near_[k].view)];
            if (v.kind != npc::Kind::Person || v.hidden || v.id >= npc::kMaxViews) continue;
            // (how long this person has stood where he stands: a greeting is for who has just come)
            const bool stands = v.pose == npc::Pose::Stand && v.act == npc::Act::None;
            bc_stood[v.id] = (bc_seen[v.id] + 1u == bc_frame && stands) ? bc_stood[v.id] + dt : 0.0f;
            bc_seen[v.id] = bc_frame;
            if (!stands || npc::mood_of(v.mood) != npc::Mood::Calm) continue;
            if (v.style == 13 && have_dances && !kNoDance && P.slot > beachparty::Day && P.beat.on) {
                bc_dan.push_back({ uint32_t(v.id), v.pos.x, v.pos.z }); bc_dk.push_back(int(k));
            } else if (v.style == 6 && have_talk && npc::dress_of(v.look) == npc::Dress::Beach && bc_mem.size() < size_t(barcrowd::kMaxGroup)) {
                barcrowd::Member m;
                m.who = v.id; m.x = v.pos.x; m.z = v.pos.z; static const bool kToastTest = std::getenv("VIBE_TEST_BAR_TOAST") != nullptr;
                m.cup = (v.item & 15) == uint8_t(npc::Item::Cup) || kToastTest;      // (the toast's test: everybody in a group has a glass) m.stood = bc_stood[v.id];
                bc_mem.push_back(m); bc_mk.push_back(int(k));
            }
        }
        });
        vibe::fn_part([&] {
        if (!bc_dan.empty()) {
            static std::vector<barcrowd::DanceNow> out;
            out.assign(bc_dan.size(), barcrowd::DanceNow{});
            barcrowd::assign_dances(bc_dan.data(), int(std::min<size_t>(bc_dan.size(), 64)), P.beat.beats, P.beat.bpm, int(P.slot), out.data());
            // VIBE_TEST_DANCE=<clip>: every dancer dances that one (each at his own beat into it: captures)
            static const char* kOne = std::getenv("VIBE_TEST_DANCE");
            if (kOne)
                for (int c = 0; c < barcrowd::kDanceCount; ++c)
                    if (std::strcmp(barcrowd::kDances[c].name, kOne) == 0)
                        for (auto& o : out) { const barcrowd::DanceClip& dc = barcrowd::kDances[c]; o.time = std::fmod(float(P.beat.beats) * barcrowd::kClipBeat * barcrowd::tempo_fit(dc, P.beat.bpm).mult + float(&o - out.data()) * barcrowd::kClipBeat, float(dc.beats) * barcrowd::kClipBeat); o.clip = c; }
            for (size_t i = 0; i < bc_dan.size() && i < 64; ++i) bc_dance[size_t(bc_dk[i])] = out[i];
        }
        });
        vibe::fn_part([&] {
        if (!bc_mem.empty()) {
            static std::vector<barcrowd::Role> out;
            out.assign(bc_mem.size(), barcrowd::Role{});
            static const float kToastEvery = std::getenv("VIBE_TEST_BAR_TOAST") ? float(std::atof(std::getenv("VIBE_TEST_BAR_TOAST"))) : barcrowd::kToastEvery;      // VIBE_TEST_BAR_TOAST=<s>: the bar's groups toast every <s> seconds (captures)
            barcrowd::plan_groups(bc_mem.data(), int(bc_mem.size()), life_now, out.data(), std::max(kToastEvery, barcrowd::kToastS + 0.5f));
            for (size_t i = 0; i < bc_mem.size(); ++i) {
                barcrowd::Role r = out[i];
                if (r.look >= 0) r.look = bc_mk[size_t(r.look)];         // (from the member's index to near_'s)
                if (r.group >= 0) r.group = bc_mk[size_t(r.group)];
                bc_role[size_t(bc_mk[i])] = r;
            }
        }
        });
        // (who leaves a group waves as he goes, and the one of it nearest him waves back - once, in the first second)
        static double bc_grouped[npc::kMaxViews] = {};
        static uint32_t bc_wave_seq[npc::kMaxViews] = {};
        static double bc_wave_until[npc::kMaxViews] = {};
        bc_wave.assign(near_.size(), 0u);
        bc_leave.assign(near_.size(), 0);
        vibe::fn_part([&] {
        for (size_t k = 0; k < near_.size(); ++k) {
            if (near_[k].car >= 0) continue;
            const npc::View& v = eng.npc_views_[size_t(near_[k].view)];
            if (v.id >= npc::kMaxViews) continue;
            if (bc_role[k].group >= 0) { bc_grouped[v.id] = life_now; continue; }
            if (v.pose != npc::Pose::Walk || life_now - bc_grouped[v.id] > 1.0 || bc_grouped[v.id] <= 0.0) continue;
            bc_grouped[v.id] = -1.0;
            bc_leave[k] = 1;
            float bd = 3.0f; int best = -1;
            for (size_t j = 0; j < near_.size(); ++j) {
                if (bc_role[j].group < 0) continue;
                const float d = glm::distance(eng.npc_views_[size_t(near_[j].view)].pos, v.pos);
                if (d < bd) { bd = d; best = int(j); }
            }
            if (best >= 0) { const uint16_t o = eng.npc_views_[size_t(near_[size_t(best)].view)].id; if (o < npc::kMaxViews) { bc_wave_seq[o] = 60000u + v.id; bc_wave_until[o] = life_now + 2.5; } }
        }
        });
        for (size_t k = 0; k < near_.size(); ++k) {
            if (near_[k].car >= 0) continue;
            const uint16_t id = eng.npc_views_[size_t(near_[k].view)].id;
            if (id < npc::kMaxViews && life_now < bc_wave_until[id]) bc_wave[k] = bc_wave_seq[id];
        }
    }
    });
    // DRESSED FOR THE WAY HOME (2026-12-11, agent "dress"; engine/beach_dress.h): a beach DAY guest (look byte bits 7 and 3 clear)
    // off the sand or after dusk wears the street's clothes - changed only while off screen or beyond 40 m, with two lines and a
    // hold against back and forth. This machine's own decision from the person's place and the clock: nothing on the wire.
    beachdress::State* const bd_state = g_bd_state; int16_t* const bd_look = g_bd_look;
    static const bool kNoHomeDress = std::getenv("VIBE_NO_HOME_DRESS") != nullptr;      // VIBE_NO_HOME_DRESS=1: beach guests keep their beachwear everywhere (as before 2026-12-11)
    static const bool kLogDress = std::getenv("VIBE_LOG_DRESS") != nullptr;            // VIBE_LOG_DRESS=1: a line when a beach guest changes, where and why
    const bool bd_home = globe::current().home && !kNoHomeDress;
    for (const npc::View& v : eng.npc_views_) {
        if (v.kind != npc::Kind::Person || v.id >= npc::kMaxViews) continue;
        const bool day_guest = npc::dress_of(v.look) == npc::Dress::Beach && (v.look & 0x88u) == 0u;
        if (!day_guest || !bd_home) { bd_look[v.id] = -1; continue; }
        beachdress::State& s = bd_state[v.id];
        if (bd_look[v.id] != int16_t(v.look)) { beachdress::start(s, v.pos.x, v.pos.z, g_npc_hours); bd_look[v.id] = int16_t(v.look); continue; }
        const glm::vec3 c = v.pos + glm::vec3(0.0f, 0.9f, 0.0f);
        const glm::vec4 cl = eng.current_frame_view_.vp * glm::vec4(c, 1.0f);
        const float m = 1.0f * std::abs(eng.current_frame_view_.proj[0][0]);      // (a margin of about a metre round the person)
        const bool on_screen = cl.w > 0.0f && std::abs(cl.x) <= cl.w + m && std::abs(cl.y) <= cl.w + m;
        const bool unseen = v.hidden || !on_screen || glm::distance(v.pos, cam) > beachdress::kFar;
        const bool was = s.street;
        beachdress::step(s, v.pos.x, v.pos.z, g_npc_hours, unseen, dt);
        if (kLogDress && s.street != was)
            log::infof("[dress] guest %d -> %s at (%.0f, %.0f), %.2f h, %.0f m from the eye, %s", int(v.id), s.street ? "street clothes" : "beachwear",
                       double(v.pos.x), double(v.pos.z), double(g_npc_hours), double(glm::distance(v.pos, cam)), on_screen ? "on screen" : "off screen");
    }
    // Each slot has a single owner. Resolve appearance from immutable
    // views and rigs before the serial interactions and animator updates.
    CPU_LAP(lap, "+np-who");
    struct Identity { uint32_t person; uint8_t dress, build; };
    static std::vector<Identity> identities;
    identities.resize(near_.size());
    const bool scene_active = eng.sys<StorySys>().story_active();
    {
        CPU_SCOPE("+np-cast");
        jobs::parallel_for(int(near_.size()), 12, [&](int first, int last) {
            vibe::fn_part([&] {
            for (int j = first; j < last; ++j) {
                const size_t k = size_t(j);
                if (body_of[k] < 0) continue;
                Identity& a = identities[k];
                const npc::View& v = eng.npc_views_[size_t(near_[k].view)];
                // WHO IT IS TO LOOK AT (player_body.cpp people_look): the agent and its look byte - the same on
                // every machine; a car's driver that the NPC engine does not have is the car's. Dressed as the
                // NPC engine says (npc::Dress); a police car's driver is a police officer in uniform (npc.h driver_look - he was a
                // soldier of the base off duty, in civilian clothes, until 2026-12-10).
                a.person = ((uint32_t(v.id) + (v.kind == npc::Kind::Car ? 1000u : 0u)) << 8 | uint32_t(v.kind == npc::Kind::Car ? npc::driver_look(v.look, v.style) : v.look)) + 1u;
                a.dress = v.kind == npc::Kind::Person ? uint8_t(npc::dress_of(v.look)) : uint8_t((v.style & npc::kCarPolice) ? npc::Dress::Garrison : npc::Dress::Civilian);
                if (v.kind==npc::Kind::Person && npc::sports::in_kit(v.style)) {
                    a.dress |= kDressSport;
                    if (npc::sports::court_kit(v.style)) a.dress |= kDressCourt;
                }
                if (v.kind==npc::Kind::Person && npc::football::playing(v.style))
                    a.dress=kDressPitch|(v.seat&3);
                if (v.kind==npc::Kind::Person && hotel_cast::guest(v.id)) a.dress |= kDressHotel;
                if (v.kind==npc::Kind::Person && eng.sys<PartySys>().party_dressed(v.id)) a.dress |= kDressClub;
                if (scene_active && v.kind == npc::Kind::Person && v.id >= npc::kMaxViews && v.look == 71)
                    a.dress |= kDressGeneral;
                if (scene_active && v.id >= npc::kMaxViews && v.escort_time >= 0.f)
                    a.dress |= kDressEscort;
                if (v.kind == npc::Kind::Person && v.id < npc::kMaxViews && bd_look[v.id] >= 0 && bd_state[v.id].street) a.dress |= kDressStreet;      // (DRESSED FOR THE WAY HOME, above)
                if (v.cast) a.person = v.cast;
                a.build = uint8_t(eng.sys<BodySys>().people_body_build(a.person, a.dress));
            }
            });
        });
    }
    for (size_t k = 0; k < near_.size(); ++k) {
        if (body_of[k] < 0) continue;
        MpAvatar& a = eng.npc_bodies_[size_t(body_of[k])];
        const npc::View& v = eng.npc_views_[size_t(near_[k].view)];
        // TALKED TO (people/talk.cpp): what she plays, where she looks, her face and hands - set below where each is
        const TalkPerson* tp = (near_[k].car < 0 && v.kind == npc::Kind::Person) ? eng.sys<TalkSys>().talk_person(v.id) : nullptr;
        const uint8_t build_was = a.build;
        a.person = identities[k].person;
        a.dress = identities[k].dress;
        a.build = identities[k].build;
        if (build_was != a.build && a.pose_rows.size()) a.fresh_pose = true;      // (another body - the way home's clothes can be another face: no blur from the last one)
        a.palette_prev = a.fresh_pose ? -1 : a.palette;
        a.palette = -1;
        if (!a.animator) { a.animator = std::make_unique<anim::CharacterAnimator>(eng.anim_set_); eng.sys<BodySys>().apply_anim_tuning(a.animator->tuning); a.fresh_pose = true; }
        // THE WAY AHEAD FOR THE BODY (2026-12-11, agent "npcturn"; the owner: "when they make a turn it looks very robotic" -
        // the animation's half of docs/ARCHITECTURE.md "Turning corners"). The motion matcher was asked with the path the
        // PLAYER's movement model predicts from the velocity now: a corner was in the request only once the body turned, a
        // stop once it slowed. Now, for the people near (levels 0 - 1) on foot: the walker's planned way 1/3, 2/3 and 1 s on
        // (npc/walk_ahead.h through engine/npc_future.h, the drawn view's lag and the slot's age counted), or - no plan, and on
        // a client, where the plans are the host's - the drawn motion carried on (anim/future_path.h future_from_motion: its
        // yaw rate and acceleration, smoothed here). What it changes: the request (in.future), the lean into a turn before it,
        // the wish (the planned speed 0.2 s on: zero at a stop - the feet take over - and zero while a start's first turn
        // is still to be made), a person's own walking clip handed to the matcher through a bend or into a stop (below,
        // HOLD WHAT IS SHOWN), and the hips following a turn on the spot sooner (turn_start).
        // VIBE_OLD_TURN_ANIM=1: as before (the path side's own switch is VIBE_OLD_TURNS). VIBE_LOG_NPC_TURN=1: the cost.
        static const bool kOldTurnAnim = std::getenv("VIBE_OLD_TURN_ANIM") != nullptr;      // VIBE_OLD_TURN_ANIM=1: the NPC bodies' motion matching without their way ahead (as before 2026-12-11, to compare)
        anim::Future fut;
        bool has_fut = false;
        const bool escaping=npc::mood_of(v.mood)==npc::Mood::Flee && v.pose!=npc::Pose::Sit;
        float escape_turn=0.f;
        { vibe::fn_part([&] {
            static float tr_yaw[kNpcBodies], tr_speed[kNpcBodies], tr_rate[kNpcBodies], tr_acc[kNpcBodies];
            static uint32_t tr_of[kNpcBodies] = {};
            const size_t tb = size_t(body_of[k]);
            if (a.fresh_pose || tr_of[tb] != a.id) { tr_of[tb] = a.id; tr_yaw[tb] = v.yaw; tr_speed[tb] = v.speed; tr_rate[tb] = 0.0f; tr_acc[tb] = 0.0f; }
            if (dt > 1e-4f) {
                const float e = 1.0f - std::exp(-dt / 0.10f);
                tr_rate[tb] += (std::clamp(std::remainder(v.yaw - tr_yaw[tb], 6.2831853f) / dt, -8.0f, 8.0f) - tr_rate[tb]) * e;
                tr_acc[tb] += (std::clamp((std::abs(v.speed) - std::abs(tr_speed[tb])) / dt, -6.0f, 6.0f) - tr_acc[tb]) * e;
            }
            tr_yaw[tb] = v.yaw; tr_speed[tb] = v.speed;
            if (escaping) escape_turn=std::clamp(tr_rate[tb]*.24f,-.58f,.58f);
            const bool on_foot = near_[k].car < 0 && v.kind == npc::Kind::Person && v.act == npc::Act::None &&
                                 (v.pose == npc::Pose::Walk || v.pose == npc::Pose::Run || v.pose == npc::Pose::Stand);
            vibe::fn_part([&] {
            if (!kOldTurnAnim && on_foot && a.lod <= 1 && eng.anim_set_.db.ok()) {
                const auto t0 = std::chrono::steady_clock::now();
                const float hz[anim::MotionSchema::kHorizons] = { eng.anim_set_.db.horizon(0), eng.anim_set_.db.horizon(1), eng.anim_set_.db.horizon(2) };
                anim::MotionNow mn;
                mn.pos = glm::vec2(v.pos.x, v.pos.z);
                mn.yaw = v.yaw;
                mn.vel = glm::vec2(std::sin(v.yaw), -std::cos(v.yaw)) * v.speed;
                mn.yaw_rate = tr_rate[tb];
                mn.accel = tr_acc[tb];
                npc::WalkAhead wa{}; npc::WalkStop ws; float lag = 0.0f;
                if (!escaping && eng.npc_->walk_ahead(v.id, wa, &ws, &lag)) {
                    const float age = float(std::max(eng.npc_->step_count() - 1 - int(ws.step), 0)) * npc::kStep;
                    has_fut = npcfuture::from_walk(wa, ws, lag, age, mn, hz, fut);
                }
                if (!has_fut && v.pose != npc::Pose::Stand) { fut = anim::future_from_motion(mn, hz); has_fut = true; }
                if (has_fut && v.civic.arrival>=0 && v.pose==npc::Pose::Walk)
                    anim::approach_anchor(fut,hz,v.civic.arrival,v.civic.heading-v.yaw);
                g_turn_cost.ns += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
                ++g_turn_cost.n; if (has_fut && fut.planned) ++g_turn_cost.planned;
            }
            });
            // (and what the animator's whole update of a walker near by cost last frame - the same with VIBE_OLD_TURN_ANIM, to compare)
            if (v.pose == npc::Pose::Walk && near_[k].car < 0 && a.lod <= 1 && !a.fresh_pose) {
                const anim::AnimDebug& ad = a.animator->debug();
                g_turn_cost.upd_ms += double(ad.update_ms); ++g_turn_cost.upd_n;
                g_turn_cost.searches += ad.searches - std::min(ad.searches, g_turn_searches[tb]);
            }
            g_turn_searches[tb] = a.animator->debug().searches;
            if (static const bool lg = std::getenv("VIBE_LOG_NPC_TURN") != nullptr; lg && eng.frame_number_ >= g_turn_cost.log_frame + 600) {      // VIBE_LOG_NPC_TURN=1: what the NPC bodies' way ahead costs, and a walker's whole animation update (every 600 frames)
                g_turn_cost.log_frame = eng.frame_number_;
                log::infof("[npcturn] %s: way ahead %.2f us a body (read + build; %llu body-frames, %.0f %% from a plan); a near walker's animation update %.1f us, %.2f searches a walker-frame (%llu walker-frames)",
                           kOldTurnAnim ? "OLD" : "new", g_turn_cost.n ? g_turn_cost.ns / 1000.0 / double(g_turn_cost.n) : 0.0, (unsigned long long)g_turn_cost.n,
                           g_turn_cost.n ? 100.0 * double(g_turn_cost.planned) / double(g_turn_cost.n) : 0.0,
                           g_turn_cost.upd_n ? 1000.0 * g_turn_cost.upd_ms / double(g_turn_cost.upd_n) : 0.0,
                           g_turn_cost.upd_n ? double(g_turn_cost.searches) / double(g_turn_cost.upd_n) : 0.0, (unsigned long long)g_turn_cost.upd_n);
                g_turn_cost = TurnCost{ .log_frame = eng.frame_number_ };
            }
        });
        }
        // WHAT IT PLAYS. Most of what the station's people do is a clip made for it, round and
        // round (docs/animation/actions.md): at the bar, eating or talking at a table, a
        // cashier, somebody standing about some way of his own, and four walking loops
        // besides the plain one. `loop_nm`: that clip, or null (the plain walk and stand, the
        // plain seat).
        const anim::IAnimationRuntime& rtm0 = *eng.anim_set_.runtime;
        const bool run = v.pose == npc::Pose::Run;
        // (VIBE_NPC_NO_LIFE=1: everybody as the clip has them, nobody in particular - to compare)
        static const bool kNoLife = std::getenv("VIBE_NPC_NO_LIFE") != nullptr;
        static const int kGesture = std::getenv("VIBE_NPC_GESTURE") ? std::clamp(std::atoi(std::getenv("VIBE_NPC_GESTURE")), -1, int(anim::Gesture::Count) - 1) : 0;
        const char* loop_nm = nullptr;
        float bc_time = -1.0f;          // (THE BAR'S CROWD: where in its clip a dancer or a laugh is - set, not run on; -1: the loop's own clock)
        bool bc_group = false;           // (... one of a group at the bar: its clips are not played left for right)
        bool bc_calm_arms = false;       // (... its talker: the listening loop's arms laid over half - engine/talk_calm.h)
        StancesSys::Stands stands_as;      // (the posture he stands in: systems/stances.h; row -1: a clip)
        bool live_stand = false; int talk_to = -1; npc::facelife::Chat fchat; int chat_with = -1;      // (HOW PEOPLE STAND, TALK AND LISTEN - npc/stand_life.h; whom he looks at)
        const char* seat_over = nullptr; float seat_at = -1.0f;      // (... what lies over it from the spine up, and where in it)
        float seat_back_at = -1.0f, seat_back_lean = 0.0f;      // (... and what is behind him: systems/seat_back.h)
        bool live_seat = false;          // (HOW PEOPLE SIT, TALK AND LISTEN - npc/seat_life.h)
        bool beach_at = false;           // (at something with friends on the beach: people/beach_play.h)
        uint8_t pastime = 0;                  // (npc::pastime::Kind: what he does while he stands about)
        bool party_at = false; int party_mirror = -1; float party_share = -1.0f;      // (one of the party centre's people: people/party_play.h)
        bool loop_seat = false, loop_walk = false;
        // WHO IT IS (anim/person_style.h): where in a loop this person starts, how fast it is
        // played, whether left for right, and - in the animator - a posture, a breath and a
        // restlessness of its own. All from the body's number: the same person every time.
        const uint32_t who_id = a.id * 7919u;
        const anim::PersonStyle who = anim::person_style(who_id);
        // A way of walking of his own (npc/walk_ways.h), or none: the matcher's plain walk.
        const npc::walkways::Way walk_way = npc::walkways::way_of(who_id, v.look % 8, v.look % 8 && people_look(a.person, a.dress).female, a.build == 2,
                                                                 npc::dress_of(v.look) == npc::Dress::Soldier || npc::dress_of(v.look) == npc::Dress::Garrison);
        const char* walk_loop = walk_way.clip && rtm0.find_clip(walk_way.clip) >= 0 ? walk_way.clip : walk_way.old;
        // A second clip over part of the body (the animator's clip layer), and which hands are
        // free for a fidget (1 left, 2 right).
        const char* layer_nm = nullptr;
        // HOLD WHAT IS SHOWN (2026-12-02, the owner: "erratic movements"; VIBE_LOG_NPC_ANIM). Two choices of clip
        // here were made afresh every frame from a number that wanders across a line: a way of walking of one's
        // own against the plain walk by the speed - which dips through every turn and at every start, so the
        // clip went off and on again within a twentieth of a second; and a standing idle clip that began the
        // moment somebody stood, for the one step between getting up and walking off. Now the walking clip has
        // two lines (on over half the pace; off once it has been under 0.38 of it for 0.8 s - somebody held up in
        // a crowd walks in starts and stops) and stays what it is for 0.6 s at least, and
        // a standing clip begins after 0.8 s of standing.
        // (2026-12-11, agent "npcturn") A way of walking of one's own is a clip played on the spot while the body is carried
        // and turned: through a corner its feet swung round under a turning statue. With the way ahead known (THE WAY AHEAD
        // FOR THE BODY, above) the plain walk - the motion matcher, which plants the feet and picks a turning step - has the
        // bend (more than kBendOwn radians within the way known) and the last 1.5 s before a stop; the own clip comes back
        // once the way has been straight for kStraightOwn s.
        static float walk_straight[kNpcBodies];
        constexpr float kBendOwn = 0.6f, kStraightOwn = 0.5f;
        static float stand_for[kNpcBodies], walk_dwell[kNpcBodies], walk_low[kNpcBodies];
        static uint8_t walk_own[kNpcBodies];
        static uint32_t hold_of[kNpcBodies] = {};
        bool walk_clip_on = false, stood_a_while = true;
        vibe::fn_part([&] {
        {
            const size_t hb = size_t(body_of[k]);
            static npcfuture::WalkSurface surface[kNpcBodies];
            const bool probe=walk_loop && v.pose==npc::Pose::Walk && v.act==npc::Act::None &&
                near_[k].car<0 && near_[k].d<14.f;
            if (!probe || a.fresh_pose || hold_of[hb]!=a.id) surface[hb]={};
            const bool uneven=probe && surface[hb].update(v.pos,v.yaw,dt,[&](float x,float z) {
                return eng.sys<BodySys>().anim_ground_height(x,z,v.pos.y);
            });
            if (a.fresh_pose || hold_of[hb] != a.id) { hold_of[hb] = a.id; stand_for[hb] = 10.0f; walk_dwell[hb] = 10.0f; walk_low[hb] = 0.0f; walk_own[hb] = 0; walk_straight[hb] = 10.0f; }
            stand_for[hb] = (v.pose == npc::Pose::Stand && v.act == npc::Act::None) ? stand_for[hb] + dt : 0.0f;
            stood_a_while = stand_for[hb] > 0.8f;
            const float pace = 1.35f * npc::kPace[v.look % 8], sp = std::abs(v.speed);
            const bool bend = uneven || (has_fut && (fut.bend > kBendOwn || (fut.stop_in >= 0.0f && fut.stop_in < 1.5f)));
            walk_straight[hb] = bend ? 0.0f : walk_straight[hb] + dt;
            walk_dwell[hb] += dt;
            if (v.pose != npc::Pose::Walk || v.act != npc::Act::None) { walk_own[hb] = 0; }
            else {
                walk_low[hb] = sp < 0.38f * pace ? walk_low[hb] + dt : 0.0f;
                const bool want = (walk_own[hb] ? walk_low[hb] < 0.8f : sp > 0.5f * pace) && (walk_own[hb] ? !bend : walk_straight[hb] >= kStraightOwn);
                if (want != (walk_own[hb] != 0) && walk_dwell[hb] > 0.6f) { walk_own[hb] = want ? 1 : 0; walk_dwell[hb] = 0.0f; }
            }
            // Keep the escort on continuous velocity-driven locomotion through the turn and walk.
            walk_clip_on = walk_own[hb] != 0 && !(a.dress & kDressEscort);
        }
        });
        anim::LayerMask layer_mask = anim::LayerMask::UpperBody;
        float fidgets = 0.0f;
        uint8_t free_hands = 3;
        // AT A DESK (a seat of style 4; the pavilion): what this person is doing just now - 0
        // typing, 1 reading (a hand on the mouse), 2 leaning back, 3 turned to the neighbour,
        // talking - and who that neighbour is. A turn of 13 s or so each, everybody at a moment
        // of his own, by this machine's clock (the network says "at a desk", not which).
        int desk_do = -1, desk_peer = -1;
        const bool at_desk = near_[k].car < 0 && v.act == npc::Act::None && v.pose == npc::Pose::Sit && v.style == 4;
        // At the controls of one of the port's machines: that machine's own seat, wheel or levers (a car driver's way of sitting).
        glm::mat4 machine_hip; glm::vec3 machine_hand[2]; anim::SeatExtras machine;
        const bool at_machine = v.style == npc::kStyleOperator && v.pose == npc::Pose::Sit && eng.sys<YachtsSys>().harbor_seat(v, machine_hip, machine_hand[0], machine_hand[1], machine);
        vibe::fn_part([&] {
        if (at_desk) {
            uint32_t hs = uint32_t((life_now + double(v.id) * 5.3) / 13.0) * 2654435761u ^ (uint32_t(v.id) * 40503u);
            hs ^= hs >> 13; hs *= 0x5bd1e995u; hs ^= hs >> 15;
            static const int kDo[10] = { 0, 0, 0, 0, 1, 1, 2, 3, 3, 0 };
            desk_do = kDo[hs % 10u];
            if (static const char* force = std::getenv("VIBE_NPC_DESK"); force) desk_do = std::clamp(std::atoi(force), 0, 3);
            if (desk_do == 3) {
                float bd = 2.0f;
                for (const npc::View& o : eng.npc_views_) {
                    if (o.kind != npc::Kind::Person || o.hidden || o.id == v.id || o.pose != npc::Pose::Sit || o.style != 4) continue;
                    const float d = glm::distance(o.pos, v.pos);
                    if (d < bd) { bd = d; desk_peer = int(o.id); }
                }
                if (desk_peer < 0) desk_do = 1;                  // (nobody beside him: he reads)
            }
        }
        });
        if (near_[k].car < 0 && v.act == npc::Act::None) { vibe::fn_part([&] {
            static const char* kShow = std::getenv("VIBE_NPC_ACT");
            // Somebody who stays does not do one thing for ever: at the bar they drink, talk and
            // sit; at a table eat, drink, talk, lean back; the cashier scans, takes, waits. Each
            // in turn, a quarter of a minute or so, everybody at their own moment (`turn`: this
            // machine's own clock - the network sends where somebody is and what they do, not
            // which clip). A way of WALKING is the person's own and never changes (`look`).
            static double life_clock = 0.0;
            static uint64_t life_frame = ~0ull;
            if (life_frame != eng.frame_number_) { life_frame = eng.frame_number_; life_clock += double(dt); }
            auto turn = [&](int n, double period) { return int((uint32_t(v.id) * 7u + uint32_t((life_clock + double(v.id) * 3.7) / period)) % uint32_t(n)); };
            static const char* kBar[3] = { "bar_sit", "bar_talk", "bar_idle" };
            static const char* kEat[3] = { "table_eat", "table_drink", "table_eat" };
            static const char* kTalk[3] = { "table_talk", "table_idle", "table_drink" };
            static const char* kTill[3] = { "cashier", "cashier_take", "cashier_idle" };
            static const char* kLook[5][2] = { { nullptr, nullptr }, { "look_crossed", npc::worklife::kLookAbout }, { "look_hips", "look_hips" }, { "look_phone", "look_watch" }, { npc::worklife::kLookAbout, "look_hips" } };      // (looking far: was look_far, a hand over the eyes that jumped 116 degrees at every round)
            auto have = [&](const char* nm) { return nm && rtm0.find_clip(nm) >= 0; };
            namespace wl = npc::worklife;                                    // (npc/work_life.h; the names after them: what a set without its pack has)
            auto either = [&](const char* nm, const char* old) { return have(nm) ? nm : have(old) ? old : nullptr; };
            vibe::fn_part([&] {
            if (v.pose == npc::Pose::Sit) {
                loop_nm = v.style == 1 ? kBar[turn(3, 17.0)] : v.style == 2 ? kEat[turn(3, 15.0)] : v.style == 3 ? kTalk[turn(3, 16.0)] : nullptr;
                if (v.style == npc::kStyleOperator && !at_machine) loop_nm = "drive";      // (a yacht's helm; the port's machines: harbor_seat, below)
                if (!have(loop_nm)) loop_nm = v.style == 1 ? "bar_sit" : v.style == 2 ? "table_eat" : v.style == 3 ? "table_talk" : nullptr;      // (a set cooked before these were made)
                // HOW PEOPLE SIT, TALK AND LISTEN (npc/seat_life.h): a plain chair or bench, and a table's talkers. Who eats puts the
                // fork down while he has the word. VIBE_OLD_SEAT=1: as before (to compare)
                static const bool kOldSeat = std::getenv("VIBE_OLD_SEAT") != nullptr;
                if (!kOldSeat && (v.style == 0 || v.style == 2 || v.style == 3) && !solstice::ours(v) && npc::mood_of(v.mood) == npc::Mood::Calm && a.unarmed && !(a.dress & kDressEscort) && have(npc::seatlife::kFlat)) {
                    const int mate = chat_mate(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_);
                    npc::facelife::Chat c;
                    if (mate >= 0) c = npc::facelife::chat(uint32_t(v.id), uint32_t(eng.npc_views_[size_t(mate)].id), life_now, 0.72f);
                    if (v.style != 2 || (c.on && c.mine)) {
                        auto st = npc::seatlife::sitting(uint32_t(v.id), life_now, c, v.style != 0 || on_bus(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_), ((v.look >> 4) & 7) <= 1 || npc::is_police(v.look));
                        if (st.legs == npc::seatlife::kCrossed[1] && people_look(a.person, a.dress).female) st.legs = npc::seatlife::kCrossed[0];      // (skirts and dresses)
                        static const char* kSeatAll = std::getenv("VIBE_NPC_SEAT");      // VIBE_NPC_SEAT=<s>: everybody on a chair goes through legs crossed / ankle on the knee / flat with resting, talking, listening, <s> seconds each
                        if (kSeatAll) {
                            const uint32_t n = uint32_t(life_now / std::max(std::atof(kSeatAll), 0.5)) + v.id;
                            st.legs = n % 3u == 2u ? npc::seatlife::kFlat : npc::seatlife::kCrossed[n % 3u]; st.at = -1.0f;
                            st.over = (n / 3u) % 3u == 0u ? nullptr : (n / 3u) % 3u == 1u ? npc::standlife::kTalk[n % 6u] : npc::seatlife::kListen[n % 3u];
                        }
                        if (have(st.legs)) { loop_nm = st.legs; live_seat = true; seat_over = st.over; seat_at = st.at; }
                    }
                }
                loop_seat = loop_nm != nullptr;
            } else if (v.pose == npc::Pose::Work) {
                loop_nm = v.style == 1 ? kTill[turn(3, 12.0)] : (v.style == 2 || v.car != npc::kNoCar) ? "fuel" : "till";
                // (2026-11-29) Somebody seeing to a thing - a technician at an aircraft, a tank, a
                // bench - does not only press buttons: by turns down on a knee at it, reaching up
                // into it, both hands on a part, lifting something off the floor, noting it down.
                if (v.style == 0 && v.car == npc::kNoCar) {
                    static const char* kSee[] = { "till", "wk_plant", "wk_hang_picture", "wk_slice", "wk_mix", "wk_pickup", "till", "wk_chalkboard", "wk_paint" };
                    const uint32_t ws = uint32_t((life_clock + double(v.id) * 2.9) / 11.0);
                    const char* nm = kSee[(uint32_t(v.id) * 3u + ws * 5u) % (sizeof(kSee) / sizeof(kSee[0]))];
                    if (have(wl::kSweep)) nm = wl::seeing_to(uint32_t(v.id), life_clock);
                    if (have(nm)) loop_nm = nm;
                }
                // (the harbour's trades: npc.h kWorkWeld ... - down on a knee at the seam, hammering, painting)
                if (v.style == npc::kWorkWeld) loop_nm = either(wl::kWeld, "wk_plant");
                if (v.style == npc::kWorkFit) loop_nm = either(wl::kFit, "wk_hang_picture");
                if (v.style == npc::kWorkPaint) loop_nm = either(wl::kPaint, "wk_paint");
                if (!have(loop_nm) && v.style == 1) loop_nm = "cashier";
            } else if (v.pose == npc::Pose::Stand) {
                // (5 points at something, 6 talks in a group, 7 looks at something - the pavilion's and
                //  the pad's people: the arm, the hands and the head are the life layers', the body
                //  stands some way of its own or plainly)
                static const char* kTalkStand[4] = { nullptr, "look_hips", nullptr, "look_crossed" };
                static const char* kWatchStand[4] = { nullptr, "look_hips", nullptr, "look_crossed" };      // (2026-12-09: was look_far first - a hand up over the eyes, 30 cm over the shoulder, at a window or a rail a few metres off: "waving in the air". look_far is the lifeguard's, the spotters' and the gate guard's alone - style 4)
                loop_nm = v.style == 5 ? nullptr : v.style == 6 ? kTalkStand[v.id & 3] : v.style == 7 ? kWatchStand[v.id & 3] : v.style == partyplay::kTurn ? nullptr : kLook[v.style % 5][v.id & 1];      // (kTurn: a barman between two things, on his own feet)
                if (!have(loop_nm)) loop_nm = v.style >= 5 ? nullptr : kLook[v.style % 5][0];
                // Physical training (style 8, the "drill" spots): the whole squad does the same
                // exercise - warming up, jumping jacks, stretches, lifting - and changes together
                // every 40 s (the world's clock, not the person's).
                if (v.style == 9) loop_nm = either(wl::kSweep, "wk_sweep_b");
                if (v.style == 10) loop_nm = either(wl::kRake, "wk_rake");
                if (v.style == 11) loop_nm = either(wl::kSignal, "st_signals");
                if (v.style == 12) {          // (the beach bar's bartender: mixing, slicing fruit, at the till - by turns)
                    static const char* kBar12[] = { "wk_mix", "wk_slice", "till", "wk_mix" };
                    const char* nm = have(wl::kSweep) ? wl::tending_bar(uint32_t(v.id), life_clock) : kBar12[uint32_t((life_clock + double(v.id) * 2.9) / 9.0) % 4u];
                    loop_nm = have(nm) ? nm : nullptr;
                }
                if (v.style == 13 || v.style == 14) loop_nm = nullptr;      // (THE BEACH'S EVENING: a dancer, the DJ - no clip: the beat moves them, below)
                if (v.style == 8) {
                    static const char* kDrill[] = { "ex_warmup", "ex_jacks", "ex_stretch", "ex_lift", "st_flex" };
                    const char* nm = have(wl::kSweep) ? wl::drill(life_clock) : kDrill[uint32_t(life_clock / 40.0) % (sizeof(kDrill) / sizeof(kDrill[0]))];
                    loop_nm = have(nm) ? nm : nullptr;
                }
                // MORE TO DO (2026-11-29; clips of tools: hy-motion vibe_prompts/lively.txt). Somebody
                // who stands does not hold one stance for ever: half the time the stance above, the
                // other half something of a list that goes with how the person is dressed - a
                // stretch, a yawn, a drink, a phone call, reading a paper, looking up at an
                // aircraft; a soldier at ease or with a radio or binoculars; a technician with a
                // clipboard, down on one knee at something, signalling. Which one changes every
                // 13 s or so, at each person's own moment.
                {
                    // (the names: real capture from the CMU database, cooked with --cmu-actions - only
                    //  takes that stay where they stand and last four seconds or more; the st_ / si_
                    //  names of vibe_prompts/lively.txt are text-to-motion clips not made yet - a name
                    //  the set does not have is skipped)
                    // (2026-11-30, the owner: "some people make really weird arm movements. they are just
                    //  waiting". Most of the list was a thing in the hand that is not drawn - a bottle, a
                    //  cup, a phone, a camera, a comb, a jacket, a radio, binoculars, a box, a picture -
                    //  or arms thrown about at nothing (a fly, signals, a wave, flexing). Until those things
                    //  are drawn with the clip only what needs nothing in the hands is played.)
                    // (2026-12-01, "still people weirdly waving their arms when waiting": measured with
                    //  VIBE_LOG_NPC_ARMS at a bus stop - st_stretch_yawn_c, a 6 s stretch with both arms over the
                    //  head, was LOOPED for the whole 13 s turn: arms up, a jump back to its start, arms up again;
                    //  ex_stretch the same. Out: a stretch or a yawn is once, not a way of waiting. And every change
                    //  of clip snapped the arms over - character_animator.cpp action(), calm_blend_.)
                    // (and st_wait_old - CMU 137_32, an old man waiting - is hunched 57 - 73 degrees over a stick that is
                    //  not drawn: the "people bent over the bench", VIBE_LOG_NPC_ODD. Out.)
                    static const char* kCivil[] = { "st_still", "st_wait_strong", "st_look_sky", "st_still", "st_wait_strong" };
                    static const char* kMil[] = { "st_still", "st_wait_strong", "st_at_ease", "st_look_sky", "st_at_ease" };
                    static const char* kTech[] = { "st_still", "st_wait_strong", "st_look_sky", "st_wait_strong" };
                    // (no st_wave: the owner, 2026-12-07 - "the npc waving movement is weird ... with one arm waving. super bad")
                    // (2026-12-08, calm talk - engine/talk_calm.h: the talkers' list was acted capture - a handshake, a purchase,
                    //  somebody upset, a big laugh, explaining with both arms - at full size, a new one every 13 s, with the
                    //  talking hand on top every 7 - 10 s. Now the generated talking and listening loops of the bar's groups.)
                    static const char* kTalkersCalm[] = { "grp_talk_a", "grp_listen", "grp_talk_b", "grp_listen" };
                    static const char* kTalkersOld[] = { "st_laugh_c", "st_happy", "st_handshake", "st_upset", "st_explain", "st_buy" };
                    const bool calm_have = !talkcalm::off() && have("grp_talk_a") && have("grp_listen");
                    const char* const* kTalkers = calm_have ? kTalkersCalm : kTalkersOld;
                    const uint32_t n_talkers = calm_have ? 4u : 6u;
                    const uint32_t slot = uint32_t((life_clock + double(v.id) * 3.7) / 13.0);
                    const uint32_t pickn = uint32_t(v.id) * 11u + slot * 7u;
                    const int dress = (v.look >> 4) & 7;
                    const char* extra = nullptr;
                    if (v.style == 6) { if ((pickn / 3u) % 2u == 0u) extra = kTalkers[pickn % n_talkers]; }
                    else if (v.style >= 8) { }
                    else if (v.style < 5 && (slot + v.id) % 2u == 1u) {
                        extra = dress <= 1 ? kMil[pickn % (sizeof(kMil) / sizeof(kMil[0]))]
                              : dress == 3 ? kTech[pickn % (sizeof(kTech) / sizeof(kTech[0]))]
                              : kCivil[pickn % (sizeof(kCivil) / sizeof(kCivil[0]))];
                    }
                    if (have(extra)) loop_nm = extra;
                }
                // HOW PEOPLE STAND, TALK AND LISTEN (2026-12-24, npc/stand_life.h): one speaks, the others listen to him; who
                // waits has ways of his own. VIBE_OLD_STAND=1: the stances above, as before (to compare)
                static const bool kOldStand = std::getenv("VIBE_OLD_STAND") != nullptr;
                if (!kOldStand && v.style <= 7 && npc::mood_of(v.mood) == npc::Mood::Calm && a.unarmed && have(npc::standlife::kWait[0])) { vibe::fn_part([&] {
                    auto& stances = eng.sys<StancesSys>();
                    namespace sl = npc::standlife;
                    using Reaction = npc::town::Reaction;
                    const bool pair = (v.civic.reaction == Reaction::Talk || v.civic.reaction == Reaction::Listen) && v.civic.partner >= 0 && size_t(v.civic.partner) < eng.npc_views_.size();
                    const uint32_t me = uint32_t(v.id);
                    sl::Stand st;
                    if (pair) {
                        // (two who met: who has the word is the town's - npc_town.cpp)
                        talk_to = int(v.civic.partner);
                        const uint32_t group = std::min(me, uint32_t(eng.npc_views_[size_t(talk_to)].id));
                        const sl::Turn now = sl::turn_of(group, life_clock);
                        chat_with = talk_to; fchat = { true, v.civic.reaction == Reaction::Talk, false, now.t, now.n };
                        st = v.civic.reaction == Reaction::Talk ? sl::speaking(me, now.n) : sl::listening(me, group, now);
                    } else if (v.style == 6) {
                        static std::vector<int> ring;
                        ring.clear();
                        uint32_t group = me;
                        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
                            const npc::View& o = eng.npc_views_[i];
                            if (o.kind != npc::Kind::Person || o.hidden || o.id == v.id || o.style != 6 || o.pose != npc::Pose::Stand || glm::distance(o.pos, v.pos) > 2.8f) continue;
                            ring.push_back(int(i)); group = std::min(group, uint32_t(o.id));
                        }
                        if (ring.empty()) return;
                        const sl::Turn now = sl::turn_of(group, life_clock);
                        float best = sl::bid(me, now.n); int speaker = -1;
                        for (int i : ring) if (const float b = sl::bid(eng.npc_views_[size_t(i)].id, now.n); b > best) { best = b; speaker = i; }
                        // (who speaks looks round his listeners, three seconds each)
                        talk_to = speaker >= 0 ? speaker : ring[sl::mix(me, uint32_t(life_clock / 3.1)) % uint32_t(ring.size())];
                        chat_with = talk_to; fchat = { true, speaker < 0, sl::laughs(group, now.n) && now.t < 3.2f, now.t, now.n };
                        st = speaker >= 0 ? sl::listening(me, group, now) : sl::speaking(me, now.n);
                    } else if (v.style <= 2) st = sl::waiting(me, life_clock, ((v.look >> 4) & 7) <= 1 || npc::is_police(v.look));
                    else if ((v.style != 3 && v.style != 7) || !stances.ok()) return;      // (7: who looks at something - a rack of clothes, a view - stands as anybody does, 2027-01-02: it was one clip with the arms folded, a cup in the one hand)
                    // (2027-01-01: a posture worked out on his own body, by what people were seen to do - docs/animation/standing.md; who speaks or laughs has the
                    //  clip's arms on it. The clip is given all the same: what the animator falls back on)
                    if (stances.ok()) {
                        const bool laughs = st.clip == sl::kLaugh, speaks = fchat.on && fchat.mine;
                        stands_as = stances.stands(v, people_look(a.person, a.dress), life_clock, fchat.on, speaks || laughs);
                        if (stands_as.row >= 0 && !st.clip) st.clip = sl::kWait[0];
                        if (stands_as.row >= 0 && st.clip == sl::kNeck) st = { sl::kWait[0] };
                    }
                    loop_nm = have(st.clip) ? st.clip : nullptr; bc_time = st.at; live_stand = true;
                }); }
                // THE CROWD (npc/crowd.h): startled (st_scared) then looking toward the sound; hiding: crouched
                // (below), the scared clip over the upper body - the hands to the head; round a body: looking,
                // at a phone, down on a knee (wk_plant: one knee to the ground), shaken (st_upset).
                switch (npc::mood_of(v.mood)) {
                case npc::Mood::Alert: loop_nm = npc::manner_of(v.mood) == 1 ? either(wl::kDuck, "st_scared") : nullptr; break;      // (the look layer turns the head to the sound; no hand over the eyes)
                case npc::Mood::Hide: loop_nm = npc::armed::armed_now(v) ? nullptr : either(wl::kDuck, nullptr); break;
                case npc::Mood::Gather: {
                    const uint8_t mn = npc::manner_of(v.mood);
                    if (mn == npc::kRingKneel) loop_nm = either(wl::kTend, "wk_plant");
                    else if (mn == npc::kRingUpset) loop_nm = either(wl::kShaken, "st_upset");
                    else if (mn == npc::kRingPhone) loop_nm = either(wl::kCall, "look_phone");
                    else if (mn == npc::kRingWatch) loop_nm = nullptr;      // (looking at the body on the ground: the look layer - was look_far, a hand over the eyes at 3 m)
                    else loop_nm = nullptr;          // (pointing: the arm is the life layers', at View::aim)
                    break; }
                default: break;
                }
            } else if (v.pose == npc::Pose::Walk && walk_clip_on) {
                // (a way of walking of its own once it is under way: its first and last steps are
                //  the plain walk's, which has starts and stops - a walking clip slowed to a
                //  third of its pace is a body wading)
                loop_nm = walk_loop; loop_walk = loop_nm != nullptr;
            }
            });
            if (kShow && v.pose != npc::Pose::Walk && v.pose != npc::Pose::Run && !loop_seat) loop_nm = kShow;
            if (loop_nm && rtm0.find_clip(loop_nm) < 0) { loop_nm = nullptr; loop_seat = loop_walk = false; }
            // COMBINED. On top of that clip, part of the time, another one over part of the body
            // (just stood still - see HOLD WHAT IS SHOWN: the plain stand until it has stood a while; not when frightened)
            if (v.pose == npc::Pose::Stand && !stood_a_while && npc::mood_of(v.mood) == npc::Mood::Calm) loop_nm = nullptr;
            // THE BAR'S CROWD (above, bc_dance / bc_role): a dance of the set at the beat's place; a group's talker,
            // listener or laugher (a laugh from its beginning). Whatever is not in the cooked set stays as before.
            if (bc_dance[k].clip >= 0 && have(barcrowd::kDances[bc_dance[k].clip].name)) {
                loop_nm = barcrowd::kDances[bc_dance[k].clip].name; bc_time = bc_dance[k].time;
            } else if (bc_role[k].doing != barcrowd::Doing::Alone) {
                const barcrowd::Doing d = bc_role[k].doing;
                const char* nm = d == barcrowd::Doing::Talk ? (bc_role[k].variant ? "grp_talk_b" : "grp_talk_a") : d == barcrowd::Doing::Laugh ? "grp_laugh" : "grp_listen";
                if (have(nm)) { loop_nm = nm; bc_group = true; if (d == barcrowd::Doing::Laugh) bc_time = bc_role[k].t; }
                // (calm talk, engine/talk_calm.h: the talker's arms half the listening loop's - half the swing of the talking hands)
                if (d == barcrowd::Doing::Talk && bc_group && !talkcalm::off() && have("grp_listen")) { layer_nm = "grp_listen"; layer_mask = anim::LayerMask::Arms; bc_calm_arms = true; }
            }
            if (tp && !tp->own_clip) { loop_nm = have(tp->clip) ? tp->clip : nullptr; bc_time = -1.0f; bc_group = false; }      // (talked to: the plain stand, or the serve's clip)
            // WHAT HE DOES WHILE HE STANDS ABOUT (npc/pastime.h): a clip of life_motion.qanim, from its start; the thing in the hand is below
            vibe::fn_part([&] {
            {
                const npc::pastime::Kind now = npc::pastime::of(v.act_t);
                if (v.kind == npc::Kind::Person && v.pose == npc::Pose::Stand && v.act == npc::Act::None && (v.style <= 4 || v.style == npc::sports::resting) &&
                    now != npc::pastime::None && !tp && near_[k].car < 0 && npc::mood_of(v.mood) == npc::Mood::Calm && a.unarmed) {
                    static const char* kPast[npc::pastime::kKinds] = { nullptr, "kimodo_life_smoke_a", "kimodo_life_smoke_b", "kimodo_life_smoke_out", "kimodo_life_phone_call",
                        "kimodo_life_photo", "kimodo_life_search_pockets", "kimodo_life_search_ground", "kimodo_life_search_squat", "kimodo_life_tie_shoe",
                        "kimodo_life_cold_hands", "kimodo_life_jog_rest", "kimodo_life_stretch_thigh", "kimodo_life_stretch_calf" };
                    if (a.pastime != now) { a.pastime = now; a.pastime_t = 0.0f; } else a.pastime_t += dt;
                    pastime = now;
                    const bool loops = npc::pastime::smoking(now) || now == npc::pastime::Phone || now == npc::pastime::ColdHands;
                    if (have(kPast[now])) { loop_nm = kPast[now]; layer_nm = nullptr; if (!loops) bc_time = a.pastime_t; }
                    else if (!loops) loop_nm = nullptr;
                } else a.pastime = 0;
            }
            });
            // FRIENDS ON THE BEACH (people/beach_play.h): the clip and its time are the game's, or how far down on the sand he is.
            if (beachplay::at_it(v) && !tp) {
                const beachplay::Clip bp = beachplay::clip(v);
                if (have(bp.name)) { beach_at = true; loop_nm = bp.name; bc_time = bp.t; layer_nm = nullptr; }
            }
            // THE PARTY CENTRE (people/party_play.h): dances on the club's beat, a throw on its lane's clock
            if (partyplay::at_it(v) && !tp) {
                const partyplay::Clip pc = partyplay::clip(v, eng.sys<PartySys>().party_beats());
                if (have(pc.name)) { party_at = true; loop_nm = pc.name; bc_time = pc.t; party_share = pc.share; party_mirror = pc.mirror; layer_nm = nullptr; }
            }
            // (a second turn with a period of its own, so the two do not change together):
            // talking hands on somebody who leans back, a head that talks to the neighbour at
            // the bar, a head that looks about on a body that walks or stands, and on a plain
            // seat an upper body with a phone or one that sits at ease.
            auto is = [&](const char* nm) { return loop_nm && std::string(loop_nm) == nm; };
            const int turn2 = turn(3, 9.5);
            vibe::fn_part([&] {
            if (v.pose == npc::Pose::Sit) {
                fidgets = 1.0f;
                if (at_desk) { fidgets = desk_do == 2 ? 1.0f : 0.3f; free_hands = desk_do == 2 ? 3 : desk_do == 3 ? 0 : 2; }
                else if (v.style == 5 || v.style == 6) { fidgets = 0.3f; }      // (lying on a sunbed or a towel: the held pose, no seated clip over it)
                // (2026-12-14, agent "passenger"; the owner, the intro: "the person sitting behind Ritler has his arms moving very
                //  weirdly") A PASSENGER RIDING (npc::kStyleRider: the story's bus) got the plain seat's upper-body clips - a stretch,
                //  a raised hand, a laugh, elbows to the knees, a doze - every 16 s, laid over the seat pose that puts his hands on
                //  his thighs: the clip pulled the arms up and the hand targets pulled them back, at a stretch's pace. Riding, the hands
                //  rest on the thighs (the plain seat's places, below) and only the small shifts move them.
                else if (v.style == npc::kStyleRider || at_machine) { fidgets = 0.25f; }
                else if (live_seat) { fidgets = 0.0f; layer_nm = seat_over; }      // (the clips have their own small habits)
                else if (!loop_nm) {
                    // (2026-11-29, the owner: "many soldiers that are sitting are holding their hand in front of
                    //  them. not holding anything". A third of them played the phone clip with no phone, and
                    //  the list below had a book, a phone, a notebook and a cup - none of them drawn. Until
                    //  those things exist only what needs nothing in the hand is played.)
                    if (v.id % 3 != 0) layer_nm = "sit_idle";
                    // (2026-11-29: and, two turns in three, one of the seated clips' upper body - a
                    //  book, a doze, a phone call, elbows on the knees, a stretch, a notebook, a cup)
                    static const char* kSeat[] = { "si_doze", "si_lean_fwd", "si_stretch", "si_listen", "si_laugh", "si_raise_hand" };
                    const uint32_t sslot = uint32_t((life_clock + double(v.id) * 5.3) / 16.0);
                    if ((sslot + v.id) % 3u != 0u) {
                        const char* nm = kSeat[(uint32_t(v.id) * 5u + sslot * 3u) % (sizeof(kSeat) / sizeof(kSeat[0]))];
                        if (have(nm)) { layer_nm = nm; free_hands = 0; }
                    }
                } else if (is("table_idle") && turn2 == 0) { layer_nm = "table_talk"; layer_mask = anim::LayerMask::Arms; }
                else if ((is("bar_idle") || is("bar_sit")) && turn2 == 0) { layer_nm = "bar_talk"; layer_mask = anim::LayerMask::Head; }
                // (the hand with the fork or the glass is the right one)
                if (is("table_eat") || is("table_drink") || is("bar_sit")) free_hands = 1;
            } else if (v.pose == npc::Pose::Work) {
                fidgets = is("cashier_idle") ? 0.8f : 0.25f;
                free_hands = is("cashier_idle") ? 3 : 1;
            } else if (v.pose == npc::Pose::Stand) {
                fidgets = 1.0f;
                if (is("look_phone")) free_hands = 0;
                else if (is("look_far")) free_hands = 1;
                if (v.style < 5 && !live_stand && stood_a_while && (!loop_nm || is("look_hips") || is("look_far")) && turn2 == 0) { layer_nm = have("look_around") ? "look_around" : "look_crossed"; layer_mask = anim::LayerMask::Head; }
                if (v.style == 6) fidgets = 0.5f;
                if (live_stand && loop_nm) fidgets = talk_to >= 0 ? 0.0f : 0.35f;      // (the clip has its own small habits)
                if (stands_as.row >= 0 && loop_nm) {      // (a hand that lies on something stays there; a free one may scratch a head)
                    const anim::stance::Stance& s = eng.sys<StancesSys>().table().rows[size_t(stands_as.row)];
                    for (int h = 0; h < 2; ++h) if (!anim::stance::free_arm(npc::standlife::arm_of(s, stands_as.left, h)) || anim::stance::holds_arm(npc::standlife::arm_of(s, stands_as.left, 1 - h))) stands_as.free &= uint8_t(~(1 << h));
                    if (stands_as.phone) stands_as.free &= uint8_t(~2); if (!stands_as.free) fidgets = 0.0f;
                }
                if (v.style == 5 || v.style == 7) fidgets = 0.3f;
                if (v.style == 12) fidgets = 0.0f;      // (the bartender's hands are at work - 2026-12-07: a head scratch / neck rub over the shaker put the forearm through her head)
                if (v.style == npc::kStyleGuard) { fidgets = 0.0f; free_hands = 0; layer_nm = nullptr; }      // (a guard: both hands on the rifle, no clip over the arms - ARMED GUARDS)
                if (npc::mood_of(v.mood) != npc::Mood::Calm) { fidgets = 0.0f; layer_nm = nullptr; }
                if (npc::mood_of(v.mood) == npc::Mood::Hide && !npc::armed::armed_now(v) && !have(wl::kDuck)) { layer_nm = "st_scared"; layer_mask = anim::LayerMask::UpperBody; free_hands = 0; }
            } else if (v.pose == npc::Pose::Walk && std::abs(v.speed) > 0.3f) {
                // (walking, the head is the walk's own, and glances about by the look layer. Until
                //  2026-11-26 a third of the time the head of "look_around" was laid over the walk: a
                //  head turning on a clock of its own over a body that walks on.)
                if (loop_walk) free_hands = walk_way.free;
            }
            });
            if (!have(layer_nm)) layer_nm = nullptr;
            if (beach_at || party_at) { layer_nm = nullptr; fidgets = 0.0f; free_hands = 0; }
            if (tp) { layer_nm = nullptr; fidgets = 0.0f; }      // (talked to: no head that looks about, no hand to the hair)
            // VIBE_LOG_SEATED=1 ("passenger"): once a second, every seated person within 8 m of the player - style, loop, layer, fidgets
            if (static const bool kLogSeated = std::getenv("VIBE_LOG_SEATED") != nullptr; kLogSeated && v.pose == npc::Pose::Sit && eng.frame_number_ % 60u == 0u &&
                glm::distance(v.pos, eng.player_.position) < 8.0f)
                log::infof("[seated] id %u style %d at (%.1f %.1f %.1f): loop %s, layer %s, fidgets %.2f, free hands %d", unsigned(v.id), int(v.style), double(v.pos.x), double(v.pos.y), double(v.pos.z),
                           loop_nm ? loop_nm : "-", layer_nm ? layer_nm : "-", double(fidgets), free_hands);
        });
        }
        // A GUN IN THE HANDS IS HELD BY THE ANIMATOR'S OWN CHAIN - NO CLIP OVER IT (2026-12-13; the owner: "their pistol is
        // floating. their posture is wrong"). Traced on one officer (VIBE_LOG_NPC_HOLD): walking he played the walk loop
        // (kWalkClip), standing a while a look-about loop, crouched behind cover the "scared" upper body - all ACTION clips,
        // and an action clip is the whole pose: the animator fits no hands to the gun under one and makes no weapon frame
        // (wrist to grip 0.6 - 1.4 m, the gun drawn at the model's origin or in the air before the chest with the arms
        // swinging beside it). With the gun in his hands - Item::Pistol / Item::Rifle, or aiming (wanted_world.cpp) - he gets
        // no loop, no layer, no fidgets: the animator's own locomotion walks and stands him and its arms chain holds the gun
        // (low ready, aimed through the sights).
        // (2026-12-13, agent "pistol": HE KEEPS HIS CLIP. The animator now runs the weapon chain over an action clip -
        //  in.arms_over_clip below, anim/character_animator.h: wrist to grip 0.07 m with the walk loop as without. Only what
        //  would move the ARMS by itself stays off: the layer clip and the fidgets.)
        {
            glm::vec3 probe(0.0f);
            if (near_[k].car < 0 && v.act == npc::Act::None && v.pose != npc::Pose::Sit && (npc::armed::gun_in_hands(v.item) || wanted_npc_aim(near_[k].view, probe))) {
                layer_nm = nullptr; fidgets = 0.0f; free_hands = 0;
            }
        }
        const glm::vec3 fwd(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
        net::PlayerState s{};
        s.px = v.pos.x; s.py = v.pos.y + game::Player::kHalfExtents.y; s.pz = v.pos.z;
        // (on a seat with a clip: the model stands on the floor in front of it, the clip sits)
        if (loop_seat) s.py -= float(npc::kSeatHeightCm[v.style == 1 ? 1 : 0]) * 0.01f;
        s.vx = fwd.x * v.speed; s.vz = fwd.z * v.speed;
        s.yaw = v.yaw; s.flags = net::kFlagGround;
        // THE BEACH'S EVENING (2026-12-06; engine/beach_party.h dance_pose): somebody on the dance floor (style 13) and the
        // DJ (14) move to the beat of the track that plays - no clip: the whole body shifts and turns a little (here), the
        // knees dip, the shoulders twist against the hips, the hands and the head go with it (below, through the
        // animator's own inputs). Each person has a way, a size and a lag of his own. Without a beat they stand.
        beachparty::Dance dnc; bool dances = false;
        vibe::fn_part([&] {
        if (v.pose == npc::Pose::Stand && (v.style == 13 || v.style == 14 || v.civic.performing) && v.act == npc::Act::None && near_[k].car < 0 && !run) {
            const BeachPartyNow& P = eng.sys<BeachSys>().beach_party_now();
            static const bool kNoDance = std::getenv("VIBE_NO_BEACH_DANCE") != nullptr;      // the beach bar's dancers and its DJ stand still
            if (v.civic.performing && !kNoDance) {
                const float beat=v.civic.phase*1.75f;
                dnc=beachparty::dance_pose(beat,uint32_t(v.id),.58f);
                const float spread=.045f+.145f*(1.f+std::cos(3.14159265f*beat));
                for (int h=0;h<2;++h) {
                    dnc.hand[h][0]=h?spread:-spread;
                    dnc.hand[h][1]=1.31f+.03f*std::sin(beat*3.14159265f);
                    dnc.hand[h][2]=-.42f;
                }
                dances=true;
            }
            else if (v.style == 14) { dnc = beachparty::dj_pose(P.beat.beats, P.slot > beachparty::Day ? P.energy : 0.0f); dances = !kNoDance; }
            else if (P.slot > beachparty::Day && P.beat.on && !kNoDance && bc_dance[k].clip < 0) { dnc = beachparty::dance_pose(P.beat.beats, uint32_t(v.id), P.energy); dances = true; }
            if (dances) {
                s.px += std::cos(v.yaw) * dnc.sway; s.pz += std::sin(v.yaw) * dnc.sway;
                s.yaw = v.yaw + dnc.turn;
            }
        }
        });
        // THE BAR'S CROWD: a group's people turn to its middle (a greeting's two to each other), eased - and back to
        // where the NPC engine faces them when it is over; a hug's two step toward each other and back.
        const auto hug_env = [](float t) { return glm::smoothstep(0.0f, 0.6f, t) * (1.0f - glm::smoothstep(2.6f, 3.2f, t)); };
        { vibe::fn_part([&] {
            // (how far he is turned from the way he stands. It was the way itself, eased after his own: a barman's turn is done in half a
            //  second, he was behind it by 53 degrees, and was round in one picture as he set off - 2027-01-02, people/odd_moves.h)
            static float face_off[kNpcBodies];
            static uint32_t face_of[kNpcBodies] = {};
            const size_t fb = size_t(body_of[k]);
            const barcrowd::Role& R = bc_role[k];
            float& off = face_off[fb];
            if (a.fresh_pose || face_of[fb] != a.id || near_[k].car >= 0) { face_of[fb] = a.id; off = 0.0f; }
            const bool stands = v.pose == npc::Pose::Stand;
            float want = v.yaw;
            if (R.face && stands) {
                const float dx = R.face_x - v.pos.x, dz = R.face_z - v.pos.z;
                if (dx * dx + dz * dz > 0.04f) want = std::atan2(dx, -dz);
            }
            // A GUARD AT HIS POST (npc.h ARMED GUARDS, 2026-12-09) turns to watch the player who comes within kGuardWatch m - at a
            // guard's pace (slower than a talker's turn), back to his post's way when the player has gone. This machine's own player.
            constexpr float kGuardWatch = 25.0f;
            static const bool kNoWatch = std::getenv("VIBE_GUARD_NO_WATCH") != nullptr;      // VIBE_GUARD_NO_WATCH=1: guards keep their post's way when the player comes near (side views of the low ready)
            const bool watch = !kNoWatch && v.style == npc::kStyleGuard && npc::dress_of(v.look) == npc::Dress::Soldier && near_[k].car < 0 &&
                               glm::distance(glm::vec2(eng.player_.position.x, eng.player_.position.z), glm::vec2(v.pos.x, v.pos.z)) < kGuardWatch;
            if (watch) want = std::atan2(eng.player_.position.x - v.pos.x, -(eng.player_.position.z - v.pos.z));
            const float go = std::remainder(std::remainder(want - v.yaw, 6.2831853f) - off, 6.2831853f), quick = stands ? (v.style == npc::kStyleGuard ? 1.6f : 2.5f) : 5.0f;
            off = std::remainder(off + glm::clamp(go * std::min(1.0f, dt * quick), -3.2f * dt, 3.2f * dt), 6.2831853f);
            if (std::abs(off) > 0.01f) s.yaw = v.yaw + off;
            if (R.doing == barcrowd::Doing::Hug && R.look >= 0) {
                const glm::vec3 o = eng.npc_views_[size_t(near_[size_t(R.look)].view)].pos;
                const glm::vec2 d(o.x - v.pos.x, o.z - v.pos.z);
                const float L = glm::length(d);
                const float step = std::clamp((L - 0.42f) * 0.5f, 0.0f, 0.55f) * hug_env(R.t);
                if (L > 1e-3f) { s.px += d.x / L * step; s.pz += d.y / L * step; }
            }
        });
        }
        // ARMED AND AIMING (wanted_world.cpp: an armed person who fires, or has just): turned to the target, the rifle up
        glm::vec3 aim_at(0.0f);
        bool aims_w = near_[k].car < 0 && npc::armed::armed_now(v) && v.act == npc::Act::None && v.pose != npc::Pose::Sit && wanted_npc_aim(near_[k].view, aim_at);
        // VIBE_TEST_STANCE=<n>[,1]: every officer with his pistol out holds himself so (npc/cover_stance.h Stance; 7 aims at the player too), 1: down behind his cover (pictures of each)
        static const char* kStance = std::getenv("VIBE_TEST_STANCE");
        if (kStance && kStance[0] == '7' && near_[k].car < 0 && npc::is_police(v.look) && npc::armed::armed_now(v) && v.act == npc::Act::None && v.pose != npc::Pose::Sit) { aims_w = true; aim_at = eng.player_.eye_position(); }
        // (a client is told only the shots - Event::NpcFire. An officer who stands or walks with his pistol out - Item::Pistol in
        //  his view, npc/officer_duty.h: he warns or holds somebody - aims it the way the host turned him, level.)
        if (!aims_w && eng.npc_->replica() && near_[k].car < 0 && npc::is_police(v.look) && npc::Item(v.item & 15) == npc::Item::Pistol && v.act == npc::Act::None && (v.pose == npc::Pose::Stand || v.pose == npc::Pose::Walk)) {
            aim_at = v.pos + glm::vec3(std::sin(v.yaw) * 20.0f, 1.35f, -std::cos(v.yaw) * 20.0f);
            aims_w = true;
        }
        const size_t wound_slot = size_t(near_[k].view);
        const int crew = eng.medic_ && wound_slot >= npc::kMaxViews ? eng.medic_->slot(v) : -1;
        auto* wound = crew >= 0 ? &eng.medic_->crew[crew].injury :
            hotel_cast::member(int(wound_slot)) ? &solstice::room().cast.at(int(wound_slot)).injury :
            wound_slot < npc::kMaxViews ? &eng.npc_injury_[wound_slot] : nullptr;
        auto* injury = wound && near_[k].car < 0 && v.kind == npc::Kind::Person &&
            v.pose != npc::Pose::Sit && !v.hidden && wound->person(v.id,v.look) ? wound : nullptr;
        const bool crawling = injury && injury->gait.low > .1f;
        const bool performing = !injury && !aims_w && near_[k].car < 0 && v.style==npc::gallery::style &&
                                v.pose==npc::Pose::Stand && v.act==npc::Act::None && npc::gallery::open(g_npc_hours) &&
                                npc::mood_of(v.mood)==npc::Mood::Calm && npc::gallery::at_bays(v.pos-gallery_origin);
        const auto beat = performing ? gallery_session.pose(v.id) : npc::gallery::Beat{};
        const bool sport = !injury && !aims_w && !a.die && near_[k].car < 0 && v.kind==npc::Kind::Person &&
            (npc::sports::active(v.style) || (npc::football::playing(v.style) &&
             npc::football::action(v.act_t)!=npc::football::Move::Rest)) &&
            v.pose==npc::Pose::Stand && v.act==npc::Act::None &&
            npc::mood_of(v.mood)==npc::Mood::Calm && !v.hidden && !v.item;
        if (sport) {
            loop_nm=layer_nm=nullptr;
            fidgets=0.f;
            free_hands=0;
            s.yaw=v.yaw;
        }
        if (beach_at && v.pose == npc::Pose::Stand) s.yaw = npc::beachlife::heading(v.yaw, v.style, v.act_t);
        const bool aims = !crawling && (aims_w || beat.raised);
        vibe::fn_part([&] {
        if (performing) {
            // Gallery guests have no inventory weapon. Bypass the civilian
            // standing loop and use the rifle stance for the entire cycle.
            loop_nm=layer_nm=nullptr;
            fidgets=0.f;
            free_hands=0;
            s.yaw=gallery_pose::lane_yaw;
            s.pitch=gallery_pose::pitch(beat);
            if (beat.raised) s.flags|=net::kFlagAim;
        } else if (aims) {
            // Keep the real velocity above for lateral and backward strides.
            // Only turn the character frame towards the current focus.
            s.flags|=net::kFlagAim;
            const glm::vec3 d = aim_at - (v.pos + glm::vec3(0.0f, 1.5f, 0.0f));
            const float hd = glm::length(glm::vec2(d.x, d.z));
            if (hd > 0.3f) { s.yaw = std::atan2(d.x, -d.z); s.pitch = std::atan2(d.y, hd); }
        }
        });
        s.move = (v.pose == npc::Pose::Walk || run) ? net::kMoveFwd : 0;
        if (run) s.move |= net::kMoveSprint;
        if (a.fresh_pose) { a.thrown_t = 1e9f; a.reel = -1; }
        // HIT, AND STILL ON HIS FEET (anim/hit_takes.h): the motion is played in place and its own travel and turn move the body off
        // his place in the world, where he waits (NpcInjury::reeling); then he finds back to it as he walks on.
        float reel_w = 0.0f;
        if (a.reel >= 0) vibe::fn_part([&] {
            const float dur = eng.anim_set_.runtime->clip(a.reel).duration;
            if (near_[k].car >= 0 || v.act != npc::Act::None || v.pose == npc::Pose::Sit || v.hidden) { a.reel = -1; return; }
            if (a.reel_new) {
                a.reel_new = false; a.reel_yaw = s.yaw + a.reel_turn; a.reel_from = a.reel_at; a.reel_room = 1.0f;
                const glm::vec3 m = a.animator->action_root(a.reel, dur).t * glm::vec3(a.reel_mirror ? -1.0f : 1.0f, 0.0f, 1.0f);
                const glm::vec3 w(std::cos(a.reel_yaw) * m.x - std::sin(a.reel_yaw) * m.z, 0.0f, std::sin(a.reel_yaw) * m.x + std::cos(a.reel_yaw) * m.z);
                if (const float L = glm::length(w); eng.physics_ && L > 0.05f)
                    if (const auto wall = eng.physics_->raycast_static(v.pos + glm::vec3(0.0f, 0.9f, 0.0f), w / L, L + 0.4f); wall.hit) a.reel_room = glm::clamp((wall.distance - 0.4f) / L, 0.0f, 1.0f);
            }
            a.reel_t += dt;
            const anim::Transform r = a.animator->action_root(a.reel, std::min(a.reel_t, dur));
            const glm::vec3 m = r.t * glm::vec3(a.reel_mirror ? -1.0f : 1.0f, 0.0f, 1.0f) * a.reel_room, f = r.r * glm::vec3(0.0f, 0.0f, -1.0f);
            const float back = anim::hits::left(a.reel_t - dur), ease = anim::hits::left(a.reel_t);
            const glm::vec3 was = a.reel_at;
            a.reel_at = (glm::vec3(std::cos(a.reel_yaw) * m.x - std::sin(a.reel_yaw) * m.z, 0.0f, std::sin(a.reel_yaw) * m.x + std::cos(a.reel_yaw) * m.z) + a.reel_from * ease) * back;
            a.reel_turn = std::atan2(f.x, -f.z) * (a.reel_mirror ? -1.0f : 1.0f) * back;
            s.px += a.reel_at.x; s.pz += a.reel_at.z; s.yaw += a.reel_turn;
            if (dt > 1e-4f) { s.vx += (a.reel_at.x - was.x) / dt; s.vz += (a.reel_at.z - was.z) / dt; }
            if (a.reel_t < dur) reel_w = 1.0f;
            else if (a.reel_t > dur + anim::hits::kReturn) { a.reel = -1; a.reel_at = glm::vec3(0.0f); a.reel_turn = 0.0f; }
        });
        if (a.thrown_t < anim::stagger::kBack) {      // (THROWN BACK A STEP by a shot he survived: anim/stagger.h)
            a.thrown_t += dt;
            if (near_[k].car < 0 && v.kind == npc::Kind::Person && v.pose != npc::Pose::Sit) {
                const float w = anim::stagger::at(a.thrown_t), r = anim::stagger::rate(a.thrown_t);
                s.px += a.thrown.x * w; s.pz += a.thrown.z * w;
                s.vx += a.thrown.x * r; s.vz += a.thrown.z * r;
            }
        }
        anim::CharacterAnimationInput in;
        // IN A FIGHT (npc/cover_stance.h): crouched behind his cover, half up over it, leaning out past a corner, bent over on the run -
        // how far, eased for each body. It goes in as a player's own crouch does: the eye, the gun and where his shots leave come down with it.
        float fight_duck = -1.0f, fight_deep = 0.0f, fight_lean = 0.0f, fight_lift = 0.0f, fight_back = 0.0f, fight_stoop = 0.0f, fight_ahead = 0.0f, fight_low = 0.0f, fight_tuck = 0.0f, fight_look = 1e9f;
        bool fight_kneel = false; uint32_t fight_looks = 0;
        vibe::fn_part([&] {
            struct Held { float crouch = 0.0f, deep = 0.0f, lean = 0.0f, lift = 0.0f, back = 0.0f, stoop = 0.0f, ahead = 0.0f, was = 0.0f, push = 0.0f, tuck = 0.0f; bool knee = false; float look_t = 0.0f; uint32_t looks = 0, of = 0; };
            static Held held[kNpcBodies];
            namespace cb = npc::combat;
            Held& h = held[size_t(body_of[k])];
            auto stance = cb::Stance(npc::manner_of(v.mood));
            bool down = npc::mood_of(v.mood) == npc::Mood::Hide, fights = npc::armed::armed_now(v) && near_[k].car < 0 && v.act == npc::Act::None && v.pose != npc::Pose::Sit &&
                (down || npc::mood_of(v.mood) == npc::Mood::Calm);
            if (kStance && fights && npc::is_police(v.look)) { stance = cb::Stance(std::atoi(kStance) & 7); down = std::strstr(kStance, ",1") != nullptr; }
            const float pace = std::abs(v.speed);
            const bool shows = aims && (!down || stance == cb::Stance::Blind);      // (down he does not aim, whatever the fight has him aim at)
            // (on the knee when he has come to a stand, or nearly: braking he goes down onto it out of the last step; a step of half a metre is made crouched)
            const bool slows = h.of == a.id && dt > 1e-4f && h.was - pace > 1.5f * dt;
            const bool still = pace < (slows ? 1.7f : h.knee ? 0.45f : 0.20f);
            cb::Hold want = fights ? cb::hold_of(stance, down, aims, run, still) : cb::Hold{};
            float& duck = g_duck[size_t(body_of[k])];
            const bool starts = duck > 0.0f && fights;
            if (starts) want = cb::ducked(want, run);
            duck = std::max(0.0f, duck - dt);
            const bool fresh = a.fresh_pose || h.of != a.id;
            h.of = a.id;
            const auto ease = [&](float& x, float to, float rate) { x = fresh ? to : x + (to - x) * (1.0f - std::exp(-rate * dt)); };
            // (HE THROWS HIMSELF INTO IT: filmed, the trunk is 31 degrees over in the first steps and 19 when he runs; braking it comes up)
            const float gains = fresh || dt < 1e-4f ? 0.0f : glm::clamp((pace - h.was) / dt / 6.0f, -1.0f, 1.0f);
            h.was = pace;
            ease(h.push, run ? gains : 0.0f, 10.0f);
            if (run && fights) want.stoop = std::max(want.stoop + (h.push > 0.0f ? 0.30f : 0.26f) * h.push, 0.02f);
            h.knee = want.kneel;
            ease(h.crouch, want.crouch, starts ? 16.0f : want.crouch > h.crouch ? 9.0f : 6.5f);      // (down quicker than up)
            ease(h.deep, want.deep, starts ? 14.0f : 8.0f); ease(h.ahead, want.ahead, 8.0f);
            ease(h.lean, want.lean, 8.0f);
            ease(h.lift, want.lift, 9.0f); ease(h.back, want.back, 9.0f);
            ease(h.stoop, want.stoop, starts || run ? 14.0f : 7.0f);
            // HE LOOKS ROUND (filmed: who is down behind something looks to one side, to the other, back over it, a second or two each; on the
            // run they look up at where the shots come from now and then)
            h.look_t -= dt;
            if (h.look_t <= 0.0f) { ++h.looks; h.look_t = run ? 0.55f + 0.5f * npc::crowd::hash01(v.id, h.looks) : 0.8f + 1.3f * npc::crowd::hash01(v.id, h.looks); }
            if (fights && !shows && (down || run)) {
                const float r = npc::crowd::hash01(v.id + 77u, h.looks);
                if (run) { if ((h.looks & 1u) && r < 0.75f) { const glm::vec3 d = eng.player_.position - v.pos; fight_look = glm::clamp(std::remainder(std::atan2(d.x, -d.z) - s.yaw, 6.2831853f), -1.15f, 1.15f); } }
                else fight_look = (h.looks % 3u) == 0u ? 0.0f : ((h.looks & 1u) ? 1.0f : -1.0f) * (0.45f + 0.65f * r);
            }
            if (!fights && h.crouch < 0.02f && h.deep < 0.02f) return;
            ease(h.tuck, want.kneel && !shows ? 1.0f : 0.0f, 9.0f);
            fight_tuck = h.tuck; fight_looks = h.looks; fight_kneel = want.kneel; fight_low = want.low; fight_ahead = h.ahead;
            fight_duck = h.crouch; fight_deep = h.deep; fight_lean = h.lean;
            fight_lift = h.lift; fight_back = h.back; fight_stoop = h.stoop;
            s.crouch = h.crouch;
            if (h.crouch > 0.05f || h.knee || h.deep > 0.05f || stance != cb::Stance::None) loop_nm = layer_nm = nullptr, loop_walk = false;      // (a walking clip is a whole body upright: crouched he steps aside by the animator's own crouched steps)
        });
        net::RemoteFrame rf = net::remote_animation_input(s, in, 1.0f);      // (the model's own size: theirs is their look's - not a player's soldier)
        if (fight_duck >= 0.0f) {
            const float out = npc::combat::kLeanReach * std::sin(fight_lean), low = fight_deep + npc::combat::kLeanReach * (1.0f - std::cos(fight_lean));
            in.lean = fight_lean; in.gun_lift = fight_lift; in.gun_back = fight_back; in.stoop = fight_stoop;
            in.kneel = fight_kneel; in.kneel_low = fight_low;
            if (fight_look < 1e8f) { in.has_look_at = true; in.look_at = glm::vec3(6.0f * std::sin(fight_look), 1.58f - low - 0.25f, -6.0f * std::cos(fight_look)); in.look_weight = 6.0f; in.look_id = 52000u + fight_looks; in.look_quick = true; }
            in.eye_local += glm::vec3(out, -low, -fight_ahead);
            const glm::vec3 w = glm::vec3(rf.model[0]) * out - glm::vec3(0.0f, low, 0.0f) - glm::vec3(rf.model[2]) * fight_ahead;
            rf.eye += w; rf.view_inv[3] += glm::vec4(w, 0.0f);
        }
        in.body_rest = eng.people_ ? eng.people_->rest_of(a.build) : std::span<const glm::vec3>();      // (what he holds is held by HIS arms: character_animator.cpp arms "THE GUN COMES TO THE ARMS")
        auto cup_pose = [&](float grasp) {
            const int id = eng.people_ ? mh_of_build(a.build) : -1;
            const std::string_view name = id >= 0 ? std::string_view(eng.people_->mh_name[id]) : std::string_view{};
            in.hold_posed = true;
            in.hold_pose[1] = anim::cup::pose(id, name, grasp);
        };
        // (the soldiers on the run carry their rifles - only they: running is not being armed. A paramedic
        //  running to somebody wounded - npc/medic.h - had a rifle in his hands, 2026-12-01: the rifle went
        //  with the pose, not with who it is)
        // (and nobody who runs from a shot - THE CROWD, npc/crowd.h; crouched while hiding)
        // (2026-12-09, agent cast2: and the guards at their posts - npc.h ARMED GUARDS, role_of: the rifle at low ready)
        const bool guard_post = v.pose == npc::Pose::Stand && v.style == npc::kStyleGuard && v.act == npc::Act::None && near_[k].car < 0;
        const bool armed_soldier = (run || guard_post || v.act == npc::Act::Hop) && npc::dress_of(v.look) == npc::Dress::Soldier && npc::mood_of(v.mood) != npc::Mood::Flee;
        // (2026-12-10, WANTED: and whoever aims his rifle now - wanted_world.cpp -, and a police officer out of his car: npc/armed.h armed_now)
        // (2026-12-13: an officer with his HANDS FREE has the pistol in its holster - g_holster - and walks, runs and stands as
        //  anybody; it is in his hands only when his view says so, Item::Pistol - npc::World::officer_gun, npc/officer_duty.h.
        //  Until then every officer out of his car held it at the low ready whatever he did.)
        const bool armed_cop = npc::is_police(v.look) && npc::armed::armed_now(v) && npc::armed::gun_in_hands(v.item) && near_[k].car < 0 && npc::mood_of(v.mood) != npc::Mood::Flee;
        // (2026-12-10, agent "cops": and whoever has a gun item in his hands - npc.h Item::Rifle / Item::Pistol: the MR-7 is drawn for both,
        //  there is no handgun model yet; the item itself is not drawn as a carried thing)
        const bool gun_item = npc::armed::gun_in_hands(v.item) && near_[k].car < 0 && v.pose != npc::Pose::Sit;
        bool armed = performing || armed_soldier || aims || armed_cop || gun_item;
        // PUT AWAY (2026-12-13, agent "pistol"): an officer whose pistol has just left his hands is "armed" for 0.75 s more with
        // in.holstered - the animator takes the gun down to the holster on his hip and lets the hands go (WeaponDef::holster;
        // drawing it needs nothing here: a gun that becomes what is held comes out of the holster).
        bool holstering = false;
        vibe::fn_part([&] {
        {
            static float put_away[kNpcBodies] = {};
            static uint32_t put_of[kNpcBodies] = {};
            const size_t b = size_t(body_of[k]);
            if (a.fresh_pose || put_of[b] != a.id) { put_of[b] = a.id; put_away[b] = 0.0f; }
            const bool cop_pistol = npc::is_police(v.look) && !eng.pistol_gltf_[0].empty() && npc::Item(v.item & 15) != npc::Item::Rifle;
            if (armed && cop_pistol) put_away[b] = 0.75f;
            else if (!armed && put_away[b] > 0.0f && cop_pistol && near_[k].car < 0 && v.act == npc::Act::None && v.pose != npc::Pose::Sit) { put_away[b] -= dt; armed = holstering = true; }
            else put_away[b] = 0.0f;
        }
        });
        if (crawling) armed = holstering = false;
        const bool hiding = npc::mood_of(v.mood) == npc::Mood::Hide && v.pose == npc::Pose::Stand && v.act == npc::Act::None;
        vibe::fn_part([&] {
        {
            // Blend down and rise without leaking the previous occupant's pose
            // when a visible body slot is reassigned.
            static float duck[kNpcBodies]{};
            static int owner[kNpcBodies]{};
            const size_t slot = size_t(body_of[k]);
            const float target = hiding ? 1.0f : 0.0f;
            if (a.fresh_pose || owner[slot] != int(a.id)) duck[slot] = target;
            owner[slot] = int(a.id);
            if (fight_duck >= 0.0f) { duck[slot] = fight_duck; return; }      // (his fight's own: above)
            const float down = armed ? 6.f : 3.8f + 1.55f * npc::crowd::hash01(v.id,29u);
            duck[slot] += std::clamp(target - duck[slot], -4.5f * dt, down * dt);
            in.crouch = std::max(in.crouch,duck[slot]);
        }
        });
        a.unarmed = !armed;
        g_holster[size_t(body_of[k])] = (npc::is_police(v.look) && !eng.pistol_gltf_[0].empty()) ? ((armed && npc::Item(v.item & 15) != npc::Item::Rifle) ? uint8_t(2) : uint8_t(1)) : uint8_t(0);
        if (!armed) in.held = anim::HeldItem::None;     // (nothing in the hands)
        in.aiming = aims && (!hiding || fight_lift > 0.02f);      // (pinned, he stays down and holds it up over his cover)
        in.arms_over_clip = armed && (v.act == npc::Act::None || v.act == npc::Act::Hop);      // (the gun's arms over his walk / idle clip: character_animator.h)
        in.holstered = holstering;
        // THE WEAPON HOLD (2026-12-10, agent "cops"; the owner: "their gun posture is really bad"). An armed person holds THE gun
        // that is drawn (the MR-7: draw_npc_bodies) as a player seen from outside does - tps.cpp held_weapon_def: its fore-end
        // for the support hand, its muzzle and sight, the outside low ready - and the hands are fitted, closed round it and kept
        // on it on his own skeleton by the same chain as the player's (CharacterAnimator::arms, build_fit, wrap_fingers).
        //   standing or walking: the LOW READY - the butt at the lower ribs, the muzzle about 30 degrees down, both hands on;
        //   running: carried low across the body (anim WeaponDef carry_*), as before;
        //   aiming (he fires, or has just): SHOULDERED - the butt in the shoulder's pocket, the line of sight through the
        //   target (in.sight_aim + the aim point), the bore on it.
        // Until then every armed person carried it across the body (carry 1, standing too), the hands fitted to the defaults
        // (the LR-9's fore-end), and an aiming one held it at the eye's frame beside the head (no shouldered pose).
        // VIBE_TEST_NPC_HOLD=<frame>,<frame>..: the hold as before until the first frame, the new one until the next, ... (pictures).
        const bool new_hold = [&] {
            static std::vector<int> sw = [] { std::vector<int> f; if (const char* e = std::getenv("VIBE_TEST_NPC_HOLD")) { std::stringstream ss(e); std::string t; while (std::getline(ss, t, ',')) f.push_back(std::atoi(t.c_str())); } return f; }();      // VIBE_TEST_NPC_HOLD=<frame>,<frame>..: the NPCs' weapon hold as before 2026-12-10 until the first frame, the new one until the next, and so on (before / after pictures in one run)
            if (sw.empty()) return true;
            size_t n = 0; while (n < sw.size() && int(eng.frame_number_) >= sw[n]) ++n;
            return (n & 1u) != 0;
        }();
        // THE SERVICE PISTOL (2026-12-10, agent "kit"): a police officer on foot holds the pistol, in two hands - with Item::Pistol
        // in his hands or with his hands free (armed_now) -; the rifle only with Item::Rifle. Soldiers keep the rifle. Only what
        // is drawn and held: who is armed and who fires is npc/armed.h's, as before. No pistol model: the rifle, as before.
        a.pistol = armed && new_hold && !eng.pistol_gltf_[0].empty() && npc::is_police(v.look) && npc::Item(v.item & 15) != npc::Item::Rifle;
        static const bool kAllPistol = std::getenv("VIBE_TEST_NPC_PISTOL") != nullptr;      // VIBE_TEST_NPC_PISTOL=1: every armed person holds the service pistol (pictures of the two-hand hold on a guard at his post)
        if (kAllPistol && armed && new_hold && !eng.pistol_gltf_[0].empty()) a.pistol = true;
        if (a.pistol) {
            a.animator->weapon = anim::pistol::def(eng.pistol_muzzle_);      // (anim/pistol_hold.h: the two-hand hold, the holster, the reload)
            if (fight_tuck > 0.0f) anim::pistol::close_to_chest(a.animator->weapon, fight_tuck);      // (down on his knee)
        }
        else if (armed && new_hold) {
            // A body slot may have just held a pistol or a gallery rifle.
            a.animator->weapon = anim::default_rifle();
            eng.sys<BodySys>().held_weapon_def(a.animator->weapon, true, true);
        }
        else if (armed) a.animator->weapon = anim::default_rifle();
        in.one_hand = in.one_hand_now = a.pistol && run && !holstering;      // (running he has it in the swinging hand, the other arm free: both hands on it he ran like a man with a tray)
        vibe::fn_part([&] {
        {   // (an officer's reload - wanted_world.cpp, the host's: the support hand to the belt and the magazine well)
            static bool rl_on[kNpcBodies] = {};
            static uint32_t rl_seq[kNpcBodies] = {};
            const size_t b = size_t(body_of[k]);
            const bool rl = a.pistol && !holstering && wanted_npc_reload(near_[k].view) > 0.0f;
            if (rl && !rl_on[b]) ++rl_seq[b];
            rl_on[b] = rl;
            in.reloading = rl; in.reload_seq = rl_seq[b];
        }
        });
        if (armed) in.carry = new_hold ? (run ? 1.0f : 0.0f) : 1.0f;
        if (aims && new_hold && !performing && (!hiding || fight_lift > 0.02f || fight_duck < 0.0f)) {
            in.sight_aim = true;
            in.has_aim_point = true;
            in.aim_point = glm::vec3(glm::inverse(rf.model) * glm::vec4(aim_at, 1.0f));
            // (the face on the target too: he looked aside over his sights - the look layer's glance - 2026-12-13)
            in.has_look_at = true; in.look_at = in.aim_point; in.look_weight = 6.0f; in.look_id = 21;
        }
        {   // (his shots kick the gun as a player's do: the animator's recoil, from the shot's timer - wanted_world.cpp)
            static float last_recoil[kNpcBodies] = {};
            static uint32_t shots[kNpcBodies] = {};
            const size_t b = size_t(body_of[k]);
            if (a.recoil_t > last_recoil[b] + 1e-4f) ++shots[b];
            last_recoil[b] = a.recoil_t;
            in.shot_seq = shots[b];
        }
        in.desired_velocity = in.velocity;              // (a stroll, not a soldier's pace)
        vibe::fn_part([&] {
        if (has_fut) {
            // (THE WAY AHEAD FOR THE BODY, above: the request, and the wish - the planned speed a moment on. A start whose way
            //  leaves more than 0.5 rad off the facing keeps no wish until the body has turned that way, and an arrival has
            //  none in its last steps: standing, the animator's turn in place takes the facing's turn on the feet - the hips
            //  follow after turn_start, each foot steps round - instead of a body turning on the spot above still legs)
            in.has_future = true;
            in.future = fut.traj;
            in.stop_in = fut.stop_in;
            in.turn_start = escaping ? .14f : .30f;
            glm::vec2 w = fut.wish;
            if (std::abs(v.speed) < 0.3f && glm::length(w) > 0.05f && std::abs(std::remainder(std::atan2(w.x, -w.y) - v.yaw, 6.2831853f)) > 0.5f) w = glm::vec2(0.0f);
            in.desired_velocity = glm::vec3(w.x, 0.0f, w.y);
        }
        });
        // Upright. The soldier's walk is a patrol walk: hunched, the head down over a rifle. Somebody
        // strolling to a shop door carries the head up - the spine, neck and head are raised by what
        // the aim's pitch raises them (upper_body), more the faster they walk.
        // (0.42 at a walk until 2026-11-26: that bent the back 7 degrees BACKWARD and tipped the
        //  head back 12 - somebody leaning away from where he goes, the chin in the air. Standing
        //  it was 0.15, which is what levels the head; a walk now gets 0.26.)
        static const float kUp = std::getenv("VIBE_NPC_UPRIGHT") ? float(std::atof(std::getenv("VIBE_NPC_UPRIGHT"))) : 0.26f;
        in.aim_pitch = a.unarmed ? anim::pedestrian_pitch(std::abs(v.speed),kUp) :
            run ? .12f : kUp*(.56f+.44f*glm::clamp(std::abs(v.speed)/1.35f,0.f,1.f));
        if (aims) { in.aim_pitch = s.pitch; in.carry = 0.0f; }
        a.seated = false;
        uint8_t lying_settle = 0;      // (lying: the arms whose hands rest - engine/lying_pose.h)
        // On a seat: the hips on it, the animator's seat pose, the hands where they belong.
        auto sit = [&](const glm::mat4& hip, glm::vec3 hand_l, glm::vec3 hand_r, float legs) {
            rf.model = hip * glm::translate(glm::mat4(1.0f), -rest);
            const glm::mat4 inv = glm::inverse(rf.model);
            in.seat_hand_l = glm::vec3(inv * glm::vec4(hand_l, 1.0f));
            in.seat_hand_r = glm::vec3(inv * glm::vec4(hand_r, 1.0f));
            in.seat_legs = legs;
            in.seated = true;
            in.velocity = in.desired_velocity = glm::vec3(0.0f);
            rf.eye = glm::vec3(hip * glm::vec4(0.0f, 0.62f, 0.0f, 1.0f));
            rf.view_inv = hip; rf.view_inv[3] = glm::vec4(rf.eye, 1.0f);
            a.seated = true;
        };
        if (near_[k].car >= 0) {
            // In a car: at its wheel (the hands on it, going round with it) or beside the driver.
            glm::mat4 hip; glm::vec3 hl, hr; float legs = 0.0f;
            anim::CharacterAnimationInput::SeatExtras more;
            if (!eng.sys<CarStreamSys>().npc_car_seat(near_[k].car, near_[k].seat, hip, hl, hr, legs, &more)) { a.present = false; a.id = 0; continue; }      // (that car is not shown)
            sit(hip, hl, hr, legs);
            in.take_seat(more, glm::inverse(rf.model));      // (the wheel's frame, the feet's places, the backrest: this car's own)
            if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg && eng.frame_number_ % 300 == 0)
                log::infof("[npc]   in car %d seat %d: body %u (last frame: level %d, palette %d, drawn %d, mesh %d) at %.1f %.1f %.1f, %.0f m from the eye", near_[k].car, near_[k].seat, a.id, a.lod, a.palette_prev, int(a.drawn), a.mesh_lod, rf.eye.x, rf.eye.y, rf.eye.z, double(near_[k].d));
        } else if (at_machine) {
            sit(machine_hip, machine_hand[0], machine_hand[1], 0.0f);
            in.take_seat(machine, glm::inverse(rf.model));
        } else if (at_desk) { vibe::fn_part([&] {
            // AT A DESK: the seat pose (the body fitted to this chair and this desk by rule, not a
            // clip - no clip's keyboard is where this one is), the hips on the front half of the
            // chair, the wrists where the work is. `v.aim` is the middle of the keyboard's top
            // (the NPC engine has it from the pavilion's file); the mouse lies 30 cm to its left,
            // the screen stands a hand behind it. What the hands do follows desk_do; they go from
            // one place to the next at a hand's pace (eased here: the seat pose puts the wrists
            // exactly where it is told).
            const glm::vec3 right(std::cos(v.yaw), 0.0f, std::sin(v.yaw)), up(0.0f, 1.0f, 0.0f);
            const glm::vec3 K = v.aim;
            // (as far forward on the cushion as it takes to have the keyboard 47 cm before the
            //  hips - elbows bent, not arms held out straight: the chairs stand 55 - 66 cm from it)
            const float sit_fwd = glm::clamp(glm::dot(K - v.pos, fwd) - 0.47f, 0.05f, 0.18f);
            const glm::mat4 hip(glm::vec4(right, 0.0f), glm::vec4(up, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(v.pos + fwd * sit_fwd + up * 0.10f, 1.0f));
            const float t = float(life_now) + float(a.id) * 1.37f;
            glm::vec3 hl, hr; float back = 1.5f, typing = 0.0f;
            vibe::fn_part([&] {
            if (desk_do == 0) {
                // typing: both wrists before the keys, each wandering a little along them
                hl = K - fwd * 0.105f - right * (0.105f + 0.022f * std::sin(t * 1.3f)) + up * (0.030f + 0.004f * std::sin(t * 7.0f));
                hr = K - fwd * 0.105f + right * (0.105f + 0.022f * std::sin(t * 1.7f + 1.0f)) + up * (0.030f + 0.004f * std::sin(t * 6.1f + 2.0f));
                typing = 1.0f;
            } else if (desk_do == 2) {
                // leaning back: the back into the chair's, the forearms on its armrests
                hl = v.pos - right * 0.265f + fwd * 0.13f + up * 0.215f;
                hr = v.pos + right * 0.265f + fwd * 0.13f + up * 0.215f;
                back = 21.0f;
            } else {
                // reading, or turned to the neighbour: a hand on the mouse (it moves it now and
                // then), the other at rest on the desk's edge
                hl = K - right * (0.30f + 0.020f * std::sin(t * 0.9f)) - fwd * (0.075f + 0.018f * std::sin(t * 1.4f + 0.7f)) + up * 0.032f;
                hr = K + right * 0.17f - fwd * 0.20f + up * 0.022f;
                back = desk_do == 3 ? 9.0f : 6.0f;
            }
            });
            static glm::vec3 desk_l[kNpcBodies], desk_r[kNpcBodies];
            static float desk_back[kNpcBodies], desk_type[kNpcBodies];
            static uint32_t desk_of[kNpcBodies] = {};
            const size_t di = size_t(body_of[k]);
            if (a.fresh_pose || desk_of[di] != a.id) { desk_of[di] = a.id; desk_l[di] = hl; desk_r[di] = hr; desk_back[di] = back; desk_type[di] = typing; }
            const float e = 1.0f - std::exp(-dt / 0.22f);
            desk_l[di] += (hl - desk_l[di]) * e; desk_r[di] += (hr - desk_r[di]) * e;
            desk_back[di] += (back - desk_back[di]) * (1.0f - std::exp(-dt / 0.45f));
            // (the fingers stop while a hand is on its way, and begin when it is there)
            desk_type[di] += ((glm::distance(desk_l[di], hl) < 0.03f ? typing : 0.0f) - desk_type[di]) * e;
            sit(hip, desk_l[di], desk_r[di], 0.0f);
            in.seat_desk = true;
            in.seat_typing = desk_type[di];
            in.seat_back = desk_back[di];
            if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg && eng.frame_number_ % 300 == 0)
                log::infof("[npc]   at a desk: person %d %s, the keyboard %.2f m in front of the hips, %.2f m to the side", int(v.id),
                           desk_do == 0 ? "types" : desk_do == 1 ? "reads" : desk_do == 2 ? "leans back" : "talks to the neighbour",
                           double(glm::dot(K - glm::vec3(hip[3]), fwd)), double(glm::dot(K - glm::vec3(hip[3]), right)));
        });
        } else if (v.pose == npc::Pose::Sit && (v.style == 5 || v.style == 6) && !loop_seat) {
            // ON A SUNBED (style 5) or A TOWEL (6) - THE BEACH, second pass (the owner: "people sit bolt upright on
            // sunbeds"): a held pose, no clip. The seat pose with the whole body tipped back about the hips and the
            // trunk leaning further at the spine, so that the back lies along the raised backrest (make_beach.py
            // sunbed: 32 degrees from level, the seat point on the mattress 0.22 m in front of its hinge) or nearly
            // flat on a towel; the legs along the mattress, heels on it; the hands on the belly or beside the hips.
            // (the pose and its numbers: engine/lying_pose.h - the offline table and the unit tests pose the same body)
            const bool towel = v.style == 6;
            const glm::vec3 right(std::cos(v.yaw), 0.0f, std::sin(v.yaw));
            // (VIBE_LYING_REST_FROM=<frame>: the hands rest on the body / the bed only from that frame on - before it the fixed
            //  places of before 2026-12-10; before / after pictures in one run)
            static const int kRestFrom = std::getenv("VIBE_LYING_REST_FROM") ? std::atoi(std::getenv("VIBE_LYING_REST_FROM")) : 0;      // VIBE_LYING_REST_FROM=<frame>: somebody lying has the hands resting on the body / the bed only from that frame on (before: as until 2026-12-10; before / after pictures in one run)
            const lying::Pose lp = v.still ? lying::pose(v.pos, fwd, right, towel, false, 0.16f) : lying::living(v.pos, fwd, right, towel, uint32_t(v.id), life_now, int(eng.frame_number_) >= kRestFrom);
            lying_settle = lp.settle;
            sit(lp.hip, lp.hand[0], lp.hand[1], 1.0f);
            in.seat_back = lp.back;
            const glm::mat4 inv = glm::inverse(rf.model);
            auto pt = [&](glm::vec3 p) { return glm::vec3(inv * glm::vec4(p, 1.0f)); };
            in.seat_feet = true;
            in.seat_lie_l = lp.lie[0]; in.seat_lie_r = lp.lie[1];
            in.seat_heel_l = pt(lp.heel[0]); in.seat_ball_l = pt(lp.ball[0]);
            in.seat_heel_r = pt(lp.heel[1]); in.seat_ball_r = pt(lp.ball[1]);
            in.seat_fingers_l = glm::mat3(inv) * lp.fingers[0]; in.seat_fingers_r = glm::mat3(inv) * lp.fingers[1];      // (the hands' lie: zero = the animator's own)
            in.seat_palm_l = glm::mat3(inv) * lp.palm[0]; in.seat_palm_r = glm::mat3(inv) * lp.palm[1];
        } else if (v.pose == npc::Pose::Sit && !loop_seat) {
            // (a hand above the cushion's top; the hands on the knees)
            const glm::vec3 right(std::cos(v.yaw), 0.0f, std::sin(v.yaw));
            const float edge=solstice::ours(v) ? (v.style==solstice::Keys?.12f:.055f) : 0.f;
            const glm::mat4 hip(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(v.pos + fwd*edge + glm::vec3(0.0f, 0.10f, 0.0f), 1.0f));
            // (on the thighs, a hand's length short of the knee - they were held 36 cm out, over the knees, fingers up)
            sit(hip, glm::vec3(hip * glm::vec4(-0.14f, 0.10f, -0.27f, 1.0f)), glm::vec3(hip * glm::vec4(0.14f, 0.10f, -0.27f, 1.0f)), 0.0f);
        }
        // Something it is in the middle of doing: a clip, played over the time the NPC engine
        // gives the act (npc.h kActTime), the hips carried to the seat this chair or car
        // really has (motion warping: character_animator.h action_*).
        static const char* kActClip[5] = { "", "sit_down", "stand_up", "car_enter", "car_exit" };
        const anim::IAnimationRuntime& rtm = *eng.anim_set_.runtime;
        if (near_[k].car < 0 && v.act == npc::Act::Hop) { vibe::fn_part([&] {
            // OVER A RAIL OR A FENCE (npc/npc_hop.cpp moves him, the height too): the take as the player plays it (player_body.cpp, climbs)
            const game::ClimbTake& c = game::climb_take(game::ClimbKind(std::min(int(v.style), game::kClimbKinds - 1)));
            const anim::ClipId clip = rtm.find_clip(c.clip);
            if (clip < 0) return;
            in.action_clip = clip; in.action_time = v.act_t; in.action_in_place = true;
            in.has_look_at = false;
            if (!a.unarmed) return;      // (a soldier keeps his rifle in both hands and jumps it)
            in.hold_hands = (v.act_t > c.hand - 0.12f && v.act_t < c.leave ? 1 : 0) | (v.act_t > c.hand - 0.12f && v.act_t < c.right ? 2 : 0);
            const glm::mat4 to_body = glm::inverse(rf.model);
            const glm::vec3 side(std::cos(v.yaw), 0.0f, std::sin(v.yaw));
            for (int h = 0; h < 2; ++h) {
                if (!(in.hold_hands & (1 << h))) continue;
                in.hold_grip[h] = glm::vec3(to_body * glm::vec4(v.aim + side * (h ? 0.25f : -0.27f) + glm::vec3(0.0f, 0.025f, 0.0f), 1.0f));
                in.hold_fingers[h] = glm::normalize(glm::vec3(h ? -0.25f : 0.25f, -0.15f, -1.0f));
                in.hold_palm[h] = glm::vec3(0.0f, -1.0f, 0.0f);
                in.hold_curl[h] = 0.45f;
            }
            in.hold_halflife = 0.07f;
        }); } else if (near_[k].car < 0 && v.act != npc::Act::None && v.act <= npc::Act::CarExit) {      // (PutDown / PickUp: no clip - the hands, below)
            const bool at_car = v.act == npc::Act::CarEnter || v.act == npc::Act::CarExit;
            const int own = at_car ? eng.sys<CarSeatsSys>().people_entry_clip(v.id, v.act == npc::Act::CarEnter) : -1;      // (the clip that kind of car wants)
            const anim::ClipId clip = own >= 0 ? anim::ClipId(own) : rtm.find_clip(kActClip[int(v.act)]);
            vibe::fn_part([&] {
            if (clip >= 0) {
                in.action_clip = clip;
                in.action_time = glm::clamp(v.act_t / npc::kActTime[int(v.act)], 0.0f, 1.0f) * rtm.clip(clip).duration;
                glm::vec3 hips_at = v.aim + glm::vec3(0.0f, 0.10f, 0.0f);
                bool have = true;
                if (v.act == npc::Act::CarEnter || v.act == npc::Act::CarExit) {
                    glm::mat4 hip; glm::vec3 hl, hr; float legs = 0.0f;
                    have = v.car != npc::kNoCar && eng.sys<CarStreamSys>().npc_car_seat(int(v.car), int(v.seat), hip, hl, hr, legs);
                    if (have) hips_at = glm::vec3(hip[3]);
                    else if (v.style==npc::kStyleRider && v.car==npc::kNoCar) {
                        have=true; hips_at=v.aim; in.action_mirror=true;
                    }
                }
                if (own >= 0 && v.car != npc::kNoCar && (v.seat & 1)) in.action_mirror = true;      // (by the right door: left for right)
                in.action_warp = have;
                in.action_hips = glm::vec3(glm::inverse(rf.model) * glm::vec4(hips_at, 1.0f));
                in.action_warp_from_start = v.act == npc::Act::StandUp || v.act == npc::Act::CarExit;
                in.action_end_at_origin = in.action_warp_from_start;
                static const bool kGlide = std::getenv("VIBE_OLD_SIT") != nullptr;      // VIBE_OLD_SIT=1: people are carried from where they stand to their seat and back, as before 2027-01-02 (to compare)
                in.action_steps = !at_car && !kGlide;
                in.has_look_at = false;
            }
            });
        } else if (near_[k].car < 0 && !a.seated && loop_nm) { vibe::fn_part([&] {
            // A loop (see WHAT IT PLAYS above). A walk is played at the pace the body really
            // moves (its own travel left out: the NPC engine moves it), a seat's clip with the
            // hips on this seat.
            const anim::ClipId clip = rtm.find_clip(loop_nm);
            const float dur = std::max(rtm.clip(clip).duration, 0.1f);
            float rate = 1.0f;
            if (loop_walk) {
                const anim::Transform tr = a.animator->action_root(clip, dur);
                const float cs = glm::length(glm::vec2(tr.t.x, tr.t.z)) / dur;
                rate = cs > 0.2f ? glm::clamp(std::abs(v.speed) / cs, 0.4f, 1.8f) : 1.0f;
            }
            // (this person's own place in the loop and own pace - a walk's pace is its feet's -
            //  and, where the clip has no side that matters, left for right)
            if (!loop_walk) rate *= who.rate;
            if (bc_group && bc_role[k].doing == barcrowd::Doing::Talk && !talkcalm::off()) rate *= talkcalm::kTalkRate;      // (calm talk: the talking loop slower)
            // Ambient loops advance on the world clock even without a body.
            // Locomotion integrates the changing speed only while visible.
            if (!loop_walk || a.fresh_pose)
                a.npc_phase=anim::loop_phase(life_now,who.phase,dur,rate);
            else a.npc_phase=std::fmod(a.npc_phase+dt*rate,dur);
            if (party_share >= 0.0f) bc_time = party_share * dur;
            if (bc_time >= 0.0f) a.npc_phase = std::min(bc_time, dur - 0.02f);      // (THE BAR'S CROWD: on the beat, or a laugh from its start)
            in.action_clip = clip;
            in.action_time = a.npc_phase;
            if (stands_as.row >= 0 && live_stand && !loop_walk && !loop_seat && v.pose == npc::Pose::Stand) { eng.sys<StancesSys>().ask(in, stands_as, people_look(a.person, a.dress), uint32_t(v.id)); in.stance.says = fchat.on && (fchat.mine || fchat.laugh) && talk_to >= 0; }
            {
                const std::string nm(loop_nm);
                const bool sided = nm.rfind("cashier", 0) == 0 || nm == "fuel" || nm == "till" || (loop_walk && walk_way.sided);      // (the till, the pump are on one side; the phone in the right hand)
                in.action_mirror = who.mirror && !sided && !kNoLife;
                if (bc_group) in.action_mirror = false;      // (a glass, a handshake: the right hand)
                if (beach_at && (bc_time >= 0.0f || v.style == npc::beachlife::kRing || v.style == npc::beachlife::kCastle)) in.action_mirror = false;
                if (party_mirror >= 0) in.action_mirror = party_mirror == 1;
                if (pastime) in.action_mirror = false;      // (what he holds is in the right hand)
            }
            in.action_in_place = loop_walk || beach_at || (party_at && partyplay::bowls(v.style));
            if (loop_walk) {
                in.walk_rate=rate;
                if (!a.fresh_pose && !kNoLife && a.unarmed && a.lod<=1)
                    in.action_time=a.npc_phase=a.animator->walk_phase(clip,in.action_mirror,in.action_time,rate,dt);
            }
            vibe::fn_part([&] {
            if (loop_seat) {
                in.action_warp = true; in.action_warp_full = true;
                // (the back of the seat, a wall or nothing: anim/seat_rest.h. VIBE_NO_SEAT_BACK=1: as the clips lean, to compare)
                static const bool kNoBack = std::getenv("VIBE_NO_SEAT_BACK") != nullptr;
                float ahead = 0.0f;
                if (v.style != 1 && !kNoBack) {
                    const auto back = eng.sys<SeatBackSys>().seat_back(v, on_bus(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_), dt);
                    in.back_rest_at = seat_back_at = back.at; in.back_rest_lean = seat_back_lean = back.lean;
                    ahead = std::max(anim::seatrest::kHipsDeep - back.at, 0.0f);
                }
                in.action_hips = glm::vec3(glm::inverse(rf.model) * glm::vec4(v.pos + glm::vec3(0.0f, 0.10f, 0.0f) + fwd * ahead, 1.0f));
                in.velocity = in.desired_velocity = glm::vec3(0.0f);
                // AT THE BAR: the forearms on this counter. The bar clips (bar_sit / bar_talk /
                // bar_idle) were made with a counter of the generator's own - higher and further off:
                // played as they are, the arms stood out straight over this one, the hands in the air.
                // The stool's aim (gasstation.nav, make_gasstation.py stool(rest=...)) is the counter's
                // near edge at its top straight in front; the animator's rest layer puts the hands on it.
                // The counter's edge is 0.47 m in front of the stool's middle: on the middle, the
                // clips' hands reached it only with the arms out straight. Somebody at a bar sits on the
                // front of the stool (8 cm: the seat's radius is 19), leaning in.
                // (a stool is 0.23 m higher than the bar clips' own: the feet go up with the hips, onto its ring - character_animator.h
                //  action_feet_up; 2026-12-10, guns3: held on the floor, the legs ran straight down to it - "stands hunched ... no stool")
                if (v.style == 1) in.action_feet_up = true;
                if (v.style == 1) {
                    const glm::vec3 e = glm::vec3(glm::inverse(rf.model) * glm::vec4(v.aim, 1.0f));
                    if (-e.z > 0.25f && -e.z < 0.9f && v.aim.y > v.pos.y + 0.12f) {
                        in.rest_hands = 3; in.rest_top = e.y; in.rest_edge = -e.z;
                        in.action_hips = glm::vec3(glm::inverse(rf.model) * glm::vec4(v.pos + glm::vec3(0.0f, 0.10f, 0.0f) + fwd * 0.08f, 1.0f));
                    }
                }
            }
            });
        });
        }
        // WHAT THEY CARRY (carry::, at the top of this file): the item in the hands, how it is held,
        // what the hand does with it - and, setting it down or taking it up (the acts), the hands to
        // the place and the body bent down to a low one. From the chest as it was last frame.
        { vibe::fn_part([&] {
            carry::Shown& sh = g_carry_shown[size_t(body_of[k])];
            if (sh.id != a.id || a.fresh_pose) { sh = carry::Shown{}; sh.id = a.id; }
            a.ember.w = a.breath.w = 0.0f;
            sh.item = 0; sh.draw = sh.breathes = false; sh.drumming=false; sh.cup_lift=0; sh.cue=0;
            sh.previous_kit=sh.kit;
            sh.kit.style=0;
            {   // (a tool goes with the clip: the broom with the sweeping, the wands with the signals)
                const std::string ln = loop_nm ? loop_nm : "";
                const uint8_t tool = (near_[k].car >= 0 || v.act != npc::Act::None) ? uint8_t(0)
                                   : npc::worklife::shaft(ln) ? npc::worklife::shaft(ln)
                                   : (ln == "wk_sweep_b" || ln == "wk_sweep" || ln == "wk_push_broom" || ln == "wk_mop") ? uint8_t(1)
                                   : ln == "wk_rake" ? uint8_t(2) : (ln == "st_signals" || ln == npc::worklife::kSignal) && v.style == 11 ? uint8_t(3)
                                   : v.pose == npc::Pose::Work && v.style >= npc::kWorkWeld && v.style <= npc::kWorkPaint ? uint8_t(1 + v.style) : uint8_t(0);
                if (tool != sh.tool) sh.tool_ok = false;
                sh.tool = tool;
            }
            const int sp2 = art.rig()[anim::Role::Spine2];
            const glm::vec3 C = sh.chest_ok ? sh.chest : (sp2 >= 0 ? art.skeleton().rest_pos[size_t(sp2)] : glm::vec3(0.0f, 1.25f, 0.0f));
            uint8_t item = near_[k].car >= 0 ? uint8_t(0) : uint8_t(v.item & 15);
            if (static const bool kToastTest = std::getenv("VIBE_TEST_BAR_TOAST") != nullptr; kToastTest && !item && bc_role[k].group >= 0) item = uint8_t(npc::Item::Cup);      // (VIBE_TEST_BAR_TOAST: a glass for everybody in a group)
            // (the ways of walking and standing that are at a phone: the phone)
            const bool phone_clip = v.act == npc::Act::None && ((v.pose == npc::Pose::Walk && v.look % 8 == 4) || (v.pose == npc::Pose::Stand && v.style == 3) || stands_as.phone);
            if (!item && near_[k].car < 0 && phone_clip) item = v.pose == npc::Pose::Walk && walk_way.phone == npc::walkways::AtEar ? carry::kPhoneAtEar : uint8_t(npc::Item::Phone);
            static const int kTestPhone = [] { const char* e = std::getenv("VIBE_TEST_PHONE"); return e ? std::atoi(e) : 0; }();      // VIBE_TEST_PHONE=14|15: everybody who stands has his phone at his ear, or before his face for a picture (captures)
            if (kTestPhone && near_[k].car < 0 && v.pose == npc::Pose::Stand && a.unarmed) item = uint8_t(kTestPhone);
            // THE PHONE OUT OF THE POCKET AND BACK (2027-01-01): it was before his chest at once, and lay there in the air until the hand had come. sh.phone: 0 in the pocket .. 1 before him.
            bool phone_moves = false;
            if (near_[k].car < 0 && v.act == npc::Act::None && v.pose == npc::Pose::Stand && !run && a.unarmed && !party_at && !beach_at) {
                const bool wants = phone_clip && item == uint8_t(npc::Item::Phone);
                sh.phone = sh.phone < 0.0f ? (wants ? 1.0f : 0.0f) : std::clamp(sh.phone + (wants ? dt : -dt) / 1.35f, 0.0f, 1.0f);
                if (!item && sh.phone > 0.26f) item = uint8_t(npc::Item::Phone);
                phone_moves = item == uint8_t(npc::Item::Phone) && sh.phone < 1.0f;
            } else sh.phone = phone_clip ? 1.0f : 0.0f;
            if (!item && pastime && near_[k].car < 0)
                item = npc::pastime::smoking(int(pastime)) ? carry::kCigaretteItem : pastime == npc::pastime::Phone ? carry::kPhoneAtEar : pastime == npc::pastime::Photo ? carry::kPhoneCamera : uint8_t(0);
            // A wounded walker switches briefly to a run as they recoil.
            // Keep a carried handle in the hand until that hand has to plant.
            if ((run && !carry::has_handle(item)) || crawling || a.seated || v.pose == npc::Pose::Sit) item = 0;
            if (!a.unarmed) item = 0;                                        // (a guard at his post: the rifle - ARMED GUARDS)
            if (sh.tool) item = 0;                                           // (the hands are the tool's)
            const bool act_item = near_[k].car < 0 && (v.act == npc::Act::PutDown || v.act == npc::Act::PickUp);
            if (act_item && !item) item = uint8_t(v.item >> 4);              // (taking up: what lies there)
            if (tp) item = tp->cup ? uint8_t(npc::Item::Cup) : uint8_t(0);    // (talked to: the drink she brings, nothing else)
            static const bool kNoCarry = std::getenv("VIBE_NPC_NO_CARRY") != nullptr;
            if (kNoCarry) item = 0;
            vibe::fn_part([&] {
            if (item) {
                const float tl = float(life_now) + float(a.id) * 2.31f;
                float drink = 0.0f, look = 0.0f;
                const bool walking = v.pose == npc::Pose::Walk && std::abs(v.speed) > 0.3f;
                if (item == uint8_t(npc::Item::Cup) && !act_item) {
                    // a sip now and then: every 9 - 15 s, for 2.6 s (not while walking fast)
                    const float per = 9.0f + float(a.id % 7u), ph = std::fmod(tl, per);
                    // (walking faster the sip is let go of gradually - 2026-12-02: cut at 1.0 m/s, and a person
                    //  speeding up through it had the cup at the mouth and at the waist on alternate frames, the
                    //  forearm 62 rad/s; VIBE_LOG_NPC_ANIM)
                    // (up in 1.1 s, a second at the lips, down in 1.3: until 2027-01-02 the hand was there in half a second)
                    if (ph < 3.4f) drink = glm::clamp(std::min(ph / 1.1f, (3.4f - ph) / 1.3f), 0.0f, 1.0f) * (1.0f - glm::smoothstep(0.7f, 1.2f, std::abs(v.speed)));
                }
                // A PASTIME'S THING: a draw at the cigarette every 7 - 10 s; the phone up at the ear, or before the face for a picture
                if (item == carry::kCigaretteItem) {
                    const float per = 7.0f + float(a.id % 4u), ph = std::fmod(a.pastime_t, per);
                    drink = glm::smoothstep(1.6f, 2.5f, ph) * (1.0f - glm::smoothstep(4.0f, 4.9f, ph));
                    sh.draw = ph > 2.5f && ph < 4.0f; sh.breathes = ph > 4.7f && ph < 6.2f;
                }
                if (item == carry::kPhoneAtEar) look = glm::smoothstep(0.3f, 1.2f, a.pastime_t) * (1.0f - glm::smoothstep(npc::pastime::kTakes[npc::pastime::Phone] - 1.1f, npc::pastime::kTakes[npc::pastime::Phone] - 0.2f, a.pastime_t));
                if (item == carry::kPhoneAtEar && phone_clip) look = 1.0f;
                if (item == carry::kPhoneCamera) look = glm::smoothstep(1.0f, 2.0f, a.pastime_t) * (1.0f - glm::smoothstep(4.4f, 5.3f, a.pastime_t));
                if (kTestPhone && v.pose == npc::Pose::Stand) look = 1.0f;
                // THE BAR'S CROWD: a sip while listening (from the turn's start); a toast - the glass up toward the group's
                // middle, a touch of the glasses, then a drink (bar_crowd.h kToastS)
                float toast_up = 0.0f, toast_t = 0.0f;
                if (item == uint8_t(npc::Item::Cup) && !act_item && bc_role[k].doing == barcrowd::Doing::Sip) {
                    const float t = bc_role[k].t;
                    drink = t < 2.6f ? glm::clamp(std::sin(t / 2.6f * 3.14159f) * 1.7f, 0.0f, 1.0f) : 0.0f;
                }
                if (item == uint8_t(npc::Item::Cup) && !act_item && bc_role[k].doing == barcrowd::Doing::Toast) {
                    toast_t = bc_role[k].t;
                    toast_up = glm::smoothstep(0.0f, 0.9f, toast_t) * (1.0f - glm::smoothstep(1.7f, 2.3f, toast_t));
                    drink = (toast_t > 2.0f && toast_t < 4.2f) ? glm::clamp(std::sin((toast_t - 2.0f) / 2.2f * 3.14159f) * 1.7f, 0.0f, 1.0f) : 0.0f;
                }
                if ((item == uint8_t(npc::Item::Clipboard) || item == uint8_t(npc::Item::Tablet) || item == uint8_t(npc::Item::Phone)) && !act_item) {
                    // read for a while, lowered for a while; a glance at it while walking
                    const float per = 11.0f + float(a.id % 5u), ph = std::fmod(tl, per);
                    look = walking ? (ph < 3.0f ? 1.0f : 0.0f) : (ph < per * 0.62f ? 1.0f : 0.0f);
                    if (phone_clip) look = 1.0f;
                    // (eased: the board comes up over half a second)
                    const float e0 = glm::clamp(ph / 0.5f, 0.0f, 1.0f), e1 = glm::clamp(((walking ? 3.0f : per * 0.62f) - ph) / 0.5f, 0.0f, 1.0f);
                    if (look > 0.5f && !phone_clip) look = std::min(e0, e1);
                }
                if ((item == uint8_t(npc::Item::Binoculars) || item == uint8_t(npc::Item::Camera)) && !act_item) {
                    // (a spotter: up to the eyes for a while - an aircraft - and down again; never while walking)
                    const float per = 14.0f + float(a.id % 6u), ph = std::fmod(tl, per), up = per * 0.6f;
                    look = walking ? 0.0f : glm::clamp(std::min(ph / 0.6f, (up - ph) / 0.6f), 0.0f, 1.0f);
                }
                carry::Hold h = carry::carried(item, C, drink, look);
                float cup_grasp = 1.f;
                if (item == uint8_t(npc::Item::Cup)) sh.cup_lift = 1.f;
                auto move = [](carry::Hold& x, const glm::mat4& D) {
                    x.M = D * x.M;
                    for (int s = 0; s < 2; ++s) {
                        x.grip[s] = glm::vec3(D * glm::vec4(x.grip[s], 1.0f));
                        x.fingers[s] = glm::mat3(D) * x.fingers[s];
                        x.palm[s] = glm::mat3(D) * x.palm[s];
                    }
                };
                // WHO DANCES WITH A GLASS has it before his own chest, however he turns (2026-12-31, the owner: "the arms are sometimes too far behind"): it stayed
                // before the way he stood, and with a shoulder turned forward the elbow had nowhere to go but straight back.
                // (2027-01-02: everybody, not only dancers, and a phone and a cigarette too. Who turned to a rack of clothes with a cup in his hand drank with the
                //  elbow over his own head, and it changed sides from one picture to the next. Walking less of it: the shoulders swing there, the cup does not.)
                const bool dances = bc_dance[k].clip >= 0 || (v.pose == npc::Pose::Stand && (v.style == partyplay::kDance || v.style == partyplay::kSway));
                const bool to_lips = item == uint8_t(npc::Item::Cup) || item == carry::kCigaretteItem;
                if (!act_item && (to_lips || item == uint8_t(npc::Item::Phone)) && (dances || sh.chest_ok)) {
                    const float d = to_lips ? drink * drink * (3.0f - 2.0f * drink) : 0.0f, face = std::clamp(std::atan2(-sh.head_drawn[0].z, sh.head_drawn[0].x), sh.turn - 0.7f, sh.turn + 0.7f);
                    const glm::mat3 own = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::mix((walking ? 0.4f : 1.0f) * sh.turn, sh.chest_ok ? face : sh.turn, d), glm::vec3(0.0f, 1.0f, 0.0f)));
                    move(h, glm::translate(glm::mat4(1.0f), C) * glm::mat4(own) * glm::translate(glm::mat4(1.0f), -C));
                    // (a sip: to the mouth where the dance has it now, in a bow before him, the elbow out and forward)
                    if (to_lips && sh.chest_ok) {
                        const glm::vec3 lips_at = item == uint8_t(npc::Item::Cup) ? carry::kCupAtMouth : carry::kSmokeAtMouth;
                        const glm::vec3 lips = item == uint8_t(npc::Item::Cup) ? carry::kCupAtLips : carry::kSmokeAtLips;
                        move(h, glm::translate(glm::mat4(1.0f), (glm::vec3(sh.head_drawn * glm::vec4(lips, 1.0f)) - C - own * lips_at) * d + own * glm::vec3(0.02f, 0.0f, -0.09f) * std::sin(d * 3.14159f)));
                    }
                    if (to_lips) in.hold_elbow[1] = own * glm::normalize(glm::mix(glm::vec3(0.35f, -1.0f, 0.0f), glm::vec3(0.8f, -0.75f, -0.55f), d));
                    else h.elbow = own * h.elbow;
                    in.hold_exact = dances;
                }
                // THE PHONE AT THE EAR goes with the head, wherever that looks (it was tied to the chest: at the collar of whoever looked down)
                if (item == carry::kPhoneAtEar && sh.chest_ok && !act_item) {
                    const float l = look * look * (3.0f - 2.0f * look); const glm::mat4 E = sh.head_drawn * phone::at_ear();
                    glm::mat4 M = glm::mat4_cast(glm::slerp(glm::quat_cast(glm::mat3(h.M)), glm::quat_cast(glm::mat3(E)), l)); M[3] = glm::mix(h.M[3], E[3], l); move(h, M * glm::inverse(h.M));
                }
                if (toast_up > 0.0f) {
                    const glm::vec3 mid = glm::vec3(glm::inverse(rf.model) * glm::vec4(bc_role[k].face_x, v.pos.y, bc_role[k].face_z, 1.0f));
                    glm::vec2 dir(mid.x - C.x, mid.z - C.z);
                    const float L = glm::length(dir);
                    dir = L > 1e-3f ? dir / L : glm::vec2(0.0f, -1.0f);
                    const float tap = 0.035f * std::exp(-((toast_t - 1.25f) / 0.12f) * ((toast_t - 1.25f) / 0.12f));
                    const float reach = std::clamp(L - 0.05f, 0.25f, 0.42f) + tap;
                    const glm::vec3 to = C + glm::vec3(dir.x * reach, 0.10f, dir.y * reach);
                    move(h, glm::translate(glm::mat4(1.0f), (to - glm::vec3(h.M[3])) * toast_up));
                }
                if (act_item) {
                    // the hand reaches the place at half the act: setting down, the item is there
                    // from then on; taking up, it was there until then
                    const float u = glm::clamp(v.act_t / npc::kActTime[int(v.act)], 0.0f, 1.0f);
                    float reach = u < 0.5f ? u / 0.5f : (1.0f - u) / 0.5f;
                    reach = reach * reach * (3.0f - 2.0f * reach);
                    const glm::vec3 place = glm::vec3(glm::inverse(rf.model) * glm::vec4(v.aim, 1.0f));
                    const glm::mat4 Md = carry::set_down(item, place);
                    const bool lies = v.act == npc::Act::PutDown ? u >= 0.5f : u < 0.5f;
                    if (item == uint8_t(npc::Item::Cup)) {
                        // Reach open, close on the stationary cup, then hand it to the moving palm.
                        cup_grasp = lies ? glm::smoothstep(.72f, 1.f, reach) : 1.f;
                        sh.cup_lift = lies ? 0.f : 1.f - glm::smoothstep(.82f, 1.f, reach);
                    }
                    if (lies) { move(h, Md * glm::inverse(h.M)); if (reach < 0.3f) h.hands = 0; }
                    else {
                        glm::mat4 Mi = h.M;
                        Mi[3] = glm::mix(h.M[3], Md[3], reach);
                        for (int c = 0; c < 3; ++c) Mi[c] = glm::vec4(glm::normalize(glm::mix(glm::vec3(h.M[c]), glm::vec3(Md[c]), reach)), 0.0f);
                        move(h, Mi * glm::inverse(h.M));
                    }
                    // (a low place - the floor, a car's boot - is reached by bending down)
                    in.crouch = std::max(in.crouch, glm::clamp((1.0f - place.y) / 0.8f, 0.0f, 1.0f) * reach);
                    in.has_look_at = true; in.look_at = place; in.look_weight = 4.0f; in.look_id = 9;
                }
                if (phone_moves) {      // (the hand to the pocket first, then up with the phone in it)
                    const float s = std::clamp((sh.phone - 0.40f) / 0.60f, 0.0f, 1.0f), u = s * s * s * (s * (6.0f * s - 15.0f) + 10.0f); const int th = art.rig()[anim::Role::RightUpLeg];
                    const glm::vec3 y = glm::normalize(glm::vec3(-0.10f, -0.95f, -0.25f)), z = glm::normalize(glm::vec3(-1.0f, 0.0f, 0.15f) - y * glm::dot(glm::vec3(-1.0f, 0.0f, 0.15f), y));
                    const glm::quat in_pocket = glm::quat_cast(glm::mat3(glm::cross(y, z), y, z)), before = glm::quat_cast(glm::mat3(h.M));
                    const glm::vec3 from = (th >= 0 ? art.skeleton().rest_pos[size_t(th)] : C - glm::vec3(0.0f, 0.45f, 0.0f)) + glm::vec3(0.058f, -0.045f, -0.050f), to(h.M[3]);
                    glm::mat4 M = glm::mat4_cast(glm::slerp(in_pocket, before, u)); M[3] = glm::vec4(glm::mix(from, to, u) + glm::vec3(0.05f, 0.0f, -0.05f) * std::sin(u * 3.14159f), 1.0f);
                    move(h, M * glm::inverse(h.M)); h.read = u > 0.6f; in.hold_halflife = 0.17f;
                }
                in.hold_hands = h.hands;
                if (item == uint8_t(npc::Item::Cup) && h.hands == 2) cup_pose(cup_grasp);
                if (!act_item && (h.hands==1 || h.hands==2)) {
                    const float weight=item==uint8_t(npc::Item::Toolbox) ? .054f :
                                       item==uint8_t(npc::Item::Bag) ? .035f : 0.f;
                    in.hold_lean=h.hands==2 ? weight : -weight;
                }
                for (int s = 0; s < 2; ++s) { in.hold_grip[s] = h.grip[s]; in.hold_fingers[s] = h.fingers[s]; in.hold_palm[s] = h.palm[s]; in.hold_curl[s] = h.curl[s]; }
                if (h.pose) { in.hold_posed = true; in.hold_pose[0] = h.pose_left ? *h.pose_left : anim::HandPose{}; in.hold_pose[1] = h.read && item == uint8_t(npc::Item::Phone) ? phone::scrolling(uint32_t(a.id), float(tl)) : *h.pose; } if (h.elbow != glm::vec3(0.0f)) in.hold_elbow[1] = h.elbow;
                if (h.pose_left) in.hold_elbow[0] = glm::vec3(-h.elbow.x, h.elbow.y, h.elbow.z);
                if (h.read && !act_item) { in.has_look_at = true; in.look_at = glm::vec3(h.M[3]) + glm::vec3(0.0f, item == carry::kPhoneCamera ? 0.06f : 0.0f, 0.0f); in.look_weight = item == carry::kPhoneCamera ? 5.0f : 3.0f; in.look_id = item == carry::kPhoneCamera ? 10 : 8; }
                sh.item = phone_moves && sh.phone < 0.42f ? uint8_t(0) : item; sh.M = h.M;
                if (item == carry::kCigaretteItem) {
                    a.ember = glm::vec4(glm::vec3(rf.model * h.M * glm::vec4(0.0f, 0.032f, 0.0f, 1.0f)), sh.draw ? 1.0f : 0.45f);
                    a.breath = glm::vec4(glm::vec3(rf.model * glm::vec4(C + glm::vec3(0.0f, 0.29f, -0.17f), 1.0f)), sh.breathes ? 1.0f : 0.0f);
                }
                if (item==uint8_t(npc::Item::Leash)) {
                    sh.pace=glm::clamp(std::abs(v.speed)/1.25f,0.f,1.f);
                    sh.stride=std::fmod(sh.stride+dt*std::abs(v.speed)*8.5f,6.2831853f);
                    sh.wag=tl*5.f;
                }
            }
            });
        });
        }
        anim::LodInput li;
        li.distance = glm::length(rf.eye - cam);
        li.screen_height = float(eng.swapchain_extent_.height);
        li.tan_half_fov_y = tan_half;
        {
            const glm::vec4 c = eng.current_frame_view_.vp * glm::vec4(rf.eye - glm::vec3(0.0f, 0.7f, 0.0f), 1.0f);
            // (a body's own height through this lens: with a long lens - a scene's, the sights - whoever's chest was off the picture was dropped whole, 2026-12-23)
            const float m = 1.25f * c.w + std::max(1.5f, 1.15f * std::abs(eng.current_frame_view_.proj[1][1]));
            li.in_view = c.w > -1.5f && std::abs(c.x) < m && std::abs(c.y) < m;
        }
        // Independent of ambient gestures, running and scripted clips.
        // Transform through the drawn body, including a seated or turned pose.
        const bool reacting=!a.die && a.hit_seq && a.hit_age<.6f;
        in.hit_seq=in.impact_seq=a.hit_seq;
        in.hit_power=0.f;
        vibe::fn_part([&] {
        if (reacting) {
            const glm::mat4 inv=glm::inverse(rf.model);
            in.hit_dir=in.impact_dir=glm::mat3(inv)*a.hit_dir;
            in.impact_point=glm::vec3(inv*glm::vec4(a.hit_pos,1.f));
            in.impact_site=a.shot_site;
            in.vehicle_bump=a.shot_site.zone==bodyhit::Zone::None;
            in.hit_power=a.hit_power*(near_[k].car>=0 ? .45f : 1.f);
            in.impact_power=in.hit_power*.65f;
            a.hit_age+=dt;
        }
        });
        vibe::fn_part([&] {
        if (injury && !in.seated && !in.swimming && !in.action_warp) {
            in.injury = injury->gait;
            if (in.injury.rise.active()) in.landing=&injury->landing;
            using Voice=game::NpcInjury::CrawlVoice;
            const auto voice=a.die ? Voice::None : injury->crawl_voice();
            if (voice!=Voice::None) {
                const glm::vec3 mouth=glm::vec3(rf.model*glm::vec4(0,in.injury.crawl().chest+.105f,-.48f,1));
                npc_reaction(eng.world_sound_.get(),v,voice==Voice::Pull ? reactions::Cue::Pull : reactions::Cue::Breath,mouth);
            }
        }
        });
        // Once the live injury/rise has finished the host can keep a mild limp
        // for the rest of the resident's recovery, including after a reload.
        if ((v.mood&0x40) && !injury && !in.seated && !in.swimming && !in.action_warp &&
            v.kind==npc::Kind::Person && v.pose!=npc::Pose::Sit && near_[k].car<0) {
            in.injury.site=game::WoundSite::Leg;
            in.injury.weight=.52f;
            in.injury.side=(v.look&1) ? 1.f : -1.f;
            in.injury.style=uint8_t((v.look>>3)&7);
        }
        const bool wounded = in.injury.weight > 0.f;
        if ((!a.die || a.hit_kind==1) && !in.seated && !in.action_warp) in.traffic=v.traffic;
        li.combat = reacting || wounded || in.traffic.weight>0;
        li.previous = a.lod;
        static const anim::LodParams kShown = [] { anim::LodParams p; p.low_px = kNpcLeastPx; return p; }();
        a.lod = std::max(anim::select_lod(li, kShown), near_[k].d < (li.previous == 0 ? 13.0f : 11.0f) ? 0 : 1);      // (full detail only close by: there are many of them; two lines, not one - 2026-12-02)
        // (behind a wall or a hill for the last two occlusion results - chr_occl.cpp: posed twice a
        //  second only; still posed, so its shadows stay, and its draw is this frame's GPU test)
        if (wounded || in.traffic.weight>0) a.lod = std::min(a.lod,2);
        if ((a.dress & (kDressGeneral | kDressEscort)) && near_[k].d < 26.f) a.lod = 0;
        else if (a.lod < 2 && eng.chr_occl_hidden(a.id)) a.lod = 2;
        if (a.lod > 1 && oddmoves::radius() > near_[k].d) a.lod = 1;      // (everybody it watches is posed every frame)
        else if (a.lod == 2 && a.id == g_dj_id) a.lod = 1;      // (the DJ's fingers on the desk from anywhere on the floor)
        in.dt = dt;
        in.variation = who_id;
        // Keep the movement history when a walker starts, changes pace,
        // rounds a corner on matched feet, or comes to rest.
        in.pedestrian_motion = !kNoLife && a.unarmed && !wounded && !reacting && !a.die &&
            near_[k].car<0 && v.kind==npc::Kind::Person && v.act==npc::Act::None &&
            (v.pose==npc::Pose::Stand || v.pose==npc::Pose::Walk || v.pose==npc::Pose::Run) &&
            !(a.dress & kDressEscort) && !tp && !v.item;
        // A loop also owns its transitions through turns and arrivals.
        if (!walk_loop && !kNoLife && a.unarmed && !escaping && !wounded && !reacting && !a.die &&
            near_[k].car < 0 && v.kind == npc::Kind::Person && v.pose == npc::Pose::Walk &&
            v.act == npc::Act::None && !(a.dress & kDressEscort))
            in.walk_style = who.walk;
        if (reel_w > 0.0f && !in.seated && in.injury.low <= .1f) {
            const float dur = eng.anim_set_.runtime->clip(a.reel).duration;
            in.action_clip = a.reel; in.action_time = std::min(a.reel_t, dur); in.action_mirror = a.reel_mirror; in.action_in_place = true;
            in.walk_rate = 0.0f; in.action_warp = in.action_warp_full = in.action_warp_from_start = in.action_end_at_origin = false;
            in.layer_clip = anim::kNoClip; in.fidgets = 0.0f; in.life_on_clip = false; in.pedestrian_motion = false; in.has_look_at = false;
            in.injury.weight *= glm::smoothstep(dur - 0.5f, dur, a.reel_t);      // (the limp comes as he walks on)
            in.crouch = 0.0f;
        }
        // (VIBE_LOG_NPC: what each body that is shown plays - a clip by its name, or which of the animator's own poses)
        vibe::fn_part([&] {
        if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg && eng.frame_number_ % 300 == 0) {
            const char* plays = in.seated ? (near_[k].car >= 0 ? (near_[k].seat == 0 ? "the driver's pose" : "the passenger's pose") : "the seat pose")
                              : in.action_clip >= 0 ? rtm.clip(in.action_clip).name.c_str()
                              : run ? "the motion-matched run"
                              : in.walk_style == anim::WalkStyle::Stroll ? "stroll"
                              : in.walk_style == anim::WalkStyle::Purposeful ? "purposeful walk"
                              : in.walk_style == anim::WalkStyle::Compact ? "compact walk"
                              : in.walk_style == anim::WalkStyle::Loose ? "loose walk"
                              : v.pose == npc::Pose::Walk ? "the motion-matched walk" : "the motion-matched stand";
            log::infof("[npc]   plays: %s %d (pose %d style %d look %d, %.0f m off) - %s at %.2f s%s%s%s; gesture %d (%.2f), head %.2f / %.2f rad (mode %d)", near_[k].car >= 0 ? "in car" : "person", near_[k].car >= 0 ? near_[k].car : int(v.id),
                       int(v.pose), int(v.style), int(v.look), double(near_[k].d), plays, in.action_clip >= 0 ? double(in.action_time) : 0.0,
                       in.action_mirror ? ", mirrored" : "", layer_nm ? ", over part of the body: " : "", layer_nm ? layer_nm : "",
                       int(a.animator->gesture()), double(a.animator->gesture_weight()), double(a.animator->gaze_yaw()), double(a.animator->gaze_pitch()), a.animator->gaze_mode());
        }
        });
        // THE LIFE LAYERS (anim/life_layers.cpp, docs/animation/actions.md "Life layers"): this
        // person's posture, breathing, fidgets, the second clip chosen above - and the look.
        // WHAT IT LOOKS AT, the first that is there: the player close by; a car that drives
        // past (those outside); whoever is talked to (a table's talkers, the bar, the cashier's
        // customer); the plate or the glass; the player a little further off. How much of the
        // time is the weight - the head still glances away, and rests.
        const bool in_car = near_[k].car >= 0;
        const bool stays = v.act == npc::Act::None && !(in_car && near_[k].seat == 0);
        // (NO WAVES, 2026-12-07: the owner found the one-armed wave "super bad". The count stays at 0, so the
        //  animator never starts the Wave gesture: not to the player, not on leaving the bar's groups.)
        (void)bc_leave[k];
        in.gesture = anim::Gesture::None;      // (was Wave: "NO WAVES" above)
        in.gesture_seq = 0;
        // Keep the walker's build and habitual posture through a change
        // of pace. Running still suppresses conversational gestures.
        if (!kNoLife && (!run || a.unarmed)) in.individuality = 1.0f;
        vibe::fn_part([&] {
        if (!kNoLife && !run) {
            in.life_on_clip = stays;
            in.fidgets = (stays && !in_car) ? fidgets : 0.0f;
            in.fidget_arms = in.action_mirror ? uint8_t(((free_hands & 1) << 1) | ((free_hands & 2) >> 1)) : free_hands;
            // The carry layer already picked the actual hand, independently
            // of the mirrored clip. Keep that hand out of idle gestures.
            in.fidget_arms &= uint8_t(~in.hold_hands) & stands_as.free;
            vibe::fn_part([&] {
            if (layer_nm && stays && !in_car) {
                in.layer_clip = rtm0.find_clip(layer_nm);
                in.layer_mask = layer_mask;
                in.layer_rate = who.rate;
                if (live_seat && seat_at >= 0.0f) in.layer_time = seat_at;
                if (bc_calm_arms && in.layer_clip >= 0) {
                    // (on the caller's clock - the animator's own lets the layer go for a moment at each wrap, and the arms
                    //  would swing out to the talking loop's there)
                    const float ld = std::max(rtm0.clip(in.layer_clip).duration, 0.1f);
                    in.layer_weight = talkcalm::kTalkArmsCalm;
                    // (2026-12-10, agent "left": BACK AND FORTH, not round. On the caller's clock the animator does not fade the
                    //  layer at a wrap (clip_layer: `timed`), and grp_listen is not made to loop - at every wrap the listening
                    //  loop's arms jumped from its last frame to its first at half weight: the talker's elbow 25 - 50 degrees in a
                    //  frame or two, every loop of the layer (~4.6 s / rate), whatever the talking clip under it; with a glass in
                    //  the hand the jump came through the collarbone (the hold layer turns the arm from the parent's turn). Played
                    //  forward and then backward the layer's place never jumps. VIBE_TALK_LAYER_WRAP=1: as before, to compare)
                    static const bool kWrap = std::getenv("VIBE_TALK_LAYER_WRAP") != nullptr;      // VIBE_TALK_LAYER_WRAP=1: the bar group talker's calm arm layer wraps from its end to its start (as before 2026-12-10, to compare)
                    const double x = life_now * double(who.rate) + double(who.phase) * double(ld);
                    in.layer_time = kWrap ? float(std::fmod(x, double(ld))) : float(looptime::back_and_forth(x, double(ld)));      // (engine/loop_time.h)
                }
            }
            });
        }
        });
        vibe::fn_part([&] {
        if (a.dress & kDressEscort) {
            in.fidgets = 0.f;
            const bool lead = v.look == 1;
            const float scan = v.escort_time - (lead ? .35f : 1.6f);
            in.layer_clip = scan >= 0.f && scan < 3.f
                ? rtm0.find_clip(lead ? "kimodo_guard_left" : "kimodo_guard_right") : anim::kNoClip;
            in.layer_mask = anim::LayerMask::UpperBody;
            in.layer_time = scan;
        }
        });
        if (!fchat.on && a.lod <= 1 && near_[k].d < 25.0f && !in_car && !tp && !reacting && !wounded && !a.die && !(a.dress & kDressEscort) && !v.hidden) {
            static const bool kAllChat = std::getenv("VIBE_TEST_CHAT") != nullptr;      // VIBE_TEST_CHAT=1: any two who stand or sit together chat, all the time (to look at their faces)
            const int o = chat_mate(eng.npc_views_, size_t(&v - eng.npc_views_.data()), eng.frame_number_);
            const bool leisure = v.pose == npc::Pose::Sit && v.style != 4 && v.style != npc::kStyleRider, group = v.pose == npc::Pose::Stand && v.style == 6;
            if (o >= 0) { fchat = npc::facelife::chat(uint32_t(v.id), uint32_t(eng.npc_views_[size_t(o)].id), life_now, kAllChat ? 1.0f : leisure || group ? 0.72f : 0.30f); chat_with = o; }
        }
        if (performing) {
            gallery_pose::apply(in,a.animator->weapon,beat);
        } else if (!kNoLife && stays && !run) { vibe::fn_part([&] {
            const bool sits = v.pose == npc::Pose::Sit || in_car;
            const bool outside = !sits && v.pose != npc::Pose::Work;
            const glm::vec3 head = in_car ? rf.eye : v.pos + glm::vec3(0.0f, sits ? 0.62f : 1.62f, 0.0f);
            glm::vec3 at(0.0f); float wt = 0.0f; uint32_t what = 0;
            const auto glance=eye_contact::player(head,player_eye,sits,v.style==npc::kStyleGuard);
            if (!glance.fallback) { at=glance.target; wt=glance.weight; what=1; }
            // The pavilion's and the pad's people. At a desk: the screen (a hand behind the
            // keyboard, 30 cm over it) most of the time, or the neighbour talked to, all of the
            // time. Standing: what is pointed at, mostly; what is looked at - the rocket, the
            // hall below - all of the time (and the trunk goes back with a look that goes up);
            // whoever stands nearest in the group that talks.
            const bool stands_here = v.pose == npc::Pose::Stand && !in_car;
            if (wt == 0.0f && at_desk) {
                if (desk_do == 3 && desk_peer >= 0 && size_t(desk_peer) < eng.npc_views_.size()) { at = eng.npc_views_[size_t(desk_peer)].pos + glm::vec3(0.0f, 0.62f, 0.0f); wt = 4.0f; what = 200u + uint32_t(desk_peer); }
                else if (desk_do != 2) { at = v.aim + fwd * 0.33f + glm::vec3(0.0f, 0.30f, 0.0f); wt = 3.2f; what = 3; }
            }
            if (wt == 0.0f && stands_here && v.style == 5) { at = v.aim; wt = 3.0f; what = 4; }
            if (wt == 0.0f && stands_here && v.style == 7) {
                at = v.aim; wt = 4.0f; what = 5;
                const glm::vec3 d = at - head;
                in.aim_pitch += 0.45f * glm::clamp(std::atan2(d.y, std::max(glm::length(glm::vec2(d.x, d.z)), 0.5f)), -0.3f, 0.9f);
            }
            if (wt == 0.0f && stands_here && talk_to >= 0) { at = eng.npc_views_[size_t(talk_to)].pos + glm::vec3(0.0f, 1.60f, 0.0f); wt = 3.4f; what = 200u + eng.npc_views_[size_t(talk_to)].id; }
            if (wt == 0.0f && stands_here && v.style == 6) {
                float bd = 2.8f;
                for (const npc::View& o : eng.npc_views_) {
                    if (o.kind != npc::Kind::Person || o.hidden || o.id == v.id) continue;
                    const float d = glm::distance(o.pos, v.pos);
                    if (d < bd) { bd = d; at = o.pos + glm::vec3(0.0f, o.pose == npc::Pose::Sit ? 0.62f : 1.62f, 0.0f); wt = 2.6f; what = 200u + o.id; }
                }
            }
            if (wt == 0.0f && (outside || v.style == 2) && !in_car) {
                // (a car going by: the nearest that moves)
                float bd = 28.0f;
                for (const npc::View& c : eng.npc_views_) {
                    if (c.kind != npc::Kind::Car || c.pose != npc::Pose::Drive || std::abs(c.speed) < 2.0f) continue;
                    const float d = glm::distance(c.pos, v.pos);
                    if (d < bd) { bd = d; at = c.pos + glm::vec3(0.0f, 1.0f, 0.0f); wt = v.pose == npc::Pose::Walk ? 0.8f : 1.3f; what = 100u + c.id; }
                }
                if (v.pose == npc::Pose::Work) wt *= 0.4f;         // (somebody at a pump has the nozzle to mind)
            }
            const bool talks = (v.pose == npc::Pose::Sit && (v.style == 3 || v.style == 1)) || (v.pose == npc::Pose::Work && v.style == 1);
            if (wt == 0.0f && talks && !in_car) {
                // (whoever is nearest: across the table, on the next stool, in front of the counter)
                float bd = v.pose == npc::Pose::Work ? 3.5f : v.style == 1 ? 1.9f : 2.6f;
                for (const npc::View& o : eng.npc_views_) {
                    if (o.kind != npc::Kind::Person || o.hidden || o.id == v.id) continue;
                    const float d = glm::distance(o.pos, v.pos);
                    if (d < bd) { bd = d; at = o.pos + glm::vec3(0.0f, o.pose == npc::Pose::Sit ? 0.62f : 1.62f, 0.0f); wt = v.style == 1 && v.pose == npc::Pose::Sit ? 1.4f : 2.5f; what = 200u + o.id; }
                }
            }
            if (wt == 0.0f && v.pose == npc::Pose::Sit && (v.style == 1 || v.style == 2) && !in_car) {
                // (the plate on the table, the glass on the counter: in front of the seat, 30 cm over it)
                at = v.pos + fwd * 0.42f + glm::vec3(0.0f, 0.30f, 0.0f); wt = v.style == 2 ? 1.6f : 0.8f; what = 2;
            }
            // (TWO WHO CHAT, npc/face_life.h: on two stools, two towels, side by side at a rail - the listener looks at who speaks, the speaker now and then)
            if (fchat.on && chat_with >= 0 && !in_car && wt < 2.0f) {
                const npc::View& o = eng.npc_views_[size_t(chat_with)];
                at = o.pos + glm::vec3(0.0f, o.pose == npc::Pose::Sit ? 0.62f : 1.60f, 0.0f); wt = fchat.mine ? 1.9f : 3.2f; what = 200u + uint32_t(o.id);
            }
            // (on foot: whoever comes the other way, for as long as he is ahead)
            if (wt < 1.2f && v.pose == npc::Pose::Walk && !in_car) {
                float bd = 9.0f;
                for (const npc::View& o : eng.npc_views_) {
                    if (o.kind != npc::Kind::Person || o.hidden || o.id == v.id || o.pose == npc::Pose::Drive) continue;
                    const glm::vec3 d = o.pos - v.pos; const float l = glm::length(d);
                    if (l < 1.5f || l > bd || std::abs(d.y) > 1.5f || glm::dot(d, fwd) < 0.55f * l || (o.pose == npc::Pose::Walk && std::cos(o.yaw - v.yaw) > 0.3f)) continue;
                    bd = l; at = o.pos + glm::vec3(0.0f, o.pose == npc::Pose::Sit ? 0.7f : 1.55f, 0.0f); wt = 1.2f; what = 300u + uint32_t(o.id);
                }
            }
            if (wt==0.f && glance.weight>0.f) { at=glance.target; wt=glance.weight; what=1; }
            // THE HEAD LEADS THE TURN (2026-12-11; npc/walk_ahead.h): somebody on his planned way whose way bends within the
            // next second looks where he will be a second on - before the body turns (the gaze's own spring brings the head
            // round over about half a second). Over a glance at the player or a passing car; not over a guard's watch or a talk.
            if (v.pose == npc::Pose::Walk && wt < 2.0f && !in_car) {
                npc::WalkAhead wa; npc::WalkStop ws;
                if (eng.npc_->walk_ahead(v.id, wa, &ws) && wa.n >= 5) {
                    const glm::vec2 to = wa.pos[4] - glm::vec2(v.pos.x, v.pos.z);
                    const float tl = glm::length(to);
                    const glm::vec2 f(std::sin(v.yaw), -std::cos(v.yaw));
                    if (tl > 0.5f && glm::dot(to / tl, f) < std::cos(0.30f)) {
                        at = glm::vec3(wa.pos[4].x, v.pos.y + 1.45f, wa.pos[4].y); wt = 4.0f; what = 40;
                    }
                }
            }
            // (A HORN close by: heads turn to it for a moment - not everybody's, fewer each time - vehicles/car_horn.cpp)
            if (eng.cars_x_ && !in_car && !aims)
                for (const CarHorns::Heard& h : eng.cars_x_->horns.heard)
                    if (glm::distance(h.pos, v.pos) < npc::horn::kEar && std::abs(h.pos.y - v.pos.y) < 3.0f && npc::crowd::hash01(uint32_t(v.id), h.seq) < h.share) { at = h.pos + glm::vec3(0.0f, 0.4f, 0.0f); wt = 3.8f; what = 60u + h.seq % 40u; }
            vibe::fn_part([&] {
            if (in.traffic.prepare>0 && in.traffic.weight>0 && !in_car && !aims) {
                // Pick up the oncoming car before planting, then find the
                // landing as the shoulders turn through the evasive step.
                const float seek=std::clamp((in.traffic.time-in.traffic.prepare)/.32f,0.f,1.f);
                const auto look=glm::mix(in.traffic.danger,glm::vec2(std::sin(v.yaw),-std::cos(v.yaw)),seek);
                at=head+glm::vec3(look.x*3.f,-.35f-.36f*seek,look.y*3.f);
                wt=3.5f*in.traffic.weight;
                what=42;
            } else if (escaping && outside && !in_car && !aims) {
                // Look through a bend before the hips finish turning.
                // A bystander or a parked car no longer grabs the gaze.
                const auto glance=npc::manner_of(v.mood);
                if (std::abs(escape_turn)<.23f && (glance==2 || glance==3))
                    escape_turn=glance==2 ? 1.08f : -1.08f;
                const float yaw=v.yaw+escape_turn;
                at=head+glm::vec3(3.f*std::sin(yaw),-.21f-.32f*std::abs(escape_turn),-3.f*std::cos(yaw));
                wt=3.6f;
                what=41;
            }
            });
            if (wt > 0.0f) {
                in.has_look_at = true;
                in.look_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(at, 1.0f));
                in.look_weight = wt;
                in.look_id = what;
            }
            // (VIBE_NPC_GESTURE=<n>: everybody does gesture n - 1 a hand to the head, 2 to the neck,
            //  3 a look at the wrist, 4 a shift of weight, 5 a wave - every five seconds: to see them)
            // An arm that points (style 5: every six seconds or so, at what `aim` is), a hand
            // that talks (style 6, and at a desk turned to the neighbour: each at moments of his
            // own, so that in a group now one talks and now another).
            if (stands_here && v.style == 5) {
                in.gesture = anim::Gesture::Point; in.gesture_seq = 1000u + uint32_t((life_now + double(a.id) * 1.7) / 6.5);
                in.gesture_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(v.aim, 1.0f));
            } else if ((stands_here && v.style == 6 && !live_stand) || (at_desk && desk_do == 3)) {
                in.gesture = anim::Gesture::Talk; in.gesture_seq = 2000u + uint32_t((life_now + double(a.id) * 2.9) / (talkcalm::off() ? 7.0 + double(a.id % 4u) : talkcalm::kHandEvery + talkcalm::kHandSpread * double(a.id % 4u) / 3.0));
                if (!talkcalm::off()) { const talkcalm::GestureStyle gs = talkcalm::line_gesture(talkcalm::kTalk); in.gesture_amp = gs.amp; in.gesture_rate = gs.rate; in.gesture_blend = gs.blend; }      // (calm talk)
                if (at_desk) in.fidget_arms = 2;                 // (the right hand: the left is on the mouse)
            } else if (stands_as.row >= 0 && stands_here && fchat.on && fchat.mine && !fchat.laugh && in.fidget_arms) {
                // (who speaks, standing: a hand or both with the words - after the first of a turn and every six seconds or so; between them they rest)
                const float at = fchat.t - talkcalm::kLineGestureAt, each = 5.6f + 1.6f * npc::standlife::chance(uint32_t(v.id), fchat.n);
                if (at > 0.0f && npc::standlife::chance(uint32_t(v.id), fchat.n * 5u + uint32_t(at / each) + 3u) < 0.78f) { in.gesture = anim::Gesture::Talk; in.gesture_seq = 3000u + fchat.n * 8u + uint32_t(at / each); in.gesture_amp = 0.35f + 0.55f * npc::standlife::chance(uint32_t(v.id), 905u); in.gesture_rate = 0.8f; in.gesture_blend = 0.8f; }
            }
            // Reuse the current activity and look target. No searches for
            // scenery or other people, and no new work on distant poses.
            const auto carried = npc::Item(g_carry_shown[size_t(body_of[k])].item);
            if (a.lod <= 1 && a.unarmed && !in_car && !tp && !reacting && !wounded &&
                !a.die && in.fidget_arms && (carried == npc::Item::None ||
                    (carried == npc::Item::Bag && stands_here && (v.style == 0 || v.style == 7))) &&
                npc::mood_of(v.mood) == npc::Mood::Calm && v.civic.payment <= 0.f &&
                !v.civic.performing && !(a.dress & kDressEscort)) {
                using G = anim::Gesture;
                G activity = G::None;
                const std::string_view loop = loop_nm ? loop_nm : "";
                const bool waiting = stands_here && stood_a_while && !(live_stand && loop_nm) && v.style == 0 &&
                    !npc::is_police(v.look) && npc::dress_of(v.look) != npc::Dress::Soldier;
                if (at_desk && desk_do == 2) {
                    activity = G::ShoulderRoll;
                } else if (stands_here && stood_a_while && v.style == 7) {
                    // A shelf or a wall display up close, a panorama beyond a railing.
                    const auto delta = v.aim - head;
                    activity = glm::dot(delta, delta) < 16.f && loop != "look_crossed" ? G::Consider : G::Scan;
                } else if (waiting && (v.civic.reaction == npc::town::Reaction::None ||
                           v.civic.reaction == npc::town::Reaction::Queue)) {
                    activity = G::BrushOff;
                } else if ((loop == "cashier_idle" || (stands_here && v.style == 12 && loop == "till")) &&
                           wt > 0.f && (what == 1 || what >= 200) && in.look_at.z < -.25f &&
                           glm::dot(at - head, at - head) < 3.f * 3.f) {
                    activity = G::Counter;
                    in.gesture_at = in.look_at;
                } else if (in.gesture == G::Talk && (in.gesture_seq + a.id) % 3u == 0u) {
                    // Keep the speaker's original cue, blend and amplitude.
                    in.gesture = G::Explain;
                }
                if (activity != G::None) {
                    const auto cue = anim::ambient::cue(activity, a.id, life_now);
                    in.gesture = cue.gesture;
                    in.gesture_seq = cue.sequence;
                }
            }
            if (kGesture < 0) {      // (-1: everybody another one, in turn)
                using G = anim::Gesture; static constexpr G kAll[] = { G::ScratchHead, G::RubNeck, G::CheckWrist, G::Consider, G::BrushOff, G::Talk, G::Explain, G::Counter, G::Point };
                const uint32_t n = uint32_t(life_now / 7.0); in.gesture = kAll[(n + uint32_t(v.id)) % uint32_t(std::size(kAll))]; in.gesture_seq = 1u + n; in.gesture_at = glm::vec3(v.id & 1u ? 2.0f : -2.0f, 1.0f, -3.0f);
                if (in.stance.row && !eng.sys<StancesSys>().free_arms(int(in.stance.row - eng.sys<StancesSys>().table().rows.data()))) in.stance.row = &eng.sys<StancesSys>().table().rows[0];
                in.fidget_arms = 3;
            }
            if (kGesture > 0) { in.gesture = anim::Gesture(kGesture); in.gesture_seq = 1u + uint32_t(life_now / 5.0 + double(a.id) * 0.37); }
        });
        } else if (!a.seated && !run && !loop_seat && v.act == npc::Act::None && glm::distance(rf.eye,player_eye)<7.f) {
            // (the soldiers on their run, and with VIBE_NPC_NO_LIFE everybody: somebody near looks at the player)
            in.has_look_at = true; in.look_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(player_eye, 1.0f));
        }
        const bool casual=!kNoLife && !tp && !dances && !a.seated && !run && a.unarmed &&
                          v.act==npc::Act::None && !in_car;
        if (casual && v.pose==npc::Pose::Walk && !reacting && !wounded &&
            in.traffic.weight==0.f && in.look_weight<4.f && npc::mood_of(v.mood)==npc::Mood::Calm &&
            (v.civic.reaction==npc::town::Reaction::None || v.civic.reaction==npc::town::Reaction::Pair)) {
            // Crowd steering updates more often than the town, and also
            // covers walkers without a resident record. Prefer its current
            // decision when a companion breaks away or someone cuts across.
            const auto partner=[](const npc::View& person) -> int {
                if (person.pedestrian.intent==npc::social::Intent::Together) return person.pedestrian.peer;
                if (person.pedestrian.intent==npc::social::Intent::Travel &&
                    person.civic.reaction==npc::town::Reaction::Pair) return person.civic.partner;
                return -1;
            };
            const int other=partner(v);
            if (other>=0 && size_t(other)<eng.npc_views_.size()) {
                const auto& peer=eng.npc_views_[other];
                if (!peer.hidden && peer.pose==npc::Pose::Walk && peer.act==npc::Act::None &&
                    npc::mood_of(peer.mood)==npc::Mood::Calm) {
                    const auto look=npc::social::walking_look(v.id,peer.id,life_now,peer.pos-v.pos,v.yaw,peer.yaw);
                    in.walk_glance=look.turn;
                    if (partner(peer)==v.id) in.listen_nod=look.nod;
                    // (2026-12-24: who has the word talks with a hand as he walks - the free right arm of a talking clip, over
                    //  part of the turns: npc/stand_life.h)
                    namespace sl=npc::standlife;
                    const auto now=sl::turn_of(std::min(uint32_t(v.id),uint32_t(peer.id)),life_now);
                    chat_with=other; fchat={ true, sl::bid(v.id,now.n)>sl::bid(peer.id,now.n), sl::laughs(std::min(uint32_t(v.id),uint32_t(peer.id)),now.n) && now.t<3.2f, now.t, now.n };
                    if (in.layer_clip<0 && a.lod<=1 && (in.fidget_arms&2) && !(in.hold_hands&2) &&
                        sl::bid(v.id,now.n)>sl::bid(peer.id,now.n) && sl::chance(v.id,now.n^0x51u)<.7f && now.t>.6f) {
                        in.layer_clip=rtm0.find_clip(sl::speaking(v.id,now.n).clip);
                        in.layer_mask=anim::LayerMask::ArmRight;
                        in.layer_rate=who.rate;
                        in.layer_weight=.62f;
                    }
                }
            } else if (v.pedestrian.intent==npc::social::Intent::Pass ||
                       v.pedestrian.intent==npc::social::Intent::Yield) {
                in.walk_glance=.45f*v.pedestrian.shoulder;
            }
        }
        vibe::fn_part([&] {
        if (casual && v.civic.resident) {
            const auto& cue=v.civic;
            using Reaction=npc::town::Reaction;
            const bool exchange=cue.reaction==Reaction::Listen || cue.reaction==Reaction::Talk;
            if (cue.reaction==Reaction::Greet || ((exchange || cue.watching) &&
                cue.partner>=0 && size_t(cue.partner)<eng.npc_views_.size())) {
                const bool passer=cue.reaction==Reaction::Greet && cue.partner>=0;
                const bool partnerValid=cue.partner>=0 && size_t(cue.partner)<eng.npc_views_.size() &&
                    !eng.npc_views_[cue.partner].hidden;
                const auto target=cue.reaction==Reaction::Greet && !passer ? v.aim :
                    partnerValid ? eng.npc_views_[cue.partner].pos+glm::vec3(0,1.56f,0) : v.pos;
                if (!passer || partnerValid) {
                    in.has_look_at=true;
                    in.look_at=glm::vec3(glm::inverse(rf.model)*glm::vec4(target,1.f));
                    in.look_weight=2.f; in.look_id=74;
                }
            }
            if (cue.reaction==Reaction::Listen || cue.reaction==Reaction::Greet) {
                const float t=cue.phase;
                // A shorter dip followed by a slower recovery. Offset the beat
                // per person so two listeners do not nod in lockstep.
                const float start=cue.reaction==Reaction::Greet && cue.partner>=0 ?
                    .12f+.035f*float(v.id%4) : .46f+.073f*float(v.id%6);
                in.listen_nod=glm::smoothstep(start,start+.21f,t)*
                    (1.f-glm::smoothstep(start+.21f,start+.60f,t));
            }
            if (cue.reaction==Reaction::Queue && !v.item && !kGesture && v.civic.payment<=0.f &&
                (in.gesture!=anim::Gesture::BrushOff || (v.id&1u))) {
                in.gesture=anim::Gesture::CheckWrist;
                in.gesture_seq=32000u+uint32_t((life_now + double(v.id)*3.7)/20.0);
            }
            if (v.pose==npc::Pose::Walk && cue.stair>.08f)
                in.crouch=std::max(in.crouch,.18f*cue.stair);
            in.weather_tuck=cue.event==npc::town::Event::Winter ? 1.f :
                cue.event==npc::town::Event::Shelter ? .65f : 0.f;
        }
        });
        // A cut to the reverse angle must not whip the guards' heads around.
        if (a.dress & kDressEscort) in.has_look_at = false;
        // VIBE_TEST_LOOK_CAM=1: everybody near keeps looking at the camera (eye and face captures)
        if (static const bool kLookCam = std::getenv("VIBE_TEST_LOOK_CAM") != nullptr; kLookCam && near_[k].d < 12.0f) {
            in.has_look_at = true; in.look_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(cam, 1.0f));
            in.look_weight = 50.0f; in.look_id = 1;
        }
        vibe::fn_part([&] {
        if (dances) {
            // (the hands: wherever they are not holding a glass; palms down on the decks, forward when they are up)
            in.crouch = std::max(in.crouch, dnc.dip);
            in.aim_yaw = dnc.twist;
            for (int hs = 0; hs < 2; ++hs) {
                if (in.hold_hands & (1 << hs)) continue;
                in.hold_grip[hs] = glm::vec3(dnc.hand[hs][0], dnc.hand[hs][1], dnc.hand[hs][2]);
                const bool up = dnc.hand[hs][1] > 1.5f;
                in.hold_fingers[hs] = up ? glm::normalize(glm::vec3(0.0f, 1.0f, -0.15f)) : v.style == 14 ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::normalize(glm::vec3(hs ? -0.25f : 0.25f, 0.35f, -1.0f));
                in.hold_palm[hs] = up ? glm::vec3(0.0f, 0.0f, -1.0f) : v.style == 14 ? glm::vec3(0.0f, -1.0f, 0.0f) : glm::vec3(hs ? -1.0f : 1.0f, 0.0f, 0.0f);
                in.hold_curl[hs] = dnc.curl;
            }
            in.hold_hands = 3; in.hold_halflife = 0.06f;
            in.fidgets = 0.0f; in.fidget_arms = 0; in.gesture = anim::Gesture::None;
            in.has_look_at = true; in.look_at = glm::vec3(0.0f, 1.66f - dnc.nod, -2.0f); in.look_weight = 6.0f; in.look_id = 13;
        }
        });
        // THE BAR'S CROWD, the group's hands and eyes: the talker's and the listeners' arms are their clips' (no talking
        // hand of the life layers, few fidgets); everybody looks at whom bar_crowd.h says - the listeners at the talker,
        // the talker round them; a handshake: both right hands to the middle between the two, a few pumps; a hug: the
        // free arms round the other's back (a glass stays in its hand: a one-armed hug).
        if (bc_role[k].doing != barcrowd::Doing::Alone && !a.seated) { vibe::fn_part([&] {
            const barcrowd::Role& R = bc_role[k];
            in.gesture = anim::Gesture::None;      // (no wave to who leaves the group: "NO WAVES" above)
            in.fidgets = std::min(in.fidgets, 0.2f);
            vibe::fn_part([&] {
            if (R.look >= 0) {
                const glm::vec3 o = eng.npc_views_[size_t(near_[size_t(R.look)].view)].pos + glm::vec3(0.0f, 1.62f, 0.0f);
                in.has_look_at = true; in.look_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(o, 1.0f));
                in.look_weight = R.doing == barcrowd::Doing::Talk ? 3.0f : 4.5f; in.look_id = 30000u + uint32_t(near_[size_t(R.look)].id & 0xFFFFu);
                const glm::vec3 p = glm::vec3(glm::inverse(rf.model) * glm::vec4(eng.npc_views_[size_t(near_[size_t(R.look)].view)].pos, 1.0f));
                if (R.doing == barcrowd::Doing::Handshake && !(in.hold_hands & 2)) {
                    const float env = glm::smoothstep(0.35f, 0.8f, R.t) * (1.0f - glm::smoothstep(2.3f, 2.8f, R.t));
                    if (env > 0.02f) {
                        const float pump = R.t > 0.8f && R.t < 2.3f ? 0.035f * std::sin((R.t - 0.8f) * 6.2831853f * 2.2f) : 0.0f;
                        glm::vec3 mid(0.5f * p.x, 1.0f + pump, 0.5f * p.z);
                        const float L = glm::length(glm::vec2(mid.x, mid.z));
                        if (L > 0.55f) { mid.x *= 0.55f / L; mid.z *= 0.55f / L; }
                        in.hold_hands |= 2;
                        in.hold_grip[1] = mid;
                        in.hold_fingers[1] = glm::normalize(glm::vec3(-0.25f, 0.0f, -1.0f));
                        in.hold_palm[1] = glm::vec3(-1.0f, 0.0f, 0.0f);
                        in.hold_curl[1] = 0.6f;
                        in.hold_halflife = 0.16f;
                    }
                }
                if (R.doing == barcrowd::Doing::Hug) {
                    const float env = hug_env(R.t);
                    if (env > 0.35f) {
                        // (he has stepped in too: the other's back, 12 cm beyond his middle, as seen from here)
                        const glm::vec2 d(p.x, p.z);
                        const float L = std::max(glm::length(d), 0.3f);
                        const glm::vec2 f = d / L, r(-f.y, f.x);          // (r: to this one's right, in the ground plane)
                        const float gap = std::max(L - 2.0f * std::clamp((L - 0.42f) * 0.5f, 0.0f, 0.55f), 0.3f);
                        const glm::vec2 back = f * (gap + 0.10f);
                        const glm::vec3 gl(back.x - r.x * 0.13f, 1.30f, back.y - r.y * 0.13f), gr(back.x + r.x * 0.13f, 1.12f, back.y + r.y * 0.13f);
                        for (int hs = 0; hs < 2; ++hs) {
                            if (in.hold_hands & (1 << hs)) continue;
                            in.hold_hands |= uint8_t(1 << hs);
                            in.hold_grip[hs] = hs ? gr : gl;
                            in.hold_fingers[hs] = glm::normalize(glm::vec3(hs ? -r.x : r.x, 0.0f, hs ? -r.y : r.y));
                            in.hold_palm[hs] = glm::normalize(glm::vec3(-f.x, 0.0f, -f.y));
                            in.hold_curl[hs] = 0.35f;
                        }
                        in.hold_halflife = 0.2f;
                    }
                }
            }
            });
        });
        }
        vibe::fn_part([&] {
        // (the beach bar's dancers have living hands too, 2026-12-31: engine/party_hands.h, on the bar's own beat)
        if (bc_dance[k].clip >= 0 && bc_time >= 0.0f && loop_nm == barcrowd::kDances[bc_dance[k].clip].name) {
            const party::Kind kind = barcrowd::kDances[bc_dance[k].clip].level == 0 ? party::Kind::Calm : party::Kind::Groove; const double beats = eng.sys<BeachSys>().beach_party_now().beat.beats;
            in.free_hands = true; in.action_fade = party::kDanceFade; in.fidgets = 0.0f; in.gesture = anim::Gesture::None;      // (who dances does not rub his neck, scratch his head or look at his watch: the owner, 2026-12-31, "the arms are sometimes too far behind")
            for (int h = 0; h < 2; ++h) { const party::hands::Hand f = party::hands::dancing(v.id, h, kind, beats); in.free_hand[h] = f.pose; in.free_flex[h] = f.flex; in.free_aside[h] = f.aside; }
        }
        if (beach_at) {
            glm::vec3 at;
            in.has_look_at = beachplay::look(eng.npc_views_, v, life_now, at);
            if (in.has_look_at) {
                in.look_at = glm::vec3(glm::inverse(rf.model) * glm::vec4(at, 1.0f));
                const bool playing = v.pose == npc::Pose::Stand;
                in.look_weight = playing ? 8.0f : 3.5f; in.look_id = playing ? 40000u : 40001u + uint32_t(life_now / 5.5) % 512u;
            }
            in.fidgets = 0.0f; in.gesture = anim::Gesture::None;
        }
        });
        if (glm::vec3 og[2], of[2], op[2], ol; int(v.id) >= hotel_cast::limit) {      // (places/outdoor.cpp: hands on a wheel, a reel, a rim)
            const int hands = eng.sys<OutdoorSys>().outdoor_hands(v, og, of, op, ol); const glm::mat4 inv = glm::inverse(rf.model);
            in.has_look_at = true; in.look_at = glm::vec3(inv * glm::vec4(ol, 1.0f)); in.look_weight = 2.4f; in.look_id = 44000u + v.id % 512u; in.gesture = anim::Gesture::None;
            in.hold_hands = uint8_t(hands); if (hands) { in.hold_halflife = 0.06f; in.fidgets = 0.0f; }
            for (int h = 0; h < 2; ++h) if (hands & (1 << h)) { in.hold_grip[h] = glm::vec3(inv * glm::vec4(og[h], 1.0f)); in.hold_fingers[h] = glm::normalize(glm::mat3(inv) * of[h]); in.hold_palm[h] = glm::normalize(glm::mat3(inv) * op[h]); in.hold_curl[h] = 0.85f; }
        }
        // A BOWLER'S BALL (people/bowler_pose.h): both hands round it, then the arm that swings it - where the clip's own hands are, turned to the ball
        const auto bowler_holds = [&] {
            const PersonLook L = people_look(a.person, a.dress); const glm::vec3 own = eng.people_ && eng.people_->ok ? glm::vec3(L.width, L.height, L.width) : glm::vec3(1.0f);
            const auto& rtm = *eng.anim_set_.runtime;
            const bowler_grip::Grip& grip = bowler_grip::of(eng.anim_set_, a.build, in.body_rest, (2.0f * own.x + own.y) / 3.0f);      // (his own fingers in the holes)
            eng.sys<PartySys>().party_bowler_size(int(v.id), own, grip);
            const bowler_pose::Held h = v.style == partyplay::kTake ? bowler_pose::taken(bowler_pose::take(rtm, 1), v.act_t, glm::vec3(0.0f, party::kReturnY, -party::kTakeReach) / own, grip)
                                                                    : bowler_pose::swung(bowler_pose::take(rtm, 0), v.style == partyplay::kThrow ? v.act_t : 0.0f, grip);
            // (to the ball on the return the hands set off slowly and are there when it is lifted, kTakeLift: at one pace from the start the elbow jumped 7 cm)
            bowler_pose::put(in, h, v.style == partyplay::kThrow ? 0.03f : v.style == partyplay::kTake && h.hands ? glm::mix(0.5f, 0.06f, party::ease(0.3f, 0.8f, v.act_t)) : 0.08f);
        };
        if (v.style == partyplay::kCarry && v.kind == npc::Kind::Person && npc::mood_of(v.mood) == npc::Mood::Calm) bowler_holds();
        if (party_at) { vibe::fn_part([&] {
            if (v.style == partyplay::kDj) rf.model[3] = glm::vec4(v.pos + party::dj::kCloser * glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), 1.0f);      // (a body is drawn 11 cm behind its place, as a player's is behind his eyes: at the desk that was what his arms came short)
            const glm::mat4 inv = glm::inverse(rf.model);
            const auto local = [&](glm::vec3 p) { return glm::vec3(inv * glm::vec4(p, 1.0f)); };
            in.gesture = anim::Gesture::None;
            const bool dances = v.style == partyplay::kDance || v.style == partyplay::kSway || v.style == partyplay::kDj;
            if (dances) in.fidgets = 0.0f;      // (no hand to the neck, the head or the watch in the middle of a dance)
            if (!dances) { in.has_look_at = true; in.look_at = local(v.style <= partyplay::kCheer ? v.aim - glm::vec3(0.0f, 1.0f, 14.0f) : v.aim); in.look_weight = 3.0f; in.look_id = 41000u + v.style; }
            if (v.style == partyplay::kDance) { in.has_look_at = true; in.look_at = local(v.aim); in.look_weight = 2.6f; in.look_id = 42000u + uint32_t(eng.sys<PartySys>().party_beats() / 8.0 + 0.37 * double(v.id)) % 512u; in.head_nod = 0.6f * party::dj::head_nod(eng.sys<PartySys>().party_beats() + 8.0 * double(v.id % 37), false); }      // (whom he dances with)
            if (v.style == partyplay::kDance || v.style == partyplay::kSway) {      // (the fingers and the wrists: engine/party_hands.h)
                const party::Kind kind = v.style == partyplay::kSway ? party::Kind::Calm : party::kMoves[party::packed_move(v.act_t)].kind;
                in.free_hands = true; in.action_fade = party::kDanceFade;
                for (int h = 0; h < 2; ++h) { const party::hands::Hand f = party::hands::dancing(v.id, h, kind, eng.sys<PartySys>().party_beats()); in.free_hand[h] = f.pose; in.free_flex[h] = f.flex; in.free_aside[h] = f.aside; }
            }
            if (v.style == partyplay::kDj) {      // (both hands on the desk's controls: engine/party_dj.h)
                const party::dj::Now d = eng.sys<PartySys>().party_dj_now(); g_dj_id = a.id;
                // (told in metres of the desk's frame at his feet - levels/city/code/party_centre.cpp dj_stands; his own body is drawn smaller than that: taken as they are his hands stopped a palm short of the controls and under the desk's top)
                const glm::mat4 desk = glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)); const PersonLook L = people_look(a.person, a.dress); const glm::vec3 own = eng.people_ && eng.people_->ok ? glm::vec3(L.width, L.height, L.width) : glm::vec3(1.0f);      // (his height and breadth: what draws him scales the pose by them)
                g_dj_desk = desk; const auto on = [&](glm::vec3 p) { return local(glm::vec3(desk * glm::vec4(p, 1.0f))) / own; };
                const auto way = [&](glm::vec3 q) { return glm::normalize(glm::mat3(inv) * glm::mat3(desk) * q); };
                in.has_look_at = true; in.look_at = on(d.look); in.look_weight = 4.0f; in.look_id = 43000u + uint32_t(d.gaze ? 100 + d.gaze : d.job[0] * 8 + d.job[1]); in.head_nod = d.nod; in.head_tilt = d.tilt;
                in.hold_hands = 3; in.hold_halflife = 0.05f; in.hold_shaped = true;
                for (int h = 0; h < 2; ++h) { in.hold_grasp[h] = d.hand[h].grasp; in.hold_open[h] = d.hand[h].open; for (int f = 0; f < 4; ++f) in.hold_tap[h][f] = d.hand[h].tap[f]; in.hold_curl[h] = d.hand[h].curl; in.hold_grip[h] = on(d.hand[h].grip); in.hold_fingers[h] = way(d.hand[h].fingers); in.hold_palm[h] = way(d.hand[h].palm); }
            }
            auto& prop = g_carry_shown[size_t(body_of[k])];
            vibe::fn_part([&] {
            if (partyplay::bowls(v.style)) {      // (the ball: taken, held, swung, let go - the ball itself is levels/city/code/party_centre.cpp's, from the same clip)
                bowler_holds();
            } else if (v.style == partyplay::kPool || v.style == partyplay::kCue) {
                const partyplay::CueNow c = partyplay::cue(v, glm::clamp(v.aim.y - v.pos.y, 0.7f, 0.9f));
                in.hold_hands = c.hands; in.hold_halflife = 0.06f; in.hold_curl[0] = 0.15f; in.hold_curl[1] = 0.85f;
                in.hold_grip[0] = c.hand[0]; in.hold_grip[1] = c.hand[1];
                in.hold_fingers[0] = glm::vec3(0.1f, -0.05f, -1.0f); in.hold_palm[0] = glm::vec3(0.0f, -1.0f, 0.0f);
                in.hold_fingers[1] = v.style == partyplay::kCue ? glm::vec3(-0.2f, 0.0f, -1.0f) : glm::vec3(-0.2f, -1.0f, 0.0f); in.hold_palm[1] = glm::vec3(-1.0f, 0.0f, 0.0f);
                prop.cue = 2; prop.cue_M = c.M;
            } else if (v.style == partyplay::kShake || v.style == partyplay::kTap || v.style == partyplay::kServe) {      // (the shaker and the glass: drawn by levels/city/code/party_centre.cpp from the same numbers)
                const partyplay::BarNow b = partyplay::bar(v.style, v.act_t);
                in.hold_hands = b.hands; in.hold_halflife = 0.05f;
                for (int h = 0; h < 2; ++h) { in.hold_curl[h] = 0.55f; in.hold_grip[h] = b.grip[h]; in.hold_fingers[h] = b.fingers[h]; in.hold_palm[h] = b.palm[h]; }
            }
            });
        }); }
        // TALKED TO (people/talk.cpp): eyes on the player (a nod, a laugh move where she looks), the gesture of the line,
        // the right hand out to the counter as the drink goes down
        if (tp) { vibe::fn_part([&] {
            const glm::mat4 inv = glm::inverse(rf.model);
            in.has_look_at = true; in.look_at = glm::vec3(inv * glm::vec4(tp->look, 1.0f));
            in.look_weight = tp->look_w; in.look_id = tp->look_id;
            in.gesture = anim::Gesture(std::clamp(tp->gesture, 0, int(anim::Gesture::Count) - 1)); in.gesture_seq = tp->gesture_seq;
            in.gesture_amp = tp->gesture_amp; in.gesture_rate = tp->gesture_rate; in.gesture_blend = tp->gesture_blend;
            in.gesture_at = glm::vec3(inv * glm::vec4(tp->point_at, 1.0f));
            in.fidgets = 0.0f;
            if (tp->reach && !(in.hold_hands & 2)) {
                in.hold_hands |= 2;
                in.hold_grip[1] = glm::vec3(inv * glm::vec4(tp->reach_at, 1.0f));
                in.hold_fingers[1] = glm::normalize(glm::vec3(-0.15f, -0.25f, -1.0f));
                in.hold_palm[1] = glm::vec3(-1.0f, 0.0f, 0.0f);
                in.hold_curl[1] = 0.55f;
                in.hold_halflife = 0.18f;
            }
            // THE BARTENDER'S HANDS ON THE COUNTER while she talks in the plain stand (2026-12-08: they hung in front of
            // her belly): the palms flat on the top, 0.10 m past its inner edge (her spot's aim: beach.nav), 0.40 m apart;
            // a gesture of the line, the glass in her hand or the hand put out take them off.
            // (CALM TALK, 2026-12-08 - engine/talk_calm.h: a line's gesture no longer takes the hands off the top; the right
            //  hand turns (about 55 degrees, the palm toward her other hand) and lifts a few centimetres toward the player - to the side for "over there" - and lies down
            //  again, over 4 s: talk.cpp hand_env. VIBE_NO_CALM_TALK=1: the gesture takes them off, as before.)
            const bool calm_hands = !talkcalm::off();
            vibe::fn_part([&] {
            if (v.style == 12 && !tp->clip && (tp->gesture == 0 || calm_hands)) {
                const glm::vec3 e = glm::vec3(inv * glm::vec4(v.aim, 1.0f));
                if (-e.z > 0.1f && -e.z < 0.6f && e.y > 0.8f && e.y < 1.3f) {
                    const float pt = tp->gesture == int(anim::Gesture::Point) ? 1.0f : 0.0f;
                    for (int hs = 0; hs < 2; ++hs) {
                        if ((in.hold_hands & (1 << hs)) || (hs == 1 && (tp->cup || tp->reach))) continue;
                        const float sx = hs ? 1.0f : -1.0f;
                        const float lift = hs == 1 && calm_hands && tp->gesture != 0 ? std::clamp(tp->hand_env, 0.0f, 1.0f) : 0.0f;
                        in.hold_hands |= uint8_t(1 << hs);
                        in.hold_grip[hs] = glm::vec3(0.20f * sx + 0.07f * pt * lift, e.y + 0.025f + 0.06f * lift, e.z - 0.10f - 0.05f * lift);
                        in.hold_fingers[hs] = glm::normalize(glm::vec3(-0.35f * sx + 0.7f * pt * lift, 0.25f * lift, -1.0f));
                        in.hold_palm[hs] = glm::normalize(glm::mix(glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(-0.8f, -0.55f, -0.15f), lift));
                        in.hold_curl[hs] = 0.15f + 0.15f * lift;
                        if (hs == 1 && calm_hands && (tp->gesture == int(anim::Gesture::Talk) || pt > 0.0f)) in.gesture = anim::Gesture::None;      // (the arm stays the hold's; a shrug is the weight)
                    }
                    in.hold_halflife = 0.25f;
                }
            }
            });
        });
        }
        const bool party_drinks = int(v.id) >= hotel_cast::party && int(v.id) < hotel_cast::limit && v.pose == npc::Pose::Sit && v.item == uint8_t(npc::Item::Cup);      // (a guest at the party centre's bars: the same glass, the same sip)
        vibe::fn_part([&] {
        if (solstice::ours(v) || party_drinks) {
            auto& prop = g_carry_shown[size_t(body_of[k])];
            const auto look = people_look(a.person, a.dress);
            const auto body = glm::scale(rf.model, glm::vec3(look.width,look.height,look.width));
            const auto inv = glm::inverse(body);
            auto local = [&](glm::vec3 p) { return glm::vec3(inv*glm::vec4(p,1)); };
            in.fidgets=0; in.layer_clip=anim::kNoClip; in.hold_halflife=.045f;
            in.seat_back=0.f;
            in.has_look_at=true; in.look_weight=2.f; in.look_id=63;
            vibe::fn_part([&] {
            if (party_drinks || v.style==solstice::Bar || v.style==solstice::Table) {
                // Reach empty-handed. Close around the stationary tumbler before
                // lifting it, then reverse that order as it lands on the marble.
                const float t=float(std::fmod(life_now+v.id*3.71,13.7+(v.id%5)*1.3));
                const auto q=solstice::drink(t);
                const auto restCup=carry::set_down(uint8_t(npc::Item::Cup),local(v.aim));
                const auto mouth=local(v.pos+glm::vec3(0,.675f*look.height,0)+fwd*.155f);
                const auto handRest=local(v.pos+glm::vec3(0,.23f,0)+fwd*.22f+
                    glm::vec3(std::cos(v.yaw),0,std::sin(v.yaw))*.174f);
                const auto center=solstice::sip_center(glm::vec3(restCup[3]),mouth,q);
                in.hold_tuck[1]=glm::smoothstep(.16f,.92f,q.lift);
                carry::Hold h;
                h.M=carry::frame(center,.72f*q.sip);
                carry::grip(h,1,anim::cup::kGrip,anim::cup::kForward,anim::cup::kPalm,.9f);
                cup_pose(q.grasp);
                in.hold_hands=2; in.hold_grip[1]=glm::mix(handRest,h.grip[1],q.reach);
                in.hold_grip[1].y+=.12f*std::sin(q.reach*3.14159265f);
                in.hold_curl[1]=.17f+.73f*q.grasp;
                in.hold_fingers[1]=h.fingers[1]; in.hold_palm[1]=h.palm[1];
                in.look_at=glm::mix(local(v.pos+fwd*1.6f+glm::vec3(0,.7f,0)),local(v.aim),q.reach*(1-q.lift));
                prop.item=uint8_t(npc::Item::Cup); prop.M=h.M; prop.cup_lift=glm::smoothstep(0.f,.14f,q.lift);
            } else {
                const float beat=float(std::fmod(solstice::room().beat,64.0));
                in.hold_hands=3; in.hold_halflife=.012f;
                in.look_at=local(v.aim+glm::vec3(.18f*std::sin(beat),.22f,0));
                for (int s=0;s<2;++s) {
                    const float side=s ? 1.f : -1.f;
                    const float pulse=.5f+.5f*std::cos(6.2831853f*(beat*(s?2.f:1.f)+s*.23f));
                    glm::vec3 at=v.aim;
                    in.hold_palm[s]={0,-1,0}; in.hold_fingers[s]={0,-.18f,-1};
                    in.hold_curl[s]=.36f;
                    if (v.style==solstice::Keys) {
                        // The seated keyboard solver takes wrist positions and animates the fingers.
                        at+=glm::vec3(side*.195f+.079f*std::sin(beat+side),.041f+.038f*pulse,.114f);
                        in.seat_desk=true;
                        in.seat_typing=1.f;
                        in.hold_hands=0;
                        (s ? in.seat_hand_r : in.seat_hand_l)=glm::vec3(glm::inverse(rf.model)*glm::vec4(at,1));
                    } else if (v.style==solstice::Guitar) {
                        const float fret=.33f+.096f*std::sin(beat*1.61f);
                        at+=s ? glm::vec3(-.097f,.058f*(2*pulse-1),.072f)
                              : glm::vec3(fret,.26f*fret-.036f,.039f);
                        in.hold_fingers[s]=s ? glm::normalize(glm::vec3(-.7f,-.68f,-.22f)) : glm::normalize(glm::vec3(.15f,.95f,-.28f));
                        in.hold_palm[s]=s ? glm::vec3(0,0,1) : glm::vec3(0,0,-1);
                        in.hold_curl[s]=s?.61f:.85f;
                    } else {
                        const glm::vec3 target=v.aim+glm::vec3(s?-.376f:.114f,s?.182f:0.f,s?-.006f:.05f);
                        const float rise=.5f-.5f*std::cos(6.2831853f*beat*(s?2.f:1.f));
                        at=target+glm::vec3(s?.075f:.104f,.072f+.109f*rise,-.251f);
                        const glm::vec3 tip=target+glm::vec3(0,.014f+.261f*rise,0);
                        const auto axis=glm::normalize(tip-at);
                        const auto right=glm::normalize(glm::cross(axis,glm::vec3(0,1,0)));
                        prop.sticks[s]=glm::mat4(glm::vec4(right,0),glm::vec4(axis,0),
                            glm::vec4(glm::cross(right,axis),0),glm::vec4(at,1));
                        in.hold_curl[s]=.92f;
                    }
                    in.hold_grip[s]=local(at);
                }
                prop.drumming=v.style==solstice::Drums;
            }
            });
        }
        });

        in.teleported = a.fresh_pose && !a.seated;
        vibe::fn_part([&] {
        if (eng.sys<CarSeatsSys>().car_entry_busy() && eng.centry_->local.guest==v.id && v.style==npc::kStyleRider) {
            const auto& rider=eng.centry_->local;
            const auto& f=rider.passengerFrame;
            const glm::mat4 local=glm::inverse(rf.model)*rider.car->st.body;
            for (int hand=0;hand<2;++hand) if (f.hold[hand]) {
                in.hold_hands|=uint8_t(1<<hand);
                in.hold_grip[hand]=glm::vec3(local*glm::vec4(f.grip[hand],1.f));
                in.hold_curl[hand]=.6f; in.hold_halflife=.05f;
            }
        }
        });
        eng.sys<CarSeatsSys>().people_entry_hands(v.id, in, rf.model);
        if (!eng.sys<ArrestSys>().held.empty()) eng.sys<ArrestSys>().officer_pose(v, rf.model, in);      // (his hands on the man he arrests)
        in.lod = a.lod;
        if (!tp && !in_car && a.unarmed && !a.die && v.act==npc::Act::None && (v.pose==npc::Pose::Walk || v.pose==npc::Pose::Stand))
            eng.sys<HoldOnSys>().people(v, rf.model, in);
        // Nearby pedestrians put weight on the support leg and lead a
        // change of course with the torso. Leave scripted poses alone.
        if (nLatch && !tp && a.unarmed && !in_car && !in.hold_hands && !v.item &&
            v.pose==npc::Pose::Walk && v.act==npc::Act::None && near_[k].d<14.f) {
            for (int j=0;j<nLatch;++j) {
                if (glm::distance(latch[j],v.pos+glm::vec3(0,1.f,0))>.73f) continue;
                const auto point=glm::vec3(glm::inverse(rf.model)*glm::vec4(latch[j],1.f));
                if (point.z>-.08f || std::abs(point.x)>.58f || point.y<.75f || point.y>1.3f) continue;
                const int hand=point.x>0?1:0;
                in.hold_hands=uint8_t(1<<hand); in.hold_halflife=.048f;
                in.hold_grip[hand]=point; in.hold_curl[hand]=.65f;
                in.hold_fingers[hand]={0,-.2f,-1}; in.hold_palm[hand]={0,-1,0};
                break;
            }
        }
        // Shared checkout clock. The customer's hand reaches first,
        // followed by the clerk. Leave any occupied arm alone.
        if (v.civic.payment>0 && !tp && !in_car && a.unarmed && !in.hold_hands &&
            v.pose==npc::Pose::Stand && v.act==npc::Act::None && !v.item && near_[k].d<18.f) {
            const bool clerk=v.style==12;
            const float beat=v.civic.payment-(clerk?.36f:.05f);
            const auto local=glm::vec3(glm::inverse(rf.model)*glm::vec4(v.aim,1.f));
            if (beat>0 && beat<.56f && local.z<-.12f && local.z> -1.3f && local.y>.65f && local.y<1.4f) {
                const float reach=std::sin(beat*5.61f);
                in.hold_hands=2; in.hold_halflife=.065f;
                const glm::vec3 target(std::clamp(local.x,.08f,.32f),local.y+.07f,std::max(local.z,-.55f));
                in.hold_grip[1]=glm::mix(glm::vec3(.29f,.95f,-.21f),target,reach);
                in.hold_fingers[1]={0,-.18f,-1}; in.hold_palm[1]={0,-1,0};
                in.hold_curl[1]=.25f;
            }
        }
        a.animator->tuning.balance_walk = a.unarmed && !in.seated && (in.action_clip<0 || in.action_in_place) &&
            !in_car && !a.die && in.lod==0;
        vibe::fn_part([&] {
        if (a.animator->tuning.balance_walk) {
            const auto& cue=v.pedestrian;
            in.pass_side=cue.shoulder;
            in.bump=cue.bump;
            in.queue=cue.queue;
            if (a.fresh_pose) a.wall_pressure[0]=a.wall_pressure[1]=0.f;
            if (eng.physics_ && std::abs(v.speed)>.3f && near_[k].d<10.f) {
                // One staggered pair of static probes per walker every six frames.
                const glm::vec3 right(std::cos(v.yaw),0.f,std::sin(v.yaw));
                for (int side=0;side<2;++side) {
                    if ((eng.frame_number_+a.id)%6u==unsigned(side*3)) {
                        const auto hit=eng.physics_->raycast(v.pos+glm::vec3(0,1.1f,0),side ? right : -right,.62f);
                        a.wall_pressure[side]=hit.hit && !hit.dynamic && std::abs(hit.normal.y)<.45f ?
                            std::clamp((.62f-hit.distance)/.3f,0.f,1.f) : 0.f;
                    }
                    in.wall[side]=a.wall_pressure[side];
                }
            } else a.wall_pressure[0]=a.wall_pressure[1]=0.f;
            in.give_way=cue.intent==npc::social::Intent::Wait ? 1.f :
                cue.intent==npc::social::Intent::Yield ? .6f : 0.f;
            if (v.civic.resident && !tp && !eng.jeep_driving() && !eng.sys<RestSys>().seat_busy()) {
                const auto relative=eng.player_.position-v.pos-glm::vec3(0,game::Player::kHalfExtents.y,0);
                const float space=v.civic.reputation<0 ? 1.35f : .95f;
                const float pressure=std::clamp((space-glm::length(relative))/.42f,0.f,1.f);
                if (pressure>0) {
                    const float side=relative.x*std::cos(v.yaw)+relative.z*std::sin(v.yaw);
                    in.give_way=std::max(in.give_way,pressure);
                    in.pass_side=npc::social::player_shoulder(in.pass_side,side,pressure);
                }
            }
            if (v.civic.reaction==npc::town::Reaction::Bump && v.civic.phase<.2f)
                in.bump=in.pass_side*(1.f-v.civic.phase/.2f);
            if (v.civic.reaction==npc::town::Reaction::Bump)
                in.give_way=std::max(in.give_way,1.f-v.civic.phase/1.6f);
        }
        });
        // the face's expression (kEmotions above): near enough to be seen (40 m), else none
        if (near_[k].d < 40.0f) {
            namespace fl = npc::facelife;
            const bool lively = partyplay::at_it(v) || (v.pose == npc::Pose::Stand && v.style == 13);      // (a good evening: more often a face)
            const fl::Moment mo = fl::moment(a.id, life_now, lively ? 1.5f : 1.0f);
            float much = npc::mood_of(v.mood) == npc::Mood::Calm ? mo.k : 0.9f;      // (how much of the expression shows over the resting face)
            int emo = tp ? std::clamp(tp->emotion, 0, kEmotionN - 1) : npc_emotion(v, a.id, double(eng.frame_number_) / 60.0, glm::distance(rf.eye,player_eye)<6.f, mo.n);
            const int by_himself = emo;
            const auto& socialCue=v.civic;
            const bool ambient=!tp && !a.die && socialCue.resident && v.act==npc::Act::None;
            vibe::fn_part([&] {
            if (ambient) {
                using Story=npc::town::Story;
                if (socialCue.reaction==npc::town::Reaction::Bump) emo=9;
                else if (socialCue.story==Story::Dispute) emo=7;
                else if (socialCue.story==Story::Apology) emo=5;
                else if (socialCue.story==Story::Thanks) emo=2;
                else if (socialCue.reaction==npc::town::Reaction::Greet) emo=socialCue.reputation<0?12:2;
                else if (socialCue.reaction==npc::town::Reaction::Listen) emo=15;
                else if (socialCue.reaction==npc::town::Reaction::Talk) emo=1;
                else if (socialCue.energy<.63f) emo=14;
                else if (socialCue.feeling<-.2f) emo=13;
                else if (socialCue.feeling>.2f || socialCue.performing) emo=2;
                if (emo!=by_himself) much=std::max(much,emo==9 ? .85f : emo==7 ? .7f : emo>=13 ? .35f : .5f);
            }
            });
            if (!tp && !a.die) {
                if (npc::mood_of(v.mood)==npc::Mood::Gather) {
                    const auto manner=npc::manner_of(v.mood);
                    if (manner==npc::kRingPhone) emo=kEWorried;
                    else if (manner==npc::kRingKneel) emo=kEFocused;
                    else if (manner==npc::kRingUpset) emo=kEGrieving;
                } else if ((v.mood&0x40) && npc::mood_of(v.mood)==npc::Mood::Calm &&
                           socialCue.reaction==npc::town::Reaction::None && !in.seated) {
                    emo=v.pose==npc::Pose::Walk ? kEPain : kETired; much=.7f;
                }
            }
            // (near enough for a face of shapes: what it does besides the expression - engine/face_person.h)
            const bool shaped = eng.sys<FacesSys>().face_morph_drives(a.id);
            facemorph::Live live; live.clock = life_now; live.one = emo == kEScornful ? (tp ? 1.0f : std::min(much * 1.3f, 1.0f)) : 0.0f;
            live.calm = tp || a.die || v.still ? 0.0f : npc::mood_of(v.mood) == npc::Mood::Calm ? 1.0f - 0.7f * std::min(much, 1.0f) : 0.25f;
            if (tp || a.die) face_toward(a, kEmotions[emo], std::max(dt, 1e-3f));
            else {
                static const bool forced = std::getenv("VIBE_NPC_FACE") != nullptr;
                const Emotion& e = kEmotions[emo];
                fl::Face f = fl::mix(fl::resting(a.id), fl::Face{ e.smile, e.wide, e.furrow, e.cheek, e.nose, e.jaw, e.brow, e.lid }, forced ? 1.0f : much);
                const bool chats = fchat.on && chat_with >= 0 && npc::mood_of(v.mood) == npc::Mood::Calm && !forced, voiced = ambient && socialCue.line;
                if (chats) f = fl::chatting(uint32_t(v.id), uint32_t(eng.npc_views_[size_t(chat_with)].id), fchat, f, !shaped);
                if (chats && fchat.mine && !fchat.laugh && shaped) { const fl::Mouth m = fl::speaking(uint32_t(v.id), fchat); live.open = m.open; live.wide = m.wide; live.speaks = true; }
                if (chats && voiced) f.jaw = 0.0f;      // (a line with a voice moves the mouth itself, below)
                // the sun: eyes narrowed out of doors on the beach; who lies in it has them shut for spells
                const float day = 1.0f - glm::clamp(eng.env_->night, 0.0f, 1.0f);
                const bool lies = v.pose == npc::Pose::Sit && (v.style == 5 || v.style == 6);
                if (npc::dress_of(v.look) == npc::Dress::Beach) { f.lid = std::max(f.lid, 0.0f) + 0.15f * day; f.cheek += 0.12f * day; }
                // (a blink every four seconds or so; twice as many while one speaks, a third over a page or a screen)
                a.animator->tuning.blink_rate = chats ? (fchat.mine ? 1.7f : 1.15f) : stands_as.row >= 0 && stands_as.phone ? 0.4f : 1.0f;
                a.animator->tuning.blink_hold = v.still ? 1.0f : lies && !chats ? fl::dozing(a.id, life_now) : 0.0f;
                face_toward(a, Emotion{ "", f.smile, f.wide, f.furrow, std::min(f.cheek, 1.0f), f.nose, f.jaw, f.brow, std::min(f.lid, 0.9f) }, std::max(dt, 1e-3f), chats && fchat.mine);
            }
            in.face_jaw = std::max(a.face[5], 0.0f); in.face_brow = a.face[6]; in.face_lid = a.face[7];
            // (a face among the nearest full-detail ones: jaw, brows and lids are its face shapes - people/face_morph.cpp;
            //  a spoken line's jaw and brows stay on the bones)
            if (shaped) { in.face_jaw = 0.0f; in.face_brow = 0.0f; in.face_lid = 0.0f; }
            const int recorded=town_voice::encounter_line(v.id);
            if (!tp && !a.die && (recorded || (ambient && socialCue.line)) && near_[k].d<12.f) {
                const auto lips=town_voice::mouth(recorded ? recorded : socialCue.line,socialCue.resident,socialCue.phase);
                if (shaped) { live.open=std::min(1.3f*lips.x,1.f); live.wide=lips.y; live.speaks=true; }
                else in.face_jaw+=.18f*lips.x;
                a.face_pack=face_pack_of(a.face[0],std::clamp(a.face[1]+.28f*lips.y,-1.f,1.f),a.face[2],a.face[3],a.face[4]);
            }
            if (shaped) { if (live.speaks) live.calm = 0.0f; eng.sys<FacesSys>().face_live(a.id, live); }
            if (tp) {      // (speaking: the jaw and the lips' width follow the line's letters - game/dialog.h mouth_at; the brows lift on it)
                in.face_jaw += tp->jaw; in.face_brow += tp->brow;
                a.face_pack = face_pack_of(a.face[0], std::clamp(a.face[1] + tp->wide, -1.0f, 1.0f), a.face[2], a.face[3], a.face[4]);
            }
        } else a.face_pack = 0.0f;
        // THE HANDS GO WITH THE WORDS, AND WHAT PEOPLE DO WITH BOTH HANDS (2026-12-24: anim/hand_sense.h, npc/hand_habits.h)
        vibe::fn_part([&] {
            in.hands_say = tp ? (tp->jaw > 0.01f ? 1.0f : 0.35f) : fchat.on && fchat.mine ? 1.0f : 0.0f;
            static const char* kOne = std::getenv("VIBE_TEST_HABIT");      // VIBE_TEST_HABIT=<kind of npc/hand_habits.h>: everybody who stands or sits about does that one, over and over (0: each in turn)
            static const bool kOld = std::getenv("VIBE_OLD_HANDS") != nullptr;
            if (kOld || tp || a.lod > 1 || !(live_stand || live_seat) || in.hold_hands || in.rest_hands || !a.unarmed || wounded || reacting || a.die || party_at || beach_at || sport || in_car || v.act != npc::Act::None ||
                v.speed > 0.1f || (!kOne && near_[k].d > 28.0f) || (a.dress & kDressEscort) || npc::mood_of(v.mood) != npc::Mood::Calm) return;
            if (stands_as.row >= 0 && (stands_as.phone || !eng.sys<StancesSys>().free_arms(stands_as.row))) return;      // (his hands are somewhere)
            namespace hb = npc::habits;
            const uint32_t me = uint32_t(v.id);
            hb::Now now = fchat.on && fchat.mine ? hb::speaks(me, fchat.n, fchat.t) : fchat.on && fchat.joke ? hb::Now{} : hb::idle(me, life_now, fchat.on, g_npc_hours < 6.5f || g_npc_hours > 20.5f);
            if (kOne) { const int n = std::atoi(kOne), one = n > 0 ? std::min(n, int(hb::kKinds) - 1) : 1 + int(life_now / 6.0) % (int(hb::kKinds) - 1); now = { hb::Kind(one), float(n > 0 ? std::fmod(life_now, double(hb::kTakes[one] + 1.5f)) : std::fmod(life_now, 6.0)) }; }
            const hb::Hands h = hb::hands(now.kind, now.t, me);
            const auto rig = art.rig(); const auto m = a.animator->model(); const int ch = rig[anim::Role::Spine2], ua = rig[anim::Role::LeftArm], fa = rig[anim::Role::LeftForeArm], hd = rig[anim::Role::LeftHand];
            if (!h.on || a.fresh_pose || ch < 0 || rig[anim::Role::Hips] < 0 || ua < 0 || fa < 0 || hd < 0 || m.size() <= size_t(std::max(std::max(ch, ua), std::max(fa, hd)))) return;
            const auto at = [&](int j) { return glm::vec3(m[size_t(j)][3]); };
            const float size = std::clamp((glm::distance(at(ua), at(fa)) + glm::distance(at(fa), at(hd))) / 0.52f, 0.7f, 1.3f);
            const glm::mat3 T = hb::chest_frame(glm::mat3(m[size_t(ch)]), at(ch) - at(rig[anim::Role::Hips]));
            const auto put = [&](glm::vec3 p) { return at(ch) + T * (size * p); };
            in.hold_hands = 3; in.hold_halflife = 0.16f; in.hold_posed = true; in.fidgets = 0.0f; in.gesture = anim::Gesture::None;
            in.hold_on_finger = h.on_finger;
            for (int s = 0; s < 2; ++s) { in.hold_grip[s] = s && h.on_finger >= 0.0f ? T * (size * h.grip[s]) : put(h.grip[s]); in.hold_fingers[s] = T * h.fingers[s]; in.hold_palm[s] = T * h.palm[s]; in.hold_point[s] = h.tip[s]; in.hold_pose[s] = h.pose[s]; in.hold_curl[s] = 0.4f; in.hold_tuck[s] = 0.8f; }
            if (h.looks > 0.5f) { in.has_look_at = true; in.look_at = put(h.look); in.look_weight = 2.5f; in.look_id = 52000u + uint32_t(now.kind); }
        });
        const float projected=anim::projected_height_px(li);
        const bool ambient_pose=a.unarmed && !wounded && !reacting && !a.die && !in.seated &&
            !in.hold_hands && !in.action_warp && !tp && v.act==npc::Act::None;
        in.share_sample=a.lod==2 && ambient_pose && projected<32.f && !a.fresh_pose;
        const float turn_rate=dt>0.f ? std::remainder(v.yaw-a.previous_heading,6.2831853f)/dt : 0.f;
        a.previous_heading=v.yaw;
        const bool speck=projected<kNpcSpeckPx && a.lod==2;
        const bool skip=!sport && a.lod==2 && !reacting && !a.fresh_pose && !a.die && a.skipped<(speck ? 3 : 1) &&
            !a.pose_rows.empty() && (speck ? ((eng.frame_number_+a.id)&3u)!=0u : !li.in_view || eng.chr_occl_hidden(a.id) ?
                ((eng.frame_number_+a.id)&1u) : anim::defer_pose(projected,v.speed,turn_rate,dt,a.id,eng.frame_number_,a.limb_speed));
        if (skip) { ++a.skipped; a.skip_dt += dt; }
        else { in.dt = dt + a.skip_dt; a.skipped = 0; a.skip_dt = 0.0f; if (a.lod >= 3) a.pose_rows.clear(); }
        // THE FRAME MOVED (2026-12-02; anim CharacterAnimationInput::frame_shift). The model is placed by what the
        // person does: where the feet are while sitting down or getting up, the seat (lowered by its height for a
        // seat's clip) once seated, the car's seat. When that changes, the animator is told how the frame moved, so
        // the body shown stays where it was and blends from there - the hips had jumped 0.4 - 1.3 m in a frame as
        // somebody sat down or began to get up (VIBE_LOG_NPC_ANIM). Measured from the last frame it was posed in.
        vibe::fn_part([&] {
        {
            static glm::mat4 posed_model[kNpcBodies];
            static uint32_t fkey[kNpcBodies], fkey_of[kNpcBodies] = {};
            static bool fpending[kNpcBodies];
            const size_t fb = size_t(body_of[k]);
            const uint32_t key = uint32_t(v.act) | (v.pose == npc::Pose::Sit ? 16u : 0u) | (loop_seat ? 32u : 0u) | (a.seated ? 64u : 0u) | (at_desk ? 128u : 0u) | (near_[k].car >= 0 ? 256u : 0u);
            if (a.fresh_pose || fkey_of[fb] != a.id) { fkey_of[fb] = a.id; fkey[fb] = key; fpending[fb] = false; }
            else if (key != fkey[fb]) { fkey[fb] = key; fpending[fb] = true; }
            static const bool kNoShift = std::getenv("VIBE_NPC_NO_FRAME_SHIFT") != nullptr;      // (to compare)
            if (!skip) {
                if (fpending[fb] && !a.fresh_pose && !kNoShift) { in.frame_shift_on = true; in.frame_shift = glm::inverse(rf.model) * posed_model[fb]; }
                fpending[fb] = false;
                posed_model[fb] = rf.model;
            }
        }
        });
        // THE LIMB GUARD (people/limb_guard.cpp, people/limb_world.h): no limb inside the body or inside what it sits at or
        // in - this place's stool, counter, table, desk, sunbed or car seat, as simple boxes where the place has them
        if (a.lod < 2 && a.unarmed && !in.stance.flesh && (in.fidgets > 0.0f || in.gesture != anim::Gesture::None || a.animator->gesture() != anim::Gesture::None)) eng.sys<StancesSys>().shapes(in, people_look(a.person, a.dress));      // (a gesture's hand lies on THIS body)
        anim::limb::World lw;
        lw.weight = a.lod < 3 && !crawling ? eng.sys<LimbsSys>().limb_guard_weight(glm::vec3(rf.model[3]) + glm::vec3(0.0f, 0.9f, 0.0f)) : 0.0f;
        if (a.lod < 3 && (a.seated || in.action_warp)) lw.drawn = people_look(a.person, a.dress).height;      // (on a seat: the drawn hips on it - build_fit.h seat_shift)
        if (lw.weight > 0.0f) { vibe::fn_part([&] {
            const PersonLook L = people_look(a.person, a.dress);
            if (const FaceMixSys::Flesh* own = a.person ? eng.sys<FaceMixSys>().flesh(L) : nullptr) { lw.own = &own->body; lw.own_trunk = &own->trunk; }
            limbworld::Into to{ glm::inverse(rf.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width))) };
            const glm::vec3 up(0.0f, 1.0f, 0.0f), right(std::cos(v.yaw), 0.0f, std::sin(v.yaw));
            namespace lb = anim::limb;
            if (in.held == anim::HeldItem::Rifle || in.held == anim::HeldItem::Tablet) lw.skip_arms = 3;     // (the hands on what they hold)
            lw.skip_arms |= in.hold_hands | a.animator->touching();      // (... or on his own neck)
            lw.free_feet = a.seated || v.pose == npc::Pose::Sit;
            vibe::fn_part([&] {
            if (near_[k].car >= 0) {
                glm::mat4 hip, other; glm::vec3 hl, hr; float legs = 0.0f;
                anim::CharacterAnimationInput::SeatExtras more;
                if (eng.sys<CarStreamSys>().npc_car_seat(near_[k].car, near_[k].seat, hip, hl, hr, legs, &more)) {
                    // (the door is on the side away from the other front seat)
                    float side = 0.0f;
                    if (eng.sys<CarStreamSys>().npc_car_seat(near_[k].car, near_[k].seat == 1 ? 0 : 1, other, hl, hr, legs))
                        side = glm::dot(glm::vec3(hip[3]) - glm::vec3(other[3]), glm::vec3(hip[0])) >= 0.0f ? 1.0f : -1.0f;
                    limbworld::car_seat(lw, to, hip, side, &more);
                }
            } else if (loop_seat && v.style == 1) {
                // a bar stool (npc.h kSeatHeightCm: 0.75 m; 0.19 m round): its seat and its post - feet tucked back on its ring
                // are fine, a shin through the post is not; the counter's top and its front panel 0.22 m in under it (the knees
                // go under the overhang); `aim` is the counter's near edge at its top
                // (2026-12-10, agent "guns2": the seat's own disc is no longer a thing the LEGS are pushed out of. The hips are put 10 cm
                //  over the seat's top, so the thighs - 8 - 9 cm thick, more in trousers - lie IN that disc by a centimetre or
                //  two wherever they cross it, and the guard sent them out of it the short way: forward and down, the legs
                //  hanging straight in front of the stool, the body "standing at the counter" (the owner's tour: a diner guest
                //  "stands hunched ... no stool", a beach bar guest's "legs hang straight"). A seat holds the thighs; the post stays.)
                to.box(lw, v.pos - up * 0.42f, glm::vec3(0.04f, 0.33f, 0.04f), right, up, -fwd, lb::kLegs);
                if (in.rest_hands) {
                    const glm::vec3 e = v.aim;
                    const float floor = v.pos.y - float(npc::kSeatHeightCm[1]) * 0.01f, top = e.y;
                    to.box(lw, e + fwd * 0.30f - up * 0.03f, glm::vec3(1.2f, 0.03f, 0.30f), right, up, -fwd, lb::kArms | lb::kLegs | lb::kTop);      // (kTop: hands only come UP out of a top - anim/limb_guard.h)
                    const float ph = std::max(top - 0.06f - floor, 0.1f) * 0.5f;
                    to.box(lw, glm::vec3(e.x, floor + ph, e.z) + fwd * 0.42f, glm::vec3(1.2f, ph, 0.20f), right, up, -fwd, lb::kArms | lb::kLegs);
                }
            } else if (loop_seat && (v.style == 2 || v.style == 3)) {
                // at a table: the places do not say where its edge is - a diner's table (0.75 m high, its near edge a
                // forearm in front of the seat: 0.32 m) is taken; only its top (the hands, the knees under it)
                limbworld::chair_back(lw, to, v.pos, fwd, right, seat_back_at, seat_back_lean);
                to.box(lw, v.pos - up * 0.11f, glm::vec3(0.19f, 0.025f, 0.19f), right, up, -fwd, lb::kLegs);      // (the chair's seat - 6 cm lower since guns2: the thighs lie ON a seat, they are not pushed out of its top)
                to.box(lw, v.pos + fwd * 0.67f + up * 0.275f, glm::vec3(0.6f, 0.025f, 0.35f), right, up, -fwd, lb::kArms | lb::kLegs | lb::kTop);
            } else if (at_desk) {
                // the desk under the keyboard (`aim`: the middle of its top), its edge a hand in front of it
                to.box(lw, v.aim + fwd * 0.20f - up * 0.04f, glm::vec3(0.7f, 0.025f, 0.35f), right, up, -fwd, lb::kArms | lb::kLegs | lb::kTop);
            } else if (v.pose == npc::Pose::Sit && (v.style == 5 || v.style == 6) && !loop_seat) {
                // lying: a towel on the ground, or a sunbed's mattress (flat to the feet, the back raised 32 degrees from
                // its hinge 0.22 m behind the seat point - make_beach.py sunbed); they carry the body
                lying::boxes(lw, to, v.pos, fwd, right, v.style == 6);
                // (the hands at rest come down onto this body's own belly / the bed: anim/limb_guard.h World::settle)
                lw.settle = lying_settle; lw.down = glm::normalize(glm::mat3(to.Mi) * glm::vec3(0.0f, -1.0f, 0.0f));
            } else if (v.style == 12 && v.pose != npc::Pose::Sit) {
                // the beach bar's keeper at her work (wk_mix, wk_slice: made without a counter - her wrists dipped 1 - 4 cm
                // into its top; 2026-12-09): the counter's top from its inner edge (her spot's aim, beach.nav) on, as a top
                // (2026-12-10, agent "left": the counter as a BLOCK 0.30 m deep under its top, not a 6 cm board. Measured with the
                //  drawn joints (VIBE_LOG_BAR_HANDS "drawn wrists"): on her own body the clips' wrists come to 0.95 - 1.03 m at
                //  0.21 - 0.29 m in front of her - at the edge, 5 - 13 cm under the 1.08 m top; the board's underside is at 1.02, so
                //  the guard took those as "under the table" (kTopFull .. kTopNone) and let them be: the hands in the counter's
                //  front. As a block, a hand past the edge and under the top comes UP onto it (kTop); a hand that hangs at her
                //  side or works in front of the edge is not in it)
                const float ahead = glm::dot(v.aim - v.pos, fwd), over = v.aim.y - v.pos.y;
                static const bool kBoard = std::getenv("VIBE_BAR_COUNTER_BOARD") != nullptr;      // VIBE_BAR_COUNTER_BOARD=1: the bar keeper's counter is a 6 cm board for the limb guard, as before 2026-12-10 (to compare)
                const float half_h = kBoard ? 0.03f : 0.15f;
                if (ahead > 0.1f && ahead < 0.6f && over > 0.8f && over < 1.3f)
                    to.box(lw, v.aim + fwd * 0.30f - up * half_h, glm::vec3(1.2f, half_h, 0.30f), right, up, -fwd, lb::kArms | lb::kTop);
            } else if (loop_seat || (a.seated && !at_desk)) {
                limbworld::chair_back(lw, to, v.pos, fwd, right, seat_back_at, seat_back_lean);
                to.box(lw, v.pos - up * 0.11f, glm::vec3(0.19f, 0.025f, 0.19f), right, up, -fwd, lb::kLegs);     // (a chair's seat, under the thighs - 6 cm lower since guns2, as at a table)
            }
            });
        });
        }
        if (sport) {
            // These anchors are on the belt or playing surface. The generic
            // eye offset and floor probe would pull feet off the equipment.
            rf.model=glm::translate(glm::mat4(1),v.pos)*glm::rotate(glm::mat4(1),-v.yaw,glm::vec3(0,1,0));
            lw.weight=0.f;
        }
        if (v.tilt.x != 0.0f || v.tilt.y != 0.0f) {      // (in a cabin that leans: about his seat, as it does)
            const glm::vec3 ahead(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), right(std::cos(v.yaw), 0.0f, std::sin(v.yaw));
            const glm::quat lean = glm::angleAxis(v.tilt.x, right);
            rf.model = glm::translate(glm::mat4(1.0f), v.pos) * glm::mat4_cast(glm::angleAxis(v.tilt.y, lean * ahead) * lean) * glm::translate(glm::mat4(1.0f), -v.pos) * rf.model;
            lw.weight = 0.0f;
        }
        const bool cloth = sway::simulate_visible(a.lod, li.distance, li.in_view && !eng.chr_occl_hidden(a.id), a.die);
        posed.push_back({ &a, in, rf, skip, near_[k].view, near_[k].car < 0, lw, cloth });
        if (sport && a.lod<3) posed.back().athlete=body_of[k];
        // Save the previous pose before the jobs overwrite it. Only a
        // pedestrian struck this frame needs the extra sample.
        if (a.die && a.hit_kind==1 && posed.back().person && !skip && !in.seated &&
            !a.fresh_pose && a.palette_prev>=0 && a.lod<3 && !in.action_warp) {
            anim::impact::Parts before;
            if (anim::impact::sample(art.rig(),a.animator->model(),glm::mat3(a.model),before)) {
                posed.back().stride=int(strides.size());
                strides.push_back(before);
            }
        }
    }
    CPU_LAP(lap, "+np-inputs");
    // ---- posed on the job threads, eight at a time (pose_update_all's probes are that many)
    for (size_t i0 = 0; i0 < posed.size(); i0 += 8) {
        PoseJob jobs[8];
        int nj = 0;
        for (size_t i = i0; i < std::min(posed.size(), i0 + 8); ++i) if (!posed[i].skip) jobs[nj++] = { posed[i].a->animator.get(), &posed[i].in };
        if (nj) { CPU_SCOPE("+np-anim"); eng.sys<BodySys>().pose_update_all(jobs, nj); }
    }
    CPU_SCOPE("+np-finish");      // (the poses made into palettes: the fit, the limb guard, sway, faces - to the end of the function)
    // (most of it several at a time: state/pose_job.h. Not who stands on a platform - his shoes are measured first - or plays a sport, and nobody
    //  while a log follows one pose through)
    static std::vector<PoseJobWork> own;
    static std::vector<PoseFinish> who;
    static const bool kOneByOne = std::getenv("VIBE_NPC_ONE_BY_ONE") || std::getenv("VIBE_LOG_LYING") || std::getenv("VIBE_LOG_DANCE") || std::getenv("VIBE_LOG_GRIP");      // VIBE_NPC_ONE_BY_ONE=1: people's poses finished one after the other on the main thread (as before 2027-01-02, to compare)
    who.clear();
    if (own.size() < posed.size()) own.resize(posed.size());
    for (size_t i = 0; i < posed.size(); ++i) {
        Posed& r = posed[i];
        MpAvatar& a = *r.a;
        const npc::View* lv = r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? &eng.npc_views_[size_t(r.view)] : nullptr;
        r.platform = eng.npc_ && lv && a.lod<=1 && !r.in.seated && !r.in.action_warp &&
            (lv->pose==npc::Pose::Stand || lv->pose==npc::Pose::Walk || lv->pose==npc::Pose::Run) &&
            lv->act==npc::Act::None && r.in.injury.low<=.1f &&
            eng.npc_->bus_floor({lv->pos.x,lv->pos.z},npc::kNoSolid)>npc::kNoSolid*.5f;
        if (kOneByOne || r.skip || r.platform || r.athlete >= 0 || a.lod >= 3 || r.in.lod >= 3) continue;
        r.work = &own[i];
        who.push_back({ a.animator.get(), &r.in, &r.lw, a.build, r.work });
    }
    { CPU_SCOPE("+np-fit"); eng.sys<BodySys>().pose_finish_all(who); }
    for (Posed& r : posed) {
        MpAvatar& a = *r.a;
        if (a.lod!=2 || a.fresh_pose) { a.limb_valid=false; a.limb_speed=0.f; }
        vibe::fn_part([&] {
        if (!r.skip && a.lod==2 && r.in.dt>.001f) {
            const auto& rig=art.rig();
            const auto pose=a.animator->model();
            int j=0;
            float peak=0.f;
            for (auto role : {anim::Role::LeftHand,anim::Role::RightHand,anim::Role::LeftFoot,anim::Role::RightFoot}) {
                const auto point=glm::vec3(pose[size_t(rig[role])][3]);
                if (a.limb_valid) peak=std::max(peak,glm::distance(point,a.limb_previous[j])/r.in.dt);
                a.limb_previous[j++]=point;
            }
            a.limb_speed=std::max(peak,a.limb_speed*.78f);
            a.limb_valid=true;
        }
        });
        if (r.skip) a.palette = eng.sys<BodySys>().body_push_rows(a.pose_rows);
        else { vibe::fn_part([&] {
            // (SWAY - people/sway_people.cpp: whose pose this is, so that loose cloth and long hair swing on the people near the eye)
            SwayCtx sway_c;
            if (a.lod < 3 && eng.sys<LimbsSys>().sway_ctx(a.id, a.build, a.person, a.dress, r.rf.model, r.in.dt, r.cloth, sway_c)) eng.sway_pending_ = &sway_c;
            vibe::fn_part([&] {
            {
                // VIBE_LOG_LYING=1: who lies on a sunbed or a towel near the eye, every 300 frames - the body, and (body_push_pose) its elbows and wrists after each step
                glm::mat4 bedm(1.0f);
                const npc::View* lv = r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? &eng.npc_views_[size_t(r.view)] : nullptr;
                static const bool kLy = std::getenv("VIBE_LOG_LYING") != nullptr;      // VIBE_LOG_LYING=1: who lies on a sunbed or a towel near the eye, every 300 frames - the elbows and wrists after each step of the drawn pose, in the bed's frame (right, up, toward the feet)
                // (2026-12-10, guns3: and who sits on a stool or a chair - styles 1 - 3 - with the clip played and the legs)
                if (kLy && lv && lv->pose == npc::Pose::Sit && (lv->style == 5 || lv->style == 6 || (lv->style >= 1 && lv->style <= 3)) && a.lod <= 1 && eng.frame_number_ % 300 == 0) {
                    if (lv->style <= 3)
                        log::infof("[lying] seat: body %u style %d clip %s warp %d full %d seated %d act %d", a.id, int(lv->style), r.in.action_clip >= 0 ? eng.anim_set_.runtime->clip(r.in.action_clip).name.c_str() : "-",
                                   int(r.in.action_warp), int(r.in.action_warp_full), int(r.in.seated), int(lv->act));
                    const PersonLook L = people_look(a.person, a.dress);
                    const glm::vec3 rt(std::cos(lv->yaw), 0.0f, std::sin(lv->yaw)), fw(std::sin(lv->yaw), 0.0f, -std::cos(lv->yaw));
                    const glm::mat4 bed(glm::vec4(rt, 0.0f), glm::vec4(0, 1, 0, 0), glm::vec4(fw, 0.0f), glm::vec4(lv->pos, 1.0f));
                    bedm = glm::inverse(bed) * r.rf.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
                    t_lying_log = &bedm;
                    log::infof("[lying] body %u id %d style %d build %d mh %d female %d height %.3f width %.3f belly %d hold_hands %d held %d seated %d guard weight %.2f shapes %d frame %llu", a.id, int(lv->id), int(lv->style), a.build, int(L.mh), int(L.female),
                               double(L.height), double(L.width), int((lv->id % 3u) != 0u), int(r.in.hold_hands), int(r.in.held), int(r.in.seated), double(r.lw.weight), r.lw.n, static_cast<unsigned long long>(eng.frame_number_));
                }
                // A captured step bypasses locomotion IK. On the platform
                // keep the heel and toe above their own tread during blends.
                const bool platform = r.platform;
                static const int joints[]{eng.sys<BodySys>().body_bone("LeftFoot"),eng.sys<BodySys>().body_bone("LeftToeBase"),eng.sys<BodySys>().body_bone("RightFoot"),eng.sys<BodySys>().body_bone("RightToeBase")};
                glm::mat4 shoe_model;
                if (platform) {
                    const PersonLook look = people_look(a.person,a.dress);
                    shoe_model = glm::scale(r.rf.model,glm::vec3(look.width,look.height,look.width));
                    const auto pose = a.animator->model();
                    for (int j=0;j<4;++j) {
                        const size_t k = size_t(joints[j]);
                        if (k>=pose.size()) continue;
                        const auto p = shoe_model*pose[k][3];
                        const float floor = eng.npc_->bus_floor({p.x,p.z},npc::kNoSolid);
                        const float delta = floor-shoe_model[3].y;
                        if (std::abs(delta)<=npc::kStepUp) r.lw.sole_floor[j/2][j%2]=delta/look.height;
                    }
                }
                bool fitted=false;
                if (r.athlete>=0 && lv && eng.people_) {
                    const auto look=people_look(a.person,a.dress);
                    auto rest_points=r.in.body_rest;
                    if (rest_points.size()<art.skeleton().rest_pos.size()) rest_points=art.skeleton().rest_pos;
                    auto& athlete=g_carry_shown[size_t(r.athlete)];
                    auto& gear=athlete.kit;
                    float end=npc::sports::side(lv->yaw);
                    bool football=npc::football::playing(lv->style);
                    glm::vec3 ball=football ? sports_pose::turn(0,lv->yaw,0)*(lv->aim-lv->pos) : glm::vec3(0);
                    const sports_pose::Body wearer{art.skeleton(),art.rig(),rest_points,eng.body_P_,eng.body_R_};
                    const glm::vec3 size{look.width,look.height,look.width};
                    if (npc::sports::tennis(lv->style)) {
                        static tennis_pose::Sampler takes;
                        const float t=npc::sports::time(lv->style,lv->act_t);
                        fitted=tennis_pose::solve(wearer,size,takes.at(*eng.anim_set_.runtime,lv->style,t,end),lv->style,lv->act_t,end,gear);
                    } else fitted=sports_pose::solve(wearer,size,lv->style,lv->act_t,lv->id,gear,
                        lv->speed,(lv->seat&2)!=0,ball,&athlete.football,dt);
                    if (fitted) {
                        if (football) gear.ball=lv->aim;
                        if (npc::sports::tennis(lv->style)) {
                            const auto centre=lv->aim-glm::vec3(0,0,end*npc::sports::depth);
                            gear.ball=centre+npc::sports::ball(lv->style,npc::sports::time(lv->style,lv->act_t));
                        }
                        if (!eng.people_->sports_kit.index_count && (football || npc::sports::fishing(lv->style) || lv->style==npc::sports::curl || npc::sports::tennis(lv->style))) {
                            const auto& kit=sports_pose::kit();
                            eng.people_->sports_kit=create_mesh_from_data(eng.device_,eng.allocator_,eng.graphics_queue_,eng.graphics_queue_family_,
                                kit.vertices.data(),uint32_t(kit.vertices.size()),kit.indices.data(),uint32_t(kit.indices.size()));
                        }
                        a.palette=eng.sys<BodySys>().body_push_pose(&a.pose_rows,a.build,true);
                    }
                }
                // VIBE_LOG_DANCE=<frames>: every so many frames, of whoever dances at the beach bar or in the club: the dance, and (body_push_pose) elbows and wrists after each step, his own right, up, back
                static const int kDanceLog = std::getenv("VIBE_LOG_DANCE") ? std::max(1, std::atoi(std::getenv("VIBE_LOG_DANCE"))) : 0;      // VIBE_LOG_DANCE=<frames>: every so many frames, a dancer's elbows and wrists after each step of the drawn pose (or, with VIBE_LOG_ODD_WHO, that body's whatever it does)
                static const glm::mat4 kOwn(1.0f);
                if (kDanceLog && lv && (oddmoves::one() ? uint32_t(a.id) == oddmoves::one() : lv->pose == npc::Pose::Stand && (lv->style == 13 || lv->style == partyplay::kDance)) && eng.frame_number_ % uint64_t(kDanceLog) == 0) {
                    const anim::ClipId c = r.in.action_clip;
                    log::infof("[dance] frame %llu person %u build %d lod %d at %.1f %.1f %.1f yaw %.2f: %s %.2f s, over it %s, hold %d", (unsigned long long)eng.frame_number_, unsigned(lv->id), a.build, a.lod, double(lv->pos.x), double(lv->pos.y), double(lv->pos.z), double(lv->yaw),
                               c >= 0 ? eng.anim_set_.runtime->clip(c).name.c_str() : "-", double(r.in.action_time), r.in.layer_clip >= 0 ? eng.anim_set_.runtime->clip(r.in.layer_clip).name.c_str() : "-", int(r.in.hold_hands));
                    // (and as the clip itself has them, before any layer: "clip")
                    if (c >= 0) {
                        const auto& rt = *eng.anim_set_.runtime; static const auto ctx = rt.create_context(1); static std::vector<anim::Transform> cp; static std::vector<glm::mat4> cm;
                        cp.resize(size_t(rt.skeleton().size())); cm.resize(cp.size()); rt.sample(*ctx, 0, c, r.in.action_time, cp); rt.local_to_model(*ctx, cp, cm);
                        const auto p = [&](anim::Role q) { return glm::vec3(cm[size_t(rt.rig()[q])][3]); }; using R = anim::Role;
                        const glm::vec3 q[6] = { p(R::LeftForeArm), p(R::LeftHand), p(R::RightForeArm), p(R::RightHand), p(R::Hips), p(R::Spine2) }, sl = p(R::LeftArm), sr = p(R::RightArm), n = p(R::Neck);
                        log::infof("[lying]   %-9s elbowL (%.2f %.2f %.2f) wristL (%.2f %.2f %.2f) elbowR (%.2f %.2f %.2f) wristR (%.2f %.2f %.2f) hips (%.2f %.2f %.2f) chest (%.2f %.2f %.2f) mirror %d", "clip", q[0].x, q[0].y, q[0].z, q[1].x, q[1].y, q[1].z, q[2].x, q[2].y, q[2].z, q[3].x, q[3].y, q[3].z, q[4].x, q[4].y, q[4].z, q[5].x, q[5].y, q[5].z, int(r.in.action_mirror));
                        log::infof("[lying]   %-9s shoulders (%.2f %.2f %.2f) (%.2f %.2f %.2f) neck (%.2f %.2f %.2f)", "clip", sl.x, sl.y, sl.z, sr.x, sr.y, sr.z, n.x, n.y, n.z);
                    }
                    t_lying_log = &kOwn;
                }

                if (r.work) a.palette = eng.sys<BodySys>().pose_take(*r.work, &a.pose_rows, a.build);
                else if (!fitted) eng.sys<BodySys>().pose_finish(*a.animator, r.in, a.lod >= 3 ? nullptr : &a.palette, &a.pose_rows, a.build, &r.lw);
                // Measure the fitted shoes, not just the simulated root.
                if (static const bool feet_log = std::getenv("VIBE_LOG_NPC_FLOAT") != nullptr;
                    feet_log && platform && a.palette>=0 && eng.frame_number_%30==0) {
                    const auto& m=shoe_model;
                    float gap[4]{};
                    for (int j=0;j<4;++j) {
                        const size_t k = size_t(joints[j]);
                        if (k>=eng.body_Pb_.size()) continue;
                        const float rest = k<r.in.body_rest.size() ? r.in.body_rest[k].y : eng.body_bones_[k].head.y;
                        const auto sole = m*glm::vec4(eng.body_Pb_[k]-eng.body_R_[k][1]*rest,1.f);
                        gap[j] = sole.y - eng.sys<CarGroundSys>().people_ground(sole.x,sole.z);
                    }
                    log::infof("[stop-feet] %u pose %d frame %llu root %.3f heel/toe L %+.3f %+.3f R %+.3f %+.3f clip %d",
                        unsigned(lv->id),int(lv->pose),static_cast<unsigned long long>(eng.frame_number_),double(m[3].y),
                        double(gap[0]),double(gap[1]),double(gap[2]),double(gap[3]),int(r.in.action_clip));
                }
                t_lying_log = nullptr;
            }
            });
            eng.sway_pending_ = nullptr;
            // VIBE_LOG_TABLE_HANDS=1: who sits or stands at a top (a table, a counter, a desk) near the eye - the largest move of a DRAWN wrist in one frame (after the build's
            // fit, the limb guard and the joint limits: body_push_pose), every 300 frames. A snap shows as centimetres.
            if (static const bool lth = std::getenv("VIBE_LOG_TABLE_HANDS") != nullptr; lth && a.lod <= 1 && a.palette >= 0 && [&] {      // (who has a top before him: a table, a counter, a desk; the bar's keeper and who rests his hands also with the guard off)
                    for (int i = 0; i < r.lw.n; ++i) if (r.lw.touch[i] & anim::limb::kTop) return true;
                    return r.in.rest_hands != 0 || (r.view >= 0 && size_t(r.view) < eng.npc_views_.size() && eng.npc_views_[size_t(r.view)].style == 12); }()) {
                struct Seen { glm::vec3 w[2]{}; float worst = 0.0f, sum = 0.0f; int n = 0; uint64_t frame = 0; };
                static std::map<uint32_t, Seen> seen;
                static const int kH[2] = { eng.sys<BodySys>().body_bone("LeftHand"), eng.sys<BodySys>().body_bone("RightHand") };
                Seen& t = seen[a.id];
                if (kH[0] >= 0 && kH[1] >= 0 && size_t(std::max(kH[0], kH[1])) < eng.body_Pb_.size()) {
                    for (int s = 0; s < 2; ++s) {
                        const glm::vec3 w = eng.body_Pb_[size_t(kH[s])];
                        if (t.frame + 1 == eng.frame_number_) { const float d = glm::distance(w, t.w[s]); t.worst = std::max(t.worst, d); t.sum += d; ++t.n; }
                        t.w[s] = w;
                    }
                    t.frame = eng.frame_number_;
                    if (eng.frame_number_ % 300 == 0 && t.n > 0) {
                        log::infof("[table-hands] body %u (style %d): the largest step of a drawn wrist %.1f cm in a frame, mean %.2f cm, over %d frames; wrists now %.2f / %.2f m over the seat's frame",
                                   a.id, r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? int(eng.npc_views_[size_t(r.view)].style) : -1, double(t.worst * 100.0f), double(t.sum / float(t.n) * 100.0f), t.n / 2, double(t.w[0].y), double(t.w[1].y));
                        t.worst = t.sum = 0.0f; t.n = 0;
                    }
                }
            }
            {   // (where the chest is: what is carried is held from it next frame)
                carry::Shown& sh = g_carry_shown[size_t(&a - eng.npc_bodies_.data())];
                // A flinch can move the drawn hand well away from the original
                // grip. Follow it through the final body fit. During pickup and
                // set-down hold_lean is zero and the authored path owns the item.
                const bool handle = r.in.hold_hands==2 && r.in.hold_lean!=0.f && carry::has_handle(sh.item);
                if (handle && a.lod < 3 && a.palette >= 0 && sh.id == a.id) {
                    const int wrist=eng.sys<BodySys>().body_bone("RightHand"), knuckle=eng.sys<BodySys>().body_bone("RightHandMiddle1");
                    if (wrist >= 0 && knuckle >= 0 && size_t(std::max(wrist,knuckle)) < eng.body_Pb_.size()) {
                        const glm::vec3 palm=glm::mix(eng.body_Pb_[size_t(wrist)],eng.body_Pb_[size_t(knuckle)],.8f);
                        const glm::vec3 target=palm+r.in.hold_palm[1]*.028f;
                        sh.M[3] += glm::vec4(target-r.in.hold_grip[1],0);
                    }
                }
                if (sh.item == uint8_t(npc::Item::Cup) && sh.cup_lift > 0 && r.in.hold_hands == 2 &&
                    a.lod < 3 && a.palette >= 0 && sh.id == a.id) {
                    const auto& hand = eng.anim_set_.hand[1];
                    const int w = eng.anim_set_.runtime->rig()[anim::Role::RightHand];
                    const int m = hand.finger[1][0], i = hand.finger[0][0], l = hand.finger[3][0];
                    const auto& P = eng.body_Pb_;
                    if (std::min({w, m, i, l}) >= 0 && size_t(std::max({w, m, i, l})) < P.size())
                        anim::cup::follow(sh.M, sh.cup_lift, P[size_t(w)], P[size_t(m)], P[size_t(i)], P[size_t(l)]);
                }
                // (a phone: as the drawn hand has it, place and turn - at its grip's own place it was in the air whenever the hand was still on its way)
                if ((sh.item == uint8_t(npc::Item::Phone) || sh.item == carry::kPhoneAtEar) && r.in.hold_hands == 2 && a.lod < 3 && a.palette >= 0 && sh.id == a.id) {
                    const int w = eng.sys<BodySys>().body_bone("RightHand"), m = eng.sys<BodySys>().body_bone("RightHandMiddle1"), i = eng.sys<BodySys>().body_bone("RightHandIndex1"), l = eng.sys<BodySys>().body_bone("RightHandPinky1");
                    if (std::min({ w, m, i, l }) >= 0 && size_t(std::max({ w, m, i, l })) < eng.body_Pb_.size()) {
                        const auto& P = eng.body_Pb_; const glm::vec3 f = glm::normalize(P[size_t(m)] - P[size_t(w)]), f0 = glm::normalize(r.in.hold_fingers[1]); glm::vec3 n = glm::normalize(glm::cross(f, P[size_t(i)] - P[size_t(l)]));
                        if (glm::dot(n, r.in.hold_palm[1]) < 0.0f) n = -n; const glm::vec3 n0 = glm::normalize(r.in.hold_palm[1] - f0 * glm::dot(r.in.hold_palm[1], f0));
                        const glm::mat3 T = glm::mat3(glm::cross(f, n), f, n) * glm::transpose(glm::mat3(glm::cross(f0, n0), f0, n0)); const glm::vec3 palm = glm::mix(P[size_t(w)], P[size_t(m)], 0.8f) + n * 0.028f;
                        const glm::vec3 at = palm + T * (glm::vec3(sh.M[3]) - r.in.hold_grip[1]); sh.M = glm::mat4(T * glm::mat3(sh.M)); sh.M[3] = glm::vec4(at, 1.0f);
                    }
                }
                // (a flying disc in the right hand: from the hand as it is drawn)
                const npc::View* bv = r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? &eng.npc_views_[size_t(r.view)] : nullptr;
                if (bv && eng.people_ && !eng.people_->sports_kit.index_count && npc::beachlife::game(bv->style) && beachplay::at_it(*bv)) {
                    const auto& kit = sports_pose::kit();
                    eng.people_->sports_kit = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, kit.vertices.data(), uint32_t(kit.vertices.size()), kit.indices.data(), uint32_t(kit.indices.size()));
                }
                sh.disc_was = sh.disc && sh.id == a.id; sh.disc_P = sh.disc_M; sh.disc = false;
                if (bv && bv->style == npc::beachlife::kDisc && beachplay::at_it(*bv) && a.lod < 3 && npc::beachlife::holds(npc::beachlife::time(bv->yaw, bv->act_t))) {
                    const int wrist = eng.sys<BodySys>().body_bone("RightHand"), knuckle = eng.sys<BodySys>().body_bone("RightHandMiddle1");
                    if (wrist >= 0 && knuckle >= 0 && size_t(std::max(wrist, knuckle)) < eng.body_Pb_.size()) { sh.disc = true; sh.disc_M = beachplay::disc_held(eng.body_Pb_[size_t(wrist)], eng.body_Pb_[size_t(knuckle)]); }
                }
                const int sp2 = eng.anim_set_.runtime->rig()[anim::Role::Spine2];
                if (sp2 >= 0 && a.lod < 3 && size_t(sp2) < a.animator->model().size()) { sh.chest = glm::vec3(a.animator->model()[size_t(sp2)][3]); sh.chest_ok = true;
                    // (and which way the shoulders are turned: a dancer's glass goes round with them)
                    const auto& rig = eng.anim_set_.runtime->rig(); const glm::vec3 across = glm::vec3(a.animator->model()[size_t(rig[anim::Role::RightArm])][3] - a.animator->model()[size_t(rig[anim::Role::LeftArm])][3]);
                    sh.turn = std::clamp(std::atan2(-across.z, across.x), -1.3f, 1.3f); if (const int hd = rig[anim::Role::Head]; hd >= 0) {
                        sh.head = sh.head_drawn = a.animator->model()[size_t(hd)]; if (sh.item == carry::kPhoneAtEar || sh.item == carry::kCigaretteItem || sh.item == uint8_t(npc::Item::Cup)) if (const int b = eng.sys<BodySys>().body_bone("Head"); b >= 0 && size_t(b) < eng.body_Pb_.size()) sh.head_drawn[3] = glm::vec4(eng.body_Pb_[size_t(b)], 1.0f);
                    }
                }
                // (and where the tool is: from the hands as the clip has just put them)
                sh.tool_ok = false;
                if (sh.tool && a.lod < 3) {
                    const auto& rig = eng.anim_set_.runtime->rig();
                    const auto& mm = a.animator->model();
                    const int hl = rig[anim::Role::LeftHand], hr = rig[anim::Role::RightHand], fl = rig[anim::Role::LeftForeArm], fr = rig[anim::Role::RightForeArm];
                    if (hl >= 0 && hr >= 0 && fl >= 0 && fr >= 0 && size_t(std::max({ hl, hr, fl, fr })) < mm.size()) {
                        auto P = [&](int j) { return glm::vec3(mm[size_t(j)][3]); };
                        auto frame_y = [](glm::vec3 o, glm::vec3 y) {
                            y = glm::normalize(y);
                            glm::vec3 x = glm::cross(y, glm::vec3(0.0f, 0.0f, 1.0f));
                            x = glm::dot(x, x) > 1e-6f ? glm::normalize(x) : glm::vec3(1.0f, 0.0f, 0.0f);
                            const glm::vec3 z = glm::cross(x, y);
                            return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(o, 1.0f));
                        };
                        if (sh.tool == 3) {
                            // a wand in each fist, along the forearm and on past the knuckles
                            sh.T[0] = frame_y(P(hl) + glm::normalize(P(hl) - P(fl)) * 0.07f, P(hl) - P(fl));
                            sh.T[1] = frame_y(P(hr) + glm::normalize(P(hr) - P(fr)) * 0.07f, P(hr) - P(fr));
                        } else if (sh.tool >= 4) {
                            // a torch, a hammer, a roller in the right fist: along the forearm, a hammer across it
                            const glm::vec3 f = glm::normalize(P(hr) - P(fr));
                            glm::vec3 y = f;
                            if (sh.tool == 5) { y = glm::vec3(0.0f, 1.0f, 0.0f) - f * f.y; y = glm::dot(y, y) > 0.02f ? glm::normalize(glm::normalize(y) + 0.45f * f) : f; }
                            sh.T[0] = frame_y(P(hr) + f * 0.075f, y);
                        } else {
                            // the shaft: through both hands, the upper one near its top, down to the ground
                            glm::vec3 lo = P(hl), hi = P(hr);
                            if (lo.y > hi.y) std::swap(lo, hi);
                            glm::vec3 d = hi - lo;
                            if (glm::length(d) < 0.12f) d = glm::vec3(0.0f, 1.0f, 0.25f);
                            d = glm::normalize(d);
                            // (never flatter than 50 degrees: the capture's hands mime a shaft, often side by side)
                            d = glm::normalize(glm::vec3(d.x, std::max(d.y, 1.2f * glm::length(glm::vec2(d.x, d.z))), d.z));
                            const float down = std::min((lo.y - 0.05f) / d.y, 1.45f);
                            sh.T[0] = frame_y(lo - d * std::max(down, 0.0f), d);
                        }
                        sh.tool_ok = true;
                    }
                }
            }
            // (where the rifle is drawn: the animator's frame for it - the soldiers on the run had
            //  theirs drawn at the view, level at the eye, while the hands were elsewhere)
            a.weapon_offset = a.animator->weapon_offset();
            a.fire_offset = a.animator->weapon_fire_offset();
            // THE GUN WHERE THE DRAWN BODY'S HANDS ARE (2026-12-10, agent "guns2"; the owner's tour: every guard's rifle hung in
            // front of the body, the left hand open beside it). Two causes here, besides the arms' reach (the animator):
            //   (1) a person's body is drawn at his look's own size about the feet (people_look: height / width, 0.87 - 1.05; a
            //       MetaHuman by his eye height) - the gun was drawn at the model's size 1: at chest height the hands were up to
            //       15 cm above or under their grips;
            //   (2) the gun is drawn at view_inv x weapon_offset, the view frame being the agent's own pitch (0 on patrol)
            //       while the animator made the offset for the pitch the pose was given (the upright posture's 8 degrees):
            //       the gun was turned 8 degrees about the eye away from the hands.
            // Now the offset is made from the animator's weapon frame in MODEL space, put where the drawn body has it: the point
            // between the two grips scaled with the body, the gun itself at its own size and turn.
            vibe::fn_part([&] {
            if (!a.unarmed) {
                const PersonLook L = people_look(a.person, a.dress);
                const glm::mat4 Wm = a.animator->weapon_frame();
                const anim::WeaponDef& wd = a.animator->weapon;
                const glm::vec3 mid = 0.5f * (wd.grip_r + wd.grip_l);
                const glm::vec3 pm(Wm * glm::vec4(mid, 1.0f));
                glm::mat4 Ww = r.rf.model * Wm;
                Ww[3] += glm::vec4(glm::vec3(r.rf.model * glm::vec4(pm * glm::vec3(L.width, L.height, L.width), 1.0f)) - glm::vec3(Ww * glm::vec4(mid, 1.0f)), 0.0f);
                const glm::mat4 off = glm::inverse(r.rf.view_inv) * Ww;
                a.fire_offset = off * glm::inverse(a.weapon_offset) * a.fire_offset;
                a.weapon_offset = off;
                // VIBE_LOG_NPC_HOLD=1: every second, each armed body near the eye - what the animator was given, how far up the
                // sight pose is, and how far each wrist is from where its grip asks it (the animator's own pose, model space)
                if (static const bool kLogHold = std::getenv("VIBE_LOG_NPC_HOLD") != nullptr; kLogHold && a.lod <= 1 && eng.frame_number_ % 60 == 0) {      // VIBE_LOG_NPC_HOLD=1: every second each armed NPC body near the eye - the animator's inputs, the sight pose's weight, each hand's distance from the gun's frame
                    const auto& rig = eng.anim_set_.runtime->rig();
                    const int hr = rig[anim::Role::RightHand], hl = rig[anim::Role::LeftHand];
                    const auto md = a.animator->model();
                    const glm::vec3 gr(Wm * glm::vec4(wd.grip_r, 1.0f)), gl(Wm * glm::vec4(wd.grip_l, 1.0f));
                    log::infof("[npc-hold] body %u pistol %d lod %d | held %d aiming %d sight_aim %d aim_point %d carry %.2f crouch %.2f stow %d reload %d action %d hold_hands %d | sight w %.2f grid %.2f | wrist-grip R %.3f L %.3f m | gun at (%.2f, %.2f, %.2f) model, bore (%.2f, %.2f, %.2f)",
                               a.id, int(a.pistol), int(a.lod), int(r.in.held), int(r.in.aiming), int(r.in.sight_aim), int(r.in.has_aim_point), double(r.in.carry), double(r.in.crouch + 10.0f * float(r.in.kneel)), int(r.in.stow), int(r.in.reloading), int(r.in.action_clip), int(r.in.hold_hands),
                               double(a.animator->sight_weight()), double(a.animator->aim_grid_weight()),
                               hr >= 0 && size_t(hr) < md.size() ? double(glm::distance(glm::vec3(md[size_t(hr)][3]), gr)) : -1.0, hl >= 0 && size_t(hl) < md.size() ? double(glm::distance(glm::vec3(md[size_t(hl)][3]), gl)) : -1.0,
                               double(gr.x), double(gr.y), double(gr.z), double(-Wm[2][0]), double(-Wm[2][1]), double(-Wm[2][2]));
                }
            }
            });
            // VIBE_LOG_NPC_ARMS=<metres>: somebody standing within that distance whose hands move fast
            // against the chest (over 0.6 m/s - an arm swung, a wave) says so, with what plays then: the
            // clip, the second clip, the gesture. To find what makes the arms of people who wait wave.
            // (VIBE_LOG_NPC_ANIM: the transition log - npc_anim_log.h)
            if (npc_anim_log::on() && r.person && r.view >= 0 && size_t(r.view) < eng.npc_views_.size())
                npc_anim_log::get().body(a.id, eng.npc_views_[size_t(r.view)], r.in, r.rf.model, *a.animator, life_now, r.in.dt);
            if (npc_walk_trace::bodies() && !r.skip && r.person && r.view >= 0 && size_t(r.view) < eng.npc_views_.size())
                npc_walk_trace::person(a.id, eng.npc_views_[size_t(r.view)], r.in, r.rf.model, *a.animator, life_now);
            if (npc_walk_trace::file() && !r.skip && r.person && r.view >= 0 && size_t(r.view) < eng.npc_views_.size())
                npc_walk_trace::body(a.id, eng.npc_views_[size_t(r.view)], r.in, r.rf.model, *a.animator, life_now);
            if (const float tr = talkarms::radius(); tr > 0.0f && !r.skip && a.lod <= 1 && r.in.dt > 1e-4f && !r.in.seated && glm::length(r.in.velocity) < 0.2f && glm::distance(glm::vec3(r.rf.model[3]), eng.player_.position) < tr)
                talkarms::frame(a.id, *a.animator, r.in, a.fresh_pose, eng.frame_number_, glm::vec3(r.rf.model[3]));      // VIBE_LOG_TALK_ARMS=<metres>: arm joint speeds, clip changes and gestures per minute of who stands near (people/talk_arms_log.h)
            if (const float odd_r = oddmoves::radius(); odd_r > 0.0f && !r.skip && a.lod <= 1 && !a.corpse && eng.people_ && glm::distance(glm::vec3(r.rf.model[3]), eng.current_frame_view_.eye_pos) < odd_r) {      // (people/odd_moves.h)
                static const std::array<int, oddmoves::kJoints> bone = [&] { std::array<int, oddmoves::kJoints> b{}; for (size_t k = 0; k < b.size(); ++k) b[k] = eng.sys<BodySys>().body_bone(oddmoves::names()[k]); return b; }();
                const npc::View* vv = r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? &eng.npc_views_[size_t(r.view)] : nullptr;
                const float v = glm::length(r.in.velocity);
                std::string what = r.in.action_clip >= 0 ? a.animator->set().runtime->clip(r.in.action_clip).name : v < 0.15f ? "(stand)" : v < 1.0f ? "(stroll)" : v < 2.2f ? "(walk)" : "(run)";
                if (a.animator->standing_so()) what = "stance over " + what;
                if (vv) what += " pose " + std::to_string(int(vv->pose)) + " style " + std::to_string(int(vv->style)) + " act " + std::to_string(int(vv->act));
                const bool hurried = v > 2.5f || r.in.held != anim::HeldItem::None || r.in.aiming || what.find("dance") != what.npos || what.find("party") != what.npos;
                oddmoves::person(a.id, a.pose_rows, eng.people_->rest_of(int(a.build)), bone, r.rf.model, r.in.dt, eng.frame_number_, what, hurried, r.in.seated || a.seated, [&] {
                    char s[420];
                    std::snprintf(s, sizeof s, "dt %.1f ms, %.1f m off, clip at %.2f s, v %.2f, wants %.2f, yaw %.2f, layer %d (%.2f), gesture %d (%.2f), y %.3f model %.3f, hold %d rest %d, stance %d, look id %u, calm %d, lod %d, fresh %d", double(r.in.dt * 1000.0f), double(glm::distance(glm::vec3(r.rf.model[3]), eng.current_frame_view_.eye_pos)),
                                  double(r.in.action_time), double(v), double(glm::length(r.in.desired_velocity)), vv ? double(vv->yaw) : 0.0, int(r.in.layer_clip), double(a.animator->layer_weight()), int(a.animator->gesture()), double(a.animator->gesture_weight()), vv ? double(vv->pos.y) : 0.0, double(r.rf.model[3].y), int(r.in.hold_hands), int(r.in.rest_hands), int(a.animator->standing_so()), r.in.look_id, int(r.in.life_on_clip), a.lod, int(a.fresh_pose));
                    return std::string(s);
                });
                oddmoves::report(eng.frame_number_);
            }
            if (static const float arms_r = std::getenv("VIBE_LOG_NPC_ARMS") ? float(std::atof(std::getenv("VIBE_LOG_NPC_ARMS"))) : 0.0f;
                arms_r > 0.0f && r.in.dt > 1e-4f && !r.in.seated && glm::length(r.in.velocity) < 0.2f && glm::distance(glm::vec3(r.rf.model[3]), eng.player_.position) < arms_r) {
                static std::unordered_map<uint32_t, std::pair<glm::vec3, glm::vec3>> last;
                const auto& rig = a.animator->set().runtime->rig();
                const auto M = a.animator->model();
                const int ch = rig[anim::Role::Spine2], hl = rig[anim::Role::LeftHand], hr = rig[anim::Role::RightHand];
                if (ch >= 0 && hl >= 0 && hr >= 0 && size_t(std::max({ ch, hl, hr })) < M.size()) {
                    const glm::vec3 c(M[size_t(ch)][3]), l = glm::vec3(M[size_t(hl)][3]) - c, rr = glm::vec3(M[size_t(hr)][3]) - c;
                    auto it = last.find(a.id);
                    if (a.fresh_pose) it = last.end();          // (a body just given to this person: no step from the last time it was seen)
                    if (it != last.end()) {
                        const float sl = glm::distance(l, it->second.first) / r.in.dt, sr = glm::distance(rr, it->second.second) / r.in.dt;
                        if (std::max(sl, sr) > 0.6f)
                            log::infof("[npc-arms] body %u: hands %.2f / %.2f m/s, %s at %.2f s, layer clip %d (w %.2f), gesture %d (w %.2f), fidgets %.2f",
                                       a.id, double(sl), double(sr), r.in.action_clip >= 0 ? a.animator->set().runtime->clip(r.in.action_clip).name.c_str() : "the motion-matched stand",
                                       double(r.in.action_time), int(r.in.layer_clip), double(a.animator->layer_weight()), int(a.animator->gesture()), double(a.animator->gesture_weight()), double(r.in.fidgets));
                    }
                    last[a.id] = { l, rr };
                }
            }
            // VIBE_LOG_NPC_ODD=<n>: every n frames, each standing body whose arms are held out (a wrist at
            // shoulder height, 40 cm or more out from it, both sides: a T) or whose trunk is bent more than
            // 35 degrees from upright says who and what plays (2026-12-01: at the bus stop a man with his
            // arms straight out, people bent over the bench).
            vibe::fn_part([&] {
            if (static const int lodd = std::getenv("VIBE_LOG_NPC_ODD") ? std::max(1, std::atoi(std::getenv("VIBE_LOG_NPC_ODD"))) : 0; lodd > 0 && eng.frame_number_ % uint64_t(lodd) == 0 && !a.seated) {
                const auto& rig = a.animator->set().runtime->rig();
                const auto M = a.animator->model();
                const int j[6] = { rig[anim::Role::LeftArm], rig[anim::Role::RightArm], rig[anim::Role::LeftHand], rig[anim::Role::RightHand], rig[anim::Role::Hips], rig[anim::Role::Neck] };
                bool ok = true; for (int q : j) ok = ok && q >= 0 && size_t(q) < M.size();
                if (ok) {
                    auto P = [&](int q) { return glm::vec3(M[size_t(q)][3]); };
                    bool out = true;
                    for (int s = 0; s < 2; ++s) { const glm::vec3 d = P(j[2 + s]) - P(j[s]); out = out && d.y > -0.32f && glm::length(glm::vec2(d.x, d.z)) > 0.36f; }
                    const glm::vec3 tr = P(j[5]) - P(j[4]);
                    const float bend = glm::degrees(std::acos(glm::clamp(tr.y / std::max(glm::length(tr), 1e-4f), -1.0f, 1.0f)));
                    if (out || bend > 35.0f) {
                        const int ag = int(a.id) - 1;
                        const npc::View* vv = (ag >= 0 && size_t(ag) < eng.npc_views_.size()) ? &eng.npc_views_[size_t(ag)] : nullptr;
                        const auto& rtx = *a.animator->set().runtime;
                        log::infof("[npc-odd] body %u (pose %d style %d act %d speed %.2f lod %d seated %d loop-seat %d): %s%s, trunk %.0f deg; plays %s at %.2f s%s, layer %s (w %.2f), gesture %d (w %.2f), warp %d",
                                   a.id, vv ? int(vv->pose) : -1, vv ? int(vv->style) : -1, vv ? int(vv->act) : -1, vv ? double(vv->speed) : 0.0, int(r.in.lod), int(r.in.seated), int(a.seated),
                                   out ? "ARMS OUT" : "", bend > 35.0f ? (out ? ", BENT" : "BENT") : "", double(bend),
                                   r.in.action_clip >= 0 ? rtx.clip(r.in.action_clip).name.c_str() : "the motion-matched stand/walk", double(r.in.action_time), r.in.action_mirror ? " mirrored" : "",
                                   r.in.layer_clip >= 0 ? rtx.clip(r.in.layer_clip).name.c_str() : "none", double(a.animator->layer_weight()), int(a.animator->gesture()), double(a.animator->gesture_weight()), int(r.in.action_warp));
                        log::infof("[npc-odd]   body %u: the animator is in %s, its clip %s at %.2f s, wrists L %.2f %.2f R %.2f %.2f (down, out from the shoulder) at (%.1f, %.1f, %.1f); view at (%.1f, %.1f, %.1f) hidden %d car %d seat %d", a.id, a.animator->debug().mode,
                                   a.animator->debug().clip >= 0 ? rtx.clip(a.animator->debug().clip).name.c_str() : "none", double(a.animator->debug().clip_time),
                                   double(P(j[0]).y - P(j[2]).y), double(glm::length(glm::vec2(P(j[2]).x - P(j[0]).x, P(j[2]).z - P(j[0]).z))), double(P(j[1]).y - P(j[3]).y), double(glm::length(glm::vec2(P(j[3]).x - P(j[1]).x, P(j[3]).z - P(j[1]).z))), r.rf.model[3].x, r.rf.model[3].y, r.rf.model[3].z, vv ? vv->pos.x : 0.0f, vv ? vv->pos.y : 0.0f, vv ? vv->pos.z : 0.0f, vv ? int(vv->hidden) : -1, vv ? int(vv->car) : -1, vv ? int(vv->seat) : -1);
                    }
                }
            }
            });
            // VIBE_LOG_BAR_HANDS=<n>: every n frames, the beach bar's bartender (style 12): where the feet, the hips and the
            // wrists are in the world, the hips' and wrists' reach in front of the feet, what plays (her hands against the counter)
            if (static const int lbh = std::getenv("VIBE_LOG_BAR_HANDS") ? std::max(1, std::atoi(std::getenv("VIBE_LOG_BAR_HANDS"))) : 0;
                lbh > 0 && eng.frame_number_ % uint64_t(lbh) == 0 && r.view >= 0 && size_t(r.view) < eng.npc_views_.size() &&
                (eng.npc_views_[size_t(r.view)].style == 12 || solstice::ours(eng.npc_views_[size_t(r.view)]))) {
                const auto& rig = a.animator->set().runtime->rig();
                const auto M = a.animator->model();
                const int j[5] = { rig[anim::Role::Hips], rig[anim::Role::LeftHand], rig[anim::Role::RightHand], rig[anim::Role::LeftFoot], rig[anim::Role::RightFoot] };
                bool ok = true; for (int q : j) ok = ok && q >= 0 && size_t(q) < M.size();
                if (ok) {
                    auto W = [&](int q) { return glm::vec3(r.rf.model * M[size_t(q)][3]); };
                    const glm::vec3 o(r.rf.model[3]), f = glm::normalize(-glm::vec3(r.rf.model[2]));
                    auto fw = [&](const glm::vec3& p) { return double(glm::dot(p - o, f)); };
                    const auto& rtx = *a.animator->set().runtime;
                    log::infof("[bar-hands] body %u at (%.2f %.2f %.2f) fwd (%.2f %.2f): %s at %.2f s; hips %.2f up %.2f fwd; wrist L %.2f up %.2f fwd, R %.2f up %.2f fwd; feet %.2f / %.2f fwd",
                               a.id, double(o.x), double(o.y), double(o.z), double(f.x), double(f.z),
                               r.in.action_clip >= 0 ? rtx.clip(r.in.action_clip).name.c_str() : "the plain stand", double(r.in.action_time),
                               double(W(j[0]).y - o.y), fw(W(j[0])), double(W(j[1]).y - o.y), fw(W(j[1])), double(W(j[2]).y - o.y), fw(W(j[2])), fw(W(j[3])), fw(W(j[4])));
                    // (2026-12-10, agent "left": the line above is the ANIMATOR's pose - the clip on the canonical skeleton, before
                    //  her own body's fit and the limb guard. What is DRAWN - her own joints after build_fit, the limb guard and the
                    //  joint limits, as body_push_pose left them - and the counter's top as the guard has it)
                    static const int kH[2] = { eng.sys<BodySys>().body_bone("LeftHand"), eng.sys<BodySys>().body_bone("RightHand") };
                    if (kH[0] >= 0 && kH[1] >= 0 && size_t(std::max(kH[0], kH[1])) < eng.body_Pb_.size() && a.palette >= 0) {
                        const PersonLook L = people_look(a.person, a.dress);
                        const glm::mat4 D = r.rf.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
                        auto Wd = [&](int s) { return glm::vec3(D * glm::vec4(eng.body_Pb_[size_t(kH[s])], 1.0f)); };
                        const auto& guest=eng.npc_views_[size_t(r.view)];
                        if (solstice::ours(guest)) {
                            const auto grip=glm::vec3(D*glm::vec4(r.in.hold_grip[1],1));
                            const int elbow=rig[anim::Role::RightForeArm], head=rig[anim::Role::Head];
                            if (elbow>=0 && head>=0) {
                                const auto rim=glm::vec3(D*g_carry_shown[size_t(&a - eng.npc_bodies_.data())].M*glm::vec4(0,.061f,.038f,1));
                                log::infof("[sip] body %u elbow %.3f head %.3f front %.3f rim %.3f front %.3f",
                                           a.id,W(elbow).y,W(head).y,fw(W(head)),rim.y,fw(rim));
                            }
                            log::infof("[solstice] style %d grip %.3f %.3f %.3f wrist %.3f %.3f %.3f",
                                int(guest.style),grip.x,grip.y,grip.z,Wd(1).x,Wd(1).y,Wd(1).z);
                        }
                        const npc::View* vv = r.view >= 0 && size_t(r.view) < eng.npc_views_.size() ? &eng.npc_views_[size_t(r.view)] : nullptr;
                        float top = -1.0f;
                        for (int i = 0; i < r.lw.n; ++i) if (r.lw.touch[i] & anim::limb::kTop) top = vv ? vv->aim.y - o.y : -1.0f;
                        log::infof("[bar-hands]   drawn wrists L %.3f up %.2f fwd, R %.3f up %.2f fwd; the counter's top %.3f up (%s; guard weight %.2f)",
                                   double(Wd(0).y - o.y), fw(Wd(0)), double(Wd(1).y - o.y), fw(Wd(1)), double(top), top > 0.0f ? "a guard shape" : "no guard shape", double(r.lw.weight));
                    }
                }
            }
            // (VIBE_LOG_NPC: at the bar, where the clip had the wrists against the counter - in front of its edge, over its top - and how much the rest layer moved them)
            if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg && eng.frame_number_ % 300 == 0 && r.in.rest_hands) {
                const glm::vec3 wl = a.animator->rest_wrist_before(0), wr = a.animator->rest_wrist_before(1);
                log::infof("[npc]   at the bar: body %u, the clip's wrists L %.2f m past the edge %.2f m over the top, R %.2f / %.2f; put on the counter %.2f / %.2f",
                           a.id, double(-wl.z - r.in.rest_edge), double(wl.y - r.in.rest_top), double(-wr.z - r.in.rest_edge), double(wr.y - r.in.rest_top),
                           double(a.animator->rest_weight(0)), double(a.animator->rest_weight(1)));
            }
        });
        }
        a.prev_model = a.fresh_pose ? r.rf.model : a.model;
        a.fresh_pose = false;
        a.model = r.rf.model;
        if (a.die) { vibe::fn_part([&] {
            // Shot (npc_bolt_hits): this pose goes to the physics as a body that falls, pushed by
            // the shot; the NPC engine has that person leave its world (the authority's; a copy
            // of it keeps the person out of sight until it has followed: npc_gone_).
            a.die = false;
            if (r.person && hotel_cast::member(r.view)) solstice::room().cast.at(r.view).fall();
            if (r.person && eng.medic_ && r.view >= npc::kMaxViews && size_t(r.view) < eng.npc_views_.size())
                eng.medic_->fall(eng.medic_->slot(eng.npc_views_[r.view]));
            if (r.view >= 0 && r.view < npc::kMaxViews && r.person) {
                eng.npc_injury_[r.view] = {};
                if (eng.npc_) eng.npc_->injury_pace(r.view,0.f);
            }
            if (a.lod >= 3) { r.in.lod = 2; r.in.dt = 0.0f; eng.sys<BodySys>().pose_character(*a.animator, r.in, nullptr); }
            const glm::mat4 vi(glm::vec4(std::cos(a.dying_st.yaw), 0.0f, std::sin(a.dying_st.yaw), 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f),
                               glm::vec4(-std::sin(a.dying_st.yaw), 0.0f, std::cos(a.dying_st.yaw), 0.0f), glm::vec4(r.rf.eye, 1.0f));
            const bool recoverable = a.hit_kind==1 && a.hit_lives && r.person && !r.in.seated &&
                r.view>=0 && r.view<npc::kMaxViews && a.id==unsigned(r.view+1);
            if (eng.npc_ && a.id >= 1 && a.id <= uint32_t(npc::kMaxViews)) { if (eng.npc_->replica()) eng.npc_gone_[a.id - 1] = 3.0f;
                // (2026-12-04: a world that will not let him go must not have him drawn again in the same seat at once -
                //  a body more with every shot, "a car parked with dozens of people inside"; said, so the cause is found)
                else if (!recoverable && !eng.npc_->kill(int(a.id) - 1)) { eng.npc_gone_[a.id - 1] = 20.0f; log::warnf("[npc] person %d fell but the NPC world keeps him: out of sight for 20 s", int(a.id) - 1); } }
            // (the driver of a car that has nobody of the NPC world at its wheel: the car's to lose)
            if (eng.npc_ && !r.person && a.id >= hotel_cast::driverBase && a.id < hotel_cast::driverBase + uint32_t(npc::kMaxViews)) {
                const int driver=int(a.id-hotel_cast::driverBase);
                if (eng.npc_->replica()) eng.npc_nodriver_[driver]=3.f;
                else if (!eng.npc_->kill(driver)) eng.npc_nodriver_[driver]=20.f;
            }
            // The traced joint wins over height. A hand over the stomach is
            // a hand hit, even on a shorter character or a crouched runner.
            const glm::vec3 fwd(std::sin(a.dying_st.yaw), 0.0f, -std::cos(a.dying_st.yaw));
            const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
            const glm::vec3 origin(r.rf.model[3]);
            const float lateral = glm::dot(a.hit_pos - origin, right);        // + the body's right side
            const auto site = a.shot_site.zone == bodyhit::Zone::None ?
                bodyhit::estimate(a.hit_pos.y-origin.y,lateral) : a.shot_site;
            const auto* view = size_t(r.view)<eng.npc_views_.size() ? &eng.npc_views_[r.view] : nullptr;
            const bool in_car = !r.person || (view && view->hidden && view->car<eng.npc_views_.size());
            const bool seated = r.in.seated || r.in.action_warp_full || (view && view->pose==npc::Pose::Sit);
            const float speed = glm::length(glm::vec2(r.in.velocity.x,r.in.velocity.z));
            const int take_id = anim::reaction::choose(site,lateral,glm::dot(a.hit_dir,fwd),
                speed,seated,r.in.injury.low>.1f,a.id);
            const auto& take = anim::reaction::takes[take_id];
            const auto pick = shot_source(take.base);
            static const bool no_death_clips = std::getenv("VIBE_NO_DEATH_CLIPS") != nullptr;
            // Preserve the cabin and moving-seat constraints. Overflow goes
            // straight to physics instead of silently dropping a ninth body.
            if (in_car || (r.in.action_warp && !r.in.action_warp_full) ||
                no_death_clips || a.hit_kind!=0 || a.loss.any() || a.head_broken() ||      // (a limb or the head is gone: nothing left to act, game/gore.h)
                eng.npc_dying_.size()>=8) {
                // (shot in a car that drives: the body goes on at the car's speed - npc_hit put it in dying_st)
                // (not in one: what he moves at on his own - a warp's velocity is not the body's: npc/hit_physics.h shot_start_velocity)
                const glm::vec3 vel = r.in.seated ? glm::vec3(a.dying_st.vx, 0.0f, a.dying_st.vz) : a.hit_kind != 0 ? r.in.velocity : hit::shot_start_velocity(r.in.velocity, false);
                CorpseBlow bl; bl.agent = recoverable ? r.view : -1; bl.kind = a.hit_kind; bl.vel = a.hit_vel; bl.edge = a.hit_edge; bl.walk = glm::length(glm::vec2(vel.x, vel.z));
                bl.fate = a.hit_kind == 1 ? (a.hit_lives ? 1 : 0) : a.hit_kind == 2 ? 0 : -1;
                anim::impact::Parts now, motion;
                const glm::vec3* carried=nullptr;
                if (r.stride>=0 && anim::impact::sample(art.rig(),a.animator->model(),glm::mat3(r.rf.model),now)) {
                    motion=anim::impact::carry(strides[r.stride],now,r.in.dt,vel);
                    carried=motion.data();
                }
                eng.sys<InjurySys>().corpse_spawn(r.rf.model, vi, vel, a.hit_pos, a.hit_dir, std::max(a.hit_power, 0.6f), carried, &a, &bl);
                a.hit_kind = 0; a.hit_lives = false;
                a.loss = {}; a.head_damage = {};
                a.id = 0; a.present = false; a.drawn = false; a.palette = -1;
                return;
            }
            NpcDying d;
            d.in = r.in; d.model = r.rf.model; d.view_inv = vi;
            d.in.fall_take = take_id;
            d.in.fall_side = site.limb() ? float(site.side()) :
                (std::abs(lateral)>.035f ? lateral : -glm::dot(a.hit_dir,right)) < 0.f ? -1.f : 1.f;
            d.clip = take.base == anim::reaction::Base::Live ? -1 : eng.anim_set_.runtime->find_clip(pick.name);
            d.hand = anim::reaction::duration(take,a.id);
            // (most of them with a whole motion of their own: anim/hit_takes.h)
            const auto own = anim::hits::fall(take_id, site, d.in.fall_side, speed, a.id);
            const int own_clip = own.take ? eng.anim_set_.runtime->find_clip(own.take->clip) : -1;
            if (own_clip >= 0) { d.clip = own_clip; d.in.fall_take = anim::reaction::count + int(own.take - anim::hits::falls); d.mirror = own.mirror; d.hand = eng.anim_set_.runtime->clip(own_clip).duration; }
            d.running = take_id/3==int(anim::reaction::Group::Run);
            if (d.running && eng.physics_) {
                const glm::vec3 direction = glm::vec3(r.in.velocity.x,0,r.in.velocity.z)/speed;
                const auto wall = eng.physics_->raycast_static(origin+glm::vec3(0,.88f,0),direction,speed*d.hand+.32f);
                if (wall.hit) d.hand = std::clamp((wall.distance-.32f)/speed,.05f,d.hand);
            }
            {   // the bullet's own push where it struck, on top of the reaction (CharacterAnimator::impact_layer)
                const glm::mat4 inv = glm::inverse(r.rf.model);
                d.in.impact_seq = r.in.impact_seq + 1u;
                d.in.impact_site = site;
                d.in.impact_point = glm::vec3(inv * glm::vec4(a.hit_pos, 1.0f));
                d.in.impact_dir = glm::mat3(inv) * a.hit_dir;
                d.in.impact_power = std::max(a.hit_power, 1.0f);
                d.in.impact_limp = true;
            }
            d.hit_pos = a.hit_pos; d.hit_dir = a.hit_dir;
            d.model0 = r.rf.model;
            vibe::fn_part([&] {
            {
                // WHICH WAY IT GOES DOWN. The take's own travel to the
                // hand-over (or, if it hardly moves, what its prompt asked for), in the world;
                // played left for right when the shot's side is the other one; then the body is
                // turned, over the first third of a second, by up to 35 degrees so that it goes
                // down the way the shot pushed it.
                const anim::Transform rm = d.clip>=0 && a.animator ? a.animator->action_root(d.clip,own_clip>=0 ? d.hand : take.end) : anim::Transform{};
                glm::vec3 trav(rm.t.x, 0.0f, rm.t.z);
                float yaw = glm::cross(glm::vec3(0.0f, 0.0f, -1.0f), rm.r * glm::vec3(0.0f, 0.0f, -1.0f)).y;
                if (glm::length(trav) < .25f) trav = pick.travel;
                if (pick.fit==kFitSpin && std::abs(yaw)<.2f) yaw=1.f;
                const glm::mat3 M(r.rf.model);
                auto world_of = [&](glm::vec3 m, bool mir) { if (mir) m.x = -m.x; glm::vec3 w = M * m; w.y = 0.0f; return w; };
                glm::vec3 s(a.hit_dir.x, 0.0f, a.hit_dir.z);
                s = glm::length(s) > 1e-3f ? glm::normalize(s) : -fwd;
                glm::vec3 want = s;
                if (own_clip >= 0) {      // (down along the shot or against it, whichever its travel is nearer; its side is known)
                    const glm::vec3 w = world_of(trav, d.mirror);
                    if (glm::dot(w, s) < 0.0f) want = -s;
                } else switch (pick.fit) {
                case kFitLegSide:
                case kFitSideHit: d.mirror = (glm::dot(world_of(trav, false), right) > 0.0f) != (d.in.fall_side > 0.f); break;
                case kFitSpin: {
                    // (the struck shoulder is driven back: a turn about the up axis of r x s; + = to the left)
                    const float torque = glm::cross(right * d.in.fall_side, s).y;
                    d.mirror = (yaw > 0.0f) != (torque > 0.0f);
                    break;
                }
                case kFitTowardShooter: want = -s; [[fallthrough]];
                case kFitPush: {
                    const float keep = glm::dot(world_of(trav, false), want), flip = glm::dot(world_of(trav, true), want);
                    d.mirror = std::abs(trav.x) > 0.15f && flip > keep + 0.05f;
                    break;
                }
                default: break;
                }
                if ((own_clip >= 0 ? !own.take->side : pick.fit == kFitPush || pick.fit == kFitTowardShooter) && glm::length(trav) > 0.05f) {
                    const glm::vec3 tw = glm::normalize(world_of(trav, d.mirror));
                    const float ang = std::atan2(glm::cross(tw, want).y, glm::dot(tw, want));     // + = about +y
                    d.turn = glm::clamp(ang, -0.61f, 0.61f);
                }
                // (a wall or a counter in the way of a fall that travels: the physics has the body before it gets there)
                if (own_clip >= 0 && eng.physics_) {
                    glm::vec3 w = glm::mat3(glm::rotate(glm::mat4(1.0f), d.turn, glm::vec3(0.0f, 1.0f, 0.0f))) * world_of(glm::vec3(rm.t.x, 0.0f, rm.t.z), d.mirror);
                    if (const float L = glm::length(w); L > 0.1f)
                        if (const auto wall = eng.physics_->raycast_static(origin + glm::vec3(0.0f, 0.7f, 0.0f), w / L, L + 0.35f); wall.hit)
                            for (d.release = 0.1f; d.release < d.hand; d.release += 0.05f) {
                                const glm::vec3 t = a.animator->action_root(d.clip, d.release).t;
                                if (glm::length(glm::vec2(t.x, t.z)) > wall.distance - 0.35f) break;
                            }
                }
                log::infof("[npc] person %u goes down: %s, %s (zone %d, %.2f s)%s, struck %.2f m up, %.2f m %s of the middle; turned %.0f deg", a.id - 1, own_clip >= 0 ? own.take->clip : pick.name, own_clip >= 0 ? "its own motion" : take.name,int(site.zone),double(d.hand),
                           d.mirror ? " (left for right)" : "", double(a.hit_pos.y - origin.y), double(std::abs(lateral)), lateral > 0.0f ? "right" : "left", double(glm::degrees(d.turn)));
            }
            });
            a.view_inv = r.rf.view_inv; a.eye = r.rf.eye; a.drawn = a.lod < 3 && a.palette >= 0;
            d.av = std::move(a);
            a = MpAvatar{};
            d.av.id = 5000u + d.av.id;
            eng.npc_dying_.push_back(std::move(d));
        }); continue; }
        a.view_inv = r.rf.view_inv;
        a.eye = r.rf.eye;
        a.mesh_lod = eng.sys<BodySys>().body_mesh_lod(r.rf.eye, a.mesh_lod);
        a.drawn = a.lod < 3 && a.palette >= 0;
    }
}

// AN NPC'S MUZZLE (2026-12-10, agent "cops"; vk_engine.h npc_muzzle): the gun draw_npc_bodies draws for that body - the MR-7
// at its view frame times the animator's weapon offset (recoil included) - and its muzzle (props.cpp rifle_muzzle_), as
// engine/held_muzzle.h. A body of the NPC world is the view index + 1 (`a.id`, as wanted_world.cpp finds it).
bool NpcsSys::npc_muzzle(uint32_t agent_index, glm::vec3& pos, glm::vec3& dir) const {
    for (const MpAvatar& a : eng.npc_bodies_) {
        if (a.id != agent_index + 1u) continue;
        if (!a.present || !a.drawn || a.unarmed || a.corpse || !a.animator) return false;
        held::muzzle_world(a.view_inv, a.weapon_offset, a.pistol ? eng.pistol_muzzle_ : eng.held_muzzle(true), pos, dir);
        return true;
    }
    return false;
}

void NpcsSys::draw_npc_bodies(
VkCommandBuffer cmd, const glm::mat4& vp) {
    // (an armed body holds the rifle and shows its own shots - wanted_world.cpp - not the local player's weapon and flash)
    const float sv_recoil = eng.recoil_timer_, sv_muzzle = eng.muzzle_flash_timer_; const int sv_weapon = eng.weapon_; const bool sv_flash = eng.flashlight_on_;
    for (MpAvatar& a : eng.npc_bodies_) {
        if (!a.id || !a.drawn) continue;
        eng.recoil_timer_ = a.recoil_t; eng.muzzle_flash_timer_ = a.muzzle_t; eng.weapon_ = 2; eng.flashlight_on_ = false;
        eng.mp_->draw = &a;
        eng.sys<PropsSys>().draw_viewmodel(cmd, vp, a.view_inv);       // (the body alone: `unarmed`)
        eng.mp_->draw = nullptr;
    }
    eng.recoil_timer_ = sv_recoil; eng.muzzle_flash_timer_ = sv_muzzle; eng.weapon_ = sv_weapon; eng.flashlight_on_ = sv_flash;
    for (NpcDying& d : eng.npc_dying_) {
        if (!d.av.drawn) continue;
        d.av.unarmed = true;
        eng.mp_->draw = &d.av;
        eng.sys<PropsSys>().draw_viewmodel(cmd, vp, d.av.view_inv);
        eng.mp_->draw = nullptr;
    }
    // WHAT THEY CARRY (carry::): in the hands of the shown bodies, and what lies where somebody set
    // it down - a cup on a table, a toolbox beside a tank. The world pipeline, plain colours.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.world_pipeline());
    auto draw_parts = [&](carry::Thing t, const glm::mat4& W) {
        vibe::fn_part([&] {
        for (int i = 0; i < t.n; ++i) {
            const carry::Piece& p = t.p[i];
            const Mesh& m = p.mesh == 2 ? eng.flash_mesh_[6] : p.mesh == 0 ? eng.cube_mesh_ : eng.cylinder_mesh_;
            if (!m.index_count) continue;
            const glm::mat4 M = W * glm::translate(glm::mat4(1.0f), p.at) * glm::scale(glm::mat4(1.0f), p.size);
            VkDeviceSize off = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertex_buffer, &off);
            vkCmdBindIndexBuffer(cmd, m.index_buffer, 0, VK_INDEX_TYPE_UINT32);
            PushConstants pc{};
            pc.mvp = vp * M;
            pc.model = M;
            pc.prev_mvp = eng.prev_view_proj_valid_ ? eng.prev_view_proj_ * M : pc.mvp;
            pc.color = glm::vec4(p.color * (1.0f + 2.5f * p.glow), 1.0f);
            pc.emissive = glm::vec4(0.0f);
            pc.tex_params = glm::vec4(-1.0f, -1.0f, 1.0f, -1.0f);
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
            vkCmdDrawIndexed(cmd, m.index_count, 1, 0, 0, 0);
        }
        });
    };
    if (globe::current().home) eng.sys<SharksSys>().draw_wildlife(cmd, vp);
    if (globe::current().home)
        street_cat_renderer.draw(cmd,eng.device_,eng.pipeline_layout_,eng.allocator_,eng.frame_number_,vp,
            eng.prev_view_proj_valid_ ? eng.prev_view_proj_ : vp,eng.player_.eye_position(),street_colony);
    const auto draw_phone = [&](const glm::mat4& W, uint32_t who, int shows) {      // (shows: 0 nothing - at the ear -, 1 what he reads, 2 the picture he takes)
             // (people/phone_prop.h: one mesh, a range for each of what it is made of)
        if (!eng.people_) return; const phone::Model& P = phone::model(); Mesh& m = eng.people_->phone;
        if (!m.index_count) m = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, P.v.data(), uint32_t(P.v.size()), P.i.data(), uint32_t(P.i.size()));
        if (!m.index_count) return;
        VkDeviceSize off = 0; vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertex_buffer, &off); vkCmdBindIndexBuffer(cmd, m.index_buffer, 0, VK_INDEX_TYPE_UINT32);
        PushConstants pc{}; pc.mvp = vp * W; pc.model = W; pc.prev_mvp = eng.prev_view_proj_valid_ ? eng.prev_view_proj_ * W : pc.mvp; pc.tex_params = glm::vec4(-1.0f, -1.0f, 1.0f, -1.0f);
        const auto part = [&](phone::Model::Part p, glm::vec3 color, bool lit) {
            pc.color = glm::vec4(color, 1.0f); pc.emissive = glm::vec4(0.0f, 0.0f, 0.0f, lit ? 1.0f : 0.0f);
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); vkCmdDrawIndexed(cmd, p.count, 1, p.first, 0, 0);
        };
        part(P.shell, phone::shell_of(who), false);
        if (glm::dot(glm::vec3(W[2]), eng.current_frame_view_.eye_pos - glm::vec3(W[3])) > 0.0f) { part(P.glass, glm::vec3(0.012f), false); if (shows == 1) { part(P.page, phone::page_of(who), true); part(P.marks, phone::marks_of(who), true); } else if (shows == 2) { part(P.page, glm::vec3(0.30f, 0.44f, 0.62f), true); part(P.land, glm::vec3(0.10f, 0.16f, 0.07f), true); part(P.shutter, glm::vec3(0.72f), true); } }      // (its front, or its back)
        else part(P.lenses, glm::vec3(0.010f, 0.011f, 0.014f), false);
    };
    auto draw_thing = [&](uint8_t item, const glm::mat4& W, uint32_t who = 0) { if (item == uint8_t(npc::Item::Phone) || item == carry::kPhoneAtEar || item == carry::kPhoneCamera) draw_phone(W, who, item == carry::kPhoneAtEar ? 0 : item == carry::kPhoneCamera ? 2 : 1); else draw_parts(carry::thing(item),W); };
    vibe::fn_part([&] {
    for (size_t b = 0; b < eng.npc_bodies_.size() && b < size_t(kNpcBodies); ++b) {
        const MpAvatar& a = eng.npc_bodies_[b];
        const carry::Shown& sh = g_carry_shown[b];
        if (!a.id || !a.drawn || !sh.item || sh.id != a.id) continue;
        glm::mat4 build(1.0f);
        if (a.person && eng.people_ && eng.people_->ok) {
            const PersonLook L = people_look(a.person, a.dress);
            build = glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
        }
        if (sh.item!=uint8_t(npc::Item::Leash)) {
            draw_thing(sh.item,a.model * build * sh.M, uint32_t(a.id));
            continue;
        }
        // The lead, from the hand to the collar of the dog (people/dogs.h, drawn with the wild animals): it hangs as deep as it has length to spare.
        glm::vec3 end; if (!eng.sys<SharksSys>().dog_collar(a.id,end)) continue;
        const glm::vec3 grip(a.model*build*glm::vec4(glm::vec3(sh.M[3]),1.f));
        const float slack=std::max(0.f,dogs::kLead-glm::distance(grip,end)), sag=.42f*std::sqrt(slack*std::max(glm::distance(grip,end),.3f));
        glm::vec3 from=grip;
        for (int i=1; i<=7; ++i) {
            const float u=float(i)/7.f; const glm::vec3 to=glm::mix(grip,end,u)-glm::vec3(0,sag*4.f*u*(1.f-u),0), delta=to-from;
            const carry::Piece piece{1,glm::vec3(0),{.0055f,.5f*glm::length(delta)+.002f,.0055f},glm::vec3(.10f,.035f,.025f),0};
            draw_parts({&piece,1},glm::translate(glm::mat4(1.f),(from+to)*.5f)*glm::mat4_cast(glm::quat(glm::vec3(0,1,0),glm::normalize(delta))));
            from=to;
        }
    }
    });
    // THE DJ'S HEADPHONES (people/party_play.h kDj): on the Head joint's pose rows - a cup on each ear and the band over the crown.
    vibe::fn_part([&] {
        static const int kHead = eng.sys<BodySys>().body_bone("Head"), kEyeL = eng.sys<BodySys>().body_bone("LeftEye"), kEyeR = eng.sys<BodySys>().body_bone("RightEye");
        vibe::fn_part([&] {
        for (size_t b = 0; b < eng.npc_bodies_.size() && b < size_t(kNpcBodies) && kHead >= 0 && kEyeL >= 0 && kEyeR >= 0 && g_dj_id; ++b) {
            const MpAvatar& a = eng.npc_bodies_[b];
            if (!a.id || a.id != g_dj_id || !a.drawn || a.corpse || a.lod > 1 || a.pose_rows.size() < eng.body_bones_.size() * 3 || !eng.people_ || !eng.people_->ok) continue;
            const PersonLook L = people_look(a.person, a.dress);
            const glm::mat4 M = a.model * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
            const bool built = a.build > 0 && a.build < kPeopleBuilds && eng.people_->build_joints[a.build].size() > size_t(std::max(kHead, std::max(kEyeL, kEyeR)));
            const auto rest = [&](int j) { return built ? eng.people_->build_joints[a.build][size_t(j)] : eng.body_bones_[size_t(j)].head; };
            const glm::vec4* r = &a.pose_rows[size_t(kHead) * 3];
            const glm::mat4 H = M * glm::transpose(glm::mat4(r[0], r[1], r[2], glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)));
            // VIBE_LOG_PARTY=1: how far each drawn index fingertip (its last joint: some 2 cm short of the tip) is from what it should be on, twice a second
            static const bool kLog = std::getenv("VIBE_LOG_PARTY") != nullptr; static float next = 0.0f;
            if (kLog && std::abs(eng.anim_time_ - next) > 0.5f) {
                next = eng.anim_time_; static const int kTip[2] = { eng.sys<BodySys>().body_bone("LeftHandIndex3"), eng.sys<BodySys>().body_bone("RightHandIndex3") }; const party::dj::Now d = eng.sys<PartySys>().party_dj_now(); float off[2]{ -1.0f, -1.0f }; glm::vec3 at[2]{};
                const glm::mat4 desk = glm::inverse(g_dj_desk); { const glm::vec3 b = glm::vec3(desk * a.model[3]); log::infof("[dj] body at %.3f %.3f %.3f, scale %.3f, look %.3f %.3f, build %d", b.x, b.y, b.z, glm::length(glm::vec3(a.model[1])), L.width, L.height, int(a.build)); }
                for (int h = 0; h < 2; ++h) if (kTip[h] >= 0) {
                    const glm::vec4* q = &a.pose_rows[size_t(kTip[h]) * 3]; const glm::mat4 J = desk * M * glm::transpose(glm::mat4(q[0], q[1], q[2], glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)));
                    at[h] = glm::vec3(J * glm::vec4(rest(kTip[h]), 1.0f)); off[h] = glm::distance(at[h], d.hand[h].grip);
                }
                log::infof("[dj] left job %d %.3f m off (%.2f %.2f %.2f for %.2f %.2f %.2f), right job %d %.3f m off (%.2f %.2f %.2f for %.2f %.2f %.2f)", d.job[0], off[0], at[0].x, at[0].y, at[0].z, d.hand[0].grip.x, d.hand[0].grip.y, d.hand[0].grip.z,
                           d.job[1], off[1], at[1].x, at[1].y, at[1].z, d.hand[1].grip.x, d.hand[1].grip.y, d.hand[1].grip.z);
            }
            const glm::vec3 eyes = 0.5f * (rest(kEyeL) + rest(kEyeR)), mid = eyes + glm::vec3(0.0f, -0.012f, 0.092f);      // (between the ears: behind and a little under the eyes; -z is ahead)
            const glm::vec3 black(0.018f), metal(0.42f, 0.43f, 0.45f); constexpr float R = 0.098f, top = 0.128f;
            std::array<carry::Piece, 40> pc{}; int n = 0;
            for (float s : { -1.0f, 1.0f }) {
                const auto lying = [&](float off, float rad, float thick, glm::vec3 col) {      // (a disc on the ear: the cylinder's axis turned to x)
                    const carry::Piece p{ 1, glm::vec3(0.0f), glm::vec3(rad, thick, rad), col, 0 };
                    draw_parts({ &p, 1 }, H * glm::translate(glm::mat4(1.0f), mid + glm::vec3(s * off, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), 1.5707963f, glm::vec3(0.0f, 0.0f, 1.0f)));
                };
                lying(0.081f, 0.040f, 0.010f, black); lying(0.094f, 0.036f, 0.008f, black); lying(0.103f, 0.028f, 0.003f, metal);
            }
            for (int i = 0; i <= 22; ++i) {      // (the band, in short pieces round the crown)
                const float t = 3.14159265f * (0.02f + 0.96f * float(i) / 22.0f);
                pc[size_t(n++)] = carry::Piece{ 0, mid + glm::vec3(R * std::cos(t), 0.020f + top * std::sin(t), 0.004f), glm::vec3(0.019f, 0.012f, 0.026f), black, 0 };
            }
            draw_parts({ pc.data(), n }, H);
        }
        });
    });
    // THE HOLSTERS (g_holster): a black holster on the right hip of every officer, the pistol's grip and slide standing out
    // of it while it is not in his hands. Carried by the pelvis (the Hips joint's pose rows), so it sits on the belt whatever
    // the legs do; three or five boxes, the near levels of detail only.
    vibe::fn_part([&] {
    {
        static const int kHips = eng.sys<BodySys>().body_bone("Hips"), kLeg = eng.sys<BodySys>().body_bone("RightUpLeg");
        vibe::fn_part([&] {
        for (size_t b = 0; b < eng.npc_bodies_.size() && b < size_t(kNpcBodies) && kHips >= 0 && kLeg >= 0; ++b) {
            const MpAvatar& a = eng.npc_bodies_[b];
            if (!a.id || !a.drawn || !g_holster[b] || a.corpse || a.seated || a.pose_rows.size() < eng.body_bones_.size() * 3) continue;
            if (a.lod > 1) continue;      // (near bodies only)
            glm::mat4 build(1.0f);
            if (a.person && eng.people_ && eng.people_->ok) { const PersonLook L = people_look(a.person, a.dress); build = glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width)); }
            const glm::mat4 M = a.model * build;
            const bool built = a.build > 0 && a.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[a.build].size() > size_t(std::max(kHips, kLeg));
            const glm::vec3 leg = built ? eng.people_->build_joints[a.build][size_t(kLeg)] : eng.body_bones_[size_t(kLeg)].head;
            const glm::vec4* r = &a.pose_rows[size_t(kHips) * 3];
            auto posed = [&](glm::vec3 p) { const glm::vec4 q(p, 1.0f); return glm::vec3(M * glm::vec4(glm::dot(r[0], q), glm::dot(r[1], q), glm::dot(r[2], q), 1.0f)); };
            // (the rest pose: +x the body's right, +y up, -z forward. The holster's top at the belt, on the outside of the hip.)
            const glm::vec3 at = leg + glm::vec3(0.105f, 0.045f, 0.0f);
            const glm::vec3 o = posed(at);
            glm::mat4 H(1.0f);
            H[0] = glm::vec4(posed(at + glm::vec3(1.0f, 0.0f, 0.0f)) - o, 0.0f);
            H[1] = glm::vec4(posed(at + glm::vec3(0.0f, 1.0f, 0.0f)) - o, 0.0f);
            H[2] = glm::vec4(posed(at + glm::vec3(0.0f, 0.0f, 1.0f)) - o, 0.0f);
            H[3] = glm::vec4(o, 1.0f);
            H = H * glm::rotate(glm::mat4(1.0f), glm::radians(12.0f), glm::vec3(1.0f, 0.0f, 0.0f));      // (raked: the muzzle a little back)
            auto box = [&](glm::vec3 c, glm::vec3 size, glm::vec3 col) {
                const glm::mat4 W = H * glm::translate(glm::mat4(1.0f), c) * glm::scale(glm::mat4(1.0f), size);
                VkDeviceSize off = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &eng.cube_mesh_.vertex_buffer, &off);
                vkCmdBindIndexBuffer(cmd, eng.cube_mesh_.index_buffer, 0, VK_INDEX_TYPE_UINT32);
                PushConstants pc{};
                pc.mvp = vp * W; pc.model = W;
                pc.prev_mvp = eng.prev_view_proj_valid_ ? eng.prev_view_proj_ * W : pc.mvp;
                pc.color = glm::vec4(col, 1.0f);
                pc.emissive = glm::vec4(0.0f);
                pc.tex_params = glm::vec4(-1.0f, -1.0f, 1.0f, -1.0f);
                vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
                vkCmdDrawIndexed(cmd, eng.cube_mesh_.index_count, 1, 0, 0, 0);
            };
            const glm::vec3 leather(0.035f, 0.035f, 0.04f), steel(0.09f, 0.095f, 0.10f);
            box(glm::vec3(0.012f, -0.075f, 0.0f), glm::vec3(0.034f, 0.150f, 0.062f), leather);          // the holster's body, down the thigh
            box(glm::vec3(-0.004f, -0.012f, 0.0f), glm::vec3(0.012f, 0.050f, 0.070f), leather);         // its belt loop
            box(glm::vec3(0.012f, -0.150f, 0.004f), glm::vec3(0.030f, 0.020f, 0.040f), leather);        // the closed toe
            if (g_holster[b] == 1) {
                box(glm::vec3(0.012f, 0.012f, 0.004f), glm::vec3(0.026f, 0.030f, 0.060f), steel);       // the slide's rear, standing out of it
                box(glm::vec3(0.012f, 0.050f, 0.034f) , glm::vec3(0.028f, 0.090f, 0.034f), steel * 0.8f); // the grip, up and back
            }
        }
        });
    }
    });

    // Both players carry the same world-space ball position so that culling
    // one baseline cannot hide the rally. Emit it just once per court.
    if (eng.people_ && eng.people_->sports_kit.index_count) {
        const auto& kit=sports_pose::kit();
        const Mesh& mesh=eng.people_->sports_kit;
        bool bound=false, served[3]{}, match[2]{};
        auto piece=[&](sports_pose::Kit::Part part,const glm::mat4& model,const glm::mat4& previous) {
            if (!bound) {
                VkDeviceSize offset=0;
                vkCmdBindVertexBuffers(cmd,0,1,&mesh.vertex_buffer,&offset);
                vkCmdBindIndexBuffer(cmd,mesh.index_buffer,0,VK_INDEX_TYPE_UINT32);
                bound=true;
            }
            PushConstants pc{};
            pc.mvp=vp*model;
            pc.model=model;
            pc.prev_mvp=eng.prev_view_proj_valid_?eng.prev_view_proj_*previous:pc.mvp;
            pc.color=glm::vec4(part.color,1.f);
            pc.tex_params=glm::vec4(-1,-1,1,-1);
            vkCmdPushConstants(cmd,eng.pipeline_layout_,kPushConstantStages,0,sizeof(pc),&pc);
            vkCmdDrawIndexed(cmd,part.count,1,part.first,0,0);
        };
        for (size_t i=0;i<eng.npc_bodies_.size() && i<size_t(kNpcBodies);++i) {
            const auto& a=eng.npc_bodies_[i];
            const auto& sh=g_carry_shown[i];
            const auto& gear=sh.kit;
            if (!a.id || !a.drawn || sh.id!=a.id || !gear.style) continue;
            const auto& old=sh.previous_kit.style==gear.style?sh.previous_kit:gear;
            if (npc::sports::fishing(gear.style)) {
                sports_pose::draw_fishing(kit,gear,old,a.model,a.prev_model,piece);
            } else if (gear.style==npc::sports::curl) {
                for (int j=0;j<2;++j) for (auto part:{kit.chrome,kit.rubber,kit.caps})
                    piece(part,a.model*gear.hand[j],a.prev_model*old.hand[j]);
            } else if (npc::football::playing(gear.style)) {
                int field=gear.style-npc::football::pitch;
                if (match[field]) continue;
                match[field]=true;
                auto ball=[](glm::vec3 p) {
                    constexpr float r=npc::football::radius;
                    auto m=glm::translate(glm::mat4(1),p);
                    m=glm::rotate(m,p.z/r,glm::vec3(1,0,0));
                    return glm::rotate(m,-p.x/r,glm::vec3(0,0,1));
                };
                for (auto part:{kit.panels,kit.patches}) piece(part,ball(gear.ball),ball(old.ball));
            } else if (npc::sports::tennis(gear.style)) {
                for (auto part:{kit.rim,kit.grip,kit.strings})
                    piece(part,a.model*gear.hand[1],a.prev_model*old.hand[1]);
                int court=gear.style-npc::sports::court;
                if (served[court]) continue;
                served[court]=true;
                auto ball=[](glm::vec3 p) {
                    return glm::translate(glm::mat4(1),p)*glm::rotate(glm::mat4(1),p.z*2.7f,glm::vec3(1,0,0));
                };
                for (auto part:{kit.felt,kit.seam}) piece(part,ball(gear.ball),ball(old.ball));
            }
        }
        // THE BEACH: the volleyball once per court, a disc on its way once per pair, a disc in the hand with its body.
        {
            static struct { glm::mat4 m{1.0f}; uint64_t frame = 0; } last[4];
            int slot = 0;
            auto flies = [&](const glm::mat4& M, std::initializer_list<sports_pose::Kit::Part> parts) {
                if (slot >= 4) return;
                auto& l = last[slot++];
                const bool seen = l.frame + 1 == uint64_t(eng.frame_number_) && glm::distance(glm::vec3(l.m[3]), glm::vec3(M[3])) < 2.0f;
                for (const auto& part : parts) piece(part, M, seen ? l.m : M);
                l.m = M; l.frame = uint64_t(eng.frame_number_);
            };
            bool court_done = false;
            for (const npc::View& v : eng.npc_views_) {
                if (!npc::beachlife::game(v.style) || !beachplay::at_it(v) || v.hidden || npc::beachlife::side(v.yaw) < 0.0f) continue;
                glm::vec3 at;
                if (v.style == npc::beachlife::kDisc) {
                    const npc::View* o = beachplay::partner(eng.npc_views_, v);
                    if (!o) continue;
                    const float mine = npc::beachlife::flight(npc::beachlife::time(v.yaw, v.act_t)), theirs = npc::beachlife::flight(npc::beachlife::time(o->yaw, v.act_t));
                    if (mine >= 0.0f) flies(beachplay::disc_flying(v, *o, mine), { kit.disc, kit.disc_in });
                    else if (theirs >= 0.0f) flies(beachplay::disc_flying(*o, v, theirs), { kit.disc, kit.disc_in });
                } else if (!court_done && beachplay::ball(eng.npc_views_, v, at)) {
                    court_done = true;
                    flies(glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), 4.1f * v.act_t, glm::normalize(glm::vec3(1.0f, 0.3f, 0.2f))), { kit.ball_white, kit.ball_a, kit.ball_b });
                }
            }
            for (size_t i = 0; i < eng.npc_bodies_.size() && i < size_t(kNpcBodies); ++i) {
                const auto& a = eng.npc_bodies_[i];
                const auto& sh = g_carry_shown[i];
                if (!a.id || !a.drawn || sh.id != a.id || !sh.disc || a.lod >= 3) continue;
                for (const auto& part : { kit.disc, kit.disc_in }) piece(part, a.model * sh.disc_M, a.prev_model * (sh.disc_was ? sh.disc_P : sh.disc_M));
            }
        }
    }

    // ... and the tools (carry::kBroom ...): where the posed hands have them
    auto draw_pieces = [&](const carry::Piece* ps, int n, const glm::mat4& W) {
        vibe::fn_part([&] {
        for (int i = 0; i < n; ++i) {
            const carry::Piece& p = ps[i];
            const Mesh& m = p.mesh == 0 ? eng.cube_mesh_ : eng.cylinder_mesh_;
            if (!m.index_count) continue;
            const glm::mat4 M = W * glm::translate(glm::mat4(1.0f), p.at) * glm::scale(glm::mat4(1.0f), p.size);
            VkDeviceSize off = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertex_buffer, &off);
            vkCmdBindIndexBuffer(cmd, m.index_buffer, 0, VK_INDEX_TYPE_UINT32);
            PushConstants pc{};
            pc.mvp = vp * M;
            pc.model = M;
            pc.prev_mvp = eng.prev_view_proj_valid_ ? eng.prev_view_proj_ * M : pc.mvp;
            pc.color = glm::vec4(p.color * (1.0f + 2.5f * p.glow), 1.0f);
            pc.emissive = glm::vec4(0.0f);
            pc.tex_params = glm::vec4(-1.0f, -1.0f, 1.0f, -1.0f);
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
            vkCmdDrawIndexed(cmd, m.index_count, 1, 0, 0, 0);
        }
        });
    };
    // THE CUFFS on the player's wrists (people/arrest_world.cpp): a steel ring round each, two links between them
    vibe::fn_part([&] {
        glm::mat4 W[2]; const int n = eng.sys<ArrestSys>().cuffs(W);
        static const std::array<carry::Piece, 13> ring = [] {
            std::array<carry::Piece, 13> p{};
            p[12] = { 0, { 0.0f, 0.0f, 0.041f }, { 0.016f, 0.014f, 0.012f }, glm::vec3(0.42f, 0.43f, 0.45f), 0.0f };      // (the lock)
            return p;
        }();
        for (int k = 0; k < n; ++k) {
            for (int i = 0; i < 12; ++i) {
                const carry::Piece bar{ 0, { 0.0f, 0.0f, 0.036f }, { 0.0205f, 0.0095f, 0.0042f }, glm::vec3(0.52f, 0.53f, 0.56f), 0.0f };
                draw_pieces(&bar, 1, W[k] * glm::rotate(glm::mat4(1.0f), 0.5235988f * float(i), glm::vec3(0.0f, 1.0f, 0.0f)));
            }
            draw_pieces(&ring[12], 1, W[k]);
        }
        if (n == 2) {
            const glm::vec3 a(W[0][3]), b(W[1][3]), d = b - a; const float l = glm::length(d);
            if (l > 0.07f && l < 0.35f) {
                const glm::vec3 u = d / l; const carry::Piece link{ 1, glm::vec3(0.0f), { 0.005f, 0.5f * (l - 0.066f), 0.005f }, glm::vec3(0.45f, 0.46f, 0.48f), 0.0f };
                draw_pieces(&link, 1, glm::translate(glm::mat4(1.0f), 0.5f * (a + b)) * glm::mat4_cast(glm::quat(glm::vec3(0.0f, 1.0f, 0.0f), u)));
            }
        }
    });
    vibe::fn_part([&] {
    for (size_t b = 0; b < eng.npc_bodies_.size() && b < size_t(kNpcBodies); ++b) {
        const MpAvatar& a = eng.npc_bodies_[b];
        const carry::Shown& sh = g_carry_shown[b];
        if (a.id && a.drawn && sh.drumming && sh.id==a.id) {
            constexpr carry::Piece stick[] = {
                {1,{0,.088f,0},{.006f,.186f,.006f},{.79f,.49f,.24f},0},
                {1,{0,.276f,0},{.008f,.009f,.008f},{.91f,.74f,.51f},0}
            };
            for (const auto& m : sh.sticks) draw_pieces(stick,2,m);
        }
        if (a.id && a.drawn && sh.cue && sh.id==a.id) {      // (a cue: the butt, its rings, the shaft, the tip)
            constexpr carry::Piece cue[] = {
                {1,{0,.21f,0},{.0145f,.21f,.0145f},{.055f,.022f,.016f},0}, {1,{0,.43f,0},{.0135f,.01f,.0135f},{.80f,.76f,.66f},0},
                {1,{0,.66f,0},{.0115f,.22f,.0115f},{.74f,.52f,.27f},0}, {1,{0,1.15f,0},{.0085f,.27f,.0085f},{.80f,.60f,.34f},0}, {1,{0,1.425f,0},{.007f,.006f,.007f},{.12f,.28f,.55f},0} };
            draw_pieces(cue,5,a.model*sh.cue_M);
        }
        if (!a.id || !a.drawn || !sh.tool || !sh.tool_ok || sh.id != a.id) continue;
        glm::mat4 build(1.0f);
        if (a.person && eng.people_ && eng.people_->ok) {
            const PersonLook L = people_look(a.person, a.dress);
            build = glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width));
        }
        if (sh.tool == 1) draw_pieces(carry::kBroom, 3, a.model * build * sh.T[0]);
        else if (sh.tool == 2) draw_pieces(carry::kRake, 3, a.model * build * sh.T[0]);
        else if (sh.tool == 4) draw_pieces(carry::kTorch, 3, a.model * build * sh.T[0]);
        else if (sh.tool == 5) draw_pieces(carry::kHammer, 3, a.model * build * sh.T[0]);
        else if (sh.tool == 6) draw_pieces(carry::kRoller, 3, a.model * build * sh.T[0]);
        else for (int s2 = 0; s2 < 2; ++s2) draw_pieces(carry::kWand, 2, a.model * build * sh.T[s2]);
    }
    });
    // THE DRINK SERVED in a talk (people/talk.cpp): a glass on the counter - the drink, a pale rim and foot, its garnish
    vibe::fn_part([&] {
    {
        glm::mat4 W; int kind = 0;
        if (eng.sys<TalkSys>().talk_glass(W, kind)) {
            static const glm::vec3 kDrink[4] = { { 0.55f, 0.36f, 0.12f }, { 0.58f, 0.74f, 0.34f }, { 0.70f, 0.08f, 0.16f }, { 0.93f, 0.82f, 0.40f } };
            const glm::vec3 drink = kDrink[std::clamp(kind, 0, 3)];
            const carry::Piece glass[] = {
                { 1, { 0.0f, 0.006f, 0.0f }, { 0.036f, 0.006f, 0.036f }, { 0.78f, 0.84f, 0.86f }, 0.0f },      // the foot
                { 1, { 0.0f, 0.056f, 0.0f }, { 0.033f, 0.044f, 0.033f }, drink, 0.04f },                       // the drink
                { 1, { 0.0f, 0.104f, 0.0f }, { 0.037f, 0.006f, 0.037f }, kind == 1 ? glm::vec3(0.94f) : glm::vec3(0.80f, 0.86f, 0.88f), 0.0f },      // the rim (salt on the Salt & Lime)
                { 1, { 0.028f, 0.112f, 0.0f }, { 0.016f, 0.004f, 0.016f }, kind == 2 ? glm::vec3(0.80f, 0.06f, 0.10f) : glm::vec3(0.36f, 0.62f, 0.12f), 0.0f },      // a lime wheel / a cherry
                { 1, { -0.012f, 0.13f, 0.004f }, { 0.0035f, 0.05f, 0.0035f }, { 0.95f, 0.95f, 0.92f }, 0.0f },     // a straw
            };
            draw_pieces(glass, 5, W);
        }
    }
    });
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    for (const npc::View& v : eng.npc_views_) {
        const uint8_t placed = uint8_t(v.item >> 4);
        if (!placed || v.kind != npc::Kind::Person || v.hidden || v.act == npc::Act::PickUp) continue;
        if (glm::distance(v.pos, eye) > 70.0f) continue;
        const int kind = v.pose == npc::Pose::Sit ? (v.style == 4 ? 2 : (v.style >= 1 && v.style <= 3) ? 1 : 3) : 0;
        const glm::vec3 at = npc::item_place(v.pos, v.yaw, kind, v.aim);
        draw_thing(placed, glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                           carry::set_down(placed, glm::vec3(0.0f)));
    }
}

}  // namespace vibe

namespace vibe {

// THE CROWD (npc/crowd.h; npc.cpp "THE CROWD") as heard, logged and tested here.
//   SCREAMS   where somebody starts to run (every machine: from the moods in the views - a replica too),
//             three in five of them, at most two a second and three at once. The same
//             performer voices alarm and pain. Wounds take priority over crowd noise.
//   VIBE_LOG_CROWD=1          the crowd's events (threats heard, moods changed, the curious sent) and, every
//                             60 frames, how many are calm, alert, fleeing, hiding, gathering.
//   VIBE_CROWD_CAM=station|stop[,<metres>[,<height>]]   the eye is put that far from the station's forecourt
//                             (the middle of its people) or the bus stop with the most people waiting, looking
//                             at it, and held there (with VIBE_TEST_HOLD). VIBE_TEST_FIRE=<frame> then fires
//                             the player's gun from there.
//   VIBE_TEST_CROWD_KILL=<frame>   the person nearest the eye (with a body drawn) is shot dead from the eye.
void NpcsSys::npc_crowd_show(float dt) {
    if (!eng.npc_) return;
    static std::vector<uint8_t> was;
    static float budget = 3.0f;
    budget = std::min(3.0f, budget + dt * 2.0f);
    const bool fresh = was.size() != eng.npc_views_.size();
    if (fresh) was.assign(eng.npc_views_.size(), 0);
    const glm::vec3 ear = eng.player_.eye_position();
    for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        const uint8_t m = (v.kind == npc::Kind::Person && !v.hidden) ? v.mood : uint8_t(0);
        const npc::Mood now = npc::mood_of(m), before = npc::mood_of(was[i]);
        was[i] = m;
        if (fresh || now != npc::Mood::Flee || before == npc::Mood::Flee || before == npc::Mood::Hide) continue;
        const uint32_t h = (uint32_t(v.id) * 2654435761u) >> 16;
        if (h % 5u >= 3u || budget < 1.0f || !eng.audio_ || !eng.world_sound_ || glm::distance(v.pos, ear) > 110.0f) continue;
        if (!npc_reaction(eng.world_sound_.get(),v,reactions::Cue::Alarm,v.pos+glm::vec3(0,1.58f,0))) continue;
        budget -= 1.0f;
    }
    // VIBE_LOG_CROWD
    static const bool lg = std::getenv("VIBE_LOG_CROWD") != nullptr;
    if (!eng.npc_->replica()) {
        const std::string cl = eng.npc_->crowd_log();      // (taken every frame, logged or not)
        if (lg || cl.find("[post]") != std::string::npos) { std::istringstream ls(cl); for (std::string line; std::getline(ls, line);) if (lg || line.starts_with("[post]")) log::infof("%s%s", lg ? "[crowd] " : "", line.c_str()); }
    }
    if (lg && eng.frame_number_ % 60 == 0) {
        const npc::World::CrowdCount c = eng.npc_->crowd_count();
        log::infof("[crowd] calm %d, alert %d, fleeing %d, hiding %d, gathering %d | bodies %d, threats %d, drivers spooked %d, commuters running %d (frame %llu)",
                   c.calm, c.alert, c.fleeing, c.hiding, c.gathering, c.bodies, c.threats, c.cars_spooked, c.commuters_running, static_cast<unsigned long long>(eng.frame_number_));
    }
    // VIBE_CROWD_CAM
    if (static const char* cc = std::getenv("VIBE_CROWD_CAM"); cc) {
        static bool placed = false;
        static glm::vec3 eye{0.0f}, look{0.0f};
        if (!placed) {
            char where[16] = { 0 }; float dist = 16.0f, up = 5.0f;
            std::sscanf(cc, "%15[^,],%f,%f", where, &dist, &up);
            glm::vec3 c(0.0f); bool ok = false;
            if (std::string(where) == "stop") {
                int best = 0;
                for (int i = 0; i < 64; ++i) {
                    glm::vec3 kerb; float yaw;
                    if (!eng.npc_->bus_stop(i, kerb, yaw)) break;
                    int n = 0;
                    for (const npc::View& v : eng.npc_views_) n += (v.kind == npc::Kind::Person && !v.hidden && glm::distance(v.pos, kerb) < 8.0f) ? 1 : 0;
                    if (n > best) { best = n; c = kerb; ok = true; }
                }
            } else {
                glm::vec3 s(0.0f); int n = 0;
                for (const npc::View& v : eng.npc_views_) if (v.kind == npc::Kind::Person && !v.hidden && glm::distance(v.pos, eng.station_pos_) < 60.0f) { s += v.pos; ++n; }
                if (n >= 3) { c = s / float(n); ok = true; }
            }
            if (ok) {
                glm::vec2 d(eng.player_.position.x - c.x, eng.player_.position.z - c.z);
                d = glm::dot(d, d) > 1.0f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
                eye = c + glm::vec3(d.x * dist, up, d.y * dist); look = c + glm::vec3(0.0f, 1.0f, 0.0f);
                placed = true;
                log::infof("[crowd] the eye is put %.0f m from the %s at (%.1f, %.1f, %.1f), looking at (%.1f, %.1f, %.1f)", double(dist), where, eye.x, eye.y, eye.z, c.x, c.y, c.z);
            }
        }
        // (once a body lies there - VIBE_TEST_CROWD_KILL - the eye turns to it, from the same side: to watch the ring form)
        static bool on_body = false;
        if (placed && !on_body)
            for (const Corpse& c : eng.corpses_) {
                if (!c.rag || c.age < 1.5f) continue;
                glm::vec3 p = c.p0[0]; glm::quat q = c.q0[0];
                if (eng.physics_) eng.physics_->ragdoll_part(c.rag, 0, p, q);
                glm::vec2 d(eye.x - p.x, eye.z - p.z);
                d = glm::dot(d, d) > 1.0f ? glm::normalize(d) : glm::vec2(0.0f, -1.0f);
                eye = p + glm::vec3(d.x * 11.0f, 6.0f, d.y * 11.0f); look = p;
                on_body = true;
                log::infof("[crowd] the eye turns to the body at (%.1f, %.1f, %.1f)", p.x, p.y, p.z);
                break;
            }
        if (placed) {
            const glm::vec3 d = glm::normalize(look - eye);
            eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
            eng.player_.velocity = glm::vec3(0.0f);
            eng.player_.yaw = std::atan2(d.x, -d.z);
            eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            eng.prev_player_position_ = eng.player_.position;
            eng.globe_moved_player_ = true;
        }
    }
    // VIBE_TEST_CROWD_KILL
    if (static const int kk = std::getenv("VIBE_TEST_CROWD_KILL") ? std::atoi(std::getenv("VIBE_TEST_CROWD_KILL")) : -1; kk >= 0 && int(eng.frame_number_) == kk) {
        int best = -1; float bd = 1e9f;
        for (const MpAvatar& a : eng.npc_bodies_) {
            if (!a.present || a.id < 1 || a.id > uint32_t(npc::kMaxViews) || a.id > eng.npc_views_.size()) continue;
            const npc::View& v = eng.npc_views_[a.id - 1];
            if (v.hidden || v.kind != npc::Kind::Person || v.pose == npc::Pose::Sit) continue;
            const float d = glm::distance(a.eye, eng.current_frame_view_.eye_pos);
            if (d < bd) { bd = d; best = int(a.id) - 1; }
        }
        if (best >= 0) {
            const npc::View& v = eng.npc_views_[size_t(best)];
            const glm::vec3 chest = v.pos + glm::vec3(0.0f, 1.25f, 0.0f);
            log::infof("[crowd] test: person %d shot dead at (%.1f, %.1f, %.1f), %.1f m from the eye", best, v.pos.x, v.pos.y, v.pos.z, double(bd));
            eng.sys<InjurySys>().npc_hit(best, chest, glm::normalize(chest - eng.current_frame_view_.eye_pos));
        } else log::infof("[crowd] test: nobody to shoot near the eye");
    }
}
}  // namespace vibe
