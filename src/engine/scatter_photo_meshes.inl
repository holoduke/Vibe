// scatter_photo_meshes.inl - THE PHOTOGRAPHED PLANTS (2026-12-27): fern, daisy, buttercup, clover, dock, dandelion, nettle
// built from leaves and flowers cut out of photo scans (engine/plant_cards.h, assets/foliage/plant_cards.png - the right
// half of texture slot 18; tools/foliage/make_plant_cards.py). Included by scatter.cpp after scatter_flora_meshes.inl.
//
// A leaf is a strip bent along its spine and folded along its midrib, as wide at every station as the photographed leaf
// is there: little of the card is empty, so little is drawn for nothing and the shadow has the leaf's shape. Parts 76 (a
// leaf) and 77 (a flower): uv.x = part +- 0.4 = across slot 18's right half, uv.y = the slot's own v (scatter.frag); they
// sway by their height (scatter.vert, clutter_shadow.vert: photo_sway - KEEP IN STEP).
// Each plant has three levels of its own (0 near, 1 from 22 m, 2 from 48 m): fewer, broader leaves on the same outline.
namespace {

float photo_sway(float y) { return glm::clamp(y * 2.2f, 0.0f, 1.0f); }

glm::vec2 photo_uv(const cards::Card& c, float part, float a, float t) {      // a 0..1 across, t 0 foot .. 1 tip
    const float u = c.u0 + (c.u1 - c.u0) * a, w = c.v1 + (c.v0 - c.v1) * t;
    return { part + 0.8f * ((u - 0.5f) * 2.0f - 0.5f), w };
}

// A leaf from `foot` along `dir`, bending down by `droop` of its length; `roll` turns it about its spine (radians);
// `fold` how far its two halves rise from the midrib; `wide` broadens it (the far levels).
void photo_leaf(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int id, glm::vec3 foot, glm::vec3 dir, float len,
                float droop, float roll, int segs, float fold, float wide, float part) {
    const cards::Card& c = cards::kCard[id];
    const glm::vec3 up(0.0f, 1.0f, 0.0f), D = glm::normalize(dir);
    glm::vec3 s0 = glm::cross(D, up);
    s0 = glm::length(s0) > 0.05f ? glm::normalize(s0) : glm::normalize(glm::cross(D, glm::vec3(0.3f, 0.0f, 0.95f)));
    s0 = s0 * std::cos(roll) + glm::cross(D, s0) * std::sin(roll);
    const float W = len * c.aspect * wide;
    auto spine = [&](float t) { return foot + D * (len * t) - up * (droop * len * t * t); };
    const uint32_t k = uint32_t(v.size());
    const int across = fold > 0.0f ? 3 : 2;
    for (int s = 0; s <= segs; ++s) {
        const float t = float(s) / float(segs), reach = 1.0f / float(segs);
        float lo = 1.0f, hi = 0.0f;                              // (the photographed outline here and as far as the next stations)
        for (int q = 0; q < 9; ++q) {
            const float qt = float(q) / 8.0f;
            if (std::abs(qt - t) > std::max(reach * 0.62f, 0.07f)) continue;
            lo = std::min(lo, c.edge[q * 2]); hi = std::max(hi, c.edge[q * 2 + 1]);
        }
        const glm::vec3 p = spine(t), tg = glm::normalize(spine(std::min(t + 0.04f, 1.0f)) - spine(std::max(t - 0.04f, 0.0f)));
        const glm::vec3 sd = glm::normalize(s0 - tg * glm::dot(s0, tg));
        glm::vec3 n = glm::cross(sd, tg);
        if (n.y < 0.0f) n = -n;
        const float L = (lo - 0.5f) * W, R = (hi - 0.5f) * W;
        v.push_back({ p + sd * L + n * (fold * std::abs(L)), glm::normalize(n + sd * fold), photo_uv(c, part, lo, t) });
        if (across == 3) v.push_back({ p, n, photo_uv(c, part, 0.5f, t) });
        v.push_back({ p + sd * R + n * (fold * std::abs(R)), glm::normalize(n - sd * fold), photo_uv(c, part, hi, t) });
    }
    for (int s = 0; s < segs; ++s)
        for (int a = 0; a + 1 < across; ++a) {
            const uint32_t i0 = k + uint32_t(s * across + a), i2 = i0 + uint32_t(across);
            ix.insert(ix.end(), { i0, i0 + 1, i2 + 1, i0, i2 + 1, i2 });
        }
}

// A flower or a trefoil seen from above: a fan round its middle in the plane across `up`; `cup` raises its rim (below 0: a dome).
void photo_disc(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int id, glm::vec3 c0, glm::vec3 up, float radius,
                int sides, float cup, float turn, float part = kPhotoFlower) {
    const cards::Card& c = cards::kCard[id];
    const glm::vec3 t1 = glm::normalize(glm::cross(up, std::abs(up.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0))), t2 = glm::cross(up, t1);
    const uint32_t k = uint32_t(v.size());
    const int step = 12 / sides;
    if (sides > 4) v.push_back({ c0, up, photo_uv(c, part, 0.5f, 0.5f) });
    for (int s = 0; s < sides; ++s) {
        float r = 0.0f;
        for (int q = -step; q <= step; ++q) r = std::max(r, c.edge[(s * step + q + 12) % 12]);
        const float a = 6.2831853f * (float(s) + (sides == 4 ? 0.5f : 0.0f)) / float(sides);
        const float box = 1.0f / std::max(std::abs(std::cos(a)), std::abs(std::sin(a)));            // (never past its own card)
        r = std::min(r / std::cos(3.14159265f / float(sides)), box);
        const glm::vec3 d = t1 * std::cos(a + turn) + t2 * std::sin(a + turn);
        v.push_back({ c0 + d * (r * radius) + up * (cup * r * radius), glm::normalize(up - d * cup), photo_uv(c, part, 0.5f + 0.5f * r * std::cos(a), 0.5f + 0.5f * r * std::sin(a)) });
    }
    if (sides > 4) for (int s = 0; s < sides; ++s) ix.insert(ix.end(), { k, k + 1 + uint32_t(s), k + 1 + uint32_t((s + 1) % sides) });
    else ix.insert(ix.end(), { k, k + 1, k + 2, k, k + 2, k + 3 });
}

// A stalk: round close by, a strip further off, none far away.
void photo_stem(std::vector<Vertex>& v, std::vector<uint32_t>& ix, glm::vec3 a, glm::vec3 b, float r, int lod) {
    if (lod == 0) { const glm::vec3 m = (a + b) * 0.5f + glm::vec3(b.x - a.x, 0.0f, b.z - a.z) * -0.12f; plant_tube(v, ix, { a, m, b }, r, r * 0.8f, 3, photo_sway(a.y), photo_sway(b.y)); }
    else if (lod == 1) {
        const glm::vec3 s = glm::normalize(glm::cross(b - a, glm::vec3(0.6f, 0.1f, 0.8f))) * (r * 1.3f);
        plant_quad(v, ix, a - s, a + s, b + s, b - s, 0.0f, photo_sway(a.y), photo_sway(b.y));
    }
}

glm::vec3 round_dir(float a, float rise) { return glm::normalize(glm::vec3(std::cos(a), rise, std::sin(a))); }

// 0 FERN: a crown of photographed fronds, the inner ones upright, the outer arching to the ground.
void build_photo_fern(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 701u };
    const int n = 13;
    for (int k = 0; k < n; ++k) {
        const float a = 2.3999632f * float(k) + r.range(-0.2f, 0.2f), out = std::sqrt((float(k) + 0.5f) / float(n));
        const float len = r.range(0.50f, 0.66f) * (0.78f + 0.30f * out), rise = 2.1f - 1.55f * out, roll = r.range(-0.35f, 0.35f);
        const int id = cards::k_fern_a + int(r.u() * 2.99f);
        if ((lod == 1 && k % 4 == 3) || (lod == 2 && (k & 1))) continue;
        photo_leaf(v, ix, id, glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.015f, round_dir(a, rise), len, 0.34f + 0.30f * out, roll,
                   lod == 0 ? 6 : lod == 1 ? 4 : 2, lod == 0 ? 0.16f : 0.0f, lod == 2 ? 1.9f : lod == 1 ? 1.45f : 1.3f);
    }
}

