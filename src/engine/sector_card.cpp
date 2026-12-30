// A place as it looks from far away: sector_card.h.
#include "engine/sector_card.h"

#include "engine/globe.h"
#include "engine/place_package.h"
#include "engine/place_plots.h"
#include "engine/resource.h"
#include "engine/world_places.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace vibe::sector_card {
namespace {
constexpr int kSub = 3;                           // looked at on a grid this much finer
uint8_t root8(float v) { return uint8_t(std::lround(255.0f * std::sqrt(std::clamp(v, 0.0f, 1.0f)))); }
float   lin8(uint8_t v) { const float f = float(v) / 255.0f; return f * f; }

// ---- A .mesh file: groups `mesh <set>.<material>[@<m>] <triangles>`, then three lines a triangle, eight numbers each.
template <class F> bool each_triangle(std::string_view text, F&& f) {
    size_t at = 0;
    std::string group;
    glm::vec3 p[3]; int k = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string_view::npos) end = text.size();
        std::string_view l = text.substr(at, end - at);
        at = end + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.remove_suffix(1);
        if (l.empty() || l[0] == '#') continue;
        if (l.substr(0, 5) == "mesh ") { const size_t e = l.find(' ', 5); group = std::string(l.substr(5, e == std::string_view::npos ? e : e - 5)); k = 0; continue; }
        if (group.empty()) return false;
        char b[96]; const size_t n = std::min(l.size(), sizeof(b) - 1);
        std::memcpy(b, l.data(), n); b[n] = 0;
        char* c = b;
        for (int a = 0; a < 3; ++a) { char* was = c; p[k][a] = std::strtof(c, &c); if (c == was || !std::isfinite(p[k][a])) return false; }
        if (++k == 3) { k = 0; if (!f(group, p)) return false; }
    }
    return true;
}
// `<set>.<material>[@<m>]`
void split(const std::string& group, std::string& set, std::string& material) {
    const size_t d = group.find('.');
    set = d == std::string::npos ? std::string() : group.substr(0, d);
    material = d == std::string::npos ? group : group.substr(d + 1);
    if (const size_t a = material.find('@'); a != std::string::npos) material.resize(a);
}
struct Look { glm::vec3 colour{0.5f}; float light = 0.0f; };
Look look_of(const place_package::Package& p, const std::string& set, const std::string& material, int colours) {
    Look k;
    const place_package::Material* m = p.material(set, material);
    if (!m) return k;
    int tex = m->tex; glm::vec3 tint = m->tint;
    if (const place_package::Colour* c = colours >= 0 ? p.colour(colours, material) : nullptr) { tex = c->tex; tint = c->tint; }
    k.colour = glm::clamp(slot_colour(tex) * tint, 0.0f, 1.0f);
    // (a pane by night: about a third of a village's windows are lit; a lamp's own glow)
    if (m->night == place_package::Material::kPlotWindow) k.light = 0.33f * m->night_v.y;
    else if (m->night == place_package::Material::kWindow) k.light = 0.5f * std::max(m->night_v.x, std::max(m->night_v.y, m->night_v.z));
    else if (m->night == place_package::Material::kLamp) k.light = 0.5f * m->night_v.y;
    else k.light = 0.2f * std::max(m->glow.x, std::max(m->glow.y, m->glow.z));
    if (tex <= -92 && tex >= -95) k.light = 0.03f;      // (its lit rooms, seen through a coated pane: as facade_glass.glsl has them from afar)
    if (tex <= -96 && tex >= -107) k.light = 0.6f;       // (a wall of light: shaders/media_wall.glsl)
    return k;
}
}  // namespace

float Card::half() const {
    const float x = std::max(std::abs(x0), std::abs(x0 + float(nx) * cell)), z = std::max(std::abs(z0), std::abs(z0 + float(nz) * cell));
    return std::sqrt(x * x + z * z);
}

