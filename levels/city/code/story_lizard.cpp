// The intro's lizard: its step and its pose (levels/city/code/story_lizard.h has what they are and the small helpers).
// Out of the header since 2026-12-13: lizard_pose alone was 8 s of the optimiser in every file that used it.
#include "story_lizard.h"
#include "engine/fn_part.h"

namespace vibe::game::story {

namespace {
constexpr float kLidSign = 1.0f;      // (which way round the eye's long axis is down)
float hash1(uint32_t n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return float(n >> 8) / 16777216.0f; }
glm::vec3 heading(float yaw) { return glm::vec3(std::sin(yaw), 0.0f, -std::cos(yaw)); }
// where a foot stands under a body at rest (level, world)
glm::vec3 foot_home(const Lizard& L, int k, float bend) {
    const glm::vec3 w = glm::vec3(liz::spine(liz::leg(k).z, bend) * glm::vec4(liz::wrist(k), 1.0f)), f = heading(L.yaw), r(-f.z, 0.0f, f.x);
    return L.pos + r * w.x - f * w.z;
}
// THE FEET. A foot stands still on the ground until the body has gone half a step past it, then it is swung over to half a
// step ahead of where it will be under the body. The diagonal one goes with it; its neighbour across the body never.
// Stopped, the foot in the air is set down and the others stay as they are: it freezes in mid-step, as lizards do.
void feet_step(Lizard& L, float dt) {
    const glm::vec3 f = heading(L.yaw), r(-f.z, 0.0f, f.x);
    if (!L.feet) {
        for (int k = 0; k < 4; ++k) {      // (not a figure on a plinth: each foot a little out of true)
            L.foot[k] = foot_home(L, k, 0.0f) + f * ((k == 0 || k == 3 ? 0.005f : -0.006f) * liz::kS); L.air[k] = -1.0f; L.lift[k] = 0.0f;
            L.yaw_off[k] = (hash1(uint32_t(k) + 7u) - 0.5f) * 0.35f; L.foot_yaw[k] = L.yaw + L.yaw_off[k];
        }
        L.feet = true; L.last_yaw = L.yaw;
    }
    const float duty = L.fast ? 0.30f : 0.64f, stride = L.fast ? 0.100f : 0.044f, half = 0.5f * duty * stride;
    const float go = std::clamp(L.speed / 0.04f, 0.0f, 1.0f);
    float ahead[4]; bool lift[4] = {};
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 d = L.foot[k] - foot_home(L, k, 0.0f);
        ahead[k] = glm::dot(d, f);
        if (L.air[k] >= 0.0f) continue;
        lift[k] = (L.speed > 0.01f && ahead[k] < -half) || std::abs(glm::dot(d, r)) > 0.010f * liz::kS || std::abs(ahead[k]) > 0.019f * liz::kS;
    }
    for (int k = 0; k < 4; ++k) {
        const int mate = 3 - k, across = k ^ 1;
        if (!lift[k] || L.air[k] >= 0.0f || (!L.fast && L.air[across] >= 0.0f && L.air[across] < 0.8f)) continue;
        L.air[k] = 0.0f; L.foot_from[k] = L.foot[k];
        if (L.speed > 0.01f && L.air[mate] < 0.0f && L.air[mate ^ 1] < 0.0f && ahead[mate] < -0.35f * half) { L.air[mate] = 0.0f; L.foot_from[mate] = L.foot[mate]; }
    }
    for (int k = 0; k < 4; ++k) {
        if (L.air[k] < 0.0f) continue;
        const float T = std::clamp((1.0f - duty) * stride / std::max(L.speed, 0.01f), 0.022f, 0.13f);
        L.air[k] = std::min(L.air[k] + dt / T, 1.0f);
        const float u = L.air[k], e = u * u * (3.0f - 2.0f * u);
        const glm::vec3 to = foot_home(L, k, 0.0f) + f * (L.speed * T * (1.0f - u) + half * go);
        L.foot[k] = glm::mix(L.foot_from[k], to, e);
        L.foot_yaw[k] += std::remainder(L.yaw + L.yaw_off[k] - L.foot_yaw[k], 6.2831853f) * std::min(1.0f, dt * 40.0f);
        L.lift[k] = std::sin(u * 3.14159265f) * (L.fast ? 0.0065f : 0.0042f) * liz::kS;
        if (u >= 1.0f) { L.air[k] = -1.0f; L.lift[k] = 0.0f; }
    }
    // the spine: the hips turn with the hind feet, the shoulders with the front ones; a turn of the whole body starts at its front
    const float rate = std::remainder(L.yaw - L.last_yaw, 6.2831853f) / std::max(dt, 1e-5f);
    L.last_yaw = L.yaw;
    L.turn += (std::clamp(-0.045f * rate, -0.40f, 0.40f) - L.turn) * (1.0f - std::exp(-dt / 0.030f));
    const float gait = ((ahead[2] - ahead[3]) + (ahead[1] - ahead[0])) / (4.0f * std::max(half, 1e-4f));
    const float want = std::clamp(gait, -1.2f, 1.2f) * (L.fast ? 0.46f : 0.52f) + L.turn;
    L.bend += (std::clamp(want, -liz::kBendMax, liz::kBendMax) - L.bend) * (1.0f - std::exp(-dt / (L.fast ? 0.016f : 0.050f)));
    // lying down after a while, up again at once; the breath
    L.still = L.speed > 0.005f || L.bob_t >= 0.0f ? 0.0f : L.still + dt;
    L.lie += ((L.still > 0.45f ? 1.0f : 0.0f) - L.lie) * (1.0f - std::exp(-dt / (L.still > 0.0f ? 0.22f : 0.035f)));
    L.effort += ((L.fast && L.speed > 0.1f ? 1.0f : L.speed > 0.01f ? 0.35f : 0.0f) - L.effort) * (1.0f - std::exp(-dt / (L.speed > 0.01f ? 0.15f : 3.0f)));
    L.breath = std::fmod(L.breath + dt * (0.75f + 1.6f * L.effort), 1.0f);
}
}  // namespace

