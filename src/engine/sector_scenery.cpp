// What stands round a tunnel's portal: sector_scenery.h.
#include "engine/sector_scenery.h"

#include "engine/sector_tunnel.h"
#include "engine/wild_trees.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vibe::sector_scenery {
namespace {
constexpr double kEnd = double(sector_roads::kPortalHalf + sector_roads::kPortalWing);      // m from the middle to a wing's end
constexpr double kPi = 3.14159265358979;

struct Shape { const char* name; float r, root; };      // (half its width, how deep its root goes under its ground line: tools/rocks/scan_boulders.py)
constexpr Shape kShapes[] = {
    { "outcrop", 2.9f, 0.7f }, { "pile", 4.6f, 0.75f }, { "stack", 4.0f, 1.7f },
    { "giant_whole", 3.8f, 1.4f }, { "giant_tall", 3.7f, 1.3f }, { "giant_split", 6.4f, 1.3f },
    { "boulder_l1", 1.5f, 0.35f }, { "boulder_l2", 2.0f, 0.45f }, { "boulder_l3", 1.6f, 0.5f }, { "boulder_l4", 2.2f, 0.7f },
    { "boulder_m1", 0.9f, 0.3f }, { "boulder_m2", 0.9f, 0.25f }, { "boulder_m3", 0.8f, 0.15f }, { "boulder_m4", 0.95f, 0.3f },
    { "boulder_s1", 0.4f, 0.1f }, { "boulder_s2", 0.4f, 0.1f }, { "boulder_s3", 0.4f, 0.1f }, { "boulder_s4", 0.4f, 0.1f },
};
const Shape* shape(const std::string& n) { for (const Shape& s : kShapes) if (n == s.name) return &s; return nullptr; }

uint32_t mix(uint32_t h) { h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return h ^ (h >> 15); }

struct Maker {
    const Site& site; glm::dvec3 foot; glm::dvec2 out, right; double opening; Scene& s; uint32_t n;
    size_t first_rock, first_plant;

    double roll() { n = mix(n + 0x9E3779B9u); return double(n >> 8) / 16777216.0; }
    double in(double a, double b) { return a + (b - a) * roll(); }
    glm::dvec2 at(double x, double z) const { return glm::dvec2(foot.x, foot.z) + right * x + out * z; }
    glm::dvec2 local(glm::dvec2 q) const { const glm::dvec2 d = q - glm::dvec2(foot.x, foot.z); return { glm::dot(d, right), glm::dot(d, out) }; }
    double high(glm::dvec2 q) const { return site.ground(q.x, q.y); }
    // which way it goes down, and how steeply (rise over run), over about `e` metres each way
    glm::dvec2 fall(glm::dvec2 q, double e) const { return glm::dvec2(high(q - glm::dvec2(e, 0.0)) - high(q + glm::dvec2(e, 0.0)), high(q - glm::dvec2(0.0, e)) - high(q + glm::dvec2(0.0, e))) / (2.0 * e); }

