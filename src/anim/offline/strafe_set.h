#pragma once
// THE STRAFE SET (2026-12-13, agent "strafe"; docs/animation/locomotion_data.md "The strafe set"). Walking while aiming: the body
// faces the aim and the legs go any way - forward, diagonals, sideways, back - while the upper body holds the rifle (the arms
// are the aim grid's, anim/aim_grid.h, so only the legs and hips of these clips matter). A third-person shooter's structured set:
// 8 directions x walk and jog of rifle-ready loops, plus starts, stops and plants, cut to clean loops by foot.
//
// Source: text-to-motion takes (Tencent HY-Motion 1.0, generated on this PC; docs/animation/actions.md), one BVH a take, named
//   sw_<gait>_<dir>_s<seed>.bvh      gait walk | brisk | jog, dir f fr r br b bl l fl         -> loco_strafe_<gait>_<dir>_s<seed>
//   sw_start_<dir>_s<seed>.bvh, sw_stop_<dir>_s<seed>.bvh                                  -> loco_strafe_start_<dir>_s<seed> ...
//   sw_plant_<from><to>_s<seed>.bvh  (lr: left then right, fb: forward then back)          -> loco_strafe_plant_<from><to>_s<seed>
// Every clip is tagged kTagLocomotion | kTagStrafe (+ kTagTransition for starts, stops and plants): the matcher looks at them
// only while a rifle is aimed, and then only at them while the body moves (character_animator.cpp "THE STRAFE SET"); they are
// never searched mirrored (motion_db.cpp): the set has its own left and right, and a step's mirror is a flip mid-direction. The
// mirror images are cooked instead, as clips of their own (<name>m: a right sidestep mirrored is a left one).
//
// The cook per take: retarget (smplh_params), the facing turned so the take's travel is its direction exactly (a constant per
// take - a rifle stance blades the hips; a take that needs more than max_facing_fix is not that direction), the feet pinned
// (clean_foot_skate: generated stances slide), contacts by the strict rule; then the checks (speed band, the path's turn, the
// trunk's and the carrying knee's mean - take_posture, flight at a walk) and, for a loop, the stretch of 0.9 - 3 s that comes back to
// itself best by the legs' pose, the hips and the root's pace, with the same feet down at both ends.
#include "anim/asset.h"
#include "anim/offline/bandai.h"
#include "anim/offline/cook.h"
#include "anim/offline/raw_clip.h"

