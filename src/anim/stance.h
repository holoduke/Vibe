#pragma once
// HOW SOMEBODY STANDS, WORKED OUT ON HIS OWN BODY (2027-01-01; the owner: "the postures are really bad often. Look online for good references
// and create 50 different variants minimum" ... "make sure the hands including fingers are realistically placed").
//
// The standing clips were made on one body without fingers and stood as no one does: the feet 30 cm apart and turned out 15 degrees each,
// the weight on both legs, the elbows 18 degrees out. What people do was measured long ago (docs/animation/standing.md has the sources):
//   - four attitudes in five rest on ONE leg: the other foot forward and to the side, its knee bent, the pelvis dropped on that side and
//     the shoulder on the leg that carries; the knees are never locked;
//   - the heels are 17 cm apart, the feet turned out 7 degrees each;
//   - an attitude is held for about half a minute; then the weight goes over and the feet step to new places.
//
// So a posture is a ROW OF A TABLE (assets/character/stances.txt: legs, trunk, what each arm does), and solve() puts one body into it:
// the feet at their places, the centre of mass over the foot that carries, the pelvis as high as that leg with its knee hardly bent, the
// head level, and each hand on what it lies on - this body's own hip, pocket, arm or other hand - at this body's own width.
// Plain functions of a row, a person's number and a body; the time between two postures (a step, the arms on their way) is the
// animator's: stance_layer.cpp. Tests: tests/anim/test_stance.cpp.
#include "anim/hand_pose.h"
#include "anim/limb_guard.h"
#include "anim/skeleton_def.h"
#include "anim/types.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vibe::anim::stance {

// What an arm does. "On" and "off" in the table are the arm over the leg that carries and the other one.
enum class Arm : uint8_t {
    Hang,           // by the side, the palm to the thigh
    Clip,           // as the clip underneath has it (somebody who speaks)
    Pocket,         // in the trouser pocket, all of it
    PocketThumb,    // ... the thumb outside
    Hook,           // the thumb in the pocket or the belt, the fingers down the front of the hip
    Hip,            // on the hip, the thumb behind
    HipBack,        // on the back of the hip, the thumb before
    BackPocket,
    Behind,         // the hand in or round the other one, behind (both arms)
    Low,            // before the lap, one hand over the other (both arms)
    LowHold,        // ... round the other wrist
    Belly,          // the hands together at the navel (both arms)
    Under,          // arms folded: the lower one, its hand under the other arm
    Over,           // arms folded: the upper one, its hand on the other arm
    HoldElbow,      // across the front, round the other arm just below the elbow
    HoldArm,        // ... higher, on the upper arm
    Chin,           // at the chin
    Prop,           // across the front, under the elbow of the arm at the chin
    Flat,           // flat on the belly
    Vest,           // tucked in at the side of the chest, the fingers behind the edge of a soldier's vest
    Strap,          // high on the vest's shoulder strap, the elbow down beside the ribs
    Count
};
constexpr int kArms = int(Arm::Count);
const char* name_of(Arm a);
// What the hand keeps to while the trunk breathes and the head looks round (stance_layer.cpp).
enum class Anchor : uint8_t { None, Pelvis, Chest, Head };
Anchor anchor_of(Arm a);
inline bool free_arm(Arm a) { return a == Arm::Hang || a == Arm::Clip; }
inline bool holds_arm(Arm a) { return a == Arm::HoldElbow || a == Arm::HoldArm || a == Arm::LowHold; }      // (the other one: it stays where it is)

// Who a posture is for (bits; the caller's choice).
enum Who : uint32_t {
    kTidy    = 1u << 0,      // fits a uniform on duty
    kCasual  = 1u << 1,      // not in uniform
    kMan     = 1u << 2,      // mostly seen with men
    kWoman   = 1u << 3,
    kPockets = 1u << 4,      // needs trouser pockets
    kListen  = 1u << 5,      // somebody who listens may stand so
    kOld     = 1u << 6,
    kCold    = 1u << 7,      // cold, or ill at ease
    kPhone   = 1u << 8,      // the arm over the free leg holds a phone before him
    kKit     = 1u << 9,      // needs a soldier's vest

};

