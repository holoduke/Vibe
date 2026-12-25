// THE TENNIS PLAYERS OF WEST COURT (npc/sports.h, people/tennis_pose.h, assets/character/tennis_motion.qanim): where they run and
// where the strings meet the ball (npc/tennis_paths.inl) is written from the cooked clips here - VIBE_WRITE_TENNIS_PATHS=1, after
// every new cook, then build again - and held against them ever after. VIBE_TENNIS_REPORT=1 prints the numbers.
#include "anim/character_animator.h"
#include "engine/hold_probe.h"
#include "engine/mh_people.h"
#include "engine/vk_engine/people/tennis_pose.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace vibe;
namespace sp = vibe::npc::sports;
namespace pose = vibe::tennis_pose;

namespace {
const anim::AnimationSet* packed() {
    static anim::AnimationSet set;
    static const std::string dir = std::string(VIBE_SOURCE_DIR) + "/assets/character/";
    static const bool ok = set.load((dir + "soldier.qanim").c_str(), nullptr, (dir + "player_motion.qanim").c_str());
    return ok ? &set : nullptr;
}
// One body on the courts: posed at a moment, in the frame of the player's station.
struct Player {
    const anim::AnimationSet& set;
    std::vector<glm::vec3> rest;
    glm::vec3 scale{ 1.0f };
    pose::Sampler takes{};
    std::vector<glm::vec3> p = std::vector<glm::vec3>(rest.size());
    std::vector<glm::mat3> r = std::vector<glm::mat3>(rest.size());
    pose::Gear gear{};
    glm::vec3 base{};
    bool at(int style, float t, float end) {
        t = sp::phase(t);
        const auto& rt = *set.runtime;
        const auto way = sp::root(style, t, end);
        base = glm::vec3(end * way.x, 0.0f, way.y - sp::ready_depth(style, end));
        return pose::solve({ rt.skeleton(), rt.rig(), rest, p, r }, scale, takes.at(rt, style, t, end), style, sp::phase(t - float(style - sp::court) * 0.79f), end, gear);
    }
    glm::vec3 joint(anim::Role k) const { return base + p[size_t(set.runtime->rig()[k])] * scale; }
    // ... in the court's frame
    static glm::vec3 court(glm::vec3 q, int style, float end) { return { end * q.x, q.y, end * (q.z + sp::ready_depth(style, end)) }; }
    glm::vec3 strings(int style, int i, float end) const { return court(base + pose::strings(gear, pose::forehand(sp::strike(style, i))), style, end); }
};
Player soldier(const anim::AnimationSet& set) { return { set, set.runtime->skeleton().rest_pos }; }
constexpr float ends[2] = { 1.0f, -1.0f };
}  // namespace

