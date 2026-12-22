#pragma once
#include "engine/mesh.h"
#include "sports_pose.h"
#include <algorithm>
#include <vector>

namespace vibe::sports_pose {
// A single shared vertex/index allocation. Each finish occupies one
// contiguous range, including the entire woven bed of each racket.
struct Kit {
    struct Part { uint32_t first,count; vec3 color; };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Part rim, grip, strings, chrome, rubber, caps, felt, seam, panels, patches;
    Part ball_white, ball_a, ball_b, disc, disc_in;
    Part cork, reel, blank, line, float_tip, float_base, scales, back;
    uint32_t first=0;
    Part finish(vec3 color) {
        Part part{first,uint32_t(indices.size())-first,color};
        first+=part.count;
        return part;
    }
    void quad(uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
        indices.insert(indices.end(),{a,b,c,a,c,d});
    }
    void bar(vec3 a,vec3 b,float radius,int sides=10,bool cap=false) {
        vec3 axis=glm::normalize(b-a);
        vec3 x=glm::normalize(glm::cross(axis,std::abs(axis.z)<.87f?vec3(0,0,1):vec3(1,0,0)));
        vec3 y=glm::cross(axis,x);
        uint32_t base=uint32_t(vertices.size());
        for (int i=0;i<sides;++i) {
            float t=tau*i/sides;
            vec3 normal=x*std::cos(t)+y*std::sin(t);
            for (auto v:{a,b}) vertices.push_back({v+radius*normal,normal,{}});
            uint32_t u=base+2*i,v=base+2*((i+1)%sides);
            quad(u,v,v+1,u+1);
        }
        if (!cap) return;
        for (int k=0;k<2;++k) {
            uint32_t u=uint32_t(vertices.size());
            for (int i=0;i<sides;++i) {
                vertices.push_back({vertices[base+2*i+k].position,k?axis:-axis,{}});
                if (i>1) indices.insert(indices.end(),{u,u+i-1+k,u+i-k});
            }
        }
    }
    Kit() {
        auto oval=[](float t) { return vec3(.130f*std::cos(t),sweet+.166f*std::sin(t),0); };
        for (int i=0;i<52;++i) bar(oval(tau*i/52),oval(tau*(i+1)/52),.0095f,10);
        for (float sign:{-1.f,1.f}) bar({0,.133f,0},{sign*.083f,.354f,0},.0095f);
        bar({0,-.085f,0},{0,.16f,0},.015f);
        rim=finish({.94f,.205f,.024f});
        bar({0,-.092f,0},{0,.13f,0},.018f,14,true);
        bar({0,-.096f,0},{0,-.081f,0},.0215f,14,true);
        for (int i=0;i<19;++i) bar({0,i*.011f-.08f,0},{0,i*.011f-.078f,0},.0188f,10);
        grip=finish({.018f,.024f,.043f});
        for (int i=-8;i<=8;++i) {
            float x=i*.014f,y=.166f*std::sqrt(1-x*x/(.13f*.13f));
            bar({x,sweet-y,0},{x,sweet+y,0},.0011f,5);
        }
        for (int i=-10;i<=10;++i) {
            float y=i*.015f,x=.13f*std::sqrt(1-y*y/(.166f*.166f));
            bar({-x,sweet+y,.001f},{x,sweet+y,.001f},.0011f,5);
        }
        strings=finish({.77f,.84f,.74f});
        auto shaft=[&](float a,float b,float radius,int n) { bar({0,a,0},{0,b,0},radius,n,true); };
        shaft(-.165f,.165f,.016f,16);
        for (float s:{-1.f,1.f}) shaft(.068f*s,.083f*s,.036f,16);
        chrome=finish({.44f,.48f,.52f});
        for (float s:{-1.f,1.f}) {
            shaft(.083f*s,.16f*s,.089f,8);
            shaft(.080f*s,.163f*s,.079f,8);
        }
        rubber=finish({.034f,.038f,.047f});
        for (float s:{-1.f,1.f}) shaft(.163f*s,.168f*s,.035f,16);
        caps=finish({.94f,.21f,.027f});
        uint32_t start=uint32_t(vertices.size());
        for (int i=0;i<=16;++i) for (int j=0;j<24;++j) {
            float a=tau*j/24,b=tau*(float(i)/32-.25f);
            vec3 n(std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b));
            vertices.push_back({n*sp::radius,n,{}});
            uint32_t u=start+i*24+j,v=start+i*24+(j+1)%24;
            if (i<16) quad(u,u+24,v+24,v);
        }
        felt=finish({.79f,.99f,.036f});
        auto curve=[](float a) {
            float b=.77f*std::cos(2*a);
            return vec3(std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b))*sp::radius;
        };
        for (int j=0;j<72;++j) bar(curve(tau*j/72),curve(tau*(j+1)/72),.00095f,5);
        seam=finish({.96f,.96f,.86f});
        football();
        // Fishing rod local +Y runs from the cork grip out to the tip.
        shaft(-.35f,.13f,.021f,12);
        bar({0,-.04f,0},{0,-.04f,-.103f},.018f,8);
        bar({-.073f,-.04f,-.103f},{.025f,-.04f,-.103f},.065f,14,true);
        cork=finish({.56f,.29f,.097f});
        shaft(-.364f,-.32f,.026f,12);
        for (float h:{-.17f,.08f,.122f}) shaft(h,h+.014f,.024f,12);
        bar({-.092f,-.04f,-.103f},{-.067f,-.04f,-.103f},.055f,16,true);
        reel=finish({.045f,.06f,.074f});
        bar({0,0,0},{0,1,0},1,8);
        blank=finish({.026f,.066f,.084f});
        bar({0,0,0},{0,1,0},1,5);
        line=finish({.69f,.76f,.72f});
        bar({0,-.052f,0},{0,.051f,0},.038f,12,true);
        bar({0,.051f,0},{0,.113f,0},.011f,8,true);
        float_tip=finish({1,.097f,.015f});
        bar({0,-.081f,0},{0,-.018f,0},.039f,12,true);
        float_base=finish({.99f,.94f,.68f});
        // A small silver trout with a dark back, modelled nose up.
        auto body=[&](int side,int i) {
            constexpr float y[]{.02f,-.053f,-.147f,-.236f,-.299f,-.36f};
            constexpr float r[]{.006f,.048f,.055f,.036f,.013f,.058f};
            float a=side*tau/10.f;
            return vec3(r[i]*std::sin(a),y[i],.5f*r[i]*std::cos(a));
        };
        for (int band=0;band<2;++band) {
            for (int i=0;i<5;++i) for (int k=0;k<10;++k) {
                if ((k<5)!=bool(band)) continue;
                uint32_t first_v=uint32_t(vertices.size());
                vec3 a=body(k,i),b=body(k+1,i),c=body(k+1,i+1),d=body(k,i+1);
                auto n=glm::normalize(glm::cross(d-a,b-a));
                for (auto v:{a,d,c,b}) vertices.push_back({v,n,{}});
                quad(first_v,first_v+1,first_v+2,first_v+3);
            }
            if (band) scales=finish({.55f,.71f,.64f});
            else back=finish({.067f,.26f,.18f});
        }
        volleyball();
        flying_disc();
    }
    // A volleyball: each side of a cube in three bands, blown up to a sphere, the bands of neighbours across each other.
    void volleyball() {
        constexpr float R=.105f;
        for (int colour=0;colour<3;++colour) {
            for (int side=0;side<6;++side) for (int band=0;band<3;++band) {
                if ((band==1?0:1+(side+band/2)%2)!=colour) continue;
                const int ax=side/2;
                vec3 n(0),u(0),w(0);
                n[ax]=side%2?-1.f:1.f; u[(ax+1)%3]=1; w=glm::cross(n,u);
                constexpr int N=5;
                auto at=[&](int i,int j) {
                    // (a groove along each band edge)
                    const float a=(-1.f+2.f*(float(band)+float(i)/N)/3.f)*.7853982f,b=(-1.f+2.f*float(j)/12.f)*.7853982f;
                    return glm::normalize(n+u*std::tan(a)+w*std::tan(b));
                };
                const uint32_t start=uint32_t(vertices.size());
                for (int i=0;i<=N;++i) for (int j=0;j<=12;++j) {
                    const bool edge=i==0||i==N||j==0||j==12;
                    const vec3 p=at(i,j);
                    vertices.push_back({p*(edge?R-.0018f:R),edge?glm::normalize(p+(at(std::clamp(i,1,N-1),std::clamp(j,1,11))-p)*-2.2f):p,{}});
                    if (i<N && j<12) { const uint32_t q=start+uint32_t(i*13+j); quad(q,q+13,q+14,q+1); }
                }
            }
            if (colour==0) ball_white=finish({.90f,.89f,.84f});
            else if (colour==1) ball_a=finish({.93f,.62f,.05f});
            else ball_b=finish({.03f,.16f,.50f});
        }
    }
    // A flying disc: a shallow dome with a rolled rim; hollow underneath.
    void flying_disc() {
        auto lathe=[&](std::initializer_list<glm::vec2> line,float out) {
            const std::vector<glm::vec2> p(line);
            constexpr int S=36;
            const uint32_t start=uint32_t(vertices.size());
            for (size_t k=0;k<p.size();++k) {
                const glm::vec2 d=p[std::min(k+1,p.size()-1)]-p[k?k-1:0];
                const glm::vec2 m=glm::normalize(glm::vec2(-d.y,d.x))*out;
                for (int s=0;s<=S;++s) {
                    const float a=tau*s/S;
                    vertices.push_back({{p[k].x*std::cos(a),p[k].y,p[k].x*std::sin(a)},{m.x*std::cos(a),m.y,m.x*std::sin(a)},{}});
                    if (k+1<p.size() && s<S) { const uint32_t q=start+uint32_t(k*(S+1)+s); quad(q,q+1,q+S+2,q+S+1); }
                }
            }
        };
        lathe({{.0005f,.016f},{.045f,.0158f},{.085f,.0145f},{.113f,.011f},{.128f,.004f},{.1355f,-.005f},{.136f,-.012f},{.133f,-.017f}},1.f);
        disc=finish({.95f,.23f,.10f});
        lathe({{.133f,-.017f},{.128f,-.015f},{.126f,-.003f},{.112f,.008f},{.0005f,.0135f}},1.f);
        disc_in=finish({.80f,.18f,.08f});
    }

    // Truncate each face of an icosahedron into a hexagon and three
    // corners. Five corners around each original vertex form a pentagon.
    void football() {
        constexpr float g=1.618034f;
        const vec3 v[]={{0,1,g},{0,-1,g},{0,1,-g},{0,-1,-g},
                        {1,g,0},{-1,g,0},{1,-g,0},{-1,-g,0},
                        {g,0,1},{g,0,-1},{-g,0,1},{-g,0,-1}};
        auto triangle=[&](vec3 a,vec3 b,vec3 c) {
            if (glm::dot(a,glm::cross(b,c))<0) std::swap(b,c);
            uint32_t i=uint32_t(vertices.size());
            for (vec3 p:{a,b,c,a+b,b+c,c+a}) {
                auto n=glm::normalize(p);
                vertices.push_back({n*npc::football::radius,n,{}});
            }
            indices.insert(indices.end(),{i,i+3,i+5, i+3,i+1,i+4, i+5,i+4,i+2, i+3,i+4,i+5});
        };
        for (bool dark:{false,true}) {
            for (int i=0;i<12;++i) for (int j=i+1;j<12;++j) for (int k=j+1;k<12;++k) {
                vec3 a=v[i],b=v[j],c=v[k];
                if (glm::dot(a,b)<0 || glm::dot(b,c)<0 || glm::dot(c,a)<0) continue;
                auto centre=glm::normalize(a+b+c);
                for (int r=0;r<3;++r) {
                    auto p=glm::normalize(a+a+b),q=glm::normalize(a+a+c);
                    if (dark) triangle(glm::normalize(a),p,q);
                    else {
                        triangle(centre,p,q);
                        triangle(centre,p,glm::normalize(b+b+a));
                    }
                    auto temp=a; a=b; b=c; c=temp;
                }
            }
            if (dark) patches=finish({.016f,.020f,.038f});
            else panels=finish({.88f,.91f,.86f});
        }
    }
};
inline const Kit& kit() {
    static const Kit data;
    return data;
}
} // namespace vibe::sports_pose
