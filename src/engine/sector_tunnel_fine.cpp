// A TUNNEL'S SMALL THINGS (sector_tunnel_bay.h; the owner, 2026-12-28: "work on super high details of the tunnel inside"): what a driver
// never looks at and what makes it a place where people work - inspection gratings in the drain, covers in the walkway, conduits from the
// cable tray up to the lamps, a radiating cable on its clips, boxes with their glands, horns, cameras, a hydrant's door by each niche,
// studs along the middle line, plates with the metres, the rings' numbers.
// What is smaller than a hand is drawn in `f_` materials, which the manifest shows from near only (sector_roads_land.h kTunnelLines).
#include "engine/sector_tunnel_bay.h"

#include <string>

namespace vibe::sector_roads::kit {
namespace {
constexpr float kTray = 3.46f, kLampAt = 0.305f * kPi;

bool at_every(const Bay& B, int n, int which) { return B.whole && ((B.k % n) + n) % n == which; }

void bolt(Text& T, const char* m, const Frame& F, float r, float deep) {      // a hexagon head: its top and its sides
    for (int i = 0; i < 6; ++i) {
        const float a = kPi * float(i) / 3.0f, b = kPi * float(i + 1) / 3.0f, c = 0.5f * (a + b); const glm::vec3 n = F.d(std::cos(c), std::sin(c), 0.0f);
        T.curved(m, { F.p(r * std::cos(a), r * std::sin(a), 0.0f), n, {} }, { F.p(r * std::cos(b), r * std::sin(b), 0.0f), n, {} }, { F.p(r * std::cos(b), r * std::sin(b), deep), n, {} }, { F.p(r * std::cos(a), r * std::sin(a), deep), n, {} });
    }
    disc(T, m, F, r, deep, 6);
}
void saddle(Text& T, const Frame& F, float r, float off, float half) {      // a clip over a pipe that lies along the frame's y
    box(T, "s.f_steel", F, -r - 0.004f, r + 0.004f, -half, half, 0.0f, off + r + 0.004f, kAll & ~kBack);
    for (const float x : { -r - 0.016f, r + 0.016f }) box(T, "s.f_steel", F, x - 0.013f, x + 0.013f, -half, half, 0.0f, 0.004f, kAll & ~kBack);
}

void grating(const Bay& B, int e) {      // over a trap of the slot drain: a cast frame, bars across, black below
    const At& q = B.m[e]; const Frame F{ put(q, -0.075f, 0.0f), glm::normalize(glm::vec3(q.on.x, q.rise, q.on.y)), glm::vec3(q.out.x, 0.0f, q.out.y), glm::vec3(0, 1, 0) };
    plate(B.T, "s.f_dark", F, -0.36f, 0.36f, -0.085f, 0.085f, 0.0105f);
    for (const float y : { -0.0775f, 0.0775f }) box(B.T, "s.f_iron", F, -0.36f, 0.36f, y - 0.0125f, y + 0.0125f, 0.0f, 0.019f, kAll & ~kBack);
    for (const float x : { -0.3475f, 0.3475f, 0.0f }) box(B.T, "s.f_iron", F, x - 0.0125f, x + 0.0125f, -0.065f, 0.065f, 0.0f, 0.019f, kFront | kLeft | kRight);
    for (int i = 0; i < 16; ++i) { const float x = -0.3225f + 0.043f * float(i); if (std::abs(x) > 0.02f) box(B.T, "s.f_iron", F, x - 0.0085f, x + 0.0085f, -0.065f, 0.065f, 0.004f, 0.018f, kFront | kLeft | kRight); }
}
void cover(const Bay& B, int e) {      // a round cover in the walkway: a ring, a field of studs, two holes to lift it by
    const At& q = B.m[e]; const Frame F{ put(q, 0.60f, kKerb + 0.010f), glm::normalize(glm::vec3(q.on.x, q.rise, q.on.y)), glm::vec3(q.out.x, 0.0f, q.out.y), glm::vec3(0, 1, 0) };
    turned(B.T, "s.f_iron", F, { { 0.335f, 0.0f }, { 0.330f, 0.006f }, { 0.292f, 0.006f } }, 32); turned(B.T, "s.f_dark", F, { { 0.292f, 0.0035f }, { 0.286f, 0.0035f } }, 32); turned(B.T, "s.f_iron", F, { { 0.286f, 0.005f }, { 0.262f, 0.005f }, { 0.258f, 0.002f } }, 32);
    disc(B.T, "s.f_iron", F, 0.260f, 0.002f, 24);
    for (int i = -4; i <= 4; ++i) for (int j = -4; j <= 4; ++j) { const glm::vec2 c(0.056f * float(i), 0.056f * float(j)); if (glm::length(c) < 0.235f && !(j == 0 && std::abs(i) == 3)) { const Frame G = F.at(c.x, c.y, 0.0f); box(B.T, "s.f_iron", G, -0.017f, 0.017f, -0.017f, 0.017f, 0.002f, 0.007f, kAll & ~kBack); } }
    for (const float x : { -0.168f, 0.168f }) disc(B.T, "s.f_dark", F.at(x, 0.0f, 0.0f), 0.016f, 0.004f, 10);
}
void lifting_slots(const Bay& B, int e) {      // the walkway's slabs lie loose over the cables: two slots in each to take them up by
    const At& q = B.m[e]; for (const float on : { -1.18f, 1.18f }) { const Frame F{ put(q, 0.60f, kKerb + 0.0095f, on), glm::vec3(q.on.x, 0.0f, q.on.y), glm::vec3(q.out.x, 0.0f, q.out.y), glm::vec3(0, 1, 0) }; plate(B.T, "s.f_dark", F, -0.012f, 0.012f, -0.055f, 0.055f, 0.0f); }
}

void conduits(const Bay& B, int e) {      // two steel conduits under the tray, clipped at each bay's middle; the copper that earths it all
    const At &a = B.a[e], &b = B.b[e];
    for (const float y : { 3.20f, 3.25f }) pipe(B.T, "s.t_steel", put(a, kWallOut - 0.045f, y), put(b, kWallOut - 0.045f, y), 0.0125f, 8);
    const Frame W = B.wall(e, kWallOut - 0.012f); const Frame S{ W.p(0.0f, 3.225f, 0.0f), glm::vec3(0, 1, 0), W.x, W.z };
    box(B.T, "s.f_steel", S, -0.055f, 0.055f, -0.014f, 0.014f, 0.0f, 0.050f, kAll & ~kBack);
}

void lamp_feed(const Bay& B, int e) {      // from the tray up the vault to the lamps' rail
    const At& q = B.m[e]; const float t0 = std::asin((kTray + 0.10f - kWallTop) / kVault), t1 = kLampAt - 0.020f; constexpr int n = 10; const float on = 0.62f;
    glm::vec3 was = put(q, 0.88f, kTray + 0.06f, on);
    for (int i = 0; i <= n; ++i) { const glm::vec3 p = on_vault(q, glm::mix(t0, t1, float(i) / float(n)), 0.022f, on); pipe(B.T, "s.t_steel", was, p, 0.0115f, 8); was = p; }
    pipe(B.T, "s.t_cable", was, on_vault(q, kLampAt, 0.10f, on), 0.009f, 6);
    for (const float t : { 0.12f, 0.37f, 0.62f, 0.87f }) saddle(B.T, vault_frame(q, glm::mix(t0, t1, t), on), 0.0125f, 0.022f, 0.012f);
}
void radiating(const Bay& B, int e) {      // the cable that carries the radio: along one side, held off the vault by clips
    const float t = 0.405f * kPi; pipe(B.T, "s.t_cable", on_vault(B.a[e], t, 0.075f), on_vault(B.b[e], t, 0.075f), 0.019f, 10);
    for (const float on : { -0.75f, 0.75f }) { const Frame F = vault_frame(B.m[e], t, on); box(B.T, "s.f_steel", F, -0.012f, 0.012f, -0.012f, 0.012f, 0.0f, 0.056f, kAll & ~kBack); box(B.T, "s.f_dark", F, -0.018f, 0.018f, -0.030f, 0.030f, 0.050f, 0.102f, kAll & ~kBack); }
}

void junction(const Bay& B, int e) {      // a box between the panels and the tray: its lid on four screws, its glands, the yellow triangle
    const Frame G = B.wall(e, kWallOut - 0.17f).at(-0.35f, 3.80f, 0.0f);
    slab(B.T, "s.t_lampbody", G, -0.19f, 0.19f, -0.13f, 0.17f, -0.12f, 0.17f, 0.010f); slab(B.T, "s.t_lampbody", G, -0.180f, 0.180f, -0.120f, 0.160f, 0.168f, 0.186f, 0.006f);
    for (const float x : { -0.160f, 0.160f }) for (const float y : { -0.10f, 0.14f }) bolt(B.T, "s.f_steel", G.at(x, y, 0.186f), 0.010f, 0.006f);
    for (int i = 0; i < 3; ++i) {
        const float x = -0.11f + 0.11f * float(i); const Frame U{ G.p(x, -0.13f, 0.09f), G.x, G.z, -G.y };
        turned(B.T, "s.f_dark", U, { { 0.0f, 0.045f }, { 0.012f, 0.045f }, { 0.018f, 0.030f }, { 0.024f, 0.028f }, { 0.024f, 0.0f } }, 8); pipe(B.T, "s.t_cable", G.p(x, -0.16f, 0.09f), G.p(x, kTray + 0.02f - 3.80f, 0.13f), 0.010f, 6);
    }
    const auto V = [&](float x, float y, float z) { return Text::V{ G.p(x, y, z), G.z, {} }; };
    B.T.curved("s.t_yellow", V(-0.062f, -0.030f, 0.187f), V(0.062f, -0.030f, 0.187f), V(0.0f, 0.078f, 0.187f), V(0.0f, 0.078f, 0.187f));
    B.T.curved("s.f_dark", V(0.008f, 0.052f, 0.188f), V(-0.013f, 0.013f, 0.188f), V(0.000f, 0.016f, 0.188f), V(-0.006f, -0.018f, 0.188f)); B.T.curved("s.f_dark", V(-0.006f, -0.018f, 0.188f), V(0.015f, 0.022f, 0.188f), V(0.003f, 0.020f, 0.188f), V(0.008f, 0.052f, 0.188f));
}

// What hangs over the walkway looks along the road: `f` 1 with it, -1 against it
Frame along(const Bay& B, int e, float out, float y, float f) { const At& q = B.m[e]; return facing(put(q, out, y), f * glm::vec3(q.on.x, 0.0f, q.on.y)); }

void horn(const Bay& B, int e) {      // a loudspeaker for the control room's voice
    const At& q = B.m[e]; const float f = e ? -1.0f : 1.0f; Frame F = along(B, e, 0.36f, 4.22f, f); F.z = glm::normalize(F.z + glm::vec3(0, -0.22f, 0)); F.y = glm::normalize(glm::cross(F.z, F.x));
    turned(B.T, "s.t_fan", F, { { 0.0f, -0.30f }, { 0.060f, -0.295f }, { 0.068f, -0.27f }, { 0.068f, -0.17f }, { 0.050f, -0.15f }, { 0.040f, -0.10f }, { 0.055f, -0.02f }, { 0.090f, 0.06f }, { 0.150f, 0.13f }, { 0.215f, 0.17f }, { 0.226f, 0.172f }, { 0.226f, 0.180f }, { 0.212f, 0.182f } }, 28);
    turned(B.T, "s.t_fan", F, { { 0.212f, 0.182f }, { 0.146f, 0.142f }, { 0.086f, 0.07f }, { 0.052f, -0.01f }, { 0.036f, -0.06f } }, 28); turned(B.T, "s.t_dark", F, { { 0.070f, 0.02f }, { 0.060f, 0.075f }, { 0.030f, 0.105f }, { 0.0f, 0.112f } }, 16); disc(B.T, "s.t_dark", F, 0.085f, 0.0f, 20);
    const Frame V = vault_frame(q, 0.135f * kPi); box(B.T, "s.t_steel", V, -0.07f, 0.07f, -0.07f, 0.07f, 0.0f, 0.012f, kAll & ~kBack); pipe(B.T, "s.t_steel", V.p(0, 0, 0), F.p(0, 0, -0.21f), 0.016f, 8);
    for (const float x : { -0.05f, 0.05f }) for (const float y : { -0.05f, 0.05f }) bolt(B.T, "s.f_steel", V.at(x, y, 0.012f), 0.011f, 0.010f);
}
void camera(const Bay& B, int e) {      // a camera in its housing, under a hood; it looks the way the lane goes
    const At& q = B.m[e]; const float f = e ? 1.0f : -1.0f; Frame F = along(B, e, 0.42f, 4.30f, f); F.z = glm::normalize(F.z + glm::vec3(0, -0.16f, 0)); F.y = glm::normalize(glm::cross(F.z, F.x));
    slab(B.T, "s.t_white", F, -0.055f, 0.055f, -0.055f, 0.055f, -0.17f, 0.15f, 0.014f); box(B.T, "s.t_white", F, -0.070f, 0.070f, 0.060f, 0.066f, -0.19f, 0.215f); for (const float x : { -0.068f, 0.068f }) box(B.T, "s.t_white", F, x - 0.002f, x + 0.002f, 0.012f, 0.060f, -0.19f, 0.215f, kAll & ~kTop);
    turned(B.T, "s.t_dark", F, { { 0.043f, 0.150f }, { 0.043f, 0.158f }, { 0.036f, 0.158f }, { 0.033f, 0.152f }, { 0.0f, 0.156f } }, 20); disc(B.T, "s.t_stop", F.at(0.0f, -0.045f, 0.0f), 0.0035f, 0.1515f, 6);
    const Frame V = vault_frame(q, 0.145f * kPi); box(B.T, "s.t_steel", V, -0.05f, 0.05f, -0.06f, 0.06f, 0.0f, 0.010f, kAll & ~kBack); const glm::vec3 knee = F.p(0.0f, -0.13f, -0.06f); pipe(B.T, "s.t_steel", V.p(0, 0, 0), knee, 0.014f, 8); pipe(B.T, "s.t_steel", knee, F.p(0.0f, -0.055f, -0.06f), 0.014f, 8);
    pipe(B.T, "s.t_cable", F.p(0.02f, 0.0f, -0.17f), F.p(0.03f, -0.07f, -0.23f), 0.006f, 6); pipe(B.T, "s.t_cable", F.p(0.03f, -0.07f, -0.23f), V.p(0.03f, 0.0f, 0.01f), 0.006f, 6);
}
void limit(const Bay& B, int e) {      // the speed, on a bracket over the walkway, lit from within
    const float f = e ? -1.0f : 1.0f; const Frame F = along(B, e, 0.40f, 3.98f, f); constexpr float R = 0.30f;
    turned(B.T, "s.t_lampbody", F, { { 0.0f, -0.07f }, { R - 0.01f, -0.07f }, { R + 0.012f, -0.055f }, { R + 0.012f, 0.045f }, { R, 0.050f } }, 36);
    turned(B.T, "s.t_red_lit", F, { { R, 0.050f }, { R - 0.055f, 0.050f } }, 36); disc(B.T, "s.t_white_lit", F, R - 0.055f, 0.050f, 36); letters(B.T, "s.t_dark", F, 0.0f, -0.115f, 0.23f, "60", 0.17f, 0.0515f);
    box(B.T, "s.t_steel", F, 0.28f, 0.42f, -0.02f, 0.02f, -0.045f, -0.010f);
}
void hydrant(const Bay& B, int e) {      // beside a niche: a red door flush in the panels, an H on it, its lever and its hinges
    const Frame F = B.wall(e, kFace); constexpr float w = 0.40f, y0 = 0.62f, y1 = 1.62f;
    slab(B.T, "s.t_alu", F, -w - 0.035f, w + 0.035f, y0 - 0.035f, y1 + 0.035f, 0.0f, 0.012f, 0.005f); slab(B.T, "s.t_red", F, -w, w, y0, y1, 0.010f, 0.026f, 0.006f);
    slab(B.T, "s.t_white", F, -0.17f, 0.17f, 1.08f, 1.42f, 0.024f, 0.028f, 0.002f); letters(B.T, "s.t_red", F, 0.0f, 1.14f, 0.22f, "H", 0.19f, 0.0290f); letters(B.T, "s.t_white", F, 0.0f, 0.90f, 0.075f, "HYDRANT", 0.15f, 0.0270f);
    turned(B.T, "s.f_steel", F.at(0.32f, 1.12f, 0.0f), { { 0.034f, 0.026f }, { 0.034f, 0.032f }, { 0.012f, 0.034f }, { 0.012f, 0.052f }, { 0.0f, 0.052f } }, 16); box(B.T, "s.f_steel", F.at(0.32f, 1.12f, 0.0f), -0.012f, 0.012f, -0.10f, 0.014f, 0.046f, 0.058f);
    for (const float y : { 0.80f, 1.44f }) pipe(B.T, "s.f_steel", F.p(-w - 0.004f, y - 0.05f, 0.026f), F.p(-w - 0.004f, y + 0.05f, 0.026f), 0.011f, 8, true);
    for (int i = 0; i < 5; ++i) plate(B.T, "s.f_dark", F, -0.12f, 0.12f, 0.690f + 0.022f * float(i), 0.698f + 0.022f * float(i), 0.0265f);
}
void metres(const Bay& B, int e, float from_mouth) {      // how far in: so that who telephones can say where
    const Frame F = B.wall(e, kFace); const int m = int(std::lround(from_mouth)); std::string s = std::to_string(m / 1000) + "."; const std::string r = std::to_string(m % 1000); s += std::string(3 - r.size(), '0') + r;
    slab(B.T, "s.t_blue", F, -0.27f, 0.27f, 2.14f, 2.40f, 0.0f, 0.008f, 0.003f); letters(B.T, "s.t_white", F, 0.0f, 2.205f, 0.13f, s, 0.16f, 0.0095f);
    for (const float x : { -0.245f, 0.245f }) for (const float y : { 2.165f, 2.375f }) disc(B.T, "s.f_steel", F.at(x, y, 0.0f), 0.007f, 0.0095f, 6);
}
void ring_number(const Bay& B, int e) { letters(B.T, "s.f_paint", B.wall(e, kWallOut - 0.030f), 1.02f, 3.09f, 0.085f, "R " + std::to_string(B.k / kRing % 1000), 0.13f, 0.0f); }
void stud(const Bay& B) {      // in the middle line: a cast body, a lamp to either side
    const glm::vec3 c = 0.5f * (B.m[0].edge + B.m[1].edge); const At& q = B.m[1]; const Frame F{ glm::vec3(c.x, c.y + 0.010f + B.l.crown(0.5f * (B.u0 + B.u1), 1e6f), c.z), glm::normalize(glm::vec3(q.on.x, q.rise, q.on.y)), glm::vec3(q.out.x, 0.0f, q.out.y), glm::vec3(0, 1, 0) };
    slab(B.T, "s.t_alu", F, -0.055f, 0.055f, -0.065f, 0.065f, 0.0f, 0.030f, 0.012f);
    for (const float f : { -1.0f, 1.0f }) { const Frame G = facing(F.p(0, 0, 0), f * F.x); plate(B.T, "s.t_led", G, -0.040f, 0.040f, 0.007f, 0.018f, 0.0565f); }
}
}  // namespace

void fine(const Bay& B, int e, float from_mouth) {
    const bool deep = B.to_mouth > 20.0f; const int half = kNiches / 2; const bool special = deep && (at_every(B, kNiches, half) || (e == 1 && at_every(B, kDoors, kDoors / 2)));
    conduits(B, e); if (!e) radiating(B, e);
    if (!B.whole) return;
    lifting_slots(B, e);
    if (at_every(B, 4, 1)) grating(B, e);
    if (at_every(B, 4, 0)) { lamp_feed(B, e); ring_number(B, e); }
    if (at_every(B, 16, 11)) cover(B, e);
    if (at_every(B, 8, 2) && !special) junction(B, e);
    if (deep && at_every(B, 16, e ? 6 : 14)) horn(B, e);
    if (deep && at_every(B, 32, e ? 13 : 29)) camera(B, e);
    if (deep && at_every(B, 50, e ? 8 : 42)) limit(B, e);
    if (deep && at_every(B, kNiches, half + 3)) hydrant(B, e);
    if (deep && at_every(B, 16, 7) && !special && !at_every(B, kNiches, half + 3)) metres(B, e, from_mouth);
    if (e && at_every(B, 4, 2)) stud(B);
}
}  // namespace vibe::sector_roads::kit
