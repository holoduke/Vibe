// CLOTH THAT IS SIMULATED, the engine's part (2027-01-01; engine/drape.h, shaders/drape.comp; docs/systems/characters.md "Cloth that is
// simulated"). Each frame the nearest people drawn with their finest mesh get a place on the card; an outfit's net of particles is made by a
// worker when somebody in it comes near. Nothing of it is on the CPU but who they are and how they move.
// VIBE_NO_DRAPE=1: everybody's clothes as they are skinned. VIBE_DRAPE=<spring>,<drag>,<squeeze>,<bend>,<rounds>: its numbers.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/drape.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/limbs.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine/state/tps.h"
#include "engine/log.h"
#include "engine/seg_pack.h"
#include "engine/mesh.h"            // (gpu_async_submit)
#include "engine/vk_initializers.h"
#include "engine/vk_pipelines.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include <glm/gtc/matrix_transform.hpp>

namespace vibe {
namespace {
struct SlotRow {      // (drape.comp Slot, std430)
    glm::vec4 turn[3], down, push, wind;
    glm::uvec4 at, how;
    glm::vec4 tune, arm[20];
};
static_assert(sizeof(SlotRow) == 29 * 16);

struct Tune { float spring = 90.0f, drag = 7.0f, squeeze = 0.35f, bend = 0.10f; int rounds = 4; };
const Tune& tune() {
    static const Tune t = [] {
        Tune v;
        if (const char* e = std::getenv("VIBE_DRAPE")) std::sscanf(e, "%f,%f,%f,%f,%d", &v.spring, &v.drag, &v.squeeze, &v.bend, &v.rounds);      // VIBE_DRAPE=<spring 1/s2>,<drag 1/s>,<squeeze 0..1>,<bend 0..1>,<rounds>: the simulated cloth's numbers (90,7,0.35,0.1,8)
        v.rounds = std::clamp(v.rounds, 2, 32) & ~1;
        return v;
    }();
    return t;
}
constexpr VkDeviceSize kParamsStride = sizeof(SlotRow) * DrapeSys::kSlots;
glm::mat3 turn_of(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) r[k] /= std::max(glm::length(r[k]), 1e-6f);
    return r;
}
} // namespace

VkBuffer DrapeSys::make(VkDeviceSize size, VkBufferUsageFlags use, bool host, VmaAllocation& a, void** map) {
    VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = size; bci.usage = use;
    VmaAllocationCreateInfo aci{};
    aci.usage = host ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (host) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    VkBuffer b = VK_NULL_HANDLE;
    vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &b, &a, &info), "drape buffer");
    if (map) *map = info.pMappedData;
    return b;
}

void DrapeSys::create() {
    if (!scene_) scene_ = make(sizeof(glm::vec4) * (kOutVec4 + 2ull * kParticles), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, scene_a_);
    const VkDescriptorBufferInfo bi{ scene_, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = eng.scene_desc_set_; w.dstBinding = kBinding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
}

void DrapeSys::init() {
    static const bool kOff = std::getenv("VIBE_NO_DRAPE") != nullptr;      // VIBE_NO_DRAPE=1: nobody's clothes are simulated on the card (as they are skinned)
    static_assert(kSlots <= 64 && kOutVec4 == 8 + 12 * 8704, "shaders/cube_skin.vert, drape.comp read these places");
    if (kOff || pipe_[0] || !scene_ || !eng.people_ || !eng.people_->ok) return;
    module_ = vkpipe::load_shader_module(eng.device_, std::string(VIBE_SHADER_DIR) + "/drape.comp.spv");
    if (!module_) { log::warn("[drape] drape.comp.spv missing: clothes as they are skinned"); return; }
    state_ = make(sizeof(glm::vec4) * (7ull * kParticles + 20ull * kSlots), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false, state_a_);
    params_ = make(kParamsStride * kFrameOverlap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, params_a_, &params_map_);

    VkDescriptorSetLayoutBinding lb[7]{};
    for (uint32_t i = 0; i < 7; ++i) lb[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    lci.bindingCount = 7; lci.pBindings = lb;
    vk_check(vkCreateDescriptorSetLayout(eng.device_, &lci, nullptr, &set_layout_), "drape set layout");
    const VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 7 * kPacks * kFrameOverlap };
    VkDescriptorPoolCreateInfo pci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pci.maxSets = kPacks * kFrameOverlap; pci.poolSizeCount = 1; pci.pPoolSizes = &ps;
    vk_check(vkCreateDescriptorPool(eng.device_, &pci, nullptr, &pool_), "drape pool");
    VkDescriptorSetAllocateInfo dai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dai.descriptorPool = pool_; dai.descriptorSetCount = 1; dai.pSetLayouts = &set_layout_;
    for (Pack& p : packs_) for (VkDescriptorSet& s : p.set) vk_check(vkAllocateDescriptorSets(eng.device_, &dai, &s), "drape set");
    const VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 12 };
    VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &set_layout_; pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pcr;
    vk_check(vkCreatePipelineLayout(eng.device_, &pli, nullptr, &layout_), "drape layout");
    for (int32_t stage = 0; stage < 3; ++stage) {
        const VkSpecializationMapEntry e{ 0, 0, 4 };
        const VkSpecializationInfo si{ 1, &e, 4, &stage };
        VkComputePipelineCreateInfo cci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cci.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module_, "main", &si };
        cci.layout = layout_;
        vk_check(vkCreateComputePipelines(eng.device_, vkpipe::pipeline_cache(), 1, &cci, nullptr, &pipe_[stage]), "drape pipeline");
    }
}

