#pragma once

// The circuit's folded steel, its contact face and the posts that yield on impact.
// make_northbank.py samples the ground at each post and writes the local frames
// to circuit.col. No axis-aligned package solids behind the moving spans.
#include "engine/physics_types.h"
#include "engine/prop_break.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vibe::northbank {

// The upper half of the 16-bit rail station field is reserved for the circuit.
// Stable across streaming and independent of the number of highway stations.
constexpr size_t rail_base = 0x8000;
constexpr float rib = .19f;
struct Post {
    glm::vec3 foot, out;
    size_t run;
    bool marker;
};
struct Run {
    size_t first, end;
    glm::vec3 lo, hi;
    bool near_xz(glm::vec3 p,float reach) const {
        return p.x>=lo.x-reach && p.x<=hi.x+reach && p.z>=lo.z-reach && p.z<=hi.z+reach;
    }
};

struct Rails {
    std::vector<Post> posts;
    std::vector<Run> runs;
    std::vector<PhysOrientedBox> blocks;
    Run bounds{0,0,glm::vec3(1e9f),glm::vec3(-1e9f)};

    void read_line(const std::string& line,glm::vec3 origin) {
        if (line.empty() || line[0]!='#') return;
        glm::vec3 p,n(0.f);
        int start,marker;
        if (std::sscanf(line.c_str(),"#rail %f %f %f %f %f %d %d",&p.x,&p.y,&p.z,&n.x,&n.z,&start,&marker)==7) {
            if (posts.size()>=rail_base || !(glm::length(n)>.99f)) return;
            p+=origin;
            if (start || runs.empty()) runs.push_back({posts.size(),posts.size(),p,p});
            auto& r=runs.back();
            posts.push_back({p,glm::normalize(n),runs.size()-1,marker!=0});
            r.end=posts.size();
            r.lo=glm::min(r.lo,p);
            r.hi=glm::max(r.hi,p);
            bounds.lo=glm::min(bounds.lo,p);
            bounds.hi=glm::max(bounds.hi,p);
        } else if (std::sscanf(line.c_str(),"#block %f %f %f %f %f",&p.x,&p.y,&p.z,&n.x,&n.z)==5) {
            // 3 m impact blocks. The belt lies 49 cm towards the road.
            bounds.lo=glm::min(bounds.lo,origin+p);
            bounds.hi=glm::max(bounds.hi,origin+p);
            blocks.push_back({origin+p+n*.04f+glm::vec3(0,.37f,0),{.45f,.77f,1.50f},std::atan2(-n.z,n.x)});
        }
    }

    glm::vec3 face(size_t i,const prop_break::Session& state) const {
        return posts[i].foot+posts[i].out*(state.rail(rail_base+i)-rib);
    }

    // Only the back of the beam gets extra thickness to stop fast cars.
    // Recompute the perpendicular from the displaced endpoints at every bend.
    // Both the mesh and the collision queries reconstruct the rail from
    // the same two replicated post strokes. A pulled anchor drops the
    // splice, the panel rotates about the supported end. With both
    // anchors gone, the section slides down and away as one piece.
    struct Panel {
        glm::vec3 a,b,normal;
        float bow;
        glm::vec3 offset(float t) const {
            return (b-a)*t+normal*(4.f*t*(1.f-t)*bow);
        }
        glm::vec3 at(float t) const { return a+offset(t); }
        int parts() const {
            return std::max(bow>.005f ? 4:1,int(std::ceil(std::abs(a.y-b.y)/.18f)));
        }
    };
    static float pullout(float displacement) {
        return glm::smoothstep(.56f,.82f,displacement);
    }
    Panel panel(size_t i,const prop_break::Session& state) const {
        const float u=state.rail(rail_base+i), v=state.rail(rail_base+i+1);
        const float left=pullout(u), right=pullout(v);
        const auto n=posts[i].out;
        const float detached=std::min(left,right);
        const auto fall=n*(.10f+.28f*detached)-glm::vec3(0,.52f,0);
        const float bend=.16f*glm::smoothstep(.38f,.76f,.5f*(u+v))*(1.f-.7f*detached);
        return {face(i,state)+left*fall,face(i+1,state)+right*fall,n,bend};
    }
    PhysOrientedBox section(size_t i,glm::vec3 middle,glm::vec3 d) const {
        const float len=glm::length(glm::vec2(d.x,d.z));
        auto out=glm::vec3(d.z,0,-d.x)/std::max(.001f,len);
        if (glm::dot(out,posts[i].out)<0) out=-out;
        return {middle+out*.20f+glm::vec3(0,.50f,0),
                {.20f,.46f,len*.5f+.06f},std::atan2(d.x,d.z),ObstacleMaterial::Steel};
    }
    PhysOrientedBox span(size_t i,const prop_break::Session& state) const {
        const auto a=face(i,state),b=face(i+1,state);
        return section(i,(a+b)*.5f,b-a);
    }