void lizard_step(Lizard& L, const std::vector<LizardAct>& acts, float dt, const std::function<float(float, float)>& surface) {
    if (dt > 1.0f / 230.0f) {      // (a run is 16 steps a second: the feet need finer time than the picture)
        const int n = int(std::ceil(dt * 240.0f - 1e-3f));
        for (int i = 0; i < n; ++i) lizard_step(L, acts, dt / float(n), surface);
        return;
    }
    L.time += dt;
    while (L.next < acts.size() && acts[L.next].t <= L.time) {
        const LizardAct& A = acts[L.next];
        if (A.what == "at") {
            if (A.has_at) L.pos = A.at;
            if (A.has_yaw) L.yaw = A.yaw;
            L.act = -1; L.speed = 0.0f; L.stride_k = 0.0f; L.tail_init = false; L.feet = false; L.bend = L.turn = 0.0f; L.still = 1.0f; L.lie = 1.0f;
        } else if (A.what == "head") {
            L.head_from = L.head_from + (L.head_to - L.head_from) * liz_snap(L.head_dur > 0 ? L.head_t / L.head_dur : 1.0f);
            L.head_to = glm::radians(A.a); L.head_t = 0.0f; L.head_dur = std::max(A.b, 0.05f);
        } else if (A.what == "tongue") {
            L.tongue_t = 0.0f;
        } else if (A.what == "bob") {
            L.bob_t = 0.0f; L.bob_n = std::max(1, int(A.a + 0.5f)); L.bob_dur = std::max(A.b, 0.2f);
        } else {          // walk, peek, dart
            L.act = int(L.next); L.act_t = 0.0f; L.moved = 0.0f;
            L.fast = A.what == "dart"; L.peek = A.what == "peek";
            L.yaw_from = L.yaw; L.yaw_to = L.yaw + (L.fast ? glm::radians(A.a) : 0.0f);
        }
        ++L.next;
    }
    L.head_t += dt;
    if (L.tongue_t >= 0.0f) { L.tongue_t += dt; if (L.tongue_t > 0.55f) L.tongue_t = -1.0f; }
    if (L.bob_t >= 0.0f) { L.bob_t += dt; if (L.bob_t > L.bob_dur) L.bob_t = -1.0f; }
    float want_speed = 0.0f;
    bool snap_stop = false;
    if (L.act >= 0) {
        const LizardAct& A = acts[size_t(L.act)];
        L.act_t += dt;
        const float dist = L.fast ? A.b : A.a;
        if (L.fast) {
            const float u = std::clamp(L.act_t / 0.10f, 0.0f, 1.0f);
            L.yaw = L.yaw_from + (L.yaw_to - L.yaw_from) * u * u * (3.0f - 2.0f * u);
            want_speed = L.act_t < 0.06f ? 0.0f : 2.4f;
        } else if (L.peek) {
            const float T = std::max(A.b, 0.1f);
            want_speed = dist / T * 1.15f * std::clamp(L.act_t / 0.25f, 0.0f, 1.0f);
        } else {
            // (a walk in bursts: 0.45 s of going, 0.35 s of stillness; the going pace makes the distance in the time)
            const float T = std::max(A.b, 0.1f);
            const float cyc = std::fmod(L.act_t, 0.8f);
            const float go = (std::floor(T / 0.8f) * 0.45f + std::min(std::fmod(T, 0.8f), 0.45f)) / T;
            want_speed = cyc < 0.45f ? dist / (T * go) * 1.08f * (0.75f + 0.5f * std::sin(cyc / 0.45f * 3.14159265f)) / 1.068f : 0.0f;
            snap_stop = cyc >= 0.45f;
        }
        if (L.moved >= dist) { L.act = -1; want_speed = 0.0f; snap_stop = true; }
    }
    // (a dart starts at once; a burst starts at once and stops dead; a peek eases)
    const float tau = (L.fast || (!L.peek && L.act >= 0) || snap_stop) ? 0.035f : 0.15f;
    const float k = 1.0f - std::exp(-dt / tau);
    L.speed += (want_speed - L.speed) * k;
    if (want_speed == 0.0f && L.speed < 0.004f) L.speed = 0.0f;
    const float step = L.speed * dt;
    L.moved += step;
    L.pos += glm::vec3(std::sin(L.yaw), 0.0f, -std::cos(L.yaw)) * step;
    const float stride = L.fast ? 0.10f : 0.05f;
    L.phase = std::fmod(L.phase + step / stride * 6.2831853f, 6.2831853f * 64.0f);
    const float sk_to = L.speed > 0.005f ? 1.0f : 0.0f;
    L.stride_k += (sk_to - L.stride_k) * (1.0f - std::exp(-dt / 0.06f));
    // the tail: each segment's heading follows the one before it, a little later the further down (on a dart's turn
    // the tail swings wide and comes round after the body)
    feet_step(L, dt);
    const float hips = L.yaw - liz::arc(liz::tail(0).z, L.bend).a;
    if (!L.tail_init) { for (float& y : L.tail_yaw) y = L.yaw; L.tail_init = true; }
    float parent = hips;
    for (int s = 0; s < liz::kTails; ++s) {
        const float tau_s = 0.035f + 0.022f * float(s) + (L.speed > 0.5f ? 0.0f : 0.02f);
        L.tail_yaw[s] += (parent - L.tail_yaw[s]) * (1.0f - std::exp(-dt / tau_s));
        // (a segment cannot fold back on the one before)
        L.tail_yaw[s] = parent + std::clamp(L.tail_yaw[s] - parent, glm::radians(-55.0f), glm::radians(55.0f));
        parent = L.tail_yaw[s];
    }
    if (surface) {
        const float h = surface(L.pos.x, L.pos.z);
        // (onto a lower surface it drops quickly, onto a higher one it climbs as fast as it goes)
        L.pos.y = L.pos.y > h ? std::max(h, L.pos.y - dt * 1.2f) : h;
    }
}