// 1 DAISY (ox-eye daisies, mayweed): a low bush of feathery leaves, white flowers with a yellow middle on thin stalks.
void build_photo_daisy(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 702u };
    for (int k = 0; k < 14; ++k) {
        const float a = 2.3999632f * float(k), len = r.range(0.10f, 0.16f), rise = r.range(0.35f, 1.7f), y = 0.10f * r.u() * float(k % 3);
        if ((lod == 1 && k % 3 == 2) || (lod == 2 && k % 3)) continue;
        photo_leaf(v, ix, cards::k_feather_leaf_a + (k & 1), glm::vec3(std::cos(a) * 0.02f, y, std::sin(a) * 0.02f), round_dir(a, rise), len, 0.25f, 0.0f,
                   lod == 0 ? 2 : 1, 0.0f, lod == 2 ? 1.7f : 1.0f);
    }
    for (int k = 0; k < 6; ++k) {
        const float a = 2.3999632f * float(k) + 0.7f, rr = 0.03f + 0.10f * std::sqrt(float(k) / 6.0f), h = r.range(0.20f, 0.33f);
        const glm::vec3 top(std::cos(a) * rr * 1.6f, h, std::sin(a) * rr * 1.6f), face = glm::normalize(glm::vec3(std::cos(a) * 0.35f + r.range(-0.15f, 0.15f), 1.0f, std::sin(a) * 0.35f + 0.18f));
        photo_stem(v, ix, glm::vec3(std::cos(a) * 0.012f, 0.0f, std::sin(a) * 0.012f), top, 0.0016f, lod);
        if (k == 5 && lod < 2) { photo_leaf(v, ix, cards::k_daisy_side, top - glm::vec3(0, 0.006f, 0), face, 0.030f, 0.0f, 0.0f, 1, 0.0f, 1.0f, kPhotoFlower); continue; }
        photo_disc(v, ix, cards::k_daisy_flower, top, face, r.range(0.024f, 0.029f) * (lod == 2 ? 1.15f : 1.0f), lod == 0 ? 6 : 4, lod == 0 ? -0.14f : 0.0f, r.range(0.0f, 6.0f));
    }
}

