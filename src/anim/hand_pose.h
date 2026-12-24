#pragma once
// ONE HAND'S FINGERS (docs/animation/hands.md). Every finger has its own bend: a hand whose four fingers all bend alike is a mitten.
//   curl[finger][joint]: radians each joint is bent towards the palm - index, middle, ring, pinky; knuckle, middle joint, tip
//   spread[finger]:      radians the finger is fanned away from the middle finger's line (the middle finger's own: towards the index)
//   thumb:               [0] swung across the palm, [1] bent at its base, [2] at its outer joints
namespace vibe::anim {
struct HandPose {
    float curl[4][3];
    float spread[4];
    float thumb[3];
    float touch[4]{};      // where the thumb's end is taken (0..1 each, together at most 1): the first finger's tip, the middle finger's, over a closed fist, beside the hand
};
inline HandPose mix(const HandPose& a, const HandPose& b, float k) {
    HandPose r;
    for (int f = 0; f < 4; ++f) { for (int j = 0; j < 3; ++j) r.curl[f][j] = a.curl[f][j] + (b.curl[f][j] - a.curl[f][j]) * k; r.spread[f] = a.spread[f] + (b.spread[f] - a.spread[f]) * k; }
    for (int j = 0; j < 4; ++j) r.touch[j] = a.touch[j] + (b.touch[j] - a.touch[j]) * k;
    for (int j = 0; j < 3; ++j) r.thumb[j] = a.thumb[j] + (b.thumb[j] - a.thumb[j]) * k;
    return r;
}
}  // namespace vibe::anim
