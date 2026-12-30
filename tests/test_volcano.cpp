#include "engine/terrain_noise.h"
#include "engine/volcano.h"
#include "engine/bruna_lake_plants.h"
#include "engine/grass_colour.h"
#include "../shaders/bruna_snow.glsl"
#include "engine/bruna_relief.h"
#include "engine/bruna_fall.h"
#include "engine/bruna_flows.h"
#include "engine/physics_world.h"
#include "engine/world_places.h"
#include "engine/place_package.h"
#include "engine/place_plots.h"
#include <sstream>
#include "engine/bruna_trees.h"
#include "engine/bruna_parking.h"
#include "engine/bruna_activity.h"
#include "engine/bruna_sound.h"
#include "engine/bruna_rocks.h"
#include "engine/bruna_stones.h"
#include "engine/bruna_columns.h"
#include "engine/terrain.h"
#include "engine/paint.h"
#include "engine/resource.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace vibe;

TEST_CASE("Lake Bruna picnic clearings have dry decks, bank access and a wooded backdrop", "[volcano][bruna_lake][places]") {
    const auto& world=places::home();
    const auto* anchor=world.find("bruna_picnic");
    const auto* pkg=place_package::open("bruna_picnic");
    REQUIRE(anchor);
    REQUIRE(pkg);
    REQUIRE(pkg->plots.size()==6);
    const float water=20.9f+volcano::lake::brunaLakeRise;
    auto surface=[](glm::vec3 p) {
        const float h=world_drawn_ground_height(p.x,p.z,20.9f,9);
        return h+raymarch_ground_relief(p.x,p.z,h,20.9f);
    };
    for (const auto& plot:pkg->plots) {
        const auto centre=anchor->at+plot.at;
        CAPTURE(centre.x,centre.y,centre.z);
        auto point=[&](float x,float z) { return centre+plots::turned({x,0,z},plot.turns); };
        for (int i=-8;i<=8;++i) for (int j=-6;j<=6;++j) {
            const auto p=point(.4f*i,2.6f*j/6.f);
            const float y=surface(p);
            CAPTURE(p.x,p.z,y);
            REQUIRE(y>water);
            REQUIRE(y<centre.y);
            REQUIRE(y>centre.y-2.15f);
            REQUIRE(world.blocked(world.layer("trees"),p.x,p.z));
            REQUIRE(world.blocked(world.layer("rocks"),p.x,p.z));
        }
        // Five 165 mm risers on the side away from the water.
        // Keep the first two timber treads clear across the sloping Birch banks.
        if (pkg->designs[plot.design].name=="open") {
            for (int step=1;step<=2;++step) for (int i=-4;i<=4;++i) {
                const auto tread=point(i*.25f,2.6f+.33f*step);
                CHECK(surface(tread)<centre.y-.165f*step);
            }
        }
        const auto foot=point(0,4.25f);
        CHECK(surface(foot)>=centre.y-.825f);
        float canopy=0;
        for (int x=-12;x<=12;x+=3) for (int z=9;z<=21;z+=3) {
            const auto p=point(float(x),float(z));
            const auto s=volcano::sample(p.x,p.z);
            canopy+=volcano::woodland::cover(p.x,p.z,s.height-20.9f,.95f,s)*world.woods(p.x,p.z);
        }
        CHECK(canopy/45.f>.3f);
    }
}

TEST_CASE("Lake Bruna holds an elongated freshwater basin with a dry rim and landing", "[volcano][bruna_lake]") {
    using namespace volcano;
    using namespace volcano::lake;
    const float water=20.9f+brunaLakeRise;
    const auto bed=[](glm::vec2 p){return sample(p.x,p.y);};
    const float centre_depth=water-bed(brunaLakeCentre).height;
    CHECK(centre_depth>20.f);
    CHECK(centre_depth<35.f);
    REQUIRE_FALSE(brunaLakeZone({x,z}));
    REQUIRE_FALSE(brunaLakeZone({0.f,0.f}));
    const glm::vec2 major(.8f,-.6f), minor(.6f,.8f);
    float min_rim=1.e6f;
    for (int i=0;i<720;++i) {
        const float a=float(i)*.00872664626f;
        const auto d=major*(280.f*std::cos(a))+minor*(220.f*std::sin(a));
        const auto rim=brunaLakeCentre+d*1.26f;
        const auto s=bed(rim);
        REQUIRE(s.weight==1.f);
        REQUIRE(s.road>30.f);
        min_rim=std::min(min_rim,s.height);
    }
    REQUIRE(min_rim>water+2.f);
    glm::vec2 low(500.f), high(-500.f);
    int wet=0, shelf=0;
    for (int dz=-360;dz<=360;dz+=4) for (int dx=-360;dx<=360;dx+=4) {
        const auto p=brunaLakeCentre+glm::vec2(dx,dz);
        if (!brunaLakeZone(p)) continue;
        const auto s=bed(p);
        if (s.height>=water) continue;
        REQUIRE(s.weight==1.f);
        REQUIRE(s.road>30.f);
        REQUIRE(woodland::cover(p.x,p.y,s.height-20.9f,1.f,s)==0.f);
        REQUIRE(woodland::scrub(p.x,p.y,s.height-20.9f,1.f,s)==0.f);
        REQUIRE(snags::at(p.x,p.y,s.height-20.9f,1.f,s).density==0.f);
        ++wet;
        if (s.height>water-3.f) ++shelf;
        const auto q=brunaLakeAxes(p-brunaLakeCentre)*glm::vec2(280.f,220.f);
        low=glm::min(low,q);
        high=glm::max(high,q);
    }
    const auto size=high-low;
    std::printf("[bruna-lake] %.0f x %.0f m, %d m2, shallow %d m2, rim %.1f m, arrival %.2f m above water\n",
                size.x,size.y,wet*16,shelf*16,min_rim-water,bed({-2495.f,5064.f}).height-water);
    CHECK(size.x>525.f);
    CHECK(size.x<595.f);
    CHECK(size.y>400.f);
    CHECK(size.y<480.f);
    CHECK(wet*16>165000);
    CHECK(shelf*16>16000);
    CHECK(bed({-2495.f,5064.f}).height>water+.5f);
    CHECK(bed({-2495.f,5030.f}).height<water);
}

TEST_CASE("Lake Bruna streams freshwater plants in sheltered patches clear of the landing", "[volcano][bruna_lake]") {
    using namespace volcano::lake;
    river_rule::Counts counts;
    const float water=20.9f+brunaLakeRise;
    for (int i=0;i<arcs;++i) {
        std::vector<ScatterInstance> per[ScatterSet::kPlantSpecies];
        plants(i,20.9f,per,counts);
        size_t used=0;
        for (const auto& species:per) for (const auto& s:species) {
            ++used;
            const auto p=s.pos_scale;
            REQUIRE(brunaLakeZone({p.x,p.z}));
            REQUIRE_FALSE((std::abs(p.x+2495.f)<10.f && p.z>5020.f));
        }
        REQUIRE(used<=2048);
        for (const auto& raft:per[16]) {
            const auto p=raft.pos_scale;
            CHECK(p.y==water);
            CHECK(volcano::sample(p.x,p.z).height<=water-.12f);
        }
    }
    std::printf("[bruna-lake] %d rafts, %d reeds, %d bank plants\n",counts.lilies,counts.reeds,counts.bank);
    CHECK(counts.lilies>30);
    CHECK(counts.reeds>200);
    CHECK(counts.bank>200);
}

