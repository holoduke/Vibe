// HOW PEOPLE STAND, in the game (docs/animation/standing.md). The postures are a table (assets/character/stances.txt), worked out on each body by
// anim/stance.h and played by anim/stance_layer.cpp; who stands how is npc/stand_pick.h. Here: the table read, and every outfit of
// the cast measured once - how far its cloth stands from the body all round, which is where a hand on a hip lies, and whether it
// has trousers at all.
#include "engine/vk_engine/systems/face_mix.h"
#include "engine/vk_engine/systems/stances.h"

#include "anim/character_animator.h"
#include "engine/log.h"
#include "engine/seg_pack.h"
#include "engine/sway.h"
#include "engine/vk_engine/state/limb_guard.h"
#include "npc/armed.h"
#include "npc/stand_pick.h"

#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {
constexpr int kFits = mhp::kMaxOutfits + 1;

struct Job { std::string file, head; int mh = 0, fit = 0, hips = 0; std::vector<glm::vec3> rest; std::vector<uint8_t> to; };      // (to: a row of the file's bones -> the body's joint)

// The body file's vertices, strongest bones and triangles (docs/systems/characters.md, .qchar).
bool read(const Job& j, const std::string& file, float scale, std::vector<glm::vec3>& pos, std::vector<uint8_t>& bone, std::vector<uint32_t>& index, std::vector<uint8_t>& part) {
    std::vector<uint8_t> b;
    if (!segpack::read_file_or_packed("assets/people_mh/" + file, b) || b.size() < 16 || std::memcmp(b.data(), "QCH1", 4) != 0) return false;
    uint32_t nb = 0, nv = 0, ni = 0; std::memcpy(&nb, b.data() + 4, 4); std::memcpy(&nv, b.data() + 8, 4); std::memcpy(&ni, b.data() + 12, 4);
    const size_t at = 16 + size_t(nb) * 60, io = at + size_t(nv) * 40; const bool wide = b.size() >= io + size_t(ni) * 4;
    if (b.size() < io + size_t(ni) * 2) return false;
    pos.resize(nv); bone.resize(nv); index.resize(ni); part.resize(nv);
    for (uint32_t i = 0; i < nv; ++i) {
        const uint8_t* v = b.data() + at + size_t(i) * 40; float p[3]; std::memcpy(p, v, 12); pos[i] = glm::vec3(p[0], p[1], p[2]) * scale;
        int k = 0; for (int q = 1; q < 4; ++q) if (v[36 + q] > v[36 + k]) k = q;
        bone[i] = j.to[v[32 + k]];
        float u; std::memcpy(&u, v + 24, 4); part[i] = uint8_t(std::clamp(int(u * 0.25f), 16, 255) - 16);      // (mh_people.h Cover: which of them are garments)
        // (a shirt's hem hangs on joints of its own - engine/sway.h: it goes with the pelvis, and a hand lies on it, not under it)
        if (v[32 + k] >= sway::kFirstRow && mhp::is_garment_part(part[i])) bone[i] = uint8_t(j.hips);
    }
    for (uint32_t i = 0; i < ni; ++i) if (wide) std::memcpy(&index[i], b.data() + io + size_t(i) * 4, 4); else { uint16_t x; std::memcpy(&x, b.data() + io + size_t(i) * 2, 2); index[i] = x; }
    return true;
}