// What the hands do there meanwhile (2027-01-01; the owner of the small gestures as they were: "look at those hands and fingers. Look like
// zombies" - they hung bent before the belly and met nothing). Only a hand that LIES on something does any of this:
//   Tug    the hand round the other wrist draws the cuff straight, twice        Rub    the hand on the other arm goes up and down it
//   Thumb  the hands lie together and the upper one's thumb strokes the other
enum class Stir : uint8_t { None, Tug, Rub, Thumb };
struct Stirred { float along = 0.0f, curl = 0.0f, thumb = 0.0f; };      // metres down the arm it lies on (+ to the hand); the fingers tighter, the thumb across (radians)
Stirred stirred(Stir s, float t);                                       // `t`: seconds since the hand got there

struct Stance {
    std::string name;
    Stir stir = Stir::None;
    uint32_t who = 0;
    float often = 1.0f;                        // how often, against the others
    // the legs (metres, radians). `on` 0: both carry; 1: one leg carries all but a tenth
    float on = 1.0f, apart = 0.18f, ahead = 0.08f, toe_on = 0.10f, toe_off = 0.24f, heel = 0.0f, bend = 0.07f;
    // the trunk: the pelvis' drop on the free side and its turn, leaning back (+), leaning over the leg that carries, a rounded back,
    // the shoulders up, and forward
    float hip = 0.08f, turn = 0.05f, lean = 0.0f, over = 0.0f, slouch = 0.0f, shrug = 0.0f, round = 0.0f;
    float look_yaw = 0.0f, look_pitch = 0.0f, tilt = 0.0f;      // the head: yaw + toward the free side, pitch + up, tilt + toward the leg that carries
    Arm   arm_on = Arm::Hang, arm_off = Arm::Hang;
    float out_on = 0.0f, out_off = 0.0f;                          // an arm's elbow further out than it would be (radians)
};

struct Table {
    std::vector<Stance> rows;
    bool ok() const { return !rows.empty(); }
    int  find(std::string_view name) const;
};
// "legs <name> <key=value ...>" and "stance <name> legs=<name> on=<arm> off=<arm> who=<word,word> [key=value ...]"; centimetres and degrees.
bool parse(std::string_view text, Table& out, std::string* why = nullptr);

// THE TRUNK AS IT IS DRESSED: how far the cloth stands from the body's axis, all round and at every height from the top of the thighs to the
// neck, measured on the outfit's own mesh at rest. A hand on a hip lies ON the jacket; the guard's shapes know only the body under it.
struct Hull {
    static constexpr int kHigh = 40, kRound = 32;
    static constexpr float kStep = 0.02f;
    float y0 = 0.0f, x = 0.0f, z = 0.0f;       // the lowest ring's height; the axis
    float r[kHigh][kRound]{};                   // metres; the first from the right (+x), toward the front (-z)
    bool ok = false;
};
// `bone`: each vertex's strongest joint (>= the skeleton's count: not the body's - left out). `rest`: this body's joints.
void measure(std::span<const glm::vec3> pos, std::span<const uint8_t> bone, std::span<const uint32_t> index, std::span<const glm::vec3> rest, const Rig& rig, Hull& out);

// THE HEAD AND THE NECK, the same way: how far the skin stands from an upright axis through them, from the root of the neck to the crown. What a hand
// at the back of the neck or in the hair lies on.
struct Skull {
    static constexpr int kHigh = 17, kRound = 24;
    static constexpr float kStep = 0.02f;
    float y0 = 0.0f, x = 0.0f, z = 0.0f;       // the lowest ring's height; the axis
    float r[kHigh][kRound]{};
    bool ok = false;
};
void measure_head(std::span<const glm::vec3> pos, std::span<const uint8_t> bone, std::span<const glm::vec3> rest, const Rig& rig, Skull& out);