void DrapeSys::release(Pack& p) {
    for (int k = 0; k < 2; ++k) { eng.retire_buffer(p.buf[k], p.alloc[k]); p.buf[k] = VK_NULL_HANDLE; p.alloc[k] = nullptr; }
    p.net = {}; p.mesh = nullptr; p.count = 0; p.st = Pack::Empty;
}

void DrapeSys::destroy() {
    for (Pack& p : packs_) {
        jobs::wait(p.job);
        if (p.st == Pack::Copying) gpu_async_reap(eng.device_, true);
        for (int k = 0; k < 2; ++k) if (p.buf[k]) { vmaDestroyBuffer(eng.allocator_, p.buf[k], p.alloc[k]); p.buf[k] = VK_NULL_HANDLE; }
        p.net = {}; p.mesh = nullptr; p.st = Pack::Empty;
        for (VkDescriptorSet& s : p.set) s = VK_NULL_HANDLE;
    }
    for (Slot& s : slots_) s = Slot{};
    for (VkPipeline& p : pipe_) { if (p) vkDestroyPipeline(eng.device_, p, nullptr); p = VK_NULL_HANDLE; }
    if (module_) vkDestroyShaderModule(eng.device_, module_, nullptr);
    if (layout_) vkDestroyPipelineLayout(eng.device_, layout_, nullptr);
    if (pool_) vkDestroyDescriptorPool(eng.device_, pool_, nullptr);
    if (set_layout_) vkDestroyDescriptorSetLayout(eng.device_, set_layout_, nullptr);
    if (state_) vmaDestroyBuffer(eng.allocator_, state_, state_a_);
    if (params_) vmaDestroyBuffer(eng.allocator_, params_, params_a_);
    if (scene_) vmaDestroyBuffer(eng.allocator_, scene_, scene_a_);
    module_ = VK_NULL_HANDLE; layout_ = VK_NULL_HANDLE; pool_ = VK_NULL_HANDLE; set_layout_ = VK_NULL_HANDLE;
    state_ = params_ = scene_ = VK_NULL_HANDLE; params_map_ = nullptr;
}

DrapeSys::Pack* DrapeSys::pack_of(const SkinMesh* mesh) {
    for (Pack& p : packs_) if (p.mesh == mesh && p.st != Pack::Empty) return &p;
    return nullptr;
}

