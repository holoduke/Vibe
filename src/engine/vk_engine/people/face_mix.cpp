// A FACE FROM MANY on the card (engine/face_mix.h; systems/face_mix.h): one buffer of fields, a place in it for each person drawn with a
// fine head. Who comes near gets a place - a free one, or that of who was not drawn for longest - and a worker writes his field there;
// until it is in, for a frame or two and from 17 m away, he has the cast's face. Nothing is done for who has his already.
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/stances.h"
#include "engine/vk_engine/state/limb_guard.h"
#include "engine/log.h"
#include "engine/seg_pack.h"
#include "engine/vk_initializers.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <span>

namespace vibe {
namespace {
const size_t kFaceTexels = facemix::kFaceBox.texels(), kHeadTexels = kFaceTexels + facemix::kHairBox.texels(), kBrick = kHeadTexels + bodytype::kBodyBox.texels();      // (a person's three fields, one after the other)

// How far the body's surface goes out at a place of it along n (model units: `scale` x the cast's files).
struct Out {
    const bodytype::Type& t; const bodytype::Joints& j; float scale;
    float operator()(glm::vec3 p, glm::vec3 n) const { return glm::dot(bodytype::pad(t, j, p / scale), n) * scale; }
};

// The limb guard's shapes and the free arm's trunk as thick as he is.
void thicken(const Out& out, anim::limb::Body& b, build_fit::Trunk& trunk) {
    const glm::vec3 X(1.0f, 0.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
    for (int i = 0; i < b.parts; ++i) {
        anim::limb::Shape& s = b.rest[i];
        if (i < 3) {      // (pelvis, belly, chest: slabs, h[0] + r wide and r deep)
            const float wide = s.h[0] + s.r, dx = 0.5f * (out(s.c + X * wide, X) + out(s.c - X * wide, -X)), front = out(s.c - Z * s.r, -Z), back = out(s.c + Z * s.r, Z), dr = 0.5f * (front + back);
            s.h[0] = std::max(s.h[0] + dx - dr, 0.0f); s.r = std::max(s.r + dr, 0.02f); s.c.z += 0.5f * (back - front);
            trunk.a[i] += dx; trunk.b[i] += dr; trunk.c[i].z += 0.5f * (back - front);
            continue;
        }
        if (b.group[i] == anim::limb::Group::Head) continue;
        const int k = s.h[0] > s.h[1] ? (s.h[0] > s.h[2] ? 0 : 2) : (s.h[1] > s.h[2] ? 1 : 2);      // (a capsule along its longest half)
        const glm::vec3 a = s.u[(k + 1) % 3], c = s.u[(k + 2) % 3];
        float more = 0.0f;
        for (float u : { -0.5f, 0.0f, 0.5f }) for (const glm::vec3& n : { a, -a, c, -c }) more += out(s.c + s.u[k] * (s.h[k] * u) + n * s.r, n) / 12.0f;
        s.r = std::max(s.r + more, 0.015f);
    }
}
void widen(const Out& out, anim::stance::Hull& h) {
    for (int y = 0; y < anim::stance::Hull::kHigh; ++y)
        for (int a = 0; a < anim::stance::Hull::kRound; ++a) {
            const float way = 6.2831853f * float(a) / float(anim::stance::Hull::kRound);
            const glm::vec3 n(std::cos(way), 0.0f, -std::sin(way));
            float& r = h.r[y][a];
            if (r > 0.01f) r = std::max(r + out(glm::vec3(h.x, h.y0 + float(y) * anim::stance::Hull::kStep, h.z) + n * r, n), 0.02f);
        }
}
std::atomic<const FaceMixSys*> g_live{ nullptr };
}

const FaceMixSys* face_mix_live() { return g_live.load(std::memory_order_acquire); }

void FaceMixSys::make() {
    if (!buf_) {
        VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bci.size = kBrick * 4 * kSlots + size_t(4) * kHairMaps * kHairWide * kHairHigh;
        bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        const uint32_t families[2] = { eng.graphics_queue_family_, eng.compute_queue_family_ };      // (the ray-traced copies are skinned on the compute queue: shaders/skin_rt.comp)
        if (eng.compute_queue_distinct_) { bci.sharingMode = VK_SHARING_MODE_CONCURRENT; bci.queueFamilyIndexCount = 2; bci.pQueueFamilyIndices = families; }
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &buf_, &alloc_, &info), "mixed faces");
        map_ = static_cast<uint32_t*>(info.pMappedData);
    }
}

