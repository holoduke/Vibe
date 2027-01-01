// CAR DAMAGE, the engine's side (2026-11-27; the maths: engine/car_damage.h; docs/ARCHITECTURE.md
// "Cars: damage"). After the study of the reference off-road game, its plan E, C and D:
//
//   blows        the simulated car's body reports what it touches (PhysicsWorld::vehicle_take_contacts:
//                where, the way out, the speed the two met at and slid at). A contact that begins
//                is a blow, one that goes on a scrape (taken every 0.1 s). A players' car it strikes
//                that this machine may move (as cars_collide decides) is struck too, from its side.
//   pieces       bumpers, bonnet, mirrors, doors (cut out of body.mesh at load: jeep_load) lose hit
//                points by the blows near them, hang loose under half (car_piece_m), and at none
//                fall off as a tumbling box of the physics with the piece drawn on it (40 s, then
//                they lie where they are; beyond 250 m they are gone).
//   the body     the cage is bent by the blows; the skin bound to it is bent with it, and the marks'
//                own dents and scratches are put in. Each damaged car gets its own copies of its
//                bending meshes (copy on write: the kind's meshes are shared with the NPC traffic)
//                and these are written again when it changes - at most every 0.12 s, only within
//                400 m. A scratch reaches the shader as the length of the vertex normal (1 clean ..
//                2 to the primer; cube.frag "A DAMAGED CAR") for the parts drawn with tex_params.w -2.
//   the network  the machine that simulates a car tells its damage when it changes (at most 4 times a
//                second) and every 5 s (net::Session::send_car_damage, protocol 15); the others show it.
//
// A car never struck has no entry here and costs nothing. Hooks: VIBE_LOG_CAR_DAMAGE=1 (every
// blow, every piece that falls, the cost every 300 frames), VIBE_TEST_CAR_HITS=<car>[,<frame>]
// (a set of blows to that car at that frame - for a picture), VIBE_NO_CAR_DAMAGE=1 (none of it).
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/smoke.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/gpu_particles.h"
#include "engine/vk_engine/player/gun_fx_api.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/state/car_damage.h"
#include "engine/vk_engine/state/part_blas.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/car_damage.h"
#include "engine/northbank_cars.h"
#include "engine/car_panel_motion.h"
#include "engine/rolling_tyre.h"
#include "engine/car_panel_field.h"
#include "game/car_review.h"
#include "engine/car_sheet.h"
#include "engine/panel_mesh.h"
#include "engine/car_crashfx.h"
#include "engine/car_engine_damage.h"
#include <map>
#include <unordered_map>
#include <string_view>
#include "engine/car_landing.h"
#include "npc/car_slide.h"
#include "engine/race_track.h"
#include "engine/audio.h"
#include "engine/world_sound.h"
#include "engine/net/net.h"
#include "npc/npc.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/vk_initializers.h"
#include "engine/globe.h"
#include "engine/fn_part.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace vibe {

namespace {
using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }
bool g_log() { static const bool b = std::getenv("VIBE_LOG_CAR_DAMAGE") != nullptr; return b; }
void log_wheel_damage(const char* direction,uint16_t key,const car_damage::State& s) {
    for (int w=0;w<4;++w) {
        const auto b=s.hub_bend[w];
        if (b==glm::vec3(0) && s.wheel_hp[w]>=car_damage::kWheelHp && !s.arm_peak[w]) continue;
        log::infof("[car damage] %s key %04X gen %u wheel %d hp %.2f bend %.4f %.4f %.4f flat %d arm %.4f",
                   direction,unsigned(key),unsigned(s.gen),w,double(s.wheel_hp[w]),
                   double(b.x),double(b.y),double(b.z),int((s.flat>>w)&1),double(s.arm_peak[w]));
    }
}
bool g_off() { static const bool b = std::getenv("VIBE_NO_CAR_DAMAGE") != nullptr; return b; }
bool land_test() { static const bool b = std::getenv("VIBE_TEST_LAND") != nullptr; return b; }      // <frame>,<what>,<km/h>[;<what>,<km/h>...]: the driven car off the race track's kicker / table, or dropped (drop<h>, nose<h>, side<h>), its landing logged
bool land_log() { static const bool b = std::getenv("VIBE_LOG_LANDING") || land_test(); return b; }      // every landing of the driven car: how fast it met the ground, what the body met and what was dealt (car_landing.h)
int first_bit(unsigned v) { for (int i = 0; i < 16; ++i) if (v & (1u << i)) return i; return 0; }
// Each index buffer owns its LOD ranges. A refined panel can have more
// indices than the original mesh and all its LODs combined, so checking
// the old ranges against its size can select a tiny slice of bodywork.
// Reset the fade too, since its old command addresses the previous mesh.
template<class Part>
void use_car_geometry(Part& draw, const Part& source) {
    draw.mesh = source.mesh;
    draw.vehicle_slot = source.vehicle_slot; draw.vehicle_gen = source.vehicle_gen;
    draw.blas = source.blas;
    draw.blas_buf = source.blas_buf;
    draw.blas_alloc = source.blas_alloc;
    draw.blas_addr = source.blas_addr;
    draw.blas_id = source.blas_id;      // (a kind's structure is compacted - jeep.cpp upload_vehicle_parts; its number travels with it: state/part_blas.h)
    draw.blas_live_gen = 0;
    draw.lod_levels = source.lod_levels; draw.lod_whole = source.lod_whole;
    for (int i=0; i<source.lod_levels; ++i) {
        draw.lod_first[i] = source.lod_first[i];
        draw.lod_count[i] = source.lod_count[i];
        draw.lod_error[i] = source.lod_error[i];
    }
    draw.lod_shown = draw.lod_from = -2;
}

const glm::mat4 kHidden = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -20000.0f, 0.0f));
}  // namespace

void VulkanEngine::CarDamageState::Car::replay_geometry(std::vector<CastleMeshGpu>& draw,size_t first,int slot) {
    if (!model || orig.empty() || (slot>=0 && slot==pending_set)) return;
    const auto& src=slot<0 ? orig:own[slot];
    for (size_t i=0;i<src.size() && i<model->parts.size();++i) {
        const auto k=first+model->parts[i].offset;
        if (k<draw.size()) use_car_geometry(draw[k],src[i]);
    }
}

void VulkanEngine::CarDamageState::Model::pack_spare(std::shared_future<void> shared) {
    settle();
    packing = std::async(std::launch::async, [this, shared] {
        if (shared.valid()) shared.wait();
        for (Part& P : parts) {
            if (P.verts.empty()) continue;
            if (!P.spare) P.spare = std::make_shared<PackedMesh>();
            if (P.spare->empty()) P.spare->pack(P.verts, P.idx);
            std::vector<Vertex>().swap(P.verts); std::vector<uint32_t>().swap(P.idx);
        }
    });
}

void VulkanEngine::CarDamageState::Model::unpack_parts() {
    for (Part& P : parts) if (P.verts.empty() && P.spare) P.spare->unpack(P.verts, P.idx);
}

const std::vector<bullet_mark::Panel>& VulkanEngine::CarDamageState::Model::sheets() {
    if (panels_made) return panels;
    settle();
    panels_made = true;
    const auto t0 = Clock::now();
    std::vector<Vertex> verts;
    for (const Part& P : parts) {
        if (!P.sheet || !P.spare || P.spare->empty()) continue;
        auto& panel = panels.emplace_back();
        panel.offset = P.offset;
        P.spare->unpack(verts, panel.indices);
        panel.positions.reserve(verts.size());
        for (const Vertex& v : verts) panel.positions.push_back(v.position);
        panel.build();
    }
    if (g_log()) log::infof("[car damage] %zu panels to shoot at, unpacked in %.1f ms", panels.size(), ms_since(t0));
    return panels;
}

const car_damage::Cage* VulkanEngine::CarDamageState::cage_of(const std::string& dir) {
    auto mit = models.find(dir);
    if (mit == models.end() || !mit->second || mit->second->parts.empty()) return nullptr;
    auto& M = *mit->second;
    if (!M.cage.valid()) {
        const auto t0 = Clock::now();
        M.settle();
        std::vector<glm::vec3> pts;
        std::vector<Vertex> spare; std::vector<uint32_t> spare_idx;
        for (const auto& P : M.parts) {
            if (P.inner) continue;
            if (P.verts.empty() && P.spare) P.spare->unpack(spare, spare_idx);
            for (const Vertex& v : P.verts.empty() ? spare : P.verts) pts.push_back(v.position);
        }      // (the parts behind the pieces are inside the outline: not the cage's)
        northbank::tyre_shoulders(dir,pts,M.shape.wheel,M.shape.wheel_r);
        M.cage = car_damage::build_cage(pts.data(), pts.size(), M.shape.lo, M.shape.hi);
        car_damage::frames(M.cage, true, M.rest_f);
        ms_bind += ms_since(t0);
    }
    return &M.cage;
}

// The damage of a car; made (with its kind's cage) at its first blow when `make`.
VulkanEngine::CarDamageState::Car* VulkanEngine::CarDamageState::car(const JeepState& J, bool make) {
    CarDamageState& X = *this;
    auto it = X.cars.find(&J);
    if (it != X.cars.end()) return it->second.get();
    if (!make) return nullptr;
    auto mit = X.models.find(J.dir);
    if (mit == X.models.end() || !mit->second || mit->second->parts.empty()) return nullptr;
    auto& M = *mit->second;
    cage_of(J.dir);
    if (!M.bound && !M.binding.valid()) {
        // (the skin's binding: every vertex against the cage's triangles - a tenth of a second or
        //  so for a whole car, so on a worker thread; the body is bent once it is there)
        VulkanEngine::CarDamageState::Model* mp = &M;
        M.settle();
        M.binding = std::async(std::launch::async, [mp]() {
            mp->unpack_parts();
            std::vector<std::vector<car_damage::Bind>> out(mp->parts.size());
            for (size_t i = 0; i < mp->parts.size(); ++i) {
                auto& part=mp->parts[i];
                car_damage::refine_panels(part.verts,part.idx,mp->shape.lo.z,mp->shape.hi.z,part.paint);
                if (part.paint && part.piece==car_damage::kFixed)
                    part.skins=car_damage::split_skins(part.verts,part.idx,mp->shape);
                if (part.paint && part.piece>0 && part.piece!=car_damage::kMirrorL && part.piece!=car_damage::kMirrorR) {
                    const bool side=part.piece==car_damage::kDoorL || part.piece==car_damage::kDoorR ||
                                    part.piece==car_damage::kWingL || part.piece==car_damage::kWingR;
                    part.lip=car_damage::panel_seam(part.verts,part.idx,mp->pieces.c[part.piece],side);
                }
                out[i].resize(mp->parts[i].verts.size());
                for (size_t v = 0; v < out[i].size(); ++v) out[i][v] = car_damage::bind_vertex(mp->cage, mp->rest_f, mp->parts[i].verts[v].position);
            }
            // the shading groups: by place (to the millimetre) and the way the vertex faces (to ~20 degrees),
            // across all the parts - the seam between a piece and the body is one surface
            std::unordered_map<uint64_t, int> ids;
            mp->group.assign(mp->parts.size(), {});
            for (size_t i = 0; i < mp->parts.size(); ++i) {
                mp->group[i].resize(mp->parts[i].verts.size());
                for (size_t v = 0; v < mp->parts[i].verts.size(); ++v) {
                    const Vertex& s = mp->parts[i].verts[v];
                    const glm::ivec3 q = glm::ivec3(glm::round(s.position * 1000.0f)) & glm::ivec3(0xFFFF);
                    const glm::ivec3 o = glm::ivec3(glm::round(glm::normalize(s.normal) * 3.0f)) + glm::ivec3(3);
                    const auto& skins=mp->parts[i].skins;
                    const uint64_t skin=skins.empty() ? 0u:skins[v];
                    const uint64_t key = uint64_t(q.x) | (uint64_t(q.y) << 16) | (uint64_t(q.z) << 32) | (uint64_t(o.x) << 48) | (uint64_t(o.y) << 52) | (uint64_t(o.z) << 56) | (skin<<60);
                    auto it = ids.find(key);
                    if (it == ids.end()) it = ids.emplace(key, int(ids.size())).first;
                    mp->group[i][v] = it->second;
                }
            }
            std::vector<std::vector<glm::vec3>> pos(mp->parts.size());
            for (size_t i = 0; i < mp->parts.size(); ++i) { pos[i].resize(mp->parts[i].verts.size()); for (size_t v = 0; v < pos[i].size(); ++v) pos[i][v] = mp->parts[i].verts[v].position; }
            CarDamageState::group_normals(*mp, pos, mp->group_n0, ids.size());
            return out;
        });
    }
    auto C = std::make_unique<VulkanEngine::CarDamageState::Car>();
    C->model = mit->second;
    C->st.reset(M.cage);
    {   // (the cabin's cell, from this car's own numbers: car_deform.h - what the crumple leaves alone)
        float roof = 0.0f;
        for (const auto& b : J.boxes) roof = std::max(roof, b.center.y + b.half_extents.y);
        C->st.cell = car_deform::cell_from(J.hip, M.shape.hull_x, roof, M.shape.hi.z);
    }
    for (glm::mat4& m : C->debris_xf) m = kHidden;
    for (glm::mat4& m : C->wdebris_xf) m = kHidden;
    auto* raw = C.get();
    X.cars[&J] = std::move(C);
    return raw;
}

// One contact on car J: `p` world, `n_out` the way out of J toward what it touched.
bool VulkanEngine::CarDamageState::hit(const JeepState& J, glm::vec3 p, glm::vec3 n_out, float closing, float slide, const char* what, float half_width) {
    CarDamageState& X = *this;
    auto* C = car(J, true);
    if (!C) return false;
    if ((closing > 1.0f || slide > 1.2f) && bangs.size() < 32) bangs.push_back({ p, closing, slide });      // (its sound: sound())
    if (closing > 5.0f && fx_hits.size() < 32) fx_hits.push_back({ p, n_out, closing });                   // (its sparks: car_crashfx.cpp)
    if (auto* Cq = car(J, false)) Cq->last_closing = std::max(Cq->last_closing, closing);
    const glm::mat4 inv = glm::inverse(J.st.body);
    const glm::vec3 lp(inv * glm::vec4(p, 1.0f));
    const glm::vec3 ln(inv * glm::vec4(-n_out, 0.0f));
    const uint16_t gen = C->st.gen;
    const std::vector<glm::vec3> before = C->st.cage.pos;
    const uint16_t off = car_damage::hit(C->st, C->model->pieces, lp, ln, closing, slide, C->model->toughness, true, half_width);
    // (the car the physics simulates as a cage takes the dent there too - morphed into it, no speed given:
    //  cage_car.h morph_to - car_damage_tick)
    if (&J == self_bending) for (size_t i = 0; i < before.size(); ++i) if (glm::distance(before[i], C->st.cage.pos[i]) > 0.001f) { C->morph_pending = true; break; }
    if (C->st.gen == gen) return false;
    ++C->changes; ++X.n_hits;
    if (g_log() && (closing > 2.0f || off))
        log::infof("[car damage] %s: %s at (%.2f, %.2f, %.2f) of the car, %.1f m/s in, %.1f m/s along; cage bent %.2f m at most, %zu marks%s%s",
                   J.dir.c_str(), what, double(lp.x), double(lp.y), double(lp.z), double(closing), double(slide),
                   double(car_damage::max_displacement(C->st.cage)), C->st.marks.size(), off ? ", off: " : "",
                   off ? car_damage::piece_name(first_bit(off)) : "");
    return true;
}

// THE SOUND OF A BLOW (2026-11-30): a car struck a wall, a tree, another car and nothing was heard
// but its glass. The hardest contact of the frame sounds at the place struck: under 4 m/s a knock,
// above it a crash, as loud as they met fast (full at 16 m/s); not again within 0.15 s (one blow is
// several contacts over a few steps). A contact that slides (and does not strike) scrapes: a
// scrape's 0.6 s again every 0.3 s while it lasts, as loud as it is fast. Which clip: engine/crash_bank.h. VIBE_NO_CRASH_SOUND=1: none. VIBE_LOG_CAR_DAMAGE=1 tells.
void VulkanEngine::CarDamageState::sound(WorldSound& world, AudioEngine& audio, float dt) {
    bang_wait -= dt; crash_wait -= dt; scrape_wait -= dt;
    if (bangs.empty()) return;
    static const bool off = std::getenv("VIBE_NO_CRASH_SOUND") != nullptr;
    Bang hard{ glm::vec3(0.0f), 0.0f, 0.0f }, slid = hard;
    for (const Bang& b : bangs) {
        if (b.closing > hard.closing) hard = b;
        if (b.closing <= 1.0f && b.slide > slid.slide) slid = b;
    }
    bangs.clear();
    if (off) return;
    if (sounds == 0) {
        static_assert(int(ClipID::CarCrashLast) - int(ClipID::CarCrashFirst) + 1 == crash_bank::kFiles);
        sounds = 1;
        if (!audio.has_clip(ClipID::CarCrashFirst))      // (read soon after the start: vk_engine.cpp)
        for (int i = 0; i < crash_bank::kFiles; ++i) audio.load_clip(ClipID(int(ClipID::CarCrashFirst) + i), crash_bank::file(i));
    }
    if (sounds < 0) return;
    auto rnd = [&]() { sound_rng ^= sound_rng << 13; sound_rng ^= sound_rng >> 17; sound_rng ^= sound_rng << 5; return sound_rng; };
    // A light knock should not mute a harder impact that follows it.
    const bool crash = hard.closing > 4.0f;
    if (hard.closing > 1.0f && (crash ? crash_wait:bang_wait) <= 0.0f) {
        const crash_bank::Kind kind = crash ? crash_bank::severity(hard.closing, float(rnd() & 0xFFFFu) / 65535.0f) : crash_bank::Knock;
        const int clip = crash_pick.pick(kind, rnd());
        const ClipID id = ClipID(int(ClipID::CarCrashFirst) + clip);
        const float vol = crash ? glm::clamp(0.35f + 0.65f * (hard.closing - 4.0f) / 12.0f, 0.35f, 1.0f) : glm::clamp(0.25f + 0.15f * hard.closing, 0.25f, 0.85f);
        world.play_at(id, hard.p, vol, 0.10f, 0.05f);
        bang_wait = crash ? 0.15f : 0.4f;       // (a car held against a wall knocks, it does not rattle)
        if (crash) crash_wait=bang_wait;
        if (crash) { ++crash_seq; crash_p = hard.p; crash_v = hard.closing; }      // (THE CROWD: people near look - npc_world.cpp)
        if (g_log()) log::infof("[car damage] sound: %s at %.1f m/s, volume %.2f", crash_bank::file(clip).c_str(), double(hard.closing), double(vol));
    }
    if (slid.slide > 1.2f && scrape_wait <= 0.0f) {
        world.play_at(ClipID(int(ClipID::CarCrashFirst) + crash_pick.pick(crash_bank::Scrape, rnd())), slid.p, glm::clamp(0.12f + slid.slide / 22.0f, 0.12f, 0.75f), 0.12f, 0.10f);
        scrape_wait = 0.3f;
    }
}

