// The planet's own villages by rule: settlements.h.
#include "engine/settlements.h"

#include "engine/climate.h"
#include "engine/globe.h"
#include "engine/place_plots.h"
#include "engine/terrain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace vibe::settlements {
namespace {

// The same dice for a sector everywhere (splitmix64).
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    double   u() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }
    float    f(float a, float b) { return a + (b - a) * float(u()); }
    int      i(int n) { return int(next() % uint64_t(n)); }
    bool     p(double chance) { return u() < chance; }
};

struct Frame {                              // a flat piece of ground round G0: x east, z south (home's axes there, as a package's)
    glm::dvec3 G0, E, S;
    explicit Frame(const glm::dvec3& G) : G0(G) {
        const glm::dvec2 h = globe::home_az(G);
        const glm::dmat3 F = globe::frame_at(globe::Chart{}, h.x, h.y);
        E = F[0]; S = F[2];
    }
    glm::dvec3 at(double x, double z) const { return glm::normalize(G0 + (E * x + S * z) * (1.0 / globe::kR)); }
};
glm::vec2 turn2(glm::vec2 v, int q) { const glm::vec3 t = plots::turned(glm::vec3(v.x, 0.0f, v.y), q); return { t.x, t.z }; }
glm::vec4 turn_box(glm::vec4 b, int q) {
    const glm::vec2 a = turn2({ b.x, b.y }, q), c = turn2({ b.z, b.w }, q);
    return { std::min(a.x, c.x), std::min(a.y, c.y), std::max(a.x, c.x), std::max(a.y, c.y) };
}

struct Fit { float h = 0.0f, gx = 0.0f, gz = 0.0f, worst = 0.0f, low = 0.0f; };
// The plane that lies best in the ground of a box, how far the ground leaves it, and its lowest point.
Fit fit(const Frame& F, glm::vec4 b, float wl, int octaves, int n) {
    Fit r; r.low = 1e9f;
    std::vector<float> h(size_t(n) * n);
    const glm::vec2 c(0.5f * (b.x + b.z), 0.5f * (b.y + b.w)), e(0.5f * (b.z - b.x), 0.5f * (b.w - b.y));
    float sh = 0.0f, sx = 0.0f, sz = 0.0f, su = 0.0f;
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
        const float u = -1.0f + 2.0f * float(i) / float(n - 1), w = -1.0f + 2.0f * float(j) / float(n - 1);
        const float y = world_ground_at(F.at(c.x + u * e.x, c.y + w * e.y), wl, octaves);
        h[size_t(j) * n + i] = y; sh += y; sx += y * u; sz += y * w; su += u * u;
        r.low = std::min(r.low, y);
    }
    const float m = sh / float(n * n);
    r.gx = sx / su / e.x; r.gz = sz / su / e.y; r.h = m - r.gx * c.x - r.gz * c.y;
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
        const float x = c.x + e.x * (-1.0f + 2.0f * float(i) / float(n - 1)), z = c.y + e.y * (-1.0f + 2.0f * float(j) / float(n - 1));
        r.worst = std::max(r.worst, std::abs(h[size_t(j) * n + i] - (r.h + r.gx * x + r.gz * z)));
    }
    return r;
}

// ---- names ----
// (its first word by where the sector lies: no two villages within five sectors of each other begin alike)
std::string pick_name(Kind k, sector::Id s, Rng& r) {
    static const char* oa[] = { "Tamar", "Zerat", "Ouri", "Sefar", "Agru", "Imin", "Tazen", "Ghadir", "Asla", "Merza", "Tilou", "Adraf", "Nakhla", "Izra", "Borda", "Telou",
                                "Hadra", "Sirou", "Wadar", "Tefra", "Kelim", "Oudar", "Rassa", "Zagor", "Amzil", "Fenna", "Ilmar", "Dakhla", "Tigri", "Yafer", "Mazra" };
    static const char* ob[] = { "a", "et", "oun", "it", "ane", "i", "ra", "ast", "ou", "en" };
    static const char* ca[] = { "Salt", "Gull", "Herring", "Cold", "White", "Sand", "Kelp", "Storm", "Lantern", "Oyster", "Grey", "Anchor", "Heron", "Driftwood", "Pebble", "North", "Seal", "Mackerel",
                                "Tern", "Cockle", "Bell", "Amber", "Rope", "Tide", "Cutter", "Spray", "Skerry", "Beacon", "Shell", "Marram", "Keel" };
    static const char* cb[] = { " Haven", "wick", " Cove", "strand", " Landing", "ness", " Quay", "mouth", " Sound", "holm" };
    static const char* fa[] = { "Barley", "Apple", "Hay", "Linden", "Oak", "Mill", "Brook", "Clover", "Fallow", "Honey", "Rook", "Wether", "Elder", "Wheat", "Thorn", "Sorrel",
                                "Ash", "Fern", "Lark", "Meadow", "Bramble", "Orchard", "Rye", "Hazel", "Swallow", "Nettle", "Poppy", "Willow", "Badger", "Furrow", "Plum" };
    static const char* fb[] = { "ton", "stead", "field", "den", "ley", "croft", "wold", "ham", " Green", " End" };
    static const char* ma[] = { "Raven", "Pine", "Frost", "Larch", "Eagle", "Stone", "Marten", "High", "Cinder", "Wolf", "Bear", "Silver", "Mist", "Juniper",
                                "Snow", "Falcon", "Granite", "Lynx", "Heather", "Echo", "Slate", "Birch", "Thunder", "Ibex", "Cairn", "Ember", "Rowan", "Hollow", "Summit", "Osprey", "Flint" };
    static const char* mb[] = { "fell", " Rest", "crag", " Huts", "gate", " Hollow", "shelf", " Pass", "garth", "tarn" };
    static_assert(std::size(oa) == 31 && std::size(ca) == 31 && std::size(fa) == 31 && std::size(ma) == 31);
    const auto join = [&](const auto& a, const auto& b) { return std::string(a[(size_t(s.i()) * 6 + size_t(s.j()) * 11 + size_t(s.face()) * 5) % 31]) + b[r.i(int(std::size(b)))]; };
    switch (k) {
    case Kind::Oasis: return join(oa, ob);
    case Kind::Coast: return join(ca, cb);
    case Kind::Mountain: return join(ma, mb);
    default: return join(fa, fb);
    }
}

