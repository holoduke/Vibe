// Tree roots: the skeleton (grow) and its mesh for one detail level (emit). See tree_roots.h.
#include "engine/tree_roots.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#undef min
#undef max

namespace vibe::roots {
namespace {

constexpr float kPi = 3.14159265358979f;

// Its own random stream (PCG output on an LCG state): the tree's crown keeps the numbers it had.
struct Rng {
    uint32_t s;
    float u() {
        s = s * 747796405u + 2891336453u;
        uint32_t x = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
        x = (x >> 22u) ^ x;
        return float(x >> 8) / 16777216.0f;
    }
    float r(float a, float b) { return a + (b - a) * u(); }
};

// What a kind of tree does with its roots.
struct Species {
    int   n0, n1;        // main roots
    float spread;        // length, relative
    float buttress;      // height of the buttresses at the trunk
    float flat;          // how much wider than high a root lies out there
    float gnarl;         // meander, twist, lumps
    float forks;         // side roots a main root
    float arch;          // share of roots that arch over the ground
    float expose;        // how high a root lies (in its half height; 0 = centre at the ground)
    float dive;          // how deep the ends go
    float flare;         // the foot's general swell
};
Species species(int kind) {
    switch (kind) {
        case 1:  return { 6, 9, 1.00f, 1.00f, 1.10f, 1.00f, 2.2f, 0.45f,  0.35f, 0.85f, 1.00f };   // oak: spreading buttresses, gnarled
        case 2:  return { 4, 6, 0.80f, 0.55f, 1.00f, 0.55f, 1.4f, 0.25f,  0.25f, 1.00f, 0.60f };   // birch: a modest foot
        case 3:  return { 6, 8, 1.25f, 0.65f, 1.40f, 0.70f, 2.0f, 0.35f,  0.45f, 0.75f, 0.80f };   // spruce: a shallow plate of long roots
        case 4:  return { 4, 6, 0.90f, 0.60f, 1.05f, 0.85f, 1.5f, 0.30f,  0.20f, 1.30f, 0.70f };   // pine: fewer, going down sooner
        default: return { 3, 4, 0.60f, 0.40f, 1.00f, 0.50f, 0.8f, 0.10f,  0.10f, 1.00f, 0.50f };
    }
}

struct Fork { float s, ratio, side; };
struct Spec {
    glm::vec3 start{0.0f};
    float heading = 0.0f, L = 1.0f, r0 = 0.05f;
    float hs = 0.0f;              // > 0: a main root, a buttress this high at the trunk
    float gnarl = 1.0f, flat = 1.0f, expose = 0.0f;
    float waves = 2.0f;           // times it rises out of the soil and dives back along its length
    float dive_u = 0.7f, sink = 0.3f;
    float twist = 0.0f, roll0 = 0.0f, phase = 0.0f;
    float R0 = 0.3f;
    std::vector<Fork> forks;
};

float pathless_radius(const Spec& sp, float s) {
    const float u = std::clamp(s / sp.L, 0.0f, 1.0f);
    const float tip = std::max(0.010f, 0.07f * sp.r0);
    float r = tip + (sp.r0 - tip) * std::pow(1.0f - std::pow(u, 1.4f), 1.3f);       // (thick for long, then thin)
    for (const Fork& f : sp.forks)            // where a side root leaves, the root goes on thinner
        r *= 1.0f - (1.0f - std::sqrt(std::max(0.0f, 1.0f - 0.6f * f.ratio * f.ratio))) * smooth01(f.s - 0.03f, f.s + 0.25f, s);
    return r;
}

Root march(const Spec& sp, Rng& rng, int level, float prio) {
    Root out;
    out.level = level; out.prio = prio; out.phase = sp.phase; out.heading = sp.heading; out.hs = sp.hs;
    out.lam = 0.45f * sp.R0 + 0.30f * sp.hs;
    constexpr float h = 0.025f;
    const int n = std::clamp(int(std::ceil(sp.L / h)), 2, 480);
    const float step = sp.L / float(n);
    float phi = sp.heading, kap = 0.0f;
    glm::vec2 xz(sp.start.x, sp.start.z);
    const float lam = out.lam;
    for (int i = 0; i <= n; ++i) {
        const float s = step * float(i), u = s / sp.L;
        float r = pathless_radius(sp, s);
        r *= 1.0f + 0.06f * sp.gnarl * std::sin(s * 7.3f + sp.phase) * std::sin(s * 2.9f + 2.0f * sp.phase);
        const float eb = sp.hs > 0.0f ? std::exp(-s / std::max(lam, 0.02f)) : 0.0f;          // the buttress over it
        const float es = sp.hs > 0.0f ? std::exp(-s / std::max(1.6f * lam, 0.02f)) : 0.0f;   // its underside sunk
        // The root lying at the surface (its centre `expose` x its radius over the ground), RISING out
        // of the soil and DIVING back several times along it (`waves`: up a little less than its radius,
        // so no hollow shows under it; down well under the surface), and diving in for good at the end.
        float cl = sp.expose * r;
        {
            const float fin = sp.hs > 0.0f ? smooth01(0.5f * lam, 1.8f * lam, s) : smooth01(0.0f, 0.3f, s);
            const float fout = 1.0f - smooth01(sp.dive_u - 0.12f, sp.dive_u + 0.04f, u);
            // (biased up: the stretches at the surface are longer than the dips between them - round 3)
            const float w = std::min(std::sin(6.2831853f * sp.waves * u + sp.phase) + 0.35f, 1.0f);
            cl += (w > 0.0f ? 0.55f * r * w : 3.2f * r * w) * fin * fout;
        }
        cl -= (sp.sink + r) * std::pow(smooth01(sp.dive_u, 1.0f, u), 1.5f);
        float top = cl + r, bot = cl - r;
        if (sp.hs > 0.0f) {
            // THE BUTTRESS: the root's own section grows tall toward the trunk - its top comes down from
            // `hs` at the wall (e-folding over lam: a concave foot), its underside stays sunk in the soil
            // (no hollow under it), and it is about 0.55 as wide as high there (a rounded ridge, no knife edge).
            top = top + std::max(sp.hs - top, 0.0f) * eb;
            bot = std::min(bot, bot + (-0.12f - bot) * es);
        } else {
            const float k = smooth01(0.0f, 0.25f + 2.0f * sp.r0, s);         // (a side root leaves its parent's centre)
            top = sp.start.y + r + (top - sp.start.y - r) * k;
            bot = sp.start.y - r + (bot - sp.start.y + r) * k;
        }
        // (round 4: a root LIES IN the soil - its underside always at least 6 cm + half its radius under the ground, so
        //  no hollow ever shows under a crest, whatever the drawn ground does there; the part above is unchanged)
        bot = std::min(bot, -0.06f - 0.5f * r);
        const float ry = 0.5f * (top - bot), c = 0.5f * (top + bot);
        const float rflat = r * (1.0f + (sp.flat - 1.0f) * smooth01(0.0f, 0.5f * sp.L, s));
        const float rx = rflat + (std::max(0.55f * ry, rflat) - rflat) * eb;
        const float roll = (sp.roll0 + sp.twist * s) * (1.0f - eb);
        out.pts.push_back({ glm::vec3(xz.x, c, xz.y), std::max(rx, 0.004f), std::max(ry, 0.004f), roll, s });
        if (i == n) break;
        // The way on: winding from the very start (a mean-reverting turn rate, gentler in the first
        // metre), pulled back toward its heading so it never curls round.
        const float rnd = rng.r(-1.0f, 1.0f);
        const float g = sp.gnarl * (0.55f + 0.45f * smooth01(0.0f, 1.0f, s));
        kap += (rnd * g * 7.0f - kap * 1.6f) * step;
        phi += kap * step;
        phi += (sp.heading - phi) * 0.025f;
        phi = std::clamp(phi, sp.heading - 0.95f, sp.heading + 0.95f);
        xz += glm::vec2(std::cos(phi), std::sin(phi)) * step;
    }
    return out;
}

// Random choices of a root that does not need its parent's path (drawn in a fixed order).
void choose_shape(Spec& sp, const Species& S, float k, Rng& rng) {
    sp.gnarl  = S.gnarl * rng.r(0.75f, 1.25f);
    sp.flat   = 1.0f + (S.flat - 1.0f) * rng.r(0.6f, 1.3f);
    sp.expose = S.expose + rng.r(-0.05f, 0.10f);
    sp.waves  = std::clamp(sp.L * rng.r(0.9f, 1.4f) * (0.7f + 0.6f * S.arch), 1.6f, 3.5f);
    sp.dive_u = rng.r(0.62f, 0.78f);
    (void)k;
    sp.sink   = std::clamp((0.28f + 0.10f * sp.L) * S.dive, 0.34f, 0.9f);
    sp.twist  = rng.r(-1.0f, 1.0f) * 0.9f * S.gnarl;
    sp.roll0  = rng.r(-0.4f, 0.4f);
    sp.phase  = rng.u() * 6.2831853f;
}

// The forks of a root: where they leave and how thick they are (decided before the root grows,
// so the root can thin past each).
std::vector<Fork> choose_forks(int count, Rng& rng) {
    std::vector<Fork> f;
    float side = rng.u() < 0.5f ? -1.0f : 1.0f;
    for (int i = 0; i < count; ++i) {
        Fork k;
        k.s = rng.r(0.0f, 1.0f);       // (a share of the length for now: the caller scales it)
        k.ratio = rng.r(0.55f, 0.80f);
        k.side = side; side = -side;
        f.push_back(k);
    }
    std::sort(f.begin(), f.end(), [](const Fork& a, const Fork& b) { return a.s < b.s; });
    return f;
}

float heading_at(const Root& r, size_t i) {
    const size_t a = i > 0 ? i - 1 : 0, b = std::min(i + 1, r.pts.size() - 1);
    const glm::vec3 d = r.pts[b].c - r.pts[a].c;
    return std::atan2(d.z, d.x);
}
size_t sample_at(const Root& r, float s) {
    size_t i = 0;
    while (i + 1 < r.pts.size() && r.pts[i + 1].s <= s) ++i;
    return i;
}

// Side roots of `parent` at its forks (and, for level 1, their own).
void grow_sides(System& sys, const Root& parent, const Spec& psp, const Species& S, float k, Rng& rng, int level) {
    for (const Fork& f : psp.forks) {
        const size_t i = sample_at(parent, f.s);
        const RootSample& at = parent.pts[i];
        Spec c;
        c.R0 = psp.R0;
        c.start = at.c;
        c.heading = heading_at(parent, i) + f.side * rng.r(0.35f, 0.85f);
        c.L = (psp.L - f.s) * rng.r(0.35f, 0.75f) + 0.10f;
        c.r0 = std::max(0.5f * (at.rx + at.ry) * f.ratio, 0.010f);
        choose_shape(c, S, k, rng);
        int nf = 0;
        const float f1 = rng.u(), f2 = rng.u();
        if (level == 1 && c.r0 > 0.025f) nf = (f1 < 0.55f * std::min(k, 1.2f) ? 1 : 0) + (f2 < 0.22f ? 1 : 0);
        c.forks = choose_forks(nf, rng);
        for (Fork& q : c.forks) q.s = c.L * (0.25f + 0.45f * q.s);
        const float prio = level == 1 ? 0.08f + 0.12f * rng.u() : 0.16f + 0.12f * rng.u();
        Root r = march(c, rng, level, prio);
        sys.roots.push_back(r);
        if (level == 1 && !c.forks.empty()) grow_sides(sys, r, c, S, k, rng, 2);      // (r: a copy - the list grows)
    }
}

// ---- the trunk's surface, as its mesh draws it (eztree.cpp: rings of `segs` vertices joined by flat facets) ----
glm::vec3 ring_dir(const TrunkRing& t, float a) { return glm::normalize(t.q * glm::vec3(std::cos(a), 0.0f, std::sin(a))); }
glm::vec3 ring_chord(const TrunkRing& t, float a, int segs) {
    const float ja = a / (2.0f * kPi) * float(segs);
    const float j0 = std::floor(ja), f = ja - j0;
    const float a0 = 2.0f * kPi * j0 / float(segs), a1 = 2.0f * kPi * (j0 + 1.0f) / float(segs);
    return t.c + glm::mix(ring_dir(t, a0) * t.r, ring_dir(t, a1) * t.r, f);
}
// The point of the trunk's surface at angle `a` and height `y` (below the ground: straight down), and its normal.
void trunk_at(const Params& p, float a, float y, glm::vec3& pos, glm::vec3& nrm) {
    const auto& T = p.trunk;
    if (y <= T[0].c.y || T.size() < 2) {
        pos = ring_chord(T[0], a, p.trunk_segs) + glm::vec3(0.0f, y - T[0].c.y, 0.0f);
        nrm = ring_dir(T[0], a);
        return;
    }
    size_t i = 0;
    while (i + 2 < T.size() && T[i + 1].c.y < y) ++i;
    const float t = std::clamp((y - T[i].c.y) / std::max(T[i + 1].c.y - T[i].c.y, 1e-4f), 0.0f, 1.0f);
    pos = glm::mix(ring_chord(T[i], a, p.trunk_segs), ring_chord(T[i + 1], a, p.trunk_segs), t);
    nrm = glm::normalize(glm::mix(ring_dir(T[i], a), ring_dir(T[i + 1], a), t));
}

// THE FILLET where buttress `r` meets the trunk, at height y: the flare reaches out along the
// buttress (its own winding path) to where the buttress's top comes down to y - a little short of
// it (x 0.85), so the buttress's rounded top stands out of the flare and the flare only fills the
// corners between buttress and trunk. Returns the reach (m beyond the wall, 0 = none) and the angle
// and half width of the buttress half way along it.
struct LobeAt { float reach, angle, rx; };
LobeAt lobe_at(const Root& r, float y, float R0) {
    LobeAt L{ 0.0f, r.heading, 0.05f };
    const float cap = R0 + 1.2f * r.lam;
    size_t last = 0; bool any = false;
    for (size_t i = 0; i < r.pts.size(); ++i) {
        const RootSample& q = r.pts[i];
        const float d = glm::length(glm::vec2(q.c.x, q.c.z));
        if (d < R0) continue;
        if (q.c.y + q.ry < y || d > cap) break;
        last = i; any = true;
    }
    if (!any) return L;
    const float d = glm::length(glm::vec2(r.pts[last].c.x, r.pts[last].c.z));
    L.reach = std::min(0.85f * (d - R0), 0.6f * r.lam);      // (short: past that the buttress itself is the shape - longer fillets read as a star of flat points)
    // (half way out: its angle round the trunk and its width)
    size_t mid = last;
    const float dm = R0 + 0.5f * (d - R0);
    while (mid > 0 && glm::length(glm::vec2(r.pts[mid].c.x, r.pts[mid].c.z)) > dm) --mid;
    L.angle = std::atan2(r.pts[mid].c.z, r.pts[mid].c.x);
    L.rx = r.pts[mid].rx;
    return L;
}

float qprio(float p) { return std::floor(std::clamp(p, 0.0f, 1.0f) * 1023.0f); }      // (eztree.cpp qprio)

void add_vertex(game::LevelMesh& m, glm::vec3 p, glm::vec3 n, float u, float R0) {
    m.verts.push_back({ p, n, u, encode_v(ground_weight(glm::length(glm::vec2(p.x, p.z)), R0)) });
    m.bmin = glm::min(m.bmin, p);
    m.bmax = glm::max(m.bmax, p);
}

}  // namespace

System grow(const Params& p) {
    System sys;
    if (p.trunk.empty()) return sys;
    Rng rng{ p.seed * 2246822519u + 0x2007u };
    rng.u(); rng.u();
    const Species S = species(p.kind);
    const float R0 = std::max(p.trunk[0].r, 0.01f);
    const float k = std::clamp(p.amount, 0.0f, 1.5f);
    const float age = std::clamp(p.age, 0.0f, 1.0f);
    sys.R0 = R0;
    sys.flare_k = S.flare * (0.6f + 0.5f * std::min(k, 1.2f)) * (0.7f + 0.6f * age);
    // (the flare's top stays below the trunk's highest ring we were given)
    const float top_lim = std::max(0.95f * p.trunk.back().c.y, 0.3f * R0);

    int n = S.n0 + int(rng.u() * float(S.n1 - S.n0 + 1)) + int(age * 1.5f) + (k > 1.0f ? 1 : 0);
    if (k < 0.3f) n = std::min(n, 3 + int(k * 4.0f));
    // (round 3: an old tree has FEWER but bolder roots - the eye reads three big ones better than nine thin ones;
    //  a young tree, 3 - 5 short ones that do show)
    const bool young = R0 < 0.18f;
    if (age > 0.7f) n -= 2;
    n = young ? std::clamp(n, 3, 5) : std::clamp(n, 4, 9);
    const float a0 = rng.u() * 2.0f * kPi;
    float hs_max = 0.0f;
    for (int j = 0; j < n; ++j) {
        Spec sp;
        sp.R0 = R0;
        sp.heading = a0 + 2.0f * kPi * (float(j) + rng.r(-0.3f, 0.3f)) / float(n);
        const float big = std::pow(rng.u(), 0.7f);
        const float sz = 0.35f + 0.65f * big;                  // some roots are much heavier than others
        sp.L  = std::min(R0 * (2.2f + 3.8f * sz) * S.spread * (0.6f + 0.4f * k) * (0.85f + 0.3f * age) + 0.3f * sz + 0.25f, 6.0f);
        // (where it lies at the surface a root is 4 - 18 cm thick: the volume a real one shows)
        sp.r0 = std::clamp(R0 * (0.12f + 0.16f * sz) * (0.85f + 0.2f * std::min(k, 1.0f)) * (1.0f + 0.35f * age), young ? 0.035f : 0.03f, 0.14f);
        sp.hs = std::clamp(R0 * (0.5f + 1.5f * sz) * rng.r(0.7f, 1.2f) * S.buttress * (0.45f + 0.6f * k) * (0.6f + 0.8f * age),
                           std::max(1.2f * sp.r0, 0.05f), std::min(1.8f, 0.85f * top_lim));
        if (young) { sp.hs = std::max(sp.hs, std::max(0.13f, 2.0f * sp.r0)); sp.L = std::max(sp.L, 0.55f + 0.3f * sz); }
        sp.start = glm::vec3(std::cos(sp.heading), 0.0f, std::sin(sp.heading)) * (0.45f * R0);
        choose_shape(sp, S, k, rng);
        if (young) sp.expose += 0.15f;
        const int nf = std::clamp(int(S.forks * (0.35f + 0.3f * k) * sz + rng.u()), 0, 3);
        sp.forks = choose_forks(nf, rng);
        for (Fork& f : sp.forks) f.s = sp.L * (0.18f + 0.42f * f.s);
        Root r = march(sp, rng, 0, 0.02f * rng.u());
        hs_max = std::max(hs_max, sp.hs);
        sys.roots.push_back(r);
        const Root parent = sys.roots.back();
        grow_sides(sys, parent, sp, S, k, rng, 1);
    }
    sys.flare_h = std::clamp(1.02f * hs_max + 0.10f * R0, 0.6f * R0, top_lim);
    return sys;
}

size_t emit(game::LevelMesh& m, const System& sys, const Params& p, float max_detail) {
    if (sys.roots.empty() || p.trunk.empty()) return 0;
    const int q = max_detail > 0.6f ? 0 : max_detail > 0.3f ? 1 : max_detail > 0.15f ? 2 : 3;
    static constexpr int   kSegs[3][4]  = { { 14, 8, 6, 4 }, { 9, 6, 4, 3 }, { 6, 4, 3, 3 } };
    static constexpr float kDs[4]       = { 1.6f, 3.5f, 5.5f, 9.0f };     // ring spacing in radii ...
    static constexpr float kDsMin[4]    = { 0.07f, 0.18f, 0.30f, 0.7f };  // ... but no closer than this (m)
    static constexpr float kTurn[4]     = { 0.22f, 0.40f, 0.6f, 0.9f };   // ... or this much turn (radians)
    static constexpr int   kFlareMul[4] = { 6, 3, 2, 1 };       // (96 sides at full detail on a 16-sided trunk: no facets on a fillet)
    static constexpr int   kFlareRows[4] = { 18, 10, 7, 5 };
    const float R0 = sys.R0;
    std::vector<uint32_t> traced, untraced;
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c) {
        auto dh = [&](uint32_t i) { return glm::length(glm::vec2(m.verts[i].p.x, m.verts[i].p.z)); };
        auto& dst = std::max({ dh(a), dh(b), dh(c) }) > traced_reach(R0) ? untraced : traced;
        dst.insert(dst.end(), { a, b, c });
    };

