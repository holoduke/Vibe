// A face from many (engine/face_mix.h): the cast's file, whose nose and jaw somebody gets, and the field the shader reads.
#include "engine/face_mix.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

using namespace vibe;

namespace {
std::vector<uint8_t> file(const std::string& path = "assets/people_mh/faces.mix") {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), {} };
}
const facemix::Cast& cast() {
    static const facemix::Cast c = [] { facemix::Cast k; facemix::read(file(), k); return k; }();
    return c;
}
// A head's mesh (its second level).
struct Skin { std::vector<glm::vec3> at; std::vector<uint32_t> index; };
Skin skin_of(const std::string& who) {
    const std::vector<uint8_t> h = file("assets/people_mh/mh_" + who + "_head_lod1.qchar");
    Skin s;
    if (h.size() < 16) return s;
    uint32_t nb, nv, ni;
    std::memcpy(&nb, h.data() + 4, 4); std::memcpy(&nv, h.data() + 8, 4); std::memcpy(&ni, h.data() + 12, 4);
    const size_t v = 16 + size_t(nb) * 60;
    if (h.size() < v + size_t(nv) * 40 + size_t(ni) * 4) return s;
    s.at.resize(nv); s.index.resize(ni);
    for (size_t i = 0; i < nv; ++i) std::memcpy(&s.at[i], h.data() + v + i * 40, 12);
    std::memcpy(s.index.data(), h.data() + v + size_t(nv) * 40, size_t(ni) * 4);
    return s;
}
}  // namespace

TEST_CASE("the cast's faces: every head is there, a damaged file is turned down", "[facemix]") {
    const facemix::Cast& c = cast();
    REQUIRE(c.ok());
    CHECK(c.heads.size() >= 50);
    for (const facemix::Head& h : c.heads) {
        INFO(h.name);
        CHECK(glm::length(h.eye - glm::vec3(0.034f, 1.776f, -0.10f)) < 0.025f);
        CHECK((h.size > 0.85f && h.size < 1.15f));
    }
    std::vector<uint8_t> f = file();
    facemix::Cast k;
    f.resize(f.size() - 1);
    CHECK_FALSE(facemix::read(f, k));
    CHECK_FALSE(k.ok());
    CHECK_FALSE(facemix::read(std::span<const uint8_t>(f.data(), 30), k));
    CHECK_FALSE(facemix::read({}, k));
}

TEST_CASE("a face's recipe: the same every time, from three others of the same sex, and no two people alike", "[facemix]") {
    const facemix::Cast& c = cast();
    REQUIRE(c.ok());
    std::set<std::array<int, 3>> met;
    for (size_t own = 0; own < c.heads.size(); ++own)
        for (uint32_t person = 1; person <= 40; ++person) {
            const facemix::Recipe a = facemix::recipe(c, int(own), person * 7919u), b = facemix::recipe(c, int(own), person * 7919u);
            CHECK((a.from == b.from && a.much == b.much && a.skin == b.skin && a.hair == b.hair && a.beard == b.beard));
            REQUIRE(a.skin >= 0);
            CHECK(c.heads[size_t(a.skin)].woman == c.heads[own].woman);
            if (a.hair >= 0) {
                const facemix::Head& h = c.heads[size_t(a.hair)];
                CHECK((h.woman == c.heads[own].woman && (h.hair & facemix::kHair)));
                CHECK((a.hair == int(own) || !(h.hair & facemix::kChains)));      // (hair on chain bones stays with its owner: the bones are his)
            } else CHECK(!c.heads[own].woman);
            if (a.beard) CHECK((c.heads[own].hair & facemix::kBeard));
            const facemix::Recipe hat = facemix::recipe(c, int(own), person * 7919u, true);
            CHECK((hat.hair == int(own) || hat.hair == -1));
            for (int k = 0; k < facemix::kParts; ++k) {
                REQUIRE(a.from[size_t(k)] >= 0);
                CHECK(c.heads[size_t(a.from[size_t(k)])].woman == c.heads[own].woman);
                CHECK(c.heads[size_t(a.from[size_t(k)])].layer != c.heads[own].layer);
                CHECK((a.much[size_t(k)] > 0.4f && a.much[size_t(k)] < 1.2f));
            }
            if (own == 0) met.insert({ a.skin, a.hair, a.from[0] });
        }
    CHECK(met.size() >= 30);      // (forty people on one head)
}

