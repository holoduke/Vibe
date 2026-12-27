// LIMBS SHOT OFF (2026-12-22; the rules: game/gore.h; docs/systems/characters.md "What a shot takes off"). The ragdoll's joint is
// taken away and the limb is a body of its own. It is drawn with the SAME skinned mesh as the person it came off - his sleeve, his
// skin, his wounds - under a copy of the pose in which all the rest is drawn together into the joint; the body's own pose has the
// limb drawn together there. What is left of either side at the joint is a short stub whose end people.glsl shows raw. No mesh is
// cut, nothing is loaded, and a body that lost nothing costs nothing.
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/state/people.h"
#include "engine/log.h"
#include "game/gore.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace vibe {
namespace {

// The bone each ragdoll part turns with (ragdoll.cpp kParts), and the next joint down the limb.
constexpr const char* kBone[gore::kParts] = { "Hips", "Spine", "Neck", "LeftArm", "RightArm", "LeftForeArm", "RightForeArm", "LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg" };
constexpr const char* kNext[gore::kParts] = { "", "", "", "LeftForeArm", "RightForeArm", "LeftHand", "RightHand", "LeftLeg", "RightLeg", "LeftFoot", "RightFoot" };
constexpr float kStub = 0.026f;         // what stands out past the joint (m)

glm::mat4 of_rows(const glm::vec4* r) { return glm::transpose(glm::mat4(r[0], r[1], r[2], glm::vec4(0.0f, 0.0f, 0.0f, 1.0f))); }
void to_rows(const glm::mat4& m, glm::vec4* r) { const glm::mat4 t = glm::transpose(m); r[0] = t[0]; r[1] = t[1]; r[2] = t[2]; }

// Everything pressed flat onto the plane through `at` across `axis`.
glm::mat4 flatten(glm::vec3 at, glm::vec3 axis, float radial, float axial) {
    glm::mat3 f = radial * glm::mat3(1.0f) + (axial - radial) * glm::outerProduct(axis, axis);
    glm::mat4 m(f);
    m[3] = glm::vec4(at - f * at, 1.0f);
    return m;
}
// (not quite a point: a normal still comes out of it)
glm::mat4 gather(glm::vec3 at, const glm::mat4& like) {
    glm::mat4 m(glm::mat3(like) * 1e-3f);
    m[3] = glm::vec4(at, 1.0f);
    return m;
}

} // namespace

void InjurySys::gore_cut(Corpse& c, int part, glm::vec3 dir, bool thrown) {
    if (!eng.physics_ || !c.rag || !gore::limb(part)) return;
    c.av.loss.off = uint16_t(c.av.loss.off | 1u << part);
    for (const auto& p : c.av.pieces) if (p.part == part) return;
    MpAvatar::GorePiece piece;
    piece.part = part;
    piece.radius = gore::kStump[size_t(part)] * eng.body_scale_;
    eng.physics_->ragdoll_cut(c.rag, size_t(part));
    c.av.settle = 0.0f;
    if (!thrown) { piece.age = 60.0f; c.av.pieces.push_back(std::move(piece)); return; }
    c.av.pieces.push_back(std::move(piece));

    auto fr = [&](float a, float b) { return frand_range(eng.spawn_rng_state_, a, b); };
    glm::vec3 p = c.p0[part]; glm::quat q = c.q0[part];
    eng.physics_->ragdoll_part(c.rag, size_t(part), p, q);
    const glm::vec3 half = (q * glm::inverse(c.q0[part])) * c.half0[part];
    const glm::vec3 joint = p - half, along = glm::normalize(half + glm::vec3(0.0f, 1e-6f, 0.0f));
    const glm::vec3 d = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    // It goes the way of the bullet, out from the body and up, turning end over end (the world pulls at 25 m/s2: gravity()); a leg is heavier than an arm.
    const bool leg = part >= 7;
    const glm::vec3 fling = d * fr(3.0f, 5.5f) + along * fr(1.0f, 2.2f) + glm::vec3(fr(-0.6f, 0.6f), leg ? fr(4.0f, 6.0f) : fr(5.0f, 8.0f), fr(-0.6f, 0.6f));
    for (int k = part; k < kCorpseParts; ++k)
        if (c.av.loss.piece(k) == part)
            eng.physics_->ragdoll_set_velocity(c.rag, size_t(k), eng.physics_->ragdoll_part_velocity(c.rag, size_t(k)) + fling);
    const glm::vec3 across = glm::cross(along, glm::normalize(d + glm::vec3(fr(-0.7f, 0.7f), fr(-0.7f, 0.7f), fr(-0.7f, 0.7f))));
    eng.physics_->ragdoll_impulse(c.rag, size_t(part), across * (c.mass[part] * fr(2.0f, 4.5f)), p + half);

    const int parent = gore::kParent[size_t(part)];
    glm::vec3 pp = c.p0[parent]; glm::quat pq = c.q0[parent];
    eng.physics_->ragdoll_part(c.rag, size_t(parent), pp, pq);
    const int slot = int(&c - eng.corpses_.data());
    blood_wound(slot, parent, glm::inverse(pq) * (joint - pp), leg ? 4.0f : 3.0f, glm::inverse(pq) * along);
    blood_wound(slot, part, glm::inverse(q) * (joint - p), 1.6f, glm::inverse(q) * -along);
    bodyhit::Site site{ leg ? bodyhit::Zone::LeftThigh : bodyhit::Zone::LeftArm, true };
    spawn_blood(joint, glm::normalize(d + along * 0.5f), true, site, true);
    log::infof("[gore] body %d lost its %s, thrown at %.1f m/s", slot, kBone[part], double(glm::length(fling)));
}