// (measured 2026-12-28 from the pictures the slots are loaded from; what is not here is a middling grey)
glm::vec3 slot_colour(int slot) {
    struct S { int slot; float r, g, b; };
    static constexpr S k[] = {
        { 0, .331f, .257f, .155f }, { 1, .398f, .363f, .256f }, { 2, .436f, .279f, .132f }, { 3, .894f, .674f, .283f }, { 4, .013f, .089f, .187f }, { 5, .315f, .269f, .127f },
        { 6, .155f, .114f, .087f }, { 7, .050f, .052f, .054f }, { 8, .101f, .078f, .030f }, { 9, .153f, .140f, .107f }, { 10, .531f, .460f, .321f }, { 11, .574f, .582f, .585f },
        { 13, .381f, .118f, .062f }, { 14, .225f, .194f, .117f }, { 16, .255f, .193f, .082f }, { 17, .123f, .090f, .066f }, { 20, .177f, .137f, .083f }, { 23, .303f, .305f, .312f },
        { 24, .181f, .175f, .162f }, { 25, .316f, .043f, .005f }, { 26, .618f, .279f, .075f }, { 27, .487f, .432f, .376f }, { 28, .237f, .235f, .226f }, { 29, .217f, .216f, .208f },
        { 32, .189f, .189f, .189f }, { 33, .125f, .127f, .107f }, { 34, .094f, .101f, .032f }, { 35, .301f, .214f, .080f }, { 37, .224f, .083f, .049f }, { 38, .101f, .100f, .099f },
        { 39, .386f, .370f, .338f }, { 40, .689f, .662f, .609f }, { 41, .414f, .376f, .335f }, { 42, .770f, .767f, .766f }, { 48, .719f, .695f, .649f }, { 49, .682f, .675f, .645f },
        { 50, .486f, .414f, .348f }, { 51, .613f, .613f, .613f }, { 52, .325f, .204f, .096f }, { 57, .018f, .018f, .019f }, { 58, .294f, .211f, .185f }, { 63, .371f, .363f, .336f },
        { 64, .575f, .575f, .587f }, { 65, .032f, .033f, .033f }, { 80, .181f, .210f, .224f }, { 82, .121f, .127f, .124f }, { 89, .339f, .316f, .308f }, { 90, .509f, .464f, .410f },
        { 91, .433f, .269f, .149f }, { 92, .222f, .232f, .244f }, { 94, .274f, .224f, .129f } };
    if (slot <= -92 && slot >= -95) return { .125f, .165f, .215f };      // (a wall of glass: what it mirrors, shaders/facade_glass.glsl)
    if (slot <= -96 && slot >= -99) return { .10f, .08f, .13f };        // (a wall of light, by day)
    if (slot < 0) return glm::vec3(1.0f);
    for (const S& s : k) if (s.slot == slot) return { s.r, s.g, s.b };
    return glm::vec3(0.32f);
}

void Sheet::triangle(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 colour, float light) { tris_.push_back({ { a, b, c }, colour, light }); }

