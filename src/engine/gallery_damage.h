#pragma once
#include "engine/gallery_targets.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace vibe::gallery_targets {
// The stand numbers are shared with tools/gallery/make_gallery.py. All points
// including the vertices of a panel are in the package's own coordinate system.
constexpr int count = 2 * int(std::size(lanes));
constexpr bool steel(int id) { return (id & 1) != 0; }
inline glm::vec3 centre(int id) {
    const auto& l = lanes[id/2];
    return steel(id) ? glm::vec3(l.x+1.18f,1.33f,l.steel+1.03f)
                     : glm::vec3(l.x,1.45f,l.card+1.045f);
}
inline glm::vec3 half(int id) {
    return steel(id) ? glm::vec3(.29f,.35f,.03f) : glm::vec3(.42f,.61f,.045f);
}
inline glm::vec3 fastener(int id, int side) {
    const auto c = centre(id);
    return {c.x + (side ? 1.f : -1.f)*(steel(id) ? .21f : .31f),
            steel(id) ? 1.60f : 2.f, c.z - half(id).z};
}
inline glm::mat4 about(glm::vec3 pivot, float angle, glm::vec3 axis) {
    return glm::translate(glm::rotate(glm::translate(glm::mat4(1),pivot),angle,axis),-pivot);
}

struct Hit {
    int id = -1;
    glm::vec3 point{}, direction{}, normal{};   // rest pose point and direction, world normal
    float t = 1.f;
};
struct Mark {
    glm::vec3 point;
    glm::vec2 slope;    // horizontal and vertical run per metre into the panel
    float radius, phase;
    bool back;
    glm::vec2 at(float z) const { return glm::vec2(point) + slope*(z-point.z); }
};

struct Panel {
    std::vector<Mark> marks;
    unsigned revision = 0, broken = 0;
    float swing = 0, omega = 0, lean = 0, lean_rate = 0;
    glm::vec3 launch{}, spin{};
    bool moving = false;
    glm::mat4 pose{1.f}, sling{1.f};

    // The projected bore passes through both faces. A grazing shot or a
    // shot catching a different edge of the exit can still cut fresh wood.
    bool open(int id, glm::vec3 p, glm::vec3 d) const {
        if (steel(id) || std::abs(d.z) < 1e-5f) return false;
        const auto exit = p + d*((2.f*(centre(id).z-p.z))/d.z);
        for (const auto& m : marks) {
            const float r = m.radius*.85f;
            if (glm::distance(glm::vec2(p),m.at(p.z)) < r &&
                glm::distance(glm::vec2(exit),m.at(exit.z)) < r) return true;
        }
        return false;
    }

    void strike(const Hit& h, float strength) {
        const int id = h.id;
        const float side = h.direction.z < 0.f ? -1.f : 1.f;
        const auto c = centre(id);
        const auto d = h.point - c;
        const float kick = strength * side * std::abs(h.direction.z);
        if (broken != 3) {
            // Torque about the top rail. A low hit has a longer lever arm.
            const float arm = steel(id) ? .71f-d.y : .55f-d.y;
            omega = std::clamp(omega - kick*arm*(steel(id) ? .78f : .32f),-1.42f,1.42f);
            for (int i=0; i<2; ++i)
                if (glm::distance(glm::vec2(h.point),glm::vec2(fastener(id,i))) < .054f)
                    broken |= 1u<<i;
            if (broken == 3) {
                // Continue the motion of the centre about the last fastener
                // and add the impulse at the point where it let go.
                const glm::mat3 rotation(pose);
                const auto arm_world=rotation*(c-fastener(id,h.point.x>c.x));
                spin=glm::vec3(omega,0,lean_rate);
                const auto impulse=rotation*h.direction*strength*(steel(id) ? .55f : .91f);
                launch=glm::cross(spin,arm_world)+impulse;
                spin+=glm::cross(rotation*d,impulse)*(steel(id) ? 13.f : 5.f);
            }
            moving = true;
        }
        // Keep the bevel intact. Edge hits still kick the target and throw chips.
        const auto edge = glm::vec2(half(id))-glm::abs(glm::vec2(d));
        const float variation=.94f+.09f*std::sin(float(revision)*13.17f);
        const float radius = std::min({(steel(id) ? .022f : .0082f)*strength*variation,
                                       edge.x*.44f,edge.y*.44f});
        if (radius < .003f) return;
        auto slope = glm::vec2(h.direction)/h.direction.z;
        const float travel = 2.f*half(id).z;
        const auto limit = glm::max(edge - glm::vec2(radius*1.6f),glm::vec2(0))/travel;
        slope = glm::clamp(slope,-limit,limit);
        // Keep repeated hits at the same spot from piling up coincident rims.
        for (auto& m : marks) {
            if (glm::distance(m.at(h.point.z),glm::vec2(h.point)) > (radius+m.radius)*.65f) continue;
            m.radius = std::max(m.radius,std::min({m.radius*1.12f, radius*1.6f, edge.x*.44f, edge.y*.44f}));
            ++revision;
            return;
        }
        if (marks.size() == 64) marks.erase(marks.begin());
        marks.push_back({h.point,slope,radius,2.399963f*float(++revision),side<0});
    }

