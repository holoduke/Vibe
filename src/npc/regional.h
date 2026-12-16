#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::npc {
// Westbound runway 27. Positions are metres in the home island frame.
// Keep the runway through backtracking and the A connector. The passenger
// stand lies beyond the parallel taxiway, east of the S6 traffic.
struct Regional {
    enum Phase { Away, Approach, Missed, Roll, Turn, Backtrack, Exit, Apron,
                 Stand, Push, LineUp, Depart, Climb };
    Phase phase = Away;
    float t = 0, wait = 20, v = 0, yaw = 0, pitch = 0;
    glm::vec3 p{0};
    unsigned journey = 0;
    static constexpr float pi = 3.14159265f, ground = 66.04f;
    static constexpr float visit = 204;
    bool held() const { return (phase >= Approach && phase <= Apron) || phase == Push ||
                               phase == LineUp || phase == Depart || (phase == Climb && p.y < ground+65); }
    bool stairs() const { return phase == Stand && t > 1 && t < visit-1; }
    bool wheels() const { return p.y < ground+180 && phase != Away; }
    // A circular shuttle route. At the aircraft the right doors face west,
    // at Operations they face east. Both stops have zero velocity.
    float shuttle_angle() const {
        if (phase!=Stand) return 0;
        return pi*(ease((t-34)/19)+ease((t-143)/19));
    }
    glm::vec3 shuttle() const {
        const float a=shuttle_angle();
        return {1331-13*std::cos(a),ground,-509+13*std::sin(a)};
    }
    bool doors() const { return phase==Stand && (t<33 || (t>54 && t<142) || (t>163 && t<200)); }
    bool riding(int i) const {
        const float gap=2.1f*i;
        return phase==Stand && ((t>=3+gap+20/1.35f && t<=55+gap) ||
                               (t>=141-gap && t<=199-gap-20/1.35f));
    }
    struct Rider { glm::vec3 pos; float yaw, speed; bool visible; };
    Rider rider(int i) const {
        if (phase!=Stand) return {{0,0,0},0,0,false};
        const bool terminal=t>=53 && t<143;
        const bool returning=terminal ? t>=100 : t>142;
        const float clock=terminal ? (returning ? 141-t : t-55) : (returning ? 199-t : t-3);
        float s=clock-2.1f*i;
        const float len=terminal ? 4.5f : 20.f;
        const float d=std::clamp(s*1.35f,0.f,len);
        glm::vec3 a,b;
        if (terminal) {
            a={1345.5f,ground,-511.65f}; b={1348.3f,ground,-511.f+1.4f*i};
        } else {
            a={1301.05f,ground+1.45f,-519}; b={1316.5f,ground,-506.35f};
        }
        glm::vec3 c(1303.8f,ground,-519);
        const bool onSteps=!terminal && d<2.75f;
        const glm::vec3 from=terminal||onSteps ? a : c, to=onSteps ? c : b;
        const float u=terminal ? d/len : onSteps ? d/2.75f : (d-2.75f)/(len-2.75f);
        const float facing=std::atan2(to.x-from.x,from.z-to.z);
        return {glm::mix(from,to,u),facing+(returning ? pi : 0),d<len?1.35f:0.f,s>0 && (terminal || d<len)};
    }
    void start(Phase s) { phase=s; t=0; }
    static float ease(float x) { x=std::clamp(x,0.f,1.f); return x*x*(3-2*x); }
    void step(float dt, float hour, bool occupied, bool apronBlocked) {
        while (dt > 0) {
            float h = std::min(dt,.05f);
            dt -= h;
            tick(h,hour,occupied,apronBlocked);
            // Match engine/airfield.h level along the sloped runway.
            if (phase>=Roll && phase<=Depart)
                p.y=ground+.01f*std::clamp(1000-p.x,0.f,900.f);
        }
    }
    void tick(float h, float hour, bool occupied, bool blocked) {
        constexpr float west=-pi*.5f, east=pi*.5f;
        t += h;
        switch (phase) {
        case Away:
            wait -= h;
            if (wait<=0 && hour>=6 && hour<21 && !occupied && !blocked) {
                ++journey;
                p={21380,ground+1053,-330}; v=112; yaw=west; pitch=-.052f;
                start(Approach);
            }
            break;
        case Approach: {
            if (occupied || (blocked && p.x<2400)) { start(Missed); break; }
            v=61+51*ease((p.x-2100)/14500);
            p.x=std::max(1120.f,p.x-v*h);
            const float d=p.x-1120;
            p.y=ground+.052f*d*(d<160 ? d/160 : 1);
            pitch=.055f-.107f*ease(d/220);
            if (d<=0) start(Roll);
            break;
        }
        case Missed:
            pitch=std::min(.15f,pitch+.12f*h);
            v=std::min(120.f,v+3*h); p.x-=v*h;
            p.y=std::max(ground+.01f*std::clamp(1000-p.x,0.f,900.f),p.y+v*std::sin(pitch)*h);
            if (p.x<-19000) { wait=30; start(Away); }
            break;
        case Roll:
            pitch=std::max(0.f,pitch-.025f*h);
            v=std::max(5.f,v-h*3.1f); p.x-=v*h;
            if (v<=5) start(Turn);
            break;
        case Turn: {
            const float a=std::min(pi,t*.5f), prev=std::max(0.f,(t-h)*.5f);
            p.x-=10*(std::sin(a)-std::sin(prev)); p.z=-320-10*std::cos(a); yaw=west-a;
            if (a>=pi) { yaw=east; start(Backtrack); }
            break;
        }
        case Backtrack:
            v=std::min({v+h,14.f,6.f+.35f*(1280-p.x)});
            p.x=std::min(1280.f,p.x+h*v);
            p.z=std::max(-330.f,p.z-h*.75f);
            if (p.x>=1280) start(Exit);
            break;
        case Exit: {
            float a=std::min(east,t*.30f);
            p.x=1280+20*std::sin(a); p.z=-350+20*std::cos(a); yaw=east-a;
            if (a>=east) start(Apron);
            break;
        }
        case Apron:
            if (blocked && p.z < -380) break;
            p.z=std::max(-514.f,p.z-h*std::min(6.f,std::sqrt(3.f*(514+p.z))));
            if (p.z<=-514) start(Stand);
            break;
        case Stand:
            if (t>=visit && !occupied && !blocked) start(Push);
            break;
        case Push: {
            // Reverse, turn nose east, then pull forward onto connector A.
            if (blocked || occupied) { t-=h; break; }
            if (t<=8) { p.z=-514+3*t; break; }
            yaw=std::min(east,(t-8)*.25f);
            p.x=1289+11*std::cos(yaw); p.z=-490+11*std::sin(yaw);
            if (yaw>=east) start(LineUp);
            break;
        }
        case LineUp:
            if (occupied || blocked) break;
            if (yaw<pi) {
                yaw=std::min(pi,yaw+h*.25f);
                p.x=1289-11*std::cos(yaw); p.z=-468-11*std::sin(yaw);
                break;
            }
            if (p.z < -350) { p.z=std::min(-350.f,p.z+5*h); break; }
            yaw=std::min(pi+east,yaw+h*.25f);
            p.x=1280+20*std::cos(yaw-pi); p.z=-350+20*std::sin(yaw-pi);
            if (yaw>=pi+east) { yaw=west; v=5; start(Depart); }
            break;
        case Depart:
            v=std::clamp(v+h*(occupied && v<40 ? -5.f : 3.45f),0.f,65.f);
            p.x-=h*v; pitch=.12f*ease((v-51)/14);
            if (v>=63) start(Climb);
            break;
        case Climb:
            v=std::min(133.f,v+h*2); p.x-=v*h; p.y+=h*v*.13f;
            pitch=.13f;
            if (p.x<-19000) { wait=150; start(Away); }
            break;
        }
    }
};
} // namespace vibe::npc
