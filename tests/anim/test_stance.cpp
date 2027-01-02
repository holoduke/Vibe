// THE POSTURES OF PEOPLE WHO STAND (anim/stance.h, stance_layer.h, npc/stand_pick.h; docs/animation/standing.md). Every row of assets/character/stances.txt, both ways
// round, on six bodies of the cast from slim to heavy, as eight different people each: the feet under the body, the weight where it should be, every hand on what it lies
// on and no wrist or elbow as no one has it; then every change from one posture to the next, frame by frame; then who takes which, and for how long.
#include <catch2/catch_test_macros.hpp>

#include "anim/stance.h"
#include "anim/stance_layer.h"
#include "npc/stand_pick.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
using namespace vibe::anim;
namespace st = vibe::anim::stance;

namespace {
constexpr float D = 57.29578f;
std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

struct One { std::string name; std::vector<glm::vec3> rest; limb::Body flesh; st::Hull hull; st::Skull skull; };
struct World {
    SkeletonDef sk; Rig rig; st::Table table; size_t rows = 0; std::vector<One> bodies; bool ok = false;
    void mesh(const std::string& b, const int* map, std::vector<glm::vec3>& pos, std::vector<uint8_t>& bone, std::vector<uint32_t>* idx) const {
        uint32_t nb = 0, nv = 0, ni = 0; std::memcpy(&nb, b.data() + 4, 4); std::memcpy(&nv, b.data() + 8, 4); std::memcpy(&ni, b.data() + 12, 4); const size_t at = 16 + size_t(nb) * 60, io = at + size_t(nv) * 40;
        for (uint32_t i = 0; i < nv; ++i) {
            const uint8_t* v = reinterpret_cast<const uint8_t*>(b.data()) + at + size_t(i) * 40; glm::vec3 p; std::memcpy(&p, v, 12); int k = 0; for (int j = 1; j < 4; ++j) if (v[36 + j] > v[36 + k]) k = j;
            pos.push_back(p); bone.push_back(v[32 + k] >= sk.size() ? uint8_t(map[v[32 + k]]) : v[32 + k]);
        }
        if (!idx) return;
        const bool wide = b.size() - io >= size_t(ni) * 4; idx->resize(ni);
        for (uint32_t i = 0; i < ni; ++i) { if (wide) std::memcpy(&(*idx)[i], b.data() + io + size_t(i) * 4, 4); else { uint16_t x; std::memcpy(&x, b.data() + io + size_t(i) * 2, 2); (*idx)[i] = x; } }
    }
    World() {
        std::string why; if (!load_qchar_skeleton("assets/character/soldier_fp.qchar", sk, &why)) return;
        rig = make_rig(sk); if (!st::parse(slurp("assets/character/stances.txt"), table, &why)) return;
        rows = table.rows.size(); limb::BodySpec spec; if (!limb::parse_spec(slurp("assets/character/limb_guard.txt"), spec, &why)) return;
        for (const char* n : { "mh_lukas", "mh_dominic", "mh_marta", "mh_sofia", "mh_walter", "mh_ava" }) {
            const std::string m = slurp(std::string("assets/people_mh/") + n + "_body_lod1.qchar"), h = slurp(std::string("assets/people_mh/") + n + "_head_lod1.qchar"); if (m.size() < 64 || h.size() < 64) continue;
            int map[256]{}; { std::ifstream rf(std::string("assets/people_mh/") + n + ".rig"); std::string l; while (std::getline(rf, l)) { int row, x, y; float t; char kind[16]; if (std::sscanf(l.c_str(), "extra %d %15s %d %d %f", &row, kind, &x, &y, &t) == 5) map[row & 255] = !std::strcmp(kind, "slerp") && t > 0.5f ? y : x; } }
            One o; o.name = n; o.rest.resize(size_t(sk.size())); for (int i = 0; i < sk.size(); ++i) std::memcpy(&o.rest[size_t(i)], m.data() + 16 + i * 60 + 36, 12);
            std::vector<glm::vec3> p0, p1; std::vector<uint8_t> b0, b1; std::vector<uint32_t> idx; mesh(m, map, p0, b0, &idx); mesh(h, map, p1, b1, nullptr);
            const limb::MeshView mv[2] = { { p0, b0 }, { p1, b1 } }; const limb::Skeleton ls{ sk.names, sk.parents, o.rest, sk.rest_tail }; if (!limb::fit_body(spec, mv, ls, o.flesh, &why)) continue;
            st::measure(p0, b0, idx, o.rest, rig, o.hull); st::measure_head(p1, b1, o.rest, rig, o.skull); bodies.push_back(std::move(o));
        }
        ok = bodies.size() == 6;
    }
    st::Body body(const One& o) const { return st::Body{ &sk, &rig, o.rest, &o.flesh, &o.hull, &o.skull }; }
    // every joint in the body's frame
    void fk(const One& o, const std::vector<Transform>& local, std::vector<glm::vec3>& P, std::vector<glm::quat>& R) const {
        const size_t n = size_t(sk.size()); P.resize(n); R.resize(n); const int hips = rig[Role::Hips];
        for (size_t j = 0; j < n; ++j) { const int p = sk.parents[j]; R[j] = p < 0 ? local[j].r : R[size_t(p)] * local[j].r; P[j] = p < 0 ? o.rest[j] : P[size_t(p)] + R[size_t(p)] * (o.rest[j] - o.rest[size_t(p)]);
            if (int(j) == hips) P[j] = o.rest[j] + (local[j].t - sk.rest_local(hips)); }
    }
};
const World& world() { static const World w; return w; }
float to_bone(glm::vec3 p, glm::vec3 a, glm::vec3 b) { const glm::vec3 d = b - a; return glm::length(p - a - d * std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0f, 1.0f)); }
// how far outside the clothes a point is, at the trunk as it stands (the hull is the body's at rest: only for a trunk that stands about straight)
float outside(const World& w, const One& o, const std::vector<glm::vec3>& P, const std::vector<glm::quat>& R, glm::vec3 p) {
    const int h = w.rig[Role::Hips], s = w.rig[Role::Spine2]; const int j = p.y > 0.5f * (P[size_t(h)].y + P[size_t(s)].y) ? s : h;
    const glm::vec3 q = glm::inverse(R[size_t(j)]) * (p - P[size_t(j)]) + o.rest[size_t(j)]; const int y = std::clamp(int(std::lround((q.y - o.hull.y0) / st::Hull::kStep)), 0, st::Hull::kHigh - 1);
    const float x = q.x - o.hull.x, z = o.hull.z - q.z; float t = std::atan2(z, x) / 6.2831853f; t = (t - std::floor(t)) * float(st::Hull::kRound);
    return std::sqrt(x * x + z * z) - o.hull.r[y][int(std::lround(t)) % st::Hull::kRound];
}
}  // namespace