// ---- laying out: in the canonical frame (the front of the village lies toward +z), turned at the end ----
struct Layout {
    const Kit& kit;
    Rng& r;
    char kind;
    std::vector<Plot> plots;
    std::vector<glm::vec4> taken;
    std::vector<Path> paths;
    std::vector<Rail> rails;
    int number = 1;

    std::vector<int> with(std::string_view role) const {
        std::vector<int> v;
        for (size_t i = 0; i < kit.pieces.size(); ++i) if (kit.pieces[i].role == role && kit.pieces[i].kinds.find(kind) != std::string::npos) v.push_back(int(i));
        return v;
    }
    int any(std::string_view role) { const std::vector<int> v = with(role); return v.empty() ? -1 : v[size_t(r.i(int(v.size())))]; }
    glm::vec4 box_of(int piece, glm::vec2 at, int turns, bool mirror) const {
        glm::vec4 b = kit.pieces[size_t(piece)].box;
        if (mirror) b = { -b.z, b.y, -b.x, b.w };
        b = turn_box(b, turns);
        return { b.x + at.x, b.y + at.y, b.z + at.x, b.w + at.y };
    }
    bool free(glm::vec4 b, float gap) const {
        for (const glm::vec4& t : taken) if (b.x < t.z + gap && b.z > t.x - gap && b.y < t.w + gap && b.w > t.y - gap) return false;
        return true;
    }
    bool put(int piece, glm::vec2 at, int turns, float gap = 1.6f, bool can_mirror = true, bool numbered = true) {
        if (piece < 0) return false;
        const bool m = can_mirror && r.p(0.5);
        const glm::vec4 b = box_of(piece, at, turns, m);
        if (!free(b, gap)) return false;
        taken.push_back(b);
        Plot p; p.piece = piece; p.mirror = m; p.turns = turns & 3; p.colours = r.i(4); p.at = { at.x, 0.0f, at.y }; p.number = numbered ? number++ : 0;
        plots.push_back(p);
        return true;
    }
    // (where something may stand on ground that is kept free: a tree on the square)
    void plant(int piece, glm::vec2 at) {
        if (piece < 0) return;
        Plot p; p.piece = piece; p.mirror = r.p(0.5); p.turns = r.i(4); p.colours = r.i(4); p.at = { at.x, 0.0f, at.y }; p.number = 0;
        plots.push_back(p);
    }
    float width(int piece) const { return kit.pieces[size_t(piece)].box.z - kit.pieces[size_t(piece)].box.x; }
    void keep(glm::vec4 b) { taken.push_back(b); }
    // A lane nothing is built on.
    void lane(std::vector<glm::vec2> pts, float w, bool keep_clear = true) {
        if (keep_clear) for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const glm::vec2 a = glm::min(pts[i], pts[i + 1]), b = glm::max(pts[i], pts[i + 1]);
            keep({ a.x - w * 0.5f, a.y - w * 0.5f, b.x + w * 0.5f, b.y + w * 0.5f });
        }
        paths.push_back({ std::move(pts), w });
    }
};

void lay_coast(Layout& L, float xl, float xr, int want) {
    Rng& r = L.r;
    L.lane({ { xl + 2.0f, r.f(-1.0f, 1.0f) }, { xl * 0.5f, 0.0f }, { 0.0f, 0.0f }, { xr * 0.5f, 0.0f }, { xr - 2.0f, r.f(-1.0f, 1.0f) } }, 3.4f);
    L.lane({ { 0.0f, 0.0f }, { 0.0f, 14.0f }, { 0.0f, 24.6f } }, 2.6f);
    L.put(L.any("jetty"), { 0.0f, 24.0f }, 0, 0.0f, true, false);
    const float cx = r.f(xl * 0.35f, xr * 0.35f);
    L.lane({ { cx, 0.0f }, { cx + r.f(-1.0f, 1.0f), -14.0f }, { cx, -27.5f } }, 2.6f);
    // the front row, looking out to sea
    for (int row = 0; row < 2; ++row) {
        const float zf = row == 0 ? -4.6f : -31.8f;
        if (row == 1) {
            if (want <= 0) break;
            const float a = std::max(xl + 4.0f, cx - 38.0f), b = std::min(xr - 4.0f, cx + 38.0f);
            L.lane({ { a, -27.5f + r.f(-0.7f, 0.7f) }, { cx, -27.5f }, { b, -27.5f + r.f(-0.7f, 0.7f) } }, 2.8f);
        }
        for (float x = xl + 2.5f + r.f(0.0f, 5.0f); want > 0; ) {
            const int p = r.p(0.34) ? L.any("big") : L.any("house");
            if (p < 0) break;
            const float w = L.width(p);
            if (x + w > xr - 1.0f) break;
            const glm::vec2 at(x + 0.5f * w, zf - r.f(0.0f, 3.2f));
            if (r.p(row == 0 ? 0.92 : 0.7) && L.put(p, at, 0, 1.4f)) { --want; x += w + r.f(3.0f, 8.5f); }
            else x += r.f(3.0f, 6.0f);
        }
    }
    // the shore: boathouses, nets
    int sheds = 1 + r.i(3);
    for (int k = 0; k < 14 && sheds > 0; ++k) if (L.put(L.any("shed"), { r.f(xl + 6.0f, xr - 6.0f), 17.0f - r.f(0.0f, 0.8f) }, 0, 2.2f, true, false)) --sheds;
    int racks = 1 + r.i(3);
    for (int k = 0; k < 14 && racks > 0; ++k) if (L.put(L.any("beach"), { r.f(xl + 8.0f, xr - 8.0f), 16.4f - r.f(0.0f, 1.0f) }, 0, 1.2f, true, false)) --racks;
}