// 5 BUTTERCUP: glossy round leaves on long stalks, small yellow stars over them.
void build_photo_buttercup(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 705u };
    for (int k = 0; k < 9; ++k) {
        const float a = 2.3999632f * float(k), len = r.range(0.11f, 0.18f);
        if ((lod == 1 && k % 4 == 3) || (lod == 2 && k % 3 == 2)) continue;
        photo_leaf(v, ix, cards::k_round_leaf_a + (k & 1), glm::vec3(0.0f), round_dir(a, r.range(0.45f, 1.5f)), len, r.range(0.25f, 0.5f), r.range(-0.3f, 0.3f),
                   lod == 0 ? 4 : lod == 1 ? 2 : 1, lod == 0 ? 0.14f : 0.0f, lod == 2 ? 1.25f : 1.0f);
    }
    for (int k = 0; k < 7; ++k) {
        const float a = 2.3999632f * float(k) + 0.4f, rr = 0.11f * std::sqrt((float(k) + 0.4f) / 7.0f), h = r.range(0.15f, 0.25f);
        const glm::vec3 top(std::cos(a) * rr, h, std::sin(a) * rr), face = glm::normalize(glm::vec3(std::cos(a) * 0.3f, 1.0f, std::sin(a) * 0.3f + 0.12f));
        photo_stem(v, ix, glm::vec3(std::cos(a) * 0.01f, 0.0f, std::sin(a) * 0.01f), top, 0.0013f, lod);
        photo_disc(v, ix, cards::k_yellow_flower, top, face, r.range(0.0145f, 0.0185f) * (lod == 2 ? 1.2f : 1.0f), lod == 0 ? 6 : 4, lod == 0 ? 0.28f : 0.0f, r.range(0.0f, 6.0f));
    }
}

