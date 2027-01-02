// The soldier's body: the local player's own (seen from the eyes) and, through the same code,
// every other player's. A skinned mesh (built with MakeHuman / MPFB in Blender, tools/character/)
// posed by the animation library (src/anim, see docs/animation/architecture.md):
//
//   controller state  ->  anim::CharacterAnimator  ->  joint matrices  ->  bone palette  ->  GPU skinning (cube_skin.vert)
//
// This file only gathers what the animator is told (where the character is, how it moves, where
// it aims, what it holds), skins the result (about 43k vertices) into a per-frame vertex buffer
// and draws it with the ordinary mesh shader. The animator never touches the controller.

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/talk.h"
#include "engine/vk_engine/systems/arrest.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/limbs.h"
#include "engine/vk_engine/systems/stances.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/faces.h"
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/drape.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/strongbox.h"
#include "engine/vk_engine/systems/speedboats.h"
#include "engine/vk_engine/systems/stair_walk.h"
#include "engine/startup_jobs.h"
#include "game/body_hit.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/game_settings.h"
#include "engine/vk_engine/internal.h"
#include "engine/net/net.h"
#include "engine/vk_engine/state/rel_view.h"
#include "engine/vk_engine/people/bowler_pose.h"
#include "engine/vk_engine/people/party_play.h"
#include "engine/road_walk.h"
#include "engine/vk_engine/ground_close.h"
#include "anim/character_animator.h"
#include "anim/rook_hold.h"
#include "engine/vk_engine/state/airfield.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/fp_body.h"
#include "engine/carry_bag.h"
#include "engine/press_motion.h"
#include "game/story_seq.h"
#include "engine/ground_support.h"
#include "engine/vk_engine/state/sway.h"
#include "engine/vk_engine/state/body_rt_kinds.h"
#include "engine/net/net_anim.h"
#include "engine/vk_engine/player/parachute_pose.h"
#include "npc/npc.h"
#include "engine/cpu_prof.h"
#include "engine/log.h"
#include "game/tri_collision.h"
#include "engine/seg_pack.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/northbank_cars.h"
#include "engine/sway.h"
#include "engine/vk_engine/people/limb_world.h"
#include "anim/joint_limits.h"
#include "anim/limb_guard.h"
#include "engine/vk_engine/state/limb_guard.h"
#include "engine/vk_engine/state/pose_job.h"
#include "engine/build_fit.h"
#include "anim/shoulder_girdle.h"
#include "anim/speak_body.h"
#include "engine/talk_calm.h"
#include "engine/vk_engine/state/talk.h"
#include "engine/people_caps.h"
#include "anim/airborne.h"
#include "engine/vk_engine/player/mbricks_player.h"
#include "engine/vk_engine/player/walk_course.h"
#include "engine/vk_engine/player/lafan_prep.h"
#include "engine/vk_engine/player/seat_body.h"
#include "engine/vk_engine/state/tps.h"
#include "anim/pace_sync.h"
#include "anim/player_tuning.h"
#include "engine/vk_engine/state/player_seat.h"
#include "engine/vk_engine/npc_walk_trace.h"

#include <atomic>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>

