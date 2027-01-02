// THE WILD FLORA (engine/flora_community.h, the twin of shaders/flora_community.glsl): the plant communities of the
// procedural world - determinism, smooth transitions, the communities where they belong, the exclusions, and the
// shader's tables in step with the C++ ones.
#include "engine/flora_community.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fl = vibe::flora;

namespace {
const float kSummer[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
const float kSpring[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
const float kAutumn[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
float u01(uint32_t a, uint32_t b) {
    uint32_t s = a * 747796405u + b * 2891336453u + 12345u;
    s ^= s >> 15; s *= 2246822519u; s ^= s >> 13; s *= 3266489917u; s ^= s >> 16;
    return float(s & 0xFFFFFFu) / 16777216.0f;
}
fl::Ground at(float x, float z, float h, float hw, float sea = 0.0f, float slope = 3.0f, float forest = 0.0f, float river = 1e4f) {
    fl::Ground g; g.x = x; g.z = z; g.h = h; g.hw = hw; g.sea = sea; g.slope = slope; g.forest = forest; g.river = river; return g;
}
// The community shares over many candidates of a patch of ground.
void shares(const fl::Ground& g0, float out[fl::kComm], const float season[4] = kSummer) {
    for (int c = 0; c < fl::kComm; ++c) out[c] = 0.0f;
    int n = 0;
    for (int i = 0; i < 4000; ++i) {
        fl::Ground g = g0; g.x += float(i % 63) * 1.3f; g.z += float(i / 63) * 1.3f;
        float w[fl::kComm]; fl::weights(g, w);
        for (int c = 0; c < fl::kComm; ++c) out[c] += w[c];
        ++n;
    }
    for (int c = 0; c < fl::kComm; ++c) out[c] /= float(n);
    (void)season;
}
std::vector<float> numbers_of(const std::string& src, const std::string& name) {
    const size_t p = src.find(name);
    if (p == std::string::npos) return {};
    const size_t a = src.find("](", p), b = src.find(");", p);
    std::string body = src.substr(a + 2, b - a - 2);
    body = std::regex_replace(body, std::regex("//[^\n]*"), "");
    std::vector<float> v;
    std::regex num("-?[0-9]+(\\.[0-9]+)?");
    for (auto it = std::sregex_iterator(body.begin(), body.end(), num); it != std::sregex_iterator(); ++it) v.push_back(std::stof(it->str()));
    return v;
}
}  // namespace

TEST_CASE("flora: weights are a partition of one and the pick is deterministic", "[flora]") {
    for (int i = 0; i < 3000; ++i) {
        const fl::Ground g = at(u01(i, 1) * 8000.0f - 4000.0f, u01(i, 2) * 8000.0f - 4000.0f, u01(i, 3) * 160.0f, u01(i, 4) * 40.0f,
                                u01(i, 5), u01(i, 6) * 45.0f, u01(i, 7), u01(i, 8) * 60.0f);
        float w[fl::kComm]; fl::weights(g, w);
        float sum = 0.0f;
        for (float x : w) { REQUIRE(x >= 0.0f); REQUIRE(x <= 1.0f + 1e-5f); sum += x; }
        REQUIRE(std::abs(sum - 1.0f) < 1e-4f);
        int c1 = -1, c2 = -1;
        const int s1 = fl::pick(g, kSummer, u01(i, 9), u01(i, 10), u01(i, 11), c1);
        const int s2 = fl::pick(g, kSummer, u01(i, 9), u01(i, 10), u01(i, 11), c2);
        REQUIRE(s1 == s2); REQUIRE(c1 == c2);
        REQUIRE(s1 >= -1); REQUIRE(s1 < fl::kSlots);
    }
}

TEST_CASE("flora: transitions are smooth - a metre moves no weight by more than a little", "[flora]") {
    for (int i = 0; i < 2000; ++i) {
        fl::Ground a = at(u01(i, 1) * 6000.0f, u01(i, 2) * 6000.0f, u01(i, 3) * 150.0f, u01(i, 4) * 30.0f, u01(i, 5), u01(i, 6) * 40.0f, u01(i, 7), u01(i, 8) * 50.0f);
        fl::Ground b = a; b.x += 1.0f; b.h += 0.1f; b.hw += 0.1f; b.slope += 0.5f; b.sea += 0.01f; b.forest += 0.01f; b.river += 1.0f;
        float wa[fl::kComm], wb[fl::kComm]; fl::weights(a, wa); fl::weights(b, wb);
        for (int c = 0; c < fl::kComm; ++c) REQUIRE(std::abs(wa[c] - wb[c]) < 0.2f);      // (every fact of the ground moved at once, a steep step)
        fl::Ground d = a; d.x += 1.0f;                                                       // (the noises alone: a metre over level ground)
        float wd[fl::kComm]; fl::weights(d, wd);
        for (int c = 0; c < fl::kComm; ++c) REQUIRE(std::abs(wa[c] - wd[c]) < 0.1f);
    }
}

TEST_CASE("flora: each community where it belongs", "[flora]") {
    float s[fl::kComm];
    shares(at(100.0f, 100.0f, 24.0f, 3.0f, 1.0f), s);              // by the sea, low
    REQUIRE(s[fl::kCoast] > 0.9f);
    shares(at(3100.0f, 700.0f, 30.0f, 10.0f), s);                  // lowland, open, away from water
    REQUIRE(s[fl::kMeadow] + s[fl::kRare] > 0.7f);
    shares(at(900.0f, 2200.0f, 26.0f, 0.8f, 0.0f, 3.0f, 0.0f, 4.0f), s);      // a river's bank
    REQUIRE(s[fl::kWet] > 0.8f);
    shares(at(-2200.0f, 400.0f, 40.0f, 18.0f, 0.0f, 5.0f, 0.9f), s);          // in a forest
    REQUIRE(s[fl::kWood] > 0.8f);
    shares(at(-500.0f, -3000.0f, 85.0f, 60.0f, 0.0f, 12.0f), s);              // hills
    REQUIRE(s[fl::kHill] + s[fl::kRare] > 0.7f);
    shares(at(4000.0f, 4000.0f, 150.0f, 120.0f, 0.0f, 20.0f), s);             // high ground
    REQUIRE(s[fl::kAlpine] > 0.9f);
    shares(at(4000.0f, 4000.0f, 60.0f, 40.0f, 0.0f, 38.0f), s);               // a rocky slope
    REQUIRE(s[fl::kAlpine] > 0.6f);
    // the rare patches: present somewhere in the lowland, but rare
    double rare = 0.0; int n = 0;
    for (float z = -3000.0f; z < 3000.0f; z += 23.0f)
        for (float x = -3000.0f; x < 3000.0f; x += 23.0f) {
            float w[fl::kComm]; fl::weights(at(x, z, 30.0f, 10.0f), w); rare += w[fl::kRare]; ++n;
        }
    rare /= n;
    INFO("rare share " << rare);
    REQUIRE(rare > 0.01);
    REQUIRE(rare < 0.12);
}

TEST_CASE("flora: species by community and season - drifts of one flower", "[flora]") {
    // A meadow's species vary from one drift to the next, and the coast grows no woodland plants.
    int coast_wood = 0, wood_bluebell_spring = 0, wood_bluebell_autumn = 0;
    for (int i = 0; i < 20000; ++i) {
        const float x = u01(i, 1) * 2000.0f, z = u01(i, 2) * 2000.0f;
        int c;
        const int s = fl::pick(at(x, z, 23.0f, 4.0f, 1.0f), kSummer, u01(i, 3), u01(i, 4), u01(i, 5), c);
        if (s == 18 || s == 19 || s == 21) ++coast_wood;
        const int sw = fl::pick_in(at(x, z, 40.0f, 20.0f, 0.0f, 3.0f, 1.0f), kSpring, fl::kWood, u01(i, 4), u01(i, 5));
        const int sa = fl::pick_in(at(x, z, 40.0f, 20.0f, 0.0f, 3.0f, 1.0f), kAutumn, fl::kWood, u01(i, 4), u01(i, 5));
        if (sw == 18) ++wood_bluebell_spring;
        if (sa == 18) ++wood_bluebell_autumn;
    }
    REQUIRE(coast_wood == 0);
    REQUIRE(wood_bluebell_spring > 4 * wood_bluebell_autumn);
    // Drifts: in two meadow spots 200 m apart the most common flower differs somewhere among a few pairs.
    int differ = 0;
    for (int k = 0; k < 6; ++k) {
        int cnt[2][fl::kSlots] = {};
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 600; ++i) {
                const float x = 500.0f + 211.0f * float(k) + 200.0f * float(j) + float(i % 20), z = 900.0f + float(i / 20);
                const int s = fl::pick_in(at(x, z, 30.0f, 10.0f), kSummer, fl::kMeadow, u01(i, 7), u01(i, 8));
                if (s >= 0) ++cnt[j][s];
            }
        int b0 = 0, b1 = 0;
        for (int s = 0; s < fl::kSlots; ++s) { if (cnt[0][s] > cnt[0][b0]) b0 = s; if (cnt[1][s] > cnt[1][b1]) b1 = s; }
        if (b0 != b1) ++differ;
    }
    REQUIRE(differ >= 2);
}

TEST_CASE("flora: the alpine rose grows on the hills and not by the sea", "[flora]") {
    int hills = 0, coast = 0;
    for (int i = 0; i < 20000; ++i) {
        const auto g = at(u01(i, 1) * 6000.0f - 3000.0f, u01(i, 2) * 6000.0f - 3000.0f, 60.0f, 20.0f);
        const int h = fl::pick_in(g, kSummer, fl::kHill, u01(i, 3), u01(i, 4)), c = fl::pick_in(g, kSummer, fl::kCoast, u01(i, 3), u01(i, 4));
        hills += h >= 0 && fl::kMesh[h] == 46;
        coast += c >= 0 && fl::kMesh[c] == 46;
    }
    CHECK(hills > 200);
    CHECK(coast == 0);
}

TEST_CASE("flora: river banks favour clover, sun-facing meadows favour poppies", "[flora]") {
    int flowers[2]{}, damp[2]{};
    for (int i=0; i<12000; ++i) {
        auto g=at(2000.f*u01(i,1),2000.f*u01(i,2),33.f,15.f);
        for (int wet=0; wet<2; ++wet) {
            g.river=wet ? 14.f : 180.f;
            g.sunny=wet ? -.35f : .45f;
            int s=fl::pick_in(g,kSummer,fl::kMeadow,u01(i,3),u01(i,4));
            flowers[wet]+=s==6 || s==9;
            damp[wet]+=s==7 || s==10;
        }
    }
    REQUIRE(flowers[0]>2*flowers[1]);
    REQUIRE(damp[1]>2*damp[0]);
}

TEST_CASE("flora: exclusions - roads, paving, places, water, the stone carpet", "[flora]") {
    REQUIRE(fl::excluded(0.0f, 5.0f, 0.0f, false));       // the grass mask's 0: a road, a path, a building, a place's nograss, a tree's foot
    REQUIRE(fl::excluded(1.0f, 0.05f, 0.0f, false));      // in the water
    REQUIRE(fl::excluded(1.0f, 5.0f, 0.9f, false));       // the stone carpet's thick patch
    REQUIRE(fl::excluded(1.0f, 5.0f, 0.0f, true));        // paved / built (the hard ground's rects and capsules)
    REQUIRE_FALSE(fl::excluded(1.0f, 5.0f, 0.1f, false));
}

TEST_CASE("flora: purple grass forms broad patches and leaves space between wildflowers", "[flora]") {
    REQUIRE(fl::kMesh[fl::kPurpleGrass] == 15);
    REQUIRE((fl::kFlag[fl::kPurpleGrass] & 16) != 0);
    for (int community : {fl::kMeadow, fl::kHill}) {
        int purple = 0, flowers = 0, core = 0, neighbour = 0;
        for (int i = 0; i < 40000; ++i) {
            auto g = at(u01(i, 1) * 6000.0f - 3000.0f, u01(i, 2) * 6000.0f - 3000.0f, 32.0f, 12.0f);
            int s = fl::pick_in(g, kSummer, community, u01(i, 3), u01(i, 4));
            if (s == fl::kPurpleGrass) ++purple;
            if (s >= 0 && (fl::kFlag[s] & 1)) ++flowers;
            // Probe the dominant species without random gaps in the stand.
            if (fl::pick_in(g, kSummer, community, 0.0f, 0.5f) == fl::kPurpleGrass) {
                ++core;
                g.x += 24.0f;
                if (fl::pick_in(g, kSummer, community, 0.0f, 0.5f) == fl::kPurpleGrass) ++neighbour;
            }
        }
        INFO(community << " purple " << purple << " flowers " << flowers << " neighbours " << neighbour << "/" << core);
        CHECK(purple > 2000);
        CHECK(flowers > 1000);
        CHECK(flowers < 11000);
        CHECK(neighbour > 0.65 * core);
    }
}

TEST_CASE("flora: the shader's tables are the C++ ones", "[flora]") {
    std::ifstream f(VIBE_SOURCE_DIR "/shaders/flora_community.glsl");
    REQUIRE(f.good());
    std::stringstream ss; ss << f.rdbuf();
    const std::string src = ss.str();
    const std::vector<float> mesh = numbers_of(src, "kFlMesh[kFlSlots] = int["), flag = numbers_of(src, "kFlFlag[kFlSlots] = int["),
                             cs = numbers_of(src, "kFlCommSlot[kFlComm * 8] = int["), cw = numbers_of(src, "kFlCommW[kFlComm * 8] = float["),
                             dn = numbers_of(src, "kFlDensity[kFlComm] = float[");
    REQUIRE(mesh.size() == size_t(fl::kSlots)); REQUIRE(flag.size() == size_t(fl::kSlots));
    REQUIRE(cs.size() == size_t(fl::kComm * 8)); REQUIRE(cw.size() == size_t(fl::kComm * 8)); REQUIRE(dn.size() == size_t(fl::kComm));
    for (int i = 0; i < fl::kSlots; ++i) { REQUIRE(int(mesh[size_t(i)]) == fl::kMesh[i]); REQUIRE(int(flag[size_t(i)]) == fl::kFlag[i]); }
    for (int i = 0; i < fl::kComm * 8; ++i) { REQUIRE(int(cs[size_t(i)]) == fl::kCommSlot[i]); REQUIRE(std::abs(cw[size_t(i)] - fl::kCommW[i]) < 1e-5f); }
    for (int i = 0; i < fl::kComm; ++i) REQUIRE(std::abs(dn[size_t(i)] - fl::kDensity[i]) < 1e-5f);
    // (fl_bare asks by the densest of them, before the community is known: a denser one would lose plants there)
    const size_t bare = src.find("return u1 >= ");
    REQUIRE(bare != std::string::npos);
    REQUIRE(std::stof(src.substr(bare + 13)) >= *std::max_element(std::begin(fl::kDensity), std::end(fl::kDensity)));
    // every mesh the slots use has a list with room (plant_gpu.cpp: kSpecies, + 15 and 36 the tufts' and the heather's own)
    for (int i = 0; i < fl::kSlots; ++i) {
        bool ok = fl::kMesh[i] == 15 || fl::kMesh[i] == 36;
        for (int s : fl::kSpecies) ok |= s == fl::kMesh[i];
        REQUIRE(ok);
    }
}
