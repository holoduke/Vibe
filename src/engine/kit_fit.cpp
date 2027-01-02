// A SOLDIER'S KIT THAT FITS: kit_fit.h.
#include "engine/kit_fit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace vibe::kit_fit {
namespace {
constexpr float kLow = 0.98f, kRow = 0.03f, kPi = 3.14159265f;
constexpr int   kRows = 20, kRound = 32;
using Map = std::array<std::array<float, kRound>, kRows>;      // how far out a surface lies, by height and all round the trunk

// (the kit's own tile of the wardrobe, people.glsl "A SOLDIER'S VEST"; the vest lies in the middle of it)
bool own(const Vertex& p) { return p.uv.x >= 104.0f && p.uv.x < 108.0f; }
bool kit(const Vertex& p) { return own(p) && p.uv.x >= 104.375f && p.uv.x < 104.5f && p.uv.y >= 0.75f && p.uv.y < 0.875f; }
bool vest_cloth(const Vertex& p) { const float u = (p.uv.x - 104.375f) * 8.0f; return kit(p) && u > 0.27f && u < 0.72f; }

struct Polar { float r, turn; };
Polar polar(const glm::vec3& p, float mid) {
    const float t = std::atan2(p.x, -(p.z - mid)) / (2.0f * kPi);      // (0: in front)
    return { std::hypot(p.x, p.z - mid), (t - std::floor(t)) * float(kRound) };
}

void fill(Map& m) {      // what nothing was seen of: as what is round it
    for (int round = 0; round < 40; ++round) {
        Map next = m;
        bool any = false;
        for (int y = 0; y < kRows; ++y) for (int x = 0; x < kRound; ++x) {
            if (m[y][x] >= 0.0f) continue;
            any = true;
            float sum = 0.0f; int n = 0;
            for (const float o : { m[y][(x + 1) % kRound], m[y][(x + kRound - 1) % kRound], m[std::max(y - 1, 0)][x], m[std::min(y + 1, kRows - 1)][x] }) if (o >= 0.0f) { sum += o; ++n; }
            if (n) next[y][x] = sum / float(n);
        }
        m = next;
        if (!any) return;
    }
}

Map soft(const Map& m) {
    Map out{};
    for (int y = 0; y < kRows; ++y) for (int x = 0; x < kRound; ++x) {
        float sum = 0.0f, n = 0.0f;
        for (int b = -2; b <= 2; ++b) for (int a = -2; a <= 2; ++a) {
            const float w = std::exp(-float(a * a + b * b) / 1.6f);
            sum += w * m[std::clamp(y + b, 0, kRows - 1)][(x + a + kRound) % kRound]; n += w;
        }
        out[y][x] = sum / n;
    }
    return out;
}

float at(const Map& m, float height, float turn) {
    const float y = std::clamp((height - kLow) / kRow - 0.5f, 0.0f, float(kRows) - 1.001f), x = turn - 0.5f;
    const int   yi = int(y), xi = int(std::floor(x));
    const float fy = y - float(yi), fx = x - float(xi);
    const auto  c = [&](int b, int a) { return m[b][(a + kRound) % kRound]; };
    return glm::mix(glm::mix(c(yi, xi), c(yi, xi + 1), fx), glm::mix(c(yi + 1, xi), c(yi + 1, xi + 1), fx), fy);
}
}

int own_picture(std::vector<Vertex>& v) {
    struct Tile { int x, y; };
    static constexpr Tile kLong{ 5, 2 }, kThree{ 6, 3 }, kPushed{ 0, 6 }, kCuffs{ 4, 8 };
    constexpr float kTop = 4.0f * 18.0f;      // (region 18: a top; u and v both in eighths of the wardrobe's width)
    for (const Tile t : { kLong, kThree, kPushed }) {
        const auto in = [&](const Vertex& p) { const float x = (p.uv.x - kTop) * 8.0f - float(t.x), y = p.uv.y * 8.0f - float(t.y); return x >= 0.0f && x < 1.0f && y >= 0.0f && y < 1.0f; };
        float left = 1.0f; int n = 0;
        for (const Vertex& p : v) if (in(p)) { left = std::min(left, (p.uv.x - kTop) * 8.0f - float(t.x)); ++n; }
        if (n < 200) continue;
        const bool narrow = left > 0.075f;      // (its first piece begins at 0.087, the straight cut's at 0.041 - 0.055)
        if (narrow == (t.x == kLong.x)) return 0;
        const Tile to = narrow ? (t.x == kThree.x ? kLong : kCuffs) : kPushed;
        for (Vertex& p : v) {
            if (!in(p)) continue;
            float x = (p.uv.x - kTop) * 8.0f - float(t.x), y = p.uv.y * 8.0f - float(t.y); Tile on = to;
            if (!narrow && y < 0.43f && x < 0.72f) {      // (long sleeves of the straight cut have no picture at all: laid into the narrow cut's)
                x = x < 0.40f ? 0.110f + (x - 0.089f) * 0.70f : 0.513f + (x - 0.453f) * 0.66f; y = 0.042f + (y - 0.022f) * 0.79f; on = kLong;
            }
            p.uv = { kTop + (float(on.x) + x) / 8.0f, (float(on.y) + y) / 8.0f };
        }
        return narrow ? 1 : 2;
    }
    return 0;
}