TEST_CASE("the tennis courts' paths, contacts and the held ball are the cooked clips' own", "[tennismotion][sports]") {
    const auto* set = packed();
    REQUIRE(set);
    for (const auto& pair : pose::names) for (const char* n : pair) {
        INFO(n);
        REQUIRE(set->runtime->find_clip(n) >= 0);
        CHECK(std::abs(set->runtime->clip(set->runtime->find_clip(n)).duration - sp::loop) < 0.01f);
    }
    auto man = soldier(*set);
    if (std::getenv("VIBE_WRITE_TENNIS_PATHS")) {       // write src/npc/tennis_paths.inl from the cooked clips
        constexpr int N = 240, H = 71;
        FILE* f = std::fopen(VIBE_SOURCE_DIR "/src/npc/tennis_paths.inl", "wb");
        REQUIRE(f);
        std::fprintf(f, "// Written from the cooked clips (tests/anim/test_tennis_motion.cpp, VIBE_WRITE_TENNIS_PATHS=1): not by hand.\n// A player's way from his station: metres to his right, metres to the net, from the clip's start.\n"
                        "constexpr int kWayN=%d, kHeldN=%d;\nconstexpr float kWay[3][2][kWayN][2]={\n", N, H);
        for (int c = 0; c < 3; ++c) {
            std::fprintf(f, " {");
            for (int e = 0; e < 2; ++e) {
                std::fprintf(f, "{");
                for (int i = 0; i < N; ++i) {
                    const float t = sp::phase(sp::clip_from(sp::court + c, ends[e]) + sp::loop * float(i) / N);
                    const auto m = man.takes.at(*set->runtime, sp::court + c, t, ends[e]);
                    std::fprintf(f, "%s{%.3ff,%.3ff},", i % 10 == 0 ? "\n   " : "", double(m[0][3].x), double(-m[0][3].z));
                }
                std::fprintf(f, "},");
            }
            std::fprintf(f, "},\n");
        }
        std::fprintf(f, "};\n// Where the strings (the catching hand) meet the ball, in the court's frame.\nconstexpr glm::vec3 kHit[3][10]={\n");
        auto put = [&](glm::vec3 q) { std::fprintf(f, "glm::vec3(%.4ff,%.4ff,%.4ff),", double(q.x), double(q.y), double(q.z)); };
        for (int c = 0; c < 3; ++c) {
            const int style = sp::court + c;
            std::fprintf(f, " {");
            for (int i = 0; i < 10; ++i) {
                const float end = (i & 1) ? -1.0f : 1.0f;
                const auto kind = sp::strike(style, i).kind;
                if (i >= sp::count(style) || kind == sp::Shot::Wait) { put(glm::vec3(0.0f, 1.0f, -10.0f)); continue; }
                REQUIRE(man.at(style, float(i) * sp::interval(style), end));
                put(kind == sp::Shot::Catch ? Player::court(man.base + pose::cupped(man.gear), style, end) : man.strings(style, i, end));
            }
            std::fprintf(f, "},\n");
        }
        std::fprintf(f, "};\n// The ball in the server's free hand, from the catch to the toss.\nconstexpr glm::vec3 kHeld[kHeldN]={\n");
        for (int i = 0; i < H; ++i) {
            REQUIRE(man.at(sp::serve_court, 6.0f * sp::shot + (sp::release - 6.0f * sp::shot) * float(i) / float(H - 1), 1.0f));
            put(Player::court(man.base + pose::cupped(man.gear), sp::serve_court, 1.0f));
            if (i % 4 == 3) std::fprintf(f, "\n");
        }
        std::fprintf(f, "};\n");
        std::fclose(f);
        SUCCEED("written: build again");
        return;
    }
    for (int c = sp::court; c <= sp::net_court; ++c) for (float end : ends) for (float t = 0.0f; t < sp::loop; t += 0.037f) {
        const auto m = man.takes.at(*set->runtime, c, t, end);
        REQUIRE(m.size());
        const auto way = sp::root(c, t, end);
        INFO("style " << c << " end " << end << " t " << t);
        CHECK(glm::distance(glm::vec2(end * way.x, way.y - sp::ready_depth(c, end)), glm::vec2(m[0][3].x, m[0][3].z)) < 0.03f);
    }
}

