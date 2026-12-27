#include "engine/volcano.h"
#include "../../shaders/bruna_lake.glsl"
#include "../../shaders/pavement.glsl"
#include "engine/bruna_relief.h"
#include "engine/terrain_noise.h"
#include "engine/bruna_flows.h"
#include "../../shaders/lava_stream_flow.glsl"
#include "engine/forest_stand.h"
#include "engine/resource.h"
#include <bit>
#include <glm/glm.hpp>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace vibe::volcano {
namespace {
constexpr float pitch = spacing*(side-1)/tile;
const glm::vec2 origin(left, top), crater(x-56.f,z-28.f);

// Keep the survey's large ridges and add the last few octaves of the
// island's terrain. The accumulated gradient cuts valleys into the slopes.
float fine_height(glm::vec2 metres) {
    glm::vec2 q=metres*(.003f*64.f)+glm::vec2(13.27f,-41.8f);
    glm::vec2 gradient(0.f);
    // Octaves 6..8 of the standard nine. The finer surface comes from
    // the same rock, scree and soil height maps as on the island.
    float h=0.f, amplitude=1.32f;
    for (int i=6;i<9;++i) {
        glm::vec2 d;
        const float n=terrain_noise::rm_noised(q,d);
        gradient+=d;
        h+=amplitude*(n/(1.f+glm::dot(gradient,gradient))-.33f);
        amplitude*=.5f;
        q=terrain_noise::rm_rotate(q)*2.f;
    }
    return h;
}

std::vector<uint8_t> make_relief() {
    using namespace relief;
    std::vector<uint8_t> bytes((brunaFineX+1)*(brunaFineZ+1));
    const glm::vec2 span=glm::vec2(brunaFineX,brunaFineZ)*brunaStep;
    // Blend the last two large wavelengths back into the start of the
    // next repeat. The two edges meet in both value and slope.
    for (int j=0;j<brunaFineZ;++j) {
        auto* row=bytes.data()+j*(brunaFineX+1);
        for (int i=0;i<brunaFineX;++i) {
            const glm::vec2 p=glm::vec2(i,j)*brunaStep;
            const auto seam=glm::smoothstep(span-glm::vec2(12.f),span,p);
            auto along=[&](glm::vec2 at) {
                const float v=fine_height(at);
                return seam.x>0 ? glm::mix(v,fine_height(at-glm::vec2(span.x,0.f)),seam.x) : v;
            };
            float h=along(p);
            if (seam.y>0) h=glm::mix(h,along(p-glm::vec2(0.f,span.y)),seam.y);
            row[i]=uint8_t(128.f+std::round(127.f*glm::clamp(h/brunaRange,-1.f,1.f)));
        }
        row[brunaFineX]=row[0];
    }
    std::copy_n(bytes.data(),brunaFineX+1,bytes.data()+brunaFineZ*(brunaFineX+1));
    return bytes;
}

struct Survey {
    std::vector<uint8_t> pixels, lava, fine;
    float depth(glm::vec2 p) const {
        const auto uv = (p-origin)/pitch - .5f;
        if (lava.empty() || uv.x<0 || uv.y<0 || uv.x>=tile-1 || uv.y>=tile-1) return 0.f;
        const int i=int(uv.x), j=int(uv.y);
        const auto* l = lava.data()+j*tile+i;
        return glm::mix(glm::mix(float(l[0]),float(l[1]),uv.x-i),
                        glm::mix(float(l[tile]),float(l[tile+1]),uv.x-i),uv.y-j)/255.f;
    }

    // Trace an old effusion over the unmodified survey. Average the descent
    // over a wide enough footprint to cross the much younger road cut.
    float height(glm::vec2 p) const {
        const glm::ivec2 cell = glm::ivec2(glm::round((p-origin)/spacing));
        if (cell.x<0 || cell.y<0 || cell.x>=side || cell.y>=side) return 0;
        const auto* h = pixels.data()+4*(cell.y*side+cell.x);
        return (256*h[0]+h[1])/32.f;
    }