void lay_oasis(Layout& L, float R, int want) {
    Rng& r = L.r;
    L.put(L.any("centre"), { 0.0f, 3.6f }, 0, 0.0f, true, false);
    L.keep({ -11.5f, -10.5f, 11.5f, 10.5f });                    // the square
    const float n1 = r.f(-2.0f, 2.0f), n2 = r.f(-2.0f, 2.0f);
    L.lane({ { n1, -R + 3.0f }, { n1 * 0.5f, -26.0f }, { 0.0f, -8.0f }, { 0.0f, 9.0f }, { n2 * 0.5f, 26.0f }, { n2, R - 3.0f } }, 3.6f);
    L.lane({ { -R + 3.0f, n2 }, { -24.0f, 0.0f }, { -8.0f, 0.0f }, { 8.0f, 0.0f }, { 24.0f, 0.0f }, { R - 3.0f, n1 } }, 3.6f);
    // the watchtower on a corner of the square
    { const float s = r.p(0.5) ? 1.0f : -1.0f; L.put(L.any("tower"), { s * 15.0f, -11.8f }, 0, 1.0f, false, false); }
    // rings of houses round it, each turned to the square
    for (int ring = 0; ring < 3 && want > 0; ++ring) {
        const float d = ring == 0 ? 12.6f : ring == 1 ? 31.0f : 47.0f;
        for (int k = 0; k < (ring == 0 ? 14 : 26) && want > 0; ++k) {
            const int side = r.i(4);                          // 0 north of the square (its front to the south) ..
            const float along = r.f(-(d + 9.0f), d + 9.0f), off = d + r.f(0.0f, 3.5f);
            const int p = r.p(ring == 0 ? 0.42 : 0.22) ? L.any("big") : r.p(0.24) ? L.any("court") : L.any("house");
            const glm::vec2 at = turn2({ along, -off }, side);
            const glm::vec4 b = p < 0 ? glm::vec4(0.0f) : L.box_of(p, at, side, false);
            if (p < 0 || std::max({ -b.x, -b.y, b.z, b.w }) > R - 1.0f) continue;
            if (L.put(p, at, side, 1.5f)) --want;
        }
    }
    // the gardens the well waters, and the palms: on the square's corners, by the houses, between the gardens
    for (int k = 0, n = 0; k < 40 && n < 3; ++k) if (L.put(L.any("field"), { r.f(-R + 9.0f, R - 9.0f), r.f(-R + 14.0f, R - 3.0f) }, r.i(4), 1.2f, true, false)) ++n;
    for (int k = 0; k < 4; ++k) if (r.p(0.8)) L.plant(L.any("tree"), { (k & 1 ? 1.0f : -1.0f) * r.f(7.4f, 9.6f), (k & 2 ? 1.0f : -1.0f) * r.f(6.6f, 8.8f) });
    const int palms = 22 + r.i(12);
    for (int k = 0, n = 0; k < 260 && n < palms; ++k) {
        const float d = r.p(0.55) ? 25.0f : R - 3.0f;
        if (L.put(L.any("tree"), { r.f(-d, d), r.f(-d, d) }, r.i(4), 1.25f, true, false)) ++n;
    }
}

void lay_farm(Layout& L, float X, float Z, int want) {
    Rng& r = L.r;
    const float ph = r.f(0.0f, 6.2832f);
    std::vector<glm::vec2> lane;
    for (int i = 0; i <= 12; ++i) { const float x = -X + 3.0f + (2.0f * X - 6.0f) * float(i) / 12.0f; lane.push_back({ x, 2.0f * std::sin(x * 0.035f + ph) }); }
    L.keep({ -X, -4.4f, X, 4.4f }); L.lane(std::move(lane), 3.6f, false);
    std::vector<int> spots{ 0, 1, 2, 3, 4, 5 };
    for (int i = 5; i > 0; --i) std::swap(spots[size_t(i)], spots[size_t(r.i(i + 1))]);
    for (int s : spots) {
        if (want <= 0) break;
        --want;
        const int side = s & 1;                               // 0: north of the lane, its fronts to the south
        const float cx = (float(s / 2) - 1.0f) * 2.0f * X / 3.0f + r.f(-2.5f, 2.5f), m = r.p(0.5) ? 1.0f : -1.0f;
        const auto P = [&](float x, float z) { glm::vec2 q = turn2({ m * x, z }, side ? 2 : 0); q.x += cx; return q; };
        const int t = side ? 2 : 0;
        L.put(r.p(0.55) ? L.any("big") : L.any("house"), P(-11.0f, -7.5f - r.f(0.0f, 2.0f)), t, 1.0f);
        const bool barn = L.put(L.any("barn"), P(9.5f, -14.0f - r.f(0.0f, 3.0f)), t, 1.0f, true, false);
        L.put(L.any("yard"), P(-10.0f, -20.0f), t, 0.6f, true, false);
        L.lane({ P(-2.0f, -2.0f), P(-1.5f, -12.0f), P(barn ? 7.0f : -1.0f, barn ? -13.0f : -20.0f) }, 2.6f, false);
        for (int k = 0; k < 2; ++k) {
            const float fx = k == 0 ? -11.0f : 9.5f, fz = k == 0 ? -29.0f : -31.5f;
            if (r.p(0.75) && L.put(L.any("field"), P(fx, fz + 1.0f), t, 0.4f, true, false)) {
                const glm::vec2 a = P(fx - 6.9f, fz - 10.3f), b = P(fx + 6.9f, fz + 0.4f), g0 = P(fx - 1.6f, fz + 0.4f), g1 = P(fx + 1.6f, fz + 0.4f);
                const float zf = b.y, zb = a.y;
                L.rails.push_back({ { a.x, zb }, { b.x, zb } }); L.rails.push_back({ { a.x, zb }, { a.x, zf } }); L.rails.push_back({ { b.x, zb }, { b.x, zf } });
                L.rails.push_back({ { a.x, zf }, { g0.x, zf } }); L.rails.push_back({ { g1.x, zf }, { b.x, zf } });
            }
        }
        // a dry wall along the lane, open at the drive
        for (int k = 0; k < 2; ++k) { const glm::vec2 a = P(k ? 3.0f : -20.0f, -4.9f), b = P(k ? 20.0f : -6.0f, -4.9f); if (r.p(0.8)) L.rails.push_back({ a, b, true }); }
    }
    (void)Z;
}