// Records into `cb`: `verts[i]` into parts[i]'s vertex buffer (made first when `create`, with `idx[i]`)
// and its ray-tracing structure built again. A part whose `verts` is empty is left as it is. The
// staging and scratch buffers go to `temp`, to be freed once the GPU is done (car_damage_tick).
void CarCrashSys::car_mesh_write(std::vector<CastleMeshGpu>& parts, const std::vector<std::vector<Vertex>>& verts,
                                  const std::vector<const std::vector<uint32_t>*>& idx, bool create, VkCommandBuffer cb,
                                  std::vector<std::pair<VkBuffer, VmaAllocation>>& temp) {
    const uint32_t shared_families[2] = { eng.graphics_queue_family_, eng.compute_queue_family_ };
    const VkSharingMode rt_sharing = eng.compute_queue_distinct_ ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    auto make_buf = [&](VkDeviceSize size, VkBufferUsageFlags usage, bool host, VkBuffer& b, VmaAllocation& a, void** map, bool rt) {
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = std::max<VkDeviceSize>(size, 16);
        bci.usage = usage;
        bci.sharingMode = rt ? rt_sharing : VK_SHARING_MODE_EXCLUSIVE;
        bci.queueFamilyIndexCount = (rt && eng.compute_queue_distinct_) ? 2u : 0u;
        bci.pQueueFamilyIndices = (rt && eng.compute_queue_distinct_) ? shared_families : nullptr;
        VmaAllocationCreateInfo aci{};
        aci.usage = host ? VMA_MEMORY_USAGE_AUTO : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (host) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo ai{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &b, &a, &ai), "car damage buffer");
        if (map) *map = ai.pMappedData;
    };
    constexpr VkBufferUsageFlags kGeo = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | /* (the batched part draws copy it: mesh_part_cull.cpp) */ VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    // the staging buffer: every part's vertices (and, made now, its indices)
    VkDeviceSize total = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        total += verts[i].size() * sizeof(Vertex);
        if (create) total += idx[i]->size() * sizeof(uint32_t);
    }
    if (total == 0) return;
    VkBuffer stage = VK_NULL_HANDLE; VmaAllocation stage_a = nullptr; void* map = nullptr;
    make_buf(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, stage, stage_a, &map, false);
    struct Copy { VkBuffer dst; VkBufferCopy r; };
    std::vector<Copy> copies;
    VkDeviceSize at = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (verts[i].empty()) continue;
        CastleMeshGpu& g = parts[i];
        if (create) {
            g.mesh = Mesh{};
            g.vehicle_slot = g.vehicle_gen = 0;      // (its own from here on: not the kind's, which streams)
            g.lod_levels = 0;       // (its own index buffer, without the coarser levels: a dented car is drawn whole - mesh_lod.h)
            make_buf(verts[i].size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | kGeo, false, g.mesh.vertex_buffer, g.mesh.vertex_alloc, nullptr, false);
            make_buf(idx[i]->size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | kGeo, false, g.mesh.index_buffer, g.mesh.index_alloc, nullptr, false);
            g.mesh.vertex_count = uint32_t(verts[i].size());
            g.mesh.index_count = uint32_t(idx[i]->size());
            const VkDeviceSize ib = idx[i]->size() * sizeof(uint32_t);
            std::memcpy(static_cast<uint8_t*>(map) + at, idx[i]->data(), size_t(ib));
            copies.push_back({ g.mesh.index_buffer, VkBufferCopy{ at, 0, ib } });
            at += ib;
            g.blas = VK_NULL_HANDLE; g.blas_buf = VK_NULL_HANDLE; g.blas_alloc = nullptr; g.blas_addr = 0;
            g.blas_id = 0; g.blas_live_gen = 0;      // (its own structure, built again in place at every dent: never compacted - not the kind's number)
        }
        eng.part_geometry_changed(g);       // (its vertices are written again: the batched draws' copy is out of date - mesh_part_cull.cpp)
        const VkDeviceSize vb = verts[i].size() * sizeof(Vertex);
        std::memcpy(static_cast<uint8_t*>(map) + at, verts[i].data(), size_t(vb));
        copies.push_back({ g.mesh.vertex_buffer, VkBufferCopy{ at, 0, vb } });
        at += vb;
    }
    vmaFlushAllocation(eng.allocator_, stage_a, 0, VK_WHOLE_SIZE);
    // the ray-tracing structures: made now (create), or built again in the same place
    std::vector<VkAccelerationStructureGeometryKHR> geoms(parts.size());
    std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos;
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
    std::vector<VkDeviceSize> scratch_off;
    VkDeviceSize scratch_total = 0;
    infos.reserve(parts.size()); ranges.reserve(parts.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        if (verts[i].empty()) continue;
        CastleMeshGpu& g = parts[i];
        const uint32_t tri_count = g.mesh.index_count / 3;
        VkAccelerationStructureGeometryTrianglesDataKHR tri{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR };
        tri.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        tri.vertexData.deviceAddress = buffer_device_address(eng.device_, g.mesh.vertex_buffer);
        tri.vertexStride = sizeof(Vertex);
        tri.maxVertex = g.mesh.vertex_count - 1;
        tri.indexType = VK_INDEX_TYPE_UINT32;
        tri.indexData.deviceAddress = buffer_device_address(eng.device_, g.mesh.index_buffer);
        VkAccelerationStructureGeometryKHR& geom = geoms[i];
        geom = VkAccelerationStructureGeometryKHR{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        geom.geometry.triangles = tri;
        geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR | VK_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT_KHR;
        VkAccelerationStructureBuildGeometryInfoKHR bgi{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
        bgi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        bgi.flags = blas_data_access_flag() | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        bgi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        bgi.geometryCount = 1;
        bgi.pGeometries = &geom;
        VkAccelerationStructureBuildSizesInfoKHR sizes{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
        g_rt.get_as_build_sizes(eng.device_, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bgi, &tri_count, &sizes);
        if (!g.blas) {
            make_buf(sizes.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                     false, g.blas_buf, g.blas_alloc, nullptr, true);
            VkAccelerationStructureCreateInfoKHR ci{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
            ci.buffer = g.blas_buf;
            ci.size = sizes.accelerationStructureSize;
            ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            vk_check(g_rt.create_as(eng.device_, &ci, nullptr, &g.blas), "car damage blas");
        }
        bgi.dstAccelerationStructure = g.blas;
        scratch_off.push_back(scratch_total);
        scratch_total += (sizes.buildScratchSize + kAsScratchPad - 1) & ~(kAsScratchPad - 1);
        infos.push_back(bgi);
        VkAccelerationStructureBuildRangeInfoKHR r{};
        r.primitiveCount = tri_count;
        ranges.push_back(r);
    }
    VkBuffer scratch = VK_NULL_HANDLE; VmaAllocation scratch_a = nullptr;
    make_buf(scratch_total + kAsScratchPad, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, false, scratch, scratch_a, nullptr, false);
    const VkDeviceAddress sbase = scratch_device_address(eng.device_, scratch);
    std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> pr(infos.size());
    for (size_t k = 0; k < infos.size(); ++k) { infos[k].scratchData.deviceAddress = sbase + scratch_off[k]; pr[k] = &ranges[k]; }
    {
        for (const Copy& c : copies) vkCmdCopyBuffer(cb, stage, c.dst, 1, &c.r);
        VkMemoryBarrier mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                             0, 1, &mb, 0, nullptr, 0, nullptr);
        if (!infos.empty()) g_rt.cmd_build_as(cb, uint32_t(infos.size()), infos.data(), pr.data());
        VkMemoryBarrier ab{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        ab.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        ab.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &ab, 0, nullptr, 0, nullptr);
    }
    temp.push_back({ scratch, scratch_a });
    temp.push_back({ stage, stage_a });
    for (auto& g : parts) if (g.blas) g.blas_addr = as_device_address(eng.device_, g.blas);
}

// A damaged car's bending meshes, bent as its damage `st` says (on a worker thread: the model is
// only read once it is bound).
std::vector<std::vector<Vertex>> VulkanEngine::CarDamageState::vertices(const Model& M, const car_damage::State& st) {
    std::vector<std::vector<Vertex>> out(M.parts.size());
    std::vector<std::vector<float>> scr(M.parts.size());
    std::vector<car_damage::Frame> nf;
    car_damage::frames(st.cage, false, nf);
    car_damage::Sheet sheet;
    if (car_damage::max_displacement(st.cage)>.025f) sheet.solve(st.cage);
    const car_lattice::PanelField field(st.cage.rest,st.impressions);
    for (size_t i = 0; i < M.parts.size(); ++i) {
        const auto& P = M.parts[i];
        out[i].resize(P.verts.size()); scr[i].resize(P.verts.size());
        for (size_t v = 0; v < P.verts.size(); ++v) {
            const Vertex& s = P.verts[v];
            glm::vec3 op, on; float sc;
            car_damage::deform(st, M.rest_f, nf, M.bind[i][v], s.position, s.normal, op, on, sc);
            sheet.apply(st,s.position,P.inner,op,sc);
            if (P.paint && !P.inner) {
                const auto panel=P.skins.empty() ? car_damage::SkinPanel::Frame:car_damage::SkinPanel(P.skins[v]);
                op+=car_damage::panel_relief(panel,P.piece,s.position,st.marks,sc);
                if (P.piece==car_damage::kBonnet)
                    op+=car_damage::bonnet_fold(s.position,M.pieces.c[P.piece],M.pieces.h[P.piece],st.marks);
            }
            if (!P.inner && field.n) {
                const auto push=field.displacement(s.position);
                op+=push;
                sc=std::max(sc,.82f*glm::smoothstep(.025f,.09f,glm::length(push)));
            }
            if (P.corner>=0) {
                // A failed lower arm follows the hub. Its upper mount
                // remains attached to the deformed body.
                const float h=(s.position.y-P.pivot.y)/P.radius;
                const auto bend=st.hub_bend[P.corner];
                auto travel=glm::vec3(bend.x,0,bend.z)*(.30f*P.radius);
                travel.x+=st.history[P.corner].track_shift;
                op+=travel*(1.f-glm::smoothstep(-.2f,.9f,h));
            } else if (P.power_unit) {
                op+=car_damage::cradle_shift(st.cage,P.rear,s.position,P.pivot,P.extent);
            }
            // The inner fender / engine bay is drawn behind a gaping
            // panel. Peel the edges only inside a compressed impact mark.
            if (!P.lip.empty() && st.hp[P.piece]<.35f*car_damage::piece_hp(P.piece)) {
                const auto r=s.position-M.pieces.c[P.piece];
                const bool side=P.piece==car_damage::kDoorL || P.piece==car_damage::kDoorR ||
                                P.piece==car_damage::kWingL || P.piece==car_damage::kWingR;
                const float seam=side ? r.z+.08f*r.y:r.x+.12f*r.z;
                float tear=0;
                for (const auto& hit:st.marks) {
                    const float fold=glm::smoothstep(.055f,.13f,hit.shortening);
                    tear=std::max(tear,fold*(1-glm::smoothstep(.1f,hit.r+.25f,glm::distance(hit.p,s.position))));
                }
                // A failed panel joint can also open a seam where a
                // narrow obstacle pressed between two structural rails.
                for (int i=0;i<field.n;++i) {
                    const auto& fold=field.folds[i];
                    const float cut=glm::smoothstep(.065f,.110f,fold.depth);
                    tear=std::max(tear,cut*fold.weight(s.position));
                }
                tear*=1-glm::smoothstep(.035f,.19f,std::abs(seam));
                const auto across=side ? glm::vec3(0,0,1):glm::vec3(1,0,0);
                // Fold back opposing lips. The kink varies along the
                // tear but is identical on duplicated vertices.
                const float along=side ? r.y:r.z;
                const float kink=std::sin(51.f*along+1.6f*std::sin(16.f*along));
                const float curl=float(P.lip[v])*tear;
                op+=curl*((.030f+.006f*kink)*across+(.021f+.009f*kink)*s.normal);
                // Turn the lighting normal with the exposed edge. Work
                // in the tangent plane so even a hard corner stays finite.
                const auto edge=across-on*glm::dot(on,across);
                const auto rolled=on-curl*(.85f+.35f*kink)*edge;
                if (glm::dot(rolled,rolled)>1.e-6f) on=glm::normalize(rolled);
                sc=std::max(sc,.97f*tear);
            }
            out[i][v].position = op;
            out[i][v].normal = on;
            out[i][v].uv = s.uv;
            scr[i][v] = sc;
        }
    }
    // THE SHADING OF A BENT SKIN (2026-11-27, "a ragged, torn edge round the dent"): each vertex's
    // normal turned as the faces round its place turned - the faces of every part that meet there,
    // so a piece's edge and the body's beside it are shaded as one surface, and a crease is a
    // rounded fold, not a row of facets that each took a different triangle of the cage's turn.
    if (M.group.size() == M.parts.size() && !M.group_n0.empty()) {
        std::vector<std::vector<glm::vec3>> pos(M.parts.size());
        for (size_t i = 0; i < M.parts.size(); ++i) { pos[i].resize(out[i].size()); for (size_t v = 0; v < pos[i].size(); ++v) pos[i][v] = out[i][v].position; }
        std::vector<glm::vec3> gn;
        group_normals(M, pos, gn, M.group_n0.size());
        for (size_t i = 0; i < M.parts.size(); ++i)
            for (size_t v = 0; v < out[i].size(); ++v) {
                const int g = M.group[i][v];
                const float l0 = glm::length(M.group_n0[size_t(g)]), l1 = glm::length(gn[size_t(g)]);
                if (l0 < 1e-9f || l1 < 1e-9f) continue;
                const glm::quat q = glm::rotation(M.group_n0[size_t(g)] / l0, gn[size_t(g)] / l1);
                const glm::vec3 n0 = glm::normalize(M.parts[i].verts[v].normal);
                out[i][v].normal = glm::normalize(q * n0);
            }
    }
    for (size_t i = 0; i < M.parts.size(); ++i)
        for (size_t v = 0; v < out[i].size(); ++v) out[i][v].normal = glm::normalize(out[i][v].normal) * (1.0f + scr[i][v]);      // (the scratch: cube.frag "A DAMAGED CAR")
    return out;
}

void VulkanEngine::CarDamageState::group_normals(const Model& M, const std::vector<std::vector<glm::vec3>>& pos, std::vector<glm::vec3>& out, size_t n) {
    out.assign(n, glm::vec3(0.0f));
    for (size_t i = 0; i < M.parts.size() && i < pos.size() && i < M.group.size(); ++i) {
        const auto& idx = M.parts[i].idx;
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            const glm::vec3 a = pos[i][idx[t]], b = pos[i][idx[t + 1]], c = pos[i][idx[t + 2]];
            const glm::vec3 fn = glm::cross(b - a, c - a);
            for (int k = 0; k < 3; ++k) out[size_t(M.group[i][idx[t + size_t(k)]])] += fn;
        }
    }
}

void CarCrashSys::car_damage_tick(float dt) {
    vibe::fn_part([&] {
    {   // (with the video memory report, VIBE_LOG_VRAM=<frame>: the cars' ray-tracing structures - the kinds' and the
        //  damaged cars' own sets (never compacted); a kind's whose compacted copy has taken over is counted apart - its
        //  original allocation is freed then, its size is in the part_blas report: docs/systems/performance.md "Video memory, December 2026")
        static const long long vr_at = [] { const char* e = std::getenv("VIBE_LOG_VRAM"); return e ? std::atoll(e) : -1LL; }();
        vibe::fn_part([&] {
        if (vr_at >= 0 && eng.frame_number_ == uint64_t(vr_at)) {
            auto bytes = [&](VmaAllocation a) { VmaAllocationInfo i{}; if (a) vmaGetAllocationInfo(eng.allocator_, a, &i); return uint64_t(a ? i.size : 0); };
            uint64_t kinds = 0, own = 0; size_t nk = 0, nc = 0, no = 0, cars = 0;
            for (const auto& g : eng.jeep_owned_) {
                if (!g.blas) continue;
                if (g.blas_id && partblas::lookup(g.blas_id, g.blas_addr) != g.blas_addr) { ++nc; continue; }
                kinds += bytes(g.blas_alloc); ++nk;
            }
            if (eng.cdmg_) for (const auto& kv : eng.cdmg_->cars) {
                ++cars;
                for (const auto& set : kv.second->own) for (const auto& g : set) if (g.blas) { own += bytes(g.blas_alloc); ++no; }
            }
            {   // (the shared geometry of the car kinds: all of it, what a car in the world shows now, and what only shows farther off than 120 m)
                struct Use { uint64_t bytes = 0; float near2 = 1e30f; const std::string* dir = nullptr; };
                std::unordered_map<VkBuffer, Use> use;
                uint64_t all = 0, shown = 0, far_only = 0;
                for (const auto& g : eng.jeep_owned_) if (g.mesh.vertex_buffer) {
                    const uint64_t b = bytes(g.mesh.vertex_alloc) + bytes(g.mesh.index_alloc);
                    if (use.emplace(g.mesh.vertex_buffer, Use{ b }).second) all += b;
                }
                const glm::vec3 eye = eng.player_.eye_position();
                const auto look = [&](const JeepState& J) {
                    for (size_t i = J.draw_first; i < J.draw_first + J.n_parts() && i < eng.jeep_draw_.size(); ++i) {
                        const CastleMeshGpu& g = eng.jeep_draw_[i];
                        const auto it = use.find(g.mesh.vertex_buffer);
                        if (it == use.end() || g.bmax.y <= -5000.0f) continue;
                        const glm::vec3 d = glm::max(glm::max(g.bmin - eye, eye - g.bmax), glm::vec3(0.0f));
                        it->second.near2 = std::min(it->second.near2, glm::dot(d, d)); it->second.dir = &J.dir;
                    }
                };
                for (const JeepState* c : eng.jeep_all_) look(*c);
                for (const NpcCar& c : eng.npc_cars_) if (c.car) look(*c.car);
                std::map<std::string, std::pair<uint64_t, float>> kind;
                for (const auto& [vb, u] : use) if (u.dir) {
                    shown += u.bytes; if (u.near2 > 120.0f * 120.0f) far_only += u.bytes;
                    auto& k = kind.try_emplace(*u.dir, 0u, 1e30f).first->second; k.first += u.bytes; k.second = std::min(k.second, u.near2);
                }
                log::infof("[vram-report]   cars' shared geometry: %.1f MB in %zu parts; %.1f MB of it is shown now, %.1f MB only farther off than 120 m",
                           double(all) / 1048576.0, use.size(), double(shown) / 1048576.0, double(far_only) / 1048576.0);
                for (const auto& [dir, k] : kind) log::infof("[vram-report]     %-22s %6.1f MB, nearest %.0f m", dir.c_str(), double(k.first) / 1048576.0, double(std::sqrt(k.second)));
            }
            log::infof("[vram-report]   cars' ray-tracing structures: kinds as built %.1f MB (%zu; %zu more compacted), damaged cars' own %.1f MB (%zu, %zu cars); %zu car parts drawn",
                       double(kinds) / 1048576.0, nk, nc, double(own) / 1048576.0, no, cars, eng.jeep_draw_.size());
        }
        });
    }
    });
    if (!eng.cdmg_ || !eng.physics_ || g_off()) return;
    CarDamageState& X = *eng.cdmg_;
    const auto t0 = Clock::now();
    if (X.flag.size() != eng.jeep_draw_.size()) X.flag.resize(eng.jeep_draw_.size(), 0);
    // the skin's binding, when the worker has it
    for (auto& kv : X.models) {
        auto& M = *kv.second;
        if (!M.bound && M.binding.valid() && M.binding.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            M.bind = M.binding.get(); M.bound = true;
            if (g_log()) log::infof("[car damage] %s: %zu parts bound to the cage", kv.first.c_str(), M.parts.size());
        }
    }
    // ---- 1. what the simulated car's body touched in the steps of this frame
    vibe::fn_part([&] {
    if (eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed && eng.physics_->vehicle_exists() && globe::current().home) {
        PhysicsWorld::PeerDamage peer;
        eng.physics_->vehicle_take_contacts(X.contacts,&peer);
        JeepState& J = *eng.jeep_;
        if (peer.strength>0 || !peer.dents.empty()) {
            if (auto* damage=X.car(J,true)) {
                if (car_damage::skin_marks(damage->st,peer.dents)) ++damage->changes;
                if (peer.strength>0 && car_damage::contact_mark(damage->st,peer.local,
                        peer.inward,peer.strength,peer.slide)) ++damage->changes;
                damage->last_closing=std::max(damage->last_closing,peer.speed);
                if (peer.speed>1 && X.struck_t<=0 && X.bangs.size()<32)
                    X.bangs.push_back({peer.point,peer.speed,peer.slide});
            }
        }
        PhysicsWorld::VehicleState vs;
        vibe::fn_part([&] {
        if (eng.physics_->vehicle_state(vs)) {
            const glm::mat4 keep = J.st.body;
            J.st.body = vs.body;                      // (the contacts are of the last step: the body as it is there)
            const PhysicsWorld::VehicleContact* scrape = nullptr;
            // LANDINGS (2026-12-05, engine/car_landing.h): what the body meets is weighed by where and which way - the floor
            // set down on the ground (low, from below in the car's frame) only scrapes up to the rule's speed and past it is
            // dealt the energy beyond; a nose, a tail, a side, the roof as before. VIBE_CAR_LANDING=0: every contact a blow.
            static const car_landing::Rule land_rule = car_landing::rule_from_env();
            const glm::mat3 Rt = glm::transpose(glm::mat3(vs.body));
            const glm::vec3 org(vs.body[3]);
            const auto mit = X.models.find(J.dir);
            const glm::vec3 slo = mit != X.models.end() ? mit->second->shape.lo : glm::vec3(-0.9f, 0.2f, -2.2f);
            const glm::vec3 shi = mit != X.models.end() ? mit->second->shape.hi : glm::vec3(0.9f, 1.4f, 2.2f);
            // Group contacts across a bumper or along a door. A hit on
            // another face in the same frame has its own direction and energy.
            if (X.blow_car!=&J || X.blow_skip>0) X.impacts={};
            X.impacts.advance(dt);
            car_impact::Contacts blows;
            for (const auto& c : X.contacts) {
                // (a blow between two cars is cars_collide's to deal, both sides, by the speed they met
                //  at: what the physics sees is what is left after that blow's push - jeep.cpp)
                if (c.fresh && c.closing > 1.0f && !c.other_car) {
                    const car_landing::Blow b = car_landing::body_blow(land_rule, Rt * -c.normal, Rt * (c.point - org), c.closing, c.slide, slo, shi);
                    if (land_log())
                        log::infof("[landing] %s: the body met something at (%.2f, %.2f, %.2f) of the car, from (%.2f, %.2f, %.2f), %.1f m/s in, %.1f along -> dealt %.1f m/s%s", J.dir.c_str(),
                                   double((Rt * (c.point - org)).x), double((Rt * (c.point - org)).y), double((Rt * (c.point - org)).z), double((Rt * -c.normal).x), double((Rt * -c.normal).y), double((Rt * -c.normal).z),
                                   double(c.closing), double(c.slide), double(b.closing), b.floor ? " (the floor)" : "");
                    if (b.closing > 1.0f) {
                        blows.add({c.point,c.normal,b.closing,b.slide,b.floor});
                    }
                    else if (c.slide > 1.2f && (!scrape || c.slide > scrape->slide)) scrape = &c;
                }
                else if ((!c.other_car || !eng.physics_->vehicle_pending_hit()) && c.slide > 1.2f && (!scrape || c.slide > scrape->slide)) scrape = &c;
            }
            car_impact::Blow best;
            for (int face=0;face<3 && blows.take(best,glm::vec3(vs.body[0]),glm::vec3(vs.body[2]));++face) {
                // (on the body's outline, as the blow known by the speed it lost below: the cage's nodes, where the contacts
                //  are, sit 0.25 m inside a jeep's bumper - dealt there, the blow that tore the bumper off only marked it)
                glm::vec3 lp = Rt * (best.point - org);
                const glm::vec3 d = Rt * best.normal;
                float hx, z0, z1; J.body_box(hx, z0, z1);
                lp=car_impact::outline(lp,d,hx,z0,z1);
                const float speed=X.impacts.absorb(d,best.closing,lp,best.half_width);
                if (speed<=1.f) continue;
                X.hit(J, glm::vec3(vs.body * glm::vec4(lp, 1.0f)), best.normal, speed, best.slide,
                      best.floor ? "struck from below" : "struck",best.half_width);
                if (best.floor && speed>2.5f) {
                    if (auto* C=X.car(J,false)) {
                        const auto units=car_engine::floor_units(J.wheel_pos[0].z,J.wheel_pos[2].z,J.tune.rear_engine);
                        car_engine::strike_floor(C->running_gear,units,lp,speed,best.half_width,
                                                 best.floor_half_length,C->model->toughness);
                    }
                }
            }
            if (auto* C = X.car(J, false)) C->scrape_t -= dt;
            // THE DRIVEN CAR'S OWN BLOWS (2026-12-03). A car driven by its cage is stopped by the cage's own contacts,
            // and those tell of no speed: a wall struck at 100 km/h left the body as it was but for the few
            // centimetres the cage's beams gave. So a blow is also known by what it does - speed lost at more than
            // 3 g (brakes and tyres give 1), as the sound of it is (jeep.cpp car_tyre_audio): it is dealt where the
            // body's outline faces what stopped it, at the speed the car went toward it. Not when a contact told
            // of it, not within 0.3 s of a blow dealt (one crash is several frames; a blow between two cars is
            // cars_collide's, which sets struck_t), not from below (a landing on the wheels: below).
            // (2026-12-05, car_landing.h ground_stop: nor when nothing standing was touched - only the ground or nothing:
            //  the tyres gripping and the floor dragging on a landing lose 2 - 4 m/s in a frame, and were dealt as a head-on
            //  blow at the car's whole speed)
            {
                bool told = false, standing = false;
                for (const auto& c : X.contacts) { if (c.fresh && (c.closing > 2.0f || c.other_car)) told = true; if (c.other_car || car_landing::standing_push(-c.normal)) standing = true; }
                X.struck_t = told ? 0.3f : X.struck_t - dt;
                if (X.blow_skip > 0) { --X.blow_skip; X.blow_car = nullptr; }      // (a test threw the car: that is no blow)
                if (X.blow_car == &J && X.struck_t <= 0.0f && dt > 0.0f) {
                    const glm::vec3 dv = vs.velocity - X.blow_v;
                    const float lost = glm::length(dv);
                    if (lost > 1.0f && lost > 30.0f * dt) {
                        const glm::vec3 lost_dir=-dv/lost;
                        car_impact::Reaction reaction;
                        for (const auto& c:X.contacts)
                            if (!c.other_car && car_landing::standing_push(-c.normal))
                                reaction.consider(c.normal,lost_dir,c.point);
                        const glm::vec3 from=land_rule.on ? reaction.normal:lost_dir;
                        const float closing=land_rule.on ? reaction.closing(X.blow_v):glm::dot(X.blow_v,from);
                        const glm::vec3 lf = glm::transpose(glm::mat3(vs.body)) * from;
                        if (closing > 2.5f && lf.y > -0.6f && !car_landing::ground_stop(land_rule, standing)) {
                            float hx, z0, z1; J.body_box(hx, z0, z1);
                            glm::vec3 lp;
                            if (land_rule.on) {
                                lp=car_impact::outline(Rt*(reaction.point-org),lf,hx,z0,z1);
                            } else if (lf.y > 0.6f) {                                        // (on its roof)
                                float roof = 1.2f;
                                for (const auto& b : J.boxes) roof = std::max(roof, b.center.y + b.half_extents.y);
                                lp = glm::vec3(0.0f, roof, J.hip.z);
                            } else {
                                const glm::vec2 d2 = glm::normalize(glm::vec2(lf.x, lf.z));
                                const float tx = std::abs(d2.x) > 1e-3f ? hx / std::abs(d2.x) : 1e9f;
                                const float tz = std::abs(d2.y) > 1e-3f ? (d2.y < 0.0f ? -z0 : z1) / std::abs(d2.y) : 1e9f;
                                const float t = std::min(tx, tz);
                                lp = glm::vec3(d2.x * t, 0.6f, d2.y * t);
                            }
                            const float speed=X.impacts.absorb(lf,closing,lp);
                            if (speed>1.f) X.hit(J, glm::vec3(vs.body * glm::vec4(lp, 1.0f)), from, speed, 0.0f, "struck (known by the speed it lost)");
                            X.struck_t = 0.3f;
                        }
                    }
                }
                // THE VIEW SHAKES (2026-12-03; engine/cam_shake.h, world_render.cpp): by the speed lost in this step at more
                // than 3 g, whatever stopped it - a wall, a car, the ground. The view is thrown the way the car was going;
                // a blow from below is a landing (softer for the same speed) or, small, a kerb or a rock under a wheel.
                if (X.blow_car == &J && dt > 0.0f && (J.driving || eng.jeep_ride_ >= 0)) {
                    const glm::vec3 dv = vs.velocity - X.blow_v;
                    const float lost = glm::length(dv);
                    if (lost > 0.9f && lost > 30.0f * dt) {
                        const bool below = dv.y > 0.75f * lost;
                        const float tr = below ? std::max(cam_shake::trauma_of_landing(lost), cam_shake::trauma_of_jolt(lost)) : cam_shake::trauma_of(lost);
                        eng.view_shake_add(tr, -dv, below ? "the car came down hard" : "the car struck something");
                        if (!below && lost > 6.0f) eng.sys<CarLampsSys>().car_lamps_hazard(J, 12.0f);      // (a real crash: the hazard lights for a while)
                    }
                }
                X.blow_v = vs.velocity; X.blow_car = &J;
            }
            // A HARD LANDING (2026-12-03, car_damage::landing): after a quarter second in the air, the speed the car
            // meets the ground at - across the ground: a landing down a slope is a soft one - bends the arms of the
            // wheels that take it (they lean in, the car pulls). From 7 m/s: a drop of two metres. (2026-12-05: from
            // car_landing.h's arm_free, 8.5 m/s - a drop of about four metres: the springs, stops and tyres take the rest)
            {
                unsigned mask = 0;
                for (int w = 0; w < 4; ++w) if (vs.wheel_contact[w]) mask |= 1u << w;
                if (!mask) { X.air_t += dt; X.air_v = vs.velocity; }
                else {
                    if (X.air_t > 0.25f) {
                        const glm::vec3 o(vs.body[3]);
                        const float g0 = eng.sys<CarGroundSys>().car_ground(o.x, o.z);
                        const glm::vec3 gn = glm::normalize(glm::vec3(g0 - eng.sys<CarGroundSys>().car_ground(o.x + 1.5f, o.z), 1.5f, g0 - eng.sys<CarGroundSys>().car_ground(o.x, o.z + 1.5f)));
                        const float vn0 = -glm::dot(X.air_v, gn);
                        const float vn = car_landing::wheel_knock(land_rule, vn0, car_deform::kLandingKnock);      // (what the springs, stops and tyres did not take: car_landing.h)
                        if (land_log()) log::infof("[landing] %s: down on %u wheel(s) after %.2f s in the air, %.1f m/s into the ground (%.1f straight down, %.1f along it) -> the arms take %.1f m/s", J.dir.c_str(),
                                                   unsigned((mask & 1) + ((mask >> 1) & 1) + ((mask >> 2) & 1) + ((mask >> 3) & 1)), double(X.air_t), double(vn0), double(-X.air_v.y), double(glm::length(X.air_v + gn * vn0)), double(vn));
                        // (2026-12-05, crash spectacle: come down on one or two wheels - a corner - past 11 m/s and those wheels
                        //  lose strength with no floor: a big one tears the wheel off - crashfx::corner_landing_cost)
                        if (vn > crashfx::kCornerLand)
                            if (auto* C = X.car(J, true); C && car_damage::corner_landing(C->st, vn, mask, C->model->toughness)) {
                                ++C->changes;
                                if (g_log()) log::infof("[car damage] %s: came down on a corner at %.1f m/s: a wheel tore off", J.dir.c_str(), double(vn));
                            }
                        if (vn > car_deform::kLandingKnock)
                            if (auto* C = X.car(J, true); C && car_damage::landing(C->st, vn, mask, C->model->toughness, land_rule.on ? land_rule.arm_hp : 0.0f)) {
                                ++C->changes;
                                if (X.bangs.size() < 32) X.bangs.push_back({ o, vn, 0.0f });
                                if (g_log()) log::infof("[car damage] %s: a hard landing at %.1f m/s after %.2f s in the air: camber %+.1f %+.1f %+.1f %+.1f deg", J.dir.c_str(), double(vn), double(X.air_t),
                                                        double(glm::degrees(C->st.align[0].camber)), double(glm::degrees(C->st.align[1].camber)), double(glm::degrees(C->st.align[2].camber)), double(glm::degrees(C->st.align[3].camber)));
                            }
                    }
                    X.air_t = 0.0f;
                }
            }
            if (scrape) {
                auto* C = X.car(J, true);
                if (C && C->scrape_t <= 0.0f) { X.hit(J, scrape->point, scrape->normal, 0.0f, scrape->slide, "scraped"); C->scrape_t = 0.1f; }
            }
            J.st.body = keep;
        }
        });
    }
    });
    // THE CAGE-DRIVEN CAR'S DENTS ARE ITS OWN (cage_car.h: its beams yield in the simulation): its bent
    // shape is read back into its damage - drawn and sent from there. (Until 2026-11-27 the damage's own
    // dents were pushed into the simulation instead, as a jump of its points and rest lengths that did
    // not fit together - the cause of cars that shook harder and harder after a crash and flew away.)
    X.self_bending = (eng.jeep_ && eng.jeep_->spawned && eng.physics_->vehicle_is_cage()) ? static_cast<const void*>(eng.jeep_) : nullptr;
    vibe::fn_part([&] {
    if (X.self_bending && !eng.physics_->vehicle_pending_hit()) {
        WheelHistory history[4];
        car_lattice::Record panels{};
        if (eng.physics_->vehicle_history(history,panels))
            if (auto* C=X.car(*eng.jeep_,true)) {
                if (C->st.panels(panels)) ++C->changes;
                if (C->st.remember(history)) {
                    C->net_sent=~0u;
                    C->placed_dirty=true;
                }
            }
        // A wheel may have met another car or the edge of the road.
        // Consume its peak once, even when no other cars are simulated.
        glm::vec3 hubs[4];
        float arms[4];
        if (eng.physics_->vehicle_hub_bends(hubs,arms))
            if (auto* C=X.car(*eng.jeep_,true); C && car_damage::hub_damage(C->st,hubs,eng.jeep_->tune.wheel_pos,arms)) {
                C->net_sent=0xFFFFFFFFu;
                C->placed_dirty=true;
            }
        // (a blow's dent: the simulated cage takes it over a quarter second, given no speed)
        if (auto* C = X.car(*eng.jeep_, false); C && C->morph_pending) { eng.physics_->vehicle_cage_morph(C->st.cage.pos, 0.25f); C->morph_pending = false; }
        std::vector<glm::vec3> local; std::vector<float> rest;
        if (eng.physics_->vehicle_take_cage_bent(local, rest))
            if (auto* C = X.car(*eng.jeep_, true); C && !C->morph_pending && local.size() == C->st.cage.pos.size() && rest.size() == C->st.cage.beams.size()) {
                C->st.cage.pos = local;
                for (size_t b = 0; b < rest.size(); ++b) C->st.cage.beams[b].rest = rest[b];
                // The same wheel arch can collapse against a pole, a wall
                // or another vehicle. The active pair may already have ended.
                car_damage::shell_damage(C->st,eng.jeep_->tune.wheel_pos,eng.jeep_->tune.wheel_radius);
                ++C->st.gen; ++C->changes;
            }
        // (the pieces lose hit points by the beams' overload round them - as the studied car's parts do)
        std::vector<float> ov, ob; std::vector<glm::vec3> pts;
        if (eng.physics_->vehicle_take_cage_overload(ov, pts, &ob))
            if (auto* C = X.car(*eng.jeep_, true)) {
                const uint16_t g = C->st.gen;
                const uint16_t off = car_damage::overload(C->st, C->model->pieces, pts, ov, car_damage::kHpPerMetre, &ob);
                if (C->st.gen != g) ++C->changes;
                if (off && g_log()) log::infof("[car damage] %s: a piece came off by the cage's overload", eng.jeep_->dir.c_str());
            }
    }
    });
    // VIBE_TEST_CAR_HITS=<car>[,<frame>]: a set of blows to that car at that frame (for a picture):
    // the front left corner at 13 m/s, the right flank scraped along at 9 m/s, the rear at 7 m/s.
    vibe::fn_part([&] {
    if (static const char* th = std::getenv("VIBE_TEST_CAR_HITS"); th) {
        int car = 0, at = 150;
        std::sscanf(th, "%d,%d", &car, &at);
        if (int(eng.frame_number_) == at && car >= 0 && size_t(car) < eng.jeep_all_.size() && eng.jeep_all_[size_t(car)]->posed) {
            JeepState& J = *eng.jeep_all_[size_t(car)];
            const glm::mat4& B = J.st.body;
            auto W = [&](glm::vec3 p) { return glm::vec3(B * glm::vec4(p, 1.0f)); };
            auto Wd = [&](glm::vec3 d) { return glm::normalize(glm::vec3(B * glm::vec4(d, 0.0f))); };
            const glm::vec3 lo = eng.cdmg_->models.count(J.dir) ? eng.cdmg_->models[J.dir]->shape.lo : glm::vec3(-0.9f, 0.2f, -2.2f);
            const glm::vec3 hi = eng.cdmg_->models.count(J.dir) ? eng.cdmg_->models[J.dir]->shape.hi : glm::vec3(0.9f, 1.4f, 2.2f);
            const float ym = lo.y + 0.45f * (hi.y - lo.y);
            const float hx = eng.cdmg_->models.count(J.dir) ? eng.cdmg_->models[J.dir]->shape.hull_x : hi.x;      // (the flank itself, not the mirrors)
            X.hit(J, W({ lo.x * 0.7f, ym, lo.z }), Wd({ -0.4f, 0.0f, -1.0f }), 13.0f, 2.0f, "test blow");
            X.hit(J, W({ lo.x * 0.95f, ym + 0.1f, lo.z + 0.3f }), Wd({ -1.0f, 0.0f, -0.3f }), 9.0f, 1.0f, "test blow");
            for (int k = 0; k < 8; ++k) X.hit(J, W({ hx, ym + 0.05f, -0.9f + 0.3f * float(k) }), Wd({ 1.0f, 0.0f, 0.0f }), 0.5f, 9.0f, "test scrape");
            X.hit(J, W({ lo.x - 0.05f, J.seat.y - 0.05f, J.seat.z - 0.6f }), Wd({ -1.0f, 0.0f, 0.0f }), 8.0f, 0.0f, "test blow");
            X.hit(J, W({ 0.3f, ym - 0.05f, hi.z }), Wd({ 0.2f, 0.0f, 1.0f }), 7.0f, 0.0f, "test blow");
            X.hit(J, W({ 0.3f, ym - 0.05f, hi.z }), Wd({ 0.2f, 0.0f, 1.0f }), 7.0f, 0.0f, "test blow");
            log::infof("[car damage] test: blows to car %d (%s)", car, J.dir.c_str());
        }
    }
    });
    // VIBE_TEST_CAR_GLASS=<car>,<frame>: every window of that car (-1: the simulated one) shot from the eye, three
    // times 0.3 s apart (the windscreen takes three). VIBE_TEST_CAR_WHEEL=<car>,<frame>[,<wheel>,<m/s>]: a blow at 22 m/s by default
    // straight into that wheel (0 front left .. 3 rear right; default 0) - it comes off.
    auto test_car = [&](int car) -> JeepState* {
        if (car < 0) return (eng.jeep_ && eng.jeep_->posed) ? eng.jeep_ : nullptr;
        return size_t(car) < eng.jeep_all_.size() && eng.jeep_all_[size_t(car)]->posed ? eng.jeep_all_[size_t(car)] : nullptr;
    };
    if (static const char* tg = std::getenv("VIBE_TEST_CAR_GLASS"); tg) {
        int car = -1, at = 150;
        std::sscanf(tg, "%d,%d", &car, &at);
        const int f = int(eng.frame_number_) - at;
        if (f >= 0 && f <= 40 && f % 20 == 0)
            if (JeepState* J = test_car(car)) {
                const glm::vec3 eye0 = eng.player_.eye_position();
                for (int w = 0; w < car_damage::kWindows; ++w) {
                    if (!J->n_win[w]) continue;
                    const glm::vec3 c(J->st.body * glm::vec4(0.5f * (J->win_lo[w] + J->win_hi[w]), 1.0f));
                    const glm::vec3 d = glm::normalize(c - eye0);
                    car_glass_ray(c - d * 0.6f, c + d * 0.3f, d);
                }
                log::infof("[car damage] test: shots at the windows of %s", J->dir.c_str());
            }
    }
    if (static const char* tw = std::getenv("VIBE_TEST_CAR_WHEEL"); tw) {
        int car = -1, at = 150, w = 0;
        float speed = 22.0f;
        std::sscanf(tw, "%d,%d,%d,%f", &car, &at, &w, &speed);
        w = std::clamp(w, 0, 3);
        if (int(eng.frame_number_) == at)
            if (JeepState* J = test_car(car)) {
                const glm::mat4& B = J->st.body;
                const float sx = J->wheel_pos[w].x < 0.0f ? -1.0f : 1.0f;
                const glm::vec3 out = glm::normalize(glm::vec3(B[0])) * sx;
                const glm::vec3 p(B * glm::vec4(J->wheel_pos[w] + glm::vec3(sx * 0.5f * J->wheel_width, 0.0f, 0.0f), 1.0f));
                X.hit(*J, p, out, speed, 0.0f, "test blow at a wheel");
                log::infof("[car damage] test: a blow at wheel %d of %s", w, J->dir.c_str());
            }
    }
    // VIBE_TEST_LAND=<frame>,<what>,<km/h>[;<what>,<km/h> ...] (with VIBE_TEST_JEEP=0 for a driver and VIBE_TEST_CAR=<n>
    // for the car): the simulated car, as new, driven at <km/h> off <what> - `kicker` / `table` (the race track's kicker
    // and tabletop, from 40 m before the lip), `ramp1` .. (its half-width ramps, up their middle), `drop<h>` (lifted <h> m at speed on the track's start straight: a fall onto
    // the flat with its wheels turning) or `nose<h>` (the same, pitched nose down 40 degrees) or `side<h>` (rolled 55 degrees, thrown sideways toward its low
    // side at <km/h>; nose and side also log how far it went from where it came down and whether it went over). Each ends with a
    // "[landing] test result" line - take-off, fall, speed into the ground, what the body and the wheels took.
    vibe::fn_part([&] {
    if (static const char* tl = std::getenv("VIBE_TEST_LAND"); tl && eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed && eng.physics_->vehicle_exists()) {
        struct T { int stage = 0, start = 0; const char* next = nullptr; std::string what; float kmh = 60.0f, h = 0.0f; bool nose = false;
                   glm::vec3 from{0.0f}, dir{0.0f}, lip{0.0f}; float t = 0.0f, air = 0.0f, y0 = 0.0f, top = 0.0f, v_off = 0.0f, land_t = -1.0f, vn = 0.0f, vd = 0.0f, lifted = 0.0f; glm::vec3 v_prev{0.0f}, v_last{0.0f}; bool off = false; bool side = false; glm::vec3 p_land{0.0f}; float up_min = 1.0f; };
        static T S;
        JeepState& J = *eng.jeep_;
        PhysicsWorld::VehicleState vs;
        const bool have = eng.physics_->vehicle_state(vs);
        if (S.stage == 0 && !S.next) { S.next = tl; S.start = std::atoi(tl); const char* c = std::strchr(tl, ','); S.next = c ? c + 1 : nullptr; if (!S.next) S.stage = 9; }
        const int stage0 = S.stage;      // (put this frame: its state is read next frame)
        vibe::fn_part([&] {
        if (S.stage == 0 && int(eng.frame_number_) >= S.start && S.next && have) {
            const char* semi = std::strchr(S.next, ';');
            const std::string item(S.next, semi ? size_t(semi - S.next) : std::strlen(S.next));
            S.next = semi ? semi + 1 : nullptr;
            const size_t comma = item.find(',');
            S.what = item.substr(0, comma); S.kmh = comma == std::string::npos ? 60.0f : float(std::atof(item.c_str() + comma + 1));
            S.nose = S.what.rfind("nose", 0) == 0; S.side = S.what.rfind("side", 0) == 0; S.h = (S.what.rfind("drop", 0) == 0 || S.nose || S.side) ? float(std::atof(S.what.c_str() + 4)) : 0.0f;
            const race_track::Track* tr = race_track::home();
            bool ok = tr != nullptr;
            float s_go = 0.0f;
            if (ok && (S.what == "kicker" || S.what == "table")) {
                ok = false;
                for (const race_track::Lip& L : race_track::lips(*tr))
                    if ((S.what == "kicker") == (L.kind == race_track::Feature::Jump)) { glm::vec2 d2; S.lip = race_track::at(*tr, L.s, &d2); S.dir = glm::normalize(glm::vec3(d2.x, 0.0f, d2.y)); s_go = -1.0f; ok = true; break; }
            } else if (ok && S.what.rfind("ramp", 0) == 0) {      // (2026-12-06: `ramp<n>` - the n-th half-width ramp of the track file, up its middle)
                const auto rs = race_track::ramps(*tr);
                const int n = std::atoi(S.what.c_str() + 4);
                ok = n >= 1 && n <= int(rs.size());
                if (ok) { glm::vec2 d2; S.lip = race_track::at(*tr, rs[size_t(n - 1)].s, &d2); S.lip += glm::vec3(-d2.y, 0.0f, d2.x) * rs[size_t(n - 1)].mid_d; S.dir = glm::normalize(glm::vec3(d2.x, 0.0f, d2.y)); s_go = -1.0f; }
            } else if (ok) {      // (the start straight: from the pole slot along the line)
                const auto slots = race_track::grid_slots(*tr);
                race_track::Near nr;
                ok = !slots.empty() && race_track::nearest(*tr, slots[0].p.x, slots[0].p.z, 30.0f, nr);
                s_go = nr.s; S.lip = glm::vec3(1e9f);
            }
            if (ok) {
                glm::vec2 d2; glm::vec3 p = S.lip - S.dir * 40.0f;      // (a jump: 40 m before its lip on the line through it, the way it is driven)
                if (s_go >= 0.0f) { p = race_track::at(*tr, s_go, &d2); S.dir = glm::normalize(glm::vec3(d2.x, 0.0f, d2.y)); }
                S.from = p;
                car_damage_reset(J);
                if (auto* C = X.car(J, false)) { std::vector<float> rest; for (const auto& b : C->model->cage.beams) rest.push_back(b.rest); eng.physics_->vehicle_set_cage_shape(rest, C->model->cage.rest); C->engine = 1.0f; }
                eng.physics_->vehicle_teleport(glm::vec3(p.x, eng.sys<CarGroundSys>().car_ground(p.x, p.z) + 0.6f, p.z), std::atan2(-S.dir.x, -S.dir.z));
                eng.physics_->vehicle_state(J.st);
                J.body_prev = J.st.body; J.patch_valid = false; J.patch_centre = glm::vec2(1e9f); J.obst_centre = glm::vec2(1e9f);
                X.blow_skip = 3; X.air_t = 0.0f;
                S.t = 0.0f; S.air = 0.0f; S.off = false; S.land_t = -1.0f; S.up_min = 1.0f; S.vn = S.vd = 0.0f; S.top = -1e9f; S.lifted = 0.0f;
                S.stage = 1;
                log::infof("[landing] test: %s (%.0f kg) put on the race track %.0f m before %s, driven at %.0f km/h", J.dir.c_str(), double(J.tune.mass), 40.0, S.what.c_str(), double(S.kmh));
            } else { log::infof("[landing] test: no race track here for %s", S.what.c_str()); S.stage = S.next ? 0 : 9; }
        }
        });
        vibe::fn_part([&] {
        if (stage0 >= 1 && S.stage <= 3 && have) {
            S.t += dt;
            const glm::vec3 p(vs.body[3]);
            const float v = glm::dot(vs.velocity, S.dir), gone = glm::dot(p - S.from, S.dir);
            bool down = false;
            for (bool b : vs.wheel_contact) down = down || b;
            if (S.stage == 1) {
                const float to_lip = S.h > 0.0f ? 1e9f : glm::dot(S.lip - p, S.dir);
                if (to_lip > 1.0f && v < S.kmh / 3.6f) eng.physics_->vehicle_push(S.dir * (J.tune.mass * std::min(S.kmh / 3.6f - v, 3.0f)));
                if (S.h > 0.0f && gone > 40.0f && v > S.kmh / 3.6f - 1.0f) {      // (the fall: lifted with its speed and its wheels' spin)
                    eng.physics_->vehicle_shift(glm::vec3(0.0f, S.h, 0.0f));
                    if (S.nose) {
                        const float I = J.tune.mass * (4.5f * 4.5f + 1.4f * 1.4f) / 12.0f * 1.3f;
                        const glm::vec3 right = glm::normalize(glm::vec3(vs.body[0]));
                        eng.physics_->vehicle_angular_impulse(right * (-I * glm::radians(40.0f) / 0.5f));
                    }
                    if (S.side) {      // (2026-12-07, side<h>: rolled 55 degrees, thrown sideways toward its low side at the speed - the body's grip on the ground, engine/cage_car.h)
                        eng.physics_->vehicle_teleport(p + glm::vec3(0.0f, S.h, 0.0f), std::atan2(-S.dir.x, -S.dir.z), glm::radians(55.0f));
                        PhysicsWorld::VehicleState v2;
                        if (eng.physics_->vehicle_state(v2)) {
                            glm::vec3 r(v2.body[0]); r.y = 0.0f; r = glm::normalize(r) * (v2.body[0][1] < 0.0f ? 1.0f : -1.0f);
                            eng.physics_->vehicle_push(r * (J.tune.mass * S.kmh / 3.6f) + glm::vec3(0.0f, -4.0f * J.tune.mass, 0.0f));
                        }
                    }
                    X.blow_skip = 3;
                    S.lifted = S.h;
                    S.stage = 2;
                }
                if (S.h <= 0.0f && to_lip < 0.0f) S.stage = 2;
                if (S.t > 30.0f) { log::infof("[landing] test: %s never reached the lip", S.what.c_str()); S.stage = 4; }
            }
            if (S.stage == 2) {      // (off: in the air until a wheel or the body is down again)
                if (!down) {
                    if (!S.off) { S.off = true; S.v_off = glm::length(vs.velocity); S.y0 = p.y; }
                    S.air += dt; S.top = std::max(S.top, p.y);
                    S.v_prev = vs.velocity;
                } else if (S.off && S.air > 0.15f) {
                    const float g0 = eng.sys<CarGroundSys>().car_ground(p.x, p.z);
                    const glm::vec3 gn = glm::normalize(glm::vec3(g0 - eng.sys<CarGroundSys>().car_ground(p.x + 1.5f, p.z), 1.5f, g0 - eng.sys<CarGroundSys>().car_ground(p.x, p.z + 1.5f)));
                    S.vn = -glm::dot(S.v_prev, gn); S.vd = -S.v_prev.y;
                    log::infof("[landing] test: %s down after %.2f s in the air: %.1f m/s into the ground (%.1f straight down), fell %.2f m from the lip (%.2f m from the top)", S.what.c_str(), double(S.air), double(S.vn), double(S.vd), double(S.y0 - p.y), double(std::max(S.top, S.y0) - p.y));
                    S.stage = 3; S.land_t = 0.0f; S.p_land = p;
                }
                if (S.t > 40.0f) S.stage = 4;
            }
            if (S.stage >= 2 && S.stage <= 3 && S.off) {      // (every sudden change of its speed after the lip, in the car's frame: what stopped it)
                const glm::vec3 dv = vs.velocity - S.v_last;
                if (glm::length(dv) > 1.5f) { const glm::vec3 l = glm::transpose(glm::mat3(vs.body)) * dv; log::infof("[landing] test:   %.2f s after the lip: %.1f m/s lost in a frame, toward (%.2f, %.2f, %.2f) of the car (+y its roof, -z its nose); up %.2f", double(S.air + std::max(S.land_t, 0.0f)), double(glm::length(dv)), double(l.x), double(l.y), double(l.z), double(vs.body[1].y)); }
            }
            S.v_last = vs.velocity;
            if (S.stage == 3) S.up_min = std::min(S.up_min, vs.body[1][1]);
            if (S.stage == 3 && (S.land_t += dt) > ((S.nose || S.side) ? 4.0f : 1.5f)) {      // (nose / side: how far it went from where it came down, and whether it went over)
                if (S.nose || S.side) log::infof("[landing] test: %s %.0f km/h: %.2f m from where it came down, %s (least up %.2f), up %.2f at the end, %.1f m/s", S.what.c_str(), double(S.kmh), double(glm::length(glm::vec2(p.x - S.p_land.x, p.z - S.p_land.z))), S.up_min < 0.0f ? "WENT OVER" : "did not go over", double(S.up_min), double(vs.body[1][1]), double(glm::length(vs.velocity)));
                S.stage = 4;
            }
            if (S.stage == 4) {
                auto* C = X.car(J, false);
                std::string pieces;
                float camber = 0.0f, wheels = 0.0f;
                if (C) {
                    for (int k = 1; k < car_damage::kPieces; ++k) {
                        if (!C->model->pieces.has[k] || C->st.hp[k] >= car_damage::piece_hp(k) - 0.01f) continue;
                        char b[48]; std::snprintf(b, sizeof(b), " %s %.0f%%%s", car_damage::piece_name(k), double(100.0f * C->st.hp[k] / car_damage::piece_hp(k)), (C->st.lost >> k) & 1 ? " OFF" : "");
                        pieces += b;
                    }
                    for (int w = 0; w < 4; ++w) { camber = std::max(camber, std::abs(glm::degrees(C->st.align[w].camber))); wheels += 1.0f - C->st.wheel_hp[w] / car_damage::kWheelHp; }
                    const auto& h=C->st.history;
                    log::infof("[landing] strut damage FL %.1f%% FR %.1f%% RL %.1f%% RR %.1f%%",
                               100*h[0].strut,100*h[1].strut,100*h[2].strut,100*h[3].strut);
                }
                log::infof("[landing] test result: %s at %.0f km/h (%s): take-off %.1f m/s, %.2f s in the air, %.1f m/s into the ground (%.1f down); pieces:%s; mean wheel strength lost %.0f %%, camber %.1f deg; cage bent %.2f m; engine %.0f %%",
                           S.what.c_str(), double(S.kmh), J.dir.c_str(), double(S.v_off), double(S.air), double(S.vn), double(S.vd), pieces.empty() ? " none" : pieces.c_str(), double(100.0f * wheels / 4), double(camber),
                           C ? double(car_damage::max_displacement(C->st.cage)) : 0.0, double(100.0f * car_engine_health(J)));
                S.stage = S.next ? 0 : 9;
                S.start = int(eng.frame_number_) + 60;
            }
        }
        });
    }
    });
    car_deform_tests();                    // (VIBE_TEST_CAR_WALL / _NPC_HIT / _BLAST: the crumple field, below)
    // ---- 2. the network: what other machines say of their cars
    vibe::fn_part([&] {
    if (eng.net_) {
        std::vector<uint8_t> buf;
        uint16_t key = 0;
        while (eng.net_->take_car_damage(buf, key)) car_damage_receive(buf.data(), buf.size(), key);
        // Publish the shell actually produced by the physics solver, even
        // for a soft contact which produced no discrete impact event.
        auto& traffic = eng.net_->traffic();
        vibe::fn_part([&] {
        if (traffic.recording()) for (const auto& c : eng.npc_cars_) {
            if (c.agent < 0 || !traffic.due(c.agent,eng.frame_clock_s_) || !c.car ||
                size_t(c.agent) >= eng.npc_views_.size() || !c.car->posed) continue;
            const auto& v = eng.npc_views_[c.agent];
            if (v.hidden || v.kind != npc::Kind::Car || (v.style & npc::kCarCarried)) continue;
            if (eng.net_->role() != net::Role::Client && eng.net_->role() != net::Role::Host) continue;
            auto* damage = X.car(*c.car,true);
            if (!damage) continue;
            net::TrafficDamage::Shape shape;
            shape.id = uint16_t(c.agent);
            shape.at = v.pos;
            shape.look = v.look;
            shape.bytes = car_damage::encode(damage->st,0);
            if (eng.cars_x_) {
                auto it = eng.cars_x_->tilt.find(c.car);
                if (it != eng.cars_x_->tilt.end() && it->second.s.lying) {
                    shape.lying = true;
                    shape.pitch = it->second.s.pitch;
                    shape.roll = it->second.s.roll;
                }
            }
            eng.net_->report_traffic(std::move(shape));
        }
        });
    }
    });
    // ---- 3. each damaged car: pieces that fell, the debris, the meshes, its place, the network
    // The driving camera can leave the on-foot player far behind. Both cars
    // in view need mesh uploads, loose parts and debris at the crash site.
    const glm::vec3 eye = cam_eye();
    struct Secondary { const JeepState* car; glm::vec3 at,n; float speed; };
    std::vector<Secondary> secondary;
    for (auto& spill:X.spills) spill.life-=dt;
    std::erase_if(X.spills,[](const auto& spill){return spill.life<=0;});
    for (auto& kv : X.cars) {
        JeepState& J = *const_cast<JeepState*>(static_cast<const JeepState*>(kv.first));
        CarDamageState::Car& C = *kv.second;
        const auto& M = *C.model;
        C.since_upload += dt;
        // A parked vehicle has no active solver. Age the same thermal
        // state it will give back when the next driver takes the wheel.
        if (!J.spawned && !J.net_driven && !J.driving && dt>0 && (C.st.flat || C.st.has_history()))
            C.st.parked(dt);
        if (C.lens_gen!=C.st.gen && C.st.cage.valid() && C.st.cage.stations>=3) {
            C.lens_gen=C.st.gen;
            const auto& shell=C.st.cage;
            for (int lamp=0;lamp<2;++lamp) {
                if (J.broken_heads&(1u<<lamp)) continue;
                const int side=J.head[lamp].x<0 ? 0:1;
                auto delta=[&](int i){return shell.pos[i+side]-shell.rest[i+side];};
                const auto shift=.5f*(delta(0)+delta(2)-delta(8)-delta(10));
                if (shift.z<.22f && glm::length(delta(0)-delta(2))<.32f) continue;
                J.broken_heads|=uint8_t(1u<<lamp);
                if (J.posed && glm::distance(eye,glm::vec3(J.st.body[3]))<95.f)
                    car_glass_burst(J,car_damage::kWindows+lamp);
            }
            car_engine_health(J);
        }
        vibe::fn_part([&] {
        if (C.running_gear.leak>0 || C.running_gear.oil_leak>0) {
            auto& gear=C.running_gear;
            const bool running=J.posed && (J.driving || J.snd_running || J.net_driven);
            const float revs=J.st.gear ? J.st.rpm/std::max(1.f,J.tune.engine_max_rpm):0.f;
            const auto prior=g_log() ? gear.alert().label:nullptr;
            const auto health=C.engine;
            C.engine=gear.step(dt,running,std::abs(J.throttle_in),glm::length(J.st.velocity),health,revs);
            const bool stopped=health>=car_engine::kDead && C.engine<car_engine::kDead;
            const bool oil=gear.oil_leak>.02f && gear.oil>0;
            // Coolant loss or a dry start alone cannot feed a fire. Skip
            // the destroyed-engine roll, leaving direct ignition intact.
            if (stopped && !oil) C.fire_decided=true;
            if (g_log()) {
                const auto message=gear.alert().label;
                if (stopped || (C.engine>=car_engine::kDead && std::string_view(prior ? prior:"")!=(message ? message:"")))
                    log::infof("[car damage] %s: %s, coolant %.0f %%, oil %.0f %%, heat %.0f %%, health %.0f %%",
                        J.dir.c_str(),stopped ? "ENGINE OUT":message ? message:"cooled",
                        100*gear.coolant,100*gear.oil,100*gear.heat,100*C.engine);
            }
            C.drip_in-=dt;
            const float rate=oil ? gear.oil_leak:gear.coolant>0 ? gear.leak:0;
            if (rate>.02f && J.posed && C.drip_in<=0 && glm::distance(eye,glm::vec3(J.st.body[3]))<150.f) {
                const float speed=glm::length(J.st.velocity);
                C.drip_in=(speed>1.f?.42f:3.f)/std::max(.25f,rate);
                const auto units=car_engine::floor_units(J.wheel_pos[0].z,J.wheel_pos[2].z,J.tune.rear_engine);
                const glm::vec3 sump(0.f,.12f,units.sump);
                const auto& cage=C.st.cage;
                const auto source=oil ? car_damage::on_crushed(cage,sump):
                    car_engine::radiator_outlet(cage.rest,cage.pos,{0.f,.12f,J.wheel_pos[0].z});
                auto p=glm::vec3(J.st.body*glm::vec4(source,1.f));
                const float floor=eng.sys<CarGroundSys>().car_ground(p.x,p.z);
                if (p.y-floor<2 && p.y>floor-.6f) {
                    p.y=floor+.015f;
                    const float r=(speed>1.f?.23f:.61f)*std::sqrt(rate);
                    const float life=oil?90.f:32.f;
                    if (X.spills.size()>=96) X.spills.erase(X.spills.begin());
                    X.spills.push_back({p,r,life,oil});
                    GpuDecalSpec mark{};
                    mark.c=p; mark.ax={r,0,0}; mark.ay={0,.12f,0}; mark.az={0,0,r};
                    mark.look=oil?4:2; mark.flags=1u|4u|8u;
                    mark.life=life; mark.fade_in=.4f; mark.fade_out=5.f; mark.seed=float(eng.frame_number_%197);
                    mark.tint=oil?glm::vec4(.17f,.14f,.13f,.8f):glm::vec4(.17f,.58f,.39f,.66f);
                    eng.gpu_decal_add(mark);
                }
            }
        }
        });
        const glm::vec3 at(J.st.body[3]);
        const bool close_by = J.posed && (glm::distance(at, eye) < 400.0f || (&J == eng.jeep_ && J.driving));      // (the driven car always: a test drive may leave the player's body behind - 2026-12-03)
        // LOOSE PIECES SWING (2026-12-12, round 2; engine/car_flap.h): the car's acceleration from where it is drawn frame to
        // frame (smoothed over ~0.08 s, a jump of a lent model is no blow), its inertia along the way each loose piece opens
        vibe::fn_part([&] {
        if (close_by && dt > 1e-4f) {
            const glm::vec3 v = C.flap_have ? (at - C.flap_p) / dt : J.st.velocity;
            glm::vec3 a = C.flap_have ? (v - C.flap_v) / dt : glm::vec3(0.0f);
            if (!(glm::length(v)<90.f) || !std::isfinite(glm::dot(a,a))) {
                a=glm::vec3(0);
                C.flap_acc=glm::vec3(0);
            }
            C.flap_acc += (glm::clamp(a, glm::vec3(-60.0f), glm::vec3(60.0f)) - C.flap_acc) * std::min(1.0f, dt / 0.08f);
            C.flap_p=at;
            C.flap_v=glm::length(v)<90.f ? v:J.st.velocity;
            C.flap_have=true;
            const glm::mat3 R(glm::normalize(glm::vec3(J.st.body[0])), glm::normalize(glm::vec3(J.st.body[1])), glm::normalize(glm::vec3(J.st.body[2])));
            const auto body_velocity=glm::transpose(R)*J.st.velocity;
            const auto body_spin=glm::transpose(R)*J.st.angular_velocity;
            // The hanging angle already accounts for upright gravity.
            // Add the change on a slope, in a roll or upside down.
            const glm::vec3 gravity(0,-9.81f,0);
            const glm::vec3 inert=glm::transpose(R)*(gravity-C.flap_acc)-gravity;      // (the car's frame: x right, y up, z back)
            for (int p = 1; p < car_damage::kPieces; ++p) {
                car_flap::Swing& S = C.flap[p];
                auto& attachment=C.mounted[p];
                if (!M.pieces.has[p] || (C.st.lost & (1u << p))) continue;
                const bool door=p==car_damage::kDoorL || p==car_damage::kDoorR;
                const int sd=p-car_damage::kDoorL;
                const bool jammed=door && (C.st.jammed&(1u<<sd));
                const bool loose_piece=C.st.loose(p) && !jammed;
                if (!loose_piece) {
                    S={};
                    if (!door || J.door[sd]<=0) { attachment={}; continue; }
                }
                // (the way that opens each piece, as car_piece_m turns it: a bonnet's front edge up, a bumper's nose down, a
                //  door's back edge back and out, a wing's foot out)
                const float loose=std::clamp(1.f-2.f*C.st.hp[p]/car_damage::piece_hp(p),0.f,1.f);
                const float side = M.pieces.c[p].x < 0.0f ? -1.0f : 1.0f;
                glm::vec3 open(0.0f, 1.0f, 0.0f);
                if (p == car_damage::kBumperF || p == car_damage::kBumperR || p==car_damage::kGrille) open = glm::vec3(0.0f, -1.0f, 0.0f);
                else if (door) {
                    const float opening=car_flap::angle(S,.30f,loose);
                    open={side*std::cos(opening),0,-std::sin(opening)};
                } else if (p==car_damage::kBoot && M.pieces.h[p].y>M.pieces.h[p].z) open={0,0,1};
                else if (p == car_damage::kWingL || p == car_damage::kWingR || p == car_damage::kMirrorL || p == car_damage::kMirrorR) open = glm::normalize(glm::vec3(side, -0.4f, 0.0f));
                else if (p == car_damage::kBonnet) open = glm::normalize(glm::vec3(0.0f, 1.0f, -0.6f));
                const auto centre=M.pieces.c[p];
                const glm::vec3 radius=centre-glm::vec3(0,J.tune.com_height,
                    glm::mix(J.tune.wheel_pos[2].z,J.tune.wheel_pos[0].z,J.tune.front_weight));
                const auto centrifugal=-glm::cross(body_spin,glm::cross(body_spin,radius));
                float push=glm::dot(inert+centrifugal,open);
                if (p==car_damage::kBonnet)
                    push+=car_flap::bonnet_lift(-body_velocity.z,car_flap::angle(S,.30f,loose));
                if (door || p==car_damage::kBumperF || p==car_damage::kBumperR) {
                    const auto air=body_velocity+glm::cross(body_spin,radius);
                    const float opening=car_flap::angle(S,.30f,loose);
                    const float speed=door ? glm::dot(air,open):
                        -air.y*std::cos(opening)+air.z*std::sin(opening)*(p==car_damage::kBumperF ? 1.f:-1.f);
                    push+=car_flap::air_push(speed,opening);
                }
                if (loose_piece) {
                    car_flap::step(S,push,loose,dt);
                    if ((&J==eng.jeep_ || J.net_mine || !eng.net_) && !jammed &&
                        !(&J==eng.jeep_ && eng.physics_->vehicle_pending_hit())) {
                        const float hp=car_damage::piece_hp(p);
                        const float wear=car_flap::hinge_wear(C.st.hp[p]/hp,S.w,push,dt);
                        if (wear>0) {
                            C.st.hp[p]=std::max(0.f,C.st.hp[p]-hp*wear);
                            if (C.st.hp[p]<=0) {
                                C.st.lost|=uint16_t(1u<<p);
                                ++C.st.gen; ++C.changes;
                            }
                        }
                    }
                }
                glm::mat4 base(1);
                if (door) {
                    float k=J.door_drive[sd]>=0 ? std::min(J.door_drive[sd],1.f):glm::smoothstep(0.f,1.f,J.door[sd]);
                    if (jammed) k*=.07f;
                    base=glm::translate(base,J.door_hinge[sd])*
                         glm::rotate(glm::mat4(1),side*J.door_open_rad*k,glm::vec3(0,1,0))*
                         glm::translate(glm::mat4(1),-J.door_hinge[sd]);
                }
                attachment.follow(car_piece_m(J,p,base,false),centre,dt);
                if (loose_piece && C.st.hp[p]<.2f*car_damage::piece_hp(p) &&
                    glm::length(J.st.velocity)>1.5f && (&J==eng.jeep_ || J.net_mine || !eng.net_)) {
                    const auto panel=J.st.body*attachment.pose;
                    const auto half=M.pieces.h[p];
                    glm::vec3 low=centre;
                    for (int k=0;k<3;++k) low[k]-=std::copysign(half[k],panel[k].y);
                    const auto foot=glm::vec3(panel*glm::vec4(low,1));
                    const float depth=eng.sys<CarGroundSys>().car_ground(foot.x,foot.z)+.012f-foot.y;
                    if (depth>0) {
                        const float drag=std::min(1.f,depth/.09f)*std::min(55.f,glm::length(J.st.velocity));
                        // Ground reaction opposes the moving hinge. Drag wears
                        // down the last bracket until the panel separates.
                        S.w*=std::max(0.f,1.f-8.f*dt);
                        C.st.hp[p]=std::max(0.f,C.st.hp[p]-car_damage::piece_hp(p)*drag*.009f*std::min(dt,.05f));
                        if (X.bangs.size()<32) X.bangs.push_back({foot,0,drag});
                        if (drag>4 && X.fx_hits.size()<32) X.fx_hits.push_back({foot,{0,1,0},std::min(14.f,drag)});
                        if (C.st.hp[p]<=0) {
                            C.st.lost|=uint16_t(1u<<p);
                            ++C.st.gen; ++C.changes;
                        }
                    }
                }
                if (std::abs(S.a) > 1e-3f || std::abs(S.w) > 1e-3f) C.placed_dirty = true;
            }
        } else if (!close_by && C.flap_have) {
            C.flap_have=false;
            C.flap_acc=glm::vec3(0);
            for (auto& mount:C.mounted) mount={};
            for (auto& s:C.flap) s={};
        }
        });
        // Only the owning simulation advances permanent hinge damage.
        if (&J == eng.jeep_ && J.posed && !(C.st.lost & (1u << car_damage::kBonnet)) && C.st.loose(car_damage::kBonnet)) {
            constexpr int lid=car_damage::kBonnet;
            const float v=-glm::dot(J.st.velocity,glm::vec3(J.st.body[2]));
            const float loose=1.f-2.f*C.st.hp[lid]/car_damage::piece_hp(lid);
            const float wear=car_flap::bonnet_wear(v,car_flap::angle(C.flap[lid],.30f,loose));
            if (wear>0 && dt>0) {
                C.st.hp[lid] -= std::min(dt,.1f)*wear*car_damage::piece_hp(lid);
                if (C.st.hp[car_damage::kBonnet] <= 0.0f) { C.st.hp[car_damage::kBonnet] = 0.0f; C.st.lost |= uint16_t(1u << car_damage::kBonnet); ++C.st.gen; ++C.changes; }
            }
        }
        // pieces that came off since the last frame: a tumbling box with the piece on it
        const bool remote=eng.net_ && J.net_owner && J.net_owner!=~0u &&
                          !J.net_mine && !(&J==eng.jeep_ && J.spawned);
        uint16_t fresh = uint16_t(C.st.lost & ~C.lost_seen & ((1u << car_damage::kPieces) - 1u));
        vibe::fn_part([&] {
        for (int p = 1; p < car_damage::kPieces && fresh; ++p) {
            if (!(fresh & (1u << p)) || !M.pieces.has[p]) continue;
            if (remote && !C.debris_pose[p].ready(C.release[p].received,dt)) {
                fresh&=uint16_t(~(1u<<p));
                continue;
            }
            C.debris_xf[p] = kHidden;
            if (!close_by || glm::distance(at, eye) > 200.0f) continue;
            const glm::vec3 c = M.pieces.c[p];
            const glm::vec3 h = glm::max(M.pieces.h[p], glm::vec3(0.03f));
            const glm::mat4& B = J.st.body;
            const auto& d=J.tune;
            const glm::vec3 com(0,d.com_height,glm::mix(d.wheel_pos[2].z,d.wheel_pos[0].z,d.front_weight));
            const auto& mount=C.mounted[p];
            const auto panel=B*mount.pose;
            const glm::vec3 local=glm::vec3(mount.pose*glm::vec4(c,1));
            const glm::mat3 R(B);
            auto motion=car_damage::release_panel(p,c,h,R,com,J.st.velocity,
                                                 J.st.angular_velocity,C.last_closing,C.st.marks);
            motion.velocity+=R*mount.velocity+glm::cross(J.st.angular_velocity,R*(local-c));
            motion.spin+=R*mount.spin;
            const auto clearance=car_damage::remaining_clearance(motion.clearance,R*(local-c));
            glm::vec3 wc=glm::vec3(panel*glm::vec4(c,1))+clearance;
            glm::quat q=glm::normalize(glm::quat_cast(glm::mat3(panel)));
            if (eng.net_ && J.net_key && (J.net_mine || (&J==eng.jeep_ && J.spawned))) {
                net::Event e{};
                e.kind=net::Event::CarFx; e.from=eng.net_->id();
                eng.net_->send_event(net::release_pose(eng.net_->id(),J.net_key,p,wc,q));
                e.to=crashfx::pack_to(J.net_key,crashfx::kPanelOff,p,1);
                for (int k=0;k<3;++k) { e.a[k]=motion.velocity[k]; e.b[k]=motion.spin[k]; }
                eng.net_->send_event(e);
            } else {
                C.debris_pose[p].take(wc,q);
                if (C.release[p].received) {
                    motion.velocity=C.release[p].velocity;
                    motion.spin=C.release[p].spin;
                }
                C.release[p]={};
            }
            // An open panel already has clearance from the shell.
            const PhysicsWorld::StaticBox shape{glm::vec3(0),h};
            const uint32_t id=eng.physics_->add_debris_compound(&shape,1,wc,q,motion.mass,motion.velocity,motion.spin);
            if (id) {
                // The fastener letting go is a smaller knock than the main
                // impact. The sound mixer coalesces simultaneous releases.
                if (X.bangs.size()<32) {
                    const bool trim=p==car_damage::kBumperF || p==car_damage::kBumperR || p==car_damage::kGrille ||
                                    p==car_damage::kMirrorL || p==car_damage::kMirrorR;
                    X.bangs.push_back({wc,trim ? 1.65f:2.9f,0});
                }
                C.debris[p] = id;
                C.debris_t[p] = 0.0f;
                C.debris_xf[p] = glm::translate(glm::mat4(1.0f), wc) * glm::mat4_cast(q);
            }
            if (g_log()) log::infof("[car damage] %s: the %s came off%s", J.dir.c_str(), car_damage::piece_name(p), id ? "" : " (not shown: far away)");
        }
        });
        C.lost_seen |= fresh;
        if (fresh) { C.placed_dirty = true; ++C.changes; }
        // the debris: where its box is; after 40 s it lies still for good; far away it is gone
        for (int p = 1; p < car_damage::kPieces; ++p) {
            if (!C.debris[p]) continue;
            glm::mat4 m;
            const glm::vec3 from(C.debris_xf[p][3]);
            if (eng.physics_->get_body_world_matrix(C.debris[p], m) && std::isfinite(m[3].x + m[3].y + m[3].z)) C.debris_xf[p] = m;
            C.debris_t[p] += dt;
            const glm::vec3 dp(C.debris_xf[p][3]);
            if (dt>0 && dt<=.1f && C.debris_t[p]<4.f && close_by && secondary.size()<12 &&
                glm::distance(dp,from)<25.f) {
                const auto velocity=eng.physics_->get_linear_velocity(C.debris[p]);
                car_damage::PanelContact hit;
                const JeepState* target=nullptr;
                auto test_car=[&](const JeepState* other) {
                    if (!other || other==&J || !other->posed ||
                        (eng.net_ && !other->net_mine && other!=eng.jeep_)) return;
                    const auto rel=velocity-other->st.velocity;
                    const glm::vec3 origin(other->st.body[3]);
                    if (glm::dot(rel,rel)<16.f || glm::distance(dp,origin)>15.f+glm::length(rel)*dt) return;
                    const auto inv=glm::transpose(glm::mat3(other->st.body));
                    const auto a=inv*(from-origin+other->st.velocity*dt),b=inv*(dp-origin);
                    for (const auto& box:other->boxes)
                        if (hit.test(a,b,box.center,box.half_extents,.045f)) target=other;
                };
                for (auto* other:eng.jeep_all_) test_car(other);
                for (const auto& npc:eng.npc_cars_) if (npc.agent>=0) test_car(npc.car);
                if (target) {
                    const auto n=glm::mat3(target->st.body)*hit.normal;
                    const float closing=glm::dot(target->st.velocity-velocity,n);
                    const float mass=car_damage::panel_mass(p,M.pieces.h[p]);
                    const float blow=car_damage::panel_blow(mass,closing);
                    if (blow>1.f) {
                        const auto contact=glm::mix(from,dp,hit.time);
                        secondary.push_back({target,contact,n,blow});
                        const float impulse=1.08f*closing*mass*target->tune.mass/(mass+target->tune.mass);
                        eng.physics_->apply_impulse(C.debris[p],n*impulse);
                        if (target==eng.jeep_ && target->spawned) eng.physics_->vehicle_impulse(-n*impulse,contact);
                    }
                }
            }
            const bool lost_below = dp.y < eng.sys<CarGroundSys>().car_ground(dp.x, dp.z) - 3.0f;
            const bool too_far = glm::distance(dp, eye) > 250.0f;
            if (C.debris_t[p] > 40.0f || lost_below || too_far) {
                eng.physics_->remove_body(C.debris[p]);
                C.debris[p] = 0;
                if (lost_below || too_far) C.debris_xf[p] = kHidden;
            }
            C.placed_dirty = true;
        }
        // WINDOWS THAT BROKE since the last frame (a blow, a shot, a crushed roof, or another machine said so):
        // the glass bursts into pieces (glass.cpp's shards) and is gone from the frame
        if (const uint8_t fw = uint8_t(C.st.windows & ~C.windows_seen)) {
            for (int w = 0; w < car_damage::kWindows; ++w)
                if ((fw & (1u << w)) && J.n_win[w] && close_by && glm::distance(at, cam_eye()) < 200.0f) car_glass_burst(J, w);
            C.windows_seen |= fw;
            C.placed_dirty = true;
        }
        // WHEELS THAT CAME OFF: the car simulated here drives on without it (every frame: a car taken over later
        // is told too - cage_car.h wheel_off); the wheel rolls away on a body of its own, 40 s
        vibe::fn_part([&] {
        for (int w = 0; w < 4; ++w) {
            const uint16_t bit = uint16_t(1u << (car_damage::kWheelBit + w));
            if (!(C.st.lost & bit)) continue;
            if (&J == eng.jeep_ && J.spawned && eng.physics_->vehicle_is_cage()) eng.physics_->vehicle_wheel_off(w, true);
            if (!(C.lost_seen & bit)) {
                if (remote && !C.debris_pose[car_damage::kWheelBit+w].ready(C.wthrow_set[w],dt)) continue;
                C.lost_seen |= bit;
                C.placed_dirty = true; ++C.changes;
                if (g_log()) log::infof("[car damage] %s: wheel %d came off", J.dir.c_str(), w);
                // (2026-12-05, crash spectacle: a rubber tyre on its rim that rolls and bounces away - car_crashfx.cpp; it was
                //  a 24 kg bullet-layer cylinder with heavy angular damping that slid and stopped)
                if (close_by && glm::distance(at, cam_eye()) < 200.0f && J.posed) car_crashfx_wheel_spawn(J, w);
            }
            if (C.wdebris[w]) {
                glm::mat4 m;
                if (eng.physics_->get_body_world_matrix(C.wdebris[w], m) && std::isfinite(m[3].x + m[3].y + m[3].z))
                    C.wdebris_xf[w] = m * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, C.wbody_hh[w], 0.0f));      // (the tyre body's frame is at its inner face: its middle)
                C.wdebris_t[w] += dt;
                const glm::vec3 dp(C.wdebris_xf[w][3]);
                const bool lost_below = dp.y < eng.sys<CarGroundSys>().car_ground(dp.x, dp.z) - 3.0f, too_far = glm::distance(dp, cam_eye()) > 250.0f;
                if (C.wdebris_t[w] > 40.0f || lost_below || too_far) {
                    eng.physics_->remove_body(C.wdebris[w]);
                    C.wdebris[w] = 0;
                    if (lost_below || too_far) C.wdebris_xf[w] = kHidden;
                }
                C.placed_dirty = true;
            }
        }
        });
        // THE BENT MESHES, written without waiting for anything: (1) the vertices are bent on a worker
        // thread from a copy of the damage; (2) they go into the set of the car's own meshes that is
        // not shown (written and its ray-tracing structures built in a submit of their own, a fence);
        // (3) once the GPU is done, that set is shown. A set is written again only 5 frames after it
        // was last shown (the frames in flight are done with it). Near cars only (400 m), at most
        // Refresh more often during a nearby impact, once the skin is bound.
        if (C.pending_set >= 0 && vkGetFenceStatus(eng.device_, C.fence) == VK_SUCCESS) {
            for (auto& t : C.temp) vmaDestroyBuffer(eng.allocator_, t.first, t.second);
            C.temp.clear();
            C.cur = C.pending_set; C.pending_set = -1;
            C.revision[C.cur]=C.pending_changes;
            const auto& S = C.own[C.cur];
            for (size_t i = 0; i < M.parts.size() && i < S.size(); ++i) {
                CastleMeshGpu& g = eng.jeep_draw_[J.draw_first + M.parts[i].offset];
                use_car_geometry(g, S[i]);
            }
            for (size_t i = J.draw_first; i < J.draw_first + J.n_parts() && i < X.flag.size(); ++i) X.flag[i] = 1;
            C.draw_pos.swap(C.upload_pos);
            C.placed_dirty = true;
            C.drawn = C.pending_changes; C.swap_frame = eng.frame_number_;
            ++X.uploads;
        }
        if (C.bending.valid() && C.pending_set < 0 && eng.frame_number_ > C.swap_frame + 4 &&
            C.bending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const auto t1 = Clock::now();
            const std::vector<std::vector<Vertex>> verts = C.bending.get();
            const int w=(&J==eng.jeep_ && J.driving)
                ? car_review::write_slot(C.cur,C.revision,C.replay_from):(C.cur+1)%2;
            const bool create = C.own[w].empty();
            if (C.orig.empty()) {
                std::vector<uint32_t> ids;
                for (const auto& part:M.parts) {
                    const auto id=eng.jeep_draw_[J.draw_first+part.offset].vehicle_slot;
                    if (id) ids.push_back(id);
                }
                eng.sys<CarStreamSys>().upload_vehicle_parts(ids);
                for (const auto& part:M.parts) {
                    auto& g=eng.jeep_draw_[J.draw_first+part.offset];
                    eng.sys<CarStreamSys>().resolve_vehicle_part(g);
                    C.orig.push_back(g);
                }
            }
            if (create) C.own[w] = C.orig;
            std::vector<const std::vector<uint32_t>*> idx(M.parts.size());
            for (size_t i = 0; i < M.parts.size(); ++i) idx[i] = &M.parts[i].idx;
            if (!X.pool) {
                VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
                pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
                pci.queueFamilyIndex = eng.graphics_queue_family_;
                vk_check(vkCreateCommandPool(eng.device_, &pci, nullptr, &X.pool), "car damage pool");
            }
            if (!C.cb) {
                VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
                ai.commandPool = X.pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
                vk_check(vkAllocateCommandBuffers(eng.device_, &ai, &C.cb), "car damage cb");
                VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
                vk_check(vkCreateFence(eng.device_, &fci, nullptr, &C.fence), "car damage fence");
            }
            vkResetFences(eng.device_, 1, &C.fence);
            vkResetCommandBuffer(C.cb, 0);
            VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkBeginCommandBuffer(C.cb, &bi);
            car_mesh_write(C.own[w], verts, idx, create, C.cb, C.temp);
            vkEndCommandBuffer(C.cb);
            VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
            si.commandBufferCount = 1; si.pCommandBuffers = &C.cb;
            queue_thread::check("car damage submit");
            vk_check(vkQueueSubmit(eng.graphics_queue_, 1, &si, C.fence), "car damage submit");
            C.pending_set = w; C.pending_changes = C.bending_changes;
            ++X.n_upload;
            X.ms_upload += ms_since(t1);
            if (g_log()) {
                size_t ns = 0, nv = 0; float mv = 0.0f;
                for (const auto& pv : verts) for (const Vertex& v : pv) { const float l = glm::length(v.normal); ++nv; if (l > 1.05f) ++ns; }
                for (size_t i = 0; i < M.parts.size(); ++i) for (size_t v = 0; v < M.parts[i].verts.size() && v < verts[i].size(); ++v) mv = std::max(mv, glm::distance(verts[i][v].position, M.parts[i].verts[v].position));
                log::infof("[car damage] %s: meshes written (%zu vertices, %zu scratched, moved %.2f m at most; bent in %.1f ms on a worker, %.1f ms here)%s",
                           J.dir.c_str(), nv, ns, double(mv), C.bend_ms, ms_since(t1), create ? ", its own copies made" : "");
            }
        }
        const float upload_interval = X.struck_t > 0.0f && glm::distance(at,eye)<25.0f ? 0.04f : 0.25f;
        if (C.changes != C.drawn && C.changes != C.bending_changes && !C.bending.valid() && C.pending_set < 0 && close_by && C.since_upload > upload_interval && M.bound && !M.parts.empty()) {
            std::shared_ptr<CarDamageState::Model> mp = C.model;
            car_damage::State snap = C.st;
            C.upload_pos = snap.cage.pos;
            double* bend_ms = &C.bend_ms;
            C.bending = std::async(std::launch::async, [mp, snap, bend_ms]() {
                const auto tb = Clock::now();
                auto v = CarDamageState::vertices(*mp, snap);
                *bend_ms = ms_since(tb);
                return v;
            });
            C.bending_changes = C.changes;

            C.since_upload = 0.0f;
        }
        // a car nobody places every frame (it stands): its pieces placed again
        if (C.placed_dirty && J.posed && !(&J == eng.jeep_ && J.spawned)) eng.sys<CarSeatsSys>().jeep_place(J, J.st, 0.0f);
        C.placed_dirty = false;
    }
    // hit() can insert into X.cars, so wait until traversal has finished.
    for (const auto& s:secondary) X.hit(*s.car,s.at,s.n,s.speed,0,"flying panel");
    // A joining player should see parked wrecks immediately. Keep the
    // periodic resend for cars that have not yet been registered locally.
    const size_t peers = eng.net_ ? eng.net_->players().size() : 0;
    const uint32_t serial = eng.net_ ? eng.net_->join_serial() : 0;
    const bool joined = peers && serial != X.join_serial;
    X.join_serial = serial;
    // The first damage update can precede the car's ownership or the
    // list of claimed traffic vehicles. Refresh once after both arrive.
    if (joined) X.join_resend=1.25f;
    const bool refresh=X.join_resend>0 && X.join_resend<=dt;
    X.join_resend=std::max(0.f,X.join_resend-dt);
    if (peers)
        for (size_t i = 0; i < eng.jeep_all_.size() && i < size_t(net::kMaxCars); ++i) {
            JeepState& J = *eng.jeep_all_[i];
            auto* C = X.car(J, false);
            if (!C || !(J.net_mine || (&J == eng.jeep_ && J.spawned))) continue;
            // Correct drift once a released body sleeps. If another
            // collision wakes it, publish its next resting place too.
            if (J.net_key && C->st.lost && eng.physics_) {
                auto settle=[&](int p,uint32_t body,float age,const glm::mat4& xf) {
                    if (!(C->st.lost&(1u<<p)) || xf[3].y < -10000.f) return;
                    auto& sent=C->debris_pose[p].rest_sent;
                    if (body && eng.physics_->is_body_active(body)) {sent=false; return;}
                    if (sent ? !refresh : (!body || age<.5f)) return;
                    const auto q=glm::normalize(glm::quat_cast(glm::mat3(xf)));
                    eng.net_->send_event(net::release_pose(eng.net_->id(),J.net_key,p,glm::vec3(xf[3]),q,true));
                    sent=true;
                };
                for (int p=1;p<car_damage::kPieces;++p)
                    settle(p,C->debris[p],C->debris_t[p],C->debris_xf[p]);
                for (int w=0;w<4;++w)
                    settle(car_damage::kWheelBit+w,C->wdebris[w],C->wdebris_t[w],C->wdebris_xf[w]);
            }
            C->net_t -= dt;
            C->burst_left=std::max(0.f,C->burst_left-dt);
            const bool broke=C->sent_lost!=C->st.lost || C->sent_windows!=C->st.windows;
            if (broke || (C->changes!=C->net_sent && C->last_closing>6.f && C->burst_left<=0)) {
                C->net_t=0;
                C->burst_left=.55f;
            }
            if (joined || refresh || (C->changes != C->net_sent && C->net_t <= 0.0f) || C->net_t < -5.0f) {
                const std::vector<uint8_t> w = car_damage::encode(C->st, uint8_t(i));
                eng.net_->send_car_damage(J.net_key, w.data(), w.size());
                if (g_log() && w[0]>=7) log_wheel_damage("sent",J.net_key,C->st);
                C->sent_lost=C->st.lost; C->sent_windows=C->st.windows;
                C->net_sent = C->changes; C->net_t = C->burst_left>0 ? .10f:.25f;
            }
        }
    X.fire_seconds += std::max(dt, 0.f);
    car_shot_tick(dt);                     // (laser shots: fires, blasts, flat tyres' sparks - car_shot.cpp)
    car_crashfx_tick(dt);                  // (crash spectacle: loose wheels, glass, scrape sparks, engine fires - car_crashfx.cpp)
    X.ms_tick += ms_since(t0);
    if (g_log() && eng.frame_number_ % 300 == 0 && !X.cars.empty()) {
        log::infof("[car damage] cost over 300 frames: %.3f ms a frame in all (meshes %.2f ms over %d writes, %.2f ms each), %d contacts taken as damage, %zu damaged cars",
                   X.ms_tick / 300.0, X.ms_upload, X.n_upload, X.n_upload ? X.ms_upload / X.n_upload : 0.0, X.n_hits, X.cars.size());
        for (auto& kv : X.cars) { const auto& C = *kv.second; const JeepState& J = *static_cast<const JeepState*>(kv.first);
            log::infof("[car damage] %s: changes %u, drawn %u, bending %u (%s), pending set %d, shown set %d, %.1f s since a write, %s, posed %d, %.0f m off, %zu marks", J.dir.c_str(), C.changes, C.drawn, C.bending_changes, C.bending.valid() ? "under way" : "none", C.pending_set, C.cur, double(C.since_upload), C.model->bound ? "bound" : "NOT bound", int(J.posed), double(glm::distance(glm::vec3(J.st.body[3]), eye)), C.st.marks.size()); }
        X.ms_tick = X.ms_upload = 0.0; X.n_upload = 0; X.n_hits = 0;
    }
}

