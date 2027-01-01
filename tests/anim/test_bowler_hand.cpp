// THE HANDS ON A BOWLING BALL (people/bowler_grip.h, bowler_pose.h; 2026-12-29, the owner: "Are the finger animations good in bowling?" / "Also the other
// hand is wrong"): the thumb, the middle and the ring finger in the ball's three holes, the first and the little finger lying on it, the hand that carries
// it flat against its side - on every person there is, as he is DRAWN: the animator's pose on that body's own joints, through the joints' limits
// (engine/hold_probe.h). [.fit] works the first guess out on one of them and prints it.
#include "anim/character_animator.h"
#include "engine/hold_probe.h"
#include "engine/vk_engine/people/bowler_grip.h"
#include "engine/vk_engine/people/bowler_pose.h"

#include <catch2/catch_test_macros.hpp>
#include <array>
#include <cstdio>
#include <random>

using namespace vibe;
using namespace vibe::anim;
namespace bp = vibe::bowler_pose;
namespace bg = vibe::bowler_grip;
namespace {
constexpr float kR = party::kBallR;
const std::string kDir = std::string(VIBE_SOURCE_DIR) + "/assets/";
struct Rig3 { AnimationSet set; float scale = 1.0f; bool ok = false; };
Rig3& rig() {
    static Rig3 r; if (r.ok) return r;
    std::string why; REQUIRE(r.set.load((kDir + "character/soldier.qanim").c_str(), &why, (kDir + "character/player_motion.qanim").c_str()));
    std::vector<glm::vec3> sold; const int hips = r.set.runtime->rig()[Role::Hips];
    if (hips >= 0 && hold_probe::read_joints(kDir + "character/soldier_fp.qchar", 1.0f, sold)) r.scale = r.set.runtime->skeleton().rest_pos[size_t(hips)].y / std::max(sold[size_t(hips)].y, 0.1f);
    r.ok = true; return r;
}
bool body(const std::string& who, std::vector<glm::vec3>& g) {
    const auto& r = rig(); const size_t n = size_t(r.set.runtime->skeleton().size());
    if (!hold_probe::read_joints(kDir + "people_mh/mh_" + who + "_body_lod1.qchar", r.scale, g) || g.size() < n) return false;
    g.resize(n); return true;
}
bg::Fingers fingers(int side, std::span<const glm::vec3> g) { const auto& s = rig().set; return bg::Fingers(s.hand[side], side, s.runtime->rig()[side ? Role::RightHand : Role::LeftHand], g); }
float sq(float x) { return x * x; }
float under(float x, float least) { return x < least ? sq(x - least) : 0.0f; }
using X = std::array<float, 18>;      // the ball's middle; three numbers a finger, the thumb's last
HandPose pose_of(const X& x) { HandPose p{}; for (int f = 0; f < 5; ++f) bg::set(p, f, { x[size_t(3 + f * 3)], x[size_t(4 + f * 3)], x[size_t(5 + f * 3)] }); return p; }
float cost(const X& x, const bg::Fingers& F, bool holes) {
    const HandPose p = pose_of(x); const glm::vec3 c(x[0], x[1], x[2]); glm::vec3 J[5][4]; float e = 0.0f;
    for (int f = 0; f < 5; ++f) for (int j = 0; j < 4; ++j) J[f][j] = F.at(p, f, j);
    const auto d = [&](int f, int j) { return glm::length(J[f][j] - c); };
    const auto away = [&](int f) { return glm::normalize(F.through(p, f) - c); };
    static constexpr float kBent[2] = { 0.45f, 0.55f }, kLying[2] = { 0.15f, 0.25f }, kAside[4] = { 0.10f, 0.0f, 0.04f, 0.14f };
    for (int f = 0; f < 5; ++f) {
        const bool in = holes && (f == 1 || f == 2 || f == 4);
        e += 40.0f * sq(in ? glm::length(F.through(p, f) - c) - kR : d(f, 3) - kR - bg::kLies) + 60.0f * under(d(f, 2), kR + (in ? 0.002f : 0.008f)) + 60.0f * under(d(f, 1), kR + 0.010f) + 60.0f * under(d(f, 0), kR + 0.012f);
        if (in) e += 40.0f * sq(std::max(d(f, 3) - kR + 0.014f, 0.0f)) + (f == 4 ? 0.0100f : 0.0030f) * sq(1.0f + glm::dot(glm::normalize(J[f][3] - J[f][2]), away(f)));
        const float* v = &x[size_t(3 + f * 3)]; const float* o = in ? kBent : kLying;
        e += f < 4 ? 0.0030f * (sq(v[0] - o[0]) + sq(v[1] - o[1])) + 0.0060f * sq(v[2] - kAside[f]) : 0.0012f * (sq(v[0] - 0.2f) + sq(v[1]) + sq(v[2] - 0.35f));
    }
    if (!holes) return e + 20.0f * (sq(c.x - 0.61f * F.palm) + sq(c.y - 0.026f - kR) + sq(c.z));
    const glm::vec3 m = glm::normalize(away(1) + away(2)); const float span = std::acos(std::clamp(glm::dot(m, away(4)), -1.0f, 1.0f));
    e += 0.02f * (sq(std::acos(std::clamp(glm::dot(away(1), away(2)), -1.0f, 1.0f)) - 0.25f) * 3.0f + under(span, 0.62f) + under(1.05f - span, 0.0f));
    return e + 6.0f * sq(c.y - 0.034f - kR) + 0.8f * sq(c.z) + 0.8f * sq(c.x - 0.70f * F.palm);
}
X fit(const bg::Fingers& F, bool holes) {
    std::mt19937 g(7); std::uniform_real_distribution<float> u(-1.0f, 1.0f); X best{}; float low = 1e9f;
    for (int start = 0; start < 24; ++start) {
        X x{ 0.06f, kR + 0.032f, 0.0f, 0.2f, 0.3f, 0.1f, 0.4f, 0.5f, 0.0f, 0.4f, 0.5f, 0.04f, 0.2f, 0.3f, 0.14f, 0.2f, 0.0f, 0.3f };
        if (start) for (size_t i = 3; i < 18; ++i) x[i] += 0.3f * u(g);
        float at = cost(x, F, holes), step = 0.2f;
        while (step > 1e-4f) {
            bool any = false;
            for (size_t i = 0; i < 18; ++i) for (float s : { step, -step }) { X y = x; y[i] += i < 3 ? 0.05f * s : s; if (const float k = cost(y, F, holes); k < at) { at = k; x = y; any = true; } }
            for (int k = 0; k < 60; ++k) { X y = x; for (size_t i = 0; i < 18; ++i) y[i] += (i < 3 ? 0.03f : 0.5f) * step * u(g); if (const float q = cost(y, F, holes); q < at) { at = q; x = y; any = true; } }
            if (!any) step *= 0.6f;
        }
        if (at < low) { low = at; best = x; }
    }
    return best;
}
void print(const char* name, const X& x, const bg::Fingers& F, bool holes) {
    const HandPose p = pose_of(x); const glm::vec3 c(x[0], x[1], x[2]);
    std::printf("%s: middle %.4ff, %.4ff, %.4ff   palm %.4f\n{ { ", name, double(c.x), double(c.y), double(c.z), double(F.palm));
    for (int f = 0; f < 4; ++f) std::printf("{ %.3ff, %.3ff, %.3ff }%s", double(p.curl[f][0]), double(p.curl[f][1]), double(p.curl[f][2]), f < 3 ? ", " : " }, { ");
    std::printf("%.3ff, %.3ff, %.3ff, %.3ff }, { %.3ff, %.3ff, %.3ff } }\n", double(p.spread[0]), double(p.spread[1]), double(p.spread[2]), double(p.spread[3]), double(p.thumb[0]), double(p.thumb[1]), double(p.thumb[2]));
    for (int f = 0; f < 5; ++f) { std::printf("  %d: off the ball's skin, mm:", f); for (int j = 0; j < 4; ++j) std::printf(" %6.1f", double(glm::length(F.at(p, f, j) - c) - kR) * 1e3); std::printf("\n"); }
    if (!holes) return;
    glm::vec3 h[3]; for (int i = 0; i < 3; ++i) { h[i] = glm::normalize(F.through(p, i < 2 ? i + 1 : 4) - c); std::printf("  hole %d: %.4ff, %.4ff, %.4ff\n", i, double(h[i].x), double(h[i].y), double(h[i].z)); }
    const glm::vec3 m = glm::normalize(h[0] + h[1]), y = glm::normalize(m + h[2]), d = h[2] - m, z = glm::normalize(d - y * glm::dot(d, y)); const glm::mat3 to = glm::transpose(glm::mat3(glm::cross(y, z), y, z));
    for (int i = 0; i < 3; ++i) { const glm::vec3 q = to * h[i]; std::printf("  in the ball (x, y up, z): %.4ff, %.4ff, %.4ff\n", double(q.x), double(q.y), double(q.z)); }
}
}  // namespace