int fit(std::vector<Vertex>& v, std::vector<uint32_t>& indices, float scale) {
    std::vector<uint32_t> vest, pouch, helmet;
    for (uint32_t i = 0; i < v.size(); ++i) {
        if (!kit(v[i])) continue;
        const float y = v[i].position.y / scale;
        if (y > 1.785f) helmet.push_back(i);
        else if (y < 1.64f && y > 1.0f) (vest_cloth(v[i]) ? vest : pouch).push_back(i);
    }
    if (vest.size() < 30 || helmet.size() < 30) return 0;

    // ---- the jacket under it, without its sleeves
    const auto jacket = [&](uint32_t i) { return own(v[i]) && !kit(v[i]); };
    std::vector<glm::vec3> seen;
    std::vector<float> depth;
    for (size_t f = 0; f + 2 < indices.size(); f += 3) {
        if (!jacket(indices[f]) || !jacket(indices[f + 1]) || !jacket(indices[f + 2])) continue;
        const glm::vec3 a = v[indices[f]].position / scale, b = v[indices[f + 1]].position / scale, c = v[indices[f + 2]].position / scale;
        if (std::max({ a.y, b.y, c.y }) < kLow || std::min({ a.y, b.y, c.y }) > kLow + kRow * float(kRows)) continue;
        constexpr int kSteps = 6;
        for (int s = 0; s <= kSteps; ++s) for (int t = 0; s + t <= kSteps; ++t) {
            const glm::vec3 p = a + (b - a) * (float(s) / kSteps) + (c - a) * (float(t) / kSteps);
            if (p.y <= kLow || p.y >= kLow + kRow * float(kRows) || std::abs(p.x) > 0.222f - 0.10f * glm::smoothstep(1.30f, 1.46f, p.y)) continue;
            seen.push_back(p); depth.push_back(p.z);
        }
    }
    if (seen.size() < 200) return 0;
    std::nth_element(depth.begin(), depth.begin() + ptrdiff_t(depth.size() / 2), depth.end());
    const float mid = depth[depth.size() / 2];
    std::array<std::vector<float>, size_t(kRows) * kRound> bins;
    for (const glm::vec3& p : seen) {
        const Polar q = polar(p, mid);
        bins[size_t(std::clamp(int((p.y - kLow) / kRow), 0, kRows - 1)) * kRound + size_t(int(q.turn) % kRound)].push_back(q.r);
    }
    Map under{};
    for (int y = 0; y < kRows; ++y) for (int x = 0; x < kRound; ++x) {
        std::vector<float>& b = bins[size_t(y) * kRound + size_t(x)];
        under[y][x] = -1.0f;
        if (b.size() < 4) continue;
        const auto most = b.begin() + ptrdiff_t(float(b.size() - 1) * 0.94f);      // (its folds too, but for a stray point)
        std::nth_element(b.begin(), most, b.end());
        under[y][x] = *most;
    }
    fill(under);
    under = soft(under);

    // ---- the vest
    std::vector<float> in(v.size(), 0.0f);
    const auto slide = [&](uint32_t i) {
        const glm::vec3 p = v[i].position / scale;
        const Polar q = polar(p, mid);
        v[i].position += glm::vec3(p.x, 0.0f, p.z - mid) * (in[i] * scale / std::max(q.r, 1e-3f));
    };
    std::vector<glm::vec3> was(vest.size());
    for (size_t k = 0; k < vest.size(); ++k) {
        const uint32_t i = vest[k];
        const glm::vec3 p = was[k] = v[i].position / scale;
        const Polar q = polar(p, mid);
        const float base = at(under, p.y, q.turn), over = q.r - base - 0.011f, back = glm::smoothstep(0.2f, 0.7f, (p.z - mid) / std::max(q.r, 1e-3f));
        const float to = over > 0.0f ? base + 0.011f + 0.012f * (1.0f - std::exp(-over / 0.05f)) : std::max(q.r, base + 0.008f);
        in[i] = std::clamp(to - q.r, -0.09f, 0.02f) * (1.0f - glm::smoothstep(1.42f + 0.07f * back, 1.52f + 0.07f * back, p.y));      // (not where it lies over the shoulders)
    }
    // ---- the pouches: each goes as the vest behind its middle does
    const auto behind = [&](const glm::vec3& p) {      // (the middle of what the four nearest points of the vest do)
        std::array<std::pair<float, float>, 4> best;
        best.fill({ std::numeric_limits<float>::max(), 0.0f });
        for (size_t k = 0; k < vest.size(); ++k) {
            const float d = glm::dot(was[k] - p, was[k] - p);
            if (d >= best.back().first) continue;
            best.back() = { d, in[vest[k]] };
            std::sort(best.begin(), best.end());
        }
        return 0.25f * (best[0].second + best[1].second + best[2].second + best[3].second);
    };
    constexpr std::array<float, 4> kMiddle{ -0.170f, -0.075f, 0.075f, 0.165f };
    const auto which = [&](float x) { int n = 0; for (int k = 1; k < 4; ++k) if (std::abs(x - kMiddle[size_t(k)]) < std::abs(x - kMiddle[size_t(n)])) n = k; return n; };
    std::array<float, 4> rear; rear.fill(-1e3f);
    for (uint32_t i : pouch) if (const glm::vec3 p = v[i].position / scale; p.y < 1.34f) { float& z = rear[size_t(which(p.x))]; z = std::max(z, p.z); }
    std::array<float, 4> goes{};
    for (size_t k = 0; k < 4; ++k) if (rear[k] > -1e2f) goes[k] = behind({ kMiddle[k], 1.19f, rear[k] });
    for (uint32_t i : pouch) { const glm::vec3 p = v[i].position / scale; in[i] = p.y < 1.34f ? goes[size_t(which(p.x))] : behind(p); }
    for (uint32_t i : vest) slide(i);
    for (uint32_t i : pouch) slide(i);

    // ---- the helmet
    glm::vec3 lo(1e3f), hi(-1e3f);
    for (uint32_t i : helmet) { const glm::vec3 p = v[i].position / scale; lo = glm::min(lo, p); hi = glm::max(hi, p); }
    const float hz = 0.5f * (lo.z + hi.z), tall = std::max(hi.y - lo.y, 0.05f);
    for (uint32_t i : helmet) {
        const glm::vec3 p = v[i].position / scale;
        const float front = -(p.z - hz) / std::max(std::hypot(p.x, p.z - hz), 1e-3f);      // 1 in front, -1 at the neck
        const float drop = 0.002f + 0.034f * (1.0f - glm::smoothstep(0.05f, 0.80f, front)), deep = tall + 0.014f + drop;
        v[i].position = glm::vec3(p.x * 1.09f, hi.y + 0.014f - (hi.y - p.y) / tall * deep, hz + 0.004f + (p.z - hz) * 1.08f) * scale;
        const float l = glm::length(v[i].normal);
        const glm::vec3 n = v[i].normal / glm::vec3(1.09f, deep / tall, 1.08f);
        v[i].normal = n * (l / std::max(glm::length(n), 1e-6f));
    }
    // ---- the splinters of a shirt's collar
    const auto shirt = [&](uint32_t i) { return v[i].uv.x >= 72.0f && v[i].uv.x < 76.0f; };
    if (std::count_if(v.begin(), v.end(), [](const Vertex& p) { return p.uv.x >= 72.0f && p.uv.x < 76.0f; }) < 400)
        for (size_t f = 0; f + 2 < indices.size(); f += 3) if (shirt(indices[f])) indices[f + 1] = indices[f + 2] = indices[f];
    return int(vest.size() + pouch.size() + helmet.size());
}
}