void CarCrashSys::car_damage_receive(const uint8_t* d, size_t n, uint16_t key) {
    if (!eng.cdmg_ || n < 2) return;
    // (protocol 37: the car by its key; encode's number is a hint - net_state.h car_index_for. None here: left alone,
    //  never another car's dents)
    const int ci = net::car_index_for(key, int(d[1]), int(eng.jeep_all_.size()), [&](int i) { return eng.jeep_all_[size_t(i)]->net_key; });
    if (ci < 0) return;
    const size_t car = size_t(ci);
    JeepState& J = *eng.jeep_all_[car];
    if (J.net_mine || (&J == eng.jeep_ && J.spawned)) return;          // (ours: we say what it is)
    auto* C = eng.cdmg_->car(J, true);
    if (!C) return;
    uint8_t c8 = 0;
    car_damage::State s = C->st;
    if (!car_damage::decode(d, n, c8, s)) return;
    const bool new_mesh=!C->st.same_body_mesh(s);
    // A repair clears both ends of a previous flight. The next
    // detachment of the same piece gets its own release window.
    const uint16_t repaired=C->lost_seen & ~s.lost;
    if (repaired) for (int p=1;p<16;++p) if (repaired&(1u<<p)) {
        C->debris_pose[p]={};
        if (p>=car_damage::kWheelBit) C->wthrow_set[p-car_damage::kWheelBit]=false;
        else if (p<car_damage::kPieces) C->release[p]={};
        else continue;
        auto& body=p>=car_damage::kWheelBit ? C->wdebris[p-car_damage::kWheelBit]:C->debris[p];
        if (body && eng.physics_) {eng.physics_->remove_body(body); body=0;}
        C->lost_seen&=uint16_t(~(1u<<p));
    }
    C->st = std::move(s);
    if (g_log() && d[0]>=7) log_wheel_damage("received",key,C->st);
    // A parked car may go a full second between poses. Apply a late
    // puncture, bend or repair to the current pose immediately.
    if (J.posed && J.net_owner && J.net_owner != ~0u)
        for (int w = 0; w < 4; ++w)
            place_remote_hub(J.st,w,J.wheel_pos[w],J.wheel_radius,
                             C->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),
                             (C->st.flat & (1u<<w))!=0,J.net_roll[w],C->st.history[w],C->st.hub_bend[w]);
    if (new_mesh) ++C->changes;
    C->net_sent=0xFFFFFFFFu;
    C->placed_dirty = true;
}

