#pragma once
// Builds the motion-matching database from raw clips (offline only): features, frame
// metadata, clip ranges with their exclusion zones, and the flights found in jump clips.
#include "anim/asset.h"
#include "anim/motion_db.h"
#include "anim/offline/raw_clip.h"

#include <functional>

namespace vibe::anim::offline {

struct MotionBuildParams {
    float horizons[MotionSchema::kHorizons] = { 1.0f / 3.0f, 2.0f / 3.0f, 1.0f };   // seconds ahead
    float group_weight[kFeatureGroups] = { 0.75f, 1.0f, 1.0f, 1.0f, 1.5f };
    int   head_frames = 2;              // frames at a clip's start that are never jumped to
    float min_jump_rise = 0.055f;       // metres the hips must rise for a flight to count
    int   min_flight_frames = 4;
    float landing_frames_s = 0.47f;     // frames kept after a landing (its recovery)
};

// The builder with everything filled in (the tests look at it directly).
bool build_motion_features(const SkeletonDef& skel, const std::vector<RawClip>& clips, const MotionBuildParams& p,
                           MotionDatabaseBuilder& out, std::string* why = nullptr);
// ... and serialised into an asset's motion block.
bool build_motion_database(const SkeletonDef& skel, const std::vector<RawClip>& clips, const MotionBuildParams& p,
                           std::vector<uint8_t>& blob, const std::function<void(const std::string&)>& log,
                           std::string* why = nullptr);

// APPENDING CLIPS TO A COOKED ASSET (2026-12-12, agent "locodata"; was build_lafan_asset's own code): `out` = `base` with `blobs`
// appended as clips after the base's (every base clip keeps its index), and its motion database rebuilt from the base's
// stored features (de-normalised) - only the base ranges `keep_base(range, its clip)` accepts (empty: all) - plus the
// features of `raw`; `extra_tags(range)` is or-ed into each new range's tags (empty: none). raw[i] goes with blobs[i].
struct AppendStats {
    size_t frames_before = 0, frames_after = 0;
    int    jumps = 0;
    float  cruise[3] = {};       // the result's standing cruise speeds: forward, sideways, backward
    int    extended = 0;         // steady locomotion pieces whose path beyond their end was written (extend_end_futures)
};
// (2026-12-12, "gait4") the path features of a steady locomotion piece's last second go on beyond its end at the pace and the
// way it ends with (they stopped at its last frame); the number of pieces. Run by append_to_asset (the backbone and LaFAN1 cooks).
// (2026-12-13) from range `first_range` on: the strafe cook extends only its own ranges (append_to_asset extend_base false) - the
// shipped database's base ranges are not extended (cooked before this existed), and extending them changed the plain sprint.
int extend_end_futures(MotionDatabaseBuilder& b, size_t first_range = 0);
bool append_to_asset(const AnimAsset& base, const std::vector<RawClip>& raw, std::vector<std::vector<uint8_t>>& blobs,
                     const std::function<bool(const MotionRange&, const ClipInfo&)>& keep_base,
                     const std::function<uint32_t(const MotionRange&)>& extra_tags, AnimAsset& out, AppendStats* st = nullptr,
                     std::string* why = nullptr, bool extend_base = true);

}  // namespace vibe::anim::offline
