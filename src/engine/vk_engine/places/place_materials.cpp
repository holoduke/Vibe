// WHAT THE PLACES' KITS ARE MADE OF: the materials by name of the power models (p_*: the lines' towers) and of the yards (q_*: the
// quarry's lorries, the race track's walls and dressing, the tyre walls). Tables and nothing else; what a place does is its own file's.
#include "engine/vk_engine/internal.h"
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
} // namespace vibe