    // Cut into the uphill side and retain a low moraine on the downhill
    // side. Bake once after the old flows so physics, vegetation, the map
    // and both terrain renderers all see the same irregular waterline.
    void lake_basin() {
        using namespace lake;
        const glm::ivec2 centre=glm::ivec2(glm::round((brunaLakeCentre-origin)/spacing));
        for (int j=centre.y-168;j<=centre.y+168;++j)
            for (int i=centre.x-168;i<=centre.x+168;++i) {
                const glm::vec2 p=origin+spacing*glm::vec2(i,j);
                const auto d=p-brunaLakeCentre;
                const auto q=brunaLakeAxes(d);
                const float r=glm::length(q);
                if (r>=1.78f) continue;
                auto* s=pixels.data()+4*(j*side+i);
                if (s[3]!=255 || s[2]<254) continue;
                auto noise=[&](float period) { return stand::vnoise(p.x/period,p.y/period)-.5f; };
                const float knoll=noise(96.f), rock=noise(27.f), grit=noise(8.f);
                auto spur=[&](float a,float b,float width) {
                    const auto v=(q-glm::vec2(a,b))/width;
                    return std::exp(-glm::dot(v,v));
                };
                // Two projecting ridges separate the coves. The inner shelf
                // widens on the low bank and falls away under the north wall.
                const float headland=spur(-.51f,.74f,.24f)+.67f*spur(.36f,-.79f,.25f);
                const float shore=(r-1.f)*223.f+34.f*knoll+13.f*rock+5.f*grit+
                                  58.f*headland-21.f*spur(.74f,.61f,.22f);
                const float deep=stand::smoothstep(3.f,141.f,-shore+18.f*knoll);
                const float steep=stand::smoothstep(-.4f,.7f,-q.y+.5f*knoll);
                const float depth=(.092f+.085f*steep)*std::min(38.f,std::max(0.f,-shore))+
                                   deep*(21.f+6.f*steep+7.f*knoll+2.f*rock);
                const float bank=(.125f+.16f*steep)*std::max(0.f,shore)+
                                 stand::smoothstep(8.f,52.f,shore)*(5.f+8.f*knoll+3.f*rock+grit);
                const float old=(s[0]*256+s[1])/32.f;
                const float rim=20.9f+brunaLakeRise+bank-depth;
                const float blend=stand::smoothstep(1.27f,1.76f+.04f*knoll,r);
                const int code=int(std::round(32.f*glm::mix(rim,old,blend)));
                s[0]=uint8_t(code>>8);
                s[1]=uint8_t(code&255);
            }
    }

    void lobe(glm::vec2 p,float width) {
        const glm::vec2 centre=(p-origin)/pitch-.5f;
        const float radius=width/pitch;
        for (int j=std::max(0,int(centre.y-radius));j<=std::min(tile-1,int(centre.y+radius));++j)
            for (int i=std::max(0,int(centre.x-radius));i<=std::min(tile-1,int(centre.x+radius));++i) {
                const auto d=(glm::vec2(i,j)-centre)/radius;
                const float f=1.f-glm::dot(d,d);
                if (f>0.f) lava[j*tile+i]=std::max(lava[j*tile+i],uint8_t(255.f*f));
            }
    }

    // As a tongue spreads and slows, its skin buckles across the direction
    // of travel. The middle moves farthest, leaving the ends swept back.
    // Stamp the higher crest where two lobes overlap, never stack them.
    static void buckle(std::vector<uint8_t>& folds,glm::vec2 p,glm::vec2 dir,float span,float lift) {
        const auto centre=(p-origin)/spacing;
        const float reach=(span+16.f)/spacing;
        for (int j=std::max(0,int(centre.y-reach)); j<=std::min(side-1,int(centre.y+reach)); ++j)
            for (int i=std::max(0,int(centre.x-reach)); i<=std::min(side-1,int(centre.x+reach)); ++i) {
                const auto d=spacing*(glm::vec2(i,j)-centre);
                const float across=(d.y*dir.x-d.x*dir.y)/span;
                if (std::abs(across)>=1.f) continue;
                const float along=glm::dot(d,dir)+.39f*span*across*across;
                if (along < -16.f || along > 11.f) continue;
                const float breakage=stand::vnoise(i*.19f,j*.19f);
                const float offset=along+7.f*(breakage-.5f);
                const float back=stand::smoothstep(-12.f,0.f,offset);
                const float nose=1.f-stand::smoothstep(0.f,6.5f,offset);
                const float crest=lift*back*nose*(1.f-across*across)*(.34f+.66f*breakage);
                auto& value=folds[j*side+i];
                value=std::max(value,uint8_t(255.f*crest));
            }
    }