    // Substep the pendulum to keep the kick consistent across frame rates.
    void swing_step(int id, float dt) {
        if (!moving || broken==3) return;
        const auto c = centre(id);
        const bool metal = steel(id);
        const auto pivot = glm::vec3(c.x,metal ? 2.04f : 2.f,c.z);
        const auto anchor = fastener(id,broken==1);
        const float rest = broken == 0 ? 0.f : std::atan2(anchor.x-c.x,anchor.y-c.y);
        for (float left=std::min(dt,.12f); left>0.f; left-=1.f/120.f) {
            const float h = std::min(left,1.f/120.f);
            omega -= ((metal ? 13.5f : 58.f)*std::sin(swing) + (metal ? 2.3f : 5.f)*omega)*h;
            swing += omega*h;
            lean_rate += (19.f*std::sin(rest-lean) - 3.4f*lean_rate)*h;
            lean += lean_rate*h;
        }
        if (std::abs(swing)+std::abs(omega)+std::abs(lean-rest)+std::abs(lean_rate)<.001f) {
            swing = omega = lean_rate = 0.f;
            lean = rest;
            moving = false;
        }
        sling = about(pivot,swing,{1,0,0});
        pose = sling * about(anchor,lean,{0,0,1});
    }
};

struct Range {
    bool active = false;
    std::array<Panel,count> panels;
    Hit trace(glm::vec3 start, glm::vec3 segment, float end) const {
        Hit result;
        result.t = std::min(end,1.f);
        if (std::max(start.x,start.x+segment.x)<-24.f || std::min(start.x,start.x+segment.x)>1.f ||
            std::max(start.z,start.z+segment.z)<9.f || std::min(start.z,start.z+segment.z)>103.f) return result;
        for (int i=0; i<count; ++i) {
            const auto& panel = panels[i];
            const auto c = centre(i), size = half(i);
            const auto inv = glm::transpose(glm::mat3(panel.pose));
            const auto a = inv*(start-glm::vec3(panel.pose[3]));
            const auto d = inv*segment;
            if (std::abs(d.z) < 1e-6f) continue;
            const float side = d.z>0.f ? -1.f : 1.f;
            const float t = (c.z+side*size.z-a.z)/d.z;
            if (t<0.f || t>result.t) continue;
            const auto p = a+t*d;
            if (std::abs(p.x-c.x)>size.x || std::abs(p.y-c.y)>size.y || panel.open(i,p,d)) continue;
            result = {i,p,glm::normalize(d),glm::vec3(panel.pose[2])*side,t};
        }
        return result;
    }
};

// Owned by the gameplay thread. Streaming can replace the GPU copies without
// losing the state of any of the twelve stands.
inline Range& session() { static Range range; return range; }

} // namespace vibe::gallery_targets