// (2027-01-01, the owner of a man rubbing his neck: "the arm posture is off ... can't we have proper ones for everything")
TEST_CASE("a hand that goes to the neck, the hair, the chin or the chest lies on it, on every body", "[anim][stance][reach]") {
    const World& w = world(); REQUIRE(w.ok); std::map<std::string, glm::vec2> seen;
    const auto note = [&](const std::string& k, float v) { auto it = seen.find(k); if (it == seen.end()) seen[k] = glm::vec2(v); else it->second = glm::vec2(std::min(it->second.x, v), std::max(it->second.y, v)); };
    const char* nm[] = { "nape", "scalp", "chin", "chest", "watch", "speak", "offer", "point", "wave" };
    for (const One& o : w.bodies) { CHECK(o.skull.ok); for (const char* row : { "hang", "rest", "ease" }) for (int left = 0; left < 2; ++left) for (int k = 0; k < 2; ++k) for (int s = 0; s < 9; ++s) {
        int at_row = -1; for (size_t i = 0; i < w.rows; ++i) if (w.table.rows[i].arm_on == st::Arm::Hang && w.table.rows[i].arm_off == st::Arm::Hang && (at_row < 0 || w.table.rows[i].name == row)) at_row = int(i);
        st::Posed p; st::solve(w.body(o), w.table.rows[size_t(at_row)], left != 0, st::own_of(uint32_t(s) * 7919u + 3u), nullptr, p); REQUIRE(p.ok);
        std::vector<glm::vec3> P; std::vector<glm::quat> R; w.fk(o, p.local, P, R); const float sx = k ? 1.0f : -1.0f;
        const auto at = [&](Role j) { return P[size_t(w.rig[j])]; };
        st::Aim aim; aim.spot = st::Spot(s); aim.at = at(k ? Role::RightArm : Role::LeftArm) + glm::vec3(sx * 1.0f, -0.4f, -3.0f);
        st::Reached r; REQUIRE(st::reach(w.body(o), p.local, k, aim, r));
        const Role four[4] = { k ? Role::RightShoulder : Role::LeftShoulder, k ? Role::RightArm : Role::LeftArm, k ? Role::RightForeArm : Role::LeftForeArm, k ? Role::RightHand : Role::LeftHand };
        for (int i = 0; i < 4; ++i) p.local[size_t(w.rig[four[i]])].r = r.turn[i];
        w.fk(o, p.local, P, R);
        CHECK(glm::length(at(four[3]) - r.wrist) < 0.004f); CHECK(glm::length(at(four[2]) - r.elbow) < 0.004f);      // (what it says is what the joints do)
        const glm::vec3 u = glm::normalize(r.elbow - r.shoulder), f = glm::normalize(r.wrist - r.elbow); const float elbow = D * std::acos(std::clamp(glm::dot(u, f), -1.0f, 1.0f)), wrist = D * std::acos(std::clamp(glm::dot(f, r.ahead), -1.0f, 1.0f));
        const std::string n = nm[s]; INFO(o.name << " " << n << (k ? " right" : " left") << ": elbow " << elbow << " wrist " << wrist << " off the head " << 100.0f * st::off_head(w.body(o), p.local, r.palm));
        note(n + " elbow", elbow); note(n + " wrist", wrist); note(n + " elbow over the shoulder", 100.0f * (r.elbow.y - r.shoulder.y)); note(n + " elbow aside", 100.0f * sx * (r.elbow.x - r.shoulder.x)); note(n + " elbow ahead", 100.0f * (r.shoulder.z - r.elbow.z));
        if (s < 3) note(n + " palm off the skin", 100.0f * st::off_head(w.body(o), p.local, r.palm));
        CHECK(elbow < 154.0f); CHECK(wrist < 45.0f);
        if (aim.spot == st::Spot::Nape) { const float off = st::off_head(w.body(o), p.local, r.palm); CHECK(off > 0.008f); CHECK(off < 0.034f); CHECK(r.palm.z > at(Role::Neck).z); CHECK(glm::dot(r.face, at(Role::Neck) + glm::vec3(0.0f, 0.06f, 0.0f) - r.palm) > 0.0f); }
        if (aim.spot == st::Spot::Scalp) { const glm::vec3 tips = r.palm + r.ahead * 0.084f + r.face * 0.060f; const float off = st::off_head(w.body(o), p.local, tips); note("scalp tips off the skin", 100.0f * off); CHECK(std::abs(off) < 0.025f); CHECK(r.elbow.y > r.shoulder.y - 0.06f); }
    } }
    for (const auto& [k, v] : seen) WARN(k << ": " << v.x << " .. " << v.y);
}