namespace vibe {

thread_local PoseJobWork* t_pose_job = nullptr;      // (state/pose_job.h)
thread_local const glm::mat4* t_lying_log = nullptr;      // (VIBE_LOG_LYING: this pose's joints into the bed's frame - npc_world.cpp)

namespace {

// A pose of the animator being written (pose_finish -> body_push_pose): how much each hand is held to a point - a build's
// limbs are then fitted to the clip's contacts (engine/build_fit.h). Per thread: NPCs are posed on the job threads.
struct BuildFitIn {
    float hand[2] = { 0.0f, 0.0f }; float seat = 0.0f, drawn = 1.0f; build_fit::Wrap wrap{};      // (seat, drawn: build_fit.h seat_shift; wrap: wrap_fingers)
    float clav_e0[2] = { 0.0f, 0.0f }, clav_drop = -1.0f;      // (the collarbones before the animator's reach, and how far they may sink: build_fit.h Limbs::clav_floor; < 0 no floor)
    float clav_lift = -1.0f;                                    // (2026-12-12, aimgrid2: how far they may rise: build_fit.h Limbs::clav_ceil; < 0 no ceiling)
    float right_clav_lift = -1.f;
    float elbow_weight = 0.0f;
    glm::vec3 beyond[2]{};      // (a held hand's point beyond the canonical arm: build_fit.h Limbs::beyond)
    const float* tip_w[2] = { nullptr, nullptr }; glm::vec3 tip_at[2]{};      // (a hand whose FINGERTIPS lie on something: the point and which tips - the DJ's; CharacterAnimator::shape_weights)
    float own_legs = 0.0f, own_arms = 0.0f, guard = 1.0f;       // (a posture worked out on this body: anim/stance_layer.cpp - its own feet and hands are where they belong; the limb guard's share)
    float inl[2] = { 0.0f, 0.0f }, inl_top[2] = { 0.0f, 0.0f };      // (each elbow put where the forearm lines up with the held hand, and how high it may go: build_fit.h inline_elbow)
};
thread_local const BuildFitIn* t_build_fit = nullptr;
thread_local bool t_own_view = false;      // (the local player's own body in his own view: the sleeve trim - body_push_pose)
thread_local bool t_player_body = false;   // (the local player's own body, either view: the free arms' log - body_push_pose, VIBE_LOG_GRIP)

// THE METAHUMANS: people_mh's mode (settings; VIBE_MH), and each identity's eye height in metres when its files are there (init_people)
static std::atomic<uint32_t> g_looks_now{1}, g_looks_from{1};      // (people_look: the frame, and the cast it was worked out from)
int   g_mh_mode = 1;
float g_mh_eye[kMhIds] = {};
float g_mh_player_eye = mhp::kPlayerEyeMade;      // (the player's own identity's eye as made - "places player": init_people)
// the cast as people_look reads it (init_people; only written there, before anybody is drawn): who each identity is, whether it loaded
mhp::Rig g_mh_cast[kMhIds];
bool     g_mh_live[kMhIds] = {};
// each identity's tile of the skin atlas (cast.txt's third column; its own number without one): the same person in another outfit
// - a soldier in uniform and off duty - is two identities with one skin tile (2026-12-08)
int      g_mh_tile[kMhIds] = {};
// who is seen where in what (engine/mh_people.h Ctx; assets/people_mh/wear.txt, read by init_people)
mhp::Wardrobe g_mh_wear;
std::string   g_mh_names[kMhIds];

float env_float(const char* name, float def) {
    const char* s = std::getenv(name);
    return s ? float(std::atof(s)) : def;
}

double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct GroundProbe { const VulkanEngine* engine; float feet_y; float scale; float floor = -1e30f; float support = -1e30f; bool close_ground = false; };      // (scale: PoseJob's - the animator asks in the model's units)
inline float support_ground(float g, float support) { return ground::with_support(g, support); }      // ("outfit_floor": engine/ground_support.h)

}  // namespace

int BodySys::body_bone(const char* name) const {
    for (size_t i = 0; i < eng.body_bones_.size(); ++i)
        if (eng.body_bones_[i].name == name) return int(i);
    return -1;
}

// Reads one .qchar. with_bones: this is the file the skeleton is taken from (and the scale that
// puts the model's eyes at the player's eye height); every other file must be on that skeleton.
// How loose the top and the trousers of a MetaHuman's body sit, 0..1 (tools/character/cloth_loose.py); nothing known of it: no folds are drawn in them.
static glm::vec2 cloth_loose_of(std::string_view path) {
    static const std::unordered_map<std::string, glm::vec2> all = [] {
        std::unordered_map<std::string, glm::vec2> m;
        std::vector<uint8_t> raw;
        if (!segpack::read_file_or_packed("assets/people_mh/cloth.loose", raw)) { log::warn("[people] assets/people_mh/cloth.loose is not there: no folds in the clothes"); return m; }
        std::istringstream in(std::string(raw.begin(), raw.end()));
        std::string name;
        for (glm::vec2 v; in >> name >> v.x >> v.y;) m[name] = glm::max(v, glm::vec2(0.0f));
        return m;
    }();
    const size_t from = path.rfind("mh_"), end = path.rfind("_lod0");
    if (from == path.npos || end == path.npos || end < from + 3) return glm::vec2(0.0f);
    const auto it = all.find(std::string(path.substr(from + 3, end - from - 3)));
    return it == all.end() ? glm::vec2(0.0f) : it->second;
}

bool BodySys::load_skin_mesh(const char* file, SkinMesh& out, bool with_bones, bool rt_part, std::vector<glm::vec3>* joints,
                                  bool defer, bool rt_only) {
    if (rt_only && eng.people_) {
        auto it = eng.people_->rt_sources.find(file);
        if (it != eng.people_->rt_sources.end()) {
            append_rt_skin(it->second);
            return true;
        }
    }
    std::string path;
    // (a MetaHuman's files, mh_*: assets/people_mh - git-ignored, tools/character/make_mh_people.py)
    const bool mh = std::strncmp(file, "mh_", 3) == 0;
    static const char* const kDirs[2][2] = { { "assets/character/", "../assets/character/" }, { "assets/people_mh/", "../assets/people_mh/" } };
    for (const char* dir : kDirs[mh ? 1 : 0]) {
        if (segpack::file_or_packed_exists(std::string(dir) + file)) { path = std::string(dir) + file; break; }
    }
    if (path.empty()) return false;
    // (the file, or in a release its packed copy unpacked to the same bytes - engine/seg_pack.h)
    std::vector<uint8_t> bytes;
    defer = defer && !with_bones && !rt_part && !rt_only && eng.people_ && segpack::skin_prefix(path,bytes);
    if (!defer && !segpack::read_file_or_packed(path, bytes)) {
        log::warnf("[body] %s: cannot be read", file);
        return false;
    }
    // Only the rig goes through the name/parent parser.
    std::istringstream f(std::string(bytes.begin(),bytes.begin()+std::min<size_t>(bytes.size(),15316)), std::ios::binary);
    char magic[4]{};
    uint32_t nb = 0, nv = 0, ni = 0;
    f.read(magic, 4);
    f.read(reinterpret_cast<char*>(&nb), 4);
    f.read(reinterpret_cast<char*>(&nv), 4);
    f.read(reinterpret_cast<char*>(&ni), 4);
    if (std::memcmp(magic, "QCH1", 4) != 0 || nb == 0 || nb > 255 || nv == 0 || nv > 2000000 || ni > 12000000) {
        log::warnf("[body] %s: bad character file", file);
        return false;
    }
    std::vector<BodyBone> bones(nb);
    for (BodyBone& b : bones) {
        char name[32]{};
        int32_t parent = -1;
        f.read(name, 32);
        f.read(reinterpret_cast<char*>(&parent), 4);
        f.read(reinterpret_cast<char*>(&b.head), 12);
        f.read(reinterpret_cast<char*>(&b.tail), 12);
        name[31] = 0;
        b.name = name;
        if (const size_t c = b.name.find(':'); c != std::string::npos) b.name = b.name.substr(c + 1);
        b.parent = parent;
    }
    if (!f.good() || ni<3 || ni%3) return false;
    startup::SkinData data;
    if (!defer && !data.decode(bytes, with_bones ? 1.f : eng.body_scale_, nv, ni)) {
        log::warnf("[body] %s: bad character geometry", file);
        return false;
    }
    if (with_bones) {
        eng.body_bones_ = std::move(bones);
        // Scale so the model's eyes are at the player's standing eye height.
        float top = 0.0f;
        for (const auto& v : data.rest) top = std::max(top, v.position.y);
        const int head = body_bone("Head");
        // (the head is not in this mesh: its height is the neck joint plus a head)
        const float model_eye = head >= 0 ? eng.body_bones_[head].head.y + 0.035f : top + 0.13f;
        const float stand_eye = game::Player::kBodyEyeHeight;
        eng.body_scale_ = stand_eye / std::max(model_eye, 0.5f);
        for (auto& vertex : data.rest) vertex.position *= eng.body_scale_;
        for (BodyBone& b : eng.body_bones_) { b.head *= eng.body_scale_; b.tail *= eng.body_scale_; }
        log::infof("[body] soldier: %u bones, scale %.3f (model eye %.3f m)", nb, eng.body_scale_, model_eye);
    } else {
        // (a MetaHuman's: the 62 first, then the look block's rows and its own extra joints - engine/mh_people.h)
        bool same = bones.size() == eng.body_bones_.size() || (mh && bones.size() > eng.body_bones_.size() && bones.size() <= kSkinBones);
        for (size_t i = 0; same && i < eng.body_bones_.size(); ++i) same = bones[i].name == eng.body_bones_[i].name && bones[i].parent == eng.body_bones_[i].parent;
        if (!same) {
            log::warnf("[body] %s is on another skeleton than the body: not used (export the character again)", file);
            return false;
        }
        if (joints) {                   // (a build's: the same bones, its own joints)
            joints->resize(bones.size());
            for (size_t i = 0; i < bones.size(); ++i) (*joints)[i] = bones[i].head * eng.body_scale_;
        }
    }
    if (rt_part) append_rt_skin(data);
    if (rt_only) return true;
    out.index_count = ni;
    out.vertex_count = nv;
    if (mh && eng.people_ && std::strstr(file, "_body") && std::strstr(file, "_lod0.") && !std::strstr(file, "_body_fp")) {
        eng.people_->cloth_loose[&out] = cloth_loose_of(path);
        eng.people_->body_files[&out] = path;
    }
    if (defer) {
        eng.people_->detail.push_back({&out, std::move(path), std::move(bytes)});
        out.detail_slot = uint32_t(eng.people_->detail.size());
    } else {
        upload_skin(out,data);
        if (mh && eng.people_ && !std::strstr(file, "_body_fp")) eng.people_->coarse.push_back({&out, path, {}});
        // Keep only the CPU copies needed for the ray-traced bodies. The
        // same head can be referenced by multiple outfits.
        const std::string_view name(file);
        if (eng.people_ && name.ends_with("_lod2.qchar") && name.find("hair")==name.npos)
            eng.people_->rt_sources.emplace(file,std::move(data));
    }
    return true;
}

void BodySys::append_rt_skin(const startup::SkinData& data) {
    const uint32_t first = uint32_t(eng.body_rt_rest_.size());
    eng.body_rt_rest_.insert(eng.body_rt_rest_.end(),data.rest.begin(),data.rest.end());
    eng.body_rt_skin_.insert(eng.body_rt_skin_.end(),data.skin.begin(),data.skin.end());
    for (auto i : data.indices) eng.body_rt_idx_.push_back(first+i);
}

void BodySys::upload_skin(SkinMesh& out,const startup::SkinData& data) {
    // (the levels of detail's lists after the mesh's own, their points after its own)
    static_assert(std::size(decltype(SkinMesh::lod.first){}) == skinlod::kLevels);
    const skinlod::Lods& L = data.lods;
    std::vector<uint32_t> all;
    out.lod = {};
    if (L.levels) {
        all.reserve(data.indices.size() + L.indices.size());
        all.assign(data.indices.begin(), data.indices.end());
        all.insert(all.end(), L.indices.begin(), L.indices.end());
        out.lod.levels = L.levels; out.lod.split = uint32_t(data.split); out.lod.copies = uint32_t(L.copy_of.size());
        for (int k = 0; k < L.levels; ++k) { out.lod.first[k] = out.index_count + L.first[k]; out.lod.count[k] = L.count[k]; out.lod.before[k] = L.before[k]; out.lod.error[k] = L.error[k]; }
    }
    const std::vector<uint32_t>& idx = L.levels ? all : data.indices;
    out.rest = create_mesh_from_data(eng.device_,eng.allocator_,eng.graphics_queue_,eng.graphics_queue_family_,
                                    data.rest.data(),uint32_t(data.rest.size()),idx.data(),uint32_t(idx.size()));
    out.skin = create_mesh_from_data(eng.device_,eng.allocator_,eng.graphics_queue_,eng.graphics_queue_family_,
                                    data.skin.data(),uint32_t(data.skin.size()),data.indices.data(),3);
}

// A hair file's indices that are hair of the head - the beard after them is drawn by itself (people/face_mix.cpp) -; anything else: all of it.
size_t BodySys::hair_split(const SkinMesh* m) const {
    const SkinMesh* first = &eng.people_->mh_hair[0][0];
    const size_t n = size_t(kMhIds) * size_t(kBodyLods);
    if (m < first || m >= first + n) return size_t(-1);
    const size_t at = size_t(m - first);
    return size_t(eng.sys<FaceMixSys>().scalp(int(at / size_t(kBodyLods)), int(at % size_t(kBodyLods))));
}

// The meshes that were there from the start get their levels of detail: two at a time, when nothing nearer is wanted.
void BodySys::coarse_step(startup::FrameBudget& budget) {
    auto& p = *eng.people_;
    size_t busy = 0;
    for (size_t i = 0; i < p.coarse.size() && busy < 2; ++i) {
        auto& c = p.coarse[i];
        if (!c.ready.valid()) {
            ++busy;
            c.ready = p.workers->submit(8, 8, [path = c.path, scale = eng.body_scale_, nv = c.target->vertex_count, ni = c.target->index_count, split = hair_split(c.target)] {
                startup::SkinData mesh;
                std::vector<uint8_t> raw;
                if (!segpack::read_file_or_packed(path, raw) || !mesh.decode(raw, scale, nv, ni)) return startup::SkinData{};
                mesh.add_lods(split);
                return mesh;
            });
            continue;
        }
        if (c.ready.wait_for(std::chrono::seconds(0)) != std::future_status::ready) { ++busy; continue; }
        if (!budget.take(size_t(c.target->vertex_count) * sizeof(Vertex) * 2 + c.target->index_count * 8)) break;
        const startup::SkinData mesh = c.ready.get();
        if (mesh.lods.levels && c.target->rest.vertex_buffer) {
            for (const Mesh* old : { &c.target->rest, &c.target->skin }) { eng.retire_buffer(old->vertex_buffer, old->vertex_alloc); eng.retire_buffer(old->index_buffer, old->index_alloc); }
            GpuAsyncBatch upload(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
            upload_skin(*c.target, mesh);
        }
        p.coarse.erase(p.coarse.begin() + ptrdiff_t(i));
        if (p.coarse.empty()) { p.coarse.shrink_to_fit(); log::info("[people] every mesh has its levels of detail"); }
        break;      // (one a frame)
    }
}

// A request is made by the mesh selector, never by distance to an unrelated
// NPC. First publish the nearest detail, then prefetch for the next LOD.
bool BodySys::stream_people(startup::FrameBudget& budget) {
    if (!eng.people_ || !eng.people_->workers) return false;
    auto& p=*eng.people_;
    // The close-up meshes of people nobody has seen close by for a minute go back (up to 320 MB after an evening in town,
    // 2026-12-23); the coarser one stands in while they are read again.
    if (const double now=glfwGetTime(); now-p.swept>2.0) {
        p.swept=now;
        size_t freed=0; int n=0;
        for (auto& d:p.detail) {
            auto& m=*d.target;
            if (d.own || d.demand || d.ready.valid() || !m.rest.vertex_buffer || now-d.used<60.0) continue;
            for (Mesh* one : {&m.rest,&m.skin}) {
                eng.retire_buffer(one->vertex_buffer,one->vertex_alloc);
                eng.retire_buffer(one->index_buffer,one->index_alloc);
                *one=Mesh{};
            }
            freed+=size_t(m.vertex_count)*sizeof(Vertex)*2+m.index_count*4; ++n;
        }
        if (n) log::infof("[people] %d close-up meshes let go, %.0f MB",n,double(freed)/1048576.0);
    }
    if (!p.streaming) { coarse_step(budget); return false; }
    unsigned active=0;
    for (const auto& d:p.detail) active += d.ready.valid();
    bool waiting=false;
    std::optional<GpuAsyncBatch> uploads;
    for (int urgency : {2,1}) for (auto& d:p.detail) {
        if (d.demand!=urgency) continue;
        auto& m=*d.target;
        if (!d.ready.valid() && active<8) {
            ++active;
            d.ready=p.workers->submit(-urgency,16,
                [path=d.path, prefix=d.prefix, scale=eng.body_scale_, nv=m.vertex_count, ni=m.index_count, split=hair_split(&m)] {
                    startup::SkinData mesh;
                    std::vector<uint8_t> raw;
                    if (!segpack::read_file_or_packed(path,raw) || raw.size()<prefix.size() ||
                        !std::equal(prefix.begin(),prefix.end(),raw.begin()) || !mesh.decode(raw,scale,nv,ni))
                        return startup::SkinData{};
                    mesh.add_lods(split);
                    return mesh;
                });
        }
        if (!d.ready.valid() || d.ready.wait_for(std::chrono::seconds(0))!=std::future_status::ready ||
            !budget.take(size_t(m.vertex_count)*sizeof(Vertex)*2+m.index_count*4)) {
            waiting=true;
            continue;
        }
        auto mesh=d.ready.get();
        --active;
        if (!mesh.indices.empty()) {
            if (!uploads) uploads.emplace(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
            upload_skin(m,mesh);
        }
        else log::warnf("[people] keeping adjacent LOD for %s",d.path.c_str());
        d.demand=0;
        d.used=glfwGetTime();
    }
    p.streaming=waiting;
    return waiting;
}

static bool load_body_animation(anim::AnimationSet& set, const std::string& lafan, std::string& why) {
    bool loaded = false;
    // VIBE_ANIM_ASSET=<path.qanim>: this cooked set instead of soldier.qanim (a test cook with extra clips beside the game's own)
    static const char* kAsset = std::getenv("VIBE_ANIM_ASSET");
    // (2026-12-11) LaFAN1 cooked on this machine (player/lafan_prep.h: the first start fetches and cooks it, the loading
    // screen says "Preparing animations"); "" = the shipped database. A cooked file that does not load: the shipped one.
    for (const char* p : { kAsset ? kAsset : lafan.empty() ? "assets/character/soldier.qanim" : lafan.c_str(), "assets/character/soldier.qanim", "../assets/character/soldier.qanim" }) {
        std::ifstream t(p, std::ios::binary);
        if (!t.good()) continue;
        const char* pack = std::ifstream("assets/character/player_motion.qanim").good()
            ? "assets/character/player_motion.qanim" : "../assets/character/player_motion.qanim";
        loaded = set.load(p, &why, kAsset ? nullptr : pack);
        if (loaded) { if (p == lafan.c_str()) log::infof("[body] animation: LaFAN1 cooked on this machine (%s)", p); break; }
        log::warnf("[body] %s: %s", p, why.c_str());
    }
    return loaded;
}

void BodySys::prepare_body_animation() {
    // The animation set has a single writer until init_player_body; the
    // startup queue is drained even if Vulkan initialization fails.
    if (!startup::preparation || std::getenv("VIBE_NO_BOOT_PREFETCH")) return;
    eng.animation_source_ = std::getenv("VIBE_ANIM_ASSET") ? std::string{} : lafan_prep::asset_for_start();
    eng.animation_load_ = startup::preparation->submit(1, 128, [this] {
        std::string why;
        bool ok = load_body_animation(eng.anim_set_, eng.animation_source_, why);
        return std::make_pair(ok, std::move(why));
    });
}

void BodySys::init_player_body() {
    if (!load_skin_mesh("soldier_fp.qchar", eng.body_lod_[0], true)) {
        log::info("[body] no assets/character/soldier_fp.qchar - no visible player body");
        eng.body_bones_.clear();
        return;
    }
    const uint32_t nb = uint32_t(eng.body_bones_.size());
    load_skin_mesh("soldier_fp_lod1.qchar", eng.body_lod_[1], false);
    eng.body_rt_rest_.clear(); eng.body_rt_skin_.clear(); eng.body_rt_idx_.clear();
    load_skin_mesh("soldier_fp_lod2.qchar", eng.body_lod_[2], false, true);
    load_skin_mesh("soldier_head.qchar", eng.head_lod_[0], false);
    load_skin_mesh("soldier_head_lod1.qchar", eng.head_lod_[1], false);
    load_skin_mesh("soldier_head_lod2.qchar", eng.head_lod_[2], false, true);
    // (the ray-traced copies: kind 0 is the soldier as just read; init_people adds a kind for each build - state/body_rt_kinds.h)
    rt_body_kinds().assign(1, RtBodyKind{ 0u, uint32_t(eng.body_rt_rest_.size()), 0u, uint32_t(eng.body_rt_idx_.size()) });
    init_people();
    eng.sys<LimbsSys>().sway_init();
    eng.init_body_rt();
    {   // (the card has the ray-traced copies, or nothing is traced: what the bodies on the ground need of them stays)
        std::vector<RtBodyPoint>& points = rt_body_points();
        points.assign(std::min(eng.body_rt_rest_.size(), eng.body_rt_skin_.size()), RtBodyPoint{});
        for (size_t i = 0; i < points.size(); ++i) {
            const Vertex& s = eng.body_rt_skin_[i];
            const float bone[4] = { s.position.x, s.position.y, s.position.z, s.normal.x }, w[4] = { s.normal.y, s.normal.z, s.uv.x, s.uv.y };
            points[i].position = eng.body_rt_rest_[i].position;
            for (int k = 0; k < 4; ++k) {
                points[i].bone[k] = uint16_t(std::clamp(bone[k] + 0.5f, 0.0f, 65535.0f));
                points[i].part[k] = uint16_t(std::clamp(w[k], 0.0f, 1.0f) * 65535.0f + 0.5f);
            }
        }
        std::vector<Vertex>().swap(eng.body_rt_rest_); std::vector<Vertex>().swap(eng.body_rt_skin_); std::vector<uint32_t>().swap(eng.body_rt_idx_);
    }
    log::infof("[body] triangles by level of detail: body %u / %u / %u, head %u / %u / %u (0 = file missing: the level before is drawn)",
               eng.body_lod_[0].index_count / 3, eng.body_lod_[1].index_count / 3, eng.body_lod_[2].index_count / 3,
               eng.head_lod_[0].index_count / 3, eng.head_lod_[1].index_count / 3, eng.head_lod_[2].index_count / 3);
    if (nb > kSkinBones) log::warnf("[body] %u bones: more than the palette holds (%u)", nb, kSkinBones);
    eng.body_R_.assign(nb, glm::mat3(1.0f));
    eng.body_P_.assign(nb, glm::vec3(0.0f));

    // Animation: the cooked asset (tools/anim/cook_main.cpp -> vibe_animcook). Its skeleton must
    // be this mesh's, joint for joint, or the skin would follow the wrong bones.
    eng.body_animator_.reset();
    std::string why;
    bool loaded = false;
    const auto selected = std::getenv("VIBE_ANIM_ASSET") ? std::string{} : lafan_prep::asset_for_start();
    if (eng.animation_load_.valid()) {
        auto result = eng.animation_load_.get();
        loaded = result.first;
        why = std::move(result.second);
    }
    // A local cook may have completed while preparing the world.
    if (!loaded || selected != eng.animation_source_)
        loaded = load_body_animation(eng.anim_set_, selected, why);
    if (loaded) {
        const anim::SkeletonDef& s = eng.anim_set_.runtime->skeleton();
        bool same = size_t(s.size()) == eng.body_bones_.size();
        for (size_t i = 0; same && i < eng.body_bones_.size(); ++i)
            same = s.names[i] == eng.body_bones_[i].name && s.parents[i] == eng.body_bones_[i].parent &&
                   glm::length(s.rest_pos[i] - eng.body_bones_[i].head) < 2e-3f;
        if (!same) { loaded = false; why = "its skeleton is not the character mesh's (cook the asset again)"; }
    }
    if (!loaded) {
        log::warnf("[body] no animation: assets/character/soldier.qanim %s - the body is not drawn",
                   why.empty() ? "is missing (run vibe_animcook)" : why.c_str());
        eng.anim_set_ = anim::AnimationSet{};
        return;
    }
    eng.body_animator_ = std::make_unique<anim::CharacterAnimator>(eng.anim_set_);
    body_drive::tune_new(*eng.body_animator_, eng.anim_set_.db);      // (the player's own: anim/player_tuning.h - every other player's copy gets the same, multiplayer.cpp)
    apply_anim_tuning(eng.body_animator_->tuning);
    if (std::getenv("VIBE_LOG_AIMHEAD")) eng.body_animator_->tuning.debug_head = true;      // ([aimhead] lines: body_push_pose)
    eng.anim_debug_ = std::getenv("VIBE_ANIM_DEBUG") != nullptr;
    log::infof("[body] animation: %s, %d clips (%.1f MB compressed), motion database %u frames (%.1f MB), %zu jumps",
               eng.anim_set_.runtime->name(), eng.anim_set_.runtime->num_clips(), double(eng.anim_set_.runtime->clip_bytes()) / 1048576.0,
               eng.anim_set_.db.frames(), double(eng.anim_set_.db.memory_bytes()) / 1048576.0, eng.anim_set_.db.jumps().size());
}

// The animation's style, without a rebuild: VIBE_ANIM_TUNE="name=value,name=value". Names:
//   halflife (s, inertial blend)   run_speed (m/s the game's run is matched to in the capture)
//   max_rate  max_stride  max_warp (rad)  lean (0 = none)  foot_ik  foot_lock  stride_warp  orient_warp
//   hand_ik (0/1)   air (airborne pose strength)   air_sway   land_dip   jump_pose   reach_time (s)
//   search (s between searches)   lock_speed (m/s above which feet are not held)
void BodySys::apply_anim_tuning(anim::AnimTuning& t) const {
    const char* s = std::getenv("VIBE_ANIM_TUNE");
    if (!s) return;
    std::string spec(s);
    size_t at = 0;
    while (at < spec.size()) {
        const size_t end = std::min(spec.find(',', at), spec.size());
        const std::string kv = spec.substr(at, end - at);
        at = end + 1;
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = kv.substr(0, eq);
        const float v = float(std::atof(kv.c_str() + eq + 1));
        if (k == "halflife") t.inertial_halflife = v;
        else if (k == "run_speed") t.matcher.run_speed = v;
        else if (k == "max_rate") t.max_rate = v;
        else if (k == "max_stride") t.max_stride = v;
        else if (k == "max_warp") t.max_orient_warp = v;
        else if (k == "lean") t.lean_strength = v;
        else if (k == "foot_ik") t.foot_ik = v != 0.0f;
        else if (k == "foot_lock") t.foot_lock = v != 0.0f;
        else if (k == "stride_warp") t.stride_warp = v != 0.0f;
        else if (k == "orient_warp") t.orient_warp = v != 0.0f;
        else if (k == "hand_ik") t.hand_ik = v != 0.0f;
        else if (k == "air") t.airborne_pose_strength = v;
        else if (k == "air_sway") t.air_sway = v;
        else if (k == "land_dip") t.land_dip = v;
        else if (k == "jump_pose") t.jump_pose = v;
        else if (k == "reach_time") t.air.reach_time = v;
        else if (k == "search") t.matcher.search_interval = v;
        else if (k == "turn_pivot") t.turn_pivot_time = v;          // (gait4: a turn about's plant pivot, seconds; 0 off)
        else if (k == "stop_match") t.stop_match = v != 0.0f;       // (gait4: distance-matched stops)
        else if (k == "turn_pivot_setoff") t.turn_pivot_setoff = v != 0.0f;   // (gait5: the pivot also on a set-off the other way)
        else if (k == "recorded") { if (v == 0.0f) t.step_sway = t.step_in = t.swing_fold = t.stroll_elbow = 0.0f; }      // (=0: the walk before it was measured against recorded people, docs/animation/real_people.md)
        else if (k == "step_half_min") t.step_half_min = v;          // (gait6: the run's stance half-width, m; 0 off)
        else if (k == "face") t.face = v;
        else if (k == "blink") t.blink_hold = v;
        else if (k == "jaw") t.jaw_hold = v;
        else if (k == "eyes") t.eyes_hold = v;
        else if (k == "idle_look") t.idle_look = v;
        else if (k == "lock_speed") t.foot_lock_max_speed = v;
        else if (k == "turn_in_place") t.turn_in_place = v != 0.0f;     // (2026-12-01: hips lag, then follow; feet step)
        else if (k == "fp_motion") t.fp_motion = v;                     // (the own weapon's sway / bob / sprint; 0 = none)
        else if (k == "cam_bob") t.fp_camera_bob = v;                  // (the first-person camera bob from the foot plants; 0 = none)
        else if (k == "posture") t.posture_tp = v != 0.0f;              // (2026-12-02, seen from outside: lean of the pace, steady head, rifle with the chest - anim/posture.h)
        else if (k == "head_steady") t.head_steady = v;
        else if (k == "twist_damp") t.carry_twist_damp = v;
        else if (k == "rifle_follow") t.rifle_follow = v;
        else if (k == "strafe_run") t.strafe_run_speed = v;             // (m/s sideways from which the legs run turned to the side)
        else if (k == "moving_aim") t.moving_aim = std::clamp(v, 0.f, 1.f);
        else if (k == "aim_performer") t.aim_performer = int(std::clamp(v, 1.f, 4.f));
        else if (k == "aim_data") t.aim_data = v;                         // (2026-12-11: the captured aim's upper body, 0 = the built pose only)
        else if (k == "aim_blade") t.aim_blade = v;                       // (2026-12-11: the share of the captured aim's blade kept)
        else if (k == "aim_grid") t.aim_grid = v;                         // (2026-12-12: the aim pose grid, anim/aim_grid.h; 0 = the procedural spread alone)
        else if (k == "clav_lift") t.clav_lift_max = v;                   // (2026-12-12, aimgrid2: radians a collarbone may rise over the pose's own; < 0 no ceiling)
        else if (k == "stock_weld") t.stock_weld = v;                     // (2026-12-12, aimgrid2: the face down onto the stock; 0 = off)
        else if (k == "arm_settle") t.arm_settle = v;                     // (2026-12-12, aimgrid2: a rifle arm's bones rolled as drawn; 0 = off)
        else if (k == "bore_to_point") t.bore_to_point = v;               // (2026-12-12, aimgrid3: shouldered, the bore through the aim point; 0 = the sight line)
        else if (k == "aim_line_down") t.aim_line_down = v;               // (2026-12-13, aimdown: radians the held gun's line goes down at most; < 0 = no limit)
        else if (k == "fight_posture") t.fight_posture = v;               // (leaning into the gun: anim/posture_layer.cpp; 0 off)
        else if (k == "face_below_line") t.face_below_line = v;           // (2026-12-12, aimgrid5: radians the face may look under the line of sight, shouldered; < 0 = no floor)
        else log::warnf("[body] VIBE_ANIM_TUNE: unknown name '%s'", k.c_str());
    }
}

void BodySys::destroy_player_body() {
    tps_destroy();                          // (tps.cpp)
    eng.destroy_body_rt();
    destroy_people();
    eng.destroy_skin_blur();
    for (SkinMesh* set : { eng.body_lod_, eng.head_lod_ })
        for (int i = 0; i < kBodyLods; ++i) {
            destroy_mesh(eng.allocator_, set[i].rest);
            destroy_mesh(eng.allocator_, set[i].skin);
            set[i] = SkinMesh{};
        }
    eng.body_animator_.reset();
    eng.body_bones_.clear();
}

// What a foot at world (x, z) stands on, for a character whose feet are at feet_y: the terrain,
// or the top of a level box (floor, stair, bridge) under that point that the character could be
// standing on. Level boxes are known near the local player only (the collision broadphase).
float BodySys::anim_ground_height(float x, float z, float feet_y, float box_top) const {
    float g = eng.sample_terrain_height(x, z);
    // Match the mover's non-box floors, including ledges above deep terrain.
    if (eng.bridge_placed_) {
        const float deck = game::stone_bridge_deck_height(eng.bridge_a_, eng.bridge_b_, 2.0f * eng.castle_road_.half_width, x, z);
        if (deck > g && deck <= feet_y + .6f) g = deck;
    }
    const auto& rocks = eng.sys<RocksSys>().rockf_walk_meshes();
    if (!rocks.empty()) {
        float y; glm::vec3 normal;
        if (tricol::floor_below(rocks, x, z, feet_y + .6f, g, .55f, y, normal)) g = y;
    }
    if (const float sp = sloped_pad_top(eng.drive_pads_, x, z); sp > g && sp < feet_y + 0.6f) g = sp;      // (a paved ramp: internal.h)
    if (float wh = 0.0f; road_floor_at(x, z, wh) && wh > g && wh < feet_y + 0.6f) g = wh;       // (a road's pavement: road_walk.h Floor)
    // The shelter's platform is a mesh. Probe it at each foot, even when
    // the body centre has already crossed the edge on its way to the bus.
    if (eng.npc_) {
        const float stop = eng.npc_->bus_floor({x,z},g);
        if (stop <= feet_y + .6f) g = stop;
        g = eng.npc_->bus_step({x,z},feet_y,g);
    }
    // (the treads and the deck of the jet at the stand: no solid of the scenery, props.cpp gives them to the walker alone)
    if (globe::current().home) g = eng.sys<CharterSys>().seen().floor(x,z,feet_y,g);
    for (const collision::AABB& a : eng.near_static_) {
        if (x < a.min.x || x > a.max.x || z < a.min.z || z > a.max.z) continue;
        if (a.max.y > feet_y + 0.6f || a.max.y > box_top) continue;               // above the knees: a wall, not a floor
        g = std::max(g, a.max.y);
    }
    // (a boulder's round top: the walker stands on the stone, not on its box - tri_collision.h)
    for (const collision::AABB& a : eng.near_round_) {
        if (x < a.min.x || x > a.max.x || z < a.min.z || z > a.max.z) continue;
        const tricol::Round one[] = { tricol::round_in_box(a.min, a.max) };
        float y = 0.0f; glm::vec3 n;
        if (tricol::floor_below_rounds(one, x, z, feet_y + 0.6f, g, 0.5f, y, n)) g = std::max(g, y);
    }
    return g;
}

// One character, one frame: the animator is told what the controller (or the network) says,
// and its pose goes into the bone palette (`palette` gets its first row; nullptr: pose only).
// Leaves the pose in body_R_ / body_P_ (model space) for whoever needs it next (a ragdoll
// taking over).
void BodySys::pose_character(anim::CharacterAnimator& a, anim::CharacterAnimationInput& in, int* palette, std::vector<glm::vec4>* keep, float scale) {
    PoseJob job{ &a, &in, scale };
    pose_update_all(&job, 1);
    pose_finish(a, in, palette, keep);
}

void BodySys::pose_update_all(PoseJob* jobs, int count) {
    if (count <= 0) return;
    static const auto ground_cb = [](void* user, float x, float z) -> float {
        const GroundProbe* p = static_cast<const GroundProbe*>(user);
        // (the player's foot stands only on what his body can step onto: not on the seat or the crate he walks along)
        const float box_top = p->support > -1e20f ? p->support + collision::kStepHeight + 0.005f : 1e30f;
        // (2026-12-13, "scenewalk": a story scene's body stands on the scene's floor - the paved way before the tower, 0.66 m over
        //  the ground the probe knows there: its floors are known only round the player's own capsule, which travels with the camera)
        // A crawler's contacts can be a metre apart. Include the same
        // close-range soil relief as npc_feet_on_ground_impl at each one.
        if (p->close_ground) {
            const auto& engine = *p->engine;
            const float floor = engine.sys<BodySys>().anim_ground_height(x,z,p->feet_y);
            const float land = engine.sample_terrain_height(x,z);
            const float close = ground_close(x,z,engine.sys<CarGroundSys>().people_ground(x,z),land,engine.rt_.water_level,
                std::clamp(engine.rt_.terrain_raymarch_octaves,4,24),0.f);
            return support_ground(std::max({floor,close,p->floor}),p->support);
        }
        if (p->scale == 1.0f) return support_ground(std::max(p->engine->sys<BodySys>().anim_ground_height(x, z, p->feet_y, box_top), p->floor), p->support);
        return support_ground(std::max(p->engine->sys<BodySys>().anim_ground_height(x * p->scale, z * p->scale, p->feet_y, box_top), p->floor), p->support) / p->scale;
    };
    GroundProbe probes[1 + net::kMaxPlayers];
    count = std::min(count, int(std::size(probes)));
    for (int i = 0; i < count; ++i) {
        anim::CharacterAnimationInput& in = *jobs[i].in;
        const float s = jobs[i].scale > 0.0f ? jobs[i].scale : 1.0f;
        probes[i] = GroundProbe{ &eng, in.position.y, s, jobs[i].floor, jobs[i].support, s == 1.f && in.injury.low > 0.f };
        // (level floors are known within the broadphase's reach of the local player; further out a
        // character's feet stay level rather than follow terrain that may lie under a floor)
        const glm::vec2 dc(in.position.x - eng.near_static_center_.x, in.position.z - eng.near_static_center_.y);
        if (glm::dot(dc, dc) < 20.0f * 20.0f) { in.ground_height = ground_cb; in.ground_user = &probes[i]; }
        in.gravity = eng.game_.gravity;
        // A body drawn at `s` of the model's size (a player's soldier: net_anim.h player_body_frame):
        // the animator's world is the real one divided by s, so a stride, a fall, a held foot and the
        // ground under it are in the model's own units (what was model space is the caller's: eye_local, ...)
        if (s != 1.0f) {
            in.position /= s; in.velocity /= s; in.desired_velocity /= s; in.ground_velocity /= s;
            in.gravity /= s;
            for (int k = 0; k < in.footholds.n; ++k) in.footholds.at[k] /= s;
        }
        in.stand_eye_height = game::Player::kBodyEyeHeight;
        ++eng.anim_lod_count_[glm::clamp(in.lod, 0, 3)];
        // VIBE_TEST_SHOULDER=<frame>,<frame>..: the collarbones turned straight to a held hand (no floor: as before 2026-12-10)
        // until the first frame, with their floor (anim/shoulder_girdle.h) until the next, ... (before / after pictures in one run)
        static const std::vector<int> kShoulderAt = [] { std::vector<int> f; if (const char* e = std::getenv("VIBE_TEST_SHOULDER")) { std::stringstream ss(e); std::string t; while (std::getline(ss, t, ',')) f.push_back(std::atoi(t.c_str())); } return f; }();      // VIBE_TEST_SHOULDER=<frame>,<frame>..: the collarbones without their floor (as before 2026-12-10) until the first frame, with it until the next, and so on (before / after pictures in one run)
        if (!kShoulderAt.empty()) {
            size_t n = 0; while (n < kShoulderAt.size() && int(eng.frame_number_) >= kShoulderAt[n]) ++n;
            jobs[i].animator->tuning.clav_drop_max = (n & 1u) ? anim::girdle::kMaxDrop : -1.0f;
        }
    }
    const double t0 = now_ms();
    static const bool kSerial = std::getenv("VIBE_ANIM_SERIAL") != nullptr;       // A/B: one after the other
    if (count == 1 || kSerial) {
        for (int i = 0; i < count; ++i) jobs[i].animator->update(*jobs[i].in);
    } else {
        jobs::parallel_for(count, 1, [&](int begin, int end) {
            for (int i = begin; i < end; ++i) jobs[i].animator->update(*jobs[i].in);
        });
    }
    for (int i = 0; i < count; ++i) {          // (the input back in the world's units: the caller goes on with it - a ragdoll's speed, a second pose)
        const float s = jobs[i].scale > 0.0f ? jobs[i].scale : 1.0f;
        if (s == 1.0f) continue;
        anim::CharacterAnimationInput& in = *jobs[i].in;
        in.position *= s; in.velocity *= s; in.desired_velocity *= s; in.ground_velocity *= s; in.gravity *= s;
        for (int k = 0; k < in.footholds.n; ++k) in.footholds.at[k] *= s;
    }
    eng.anim_ms_ += float(now_ms() - t0);          // (wall time: what the frame waits for)
}

struct BodySys::PoseBuffers { std::vector<glm::mat3>& R; std::vector<glm::vec3>& P; std::vector<glm::vec3>& Pb; std::vector<glm::vec4>& rows; const anim::limb::World*& guard; const void** key; };
BodySys::PoseBuffers BodySys::pose_buffers(VulkanEngine& e) {
    if (PoseJobWork* j = t_pose_job) return { j->R, j->P, j->Pb, j->rows, j->guard, &j->key };
    return { e.body_R_, e.body_P_, e.body_Pb_, e.body_rows_, e.limb_guard_pending_, e.limb_guard_ ? &e.limb_guard_->key : nullptr };
}

void BodySys::pose_finish(anim::CharacterAnimator& a, const anim::CharacterAnimationInput& in, int* palette, std::vector<glm::vec4>* keep, int build,
                               const anim::limb::World* world) {
    if (in.lod >= 3) return;
    const double t1 = now_ms();
    const PoseBuffers W = pose_buffers(eng);
    const std::span<const glm::mat4> m = a.model();
    const size_t nb = std::min(eng.body_bones_.size(), m.size());
    for (size_t i = 0; i < nb; ++i) {
        W.R[i] = glm::mat3(m[i]);
        W.P[i] = glm::vec3(m[i][3]);
    }
    if (palette) {
        W.guard = world;            // (the limb guard, for this pose only: body_push_pose)
        if (W.key) *W.key = &a;      // (whose pose: its correction is eased from its own last one - people/limb_guard.cpp)
        // (ON A SEAT - build_fit.h seat_shift: the seat pose, a seated loop, or as far as sitting down / getting up / a car's
        //  door clip has carried the hips to the seat - the animator's own weight of that warp)
        float seat = in.seated || (in.action_warp && in.action_warp_full && in.action_clip >= 0) ? 1.0f : 0.0f;
        if (seat == 0.0f && in.action_warp && in.action_clip >= 0) {
            const float dur = eng.anim_set_.runtime->clip(in.action_clip).duration;
            const float u = dur > 0.05f ? glm::clamp(in.action_time / dur, 0.0f, 1.0f) : 1.0f;
            seat = u * u * (3.0f - 2.0f * u);
            if (in.action_warp_from_start) seat = 1.0f - seat;
        }
        static const bool kNoSeat = std::getenv("VIBE_NO_SEAT_RULE") != nullptr;      // VIBE_NO_SEAT_RULE=1: a seated build keeps its own hip height and the drawn scale about the model's origin (as before 2026-12-08, to compare)
        if (kNoSeat) seat = 0.0f;
        BuildFitIn fit{ { a.hand_pin(0), a.hand_pin(1) }, seat, world ? world->drawn : 1.0f, build_fit::Wrap{ a.support_wrap(), a.weapon.wrap_share, a.support_wrap_weight() } };
        // (the collarbones never under the pose's own less kMaxDrop - anim/shoulder_girdle.h; the animator's floor, so build_fit adds no drop of its own)
        for (int s = 0; s < 2; ++s) { fit.clav_e0[s] = a.debug().clav_e0[s]; fit.beyond[s] = a.hand_beyond(s); }
        fit.clav_drop = a.tuning.clav_drop_max;
        fit.clav_lift = a.tuning.clav_lift_max;
        fit.right_clav_lift = a.right_clav_lift();
        fit.elbow_weight = a.elbow_clearance_weight();
        fit.own_legs = a.own_legs(); fit.own_arms = a.own_arms(); fit.guard = a.guard_share();
        // (the elbows where the forearms line up with a rifle's hands, on this body's own arms - build_fit.h inline_elbow)
        for (int s = 0; s < 2; ++s) { fit.inl[s] = a.arm_inline(s); fit.inl_top[s] = a.arm_inline_top(s); }
        for (int s = 0; s < 2; ++s) if (a.shape_on(s)) { fit.tip_w[s] = a.shape_weights(s); fit.tip_at[s] = a.shape_grip(s); }
        t_build_fit = &fit;
        *palette = body_push_pose(keep, build);
        W.guard = nullptr;
        if (W.key) *W.key = nullptr;
        t_build_fit = nullptr;
        if (!t_pose_job) eng.skin_ms_ += float(now_ms() - t1);
    }
}

// Several at a time (state/pose_job.h). The main thread waits, so what they read stands still; the guard's memory of each of them is made here
// first, for the jobs only look it up.
void BodySys::pose_finish_all(std::span<const PoseFinish> who) {
    if (who.empty()) return;
    const double t0 = now_ms();
    for (const PoseFinish& f : who) eng.sys<LimbsSys>().limb_guard_expect(f.a);
    jobs::parallel_for(int(who.size()), 4, [&](int first, int last) {
        for (int i = first; i < last; ++i) {
            const PoseFinish& f = who[size_t(i)];
            PoseJobWork& w = *f.to;
            w.R.resize(eng.body_R_.size()); w.P.resize(eng.body_P_.size()); w.sway = false;
            int row = -1;
            t_pose_job = &w;
            pose_finish(*f.a, *f.in, &row, nullptr, f.build, f.world);
            t_pose_job = nullptr;
        }
    });
    eng.skin_ms_ += float(now_ms() - t0);
}

// What a job has finished, taken over as if it had been done here now: the engine's buffers hold it, its cloth and hair swing, its rows go to the card.
int BodySys::pose_take(PoseJobWork& w, std::vector<glm::vec4>* keep, int build) {
    eng.body_R_.swap(w.R); eng.body_P_.swap(w.P); eng.body_Pb_.swap(w.Pb); eng.body_rows_.swap(w.rows);
    if (w.sway) eng.sys<LimbsSys>().sway_rows(build, eng.body_rows_);
    if (keep) *keep = eng.body_rows_;
    return body_push_rows(eng.body_rows_);
}

// The local player's body for this frame. Called once the frame's camera is known (the body
// rides on the interpolated camera, like the flashlight).
const bowler_grip::Grip& BodySys::own_grip() const { return bowler_grip::of(eng.anim_set_, eng.player_build_, eng.people_ ? eng.people_->rest_of(eng.player_build_) : std::span<const glm::vec3>(), game::Player::kBodyScale); }

void BodySys::update_player_body(float dt) {
    ++g_looks_now;
    eng.body_drawn_ = false;
    eng.anim_ms_ = eng.skin_ms_ = 0.0f;
    eng.body_palette_used_ = 0;                // (first of the frame's three: this, mp_pose_avatars, corpses_update)
    eng.body_palette_prev_ = eng.body_palette_;
    eng.body_palette_ = -1;
    eng.body_cam_bob_ = glm::vec4(0.0f);                  // (the first-person camera bob: set below when the body is posed on foot)
    for (int& c : eng.anim_lod_count_) c = 0;
    // The cosmetic reload runs out by itself; firing ends it at once (combat.cpp).
    if (eng.body_reload_left_ > 0.0f) eng.body_reload_left_ = std::max(0.0f, eng.body_reload_left_ - glm::clamp(dt, 0.0f, 0.1f));
    if (!eng.gun_in_hand()) eng.body_reload_left_ = 0.0f;
    // (the MetaHumans: who the NPC world shows as one, and the player's own body - settings people_mh, player_mh;
    //  VIBE_MH=<0|1|2> and VIBE_PLAYER_MH=<0|1|2> for test pictures)
    {
        static const int kMh = std::getenv("VIBE_MH") ? std::atoi(std::getenv("VIBE_MH")) : -1;            // VIBE_MH=<0 none, 1 most, 2 all but uniforms>: MetaHuman people (settings people_mh)
        static const int kPmh = std::getenv("VIBE_PLAYER_MH") ? std::atoi(std::getenv("VIBE_PLAYER_MH")) : -1;   // VIBE_PLAYER_MH=<0 the soldier, 1 the MetaHuman man, 2 the woman>: the player's body (settings player_mh)
        const int mode_was = g_mh_mode;
        g_mh_mode = kMh >= 0 ? kMh : eng.game_.people_mh;
        if (g_mh_mode != mode_was) ++g_looks_from;
        eng.player_build_ = player_mh_build(kPmh >= 0 ? kPmh : eng.game_.player_mh);
    }
    // A STORY SCENE'S SEAT (levels/city/code/story.cpp, actor kind `player`: Ritler in the bus): his own body seated where the scene
    // puts it - not where the camera is (the player is carried with the scene's camera) - and drawn from outside.
    PlayerSeat story_seat;
    const bool story_sit = eng.sys<StorySys>().story_player_seat(story_seat);
    // (2026-12-13, part 2: ... or ON HIS FEET where the scene puts him - `act t stand <place>`, `act t walk <m> <s>`: no seat is
    //  active then, story_seat.seat_pos is where his feet are, story_walk his velocity)
    glm::vec3 story_walk(0.0f);
    const bool story_stand = story_sit && eng.sys<StorySys>().story_player_stands(story_walk);
    if (eng.body_bones_.empty() || !eng.body_animator_ || (!eng.game_.player_body && !tps_active() && !story_sit)) return;
    CPU_SCOPE("player body");
    dt = glm::clamp(dt, 0.0f, 0.05f);

    // ---- where the body stands ----
    // WHAT THE BODY IS DRIVEN BY (2026-12-13, engine/body_drive.h; tps.cpp body_drive_local): the controller, the view, the
    // crosshair's point - one set of numbers, posed from here and sent to the others (mp_update), whose copies of this
    // body go through the same step / fill as this one
    body_drive::Drive drv;
    body_drive_local(drv);
    float yaw = eng.player_.yaw, pitch = eng.player_.pitch;
    float tps_aim_yaw = 0.0f;                          // (third person: the aim's yaw from the hips - the chest twists to it)
    const bool tps = tps_body_frame(drv, yaw, pitch, tps_aim_yaw);       // third person: the body faces and aims its own way (tps.cpp)
    if (story_sit) { yaw = story_seat.seat_yaw; pitch = 0.0f; tps_aim_yaw = 0.0f; }
    const bool arrested = !story_sit && eng.sys<ArrestSys>().body_yaw(yaw);      // (he turns his back to the officer: people/arrest_world.cpp)
    if (arrested) { pitch = 0.0f; tps_aim_yaw = 0.0f; }
    // IN A TALK THE BODY LOOKS AT WHO IT TALKS TO (2026-12-09, the owner: "our player's posture when talking to an NPC ...
    // He looks a bit down now"). The cause: seen from outside the body aims where the CAMERA's crosshair lies
    // (tps_body_frame: aim_smooth - the third-person camera's ray), and in a talk the camera is the film's: over a
    // shoulder, on her hands, on the counter. The trunk bent forward and the head went down after whatever the shot
    // framed. In a talk the aim is the player's own view instead - talk.cpp turns that to her head - eased in and out
    // with the talk; `talk_w` is also how tall he stands (anim/posture.h upright_turns, below).
    // VIBE_NO_TALK_PRESENCE=1: as before (to compare).
    static float talk_w = 0.0f;
    {
        static const bool kNoTall = std::getenv("VIBE_NO_TALK_PRESENCE") != nullptr;      // VIBE_NO_TALK_PRESENCE=1: in a talk the player's body aims after the film camera and stands as the idle take has him (as before 2026-12-09, to compare)
        talk_w += ((eng.sys<TalkSys>().talk_active() && !kNoTall ? 1.0f : 0.0f) - talk_w) * (1.0f - std::exp(-glm::clamp(dt, 0.0f, 0.05f) / 0.35f));
        if (talk_w < 1e-3f) talk_w = 0.0f;
        if (tps && talk_w > 0.0f) {
            pitch = glm::mix(pitch, glm::clamp(eng.player_.pitch, -0.35f, 0.35f), talk_w);
            tps_aim_yaw = glm::mix(tps_aim_yaw, glm::clamp(float(std::remainder(eng.player_.yaw - yaw, 6.2831853f)), -1.0f, 1.0f), talk_w);
        }
    }
    const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    const float eye_h = game::Player::kHalfExtents.y + eng.player_.eye_offset_y();
    const float crouch = glm::clamp(eng.player_.crouch_shown(), 0.0f, 1.0f);
    const float look_down = glm::smoothstep(0.15f, 1.25f, -pitch);
    // The eye sits in front of the neck; further when looking down, so the view is never inside the chest.
    static const float kBack0 = env_float("VIBE_BODY_BACK", body_drive::kBack0);
    // (looking down, the bottom of the view looks back past straight down: the body stays behind that)
    static const float kBackDown = env_float("VIBE_BODY_BACK_DOWN", body_drive::kBackDown);
    // FIRST PERSON, THE SHOULDERS CLOSER UNDER THE EYE (2026-12-10, agent "grip4"; the owner: "fix the grip and sleeve" - the
    // support forearm came up from just under the camera, its sleeve's end filling the lower left and hiding the hand).
    // 11 cm put the shoulders so far behind the eye that the support arm, reaching the fore-end 50 cm out, was nearly
    // straight and ran from behind the camera to the hand, seen end-on. 4 cm (looking level; back to 11 as the look goes
    // down, where the chest would come into view) bends it: the elbow drops below the picture and the forearm rises into it
    // from the lower edge at an angle (the [fpview] test). The body's own eyes are not where the camera is anyway - it
    // has no head in its own view. VIBE_BODY_BACK_FP=<m>: another (0.11: as before).
    static const float kBackFp = env_float("VIBE_BODY_BACK_FP", 0.04f);      // VIBE_BODY_BACK_FP=<m>: in first person, looking level, the eye this far in front of the body (0.04; 0.11 as before 2026-12-10)
    const float back = (tps ? kBack0 : glm::mix(kBackFp, kBack0, look_down)) + kBackDown * look_down + 0.25f * crouch;
    const glm::vec3 eye = eng.player_eye_drawn_;              // (the camera's eye in first person; in third person the camera is behind)
    // (seated in a story scene: the root where game/seat_choice.h seated_root has it - 0.30 m before the seat, on the floor under it)
    glm::vec3 feet = story_stand ? story_seat.seat_pos
                   : story_sit ? glm::vec3(story_seat.seat_pos.x, story_seat.seat_pos.y - 0.44f, story_seat.seat_pos.z) + fwd * 0.30f
                               : eye - drv.peek - glm::vec3(0.0f, eye_h, 0.0f) - fwd * back;
    // OVER A LOW OBSTACLE (game/vault.h), seen from outside: the clip has the leap in it, so its root stays on the floor under the path,
    // raised or lowered by what this top is over or under the clip's own (kVaultTop), as far as he is up
    static const anim::ClipId vault_clip = eng.anim_set_.runtime ? eng.anim_set_.runtime->find_clip("vault") : anim::ClipId(-1);
    constexpr float kVaultTop = 0.86f;
    game::VaultPlan leap = eng.player_.vault;
    leap.t = std::max(leap.t - (1.0f - std::clamp(eng.physics_accumulator_ * 120.0f, 0.0f, 1.0f)) / 120.0f, 0.0f);      // (drawn between two ticks, as his place is)
    // (... or hops over it, both hands on it: the take's own way over the ground is the path's)
    static const std::array<anim::ClipId, game::kClimbKinds> climb_clips = [&] {
        std::array<anim::ClipId, game::kClimbKinds> c; c.fill(-1);
        if (eng.anim_set_.runtime) for (int k = 0; k < game::kClimbKinds; ++k) c[size_t(k)] = eng.anim_set_.runtime->find_clip(game::climb_take(game::ClimbKind(k)).clip);
        return c;
    }();
    const anim::ClipId over_clip = leap.climbs() ? climb_clips[size_t(leap.climb)] : vault_clip;
    const bool leaping = leap.active && tps && over_clip >= 0 && !story_stand && !story_sit && (!leap.climbs() || leap.t >= leap.lead);
    if (leaping && leap.climbs()) feet.y = leap.from.y - game::Player::kHalfExtents.y + leap.floor(leap.t) + leap.raise(leap.t);
    else if (leaping) feet.y = leap.from.y - game::Player::kHalfExtents.y + leap.floor(leap.t) + (leap.top - leap.floor(leap.t) + game::VaultPlan::kClear - kVaultTop) * leap.share(leap.t);
    // THE HUMAN PACE AND SOFT SYNC (2026-12-12, agent "gait2"; anim/pace_sync.h, docs/animation/lafan.md "Motion"): third
    // person on foot the drawn body starts, stops and turns at a person's pace and its root follows the capsule within
    // 15 cm, instead of being pinned to a capsule that reaches 4 m/s in a tenth of a second. Settings tps_pace* - OFF by
    // default: measured worse on the LaFAN1 database (more slide and pops in strafes, aimed walks, turns about).
    static anim::PaceSync pace;
    static body_drive::ViewRate view_turn;
    const float view_rate = view_turn.step(eng.player_.yaw, dt);
    const glm::vec3 pace_wish = drv.wish;      // (the keys OR the stick, as far as it is pushed: body_drive_local)
    const glm::vec3 foot_center = eng.player_.position - glm::vec3(0, game::Player::kHalfExtents.y, 0);
    const bool walk_mode = !story_sit && !eng.player_swimming_ && !eng.fly_mode_ && !eng.player_.vault.active &&
                           !eng.sys<RestSys>().player_seat().active && eng.jeep_ride_ < 0 && !eng.jeep_driving() && !eng.sys<RestSys>().sleep_busy();
    if (!walk_mode) eng.walk_contact_ = {};
    else drv.grounded = eng.walk_contact_.grounded(eng.player_.on_ground, drv.jump, eng.player_.velocity.y, dt,
        foot_center.y, game::Player::kHalfExtents.x * .9f, [&](float x, float z) {
            // The general IK probe accepts a tread 60 cm above the foot.
            // Limit this search to the contact band so a higher obstacle
            // cannot hide a valid floor underneath it.
            return anim_ground_height(foot_center.x+x, foot_center.z+z, foot_center.y + .18f - .60f);
        });
    const bool pace_on = tps && eng.game_.tps_pace && walk_mode && drv.grounded && !eng.sys<PartySys>().party_player_bowl().throws && std::getenv("VIBE_BODY_WALK") == nullptr;
    {
        anim::PaceParams pp;
        pp.start_time = eng.game_.tps_pace_start; pp.stop_time = eng.game_.tps_pace_stop; pp.turn_rate = eng.game_.tps_pace_turn;
        const glm::vec2 drawn = pace.update(glm::vec2(feet.x, feet.z), glm::vec2(eng.player_.velocity.x, eng.player_.velocity.z), glm::vec2(pace_wish.x, pace_wish.z), pp, dt, pace_on);
        if (!story_sit) { feet.x = drawn.x; feet.z = drawn.y; }
    }
    // Model space: +X right, +Y up, -Z forward, in the model's units: the player's soldier is drawn
    // kBodyScale of the model's size (its eyes at the camera's height - net_anim.h player_body_frame),
    // so the eye is at (0, eye_h, -back) / S there.
    const float S = game::Player::kBodyScale;
    eng.body_model_ = net::player_body_frame(glm::mat4(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(feet, 1.0f)));
    if (tps && eng.tps_->chute.active)
        eng.body_model_ = parachute_pose::body(eng.tps_->chute,eng.tps_->eye,eye_h);
    auto to_model = [&](glm::vec3 world) {
        const glm::vec3 d = world - feet;
        return glm::vec3(glm::dot(d, right), d.y, -glm::dot(d, fwd)) / S;
    };
    auto dir_to_model = [&](glm::vec3 d) { return glm::vec3(glm::dot(d, right), d.y, -glm::dot(d, fwd)); };

    // ---- what the controller says ----
    // Test hooks: VIBE_BODY_WALK=<m/s> moves the body as if walking forward at that speed,
    // VIBE_BODY_STRAFE=<m/s> adds a sideways speed (to the right), VIBE_BODY_AIR=<m/s> holds it
    // in the air rising at that speed, VIBE_BODY_FIRE=<shots/s> fires, VIBE_BODY_RELOAD=1 reloads
    // in a loop.
    // (VIBE_BODY_WALKBACK=<m/s>: backward at that speed)
    static const float kWalkBack = env_float("VIBE_BODY_WALKBACK", 0.0f);
    static const float kWalk = kWalkBack > 0.0f ? 0.0f : env_float("VIBE_BODY_WALK", -1.0f), kStrafe = env_float("VIBE_BODY_STRAFE", 0.0f);
    static const float kAir = env_float("VIBE_BODY_AIR", 1e9f), kFire = env_float("VIBE_BODY_FIRE", 0.0f);
    static const bool kReload = std::getenv("VIBE_BODY_RELOAD") != nullptr;
    const bool hooked = kWalk >= 0.0f || kAir < 1e8f;
    anim::CharacterAnimationInput in;
    in.dt = dt;
    // (position, motion, facing, aim and its point, stance, the wish, what is held: engine/body_drive.h fill - the one
    //  place, for this body and for every other player's copy of it. Third person: the rifle's line through what the
    //  crosshair is on once the body is on the aim; first person: always, at least 4 m out.)
    {
        glm::vec3 ap;
        body_drive::Aim aim{ yaw, pitch, tps_aim_yaw };
        if (tps) tps_head_look(aim);
        aim.look_w *= story_sit || story_stand ? 0.0f : 1.0f - talk_w;      // (a scene and a talk say themselves where he looks)
        body_drive::fill(in, drv, aim, feet, back, tps, !tps || tps_faces_view(), !tps || tps_aim_target(ap) ? 1.0f : 0.0f, view_rate);
    }
    in.first_person = std::getenv("VIBE_BODY_FRONT") == nullptr && !tps && !story_sit;      // (looked at from outside by the test hook or in third person: as others see it)
    if (in.first_person && eng.player_.vault.active) in.grounded = true;      // (over an obstacle in his own view: the legs go on under him - in the air they came up into the picture)
    // (a story scene's `gaze`: his head held turned - out of the bus's window - by the animator's held look, 2026-12-11 "uniform")
    if (float gy = 0.0f, gp = 0.0f, gw = 0.0f; story_sit && eng.sys<StorySys>().story_player_look(gy, gp, gw)) {
        in.head_look_aim = false;
        in.head_look_w = gw; in.head_look_yaw = glm::radians(gy); in.head_look_pitch = glm::radians(gp);
    }
    if (pace_on) {      // (the drawn root's own velocity and the human pace: anim/pace_sync.h, above)
        in.velocity = glm::vec3(pace.drawn_vel.x, eng.player_.velocity.y, pace.drawn_vel.y);
        in.pace = true;
        in.pace_vel = glm::vec3(pace.vel.x, 0.0f, pace.vel.y);
        in.pace_acc = glm::vec3(pace.acc.x, 0.0f, pace.acc.y);
        in.pace_start_time = eng.game_.tps_pace_start; in.pace_stop_time = eng.game_.tps_pace_stop; in.pace_turn_rate = eng.game_.tps_pace_turn;
    }
    if (hooked) {
        in.velocity = (kWalk >= 0.0f ? fwd * (kWalk - kWalkBack) + right * kStrafe : glm::vec3(0.0f)) + glm::vec3(0.0f, kAir < 1e8f ? kAir : 0.0f, 0.0f);
        in.desired_velocity = glm::vec3(in.velocity.x, 0.0f, in.velocity.z);
        in.grounded = kAir > 1e8f;
        in.swimming = false;
    }
    if (walk_mode && !hooked && !story_stand) in.traversal = eng.player_.traversal.pose(eng.physics_accumulator_ * 120.0f);
    if (leaping) {
        in.action_clip = over_clip; in.action_time = leap.clip_time(); in.action_in_place = true;
        in.first_person = false;
        // the right hand on the obstacle's real edge while the body goes past it
        const float s = leap.speed * leap.t - (leap.near_d + 0.12f);
        if (leap.climbs()) {
            // (both hands on the barrier itself from when they get there; the right one lets go as the legs come past it, the left one when he is down)
            const game::ClimbTake& c = game::climb_take(leap.climb);
            const float u = leap.t - leap.lead;
            const glm::mat4 inv = glm::inverse(eng.body_model_);
            const glm::vec3 ahead(leap.dir.x, 0.0f, leap.dir.y), side(-leap.dir.y, 0.0f, leap.dir.x);
            const glm::vec3 top = leap.from + ahead * (0.5f * (leap.near_d + leap.far_d)) + glm::vec3(0.0f, leap.top - game::Player::kHalfExtents.y + 0.025f, 0.0f);
            in.hold_hands = (u > c.hand - 0.12f && u < c.leave ? 1 : 0) | (u > c.hand - 0.12f && u < c.right ? 2 : 0);
            for (int h = 0; h < 2; ++h) {
                if (!(in.hold_hands & (1 << h))) continue;
                in.hold_grip[h] = glm::vec3(inv * glm::vec4(top + side * (h ? 0.25f : -0.27f), 1.0f));
                in.hold_fingers[h] = glm::normalize(glm::vec3(h ? -0.25f : 0.25f, -0.15f, -1.0f));
                in.hold_palm[h] = glm::vec3(0.0f, -1.0f, 0.0f);
                in.hold_curl[h] = 0.45f;
            }
        } else if (s > -0.75f && s < 0.35f) {
            const glm::mat4 inv = glm::inverse(eng.body_model_);
            in.hold_hands = 2;
            in.hold_grip[1] = glm::vec3(inv * glm::vec4(game::vault_hand(leap, game::Player::kHalfExtents.y, 0.34f) + glm::vec3(0.0f, 0.02f, 0.0f), 1.0f));
            in.hold_fingers[1] = glm::normalize(glm::vec3(0.25f, -0.1f, -1.0f));
            in.hold_palm[1] = glm::vec3(0.0f, -1.0f, 0.0f);
            in.hold_curl[1] = 0.12f;
        }
        in.hold_halflife = leap.climbs() ? 0.07f : 0.045f;
    }
    if (kFire > 0.0f) eng.body_shot_seq_ = uint32_t(glfwGetTime() * double(kFire));
    if (kReload && eng.body_reload_left_ <= 0.0f && std::fmod(glfwGetTime(), 3.0) < 0.1) { ++eng.body_reload_seq_; eng.body_reload_left_ = eng.body_animator_->weapon.reload_time; }
    in.held = eng.flashlight_on_ ? anim::HeldItem::Torch : eng.holstered_ ? anim::HeldItem::None : (eng.weapon_ == 1 ? anim::HeldItem::Tablet : anim::HeldItem::Rifle);
    if (eng.flashlight_on_) {
        in.torch_pos = to_model(eng.flash_pos_);
        in.torch_fwd = dir_to_model(eng.flash_fwd_);
        in.torch_right = dir_to_model(eng.flash_right_);
    }
    if (leaping) in.held = anim::HeldItem::None;      // (his hands are the leap's: tps.cpp puts the weapon away for it, as for a climb)
    if (in.swimming && !leaping && !story_sit) {      // (the water as drawn, and an edge he gets up on: anim/swim_pose.h)
        const glm::vec2 wl = eng.sys<RestSys>().swim_surface(eye, fwd);
        body_drive::water(in, wl.x, wl.y, eye, feet);
        in.held = anim::HeldItem::None;
        if (const game::swim::Out& o = eng.player_.swim_out; o.active) {
            in.swim.climb = o.u();
            const glm::vec3 across(-o.dir.y, 0.0f, o.dir.x);
            for (int s = 0; s < 2; ++s) in.swim.edge[s] = to_model(o.edge + glm::vec3(o.dir.x, 0.0f, o.dir.y) * 0.07f + across * (s ? 0.24f : -0.24f));
            for (int s = 0; s < 2; ++s) in.swim.stand[s] = to_model(o.edge + glm::vec3(o.dir.x, 0.0f, o.dir.y) * (s ? 0.27f : 0.34f) + across * (s ? 0.10f : -0.10f)) + glm::vec3(0.0f, 0.10f, 0.0f);
        }
    }
    in.shot_seq = eng.body_shot_seq_;
    in.reload_seq = eng.body_reload_seq_;
    in.aiming = eng.body_aim_ && !leaping && !in.swimming;
    if (!in.first_person && in.traversal.move != game::Traverse::None &&
        in.traversal.move != game::Traverse::Step && eng.anim_set_.traversal[int(in.traversal.move)] >= 0) {
        in.aiming = false;
    }
    // VIBE_BODY_CARRY=1 (with VIBE_BODY_FRONT): the rifle carried low, as somebody else running with it is seen (net_anim.h)
    if (static const bool kCarry = std::getenv("VIBE_BODY_CARRY") != nullptr; kCarry) { in.carry = 1.0f; in.aiming = false; }
    {   // (VIBE_TEST_RAGDOLL: the 23 frames before it the body buckles, as a killed player's does)
        static const int kRagAt = int(env_float("VIBE_TEST_RAGDOLL", -1.0f));
        const int to_go = kRagAt - int(eng.frame_number_);
        if (kRagAt >= 0 && to_go >= 0 && to_go < 23) { in.dying = 1.0f - float(to_go) / 23.0f; in.hit_dir = dir_to_model(fwd); in.first_person = false; }
    }
    in.hit_seq = eng.body_hit_seq_;
    in.hit_dir = dir_to_model(eng.body_hit_dir_);
    in.reloading = eng.body_reload_left_ > 0.0f;
    // (2026-12-13, "scenewalk") A STORY SCENE HAS THE BODY: where it puts him, his facing and walking speed - nothing of his own
    // weapon, aim, view or crouch (engine/body_drive.h scene; the scene draws him unarmed)
    if (story_sit) body_drive::scene(in, feet, yaw, story_walk);
    // ("duffel") ... and the bag he carries in his right hand, puts down or picks up (engine/carry_bag.h; story.cpp draws it)
    if (int ph = 0; story_sit) {
        float u = 0.0f, by = 0.0f, sw = -1.0f; glm::vec3 base(0.0f); int hand = 1;
        if (eng.sys<StorySys>().story_player_carry(ph, u, base, by, &hand, &sw) && ph != game::story::Carry::Down) {
            const carry_bag::Motion m = ph == game::story::Carry::PuttingDown ? carry_bag::put_down(u) : ph == game::story::Carry::PickingUp ? carry_bag::pick_up(u) : carry_bag::Motion{};
            // (duffel3: the arm swings with the stride - the carrying hand forward as the other foot is; last frame's feet)
            const anim::Rig& brig = eng.anim_set_.runtime->rig();
            const int lf = brig[anim::Role::LeftFoot], rf = brig[anim::Role::RightFoot];
            const float lz = lf >= 0 ? eng.body_animator_->model()[size_t(lf)][3].z : 0.0f, rz = rf >= 0 ? eng.body_animator_->model()[size_t(rf)][3].z : 0.0f;
            const float fore = hand == 1 ? carry_bag::arm_fore(lz, rz) : carry_bag::arm_fore(rz, lz);
            // (duffel4: in either hand; switching, from the other hand to this one)
            if (sw >= 0.0f) carry_bag::apply_switch(in, carry_bag::side_hold(eng.anim_set_, 1 - hand), carry_bag::side_hold(eng.anim_set_, hand), sw);
            else carry_bag::apply(in, carry_bag::side_hold(eng.anim_set_, hand), to_model(base + carry_bag::kGrip), m, fore);
        }
    }
    // ... or a recording has all of him (story_player_clip): the clip in place - the scene carries him -, the bag's hand on top
    if (float ct = 0.0f; story_sit) {
        if (const int clip = eng.sys<StorySys>().story_player_clip(ct); clip >= 0) {
            in.action_clip = clip; in.action_time = ct; in.action_in_place = true;
            in.hold_lean *= 0.25f;                    // (the recording leans by itself)
        }
    }
    // ("press") ... and a tower button he presses with a finger (`act t press <button>`: engine/press_motion.h)
    if (glm::vec3 bp(0.0f), bn(0.0f); story_sit) {
        float u = 0.0f, secs = 0.0f;
        if (eng.sys<StorySys>().story_player_press(bp, bn, u, secs)) press::apply(in, to_model(bp), dir_to_model(bn), u, secs);
    }
    in.presence = talk_w;    // (standing tall in a talk: anim/posture.h upright_turns - the back straight, the chest open, the chin level)
    // (and his eyes on who he talks to: the head goes to the view's line - talk.cpp keeps that on her head - and stays
    //  there, instead of the idle's looking about, at the ground now and then: CharacterAnimator look_layer, weight 4)
    if (talk_w > 0.5f && tps) {
        in.has_look_at = true;
        in.look_at = to_model(eng.player_.eye_position() + eng.player_.forward() * 1.6f);
        in.look_weight = 4.0f; in.look_id = 4243u;
    }
    // HE SPEAKS (2026-12-10, agent "brows"; the owner: the player says his lines now and his body stood still while his
    // voice was heard): calm speaking body language while his line plays - anim/speak_body.h: a nod with each stressed
    // syllable, a slight tilt of the head for the line, and one move a line: the talking hand, low and slow (the calm
    // talk's own pace, in and out: engine/talk_calm.h), or a shift of the weight. From the talk's two numbers
    // (talk_player_speaking: is he speaking, his stress now). Every body: the soldier and the MetaHumans are posed by the
    // same animator. The soldier in kit has no face shapes, so his JAW goes with the same stress (the animator's jaw
    // joint; a MetaHuman's mouth is its face shapes' - people/talk.cpp). VIBE_NO_SPEAK_BODY=1: none of it.
    {
        static const bool kNoSpeak = std::getenv("VIBE_NO_SPEAK_BODY") != nullptr;      // VIBE_NO_SPEAK_BODY=1: the player's body does not move with his line in a talk (no nods, tilt, talking hand, soldier's jaw - as before 2026-12-10)
        static anim::speak::State speak;
        float energy = 0.0f;
        const bool speaking = !kNoSpeak && tps && eng.sys<TalkSys>().talk_player_speaking(&energy);
        const anim::speak::Out so = anim::speak::update(speak, dt, speaking, energy, talkcalm::kLineGestureAt, talkcalm::kMinGap);
        in.head_nod = so.nod; in.head_tilt = so.tilt;
        if (so.move != anim::speak::kNone && !kNoSpeak) {
            const talkcalm::GestureStyle gs = talkcalm::line_gesture(talkcalm::kTalk);
            in.gesture = so.move == anim::speak::kHand ? anim::Gesture::Talk : anim::Gesture::Shift;
            in.gesture_seq = 0x5EA0000u + so.seq;
            in.gesture_amp = 1.2f * gs.amp;      // (0.54 of the way: the hand in front of the stomach - at 0.36 it stayed under a counter's edge in the talk's shot) in.gesture_rate = gs.rate; in.gesture_blend = gs.blend;
        }
        if (speaking && eng.player_build_ < kBuildMh) in.face_jaw = std::max(in.face_jaw, 0.03f + 0.30f * energy);      // (0.33 rad at full stress: a MakeHuman talker's 0.38 x jawOpen, npc_world.cpp)
        if (static const bool kLog = std::getenv("VIBE_LOG_SPEAK_BODY") != nullptr; kLog && speaking && eng.frame_number_ % 6u == 0u)      // VIBE_LOG_SPEAK_BODY=1: while the player says a line in a talk, every 6 frames his stress, the nod and tilt (degrees), the move asked for and the animator's gesture
            log::infof("[speak] energy %.2f nod %.1f tilt %.1f deg, move %d seq %u; gesture %d (w %.2f), jaw %.2f", double(energy), double(glm::degrees(so.nod)), double(glm::degrees(so.tilt)), so.move, so.seq,
                       int(eng.body_animator_->gesture()), double(eng.body_animator_->gesture_weight()), double(eng.body_animator_->jaw()));
        if (static const char* kShots = std::getenv("VIBE_TEST_SPEAK_SHOTS"); kShots && speaking && eng.pending_screenshot_path_.empty() && eng.frame_number_ % 9u == 0u) {      // VIBE_TEST_SPEAK_SHOTS=<tag>: while the player says a line in a talk, a picture every 9 frames - build/trshot/<tag>_speak_NN.png (60 at most)
            static int shot_n = 0;
            if (shot_n < 60) { char b[200]; std::snprintf(b, sizeof(b), "build/trshot/%s_speak_%02d.png", kShots, ++shot_n); eng.pending_screenshot_path_ = b; eng.pending_shot_ui_ = true; }
        }
    }
    // VIBE_TEST_RELOAD_SHOTS=<tag> (2026-12-13, agent "magpart"; with VIBE_BODY_RELOAD=1): through the player's first reload, a picture
    // at the middle of each phase and just after each phase's end - build/trshot/<tag>_reload_NN_<phase>.png (the magazine on the
    // gun, out of it, in the hand)
    if (static const char* kRs = std::getenv("VIBE_TEST_RELOAD_SHOTS"); kRs && eng.body_animator_ && eng.body_animator_->reloading_now() && eng.pending_screenshot_path_.empty()) {
        static const float kAt[] = { 0.09f, 0.20f, 0.30f, 0.50f, 0.63f, 0.70f, 0.78f, 0.90f };
        static int next = 0;
        static const char* const kName[] = { "none", "magout", "fetch", "magin", "chamber", "done" };
        if (next < int(std::size(kAt)) && eng.body_animator_->reload_progress() >= kAt[next]) {
            char b[200];
            std::snprintf(b, sizeof(b), "build/trshot/%s_reload_%02d_%s.png", kRs, next, kName[int(eng.body_animator_->reload_phase())]);
            eng.pending_screenshot_path_ = b;
            log::infof("[reload] picture %s at %.2f: magazine on the gun %d, in the hand %d", b, double(eng.body_animator_->reload_progress()), int(eng.body_animator_->magazine_on_gun()), int(eng.body_animator_->magazine_in_hand()));
            ++next;
        }
    }
    // A respawn or a jump to another place: nothing remembered in world space survives it.
    static glm::vec3 last_feet(1e9f);
    in.teleported = glm::length(feet - last_feet) > 6.0f + 2.0f * glm::length(eng.player_.velocity) * dt;
    last_feet = feet;
    if (in.teleported) {
        eng.walk_contact_ = {};
        if (walk_mode && !hooked) in.grounded = eng.player_.on_ground;
    }
    // THE CAPSULE'S SUPPORT (2026-12-14, agent "outfit_floor"): the height the controller last had him standing on (the feet of his
    // box), kept 0.3 s through a grounded flag that drops for a few frames. The ground lookup (anim_ground_height: the terrain, the
    // paved pads and pavements, the boxes near him) has gaps where a floor is not one box - a doorway between two slabs, a lift's
    // threshold, a window - and there it gives what lies below: on floor 33 the terrain 132 m down. Under that support it is
    // not believed (support_ground below): the animator's ground, the planner's (MotionBricks' stairs probe and landing) and the
    // flight rule's drop see the floor he stands on. A real fall still falls: off the ground the support lapses after 0.3 s.
    {
        static float since = 1e9f;
        if (eng.player_.on_ground && !eng.player_swimming_) { eng.capsule_support_y_ = eng.player_.position.y - game::Player::kHalfExtents.y; since = 0.0f; }
        else since += dt;
        // (off the ground it lapses after 0.3 s, or at once when his feet sink 15 cm under it - walked off an edge, jumped down: a fall is a fall)
        if (since > 0.3f || in.teleported || eng.player_.position.y - game::Player::kHalfExtents.y < eng.capsule_support_y_ - 0.15f) eng.capsule_support_y_ = -1e30f;
        // (VIBE_LOG_HILLS=1 also: every 15th frame the support, the lookup under his feet and 1 m ahead, and what the animator gets)
        static const bool kLogHills = std::getenv("VIBE_LOG_HILLS") != nullptr;
        if (kLogHills && eng.frame_number_ % 15u == 0u) {
            const glm::vec3 f(std::sin(eng.player_.yaw), 0.0f, -std::cos(eng.player_.yaw));
            const float fy = eng.player_.position.y - game::Player::kHalfExtents.y;
            const float here = anim_ground_height(eng.player_.position.x, eng.player_.position.z, fy), ahead = anim_ground_height(eng.player_.position.x + f.x, eng.player_.position.z + f.z, fy);
            log::infof("[hills] ground: support %.2f, feet %.2f, lookup here %.2f ahead %.2f -> given %.2f / %.2f; grounded %d",
                       double(eng.capsule_support_y_), double(fy), double(here), double(ahead), double(support_ground(here, eng.capsule_support_y_)), double(support_ground(ahead, eng.capsule_support_y_)), int(eng.player_.on_ground));
        }
    }

    // Aiming brings the held gun's sight onto the crosshair: each model's sight sits elsewhere.
    // (VIBE_ADS="x,y,z": where the aimed weapon goes in the player's own view, metres from its usual place)
    // The support hand goes under THIS gun's fore-end, the bore and the sight are this gun's (measured from the model:
    // props.cpp); third person: the low ready, hip fire and recoil seen from outside - one place for every body (tps.cpp held_weapon_def).
    auto& held = eng.body_animator_->weapon;
    if (eng.weapon_ == 3) {
        held_pistol_def(held);
        held.ready_shift_fp = glm::vec3(-.05f,.112f,-.23f);
        held.ads_shift_fp = glm::vec3(-held.sight.x,-held.sight.y,-.32f);
    } else {
        // Switching away restores all hand pose and presentation overrides.
        held = anim::default_rifle();
        held_weapon_def(held, eng.weapon_ == 2 || eng.weapon_ == 4, tps);
        if (eng.weapon_ == 4) anim::fit_rook(held);
    }
    if (static const char* e = std::getenv("VIBE_ADS"); e) {
        glm::vec3 v = eng.body_animator_->weapon.ads_shift_fp;
        if (std::sscanf(e, "%f,%f,%f", &v.x, &v.y, &v.z) == 3) eng.body_animator_->weapon.ads_shift_fp = v;
    }
    // (VIBE_READY="x,y,z": where the weapon is held when NOT aiming, in the player's own view - right, up, towards the eye)
    if (static const char* e = std::getenv("VIBE_READY"); e) {
        glm::vec3 v = eng.body_animator_->weapon.ready_shift_fp;
        if (std::sscanf(e, "%f,%f,%f", &v.x, &v.y, &v.z) == 3) eng.body_animator_->weapon.ready_shift_fp = v;
    }
    // At the wheel: the body sits in the car's seat, its hands on the steering wheel (jeep.cpp).
    eng.body_seated_ = false;
    // Getting into or out of a car: the body as the plan has it (car_entry.cpp); the eye is in its head
    const bool entering = eng.sys<CarSeatsSys>().car_entry_pose(0, in, eng.body_model_);
    if (entering) eng.body_seated_ = in.seated;
    anim::CharacterAnimationInput::SeatExtras seat_more;
    // (beside another player's driver: in that seat, leaning out of the window while aiming - car_entry.cpp ride_seat_pose)
    if (glm::mat4 hip; !entering && (eng.sys<CarSeatsSys>().jeep_driver(hip, in.seat_hand_l, in.seat_hand_r, in.seat_legs, &seat_more) || eng.sys<SpeedboatsSys>().boat_seat(0, hip, in.seat_hand_l, in.seat_hand_r, in.seat_legs, &seat_more) ||
                                     (eng.jeep_ride_ >= 0 && eng.sys<CarSeatsSys>().ride_seat_pose(eng.jeep_ride_, eng.ride_lean_, eng.ride_aim_yaw_, eng.ride_aim_pitch_, hip, in.seat_hand_l, in.seat_hand_r, in.seat_legs, &seat_more)))) {
        const anim::IAnimationRuntime& art = *eng.anim_set_.runtime;
        const int hj = art.rig()[anim::Role::Hips];
        const glm::vec3 rest = hj >= 0 ? art.skeleton().rest_pos[size_t(hj)] : glm::vec3(0.0f, 0.95f, 0.0f);
        eng.body_model_ = net::player_body_frame(hip) * glm::translate(glm::mat4(1.0f), -rest);      // (the hips on the seat, the smaller body about them)
        const glm::mat4 inv = glm::inverse(eng.body_model_);
        in.take_seat(seat_more, inv);                    // (the wheel's frame, the feet's places, the backrest: this car's own)
        in.seat_hand_l = glm::vec3(inv * glm::vec4(in.seat_hand_l, 1.0f));
        in.seat_hand_r = glm::vec3(inv * glm::vec4(in.seat_hand_r, 1.0f));
        in.seated = true;
        in.first_person = false;
        in.teleported = false;
        in.dying = 0.0f;
        eng.body_seated_ = true;
    }
    if (!entering && eng.jeep_ride_ >= 0 && in.seated && !eng.jeep_driving()) {      // (leaning out: the lean's clips over the upper body - car_entry.cpp)
        static float last = 0.0f;
        eng.sys<CarSeatsSys>().ride_lean_layer(eng.jeep_ride_, eng.ride_lean_, eng.ride_lean_ >= last, in);
        last = eng.ride_lean_;
    }
    // In a bed (player/sleep.cpp): standing still with empty hands, the body laid on the mattress after the pose.
    const bool lying = !entering && !eng.body_seated_ && eng.sys<RestSys>().sleep_busy();
    if (lying) { in.velocity = in.desired_velocity = glm::vec3(0.0f); in.held = anim::HeldItem::None; in.aiming = false; in.grounded = true; in.first_person = false; }
    // ON A SEAT (state/player_seat.h, player/seat_body.h): sitting down, seated, lying, getting up - the NPC world's seated
    // paths, with or without MotionBricks (which then has the approach and the sitting down: mbricks_player::drives_seat)
    const PlayerSeat& pseat = story_sit ? story_seat : eng.sys<RestSys>().player_seat();
    static seat_body::Loop seat_loop;
    seat_body::Result seat_r;
    if (pseat.active && !entering && !eng.body_seated_ && !lying) {
        const anim::IAnimationRuntime& srt = *eng.anim_set_.runtime;
        const int shj = srt.rig()[anim::Role::Hips];
        const glm::vec3 hips_rest = shj >= 0 ? srt.skeleton().rest_pos[size_t(shj)] : glm::vec3(0.0f, 0.95f, 0.0f);
        seat_r = seat_body::apply(pseat, srt, hips_rest, seat_loop, dt, mbricks_player::drives_seat(pseat, eng.player_build_ >= kBuildMh), eng.body_model_, in);
        if (seat_r.posed) { in.held = anim::HeldItem::None; in.aiming = false; in.first_person = false; in.teleported = false; }
    }
    // DANCING in the club (levels/city/code/party_centre.cpp: E on the floor): a dance of the floor's, on the record's beat, empty hands
    if (const PlayerDance pd = eng.sys<PartySys>().party_player_dance(); pd.clip && !entering && !eng.body_seated_ && !lying && !pseat.active) {
        if (const anim::ClipId id = eng.anim_set_.runtime->find_clip(pd.clip); id >= 0) {
            in.action_clip = id; in.action_time = pd.share * eng.anim_set_.runtime->clip(id).duration; in.action_mirror = false; in.action_in_place = true;
            in.velocity = in.desired_velocity = glm::vec3(0.0f); in.held = anim::HeldItem::None; in.aiming = false; in.first_person = false; in.has_look_at = false;
        }
    }
    // BOWLING (levels/city/code/party_centre.cpp): empty hands, the ball in them, and on E the guests' own delivery, walked up to the line
    if (const PlayerBowl pb = eng.sys<PartySys>().party_player_bowl(); pb.on && !entering && !eng.body_seated_ && !lying && !pseat.active) {
        in.held = anim::HeldItem::None; in.aiming = false;
        if (!in.first_person) {
            const auto& rtm = *eng.anim_set_.runtime; const float t = pb.t + party::kThrowRelease;
            if (const anim::ClipId id = pb.throws ? rtm.find_clip(bowler_pose::kClip[0]) : anim::ClipId(-1); id >= 0) {
                in.action_clip = id; in.action_time = std::clamp(t, 0.0f, rtm.clip(id).duration); in.action_mirror = false; in.action_in_place = true;
                in.velocity = in.desired_velocity = glm::vec3(0.0f); in.has_look_at = false;
            }
            if (pb.throws || pb.t < 0.0f) {
                bowler_pose::put(in, bowler_pose::swung(bowler_pose::take(rtm, 0), pb.throws ? t : 0.0f, own_grip()), pb.throws ? 0.03f : 0.08f);
            }
        } else if (const partyplay::Hand h = partyplay::own_bowler(pb.t, true); h.weight > 0.02f) bowler_pose::put(in, bowler_pose::seen(h.grip, h.fingers, h.palm, h.weight, h.both, pb.t, own_grip()), 0.035f);
    }
    {
        // THE LIMB GUARD (people/limb_guard.cpp) on the body seen from outside - third person, at a wheel or beside the
        // driver - not on the own arms in first person (they are the view's): the car's seat, door and wheel around it
        anim::limb::World lw;
        lw.weight = in.first_person ? 0.0f : eng.limb_guard_ ? 1.0f : 0.0f;
        if (in.held != anim::HeldItem::None && !in.seated) lw.skip_arms = 3;      // (the hands on the rifle, the tablet, the torch)
        if (lw.weight > 0.0f && eng.body_seated_ && !entering) {
            lw.free_feet = true;
            glm::mat4 hip; glm::vec3 hl, hr; float legs = 0.0f;
            anim::SeatExtras more;
            const JeepState* car = eng.jeep_ride_ >= 0 ? (size_t(eng.jeep_ride_) < eng.jeep_all_.size() ? eng.jeep_all_[size_t(eng.jeep_ride_)] : nullptr) : eng.jeep_;
            const bool seat = eng.jeep_ride_ >= 0 ? eng.sys<CarSeatsSys>().jeep_passenger_seat(eng.jeep_ride_, hip, hl, hr, legs, &more) : eng.sys<CarSeatsSys>().jeep_driver(hip, hl, hr, legs, &more);
            if (car && seat) {
                const float side = glm::dot(glm::vec3(hip[3]) - glm::vec3(car->st.body[3]), glm::vec3(hip[0])) >= 0.0f ? 1.0f : -1.0f;
                limbworld::car_seat(lw, limbworld::Into{ glm::inverse(eng.body_model_) }, hip, side, &more);
            }
            if (eng.jeep_ride_ >= 0 && eng.ride_lean_ > 0.01f) lw.skip_arms = 3;      // (leaning out of the window: the arms on the gun)
        }
        if (lw.weight > 0.0f) seat_body::guard(seat_r, pseat, eng.body_model_, lw);      // (lying on a sunbed or a towel: the bed under him)
        in.body_rest = eng.people_ ? eng.people_->rest_of(eng.player_build_) : std::span<const glm::vec3>();      // (the gun is held by THIS body's arms: character_animator.cpp arms)
        if (tps && eng.tps_->chute.active)
            parachute_pose::grip(in,eng.body_model_,eng.tps_->chute,eng.tps_->eye);
        if (eng.sys<TalkSys>().talk_active() && eng.talk_->handshake && !in.hold_hands) {
            in.hold_hands=2;
            in.hold_grip[1]=glm::vec3(glm::inverse(eng.body_model_)*glm::vec4(eng.talk_->person.reach_at,1.f));
            in.hold_fingers[1]=glm::vec3(0,0,-1);
            in.hold_palm[1]=glm::vec3(-1,0,0);
            in.hold_curl[1]=.5f;
            in.hold_halflife=.16f;
        }
        if (arrested) eng.sys<ArrestSys>().player_pose(in, eng.body_model_);
        in.stow = !arrested && (eng.weapon_lowered_ || eng.sys<TalkSys>().talk_active());      // (the weapon down at the side: vk_engine.h set_weapon_lowered; in a talk by itself)
        // THE AIRBORNE LOG (2026-12-13, "falls": "sometimes when we walk our character makes a fall movement"): one line when
        // the body takes a flight (anim/airborne.h is_flight: a jump's or a fall's pose) and one when it is down again - the
        // trigger, the last 16 frames' grounded flags, the drop to the ground, where, the clip and MotionBricks' state. Always on.
        // (body_animator_'s state is the last frame's: it is posed below)
        const anim::AnimDebug& air_dbg = eng.body_animator_->debug();
        const bool in_flight = air_dbg.air_phase != anim::AirPhase::Ground && air_dbg.air_phase != anim::AirPhase::Land;
        {
            static uint32_t grounded_bits = ~0u;
            static bool was_flight = false;
            static double flight_t0 = 0.0;
            grounded_bits = (grounded_bits << 1) | (in.grounded ? 1u : 0u);
            if (in_flight != was_flight) {
                char hist[17];
                for (int b = 0; b < 16; ++b) hist[b] = ((grounded_bits >> (15 - b)) & 1u) ? 'g' : '-';
                hist[16] = 0;
                const float drop = feet.y - anim_ground_height(feet.x, feet.z, feet.y);
                const char* clip = air_dbg.clip >= 0 ? eng.anim_set_.runtime->clip(air_dbg.clip).name.c_str() : "-";
                const mbricks_player::PolicyNow mb = mbricks_player::policy_now();
                if (in_flight) {
                    flight_t0 = glfwGetTime();
                    log::infof("[body] airborne: %s - grounded %s (newest last), drop %.2f m, vy %.2f m/s, at (%.1f, %.1f, %.1f), clip %s, mbricks state %d model %d",
                               eng.player_.velocity.y > 1.0f ? "a jump" : drop > 0.6f ? "a drop" : "off the ground long", hist, double(drop), double(eng.player_.velocity.y),
                               double(feet.x), double(feet.y), double(feet.z), clip, mb.state, int(mb.model));
                } else {
                    log::infof("[body] landed after %.2f s: impact %.1f m/s, %s - grounded %s, at (%.1f, %.1f, %.1f), clip %s, mbricks state %d model %d",
                               glfwGetTime() - flight_t0, double(air_dbg.impact), air_dbg.air_phase == anim::AirPhase::Land ? "the landing plays" : "straight on",
                               hist, double(feet.x), double(feet.y), double(feet.z), clip, mb.state, int(mb.model));
                }
            }
            was_flight = in_flight;
        }
        // MOTIONBRICKS (player/mbricks_player.h): the player's MetaHuman body on foot gets the model's pose under every
        // layer (motion matching keeps running under it and has the body whenever the model has nothing ready)
        {
            mbricks_player::Want mw;
            mw.body_ok = eng.player_build_ >= kBuildMh;
            mw.mode = eng.game_.player_mbricks;      // (settings player_mbricks: anim/mbricks_policy.h)
            mw.on_foot = in.grounded && !in.swimming && !in.seated && in.action_clip < 0 && !entering && !lying && in.dying <= 0.0f && !eng.fly_mode_ && !hooked;
            if (pseat.active) { mw.seat.active = true; mw.seat.kind = pseat.kind; mw.seat.pos = pseat.seat_pos; mw.seat.yaw = pseat.seat_yaw; mw.seat.leaving = pseat.leaving; }
            else if (!mbricks_player::test_seat(mw.seat, feet, yaw, eng.frame_number_)) mw.seat = {};      // (the VIBE_TEST_MBRICKS script's own seat)
            // in the air (a jump, a fall): where and how fast it will land (the ground there, by the controller's gravity)
            // (2026-12-13, "falls") only in a flight - the animator's (anim/airborne.h is_flight), not every frame the capsule is
            // off the ground: a step off a 50 cm edge asked for the landing of a 2 m fall, a deep knee bend held for a second
            if (!in.grounded && in_flight && eng.player_.traversal.allow_landing_plan() &&
                !in.swimming && !eng.player_.vault.active && !in.seated && !entering && !eng.fly_mode_ && !hooked) {
                const float g = std::max(1.0f, eng.game_.gravity), vy = eng.player_.velocity.y;
                float tc = anim::time_to_contact(feet.y - anim_ground_height(feet.x, feet.z, feet.y), vy, g);
                if (tc < 5.0f) {
                    glm::vec3 at = feet + glm::vec3(eng.player_.velocity.x, 0.0f, eng.player_.velocity.z) * tc;
                    const float ga = anim_ground_height(at.x, at.z, feet.y);
                    tc = anim::time_to_contact(feet.y - ga, vy, g);          // (once more, with the ground where it lands)
                    if (tc < 5.0f) {
                        at = feet + glm::vec3(eng.player_.velocity.x, 0.0f, eng.player_.velocity.z) * tc;
                        at.y = ga;
                        mw.air = anim::mbricks::Air{ true, tc, at, glm::vec3(eng.player_.velocity.x, vy - g * tc, eng.player_.velocity.z) };
                    }
                }
            }
            // the ground under a target (stairs, slopes): what a foot there stands on, up to reach_up over the feet
            struct GroundAt { const VulkanEngine* e; float feet_y; float floor; float support; };
            static GroundAt ga_user;
            // (2026-12-14, the owner: "when walking outside the elevator, he is inside the ground" - a story scene's floors are not in the
            //  ground probe: on floor 33 it gave the terrain 132 m below his feet (198.22 / 65.55), and the planner took that for a drop.
            //  The scene's floor is under his feet, as for the pose below: job.floor)
            ga_user = GroundAt{ &eng, feet.y, story_sit ? feet.y - 0.05f : -1e30f, story_sit ? -1e30f : eng.capsule_support_y_ };      // ("outfit_floor": in free play, the capsule's support)
            mw.ground = [](void* u, float x, float z, float reach_up) {
                const GroundAt* p = static_cast<const GroundAt*>(u);
                return support_ground(std::max(p->e->sys<BodySys>().anim_ground_height(x, z, p->feet_y + reach_up - 0.6f), p->floor), p->support);      // (it takes a box up to 0.6 m over feet_y as a floor)
            };
            mw.ground_user = &ga_user;
            eng.sys<StairStepsSys>().feet(in, mw.on_foot && !eng.player_.vault.active && !story_sit && talk_w < .01f);
            in.base_override = mbricks_player::tick(eng.anim_set_, in, *eng.body_animator_, eng.body_model_, mw, eng.frame_number_);
        }
        body_drive::tune_frame(*eng.body_animator_, in.aiming);      // (anim/player_tuning.h: a brisk walk asked for as the captured walk)
        PoseJob job{ eng.body_animator_.get(), &in, S };
        if (story_sit) job.floor = feet.y - 0.05f;      // ("scenewalk": his floor is the scene's, under his feet)
        else job.support = eng.capsule_support_y_;      // ("outfit_floor": free play - the floor his capsule stands on)
        pose_update_all(&job, 1);
        // (SWAY - people/sway_people.cpp: the player's own loose cloth and long hair, on a MetaHuman body that has any)
        SwayCtx sway_c;
        if (eng.sys<LimbsSys>().sway_ctx(0xFFFFFFF0u, eng.player_build_, 0, 0, eng.body_model_, in.dt, true, sway_c)) eng.sway_pending_ = &sway_c;
        t_own_view = in.first_person && !in.seated;
        t_player_body = true;
        pose_finish(*eng.body_animator_, in, &eng.body_palette_, nullptr, eng.player_build_, &lw);
        if (npc_walk_trace::bodies() && !in.seated) {
            static double clock = 0.0; clock += double(dt);
            npc_walk_trace::bones("player", "-", in.aiming ? 1 : 0, 0, eng.body_model_, *eng.body_animator_, clock);
        }
        if (in.swimming) eng.sys<RestSys>().swim_stroke(*eng.body_animator_, eng.body_model_, eng.player_.velocity, true);
        mbricks_player::after_pose(eng.anim_set_, *eng.body_animator_, eng.body_model_, in.desired_velocity, eng.frame_number_);      // (VIBE_LOG_MBRICKS_HIPS)
        if (walk_course::on()) {      // (VIBE_TEST_COURSE)
            const anim::Rig& rg = eng.anim_set_.runtime->rig();
            auto w = [&](anim::Role r) { const int j = rg[r]; return j >= 0 ? glm::vec3(eng.body_model_ * eng.body_animator_->model()[size_t(j)][3]) : glm::vec3(0.0f); };
            const anim::AnimDebug& ad = eng.body_animator_->debug();
            const mbricks_player::PolicyNow mb = mbricks_player::policy_now();
            walk_course::after(eng.player_, walk_course::Drawn{ w(anim::Role::Hips), { w(anim::Role::LeftFoot), w(anim::Role::RightFoot) }, { w(anim::Role::LeftHand), w(anim::Role::RightHand) },
                                                            { w(anim::Role::LeftUpLeg), w(anim::Role::RightUpLeg) }, { w(anim::Role::LeftLeg), w(anim::Role::RightLeg) }, { w(anim::Role::LeftToe), w(anim::Role::RightToe) }, w(anim::Role::Neck),
                                                            in.swimming ? ad.mode : ad.clip >= 0 ? eng.anim_set_.runtime->clip(ad.clip).name.c_str() : "-", mb.state, mb.model, eng.sys<WaterSys>().water_surface_drawn(eng.player_.position.x, eng.player_.position.z) });
        }
        if (static const bool kLogSceneWalk = std::getenv("VIBE_LOG_SCENE_WALK") != nullptr; kLogSceneWalk && story_sit && eng.frame_number_ % 5u == 0u) {      // VIBE_LOG_SCENE_WALK=1: while a story scene has the player's body (seated, standing, walking), every 5 frames its trunk's lean to the side (the animator's pose and the drawn joints), the clip, MotionBricks, the ground under the feet
            const anim::Rig& rg = eng.anim_set_.runtime->rig();
            const int hj = rg[anim::Role::Hips], nj = rg[anim::Role::Neck];
            auto lean_of = [](glm::vec3 h, glm::vec3 n) { const glm::vec3 d = n - h; return glm::degrees(std::atan2(d.x, d.y)); };
            const auto am = eng.body_animator_->model();
            const float lean_anim = (hj >= 0 && nj >= 0) ? lean_of(glm::vec3(am[size_t(hj)][3]), glm::vec3(am[size_t(nj)][3])) : 0.0f;
            const float lean_drawn = (hj >= 0 && nj >= 0 && size_t(nj) < eng.body_P_.size()) ? lean_of(eng.body_P_[size_t(hj)], eng.body_P_[size_t(nj)]) : 0.0f;
            const anim::AnimDebug& d = eng.body_animator_->debug();
            const mbricks_player::PolicyNow mb = mbricks_player::policy_now();
            // (the whole figure: the feet's middle to the head, to the side; the hips over the feet; the chest's and hips' yaw against the frame)
            const int lf = rg[anim::Role::LeftFoot], rf = rg[anim::Role::RightFoot], hd = rg[anim::Role::Head], s2 = rg[anim::Role::Spine2];
            float fig = 0.0f, hips_x = 0.0f, chest_yaw = 0.0f, hips_yaw = 0.0f;
            if (lf >= 0 && rf >= 0 && hd >= 0 && hj >= 0) {
                const glm::vec3 fm = 0.5f * (glm::vec3(am[size_t(lf)][3]) + glm::vec3(am[size_t(rf)][3]));
                fig = lean_of(fm, glm::vec3(am[size_t(hd)][3]));
                hips_x = am[size_t(hj)][3].x - fm.x;
                auto yaw_of = [&](int j) { const glm::vec3 f = glm::mat3(am[size_t(j)]) * glm::vec3(0.0f, 0.0f, -1.0f); return glm::degrees(std::atan2(f.x, -f.z)); };
                hips_yaw = yaw_of(hj);
                if (s2 >= 0) chest_yaw = yaw_of(s2);
            }
            log::infof("[scenewalk] stand %d vel %.2f facing %.1f deg: lean anim %.1f drawn %.1f, figure %.1f deg, hips over the feet %.3f m, yaw hips %.1f chest %.1f deg, clip %s, mode %s, mbricks state %d model %d, feet y %.2f ground %.2f, build %d",
                       int(story_stand), double(glm::length(story_walk)), double(glm::degrees(yaw)), double(lean_anim), double(lean_drawn),
                       double(fig), double(hips_x), double(hips_yaw), double(chest_yaw),
                       d.clip >= 0 ? eng.anim_set_.runtime->clip(d.clip).name.c_str() : "-", d.mode, mb.state, int(mb.model), double(feet.y),
                       double(anim_ground_height(feet.x, feet.z, feet.y)), eng.player_build_);
            // ("lean") ... and each foot: held or not, how far it is held from the pose's own foot, its target (model x / z, m) and
            // where the drawn foot is; the legs' warp; how far the body REALLY moved since the last line against the velocity told
            static glm::vec3 last_feet_w(0.0f);
            const glm::vec3 moved = feet - last_feet_w;
            last_feet_w = feet;
            const glm::vec3 fl = lf >= 0 ? glm::vec3(am[size_t(lf)][3]) : glm::vec3(0.0f), fr = rf >= 0 ? glm::vec3(am[size_t(rf)][3]) : glm::vec3(0.0f);
            log::infof("[scenewalk]   feet L lock %d lag %.3f target (%.2f %.2f) at (%.2f %.2f) | R lock %d lag %.3f target (%.2f %.2f) at (%.2f %.2f) | warp %.2f stride %.2f rate %.2f | moved (%.2f %.2f) told (%.2f %.2f) per 5 frames, teleported %d",
                       int(d.locked[0]), double(d.lock_lag[0]), double(d.foot_target[0].x), double(d.foot_target[0].z), double(fl.x), double(fl.z),
                       int(d.locked[1]), double(d.lock_lag[1]), double(d.foot_target[1].x), double(d.foot_target[1].z), double(fr.x), double(fr.z),
                       double(d.warp), double(d.stride), double(d.rate), double(moved.x), double(moved.z), double(in.velocity.x * 5.0f * in.dt), double(in.velocity.z * 5.0f * in.dt), int(in.teleported));
            // ("liftfeet") ... and the heights, world y: the scene's feet, the drawn root (body_model_), each drawn ankle and toe, the
            // lookup under the feet, the support; the animator's own root height (in.position, the model's units x S)
            {
                const int lt = rg[anim::Role::LeftToe], rt = rg[anim::Role::RightToe];
                auto wy = [&](int j) { return j >= 0 && size_t(j) < am.size() ? (eng.body_model_ * am[size_t(j)])[3].y : -1.0f; };
                log::infof("[scenewalk]   heights: feet %.3f, root %.3f, ankles %.3f %.3f, toes %.3f %.3f, lookup %.3f, support %.3f, anim root %.3f (x S %.3f)",
                           double(feet.y), double(eng.body_model_[3].y), double(wy(lf)), double(wy(rf)), double(wy(lt)), double(wy(rt)),
                           double(anim_ground_height(feet.x, feet.z, feet.y)), double(eng.capsule_support_y_), double(in.position.y), double(S));
            }
        }
        t_player_body = false;
        t_own_view = false;
        eng.sway_pending_ = nullptr;
    }
    if (seat_r.posed) {      // (the seated eye follows the posed head: seat.cpp - first person draws the body then)
        const anim::IAnimationRuntime& srt = *eng.anim_set_.runtime;
        const int le = srt.skeleton().find("LeftEye"), re = srt.skeleton().find("RightEye"), hd = srt.rig()[anim::Role::Head];
        const auto m = eng.body_animator_->model();
        const glm::vec3 pm = le >= 0 && re >= 0 ? 0.5f * (glm::vec3(m[size_t(le)][3]) + glm::vec3(m[size_t(re)][3])) : hd >= 0 ? glm::vec3(m[size_t(hd)][3]) + glm::vec3(0.0f, 0.08f, -0.08f) : glm::vec3(0.0f, 1.6f, 0.0f);
        eng.sys<RestSys>().seat_pose_eye(glm::vec3(eng.body_model_ * glm::vec4(pm, 1.0f)));
    }
    if (entering) eng.sys<CarSeatsSys>().car_entry_after_pose(*eng.body_animator_, eng.body_model_);
    if (lying) eng.sys<RestSys>().sleep_body(eng.body_model_);
    // (the animator's are in the model's units: in metres for the smaller body)
    eng.body_weapon_offset_ = net::held_offset_scaled(eng.body_animator_->weapon_offset());
    // The first-person camera bob from the feet's plants (CharacterAnimator::fp_camera_bob; world_render.cpp)
    // (nor in an aircraft, 2026-12-23: the walker under its cameras "ran" at the aircraft's speed, and every view from it - the
    //  outside ones, the paused menu's too - shook by his steps, up to 2.4 cm)
    if (in.first_person && !in.seated && !entering && !in.swimming && !eng.sys<PilotSys>().pilot_flying()) {
        const glm::vec4 b = eng.body_animator_->fp_camera_bob();
        eng.body_cam_bob_ = glm::vec4(glm::vec3(b) * S, b.w);
    }

    eng.body_fire_offset_ = net::held_offset_scaled(eng.body_animator_->weapon_fire_offset());
    tps_after_pose(eye, yaw + tps_aim_yaw, pitch);        // (third person: the body is drawn whole, as another player's; its view frame turned with the aim - tps.cpp)
    animlab_after_pose();                                // (the animation lab's gait numbers: player/animlab.cpp)
    if (static const bool kLogGrip = std::getenv("VIBE_LOG_GRIP") != nullptr; kLogGrip && eng.frame_number_ % 250 == 0) grip_log();      // VIBE_LOG_GRIP=1: the held hands' fingers (as the animator made them and as drawn) and the held weapon's bore against the crosshair's point, every 250 frames
    if (static const bool kLogWheel = std::getenv("VIBE_LOG_GRIP") != nullptr; kLogWheel && in.seated && in.seat_wheel && eng.frame_number_ % 50 == 0) {
        // (at a wheel: each wrist and the middle finger's joints, as the animator has them and as drawn, from the point of the rim it holds:
        //  out from the hub, along the rim, toward the driver; and how straight the arm is)
        const glm::vec3 ax = glm::normalize(in.seat_axis);
        for (int s = 0; s < 2; ++s) {
            const std::string S = s ? "Right" : "Left";
            const glm::vec3 P = s ? in.seat_hand_r : in.seat_hand_l; glm::vec3 er = P - in.seat_hub; er = glm::normalize(er - ax * glm::dot(er, ax));
            const glm::vec3 up = glm::cross(ax, er);
            auto rel = [&](const std::vector<glm::vec3>& J, const char* b) { const int i = body_bone((S + b).c_str()); const glm::vec3 d = i >= 0 && size_t(i) < J.size() ? J[size_t(i)] - P : glm::vec3(0.0f); return 100.0f * glm::vec3(glm::dot(d, er), glm::dot(d, up), glm::dot(d, ax)); };
            auto len = [&](const std::vector<glm::vec3>& J, const char* a, const char* b) { return glm::length(J[size_t(body_bone((S + a).c_str()))] - J[size_t(body_bone((S + b).c_str()))]); };
            for (int k = 0; k < 2; ++k) {
                const auto& J = k ? eng.body_Pb_ : eng.body_P_; if (J.size() < eng.body_bones_.size()) continue;
                const glm::vec3 w = rel(J, "Hand"), a = rel(J, "HandMiddle1"), b = rel(J, "HandMiddle2"), c = rel(J, "HandMiddle3");
                log::infof("[grip] %s hand %s (cm out, along, back): wrist %.1f %.1f %.1f, middle finger %.1f %.1f %.1f / %.1f %.1f %.1f / %.1f %.1f %.1f; arm %.3f of %.3f m", S.c_str(), k ? "drawn" : "posed",
                           double(w.x), double(w.y), double(w.z), double(a.x), double(a.y), double(a.z), double(b.x), double(b.y), double(b.z), double(c.x), double(c.y), double(c.z),
                           double(len(J, "Arm", "Hand")), double(len(J, "Arm", "ForeArm") + len(J, "ForeArm", "Hand")));
            }
        }
    }

    // Test hooks: VIBE_BODY_FRONT=<m> stands the body that far in front of the camera (turned
    // by VIBE_BODY_TURN degrees) to look at the pose from outside; VIBE_BODY_REST=1 shows the
    // rest pose; VIBE_BODY_DEBUG=1 logs what the animator is doing once a second.
    static const float kFront = env_float("VIBE_BODY_FRONT", 0.0f), kTurn = glm::radians(env_float("VIBE_BODY_TURN", 180.0f));
    static const bool kRest = std::getenv("VIBE_BODY_REST") != nullptr, kDebug = std::getenv("VIBE_BODY_DEBUG") != nullptr;
    eng.body_front_ = kFront > 0.0f;
    if (kFront > 0.0f) {
        const glm::mat4 T = glm::translate(glm::mat4(1.0f), glm::vec3(eye.x, eye.y - eye_h, eye.z) + fwd * kFront);
        eng.body_model_ = T * glm::rotate(glm::mat4(1.0f), kTurn - yaw, glm::vec3(0, 1, 0));
    }
    if (kRest) {
        for (size_t i = 0; i < eng.body_bones_.size(); ++i) { eng.body_R_[i] = glm::mat3(1.0f); eng.body_P_[i] = eng.body_bones_[i].head; }
        eng.body_palette_ = body_push_pose(nullptr, eng.player_build_);
    }
    // VIBE_BODY_CLIP="<clip>,<clip>,..." (with VIBE_BODY_FRONT): picture strips of action clips as cooked - each clip sampled straight
    // (no blending, no feet fitted, no life layers) at VIBE_BODY_CLIP_POSES=<n> (6) even moments from its first frame to its last, each
    // held VIBE_BODY_CLIP_HOLD=<frames> (30) from frame VIBE_BODY_CLIP_FROM=<frame> (0); the clip's travel over the ground is taken
    // out (it stays on the spot, turned as the clip turns). With VIBE_SHOT_SEQ=<hold>,<clips*poses-1> and from = the --screenshot
    // frame - hold * (clips*poses-1), picture _s<k> (and the last, the --screenshot one) shows pose k (tools/anim/strips.sh).
    if (static const char* kClips = std::getenv("VIBE_BODY_CLIP"); kClips && kFront > 0.0f) {      // VIBE_BODY_CLIP="<clip>,...": the body in front shows each action clip as cooked, POSES moments each (picture strips)
        static const int kPoses = std::max(2, int(env_float("VIBE_BODY_CLIP_POSES", 6.0f)));      // VIBE_BODY_CLIP_POSES=<n>: moments shown per clip (6)
        static const int kHold = std::max(1, int(env_float("VIBE_BODY_CLIP_HOLD", 30.0f))), kFrom = int(env_float("VIBE_BODY_CLIP_FROM", 0.0f));      // VIBE_BODY_CLIP_HOLD=<frames> each moment is held (30), VIBE_BODY_CLIP_FROM=<frame> the first begins
        static std::vector<anim::ClipId> ids;
        static std::unique_ptr<anim::EvalContext> ctx;
        static int shown = -1;
        const anim::IAnimationRuntime& art = *eng.anim_set_.runtime;
        if (!ctx) {
            ctx = art.create_context(1);
            for (const char* q = kClips; q && *q;) {
                const char* e = std::strchr(q, ',');
                const std::string n(q, e ? size_t(e - q) : std::strlen(q));
                const anim::ClipId id = art.find_clip(n);
                if (id < 0) log::warnf("[body] VIBE_BODY_CLIP: no clip '%s'", n.c_str());
                else ids.push_back(id);
                q = e ? e + 1 : nullptr;
            }
        }
        if (!ids.empty()) {
            const int k = std::clamp((int(eng.frame_number_) - kFrom + kHold / 2) / kHold, 0, int(ids.size()) * kPoses - 1);
            const anim::ClipId id = ids[size_t(k / kPoses)];
            const float t = art.clip(id).duration * float(k % kPoses) / float(kPoses - 1);
            const size_t nj = size_t(art.skeleton().size());
            std::vector<anim::Transform> local(nj);
            std::vector<glm::mat4> model(nj);
            art.sample(*ctx, 0, id, t, local);
            local[0].t.x = local[0].t.z = 0.0f;
            art.local_to_model(*ctx, local, model);
            for (size_t i = 0; i < std::min(nj, eng.body_bones_.size()); ++i) { eng.body_R_[i] = glm::mat3(model[i]); eng.body_P_[i] = glm::vec3(model[i][3]); }
            // (as the game shows it: the feet fitted - engine/build_fit.h, the hands free, no grip here - and the limb guard on, nothing around)
            static const BuildFitIn kFeet{};
            static const anim::limb::World kNothing{};
            t_build_fit = &kFeet;
            eng.limb_guard_pending_ = std::getenv("VIBE_NO_LIMB_GUARD") ? nullptr : &kNothing;
            eng.body_palette_ = body_push_pose(nullptr, eng.player_build_);
            eng.limb_guard_pending_ = nullptr;
            t_build_fit = nullptr;
            eng.body_model_[3].y = anim_ground_height(eng.body_model_[3].x, eng.body_model_[3].z, eng.body_model_[3].y);      // (on the ground where it stands, not at the camera's feet)
            if (k != shown) { shown = k; log::infof("[body] clip strip: %s pose %d/%d at %.2f s (frame %llu)", art.clip(id).name.c_str(), k % kPoses + 1, kPoses, t, (unsigned long long)eng.frame_number_); }
        }
    }
    if (kDebug && eng.frame_number_ % 60 == 0) {
        const anim::AnimDebug& d = eng.body_animator_->debug();
        log::infof("[body] %s clip %s t %.2f%s  speed %.2f (anim %.2f) rate %.2f stride %.2f warp %.2f  air %s ttc %.2f  contact %d%d lock %d%d  "
                   "cost %.2f (cur %.2f)%s  searches %u switches %u  invalid %u  %.3f ms (search %.3f)",
                   d.mode, d.clip >= 0 ? eng.anim_set_.runtime->clip(d.clip).name.c_str() : "-", d.clip_time, d.mirrored ? " mirrored" : "",
                   d.speed, d.anim_speed, d.rate, d.stride, d.warp, anim::air_phase_name(d.air_phase), std::min(d.time_to_contact, 99.0f),
                   int(d.contact[0]), int(d.contact[1]), int(d.locked[0]), int(d.locked[1]), d.match.cost, d.current_cost,
                   d.fallback ? " fallback" : "", d.searches, d.switches, d.invalid_poses, d.update_ms, d.search_ms);
    }
    {
        static uint32_t reported = 0;
        const uint32_t bad = eng.body_animator_->debug().invalid_poses;
        if (bad != reported) { log::warnf("[body] the animator produced %u pose(s) that were not finite; the last good pose was shown", bad); reported = bad; }
    }
    // Test hook: VIBE_TEST_RAGDOLL=<frame>: at that frame the body as posed here is shot (from
    // the camera, at chest height unless VIBE_TEST_RAGDOLL_Y=<m above the feet>) and falls.
    {
        static const int kRag = int(env_float("VIBE_TEST_RAGDOLL", -1.0f));
        if (kRag >= 0 && int(eng.frame_number_) == kRag) {
            glm::mat4 bm = eng.body_model_;
            bm[3].y = eng.sys<CarGroundSys>().people_ground(bm[3].x, bm[3].z);          // (standing on the ground there: what feet stand on - a car park's or a pad's paving too, not the terrain under it; 2026-12-09: on the beach car park the body began 0.46 m into the paving and lay with its legs in it)
            const glm::vec3 base = glm::vec3(bm[3]);
            const glm::vec3 hp = base + glm::vec3(0.0f, env_float("VIBE_TEST_RAGDOLL_Y", 1.25f), 0.0f);
            const glm::mat4 vi = bm * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, eye_h, -back) / S) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f / S));
            // VIBE_TEST_RAGDOLL_N=<n> (at most 6): that many bodies in a row across the view, 2.6 m apart (a fallen body must not land on its neighbour), each shot from another side (60 degrees on) - how a body falls must not hang on one lucky direction
            const int rn = std::clamp(int(env_float("VIBE_TEST_RAGDOLL_N", 1.0f)), 1, 6);
            const glm::vec3 shot = glm::normalize(hp - eye), across = glm::normalize(glm::cross(glm::vec3(shot.x, 0.0f, shot.z), glm::vec3(0.0f, 1.0f, 0.0f)));
            for (int k = 0; k < rn; ++k) {
                const glm::vec3 off = across * (2.6f * (float(k) - 0.5f * float(rn - 1)));
                glm::mat4 bk = bm, vk = vi;
                bk[3] += glm::vec4(off, 0.0f); vk[3] += glm::vec4(off, 0.0f);
                bk[3].y = eng.sys<CarGroundSys>().people_ground(bk[3].x, bk[3].z); vk[3].y += bk[3].y - bm[3].y;
                const glm::vec3 dk = glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(60.0f * float(k)), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec4(shot, 0.0f));
                eng.sys<InjurySys>().corpse_spawn(bk, vk, in.velocity, hp + off, dk, env_float("VIBE_TEST_RAGDOLL_POWER", 1.0f));
            }
        }
    }
    eng.body_drawn_ = eng.body_palette_ >= 0 && !(lying && !tps);      // (in a bed, first person: the eye is in the head - nothing of the body is drawn)
    // VIBE_SHOT_NO_BODY=1 (with VIBE_SHOT_NO_HUD): clean pictures taken on foot - the player's own
    // arms and weapon are not drawn, nor their shadow (tools/splash/pictures.sh). At a car's wheel
    // the driver stays: there the hands belong to the picture.
    if (static const bool kNoBody = std::getenv("VIBE_SHOT_NO_BODY") != nullptr; kNoBody && !eng.body_seated_) eng.body_drawn_ = false;
    if (!tps && eng.sys<StrongboxSys>().strongbox_look() > .12f) eng.body_drawn_ = false;      // (first person, the camera over the metal box: his body has no head to be seen from there)
    if (eng.sys<StorySys>().story_active()) {           // (a story scene: the player is carried with its camera, unseen - levels/city/code/story.cpp; seated in it, he is drawn there)
        eng.body_drawn_ = false;
        if (story_sit && eng.body_palette_ >= 0) eng.sys<StorySys>().story_body_after_pose(yaw);
    }
}

