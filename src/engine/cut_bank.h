#pragma once
#include "game/level.h"
#include <glm/glm.hpp>
#include <array>
#include <algorithm>
#include <cmath>

namespace vibe::cutbank {

// Positive curvature turns toward the left bank. Only the opposite side
// takes the current. A low bar or harbour shelf cannot support a turf lip.
inline float erosion(float bend, float lateral, float speed, float rise, float exposure) {
    if (bend * lateral >= 0.f || rise < .75f) return 0.f;
    float turn = glm::smoothstep(.10f, .85f, std::abs(bend));
    float flow = glm::smoothstep(.35f, 1.65f, speed);
    return turn * (.48f + .52f * flow) * glm::smoothstep(.65f, 1.65f, rise) * (.55f + .45f * exposure);
}

// For open shores, require a terrace above a wave-exposed foot.
inline float bluff(float fetch_depth, float rise, float exposure) {
    return glm::smoothstep(.45f, 1.8f, fetch_depth) * glm::smoothstep(1.05f, 3.1f, rise)
           * (1.f - glm::smoothstep(4.5f, 7.f, rise)) * (.35f + .65f * exposure);
}

struct Section {
    float edge, water, crest, back; // local metres, +z toward the water
};
struct Survey {
    float half, wear, phase;
    std::array<Section, 17> line;
};

inline Section sample(const Survey& bank, float t) {
    float f = t * 16.f;
    int i = std::min(int(f), 15);
    const auto& a = bank.line[i];
    const auto& b = bank.line[i+1];
    f -= float(i);
    return {glm::mix(a.edge,b.edge,f), glm::mix(a.water,b.water,f),
            glm::mix(a.crest,b.crest,f), glm::mix(a.back,b.back,f)};
}

// Closed cross-section from the submerged toe up the face, under the
// root mat, over its rim and back down inside the hillside. Erode the
// sand further than the roots. Hide both ends in the original slope.
constexpr unsigned rows = 16;
struct Point { glm::vec3 p; float depth; };
inline std::array<Point, rows> profile(const Survey& bank, float t) {
    Section s = sample(bank,t);
    float x = (2.f*t-1.f)*bank.half;
    // Spread the shoulders of a tall cut along the existing slope.
    float shoulder = glm::clamp(.24f+.29f*(s.crest-s.water)/bank.half,.28f,.47f);
    float end = glm::smoothstep(0.f,shoulder,std::min(t,1.f-t));
    float q = x + bank.phase;
    float scallop = .55f*std::sin(q*1.72f) + .29f*std::sin(q*3.53f) + .16f*std::sin(q*8.46f);
    float wear = bank.wear * (.80f + .20f*std::sin(q*.94f));
    float runoff = glm::smoothstep(.38f,.94f,.66f*std::sin(q*2.85f)+.34f*std::sin(q*6.2f+.9f));
    float slump = glm::smoothstep(.12f,.96f,.78f*std::sin(q*1.14f+2.1f)+.22f*scallop);
    float h = glm::mix(.13f, (s.crest-s.water)*(1.f-.26f*slump-.085f*runoff), end) + .14f*end*scallop;
    float z = s.edge - 1.8f*(1.f-end) - .42f*end*(1.f-bank.wear) + end*(.22f*scallop + .06f*std::sin(5.1f*q) - .22f*slump);
    wear *= 1.f-.74f*slump;
    float lip = std::min(1.15f,h*.53f) * (.17f+wear) * end;
    float notch = std::min(.28f,h*.16f) * end;
    float debris = std::min(h*.38f,.92f) * end * (.14f + slump + .32f*runoff);
    float rill = std::min(h*.14f,.34f) * end * runoff;
    float back = s.edge - 4.8f;
    float top = s.water+h;
    float rear = glm::mix(s.water+.1f, s.back-.28f, end);
    auto point = [=](float y, float front, float depth) {
        return Point{{x,y,front},depth};
    };
    auto face = [=](float f, float offset) {
        return point(s.water+h*f,z+offset,h*(1.f-f));
    };
    return {{
        point(s.water-.62f,z+.22f+debris,h+.62f),
        face(.025f,.14f+debris),
        face(.14f,-notch*.38f+.88f*debris),
        face(.27f,-notch+.54f*debris-.24f*rill),
        face(.42f,-.5f*notch+.11f*scallop+.27f*debris-.72f*rill),
        face(.59f,.14f*lip+.13f*scallop-rill),
        face(.73f,.21f*lip-.71f*rill+.07f*scallop),
        face(.81f,.39f*lip-.34f*rill),
        face(.86f,.86f*lip),
        face(.92f,lip),
        face(.985f,.91f*lip-.04f),
        point(top,z+.58f*lip-.12f,0.f),
        point(top+.045f*scallop*end,z-.53f,0.f),
        point(glm::mix(top,rear,.31f),glm::mix(z,back,.51f),0.f),
        point(rear,back,0.f),
        point(s.water-.62f,back,h+.62f)
    }};
}

inline game::LevelMesh mesh(const Survey& bank, int level) {
    game::LevelMesh m;
    m.tex_albedo = 7; m.tex_normal = -14;
    m.triplanar = true; m.uv_scale = .30f;
    m.fallback = glm::vec3(.39f,.27f,.15f);
    // Shared knots keep the lip in the same place for medium collision
    // and both visible detail transitions.
    unsigned count = 64u >> level;
    m.verts.reserve((count+1)*rows+2);
    m.idx.reserve(6*(count+1)*rows);
    auto vertex = [&](glm::vec3 p, float above_water, float depth) {
        m.verts.push_back({p,glm::vec3(0.f),above_water,depth});
        m.bmin = glm::min(m.bmin,p);
        m.bmax = glm::max(m.bmax,p);
    };
    auto tri = [&](unsigned a, unsigned b, unsigned c) {
        m.idx.insert(m.idx.end(),{a,b,c});
        auto& v = m.verts;
        glm::vec3 n = glm::cross(v[b].p-v[a].p,v[c].p-v[a].p);
        for (auto k : {a,b,c}) v[k].n += n;
    };
    for (unsigned i=0; i<=count; ++i) {
        float t = float(i)/float(count);
        float water = sample(bank,t).water;
        for (auto p : profile(bank,t)) vertex(p.p,p.p.y-water,p.depth);
        if (!i) continue;
        for (unsigned j=0; j<rows; ++j) {
            unsigned a = (i-1)*rows+j, b = (i-1)*rows+(j+1)%rows;
            tri(a,a+rows,b);
            tri(b,a+rows,b+rows);
        }
    }
    for (unsigned start : {0u, count*rows}) {
        unsigned center = unsigned(m.verts.size());
        glm::vec3 p = .5f*(m.verts[start+11].p+m.verts[start+15].p);
        vertex(p, -.22f,.4f);
        for (unsigned j=0; j<rows; ++j) {
            unsigned a=start+j, b=start+(j+1)%rows;
            if (start) tri(center,b,a); else tri(center,a,b);
        }
    }
    // The survey's submerged footprint leaves a narrow strip at the
    // exposed edge beyond the turf grid. Grow short tussocks there and
    // leave the root ends dangling beneath them. Only the close mesh
    // carries these details, so the player collides with soil alone.
    if (level==0) {
        auto strand = [&](glm::vec3 base, glm::vec3 delta, glm::vec3 bend, float width, float type) {
            unsigned k = unsigned(m.verts.size());
            glm::vec3 mid = base+.46f*delta+bend;
            for (int ring=0;ring<2;++ring) {
                for (int j=0;j<3;++j) {
                    float a=2.0943951f*float(j);
                    glm::vec3 r(std::cos(a),0.f,.67f*std::sin(a));
                    vertex((ring?mid:base)+r*width*(ring?.68f:1.f),float(ring)*.55f,type);
                }
            }
            vertex(base+delta,1.f,type);
            auto add = [&](unsigned a, unsigned b, unsigned c) {
                if (delta.y>0.f) tri(k+a,k+b,k+c); else tri(k+c,k+b,k+a);
            };
            add(0,1,2);
            for (unsigned j=0;j<3;++j) {
                unsigned next=(j+1)%3;
                add(j,j+3,next);
                add(next,j+3,next+3);
                add(j+3,6,next+3);
            }
        };
        // One cluster per selected column. Anchor to the actual lip vertices.
        for (unsigned i=5;i<count-5;++i) {
            float q = bank.phase+float(i)*7.731f;
            float patch = .5f+.5f*std::sin(q*.13f+std::sin(q));
            glm::vec3 lip = m.verts[i*rows+10].p;
            glm::vec3 crown = m.verts[i*rows+11].p;
            glm::vec3 root = m.verts[i*rows+8].p;
            if (lip.y-root.y<.095f) continue;
            if (patch>.22f) {
                for (int j=0;j<5;++j) {
                    float a=q+float(j)*2.39996f;
                    glm::vec3 base=glm::mix(lip,crown,.30f+.28f*std::sin(a));
                    glm::vec3 lean(.105f*std::cos(a),0.f,.12f*std::sin(a));
                    float h=(.12f+.16f*patch)*(.85f+.31f*std::cos(a*3.2f));
                    strand(base-glm::vec3(0,.026f,0),lean+glm::vec3(0,h,0),-.20f*lean,.014f,-4.f);
                }
            }
            if (patch<.77f && std::cos(q)>.12f) {
                float len=.19f+.10f*std::cos(q*2.35f)+.11f*patch;
                glm::vec3 stem = root+glm::vec3(0,.04f,-.04f);
                glm::vec3 down(.088f*std::sin(q),-len,.11f);
                glm::vec3 bow(.04f*std::cos(q*.61f),0,.068f);
                strand(stem,down,bow,.011f,-2.f);
                if (len>.23f)
                    strand(stem+down*.46f+bow,glm::vec3(-down.x,-.42f*len,.035f),
                           glm::vec3(.025f*std::sin(q),0,.014f),.006f,-2.f);
            }
        }
    }
    for (auto& v : m.verts) v.n = glm::normalize(v.n);
    return m;
}
} // namespace vibe::cutbank
