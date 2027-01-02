// Bodies of many shapes (engine/body_type.h): a person's own flesh over one of the cast's bodies.
#include "engine/body_type.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace vibe;
namespace bt = vibe::bodytype;

namespace {
struct Mesh { std::vector<glm::vec3> at; std::vector<uint32_t> index; std::map<std::string, glm::vec3> joint; };
Mesh mesh(const std::string& file) {
    std::ifstream f("assets/people_mh/" + file, std::ios::binary);
    const std::vector<uint8_t> h{ std::istreambuf_iterator<char>(f), {} };
    Mesh m;
    if (h.size() < 16) return m;
    uint32_t nb, nv, ni;
    std::memcpy(&nb, h.data() + 4, 4); std::memcpy(&nv, h.data() + 8, 4); std::memcpy(&ni, h.data() + 12, 4);
    const size_t v = 16 + size_t(nb) * 60;
    if (h.size() < v + size_t(nv) * 40 + size_t(ni) * 4) return m;
    for (size_t b = 0; b < nb; ++b) {
        const char* name = reinterpret_cast<const char*>(h.data() + 16 + b * 60);
        glm::vec3 p; std::memcpy(&p, h.data() + 16 + b * 60 + 36, 12);
        m.joint[std::string(name, strnlen(name, 32))] = glm::vec3(std::abs(p.x), p.y, p.z);
    }
    m.at.resize(nv); m.index.resize(ni);
    for (size_t i = 0; i < nv; ++i) std::memcpy(&m.at[i], h.data() + v + i * 40, 12);
    std::memcpy(m.index.data(), h.data() + v + size_t(nv) * 40, size_t(ni) * 4);
    return m;
}
bt::Joints joints(const Mesh& m) {
    auto j = [&](const char* n) { const auto it = m.joint.find(n); return it == m.joint.end() ? glm::vec3(0.0f) : it->second; };
    return { j("Hips"), j("Spine2"), j("Neck"), j("LeftArm"), j("LeftForeArm"), j("LeftHand"), j("LeftUpLeg"), j("LeftLeg"), j("LeftFoot") };
}
}  // namespace

TEST_CASE("body types: everybody his own, the same every time, as his trade asks", "[bodytype]") {
    int thin = 0, heavy = 0, n = 0;
    float least = 9.0f, most = -9.0f;
    for (uint32_t p = 1; p < 2000; ++p) {
        const bt::Type t = bt::of(p * 7919u, p & 1, 1.0f, 0.0f, bt::Trade::Civilian);
        CHECK(t == bt::of(p * 7919u, p & 1, 1.0f, 0.0f, bt::Trade::Civilian));
        CHECK((t.fat >= -1.0f && t.fat <= 1.6f && t.muscle >= 0.0f && t.muscle <= 1.0f));
        thin += t.fat < -0.35f; heavy += t.fat > 0.8f; ++n;
        least = std::min(least, t.fat); most = std::max(most, t.fat);
        const bt::Type s = bt::of(p * 7919u, false, 1.1f, 0.0f, bt::Trade::Soldier);
        CHECK((s.fat < 0.3f && s.muscle >= 0.35f));
        CHECK(bt::of(p * 7919u, false, 1.3f, 0.0f, bt::Trade::Civilian).fat <= bt::of(p * 7919u, false, 1.0f, 0.0f, bt::Trade::Civilian).fat);      // (who is stout already gets less)
    }
    CHECK(thin > n / 10); CHECK(heavy > n / 12); CHECK(heavy < n / 3);
    CHECK(least < -0.6f); CHECK(most > 1.3f);
}

