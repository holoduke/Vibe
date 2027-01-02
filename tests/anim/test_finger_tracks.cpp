#include <catch2/catch_test_macros.hpp>
#include "anim/binary_io.h"
#include "anim/character_animator.h"
#include "anim/live_hands.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace vibe::anim;

namespace {
ByteWriter table(const AnimAsset& asset, int clip, bool missing = false) {
    ByteWriter w;
    w.raw("FNG1", 4);
    w.pod(asset.skeleton.rig_id());
    w.pod(uint32_t(missing ? 2 : 1));
    for (int i = missing ? 1 : 0; i >= 0; --i) {
        w.str(i ? "uninstalled" : asset.clips[clip].name);
        w.pod(FingerTracks::take_id(asset.clip_blobs[clip]));
        w.pod(asset.clips[clip].duration);
        w.pod(2u);
        for (int frame = 0; frame < 2; ++frame) for (int side = 0; side < 2; ++side) {
            for (int j = 0; j < 19; ++j) {
                const int angle = j < 12 ? 128 * side + 32 * frame : j < 16 ? -16 : 32;
                w.pod(uint8_t(48 + angle));
            }
        }
    }
    w.pod(FingerTracks::take_id(w.bytes));
    return w;
}
}

TEST_CASE("finger tracks interpolate in clip seconds and mirror anatomical controls", "[anim][hands][tracks]") {
    AnimAsset asset;
    asset.clips.resize(2);
    asset.clips[0].name = "other";
    asset.clips[1].name = "walk";
    asset.clips[1].duration = 4;
    asset.clip_blobs = {{9}, {4,3,2,1}};
    FingerTracks tracks;
    auto w = table(asset, 1, true);
    REQUIRE(tracks.read(w.bytes, asset));
    CHECK(tracks.bytes() == 76);
    HandPose p{};
    REQUIRE(tracks.sample(1, 2.f, 0, false, p));
    CHECK(p.curl[2][1] == .125f);
    CHECK(p.spread[0] == -.125f);
    CHECK(p.thumb[2] == .25f);
    CHECK(p.touch[0] == 0.f);
    REQUIRE(tracks.sample(1, 2.f, 0, true, p));
    CHECK(p.curl[0][0] == 1.125f);
    REQUIRE(tracks.sample(1, 4.f, 1, true, p));
    CHECK(p.curl[1][2] == .25f);
    REQUIRE(tracks.sample(1, 12.f, 1, false, p));
    CHECK(p.curl[3][2] == 1.25f);
    REQUIRE(tracks.sample(1, -2.f, 1, false, p));
    CHECK(p.curl[2][2] == 1.f);
    CHECK_FALSE(tracks.sample(0, 0.f, 1, false, p));
    CHECK_FALSE(tracks.sample(-1, 0.f, 1, false, p));
    CHECK_FALSE(tracks.sample(1, 0.f, 2, false, p));
    CHECK_FALSE(tracks.sample(1, std::numeric_limits<float>::quiet_NaN(), 1, false, p));

    SECTION("short or corrupt file drops the entire table") {
        for (size_t n = 0; n < w.bytes.size(); ++n) {
            CHECK_FALSE(tracks.read({w.bytes.data(), n}, asset));
            REQUIRE(tracks.empty());
        }
        w.bytes[w.bytes.size() - 9] ^= 1;   // damaged pose, valid header
        CHECK_FALSE(tracks.read(w.bytes, asset));
        w.bytes[w.bytes.size() - 9] ^= 1;
        w.bytes[4] ^= 1;
        w.bytes.resize(w.bytes.size() - 8);
        w.pod(FingerTracks::take_id(w.bytes));
        CHECK_FALSE(tracks.read(w.bytes, asset));
        w = table(asset, 1);
        w.bytes.resize(w.bytes.size() - 8);
        w.bytes.push_back(1);
        w.pod(FingerTracks::take_id(w.bytes));
        CHECK_FALSE(tracks.read(w.bytes, asset));
    }
    SECTION("frame count cannot point beyond the payload even with a valid checksum") {
        w = table(asset, 1);
        w.bytes.resize(w.bytes.size() - 8);
        w.bytes[w.bytes.size() - 2*38 - 4] = 3;
        w.pod(FingerTracks::take_id(w.bytes));
        CHECK_FALSE(tracks.read(w.bytes, asset));
        CHECK(tracks.empty());
    }
    SECTION("a changed take with the same name and length cannot use stale fingers") {
        asset.clip_blobs[1][0]++;
        CHECK_FALSE(tracks.read(w.bytes, asset));
        CHECK(tracks.empty());
    }
    SECTION("duplicate takes do not overwrite one another") {
        auto twice = table(asset, 1);
        twice.bytes.resize(twice.bytes.size() - 8);
        const auto once = twice.bytes;
        twice.bytes[12] = 2;
        twice.bytes.insert(twice.bytes.end(), once.begin() + 16, once.end());
        twice.pod(FingerTracks::take_id(twice.bytes));
        CHECK_FALSE(tracks.read(twice.bytes, asset));
    }
}