// Whose outfits' nets are on the card: `want` by distance.
void DrapeSys::stream(const std::vector<std::pair<float, const SkinMesh*>>& want) {
    for (const auto& [d, m] : want) if (Pack* p = pack_of(m)) p->used = eng.frame_number_;
    for (Pack& p : packs_) {
        if (p.st == Pack::Copying && p.copied) {
            for (uint32_t f = 0; f < kFrameOverlap; ++f) {
                const VkDescriptorBufferInfo bi[7] = { { p.buf[0], 0, VK_WHOLE_SIZE }, { p.buf[1], 0, VK_WHOLE_SIZE }, { eng.body_palette_buf_, 0, VK_WHOLE_SIZE },
                    { eng.sys<FaceMixSys>().buffer(), 0, VK_WHOLE_SIZE }, { state_, 0, VK_WHOLE_SIZE }, { scene_, 0, VK_WHOLE_SIZE }, { params_, kParamsStride * f, kParamsStride } };
                VkWriteDescriptorSet w[7]{};
                for (uint32_t i = 0; i < 7; ++i) {
                    w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[i].dstSet = p.set[f]; w[i].dstBinding = i; w[i].descriptorCount = 1;
                    w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &bi[i];
                }
                vkUpdateDescriptorSets(eng.device_, 7, w, 0, nullptr);      // (a pack is filled again a second after its last use at the soonest: no frame in flight has the set)
            }
            p.st = Pack::In;
        }
        if (p.st != Pack::Reading || p.job.busy()) continue;
        if (p.net.particles.empty()) { p.st = Pack::Bad; continue; }      // (no cloth, or no room known: not asked for again while it stays here)
        p.count = uint32_t(p.net.particles.size());
        const VkDeviceSize a = p.net.particles.size() * sizeof(drape::Particle), b = p.net.ring.size() * 2, c = (p.net.of.size() * 2 + 15) & ~size_t(15);
        p.buf[0] = make(a, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, p.alloc[0]);
        p.buf[1] = make(b, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, p.alloc[1]);
        void* map = nullptr;
        VmaAllocation stage_a = nullptr;
        const VkBuffer stage = make(a + b + c, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, stage_a, &map);
        auto* to = static_cast<uint8_t*>(map);
        std::memcpy(to, p.net.particles.data(), size_t(a));
        std::memcpy(to + a, p.net.ring.data(), size_t(b));
        std::memset(to + a + b, 0, size_t(c));
        std::memcpy(to + a + b, p.net.of.data(), p.net.of.size() * 2);
        vmaFlushAllocation(eng.allocator_, stage_a, 0, VK_WHOLE_SIZE);
        p.net = {};
        p.copied = false;
        p.st = Pack::Copying;
        const VkDeviceSize map_at = sizeof(glm::vec4) * (kSlots + VkDeviceSize(&p - packs_) * kMapVec4);
        gpu_async_submit(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_,
            [=, n = p.buf[0], r = p.buf[1], s = scene_](VkCommandBuffer cmd) {
                const VkBufferCopy x{ 0, 0, a }, y{ a, 0, b }, z{ a + b, map_at, c };
                vkCmdCopyBuffer(cmd, stage, n, 1, &x); vkCmdCopyBuffer(cmd, stage, r, 1, &y); vkCmdCopyBuffer(cmd, stage, s, 1, &z);
            },
            [al = eng.allocator_, stage, stage_a, done = &p.copied] { vmaDestroyBuffer(al, stage, stage_a); *done = true; });
    }
    for (const auto& [d, m] : want) {      // (one a frame)
        if (pack_of(m)) continue;
        const auto file = eng.people_->body_files.find(m);
        if (file == eng.people_->body_files.end()) continue;
        Pack* to = nullptr;
        for (Pack& p : packs_) {
            if (p.st == Pack::Empty) { to = &p; break; }
            if ((p.st == Pack::In || p.st == Pack::Bad) && p.used + 90 < eng.frame_number_ && (!to || p.used < to->used)) to = &p;
        }
        if (!to) return;
        release(*to);
        to->st = Pack::Reading; to->mesh = m; to->used = eng.frame_number_;
        if (!room_) room_ = std::make_shared<std::vector<uint8_t>>();
        jobs::run_long(to->job, [to, room = room_, path = file->second, scale = eng.body_scale_, nv = m->vertex_count] {
            static std::mutex once;
            {
                const std::lock_guard lock(once);
                if (room->empty() && !segpack::read_file_or_packed("assets/people_mh/cloth.room", *room)) { log::warn("[drape] assets/people_mh/cloth.room is not there: clothes as they are skinned"); room->assign(1, 0); }
            }
            std::vector<uint8_t> raw;
            const size_t name = path.rfind("mh_"), end = path.rfind("_lod0");
            if (name == path.npos || end == path.npos || end < name || !segpack::read_file_or_packed(path, raw)) return;
            if (!drape::build(raw, scale, drape::room_of(*room, std::string_view(path).substr(name + 3, end - name - 3), nv), to->net)) to->net = {};
        });
        return;
    }
}

