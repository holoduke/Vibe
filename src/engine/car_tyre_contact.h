#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vibe::car_response {

// One finite-width tyre against the triangles of a deformed sill or end
// panel. A whole contact patch gets one impulse, including on the diagonal
// shared by two triangles. Positions are relative to the struck chassis.
struct PanelContact {
    size_t id[3]{};
    glm::vec3 weight{0}, normal{0}, point{0};
    float depth=0;
    glm::vec3 spin_arm{0};   // patch velocity per rad/s at the shoulder
};

struct TyreSurface {
    glm::vec3 hub, axle;
    float radius, half_width;

    void test(PanelContact& hit, const glm::vec3* x,
              size_t i, size_t j, size_t k, glm::vec3 outside) const {
        const auto p=x[i], e=x[j]-p, f=x[k]-p;
        glm::vec3 n=glm::cross(e,f);
        const float area2=glm::dot(n,n);
        if (area2<1.e-10f) return;
        // The normal points from the rubber into the panel. Ignore a
        // folded triangle seen from inside and the opposite face of a car.
        n *= (glm::dot(n,outside)>0 ? -1.f:1.f)/std::sqrt(area2);
        const float gap=glm::dot(n,p-hub);
        if (gap<=0 || gap>radius+half_width) return;

        // Support on a rounded shoulder. When the axle lies in the panel
        // the centre of the tread carries the load. A nearly parallel
        // sidewall has a flat contact patch centred on the hub.
        const float axial=glm::dot(axle,n);
        const glm::vec3 radial=n-axial*axle;
        const glm::vec3 arm=radial*(radius/std::max(.08f,glm::length(radial)))
                            + axle*(half_width*std::clamp(axial/.15f,-1.f,1.f));
        const float penetration=glm::dot(n,arm)-gap;
        if (penetration<=hit.depth) return;
        const glm::vec3 q=hub+arm-penetration*n;
        const float ee=glm::dot(e,e), ef=glm::dot(e,f), ff=glm::dot(f,f);
        const float u=glm::dot(q-p,e), v=glm::dot(q-p,f);
        const float a=(ff*u-ef*v)/area2, b=(ee*v-ef*u)/area2;
        if (a<-.0001f || b<-.0001f || a+b>1.0001f) return;
        const glm::vec3 w=glm::max(glm::vec3(1-a-b,a,b),glm::vec3(0));
        hit={{i,j,k},w/(w.x+w.y+w.z),n,q,penetration,glm::cross(arm,axle)};
    }

    PanelContact against(const glm::vec3* points, size_t count, const glm::mat3& frame) const {
        PanelContact hit;
        if (count<8 || count%4!=0 || radius<=0 || half_width<=0) return hit;
        const float limit2=radius*radius+half_width*half_width;
        auto quad=[&](size_t a,size_t b,size_t c,size_t d,glm::vec3 out) {
            const auto lo=glm::min(glm::min(points[a],points[b]),glm::min(points[c],points[d]));
            const auto hi=glm::max(glm::max(points[a],points[b]),glm::max(points[c],points[d]));
            const auto separation=hub-glm::clamp(hub,lo,hi);
            if (glm::dot(separation,separation)>limit2) return;
            test(hit,points,a,b,d,out);
            test(hit,points,a,d,c,out);
        };
        for (size_t i=0;i+4<count;i+=4) {
            quad(i,i+2,i+4,i+6,-frame[0]);
            quad(i+1,i+3,i+5,i+7,frame[0]);
            // Exposed tread can meet the floor of a high bed or run
            // over a bonnet. The finite patch still supplies one load.
            quad(i,i+1,i+4,i+5,-frame[1]);
            quad(i+2,i+3,i+6,i+7,frame[1]);
        }
        quad(0,1,2,3,-frame[2]);
        quad(count-4,count-3,count-2,count-1,frame[2]);
        return hit;
    }
};
}