// What the animation is doing, drawn over the game: the chosen clip and frame, the match's cost
// by feature group, the predicted path, foot contacts and locks, IK targets, phases and timings
// for the local player; levels of detail and cost for everybody. (VIBE_ANIM_DEBUG=1, or the menu.)
void BodySys::anim_debug_overlay() {
    if (!eng.anim_debug_ || !eng.body_animator_) return;
    const anim::AnimDebug& d = eng.body_animator_->debug();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    char line[256];
    float y = disp.y * 0.30f;
    auto text = [&](ImU32 col) {
        dl->AddText(ImVec2(19.0f, y + 1.0f), IM_COL32(0, 0, 0, 220), line);
        dl->AddText(ImVec2(18.0f, y), col, line);
        y += ImGui::GetTextLineHeight() + 2.0f;
    };
    const ImU32 white = IM_COL32(235, 235, 235, 255), dim = IM_COL32(170, 200, 255, 255), warn = IM_COL32(255, 170, 90, 255);
    std::snprintf(line, sizeof(line), "ANIM  %s  |  %s  t %.2f s%s", d.mode, d.clip >= 0 ? eng.anim_set_.runtime->clip(d.clip).name.c_str() : "-",
                  d.clip_time, d.mirrored ? "  (mirrored)" : "");
    text(white);
    std::snprintf(line, sizeof(line), "speed %.2f m/s  root velocity of the clip %.2f  ->  rate x%.2f  stride x%.2f  leg turn %.0f deg  lean %.1f / %.1f deg",
                  d.speed, d.anim_speed, d.rate, d.stride, glm::degrees(d.warp), glm::degrees(d.lean_roll), glm::degrees(d.lean_pitch));
    text(dim);
    std::snprintf(line, sizeof(line), "match cost %.2f (staying: %.2f)%s   feet %.2f  foot vel %.2f  hips %.2f  path %.2f  facing %.2f",
                  d.match.cost, d.current_cost, d.fallback ? "  FALLBACK: path only" : "", d.match.group_cost[0], d.match.group_cost[1],
                  d.match.group_cost[2], d.match.group_cost[3], d.match.group_cost[4]);
    text(d.fallback ? warn : dim);
    std::snprintf(line, sizeof(line), "searches %u  switches %u  inertial offset %.2f   air: %s  contact in %.2f s  impact %.1f m/s  flights %u",
                  d.searches, d.switches, d.inertial_energy, anim::air_phase_name(d.air_phase), std::min(d.time_to_contact, 99.0f), d.impact, d.flights);
    text(dim);
    std::snprintf(line, sizeof(line), "feet: contact L%d R%d  locked L%d R%d  pelvis %.3f m   weapon: recoil %.2f  reload %.2f  equip %.2f",
                  int(d.contact[0]), int(d.contact[1]), int(d.locked[0]), int(d.locked[1]), d.pelvis_offset, d.recoil, d.reload, d.equip);
    text(dim);
    std::snprintf(line, sizeof(line), "this frame: animation %.3f ms (local %.3f, search %.3f)  skinning %.3f ms   characters by level 0/1/2/3: %d / %d / %d / %d",
                  eng.anim_ms_, d.update_ms, d.search_ms, eng.skin_ms_, eng.anim_lod_count_[0], eng.anim_lod_count_[1], eng.anim_lod_count_[2], eng.anim_lod_count_[3]);
    text(white);
    if (d.invalid_poses) { std::snprintf(line, sizeof(line), "INVALID POSES: %u", d.invalid_poses); text(warn); }
    if (eng.net_) {
        const net::Session::Stats& ns = eng.net_->stats();
        std::snprintf(line, sizeof(line), "net: sent %.1f kB  received %.1f kB  duplicate events dropped %u  states dropped %u",
                      double(ns.tx_bytes) / 1024.0, double(ns.rx_bytes) / 1024.0, ns.duplicate_events, ns.dropped_states);
        text(dim);
    }

    // In the world: the predicted path, foot targets (green = planted and held), hand targets, the muzzle line.
    const glm::mat4 vp = eng.current_frame_view_.vp;
    auto project = [&](glm::vec3 w, ImVec2& out) {
        const glm::vec4 c = vp * glm::vec4(w, 1.0f);
        if (c.w < 0.05f) return false;
        out = ImVec2((c.x / c.w * 0.5f + 0.5f) * disp.x, (c.y / c.w * 0.5f + 0.5f) * disp.y);
        return true;
    };
    auto model_pt = [&](glm::vec3 m) { return glm::vec3(eng.body_model_ * glm::vec4(m, 1.0f)); };
    ImVec2 a, b;
    glm::vec3 prev(0.0f, 0.02f, 0.0f);
    for (int h = 0; h < anim::MotionSchema::kHorizons; ++h) {
        const glm::vec3 p(d.traj.pos[h].x, 0.02f, d.traj.pos[h].y);
        if (project(model_pt(prev), a) && project(model_pt(p), b)) {
            dl->AddLine(a, b, IM_COL32(90, 200, 255, 255), 2.0f);
            dl->AddCircleFilled(b, 4.0f, IM_COL32(90, 200, 255, 255));
            ImVec2 e;
            if (project(model_pt(p + glm::vec3(d.traj.dir[h].x, 0.0f, d.traj.dir[h].y) * 0.25f), e)) dl->AddLine(b, e, IM_COL32(255, 230, 90, 255), 1.5f);
        }
        prev = p;
    }
    for (int s = 0; s < 2; ++s) {
        if (project(model_pt(d.foot_target[s]), a))
            dl->AddCircle(a, 7.0f, d.locked[s] ? IM_COL32(80, 255, 120, 255) : (d.contact[s] ? IM_COL32(255, 220, 80, 255) : IM_COL32(255, 90, 90, 255)), 12, 2.0f);
        if (project(model_pt(d.hand_target[s]), a)) dl->AddRect(ImVec2(a.x - 4.0f, a.y - 4.0f), ImVec2(a.x + 4.0f, a.y + 4.0f), IM_COL32(255, 140, 255, 255));
    }
    const glm::vec3 mz = eng.body_animator_->muzzle_position();
    if (project(model_pt(mz), a) && project(model_pt(mz + eng.body_animator_->muzzle_direction() * 1.5f), b)) dl->AddLine(a, b, IM_COL32(255, 80, 60, 200), 1.5f);
    // Other players: their level of detail and clip over their heads.
    for (const auto& av : eng.mp_->avatars) {
        if (!av.id || !av.animator || !av.drawn) continue;
        const anim::AnimDebug& ad = av.animator->debug();
        if (!project(av.eye + glm::vec3(0.0f, 0.55f, 0.0f), a)) continue;
        std::snprintf(line, sizeof(line), "L%d %s %s %.2f ms", av.lod, ad.mode, ad.clip >= 0 ? eng.anim_set_.runtime->clip(ad.clip).name.c_str() : "-", ad.update_ms);
        dl->AddText(ImVec2(a.x - ImGui::CalcTextSize(line).x * 0.5f, a.y), IM_COL32(170, 255, 200, 255), line);
    }
}

