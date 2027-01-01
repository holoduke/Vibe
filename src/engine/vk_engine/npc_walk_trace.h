#pragma once
// VIBE_DUMP_WALK=<file.csv>: HOW THE PEOPLE WALK (2026-12-26, "more natural walking and path following"). Every frame, each
// drawn person near who is on foot: where the body is, where it faces, how fast the simulation says it goes, and both feet
// and the hips as drawn. tools/perf/walk_report.py makes numbers of it: feet that slide, a heading that wobbles, a body that
// goes sideways, stops on the way, people who all tread the same line. Changes nothing that is shown.
#include <cstdio>
#include <cstdlib>

#include <glm/glm.hpp>

#include "anim/character_animator.h"
#include "npc/npc.h"

namespace vibe::npc_walk_trace {

inline std::FILE* file() {
    static std::FILE* f = [] {
        const char* p = std::getenv("VIBE_DUMP_WALK");
        std::FILE* o = p ? std::fopen(p, "w") : nullptr;
        if (o) std::fputs("t,id,x,y,z,yaw,speed,pose,lod,clip,lx,ly,lz,rx,ry,rz,hx,hy,hz,bank,bank_now,bank_ahead\n", o);
        return o;
    }();
    return f;
}

inline void body(uint32_t id, const npc::View& v, const anim::CharacterAnimationInput& in, const glm::mat4& model,
                 const anim::CharacterAnimator& an, double now) {
    std::FILE* f = file();
    if (!f || in.lod > 1 || in.seated || (v.pose != npc::Pose::Walk && v.pose != npc::Pose::Stand && v.pose != npc::Pose::Run)) return;
    const auto& rig = an.set().runtime->rig();
    const auto M = an.model();
    const int j[3] = { rig[anim::Role::LeftFoot], rig[anim::Role::RightFoot], rig[anim::Role::Hips] };
    glm::vec3 p[3];
    for (int k = 0; k < 3; ++k) { if (j[k] < 0 || size_t(j[k]) >= M.size()) return; p[k] = glm::vec3(model * M[size_t(j[k])][3]); }
    const auto& rt = *an.set().runtime;
    const char* clip = in.action_clip >= 0 && in.action_clip < rt.num_clips() ? rt.clip(in.action_clip).name.c_str() : "-";
    std::fprintf(f, "%.4f,%u,%.4f,%.3f,%.4f,%.4f,%.3f,%d,%d,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", now, id, double(v.pos.x), double(v.pos.y), double(v.pos.z), double(v.yaw), double(v.speed),
                 int(v.pose), int(in.lod), clip, double(p[0].x), double(p[0].y), double(p[0].z), double(p[1].x), double(p[1].y), double(p[1].z), double(p[2].x), double(p[2].y), double(p[2].z), double(an.debug().bank), double(an.debug().bank_now), double(an.debug().bank_ahead));
}

// VIBE_DUMP_BODIES=<file.csv>: every frame, where 17 joints are of everybody drawn near who is on foot, and of the player ("player"). Measured
// beside recordings of real people by tools/anim/real_gait.py (docs/animation/real_people.md). Changes nothing that is shown.
inline std::FILE* bodies() {
    static std::FILE* f = [] {
        const char* p = std::getenv("VIBE_DUMP_BODIES");
        std::FILE* o = p ? std::fopen(p, "w") : nullptr;
        if (o) std::fputs("t,id,clip,pose,lod,neck,head,lsh,rsh,lel,rel,lwr,rwr,lhip,rhip,lkn,rkn,lan,ran,lto,rto,hips (x y z each)\n", o);
        return o;
    }();
    return f;
}
inline void bones(const char* id, const char* clip, int pose, int lod, const glm::mat4& model, const anim::CharacterAnimator& an, double now) {
    std::FILE* f = bodies();
    if (!f || lod > 1) return;
    using R = anim::Role;
    const auto& rig = an.set().runtime->rig();
    const auto M = an.model();
    std::fprintf(f, "%.4f,%s,%s,%d,%d", now, id, clip, pose, lod);
    for (const R r : { R::Neck, R::Head, R::LeftArm, R::RightArm, R::LeftForeArm, R::RightForeArm, R::LeftHand, R::RightHand, R::LeftUpLeg, R::RightUpLeg, R::LeftLeg, R::RightLeg,
                       R::LeftFoot, R::RightFoot, R::LeftToe, R::RightToe, R::Hips }) {
        const int j = rig[r];
        const glm::vec3 p = j >= 0 && size_t(j) < M.size() ? glm::vec3(model * M[size_t(j)][3]) : glm::vec3(0.0f);
        std::fprintf(f, ",%.4f,%.4f,%.4f", double(p.x), double(p.y), double(p.z));
    }
    std::fputc('\n', f);
}
inline void person(uint32_t id, const npc::View& v, const anim::CharacterAnimationInput& in, const glm::mat4& model, const anim::CharacterAnimator& an, double now) {
    if (!bodies() || in.seated) return;
    const auto& rt = *an.set().runtime;
    char who[16]; std::snprintf(who, sizeof who, "%u", id);
    bones(who, in.action_clip >= 0 && in.action_clip < rt.num_clips() ? rt.clip(in.action_clip).name.c_str() : "-", int(v.pose), int(in.lod), model, an, now);
}

// ... and everybody else who walks within 150 m, twenty times a second: where and how, without the feet.
inline void others(const std::vector<npc::View>& views, glm::vec3 eye, double now) {
    static double next = 0.0;
    std::FILE* f = file();
    if (!f || now < next) return;
    next = now + 0.05;
    for (const npc::View& v : views) {
        if (v.kind != npc::Kind::Person || v.hidden || v.pose != npc::Pose::Walk || glm::distance(v.pos, eye) > 150.0f) continue;
        std::fprintf(f, "%.4f,%u,%.4f,%.3f,%.4f,%.4f,%.3f,%d,9,-,0,0,0,0,0,0,0,0,0,0,0,0\n", now, unsigned(v.id) + 1000000u, double(v.pos.x), double(v.pos.y), double(v.pos.z), double(v.yaw), double(v.speed), int(v.pose));
    }
}

}  // namespace vibe::npc_walk_trace