// Where a piece is drawn: `attached` (the body's or the door's own place), hanging loose by how
// few hit points it has left, or - fallen - on its tumbling box (or not at all).
glm::mat4 CarCrashSys::car_piece_m(const JeepState& J, int p, const glm::mat4& attached, bool prev) const {
    (void)prev;
    if (!eng.cdmg_ || p <= 0 || p >= car_damage::kPieces) return attached;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end()) return attached;
    const CarDamageState::Car& C = *it->second;
    if (C.st.lost & (1u << p)) {
        if (!(C.lost_seen & (1u << p)) || C.debris_xf[p][3].y < -10000.0f) return kHidden;
        return C.debris_xf[p] * glm::translate(glm::mat4(1.0f), -C.model->pieces.c[p]);
    }
    if ((p==car_damage::kDoorL || p==car_damage::kDoorR) &&
        (C.st.jammed&(1u<<(p-car_damage::kDoorL)))) return attached;
    const float hp0 = car_damage::piece_hp(p);
    const float k = std::clamp(1.0f - C.st.hp[p] / (0.5f * hp0), 0.0f, 1.0f);
    if (k <= 0.0f) return attached;
    const glm::vec3 lo = J.piece_lo[p], hi = J.piece_hi[p];
    glm::vec3 hinge(0.0f), axis(1.0f, 0.0f, 0.0f);
    float ang = 0.0f;
    switch (p) {
        case car_damage::kBumperF: hinge = { 0.0f, hi.y, hi.z }; ang = -0.20f; break;      // (its nose drops)
        case car_damage::kGrille: hinge = { 0.0f, hi.y, hi.z }; ang = -0.34f; break;
        case car_damage::kBumperR: hinge = { 0.0f, hi.y, lo.z }; ang = 0.20f; break;
        case car_damage::kBonnet:  hinge = { 0.0f, hi.y, hi.z }; ang = 0.30f; break;       // (its latch gone: the front edge springs up, 17 degrees)
        case car_damage::kBoot:    hinge = { 0.0f, hi.y, lo.z }; ang = -0.25f; break;      // (the lid's back edge / the tailgate's foot comes up and out)
        case car_damage::kWingL:   hinge = { hi.x, hi.y, 0.5f * (lo.z + hi.z) }; axis = { 0.0f, 0.0f, 1.0f }; ang = -0.22f; break;      // (its foot sticks out)
        case car_damage::kWingR:   hinge = { lo.x, hi.y, 0.5f * (lo.z + hi.z) }; axis = { 0.0f, 0.0f, 1.0f }; ang = 0.22f; break;
        case car_damage::kMirrorL: hinge = { hi.x, 0.5f * (lo.y + hi.y), 0.5f * (lo.z + hi.z) }; axis = { 0.0f, 0.0f, 1.0f }; ang = 0.6f; break;
        case car_damage::kMirrorR: hinge = { lo.x, 0.5f * (lo.y + hi.y), 0.5f * (lo.z + hi.z) }; axis = { 0.0f, 0.0f, 1.0f }; ang = -0.6f; break;
        case car_damage::kDoorL:   hinge = J.door_hinge[0]; axis = { 0.0f, 1.0f, 0.0f }; ang = -0.30f; break;      // (ajar)
        case car_damage::kDoorR:   hinge = J.door_hinge[1]; axis = { 0.0f, 1.0f, 0.0f }; ang = 0.30f; break;
        default: return attached;
    }
    // (2026-12-12, round 2, engine/car_flap.h: the swing on its hinge, driven by the car's motion - it opens further and
    //  comes back, not welded at its angle)
    const float opening=car_flap::angle(C.flap[p],ang,k);
    glm::mat4 m = attached;
    // TORN, HANGING BY ONE MOUNT (car_flap::tear_of: under a fifth of its hit points). The end that holds is on the side the
    // car was crushed less (the cage: the same on every machine); the other end has let go.
    const float tear = car_flap::tear_of(C.st.hp[p] / hp0);
    if (tear > 0.0f) {
        float left = 0.0f, right = 0.0f;
        const auto& cg = C.st.cage;
        for (size_t i = 0; i < cg.pos.size() && i < cg.rest.size(); ++i) {
            if (cg.rest[i].z < lo.z - 0.5f || cg.rest[i].z > hi.z + 0.5f) continue;
            (cg.rest[i].x < 0.0f ? left : right) += glm::distance(cg.pos[i], cg.rest[i]);
        }
        // A narrow hit can pull a bracket free between rail stations.
        for (const auto& hit:C.st.marks) {
            if (hit.shortening<=0) continue;
            const float distance=glm::distance(hit.p,glm::clamp(hit.p,lo,hi));
            const float transfer=1.f-glm::smoothstep(.05f,.25f+hit.r,distance);
            (hit.p.x<0 ? left:right)+=hit.shortening*transfer;
        }
        const float hold = left > right ? 1.0f : -1.0f;       // +1: the right end holds (the left was crushed more)
        const float hx = hold > 0.0f ? hi.x : lo.x, w = std::max(hi.x - lo.x, 0.2f);
        glm::vec3 tp(0.0f), ta(0.0f, 0.0f, 1.0f);
        float tang = 0.0f;
        switch (p) {
            case car_damage::kBumperF: case car_damage::kBumperR: case car_damage::kGrille:
                tp = { hx, hi.y, 0.5f * (lo.z + hi.z) };       // (its free end down onto the road - no further)
                tang = hold * std::min(0.5f, (lo.y + 0.03f) / w + (hi.y - lo.y) / w); break;
            case car_damage::kBonnet: case car_damage::kBoot:
                tp = { hx, lo.y, p == car_damage::kBonnet ? hi.z : lo.z };      // (twisted: the free side's corner up)
                tang = -hold * 0.22f; break;
            case car_damage::kDoorL: case car_damage::kDoorR:
                tp = { 0.5f * (lo.x + hi.x), lo.y + 0.1f, p == car_damage::kDoorL ? J.door_hinge[0].z : J.door_hinge[1].z };      // (by its lower hinge: the back edge sags)
                ta = { 1.0f, 0.0f, 0.0f }; tang = 0.16f; break;
            case car_damage::kWingL: case car_damage::kWingR:
                tp = { 0.5f * (lo.x + hi.x), hi.y, lo.z };     // (by its top front corner: its back end drops)
                ta = { 1.0f, 0.0f, 0.0f }; tang = 0.25f; break;
            default: tp = hinge; ta = axis; tang = ang;          // (a mirror dangles further)
        }
        m = m * glm::translate(glm::mat4(1.0f), tp) * glm::rotate(glm::mat4(1.0f), tang * tear, ta) * glm::translate(glm::mat4(1.0f), -tp);
    }
    return m * glm::translate(glm::mat4(1.0f), hinge) * glm::rotate(glm::mat4(1.0f), opening, axis) * glm::translate(glm::mat4(1.0f), -hinge);
}

