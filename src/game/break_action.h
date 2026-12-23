#pragma once
// Rook side-by-side. Model coordinates (metres) are relative to the trigger palm.
// Left and right chambers use the same moving frame for the hand targets and the GLB.
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::rook {
inline constexpr float seconds = 1.76f;
inline constexpr float unlock = .105f, eject = .235f, grab = .395f, align = .555f, seat = .65f, lock = .865f;
inline constexpr int pellets = 12;
inline constexpr float cone = .067f;
inline constexpr float reach_m = 72.f;      // how far a pellet flies
inline constexpr glm::vec3 origin{.165f,-.300f,-.120f};
inline constexpr glm::vec3 hinge{0,.041f,-.157f};
inline constexpr glm::vec3 mouth{0,.072f,-.116f};
inline constexpr glm::vec3 muzzle = origin + glm::vec3(0,.072f,-.62f);
inline constexpr glm::vec3 lever{0,.086f,-.093f};

inline float ease(float a,float b,float u) {
    const float t = std::clamp((u-a)/(b-a),0.f,1.f);
    return t*t*t*(10.f + t*(6.f*t-15.f));
}
inline float opened(float u) {
    return ease(.085f,eject,u) + .035f*(ease(.18f,.222f,u)-ease(.222f,.28f,u))
        - ease(.725f,lock,u) - .018f*(ease(.84f,lock,u)-ease(lock,.915f,u));
}
inline glm::mat4 pivot(glm::vec3 p,float angle,glm::vec3 axis) {
    return glm::translate(glm::rotate(glm::translate(glm::mat4(1),p),angle,axis),-p);
}
inline glm::mat4 barrels(float u) { return pivot(hinge, -.805f*opened(u),{1,0,0}); }
inline glm::mat4 key(float u) {
    return pivot(lever,.46f*(ease(.04f,unlock,u)-ease(.824f,.888f,u)),{0,1,0});
}
inline glm::vec3 socket(float u,int side,float lift=0.f) {
    return glm::vec3(barrels(u)*glm::vec4(mouth+glm::vec3(.015f*side,0,lift),1));
}
// The left palm follows the fore-end as the gun breaks, sweeps down to
// the belt, then brings the pair over the breech and presses both rims home.
inline glm::vec3 hand(float u,glm::vec3 fore,glm::vec3 belt) {
    const glm::vec3 hold = glm::vec3(barrels(u)*glm::vec4(fore,1));
    const glm::vec3 press = socket(u,0,.026f)+glm::vec3(-.017f,.008f,0);
    const glm::vec3 present = socket(u,0,.112f)+glm::vec3(-.017f,.008f,0);
    if (u < grab) {
        float t=ease(.17f,grab,u);
        return glm::mix(hold,belt,t)+glm::vec3(-.085f,0,0)*(4*t*(1-t));
    }
    if (u < align) {
        float t=ease(grab,align,u);
        return glm::mix(belt,present,t)+glm::vec3(-.15f,.14f,-.04f)*(4*t*(1-t));
    }
    if (u < seat) return glm::mix(present,press,ease(align,seat,u));
    float t=ease(seat,.81f,u);
    return glm::mix(press,hold,t)+glm::vec3(-.105f,.02f,-.02f)*(4*t*(1-t));
}
inline glm::vec3 shell_base(float u,int side,glm::vec3 palm) {
    if (u < eject) return socket(u,side,.016f*ease(.175f,eject,u));
    if (u < seat) {
        return palm + glm::vec3(.017f,-.008f,0) +
            glm::mat3(barrels(u))*glm::vec3(.015f*side,0,-.026f);
    }
    return socket(u,side);
}
// A spiral spreads the pellets around a dense core. The two barrels
// share a single recoil event. Each pellet follows its own physics path.
inline glm::vec3 direction(glm::vec3 forward, int i, float phase) {
    const glm::vec3 axis = std::abs(forward.y)<.98f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
    const glm::vec3 right = glm::normalize(glm::cross(forward,axis));
    const float a = phase + 2.39996323f*i;
    const float r = cone*std::pow((i+.35f)/float(pellets),.70f);
    return glm::normalize(forward + r*(std::cos(a)*right + std::sin(a)*glm::cross(right,forward)));
}
} // namespace vibe::rook