TEST_CASE("body types: no crease in anybody's skin or clothes, hands, shoes and face as they were", "[bodytype]") {
    std::vector<uint32_t> field(bt::kBodyBox.texels());
    for (const char* who : { "walter_body_shirt_long", "ruben_body", "finn_body", "etta_body_police", "asha_body", "zuri_body", "ilse_body_shirt" }) {
        const Mesh m = mesh("mh_" + std::string(who) + "_lod1.qchar");
        REQUIRE(!m.index.empty());
        const bt::Joints j = joints(m);
        REQUIRE((j.hips.y > 0.8f && j.neck.y > 1.5f && j.wrist.x > 0.4f && j.ankle.y > 0.05f));
        for (const bt::Type& t : { bt::Type{ 1.6f, 0.0f, 1.3f, 0.8f, 0.35f }, bt::Type{ 1.5f, 0.2f, 0.8f, 1.45f, 1.3f }, bt::Type{ -1.0f, 0.0f, 1.0f, 1.0f, 1.0f }, bt::Type{ 0.0f, 1.0f, 1.0f, 1.0f, 1.0f } }) {
            bt::bake(t, j, field);
            INFO(who << ", fat " << t.fat << ", muscle " << t.muscle);
            std::vector<glm::vec3> is(m.at.size());
            float most = 0.0f, hand = 0.0f, off = 0.0f;
            for (size_t i = 0; i < m.at.size(); ++i) {
                const glm::vec3 d = facemix::moved(bt::kBodyBox, field, m.at[i]);
                is[i] = m.at[i] + d;
                most = std::max(most, glm::length(d));
                off = std::max(off, glm::distance(d, bt::pad(t, j, m.at[i])));
                if (std::abs(m.at[i].x) > j.wrist.x + 0.02f || m.at[i].y < 0.07f) hand = std::max(hand, glm::length(d));
            }
            CHECK(hand < 0.0015f);
            CHECK(most < 0.105f);
            CHECK(most > 0.008f);
            CHECK(off < 0.012f);      // (the coarse field against what it stands for)
            int turned = 0, whole = 0;
            for (size_t k = 0; k + 2 < m.index.size(); k += 3) {
                const glm::vec3 &a = m.at[m.index[k]], &b = m.at[m.index[k + 1]], &c = m.at[m.index[k + 2]], &A = is[m.index[k]], &B = is[m.index[k + 1]], &C = is[m.index[k + 2]];
                const glm::vec3 n = glm::cross(b - a, c - a), N = glm::cross(B - A, C - A);
                if (glm::length(n) < 2e-6f) continue;
                ++whole;
                turned += glm::dot(n, N) < 0.35f * glm::length(n) * glm::length(N);      // (70 degrees)
            }
            CHECK(turned <= whole / 400);
        }
    }
}

TEST_CASE("body types: what lay over the skin still does", "[bodytype]") {
    // (two layers 4 mm apart along the way out, all over a body: after the move still apart)
    const Mesh m = mesh("mh_walter_body_lod1.qchar");
    REQUIRE(!m.at.empty());
    const bt::Joints j = joints(m);
    std::vector<uint32_t> field(bt::kBodyBox.texels());
    for (const bt::Type& t : { bt::Type{ 1.6f, 0.3f, 1.3f, 0.8f, 0.35f }, bt::Type{ -1.0f, 0.0f, 1.0f, 1.0f, 1.0f } }) {
        bt::bake(t, j, field);
        float least = 1.0f;
        int close = 0, n_all = 0;
        for (size_t k = 0; k + 2 < m.index.size(); k += 3) {
            const glm::vec3 &a = m.at[m.index[k]], &b = m.at[m.index[k + 1]], &c = m.at[m.index[k + 2]];
            glm::vec3 n = glm::cross(b - a, c - a);
            if (glm::length(n) < 1e-7f) continue;
            n = glm::normalize(n);
            const glm::vec3 p = (a + b + c) / 3.0f, q = p + n * 0.004f;
            const float gap = glm::dot(q + facemix::moved(bt::kBodyBox, field, q) - p - facemix::moved(bt::kBodyBox, field, p), n);
            least = std::min(least, gap); close += gap < 0.0025f; ++n_all;
        }
        CHECK(least > 0.0003f);      // (never through it: every triangle, the narrowest of them 0.39 mm)
        CHECK(close <= n_all / 50);
    }
}