TEST_CASE("Bruna: the relief sampled by patch vertices agrees with ground contact", "[volcano][terrain][bruna_relief]") {
    using namespace volcano;
    using namespace volcano::relief;
    const auto gpu=field_for_upload();
    REQUIRE(gpu.size()==4*side*brunaRows);
    REQUIRE(textures().size()>=field_bytes);
    REQUIRE(std::equal(gpu.begin(),gpu.begin()+field_bytes,textures().begin()));
    const auto texel=[&](int i,int j) { return float(gpu[field_bytes+4*(j*side+i)]); };
    for (int j=0;j<=brunaFineZ;++j) REQUIRE(texel(0,j)==texel(brunaFineX,j));
    for (int i=0;i<=brunaFineX;++i) REQUIRE(texel(i,0)==texel(i,brunaFineZ));

    // Sample between the original 3 m survey points on all four flanks.
    // Reconstruct binding 81 independently, including its filtered seam.
    int slopes[4]{}, varied[4]{};
    float worst=0;
    for (int j=16;j<side-1;j+=13) for (int i=16;i<side-1;i+=13) {
        const float u=left+spacing*(i+.25f), v=top+spacing*(j+.75f);
        const auto ground=sample(u,v);
        if (ground.weight<.95f || ground.height<130 || ground.road<15.f) continue;
        const auto survey=[&](int di,int dj) {
            const auto* t=gpu.data()+4*((j+dj)*side+i+di);
            return (256.f*t[0]+t[1])/32.f;
        };
        const float base=glm::mix(glm::mix(survey(0,0),survey(1,0),.25f),
                                  glm::mix(survey(0,1),survey(1,1),.25f),.75f);
        const glm::vec2 p(u-x,v-z);
        auto q=brunaFineXY(p,base);
        const int a=int(q.x)%brunaFineX,b=int(q.y)%brunaFineZ;
        const auto f=glm::fract(q);
        const float h=glm::mix(glm::mix(texel(a,b),texel(a+1,b),f.x),
                               glm::mix(texel(a,b+1),texel(a+1,b+1),f.x),f.y);
        const float delta=(h-128.f)*(brunaRange/127.f)*brunaGain(p,base,ground.road);
        worst=std::max(worst,std::abs(ground.height-(base+delta)));
        const int flank=int(u>x)+2*int(v>z);
        ++slopes[flank];
        if (std::abs(ground.height-base)>.08f) ++varied[flank];
    }
    CHECK(worst<.002f);
    for (int k=0;k<4;++k) {
        CAPTURE(k,slopes[k],varied[k]);
        REQUIRE(slopes[k]>200);
        CHECK(varied[k]>slopes[k]/2);
    }
}

TEST_CASE("Bruna: subcell ridges have the scale of the island's normal ground", "[volcano][terrain][bruna_relief]") {
    using namespace volcano;
    // At fixed x or z the former bilinear survey was perfectly straight
    // within each cell. Remove the grade and measure the remaining shape.
    const auto bend=[](float a,float b,float c){return std::abs(b-.5f*(a+c));};
    constexpr float steps[]={.25f,.5f,1.f};
    double mountain[3]{}, island[3]{};
    int count=0;
    for (int j=0;j<90;++j) for (int i=0;i<90;++i) {
        const float u=left+spacing*(590+i*11)+1.5f,v=top+spacing*(420+j*12)+1.5f;
        const auto s=sample(u,v);
        if (s.weight<.99f || s.height<150 || s.road<20.f) continue;
        const float a=120.f+i*11.f,b=-1150.f+j*9.f;
        const float centre=world_ground_height(a,b,20.9f,9);
        for (int k=0;k<3;++k) {
            const float dx=((i+j)&1) ? steps[k] : 0.f,dz=steps[k]-dx;
            mountain[k]+=bend(sample(u-dx,v-dz).height,s.height,sample(u+dx,v+dz).height);
            island[k]+=bend(world_ground_height(a-dx,b-dz,20.9f,9),centre,world_ground_height(a+dx,b+dz,20.9f,9));
        }
        ++count;
    }
    REQUIRE(count>1500);
    for (int k=0;k<3;++k) {
        std::printf("[bruna] mean relief over %.1f m: %.4f m on mountain, %.4f m on island (%d pairs)\n",
                    2*steps[k],mountain[k]/count,island[k]/count,count);
        CAPTURE(k,mountain[k],island[k]);
        CHECK(mountain[k]>island[k]*.8);
        CHECK(mountain[k]<island[k]*1.2);
    }
}

TEST_CASE("Bruna retains summer snow only in sheltered pockets above the island snow line", "[volcano][terrain]") {
    using namespace volcano;
    const auto summer = grass_colour::snow_summer;
    for (float aspect : {-.55f,0.f,.55f}) {
        for (float nz : {0.f,.5f,1.f}) {
            float line=grass_colour::snow_line_start(nz,aspect);
            for (float dy : {-2.f,0.f,10.f,20.f}) {
                float snow=summer(line+dy,nz,aspect);
                CHECK(brunaRetention(snow,.9f,aspect,220.f,30.f,1.f,.5f)==snow);
            }
        }
    }
    // The cover grows with the height, and leaves the crater's rim, the road and steep faces bare.
    CHECK(brunaCover(0.f,300.f,.9f,0.f,400.f,30.f,.5f,.5f)==0.f);
    CHECK(brunaCover(0.f,600.f,.9f,0.f,400.f,30.f,.2f,.5f)<=brunaCover(0.f,700.f,.9f,0.f,400.f,30.f,.2f,.5f));
    CHECK(brunaCover(0.f,850.f,.9f,0.f,400.f,30.f,0.f,.5f)>.9f);
    CHECK(brunaCover(0.f,850.f,.9f,0.f,100.f,30.f,1.f,.5f)==0.f);
    CHECK(brunaCover(0.f,850.f,.9f,0.f,400.f,5.f,1.f,.5f)==0.f);
    CHECK(brunaCover(0.f,850.f,.4f,0.f,400.f,30.f,1.f,.5f)==0.f);
    CHECK(brunaRetention(1.f,.4f,0.f,220.f,30.f,1.f,.5f)==0.f);
    // A stone under the snow is not there: on bare rock all of them, in full snow what stands well over its 11 cm.
    CHECK(litter::brunaShows(0.f)==0.f);
    CHECK(litter::brunaShows(1.f)>.11f);
    CHECK(litter::brunaShows(1.f)<.13f);      // (0.16 took blocks away that stood a hand's breadth out of the snow)
    CHECK(brunaRetention(1.f,1.f,0.f,118.f,30.f,1.f,.5f)==0.f);
    CHECK(brunaRetention(1.f,1.f,0.f,220.f,7.f,1.f,.5f)==0.f);
    CHECK(brunaRetention(1.f,1.f,0.f,220.f,30.f,0.f,.5f)==0.f);
    CHECK(brunaRetention(1.f,.85f,-.5f,220.f,30.f,.45f,.5f)>
          brunaRetention(1.f,.85f, .5f,220.f,30.f,.45f,.5f));

    // Sample the uploaded drainage field at texel centres, including the
    // old flows. Check both the lower flanks and the high cone for gaps.
    const auto gpu=cold::crust_for_upload();
    REQUIRE(gpu.size()==4*tile*tile);
    constexpr float pitch=spacing*(side-1)/tile;
    int total[2]{},covered[2]{};
    for (int j=1;j<tile;j+=3) for (int i=1;i<tile;i+=3) {
        float u=left+(i+.5f)*pitch, v=top+(j+.5f)*pitch;
        auto s=sample(u,v,false);
        if (s.weight<.95f || s.height<180.f || s.road<13.f) continue;
        int band=s.height>650.f;
        ++total[band];
        int k=4*(j*tile+i);
        float runoff=std::max(0.f,(128.f-gpu[k+2])/127.f);
        float drift=brunaRetention(1.f,1.f,0.f,std::hypot(u-x+56.f,v-z+28.f),s.road,runoff,gpu[k+1]/255.f);
        if (drift>.5f) ++covered[band];
    }
    for (int band=0;band<2;++band) {
        CAPTURE(band,total[band],covered[band]);
        CHECK(total[band]>100);
        CHECK(covered[band]>total[band]/100);
        CHECK(covered[band]<total[band]/3);
    }
}

