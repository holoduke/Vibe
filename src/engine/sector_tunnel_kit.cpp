// The shapes a tunnel's fittings are made of: sector_tunnel_kit.h.
#include "engine/sector_tunnel_kit.h"

namespace vibe::sector_roads::kit {

std::vector<Rim> outline(float w, int arc) {
    std::vector<Rim> v; const float X = w + kWallOut;
    v.push_back({ kWalk, kKerb, { -1.0f, 0.03f }, 0.0f }); v.push_back({ kWallOut, kWallTop, { -1.0f, 0.0f }, kWallTop - kKerb });
    for (int i = 1; i <= arc; ++i) {
        const float a = 0.5f * kPi * float(i) / float(arc), x = X * std::cos(a), y = kWallTop + kVault * std::sin(a);
        const Rim& b = v.back();
        v.push_back({ x - w, y, -glm::normalize(glm::vec2(std::cos(a) / X, std::sin(a) / kVault)), b.along + glm::distance(glm::vec2(b.out, b.up), glm::vec2(x - w, y)) });
    }
    return v;
}

Frame lamp_at(const At& q, float on, float off) {
    const float t = 0.305f * kPi, X = q.w + kWallOut; const glm::vec2 n = -glm::normalize(glm::vec2(std::cos(t) / X, std::sin(t) / kVault)), at(X * std::cos(t) - q.w, kWallTop + kVault * std::sin(t));
    const glm::vec3 z = dir(q, glm::normalize(n * 0.75f + glm::vec2(0.0f, -0.5f))), x = glm::normalize(glm::vec3(q.on.x, q.rise, q.on.y));
    return { put(q, at.x + n.x * off, at.y + n.y * off, on), x, glm::normalize(glm::cross(z, x)), z };
}

void plate(Text& T, const char* m, const Frame& F, float x0, float x1, float y0, float y1, float z) {
    T.curved(m, { F.p(x0, y0, z), F.z, { x0, y0 } }, { F.p(x1, y0, z), F.z, { x1, y0 } }, { F.p(x1, y1, z), F.z, { x1, y1 } }, { F.p(x0, y1, z), F.z, { x0, y1 } });
}

void box(Text& T, const char* m, const Frame& F, float x0, float x1, float y0, float y1, float z0, float z1, unsigned s) {
    const auto f = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, glm::vec2 u0, glm::vec2 u1) { T.curved(m, { a, n, u0 }, { b, n, { u1.x, u0.y } }, { c, n, u1 }, { d, n, { u0.x, u1.y } }); };
    if (s & kFront) f(F.p(x0, y0, z1), F.p(x1, y0, z1), F.p(x1, y1, z1), F.p(x0, y1, z1), F.z, { x0, y0 }, { x1, y1 });
    if (s & kBack)  f(F.p(x0, y0, z0), F.p(x1, y0, z0), F.p(x1, y1, z0), F.p(x0, y1, z0), -F.z, { x0, y0 }, { x1, y1 });
    if (s & kLeft)  f(F.p(x0, y0, z0), F.p(x0, y0, z1), F.p(x0, y1, z1), F.p(x0, y1, z0), -F.x, { z0, y0 }, { z1, y1 });
    if (s & kRight) f(F.p(x1, y0, z0), F.p(x1, y0, z1), F.p(x1, y1, z1), F.p(x1, y1, z0), F.x, { z0, y0 }, { z1, y1 });
    if (s & kTop)   f(F.p(x0, y1, z0), F.p(x1, y1, z0), F.p(x1, y1, z1), F.p(x0, y1, z1), F.y, { x0, z0 }, { x1, z1 });
    if (s & kUnder) f(F.p(x0, y0, z0), F.p(x1, y0, z0), F.p(x1, y0, z1), F.p(x0, y0, z1), -F.y, { x0, z0 }, { x1, z1 });
}