    template<class Visit>
    void nearby(glm::vec3 p,float reach,const prop_break::Session& state,Visit visit) const {
        if (!bounds.near_xz(p,reach+2.f)) return;
        for (const auto& r:runs) {
            if (!r.near_xz(p,reach+2.f)) continue;
            for (size_t i=r.first;i+1<r.end;++i) {
                const auto d=glm::abs(p-posts[i].foot);
                if (d.x>=reach+8.f || d.z>=reach+8.f) continue;
                // The physics boxes turn about Y only. On the steeper drops,
                // step the height along the chord to within 9 cm of the grade.
                const auto steel=panel(i,state);
                const int parts=steel.parts();
                // Subtract in the local frame. Subtracting two rounded
                // world positions gave adjacent straight sections slightly
                // different normals several kilometres from the origin.
                for (int j=0;j<parts;++j) {
                    const auto a=steel.offset(float(j)/parts),b=steel.offset(float(j+1)/parts);
                    visit(section(i,steel.a+(a+b)*.5f,b-a));
                }
            }
        }
        for (const auto& box:blocks) {
            const auto d=glm::abs(p-box.center);
            if (d.x<reach+2.f && d.z<reach+2.f) visit(box);
        }
    }

    template<class Apply>
    bool bend(glm::vec3 p,glm::vec3 normal,float joules,const prop_break::Session& state,Apply apply) const {
        if (joules<3500 || std::abs(normal.y)>.45f) return false;
        size_t hit=posts.size();
        float best=.52f,along=0;
        for (const auto& r:runs) {
            if (!r.near_xz(p,2.f)) continue;
            for (size_t i=r.first;i+1<r.end;++i) {
                if (glm::dot(normal,posts[i].out)>-.65f) continue;
                const auto steel=panel(i,state);
                const auto a=steel.a, d=steel.b-a;
                const glm::vec2 axis(d.x,d.z);
                const float t=std::clamp(glm::dot(glm::vec2(p.x-a.x,p.z-a.z),axis)/std::max(.01f,glm::dot(axis,axis)),0.f,1.f);
                const auto delta=p-steel.at(t);
                const float gap=glm::length(glm::vec2(delta.x,delta.z));
                if (delta.y<-.18f || delta.y>1.18f || gap>=best) continue;
                hit=i; best=gap; along=t;
            }
        }
        if (hit==posts.size()) return false;
        const auto& r=runs[posts[hit].run];
        bool changed=false;
        for (size_t j=hit>r.first ? hit-1:hit;j<std::min(hit+3,r.end);++j) {
            const auto old=state.rail(rail_base+j);
            const auto amount=prop_break::rail_stroke(old,float(int(j)-int(hit))-along,joules);
            if (amount>old+.025f && apply(prop_break::set_id(prop_break::kRailSet,rail_base+j,amount))) changed=true;
        }
        return changed;
    }
};

const Rails& rails();
} // namespace vibe::northbank