// 8 CLOVER: a mat of trefoils half a metre across, a few round white heads just over it.
void build_photo_clover(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 708u };
    const int n = 26;
    for (int k = 0; k < n; ++k) {
        const float a = 2.3999632f * float(k), rr = 0.21f * std::sqrt((float(k) + 0.5f) / float(n)) * r.range(0.8f, 1.15f), h = r.range(0.035f, 0.085f) * (1.15f - 1.9f * rr);
        const glm::vec3 c(std::cos(a) * rr, h, std::sin(a) * rr), face = glm::normalize(glm::vec3(r.range(-0.35f, 0.35f), 1.0f, r.range(-0.35f, 0.35f)));
        const float rad = r.range(0.019f, 0.028f), turn = r.range(0.0f, 6.0f);
        const int id = cards::k_trefoil_a + (k & 1);
        if ((lod == 1 && k % 3 == 2) || (lod == 2 && k % 3)) continue;
        if (lod == 0) photo_stem(v, ix, glm::vec3(c.x * 0.75f, -0.01f, c.z * 0.75f), c, 0.0009f, 1);
        photo_disc(v, ix, id, c, face, rad * (lod == 2 ? 1.75f : lod == 1 ? 1.25f : 1.0f), lod == 0 ? 6 : 4, lod == 0 ? 0.22f : 0.0f, turn, kPhotoLeaf);
    }
    for (int k = 0; k < 5; ++k) {
        const float a = 2.3999632f * float(k) + 1.0f, rr = 0.05f + 0.13f * std::sqrt(float(k) / 5.0f), h = r.range(0.075f, 0.115f);
        const glm::vec3 c(std::cos(a) * rr, h, std::sin(a) * rr);
        const float rad = r.range(0.0115f, 0.0145f);
        if (lod == 2 && (k & 1)) continue;
        photo_stem(v, ix, glm::vec3(c.x, 0.0f, c.z), c, 0.0011f, std::max(lod, 1));
        photo_disc(v, ix, cards::k_clover_head, c, glm::normalize(glm::vec3(0.25f, 1.0f, 0.2f)), rad, 4, 0.0f, float(k));      // (a ball: across its middle ..
        if (lod < 2) for (int q = 0; q < 2; ++q) photo_disc(v, ix, cards::k_clover_head, c, glm::vec3(std::cos(1.5708f * float(q) + float(k)), 0.0f, std::sin(1.5708f * float(q) + float(k))), rad, 4, 0.0f, 1.5708f);      // .. and upright)
    }
}

// 9 DOCK: broad, long-stalked leaves, the oldest one lying brown at its foot.
void build_photo_dock(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 709u };
    for (int k = 0; k < 8; ++k) {
        const float a = 2.3999632f * float(k) + r.range(-0.3f, 0.3f), len = r.range(0.17f, 0.26f), rise = k < 3 ? r.range(1.2f, 2.0f) : r.range(0.35f, 0.9f);
        if ((lod == 1 && k == 5) || (lod == 2 && k > 5)) continue;
        photo_leaf(v, ix, k == 7 ? int(cards::k_dock_brown) : int(cards::k_dock_a) + k % 3, glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.012f, round_dir(a, k == 7 ? 0.12f : rise), len,
                   k == 7 ? 0.10f : r.range(0.35f, 0.7f), r.range(-0.4f, 0.4f), lod == 0 ? 5 : lod == 1 ? 3 : 2, lod == 0 ? 0.20f : 0.0f, lod == 2 ? 1.15f : 1.0f);
    }
}

