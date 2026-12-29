#pragma once
#include "game/level.h"
#include <glm/glm.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>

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
    int order = 0;                  // which beds it was cut through (0 .. kOrders-1): bed_place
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
    float shoulder = glm::clamp(.33f+.29f*(s.crest-s.water)/bank.half,.38f,.49f);
    float end = glm::smoothstep(0.f,shoulder,std::min(t,1.f-t));
    float q = x + bank.phase;
    float scallop = .55f*std::sin(q*1.72f) + .29f*std::sin(q*3.53f) + .16f*std::sin(q*8.46f);
    float wear = bank.wear * (.80f + .20f*std::sin(q*.94f));
    float runoff = glm::smoothstep(.38f,.94f,.66f*std::sin(q*2.85f)+.34f*std::sin(q*6.2f+.9f));
    float slump = glm::smoothstep(.12f,.96f,.78f*std::sin(q*1.14f+2.1f)+.22f*scallop);
    // (the top sinks faster than the face draws back: both ends run out into the slope, no cut-off block)
    float h = glm::mix(.13f, (s.crest-s.water)*(1.f-.26f*slump-.085f*runoff), end*end) + .14f*end*scallop;
    // (2026-12-26: the whole face stands .85 m out over the water. At the waterline itself the slope it was cut from, which is
    // still drawn, stood in front of its lower half - the undercut never showed.)
    float z = s.edge + .85f*end - 1.1f*(1.f-end) - .42f*end*(1.f-bank.wear) + end*(.22f*scallop + .06f*std::sin(5.1f*q) - .22f*slump);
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
        point(s.water-1.15f,z+.22f+debris,h+1.15f),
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
        point(s.water-1.15f,back,h+1.15f)
    }};
}

inline game::LevelMesh coarse(const Survey& bank, int level) {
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
    for (auto& v : m.verts) v.n = glm::normalize(v.n);
    return m;
}

// ---- THE CLOSE BANK (2026-12-26, the owner: "the overhang meshes at banks near river are flat") ----------------------
// The coarse section above gives the outline, the collision and the far look. Within 55 m the same outline carries real
// relief: beds of soil that stand out or are washed back, rills and clods, a turf mat with a ragged edge that hangs over
// them, roots that branch out of its underside, sods that slid down and stones washed out at the foot.

// The beds. The shader colours the same ones (cube_main_surfaces.glsl cb_bed - keep in step). x along the bank, h over the
// water: .x how far the bed stands out (-1 washed back .. 1), .y the place within the bed 0..1.
inline constexpr std::array<float, 12> kBed{ .55f, -.80f, .15f, .90f, -.45f, .30f, -1.f, .70f, -.20f, .45f, -.65f, 1.f };
// (2026-12-29: each bank its own `order` - where in the row of beds it starts, how thick they are and how they lie to its
//  length; all of them showed the same twelve. The shader reads it from the bank's shade: shade_of.)
inline constexpr int kOrders = 12;
inline int order_of(int piece) { return ((piece*5)%kOrders + kOrders)%kOrders; }
inline float shade_of(int order) { return .87f + .02f*float(order); }
inline float bed_place(float x, float h, int order = 0) {
    const float o = float(order);
    return (3.6f - .14f*o)*(h + (.075f + .012f*o)*std::sin(.62f*x + o) + .035f*std::sin(1.9f*x+1.3f)) + .75f*std::sin(2.1f*h+.4f+1.7f*o) + 12.f + 5.f*o;
}
inline float bed_out(float x, float h, int order = 0) {
    const float c = bed_place(x,h,order), i = std::floor(c), f = c-i;
    const auto at = [](float k) { return kBed[size_t(((int(k)%12)+12)%12)]; };
    // flat faces with a short step between two beds
    return glm::mix(at(i),at(i+1.f),glm::smoothstep(.80f,1.f,f));
}

inline float hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x)*374761393u + uint32_t(y)*668265263u + uint32_t(z)*2147483647u;
    h = (h^(h>>13))*1274126177u;
    return float((h^(h>>16))&0xffffu)/65535.f;
}
inline float noise3(glm::vec3 p) { // -1..1
    const glm::vec3 i = glm::floor(p); glm::vec3 f = p-i; f = f*f*(3.f-2.f*f);
    const int x=int(i.x), y=int(i.y), z=int(i.z);
    auto e = [&](int a, int b) { return glm::mix(hash3(x,y+a,z+b),hash3(x+1,y+a,z+b),f.x); };
    return 2.f*glm::mix(glm::mix(e(0,0),e(1,0),f.y),glm::mix(e(0,1),e(1,1),f.y),f.z)-1.f;
}

