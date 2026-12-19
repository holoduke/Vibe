// scatter_debris_meshes.inl - the small debris placed on the GPU every frame round the camera
// (species 19..26 = kinds 0..7, tuft_place.comp "debris"; docs/ARCHITECTURE.md "Small debris").
// Included by scatter.cpp. One mesh per kind, its vertices marked by uv.x = 20 + kind (the
// shaders' sign that this is debris: scatter.vert lays it on the ground, scatter.frag colours it). Everything lies flat: local y is the ground's normal
// (scatter.vert turns it onto the ground under the instance). Sizes are at scale 1 (m).
//   0 twig       a thin crooked stick with a side shoot
//   1 leaf       a broad leaf, a little curled (its colour from the instance: green, yellow, red-brown)
//   2 pebbles    three to five flattened pebbles
//   3 needles    a mat of fallen pine needles
//   4 cone       a pine cone lying on its side
//   5 litter     a crushed can and a scrap of paper
//   6 gravel     a spill of grit and small stones
//   7 stones     two or three fist-sized stones (the foot of a cliff)
// uv.y: 0..1 along the piece (the shader's shading); the levels of detail are the
// simplifier's (scatter.cpp).

namespace {
void debris_box(std::vector<Vertex>& v, std::vector<uint32_t>& ix, glm::vec3 a, glm::vec3 b, float r, float part) {
    // Use a round, capped section for deadwood and a light square one for twigs.
    glm::vec3 d = b - a;
    float L = glm::length(d);
    if (L < 1e-5f) return;
    d /= L;
    glm::vec3 s = glm::normalize(glm::cross(d, std::abs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    glm::vec3 u = glm::cross(s, d);
    const int sides=part==30.f ? 12 : 4;
    for (int k = 0; k < sides; ++k) {
        float a0 = float(k) * 6.2831853f/sides, a1 = a0 + 6.2831853f/sides;
        glm::vec3 o0 = (s * std::cos(a0) + u * std::sin(a0)) * r, o1 = (s * std::cos(a1) + u * std::sin(a1)) * r;
        glm::vec3 n = glm::normalize(o0 + o1);
        uint32_t base = uint32_t(v.size());
        v.push_back({ a + o0, n, { part, 0.0f } });
        v.push_back({ b + o0 * 0.7f, n, { part, 1.0f } });
        v.push_back({ b + o1 * 0.7f, n, { part, 1.0f } });
        v.push_back({ a + o1, n, { part, 0.0f } });
        ix.insert(ix.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        if (part==30.f) {
            for (int end=0;end<2;++end) {
                glm::vec3 centre=end ? b : a, normal=end ? d : -d;
                uint32_t first=uint32_t(v.size());
                v.push_back({centre,normal,{part,0.f}});
                v.push_back({centre+(end ? o1*.7f : o0),normal,{part,0.f}});
                v.push_back({centre+(end ? o0*.7f : o1),normal,{part,0.f}});
                ix.insert(ix.end(),{first,first+1,first+2});
            }
        }
    }
}
void debris_blob(std::vector<Vertex>& v, std::vector<uint32_t>& ix, glm::vec3 c, glm::vec3 r, float part, uint32_t seed) {
    // a low-poly flattened rock: an octahedron subdivided once, its corners jittered
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> j(0.82f, 1.15f);
    const int RINGS = 4, SEGS = 6;
    uint32_t base = uint32_t(v.size());
    for (int i = 0; i <= RINGS; ++i) {
        float th = 3.1415926f * float(i) / float(RINGS);
        for (int k = 0; k < SEGS; ++k) {
            float ph = 6.2831853f * float(k) / float(SEGS);
            glm::vec3 d(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            float jj = (i == 0 || i == RINGS) ? 1.0f : j(rng);
            glm::vec3 p = c + d * r * jj;
            v.push_back({ p, glm::normalize(d / r), { part, float(i) / float(RINGS) } });
        }
    }
    for (int i = 0; i < RINGS; ++i)
        for (int k = 0; k < SEGS; ++k) {
            uint32_t a = base + uint32_t(i * SEGS + k), b = base + uint32_t(i * SEGS + (k + 1) % SEGS);
            uint32_t c2 = a + SEGS, d2 = b + SEGS;
            ix.insert(ix.end(), { a, c2, b, b, c2, d2 });
        }
}
void debris_quad(std::vector<Vertex>& v, std::vector<uint32_t>& ix, glm::vec3 c, glm::vec3 ax, glm::vec3 az, float lift, float part) {
    // a bent card: four corners, the middle raised by `lift` (two triangles each side of the fold)
    uint32_t base = uint32_t(v.size());
    glm::vec3 n = glm::normalize(glm::cross(az, ax));
    if (n.y < 0.0f) n = -n;
    v.push_back({ c - ax - az, n, { part, 0.0f } });
    v.push_back({ c + ax - az, n, { part, 0.0f } });
    v.push_back({ c + glm::vec3(0, lift, 0), n, { part, 0.5f } });
    v.push_back({ c - ax + az, n, { part, 1.0f } });
    v.push_back({ c + ax + az, n, { part, 1.0f } });
    ix.insert(ix.end(), { base, base + 2, base + 1, base + 1, base + 2, base + 4, base + 4, base + 2, base + 3, base + 3, base + 2, base });
    // (the underside, so a curled edge seen from below is not a hole)
    ix.insert(ix.end(), { base, base + 1, base + 2, base + 1, base + 4, base + 2, base + 4, base + 3, base + 2, base + 3, base, base + 2 });
}
}  // namespace

void build_debris(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int kind) {
    std::mt19937 rng(911u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    // 0 twig: 0.45 m, crooked, a side shoot
    if (kind == 0) {
        const float P = 20.0f;
        glm::vec3 a(-0.22f, 0.008f, 0.0f), m(0.0f, 0.012f, 0.025f), b(0.23f, 0.008f, -0.01f);
        debris_box(v, ix, a, m, 0.009f, P);
        debris_box(v, ix, m, b, 0.007f, P);
        debris_box(v, ix, m * 0.4f + b * 0.6f, glm::vec3(0.12f, 0.01f, 0.12f), 0.004f, P);
    }
    // 1 leaf: 9 x 6 cm, curled along its midrib
    if (kind == 1) debris_quad(v, ix, glm::vec3(0.0f, 0.004f, 0.0f), glm::vec3(0.03f, 0.006f, 0.0f), glm::vec3(0.0f, 0.0f, 0.045f), 0.006f, 21.0f);
    // 2 pebbles
    if (kind == 2) for (int i = 0; i < 4; ++i) {
        float r = 0.018f + 0.02f * u01(rng);
        debris_blob(v, ix, glm::vec3(u01(rng) * 0.16f - 0.08f, r * 0.12f, u01(rng) * 0.16f - 0.08f), glm::vec3(r, r * 0.55f, r * (0.8f + 0.4f * u01(rng))), 22.0f, 100u + uint32_t(i));
    }
    // 3 needles: 40 thin cards over 0.35 m
    // (a low heap, thickest in the middle, the needles crossing at slants: it reads as a mat of
    //  needles from standing height and stands above the ground's own relief)
    if (kind == 3) for (int i = 0; i < 90; ++i) {
        float ang = u01(rng) * 6.2831853f, l = 0.025f + 0.02f * u01(rng);
        float rx = u01(rng) * 2.0f - 1.0f, rz = u01(rng) * 2.0f - 1.0f;
        float heap = std::max(0.0f, 1.0f - (rx * rx + rz * rz));
        glm::vec3 c(rx * 0.2f, 0.004f + 0.028f * heap * u01(rng), rz * 0.2f);
        float tilt = (u01(rng) - 0.5f) * 0.4f * l;
        glm::vec3 ax(std::cos(ang) * l, tilt, std::sin(ang) * l), az(-std::sin(ang) * 0.0022f, 0.0f, std::cos(ang) * 0.0022f);
        debris_quad(v, ix, c, ax, az, 0.0f, 23.0f);
    }
    // 4 cone: a stack of scales round an axis lying along x
    if (kind == 4) {
        const float P = 24.0f;
        for (int i = 0; i < 5; ++i) {
            float t = float(i) / 4.0f;
            float rr = 0.022f * std::sin(0.3f + 2.6f * t) + 0.006f;
            debris_blob(v, ix, glm::vec3(-0.035f + 0.07f * t, 0.024f, 0.0f), glm::vec3(0.014f, rr, rr), P, 200u + uint32_t(i));
        }
    }
    // 5 litter: a crushed can lying down (an 8-sided tube, squashed) and a scrap of paper
    if (kind == 5) {
        const float P = 25.0f;
        uint32_t base = uint32_t(v.size());
        for (int s = 0; s <= 1; ++s)
            for (int k = 0; k < 8; ++k) {
                float a = 6.2831853f * float(k) / 8.0f;
                glm::vec3 n(0.0f, std::sin(a), std::cos(a));
                glm::vec3 p(s ? 0.06f : -0.06f, 0.033f + 0.033f * std::sin(a) * (s ? 0.45f : 0.9f), 0.033f * std::cos(a) * (s ? 1.25f : 1.0f));
                v.push_back({ p, n, { P, float(s) } });
            }
        for (int k = 0; k < 8; ++k) {
            uint32_t a = base + uint32_t(k), b = base + uint32_t((k + 1) % 8);
            ix.insert(ix.end(), { a, b, a + 8, b, b + 8, a + 8 });
        }
        debris_quad(v, ix, glm::vec3(0.06f, 0.003f, 0.10f), glm::vec3(0.07f, 0.004f, 0.02f), glm::vec3(-0.015f, 0.0f, 0.05f), 0.01f, P + 0.25f);
    }
    // 6 gravel: 14 grains over 0.45 m
    if (kind == 6) for (int i = 0; i < 14; ++i) {
        float r = 0.008f + 0.016f * u01(rng) * u01(rng);
        debris_blob(v, ix, glm::vec3(u01(rng) * 0.45f - 0.225f, r * 0.2f, u01(rng) * 0.45f - 0.225f), glm::vec3(r, r * 0.6f, r), 26.0f, 300u + uint32_t(i));
    }
    // 7 stones: two or three fist-sized (2026-12-09: the pebbles and stones two fifths of their height in the ground, was a quarter -
    //  they sat on the soil; scatter.frag "STONES LIE IN THE GROUND")
    if (kind == 7) for (int i = 0; i < 3; ++i) {
        float r = 0.045f + 0.06f * u01(rng);
        debris_blob(v, ix, glm::vec3(u01(rng) * 0.3f - 0.15f, r * 0.12f, u01(rng) * 0.3f - 0.15f), glm::vec3(r, r * 0.7f, r * (0.8f + 0.3f * u01(rng))), 27.0f, 400u + uint32_t(i));
    }
    // THE STRAND LINE (2026-12-01; tuft_place.comp places them along the sea's high-water mark):
    // 8 wrack: folded, tapering ribbons. Each runs across a low heap, with
    // both ends on the sand. A few bladders ride the midribs of the fronds.
    if (kind == 8) {
        const glm::vec3 up(0, 1, 0);
        constexpr int steps = 8;
        for (int i = 0; i < 10; ++i) {
            float a = u01(rng) * 6.2831853f;
            glm::vec3 dir(std::cos(a), 0, std::sin(a)), side(-dir.z, 0, dir.x);
            glm::vec3 center = side * (0.19f * (u01(rng) - 0.5f)) + dir * (0.11f * (u01(rng) - 0.5f));
            float length = 0.18f + 0.27f * u01(rng), width = 0.008f + 0.013f * u01(rng);
            float phase = u01(rng) * 6.2831853f, tone = 0.10f + 0.49f * u01(rng);
            float lift = 0.012f + 0.003f * float(i);
            for (int j = 0; j <= steps; ++j) {
                float t = float(j) / steps, lobe = std::sin(t * 3.14159265f);
                float turn = phase + 7.5f * t, roll = 0.6f * std::sin(phase + 11.0f * t);
                glm::vec3 p = center + dir * (length * (t - 0.5f)) + side * (0.085f * length * std::sin(turn))
                            + up * (0.001f + lobe * (lift + 0.009f * std::sin(2.0f * turn)));
                glm::vec3 tangent = glm::normalize(dir + side * (0.6375f * std::cos(turn)) + up * (0.26f * std::cos(2.0f * turn)));
                glm::vec3 across = glm::normalize(glm::cross(tangent, up) + roll * up);
                glm::vec3 n = glm::normalize(glm::cross(across, tangent));
                float w = width * (0.09f + lobe * (0.82f + 0.21f * std::sin(2.0f * turn)));
                uint32_t base = uint32_t(v.size());
                for (int k = -1; k <= 1; ++k) {
                    float s = float(k);
                    glm::vec3 q = p + w * (across * s - n * (0.26f * std::abs(s)));
                    v.push_back({ q, glm::normalize(n + 0.35f * s * across), {28.0f + 0.38f * s, tone + 0.16f * t} });
                }
                if (j > 0) for (uint32_t k = 0; k < 2; ++k) {
                    uint32_t b = base + k, f = b - 3;
                    ix.insert(ix.end(), {f, f+1, b, b, f+1, b+1, f, b, f+1, b, b+1, f+1});
                }
            }
            if (i >= 7) {
                glm::vec3 p = v[v.size() - 3 * (3 + i % 3) + 1].position;
                size_t v0 = v.size();
                debris_blob(v, ix, p + 0.005f * up, glm::vec3(0.009f,0.006f,0.007f), 28.0f, 500u + uint32_t(i));
                for (size_t q = v0; q < v.size(); ++q) v[q].uv.y = 0.95f;
            }
        }
    }
    // 9 shells: ribs radiate from a domed hinge to a scalloped lip. The
    // last valve is an elongated, smooth mussel. uv.x carries growth radius.
    if (kind == 9) for (int i = 0; i < 4; ++i) {
        const bool mussel = i == 3;
        float r = mussel ? 0.034f : 0.016f + 0.016f * u01(rng);
        float a = 6.2831853f * u01(rng), tone = mussel ? 0.92f : 0.13f + 0.24f * float(i);
        glm::vec3 dir(std::cos(a), 0, std::sin(a)), side(-dir.z, 0, dir.x), up(0,1,0);
        glm::vec3 center((i % 2 ? 1.f : -1.f) * (0.028f + 0.055f * u01(rng)), 0,
                         (i < 2 ? 1.f : -1.f) * (0.020f + 0.045f * u01(rng)));
        const int segs = mussel ? 12 : 24;
        float dome = mussel ? 0.35f : 0.54f;
        uint32_t top = uint32_t(v.size());
        v.push_back({center + up * (dome * r), up, {29.f, tone}});
        for (int j = 1; j <= 3; ++j) {
            float phi = float(j) * 0.55f, radius = std::sin(phi);
            uint32_t ring = uint32_t(v.size());
            for (int k = 0; k < segs; ++k) {
                float th = 6.2831853f * float(k) / float(segs);
                float fluting = mussel ? 0.f : (k % 2 ? 0.043f : -0.043f);
                float breadth = (mussel ? 0.43f : 0.86f) * (1.f + 0.23f * std::cos(th));
                glm::vec3 radial = dir * std::cos(th) + side * (breadth * std::sin(th));
                glm::vec3 q = (radial + dir * 0.23f) * (radius * (1.f + fluting)) + up * (dome * std::cos(phi) + fluting * radius);
                glm::vec3 n = glm::normalize((dir * std::cos(th) + side * (std::sin(th) / breadth)) * (radius * dome) + up * std::cos(phi));
                v.push_back({center + r * q, n, {29.f + 0.38f * radius, tone + fluting}});
                uint32_t b = ring + k, c = ring + (k + 1) % segs;
                if (j == 1) ix.insert(ix.end(), {top, c, b});
                else ix.insert(ix.end(), {b - segs, c - segs, b, b, c - segs, c});
            }
        }
    }
    // 10 driftwood: a bleached branch ~1.2 m with a fork and a stub
    if (kind == 10) {
        const float P = 30.0f;
        glm::vec3 a(-0.62f, 0.035f, 0.02f), m(-0.05f, 0.04f, -0.04f), b(0.58f, 0.03f, 0.05f);
        debris_box(v, ix, a, m, 0.045f, P);
        debris_box(v, ix, m, b, 0.034f, P);
        debris_box(v, ix, m * 0.5f + b * 0.5f, glm::vec3(0.45f, 0.025f, 0.33f), 0.02f, P);
        debris_box(v, ix, a * 0.6f + m * 0.4f, glm::vec3(-0.30f, 0.03f, -0.16f), 0.016f, P);
    }
}

// THE STONE CARPET's stones (2026-12-13; engine/stone_carpet.h make_stone - species 37..44, placed by tuft_place.comp
// carpet_place): 1 m across, the box's middle on the origin; uv.x = 40 (scatter.vert / .frag / tuft_shadow.vert: a carpet
// stone), uv.y = half its height (the shaders sink it by its buried share of the height). Levels 0 through 3.
void build_carpet_stone(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int shape, int level) {
    const scarpet::StoneMesh M = scarpet::make_stone(shape, level);
    const uint32_t base = uint32_t(v.size());
    for (size_t i = 0; i < M.p.size(); ++i) v.push_back({ M.p[i], M.n[i], { 40.0f, M.half_h } });
    for (uint32_t k : M.idx) ix.push_back(base + k);
}
