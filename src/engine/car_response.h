#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::car_response {

struct SteeringInput {
    float value;
    bool analog;
};

// Remove stick drift without a step at the edge of the dead zone.
inline float stick(float x) {
    const float t=std::clamp((std::abs(x)-.05f)/.95f,0.f,1.f);
    return std::copysign(t*(.67f+.33f*t*t),x);
}

inline float hold(float previous,float input,float dt) {
    if (std::abs(input)<=.5f) return 0;
    const float t=previous*input>0 ? std::abs(previous):0.f;
    return std::copysign(std::min(1.4f,t+std::max(dt,0.f)),input);
}

// A frame can cover several physics steps. Use the mean angle while
// the tyres are loaded, and the final angle to start the next frame.
struct RackMotion { float end, mean; };
inline RackMotion rack_motion(float current,float target,float speed,float slip,float dt,float rate_scale=1.f) {
    dt=std::clamp(dt,0.f,.06f);
    if (dt==0 || current==target) return {current,current};
    const float interval=dt;
    float area=0;
    const float fast=glm::smoothstep(4.f,32.f,speed);
    const float catch_slide=glm::smoothstep(.07f,.32f,std::abs(slip))*glm::smoothstep(3.f,10.f,speed);
    const float rate=3.65f/(1.f+speed/23.f)*rate_scale;
    const float back=rate*(1.72f+.34f*fast);
    if (current*target<0) {
        const float to_center=std::abs(current)/back;
        if (to_center>=dt) {
            const float end=current-std::copysign(back*dt,current);
            return {end,.5f*(current+end)};
        }
        area=.5f*current*to_center;
        dt-=to_center;
        current=0;
    }
    const float assist=target*slip>0 ? .50f*catch_slide:0.f;
    const float outward=rate*(1.f+assist-.18f*fast*(1.f-std::abs(target)));
    const float velocity=std::abs(target)<std::abs(current) ? back:outward;
    const float step=dt*velocity;
    const float end=current+std::clamp(target-current,-step,step);
    const float moving=std::min(dt,std::abs(target-current)/velocity);
    area+=.5f*(current+end)*moving+end*(dt-moving);
    return {end,area/interval};
}
inline float rack(float current,float target,float speed,float slip,float dt) {
    return rack_motion(current,target,speed,slip,dt).end;
}

// Partial Ackermann at parking speeds, fading towards parallel steer
// as lateral slip takes over. Positive rotation turns towards -X.
inline float front_angle(float steer,float x,float wheelbase,float speed) {
    if (steer==0 || speed>=15.f) return steer;
    const float ratio=x/std::max(.8f,wheelbase);
    const float ideal=std::atan2(std::sin(steer),std::max(.25f,std::cos(steer)+ratio*std::sin(steer)));
    return steer+.74f*(1.f-glm::smoothstep(3.f,15.f,speed))*std::clamp(ideal-steer,-.17f,.17f);
}

// Rubber bumper recovery fades when the rails yield. No rebound on a
// static overlap, a trapped panel, or motion already separating.
inline float contact_response(float response,float closing,float depth,float stroke,float slip,bool trapped,bool guard) {
    if (trapped || closing<=0 || depth<=0) return response;
    const float low=glm::smoothstep(.25f,1.3f,closing)*(1.f-glm::smoothstep(3.f,10.f,closing));
    const float elastic=low*glm::smoothstep(.002f,.012f,depth)*(1.f-glm::smoothstep(.65f,1.1f,depth/stroke));
    const float square=1.f-glm::smoothstep(.3f,2.f,slip/closing);
    return glm::mix(response,guard ? 1.08f:1.19f,elastic*square);
}

// The first part of the closing travel is taken up by rubber. As it
// bottoms against the rim, more load passes through to the suspension.
// Two tyres in series have the combined sidewall travel. Never remove
// more than the normal closing velocity in this step.
inline float tyre_impulse(float h,float depth,float radius,float closing,float inv,float limit) {
    if (depth<=0 || radius<=0 || closing<=0 || inv<=0 || limit<=0 || h<=0) return 0;
    const float rim=glm::smoothstep(.15f,.35f,depth/radius);
    const float response=std::min(1.f,h*(75.f+500.f*glm::smoothstep(0.f,.10f,depth)));
    return std::min(h*limit*(1.f+.80f*rim),response*closing/inv);
}

