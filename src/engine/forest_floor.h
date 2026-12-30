#pragma once
#include "engine/mesh.h"
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <initializer_list>

// Resting meshes in metres. Local Y is the terrain normal, including in
// the shadow maps. Leave some wood below zero to meet uneven ground.
namespace vibe::forest_floor {
using glm::vec3;
constexpr float tau = 6.28318530718f;
struct Knot { vec3 p; float radius; };

struct Builder {
    std::vector<Vertex>& vertices;
    std::vector<uint32_t>& indices;
    int lod;

    uint32_t point(vec3 p, vec3 n, int part, float u, float v) {
        vertices.push_back({p,glm::normalize(n),{float(part)+0.4f*u,v}});
        return uint32_t(vertices.size()-1);
    }
    void strip(uint32_t a, uint32_t b, int sides) {
        for (int i=0; i<sides; ++i,++a,++b)
            indices.insert(indices.end(), {a,a+1,b,b,a+1,b+1});
    }
    // A crooked, fluted branch. Keep the angular seam at the same place
    // along the branch, and map a separate radial surface over the fracture.
    void branch(std::initializer_list<Knot> knots, int sides, float split=0, int part=41) {
        const vec3 axis = glm::normalize((knots.end()-1)->p - knots.begin()->p);
        const vec3 x = glm::normalize(glm::cross(axis, std::abs(axis.y)<0.85f ? vec3(0,1,0) : vec3(0,0,1)));
        const vec3 z = glm::cross(axis,x);
        float along=0;
        uint32_t previous=0;
        for (const Knot* k=knots.begin(); k!=knots.end(); ++k) {
            const bool first=k==knots.begin(), last=k+1==knots.end();
            if (!first) along+=glm::length(k->p-(k-1)->p);
            const uint32_t ring=uint32_t(vertices.size());
            for (int i=0; i<=sides; ++i) {
                float u=float(i)/sides, a=u*tau;
                vec3 r=x*std::cos(a)+z*std::sin(a);
                float ripple=0.075f*std::sin(3*a+along)+0.048f*std::cos(7*a);
                float tear=last ? split*(0.39f*std::sin(3*a)+0.18f*std::sin(5*a)+
                    0.53f*std::pow(std::max(0.f,std::cos(7*a)),6.f)) : 0.f;
                point(k->p+r*(k->radius*(1+ripple))+axis*tear, r, part,u,along);
            }
            if (!first) strip(previous,ring,sides);
            previous=ring;
            if ((!first && !last) || part!=41) continue;
            const vec3 normal=last ? axis : -axis;
            const vec3 centre=k->p-normal*(k->radius*0.13f);
            const uint32_t cut=point(centre,normal,42,0.5f,0);
            for (int i=0;i<=sides;++i) {
                point(vertices[ring+i].position,normal,42,float(i)/sides,1);
                if (i) {
                    const uint32_t t=cut+i;
                    if (last) indices.insert(indices.end(),{cut,t,t+1});
                    else indices.insert(indices.end(),{cut,t+1,t});
                }
            }
        }
    }

    // Warped, flaring caps and shelf fungi. An inset underside makes the
    // pale lip visible from ground level. Flattened domes also form moss.
    void dome(vec3 base, vec3 scale, int part, int sides, float seed) {
        const int steps=lod==0 ? 3 : 1;
        const uint32_t rim=uint32_t(vertices.size());
        for (int j=0;j<steps;++j) {
            const float a=1.57079633f*j/steps;
            const uint32_t ring=uint32_t(vertices.size());
            for (int i=0;i<=sides;++i) {
                float u=float(i)/sides, t=tau*u;
                float edge=0.094f*std::sin(3*t+seed)+0.035f*std::sin(5*t);
                if (part==47) edge=2.3f*edge+0.12f*std::sin(7*t+seed);
                float r=std::cos(a)*(1.f+edge);
                vec3 d(r*std::cos(t),std::sin(a)+r*(0.17f*std::sin(t+seed)+0.08f*std::cos(4*t)), -r*std::sin(t));
                point(base+scale*d,(d+vec3(0,0.18f,0))/scale,part,u,std::sin(a));
            }
            if (j) strip(ring-sides-1,ring,sides);
        }
        const uint32_t top=point(base+vec3(0,scale.y,0),{0,1,0},part,0.5f,1);
        for (uint32_t i=top-sides-1;i<top-1;++i) indices.insert(indices.end(),{i,i+1,top});
        if (part==47 || (lod==2 && part!=50)) return;
        const int underside=part==50 ? 50 : 44;
        const uint32_t gill=point(base-vec3(0,scale.y*(part==50 ? .82f : .28f),0),{0,-1,0},underside,0.5f,0);
        for (int i=0;i<=sides;++i) {
            point(vertices[rim+i].position,{0,-1,0},underside,float(i)/sides,1);
            const uint32_t t=gill+i;
            if (i) indices.insert(indices.end(),{gill,t+1,t});
        }
    }