void InjurySys::gore_tick(Corpse& c, float dt) {
    // THE LAST TWITCHES: for a few seconds after somebody shot has fallen, a limb jerks now and then, weaker and rarer. Not with the
    // head gone, not in a car, not somebody who will be helped up.
    if (eng.physics_ && dt > 0.0f && c.blow == 0 && c.fallen < 0 && c.fate != 1 && !c.car_pin && !c.av.head_broken() && c.age > 1.1f && c.age < 6.0f) {
        const float ebb = 1.0f - (c.age - 1.1f) / 4.9f;
        if (frand_range(eng.spawn_rng_state_, 0.0f, 1.0f) < dt * (0.6f + 2.6f * ebb)) {
            const int k = 5 + int(frand_range(eng.spawn_rng_state_, 0.0f, 5.99f));          // (forearms, thighs, shins)
            glm::vec3 p; glm::quat q;
            if (c.av.loss.attached(k) && eng.physics_->ragdoll_part(c.rag, size_t(k), p, q)) {
                const glm::vec3 half = (q * glm::inverse(c.q0[k])) * c.half0[k], j(frand_range(eng.spawn_rng_state_, -1.0f, 1.0f), frand_range(eng.spawn_rng_state_, 0.3f, 1.2f), frand_range(eng.spawn_rng_state_, -1.0f, 1.0f));
                eng.physics_->ragdoll_impulse(c.rag, size_t(k), j * (c.mass[k] * frand_range(eng.spawn_rng_state_, 0.5f, 1.5f) * (0.4f + 0.6f * ebb)), p + half);
            }
        }
    }
    for (auto& p : c.av.pieces) {
        p.palette_prev = p.palette;
        p.palette = -1;
        p.age += dt;
        // (it meets the body it came off once it has got clear of it)
        if (p.solid || p.age < 0.3f || !eng.physics_) continue;
        p.solid = true;
        uint32_t own = 0;
        for (int k = 0; k < kCorpseParts; ++k) if (c.av.loss.piece(k) == p.part) own |= 1u << k;
        for (int k = 0; k < kCorpseParts; ++k) if (own >> k & 1u) eng.physics_->ragdoll_part_solid(c.rag, size_t(k), ~own);
    }
}