// THE TOPS OF THE SHOULDERS: a head's own skin reaches over them. Its highest places there, a centimetre further out each.
struct Ridge {
    static constexpr int kN = 10; static constexpr float kFrom = 0.07f, kStep = 0.01f;
    glm::vec3 at[kN][2]{}; bool ok = false;
    void of(const std::vector<glm::vec3>& pos, const std::vector<uint8_t>& part, float scale) {
        for (auto& q : at) q[0] = q[1] = glm::vec3(0.0f, -9.0f, 0.0f);
        for (size_t i = 0; i < pos.size(); ++i) {
            const glm::vec3 p = pos[i] / scale; const int k = int((std::abs(p.x) - kFrom) / kStep + 0.5f);
            if (part[i] == 0 && p.y < 1.62f && std::abs(p.x) > kFrom - 0.5f * kStep && k < kN && p.y > at[k][p.x > 0.0f].y) at[k][p.x > 0.0f] = p;
        }
        // THE NAPE (2027-01-02): the same skin goes on down the back, under the collar - a hand of it came through a shirt. In strips beside the spine: how far back it is.
        for (auto& s : back) for (float& z : s) z = -9.0f;
        for (size_t i = 0; i < pos.size(); ++i) {
            const glm::vec3 p = pos[i] / scale; const int s = strip(p.x), r = int((p.y - kLow) / kStep);
            if (part[i] == 0 && p.z > 0.0f && s >= 0 && p.y >= kLow && r < kRows) back[s][r] = std::max(back[s][r], p.z);
        }
        ok = true;
    }
    static constexpr int kStrips = 5, kRows = 20; static constexpr float kLow = 1.44f, kStrip = 0.025f;
    float back[kStrips][kRows]{};
    static int strip(float x) { const int s = int(std::floor(x / kStrip + 0.5f)) + kStrips / 2; return s >= 0 && s < kStrips ? s : -1; }
    // Up to where there is cloth over the nape (0: none): the lowest of the strips' collars, a centimetre under its edge.
    float nape(const std::vector<glm::vec3>& pos, const std::vector<uint8_t>& part, const std::vector<uint32_t>& index, float scale) const {
        float top[kStrips]{};
        for (size_t i = 0; i + 2 < index.size(); i += 3) {
            if (!mhp::is_garment_part(part[index[i]])) continue;
            const glm::vec3 a = pos[index[i]] / scale, b = pos[index[i + 1]] / scale, c = pos[index[i + 2]] / scale;
            if (std::max(a.y, std::max(b.y, c.y)) < kLow || std::max(a.z, std::max(b.z, c.z)) < 0.0f) continue;
            for (int u = 0; u <= 6; ++u) for (int v = 0; u + v <= 6; ++v) {
                const glm::vec3 p = (float(u) * a + float(v) * b + float(6 - u - v) * c) / 6.0f; const int s = strip(p.x), r = int((p.y - kLow) / kStep);
                if (s < 0 || p.y < kLow || r >= kRows) continue;
                float z = -9.0f;
                for (int d = 0; d < 4 && z < 0.0f; ++d) for (const int q : { r - d, r + d }) if (q >= 0 && q < kRows) z = std::max(z, back[s][q]);
                if (z > 0.0f && p.z > z - 0.006f && p.z < z + 0.05f) top[s] = std::max(top[s], p.y);
            }
        }
        const float low = *std::min_element(top, top + kStrips);
        return low > kLow ? low - 0.01f : 0.0f;
    }
    // From where on there is cloth over all of it (0: not on both, or it ends before the arm).
    float covered(const std::vector<glm::vec3>& pos, const std::vector<uint8_t>& part, const std::vector<uint32_t>& index, float scale) const {
        bool over[kN][2]{};
        for (size_t i = 0; i + 2 < index.size(); i += 3) {      // (the triangles: this far level has few corners on a shoulder)
            if (!mhp::is_garment_part(part[index[i]])) continue;
            const glm::vec3 a = pos[index[i]] / scale, b = pos[index[i + 1]] / scale, c = pos[index[i + 2]] / scale;
            if (std::max(a.y, std::max(b.y, c.y)) < 1.45f) continue;
            for (const glm::vec3& p : { a, b, c, 0.5f * (a + b), 0.5f * (b + c), 0.5f * (c + a), (a + b + c) / 3.0f })
                for (int k = 0; k < kN; ++k) if (glm::distance(p, at[k][p.x > 0.0f]) < 0.03f) over[k][p.x > 0.0f] = true;
        }
        int first = kN;
        while (first > 0 && (over[first - 1][0] || at[first - 1][0].y < 0.0f) && (over[first - 1][1] || at[first - 1][1].y < 0.0f)) --first;
        return first <= 5 ? kFrom + kStep * float(first) : 0.0f;
    }
};
}  // namespace