    void leaves(int count, float radius) {
        for (int i=0;i<count;++i) {
            const float a=i*2.399963f, r=radius*std::sqrt((i+0.7f)/count);
            const vec3 c(std::cos(a)*r,0.021f+0.007f*(i%4)+0.024f*(1.f-r/radius),std::sin(a)*r);
            const float b=1.81f*a;
            const vec3 dir(std::cos(b),0,std::sin(b)), side=glm::cross({0,1,0},dir);
            const float len=0.084f+0.019f*((i*3)%5);      // (8 - 16 cm: they were a hand and a half long until 2026-12-30)
            const int rows=lod==0 ? 7 : 3;      // (four rows gave a leaf eight corners)
            for (int j=0;j<=rows;++j) {
                float t=float(j)/rows;
                float w=len*(0.015f+0.30f*std::sin(t*3.14159265f));
                vec3 m=c+dir*((t-0.5f)*len)+vec3(0,0.13f*len*t*t,0);
                for (int s=-1;s<=1;++s) {
                    const vec3 p=m+side*(s*w)+vec3(0,w*(0.34f*std::abs(s)+0.18f*s*std::sin(a)),0);
                    point(p,vec3(0,1,0)-side*(s*0.32f)-dir*(0.26f*t),46,0.5f+0.5f*s,t+2.f*(i%5));
                }
                if (j) {
                    uint32_t start=uint32_t(vertices.size())-6;
                    strip(start+3,start,2);
                }
            }
        }
    }

    // A folded blade with a raised ridge. Sorrel has notched, heart-shaped
    // leaflets. The single wintergreen leaves have an oval outline instead.
    void blade(vec3 origin, float az, float len, float spread, float rise, int part, bool notch) {
        const vec3 dir(std::cos(az),0,std::sin(az)), up(0,1,0), side=glm::cross(up,dir);
        const int rows=lod==0 ? 4 : 2;
        for (int j=0;j<=rows;++j) {
            const float t=float(j)/rows;
            const float width=spread*(.045f+std::sin(3.141593f*t)*(notch ? .52f+.8f*t : 1.f));
            for (int k=-1;k<=1;++k) {
                float reach=t;
                if (notch && j==rows) reach=k==0 ? .79f : .94f;
                const float w=notch && j==rows ? spread*.44f : width;
                const vec3 p=origin+dir*(len*reach)+side*(k*w)+up*(rise*t+.32f*w*std::abs(k));
                point(p,up-side*(.32f*k)-dir*(rise/len),part,.5f+.5f*k,t);
            }
            if (j) {
                const uint32_t row=uint32_t(vertices.size())-3;
                strip(row,row-3,2);
            }
        }
    }

    void colony(bool berry) {
        const int stems=lod==0 ? 8 : lod==1 ? 6 : 4;
        for (int i=0;i<stems;++i) {
            const float a=2.399963f*i, r=.086f*std::sqrt(float(i));
            const vec3 radial(std::cos(a),0,std::sin(a));
            const vec3 base=radial*r-vec3(0,.026f,0);
            const vec3 top=base+radial*.036f+vec3(0,.143f+.021f*((i*3)%4),0);
            branch({{base,.005f},{top,.003f}},lod==0 ? 4 : 3,0,48);
            for (int j=0;j<3;++j) {
                const float angle=a+tau*j/3.f;
                const vec3 node=berry ? glm::mix(base,top,1.f-.155f*j) : top;
                blade(node,angle,berry ? .101f : .078f,berry ? .036f : .046f,
                      .009f+.012f*((i+j)%3),48,!berry);
            }
            if (i%3==2) continue;
            if (berry) {
                const vec3 c=top+vec3(0,.008f,0);
                dome(c,{.024f,.024f,.024f},50,lod==0 ? 8 : 5,a);
                if (lod==0) dome(top+radial*.031f,{.019f,.019f,.019f},50,7,a+1.f);
            } else {
                const vec3 bloom=top+vec3(.012f,.056f,.008f);
                branch({{top,.003f},{bloom,.002f}},3,0,48);
                for (int j=0;j<5;++j)
                    blade(bloom,a+tau*j/5.f,.027f,.0125f,.014f,49,false);
            }
        }
    }