TEST_CASE("Bruna: old lava descends all flanks and the crust keeps its detail", "[volcano][old_lava]") {
    using namespace volcano;
    const auto& original=textures();
    const auto gpu=cold::crust_for_upload();
    REQUIRE(gpu.size()==4*tile*tile);
    CHECK(cold::cover(x-56,z-28)==0.f);
    CHECK(cold::cover(0,0)==0.f);
    constexpr float pitch=spacing*(side-1)/tile;
    int core[4]{}, edge[4]{}, mismatch=0, changed=0, dry=0;
    float reach[4]{};
    for (int j=1;j<tile-1;j+=2) for (int i=1;i<tile-1;i+=2) {
        const float u=left+(i+.5f)*pitch, v=top+(j+.5f)*pitch;
        const int offset=4*(j*tile+i);
        const auto* src=original.data()+field_bytes+offset;
        for (int k : {0,1,3}) if (gpu[offset+k]!=src[k]) ++changed;
        const float bed=cold::cover(u,v);
        const float packed=(int(gpu[offset+2])-128)/127.f;
        if (bed==0.f) {
            if (src[2]>190 && packed<-.72f) ++dry;
            continue;
        }
        if (std::abs(packed-bed)>.005f) ++mismatch;
        const int sector=std::abs(u-x)>std::abs(v-z) ? (u<x ? 0:1) : (v<z ? 2:3);
        if (bed>.6f) ++core[sector];
        if (bed>.1f && bed<.45f) ++edge[sector];
        reach[sector]=std::max(reach[sector],std::hypot(u-x,v-z));
    }
    CHECK(mismatch==0);
    CHECK(changed==0);
    CHECK(dry>1000);
    for (int k=0;k<4;++k) {
        CAPTURE(k,core[k],edge[k],reach[k]);
        CHECK(core[k]>100);
        CHECK(edge[k]>50);
        CHECK(reach[k]>1000.f);
    }
}

TEST_CASE("Bruna: groves and gaps circle the mountain without planting on clinker or roads", "[volcano][forest][old_lava]") {
    using namespace volcano;
    int considered[4]{}, groves[4]{}, gaps[4]{}, intrusions=0, beds=0;
    for (int j=1;j<side;j+=9) for (int i=1;i<side;i+=9) {
        const float u=left+spacing*i, v=top+spacing*j;
        const auto s=sample(u,v);
        const float alt=s.height-20.9f;
        if (s.weight<.95f || alt<100.f) continue;
        const float dx=sample(u+3,v).height-sample(u-3,v).height;
        const float dz=sample(u,v+3).height-sample(u,v-3).height;
        const float ny=6.f/std::sqrt(dx*dx+dz*dz+36.f);
        const float f=woodland::cover(u,v,alt,ny,s);
        const bool bed=cold::cover(u,v)>=.35f;
        if (bed && alt<woodland::treeline) ++beds;
        if (bed || s.road<12.f || ny<=.70f || alt>=woodland::treeline) {
            if (f!=0.f) ++intrusions;
            continue;
        }
        if (alt>.58f*woodland::treeline) continue;
        const int sector=std::abs(u-x)>std::abs(v-z) ? (u<x ? 0:1) : (v<z ? 2:3);
        ++considered[sector];
        if (f>.33f && world_forest(u,v,s.height,ny,20.9f)>.3f) ++groves[sector];
        if (f<.09f) ++gaps[sector];
    }
    CHECK(intrusions==0);
    CHECK(beds>50);
    for (int k=0;k<4;++k) {
        CAPTURE(k,considered[k],groves[k],gaps[k]);
        REQUIRE(considered[k]>100);
        CHECK(groves[k]>considered[k]/6);
        CHECK(gaps[k]>considered[k]/30);
    }
}

TEST_CASE("Bruna: scrub colonises lava margins and pass banks but leaves bare rock and paving", "[volcano][old_lava][forest]") {
    using namespace volcano;
    int banks=0, exposed=0, empty=0, invalid=0, rims[4]{};
    for (int j=1;j<side;j+=4) for (int i=1;i<side;i+=4) {
        const float u=left+spacing*i, v=top+spacing*j;
        const auto s=sample(u,v);
        const float alt=s.height-20.9f;
        if (s.weight<=.25f || alt<=64.f) continue;
        const float dx=sample(u+3,v).height-sample(u-3,v).height;
        const float dz=sample(u,v+3).height-sample(u,v-3).height;
        const float ny=6.f/std::sqrt(dx*dx+dz*dz+36.f);
        const float bed=cold::cover(u,v);
        const float p=woodland::scrub(u,v,alt,ny,s);
        if (!(p>=0.f && p<=woodland::scrub_limit)) ++invalid;
        if (s.road<11 || ny<=.64f || alt>=woodland::treeline || bed>=woodland::bare_bed) {
            if (p!=0.f) ++invalid;
            continue;
        }
        if (s.road<23.f && p>.08f) ++banks;
        if (bed<.10f || bed>.45f) continue;
        if (p<.02f) ++empty;
        if (p<=.08f) continue;
        ++rims[std::abs(u-x)>std::abs(v-z) ? (u<x ? 0:1) : (v<z ? 2:3)];
        if (woodland::cover(u,v,alt,ny,s)==0.f) ++exposed;
    }
    CHECK(invalid==0);
    CHECK(banks>50);
    CHECK(exposed>20);
    CHECK(empty>100);
    for (int count : rims) CHECK(count>5);
}

TEST_CASE("Bruna: exposed basalt joints are rooted in old lava and clear the pass", "[volcano][rocks]") {
    using namespace volcano;
    std::array<game::LevelMesh,columns::variants> meshes;
    for (int i=0;i<columns::variants;++i) {
        auto& m=meshes[i];
        m=columns::mesh(i,7);
        REQUIRE(m.idx.size()>=60);
        int invalid=0;
        for (const auto& v : m.verts) {
            if (std::hypot(v.p.x,v.p.z)>(i<columns::shafts ? columns::radius : columns::fragment_radius) ||
                !(std::abs(glm::length(v.n)-1.f)<.001f)) ++invalid;
        }
        CAPTURE(i);
        CHECK(invalid==0);
    }
    int total=0, near_pass=0, blocked=0, floating=0, fragments=0, sectors[4]{};
    for (int ix=-70;ix<=-4;++ix) for (int iz=3;iz<=65;++iz) {
        int count=0;
        columns::place(ix,iz,[&](const columns::Column& col) {
            const auto p=col.pos;
            const float r=col.reach();
            const auto s=sample(p.x,p.z);
            if (s.road<10.f+r || touches_lava(p.x,p.z,r) || cold::cover(p.x,p.z)<.39f ||
                s.weight!=1.f || col.variant<0 || col.variant>=columns::variants) {
                ++blocked;
                return;
            }
            if (col.fallen()) {
                ++fragments;
                CHECK(col.scale<=.68f);
                if (p.y+meshes[col.variant].bmin.y*col.scale>s.height) ++floating;
                return;
            }
            ++count;
            if (s.road<31.f) ++near_pass;
            const float cs=std::cos(col.yaw), sn=std::sin(col.yaw);
            for (const auto& v : meshes[col.variant].verts) {
                if (v.p.y!=columns::root) continue;
                const auto wp=p+col.scale*glm::vec3(cs*v.p.x+sn*v.p.z,v.p.y,cs*v.p.z-sn*v.p.x);
                if (wp.y>sample(wp.x,wp.z).height) ++floating;
            }
        });
        if (count<6) continue;
        const float u=columns::cell*(ix+.5f)-x, v=columns::cell*(iz+.5f)-z;
        ++sectors[std::abs(u)>std::abs(v) ? (u<0 ? 0:1) : (v<0 ? 2:3)];
        total+=count;
        if (count>57) FAIL("Too many columns in one outcrop");
    }
    CHECK(blocked==0);
    CHECK(floating==0);
    CHECK(near_pass>100);
    CHECK(fragments>40);
    CHECK(total>500);
    CHECK(total<6000);
    for (int sites : sectors) CHECK(sites>=2);
}