bool DrapeSys::place(Slot& s, uint32_t count) {
    std::array<std::pair<uint32_t, uint32_t>, kSlots> taken;
    int n = 0;
    for (const Slot& o : slots_) if (&o != &s && o.count) taken[size_t(n++)] = { o.base, o.count };
    std::sort(taken.begin(), taken.begin() + n);
    uint32_t at = 0;
    for (int i = 0; i < n; ++i) { if (taken[size_t(i)].first >= at + count) break; at = taken[size_t(i)].first + taken[size_t(i)].second; }
    if (at + count > kParticles) return false;
    s.base = at; s.count = count; s.fresh = true;
    return true;
}

float DrapeSys::drawn(const MpAvatar* who, const SkinMesh* body) const {
    if (!pipe_[0]) return 0.0f;
    for (const Slot& s : slots_) if (s.shown && s.who == who && s.mesh == body && s.id == who->id) return kDrawn + float(&s - slots_);
    return 0.0f;
}

bool DrapeSys::record(VkCommandBuffer cmd) {
    for (Slot& s : slots_) s.shown = false;
    if (!pipe_[0] || !eng.people_ || !eng.people_->ok || !eng.body_palette_buf_) return false;
    // ---- who: the nearest whose finest mesh is drawn
    struct Cand { float d; const MpAvatar* a; const SkinMesh* m; int mh; };
    std::array<Cand, 64> cand;
    int nc = 0;
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;
    auto add = [&](const MpAvatar& a, int outfit) {
        const int mh = mh_of_build(int(a.build));
        if (mh < 0 || !eng.people_->mh_ok[mh] || a.palette < 0 || a.mesh_lod != 0 || nc == int(cand.size())) return;
        const SkinMesh* m = &eng.people_->bodies[a.build][outfit][0];
        if (m->rest.vertex_buffer) cand[size_t(nc++)] = { glm::distance(glm::vec3(a.model[3]) + glm::vec3(0.0f, 1.2f, 0.0f), eye), &a, m, mh };
    };
    if (eng.tps_ && eng.tps_->on && eng.tps_->av.drawn) add(eng.tps_->av, mh_of_build(eng.player_build_) >= 0 ? people_mh_player_look(mh_of_build(eng.player_build_), eng.sys<BodySys>().player_outfit_now()).outfit : 0);
    for (const MpAvatar& a : eng.npc_bodies_) {
        if (!a.id || !a.drawn || !a.person || a.mesh_lod != 0) continue;
        const PersonLook L = people_look(a.person, a.dress);
        if (L.mh >= 0 && L.mh == mh_of_build(int(a.build))) add(a, L.outfit);
    }
    std::sort(cand.begin(), cand.begin() + nc, [](const Cand& a, const Cand& b) { return a.d < b.d; });
    std::vector<std::pair<float, const SkinMesh*>> want;
    for (int i = 0; i < std::min(nc, kSlots + 2); ++i) want.emplace_back(cand[size_t(i)].d, cand[size_t(i)].m);
    stream(want);
    // ---- their places: who had one keeps it
    nc = std::min(nc, kSlots);
    std::array<int, kSlots> of;
    of.fill(-1);
    std::array<bool, kSlots> kept{};
    for (int c = 0; c < nc; ++c) for (int s = 0; s < kSlots; ++s)
        if (slots_[s].who == cand[size_t(c)].a && slots_[s].id == cand[size_t(c)].a->id && slots_[s].mesh == cand[size_t(c)].m) { of[size_t(c)] = s; kept[size_t(s)] = true; }
    for (int s = 0; s < kSlots; ++s) if (!kept[size_t(s)]) slots_[s] = Slot{};
    for (int c = 0; c < nc; ++c) {
        const Cand& C = cand[size_t(c)];
        const Pack* p = pack_of(C.m);
        if (!p || p->st != Pack::In) { if (of[size_t(c)] >= 0) { slots_[of[size_t(c)]] = Slot{}; of[size_t(c)] = -1; } continue; }
        if (of[size_t(c)] >= 0) continue;
        for (int s = 0; s < kSlots; ++s) if (!kept[size_t(s)]) {
            Slot& S = slots_[s];
            S.who = C.a; S.id = C.a->id; S.mesh = C.m;
            if (place(S, p->count)) { of[size_t(c)] = s; kept[size_t(s)] = true; } else S = Slot{};
            break;
        }
    }
    static const bool kLog = std::getenv("VIBE_LOG_DRAPE") != nullptr;      // VIBE_LOG_DRAPE=1: once a second whose clothes are simulated, how many particles, what the pass costs the card; which outfits' nets are there
    if (kLog && eng.frame_number_ % 60 == 30) {
        std::string line;
        for (const Pack& p : packs_) if (p.mesh) line += std::string(" ") + "-rcI!"[int(p.st)] + eng.people_->body_files[p.mesh].substr(17);
        log::infof("[drape] %d near with their finest mesh; nets:%s", nc, line.c_str());
    }
    // ---- how each of them moves
    const float dt = std::clamp(eng.last_frame_dt_, 1.0f / 240.0f, 1.0f / 30.0f);
    const uint32_t f = uint32_t(eng.frame_number_ % kFrameOverlap);
    auto* rows = reinterpret_cast<SlotRow*>(static_cast<uint8_t*>(params_map_) + kParamsStride * f);
    const float tan_half = eng.current_frame_view_.proj[1][1] != 0.0f ? 1.0f / std::abs(eng.current_frame_view_.proj[1][1]) : 0.7f;
    glm::uvec4 head[kSlots]{};
    int n = 0;
    for (int c = 0; c < nc; ++c) {
        if (of[size_t(c)] < 0) continue;
        const Cand& C = cand[size_t(c)];
        Slot& S = slots_[of[size_t(c)]];
        const Pack& p = *pack_of(C.m);
        const MpAvatar& a = *C.a;
        const glm::mat3 R = turn_of(a.model);
        const glm::vec3 at(a.model[3]);
        if (S.frame + 1 != eng.frame_number_ || glm::distance(at, S.at) > 3.0f) S.fresh = true;
        if (S.fresh) { S.turn = R; S.at = at; S.speed = glm::vec3(0.0f); }
        const glm::vec3 v = (at - S.at) / std::max(eng.last_frame_dt_, 1e-3f), was = S.speed;
        S.speed += (v - S.speed) * (1.0f - std::exp(-dt / 0.07f));
        glm::vec3 push = S.fresh ? glm::vec3(0.0f) : -(S.speed - was) / dt;
        if (const float l = glm::length(push); l > 20.0f) push *= 20.0f / l;
        const glm::mat3 back = glm::transpose(R), turn = back * S.turn;      // (last frame's own space -> this one's)
        SlotRow& r = rows[of[size_t(c)]];
        r = SlotRow{};
        for (int k = 0; k < 3; ++k) r.turn[k] = glm::vec4(turn[0][k], turn[1][k], turn[2][k], 0.0f);
        const float px = 1.8f / (std::max(C.d, 0.1f) * tan_half) * 0.5f * float(eng.swapchain_extent_.height);      // (body_mesh_lod: the next mesh comes at 300)
        r.down = glm::vec4(back * glm::vec3(0.0f, -9.81f, 0.0f), dt);
        r.push = glm::vec4(back * push, glm::smoothstep(300.0f, 380.0f, px));
        r.wind = glm::vec4(back * (glm::vec3(eng.wind_vel_.x, 0.0f, eng.wind_vel_.z) * (0.35f * eng.sys<LimbsSys>().open_air(at))), eng.anim_time_);
        r.at = glm::uvec4(uint32_t(a.palette), p.count, S.base, kOutVec4 + 2u * S.base);
        r.tune = glm::vec4(tune().spring, tune().drag, tune().squeeze, tune().bend);
        // the arms and hands: what presses the cloth in
        const auto joints = eng.people_->rest_of(int(a.build));
        static const std::array<std::array<int, 7>, 2> kArm = [&] {
            std::array<std::array<int, 7>, 2> b{};
            for (int s = 0; s < 2; ++s) { const std::string side = s ? "Right" : "Left"; int k = 0; for (const char* w : { "ForeArm", "Hand", "HandIndex1", "HandPinky1", "HandIndex3", "HandPinky3", "HandMiddle1" }) b[size_t(s)][size_t(k++)] = eng.sys<BodySys>().body_bone((side + w).c_str()); }
            return b;
        }();
        uint32_t caps = 0;
        for (uint32_t s = 0; s < 2; ++s) {
            const auto& b = kArm[s];
            auto cap = [&](int x, int y, int bone_y, float radius) {
                if (x < 0 || y < 0 || size_t(std::max(x, y)) >= joints.size()) return;
                r.arm[2 * caps] = glm::vec4(joints[size_t(x)], radius * eng.body_scale_);
                r.arm[2 * caps + 1] = glm::vec4(joints[size_t(y)], glm::uintBitsToFloat(uint32_t(x) | uint32_t(bone_y) << 8 | (s + 1u) << 16));
                ++caps;
            };
            cap(b[0], b[1], b[0], 0.036f);      // the forearm
            cap(b[1], b[2], b[1], 0.017f);      // the hand's two sides
            cap(b[1], b[3], b[1], 0.016f);
            cap(b[2], b[4], b[4], 0.010f);      // the outer fingers
            cap(b[3], b[5], b[5], 0.009f);
        }
        r.how = glm::uvec4(S.fresh ? 1u : 0u, caps, 0u, 0u);
        head[of[size_t(c)]] = glm::uvec4(uint32_t(kSlots + (&p - packs_) * kMapVec4), r.at.w, p.count, 0u);
        S.turn = R; S.at = at; S.frame = eng.frame_number_; S.shown = true; S.fresh = false;
        ++n;
    }
    if (!n) return false;
    vmaFlushAllocation(eng.allocator_, params_a_, kParamsStride * f, kParamsStride);
    // ---- the pass
    auto barrier = [&](VkPipelineStageFlags2 s0, VkAccessFlags2 a0, VkPipelineStageFlags2 s1, VkAccessFlags2 a1) {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, s0, a0, s1, a1 };
        VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
    };
    constexpr VkPipelineStageFlags2 kComp = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, kVert = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, kCopy = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    constexpr VkAccessFlags2 kRead = VK_ACCESS_2_SHADER_STORAGE_READ_BIT, kWrite = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    barrier(kVert | kComp, kWrite, kComp | kCopy, kRead | kWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT);      // (the frame before has drawn with it)
    vkCmdUpdateBuffer(cmd, scene_, 0, sizeof(head), head);
    auto stage = [&](int which, uint32_t from, uint32_t to) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[which]);
        for (int c = 0; c < nc; ++c) {
            if (of[size_t(c)] < 0) continue;
            const Pack& p = *pack_of(cand[size_t(c)].m);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &p.set[f], 0, nullptr);
            const uint32_t pc[3] = { uint32_t(of[size_t(c)]), from, to };
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
            vkCmdDispatch(cmd, (p.count + 63) / 64, 1, 1);
        }
    };
    stage(0, 0, 0);
    for (int k = 0; k < tune().rounds; ++k) { barrier(kComp, kWrite, kComp, kRead | kWrite); stage(1, uint32_t(k & 1), uint32_t(1 - (k & 1))); }
    barrier(kComp, kWrite, kComp, kRead | kWrite);
    stage(2, 0, 0);
    barrier(kComp | kCopy, kWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT, kVert, kRead);
    if (kLog && eng.frame_number_ % 60 == 0) {
        float ms = -1.0f;
        for (uint32_t k = 0; k < eng.prof_ema_count_; ++k) if (eng.prof_ema_[k].name && std::strcmp(eng.prof_ema_[k].name, "drape") == 0) ms = eng.prof_ema_[k].ms;
        std::string line;
        uint32_t all = 0;
        for (const Slot& s : slots_) if (s.shown) { all += s.count; line += " [" + std::to_string(s.id) + ": " + std::to_string(s.count) + " at " + std::to_string(s.base) + "]"; }
        log::infof("[drape] %d people, %u particles, GPU %.3f ms%s", n, all, double(ms), line.c_str());
    }
    return true;
}

} // namespace vibe