LizardPose lizard_pose(const Lizard& L, const std::function<float(float, float)>& surface) {
    using glm::mat4; using glm::vec3; using glm::rotate; using glm::translate;
    LizardPose P;
    const float t = L.time;
    const float sk = L.stride_k;
    const float yaw = L.yaw;
    const vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    // the push-up: the front of the trunk rises on straightened front legs and drops, n times
    float bob = 0.0f;
    if (L.bob_t >= 0.0f && L.bob_n > 0) {
        const float u = L.bob_t / L.bob_dur * float(L.bob_n);
        bob = std::pow(std::max(0.0f, std::sin(std::fmod(u, 1.0f) * 3.14159265f)), 0.7f);
    }
    // (its belly just clears the ground at a walk, a little higher at a run; a breath lifts the trunk by a fraction of a millimetre)
    // (one breath: in quickly, out, a pause)
    const float br = L.breath < 0.6f ? std::sin(L.breath / 0.6f * 3.14159265f) : 0.0f;
    const float lie = L.lie * (1.0f - bob);
    const float lift = (glm::mix(-0.0018f, L.fast ? 0.0010f : -0.0030f, sk) + 0.00022f * br * (1.0f - sk) - 0.0032f * lie) * liz::kS;
    const float chest = glm::radians(13.0f) * bob + glm::radians(3.5f) * lie;                 // the trunk pitched up about the hips
    mat4 B(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(L.pos + vec3(0.0f, lift - 0.0004f * liz::kS, 0.0f), 1.0f));
    if (surface) B = liz_on_surface(L.pos, fwd, right, lift - 0.0004f * liz::kS, surface);
    B = B * translate(mat4(1.0f), liz::leg(2) * vec3(0, 1, 1)) * rotate(mat4(1.0f), chest, vec3(1, 0, 0)) * translate(mat4(1.0f), -liz::leg(2) * vec3(0, 1, 1));
    // (the belly is the lowest thing of a lizard lying down, never in the stone: lifted by what the crown of the stone needs)
    P.bend = L.bend;
    {   // (the throat pumps: a lizard breathes with it - some seconds of quick beats, a rest, faster after a run)
        const float bout = glm::smoothstep(-0.35f, 0.15f, std::sin(t * 1.15f) + 0.8f * L.effort), beat = std::sin(t * (9.0f + 6.0f * L.effort));
        P.throat = bout * (0.5f + 0.5f * beat) * (1.0f - sk);
    }
    const float widen = br * (0.020f + 0.025f * L.effort);        // the flanks go out with each breath
    P.part[liz::kBody] = B * glm::scale(mat4(1.0f), vec3(1.0f + widen, 1.0f + 0.4f * widen, 1.0f));
    const mat4 Bn = B * liz::spine(liz::neck().z, L.bend);
    // (at rest it looks about in small jerks: a new place every second or so, gone to in a twentieth of a second, held dead still)
    float small_yaw = 0.0f, small_pitch = 0.0f;
    {
        const float beat = 0.95f, at = t / beat; const uint32_t n = uint32_t(at);
        const auto place = [](uint32_t i, uint32_t salt, float k) { return (hash1(i * 31u + salt) - 0.5f) * k; };
        const float e = liz_snap((at - float(n) - 0.6f * hash1(n * 7u + 3u)) * beat / 0.075f);
        small_yaw = glm::mix(place(n, 1u, 0.13f), place(n + 1u, 1u, 0.13f), e) * (1.0f - sk);
        small_pitch = glm::mix(place(n, 2u, 0.075f), place(n + 1u, 2u, 0.075f), e) * (1.0f - sk);
    }
    // the lower lid: up and down in a sixth of a second, every few seconds, now and then twice
    {
        const float beat = 3.3f; const uint32_t n = uint32_t(t / beat);
        float u = t - float(n) * beat - (0.3f + 2.2f * hash1(n + 91u));
        if (hash1(n + 17u) > 0.65f && u > 0.28f) u -= 0.28f;
        P.lid = u > 0.0f && u < 0.17f ? std::sin(u / 0.17f * 3.14159265f) : 0.0f;
        P.lid = std::min(1.0f, 1.35f * P.lid);
    }
    // the head: up off the ground at rest (it looks about), its turn held against the trunk's sway, raised when peeking
    const float hu = L.head_dur > 0.0f ? L.head_t / L.head_dur : 1.0f;
    const float head_yaw = L.head_from + (L.head_to - L.head_from) * liz_snap(hu) + 0.85f * liz::arc(liz::neck().z, L.bend).a + small_yaw;
    const float head_pitch = glm::radians(9.0f) * (1.0f - sk) + (L.peek ? glm::radians(8.0f) : 0.0f) + (L.fast ? glm::radians(-3.0f) : 0.0f)
                             - chest * 0.6f + small_pitch;
    // (it tilts its head into a look aside: one eye down to the thing, one up to the sky)
    const float head_roll = -0.30f * (L.head_from + (L.head_to - L.head_from) * liz_snap(hu)) - 0.5f * small_yaw;
    const mat4 H = Bn * translate(mat4(1.0f), liz::neck()) * rotate(mat4(1.0f), -head_yaw, vec3(0, 1, 0)) * rotate(mat4(1.0f), head_pitch, vec3(1, 0, 0)) * rotate(mat4(1.0f), head_roll, vec3(0, 0, 1));
    P.part[liz::kHead] = H;
    for (int s = 0; s < 2; ++s) {
        const vec3 along = glm::normalize(liz::g(s ? 0.24783f : 0.24783f, s ? -0.9688f : 0.9688f, 0.0f));
        P.part[liz::kLidL + s] = H * translate(mat4(1.0f), liz::eye(s) - liz::neck()) * rotate(mat4(1.0f), glm::radians(125.0f) * (1.0f - P.lid) * kLidSign, along);
    }
    // the tongue: two flicks in half a second
    float tg = 0.0f;
    if (L.tongue_t >= 0.0f) {
        const float u = L.tongue_t;
        tg = std::max(0.0f, std::sin(std::min(u, 0.20f) / 0.20f * 3.14159f));
        if (u > 0.25f) tg = std::max(0.0f, std::sin(std::min(u - 0.25f, 0.20f) / 0.20f * 3.14159f)) * 0.85f;
    }
    P.tongue = tg;
    // (2026-12-11, liz4) It leaves the mouth LEVEL-TO-DOWN in the world, whatever the head's pitch: straight along the head's
    // axis, a head raised 9 - 17 degrees (on a trunk the stone tilts further) sent the tip 6 - 8 mm up - higher than the
    // top of the head, and seen head-on it stood over the head. The turn is about the point where it leaves the lips.
    P.part[liz::kTongue] = H * translate(mat4(1.0f), liz::snout() - liz::neck()) * rotate(mat4(1.0f), liz_tongue_pitch(H), vec3(1, 0, 0)) * glm::scale(mat4(1.0f), vec3(1.0f, 1.0f, std::max(tg, 0.02f)))
                           * translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.003f * liz::kS));      // (its root a little inside the mouth)
    // the tail: a rest curve (an S lying on the ground), the heading lag of every segment, a wave down it with the gait
    const float rest[liz::kTails] = { glm::radians(5.0f), glm::radians(8.0f), glm::radians(6.0f), glm::radians(-4.0f), glm::radians(-9.0f) };
    mat4 T = B * liz::spine(liz::tail(0).z, L.bend);
    vec3 prev(0.0f);
    float acc = yaw - liz::arc(liz::tail(0).z, L.bend).a;                    // (the heading the chain has so far)
    vibe::fn_part([&] {
    for (int k = 0; k < liz::kTails; ++k) {
        const float wave = sk * glm::radians(L.fast ? 13.0f : 9.0f) * std::sin(L.phase - 0.8f * float(k + 1)) * (0.7f + 0.15f * float(k));
        const float follow = L.tail_init ? (L.tail_yaw[k] - acc) : 0.0f;        // (positive yaw = to its LEFT here: the rotation's sign)
        const float drift = glm::radians(1.2f) * std::sin(t * 0.45f + float(k)) * (1.0f - sk);
        const float a = rest[k] * (1.0f - 0.7f * sk) + 0.6f * wave + drift - follow;
        T = T * translate(mat4(1.0f), liz::tail(k) - prev) * rotate(mat4(1.0f), a, vec3(0, 1, 0));
        if (surface) {      // (down - or up - onto the surface under the segment's end, its own thickness over it)
            const vec3 end = k + 1 < liz::kTails ? liz::tail(k + 1) - liz::tail(k) : vec3(0.0f, -0.0016f, 0.034f) * liz::kS;
            const float len = glm::length(end);
            const vec3 e = vec3(T * glm::vec4(end, 1.0f));
            const float want = surface(e.x, e.z) + (k + 1 < liz::kTails ? liz::tail(k + 1).y : 0.0022f * liz::kS) * 0.85f;
            const float d = std::asin(std::clamp((e.y - want) / std::max(len, 1e-4f), -0.6f, 0.6f));
            T = T * rotate(mat4(1.0f), d, vec3(1, 0, 0));
        }
        if (k == 0 && !surface) T = T * rotate(mat4(1.0f), -chest, vec3(1, 0, 0));      // (the tail stays on the ground through a push-up)
        acc -= a;
        prev = liz::tail(k);
        P.part[liz::kTail1 + k] = T;
    }
    });
    // THE LEGS: the shoulder or hip where the spine has it, the foot where it stands; between them two links, the elbow up and
    // back, the knee up and forward, as they are in the model at rest.
    vibe::fn_part([&] {
    for (int k = 0; k < 4; ++k) {
        const vec3 S0 = liz::leg(k), E0 = liz::knee(k), W0 = liz::wrist(k);
        const mat4 G = B * liz::spine(S0.z, L.bend);
        const vec3 S = vec3(G * glm::vec4(S0, 1.0f));
        const float fy = L.feet ? L.foot_yaw[k] : yaw;
        const vec3 ff = heading(fy), fr(-ff.z, 0.0f, ff.x);
        vec3 W = L.feet ? L.foot[k] : L.pos + right * W0.x - fwd * W0.z;
        const float ground = surface ? surface(W.x, W.z) : L.pos.y;
        // (the foot lies on the slope under it)
        vec3 up(0.0f, 1.0f, 0.0f);
        if (surface) {
            constexpr float e = 0.005f;
            const float gx = (surface(W.x + e, W.z) - surface(W.x - e, W.z)) / (2.0f * e), gz = (surface(W.x, W.z + e) - surface(W.x, W.z - e)) / (2.0f * e);
            const float m = std::max(1.0f, std::sqrt(gx * gx + gz * gz) / 0.7f);
            up = glm::normalize(vec3(-gx / m, 1.0f, -gz / m));
        }
        W.y = ground + L.lift[k] + W0.y;
        // (two links: how far they reach, the corner between them)
        const float a = glm::length(E0 - S0), b = glm::length(W0 - E0);
        vec3 d = W - S; float D = glm::length(d);
        if (D > 0.995f * (a + b)) { W = S + d * (0.995f * (a + b) / D); d = W - S; D = glm::length(d); }
        const vec3 pole = glm::normalize(glm::mat3(G) * (E0 - 0.5f * (S0 + W0)));
        const auto corner = [](vec3 along, vec3 toward) { const vec3 x = glm::normalize(along), z = glm::normalize(glm::cross(x, toward)); return glm::mat3(x, glm::cross(z, x), z); };
        const vec3 u = d / std::max(D, 1e-6f), q = glm::normalize(pole - u * glm::dot(pole, u));
        const float ca = std::clamp((a * a + D * D - b * b) / (2.0f * a * std::max(D, 1e-6f)), -1.0f, 1.0f);
        const vec3 E = S + (u * ca + q * std::sqrt(1.0f - ca * ca)) * a;
        const vec3 rest_pole = E0 - 0.5f * (S0 + W0);
        const auto link = [&](vec3 at, vec3 now, vec3 rest) { mat4 m(corner(now, q) * glm::transpose(corner(rest, rest_pole))); m[3] = glm::vec4(at, 1.0f); return m; };
        P.part[liz::kLegFL + k] = link(S, E - S, E0 - S0);
        P.part[liz::kShinFL + k] = link(E, W - E, W0 - E0);
        // (in the air the toes hang; the frame: the slope's normal up, its own heading)
        const vec3 fx = glm::normalize(fr - up * glm::dot(fr, up)), fz = glm::cross(fx, up);
        mat4 F(glm::vec4(fx, 0.0f), glm::vec4(up, 0.0f), glm::vec4(fz, 0.0f), glm::vec4(W, 1.0f));
        P.part[liz::kFootFL + k] = F * rotate(mat4(1.0f), -std::min(0.7f, L.lift[k] / (0.0065f * liz::kS) * 0.7f), vec3(1, 0, 0));
    }
    });
    return P;
}