    void trace(glm::vec2 p,glm::vec2 heading,float width,float length,float fork,
               std::vector<uint8_t>& folds) {
        constexpr glm::vec2 dx(26,0), dz(0,26);
        float next_fold=50.f;
        for (float s=0; s<length; s+=10.f) {
            const float h=height(p);
            if (h<106.f) break;
            const glm::vec2 gradient(height(p-dx)-height(p+dx),height(p-dz)-height(p+dz));
            const float fall=glm::length(gradient);
            const auto downhill=gradient/std::max(8.f,fall);
            const auto radial=glm::normalize(p-crater);
            const auto cross=glm::vec2(-heading.y,heading.x);
            const float bend=stand::vnoise(p.x/116.f,p.y/116.f)-.5f;
            const auto outward=glm::vec2(-radial.y,radial.x);
            // A breach in a levee keeps the side stream apart from its
            // parent until the steepest descent takes over again.
            const float spill=fork*(1.f-stand::smoothstep(70.f,310.f,s));
            const auto next=glm::normalize(heading*.68f+downhill*.36f+radial*.07f+
                                           cross*(.31f*bend)+outward*(.27f*spill));
            if (glm::dot(radial,next)<.18f || height(p+next*20.f)>h+3.f) break;
            // Confinement on steep walls gives way to spreading, lobate toes.
            const float swell=1.36f-.63f*stand::smoothstep(8.f,53.f,fall);
            const float pulse=stand::vnoise(p.x/77.f+42.f,p.y/77.f-8.f);
            const float feed=fork!=0.f ? 1.f : .33f+.67f*stand::smoothstep(0.f,150.f,s);
            const float radius=width*swell*(.52f+.91f*pulse)*feed;
            lobe(p,radius);
            if (s>=next_fold) {
                const float split=stand::lattice(int(p.x),int(p.y));
                const float slow=1.f-stand::smoothstep(14.f,55.f,fall);
                if (slow>0.f && radius>16.f)
                    buckle(folds,p+cross*(radius*.44f*(split-.5f)),next,radius*(.49f+.37f*pulse),slow);
                next_fold=s+17.f+26.f*split;
            }
            if (fork==0.f && (s==390.f || s==810.f || s==1190.f || s==1550.f)) {
                const float sideway=s==810.f || s==1550.f ? -1.f : 1.f;
                trace(p,glm::normalize(next+outward*sideway*1.6f),width*(.36f+.38f*pulse),
                      std::min(length-s,195.f+480.f*pulse),sideway,folds);
            }
            heading=next;
            p+=10.f*heading;
        }
    }

    // The beds of the living streams on the flanks: flat across at the liquid's level, between banks of clinker they
    // have built themselves, cut or raised into the slope. In the samples themselves: feet, wheels and rocks agree.
    void stream_beds() {
        std::vector<bool> laid(size_t(side)*side);          // (the streams' circles overlap: each sample once)
        for (const auto& b : streams::kStreamBound) {
            const glm::ivec2 lo=glm::ivec2((crater+glm::vec2(b)-b.z-origin)/spacing), hi=glm::ivec2((crater+glm::vec2(b)+b.z-origin)/spacing);
            for (int j=std::max(1,lo.y);j<=std::min(side-2,hi.y);++j) for (int i=std::max(1,lo.x);i<=std::min(side-2,hi.x);++i) {
                auto* q=pixels.data()+4*(j*side+i);
                if (q[3]!=255 || q[2]<96 || laid[j*side+i]) continue;          // (12 m from the pass at least)
                laid[j*side+i]=true;
                const auto p=origin+spacing*glm::vec2(i,j);
                const auto s=streams::lavaStream(p-crater);
                if (s.edge>18.f) continue;
                const float rough=stand::vnoise(p.x/9.f,p.y/9.f);
                // (2026-12-23: a tongue of something stiff: it stands up between its banks, a good metre higher in the middle than at its edge)
                const float in=std::clamp(-s.edge/s.width,0.f,1.f), bulge=(.12f+.21f*s.width)*(1.f-(1.f-in)*(1.f-in));
                const float bank=s.level+bulge+(.5f+.9f*rough)*stand::smoothstep(-.4f,3.6f,s.edge);
                const float old=(256*q[0]+q[1])/32.f;
                const int code=std::clamp(int(32.f*glm::mix(bank,old,stand::smoothstep(3.5f,13.f,s.edge))+.5f),0,65535);
                q[0]=uint8_t(code>>8); q[1]=uint8_t(code);
            }
        }
    }