TEST_CASE("there are more than fifty postures, and each is one of its own", "[anim][stance]") {
    const World& w = world(); REQUIRE(w.ok); CHECK(w.rows >= 50);
    std::set<std::string> names; std::set<std::string> looks;
    for (const auto& r : w.table.rows) { names.insert(r.name); std::ostringstream s; s << int(r.arm_on) << ' ' << int(r.arm_off) << ' ' << r.on << ' ' << r.apart << ' ' << r.ahead << ' ' << r.toe_off << ' ' << r.heel << ' ' << r.slouch << ' ' << r.look_pitch; looks.insert(s.str()); }
    CHECK(names.size() == w.rows); CHECK(looks.size() == w.rows);
}

TEST_CASE("every posture stands on every body: the feet, the weight, the hands", "[anim][stance]") {
    const World& w = world(); REQUIRE(w.ok);
    double wide = 0.0, toes = 0.0, share = 0.0; int one_leg = 0, all = 0; std::map<std::string, float> worst; const auto most = [&](const char* k, float v) { auto it = worst.find(k); if (it == worst.end()) worst[k] = v; else it->second = std::max(it->second, v); };
    st::Table t = w.table; npc::standlife::with_visits(t, w.rows); REQUIRE(t.rows.size() > w.rows + 20u);      // (and what idle hands do: on every body too)
    for (const One& o : w.bodies) for (const st::Stance& r : t.rows) for (int left = 0; left < 2; ++left) for (uint32_t who = 1; who <= 8; ++who) {
        INFO(o.name << " " << r.name << (left ? " left" : " right") << " as " << who);
        st::Posed p; st::solve(w.body(o), r, left != 0, st::own_of(who * 7919u), nullptr, p); REQUIRE(p.ok);
        std::vector<glm::vec3> P; std::vector<glm::quat> R; w.fk(o, p.local, P, R); const auto at = [&](Role j) { return P[size_t(w.rig[j])]; };
        bool whole = true; for (const auto& q : P) whole = whole && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z); REQUIRE(whole);
        // the feet: where they were put, on the ground, not in each other; the knees bent a little, and forward
        const glm::vec3 foot[2] = { at(Role::LeftFoot), at(Role::RightFoot) }, knee[2] = { at(Role::LeftLeg), at(Role::RightLeg) }, hip[2] = { at(Role::LeftUpLeg), at(Role::RightUpLeg) };
        for (int k = 0; k < 2; ++k) {
            CHECK(glm::length(foot[k] - p.ankle[k]) < 0.006f); CHECK(p.ankle[k].y > o.rest[size_t(w.rig[k ? Role::RightFoot : Role::LeftFoot])].y - 0.001f);
            const float bend = D * std::acos(std::clamp(glm::dot(glm::normalize(knee[k] - hip[k]), glm::normalize(foot[k] - knee[k])), -1.0f, 1.0f)); CHECK(bend > 1.0f); CHECK(bend < 48.0f); most("knee", bend);
        }
        const bool crossed = r.apart < 0.06f; const float gap = glm::length(glm::vec2(foot[1].x - foot[0].x, foot[1].z - foot[0].z)); if (!crossed) { CHECK(foot[1].x - foot[0].x > 0.07f); } CHECK(gap > 0.07f);
        // the weight: over the foot that carries, or between the two
        const int on = left ? 0 : 1; const float aim = glm::mix(0.5f * (p.ankle[0].x + p.ankle[1].x), p.ankle[on].x, 0.9f * r.on); CHECK(std::abs(p.mass.x - aim) < 0.03f); most("mass", 100.0f * std::abs(p.mass.x - aim));
        if (r.stir == st::Stir::None) { wide += r.often * std::abs(foot[1].x - foot[0].x); toes += r.often * 0.5 * (p.yaw[1] - p.yaw[0]); share += r.often; one_leg += r.on > 0.5f; ++all; }
        // the head is level, more or less, and over the body
        const glm::vec3 up = R[size_t(w.rig[Role::Head])] * glm::vec3(0.0f, 1.0f, 0.0f); CHECK(D * std::acos(std::clamp(up.y, -1.0f, 1.0f)) < 30.0f);
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 A = at(k ? Role::RightArm : Role::LeftArm), E = at(k ? Role::RightForeArm : Role::LeftForeArm), W = at(k ? Role::RightHand : Role::LeftHand), K = P[size_t(w.sk.find(std::string(k ? "Right" : "Left") + "HandMiddle1"))], palm = glm::mix(W, K, 0.8f);
            const glm::vec3 oA = at(k ? Role::LeftArm : Role::RightArm), oE = at(k ? Role::LeftForeArm : Role::RightForeArm), oW = at(k ? Role::LeftHand : Role::RightHand);
            const float elbow = D * std::acos(std::clamp(glm::dot(glm::normalize(E - A), glm::normalize(W - E)), -1.0f, 1.0f)), wrist = D * std::acos(std::clamp(glm::dot(glm::normalize(W - E), glm::normalize(K - W)), -1.0f, 1.0f));
            CHECK(elbow < 150.0f); CHECK(wrist < 62.0f); most("wrist", wrist);
            const st::Arm a = p.arm[k]; const float out = o.hull.ok ? outside(w, o, P, R, palm) : 0.05f; const float sx = k ? 1.0f : -1.0f;
            switch (a) {
            case st::Arm::Hang: {      // by the thigh, hardly bent, the elbow not out: real arms hang 3 - 9 degrees from the trunk
                CHECK(elbow > 4.0f); CHECK(elbow < 42.0f); const glm::vec3 u = glm::normalize(E - A); CHECK(D * std::asin(std::clamp(sx * u.x, -1.0f, 1.0f)) < 26.0f); most("hang out", D * std::asin(std::clamp(sx * u.x, -1.0f, 1.0f))); CHECK(out > 0.0f); most("hang gap", 100.0f * out); break; }
            case st::Arm::Hip: case st::Arm::HipBack: CHECK(out > -0.005f); CHECK(out < 0.065f); most("hip gap", 100.0f * out); CHECK(sx * (E.x - at(Role::Hips).x) > 0.20f); break;
            case st::Arm::Over: CHECK(to_bone(palm, oA, oE) < 0.095f); most("over", 100.0f * to_bone(palm, oA, oE)); break;
            case st::Arm::HoldArm: CHECK(to_bone(palm, oA, oE) < 0.095f); break;
            case st::Arm::HoldElbow: CHECK(to_bone(palm, oE, oW) < 0.095f); break;
            case st::Arm::Prop: CHECK(glm::length(palm - oE) < 0.11f); most("prop", 100.0f * glm::length(palm - oE)); CHECK(palm.y < oE.y + 0.02f); break;
            case st::Arm::Chin: CHECK(glm::length(palm - at(Role::Head)) < 0.20f); break;
            case st::Arm::Behind: CHECK(glm::length(W - oW) < 0.17f); CHECK(W.z > at(Role::Hips).z + 0.03f); break;
            case st::Arm::Low: case st::Arm::Belly: case st::Arm::LowHold: { const glm::vec3 oK = P[size_t(w.sk.find(std::string(k ? "Left" : "Right") + "HandMiddle1"))]; const float on_it = std::min({ to_bone(K, oW, oK), to_bone(oK, W, K), to_bone(K, glm::mix(oE, oW, 0.7f), oW), to_bone(oK, glm::mix(E, W, 0.7f), W) });      // (hand on hand, or round the wrist)
                CHECK(on_it < 0.075f); most("hand on hand", 100.0f * on_it); CHECK(glm::length(W - oW) < 0.24f); } CHECK(W.z < at(Role::Hips).z - 0.05f); CHECK(out > -0.005f); break;
            case st::Arm::Vest: case st::Arm::Strap: { CHECK(out > -0.03f); CHECK(out < 0.10f); CHECK(W.y < A.y); CHECK(sx * (W.x - at(Role::Hips).x) > 0.06f);
                const glm::vec3 u = glm::normalize(E - A); const float aside = D * std::asin(std::clamp(sx * u.x, -1.0f, 1.0f)); CHECK(u.y < -0.62f); CHECK(aside < 48.0f); most("vest aside", aside); } break;      // (film: about 30)
            case st::Arm::Flat: case st::Arm::Under: CHECK(out > -0.02f); CHECK(out < 0.10f); break;
            default: break;
            }
        }
    }
    // (people: 17 cm between the heels, 7 degrees out, four in five on one leg - docs/animation/standing.md)
    INFO("apart " << 100.0 * wide / share << " cm, toes " << D * toes / share << " deg, on one leg " << double(one_leg) / double(all)); for (const auto& [k, v] : worst) UNSCOPED_INFO(k << " " << v);
    CHECK(wide / share > 0.14); CHECK(wide / share < 0.21); CHECK(D * toes / share > 4.0); CHECK(D * toes / share < 13.0); CHECK(double(one_leg) / double(all) > 0.6); CHECK(double(one_leg) / double(all) < 0.9);
}

