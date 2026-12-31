#pragma once
// Inertialisation (Bollo, GDC 2018; the spring form of Holden): when playback jumps from one
// motion to another, the difference between what was shown and the new motion - in pose AND
// in rate of change - is carried on as an offset that decays like a critically damped spring.
// Nothing blends two clips; the new motion is followed exactly once the offset has died.
//
// Rotations are handled as rotation vectors of the difference quaternion taken the short way
// round, so the q / -q double cover cannot cause a spin. Translations (the hips) likewise as
// plain vector offsets. The character's root is not touched: the controller owns it.
#include "anim/types.h"

namespace vibe::anim {

class Inertializer {
public:
    void reset(int joints);
    // Restrict a fast release to the arm chains of an interrupted action.
    void release_arm(int upper,int lower,int wrist);
    // Playback is about to continue from `dst` instead of what apply() last produced.
    // `dst_next` is the new motion `dst_dt` seconds later (its rate of change).
    // elapsed is the time from the previous output to dst. Pass zero when dst is at the cut.
    void transition(std::span<const Transform> dst, std::span<const Transform> dst_next, float dst_dt, float elapsed = 0.f);
    // The same motion goes on, only drawn differently from now (a level of detail that adds or drops a
    // layer): what was shown is carried over as an offset with NO rate of its own - the motion's own
    // speed is already in the new pose, and carrying it again would overshoot.
    void transition_still(std::span<const Transform> dst);
    // THE ROOT CARRIED IN ITS CHILDREN (2026-12-02). The root (joint 0) is the controller's and is never
    // offset; but when a transition changes it - one clip's travel for another's, or the character's frame
    // moved under it (rebase) - the hips jumped with it. `joints` (the root's children) take that jump into
    // their own offsets: what was shown of them is measured from the NEW root.
    void set_fold(std::vector<int> joints) { fold_ = std::move(joints); }
    // FOLLOW THROUGH (2026-12-23, the owner: "improve animations and transitions, improve our core system"). One half-life for the whole
    // body made every joint arrive at the same moment: a change of motion read as a switch being thrown. `lag` (per joint, 1 = the
    // half-life as given): the legs and hips lead, the trunk comes after them, the arms, the hands and the head last. A joint with lag
    // also takes longer the further it has to go: up to kFarLag times over from half a radian to a radian and a half.
    void set_lag(std::vector<float> lag) { lag_ = std::move(lag); }
    static constexpr float kFarLag = 1.6f;
    // The character's frame moved: `s` is the old frame in the new one. What was shown is kept where it was.
    void rebase(const Transform& s);
    // Something laid over the last pose after apply() (a warp of the hips) is gone from the new one: carried too.
    void add_offset(size_t joint, glm::vec3 t) { if (joint < tx_.size()) tx_[joint] += t; }
    // out = the source pose plus what is left of the offsets, which decay by dt.
    void apply(std::span<const Transform> src, float dt, float halflife, std::span<Transform> out);
    // What apply() produced last, as seen from a new root: a pose to come out of (a dance begun: character_animator.cpp action()). False: nothing was shown yet.
    bool  shown_from(const Transform& root, std::vector<Transform>& out) const {
        if (!have_) return false;
        out.resize(last_.size()); if (!out.empty()) out[0] = root;
        for (size_t j = 1; j < out.size(); ++j) out[j] = shown(last_, j, root);
        return true;
    }
    bool  active() const { return energy_ > 1e-5f; }
    float energy() const { return energy_; }           // sum of offset magnitudes (rad + m), for debug views

private:
    std::vector<glm::vec3> rx_, rv_, tx_, tv_;         // rotation / translation offsets and their rates
    std::vector<Transform> last_, prev_;               // what apply() produced last and the time before
    std::vector<int> fold_;                            // the root's children (set_fold)
    bool folds(size_t j) const;
    Transform shown(const std::vector<Transform>& p, size_t j, const Transform& root) const;      // p[j] as seen from `root`
    float last_dt_ = 0.0f;
    int   have_ = 0;                                   // how many outputs exist (0, 1, 2+)
    std::vector<unsigned char> release_;
    std::vector<float> lag_, far_;                     // set_lag; and how much longer this transition takes for each joint
    void measure();                                    // far_ from the offsets a transition begins with
    float energy_ = 0.0f;
};

}  // namespace vibe::anim
