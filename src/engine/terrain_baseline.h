#pragma once
// The ground's heights before anything was sculpted, roads cut or craters blown: the ray-marched terrain has the formula in
// its shader and gets only "now - baseline" (terrain_textures.cpp). Nearly everywhere the two are the same number, so a whole
// second map (64 MB) was kept for a few per cent of the ground. Kept here: the tiles in which they differ. A tile that is
// not here has the heights of now - so whoever changes heights says so FIRST (before_edit), and the tile is kept as it was.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace vibe {

class TerrainBaseline {
public:
    static constexpr int kTile = 32;

    // `base`, against the heights of now; both w x w.
    void take(const std::vector<float>& base, const std::vector<float>& now, int w) {
        clear();
        if (w <= 0 || base.size() != size_t(w) * w || now.size() != base.size()) return;
        w_ = w;
        n_ = (w + kTile - 1) / kTile;
        tiles_.resize(size_t(n_) * n_);
        for (int tz = 0; tz < n_; ++tz)
            for (int tx = 0; tx < n_; ++tx) {
                bool same = true;
                for (int z = tz * kTile; same && z < (std::min)(w, (tz + 1) * kTile); ++z) {
                    const size_t a = size_t(z) * w + size_t(tx) * kTile;
                    same = std::equal(base.begin() + std::ptrdiff_t(a), base.begin() + std::ptrdiff_t(a + size_t((std::min)(kTile, w - tx * kTile))),
                                      now.begin() + std::ptrdiff_t(a));
                }
                if (!same) keep(tx, tz, base);
            }
    }
    void clear() { tiles_.clear(); w_ = n_ = 0; kept_ = 0; }
    bool fits(const std::vector<float>& now) const { return w_ > 0 && now.size() == size_t(w_) * w_; }

    // Heights in x0..x1, z0..z1 (inclusive) are about to change.
    void before_edit(const std::vector<float>& now, int x0, int z0, int x1, int z1) {
        if (!fits(now)) return;
        x0 = (std::max)(x0, 0); z0 = (std::max)(z0, 0);
        x1 = (std::min)(x1, w_ - 1); z1 = (std::min)(z1, w_ - 1);
        for (int tz = z0 / kTile; z0 <= z1 && tz <= z1 / kTile; ++tz)
            for (int tx = x0 / kTile; x0 <= x1 && tx <= x1 / kTile; ++tx)
                if (!tiles_[size_t(tz) * n_ + tx]) keep(tx, tz, now);
    }
    // The baseline at index i of the map; `now`: the height there now.
    float at(size_t i, float now) const {
        const int x = int(i % size_t(w_)), z = int(i / size_t(w_));
        const auto& t = tiles_[size_t(z / kTile) * n_ + size_t(x / kTile)];
        return t ? t[size_t(z % kTile) * kTile + size_t(x % kTile)] : now;
    }
    size_t bytes() const { return size_t(kept_) * kTile * kTile * sizeof(float) + tiles_.size() * sizeof(tiles_[0]); }

private:
    void keep(int tx, int tz, const std::vector<float>& from) {
        auto& t = tiles_[size_t(tz) * n_ + tx];
        t = std::make_unique<float[]>(size_t(kTile) * kTile);
        for (int z = 0; z < kTile && tz * kTile + z < w_; ++z)
            for (int x = 0; x < kTile && tx * kTile + x < w_; ++x)
                t[size_t(z) * kTile + x] = from[size_t(tz * kTile + z) * w_ + size_t(tx * kTile + x)];
        ++kept_;
    }
    std::vector<std::unique_ptr<float[]>> tiles_;
    int w_ = 0, n_ = 0, kept_ = 0;
};

}  // namespace vibe