void slab(Text& T, const char* m, const Frame& F, const Corners& q, float z0, float z1, float b, float rough, uint32_t seed, glm::vec2 uv) {
    const glm::vec2 c[4] = { q.a, q.b, q.c, q.d }, mid = 0.25f * (q.a + q.b + q.c + q.d); glm::vec2 in[4];
    if (std::min(glm::distance(q.a, q.b) + glm::distance(q.d, q.c), glm::distance(q.a, q.d) + glm::distance(q.b, q.c)) < 5.0f * b) return;      // (a sliver)
    for (int i = 0; i < 4; ++i) { const glm::vec2 u = c[(i + 1) % 4] - c[i], v = c[(i + 3) % 4] - c[i]; const float a = glm::length(u), d = glm::length(v); in[i] = a < 2.5f * b || d < 2.5f * b ? glm::mix(c[i], mid, 0.35f) : c[i] + u / a * b + v / d * b; }
    const auto P = [&](glm::vec2 v, float z) { return F.p(v.x, v.y, z); };
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4; const glm::vec2 e = c[j] - c[i], n2 = glm::length(e) > 1e-4f ? glm::normalize(glm::vec2(e.y, -e.x)) : glm::vec2(0.0f);
        if (glm::length(e) < 1e-3f) continue;
        const glm::vec3 side = F.d(n2.x, n2.y, 0.0f), lean = F.d(n2.x, n2.y, 1.0f); const float l = glm::length(e);
        const glm::vec2 deep = n2 * (z1 - z0); (void)l;
        T.curved(m, { P(c[i], z0), side, uv + c[i] + deep }, { P(c[j], z0), side, uv + c[j] + deep }, { P(c[j], z1 - b), side, uv + c[j] }, { P(c[i], z1 - b), side, uv + c[i] });
        T.curved(m, { P(c[i], z1 - b), glm::normalize(side + lean), uv + c[i] }, { P(c[j], z1 - b), glm::normalize(side + lean), uv + c[j] }, { P(in[j], z1), glm::normalize(F.z + lean), uv + in[j] }, { P(in[i], z1), glm::normalize(F.z + lean), uv + in[i] });
    }
    if (rough <= 0.0f) { T.curved(m, { P(in[0], z1), F.z, uv + in[0] }, { P(in[1], z1), F.z, uv + in[1] }, { P(in[2], z1), F.z, uv + in[2] }, { P(in[3], z1), F.z, uv + in[3] }); return; }
    // hewn: its face stands out in the middle, uneven
    const int nx = std::clamp(int(glm::distance(in[0], in[1]) / 0.11f), 2, 12), ny = std::clamp(int(glm::distance(in[0], in[3]) / 0.09f), 2, 6);
    const auto spot = [&](int i, int j) { const float a = float(i) / float(nx), d = float(j) / float(ny); return glm::mix(glm::mix(in[0], in[1], a), glm::mix(in[3], in[2], a), d); };
    const auto high = [&](int i, int j) { if (i <= 0 || j <= 0 || i >= nx || j >= ny) return z1;
        // (broken off in two or three planes that meet in a ridge, and a chisel's marks on them)
        const float a = float(i) / float(nx) - 0.5f, d = float(j) / float(ny) - 0.5f; float h = 1.0f;
        for (uint32_t k = 0; k < 3; ++k) h = std::min(h, 0.62f + 0.38f * part(seed, 900u + k) + 1.7f * (part(seed, 910u + k) - 0.5f) * a + 1.5f * (part(seed, 920u + k) - 0.5f) * d);
        return z1 + rough * (0.12f + 0.68f * std::max(h, 0.0f) + 0.24f * part(seed, uint32_t(i * 16 + j))); };
    const auto V = [&](int i, int j) {
        const float gx = (high(i + 1, j) - high(i - 1, j)) / std::max(glm::distance(spot(std::min(i + 1, nx), j), spot(std::max(i - 1, 0), j)), 0.02f), gy = (high(i, j + 1) - high(i, j - 1)) / std::max(glm::distance(spot(i, std::min(j + 1, ny)), spot(i, std::max(j - 1, 0))), 0.02f);
        return Text::V{ P(spot(i, j), high(i, j)), F.d(-gx, -gy, 1.0f), uv + spot(i, j) };
    };
    for (int i = 0; i < nx; ++i) for (int j = 0; j < ny; ++j) T.curved(m, V(i, j), V(i + 1, j), V(i + 1, j + 1), V(i, j + 1));
}