glm::mat4 CarCrashSys::car_cap_m(const JeepState& J, int p, const glm::mat4& body) const {
    if (!eng.cdmg_ || p <= 0) return kHidden;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end()) return kHidden;
    if (p>=car_damage::kWheelBit && p<car_damage::kWheelBit+4)
        return (it->second->st.lost & it->second->lost_seen & (1u<<p)) ? body:kHidden;
    if (p>=car_damage::kPieces) return kHidden;
    // (2026-12-12, round 3, "a gap opening at a seam, the edge showing inner metal": a piece hanging open past a third of its
    //  strength gapes at its seams - what is behind it, bent with the body, now shows through the gap instead of the hollow
    //  inside of the skin; it lies within the piece's bounds, under it, so the closed parts of the piece still cover it)
    const auto& st = it->second->st;
    const bool gapes = st.hp[p] < 0.35f * car_damage::piece_hp(p);
    return ((st.lost & (1u << p)) || gapes) ? body : kHidden;
}

float CarCrashSys::car_steer_bias(const JeepState& J) const {
    if (!eng.cdmg_) return 0.0f;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end()) return 0.0f;
    const auto& cage = it->second->st.cage;
    const float t = 0.5f * (car_damage::toe(cage, J.wheel_pos[0]) + car_damage::toe(cage, J.wheel_pos[1]));
    // (the cage's bend at the front wheels and their own alignment, knocked by blows and hard landings, together as
    //  a car left to itself feels them - car_deform::steer_pull; 2026-12-04 round 4: each was a steering angle before)
    const auto& st = it->second->st;
    return car_deform::steer_pull(st.align[0], st.align[1], J.tune.max_steer, t);
}