TEST_CASE("a mixed face: it differs, hair and neck stay, the eyes stay round, and it goes no farther than it may", "[facemix]") {
    const facemix::Cast& c = cast();
    REQUIRE(c.ok());
    std::vector<uint32_t> field(facemix::kFaceBox.texels());
    float nose = 0.0f, n = 0.0f;
    for (size_t own = 0; own < c.heads.size(); own += 3)
        for (uint32_t person : { 11u, 77777u, 123456789u }) {
            facemix::bake(c, facemix::recipe(c, int(own), person), field);
            INFO(c.heads[own].name << " as person " << person);
            auto at = [&](float x, float y, float z) { return facemix::moved(facemix::kFaceBox, field, glm::vec3(x, y, z)); };
            for (float x : { -0.05f, 0.0f, 0.05f }) {
                CHECK(glm::length(at(x, 1.870f, -0.09f)) < 2e-4f);      // (the hair line and above)
                CHECK(glm::length(at(x, 1.580f, -0.04f)) < 1e-3f);      // (the neck, where the body's skin begins)
                CHECK(glm::length(at(x, 1.74f, 0.03f)) < 2e-4f);        // (the back of the head)
            }
            CHECK(std::abs(at(0.0f, 1.70f, -0.13f).x) < 1e-5f);         // (no seam down the middle ...)
            const glm::vec3 l = at(0.04f, 1.70f, -0.11f), r = at(-0.04f, 1.70f, -0.11f);
            CHECK(glm::length(l - r * glm::vec3(-1, 1, 1)) < 1e-5f);    // (... and both halves alike)
            const glm::vec3 eye = c.heads[own].eye, e0 = at(eye.x, eye.y, eye.z);
            CHECK(glm::length(e0) < 0.0024f);
            for (glm::vec3 d : { glm::vec3(0.012f, 0, 0), glm::vec3(-0.012f, 0, 0), glm::vec3(0, 0.012f, 0), glm::vec3(0, -0.012f, 0), glm::vec3(0, 0, -0.012f) })
                CHECK(glm::length(at(eye.x + d.x, eye.y + d.y, eye.z + d.z) - e0) < 0.0009f);
            // his own skin: nothing goes farther than it may, no bit of it folds over or is pulled thin
            const Skin h = skin_of(c.heads[own].name);
            REQUIRE(!h.index.empty());
            const std::vector<glm::vec3>& was = h.at;
            std::vector<glm::vec3> is(was.size());
            float most = 0.0f;
            for (size_t i = 0; i < was.size(); ++i) {
                is[i] = was[i] + facemix::moved(facemix::kFaceBox, field, was[i]);
                most = std::max(most, glm::distance(is[i], was[i]));
            }
            CHECK(most < 0.0145f);
            int folds = 0;
            for (size_t t = 0; t + 2 < h.index.size(); t += 3) {
                const uint32_t* k = &h.index[t];
                const glm::vec3 a = glm::cross(was[k[1]] - was[k[0]], was[k[2]] - was[k[0]]), b = glm::cross(is[k[1]] - is[k[0]], is[k[2]] - is[k[0]]);
                const float la = glm::length(a), lb = glm::length(b);
                if (la > 1e-8f && (glm::dot(a, b) < 0.5f * la * lb || lb < 0.35f * la || lb > 2.5f * la)) ++folds;
            }
            CHECK(folds == 0);
            nose += glm::length(at(0.0f, 1.735f, -0.150f)) * 1000.0f; n += 1.0f;
        }
    CHECK(nose / n > 1.5f);      // (millimetres, at the nose)
}

TEST_CASE("another's haircut: the scalp it grew on comes to lie on the new head's", "[facemix]") {
    const facemix::Cast& c = cast();
    REQUIRE(c.ok());
    std::vector<uint32_t> field(facemix::kHairBox.texels());
    int pairs = 0;
    for (const auto& [from, to] : { std::pair{ "finn", "ruben" }, { "oscar", "walter" }, { "trey", "jurgen" }, { "lukas", "mikel_off" }, { "tessa", "etta" }, { "jelena", "asha" }, { "asha", "nina" }, { "vivian", "zuri" } }) {
        const int a = c.find(from), b = c.find(to);
        REQUIRE((a >= 0 && b >= 0));
        facemix::bake_hair(c, a, b, field);
        const Skin sa = skin_of(from), sb = skin_of(to);
        INFO(from << "'s hair on " << to);
        double far = 0.0, was = 0.0; int n = 0;
        for (size_t i = 0; i < sa.at.size(); ++i) {
            const glm::vec3 p = sa.at[i];
            if (p.y < 1.82f && !(p.z > 0.0f && p.y > 1.72f)) continue;      // (the skull)
            const glm::vec3 q = p + facemix::moved(facemix::kHairBox, field, p);
            float d = 1.0f, d0 = 1.0f;
            for (const glm::vec3& o : sb.at) { d = std::min(d, glm::distance(o, q)); d0 = std::min(d0, glm::distance(o, p)); }
            far += d; was += d0; ++n;
        }
        REQUIRE(n > 30);
        CHECK(far / n < 0.0055);      // (to the nearest VERTEX: 4 mm of it is the mesh's own spacing)
        ++pairs;
    }
    CHECK(pairs == 8);
}