void FaceMixSys::create() {
    make();
    const VkDescriptorBufferInfo bi{ buf_, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = eng.scene_desc_set_; w.dstBinding = kBinding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(eng.device_, 1, &w, 0, nullptr);
}

// Where the cast's beards and haircuts grow and where their skins have hair painted (tools/character/head_maps.py), after the fields.
void FaceMixSys::read_hair(const std::vector<std::string>& cast, const std::vector<int>& tiles) {
    struct Head { char magic[4]; uint32_t n, wide, high; float box[8]; } at{};
    struct Map { char name[24]; uint32_t kind; } m{};
    static_assert(sizeof(Map) == 28);
    const size_t each = size_t(kHairWide) * kHairHigh;
    std::vector<uint8_t> file;
    if (!map_ || !segpack::read_file_or_packed("assets/people_mh/heads.map", file) || file.size() < sizeof at) return;
    std::memcpy(&at, file.data(), sizeof at);
    if (std::memcmp(at.magic, "HDM1", 4) != 0 || at.n > 4u * kHairMaps || at.wide != uint32_t(kHairWide) || at.high != uint32_t(kHairHigh) || file.size() != sizeof at + at.n * (sizeof m + each)) {
        log::warn("[faces] assets/people_mh/heads.map: not a file of this game - no shade under beards and haircuts");
        return;
    }
    uint8_t* to = reinterpret_cast<uint8_t*>(map_ + kBrick * kSlots);
    std::memset(to, 0, size_t(4) * kHairMaps * each);
    for (uint32_t k = 0; k < at.n; ++k) {
        std::memcpy(&m, file.data() + sizeof at + k * sizeof m, sizeof m);
        if (m.kind > 3) continue;
        const auto put = [&](int slot) {
            std::memcpy(to + (size_t(m.kind) * kHairMaps + size_t(slot)) * each, file.data() + sizeof at + at.n * sizeof m + k * each, each);
            hair_map_[m.kind][size_t(slot)] = true;
        };
        if (std::strncmp(m.name, "-stubble", sizeof m.name) == 0) put(kStubble);
        for (size_t i = 0; i < cast.size(); ++i) {
            const int slot = m.kind >= 2 ? (i < tiles.size() ? tiles[i] : -1) : int(i);
            if (slot < 0 || slot >= kStubble || cast[i].empty() || cast[i].size() >= sizeof m.name || std::strncmp(cast[i].c_str(), m.name, sizeof m.name) != 0) continue;
            put(slot);
            for (const char* n : { "hero", "kelvin", "dominic", "orlando", "ruben", "victor", "theo" }) if (m.kind == 1 && cast[i] == n) crops_.push_back(slot);
        }
    }
    vmaFlushAllocation(eng.allocator_, alloc_, kBrick * kSlots * 4, size_t(4) * kHairMaps * each);
}

float FaceMixSys::grown(int tile, int beard, int cut, uint32_t person) const {
    const auto has = [&](int kind, int of) { return of >= 0 && of < kHairMaps && hair_map_[size_t(kind)][size_t(of)]; };
    if (!has(0, beard)) beard = has(3, tile) ? kStubble : -1;
    if (cut == kCut) cut = crops_.empty() ? -1 : crops_[((person ^ 0x3C6EF372u) * 0x9E3779B1u >> 16) % crops_.size()];
    return float((has(0, beard) ? 1 + beard : 0) + 64 * (has(1, cut) ? 1 + cut : 0)) / 8192.0f;
}

void FaceMixSys::init(const std::vector<std::string>& cast, const std::vector<int>& tiles) {
    static const bool kOff = std::getenv("VIBE_OLD_FACE_MIX") != nullptr;      // VIBE_OLD_FACE_MIX=1: everybody with the cast's own fifty heads, as before 2027-01-01 (to compare)
    if (kOff || read_ || reading_.busy()) return;
    jobs::run_long(reading_, [this, cast, tiles] {
        std::vector<uint8_t> file;
        facemix::Cast c;
        if (!segpack::read_file_or_packed("assets/people_mh/faces.mix", file) || !facemix::read(file, c)) {
            log::warn("[faces] assets/people_mh/faces.mix: not there or not a face file - everybody keeps the cast's own heads");
            return;
        }
        head_of_.clear();
        for (const std::string& n : cast) head_of_.push_back(n.empty() ? -1 : c.find(n));
        identity_of_.assign(c.heads.size(), -1);
        for (size_t i = 0; i < head_of_.size(); ++i) if (head_of_[i] >= 0) identity_of_[size_t(head_of_[i])] = int(i);
        read_hair(cast, tiles);
        cast_ = std::move(c);
        log::infof("[faces] %zu heads to mix faces from", cast_.heads.size());
        read_ = true;
        g_live.store(this, std::memory_order_release);
    });
}

bool FaceMixSys::recipe(int mh, uint32_t person, bool hat, facemix::Recipe& out) const {
    if (mh < 0 || size_t(mh) >= head_of_.size() || head_of_[size_t(mh)] < 0) return false;
    // (a look is asked for several times a person a frame, by several threads: each keeps the last few hundred)
    struct Known { uint64_t key = ~0ull; facemix::Recipe r; };
    thread_local std::vector<Known> known(512);
    const uint64_t key = uint64_t(mh + 1) << 33 | uint64_t(hat) << 32 | person;
    Known& k = known[size_t((key * 0x9E3779B97F4A7C15ull) >> 55)];
    if (k.key != key) { k.r = facemix::recipe(cast_, head_of_[size_t(mh)], person, hat); k.key = key; }
    out = k.r;
    return out.own >= 0;
}

uint32_t FaceMixSys::scalp(int mh, int level) const {
    if (!read_.load(std::memory_order_acquire) || mh < 0 || size_t(mh) >= head_of_.size() || head_of_[size_t(mh)] < 0) return ~0u;
    return cast_.heads[size_t(head_of_[size_t(mh)])].scalp[size_t(std::clamp(level, 0, 2))];
}

void FaceMixSys::destroy() {
    g_live = nullptr;
    jobs::wait(reading_);
    for (Slot& s : slots_) jobs::wait(s.job);
    if (buf_) vmaDestroyBuffer(eng.allocator_, buf_, alloc_);
    buf_ = VK_NULL_HANDLE; alloc_ = nullptr; map_ = nullptr;
    slot_of_.clear();
    for (Slot& s : slots_) { s.taken = false; s.in = false; }
}

bodytype::Joints FaceMixSys::joints_of(int mh) const {
    bodytype::Joints j{};
    const auto& g = eng.people_->build_joints[kBuildMh + mh];
    const std::pair<glm::vec3*, const char*> all[] = { { &j.hips, "Hips" }, { &j.chest, "Spine2" }, { &j.neck, "Neck" }, { &j.shoulder, "LeftArm" }, { &j.elbow, "LeftForeArm" }, { &j.wrist, "LeftHand" },
                                                       { &j.thigh, "LeftUpLeg" }, { &j.knee, "LeftLeg" }, { &j.ankle, "LeftFoot" } };
    for (const auto& [to, name] : all) {
        const int b = eng.sys<BodySys>().body_bone(name);
        if (b >= 0 && size_t(b) < g.size()) { *to = g[size_t(b)] / eng.body_scale_; to->x = std::abs(to->x); }
    }
    return j;
}

const FaceMixSys::Flesh* FaceMixSys::flesh(const PersonLook& look) const {
    if (!look.face || !look.shape.any()) return nullptr;
    const auto it = slot_of_.find(key_of(look));
    return it != slot_of_.end() && slots_[it->second].in.load(std::memory_order_acquire) && slots_[it->second].shaped && slots_[it->second].flesh.body.ok ? &slots_[it->second].flesh : nullptr;
}

glm::vec4 FaceMixSys::row(int mh, const PersonLook& look, int mesh_level) {
    glm::vec4 r = look.face ? mixed(mh, look, mesh_level) : glm::vec4(0.0f);
    static const bool kOld = std::getenv("VIBE_OLD_SHOULDERS") != nullptr;      // VIBE_OLD_SHOULDERS=1: the skin on top of the shoulders stays where it is under a shirt (to compare)
    if (!kOld && mh >= 0 && mh == look.mh) if (const StancesSys::Worn* w = eng.sys<StancesSys>().worn(look)) { r.z = w->shoulder; r.w = w->nape; }
    return r;
}

glm::vec4 FaceMixSys::mixed(int mh, const PersonLook& look, int mesh_level) {
    if (!map_ || !read_.load(std::memory_order_acquire) || mh < 0 || mh != look.mh || !look.face || size_t(mh) >= head_of_.size() || head_of_[size_t(mh)] < 0) return glm::vec4(0.0f);
    const uint64_t key = key_of(look);
    if (const auto it = slot_of_.find(key); it != slot_of_.end()) {
        Slot& s = slots_[it->second];
        s.used = eng.frame_number_;
        if (!s.in.load(std::memory_order_acquire)) return glm::vec4(0.0f);
        // (his clothes' hull, once the outfits are measured - people/stances.cpp - and when he has changed)
        if (s.shaped && s.flesh.hull_fit != look.mh_fit && !s.job.busy())
            if (const StancesSys::Worn* w = eng.sys<StancesSys>().worn(look)) {
                s.flesh.hull_fit = -1;
                jobs::run_long(s.job, [&s, w, t = look.shape, j = joints_of(mh), fit = look.mh_fit, scale = eng.body_scale_] {
                    s.flesh.hull = w->hull;
                    widen(Out{ t, j, scale }, s.flesh.hull);
                    s.flesh.hull_fit.store(fit, std::memory_order_release);
                });
            }
        const float first = float(size_t(it->second) * kBrick + 1);
        return glm::vec4(mesh_level < 2 || look.hair_of >= 0 ? first : 0.0f, s.shaped ? first + float(kHeadTexels) : 0.0f, 0.0f, 0.0f);
    }
    int to = -1;
    for (int i = 0; i < kSlots; ++i) {
        const Slot& s = slots_[i];
        if (!s.taken) { to = i; break; }
        if (s.used + 8 < eng.frame_number_ && !s.job.busy() && (to < 0 || s.used < slots_[to].used)) to = i;      // (no frame on the card still reads it)
    }
    if (to < 0) return glm::vec4(0.0f);
    Slot& s = slots_[to];
    if (s.taken) slot_of_.erase(s.key);
    s.taken = true; s.key = key; s.used = eng.frame_number_; s.in = false;
    s.shaped = look.shape.any();
    s.flesh.hull_fit = -1; s.flesh.body.ok = false;
    if (const int build = kBuildMh + mh; s.shaped && eng.limb_guard_ && eng.limb_guard_->body[build].ok) { s.flesh.body = eng.limb_guard_->body[build]; s.flesh.trunk = eng.limb_guard_->trunk[build]; }
    slot_of_[key] = to;
    jobs::run_long(s.job, [this, &s, to, own = head_of_[size_t(mh)], person = look.face, hat = look.hat, t = look.shape, j = joints_of(mh), scale = eng.body_scale_] {
        thread_local std::vector<uint32_t> field;
        field.resize(kBrick);
        const facemix::Recipe r = facemix::recipe(cast_, own, person, hat);
        facemix::bake(cast_, r, field, glm::clamp(t.fat, -1.0f, 1.5f));
        facemix::bake_hair(cast_, r.hair, own, std::span(field).subspan(kFaceTexels, kHeadTexels - kFaceTexels));
        bodytype::bake(t, j, std::span(field).subspan(kHeadTexels));
        if (s.flesh.body.ok) thicken(Out{ t, j, scale }, s.flesh.body, s.flesh.trunk);
        std::memcpy(map_ + size_t(to) * kBrick, field.data(), kBrick * 4);
        vmaFlushAllocation(eng.allocator_, alloc_, size_t(to) * kBrick * 4, kBrick * 4);
        s.in.store(true, std::memory_order_release);
    });
    return glm::vec4(0.0f);
}

} // namespace vibe
