// scatter_reef_meshes.inl - the underwater world's plants and animals (2026-12-25), species 58..71 = kinds 0..13, parts
// 61..74 (scatter.vert moves them - sea_life.glsl "THE REEF" -, scatter.frag colours them). Placed on the GPU every frame
// (tuft_place.comp reef_place). Included by scatter.cpp after scatter_sea_meshes.inl. Metres at scale 1, y up, +x forward
// for what swims; what grows stands on y = 0. `level` 0 near, 1 from 22 m, 2 from 48 m. uv.x = part +- 0.4:
//   0 giant kelp   uv.x across, uv.y 0..0.18 stipe, 0.19 bladder, 0.2..1 blade   (6 m)
//   1 sea fan      uv.y 0 at the foot .. 1 at the rim                            (0.8 m, in the y-z plane)
//   2 soft coral   uv.y along a finger                                           (0.35 m)
//   3 anemone      uv.y 0..0.2 the column, 0.2..1 a tentacle                     (0.25 m)
//   4 tube sponge  uv.y 0..0.9 the tube, 1 its inside                            (0.5 m)
//   5 coral head   uv.y height                                                   (0.5 m)
//   6 starfish     uv.y from the middle to the arm's tip                         (0.3 m across)
//   7 urchin       uv.y 0 the shell, 1 a spine's tip                             (0.2 m across)
//   8 a school of slim silver fish, 9 a group of deep-bodied striped fish, 10 one large fish: uv.x along the body (head +),
//     uv.y the fish's number, every fish built at the origin
//   11 jellyfish   uv.y 0..0.45 the bell from its top, 0.5..1 the arms and tentacles down
//   12 eagle ray   uv.x along the body, uv.y |z| / half span (the tail 0)
//   13 a diver's bubbles

// a tube of `sides` through `n` points with radii; uv.y runs t0 -> t1
void reef_tube(std::vector<Vertex>& v, std::vector<uint32_t>& ix, const glm::vec3* c, const float* r, int n, int sides, float part, float t0, float t1) {
    const uint32_t b0 = uint32_t(v.size());
    for (int i = 0; i < n; ++i) {
        const glm::vec3 d = glm::normalize(c[std::min(i + 1, n - 1)] - c[std::max(i - 1, 0)] + glm::vec3(0.0f, 1e-5f, 0.0f));
        const glm::vec3 a = glm::normalize(glm::cross(d, std::abs(d.x) < 0.8f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1))), b = glm::cross(d, a);
        for (int k = 0; k < sides; ++k) {
            const float ph = 6.2831853f * float(k) / float(sides);
            const glm::vec3 o = a * std::cos(ph) + b * std::sin(ph);
            v.push_back({ c[i] + o * r[i], o, { part + 0.4f * std::cos(ph), glm::mix(t0, t1, float(i) / float(n - 1)) } });
        }
    }
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < sides; ++k) {
            const uint32_t p = b0 + uint32_t(i * sides + k), q = b0 + uint32_t(i * sides + (k + 1) % sides), s = uint32_t(sides);
            ix.insert(ix.end(), { p, q, p + s, q, q + s, p + s });
        }
}