void lay_mountain(Layout& L, float X, int want) {
    Rng& r = L.r;
    const float ph = r.f(0.0f, 6.2832f);
    std::vector<glm::vec2> lane;
    for (int i = 0; i <= 10; ++i) { const float x = -X + 3.0f + (2.0f * X - 6.0f) * float(i) / 10.0f; lane.push_back({ x, 3.0f * std::sin(x * 0.045f + ph) }); }
    L.keep({ -X, -5.2f, X, 5.2f }); L.lane(std::move(lane), 3.0f, false);
    if (L.put(L.any("barn"), { r.f(-X * 0.5f, X * 0.5f), -9.0f }, 0, 1.0f, true, false)) {}
    for (int k = 0; k < 40 && want > 0; ++k) {
        const int side = r.p(0.62) ? 0 : 2;
        const glm::vec2 at = turn2({ r.f(-X + 7.0f, X - 7.0f), -8.5f - r.f(0.0f, 14.0f) }, side);
        if (L.put(L.any("house"), at, side, 4.0f)) { --want; const float s = side ? 1.0f : -1.0f; L.lane({ { at.x, 0.0f }, { at.x, at.y - s * 0.5f } }, 1.7f, false); }
    }
    for (int k = 0, n = 0; k < 12 && n < 2; ++k) if (L.put(L.any("yard"), { r.f(-X + 9.0f, X - 9.0f), -8.0f }, r.p(0.5) ? 0 : 2, 2.0f, true, false)) ++n;
}

// The coast between a dry point and a wet one. `front`: the quarter turn that looks out to sea.
bool find_shore(glm::dvec3 land, glm::dvec3 wet, float wl, glm::dvec3& shore, int& front, float& facing) {
    for (int k = 0; k < 13; ++k) { const glm::dvec3 m = glm::normalize(land + wet); if (world_ground_at(m, wl, k < 6 ? 5 : 8) > wl) land = m; else wet = m; }
    shore = land;
    const Frame F(shore);
    glm::dvec2 to(0.0);
    for (int k = 0; k < 16; ++k) { const double a = 0.3926990817 * k; if (world_ground_at(F.at(110.0 * std::cos(a), 110.0 * std::sin(a)), wl, 6) < wl) to += glm::dvec2(std::cos(a), std::sin(a)); }
    if (glm::length(to) < 2.0) return false;
    to = glm::normalize(to);
    facing = -1.0f;
    for (int q = 0; q < 4; ++q) { const glm::vec2 f = turn2({ 0.0f, 1.0f }, q); const float d = float(to.x) * f.x + float(to.y) * f.y; if (d > facing) { facing = d; front = q; } }
    return true;
}

struct Spot { Kind kind = Kind::None; glm::dvec3 G{0.0}; int turns = 0; glm::vec4 box{0.0f}; Fit fit; float score = 1e9f, xl = 0.0f, xr = 0.0f; };

float grade_of(const Fit& f) { return std::hypot(f.gx, f.gz); }

bool try_coast(const glm::dvec3& dry, const glm::dvec3& wet, float wl, Spot& s) {
    glm::dvec3 shore; int q = 0; float facing = 0.0f;
    if (!find_shore(dry, wet, wl, shore, q, facing) || facing < 0.86f) return false;
    const Frame Q(shore);
    const auto H = [&](const Frame& F, float x, float z, int oct) { const glm::vec2 p = turn2({ x, z }, q); return world_ground_at(F.at(p.x, p.y), wl, oct); };
    // the jetty's root: where the beach is 1.2 m over the water
    float root = 1e9f;
    for (float z = 24.0f; z > -90.0f; z -= 3.0f) if (H(Q, 0.0f, z, 9) >= wl + 1.2f) { root = z; break; }
    if (root > 1e8f || H(Q, 0.0f, root + 40.0f, 9) > wl - 0.35f) return false;
    // the village's middle: 24 m behind it
    const glm::vec2 mid = turn2({ 0.0f, root - 24.0f }, q);
    const glm::dvec3 M = Q.at(mid.x, mid.y);
    const Frame F(M);
    float xl = 0.0f, xr = 0.0f;
    for (float x = 9.0f; x <= 66.0f; x += 9.5f) { if (H(F, x, 19.0f, 8) < wl + 0.7f || H(F, x, -44.0f, 6) < wl + 1.5f) break; xr = x; }
    for (float x = 9.0f; x <= 66.0f; x += 9.5f) { if (H(F, -x, 19.0f, 8) < wl + 0.7f || H(F, -x, -44.0f, 6) < wl + 1.5f) break; xl = -x; }
    if (xr - xl < 62.0f || xr < 18.0f || xl > -18.0f) return false;
    s.kind = Kind::Coast; s.G = M; s.turns = q; s.xl = xl; s.xr = xr;
    s.box = turn_box({ xl - 2.0f, -46.0f, xr + 2.0f, 18.0f }, q);
    s.fit = fit(F, s.box, wl, 8, 6);
    if (s.fit.worst > 4.0f || grade_of(s.fit) > 0.085f || s.fit.h < wl + 1.4f) return false;
    s.score = s.fit.worst + 40.0f * grade_of(s.fit) + 4.0f * (1.0f - facing) - 0.012f * (xr - xl) - 1.5f;
    return true;
}

}  // namespace

Kit parse_kit(std::string_view text) {
    Kit k;
    std::istringstream in{ std::string(text) };
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ls(line);
        std::string w;
        if (!(ls >> w) || w[0] == '#') continue;
        if (w == "piece") { Piece p; if (ls >> p.name >> p.kinds >> p.role >> p.box.x >> p.box.y >> p.box.z >> p.box.w) k.pieces.push_back(p); }
        else if (w == "way" || w == "solid" || w == "sit" || w == "stand") {
            std::string name, word; ls >> name;
            for (Piece& p : k.pieces) if (p.name == name) {
                if (w == "way") { ls >> word; p.home = word == "home"; for (glm::vec3 q; ls >> q.x >> q.y >> q.z; ) p.way.push_back(q); }
                else if (w == "solid") { if (glm::vec4 b; ls >> b.x >> b.y >> b.z >> b.w) p.solids.push_back(b); }
                else if (w == "sit") { if (Piece::Sit s; ls >> s.p.x >> s.p.y >> s.p.z >> s.yaw >> s.node.x >> s.node.y >> s.node.z) p.sits.push_back(s); }
                else if (Piece::Stand s; ls >> s.kind >> s.p.x >> s.p.y >> s.p.z >> s.yaw >> s.aim.x >> s.aim.y >> s.aim.z) p.stands.push_back(s);
            }
        }
        else k.manifest += line + "\n";
    }
    return k;
}

glm::dvec3 at(const Village& v, glm::vec2 p) { return Frame(v.G).at(p.x, p.y); }

