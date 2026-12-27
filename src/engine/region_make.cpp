// Height tiles made from a shape: region_make.h.
#include "engine/region_make.h"

#include "engine/region_tile.h"
#include "engine/sector.h"

#include <algorithm>
#include <filesystem>

namespace vibe::region {
namespace {
namespace fs = std::filesystem;

std::vector<std::string> write(const std::string& folder, std::vector<Tile>& tiles, std::string* error) {
    std::erase_if(tiles, [](const Tile& t) { return std::all_of(t.h.begin(), t.h.end(), [](int16_t v) { return v == 0; }); });
    if (tiles.empty()) { if (error) *error = "nothing in it: the ground stays as it is"; return {}; }
    for (Tile& t : tiles) t.joined = 0;
    for (size_t i = 0; i < tiles.size(); ++i) for (size_t j = i + 1; j < tiles.size(); ++j) if (edge_toward(tiles[i].id, tiles[j].id) >= 0) join_tiles(tiles[i], tiles[j]);
    for (Tile& t : tiles) join_corners(t, [&](sector::Id q) { return std::any_of(tiles.begin(), tiles.end(), [&](const Tile& o) { return o.id == q; }); });
    // (made beside the old ones and put in their place whole)
    const fs::path dir = fs::u8path(folder + "/ground"), made = fs::u8path(folder + "/ground.new");
    std::error_code ec;
    fs::remove_all(made, ec);
    Store st;
    st.local_dir = st.cache_dir = made.string();
    st.packed = true;
    for (const Tile& t : tiles) if (!st.save_tile(t, true)) { if (error) *error = "could not write to " + made.string(); return {}; }
    std::vector<std::string> out;
    for (const auto& f : fs::directory_iterator(made, ec)) {
        const std::string n = f.path().filename().string();
        sector::Id id;
        if (tile_of_file(n, id)) out.push_back("ground/" + n); else { std::error_code e2; fs::remove(f.path(), e2); }      // (the index: the manifest names the tiles)
    }
    for (const auto& f : fs::directory_iterator(dir, ec)) { sector::Id id; std::error_code e2; if (tile_of_file(f.path().filename().string(), id)) fs::remove(f.path(), e2); }
    fs::create_directories(dir, ec);
    for (const std::string& f : out) { fs::rename(made / fs::u8path(f.substr(7)), fs::u8path(folder + "/" + f), ec); if (ec) { if (error) *error = "could not write " + f; return {}; } }
    fs::remove_all(made, ec);
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace

std::vector<std::string> make_ground(const std::string& folder, glm::dvec2 at, glm::dvec2 shift, double half, const std::function<float(double, double)>& height, std::string* error) {
    const globe::Chart home{};
    const glm::dvec3 G = globe::to_planet(home, at.x, at.y);
    const glm::dmat3 F = globe::frame_at(home, at.x, at.y);      // (east, up, south there: what the place's own model is laid out by - engine/place_frame.h)
    const glm::dvec3 M = glm::normalize(G + (F[0] * shift.x + F[2] * shift.y) / globe::kR);
    std::vector<sector::Id> ids;
    sector::cover(M, half * 1.4143, kTileLevel, ids);
    std::vector<Tile> tiles;
    for (const sector::Id id : ids) {
        Tile t(id);
        for (int b = 0; b < kTileN; ++b) for (int a = 0; a < kTileN; ++a) {
            const glm::dvec3 d = (sector::point(id, double(a) / (kTileN - 1), double(b) / (kTileN - 1)) - G) * globe::kR;
            const double u = glm::dot(d, F[0]) - shift.x, v = glm::dot(d, F[2]) - shift.y;
            if (std::abs(u) < half && std::abs(v) < half) t.at(a, b) = to_sample(height(u, v), t.unit_m);
        }
        tiles.push_back(std::move(t));
    }
    return write(folder, tiles, error);
}

std::vector<std::string> take_ground(const std::string& folder, const std::string& from, glm::dvec2 at, double reach, std::string* error) {
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, at.x, at.y);
    Store st;
    st.local_dir = st.cache_dir = from;
    std::vector<Tile> tiles;
    std::error_code ec;
    for (const auto& f : fs::directory_iterator(fs::u8path(from), ec)) {
        sector::Id id; Tile t;
        if (!tile_of_file(f.path().filename().string(), id) || id.level() != kTileLevel || globe::ground_distance(sector::centre(id), G) - sector::radius_m(id) > reach) continue;
        if (st.load_tile(id, t)) { keep_within(t, G, reach); tiles.push_back(std::move(t)); }
    }
    if (tiles.empty()) { if (error) *error = "no height tiles of " + from + " lie within " + std::to_string(int(reach)) + " m"; return {}; }
    return write(folder, tiles, error);
}

}  // namespace vibe::region
