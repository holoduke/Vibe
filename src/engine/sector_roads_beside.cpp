// What stands beside a road over a mountain: guard rails, arrow boards, marker posts (sector_roads.h Rail, Board).
#include "engine/sector_roads_text.h"

namespace vibe::sector_roads {

// What stands beside a road (Rail, Board, posts), as triangles for the eye.
void beside(Text& T, const Where& place) {
    const Line& l = place.l;
    if (l.rails.empty() && l.boards.empty() && l.posts <= 0.0f) return;
    const float len = place.length();
    const auto spot = [&](float u, float e) { return place.spot(u, e); };
    const auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    // GUARD RAILS: a folded band of steel on posts every 4 m
    constexpr float kOut = 0.62f;
    for (const Rail& q : l.rails) {
        const auto down = [&](float u) { return smooth(std::min(q.ends_a ? (u - q.a) / 9.0f : 1.0f, q.ends_b ? (q.b - u) / 9.0f : 1.0f)); };
        static constexpr float in[5] = { 0.0f, 0.075f, 0.0f, 0.075f, 0.0f }, up[5] = { 0.44f, 0.51f, 0.60f, 0.69f, 0.76f };
        const int k = std::max(1, int(std::lround((q.b - q.a) / 2.5f)));
        for (int i = 0; i < k; ++i) {
            const float u0 = q.a + (q.b - q.a) * float(i) / float(k), u1 = q.a + (q.b - q.a) * float(i + 1) / float(k), f0 = down(u0), f1 = down(u1);
            const At a = spot(u0, q.side), b = spot(u1, q.side);
            const auto y = [&](int j, float f) { return up[j] * f - 0.35f * (1.0f - f); };
            const glm::vec3 to_road(-a.out.x, 0.0f, -a.out.y);
            for (int j = 0; j < 4; ++j) {
                const glm::vec3 p0 = put(a, kOut - in[j], y(j, f0)), p1 = put(b, kOut - in[j], y(j, f1)), p2 = put(b, kOut - in[j + 1], y(j + 1, f1)), p3 = put(a, kOut - in[j + 1], y(j + 1, f0));
                const glm::vec3 c = glm::cross(p1 - p0, p3 - p0); const float cl = glm::length(c);
                if (cl > 1e-6f) T.face("s.r_rail", p0, p1, p2, p3, glm::dot(c, to_road) < 0.0f ? -c / cl : c / cl);
            }
            T.face("s.r_rail", put(a, kOut + 0.012f, y(0, f0)), put(b, kOut + 0.012f, y(0, f1)), put(b, kOut + 0.012f, y(4, f1)), put(a, kOut + 0.012f, y(4, f0)), -to_road);
        }
        for (float g = std::ceil((l.s0 + q.a) / 4.0f) * 4.0f; g < l.s0 + q.b; g += 4.0f) {
            const float u = g - l.s0, f = down(u);
            if (f > 0.35f) box(T, "s.r_rail", spot(u, q.side), kOut + 0.06f, 0.0f, 0.045f, 0.03f, -0.75f, 0.72f * f - 0.35f * (1.0f - f), true);
        }
    }
    // ARROW BOARDS: white with a red arrow that points into the bend, for who comes from either way
    for (const Board& q : l.boards) {
        const At a = spot(q.at, q.side);
        const float c = 1.55f, y = 1.18f, h = 0.36f;
        for (const float x : { -0.22f, 0.22f }) box(T, "s.r_rail", a, c + x, 0.0f, 0.03f, 0.03f, -1.6f, y - h + 0.02f, false);
        box(T, "s.r_post", a, c, 0.0f, h, 0.02f, y - h, y + h, true);
        for (const float e : { -1.0f, 1.0f }) {
            const glm::vec3 nrm(e * a.on.x, 0.0f, e * a.on.y);
            const auto v = [&](float in, float up) { return put(a, c - in, y + up, e * 0.026f); };      // (`in`: towards the inside of the bend)
            for (const float k : { -1.0f, 1.0f }) T.face("s.r_red", v(-0.27f, k * 0.29f), v(-0.03f, k * 0.29f), v(0.27f, 0.0f), v(0.03f, 0.0f), nrm);
        }
    }
    // POSTS: white, a black band with a glint on it
    if (l.posts > 0.0f) for (float g = std::ceil(l.s0 / l.posts) * l.posts; g < l.s0 + len; g += l.posts) for (const float e : { -1.0f, 1.0f }) {
        const float u = g - l.s0;
        if (std::any_of(l.bores.begin(), l.bores.end(), [&](const Bore& b) { return u > b.a - 6.0f && u < b.b + 6.0f; })) continue;
        if (std::any_of(l.bridges.begin(), l.bridges.end(), [&](const Bridge& b) { return u > b.a - 2.0f && u < b.b + 2.0f; })) continue;
        if (std::any_of(l.rails.begin(), l.rails.end(), [&](const Rail& q) { return q.side == e && u > q.a - 1.0f && u < q.b + 1.0f; })) continue;
        const At a = spot(u, e);
        box(T, "s.r_post", a, 1.0f, 0.0f, 0.055f, 0.04f, -0.9f, 0.62f, false); box(T, "s.r_black", a, 1.0f, 0.0f, 0.055f, 0.04f, 0.62f, 0.80f, false); box(T, "s.r_post", a, 1.0f, 0.0f, 0.055f, 0.04f, 0.80f, 0.92f, true);
        for (const float k : { -1.0f, 1.0f }) T.face("s.r_glint", put(a, 0.97f, 0.66f, k * 0.043f), put(a, 1.03f, 0.66f, k * 0.043f), put(a, 1.03f, 0.76f, k * 0.043f), put(a, 0.97f, 0.76f, k * 0.043f), glm::vec3(k * a.on.x, 0, k * a.on.y));
    }
}

}  // namespace vibe::sector_roads