// a fish's body: rings along x (x, half height up, half height down, half width) of `sides` points
struct ReefRing { float x, up, down, w; };
void reef_body(std::vector<Vertex>& v, std::vector<uint32_t>& ix, const ReefRing* R, int n, int sides, float part, float half, float uvy) {
    const uint32_t b0 = uint32_t(v.size());
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < sides; ++k) {
            const float ph = 6.2831853f * float(k) / float(sides), s = std::sin(ph), c = std::cos(ph);
            const float h = s >= 0.0f ? R[i].up : R[i].down;
            const ReefRing& A = R[std::max(i - 1, 0)]; const ReefRing& B = R[std::min(i + 1, n - 1)];
            const float taper = -((B.up + B.w) - (A.up + A.w)) / std::max(std::abs(B.x - A.x), 1e-4f) * (B.x > A.x ? 1.0f : -1.0f) * 0.5f;
            const glm::vec3 nn = glm::normalize(glm::vec3(taper, s / std::max(h, 1e-4f) * R[i].w, c) + glm::vec3(0, 1e-5f, 0));
            v.push_back({ glm::vec3(R[i].x, s * h, c * R[i].w), nn, { part + glm::clamp(R[i].x / half, -1.0f, 1.0f) * 0.4f, uvy } });
        }
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < sides; ++k) {
            const uint32_t p = b0 + uint32_t(i * sides + k), q = b0 + uint32_t(i * sides + (k + 1) % sides), s = uint32_t(sides);
            ix.insert(ix.end(), { p, p + s, q, q, p + s, q + s });
        }
}
// a flat fin through 3 or 4 points (a fan from the first)
void reef_fin(std::vector<Vertex>& v, std::vector<uint32_t>& ix, std::initializer_list<glm::vec3> pts, float part, float half, float uvy) {
    const uint32_t b0 = uint32_t(v.size());
    const glm::vec3* p = pts.begin();
    glm::vec3 nn = glm::cross(p[1] - p[0], p[2] - p[0]);
    nn = glm::dot(nn, nn) > 1e-14f ? glm::normalize(nn) : glm::vec3(0, 0, 1);
    for (const glm::vec3& q : pts) v.push_back({ q, nn, { part + glm::clamp(q.x / half, -1.0f, 1.0f) * 0.4f, uvy } });
    for (uint32_t i = 2; i < uint32_t(pts.size()); ++i) ix.insert(ix.end(), { b0, b0 + i - 1, b0 + i });
}
// a fish of length L: `deep` its height as a share of L, `fat` its width as a share of its height
void reef_fish(std::vector<Vertex>& v, std::vector<uint32_t>& ix, float L, float deep, float fat, float part, float num, int level) {
    const float H = 0.5f * deep * L, h2 = 0.5f * L;
    const ReefRing full[9] = {
        {  0.50f * L, 0.05f * H, 0.07f * H, 0.05f * H * fat * 2 }, {  0.44f * L, 0.36f * H, 0.34f * H, 0.40f * H * fat }, { 0.33f * L, 0.72f * H, 0.68f * H, 0.80f * H * fat },
        {  0.18f * L, 0.97f * H, 0.95f * H, 1.00f * H * fat },     {  0.02f * L, 1.00f * H, 1.00f * H, 0.95f * H * fat }, { -0.14f * L, 0.80f * H, 0.78f * H, 0.70f * H * fat },
        { -0.27f * L, 0.46f * H, 0.44f * H, 0.38f * H * fat },     { -0.36f * L, 0.22f * H, 0.22f * H, 0.16f * H * fat }, { -0.40f * L, 0.19f * H, 0.19f * H, 0.06f * H * fat } };
    const ReefRing few[5] = { full[0], full[2], full[4], full[6], full[8] };
    if (level == 0) reef_body(v, ix, full, 9, 8, part, h2, num);
    else            reef_body(v, ix, few, 5, level == 1 ? 6 : 4, part, h2, num);
    // the tail, forked; the back fin, the belly fin; near by the breast fins too
    const float tw = 0.13f + 0.12f * deep;
    reef_fin(v, ix, { { -0.38f * L, 0.0f, 0.0f }, { -0.60f * L, tw * L, 0.0f }, { -0.53f * L, 0.0f, 0.0f }, { -0.60f * L, -tw * L, 0.0f } }, part, h2, num);
    if (level < 2) {
        reef_fin(v, ix, { { 0.16f * L, 0.95f * H, 0.0f }, { 0.04f * L, 1.42f * H, 0.0f }, { -0.20f * L, 1.05f * H, 0.0f }, { -0.27f * L, 0.45f * H, 0.0f } }, part, h2, num);
        reef_fin(v, ix, { { -0.04f * L, -0.95f * H, 0.0f }, { -0.14f * L, -1.35f * H, 0.0f }, { -0.27f * L, -0.45f * H, 0.0f } }, part, h2, num);
    }
    if (level == 0)
        for (float sd : { -1.0f, 1.0f })
            reef_fin(v, ix, { { 0.22f * L, -0.15f * H, sd * 0.95f * H * fat }, { 0.08f * L, -0.05f * H, sd * (H * fat + 0.07f * L) }, { 0.07f * L, -0.42f * H, sd * (H * fat + 0.05f * L) } }, part, h2, num);
}

