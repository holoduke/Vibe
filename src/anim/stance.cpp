// A posture worked out on one body: stance.h says what and why.
#include "anim/stance.h"

#include "anim/live_hands.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>

namespace vibe::anim::stance {
namespace {
using glm::mat3; using glm::quat; using glm::vec3;
constexpr float kDeg = 0.017453293f;
const vec3 kUp(0.0f, 1.0f, 0.0f);

quat turn(float a, vec3 axis) { return glm::angleAxis(a, axis); }
quat rx(float a) { return turn(a, vec3(1.0f, 0.0f, 0.0f)); }
quat ry(float a) { return turn(a, vec3(0.0f, 1.0f, 0.0f)); }
quat rz(float a) { return turn(a, vec3(0.0f, 0.0f, 1.0f)); }
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
vec3 unit(vec3 v, vec3 other = vec3(0.0f, -1.0f, 0.0f)) { const float l = glm::length(v); return l > 1e-5f ? v / l : other; }
vec3 square(vec3 v, vec3 to, vec3 other) { const vec3 r = v - to * glm::dot(v, to); return glm::dot(r, r) > 1e-8f ? glm::normalize(r) : unit(other - to * glm::dot(other, to), vec3(1.0f, 0.0f, 0.0f)); }
// the frame whose first axis is a and whose second is the part of b square to it
mat3 frame(vec3 a, vec3 b) { const vec3 u = unit(a), v = square(b, u, vec3(0.0f, 0.0f, 1.0f)); return mat3(u, v, glm::cross(u, v)); }
quat carry(const mat3& from, const mat3& to) { return glm::normalize(glm::quat_cast(to * glm::transpose(from))); }

struct Joints { int hips, spine[3], neck, head, clav[2], arm[2], fore[2], hand[2], thigh[2], shin[2], foot[2], toe[2]; bool ok; };
Joints joints_of(const Rig& r) {
    using R = Role;
    Joints j{ r[R::Hips], { r[R::Spine], r[R::Spine1], r[R::Spine2] }, r[R::Neck], r[R::Head], { r[R::LeftShoulder], r[R::RightShoulder] }, { r[R::LeftArm], r[R::RightArm] },
              { r[R::LeftForeArm], r[R::RightForeArm] }, { r[R::LeftHand], r[R::RightHand] }, { r[R::LeftUpLeg], r[R::RightUpLeg] }, { r[R::LeftLeg], r[R::RightLeg] }, { r[R::LeftFoot], r[R::RightFoot] }, { r[R::LeftToe], r[R::RightToe] }, true };
    for (int k : { j.hips, j.spine[0], j.spine[1], j.spine[2], j.neck, j.head, j.clav[0], j.clav[1], j.arm[0], j.arm[1], j.fore[0], j.fore[1], j.hand[0], j.hand[1], j.thigh[0], j.thigh[1], j.shin[0], j.shin[1], j.foot[0], j.foot[1], j.toe[0], j.toe[1] }) j.ok = j.ok && k >= 0;
    return j;
}
// a hand at rest: wrist to knuckles, out of the palm, how long
struct HandRest { vec3 a, n; float palm; };
HandRest hand_rest(const SkeletonDef& sk, std::span<const vec3> g, int hand, int side) {
    vec3 k[4]{}; int n = 0; const char* f[4] = { "HandIndex1", "HandMiddle1", "HandRing1", "HandPinky1" };
    for (const char* x : f) if (const int j = sk.find(std::string(side ? "Right" : "Left") + x); j >= 0 && size_t(j) < g.size()) k[n++] = g[size_t(j)];
    HandRest h{ vec3(side ? 0.45f : -0.45f, -0.53f, -0.72f), vec3(side ? -0.76f : 0.76f, -0.65f, 0.0f), 0.085f };
    if (n < 4) { h.a = glm::normalize(h.a); h.n = square(h.n, h.a, kUp); return h; }
    const vec3 a = 0.25f * (k[0] + k[1] + k[2] + k[3]) - g[size_t(hand)];
    h.palm = glm::length(a); h.a = unit(a);
    h.n = unit(glm::cross(h.a, k[0] - k[3])); if (glm::dot(h.n, vec3(side ? -0.76f : 0.76f, -0.65f, 0.0f)) < 0.0f) h.n = -h.n;
    return h;
}
constexpr float kSkin = 0.018f;      // the palm's skin, from the line wrist - knuckles
constexpr float kBack = 0.014f;      // the back of the hand's

struct Solver {
    const Body& b; const SkeletonDef& sk; const Joints J; std::span<const vec3> g; size_t n;
    std::vector<quat>& L; std::vector<quat>& R; std::vector<vec3>& P;
    vec3 hips_d{0.0f};
    HandRest H[2];
    limb::Shape shape[limb::kMaxParts]; int shapes = 0;

    void fk() {
        for (size_t j = 0; j < n; ++j) {
            const int p = sk.parents[j];
            if (p < 0) { R[j] = L[j]; P[j] = g[j]; continue; }
            R[j] = R[size_t(p)] * L[j]; P[j] = P[size_t(p)] + R[size_t(p)] * (g[j] - g[size_t(p)]);
            if (int(j) == J.hips) P[j] += hips_d;
        }
    }
    // (a joint's turn in the model's frame; the parent's must be right already)
    void put(int j, const quat& r) { const int p = sk.parents[size_t(j)]; L[size_t(j)] = glm::normalize((p >= 0 ? glm::inverse(R[size_t(p)]) : quat(1.0f, 0.0f, 0.0f, 0.0f)) * r); R[size_t(j)] = r; }
    void down(int from) {      // (everything under `from` after its turn changed)
        for (size_t j = size_t(from) + 1; j < n; ++j) {
            const int p = sk.parents[j]; if (p < from) continue;
            int a = p; while (a > from) a = sk.parents[size_t(a)];
            if (a != from) continue;
            R[j] = R[size_t(p)] * L[j]; P[j] = P[size_t(p)] + R[size_t(p)] * (g[j] - g[size_t(p)]);
        }
    }
    // the flesh where the body is now: the trunk's three slabs and the thighs
    void flesh() {
        shapes = 0;
        if (b.flesh && b.flesh->ok) {
            for (int i = 0; i < b.flesh->parts; ++i) {
                const int j = b.flesh->bone[i]; const auto gr = b.flesh->group[i];
                const bool thigh = j == J.thigh[0] || j == J.thigh[1];
                if (gr != limb::Group::Trunk && !thigh) continue;
                limb::Shape s = b.flesh->rest[i]; s.c = P[size_t(j)] + R[size_t(j)] * (s.c - g[size_t(j)]); for (auto& u : s.u) u = R[size_t(j)] * u;
                if (!thigh && !(b.hull && b.hull->ok)) { s.r *= 1.09f; for (float& h : s.h) h *= 1.09f; }      // (the guard's shapes lie a little inside the skin: limb_guard.h BodySpec::inside)
                shape[shapes++] = s;
            }
            return;
        }
        const auto slab = [&](int j, float y0, float y1, float half, float deep, float z) {
            limb::Shape s; const mat3 M = glm::mat3_cast(R[size_t(j)]); s.r = deep; s.h[0] = half - deep; s.h[1] = 0.5f * (y1 - y0); s.h[2] = 0.0f;
            s.c = P[size_t(j)] + M * vec3(0.0f, 0.5f * (y0 + y1), z); for (int k = 0; k < 3; ++k) s.u[k] = M[k]; shape[shapes++] = s;
        };
        const float k = glm::length(g[size_t(J.spine[2])] - g[size_t(J.hips)]) / 0.27f;
        slab(J.hips, -0.05f * k, 0.09f * k, 0.170f, 0.110f, 0.01f); slab(J.spine[0], 0.0f, 0.16f * k, 0.150f, 0.105f, 0.0f); slab(J.spine[2], 0.0f, 0.20f * k, 0.165f, 0.115f, 0.01f);
        for (int s = 0; s < 2; ++s) shape[shapes++] = limb::capsule(P[size_t(J.thigh[s])], P[size_t(J.shin[s])], 0.078f);
    }
    // (how far p is out of the clothes: each height of the trunk goes with its own bone)
    float cloth(vec3 p) const {
        if (!b.hull || !b.hull->ok) return 1e9f;
        const Hull& h = *b.hull; const int band[4] = { J.hips, J.spine[0], J.spine[1], J.spine[2] }; float best = 1e9f;
        for (int i = 0; i < 4; ++i) {
            const int j = band[i]; const vec3 q = g[size_t(j)] + glm::inverse(R[size_t(j)]) * (p - P[size_t(j)]);
            const float lo = i ? g[size_t(j)].y : h.y0, hi = i < 3 ? g[size_t(band[i + 1])].y : h.y0 + float(Hull::kHigh - 1) * Hull::kStep;
            if (q.y < lo - 0.015f || q.y > hi + 0.015f) continue;
            const float x = q.x - h.x, z = h.z - q.z, r = std::sqrt(x * x + z * z); float a = std::atan2(z, x) / 6.2831853f; a = (a - std::floor(a)) * float(Hull::kRound);
            const float y = std::clamp((q.y - h.y0) / Hull::kStep, 0.0f, float(Hull::kHigh - 1) - 0.001f); const int y0 = int(y), a0 = int(a) % Hull::kRound, a1 = (a0 + 1) % Hull::kRound; const float fy = y - float(y0), fa = a - std::floor(a);
            const float R0 = glm::mix(h.r[y0][a0], h.r[y0][a1], fa), R1 = glm::mix(h.r[y0 + 1][a0], h.r[y0 + 1][a1], fa), at = glm::mix(R0, R1, fy);
            if (at > 0.01f) best = std::min(best, r - at);
        }
        return best;
    }
    float off(vec3 p, vec3& way) const {
        float d = 1e9f; for (int i = 0; i < shapes; ++i) { vec3 w; const float x = limb::distance(shape[i], p, w); if (x < d) { d = x; way = w; } }
        if (const float c = cloth(p); c < d) {
            d = c; constexpr float e = 0.012f;
            const vec3 s(cloth(p + vec3(e, 0.0f, 0.0f)) - cloth(p - vec3(e, 0.0f, 0.0f)), 0.5f * (cloth(p + vec3(0.0f, e, 0.0f)) - cloth(p - vec3(0.0f, e, 0.0f))), cloth(p + vec3(0.0f, 0.0f, e)) - cloth(p - vec3(0.0f, 0.0f, e)));
            if (glm::dot(s, s) < 1.0f && glm::dot(s, s) > 1e-10f) way = glm::normalize(s);
        }
        return d;
    }
    // the skin met by somebody who comes toward `from` out of the direction `dir`
    struct Skin { vec3 p, n; };
    Skin skin(vec3 from, vec3 dir) const {
        dir = unit(dir); float t = 0.55f; vec3 w = dir;
        for (int i = 0; i < 28 && t > 0.0f; ++i) { const float d = off(from + dir * t, w); if (d < 0.0008f) break; t -= 0.9f * d; }
        const float give = b.hull && b.hull->ok ? 0.001f : 0.006f;      // (without its clothes: a shirt's worth)
        return { from + dir * std::max(t, 0.0f) + w * give, w };
    }

