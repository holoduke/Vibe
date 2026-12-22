#pragma once
#include "engine/gallery_damage.h"
#include "game/level.h"
#include <string_view>

namespace vibe::gallery_targets {

namespace detail {
using Vertex = game::LevelVertex;
using Mesh = game::LevelMesh;
constexpr int sides = 10;
using Ring = std::array<glm::vec2,sides>;

inline Ring outline(float phase) {
    Ring r;
    for (int i=0;i<sides;++i) {
        const float a = phase + 6.2831853f*float(i)/sides;
        // A slightly uneven but still convex opening for the half-plane cuts.
        const float radius=.95f+.05f*std::sin(float(i)*2.46f+phase*2.7f);
        r[i] = glm::vec2(std::cos(a),std::sin(a))*radius;
    }
    return r;
}

inline Vertex between(const Vertex& a, const Vertex& b, float t) {
    return {glm::mix(a.p,b.p,t),glm::mix(a.n,b.n,t),glm::mix(a.u,b.u,t),glm::mix(a.v,b.v,t)};
}

// Split a triangle by each side of the bore. The outside fragments are
// finished, only the convex remainder needs testing against the next side.
// Interpolate UVs and normals on the original sheet, including the bevels.
inline void cut(Mesh& m, const Mark& mark, const Ring& ring, float r, bool metal) {
    std::vector<uint32_t> indices;
    indices.reserve(m.idx.size()+96);
    std::array<uint32_t,sides+4> a{}, b{}, outside{};
    const auto offset = [&](uint32_t i) {
        const auto p = m.verts[i].p;
        return glm::vec2(p)-mark.at(p.z);
    };
    for (size_t j=0; j+2<m.idx.size(); j+=3) {
        std::copy_n(m.idx.begin()+j,3,a.begin());
        const auto lo=glm::min(offset(a[0]),glm::min(offset(a[1]),offset(a[2])));
        const auto hi=glm::max(offset(a[0]),glm::max(offset(a[1]),offset(a[2])));
        if (lo.x>r || lo.y>r || hi.x< -r || hi.y< -r ||
            (metal && std::abs(m.verts[a[0]].p.z-mark.point.z)>.034f)) {
            indices.insert(indices.end(),a.begin(),a.begin()+3);
            continue;
        }
        int n=3;
        for (int s=0; s<sides && n>=3; ++s) {
            const auto v = ring[s], edge = ring[(s+1)%sides]-v;
            auto distance = [&](uint32_t i) {
                const auto p = offset(i)-r*v;
                return edge.x*p.y-edge.y*p.x;
            };
            int ni=0, no=0;
            uint32_t prev=a[n-1];
            float dp=distance(prev);
            for (int k=0;k<n;++k) {
                const uint32_t cur=a[k];
                const float dc=distance(cur);
                if ((dp<0.f) != (dc<0.f)) {
                    const uint32_t ix=uint32_t(m.verts.size());
                    m.verts.push_back(between(m.verts[prev],m.verts[cur],dp/(dp-dc)));
                    b[ni++]=ix;
                    outside[no++]=ix;
                }
                if (dc<0.f) outside[no++]=cur;
                else b[ni++]=cur;
                prev=cur;
                dp=dc;
            }
            for (int k=2;k<no;++k)
                indices.insert(indices.end(),{outside[0],outside[k-1],outside[k]});
            a.swap(b);
            n=ni;
        }
    }
    m.idx.swap(indices);
}

// Small, flat-shaded facets catch light differently around a torn edge.
inline void facet(Mesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 toward) {
    auto n=glm::cross(b-a,c-a);
    if (glm::dot(n,n)<1e-18f) return;
    if (glm::dot(n,toward)<0.f) { std::swap(b,c); n=-n; }
    n=glm::normalize(n);
    for (auto v : {a,b,c}) {
        m.idx.push_back(uint32_t(m.verts.size()));
        m.verts.push_back({v,n,v.x,v.y});
        m.bmin=glm::min(m.bmin,v);
        m.bmax=glm::max(m.bmax,v);
    }
}

inline void relief(Mesh& m, int id, std::string_view mat, const Mark& mark, const Ring& ring) {
    const bool metal=steel(id);
    const float sign=mark.back ? -1.f : 1.f;
    const glm::vec3 front(0,0,-sign);
    const float depth=2.f*half(id).z;
    auto vertex=[&](int i, float radius, float height) {
        const float z=mark.point.z+height*sign;
        return glm::vec3(mark.at(z) + ring[i]*(radius*mark.radius),z);
    };
    // Two bands of raw metal around a shallow concave pit, or the inside
    // wall of a wooden bore, with fibres pulled up on the exit side.
    for (int i=0;i<sides;++i) {
        const int j=(i+1)%sides;
        const float noise=.5f+.5f*std::sin(i*77.39f+mark.phase*3.1f);
        const auto radial=glm::vec3(ring[i]+ring[j],0);
        auto band=[&](float r0,float h0,float r1,float h1,glm::vec3 n) {
            const auto a=vertex(i,r0,h0), b=vertex(j,r0,h0);
            const auto c=vertex(j,r1,h1), d=vertex(i,r1,h1);
            facet(m,a,b,c,n);
            facet(m,c,d,a,n);
        };
        if (metal) {
            const float lip=mark.back ? -.0015f : -.008f;
            if (mat=="steel") {
                band(1.f,0.f,.85f,lip,front);
                band(.85f,lip,.36f,.004f,front);
                facet(m,vertex(i,.85f,lip),vertex(j,.85f,lip),
                      vertex(i,1.08f+.58f*noise,lip-.0006f),front);
            } else if (mat=="ink") {
                facet(m,vertex(i,.36f,.004f),vertex(j,.36f,.004f),vertex(i,0,.007f),front);
                if (noise>.58f)
                    facet(m,vertex(i,.88f,lip-.0004f),vertex(j,.92f,lip-.0004f),
                          vertex(i,1.15f+.32f*noise,lip-.001f),front);
            }
            continue;
        }
        const float paper = mark.back ? depth : 0.f;
        const float outward = mark.back ? 1.f : -1.f;
        if (mat=="ink") {
            band(1.f,0,1.f,depth,-radial);
        } else if (mat=="oak") {
            const float end=mark.back ? 0.f : depth;
            const float out=mark.back ? -1.f : 1.f;
            band(1.f,paper,1.38f,paper+outward*.003f,front*sign);
            facet(m,vertex(i,1.f,end),vertex(j,1.f,end),
                  vertex(i,1.22f+.76f*noise,end+out*(.004f+.016f*noise)),-front*sign);
            if (noise>.64f)
                facet(m,vertex(i,1.8f,end+out*.005f),vertex(j,1.25f,end),vertex(i,.84f,end),-front*sign);
        } else if (mat=="paper") {
            // Light paper under a torn printed face, with irregular folded tabs.
            const float h=paper+outward*.003f;
            const float z=paper+outward*(.0095f+.007f*noise);
            const auto tip=vertex(i,1.45f+1.12f*noise,z);
            facet(m,vertex(i,1.35f,h),vertex(j,1.35f,h),tip,front*sign);
            if (noise>.45f)
                facet(m,vertex(j,1.34f,h),vertex(j,1.55f,z),tip,front*sign);
            if (noise>.75f)
                facet(m,vertex(j,1.45f,z),vertex(j,.9f,z),tip,front*sign);
        }
    }
}

} // namespace detail

// Apply a shot to all material layers of a single panel in its original frame.
// The source stays pristine for rebuilding after repeat hits and streaming.
inline game::LevelMesh damaged(const game::LevelMesh& source, std::string_view mat,
                               int id, const Panel& panel) {
    auto mesh=source;
    for (const auto& mark : panel.marks) {
        const auto ring=detail::outline(mark.phase);
        const float scale = steel(id) ? (mat=="steel" ? 1.f : 1.18f)
                                      : (mat=="oak" ? 1.f : mat=="paper" ? 1.36f : 1.75f);
        detail::cut(mesh,mark,ring,mark.radius*scale,steel(id));
        detail::relief(mesh,id,mat,mark,ring);
    }
    return mesh;
}
} // namespace vibe::gallery_targets