// The village on a spot: its houses, paths and fences, each at its height.
static void lay_out(const Spot& best, sector::Id cell, float wl, const Kit& kit, const Wish& wish, Rng& r, Village& out) {
    // Everything is counted from its middle in home coordinates as a float holds them (what a package's `at` is read into).
    Village v;
    v.sector = cell; v.kind = best.kind; v.turns = best.turns;
    v.id = "sector-" + sector::name(cell);
    const glm::vec2 hf(globe::home_az(best.G));
    v.home = glm::dvec2(hf);
    v.G = globe::to_planet(globe::Chart{}, v.home.x, v.home.y);
    v.y = best.fit.h; v.grade = { best.fit.gx, best.fit.gz };
    v.name = wish.name.empty() ? pick_name(best.kind, cell, r) : wish.name;
    if (!wish.name.empty()) r.next();

    Layout L{ kit, r, best.kind == Kind::Oasis ? 'o' : best.kind == Kind::Coast ? 'c' : best.kind == Kind::Farm ? 'f' : 'm', {}, {}, {}, {} };
    const auto houses = [&](int a, int b) { const int n = a + r.i(b - a + 1); return wish.houses > 0 ? std::min(wish.houses, 24) : n; };
    glm::vec4 canon = turn_box(best.box, 4 - best.turns);
    switch (best.kind) {
    case Kind::Coast: lay_coast(L, best.xl, best.xr, houses(7, 13)); break;
    case Kind::Oasis: lay_oasis(L, 61.0f, houses(8, 16)); break;
    case Kind::Farm:  lay_farm(L, 73.0f, 46.0f, std::min(houses(3, 6), 6)); break;
    default:          lay_mountain(L, 51.0f, houses(5, 9)); break;
    }
    (void)canon;
    for (Plot& p : L.plots) {
        const Piece& pc = kit.pieces[size_t(p.piece)];
        const glm::vec4 b = L.box_of(p.piece, { p.at.x, p.at.z }, p.turns, p.mirror);
        const glm::vec2 q = turn2({ p.at.x, p.at.z }, best.turns), m = turn2({ 0.5f * (b.x + b.z), 0.5f * (b.y + b.w) }, best.turns);
        // (a house stands level on ground that runs: up by what the land rises under it, so that no floor has the hill in it; the doors
        //  of a barn and a boathouse open on a floor that is low of itself)
        const glm::vec4 t = turn_box(b, best.turns);
        const bool building = pc.role != "tree" && pc.role != "field" && pc.role != "yard" && pc.role != "beach" && pc.role != "centre";
        const float up = !building ? 0.0f : 0.3f * (std::abs(v.grade.x) * (t.z - t.x) + std::abs(v.grade.y) * (t.w - t.y)) + (pc.role == "barn" || pc.role == "shed" ? 0.14f : 0.0f);
        p.at = { q.x, pc.role == "jetty" ? wl + 1.15f - v.y : v.height_at(m) + up, q.y };
        p.turns = (p.turns + best.turns) & 3;
    }
    for (Path& p : L.paths) for (glm::vec2& q : p.pts) q = turn2(q, best.turns);
    for (Rail& q : L.rails) { q.a = turn2(q.a, best.turns); q.b = turn2(q.b, best.turns); }
    v.plots = std::move(L.plots); v.paths = std::move(L.paths); v.rails = std::move(L.rails);
    v.ground = best.box;
    out = std::move(v);
}

bool find(sector::Id cell, float wl, const Kit& kit, Village& out, const Wish& wish) {
    if (!cell.v || cell.level() != kLevel || !kit.ok()) return false;
    Rng r(cell.v * 0xD6E8FEB86659FD93ull + 15838u);      // (a constant, never the version: a village stays where it is whatever its houses become)
    const glm::dvec3 mid = sector::centre(cell);
    const double from_home = globe::ground_distance(mid, glm::dvec3(0.0, 1.0, 0.0));
    if (from_home > 12.4e6) return false;                     // (home coordinates tear on the far side: no package can stand there yet)
    // Is there land at all, and how settled is it? (cheap: a few coarse heights)
    constexpr int kLook = 4;
    float land = 0.0f; int dry_land = 0;
    glm::dvec3 look[kLook * kLook]; bool dry[kLook * kLook];
    for (int k = 0; k < kLook * kLook; ++k) {
        float l = 0.0f;
        look[k] = sector::point(cell, (0.5 + k % kLook) / kLook, (0.5 + k / kLook) / kLook);
        dry[k] = world_ground_at(look[k], wl, 5, &l) > wl;
        if (dry[k]) { ++dry_land; land = std::max(land, l); }
    }
    if (!dry_land) return false;
    // (two neighbours of which one is dry and one is wet: a coast runs between them)
    struct Pair { int a, b; };
    std::vector<Pair> coast;
    for (int j = 0; j < kLook; ++j) for (int i = 0; i < kLook; ++i) for (int q = 0; q < 2; ++q) {
        if ((q ? j : i) + 1 >= kLook) continue;
        const int a = j * kLook + i, b = q ? a + kLook : a + 1;
        if (dry[a] != dry[b]) coast.push_back(dry[a] ? Pair{ a, b } : Pair{ b, a });
    }
    const bool shore = !coast.empty();
    if (!wish.must && !r.p(shore ? 0.86 : 0.58)) return false;
    // The places it could stand: the best of some thrown points.
    Spot best;
    const int tries = wish.must ? 60 : 26;
    const auto clear_of_home = [](const glm::dvec3& G) { return globe::ground_distance(G, glm::dvec3(0.0, 1.0, 0.0)) > kHomeClear; };
    if (wish.kind == Kind::None || wish.kind == Kind::Coast) for (int k = 0; k < (wish.must ? 24 : 8) && !coast.empty(); ++k) {
        // (a point a little beside the pair's line, so that one pair gives many stretches of its coast)
        const Pair p = coast[size_t(r.i(int(coast.size())))];
        const double u = r.u(), w = r.u();
        const glm::dvec3 off = (sector::point(cell, u, w) - sector::centre(cell)) * 0.35;
        const glm::dvec3 a = glm::normalize(look[p.a] + off), b = glm::normalize(look[p.b] + off);
        if (world_ground_at(a, wl, 5, &land) <= wl || world_ground_at(b, wl, 5) > wl) continue;
        if (climate::at(a, land).dry > 0.55f && wish.kind == Kind::None) continue;      // (a desert's coast stays empty)
        Spot s;
        if (try_coast(a, b, wl, s) && sector::cell_at(s.G, kLevel) == cell && clear_of_home(s.G) && s.score < best.score) best = s;
    }
    // (a coast that can hold a village has it; else somewhere inland)
    for (int k = 0; k < tries && best.kind != Kind::Coast && wish.kind != Kind::Coast; ++k) {
        const double u = r.u(), w = r.u();
        const glm::dvec3 G = sector::point(cell, 0.06 + 0.88 * u, 0.06 + 0.88 * w);
        if (!clear_of_home(G)) continue;

        const float h = world_ground_at(G, wl, 5, &land);
        if (h <= wl + 2.0f) continue;
        const climate::Here c = climate::at(G, land);
        Spot s;
        Kind want = wish.kind;
        if (want == Kind::None) want = c.dry > 0.55f ? Kind::Oasis : h - wl > 78.0f ? Kind::Mountain : Kind::Farm;
        if (want == Kind::Oasis && c.kinds.x > 0.22f) continue;      // (not in the dune sea)
        if (h - wl < 4.0f) continue;
        s.kind = want; s.G = G; s.turns = want == Kind::Oasis ? 0 : r.i(4);
        s.box = want == Kind::Oasis ? glm::vec4(-62.0f, -62.0f, 62.0f, 62.0f) : want == Kind::Farm ? turn_box({ -74.0f, -46.0f, 74.0f, 46.0f }, s.turns) : turn_box({ -52.0f, -36.0f, 52.0f, 36.0f }, s.turns);
        // (a look at four points first: most hillsides are out at once)
        const Frame F(G);
        const float h9 = world_ground_at(G, wl, 7);
        bool steep = false;
        for (int q = 0; q < 4 && !steep; ++q) { const glm::vec2 p = turn2({ 55.0f, 0.0f }, q); steep = std::abs(world_ground_at(F.at(p.x, p.y), wl, 7) - h9) > 7.5f; }
        if (steep) continue;
        s.fit = fit(F, s.box, wl, 8, 6);
        const float g = grade_of(s.fit);
        if (s.fit.worst > (want == Kind::Mountain ? 5.0f : 3.6f) || g > (want == Kind::Mountain ? 0.085f : want == Kind::Farm ? 0.05f : 0.06f) || s.fit.low < wl + 2.5f) continue;
        s.score = s.fit.worst + 40.0f * g;
        if (s.score < best.score) best = s;
        if (best.score < 1.0f) break;
    }
    if (best.kind == Kind::None) return false;
    lay_out(best, cell, wl, kit, wish, r, out);
    return true;
}