// VIBE_GORE_CAM=<m>[,<piece 0|1>[,<deg>[,<up>]]]: the eye looks at the end of the last limb that came off - 0 on the body, 1 on the limb
// itself, 2 at the body's chest, 3 at its head - from that far, <deg> round the way it points, <up> metres above (captures).
void InjurySys::gore_cam(glm::vec3& eye_out, glm::mat4& view) const {
    static const char* spec = std::getenv("VIBE_GORE_CAM");
    if (!spec) return;
    float dist = 0.5f, deg = 0.0f, up = 0.2f; int which = 0;
    std::sscanf(spec, "%f,%d,%f,%f", &dist, &which, &deg, &up);
    const Corpse* c = nullptr;
    for (const Corpse& o : eng.corpses_) if (o.rag && (which >= 2 || !o.av.pieces.empty()) && (!c || o.age < c->age)) c = &o;
    if (!c) return;
    glm::vec3 at = c->pelvis_last, n(0.0f, 1.0f, 0.0f);
    if (which >= 2) { glm::quat q; if (eng.physics_) eng.physics_->ragdoll_part(c->rag, size_t(which - 1), at, q); }
    else {
        const auto& p = c->av.pieces.back();
        at = glm::vec3(c->av.model * glm::vec4(which ? p.at : p.body_at, 1.0f));
        n = glm::mat3(c->av.model) * (which ? p.axis : p.body_axis);
    }
    n.y = 0.0f;
    n = glm::length(n) > 0.05f ? glm::normalize(n) : glm::vec3(0.0f, 0.0f, 1.0f);
    const float a = glm::radians(deg);
    const glm::vec3 eye = at + glm::vec3(n.x * std::cos(a) - n.z * std::sin(a), 0.0f, n.x * std::sin(a) + n.z * std::cos(a)) * dist + glm::vec3(0.0f, up, 0.0f);
    eye_out = eye;
    view = glm::lookAt(eye, at, glm::vec3(0.0f, 1.0f, 0.0f));
}

void InjurySys::gore_push_asleep(Corpse& c) {
    for (auto& p : c.av.pieces) {
        p.palette = eng.sys<BodySys>().body_push_rows(p.rows);
        if (p.palette_prev < 0) p.palette_prev = p.palette;
    }
}

// After the pose of the whole body has been made (body_push_pose, c.av.pose_rows): each piece's own copy.
void InjurySys::gore_rows(Corpse& c, const std::vector<int>& part_of) {
    auto& av = c.av;
    if (av.pieces.empty() || av.pose_rows.empty()) return;
    const size_t nb = std::min(part_of.size(), av.pose_rows.size() / 3), nr = av.pose_rows.size() / 3;
    const std::vector<glm::vec3>* g = av.build > 0 && av.build < kPeopleBuilds && eng.people_ && eng.people_->build_joints[av.build].size() >= nb ? &eng.people_->build_joints[av.build] : nullptr;
    auto rest = [&](int b) { return g ? (*g)[size_t(b)] : eng.body_bones_[size_t(b)].head; };
    // which bone each row turns with: a MetaHuman's twist joints and the like are extra rows after the bones
    thread_local std::vector<int> bone_of;
    bone_of.assign(nr, -1);
    for (size_t i = 0; i < nb; ++i) bone_of[i] = int(i);
    if (const int mh = eng.people_ ? mh_of_build(av.build) : -1; mh >= 0 && eng.people_->mh_ok[mh])
        for (const mhp::Extra& e : eng.people_->mh_rig[mh].extras)
            if (size_t(e.row) < nr && size_t(e.a) < nb) bone_of[size_t(e.row)] = e.a;
    auto part = [&](size_t row) { const int b = bone_of[row]; return b < 0 ? -1 : part_of[size_t(b)]; };
    const std::vector<glm::vec4> whole = av.pose_rows;

    auto cut_children = [&](int owner, std::vector<glm::vec4>& rows) {
        for (auto& p : av.pieces) {
            if (av.loss.piece(gore::kParent[size_t(p.part)]) != owner) continue;
            const int b = eng.sys<BodySys>().body_bone(kBone[p.part]), n = eng.sys<BodySys>().body_bone(kNext[p.part]);
            if (b < 0 || n < 0 || size_t(std::max(b, n)) >= nb || eng.body_bones_[size_t(b)].parent < 0) continue;
            const glm::mat4 M = of_rows(&whole[size_t(eng.body_bones_[size_t(b)].parent) * 3]);
            const glm::vec3 reach = glm::mat3(M) * (rest(n) - rest(b));
            const float len = std::max(glm::length(reach), 0.05f);
            p.body_at = glm::vec3(M * glm::vec4(rest(b), 1.0f));
            p.body_axis = reach / len;
            const glm::mat4 stub = flatten(p.body_at, p.body_axis, 0.9f, kStub / len) * M, tip = gather(p.body_at + p.body_axis * (0.6f * kStub), M);
            for (size_t r = 0; r < nr; ++r) {
                int k = part(r);
                while (k > p.part) k = gore::kParent[size_t(k)];
                if (k == p.part) to_rows(bone_of[r] == b ? stub : tip, &rows[r * 3]);
            }
        }
    };
    cut_children(0, av.pose_rows);
    if (av.palette >= 0) std::memcpy(eng.body_palette_map_ + av.palette, av.pose_rows.data(), std::min<size_t>(av.pose_rows.size(), kSkinBones * 3) * sizeof(glm::vec4));
    for (auto& p : av.pieces) {
        const int b = eng.sys<BodySys>().body_bone(kBone[p.part]), n = eng.sys<BodySys>().body_bone(kNext[p.part]);
        if (b < 0 || n < 0 || size_t(std::max(b, n)) >= nb) continue;
        const int up = eng.body_bones_[size_t(b)].parent;
        const glm::mat4 M = of_rows(&whole[size_t(b) * 3]);
        p.at = glm::vec3(M * glm::vec4(rest(b), 1.0f));
        p.axis = -glm::normalize(glm::mat3(M) * (rest(n) - rest(b)));
        p.rows = whole;
        cut_children(p.part, p.rows);
        // (a knee's or an elbow's other side is as thick as the limb; a shoulder's or a hip's is the trunk)
        const bool trunk = gore::kParent[size_t(p.part)] < gore::kFirstLimb;
        const glm::mat4 stub = flatten(p.at, p.axis, trunk ? 0.25f : 0.9f, kStub / 0.3f) * M, tip = gather(p.at + p.axis * (0.6f * kStub), M);
        for (size_t r = 0; r < nr; ++r) {
            const int k = part(r);
            if (k >= 0 && av.loss.piece(k) == p.part) continue;
            bool below = false;                                    // (drawn together at its own cut already)
            for (int j = k; j >= gore::kFirstLimb; j = gore::kParent[size_t(j)]) below |= j == p.part;
            if (!below) to_rows(bone_of[r] >= 0 && bone_of[r] == up ? stub : tip, &p.rows[r * 3]);
        }
        p.palette = eng.sys<BodySys>().body_push_rows(p.rows);
        if (p.palette_prev < 0) p.palette_prev = p.palette;
    }
}