namespace {
float bend(glm::vec3 a, glm::vec3 b, glm::vec3 c) {      // how far a hinge is from straight, degrees
    return glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0f, 1.0f)));
}
struct Worst { float v = 0.0f, t = 0.0f; int joint = 0; void see(float x, float when, int j = 0) { if (x > v) { v = x; t = when; joint = j; } } };
struct Numbers {
    Worst contact, held, joint_step, tip_step, wrist, neck, stretch;
    float slide = 0.0f, drift = 0.0f, planted = 0.0f, floor = 1.0f, ankles = 10.0f, seam = 0.0f, still = 0.0f, knee = 0.0f;
};
// Two times round the clock's seam, 120 to the second.
Numbers measure(Player& man, int style, float end) {
    Numbers out;
    const auto& rt = *man.set.runtime;
    const auto& rig = rt.rig();
    const auto& sk = rt.skeleton();
    std::vector<glm::vec3> before;
    glm::vec3 tip0{}, chest0{};
    std::vector<glm::vec3> shoe[2];      // (the ball of the foot: x, z, the shoe on the ground)
    constexpr float dt = 1.0f / 120.0f;
    float quiet = 0.0f;
    for (int k = -2; k <= 1440; ++k) {
        const float t = float(k) * dt;
        REQUIRE(man.at(style, t, end));
        std::vector<glm::vec3> now(man.p.size());
        for (size_t j = 0; j < now.size(); ++j) now[j] = man.base + man.p[j] * man.scale;
        const glm::vec3 tip = man.base + glm::vec3(man.gear.hand[1] * glm::vec4(0, pose::sweet + 0.166f, 0, 1));
        for (int j = 1; j < sk.size(); ++j) if (j != rig[anim::Role::Hips])
            out.stretch.see(glm::distance(man.p[size_t(j)], man.p[size_t(sk.parents[size_t(j)])] + man.r[size_t(sk.parents[size_t(j)])] * (man.rest[size_t(j)] - man.rest[size_t(sk.parents[size_t(j)])])), t);
        const glm::vec3 chest = man.joint(anim::Role::Spine2);
        for (int s = 0; s < 2; ++s) {
            const auto toe = man.joint(s ? anim::Role::RightToe : anim::Role::LeftToe), ankle = man.joint(s ? anim::Role::RightFoot : anim::Role::LeftFoot);
            const float ball = toe.y - man.rest[size_t(rig[s ? anim::Role::RightToe : anim::Role::LeftToe])].y * man.scale.y, heel = ankle.y - man.rest[size_t(rig[s ? anim::Role::RightFoot : anim::Role::LeftFoot])].y * man.scale.y;
            out.floor = std::min({ out.floor, ball, heel });
            shoe[s].push_back({ toe.x, toe.z, std::min(ball, heel) < 0.005f && ball < 0.035f ? 1.0f : 0.0f });
            const auto hip = man.joint(s ? anim::Role::RightUpLeg : anim::Role::LeftUpLeg), knee = man.joint(s ? anim::Role::RightLeg : anim::Role::LeftLeg);
            out.knee += bend(hip, knee, ankle) / (2.0f * 1443.0f);
        }
        const auto fore = man.joint(anim::Role::RightForeArm), hand = man.joint(anim::Role::RightHand);
        const size_t w = size_t(rig[anim::Role::RightHand]);
        out.wrist.see(bend(fore, hand, man.base + man.p[w + 4] * man.scale), t);
        const glm::mat3 turn = glm::transpose(man.r[size_t(rig[anim::Role::Spine2])]) * man.r[size_t(rig[anim::Role::Head])];
        out.neck.see(glm::degrees(std::acos(glm::clamp((turn[0][0] + turn[1][1] + turn[2][2] - 1.0f) * 0.5f, -1.0f, 1.0f))), t);
        out.ankles = std::min(out.ankles, glm::distance(man.joint(anim::Role::LeftFoot), man.joint(anim::Role::RightFoot)));
        if (!before.empty()) {
            float most = 0.0f;
            for (size_t j = 1; j < now.size(); ++j) { const float d = glm::distance(now[j], before[j]); most = std::max(most, d); out.joint_step.see(d, t, int(j)); }
            out.tip_step.see(glm::distance(tip, tip0), t);
            quiet = glm::distance(chest, chest0) / dt < 0.03f && most / dt < 0.06f ? quiet + dt : 0.0f;      // (nothing on him moves)
            out.still = std::max(out.still, quiet);
        }
        before = now; tip0 = tip; chest0 = chest;
        if (style == sp::serve_court && end > 0 && t >= 9.0f && t <= sp::release)
            out.held.see(glm::distance(sp::ball(style, t), Player::court(man.base + pose::cupped(man.gear), style, end)), t);
    }
    // the seams: the clip's own and the clock's, a thousandth of a second to either side
    for (float at : { sp::loop, sp::clip_from(style, end) + sp::loop }) {
        REQUIRE(man.at(style, at - 0.0005f, end));
        for (size_t j = 0; j < before.size(); ++j) before[j] = man.base + man.p[j] * man.scale;
        REQUIRE(man.at(style, at + 0.0005f, end));
        for (size_t j = 1; j < before.size(); ++j) out.seam = std::max(out.seam, glm::distance(before[j], man.base + man.p[j] * man.scale));
    }
    for (int i = end > 0 ? 0 : 1; i < sp::count(style); i += 2) if (sp::swings(sp::strike(style, i).kind)) {
        const float t = float(i) * sp::interval(style);
        REQUIRE(man.at(style, t, end));
        out.contact.see(glm::distance(man.strings(style, i, end), sp::ball(style, t)), t);
    }
    // The shoe that stands: it turns on its ball, the ball stays. The first and the last thirtieth of a second of a stance are
    // the landing and the push. `slide` is the whole way it travels, trembling of a tenth of a millimetre a picture included;
    // `drift` the farthest it gets from where the stance began.
    for (const auto& foot : shoe) for (size_t k = 5, from = 0; k + 5 < foot.size(); ++k) {
        bool stands = true;
        for (size_t q = k - 5; q <= k + 5; ++q) stands = stands && foot[q].z > 0.5f;
        if (!stands) from = 0;
        else if (!from) from = k;
        if (stands) out.drift = std::max(out.drift, glm::distance(glm::vec2(foot[k]), glm::vec2(foot[from])));
        if (stands) { out.slide += glm::distance(glm::vec2(foot[k]), glm::vec2(foot[k - 1])); out.planted += dt; }
    }
    out.slide /= std::max(out.planted, 0.001f);
    return out;
}
void hold_to(Player& man, const std::string& who) {
    // VIBE_TENNIS_REPORT=1 prints the numbers of every player.
    const bool report = std::getenv("VIBE_TENNIS_REPORT") != nullptr;
    for (int c = sp::court; c <= sp::net_court; ++c) for (float end : ends) {
        const Numbers n = measure(man, c, end);
        if (report) std::printf("%-8s %d%s contact %.1f cm @%.2f  held %.1f  slide %.1f cm/s of %.1f s, drift %.1f cm  step %.1f cm @%.2f  racket %.1f @%.2f  wrist %.0f @%.2f  neck %.0f @%.2f  floor %.1f  ankles %.0f  seam %.1f  still %.2f s  knee %.0f\n", who.c_str(), c, end > 0 ? "near" : "far ",
            double(n.contact.v * 100), double(n.contact.t), double(n.held.v * 100), double(n.slide * 100), double(n.planted), double(n.drift * 100), double(n.joint_step.v * 100), double(n.joint_step.t), double(n.tip_step.v * 100), double(n.tip_step.t),
            double(n.wrist.v), double(n.wrist.t), double(n.neck.v), double(n.neck.t), double(n.floor * 100), double(n.ankles * 100), double(n.seam * 100), double(n.still), double(n.knee));
        const std::string jumps = man.set.runtime->skeleton().names[size_t(n.joint_step.joint)];
        CAPTURE(who, c, end, jumps, n.contact.t, n.joint_step.t, n.tip_step.t, n.wrist.t, n.neck.t, n.held.t);
        CHECK(n.contact.v < 0.032f);          // the strings are where the ball is
        CHECK(n.held.v < 0.03f);              // the ball lies in the hand until the toss
        CHECK(n.slide < 0.035f);              // a shoe on the ground stays there
        CHECK(n.drift < 0.006f);
        CHECK(n.planted > 4.0f);
        CHECK(n.joint_step.v < 0.13f);        // no joint jumps (120 Hz)
        CHECK(n.tip_step.v < 0.42f);
        CHECK(n.seam < 0.03f);                // ... nor where the loop closes
        CHECK(n.wrist.v < 110.0f);
        CHECK(n.neck.v < 100.0f);
        CHECK(n.floor > -0.002f);
        CHECK(n.ankles > 0.06f);
        CHECK(n.still < 0.25f);               // never frozen
        CHECK(n.stretch.v < 0.0006f);         // limbs of one length
    }
}
}  // namespace