    void old_flows() {
        lava.resize(tile*tile);
        std::vector<uint8_t> folds(side*side);
        // Separate flank vents and breaches of the old rim. Keep the hot
        // crater and its active outlet independent from these older beds.
        struct Source { float east,south,start,width,run; };
        for (const Source s : {Source{-1,.09f,304,68,2260}, {-.79f,-.46f,472,47,1810},
              {-.29f,-1,333,42,1280}, {.54f,-.84f,374,54,1510}, {1,.19f,548,42,1230},
              {.41f,.91f,388,52,1700}, {-.14f,1,459,44,1870}, {-.84f,.62f,539,54,1550}}) {
            const auto d=glm::normalize(glm::vec2(s.east,s.south));
            trace(crater+d*s.start,d,s.width,s.run,0.f,folds);
        }
        // Raised clinker shoulders flank a lower, drained centre. Bake into
        // the actual 3 m height samples, so feet, wheels and rocks agree.
        for (int j=0;j<side;++j) for (int i=0;i<side;++i) {
            auto* q=pixels.data()+4*(j*side+i);
            if (q[3]!=255 || q[2]<=120) continue;
            const auto p=origin+spacing*glm::vec2(i,j);
            const float f=depth(p);
            if (f<=0.f) continue;
            const float ridge=stand::smoothstep(.02f,.29f,f)*(1.f-stand::smoothstep(.29f,.67f,f));
            const float verge=stand::smoothstep(15.f,31.f,q[2]/8.f);
            const float heave=2.5f*stand::smoothstep(.15f,.63f,f)*folds[j*side+i]/255.f;
            const float height=verge*((1.12f*stand::smoothstep(0,.52f,f)+1.85f*ridge)
                              *(.73f+.54f*stand::vnoise(p.x/17.f,p.y/17.f))+heave);
            const int h=std::min(65535,256*q[0]+q[1]+int(32.f*height+.5f));
            q[0]=uint8_t(h>>8); q[1]=uint8_t(h);
        }
    }
};

const Survey& survey() {
    // First read may come from physics or a worker. A missing field must
    // leave the original landscape intact on both sides.
    static const Survey data = [] {
        const auto src = res::read("asset:world/bruna.vgeo");
        Survey result;
        auto& dst=result.pixels;
        if (src.ok) {
            dst.resize(field_bytes + tile * tile * 4);
            if (tinfl_decompress_mem_to_mem(dst.data(), dst.size(), src.bytes.data(), src.bytes.size(), 0) != dst.size())
                return Survey{};
            result.old_flows();
            result.stream_beds();
            result.lake_basin();
            result.fine=make_relief();
        }
        return result;
    }();
    return data;
}
} // namespace

bool lake::there() { static const bool b = res::exists("asset:world/bruna.vgeo"); return b; }

const std::vector<uint8_t>& textures() { return survey().pixels; }