TEST_CASE("bowler: the first guess worked out", "[.fit][bowler]") {
    std::vector<glm::vec3> g; REQUIRE(body("trey", g));
    const auto R = fingers(1, g), L = fingers(0, g);
    print("in the holes", fit(R, true), R, true); print("flat against it, right", fit(R, false), R, false); print("flat against it, left", fit(L, false), L, false);
}

TEST_CASE("bowler: every person's fingers are in the holes and the other hand lies against the ball, as drawn", "[bowler][asset]") {
    const auto& r = rig(); const auto& set = r.set; const auto& rt = *set.runtime; const auto& k = bp::take(rt, 0); REQUIRE(k.ok());
    // the model's holes (d.ball_*, d.hole of the party centre): where the hand's are
    const glm::vec3 model[3] = { { -0.0948f, 0.9336f, -0.3454f }, { 0.0948f, 0.8475f, -0.5223f }, { 0.0000f, 0.8990f, 0.4380f } };
    for (int i = 0; i < 3; ++i) CHECK(glm::distance(glm::transpose(bg::ball_in_hand()) * glm::normalize(bg::kHole[i]), model[i]) < 0.003f);
    std::vector<std::string> who{ "" };
    if (FILE* f = std::fopen((kDir + "people_mh/cast.txt").c_str(), "rb")) {
        char line[256]; while (std::fgets(line, sizeof(line), f)) { char w[64]; int id, tile; if (std::sscanf(line, "mh %d %63s %d", &id, w, &tile) == 3) who.push_back(w); }
        std::fclose(f);
    }
    const ClipId clip = rt.find_clip(bp::kClip[0]); REQUIRE(clip >= 0);
    int bodies = 0; float most[4]{}; std::string whose[4]; const bool say = std::getenv("VIBE_BOWLER_REPORT") != nullptr;
    for (const std::string& w : who) {
        std::vector<glm::vec3> g; if (!w.empty() && !body(w, g)) continue;
        const bg::Grip& G = bg::of(set, bodies++, g, 1.0f); const std::span<const glm::vec3> at_rest = g.empty() ? std::span<const glm::vec3>(rt.skeleton().rest_pos) : g; const bg::Fingers own[2]{ fingers(0, at_rest), fingers(1, at_rest) };
        CharacterAnimator a(set); CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.ground_height = [](void*, float, float) { return 0.0f; };
        in.eye_local = glm::vec3(0.0f, 1.66f, -0.11f); in.held = HeldItem::None; in.body_rest = g; in.action_clip = clip; in.action_in_place = true;
        for (int i = 0; i < 40; ++i) { bp::put(in, bp::swung(k, 0.0f, G), 0.08f); a.update(in); }
        float worst[4]{};      // where the finger goes through the skin: off the hole's middle, off the skin; the lying fingers; the carrying hand's
        for (int i = 0; i <= int((party::kThrowRelease - 0.06f) * 60.0f); ++i) {
            const float t = float(i) / 60.0f; const bp::Held h = bp::swung(k, t, G); in.action_time = t; bp::put(in, h, 0.03f); a.update(in);
            if (i % 6) continue;
            const hold_probe::Out o = hold_probe::drawn(set, a, g, false);
            const auto end = [&](int side, int f) { const auto& H = set.hand[side]; const int* b = f < 4 ? H.finger[f] : H.thumb; return o.P[size_t(b[2])] + o.R[size_t(b[2])] * own[side].o[f][3]; };
            for (int n = 0; n < 3; ++n) {
                const int f = n < 2 ? n + 1 : 4, j3 = f < 4 ? set.hand[1].finger[f][2] : set.hand[1].thumb[2]; const glm::vec3 e = end(1, f), d = e - glm::normalize(e - o.P[size_t(j3)]) * bg::kDeep - h.ball, hole = h.turn * model[n];
                worst[0] = std::max(worst[0], glm::distance(glm::normalize(d), glm::normalize(hole)) * kR); worst[1] = std::max(worst[1], std::abs(glm::length(d) - kR));
            }
            for (int f : { 0, 3 }) worst[2] = std::max(worst[2], std::abs(glm::distance(end(1, f), h.ball) - kR - bg::kLies));
            if (t < bp::kLeaves - 0.12f) for (int f = 0; f < 5; ++f) worst[3] = std::max(worst[3], std::abs(glm::distance(end(0, f), h.ball) - kR - bg::kLies));
        }
        if (say) std::printf("%-10s beside its hole %4.1f mm, too deep or not enough %4.1f, lying fingers %4.1f, the other hand's %4.1f\n", w.c_str(), double(worst[0]) * 1e3, double(worst[1]) * 1e3, double(worst[2]) * 1e3, double(worst[3]) * 1e3);
        for (int i = 0; i < 4; ++i) if (worst[i] > most[i]) { most[i] = worst[i]; whose[i] = w; }
    }
    INFO(bodies << " bodies; " << most[0] << " " << whose[0] << ", " << most[1] << " " << whose[1] << ", " << most[2] << " " << whose[2] << ", " << most[3] << " " << whose[3]);
    CHECK(bodies > 40); CHECK(most[0] < 0.014f); CHECK(most[1] < 0.007f); CHECK(most[2] < 0.007f); CHECK(most[3] < 0.006f);
}

