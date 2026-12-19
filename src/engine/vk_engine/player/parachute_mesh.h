#pragma once

#include "engine/mesh.h"
#include "game/parachute_cloth.h"

namespace vibe::parachute_mesh {

// The same interpolated eye anchors the cloth, the harness and both
// grips. A bank rotates the suspension frame about the pilot's chest.
template<int detail>
inline void append_surface(std::vector<Vertex>& out, const game::parachute::Canopy* cloth,
                   const game::parachute::Flight& wing, glm::vec3 eye, glm::vec3 camera,
                   float alpha, float pixel_angle) {
    using C = game::parachute::Canopy;
    using V = glm::vec3;
    if ((cloth && cloth->packed) || wing.lines < .025f) return;
    const auto rig = wing.harness(eye);
    const auto frame = wing.suspension(eye);
    const auto& [origin,span,lift,nose] = frame;
    const int stride = cloth ? 1 : 4;
    constexpr int nx = (C::nx-1)*detail+1, ny = (C::ny-1)*detail+1;
    auto index = [](int i,int j,int k) { return i+nx*(j+ny*k); };
    std::array<Vertex, 2*nx*ny> skin;
    for (int k = 0; k < 2; ++k) {
        for (int j = 0; j < C::ny; j+=stride)
            for (int i = 0; i < C::nx; i+=stride) {
                const int ix = C::index(i,j,k);
                const auto p = cloth ? glm::mix(cloth->node[ix].last,cloth->node[ix].p,alpha) : C::shape(wing,i,j,k);
                skin[index(i*detail,j*detail,k)] = {frame.world(p), V(4.f+k,0,0),
                            {float(i)/(C::nx-1), float(j)/(C::ny-1)}};
            }
        if constexpr (detail==2) {
            // Interpolate across each cell separately to keep the tension
            // creases at the ribs. Both faces use identical tail stencils.
            auto half = [&](int n,int step,bool first,bool last) {
                const auto& a=skin[n-step];
                const auto& b=skin[n+step];
                V curve=(a.position+b.position)*.5f;
                if (!first) curve+=(a.position-skin[n-3*step].position)*.0625f;
                else curve+=(b.position-a.position)*.0625f;
                if (!last) curve+=(b.position-skin[n+3*step].position)*.0625f;
                else curve+=(a.position-b.position)*.0625f;
                skin[n]={curve,V(4.f+k,0,0),{float(n%nx)/(nx-1),float(n/nx%ny)/(ny-1)}};
            };
            for (int j=0;j<ny;j+=2)
                for (int i=1;i<nx;i+=2) half(index(i,j,k),1,i%8==1,i%8==7);
            for (int j=1;j<ny;j+=2)
                for (int i=0;i<nx;++i) half(index(i,j,k),nx,j==1,j==ny-2);
        }
    }
    auto at = [&](int i,int j,int k=1) { return skin[index(i,j,k)].position; };
    auto point = [&](int i,int j,int k=1) { return at(detail*i,detail*j,k); };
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
        for (int j = stride; j < ny; j+=stride)
            for (int i = stride; i < nx; i+=stride) {
                const auto* p = &skin[index(i-stride,j-stride,k)];
                const int b = nx*stride;
                out.insert(out.end(), {p[0],p[stride],p[b+stride],p[0],p[b+stride],p[b]});
            }
    };
    const int near_side = glm::dot(camera-point(16,4),lift) < 0.f ? 1 : 0;
    if (!cloth) {
        panel(near_side);
        for (int i : {0, 12, 24, 36}) cord(origin,at(i,4),.007f);
        return;
    }
    panel(1-near_side);
    for (int i : {0, nx-1})
        for (int j = 1; j < ny; ++j)
            quad(at(i,j-1),at(i,j),at(i,j,0),at(i,j-1,0),7.f);
    for (int i = 1; i < nx; ++i) {
        const V inset = nose * (.12f * wing.fill);
        const V a = at(i-1,0), b = at(i,0), c = at(i,0,0), d = at(i-1,0,0);
        quad(a-inset,b-inset,c-inset,d-inset,6.f);
        quad(a,b,b-inset,a-inset,3.f);
        quad(d,c,c-inset,d-inset,3.f);
        if (i==1) quad(a,d,d-inset,a-inset,7.f);
        if (i%(4*detail) == 0) {
            quad(b,c,c-inset,b-inset,7.f);
            cord(b,c,.015f,7.f);
        }
    }
    panel(near_side);
    if constexpr (detail==2) {
        // Double the fabric around each line tab. The tapes follow
        // the curved cell seams even with one brake fully drawn.
        const V bias=lift*((near_side ? -.003f : .003f)*wing.fill);
        for (int i=0;i<nx;i+=8) {
            for (int j=1;j<ny;++j)
                cord(at(i,j-1,near_side)+bias,at(i,j,near_side)+bias,.011f,7.f);
            if (near_side) for (int j : {2,10}) {
                const V tab=at(i,j)+bias;
                const V dx=span*(.048f*wing.fill), dz=nose*(.074f*wing.fill);
                quad(tab-dx,tab+dz,tab+dx,tab-dz,3.f);
                cord(tab,tab-lift*(.044f*wing.lines),.014f,7.f);
            }
        }
    }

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

inline void append(std::vector<Vertex>& out,const game::parachute::Canopy* cloth,
                   const game::parachute::Flight& wing,glm::vec3 eye,glm::vec3 camera,
                   float alpha,float pixel_angle,bool close=false) {
    if (close && cloth)
        append_surface<2>(out,cloth,wing,eye,camera,alpha,pixel_angle);
    else append_surface<1>(out,cloth,wing,eye,camera,alpha,pixel_angle);
}

} // namespace vibe::parachute_mesh