    bool in_the_wall(glm::dvec2 q, double r) const {      // (the portal's wall, its opening and the way into it)
        const glm::dvec2 l = local(q);
        return (std::abs(l.x) < kEnd + r && l.y > -0.9 - r && l.y < 0.9 + r) || (std::abs(l.x) < opening + 1.6 + r && l.y > -0.9 - r);
    }
    bool rock(const std::string& piece, glm::dvec2 q, double size, double turn, double lean, double sink = 0.0) {
        const Shape* k = shape(piece); const double r = double(k->r) * size;
        if (double(site.road(q.x, q.y)) < r * 0.85 + 0.9 || in_the_wall(q, r * 0.8)) return false;
        for (size_t i = first_rock; i < s.rocks.size(); ++i) {
            const double o = double(footprint(s.rocks[i].piece)) * double(s.rocks[i].size);
            if (glm::distance(glm::dvec2(s.rocks[i].p.x, s.rocks[i].p.z), q) < 0.62 * (r + o)) return false;
        }
        // (it stands in the slope: as far down as its root does not reach the ground under its lower side)
        const double y = high(q); double low = y;
        for (int a = 0; a < 12; ++a) low = std::min(low, high(q + glm::dvec2(std::cos(a * kPi / 6.0), std::sin(a * kPi / 6.0)) * (0.72 * r)));
        const double root = double(k->root) * size, down = std::clamp(y - low - 0.7 * root, 0.0, 0.85 * r);
        // (over the tube: nothing of it may come through the lining, whichever way the road bends in there)
        const glm::dvec2 l = local(q);
        if (l.y < 0.9 + r && std::abs(l.x) < opening + 1.0 + r - 0.6 * std::min(l.y, 0.0) &&
            y - down - sink * size - root - std::abs(std::sin(lean)) * r < foot.y + double(sector_roads::kPortalTop) - 0.5 + 0.11 * std::max(-l.y, 0.0)) return false;
        s.rocks.push_back({ piece, { q.x, y - down - sink * size, q.y }, float(turn), float(lean), float(size) });
        return true;
    }
    // One that looks out of the slope: its front down the hill, leant back into it.
    bool ledge(const std::string& piece, glm::dvec2 q, double size) {
        const glm::dvec2 d = fall(q, 2.0); const double t = std::atan(glm::length(d));
        const double turn = (t > 0.05 ? std::atan2(d.x, d.y) : std::atan2(out.x, out.y)) + in(-0.45, 0.45);
        return rock(piece, q, size, turn, std::clamp(0.30 * t, 0.0, 0.26) * in(0.4, 1.0), in(0.0, 0.25));
    }
    bool boulder(char kind, glm::dvec2 q, double size) {
        const std::string piece = std::string("boulder_") + kind + char('1' + int(roll() * 3.999));
        return rock(piece, q, size, in(-kPi, kPi), in(-0.22, 0.22), in(0.05, 0.22));
    }
    void group(glm::dvec2 q, double size) {      // (a boulder with its smaller ones round it, more of them below it)
        if (!boulder('l', q, size)) return;
        const glm::dvec2 d = fall(q, 2.0); const double l = glm::length(d); const glm::dvec2 down = l > 1e-3 ? d / l : out;
        for (int k = 0; k < 9; ++k) {
            const double a = in(-kPi, kPi), far = 1.6 * size + in(0.3, 2.6); const glm::dvec2 p = q + glm::dvec2(std::cos(a), std::sin(a)) * far + down * in(0.0, 1.4);
            boulder(k < 3 ? 'm' : 's', p, k < 3 ? in(0.55, 1.15) : in(0.7, 1.7));
        }
    }

    bool plant(int kind, glm::dvec2 q, double size, double apart) {
        const double road = double(site.road(q.x, q.y)), wide = kind >= wild::kFirstBush ? 0.9 : 1.9;
        if (road < wide + 0.5 || in_the_wall(q, kind == wild::JuniperMat ? 0.0 : 0.5 * wide)) return false;
        const double t = glm::length(fall(q, 1.2));
        if (t > (kind == wild::JuniperMat ? 1.55 : kind >= wild::kFirstBush ? 1.25 : 1.05)) return false;
        for (size_t i = first_plant; i < s.plants.size(); ++i) if (glm::distance(glm::dvec2(s.plants[i].p.x, s.plants[i].p.z), q) < apart) return false;
        for (size_t i = first_rock; i < s.rocks.size(); ++i) if (glm::distance(glm::dvec2(s.rocks[i].p.x, s.rocks[i].p.z), q) < 0.72 * double(footprint(s.rocks[i].piece) * s.rocks[i].size)) return false;
        s.plants.push_back({ wild::name(kind), { q.x, high(q) - 0.04 - 0.10 * t, q.y }, float(double(wild::spec(kind).height) * size) });
        return true;
    }
    // Drifts: 0..1, a dozen metres across.
    double drift(glm::dvec2 q) const {
        const auto h = [&](double x, double y) { return double(mix(uint32_t(int(x) * 374761393) ^ uint32_t(int(y) * 668265263) ^ 0x51u) >> 8) / 16777216.0; };
        const glm::dvec2 g = q / 13.0, i = glm::floor(g); glm::dvec2 f = g - i; f = f * f * (3.0 - 2.0 * f);
        return glm::mix(glm::mix(h(i.x, i.y), h(i.x + 1, i.y), f.x), glm::mix(h(i.x, i.y + 1), h(i.x + 1, i.y + 1), f.x), f.y);
    }

