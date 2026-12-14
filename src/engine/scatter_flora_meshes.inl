// THE WILD FLORA's own plants (2026-12-13; species 45..48 - engine/flora_community.h, shaders/flora_community.glsl).
// Made in code like the castle's flowers (scatter_plant_meshes.inl: the same parts - 0 stem, 3 leaf blade, 4 petal,
// 2 flower centre - so scatter.vert / .frag sway and colour them as they do the others: the petals take the
// instance's colour). Light: a few hundred triangles each; the far levels are made by the simplifier (scatter.cpp).
// Included by scatter.cpp after scatter_plant_meshes.inl (inside its unnamed namespace's reach).
namespace {

// A small blossom: three crossed petal quads round c, facing `up` (6 triangles) - part 4, petal coordinates.
void flora_blossom(std::vector<Vertex>& v, std::vector<uint32_t>& ix, glm::vec3 c, glm::vec3 up, float r, float sway, float turn) {
    glm::vec3 t1 = glm::normalize(glm::cross(up, std::abs(up.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)));
    glm::vec3 t2 = glm::cross(up, t1);
    const float sk = std::floor(glm::clamp(sway, 0.0f, 0.99f) * 32.0f) / 32.0f;
    for (int p = 0; p < 3; ++p) {
        const float a = turn + 2.0943951f * float(p);
        const glm::vec3 d = t1 * std::cos(a) + t2 * std::sin(a), s = t1 * std::cos(a + 1.5708f) + t2 * std::sin(a + 1.5708f);
        const glm::vec3 n = glm::normalize(up + d * 0.15f);
        const uint32_t k = uint32_t(v.size());
        v.push_back({ c - d * r - s * (0.45f * r) + up * (0.2f * r), n, { 3.6f, sk } });
        v.push_back({ c - d * r + s * (0.45f * r) + up * (0.2f * r), n, { 4.4f, sk } });
        v.push_back({ c + d * r + s * (0.45f * r) + up * (0.2f * r), n, { 4.4f, sk + 0.98f / 32.0f } });
        v.push_back({ c + d * r - s * (0.45f * r) + up * (0.2f * r), n, { 3.6f, sk + 0.98f / 32.0f } });
        ix.insert(ix.end(), { k, k + 1, k + 2, k, k + 2, k + 3 });
    }
}

// 45 SEA THRIFT: a dense cushion of grass-like leaves, a dozen bare stalks with round pink heads (pompoms).
void build_thrift(std::vector<Vertex>& v, std::vector<uint32_t>& ix) {
    lsys::Rng r{ 45u };
    for (int k = 0; k < 22; ++k) {
        const float a = 6.2831853f * (float(k) + r.range(-0.3f, 0.3f)) / 22.0f;
        const glm::vec3 d = glm::normalize(glm::vec3(std::cos(a), r.range(0.55f, 1.1f), std::sin(a)));
        plant_leaf(v, ix, glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.02f, d, r.range(0.09f, 0.13f), 0.006f, 0.02f, 0.0f, 3, 1);
    }
    for (int k = 0; k < 11; ++k) {
        const float a = r.range(0.0f, 6.2831853f), rr = r.range(0.0f, 0.07f);
        const glm::vec3 b(std::cos(a) * rr, 0.03f, std::sin(a) * rr);
        const glm::vec3 top = b + glm::vec3(std::cos(a) * 0.04f, r.range(0.16f, 0.25f), std::sin(a) * 0.04f);
        plant_tube(v, ix, { b, (b + top) * 0.5f, top }, 0.0022f, 0.0016f, 3, 0.1f, 1.0f);
        plant_head(v, ix, top, glm::normalize(top - b), 10, 0.020f, 2.6f, 0.65f, float(k) * 1.7f, 1.0f, 1);
    }
}

// 46 GORSE (round 2: a shrub, not stalks): a dense rounded dome ~0.75 m high, 1.1 m across - a few woody stems inside, the
// surface closed by short spiny sprays (dark needles) studded with small yellow flowers; flattened a little on one side
// (the wind) by the instance's turn.
void build_gorse(std::vector<Vertex>& v, std::vector<uint32_t>& ix) {
    lsys::Rng r{ 46u };
    for (int k = 0; k < 5; ++k) {
        const float a = 6.2831853f * float(k) / 5.0f;
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        plant_tube(v, ix, { glm::vec3(0.0f), out * 0.15f + glm::vec3(0, 0.3f, 0), out * 0.3f + glm::vec3(0, 0.5f, 0) }, 0.02f, 0.008f, 4, 0.0f, 0.6f);
    }
    for (int k = 0; k < 90; ++k) {
        // a point on the dome's surface (more of them up top), the spray pointing out of it
        const float a = 6.2831853f * r.u(), e = std::asin(std::sqrt(r.u()));
        glm::vec3 n(std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e));
        glm::vec3 p(n.x * 0.55f, 0.05f + n.y * 0.68f, n.z * 0.55f);
        if (n.x > 0.3f) p.x *= 0.8f;                                  // (the leeward side lower)
        const float sw = glm::clamp(p.y / 0.73f, 0.0f, 1.0f);
        const glm::vec3 d = glm::normalize(n + glm::vec3(r.range(-0.3f, 0.3f), 0.2f, r.range(-0.3f, 0.3f)));
        plant_leaf(v, ix, p - d * 0.06f, d, r.range(0.10f, 0.15f), 0.022f, 0.0f, sw, 2, 1);
        if (r.u() < 0.75f) flora_blossom(v, ix, p + d * 0.02f, d, 0.022f, sw, r.range(0.0f, 3.0f));
    }
}

