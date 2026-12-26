// The wild animals' bodies from their state (npc/wildlife.h): 31 joints, posed afresh every frame - no clips. The joints'
// places are tools/wildlife/make_wildlife.py's (its table JOINTS, its DEER and HARE): keep in step. File units; the root brings
// them to metres (kScale). Legs: a foot stands still under the moving body for its share of the stride and swings over; hip
// and hoof given, the joints between follow (cat_rig.h knee, align_bone).
#pragma once
#include "cat_rig.h"
#include "npc/wildlife.h"

namespace vibe::wild_rig {
namespace wild = npc::wild;
using street_cats::Mat; using street_cats::Vec; using street_cats::Skeleton;
using street_cats::pivot; using street_cats::point; using street_cats::translate_by; using street_cats::align_bone;
constexpr float kDeerFile = 0.96f;
constexpr float kScale[wild::kKinds + 1] = { 2.0f / kDeerFile, 1.0f, 1.0f, 1.0f };
constexpr wild::React kDogGait = { 0.0f, 0.0f, 1.15f, 5.0f, 0.86f, 1.9f };      // (people/dogs.h kWalk, kStride)
constexpr const wild::React& gait(wild::Kind k) { return k == wild::Dog ? kDogGait : wild::kReact[k]; }

// (cat_rig.h knee, for a leg folded so far that the joint lies behind the hip: a hare at full stretch)
inline Vec knee(Vec a, Vec b, float upper, float lower, float bend) {
    const float d = std::max(1e-4f, glm::distance(a, b)); const Vec axis = (b - a) / d, across = glm::normalize(glm::cross(axis, Vec(1, 0, 0)));
    const float along = std::clamp(.5f * (d + (upper * upper - lower * lower) / d), -upper, upper);
    return a + axis * along + across * (bend * std::sqrt(std::max(0.f, upper * upper - along * along)));
}

inline Mat root_of(const wild::Animal& b) {
    const float lean = b.kind == wild::Deer ? 0.65f : 1.0f;
    const Vec n = glm::normalize(Vec(-b.slope.x * lean, 1, -b.slope.y * lean));
    Mat m = glm::rotate(translate_by(b.at) * glm::mat4_cast(glm::quat(Vec(0, 1, 0), n)), b.yaw, Vec(0, 1, 0));
    if (b.air > 0) m = m * translate_by(Vec(0, .16f, 0)) * glm::rotate(glm::rotate(Mat(1), b.bank * b.air, Vec(0, 0, 1)), b.climb * b.air * .8f, Vec(1, 0, 0)) * translate_by(Vec(0, -.16f, 0));
    return glm::scale(m, Vec(kScale[b.kind] * b.size));
}
struct Quad { Vec hip, shoulder, neck0, neck1, poll, tail; float fx, hx; Vec front[4], hind[4]; };
inline Quad quad(wild::Kind k) {
    if (k == wild::Deer) {
        const float s = .5f * kDeerFile, f = kDeerFile; const auto H = [&](float y, float z) { return Vec(0, y, z) * s; }; const auto P = [&](float y, float z) { return Vec(0, y, z) * f; };
        return { H(.84f, .33f), H(.80f, -.34f), H(.84f, -.38f), H(1.02f, -.55f), H(1.24f, -.66f), H(.93f, .47f), .0475f * f, .050f * f,
                 { P(.36f, -.170f), P(.285f, -.125f), P(.165f, -.150f), P(.028f, -.150f) }, { P(.42f, .150f), P(.300f, .085f), P(.215f, .205f), P(.028f, .180f) } };
    }
    if (k == wild::Dog)      // (make_wildlife.py DOG)
        return { { 0, .495f, .215f }, { 0, .470f, -.215f }, { 0, .520f, -.265f }, { 0, .592f, -.335f }, { 0, .672f, -.392f }, { 0, .512f, .300f }, .078f, .074f,
                 { { 0, .405f, -.205f }, { 0, .305f, -.160f }, { 0, .118f, -.192f }, { 0, .030f, -.196f } }, { { 0, .425f, .200f }, { 0, .292f, .128f }, { 0, .150f, .278f }, { 0, .030f, .250f } } };
    return { { 0, .165f, .095f }, { 0, .155f, -.095f }, { 0, .175f, -.115f }, { 0, .205f, -.145f }, { 0, .240f, -.165f }, { 0, .175f, .165f }, .028f, .044f,
             { { 0, .145f, -.100f }, { 0, .105f, -.075f }, { 0, .050f, -.100f }, { 0, .012f, -.105f } }, { { 0, .165f, .100f }, { 0, .105f, .030f }, { 0, .045f, .135f }, { 0, .012f, .070f } } };
}

inline Skeleton pose_quad(const wild::Animal& b) {
    constexpr float tau = 6.2831853f;
    const Quad Q = quad(b.kind); const bool dog = b.kind == wild::Dog, deer = b.kind == wild::Deer || dog; const wild::React& R = gait(b.kind);      // (deer: long legs, one after the other - a dog walks so too)
    const float t = b.clock, unit = 1.0f / kScale[b.kind], c = b.step * tau, leg = Q.hind[0].y;
    const float go = glm::smoothstep(0.f, .35f * R.walk, b.speed + .10f * std::abs(b.turn)), run = b.run, walk = go * (1 - run);
    const float breath = .006f * leg * std::sin(t * (1.6f + 5.f * run)), down = b.down * (1 - run);
    Skeleton m; m.fill(Mat(1));
    // the back: a walk rocks it a little; at a run it bounds - gathered with the hind feet under it, stretched in the air
    const float bound = std::sin(c), hop = run * (deer ? .13f : .20f) * leg * (1.f - std::cos(c + .6f)) * .5f + walk * .012f * leg * std::cos(2 * c) + (deer ? 0.f : walk * .10f * leg * std::max(0.f, bound));
    const float crouch = deer ? 0.f : -.10f * leg * (1 - run) * (1 - .55f * b.up);
    m[0] = translate_by(Vec(0, hop + crouch, 0)) * pivot(Q.hip, Vec(run * .16f * bound - .02f * walk * std::sin(2 * c), 0, walk * .03f * std::sin(c)));
    m[1] = translate_by(Vec(0, hop + breath + crouch * .4f - (deer ? .045f : .10f) * leg * down, 0)) * pivot(Q.shoulder, Vec(-run * .14f * bound - (deer ? .07f : .16f) * down, 0, -walk * .025f * std::sin(c)));
    // the neck: down to the grass, up to stare; the glances are held, the head goes to the next at once
    const float beat = std::floor(t * .55f), into = glm::smoothstep(0.f, .10f, t * .55f - beat);
    const auto hold = [&](float n) { return 2.f * wild::unit(b.seed & 0xffffu, uint32_t(n) & 0xffffu) - 1.f; };
    const float glance = glm::mix(hold(beat), hold(beat + 1), into) * (1 - run) * (.25f + .75f * b.up) * (1 - .8f * down);
    const float chew = down * .05f * std::sin(t * 7.3f), nod = walk * .045f * std::sin(2 * c + .5f) - run * .13f * bound;
    const float n0 = deer ? -1.30f * down + .10f * b.up - .32f * run : -.45f * down + .28f * b.up - .25f * run, n1 = deer ? -.66f * down + .05f * b.up - .18f * run : -.35f * down + .16f * b.up;
    const float hd = deer ? .80f * down + .30f * run : .15f * down + .22f * run;
    const float side = down * .16f * std::sin(t * .43f + float(b.rank));
    m[2] = m[1] * pivot(Q.neck0, Vec(n0 + (dog ? .26f * down : 0.f) + nod, .35f * glance + side - .10f * b.turn, 0));
    m[3] = m[2] * pivot(Q.neck1, Vec(n1, .35f * glance + side, 0));
    m[4] = m[3] * pivot(Q.poll, Vec(hd + chew - nod, .55f * glance, .10f * glance));
    // the ears: each its own way, forward when it stares, laid back at a run
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1.f : -1.f, tw = glm::smoothstep(.93f, 1.f, std::sin(t * (1.9f + .37f * i) + 2.1f * i + float(b.rank)));
        m[5 + i] = m[4] * pivot(dog ? Q.poll + Vec(s * .050f, .044f, .004f) : Q.poll + Vec(s * (deer ? .022f : .012f), .02f, .005f), dog ? Vec(.10f * go * std::sin(2 * c + 1.f) + .35f * down, 0, s * (.10f * tw + .06f * go * std::sin(2 * c))) : Vec(-.75f * run + .16f * b.up - (deer ? 0.f : .35f * (1 - b.up)), s * (-.30f * b.up + .45f * tw + .20f * std::sin(t * .7f + 2.f * i)), s * .22f * tw));
    }
    const Vec joints[2][4] = { { Q.front[0], Q.front[1], Q.front[2], Q.front[3] }, { Q.hind[0], Q.hind[1], Q.hind[2], Q.hind[3] } };
    for (int k = 0; k < 4; ++k) {
        const bool rear = k >= 2; const float s = (k & 1) ? 1.f : -1.f; const int base = 7 + 4 * k; const Vec x(s * (rear ? Q.hx : Q.fx), 0, 0);
        const Vec a0 = joints[rear][0] + x, b0 = joints[rear][1] + x, h0 = joints[rear][2] + x, f0 = joints[rear][3] + x;
        // a walk: four beats, hind before fore on each side; a run: the hind pair together, then the fore pair (a hare walks so too)
        const bool pairs = !deer || run > .5f;
        const float phase = glm::fract(b.step + (pairs ? (rear ? .50f : 0.f) + (s > 0 ? .09f : 0.f) : (s > 0 ? .5f : 0.f) + (rear ? .22f : 0.f)));
        const float duty = glm::mix(deer ? .64f : .55f, .24f, run), stride = glm::mix(R.stride, R.run_stride, run) * unit, reach = .5f * duty * stride;
        const float u = glm::clamp((phase - duty) / (1 - duty), 0.f, 1.f), swing = std::sin(u * 3.14159265f), e = u * u * (3 - 2 * u);
        const float z = phase < duty ? -reach + phase * stride : reach - 2 * reach * e + glm::mix(1.f, .15f, run) * stride * (1 - duty) * (2 * u * u * u - 3 * u * u + u);      // (it leaves the ground and meets it again at the ground's own speed)
        // (standing, the feet are not in a row)
        const float idle = (1 - go) * .035f * leg * (((k + b.rank) % 3) - 1.f);
        Vec paw = f0 + Vec(-s * .10f * x.x * s * (walk + run), swing * swing * go * leg * glm::mix(.13f, .30f, run), z * go + idle + (rear ? -1.f : .6f) * (deer ? 0.f : .03f * down));
        paw.y += run * glm::smoothstep(0.f, 1.f, hop / (.13f * leg)) * .04f * leg;
        const float fold = go * swing * (rear ? glm::mix(-.35f, -.75f, run) : glm::mix(-.75f, -1.35f, run)) + go * .35f * (paw.z - f0.z) / leg;
        Vec cannon = Vec(glm::rotate(Mat(1), fold, Vec(1, 0, 0)) * glm::vec4(h0 - f0, 0));
        const Vec A = point(m[rear ? 0 : 1], a0); const float l1 = glm::distance(a0, b0), l2 = glm::distance(b0, h0);
        Vec h = paw + cannon; Vec d = h - A; const float D = glm::length(d), most = .99f * (l1 + l2);
        const float least = 1.04f * std::abs(l1 - l2) + .02f * (l1 + l2);
        if (D > most) { h = A + d * (most / D); paw = h - cannon; } else if (D < least) { h = A + d * (least / std::max(D, 1e-4f)); paw = h - cannon; }
        const Vec B = knee(A, h, l1, l2, rear ? -1.f : 1.f);
        m[base] = align_bone(a0, b0, A, B); m[base + 1] = align_bone(b0, h0, B, h); m[base + 2] = align_bone(h0, f0, h, paw);
        m[base + 3] = translate_by(paw - f0) * pivot(f0, Vec(go * swing * (u < .6f ? -.9f : .25f), 0, 0));
    }
    m[23] = m[0] * pivot(Q.tail, Vec((deer ? 1.3f : .3f) * run + .10f * std::sin(t * 1.3f), (glm::smoothstep(.75f, 1.f, std::sin(t * .83f + float(b.rank))) * .7f) * std::sin(t * 17.f), 0));
    if (dog) m[23] = m[0] * pivot(Q.tail, Vec(-.18f + .30f * down - .22f * b.afraid, .52f * b.afraid * std::sin(t * 13.5f), 0));      // (the tail goes to and fro as it is pleased: b.afraid is that here)
    m[24] = b.stag ? m[4] : m[4] * translate_by(Q.poll) * glm::scale(Mat(1), Vec(.0001f)) * translate_by(-Q.poll);
    return m;
}