constexpr unsigned face_rows = 40;               // toe to rim; the rim's row is face_rows-1
constexpr unsigned close_rows = face_rows+4;     // and over the top and down the back, as the coarse section
inline unsigned close_columns(const Survey& bank) { return unsigned(glm::clamp(2.f*bank.half/.095f,64.f,190.f)); }

// One column of the close bank: the coarse section's outline, resampled, with the relief along its normal.
inline std::array<Point, close_rows> relief(const Survey& bank, float t) {
    const auto c = profile(bank,t);
    const float x = (2.f*t-1.f)*bank.half, water = sample(bank,t).water;
    const float end = glm::smoothstep(0.f,.16f,std::min(t,1.f-t));
    std::array<float, 12> run{};
    for (unsigned i=1;i<12;++i) run[i] = run[i-1]+glm::length(c[i].p-c[i-1].p);
    std::array<Point, close_rows> out;
    const float q = x+bank.phase;
    // the mat's edge: long tongues, short tufts
    const float fringe = .17f*noise3({1.25f*q,3.1f,0.f}) + .085f*noise3({3.9f*q,7.7f,0.f}) + .04f*noise3({10.5f*q,1.9f,0.f});
    const float rill = std::pow(1.f-std::abs(noise3({1.55f*q,11.3f,0.f})),6.f);
    unsigned k = 1;
    for (unsigned j=0;j<face_rows;++j) {
        const float s = run[11]*float(j)/float(face_rows-1);
        while (k<11 && run[k]<s) ++k;
        const float f = glm::clamp((s-run[k-1])/std::max(run[k]-run[k-1],1.e-4f),0.f,1.f);
        Point o{glm::mix(c[k-1].p,c[k].p,f),glm::mix(c[k-1].depth,c[k].depth,f)};
        const glm::vec3 d = c[std::min(k+1,11u)].p-c[k>1?k-2:0].p;
        const glm::vec2 n = glm::normalize(glm::vec2(d.y,-d.z)+glm::vec2(1.e-5f)); // (z, y), out of the soil
        const float h = o.p.y-water;
        const float mat = 1.f-glm::smoothstep(.16f,.30f,o.depth);   // the turf and its root felt
        const float rim = 1.f-glm::smoothstep(0.f,.06f,o.depth);    // its upper face: where one stands
        const float bare = end*glm::smoothstep(-.30f,.12f,h)*(1.f-mat);
        const glm::vec3 w(q,o.p.y,o.p.z);
        const float clod = .15f*noise3(w*glm::vec3(.95f,1.3f,.95f)+9.f) + .11f*noise3(w*glm::vec3(2.3f,3.1f,2.3f)) + .060f*noise3(w*6.3f+3.f) + .026f*noise3(w*13.7f);
        const float out_by = bare*(.105f*bed_out(x,h,bank.order)*(.65f+.6f*noise3({.8f*q,2.f*h,5.f})) + clod - .30f*rill*glm::smoothstep(.05f,.6f,h));
        o.p.z += n.x*out_by; o.p.y += .55f*n.y*out_by;
        // the mat hangs: the further out, the lower; its underside ragged with root felt
        o.p.z += end*mat*(1.f-rim)*(fringe+.055f*noise3(w*8.1f));
        o.p.y -= end*mat*(1.f-rim)*(.05f+.30f*std::max(fringe,0.f)+.035f*(1.f+noise3(w*glm::vec3(9.f,5.f,9.f))));
        o.p.z += end*rim*.75f*fringe;
        out[j] = o;
    }
    for (unsigned j=0;j<4;++j) out[face_rows+j] = c[12+j];
    return out;
}

