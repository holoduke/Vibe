// vibe_sectors: for who makes a sector of the planet and keeps it on a server of their own (docs/systems/hosting-a-sector.md).
//
//   vibe_sectors where <x> <z>                  the sector of a point (home coordinates: metres east and south of the start), the land there
//   vibe_sectors villages <x> <z> [<km>]        the planet's own villages round it (30 km)
//   vibe_sectors flat <x> <z> [<km>]            level ground round it (3 km): where a place can stand, the best first, hilltops marked
//   vibe_sectors new <folder> <sector> [<id>]   a sector to begin with: the village the planet would put there, as files to change,
//                                               and the register that names it
//   vibe_sectors many <folder> <x> <z> <n>     a load test: n villages 4.9 km apart, a field ten wide going west from there, and their register,
//                                              each with a ring of hills of its own
//   vibe_sectors ground <place> <picture> <across> <low> <high> [<east> <south>]
//                                               ground of its own for a place: a grey picture (png or pgm, 8 or 16 bit, north up) laid over the
//                                               land `across` metres wide, black adding <low> metres and white <high>, its middle that far from
//                                               the place's. The files go into <place>/ground, and place.pkg names them
//   vibe_sectors ground <place> from <folder>   the same out of tiles made with the game's own ground brush (cache/regions)
//   vibe_sectors land <place> [<across> [<step>]]
//                                               how high the land lies round a place (400 m, every 20), over its middle: to lay a road by
//   vibe_sectors roads <place>                  the roads of a place (its `roads` file: engine/sector_roads.h) made into its files: their model,
//                                               the ground levelled under them, where nothing grows, the line its cars drive
//   vibe_sectors way <x> <z> <degrees> <x> <z> <degrees> [<picture.ppm>]
//                                               how a road over the mountains between them would run (engine/mountain_way.h): out of the first point that way
//                                               and out of the second that way (0 north, 90 east); a map of it. Nothing is made
//   vibe_sectors overview <folder>              how the places of a register (every *.sectors file below its root.sectors, in that folder) look from
//                                               far away: a `<name>.cards` beside each file, and the line that names it (engine/sector_card.h)
//   vibe_sectors card <place> <picture.ppm>     one place's card as a picture: what is seen from above, its walls, its heights, its lights
//   vibe_sectors check <folder>                 a register's folder (root.sectors) or one place's: everything the game would say of it
//   vibe_sectors serve <folder> [<port>]        that folder at http://127.0.0.1:<port> (8123), to try it: this machine only
//
// Run it from the game's folder.
#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>      // (before anything that brings windows.h)
#include <ws2tcpip.h>
#endif
#include "engine/globe.h"
#include "engine/highway_net.h"
#include "city_roads.h"
#include "engine/mountain_way.h"
#include "engine/place_package.h"
#include "engine/region_make.h"
#include "engine/resource.h"
#include "engine/sector.h"
#include "engine/sector_card.h"
#include "engine/sector_check.h"
#include "engine/sector_register.h"
#include "engine/sector_link.h"
#include "engine/sector_roads_make.h"
#include "engine/settlements.h"
#include "engine/terrain.h"
#include "engine/world_places.h"

#include <stb_image.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace vibe;
namespace fs = std::filesystem;
namespace sr = vibe::sector_register;
static constexpr float kWl = 20.9f;

static settlements::Kit kit() { const res::Blob b = res::read("asset:kits/village/kit.txt"); if (!b.ok) std::fprintf(stderr, "%s (run it from the game's folder)\n", b.error.c_str()); return settlements::parse_kit(b.text()); }