    // ---- The flare ----
    {
        const int segs = std::max(p.trunk_segs, 3) * kFlareMul[q];
        const int rows = kFlareRows[q];
        const float Hf = sys.flare_h;
        std::vector<float> ys;
        ys.push_back(-0.5f);                                           // buried: below any slope's drop at the trunk
        for (int i = 0; i < rows; ++i) ys.push_back(Hf * std::pow(float(i) / float(rows - 1), 1.7f));
        // The roots' lobes at each height: (heading, reach beyond the trunk, angular half width).
        struct Lobe { float a, reach, wid; };
        const size_t nr = ys.size();
        std::vector<glm::vec3> P(nr * size_t(segs)), N(nr * size_t(segs));
        std::vector<glm::vec3> Tn(nr * size_t(segs));
        for (size_t i = 0; i < nr; ++i) {
            const float y = std::max(ys[i], 0.0f);
            std::vector<Lobe> lobes;
            for (const Root& r : sys.roots) {
                if (r.level != 0) continue;
                const LobeAt la = lobe_at(r, y, R0);
                if (la.reach <= 0.0f) continue;
                const float d = R0 + la.reach;
                // (a ridge about as wide as the root under it, wider toward the ground: the fillets between buttresses)
                const float wid = std::clamp(1.3f * la.rx / d + 0.05f, 0.12f, 0.7f) * (1.0f + 0.5f * (1.0f - std::min(y / std::max(Hf, 1e-3f), 1.0f)) * std::min(1.0f, 1.5f * R0 / d));
                lobes.push_back({ la.angle, la.reach, wid });
            }
            const float fy = std::min(y / std::max(Hf, 1e-3f), 1.0f);
            const float base = R0 * 0.20f * sys.flare_k * std::exp(-y / (0.25f * Hf + 0.15f * R0));
            const float fade = 1.0f - smooth01(0.55f, 1.0f, fy);
            for (int j = 0; j < segs; ++j) {
                const float a = 2.0f * kPi * float(j) / float(segs);
                glm::vec3 tp, tn;
                trunk_at(p, a, ys[i], tp, tn);
                float e3 = base * base * base;
                for (const Lobe& L : lobes) {
                    float da = std::fmod(std::abs(a - L.a), 2.0f * kPi);
                    if (da > kPi) da = 2.0f * kPi - da;
                    const float e = L.reach * std::exp(-(da / L.wid) * (da / L.wid));
                    e3 += e * e * e;
                }
                float extra = std::cbrt(e3) * fade * (ys[i] < 0.0f ? 1.05f : 1.0f);
                const glm::vec3 hd(std::cos(a), 0.0f, std::sin(a));
                const size_t k = i * size_t(segs) + size_t(j);
                P[k] = tp + hd * extra - tn * (i + 1 == nr ? 0.002f : 0.0f);    // (the top ring just inside the trunk's facets)
                Tn[k] = tn;
            }
        }
        for (size_t i = 0; i < nr; ++i)
            for (int j = 0; j < segs; ++j) {
                const size_t k = i * size_t(segs) + size_t(j);
                const glm::vec3 da = P[i * size_t(segs) + size_t((j + 1) % segs)] - P[i * size_t(segs) + size_t((j + segs - 1) % segs)];
                const glm::vec3 dy = P[std::min(i + 1, nr - 1) * size_t(segs) + size_t(j)] - P[(i > 0 ? i - 1 : 0) * size_t(segs) + size_t(j)];
                glm::vec3 n = glm::cross(dy, da);
                n = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : Tn[k];
                if (glm::dot(n, Tn[k]) < 0.0f) n = -n;
                const float to_trunk = smooth01(0.6f, 1.0f, float(i) / float(nr - 1));
                N[k] = glm::normalize(glm::mix(n, Tn[k], to_trunk));          // (into the trunk's own normals at the top)
            }
        const uint32_t base = uint32_t(m.verts.size());
        const float ur = std::clamp(0.8f * R0, 0.05f, 0.97f);                    // (veg.vert: prio 0 + a radius: never thinned)
        for (size_t k = 0; k < P.size(); ++k) add_vertex(m, P[k], N[k], ur, R0);
        for (size_t i = 0; i + 1 < nr; ++i)
            for (int j = 0; j < segs; ++j) {
                const uint32_t v1 = base + uint32_t(i * size_t(segs) + size_t(j)), v2 = base + uint32_t(i * size_t(segs) + size_t((j + 1) % segs));
                const uint32_t v3 = v1 + uint32_t(segs), v4 = v2 + uint32_t(segs);
                tri(v1, v3, v2); tri(v2, v3, v4);
            }
    }