// The pose in body_R_ / body_P_ as this frame's next palette entry: per bone the 3x4 matrix that
// takes a rest-pose vertex to its posed place (model space). Returns its first row for
// pc.grass_params.y, or -1 when the palette is full (the character is then not drawn).
//
// ON A BUILD (people.h, make_people.py BUILDS; 2026-11-30): the pose is the soldier's - every
// bone turned as the animation turns it - put on the build's own joints. Each joint is carried
// by its parent as the soldier's is (the parent's turn applied to the build's own bone), plus
// whatever the pose moves it by beyond that (the hips' bob and sway over the root, a ragdoll's
// parts pulling apart a little): the same pose, the limbs their own length, the shoulders and
// hips their own width. On the soldier's joints this gives back the soldier's pose exactly.
//
// on_build: body_P_ are the build's own joints already (a ragdoll made on them: people/ragdoll.cpp) - nothing to carry.
int BodySys::body_push_pose(std::vector<glm::vec4>* keep, int build, bool on_build) {
    const size_t nb = std::min<size_t>(eng.body_bones_.size(), kSkinBones);
    const PoseBuffers W = pose_buffers(eng);      // (the engine's own, or on a job thread the person's: state/pose_job.h)
    // (VIBE_LOG_LYING: the elbows, wrists, hips and chest after each step, in the bed's frame - right, up, toward the feet)
    auto lylog = [&](const char* stage, const std::vector<glm::vec3>& J) {
        if (!t_lying_log) return;
        static const int kJ[6] = { body_bone("LeftForeArm"), body_bone("LeftHand"), body_bone("RightForeArm"), body_bone("RightHand"), body_bone("Hips"), body_bone("Spine2") };
        glm::vec3 q[6]{};
        for (int i = 0; i < 6; ++i) if (kJ[i] >= 0 && size_t(kJ[i]) < J.size()) q[i] = glm::vec3(*t_lying_log * glm::vec4(J[size_t(kJ[i])], 1.0f));
        log::infof("[lying]   %-9s elbowL (%.2f %.2f %.2f) wristL (%.2f %.2f %.2f) elbowR (%.2f %.2f %.2f) wristR (%.2f %.2f %.2f) hips (%.2f %.2f %.2f) chest (%.2f %.2f %.2f)", stage,
                   q[0].x, q[0].y, q[0].z, q[1].x, q[1].y, q[1].z, q[2].x, q[2].y, q[2].z, q[3].x, q[3].y, q[3].z, q[4].x, q[4].y, q[4].z, q[5].x, q[5].y, q[5].z);
        static const int kS[4] = { body_bone("LeftArm"), body_bone("RightArm"), body_bone("Neck"), body_bone("Head") };
        glm::vec3 a[4]{};
        for (int i = 0; i < 4; ++i) if (kS[i] >= 0 && size_t(kS[i]) < J.size()) a[i] = glm::vec3(*t_lying_log * glm::vec4(J[size_t(kS[i])], 1.0f));
        log::infof("[lying]   %-9s shoulders (%.2f %.2f %.2f) (%.2f %.2f %.2f) neck (%.2f %.2f %.2f) head (%.3f %.3f %.3f)", stage, a[0].x, a[0].y, a[0].z, a[1].x, a[1].y, a[1].z, a[2].x, a[2].y, a[2].z, a[3].x, a[3].y, a[3].z);
        // (2026-12-10, guns3: and the legs - a seat's knees and ankles in the same frame)
        static const int kL[4] = { body_bone("LeftLeg"), body_bone("LeftFoot"), body_bone("RightLeg"), body_bone("RightFoot") };
        glm::vec3 l[4]{};
        for (int i = 0; i < 4; ++i) if (kL[i] >= 0 && size_t(kL[i]) < J.size()) l[i] = glm::vec3(*t_lying_log * glm::vec4(J[size_t(kL[i])], 1.0f));
        log::infof("[lying]   %-9s kneeL (%.2f %.2f %.2f) ankleL (%.2f %.2f %.2f) kneeR (%.2f %.2f %.2f) ankleR (%.2f %.2f %.2f)", stage,
                   l[0].x, l[0].y, l[0].z, l[1].x, l[1].y, l[1].z, l[2].x, l[2].y, l[2].z, l[3].x, l[3].y, l[3].z);
    };
    lylog("animator", W.P);
    const std::vector<glm::vec3>* g = build > 0 && build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[build].size() >= nb ? &eng.people_->build_joints[build] : nullptr;
    W.Pb.resize(nb);
    if (g && !on_build) {
        for (size_t i = 0; i < nb; ++i) {
            const int p = eng.body_bones_[i].parent;
            const glm::vec3& h = eng.body_bones_[i].head;
            if (p < 0 || size_t(p) >= i) { W.Pb[i] = W.P[i] + W.R[i] * ((*g)[i] - h); continue; }
            const glm::mat3& Rp = W.R[size_t(p)];
            const glm::vec3 beyond = W.P[i] - W.P[size_t(p)] - Rp * (h - eng.body_bones_[size_t(p)].head);
            W.Pb[i] = W.Pb[size_t(p)] + Rp * ((*g)[i] - (*g)[size_t(p)]) + beyond;
        }
    } else for (size_t i = 0; i < nb; ++i) W.Pb[i] = W.P[i];
    // THE COLLARBONES' FLOOR ON THIS BODY (anim/shoulder_girdle.h; 2026-12-10, agent "shoulder"): this build's collarbone as the
    // pose has it before any reach - now, plus what the animator's reach turned the canonical one (clav_e0 - now) - less
    // clav_drop. build_fit's reaches turn it forward and up, never below that. `clav_ref`: that elevation (the grip log's drop).
    static const int kClav[2] = { body_bone("LeftShoulder"), body_bone("RightShoulder") }, kUpArm[2] = { body_bone("LeftArm"), body_bone("RightArm") };
    float clav_ceil[2] = { anim::girdle::kNoCeil, anim::girdle::kNoCeil };      // (2026-12-12, aimgrid2: and never UP past the animator's ceiling)
    float clav_floor[2] = { anim::girdle::kNoFloor, anim::girdle::kNoFloor }, clav_ref[2] = { 0.0f, 0.0f };
    for (int s = 0; s < 2; ++s) {
        if (!t_build_fit || kClav[s] < 0 || kUpArm[s] < 0 || size_t(std::max(kClav[s], kUpArm[s])) >= nb) continue;
        const float e_clip = anim::girdle::elevation(W.P[size_t(kUpArm[s])] - W.P[size_t(kClav[s])]);
        clav_ref[s] = anim::girdle::elevation(W.Pb[size_t(kUpArm[s])] - W.Pb[size_t(kClav[s])]) + (t_build_fit->clav_e0[s] - e_clip);
        if (t_build_fit->clav_drop >= 0.0f) clav_floor[s] = clav_ref[s] - t_build_fit->clav_drop;
        const float lift = s == 1 ? t_build_fit->right_clav_lift : t_build_fit->clav_lift;
        if (lift >= 0.0f) clav_ceil[s] = clav_ref[s] + lift;
    }
    // ITS OWN LIMBS TO WHAT THE CLIP TOUCHES (engine/build_fit.h; 2026-12-08): the feet on the floor as the clip has them, a
    // hand held to a grip, a carried thing or a counter where the clip's is - for a pose of the animator (pose_finish)
    // ON A SEAT (build_fit.h seat_shift; 2026-12-08, the skeleton audit): a seat holds the buttocks, not the feet - the whole
    // body is moved so that its DRAWN hips are where the pose's are (a build's own hip height and a small person's drawn
    // scale took them 2 - 25 cm under the seat); the legs are then bent to the floor below
    const float seat = t_build_fit ? t_build_fit->seat : 0.0f, drawn = t_build_fit ? t_build_fit->drawn : 1.0f;
    static const int kHips = body_bone("Hips");
    const bool seated = seat > 0.0f && kHips >= 0 && size_t(kHips) < nb && (g || std::abs(drawn - 1.0f) > 1e-3f);
    if (seated) {
        const glm::vec3 d = build_fit::seat_shift(W.P[size_t(kHips)], W.Pb[size_t(kHips)], drawn, seat);
        for (size_t i = 0; i < nb; ++i) W.Pb[i] += d;
    }
    lylog("seat", W.Pb);
    // (VIBE_LOG_GRIP, the player's free arms: each wrist's place after every step of this chain - who moves them off the clip's)
    static const bool kLogArms = std::getenv("VIBE_LOG_GRIP") != nullptr;
    const bool log_arms = kLogArms && t_player_body && t_build_fit && eng.frame_number_ % 250 == 0 && t_build_fit->hand[0] <= 0.0f && t_build_fit->hand[1] <= 0.0f;
    glm::vec3 arm_mark[4][4]{};
    auto mark_arms = [&](int k) {
        static const int kJ[4] = { body_bone("LeftForeArm"), body_bone("LeftHand"), body_bone("RightForeArm"), body_bone("RightHand") };
        if (log_arms) for (int i = 0; i < 4; ++i) if (kJ[i] >= 0 && size_t(kJ[i]) < nb) arm_mark[k][i] = W.Pb[size_t(kJ[i])];
    };
    mark_arms(0);
    struct Fit { build_fit::Limbs L; std::vector<int> below[4], below_clav[2]; };
    static const Fit F = [&] {          // (once; the skeleton is the canonical one for every build)
            Fit f;
            f.L.legs[0] = { body_bone("LeftUpLeg"), body_bone("LeftLeg"), body_bone("LeftFoot") };
            f.L.legs[1] = { body_bone("RightUpLeg"), body_bone("RightLeg"), body_bone("RightFoot") };
            f.L.arms[0] = { body_bone("LeftArm"), body_bone("LeftForeArm"), body_bone("LeftHand") };
            f.L.arms[1] = { body_bone("RightArm"), body_bone("RightForeArm"), body_bone("RightHand") };
            for (size_t j = 0; j < eng.body_bones_.size(); ++j)
                for (int k = 0; k < 4; ++k) {
                    const int e = k < 2 ? f.L.legs[k].end : f.L.arms[k - 2].end;
                    for (int x = eng.body_bones_[j].parent; x >= 0; x = eng.body_bones_[size_t(x)].parent) if (x == e) { f.below[k].push_back(int(j)); break; }
                }
            // (the collarbones: a held hand beyond this body's arm is reached with them - build_fit.h Limbs::clav)
            f.L.clav[0] = body_bone("LeftShoulder"); f.L.clav[1] = body_bone("RightShoulder");
            for (int s = 0; s < 2; ++s)
                if (f.L.clav[s] >= 0)
                    for (size_t j = 0; j < eng.body_bones_.size(); ++j)
                        for (int x = eng.body_bones_[j].parent; x >= 0; x = eng.body_bones_[size_t(x)].parent) if (x == f.L.clav[s]) { f.below_clav[s].push_back(int(j)); break; }
            return f;
        }();
    // (how much each hand is held to a place: a grip, a counter - or its own body, in a posture)
    const float hand_w[2] = { t_build_fit ? std::max(t_build_fit->hand[0], t_build_fit->own_arms) : 0.0f, t_build_fit ? std::max(t_build_fit->hand[1], t_build_fit->own_arms) : 0.0f };
    if ((g || seated) && t_build_fit) {
        build_fit::Limbs L = F.L;
        for (int k = 0; k < 4; ++k) L.below[k] = F.below[k];
        for (int s = 0; s < 2; ++s) L.below_clav[s] = F.below_clav[s];
        for (int s = 0; s < 2; ++s) L.clav_floor[s] = clav_floor[s];
        for (int s = 0; s < 2; ++s) { L.clav_ceil[s] = clav_ceil[s]; L.beyond[s] = t_build_fit->beyond[s]; }
        // (a free arm round this body's own trunk, not the soldier's: build_fit.h Trunk - VIBE_NO_ARM_CLEAR=1: without, to compare)
        static const bool kArmClear = !std::getenv("VIBE_NO_ARM_CLEAR");
        static const int kSpine = body_bone("Spine"), kChest = body_bone("Spine2");
        if (kArmClear && g && eng.limb_guard_ && build > 0 && build < kPeopleBuilds) {
            L.spine = kSpine; L.chest = kChest;
            L.trunk_clip = &eng.limb_guard_->trunk[0]; L.trunk_own = W.guard && W.guard->own_trunk ? W.guard->own_trunk : &eng.limb_guard_->trunk[build];
        }
        thread_local std::vector<glm::vec3> rest;
        rest.resize(nb);
        for (size_t i = 0; i < nb; ++i) rest[i] = eng.body_bones_[i].head;
        std::span<const glm::vec3> clip(W.P.data(), nb);
        if (t_build_fit->own_legs > 0.0f || t_build_fit->own_arms > 0.0f) {      // (what it is fitted to is its own: the ankles and the wrists of the posture on THIS body)
            thread_local std::vector<glm::vec3> mine; mine.assign(W.P.begin(), W.P.begin() + ptrdiff_t(nb)); clip = mine;
            for (int s = 0; s < 2; ++s) {
                if (const int f = F.L.legs[s].end; f >= 0 && size_t(f) < nb) mine[size_t(f)].y = glm::mix(mine[size_t(f)].y, rest[size_t(f)].y + W.Pb[size_t(f)].y - (g ? (*g)[size_t(f)].y : rest[size_t(f)].y), t_build_fit->own_legs);
                if (const int h = F.L.arms[s].end; h >= 0 && size_t(h) < nb && hand_w[s] > 0.0f) mine[size_t(h)] = glm::mix(W.Pb[size_t(h)], mine[size_t(h)], std::min(1.0f, t_build_fit->hand[s] / hand_w[s]));
            }
        }
        build_fit::fit_pose(std::span<glm::mat3>(W.R.data(), nb), W.Pb, clip, rest,
                            g ? std::span<const glm::vec3>(g->data(), nb) : std::span<const glm::vec3>(rest), L, hand_w, drawn, seat);
    }
    // NO LIMB INSIDE A BODY OR WHAT IT TOUCHES (people/limb_guard.cpp): the pose's turns and joints corrected in place
    lylog("fit", W.Pb);
    mark_arms(1);
    if (W.guard && t_build_fit && t_build_fit->guard < 1.0f) {      // (a posture: its hands lie on the body already; on their way there they are guarded)
        if (t_build_fit->guard <= 0.0f) { static const anim::limb::World kLeft = [] { anim::limb::World w; w.weight = 0.0f; return w; }(); eng.sys<LimbsSys>().limb_guard_apply(W.Pb, build, &kLeft); }
        else { thread_local anim::limb::World some; some = *W.guard; some.weight *= t_build_fit->guard; eng.sys<LimbsSys>().limb_guard_apply(W.Pb, build, &some); }
    } else if (W.guard) eng.sys<LimbsSys>().limb_guard_apply(W.Pb, build, W.guard);
    // Keep an animated shoe from passing through a hard tread. Bend the
    // knee on its current plane and carry the toes with the ankle. Never
    // pull down a swinging foot or move the other leg to correct this one.
    if (W.guard) for (int s=0;s<2;++s) {
        const auto floor = W.guard->sole_floor[s];
        if (std::max(floor.x,floor.y)<-1.f) continue;
        static const int toes[]{body_bone("LeftToeBase"),body_bone("RightToeBase")};
        const auto& leg = F.L.legs[s];
        if (size_t(leg.end)>=nb || size_t(toes[s])>=nb) continue;
        const auto sole = [&](size_t k) {
            const float rest = g ? (*g)[k].y : eng.body_bones_[k].head.y;
            return W.Pb[k].y-W.R[k][1].y*rest;
        };
        const float lift = std::max(floor.x-sole(leg.end),floor.y-sole(toes[s]));
        if (lift>.003f) {
            const glm::vec3 target = W.Pb[leg.end]+glm::vec3(0,std::min(lift-.003f,.075f),0);
            build_fit::reach(W.R,W.Pb,leg,target,1.f,F.below[s]);
        }
    }
    mark_arms(2);
    lylog("guard", W.Pb);
    // AN ARM THAT HANGS, HANGS BY THE SIDE (2026-12-10, agent "guns2"; the owner's tour: with empty hands the hero "stands in a stiff
    // A-pose"). Measured (VIBE_LOG_GRIP "free arms", the hero standing): the clip leaves his wrists 12.9 / 13.4 cm outside the hip
    // joints - at his sides; the fit's "arms round the trunk" took the left one to 17.0 and the limb guard to 22.2: 9 cm out, the
    // hand a hand's width off the thigh. Both test a SLEEVE against a SWEATER - shapes measured on thick clothes (his forearm's
    // capsule 4 cm, the trunk's slabs as wide as the cloth's widest) - where cloth just lies on cloth. A free arm whose wrist
    // hangs below the hips, the body standing, is brought back in: no further out than the clip had it plus 2 cm, or than the
    // pelvis' slab plus a hand (3.5 cm) - whichever is further out, so a broad body's hand is still not in its hip.
    if (t_build_fit && eng.limb_guard_ && seat <= 0.0f && build >= 0 && build < kPeopleBuilds && eng.limb_guard_->trunk[build].ok && kHips >= 0 && size_t(kHips) < nb) {
        static const bool kNoHang = std::getenv("VIBE_NO_ARM_HANG") != nullptr;      // VIBE_NO_ARM_HANG=1: a free hanging arm stays where the arm clearance and the limb guard pushed it (as before 2026-12-10, to compare)
        static const int kHand0[2] = { body_bone("LeftHand"), body_bone("RightHand") };
        const glm::vec3 rx = glm::normalize(W.R[size_t(kHips)] * glm::vec3(1.0f, 0.0f, 0.0f)), hp = W.Pb[size_t(kHips)];
        for (int s = 0; s < 2 && !kNoHang; ++s) {
            const int hj = F.L.arms[s].end;
            if (hj < 0 || size_t(hj) >= nb || hj != kHand0[s] || t_build_fit->hand[s] > 0.0f || t_build_fit->own_arms >= 1.0f) continue;
            const float sg = s == 0 ? -1.0f : 1.0f;
            const glm::vec3 clip_w = W.P[size_t(hj)] + (W.Pb[size_t(kHips)] - W.P[size_t(kHips)]);      // (the clip's wrist, carried with this body's hips)
            const float d = sg * glm::dot(W.Pb[size_t(hj)] - hp, rx), d_clip = sg * glm::dot(clip_w - hp, rx);
            const build_fit::Trunk& own = W.guard && W.guard->own_trunk ? *W.guard->own_trunk : eng.limb_guard_->trunk[build];
            const float lim = std::max(d_clip + 0.02f, own.a[0] + 0.035f);
            const float low = glm::smoothstep(0.02f, 0.12f, hp.y + 0.05f - W.Pb[size_t(hj)].y);      // (hanging: the wrist under the hips)
            if (d > lim && low > 0.0f)
                build_fit::reach(std::span<glm::mat3>(W.R.data(), nb), W.Pb, F.L.arms[s], W.Pb[size_t(hj)] - rx * (sg * (d - lim)), low * (1.0f - t_build_fit->own_arms), F.below[2 + s]);
        }
    }
    // HUMAN JOINT RANGES (anim/joint_limits.h; 2026-12-08): the very last step on the pose that is drawn - after the look,
    // the aim, the IKs, build_fit and the limb guard - so no layer leaves a knee bent backward, an elbow sideways or a head
    // turned past the shoulder. Soft (nothing changes inside the ranges), the ankles and wrists kept where they are.
    static const bool kLimits = !std::getenv("VIBE_NO_JOINT_LIMITS");      // VIBE_NO_JOINT_LIMITS=1: the drawn pose is not clamped into the human joint ranges (to compare)
    // A HELD HAND IS THE LAST WORD (build_fit.h hold; 2026-12-09, the owner: "the hand is not holding the gun properly
    // anymore"): the limits below are the last step on the pose, and a wrist past its range, an elbow turned into its
    // plane or a chest brought back took the hand off the grip it was fitted to (measured on the soldier in his own
    // view: the trigger hand 3 cm off standing level, turned 40 degrees looking down; the support hand 13 - 22 degrees
    // walking with a look up). What is held does not move for the hand: the wrist and the hand's turn as they were
    // before the limits are put back after them (the arm bent to it, the forearm keeps the roll the limits gave it).
    static const bool kHandHold = !std::getenv("VIBE_NO_HAND_HOLD");      // VIBE_NO_HAND_HOLD=1: the joint limits may take a held hand off its grip (as 2026-12-08, to compare)
    glm::vec3 held_p[2]{}; glm::mat3 held_r[2]{}; float held_w[2] = { 0.0f, 0.0f };
    static const int kGripFrom = std::getenv("VIBE_TEST_GRIP") ? std::atoi(std::getenv("VIBE_TEST_GRIP")) : 0;      // VIBE_TEST_GRIP=<frame>: held hands are kept on their grips only from that frame on (before / after pictures in one run, with VIBE_SHOT_SEQ)
    if (kLimits && kHandHold && t_build_fit && int(eng.frame_number_) >= kGripFrom)
        for (int s = 0; s < 2; ++s) {
            const int hj = F.L.arms[s].end;
            if (hj < 0 || size_t(hj) >= nb || hand_w[s] <= 0.0f) continue;
            held_w[s] = std::min(hand_w[s], 1.0f); held_p[s] = W.Pb[size_t(hj)]; held_r[s] = W.R[size_t(hj)];
        }
    if (kLimits) {
        static const anim::limits::Joints J = [&] {
            anim::limits::Joints j;
            j.hips = body_bone("Hips"); j.spine[0] = body_bone("Spine"); j.spine[1] = body_bone("Spine1"); j.spine[2] = body_bone("Spine2");
            j.neck = body_bone("Neck"); j.head = body_bone("Head");
            const char* side[2] = { "Left", "Right" };
            for (int k = 0; k < 2; ++k) {
                const std::string s = side[k];
                j.shoulder[k] = body_bone((s + "Shoulder").c_str()); j.arm[k] = body_bone((s + "Arm").c_str());
                j.fore[k] = body_bone((s + "ForeArm").c_str()); j.hand[k] = body_bone((s + "Hand").c_str());
                j.up[k] = body_bone((s + "UpLeg").c_str()); j.leg[k] = body_bone((s + "Leg").c_str()); j.foot[k] = body_bone((s + "Foot").c_str());
            }
            for (int* x : { &j.hips, &j.spine[0], &j.spine[1], &j.spine[2], &j.neck, &j.head }) if (*x >= int(nb)) *x = -1;
            return j;
        }();
        static const anim::limits::Table kArmed = anim::limits::runtime_table();
        static const anim::limits::Table kFree = [] { anim::limits::Table t = kArmed; t.free_elbow = true; return t; }();      // (no gun to line the forearms up with: joint_limits.h free_elbow)
        const anim::limits::Table& T = t_build_fit && t_build_fit->inl[0] <= 0.0f && t_build_fit->inl[1] <= 0.0f ? kFree : kArmed;
        thread_local std::vector<glm::quat> q;
        thread_local std::vector<int> par;
        thread_local anim::limits::Scratch scratch;
        q.resize(nb);
        par.resize(nb);
        for (size_t i = 0; i < nb; ++i) { q[i] = glm::normalize(glm::quat_cast(W.R[i])); par[i] = eng.body_bones_[i].parent; }
        if (anim::limits::clamp_pose(q, std::span<glm::vec3>(W.Pb.data(), nb), par, J, T, scratch))
            for (size_t i = 0; i < nb; ++i) W.R[i] = glm::mat3_cast(q[i]);
        build_fit::Limbs Lh = F.L;              // (a collarbone the limits turned back helps again: build_fit.h Limbs::clav)
        for (int s = 0; s < 2; ++s) Lh.below_clav[s] = F.below_clav[s];
        for (int s = 0; s < 2; ++s) Lh.clav_floor[s] = clav_floor[s];
        for (int s = 0; s < 2; ++s) Lh.clav_ceil[s] = clav_ceil[s];
        for (int s = 0; s < 2; ++s)
            if (held_w[s] > 0.0f) build_fit::clav_reach(std::span<glm::mat3>(W.R.data(), nb), W.Pb, Lh, s, glm::mix(W.Pb[size_t(F.L.arms[s].end)], held_p[s], held_w[s]));
        for (int s = 0; s < 2; ++s)
            if (held_w[s] > 0.0f) build_fit::hold(std::span<glm::mat3>(W.R.data(), nb), W.Pb, F.L.arms[s], held_p[s], held_r[s], held_w[s], F.below[2 + s]);
    }
    lylog("limits", W.Pb);
    // THE ELBOWS WHERE THE FOREARMS LINE UP WITH A RIFLE'S HANDS (build_fit.h inline_elbow; 2026-12-10, agent "guns2"; the
    // owner: "The wrist for the machine gun is still wrong. Too much bent"): the hand is where the hold put it; this body's own
    // arm - other lengths from another shoulder than the canonical one the animator bent - is turned about its
    // shoulder-wrist line to the animator's rule. After the limits and the hold: the last word on the elbow.
    if (t_build_fit && (t_build_fit->inl[0] > 0.0f || t_build_fit->inl[1] > 0.0f))
        for (int s = 0; s < 2; ++s) {
            const int hj = F.L.arms[s].end;
            if (hj < 0 || size_t(hj) >= nb || t_build_fit->inl[s] <= 0.0f || t_build_fit->hand[s] <= 0.0f || !eng.anim_set_.hand[s].ok) continue;
            // (an arm a person has: the forearm's pronation and the upper arm's twist inside their ranges, then the two bones
            //  turned about themselves as that arm has them - build_fit.h ArmFrame, settle_arm)
            static const int kChest = body_bone("Spine2");
            if (kChest < 0 || size_t(kChest) >= nb) continue;
            const build_fit::Limb& arm = F.L.arms[s];
            auto rest_of = [&](int j) { return g ? (*g)[size_t(j)] : eng.body_bones_[size_t(j)].head; };
            const build_fit::ArmFrame fr{ W.R[size_t(hj)] * eng.anim_set_.hand[s].a0, W.R[size_t(hj)] * eng.anim_set_.hand[s].n0, s == 0 ? -1.0f : 1.0f, W.R[size_t(kChest)],
                                          t_own_view ? glm::vec3(0.0f) : rest_of(arm.mid) - rest_of(arm.root),
                                          !t_own_view ? t_build_fit->elbow_weight : 0.f };      // (the own view: the shoulder joint is the view's)
            const float k = t_build_fit->inl[s] * std::min(t_build_fit->hand[s], 1.0f);
            build_fit::inline_elbow(std::span<glm::mat3>(W.R.data(), nb), W.Pb, arm, fr, t_build_fit->inl_top[s], k);
            build_fit::settle_arm(std::span<glm::mat3>(W.R.data(), nb), W.Pb, arm, rest_of(arm.mid) - rest_of(arm.root), rest_of(arm.end) - rest_of(arm.mid), k);
        }
    // VIBE_LOG_AIMHEAD=1 (2026-12-12, agent "aimgrid5"): twice a second, the local player's head pitch on his chest after each
    // stage of the animator (AnimDebug::head_stage) and as drawn on this body (after the fit, the limb guard, the joint limits)
    if (static const bool kLogHead = std::getenv("VIBE_LOG_AIMHEAD") != nullptr; kLogHead && t_player_body && eng.body_animator_ && eng.frame_number_ % 30 == 0) {
        static const int kS2 = body_bone("Spine2"), kNeckB = body_bone("Neck"), kHeadB = body_bone("Head");
        if (kS2 >= 0 && kHeadB >= 0 && kNeckB >= 0 && size_t(std::max({ kS2, kHeadB, kNeckB })) < nb) {
            auto pitch_on = [&](int a, int b) {
                const glm::vec3 f = glm::transpose(W.R[size_t(a)]) * (W.R[size_t(b)] * glm::vec3(0.0f, 0.0f, -1.0f));
                return glm::degrees(std::asin(glm::clamp(f.y, -1.0f, 1.0f)));
            };
            const auto& hs = eng.body_animator_->debug().head_stage;
            log::infof("[aimhead] frame %llu aim %.2f: head on chest (deg, + up) - clip %+.1f, captured aim %+.1f, upper body %+.1f, shouldered %+.1f, animator out %+.1f; drawn: neck on chest %+.1f, head on chest %+.1f",
                       static_cast<unsigned long long>(eng.frame_number_), double(eng.body_animator_->sight_weight()), double(hs[0]), double(hs[1]), double(hs[2]), double(hs[3]), double(hs[4]),
                       double(pitch_on(kS2, kNeckB)), double(pitch_on(kS2, kHeadB)));
        }
    }
    if (log_arms) {
        mark_arms(3);
        static const int kHipL = body_bone("LeftUpLeg"), kHipR = body_bone("RightUpLeg"), kHj = body_bone("Hips"), kNk = body_bone("Neck");
        if (kHipL >= 0 && kHipR >= 0 && kHj >= 0 && kNk >= 0) {
            static const char* const kStep[4] = { "the clip on this body", "after the fit (arms round the trunk)", "after the limb guard", "after the joint limits" };
            const glm::vec3 up = W.Pb[size_t(kNk)] - W.Pb[size_t(kHj)];
            log::infof("[grip] free arms frame %llu build %d: trunk leans %.1f deg back; elbows / wrists outside the hip joints (cm, left elbow, left wrist, right elbow, right wrist):",
                       static_cast<unsigned long long>(eng.frame_number_), build, double(glm::degrees(std::atan2(up.z, up.y))));
            for (int k = 0; k < 4; ++k)
                log::infof("[grip]   %-38s %.1f %.1f %.1f %.1f", kStep[k], 100.0 * double(W.Pb[size_t(kHipL)].x - arm_mark[k][0].x), 100.0 * double(W.Pb[size_t(kHipL)].x - arm_mark[k][1].x),
                           100.0 * double(arm_mark[k][2].x - W.Pb[size_t(kHipR)].x), 100.0 * double(arm_mark[k][3].x - W.Pb[size_t(kHipR)].x));
        }
    }
    // THE SHOULDERS' DROP (VIBE_LOG_GRIP, every 250 frames, each body with a held hand): how far each collarbone sank under
    // the pose's own before any reach - the animator's (canonical skeleton) and as drawn on this body (after build_fit and the
    // joint limits). Degrees, + lower; the floor allows anim/shoulder_girdle.h kMaxDrop (about 3).
    if (static const bool kLogGrip = std::getenv("VIBE_LOG_GRIP") != nullptr; kLogGrip && eng.frame_number_ % 250 == 0 && t_build_fit &&
        (t_build_fit->hand[0] > 0.0f || t_build_fit->hand[1] > 0.0f) && kClav[0] >= 0 && kClav[1] >= 0 && kUpArm[0] >= 0 && kUpArm[1] >= 0) {
        float da[2], dd[2];
        for (int s = 0; s < 2; ++s) {
            da[s] = glm::degrees(t_build_fit->clav_e0[s] - anim::girdle::elevation(W.P[size_t(kUpArm[s])] - W.P[size_t(kClav[s])]));
            dd[s] = glm::degrees(clav_ref[s] - anim::girdle::elevation(W.Pb[size_t(kUpArm[s])] - W.Pb[size_t(kClav[s])]));
        }
        log::infof("[grip] shoulders frame %llu build %d (hands held %.2f / %.2f, floor %s): collarbone drop left %.1f deg (animator %.1f), right %.1f deg (animator %.1f)",
                   static_cast<unsigned long long>(eng.frame_number_), build, double(t_build_fit->hand[0]), double(t_build_fit->hand[1]),
                   t_build_fit->clav_drop >= 0.0f ? "on" : "OFF", double(dd[0]), double(da[0]), double(dd[1]), double(da[1]));
    }
    // THE SUPPORT FINGERS CLOSED ON THE FORE-END WITH THIS BODY'S OWN FINGERS (build_fit.h wrap_fingers; 2026-12-10, agent
    // "grip4": the hero's fingertips ended up to 2 cm inside the gun - the animator closes them on the canonical skeleton's
    // shorter fingers). The last step on the hand: after the fit, the limits and the hold. VIBE_NO_FINGER_WRAP=1: without.
    static const bool kNoWrap = std::getenv("VIBE_NO_FINGER_WRAP") != nullptr;      // VIBE_NO_FINGER_WRAP=1: the support fingers as the animator closed them on the canonical skeleton, not again on the body's own fingers (as before 2026-12-10, to compare)
    if (!kNoWrap && t_build_fit && t_build_fit->wrap.w > 0.0f && eng.anim_set_.hand[0].ok) {
        const anim::AnimationSet::Hand& H = eng.anim_set_.hand[0];
        thread_local std::vector<glm::vec3> at_rest;
        thread_local std::vector<int> par;
        par.resize(nb);
        for (size_t i = 0; i < nb; ++i) par[i] = eng.body_bones_[i].parent;
        if (!g) { at_rest.resize(nb); for (size_t i = 0; i < nb; ++i) at_rest[i] = eng.body_bones_[i].head; }
        const std::span<const glm::vec3> gs = g ? std::span<const glm::vec3>(g->data(), nb) : std::span<const glm::vec3>(at_rest.data(), nb);
        int fj[4][3];
        glm::vec3 tip[4];
        for (int f = 0; f < 4; ++f) {
            for (int j = 0; j < 3; ++j) fj[f][j] = H.finger[f][j] < int(nb) ? H.finger[f][j] : -1;
            // (the last bone's tip on this build: the canonical one, as long as its middle bone is to the soldier's)
            const int a = fj[f][1], b = fj[f][2];
            const float lc = a >= 0 && b >= 0 ? glm::distance(eng.body_bones_[size_t(a)].head, eng.body_bones_[size_t(b)].head) : 0.0f;
            tip[f] = H.tip[f] * (lc > 1e-4f ? glm::distance(gs[size_t(a)], gs[size_t(b)]) / lc : 1.0f);
        }
        build_fit::wrap_fingers(std::span<glm::mat3>(W.R.data(), nb), W.Pb, gs, par, fj, tip, H.b0, t_build_fit->wrap);
    }
    // THE FINGERTIPS ON WHAT THEY TOUCH WITH THIS BODY'S OWN FINGERS (2026-12-24, the DJ): the animator put the tips of the canonical
    // skeleton's hand on the knob; the drawn wrist went where that one's was, and longer or shorter fingers ended past it, in it or short of it.
    if (t_build_fit) for (int s = 0; s < 2; ++s) {
        const float* w = t_build_fit->tip_w[s]; const anim::AnimationSet::Hand& H = eng.anim_set_.hand[s];
        const int hj = F.L.arms[s].end, i3 = H.finger[0][2], m3 = H.finger[1][2], t2 = H.thumb[1], t3 = H.thumb[2];
        if (!w || !H.ok || hj < 0 || std::max({ hj, i3, m3, t2, t3 }) >= int(nb) || std::min({ i3, m3, t2, t3 }) < 0) continue;
        const auto rest_at = [&](int j) { return g ? (*g)[size_t(j)] : eng.body_bones_[size_t(j)].head; };
        const auto tip = [&](int f) {
            const int a = H.finger[f][1], b = H.finger[f][2]; const float lc = glm::distance(eng.body_bones_[size_t(a)].head, eng.body_bones_[size_t(b)].head);
            return W.Pb[size_t(b)] + W.R[size_t(b)] * (H.tip[f] * (lc > 1e-4f ? glm::distance(rest_at(a), rest_at(b)) / lc : 1.0f));
        };
        const float touch = w[1] + w[2] + w[3]; if (touch < 0.02f) continue;
        const glm::vec3 thumb = W.Pb[size_t(t3)] + 0.8f * (W.Pb[size_t(t3)] - W.Pb[size_t(t2)]);
        const glm::vec3 on = (w[1] * 0.5f * (tip(0) + thumb) + w[2] * 0.5f * (tip(0) + tip(1)) + w[3] * tip(0)) / touch;
        glm::vec3 by = (t_build_fit->tip_at[s] - on) * std::min(touch, 1.0f); const float l = glm::length(by); if (l > 0.10f) by *= 0.10f / l;
        const glm::mat3 turn = W.R[size_t(hj)];
        build_fit::hold(std::span<glm::mat3>(W.R.data(), nb), W.Pb, F.L.arms[s], W.Pb[size_t(hj)] + by, turn, 1.0f, F.below[2 + s]);
    }
    W.rows.resize(nb * 3);
    for (size_t i = 0; i < nb; ++i) {
        const glm::mat3& R = W.R[i];
        const glm::vec3 T = W.Pb[i] - R * (g ? (*g)[i] : eng.body_bones_[i].head);
        W.rows[i * 3 + 0] = glm::vec4(R[0][0], R[1][0], R[2][0], T.x);
        W.rows[i * 3 + 1] = glm::vec4(R[0][1], R[1][1], R[2][1], T.y);
        W.rows[i * 3 + 2] = glm::vec4(R[0][2], R[1][2], R[2][2], T.z);
    }
    // A METAHUMAN (engine/mh_people.h): its own joints beyond the canonical ones - the spine's and the neck's between
    // them, the twist joints, the metacarpals - from this pose, in the rows after the look block and the wounds
    if (const int mh = mh_of_build(build); mh >= 0 && g && eng.people_->mh_ok[mh]) {
        const mhp::Rig& rig = eng.people_->mh_rig[mh];
        size_t rows = nb;
        for (const mhp::Extra& e : rig.extras) rows = std::max(rows, size_t(e.row) + 1);
        rows = std::min<size_t>(rows, kSkinBones);
        W.rows.resize(rows * 3, glm::vec4(0.0f));        // (rows 62..65: the look block and wounds, written when drawn)
        thread_local std::vector<int> parents;
        parents.resize(nb);
        for (size_t i = 0; i < nb; ++i) parents[i] = eng.body_bones_[i].parent;
        mhp::extra_rows(rig, std::span<const glm::mat3>(W.R.data(), nb), std::span<const glm::vec3>(W.Pb.data(), nb),
                        std::span<const glm::vec3>(g->data(), nb), parents, W.rows);
        // SWAY (people/sway_people.cpp): the chain bones of its loose cloth and long hair, in the rows after those
        if (t_pose_job) t_pose_job->sway = true;      // (in its turn: pose_take)
        else eng.sys<LimbsSys>().sway_rows(build, W.rows);
    }
    // THE SLEEVE IN THE PLAYER'S OWN VIEW (build_fit.h cuff_radius / thin_row; 2026-12-10, agent "grip4"; the owner: "fix the
    // grip and sleeve"). Seen from 30 - 40 cm, a sleeve's cuff hid the support hand and filled the lower left of the picture.
    // In first person only, each forearm's rows (with a MetaHuman's twist joints on it) are made thinner about the forearm's
    // line so that the body's forearm near the wrist (measured on its mesh at start: limb_guard.cpp) is kFpCuff thick: the
    // hero's sweater sleeve comes down to a forearm's size, a bare forearm is left alone; the hands keep theirs.
    // VIBE_FP_CUFF=<m>: the radius it is brought to (0: no trim).
    // (2026-12-10, agent "guns3"; the owner, playing: "the underarm is very thin and not really having a strong grip on the
    //  weapon". With the own-eyes body - its cuffs end 2.5 cm short of the wrists, commit 0c21e9f2 - the trim made the forearm
    //  a stick. OFF by default now: the forearm at its own thickness, the shortened cuff alone shows the wrist. VIBE_FP_CUFF=0.028: as before.)
    if (t_own_view && eng.limb_guard_ && build >= 0 && build < kPeopleBuilds && eng.limb_guard_->cuff[build] > 0.0f) {
        static const float kFpCuff = env_float("VIBE_FP_CUFF", 0.0f);      // VIBE_FP_CUFF=<m>: in first person the own forearms are made no thicker than this near the wrist (0: as made - the default since 2026-12-10; 0.028 as before)
        const float k = kFpCuff > 0.0f ? std::clamp(kFpCuff / eng.limb_guard_->cuff[build], 0.6f, 1.0f) : 1.0f;
        const int mh = mh_of_build(build);
        for (const char* s : { "Left", "Right" }) {
            if (k > 0.999f) break;
            const int fa = body_bone((std::string(s) + "ForeArm").c_str()), hd = body_bone((std::string(s) + "Hand").c_str());
            if (fa < 0 || hd < 0 || size_t(std::max(fa, hd)) >= nb) continue;
            const glm::vec3 c = W.Pb[size_t(fa)], d = W.Pb[size_t(hd)] - c;
            build_fit::thin_row(&W.rows[size_t(fa) * 3], c, d, k);
            if (mh >= 0 && g && eng.people_->mh_ok[mh])
                for (const mhp::Extra& e : eng.people_->mh_rig[mh].extras)
                    if (e.a == fa && e.kind != mhp::Kind::Slerp && size_t(e.row) * 3 + 2 < W.rows.size()) build_fit::thin_row(&W.rows[size_t(e.row) * 3], c, d, k);
        }
    }
    if (t_pose_job) return 0;      // (pose_take)
    if (keep) *keep = W.rows;
    return body_push_rows(W.rows);
}

