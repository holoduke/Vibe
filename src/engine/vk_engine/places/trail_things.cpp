// WHAT STANDS ON THE WALKING TRAILS (2026-12-24; docs/systems/terrain.md "Walking trails"): the logs across the steep parts,
// the signposts, the cairns. levels/city/world/home.trailthings says where (tools/trails/make_trails.py), levels/city/trails/things.mesh
// is what they look like (tools/trails/make_things.py). They go into an object field (engine/object_field.h): one model of each
// kind however many stand, cells of 64 m that come and go round the eye. Poles and cairns are solid; a log is stepped over.
// (2026-12-26) Roots over the tread; plank bridges (deck_, rail_: half a metre a piece) and stepping stones (ford_) where a trail goes over
// a brook: these stand at a height of their own, not at the ground's. One walks on the boards and stones, the rail stops nobody.
#include "engine/log.h"
#include "engine/object_field.h"
#include "engine/resource.h"
#include "engine/terrain.h"
#include "engine/trails.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/props.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"

#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>

namespace vibe {
namespace {
struct Dress { const char* name; int tex; glm::vec3 tint; float tile; };
const Dress kDress[] = {      // (the wood's finishes: shaders/cabin_finish.glsl)
    { "bark", 16, { 0.62f, 0.55f, 0.47f }, 0.7f }, { "split", -80, { 0.30f, 0.255f, 0.20f }, 1.0f },
    { "board", -80, { 0.235f, 0.185f, 0.135f }, 1.0f }, { "board2", -80, { 0.255f, 0.225f, 0.19f }, 1.0f }, { "nail", -83, { 0.07f, 0.05f, 0.04f }, 1.0f },
    { "stone", 7, { 0.84f, 0.81f, 0.76f }, 1.6f }, { "stone2", 7, { 0.62f, 0.61f, 0.59f }, 1.3f }, { "letters", -1, { 0.74f, 0.72f, 0.64f }, 1.0f },
    // (the hikers' camps)
    { "ash", -1, { 0.30f, 0.29f, 0.28f }, 1.0f }, { "char", -1, { 0.022f, 0.019f, 0.017f }, 1.0f }, { "fly_green", -1, { 0.105f, 0.155f, 0.065f }, 1.0f }, { "fly_rust", -1, { 0.44f, 0.135f, 0.035f }, 1.0f },
    { "fly_dark", -1, { 0.050f, 0.055f, 0.058f }, 1.0f }, { "canvas", -1, { 0.46f, 0.40f, 0.28f }, 1.0f }, { "tentin", -1, { 0.055f, 0.052f, 0.046f }, 1.0f }, { "cord", -1, { 0.55f, 0.52f, 0.42f }, 1.0f },
    { "mat", -1, { 0.10f, 0.15f, 0.20f }, 1.0f }, { "bag", -1, { 0.055f, 0.10f, 0.20f }, 1.0f }, { "metal", -2, { 0.40f, 0.40f, 0.40f }, 1.0f }, { "mug", -1, { 0.62f, 0.63f, 0.60f }, 1.0f },
    { "chest", -1, { 0.10f, 0.22f, 0.36f }, 1.0f }, { "blanket", -1, { 0.36f, 0.075f, 0.055f }, 1.0f } };
}  // namespace

void TownLifeSys::trail_things_init() {
    if (trails::home().w.empty()) return;
    std::map<std::string, std::vector<game::LevelMesh>> by_kind;
    for (auto& g : game::load_mesh_groups("assets/trails/things.mesh")) {
        const size_t dot = g.name.find('.'), at = g.name.find('@');
        if (dot == std::string::npos || g.mesh.idx.empty()) continue;
        const std::string mat = g.name.substr(dot + 1, at == std::string::npos ? at : at - dot - 1);
        game::LevelMesh& m = g.mesh;
        for (const Dress& d : kDress) {
            if (mat != d.name) continue;
            m.tex_albedo = m.tex_normal = d.tex;
            m.tint = d.tint; m.fallback = d.tex >= 0 ? d.tint * 0.5f : d.tint;
            for (auto& v : m.verts) { v.u /= d.tile; v.v /= d.tile; }
        }
        m.relief = 0.0f;
        m.show_m = at == std::string::npos ? 220.0f : float(std::atof(g.name.c_str() + at + 1));
        by_kind[g.name.substr(0, dot)].push_back(std::move(m));
    }
    const res::Blob b = res::read("assets/world/home.trailthings");
    if (by_kind.empty() || !b.ok) { log::warnf("[trails] assets/trails/things.mesh or home.trailthings missing: no logs, posts or cairns"); return; }
    std::map<std::string, int> kinds;
    for (auto& [name, ms] : by_kind) kinds[name] = eng.sys<PropsSys>().objects_add_kind(name.c_str(), ms, name == "pole" || name == "bench" || name.rfind("cairn", 0) == 0 || name.rfind("deck", 0) == 0 || name.rfind("ford", 0) == 0 || name.rfind("camp", 0) == 0);
    const auto own_height = [](const std::string& k) { return k.rfind("deck", 0) == 0 || k.rfind("rail", 0) == 0 || k.rfind("ford", 0) == 0; };
    std::vector<uint8_t> high(kinds.size() + 1024, 0);
    for (const auto& [name, k] : kinds) if (k >= 0 && own_height(name)) { if (size_t(k) >= high.size()) high.resize(size_t(k) + 1, 0); high[size_t(k)] = 1; }
    constexpr float kCell = 64.0f;
    auto data = std::make_shared<std::unordered_map<uint64_t, std::vector<objf::Inst>>>();
    std::istringstream in{ std::string(b.text()) };
    size_t n = 0;
    for (std::string l; std::getline(in, l);) {
        std::istringstream is(l);
        std::string kind; objf::Inst I;
        if (!(is >> kind >> I.pos.x >> I.pos.z >> I.yaw >> I.scale >> I.pos.y)) continue;      // (a remark, an `arm` line)
        if (kind == "over" || kind == "seat" || kind == "camp") continue;                                                            // (the walkers' floor: engine/trails.h)
        const auto it = kinds.find(kind);
        if (it == kinds.end() || it->second < 0) { log::warnf("[trails] no model '%s' (run tools/trails/make_things.py)", kind.c_str()); continue; }
        I.kind = uint32_t(it->second);
        (*data)[objf::cell_key(glm::ivec2(glm::floor(glm::vec2(I.pos.x, I.pos.z) / kCell)))].push_back(I);
        ++n;
    }
    const float wl = eng.rt_.water_level;
    eng.sys<PropsSys>().objects_add_layer(kCell, 224.0f, [this, data, wl, high](glm::ivec2 c, float, std::vector<objf::Inst>& out) {
        const auto it = data->find(objf::cell_key(c));
        if (it == data->end()) return;
        for (objf::Inst I : it->second) {
            const float x = I.pos.x, z = I.pos.z;
            if (high[I.kind]) { out.push_back(I); continue; }
            I.pos.y += (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? eng.sample_terrain_height(x, z) : world_drawn_ground_height(x, z, wl, 9);
            out.push_back(I);
        }
    });
    log::infof("[trails] %zu logs, roots, posts, cairns, boards and stones", n);
}
}  // namespace vibe
