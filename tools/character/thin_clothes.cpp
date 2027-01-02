// thin_clothes [--write] [--more=<share>] <mh_x_body_lod0.qchar> ...     (2027-01-02; docs/systems/characters.md "Clothes that stay outside")
//
// THE CLOTHES OF THE COARSER LEVELS, MADE OF THE FINE ONES. They used to be thinned panel by panel: a notch in a sweater's hem at the hip,
// open seams down a trouser leg, a corner gone from a cuff. The fine clothes are one closed cloth since tools/character/close_holes.py
// (both sides of every seam have the same points), and this thins that cloth as one: what lies together stays together. As many
// triangles as the level had for its clothes, so it costs the same. Stitches too thin to be seen at the level go first.
// Only the clothes (regions 18, 19, 26, 28 of uv.x) are replaced; skin, shoes, kit and the bones stay the file's own. Every vertex is one of the
// fine level's, with its bones and its picture. Run after close_holes.py, before loose_tops.py / covered_skin.py / cloth_room.py.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <numeric>
#include <string>
#include <vector>

#include <meshoptimizer.h>

namespace {

struct Vtx { float p[3], n[3], uv[2]; uint8_t bone[4], weight[4]; };
static_assert(sizeof(Vtx) == 40);

struct File {
    uint32_t bones = 0;
    std::vector<char> table;
    std::vector<Vtx> v;
    std::vector<uint32_t> i;
    bool read(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        char magic[4]; uint32_t n[3];
        if (!f.read(magic, 4) || std::memcmp(magic, "QCH1", 4) || !f.read(reinterpret_cast<char*>(n), 12)) return false;
        bones = n[0]; table.resize(size_t(n[0]) * 60); v.resize(n[1]); i.resize(n[2]);
        f.read(table.data(), std::streamsize(table.size()));
        f.read(reinterpret_cast<char*>(v.data()), std::streamsize(v.size() * sizeof(Vtx)));
        f.read(reinterpret_cast<char*>(i.data()), std::streamsize(i.size() * 4));
        return bool(f);
    }
    bool write(const std::string& path) const {
        std::ofstream f(path, std::ios::binary);
        const uint32_t n[3] = {bones, uint32_t(v.size()), uint32_t(i.size())};
        f.write("QCH1", 4); f.write(reinterpret_cast<const char*>(n), 12); f.write(table.data(), std::streamsize(table.size()));
        f.write(reinterpret_cast<const char*>(v.data()), std::streamsize(v.size() * sizeof(Vtx)));
        f.write(reinterpret_cast<const char*>(i.data()), std::streamsize(i.size() * 4));
        return bool(f);
    }
};

int region(const Vtx& v) { return int(std::floor(v.uv[0] / 4.0f + 1e-4f)); }
bool cloth(const Vtx& v) { const int r = region(v); return r == 18 || r == 19 || r == 26 || r == 28; }

double area(const std::vector<Vtx>& v, const uint32_t* t) {
    double a[3], b[3];
    for (int k = 0; k < 3; ++k) { a[k] = double(v[t[1]].p[k]) - v[t[0]].p[k]; b[k] = double(v[t[2]].p[k]) - v[t[0]].p[k]; }
    const double x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    return 0.5 * std::sqrt(x * x + y * y + z * z);
}
double total(const std::vector<Vtx>& v, const std::vector<uint32_t>& i) {
    double s = 0; for (size_t k = 0; k + 2 < i.size(); k += 3) s += area(v, &i[k]); return s;
}

// The triangles without the pieces that are a stitch: no wider than `wide` on average (twice the surface over the free edge).
std::vector<uint32_t> without_stitches(const std::vector<Vtx>& v, const std::vector<uint32_t>& tris, double wide) {
    std::vector<uint32_t> same(v.size());
    meshopt_generatePositionRemap(same.data(), &v[0].p[0], v.size(), sizeof(Vtx));
    std::vector<uint32_t> up(v.size()); std::iota(up.begin(), up.end(), 0u);
    auto find = [&](uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t k = 0; k < tris.size(); k += 3)
        for (int e = 0; e < 3; ++e) {
            const uint32_t a = same[tris[k + e]], b = same[tris[k + (e + 1) % 3]];
            up[find(a)] = find(b); ++edges[{std::min(a, b), std::max(a, b)}];
        }
    std::map<uint32_t, double> free, surface;
    for (const auto& [e, n] : edges) if (n == 1) {
        double d = 0; for (int k = 0; k < 3; ++k) { const double x = double(v[e.first].p[k]) - v[e.second].p[k]; d += x * x; }
        free[find(e.first)] += std::sqrt(d);
    }
    for (size_t k = 0; k < tris.size(); k += 3) surface[find(same[tris[k]])] += area(v, &tris[k]);
    std::vector<uint32_t> out; out.reserve(tris.size());
    for (size_t k = 0; k < tris.size(); k += 3) {
        const uint32_t p = find(same[tris[k]]);
        if (2.0 * surface[p] > wide * free[p]) out.insert(out.end(), &tris[k], &tris[k] + 3);
    }
    return out;
}

}   // namespace