    void make(int kind) {
        const int n=lod==0 ? 16 : lod==1 ? 9 : 6;
        const int twig=lod==0 ? 7 : 4;
        if (kind==5 || kind==6) {
            colony(kind==6);
        } else if (kind==0) {
            branch({{{-1.08f,0.083f,0},0.155f},{{-0.42f,0.11f,-0.05f},0.162f},
                    {{0.48f,0.084f,0.04f},0.127f},{{1.03f,0.055f,0},0.103f}},n,0.108f);
            branch({{{-0.41f,0.15f,-0.05f},0.072f},{{-0.32f,0.34f,-0.22f},0.043f},
                    {{-0.21f,0.41f,-0.28f},0.035f}},twig,0.058f);
            branch({{{0.32f,0.12f,0.05f},0.05f},{{0.55f,0.03f,0.43f},0.024f}},twig);
            if (lod<2) {
                // Broken mats follow the curved upper side and spill over one edge.
                dome({-0.71f,0.219f,-0.037f},{0.217f,0.056f,0.094f},47,n,0.7f);
                dome({-0.58f,0.187f,0.055f},{0.14f,0.072f,0.063f},47,twig,1.3f);
                dome({-0.48f,0.244f,-0.054f},{0.104f,0.053f,0.096f},47,n,3.8f);
                dome({-0.21f,0.234f,-0.064f},{0.123f,0.044f,0.055f},47,twig,0.1f);
                dome({0.36f,0.191f,0.027f},{0.082f,0.047f,0.072f},47,twig,2.1f);
                for (int i=0;i<3;++i)
                    dome({0.18f*i,0.139f+0.033f*(i%2),0.137f},{0.095f,0.035f,0.073f},43,n,float(i));
            }
        } else if (kind==1) {
            branch({{{0,-0.105f,0},0.344f},{{0,0.11f,0},0.258f},
                    {{0.03f,0.28f,0},0.211f},{{0.047f,0.47f,-0.014f},0.196f}},n+4,0.175f);
            for (int i=0;i<5;++i) {
                vec3 r(std::cos(1.2566f*i),0,std::sin(1.2566f*i));
                branch({{r*0.13f+vec3(0,0.23f,0),0.095f},{r*0.34f+vec3(0,0.042f,0),0.097f},
                        {r*(0.49f+0.079f*(i%3))-vec3(0,0.055f,0),0.042f}},twig);
                if (lod<2 && i%2==0) dome(r*0.27f+vec3(0,0.128f,0),{0.14f,0.066f,0.123f},47,twig,float(i));
            }
            if (lod<2) for (int i=0;i<4;++i)
                dome({0.065f*(i-1),0.191f+i*0.059f,-0.193f},{0.111f,0.026f,0.084f},43,n,float(i));
        } else if (kind==2) {
            branch({{{-0.61f,0.031f,0.036f},0.06f},{{-0.23f,0.063f,-0.06f},0.058f},
                    {{0.31f,0.051f,0.016f},0.042f},{{0.72f,0.021f,-0.1f},0.019f}},n,0.024f);
            branch({{{-0.22f,0.06f,-0.055f},0.035f},{{0.13f,0.19f,0.19f},0.026f},
                    {{0.44f,0.071f,0.36f},0.012f}},twig);
            if (lod<2) {
                branch({{{0.09f,0.17f,0.16f},0.016f},{{0.17f,0.31f,0.24f},0.008f}},twig);
                branch({{{0.24f,0.053f,0.01f},0.021f},{{0.3f,0.13f,-0.21f},0.01f}},twig);
                if (!lod) leaves(7,0.27f);
            }
        } else if (kind==3) {
            leaves(lod==0 ? 34 : lod==1 ? 17 : 8,0.41f);
            if (lod<2) branch({{{-0.28f,0.049f,0.17f},0.013f},{{-0.085f,0.073f,0.063f},0.011f},
                               {{0.24f,0.057f,0.088f},0.006f}},5);
        } else {
            for (int i=0;i<(lod==2 ? 3 : 6);++i) {
                const float a=i*2.39f, h=0.16f-0.021f*(i%4);
                const vec3 foot(std::cos(a)*i*0.053f,-0.028f,std::sin(a)*i*0.042f);
                const vec3 tip=foot+vec3(0.018f*std::sin(a),h,0.013f);
                branch({{foot,0.02f},{tip,0.011f}},twig,0,44);
                dome(tip,{h*0.47f,h*0.32f,h*0.45f},45,n,a);
            }
            if (!lod) leaves(9,0.26f);
        }
    }
};

inline void build(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int kind, int lod) {
    Builder{vertices,indices,lod}.make(kind);
}
} // namespace vibe::forest_floor