TEST_CASE("Bruna rockfalls start in groups on exposed slopes above the pass", "[volcano][rockfall]") {
    using namespace volcano::fall;
    Sequence sequence;
    CHECK_FALSE(nearby({0,22,0}));
    CHECK_FALSE(nearby({volcano::x,3000,volcano::z}));
    CHECK(sequence.choose({0,22,0},{1,0},0).count == 0);
    const auto& road = volcano::route();
    int trials = 0, events = 0;
    for (size_t i=0; i+1<road.size(); i+=11) {
        const auto eye = road[i] + glm::vec3(0,1.6f,0);
        if (eye.y < 720.f) continue;
        const auto d = road[i+1]-eye;
        const auto f = sequence.choose(eye,glm::normalize(glm::vec2(d.x,d.z)),12.f);
        ++trials;
        if (!f.count) continue;
        ++events;
        CAPTURE(i);
        REQUIRE(f.count >= 3);
        REQUIRE(f.count <= capacity);
        CHECK(f.stones[0].delay == 0.f);
        for (int j=0; j<f.count; ++j) {
            const auto& s = f.stones[j];
            const auto p = s.centre;
            REQUIRE(f.inside(p));
            const auto ground = volcano::sample(p.x,p.z);
            CHECK(ground.road > 8.f);
            CHECK(ground.weight == 1.f);
            CHECK(s.mass() > 8.f);
            CHECK(s.mass() < 215.f);
            CHECK(s.kind >= 0);
            CHECK(s.kind < 4);
            CHECK(glm::distance(p,eye) > 18.f);
            if (j) CHECK(s.delay > f.stones[j-1].delay + .2f);
        }
        std::array<float,grid*grid> h;
        REQUIRE(heights(f.middle,h.data()));
        CHECK(h[0] == land(f.middle-half).height);
        CHECK(h[grid] == land(f.middle-half+glm::vec2(0,cell)).height);
    }
    REQUIRE(trials > 12);
    CHECK(events > trials/2);
}

TEST_CASE("Bruna loose stone tumbles, rebounds and sleeps on a debris ground patch", "[volcano][rockfall][physics]") {
    PhysicsWorld world;
    const auto initial = world.body_count();
    constexpr int n = 32;
    std::array<float,n*n> heights{};
    heights.fill(1500.f);
    const auto ground = world.add_ground_patch(heights.data(),n,{-3016,3484},1.f);
    REQUIRE(ground != 0);
    const glm::vec3 start(-3000,1504,3500);
    const glm::quat rotation(1,0,0,0);
    std::vector<glm::vec3> points;
    for (float x : {-.31f,.29f}) for (float z : {-.25f,.25f}) {
        points.emplace_back(x,-.2f,z);
        points.emplace_back(.7f*x,.25f,.8f*z);
    }
    const auto id = world.add_debris_hull(points,start,rotation,74.f,{1,0,0},{0,1,-2});
    REQUIRE(id != 0);
    const auto handle = world.handle_of(id);
    glm::mat4 pose;
    float fall = 0, rebound = 0;
    for (int i=0; i<1200; ++i) {
        world.step(1.f/120.f);
        const auto v = world.get_linear_velocity_h(handle);
        fall = std::min(fall,v.y);
        rebound = std::max(rebound,v.y);
        REQUIRE(world.get_body_world_matrix_h(handle,pose));
        REQUIRE(pose[3].y > 1499.99f);
        if (i==48) CHECK(std::abs(pose[0].y) > .3f);
        if (!world.is_body_active_h(handle)) break;
    }
    CHECK(fall < -7.f);
    CHECK(rebound > .5f);
    CHECK(rebound < -fall);
    CHECK_FALSE(world.is_body_active_h(handle));
    CHECK(pose[3].y < 1500.5f);
    world.remove_body(id);
    world.remove_body(ground);
    CHECK(world.body_count() == initial);
}

TEST_CASE("Bruna stones glance off a walker without pulling a departing stone back", "[volcano][rockfall]") {
    using volcano::fall::deflect;
    const glm::vec3 offset(.4f,-.5f,0), incoming(-6,0,3);
    const auto v = incoming + deflect(offset,incoming,.23f);
    CHECK(v.x > 0.f);
    CHECK(v.x < 2.f);
    CHECK(v.z == incoming.z);
    CHECK(glm::length(deflect(offset,v,.23f)) == 0.f);
    CHECK(glm::length(deflect({0,1.3f,0},{0,-5,0},.2f)) == 0.f);
}

TEST_CASE("Bruna: the liquid surface drains through the notch and stays between its banks", "[volcano]") {
    using namespace volcano;
    using namespace volcano::flow;
    const auto at=[](glm::vec2 p){return sample(x-56.f+p.x,z-28.f+p.y);};
    for (int j=-3;j<=3;++j) for (int i=-3;i<=3;++i) {
        const glm::vec2 p(3.f*i,3.f*j);
        REQUIRE(lavaEdge(p,lavaCoord(p))<0.f);
        CHECK(std::abs(at(p).height-lavaLevel)<.04f);
    }
    float last=lavaLevel;
    for (int k=0;k<=88;++k) {
        const float u=float(k);
        const auto centre=u*lavaAxis+lavaCentre(u)*lavaAcross;
        CAPTURE(u,centre.x,centre.y);
        const auto level=at(centre).height;
        CHECK(std::abs(level-lavaSurface(u))<.08f);
        CHECK(level<=last+.02f);
        last=level;
        CHECK(touches_lava(x-56.f+centre.x,z-28.f+centre.y,0.f));
        for (float side:{-.6f,.6f}) {
            const glm::vec2 p=centre+lavaAcross*(side*lavaWidth(u));
            CHECK(std::abs(at(p).height-level)<.14f);
            CHECK_FALSE(lava::clear({x-56.f+p.x,z-28.f+p.y,.5f,0,0,0},.6f,at(p)));
        }
    }
    CHECK(last<lavaLevel-3.5f);
    CHECK_FALSE(touches_lava(x-56.f+113.f,z-28.f,2.f));
}

TEST_CASE("Bruna: local lights and shimmer stay above the lava and fade outside the crater", "[volcano]") {
    using namespace volcano;
    const auto energy=[](glm::vec3 eye,float seconds) {
        float total=0.f;
        hot_sources(eye,seconds,[&](glm::vec3 p,float radius,float heat) {
            REQUIRE(radius>0.f);
            REQUIRE(heat>0.f);
            REQUIRE(touches_lava(p.x,p.z,0.f));
            const float altitude=p.y-sample(p.x,p.z).height;
            CHECK(altitude>0.f);
            CHECK(altitude<radius*.44f);
            total+=heat;
        });
        return total;
    };
    const float quiet=energy(vent,5.f);
    CHECK(quiet>0.f);
    CHECK(energy(vent,1.f)>quiet);
    CHECK(energy(vent+glm::vec3(0,200,0),5.f)<quiet);
    CHECK(energy(vent+glm::vec3(0,300,0),1.f)==0.f);
}

TEST_CASE("Bruna: the vent pulse and spatter share the same eruption", "[volcano]") {
    using namespace volcano::activity;
    CHECK(brunaBurst(.5f).pulse>.99f);
    CHECK(brunaBurst(9.8f).pulse==0.f);
    for (int i=0;i<fragments;++i) {
        const auto a=spatter(1.9f,i);
        const auto b=spatter(1.91f,i);
        CHECK(a.age>0.f);
        CHECK(a.position.y>0.f);
        CHECK(a.flight+1.65f+2.64f<15.f);
        CHECK(a.radius>=.12f);
        CHECK(a.radius<=.43f);
        CHECK(glm::length((b.position-a.position)-.005f*(a.velocity+b.velocity))<.0002f);
        const auto launch=spatter(1.9f-a.age,i);
        CHECK(std::abs(launch.position.y)<.001f);
        CHECK(glm::length(launch.position)<4.f);
        const auto impact=spatter(1.9f-a.age+a.flight,i);
        CHECK(std::abs(impact.position.y)<.001f);
        CHECK(impact.velocity.y<0.f);
    }
}

TEST_CASE("Bruna: ejecta start at the vent and finish before the next eruption", "[volcano]") {
    using namespace volcano::activity;
    const auto p=source();
    const float ground=volcano::sample(p.x,p.z).height;
    REQUIRE(ground>0.f);
    CHECK(std::abs(p.y-ground-.4f)<.01f);
    CHECK(brunaBurst(.5f).pulse>.99f);
    CHECK(brunaBurst(6.f).pulse==0.f);
    CHECK(brunaBurst(15.5f).pulse==0.f);
    CHECK(brunaBurst(3600.5f).pulse==brunaBurst(.5f).pulse);
    for (int window=0;window<240;++window) {
        const auto b=brunaBurst(15.f*window);
        REQUIRE(b.pressure>=.44f);
        REQUIRE(b.pressure<=1.f);
        for (int i=0;i<int(fragments*b.pressure);++i) {
            const auto f=fragment(b,i);
            const float apex=f.velocity.y/9.81f;
            REQUIRE(f.offset(0.f)==glm::vec3(0.f));
            REQUIRE(f.offset(apex).y>30.f);
            REQUIRE(std::abs(f.offset(2.f*apex).y)<.001f);
            REQUIRE(f.delay-b.age+2.f*apex<15.f);
        }
    }
}