Card Sheet::make() const {
    Card out;
    if (tris_.empty()) return out;
    glm::vec2 lo(1e30f), hi(-1e30f);
    float top = 1.0f;
    for (const Tri& t : tris_) for (const glm::vec3& p : t.p) { lo = glm::min(lo, glm::vec2(p.x, p.z)); hi = glm::max(hi, glm::vec2(p.x, p.z)); top = std::max(top, p.y); }
    const float across = std::max(hi.x - lo.x, hi.y - lo.y);
    // (as fine as the place is small: half a metre's steps, so that its neighbours' cards have the same)
    out.cell = std::max({ kCellLeast, across / float(kSideMost - 2), std::min(across / kCellGrid, 6.0f) });
    out.cell = std::ceil(out.cell * 2.0f) * 0.5f;
    out.step = std::max(0.25f, std::ceil(top / 255.0f * 8.0f) / 8.0f);
    out.x0 = std::floor(lo.x / out.cell) * out.cell; out.z0 = std::floor(lo.y / out.cell) * out.cell;
    out.nx = std::clamp(int(std::ceil((hi.x - out.x0) / out.cell)), 1, kSideMost); out.nz = std::clamp(int(std::ceil((hi.y - out.z0) / out.cell)), 1, kSideMost);
    const int sx = out.nx * kSub, sz = out.nz * kSub;
    const float s = out.cell / float(kSub);
    std::vector<float> high(size_t(sx) * size_t(sz), -1e9f);
    std::vector<int>   who(high.size(), -1);
    struct Wall { glm::vec3 c{0.0f}; float a = 0.0f; };
    std::vector<Wall>  walls(size_t(out.nx) * size_t(out.nz));
    std::vector<float> lights(walls.size(), 0.0f);
    const auto cell_of = [&](float x, float z) {
        return size_t(std::clamp(int((z - out.z0) / out.cell), 0, out.nz - 1)) * size_t(out.nx) + size_t(std::clamp(int((x - out.x0) / out.cell), 0, out.nx - 1));
    };
    for (size_t i = 0; i < tris_.size(); ++i) {
        const Tri& t = tris_[i];
        const glm::vec3 n = glm::cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
        const float area = 0.5f * glm::length(n);
        if (area < 1e-5f) continue;
        const glm::vec3 m = (t.p[0] + t.p[1] + t.p[2]) / 3.0f;
        if (std::abs(n.y) < area) {               // (steeper than 60 degrees: a wall)
            // (a long wall is many cells': a sample every so often)
            const float wide = std::max(glm::distance(t.p[0], t.p[1]), std::max(glm::distance(t.p[1], t.p[2]), glm::distance(t.p[2], t.p[0])));
            const int k = std::clamp(int(wide / out.cell) + 1, 1, 24);
            const float part = area / float(k * k);
            for (int a = 0; a < k; ++a) for (int b = 0; b < k; ++b) {
                float u = (float(a) + 0.5f) / float(k), v = (float(b) + 0.5f) / float(k);
                if (u + v > 1.0f) { u = 1.0f - u; v = 1.0f - v; }
                const glm::vec3 q = t.p[0] + (t.p[1] - t.p[0]) * u + (t.p[2] - t.p[0]) * v;
                Wall& w = walls[cell_of(q.x, q.z)];
                w.c += t.colour * part; w.a += part;
                lights[cell_of(q.x, q.z)] += t.light * part;
            }
        } else lights[cell_of(m.x, m.z)] += t.light * area;
        // from above
        glm::vec2 a(t.p[0].x, t.p[0].z), b(t.p[1].x, t.p[1].z), c(t.p[2].x, t.p[2].z);
        const float det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::abs(det) < 1e-6f) continue;
        const auto lohi = [&](float v0, float v1, float v2, float o, int most, int& i0, int& i1) {
            i0 = std::max(0, int(std::floor((std::min({ v0, v1, v2 }) - o) / s - 0.5f))); i1 = std::min(most - 1, int(std::ceil((std::max({ v0, v1, v2 }) - o) / s - 0.5f)));
        };
        int x0, x1, z0, z1;
        lohi(a.x, b.x, c.x, out.x0, sx, x0, x1); lohi(a.y, b.y, c.y, out.z0, sz, z0, z1);
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
            const glm::vec2 q(out.x0 + (float(x) + 0.5f) * s, out.z0 + (float(z) + 0.5f) * s);
            const float v = ((q.x - a.x) * (c.y - a.y) - (c.x - a.x) * (q.y - a.y)) / det, w = ((b.x - a.x) * (q.y - a.y) - (q.x - a.x) * (b.y - a.y)) / det;
            if (v < -1e-4f || w < -1e-4f || v + w > 1.0002f) continue;
            const float h = t.p[0].y + (t.p[1].y - t.p[0].y) * v + (t.p[2].y - t.p[0].y) * w;
            const size_t k = size_t(z) * size_t(sx) + size_t(x);
            if (h > high[k]) { high[k] = h; who[k] = int(i); }
        }
    }
    out.cells.resize(walls.size());
    for (int j = 0; j < out.nz; ++j) for (int i = 0; i < out.nx; ++i) {
        glm::vec3 sum(0.0f); float h = 0.0f, h_most = -1e9f; int n = 0;
        for (int b = 0; b < kSub; ++b) for (int a = 0; a < kSub; ++a) {
            const size_t k = size_t(j * kSub + b) * size_t(sx) + size_t(i * kSub + a);
            if (who[k] < 0) continue;
            ++n; sum += tris_[size_t(who[k])].colour; h_most = std::max(h_most, high[k]);
        }
        const size_t k = size_t(j) * size_t(out.nx) + size_t(i);
        Cell& q = out.cells[k];
        if (n) {
            // (what stands in it, not the yard beside it: the height of those of its points that are near its highest)
            int nh = 0;
            for (int b = 0; b < kSub; ++b) for (int a = 0; a < kSub; ++a) {
                const size_t e = size_t(j * kSub + b) * size_t(sx) + size_t(i * kSub + a);
                if (who[e] >= 0 && high[e] > 0.5f * h_most) { h += high[e]; ++nh; }
            }
            sum /= float(n);
            for (int a = 0; a < 3; ++a) q.top[a] = root8(sum[a]);
            q.cover = uint8_t(std::lround(255.0f * float(n) / float(kSub * kSub)));
            q.high = uint8_t(std::clamp(int(std::lround(h / float(std::max(nh, 1)) / out.step)), 0, 255));
            if (walls[k].a > 0.2f) { const glm::vec3 w = walls[k].c / walls[k].a; for (int a = 0; a < 3; ++a) q.wall[a] = std::max<uint8_t>(1, root8(w[a])); }
        }
        // (1: a cell as good as covered with lit panes)
        q.light = root8(lights[k] / (out.cell * out.cell));
        if (!n && q.light) q.cover = 1;
    }
    return out;
}