VulkanEngine::Sys<StancesSysTag>::~Sys() { shutdown(); }

void StancesSys::shutdown() { stop_ = true; if (measuring_.valid()) measuring_.wait(); measuring_ = {}; worn_.reset(); heads_.reset(); stop_ = false; }

void StancesSys::init() {
    shutdown();
    static const bool kOld = std::getenv("VIBE_OLD_STANCES") != nullptr;      // VIBE_OLD_STANCES=1: people stand as the standing clips have them (as before 2027-01-01, to compare)
    table_ = {}; postures_ = 0;
    if (kOld || !eng.people_ || eng.body_bones_.empty() || !eng.anim_set_.runtime) return;
    std::vector<uint8_t> text; std::string why;
    if (!segpack::read_file_or_packed("assets/character/stances.txt", text) || !anim::stance::parse(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), table_, &why)) {
        log::warnf("[stances] assets/character/stances.txt: %s - people stand as the clips have them", why.empty() ? "missing" : why.c_str()); table_ = {}; return;
    }
    postures_ = npc::standlife::with_talk(table_); visits_ = npc::standlife::with_visits(table_, postures_);
    worn_ = std::make_unique<Worn[]>(size_t(kMhIds) * size_t(kFits)); heads_ = std::make_unique<Head[]>(size_t(kMhIds));
    std::vector<Job> jobs; const size_t nb = eng.body_bones_.size();
    for (int m = 0; m < kMhIds; ++m) {
        const auto& joints = eng.people_->build_joints[kBuildMh + m]; if (eng.people_->mh_name[m].empty() || joints.size() < nb) continue;
        Job j; j.mh = m; j.hips = std::max(eng.anim_set_.runtime->rig()[anim::Role::Hips], 0); j.rest.assign(joints.begin(), joints.begin() + ptrdiff_t(nb)); j.to.assign(256, 255);
        for (size_t i = 0; i < nb && i < 255; ++i) j.to[i] = uint8_t(i);
        for (const mhp::Extra& e : eng.people_->mh_rig[m].extras) if (e.row >= 0 && e.row < 255) j.to[size_t(e.row)] = uint8_t(std::max(e.kind == mhp::Kind::Slerp && e.t > 0.5f ? e.b : e.a, 0));
        const auto& more = eng.people_->mh_rig[m].outfits.more;
        for (int f = 0; f <= int(more.size()) && f < kFits; ++f) { if (f && more[size_t(f) - 1].weight <= 0.0f) continue; j.fit = f; j.head = f ? std::string() : "mh_" + eng.people_->mh_name[m] + "_head_lod1.qchar"; j.file = "mh_" + eng.people_->mh_name[m] + "_body" + (f ? "_" + more[size_t(f) - 1].name : std::string()) + "_lod1.qchar"; jobs.push_back(j); }
    }
    log::infof("[stances] %zu postures, %zu outfits to measure", postures_, jobs.size());
    const anim::Rig rig = eng.anim_set_.runtime->rig(); const float scale = eng.body_scale_; Worn* out = worn_.get(); Head* heads = heads_.get();
    measuring_ = std::async(std::launch::async, [this, jobs = std::move(jobs), rig, scale, out, heads] {
        std::vector<glm::vec3> pos; std::vector<uint8_t> bone, part; std::vector<uint32_t> index; Ridge ridge;
        for (const Job& j : jobs) {
            if (stop_) return;
            if (!j.head.empty()) ridge.ok = false;
            if (!j.head.empty() && read(j, j.head, scale, pos, bone, index, part)) { ridge.of(pos, part, scale); anim::stance::measure_head(pos, bone, j.rest, rig, heads[j.mh].skull); heads[j.mh].ready = heads[j.mh].skull.ok; }
            if (!read(j, j.file, scale, pos, bone, index, part)) continue;
            Worn& w = out[size_t(j.mh) * size_t(kFits) + size_t(j.fit)]; anim::stance::measure(pos, bone, index, j.rest, rig, w.hull);
            // (a skirt or a dress: cloth from one leg to the other, a hand and more under the crotch)
            const int a = rig[anim::Role::LeftUpLeg], b = rig[anim::Role::RightUpLeg], k = rig[anim::Role::LeftLeg]; int across = 0;
            if (a >= 0 && b >= 0 && k >= 0) {
                const float mid = 0.5f * (j.rest[size_t(a)].x + j.rest[size_t(b)].x), leg = j.rest[size_t(a)].y - j.rest[size_t(k)].y, top = j.rest[size_t(a)].y - 0.45f * leg, low = j.rest[size_t(k)].y;
                for (size_t i = 0; i + 2 < index.size(); i += 3) {
                    const glm::vec3 &p = pos[index[i]], &q = pos[index[i + 1]], &r = pos[index[i + 2]];
                    const float lo = std::min(p.x, std::min(q.x, r.x)) - mid, hi = std::max(p.x, std::max(q.x, r.x)) - mid, y = (p.y + q.y + r.y) / 3.0f;
                    across += lo < -0.004f && hi > 0.004f && y < top && y > low;
                }
            }
            static const bool kLog = std::getenv("VIBE_LOG_SHOULDERS") != nullptr;      // VIBE_LOG_SHOULDERS=1: from where on every outfit covers the tops of the shoulders
            w.skirt = across >= 4; w.shoulder = ridge.ok ? ridge.covered(pos, part, index, scale) : 0.0f; w.nape = ridge.ok ? ridge.nape(pos, part, index, scale) : 0.0f; if (kLog) log::infof("[shoulders] %s %.2f nape %.3f", j.file.c_str(), w.shoulder, w.nape); w.ready = true;
        }
    });
}