static int where(double x, double z) {
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, x, z);
    std::printf("home coordinates %.1f %.1f: %.1f km from the start\n", x, z, globe::ground_distance(G, glm::dvec3(0, 1, 0)) / 1000.0);
    std::printf("the ground: %.2f m (the sea is at %.1f)\n", double(world_ground_at(G, kWl, 9)), double(kWl));
    for (const int l : { 6, 9, 12, 14 }) { const sector::Id s = sector::cell_at(G, l); std::printf("sector of level %-2d %-20s about %.1f km across\n", l, sector::name(s).c_str(), 2.0 * sector::radius_m(s) / 1414.0); }
    return 0;
}
static int villages(double x, double z, double km) {
    const settlements::Kit k = kit();
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, x, z);
    std::vector<sector::Id> cells;
    sector::cover(G, km * 1000.0, settlements::kLevel, cells);
    std::vector<std::pair<double, settlements::Village>> v;
    for (const sector::Id c : cells) { settlements::Village q; if (settlements::find(c, kWl, k, q)) v.push_back({ globe::ground_distance(q.G, G), q }); }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [d, q] : v) std::printf("%6.1f km  %-18s %-9s %-16s at %.0f %.0f, %.1f m up, %zu plots\n", d / 1000.0, q.name.c_str(), settlements::kind_word(q.kind), sector::name(q.sector).c_str(), q.home.x, q.home.y, double(q.y - kWl), q.plots.size());
    std::printf("%zu villages in %zu sectors\n", v.size(), cells.size());
    return 0;
}
static int flat(double x, double z, double km) {
    struct Spot { double x, z; float h, uneven, rise; };
    std::vector<Spot> all;
    const auto at = [&](double u, double v) { return world_ground_at(globe::to_planet(globe::Chart{}, u, v), kWl, 9); };
    const double step = std::max(60.0, km * 1000.0 / 40.0);
    for (double v = -km * 1000.0; v <= km * 1000.0; v += step) for (double u = -km * 1000.0; u <= km * 1000.0; u += step) {
        Spot s{ x + u, z + v, at(x + u, z + v), 0.0f, 0.0f };
        if (s.h < kWl + 2.0f) continue;
        for (int k = 0; k < 8; ++k) { const double a = 0.785398 * k; s.uneven = std::max(s.uneven, std::abs(at(s.x + 40.0 * std::cos(a), s.z + 40.0 * std::sin(a)) - s.h)); s.rise += 0.125f * (s.h - at(s.x + 500.0 * std::cos(a), s.z + 500.0 * std::sin(a))); }
        all.push_back(s);
    }
    std::sort(all.begin(), all.end(), [](const Spot& a, const Spot& b) { return a.uneven - 0.05f * a.rise < b.uneven - 0.05f * b.rise; });
    std::vector<Spot> out;
    for (const Spot& s : all) { if (out.size() >= 10) break; if (std::none_of(out.begin(), out.end(), [&](const Spot& o) { return std::hypot(o.x - s.x, o.z - s.z) < 500.0; })) out.push_back(s); }
    for (const Spot& s : out) std::printf("%9.0f %9.0f  %6.1f m over the sea, uneven by %4.1f m within 40 m%s, sector %s\n", s.x, s.z, double(s.h - kWl), double(s.uneven), s.rise > 12.0f ? ", a hilltop" : "", sector::name(sector::cell_at(globe::to_planet(globe::Chart{}, s.x, s.z), 9)).c_str());
    return 0;
}
// The land's heights over the sea on a grid, a row to a line (z from z0 on, x from x0 on): to look for a site with, or to draw a map.
static int heights(double x0, double z0, double x1, double z1, double step) {
    if (!(step >= 1.0) || !(x1 > x0) || !(z1 > z0) || (x1 - x0) / step * ((z1 - z0) / step) > 4e6) { std::fprintf(stderr, "heights <x0> <z0> <x1> <z1> <step>\n"); return 1; }
    for (double z = z0; z <= z1; z += step) {
        for (double x = x0; x <= x1; x += step) std::printf("%.1f ", double(world_ground_at(globe::to_planet(globe::Chart{}, x, z), kWl, 9) - kWl));
        std::printf("\n");
    }
    return 0;
}
// A place of one's own at (x, z), in a register that may be there already: a small village of the kit to start from.
static int fresh_at(const std::string& folder, double x, double z, const std::string& id, const std::string& kind, int houses, int turns, const std::string& name) {
    const settlements::Kit k = kit();
    settlements::Village v; settlements::Wish w; w.houses = houses; w.name = name;
    const std::string dir = folder + "/" + id;
    std::error_code ec;
    if (fs::exists(fs::u8path(dir), ec)) { std::fprintf(stderr, "%s is there already: nothing is written over it\n", dir.c_str()); return 1; }
    if (!settlements::find_at({ x, z }, settlements::kind_of(kind), turns, kWl, k, v, w)) { std::fprintf(stderr, "no village can stand there (water, or the kind is not farm, mountain or oasis)\n"); return 1; }
    v.id = id;
    std::string err;
    if (!settlements::write_package(v, k, dir, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    const bool first = !fs::exists(fs::u8path(folder + "/root.sectors"), ec);
    std::ofstream f(fs::u8path(folder + "/root.sectors"), std::ios::binary | std::ios::app);
    if (first) f << "vibe-sectors 1\n";
    f << "place " << sector::name(sector::cell_at(v.G, 12)) << " " << id << " " << settlements::kVersion << " " << id << " name \"" << v.name << "\"\n";
    std::printf("%s: %s, %zu plots, at %.0f %.0f, %.1f m up, the ground uneven by %.1f %% east and %.1f %% south\n", dir.c_str(), v.name.c_str(), v.plots.size(), v.home.x, v.home.y, double(v.y), 100.0 * double(v.grade.x), 100.0 * double(v.grade.y));
    return f.good() ? 0 : 1;
}
static int fresh(const std::string& folder, const std::string& s, const std::string& id) {
    sector::Id c;
    if (!sector::parse(s, c) || c.level() != settlements::kLevel) { std::fprintf(stderr, "%s is not a sector of level %d (vibe_sectors where <x> <z> tells)\n", s.c_str(), settlements::kLevel); return 1; }
    std::error_code ec;
    if (fs::exists(fs::u8path(folder + "/root.sectors"), ec)) { std::fprintf(stderr, "%s has a root.sectors already: nothing is written over it\n", folder.c_str()); return 1; }
    settlements::Village v; settlements::Wish w; w.must = true;
    const settlements::Kit k = kit();
    if (!settlements::find(c, kWl, k, v, w)) { std::fprintf(stderr, "no ground level enough in %s for a village: another sector, or a place of your own from the start\n", s.c_str()); return 1; }
    v.id = id.empty() ? "my-sector" : id;
    std::string err;
    if (!settlements::write_package(v, k, folder + "/" + v.id, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::ofstream f(fs::u8path(folder + "/root.sectors"), std::ios::binary);
    f << "vibe-sectors 1\nplace " << s << " " << v.id << " " << settlements::kVersion << " " << v.id << " name \"" << v.name << "\"\n";
    std::printf("%s: %s, %zu plots, at %.0f %.0f from the start\n  %s/root.sectors       the register: names it for the sector\n  %s/%s/   the place: place.pkg (what stands where), village.places (its ground),\n"
                "                          ground.mesh and ground.col (paths, fences), village.logic (what happens there)\n", folder.c_str(), v.name.c_str(), v.plots.size(), v.home.x, v.home.y, folder.c_str(), folder.c_str(), v.id.c_str());
    std::printf("In the game: the line `register %s` in world_sources.txt beside the game.\n", folder.c_str());
    return f.good() ? 0 : 1;
}
static int many(const std::string& folder, double x, double z, int n) {
    const settlements::Kit k = kit();
    settlements::Village v;
    std::vector<sector::Id> cells;
    sector::cover(globe::to_planet(globe::Chart{}, x, z), 80000.0, settlements::kLevel, cells);
    bool any = false;
    for (const sector::Id c : cells) if (!any && settlements::find(c, kWl, k, v) && v.plots.size() > 18) any = true;
    if (!any) { std::fprintf(stderr, "no village within 80 km to make copies of\n"); return 1; }
    fs::create_directories(fs::u8path(folder));
    std::ofstream f(fs::u8path(folder + "/root.sectors"), std::ios::binary);
    f << "vibe-sectors 1\n";
    int made = 0;
    for (int i = 0; made < n && i < 20 * n; ++i) {
        settlements::Village q = v;
        q.home = glm::dvec2(glm::vec2(float(x - 4900.0 * (i / 10)), float(z + 4900.0 * (i % 10 - 4.5))));
        q.G = globe::to_planet(globe::Chart{}, q.home.x, q.home.y);
        q.y = world_ground_at(q.G, kWl, 9); q.grade = { 0.0f, 0.0f };
        if (q.y < kWl + 1.0f) continue;
        char id[32]; std::snprintf(id, sizeof(id), "many-%04d", made);
        q.id = id; q.name = id; q.sector = sector::cell_at(q.G, 12);
        std::string err;
        if (!settlements::write_package(q, k, folder + "/" + q.id, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
        // (ground of its own as well: a ring of hills round it, with the land's small shapes on them)
        const auto files = region::make_ground(folder + "/" + q.id, q.home, { 0.0, 0.0 }, 900.0, [](double u, double s) {
            const double r = std::hypot(u, s), t = std::clamp(1.0 - std::abs(r - 550.0) / 300.0, 0.0, 1.0);
            return float(t * t * (3.0 - 2.0 * t) * (38.0 + 9.0 * std::sin(u * 0.021) * std::cos(s * 0.017) + 1.2 * std::sin(u * 0.19) * std::sin(s * 0.23)));
        }, &err);
        std::ofstream pk(fs::u8path(folder + "/" + q.id + "/place.pkg"), std::ios::binary | std::ios::app);
        for (const std::string& g : files) pk << "heights " << g << "\n";
        f << "place " << sector::name(q.sector) << " " << q.id << " " << settlements::kVersion << " " << q.id << "\n";
        ++made;
    }
    std::printf("%d villages under %s\n", made, folder.c_str());
    return 0;
}
static int ground(const std::string& folder, int n, char** v) {
    const auto no = [](const std::string& s) { std::fprintf(stderr, "%s\n", s.c_str()); return 1; };
    std::string err;
    place_package::Package p;
    const res::Blob m = res::read("file:" + folder + "/place.pkg");
    if (!m.ok || !place_package::parse(m.text(), p, &err)) return no(folder + "/place.pkg: " + (m.ok ? err : m.error));
    const res::Blob g = res::read("file:" + folder + "/" + p.places);
    places::Registry R;
    if (!g.ok || !R.parse(g.text(), &err) || R.all().empty() || !R.all()[0].has_at) return no(folder + "/" + p.places + ": where does it stand? " + err);
    const glm::dvec2 at(R.all()[0].at.x, R.all()[0].at.z);
    std::vector<std::string> files;
    if (n >= 2 && std::string(v[0]) == "from") files = region::take_ground(folder, v[1], at, double(sector_check::kGroundMost), &err);
    else if (n >= 4) {
        int w = 0, h = 0, c = 0;
        stbi_us* px = stbi_load_16(v[0], &w, &h, &c, 1);
        if (!px || w < 2 || h < 2) return no(std::string(v[0]) + ": no picture (" + (px ? "too small" : stbi_failure_reason()) + ")");
        const double across = std::atof(v[1]), low = std::atof(v[2]), high = std::atof(v[3]), half = across * 0.5;
        const glm::dvec2 shift(n > 5 ? std::atof(v[4]) : 0.0, n > 5 ? std::atof(v[5]) : 0.0);
        if (!(across >= 20.0) || std::hypot(shift.x, shift.y) + half * 1.4143 > double(sector_check::kGroundMost)) { stbi_image_free(px); return no("a place reshapes the land within " + std::to_string(int(sector_check::kGroundMost)) + " m of its middle: the picture's corners lie outside that"); }
        files = region::make_ground(folder, at, shift, half, [&](double u, double s) {
            const double x = std::clamp((u / across + 0.5) * w - 0.5, 0.0, w - 1.001), y = std::clamp((s / across + 0.5) * h - 0.5, 0.0, h - 1.001);
            const int i = int(x), j = int(y);
            const double fx = x - i, fy = y - j;
            const auto q = [&](int a, int b) { return double(px[size_t(b) * size_t(w) + size_t(a)]); };
            const double t = ((q(i, j) * (1 - fx) + q(i + 1, j) * fx) * (1 - fy) + (q(i, j + 1) * (1 - fx) + q(i + 1, j + 1) * fx) * fy) / 65535.0;
            double rim = std::clamp((half - std::max(std::abs(u), std::abs(s))) / (half * 0.12), 0.0, 1.0);      // (its edge comes down to the land: no step)
            rim = rim * rim * (3.0 - 2.0 * rim);
            return float((low + (high - low) * t) * rim);
        }, &err);
        stbi_image_free(px);
    } else return no("vibe_sectors ground <place> <picture> <across> <low> <high> [<east> <south>] | <place> from <folder>");
    if (files.empty()) return no(err);
    // the manifest: its old `heights` lines go, the new ones stand after `places`; roads made on the old ground go too
    const std::string pkg = sector_roads::manifest_without(std::string(m.text()));
    std::istringstream in{ pkg };
    std::string line, out;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("heights ", 0) == 0) continue;
        out += line + "\n";
        if (line.rfind("places ", 0) == 0) for (const std::string& f : files) out += "heights " + f + "\n";
    }
    { std::ofstream f(fs::u8path(folder + "/place.pkg"), std::ios::binary); f << out; if (!f) return no("could not write " + folder + "/place.pkg"); }
    uint64_t bytes = 0; std::error_code ec;
    for (const std::string& f : files) bytes += fs::file_size(fs::u8path(folder + "/" + f), ec);
    std::printf("%s: %zu height tiles, %.0f KB. Raise its `version` in place.pkg and in the register when players have it already.\n", folder.c_str(), files.size(), double(bytes) / 1024.0);
    if (!p.file_of("roads").empty()) std::printf("    now its roads again, on this ground: vibe_sectors roads %s\n", folder.c_str());
    std::vector<std::string> said;
    if (!sector_check::folder(folder, {}, {}, said)) return no(said.empty() ? "it would stay out" : said.back());
    for (const std::string& s : said) std::printf("    %s\n", s.c_str());
    return 0;
}
static int land(const std::string& folder, double across, double step) {
    std::string t, err;
    if (!(across > 1.0 && step > 0.5) || !sector_roads::land_text(folder, kWl, across, step, t, &err)) { std::fprintf(stderr, "%s\n", err.empty() ? "land <place> [<across> [<step>]]" : err.c_str()); return 1; }
    std::fputs(t.c_str(), stdout);
    return 0;
}
static int roads(const std::string& folder) {
    sector_roads::Made made; std::string err;
    if (!sector_roads::make(folder, kWl, made, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::printf("%s: %d roads, %.0f m, %d height tiles, %.0f KB. Raise its `version` in place.pkg and in the register when players have it already.\n", folder.c_str(), made.roads, double(made.metres), made.tiles, double(made.bytes) / 1024.0);
    for (const std::string& s : made.said) std::printf("    %s\n", s.c_str());
    std::vector<std::string> p;
    const bool ok = sector_check::folder(folder, {}, {}, p);
    for (const std::string& s : p) std::printf("    %s\n", s.c_str());
    if (!ok) std::printf("    it would stay out\n");
    return ok ? 0 : 1;
}
// A LEVEL'S OWN PLACES (levels/city: a folder with a level.txt), all in one: world/home.cards. So the city is seen from another sector as others are.
static int overview_level(const std::string& folder) {
    std::string err; places::Registry R;
    const res::Blob g = res::read("file:" + folder + "/world/home.places");
    if (!g.ok || !R.parse(g.text(), &err)) { std::fprintf(stderr, "%s/world/home.places: %s\n", folder.c_str(), g.ok ? err.c_str() : "not there"); return 1; }
    std::vector<std::string> names; std::error_code ec;
    for (const auto& d : fs::directory_iterator(fs::u8path(folder + "/places"), ec)) if (fs::is_regular_file(d.path() / "place.pkg", ec)) names.push_back(d.path().filename().string());
    std::sort(names.begin(), names.end());
    std::vector<sector_card::Card> v;
    for (const std::string& n : names) {
        sector_card::Card c;
        if (sector_card::of_package(folder + "/places/" + n, c, &err, &R)) v.push_back(std::move(c)); else std::printf("%s\n", err.c_str());
    }
    const std::string b = sector_card::write(v), at = folder + "/world/home.cards";
    std::ofstream f(fs::u8path(at), std::ios::binary); f.write(b.data(), std::streamsize(b.size()));
    std::printf("%zu of %zu places as they look from far away, %.1f KB: %s%s\n", v.size(), names.size(), double(b.size()) / 1024.0, at.c_str(), f.good() ? "" : " - could not be written");
    return f.good() ? 0 : 1;
}
static int overview(const std::string& folder) {
    { std::error_code ec; if (fs::is_regular_file(fs::u8path(folder + "/level.txt"), ec)) return overview_level(folder); }
    int bad = 0, cards = 0, roads = 0; std::uintmax_t bytes = 0;
    const auto walk = [&](auto&& self, const std::string& file, sector::Id within, int depth) -> void {
        std::string text, err; bool gone = false;
        if (file.find("://") != std::string::npos) { std::printf("%s: somebody else's server: its own maker makes that one\n", file.c_str()); return; }
        sr::Node n;
        if (!sr::read_address(file, text, gone, &err) || !sr::parse(text, file, within, n, &err)) { std::printf("%s: %s\n", file.c_str(), gone ? "not there" : err.c_str()); ++bad; return; }
        std::vector<sector_card::Card> v;
        for (const sr::Entry& e : n.entries) if (e.package()) {
            if (e.hosted()) { std::printf("%s: at %s, not looked at\n", e.id.c_str(), e.from.c_str()); continue; }
            sector_card::Card c;
            if (!sector_card::of_package(e.from, c, &err)) { if (err.empty()) { ++roads; continue; } std::printf("%s: %s\n", e.id.c_str(), err.c_str()); ++bad; continue; }
            c.version = e.version;
            size_t full = 0; for (const auto& q : c.cells) full += q.cover ? 1 : 0;
            std::printf("%s: %d x %d cells of %.1f m, %zu with something in them\n", e.id.c_str(), c.nx, c.nz, double(c.cell), full);
            v.push_back(std::move(c));
        }
        if (!v.empty()) {
            const fs::path at = fs::u8path(file).replace_extension(".cards");
            const std::string b = sector_card::write(v);
            std::ofstream f(at, std::ios::binary); f.write(b.data(), std::streamsize(b.size()));
            if (!f.good()) { std::printf("%s could not be written\n", at.string().c_str()); ++bad; return; }
            f.close();
            cards += int(v.size()); bytes += b.size();
            if (n.overview.empty()) {
                std::ofstream o(fs::u8path(file), std::ios::binary | std::ios::app);
                o << (text.empty() || text.back() == '\n' ? "" : "\n") << "overview " << at.filename().string() << "\n";
            }
        }
        if (depth < sr::kDepthMost) for (const sr::Branch& b : n.branches) self(self, b.file, b.sector, depth + 1);
    };
    walk(walk, folder + "/root.sectors", {}, 0);
    std::printf("%d places as they look from far away, %.1f KB in all (and %d pieces of road, which are not seen from there)%s\n", cards, double(bytes) / 1024.0, roads, bad ? " - and what is said above" : "");
    return bad ? 1 : 0;
}
static int card(const std::string& folder, const std::string& picture) {
    sector_card::Card c; std::string err;
    if (!sector_card::of_package(folder, c, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    const int k = std::max(1, 480 / std::max(c.nx, c.nz)), w = c.nx * k, h = c.nz * k;
    std::string px(size_t(w * 4) * size_t(h) * 3, '\0');
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const sector_card::Cell& q = c.at(x / k, y / k);
        const uint8_t a[4][3] = { { q.top[0], q.top[1], q.top[2] }, { q.wall[0], q.wall[1], q.wall[2] }, { q.high, q.high, q.cover }, { q.light, q.light, uint8_t(q.light / 2) } };
        for (int p = 0; p < 4; ++p) for (int b = 0; b < 3; ++b) px[(size_t(y) * size_t(w * 4) + size_t(p * w + x)) * 3 + size_t(b)] = char(a[p][b]);
    }
    std::ofstream f(fs::u8path(picture), std::ios::binary);
    f << "P6\n" << w * 4 << " " << h << "\n255\n"; f.write(px.data(), std::streamsize(px.size()));
    std::printf("%s: %d x %d cells of %.1f m, steps of %.2f m; written %s\n", c.id.c_str(), c.nx, c.nz, double(c.cell), double(c.step), picture.c_str());
    return f.good() ? 0 : 1;
}
// A map of the land with a line on it: grey by height, lit from the north-west, water blue, a line every 100 m of height.
static bool way_picture(const std::string& file, const std::function<double(double, double)>& land, const mountain_way::Way& w) {
    glm::dvec2 lo(1e18), hi(-1e18); for (const glm::dvec2& p : w.p) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
    lo -= 900.0; hi += 900.0;
    const double m = std::max((hi.x - lo.x) / 2400.0, (hi.y - lo.y) / 2400.0); const int nx = int((hi.x - lo.x) / m), nz = int((hi.y - lo.y) / m);
    std::vector<float> h(size_t(nx + 1) * size_t(nz + 1));
    for (int j = 0; j <= nz; ++j) for (int i = 0; i <= nx; ++i) h[size_t(j) * size_t(nx + 1) + size_t(i)] = float(land(lo.x + i * m, lo.y + j * m));
    std::string px(size_t(nx) * size_t(nz) * 3, '\0');
    for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) {
        const float a = h[size_t(j) * size_t(nx + 1) + size_t(i)], b = h[size_t(j) * size_t(nx + 1) + size_t(i) + 1], c = h[size_t(j + 1) * size_t(nx + 1) + size_t(i)];
        const double lit = std::clamp(0.62 + 1.1 * ((double(b) - a) + (double(c) - a)) / m, 0.12, 1.0), up = std::clamp(double(a) / 900.0, 0.0, 1.0);
        glm::dvec3 q = glm::mix(glm::dvec3(0.42, 0.55, 0.34), glm::dvec3(0.86, 0.80, 0.74), up) * lit;
        if (a < kWl) q = { 0.20, 0.36, 0.55 }; else if (std::floor(a / 100.0f) != std::floor(b / 100.0f) || std::floor(a / 100.0f) != std::floor(c / 100.0f)) q *= 0.6;
        for (int k = 0; k < 3; ++k) px[(size_t(j) * size_t(nx) + size_t(i)) * 3 + size_t(k)] = char(uint8_t(255.0 * std::clamp(q[k], 0.0, 1.0)));
    }
    for (size_t i = 0; i < w.p.size(); ++i) { const int x = int((w.p[i].x - lo.x) / m), z = int((w.p[i].y - lo.y) / m); for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) if (x + a >= 0 && z + b >= 0 && x + a < nx && z + b < nz) {
        char* c = &px[(size_t(z + b) * size_t(nx) + size_t(x + a)) * 3]; const bool in = std::any_of(w.tunnels.begin(), w.tunnels.end(), [&](const glm::dvec2& t) { const double u = double(i) * mountain_way::kStep; return u > t.x && u < t.y; });
        c[0] = char(in ? 250 : 230); c[1] = char(in ? 240 : 30); c[2] = char(in ? 40 : 20); } }
    std::ofstream f(fs::u8path(file), std::ios::binary); f << "P6\n" << nx << " " << nz << "\n255\n"; f.write(px.data(), std::streamsize(px.size()));
    std::printf("%s: %d x %d, %.1f m a pixel, from %.0f %.0f\n", file.c_str(), nx, nz, m, lo.x, lo.y);
    return f.good();
}
static int way(double x0, double z0, double t0, double x1, double z1, double t1, const std::string& picture) {
    const auto out = [](double t) { t *= 0.017453292519943295; return glm::dvec2(std::sin(t), -std::cos(t)); };
    // (near home the level's own land: its volcano, its roads' beds - as sector_link.cpp has it)
    const auto land = [](double x, double z) { return std::max(std::abs(x), std::abs(z)) < 9000.0 ? double(world_ground_height(float(x), float(z), kWl, 9)) : double(world_ground_at(globe::to_planet(globe::Chart{}, x, z), kWl, 9)); };
    mountain_way::Ask q; q.a = { x0, z0 }; q.b = { x1, z1 }; q.da = out(t0); q.db = out(t1); q.height = land; q.water = double(kWl) + 1.2; q.ya = land(x0, z0); q.yb = land(x1, z1);
    mountain_way::Way w; std::string err;
    const auto t = std::chrono::steady_clock::now();
    if (!mountain_way::find(q, w, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    std::printf("%.1f km (%.1f as the crow flies), %d hairpins, up %.0f m in all, highest %.0f m, steepest %.1f %%, tightest bend %.0f m, sharpest crest %.0f m, cut up to %.1f m, bank up to %.1f m; found in %.1f s\n", w.metres / 1000.0, glm::distance(q.a, q.b) / 1000.0,
                w.hairpins, w.up, w.highest, 100.0 * w.steepest, w.tightest, w.crest, w.cut, w.fill, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
    for (const glm::dvec2& u : w.tunnels) { const glm::dvec2 p = w.p[std::min(size_t(u.x / mountain_way::kStep), w.p.size() - 1)]; std::printf("  a tunnel of %.0f m at %.1f km (%.0f, %.0f)\n", u.y - u.x, u.x / 1000.0, p.x, p.y); }
    for (const int sign : { 1, -1 }) {
        double at = 0.0, most = 0.0; int n[4] = {};
        for (size_t i = 0; i < w.off.size(); ++i) { const double o = w.off[i] * sign; if (o > most) { most = o; at = double(i); } for (int k = 0; k < 4; ++k) if (o > 4.0 * (k + 1)) ++n[k]; }
        const glm::dvec2 p = w.p[size_t(at)];
        std::printf("  %s: over 4 m %.0f m of it, over 8 m %.0f, over 12 m %.0f, over 16 m %.0f; the most at %.2f km (%.0f, %.0f)\n", sign > 0 ? "cuttings" : "banks", n[0] * mountain_way::kStep, n[1] * mountain_way::kStep, n[2] * mountain_way::kStep, n[3] * mountain_way::kStep, at * mountain_way::kStep / 1000.0, p.x, p.y);
    }
    for (const auto& p : w.tried) std::printf("  over a pass of %.0f m: %s\n", p.top, p.cost < 1e29 ? (std::to_string(int(p.cost)) + " in all").c_str() : "no way for a road");
    return picture.empty() || way_picture(picture, land, w) ? 0 : 1;
}
static int link_two(const std::string& folder, const std::string& a, const std::string& b, const std::string& id, const std::vector<glm::dvec3>& free, const std::vector<sector_link::Via>& via) {
    sector_link::Made m; std::string err;
    if (!sector_link::make(folder, a, b, id, kWl, m, &err, free, via)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    for (const std::string& s : m.said) std::printf("%s\n", s.c_str());
    std::printf("a road of %.1f km (%.1f as the crow flies) in %d pieces, %.0f KB in all; %s/root.sectors names them. Now: vibe_sectors overview %s\n", m.metres / 1000.0, m.straight / 1000.0, m.pieces, double(m.bytes) / 1024.0, folder.c_str(), folder.c_str());
    return 0;
}
static int say(const std::string& what, bool ok, const std::vector<std::string>& p) {
    std::printf("%s: %s\n", what.c_str(), ok ? "comes in" : "STAYS OUT");
    for (const std::string& s : p) std::printf("    %s\n", s.c_str());
    return ok ? 0 : 1;
}
static int check(const std::string& folder) {
    std::error_code ec;
    if (fs::is_regular_file(fs::u8path(folder + "/place.pkg"), ec)) { std::vector<std::string> p; const bool ok = sector_check::folder(folder, {}, {}, p); return say(folder, ok, p); }
    int bad = 0, places = 0, files = 0;
    const auto walk = [&](auto&& self, const std::string& file, sector::Id within, int depth) -> void {
        std::string text, err; bool gone = false;
        if (file.find("://") != std::string::npos) { std::printf("%s: somebody else's server, not looked at\n", file.c_str()); return; }
        if (!sr::read_address(file, text, gone, &err)) { std::printf("%s: not there\n", file.c_str()); ++bad; return; }
        sr::Node n; ++files;
        if (!sr::parse(text, file, within, n, &err)) { std::printf("%s: %s\n", file.c_str(), err.c_str()); ++bad; return; }
        for (const std::string& s : n.problems) { std::printf("%s, %s\n", file.c_str(), s.c_str()); ++bad; }
        for (const sr::Entry& e : n.entries) if (e.package()) {
            if (e.hosted()) { std::printf("%s: at %s, not looked at\n", e.id.c_str(), e.from.c_str()); continue; }
            std::vector<std::string> p; ++places;
            const bool ok = sector_check::folder(e.from, e.id, e.sector, p);
            bad += say(e.id + " in " + sector::name(e.sector), ok, p);
            const res::Blob m = res::read("file:" + e.from + "/place.pkg");
            place_package::Package pk;
            if (m.ok && place_package::parse(m.text(), pk) && pk.version != e.version) { std::printf("    the register says version %d, place.pkg says %d: they must be the same\n", e.version, pk.version); ++bad; }
        }
        if (depth < sr::kDepthMost) for (const sr::Branch& b : n.branches) self(self, b.file, b.sector, depth + 1);
    };
    walk(walk, folder + "/root.sectors", {}, 0);
    std::printf("%d files of the register, %d places, %d things to put right\n", files, places, bad);
    return bad ? 1 : 0;
}

#ifdef _WIN32
// The plainest server there is: GET of a file below the folder, one thread a request, this machine only.
static int serve(const std::string& folder, int port) {
    WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return 1;
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(u_short(port)); inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) || listen(s, 16)) { std::fprintf(stderr, "port %d is taken\n", port); return 1; }
    std::printf("%s at http://127.0.0.1:%d - in world_sources.txt: register http://127.0.0.1:%d\n", folder.c_str(), port, port);
    std::fflush(stdout);
    for (;;) {
        const SOCKET c = accept(s, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        std::thread([c, folder] {
            DWORD ms = 5000; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
            std::string q; char b[2048];
            while (q.find("\r\n\r\n") == std::string::npos && q.size() < 16384) { const int n = recv(c, b, sizeof(b), 0); if (n <= 0) break; q.append(b, size_t(n)); }
            std::string path = q.rfind("GET ", 0) == 0 ? q.substr(4, q.find(' ', 4) - 4) : "";
            path = path.substr(0, path.find('?'));
            while (path.find("//") != std::string::npos) path.erase(path.find("//"), 1);
            std::string body, head = "HTTP/1.1 404 Not Found\r\n";
            if (!path.empty() && path.find("..") == std::string::npos && path.find(':') == std::string::npos && path.find('\\') == std::string::npos)
                if (std::ifstream f(fs::u8path(folder + path), std::ios::binary); f && fs::is_regular_file(fs::u8path(folder + path))) { std::ostringstream o; o << f.rdbuf(); body = o.str(); head = "HTTP/1.1 200 OK\r\n"; }
            std::printf("%s %s, %zu bytes\n", head.substr(9, 3).c_str(), path.c_str(), body.size()); std::fflush(stdout);
            body = head + "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
            for (size_t at = 0; at < body.size();) { const int n = send(c, body.data() + at, int(std::min<size_t>(body.size() - at, 1u << 20)), 0); if (n <= 0) break; at += size_t(n); }
            shutdown(c, SD_SEND); while (recv(c, b, sizeof(b), 0) > 0) {} closesocket(c);
        }).detach();
    }
}
#endif

int main(int n, char** v) {
    vibe::highway::net::planned_by(vibe::highway::plan_city_roads);
    const std::string cmd = n > 1 ? v[1] : "";
    if (cmd == "where" && n >= 4) return where(std::atof(v[2]), std::atof(v[3]));
    if (cmd == "villages" && n >= 4) return villages(std::atof(v[2]), std::atof(v[3]), n > 4 ? std::atof(v[4]) : 30.0);
    if (cmd == "flat" && n >= 4) return flat(std::atof(v[2]), std::atof(v[3]), n > 4 ? std::atof(v[4]) : 3.0);
    if (cmd == "heights" && n >= 7) return heights(std::atof(v[2]), std::atof(v[3]), std::atof(v[4]), std::atof(v[5]), std::atof(v[6]));
    if (cmd == "new" && n >= 6 && !std::strchr(v[3] + 1, '-')) return fresh_at(v[2], std::atof(v[3]), std::atof(v[4]), v[5], n > 6 ? v[6] : "farm", n > 7 ? std::atoi(v[7]) : 0, n > 8 ? std::atoi(v[8]) : 0, n > 9 ? v[9] : "");
    if (cmd == "new" && n >= 4) return fresh(v[2], v[3], n > 4 ? v[4] : "");
    if (cmd == "many" && n >= 6) return many(v[2], std::atof(v[3]), std::atof(v[4]), std::atoi(v[5]));
    if (cmd == "ground" && n >= 5) return ground(v[2], n - 3, v + 3);
    if (cmd == "land" && n >= 3) return land(v[2], n > 3 ? std::atof(v[3]) : 400.0, n > 4 ? std::atof(v[4]) : 20.0);
    if (cmd == "roads" && n >= 3) return roads(v[2]);
    if (cmd == "link" && n >= 5) {
        std::vector<glm::dvec3> free; std::vector<sector_link::Via> via; std::string id;
        for (int k = 5; k < n; ++k) if (!std::strcmp(v[k], "free") && k + 3 < n) { free.push_back({ std::atof(v[k + 1]), std::atof(v[k + 2]), std::atof(v[k + 3]) }); k += 3; }
        else if (!std::strcmp(v[k], "via") && k + 4 < n) { via.push_back({ std::atof(v[k + 2]), std::atof(v[k + 3]), std::atof(v[k + 4]), std::strcmp(v[k + 1], "-") ? v[k + 1] : "" }); k += 4; }
        else if (!std::strcmp(v[k], "keep") && k + 2 < n) { via.push_back({ std::atof(v[k + 1]), std::atof(v[k + 2]), 0.0, "", false, true }); k += 2; }
        else if (!std::strcmp(v[k], "straight") && k + 3 < n) { via.push_back({ std::atof(v[k + 2]), std::atof(v[k + 3]), 0.0, std::strcmp(v[k + 1], "-") ? v[k + 1] : "", true }); k += 3; }
        else id = v[k];
        return link_two(v[2], v[3], v[4], id, free, via);
    }
    if (cmd == "way" && n >= 8) return way(std::atof(v[2]), std::atof(v[3]), std::atof(v[4]), std::atof(v[5]), std::atof(v[6]), std::atof(v[7]), n > 8 ? v[8] : "");
    if (cmd == "overview" || cmd == "card") res::mount("village_kit", res::where("asset:kits/village"));      // (a place may be built of its pieces: a village of the kit had no far picture, 2026-12-29)
    if (cmd == "overview" && n >= 3) return overview(v[2]);
    if (cmd == "card" && n >= 4) return card(v[2], v[3]);
    if (cmd == "check" && n >= 3) return check(v[2]);
#ifdef _WIN32
    if (cmd == "serve" && n >= 3) return serve(v[2], n > 3 ? std::atoi(v[3]) : 8123);
#endif
    std::printf("vibe_sectors where <x> <z> | villages <x> <z> [<km>] | flat <x> <z> [<km>] | heights <x0> <z0> <x1> <z1> <step> | new <folder> <sector> [<id>] | new <folder> <x> <z> <id> [farm|mountain|oasis [<houses> [<quarter turns> [<name>]]]] | ground <place> <picture> <across> <low> <high> [<east> <south>] | ground <place> from <folder> | land <place> [<across> [<step>]] | roads <place> | check <folder> | link <register's folder> <place>[:<road>[:first|last]] <place>[..] [<id>] [free <x> <z> <r>].. [keep <x> <z>] [via <place or -> <x> <z> <deg>].. [straight <place or -> <x> <z>].. | overview <folder> | card <place> <picture.ppm> | serve <folder> [<port>]\n");
    return 2;
}
