// scatter_rock_meshes.inl - WHAT HANGS OVER THE ROCK (2027-01-01; engine/rock_plants.h): grass, a creeper, a fern. Included by scatter.cpp
// after scatter_photo_meshes.inl.
//
// Each is modelled LYING FLAT: x across, y over the surface it lies on, z along from the root - and shaders/rock_plants.glsl bends the
// whole of it over the edge it is rooted at, by where that edge is and how the face under it leans. Parts: 15 = a blade of the grass
// (the grass build of scatter.vert / .frag), 78 = a photographed leaf (as 76). Three levels each, fewer and broader.
namespace {

// 0 THE GRASS: a mat of long blades over the edge, the lower ones close to the rock and mostly last year's, some standing at the root.
void build_hang_grass(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 811u };
    const int n = 48, segs = lod == 0 ? 7 : lod == 1 ? 5 : 3;
    for (int k = 0; k < n; ++k) {
        const bool  stands = k % 5 == 4;
        const float x0 = r.range(-0.20f, 0.20f), z0 = r.range(-0.10f, 0.05f), way = r.range(-0.42f, 0.42f) + x0 * 0.9f;
        const float far_u = r.u();      // (most of them short, a few down the whole length: a thick mat with long ends)
        const float len = stands ? r.range(0.20f, 0.38f) : (0.26f + 0.69f * far_u * far_u) * (1.0f - 0.6f * std::abs(x0)) + (k % 7 == 0 ? 0.22f : 0.0f), layer = float(k % 4) * 0.012f;
        const float arch = stands ? r.range(0.14f, 0.26f) : r.range(0.045f, 0.13f), curl = r.range(-0.05f, 0.11f), bend = r.range(-0.35f, 0.35f), roll = r.range(-0.9f, 0.9f);
        const float wid = r.range(0.0042f, 0.0070f) * (lod == 2 ? 3.1f : lod == 1 ? 1.6f : 1.0f);
        if ((lod == 1 && k % 3 == 1) || (lod == 2 && k % 7 && k % 4 != 1)) continue;
        const auto spine = [&](float t) {
            const float a = way + bend * t, reach = len * t * (stands ? 0.55f : 1.0f);
            const float y = -0.035f + (0.035f + layer) * std::min(t * 6.0f, 1.0f) + arch * std::sin(3.14159265f * std::min(t / (stands ? 1.25f : 0.62f), 1.0f)) + curl * len * t * t * t;
            return glm::vec3(x0 + std::sin(a) * reach, y, z0 + std::cos(a) * reach);
        };
        const uint32_t k0 = uint32_t(v.size());
        for (int s = 0; s <= segs; ++s) {
            const float t = float(s) / float(segs);
            const glm::vec3 p = spine(t), tg = glm::normalize(spine(std::min(t + 0.04f, 1.0f)) - spine(std::max(t - 0.04f, 0.0f)));
            glm::vec3 sd = glm::normalize(glm::cross(tg, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f, 0, 0));
            const float ro = roll * (0.3f + t);
            sd = glm::normalize(sd * std::cos(ro) + glm::cross(tg, sd) * std::sin(ro));
            glm::vec3 nr = glm::cross(sd, tg);
            if (nr.y < 0.0f) nr = -nr;
            const float w = wid * (1.0f - 0.9f * t * t), pk = (float(k & 31) + t * 0.98f) / 32.0f;
            if (s == segs) { v.push_back({ p, nr, { 15.0f, pk } }); continue; }
            v.push_back({ p - sd * w, nr, { 14.6f, pk } });
            v.push_back({ p + sd * w, nr, { 15.4f, pk } });
        }
        for (int s = 0; s < segs; ++s) {
            const uint32_t a = k0 + uint32_t(s) * 2u;
            ix.insert(ix.end(), { a, a + 1, a + 2 });
            if (s + 1 < segs) ix.insert(ix.end(), { a + 1, a + 3, a + 2 });
        }
    }
}

