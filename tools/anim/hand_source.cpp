// Feed the offline hand tools exactly the poses sampled by the game. stdout is a text stream
// for handprior.py (list/body) or handhold.py (grip). No Python or model in the game.
#include "anim/character_animator.h"
#include "anim/finger_tracks.h"
#include "anim/pistol_hold.h"
#include "game/player.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

using namespace vibe::anim;

namespace {
void transform(const glm::mat4& m) {
    const glm::quat q = glm::normalize(glm::quat_cast(m));
    std::cout << ' ' << m[3].x << ' ' << m[3].y << ' ' << m[3].z
              << ' ' << q.x << ' ' << q.y << ' ' << q.z << ' ' << q.w;
}

// Sample a cooked take including its root travel. One more sample than intervals, even for
// loops, so a track's last key is at exactly the duration in the clip header.
bool body(const AnimAsset& asset, std::span<char*> names, std::string& why) {
    const auto rt = create_runtime(asset, &why);
    if (!rt || !rt->rig().complete()) return false;
    auto ctx = rt->create_context(1);
    std::vector<Transform> local(asset.skeleton.size());
    std::vector<glm::mat4> model(local.size());
    std::cout << asset.skeleton.rig_id() << '\n';
    for (int j = int(Role::Hips); j < int(Role::Count); ++j) {
        const auto v = asset.skeleton.rest_pos[rt->rig()[Role(j)]];
        std::cout << role_name(Role(j)) << ' ' << v.x << ' ' << v.y << ' ' << v.z << '\n';
    }
    for (const char* name : names) {
        const auto id = rt->find_clip(name);
        if (id == kNoClip) { why = "missing clip " + std::string(name); return false; }
        const auto& c = rt->clip(id);
        if (!(c.duration >= 0.033f && c.duration <= 600.0f)) { why = "invalid clip length"; return false; }
        const int steps = std::max(1, int(std::lround(30.0f * c.duration)));
        std::cout << c.name << ' ' << c.duration << ' ' << c.loop << ' ' << steps + 1 << ' '
                  << FingerTracks::take_id(asset.clip_blobs[id]) << '\n';
        for (int i = 0; i <= steps; ++i) {
            const float t = std::min(c.duration * float(i) / float(steps), std::nextafter(c.duration, 0.f));
            rt->sample(*ctx, 0, id, t, local);
            rt->local_to_model(*ctx, local, model);
            for (int j = int(Role::Hips); j < int(Role::Count); ++j) transform(model[rt->rig()[Role(j)]]);
            std::cout << '\n';
        }
    }
    return true;
}

// The unbent hand at the actual aimed wrist, then the current grip, in the item's local frame.
bool grip(const AnimAsset& asset, std::span<char*> args, std::string& why) {
    if (args.empty()) return false;
    AnimationSet set;
    if (!set.init(asset, &why)) return false;
    CharacterAnimator a(set);
    if (std::string_view(args[0]) == "pistol") a.weapon = pistol::def();
    else if (args.size() == 5) {
        a.weapon.grip_l = {std::stof(args[1]), std::stof(args[2]), std::stof(args[3])};
        a.weapon.fore_r = std::stof(args[4]);
    } else { why = "expected pistol or rifle x y z radius"; return false; }
    CharacterAnimationInput in;
    in.dt = 1.f / 60.f;
    in.held = HeldItem::Rifle;
    in.stand_eye_height = vibe::game::Player::kBodyEyeHeight;
    in.eye_local = {0, in.stand_eye_height, -0.11f / vibe::game::Player::kBodyScale};
    in.first_person = false;
    in.aiming = in.sight_aim = in.has_aim_point = true;
    in.aim_point = in.eye_local + glm::vec3(0, 0, -30);
    for (int k = 0; k < 90; ++k) a.update(in);
    const auto& sk = asset.skeleton;
    const auto frame = glm::inverse(a.weapon_frame());
    std::cout << sk.scale << '\n';
    for (const char* side : {"LeftHand", "RightHand"}) {
        const int wrist = sk.find(side);
        if (wrist < 0) return false;
        for (int j = 0; j < sk.size(); ++j) if (sk.names[j].starts_with(side)) {
            const auto open = frame * a.model()[wrist];
            glm::mat4 m = open;
            m[3] = open * glm::vec4(sk.rest_pos[j] - sk.rest_pos[wrist], 1.f);
            std::cout << sk.names[j];
            transform(m);
            transform(frame * a.model()[j]);
            std::cout << '\n';
        }
    }
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: vibe_hand_source FILE.qanim scale | list | body NAME... | grip pistol | grip rifle X Y Z R\n";
        return 2;
    }
    std::cout << std::setprecision(9);
    AnimAsset asset;
    std::string why;
    if (asset.load(argv[1], &why)) {
        const std::string_view mode = argv[2];
        const std::span<char*> args(argv + 3, size_t(argc - 3));
        if (mode == "scale") {
            std::cout << asset.skeleton.scale << '\n';
            return 0;
        }
        if (mode == "list") {
            for (const auto& c : asset.clips)
                std::cout << c.name << ' ' << c.duration << ' ' << c.loop << ' ' << c.tags << '\n';
            return 0;
        }
        try {
            if (mode == "body" && !args.empty() && body(asset, args, why)) return 0;
            if (mode == "grip" && grip(asset, args, why)) return 0;
        } catch (const std::exception& e) { why = e.what(); }
    }
    std::cerr << argv[1] << ": " << (why.empty() ? "invalid mode, arguments or rig" : why) << '\n';
    return 1;
}