TEST_CASE("baked gestures move only free fingers on the real player", "[anim][hands][tracks]") {
    AnimAsset asset;
    REQUIRE(asset.load(VIBE_SOURCE_DIR "/assets/character/soldier.qanim"));
    AnimationSet base, enhanced;
    REQUIRE(base.init(asset));
    REQUIRE(enhanced.init(asset));
    const auto id = asset.find_clip("st_wave_hello");
    REQUIRE(id >= 0);
    REQUIRE(enhanced.fingers.read(table(asset, id).bytes, asset));
    const auto compare = [&](CharacterAnimationInput in, bool changed, int only = -1) {
        CharacterAnimator a(base), b(enhanced);
        float max_finger = 0.f, max_body = 0.f;
        for (int i = 0; i < 80; ++i) {
            in.action_time = i * in.dt;
            a.update(in);
            b.update(in);
            for (int j = 0; j < asset.skeleton.size(); ++j) {
                const auto& name = asset.skeleton.names[j];
                const bool finger = (name.starts_with("LeftHand") && name != "LeftHand") ||
                                    (name.starts_with("RightHand") && name != "RightHand");
                const float d = 1.f - std::abs(glm::dot(a.local()[j].r, b.local()[j].r));
                REQUIRE(std::isfinite(d));
                const int side = name.starts_with("RightHand") ? 1 : 0;
                float& worst = finger && (only < 0 || side == only) ? max_finger : max_body;
                worst = std::max(worst, d);
            }
            for (int side = 0; side < 2; ++side) {
                const int wrist = base.runtime->rig()[side ? Role::RightHand : Role::LeftHand];
                CHECK(glm::length(glm::vec3(a.model()[wrist][3] - b.model()[wrist][3])) < 1.e-5f);
            }
        }
        CHECK(max_body < 1.e-5f);
        if (changed) CHECK(max_finger > 0.001f);
        else CHECK(max_finger < 1.e-5f);
    };
    CharacterAnimationInput in;
    in.action_clip = id;
    in.held = HeldItem::None;
    in.dt = 1.f / 60.f;
    compare(in, true);
    in.action_mirror = true;
    compare(in, true);
    in.lod = 2;
    compare(in, false);
    in.lod = 0;
    in.free_hands = true;
    in.free_hand[0] = in.free_hand[1] = closed_hand(.8f);
    compare(in, false);
    in.free_hands = false;
    in.rest_hands = 3;
    compare(in, false);
    in.rest_hands = 0;
    in.dying = .5f;
    compare(in, false);
    in.dying = 0.f;
    in.held = HeldItem::Rifle;
    in.aiming = true;
    compare(in, false);
    // A masked conversation over an untracked take owns only its selected arm.
    in.held = HeldItem::None;
    in.aiming = in.first_person = in.action_mirror = false;
    in.action_clip = asset.find_clip("st_wave");
    REQUIRE(in.action_clip >= 0);
    in.layer_clip = id;
    in.layer_time = .5f;
    in.layer_weight = 1.f;
    in.layer_mask = LayerMask::ArmRight;
    compare(in, true, 1);
    in.action_mirror = true;
    in.layer_mask = LayerMask::ArmLeft;
    compare(in, true, 0);
    in.layer_mask = LayerMask::Head;
    compare(in, false);
    REQUIRE(enhanced.init(asset));
    CHECK(enhanced.fingers.empty());
}