int BodySys::body_push_rows(const std::vector<glm::vec4>& rows) {
    if (!eng.body_palette_map_ || rows.empty() || eng.body_palette_used_ >= kSkinCharacters) return -1;
    const uint32_t slot = eng.frame_number_ % kPaletteSlots;
    const uint32_t first = (slot * kSkinCharacters + eng.body_palette_used_++) * kPaletteStride;
    std::memcpy(eng.body_palette_map_ + first, rows.data(), std::min<size_t>(rows.size(), kSkinBones * 3) * sizeof(glm::vec4));
    return int(first);
}

// Which of the soldier's meshes a character at `pos` (its eye) is drawn with: by its height on
// screen, with a margin against flipping back and forth at a boundary.
int BodySys::body_mesh_lod(glm::vec3 pos, int previous) const {
    const float tan_half = eng.current_frame_view_.proj[1][1] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[1][1]) : 0.7f;
    const float dist = std::max(glm::length(pos - eng.current_frame_view_.eye_pos), 0.1f);
    const float px = 1.8f / (dist * tan_half) * 0.5f * float(eng.swapchain_extent_.height);
    // full above 300 px, the middle one above 100
    const float up = 1.12f, down = 0.89f;
    int lod = px > 300.0f ? 0 : px > 100.0f ? 1 : 2;
    if (lod < previous && px < (previous == 1 ? 300.0f : 100.0f) * up) lod = previous;       // not yet clearly bigger
    if (lod > previous && px > (previous == 0 ? 300.0f : 100.0f) * down) lod = previous;     // not yet clearly smaller
    return lod;
}

// THE SELF-CHECK OF WHO IS DRAWN (2026-12-10, agent "castfix"; docs/ARCHITECTURE.md "The dress rules"). A review tour found
// people drawn wrongly that no log told of. In a test run (VIBE_TEST_VIEWS, VIBE_NPC_CAM, VIBE_NPC_CAM_AT, VIBE_TEST_HOLD) or with
// VIBE_LOG_CAST=1, every person drawn is looked at once: a line `[castcheck] person ...` for each fault -
//   - the old MakeHuman body although the MetaHumans are on (nobody of the cast for him);
//   - a MetaHuman's colours on another build's body (the pose was put on a build whose files are missing: black skin);
//   - an outfit or a head that has no mesh;
//   - an (identity, outfit) pair the dress rules do not list for where he is seen (a forced identity or outfit, a gap in wear.txt)
// and every 600 frames a count. One set lookup a person a frame while it is on; nothing when it is off.
static void people_check(uint32_t person, uint8_t dress, const PersonLook& L, int pbuild) {
    static const bool on = std::getenv("VIBE_LOG_CAST") ? std::atoi(std::getenv("VIBE_LOG_CAST")) != 0      // VIBE_LOG_CAST=<0|1>: the self-check of who is drawn, off / on (on by itself in a test run)
                         : std::getenv("VIBE_TEST_VIEWS") || std::getenv("VIBE_NPC_CAM") || std::getenv("VIBE_NPC_CAM_AT") || std::getenv("VIBE_TEST_HOLD");
    if (!on) return;
    static std::unordered_set<uint32_t> seen;
    static int n_fault = 0, n_drawn = 0, n_said = 0;
    static const char* kDress[8] = { "soldier", "garrison", "civilian", "technician", "office", "medic", "worker", "beach" };
    if (seen.insert(person).second) {
        ++n_drawn;
        const char* dn = kDress[dress & 7];
        const char* cn = mhp::ctx_name(L.ctx);
        std::string why;
        if (g_mh_mode > 0 && L.mh < 0 && std::any_of(std::begin(g_mh_live), std::end(g_mh_live), [](bool b) { return b; })) why = "the old MakeHuman body: the cast has nobody for him";
        else if (L.mh >= 0 && pbuild != kBuildMh + L.mh) why = "a MetaHuman's look (identity " + std::to_string(L.mh) + " " + g_mh_names[L.mh] + ") on build " + std::to_string(pbuild) + ": the outfit's body files are missing";
        else if (L.mh >= 0 && L.off_rule) {
            const mhp::Outfits& o = g_mh_cast[L.mh].outfits;
            why = g_mh_names[L.mh] + " in '" + (L.mh_fit > 0 && size_t(L.mh_fit) <= o.more.size() ? o.more[size_t(L.mh_fit) - 1].name : std::string("own")) + "' is not in the dress rules for '" + cn + "' (assets/people_mh/wear.txt)";
        }
        if (!why.empty()) {
            ++n_fault;
            if (n_said++ < 200) log::warnf("[castcheck] person %u (%s, seen at: %s): %s", person, dn, cn, why.c_str());
        } else if (static const bool all = std::getenv("VIBE_LOG_CAST") && std::atoi(std::getenv("VIBE_LOG_CAST")) > 1; all && L.mh >= 0) {      // VIBE_LOG_CAST=2: also a line for everybody drawn rightly (who wears what where)
            const mhp::Outfits& o = g_mh_cast[L.mh].outfits;
            log::infof("[castcheck] person %u (%s, seen at: %s): %s in '%s'", person, dn, cn, g_mh_names[L.mh].c_str(), L.mh_fit > 0 && size_t(L.mh_fit) <= o.more.size() ? o.more[size_t(L.mh_fit) - 1].name.c_str() : "own");
        }
    }
    static uint32_t calls = 0;
    static int last_said = -1;
    if ((++calls & 0xFFFu) == 0 && n_drawn != last_said) { last_said = n_drawn; log::infof("[castcheck] %d people drawn so far, %d with a fault", n_drawn, n_fault); }
}

// (by where its hips are: the driver of a rival is a view beside the car, not one of the NPC world's seats)
bool BodySys::open_racer(glm::vec3& paint, glm::vec3& band) const {
    const auto* who = eng.mp_->draw;
    if (!eng.people_ || (who ? !who->seated || who->corpse : !eng.body_seated_)) return false;
    static const int kHips = body_bone("Hips");
    if (kHips < 0) return false;
    const glm::vec3 hips = glm::vec3((who ? who->model : eng.body_model_) * glm::vec4(eng.body_bones_[size_t(kHips)].head, 1.0f));
    for (const JeepState* c : eng.jeep_all_)
        if (c && c->posed && c->cup_bay >= 0 && northbank::entries[c->cup_bay].formula && glm::distance(hips, glm::vec3(c->st.body * glm::vec4(c->hip, 1.0f))) < 0.45f) {
            paint = northbank::entries[c->cup_bay].paint; band = northbank::entries[c->cup_bay].stripe;
            return true;
        }
    return false;
}

