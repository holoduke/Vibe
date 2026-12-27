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

// 46 ALPINE ROSE (in place of the gorse, whose loose leaves and flowers hung round five bare stems): a low dense evergreen
// bush, ~0.5 m high and 0.9 m across. Woody stems fork into twigs that end on a dome; every twig carries glossy lance
// leaves up its outer half and a whorl at its tip, and two in five end in a cluster of pink bells. Each level (0 near,
// 1, 2 far) is built from the same twigs with fewer, broader leaves, so the bush keeps its outline and nothing comes loose.
void build_alpine_rose(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    constexpr int kStems = 9, kTwigs = 54;
    const int step = lod == 2 ? 2 : 1, leaves = lod == 0 ? 12 : lod == 1 ? 6 : 5;
    const float broad = lod == 0 ? 1.0f : lod == 1 ? 1.45f : 2.1f;
    glm::vec3 fork[kStems];
    for (int k = 0; k < kStems; ++k) {
        lsys::Rng r{ 4600u + uint32_t(k) };
        const float a = 2.3999632f * float(k), rr = 0.20f * std::sqrt((float(k) + 0.3f) / float(kStems));
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        fork[k] = out * rr + glm::vec3(0.0f, r.range(0.15f, 0.23f), 0.0f);
        plant_tube(v, ix, { out * 0.02f - glm::vec3(0, 0.03f, 0), out * (rr * 0.7f) + glm::vec3(0, fork[k].y * 0.5f, 0), fork[k] }, 0.007f, 0.004f, lod == 0 ? 5 : 3, 0.0f, 0.15f);
    }
    for (int k = 0; k < kTwigs; k += step) {
        lsys::Rng r{ 4700u + uint32_t(k) };
        // (the tips: a spiral over the dome, from its top to a hand above the ground)
        const float up = 1.0f - 0.86f * (float(k) + 0.5f) / float(kTwigs), a = 2.3999632f * float(k) + r.range(-0.2f, 0.2f);
        const float flat = std::sqrt(1.0f - up * up), bulge = r.range(0.86f, 1.08f);
        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
        const glm::vec3 tip = (out * (0.45f * flat) + glm::vec3(0.0f, 0.06f + 0.42f * up, 0.0f)) * bulge;
        int at = 0;
        for (int q = 1; q < kStems; ++q) if (glm::distance(fork[q], tip) < glm::distance(fork[at], tip)) at = q;
        const glm::vec3 base = fork[at], mid = glm::mix(base, tip, 0.5f) + out * 0.015f - glm::vec3(0, 0.02f, 0);
        const glm::vec3 H = glm::normalize(glm::normalize(tip - mid) + glm::vec3(0.0f, 0.45f, 0.0f));
        const float sw = glm::clamp(tip.y / 0.5f, 0.1f, 0.95f);
        plant_tube(v, ix, { base, mid, tip }, 0.0038f, 0.0022f, 3, 0.15f, sw);
        const glm::vec3 t1 = glm::normalize(glm::cross(H, std::abs(H.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0))), t2 = glm::cross(H, t1);
        const bool blooms = k % 5 == 1 || k % 5 == 3;
        for (int j = 0; j < leaves; ++j) {
            const float f = float(j) / float(leaves - 1), la = 2.3999632f * float(j) + float(k);      // f 0 low on the twig .. 1 at its tip
            const glm::vec3 p = glm::mix(mid, tip, 0.15f + 0.85f * std::sqrt(f));
            const float rise = blooms ? 0.10f : 0.10f + 0.75f * f * f;                                  // (a whorl opens flat under the flowers)
            glm::vec3 d = glm::normalize(t1 * std::cos(la) + t2 * std::sin(la) + H * rise);
            if (std::abs(d.x) + std::abs(d.z) < 0.05f) d = glm::normalize(d + out * 0.1f);
            const float len = r.range(0.062f, 0.088f) * (lod == 2 ? 1.25f : 1.0f);
            plant_leaf(v, ix, p, d, len, len * 0.25f * broad, 0.010f, sw, 2, lod == 2 ? 1 : 2, 0.45f);
        }
        if (!blooms) continue;
        // The cluster: bells on short stalks, turned outward round the twig's end; far off fewer and broader ones.
        const int bells = lod == 0 ? 7 : lod == 1 ? 4 : 2;
        const glm::vec3 heart = tip + H * 0.012f;
        for (int b = 0; b < bells; ++b) {
            const float bu = 1.0f - 0.80f * (float(b) + 0.3f) / float(bells), bf = std::sqrt(1.0f - bu * bu), ba = 2.3999632f * float(b) + float(k);
            const glm::vec3 d = glm::normalize((t1 * std::cos(ba) + t2 * std::sin(ba)) * bf + H * bu);
            const glm::vec3 throat = heart + d * 0.020f;
            if (lod == 0) plant_tube(v, ix, { tip, throat }, 0.0012f, 0.0012f, 3, sw, sw);
            const float size = (lod == 0 ? 1.0f : lod == 1 ? 1.25f : 1.6f) * r.range(0.9f, 1.1f);
            const glm::vec3 s1 = glm::normalize(glm::cross(d, std::abs(d.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0))), s2 = glm::cross(d, s1);
            const float sk = std::floor(sw * 32.0f) / 32.0f, pk = 0.98f / 32.0f;
            const int petals = lod == 0 ? 5 : 3;
            for (int p = 0; p < petals; ++p) {
                const float pa = 6.2831853f * float(p) / float(petals), half = 3.14159f / float(petals);
                auto rim = [&](float ang, float rad, float h) { return throat + (s1 * std::cos(ang) + s2 * std::sin(ang)) * (rad * size) + d * (h * size); };
                const glm::vec3 n = glm::normalize(d * 0.7f + s1 * std::cos(pa) + s2 * std::sin(pa));
                const uint32_t i0 = uint32_t(v.size());
                v.push_back({ throat - d * (0.004f * size), n, { 4.0f, sk } });                       // the throat
                v.push_back({ rim(pa - half, 0.0085f, 0.014f), n, { 3.6f, sk + 0.6f * pk } });         // the bell's side, shared with the next petal's
                v.push_back({ rim(pa + half, 0.0085f, 0.014f), n, { 4.4f, sk + 0.6f * pk } });
                v.push_back({ rim(pa - 0.55f * half, 0.0165f, 0.021f), n, { 3.75f, sk + 0.92f * pk } });   // the lobe, bent open
                v.push_back({ rim(pa + 0.55f * half, 0.0165f, 0.021f), n, { 4.25f, sk + 0.92f * pk } });
                v.push_back({ rim(pa, 0.0200f, 0.019f), n, { 4.0f, sk + pk } });
                ix.insert(ix.end(), { i0, i0 + 1, i0 + 2, i0 + 1, i0 + 3, i0 + 4, i0 + 1, i0 + 4, i0 + 2, i0 + 3, i0 + 5, i0 + 4 });
            }
        }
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
                photo_leaf(v, ix, cards::k_herb_leaf_a + (q & 1), p, d, r.range(0.095f, 0.135f), 0.35f, 0.0f, 2, 0.20f);
            }
            if (j >= 2 && r.u() < 0.75f) flora_blossom(v, ix, p + glm::vec3(0.0f, 0.04f, 0.0f), glm::vec3(0, 1, 0), 0.020f, std::sin(t * 2.6f), r.range(0.0f, 3.0f));
        }
    }
}

} // namespace
