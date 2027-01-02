#pragma once
// Optional, cooked finger motion. One shared table, indexed by runtime clip id. Never moves a wrist.
#include "anim/asset.h"
#include "anim/hand_pose.h"

namespace vibe::anim {

class FingerTracks {
public:
    // The compressed take must match, even if a replacement kept its name and duration.
    static uint64_t take_id(std::span<const uint8_t> blob);
    bool load(const char* path, const AnimAsset& asset);
    bool read(std::span<const uint8_t> data, const AnimAsset& asset);
    bool sample(ClipId clip, float seconds, int side, bool mirror, HandPose& out) const;
    size_t bytes() const { return data_.size(); }
    bool empty() const { return data_.empty(); }

private:
    struct Track {
        size_t offset = 0;
        uint32_t frames = 0;
        float rate = 0.0f;
    };
    std::vector<Track> tracks_;
    std::vector<uint8_t> data_;
};

}  // namespace vibe::anim