bool of_package(const std::string& folder, Card& out, std::string* error, const places::Registry* level) {
    const auto bad = [&](const std::string& w) { if (error) *error = w; return false; };
    place_package::Package p;
    std::string err;
    const res::Blob m = res::read("file:" + folder + "/place.pkg");
    if (!m.ok) return bad("no place.pkg in " + folder);
    if (!place_package::parse(m.text(), p, &err)) return bad("place.pkg, " + err);
    if (p.boxes[0].has_foot) { if (error) error->clear(); return false; }      // (it hangs in the air: no picture of it on the land)
    places::Registry R;
    const places::Place* at = nullptr;
    if (!p.places.empty()) {
        const res::Blob g = res::read("file:" + folder + "/" + p.places);
        if (!g.ok || !R.parse(g.text(), &err)) return bad(p.places + (g.ok ? ", " + err : " is not there"));
        at = R.find(p.id);
        if (!at && R.all().size() == 1) at = &R.all()[0];
    }
    if ((!at || !at->has_at) && level) at = level->find(p.id);
    if (!at || !at->has_at) return bad(folder + ": where does it stand? No `at` in " + (p.places.empty() ? std::string("any list") : p.places));
    const auto path = [&](const std::string& f) { return place_package::Package::foreign(f) ? f : "file:" + folder + "/" + f; };
    Sheet sheet;
    size_t most = 4000000;                        // triangles looked at: a place's far model is small
    std::unordered_map<std::string, std::string> files;
    const auto text = [&](const std::string& f) -> const std::string* {
        const auto it = files.find(f);
        if (it != files.end()) return it->second.empty() ? nullptr : &it->second;
        const res::Blob b = res::read(path(f));
        std::string& t = files[f];
        if (b.ok) t = std::string(b.text());
        return t.empty() ? nullptr : &t;
    };
    const auto draw = [&](const std::string& file, const std::vector<std::string>& sets, int colours, const plots::Placement* on) {
        const std::string* t = text(file);
        if (!t) return bad(file + " is not there");
        std::unordered_map<std::string, std::pair<bool, Look>> looks;
        const bool ok = each_triangle(*t, [&](const std::string& group, const glm::vec3* q) {
            auto it = looks.find(group);
            if (it == looks.end()) {
                std::string set, mat; split(group, set, mat);
                const bool in = std::any_of(sets.begin(), sets.end(), [&](const std::string& s) { return s == "*" || s == set; });
                it = looks.emplace(group, std::make_pair(in, in ? look_of(p, set, mat, colours) : Look{})).first;
            }
            if (!it->second.first) return true;
            if (most-- == 0) return false;
            if (on) sheet.triangle(plots::to_site(*on, q[0]), plots::to_site(*on, q[1]), plots::to_site(*on, q[2]), it->second.second.colour, it->second.second.light);
            else sheet.triangle(q[0], q[1], q[2], it->second.second.colour, it->second.second.light);
            return true;
        });
        return ok || bad(file + ": not a model this reads (a .mesh of text), or far too large a far model");
    };
    if (p.levels.empty() || p.implicit) { for (const std::string& f : p.models) if (!draw(f, { "*" }, -1, nullptr)) return false; }
    else {
        const place_package::Level& far_one = p.levels.back();
        std::vector<std::pair<int, std::vector<std::string>>> by;
        for (const place_package::DrawRef& d : far_one.draw) {
            auto it = std::find_if(by.begin(), by.end(), [&](const auto& b) { return b.first == d.stream; });
            if (it == by.end()) { by.push_back({ d.stream, {} }); it = by.end() - 1; }
            it->second.push_back(d.set);
        }
        const auto road = [&](int s) { return s >= 0 && size_t(s) < p.streams.size() && p.streams[size_t(s)].file.ends_with(".ways"); };
        if (p.plots.empty() && !by.empty() && std::all_of(by.begin(), by.end(), [&](const auto& b) { return road(b.first); })) return bad("");      // (a road between places: too thin to be seen from afar)
        for (const auto& [s, sets] : by) if (s >= 0 && size_t(s) < p.streams.size() && !road(s) &&      // (its roads are no model, and too thin: a place that had some had no card at all, 2026-12-29)
                                               !p.streams[size_t(s)].file.empty() && !draw(p.streams[size_t(s)].file, sets, -1, nullptr)) return false;
        for (const place_package::Plot& q : p.plots) {
            const place_package::Design& d = p.designs[size_t(q.design)];
            const plots::Placement on{ q.at, q.turns, q.mirror };
            if (!draw(d.skyline.empty() ? d.model : d.skyline, { p.plot_rules.box }, q.colours, &on)) return false;
        }
    }
    if (sheet.empty()) return bad("its last level draws nothing");
    out = sheet.make();
    out.id = p.id; out.version = p.version;
    out.G = globe::to_planet(globe::Chart{}, double(at->at.x), double(at->at.z));
    out.y = at->at.y;
    return true;
}