TEST_CASE("Bruna: steam rises from the banks and never covers the pass", "[volcano]") {
    using namespace volcano::activity;
    const auto& sites=springs();
    REQUIRE(sites.count==8);
    int roadside=0;
    for (const auto& vent:sites.vents) {
        const auto p=vent.base;
        const auto s=volcano::sample(p.x,p.z);
        CAPTURE(p.x,p.z,s.road);
        CHECK(p.y==s.height);
        CHECK(s.weight>=.95f);
        CHECK(s.road>=16.f);
        if (s.road<24.f) ++roadside;
        const float reach=glm::length(steam_drift(1.f,{.6f,.8f,45,0}))+4.5f*vent.scale;
        CHECK(s.road-reach>volcano::half_width);
    }
    CHECK(roadside==5);
}

TEST_CASE("Bruna: the plume follows the wind and the rumble trails the light", "[volcano][sound]") {
    using namespace volcano::activity;
    const glm::vec4 wind{0,-1,8,0};
    CHECK(plume_offset(0.f,wind)==glm::vec3(0.f));
    const auto mid=plume_offset(.5f,wind), top=plume_offset(1.f,wind);
    CHECK(mid.y>0.f);
    CHECK(top.y>mid.y);
    CHECK(mid.z<0.f);
    CHECK(top.z<2.f*mid.z);
    CHECK(top.x==0.f);
    CHECK(plume_offset(1.f,{1,0,0,0}).x==0.f);
    CHECK(sound_pulse(.5f,343.f)==0.f);
    CHECK(sound_pulse(1.5f,343.f)==brunaBurst(.5f).pulse);
    CHECK(sound_pulse(1.5f,686.f)==0.f);
    CHECK(sound_pulse(2.5f,686.f)==brunaBurst(.5f).pulse);

    volcano::VentSynth synth;
    const auto energy=[&](float pressure) {
        synth.pressure.store(pressure);
        float samples[512];
        double sum=0;
        for (int i=0;i<32;++i) {
            REQUIRE(synth.read(samples,512)==512);
            for (float v:samples) {
                REQUIRE(std::abs(v)<1.f);
                sum+=v*v;
            }
        }
        return sum;
    };
    const double quiet=energy(0.f), loud=energy(1.f);
    CHECK(quiet>0.);
    CHECK(loud>quiet*4.);
    CHECK(energy(0.f)<loud*.3);
}

TEST_CASE("Bruna: lava blocks leave the vent, lookout and pass clear", "[volcano]") {
    using namespace volcano;
    const Sample slope{900,50,1};
    CHECK(lava::cover(x,z+450,1,{})==0);
    CHECK(lava::cover(x,z+450,.52f,slope)==0);
    CHECK(lava::cover(x-56,z-28,1,slope)==0);
    CHECK(touches_lava(x-56,z-28,0.f));
    CHECK_FALSE(touches_lava(x-56,z-82,0.f));
    CHECK(touches_lava(x-56,z-82,40.f));
    CHECK_FALSE(touches_lava(x-56,z-155,40.f));
    CHECK_FALSE(lava::clear({x-56,z-28,1,0,0,0},1,slope));
    CHECK_FALSE(lava::clear({-2520,3195,2,0,0,0},2.4f,sample(-2520,3195)));
    const lava::Block b{x,z+450,1,0,0,0};
    CHECK_FALSE(lava::clear(b,1.3f,{900,9.f,1}));
    CHECK(lava::clear(b,1.3f,{900,10.f,1}));
    REQUIRE(!route().empty());
    for (const auto& p:route()) {
        const auto ground=sample(p.x,p.z);
        REQUIRE_FALSE(lava::clear({p.x,p.z,.2f,0,0,0},.2f,ground));
    }
    const float bed=lava::base(901.f,900.f,1.2f,-.2f,.5f);
    CHECK(bed-.2f<900.f);
    CHECK(bed+1.2f>901.f);
    // on the level the seat is as it was, on a slope the round underside's rim is in the ground too
    CHECK(lava::base(900.f,900.f,1.2f,-.2f,.5f)==std::min(900.f-1.2f*.34f,900.f+.2f-.055f));
    CHECK(bed-.2f+.24f*1.4f<900.f);
}

TEST_CASE("Bruna: broken lava flows add blocks and smaller fragments on all three slopes", "[volcano]") {
    using namespace volcano;
    int before[3]{}, after[3]{}, chips=0, boulders=0, sparse=0, dense=0;
    // Visit every fifth ground cell in each direction across the survey.
    for (int j=80;j<1390;j+=5) for (int i=-1420;i<-72;i+=5) {
        const float u=5.f*i+2.5f, v=5.f*j+2.5f;
        const auto ground=sample(u,v);
        if (ground.weight<.95f || ground.height<155.f || ground.road<15.f) continue;
        const float dx=sample(u+2,v).height-sample(u-2,v).height;
        const float dz=sample(u,v+2).height-sample(u,v-2).height;
        const float ny=4.f/std::sqrt(dx*dx+dz*dz+16.f);
        const float cover=lava::cover(u,v,ny,ground);
        if (cover==0) continue;
        const int band=ground.height<375.f ? 0 : ground.height<735.f ? 1 : 2;
        const auto old=gcell::outcrop_of_cell(float(i),float(j),ny);
        const auto field=lava::group(float(i),float(j),cover,old);
        before[band]+=old.r>0.f;
        after[band]+=field.count;
        if (cover<.24f) ++sparse;
        if (cover>.72f) ++dense;
        REQUIRE(field.count<=4);
        for (int k=0;k<field.count;++k) {
            const auto& rock=field.rocks[k];
            REQUIRE(rock.radius>0.f);
            REQUIRE(rock.radius<=2.13f);
            if (k) REQUIRE(rock.radius<field.rocks[0].radius);
            chips+=rock.radius<.42f;
            boulders+=rock.radius>1.45f;
        }
    }
    for (int k=0;k<3;++k) {
        CAPTURE(k,before[k],after[k]);
        REQUIRE(before[k]>100);
        CHECK(after[k]>before[k]*1.65f);
        CHECK(after[k]<before[k]*5.f);
    }
    CHECK(sparse>100);
    CHECK(dense>100);
    CHECK(chips>100);
    CHECK(boulders>100);
}

TEST_CASE("Bruna: loose stone covers every flank above the island snow line and leaves the pass and lava bare", "[volcano][litter]") {
    using namespace volcano;
    using namespace volcano::litter;
    double total[3]{}, levee=0, core=0;
    int count[3]{}, n_levee=0, n_core=0, wrong=0;
    for (float pz=340;pz<6960;pz+=23.f) for (float px=-7100;px<-360;px+=23.f) {
        const auto s=sample(px,pz);
        if (s.weight<.99f || s.height<160) continue;
        const glm::vec3 n=glm::normalize(glm::vec3(sample(px-1,pz).height-sample(px+1,pz).height,2.f,
                                                   sample(px,pz-1).height-sample(px,pz+1).height));
        const auto g=ground(px,pz,n.y,.5f);
        const float w=brunaLitter(g);
        if (brunaLitterShare(g)<.99f || !(w>=0 && w<=1)) ++wrong;
        if ((s.road<half_width || g.lava<=0) && (w>0 || brunaPioneer(g)>0)) ++wrong;
        if (s.road<20 || n.y<.62f || g.lava<40) continue;
        const int band=s.height<400 ? 0 : s.height<700 ? 1 : 2;
        total[band]+=w; ++count[band];
        if (g.geology>.18f && g.geology<.4f) { levee+=w; ++n_levee; }
        if (std::abs(g.geology)<.02f) { core+=w; ++n_core; }
    }
    CHECK(wrong==0);
    for (int k=0;k<3;++k) {
        CAPTURE(k,count[k],total[k]);
        REQUIRE(count[k]>200);
        CHECK(total[k]/count[k]>.15);      // no band is empty
        CHECK(total[k]/count[k]<.65);      // nor paved with them
    }
    REQUIRE(n_levee>50);
    REQUIRE(n_core>50);
    CHECK(levee/n_levee>1.2*core/n_core);  // the flow margins stand out
}