// One body: its joints at rest in the skeleton's order (empty: the skeleton's own) and its flesh (null: a middling body's).
struct Body {
    const SkeletonDef* skel = nullptr;
    const Rig* rig = nullptr;
    std::span<const glm::vec3> rest;
    const limb::Body* flesh = nullptr;
    const Hull* hull = nullptr;                // ... and its clothes (null: none known)
    const Skull* skull = nullptr;              // ... and its head (null: a middling one)
};
// How one person differs: everybody has his own width of stance, turn of the feet, hang of the arms.
struct Own {
    float apart = 0.0f, toe_l = 0.0f, toe_r = 0.0f, out = 0.0f, bend = 0.0f, slouch = 0.0f, tilt = 0.0f, yaw = 0.0f, elbow = 0.0f;
};
Own own_of(uint32_t who);

struct Posed {
    std::vector<Transform> local;              // the skeleton's joints: turns in the parent's frame; the hips' place as the animator's
    glm::vec3 ankle[2]{};                      // on THIS body, model space
    float     yaw[2]{};                         // the feet's turn (radians, + to the right)
    float     pitch[2]{};                       // the heel raised
    glm::vec3 hips{0.0f};                       // the hip joint's place on this body
    Arm       arm[2] = { Arm::Hang, Arm::Hang };
    HandPose  fingers[2]{};
    float     load[2] = { 0.5f, 0.5f };         // the weight on each foot
    glm::vec3 mass{0.0f};                       // the centre of mass
    bool      ok = false;
};
// `left`: the left leg carries (the row's "on"). `clip`: the pose under it, for Arm::Clip (may be null).
void solve(const Body& b, const Stance& s, bool left, const Own& own, const std::vector<Transform>* clip, Posed& out);

// The same legs again with the hips at `hips` and turned `hips_r` (model space): the two legs bent to `ankle`, the feet turned. What a change of posture uses, every frame.
void legs(const Body& b, std::vector<Transform>& local, glm::vec3 hips, const glm::quat& hips_r, const glm::vec3 ankle[2], const float yaw[2], const float pitch[2]);
// Where this body's ankles and hips are in a pose (the feet's turn about the vertical, and how far the heel is up).
void feet_of(const Body& b, const std::vector<Transform>& local, glm::vec3 ankle[2], float yaw[2], float pitch[2], glm::vec3& hips, glm::quat& hips_r);

// ONE HAND SOMEWHERE, FROM WHATEVER POSE THE BODY IS IN (2027-01-01; the owner of a man rubbing his neck: "the arm posture is off ... can't we have
// proper ones for everything"). The gestures of life_layers.cpp each had a place for the WRIST and a guess for the elbow: the shoulder stayed down,
// the hand went straight on along the forearm and met nothing. Now the palm or the finger tips are put on this body's own skin, turned as a hand
// lies there, the wrist and the elbow follow from that, and the shoulder goes up with an arm that is raised (a third of the way, as shoulders do).
enum class Spot : uint8_t {
    Nape,      // the palm round the back of the neck, the elbow up and ahead
    Scalp,     // the finger tips in the hair, behind the crown's side
    Chin,      // curled fingers under the chin
    Chest,     // flat on the front of the shirt
    Watch,     // the forearm level before the chest, the back of the wrist to the eyes
    Speak,     // an open hand before the body, the palm inward and up
    Offer,     // ... the palm up: "there you are"
    Point,     // the arm out at Ask::at
    Wave,
};
struct Aim { Spot spot = Spot::Nape; glm::vec3 by{0.0f}; glm::vec3 at{0.0f}; };      // by: moved so far (metres: to the arm's own side, up, ahead - on the neck and the head: round, up, off); at: Point's, model space
struct Reached { glm::quat turn[4]; glm::vec3 shoulder{0.0f}, elbow{0.0f}, wrist{0.0f}, palm{0.0f}, face{0.0f}, ahead{0.0f}; };      // the four joints' turns in their parents' frames (shoulder blade, upper arm, forearm, hand); where they are on THIS body, the way the palm looks and the fingers go
bool reach(const Body& b, const std::vector<Transform>& local, int side, const Aim& aim, Reached& out);
// How far a point is out of this person's skin at the neck or the head, in that pose (tests, pictures).
float off_head(const Body& b, const std::vector<Transform>& local, glm::vec3 p);

// The fingers of a hand at `a`, with this person's own small differences and a slow stir.
HandPose fingers(Arm a, uint32_t who, int side, float time);

}  // namespace vibe::anim::stance