bool find_at(glm::dvec2 home, Kind kind, int turns, float wl, const Kit& kit, Village& out, const Wish& wish) {
    if (!kit.ok() || kind == Kind::None || kind == Kind::Coast) return false;
    Spot s; s.kind = kind; s.turns = kind == Kind::Oasis ? 0 : turns & 3;
    s.G = globe::to_planet(globe::Chart{}, home.x, home.y);
    s.box = kind == Kind::Oasis ? glm::vec4(-62.0f, -62.0f, 62.0f, 62.0f) : kind == Kind::Farm ? turn_box({ -74.0f, -46.0f, 74.0f, 46.0f }, s.turns) : turn_box({ -52.0f, -36.0f, 52.0f, 36.0f }, s.turns);
    s.fit = fit(Frame(s.G), s.box, wl, 8, 6);
    if (s.fit.low < wl + 1.5f) return false;
    const sector::Id fine = sector::cell_at(s.G, 14);
    Rng r(fine.v * 0xD6E8FEB86659FD93ull + 15838u);
    lay_out(s, sector::cell_at(s.G, kLevel), wl, kit, wish, r, out);
    return true;
}

// ============================================================================ as a package
std::string manifest(const Village& v, const Kit& kit) {
    std::ostringstream o;
    o << "# " << v.name << ": a village of the planet's own, written by the game (engine/settlements.h). To make it yours: copy the folder,\n"
         "# change what you like, and name it for this sector in a register (docs/systems/places.md \"Sectors\").\n"
         "vibe-place 2\nid " << v.id << "\nversion " << kVersion << "\nplaces village.places\ncol ground.col\nlogic village.logic\nnav village.nav\n"
         "stream ground ground.mesh read 5400 free 6200\n";
    std::vector<char> used(kit.pieces.size(), 0);
    for (const Plot& p : v.plots) used[size_t(p.piece)] = 1;
    for (size_t i = 0; i < kit.pieces.size(); ++i) if (used[i]) {
        const std::string f = "pkg:village_kit/" + kit.pieces[i].name;
        o << "design " << kit.pieces[i].name << " model " << f << ".mesh col " << f << ".col far " << f << "_far.mesh\n";
    }
    char b[160];
    for (const Plot& p : v.plots) {
        std::snprintf(b, sizeof(b), "plot %s %d %d %d %.3f %.3f %.3f %d\n", kit.pieces[size_t(p.piece)].name.c_str(), p.mirror ? 1 : 0, p.colours, p.turns, double(p.at.x), double(p.at.y), double(p.at.z), p.number);
        o << b;
    }
    o << "level near in 700 out 760 draw ground:s plots\nlevel far draw ground:l2 merged\n" << kit.manifest;
    return o.str();
}