// THE SWING (2026-12-31, the owner: "further improve bowling ball throw animation"): on everybody's own bones the arm is long from the push away until the ball is let go, it comes up
// behind as high as the shoulder, it is never slower on the way down than a tick before, and the ball leaves the hand close over the boards.
TEST_CASE("bowler: a long arm swings the ball up behind the shoulder and lets it go close over the boards, whoever throws", "[bowler][swing]") {
    const auto& r = rig(); const auto& set = r.set; const auto& rt = *set.runtime; const auto& k = bp::take(rt, 0); REQUIRE(k.ok());
    const ClipId clip = rt.find_clip(bp::kClip[0]); REQUIRE(clip >= 0); const auto& R = rt.rig(); const bool say = std::getenv("VIBE_BOWLER_REPORT") != nullptr, all = say && std::atoi(std::getenv("VIBE_BOWLER_REPORT")) > 1;
    std::vector<std::string> who{ "" };
    if (FILE* f = std::fopen((kDir + "people_mh/cast.txt").c_str(), "rb")) {
        char line[256]; while (std::fgets(line, sizeof(line), f)) { char w[64]; int id, tile; if (std::sscanf(line, "mh %d %63s %d", &id, w, &tile) == 3) who.push_back(w); }
        std::fclose(f);
    }
    int bodies = 0; const auto deg = [](glm::vec3 v) { return glm::degrees(std::atan2(-v.z, -v.y)); };
    struct { float bent = 0.0f, off = 0.0f, top = 0.0f, high = 0.0f, low = 1.0f, wrist = 0.0f; float broke[2]{}; std::string b, o, t, h; } worst;
    for (const std::string& w : who) {
        std::vector<glm::vec3> g; if (!w.empty() && !body(w, g)) continue;
        const bg::Grip& G = bg::of(set, 200 + bodies++, g, 1.0f);
        CharacterAnimator a(set); CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.ground_height = [](void*, float, float) { return 0.0f; };
        in.eye_local = glm::vec3(0.0f, 1.66f, -0.11f); in.held = HeldItem::None; in.body_rest = g; in.action_clip = clip; in.action_in_place = true;
        for (int i = 0; i < 40; ++i) { bp::put(in, bp::swung(k, 0.0f, G), 0.08f); a.update(in); }
        float bent = 0.0f, off = 0.0f, back = 0.0f, at_wrist = 0.0f, broke[2]{};
        for (int i = 0; i <= int(party::kThrowS * 60.0f) - 3; ++i) {
            const float t = float(i) / 60.0f; const bp::Held h = bp::swung(k, t, G); in.action_time = t; bp::put(in, h, 0.03f); a.update(in);
            if (i % 3) continue;
            const hold_probe::Out o = hold_probe::drawn(set, a, g, false);
            const auto P = [&](Role q) { return o.P[size_t(R[q])]; };
            const glm::vec3 sh = P(Role::RightArm), el = P(Role::RightForeArm), wr = P(Role::RightHand), arm = wr - sh;
            const float b = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(el - sh), glm::normalize(wr - el)), -1.0f, 1.0f))), d = glm::distance(sh, G.own[0]->at(G.own[0]->shoulder, t)), e = glm::distance(wr, G.own[0]->at(G.own[0]->wrist[1], t));
            if (t > 1.30f) broke[0] = std::max(broke[0], o.wrist_deg[0]);      // (the other hand, once it is off the ball)
            broke[1] = std::max(broke[1], o.wrist_deg[1]);
            if (t > 1.35f && t < party::kThrowRelease) { bent = std::max(bent, b); off = std::max(off, d); at_wrist = std::max(at_wrist, e); back = std::min(back, deg(arm)); }
            if (all || (say && w.empty() && i % 6 == 0)) std::printf("%-6s %.2f  hips %.3f  shoulder %.2f (%.0f mm off)  ankles %.3f %.3f  toes %.3f %.3f  arm %4.0f deg, bent %3.0f, wrist %.2f (%.0f mm off), left %.2f %.2f %.2f  ball's foot %.2f  hands to forearms %.0f %.0f\n", w.c_str(), double(t), double(P(Role::Hips).y), double(sh.y), double(d) * 1e3,
                double(P(Role::LeftFoot).y), double(P(Role::RightFoot).y), double(P(Role::LeftToe).y), double(P(Role::RightToe).y), double(deg(arm)), double(b), double(wr.y), double(e) * 1e3,
                double(P(Role::LeftHand).x - P(Role::LeftArm).x), double(P(Role::LeftHand).y - P(Role::LeftArm).y), double(P(Role::LeftHand).z - P(Role::LeftArm).z), double(h.ball.y - kR), double(o.wrist_deg[0]), double(o.wrist_deg[1]));
        }
        const float foot = bp::swung(k, party::kThrowRelease, G).ball.y - kR;
        if (say) std::printf("%-10s bent %3.0f deg, shoulder %3.0f mm off, wrist %3.0f, back to %4.0f deg, the ball leaves %.2f m over the boards\n", w.c_str(), double(bent), double(off) * 1e3, double(at_wrist) * 1e3, double(back), double(foot));
        for (int s = 0; s < 2; ++s) worst.broke[s] = std::max(worst.broke[s], broke[s]);
        if (bent > worst.bent) { worst.bent = bent; worst.b = w; } if (off > worst.off) { worst.off = off; worst.o = w; } if (back > worst.top || bodies == 1) { worst.top = back; worst.t = w; }
        if (foot > worst.high) { worst.high = foot; worst.h = w; } worst.low = std::min(worst.low, foot); worst.wrist = std::max(worst.wrist, at_wrist);
    }
    INFO(bodies << " bodies; bent " << worst.bent << " " << worst.b << ", shoulder off " << worst.off << " " << worst.o << ", wrist off " << worst.wrist << ", back only to " << worst.top << " " << worst.t << ", the ball let go " << worst.low << " .. " << worst.high << " " << worst.h << ", the wrists bent " << worst.broke[0] << " and " << worst.broke[1]);
    CHECK(bodies > 40); CHECK(worst.bent < 24.0f); CHECK(worst.wrist < 0.02f); CHECK(worst.top < -78.0f); CHECK(worst.low > 0.02f); CHECK(worst.high < 0.25f);
    CHECK(worst.broke[0] < 35.0f); CHECK(worst.broke[1] < 34.0f);      // (neither wrist is ever broken)
    // (one swing: from its top to the ball's leaving the arm only gets faster, but for the last tenth)
    float was = 0.0f; for (float t = 2.10f; t < 2.50f; t += 0.02f) { const float v = bowler_take::swing(t + 0.02f).deg - bowler_take::swing(t).deg; CHECK(v > was - 0.35f); was = v; }
}

