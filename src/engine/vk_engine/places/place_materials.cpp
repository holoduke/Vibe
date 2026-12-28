// WHAT THE PLACES' KITS ARE MADE OF: the materials by name of the power models (p_*: the lines' towers) and of the yards (q_*: the
// quarry's lorries, the race track's walls and dressing, the tyre walls), and those of the space base, the buses, gates, signals and roofs. Tables and nothing else; what a place does is its own file's.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/place_materials.h"
#include "engine/vk_engine/state/power.h"

#include <cstdlib>
#include <string>

namespace vibe {
namespace {
// Materials. Slots: 24 concrete, 40 profiled cladding; -1 painted, -2 bare steel, -4 a mirror (still water).
struct PMat { const char* name; int tex; glm::vec3 tint; float tile; glm::vec3 emissive; bool full_emissive, by_day; };
const PMat kPMats[] = {
    { "p_conc",     24, { 0.98f, 0.97f, 0.93f }, 4.0f, {}, false, false },
    { "p_conc_b",   24, { 0.90f, 0.89f, 0.85f }, 4.0f, {}, false, false },      // (every other lift of the towers' shells)
    { "p_conc_d",   24, { 0.62f, 0.62f, 0.59f }, 4.0f, {}, false, false },
    { "p_conc_in",  24, { 0.34f, 0.34f, 0.33f }, 5.0f, {}, false, false },
    { "p_conc_w",   24, { 1.18f, 1.16f, 1.10f }, 5.0f, {}, false, false },
    { "p_conc_w2",  24, { 1.10f, 1.08f, 1.03f }, 5.0f, {}, false, false },
    { "p_form",     24, { 0.66f, 0.65f, 0.62f }, 2.0f, {}, false, false },      // (a pour's line in the concrete)
    { "p_streak",   24, { 0.46f, 0.44f, 0.40f }, 2.0f, {}, false, false },      // (rain and soot down the concrete)
    { "p_lime",     24, { 1.30f, 1.30f, 1.24f }, 2.0f, {}, false, false },
    { "p_fill",     -1, { 0.035f, 0.035f, 0.035f }, 1.0f, {}, false, false },
    { "p_gravel",   24, { 0.86f, 0.83f, 0.78f }, 0.8f, {}, false, false },
    { "p_gravel_d", 24, { 0.70f, 0.68f, 0.65f }, 0.6f, {}, false, false },
    { "p_sand",     24, { 1.30f, 1.16f, 0.88f }, 1.2f, {}, false, false },
    { "p_asphalt",  24, { 0.30f, 0.30f, 0.31f }, 3.0f, {}, false, false },
    { "p_line_w",   -1, { 0.85f, 0.85f, 0.80f }, 1.0f, {}, false, false },
    { "p_line_y",   -1, { 0.86f, 0.66f, 0.08f }, 1.0f, {}, false, false },
    { "p_clad",     40, { 0.74f, 0.77f, 0.79f }, 2.0f, {}, false, false },
    { "p_clad_b",   40, { 0.10f, 0.27f, 0.50f }, 2.0f, {}, false, false },
    { "p_clad_d",   40, { 0.38f, 0.41f, 0.44f }, 2.0f, {}, false, false },
    { "p_render",   24, { 1.25f, 1.20f, 1.08f }, 3.0f, {}, false, false },
    { "p_cabin",    40, { 0.86f, 0.86f, 0.82f }, 2.0f, {}, false, false },
    { "p_roof",     -1, { 0.19f, 0.20f, 0.22f }, 1.0f, {}, false, false },
    { "p_steel",    -2, { 0.38f, 0.39f, 0.41f }, 1.0f, {}, false, false },
    { "p_galv",     -2, { 0.60f, 0.61f, 0.62f }, 1.0f, {}, false, false },
    { "p_sil",      -1, { 0.36f, 0.37f, 0.38f }, 1.0f, {}, false, false },      // (a lattice tower's far shape: flat grey - a solid stands for a net of bars)
    { "p_wire",     -2, { 0.50f, 0.51f, 0.52f }, 1.0f, {}, false, false },
    { "p_grate",    -2, { 0.34f, 0.35f, 0.36f }, 1.0f, {}, false, false },
    { "p_conductor", -2, kConductorTint, 1.0f, {}, false, false },
    { "p_alu",      -2, { 0.78f, 0.79f, 0.80f }, 1.0f, {}, false, false },
    { "p_pipe",     -2, { 0.66f, 0.68f, 0.69f }, 1.0f, {}, false, false },
    { "p_pipe_y",   -1, { 0.84f, 0.62f, 0.06f }, 1.0f, {}, false, false },
    { "p_paint_r",  -1, { 0.62f, 0.05f, 0.04f }, 1.0f, {}, false, false },
    { "p_paint_w",  -1, { 0.84f, 0.84f, 0.82f }, 1.0f, {}, false, false },
    { "p_paint_y",  -1, { 0.86f, 0.64f, 0.05f }, 1.0f, {}, false, false },
    { "p_paint_k",  -1, { 0.03f, 0.03f, 0.03f }, 1.0f, {}, false, false },
    { "p_paint_g",  -1, { 0.34f, 0.40f, 0.38f }, 1.0f, {}, false, false },
    { "p_paint_b",  -1, { 0.05f, 0.14f, 0.34f }, 1.0f, {}, false, false },
    { "p_ball_r",   -1, { 0.90f, 0.16f, 0.04f }, 1.0f, {}, false, false },
    { "p_ball_w",   -1, { 0.92f, 0.92f, 0.90f }, 1.0f, {}, false, false },
    { "p_insul",    -1, { 0.30f, 0.15f, 0.10f }, 1.0f, {}, false, false },
    { "p_insul_g",  -1, { 0.42f, 0.52f, 0.52f }, 1.0f, {}, false, false },
    { "p_win",      -1, { 0.07f, 0.11f, 0.15f }, 1.0f, {}, false, false },
    // (a lit window: glows at night. By day a self-lit part shows 0.45 of its tint and 0.12 of its light, unshaded -
    //  castle_mesh.cpp: these numbers make that a dark neutral pane, as the unlit windows beside it)
    { "p_win_lit",  -1, { 0.05f, 0.10f, 0.17f }, 1.0f, { 0.90f, 0.76f, 0.50f }, true, false },
    { "p_water",    -4, { 0.05f, 0.10f, 0.10f }, 1.0f, {}, false, false },
    { "p_foam",     -1, { 0.62f, 0.72f, 0.72f }, 1.0f, {}, false, false },
    { "p_lamp_w",   -1, { 1.0f, 0.97f, 0.90f }, 1.0f, { 3.4f, 3.3f, 3.0f }, true, false },
    { "p_lamp_r",   -1, { 1.0f, 0.10f, 0.06f }, 1.0f, { 3.4f, 0.30f, 0.20f }, true, true },
    { "p_lamp_a",   -1, { 1.0f, 0.55f, 0.05f }, 1.0f, { 3.0f, 1.6f, 0.15f }, true, true },
};

struct QMat { const char* name; int tex; glm::vec3 tint; float tile; glm::vec3 emissive; bool full_emissive, by_day; };
// Slots: 24 concrete, 26 oak, 40 ribbed cladding (the station's and the airfield's sets); -1 painted,
// -2 bare steel, -3 glass, -4 chrome.
const QMat kQMats[] = {
    { "q_steel",    -2, { 0.40f, 0.41f, 0.43f }, 1.0f, {}, false, false },
    { "q_steel_y",  -1, { 0.78f, 0.58f, 0.06f }, 1.0f, {}, false, false },
    { "q_paint_g",  -1, { 0.12f, 0.26f, 0.16f }, 1.0f, {}, false, false },
    { "q_paint_y",  -1, { 0.84f, 0.62f, 0.05f }, 1.0f, {}, false, false },
    { "q_paint_b",  -1, { 0.05f, 0.11f, 0.28f }, 1.0f, {}, false, false },
    { "q_paint_w",  -1, { 0.82f, 0.82f, 0.80f }, 1.0f, {}, false, false },
    { "q_paint_r",  -1, { 0.60f, 0.05f, 0.04f }, 1.0f, {}, false, false },
    { "q_paint_k",  -1, { 0.03f, 0.03f, 0.03f }, 1.0f, {}, false, false },
    { "q_guard",    -1, { 0.80f, 0.60f, 0.05f }, 1.0f, {}, false, false },
    { "q_grate",    -2, { 0.34f, 0.35f, 0.36f }, 1.0f, {}, false, false },
    { "q_rubber",   -1, { 0.022f, 0.022f, 0.024f }, 1.0f, {}, false, false },
    { "q_sand",     24, { 1.70f, 1.30f, 0.86f }, 1.2f, {}, false, false },      // (the stockpiles: the concrete scan's grain, sand-coloured)
    { "q_gravel",   24, { 1.35f, 1.22f, 1.04f }, 0.7f, {}, false, false },
    { "q_sand_c",   24, { 1.80f, 1.48f, 1.04f }, 1.4f, {}, false, false },
    { "q_spoil",    -1, { 0.44f, 0.36f, 0.27f }, 1.0f, {}, false, false },
    { "q_block",    24, { 1.00f, 0.86f, 0.64f }, 2.0f, {}, false, false },
    { "q_block_raw",24, { 0.92f, 0.78f, 0.58f }, 3.0f, {}, false, false },
    { "q_concrete", 24, { 0.95f, 0.95f, 0.92f }, 4.0f, {}, false, false },
    { "q_cabin",    40, { 0.86f, 0.86f, 0.82f }, 2.0f, {}, false, false },
    { "q_cabin_d",  -1, { 0.22f, 0.24f, 0.25f }, 1.0f, {}, false, false },
    { "q_clad",     40, { 0.70f, 0.72f, 0.70f }, 2.0f, {}, false, false },
    { "q_cont",     40, { 0.12f, 0.32f, 0.60f }, 2.0f, {}, false, false },
    { "q_cont_d",   -1, { 0.07f, 0.20f, 0.40f }, 1.0f, {}, false, false },
    { "q_glass",    -3, { 0.055f, 0.085f, 0.095f }, 1.0f, {}, false, false },
    { "q_screen",   -1, { 0.5f, 0.7f, 0.9f }, 1.0f, { 0.30f, 0.50f, 0.70f }, true, true },
    { "q_desk",     -1, { 0.62f, 0.55f, 0.45f }, 1.0f, {}, false, false },
    { "q_seat",     -1, { 0.05f, 0.05f, 0.055f }, 1.0f, {}, false, false },
    { "q_wood",     26, { 0.92f, 0.82f, 0.66f }, 1.0f, {}, false, false },
    { "q_tank",     -1, { 0.10f, 0.26f, 0.13f }, 1.0f, {}, false, false },
    { "q_drum",     -1, { 0.06f, 0.18f, 0.40f }, 1.0f, {}, false, false },
    { "q_plate",    -2, { 0.38f, 0.39f, 0.40f }, 1.0f, {}, false, false },
    { "q_galv",     -2, { 0.60f, 0.61f, 0.62f }, 1.0f, {}, false, false },
    { "q_yellow",   -1, { 0.86f, 0.60f, 0.04f }, 1.0f, {}, false, false },
    { "q_black",    -1, { 0.020f, 0.020f, 0.022f }, 1.0f, {}, false, false },
    { "q_chrome",   -4, { 0.70f, 0.71f, 0.73f }, 1.0f, {}, false, false },
    { "q_tyre",     -1, { 0.020f, 0.020f, 0.021f }, 1.0f, {}, false, false },
    { "q_track",    -2, { 0.16f, 0.15f, 0.14f }, 1.0f, {}, false, false },
    { "q_lamp_w",   -1, { 1.0f, 0.97f, 0.90f }, 1.0f, { 3.4f, 3.3f, 3.0f }, true, false },
    { "q_lamp_r",   -1, { 1.0f, 0.10f, 0.06f }, 1.0f, { 3.4f, 0.30f, 0.20f }, true, true },
    { "q_lamp_g",   -1, { 0.2f, 1.0f, 0.35f }, 1.0f, { 0.5f, 6.5f, 1.2f }, true, true },
    { "q_lamp_a",   -1, { 1.0f, 0.55f, 0.05f }, 1.0f, { 3.0f, 1.6f, 0.15f }, true, true },
};
} // namespace

// A group "<zone>.<material>[@<metres>]" of the power models: its material, its place in the world.
// (power_lines.cpp dresses the towers with it too, at base 0.)
void power_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base) {
    std::string mat = name;
    const size_t dot = mat.find('.'); if (dot != std::string::npos) mat = mat.substr(dot + 1);
    float show = 0.0f;
    const size_t at = mat.find('@'); if (at != std::string::npos) { show = float(std::atof(mat.c_str() + at + 1)); mat.resize(at); }
    const PMat* mt = nullptr;
    for (const PMat& k : kPMats) if (mat == k.name) { mt = &k; break; }
    static const PMat kDefault{ "", -1, { 0.5f, 0.5f, 0.5f }, 1.0f, {}, false, false };
    if (!mt) mt = &kDefault;
    m.tex_albedo = m.tex_normal = mt->tex;
    m.tint = mt->tint; m.fallback = mt->tex >= 0 ? mt->tint * 0.5f : mt->tint;
    m.emissive = mt->emissive; m.full_emissive = mt->full_emissive; m.lit_by_day = mt->by_day;
    m.relief = 0.0f; m.show_m = show;
    if (mat == "p_lamp_r") m.point_lamp = 0.6f;
    m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    for (auto& v : m.verts) { v.p += base; v.u /= mt->tile; v.v /= mt->tile; m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
}

void quarry_dress(game::LevelMesh& m, const std::string& name, glm::vec3 base) {
    const QMat* mt = nullptr;
    for (const QMat& k : kQMats) if (name == k.name) { mt = &k; break; }
    static const QMat kDefault{ "", -1, { 0.5f, 0.5f, 0.5f }, 1.0f, {}, false, false };
    if (!mt) mt = &kDefault;
    m.tex_albedo = m.tex_normal = mt->tex;
    m.tint = mt->tint; m.fallback = mt->tex >= 0 ? mt->tint * 0.5f : mt->tint;
    m.emissive = mt->emissive; m.full_emissive = mt->full_emissive; m.lit_by_day = mt->by_day;
    m.relief = 0.0f;
    m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    for (auto& v : m.verts) {
        v.p += base; v.u /= mt->tile; v.v /= mt->tile;
        m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p);
    }
}
// The race track's pieces: the game's (levels/city/code/race_track.cpp) and the author's tool's (tools/place_pkg/author_main.cpp).
namespace {
// The track's own materials (the rest are the yards': quarry.cpp kQMats).
struct TMat { const char* name; glm::vec3 tint; };
const TMat kTMats[] = {
    { "t_hay",   { 0.80f, 0.64f, 0.30f } },
    { "t_twine", { 0.10f, 0.25f, 0.60f } },
    { "t_orange", { 0.90f, 0.27f, 0.03f } },      // (cones, a marshal's board)
    { "t_loo",    { 0.05f, 0.30f, 0.40f } },
    { "t_canvas", { 0.84f, 0.82f, 0.74f } },
    { "t_rust",   { 0.15f, 0.07f, 0.04f } },
};
}  // namespace
void track_piece_dress(game::LevelMesh& m, const std::string& mat) {
    for (const TMat& k : kTMats) {
        if (mat != k.name) continue;
        m.tex_albedo = m.tex_normal = -1;
        m.tint = k.tint; m.fallback = k.tint;
        m.emissive = glm::vec3(0.0f); m.full_emissive = false; m.lit_by_day = false; m.relief = 0.0f;
        m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
        for (auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
        return;
    }
    quarry_dress(m, mat, glm::vec3(0.0f));
}

namespace {
struct Mat {
    const char* name;
    int tex;                 // albedo / normal slot; -1 = painted, -2 = bare steel (cube_surface_helpers.glsl)
    glm::vec3 tint;
    float tile;              // metres per texture repeat
    glm::vec3 emissive;
    bool full_emissive;
};
// Slots: 5 = Tiles130, 23 = hull steel, 24 = concrete; 25..29 = the pavilion's (weathering
// steel, oak boards, polished concrete, board-marked concrete, woven fabric).
const Mat kMats[] = {
    { "hull",        23, { 1.18f, 1.18f, 1.20f }, 3.6f, {}, false },
    { "dark",        -1, { 0.030f, 0.030f, 0.034f }, 1.0f, {}, false },
    { "vent",        -1, { 0.008f, 0.008f, 0.008f }, 1.0f, {}, false },
    { "fin",         -2, { 0.46f, 0.47f, 0.49f }, 1.0f, {}, false },
    { "engine",      -2, { 0.30f, 0.26f, 0.23f }, 1.0f, {}, false },
    { "engine_in",   -1, { 0.050f, 0.040f, 0.036f }, 1.0f, {}, false },
    { "text",        -1, { 0.020f, 0.020f, 0.022f }, 1.0f, {}, false },
    { "concrete",    24, { 1.00f, 1.00f, 1.00f }, 4.0f, {}, false },
    { "concrete_w",  24, { 0.96f, 0.95f, 0.93f }, 2.0f, {}, false },
    { "steel_plate", -2, { 0.16f, 0.15f, 0.15f }, 1.0f, {}, false },
    { "steel_grey",  -1, { 0.40f, 0.42f, 0.45f }, 1.0f, {}, false },
    { "steel_dark",  -1, { 0.060f, 0.064f, 0.072f }, 1.0f, {}, false },
    { "pipe",        -1, { 0.42f, 0.13f, 0.08f }, 1.0f, {}, false },
    { "white",       -1, { 0.84f, 0.85f, 0.86f }, 1.0f, {}, false },
    { "hazard",      -1, { 0.80f, 0.56f, 0.04f }, 1.0f, {}, false },
    { "paint",       -1, { 0.78f, 0.78f, 0.75f }, 1.0f, {}, false },
    { "lamp",        -1, { 1.0f, 0.96f, 0.86f }, 1.0f, { 3.4f, 3.2f, 2.7f }, true },
    { "lamp_in",     -1, { 1.0f, 0.96f, 0.88f }, 1.0f, { 5.0f, 4.7f, 4.0f }, true },
    { "lamp_red",    -1, { 1.0f, 0.10f, 0.06f }, 1.0f, { 3.4f, 0.22f, 0.14f }, true },
    { "wall_in",     -1, { 0.62f, 0.62f, 0.58f }, 1.0f, { 0.10f, 0.10f, 0.09f }, false },      // (a little of its own light: the room has no window to the sun)
    { "floor",        5, { 0.62f, 0.62f, 0.60f }, 2.0f, { 0.05f, 0.05f, 0.045f }, false },
    { "glass",       -1, { 0.035f, 0.055f, 0.070f }, 1.0f, {}, false },
    { "door",        -1, { 0.16f, 0.22f, 0.20f }, 1.0f, {}, false },
    { "roof",        24, { 0.42f, 0.42f, 0.42f }, 2.0f, {}, false },
    { "console",     -1, { 0.42f, 0.44f, 0.46f }, 1.0f, { 0.06f, 0.065f, 0.07f }, false },
    { "console_top", -1, { 0.06f, 0.06f, 0.07f }, 1.0f, {}, false },
    { "screen",      -1, { 0.10f, 0.60f, 0.35f }, 1.0f, { 0.5f, 2.6f, 1.5f }, true },
    { "button",      -1, { 0.85f, 0.04f, 0.03f }, 1.0f, { 3.6f, 0.10f, 0.06f }, true },
    // The launch site's ground equipment (tools/rocket/pad_kit.py). -24 / -25: a storage vessel's metal jacket and
    // its glossy paint, -21 .. -23 brushed steel (shaders/metal_finish.glsl).
    { "tank_clad",  -24, { 0.74f, 0.75f, 0.76f }, 1.0f, {}, false },
    { "tank_white", -25, { 0.84f, 0.85f, 0.85f }, 1.0f, {}, false },
    // The instruments and fittings (tools/rocket/gse_kit.py; shaders/gse_kit.glsl): -26 the kit's atlas (uv = the place
    // in it), -27 painted steel with chips and run-off (the tint is the paint), -28 zinc-plated fasteners, -29 castings.
    { "gse_kit",    -26, { 1.00f, 1.00f, 1.00f }, 1.0f, {}, false },
    { "gse_p_grey", -27, { 0.36f, 0.39f, 0.41f }, 1.0f, {}, false },
    { "gse_p_blue", -27, { 0.05f, 0.18f, 0.46f }, 1.0f, {}, false },
    { "gse_p_red",  -27, { 0.52f, 0.045f, 0.03f }, 1.0f, {}, false },
    { "gse_p_yel",  -27, { 0.70f, 0.50f, 0.04f }, 1.0f, {}, false },
    { "gse_p_black", -27, { 0.035f, 0.035f, 0.04f }, 1.0f, {}, false },
    { "gse_zinc",   -28, { 0.62f, 0.63f, 0.66f }, 1.0f, {}, false },
    { "gse_cast",   -29, { 0.30f, 0.32f, 0.33f }, 1.0f, {}, false },
    { "gse_brass",   -4, { 0.78f, 0.57f, 0.22f }, 1.0f, {}, false },
    { "gse_rubber",  -1, { 0.022f, 0.022f, 0.024f }, 1.0f, {}, false },
    { "gse_lcd",     -1, { 0.25f, 1.0f, 0.45f }, 1.0f, { 0.5f, 2.4f, 0.9f }, true },
    { "gse_steel",   -5, { 0.40f, 0.42f, 0.44f }, 1.0f, {}, false },
    { "gse_blue",    -1, { 0.04f, 0.17f, 0.50f }, 1.0f, {}, false },
    { "gse_cab",     -1, { 0.58f, 0.60f, 0.58f }, 1.0f, {}, false },
    { "frost",       -1, { 0.90f, 0.93f, 0.96f }, 1.0f, {}, false },
    { "gravel",       0, { 1.05f, 1.02f, 0.98f }, 1.6f, {}, false },
    { "grate",       -5, { 0.16f, 0.17f, 0.18f }, 1.0f, {}, false },
    { "copper",      -2, { 0.78f, 0.42f, 0.24f }, 1.0f, {}, false },
    // The launch operations pavilion (levels/city/office/office.mesh, tools/office/make_office.py).
    // -3 = glass: see-through (cube.frag), casts no shadow, lets the sun in (rt.cpp).
    { "o_concrete",  28, { 1.12f, 1.10f, 1.07f }, 3.6f, {}, false },
    { "o_joint",     -1, { 0.17f, 0.17f, 0.165f }, 1.0f, {}, false },
    { "o_floor",     27, { 1.02f, 1.02f, 1.03f }, 4.5f, { 0.085f, 0.085f, 0.088f }, false },
    { "o_soffit",    -1, { 0.80f, 0.80f, 0.78f }, 1.0f, { 0.20f, 0.195f, 0.18f }, false },
    { "o_steel",     -1, { 0.045f, 0.047f, 0.052f }, 1.0f, {}, false },
    { "o_metal",     -2, { 0.50f, 0.52f, 0.54f }, 1.0f, {}, false },
    { "o_roof",      -2, { 0.20f, 0.21f, 0.23f }, 1.0f, {}, false },
    { "o_corten",    25, { 0.80f, 0.66f, 0.60f }, 2.8f, {}, false },
    { "o_wall",      48, { 0.766f, 0.754f, 0.719f }, 2.0f, { 0.19f, 0.185f, 0.17f }, false },       // (a little light of its own: a room's walls are never as dark as the sky's share of them)
    { "o_ceiling",   26, { 1.04f, 1.00f, 0.95f }, 2.6f, { 0.30f, 0.245f, 0.17f }, false },
    { "o_wood",      26, { 1.00f, 0.97f, 0.92f }, 2.0f, { 0.07f, 0.055f, 0.036f }, false },
    { "o_glass",     -3, { 0.055f, 0.085f, 0.095f }, 1.0f, {}, false },
    { "o_white",     -1, { 0.84f, 0.84f, 0.82f }, 1.0f, {}, false },
    { "o_black",     -1, { 0.016f, 0.016f, 0.018f }, 1.0f, {}, false },
    { "o_fabric",    29, { 0.26f, 0.44f, 0.52f }, 0.45f, {}, false },
    { "o_orange",    -1, { 0.80f, 0.27f, 0.045f }, 1.0f, {}, false },
    { "o_rug",       29, { 0.95f, 0.88f, 0.80f }, 0.9f, {}, false },
    { "o_soil",      -1, { 0.050f, 0.038f, 0.028f }, 1.0f, {}, false },
    { "o_bark",      -1, { 0.16f, 0.11f, 0.07f }, 1.0f, {}, false },
    { "o_plant",     -1, { 0.075f, 0.23f, 0.060f }, 1.0f, {}, false },
    { "o_plant_d",   -1, { 0.040f, 0.135f, 0.045f }, 1.0f, {}, false },
    { "o_light",     -1, { 1.0f, 0.95f, 0.84f }, 1.0f, { 2.8f, 2.55f, 2.1f }, true },
    { "o_screen",    36, { 1.25f, 1.25f, 1.25f }, 1.0f, { 0.0f, 0.0f, 0.0f }, true },        // (pictures: slot 36, an atlas - cube.frag)
    { "o_screen_b",  -1, { 1.0f, 0.62f, 0.20f }, 1.0f, { 0.95f, 0.50f, 0.10f }, true },
    // The service station (tools/gasstation/make_gasstation.py). Texture slots 37..42.
    { "g_poster",    36, { 0.62f, 0.62f, 0.62f }, 1.0f, { 0.0f, 0.0f, 0.0f }, true },        // (the diner's posters: the lower part of the same atlas, uv = the cell itself, v + 2)
    { "g_brick",     37, { 1.05f, 1.00f, 0.97f }, 1.6f, {}, false },
    { "g_asphalt",   38, { 0.85f, 0.85f, 0.87f }, 3.0f, {}, false },
    { "g_checker",   39, { 1.05f, 1.05f, 1.05f }, 2.4f, { 0.05f, 0.05f, 0.05f }, false },
    { "g_clad",      40, { 1.05f, 1.04f, 1.00f }, 2.0f, {}, false },
    { "g_paver",     41, { 0.52f, 0.55f, 0.58f }, 1.8f, {}, false },
    { "g_subway",    42, { 1.05f, 1.05f, 1.05f }, 1.2f, { 0.10f, 0.10f, 0.10f }, false },
    { "g_kerb",      -1, { 0.29f, 0.29f, 0.28f }, 1.0f, {}, false },     // (2026-12-05: concrete is ~0.40 - at 0.52 the kerb in a car's head lamps burnt out white at night)
    { "g_conc",      -1, { 0.40f, 0.40f, 0.385f }, 1.0f, {}, false },     // (2026-12-05: concrete, ~0.40)
    { "g_line",      -1, { 0.82f, 0.82f, 0.80f }, 1.0f, {}, false },
    { "g_steel",     -1, { 0.050f, 0.052f, 0.058f }, 1.0f, {}, false },
    { "g_metal",     -2, { 0.52f, 0.54f, 0.56f }, 1.0f, {}, false },
    { "g_chrome",    -2, { 0.82f, 0.83f, 0.85f }, 1.0f, {}, false },
    { "g_brushed",  -21, { 0.60f, 0.61f, 0.62f }, 1.0f, {}, false },       // brushed stainless steel: the brush along the piece on level faces (uv v), level on upright ones
    { "g_brushed_u", -22, { 0.60f, 0.61f, 0.62f }, 1.0f, {}, false },      // ... along uv u everywhere
    { "g_brushed_c", -23, { 0.62f, 0.63f, 0.64f }, 1.0f, {}, false },      // ... turned: circles on level faces (uv from the centre)
    { "g_roof",      -2, { 0.22f, 0.23f, 0.25f }, 1.0f, {}, false },
    { "g_white",     -1, { 0.86f, 0.86f, 0.84f }, 1.0f, {}, false },
    { "g_black",     -1, { 0.018f, 0.018f, 0.020f }, 1.0f, {}, false },
    { "g_red",       -1, { 0.62f, 0.035f, 0.030f }, 1.0f, {}, false },
    { "g_yellow",    -1, { 0.86f, 0.62f, 0.03f }, 1.0f, {}, false },
    { "g_wall",      48, { 0.86f, 0.85f, 0.81f }, 2.0f, { 0.20f, 0.195f, 0.18f }, false },
    { "g_ceiling",   48, { 0.17f, 0.18f, 0.20f }, 2.0f, { 0.035f, 0.036f, 0.04f }, false },      // (a dark painted deck with the services under it: make_gasstation.py services())
    { "g_door",      -1, { 0.16f, 0.20f, 0.24f }, 1.0f, {}, false },
    { "g_table",     -1, { 0.78f, 0.76f, 0.70f }, 1.0f, { 0.04f, 0.04f, 0.035f }, false },
    { "g_seat",      50, { 0.92f, 0.07f, 0.06f }, 0.5f, { 0.035f, 0.003f, 0.003f }, false },
    { "g_wood",      26, { 0.95f, 0.90f, 0.82f }, 1.6f, {}, false },
    { "g_soil",      -1, { 0.050f, 0.038f, 0.028f }, 1.0f, {}, false },
    { "g_plant",     -1, { 0.075f, 0.23f, 0.060f }, 1.0f, {}, false },
    { "g_plant_d",   -1, { 0.040f, 0.135f, 0.045f }, 1.0f, {}, false },
    { "g_bun",       -1, { 0.62f, 0.40f, 0.16f }, 1.0f, {}, false },
    { "g_glass",     -3, { 0.055f, 0.085f, 0.095f }, 1.0f, {}, false },
    // The tower's (tools/tower/make_tower.py). g_t_window is -7: a pane whose room is drawn by the shader
    // (cube.frag interior_window: the room behind every window, from the pane's uv = bay, floor).
    { "g_t_window",  -7, { 0.10f, 0.14f, 0.17f }, 1.0f, {}, false },
    { "g_t_spandrel", -2, { 0.060f, 0.075f, 0.095f }, 1.0f, {}, false },
    { "g_t_frame",   -2, { 0.26f, 0.21f, 0.15f }, 1.0f, {}, false },
    { "g_t_brass",   -2, { 0.95f, 0.70f, 0.28f }, 1.0f, {}, false },
    { "g_t_marble",  27, { 1.30f, 1.26f, 1.18f }, 3.2f, { 0.07f, 0.068f, 0.062f }, false },
    { "g_t_stone",   27, { 0.26f, 0.25f, 0.24f }, 2.4f, { 0.012f, 0.012f, 0.012f }, false },
    { "g_t_onyx",    -1, { 1.0f, 0.62f, 0.28f }, 1.0f, { 1.5f, 0.86f, 0.36f }, true },
    { "g_t_crown",   -1, { 1.0f, 0.92f, 0.78f }, 1.0f, { 2.2f, 2.0f, 1.6f }, true },
    { "g_t_rug",     29, { 0.30f, 0.07f, 0.06f }, 1.2f, { 0.012f, 0.003f, 0.003f }, false },
    { "g_t_leather", -1, { 0.085f, 0.050f, 0.030f }, 1.0f, { 0.006f, 0.004f, 0.002f }, false },
    { "g_glass_t",   -3, { 0.012f, 0.020f, 0.024f }, 1.0f, {}, false },     // tinted (privacy) glass: the bus's (glass_shade)
    { "g_p_red",     -1, { 0.66f, 0.05f, 0.04f }, 1.0f, { 0.02f, 0.0f, 0.0f }, false },
    { "g_p_yellow",  -1, { 0.88f, 0.70f, 0.06f }, 1.0f, { 0.02f, 0.016f, 0.0f }, false },
    { "g_p_blue",    -1, { 0.05f, 0.18f, 0.58f }, 1.0f, { 0.0f, 0.004f, 0.016f }, false },
    { "g_p_green",   -1, { 0.06f, 0.42f, 0.12f }, 1.0f, { 0.0f, 0.01f, 0.002f }, false },
    { "g_p_orange",  -1, { 0.86f, 0.32f, 0.04f }, 1.0f, { 0.02f, 0.008f, 0.0f }, false },
    { "g_p_purple",  -1, { 0.34f, 0.10f, 0.46f }, 1.0f, { 0.008f, 0.002f, 0.012f }, false },
    { "g_p_brown",   -1, { 0.20f, 0.10f, 0.045f }, 1.0f, {}, false },
    { "g_light",     -1, { 1.0f, 0.97f, 0.90f }, 1.0f, { 2.6f, 2.5f, 2.25f }, true },
    { "g_fridge",    -1, { 0.92f, 0.95f, 1.0f }, 1.0f, { 0.55f, 0.60f, 0.66f }, false },
    { "g_light_c",   -1, { 0.9f, 0.97f, 1.0f }, 1.0f, { 1.9f, 2.1f, 2.3f }, true },
    { "g_lcd",       -1, { 0.5f, 0.8f, 1.0f }, 1.0f, { 0.28f, 0.55f, 0.75f }, true },
    { "g_neon_r",    -1, { 1.0f, 0.12f, 0.08f }, 1.0f, { 3.2f, 0.22f, 0.12f }, true },
    { "g_neon_w",    -1, { 1.0f, 0.98f, 0.94f }, 1.0f, { 2.4f, 2.35f, 2.2f }, true },
    { "g_neon_b",    -1, { 0.2f, 0.5f, 1.0f }, 1.0f, { 0.25f, 0.9f, 3.0f }, true },
    { "g_neon_g",    -1, { 0.2f, 1.0f, 0.3f }, 1.0f, { 0.2f, 2.6f, 0.4f }, true },
    { "g_neon_y",    -1, { 1.0f, 0.85f, 0.2f }, 1.0f, { 2.8f, 2.1f, 0.2f }, true },
    // (the station's fine detail, tools/gasstation/make_station_detail.py: a diner's colours, printed paper, a pink tube)
    { "g_c_cream",   -1, { 0.88f, 0.80f, 0.62f }, 1.0f, {}, false },
    { "g_c_teal",    -1, { 0.07f, 0.36f, 0.37f }, 1.0f, {}, false },
    { "g_c_mint",    -1, { 0.46f, 0.74f, 0.64f }, 1.0f, {}, false },
    { "g_c_pink",    -1, { 0.84f, 0.33f, 0.44f }, 1.0f, {}, false },
    { "g_c_navy",    -1, { 0.025f, 0.05f, 0.17f }, 1.0f, {}, false },
    { "g_c_grey",    -1, { 0.28f, 0.29f, 0.31f }, 1.0f, {}, false },
    { "g_c_paper",   -1, { 0.90f, 0.89f, 0.84f }, 1.0f, { 0.03f, 0.03f, 0.028f }, false },
    { "g_neon_p",    -1, { 1.0f, 0.25f, 0.65f }, 1.0f, { 3.0f, 0.30f, 1.5f }, true },
    // traffic lights (tools/signal/make_signal.py): the dark lens, and the three lit ones
    { "g_sign_b",    -1, { 0.03f, 0.16f, 0.62f }, 1.0f, { 0.03f, 0.14f, 0.55f }, true },      // (a lit sign: the parking sign's blue, its white letter)
    { "g_sign_w",    -1, { 0.95f, 0.95f, 0.95f }, 1.0f, { 0.85f, 0.85f, 0.85f }, true },
    { "g_scan",      -1, { 0.10f, 0.85f, 1.0f }, 1.0f, { 0.25f, 3.2f, 4.4f }, true },       // (the airbase's scanner: its light)
    { "g_sig_off",   -1, { 0.035f, 0.035f, 0.04f }, 1.0f, {}, false },
    { "g_sig_r",     -1, { 1.0f, 0.10f, 0.06f }, 1.0f, { 5.0f, 0.22f, 0.10f }, true },
    { "g_sig_y",     -1, { 1.0f, 0.70f, 0.10f }, 1.0f, { 4.6f, 2.9f, 0.20f }, true },
    { "g_sig_g",     -1, { 0.10f, 1.0f, 0.55f }, 1.0f, { 0.25f, 4.6f, 2.2f }, true },
    // the story's lizard, its stone and the ground round it (tools/story/make_lizard.py; levels/city/code/story.cpp). No texture
    // slots: the skin, the stone and the pebbles read the story's own atlas (scene binding 79, story/story_atlas.cpp;
    // shaders/skin_finish.glsl -37 .. -39); the eye is worked out in the shader (-35)
    { "l_skin",      -37, { 1.0f, 1.0f, 1.0f }, 1.0f, {}, false },
    { "l_eye",       -35, { 1.0f, 1.0f, 1.0f }, 1.0f, {}, false },
    { "l_claw",      -1, { 0.040f, 0.032f, 0.026f }, 1.0f, {}, false },
    { "l_mouth",     -1, { 0.05f, 0.04f, 0.033f }, 1.0f, {}, false },
    { "l_tongue",    -1, { 0.40f, 0.11f, 0.13f }, 1.0f, {}, false },
    { "l_stone",     -38, { 1.08f, 1.05f, 1.0f }, 1.0f, {}, false },
    { "l_peb",       -39, { 0.95f, 0.90f, 0.84f }, 1.0f, {}, false },
    { "l_grav",      -39, { 0.85f, 0.80f, 0.74f }, 1.0f, {}, false },
    { "l_soil",      -39, { 0.78f, 0.60f, 0.44f }, 1.0f, {}, false },      // (the close ground round the stone: the scan as dry earth, story.cpp)
    { "l_grass",     -1, { 0.16f, 0.22f, 0.07f }, 1.0f, {}, false },
    { "l_grass_d",   -1, { 0.42f, 0.36f, 0.21f }, 1.0f, {}, false },
};
const Mat* find_mat(const std::string& n) {
    for (const auto& m : kMats) if (n == m.name) return &m;
    return nullptr;
}
} // namespace

// Dresses a loaded group: material, uv tile, and its place in the world.
void dress_group(game::LevelMesh& m, const std::string& group, glm::vec3 base) {
    // (a group is a material, or `<zone>.<material>`; a zone d<metres>_<name> is fine detail, drawn within that distance)
    const size_t dot = group.find('.');
    const std::string name = dot == std::string::npos ? group : group.substr(dot + 1);
    const Mat* mt = find_mat(name);
    if (dot != std::string::npos && group.size() > 2 && group[0] == 'd' && group[1] >= '0' && group[1] <= '9') m.show_m = float(std::atof(group.c_str() + 1));
    static const Mat kDefault{ "", -1, { 0.5f, 0.5f, 0.5f }, 1.0f, {}, false };
    if (!mt) mt = &kDefault;
    m.tex_albedo = m.tex_normal = mt->tex;
    m.tint = mt->tint; m.fallback = mt->tex >= 0 ? mt->tint * 0.5f : mt->tint;
    m.emissive = mt->emissive; m.full_emissive = mt->full_emissive;
    if (name == "lamp_red") m.point_lamp = 0.4f;          // (the obstruction lights: fx.cpp draws their glow sprites - castle_mesh.cpp)
    m.lit_by_day = mt->full_emissive && (name.rfind("o_", 0) == 0 || name.rfind("g_", 0) == 0);       // (the pavilion's and the station's screens, signs and room lights)
    m.relief = 0.0f;
    m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    for (auto& v : m.verts) {
        v.p += base; v.u /= mt->tile; v.v /= mt->tile;
        m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p);
    }
}
void dress_group(game::LevelMesh& m, const std::string& name) { dress_group(m, name, glm::vec3(0.0f)); }
} // namespace vibe
