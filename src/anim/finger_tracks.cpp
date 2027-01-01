#include "anim/finger_tracks.h"
#include "anim/binary_io.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace vibe::anim {
namespace {
constexpr size_t kHand = 19;   // four curls of three joints, four spreads, three thumb controls
constexpr size_t kFrame = 2 * kHand;
constexpr size_t kMaxBytes = 32 * 1024 * 1024;
}

uint64_t FingerTracks::take_id(std::span<const uint8_t> blob) {
    uint64_t id = 14695981039346656037ull;
    for (uint8_t b : blob) id = (id ^ b) * 1099511628211ull;
    return id;
}

bool FingerTracks::load(const char* path, const AnimAsset& asset) {
    *this = {};
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const auto n = std::streamoff(f.tellg());
    if (n <= 0 || n > std::streamoff(kMaxBytes)) return false;
    std::vector<uint8_t> data(static_cast<size_t>(n));
    f.seekg(0);
    return f.read(reinterpret_cast<char*>(data.data()), n) && read(data, asset);
}

bool FingerTracks::read(std::span<const uint8_t> data, const AnimAsset& asset) {
    *this = {};
    if (data.size() < 24 || data.size() > kMaxBytes || asset.clips.size() != asset.clip_blobs.size()) return false;
    const auto body = data.first(data.size() - sizeof(uint64_t));
    ByteReader checksum(data.data() + body.size(), sizeof(uint64_t));
    if (checksum.pod<uint64_t>() != take_id(body)) return false;
    ByteReader r(body.data(), body.size());
    char magic[4];
    r.raw(magic, 4);
    if (std::memcmp(magic, "FNG1", 4) != 0 || r.pod<uint64_t>() != asset.skeleton.rig_id()) return false;
    const auto count = r.pod<uint32_t>();
    if (!count || count > 4096) return false;
    FingerTracks tmp;
    tmp.tracks_.resize(asset.clips.size());
    for (uint32_t i = 0; i < count; ++i) {
        const auto name = r.str();
        const auto id = r.pod<uint64_t>();
        const float duration = r.pod<float>();
        const auto frames = r.pod<uint32_t>();
        if (!r.ok || name.empty() || name.size() > 255 || !(duration >= 0.033f && duration <= 600.0f) ||
            frames < 2 || frames > 18001 || frames > r.left() / kFrame) return false;
        const int clip = asset.find_clip(name);
        const size_t start = tmp.data_.size();
        tmp.data_.resize(start + frames * kFrame);
        r.raw(tmp.data_.data() + start, frames * kFrame);
        // A missing extension pack or one recooked take must not knock out the other clips.
        if (clip < 0 || asset.clips[clip].duration != duration || take_id(asset.clip_blobs[clip]) != id) {
            tmp.data_.resize(start);
            continue;
        }
        Track& track = tmp.tracks_[clip];
        if (track.frames) return false;
        track = {start, frames, float(frames - 1) / duration};
    }
    if (!r.ok || r.left() || tmp.empty()) return false;
    *this = std::move(tmp);
    return true;
}

bool FingerTracks::sample(ClipId clip, float seconds, int side, bool mirror, HandPose& out) const {
    if (size_t(clip) >= tracks_.size() || unsigned(side) > 1 || !std::isfinite(seconds)) return false;
    const Track& t = tracks_[clip];
    if (!t.frames) return false;
    const float frame = std::clamp(seconds * t.rate, 0.0f, float(t.frames - 1));
    const auto i = std::min(uint32_t(frame), t.frames - 2);
    const float f = frame - float(i);
    // Anatomical turns use the same sign on either hand. Mirror swaps the two streams only.
    const auto* p = data_.data() + t.offset + i * kFrame + (side ^ int(mirror)) * kHand;
    auto angle = [&](float lo, float hi) {
        const float a = float(*p), b = float(p[kFrame]);
        ++p;
        return std::clamp((a + (b - a) * f - 48.0f) * (1.0f / 128.0f), lo, hi);
    };
    out = {};
    for (auto& finger : out.curl) for (float& v : finger) v = angle(-0.10f, 1.55f);
    for (float& v : out.spread) v = angle(-0.22f, 0.22f);
    for (float& v : out.thumb) v = angle(-0.10f, 1.15f);
    return true;
}
}  // namespace vibe::anim