    // ---- The roots: tubes of elliptic section along the skeleton ----
    const glm::vec3 Y(0.0f, 1.0f, 0.0f);
    for (const Root& r : sys.roots) {
        if (r.prio > max_detail || r.pts.size() < 2) continue;
        const int segs = kSegs[std::min(r.level, 2)][q];
        // Rings: closer where the root is thin or turns.
        std::vector<size_t> st{ 0 };
        {
            float run = 0.0f;
            glm::vec3 last_t = glm::normalize(r.pts[1].c - r.pts[0].c);
            float last_ry = r.pts[0].ry;
            for (size_t i = 1; i < r.pts.size(); ++i) {
                run += glm::length(r.pts[i].c - r.pts[i - 1].c);
                const size_t b = std::min(i + 1, r.pts.size() - 1);
                const glm::vec3 t = glm::normalize(r.pts[b].c - r.pts[i - 1].c);
                const float ds = std::clamp(kDs[q] * std::min(r.pts[i].rx, r.pts[i].ry), kDsMin[q] * (r.level > 0 ? 1.4f : 1.0f), 0.8f);
                const float turn = std::acos(std::clamp(glm::dot(t, last_t), -1.0f, 1.0f));
                // (... or where the section grows or shrinks fast: down a buttress's concave top)
                const bool resize = q <= 1 && r.pts[i].ry > 0.06f && std::abs(r.pts[i].ry - last_ry) > (q == 0 ? 0.10f : 0.25f) * last_ry;
                if (i + 1 == r.pts.size() || run >= ds || turn > kTurn[q] || resize) { st.push_back(i); run = 0.0f; last_t = t; last_ry = r.pts[i].ry; }
            }
        }
        const uint32_t base = uint32_t(m.verts.size());
        const float qp = qprio(r.prio);
        for (size_t si = 0; si < st.size(); ++si) {
            const size_t i = st[si];
            const RootSample& s = r.pts[i];
            const size_t a = i > 0 ? i - 1 : 0, b = std::min(i + 1, r.pts.size() - 1);
            glm::vec3 t = r.pts[b].c - r.pts[a].c;
            t = glm::dot(t, t) > 1e-12f ? glm::normalize(t) : glm::vec3(1, 0, 0);
            glm::vec3 side = glm::cross(Y, t);
            side = glm::dot(side, side) > 1e-6f ? glm::normalize(side) : glm::vec3(1, 0, 0);
            glm::vec3 up = glm::cross(t, side);
            const float cr = std::cos(s.roll), sr = std::sin(s.roll);
            const glm::vec3 sd = side * cr + up * sr, ud = up * cr - side * sr;
            const float ur = std::clamp(0.5f * (s.rx + s.ry), 0.004f, 0.97f);
            for (int j = 0; j < segs; ++j) {
                const float al = 2.0f * kPi * float(j) / float(segs);
                const float ca = std::cos(al), sa = std::sin(al);
                // bark lumps: a little more or less round the root, changing along it
                const float lump = 1.0f + 0.07f * std::sin(3.0f * al + s.s * 5.0f + r.phase) * std::min(1.0f, s.s * 4.0f);
                const glm::vec3 pos = s.c + (sd * (s.rx * ca) + ud * (s.ry * sa)) * lump;
                const glm::vec3 nrm = glm::normalize(sd * (ca / s.rx) + ud * (sa / s.ry));
                add_vertex(m, pos, nrm, qp + ur, R0);
            }
        }
        for (size_t i = 0; i + 1 < st.size(); ++i)
            for (int j = 0; j < segs; ++j) {
                const uint32_t v1 = base + uint32_t(i * size_t(segs) + size_t(j)), v2 = base + uint32_t(i * size_t(segs) + size_t((j + 1) % segs));
                const uint32_t v3 = v1 + uint32_t(segs), v4 = v2 + uint32_t(segs);
                tri(v1, v2, v3); tri(v2, v4, v3);
            }
        // THE SOIL BERM (round 3): where a root lies at the surface, soil is heaped against both its sides - a low
        // skirt from inside the root (under half its height, at most 6 cm up) out and down to 3 cm under the
        // ground, 4 cm + 1.5 x its height wide. It is bark-tube geometry with the root's ground weight (so it
        // follows the ground with the root), and cube.frag's paste turns it into the ground's own soil (it lies
        // within the paste's zone): no crisp line where a root meets the ground. Full and half detail only;
        // main and side roots; nothing where the root is buried at both ends of a stretch.
        static const bool berms = std::getenv("VIBE_ROOT_BERMS") != nullptr;      // VIBE_ROOT_BERMS=1: the round-3 soil skirts along the roots (off since round 4: they read as pale flaps; the roots lie in the soil instead)
        if (berms && q <= 1 && r.level <= 1) {
            struct BP { glm::vec3 p[3]; glm::vec3 n[3]; float yin; };
            for (int sg = -1; sg <= 1; sg += 2) {
                std::vector<BP> prof(st.size());
                for (size_t si = 0; si < st.size(); ++si) {
                    const RootSample& s = r.pts[st[si]];
                    const size_t a = st[si] > 0 ? st[si] - 1 : 0, b = std::min(st[si] + 1, r.pts.size() - 1);
                    glm::vec3 th = r.pts[b].c - r.pts[a].c; th.y = 0.0f;
                    th = glm::dot(th, th) > 1e-10f ? glm::normalize(th) : glm::vec3(1, 0, 0);
                    const glm::vec3 hd = glm::normalize(glm::cross(Y, th)) * float(sg);
                    const float yin = std::clamp(s.c.y - 0.5f * s.ry, -0.03f, 0.06f);
                    const float lin = 0.75f * s.rx, lout = s.rx + 0.04f + 1.5f * std::max(yin, 0.0f);
                    const float lmid = lin + 0.35f * (lout - lin);
                    BP& P = prof[si];
                    P.yin = yin;
                    const glm::vec3 c0(s.c.x, 0.0f, s.c.z);
                    P.p[0] = c0 + hd * lin + Y * yin;
                    P.p[1] = c0 + hd * lmid + Y * (0.75f * yin);
                    P.p[2] = c0 + hd * lout + Y * -0.03f;
                    const glm::vec3 nr = glm::normalize(Y * (lout - lin) + hd * (yin + 0.03f));
                    P.n[0] = nr; P.n[1] = nr; P.n[2] = glm::normalize(nr + Y);
                }
                const uint32_t bb = uint32_t(m.verts.size());
                for (const BP& P : prof)
                    for (int k = 0; k < 3; ++k) add_vertex(m, P.p[k], P.n[k], qp + kBermU, R0);
                // (each triangle wound to face up and out, whichever side it is on)
                auto up_tri = [&](uint32_t x, uint32_t y, uint32_t z) {
                    const glm::vec3 g = glm::cross(m.verts[y].p - m.verts[x].p, m.verts[z].p - m.verts[x].p);
                    if (g.y >= 0.0f) tri(x, y, z); else tri(x, z, y);
                };
                for (size_t i = 0; i + 1 < prof.size(); ++i) {
                    if (prof[i].yin < -0.02f && prof[i + 1].yin < -0.02f) continue;       // (buried there: nothing to heap)
                    for (int k = 0; k < 2; ++k) {
                        const uint32_t v1 = bb + uint32_t(i * 3 + size_t(k)), v2 = v1 + 1, v3 = v1 + 3, v4 = v3 + 1;
                        up_tri(v1, v2, v3); up_tri(v2, v4, v3);
                    }
                }
            }
        }
    }

    // The untraced triangles in front of the mesh's traced opaque part (LevelMesh::rt_index_start).
    m.idx.insert(m.idx.begin() + std::ptrdiff_t(std::min<size_t>(m.rt_index_start, m.idx.size())), untraced.begin(), untraced.end());
    m.rt_index_start = uint32_t(std::min<size_t>(m.rt_index_start, m.idx.size() - untraced.size()) + untraced.size());
    m.idx.insert(m.idx.end(), traced.begin(), traced.end());
    return (traced.size() + untraced.size()) / 3;
}

}  // namespace vibe::roots