// 1 THE CREEPER: runners down the rock, lobed leaves either side of each, lying over one another like tiles.
void build_creeper(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 823u };
    const int   runners = 6;
    const float step = lod == 0 ? 0.060f : lod == 1 ? 0.095f : 0.21f, grow = lod == 0 ? 1.0f : lod == 1 ? 1.40f : 2.5f;
    for (int k = 0; k < runners; ++k) {
        const float x0 = (float(k) - 2.5f) * 0.095f + r.range(-0.03f, 0.03f), len = r.range(0.9f, 2.2f) * (k % 3 == 1 ? 1.0f : 0.80f), ph = r.range(0.0f, 6.0f), sway = r.range(0.03f, 0.09f);
        const auto at = [&](float z) { return glm::vec3(x0 * (1.0f + 0.35f * z) + sway * std::sin(z * 4.2f + ph), 0.014f + 0.012f * std::sin(z * 9.0f + ph), z - 0.08f); };
        int side = k & 1;
        for (float z = 0.02f; z < len; z += step * r.range(0.8f, 1.25f), side ^= 1) {
            const float young = glm::smoothstep(0.72f, 1.0f, z / len), L = r.range(0.060f, 0.098f) * grow * (1.0f - 0.45f * young);
            const float out = (side ? 1.0f : -1.0f) * r.range(0.5f, 1.3f);
            const glm::vec3 foot = at(z) + glm::vec3(0.0f, r.range(0.0f, 0.022f), 0.0f);
            photo_leaf(v, ix, cards::k_round_leaf_a + int(r.u() * 1.99f), foot, glm::vec3(out, r.range(0.12f, 0.50f), 0.85f), L, 0.30f, r.range(-0.4f, 0.4f), lod == 0 ? 2 : 1, lod == 0 ? 0.14f : 0.0f, 1.0f, kHangLeaf);
        }
        if (lod < 2) {      // (the runner itself: a strip in the leaves' own mid rib)
            const glm::vec2 uv = photo_uv(cards::kCard[cards::k_round_leaf_a], kHangLeaf, 0.5f, 0.35f);
            const int   segs = lod == 0 ? 10 : 5;
            const uint32_t k0 = uint32_t(v.size());
            for (int s = 0; s <= segs; ++s) {
                const glm::vec3 p = at(len * float(s) / float(segs));
                v.push_back({ p - glm::vec3(0.0022f, 0, 0), { -0.3f, 0.95f, 0.0f }, uv });
                v.push_back({ p + glm::vec3(0.0022f, 0, 0), { 0.3f, 0.95f, 0.0f }, uv });
            }
            for (int s = 0; s < segs; ++s) { const uint32_t a = k0 + uint32_t(s) * 2u; ix.insert(ix.end(), { a, a + 1, a + 2, a + 1, a + 3, a + 2 }); }
        }
    }
}

// 2 THE FERN OF THE LEDGES: half a crown, its fronds out over the edge.
void build_ledge_fern(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    lsys::Rng r{ 837u };
    const int n = 10;
    for (int k = 0; k < n; ++k) {
        const float a = (float(k) + 0.5f) / float(n) * 2.7f - 1.35f + r.range(-0.12f, 0.12f), rise = r.range(0.25f, 1.15f), len = r.range(0.34f, 0.52f), roll = r.range(-0.3f, 0.3f);
        const int id = cards::k_fern_a + int(r.u() * 2.99f);
        if ((lod == 1 && k % 4 == 3) || (lod == 2 && (k & 1))) continue;
        photo_leaf(v, ix, id, glm::vec3(std::sin(a) * 0.012f, -0.01f, std::cos(a) * 0.012f), glm::vec3(std::sin(a), rise, std::cos(a)), len, 0.30f + 0.25f * rise, roll,
                   lod == 0 ? 6 : lod == 1 ? 4 : 2, lod == 0 ? 0.16f : 0.0f, lod == 2 ? 1.8f : 1.35f, kHangLeaf);
    }
}

void build_rock_plant(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int kind, int lod) {
    if (kind == 0) build_hang_grass(v, ix, lod);
    else if (kind == 1) build_creeper(v, ix, lod);
    else build_ledge_fern(v, ix, lod);
}

}  // namespace
