#pragma once
#include "engine/mesh.h"
#include <glm/geometric.hpp>
#include <cmath>
#include <algorithm>
#include <vector>

// The sheet meshes use the same local coordinates at each detail level.
// UV.x stores the part and the position across it, UV.y runs lengthwise.
namespace vibe::road_debris {
using glm::vec3;
constexpr float tau = 6.28318530718f;

inline void sheet(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int part, int lod) {
    const bool rubber = part == 52, leaf = part == 21;
    const int rows = 12 >> lod, cols = lod == 0 ? 6 : lod == 1 ? 4 : 2;
    const uint32_t base = uint32_t(v.size());
    for (int j=0; j<=rows; ++j) {
        float t = float(j)/rows;
        float arch = std::sin(t*3.14159265f);
        for (int i=0; i<=cols; ++i) {
            float u = float(i)/cols, w = 2*u-1;
            float edge = std::abs(w);
            vec3 p;
            if (rubber) {
                // A delaminated strip. The torn end narrows and twists up.
                float taper = 1.f-t*t*0.73f;
                p = vec3(.29f*(t-.5f) + .014f*t*t*std::sin(17*u),
                         .004f + .016f*arch + .012f*t*t*(w+1.f) - .003f*edge,
                         .036f*w*taper + .021f*std::sin(5*t));
            } else if (leaf) {
                float width = .042f*std::pow(std::max(arch,0.f),.78f) + .001f;
                p = vec3(.145f*(t-.5f), .001f+.007f*arch+edge*(.004f+.0035f*std::sin(8*t+w)),
                         width*w*(.91f+.09f*std::sin(25*t+w))+.009f*arch);
            } else {
                // A bent receipt with a torn edge, a centre crease and a lifted corner.
                float fold = std::abs(2*t-1);
                p = vec3(.185f*(t-.5f)+.005f*std::sin(26*u)*t*t,
                         .001f+.018f*(1-fold)+.009f*edge*edge*(1+std::sin(12*t+w))
                         +.024f*t*t*t*u*u, .047f*w+.009f*arch);
            }
            v.push_back({p,vec3(0),{float(part)+.4f*u,t}});
        }
    }
    auto face = [&](uint32_t a, uint32_t b, uint32_t c) {
        vec3 n = glm::cross(v[b].position-v[a].position,v[c].position-v[a].position);
        v[a].normal+=n; v[b].normal+=n; v[c].normal+=n;
        ix.insert(ix.end(),{a,b,c,a,c,b});
    };
    for (int j=0; j<rows; ++j) for (int i=0; i<cols; ++i) {
        uint32_t a = base+j*(cols+1)+i, b = a+cols+1;
        face(a,a+1,b); face(b,a+1,b+1);
    }
    for (size_t i=base; i<v.size(); ++i) v[i].normal = glm::normalize(v[i].normal);
}

// A trail of fractured chips. Coarser meshes retain the largest stones
// at identical positions and drop the fine tail of the spill.
inline void gravel(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    const int count = lod==0 ? 23 : lod==1 ? 10 : 4;
    for (int i=0; i<count; ++i) {
        float a = float(i)*2.399963f;
        float spread = .047f + .137f*float((i*13)%23)/23.f;
        vec3 c(spread*std::cos(a),0,spread*.62f*std::sin(a));
        float r = .006f + .021f*std::exp(-.108f*i);
        float shade = .08f + .78f*float((i*7)%23)/23.f;
        int n = (i<8 && lod==0) ? 6 : 4;
        auto corner = [&](int k) {
            float angle = a + tau*float(k%n)/n;
            float radius = r*(.92f+.21f*std::sin(17.f*angle+float(i)));
            return c + vec3(radius*std::cos(angle),-.003f,.76f*radius*std::sin(angle));
        };
        auto facet = [&](vec3 p, vec3 q, vec3 s) {
            vec3 normal = glm::normalize(glm::cross(q-p,s-p));
            uint32_t b = uint32_t(v.size());
            for (vec3 x : {p,q,s}) v.push_back({x,normal,{26.f,shade}});
            ix.insert(ix.end(),{b,b+1,b+2});
        };
        vec3 top = c + vec3(.19f*r,.70f*r,-.14f*r);
        for (int j=0; j<n; ++j) {
            vec3 p=corner(j), q=corner(j+1);
            if (n==4) facet(p,top,q);
            else {
                vec3 u=glm::mix(p,top,.61f), w=glm::mix(q,top,.61f);
                u.y=w.y=.58f*r;
                facet(p,u,q); facet(q,u,w); facet(u,top,w);
            }
        }
    }
}

inline void can(std::vector<Vertex>& v, std::vector<uint32_t>& ix, int lod) {
    // Separate rolled ends, shoulders and pinched waist. UV.x selects bare
    // aluminium at both ends and wraps the printed band around the body.
    const int sides = 16 >> lod;
    constexpr float along[] = {0,.02f,.06f,.12f,.40f,.60f,.89f,.95f,.98f,1};
    constexpr float radius[] = {.86f,.91f,.86f,1,.95f,.98f,1,.82f,.89f,.86f};
    const uint32_t start = uint32_t(v.size());
    for (int j=0; j<10; ++j) {
        float t = along[j];
        for (int i=0; i<=sides; ++i) {
            float u = float(i)/sides, a = tau*u;
            float y = std::sin(a), z = std::cos(a);
            float dent = (j==4 || j==5) ? .37f*std::max(0.f,std::sin(3*a+float(j))) : 0.f;
            float r = .033f*radius[j]*(1-dent);
            vec3 p(.119f*(t-.5f), .032f-.014f*t + r*y*(1-.46f*t), r*z*(1+.19f*t));
            float bevel = j==2 ? -.52f : j==7 ? .52f : 0.f;
            v.push_back({p,glm::normalize(vec3(bevel,y*(1+.6f*t),z)),{25.f+.3f*u,t}});
            if (i && j) {
                uint32_t b = uint32_t(v.size()-1), a0 = b-sides-1;
                ix.insert(ix.end(),{a0-1,b-1,a0,a0,b-1,b});
            }
        }
    }
    for (int end=0; end<2; ++end) {
        uint32_t rim = start+end*9*(sides+1), centre = uint32_t(v.size());
        vec3 n(end ? 1.f : -1.f,0,0);
        v.push_back({{end ? .058f : -.058f, end ? .018f : .032f,0},n,{25.38f,0}});
        for (int i=0; i<=sides; ++i) {
            vec3 p = v[rim+i].position;
            v.push_back({p,n,{25.38f,1}});
            if (i) {
                uint32_t a = centre+i;
                ix.insert(ix.end(),{centre,a+end,a+1-end});
            }
        }
    }
}
} // namespace vibe::road_debris