int main(int argc, char** argv) {
    bool write = false; float more = 1.0f; int bad = 0;
    for (int a = 1; a < argc; ++a) {
        const std::string path = argv[a];
        if (path == "--write") { write = true; continue; }
        if (path.rfind("--more=", 0) == 0) { more = float(std::atof(path.c_str() + 7)); continue; }
        File fine;
        const size_t at = path.rfind("_lod0.qchar");
        if (at == std::string::npos || !fine.read(path)) { std::printf("%s: not a body's finest level\n", path.c_str()); ++bad; continue; }
        std::vector<uint32_t> all;
        for (size_t k = 0; k < fine.i.size(); k += 3) if (cloth(fine.v[fine.i[k]])) all.insert(all.end(), &fine.i[k], &fine.i[k] + 3);
        if (all.size() < 300) continue;
        // where the picture breaks: two vertices on one place whose pictures lie apart
        std::vector<uint32_t> same(fine.v.size());
        meshopt_generatePositionRemap(same.data(), &fine.v[0].p[0], fine.v.size(), sizeof(Vtx));
        std::vector<unsigned char> hold(fine.v.size(), 0);
        for (const uint32_t x : all) {
            const Vtx& a = fine.v[x]; const Vtx& b = fine.v[same[x]];
            if (std::fabs(a.uv[0] - b.uv[0]) + std::fabs(a.uv[1] - b.uv[1]) > 0.004f) hold[x] = hold[same[x]] = meshopt_SimplifyVertex_Protect;
        }
        for (const uint32_t x : all) hold[x] |= hold[same[x]];
        for (int level = 1; level <= 2; ++level) {
            const std::string to = path.substr(0, at) + "_lod" + char('0' + level) + ".qchar";
            File old;
            if (!old.read(to)) continue;
            if (old.table != fine.table) { std::printf("%s: other bones\n", to.c_str()); ++bad; continue; }
            File out; out.bones = old.bones; out.table = old.table;
            std::vector<uint32_t> was; size_t first = old.i.size();
            for (size_t k = 0; k < old.i.size(); k += 3) if (cloth(old.v[old.i[k]])) { was.insert(was.end(), &old.i[k], &old.i[k] + 3); first = std::min(first, k); }
            const size_t budget = size_t(float(was.size() / 3) * more) * 3;
            const std::vector<uint32_t> src = without_stitches(fine.v, all, level == 1 ? 0.004 : 0.010);
            const float w[5] = {0.35f, 0.35f, 0.35f, 0.5f, 0.5f};
            std::vector<uint32_t> low(src.size());
            float err = 0.0f;
            size_t n = meshopt_simplifyWithAttributes(low.data(), src.data(), src.size(), &fine.v[0].p[0], fine.v.size(), sizeof(Vtx), &fine.v[0].n[0], sizeof(Vtx),
                                                      w, 5, nullptr, budget, level == 1 ? 0.03f : 0.025f, meshopt_SimplifyErrorAbsolute | meshopt_SimplifySparse, &err);
            // Held up by the corners where many seams meet? First those go where the picture runs on and only the shade breaks; where two places
            // of the picture meet (a pocket's edge, a rib: a smudge when it goes) not before the level would be over by `over`, or its shape off by `off`.
            const float off = level == 1 ? 0.016f : 0.020f;
            const size_t over = level == 1 ? budget / 4 : budget / 2;
            int step = 0;
            for (step = 0; step < 2 && (n > budget + (step ? over : budget / 20) || err > off); ++step)
                n = meshopt_simplifyWithAttributes(low.data(), src.data(), src.size(), &fine.v[0].p[0], fine.v.size(), sizeof(Vtx), &fine.v[0].n[0], sizeof(Vtx),
                                                   w, 5, step ? nullptr : hold.data(), step ? budget : budget + over / 6 * 3, level == 1 ? 0.03f : 0.025f, meshopt_SimplifyErrorAbsolute | meshopt_SimplifySparse | meshopt_SimplifyPermissive, &err);
            low.resize(n);
            meshopt_optimizeVertexCache(low.data(), low.data(), low.size(), fine.v.size());
            // the file: its own triangles, with the clothes where the clothes began; its own vertices still in use, then the new ones
            std::vector<uint32_t> own(old.v.size(), ~0u), now(fine.v.size(), ~0u);
            auto take_own = [&](uint32_t x) { if (own[x] == ~0u) { own[x] = uint32_t(out.v.size()); out.v.push_back(old.v[x]); } return own[x]; };
            auto take_new = [&](uint32_t x) { if (now[x] == ~0u) { now[x] = uint32_t(out.v.size()); out.v.push_back(fine.v[x]); } return now[x]; };
            for (size_t k = 0; k <= old.i.size(); k += 3) {
                if (k == first) for (const uint32_t x : low) out.i.push_back(take_new(x));
                if (k < old.i.size() && !cloth(old.v[old.i[k]])) for (int e = 0; e < 3; ++e) out.i.push_back(take_own(old.i[k + e]));
            }
            const size_t slash = to.find_last_of("/\\");
            std::printf("%-44s clothes %5zu -> %5zu triangles (%zu asked%s), off by %4.1f mm, surface %.2f -> %.2f of the fine %.2f m2; vertices %zu -> %zu\n", to.c_str() + (slash == std::string::npos ? 0 : slash + 1),
                        was.size() / 3, low.size() / 3, budget / 3, step == 2 ? ", picture edges let go" : step ? ", shade edges let go" : "", double(err) * 1000.0, total(old.v, was), total(fine.v, low), total(fine.v, src), old.v.size(), out.v.size());
            if (write && !out.write(to)) { std::printf("%s: could not be written\n", to.c_str()); ++bad; }
        }
    }
    return bad ? 1 : 0;
}