TEST_CASE("West Court's tennis players plant their feet, meet the ball and close the loop", "[tennismotion][sports]") {
    const auto* set = packed();
    REQUIRE(set);
    auto man = soldier(*set);
    hold_to(man, "soldier");
}

TEST_CASE("Tennis on other bodies: short and tall, women and men", "[tennismotion][sports]") {
    const auto* set = packed();
    REQUIRE(set);
    anim::SkeletonDef sk;
    REQUIRE(anim::load_qchar_skeleton(VIBE_SOURCE_DIR "/assets/character/soldier_fp.qchar", sk));
    const float size = anim::eye_height_scale(sk, 1.66f);
    const size_t n = size_t(set->runtime->skeleton().size());
    for (int b : { 1, 4, 6 }) {
        std::vector<glm::vec3> joints;
        REQUIRE(hold_probe::read_joints(std::string(VIBE_SOURCE_DIR "/assets/character/people_body_shorts_b") + std::to_string(b) + ".qchar", size, joints));
        REQUIRE(joints.size() >= n);
        joints.resize(n);
        for (float height : { 0.93f, 1.06f }) {
            Player man{ *set, joints, { 1.0f, height, 1.0f } };
            hold_to(man, "build" + std::to_string(b));
        }
    }
    for (const std::string name : { "finn", "trey", "zuri", "nina" }) {
        const auto base = std::string(VIBE_SOURCE_DIR "/assets/people_mh/mh_") + name;
        std::ifstream input(base + ".rig");
        std::string field;
        float eye = 0;
        while (input >> field) if (field == "eye_m") { input >> eye; break; }
        REQUIRE(eye > 0);
        std::vector<glm::vec3> joints;
        REQUIRE(hold_probe::read_joints(base + "_body_lod0.qchar", size, joints));
        joints.resize(n);
        Player man{ *set, joints, glm::vec3(mhp::drawn_scale(eye, mhp::kPlayerEyeMade, 1.012f, 1.66f)) };
        hold_to(man, name);
    }
}

