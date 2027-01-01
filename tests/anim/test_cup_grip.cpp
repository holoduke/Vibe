#include <catch2/catch_test_macros.hpp>
#include "anim/cup_grip.h"
#include "engine/hold_probe.h"

#include <array>
#include <fstream>
#include <sstream>

using namespace vibe;
using namespace vibe::anim;

namespace {
// Skin only vertices supported by the right hand. Use the actual QCH1 weights, including
// the metacarpal helper rows. Testing bone centres misses fingers that go through the sleeve.
struct Vertex {
    float p[3], normal[3], uv[2];
    uint8_t joints[4], weights[4];
};
static_assert(sizeof(Vertex) == 40);

std::vector<Vertex> hand_vertices(const std::string& path, const std::string& rig, int wrist) {
    std::ifstream file(path, std::ios::binary);
    uint32_t header[4];
    REQUIRE(file.read(reinterpret_cast<char*>(header), sizeof(header)));
    REQUIRE(header[1] < 256);
    REQUIRE(header[2] < 2'000'000);
    file.seekg(60 * header[1], std::ios::cur);
    std::vector<Vertex> data(header[2]);
    REQUIRE(file.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size() * sizeof(Vertex))));
    std::array<bool, 256> rigid{};
    std::ifstream rows(rig);
    for (std::string line; std::getline(rows, line);) {
        std::istringstream row(line);
        std::string type, kind;
        int id, a, b;
        if (row >> type >> id >> kind >> a >> b && type == "extra" && kind == "rigid" && a == wrist && b == wrist)
            rigid.at(size_t(id)) = true;
    }
    std::vector<Vertex> hand;
    for (auto v : data) {
        bool keep = true;
        for (int j = 0; j < 4; ++j) {
            if (rigid[v.joints[j]]) v.joints[j] = uint8_t(wrist);
            if (v.weights[j] && (v.joints[j] < wrist || v.joints[j] > wrist + 15)) keep = false;
        }
        if (keep) hand.push_back(v);
    }
    return hand;
}

float distance_mm(glm::vec3 p) {
    p *= 1000.f;
    const float r = glm::length(glm::vec2(p.x, p.z));
    auto cylinder = [&](float radius, float low, float high) {
        const float side = r - radius, cap = std::max(low - p.y, p.y - high);
        return std::hypot(std::max(side, 0.f), std::max(cap, 0.f)) + std::min(std::max(side, cap), 0.f);
    };
    return std::min({cylinder(40, -55, 55), cylinder(42, -27, 17), cylinder(43, 53, 63)});
}
}  // namespace

TEST_CASE("a cup stays on the table until lift and turns rigidly with the hand", "[anim][hands][cup]") {
    const auto rest = glm::translate(glm::mat4(1.f), glm::vec3(.3f, .8f, -.3f));
    glm::mat4 item = rest;
    cup::follow(item, 0, {}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0});
    CHECK(item == rest);
    cup::follow(item, 1, {}, {}, {}, {});
    CHECK(item == rest);
    cup::follow(item, 1, {}, {0, 0, 1}, {0, 0, 1}, {0, 0, 2});
    CHECK(item == rest);
    auto lift = [&](float w) {
        auto m = rest;
        cup::follow(m, w, {}, {0, 0, .1f}, {.02f, 0, .09f}, {-.02f, 0, .09f});
        CHECK(std::abs(glm::determinant(m) - 1.f) < 1.e-5f);
        return m;
    };
    const auto full = lift(1.f);
    CHECK(glm::distance(lift(.5f)[3], glm::mix(rest[3], full[3], .5f)) < 1.e-6f);
    CHECK(glm::distance(glm::vec3(full * glm::vec4(cup::kGrip, 1)), glm::vec3(0, -.028, .08)) < 1.e-5f);
    CHECK(cup::pose(0, "missing", 1.f).curl[0][0] == cup::pose(-1, "", 1.f).curl[0][0]);
    const auto shut = cup::pose(-1, "", 1.f), open = cup::pose(-1, "", 0.f);
    CHECK(open.thumb[1] > shut.thumb[1]);
    for (int i = 0; i < 4; ++i) CHECK(open.curl[i][0] < shut.curl[i][0]);
}