bool read_kit(const settlements::Kit& kit, KitPieces& out) {
    out = {};
    out.manifest = kit.manifest;
    for (const settlements::Piece& p : kit.pieces) {
        std::vector<KitPieces::Tri> v;
        const res::Blob b = res::read("pkg:village_kit/" + p.name + "_far.mesh");
        if (b.ok) {
            std::string last; int id = 0;
            each_triangle(b.text(), [&](const std::string& group, const glm::vec3* q) {
                if (group != last) {
                    last = group;
                    std::string set, mat; split(group, set, mat);
                    const auto it = std::find(out.materials.begin(), out.materials.end(), mat);
                    id = int(it - out.materials.begin());
                    if (it == out.materials.end()) out.materials.push_back(mat);
                }
                v.push_back({ { q[0], q[1], q[2] }, id });
                return true;
            });
        }
        out.pieces.push_back(std::move(v));
    }
    return std::any_of(out.pieces.begin(), out.pieces.end(), [](const auto& v) { return !v.empty(); });
}

bool of_village(const settlements::Village& v, const settlements::Kit& kit, const KitPieces& K, Card& out) {
    // (the kit's materials and colours, read once: every village's manifest carries them all)
    static thread_local place_package::Package p;
    static thread_local std::string of;
    if (of != K.manifest) { p = {}; if (!place_package::parse(settlements::manifest(v, kit), p, nullptr)) return false; of = K.manifest; }
    Sheet sheet;
    std::unordered_map<int, Look> looks;
    for (const settlements::Plot& q : v.plots) {
        if (size_t(q.piece) >= K.pieces.size()) continue;
        const plots::Placement on{ q.at, q.turns, q.mirror };
        for (const KitPieces::Tri& t : K.pieces[size_t(q.piece)]) {
            const int key = t.material * 64 + (q.colours & 63);
            auto it = looks.find(key);
            if (it == looks.end()) it = looks.emplace(key, look_of(p, "l2", K.materials[size_t(t.material)], q.colours)).first;
            sheet.triangle(plots::to_site(on, t.p[0]), plots::to_site(on, t.p[1]), plots::to_site(on, t.p[2]), it->second.colour, it->second.light);
        }
    }
    const glm::vec3 track = look_of(p, "l2", v.kind == settlements::Kind::Oasis ? "track_dry" : "track", -1).colour;
    for (const settlements::Path& path : v.paths) {
        const std::vector<glm::vec2> c = settlements::curve(path);
        for (size_t i = 0; i + 4 < c.size() + 3 && i + 1 < c.size(); i += 4) {
            const glm::vec2 a = c[i], b = c[std::min(i + 4, c.size() - 1)], d = b - a;
            const float l = glm::length(d);
            if (l < 0.1f) continue;
            const glm::vec2 s = glm::vec2(-d.y, d.x) / l * (0.5f * path.width);
            const auto P = [&](glm::vec2 q) { return glm::vec3(q.x, v.height_at(q) + 0.05f, q.y); };
            sheet.triangle(P(a - s), P(b - s), P(b + s), track, 0.0f); sheet.triangle(P(a - s), P(b + s), P(a + s), track, 0.0f);
        }
    }
    if (sheet.empty()) return false;
    out = sheet.make();
    out.id = v.id; out.version = settlements::kVersion; out.G = v.G; out.y = v.y;
    return true;
}

