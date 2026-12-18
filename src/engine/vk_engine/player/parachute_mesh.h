#pragma once

#include "engine/mesh.h"
#include "game/parachute_cloth.h"

namespace vibe::parachute_mesh {

// The same interpolated eye anchors the cloth, the harness and both
// grips. A bank rotates the suspension frame about the pilot's chest.
inline void append(std::vector<Vertex>& out, const game::parachute::Canopy& cloth,
                   const game::parachute::Flight& wing, glm::vec3 eye, glm::vec3 camera,
                   float alpha, float pixel_angle) {
    using C = game::parachute::Canopy;
    using V = glm::vec3;
    if (cloth.packed || wing.lines < .025f) return;
    const V up{0,1,0}, f = wing.forward(), r = wing.lateral();
    const auto rig = wing.harness(eye);
    const V origin = rig.origin;
    const float sn = std::sin(wing.bank), cs = std::cos(wing.bank);
    const V span = r*cs - up*sn, normal = r*sn + up*cs;
    const float tilt = .4f * wing.pitch;
    const V lift = normal*std::cos(tilt) + f*std::sin(tilt);
    const V nose = f*std::cos(tilt) - normal*std::sin(tilt);

    std::array<Vertex, 2*C::skin> skin;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < C::ny; ++j)
            for (int i = 0; i < C::nx; ++i) {
                const int ix = C::index(i,j,k);
                const auto& n = cloth.node[ix];
                const auto p = glm::mix(n.last,n.p,alpha);
                skin[ix] = {origin + span*p.x + lift*p.y + nose*p.z, V(4.f+k,0,0),
                            {float(i)/(C::nx-1), float(j)/(C::ny-1)}};
            }
    auto point = [&](int i, int j, int k = 1) { return skin[C::index(i,j,k)].position; };
    auto quad = [&](V a, V b, V c, V d, float design) {
        const V kind(design,0,0);
        const Vertex p{a,kind,{0,0}}, q{b,kind,{1,0}}, s{c,kind,{1,1}}, t{d,kind,{0,1}};
        out.insert(out.end(), {p,q,s,p,s,t});
    };
    auto cord = [&](V a, V b, float radius, float design = 3.f) {
        const V side = glm::cross(b-a,camera-a);
        const V unit = side / std::max(.00001f, glm::length(side));
        if (radius < .01f) {
            // Cover at least a pixel even at half render scale. The
            // fragment shader attenuates the edges of these wider strips.
            const V wa = unit * std::max(radius, glm::distance(camera,a)*pixel_angle*.92f);
            const V wb = unit * std::max(radius, glm::distance(camera,b)*pixel_angle*.92f);
            quad(a-wa,a+wa,b+wb,b-wb,design == 7.f ? 9.f : 8.f);
        } else {
            const V w = unit*radius;
            quad(a-w,a+w,b+w,b-w,design);
        }
    };

    // The cloth pass tests scene depth but doesn't write it. Draw the
    // far skin first, then the end ribs, recessed mouths and near skin.
    auto panel = [&](int k) {
        for (int j = 1; j < C::ny; ++j)
            for (int i = 1; i < C::nx; ++i) {
                const auto* p = &skin[C::index(i-1,j-1,k)];
                out.insert(out.end(), {p[0],p[1],p[C::nx+1],p[0],p[C::nx+1],p[C::nx]});
            }
    };
    const int near_side = glm::dot(camera-point(C::nx/2,4),lift) < 0.f ? 1 : 0;
    panel(1-near_side);
    for (int i : {0, C::nx-1})
        for (int j = 1; j < C::ny; ++j)
            quad(point(i,j-1),point(i,j),point(i,j,0),point(i,j-1,0),7.f);
    for (int i = 1; i < C::nx; ++i) {
        const V inset = nose * (.12f * wing.fill);
        const V a = point(i-1,0), b = point(i,0), c = point(i,0,0), d = point(i-1,0,0);
        quad(a-inset,b-inset,c-inset,d-inset,6.f);
        quad(a,b,b-inset,a-inset,3.f);
        quad(d,c,c-inset,d-inset,3.f);
        if (i==1) quad(a,d,d-inset,a-inset,7.f);
        if (i%4 == 0) {
            quad(b,c,c-inset,b-inset,7.f);
            cord(b,c,.015f,7.f);
        }
    }
    panel(near_side);

    // Reserve container and shoulder webbing, following the swinging
    // torso. Taper the top flap at the neck.
    const V back = origin - rig.forward*.245f;
    const V l = back - rig.right*.155f, rr = back + rig.right*.155f;
    const V top = rig.up*.074f, low = -rig.up*.365f, depth = rig.forward*.155f;
    quad(l+low,rr+low,rr+top,l+top,3.f);
    quad(l+top,rr+top,rr+top+depth,l+top+depth,3.f);
    quad(l+low,rr+low,rr+low+depth,l+low+depth,3.f);
    for (const V& end : {l,rr}) {
        quad(end+top,end+low,end+low+depth,end+top+depth,3.f);
        cord(end+top,back-rig.up*.1f,.014f,7.f);
        cord(end+low,back-rig.up*.1f,.017f);
    }

    // Low-stretch lines cascade from front and rear risers to the lower
    // skin at reinforced ribs. Steering lines fan out to the brake tail.
    for (int h = 0; h < 2; ++h) {
        const float side = h ? 1.f : -1.f;
        const V shoulder = origin + rig.right*(side*.19f) + rig.up*.07f;
        const V hip = origin + rig.right*(side*.15f) - rig.up*.4f;
        const V grip = rig.grip(h,h ? wing.right : wing.left,wing.front);
        const int tip = h ? C::nx-1 : 0, dir = h ? -4 : 4;
        const V chest = origin + rig.right*(side*.14f) + rig.forward*.15f;
        cord(hip,chest,.034f);
        cord(chest,shoulder,.036f);
        cord(shoulder,(h ? rr : l)+top,.037f);
        cord(hip,(h ? rr : l)+low,.043f);
        for (int row : {1,5}) {
            const V riser = shoulder + (span*(side*.14f) + lift*.67f + nose*(row==1 ? .13f : -.06f))*wing.lines;
            cord(shoulder,riser,.024f);
            for (int g = 0; g < 2; ++g) {
                const int first = g ? 2 : 0, last = g ? 4 : 1;
                const V fork = glm::mix(riser,point(tip+dir*((first+last)/2),row),.48f);
                cord(riser,fork,.008f);
                for (int line = first; line <= last; ++line)
                    cord(fork,point(tip+dir*line,row),.006f);
            }
        }
        const V splitter = glm::mix(grip,point(tip+dir,8),.64f);
        cord(grip,splitter,.008f,7.f);
        for (int i = 0; i < 4; ++i)
            cord(splitter,point(tip+dir*i,8),.006f);
        cord(grip-rig.forward*.062f,grip+rig.forward*.062f,.022f,7.f);
    }
}

} // namespace vibe::parachute_mesh