TEST_CASE("Bruna: snow, woods and cliffs thin the stones and high plants seek shelter", "[volcano][litter]") {
    using namespace volcano::litter;
    const BrunaGround open{500,.9f,1,32,-.4f,900,0,0,.6f,1e3f};
    const auto with=[&](auto change) { auto g=open; change(g); return g; };
    const float w=brunaLitter(open);
    CHECK(w>.3f);
    CHECK(brunaLitter(with([](auto& g){g.drift=1;}))<.1f*w);
    CHECK(brunaLitter(with([](auto& g){g.woods=1;}))<.4f*w);
    CHECK(brunaLitter(with([](auto& g){g.up=.4f;}))==0.f);
    CHECK(brunaLitterShare(with([](auto& g){g.height=90;}))==0.f);
    CHECK(brunaLitterShare(with([](auto& g){g.land=0;}))==0.f);
    const float p=brunaPioneer(open);
    CHECK(p>.15f);
    CHECK(brunaPioneer(with([](auto& g){g.geology=0;}))<.5f*p);
    CHECK(brunaPioneer(with([](auto& g){g.geology=.9f;}))<.5f*p);
    CHECK(brunaPioneer(with([](auto& g){g.height=900;}))==0.f);
    CHECK(brunaPioneer(with([](auto& g){g.drift=1;}))==0.f);
    CHECK(brunaPioneer(with([](auto& g){g.lava=20;}))==0.f);
    // Land plants stop at the lake. Its beach is mostly pumice.
    CHECK(brunaPioneer(with([](auto& g){g.lake=-1;}))==0.f);
    CHECK(brunaLee(with([](auto& g){g.lake=-1;}))==0.f);
    CHECK(brunaLitter(with([](auto& g){g.lake=.6f;}))<.5f*w);
    CHECK(brunaLitter(with([](auto& g){g.lake=-3;}))==w);
    // Boulders shelter plants on bare ash too, but not on the road, under a
    // drift or on the last slopes below the rim.
    CHECK(brunaLee(with([](auto& g){g.geology=0;}))>.5f);
    CHECK(brunaLee(with([](auto& g){g.road=6;}))==0.f);
    CHECK(brunaLee(with([](auto& g){g.drift=1;}))==0.f);
    CHECK(brunaLee(with([](auto& g){g.height=940;}))==0.f);
}

TEST_CASE("Bruna: exposed basalt follows the eroded channels", "[volcano]") {
    using namespace volcano;
    const auto& pixels=textures();
    REQUIRE(pixels.size()==field_bytes+4*tile*tile);
    const auto runoff=[&](int i,int j) {
        return pixels[field_bytes+4*(j*tile+i)+2];
    };
    constexpr float pitch=spacing*(side-1)/tile;
    float channel_depth=0, divide_depth=0;
    int channels=0, divides=0;
    for (int j=0;j<tile;j+=3) for (int i=0;i<tile;i+=3) {
        const float u=left+(i+.5f)*pitch, v=top+(j+.5f)*pitch;
        const auto p=sample(u,v);
        if (p.weight<1 || p.height<170 || p.height>890 || p.road<31) continue;
        // A straight slope cancels. A gully sits below the mean elevation
        // of points one channel width away, even on a steep face.
        const float w=4*pitch;
        const float depth=.25f*(sample(u-w,v).height+sample(u+w,v).height+
                                  sample(u,v-w).height+sample(u,v+w).height)-p.height;
        if (runoff(i,j)>190) { channel_depth+=depth; ++channels; }
        if (runoff(i,j)<32) { divide_depth+=depth; ++divides; }
    }
    REQUIRE(channels>1000);
    REQUIRE(divides>1000);
    CAPTURE(channels,divides,channel_depth,divide_depth);
    CHECK(channel_depth/channels>divide_depth/divides+3.f);
    CHECK(runoff(int((x-left)/pitch),int((z-top)/pitch))==0);
}

TEST_CASE("Bruna: the saved site is inside the crater and the slopes feather into the island", "[volcano]") {
    using namespace volcano;
    REQUIRE(textures().size() == field_bytes + 4*tile*tile);
    const auto floor = sample(x,z);
    REQUIRE(floor.weight == 1.f);
    CHECK(floor.height > 860);
    CHECK(floor.height < 920);
    CHECK(sample(x-56,z-28).height > floor.height);
    CHECK(std::abs(world_ground_height(x,z,20.9f,9)-floor.height) < .02f);
    CHECK(world_forest(x,z,floor.height,1.f,20.9f)==0.f);
    float peak=0, low=1e5f;
    for (int i=0;i<180;i++) {
        const float a=i*0.034906585f, dx=std::cos(a), dz=std::sin(a);
        float crest=0;
        for (int r=150;r<280;r+=3) crest=std::max(crest,sample(x+r*dx,z+r*dz).height);
        peak=std::max(peak,crest); low=std::min(low,crest);
        REQUIRE(sample(x+3900*dx,z+3900*dz).weight==0.f);
    }
    CAPTURE(peak,low);
    // The highest sampled point is one kilometre over the island's water datum.
    const float top = world_ground_height(-2961,3153,20.9f,9);
    CHECK(std::abs(top-20.9f-1000.f)<.1f);
    CHECK(peak>1015.f);
    CHECK(peak<=top+.01f);
    CHECK(low>960);
    CHECK(sample(-930,1360).weight==0.f); // Westvale yard
    CHECK(sample(0,0).weight==0.f);
}

TEST_CASE("Bruna: dead stands fade uphill, skip cliffs and leave the pass open", "[volcano][forest]") {
    using namespace volcano;
    const Sample slope{400,50,1};
    const auto foot=snags::at(-2680,5270,30,1,slope);
    const auto low=snags::at(-2680,5270,180,1,slope);
    const auto mid=snags::at(-2680,5270,365,1,slope);
    const auto high=snags::at(-2680,5270,635,1,slope);
    CHECK(foot.density<low.density);
    CHECK(low.density>mid.density);
    CHECK(mid.density>high.density);
    CHECK(high.density>0);
    CHECK(high.density<.13f*low.density);
    CHECK(high.size<mid.size);
    CHECK(mid.size<low.size);
    CHECK(snags::at(-2680,5270,180,.55f,slope).density==0);
    CHECK(snags::at(0,0,180,1,{}).density==0);
    CHECK(snags::at(x,z,sample(x,z).height-20.9f,1,sample(x,z)).density==0);
    CHECK(snags::at(-2520,3195,830,1,sample(-2520,3195)).density==0);
    REQUIRE(!route().empty());
    for (auto p:route()) {
        const auto ground=sample(p.x,p.z);
        REQUIRE(snags::at(p.x,p.z,p.y-20.9f,1,ground).density==0);
    }
    // Bruna's road is hundreds of metres above the lowland treeline.
    // Nearby trunk collision and detail must stay active up the pass.
    const auto& p=route().at(2100);
    CHECK(snags::eye_height(p+glm::vec3(0,2,0),20.9f)<3.f);
    CHECK(snags::eye_height(p+glm::vec3(0,230,0),20.9f)>225.f);
    CHECK(std::abs(snags::eye_height({0,300,0},20.9f)-219.1f)<.01f);
    // (on the long range's slopes the land under the eye counts too: 2 m over it is on foot, not in the air)
    const float slope_h=range::height(-11300,-10225);
    CHECK(slope_h>200.f);
    CHECK(snags::eye_height({-11300,20.9f+slope_h+2.f,-10225},20.9f)<3.f);
}