TEST_CASE("the fingers of a hand at rest are curled as people's are, and lie together", "[anim][stance][hands]") {
    for (int a = 0; a < st::kArms; ++a) for (uint32_t who = 0; who < 60; ++who) for (int side = 0; side < 2; ++side) {
        const HandPose p = st::fingers(st::Arm(a), who, side, 1.7f * float(who));
        for (int f = 0; f < 4; ++f) { CHECK(p.curl[f][0] > -0.15f); CHECK(p.curl[f][1] > 0.0f); CHECK(p.curl[f][0] < 1.4f); CHECK(p.curl[f][1] < 1.5f); CHECK(p.curl[f][2] < p.curl[f][1] + 0.12f); }
        CHECK(p.spread[0] < -0.05f); CHECK(p.spread[3] < -0.05f);      // (the skeleton's own rest fans them 33 degrees)
    }
}

TEST_CASE("from every posture to the next by stepping: no foot slides, nothing jumps", "[anim][stance]") {
    const World& w = world(); REQUIRE(w.ok); const One& o = w.bodies[0]; const st::Body b = w.body(o); float fastest = 0.0f, longest = 0.0f, drift = 0.0f; int steps = 0, still = 0;
    for (size_t i = 0; i < w.rows; ++i) for (int k = 1; k <= 5; ++k) {
        const size_t j = (i + size_t(k) * 13u) % w.rows; const uint32_t who = uint32_t(i * 31u + size_t(k)); INFO(w.table.rows[i].name << " -> " << w.table.rows[j].name);
        st::Change c; st::solve(b, w.table.rows[i], (who & 1u) != 0, st::own_of(who), nullptr, c.from); st::solve(b, w.table.rows[j], (who & 2u) != 0, st::own_of(who), nullptr, c.to); REQUIRE(c.from.ok); REQUIRE(c.to.ok);
        c.from_r = c.from.local[size_t(w.rig[Role::Hips])].r; c.to_r = c.to.local[size_t(w.rig[Role::Hips])].r; c.plan(b, who);
        CHECK(c.takes > 0.3f); CHECK(c.takes < 4.5f); longest = std::max(longest, c.takes); steps += c.foot[0].on + c.foot[1].on; still += !c.foot[0].on && !c.foot[1].on;
        std::vector<Transform> L; std::vector<glm::vec3> P, was; std::vector<glm::quat> R; const float dt = 1.0f / 60.0f;
        for (float t = 0.0f; t < c.takes + 0.1f; t += dt) {
            c.at(b, t, glm::vec3(0.0f), L); w.fk(o, L, P, R);
            const float up[2] = { c.feet_up(0, t), c.feet_up(1, t) }; CHECK((up[0] < 1e-4f || up[1] < 1e-4f));      // (never both off the ground)
            if (!was.empty()) for (int s = 0; s < 2; ++s) {
                const size_t f = size_t(w.rig[s ? Role::RightFoot : Role::LeftFoot]), h = size_t(w.rig[s ? Role::RightHand : Role::LeftHand]);
                if (up[s] < 1e-5f && c.feet_up(s, t - dt) < 1e-5f) { drift = std::max(drift, glm::length(P[f] - was[f])); CHECK(glm::length(P[f] - was[f]) < 0.002f); }
                const float v = glm::length(P[h] - was[h]) / dt; fastest = std::max(fastest, v); CHECK(v < 2.6f);
            }
            if (!was.empty()) { const size_t h = size_t(w.rig[Role::Hips]); CHECK(glm::length(P[h] - was[h]) / dt < 0.75f); }
            was = P;
        }
    }
    INFO("fastest hand " << fastest << " m/s, longest " << longest << " s, a foot on the ground moves " << 1000.0f * drift << " mm in a frame, " << steps << " steps, " << still << " without one"); CHECK(steps > 100); CHECK(fastest > 0.5f);
}