void pipe(Text& T, const char* m, glm::vec3 a, glm::vec3 b, float r, int sides, bool ends) {
    const glm::vec3 d = b - a; const float len = glm::length(d);
    if (len < 1e-4f) return;
    const glm::vec3 t = d / len, u = glm::normalize(glm::cross(std::abs(t.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), t)), v = glm::cross(t, u);
    const auto n = [&](int i) { const float k = 2.0f * kPi * float(i % sides) / float(sides); return u * std::cos(k) + v * std::sin(k); };
    for (int i = 0; i < sides; ++i) {
        const glm::vec3 p = n(i), q = n(i + 1); const float c0 = r * 2.0f * kPi * float(i) / float(sides), c1 = r * 2.0f * kPi * float(i + 1) / float(sides);
        T.curved(m, { a + p * r, p, { 0, c0 } }, { b + p * r, p, { len, c0 } }, { b + q * r, q, { len, c1 } }, { a + q * r, q, { 0, c1 } });
    }
    if (ends) for (const float e : { -1.0f, 1.0f }) for (int i = 0; i < sides; i += 2) {
        const glm::vec3 c = e < 0 ? a : b, k = t * e; T.curved(m, { c, k, {} }, { c + n(i) * r, k, {} }, { c + n(i + 1) * r, k, {} }, { c + n(i + 2) * r, k, {} });
    }
}

void turned(Text& T, const char* m, const Frame& F, const std::vector<glm::vec2>& line, int sides) {
    for (size_t k = 1; k < line.size(); ++k) {
        const glm::vec2 a = line[k - 1], b = line[k], e = b - a; if (glm::length(e) < 1e-5f) continue;
        const glm::vec2 n = glm::normalize(glm::vec2(e.y, -e.x));      // (radius, z)
        for (int i = 0; i < sides; ++i) {
            const float s = 2.0f * kPi * float(i) / float(sides), t = 2.0f * kPi * float(i + 1) / float(sides);
            const auto V = [&](glm::vec2 q, float g) { return Text::V{ F.p(q.x * std::cos(g), q.x * std::sin(g), q.y), F.d(n.x * std::cos(g), n.x * std::sin(g), n.y), { q.x * g, q.y } }; };
            T.curved(m, V(a, s), V(a, t), V(b, t), V(b, s));
        }
    }
}
void disc(Text& T, const char* m, const Frame& F, float r, float z, int sides) {
    for (int i = 0; i < sides; i += 2) {
        const auto V = [&](int k) { const float g = 2.0f * kPi * float(k) / float(sides); return Text::V{ F.p(r * std::cos(g), r * std::sin(g), z), F.z, { r * std::cos(g), r * std::sin(g) } }; };
        T.curved(m, { F.p(0, 0, z), F.z, {} }, V(i), V(i + 1), V(i + 2));
    }
}