TEST_CASE("Tennis: the clips leave the face alone", "[tennismotion][sports]") {
    // (2026-12-25: the motion generator moves the jaw as it likes; a server's mouth hung open after his stroke)
    const auto* set = packed();
    REQUIRE(set);
    auto man = soldier(*set);
    const auto& sk = set->runtime->skeleton();
    const size_t head = size_t(set->runtime->rig()[anim::Role::Head]);
    int seen = 0;
    for (size_t j = 0; j < sk.parents.size(); ++j) if (sk.names[j] == "Jaw" || sk.names[j].find("Eye") != std::string::npos) {
        ++seen;
        for (int c = sp::court; c <= sp::net_court; ++c) for (float end : ends) for (float t = 0.0f; t < sp::loop; t += 0.1f) {
            REQUIRE(man.at(c, t, end));
            float off = 0.0f;
            for (int k = 0; k < 3; ++k) off = std::max(off, glm::distance(man.r[j][k], man.r[head][k]));
            CHECK(off < 1e-4f);
        }
    }
    CHECK(seen > 0);
}

TEST_CASE("Tennis: the strokes are the ones the strike list names", "[tennismotion][sports]") {
    // (a forehand on the right of the body, a backhand on the left, the serve and the smash over the head, all in front)
    const auto* set = packed();
    REQUIRE(set);
    auto man = soldier(*set);
    for (int c = sp::court; c <= sp::net_court; ++c) for (int i = 0; i < sp::count(c); ++i) {
        const auto s = sp::strike(c, i);
        if (!sp::swings(s.kind)) continue;
        const float end = (i & 1) ? -1.0f : 1.0f, t = float(i) * sp::interval(c);
        REQUIRE(man.at(c, t, end));
        const auto at = pose::strings(man.gear, pose::forehand(s));
        INFO("style " << c << " strike " << i << " at " << at.x << " " << at.y << " " << at.z);
        CHECK(at.z < 0.05f);
        if (sp::overhead(s.kind)) CHECK(at.y > 1.95f);
        else { CHECK(at.x * s.hand > 0.3f); CHECK(at.y > 0.6f); CHECK(at.y < 1.5f); }
    }
}