inline Skeleton pose_crow(const wild::Animal& b) {
    constexpr float tau = 6.2831853f;
    Skeleton m; m.fill(Mat(1)); const float t = b.clock, air = b.air; const Vec hip(0, .120f, -.005f), neck(0, .190f, -.095f), head(0, .235f, -.135f), tail(0, .140f, .11f);
    const Mat gone = glm::scale(Mat(1), Vec(.0001f));
    if (air > 0) {
        // the stroke: down slow with the wing spread, up quick with the hand half closed; the tip follows the arm
        const float p = b.flap * tau, amp = b.spread, stroke = amp * (.72f * std::cos(p)) + (1 - amp) * .10f + .06f, lag = amp * .48f * std::cos(p - .9f), upstroke = amp * std::max(0.f, -std::sin(p));
        m[0] = translate_by(Vec(0, -.022f * amp * std::cos(p), 0)); m[1] = m[0] * pivot(neck, Vec(-.42f * air, 0, 0)); m[2] = m[1] * pivot(head, Vec(.32f * air - .5f * b.climb, .25f * std::sin(t * 1.7f) - .1f * b.turn, 0));
        for (int i = 0; i < 2; ++i) {
            const float s = i ? 1.f : -1.f; const int k = 3 + 3 * i;
            m[k] = m[0] * pivot(Vec(s * .030f, .185f, -.05f), Vec(0, -s * .10f * upstroke, s * stroke));
            m[k + 1] = m[k] * pivot(Vec(s * .172f, .190f, -.065f), Vec(0, s * .30f * upstroke, s * (.55f * lag - .45f * upstroke)));
            m[k + 2] = m[k + 1] * pivot(Vec(s * .300f, .187f, -.060f), Vec(.15f * lag, -s * .55f * upstroke, s * (.70f * lag - .30f * upstroke)));
            m[10 + i] = m[0] * pivot(Vec(s * .024f, .125f, -.01f), Vec(-1.1f * air, 0, 0)); m[12 + i] = m[10 + i] * pivot(Vec(s * .025f, .088f, -.010f), Vec(-.45f * air, 0, 0));
        }
        const float brake = b.mode == wild::Settle ? glm::smoothstep(5.f, 1.5f, b.speed) : 0.f;
        m[9] = m[0] * pivot(tail, Vec(-.35f * brake + .12f, 0, .25f * b.bank)); m[14] = m[0] * translate_by(hip) * gone * translate_by(-hip);
        return m;
    }
    const float go = glm::smoothstep(0.f, .12f, b.speed), c = b.step * tau, peck = b.down * glm::smoothstep(.25f, .6f, std::sin(t * 1.1f + 2.3f * float(b.rank))), dab = peck * (.5f + .5f * std::sin(t * 9.f));
    const float beat = std::floor(t * 1.4f), into = glm::smoothstep(0.f, .09f, t * 1.4f - beat); const auto hold = [&](float n) { return 2.f * wild::unit(b.seed & 0xffffu, uint32_t(n) & 0xffffu) - 1.f; };
    const float glance = glm::mix(hold(beat), hold(beat + 1), into) * (1 - peck);
    m[0] = translate_by(Vec(go * .006f * std::sin(c), go * .004f * std::cos(2 * c), 0)) * pivot(hip, Vec(-.62f * peck - .10f * dab + .10f * b.up, 0, go * .09f * std::sin(c)));
    m[1] = m[0] * pivot(neck, Vec(-.75f * peck - .2f * dab + .14f * b.up, .5f * glance, 0)) * translate_by(Vec(0, 0, go * .010f * std::sin(2 * c)));
    m[2] = m[1] * pivot(head, Vec(-.25f * peck, .7f * glance, .2f * glance));
    for (int i = 0; i < 2; ++i) {
        const float s = i ? 1.f : -1.f; const Vec sh(s * .03f, .185f, -.05f); const Mat off = m[0] * translate_by(sh) * gone * translate_by(-sh);
        m[3 + 3 * i] = m[4 + 3 * i] = m[5 + 3 * i] = off;
        const float ph = glm::fract(b.step + .5f * i), u = glm::clamp((ph - .6f) / .4f, 0.f, 1.f), stride = wild::kReact[wild::Crow].stride, A = .3f * stride;
        const Vec d(0, go * .022f * std::sin(u * 3.14159265f), go * (ph < .6f ? -A + ph * stride : A - 2 * A * u * u * (3 - 2 * u)));
        m[12 + i] = translate_by(d); m[10 + i] = m[0];
    }
    m[9] = m[0] * pivot(tail, Vec(.10f * std::sin(t * 2.7f) * b.up, 0, 0)); m[14] = m[0];
    return m;
}
inline Skeleton pose(const wild::Animal& b) { return b.kind == wild::Crow ? pose_crow(b) : pose_quad(b); }
}  // namespace vibe::wild_rig