glm::mat4 lizard_station(const LizardPose& P, float z) {
    const auto about = [&](int part, glm::vec3 joint) { return P.part[part] * glm::translate(glm::mat4(1.0f), -joint); };
    const auto mixed = [](const glm::mat4& a, const glm::mat4& b, float k) { return k <= 0.0f ? a : k >= 1.0f ? b : a * (1.0f - k) + b * k; };
    const glm::mat4 trunk = P.part[liz::kBody] * liz::spine(z, P.bend);
    constexpr float kNeckW = 0.0075f * liz::kS, kTailW = 0.0140f * liz::kS;      // (how far the bend spreads either side of a joint; the tail's joints lie 32 mm apart)
    if (z < 0.0f) return mixed(about(liz::kHead, liz::neck()), trunk, glm::smoothstep(liz::neck().z - kNeckW, liz::neck().z + kNeckW, z));
    int k = 0;
    while (k + 1 < liz::kTails && z > liz::tail(k + 1).z - kTailW) ++k;
    const glm::mat4 before = k == 0 ? trunk : about(liz::kTail1 + k - 1, liz::tail(k - 1));
    return mixed(before, about(liz::kTail1 + k, liz::tail(k)), glm::smoothstep(liz::tail(k).z - kTailW, liz::tail(k).z + kTailW, z));
}

void lizard_skin(const LizardPose& P, int i, const std::vector<LizVertex>& rest, std::vector<LizVertex>& out) {
    out.resize(rest.size());
    const glm::vec3 joint = liz_skin_joint(i);
    const glm::mat4 back = glm::inverse(P.part[liz_skin_part(i)]);
    float z = 1e9f; glm::mat4 M(1.0f); glm::mat3 R(1.0f);
    for (size_t v = 0; v < rest.size(); ++v) {
        glm::vec3 p = rest[v].p + joint;
        if (p.z != z) { z = p.z; M = back * lizard_station(P, z); R = glm::mat3(M); }      // (a ring's vertices lie at one station)
        if (P.throat > 0.0f) {
            const float a = (-z / liz::kS - 0.0630f) / 0.0075f, under = std::clamp((0.0165f * liz::kS - p.y) / (0.0050f * liz::kS), 0.0f, 1.0f);
            if (std::abs(a) < 2.5f) p.y -= 0.0011f * liz::kS * P.throat * under * std::exp(-a * a);
        }
        out[v].p = glm::vec3(M * glm::vec4(p, 1.0f));
        out[v].n = glm::normalize(R * rest[v].n);
    }
}

}  // namespace vibe::game::story
