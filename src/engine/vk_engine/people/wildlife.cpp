// THE WILD ANIMALS IN THE GAME: npc/wildlife.h says where they are and what they do, people/wild_rig.h how their bodies
// stand; here the engine's ground, roads, people and cars are given to them, and they are drawn - the street cats' way
// (one static mesh a level, a pair of joint palettes an animal and frame, skinned by cube.vert; assets/character/wild_*.bin from
// tools/wildlife/make_wildlife.py), with their shadow in the small objects' sun maps.
// The dogs on a lead (people/dogs.h) are drawn with them, the last places of the list. VIBE_NO_DOGS=1: without those.
// VIBE_TEST_DOG=<m>[,<ahead>]: somebody with a dog walks a round of m metres (5) radius, <ahead> metres (9) before the place the player starts at, and stops now and then.
// VIBE_NO_WILDLIFE=1: none (nor dogs). VIBE_LOG_WILD=1: every 2 s how many, where, and what a step costs.
// VIBE_TEST_WILD=<kind 0 deer 1 hare 2 crow>,<metres>,<mode 0 graze 1 walk 2 alert 3 flee>[,<turn deg>]: a group of it held before the eye (it does
// not run away; with 3 it runs on the spot).
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/town_life.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/outdoor.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/people/cat_mesh.h"
#include "engine/vk_engine/people/dogs.h"
#include "engine/vk_engine/people/wild_rig.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/net/net.h"
#include "engine/cpu_prof.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/vk_pipelines.h"
#include "npc/npc.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace vibe {
namespace {
namespace wild = npc::wild;
using street_cats::Skeleton;
constexpr int kSets = wild::kKinds + 1, kAll = wild::kAnimals + dogs::kMax;
struct Stream { glm::vec3 p; uint32_t normal, colour[3], weights; };
struct Herds {
    wild::World world;
    struct Set { VkBuffer buffer{}; VmaAllocation memory{}; VkDeviceSize index_at = 0; struct { VkDeviceSize at = 0; uint32_t start = 0, count = 0; } level[3]; bool ok = false; } set[kSets];
    VkBuffer joints{}; VmaAllocation joints_mem{}; unsigned char* cpu = nullptr; VkDeviceAddress address = 0;
    VkPipeline shadow{}; VkShaderModule shadow_vert{};
    struct Was { Skeleton bones{}; glm::mat4 root{ 1 }; uint64_t frame = 0; uint32_t seed = 0; } was[kAll];
    struct Shown { glm::mat4 root{ 1 }, prev{ 1 }; float away_m = 0; bool on = false; } shown[kAll];
    dogs::Dog dog[dogs::kMax];
    const wild::Animal& who(int i) const { return i < wild::kAnimals ? world.a[size_t(i)] : dog[i - wild::kAnimals].a; }
    uint64_t posed = 0; bool tried = false;
    std::vector<wild::Threat> threats;
};
Herds& H() { static Herds h; return h; }
constexpr VkDeviceSize kStride = 2 * sizeof(Skeleton);
bool off() { static const bool k = std::getenv("VIBE_NO_WILDLIFE") != nullptr; return k; }
constexpr float kDrawn[kSets] = { 240.0f, 95.0f, 230.0f, dogs::kSeen };

void load(VmaAllocator allocator, VkDevice device) {
    Herds& S = H(); S.tried = true;
    const auto make = [&](VkDeviceSize size, VkBufferUsageFlags use, VkBuffer& b, VmaAllocation& m) -> unsigned char* {
        VkBufferCreateInfo i{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; i.size = size; i.usage = use;
        VmaAllocationCreateInfo a{}; a.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT; a.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VmaAllocationInfo map{};
        return vmaCreateBuffer(allocator, &i, &a, &b, &m, &map) == VK_SUCCESS ? static_cast<unsigned char*>(map.pMappedData) : nullptr;
    };
    static const char* kFile[kSets] = { "assets/character/wild_deer.bin", "assets/character/wild_hare.bin", "assets/character/wild_crow.bin", "assets/character/wild_dog.bin" };
    for (int k = 0; k < kSets; ++k) {
        street_cats::Model model; std::ifstream f(kFile[k], std::ios::binary);
        if (!f || !model.read(f)) { log::warnf("[wild] %s missing or not right (tools/wildlife/make_wildlife.py)", kFile[k]); continue; }
        auto& s = S.set[k]; VkDeviceSize at = 0;
        for (int l = 0; l < 3; ++l) { s.level[l] = { at, model.levels[l].start, uint32_t(model.levels[l].indices.size()) }; at += model.levels[l].samples.size() * sizeof(Stream); }
        s.index_at = at; const auto& last = model.levels[2];
        unsigned char* p = make(at + 4 * (last.start + last.indices.size()), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, s.buffer, s.memory);
        if (!p) continue;
        for (int l = 0; l < 3; ++l) {
            auto* out = reinterpret_cast<Stream*>(p + s.level[l].at);
            for (const auto& v : model.levels[l].samples) *out++ = { v.p, glm::packSnorm4x8(glm::vec4(v.n, .25f)), { v.coat[0], v.coat[1], v.coat[2] }, 0x20000000u | v.a | (uint32_t(v.b) << 8) | (uint32_t(v.blend) << 16) };
            std::memcpy(p + at + model.levels[l].start * 4, model.levels[l].indices.data(), model.levels[l].indices.size() * 4);
        }
        vmaFlushAllocation(allocator, s.memory, 0, VK_WHOLE_SIZE); s.ok = true;
    }
    S.cpu = make(kStride * kAll * kFrameOverlap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, S.joints, S.joints_mem);
    if (S.cpu) S.address = buffer_device_address(device, S.joints);
}
}  // namespace

void SharksSys::destroy_wildlife() {
    Herds& S = H();
    for (auto& s : S.set) if (s.buffer) vmaDestroyBuffer(eng.allocator_, s.buffer, s.memory);
    if (S.joints) vmaDestroyBuffer(eng.allocator_, S.joints, S.joints_mem);
    if (S.shadow) vkDestroyPipeline(eng.device_, S.shadow, nullptr);
    if (S.shadow_vert) vkDestroyShaderModule(eng.device_, S.shadow_vert, nullptr);
    S = Herds{};
}

// A shot, a blast (combat.cpp fire_projectile, fx.cpp spawn_explosion): whoever hears it runs.
void SharksSys::wildlife_noise(glm::vec3 at, float reach) { if (!off()) H().world.scare(at, reach); eng.sys<TownLifeSys>().ducks_noise(at, 0.6f * reach); }

void SharksSys::wildlife_tick(float dt) {
    Herds& S = H();
    if (off() || !globe::current().home) return;
    CPU_SCOPE("+wildlife");
    using Timer = std::chrono::steady_clock; const auto t0 = Timer::now();
    const glm::vec3 eye = eng.player_.eye_position();
    if (!S.tried) load(eng.allocator_, eng.device_);
    if (!S.cpu) return;
    const auto ground = [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); };
    const auto land = [&](float x, float z) {
        wild::Land l; l.y = ground(x, z);
        const float wl = eng.rt_.water_level, e = 1.5f, gx = ground(x + e, z) - l.y, gz = ground(x, z + e) - l.y, slope = std::sqrt(gx * gx + gz * gz) / e;
        // (dead level is a floor somebody laid - a plot, a yard, a runway: no place for them)
        l.ok = l.y > wl + 1.0f && slope < 0.75f && slope > 0.0015f && world_highway_distance(x, z) > 9.0f;
        l.wood = std::clamp(world_forest(x, z, l.y, 1.0f / std::sqrt(1.0f + slope * slope), wl), 0.0f, 1.0f);
        return l;
    };
    // whom they fear: whoever walks or drives here - people, cars, the player
    S.threats.clear();
    const float mine = glm::length(eng.player_.velocity);
    S.threats.push_back({ eye - glm::vec3(0, 1.6f, 0), mine > 9.0f ? 1.7f : mine > 3.2f ? 1.25f : mine < 0.3f ? 0.75f : 1.0f });
    // (the other players as well, and the session's clock: every machine has the same herds, doing the same - npc/wildlife.h plan_of)
    if (eng.mp_) for (const MpAvatar& a : eng.mp_->avatars) if (a.id && a.dying_t < 0.0f && S.threats.size() < 24) {
        const glm::vec3 at(a.st.px, a.st.py - 0.9f, a.st.pz); const float v = std::sqrt(a.st.vx * a.st.vx + a.st.vz * a.st.vz);
        if (glm::distance(at, eye) < 320.0f) S.threats.push_back({ at, v > 9.0f ? 1.7f : v > 3.2f ? 1.25f : v < 0.3f ? 0.75f : 1.0f });
    }
    if (eng.net_ && eng.net_->clock_known()) S.world.now = eng.net_->session_ms() * 0.001;
    for (const npc::View& v : eng.npc_views_) {
        if (v.hidden || glm::distance(v.pos, eye) > 220.0f) continue;
        const bool car = v.kind == npc::Kind::Car;
        if (car && std::abs(v.speed) < 1.0f) continue;
        S.threats.push_back({ v.pos, car ? 1.4f : 1.0f });
        if (S.threats.size() >= 40) break;
    }
    static const char* test = std::getenv("VIBE_TEST_WILD");
    if (test) {
        static bool set = false; static float clock = 0; clock += dt;
        int kind = 0, mode = 0; float away = 8, turn = 90; std::sscanf(test, "%d,%f,%d,%f", &kind, &away, &mode, &turn);
        const glm::vec3 f = eng.player_.forward(), r(-f.z, 0, f.x); const glm::vec2 fd = glm::normalize(glm::vec2(f.x, f.z));
        for (int k = 0; k < 4; ++k) {
            auto& b = S.world.a[size_t(k)];
            if (!set) { b = {}; b.kind = wild::Kind(std::clamp(kind, 0, 2)); b.seed = 991u * uint32_t(k + 1); b.rank = uint8_t(k); b.stag = kind == 0 && k == 0; b.coat = uint8_t(k == 0 ? 2 * (kind == 0) : k % 2); b.size = k == 0 ? 1.05f : 0.95f; }
            const float side = (float(k) - 1.0f) * (kind == 0 ? 2.0f : 0.6f), more = away + (k % 2) * (kind == 0 ? 2.2f : .5f);
            b.at = glm::vec3(eye.x + fd.x * more + r.x * side, 0, eye.z + fd.y * more + r.z * side);
            b.active = true; b.clock = clock + 7.0f * k; b.yaw = wild::yaw_to(glm::vec3(fd.x, 0, fd.y)) + glm::radians(turn + 25.0f * k); b.mode = wild::Mode(mode);
            wild::World::ground(b, ground, true, 1.0f);
            const auto& R = wild::kReact[b.kind]; b.speed = mode == 1 ? R.walk : mode == 3 ? R.flee : 0; b.run = mode == 3 && kind != 2 ? 1.0f : 0.0f;
            if (kind == 2 && mode == 3) { b.air = 1; b.at.y += 2.5f + .4f * k; b.spread = 1; b.flap = std::fmod(clock * 4.2f + .27f * k, 1.0f); b.slope = {}; }
            b.step += dt * b.speed / glm::mix(R.stride, R.run_stride, b.run); b.down = mode == 0; b.up = mode >= 2;
        }
        set = true;
    } else S.world.tick(dt, eye, eng.rt_.time_of_day, S.threats, land, [this](glm::vec3 a, glm::vec3 b) { return eng.sys<CustodySys>().sight_clear(a, b, 0.08f); }, ground);
    dogs_tick(dt);
    const auto t1 = Timer::now();
    // ---- the bodies of this frame, for the picture and for the sun's maps
    for (int i = 0; i < kAll; ++i) {
        const wild::Animal& b = S.who(i); auto& s = S.shown[i]; auto& w = S.was[i];
        s.away_m = glm::distance(b.at, eye); s.on = b.active && s.away_m < kDrawn[b.kind] && S.set[b.kind].ok;
        if (!s.on) continue;
        const Skeleton m = wild_rig::pose(b); s.root = wild_rig::root_of(b);
        const bool same = w.frame + 1 == eng.frame_number_ && w.seed == b.seed * 0u + (uint32_t(b.cx) * 31u ^ uint32_t(b.rank) ^ uint32_t(b.kind) << 8);
        s.prev = same ? w.root : s.root;
        const VkDeviceSize at = (VkDeviceSize(eng.frame_number_ % kFrameOverlap) * kAll + VkDeviceSize(i)) * kStride;
        std::memcpy(S.cpu + at, &m, sizeof m); std::memcpy(S.cpu + at + sizeof m, same ? &w.bones : &m, sizeof m); vmaFlushAllocation(eng.allocator_, S.joints_mem, at, kStride);
        w.bones = m; w.root = s.root; w.frame = eng.frame_number_; w.seed = uint32_t(b.cx) * 31u ^ uint32_t(b.rank) ^ uint32_t(b.kind) << 8;
    }
    S.posed = eng.frame_number_;
    if (static const bool lg = std::getenv("VIBE_LOG_WILD") != nullptr; lg) {
        static float wait = 0; static double us_step = 0, us_pose = 0; static int n = 0; ++n;
        us_step += std::chrono::duration<double, std::micro>(t1 - t0).count(); us_pose += std::chrono::duration<double, std::micro>(Timer::now() - t1).count();
        if ((wait -= dt) <= 0) {
            wait = 2.0f; log::infof("[wild] %d animals, step %.0f us, poses %.0f us a frame", S.world.alive(), us_step / n, us_pose / n); us_step = us_pose = 0; n = 0;
            for (const auto& b : S.world.a) if (b.active && (b.rank == 0 || b.air > 0)) log::infof("[wild]   %s at (%.0f, %.1f, %.0f), %.0f m off, mode %d, %.1f m/s, %.1f m up", b.kind == 0 ? "deer" : b.kind == 1 ? "hare" : "crow", double(b.at.x), double(b.at.y), double(b.at.z), double(glm::distance(b.at, eye)), int(b.mode), double(b.speed), double(b.at.y - ground(b.at.x, b.at.z)));
        }
    }
}