TEST_CASE("bowler: a clock that is ahead for one frame throws no leg into the air", "[bowler][hop]") {
    // (2026-12-31, the owner: "person is falling and legs are twisting": one frame of the film's was 0.2 s ahead and the next one back; the blend took the
    //  hop for speed and the left leg went up behind the back and over)
    const auto& r = rig(); const auto& set = r.set; const auto& rt = *set.runtime; const auto& k = bp::take(rt, 0); REQUIRE(k.ok());
    const ClipId clip = rt.find_clip(bp::kClip[0]); REQUIRE(clip >= 0); const auto& R = rt.rig(); const bg::Grip& G = bg::of(set, 900, {}, 1.0f);
    float worst = 0.0f, high = 0.0f;
    std::vector<float> hops{ 0.0f, 0.07f, 0.12f, 0.2f, 0.23f, 0.24f, 0.4f }; std::vector<int> when{ 30, 51, 80, 110 };
    if (std::getenv("VIBE_BOWLER_REPORT")) { hops.clear(); when.clear(); for (int i = 4; i <= 60; i += 2) hops.push_back(0.01f * float(i)); for (int i = 20; i < 130; i += 6) when.push_back(i); }
    for (const float ahead : hops) for (const int at : when) {
        CharacterAnimator a(set), b(set); CharacterAnimationInput in; in.dt = 1.0f / 60.0f; in.ground_height = [](void*, float, float) { return 0.0f; };
        in.eye_local = glm::vec3(0.0f, 1.66f, -0.11f); in.held = HeldItem::None; in.action_clip = clip; in.action_in_place = true;
        float far_off = 0.0f, up = 0.0f;
        for (int i = 0; i < 150; ++i) {
            const float t = float(i) / 60.0f; bp::put(in, bp::swung(k, t, G), 0.03f);
            in.action_time = t; b.update(in); in.action_time = i == at ? t + ahead : t; a.update(in);
            if (i <= at) continue;
            for (Role q : { Role::LeftFoot, Role::RightFoot, Role::Hips }) {
                const glm::vec3 p(a.model()[size_t(R[q])][3]), o(b.model()[size_t(R[q])][3]);
                far_off = std::max(far_off, glm::distance(p, o)); if (q != Role::Hips) up = std::max(up, p.y);
            }
        }
        if (std::getenv("VIBE_BOWLER_REPORT")) std::printf("%.2f s ahead at %d: feet and hips %.0f mm off at most, a foot %.2f m up\n", double(ahead), at, double(far_off) * 1e3, double(up));
        worst = std::max(worst, far_off); high = std::max(high, up);
    }
    CHECK(worst < 0.35f); CHECK(high < 0.27f);
}