// 47 CUSHION: a low dome of tiny leaves studded with small flowers - moss campion on the high ground, bilberry's
// berries (dark blue tint) on the heath.
void build_cushion(std::vector<Vertex>& v, std::vector<uint32_t>& ix) {
    lsys::Rng r{ 47u };
    for (int k = 0; k < 26; ++k) {
        const float a = 6.2831853f * r.u(), rr = 0.03f + 0.10f * std::sqrt(r.u());
        const glm::vec3 b(std::cos(a) * rr * 0.5f, 0.0f, std::sin(a) * rr * 0.5f);
        const glm::vec3 d = glm::normalize(glm::vec3(std::cos(a) * rr, 0.10f - rr * 0.5f + 0.06f, std::sin(a) * rr));
        plant_leaf(v, ix, b, d, r.range(0.07f, 0.11f), 0.016f, 0.03f, 0.2f, 2, 1);
    }
    for (int k = 0; k < 16; ++k) {
        const float a = 6.2831853f * r.u(), rr = 0.11f * std::sqrt(r.u());
        const float y = 0.10f * (1.0f - (rr / 0.11f) * (rr / 0.11f)) + 0.02f;
        const glm::vec3 c(std::cos(a) * rr, y, std::sin(a) * rr);
        flora_blossom(v, ix, c, glm::normalize(glm::vec3(c.x * 3.0f, 1.0f, c.z * 3.0f)), 0.011f, 0.3f, r.range(0.0f, 3.0f));
    }
}

// 48 BRAMBLE: arching canes up to ~0.85 m that bow back to the ground, leaves in threes along them, white-pink flowers.
void build_bramble(std::vector<Vertex>& v, std::vector<uint32_t>& ix) {
    lsys::Rng r{ 48u };
    for (int k = 0; k < 6; ++k) {
        const float a = 6.2831853f * (float(k) + r.range(-0.35f, 0.35f)) / 6.0f;
        const float reach = r.range(0.7f, 1.15f), hgt = r.range(0.55f, 0.85f);
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        std::vector<glm::vec3> path;
        for (int s = 0; s <= 6; ++s) {
            const float t = float(s) / 6.0f;
            path.push_back(out * (reach * t) + glm::vec3(0.0f, hgt * std::sin(t * 2.6f) + 0.02f, 0.0f));
        }
        plant_tube(v, ix, path, 0.008f, 0.005f, 4, 0.0f, 1.0f);
        for (int j = 1; j <= 5; ++j) {
            const float t = float(j) / 6.0f;
            const glm::vec3 p = path[size_t(j)];
            for (int q = 0; q < 3; ++q) {
                const float b = a + 1.5708f * (q == 0 ? 0.0f : (q == 1 ? 1.0f : -1.0f)) + r.range(-0.3f, 0.3f);
                const glm::vec3 d = glm::normalize(glm::vec3(std::cos(b), 0.25f, std::sin(b)));
                plant_leaf(v, ix, p, d, r.range(0.07f, 0.10f), 0.030f, 0.015f, std::sin(t * 2.6f), 3, 2);
            }
            if (j >= 2 && r.u() < 0.75f) flora_blossom(v, ix, p + glm::vec3(0.0f, 0.04f, 0.0f), glm::vec3(0, 1, 0), 0.020f, std::sin(t * 2.6f), r.range(0.0f, 3.0f));
        }
    }
}

} // namespace