inline game::LevelMesh close(const Survey& bank) {
    game::LevelMesh m = coarse(bank,2);
    m.verts.clear(); m.idx.clear(); m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
    const unsigned count = close_columns(bank), R = close_rows;
    auto vertex = [&](glm::vec3 p, float u, float v) {
        m.verts.push_back({p,glm::vec3(0.f),u,v});
        m.bmin = glm::min(m.bmin,p); m.bmax = glm::max(m.bmax,p);
    };
    auto tri = [&](unsigned a, unsigned b, unsigned c) {
        m.idx.insert(m.idx.end(),{a,b,c});
        auto& v = m.verts;
        const glm::vec3 n = glm::cross(v[b].p-v[a].p,v[c].p-v[a].p);
        for (auto k : {a,b,c}) v[k].n += n;
    };
    for (unsigned i=0;i<=count;++i) {
        const float t = float(i)/float(count), water = sample(bank,t).water;
        for (const auto& p : relief(bank,t)) vertex(p.p,p.p.y-water,p.depth);
        if (!i) continue;
        for (unsigned j=0;j<R;++j) {
            const unsigned a=(i-1)*R+j, b=(i-1)*R+(j+1)%R;
            tri(a,a+R,b); tri(b,a+R,b+R);
        }
    }
    for (unsigned start : {0u,count*R}) {
        const unsigned center = unsigned(m.verts.size());
        vertex(.5f*(m.verts[start+face_rows-1].p+m.verts[start+R-1].p),-.22f,.4f);
        for (unsigned j=0;j<R;++j) {
            const unsigned a=start+j, b=start+(j+1)%R;
            if (start) tri(center,b,a); else tri(center,a,b);
        }
    }
    // A closed lump: a sod that slid down (its top still turf: depth 0) or a stone (type -6).
    auto lump = [&](glm::vec3 at, glm::vec3 r, float turn, float seed, bool stone, float water) {
        const unsigned k = unsigned(m.verts.size()), A = stone?7u:10u, B = stone?3u:5u;
        const float cs=std::cos(turn), sn=std::sin(turn);
        auto put = [&](glm::vec3 d) {
            glm::vec3 e = d;
            if (!stone) e = glm::sign(d)*glm::pow(glm::abs(d),glm::vec3(.62f)); // blocky
            e *= 1.f+(stone?.16f:.24f)*noise3(d*1.9f+seed)+(stone?.05f:.12f)*noise3(d*4.7f+seed);
            e *= r;
            const glm::vec3 p = at+glm::vec3(cs*e.x+sn*e.z,e.y+(stone?0.f:.22f*e.z),cs*e.z-sn*e.x);
            vertex(p,p.y-water,stone?-6.f:.55f*glm::smoothstep(.75f,.25f,d.y));
        };
        put({0,-1,0});
        for (unsigned b=1;b<=B;++b) for (unsigned a=0;a<A;++a) {
            const float el=3.14159265f*(float(b)/float(B+1)-.5f), az=6.2831853f*float(a)/float(A);
            put({std::cos(el)*std::cos(az),std::sin(el),std::cos(el)*std::sin(az)});
        }
        put({0,1,0});
        const unsigned top = k+1+A*B;
        for (unsigned a=0;a<A;++a) {
            const unsigned n=(a+1)%A;
            tri(k,k+1+a,k+1+n);
            for (unsigned b=0;b+1<B;++b) {
                const unsigned p=k+1+b*A+a, o=k+1+b*A+n;
                tri(p,p+A,o); tri(o,p+A,o+A);
            }
            tri(top,top-A+n,top-A+a);
        }
    };
    // A root or a blade: a bent three-sided spike.
    auto strand = [&](glm::vec3 base, glm::vec3 delta, glm::vec3 bend, float width, float type) {
        const unsigned k = unsigned(m.verts.size());
        const glm::vec3 mid = base+.46f*delta+bend;
        for (int ring=0;ring<2;++ring)
            for (int j=0;j<3;++j) {
                const float a=2.0943951f*float(j);
                const glm::vec3 r(std::cos(a),0.f,.67f*std::sin(a));
                vertex((ring?mid:base)+r*width*(ring?.68f:1.f),float(ring)*.55f,type);
            }
        vertex(base+delta,1.f,type);
        auto add = [&](unsigned a, unsigned b, unsigned c) {
            if (delta.y>0.f) tri(k+a,k+b,k+c); else tri(k+c,k+b,k+a);
        };
        add(0,1,2);
        for (unsigned j=0;j<3;++j) {
            const unsigned next=(j+1)%3;
            add(j,j+3,next); add(next,j+3,next+3); add(j+3,6,next+3);
        }
    };
    const int seed = int(bank.phase*97.f);
    for (unsigned i=9;i+9<count;++i) {
        const float t = float(i)/float(count), water = sample(bank,t).water, q = bank.phase+float(i)*7.731f;
        const glm::vec3 rim = m.verts[i*R+face_rows-1].p;
        // the mat's underside: the furthest out of the points below 0.3 m of depth, and the lowest of them
        glm::vec3 lip = rim, under = rim;
        for (unsigned j=face_rows/2;j<face_rows;++j) {
            const auto& v = m.verts[i*R+j];
            if (v.v>.30f) continue;
            if (v.p.z>lip.z) lip = v.p;
            if (v.p.y<under.y) under = v.p;
        }
        if (rim.y-water<.45f) continue;
        const float lush = .5f+.5f*noise3({.21f*float(i),1.7f,bank.phase});
        for (int j=0;j<4;++j) {
            const float a=q+float(j)*2.39996f, u=hash3(int(i),j,seed);
            if (u>.35f+.75f*lush) continue;
            const glm::vec3 base = glm::mix(rim,lip,.15f+.7f*u)+glm::vec3(.05f*std::cos(a),-.02f,0.f);
            if (j<2) { // upright
                const glm::vec3 lean(.10f*std::cos(a),0.f,.06f+.10f*std::sin(a));
                strand(base,lean+glm::vec3(0,.13f+.20f*lush*u,0),-.20f*lean,.009f,-4.f);
            } else     // hanging over the edge
                strand(lip+glm::vec3(.05f*std::cos(a),.01f,-.03f),glm::vec3(.10f*std::cos(a),-.13f-.22f*u,.10f+.08f*u),glm::vec3(0,.065f,.05f),.008f,-4.f);
        }
        // grass over the top of the mat too: the turf grid does not reach every one
        for (int j=0;j<6;++j) {
            const float u=hash3(int(i),50+j,seed), a=q+float(j)*1.7f, len=.12f+.19f*hash3(int(i),60+j,seed);
            const auto& r1=m.verts[i*R+face_rows].p; const auto& r2=m.verts[i*R+face_rows+1].p;
            const glm::vec3 base=(u<.4f?glm::mix(rim,r1,u*2.5f):glm::mix(r1,r2,(u-.4f)*1.2f))+glm::vec3(.05f*std::cos(a*3.f),-.02f,0.f);
            const glm::vec3 lean(.11f*std::cos(a),0.f,.11f*std::sin(a));
            strand(base,lean+glm::vec3(0,len,0),-.2f*lean,.009f,-4.f);
        }
        const float ru = hash3(int(i),17,seed);
        if (ru<.72f) {
            const bool stout = ru<.12f;
            const float len = std::min(stout ? .45f+3.2f*ru : .14f+.40f*hash3(int(i),23,seed),.62f*(under.y-water));
            const glm::vec3 stem = under+glm::vec3(0,.05f,-.05f-.10f*ru), down(.16f*std::sin(q),-len,-.02f+.10f*std::cos(q*1.7f)),
                            bow(.07f*std::cos(q*.61f),0,.05f);
            if (len>.08f) {
                strand(stem,down,bow,stout?.024f:.008f,-2.f);
                for (int j=0;j<(stout?4:1);++j) {
                    const float b=q+float(j)*2.1f, at=.25f+.17f*float(j);
                    strand(stem+down*at+bow*(at/.46f),glm::vec3(.24f*len*std::sin(b),-.42f*len,.16f*len*std::cos(b)),
                           glm::vec3(.02f*std::sin(b),0,.014f),stout?.010f:.005f,-2.f);
                }
            }
        }
    }
    // Slid sods below the edge, stones round them, half in the water.
    const int sods = 2+int(bank.half*.55f), stones = 8+int(bank.half*4.f);
    for (int j=0;j<sods+stones;++j) {
        const bool stone = j>=sods;
        const float a=hash3(j,31,seed), b=hash3(j,37,seed), c=hash3(j,41,seed), t=.13f+.74f*a;
        const auto col = profile(bank,t);
        const float water = sample(bank,t).water, tall = col[11].p.y-water;
        if (!stone && tall<1.f) continue;
        const float r = stone ? .035f+.15f*b*b*b : (.17f+.22f*b)*std::min(1.f,.5f*tall);
        glm::vec3 p = glm::mix(col[1].p,col[0].p,stone?.15f+.75f*c:.10f+.35f*c);
        p.y += .25f*r; p.z += stone ? .28f*(c-.3f) : .5f*r;
        lump(p,stone?glm::vec3(1.15f*r,.72f*r,r):glm::vec3(1.25f*r,.62f*r,.95f*r),6.28f*c,10.f*a,stone,water);
    }
    for (auto& v : m.verts) v.n = glm::length(v.n)>1.e-12f ? glm::normalize(v.n) : glm::vec3(0,1,0);
    return m;
}

inline game::LevelMesh mesh(const Survey& bank, int level) { return level ? coarse(bank,level) : close(bank); }
} // namespace vibe::cutbank