std::string places_text(const Village& v) {
    // home coordinates stretch away from home (sin t / t across): how a metre here is written there
    const glm::dvec2 c = v.home;
    const double e = 100.0;
    const glm::dvec2 jx = (globe::home_az(at(v, { float(e), 0.0f })) - globe::home_az(at(v, { float(-e), 0.0f }))) / (2.0 * e);
    const glm::dvec2 jz = (globe::home_az(at(v, { 0.0f, float(e) })) - globe::home_az(at(v, { 0.0f, float(-e) }))) / (2.0 * e);
    glm::dvec2 lo(1e18), hi(-1e18);
    for (int k = 0; k < 4; ++k) {
        const glm::dvec2 p = c + jx * double(k & 1 ? v.ground.z : v.ground.x) + jz * double(k & 2 ? v.ground.w : v.ground.y);
        lo = glm::min(lo, p); hi = glm::max(hi, p);
    }
    const double most = std::max(glm::length(jx), glm::length(jz));
    // y = g . l with l = J^-1 (p - c): the slope as home coordinates have it
    const glm::dmat2 Ji = glm::inverse(glm::dmat2(jx, jz));
    const glm::dvec2 g(double(v.grade.x) * Ji[0][0] + double(v.grade.y) * Ji[0][1], double(v.grade.x) * Ji[1][0] + double(v.grade.y) * Ji[1][1]);
    const double gl = glm::length(g), L = 90.0 * most;
    char b[900];
    int n = std::snprintf(b, sizeof(b), "place %s\n  shape rect %.2f %.2f %.2f %.2f\n  at %.2f %.3f %.2f\n  clear rocks 8\n  clear props 6\n  clear trees 6\n", v.id.c_str(), lo.x, lo.y, hi.x, hi.y, c.x, double(v.y), c.y);
    if (gl * L > 0.05) {
        const glm::dvec2 a = c - g / gl * L, d = c + g / gl * L;
        n += std::snprintf(b + n, sizeof(b) - size_t(n), "  ground slope %.3f at %.2f %.2f to %.3f at %.2f %.2f blend %.0f\n", double(v.y) - gl * L, a.x, a.y, double(v.y) + gl * L, d.x, d.y, 34.0 * most);
    } else n += std::snprintf(b + n, sizeof(b) - size_t(n), "  ground flat %.3f blend %.0f\n", double(v.y), 34.0 * most);
    std::snprintf(b + n, sizeof(b) - size_t(n), "  woods 5 %.0f\n", 38.0 * most);
    return b;
}

namespace {
struct MeshText {
    struct G { std::string name; std::string text; int tris = 0; };
    std::vector<G> groups;
    G& of(const char* n) { for (G& g : groups) if (g.name == n) return g; groups.push_back({ n, {}, 0 }); return groups.back(); }
    void tri(const char* g, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 up, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc) {
        glm::vec3 n = glm::cross(b - a, c - a);
        const float l = glm::length(n);
        if (l < 1e-7f) return;
        n /= l;
        if (glm::dot(n, up) < 0.0f) { std::swap(b, c); std::swap(ub, uc); n = -n; }
        G& q = of(g);
        char t[256];
        for (int k = 0; k < 3; ++k) {
            const glm::vec3& p = k == 0 ? a : k == 1 ? b : c; const glm::vec2& w = k == 0 ? ua : k == 1 ? ub : uc;
            std::snprintf(t, sizeof(t), "%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", double(p.x), double(p.y), double(p.z), double(n.x), double(n.y), double(n.z), double(w.x), double(w.y));
            q.text += t;
        }
        ++q.tris;
    }
    void quad(const char* g, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 up, glm::vec2 ua, glm::vec2 uc) {
        tri(g, a, b, c, up, ua, { uc.x, ua.y }, uc); tri(g, a, c, d, up, ua, uc, { ua.x, uc.y });
    }
    // A bar from a to b: `n` its side way, half as thick as `w`, from y0 to y1 over both ends' heights.
    void bar(const char* g, glm::vec3 a, glm::vec3 b, glm::vec2 n, float w, float y0, float y1) {
        const glm::vec3 s(n.x * w, 0.0f, n.y * w), l0(0, y0, 0), l1(0, y1, 0);
        const float len = glm::length(b - a), h = y1 - y0;
        quad(g, a - s + l1, b - s + l1, b + s + l1, a + s + l1, { 0, 1, 0 }, { 0, 0 }, { len, 2 * w });
        quad(g, a + s + l0, b + s + l0, b + s + l1, a + s + l1, s, { 0, 0 }, { len, h });
        quad(g, a - s + l0, b - s + l0, b - s + l1, a - s + l1, -s, { 0, 0 }, { len, h });
        quad(g, a - s + l0, a + s + l0, a + s + l1, a - s + l1, a - b, { 0, 0 }, { 2 * w, h });
        quad(g, b - s + l0, b + s + l0, b + s + l1, b - s + l1, b - a, { 0, 0 }, { 2 * w, h });
    }
};
}  // namespace

// (laid as a curve through its points, a cross-cut every 2 m)
std::vector<glm::vec2> curve(const Path& p) {
    std::vector<glm::vec2> q;
    for (size_t i = 0; i + 1 < p.pts.size(); ++i) {
        const glm::vec2 p0 = p.pts[i ? i - 1 : 0], p1 = p.pts[i], p2 = p.pts[i + 1], p3 = p.pts[std::min(i + 2, p.pts.size() - 1)];
        const int n = std::max(1, int(glm::length(p2 - p1) / 2.0f));
        for (int k = 0; k < n; ++k) { const float t = float(k) / float(n); q.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t)); }
    }
    q.push_back(p.pts.back());
    return q;
}