Card coarser(const Card& c) {
    Card o = c;
    o.cell = c.cell * 2.0f;
    o.nx = (c.nx + 1) / 2; o.nz = (c.nz + 1) / 2;
    o.cells.assign(size_t(o.nx) * size_t(o.nz), Cell{});
    for (int j = 0; j < o.nz; ++j) for (int i = 0; i < o.nx; ++i) {
        glm::vec3 top(0.0f), wall(0.0f); float cover = 0.0f, high = 0.0f, light = 0.0f, walls = 0.0f, hw = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const int a = i * 2 + (k & 1), b = j * 2 + (k >> 1);
            if (a >= c.nx || b >= c.nz) continue;
            const Cell& q = c.at(a, b);
            const float w = float(q.cover) / 255.0f, h = float(q.high);
            cover += w; light += lin8(q.light);
            // (the height of what stands there: a house in a quarter of the cell is still a house, and `cover` says how much of it)
            high += w * h * h; hw += w * h;
            for (int d = 0; d < 3; ++d) top[d] += w * lin8(q.top[d]);
            if (q.wall[0] | q.wall[1] | q.wall[2]) { walls += h + 1.0f; for (int d = 0; d < 3; ++d) wall[d] += (h + 1.0f) * lin8(q.wall[d]); }
        }
        Cell& q = o.cells[size_t(j) * size_t(o.nx) + size_t(i)];
        if (cover > 0.0f) {
            for (int d = 0; d < 3; ++d) q.top[d] = root8(top[d] / cover);
            q.cover = uint8_t(std::clamp(int(std::lround(cover * 0.25f * 255.0f)), 1, 255));
            q.high = uint8_t(std::clamp(int(std::lround(hw > 0.0f ? high / hw : 0.0f)), 0, 255));
        }
        if (walls > 0.0f) for (int d = 0; d < 3; ++d) q.wall[d] = std::max<uint8_t>(1, root8(wall[d] / walls));
        q.light = root8(light * 0.25f);
        if (q.light && !q.cover) q.cover = 1;
    }
    return o;
}

// ============================================================================ the file
// "VCRD", format, how many; then each card: its head, and its cells row after row as runs (empty ones, then full ones).
namespace {
constexpr size_t kCellBytes = 9;
template <class T> void put(std::string& s, T v) { char b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); s.append(b, sizeof(T)); }
struct In {
    std::string_view s; size_t at = 0; bool ok = true;
    template <class T> T get() { T v{}; if (at + sizeof(T) > s.size()) { ok = false; return v; } std::memcpy(&v, s.data() + at, sizeof(T)); at += sizeof(T); return v; }
};
}  // namespace

