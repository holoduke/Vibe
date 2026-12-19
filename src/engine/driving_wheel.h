#pragma once
#include <algorithm>
#include <cmath>

struct GLFWwindow;
namespace vibe::driving_wheel {
struct Sample {
    bool active=false;
    float steer=0, gas=0, brake=0;
};
inline float pedal(float neutral,float value) {
    return std::clamp((std::abs(value-neutral)/20000.f-.025f)/.975f,0.f,1.f);
}
inline float feedback(float previous,float nm,float dt,float gain) {
    if (!std::isfinite(nm) || dt<=0 || dt>.12f) return 0;
    const float target=std::clamp(nm*.065f*gain,-.38f,.38f);
    return previous+std::clamp(target-previous,-dt*3.f,dt*3.f);
}
Sample read(GLFWwindow* window,float nm,float dt);
void release();
} // namespace vibe::driving_wheel