// The raw ends that belong to what is being drawn (av.piece_drawn), written over the last of its wound slots: the joint and
// how long ago; the way out of the flesh and, in w, 10 + ten times the radius (people.glsl people_stump). A wound on a bone that
// is not on this piece is taken out: its place has been drawn together into a joint.
void InjurySys::gore_stumps(const MpAvatar& av, glm::vec4* w, int slots) const {
    const bool neck = av.head_damage.gone() && !av.piece_drawn;
    if (av.pieces.empty() && !neck) return;
    for (int s = 0; s < slots; ++s) {
        int b = av.wounds[size_t(s)].bone, k = -1;
        for (; b >= 0 && k < 0; b = eng.body_bones_[size_t(b)].parent)
            for (int i = 0; i < gore::kParts; ++i) if (eng.body_bones_[size_t(b)].name == kBone[i]) k = i;
        if (k >= 0 && av.loss.piece(k) != av.piece_drawn) w[s * 2].w = -1.0f;
    }
    int s = slots - 1;
    if (neck) {
        const double now_s = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();      // (avatar_wound's clock)
        const auto& any = av.wounds[0];
        w[s * 2] = glm::vec4(av.neck_at, any.bone >= 0 ? float(std::max(now_s - any.born, 0.0)) : 3.0f);
        w[s * 2 + 1] = glm::vec4(av.neck_up, 10.0f + 10.0f * 0.0605f);
        --s;
    }
    for (const auto& p : av.pieces) {
        const bool own = p.part == av.piece_drawn;
        if (s < 0 || (!own && av.loss.piece(gore::kParent[size_t(p.part)]) != av.piece_drawn)) continue;
        w[s * 2] = glm::vec4(own ? p.at : p.body_at, p.age);
        w[s * 2 + 1] = glm::vec4(own ? p.axis : p.body_axis, 10.0f + 10.0f * p.radius);
        --s;
    }
}

} // namespace vibe