std::string write(const std::vector<Card>& cards) {
    std::string s = "VCRD";
    put(s, uint32_t(kFormat)); put(s, uint32_t(cards.size()));
    for (const Card& c : cards) {
        put(s, uint8_t(c.id.size())); s += c.id;
        put(s, int32_t(c.version));
        for (int k = 0; k < 3; ++k) put(s, c.G[k]);
        for (const float f : { c.y, c.cell, c.step, c.x0, c.z0 }) put(s, f);
        put(s, uint8_t(c.nx)); put(s, uint8_t(c.nz));
        size_t i = 0;
        while (i < c.cells.size()) {
            uint8_t none = 0, some = 0;
            while (i < c.cells.size() && none < 255 && !c.cells[i].cover) { ++none; ++i; }
            size_t j = i;
            while (j < c.cells.size() && some < 255 && c.cells[j].cover) { ++some; ++j; }
            put(s, none); put(s, some);
            for (; i < j; ++i) { const Cell& q = c.cells[i]; s.append(reinterpret_cast<const char*>(q.top), 3); put(s, q.cover); s.append(reinterpret_cast<const char*>(q.wall), 3); put(s, q.high); put(s, q.light); }
        }
    }
    return s;
}

bool read(std::string_view bytes, std::vector<Card>& out, std::string* error) {
    const auto bad = [&](const char* w) { if (error) *error = w; return false; };
    if (bytes.size() > kBytesMost) return bad("too large a file of cards");
    if (bytes.substr(0, 4) != "VCRD") return bad("not a file of cards");
    In in{ bytes, 4 };
    if (in.get<uint32_t>() != uint32_t(kFormat)) return bad("a format this game does not read");
    const uint32_t n = in.get<uint32_t>();
    if (!in.ok || n > kCardsMost) return bad("more cards than one file may hold");
    std::vector<Card> v;
    for (uint32_t k = 0; k < n; ++k) {
        Card c;
        const size_t len = in.get<uint8_t>();
        if (!in.ok || len == 0 || len > 64 || in.at + len > bytes.size()) return bad("damaged");
        c.id = std::string(bytes.substr(in.at, len)); in.at += len;
        for (const char q : c.id) if (!(std::isalnum(static_cast<unsigned char>(q)) || q == '_' || q == '-')) return bad("a card without a proper id");
        c.version = in.get<int32_t>();
        for (int a = 0; a < 3; ++a) c.G[a] = in.get<double>();
        c.y = in.get<float>(); c.cell = in.get<float>(); c.step = in.get<float>(); c.x0 = in.get<float>(); c.z0 = in.get<float>();
        c.nx = in.get<uint8_t>(); c.nz = in.get<uint8_t>();
        const auto within = [](float f, float a, float b) { return std::isfinite(f) && f >= a && f <= b; };
        if (!in.ok || !std::isfinite(c.G.x + c.G.y + c.G.z) || std::abs(glm::length(c.G) - 1.0) > 1e-6 || !within(c.y, -500.0f, 9000.0f) || !within(c.cell, 1.0f, 64.0f) || !within(c.step, 0.05f, 4.0f) ||
            !within(c.x0, -4000.0f, 4000.0f) || !within(c.z0, -4000.0f, 4000.0f) || c.nx < 1 || c.nz < 1 || c.nx > kSideMost || c.nz > kSideMost) return bad("a card out of bounds");
        c.cells.assign(size_t(c.nx) * size_t(c.nz), Cell{});
        size_t i = 0, full = 0;
        while (i < c.cells.size()) {
            const size_t none = in.get<uint8_t>(), some = in.get<uint8_t>();
            if (!in.ok || none + some == 0 || i + none + some > c.cells.size() || in.at + some * kCellBytes > bytes.size() || (full += some) > size_t(kSideMost) * size_t(kSideMost)) return bad("damaged");
            i += none;
            for (size_t e = i + some; i < e; ++i) {
                Cell& q = c.cells[i];
                std::memcpy(q.top, bytes.data() + in.at, 3); q.cover = uint8_t(bytes[in.at + 3]); std::memcpy(q.wall, bytes.data() + in.at + 4, 3);
                q.high = uint8_t(bytes[in.at + 7]); q.light = uint8_t(bytes[in.at + 8]);
                in.at += kCellBytes;
            }
        }
        v.push_back(std::move(c));
    }
    out = std::move(v);
    return true;
}

}  // namespace vibe::sector_card