    // ---- an arm to a wrist ----
    // `pole`: the way the elbow points. The elbow is a hinge; the hand's roll is shared with the forearm.
    vec3 elbow_at(int s, vec3 wrist, vec3 pole) const {
        const vec3 S = P[size_t(J.arm[s])]; const float a = glm::length(g[size_t(J.fore[s])] - g[size_t(J.arm[s])]), c = glm::length(g[size_t(J.hand[s])] - g[size_t(J.fore[s])]);
        const vec3 d = wrist - S; const float far = std::clamp(glm::length(d), std::abs(a - c) + 0.01f, (a + c) * 0.996f); const vec3 dir = unit(d);
        const float ca = std::clamp((a * a + far * far - c * c) / (2.0f * a * far), -1.0f, 1.0f);
        return S + dir * (a * ca) + square(pole, dir, vec3(0.0f, 0.0f, 1.0f)) * (a * std::sqrt(std::max(0.0f, 1.0f - ca * ca)));
    }
    float room = 1.0f;      // (how much of an arm's own thickness it keeps off the trunk: folded arms are pressed to it)
    void arm(int s, vec3 wrist, vec3 pole, const quat& hand, bool clear = true) {
        const vec3 S = P[size_t(J.arm[s])];
        const float c = glm::length(g[size_t(J.hand[s])] - g[size_t(J.fore[s])]);
        if (clear) {      // (the elbow swung round the line shoulder - wrist until the upper arm and the forearm are out of the trunk, no further than it must)
            const vec3 dir = unit(wrist - S); float best = 1e9f; vec3 way = pole;
            for (int k = 0; k < 15; ++k) {
                const float a = float((k + 1) / 2) * (k & 1 ? 1.0f : -1.0f) * 9.0f * kDeg;
                const vec3 q = turn(a, dir) * square(pole, dir, vec3(0.0f, 0.0f, 1.0f)), E = elbow_at(s, wrist, q); vec3 w;
                float in = 0.0f;
                for (const float t : { 0.55f, 0.8f, 1.0f }) in += std::max(0.0f, 0.046f * room - off(glm::mix(S, E, t), w));
                for (const float t : { 0.3f, 0.6f }) in += std::max(0.0f, 0.034f * room - off(glm::mix(E, wrist, t), w));
                const float cost = std::abs(a) * 0.05f + in; if (cost < best) { best = cost; way = q; }
            }
            pole = way;
        }
        const vec3 E = elbow_at(s, wrist, pole); const vec3 W = E + unit(wrist - E) * c;
        const vec3 u0 = g[size_t(J.fore[s])] - g[size_t(J.arm[s])], f0 = g[size_t(J.hand[s])] - g[size_t(J.fore[s])], h0 = glm::cross(u0, f0);
        const vec3 u1 = E - S, f1 = W - E, h1 = -glm::cross(u1, square(pole, unit(wrist - S), vec3(0.0f, 0.0f, 1.0f)));
        put(J.arm[s], carry(frame(u0, h0), frame(u1, h1)));
        const quat F = carry(frame(f0, h0), frame(f1, h1));
        // (the roll between that forearm and the hand, about the forearm)
        quat q = glm::normalize(glm::inverse(F) * hand); if (q.w < 0.0f) q = -q;
        const vec3 ax = unit(f0); float roll = 2.0f * std::atan2(glm::dot(vec3(q.x, q.y, q.z), ax), q.w); roll = std::clamp(roll, -2.2f, 2.2f);
        P[size_t(J.fore[s])] = E; put(J.fore[s], glm::normalize(F * turn(0.6f * roll, ax)));
        P[size_t(J.hand[s])] = W; put(J.hand[s], hand);
        down(J.arm[s]);
    }
    quat hand_turn(int s, vec3 fingers, vec3 palm) const { return carry(frame(H[s].a, H[s].n), frame(fingers, palm)); }
    vec3 wrist_of(int s, vec3 centre, const quat& r) const { return centre - r * (0.72f * H[s].palm * H[s].a); }
    // The palm's middle at `centre` (on the line wrist - knuckles), the fingers as near `want` as the wrist allows.
    void lay(int s, vec3 centre, vec3 want, vec3 palm, vec3 pole, bool clear = true, float bend_most = 42.0f, float aside_most = 24.0f) {
        vec3 f = square(want, unit(palm), want); palm = unit(palm);
        for (int i = 0; i < 4; ++i) {
            const quat r = hand_turn(s, f, palm); const vec3 w = wrist_of(s, centre, r), fore = unit(w - elbow_at(s, w, pole));
            // (the wrist's bend: out of the palm's plane, and in it)
            const vec3 side = glm::cross(palm, f);
            const float flex = std::atan2(glm::dot(fore, palm), std::max(glm::dot(fore, f), 0.05f)), aside = std::atan2(glm::dot(fore, side), std::max(glm::dot(fore, f), 0.05f));
            const float df = flex - std::clamp(flex, -bend_most * kDeg, bend_most * kDeg), da = aside - std::clamp(aside, -aside_most * kDeg, aside_most * kDeg);
            if (std::abs(df) < 0.01f && std::abs(da) < 0.01f) break;
            const quat t = turn(-df, side) * turn(da, palm); f = unit(t * f); palm = unit(t * palm);
        }
        arm(s, wrist_of(s, centre, hand_turn(s, f, palm)), pole, hand_turn(s, f, palm), clear);
        // (the elbow went aside to clear the trunk, and took the forearm with it: what the wrist then has too much is given back by the hand)
        for (int i = 0; i < 3 && clear; ++i) {
            const vec3 fore = unit(P[size_t(J.hand[s])] - P[size_t(J.fore[s])]); const float all = std::acos(std::clamp(glm::dot(fore, f), -1.0f, 1.0f)), most = (bend_most + 12.0f) * kDeg; if (all < most) break;
            const quat t = turn(all - most + 0.03f, unit(glm::cross(f, fore))); f = unit(t * f); palm = unit(t * palm);
            arm(s, wrist_of(s, centre, hand_turn(s, f, palm)), pole, hand_turn(s, f, palm), clear);
        }
    }
};

// where the mass is: shares of the body and where each lies on its bone (Winter's table, rounded)
vec3 centre_of_mass(const Solver& S) {
    const auto& J = S.J; const auto& P = S.P; vec3 m(0.0f);
    m += 0.497f * glm::mix(P[size_t(J.hips)], P[size_t(J.neck)], 0.50f) + 0.081f * (P[size_t(J.head)] + S.R[size_t(J.head)] * vec3(0.0f, 0.06f, -0.01f));
    for (int s = 0; s < 2; ++s) {
        m += 0.028f * glm::mix(P[size_t(J.arm[s])], P[size_t(J.fore[s])], 0.44f) + 0.022f * glm::mix(P[size_t(J.fore[s])], P[size_t(J.hand[s])], 0.68f);
        m += 0.100f * glm::mix(P[size_t(J.thigh[s])], P[size_t(J.shin[s])], 0.43f) + 0.0465f * glm::mix(P[size_t(J.shin[s])], P[size_t(J.foot[s])], 0.43f) + 0.0145f * glm::mix(P[size_t(J.foot[s])], P[size_t(J.toe[s])], 0.5f);
    }
    return m;
}
quat foot_turn(float yaw, float pitch) { return ry(-yaw) * rx(-pitch); }

void leg(Solver& S, int s, vec3 ankle, float yaw, float pitch) {
    const auto& J = S.J; const auto& g = S.g;
    const vec3 A = S.P[size_t(J.thigh[s])]; const float a = glm::length(g[size_t(J.shin[s])] - g[size_t(J.thigh[s])]), c = glm::length(g[size_t(J.foot[s])] - g[size_t(J.shin[s])]);
    const vec3 d = ankle - A; const float far = std::clamp(glm::length(d), std::abs(a - c) + 0.01f, (a + c) * 0.9992f); const vec3 dir = unit(d);
    const float ca = std::clamp((a * a + far * far - c * c) / (2.0f * a * far), -1.0f, 1.0f);
    // (the knee goes the way the foot points, a little less far round)
    const vec3 pole = square(vec3(std::sin(0.8f * yaw), 0.0f, -std::cos(0.8f * yaw)), dir, vec3(0.0f, 0.0f, -1.0f));
    const vec3 K = A + dir * (a * ca) + pole * (a * std::sqrt(std::max(0.0f, 1.0f - ca * ca))), F = K + unit(ankle - K) * c;
    const vec3 u0 = g[size_t(J.shin[s])] - g[size_t(J.thigh[s])], f0 = g[size_t(J.foot[s])] - g[size_t(J.shin[s])], ahead(0.0f, 0.0f, -1.0f);
    S.put(J.thigh[s], carry(frame(u0, ahead), frame(K - A, pole))); S.P[size_t(J.shin[s])] = K;
    S.put(J.shin[s], carry(frame(f0, ahead), frame(F - K, pole))); S.P[size_t(J.foot[s])] = F;
    S.put(J.foot[s], foot_turn(yaw, pitch));
    // (the heel up, the toes stay flat)
    S.down(J.foot[s]);
    if (pitch != 0.0f) { S.put(J.toe[s], ry(-yaw)); S.down(J.toe[s]); }
}
}  // namespace

const char* name_of(Arm a) {
    static constexpr const char* k[kArms] = { "hang", "clip", "pocket", "pocket_thumb", "hook", "hip", "hip_back", "back_pocket", "behind", "low", "low_hold", "belly", "under", "over", "hold_elbow", "hold_arm", "chin", "prop", "flat", "vest", "strap" };
    return int(a) < kArms ? k[int(a)] : "?";
}
Anchor anchor_of(Arm a) {
    switch (a) {
    case Arm::Hang: case Arm::Clip: return Anchor::None;
    case Arm::Pocket: case Arm::PocketThumb: case Arm::Hook: case Arm::Hip: case Arm::HipBack: case Arm::BackPocket: case Arm::Behind: case Arm::Low: case Arm::LowHold: return Anchor::Pelvis;
    case Arm::Chin: return Anchor::Head;
    default: return Anchor::Chest;
    }
}
int Table::find(std::string_view name) const { for (size_t i = 0; i < rows.size(); ++i) if (rows[i].name == name) return int(i); return -1; }

Own own_of(uint32_t who) {
    const auto pm = [&](uint32_t k) { return hand_hash(who, k) + hand_hash(who, k + 50u) - 1.0f; };      // (-1 .. 1, mostly near the middle)
    Own o;
    o.apart = 0.045f * pm(701u); o.toe_l = 5.5f * kDeg * pm(702u); o.toe_r = 5.5f * kDeg * pm(703u); o.out = 2.5f * kDeg * pm(704u); o.bend = 2.0f * kDeg * pm(705u);
    o.slouch = 5.0f * kDeg * pm(706u); o.tilt = 1.8f * kDeg * pm(707u); o.yaw = 3.0f * kDeg * pm(708u); o.elbow = 5.0f * kDeg * pm(709u);
    return o;
}

void solve(const Body& b, const Stance& s, bool left, const Own& own, const std::vector<Transform>* clip, Posed& out) {
    out.ok = false;
    if (!b.skel || !b.rig) return;
    const SkeletonDef& sk = *b.skel; const size_t n = size_t(sk.size());
    const Joints J = joints_of(*b.rig); if (!J.ok) return;
    thread_local std::vector<quat> L, R; thread_local std::vector<vec3> P;
    L.assign(n, quat(1.0f, 0.0f, 0.0f, 0.0f)); R.resize(n); P.resize(n);
    const std::span<const vec3> g = b.rest.size() >= n ? b.rest : std::span<const vec3>(sk.rest_pos);
    Solver S{ b, sk, J, g, n, L, R, P };
    for (int i = 0; i < 2; ++i) S.H[i] = hand_rest(sk, g, J.hand[i], i);
    const float leg_len = glm::length(g[size_t(J.shin[1])] - g[size_t(J.thigh[1])]) + glm::length(g[size_t(J.foot[1])] - g[size_t(J.shin[1])]), size = leg_len / 0.90f;
    const int on = left ? 0 : 1, off = 1 - on; const float so = on ? 1.0f : -1.0f;      // (so: which way the carrying side lies)

    // ---- the feet ----
    const float apart = s.apart < 0.06f ? s.apart * size : std::max((s.apart + own.apart * std::min(1.0f, s.apart / 0.17f)) * size, 0.085f);
    const float yaw_of[2] = { on == 0 ? s.toe_on : s.toe_off, on == 1 ? s.toe_on : s.toe_off };
    out.yaw[0] = -(yaw_of[0] + own.toe_l); out.yaw[1] = yaw_of[1] + own.toe_r;
    const float back = 0.045f * size;      // (the ankles behind the middle of the body, over which the mass is)
    for (int k = 0; k < 2; ++k) {
        const float sx = k ? 1.0f : -1.0f;
        out.pitch[k] = k == off ? 0.62f * s.heel : 0.0f;
        out.ankle[k] = vec3(0.5f * apart * sx, g[size_t(J.foot[k])].y, back - (k == off ? s.ahead * size : 0.0f) + 0.25f * s.ahead * size);
        // (the heel raised turns the foot about its ball)
        if (out.pitch[k] > 0.0f) { const vec3 ball = g[size_t(J.toe[k])] - g[size_t(J.foot[k])]; out.ankle[k] += ry(-out.yaw[k]) * ball - foot_turn(out.yaw[k], out.pitch[k]) * ball; }
    }
    out.load[on] = 0.5f + 0.42f * s.on; out.load[off] = 1.0f - out.load[on];

    // ---- the trunk ----
    const float slouch = s.slouch + own.slouch;
    const quat hips_r = ry(-so * s.turn) * rz(so * s.hip) * rx(0.35f * s.lean);
    const quat chest_r = ry(so * 0.4f * s.turn) * rz(-so * (0.55f * s.hip + s.over)) * rx(s.lean);
    S.put(0, quat(1.0f, 0.0f, 0.0f, 0.0f));
    const auto trunk = [&] {
        R[size_t(J.hips)] = hips_r; L[size_t(J.hips)] = glm::normalize(glm::inverse(R[size_t(std::max(sk.parents[size_t(J.hips)], 0))]) * hips_r);
        quat at = hips_r; const float share[3] = { 0.35f, 0.70f, 1.0f }, round[3] = { 0.18f, 0.5f, 1.0f };
        for (int k = 0; k < 3; ++k) { const quat to = glm::slerp(hips_r, chest_r, share[k]) * rx(-slouch * round[k]); L[size_t(J.spine[k])] = glm::normalize(glm::inverse(at) * to); at = to; }
        // (the shoulders: up, forward; the one over the leg that carries hangs with the chest)
        for (int k = 0; k < 2; ++k) { const float sx = k ? 1.0f : -1.0f; L[size_t(J.clav[k])] = ry(sx * s.round) * rz(sx * s.shrug); }
        const quat head = ry(so * s.look_yaw - own.yaw) * rz(-so * s.tilt - own.tilt) * rx(s.look_pitch);      // (the free side: turned away from the carrying one)
        const quat neck = glm::slerp(at * rx(-0.35f * slouch), head, 0.45f);
        L[size_t(J.neck)] = glm::normalize(glm::inverse(at) * neck); L[size_t(J.head)] = glm::normalize(glm::inverse(neck) * head);
    };
    trunk();

    // ---- over the foot that carries ----
    const auto hips_high = [&] {      // (as high as the carrying leg allows with its knee bent `bend`)
        float y = 1e9f;
        for (int k = 0; k < 2; ++k) {
            const float a = glm::length(g[size_t(J.shin[k])] - g[size_t(J.thigh[k])]), c = glm::length(g[size_t(J.foot[k])] - g[size_t(J.shin[k])]);
            const float bend = k == on || s.on < 0.3f ? std::max(s.bend + own.bend, 0.02f) : 0.10f, far = std::sqrt(a * a + c * c + 2.0f * a * c * std::cos(bend));
            const vec3 hip = P[size_t(J.thigh[k])] - P[size_t(J.hips)]; const vec3 to = P[size_t(J.hips)] + hip - out.ankle[k];
            y = std::min(y, out.ankle[k].y + std::sqrt(std::max(far * far - to.x * to.x - to.z * to.z, 0.01f)) - hip.y);
        }
        return y - g[size_t(J.hips)].y;
    };
    vec3 over = glm::mix(0.5f * (out.ankle[0] + out.ankle[1]), out.ankle[on], 0.90f * s.on); over.z -= 0.045f * size;
    // (crossed ankles: both carry a little, between the two)
    const auto legs_now = [&] { for (int k = 0; k < 2; ++k) leg(S, k, out.ankle[k], out.yaw[k], out.pitch[k]); };
    const Arm want[2] = { on == 0 ? s.arm_on : s.arm_off, on == 1 ? s.arm_on : s.arm_off };
    const float more_out[2] = { on == 0 ? s.out_on : s.out_off, on == 1 ? s.out_on : s.out_off };

    // ---- the arms ----
    const auto hips_way = [&](int k, float o, float u, float f) { const float sx = k ? 1.0f : -1.0f; return hips_r * vec3(sx * o, u, -f); };
    const auto chest_way = [&](int k, float o, float u, float f) { const float sx = k ? 1.0f : -1.0f; return R[size_t(J.spine[2])] * vec3(sx * o, u, -f); };
    const auto pos = [&](int j) { return P[size_t(j)]; };
    const auto hang = [&](int k) {
        const float sx = k ? 1.0f : -1.0f, upper = glm::length(g[size_t(J.fore[k])] - g[size_t(J.arm[k])]), fore = glm::length(g[size_t(J.hand[k])] - g[size_t(J.fore[k])]);
        const Arm other = want[1 - k]; const bool held = other == Arm::HoldElbow || other == Arm::HoldArm;      // (an arm that is held comes to the hand that holds it)
        const vec3 A = pos(J.arm[k]); const float flex = (held ? 27.0f : 17.0f) * kDeg + own.elbow;
        vec3 W(0.0f), f(0.0f), pole(0.0f);
        for (int i = 0; i < 12; ++i) {      // (out from the body as far as its own hip and thigh ask)
            const float o = 5.0f * kDeg + own.out + more_out[k] + float(i) * 1.5f * kDeg, fw = (held ? 9.0f : 0.5f) * kDeg;
            const vec3 u = unit(vec3(sx * std::sin(o), -std::cos(o), -std::sin(fw)));
            f = unit(vec3(sx * std::sin(0.45f * o - 1.0f * kDeg), -std::cos(flex), -std::sin(flex)));
            const vec3 E = A + u * upper; W = E + f * fore; pole = vec3(0.15f * sx, 0.0f, 1.0f);
            vec3 w; const vec3 palm = W + f * (0.9f * S.H[k].palm);
            if (std::min(std::min(S.off(palm, w), S.off(W, w)), S.off(glm::mix(E, W, 0.5f), w) - 0.008f) > 0.026f) break;
        }
        // (the thumb ahead and a little in, the palm to the thigh and a little back; the hand in line with the forearm, hanging a little straighter)
        const vec3 palm = vec3(-sx * std::cos(14.0f * kDeg), 0.0f, std::sin(14.0f * kDeg)), fing = unit(f + vec3(0.0f, -0.30f, 0.06f));
        S.arm(k, W, pole, S.hand_turn(k, fing, palm), false);
    };
    const auto do_arm = [&](int k) {
        const int o = 1 - k; const Arm a = want[k];
        const float hj = 0.5f * (pos(J.thigh[0]).y + pos(J.thigh[1]).y), axis_z = pos(J.hips).z;
        const auto at_height = [&](float y) { const vec3 h = pos(J.hips), c = pos(J.spine[2]); const float t = (y - h.y) / std::max(c.y - h.y, 0.05f); vec3 p = h + (c - h) * std::clamp(t, -0.6f, 1.2f); p.y = y; (void)axis_z; return p; };
        const vec3 elbow_side = hips_way(k, 0.80f, 0.0f, -0.60f);
        switch (a) {
        case Arm::Pocket: case Arm::PocketThumb: {
            const auto m = S.skin(vec3(pos(J.thigh[k]).x, pos(J.thigh[k]).y - 0.115f * size, pos(J.thigh[k]).z), hips_way(k, 0.80f, 0.0f, 0.60f));
            const vec3 f = square(hips_way(k, -0.10f, -0.97f, 0.22f), m.n, vec3(0.0f, -1.0f, 0.0f));
            S.lay(k, m.p - m.n * 0.024f, unit(f - m.n * 0.16f), -m.n, elbow_side + hips_way(k, more_out[k], 0.0f, 0.0f), true, 30.0f, 22.0f);
            break; }
        case Arm::Hook: {
            const auto m = S.skin(vec3(pos(J.thigh[k]).x, pos(J.thigh[k]).y - 0.045f * size, pos(J.thigh[k]).z), hips_way(k, 0.62f, 0.0f, 0.78f));
            S.lay(k, m.p + m.n * (kSkin - 0.004f), hips_way(k, -0.26f, -0.96f, 0.0f), -m.n, elbow_side, true, 34.0f, 24.0f);
            break; }
        case Arm::Hip: {
            const float y = pos(J.spine[0]).y - 0.018f * size;
            const auto m = S.skin(at_height(y), hips_way(k, 0.96f, 0.0f, 0.28f));
            S.lay(k, m.p + m.n * (kSkin + 0.004f) + vec3(0.0f, 0.012f, 0.0f), hips_way(k, -0.38f, -0.60f, 0.70f), -m.n * 0.9f + vec3(0.0f, -0.42f, 0.0f), hips_way(k, 0.93f, 0.0f, -0.36f), true, 52.0f, 26.0f);
            break; }
        case Arm::HipBack: {
            const float y = pos(J.spine[0]).y - 0.015f * size;
            const auto m = S.skin(at_height(y), hips_way(k, 0.74f, 0.0f, -0.67f));
            S.lay(k, m.p + m.n * kSkin, hips_way(k, -0.62f, -0.62f, -0.48f), -m.n, hips_way(k, 0.70f, 0.0f, -0.72f), true, 50.0f, 26.0f);
            break; }
        case Arm::BackPocket: {
            const auto m = S.skin(vec3(pos(J.thigh[k]).x, pos(J.thigh[k]).y - 0.005f * size, pos(J.thigh[k]).z), hips_way(k, 0.28f, 0.0f, -0.96f));
            S.lay(k, m.p - m.n * 0.018f, hips_way(k, -0.10f, -0.99f, 0.0f), -m.n, hips_way(k, 0.62f, 0.0f, -0.78f), true, 40.0f, 24.0f);
            break; }
        case Arm::Behind: {      // (both: the right hand lies in the left, or the other way round - the carrying side's is the one that holds)
            const bool holds = k == on; const float y = hj - 0.055f * size;
            const auto m = S.skin(at_height(y) + hips_way(k, 0.055f * size, 0.0f, 0.0f), hips_r * vec3(0.0f, 0.0f, 1.0f));      // (the buttock, not the gap beside it)
            const vec3 n = unit(m.n + hips_r * vec3(0.0f, 0.0f, 1.4f));
            S.lay(k, m.p + n * (kBack + (holds ? 0.004f : 0.036f)) + hips_way(k, holds ? -0.040f : -0.030f, holds ? -0.008f : 0.010f, 0.0f), hips_way(k, -0.66f, -0.75f, 0.0f), n, hips_way(k, 0.60f, 0.0f, -0.80f), true, 52.0f, 32.0f);
            break; }
        case Arm::Low: case Arm::LowHold: {
            const bool over_it = k == on; const float y = hj - 0.010f * size;
            const auto m = S.skin(at_height(y), hips_r * vec3((k ? 1.0f : -1.0f) * 0.12f, 0.0f, -1.0f));
            if (a == Arm::LowHold) {      // (one hand round the other wrist)
                const vec3 E = pos(J.fore[o]), W = pos(J.hand[o]), ax = unit(W - E), way = square(hips_way(o, 0.15f, 0.25f, 0.95f), ax, kUp);
                S.lay(k, W - ax * 0.020f + way * 0.042f, hips_way(k, -0.80f, -0.42f, 0.0f), -way, hips_way(k, 0.85f, -0.2f, -0.45f), true, 48.0f, 28.0f);
            } else S.lay(k, m.p + m.n * (kSkin + 0.006f + (over_it ? 0.034f : 0.0f)) + vec3(0.0f, over_it ? 0.012f : -0.008f, 0.0f) + hips_way(k, 0.012f, 0.0f, 0.0f), hips_way(k, -0.66f, -0.75f, 0.05f), -m.n, hips_way(k, 0.85f, -0.2f, -0.45f), true, 44.0f, 28.0f);
            break; }
        case Arm::Belly: {
            const bool over_it = k == on; const float y = pos(J.spine[0]).y + 0.022f * size;
            const auto m = S.skin(at_height(y), hips_r * vec3((k ? 1.0f : -1.0f) * 0.14f, 0.0f, -1.0f));
            S.lay(k, m.p + m.n * (kSkin + 0.008f + (over_it ? 0.032f : 0.0f)) + hips_way(k, 0.014f, 0.0f, 0.0f), hips_way(k, -0.93f, -0.16f, 0.10f), -m.n * 0.92f + vec3(0.0f, over_it ? -0.25f : 0.10f, 0.0f), hips_way(k, 0.75f, -0.55f, -0.50f), true, 44.0f, 28.0f);
            break; }
        case Arm::Flat: {
            const float y = pos(J.spine[1]).y - 0.015f * size;
            const auto m = S.skin(at_height(y), hips_r * vec3((k ? 1.0f : -1.0f) * 0.10f, 0.0f, -1.0f));
            S.lay(k, m.p + m.n * (kSkin + 0.002f), hips_way(k, -0.95f, -0.10f, 0.0f), -m.n, hips_way(k, 0.80f, -0.50f, -0.50f), true, 44.0f, 28.0f);
            break; }
        case Arm::Vest: case Arm::Strap: {      // (2027-01-02, from film of soldiers on guard, docs/animation/standing.md: the upper arm hangs 30 degrees out, no more)
            const bool high = a == Arm::Strap; const float y = pos(J.arm[k]).y - (high ? 0.065f : 0.135f) * size;
            const auto m = S.skin(at_height(y), high ? chest_way(k, 0.62f, 0.0f, 0.78f) : chest_way(k, 0.80f, 0.0f, 0.60f));
            S.room = 0.35f;
            S.lay(k, m.p + m.n * (high ? kSkin : kSkin - 0.012f), high ? chest_way(k, -0.34f, 0.94f, 0.0f) : chest_way(k, -0.80f, 0.55f, 0.25f), -m.n, chest_way(k, 0.50f, -0.86f, -0.10f), true, 54.0f, 30.0f);
            S.room = 1.0f;
            break; }
        case Arm::Under: {
            const float y = glm::mix(pos(J.spine[1]).y, pos(J.spine[2]).y, 0.38f);
            const auto m = S.skin(at_height(y), chest_way(k, -0.58f, 0.0f, 0.81f));      // (the hand on the ribs, under the other arm)
            S.room = 0.65f; S.lay(k, m.p + m.n * (kSkin + 0.006f), chest_way(k, -0.80f, 0.12f, -0.56f), -m.n, chest_way(k, 0.35f, -0.94f, 0.05f), true, 48.0f, 24.0f); S.room = 1.0f;
            break; }
        case Arm::Over: {      // (over the other forearm, the hand on the other upper arm)
            const vec3 A = pos(J.arm[o]), E = pos(J.fore[o]), ax = unit(E - A), at = glm::mix(A, E, 0.88f), way = square(chest_way(o, 0.42f, 0.10f, 0.90f), ax, kUp);      // (the palm on its front, the fingers round its outer side)
            S.room = 0.65f; S.lay(k, at + way * 0.060f + chest_way(k, 0.022f, 0.0f, 0.0f), chest_way(k, -0.90f, 0.16f, -0.40f), -way, chest_way(k, 0.35f, -0.94f, 0.05f), true, 36.0f, 24.0f); S.room = 1.0f;
            break; }
        case Arm::HoldElbow: case Arm::HoldArm: {
            const bool high = a == Arm::HoldArm; const vec3 A = pos(J.arm[o]), E = pos(J.fore[o]), W = pos(J.hand[o]), ax = unit(high ? E - A : W - E), at = high ? glm::mix(A, E, 0.66f) : glm::mix(E, W, 0.20f);
            const vec3 way = square(chest_way(o, 0.34f, 0.05f, 0.94f), ax, kUp);
            S.lay(k, at + way * (high ? 0.064f : 0.056f) + chest_way(k, 0.012f, 0.0f, 0.0f), chest_way(k, -0.84f, high ? 0.22f : -0.10f, -0.50f), -way, chest_way(k, 0.55f, -0.80f, -0.10f), true, 38.0f, 26.0f);
            break; }
        case Arm::Prop: {      // (the forearm across the belly, and the elbow of the arm at the chin in its hand)
            const vec3 E = pos(J.fore[o]), up = unit(pos(J.hand[o]) - E), ax = square(up, unit(E - pos(J.arm[o])), kUp);
            const vec3 way = unit(vec3(0.0f, -1.0f, 0.0f) + chest_way(k, 0.10f, 0.0f, 0.35f)); (void)ax;
            S.room = 0.65f; S.lay(k, E + way * 0.058f + chest_way(k, 0.018f, 0.0f, 0.0f), chest_way(k, -0.95f, 0.10f, -0.15f), -way, chest_way(k, 0.45f, -0.88f, -0.10f), true, 40.0f, 24.0f); S.room = 1.0f;
            break; }
        case Arm::Chin: {
            const quat hr = R[size_t(J.head)]; const float sx = k ? 1.0f : -1.0f;
            const vec3 chin = pos(J.head) + hr * vec3(0.0f, -0.052f * size, -0.098f * size);
            S.room = 0.65f; S.lay(k, chin + hr * vec3(sx * 0.016f, -0.050f, -0.030f), hr * vec3(-sx * 0.34f, 0.93f, 0.10f), hr * vec3(-sx * 0.42f, 0.10f, 0.90f), chest_way(k, -0.10f, -0.99f, 0.16f), true, 40.0f, 24.0f); S.room = 1.0f;
            break; }
        case Arm::Clip: if (clip && clip->size() >= n) { for (const int j : { J.clav[k], J.arm[k], J.fore[k], J.hand[k] }) L[size_t(j)] = (*clip)[size_t(j)].r; S.fk(); break; } [[fallthrough]];
        default: hang(k); break;
        }
    };
    // (an arm that lies on the other one comes after it)
    const auto after = [](Arm a) { return a == Arm::Over || a == Arm::HoldElbow || a == Arm::HoldArm || a == Arm::LowHold || a == Arm::Prop; };
    const int first = after(want[0]) && !after(want[1]) ? 1 : 0;
    const auto arms = [&] { S.flesh(); do_arm(first); do_arm(1 - first); };

    for (int i = 0; i < 6; ++i) {
        S.fk(); S.hips_d.y = hips_high(); S.fk(); legs_now();
        if (i == 0) { S.flesh(); for (int k = 0; k < 2; ++k) hang(k); }
        if (i == 3) arms();
        const vec3 d = over - centre_of_mass(S);
        if (i == 5) break;
        S.hips_d += vec3(d.x, 0.0f, d.z) * 0.95f;
    }
    S.fk(); S.hips_d.y = hips_high(); S.fk(); legs_now(); arms();

    // ---- as the animator has it: turns in the parent's frame, the hips' way from rest ----
    out.local.resize(n);
    for (size_t j = 0; j < n; ++j) { out.local[j].r = glm::normalize(L[j]); out.local[j].t = sk.rest_local(int(j)); }
    out.local[0] = Transform{};
    out.local[size_t(J.hips)].t += S.hips_d;
    out.hips = P[size_t(J.hips)]; out.mass = centre_of_mass(S);
    for (int k = 0; k < 2; ++k) { out.arm[k] = want[k]; out.fingers[k] = fingers(want[k], 0u, k, 0.0f); }
    out.ok = true;
}

void legs(const Body& b, std::vector<Transform>& local, vec3 hips, const quat& hips_r, const vec3 ankle[2], const float yaw[2], const float pitch[2]) {
    const SkeletonDef& sk = *b.skel; const size_t n = size_t(sk.size()); const Joints J = joints_of(*b.rig); if (!J.ok || local.size() < n) return;
    const std::span<const vec3> g = b.rest.size() >= n ? b.rest : std::span<const vec3>(sk.rest_pos);
    thread_local std::vector<quat> L, R; thread_local std::vector<vec3> P; L.resize(n); R.resize(n); P.resize(n);
    Solver S{ b, sk, J, g, n, L, R, P };
    for (size_t j = 0; j < n; ++j) L[j] = local[j].r;
    R[size_t(J.hips)] = hips_r; P[size_t(J.hips)] = hips;
    for (int k = 0; k < 2; ++k) {
        P[size_t(J.thigh[k])] = hips + hips_r * (g[size_t(J.thigh[k])] - g[size_t(J.hips)]);
        L[size_t(J.toe[k])] = quat(1.0f, 0.0f, 0.0f, 0.0f);
        leg(S, k, ankle[k], yaw[k], pitch[k]);
        for (const int j : { J.thigh[k], J.shin[k], J.foot[k], J.toe[k] }) local[size_t(j)].r = L[size_t(j)];
    }
    const int par = sk.parents[size_t(J.hips)]; const quat q = par >= 0 ? local[size_t(par)].r : quat(1.0f, 0.0f, 0.0f, 0.0f);
    local[size_t(J.hips)].r = glm::normalize(glm::inverse(q) * hips_r);
    local[size_t(J.hips)].t = sk.rest_local(J.hips) + (hips - g[size_t(J.hips)]);
}

void measure(std::span<const vec3> pos, std::span<const uint8_t> bone, std::span<const uint32_t> index, std::span<const vec3> rest, const Rig& rig, Hull& out) {
    out.ok = false; const Joints J = joints_of(rig); if (!J.ok || rest.size() <= size_t(std::max(J.neck, J.thigh[1]))) return;
    out.y0 = 0.5f * (rest[size_t(J.thigh[0])].y + rest[size_t(J.thigh[1])].y) - 0.10f; out.x = rest[size_t(J.hips)].x; out.z = glm::mix(rest[size_t(J.hips)].z, rest[size_t(J.spine[2])].z, 0.5f);
    for (auto& ring : out.r) for (float& r : ring) r = 0.0f;
    const auto trunk = [&](uint32_t v) { const int j = bone[v]; return j == J.hips || j == J.spine[0] || j == J.spine[1] || j == J.spine[2] || j == J.clav[0] || j == J.clav[1] || j == J.thigh[0] || j == J.thigh[1]; };
    for (size_t i = 0; i + 2 < index.size(); i += 3) {
        const uint32_t a = index[i], b = index[i + 1], c = index[i + 2];
        if (a >= pos.size() || b >= pos.size() || c >= pos.size() || !trunk(a) || !trunk(b) || !trunk(c)) continue;
        const vec3 A = pos[a], B = pos[b], C = pos[c]; if (std::max(A.y, std::max(B.y, C.y)) < out.y0) continue;
        const int n = std::clamp(int(std::max(glm::length(B - A), std::max(glm::length(C - A), glm::length(C - B))) / 0.009f) + 1, 1, 16);
        for (int u = 0; u <= n; ++u) for (int v = 0; v <= n - u; ++v) {
            const vec3 p = A + (B - A) * (float(u) / float(n)) + (C - A) * (float(v) / float(n)); const int y = int(std::lround((p.y - out.y0) / Hull::kStep)); if (y < 0 || y >= Hull::kHigh) continue;
            const float x = p.x - out.x, z = out.z - p.z; float t = std::atan2(z, x) / 6.2831853f; t = (t - std::floor(t)) * float(Hull::kRound);
            float& r = out.r[y][int(std::lround(t)) % Hull::kRound]; r = std::max(r, std::sqrt(x * x + z * z));
        }
    }
    // (holes: from the neighbours all round; a ring with hardly anything in it is the one under it)
    for (int y = 0; y < Hull::kHigh; ++y) {
        int have = 0; for (float r : out.r[y]) have += r > 0.0f;
        if (have < Hull::kRound / 2) { for (int a = 0; a < Hull::kRound; ++a) out.r[y][a] = y ? out.r[y - 1][a] : 0.0f; continue; }
        float ring[Hull::kRound]; for (int a = 0; a < Hull::kRound; ++a) ring[a] = out.r[y][a];
        for (int a = 0; a < Hull::kRound; ++a) if (ring[a] <= 0.0f) { int l = 1, r = 1; while (ring[(a + Hull::kRound - l) % Hull::kRound] <= 0.0f) ++l; while (ring[(a + r) % Hull::kRound] <= 0.0f) ++r; out.r[y][a] = glm::mix(ring[(a + Hull::kRound - l) % Hull::kRound], ring[(a + r) % Hull::kRound], float(l) / float(l + r)); }
        out.ok = true;
    }
}

void measure_head(std::span<const vec3> pos, std::span<const uint8_t> bone, std::span<const vec3> rest, const Rig& rig, Skull& out) {
    out.ok = false; const Joints J = joints_of(rig); if (!J.ok || rest.size() <= size_t(std::max(J.neck, J.head))) return;
    const vec3 N = rest[size_t(J.neck)], H = rest[size_t(J.head)];
    out.y0 = N.y; out.x = 0.5f * (N.x + H.x); out.z = H.z - 0.012f;      // (the head's joint stands a little behind the middle of the skull)
    for (auto& ring : out.r) for (float& r : ring) r = 0.0f;
    for (size_t i = 0; i < pos.size(); ++i) {
        const int j = bone[i]; if (j == J.hips || j == J.spine[0] || j == J.spine[1] || j == J.spine[2] || j == J.clav[0] || j == J.clav[1] || j == J.arm[0] || j == J.arm[1]) continue;
        const int y = int(std::lround((pos[i].y - out.y0) / Skull::kStep)); if (y < 0 || y >= Skull::kHigh) continue;
        const float x = pos[i].x - out.x, z = out.z - pos[i].z, r = std::sqrt(x * x + z * z); if (r > 0.16f) continue;
        float t = std::atan2(z, x) / 6.2831853f; t = (t - std::floor(t)) * float(Skull::kRound); float& to = out.r[y][int(std::lround(t)) % Skull::kRound]; to = std::max(to, r);
    }
    for (int y = 0; y < Skull::kHigh; ++y) {
        int have = 0; for (float r : out.r[y]) have += r > 0.0f;
        if (have < Skull::kRound / 3) { for (int a = 0; a < Skull::kRound; ++a) out.r[y][a] = y ? 0.72f * out.r[y - 1][a] : 0.0f; continue; }      // (over the crown: it closes)
        float ring[Skull::kRound]; for (int a = 0; a < Skull::kRound; ++a) ring[a] = out.r[y][a];
        for (int a = 0; a < Skull::kRound; ++a) if (ring[a] <= 0.0f) { int l = 1, r = 1; while (ring[(a + Skull::kRound - l) % Skull::kRound] <= 0.0f) ++l; while (ring[(a + r) % Skull::kRound] <= 0.0f) ++r; out.r[y][a] = glm::mix(ring[(a + Skull::kRound - l) % Skull::kRound], ring[(a + r) % Skull::kRound], float(l) / float(l + r)); }
        out.ok = true;
    }
}

namespace {
// the skin of the neck and the head at a height over the head's joint (at rest) and a direction round (+x right, -z ahead)
float round_head(const Solver& S, float up, vec3 dir) {
    const Skull* k = S.b.skull;
    if (!k || !k->ok) { const float u = ease((up + 0.03f) / 0.07f), back = std::abs(dir.z); return glm::mix(0.062f, glm::mix(0.077f, 0.098f, back * back), u) * (up > 0.09f ? std::sqrt(std::max(0.05f, 1.0f - (up - 0.09f) * (up - 0.09f) / 0.0081f)) : 1.0f); }
    const float y = std::clamp((S.g[size_t(S.J.head)].y + up - k->y0) / Skull::kStep, 0.0f, float(Skull::kHigh - 1) - 0.001f); const int y0 = int(y); const float fy = y - float(y0);
    float a = std::atan2(-dir.z, dir.x) / 6.2831853f; a = (a - std::floor(a)) * float(Skull::kRound); const int a0 = int(a) % Skull::kRound, a1 = (a0 + 1) % Skull::kRound; const float fa = a - std::floor(a);
    return glm::mix(glm::mix(k->r[y0][a0], k->r[y0][a1], fa), glm::mix(k->r[y0 + 1][a0], k->r[y0 + 1][a1], fa), fy);
}
// (the neck's skin goes with the neck, the head's with the head)
struct Carried { vec3 p; quat r; };
Carried head_frame(const Solver& S, float up, vec3 rest) {
    const int N = S.J.neck, H = S.J.head; const float u = ease((up + 0.055f) / 0.06f);
    const vec3 a = S.P[size_t(N)] + S.R[size_t(N)] * (rest - S.g[size_t(N)]), c = S.P[size_t(H)] + S.R[size_t(H)] * (rest - S.g[size_t(H)]);
    return { glm::mix(a, c, u), glm::normalize(glm::slerp(S.R[size_t(N)], S.R[size_t(H)], u)) };
}
struct HeadSkin { vec3 p, n, round, up; };
HeadSkin on_head(const Solver& S, float up, vec3 dir) {
    dir = unit(vec3(dir.x, 0.0f, dir.z)); const vec3 g = S.g[size_t(S.J.head)]; const Skull* k = S.b.skull; const float ax = k && k->ok ? k->x : g.x, az = k && k->ok ? k->z : g.z - 0.012f;
    const float r = round_head(S, up, dir), slope = (round_head(S, up + 0.015f, dir) - round_head(S, up - 0.015f, dir)) / 0.03f;
    const Carried c = head_frame(S, up, vec3(ax + dir.x * r, g.y + up, az + dir.z * r));
    const vec3 n = unit(vec3(dir.x, -std::clamp(slope, -1.6f, 0.6f), dir.z)), t = unit(glm::cross(kUp, dir));
    return { c.p, c.r * n, c.r * t, unit(glm::cross(c.r * n, c.r * t)) };
}
Solver posed(const Body& b, const std::vector<Transform>& local, std::vector<quat>& L, std::vector<quat>& R, std::vector<vec3>& P, const Joints& J) {
    const SkeletonDef& sk = *b.skel; const size_t n = size_t(sk.size()); L.resize(n); R.resize(n); P.resize(n);
    const std::span<const vec3> g = b.rest.size() >= n ? b.rest : std::span<const vec3>(sk.rest_pos);
    Solver S{ b, sk, J, g, n, L, R, P }; for (size_t j = 0; j < n; ++j) L[j] = local[j].r;
    for (int i = 0; i < 2; ++i) S.H[i] = hand_rest(sk, g, J.hand[i], i);
    S.hips_d = local[size_t(J.hips)].t - sk.rest_local(J.hips); S.fk(); return S;
}
}  // namespace

float off_head(const Body& b, const std::vector<Transform>& local, vec3 p) {
    const Joints J = joints_of(*b.rig); if (!J.ok || local.size() < size_t(b.skel->size())) return 1e9f;
    std::vector<quat> L, R; std::vector<vec3> P; const Solver S = posed(b, local, L, R, P, J);
    const vec3 g = S.g[size_t(J.head)]; const Skull* k = b.skull; const float ax = k && k->ok ? k->x : g.x, az = k && k->ok ? k->z : g.z - 0.012f; float best = 1e9f;
    for (const int j : { J.neck, J.head }) {
        const vec3 q = S.g[size_t(j)] + glm::inverse(R[size_t(j)]) * (p - P[size_t(j)]); const float up = q.y - g.y; if (j == J.neck ? up > -0.01f : up < -0.06f) continue;
        const vec3 d(q.x - ax, 0.0f, q.z - az); const float r = glm::length(d); best = std::min(best, r - round_head(S, up, r > 1e-4f ? d / r : vec3(0.0f, 0.0f, 1.0f)));
    }
    return best;
}

bool reach(const Body& b, const std::vector<Transform>& local, int k, const Aim& aim, Reached& out) {
    if (!b.skel || !b.rig || local.size() < size_t(b.skel->size())) return false;
    const Joints J = joints_of(*b.rig); if (!J.ok) return false;
    thread_local std::vector<quat> L, R; thread_local std::vector<vec3> P;
    Solver S = posed(b, local, L, R, P, J);
    const float sx = k ? 1.0f : -1.0f, whole = glm::length(S.g[size_t(J.fore[k])] - S.g[size_t(J.arm[k])]) + glm::length(S.g[size_t(J.hand[k])] - S.g[size_t(J.fore[k])]), size = whole / 0.53f;
    const vec3 cf = R[size_t(J.spine[2])] * vec3(0.0f, 0.0f, -1.0f); const quat B = turn(-std::atan2(cf.x, -cf.z), kUp);      // (ahead of this chest, flat)
    const auto way = [&](float o, float u, float f) { return B * vec3(sx * o, u, -f); };

    // the shoulder first: it goes up and ahead with the arm
    float up = 0.0f, fore = 0.0f;
    switch (aim.spot) {
    case Spot::Nape: up = 13.0f; fore = 10.0f; break;
    case Spot::Scalp: up = 21.0f; fore = 8.0f; break;
    case Spot::Chin: up = 3.0f; fore = 8.0f; break;
    case Spot::Point: up = 7.0f; fore = 8.0f; break;
    case Spot::Wave: up = 10.0f; break;
    default: up = 2.0f; fore = 4.0f; break;
    }
    L[size_t(J.clav[k])] = glm::normalize(ry(sx * fore * kDeg) * rz(sx * up * kDeg) * L[size_t(J.clav[k])]);
    S.down(J.spine[2]); S.flesh();
    const vec3 N = P[size_t(J.neck)], A = P[size_t(J.arm[k])];
    const auto round = [&](float back) { return vec3(sx * std::sin(back * kDeg), 0.0f, std::cos(back * kDeg)); };      // (degrees from straight behind, to this side)
    switch (aim.spot) {
    case Spot::Nape: {
        const HeadSkin h = on_head(S, -0.034f * size + aim.by.y, round(33.0f - aim.by.x / 0.07f / kDeg)); const vec3 to_back = -sx * h.round;      // (round: to the right; the fingers go over the spine to the other side)
        S.lay(k, h.p + h.n * (kSkin + 0.002f + aim.by.z), to_back + 0.10f * h.up, -h.n, way(0.76f, -0.22f, 0.62f), true, 48.0f, 28.0f); break; }
    case Spot::Scalp: {      // (the palm stands off by as much as the bent fingers reach down)
        const HeadSkin h = on_head(S, 0.110f * size + aim.by.y, round(48.0f - aim.by.x / 0.08f / kDeg)); const vec3 f = square(h.up - sx * 0.55f * h.round, h.n, h.up);
        S.lay(k, h.p + h.n * (0.060f * size + aim.by.z) - f * 0.084f * size, f, -h.n, way(0.86f, 0.10f, 0.50f), true, 46.0f, 26.0f); break; }
    case Spot::Chin: {
        const quat hr = R[size_t(J.head)]; const vec3 chin = P[size_t(J.head)] + hr * vec3(0.0f, -0.052f * size, -0.098f * size);
        S.room = 0.65f; S.lay(k, chin + hr * vec3(sx * (0.016f + aim.by.x), -0.050f + aim.by.y, -0.030f - aim.by.z), hr * vec3(-sx * 0.34f, 0.93f, 0.10f), hr * vec3(-sx * 0.42f, 0.10f, 0.90f), way(0.20f, -0.98f, 0.10f), true, 40.0f, 24.0f); break; }
    case Spot::Chest: {
        const vec3 h = P[size_t(J.hips)], c = P[size_t(J.spine[2])]; const float y = N.y - 0.20f * size + aim.by.y, t = (y - h.y) / std::max(c.y - h.y, 0.05f); vec3 from = h + (c - h) * std::clamp(t, 0.0f, 1.5f); from.y = y;
        const auto m = S.skin(from + way(aim.by.x, 0.0f, 0.0f), way(0.0f, 0.0f, 1.0f)); const vec3 n = unit(vec3(m.n.x, 0.5f * m.n.y, m.n.z));
        S.lay(k, m.p + n * (kSkin + 0.003f + aim.by.z), way(-0.90f, -0.30f, 0.0f), -n, way(0.72f, -0.66f, -0.10f), true, 48.0f, 28.0f); break; }
    case Spot::Watch: {
        const vec3 c = N + way(-0.045f + aim.by.x, -0.235f * size + aim.by.y, 0.285f * size + aim.by.z);
        S.lay(k, c, way(-0.96f, 0.10f, 0.16f), way(0.0f, -0.90f, 0.42f), way(0.78f, -0.60f, -0.05f), true, 22.0f, 16.0f); break; }
    case Spot::Speak: {
        const vec3 c = N + way(0.175f + aim.by.x, -0.285f * size + aim.by.y, 0.345f * size + aim.by.z);
        S.lay(k, c, way(-0.34f, 0.26f, 0.90f), way(-0.78f, 0.62f, 0.05f), way(0.42f, -0.90f, -0.25f), true, 26.0f, 18.0f); break; }
    case Spot::Offer: {
        const vec3 c = N + way(0.160f + aim.by.x, -0.315f * size + aim.by.y, 0.350f * size + aim.by.z);
        S.lay(k, c, way(-0.16f, 0.08f, 0.98f), way(-0.34f, 0.92f, 0.06f), way(0.36f, -0.93f, -0.20f), true, 30.0f, 18.0f); break; }
    case Spot::Point: {
        const vec3 d = unit(aim.at - A, way(0.0f, 0.0f, 1.0f)), side = unit(glm::cross(d, kUp), way(1.0f, 0.0f, 0.0f));
        const quat h = S.hand_turn(k, d, unit(-0.80f * kUp - sx * 0.60f * side)); S.arm(k, A + d * (0.945f * whole) + B * vec3(sx * aim.by.x, aim.by.y, -aim.by.z), way(0.60f, -0.90f, -0.10f), h, false); break; }
    case Spot::Wave: {
        const quat h = S.hand_turn(k, way(aim.by.x * 2.0f, 1.0f, 0.10f), way(0.0f, 0.10f, 1.0f)); S.arm(k, A + way(0.20f + aim.by.x, 0.22f * size + aim.by.y, 0.16f), way(0.80f, -0.70f, -0.15f), h, true); break; }
    }
    const int j[4] = { J.clav[k], J.arm[k], J.fore[k], J.hand[k] }; for (int i = 0; i < 4; ++i) out.turn[i] = glm::normalize(L[size_t(j[i])]);
    const quat hr = R[size_t(J.hand[k])]; out.shoulder = P[size_t(J.arm[k])]; out.elbow = P[size_t(J.fore[k])]; out.wrist = P[size_t(J.hand[k])];
    out.ahead = hr * S.H[k].a; out.face = hr * S.H[k].n; out.palm = out.wrist + out.ahead * (0.72f * S.H[k].palm);
    return std::isfinite(out.wrist.x + out.elbow.x);
}

void feet_of(const Body& b, const std::vector<Transform>& local, vec3 ankle[2], float yaw[2], float pitch[2], vec3& hips, quat& hips_r) {
    const SkeletonDef& sk = *b.skel; const size_t n = size_t(sk.size()); const Joints J = joints_of(*b.rig); if (!J.ok || local.size() < n) return;
    const std::span<const vec3> g = b.rest.size() >= n ? b.rest : std::span<const vec3>(sk.rest_pos);
    const int par = sk.parents[size_t(J.hips)]; const quat q = par >= 0 ? local[size_t(par)].r : quat(1.0f, 0.0f, 0.0f, 0.0f);
    hips_r = glm::normalize(q * local[size_t(J.hips)].r);
    hips = g[size_t(J.hips)] + (local[size_t(J.hips)].t - sk.rest_local(J.hips));
    for (int k = 0; k < 2; ++k) {
        const quat t = hips_r * local[size_t(J.thigh[k])].r, s = t * local[size_t(J.shin[k])].r, f = s * local[size_t(J.foot[k])].r;
        ankle[k] = hips + hips_r * (g[size_t(J.thigh[k])] - g[size_t(J.hips)]) + t * (g[size_t(J.shin[k])] - g[size_t(J.thigh[k])]) + s * (g[size_t(J.foot[k])] - g[size_t(J.shin[k])]);
        const vec3 a = f * vec3(0.0f, 0.0f, -1.0f); yaw[k] = std::atan2(a.x, -a.z); pitch[k] = std::asin(std::clamp(-a.y, -1.0f, 1.0f));
    }
}

// ---- the fingers ----
// On top of the hand at rest, whose joints stand 16 / 8 / 5 degrees bent already. A hand that hangs is the measured one (Lee and others:
// index 28 25 13, middle 33 30 13, ring 25 35 12, little 17 32 16 degrees at the three joints).
HandPose fingers(Arm a, uint32_t who, int side, float time) {
    enum { Hanging, InPocket, OnFront, OnHip, Holds, Lies, RoundArm, Tucked, AtChin, Grips, Shapes };
    // (fanned: at rest these fingers stand 15 degrees to the thumb's side .. 18 to the other; nobody's do who is at ease - minus closes them)
    static constexpr HandPose k[Shapes] = {
        { { { 0.21f, 0.26f, 0.11f }, { 0.26f, 0.40f, 0.12f }, { 0.20f, 0.50f, 0.12f }, { 0.06f, 0.44f, 0.20f } }, { -0.18f, 0.00f, -0.15f, -0.22f }, { 0.16f, 0.16f, 0.14f }, { 0.0f, 0.0f, 0.0f, 0.90f } },
        { { { 0.12f, 0.22f, 0.12f }, { 0.14f, 0.26f, 0.14f }, { 0.16f, 0.30f, 0.16f }, { 0.16f, 0.30f, 0.16f } }, { -0.22f, 0.00f, -0.18f, -0.28f }, { 0.05f, 0.08f, 0.10f }, { 0.0f, 0.0f, 0.0f, 0.60f } },
        { { { 0.10f, 0.20f, 0.10f }, { 0.14f, 0.26f, 0.12f }, { 0.18f, 0.32f, 0.14f }, { 0.20f, 0.34f, 0.16f } }, { -0.16f, 0.00f, -0.13f, -0.19f }, { 0.00f, 0.06f, 0.10f }, { 0.0f, 0.0f, 0.0f, 0.0f } },
        { { { 0.10f, 0.20f, 0.10f }, { 0.13f, 0.24f, 0.12f }, { 0.17f, 0.30f, 0.14f }, { 0.22f, 0.34f, 0.16f } }, { -0.14f, 0.00f, -0.11f, -0.16f }, { -0.15f, 0.02f, 0.06f }, { 0.0f, 0.0f, 0.0f, 0.0f } },
        { { { 0.50f, 0.72f, 0.36f }, { 0.56f, 0.78f, 0.38f }, { 0.62f, 0.82f, 0.40f }, { 0.66f, 0.80f, 0.40f } }, { -0.19f, 0.00f, -0.14f, -0.20f }, { 0.20f, 0.18f, 0.22f }, { 0.0f, 0.0f, 0.0f, 0.0f } },
        { { { 0.16f, 0.26f, 0.12f }, { 0.20f, 0.32f, 0.14f }, { 0.24f, 0.38f, 0.16f }, { 0.24f, 0.36f, 0.16f } }, { -0.20f, 0.00f, -0.16f, -0.24f }, { 0.10f, 0.12f, 0.14f }, { 0.0f, 0.0f, 0.0f, 0.40f } },
        { { { 0.84f, 0.72f, 0.36f }, { 0.90f, 0.78f, 0.38f }, { 0.92f, 0.82f, 0.40f }, { 0.90f, 0.80f, 0.40f } }, { -0.19f, 0.00f, -0.15f, -0.22f }, { 0.04f, 0.14f, 0.18f }, { 0.0f, 0.0f, 0.0f, 0.25f } },
        { { { 0.10f, 0.18f, 0.10f }, { 0.12f, 0.20f, 0.10f }, { 0.14f, 0.24f, 0.12f }, { 0.16f, 0.26f, 0.14f } }, { -0.21f, 0.00f, -0.17f, -0.26f }, { 0.05f, 0.10f, 0.10f }, { 0.0f, 0.0f, 0.0f, 0.40f } },
        { { { 0.62f, 0.72f, 0.36f }, { 0.86f, 1.00f, 0.50f }, { 0.96f, 1.08f, 0.54f }, { 1.00f, 1.04f, 0.52f } }, { -0.14f, 0.00f, -0.08f, -0.10f }, { -0.05f, 0.02f, 0.04f }, { 0.0f, 0.0f, 0.0f, 0.0f } },
        { { { 0.92f, 1.10f, 0.52f }, { 1.00f, 1.18f, 0.56f }, { 1.06f, 1.20f, 0.58f }, { 1.08f, 1.14f, 0.56f } }, { -0.16f, 0.00f, -0.10f, -0.14f }, { 0.10f, 0.12f, 0.10f }, { 0.0f, 0.0f, 0.0f, 0.0f } } };
    int f = Hanging;
    switch (a) {
    case Arm::Pocket: case Arm::BackPocket: f = InPocket; break;
    case Arm::PocketThumb: case Arm::Hook: f = OnFront; break;
    case Arm::Hip: case Arm::HipBack: f = OnHip; break;
    case Arm::LowHold: f = Holds; break;
    case Arm::Vest: case Arm::Strap: f = Grips; break;      // (a loose fist, the thumb behind the webbing)
    case Arm::Behind: case Arm::Low: case Arm::Belly: case Arm::Flat: f = Lies; break;
    case Arm::Over: case Arm::HoldElbow: case Arm::HoldArm: case Arm::Prop: f = RoundArm; break;
    case Arm::Under: f = Tucked; break;
    case Arm::Chin: f = AtChin; break;
    default: break;
    }
    HandPose p = k[f];
    const uint32_t key = who * 2u + uint32_t(side); const float free = f == Hanging ? 1.0f : 0.45f;
    const float all = 0.20f * (hand_hash(key, 801u) - 0.5f) * free;      // (this person's hands a little more closed, or less)
    for (int i = 0; i < 4; ++i) {
        const float own = all + 0.12f * (hand_hash(key, 810u + uint32_t(i)) - 0.5f) * free, sway = 0.020f * free * std::sin(time * (0.5f + 0.2f * hand_hash(key, 820u + uint32_t(i))) + 6.2831853f * hand_hash(key, 830u + uint32_t(i)));
        p.curl[i][0] += own + sway; p.curl[i][1] += own + sway; p.curl[i][2] += 0.4f * own;
    }
    return p;
}

Stirred stirred(Stir s, float t) {
    Stirred r; if (t <= 0.0f || s == Stir::None) return r;
    const auto rise = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const auto pull = [&](float at) { const float x = (t - at) / 0.75f; return x <= 0.0f || x >= 1.0f ? 0.0f : std::sin(3.14159265f * x) * std::sin(3.14159265f * x); };
    switch (s) {
    case Stir::Tug: { const float p = pull(0.35f) + 0.7f * pull(1.35f); r.along = 0.014f * p; r.curl = 0.10f * p; break; }
    case Stir::Rub: { const float on = rise((t - 0.25f) / 0.6f) * (1.0f - rise((t - 3.3f) / 0.7f)); r.along = 0.024f * on * std::sin(5.2f * (t - 0.25f)); break; }
    case Stir::Thumb: { const float on = rise((t - 0.4f) / 0.5f); r.thumb = 0.13f * on * std::sin(3.1f * (t - 0.4f)); break; }
    default: break;
    }
    return r;
}

// ---- the table ----
namespace {
std::string_view word(std::string_view& s) {
    size_t i = 0; while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r')) ++i;
    size_t e = i; while (e < s.size() && s[e] != ' ' && s[e] != '\t' && s[e] != '\r') ++e;
    const std::string_view w = s.substr(i, e - i); s.remove_prefix(e); return w;
}
bool number(std::string_view v, float& x) { const std::string t(v); char* end = nullptr; x = std::strtof(t.c_str(), &end); return end != t.c_str() && *end == 0; }
bool arm_named(std::string_view v, Arm& a) { for (int i = 0; i < kArms; ++i) if (v == name_of(Arm(i))) { a = Arm(i); return true; } return false; }
bool set(Stance& s, std::string_view key, std::string_view v) {
    float x = 0.0f;
    if (key == "on") return arm_named(v, s.arm_on);
    if (key == "off") return arm_named(v, s.arm_off);
    if (key == "who") {
        static constexpr std::pair<const char*, uint32_t> kWho[] = { { "tidy", kTidy }, { "casual", kCasual }, { "man", kMan }, { "woman", kWoman }, { "pockets", kPockets }, { "listen", kListen }, { "old", kOld }, { "cold", kCold }, { "kit", kKit }, { "phone", kPhone } };
        while (!v.empty()) {
            const size_t c = v.find(','); const std::string_view w = v.substr(0, c); bool have = false;
            for (const auto& [nm, bit] : kWho) if (w == nm) { s.who |= bit; have = true; }
            if (!have) return false;
            if (c == std::string_view::npos) break; v.remove_prefix(c + 1);
        }
        return true;
    }
    if (!number(v, x)) return false;
    struct Key { const char* name; float Stance::*to; float unit; };
    static constexpr Key kKeys[] = { { "often", &Stance::often, 1.0f }, { "carry", &Stance::on, 1.0f }, { "apart", &Stance::apart, 0.01f }, { "ahead", &Stance::ahead, 0.01f }, { "toe", &Stance::toe_on, kDeg }, { "toe2", &Stance::toe_off, kDeg },
        { "heel", &Stance::heel, 1.0f }, { "bend", &Stance::bend, kDeg }, { "hip", &Stance::hip, kDeg }, { "turn", &Stance::turn, kDeg }, { "lean", &Stance::lean, kDeg }, { "over", &Stance::over, kDeg }, { "slouch", &Stance::slouch, kDeg },
        { "shrug", &Stance::shrug, kDeg }, { "round", &Stance::round, kDeg }, { "yaw", &Stance::look_yaw, kDeg }, { "pitch", &Stance::look_pitch, kDeg }, { "tilt", &Stance::tilt, kDeg }, { "out", &Stance::out_on, kDeg }, { "out2", &Stance::out_off, kDeg } };
    for (const Key& k : kKeys) if (key == k.name) { s.*(k.to) = x * k.unit; return true; }
    return false;
}
}  // namespace
bool parse(std::string_view text, Table& out, std::string* why) {
    Table t; std::vector<Stance> legs; int line = 0;
    const auto fail = [&](const std::string& m) { if (why) *why = "line " + std::to_string(line) + ": " + m; return false; };
    while (!text.empty()) {
        const size_t e = text.find('\n'); std::string_view l = text.substr(0, e); text.remove_prefix(e == std::string_view::npos ? text.size() : e + 1); ++line;
        if (const size_t h = l.find('#'); h != std::string_view::npos) l = l.substr(0, h);
        const std::string_view what = word(l); if (what.empty()) continue;
        if (what != "legs" && what != "stance") return fail("legs or stance, not " + std::string(what));
        Stance s; s.name = std::string(word(l)); if (s.name.empty()) return fail("no name");
        for (std::string_view w = word(l); !w.empty(); w = word(l)) {
            const size_t q = w.find('='); if (q == std::string_view::npos) return fail("not key=value: " + std::string(w));
            const std::string_view key = w.substr(0, q), v = w.substr(q + 1);
            if (key == "legs") {
                const Stance* base = nullptr; for (const Stance& x : legs) if (x.name == v) base = &x;
                if (!base) return fail("no legs " + std::string(v));
                const std::string nm = s.name; s = *base; s.name = nm;
            } else if (!set(s, key, v)) return fail("what is " + std::string(w));
        }
        if (what == "legs") legs.push_back(std::move(s)); else { if (t.find(s.name) >= 0) return fail("twice " + s.name); t.rows.push_back(std::move(s)); }
    }
    if (t.rows.empty()) return fail("no stance");
    out = std::move(t); return true;
}
}  // namespace vibe::anim::stance
