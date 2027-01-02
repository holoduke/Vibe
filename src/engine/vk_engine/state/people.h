#pragma once
// The people the NPC engine shows (player_body.cpp "PEOPLE"): their meshes and what decides how
// each looks. Private to player_body.cpp and npc_world.cpp - vk_engine.h only holds a pointer.
//
// Everything is in the soldier's texture atlas and animated on the soldier's skeleton
// (tools/character/make_people.py): one bone palette, one set of animations, one texture. A
// BUILD (2026-11-30) is another body - a slim or a heavy man, three builds of woman - with its
// joints where that body has them; the soldier's pose is put on them as the palette is written
// (player_body.cpp body_push_pose).

#include "engine/vk_engine.h"
#include "engine/body_type.h"
#include "engine/football_audio.h"
#include "engine/tennis_audio.h"
#include "engine/mh_people.h"
#include "engine/skin_data.h"
#include "engine/startup_jobs.h"
#include <unordered_map>

#include <glm/glm.hpp>
#include <cstdint>

namespace vibe {

// How one person looks: which meshes, and the six rows of the look block (shaders/people.glsl).
struct PersonLook {
    int   outfit = 0;          // kPeopleOutfits: 0 the soldier's kit (on build 0 the player's own body mesh)
    int   build = 0;           // kPeopleBuilds: 0 the soldier's body
    int   head = 0;            // kPeopleHeads
    bool  hair = false;        // the head's hair cards (only heads that have them)
    int   gear = 0;            // 0 nothing on the head, 1 the helmet, 2 a cap
    float height = 1.0f, width = 1.0f;   // the body drawn this much taller / broader
    bool  female = false;      // a woman: her head (kPeopleFirstWoman ..), her build (kBuildWoman ..), her skin (row 0's a = 2)
    int   mh = -1;             // a MetaHuman (engine/mh_people.h): the cast's identity (assets/people_mh/cast.txt) - build kBuildMh + mh, its own head, hair and outfit; -1 not
    // (THE DRESS RULES, engine/mh_people.h Ctx - for the self-check, player_body.cpp people_check)
    uint16_t ctx = 0;           // mhp::Ctx: where this person is seen (0: a job or a place the table does not rule)
    int8_t  mh_fit = 0;        // which of the identity's outfits (0 its first)
    uint32_t face = 0;         // a face from many (engine/face_mix.h): whose number its recipe comes from; 0: the identity's own face
    bool    hat = false;       // ... and his hair is cut for a hat or a helmet
    int8_t  hair_of = kOwnHair; // ... whose haircut (an identity), kOwnHair, or kCropped: what is painted on the skin
    bool    shaved = false;    // ... without the beard his own hair files have
    bodytype::Type shape;      // ... and how much flesh he has more or less than the cast's body (engine/body_type.h)
    static constexpr int8_t kOwnHair = -1, kCropped = -2;
    bool    off_rule = false;  // drawn as an (identity, outfit) pair assets/people_mh/wear.txt does not list for the context
    glm::vec4 row[6]{};
};

// The default look: the player's soldier as the atlas has him (shaders/people.glsl rows).
PersonLook people_soldier_look();
// A player on a MetaHuman body (settings player_mh): its colours (T-shirt, shorts) - the same on every machine. `outfit`: which
// of the identity's outfits he wears (0 its first, k = more[k - 1]: a CHOSEN outfit - VulkanEngine::player_outfit_set, the
// wire's PlayerState::outfit; one the cast here has not got falls back to the first). 0 with VIBE_PLAYER_MH_OUTFIT: that one.
PersonLook people_mh_player_look(int mh, int outfit = 0);
// Who somebody is, from a number that is the same on every machine (the NPC agent and its look
// byte) and how they are dressed (npc::Dress).
// kDressStreet (2026-12-11, agent "dress"; engine/beach_dress.h) or'd into `dress`: a beach day guest off the sand or after dusk,
// in the street's clothes (wear.txt's street rows) - each machine's own decision (npc_world.cpp npc_pose), not the wire's.
constexpr uint8_t kDressSport = 0x08;
constexpr uint8_t kDressCourt = 0x80; // tennis variant of kDressSport
constexpr uint8_t kDressEscort = 0x10;
constexpr uint8_t kDressGeneral = 0x20; // Story-only, never packed into a network look.
constexpr uint8_t kDressStreet = 0x40;
// In combination the three flags identify a football kit. Its low two
// bits select the team and keeper, independent of the civilian identity.
constexpr uint8_t kDressPitch = kDressSport | kDressCourt | kDressStreet;
// The court flag without the sport flag: a guest of the hotel (wear.txt "hotel"). Set by npc_world.cpp from hotel_cast.h.
constexpr uint8_t kDressHotel = kDressCourt;
inline bool dress_is_hotel(uint8_t dress) { return (dress & 0xF8u) == kDressHotel; }
// Court and street without sport: a guest of the party centre's club (wear.txt "club"). Set by npc_world.cpp from party_dressed().
constexpr uint8_t kDressClub = kDressCourt | kDressStreet;
inline bool dress_is_club(uint8_t dress) { return (dress & 0xF8u) == kDressClub; }
PersonLook people_look(uint32_t person, uint8_t dress);
// "<who>@<outfit>" of a MetaHuman look ("own": the outfit it was made in); empty for the others.
std::string people_mh_wears(const PersonLook& L);

// outfits: the soldier's kit, fatigues, tee, civil, work, jacket; the women's blouse (and skirt), jeans; shorts on builds 1-6
// the beach's (2026-12-06, make_people.py "THE BEACH"): men's swim shorts bare-chested, the same with a T-shirt, the bartender's shirt and apron;
// women's bikini and one-piece swimsuit - all barefoot but the bartender
constexpr int kPeopleOutfits = 14;
enum : int { kOutfitKit = 0, kOutfitFatigues, kOutfitTee, kOutfitCivil, kOutfitWork, kOutfitJacket, kOutfitBlouse, kOutfitJeans, kOutfitShorts,
             kOutfitSwim, kOutfitSwimTee, kOutfitBar, kOutfitBikini, kOutfitSwimsuit };
// builds (make_people.py BUILDS): 0 the soldier, 1 slim, 2 heavy; 3 a woman, 4 slender, 5 curvy
constexpr int kBuildMh = 7;               // the first MetaHuman build (assets/people_mh: tools/character/make_mh_people.py)
constexpr int kMhIds = mhp::kMaxIds;      // MetaHuman identities: the cast (assets/people_mh/cast.txt), one build each
constexpr int kPeopleBuilds = kBuildMh + kMhIds;   // 0 the soldier's, 1 slim, 2 heavy, 3..5 women, 6 an average man, 7.. the MetaHumans
inline int mh_of_build(int build) { return build >= kBuildMh && build < kBuildMh + kMhIds ? build - kBuildMh : -1; }
constexpr uint32_t kOwnFaceId = 0xFFFFFFF1u;   // the face-shape slot id of the local player's own head (its avatar has no id; people/face_morph.cpp, a talk)
// A MetaHuman's outfits (engine/mh_people.h Outfits): its first is bodies[build][kOutfitTee], as ever; outfit k (1 ..
// mhp::kMaxOutfits, the .outfits file's order) the other places of the build's row - a MetaHuman build has none of the
// MakeHuman outfits.
inline int mh_outfit_slot(int k) { return k <= 0 ? kOutfitTee : k <= kOutfitTee ? k - 1 : k; }
inline int mh_outfit_of_slot(int slot) { return slot == kOutfitTee ? 0 : slot < kOutfitTee ? slot + 1 : slot; }
// The ray-traced copy of a MetaHuman in outfit k (1 ..): its place among the kinds (state/body_rt_kinds.h - after kind 0 and
// the builds' kinds; player_body.cpp init_people adds them in this order).
inline int mh_outfit_rt_kind(int mh, int k) { return 1 + kPeopleBuilds + mh * mhp::kMaxOutfits + (k - 1); }
static_assert(mhp::kMaxOutfits + 1 <= kPeopleOutfits, "a MetaHuman's outfits fit in a build's row of bodies");
constexpr int kBuildWoman = 3;
constexpr int kPeopleHeads = 13;        // (8 .. 12: the women's - make_people.py FACES)
constexpr int kPeopleFirstWoman = 8;
constexpr uint32_t kLookRow = 62 * 3;    // the look block's first row in a character's palette region
constexpr uint32_t kWoundRow = 64 * 3;   // then its wounds: two rows each (shaders/people.glsl people_wounds)
constexpr uint32_t kFaceMixRow = 93 * 3; // his mixed face: 1 + its field's first texel (people/face_mix.cpp, shaders/face_mix.glsl)
constexpr uint32_t kHelmetRow = 95 * 3;  // a race driver's helmet: the head's rows moved onto this build's head joint (written when drawn; the last before engine/sway.h's)
constexpr uint32_t kRaceRow = 94 * 3;    // a race driver's clothes (shaders/people.glsl people_race_wear): the left wrist at rest and w 1 - 0 for everybody else -, the way to it from the elbow and the head joint's height

struct VulkanEngine::PeopleState {
    struct MatchSound {
        football_audio::Pitch pitch;
        uint32_t ambience=0;
        glm::vec3 source{};
    } matches[2];
    football_audio::Calls match_calls;
    tennis_audio::Courts tennis;
    Mesh sports_kit{}; // shared rackets, weights and ball, allocated on first use
    Mesh phone{};      // people/phone_prop.h, allocated on first use
    struct Detail {
        SkinMesh* target;
        std::string path;
        std::vector<uint8_t> prefix;
        std::future<startup::SkinData> ready;
        int demand = 0;
        double used = 0.0;      // when it was last drawn (glfwGetTime): a minute unused and its video memory goes back (stream_people)
        bool own = false;       // the player's own body: kept
    };
    std::vector<Detail> detail;
    struct Coarse { SkinMesh* target; std::string path; std::future<startup::SkinData> ready; };
    std::vector<Coarse> coarse;      // the meshes loaded at start that still wait for their levels of detail (engine/skin_lod.h): made on the workers, after the start
    std::unordered_map<const SkinMesh*, std::string> body_files;      // the MetaHumans' bodies at their finest: their files (people/drape_people.cpp)
    std::unordered_map<const SkinMesh*, glm::vec2> cloth_loose;      // how loose the top and the trousers of such a body sit, 0..1 (assets/people_mh/cloth.loose)
    double swept = 0.0;
    std::unordered_map<std::string,startup::SkinData> rt_sources;
    std::unique_ptr<startup::Queue> workers;
    bool streaming = false;
    SkinMesh bodies[kPeopleBuilds][kPeopleOutfits][kBodyLods];      // [0][0] unused: the soldier is body_lod_; a build has only some outfits
    std::vector<glm::vec3> build_joints[kPeopleBuilds];             // each build's joints in the rest pose (its files' bone table; [0] empty: the soldier's)
    // (a build's joints at rest for an animator - CharacterAnimationInput::body_rest; empty: the soldier's own, the canonical skeleton)
    std::span<const glm::vec3> rest_of(int build) const { return build > 0 && build < kPeopleBuilds ? std::span<const glm::vec3>(build_joints[build]) : std::span<const glm::vec3>(); }
    SkinMesh heads[kPeopleHeads][kBodyLods];
    SkinMesh hair[kPeopleHeads][kBodyLods];
    SkinMesh helmet[kBodyLods];
    SkinMesh race_helmet[kBodyLods];                 // a full-face one, round the origin = the head joint (tools/character/make_race_helmet.py)
    SkinMesh cap[kPeopleHeads][kBodyLods];           // a cap for every head: each is fitted to that skull (make_people.py make_cap)
    // THE METAHUMANS (2026-12-08): each identity's body in its own outfit is bodies[kBuildMh + k][kOutfitTee]; its head (with
    // teeth, eyes, lashes, brows) and its hair cards here; the rig's extra joints and who it is (engine/mh_people.h: sex,
    // places, hair colour); the files' joints at rest, every row (build_joints holds the first 62, as every build's)
    SkinMesh mh_head[kMhIds][kBodyLods];
    SkinMesh mh_hair[kMhIds][kBodyLods];
    // (2026-12-10, agent kit) an outfit with a hat (mhp::Outfit::hat): its own hair, the identity's less what the hat covers -
    // the same vertices, fewer triangles; [k][outfit - 1]. And the body for its own eyes (mh_<who>_body_fp_lod0: the sleeves'
    // ends pulled back from the wrists - make_mh_people.py --fp-cuff), drawn in the player's own view only.
    SkinMesh mh_hat_hair[kMhIds][mhp::kMaxOutfits][kBodyLods];
    SkinMesh mh_body_fp[kMhIds];
    mhp::Rig mh_rig[kMhIds];
    std::string mh_name[kMhIds];             // the files' name: assets/people_mh/mh_<name>_*
    bool     mh_ok[kMhIds] = {};
    int      mh_count = 0;                   // identities in the cast (cast.txt lines; some may have failed to load: mh_ok)
    bool     ok = false;
};

} // namespace vibe