namespace vibe::anim::offline {

enum class StrafeKind { Loop, Start, Stop, Plant };

struct StrafeTake {
    std::string name;           // the clip's name (loco_strafe_...)
    StrafeKind  kind = StrafeKind::Loop;
    int         dir = 0;        // eighths, clockwise from ahead: 0 F, 1 FR, 2 R, 3 BR, 4 B, 5 BL, 6 L, 7 FL (a plant: the way it ends)
    int         gait = 0;       // 0 walk, 1 brisk walk, 2 jog
    uint32_t    tags = 0;
};
// A file's stem (no directory, no .bvh) -> the take; false when the name is not one of the set's.
bool strafe_take(const std::string& stem, StrafeTake& t);
// The travel direction of eighth `dir` in the facing frame, radians: 0 ahead, + to the right.
inline float strafe_dir_angle(int dir) { const float a = float(dir) * 0.785398163f; return a > 3.14159265f ? a - 6.28318531f : a; }

struct StrafeParams {
    float walk_speed[2] = { 0.45f, 2.3f };      // m/s, the loop's mean ground speed, walk and brisk walk
    float jog_speed[2] = { 1.6f, 4.2f };
    float max_facing_fix = 0.70f;               // radians (40 degrees) the facing may be turned to make the travel the direction
    float max_turn = 0.35f;                     // radians the facing may turn over a loop (a curve, not a strafe)
    float max_trunk = 18.0f;                    // degrees, the trunk's mean lean (take_posture; a rifle-ready walk leans 6 - 14)
    float max_knee = 45.0f;                     // degrees, the carrying knee's mean bend (a rifle-ready walk is low: 30 - 40; a squat is not)
    float max_walk_flight = 0.08f;              // share of a walk's frames with neither foot down (the strict contacts flicker on generated feet)
    float loop_min_s = 0.9f, loop_max_s = 3.0f; // the loop's length
    float loop_skip_s = 0.7f;                   // the take's first seconds are not looped (generated takes settle in)
    float max_seam_deg = 30.0f;                 // the worst leg joint's turn across the seam
    float loop_unroll_s = 3.0f;                 // a loop is laid end to end to at least this long (the search never enters a range's last second)
    // Jog loops (2026-12-13): generated "jogs" come out at 1.6 - 3 m/s with flight phases; with them in, the aimed walk (the game
    // caps aiming at 1.8 m/s) played a jog and slid 14.6 cm/s against 0.7 without. Off: the takes are kept on disk, not cooked.
    bool  jogs = false;
    bool  mirror_sides = true;                  // every clip that goes to a side also cooked as its mirror image (the other side), a clip of its own
};

struct StrafeReport {
    std::string name;
    float speed = 0.0f;         // m/s (the loop, or the whole take)
    float facing_fix = 0.0f;    // degrees the facing was turned
    float turn = 0.0f;          // degrees the facing turns over the clip
    float trunk = 0.0f, knee = 0.0f, bent = 0.0f;   // take_posture: mean trunk lean, carrying knee, share not upright
    float flight = 0.0f;        // share of frames with neither foot down
    float slide_raw = 0.0f;     // cm/s, the standing foot's ground speed before the feet were pinned (the generator's own slide)
    float slide = 0.0f;         // ... after
    int   first = 0, frames = 0;    // the frames kept
    float seam = 0.0f;          // degrees (a loop)
    bool  kept = false;
    std::string why;            // why it was left out
};

// The stance slide of a clip: per frame the slower ankle's ground speed while the root moves over 0.3 m/s, mean, cm/s.
float stance_slide_cms(const SkeletonDef& skel, const RawClip& c);
// The best loop of [first, end): frames a .. b (b excluded; frame b is nearly frame a). Returns b - a (0: none); `seam_deg` the
// worst leg joint's turn between frame a and b.
int find_strafe_loop(const SkeletonDef& skel, const RawClip& c, int first, int end, int min_frames, int max_frames, int* at, float* seam_deg);
// Frames a .. a + len of `c` as a loop (the seam spread over it: the last frame is the first again) laid `reps` times end to end,
// the root carried on by the loop's travel and turn; reps x len + 1 frames.
RawClip unroll_loop(const RawClip& c, int a, int len, int reps);
// The clip's mirror image (left for right, its travel too), as the runtime mirrors a pose; contacts swapped.
RawClip mirror_clip(const SkeletonDef& skel, const RawClip& c);
// Turns the clip's facing by `angle` radians (positive: to the right) about the root; the body stays where it is in the world.
void turn_facing(RawClip& c, float angle);

struct StrafeStats {
    int    takes = 0, clips = 0, frames = 0, left_out = 0;
    size_t clip_bytes = 0, db_frames_before = 0, db_frames_after = 0;
    std::vector<StrafeReport> reports;
};
// Every take in `dir` (sw_*.bvh) through the cook and the checks; the kept ones in raw / blobs.
bool cook_strafe_clips(const std::string& dir, const SkeletonDef& skel, const CompressParams& cp, const StrafeParams& sp,
                       std::vector<RawClip>& raw, std::vector<std::vector<uint8_t>>& blobs, StrafeStats& st, const CookLog& log = {},
                       std::string* why = nullptr);
// `base` + the strafe set -> `out` (appended: every base clip keeps its index; motion_build.h append_to_asset). Fails if `base`
// already has loco_strafe_ clips.
bool build_strafe_asset(const AnimAsset& base, const std::string& dir, AnimAsset& out, StrafeStats& st, const CookLog& log = {},
                        std::string* why = nullptr);

constexpr const char* kStrafeProvenance = "Tencent HY-Motion 1.0 (text to motion), generated locally - the strafe set";
constexpr const char* kStrafeLicence = "Tencent HY-Motion 1.0 Community License (territory-limited: see License.txt of the model)";

}  // namespace vibe::anim::offline