namespace {
// Strokes on a field 4 wide and 6 high: points as two digits, a space between strokes.
const char* strokes(char c) {
    switch (c) {
        case 'A': return "002640 1232"; case 'B': return "00063645443303 3342413000"; case 'C': return "4536160501103041"; case 'D': return "00062645412000";
        case 'E': return "40000646 0333"; case 'F': return "000646 0333"; case 'G': return "453616050110304143 4323"; case 'H': return "0006 4046 0343"; case 'I': return "2026";
        case 'J': return "464130100102"; case 'K': return "0006 4602 1340"; case 'L': return "060040"; case 'M': return "0006234640"; case 'N': return "00064046";
        case 'O': case '0': return "100105163645413010"; case 'P': return "0006364544330303"; case 'Q': return "100105163645413010 2240"; case 'R': return "00063645443303 2340";
        case 'S': return "4536160504133342413010 1001"; case 'T': return "0646 2620"; case 'U': return "060110304146"; case 'V': return "062046"; case 'W': return "0610233046"; case 'X': return "0046 0640";
        case 'Y': return "062346 2320"; case 'Z': return "06460040"; case '1': return "052620"; case '2': return "05163645440040"; case '3': return "05163645443342413010 1001 1333"; case '4': return "30360242";
        case '5': return "460603334241301001"; case '6': return "4536160501103041423303"; case '7': return "064610"; case '8': return "13040516364544331302011030414233"; case '9': return "0110304145361605041343";
        case '-': return "1333"; case '.': return "2021"; case 'm': return "0004 04142320 23344440"; case '<': return "350331"; case '>': return "154311";
        default: return "";
    }
}
void stroke(Text& T, const char* m, const Frame& F, glm::vec2 a, glm::vec2 b, float half, float z, float deep) {
    const glm::vec2 d = b - a; const float len = glm::length(d); if (len < 1e-5f) return;
    const glm::vec2 t = d / len * half, n(-t.y, t.x); a -= t * 0.85f; b += t * 0.85f;
    const glm::vec2 c[4] = { a - n, b - n, b + n, a + n };
    T.curved(m, { F.p(c[0].x, c[0].y, z + deep), F.z, c[0] }, { F.p(c[1].x, c[1].y, z + deep), F.z, c[1] }, { F.p(c[2].x, c[2].y, z + deep), F.z, c[2] }, { F.p(c[3].x, c[3].y, z + deep), F.z, c[3] });
    if (deep > 0.0f) for (int i = 0; i < 4; ++i) { const glm::vec2 e = c[(i + 1) % 4] - c[i]; const glm::vec3 s = F.d(e.y, -e.x, 0.0f); T.curved(m, { F.p(c[i].x, c[i].y, z), s, {} }, { F.p(c[(i + 1) % 4].x, c[(i + 1) % 4].y, z), s, {} }, { F.p(c[(i + 1) % 4].x, c[(i + 1) % 4].y, z + deep), s, {} }, { F.p(c[i].x, c[i].y, z + deep), s, {} }); }
}
}  // namespace

void letters(Text& T, const char* m, const Frame& F, float x, float y, float h, std::string_view text, float weight, float z, float deep) {
    const float k = h / 6.0f; const auto wide = [&](char c) { return c == ' ' ? 3.0f : c == 'I' || c == '.' ? 2.6f : 5.6f; };
    float all = 0.0f; for (const char c : text) all += wide(c);
    float at = x - 0.5f * (all - 1.6f) * k;
    for (const char c : text) {
        const float left = at - (c == 'I' || c == '.' ? 1.5f * k : 0.0f);
        const char* s = strokes(c); bool on = false; glm::vec2 was(0.0f);
        while (*s) {
            if (*s == ' ' || !s[1]) { on = false; ++s; continue; }
            const glm::vec2 q(left + float(s[0] - '0') * k, y + float(s[1] - '0') * k);
            if (on) stroke(T, m, F, was, q, 0.5f * weight * h, z, deep);
            was = q; on = true; s += 2;
        }
        at += wide(c) * k;
    }
}

void running_man(Text& T, const char* m, const Frame& F, float x, float y, float h, float z, bool to_the_left) {
    const float f = to_the_left ? -1.0f : 1.0f; const auto P = [&](float a, float b) { return glm::vec2(x + f * (a - 0.5f) * h, y + b * h); };
    const auto limb = [&](std::initializer_list<glm::vec2> v, float half) { const glm::vec2* was = nullptr; for (const glm::vec2& q : v) { if (was) stroke(T, m, F, *was, q, half * h, z, 0.0f); was = &q; } };
    disc(T, m, F.at(P(0.66f, 0.88f).x, P(0.66f, 0.88f).y, 0.0f), 0.085f * h, z, 16);
    limb({ P(0.58f, 0.70f), P(0.47f, 0.46f) }, 0.075f);
    limb({ P(0.59f, 0.73f), P(0.74f, 0.60f), P(0.88f, 0.67f) }, 0.032f); limb({ P(0.56f, 0.73f), P(0.36f, 0.70f), P(0.28f, 0.55f) }, 0.032f);
    limb({ P(0.49f, 0.44f), P(0.69f, 0.34f), P(0.66f, 0.10f) }, 0.042f); limb({ P(0.46f, 0.43f), P(0.36f, 0.23f), P(0.12f, 0.21f) }, 0.042f);
}
}  // namespace vibe::sector_roads::kit