// The cage and running gear determine mechanical damage. Fire and
// fluid losses can keep damaging the engine between changes to the cage.
float CarCrashSys::car_engine_health(const JeepState& J) const {
    if (!eng.cdmg_) return 1.0f;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end() || !it->second) return 1.0f;
    CarDamageState::Car& C = *it->second;
    // The fire clock advances between changes to the cage. A fire put
    // out early can spare the engine, but cooling cannot repair it.
    if (C.st.fire) {
        const float was=C.engine;
        C.engine=std::min(was,C.st.fire_health_limit());
        if (was>=car_engine::kDead && C.engine<car_engine::kDead && g_log())
            log::infof("[car damage] %s: engine stopped by fire after %.2f s",J.dir.c_str(),double(C.st.fire_age));
    }
    if (C.engine_gen == uint32_t(C.st.gen)) return C.engine;
    C.engine_gen = uint32_t(C.st.gen);
    const car_damage::Cage* B = eng.cdmg_->cage_of(J.dir);
    if (!B || B->pos.size() != C.st.cage.pos.size() || B->pos.empty()) return C.engine;
    const auto damage=car_engine::assess(B->pos,C.st.cage.pos,J.tune.rear_engine,C.running_gear);
    C.exhaust_leak=glm::smoothstep(.10f,.52f,damage.exhaust);
    float h=car_engine::health(damage.bay,damage.shell);
    h = std::min(h, C.st.fuel_health_limit());
    // (never better again: the simulated cage springs back a little after a blow - an engine does not mend)
    C.engine = std::min(C.engine, std::clamp(h, 0.0f, 1.0f));
    if (g_log()) log::infof("[car damage] %s: the engine bay crushed %.2f m (%.2f m at most anywhere): engine at %.0f %%", J.dir.c_str(), double(damage.bay), double(damage.shell), double(100.0f * C.engine));
    return C.engine;
}
float CarCrashSys::car_engine_power(const JeepState& J) const {
    const float h = car_engine_health(J);
    if (h < 0.08f) return 0.0f;
    float drive=1;
    if (eng.cdmg_) if (auto* C=eng.cdmg_->car(J,false)) {
        // Cage cars transmit torque per axle, including on overrun.
        drive=(&J==eng.jeep_ && eng.physics_ && eng.physics_->vehicle_is_cage()) ?
            C->running_gear.motor_power():C->running_gear.power(J.tune.front_drive);
    }
    return drive*glm::mix(0.33f, 1.0f, glm::smoothstep(0.08f, 0.85f, h));
}