void BodySys::draw_player_body(
VkCommandBuffer cmd, const glm::mat4& vp, const glm::vec3& cam) {
    if (!eng.mp_->draw && !eng.body_drawn_) return;
    const int palette = eng.mp_->draw ? eng.mp_->draw->palette : eng.body_palette_;
    const int palette_prev = eng.mp_->draw ? eng.mp_->draw->palette_prev : eng.body_palette_prev_;
    if (palette < 0 || !eng.skin_pipeline()) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.skin_pipeline());
    // Which mesh: the player's own body is always the full one; others by their size on screen.
    static const int kForceMesh = std::getenv("VIBE_MESH_LOD") ? std::atoi(std::getenv("VIBE_MESH_LOD")) : -1;
    int lod = kForceMesh >= 0 ? kForceMesh : (eng.mp_->draw ? eng.mp_->draw->mesh_lod : 0);
    lod = glm::clamp(lod, 0, kBodyLods - 1);
    auto level = [&](const SkinMesh* set) -> const SkinMesh* {
        if (set->detail_slot && lod<=1) {
            auto& d=eng.people_->detail[set->detail_slot-1];
            d.used=glfwGetTime();
            if (!set->rest.vertex_buffer) {
                eng.people_->streaming=true;
                d.demand=std::max(d.demand,2-lod);
            }
        }
        const int chosen=startup::resident_level(set,kBodyLods,lod);
        return chosen<0 ? nullptr : set+chosen;
    };
    const SkinMesh* body = level(eng.body_lod_);
    // The head: on everybody but the player himself (who looks out of it).
    static const bool t_entry_cam = std::getenv("VIBE_TEST_ENTRY_CAM") != nullptr, t_ride_cam = std::getenv("VIBE_TEST_RIDE_CAM") != nullptr;   // (read once: this runs every frame)
    const SkinMesh* head = (eng.mp_->draw || eng.body_front_ || (eng.sys<CarSeatsSys>().car_entry_busy() ? t_entry_cam : (eng.body_seated_ && !eng.sys<CarSeatsSys>().jeep_cockpit() && !eng.sys<SpeedboatsSys>().boat_cockpit() && (eng.jeep_ride_ < 0 || t_ride_cam)))) ? level(eng.head_lod_) : nullptr;      // (and on the driver, seen from behind the car - not from his own seat)
    // PEOPLE (below): somebody of the NPC world is somebody - an outfit, a face, hair, headgear.
    const bool person = eng.mp_->draw && eng.mp_->draw->person != 0 && eng.people_ && eng.people_->ok;
    PersonLook look = person ? people_look(eng.mp_->draw->person, eng.mp_->draw->dress) : people_soldier_look();
    const SkinMesh* extra[2] = { nullptr, nullptr };
    uint32_t extra_from[2] = { 0, 0 }, extra_count[2] = { ~0u, ~0u };      // (which of its indices)
    bool others_hair = false;
    // A METAHUMAN (engine/mh_people.h): by the build it was posed on - somebody of the NPC world, a player who chose one,
    // the local player's own body (player_mh). Its body in its outfit, its head and its hair; the colours of its look.
    const int pbuild = eng.mp_->draw ? int(eng.mp_->draw->build) : eng.player_build_;
    const int mh = eng.people_ ? mh_of_build(pbuild) : -1;
    if (mh >= 0 && eng.people_->mh_ok[mh]) {
        if (!person) look = people_mh_player_look(mh, eng.mp_->draw ? int(eng.mp_->draw->outfit) : player_outfit_now());      // (a player: drawn at the soldier's size - the eyes at the camera; in the outfit he chose)
        // The portrait landmarks are in the export's metres. Send the actual
        // vertex scale to both shaders. Negative values identify special kit.
        if (look.row[4].w >= 0.f) look.row[4].w = eng.body_scale_;
        // Request only the worn outfit. Its default body is a fallback.
        const int outfit=look.mh==mh ? look.outfit : kOutfitTee;
        const SkinMesh* worn=level(eng.people_->bodies[pbuild][outfit]);
        if (!worn && outfit!=kOutfitTee) worn=level(eng.people_->bodies[pbuild][kOutfitTee]);
        if (const auto sits = lod < 2 ? eng.people_->cloth_loose.find(eng.people_->bodies[pbuild][outfit]) : eng.people_->cloth_loose.end(); sits != eng.people_->cloth_loose.end()) {
            look.row[0].x = sits->second.x; look.row[0].y = sits->second.y;      // (people.glsl people_folds)
        }
        if (worn) body=worn;
        const bool own_view = head == nullptr;      // (the player's own eyes: no head, no hair)
        head = own_view ? nullptr : level(eng.people_->mh_head[mh]);
        extra[0] = own_view ? nullptr : level(eng.people_->mh_hair[mh]);
        // Thin back cards lose scalp coverage before the face can drop a level.
        if (!own_view && look.female && lod > 0 && eng.people_->mh_hair[mh][lod-1].rest.vertex_buffer)
            extra[0] = &eng.people_->mh_hair[mh][lod-1];
        // (an outfit with a hat: the hair that is left under it - none where the hat covers it all)
        if (const int oi = look.mh == mh ? mh_outfit_of_slot(look.outfit) : 0; !own_view && oi >= 1 && size_t(oi - 1) < eng.people_->mh_rig[mh].outfits.more.size() &&
                                                                                 eng.people_->mh_rig[mh].outfits.more[size_t(oi - 1)].hat)
            if (const auto* covered = level(eng.people_->mh_hat_hair[mh][oi - 1])) extra[0] = covered;
        // ANOTHER'S HAIRCUT, A BEARD OR NONE (2027-01-01, engine/face_mix.h): a hair file's beard comes after the hair of the head, so
        // either is drawn without the other. From afar (level 2) the two are one blob of a few hundred triangles.
        if (!own_view && look.mh == mh && look.face && !look.hat && (look.hair_of != PersonLook::kOwnHair || look.shaved)) {
            const FaceMixSys& faces = eng.sys<FaceMixSys>();
            const SkinMesh* own_hair = extra[0];
            const int own_level = own_hair ? int(own_hair - eng.people_->mh_hair[mh]) : 2;
            if (look.hair_of >= 0) {
                const SkinMesh* set = eng.people_->mh_hair[look.hair_of], *cut = level(set);
                if (cut && look.female && lod > 0 && set[lod - 1].rest.vertex_buffer) cut = set + lod - 1;
                if (cut) { extra[0] = cut; extra_count[0] = std::min(cut->index_count, faces.scalp(look.hair_of, int(cut - set))); others_hair = true; }
            } else if (look.hair_of == PersonLook::kCropped) extra[0] = nullptr;
            else if (own_hair) extra_count[0] = std::min(own_hair->index_count, faces.scalp(mh, own_level));      // (shaved)
            if (own_hair && extra[0] != own_hair && !look.shaved && own_level < 2)
                if (const uint32_t from = faces.scalp(mh, own_level); from < own_hair->index_count) { extra[1] = own_hair; extra_from[1] = from; extra_count[1] = own_hair->index_count - from; }
        }
        // (his own eyes, his first outfit: the body whose sleeves end short of the wrists. VIBE_NO_FP_BODY=1: the body everybody sees)
        static const bool kNoFpBody = std::getenv("VIBE_NO_FP_BODY") != nullptr;      // VIBE_NO_FP_BODY=1: the player's own view draws the body everybody sees, not the one with the sleeves' ends pulled back (mh_<who>_body_fp_lod0)
        if (fpbody::use_own_eyes_body(own_view, eng.mp_->draw != nullptr, eng.people_->mh_body_fp[mh].index_count != 0, look.mh == mh && look.outfit != kOutfitTee, kNoFpBody)) body = &eng.people_->mh_body_fp[mh];      // (engine/fp_body.h: one rule, tested)
    } else if (person) {
        // (the build its pose was put on: the same choice, made when it was posed)
        const int build = eng.mp_->draw->build;
        if (build > 0 || look.outfit > 0) if (const SkinMesh* b = level(eng.people_->bodies[build][look.outfit])) body = b;
        if (const SkinMesh* h = level(eng.people_->heads[look.head])) head = h;
        if (look.hair) extra[0] = level(eng.people_->hair[look.head]);
        if (look.gear == 1) extra[1] = level(eng.people_->helmet);
        else if (look.gear == 2) extra[1] = level(eng.people_->cap[look.head]);
    }
    if (!body) return;
    // A RACE DRIVER (2026-12-30): whoever sits in an open race car has a full-face helmet on, in the car's colours, no hair round it,
    // and gloves and an overall over his clothes (people.glsl people_race_wear). The helmet hangs on a row of its own, the head's moved
    // onto this build's head joint; the two colours take the places of the hair's and the eyes' in the look block (nothing of those is seen).
    static_assert(kHelmetRow == startup::kOwnRow * 3u && startup::kOwnRow < sway::kFirstRow, "the helmet's row is before the cloth's");
    if (eng.body_palette_map_) eng.body_palette_map_[size_t(palette) + kRaceRow] = glm::vec4(0.0f);
    if (glm::vec3 paint, band; eng.body_palette_map_ && open_racer(paint, band)) {
        static const int kHead = body_bone("Head"), kWrist = body_bone("LeftHand"), kElbow = body_bone("LeftForeArm");
        const auto joints = eng.people_->rest_of(pbuild);
        auto rest = [&](int b) { return size_t(b) < joints.size() ? joints[size_t(b)] : eng.body_bones_[size_t(b)].head; };
        glm::vec4* rows = eng.body_palette_map_ + size_t(palette);
        if (kHead >= 0 && kWrist >= 0 && kElbow >= 0) {
            rows[kRaceRow] = glm::vec4(rest(kWrist), 1.0f);
            rows[kRaceRow + 1] = glm::vec4(glm::normalize(rest(kWrist) - rest(kElbow)), rest(kHead).y);
            look.row[1] = glm::vec4(paint, look.row[1].w); look.row[5] = glm::vec4(band, look.row[5].w);
        }
        if (const SkinMesh* on = head ? level(eng.people_->race_helmet) : nullptr; on && kHead >= 0) {
            const glm::vec3 at = rest(kHead);
            for (int r = 0; r < 3; ++r) { const glm::vec4 h = rows[kHead * 3 + r]; rows[kHelmetRow + r] = glm::vec4(glm::vec3(h), glm::dot(glm::vec3(h), at) + h.w); }
            extra[0] = nullptr; extra[1] = on; extra_from[1] = 0; extra_count[1] = ~0u;
        }
    }
    const int piece = eng.mp_->draw ? eng.mp_->draw->piece_drawn : 0;      // (a limb that came off, people/gore.cpp: the body's mesh alone)
    if (piece) { head = nullptr; extra[0] = extra[1] = nullptr; }
    const bool cap=!piece && eng.mp_->draw && eng.mp_->draw->corpse && eng.mp_->draw->head_damage.gone();
    if (cap) extra[0]=extra[1]=nullptr;
    if (person) people_check(eng.mp_->draw->person, eng.mp_->draw->dress, look, pbuild);
    // the look block: six rows after the bones in this character's region (shaders/people.glsl)
    if (eng.body_palette_map_) std::memcpy(eng.body_palette_map_ + size_t(palette) + kLookRow, look.row, sizeof(look.row));
    if (eng.body_palette_map_) eng.body_palette_map_[size_t(palette) + kFaceMixRow] = mh >= 0 ? eng.sys<FaceMixSys>().row(mh, look, lod) : glm::vec4(0.0f);
    // its wounds (avatar_wound): where each is now - its bone's row of this pose - and how old
    static_assert(kWoundRow + 6 <= kSkinBones * 3, "the palette region holds the wounds");
    if (eng.body_palette_map_) {
        glm::vec4 w[kBodyWounds*2];
        const bool fallen=eng.mp_->draw && eng.mp_->draw->corpse;
        for (glm::vec4& x : w) x = glm::vec4(0.0f, 0.0f, 0.0f, -1.0f);
        if (eng.mp_->draw) {
            const double now = now_ms() * 0.001;
            for (size_t k = 0; k < (fallen ? kBodyWounds : 3u); ++k) {
                const MpAvatar::Wound& wd = eng.mp_->draw->wounds[k];
                if (wd.bone < 0 || size_t(wd.bone) >= eng.body_bones_.size()) continue;
                const glm::vec4* r = eng.body_palette_map_ + size_t(palette) + size_t(wd.bone) * 3;
                const glm::vec3 c(glm::dot(glm::vec3(r[0]), wd.c) + r[0].w, glm::dot(glm::vec3(r[1]), wd.c) + r[1].w, glm::dot(glm::vec3(r[2]), wd.c) + r[2].w);
                const glm::vec3 n(glm::dot(glm::vec3(r[0]), wd.n), glm::dot(glm::vec3(r[1]), wd.n), glm::dot(glm::vec3(r[2]), wd.n));
                // (the way its blood runs: down as the body is now, slower to follow the longer it has bled - packed over the age, people.glsl)
                const float age = float(std::clamp(now - wd.born, 0.0, 1000.0));
                const glm::mat3 R(glm::vec3(r[0].x, r[1].x, r[2].x), glm::vec3(r[0].y, r[1].y, r[2].y), glm::vec3(r[0].z, r[1].z, r[2].z));
                const glm::vec3 fall = glm::transpose(R) * (glm::transpose(glm::mat3(eng.mp_->draw->model)) * glm::vec3(0.0f, -1.0f, 0.0f));
                const float follow = wd.run_age > 0.0f ? std::clamp((age - wd.run_age) * 1.6f / (1.0f + age), 0.0f, 1.0f) : 1.0f;
                wd.run = glm::mix(wd.run, fall, follow); wd.run_age = std::max(age, 1e-3f);
                glm::vec3 t = R * wd.run;
                t /= std::max(std::abs(t.x) + std::abs(t.y) + std::abs(t.z), 1e-5f);
                glm::vec2 o(t.x, t.y);
                if (t.z < 0.0f) o = (1.0f - glm::abs(glm::vec2(t.y, t.x))) * glm::vec2(t.x < 0.0f ? -1.0f : 1.0f, t.y < 0.0f ? -1.0f : 1.0f);
                const glm::vec2 u = glm::floor(glm::clamp(o * 0.5f + 0.5f, 0.0f, 1.0f) * 31.0f + 0.5f);
                w[k * 2] = glm::vec4(c, (u.x + 32.0f * u.y) * 1024.0f + age);
                w[k * 2 + 1] = glm::vec4(n, wd.size);
            }
        }
        if (fallen) eng.sys<InjurySys>().gore_stumps(*eng.mp_->draw, w, int(kBodyWounds));
        auto* rows=eng.body_palette_map_+size_t(palette);
        std::memcpy(rows+kWoundRow,w,6*sizeof(*w));
        // Extra slots follow all bones including cloth and hair chains.
        if (fallen) std::memcpy(rows+kSkinBones*3,w+6,sizeof(w)-6*sizeof(*w));
    }
    // (k: which of the body's meshes - another body's draw is indirect when the people's occlusion
    //  test has a slot for it this frame: chr_occl.cpp, 0 instances when hidden)
    // THE LEVEL OF DETAIL BY THE SIZE ON THE SCREEN (2027-01-02, engine/skin_lod.h): the coarsest list whose error is under 0.6 of a pixel where he stands.
    static const bool kNoLods = std::getenv("VIBE_NO_SKIN_LOD") != nullptr || kForceMesh >= 0;      // VIBE_NO_SKIN_LOD=1: people drawn with all of their mesh, as before 2027-01-02 (to compare)
    static const float kLodPx = std::getenv("VIBE_SKIN_LOD_PX") ? float(std::atof(std::getenv("VIBE_SKIN_LOD_PX"))) : skinlod::kPx;      // VIBE_SKIN_LOD_PX=<px>: the error a person's level of detail may make on the screen (default 0.6)
    const float px_m = !kNoLods && eng.mp_->draw ? 0.5f * float(eng.swapchain_extent_.height) * std::abs(eng.current_frame_view_.proj[1][1]) /
                                                       std::max(glm::distance(eng.mp_->draw->eye, eng.current_frame_view_.eye_pos) - 0.35f, 0.1f) : 0.0f;
    auto draw_mesh = [&](const SkinMesh& m, uint32_t k = 4u, uint32_t from = 0u, uint32_t most = ~0u, bool written = false) {
        uint32_t count = std::min(m.index_count - from, most);
        if (!count) return;
        if (const int lv = px_m > 0.0f && !(written && m.lod.copies) ? skinlod::pick(m.lod.error, m.lod.levels, px_m, k == 1u ? kLodPx * skinlod::kHeadPart : kLodPx) : -1; lv >= 0) {      // (written: the face shapes wrote its points - only the file's)
            if (from == 0u && count == m.index_count) { from = m.lod.first[lv]; count = m.lod.count[lv]; }
            else if (from == 0u && count == m.lod.split) { from = m.lod.first[lv]; count = m.lod.before[lv]; }
            else if (from == m.lod.split && from + count == m.index_count) { from = m.lod.first[lv] + m.lod.before[lv]; count = m.lod.count[lv] - m.lod.before[lv]; }
            if (!count) return;
        }
        const VkBuffer streams[2] = { m.rest.vertex_buffer, m.skin.vertex_buffer };
        const VkDeviceSize offs[2] = { 0, 0 };
        vkCmdBindVertexBuffers(cmd, 0, 2, streams, offs);
        vkCmdBindIndexBuffer(cmd, m.rest.index_buffer, VkDeviceSize(from) * 4, VK_INDEX_TYPE_UINT32);
        if (!eng.chr_occl_draw(cmd, eng.mp_->draw, k, count))
            vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
    };
    PushConstants pc{};
    // (somebody taller or broader than the soldier: the whole body, from the feet)
    // (a body that fell has the build in its pose already: corpse_spawn)
    const bool built_in = eng.mp_->draw && eng.mp_->draw->corpse;
    const glm::mat4 build = built_in ? glm::mat4(1.0f) : glm::scale(glm::mat4(1.0f), glm::vec3(look.width, look.height, look.width));
    const glm::mat4 bm = (eng.mp_->draw ? eng.mp_->draw->model : eng.body_model_) * build;
    // `vp` is relative to `cam` (draw_viewmodel): so is the matrix it multiplies; the lighting keeps the world one.
    glm::mat4 bm_rel = bm;
    bm_rel[3] = glm::vec4(glm::vec3(bm[3]) - cam, 1.0f);
    pc.mvp = vp * bm_rel;
    pc.model = bm;
    pc.prev_mvp = pc.mvp;                  // rides on the camera: no motion vectors
    if (eng.mp_->draw) {
        // Another player: a real object in the world, with real motion.
        if (eng.prev_view_proj_valid_) {
            pc.prev_mvp = eng.prev_view_proj_ * eng.mp_->draw->prev_model * build;
            // (2026-12-12: where it WAS on the screen, made as it was drawn then - relative to last frame's eye, state/rel_view.h.
            //  The line above lets the eye's and the body's kilometres cancel in floats: up to a pixel off, another way every
            //  frame - seen from a metre in the moving bus the upscaler never settled, the skin and the cloth stayed grainy)
            const RelView& rv = rel_view(uint64_t(eng.frame_number_), eng.current_frame_view_.proj, eng.current_frame_view_.view, eng.current_frame_view_.inv_view, eng.current_frame_view_.eye_pos, eng.sys<StorySys>().story_active());
            if (rv.prev_ok && vp == rv.vp && cam == rv.cam) {
                glm::mat4 pm = eng.mp_->draw->prev_model * build;
                pm[3] = glm::vec4(glm::vec3(pm[3]) - rv.prev_cam, 1.0f);
                pc.prev_mvp = rv.prev_vp * pm;
            }
        }
    } else {
        pc.prev_mvp = eng.current_frame_view_.camera_fixed_previous(pc.mvp);
    }
    pc.color = glm::vec4(1.0f);
    pc.emissive = glm::vec4(0.0f);
    // albedo = the soldier atlas, sampled with the mesh UVs (marker -8, cube.frag)
    // (.z: this character's first palette row - the fragment finds its look block there)
    // Stay inside the neutral (-.5, .5) texture flags range. All skinned parts
    // including the face and hair share the same rest-space scorch pattern.
    pc.tex_params = glm::vec4(float(kTexSoldier), -8.0f, float(palette), built_in ? -.125f - .25f * eng.mp_->draw->cabin_char : 0.f);
    // .y: first palette row; .z: 1 + last frame's (cube_skin.vert: the limbs' own motion)
    // (.x: the face's expression, packed and NEGATIVE - cube_skin.vert shapes the mouth, the cheeks and the brows by it; 0 = none)
    pc.grass_params = glm::vec4(eng.mp_->draw && mh < 0 ? -eng.mp_->draw->face_pack : 0.0f,      // (a MetaHuman: no hand-made pushes - other landmarks; its jaw and lids are joints)
                                 float(palette), palette_prev >= 0 ? float(palette_prev + 1) : 0.0f, 0.0f);
    if (cap) pc.grass_params.x=float(body_bone("Head")+1);
    // (his clothes simulated on the card, people/drape_people.cpp: .w says where how far they are from this pose)
    // WHOSE PROGRAM (2027-01-02, shaders/people.frag): a whole, living person of the cast by the people's own; under kFarPx pixels a metre by its simpler
    // build. By the large one (cube_gbuf_skin) only who has something on him that it alone draws: a wound, soot, race gear, a stump.
    static const bool kOneProgram = std::getenv("VIBE_ONE_PEOPLE_PROGRAM") != nullptr;      // VIBE_ONE_PEOPLE_PROGRAM=1: everybody by the large program, as before 2027-01-02 (to compare)
    static const float kFarPx = std::getenv("VIBE_FAR_PEOPLE_PX") ? float(std::atof(std::getenv("VIBE_FAR_PEOPLE_PX"))) : 90.0f;      // VIBE_FAR_PEOPLE_PX=<px a metre>: who is drawn by the simpler one (90)
    bool own = !kOneProgram && mh >= 0 && eng.people_->mh_ok[mh] && !piece && !cap && !built_in && eng.pipeline_people_[0] && eng.skin_pipeline() == eng.pipeline_skin_gbuf_ &&
               !(eng.body_palette_map_ && eng.body_palette_map_[size_t(palette) + kRaceRow].w > 0.5f);
    if (own && eng.mp_->draw) for (const auto& w : eng.mp_->draw->wounds) own &= w.bone < 0;
    // (a full-detail head among the nearest faces: its face shapes - .w = 1 + its first vec4 in the shapes' output; face_morph.cpp)
    // (the player's own head, seen in a talk: it speaks - its slot goes by kOwnFaceId, people/face_morph.cpp)
    const uint32_t face_id = eng.mp_->draw ? (eng.mp_->draw->own ? kOwnFaceId : (person ? eng.mp_->draw->id : 0u)) : 0u;
    const float fm_w = (face_id && head && !cap) ? eng.sys<FacesSys>().face_morph_gp_w(face_id, head) : 0.0f;      // (an old head's level 0; a MetaHuman's level 0 or 1)
    // (whose face has its shapes this frame, the nearest eight, is no small figure: without them a brow is smooth and the lips stand open)
    const bool simple = own && px_m > 0.0f && px_m < kFarPx && fm_w == 0.0f && eng.pipeline_people_[1];
    if (own) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_people_[simple ? 1 : 0]);
    pc.grass_params.w = mh >= 0 && !piece && !simple ? eng.sys<DrapeSys>().drawn(eng.mp_->draw, body) : 0.0f;
    vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    draw_mesh(*body, piece ? 4u : 0u);
    if (pc.grass_params.w > 0.0f) { pc.grass_params.w = 0.0f; vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); }
    if (cap && head) {
        pc.tex_params.w=-.45f;
        pc.grass_params.x=0.f;
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
    }
    if (fm_w > 0.0f) { pc.grass_params.w = fm_w; vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); }
    if (head) draw_mesh(*head, 1u);
    if (fm_w > 0.0f) { pc.grass_params.w = 0.0f; vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); }
    // (a shaped MetaHuman's facial hair follows its face: the hair draw reads the head's deltas at the skin its cards grow from)
    for (uint32_t xi = 0; xi < 2; ++xi) {
        if (!extra[xi]) continue;
        const float hair_w = fm_w > 0.0f && mh >= 0 ? eng.sys<FacesSys>().face_morph_gp_w(face_id, extra[xi]) : 0.0f;
        const bool others = xi == 0 && others_hair;      // (cube_skin.vert: from the head it was made for onto this one)
        if (hair_w > 0.0f || others) { pc.grass_params.w = hair_w; pc.color.a = others ? 2.0f : 1.0f; vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); }
        draw_mesh(*extra[xi], 2u + xi, extra_from[xi], extra_count[xi], hair_w > 0.0f);
        if (hair_w > 0.0f || others) { pc.grass_params.w = 0.0f; pc.color.a = 1.0f; vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc); }
    }
    // Test hook: VIBE_BODY_CROWD=<n> draws the local body n more times in a block ahead
    // (the same pose): what n skinned characters cost the GPU (gpu-passes: w_viewmodel).
    static const int kCrowd = std::getenv("VIBE_BODY_CROWD") ? std::atoi(std::getenv("VIBE_BODY_CROWD")) : 0;
    if (kCrowd > 0 && !eng.mp_->draw) {
        const int side = int(std::ceil(std::sqrt(float(kCrowd))));
        for (int i = 0; i < kCrowd; ++i) {
            const glm::vec3 off = glm::vec3(bm * glm::vec4(float(i % side - side / 2) * 1.2f, 0.0f, -2.0f - float(i / side) * 1.2f, 0.0f));
            glm::mat4 m = bm, mr = bm_rel;
            m[3] += glm::vec4(off, 0.0f);
            mr[3] += glm::vec4(off, 0.0f);
            pc.mvp = vp * mr;
            pc.prev_mvp = pc.mvp;
            pc.model = m;
            vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof(PushConstants), &pc);
            draw_mesh(*body);
            if (head) draw_mesh(*head);
        }
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.world_pipeline());      // (the caller goes on with rigid parts)
}

// =====================================================================================
// PEOPLE. Everybody the NPC engine shows is somebody: an outfit, a face, a skin, hair, a beard,
// eyes, colours - all from the person's number (the same on every machine) and how the NPC
// engine has them dressed (npc::Dress). The meshes share the soldier's skeleton and atlas
// (tools/character/make_people.py); the colours are a block of six rows after the bones in the
// character's region of the bone palette (shaders/people.glsl). docs/ARCHITECTURE.md
// "People who look like people".
// =====================================================================================
namespace {

struct Rnd {
    uint64_t s;
    explicit Rnd(uint32_t seed) : s(uint64_t(seed) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    uint32_t next() { s += 0x9E3779B97F4A7C15ull; uint64_t z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return uint32_t((z ^ (z >> 31)) >> 32); }
    float uni() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * uni(); }
    int   pick(int n) { return int(next() % uint32_t(n)); }
    bool  chance(float p) { return uni() < p; }
};

// The faces (make_people.py FACES; 0 is the soldier's own) and how much melanin their origin has
// as a range: the skin is chosen in it, the hair and the eyes follow from it.
struct FaceDef { float m0, m1; bool old_skin; bool cards; float age; };
constexpr FaceDef kFaces[kPeopleHeads] = {
    { 0.00f, 0.20f, false, false, 0.3f },    // 0 the soldier (fair, young)
    { 0.70f, 0.98f, false, false, 0.3f },    // 1 of African origin
    { 0.02f, 0.25f, false, true,  0.6f },    // 2 forties, heavier
    { 0.18f, 0.38f, false, true,  0.25f },   // 3 of East Asian origin
    { 0.00f, 0.22f, true,  false, 1.0f },    // 4 near sixty
    { 0.35f, 0.65f, false, true,  0.45f },   // 5 of mixed origin
    { 0.00f, 0.18f, false, false, 0.1f },    // 6 very young
    { 0.30f, 0.62f, false, true,  0.55f },   // 7 South Asian / Middle Eastern
    { 0.00f, 0.22f, false, true,  0.30f },   // 8 a young woman, fair
    { 0.68f, 0.96f, false, true,  0.45f },   // 9 a woman of African origin
    { 0.16f, 0.36f, false, true,  0.25f },   // 10 a woman of East Asian origin
    { 0.00f, 0.20f, false, true,  0.25f },   // 11 a young woman, fair, long hair
    { 0.25f, 0.55f, false, true,  0.35f },   // 12 a woman of mixed origin, a braid
};

glm::vec3 skin_tone(float m, Rnd& r) {
    // linear albedo along the range of real skin, from very fair to very dark, a little warmer
    // or cooler from one person to the next.
    // (2026-11-27: the hue of real skin is 15 - 20 degrees in sRGB at every depth of tone - green
    //  and blue lie close together, well under red (a colour checker's light skin 194 150 130,
    //  dark skin 115 82 68: 18-19 degrees). The tones were 0.80 0.60 0.49 / 0.45 0.28 0.17 /
    //  0.12 0.065 0.042: 23, 28 and 22 degrees - too much green against blue, which is orange.
    //  The same brightness, the hue of real skin; the warmth range no longer leans warm.)
    const glm::vec3 fair(0.78f, 0.52f, 0.42f), mid(0.47f, 0.245f, 0.17f), dark(0.12f, 0.062f, 0.045f);
    glm::vec3 c = m < 0.5f ? glm::mix(fair, mid, m * 2.0f) : glm::mix(mid, dark, (m - 0.5f) * 2.0f);
    const float warm = r.range(-0.045f, 0.045f);
    c *= glm::vec3(1.0f + warm, 1.0f, 1.0f - warm * 1.5f);
    return c;
}

}  // namespace

PersonLook people_soldier_look() {
    PersonLook L;
    // (the young skin texture's own mean was used here, 0.877 0.661 0.538 (make_people.py log): 23
    //  degrees, orange - now a fair skin at the hue of real skin, see skin_tone)
    L.row[0] = glm::vec4(0.80f, 0.55f, 0.45f, 0.0f);
    L.row[1] = glm::vec4(0.035f, 0.022f, 0.014f, 0.5f);        // dark brown, cropped
    L.row[2] = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
    L.row[3] = glm::vec4(0.11f, 0.12f, 0.06f, 0.0f);
    L.row[4] = glm::vec4(0.06f, 0.06f, 0.05f, 0.25f);
    L.row[5] = glm::vec4(0.10f, 0.16f, 0.26f, 0.0f);
    return L;
}

PersonLook people_mh_player_look(int mh, int outfit) {
    PersonLook L = people_soldier_look();
    L.mh = mh;
    L.build = kBuildMh + mh;
    L.outfit = kOutfitTee;
    // VIBE_PLAYER_MH_OUTFIT=<k>: the player's MetaHuman body wears outfit k of its identity (pictures of an outfit on a body one can steer; its colours stay the player's)
    static const int kFit = std::getenv("VIBE_PLAYER_MH_OUTFIT") ? std::atoi(std::getenv("VIBE_PLAYER_MH_OUTFIT")) : 0;
    const int fit = outfit > 0 ? outfit : kFit;      // (a chosen outfit - player_outfit_set, a story's `outfit`, the wire's - before the test hook's)
    bool belt = false;
    if (fit > 0 && mh >= 0 && mh < kMhIds && g_mh_live[mh] && size_t(fit) <= g_mh_cast[mh].outfits.more.size() && g_mh_cast[mh].outfits.more[size_t(fit) - 1].weight > 0.0f) {
        L.outfit = mh_outfit_slot(fit);
        belt = g_mh_cast[mh].outfits.more[size_t(fit) - 1].belt;
    }
    L.hair = true;
    L.female = mh >= 0 && mh < kMhIds && g_mh_live[mh] ? g_mh_cast[mh].female : mh == 1;
    L.row[0] = glm::vec4(0.0f, 0.0f, 0.0f, float(mh >= 0 && mh < kMhIds ? g_mh_tile[mh] : mh));          // (the identity: people.glsl people_mh_surface)
    L.row[1] = mh >= 0 && mh < kMhIds && g_mh_live[mh] ? glm::vec4(g_mh_cast[mh].hair, 1.0f) : glm::vec4(0.035f, 0.022f, 0.014f, 1.0f);
    L.row[2] = glm::vec4(0.20f, 0.20f, 0.21f, 0.0f);
    L.row[3] = mh == 1 ? glm::vec4(0.78f, 0.78f, 0.75f, 0.0f) : glm::vec4(0.12f, 0.13f, 0.07f, 0.0f);      // (her T-shirt white, his olive)
    L.row[4] = mh == 1 ? glm::vec4(0.04f, 0.06f, 0.16f, 0.0f) : glm::vec4(0.30f, 0.26f, 0.17f, 0.0f);      // (her shorts navy, his khaki)
    if (belt) L.row[3].w = -4.0f;      // (the outfit's "belt 1": a web belt round the waist - people.glsl people_mh_surface, 2026-12-11 "uniform")
    return L;
}

