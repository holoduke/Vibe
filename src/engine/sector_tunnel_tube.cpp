// A TUNNEL'S INSIDE (sector_tunnel.h; the owner, 2026-12-28: "make the tunnel high quality, Swiss like. Realistic. Lighting. High polygon").
// As a road tunnel in the Alps is fitted out: a vault cast in rings of 12 m, light enamelled panels to 3 m, a walkway either side behind a
// kerb with a slot drain, two rows of lamps on a rail (close together behind a portal, where the eye has to get used to it), a cable tray,
// lights in the kerb, a green sign with the way out every 24 m, a lit niche with telephone and extinguishers every 150 m, a door out every
// 300 m, a pair of fans under the crown every 96 m, a signal over each lane.
// Everything goes by bays of 3 m of the road's own count, so a tunnel cut into two pieces of road is one tunnel.
#include "engine/sector_tunnel_bay.h"

#include <string>

namespace vibe::sector_roads {
using namespace kit;
namespace {
constexpr int   kArc = 20;                                          // facets of half the vault


void ground(const Bay& B, int e) {      // the drain, the kerb, the walkway, the wall's foot
    strip(B, e, "s.t_kerb", { -0.155f, 0.012f }, { 0, 1 }, { -0.088f, 0.008f }, { 0, 1 }, 0.0f, 0.07f);
    strip(B, e, "s.t_dark", { -0.088f, 0.007f }, { 0, 1 }, { -0.062f, 0.007f }, { 0, 1 }, 0.0f, 0.03f);
    strip(B, e, "s.t_kerb", { -0.062f, 0.008f }, { 0, 1 }, { 0.012f, 0.014f }, { 0, 1 }, 0.10f, 0.17f);
    strip(B, e, "s.t_kerb", { 0.012f, 0.0f }, { -1, 0.05f }, { 0.030f, kKerb - 0.045f }, { -1, 0.12f }, 0.2f, 0.33f);
    glm::vec2 was(0.030f, kKerb - 0.045f), nw(-1, 0.12f);
    for (int i = 1; i <= 4; ++i) { const float t = 0.5f * kPi * float(i) / 4.0f; const glm::vec2 q(0.075f - 0.045f * std::cos(t), kKerb - 0.045f + 0.045f * std::sin(t)), n(-std::cos(t), std::sin(t)); strip(B, e, "s.t_kerb", was, nw, q, n, 0.33f + 0.018f * float(i - 1), 0.33f + 0.018f * float(i)); was = q; nw = n; }
    strip(B, e, "s.t_kerb", was, { 0, 1 }, { 0.215f, kKerb }, { 0, 1 }, 0.40f, 0.54f);
    strip(B, e, "s.t_dark", { 0.215f, kKerb }, { 0, 1 }, { 0.223f, kKerb }, { 0, 1 }, 0.0f, 0.0f);
    strip(B, e, "s.t_walk", { 0.223f, kKerb }, { 0, 1 }, { 0.985f, kKerb + 0.012f }, { 0, 1 }, e ? 1.0f : -1.0f, e ? 1.76f : -1.76f);
    // (the kerb's stones are 1.5 m long, the walkway's slabs 3)
    for (const float x : { -0.75f, 0.75f }) { const At& q = B.m[e]; B.T.curved("s.t_joint", { put(q, 0.029f, 0.02f, x - 0.004f), dir(q, { -1, 0.1f }), {} }, { put(q, 0.029f, 0.02f, x + 0.004f), dir(q, { -1, 0.1f }), {} }, { put(q, 0.029f, kKerb - 0.03f, x + 0.004f), dir(q, { -1, 0.1f }), {} }, { put(q, 0.029f, kKerb - 0.03f, x - 0.004f), dir(q, { -1, 0.1f }), {} }); }
}

// The panels of a wall between x0 and x1 of the bay (its middle 0) and two heights
void panel(const Bay& B, int e, const Frame& F, const char* name, float x0, float x1, float y0, float y1) {
    // (the finish - shaders/tunnel_finish.glsl: its bolts, the road's dirt - goes by the metres along the road and over it)
    const float a = x0 + 0.006f, b = x1 - 0.006f, c = y0 + 0.006f, d = y1 - 0.006f, s = 0.5f * (B.s0 + B.s1), g = 0.007f, z = kBehind - kFace;
    slab(B.T, "s.t_edge", F, Corners{ { a, c }, { b, c }, { b, d }, { a, d } }, 0.0f, z - 0.0015f, g);
    const auto V = [&](float x, float y) { return Text::V{ F.p(x, y, z), F.z, { s + x, e ? y : -y } }; };
    B.T.curved(name, V(a + g, c + g), V(b - g, c + g), V(b - g, d - g), V(a + g, d - g));
}
// ... of the whole bay, in one piece with its ends (a bay in a bend is a little shorter on the inside)
void panels(const Bay& B, int e, const char* low, const char* high) {
    const Frame F = B.wall(e, kBehind); const float half = 0.5f * glm::distance(put(B.a[e], kFace, 0.0f), put(B.b[e], kFace, 0.0f));
    panel(B, e, F, low, -half, half, kPanel0, kPanel1); panel(B, e, F, high, -half, half, kPanel1, kPanel2);
}

void wall(const Bay& B, int e, bool opened) {
    // the foot, and over the panels their cap
    strip(B, e, "s.t_base", { 0.970f, kKerb }, { -1, 0 }, { 0.970f, 0.40f }, { -1, 0 }, 0.0f, 0.24f); strip(B, e, "s.t_base", { 0.970f, 0.40f }, { -0.6f, 0.8f }, { kBehind, kPanel0 - 0.01f }, { -0.6f, 0.8f }, 0.24f, 0.30f);
    if (!opened) strip(B, e, "s.t_joint", { kBehind, kPanel0 - 0.02f }, { -1, 0 }, { kBehind, kPanel2 }, { -1, 0 }, 0.0f, 2.5f);
    strip(B, e, "s.t_alu", { 0.955f, kPanel2 + 0.005f }, { -1, 0 }, { 0.955f, kPanel2 + 0.055f }, { -1, 0 }, 0.0f, 0.05f); strip(B, e, "s.t_alu", { 0.955f, kPanel2 + 0.055f }, { 0, 1 }, { 1.012f, kPanel2 + 0.060f }, { 0, 1 }, 0.05f, 0.1f); strip(B, e, "s.t_alu", { 0.955f, kPanel2 + 0.005f }, { 0, -1 }, { kBehind, kPanel2 + 0.005f }, { 0, -1 }, 0.05f, 0.1f);
}

void vault(const Bay& B, int e) {
    const std::vector<Rim> r = outline(B.a[e].w, kArc), q = outline(B.b[e].w, kArc);
    const bool cut0 = B.whole && B.k % kRing == 0, cut1 = B.whole && (B.k + 1) % kRing == 0; const float gap = 0.022f, deep = 0.045f, lip = 0.018f;      // (between two rings: a groove with bevelled lips)
    const auto P = [&](const At& at, const Rim& o, float out_by, float on) { return put(at, o.out - o.n.x * out_by, o.up - o.n.y * out_by, on); };
    for (size_t k = 2; k < r.size(); ++k) {
        const float f0 = cut0 ? gap + lip : 0.0f, f1 = cut1 ? gap + lip : 0.0f, v0 = (e ? 1.0f : -1.0f) * r[k - 1].along, v1 = (e ? 1.0f : -1.0f) * r[k].along;
        B.T.curved("s.t_vault", { P(B.a[e], r[k - 1], 0, f0), dir(B.a[e], r[k - 1].n), { B.s0 + f0, v0 } }, { P(B.b[e], q[k - 1], 0, -f1), dir(B.b[e], q[k - 1].n), { B.s1 - f1, v0 } }, { P(B.b[e], q[k], 0, -f1), dir(B.b[e], q[k].n), { B.s1 - f1, v1 } }, { P(B.a[e], r[k], 0, f0), dir(B.a[e], r[k].n), { B.s0 + f0, v1 } });
        for (const int end : { 0, 1 }) if (end ? cut1 : cut0) {
            const At& at = end ? B.b[e] : B.a[e]; const std::vector<Rim>& o = end ? q : r; const float g = end ? -1.0f : 1.0f, s = end ? B.s1 : B.s0;
            const auto band = [&](const char* name, float d0, float x0, float d1, float x1, float tilt) {
                const auto N = [&](const Rim& w) { return glm::normalize(dir(at, w.n) * (1.0f - std::abs(tilt)) + glm::vec3(at.on.x, 0, at.on.y) * tilt); };
                B.T.curved(name, { P(at, o[k - 1], d0, g * x0), N(o[k - 1]), { s + g * x0, v0 } }, { P(at, o[k - 1], d1, g * x1), N(o[k - 1]), { s + g * x1, v0 } }, { P(at, o[k], d1, g * x1), N(o[k]), { s + g * x1, v1 } }, { P(at, o[k], d0, g * x0), N(o[k]), { s + g * x0, v1 } });
            };
            band("s.t_vault", 0.0f, gap + lip, lip, gap, -g * 0.5f); band("s.t_vault", lip, gap, deep, gap, -g * 0.98f); band("s.t_joint", deep, gap, deep, 0.0f, 0.0f);
        }
    }
}

// The cable tray at the vault's springing: a ladder on brackets, its cables; a conduit along the crown (what smells smoke)
void cables(const Bay& B, int e) {
    const float y = 3.46f, x0 = 0.60f, x1 = 0.90f;
    for (const float x : { x0, x1 }) { const float n = x < 0.7f ? -1.0f : 1.0f; strip(B, e, "s.t_steel", { x, y }, { n, 0 }, { x, y + 0.075f }, { n, 0 }, 0.0f, 0.08f); strip(B, e, "s.t_steel", { x, y + 0.075f }, { 0, 1 }, { x - n * 0.012f, y + 0.075f }, { 0, 1 }, 0.0f, 0.01f); strip(B, e, "s.t_steel", { x, y }, { 0, -1 }, { x - n * 0.022f, y }, { 0, -1 }, 0.0f, 0.02f); }
    const At &a = B.a[e], &b = B.b[e];
    int i = 0; for (const glm::vec3& c : { glm::vec3(0.65f, 0.045f, 0.030f), glm::vec3(0.72f, 0.040f, 0.024f), glm::vec3(0.775f, 0.040f, 0.024f), glm::vec3(0.845f, 0.048f, 0.034f) }) { pipe(B.T, i++ == 2 ? "s.t_orange" : "s.t_cable", put(a, c.x, y + c.y), put(b, c.x, y + c.y), c.z, 6); }
    if (B.whole) for (const float on : { -1.25f, -0.75f, -0.25f, 0.25f, 0.75f, 1.25f }) { const At& q = B.m[e]; B.T.face("s.t_steel", put(q, x0, y + 0.006f, on - 0.018f), put(q, x1, y + 0.006f, on - 0.018f), put(q, x1, y + 0.006f, on + 0.018f), put(q, x0, y + 0.006f, on + 0.018f), glm::vec3(0, -1, 0)); }
    if (B.whole) {      // its arm, out of the vault
        const Frame F = B.wall(e, 0.965f); box(B.T, "s.t_steel", F, -0.022f, 0.022f, y - 0.05f, y - 0.004f, 0.0f, 0.39f); box(B.T, "s.t_steel", F, -0.05f, 0.05f, y - 0.16f, y + 0.02f, -0.02f, 0.012f, kAll & ~kBack);
        for (const float d : { y - 0.12f, y - 0.02f }) disc(B.T, "s.t_steel", F.at(-0.03f, d, 0.0f), 0.010f, 0.022f, 6);
    }
    if (e) { const float X = a.w; pipe(B.T, "s.t_cable", put(a, -X + 0.10f, kTubeTop - 0.045f), put(b, -b.w + 0.10f, kTubeTop - 0.045f), 0.011f, 6); if (B.whole) { const Frame F = B.over(1.0f); box(B.T, "s.t_steel", F, 0.075f, 0.125f, kTubeTop - 0.06f, kTubeTop - 0.005f, -0.012f, 0.012f, kAll & ~kTop); } }
}

void lamps(const Bay& B, int e) {
    // their rail and its cable, the whole way
    const Frame P = lamp_at(B.a[e], 0.0f, 0.13f), Q = lamp_at(B.b[e], 0.0f, 0.13f);
    const auto along = [&](const char* name, float y0, float z0, float y1, float z1, glm::vec3 n) { B.T.curved(name, { P.p(0, y0, z0), n, { B.s0, 0 } }, { Q.p(0, y0, z0), n, { B.s1, 0 } }, { Q.p(0, y1, z1), n, { B.s1, 0.05f } }, { P.p(0, y1, z1), n, { B.s0, 0.05f } }); };
    along("s.t_alu", -0.03f, 0.0f, 0.03f, 0.0f, P.z); along("s.t_alu", -0.03f, -0.045f, -0.03f, 0.0f, -P.y); along("s.t_alu", 0.03f, -0.045f, 0.03f, 0.0f, P.y);
    pipe(B.T, "s.t_cable", P.p(0, 0.055f, -0.03f), Q.p(0, 0.055f, -0.03f), 0.012f, 6);
    if (!B.whole) return;
    { const Frame F = lamp_at(B.m[e], 1.5f - 0.05f, 0.06f); box(B.T, "s.t_steel", F, -0.02f, 0.02f, -0.05f, 0.05f, -0.09f, 0.035f, kAll & ~kBack); }
    const bool bright = B.to_mouth < kBright;      // (behind a portal: twice as many, and stronger)
    if (!bright && B.k % 2) return;
    for (const float on : bright ? std::initializer_list<float>{ -0.75f, 0.75f } : std::initializer_list<float>{ 0.0f }) {
        const Frame F = lamp_at(B.m[e], on, 0.13f); const float hx = 0.36f, hy = 0.15f;
        slab(B.T, "s.t_lampbody", F, -hx, hx, -hy, hy, 0.012f, 0.085f, 0.016f);
        for (int i = -4; i <= 4; ++i) box(B.T, "s.t_lampbody", F, float(i) * 0.072f - 0.004f, float(i) * 0.072f + 0.004f, -hy + 0.02f, hy - 0.02f, -0.022f, 0.012f, kLeft | kRight | kTop | kUnder);      // (its cooling fins)
        box(B.T, "s.t_lampbody", F, -hx, hx, -hy, hy, 0.010f, 0.012f, kBack);
        // the glass, in a frame, and behind it four rows of light
        for (const float y : { -0.075f, 0.0f, 0.075f }) plate(B.T, bright ? "s.t_lamp_hi" : "s.t_lamp", F, -hx + 0.045f, hx - 0.045f, y - 0.028f, y + 0.028f, 0.0875f);
        for (const float y : { -0.0375f, 0.0375f }) plate(B.T, "s.t_dark", F, -hx + 0.045f, hx - 0.045f, y - 0.0095f, y + 0.0095f, 0.0870f);
        for (const float x : { -0.24f, 0.24f }) box(B.T, "s.t_steel", F, x - 0.02f, x + 0.02f, -hy - 0.012f, hy + 0.012f, -0.03f, 0.02f, kAll & ~kBack);
        pipe(B.T, "s.t_cable", F.p(0.0f, hy, 0.04f), F.p(0.10f, 0.055f, -0.03f), 0.009f, 6);
    }
}

void kerb_eye(const Bay& B, int e) {      // a light in the kerb, seen from both ways
    const At& q = B.m[e]; const Frame F = facing(put(q, 0.105f, kKerb), glm::vec3(-q.on.x, 0.0f, -q.on.y));
    slab(B.T, "s.t_alu", { F.o, F.x, F.z * -1.0f, F.y }, -0.055f, 0.055f, -0.07f, 0.07f, 0.0f, 0.034f, 0.010f);
    for (const float f : { -1.0f, 1.0f }) { const Frame G = facing(put(q, 0.105f, kKerb), f * glm::vec3(q.on.x, 0.0f, q.on.y)); plate(B.T, "s.t_led", G, -0.035f, 0.035f, 0.007f, 0.025f, 0.0725f); }
}

// (metres to the next door, the one way or the other)
int next_door(int k, int way) { const int o = (k - kDoors / 2) % kDoors, r = o < 0 ? o + kDoors : o; return int(kBay) * (way > 0 ? (r ? kDoors - r : 0) : r); }
void way_out(const Bay& B, int e, float to_a, float to_b) {      // the green sign low on the wall: how far it is either way
    const Frame F = B.wall(e, kFace); const float w = 0.52f, h = 0.20f, y = 1.18f;
    slab(B.T, "s.t_alu", F, -w - 0.02f, w + 0.02f, y - h - 0.02f, y + h + 0.02f, 0.0f, 0.05f, 0.012f); plate(B.T, "s.t_exit", F, -w, w, y - h, y + h, 0.052f);
    running_man(B.T, "s.t_white", F, 0.0f, y - 0.15f, 0.30f, 0.054f, e == 0);
    const int back = std::min(next_door(B.k, -1), int(to_a)), on = std::min(next_door(B.k, 1), int(to_b));      // (or the open air, if that is nearer)
    const int left = e ? on : back, right = e ? back : on;      // (who looks at the right wall has the way on at his left)
    letters(B.T, "s.t_white", F, -0.345f, y - 0.055f, 0.11f, "<" + std::to_string(left), 0.15f, 0.054f); letters(B.T, "s.t_white", F, 0.345f, y - 0.055f, 0.11f, std::to_string(right) + ">", 0.15f, 0.054f);
}

// An opening in the wall: `half` wide either way, `top` high, `deep`; its reveal, its back, and the panels that are left round it.
Frame opening(const Bay& B, int e, float half, float top, float deep, const char* lining, const char* round) {
    const Frame F = B.wall(e, kBehind); const float bay = 0.5f * glm::distance(put(B.a[e], kFace, 0.0f), put(B.b[e], kFace, 0.0f)), y0 = kKerb + 0.012f;
    for (const float f : { -1.0f, 1.0f }) { const float a = std::min(f * half, f * bay), b = std::max(f * half, f * bay); panel(B, e, F, round, a, b, kPanel0, kPanel1); panel(B, e, F, round, a, b, kPanel1, kPanel2); plate(B.T, "s.t_joint", F, a, b, kPanel0 - 0.02f, kPanel2, 0.0f);
        B.T.curved(lining, { F.p(f * half, y0, 0.03f), F.x * -f, { 0, y0 } }, { F.p(f * half, y0, -deep), F.x * -f, { deep, y0 } }, { F.p(f * half, top, -deep), F.x * -f, { deep, top } }, { F.p(f * half, top, 0.03f), F.x * -f, { 0, top } }); }
    panel(B, e, F, round, -half, half, top, kPanel2); plate(B.T, "s.t_joint", F, -half, half, top, kPanel2, 0.0f);
    plate(B.T, lining, F, -half, half, y0, top, -deep);
    B.T.curved(lining, { F.p(-half, top, 0.03f), -F.y, { 0, 0 } }, { F.p(half, top, 0.03f), -F.y, { 2 * half, 0 } }, { F.p(half, top, -deep), -F.y, { 2 * half, deep } }, { F.p(-half, top, -deep), -F.y, { 0, deep } });
    B.T.curved("s.t_walk", { F.p(-half, y0, 0.05f), F.y, { 0, 1.0f } }, { F.p(half, y0, 0.05f), F.y, { 2 * half, 1.0f } }, { F.p(half, y0, -deep), F.y, { 2 * half, 1.0f + deep } }, { F.p(-half, y0, -deep), F.y, { 0, 1.0f + deep } });
    return F;
}
void lit_box(const Bay& B, int e, float x, float y, float w, float h, const char* face, const char* text) {      // a sign that stands out of the wall and is read by who comes along
    for (const float f : { -1.0f, 1.0f }) {
        const At& q = B.m[e]; const Frame G = facing(put(q, kFace - 0.06f - 0.5f * w, y, x), f * glm::vec3(q.on.x, 0.0f, q.on.y));
        if (f > 0.0f) slab(B.T, "s.t_alu", G, -0.5f * w - 0.02f, 0.5f * w + 0.02f, -0.5f * h - 0.02f, 0.5f * h + 0.02f, -0.075f, 0.075f, 0.012f); else slab(B.T, "s.t_alu", G, -0.5f * w - 0.02f, 0.5f * w + 0.02f, -0.5f * h - 0.02f, 0.5f * h + 0.02f, 0.0f, 0.075f, 0.012f);
        plate(B.T, face, G, -0.5f * w, 0.5f * w, -0.5f * h, 0.5f * h, 0.077f);
        if (text[0] == '*') running_man(B.T, "s.t_white", G, 0.0f, -0.42f * h, 0.84f * h, 0.079f, e ? f > 0.0f : f < 0.0f); else letters(B.T, "s.t_white", G, 0.0f, -0.22f * h, 0.44f * h, text, 0.16f, 0.079f);
        const Frame A = B.wall(e, kFace); if (f > 0.0f) box(B.T, "s.t_steel", A.at(e ? -x : x, y, 0.0f), -0.03f, 0.03f, -0.03f, 0.03f, 0.0f, 0.07f, kAll & ~kBack);
    }
}
void niche(const Bay& B, int e) {      // SOS: a telephone, two extinguishers, its own light
    const float half = 0.80f, top = 2.42f, deep = 0.72f; const Frame F = opening(B, e, half, top, deep, "s.t_niche", "s.t_panel");
    for (const float f : { -1.0f, 1.0f }) box(B.T, "s.t_orange", F, std::min(f * half, f * (half + 0.07f)), std::max(f * half, f * (half + 0.07f)), kPanel0, top + 0.07f, 0.0f, 0.075f, kAll & ~kBack);
    box(B.T, "s.t_orange", F, -half, half, top, top + 0.07f, 0.0f, 0.075f, kAll & ~kBack);
    box(B.T, "s.t_lampbody", F, -0.45f, 0.45f, top - 0.06f, top, -0.46f, -0.30f, kAll & ~kTop); B.T.curved("s.t_lamp", { F.p(-0.42f, top - 0.062f, -0.45f), -F.y, {} }, { F.p(0.42f, top - 0.062f, -0.45f), -F.y, {} }, { F.p(0.42f, top - 0.062f, -0.31f), -F.y, {} }, { F.p(-0.42f, top - 0.062f, -0.31f), -F.y, {} });
    // the telephone: a box with a handset on it, its button, a plate with what it is
    const Frame G = F.at(-0.32f, 1.28f, -deep); slab(B.T, "s.t_orange", G, -0.19f, 0.19f, -0.27f, 0.27f, 0.0f, 0.15f, 0.020f); plate(B.T, "s.t_dark", G, -0.13f, -0.04f, -0.17f, 0.18f, 0.152f);
    pipe(B.T, "s.t_cable", G.p(-0.085f, -0.10f, 0.185f), G.p(-0.085f, 0.12f, 0.185f), 0.019f, 10, true); for (const float y : { -0.12f, 0.13f }) pipe(B.T, "s.t_cable", G.p(-0.085f, y, 0.150f), G.p(-0.085f, y, 0.205f), 0.034f, 12, true);
    disc(B.T, "s.t_red", G.at(0.08f, -0.04f, 0.0f), 0.035f, 0.160f, 16); for (int i = 0; i < 4; ++i) plate(B.T, "s.t_dark", G, 0.02f, 0.14f, 0.09f + 0.025f * float(i), 0.10f + 0.025f * float(i), 0.152f);
    plate(B.T, "s.t_blue", G, -0.19f, 0.19f, 0.36f, 0.62f, 0.012f); letters(B.T, "s.t_white", G, 0.0f, 0.43f, 0.13f, "SOS", 0.17f, 0.014f);
    // two extinguishers on their hooks
    for (const float x : { 0.22f, 0.50f }) {
        const Frame E{ F.p(x, kKerb + 0.42f, -deep + 0.13f), F.x, F.z * -1.0f, F.y };
        turned(B.T, "s.t_red", E, { { 0.0f, 0.0f }, { 0.070f, 0.0f }, { 0.080f, 0.012f }, { 0.080f, 0.43f }, { 0.066f, 0.475f }, { 0.030f, 0.500f } }, 18); turned(B.T, "s.t_steel", E, { { 0.030f, 0.500f }, { 0.022f, 0.505f }, { 0.022f, 0.555f }, { 0.0f, 0.560f } }, 10);
        const Frame H{ E.p(0, 0, 0.545f), F.x, F.y, F.z }; box(B.T, "s.t_dark", H, -0.014f, 0.014f, 0.0f, 0.020f, -0.03f, 0.11f); box(B.T, "s.t_dark", H, -0.014f, 0.014f, 0.030f, 0.046f, -0.03f, 0.10f);
        pipe(B.T, "s.t_cable", H.p(0.02f, 0.0f, 0.03f), H.p(0.095f, -0.10f, 0.05f), 0.010f, 6); pipe(B.T, "s.t_cable", H.p(0.095f, -0.10f, 0.05f), H.p(0.092f, -0.36f, 0.05f), 0.010f, 6); plate(B.T, "s.t_white", { E.p(0, 0, 0), F.x, F.y, F.z }, -0.05f, 0.05f, 0.20f, 0.33f, 0.0815f);
        box(B.T, "s.t_steel", F.at(x, kKerb + 0.72f, -deep), -0.05f, 0.05f, -0.02f, 0.02f, 0.0f, 0.06f, kAll & ~kBack);
    }
    lit_box(B, e, 0.0f, 3.24f, 0.56f, 0.40f, "s.t_blue_lit", "SOS");
}
void door(const Bay& B, int e) {      // the way out: a door in a lit frame, the wall round it green
    const float half = 0.72f, top = 2.36f, deep = 0.34f; const Frame F = opening(B, e, half, top, deep, "s.t_niche", "s.t_green");
    for (const float f : { -1.0f, 1.0f }) { box(B.T, "s.t_alu", F, std::min(f * half, f * (half + 0.09f)), std::max(f * half, f * (half + 0.09f)), kPanel0, top + 0.09f, 0.0f, 0.06f, kAll & ~kBack); plate(B.T, "s.t_exit", F, std::min(f * (half + 0.025f), f * (half + 0.065f)), std::max(f * (half + 0.025f), f * (half + 0.065f)), kPanel0 + 0.02f, top + 0.065f, 0.062f); }
    box(B.T, "s.t_alu", F, -half, half, top, top + 0.09f, 0.0f, 0.06f, kAll & ~kBack); plate(B.T, "s.t_exit", F, -half, half, top + 0.025f, top + 0.065f, 0.062f);
    slab(B.T, "s.t_steel", F, -0.60f, 0.60f, kKerb + 0.03f, 2.28f, -deep, -deep + 0.03f, 0.010f); slab(B.T, "s.t_door", F, -0.53f, 0.53f, kKerb + 0.05f, 2.21f, -deep + 0.01f, -deep + 0.075f, 0.012f);
    slab(B.T, "s.t_steel", F, 0.14f, 0.40f, 1.42f, 1.96f, -deep + 0.07f, -deep + 0.088f, 0.008f); plate(B.T, "s.t_dark", F, 0.165f, 0.375f, 1.445f, 1.935f, -deep + 0.089f);      // (its window)
    pipe(B.T, "s.t_steel", F.p(-0.44f, 1.12f, -deep + 0.15f), F.p(0.44f, 1.12f, -deep + 0.15f), 0.019f, 12, true); for (const float x : { -0.42f, 0.42f }) slab(B.T, "s.t_steel", F, x - 0.035f, x + 0.035f, 1.07f, 1.17f, -deep + 0.07f, -deep + 0.16f, 0.008f);
    for (const float y : { 0.42f, 1.18f, 1.96f }) pipe(B.T, "s.t_steel", F.p(-0.545f, y - 0.06f, -deep + 0.06f), F.p(-0.545f, y + 0.06f, -deep + 0.06f), 0.014f, 8, true);
    running_man(B.T, "s.t_white", F, -0.20f, 1.38f, 0.56f, -deep + 0.077f, e == 0);
    lit_box(B, e, 0.0f, 3.28f, 0.78f, 0.52f, "s.t_exit", "*");
}

void fans(const Bay& B) {      // two, side by side under the crown
    for (const float side : { -1.0f, 1.0f }) {
        Frame F = B.over(1.0f); F.o = F.p(side * 0.92f, 5.36f, 0.0f); const float R = 0.43f, r = 0.335f, L = 1.55f;
        turned(B.T, "s.t_fan", F, { { r, -L }, { r + 0.03f, -L - 0.03f }, { R - 0.02f, -L - 0.02f }, { R, -L + 0.04f }, { R, -0.52f }, { R + 0.022f, -0.50f }, { R + 0.022f, -0.44f }, { R, -0.42f }, { R, 0.42f }, { R + 0.022f, 0.44f }, { R + 0.022f, 0.50f }, { R, 0.52f }, { R, L - 0.04f }, { R - 0.02f, L + 0.02f }, { r + 0.03f, L + 0.03f }, { r, L } }, 32);
        turned(B.T, "s.t_steel", F, { { r, L }, { r, 0.35f }, { r, -0.35f }, { r, -L } }, 32);      // (its bore: looks inwards)
        turned(B.T, "s.t_fan", F, { { 0.0f, -0.62f }, { 0.075f, -0.58f }, { 0.125f, -0.48f }, { 0.14f, -0.34f }, { 0.14f, 0.34f }, { 0.125f, 0.48f }, { 0.075f, 0.58f }, { 0.0f, 0.62f } }, 20);
        for (int i = 0; i < 10; ++i) {      // (its blades, each turned to the wind)
            const float g = 2.0f * kPi * float(i) / 10.0f, w = 0.13f; const auto V = [&](float rad, float off, float z) { const float k = g + off / std::max(rad, 0.1f); return F.p(rad * std::cos(k), rad * std::sin(k), z); };
            const glm::vec3 a = V(0.135f, -w * 0.55f, -0.075f), b = V(r - 0.008f, -w * 0.8f, -0.035f), c = V(r - 0.008f, w * 0.8f, 0.035f), d = V(0.135f, w * 0.55f, 0.075f), n = glm::normalize(glm::cross(b - a, d - a));
            B.T.face("s.t_steel", a, b, c, d, n); B.T.face("s.t_steel", a + n * 0.012f, b + n * 0.008f, c + n * 0.008f, d + n * 0.012f, -n);
        }
        for (const float z : { -0.40f, 0.40f }) for (int i = 0; i < 3; ++i) { const float g = 2.0f * kPi * (float(i) + 0.25f) / 3.0f; pipe(B.T, "s.t_steel", F.p(0.13f * std::cos(g), 0.13f * std::sin(g), z), F.p(r * std::cos(g), r * std::sin(g), z), 0.012f, 6); }
        for (const float e : { -1.0f, 1.0f }) for (const float q : { 0.12f, 0.20f, 0.28f }) { std::vector<glm::vec3> ring; for (int i = 0; i <= 24; ++i) { const float g = 2.0f * kPi * float(i) / 24.0f; ring.push_back(F.p(q * std::cos(g), q * std::sin(g), e * (L - 0.03f))); } for (size_t i = 1; i < ring.size(); ++i) pipe(B.T, "s.t_steel", ring[i - 1], ring[i], 0.004f, 4); }      // (the grille)
        for (const float e : { -1.0f, 1.0f }) for (int i = 0; i < 2; ++i) { const float g = kPi * (0.25f + 0.5f * float(i)); pipe(B.T, "s.t_steel", F.p(-r * std::cos(g), -r * std::sin(g), e * (L - 0.03f)), F.p(r * std::cos(g), r * std::sin(g), e * (L - 0.03f)), 0.005f, 4); }
        for (const float z : { -0.47f, 0.47f }) for (const float x : { -0.30f, 0.30f }) {      // hung on four rods
            const float up = kWallTop + kVault * std::sqrt(std::max(1.0f - (side * 0.92f + x) * (side * 0.92f + x) / ((B.m[1].w + kWallOut) * (B.m[1].w + kWallOut)), 0.0f)) - 5.36f;
            pipe(B.T, "s.t_steel", F.p(x, 0.30f, z), F.p(x, up, z), 0.014f, 8); box(B.T, "s.t_steel", F, x - 0.06f, x + 0.06f, up - 0.03f, up + 0.02f, z - 0.06f, z + 0.06f, kAll & ~kTop); box(B.T, "s.t_steel", F, x - 0.035f, x + 0.035f, 0.26f, 0.34f, z - 0.035f, z + 0.035f);
        }
        pipe(B.T, "s.t_cable", F.p(-side * 0.30f, 0.33f, 0.1f), F.p(-side * 0.92f + 0.1f * side, 0.80f, 0.1f), 0.012f, 6); slab(B.T, "s.t_lampbody", F.at(side * R, 0.0f, 0.0f), side > 0 ? -0.02f : -0.09f, side > 0 ? 0.09f : 0.02f, -0.10f, 0.10f, -0.13f, 0.13f, 0.010f);
    }
}

void signals(const Bay& B) {      // over each lane, for both ways: a green arrow down where it is open, a red cross for who would come along it from the other side
    for (const float f : { -1.0f, 1.0f }) {
        const Frame F = B.over(f);
        for (const float lane : { -1.0f, 1.0f }) {
            const Frame G = F.at(lane * 1.75f, 5.02f, 0.0f); if (f > 0.0f) slab(B.T, "s.t_dark", G, -0.27f, 0.27f, -0.27f, 0.27f, -0.09f, 0.09f, 0.02f); else slab(B.T, "s.t_dark", G, -0.27f, 0.27f, -0.27f, 0.27f, 0.0f, 0.09f, 0.02f);
            // (points of light, as such signals are)
            const auto dot = [&](float x, float y, const char* m) { disc(B.T, m, G.at(x, y, 0.0f), 0.013f, 0.093f, 6); };
            if (lane > 0.0f) { for (int i = 0; i < 9; ++i) dot(0.0f, 0.20f - 0.045f * float(i), "s.t_go"); for (int i = 1; i <= 4; ++i) for (const float x : { -1.0f, 1.0f }) dot(x * 0.036f * float(i), -0.17f + 0.040f * float(i), "s.t_go"); }
            else { dot(0.0f, 0.0f, "s.t_stop"); for (int i = 1; i <= 5; ++i) for (const float x : { -1.0f, 1.0f }) for (const float y : { -1.0f, 1.0f }) dot(x * 0.036f * float(i), y * 0.036f * float(i), "s.t_stop"); }
            const float up = kWallTop + kVault * std::sqrt(std::max(1.0f - 1.75f * 1.75f / ((B.m[1].w + kWallOut) * (B.m[1].w + kWallOut)), 0.0f)) - 5.02f;
            if (f > 0.0f) for (const float x : { -0.15f, 0.15f }) pipe(B.T, "s.t_steel", G.p(x, 0.26f, 0.0f), G.p(x, up + 0.05f, 0.0f), 0.016f, 8);
        }
    }
}
}  // namespace

void draw_tunnels(Text& T, const Where& at) {
    const Line& l = at.l; const float len = at.length();
    for (const Bore& b : l.bores) {
        const float from = std::max(b.a, 0.0f), to = std::min(b.b, len);
        std::vector<float> u{ from };
        for (float g = std::ceil((l.s0 + from + 0.02f) / kBay) * kBay; g < l.s0 + to - 0.02f; g += kBay) u.push_back(g - l.s0);
        u.push_back(to);
        const float all_a = from - b.before, all_b = to + b.beyond;      // (where the whole tunnel begins and ends)
        for (size_t i = 1; i < u.size(); ++i) {
            const float u0 = u[i - 1], u1 = u[i], m = 0.5f * (u0 + u1);
            const float wrap = l.s0 - std::floor((l.s0 + m) / 1200.0f) * 1200.0f;      // (the finishes' metres along: small numbers, for a vertex holds four digits of them)
            Bay B{ T, l, { at.spot(u0, -1.0f), at.spot(u0, 1.0f) }, { at.spot(u1, -1.0f), at.spot(u1, 1.0f) }, { at.spot(m, -1.0f), at.spot(m, 1.0f) }, u0, u1, int(std::floor((l.s0 + m) / kBay)), u1 - u0 > kBay - 0.01f, wrap + u0, wrap + u1, std::min(m - all_a, all_b - m) };
            for (const int e : { 0, 1 }) {      // (its middle on the straight between its ends, as its surfaces are: in a bend the road itself lies up to a few centimetres beside it)
                const float up = (B.b[e].edge.y - B.a[e].edge.y) / std::max(u1 - u0, 0.01f); B.a[e].rise = B.b[e].rise = B.m[e].rise = up;
                B.m[e].edge = 0.5f * (B.a[e].edge + B.b[e].edge); const glm::vec3 on = B.b[e].edge - B.a[e].edge; B.m[e].on = glm::normalize(glm::vec2(on.x, on.z)); B.m[e].out = glm::normalize(B.m[e].out - B.m[e].on * glm::dot(B.m[e].out, B.m[e].on));
            }
            const bool fits = B.whole && B.to_mouth > 20.0f; const int k = B.k, half = kNiches / 2;
            const bool has_door = fits && k % kDoors == kDoors / 2, has_niche = fits && k % kNiches == half, by_door = B.whole && std::abs(k % kDoors - kDoors / 2) <= 1;
            for (const int e : { 0, 1 }) {
                const bool d = has_door && e == 1, n = has_niche;
                fine(B, e, m - all_a); ground(B, e); vault(B, e); cables(B, e); lamps(B, e); wall(B, e, d || n);
                if (d) door(B, e); else if (n) niche(B, e); else if (B.u1 - B.u0 > 0.15f) panels(B, e, e == 1 && by_door ? "s.t_green" : "s.t_panel_low", e == 1 && by_door ? "s.t_green" : "s.t_panel");
                if (B.whole && k % kEyes == 0) kerb_eye(B, e);
                if (fits && k % kSigns == 3 && !d && !n) way_out(B, e, m - all_a, all_b - m);
            }
            if (B.to_mouth > 60.0f && B.whole && k % kFans == 9) fans(B);
            if (B.to_mouth > 30.0f && B.whole && k % kSignals == 20) signals(B);
        }
        // the far model: a bare tube with its two rows of lights, for who looks down a long one
        std::vector<float> v; { const int k = std::max(1, int(std::ceil((to - from) / 24.0f))); for (int i = 0; i <= k; ++i) v.push_back(from + (to - from) * float(i) / float(k)); }
        for (size_t i = 1; i < v.size(); ++i) for (const float e : { -1.0f, 1.0f }) {
            const At p = at.spot(v[i - 1], e), q = at.spot(v[i], e); const std::vector<Rim> r = outline(p.w, 3), r2 = outline(q.w, 3);
            T.curved("l2.t_far", { put(p, -p.w, 0.0f), { 0, 1, 0 }, {} }, { put(q, -q.w, 0.0f), { 0, 1, 0 }, {} }, { put(q, kWallOut, 0.0f), { 0, 1, 0 }, {} }, { put(p, kWallOut, 0.0f), { 0, 1, 0 }, {} });
            for (size_t k = 1; k < r.size(); ++k) T.curved(k == 1 ? "l2.t_farwall" : "l2.t_far", { put(p, r[k - 1].out, k == 1 ? 0.0f : r[k - 1].up), dir(p, r[k - 1].n), {} }, { put(q, r2[k - 1].out, k == 1 ? 0.0f : r2[k - 1].up), dir(q, r2[k - 1].n), {} }, { put(q, r2[k].out, r2[k].up), dir(q, r2[k].n), {} }, { put(p, r[k].out, r[k].up), dir(p, r[k].n), {} });
            const Frame P = lamp_at(p, 0.0f, 0.2f), Q = lamp_at(q, 0.0f, 0.2f); T.curved("l2.t_lamp", { P.p(0, -0.08f, 0), P.z, {} }, { Q.p(0, -0.08f, 0), P.z, {} }, { Q.p(0, 0.08f, 0), P.z, {} }, { P.p(0, 0.08f, 0), P.z, {} });
        }
        const std::string name = b.name.empty() ? "TUNNEL" : b.name; const int metres = int(std::lround((all_b - all_a) / 10.0f)) * 10;
        for (const bool e : { false, true }) if (e ? b.mouth_b : b.mouth_a) for (const bool far_away : { false, true }) kit::draw_portal(T, at, e ? b.b : b.a, e ? 1.0f : -1.0f, name, metres, far_away);
    }
}
}  // namespace vibe::sector_roads
