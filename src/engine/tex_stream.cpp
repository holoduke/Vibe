// Texture streaming: the rule (see tex_stream.h).
#include "engine/tex_stream.h"

#include "engine/tex_pack.h"

#include <algorithm>
#include <cmath>

namespace vibe::texstream {

uint64_t bytes_from(const Item& it, int level) {
    const uint32_t l = uint32_t(std::clamp(level, 0, int(it.mips)));
    return uint64_t(texpack::mip_offset(it.w, it.h, it.mips, it.format) - texpack::mip_offset(it.w, it.h, l, it.format)) * it.layers;
}

int tail_level(uint32_t w, uint32_t h, uint32_t mips, uint32_t tail_dim) {
    int l = 0;
    while (l + 1 < int(mips) && std::max(w >> l, h >> l) > tail_dim) ++l;
    return l;
}

float lod_for(float dist, float pix_angle, float uv_per_m, uint32_t tex_w, float sampler_bias, float aniso_levels) {
    const float texels_per_pixel = std::max(dist, 0.02f) * pix_angle * std::max(uv_per_m, 1e-4f) * float(tex_w);
    return std::log2(std::max(texels_per_pixel, 1e-6f)) + sampler_bias - aniso_levels;
}

namespace {
int wanted_level(const Item& it, const Config& cfg, float margin) {
    if (it.pinned) return 0;
    if (it.want >= kNobody) return it.tail;
    const int l = int(std::floor(it.want + float(cfg.quality_bias) - margin));
    return std::clamp(l, 0, it.tail);
}
// current top, a raise under way counted as done
int effective(const Item& it) { return it.target >= 0 ? std::min(it.target, it.resident) : it.resident; }
}  // namespace

int Planner::goal(const Item& it) const { return std::min(it.tail, wanted_level(it, cfg, 0.0f) + pressure); }

uint64_t Planner::resident_bytes(const std::vector<Item>& items) {
    uint64_t s = 0;
    for (const Item& it : items) s += bytes_from(it, effective(it));
    return s;
}

std::vector<Action> Planner::plan(std::vector<Item>& items, double now, int jobs_running) {
    std::vector<Action> out;
    // ---- pressure: the fewest levels everything gives up so that what is asked for fits ----
    {
        // A 16384 texture has at most 14 removable levels. A chain's
        // byte sizes depend on its format and dimensions, never the view.
        constexpr int max_pressure = 14;
        uint64_t costs[max_pressure + 1]{};
        chains_.resize(items.size());
        for (size_t i = 0; i < items.size(); ++i) {
            const Item& it = items[i];
            auto& chain = chains_[i];
            auto& bytes = chain.bytes;
            if (chain.w != it.w || chain.h != it.h || chain.format != it.format || chain.layers != it.layers || bytes.size() != it.mips + 1) {
                chain.w = it.w;
                chain.h = it.h;
                chain.format = it.format;
                chain.layers = it.layers;
                bytes.resize(it.mips + 1);
                bytes[it.mips] = 0;
                for (uint32_t m = it.mips; m > 0; --m)
                    bytes[m-1] = bytes[m] + uint64_t(texpack::mip_bytes(it.w, it.h, m-1, it.format)) * it.layers;
            }
            const int goal = wanted_level(it, cfg, 0.0f);
            costs[0] += bytes[goal];
            for (int step = 1; step <= std::min(max_pressure, it.tail - goal); ++step)
                costs[step] += bytes[goal + step - 1] - bytes[goal + step];
        }
        // Subtract only the savings above the mandatory tail.
        for (int i = 1; i <= max_pressure; ++i) costs[i] = costs[i - 1] - costs[i];
        int need = 0;
        while (need < max_pressure && costs[need] > cfg.budget_bytes) ++need;
        const auto refill = uint64_t(double(cfg.budget_bytes) * double(cfg.fill));
        pressure = std::clamp(pressure, need, max_pressure);
        while (pressure > need && costs[pressure - 1] <= refill) --pressure;
    }
    // ---- which levels are still needed (with the margin: a drop wants a clear distance) ----
    struct Drop { int item, level; uint64_t frees; bool due; };
    std::vector<Drop> drops;
    struct Raise { int item, level; float want; };
    std::vector<Raise> raises;
    uint64_t cur = 0, freed_pending = 0;
    for (int i = 0; i < int(items.size()); ++i) {
        Item& it = items[size_t(i)];
        if (!it.seen) { it.seen = true; it.justified_at = now; it.window_goal = it.tail; }
        const int g = goal(it);
        const int g_drop = std::min(it.tail, wanted_level(it, cfg, cfg.lod_margin) + pressure);
        if (g_drop <= it.resident) { it.justified_at = now; it.window_goal = it.tail; }
        else it.window_goal = std::min(it.window_goal, g_drop);
        const auto& bytes = chains_[i].bytes;
        const uint64_t have = bytes[effective(it)];
        cur += have;
        if (it.target >= 0) {
            // Reserve in-flight raises immediately. Pending drops prevent
            // duplicate evictions but cannot fund an upload until they land.
            if (it.target > it.resident) freed_pending += have - bytes[it.target];
            continue;
        }
        if (g < it.resident) raises.push_back({ i, g, it.want });
        else if (g_drop > it.resident) {
            const int to = std::max(it.window_goal, it.resident + 1);
            drops.push_back({ i, std::min(to, it.tail), have - bytes[std::min(to, it.tail)],
                              now - it.justified_at >= double(cfg.drop_after_s) });
        }
    }
    int slots = std::max(0, cfg.max_jobs - jobs_running);
    if (!slots || (drops.empty() && raises.empty())) return out;
    auto give = [&](int item, int level, bool raise) {
        Item& it = items[size_t(item)];
        const auto& bytes = chains_[item].bytes;
        const uint64_t before = bytes[effective(it)];
        it.target = level;
        const uint64_t after = raise ? bytes[level] : before;      // (a drop frees its memory when it is in)
        cur = cur - before + after;
        out.push_back({ item, level, raise });
        --slots;
    };
    std::sort(drops.begin(), drops.end(), [](const Drop& a, const Drop& b) {
        return a.frees != b.frees ? a.frees > b.frees : a.item < b.item;
    });
    size_t next_drop = 0;
    auto evict = [&] {
        const auto& d = drops[next_drop++];
        give(d.item, d.level, false);
        freed_pending += d.frees;
    };
    while (slots && next_drop < drops.size() && cur - freed_pending > cfg.budget_bytes) evict();
    // raises: most missing levels first, then the nearest need
    std::sort(raises.begin(), raises.end(), [&](const Raise& a, const Raise& b) {
        const int da = items[size_t(a.item)].resident - a.level, db = items[size_t(b.item)].resident - b.level;
        if (da != db) return da > db;
        if (a.want != b.want) return a.want < b.want;
        return a.item < b.item;
    });
    for (const Raise& r : raises) {
        if (slots <= 0) break;
        Item& it = items[size_t(r.item)];
        const auto& bytes = chains_[r.item].bytes;
        const uint64_t have = bytes[it.resident];
        int level = r.level;
        // (the new image lives beside the old one until the swap, but the old one is freed a few
        //  frames later: the budget counts the state after the swap)
        while (level < it.resident && cur - have + bytes[level] > cfg.budget_bytes) {
            const auto need = cur - have + bytes[level];
            if (need - freed_pending <= cfg.budget_bytes) break;
            if (next_drop < drops.size()) {
                evict(); // ask for the sharper level again after this drop lands
                break;
            }
            ++level;                        // nothing to let go: a coarser level that fits
        }
        if (level < it.resident && cur - have + bytes[level] <= cfg.budget_bytes && slots > 0) give(r.item, level, true);
    }
    // drops whose delay has passed
    for (size_t k = next_drop; k < drops.size() && slots > 0; ++k)
        if (drops[k].due) give(drops[k].item, drops[k].level, false);
    return out;
}

}  // namespace vibe::texstream
