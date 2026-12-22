#pragma once
#include "engine/car_engine_damage.h"
#include "engine/car_inner_parts.h"
#include "engine/car_structure.h"
#include "game/level.h"

namespace vibe::car_underbody {

inline constexpr char frame[]="s_underframe";
inline constexpr char steel[]="s_understeel";

// Sample the actual skin between the axles. The interior floor is higher,
// and the bottom of the collision box can be higher or lower. A lip on a
// bumper must not determine how far the whole assembly hangs down.
inline float deck(const std::vector<game::MeshGroup>& body,float z,float fallback) {
    float y=1.e6f;
    for (const auto& g:body) {
        const auto& m=g.mesh;
        for (size_t i=0;i+2<m.idx.size();i+=3) {
            const auto& a=m.verts[m.idx[i]].p;
            const auto& b=m.verts[m.idx[i+1]].p;
            const auto& c=m.verts[m.idx[i+2]].p;
            if (z<std::min({a.z,b.z,c.z}) || z>std::max({a.z,b.z,c.z})) continue;
            const auto ab=b-a, ac=c-a;
            const float det=ab.x*ac.z-ab.z*ac.x;
            if (std::abs(det)<1.e-7f) continue;
            const float u=(-a.x*ac.z-(z-a.z)*ac.x)/det;
            const float v=((z-a.z)*ab.x+a.x*ab.z)/det;
            if (u>=-1.e-5f && v>=-1.e-5f && u+v<=1.00001f)
                y=std::min(y,a.y+ab.y*u+ac.y*v);
        }
    }
    return y<1.3f ? y:fallback;
}

struct Parts {
    car_inner::Mesh structure, metal;
};

inline Parts build(const car_damage::Shape& s,float width,float rear_width,float y,
                   car_structure::Layout layout,float front_drive) {
    Parts parts;
    auto& dark=parts.structure;
    auto& silver=parts.metal;
    const float f=s.wheel[0].z, r=s.wheel[2].z, span=r-f;
    if (span<1.5f || s.wheel_r<=0 || s.hull_x<.35f || y<.05f) return parts;
    const bool roller=layout.model=="roller";
    const bool formula=layout.model=="apex8";
    const bool race=formula || layout.model=="comet27";
    const bool heavy=s.wheel_r>.45f;
    // Keep out of the swept tyre envelopes at both axles, even with
    // wider rear tyres. The roller has a single full-width drum.
    const float clear=std::min(std::abs(s.wheel[0].x)-.5f*width,
                               std::abs(s.wheel[2].x)-.5f*std::max(width,rear_width));
    const float w=roller ? .37f:std::min(.67f*s.hull_x,clear-.10f);
    if (w<.23f) return parts;
    const float mid=.5f*(r+f);
    const float depth=std::clamp(.24f*y,.018f,heavy ? .145f:.075f);
    const float low=y-depth;
    const auto bar=[](car_inner::Mesh& m,glm::vec3 a,glm::vec3 b,float radius) {
        car_inner::tube(m,1,radius,[&](float t){return a+t*(b-a);});
    };
    // A folded housing with bevelled sides, specified in the XZ plane.
    const auto pan=[](car_inner::Mesh& m,float x,float z,float hx,float hz,float bottom,float top) {
        const float k=std::min(hx,hz)*.34f;
        const glm::vec2 corners[]={{-hx+k,-hz},{hx-k,-hz},{hx,-hz+k},{hx,hz-k},
                                   {hx-k,hz},{-hx+k,hz},{-hx,hz-k},{-hx,-hz+k}};
        auto p=[&](int i,float h) {
            auto a=corners[i%8]*(h==bottom ? .89f:1.f);
            return glm::vec3(x+a.x,h,z+a.y);
        };
        for (int i=0;i<8;++i) {
            const auto a=p(i,bottom), b=p(i+1,bottom), c=p(i,top);
            car_inner::quad(m,a,b,p(i+1,top),c,glm::normalize(glm::cross(c-a,b-a)));
        }
        for (int i=1;i<4;++i)
            for (float h:{bottom,top})
                car_inner::quad(m,p(0,h),p(2*i-1,h),p(2*i,h),p(2*i+1,h),{0,h==top?1.f:-1.f,0});
    };
    if (race) {
        // A low plank, replaceable wear pads and diffuser fences. The
        // open-wheel nose narrows well before the front suspension.
        const float nose=formula ? f+.36f*span:f+.13f*span;
        const float tail=r-.10f*span;
        const float bottom=y-.011f;
        pan(dark,0,.5f*(nose+tail),.145f,.5f*(tail-nose),bottom,y+.012f);
        for (float t:{.09f,.48f,.90f})
            pan(silver,0,nose+(tail-nose)*t,.099f,.044f,bottom-.004f,bottom+.004f);
        for (float side:{-1.f,1.f}) {
            const float x=side*w;
            for (float d:{.47f,.92f}) {
                car_inner::box(dark,{x*d-.009f,bottom,nose},{x*d+.009f,y+.014f,tail});
                // Rise into the tail, leaving the space between the fences open.
                const float end=r+.09f;
                const float lift=formula ? .064f:.031f;
                car_inner::box(dark,{x*d-.009f,bottom,tail},{x*d+.009f,y+lift,end});
            }
            for (int i=1;i<=5;++i) {
                const float z=nose+(tail-nose)*float(i)/6.f;
                car_inner::box(silver,{x*.52f,y-.005f,z-.009f},{x*.86f,y+.005f,z+.009f});
            }
        }
        return parts;
    }

    // Pressed U sections. The open side meets the skin or the next
    // section, so there are no hidden backs or internal end caps.
    const auto channel=[](car_inner::Mesh& m,glm::vec3 a,glm::vec3 b,bool across=false) {
        const auto axis=across ? glm::vec3(0,0,b.z-a.z):glm::vec3(b.x-a.x,0,0);
        const auto along=b-a-axis-glm::vec3(0,b.y-a.y,0);
        const auto up=glm::vec3(0,b.y-a.y,0);
        const auto side=glm::normalize(axis);
        car_inner::quad(m,a,a+axis,a+axis+along,a+along,{0,-1,0});
        car_inner::quad(m,a,a+along,a+along+up,a+up,-side);
        car_inner::quad(m,b,b-along,b-along-up,b-up,side);
    };
    // Split long rails into spans so they fold with the cage.
    const float start=roller ? mid-.23f:f+.06f;
    const float end=roller ? mid+.50f:r-.06f;
    const float rail=.81f*w, flange=heavy ? .052f:.033f;
    const float top=y+(heavy ? .095f:.03f);
    const int bays=std::clamp(int(std::ceil((end-start)/.84f)),2,6);
    for (float side:{-1.f,1.f}) {
        const float x=rail*side;
        for (int i=0;i<bays;++i) {
            const float a=glm::mix(start,end,float(i)/bays);
            const float b=glm::mix(start,end,float(i+1)/bays);
            channel(dark,{x-flange,low,a},{x+flange,top,b});
        }
    }
    for (float t:{.18f,.50f,.82f}) {
        const float z=glm::mix(start,end,t);
        channel(dark,{-rail,low+.24f*depth,z-flange},{rail,y+.01f,z+flange},true);
        for (float x:{-rail,rail})
            channel(silver,{x-flange-.004f,low-.006f,z-.056f},{x+flange+.004f,low+.01f,z+.056f});
    }
    if (roller) {
        pan(dark,0,mid+.12f,.25f,.31f,low-.01f,top);
        for (int i=-2;i<=2;++i)
            car_inner::box(silver,{-.17f,low-.018f,mid+.11f+.075f*i},{.17f,low,mid+.13f+.075f*i});
        return parts;
    }

    const auto unit=car_engine::floor_units(f,r,layout.aft);
    const float sump=unit.sump, trans=unit.transmission;
    const float pan_width=std::min(.21f,rail*.62f);
    // Stamped sump with a raised lip, cooling ribs and a drain plug.
    pan(dark,0,sump,pan_width+.026f,.228f,low+.22f*depth,top);
    pan(silver,0,sump,pan_width,.20f,low-.004f,low+.40f*depth);
    for (int i=-2;i<=2;++i) {
        const float x=float(i)*pan_width*.29f;
        channel(dark,{x-.007f,low-.011f,sump-.14f},{x+.007f,low,sump+.09f});
    }
    pan(dark,0,sump+.134f,.021f,.020f,low-.014f,low+.004f);
    // The bellhousing bridges the gap between the two castings.
    const float bell=std::min(.12f,pan_width*.75f);
    channel(dark,{-bell,low+.15f*depth,std::min(sump,trans)},{bell,top,std::max(sump,trans)});
    pan(dark,0,trans,.76f*pan_width,.25f,low-.003f,top);
    for (int i=-1;i<=1;++i) {
        const float z=trans+.096f*i;
        channel(silver,{-.59f*pan_width,low-.009f,z-.008f},{.59f*pan_width,low,z+.008f},true);
    }

    // Lower links stop inboard of the upright. A lost wheel exposes
    // the separate broken knuckle that the car already carries.
    const float axle_y=low+.48f*depth;
    for (float z:{f,r}) {
        const float in=z==f ? 1.f:-1.f;
        const bool driven=z==f ? front_drive>0.f:front_drive<1.f;
        for (float side:{-1.f,1.f}) {
            const glm::vec3 hub(side*w,axle_y,z);
            for (float d:{.08f,.36f})
                bar(dark,{side*rail*.65f,axle_y,z+in*d},hub,.022f);
        }
        if (driven) {
            bar(silver,{-w,axle_y,z},{w,axle_y,z},.017f);
            pan(dark,0,z,.13f,.106f,low-.012f,top);
        }
    }
    if (!layout.aft && front_drive<1.f)
        bar(silver,{0,axle_y,trans},{0,axle_y,r},std::min(.033f,depth*.62f));

    // The hot pipe runs beside the tunnel. A rear engine only needs
    // the short loop at the tail. Retain the model's own exhaust tips.
    const float pipe=.73f*rail, pipe_y=low+.26f*depth;
    const float muffler=r-(layout.aft ? .10f:.45f);
    const float radius=std::min(.033f,depth*.60f);
    car_inner::tube(silver,5,radius,[&](float t) {
        const float turn=glm::smoothstep(0.f,.22f,t);
        const float rise=glm::smoothstep(.80f,1.f,t);
        return glm::vec3(glm::mix(.78f*pan_width,pipe,turn),
                         glm::mix(pipe_y,top,1.f-turn+rise),glm::mix(sump,r+.18f,t));
    });
    const float length=layout.aft ? .10f:.216f;
    pan(silver,pipe,muffler,.086f,length,low-.014f,top);
    for (float side:{-1.f,1.f}) {
        const float z=muffler+side*length*.58f;
        channel(dark,{pipe-.09f,low-.020f,z-.012f},{pipe+.09f,y+.005f,z+.012f},true);
    }
    return parts;
}

inline game::MeshGroup group(const char* name,car_inner::Mesh&& m) {
    game::MeshGroup out;
    out.name=name;
    out.mesh.idx=std::move(m.idx);
    out.mesh.verts.resize(m.p.size());
    for (size_t i=0;i<m.p.size();++i) {
        auto& v=out.mesh.verts[i];
        v.p=m.p[i];
        v.n=m.n[i];
        v.u=v.p.x;
        v.v=v.p.z;
    }
    return out;
}

} // namespace vibe::car_underbody
