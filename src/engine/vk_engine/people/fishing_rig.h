#pragma once
#include "sports_pose.h"

namespace vibe::sports_pose {
// A bent rod, loose line and bobber all follow the fitted hand, including
// the previous frame for motion vectors. Coordinates are local to the deck.
struct FishingRig {
    vec3 shaft[5],line[4],handle,knob;
    mat4 bobber{1},fish{1};
    bool caught=false;
    explicit FishingRig(const Gear& g) {
        const float t=g.fishing_time;
        const bool spin=g.style==sp::spinning;
        auto ramp=[t](float a,float b){return sp::smooth((t-a)/(b-a));};
        const auto& hand=g.hand[1];
        float force=.07f+.57f*pulse(t,3.21f,3.55f,3.9f)+.6f*pulse(t,18.22f,18.62f,19.5f)+
            ramp(18.6f,19.52f)*(1-ramp(26.9f,28.22f))*(.42f+.18f*std::cos(t*4.25f));
        shaft[0]=vec3(hand*glm::vec4(0,.1f,0,1));
        for (int i=0;i<4;++i) {
            const float f=float(i+1)*.25f;
            float bend=force*f*f;
            shaft[i+1]=shaft[i]+.525f*(vec3(hand[1])*std::cos(bend)-vec3(hand[2])*std::sin(bend));
        }
        handle=vec3(hand*glm::vec4(-.088f,-.04f,-.103f,1));
        knob=vec3(hand*glm::vec4(reel_knob(t),1));
        // Release at the forward stop. Cast to the surface, then draw the
        // float back across the water under tension before the final lift.
        constexpr float water=-1.2f;
        const float fly=glm::clamp((t-3.76f)/1.20f,0.f,1.f);
        float nibble=pulse(t,15.9f,17.92f,18.32f);
        float play=ramp(18.22f,19.4f)*(1-ramp(24.2f,26.35f));
        float pull=.22f*ramp(12.8f,15.9f)+.78f*ramp(19.2f,26.23f);
        const float reach=spin?11.8f:9.4f;
        vec3 pool{(spin?.37f:-.5f)+play*.98f*std::sin(t*2.35f),
                  water+.014f+.018f*std::sin(t*tau)-nibble*(.059f+.066f*std::sin(t*15.f)),
                  -reach+pull*(reach-2.52f)+.35f*play*std::sin(t*4.25f)};
        const auto& tip=shaft[4];
        vec3 free=tip+vec3(.11f*std::sin(t*tau/3.f),-1.f,.10f*std::cos(t*tau/3.f));
        float air=ramp(26.3f,27.76f)*(1-ramp(28.24f,29.88f));
        vec3 landed=glm::mix(pool,free,ramp(26.3f,27.76f));
        vec3 p=glm::mix(free,landed,fly);
        p.y+=4.f*fly*(1.f-fly)*1.76f;
        bobber=placed(turn(.12f*std::sin(t*tau),0,.19f*play),p);
        line[0]=tip;
        line[3]=p;
        for (int j=1;j<=2;++j) {
            float u=float(j)/3;
            line[j]=glm::mix(tip,p,u);
            line[j].y-=.16f*fly*(1.f-play)*(1-ramp(25,27));
        }
        // The fish breaks the surface twice, then slips free on the lift.
        float jump=pulse(t,20.33f,20.67f,21.03f)+pulse(t,23.18f,23.50f,23.84f);
        vec3 trout=p-vec3(0,.09f,0);
        trout.y+=.49f*jump;
        float fall=ramp(28.14f,28.94f);
        trout.y=glm::mix(trout.y,water-.25f,fall*fall);
        trout.z-=.64f*fall;
        caught=(jump>.14f || air>0) && trout.y>water;
        fish=placed(turn(.31f*std::cos(t*23.f)+2.9f*fall,.73f*std::sin(t*14.f),.5f*std::sin(t*18.f)),trout);
    }
    static mat4 span(vec3 a,vec3 b,float r) {
        auto y=b-a;
        mat3 basis=frame(y,std::abs(y.z)<.85f*glm::length(y)?vec3(0,0,1):vec3(1,0,0));
        return placed(mat3(basis[0]*r,y,basis[2]*r),a);
    }
};

} // namespace vibe::sports_pose