TEST_CASE("idle hands take a wrist, an elbow, each other: the feet stay, and now and then", "[anim][stance][standlife][hands]") {
    const World& w = world(); REQUIRE(w.ok); namespace sl = npc::standlife; st::Table t = w.table; const size_t n = sl::with_talk(t); const sl::Visits v = sl::with_visits(t, n); int rows = 0;
    const One& o = w.bodies[1]; const st::Body b = w.body(o);
    for (size_t i = 0; i < n; ++i) {
        const st::Stance& r = t.rows[i]; const bool free = r.arm_on == st::Arm::Hang && r.arm_off == st::Arm::Hang && !(r.who & st::kPhone); CHECK((v.row[i] >= 0) == free); if (!free) continue;
        for (int k = 0; k < sl::kVisits - 1; ++k) for (int left = 0; left < 2; ++left) {
            const st::Stance& s = t.rows[size_t(v.row[i] + k)]; INFO(s.name); ++rows; REQUIRE(s.stir != st::Stir::None); CHECK((s.who & st::kTidy) == (r.who & st::kTidy));
            for (int back = 0; back < 2; ++back) {      // (there and back again: not a step)
                st::Change c; st::solve(b, back ? s : r, left != 0, st::own_of(7u), nullptr, c.from); st::solve(b, back ? r : s, left != 0, st::own_of(7u), nullptr, c.to); c.plan(b, 7u);
                CHECK(!c.foot[0].on); CHECK(!c.foot[1].on); CHECK(c.takes < 2.4f); CHECK(glm::length(c.to.hips - c.from.hips) < 0.02f);
            }
        }
    }
    CHECK(rows >= 50);
    for (const st::Stir s : { st::Stir::Tug, st::Stir::Rub, st::Stir::Thumb }) {      // (small, slow, and it begins and ends at rest)
        st::Stirred was; float most = 0.0f, quick = 0.0f; for (float x = 0.0f; x < 9.0f; x += 1.0f / 60.0f) { const st::Stirred a = st::stirred(s, x); most = std::max(most, std::abs(a.along) + std::abs(a.thumb)); quick = std::max(quick, 60.0f * std::abs(a.along - was.along)); was = a; }
        CHECK(most > 0.01f); CHECK(most < 0.15f); CHECK(quick < 0.16f); CHECK(std::abs(st::stirred(s, 0.0f).along) < 1e-6f); CHECK(std::abs(st::stirred(s, 8.0f).along) < 1e-4f);
    }
    for (const bool listens : { false, true }) { int on = 0, all = 0, kinds[sl::kVisits]{}; for (uint32_t who = 1; who < 300; ++who) for (double s = 0.0; s < 400.0; s += 0.5) { const sl::Visit k = sl::visit_at(who, s, who % 3 == 0, listens); ++all; on += k != sl::kNoVisit; ++kinds[k]; if (who % 3 == 0) CHECK(k != sl::kElbow); }
        INFO(double(on) / all); CHECK(double(on) / all > 0.05); CHECK(double(on) / all < 0.18); for (int k : kinds) CHECK(k > 0); }
}