// Spin is positive for forward travel, i.e. about the negative axle.
// At a tread contact use the tyre radius. On the flat sidewall use the
// actual distance of the contact from the hub (zero at its centre).
inline glm::vec3 tread_arm(glm::vec3 axle, glm::vec3 normal, glm::vec3 offset, float radius) {
    glm::vec3 radial = normal - axle*glm::dot(normal,axle);
    const float r = glm::length(radial);
    if (r > .001f) return glm::cross(radial,axle)*(radius/r);
    const auto arm = glm::cross(offset,axle);
    return arm*std::min(1.f,radius/std::max(.0001f,glm::length(arm)));
}

struct TreadImpulse {
    glm::vec3 impulse{0};
    float spin_a=0, spin_b=0, slip=0, work=0;
};

// One tangential impulse acts on the mounts and both rotating patches.
// Including wheel inertia in the effective mass prevents the friction
// impulse from reversing slip and injecting energy at light, free hubs.
inline TreadImpulse rub_treads(glm::vec3 relative, glm::vec3 normal, float inv_mass, float normal_impulse,
                               glm::vec3 arm_a, float spin_a, float inv_ia,
                               glm::vec3 arm_b, float spin_b, float inv_ib) {
    TreadImpulse out;
    const auto rel = relative + spin_a*arm_a - spin_b*arm_b;
    const auto slide = rel - normal*glm::dot(normal,rel);
    out.slip = glm::length(slide);
    if (out.slip < 1.e-5f || normal_impulse <= 0.f || inv_mass <= 0.f) return out;
    const auto direction = slide/out.slip;
    const float a = glm::dot(arm_a,direction), b = glm::dot(arm_b,direction);
    const float inverse = inv_mass + a*a*inv_ia + b*b*inv_ib;
    const float friction = glm::mix(.60f,.39f,glm::smoothstep(1.f,9.f,out.slip));
    const float j = std::min(friction*normal_impulse, out.slip/inverse);
    out.impulse = direction*j;
    out.spin_a = -j*a*inv_ia;
    out.spin_b =  j*b*inv_ib;
    out.work = j*(out.slip-.5f*j*inverse);
    return out;
}

// Fraction of peak torque absorbed by the engine on overrun. Close the
// throttle progressively and let the idle regulator take over at low rpm.
inline float overrun(float throttle,float rpm,float idle,float top) {
    const float closed=1.f-glm::smoothstep(0.f,.10f,throttle);
    const float engaged=glm::smoothstep(idle,idle+std::max(100.f,.15f*idle),rpm);
    return .15f*closed*engaged*std::clamp(rpm/std::max(1.f,top),0.f,1.f);
}

// A plate differential transfers angular impulse from the faster shaft
// to the slower one. Preload acts even with the clutch open. The ramps
// add clamping force under power and a smaller amount on overrun.
inline float diff_impulse(float dt,float delta_speed,float inv_inertia,
                          float preload,float bias_ratio,float axle_torque,bool overrun) {
    if (dt<=0 || inv_inertia<=0) return 0;
    const float ratio=std::max(1.f,bias_ratio);
    const float bias=(ratio-1.f)/(ratio+1.f);
    const float ramp=glm::smoothstep(.5f,6.f,std::abs(delta_speed))*(overrun ? .32f:1.f);
    const float capacity=dt*(std::max(0.f,preload)+.5f*bias*std::abs(axle_torque)*ramp);
    // Never lock past equal shaft speeds, including on an unloaded wheel.
    return std::clamp(delta_speed/inv_inertia,-capacity,capacity);
}

inline float friction(float slip,float depth,bool guard) {
    const float scrape=glm::smoothstep(.8f,7.f,slip);
    const float interlock=glm::smoothstep(.012f,.04f,depth);
    return .25f-.09f*scrape*(1.f-interlock)+.045f*interlock*(guard?.5f:1.f);
}
}