TEST_CASE("Bruna: the surveyed slopes give patchy stands below the barren rim", "[volcano][forest]") {
    using namespace volcano;
    int cells[3]{}, open=0, dense=0;
    float sum[3]{};
    // Sample the crater and flanks on a 24 m grid. Include natural
    // differences in grade as well as the loss of trees by altitude.
    for (int j=0;j<side;j+=8) for (int i=0;i<side;i+=8) {
        const float u=left+spacing*i, v=top+spacing*j;
        const auto s=sample(u,v);
        const float alt=s.height-20.9f;
        if (s.weight<.95f || alt<105.f) continue;
        const float dx=sample(u+3,v).height-sample(u-3,v).height;
        const float dz=sample(u,v+3).height-sample(u,v-3).height;
        const float ny=6.f/std::sqrt(dx*dx+dz*dz+36.f);
        const float d=snags::at(u,v,alt,ny,s).density;
        REQUIRE(d<=snags::max_density);
        if (alt>=snags::top_altitude) {
            REQUIRE(d==0);
            continue;
        }
        const int band=alt<265.f ? 0 : alt<473.f ? 1 : 2;
        ++cells[band]; sum[band]+=d;
        if (!band && d<.01f) ++open;
        if (!band && d>.10f) ++dense;
    }
    for (int k=0;k<3;++k) {
        REQUIRE(cells[k]>100);
        sum[k]/=cells[k];
    }
    CAPTURE(sum[0],sum[1],sum[2],dense,open);
    CHECK(sum[0]>sum[1]);
    CHECK(sum[1]>sum[2]);
    CHECK(sum[2]>0.f);
    CHECK(dense>cells[0]/20);
    CHECK(open>cells[0]/20);
}

TEST_CASE("Bruna: living woods climb the pass and return on the western flank", "[volcano][forest]") {
    using namespace volcano;
    int cells[3]{}, open=0, dense=0, mapped=0, blocked=0;
    float sum[3]{};
    for (int j=0;j<side;j+=8) for (int i=0;i<side;i+=8) {
        const float u=left+spacing*i, v=top+spacing*j;
        const auto s=sample(u,v);
        const float alt=s.height-20.9f;
        if (s.weight<.95f || alt<105.f) continue;
        const float dx=sample(u+3,v).height-sample(u-3,v).height;
        const float dz=sample(u,v+3).height-sample(u,v-3).height;
        const float ny=6.f/std::sqrt(dx*dx+dz*dz+36.f);
        const float f=woodland::cover(u,v,alt,ny,s);
        if (s.road<12.f || alt>=woodland::treeline || ny<=.70f) {
            if (f!=0.f) ++blocked;
            continue;
        }
        if (std::abs(u-x)<.8f*std::abs(v-z)) continue;
        // Low east and west at the same elevations, then the upper east.
        if (alt>320.f && (alt<490.f || u<x)) continue;
        const int band=u<x ? 1 : alt>320.f ? 2 : 0;
        ++cells[band]; sum[band]+=f;
        if (!band && f<.045f) ++open;
        if (!band && f>.42f) {
            ++dense;
            if (world_forest(u,v,s.height,ny,20.9f)>.42f) ++mapped;
        }
    }
    for (int k=0;k<3;++k) {
        REQUIRE(cells[k]>100);
        sum[k]/=cells[k];
    }
    CAPTURE(sum[0],sum[1],sum[2],open,dense,mapped);
    CHECK(blocked==0);
    CHECK(sum[0]>.15f);
    CHECK(sum[1]>.12f);
    CHECK(sum[1]<sum[0]);
    CHECK(sum[2]>0.f);
    CHECK(sum[2]<.5f*sum[0]);
    CHECK(open>cells[0]/20);
    CHECK(dense>cells[0]/10);
    CHECK(mapped>dense/2);
    CHECK(woodland::dead_share(0.f)==1.f);
    CHECK(woodland::dead_share(woodland::max_cover)<.1f);
}

TEST_CASE("Bruna Lookout: a paved two-way entrance on a level shoulder below the rim", "[volcano][places]") {
    constexpr float x=-2520, z=3195, deck=851.03125f;
    const auto& survey=volcano::route();
    REQUIRE(!survey.empty());
    CHECK(survey.back().y>deck+100.f);
    const auto entry=[](const glm::vec3& p) { return std::hypot(p.x-(x-24.f),p.z-z); };
    const auto nearest=std::min_element(survey.begin(),survey.end(),[&](auto a,auto b){return entry(a)<entry(b);});
    CHECK(entry(*nearest)<4.1f);
    CHECK(std::abs(nearest->y-deck)<.35f);
    // Both sides of the entry, including the space swept by the tyres.
    for (float v : {-3.6f,-1.8f,0.f,1.8f,3.6f}) {
        float prev=world_ground_height(x-24,z+v,20.9f,9);
        for (int i=1;i<=48;++i) {
            const float px=x-24.f+i*.5f;
            const auto s=volcano::sample(px,z+v);
            CAPTURE(px,v,s.road,s.height);
            REQUIRE(s.road<volcano::half_width);
            const float h=world_ground_height(px,z+v,20.9f,9);
            REQUIRE(std::abs(h-prev)<.067f);
            prev=h;
        }
    }
    for (int v=-20;v<=20;++v) for (int u=-9;u<=13;++u) {
        const auto s=volcano::sample(x+u,z+v);
        CAPTURE(u,v,s.height,s.road);
        REQUIRE(std::abs(s.height-deck)<.025f);
        REQUIRE(s.weight==1.f);
        if (std::abs(v)<=17 && u<=9) REQUIRE(s.road<volcano::half_width);
    }
}

TEST_CASE("Bruna Fishing Club has a continuous walk from the beach to deep water", "[places][bruna_lake]") {
    const auto at=places::home().origin("bruna_anglers");
    const auto src=res::read("asset:places/bruna_anglers/club.col");
    REQUIRE(src.ok);
    constexpr float water=20.9f+volcano::lake::brunaLakeRise;
    REQUIRE(at.y>water+.8f);
    CHECK(volcano::sample(at.x,at.z-19.f).height<water-3.f);
    struct Box { glm::vec3 lo,hi; };
    std::vector<Box> boxes;
    std::istringstream lines{std::string(src.text())};
    for (std::string row; std::getline(lines,row);) {
        std::istringstream in(row);
        std::string kind;
        in>>kind;
        if (kind!="box") continue;
        Box b{};
        REQUIRE(bool(in>>b.lo.x>>b.lo.y>>b.lo.z>>b.hi.x>>b.hi.y>>b.hi.z));
        boxes.push_back(b);
    }
    for (float x : {-.55f,0.f,.55f}) {
        float previous=volcano::sample(at.x+x,at.z+7.6f).height;
        REQUIRE(previous>water);
        for (int i=75;i>=-195;--i) {
            const float z=float(i)*.1f;
            float floor=volcano::sample(at.x+x,at.z+z).height;
            for (const auto& b:boxes) {
                if (b.lo.x>x || b.hi.x<x || b.lo.z>z || b.hi.z<z || b.lo.y>2.1f) continue;
                floor=std::max(floor,at.y+b.hi.y);
            }
            INFO("x=" << x << " z=" << z << " floor=" << floor);
            REQUIRE(std::abs(floor-previous)<.34f);
            if (z<5.5f) REQUIRE(std::abs(floor-at.y)<.01f);
            previous=floor;
        }
    }
}

TEST_CASE("Bruna Fuel leaves two drive-through lanes clear and joins the pass", "[volcano][places]") {
    const auto src=res::read("asset:places/bruna_fuel/stop.col");
    REQUIRE(src.ok);
    const auto kiosk=res::read("asset:places/bruna_fuel/craft.col");
    REQUIRE(kiosk.ok);
    const auto base=places::home().origin("bruna_fuel");
    REQUIRE_FALSE(volcano::route().empty());
    CHECK(glm::distance(base,volcano::route().front()) < 110.f);
    CHECK(volcano::sample(base.x,base.z).road > 10.f);
    std::istringstream lines{std::string(src.text())+"\n"+std::string(kiosk.text())};
    bool island=false, slab=false, roof=false;
    int joins=0;
    for (std::string row; std::getline(lines,row);) {
        std::istringstream in(row);
        std::string kind;
        in>>kind;
        float x0,x1,y0,y1,z0,z1;
        if (kind=="box") {
            REQUIRE(bool(in>>x0>>y0>>z0>>x1>>y1>>z1));
            if (y0>4.f) { roof=true; continue; }
            if (x0<0.f && x1>0.f && z0<0.f && z1>0.f) island=true;
            if (z0>10.f || z1<-10.f) continue;
            for (float lane : {-3.f,3.f}) CHECK((x0>lane+1.5f || x1<lane-1.5f));
        } else if (kind=="pad") {
            REQUIRE(bool(in>>x0>>z0>>x1>>z1>>y0>>y1));
            if (x0<-5.f && x1>5.f && z0<-10.f && z1>10.f) slab=true;
            if (x0<6.f) continue;
            ++joins;
            const auto edge=volcano::sample(base.x+x1,base.z+(z0+z1)*.5f);
            CHECK(edge.road<volcano::half_width);
            CHECK(std::abs(edge.height-base.y-y1)<.12f);
            CHECK(std::abs(y0-y1)<.10f*(x1-x0));
        }
    }
    CHECK(roof);
    CHECK(island);
    CHECK(slab);
    CHECK(joins>0);
}

