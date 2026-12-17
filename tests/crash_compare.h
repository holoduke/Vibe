#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <vector>

// Deterministic orthographic depth images of the actual test triangles.
// Both states use the original vehicle's framing and millimetre positions.
namespace crash_review {
struct Surface {
    static constexpr int W=360,H=180;
    struct Pixel { float depth=-1e6f; unsigned char light=0; };
    std::vector<Pixel> pixels=std::vector<Pixel>(W*H);
    glm::vec3 centre;
    float scale;
    Surface(glm::vec3 lo,glm::vec3 hi) : centre((lo+hi)*.5f) {
        const auto d=hi-lo;
        scale=std::min((W-22)/(.855f*d.z+.52f*d.x),(H-14)/(.96f*d.y+.26f*(.855f*d.x+.52f*d.z)));
    }
    glm::vec3 project(glm::vec3 p) const {
        p=(p-centre)*scale;
        float z=.855f*p.x-.52f*p.z;
        return {W*.5f+.855f*p.z+.52f*p.x,H*.5f-.966f*p.y+.259f*z,.966f*z+.259f*p.y};
    }
    void add(glm::vec3 pa,glm::vec3 pb,glm::vec3 pc) {
        const auto a=project(pa),b=project(pb),c=project(pc);
        if (!std::isfinite(a.x+a.y+a.z+b.x+b.y+b.z+c.x+c.y+c.z)) return;
        const auto u=b-a,v=c-a,n=glm::cross(u,v);
        if (std::abs(n.z)<1.e-6f) return;
        const float k=1/n.z;
        const auto lo=glm::max(glm::min(a,glm::min(b,c)),glm::vec3(0));
        const auto hi=glm::min(glm::max(a,glm::max(b,c)),glm::vec3(W-1,H-1,1e6f));
        const auto norm=glm::normalize(n)*(n.z<0 ? -1.f:1.f);
        const auto light=static_cast<unsigned char>(std::clamp(115.f+133.f*glm::dot(norm,glm::vec3(-.43f,-.79f,.42f)),20.f,255.f));
        for (int y=int(lo.y);y<=hi.y;++y) for (int x=int(lo.x);x<=hi.x;++x) {
            const float s=((x-a.x)*v.y-(y-a.y)*v.x)*k;
            const float t=((y-a.y)*u.x-(x-a.x)*u.y)*k;
            if (s<0 || t<0 || s+t>1) continue;
            const float z=a.z+s*u.z+t*v.z;
            auto& out=pixels[y*W+x];
            if (z>out.depth) out={z,light};
        }
    }
    // Runs of equal intensity. Separate geometry displacement from a
    // lighting change or a small difference in triangle orientation.
    float write(std::ostream& out,const Surface& bent) const {
        int visible=0,changed=0;
        for (int view=0;view<3;++view) {
            out<<",[";
            int value=-1,count=0;
            for (size_t i=0;i<pixels.size();++i) {
                const auto& a=pixels[i]; const auto& b=bent.pixels[i];
                const bool occupied=a.light || b.light;
                const float delta=std::abs(a.depth-b.depth)/scale;
                if (view==2 && occupied) {
                    ++visible;
                    if (delta>.05f) ++changed;
                }
                const int v=view==0 ? a.light:view==1 ? b.light:
                    !occupied ? 0:delta>.05f ? (b.light ? 255:254):1+a.light/3;
                if (value==v) ++count;
                else {
                    if (count) out<<(count*256+value)<<',';
                    value=v; count=1;
                }
            }
            out<<(count*256+value)<<']';
        }
        return float(changed)/std::max(1,visible);
    }
};
}