TEST_CASE("who waits takes another posture about twice a minute, from his own few", "[anim][stance][standlife]") {
    const World& w = world(); REQUIRE(w.ok); namespace sl = npc::standlife; st::Table t = w.table; const size_t n = sl::with_talk(t); REQUIRE(t.rows.size() == 2 * n);
    std::set<int> seen; double held = 0.0, one_leg = 0.0, all = 0.0; int changes = 0, same = 0;
    for (uint32_t who = 1; who < 400; ++who) {
        sl::Ask a; a.who = who; a.woman = who % 2 == 0; a.old = who % 7 == 0; a.pockets = !a.woman; sl::Pick was; double since = -1.0; std::set<int> own;
        for (double s = 0.0; s < 600.0; s += 0.5) {
            a.clock = s; a.phone = sl::reads_phone(who, s, a.old); const sl::Pick p = sl::pick(t, n, a); REQUIRE(p.row >= 0); REQUIRE(size_t(p.row) < n); const st::Stance& r = t.rows[size_t(p.row)];
            CHECK((r.who & st::kCasual)); CHECK(((r.who & st::kPhone) != 0) == a.phone); if (!a.pockets) CHECK(!(r.who & st::kPockets));
            all += 1.0; one_leg += r.on > 0.5f; seen.insert(p.row); own.insert(p.row);
            if (p.row != was.row || p.left != was.left) { if (since > 0.0 && was.row >= 0) { held += s - since; ++changes; CHECK(s - since > 3.0); } since = s; } else if (p.spell != was.spell) ++same;
            was = p;
        }
        CHECK(own.size() >= 4);
    }
    INFO(seen.size() << " postures seen, held " << held / changes << " s, on one leg " << one_leg / all << ", the same again " << same); CHECK(seen.size() >= 50);
    CHECK(held / changes > 20.0); CHECK(held / changes < 45.0); CHECK(one_leg / all > 0.6); CHECK(one_leg / all < 0.92);
    // in uniform: tidy, and never a hand in a pocket or on a hip
    for (uint32_t who = 1; who < 200; ++who) for (double s = 0.0; s < 300.0; s += 5.0) {
        sl::Ask a; a.who = who; a.clock = s; a.tidy = true; const sl::Pick p = sl::pick(t, n, a); REQUIRE(p.row >= 0); const st::Stance& r = t.rows[size_t(p.row)]; CHECK((r.who & st::kTidy));
        for (const st::Arm x : { r.arm_on, r.arm_off }) CHECK((x != st::Arm::Pocket && x != st::Arm::PocketThumb && x != st::Arm::Hook && x != st::Arm::Hip && x != st::Arm::BackPocket && x != st::Arm::Chin));
    }
    // a soldier in his vest: nothing across the pouches, and the hands on the vest now and then; nobody else has one to hold
    int on_vest = 0; for (uint32_t who = 1; who < 200; ++who) for (double s = 0.0; s < 300.0; s += 15.0) {
        sl::Ask a; a.who = who; a.clock = s; a.tidy = a.kit = true; const sl::Pick p = sl::pick(t, n, a); REQUIRE(p.row >= 0); const st::Stance& r = t.rows[size_t(p.row)];
        for (const st::Arm x : { r.arm_on, r.arm_off }) CHECK((x == st::Arm::Hang || x == st::Arm::Behind || x == st::Arm::Low || x == st::Arm::LowHold || x == st::Arm::Belly || x == st::Arm::Vest || x == st::Arm::Strap));
        on_vest += r.arm_off == st::Arm::Vest || r.arm_off == st::Arm::Strap; a.kit = false; const sl::Pick q = sl::pick(t, n, a); CHECK(!(t.rows[size_t(q.row)].who & st::kKit));
    }
    CHECK(on_vest > 200);
    // a cup in the right hand: that arm is free
    for (uint32_t who = 1; who < 100; ++who) { sl::Ask a; a.who = who; a.busy = 2; const sl::Pick p = sl::pick(t, n, a); if (p.row >= 0) CHECK(sl::arm_of(t.rows[size_t(p.row)], p.left, 1) == st::Arm::Hang); }
}