void ground_files(const Village& v, std::string& mesh, std::string& col) {
    MeshText M;
    std::string c = "# the paths, fences and walls of a village (engine/settlements.cpp)\n";
    char b[200];
    Rng r(v.sector.v ^ 0x5bd1e995u);
    const auto Y = [&](glm::vec2 p, float up) { return glm::vec3(p.x, v.height_at(p) + up, p.y); };
    const char* const lane_s = v.kind == Kind::Oasis ? "s.track_dry" : "s.track", * const lane_l = v.kind == Kind::Oasis ? "l2.track_dry" : "l2.track";
    for (const Path& p : v.paths) {
        const std::vector<glm::vec2> q = curve(p);
        const float w = p.width * 0.5f;
        glm::vec3 was[5]; float along = 0.0f; float ja = 0.0f, jb = 0.0f;
        for (size_t i = 0; i < q.size(); ++i) {
            const glm::vec2 d = glm::normalize(q[std::min(i + 1, q.size() - 1)] - q[i ? i - 1 : 0]), n(-d.y, d.x);
            if (i) along += glm::length(q[i] - q[i - 1]);
            ja = 0.6f * ja + r.f(-0.20f, 0.20f); jb = 0.6f * jb + r.f(-0.20f, 0.20f);
            const float x[5] = { -w - 0.55f + ja, -w + 0.1f + ja, 0.0f, w - 0.1f + jb, w + 0.55f + jb }, up[5] = { -0.14f, 0.095f, 0.125f, 0.095f, -0.14f };      // (over the ground's own small relief: at 4 cm the turf came through)
            glm::vec3 now[5];
            for (int k = 0; k < 5; ++k) now[k] = Y(q[i] + n * x[k], up[k]);
            if (i) {
                const float a0 = along - glm::length(q[i] - q[i - 1]);
                for (int k = 0; k < 4; ++k) M.quad(lane_s, was[k], now[k], now[k + 1], was[k + 1], { 0, 1, 0 }, { a0, x[k] }, { along, x[k + 1] });
                const glm::vec2 lo = glm::min(q[i - 1], q[i]) - glm::vec2(w * 0.92f), hi = glm::max(q[i - 1], q[i]) + glm::vec2(w * 0.92f);
                std::snprintf(b, sizeof(b), "nograss %.2f %.2f %.2f %.2f\n", double(lo.x), double(lo.y), double(hi.x), double(hi.y)); c += b;
            }
            for (int k = 0; k < 5; ++k) was[k] = now[k];
        }
        for (size_t i = 0; i + 1 < q.size(); i += 5) {
            const size_t j = std::min(i + 5, q.size() - 1);
            const glm::vec2 d = glm::normalize(q[j] - q[i]), n(-d.y * w, d.x * w);
            M.quad(lane_l, Y(q[i] - n, 0.14f), Y(q[j] - n, 0.14f), Y(q[j] + n, 0.14f), Y(q[i] + n, 0.14f), { 0, 1, 0 }, { 0, 0 }, { glm::length(q[j] - q[i]), 2 * w });
        }
    }
    for (const Rail& q : v.rails) {
        const float len = glm::length(q.b - q.a);
        if (len < 0.6f) continue;
        const glm::vec2 d = (q.b - q.a) / len, n(-d.y, d.x);
        const int k = std::max(1, int(std::lround(len / (q.stone ? 1.5f : 2.6f))));
        float t0 = 0.95f;
        for (int i = 0; i < k; ++i) {
            const glm::vec2 a = q.a + d * (len * float(i) / float(k)), e = q.a + d * (len * float(i + 1) / float(k));
            if (q.stone) { const float t1 = r.f(0.78f, 1.02f); M.bar("s.stone", Y(a, 0), Y(e, 0), n, 0.24f, -0.5f, 0.5f * (t0 + t1)); t0 = t1; }
            else {
                for (float y : { 0.48f, 0.92f }) M.bar("s.wood", Y(a, r.f(-0.03f, 0.03f)), Y(e, r.f(-0.03f, 0.03f)), n, 0.022f, y, y + 0.10f);
                for (int s = 0; s < (i + 1 == k ? 2 : 1); ++s) { const glm::vec2 m = s ? e : a; M.bar("s.beam", Y(m - d * 0.05f, 0), Y(m + d * 0.05f, 0), n, 0.05f, -0.4f, 1.12f); }
            }
            const glm::vec2 lo = glm::min(a, e) - glm::vec2(q.stone ? 0.24f : 0.06f), hi = glm::max(a, e) + glm::vec2(q.stone ? 0.24f : 0.06f);
            const float ya = std::min(v.height_at(a), v.height_at(e)) - 0.4f, yb = std::max(v.height_at(a), v.height_at(e)) + (q.stone ? 0.9f : 1.05f);
            std::snprintf(b, sizeof(b), "box %.2f %.2f %.2f %.2f %.2f %.2f\n", double(lo.x), double(ya), double(lo.y), double(hi.x), double(yb), double(hi.y)); c += b;
        }
        if (q.stone) M.bar("l2.stone", Y(q.a, 0), Y(q.b, 0), n, 0.24f, -0.3f, 0.9f);
    }
    mesh.clear();
    for (const MeshText::G& g : M.groups) mesh += "mesh " + g.name + " " + std::to_string(g.tris) + "\n" + g.text;
    col = std::move(c);
}

std::string logic_text(const Village& v) {
    std::ostringstream o;
    const float R = 0.5f * std::max(v.ground.z - v.ground.x, v.ground.w - v.ground.y) + 14.0f;
    static const char* what[] = { "", "an oasis in the desert", "a fishing village", "farms", "cabins in the hills" };
    o << "vibe-logic 1\narea village disc 0 0 " << int(R) << "\n\non enter village by player\n  if now > shown\n    title \"" << v.name << "\" \"" << what[int(v.kind)] << "\"\n    set shown = now + 600\n  end\n";
    if (v.kind == Kind::Oasis) for (const Plot& p : v.plots) if (p.number == 0 && p.piece >= 0) {
        // (the well: the only piece of the square - its mouth is 4 m behind its front)
        const glm::vec3 m = plots::to_site({ p.at, p.turns, p.mirror }, glm::vec3(0.0f, 0.0f, -4.0f));
        if (std::hypot(m.x, m.z) > 3.0f) continue;
        char b[160];
        std::snprintf(b, sizeof(b), "area well disc %.2f %.2f 2.4\n\non use well \"DRINK\"\n  heal 35\n  sound splash at %.2f %.2f %.2f\n  say \"Cold and clear.\" 3\n", double(m.x), double(m.z), double(m.x), double(m.y), double(m.z));
        o << "\n" << b;
        break;
    }
    return o.str();
}

bool write_package(const Village& v, const Kit& kit, const std::string& folder, std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::u8path(folder);
    const std::string man = manifest(v, kit);
    {   // already there, and the same?
        std::ifstream f(dir / "place.pkg", std::ios::binary);
        if (f) { std::ostringstream s; s << f.rdbuf(); if (s.str() == man && fs::is_regular_file(dir / "ground.mesh", ec)) return true; }
    }
    fs::create_directories(dir, ec);
    if (ec) { if (error) *error = ec.message(); return false; }
    std::string mesh, col;
    ground_files(v, mesh, col);
    const auto put = [&](const char* n, const std::string& t) {
        const fs::path tmp = dir / (std::string(n) + ".part");
        { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << t; if (!f.good()) return false; }
        fs::rename(tmp, dir / n, ec);
        return !ec;
    };
    // (the manifest last: a folder with one is whole)
    if (!put("village.places", places_text(v)) || !put("ground.mesh", mesh) || !put("ground.col", col) || !put("village.logic", logic_text(v)) || !put("village.nav", people_text(v, kit)) || !put("place.pkg", man)) {
        if (error) *error = folder + ": could not be written";
        return false;
    }
    return true;
}

}  // namespace vibe::settlements