static int wild_level(int kind, float away_m) { const float k = kind == wild::Deer ? 1.0f : 0.45f; return away_m < 13.0f * k ? 0 : away_m < 42.0f * k ? 1 : 2; }

// THE DOGS: one beside each of the nearest people with a lead in the hand.
void SharksSys::dogs_tick(float dt) {
    Herds& S = H(); static const bool none = std::getenv("VIBE_NO_DOGS") != nullptr;      // VIBE_NO_DOGS=1: no dogs on a lead
   
    const glm::vec3 eye = eng.player_.eye_position(); struct Near { float d; const npc::View* v; } n[dogs::kMax]; int c = 0;
    if (!none) for (const npc::View& v : eng.npc_views_) {
        if (v.kind != npc::Kind::Person || v.hidden || (v.item & 15) != uint8_t(npc::Item::Leash)) continue;
        const float d = glm::distance(v.pos, eye); if (d > dogs::kSeen + 10.0f) continue;
        int i = c < dogs::kMax ? c++ : dogs::kMax; if (i == dogs::kMax) { if (d >= n[i - 1].d) continue; --i; }
        for (; i > 0 && n[i - 1].d > d; --i) n[i] = n[i - 1];
        n[i] = { d, &v };
    }
    bool kept[dogs::kMax] = {}; int at[dogs::kMax];
    for (int k = 0; k < c; ++k) { at[k] = -1; for (int i = 0; i < dogs::kMax; ++i) if (S.dog[i].on && S.dog[i].owner == uint32_t(n[k].v->id) + 1u) { at[k] = i; kept[i] = true; } }
    for (int k = 0; k < c; ++k) if (at[k] < 0) for (int i = 0; i < dogs::kMax; ++i) if (!kept[i]) { at[k] = i; kept[i] = true; break; }
    for (int i = 0; i < dogs::kMax; ++i) if (!kept[i]) { S.dog[i].on = S.dog[i].a.active = false; }
    for (int k = 0; k < c; ++k) if (at[k] >= 0) { dogs::Dog& d = S.dog[at[k]]; const npc::View& v = *n[k].v; dogs::step(d, uint32_t(v.id) + 1u, v.pos, v.yaw, v.speed, dt, [this](float x, float z) { return eng.sys<CarGroundSys>().people_ground(x, z); }); d.a.active = true; }
}
void SharksSys::dogs_test_walker(npc::View& v) {
    static const char* own = std::getenv("VIBE_TEST_DOG");      // VIBE_TEST_DOG=<m>[,<ahead>]: somebody walks a dog round before the player
    const char* tp = eng.sys<OutdoorSys>().outdoor_test("DOG", own); if (!tp) return;
    static glm::vec3 mid(0.0f); static float r = 5.0f, a = 0.0f, was = -1.0f, pace = 0.0f; static bool set = false;
    if (!set) { float f = 9.0f; std::sscanf(tp, "%f,%f", &r, &f); set = true; mid = eng.player_.position + glm::vec3(std::sin(eng.player_.yaw), 0.0f, -std::cos(eng.player_.yaw)) * f; }
    const float t = eng.anim_time_, dt = was < 0.0f ? 0.0f : std::clamp(t - was, 0.0f, 0.1f); was = t;
    pace += (((std::fmod(t, 26.0f) < 18.0f) ? 1.2f : 0.0f) - pace) * (1.0f - std::exp(-dt * 3.0f)); if (pace < 0.03f) pace = 0.0f;
    a += pace * dt / r;
    const glm::vec2 p(mid.x + r * std::sin(a), mid.z - r * std::cos(a));
    v.hidden = false; v.pose = npc::Pose::Stand; v.look = uint8_t((int(npc::Dress::Civilian) << 4) | 3); v.item = uint8_t(npc::Item::Leash); v.speed = pace; v.yaw = a + 1.5707963f;
    v.pos = v.aim = glm::vec3(p.x, eng.sys<CarGroundSys>().people_ground(p.x, p.y), p.y);
    if (!own) { const glm::vec3 d = glm::normalize(v.pos + glm::vec3(0.0f, 0.6f, 0.0f) - eng.player_.eye_position()); eng.player_.yaw = std::atan2(d.x, -d.z); eng.player_.pitch = std::asin(d.y); }
}
// Where the lead of body `owner` (a view's number + 1) is made fast on its dog; false: it has none.
bool SharksSys::dog_collar(uint32_t owner, glm::vec3& at) const {
    for (const dogs::Dog& d : H().dog) if (d.on && d.a.active && d.owner == owner) { at = dogs::collar(d); return true; }
    return false;
}

