// A FACE FROM MANY: the file, who takes what from whom, and the field of it. engine/face_mix.h.
#include "engine/face_mix.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vibe::facemix {
namespace {

glm::vec3 unpack(uint32_t v, float range) {
    const auto s = [](uint32_t x) { return float(int32_t(x << 22) >> 22); };
    return glm::vec3(s(v), s(v >> 10), s(v >> 20)) * (range / 511.0f);
}
uint32_t pack(glm::vec3 d, float range) {
    const auto s = [&](float x) { return uint32_t(int32_t(std::lround(std::clamp(x / range, -1.0f, 1.0f) * 511.0f))) & 1023u; };
    return s(d.x) | s(d.y) << 10 | s(d.z) << 20;
}
float ss(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The 27 texels round a place and their weights (a quadratic B-spline; a place left of the midline is the mirror of one right of it).
struct Stencil {
    int   at[27];
    float w[27];
    bool  turned[27];      // (beyond the midline: x the other way)
    Stencil(const Cast& c, glm::vec3 p) : Stencil({ c.nx, c.ny, c.nz }, c.lo, c.hi, p) {}
    Stencil(const Box& b, glm::vec3 p) : Stencil({ b.n[0], b.n[1], b.n[2] }, b.lo, b.hi, p) {}
    Stencil(std::array<int, 3> n, glm::vec3 lo, glm::vec3 hi, glm::vec3 p) {
        int   i[3];
        float k[3][3];
        for (int a = 0; a < 3; ++a) {
            const float t = std::clamp((p[a] - lo[a]) / (hi[a] - lo[a]), 0.0f, 1.0f) * float(n[size_t(a)] - 1);
            i[a] = int(t + 0.5f);
            const float u = t - float(i[a]);
            k[a][0] = 0.5f * (0.5f - u) * (0.5f - u); k[a][1] = 0.75f - u * u; k[a][2] = 0.5f * (0.5f + u) * (0.5f + u);
        }
        int m = 0;
        for (int z = 0; z < 3; ++z)
            for (int y = 0; y < 3; ++y)
                for (int x = 0; x < 3; ++x, ++m) {
                    const int X = i[0] + x - 1, Y = std::clamp(i[1] + y - 1, 0, n[1] - 1), Z = std::clamp(i[2] + z - 1, 0, n[2] - 1);
                    at[m] = (Z * n[1] + Y) * n[0] + std::min(std::abs(X), n[0] - 1);
                    turned[m] = X < 0;
                    w[m] = k[0][x] * k[1][y] * k[2][z];
                }
    }
    glm::vec3 of(const uint32_t* t, float range) const {
        glm::vec3 r(0.0f);
        for (int m = 0; m < 27; ++m) {
            glm::vec3 v = unpack(t[at[m]], range);
            if (turned[m]) v.x = -v.x;
            r += v * w[m];
        }
        return r;
    }
};

// A short list of heads without a trip to the heap (a recipe is asked for several times a person a frame).
struct Few {
    std::array<int, 96> at{};
    size_t n = 0;
    void add(int v) { if (n < at.size()) at[n++] = v; }
    void drop(size_t i) { for (; i + 1 < n; ++i) at[i] = at[i + 1]; if (n) --n; }
    size_t size() const { return n; }
    bool empty() const { return n == 0; }
    int operator[](size_t i) const { return at[i]; }
    const int* begin() const { return at.data(); }
    const int* end() const { return at.data() + n; }
};

glm::vec3 in_reach(glm::vec3 d, float most) {
    const float l = glm::length(d);
    return l < 1e-6f ? d : d * (most * std::tanh(l / most) / l);
}

}  // namespace

// The coefficients whose spline goes through these values (near enough: a tenth of a millimetre), packed.
void fit_spline(const Box& b, std::vector<glm::vec3>& f, std::span<uint32_t> out) {
    std::vector<glm::vec3> g(f.size());
    auto along = [&](int step, int n, auto index) {
        for (size_t i = 0; i < f.size(); ++i) {
            const int k = index(int(i));
            const glm::vec3 before = k > 0 ? f[i - size_t(step)] : step == 1 ? f[i + 1] * glm::vec3(-1, 1, 1) : f[i], after = k + 1 < n ? f[i + size_t(step)] : f[i];
            g[i] = f[i] * 1.25f - (before + after) * 0.125f;
        }
        f.swap(g);
    };
    along(1, b.n[0], [&](int i) { return i % b.n[0]; });
    along(b.n[0], b.n[1], [&](int i) { return i / b.n[0] % b.n[1]; });
    along(b.n[0] * b.n[1], b.n[2], [&](int i) { return i / (b.n[0] * b.n[1]); });
    for (size_t i = 0; i < f.size(); ++i) out[i] = pack(f[i], b.range);
}
glm::vec3 place(const Box& b, int x, int y, int z) {
    return b.lo + (b.hi - b.lo) * glm::vec3(float(x) / float(b.n[0] - 1), float(y) / float(b.n[1] - 1), float(z) / float(b.n[2] - 1));
}

int Cast::find(std::string_view name) const {
    for (size_t i = 0; i < heads.size(); ++i) if (heads[i].name == name) return int(i);
    return -1;
}

bool read(std::span<const uint8_t> f, Cast& out) {
    out = Cast{};
    size_t at = 4;
    auto take = [&](void* to, size_t n) { if (at + n > f.size()) return false; std::memcpy(to, f.data() + at, n); at += n; return true; };
    uint32_t n[5];
    float    b[8];
    if (f.size() < 4 || std::memcmp(f.data(), "FMX1", 4) != 0 || !take(n, sizeof n) || !take(b, sizeof b)) return false;
    if (n[0] == 0 || n[0] > 1024 || n[1] == 0 || n[1] > n[0] || n[2] < 4 || n[2] > 128 || n[3] < 4 || n[3] > 128 || n[4] < 4 || n[4] > 128) return false;
    Cast c;
    c.layers = int(n[1]); c.nx = int(n[2]); c.ny = int(n[3]); c.nz = int(n[4]);
    c.lo = { b[0], b[1], b[2] }; c.hi = { b[3], b[4], b[5] }; c.range_d = b[6]; c.range_g = b[7];
    if (!(c.hi.x > c.lo.x && c.hi.y > c.lo.y && c.hi.z > c.lo.z && c.range_d > 0.0f && c.range_g > 0.0f)) return false;
    for (uint32_t i = 0; i < n[0]; ++i) {
        char     name[25]{};
        uint32_t lw[2];
        Head     h;
        if (!take(name, 24) || !take(lw, sizeof lw) || !take(&h.eye, sizeof h.eye) || !take(&h.size, 4) || !take(&h.shift, sizeof h.shift) ||
            !take(h.scalp.data(), sizeof h.scalp) || !take(&h.hair, 4) || lw[0] >= n[1] || !(h.size > 0.5f && h.size < 2.0f)) return false;
        h.name = name; h.layer = int(lw[0]); h.woman = lw[1] != 0;
        c.heads.push_back(std::move(h));
    }
    for (Head& h : c.heads) h.trimmed = c.find(h.name + "_off") >= 0;
    c.texels.resize(size_t(c.layers) * 2 * c.brick());
    if (!take(c.texels.data(), c.texels.size() * 4)) return false;
    out = std::move(c);
    return true;
}

Recipe recipe(const Cast& c, int own, uint32_t person, bool hat) {
    Recipe r;
    if (own < 0 || size_t(own) >= c.heads.size()) return r;
    const Head& me = c.heads[size_t(own)];
    r.own = own;
    Few others;                   // (of the same sex, each head once)
    for (size_t i = 0; i < c.heads.size(); ++i) {
        const Head& h = c.heads[i];
        if (h.woman != me.woman || h.layer == me.layer) continue;
        if (std::none_of(others.begin(), others.end(), [&](int o) { return c.heads[size_t(o)].layer == h.layer; })) others.add(int(i));
    }
    auto number = [&](uint32_t salt) {
        uint32_t h = person ^ salt;
        h ^= h >> 16; h *= 0x7feb352du;
        h ^= h >> 15; h *= 0x846ca68bu;
        return h ^ (h >> 16);
    };
    auto share = [&](uint32_t salt) { return float(number(salt) & 0xFFFFu) / 65535.0f; };
    // Whose skin: a third keep their own. It brings most of its face with it - its creases lie where that face has them.
    r.skin = others.empty() || share(0x510e527fu) < 0.33f ? own : others[number(0x9b05688cu) % others.size()];
    static constexpr float kLeast[kParts] = { 0.65f, 0.55f, 0.60f }, kFull[kParts] = { 1.10f, 1.00f, 1.05f };
    if (r.skin != own) others.drop(size_t(std::find(others.begin(), others.end(), r.skin) - others.begin()));
    for (int k = 0; k < kParts && !others.empty(); ++k) {
        const uint32_t h = number(0x2b7e1516u + 0x9e3779b9u * uint32_t(k + 1));
        r.much[size_t(k)] = kLeast[k] + (kFull[k] - kLeast[k]) * share(0xa09e667fu * uint32_t(k + 1));
        if (r.skin != own && (h >> 16 & 255u) < 166u) { r.from[size_t(k)] = r.skin; continue; }
        const size_t i = (h & 0xFFFFu) % others.size();
        r.from[size_t(k)] = others[i];
        others.drop(i);      // (the other parts from different people)
    }
    // The haircut: his own, or that of somebody whose hair does not hang on bones of its own; some men cropped.
    r.hair = (me.hair & kHair) ? own : -1;
    r.beard = (me.hair & kBeard) != 0;
    if (hat || me.trimmed) return r;
    const float h = share(0x1f83d9abu);
    if (!me.woman && h < 0.13f) r.hair = -1;
    else if (h > (me.woman ? 0.50f : 0.40f) || r.hair < 0) {
        Few cuts;
        for (size_t i = 0; i < c.heads.size(); ++i) {
            const Head& o = c.heads[i];
            if (o.woman == me.woman && o.layer != me.layer && (o.hair & kHair) && !(o.hair & kChains) && !o.trimmed) cuts.add(int(i));
        }
        if (!cuts.empty()) r.hair = cuts[number(0x5be0cd19u) % cuts.size()];
    }
    // A beard on a skin that was clean shaven is a little thin at its edge: less often.
    if (r.beard) r.beard = share(0x3c6ef372u) < ((c.heads[size_t(r.skin)].hair & kBeard) ? 0.80f : 0.35f);
    return r;
}

glm::vec3 parts_at(glm::vec3 q) {
    const float x = std::abs(q.x);
    const float face = ss(1.597f, 1.637f, q.y) * (1.0f - ss(1.812f, 1.846f, q.y)) * (1.0f - ss(-0.062f, -0.022f, q.z)) * (1.0f - ss(0.082f, 0.100f, x));
    if (face <= 0.0f) return glm::vec3(0.0f);
    const float nose = 1.0f - ss(0.40f, 1.0f, glm::length((glm::vec3(x, q.y, q.z) - glm::vec3(0.0f, 1.736f, -0.150f)) / glm::vec3(0.030f, 0.046f, 0.066f)));
    const float up = ss(1.697f, 1.737f, q.y);
    return face * glm::vec3(nose, (1.0f - nose) * (1.0f - up), (1.0f - nose) * up);
}

glm::vec3 look(const Cast& c, int layer, int which, glm::vec3 p) {
    const float side = p.x < 0.0f ? -1.0f : 1.0f;
    p.x = std::abs(p.x);
    glm::vec3 r = Stencil(c, p).of(c.texels.data() + (size_t(layer) * 2 + size_t(which)) * c.brick(), which ? c.range_g : c.range_d);
    r.x *= side;
    return r;
}

void bake(const Cast& c, const Recipe& r, std::span<uint32_t> out, float full) {
    std::fill(out.begin(), out.end(), 0u);
    if (r.own < 0 || out.size() < kFaceBox.texels()) return;
    const Head& own = c.heads[size_t(r.own)];
    const size_t brick = c.brick();
    auto layer = [&](int head, int which) { return c.texels.data() + (size_t(c.heads[size_t(head)].layer) * 2 + size_t(which)) * brick; };
    // the move at a place of his head
    auto at = [&](glm::vec3 p) {
        const glm::vec3 q = p + Stencil(c, p).of(layer(r.own, 1), c.range_g);
        const glm::vec3 w = parts_at(q);
        if (w.x + w.y + w.z <= 0.0f) return glm::vec3(0.0f);
        // (nothing at the edge of where the shader looks, wherever this head has its chin: no step in the neck)
        const float in = ss(1.587f, 1.612f, p.y) * (1.0f - ss(1.838f, 1.860f, p.y)) * (1.0f - ss(-0.032f, -0.008f, p.z));
        const Stencil s(c, glm::vec3(std::abs(q.x), q.y, q.z));
        const glm::vec3 mine = s.of(layer(r.own, 0), c.range_d);
        glm::vec3 d(0.0f);
        for (int k = 0; k < kParts; ++k)
            if (w[k] > 0.0f && r.from[size_t(k)] >= 0) d += (w[k] * r.much[size_t(k)]) * (s.of(layer(r.from[size_t(k)], 0), c.range_d) - mine);
        // A full face or a lean one: the cheeks, the jowls and what is under the chin, with the body (body_type.h).
        if (full != 0.0f) {
            const auto fold = [&](glm::vec3 c, glm::vec3 wide) { const glm::vec3 e = (glm::vec3(std::abs(q.x), q.y, q.z) - c) / wide; return std::exp(-glm::dot(e, e)); };
            const float cheek = fold({ 0.052f, 1.700f, -0.098f }, { 0.024f, 0.030f, 0.036f }), jowl = fold({ 0.046f, 1.658f, -0.085f }, { 0.026f, 0.024f, 0.036f }), chin = fold({ 0.0f, 1.628f, -0.095f }, { 0.036f, 0.018f, 0.038f });
            d += full * (1.0f - w.x / std::max(w.x + w.y + w.z, 1e-4f)) * (glm::vec3(0.0052f, 0.0f, -0.0016f) * cheek + glm::vec3(0.0060f, -0.0022f, -0.0012f) * jowl + glm::vec3(0.0f, -0.0060f, -0.0014f) * chin);
        }
        return in * in_reach(d, kMost);
    };
    // The eyes stay round and under their lids: round each of them everything goes one way, and not far.
    const glm::vec3 eye = in_reach(at(own.eye), kEyeMost);
    std::vector<glm::vec3> f(kFaceBox.texels());
    for (int z = 0, i = 0; z < kFaceBox.n[2]; ++z)
        for (int y = 0; y < kFaceBox.n[1]; ++y)
            for (int x = 0; x < kFaceBox.n[0]; ++x, ++i) {
                const glm::vec3 p = place(kFaceBox, x, y, z);
                f[size_t(i)] = glm::mix(eye, at(p), ss(0.016f, 0.033f, glm::length(p - own.eye)));
                if (x == 0) f[size_t(i)].x = 0.0f;
            }
    fit_spline(kFaceBox, f, out);
}

void bake_hair(const Cast& c, int from, int to, std::span<uint32_t> out) {
    std::fill(out.begin(), out.end(), 0u);
    if (from < 0 || to < 0 || from == to || out.size() < kHairBox.texels()) return;
    const Head &a = c.heads[size_t(from)], &b = c.heads[size_t(to)];
    std::vector<glm::vec3> f(kHairBox.texels());
    for (int z = 0, i = 0; z < kHairBox.n[2]; ++z)
        for (int y = 0; y < kHairBox.n[1]; ++y)
            for (int x = 0; x < kHairBox.n[0]; ++x, ++i) {
                const glm::vec3 p = place(kHairBox, x, y, z), q = p + look(c, a.layer, 1, p);      // (on the mean head, and back onto the other)
                glm::vec3 d = (q + look(c, b.layer, 0, q) - glm::vec3(0.0f, b.shift.y, b.shift.z)) / b.size - p;
                if (x == 0) d.x = 0.0f;
                f[size_t(i)] = d;
            }
    fit_spline(kHairBox, f, out);
}

glm::vec3 moved(const Box& b, std::span<const uint32_t> baked, glm::vec3 p) {
    const float side = p.x < 0.0f ? -1.0f : 1.0f;
    glm::vec3 r = Stencil(b, glm::vec3(std::abs(p.x), p.y, p.z)).of(baked.data(), b.range);
    r.x *= side;
    return r;
}

}  // namespace vibe::facemix