static PersonLook base_people_look(uint32_t person, uint8_t dress) {
    Rnd r(person * 2654435761u ^ 0x5bd1e995u);
    PersonLook L;
    // ---- the face, the skin
    // (WOMEN, 2026-11-29: chosen by a hash of their own - the draws below are what they were, so
    //  every man is who he was. 2026-11-30: more of them where people work at desks and in the
    //  station and the diner - half and more - and fewer under arms.)
    const npc::Dress d = npc::Dress(dress & 7u);
    // (a beach DAY guest - not the staff (bit 7), not the bar's (bit 3) - on his way home: the street's clothes; engine/beach_dress.h)
    const bool homeward = (dress & kDressStreet) && d == npc::Dress::Beach && (((person - 1u) & 0x88u) == 0u);
    const uint32_t women_pc = d == npc::Dress::Office ? 58u : d == npc::Dress::Civilian ? 48u : d == npc::Dress::Soldier ? 18u : d == npc::Dress::Beach ? 50u : 28u;
    const bool general = (dress & kDressGeneral) != 0;
    L.female = !general && ((person * 2246822519u) >> 13) % 100u < women_pc;
    // (the beach bar's bartender is a woman: she has lines - levels/city/world/tideline.dialog, people/talk.cpp. Bits 7 + 3 of the look byte)
    if (d == npc::Dress::Beach && (((person - 1u) & 0x88u) == 0x88u)) L.female = true;
    L.head = r.pick(kPeopleFirstWoman);
    if (L.female) L.head = kPeopleFirstWoman + int(((person * 3266489917u) >> 11) % uint32_t(kPeopleHeads - kPeopleFirstWoman));
    // VIBE_PEOPLE_HEAD=<n>: every woman (n from the first woman's face on) or every man has face n -
    // captures of one face's hair (e.g. 11: long hair, 12: a braid)
    if (static const int kHead = std::getenv("VIBE_PEOPLE_HEAD") ? std::atoi(std::getenv("VIBE_PEOPLE_HEAD")) : -1;
        kHead >= 0 && kHead < kPeopleHeads && L.female == (kHead >= kPeopleFirstWoman)) L.head = kHead;
    const FaceDef& f = kFaces[L.head];
    const float m = r.range(f.m0, f.m1);
    const glm::vec3 skin = skin_tone(m, r);
    const bool old = f.old_skin || (f.age > 0.5f && r.chance(0.4f));
    L.row[0] = glm::vec4(skin, old ? 1.0f : 0.0f);
    // ---- the hair: dark where the skin is dark; any natural colour on the fair; grey with age
    static const glm::vec3 kHair[6] = { { 0.012f, 0.010f, 0.009f }, { 0.035f, 0.022f, 0.014f }, { 0.09f, 0.055f, 0.03f },
                                        { 0.30f, 0.21f, 0.11f }, { 0.20f, 0.065f, 0.028f }, { 0.24f, 0.235f, 0.225f } };
    glm::vec3 hair = m > 0.45f ? kHair[r.chance(0.8f) ? 0 : 1] : kHair[r.pick(100) < 25 ? 1 : r.pick(100) < 40 ? 2 : r.pick(100) < 55 ? 0 : r.chance(0.7f) ? 3 : 4];
    if (f.age > 0.9f || (f.age > 0.5f && r.chance(0.3f))) hair = glm::mix(hair, kHair[5], f.age > 0.9f ? 0.85f : 0.45f);
    const bool military = d == npc::Dress::Soldier || d == npc::Dress::Garrison || (d == npc::Dress::Technician && r.chance(0.3f));
    // scalp: soldiers shaved, buzzed or cropped; civilians fuller (or cards, below)
    float scalp = military ? (r.chance(0.25f) ? 0.0f : r.chance(0.5f) ? 0.5f : 0.85f) : r.range(0.85f, 1.0f);
    if (f.age > 0.9f && r.chance(0.5f)) scalp = 0.0f;            // (the older man is bald or close to it)
    L.row[1] = glm::vec4(hair, scalp);
    // ---- the beard: soldiers at most stubble; others now and then a beard or a moustache
    float beard = 0.0f, mous = 0.0f, stubble = r.range(0.0f, 0.7f);
    if (!military) {
        const int b = r.pick(100);
        if (b < 22) beard = 1.0f; else if (b < 34) mous = 1.0f;
    }
    // ---- the outfit and the colours
    static const glm::vec3 kTops[10] = { { 0.70f, 0.70f, 0.68f }, { 0.25f, 0.25f, 0.25f }, { 0.03f, 0.05f, 0.12f }, { 0.35f, 0.04f, 0.04f },
                                         { 0.08f, 0.15f, 0.06f }, { 0.02f, 0.02f, 0.02f }, { 0.30f, 0.45f, 0.60f }, { 0.45f, 0.37f, 0.25f },
                                         { 0.45f, 0.30f, 0.05f }, { 0.12f, 0.20f, 0.30f } };
    static const glm::vec3 kJeans[5] = { { 0.06f, 0.09f, 0.18f }, { 0.12f, 0.17f, 0.28f }, { 0.03f, 0.04f, 0.07f }, { 0.02f, 0.02f, 0.02f }, { 0.30f, 0.25f, 0.15f } };
    static const glm::vec3 kMil[3] = { { 0.11f, 0.12f, 0.06f }, { 0.25f, 0.19f, 0.12f }, { 0.03f, 0.03f, 0.03f } };
    static const glm::vec3 kWork[4] = { { 0.05f, 0.10f, 0.25f }, { 0.60f, 0.20f, 0.02f }, { 0.12f, 0.13f, 0.07f }, { 0.20f, 0.20f, 0.21f } };
    static const glm::vec3 kJacket[5] = { { 0.03f, 0.04f, 0.09f }, { 0.18f, 0.18f, 0.18f }, { 0.40f, 0.33f, 0.22f }, { 0.12f, 0.13f, 0.07f }, { 0.02f, 0.02f, 0.02f } };
    static const glm::vec3 kTrousers[4] = { { 0.18f, 0.18f, 0.19f }, { 0.30f, 0.26f, 0.17f }, { 0.04f, 0.05f, 0.10f }, { 0.02f, 0.02f, 0.02f } };
    glm::vec3 top = kTops[r.pick(10)], bottom = kJeans[r.pick(5)];
    switch (d) {
    case npc::Dress::Soldier: L.outfit = 0; L.gear = 1; break;
    case npc::Dress::Garrison: L.outfit = r.chance(0.55f) ? 1 : 2; L.gear = r.chance(0.45f) ? 2 : 0; top = kMil[r.pick(3)]; break;
    case npc::Dress::Technician: L.outfit = r.chance(0.7f) ? 4 : 1; L.gear = r.chance(0.3f) ? 2 : 0; bottom = kWork[r.pick(4)]; break;
    case npc::Dress::Office: { const int o = r.pick(4); L.outfit = o < 2 ? 5 : o == 2 ? 3 : 2; if (L.outfit == 2) top = kMil[r.pick(3)]; break; }
    case npc::Dress::Medic: L.outfit = kOutfitCivil; L.gear = 0; break;      // (the colours and the bands: below)
    case npc::Dress::Worker: L.outfit = kOutfitCivil; L.gear = 1; break;     // (the quarry's: the helmet coloured as a hard hat, the colours and the bands: below)
    case npc::Dress::Beach: {        // (the beach, make_people.py "THE BEACH": swim shorts, bare-chested or with a T-shirt - see BEACH below for the staff)
        static const glm::vec3 kSummer[8] = { { 0.82f, 0.80f, 0.74f }, { 0.80f, 0.52f, 0.10f }, { 0.12f, 0.50f, 0.62f }, { 0.74f, 0.20f, 0.16f },
                                              { 0.70f, 0.66f, 0.30f }, { 0.20f, 0.42f, 0.24f }, { 0.78f, 0.44f, 0.50f }, { 0.30f, 0.40f, 0.70f } };
        static const glm::vec3 kTrunks[8] = { { 0.04f, 0.10f, 0.32f }, { 0.60f, 0.05f, 0.04f }, { 0.03f, 0.30f, 0.34f }, { 0.75f, 0.36f, 0.03f },
                                              { 0.03f, 0.03f, 0.035f }, { 0.10f, 0.34f, 0.12f }, { 0.55f, 0.50f, 0.36f }, { 0.36f, 0.08f, 0.30f } };
        if (homeward) { L.outfit = r.chance(0.6f) ? 3 : 5; break; }      // (on the way home: as a civilian)
        L.outfit = r.chance(0.62f) ? kOutfitSwim : kOutfitSwimTee; top = kSummer[r.pick(8)]; bottom = kTrunks[r.pick(8)];
        break; }
    default: L.outfit = r.chance(0.6f) ? 3 : 5; break;
    }
    if (L.outfit == 5) { top = kJacket[r.pick(5)]; bottom = kTrousers[r.pick(4)]; }
    if (general) {
        L.outfit = 5;
        L.gear = 0;
        top = bottom = glm::vec3(.029f, .039f, .064f);
    }
    // the unit's shade: woodland as painted, a little faded or darker from one issue to the next
    const float fade = r.range(-0.08f, 0.12f);
    L.row[2] = glm::vec4(glm::vec3(1.0f + fade, 1.0f + fade * 0.9f, 1.0f + fade * 0.6f), beard);
    L.row[3] = glm::vec4(top * r.range(0.85f, 1.15f), mous);
    L.row[4] = glm::vec4(bottom * r.range(0.85f, 1.15f), stubble);
    // ---- the eyes: brown where the skin is dark; blue, green, grey, hazel or brown on the fair
    static const glm::vec3 kEyes[5] = { { 0.10f, 0.05f, 0.025f }, { 0.10f, 0.17f, 0.32f }, { 0.10f, 0.16f, 0.07f }, { 0.18f, 0.20f, 0.22f }, { 0.16f, 0.11f, 0.04f } };
    const glm::vec3 eye = (m > 0.35f || r.chance(0.35f)) ? kEyes[0] : kEyes[r.pick(5)];
    L.row[5] = glm::vec4(eye, r.uni());
    // hair cards only where there is no headgear and the hair is not cropped
    // VIBE_PEOPLE_GEAR=<0 none, 1 helmet, 2 cap>: everybody wears that (test captures of the headgear's fit).
    static const int kGear = std::getenv("VIBE_PEOPLE_GEAR") ? std::atoi(std::getenv("VIBE_PEOPLE_GEAR")) : -1;
    if (kGear >= 0) L.gear = uint8_t(kGear);
    L.hair = f.cards && L.gear == 0 && !military;
    L.height = r.range(0.965f, 1.035f);
    L.width = L.height * r.range(0.97f, 1.05f);
    // ---- the build (2026-11-30; make_people.py BUILDS): the men's by a hash of their own (the
    //  draws above stay what they were). Mostly the average man (6): the soldier's own body is a
    //  bodybuilder's (muscle 0.78) - a third of those under arms, a few of the rest.
    const uint32_t hb = ((person * 0x9E3779B1u) ^ 0x7f4a7c15u) >> 7;
    if (!L.female) {
        const uint32_t b = hb % 100u;
        L.build = military ? (b < 12u ? 1 : b < 20u ? 2 : b < 67u ? 6 : 0) : (b < 22u ? 1 : b < 48u ? 2 : b < 94u ? 6 : 0);
        if (L.build == 2) L.width = L.height * r.range(0.99f, 1.04f);         // (the build is broad already)
        if (d == npc::Dress::Beach && L.build == 0) L.build = 6;              // (the beach outfits are made for the builds 1, 2 and 6)
    }
    if (L.female) {
        // no beard, a full head of hair - and her hair shows whatever she wears, unless it is a
        // helmet (no cap: it would stand in the hair); a woman's build, smaller than the men
        Rnd w(person * 0x85EBCA77u ^ 0xC2B2AE3Du);
        if (L.gear == 2) L.gear = 0;
        L.row[0].a = 2.0f;                       // her skin's texture (people.glsl)
        L.row[1].w = 1.0f; L.row[2].w = 0.0f; L.row[3].w = 0.0f; L.row[4].w = 0.0f;
        L.hair = L.gear == 0;
        const uint32_t b = hb % 100u;
        L.build = kBuildWoman + (b < 40u ? 0 : b < 75u ? 1 : 2);
        L.height *= w.range(0.915f, 0.945f);
        L.width = L.height * w.range(0.98f, 1.02f);
        // what she wears: the soldier's kit, the camouflage trousers and a T-shirt, the overalls;
        // in the offices mostly a blouse and a skirt; elsewhere jeans, shorts or a blouse
        static const glm::vec3 kBlouse[8] = { { 0.80f, 0.80f, 0.78f }, { 0.78f, 0.70f, 0.58f }, { 0.42f, 0.55f, 0.75f }, { 0.70f, 0.38f, 0.45f },
                                              { 0.03f, 0.03f, 0.035f }, { 0.30f, 0.04f, 0.07f }, { 0.04f, 0.06f, 0.16f }, { 0.20f, 0.36f, 0.30f } };
        static const glm::vec3 kSkirt[5] = { { 0.02f, 0.02f, 0.02f }, { 0.16f, 0.16f, 0.17f }, { 0.03f, 0.04f, 0.10f }, { 0.40f, 0.32f, 0.22f }, { 0.22f, 0.04f, 0.05f } };
        switch (d) {
        case npc::Dress::Soldier: L.outfit = kOutfitKit; break;
        case npc::Dress::Garrison: L.outfit = w.chance(0.3f) ? kOutfitKit : kOutfitTee; break;
        case npc::Dress::Technician: L.outfit = w.chance(0.7f) ? kOutfitWork : kOutfitTee; break;
        case npc::Dress::Office: L.outfit = w.chance(0.68f) ? kOutfitBlouse : kOutfitJeans; break;
        case npc::Dress::Medic: L.outfit = kOutfitJeans; break;
        case npc::Dress::Worker: L.outfit = kOutfitJeans; break;
        case npc::Dress::Beach: { const float o = w.uni();
            if (homeward) { L.outfit = o < 0.45f ? kOutfitJeans : o < 0.72f ? kOutfitBlouse : kOutfitShorts; break; }      // (on the way home: as a civilian)
            L.outfit = o < 0.46f ? kOutfitBikini : o < 0.76f ? kOutfitSwimsuit : o < 0.90f ? kOutfitShorts : kOutfitBlouse; break; }      // (the beach: a bikini, a swimsuit, shorts and a T-shirt, a summer dress)
        default:{ const float o = w.uni(); L.outfit = o < 0.45f ? kOutfitJeans : o < 0.72f ? kOutfitBlouse : kOutfitShorts; break; }
        }
        if (L.outfit == kOutfitBlouse) { L.row[3] = glm::vec4(kBlouse[w.pick(8)] * w.range(0.9f, 1.1f), 0.0f); L.row[4] = glm::vec4(kSkirt[w.pick(5)] * w.range(0.9f, 1.1f), 0.0f); }
        else if (L.outfit == kOutfitJeans || L.outfit == kOutfitShorts) {
            L.row[3] = glm::vec4(kTops[w.pick(10)] * w.range(0.85f, 1.15f), 0.0f);
            L.row[4] = glm::vec4(kJeans[w.pick(4)] * w.range(0.85f, 1.15f), 0.0f);
        }
        if (L.outfit == kOutfitBlouse) L.row[5].a = w.chance(0.8f) ? 0.0f : 1.0f;          // (black shoes, now and then brown)
        if (L.outfit == kOutfitBikini || L.outfit == kOutfitSwimsuit) {         // (swimwear: one bright colour, now and then briefs of another)
            static const glm::vec3 kSwim[10] = { { 0.70f, 0.04f, 0.05f }, { 0.03f, 0.03f, 0.035f }, { 0.04f, 0.12f, 0.40f }, { 0.02f, 0.38f, 0.40f }, { 0.80f, 0.42f, 0.04f },
                                                 { 0.75f, 0.74f, 0.70f }, { 0.60f, 0.10f, 0.32f }, { 0.12f, 0.40f, 0.14f }, { 0.78f, 0.62f, 0.08f }, { 0.34f, 0.12f, 0.46f } };
            const glm::vec3 c = kSwim[w.pick(10)] * w.range(0.9f, 1.1f);
            L.row[3] = glm::vec4(c, 0.0f); L.row[4] = glm::vec4(w.chance(0.75f) ? c : kSwim[w.pick(10)], 0.0f);
        }
    }
    // BEACH: THE STAFF (npc.cpp populate sets the bits of the look byte, which is the person's low byte: bit 7 = staff,
    // then bit 3 clear = the lifeguard - a yellow top over red shorts, a red swimsuit - and bit 3 set = the bartender -
    // a white shirt, dark trousers and a black apron; a white blouse and a black skirt).
    if (const uint8_t lk = uint8_t((person - 1u) & 0xFFu); d == npc::Dress::Beach && (lk & 0x80u)) {
        const bool bar = (lk & 0x08u) != 0;
        L.outfit = bar ? (L.female ? kOutfitBlouse : kOutfitBar) : (L.female ? kOutfitSwimsuit : kOutfitSwimTee);
        L.row[3] = glm::vec4(bar ? glm::vec3(0.78f, 0.78f, 0.75f) : L.female ? glm::vec3(0.66f, 0.03f, 0.03f) : glm::vec3(0.85f, 0.60f, 0.03f), L.row[3].w);
        L.row[4] = glm::vec4(bar ? glm::vec3(0.025f, 0.025f, 0.03f) : glm::vec3(0.66f, 0.03f, 0.03f), L.row[4].w);
        L.row[5].a = 0.0f;
    }
    // A PARAMEDIC (npc/medic.h): a high-vis yellow-green jacket, dark green trousers, black boots, no beard
    // over the collar; row 3's a = -1 tells shaders/people.glsl to lay reflective bands round the jacket
    // and the trousers (people_medic_bands).
    if (d == npc::Dress::Medic) {
        L.row[3] = glm::vec4(glm::vec3(0.50f, 0.66f, 0.03f) * r.range(0.95f, 1.05f), -1.0f);
        L.row[4] = glm::vec4(glm::vec3(0.035f, 0.11f, 0.05f) * r.range(0.9f, 1.1f), L.female ? 0.0f : L.row[4].w);
        L.row[5].a = 0.0f;
    }
    // A QUARRY WORKER (npc/quarry.h, the site's "dress worker"): a high-vis orange jacket with the bands, dark work
    // trousers, black boots; row 3's a = -2: the bands AND the helmet (region 8) as a white or yellow hard hat
    // (shaders/people.glsl people_medic_bands); row 2 says which.
    if (d == npc::Dress::Worker) {
        L.row[3] = glm::vec4(glm::vec3(0.88f, 0.30f, 0.02f) * r.range(0.95f, 1.05f), -2.0f);
        L.row[4] = glm::vec4(glm::vec3(0.03f, 0.04f, 0.07f) * r.range(0.9f, 1.1f), L.female ? 0.0f : L.row[4].w);
        L.row[2] = glm::vec4(r.chance(0.5f) ? glm::vec3(0.80f, 0.80f, 0.78f) : glm::vec3(0.82f, 0.62f, 0.04f), L.row[2].w);
        L.row[5].a = 0.0f;
    }
    // VIBE_PEOPLE_SCALP=<0..1>: every man's scalp hair that much (0 shaved), no hair cards (captures of a shaved head)
    if (static const char* sc = std::getenv("VIBE_PEOPLE_SCALP"); sc && !L.female) { L.row[1].w = float(std::atof(sc)); L.hair = false; }
    // VIBE_PEOPLE_OUTFIT=<n>[,<w>]: everybody who has outfit n (state/people.h kOutfit*: men 1-5, 9-11; women 0, 2, 4, 6-8, 12, 13) wears it - the women w if given (poke-through checks)
    static const int fo_m = std::getenv("VIBE_PEOPLE_OUTFIT") ? std::atoi(std::getenv("VIBE_PEOPLE_OUTFIT")) : -1;
    static const int fo_w = [] { const char* e = std::getenv("VIBE_PEOPLE_OUTFIT"); const char* c = e ? std::strchr(e, ',') : nullptr; return c ? std::atoi(c + 1) : (e ? std::atoi(e) : -1); }();
    if (const int fo = L.female ? fo_w : fo_m; fo >= 0 && fo < kPeopleOutfits) {
        const bool man_has = (fo >= kOutfitFatigues && fo <= kOutfitJacket) || (fo >= kOutfitSwim && fo <= kOutfitBar);
        const bool woman_has = fo == kOutfitKit || fo == kOutfitTee || fo == kOutfitWork || (fo >= kOutfitBlouse && fo <= kOutfitShorts) || fo >= kOutfitBikini;
        if (L.female ? woman_has : man_has) L.outfit = uint8_t(fo);
        if (!L.female && fo >= kOutfitSwim && L.build == 0) L.build = 6;          // (the beach outfits are made for the builds 1, 2 and 6)
    }
    // West Court uses the short-sleeve training cut on each build.
    const bool sport=(dress & kDressSport)!=0, court=sport && (dress & kDressCourt);
    if (sport) {
        // The base rigs have the same training shorts and shoes in every
        // size. Keep this look if the detailed sports wardrobe is absent.
        constexpr glm::vec3 shirts[]={{.045f,.32f,.48f},{.9f,.28f,.07f},{.85f,.88f,.82f},
            {.25f,.095f,.46f},{.055f,.44f,.24f},{.82f,.085f,.18f}};
        const glm::vec3 white(.81f,.83f,.8f), navy(.025f,.055f,.13f);
        const glm::vec3 colour=shirts[(hb>>4)%6];
        L.outfit=kOutfitShorts;
        if (!L.female && !L.build) L.build=6;
        L.gear=0;
        L.row[2]=glm::vec4(court ? colour : glm::mix(colour,white,.60f),L.row[2].w);
        L.row[3]=glm::vec4(court ? ((hb&1) ? white : navy) : colour,L.row[3].w);
        L.row[4]=glm::vec4(court && !(hb&1) ? white : navy,L.row[4].w);
        L.row[5].w=court ? 3.f : 2.f;
    }
    // METAHUMANS (2026-12-08; engine/mh_people.h - stage 3: the cast). Who is one is chosen by a hash of their own, as every
    // draw above (the same on every machine that has the files and the setting); which of the cast they are by another, among
    // the identities made for the place (assets/people_mh/cast.txt, each a rig's "places": the beach's guests and staff,
    // the street and the bar, the offices, the airfield) and of their sex. people_mh 1 (the default): everybody at the beach
    // and half the civilians, office people and technicians elsewhere; 2 all but uniforms; 0 nobody. Each wears the outfit
    // its identity was made in, the tinted garments in the colours drawn above; its own hair and its colour; drawn as tall
    // as it was made. Medics and quarry workers keep their uniforms (MakeHuman); soldiers: THE SOLDIERS, below. The bartender, whom the player
    // talks to, is her own identity (nadia, place "bartender") and nobody else's.
    // (2026-12-09, agent cast2 - the owner: "make all people have the new human models": with people_mh above 0 EVERYBODY is a
    //  MetaHuman when the cast has somebody for them - mode 1 no longer half the civilians, office people and technicians; the
    //  paramedics, the workers and the police in UNIFORMS of the cast (engine/mh_people.h pick_uniform). The MakeHuman body stays
    //  the fallback: people_mh 0, no files, or nobody in the cast for a job.)
    if (const int mode = g_mh_mode; mode > 0) {
        const uint32_t lk = (person - 1u) & 0xFFu;
        const bool staff = d == npc::Dress::Beach && (lk & 0x80u) != 0, talker = staff && (lk & 0x08u) != 0;
        const uint32_t place = d == npc::Dress::Beach ? (staff ? mhp::kBeachStaff : mhp::kBeach)
                             : d == npc::Dress::Office ? mhp::kOffice
                             : (d == npc::Dress::Technician || d == npc::Dress::Garrison) ? mhp::kTech : mhp::kCivil;
        // The bartender is the MetaHuman made for her (the identity with "places bartender", nadia) - the default since
        // 2026-12-08 (agent "nadia": her lip sync on the MetaHuman face).
        static const bool kMhBar = !std::getenv("VIBE_MH_BARTENDER") || std::atoi(std::getenv("VIBE_MH_BARTENDER")) != 0;      // VIBE_MH_BARTENDER=0: the bartender stays MakeHuman (by default she is her MetaHuman, nadia)
        const bool pick = talker ? kMhBar : true;
        const uint32_t hi = ((person * 0x27d4eb2fu) ^ 0x165667b1u) >> 11;
        int k = pick ? mhp::pick_identity(g_mh_cast, g_mh_live, talker ? mhp::kBartender : place, L.female, hi) : -1;
        if (k < 0 && pick && !talker && place == mhp::kBeachStaff) k = mhp::pick_identity(g_mh_cast, g_mh_live, mhp::kBeach, L.female, hi);
        if (k < 0 && pick && place != mhp::kCivil && place != mhp::kBeach && place != mhp::kBeachStaff)
            k = mhp::pick_identity(g_mh_cast, g_mh_live, mhp::kCivil, L.female, hi);      // (nobody made for the offices / the airfield: a civilian)
        // THE DRESS RULES (2026-12-10, agent "castfix"; engine/mh_people.h Ctx, assets/people_mh/wear.txt): where somebody is seen - the
        // beach by day, its bar at night, the street, an office, a technician's work, a shop's till - and with it who of the cast he
        // is AND which of that identity's outfits he wears: one row of the table by a hash of the person. A context the table has
        // no rows for is as before (the place's identities above, the outfits' weights below).
        // (a hiker: only of the NPC world's own people - a parked car's or a commuter's look byte is random bits - and not in other clothes)
        const bool hiker = dress == uint8_t(npc::Dress::Civilian) && npc::is_hiker(uint8_t(lk)) && ((person - 1u) >> 8) < uint32_t(npc::kMaxAgents) && (g_mh_wear.ruled & mhp::kCtxHike);
        const uint32_t ctx = sport ? (court ? mhp::kCtxTennis : mhp::kCtxGym)
                           : dress_is_hotel(dress) && (g_mh_wear.ruled & mhp::kCtxHotel) ? mhp::kCtxHotel
                           : dress_is_club(dress) && (g_mh_wear.ruled & mhp::kCtxClub) ? mhp::kCtxClub
                           : d == npc::Dress::Beach ? (staff ? 0u : (lk & 0x08u) ? mhp::kCtxBar : mhp::kCtxBeach)
                           : d == npc::Dress::Office ? (npc::is_shop_staff(uint8_t(lk)) ? mhp::kCtxShop : npc::is_house_staff(uint8_t(lk)) ? mhp::kCtxHouse : mhp::kCtxOffice)
                           : hiker ? mhp::kCtxHike
                           : d == npc::Dress::Technician ? mhp::kCtxTech : d == npc::Dress::Civilian ? mhp::kCtxStreet : 0u;
        int wear = -1;
        if (ctx && pick) {
            uint32_t hw = person * 0x27d4eb2fu; hw ^= hw >> 15; hw *= 0x85EBCA6Bu; hw ^= hw >> 13; hw *= 0xC2B2AE35u; hw ^= hw >> 16;
            wear = mhp::pick_wear(g_mh_wear, ctx, L.female, hw);
            if (sport && wear<0) return L;
            if (wear >= 0) { k = g_mh_wear.rows[size_t(wear)].id; L.female = g_mh_cast[k].female; }
            // (DRESSED FOR THE WAY HOME, engine/beach_dress.h: who she was on the sand, in her street row - or her bar row, or, with
            //  neither, somebody of the street; the change is made only out of sight)
            if (homeward && k >= 0) {
                if (const int hm = mhp::pick_home_wear(g_mh_wear, k, L.female, hw); hm >= 0) {
                    wear = hm; k = g_mh_wear.rows[size_t(hm)].id; L.female = g_mh_cast[k].female;
                }
            }
        }
        L.ctx = uint16_t(wear >= 0 ? g_mh_wear.rows[size_t(wear)].ctx : ctx);
        // THE SOLDIERS (2026-12-08; docs/ARCHITECTURE.md "MetaHuman soldiers"): a soldier is one of the identities made for the
        // place "army" (fatigues, vest and helmet in the body file), the garrison - and with it most of the service station's
        // guests, npc_impl.h dressed() - the same people off duty ("offduty"). Always, whatever the mode above 0. Without
        // those identities a soldier stays the MakeHuman one in his kit and the garrison is drawn as before.
        if (d == npc::Dress::Soldier || d == npc::Dress::Garrison) {
            const int ka = mhp::pick_identity(g_mh_cast, g_mh_live, d == npc::Dress::Soldier ? mhp::kArmy : mhp::kOffDuty, L.female, hi);
            k = ka >= 0 ? ka : d == npc::Dress::Soldier ? -1 : k;
        }
        // UNIFORMS (2026-12-09): a paramedic, a worker (the quarry, the road works, the race's pit), a police officer (npc.h is_police)
        // is one of the cast in the outfit made for that job, whatever the place's pick above; nobody for the job: a medic and a
        // worker stay the MakeHuman ones in their uniforms, an officer the garrison's.
        uint32_t job = d == npc::Dress::Medic ? mhp::kMedic : d == npc::Dress::Worker ? mhp::kWorker
                     : (d == npc::Dress::Garrison && npc::is_police(uint8_t(lk))) ? mhp::kPolice      // (the dress too: a car's driver carries the CAR's look byte - 8 of its 252 values read as police)
                     : (d == npc::Dress::Garrison && npc::is_pilot(uint8_t(lk))) ? mhp::kPilot : 0u;      // (2026-12-10, agent kit: the airfield's pilots - a white shirt with shoulder boards)
        // VIBE_MH_JOB=1: every civilian, office person, technician and garrison person wears a uniform - by turns a paramedic's, a
        // worker's, a police officer's (pictures of the uniforms without staging a call)
        if (static const bool kJobs = std::getenv("VIBE_MH_JOB") != nullptr; kJobs && !job &&
            (d == npc::Dress::Civilian || d == npc::Dress::Office || d == npc::Dress::Technician || d == npc::Dress::Garrison)) {
            static const uint32_t kJob[4] = { mhp::kMedic, mhp::kWorker, mhp::kPolice, mhp::kPilot };
            job = kJob[(person >> 8) % 4u];
        }
        int job_outfit = -1;
        if (job) {
            const mhp::UniformPick u = mhp::pick_uniform(g_mh_cast, g_mh_live, job, L.female, hi);
            wear = -1;      // (a uniform is the job's, whatever the place)
            if (u.id >= 0) { k = u.id; job_outfit = u.outfit; L.female = g_mh_cast[k].female; }
            else if (job == mhp::kPilot) {}      // (no pilot's outfit in the cast: the garrison off duty, as before)
            else if (job != mhp::kPolice) k = -1;
            // (2026-12-10, agent "cops"; the owner: "police men dressed as civilians and carrying guns") NO police uniform in the cast
            // (its files missing): an officer never keeps the garrison's off-duty pick above - civilian clothes with a rifle - but
            // is one of the soldiers in uniform; without those, the MakeHuman garrison body in fatigues (below).
            else {
                const int ka = mhp::pick_identity(g_mh_cast, g_mh_live, mhp::kArmy, L.female, hi);
                k = ka;
                if (ka >= 0) L.female = g_mh_cast[ka].female;
                else { L.outfit = L.female ? kOutfitKit : kOutfitFatigues; L.gear = 0; }
            }
        }
        // Cast by export name so reordered cast manifests keep the same faces.
        const bool escort = (dress & kDressEscort) != 0;
        if (general || escort) {
            const char* role = general ? "dominic" : lk == 1 ? "cole" : "brandt";
            if (general) k = -1; // Keep the tailored fallback if the export is absent.
            for (int i = 0; i < kMhIds; ++i) {
                if (!g_mh_live[i] || g_mh_names[i] != role) continue;
                k = i;
                L.female = g_mh_cast[i].female;
                wear = -1;
                job_outfit = -1;
                break;
            }
        }
        // VIBE_MH_ID=<identity>: every MetaHuman person is that one of the cast (the cast sheet's pictures)
        static const int kOnly = std::getenv("VIBE_MH_ID") ? std::atoi(std::getenv("VIBE_MH_ID")) : -1;
        if (k >= 0 && kOnly >= 0 && kOnly < kMhIds && g_mh_live[kOnly]) { if (k != kOnly) job_outfit = -1; k = kOnly; L.female = g_mh_cast[k].female; if (wear >= 0 && g_mh_wear.rows[size_t(wear)].id != k) wear = -1; }
        if (k >= 0 && g_mh_eye[k] > 0.0f) {
            Rnd v(person * 0x9E3779B1u ^ 0x68E31DA4u);
            L.mh = k;
            L.build = kBuildMh + k;
            // WHICH OF ITS OUTFITS (2026-12-09; engine/mh_people.h Outfits): by the outfits' weights and a hash of the person and the
            // identity. VIBE_MH_OUTFIT=<k>: everybody wears their identity's outfit k (0 its first) when it has one (pictures).
            static const int kFit = std::getenv("VIBE_MH_OUTFIT") ? std::atoi(std::getenv("VIBE_MH_OUTFIT")) : -1;      // VIBE_MH_OUTFIT=<k>: every MetaHuman wears outfit k of its identity (0 = the one it was made in) when it has that many
            const mhp::Outfits& fits = g_mh_cast[k].outfits;
            // (SCENES, 2026-12-09: the beach's guests by day - swimwear - and the bar's at night - a summer dress -: bit 3 of a guest's
            //  look byte, npc.cpp THE BEACH)
            const uint32_t scene = d == npc::Dress::Beach && !staff && !homeward ? ((lk & 0x08u) ? mhp::kAtBar : mhp::kAtDay) : 0u;
            int oi = mhp::pick_outfit(fits, ((person * 0x85EBCA6Bu) ^ (uint32_t(k) * 0xC2B2AE35u)) >> 9, scene);
            if (wear >= 0) oi = g_mh_wear.rows[size_t(wear)].outfit;      // (THE DRESS RULES: the row's)
            if (job_outfit > 0) oi = job_outfit;
            if (general || escort) oi = 0;
            if (kFit >= 0 && kFit <= int(fits.more.size()) && (kFit == 0 || fits.more[size_t(kFit) - 1].weight > 0.0f)) oi = kFit;
            if (wear >= 0 && oi != g_mh_wear.rows[size_t(wear)].outfit) wear = -1;      // (VIBE_MH_OUTFIT took another)
            L.outfit = mh_outfit_slot(oi);
            L.mh_fit = int8_t(oi);
            // (for the self-check, people_check: a context the table rules, drawn as a pair the table has not got - a forced identity or
            //  outfit, a job's uniform is no fault of the table's)
            L.off_rule = L.ctx && wear < 0 && !job && !mhp::wear_allows(g_mh_wear, L.ctx, k, oi);
            L.gear = 0;
            L.hair = true;
            // (on the player's ruler, an adult: engine/mh_people.h drawn_scale - was eye / 1.73, 7.5 % bigger than the player)
            static const bool kOldSize = std::getenv("VIBE_MH_OLD_SIZE") != nullptr;      // VIBE_MH_OLD_SIZE=1: MetaHumans drawn at eye / 1.73 of the soldier, as before 2026-12-09 (to compare)
            L.height = L.width = kOldSize ? g_mh_eye[k] / 1.73f : mhp::drawn_scale(g_mh_eye[k], g_mh_player_eye, game::Player::kBodyScale, game::Player::kBodyEyeHeight);
            L.row[0] = glm::vec4(0.0f, 0.0f, 0.0f, float(g_mh_tile[k]));   // (the identity: its tile of the skin atlas - people.glsl people_mh_surface)
            L.row[1] = glm::vec4(g_mh_cast[k].hair * v.range(0.9f, 1.1f), 1.0f);
            // A PERSON FROM MANY (2027-01-01, engine/face_mix.h; the owner: "randomized faces ... it's a bit too similar right now"): on this
            // body the skin and most of the face of another of the cast, the hair's colour that goes with it, somebody's haircut, a beard
            // or none. Not who is somebody: the General, his escort, the bartender.
            if (const FaceMixSys* mix = face_mix_live(); mix && !general && !escort && !talker) {
                L.hat = d == npc::Dress::Soldier || (oi > 0 && fits.more[size_t(oi) - 1].hat);
                if (facemix::Recipe r; mix->recipe(k, person, L.hat, r)) {
                    L.face = person;
                    if (const int s = mix->identity(r.skin); s >= 0 && s != k) {
                        L.row[0].w = float(g_mh_tile[s]);
                        L.row[1] = glm::vec4(g_mh_cast[s].hair * v.range(0.9f, 1.1f), 1.0f);
                    }
                    if (r.hair < 0) L.hair_of = (r.own >= 0 && mix->scalp(k, 0) > 0u) ? PersonLook::kCropped : PersonLook::kOwnHair;
                    else if (const int h = mix->identity(r.hair); h >= 0 && h != k && g_mh_live[h]) L.hair_of = int8_t(h);
                    L.shaved = !L.hat && !r.beard;
                    // (and a body of his own: engine/body_type.h)
                    const glm::vec3 h = glm::vec3(L.row[1]);
                    const float lum = glm::dot(h, glm::vec3(0.30f, 0.59f, 0.11f)), grey = glm::smoothstep(0.16f, 0.34f, lum) * (1.0f - glm::smoothstep(0.10f, 0.30f, (h.r - h.b) / std::max(h.r, 1e-3f)));
                    L.shape = bodytype::of(person, L.female, people_caps::g_mh_girth[k], grey,
                                           sport ? bodytype::Trade::Sport : d == npc::Dress::Soldier ? bodytype::Trade::Soldier : job == mhp::kPolice ? bodytype::Trade::Police
                                           : job == mhp::kWorker ? bodytype::Trade::Worker : d == npc::Dress::Beach ? bodytype::Trade::Beach : bodytype::Trade::Civilian);
                }
            }
            // HAIR ON HIS SKIN (2027-01-02, tools/character/head_maps.py): the shade under his beard and his haircut, and the paint of other hair off
            // (cube_skin.vert, people.glsl people_mh_surface). Under a hat: as the skin is painted.
            if (const FaceMixSys* mix = face_mix_live()) {
                const bool hat = L.hat || (oi > 0 && fits.more[size_t(oi) - 1].hat);
                L.row[0].w += mix->grown(int(L.row[0].w), L.shaved ? -1 : k, hat ? -1 : L.hair_of >= 0 ? L.hair_of : L.hair_of == PersonLook::kOwnHair && mix->scalp(k, 0) - 1u < ~1u ? k : FaceMixSys::kCut, person);      // (no cards of his own: cropped as well)
            }
            L.row[2] = glm::vec4(kTops[v.pick(10)] * v.range(0.85f, 1.15f), 0.0f);      // (a third colour: a jacket, an over-shirt)
            // (the reflective bands - people.glsl people_mh_surface, as the MakeHuman uniforms: -1 a paramedic, -2 a worker)
            L.row[3].w = job_outfit > 0 && job == mhp::kMedic ? -1.0f : job_outfit > 0 && job == mhp::kWorker ? -2.0f
                       : job_outfit > 0 && job == mhp::kPolice ? -3.0f : 0.0f;      // (-3: the police marks - people.glsl people_mh_surface, 2026-12-10 "cops")
            L.row[4].w = 0.0f;
            // (2026-12-08, mh4c: the tinted garments in colours made for them - cargo trousers khaki, olive, grey; a hoodie grey,
            //  navy, burgundy ... - the rig's "tint" lines, one each by a hash of the person and the identity: the same
            //  person drawn as another identity wears other colours. The beach's staff keep their uniform's colours.)
            // (a further outfit brings its own colours - the bar's white shirt and black apron are the outfit's, staff or not)
            if (!staff || oi > 0) {
                const uint32_t ht = (person * 0x2C1B3C6Du) ^ (uint32_t(k) * 0x297A2D39u) ^ (uint32_t(oi) * 0x9E3779B1u);
                for (int s = 0; s < 3; ++s) {
                    glm::vec4& row = L.row[s == 0 ? 3 : s == 1 ? 4 : 2];
                    const std::vector<glm::vec3>& cols = oi > 0 ? fits.more[size_t(oi) - 1].tint[s] : g_mh_cast[k].tint[s];
                    const glm::vec3 c = mhp::pick_tint(std::span<const glm::vec3>(cols), (ht >> (7 + 5 * s)) ^ (ht * uint32_t(s + 1)), glm::vec3(-1.0f));
                    if (c.x >= 0.0f) row = glm::vec4(c * v.range(0.9f, 1.1f), row.w);
                }
            }
            // (a soldier's shirt under the jacket: its collar had a passer-by's colour, white wedges on the camouflage)
            if (d == npc::Dress::Soldier || escort) L.row[3] = glm::vec4(0.085f, 0.085f, 0.048f, L.row[3].w);
            // (THE DRESS RULES: a row's own colours - the shops' staff shirt, a technician's overall blue - and its reflective bands)
            if (wear >= 0) {
                const mhp::Wear& wr = g_mh_wear.rows[size_t(wear)];
                for (int s = 0; s < 3; ++s) if (wr.has_tint[s]) { glm::vec4& row = L.row[s == 0 ? 3 : s == 1 ? 4 : 2]; row = glm::vec4(wr.tint[s] * v.range(0.95f, 1.05f), row.w); }
                if (wr.bands) L.row[3].w = wr.bands == 1 ? -1.0f : -2.0f;
                const auto face = mhp::portrait(person, glm::vec3(L.row[1]));
                L.row[0] = glm::vec4(face.shape, L.row[0].w);
                L.row[1] = glm::vec4(face.hair, 1.f + face.warmth);
                L.row[2].w = float(wr.fabric);
                L.row[5] = glm::vec4(wr.accent, face.freckles);      // (the shoes' colour is added below)
                if (sport) L.row[3].w=court ? 3.f : 2.f;
            }
            // EVERYBODY A FACE OF HIS OWN (2027-01-01, the owner: "different characters"): who wears a uniform had his identity's face as it was
            // made - three officers, four soldiers, the same one four times side by side. The same portrait as a passer-by's: the face's
            // shape, the skin's warmth, the hair; and everybody of the cast a build a little of his own. Not who is somebody: the
            // General, his escort, the bartender.
            if (wear < 0) L.row[5].w = 0.0f;      // (freckles: a portrait's)
            static const bool kOldCast = std::getenv("VIBE_OLD_CAST") != nullptr;      // VIBE_OLD_CAST=1: uniforms with the cast's own faces, one build an identity (to compare)
            if (!kOldCast && !general && !escort && !talker && !sport) {
                if (wear < 0) {
                    const auto face = mhp::portrait(person, glm::vec3(L.row[1]));
                    L.row[0] = glm::vec4(face.shape, L.row[0].w);
                    L.row[1] = glm::vec4(face.hair, 1.f + face.warmth);
                    L.row[5] = glm::vec4(glm::vec3(L.row[5]), face.freckles);
                }
                Rnd b(person * 0x6C8E9CF5u ^ 0x1F123BB5u);
                const float tall = b.range(-0.030f, 0.030f);
                L.height *= 1.0f + tall;
                L.width *= 1.0f + 0.5f * tall + b.range(-0.030f, 0.035f);
            }
            // (a worker of the road works, the quarry or the pit in the overall: its zip, pockets and patch as a technician's; a navy collar)
            if (job_outfit > 0 && job == mhp::kWorker && fits.more[size_t(job_outfit) - 1].name == "overall") {
                L.row[2].w = float(mhp::Fabric::Coverall);
                L.row[5] = glm::vec4(0.030f, 0.045f, 0.085f, 0.0f);
            }
            if (general) {
                L.row[2] = glm::vec4(.036f, .053f, .085f, 0.f);
                L.row[3] = glm::vec4(.85f, .82f, .75f, 0.f);
                L.row[4] = glm::vec4(glm::vec3(L.row[2]), -5.f); // General, including fixed-colour cloth
            }
            // (SHOES AND NAILS, shaders/people_shoes.glsl: twice their numbers over the freckles, which only a dressed row has)
            static const bool kOldShoes = std::getenv("VIBE_OLD_SHOES") != nullptr;      // VIBE_OLD_SHOES=1: everybody's shoes in the colours of their build (to compare)
            const uint32_t where = L.ctx ? L.ctx : d == npc::Dress::Beach ? uint32_t(mhp::kCtxBeach) : 0u;
            const bool uniform = job_outfit > 0 || staff || general || escort || d == npc::Dress::Soldier;      // (soldiers' boots came with a light grey sole)
            const int shoes = kOldShoes ? 0 : mhp::shoe_colour(person, where, uniform), nails = uniform && !kOldShoes ? mhp::kIssuedShoes : mhp::nail_polish(person, where, L.female, uniform);
            if (L.female && (where & mhp::kCtxBeach)) L.row[3] = glm::vec4(mhp::not_like_skin(glm::vec3(L.row[3])), L.row[3].w);
            L.row[5].w += 2.0f * float(shoes + 12 * (nails + 7 * (mhp::limb_hair(person, L.female) + 5 * mhp::swim(person, where, L.female))));
        }
    }
    return L;
}

static PersonLook work_out_look(uint32_t person,uint8_t dress) {
    if ((dress&kDressPitch)!=kDressPitch) return base_people_look(person,dress);
    auto L=base_people_look(person,uint8_t(npc::Dress::Civilian)|kDressSport|kDressCourt);
    const glm::vec3 white(.72f,.74f,.72f),navy(.012f,.026f,.069f);
    constexpr glm::vec3 shirts[]={{.72f,.026f,.012f},{.012f,.126f,.65f},{.78f,.51f,.012f},{.022f,.52f,.18f}};
    L.row[2]=glm::vec4(dress&2?navy:white,L.row[2].w);
    L.row[3]=glm::vec4(shirts[dress&3],L.row[3].w);
    L.row[4]=glm::vec4((dress&3)==0?white:navy,L.row[4].w);
    // Both rigs already have a short kit and a spare sports material tag.
    L.row[L.mh>=0?3:5].w=4.f;
    return L;
}

// WHO SOMEBODY IS, REMEMBERED (2027-01-02, the owner: "a ms is a ms"). All of the above - the draws by chance, the cast gone through, the
// dress rules' table - was worked out again every time anything asked, ten times and more a person a frame, and comes out the same: it
// hangs on his number, his dress and the cast. Each thread keeps what it has asked for. g_looks_from: forgotten when the cast changes
// (init_people, the setting); and everybody is worked out again every half a second, so that nothing can stay wrong.
PersonLook people_look(uint32_t person, uint8_t dress) {
    struct Kept { uint32_t person = 0, until = 0, from = 0; uint8_t dress = 0; PersonLook look; };
    constexpr uint32_t kKept = 1024;      // (a power of two)
    thread_local std::vector<Kept> kept;
    if (kept.empty()) kept.resize(kKept);
    const uint32_t now = g_looks_now.load(std::memory_order_relaxed), from = g_looks_from.load(std::memory_order_acquire);
    Kept& k = kept[((person * 2654435761u) ^ (uint32_t(dress) * 40503u)) >> 7 & (kKept - 1u)];
    if (k.person != person || k.dress != dress || k.from != from || now >= k.until) {
        k.look = work_out_look(person, dress);
        k.person = person; k.dress = dress; k.from = from; k.until = now + 24u + (person & 15u);
    }
    return k.look;
}