std::vector<uint8_t> relief::field_for_upload() {
    const auto& s=survey();
    if (s.pixels.empty()) return {};
    std::vector<uint8_t> out(side*brunaRows*4);
    std::copy_n(s.pixels.data(),field_bytes,out.data());
    for (int j=0;j<=brunaFineZ;++j)
        for (int i=0;i<=brunaFineX;++i)
            out[field_bytes+4*(j*side+i)]=s.fine[j*(brunaFineX+1)+i];
    // The lava streams' tables in the free columns beside it (lava_stream_flow.glsl streamTexel reads them).
    static_assert(streams::kStreamTexX>brunaFineX && streams::kStreamTexX+streams::kStreamTexWide<=side && streams::kStreamTexZ==side
                  && streams::kStreamTexels<=streams::kStreamTexWide*(brunaFineZ+1));
    int texel=0;
    const auto put=[&](float v) {
        const auto b=std::bit_cast<uint32_t>(v);
        auto* q=out.data()+4*(size_t(streams::kStreamTexZ+texel/streams::kStreamTexWide)*side+streams::kStreamTexX+texel%streams::kStreamTexWide);
        for (int c=0;c<4;++c) q[c]=uint8_t(b>>(8*c));
        ++texel;
    };
    for (const auto& b : streams::kBlockBound) for (int c=0;c<3;++c) put(b[c]);
    for (const auto& n : streams::kStreamPath) for (int c=0;c<4;++c) put(n[c]);
    return out;
}

float cold::cover(float px,float pz) { return survey().depth({px,pz}); }

std::vector<uint8_t> cold::crust_for_upload() {
    const auto& s=survey();
    if (s.pixels.empty()) return {};
    std::vector<uint8_t> out(s.pixels.begin()+field_bytes,s.pixels.end());
    // Signed channel, filterable through the normal mip chain. Runoff is
    // below neutral and solidified lava above. Clinker, iron and joints stay.
    for (size_t i=0;i<s.lava.size();++i) {
        auto& b=out[4*i+2];
        b=s.lava[i] ? uint8_t(128+s.lava[i]/2) : uint8_t(128-b/2);
    }
    return out;
}

const std::vector<glm::vec3>& route() {
    static const std::vector<glm::vec3> pass = [] {
        std::vector<glm::vec3> points;
        const auto src = res::read("asset:world/bruna.route");
        if (!src.ok || textures().empty()) return points;
        std::istringstream input{std::string(src.text())};
        glm::vec3 p;
        while (input >> p.x >> p.y >> p.z) points.push_back(p);
        return points;
    }();
    return pass;
}

Sample lookup(float px, float pz, bool detail) {
    const float u = (px - left) / spacing, v = (pz - top) / spacing;
    if (!(u >= 0 && v >= 0 && u < side-1 && v < side-1)) return {};
    const auto& pixels = textures();
    if (pixels.empty()) return {};
    const int i = int(u), j = int(v);
    const auto* p = pixels.data() + 4*(j*side+i);
    const float a = u-i, b = v-j;
    auto read = [](const uint8_t* t) {
        return Sample{(256*t[0]+t[1])/32.f, t[2]/8.f, t[3]/255.f};
    };
    auto mix = [](Sample l, Sample r, float k) {
        return Sample{l.height + (r.height-l.height)*k, l.road + (r.road-l.road)*k,
                      l.weight + (r.weight-l.weight)*k};
    };
    Sample s = mix(mix(read(p), read(p+4), a), mix(read(p+side*4), read(p+side*4+4), a), b);
    if (detail) s.height+=pavement::passRelief({px,pz},s.road);
    if (detail && s.weight>0 && s.road>7.f && s.height>64.f) {
        using namespace relief;
        const glm::vec2 d(px-x,pz-z);
        const float gain=brunaGain(d,s.height,s.road);
        if (gain>0.f) {
            const glm::vec2 q=brunaFineXY(d,s.height);
            constexpr int stride=brunaFineX+1;
            // fract of a tiny negative number can round up to one.
            const auto* r=survey().fine.data()+(int(q.y)%brunaFineZ)*stride+(int(q.x)%brunaFineX);
            const glm::vec2 f=glm::fract(q);
            const float h=glm::mix(glm::mix(float(r[0]),float(r[1]),f.x),
                                   glm::mix(float(r[stride]),float(r[stride+1]),f.x),f.y);
            s.height+=(h-128.f)*(brunaRange/127.f)*gain;
        }
    }
    if (s.road >= 31.8f) s.road = 1000000;
    return s;
}
} // namespace vibe::volcano