TEST_CASE("cup contact survives animation, body fit and wrist limits for the whole cast", "[anim][hands][cup]") {
    const std::string dir = VIBE_SOURCE_DIR "/assets/";
    AnimationSet set;
    REQUIRE(set.load((dir + "character/soldier.qanim").c_str()));
    const auto& rt = *set.runtime;
    const auto& sk = rt.skeleton();
    const int wrist = rt.rig()[Role::RightHand];
    REQUIRE(wrist >= 0);
    REQUIRE(wrist + 15 < sk.size());
    const auto& h = set.hand[1];
    REQUIRE(h.ok);
    const auto chest = sk.rest_pos[rt.rig()[Role::Spine2]];
    std::ifstream cast(dir + "people_mh/cast.txt");
    REQUIRE(cast);
    std::string line;
    for (int id = -1; id < int(std::size(cup::kContacts)) - 1; ++id) {
        std::string name;
        if (id >= 0) {
            while (std::getline(cast, line) && !line.starts_with("mh ")) {}
            std::istringstream row(line);
            std::string tag;
            int slot;
            REQUIRE(row >> tag >> slot >> name);
            REQUIRE(slot == id);
            REQUIRE(name == cup::kContacts[id + 1].name);
        }
        CAPTURE(id, name);
        const auto who = dir + "people_mh/mh_" + name;
        const auto file = id < 0 ? dir + "character/soldier_fp.qchar" : who + "_body_lod0.qchar";
        std::vector<glm::vec3> rest;
        REQUIRE(hold_probe::read_joints(file, sk.scale, rest));
        REQUIRE(rest.size() >= size_t(sk.size()));
        rest.resize(size_t(sk.size()));
        const auto vertices = hand_vertices(file, who + ".rig", wrist);
        REQUIRE(!vertices.empty());
        CharacterAnimator a(set);
        CharacterAnimationInput in;
        in.first_person = false;
        in.held = HeldItem::None;
        in.action_clip = rt.find_clip("st_wave_hello");
        in.action_in_place = true;
        in.dt = 1.f / 30.f;
        in.hold_hands = 2;
        in.hold_posed = true;
        in.hold_pose[1] = cup::pose(id, name, 1.f);
        if (id >= 0) in.body_rest = rest;
        for (int k = 0; k <= 30; ++k) {
            in.action_time = in.dt * k;
            const float d = glm::smoothstep(4.f, 26.f, float(k));
            const auto center = chest + glm::mix(glm::vec3(.17f, -.30f, -.23f), glm::vec3(.035f, .30f, -.135f), d);
            auto m = glm::translate(glm::mat4(1), center) * glm::rotate(glm::mat4(1), .95f*d, glm::vec3(1,0,0));
            in.hold_grip[1] = glm::vec3(m * glm::vec4(cup::kGrip, 1));
            in.hold_fingers[1] = glm::mat3(m) * cup::kForward;
            in.hold_palm[1] = glm::mat3(m) * cup::kPalm;
            a.update(in);
            if (k % 15) continue;
            const auto o = hold_probe::drawn(set, a, in.body_rest, false);
            cup::follow(m, 1.f, o.P[wrist], o.P[h.finger[1][0]], o.P[h.finger[0][0]], o.P[h.finger[3][0]]);
            const auto inverse = glm::inverse(m);
            float gap[6] = {999,999,999,999,999,999};
            for (const auto& v : vertices) {
                const auto p = glm::vec3(v.p[0], v.p[1], v.p[2]) * sk.scale;
                int main = 0;
                glm::vec3 world(0.f);
                for (int j = 0; j < 4; ++j) if (v.weights[j]) {
                    const auto b = v.joints[j];
                    world += (o.P[b] + o.R[b] * (p - rest[b])) * (v.weights[j] / 255.f);
                    if (v.weights[j] > v.weights[main]) main = j;
                }
                const int group = (v.joints[main] - wrist + 2) / 3;
                gap[group] = std::min(gap[group], distance_mm(glm::vec3(inverse * glm::vec4(world, 1))));
            }
            CAPTURE(k);
            for (int j = 0; j < 6; ++j) {
                CAPTURE(j);
                REQUIRE(gap[j] >= -.05f);
                if (j) REQUIRE(gap[j] < 1.3f);
            }
        }
    }
}