float CarCrashSys::jeep_draw_w(const CastleMeshGpu* g) const {
    if (!eng.cdmg_ || eng.jeep_draw_.empty() || g < eng.jeep_draw_.data() || g >= eng.jeep_draw_.data() + eng.jeep_draw_.size()) return -1.0f;
    const size_t i = size_t(g - eng.jeep_draw_.data());
    const bool dmg = i < eng.cdmg_->flag.size() && eng.cdmg_->flag[i];
    // (the body of the car simulated here, its doors and pieces - not its wheels nor its steering wheel,
    //  which have frames of their own: bent by its live flex in cube.vert)
    bool flex = false;
    if (eng.jeep_ && eng.jeep_->spawned && eng.jeep_->flex_show > 0.0f && i >= eng.jeep_->draw_first && i < eng.jeep_->draw_first + eng.jeep_->n_parts()) {
        const size_t k = i - eng.jeep_->draw_first;
        flex = k < eng.jeep_->n_body || k >= eng.jeep_->n_body + 4 * eng.jeep_->n_wheel + eng.jeep_->n_steer;
    }
    return flex ? (dmg ? -4.0f : -3.0f) : (dmg ? -2.0f : -1.0f);
}

void CarCrashSys::car_damage_restore(const JeepState& from, size_t first) {
    if (!eng.cdmg_) return;
    auto it = eng.cdmg_->cars.find(&from);
    if (it == eng.cdmg_->cars.end() || it->second->orig.empty()) return;
    const auto& C = *it->second;
    for (size_t i = 0; i < C.orig.size() && i < C.model->parts.size(); ++i) {
        const size_t k = first + C.model->parts[i].offset;
        if (k >= eng.jeep_draw_.size()) continue;
        CastleMeshGpu& g = eng.jeep_draw_[k];
        use_car_geometry(g, C.orig[i]);
    }
}

uint64_t CarCrashSys::car_damage_signature() const {
    if (!eng.cdmg_) return 0;
    uint64_t h = eng.cdmg_->uploads;
    for (const auto& kv : eng.cdmg_->cars)              // (fallen pieces move)
        for (int p = 1; p < car_damage::kPieces; ++p)
            if (kv.second->debris[p]) { const glm::vec3 d(kv.second->debris_xf[p][3]); h = h * 31u + uint64_t(int64_t(d.x * 64.0f) ^ (int64_t(d.y * 64.0f) << 20) ^ (int64_t(d.z * 64.0f) << 40)); }
    for (const auto& kv : eng.cdmg_->cars) {           // (broken windows, wheels that came off and roll)
        h = h * 31u + kv.second->st.windows + (uint64_t(kv.second->st.lost) << 8);
        for (int w = 0; w < 4; ++w)
            if (kv.second->wdebris[w]) { const glm::vec3 d(kv.second->wdebris_xf[w][3]); h = h * 31u + uint64_t(int64_t(d.x * 64.0f) ^ (int64_t(d.y * 64.0f) << 20) ^ (int64_t(d.z * 64.0f) << 40)); }
    }
    return h;
}

void CarCrashSys::car_damage_destroy() {
    if (!eng.cdmg_) return;
    if (eng.device_) vkDeviceWaitIdle(eng.device_);
    for (auto& kv : eng.cdmg_->cars) {
        for (int p = 1; p < car_damage::kPieces; ++p) if (kv.second->debris[p] && eng.physics_) eng.physics_->remove_body(kv.second->debris[p]);
        auto& C = *kv.second;
        for (int w = 0; w < 4; ++w) if (C.wdebris[w] && eng.physics_) eng.physics_->remove_body(C.wdebris[w]);
        if (C.bending.valid()) C.bending.wait();
        for (auto& meshes:C.own) eng.sys<PackagesSys>().destroy_mesh_parts(meshes);
        for (auto& t : C.temp) vmaDestroyBuffer(eng.allocator_, t.first, t.second);
        C.temp.clear();
        if (C.fence) vkDestroyFence(eng.device_, C.fence, nullptr);
    }
    if (eng.cdmg_->pool) { vkDestroyCommandPool(eng.device_, eng.cdmg_->pool, nullptr); eng.cdmg_->pool = VK_NULL_HANDLE; }
    eng.cdmg_->cars.clear();
    eng.cdmg_->flag.clear();
    for (auto& kv : eng.cdmg_->models) if (kv.second->binding.valid()) kv.second->binding.wait();
}

}  // namespace vibe

namespace vibe {

// THE DRIVEN CAR'S LIVE FLEX (2026-11-27): the cage's twist and bend (cage_car.h compute_flex) times
// the kind's flex_show (npc/car_handling.h), for cube.vert: the parts of the body of the car that is
// simulated here are drawn with tex_params.w -3 / -4 (jeep_draw_w) and bent there by it.
glm::vec4 CarCrashSys::jeep_flex() const {
    if (!eng.jeep_ || !eng.jeep_->spawned || !eng.jeep_->posed || eng.jeep_->flex_show <= 0.0f || !eng.physics_ || !eng.physics_->vehicle_is_cage()) return glm::vec4(0.0f);
    const glm::vec4 f = eng.jeep_->st.flex;
    // (and the twist the axles' articulation puts into a frame - one wheel up on a bump, the diagonal one
    //  down: (front left - front right) - (rear left - rear right) of the springs' lengths. The cage's own
    //  twist on smooth ground is next to nothing; this is what is seen off-road)
    const float* s = eng.jeep_->st.suspension;
    const float art = (s[0] - s[1]) - (s[2] - s[3]);
    const float track = std::max(std::abs(eng.jeep_->wheel_pos[1].x - eng.jeep_->wheel_pos[0].x), 0.5f);
    const float base = std::max(std::abs(eng.jeep_->wheel_pos[2].z - eng.jeep_->wheel_pos[0].z), 0.5f);
    const float twist = f.x + 0.12f * art / (track * base);
    // (what is drawn is held to a believable frame's flex: 3.4 degrees over 4 m, 4 cm of bend over 4 m -
    //  in a tumble the cage bends further for a moment, and the body is not shown folding with it)
    return glm::vec4(std::clamp(twist * eng.jeep_->flex_show, -0.015f, 0.015f), std::clamp(f.y * eng.jeep_->flex_show, -0.01f, 0.01f), f.z, f.w);
}

}  // namespace vibe

// ---------------------------------------------------------------------------------------------
// CAR GLASS AND WHEELS THAT COME OFF (2026-11-28). The windows are parts of their own (jeep_load "THE WINDOWS":
// the glass of the body cut into windscreen, rear window, the doors' and the rear side windows); the maths of
// when one breaks is car_damage.cpp's (hit: a blow near it, a crushed roof; window_shot: a bolt). Here: the
// bolts' way against them, a blast, the glass bursting into pieces - glass.cpp's shards, as a building's
// toughened pane does - and where a window or a wheel is drawn. Hooks: VIBE_TEST_CAR_GLASS=<car>,<frame>
// (the car's windows shot), VIBE_TEST_CAR_WHEEL=<car>,<frame>[,<wheel>] (a blow at a wheel that takes it off).
#include "engine/vk_engine/state/glass.h"

namespace vibe {

glm::mat4 CarCrashSys::car_window_m(const JeepState& J, int w, const glm::mat4& host) const {
    if (w < 0 || w >= car_damage::kWindows) return host;
    if (eng.cdmg_) {
        auto it = eng.cdmg_->cars.find(&J);
        if (it != eng.cdmg_->cars.end() && (it->second->st.windows & (1u << w))) return kHidden;
    }
    // (a front door's glass wound down into the door: a passenger leaning out - jeep_ride_place)
    if (w == car_damage::kWinDoorL || w == car_damage::kWinDoorR) {
        const float d = J.win_down[w - car_damage::kWinDoorL];
        if (d > 0.001f) return host * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -std::min(d, 1.0f) * 0.95f * (J.win_hi[w].y - J.win_lo[w].y), 0.0f));
    }
    return host;
}

glm::mat4 CarCrashSys::car_wheel_m(const JeepState& J, int w, const glm::mat4& attached) const {
    if (!eng.cdmg_ || w < 0 || w > 3) return attached;
    auto it = eng.cdmg_->cars.find(&J);
    if (it == eng.cdmg_->cars.end()) return attached;
    const CarDamageState::Car& C = *it->second;
    const uint16_t bit = uint16_t(1u << (car_damage::kWheelBit + w));
    if (!(C.st.lost & bit) || !(C.lost_seen & bit)) {
        // KNOCKED OUT OF LINE (2026-12-03, car_deform.h Align): turned about the car's up (toe) and its length
        // (camber) round the wheel's own middle - on top of its steering and its spin
        auto al=C.st.align[w];
        al.camber=C.st.axle_camber(w,J.tune.wheel_pos[w].x);
        const auto up=glm::normalize(glm::vec3(J.st.body[1]));
        const auto c=glm::vec3(attached[3]);
        auto m=attached;
        if (std::abs(al.toe)>.003f || std::abs(al.camber)>.003f) {
            const auto fw=glm::normalize(-glm::vec3(J.st.body[2]));
            const auto R=glm::rotate(glm::mat4(1),-al.toe,up)*glm::rotate(glm::mat4(1),al.camber,fw);
            m=glm::translate(glm::mat4(1),c)*R*glm::translate(glm::mat4(1),-c)*m;
        }
        // Simulated hubs have already dropped with the tyre. Rigid
        // proxies retain a full-height axle, so pivot at ground level.
        const float radius=J.st.rolling_scale[w];
        const float scale=radius>0 ? radius:C.st.history[w].remote_scale((C.st.flat&(1u<<w))!=0);
        if (scale>=1.f) return m;
        const auto pivot=radius>0 ? c:c-up*J.wheel_radius;
        const glm::mat3 squash=glm::mat3(1)-(1-scale)*glm::outerProduct(up,up);
        return glm::translate(glm::mat4(1),pivot)*glm::mat4(squash)*glm::translate(glm::mat4(1),-pivot)*m;
    }
    if (C.wdebris_xf[w][3].y < -10000.0f) return kHidden;
    // (the body's axis is its y; the wheel mesh's axle is its x, its outer face +x - a left wheel turned round)
    glm::mat4 m = C.wdebris_xf[w] * glm::rotate(glm::mat4(1.0f), 1.5707963f, glm::vec3(0.0f, 0.0f, 1.0f));
    if (J.wheel_pos[w].x < 0.0f) m = m * glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
    return m;
}

void CarCrashSys::car_glass_burst(const JeepState& J, int w) {
    const int lens=w-car_damage::kWindows;
    if (!eng.glass_ || w<0 || lens>1 || (lens<0 && !J.n_win[w])) return;
    GlassState& G = *eng.glass_;
    const glm::mat4& B = J.st.body;
    const glm::vec3 lo=lens>=0 ? J.head[lens]-glm::vec3(.12f,.075f,.01f):J.win_lo[w],
                    hi=lens>=0 ? J.head[lens]+glm::vec3(.12f,.075f,.01f):J.win_hi[w], d=hi-lo;
    // the window as a flat rectangle: a side one stands in its plane along the car; the windscreen leans back
    // (its foot ahead), the rear window forward (its foot behind)
    glm::vec3 o, u, v;
    glm::vec2 sz;
    if (lens>=0) { o=lo; u={1,0,0}; v={0,1,0}; sz={d.x,d.y}; }
    else if (w >= car_damage::kWinDoorL) { o = { 0.5f * (lo.x + hi.x), lo.y, lo.z }; u = { 0, 0, 1 }; v = { 0, 1, 0 }; sz = { d.z, d.y }; }
    else if (w == car_damage::kWinFront) { o = lo; u = { 1, 0, 0 }; v = glm::normalize(glm::vec3(0.0f, d.y, d.z) + glm::vec3(0.0f, 1e-4f, 0.0f)); sz = { d.x, glm::length(glm::vec2(d.y, d.z)) }; }
    else { o = { lo.x, lo.y, hi.z }; u = { 1, 0, 0 }; v = glm::normalize(glm::vec3(0.0f, d.y, -d.z) + glm::vec3(0.0f, 1e-4f, 0.0f)); sz = { d.x, glm::length(glm::vec2(d.y, d.z)) }; }
    const glm::mat3 R(B);
    const glm::vec3 ow(B * glm::vec4(o, 1.0f)), uw = R * u, vw = R * v;
    glm::vec3 nw = glm::cross(uw, vw);
    nw = glm::length(nw) > 1e-5f ? glm::normalize(nw) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 centre = ow + uw * (0.5f * sz.x) + vw * (0.5f * sz.y);
    const float floor_y = eng.sys<CarGroundSys>().car_ground(centre.x, centre.z);
    const bool dice = w != car_damage::kWinFront;              // (toughened: small dice; the windscreen: larger pieces)
    const auto com=glm::vec3(B[3])+R*glm::vec3(0,J.tune.com_height,
        glm::mix(J.tune.wheel_pos[2].z,J.tune.wheel_pos[0].z,J.tune.front_weight));
    const float area = std::max(sz.x * sz.y, 0.05f);
    const int n = lens>=0 ? 24 : dice ? std::clamp(int(area * 400.0f), 160, 420) : std::clamp(int(area * 40.0f), 26, 180);
    // Each vehicle and pane has its own sequence, independent of render order.
    uint32_t rng = 0x9E3779B9u ^ uint32_t(J.net_key)*0x85ebca6bu ^ uint32_t(w+1)*0xc2b2ae35u;
    rng ^= uint32_t(eng.frame_number_) * 2654435761u + uint32_t(w);
    glm::vec2 origin=sz*.5f;
    if (lens<0 && eng.cdmg_) if (auto* C=eng.cdmg_->car(J,false); C && C->st.crack[w])
        origin=sz*glm::vec2(C->st.crack_uv[w][0],C->st.crack_uv[w][1])/255.f;
    for (int k = 0; k < n; ++k) {
        const glm::vec2 q(frand_range(rng, 0.0f, sz.x), frand_range(rng, 0.0f, sz.y));
        GlassState::Shard sh;
        sh.pos = ow + uw * q.x + vw * q.y;
        sh.ex = uw; sh.ey = vw;
        sh.pane_o = ow; sh.pane_n = nw;
        sh.vehicle = true;
        sh.floor_y[0] = sh.floor_y[1] = floor_y;
        const float side = frand_range(rng, 0.0f, 1.0f) < (dice ? 0.45f : 0.6f) ? -1.0f : 1.0f;      // (most fall in; a crumbling toughened pane spills out as much)
        const auto local_speed=J.st.velocity+glm::cross(J.st.angular_velocity,sh.pos-com);
        sh.vel = local_speed + nw * (side * frand_range(rng, 0.2f, 1.8f)) + glm::vec3(0.0f, frand_range(rng, -0.3f, 1.0f), 0.0f);
        const glm::vec2 ray=q-origin;
        const float distance=glm::length(ray);
        const float kick=std::min(3.2f,.11f*glm::length(J.st.velocity)+.65f);
        sh.vel+=(uw*ray.x+vw*ray.y)*(kick/(.16f+distance));
        sh.wait = std::min(.09f,distance*(dice ? .023f:.056f))+frand_range(rng,0.f,.025f);
        const float fragment=glm::mix(.42f,1.f,glm::smoothstep(.015f,.33f,distance));
        const float r = fragment*frand_range(rng, 0.04f, 0.12f);
        float a0 = frand_range(rng, 0.0f, 6.28f);
        if (dice) {
            // (toughened glass crumbles into small blunt dice, 1.1 - 2 cm, a little out of square - the crash spectacle,
            //  engine/car_crashfx.h; they lie on the road for half a minute, glinting)
            const float h = 0.5f * fragment * frand_range(rng, 0.011f, 0.020f);
            const glm::vec2 ax(std::cos(a0), std::sin(a0)), ay(-ax.y, ax.x);
            sh.c[0] = (-ax - ay) * h; sh.c[1] = (ax - ay) * h * frand_range(rng, 0.8f, 1.2f); sh.c[2] = (ax + ay) * h;
            sh.quad = true;
        } else
            for (int c = 0; c < 3; ++c) { sh.c[c] = r * frand_range(rng, 0.55f, 1.0f) * glm::vec2(std::cos(a0), std::sin(a0)); a0 += frand_range(rng, 1.5f, 2.7f); }
        sh.axis = glm::normalize(uw * frand_range(rng, -1.0f, 1.0f) + vw * frand_range(rng, -1.0f, 1.0f) + nw * frand_range(rng, -0.3f, 0.3f) + glm::vec3(1e-3f));
        sh.spin = glm::dot(J.st.angular_velocity,sh.axis)+frand_range(rng, 2.5f, 13.0f) * (dice ? 2.0f : 1.0f);
        sh.life = dice ? frand_range(rng, 25.0f, 40.0f) : frand_range(rng, 4.5f, 7.5f);
        sh.lie = frand_range(rng, 0.0f, 6.28f);
        G.shards.push_back(sh);
    }
    if (G.shards.size() > GlassState::kMaxShards)
        G.shards.erase(G.shards.begin(), G.shards.begin() + std::ptrdiff_t(G.shards.size() - GlassState::kMaxShards));
    eng.glass_sound(1, centre);
    if (g_log()) log::infof("[car damage] %s: the %s burst (%d pieces)", J.dir.c_str(), car_damage::window_name(w), n);
}

