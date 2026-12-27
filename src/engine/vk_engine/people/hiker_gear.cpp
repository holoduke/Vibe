// WHAT THE HIKERS CARRY (2026-12-25; the owner: "people walking in the forest should wear hiking clothing and gear"). Everybody drawn
// in a `hike` row of wear.txt (npc.h is_hiker, player_body.cpp people_look) has a rucksack on his upper spine, its straps over the
// shirt he wears, and a rolled mat or a pair of poles, by his number. Mesh parts like any other of the world: they cast shadows and
// are in the reflections. The model: tools/hiking/make_gear.py -> assets/hiking/gear.mesh, in the people's own frame at rest, so
// the spine joint's skinning matrix places it. Clothes: assets/people_mh/wear.txt; where they walk: npc_people.cpp step_trail_hiker.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/log.h"
#include "engine/mh_people.h"
#include "engine/resource.h"
#include "game/level.h"

#include <glm/gtc/matrix_transform.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <unordered_map>
#include <vector>

namespace vibe {
namespace {
struct Finish { const char* name; int tex; glm::vec3 tint; };
// (-85 woven cloth, -83 bare metal: shaders/cabin_finish.glsl; -1 paint, plastic, foam)
constexpr Finish kFinish[] = {
    { "cloth", -85, { .060f, .110f, .150f } }, { "cloth2", -85, { .030f, .032f, .036f } }, { "mesh_", -85, { .038f, .040f, .042f } },
    { "web", -85, { .020f, .020f, .022f } },   { "buckle", -1, { .014f, .014f, .015f } },  { "foam", -1, { .110f, .135f, .075f } },
    { "foam_d", -1, { .022f, .022f, .024f } }, { "pole", -1, { .300f, .060f, .025f } },    { "steel", -83, { .400f, .410f, .420f } },
};
constexpr glm::vec3 kSack[] = { { .045f, .100f, .150f }, { .130f, .035f, .028f }, { .060f, .085f, .040f }, { .200f, .095f, .022f }, { .050f, .052f, .060f }, { .110f, .090f, .055f } };
constexpr glm::vec3 kMat[] = { { .110f, .135f, .075f }, { .075f, .085f, .100f }, { .170f, .120f, .045f } };
constexpr float kFar = 90.f;                                       // m: farther off the bodies are the crowd's

struct Gear {
    std::future<std::vector<game::MeshGroup>> reading;
    bool asked = false;
    struct Part { std::string set; int mat; };
    std::vector<Part> part;
    std::unordered_map<uint32_t, glm::mat4> was;                   // where each one's was a frame ago
    uint64_t frame = ~0ull;
} gear;
}  // namespace

void FacesSys::hiker_gear_destroy() {
    if (gear.reading.valid()) gear.reading.wait();
    eng.sys<PackagesSys>().destroy_mesh_parts(eng.hiker_mesh_);
    eng.hiker_draw_.clear(); gear = {};
}

void FacesSys::hiker_gear_parts(std::vector<const CastleMeshGpu*>& out) {
    eng.hiker_draw_.clear();
    if (!eng.people_ || !eng.people_->ok) return;
    struct One { const MpAvatar* a; PersonLook look; uint32_t who; };
    static std::vector<One> on; on.clear();
    for (const MpAvatar& a : eng.npc_bodies_) {
        if (!a.id || !a.drawn || a.corpse || !a.person || a.pose_rows.size() < eng.body_bones_.size() * 3) continue;
        const PersonLook L = people_look(a.person, a.dress);
        if (L.ctx == mhp::kCtxHike && L.mh >= 0 && glm::distance(glm::vec3(a.model[3]), eng.current_frame_view_.eye_pos) < kFar) on.push_back({ &a, L, a.person });
    }
    if (on.empty()) { gear.was.clear(); return; }
    if (!gear.asked) {
        gear.asked = true;
        gear.reading = std::async(std::launch::async, [path = res::resolve("asset:hiking/gear.mesh")] { return game::load_mesh_groups(path.c_str()); });
    }
    if (gear.reading.valid() && gear.reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        for (auto& g : gear.reading.get()) {
            const size_t dot = g.name.rfind('.');
            if (dot == std::string::npos) continue;
            int m = 0;
            for (int i = 0; i < int(std::size(kFinish)); ++i) if (g.name.substr(dot + 1) == kFinish[i].name) m = i;
            g.mesh.tex_albedo = g.mesh.tex_normal = kFinish[m].tex; g.mesh.tint = g.mesh.fallback = kFinish[m].tint; g.mesh.relief = 0.f;
            eng.hiker_mesh_.push_back(eng.sys<PackagesSys>().make_mesh_part(g.mesh));
            gear.part.push_back({ g.name.substr(0, dot), m });
        }
        eng.sys<PackagesSys>().build_mesh_part_blas(eng.hiker_mesh_);
        if (eng.hiker_mesh_.empty()) log::warn("[people] assets/hiking/gear.mesh missing: the hikers carry nothing (tools/hiking/make_gear.py)");
        else log::infof("[people] the hikers' gear: %zu parts", eng.hiker_mesh_.size());
    }
    if (eng.hiker_mesh_.empty()) return;
    static const int kSpine = eng.sys<BodySys>().body_bone("Spine2");
    if (kSpine < 0) return;
    // VIBE_DUMP_HIKER_POSE=<file>: the hikers' mean pose as they walk, every bone against the upper spine - what make_gear.py lays the straps over
    static const char* dump = std::getenv("VIBE_DUMP_HIKER_POSE");
    if (dump) {
        static std::vector<glm::mat4> sum(eng.body_bones_.size(), glm::mat4(0.f)); static int n = 0;
        const auto bone = [&](const One& o, size_t b) { const glm::vec4* r = &o.a->pose_rows[b * 3]; return glm::transpose(glm::mat4(r[0], r[1], r[2], glm::vec4(0, 0, 0, 1))); };
        for (const One& o : on) {
            const glm::mat4 inv = glm::inverse(bone(o, size_t(kSpine)));
            for (size_t b = 0; b < sum.size(); ++b) sum[b] += inv * bone(o, b);
            ++n;
        }
        if (n > 0 && eng.frame_number_ % 60 == 0)
            if (FILE* f = std::fopen(dump, "w")) {
                std::fprintf(f, "# bone and the three rows of its skinning matrix against Spine2's: the mean of %d, in the body files' metres (VIBE_DUMP_HIKER_POSE, people/hiker_gear.cpp)\n", n);
                for (size_t b = 0; b < sum.size(); ++b) {
                    std::fprintf(f, "%s", eng.body_bones_[b].name.c_str());
                    for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) std::fprintf(f, " %.5f", double(sum[b][c][r] / float(n) / (c == 3 ? eng.body_scale_ : 1.f)));
                    std::fprintf(f, "\n");
                }
                std::fclose(f);
            }
    }
    static std::unordered_map<uint32_t, glm::mat4> now; now.clear();
    for (const One& o : on) {
        const glm::vec4* r = &o.a->pose_rows[size_t(kSpine) * 3];
        // (the gear is in the people's FILES' metres; load_skin_mesh draws those bodies body_scale_ as big: without it the pack was a tenth too large, its straps 9 cm over the shoulders)
        const glm::mat4 M = o.a->model * glm::scale(glm::mat4(1.f), glm::vec3(o.look.width, o.look.height, o.look.width)) *
                            glm::transpose(glm::mat4(r[0], r[1], r[2], glm::vec4(0, 0, 0, 1))) * glm::scale(glm::mat4(1.f), glm::vec3(eng.body_scale_));
        now[o.who] = M;
        const auto w = gear.was.find(o.who);
        const uint32_t h = (o.who * 2654435761u) >> 8;
        const std::string mine = people_mh_wears(o.look);
        const glm::vec3 at(M * glm::vec4(0.f, 1.3f, .15f, 1.f));
        if (at.y - eng.sys<CarGroundSys>().people_ground(at.x, at.z) < 1.10f * o.look.height) continue;      // (he sits, at a camp's fire: his pack is off)
        for (size_t i = 0; i < eng.hiker_mesh_.size(); ++i) {
            const std::string& s = gear.part[i].set;
            if (s != mine && s != "pack" && !(s == "mat" && h % 5u < 3u) && !(s == "poles" && h % 5u > 1u) && !(s == "bottle" && h % 7u > 1u)) continue;
            CastleMeshGpu g = eng.hiker_mesh_[i];
            g.xf = M; g.xf_prev = w == gear.was.end() ? M : w->second;
            g.bmin = at - glm::vec3(.75f); g.bmax = at + glm::vec3(.75f);
            g.articulated = true;
            if (gear.part[i].mat == 0) g.tint = g.fallback = kSack[(h >> 5) % std::size(kSack)];
            if (gear.part[i].mat == 5) g.tint = g.fallback = kMat[(h >> 9) % std::size(kMat)];
            eng.hiker_draw_.push_back(g);
        }
    }
    gear.was.swap(now);
    for (const CastleMeshGpu& g : eng.hiker_draw_) out.push_back(&g);
}

}  // namespace vibe