// assets/people_mh/heads.map (tools/character/head_maps.py; read by people/face_mix.cpp, used by cube_skin.vert and people.glsl).
TEST_CASE("hair on a head's skin: a map for every haircut, beard and skin of the cast, where hair grows and nowhere else", "[facemix]") {
    const std::vector<uint8_t> f = file("assets/people_mh/heads.map");
    struct { char magic[4]; uint32_t n, wide, high; float box[8]; } at{};
    REQUIRE(f.size() > sizeof at);
    std::memcpy(&at, f.data(), sizeof at);
    const size_t each = size_t(at.wide) * at.high;
    REQUIRE(std::memcmp(at.magic, "HDM1", 4) == 0);
    REQUIRE(at.wide == 96); REQUIRE(at.high == 64);
    REQUIRE(f.size() == sizeof at + at.n * (28 + each));
    std::set<std::string> have[4];
    for (uint32_t k = 0; k < at.n; ++k) {
        char name[25]{};
        uint32_t kind;
        std::memcpy(name, f.data() + sizeof at + k * 28, 24);
        std::memcpy(&kind, f.data() + sizeof at + k * 28 + 24, 4);
        REQUIRE(kind < 4);
        have[kind].insert(name);
        const uint8_t* m = f.data() + sizeof at + at.n * 28 + k * each;
        const float* box = at.box + (kind == 0 || kind == 3 ? 0 : 4);
        const auto value = [&](float u, float v) { return float(m[size_t((v - box[1]) / (box[3] - box[1]) * 64.0f) * 96 + size_t((u - box[0]) / (box[2] - box[0]) * 96.0f)]) / 255.0f; };
        INFO(name << " kind " << kind);
        if (kind == 1 || kind == 2) CHECK(value(0.25f, 0.28f) < 0.1f);                      // (between the brows and the hairline: bare)
        if (kind == 2) CHECK(value(0.25f, 0.10f) > 0.5f);                                    // (the crown is painted on every one of them)
        if (kind == 0) CHECK(value(0.25f, 0.575f) < 0.35f);                                  // (nothing on the lips)
        if (kind == 0 || kind == 3) CHECK(value(0.25f, 0.42f) < 0.1f);                       // (nor on the nose)
    }
    for (const facemix::Head& h : cast().heads) {
        INFO(h.name);
        if (h.hair & facemix::kHair) CHECK(have[1].count(h.name) == 1);
        if (h.hair & facemix::kBeard) CHECK(have[0].count(h.name) == 1);
    }
    CHECK(have[0].count("-stubble") == 1);
    CHECK(have[3].size() == 8);

    // The plain chin that goes where a painted stubble is taken off: its tile's number stands in the shader.
    std::ifstream list("assets/people_mh/cast.txt");
    std::string line;
    int tile = -1;
    while (std::getline(list, line)) { char who[64]{}; int id, of; if (std::sscanf(line.c_str(), "mh %d %63s %d", &id, who, &of) == 3 && std::string(who) == "finn") tile = of; }
    const std::vector<uint8_t> shader = file("shaders/people.glsl");
    CHECK(std::string(shader.begin(), shader.end()).find("kPlainChin = " + std::to_string(tile) + ";") != std::string::npos);
}

TEST_CASE("a haircut nobody wears is on nobody's head, its owner's neither", "[facemix]") {
    const facemix::Cast& c = cast();
    const int not_worn = c.find("magnus");
    REQUIRE(not_worn >= 0);
    for (int own = 0; own < int(c.heads.size()); ++own)
        for (uint32_t person = 1; person < 400; ++person) REQUIRE(facemix::recipe(c, own, person * 2654435761u, false).hair != not_worn);
}