TEST_CASE("Bruna visitor cars use two marked bays and keep the summit open", "[volcano][places]") {
    using namespace volcano::parking;
    const auto src = res::read("asset:places/bruna_lookout/lookout.col");
    REQUIRE(src.ok);
    std::istringstream lines{std::string(src.text())};
    int west = 0, east = 0;
    for (std::string line; std::getline(lines, line);) {
        glm::vec3 p;
        if (std::sscanf(line.c_str(), "bay %f %f %f", &p.x, &p.y, &p.z) != 3 || !reserved(p)) continue;
        if (p.x < 0) ++west;
        else ++east;
        const auto bay = p.x < 0 ? saloon : muscle;
        CHECK(p.x * std::sin(bay.z) > 0.f);
    }
    CHECK(west == 1);
    CHECK(east == 1);

    const auto& road = volcano::route();
    REQUIRE(road.size() >= 3);
    const auto end = road.back();
    const auto bays = summit(road[road.size() - 3], end);
    for (size_t i = 0; i < bays.size(); ++i) {
        const auto b = bays[i];
        const float s = std::sin(b.z), c = std::cos(b.z);
        CAPTURE(i, b.x, b.y, b.z);
        CHECK((b.x - end.x) * s + (b.y - end.z) * c > 10.f);
        for (size_t j = 0; j < i; ++j)
            CHECK(std::hypot(b.x - bays[j].x, b.y - bays[j].y) > 4.4f);
        // A pickup-sized footprint and the clear turning circle inside it.
        for (float a : {-2.8f, 0.f, 2.8f}) for (float w : {-1.1f, 1.1f}) {
            const float x = b.x + s*a + c*w, z = b.y + c*a - s*w;
            const auto ground = volcano::sample(x, z);
            CHECK(ground.road < volcano::half_width);
            CHECK(std::abs(ground.height - end.y) < .12f);
            CHECK(std::hypot(x - end.x, z - end.z) > 7.4f);
        }
    }
}

TEST_CASE("Bruna Lookout: the parking paint includes accessible bays and both directions", "[volcano][places]") {
    const auto src=res::read("asset:places/bruna_lookout/lookout.paint");
    REQUIRE(src.ok);
    paint::File file;
    std::string err;
    const bool valid=paint::parse(src.text(),file,&err);
    INFO(err);
    REQUIRE(valid);
    int arrows=0,accessible=0;
    float east=0;
    for (const auto& item:file.items) {
        if (item.kind==paint::Kind::kArrow) {
            ++arrows;
            east+=std::sin(item.yaw);
            CHECK(std::abs(std::sin(item.yaw))>.99f);
        }
        if (item.kind==paint::Kind::kSymbol && item.sub==int(paint::Symbol::kWheelchair)) ++accessible;
    }
    CHECK(arrows==2);
    CHECK(std::abs(east)<.001f);
    CHECK(accessible==2);
}

TEST_CASE("Bruna: the switchbacks climb the sea-facing side", "[volcano]") {
    int climb=0, east=0, bends=0, direction=0;
    for (const auto& p:volcano::route()) {
        if (p.y<110.f || p.y>835.f) continue;
        ++climb;
        const float dx=p.x-volcano::x, dz=p.z-volcano::z;
        REQUIRE(dx>0.f);
        // The coast lies to the east. Count complete north/south
        // traverses, ignoring tiny reversals inside the hairpins.
        if (dx>std::abs(dz)) ++east;
        if (std::abs(dz)<150.f) continue;
        const int next=dz>0.f ? 1 : -1;
        if (direction && direction!=next) ++bends;
        direction=next;
    }
    REQUIRE(climb>0);
    CHECK(east>climb*.9f);
    CHECK(bends>=12);
    const auto& end=volcano::route().back();
    CHECK(std::hypot(end.x+2838.f,end.z-2836.f)<1.f);
}

TEST_CASE("Bruna: the pass is cut into a continuous hillside", "[volcano]") {
    const auto& road=volcano::route();
    REQUIRE(!road.empty());
    int climbing=0, hillside=0;
    float worst_drop=0, steepest=0;
    for (size_t i=1;i+1<road.size();++i) {
        const auto& p=road[i];
        if (p.y<150.f) continue; // Below the switchbacks the pass crosses the flat apron.
        const auto along=road[i+1]-road[i-1];
        const float span=std::hypot(along.x,along.z);
        REQUIRE(span>0);
        const auto bank=[&](float d) {
            return volcano::sample(p.x+d*along.z/span,p.z-d*along.x/span).height-p.y;
        };
        // Most sections have a high side and a low side. A bend can
        // cross a spur, but the road must never stand on a narrow pedestal.
        const float left=bank(-24), right=bank(24);
        ++climbing;
        if (std::max(left,right)>2.f && std::min(left,right)<-2.f) ++hillside;
        worst_drop=std::max(worst_drop,-std::max(left,right));
        for (int d=-33;d<=27;d+=3)
            steepest=std::max(steepest,std::abs(bank(d+6)-bank(d))/6.f);
    }
    CAPTURE(climbing,hillside,worst_drop,steepest);
    CHECK(hillside>climbing*.85f);
    CHECK(worst_drop<5.f);
    CHECK(steepest<2.5f);
}

TEST_CASE("Bruna: asphalt is continuous from the ring road to the summit turnaround", "[volcano]") {
    REQUIRE(!volcano::route().empty());
    float px=0,pz=0,prev=0,length=0,max_grade=0,max_error=0,edge_error=0;
    int count=0;
    for (const auto& point : volcano::route()) {
        const float x=point.x,y=point.y,z=point.z;
        const auto p=volcano::sample(x,z);
        REQUIRE(p.weight==1.f);
        REQUIRE(p.road<1.6f);
        // The ring owns the first few metres. Beyond the tie-in, the
        // final ground including river cuts and place stamps must agree.
        if (count >= 6) {
            CAPTURE(count,x,y,z);
            REQUIRE(std::abs(world_ground_height(x,z,20.9f,9)-y)<.10f);
        }
        max_error=std::max(max_error,std::abs(p.height-y));
        if (count++) {
            const float dx=x-px,dz=z-pz,d=std::hypot(dx,dz);
            REQUIRE(d>.1f);
            REQUIRE(d<13.f);
            length+=d;
            max_grade=std::max(max_grade,std::abs(p.height-prev)/d);
            for(float q : {-3.5f,3.5f}) {
                auto side=volcano::sample(x+dz*q/d,z-dx*q/d);
                edge_error=std::max(edge_error,std::abs(side.height-p.height));
                REQUIRE(side.road<volcano::half_width);
            }
        }
        px=x; pz=z; prev=p.height;
    }
    CAPTURE(length,prev,max_grade,max_error,edge_error);
    CHECK(length>24000.f);
    CHECK(length<26000.f);
    CHECK(prev>960.f);
    CHECK(prev<980.f);
    CHECK(max_grade<.16f);
    CHECK(max_error<.10f);
    CHECK(edge_error<.28f);
}

TEST_CASE("The land's noise: a lattice point beside the wrap keeps the value the shaders are held to", "[terrain]") {
    // (shaders/road_field.glsl hash21 is `precise` for this one: with the sums fused it came out as 0)
    CHECK(vibe::terrain_noise::rm_hash21({19.f,56.f}) > .99f);
}