void build_reef_life(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int kind, int level) {
    uint32_t seed = 0x2EEFu + uint32_t(kind) * 1301u;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xFFFFu) / 65535.0f; };
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float part = 61.0f + float(kind);
    if (kind == 0) {
        // GIANT KELP: two stipes from one holdfast to 6 m, a long blade with its bladder every ~22 cm, the top a loose fan
        const float H = 6.0f;
        const float step = level == 0 ? 0.20f : (level == 1 ? 0.30f : 0.62f);
        const int segs = level == 0 ? 5 : (level == 1 ? 3 : 2);
        const float wk = level == 0 ? 1.0f : (level == 1 ? 1.35f : 2.3f);
        for (int s = 0; s < 2; ++s) {
            const float sa = 3.14159f * float(s) + 0.6f, hs = H * (s == 0 ? 1.0f : 0.83f);
            const glm::vec3 out0(std::cos(sa), 0.0f, std::sin(sa));
            const float curl = 0.25f + 0.2f * rnd(), ph = rnd() * 6.0f;
            auto stem = [&](float y) {
                const float t = y / hs;
                return glm::vec3(0.0f, y, 0.0f) + out0 * (0.05f + 0.30f * t) + glm::vec3(std::sin(y * 1.1f + ph), 0.0f, std::cos(y * 0.9f + ph)) * (curl * 0.35f * t);
            };
            const int SS = level == 0 ? 14 : (level == 1 ? 8 : 4);
            std::vector<glm::vec3> c; std::vector<float> r;
            for (int i = 0; i <= SS; ++i) { c.push_back(stem(hs * float(i) / float(SS))); r.push_back((0.014f - 0.006f * float(i) / float(SS)) * wk); }
            c[0].y = -0.05f;
            reef_tube(v, ix, c.data(), r.data(), SS + 1, level == 0 ? 7 : 3, part, 0.0f, 0.18f);
            int bi = 0;
            for (float y = 0.5f; y < hs; y += step * (0.8f + 0.4f * rnd()), ++bi) {
                const float ba = sa + 2.39996f * float(bi) + (rnd() - 0.5f) * 0.7f;
                const glm::vec3 out(std::cos(ba), 0.0f, std::sin(ba));
                const glm::vec3 base = stem(y);
                const float top = glm::smoothstep(0.75f, 1.0f, y / hs);
                const float len = (0.42f + 0.28f * rnd()) * (0.75f + 0.5f * top), w0 = (0.060f + 0.030f * rnd()) * wk;
                const float tilt = glm::mix(0.9f, 0.45f, top) + 0.4f * rnd(), droop = 0.7f + 0.8f * rnd();
                const float t0 = rnd() * 6.28f, twist = (0.4f + 0.8f * rnd()) * 6.28f * (rnd() < 0.5f ? -1.0f : 1.0f), rph = rnd() * 6.0f;
                if (level == 0) {
                    glm::vec3 bc[7]; float br[7];      // (a pear of air: thin neck, round belly)
                    static const float fr[7] = { 0.0035f, 0.0065f, 0.0120f, 0.0150f, 0.0140f, 0.0085f, 0.0025f };
                    for (int i = 0; i < 7; ++i) { const float q = float(i) / 6.0f; bc[i] = base + out * (0.010f + 0.065f * q) + up * (0.045f * q * q); br[i] = fr[i]; }
                    reef_tube(v, ix, bc, br, 7, 8, part, 0.19f, 0.19f);
                }
                glm::vec3 p = base + out * 0.07f + up * 0.04f;
                const uint32_t b0 = uint32_t(v.size());
                for (int i = 0; i <= segs; ++i) {
                    const float t = float(i) / float(segs), ang = tilt + droop * t;
                    const glm::vec3 dir = glm::normalize(up * std::cos(ang) + out * std::sin(ang));
                    const glm::vec3 hs2 = glm::normalize(glm::cross(dir, out) + glm::vec3(1e-4f));
                    const float tw = t0 + twist * t;
                    const glm::vec3 sd = glm::normalize(hs2 * std::cos(tw) + glm::cross(dir, hs2) * std::sin(tw)), n = glm::normalize(glm::cross(sd, dir));
                    const float w = w0 * (0.35f + 0.65f * std::sin(3.14159f * std::min(1.0f, t * 1.1f + 0.12f))) * (i == segs ? 0.3f : 1.0f);
                    const float rf = level == 0 ? 0.010f * std::sin(t * 25.0f + rph) : 0.0f, tv = 0.2f + 0.8f * t;
                    v.push_back({ p - sd * (0.5f * w) + n * rf, n, { part - 0.4f, tv } });
                    v.push_back({ p + sd * (0.5f * w) - n * rf, n, { part + 0.4f, tv } });
                    p += dir * (len / float(segs));
                }
                for (int i = 0; i < segs; ++i) { const uint32_t a = b0 + uint32_t(2 * i); ix.insert(ix.end(), { a, a + 1, a + 2, a + 1, a + 3, a + 2 }); }
            }
        }
        return;
    }
    if (kind == 1) {
        // SEA FAN: a flat tree of branches in the y-z plane, forking five times; thin ribbons that keep their width far off
        const int gens = level == 0 ? 6 : (level == 1 ? 5 : 4);
        const float wk = level == 0 ? 1.0f : (level == 1 ? 1.5f : 2.4f);
        struct B { glm::vec3 p; float a, len, w; int g; };
        std::vector<B> st{ { glm::vec3(0.0f, -0.03f, 0.0f), 0.0f, 0.17f, 0.022f, 0 } };
        while (!st.empty()) {
            const B b = st.back(); st.pop_back();
            const glm::vec3 d(0.05f * std::sin(b.a * 3.0f + float(b.g)), std::cos(b.a), std::sin(b.a)), e = b.p + d * b.len;
            const glm::vec3 c[2] = { b.p, e };
            const float r[2] = { 0.5f * b.w * wk, 0.40f * b.w * wk };
            reef_tube(v, ix, c, r, 2, b.g < 2 && level == 0 ? 5 : 3, part, glm::clamp(b.p.y / 0.8f, 0.0f, 1.0f), glm::clamp(e.y / 0.8f, 0.0f, 1.0f));
            if (b.g + 1 >= gens) continue;
            const int nb = b.g == 0 ? 4 : (rnd() < 0.45f ? 3 : 2);
            for (int k = 0; k < nb; ++k) {
                const float sp = (float(k) - 0.5f * float(nb - 1)) * (b.g == 0 ? 0.42f : 0.40f) + (rnd() - 0.5f) * 0.15f;
                st.push_back({ e, glm::clamp(b.a + sp, -1.7f, 1.7f), b.len * (0.74f + 0.16f * rnd()), b.w * 0.66f, b.g + 1 });
            }
        }
        return;
    }
    if (kind == 2) {
        // SOFT CORAL: a bunch of thick, rounded fingers that fork once
        const int nf = level == 2 ? 6 : 11, sides = level == 0 ? 7 : (level == 1 ? 5 : 4);
        for (int i = 0; i < nf; ++i) {
            const float a = 2.39996f * float(i), q = std::sqrt((float(i) + 0.5f) / float(nf));
            const glm::vec3 o(std::cos(a), 0.0f, std::sin(a)), base = o * (0.09f * q);
            const float len = 0.34f * (1.05f - 0.45f * q) * (0.8f + 0.4f * rnd()), r0 = 0.024f + 0.010f * rnd();
            const glm::vec3 d = glm::normalize(up + o * (0.75f * q) + glm::vec3(rnd() - 0.5f, 0.0f, rnd() - 0.5f) * 0.3f);
            const glm::vec3 c[5] = { base - up * 0.03f, base + d * (len * 0.35f), base + d * (len * 0.7f) + up * 0.01f, base + d * (len * 0.93f) + up * 0.02f, base + d * len + up * 0.022f };
            const float r[5] = { r0 * 0.9f, r0, r0 * 1.05f, r0 * 0.75f, r0 * 0.12f };
            reef_tube(v, ix, c, r, 5, sides, part, 0.0f, 1.0f);
            if (level < 2 && (i & 1)) {
                const glm::vec3 d2 = glm::normalize(d + glm::vec3(-o.z, 0.2f, o.x) * 0.9f);
                const glm::vec3 f[4] = { c[1], c[1] + d2 * (len * 0.25f), c[1] + d2 * (len * 0.42f), c[1] + d2 * (len * 0.48f) };
                const float g[4] = { r0 * 0.7f, r0 * 0.75f, r0 * 0.55f, r0 * 0.1f };
                reef_tube(v, ix, f, g, 4, sides, part, 0.35f, 0.9f);
            }
        }
        return;
    }
    if (kind == 3) {
        // ANEMONE: a short column and three rings of tentacles
        const glm::vec3 c[4] = { { 0, -0.03f, 0 }, { 0, 0.03f, 0 }, { 0, 0.075f, 0 }, { 0, 0.082f, 0 } };
        const float r[4] = { 0.075f, 0.055f, 0.075f, 0.004f };
        reef_tube(v, ix, c, r, 4, level == 0 ? 12 : 7, part, 0.0f, 0.2f);
        const int nt = level == 0 ? 54 : (level == 1 ? 30 : 14);
        const float wk = level == 0 ? 1.0f : (level == 1 ? 1.4f : 2.2f);
        for (int i = 0; i < nt; ++i) {
            const float q = std::sqrt((float(i) + 0.5f) / float(nt)), a = 2.39996f * float(i);
            const glm::vec3 o(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 b = o * (0.070f * q) + up * 0.075f;
            const float len = 0.13f + 0.05f * rnd(), lean = 0.25f + 1.05f * q;
            const glm::vec3 d1 = glm::normalize(up + o * lean * 0.7f), d2 = glm::normalize(up * (1.1f - q) + o * lean);
            const glm::vec3 p[4] = { b, b + d1 * (len * 0.4f), b + d1 * (len * 0.4f) + d2 * (len * 0.35f), b + d1 * (len * 0.4f) + d2 * (len * 0.62f) + up * 0.008f };
            const float w[4] = { 0.0055f * wk, 0.0050f * wk, 0.0042f * wk, 0.0052f * wk };
            reef_tube(v, ix, p, w, level == 2 ? 2 : 4, level == 0 ? 4 : 3, part, 0.2f, 1.0f);
        }
        return;
    }
    if (kind == 4) {
        // TUBE SPONGES: five to seven open pipes of different heights
        const int n = level == 2 ? 4 : 6, sides = level == 0 ? 11 : (level == 1 ? 7 : 5);
        for (int i = 0; i < n; ++i) {
            const float a = 2.39996f * float(i) + 0.4f, q = i == 0 ? 0.0f : 0.09f + 0.05f * rnd();
            const glm::vec3 o(std::cos(a), 0.0f, std::sin(a)), b = o * q;
            const float len = (i == 0 ? 0.50f : 0.20f + 0.26f * rnd()), r0 = 0.035f + 0.018f * rnd();
            const glm::vec3 d = glm::normalize(up + o * (0.10f + 0.25f * rnd()));
            const glm::vec3 c[7] = { b - up * 0.03f, b + d * (len * 0.3f), b + d * (len * 0.7f), b + d * (len * 0.96f), b + d * len, b + d * (len * 0.95f), b + d * (len * 0.55f) };
            const float r[7] = { r0 * 0.65f, r0 * 0.85f, r0 * 1.02f, r0 * 1.10f, r0 * 0.98f, r0 * 0.76f, r0 * 0.5f };
            const uint32_t b0 = uint32_t(v.size());
            reef_tube(v, ix, c, r, 7, sides, part, 0.0f, 1.0f);
            for (uint32_t k = b0 + uint32_t(5 * sides); k < uint32_t(v.size()); ++k) v[k].normal = -v[k].normal;
        }
        return;
    }
    if (kind == 5) {
        // CORAL HEAD: a lumpy dome with an overhanging rim
        const int U = level == 0 ? 28 : (level == 1 ? 16 : 9), W = level == 0 ? 12 : (level == 1 ? 7 : 4);
        const uint32_t b0 = uint32_t(v.size());
        auto at = [&](float th, float ph) {
            const float lump = 0.07f * std::sin(3.0f * ph + 1.0f) * std::sin(2.0f * th) + 0.045f * std::sin(5.0f * ph + 4.0f * th) + 0.03f * std::sin(9.0f * ph - 6.0f * th + 2.0f);
            const float R = 0.52f * (1.0f + lump) * (th > 1.5f ? glm::mix(1.0f, 0.72f, (th - 1.5f) / 0.55f) : 1.0f);
            return glm::vec3(R * std::sin(th) * std::cos(ph), 0.10f + 0.40f * (1.0f + lump) * std::cos(th), R * std::sin(th) * std::sin(ph));
        };
        for (int j = 0; j <= W; ++j)
            for (int i = 0; i <= U; ++i) {
                const float th = 0.02f + 2.03f * float(j) / float(W), ph = 6.2831853f * float(i) / float(U);
                const glm::vec3 p = at(th, ph), a = at(th + 0.02f, ph) - p, b = at(th, ph + 0.02f) - p;
                glm::vec3 n = glm::normalize(glm::cross(b, a) + glm::vec3(0, 1e-7f, 0));
                if (glm::dot(n, p - glm::vec3(0, 0.05f, 0)) < 0.0f) n = -n;
                v.push_back({ p, n, { part + 0.4f * std::cos(ph), glm::clamp(p.y / 0.5f, 0.0f, 1.0f) } });
            }
        for (int j = 0; j < W; ++j)
            for (int i = 0; i < U; ++i) {
                const uint32_t p = b0 + uint32_t(j * (U + 1) + i), s = uint32_t(U + 1);
                ix.insert(ix.end(), { p, p + 1, p + s, p + 1, p + s + 1, p + s });
            }
        return;
    }
    if (kind == 6) {
        // STARFISH: five rounded arms
        const int P = level == 0 ? 40 : (level == 1 ? 20 : 10);
        const uint32_t b0 = uint32_t(v.size());
        v.push_back({ glm::vec3(0.0f, 0.034f, 0.0f), up, { part, 0.0f } });
        for (int ring = 1; ring <= 2; ++ring)
            for (int i = 0; i < P; ++i) {
                const float a = 6.2831853f * float(i) / float(P), arm = 0.5f + 0.5f * std::cos(5.0f * a);
                const float R = 0.040f + 0.115f * std::pow(arm, 1.6f), k = ring == 1 ? 0.62f : 1.0f;
                const glm::vec3 o(std::cos(a), 0.0f, std::sin(a));
                const float y = ring == 1 ? 0.028f - 0.010f * arm : -0.004f;
                v.push_back({ o * (R * k) + up * y, glm::normalize(up * (ring == 1 ? 1.0f : 0.35f) + o * 0.5f), { part + 0.4f * std::cos(a), R * k / 0.155f } });
            }
        for (int i = 0; i < P; ++i) {
            const uint32_t a = b0 + 1 + uint32_t(i), b = b0 + 1 + uint32_t((i + 1) % P), s = uint32_t(P);
            ix.insert(ix.end(), { b0, b, a, a, b, a + s, b, b + s, a + s });
        }
        return;
    }
    if (kind == 7) {
        // SEA URCHIN: a ball of spines
        const int U = level == 0 ? 10 : 6, W = level == 0 ? 5 : 3;
        const uint32_t b0 = uint32_t(v.size());
        for (int j = 0; j <= W; ++j)
            for (int i = 0; i < U; ++i) {
                const float th = 0.05f + 2.2f * float(j) / float(W), ph = 6.2831853f * float(i) / float(U);
                const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
                v.push_back({ glm::vec3(n.x * 0.045f, 0.030f + n.y * 0.035f, n.z * 0.045f), n, { part, 0.0f } });
            }
        for (int j = 0; j < W; ++j)
            for (int i = 0; i < U; ++i) {
                const uint32_t p = b0 + uint32_t(j * U + i), q = b0 + uint32_t(j * U + (i + 1) % U), s = uint32_t(U);
                ix.insert(ix.end(), { p, q, p + s, q, q + s, p + s });
            }
        const int ns = level == 0 ? 110 : (level == 1 ? 50 : 20);
        const float wk = level == 0 ? 1.0f : (level == 1 ? 1.6f : 2.8f);
        for (int i = 0; i < ns; ++i) {
            const float y = 1.0f - 1.25f * (float(i) + 0.5f) / float(ns), rr = std::sqrt(std::max(0.0f, 1.0f - y * y)), a = 2.39996f * float(i);
            const glm::vec3 d(rr * std::cos(a), y, rr * std::sin(a)), b(d.x * 0.043f, 0.030f + d.y * 0.033f, d.z * 0.043f);
            const glm::vec3 c[2] = { b, b + glm::normalize(d + glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * 0.35f) * (0.055f + 0.035f * rnd()) };
            const float r[2] = { 0.0022f * wk, 0.0006f * wk };
            reef_tube(v, ix, c, r, 2, 3, part, 0.0f, 1.0f);
        }
        return;
    }
    if (kind == 8) {      // A SCHOOL of slim silver fish, 11 - 16 cm
        const int nf = level == 0 ? 60 : (level == 1 ? 60 : 36);
        for (int i = 0; i < nf; ++i) reef_fish(v, ix, (0.11f + 0.05f * rnd()) * (level == 2 ? 1.3f : 1.0f), 0.21f, 0.55f, part, float(i), std::max(level, 1));
        return;
    }
    if (kind == 9) {      // A GROUP of deep-bodied fish with bands, 14 - 24 cm
        const int nf = 9;
        for (int i = 0; i < nf; ++i) reef_fish(v, ix, 0.14f + 0.10f * rnd(), 0.58f, 0.30f, part, float(i), level);
        return;
    }
    if (kind == 10) { reef_fish(v, ix, 0.75f, 0.30f, 0.62f, part, 0.0f, level); return; }      // ONE LARGE FISH
    if (kind == 11) {
        // JELLYFISH: the bell (outside and inside), four frilled arms, a ring of fine tentacles
        const int U = level == 0 ? 24 : (level == 1 ? 14 : 8), W = level == 0 ? 9 : (level == 1 ? 6 : 4);
        const uint32_t b0 = uint32_t(v.size());
        for (int j = 0; j <= W; ++j)
            for (int i = 0; i <= U; ++i) {
                const float t = float(j) / float(W), th = 1.75f * t, ph = 6.2831853f * float(i) / float(U);
                const float sc = 1.0f + 0.03f * t * std::cos(8.0f * ph);
                const glm::vec3 p(0.16f * std::sin(th) * std::cos(ph) * sc, 0.13f * std::cos(th), 0.16f * std::sin(th) * std::sin(ph) * sc);
                v.push_back({ p, glm::normalize(glm::vec3(p.x, p.y * 1.3f + 1e-4f, p.z)), { part + 0.4f * std::cos(ph), 0.45f * t } });
            }
        for (int j = 0; j < W; ++j)
            for (int i = 0; i < U; ++i) {
                const uint32_t p = b0 + uint32_t(j * (U + 1) + i), s = uint32_t(U + 1);
                ix.insert(ix.end(), { p, p + 1, p + s, p + 1, p + s + 1, p + s });
            }
        for (int k = 0; k < 4; ++k) {
            const float a = 1.5707963f * float(k) + 0.4f;
            const glm::vec3 o(std::cos(a), 0.0f, std::sin(a));
            sea_ribbon(v, ix, o * 0.025f + up * 0.02f, -up + o * 0.10f, glm::vec3(-o.z, 0.0f, o.x), 0.42f, 0.055f, 0.012f, level == 0 ? 14 : (level == 1 ? 7 : 3), part, 0.5f, 0.95f, level == 0 ? 0.020f : 0.0f, float(k));
        }
        const int nt = level == 0 ? 20 : (level == 1 ? 12 : 5);
        for (int k = 0; k < nt; ++k) {
            const float a = 6.2831853f * float(k) / float(nt);
            const glm::vec3 o(std::cos(a), 0.0f, std::sin(a));
            const float w = level == 0 ? 0.0035f : (level == 1 ? 0.006f : 0.012f);
            sea_ribbon(v, ix, o * 0.155f - up * 0.02f, -up - o * 0.05f, glm::vec3(-o.z, 0.0f, o.x), 0.45f + 0.25f * rnd(), w, w * 0.5f, level == 0 ? 8 : 4, part, 0.5f, 1.0f, 0.0f, 0.0f);
        }
        return;
    }
    if (kind == 13) {      // A DIVER'S BREATH: a puff of bubbles, each a unit ball at the origin (uv.y its number)
        const int nb = level == 2 ? 14 : 30, U = level == 0 ? 10 : 6, W = level == 0 ? 6 : 4;
        for (int b = 0; b < nb; ++b) {
            const uint32_t b0 = uint32_t(v.size());
            for (int j = 0; j <= W; ++j)
                for (int i = 0; i < U; ++i) {
                    const float th = 0.02f + 3.10f * float(j) / float(W), ph = 6.2831853f * float(i) / float(U);
                    const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
                    v.push_back({ n, n, { part, float(b) } });
                }
            for (int j = 0; j < W; ++j)
                for (int i = 0; i < U; ++i) {
                    const uint32_t p = b0 + uint32_t(j * U + i), q = b0 + uint32_t(j * U + (i + 1) % U), s = uint32_t(U);
                    ix.insert(ix.end(), { p, q, p + s, q, q + s, p + s });
                }
        }
        return;
    }
    if (kind == 12) {
        // EAGLE RAY: a lozenge of a body 1.7 m across, a blunt head, a whip of a tail
        const int S = level == 0 ? 14 : (level == 1 ? 8 : 5), C = level == 0 ? 10 : (level == 1 ? 6 : 4);
        for (int side = 0; side < 2; ++side) {      // (0 the back, 1 the belly)
            const uint32_t b0 = uint32_t(v.size());
            const float sg = side == 0 ? 1.0f : -1.0f;
            for (int j = -S; j <= S; ++j)
                for (int i = 0; i <= C; ++i) {
                    const float s = float(j) / float(S), as = std::abs(s), u = float(i) / float(C);
                    const float head = 0.20f * std::exp(-as * as * 130.0f);
                    const float lead = glm::mix(0.36f, -0.20f, std::pow(as, 1.35f)) + head, trail = glm::mix(-0.34f, -0.27f, as) + 0.10f * std::sin(3.14159f * as);
                    const float th = (0.085f * std::exp(-as * as * 14.0f) + 0.030f * (1.0f - as)) * std::sin(3.14159f * std::pow(u, 0.7f));
                    const glm::vec3 p(glm::mix(lead, trail, u), sg * th * (side == 0 ? 1.0f : 0.7f), 0.85f * s);
                    v.push_back({ p, glm::normalize(glm::vec3(0.5f * (0.5f - u) * th * 8.0f, sg, 0.8f * s * std::exp(-as * 4.0f))), { part + 0.4f * glm::clamp(p.x / 0.6f, -1.0f, 1.0f), as } });
                }
            for (int j = 0; j < 2 * S; ++j)
                for (int i = 0; i < C; ++i) {
                    const uint32_t p = b0 + uint32_t(j * (C + 1) + i), s = uint32_t(C + 1);
                    ix.insert(ix.end(), { p, p + 1, p + s, p + 1, p + s + 1, p + s });
                }
        }
        const glm::vec3 c[4] = { { -0.30f, 0.0f, 0.0f }, { -0.7f, 0.0f, 0.0f }, { -1.1f, 0.0f, 0.0f }, { -1.6f, 0.0f, 0.0f } };
        const float r[4] = { 0.020f, 0.012f, 0.008f, 0.003f };
        const uint32_t t0 = uint32_t(v.size());
        reef_tube(v, ix, c, r, 4, level == 0 ? 5 : 3, part, 0.0f, 0.0f);
        for (uint32_t k = t0; k < uint32_t(v.size()); ++k) v[k].uv.x = part - 0.4f;
        return;
    }
}