// 10 DANDELION: a flat rosette of toothed leaves, flowers on bare stalks, a closed one among them.
void build_photo_dandelion(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 710u };
    for (int k = 0; k < 13; ++k) {
        const float a = 2.3999632f * float(k) + r.range(-0.2f, 0.2f), len = r.range(0.12f, 0.19f), rise = k < 4 ? r.range(0.7f, 1.3f) : r.range(0.12f, 0.45f);
        if ((lod == 1 && k % 4 == 3) || (lod == 2 && k % 2)) continue;
        photo_leaf(v, ix, cards::k_dandelion_a + k % 3, glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 0.006f, round_dir(a, rise), len, rise > 0.6f ? 0.55f : 0.22f, r.range(-0.35f, 0.35f),
                   lod == 0 ? 4 : 2, lod == 0 ? 0.22f : 0.0f, lod == 2 ? 1.6f : lod == 1 ? 1.2f : 1.0f);
    }
    for (int k = 0; k < 4; ++k) {
        const float a = 2.3999632f * float(k) + 0.9f, h = r.range(0.11f, 0.20f);
        const glm::vec3 top(std::cos(a) * 0.05f, h, std::sin(a) * 0.05f), face = glm::normalize(glm::vec3(std::cos(a) * 0.3f, 1.0f, std::sin(a) * 0.3f + 0.1f));
        photo_stem(v, ix, glm::vec3(0.0f), top, 0.0022f, lod);
        if (k == 3) { if (lod < 2) photo_leaf(v, ix, cards::k_dandelion_bud, top - face * 0.004f, face, 0.030f, 0.0f, 0.0f, 1, 0.0f, 1.0f, kPhotoFlower); continue; }
        photo_disc(v, ix, cards::k_dandelion_flower, top, face, r.range(0.020f, 0.025f) * (lod == 2 ? 1.15f : 1.0f), lod == 0 ? 6 : 4, lod == 0 ? -0.30f : 0.0f, r.range(0.0f, 6.0f));
        if (lod == 0) photo_disc(v, ix, cards::k_dandelion_flower, top + face * 0.0045f, face, 0.0145f, 6, -0.35f, r.range(0.0f, 6.0f));      // (its fuller middle)
    }
}

// 11 NETTLE: a stand of upright stems, toothed leaves in pairs, each pair across the one below, smaller toward the top.
void build_photo_nettle(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 711u };
    const int stems = lod == 2 ? 4 : 6;
    for (int s = 0; s < stems; ++s) {
        const float a = 2.3999632f * float(s), rr = 0.13f * std::sqrt((float(s) + 0.3f) / 6.0f), h = 0.55f * r.range(0.66f, 1.0f);
        const glm::vec3 foot(std::cos(a) * rr, 0.0f, std::sin(a) * rr), top = foot + glm::vec3(std::cos(a) * 0.06f, h, std::sin(a) * 0.06f);
        photo_stem(v, ix, foot, top, 0.0028f, lod);
        const int pairs = lod == 0 ? 8 : lod == 1 ? 6 : 4;
        for (int p = 0; p < pairs; ++p) {
            const float t = 0.14f + 0.84f * float(p) / float(pairs - 1), len = (0.155f - 0.10f * t) * r.range(0.85f, 1.15f) * (lod == 2 ? 1.5f : lod == 1 ? 1.2f : 1.0f);
            for (int q = 0; q < 2; ++q) {
                const float la = a * 1.7f + 1.5708f * float(p) + 3.14159265f * float(q) + r.range(-0.25f, 0.25f);
                photo_leaf(v, ix, cards::k_nettle_a + (p + q + s) % 3, glm::mix(foot, top, t), round_dir(la, 0.35f + 1.1f * t * t), len, 0.55f - 0.25f * t, r.range(-0.25f, 0.25f),
                           lod == 0 ? 2 : 1, lod == 0 ? 0.18f : 0.0f);
            }
        }
    }
}

bool photo_species(int sp) { return sp == 0 || sp == 1 || sp == 5 || (sp >= 8 && sp <= 11); }
void build_photo_plant(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int sp, int lod) {
    switch (sp) {
    case 0:  build_photo_fern(v, ix, lod); break;
    case 1:  build_photo_daisy(v, ix, lod); break;
    case 5:  build_photo_buttercup(v, ix, lod); break;
    case 8:  build_photo_clover(v, ix, lod); break;
    case 9:  build_photo_dock(v, ix, lod); break;
    case 10: build_photo_dandelion(v, ix, lod); break;
    case 11: build_photo_nettle(v, ix, lod); break;
    }
}

}  // namespace