// Reconstruct only nearby candidates, from the exact skin palette that was
// displayed. Build-specific joints and the final height/width scale both matter.
bool BodySys::avatar_shape(const MpAvatar& a, bodyhit::Shape& shape) const {
    const size_t nb = eng.body_bones_.size();
    if (!nb || a.pose_rows.size() < nb*3) return false;
    glm::mat4 m = a.model;
    float width = 1.f;
    if (a.person && !a.corpse) {
        const auto look = people_look(a.person,a.dress);
        m = glm::scale(m,glm::vec3(look.width,look.height,look.width));
        width = look.width;
    }
    const auto* rest = a.build > 0 && a.build < kPeopleBuilds && eng.people_ &&
        eng.people_->build_joints[a.build].size() >= nb ? &eng.people_->build_joints[a.build] : nullptr;
    bool ok = true;
    auto joint = [&](const char* name, glm::vec3 offset = glm::vec3(0.f)) {
        const int i = body_bone(name);
        if (i < 0 || size_t(i) >= nb) { ok=false; return glm::vec3(0.f); }
        const glm::vec4 q((rest ? (*rest)[i] : eng.body_bones_[i].head)+offset,1.f);
        const auto* r = &a.pose_rows[i*3];
        return glm::vec3(m*glm::vec4(glm::dot(r[0],q),glm::dot(r[1],q),glm::dot(r[2],q),1.f));
    };
    bodyhit::Pose p;
    const auto skull = joint("Head");
    const auto centre = bodyhit::head_center(joint("LeftEye"),joint("RightEye"),joint("Head",{0,0,1})-skull);
    const auto up = joint("Head",{0,.034f,0})-skull;
    p.head = centre-up;
    p.crown = centre+up;
    p.neck = joint("Neck");
    p.pelvis = (joint("LeftUpLeg")+joint("RightUpLeg"))*.5f;
    p.width = std::clamp(width,.8f,1.25f);
    auto side = [&](bool right) {
        bodyhit::Side s;
        s.shoulder = joint(right ? "RightArm" : "LeftArm");
        s.elbow = joint(right ? "RightForeArm" : "LeftForeArm");
        s.wrist = joint(right ? "RightHand" : "LeftHand");
        s.fingers = glm::mix(s.wrist,joint(right ? "RightHandMiddle1" : "LeftHandMiddle1"),1.45f);
        s.hip = joint(right ? "RightUpLeg" : "LeftUpLeg");
        s.knee = joint(right ? "RightLeg" : "LeftLeg");
        s.ankle = joint(right ? "RightFoot" : "LeftFoot");
        s.toe = glm::mix(s.ankle,joint(right ? "RightToeBase" : "LeftToeBase"),1.2f);
        return s;
    };
    p.left = side(false);
    p.right = side(true);
    if (!ok || !(glm::distance(p.pelvis,p.neck) > .15f && glm::distance(p.neck,centre) < .48f)) return false;
    // Keep the chest volume below the jaw, including when bent forward.
    p.neck = glm::mix(p.neck,p.pelvis,.16f);
    shape.build(p);
    return true;
}

// Store the centre line in the struck bone's rest frame. This keeps the entry
// and exit on that limb when it crosses the torso or the body falls.
void BodySys::avatar_wound(MpAvatar& a, glm::vec3 hit, glm::vec3 dir, bodyhit::Site site, bool down, bool open) {
    const size_t nb = std::min<size_t>(eng.body_bones_.size(), kSkinBones);
    if (!nb || a.pose_rows.size() < nb * 3 || !(glm::dot(dir,dir)>1e-8f)) return;
    glm::mat4 bm = a.model;
    if (!a.corpse && a.person) { const PersonLook L = people_look(a.person, a.dress); bm = bm * glm::scale(glm::mat4(1.0f), glm::vec3(L.width, L.height, L.width)); }
    const glm::mat4 inv = glm::inverse(bm);
    const glm::vec3 q(inv * glm::vec4(hit, 1.0f)), d = glm::normalize(glm::mat3(inv) * dir);
    const std::vector<glm::vec3>* g = a.build > 0 && a.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[a.build].size() >= nb ? &eng.people_->build_joints[a.build] : nullptr;
    auto R_of = [&](size_t i) { const glm::vec4* r = &a.pose_rows[i * 3]; return glm::mat3(glm::vec3(r[0].x, r[1].x, r[2].x), glm::vec3(r[0].y, r[1].y, r[2].y), glm::vec3(r[0].z, r[1].z, r[2].z)); };
    auto T_of = [&](size_t i) { const glm::vec4* r = &a.pose_rows[i * 3]; return glm::vec3(r[0].w, r[1].w, r[2].w); };
    auto joint = [&](size_t i) { return R_of(i) * (g ? (*g)[i] : eng.body_bones_[i].head) + T_of(i); };
    int best = -1; float bd = 0.35f; glm::vec3 at(0.0f);
    for (size_t c = 0; c < nb; ++c) {
        const int p = eng.body_bones_[c].parent;
        if (p < 0) continue;
        const glm::vec3 s0 = joint(size_t(p)), s = joint(c) - s0;
        const float l2 = glm::dot(s, s);
        if (l2 < 0.03f * 0.03f) continue;
        // (the nearest points of the bullet's line and the bone's span)
        const glm::vec3 w0 = s0 - q;
        const float b = glm::dot(s, d), e = glm::dot(d, w0), den = l2 - b * b;
        float t = den > 1e-8f ? (b * e - glm::dot(s, w0)) / den : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        const glm::vec3 x = s0 + s * t;
        const glm::vec3 on = q + d * glm::dot(x - q, d);
        const float dd = glm::distance(x, on);
        if (dd < bd) { bd = dd; best = p; at = on; }      // (on the bullet's own line: the hole is shown along it)
    }
    // The nearest bone to the entire ray can be an unrelated limb behind
    // the actual contact. Prefer the selected part. Unzoned hits on a
    // ragdoll use the old nearest-span search.
    using bodyhit::Zone;
    const bool right = site.side() > 0;
    int anchor = -1;
    switch (site.zone) {
        case Zone::Head: anchor=body_bone("Head"); break;
        case Zone::Chest: anchor=body_bone("Spine2"); break;
        case Zone::Abdomen: anchor=body_bone("Spine"); break;
        case Zone::LeftArm: case Zone::RightArm: anchor=body_bone(right?"RightArm":"LeftArm"); break;
        case Zone::LeftForearm: case Zone::RightForearm: anchor=body_bone(right?"RightForeArm":"LeftForeArm"); break;
        case Zone::LeftHand: case Zone::RightHand: anchor=body_bone(right?"RightHand":"LeftHand"); break;
        case Zone::LeftThigh: case Zone::RightThigh: anchor=body_bone(right?"RightUpLeg":"LeftUpLeg"); break;
        case Zone::LeftShin: case Zone::RightShin: anchor=body_bone(right?"RightLeg":"LeftLeg"); break;
        case Zone::LeftFoot: case Zone::RightFoot: anchor=body_bone(right?"RightFoot":"LeftFoot"); break;
        default: break;
    }
    if (anchor >= 0 && size_t(anchor) < nb) {
        glm::vec3 centre = joint(size_t(anchor));
        if (site.zone == Zone::Head) {
            // The head pivots near the neck. Projecting to that pivot can
            // put a forehead hit beyond the end of the visible channel.
            const int l = body_bone("LeftEye"), r = body_bone("RightEye");
            if (size_t(l) < nb && size_t(r) < nb)
                centre = bodyhit::head_center(joint(size_t(l)),joint(size_t(r)),R_of(size_t(anchor))[2]);
            if (open) {
                // A SKULL BLOWN OPEN (game/gore.h Head::Open): what is gone is a ball round where the bullet left, high on the head
                const glm::mat3 back = glm::inverse(R_of(size_t(anchor)));
                const glm::vec3 up = glm::normalize(R_of(size_t(anchor))[1]);
                const glm::vec3 gone = centre + glm::normalize(d - up * glm::dot(d, up) * 0.6f) * 0.062f + up * 0.052f;
                size_t k = 0;
                while (k + 1 < a.wounds.size() && a.wounds[k].bone >= 0) ++k;
                MpAvatar::Wound& w = a.wounds[k];
                w = {};
                w.bone = anchor; w.c = back * (gone - T_of(size_t(anchor))); w.n = back * (centre - gone);
                w.born = now_ms() * 0.001; w.size = gore::kOpen + 10.0f * gore::kOpenRadius;
                return;
            }
        }
        best=anchor;
        at=bodyhit::wound_center(q,d,centre,site);
    }
    if (best < 0) return;
    const glm::mat3 rotation = R_of(size_t(best));
    if (!(std::abs(glm::determinant(rotation)) > 1e-7f)) return;
    const glm::mat3 Rt = glm::inverse(rotation);
    // Do not repair a large tear when a later, smaller hit needs a slot.
    const size_t count=a.corpse ? a.wounds.size() : 3u;
    size_t index = a.wound_next++ % count;
    const auto local=Rt*(at-T_of(size_t(best)));
    // (who still stands: a rifle's hole, smaller, and not through - the axis' length says how deep the eye sees, game/gore.h half_through)
    const bool torn=down || (site.heavy && !site.distal());
    float previous=0.f;
    float nearest=.045f;
    bool empty=false;
    for (size_t j=0; j<count; ++j) {
        const auto& candidate = a.wounds[j];
        if (torn && candidate.bone==best && glm::distance(local,candidate.c)<nearest) {
            nearest=glm::distance(local,candidate.c);
            previous=candidate.size;
            index=j;
        }
        if (previous>0.f) continue;
        if (empty) continue;
        if (candidate.bone < 0) { index=j; empty=true; continue; }
        if (candidate.size < a.wounds[index].size && a.wounds[index].size > 2.5f) index=j;
    }
    MpAvatar::Wound& w = a.wounds[index];
    w.bone = best;
    w.c = local;
    w.run = glm::vec3(0.0f); w.run_age = 0.0f;
    w.n = Rt * -d * (down ? gore::half_through(site.zone) : 1.0f);
    w.born = now_ms() * 0.001;
    w.size = !torn ? site.size(down) : down ? bodyhit::tear_size(site.heavy,previous) : std::min(bodyhit::tear_size(false,previous),6.0f);
}

bool BodySys::metahumans_available() const {
    return eng.people_ && (eng.people_->mh_ok[0] || eng.people_->mh_ok[1]);
}

int BodySys::player_mh_build(int choice) const {
    // (2026-12-09: choice 1 is the identity made for the player - "places player", the soldier out of uniform - when the cast
    //  has one; else the cast's first man as before. 2 the woman. The wire carries the choice, not the identity.)
    if (choice == 1 && eng.people_)
        for (int i = 0; i < kMhIds; ++i)
            if (eng.people_->mh_ok[i] && (eng.people_->mh_rig[i].places & mhp::kPlayer)) return kBuildMh + i;
    const int k = choice - 1;
    return k >= 0 && k < kMhIds && eng.people_ && eng.people_->mh_ok[k] ? kBuildMh + k : 0;
}

// THE PLAYER'S OUTFIT (2026-12-11, agent "uniform"; docs/ARCHITECTURE.md "The player's uniform"). A player's look is CHOSEN, not
// a hash: by the outfit's NAME (the .outfits file's: "uniform" - Ritler's field uniform - on the player's identity), resolved
// against the body he has now, so a change of body (player_mh) keeps the choice where that body has the outfit too. A story
// scene's player actor with `outfit <name>` wins while it plays (story_player_outfit). Sent as PlayerState::outfit (protocol 54).
bool BodySys::player_outfit_set(std::string_view name) {
    eng.player_outfit_name_ = std::string(name);
    eng.game_.player_outfit = eng.player_outfit_name_;      // (2026-12-14, "outfit_floor": kept in the settings - the next start wears it too)
    const int mh = eng.people_ ? mh_of_build(eng.player_build_) : -1;
    return mh >= 0 && eng.people_->mh_ok[mh] && mhp::find_outfit(eng.people_->mh_rig[mh].outfits, name) >= 0;
}
int BodySys::player_outfit_now() const {
    const int mh = eng.people_ ? mh_of_build(eng.player_build_) : -1;
    if (mh < 0 || !eng.people_->mh_ok[mh]) return 0;
    std::string_view name = eng.player_outfit_name_;
    if (std::string_view s; eng.sys<StorySys>().story_player_outfit(s)) name = s;
    return std::max(mhp::find_outfit(eng.people_->mh_rig[mh].outfits, name), 0);
}

// The build somebody is posed and drawn on: theirs, when its body in their outfit is there
// (else the soldier's - the files of the builds are missing).
int BodySys::people_body_build(uint32_t person, uint8_t dress) const {
    if (!person || !eng.people_ || !eng.people_->ok) return 0;
    const PersonLook L = people_look(person, dress);
    if (L.build <= 0 || L.build >= kPeopleBuilds) return 0;
    return eng.people_->build_joints[L.build].empty() || !eng.people_->bodies[L.build][L.outfit][0].index_count ? 0 : L.build;
}

void BodySys::init_people() {
    destroy_people();
    eng.people_ = new PeopleState();
    PeopleState& P = *eng.people_;
    static const char* kOutfit[kPeopleOutfits] = { "kit", "fatigues", "tee", "civil", "work", "jacket", "blouse", "jeans", "shorts", "swim", "swimtee", "bar", "bikini", "swimsuit" };
    static const char* kLod[kBodyLods] = { "", "_lod1", "_lod2" };
    int files = 0;
    size_t bytes = 0;
    // VIBE_FULL_CAST=1: upload every character detail during startup for comparison.
    const bool stream = !std::getenv("VIBE_FULL_CAST") && !std::getenv("VIBE_RELEASE_COOK") &&
                        !std::getenv("VIBE_MESH_LOD");
    std::optional<GpuAsyncBatch> batch;
    size_t group_bytes=0;
    auto load = [&](const std::string& name, SkinMesh& m, std::vector<glm::vec3>* joints = nullptr) {
        if (!batch) batch.emplace(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
        const bool fine = name.ends_with("_lod0") && name.find("_fp_")==name.npos;
        const bool basic = name.starts_with("people_body_") && name.find("_lod")==name.npos;
        if (!load_skin_mesh((name + ".qchar").c_str(), m, false, false, joints, stream && (fine || basic))) return false;
        if (m.detail_slot) return true;
        ++files;
        const size_t size=size_t(m.vertex_count)*2*sizeof(Vertex)+size_t(m.index_count)*4;
        bytes+=size;
        group_bytes+=size;
        if (group_bytes >= (16u<<20)) { batch.reset(); gpu_async_reap(eng.device_,false); group_bytes=0; }
        return true;
    };
    // the soldier's body: people_body_<outfit> (the kit is the player's own, body_lod_); a build's:
    // people_body_<outfit>_b<build>, only the outfits it has. Its joints come with its files.
    for (int b = 0; b < kBuildMh; ++b)
        for (int o = b == 0 ? 1 : 0; o < kPeopleOutfits; ++o)
            for (int l = 0; l < kBodyLods; ++l) {
                const std::string name = std::string("people_body_") + kOutfit[o] + (b ? "_b" + std::to_string(b) : std::string()) + kLod[l];
                load(name, P.bodies[b][o][l], b && P.build_joints[b].empty() ? &P.build_joints[b] : nullptr);
            }
    // (a build's pose is worked out parent before child: the skeleton's order must allow it)
    for (size_t i = 0; i < eng.body_bones_.size(); ++i)
        if (eng.body_bones_[i].parent >= int(i)) { for (auto& j : P.build_joints) j.clear(); log::warn("[people] the skeleton has a child before its parent: no builds"); break; }
    for (int h = 0; h < kPeopleHeads; ++h)
        for (int l = 0; l < kBodyLods; ++l) {
            load("people_head_" + std::to_string(h) + kLod[l], P.heads[h][l]);
            if (l < 2) load("people_hair_" + std::to_string(h) + kLod[l], P.hair[h][l]);
        }
    for (int l = 0; l < 2; ++l) { load(std::string("people_helmet") + kLod[l], P.helmet[l]); load(std::string("people_race_helmet") + kLod[l], P.race_helmet[l]); }
    for (int h = 0; h < kPeopleHeads; ++h) load("people_cap_" + std::to_string(h), P.cap[h][0]);
    P.ok = P.heads[0][0].index_count > 0;
    // THE METAHUMANS (2026-12-08; engine/mh_people.h, tools/character/make_mh_people.py): assets/people_mh is git-ignored
    // (the MetaHuman licence) - without it nobody is one. Each identity: the body in its outfit, the head, the hair, three
    // levels each, and its rig (the extra joints). The build's joints are the files' first 62; the extras' rest places
    // the rows after them.
    // THE CAST (stage 3): assets/people_mh/cast.txt - "mh <identity> <name> [<tile>]" a line; the tile is the person's place in
    // the skin atlas (world_textures.cpp, people.glsl people_mh_surface) - the identity's own number when the line has none. Without the list (stage 1's folder): the man and the woman.
    for (int k = 0; k < kMhIds; ++k) { P.mh_name[k].clear(); g_mh_tile[k] = k; }
    {
        std::vector<uint8_t> text;
        if (segpack::read_file_or_packed("assets/people_mh/cast.txt", text)) {
            std::istringstream in(std::string(reinterpret_cast<const char*>(text.data()), text.size()));
            std::string line;
            while (std::getline(in, line)) {
                std::istringstream l(line);
                std::string w, name; int id = -1;
                if (l >> w >> id >> name && w == "mh" && id >= 0 && id < kMhIds) { P.mh_name[id] = name; P.mh_count = std::max(P.mh_count, id + 1); int tile = -1; if (l >> tile && tile >= 0) g_mh_tile[id] = tile; }
            }
        } else { P.mh_name[0] = "man"; P.mh_name[1] = "woman"; P.mh_count = 2; }
    }
    for (int k = 0; k < kMhIds; ++k) {
        g_mh_eye[k] = 0.0f;
        g_mh_live[k] = false;
        if (P.mh_name[k].empty()) continue;
        const std::string who = "mh_" + P.mh_name[k];
        std::vector<glm::vec3> joints;
        const int b = kBuildMh + k;
        bool all = load(who + "_body_lod0", P.bodies[b][kOutfitTee][0], &joints);
        for (int l = 1; l < kBodyLods && all; ++l) load(who + "_body" + kLod[l], P.bodies[b][kOutfitTee][l]);
        for (int l = 0; l < kBodyLods && all; ++l) {
            all = all && load(who + "_head" + (l ? kLod[l] : "_lod0"), P.mh_head[k][l]);
            load(who + "_hair" + (l ? kLod[l] : "_lod0"), P.mh_hair[k][l]);
        }
        std::vector<uint8_t> text;
        std::string why;
        if (all && (!segpack::read_file_or_packed("assets/people_mh/" + who + ".rig", text) ||
                    !mhp::parse_rig(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), P.mh_rig[k], &why))) {
            log::warnf("[people] %s.rig: %s - not a MetaHuman", who.c_str(), why.empty() ? "missing" : why.c_str());
            all = false;
        }
        for (mhp::Extra& e : P.mh_rig[k].extras)
            if (size_t(e.row) < joints.size()) e.rest = joints[size_t(e.row)];
            else all = false;
        if (!all || joints.size() < eng.body_bones_.size()) { P.build_joints[b].clear(); continue; }
        joints.resize(eng.body_bones_.size());
        P.build_joints[b] = std::move(joints);
        // ITS FURTHER OUTFITS (engine/mh_people.h Outfits; the cook's --outfit): mh_<who>.outfits and each one's body files. An
        // outfit whose files are missing keeps its place in the list with weight 0 (the hash picks the same on every machine
        // that has the same folder).
        if (std::vector<uint8_t> ot; segpack::read_file_or_packed("assets/people_mh/" + who + ".outfits", ot) &&
                                     mhp::parse_outfits(std::string_view(reinterpret_cast<const char*>(ot.data()), ot.size()), P.mh_rig[k].outfits)) {
            for (size_t i = 0; i < P.mh_rig[k].outfits.more.size(); ++i) {
                mhp::Outfit& o = P.mh_rig[k].outfits.more[i];
                const int slot = mh_outfit_slot(int(i) + 1);
                bool got = load(who + "_body_" + o.name + "_lod0", P.bodies[b][slot][0]);
                for (int l = 1; l < kBodyLods && got; ++l) load(who + "_body_" + o.name + kLod[l], P.bodies[b][slot][l]);
                if (!got) o.weight = 0.0f;
                if (got && o.hat)
                    for (int l = 0; l < kBodyLods; ++l)
                        if (const std::string hn = who + "_hair_" + o.name + (l ? kLod[l] : "_lod0"); segpack::file_or_packed_exists("assets/people_mh/" + hn + ".qchar")) load(hn, P.mh_hat_hair[k][i][l]);
                log::infof("[people] MetaHuman %d %s: outfit %zu '%s' weight %.2f%s, %u / %u / %u triangles", k, who.c_str() + 3, i + 1, o.name.c_str(), double(o.weight),
                           got ? "" : " (files missing)", P.bodies[b][slot][0].index_count / 3, P.bodies[b][slot][1].index_count / 3, P.bodies[b][slot][2].index_count / 3);
            }
        }
        if (segpack::file_or_packed_exists("assets/people_mh/" + who + "_body_fp_lod0.qchar")) load(who + "_body_fp_lod0", P.mh_body_fp[k]);
        P.mh_ok[k] = true;
        g_mh_eye[k] = P.mh_rig[k].eye_m;
        static_assert(kMhIds <= people_caps::kMhGirths, "people_caps.h g_mh_girth holds one number an identity");
        people_caps::g_mh_girth[k] = P.mh_rig[k].girth;
        g_mh_cast[k] = P.mh_rig[k];
        g_mh_live[k] = true;
        g_mh_names[k] = P.mh_name[k];
        if ((P.mh_rig[k].places & mhp::kPlayer) && g_mh_eye[k] > 0.0f) g_mh_player_eye = g_mh_eye[k];
        log::infof("[people] MetaHuman %d %s: body %u / %u / %u triangles, head %u, hair %u, %zu extra joints, eyes at %.2f m", k, who.c_str() + 3,
                   P.bodies[b][kOutfitTee][0].index_count / 3, P.bodies[b][kOutfitTee][1].index_count / 3, P.bodies[b][kOutfitTee][2].index_count / 3,
                   P.mh_head[k][0].index_count / 3, P.mh_hair[k][0].index_count / 3, P.mh_rig[k].extras.size(), double(g_mh_eye[k]));
    }
    // THE DRESS RULES (2026-12-10, agent "castfix"; engine/mh_people.h Ctx): assets/people_mh/wear.txt - who is seen where in what.
    // And THE CAST'S AUDIT, once: what of an identity's files is missing, a skin tile past the atlas, a line of the table that
    // names nobody. `[castcheck]` in the log; a person drawn wrongly is people_check's line (draw_player_body).
    {
        g_mh_wear = mhp::Wardrobe{};
        std::vector<uint8_t> wt;
        const bool any = P.mh_count > 0 && std::any_of(std::begin(P.mh_ok), std::end(P.mh_ok), [](bool b) { return b; });
        if (segpack::read_file_or_packed("assets/people_mh/wear.txt", wt))
            mhp::parse_wear(std::string_view(reinterpret_cast<const char*>(wt.data()), wt.size()), g_mh_names, g_mh_cast, g_mh_live, g_mh_wear);
        else if (any) log::warnf("[castcheck] assets/people_mh/wear.txt missing - no dress rules: everybody wears his identity's first outfit anywhere");
        for (const std::string& f : g_mh_wear.faults) log::warnf("[castcheck] wear.txt %s", f.c_str());
        int faults = int(g_mh_wear.faults.size());
        // (the skin atlas' tiles: 2048 x 1024 each - its PNG header, when the file is loose)
        int tiles = 0;
        if (std::ifstream png("assets/people_mh/mh_skin_c.png", std::ios::binary); png) {
            unsigned char hd[24] = {};
            if (png.read(reinterpret_cast<char*>(hd), 24)) {
                const uint32_t w = (uint32_t(hd[16]) << 24) | (uint32_t(hd[17]) << 16) | (uint32_t(hd[18]) << 8) | hd[19], h = (uint32_t(hd[20]) << 24) | (uint32_t(hd[21]) << 16) | (uint32_t(hd[22]) << 8) | hd[23];
                tiles = int(w / 2048u) * int(h / 1024u);
            }
        }
        for (int k = 0; k < kMhIds; ++k) {
            if (P.mh_name[k].empty()) continue;
            const char* who = P.mh_name[k].c_str();
            if (!P.mh_ok[k]) { log::warnf("[castcheck] identity %d %s: its body, head or rig files are missing - nobody is drawn as %s", k, who, who); ++faults; continue; }
            const int b = kBuildMh + k;
            for (int l = 1; l < kBodyLods; ++l) {
                if (!P.bodies[b][kOutfitTee][l].index_count) { log::warnf("[castcheck] identity %d %s: body level %d missing (the level above is drawn)", k, who, l); ++faults; }
                if (!P.mh_head[k][l].index_count) { log::warnf("[castcheck] identity %d %s: head level %d missing", k, who, l); ++faults; }
                if (P.mh_hair[k][0].index_count && !P.mh_hair[k][l].index_count) { log::warnf("[castcheck] identity %d %s: hair level %d missing (bald from a distance)", k, who, l); ++faults; }
            }
            if (!P.mh_hair[k][0].index_count) log::infof("[castcheck] identity %d %s: no hair cards (a cut painted on the scalp - or its hair files are missing)", k, who);
            if (tiles > 0 && g_mh_tile[k] >= tiles) { log::warnf("[castcheck] identity %d %s: skin tile %d is past the skin atlas' %d tiles - somebody else's skin or none", k, who, g_mh_tile[k], tiles); ++faults; }
            for (size_t i = 0; i < P.mh_rig[k].outfits.more.size(); ++i) {
                const mhp::Outfit& o = P.mh_rig[k].outfits.more[i];
                const int slot = mh_outfit_slot(int(i) + 1);
                if (o.weight <= 0.0f && !P.bodies[b][slot][0].index_count) { log::warnf("[castcheck] identity %d %s: outfit '%s' has no files - never worn", k, who, o.name.c_str()); ++faults; }
                else for (int l = 1; l < kBodyLods; ++l) if (!P.bodies[b][slot][l].index_count) { log::warnf("[castcheck] identity %d %s: outfit '%s' level %d missing", k, who, o.name.c_str(), l); ++faults; }
            }
        }
        if (any) {
            int rows[10] = {};
            for (const mhp::Wear& r : g_mh_wear.rows) for (int c = 0; c < 10; ++c) if (r.ctx == (1u << c)) ++rows[c];
            log::infof("[castcheck] the cast: %d fault(s); dress rules: beach %d, bar %d, street %d, office %d, tech %d, shop %d, gym %d, tennis %d, house %d, hotel %d rows; skin atlas %d tiles", faults, rows[0], rows[1], rows[2], rows[3], rows[4], rows[5], rows[6], rows[7], rows[8], rows[9], tiles);
        }
    }
    // THE RAY-TRACED COPIES, one kind for each build (state/body_rt_kinds.h; body_rt.cpp): the build at its barest - what
    // every outfit of it lies on or outside of - and a head, level of detail 2. Reuse the decoded CPU streams.
    {
        std::vector<RtBodyKind>& kinds = rt_body_kinds();
        kinds.resize(1);
        static const bool kOld = std::getenv("VIBE_BODY_RT_ONE") != nullptr;      // VIBE_BODY_RT_ONE=1: everybody's ray-traced copy is the soldier in his kit, as before 2026-12-06 (to compare)
        for (int b = 0; b < kPeopleBuilds && P.ok && !kOld && !eng.body_rt_idx_.empty(); ++b) {
            const bool woman = b >= kBuildWoman && b < kBuildWoman + 3;
            const int mh = mh_of_build(b);       // (a MetaHuman: its body in its one outfit, its own head)
            const std::string body = mh >= 0 ? "mh_" + P.mh_name[mh] + "_body_lod2.qchar"
                                   : b == 0 ? std::string("people_body_tee_lod2.qchar")
                                            : std::string("people_body_") + (woman ? "bikini" : "swim") + "_b" + std::to_string(b) + "_lod2.qchar";
            const std::string head = mh >= 0 ? "mh_" + P.mh_name[mh] + "_head_lod2.qchar" : woman ? "people_head_8_lod2.qchar" : "soldier_head_lod2.qchar";
            if (mh >= 0 && !P.mh_ok[mh]) { kinds.push_back(RtBodyKind{}); continue; }      // (an identity the cast has not got: an empty kind, the build count stays)
            RtBodyKind k{ uint32_t(eng.body_rt_rest_.size()), 0u, uint32_t(eng.body_rt_idx_.size()), 0u };
            SkinMesh tmp{};
            if (load_skin_mesh(body.c_str(), tmp, false, true, nullptr, false, true)) {
                load_skin_mesh(head.c_str(), tmp, false, true, nullptr, false, true);
                if (mh >= 0) load_skin_mesh(("mh_" + P.mh_name[mh] + "_hair_lod2.qchar").c_str(), tmp, false, true, nullptr, false, true);      // (its hair as the shell drawn from far: a mirror, a shadow - nobody is bald there)
                k.vcount = uint32_t(eng.body_rt_rest_.size()) - k.vfirst;
                k.icount = uint32_t(eng.body_rt_idx_.size()) - k.ifirst;
                for (uint32_t i = k.ifirst; i < k.ifirst + k.icount; ++i) eng.body_rt_idx_[i] -= k.vfirst;      // (from the kind's first vertex)
            }
            kinds.push_back(k);
        }
        // (2026-12-09: a MetaHuman's further outfits, after the builds' kinds - mh_outfit_rt_kind. A fitted shirt lies INSIDE
        //  the loose T-shirt of the identity's first outfit: with that as its copy the shirt was in its own shadow in patches.)
        if (kinds.size() == size_t(1 + kPeopleBuilds))
            for (int m = 0; m < kMhIds; ++m)
                for (int o = 1; o <= mhp::kMaxOutfits; ++o) {
                    RtBodyKind k{ uint32_t(eng.body_rt_rest_.size()), 0u, uint32_t(eng.body_rt_idx_.size()), 0u };
                    SkinMesh tmp{};
                    const std::vector<mhp::Outfit>& more = P.mh_rig[m].outfits.more;
                    if (P.mh_ok[m] && size_t(o) <= more.size() && more[size_t(o) - 1].weight > 0.0f &&
                        load_skin_mesh(("mh_" + P.mh_name[m] + "_body_" + more[size_t(o) - 1].name + "_lod2.qchar").c_str(), tmp, false, true, nullptr, false, true)) {
                        load_skin_mesh(("mh_" + P.mh_name[m] + "_head_lod2.qchar").c_str(), tmp, false, true, nullptr, false, true);
                        if (!more[size_t(o) - 1].hat) load_skin_mesh(("mh_" + P.mh_name[m] + "_hair_lod2.qchar").c_str(), tmp, false, true, nullptr, false, true);
                        k.vcount = uint32_t(eng.body_rt_rest_.size()) - k.vfirst;
                        k.icount = uint32_t(eng.body_rt_idx_.size()) - k.ifirst;
                        for (uint32_t i = k.ifirst; i < k.ifirst + k.icount; ++i) eng.body_rt_idx_[i] -= k.vfirst;
                    }
                    kinds.push_back(k);
                }
        log::infof("[body] ray-traced copies: %zu kinds, %zu vertices, %zu triangles in all", kinds.size(), eng.body_rt_rest_.size(), eng.body_rt_idx_.size() / 3);
    }
    if (eng.body_bones_.size() > size_t(kLookRow / 3)) { log::warnf("[people] %zu bones: no room for the look block - everybody is the soldier", eng.body_bones_.size()); P.ok = false; }
    log::infof("[people] %d meshes (%.1f MB on the GPU)%s", files, double(bytes) / 1048576.0,
               P.ok ? "" : " - not all there: everybody is the soldier (blender -b soldier.blend --python tools/character/make_people.py)");
    batch.reset();
    P.rt_sources.clear();
    // Always retain a drawable mesh. The player gets every detail at boot
    // and a missing lower level falls back to its original full geometry.
    const char* forced = std::getenv("VIBE_PLAYER_MH");
    const int choice = forced ? std::atoi(forced) : -1;
    const int own = mh_of_build(player_mh_build(choice>=0 ? choice : eng.game_.player_mh));
    const auto own_prefix = own>=0 ? "mh_"+P.mh_name[own]+"_" : std::string{};
    unsigned pending=0;
    size_t deferred_bytes=0;
    {
        GpuAsyncBatch prime(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
        for (auto& d:P.detail) {
            auto& m=*d.target;
            const auto leaf=d.path.substr(d.path.find_last_of("/")+1);
            if ((!own_prefix.empty() && leaf.starts_with(own_prefix)) || !d.target[1].rest.vertex_buffer) {
                m={};
                if (!load_skin_mesh(leaf.c_str(),m,false)) log::warnf("[people] missing %s",leaf.c_str());
                d.prefix.clear();
                d.own=true;
            } else {
                ++pending;
                deferred_bytes+=size_t(m.vertex_count)*2*sizeof(Vertex)+size_t(m.index_count)*4;
            }
        }
    }
    if (pending) P.workers=std::make_unique<startup::Queue>(std::thread::hardware_concurrency()>=8 ? 2 : 1,48);
    log::infof("[boot] character detail on demand: %u meshes, %.1f MiB deferred uploads",
               pending,double(deferred_bytes)/(1u<<20));
    eng.sys<DrapeSys>().init();                     // (the nearest people's clothes, simulated: people/drape_people.cpp)
    eng.sys<FacesSys>().init_face_morph();          // (the full-detail heads' face shapes: people/face_morph.cpp)
    eng.sys<FaceMixSys>().init({ std::begin(g_mh_names), std::end(g_mh_names) }, { std::begin(g_mh_tile), std::end(g_mh_tile) });      // (everybody a face of his own: people/face_mix.cpp)
    ++g_looks_from;      // (people_look: worked out again, with this cast)
    eng.sys<StancesSys>().init();                   // (how people stand: people/stances.cpp)
    eng.sys<LimbsSys>().init_limb_guard();          // (each build's shapes for "no limb inside a body": people/limb_guard.cpp)
}

void destroy_street_cats(VmaAllocator allocator);
void BodySys::destroy_people() {
    ++g_looks_from;
    destroy_street_cats(eng.allocator_);
    eng.sys<SharksSys>().destroy_wildlife();
    eng.sys<FacesSys>().destroy_face_morph();
    eng.sys<LimbsSys>().destroy_limb_guard();
    if (!eng.people_) return;
    PeopleState& P = *eng.people_;
    P.workers.reset();
    destroy_mesh(eng.allocator_, P.sports_kit); destroy_mesh(eng.allocator_, P.phone);
    auto kill = [&](SkinMesh& m) { destroy_mesh(eng.allocator_, m.rest); destroy_mesh(eng.allocator_, m.skin); m = SkinMesh{}; };
    for (auto& b : P.bodies) for (auto& o : b) for (SkinMesh& m : o) kill(m);
    for (auto& o : P.heads) for (SkinMesh& m : o) kill(m);
    for (auto& o : P.hair) for (SkinMesh& m : o) kill(m);
    for (SkinMesh& m : P.helmet) kill(m);
    for (SkinMesh& m : P.race_helmet) kill(m);
    for (auto& o : P.cap) for (SkinMesh& m : o) kill(m);
    for (auto& o : P.mh_head) for (SkinMesh& m : o) kill(m);      // (the MetaHumans' heads and hair were left at shutdown before 2026-12-08)
    for (auto& o : P.mh_hair) for (SkinMesh& m : o) kill(m);
    for (auto& o : P.mh_hat_hair) for (auto& h : o) for (SkinMesh& m : h) kill(m);
    for (SkinMesh& m : P.mh_body_fp) kill(m);
    eng.sys<LimbsSys>().sway_shutdown();
    delete eng.people_;
    eng.people_ = nullptr;
}

}  // namespace vibe

namespace vibe {
std::string people_mh_wears(const PersonLook& L) {
    if (L.mh < 0 || L.mh >= kMhIds) return {};
    const auto& more = g_mh_cast[L.mh].outfits.more;
    return g_mh_names[L.mh] + "@" + (L.mh_fit > 0 && size_t(L.mh_fit) <= more.size() ? more[size_t(L.mh_fit) - 1].name : std::string("own"));
}
}  // namespace vibe
