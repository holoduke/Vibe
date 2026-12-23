#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace vibe::cage_car {
// A buckled rim runs out of true once per revolution. The bent wheel
// rotates about the axle, so the apparent camber and toe are a quarter
// turn apart. A shallow radial dent shortens the rolling lever as well.
struct Runout {
    float loss=0,arm=0,toe=0,camber=0;
    static float tilt(float rim) { return .048f*rim; }
    static float severity(float bend) { return glm::smoothstep(.15f,.88f,bend); }
    static float from_bend(glm::vec3 hub) { return severity(glm::length(hub)); }
    static Runout sample(float roll,float radius,float rim) {
        if (rim<=0) return {};
        const float s=std::sin(roll),c=std::cos(roll);
        const float a=std::min(.009f,.022f*radius)*rim;
        // Positive spin decreases the drawn roll angle. The derivative
        // of the lost radius with respect to forward rotation is both
        // the additional suspension travel per radian and the moment
        // arm of the road reaction about the axle.
        return {a*(1.f-c),-a*s,-tilt(rim)*s,-tilt(rim)*c};
    }
    // Wheel-to-wheel and wheel-to-body contacts use the axle as drawn.
    // The rim wobbles inside the steered upright. Static alignment acts
    // on the whole assembly in body space, around the hub centre.
    static glm::vec3 contact_axis(float steer,float cant,float roll,float rim,float toe,float camber) {
        const glm::vec3 up(0,1,0),back(0,0,1);
        auto m=glm::mat4(1);
        if (toe!=0) m=glm::rotate(m,-toe,up);
        if (camber!=0) m=glm::rotate(m,-camber,back);
        if (steer!=0) m=glm::rotate(m,steer,up);
        if (cant!=0) m=glm::rotate(m,cant,back);
        if (rim>0) m=pose(m,roll,rim);
        return glm::vec3(m[0]);
    }
    static glm::mat4 pose(glm::mat4 axle,float roll,float rim) {
        const auto m=glm::rotate(axle,roll,glm::vec3(1,0,0));
        return rim>0 ? glm::rotate(m,tilt(rim),glm::vec3(0,0,1)):m;
    }
};
}
