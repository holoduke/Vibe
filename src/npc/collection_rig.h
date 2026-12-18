#pragma once
#include "npc/collection.h"
#include <glm/gtc/matrix_transform.hpp>

namespace vibe::npc::collection {

enum Joint {
    Body, Hatch, Press, Load, FlashA, FlashB, Carriage, Ram, Reach, Wrist, JawA, JawB,
    BinBody, Lid, Bag, JointCount
};
inline const char* const names[]={"body","hatch","press","load","flashA","flashB","carriage",
                                  "ram","reach","wrist","jawA","jawB","bin","lid","bag"};
static_assert(sizeof(names)/sizeof(*names)==JointCount);

using Xform=glm::mat4;
inline Xform move(P p) { return glm::translate(Xform(1),p); }
inline Xform turn(float a, P axis) { return glm::rotate(Xform(1),a,axis); }
inline Xform pivot(P p,float a,P axis) { return move(p)*turn(a,axis)*move(-p); }
inline Xform standing(const Bin& b) { return move(b.at)*turn(-b.yaw,{0,1,0}); }
inline float ease(float a,float b,float t) { return glm::smoothstep(a,b,t); }

struct Rig {
    std::array<Xform,JointCount> xf;
    // The wrist, jaws, bin and hinge share ONE grip frame. Use the actual
    // sprung chassis transform for the lift and the pavement for both landings.
    void truck(const Truck& truck, const Xform& chassis, int id=0) {
        const auto& p=truck.pose;
        float t=p.cycle, drop=p.unload;
        xf[Body]=xf[FlashA]=xf[FlashB]=chassis;
        float door=ease(.03f,.25f,drop)-ease(.74f,.99f,drop);
        xf[Hatch]=chassis*pivot({0,3.03f,3.42f},-1.94f*door,{1,0,0});
        float pack=ease(.51f,.67f,t)-ease(.71f,.94f,t);
        float out=ease(.26f,.64f,drop)-ease(.65f,.87f,drop);
        xf[Press]=chassis*move({0,0,.98f*pack+2.10f*out});
        float fill=float(p.collected)/float(truck.route.bins.size());
        // The pack slides off the sill, drops onto the apron and stays
        // against the waste pile when the vehicle pulls away.
        float spill=ease(.31f,.752f,drop);
        float fall=std::clamp((drop-.495f)/.22f,0.f,1.f);
        float bounce=drop>.715f?.11f*std::abs(std::sin(47.f*(drop-.715f)))*std::exp(-15.f*(drop-.715f)):0;
        Xform bed=chassis;
        if(truck.elapsed>truck.route.unloadAt+.715f*unloadTime) {
            auto bay=truck.route.sample(truck.route.unloadAt);
            bed=move(bay.at)*turn(-bay.yaw,{0,1,0});
            spill=fall=1;
        }
        xf[Load]=bed*move({(id?1.14f:-1.14f)*ease(.05f,1.f,fall),-.32f*(1-fill)-1.59f*fall*fall+bounce,2.77f*spill})*
                 pivot({0,1.66f,2.77f},-.22f*std::sin(fall*pi),{1,0,0});
        const P grip{0,.56f,0}, rest{1.13f,1.52f,armZ};
        float extend=ease(.015f,.16f,t)-ease(.851f,.99f,t);
        float close=ease(.16f,.217f,t)-ease(.80f,.85f,t);
        float lift=ease(.22f,.45f,t)-ease(.59f,.80f,t);
        float over=ease(.365f,.476f,t)-ease(.554f,.665f,t);
        float shake=std::sin((t-.496f)*pi*51)*.087f*(ease(.488f,.507f,t)-ease(.551f,.58f,t));
        float angle=2.61f*(ease(.396f,.492f,t)-ease(.557f,.658f,t))+shake;
        Xform dock(1);
        P target=rest;
        if(p.bin>=0) {
            dock=standing(truck.route.bins[size_t(p.bin)]);
            target=P(glm::inverse(chassis)*dock*glm::vec4(grip,1));
        }
        P pickup=glm::mix(rest,target,extend);
        P tip=glm::mix(pickup,P(2.07f,4.07f,armZ),lift);
        tip.x=glm::mix(tip.x,.55f,over);
        const P anchor{1.322f,tip.y,armZ};
        xf[Carriage]=chassis*move(anchor);
        xf[Ram]=chassis*move({anchor.x,std::min(1.1f,tip.y),anchor.z})*
                glm::scale(Xform(1),P(1,std::max(.03f,std::abs(tip.y-1.1f)),1));
        // Two sliding sleeves. A positive scale preserves winding on either side of the mast.
        xf[Reach]=chassis*move({std::min(tip.x,anchor.x),tip.y,anchor.z})*
                  glm::scale(Xform(1),P(std::max(.02f,std::abs(tip.x-anchor.x)),1,1));
        const Xform wrist=chassis*move(tip)*turn(angle,{0,0,1});
        xf[Wrist]=wrist;
        float spread=.159f*(1-close);
        xf[JawA]=wrist*move({0,0,spread});
        xf[JawB]=wrist*move({0,0,-spread});
        if(p.bin<0) return;
        // Blend out the small suspension tilt only at the two ends of the stroke.
        Xform carried=wrist*move(-grip);
        float level=ease(0.f,.18f,lift);
        xf[BinBody]=dock*(1-level)+carried*level;
        float lid=.105f*(1.f-ease(.41f,.49f,t))+1.86f*(ease(.435f,.505f,t)-ease(.61f,.707f,t));
        if(t>.707f) lid+=.21f*std::abs(std::sin(83.f*(t-.707f)))*std::exp(-27.f*(t-.707f));
        xf[Lid]=xf[BinBody]*pivot({.309f,.982f,0},-lid,{0,0,1});
        xf[Bag]=xf[BinBody]*move({0,.733f,0});
        if(t>.481f) {
            // Clear the rim as the lid swings open and fall into the hopper.
            float f=std::clamp((t-.481f)/.077f,0.f,1.f);
            P bag=glm::mix(P(xf[Bag][3]),P(chassis*glm::vec4(0,2.01f,armZ,1)),f*f);
            bag+=P(chassis*glm::vec4(-.34f,0,0,0))*(4*f*(1-f));
            xf[Bag]=move(bag)*turn(3.9f*f,{1,0,0});
        }
    }
};
} // namespace vibe::npc::collection