bool CarCrashSys::car_glass_ray(glm::vec3 a, glm::vec3 b, glm::vec3 dir) {
    (void)dir;
    if (!eng.cdmg_ || g_off()) return false;
    const double now = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    bool any = false;
    const glm::vec3 ab = b - a;
    const float L2 = std::max(glm::dot(ab, ab), 1e-8f);
    static std::vector<JeepState*> all; all = eng.jeep_all_;          // (and the NPC world's cars: they can be shot too, car_shot.cpp)
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) all.push_back(nc.car);
    for (JeepState* c : all) {
        if (!c || !c->posed) continue;
        const glm::vec3 cc(c->st.body[3]);
        const float t = std::clamp(glm::dot(cc - a, ab) / L2, 0.0f, 1.0f);
        if (glm::distance(a + ab * t, cc) > 4.5f) continue;
        const glm::mat4 inv = glm::inverse(c->st.body);
        const glm::vec3 la(inv * glm::vec4(a, 1.0f)), ld = glm::vec3(inv * glm::vec4(b, 1.0f)) - la;
        for (int w = 0; w < car_damage::kWindows; ++w) {
            if (!c->n_win[w]) continue;
            // (the segment against the window's box, a little grown: slabs)
            const glm::vec3 lo = c->win_lo[w] - glm::vec3(0.04f), hi = c->win_hi[w] + glm::vec3(0.04f);
            float t0 = 0.0f, t1 = 1.0f;
            bool hit = true;
            for (int k = 0; k < 3 && hit; ++k) {
                if (std::abs(ld[k]) < 1e-8f) { if (la[k] < lo[k] || la[k] > hi[k]) hit = false; continue; }
                float ta = (lo[k] - la[k]) / ld[k], tb = (hi[k] - la[k]) / ld[k];
                if (ta > tb) std::swap(ta, tb);
                t0 = std::max(t0, ta); t1 = std::min(t1, tb);
                if (t0 > t1) hit = false;
            }
            if (!hit || !car_damage::pane_crossed(w, c->win_lo[w], c->win_hi[w], la + ld * t0, la + ld * t1)) continue;
            auto* C = eng.cdmg_->car(*c, true);
            if (!C) break;
            if (C->st.windows & (1u << w)) continue;
            if (now - C->win_shot_at[w] < 0.25) continue;
            C->win_shot_at[w] = now;
            const bool broke = car_damage::window_shot(C->st, w);
            ++C->changes;
            any = true;
            if (!broke) {
                const glm::vec3 at = a + ab * t0;
                eng.glass_sound(0, at);
                if (gpup::on()) {                              // (crumbs and a breath of powder, most of it back toward the gun)
                    const glm::vec3 fly = ab / std::sqrt(L2);
                    gpup::Burst g; g.kind = gpup::Debris; g.count = 9;
                    g.pos = at - fly * 0.02f; g.pos_jit = glm::vec3(0.015f);
                    g.vel = -fly * 1.7f + glm::vec3(0.0f, 0.5f, 0.0f); g.vel_jit = 0.9f; g.speed_jit = 0.5f;
                    g.size = 0.0035f; g.size_jit = 0.5f; g.life = 2.2f; g.life_jit = 0.4f;
                    g.color = glm::vec3(0.74f, 0.83f, 0.82f); g.floor_y = eng.sys<CarGroundSys>().car_ground(at.x, at.z) - 0.01f;
                    gpup::emit(g);
                    g.count = 5; g.pos = at + fly * 0.03f; g.vel = fly * 2.6f; gpup::emit(g);
                    gunfx_wisp(at - fly * 0.02f, -fly, 0.5f, 0.32f, 0.4f);
                }
            }
            if (g_log()) log::infof("[car damage] %s: a shot through the %s%s", c->dir.c_str(), car_damage::window_name(w), broke ? ": it broke" : "");
        }
    }
    return any;
}

void CarCrashSys::car_glass_blast(glm::vec3 pos, float radius) {
    if (!eng.cdmg_ || g_off()) return;
    car_blast(pos, radius / 6.0f);          // (2026-12-03: and dents them - the crumple field, below; spawn_explosion gives 6 x its size)
    static std::vector<JeepState*> all; all = eng.jeep_all_;          // (and the NPC world's cars: they can be shot too, car_shot.cpp)
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) all.push_back(nc.car);
    for (JeepState* c : all) {
        if (!c || !c->posed || glm::distance(glm::vec3(c->st.body[3]), pos) > radius + 3.0f) continue;
        for (int w = 0; w < car_damage::kWindows; ++w) {
            if (!c->n_win[w]) continue;
            const glm::vec3 wc(c->st.body * glm::vec4(0.5f * (c->win_lo[w] + c->win_hi[w]), 1.0f));
            if (glm::distance(wc, pos) > 0.8f * radius) continue;
            auto* C = eng.cdmg_->car(*c, true);
            if (!C || (C->st.windows & (1u << w))) continue;
            C->st.win_hp[w] = 0.0f; C->st.windows |= uint8_t(1u << w); ++C->st.gen; ++C->changes;
        }
    }
}

}  // namespace vibe

// ---------------------------------------------------------------------------------------------
// THE CRUMPLE FIELD, the engine's side (2026-12-03; the maths: engine/car_deform.h and car_damage.h's marks;
// docs/ARCHITECTURE.md "Cars crumple"). Every car that is shown can be dented now - the players', and the NPC
// world's (traffic, commuters, parked): by another car (jeep.cpp cars_collide -> car_npc_impact), by a blast
// (car_blast, from spawn_explosion through car_glass_blast), by a hard landing (car_damage_tick). A blow to an
// NPC car is told to the other machines as the blow itself (Event::CarImpact: the car, the point and the way in
// the car's own frame, the speed - 29 bytes), not as vertices; each machine bends its own copy.
// Hooks: VIBE_TEST_CAR_WALL=<frame>,<km/h>[,<way>] - the simulated car thrown at that speed against a block stood
// in its way (way 0: a wall across its nose; 1: a post, half a metre left of its middle; 2: sideways into a post
// at its left door; 3: backwards into a wall). The block is not drawn and stays. VIBE_TEST_CAR_NPC_HIT=<frame>,
// <km/h>: the nearest NPC car that is shown is struck on its nose and its left side at that speed (the blows
// only: nothing drives into it) and the player is stood beside it, looking at it. VIBE_TEST_CAR_BLAST=<frame>
// [,<m>]: a bomb's blast that far (4 m) to the left of the simulated car.
namespace vibe {

float CarCrashSys::car_wheel_grip(const JeepState& J, int w) const {
    if (!eng.cdmg_ || w < 0 || w > 3) return 1.0f;
    auto it = eng.cdmg_->cars.find(&J);
    return it == eng.cdmg_->cars.end() ? 1.0f : it->second->st.axle_grip(w);
}

void CarCrashSys::car_npc_impact(int agent, glm::vec3 p, glm::vec3 n_out, float closing, bool tell) {
    if (!eng.cdmg_ || g_off() || closing < 1.0f) return;
    for (const NpcCar& nc : eng.npc_cars_) {
        if (nc.agent != agent || !nc.car || !nc.car->posed) continue;
        JeepState& J = *nc.car;
        const glm::mat4 inv = glm::inverse(J.st.body);
        const glm::vec3 lp(inv * glm::vec4(p, 1.0f)), ln(inv * glm::vec4(-n_out, 0.0f));
        eng.cdmg_->hit(J, p, n_out, closing, 0.0f, "an NPC car was struck");
        if (tell && eng.net_) {
            net::Event e{};
            e.kind = net::Event::CarImpact; e.from = eng.net_->id(); e.to = uint32_t(agent);
            eng.net_->traffic().touch(agent,eng.frame_clock_s_);
            e.a[0] = lp.x; e.a[1] = lp.y; e.a[2] = lp.z; e.b[0] = ln.x; e.b[1] = ln.y; e.b[2] = ln.z; e.v = closing;
            eng.net_->send_event(e);
        }
        return;
    }
}

// Another machine's car struck an NPC car: the blow, in that car's own frame.
void CarCrashSys::car_impact_event(const net::Event& e) {
    if (!eng.cdmg_ || g_off() || e.kind != net::Event::CarImpact) return;
    const glm::vec3 lp(e.a[0], e.a[1], e.a[2]), ln(e.b[0], e.b[1], e.b[2]);
    if (glm::length(lp) > 12.0f || glm::length(ln) < 0.5f || glm::length(ln) > 1.5f || !(e.v >= 1.0f)) return;      // (not a blow on a car)
    for (const NpcCar& nc : eng.npc_cars_) {
        if (nc.agent != int(e.to) || !nc.car || !nc.car->posed) continue;
        const glm::mat4& B = nc.car->st.body;
        eng.cdmg_->hit(*nc.car, glm::vec3(B * glm::vec4(lp, 1.0f)), -glm::normalize(glm::vec3(B * glm::vec4(ln, 0.0f))), std::min(e.v, 60.0f), 0.0f, "an NPC car was struck (told)");
        return;
    }
}

// A BLAST DENTS THE CARS ROUND IT (2026-12-03; until now it broke their glass only): each car within 8.4 m x size
// is struck on the point of its body nearest the blast, from the blast's side - 34 m/s right at it (a wreck's
// worth), falling off as the square to nothing at the reach. A car that has itself blown up is past denting.
void CarCrashSys::car_blast(glm::vec3 pos, float size) {
    if (!eng.cdmg_ || g_off() || size < 0.3f) return;
    const float reach = 8.4f * std::min(size, 2.0f);
    static std::vector<JeepState*> all; all = eng.jeep_all_;
    for (const NpcCar& nc : eng.npc_cars_) if (nc.agent >= 0) all.push_back(nc.car);
    for (JeepState* c : all) {
        if (!c || !c->posed || glm::distance(glm::vec3(c->st.body[3]), pos) > reach + 4.0f) continue;
        if (auto* C = eng.cdmg_->car(*c, false); C && C->st.exploded) continue;
        float hx, z0, z1; c->body_box(hx, z0, z1);
        const glm::vec3 l(glm::inverse(c->st.body) * glm::vec4(pos, 1.0f));
        const glm::vec3 q(glm::clamp(l.x, -hx, hx), glm::clamp(l.y, 0.25f, 1.2f), glm::clamp(l.z, z0, z1));
        const glm::vec3 pw(c->st.body * glm::vec4(q, 1.0f));
        const float d = glm::distance(pw, pos);
        const float k = 1.0f - d / reach;
        if (k <= 0.0f) continue;
        const glm::vec3 out = d > 0.05f ? (pos - pw) / d : glm::vec3(0.0f, 1.0f, 0.0f);
        eng.cdmg_->hit(*c, pw, out, 34.0f * k * k * std::min(size, 1.5f), 0.0f, "a blast");
        if (auto* C = eng.cdmg_->car(*c, false)) C->placed_dirty = true;
    }
}

void CarCrashSys::car_deform_tests() {
    CarDamageState& X = *eng.cdmg_;
    if (static const char* tw = std::getenv("VIBE_TEST_CAR_WALL"); tw && eng.jeep_ && eng.jeep_->spawned && eng.jeep_->posed) {
        int at = 200, way = 0; float kmh = 60.0f;
        std::sscanf(tw, "%d,%f,%d", &at, &kmh, &way);
        if (static bool done = false; !done && int(eng.frame_number_) >= at) {
            done = true;
            JeepState& J = *eng.jeep_;
            const glm::mat4& B = J.st.body;
            const glm::vec3 f = glm::normalize(-glm::vec3(B[2].x, 0.0f, B[2].z)), r = glm::normalize(glm::vec3(B[0].x, 0.0f, B[0].z));
            float hx, z0, z1; J.body_box(hx, z0, z1);
            const glm::vec3 o(B[3]);
            const float v = kmh / 3.6f, gap = 1.2f + 0.10f * v;      // (room to be at speed and settled on its springs: a tenth of a second)
            glm::vec3 to = f, c, half;
            if (way == 1) { to = f; c = o + f * (-z0 + gap + 0.2f) - r * 0.5f; half = { 0.2f, 1.6f, 0.2f }; }
            else if (way == 2) { to = -r; c = o - r * (hx + gap + 0.2f) + f * (-J.hip.z); half = { 0.2f, 1.6f, 0.2f }; }
            else if (way == 3) { to = -f; c = o - f * (z1 + gap + 0.5f); half = { 0.5f, 1.6f, 0.5f }; }
            else { c = o + f * (-z0 + gap + 0.5f); half = { 0.5f, 1.6f, 0.5f }; }
            // (a wall across: a row of blocks along the car's right - boxes are world-aligned, the car is not)
            const int n = (way == 0 || way == 3) ? 9 : 1;
            for (int k = 0; k < n; ++k) {
                glm::vec3 b = c + r * (0.8f * float(k - n / 2));
                b.y = eng.sys<CarGroundSys>().car_ground(b.x, b.z) + 1.5f;
                eng.physics_->add_static_box(b, half);
            }
            const glm::vec3 com(B * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
            eng.physics_->vehicle_impulse(to * (J.tune.mass * v), com);
            X.blow_skip = 3;      // (the throw is no blow)
            log::infof("[car damage] test: %s thrown at %.0f km/h %s", J.dir.c_str(), double(kmh), way == 1 ? "into a post, left of its middle" : way == 2 ? "sideways into a post at its left door" : way == 3 ? "backwards into a wall" : "into a wall");
        }
    }
    if (static const char* tn = std::getenv("VIBE_TEST_CAR_NPC_HIT"); tn) {
        int at = 300; float kmh = 60.0f;
        std::sscanf(tn, "%d,%f", &at, &kmh);
        static int agent = -1;
        if (int(eng.frame_number_) == at) {
            float best = 1e9f;
            for (const NpcCar& nc : eng.npc_cars_) {
                if (nc.agent < 0 || !nc.car || !nc.car->posed) continue;
                const float d = glm::distance(glm::vec3(nc.car->st.body[3]), eng.player_.position);
                if (d < best) { best = d; agent = nc.agent; }
            }
            for (const NpcCar& nc : eng.npc_cars_) {
                if (nc.agent != agent || agent < 0) continue;
                const JeepState& J = *nc.car;
                const glm::mat4& B = J.st.body;
                float hx, z0, z1; J.body_box(hx, z0, z1);
                const float v = kmh / 3.6f;
                car_npc_impact(agent, glm::vec3(B * glm::vec4(-0.3f * hx, 0.6f, z0, 1.0f)), glm::normalize(glm::vec3(B * glm::vec4(-0.2f, 0.0f, -1.0f, 0.0f))), v, true);
                car_npc_impact(agent, glm::vec3(B * glm::vec4(-hx, 0.65f, 0.5f * (z0 + z1) + 0.9f, 1.0f)), glm::normalize(glm::vec3(B * glm::vec4(-1.0f, 0.0f, 0.0f, 0.0f))), 0.7f * v, true);
                log::infof("[car damage] test: NPC car %d (%s), %.0f m away, struck on its nose at %.0f km/h and on its left side", agent, J.dir.c_str(), double(best), double(kmh));
            }
        }
        if (int(eng.frame_number_) >= at && agent >= 0)
            for (const NpcCar& nc : eng.npc_cars_) {
                if (nc.agent != agent) continue;
                const glm::mat4& B = nc.car->st.body;
                const glm::vec3 eye(B * glm::vec4(-3.4f, 1.7f, -4.6f, 1.0f)), look(B * glm::vec4(0.0f, 0.6f, -0.6f, 1.0f));
                const glm::vec3 d = glm::normalize(look - eye);
                eng.player_.yaw = std::atan2(d.x, -d.z); eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
                eng.player_.position = eye - (eng.player_.eye_position() - eng.player_.position);
                eng.player_.velocity = glm::vec3(0.0f);
                eng.prev_player_position_ = eng.player_.position;
            }
    }
    if (static const char* tp = std::getenv("VIBE_TEST_CAR_PIECES"); tp && eng.jeep_ && eng.jeep_->posed) {      // VIBE_TEST_CAR_PIECES=<frame>:<piece>=<share>,...: at that frame the driven car's pieces (car_damage::Piece numbers) are left that share of their hit points - a picture of loose and torn pieces (round 3)
        int at = 300; std::sscanf(tp, "%d", &at);
        if (int(eng.frame_number_) == at) if (auto* C = X.car(*eng.jeep_, true)) {
            const char* s = std::strchr(tp, ':');
            while (s && *s) {
                int p = 0; float share = 1.0f;
                if (std::sscanf(s + 1, "%d=%f", &p, &share) == 2 && p > 0 && p < car_damage::kPieces) {
                    C->st.hp[p] = std::clamp(share, 0.01f, 1.0f) * car_damage::piece_hp(p);
                    log::infof("[car damage] test: %s's %s left %.0f %% of its hit points", eng.jeep_->dir.c_str(), car_damage::piece_name(p), double(share * 100.0f));
                }
                s = std::strchr(s + 1, ',');
            }
            ++C->st.gen; ++C->changes; C->placed_dirty = true;
        }
    }
    if (static const char* tb = std::getenv("VIBE_TEST_CAR_BLAST"); tb && eng.jeep_ && eng.jeep_->posed) {
        int at = 300; float m = 4.0f;
        std::sscanf(tb, "%d,%f", &at, &m);
        if (int(eng.frame_number_) == at) {
            const glm::mat4& B = eng.jeep_->st.body;
            glm::vec3 p(B * glm::vec4(-m, 0.3f, 0.0f, 1.0f));
            eng.sys<SmokeSys>().spawn_explosion(p, 1.0f, true);
            log::infof("[car damage] test: a blast %.1f m to the left of %s", double(m), eng.jeep_->dir.c_str());
        }
    }
    (void)X;
}

}  // namespace vibe