void SharksSys::draw_wildlife(VkCommandBuffer cmd, const glm::mat4& vp) {
    Herds& S = H();
    if (off() || S.posed != eng.frame_number_) return;
    for (int i = 0; i < kAll; ++i) {
        const auto& s = S.shown[i]; if (!s.on) continue;
        const wild::Animal& b = S.who(i);
        const glm::vec4 c = vp * glm::vec4(b.at + glm::vec3(0, 0.5f, 0), 1);
        if (c.w < -2.0f || std::max(std::abs(c.x), std::abs(c.y)) > c.w + 3.0f) continue;
        const auto& set = S.set[b.kind]; const auto& l = set.level[wild_level(b.kind, s.away_m)];
        PushConstants pc{}; pc.model = s.root; pc.mvp = vp * s.root; pc.prev_mvp = (eng.prev_view_proj_valid_ ? eng.prev_view_proj_ : vp) * s.prev;
        const VkDeviceAddress a = S.address + (VkDeviceSize(eng.frame_number_ % kFrameOverlap) * kAll + VkDeviceSize(i)) * kStride;
        std::memcpy(&pc.color.x, &a, sizeof a); pc.color.z = float(b.coat); pc.color.w = 2.0f + float(b.kind); pc.tex_params = glm::vec4(-66.f, -1.f, 1.f, -1.f);
        vkCmdBindVertexBuffers(cmd, 0, 1, &set.buffer, &l.at); vkCmdBindIndexBuffer(cmd, set.buffer, set.index_at, VK_INDEX_TYPE_UINT32);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof pc, &pc); vkCmdDrawIndexed(cmd, l.count, 1, l.start, 0, 0);
    }
}