const StancesSys::Worn* StancesSys::worn(const PersonLook& look) const {
    if (!worn_ || look.mh < 0 || look.mh >= kMhIds || look.mh_fit < 0 || look.mh_fit >= kFits) return nullptr;
    const Worn& w = worn_[size_t(look.mh) * size_t(kFits) + size_t(look.mh_fit)];
    return w.ready ? &w : nullptr;
}

bool StancesSys::pockets(const PersonLook& look) const {
    if (look.ctx & (mhp::kCtxBeach | mhp::kCtxBar)) return false;
    const Worn* w = worn(look);
    return w && !w->skirt && !look.female;
}

bool StancesSys::free_arms(int row) const {
    if (row < 0 || size_t(row) >= table_.rows.size()) return true;
    return anim::stance::free_arm(table_.rows[size_t(row)].arm_on) && anim::stance::free_arm(table_.rows[size_t(row)].arm_off);
}

StancesSys::Stands StancesSys::stands(const npc::View& v, const PersonLook& look, double clock, bool listens, bool talks) {
    namespace sl = npc::standlife;
    Stands s; if (!ok()) return s;
    // (asked every frame, answered once: until he changes, or what he does)
    const uint32_t spell = sl::spell_at(uint32_t(v.id), clock); uint32_t key = (spell << 12) ^ (uint32_t(v.look) << 4) ^ (uint32_t(v.item & 15) << 20) ^ (uint32_t(v.style) << 25) ^ (listens ? 1u : 0u) ^ (talks ? 2u : 0u) ^ (worn(look) ? 4u : 0u);
    const bool tidy = ((v.look >> 4) & 7) <= 1 || npc::is_police(v.look);
    const sl::Visit visit = talks || (v.item & 15) ? sl::kNoVisit : sl::visit_at(uint32_t(v.id), clock, tidy, listens); key ^= uint32_t(visit) << 29;
    if (known_.size() <= size_t(v.id)) known_.resize(size_t(v.id) + 64);
    Known& had = known_[size_t(v.id)];
    static const char* kTest = std::getenv("VIBE_TEST_POSTURE");      // VIBE_TEST_POSTURE=<row>[,<frames>[,<by>]]: whoever stands about takes the postures of stances.txt from that row on (0 frames: keeps it)
    if (!kTest && had.ok && had.key == key && had.cast == v.cast) return had.s;
    sl::Ask a; a.who = uint32_t(v.id); a.clock = clock; a.listens = listens || talks; a.woman = look.female;
    a.tidy = tidy; a.kit = npc::dress_of(v.look) == npc::Dress::Soldier;
    const glm::vec3 hair(look.row[1]); const float grey = (hair.r + hair.g + hair.b) / 3.0f; a.old = look.mh >= 0 && grey > 0.16f && hair.r - hair.b < 0.35f * grey;
    a.pockets = pockets(look);
    if (const uint8_t item = v.item & 15) a.busy = item == uint8_t(npc::Item::Clipboard) || item == uint8_t(npc::Item::Tablet) ? 3 : 2;
    a.phone = !a.busy && !a.tidy && !a.listens && (v.style == 3 || sl::reads_phone(a.who, clock, a.old));
    // VIBE_TEST_POSTURE=<n>: everybody who stands about takes the postures one after another, from n plus his own number on, a new one
    // every 360 frames; <n>,0: and keeps it; <n>,0,0: everybody that one; <n>,<frames>,<by>: so many further each time (with VIBE_TEST_LINEUP: the whole table side by side)
    if (kTest) {
        int from = 0, each = 360, by = 1; std::sscanf(kTest, "%d,%d,%d", &from, &each, &by);
        const uint32_t n = uint32_t(from) + (by ? uint32_t(v.id) : 0u) + (each > 0 ? uint32_t((eng.frame_number_ + 20) / uint64_t(each)) * uint32_t(by) : 0u);
        const uint32_t all = uint32_t(table_.rows.size() - postures_), m = n % all; s.row = int(m < postures_ ? m : m + postures_);      // (after the postures: what idle hands do)
        s.phone = (table_.rows[size_t(s.row)].who & anim::stance::kPhone) != 0; s.left = s.phone || ((n / all) & 1u);
        return s;
    }
    const sl::Pick p = sl::pick(table_, postures_, a);
    if (p.row >= 0) {
        s.row = talks ? p.row + int(postures_) : p.row; s.left = p.left; s.phone = a.phone;
        if (visit != sl::kNoVisit && !a.phone) if (const int first = visits_.row[size_t(p.row)]; first >= 0) s.row = first + int(visit) - 1;
    }
    had = { true, key, v.cast, s };
    return s;
}

void StancesSys::ask(anim::CharacterAnimationInput& in, const Stands& s, const PersonLook& look, uint32_t who) const {
    if (s.row < 0 || size_t(s.row) >= table_.rows.size()) return;
    in.stance.row = &table_.rows[size_t(s.row)]; in.stance.left = s.left; in.stance.who = who; shapes(in, look);
}

void StancesSys::shapes(anim::CharacterAnimationInput& in, const PersonLook& look) const {
    if (eng.limb_guard_ && look.build >= 0 && look.build < kPeopleBuilds && eng.limb_guard_->body[look.build].ok) in.stance.flesh = &eng.limb_guard_->body[look.build];
    if (const Worn* w = worn(look)) in.stance.hull = &w->hull;
    if (const FaceMixSys::Flesh* own = eng.sys<FaceMixSys>().flesh(look)) {      // (a body of his own: engine/body_type.h)
        in.stance.flesh = &own->body;
        if (own->hull_fit.load(std::memory_order_acquire) == look.mh_fit) in.stance.hull = &own->hull;
    }
    if (heads_ && look.mh >= 0 && look.mh < kMhIds && heads_[size_t(look.mh)].ready) in.stance.skull = &heads_[size_t(look.mh)].skull;
}

}  // namespace vibe