    void make() {
        // ---- what holds the wall: rock in the slope where each wing ends, and beyond it
        for (const double e : { -1.0, 1.0 }) {
            for (int k = 0; k < 6; ++k) if (ledge("outcrop", at(e * (kEnd + in(3.6, 5.2)), in(-2.4, 0.4)), in(1.5, 2.1))) break;
            for (int k = 0; k < 6; ++k) if (ledge(roll() < 0.5 ? "giant_whole" : "giant_tall", at(e * (kEnd + in(9.0, 15.0)), in(-6.0, 5.0)), in(0.62, 0.95))) break;
            for (int k = 0; k < 6; ++k) if (ledge("outcrop", at(e * (kEnd + in(12.0, 24.0)), in(-10.0, 9.0)), in(1.1, 1.9))) break;
            // ... at the wing's foot, off the road
            for (int k = 0; k < 7; ++k) if (boulder('l', at(e * in(opening + 3.2, kEnd + 1.0), in(1.9, 4.6)), in(0.70, 1.15))) break;
            for (int k = 0; k < 12; ++k) boulder(k < 5 ? 'm' : 's', at(e * in(opening + 2.0, kEnd + 2.5), in(1.3, 6.0)), k < 5 ? in(0.6, 1.1) : in(0.7, 1.6));
        }
        // ---- over the coping: ledges, and what lies on them
        for (int k = 0, done = 0; k < 90 && done < 4; ++k) done += ledge("outcrop", at(in(-13.0, 13.0), in(-17.0, -4.4)), in(0.7, 1.6));
        for (int k = 0; k < 4; ++k) group(at(in(-12.0, 12.0), in(-15.0, -3.6)), in(0.5, 0.95));
        for (int k = 0; k < 10; ++k) boulder(k < 4 ? 'm' : 's', at(in(-9.0, 9.0), in(-4.6, -2.4)), in(0.6, 1.2));
        // ---- along the road before it, both sides: rock where the slope is steep, boulders where it is not
        for (int k = 0, done = 0; k < 420 && done < 17; ++k) {
            const glm::dvec2 q = at(in(-48.0, 48.0), in(3.0, 96.0)); const double road = double(site.road(q.x, q.y)), t = glm::length(fall(q, 2.0));
            if (road < 1.6 || road > 17.0 || roll() > 1.15 - road / 19.0) continue;
            if (t > 0.62 && t < 1.7 && roll() < 0.55) done += ledge("outcrop", q, in(0.55, 1.25)) ? 1 : 0;
            else if (t < 1.0) { const size_t was = s.rocks.size(); group(q, in(0.40, 1.0)); done += s.rocks.size() > was ? 1 : 0; }
        }

        // ---- what grows there
        const size_t rocks = s.rocks.size();
        for (int k = 0; k < 26; ++k) plant(wild::JuniperMat, at(in(-7.4, 7.4), in(-3.0, -1.55)), in(0.7, 1.25), 0.95);      // (it hangs over the coping)
        for (size_t i = first_rock; i < rocks; ++i) {      // (at the foot of the big ones, in their lee)
            const Rock r = s.rocks[i]; const double w = double(footprint(r.piece) * r.size); if (w < 1.2) continue;
            for (int k = 0; k < (w > 2.4 ? 5 : 2); ++k) {
                const double a = in(-kPi, kPi); const int kind = roll() < 0.45 ? wild::JuniperMat : roll() < 0.4 ? wild::DwarfPine : roll() < 0.5 ? wild::RowanShoot : wild::Gorse;
                plant(kind, glm::dvec2(r.p.x, r.p.z) + glm::dvec2(std::cos(a), std::sin(a)) * (w * in(0.78, 1.15)), in(0.55, 1.0), 1.1);
            }
        }
        for (int k = 0, done = 0; k < 1500 && done < 34; ++k) {      // (small trees: not near the opening, not before it)
            const glm::dvec2 q = at(in(-58.0, 58.0), in(-34.0, 96.0)), l = local(q); const double road = double(site.road(q.x, q.y));
            if (road < 4.2 || road > 44.0 || (std::abs(l.x) < 9.5 && l.y > -5.0 && l.y < 14.0) || drift(q) < 0.44) continue;
            static constexpr int kTrees[] = { wild::MountainBirch, wild::YoungSpruce, wild::StormPine, wild::Rowan, wild::YoungPine, wild::MountainBirch, wild::SpireSpruce, wild::YoungFir, wild::JuniperTree };
            const int kind = kTrees[int(roll() * 8.999)];
            done += plant(kind, q, kind == wild::SpireSpruce ? in(0.34, 0.6) : in(0.62, 1.12), 3.4) ? 1 : 0;
        }
        for (int k = 0, done = 0; k < 4000 && done < 150; ++k) {      // (bushes, in drifts)
            const glm::dvec2 q = at(in(-50.0, 50.0), in(-26.0, 96.0)); const double road = double(site.road(q.x, q.y)), t = drift(q + glm::dvec2(71.0, 19.0));
            if (road < 1.5 || road > 30.0 || t < 0.40 || roll() > 1.5 * t) continue;
            static constexpr int kBushes[] = { wild::JuniperMat, wild::DwarfPine, wild::JuniperMat, wild::Gorse, wild::RowanShoot, wild::DwarfPine, wild::HawthornBush, wild::JuniperMat };
            const int kind = road < 2.6 ? int(wild::JuniperMat) : kBushes[int(std::fmod(drift(q * 1.7 + glm::dvec2(5.0, 143.0)) * 9.0 + 2.4 * roll(), 7.999))];
            done += plant(kind, q, in(0.55, 1.15), 1.25) ? 1 : 0;
        }
    }
};
}  // namespace

float footprint(const std::string& piece) { const Shape* s = shape(piece); return s ? s->r : 0.0f; }

void portal(const Site& site, const glm::dvec3& foot, glm::dvec2 out, float opening, uint32_t seed, Scene& scene) {
    out = glm::normalize(out);
    Maker{ site, foot, out, { -out.y, out.x }, double(opening), scene, seed * 2654435761u + 1u, scene.rocks.size(), scene.plants.size() }.make();
}

std::string lines(const Scene& s, const std::function<glm::dvec3(const glm::dvec3&)>& own) {
    std::string o; char b[160];
    for (const Rock& r : s.rocks) { const glm::dvec3 p = own(r.p); std::snprintf(b, sizeof(b), "rock %s %.2f %.2f %.2f %.2f %.2f %.2f\n", r.piece.c_str(), p.x, p.y, p.z, double(r.yaw), double(r.tilt), double(r.size)); o += b; }
    for (const Plant& q : s.plants) { const glm::dvec3 p = own(q.p); std::snprintf(b, sizeof(b), "plant %s %.2f %.2f %.2f %.2f out\n", q.kind.c_str(), p.x, p.y, p.z, double(q.height)); o += b; }
    return o;
}
}  // namespace vibe::sector_scenery