// The pipeline for the sun's maps: the people's (clutter_shadow.cpp hands its settings over), with this mesh's one stream.
void SharksSys::wildlife_shadow_init(const void* config) {
    Herds& S = H();
    vkpipe::GraphicsPipelineConfig c = *static_cast<const vkpipe::GraphicsPipelineConfig*>(config);
    if (S.shadow) vkDestroyPipeline(eng.device_, S.shadow, nullptr);
    if (!S.shadow_vert) S.shadow_vert = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/wild_shadow.vert.spv");
    S.shadow = VK_NULL_HANDLE; if (!S.shadow_vert) return;
    c.vert = S.shadow_vert; c.layout = eng.pipeline_layout_; c.vbindings = { { 0, sizeof(Stream), VK_VERTEX_INPUT_RATE_VERTEX } };
    c.vattrs = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 2, 0, VK_FORMAT_R32G32_SFLOAT, 24 } };
    S.shadow = vkpipe::build_graphics_pipeline(eng.device_, c);
}
void SharksSys::draw_wildlife_shadows(VkCommandBuffer cmd, const glm::mat4& light) {
    Herds& S = H();
    if (off() || !S.shadow || S.posed != eng.frame_number_) return;
    bool bound = false;
    for (int i = 0; i < kAll; ++i) {
        const auto& s = S.shown[i]; if (!s.on || s.away_m > 90.0f) continue;
        const wild::Animal& b = S.who(i); const auto& set = S.set[b.kind]; const auto& l = set.level[std::max(1, wild_level(b.kind, s.away_m))];
        if (!bound) { bound = true; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.shadow); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.pipeline_layout_, 0, 1, &eng.scene_desc_set_, 0, nullptr); }
        PushConstants pc{}; pc.model = s.root; pc.mvp = light * s.root;
        const VkDeviceAddress a = S.address + (VkDeviceSize(eng.frame_number_ % kFrameOverlap) * kAll + VkDeviceSize(i)) * kStride; std::memcpy(&pc.color.x, &a, sizeof a);
        vkCmdBindVertexBuffers(cmd, 0, 1, &set.buffer, &l.at); vkCmdBindIndexBuffer(cmd, set.buffer, set.index_at, VK_INDEX_TYPE_UINT32);
        vkCmdPushConstants(cmd, eng.pipeline_layout_, kPushConstantStages, 0, sizeof pc, &pc); vkCmdDrawIndexed(cmd, l.count, 1, l.start, 0, 0);
    }
}
}  // namespace vibe
