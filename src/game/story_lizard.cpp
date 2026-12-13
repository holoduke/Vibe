// The intro's lizard: its step and its pose (game/story_lizard.h has what they are and the small helpers).
// Out of the header since 2026-12-13: lizard_pose alone was 8 s of the optimiser in every file that used it.
#include "game/story_lizard.h"

namespace vibe::game::story {

void lizard_step(Lizard& L, const std::vector<LizardAct>& acts, float dt, const std::function<float(float, float)>& surface) {
    L.time += dt;
    while (L.next < acts.size() && acts[L.next].t <= L.time) {
        const LizardAct& A = acts[L.next];
        if (A.what == "at") {
            if (A.has_at) L.pos = A.at;
            if (A.has_yaw) L.yaw = A.yaw;
            L.act = -1; L.speed = 0.0f; L.stride_k = 0.0f; L.tail_init = false;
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
            // (a walk in bursts: 0.28 s of going, 0.22 s of stillness; the going pace makes the distance in the time)
            const float T = std::max(A.b, 0.1f);
            const float cyc = std::fmod(L.act_t, 0.5f);
            want_speed = cyc < 0.28f ? dist / (T * 0.56f) * 1.05f : 0.0f;
            snap_stop = cyc >= 0.28f;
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
    if (!L.tail_init) { for (float& y : L.tail_yaw) y = L.yaw; L.tail_init = true; }
    float parent = L.yaw;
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
    const float s = std::sin(L.phase);
    const float sk = L.stride_k;
    // the trunk sways with the gait; at rest only a breath (a lizard at rest is still)
    const float sway = sk * glm::radians(L.fast ? 11.0f : 8.0f) * s;
    const float yaw = L.yaw + sway;
    const vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    // the push-up: the front of the trunk rises on straightened front legs and drops, n times
    float bob = 0.0f;
    if (L.bob_t >= 0.0f && L.bob_n > 0) {
        const float u = L.bob_t / L.bob_dur * float(L.bob_n);
        bob = std::pow(std::max(0.0f, std::sin(std::fmod(u, 1.0f) * 3.14159265f)), 0.7f);
    }
    // (raised a little while it runs: the legs straighten; a breath lifts the trunk by a fraction of a millimetre)
    const float lift = ((L.fast ? 0.0035f : 0.0010f) * sk + 0.00035f * std::sin(t * 2.4f) * (1.0f - sk)) * liz::kS;
    const float chest = glm::radians(13.0f) * bob;                 // the trunk pitched up about the hips
    mat4 B(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(L.pos + vec3(0.0f, lift - 0.0004f * liz::kS, 0.0f), 1.0f));
    if (surface) B = liz_on_surface(L.pos, fwd, right, lift - 0.0004f * liz::kS, surface);
    B = B * translate(mat4(1.0f), liz::leg(2) * vec3(0, 1, 1)) * rotate(mat4(1.0f), chest, vec3(1, 0, 0)) * translate(mat4(1.0f), -liz::leg(2) * vec3(0, 1, 1));
    P.part[liz::kBody] = B;
    // the head: up off the ground at rest (it looks about), its turn held against the trunk's sway, raised when peeking
    const float hu = L.head_dur > 0.0f ? L.head_t / L.head_dur : 1.0f;
    const float head_yaw = L.head_from + (L.head_to - L.head_from) * liz_snap(hu) - 0.7f * sway;
    const float head_pitch = glm::radians(9.0f) * (1.0f - sk) + (L.peek ? glm::radians(8.0f) : 0.0f) + (L.fast ? glm::radians(-3.0f) : 0.0f)
                             - chest * 0.6f;
    const mat4 H = B * translate(mat4(1.0f), liz::neck()) * rotate(mat4(1.0f), -head_yaw, vec3(0, 1, 0)) * rotate(mat4(1.0f), head_pitch, vec3(1, 0, 0));
    P.part[liz::kHead] = H;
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
    mat4 T = B;
    vec3 prev(0.0f);
    float acc = yaw;                    // (the heading the chain has so far)
    for (int k = 0; k < liz::kTails; ++k) {
        const float wave = sk * glm::radians(L.fast ? 13.0f : 9.0f) * std::sin(L.phase - 0.8f * float(k + 1)) * (0.7f + 0.15f * float(k));
        const float follow = L.tail_init ? (L.tail_yaw[k] - acc) : 0.0f;        // (positive yaw = to its LEFT here: the rotation's sign)
        const float drift = glm::radians(1.2f) * std::sin(t * 0.45f + float(k)) * (1.0f - sk);
        const float a = rest[k] * (1.0f - 0.7f * sk) + wave + drift - follow + (k == 0 ? -sway * 0.8f : 0.0f);
        T = T * translate(mat4(1.0f), liz::tail(k) - prev) * rotate(mat4(1.0f), a, vec3(0, 1, 0));
        if (surface) {      // (down - or up - onto the surface under the segment's end, its own thickness over it)
            const vec3 end = k + 1 < liz::kTails ? liz::tail(k + 1) - liz::tail(k) : vec3(0.0f, -0.0016f, 0.034f) * liz::kS;
            const float len = glm::length(end);
            const vec3 e = vec3(T * glm::vec4(end, 1.0f));
            const float want = surface(e.x, e.z) + (k + 1 < liz::kTails ? liz::tail(k + 1).y : 0.0022f * liz::kS) * 0.85f;
            const float d = std::asin(std::clamp((e.y - want) / std::max(len, 1e-4f), -0.6f, 0.6f));
            T = T * rotate(mat4(1.0f), d, vec3(1, 0, 0));
        }
        if (k == 0) T = T * rotate(mat4(1.0f), -chest, vec3(1, 0, 0));      // (the tail stays on the ground through a push-up)
        acc -= a;
        prev = liz::tail(k);
        P.part[liz::kTail1 + k] = T;
    }
    // the legs: diagonal pairs (front left + back right, then the others) swing forward and back about the shoulder,
    // the one swinging forward lifted; in a push-up the front legs straighten (roll down under the chest)
    for (int k = 0; k < 4; ++k) {
        const bool left = (k % 2) == 0, front = k < 2;
        const bool pair_a = (k == 0 || k == 3);
        const float ph = pair_a ? 0.0f : 3.14159265f;
        const float sw = sk * glm::radians(L.fast ? 34.0f : 26.0f) * std::sin(L.phase + ph);
        const float up = sk * glm::radians(L.fast ? 24.0f : 18.0f) * std::max(0.0f, std::cos(L.phase + ph));
        const float push = front ? glm::radians(38.0f) * bob : 0.0f;
        const mat4 J = B * translate(mat4(1.0f), liz::leg(k))
                     * rotate(mat4(1.0f), (front ? chest : 0.0f) * -1.0f, vec3(1, 0, 0))
                     * rotate(mat4(1.0f), left ? -sw : sw, vec3(0, 1, 0))
                     * rotate(mat4(1.0f), left ? -(up - push) : (up - push), vec3(0, 0, 1));
        P.part[liz::kLegFL + k] = J;
    }
    return P;
}

}  // namespace vibe::game::story
