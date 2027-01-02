// Trees and bushes: detail levels, their borders with a memory, the blends between levels and
// the streamed woods' thinning (engine/veg_lod.h - the numbers shaders/veg_cull.comp uses).
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/veg_lod.h"
#include "engine/veg_storage.h"
#include "engine/leaf_coverage.h"
#include "engine/forest_proxy.h"
#include "../shaders/forest_motion.glsl"
#include "../shaders/leaf_shadow.glsl"
#include "engine/tree_shadow.h"
#include "../shaders/plant_coverage.glsl"
#include "engine/forest_canopy.h"
#include "engine/forest_filter.h"
#include "engine/forest_bark.h"
#include "engine/forest_depth.h"
#include "engine/veg_groups.h"
#include "../shaders/shoreside_meadow.glsl"
#include "engine/grass_dispatch.h"
#include "../shaders/veg_stem_lod.glsl"
#include "../shaders/veg_draw.glsl"
#include "../shaders/veg_bounds.glsl"

#include <bit>
#include <vector>

#include "engine/scene_partitions.h"
#include "engine/partition_dispatch.h"
#include "engine/terrain_patch_nodes.h"
#include "engine/branch_shadow.h"
#include "engine/forest_groves.h"
#include "engine/forest_lod.h"
#include "engine/eztree.h"
#include "engine/vk_engine/state/forest_omm.h"
#include "engine/forest_renderer.h"

TEST_CASE("sun sample handoffs preserve energy down to a single ray", "[veglod][lightvis]") {
    using namespace vibe::veglod;
    for (int n = 1; n <= 16; ++n) {
        for (int step = 0; step <= 20; ++step) {
            float two = leaf_ramp(float(step), 0.f, 10.f);
            float one = leaf_ramp(float(step), 10.f, 20.f);
            float sum = 0.f;
            for (int i = 0; i < n; ++i) sum += sun_sample_weight(i, two, one);
            CHECK(sum == Catch::Approx(sun_sample_total(n, two, one)));
            CHECK(sum >= 1.f);
        }
        CHECK(sun_sample_total(n, 1.f, 0.f) == float(std::min(n, 2)));
        CHECK(sun_sample_total(n, 1.f, 1.f) == 1.f);
    }
}

TEST_CASE("leaf shadows blend once per ray and reverse along the same curve", "[veglod]") {
    using namespace vibe::veglod;
    for (float d : {0.f, 36.f, 70.f, 115.f, 900.f}) {
        CHECK(leaf_sun_weight(0, d) == 0.f);
        CHECK(leaf_sun_weight(2, d) == 1.f);
        CHECK(leaf_probe_weight(0, d) == 0.f);
        CHECK(leaf_probe_weight(1, d) == 1.f);
        CHECK(leaf_probe_weight(2, d) == 1.f);
    }
    for (int mode : {1, 3}) {
        float mid = mode == 1 ? 70.f : 115.f;
        float half = mode == 1 ? 18.f : 25.f;
        CHECK(leaf_sun_weight(mode, mid - half) == 0.f);
        CHECK(leaf_sun_weight(mode, mid) == .5f);
        CHECK(leaf_sun_weight(mode, mid + half) == 1.f);
        float prev = 0.f;
        for (int i = -300; i <= 300; ++i) {
            float d = float(i) * .1f;
            float w = leaf_sun_weight(mode, mid + d);
            REQUIRE(w >= prev);
            REQUIRE(w - prev < .0042f);
            CHECK(leaf_visibility(false, w) == 1.f);
            CHECK(leaf_visibility(true, w) == Catch::Approx(leaf_sun_weight(mode, mid - d)).margin(1.e-6));
            prev = w;
        }
    }
    CHECK(leaf_probe_weight(3, 26.f) == 0.f);
    CHECK(leaf_probe_weight(3, 36.f) == .5f);
    CHECK(leaf_probe_weight(3, 46.f) == 1.f);
}

TEST_CASE("forest selection keeps the running renderer separate from the next launch", "[veglod]") {
    using Forest = vibe::ForestRendererSettings;
    Forest choice;
    CHECK(choice.enhanced);
    CHECK(choice.options == Forest::all);
    CHECK_FALSE(choice.needs_restart(true, Forest::all));
    choice.select(false);
    CHECK(choice.configured);
    CHECK_FALSE(choice.enhanced);
    CHECK_FALSE(choice.needs_restart(false, 0));
    choice.select(true);
    CHECK(choice.enhanced);
    CHECK(choice.options == 15);
    CHECK(choice.needs_restart(false, 0));
    CHECK_FALSE(choice.needs_restart(true, 15));
    choice.options &= ~Forest::shadows;
    CHECK(choice.needs_restart(true, 15));
    choice.select(true);
    CHECK(choice.options == 7);
    choice.select(false);
    CHECK_FALSE(choice.needs_restart(false, 0));
    CHECK(choice.needs_restart(true, 7));
    choice.select(true);
    CHECK_FALSE(choice.needs_restart(true, 7));
}

TEST_CASE("forest settings keep custom options across Classic and old profiles", "[veglod]") {
    using Forest = vibe::ForestRendererSettings;
    for (int mask = 0; mask <= Forest::all; ++mask) {
        Forest previous{true, mask};
        CHECK_FALSE(previous.needs_restart(true, mask));
        previous.select(false);
        CHECK_FALSE(previous.enhanced);
        CHECK(previous.configured);
        Forest reloaded{previous.enhanced, previous.options, previous.configured};
        reloaded.select(true);
        CHECK(reloaded.options == mask);
        CHECK_FALSE(reloaded.needs_restart(true, mask));
        Forest inactive{false, mask};
        inactive.select(true);
        CHECK(inactive.options == (mask == 0 ? Forest::all : mask));
    }
}

TEST_CASE("Tree wood transitions split mesh pixels without changing card or presence coverage", "[veglod]") {
    using namespace vibe::veglod;
    for (unsigned lod : {2,4,6}) {
        const float edge=kDrawDetail[lod];
        unsigned last=0;
        for (int step=0;step<=120;++step) {
            const float detail=step==120 ? edge : edge*(.88f+.001f*step);
            const auto share=wood_share(lod,detail,0);
            REQUIRE(share>=last);
            REQUIRE(share<=last+2);
            last=share;
        }
        CHECK(last==127);
        CHECK(wood_share(lod,edge*1.001f,0)==0);
        CHECK(wood_share(lod,edge*.879f,0)==0);
    }
    CHECK(wood_share(1,1,16)==127);
    CHECK(wood_share(1,1,13)==0);
    CHECK(wood_share(1,.61f,16)==0);
    CHECK(wood_share(1,1,14.5f)==64);
    for (unsigned lod : {0,3,5,7,8}) CHECK(wood_share(lod,.5f,18)==0);
    for (unsigned mesh=1;mesh<=511;++mesh) for (unsigned share=1;share<=127;++share) {
        const auto cut=wood_cut(share,mesh);
        if (!cut) continue;
        const float interval=wood_interval(cut,mesh);
        const float fine=veg_draw_blend(veg_draw_pack(.45f,float(cut)/511.f,7,.6f));
        const float end=float(mesh)/511.f;
        for (float n : {0.f,fine-.00001f,fine,(fine+end)*.5f,end-.00001f,end,.999999f}) {
            const int layers=int(n<fine)+int(!wood_outside(interval,n));
            if (layers!=int(n<end)) FAIL("coverage changed at a wood transition");
        }
    }
}

TEST_CASE("Enhanced wood handles shrubs without adding tree roots or garden draws", "[veglod]") {
    using namespace vibe;
    using namespace vibe::veglod;
    for (int species : {0,1,2,3}) {
        CHECK(forest_lod::outdoor_wood(species,-1)==(species<3));
        CHECK_FALSE(forest_lod::outdoor_wood(species,0));
        for (unsigned lod=0;lod<kDrawBuckets;++lod) {
            const bool mesh=lod==2 || lod==4 || lod==6;
            CHECK(wood_transition(lod,float(species),0.f)==(species<3 && (mesh || (species<2 && lod==1))));
            CHECK_FALSE(wood_transition(lod,float(species),-1.f));
        }
    }
    for (float distance : {1.f,75.f,150.f}) {
        for (unsigned level : {1u,3u,5u,7u,8u})
            CHECK(plant_stem_level(level,2.f,distance,1.f,1080.f,0.f)==shrub_stem_level(level,distance,1.f,1080.f,0.f));
    }
    for (bool river : {false,true}) {
        auto options=river?ez_preset_river_shrub():ez_preset_bush();
        options.forest_lod=true;
        game::LevelMesh mesh;
        const float height=river?3.f:1.f;
        build_ez_tree(mesh,options,1.f,height);
        REQUIRE(mesh.card_index_start>0);
        REQUIRE(mesh.card_index_start<mesh.idx.size());
        const auto mapped=forest_bark::map_tubes(mesh,[&](uint32_t i,float tag) {
            REQUIRE(i<mesh.verts.size());
            CHECK(mesh.verts[i].v==8.f);
            CHECK(forest_bark::tube(tag));
        });
        CHECK(mapped>0);
        std::vector<uint32_t> remap(mesh.verts.size()), indices;
        std::iota(remap.begin(),remap.end(),0u);
        auto rig=branch_shadow::split(mesh,remap,height,indices);
        REQUIRE(rig.parts>=2);
        CHECK(rig.reduced.parts>0);
        size_t cards=0;
        for (const auto& group:rig.groups) cards+=group.count;
        CHECK(cards==mesh.idx.size()-mesh.card_index_start);
    }
}

TEST_CASE("Wood transitions reuse branch prefixes and keep both traced and untraced roots", "[veglod]") {
    using namespace vibe::veglod;
    struct Vertex { glm::vec2 uv; };
    struct Range { uint32_t first_vertex=0, first_index=0, index_count=0, card_start=~0u; };
    using Draw=VkDrawIndexedIndirectCommand;
    std::vector<Vertex> verts(16);
    for (unsigned i=1;i<16;++i) verts[i].uv.y=(i<=3 || (i>=7 && i<=9))?8.3f:(i<=9?7.8f:9.f);
    std::vector<uint32_t> indices{0,1,2,3,4,5,6,7,8,9,10,11,11,12,9};
    Range ranges[wood_levels]{};
    Draw draws[wood_levels]{};
    for (unsigned i=0;i<wood_levels;++i) {
        ranges[i]={1,0,15,9};
        draws[i]={15,0,0,1,0};
    }
    for (bool flat : {false,true}) {
        const size_t first=lower_first(2,flat)+2;
        std::vector<Draw> commands(first+2*wood_levels);
        auto copy=indices;
        vibe::forest_lod::wood_draws<Vertex>(verts,copy,ranges,draws,commands.data()+first,true,false);
        REQUIRE(copy.size()==indices.size()+6);
        CHECK(std::vector<uint32_t>(copy.end()-6,copy.end())==std::vector<uint32_t>{0,1,2,6,7,8});
        CHECK(commands[first].firstIndex==15);
        for (unsigned population : {0,11,235,1}) {
            auto slots=layout_draws(commands,{population,3},flat);
            REQUIRE(commands.size()==first+2*wood_levels);
            CHECK(slots==(population+3)*5+population*(wood_levels/2));
            for (unsigned i=0;i<wood_levels;++i) {
                const auto& cmd=commands[first+i];
                const auto start=population*(5+i/2);
                for (unsigned j=0;j<population;++j)
                    REQUIRE(veg_physical_slot(cmd.firstInstance+j)==start+(i%2?population-1-j:j));
                CHECK(cmd.indexCount==(i==0?6u:9u));
                CHECK(cmd.vertexOffset==1);
            }
        }
    }
}

TEST_CASE("progressive trunk cuts preserve roots, other materials and card pairs", "[veglod]") {
    using namespace vibe::forest_lod;
    struct Vertex { glm::vec3 position; glm::vec2 uv; };
    struct Range { uint32_t first_vertex=0, vertex_count=0, first_index=0, index_count=0, card_start=~0u, rt_start=0; };
    struct Draw { uint32_t firstIndex=0, indexCount=0; };
    std::vector<Vertex> vertices(1); // nonzero offset like a later tree in the bank
    std::vector<uint32_t> parent={0,1,2};
    constexpr unsigned sides=12, rings=11;
    for (unsigned y=0;y<rings;++y) for (unsigned s=0;s<sides;++s) {
        const float a=6.2831853f*float(s)/float(sides);
        vertices.push_back({{std::cos(a),float(y)*.4f,std::sin(a)},{.3f,7.6f}});
        if (y+1==rings) continue;
        const auto i=y*sides+s,j=y*sides+(s+1)%sides;
        parent.insert(parent.end(),{i,i+sides,j,j,i+sides,j+sides});
    }
    const auto woodEnd=uint32_t(parent.size());
    const uint32_t other=sides*rings;
    for (unsigned i=0;i<7;++i) vertices.push_back({{float(i),4,0},{.5f,i<3?2.f:7.f}});
    const std::array<uint32_t,9> tail={other,other+1,other+2,other+3,other+4,other+5,other+3,other+5,other+6};
    parent.insert(parent.end(),tail.begin(),tail.end());
    std::vector<uint32_t> indices;
    std::array<Range,5> ranges{};
    std::array<Draw,5> draws{};
    for (unsigned bucket : {0,2,1,3,4}) {
        auto& range=ranges[bucket];
        range={1,uint32_t(vertices.size()-1),uint32_t(indices.size()),uint32_t(parent.size()),woodEnd+3,3};
        indices.insert(indices.end(),parent.begin(),parent.end());
        if (bucket==3) {
            // Omit the top ring from the filtered list, keep the same card.
            indices.erase(indices.end()-tail.size()-sides*6,indices.end()-tail.size());
            range.card_start-=sides*6;
            range.index_count-=sides*6;
        }
        draws[bucket]={range.first_index,range.index_count};
    }
    Statistics stats{};
    SECTION("one collapse history drives both levels") {
        reduce<Vertex>(vertices,indices,ranges.data(),draws.data(),2,3,5.f,stats);
        CHECK(stats.schedules==1);
        CHECK(stats.ranges==2);
        CHECK(stats.after<stats.before);
        pack(indices,ranges,draws);
        size_t next=0;
        for (unsigned i : {0,2,1,3,4}) {
            auto r=ranges[i];
            REQUIRE(r.first_index==next);
            CHECK(draws[i].firstIndex==next);
            CHECK(draws[i].indexCount==r.index_count);
            next+=r.index_count;
            REQUIRE(next<=indices.size());
            const auto first=indices.begin()+r.first_index;
            CHECK(std::equal(first,first+3,parent.begin()));
            CHECK(r.rt_start==3);
            CHECK(r.card_start==r.index_count-6);
            CHECK(std::equal(tail.begin(),tail.end(),first+r.card_start-3));
            if (i==2 || i==3) {
                CHECK(r.index_count<parent.size());
                for (uint32_t j=r.rt_start;j<r.card_start-3;++j) CHECK(first[j]<other);
            } else CHECK(std::equal(parent.begin(),parent.end(),first));
        }
        CHECK(next==indices.size());
        CHECK(indices.size()==parent.size()*5-sides*6-3*(stats.before-stats.after));
    }
    SECTION("bad source bounds keep the authored mesh") {
        indices[ranges[2].first_index+3]=ranges[2].vertex_count;
        const auto original=indices;
        reduce<Vertex>(vertices,indices,ranges.data(),draws.data(),2,3,5.f,stats);
        CHECK(stats.schedules==0);
        CHECK(indices==original);
    }
    SECTION("full detail and mixed roots cannot be simplified") {
        const auto original=indices;
        reduce<Vertex>(vertices,indices,ranges.data(),draws.data(),0,1,5.f,stats);
        CHECK(stats.ranges==0);
        CHECK(indices==original);
    }
}

TEST_CASE("source materials stay aligned with occupied crown samples and local depth", "[veglod]") {
    using namespace vibe::forest_omm;
    const auto packed=CrownSurfaces::pack(.5f,.75f,9,.25f);
    CHECK((packed&1023u)==512u);
    CHECK(((packed>>10)&1023u)==767u);
    CHECK(((packed>>20)&15u)==9u);
    CHECK((packed>>24)==64u);
    std::array<float,25> depth{};
    CHECK(CrownSurfaces::openness(depth.data(),5,2,2,.1f)==1.f);
    depth[2]=.44f;
    CHECK(CrownSurfaces::openness(depth.data(),5,2,2,.1f)<.96f);
    depth[2]=200.f;
    CHECK(CrownSurfaces::openness(depth.data(),5,2,2,.1f)==1.f);
    CrownSurfaces samples;
    samples.append({7,0,9,0},{88,0,32,0});
    REQUIRE(samples.materials.size()==2);
    CHECK(samples.materials[1]==32u);
    REQUIRE(samples.reverse.size()==2);
    CHECK(samples.reverse[1].surface==samples.samples[1]);
    CHECK(samples.reverse[1].material==32u);
    CHECK(samples.blocks[0].mask==5u);
    CrownBake c;
    c.prepare_pattern(96,5);
    REQUIRE(c.pattern.size()==1024);
    for (const auto& p:c.pattern) {
        REQUIRE(p.pixel[0]<96*96);
        REQUIRE(p.pixel[1]<96*96);
    }
    c.prepare_pattern(32,5);
    for (const auto& p:c.pattern) REQUIRE(p.pixel[1]<32*32);
}

TEST_CASE("motion schedule merges branches in pairs of triangles with no lost cards", "[veglod]") {
    using namespace vibe::branch_shadow;
    vibe::game::LevelMesh mesh;
    mesh.card_index_start=3;
    mesh.idx={0,0,0};
    std::vector<uint32_t> remap, extra;
    for (uint32_t i=0;i<8;++i) {
        glm::vec3 origin((i&1)?2.f:-2.f,(i&4)?9.f:4.f,(i&2)?1.f:-1.f);
        auto start=uint32_t(mesh.verts.size());
        for (auto v: {glm::vec3(-1,0,0),glm::vec3(1,0,0),glm::vec3(-1,1,0),glm::vec3(1,1,0)}) {
            mesh.verts.push_back({origin+v,v,0,7});
            remap.push_back(uint32_t(remap.size()));
        }
        for (auto j:{0,1,3,0,3,2}) mesh.idx.push_back(start+j);
    }
    auto tree=split(mesh,remap,10,extra);
    REQUIRE(tree.parts==8);
    REQUIRE(tree.reduced.parts>0);
    REQUIRE(tree.reduced.parts<=3);
    REQUIRE(tree.reduced.arc>0.f);
    CHECK(collapse(tree,1,1,750,.1f)==0.f);
    CHECK(collapse(tree,35,1,750,.1f)==1.f);
    CHECK(collapse(tree,20,1,300,.1f)>=collapse(tree,20,1,1500,.1f));
    REQUIRE(extra.size()==96);
    std::array<int,8> seen{};
    for (auto& g:tree.reduced.groups) {
        REQUIRE(g.count%6==0);
        for (uint32_t i=0;i<g.count;i+=6) {
            uint32_t first=g.first+i, card=extra[first]/4;
            REQUIRE(card<8);
            ++seen[card];
            for (int j=0;j<6;++j) CHECK(extra[first+j]==mesh.idx[3+card*6+j]);
        }
    }
    for (int copies:seen) CHECK(copies==1);
}

TEST_CASE("failed crown views retain aligned opacity and surface offsets", "[veglod]") {
    vibe::forest_omm::CrownBake tree;
    std::array<uint8_t,8*8*4> rgba{},aux{};
    auto add=[&] { return tree.add_view({0,0,0},{1,0,0},{0,1,0},rgba.data(),8,8,3,7,aux.data()); };
    CHECK_FALSE(add());
    CHECK(tree.bytes.empty());
    CHECK(tree.positions.empty());
    std::fill_n(rgba.begin(),rgba.size()/2,uint8_t(255));
    REQUIRE(add());
    const auto original=tree.bytes;
    rgba.fill(255);
    CHECK_FALSE(add());
    CHECK(tree.bytes==original);
    CHECK(tree.positions.size()==6);
}

TEST_CASE("a distant grove replaces only complete unchanged sets with identical ray masks", "[veglod]") {
    using namespace vibe::groves;
    struct Plant {glm::vec4 pos_scale,rot_arch_phase;};
    std::array<Plant,4> plants{};
    for (int i=0;i<4;++i) plants[i]={{float(i),3,9,1},{.2f,0,.4f,1.1f}};
    Forest forest;
    const int offsets[]={0};
    forest.prepare(plants,offsets);
    REQUIRE(forest.cells.size()==1);
    forest.cells[0].address=12345;
    Selection selection;
    std::array<vibe::ptlas::Instance,4> original{}, output{};
    for (auto& inst:original) {
        inst.mask=127;
        inst.instanceShaderBindingTableRecordOffset=128;
        inst.accelerationStructureReference=321;
    }
    std::array<uint32_t,4> ids{};
    for (uint32_t i=0;i<4;++i) ids[i]=(3u<<30)|i;
    auto run=[&] {
        output=original;
        uint64_t hash=0;
        return selection.compact(forest,output.data(),4,ids,plants,hash);
    };
    REQUIRE(run()==1);
    CHECK(output[0].accelerationStructureReference==12345);
    CHECK(output[0].instanceShaderBindingTableRecordOffset==tagBase);
    CHECK(output[0].transform.matrix[2][3]==9.f);
    CHECK(selection.removed==3u);
    selection.epoch=~0u;
    original[1].mask=126;
    CHECK(run()==4);
    original[1].mask=127;
    CHECK(run()==1);
    ids[3]&=0xffffffu;
    CHECK(run()==4);
    ids[3]|=3u<<30;
    original[1].mask=0;
    CHECK(run()==4);
    original[1].mask=127;
    original[0].instanceShaderBindingTableRecordOffset=100;
    CHECK(run()==4);
    original[0].instanceShaderBindingTableRecordOffset=128;
    plants[2].pos_scale.w=0;
    CHECK(run()==4);
    plants[2].pos_scale.w=1;
    plants[2].pos_scale.z=11;
    CHECK(run()==4);
    plants[2].pos_scale.z=9;
    CHECK(run()==1);
    Record r(forest.members[0],12,true);
    CHECK(r.matrix[1][1]==Catch::Approx(1.1));
    CHECK(r.matrix[1][1]*r.inverseStretch==Catch::Approx(1/1.1));
    CHECK(r.season>=0.f);
}

TEST_CASE("adaptive forest pages refine dense stands and coalesce after clearing", "[veglod]") {
    using namespace vibe::ptlas;
    Spatial s;
    s.init(4096,256,true);
    std::vector<Instance> items(250);
    for (auto& item:items) item.mask=127;
    s.measure(items,{0,250,250,250});
    CHECK(s.depth(0,0)==3u);
    CHECK(s.tree_cell(0,0)!=s.tree_cell(15,0));
    s.measure(items,{0,3,250,250});
    CHECK(s.depth(0,0)==0u);
    CHECK(s.tree_cell(0,0)==s.tree_cell(15,0));
    CHECK(s.tree_cell(-1,0)!=s.tree_cell(0,0));
}


TEST_CASE("bark follows the arc of a tapered fork across the seam without changing stem LOD", "[veglod]") {
    namespace bark = vibe::forest_bark;
    vibe::game::LevelMesh mesh;
    mesh.idx = {0,0,0};
    mesh.rt_index_start = 3;
    auto ring = [&](glm::vec3 centre, float r) {
        for (auto n : {glm::vec3(1,0,0), glm::vec3(0,0,1), glm::vec3(-1,0,0), glm::vec3(0,0,-1)})
            mesh.verts.push_back({centre+r*n, n, 63.f+r, 8.f});
    };
    auto join = [&](unsigned first) {
        for (unsigned j=0; j<4; ++j) {
            unsigned a=first+j, b=first+(j+1)%4;
            mesh.idx.insert(mesh.idx.end(), {a,a+4,b,b,a+4,b+4});
        }
    };
    ring({0,0,0},.50f);
    ring({0,2,0},.25f);
    ring({3,6,0},.10f);
    join(0); join(4);
    ring({0,2,0},.20f);
    ring({1,2,0},.12f);
    join(12);
    mesh.card_index_start = uint32_t(mesh.idx.size());
    mesh.idx.insert(mesh.idx.end(), {0,1,2,2,3,0});
    std::vector<float> material(mesh.verts.size(),0);
    auto write = [&](uint32_t i, float v) { material.at(i)=v; };
    REQUIRE(bark::map_tubes(mesh,write) == 20);
    const unsigned cm[] = {0,200,700,0,100};
    for (unsigned i=0; i<material.size(); ++i) {
        const auto v = material[i];
        CHECK(bark::tube(v));
        CHECK(int(v+.5f)==8);
        CHECK(vibe::veglod::element_priority(mesh.verts[i].u,v)==vibe::veglod::element_priority(mesh.verts[i].u,8.f));
        const auto packed = unsigned((v-7.5f)*2097152.f);
        CHECK((packed&127u)==(i%4)*32u);
        // (the ring's distance, and how far this point of it lies ahead: a ring may stand slanted on its limb)
        const glm::vec3 along = i<8 ? glm::vec3(0,1,0) : i<12 ? glm::vec3(.6f,.8f,0) : glm::vec3(1,0,0);
        const glm::vec3 centre = i<4 ? glm::vec3(0) : i<8 ? glm::vec3(0,2,0) : i<12 ? glm::vec3(3,6,0) : i<16 ? glm::vec3(0,2,0) : glm::vec3(1,2,0);
        const float want = std::max(float(cm[i/4])+100.f*glm::dot(mesh.verts[i].p-centre,along),0.f);
        CHECK(std::abs(float(packed>>7)-want)<=.51f);
    }
    CHECK(bark::tube(8.f));
    CHECK_FALSE(bark::tube(7.f));
    CHECK_FALSE(bark::tube(8.012f));
    CHECK(bark::tag(63,64,100.f)<8.f);
    // Geometry with ground weights and an unrelated triangle layout stays on
    // its original material. Never reinterpret the card range as tubes.
    mesh.verts[0].v=8.012f;
    mesh.idx[3+24+2]=999;
    mesh.card_index_start=3+48;
    CHECK(bark::map_tubes(mesh,write)==0);
}

TEST_CASE("tree mip surfaces follow the visible material through gaps and octahedral seams", "[veglod]") {
    namespace filter = vibe::forest_filter;
    uint8_t out[4]{};
    // A downward-facing leaf straddles the fold. The background contains
    // unrelated normals, far depth and a bark mark from the bake's padding.
    const uint8_t a[] = {0,0,180,255, 255,255,60,255};
    const uint8_t b[] = {127,127,0,0, 127,127,0,0};
    filter::surface(out,a,b,100,100,0,0);
    CHECK(filter::decode(out[0],out[1]).y < -.999f);
    CHECK(out[2] == 120);
    CHECK(out[3] == 255);
    filter::surface(out,a,b,75,25,100,0);
    CHECK(out[2] == 75);
    CHECK(out[3] == 128);
    filter::surface(out,a,b,0,0,0,0);
    CHECK(out[2] == 60);
    CHECK(out[3] == 128);
}

TEST_CASE("baked crown cuts match area for different alpha distributions and survive the flat varying", "[veglod]") {
    namespace filter = vibe::forest_filter;
    filter::Coverage corner, sparse, dense;
    corner.add(255,0,0,0);
    corner.add(0,255,0,0);
    corner.add(0,0,255,0);
    corner.add(0,0,0,255);
    CHECK(corner.histogram[143] == 1);
    CHECK(corner.histogram[48] == 2);
    CHECK(corner.histogram[16] == 1);
    for (unsigned a : {250u,112u,82u,66u}) sparse.add(a,a,a,a);
    for (unsigned a : {154u,142u,107u,107u}) dense.add(a,a,a,a);
    CHECK(48 + 3*sparse.cut() == 111);
    CHECK(48 + 3*dense.cut() == 141);
    bool exact = true;
    for (unsigned bits=0; bits<32768; ++bits) {
        const float row = 36.f + filter::tag(bits);
        const float kind = 1.f + (row-std::floor(row));
        if (std::floor(row)!=36.f || kind>=1.5f || unsigned((kind-1.f)*131072.f+.5f)!=bits+1) exact = false;
    }
    CHECK(exact);
}

TEST_CASE("only tree blocks receive coverage weighting and the full auxiliary chain reaches 1x1", "[veglod]") {
    namespace filter = vibe::forest_filter;
    constexpr int h = vibe::canopy::block, w = 2*h;
    constexpr size_t base = size_t(w)*h*4;
    std::vector<uint8_t> rgb(base), aux(base);
    // One leaf on each side of the tree / overhead stand boundary.
    for (int x : {h-1,h}) {
        rgb[x*4+3]=255;
        aux[x*4+2]=240;
        aux[x*4+3]=200;
    }
    CHECK(filter::build(w,h,2,rgb,aux).levels == 0);
    CHECK(aux.size() == base);
    auto chain = filter::build(w,h,1,rgb,aux);
    REQUIRE(chain.levels == 11);
    REQUIRE(chain.curves.size() == 1);
    size_t bytes = 0;
    for (int l=0; l<11; ++l) bytes += 4*std::max(1,w>>l)*std::max(1,h>>l);
    REQUIRE(aux.size() == bytes);
    CHECK(aux[(h-1)*4+2] == 240);
    const auto* edge = aux.data()+base+h/2*4;
    CHECK(edge[-2] == 240);
    CHECK(edge[-1] == 200);
    CHECK(edge[2] == 60);
    CHECK(edge[3] == 50);
    CHECK(aux[base+base/4+(h/4-1)*4+2] == 240);
}

TEST_CASE("crown groups preserve each pair of leaf triangles and its atlas parity", "[veglod]") {
    namespace wind = vibe::branch_shadow;
    vibe::game::LevelMesh mesh;
    mesh.card_index_start = 3;
    mesh.idx = {0, 0, 0};
    std::vector<uint32_t> remap;
    std::vector<uint32_t> extra{999};
    for (glm::vec3 centre : {glm::vec3(2,8,2), glm::vec3(-2,3,-2), glm::vec3(2,8,2)}) {
        const auto start = uint32_t(mesh.verts.size());
        for (auto v: {glm::vec3(-1,0,0), glm::vec3(1,0,0), glm::vec3(-1,1,0), glm::vec3(1,1,0)}) {
            mesh.verts.push_back({centre+v, v, 0, 7});
            remap.push_back(11u-uint32_t(remap.size()));
        }
        for (uint32_t i: {0u,1u,3u,0u,3u,2u}) mesh.idx.push_back(start+i);
    }
    const auto tree = wind::split(mesh,remap,10,extra);
    REQUIRE(tree.parts == 2);
    CHECK(tree.groups[0].count == 6);
    CHECK(tree.groups[7].count == 12);
    CHECK(tree.groups[7].centre.y == 8);
    REQUIRE(extra.size() == 19);
    for (uint32_t j=0; j<18; ++j) {
        const uint32_t card[] = {1,0,2};
        CHECK(extra[j+1] == remap[mesh.idx[3+card[j/6]*6+j%6]]);
    }
    mesh.idx.pop_back();
    CHECK(wind::split(mesh,remap,10,extra).parts == 0);
    CHECK(extra.size() == 19);
}

TEST_CASE("ray crown motion tapers at the rim and is coherent across gusts", "[veglod]") {
    namespace wind = vibe::branch_shadow;
    const glm::vec3 base(130,20,-38), tip(2,12,2);
    const auto at = [&](float t,float d,float s) {
        return wind::displacement(wind::wind(base,d,s,t),tip,13.f,.4f);
    };
    CHECK(glm::length(at(1,5,0)) == 0.f);
    CHECK(glm::length(at(1,38,1)) == 0.f);
    CHECK(glm::length(at(1,29,1)) == Catch::Approx(.5f*glm::length(at(1,20,1))));
    CHECK(glm::distance(at(1,5,1),at(1.0001f,5,1)) < .001f);
    CHECK(glm::distance(at(1,5,1),at(2,5,1)) > .001f);
    CHECK(glm::length(wind::displacement(wind::wind(base,1,1,1),{},13.f,.4f)) == 0.f);
}

TEST_CASE("wind splits a whole live tree or leaves its original ray shape alone", "[veglod]") {
    namespace wind = vibe::branch_shadow;
    using I = vibe::ptlas::Instance;
    struct Plant { glm::vec4 pos_scale, rot_arch_phase; };
    struct Shape { uint64_t addr; };
    struct Model { float height; };
    const std::array<Plant,1> plants{{{{0,0,1,1},{0,0,1,1}}}};
    const std::array<Shape,4> bank{{{256},{512},{768},{1024}}};
    const std::array<Model,1> models{{{10.f}}};
    wind::Tree tree{};
    tree.wood = 1;
    tree.parts = 2;
    tree.groups[0] = {{1,9,1}, 0, 6, 2};
    tree.groups[1] = {{-1,5,1}, 6, 6, 3};
    const std::array<wind::Tree,1> layouts{tree};
    I original{};
    for (int i=0; i<3; ++i) original.transform.matrix[i][i] = 1.f;
    original.transform.matrix[2][3] = 1;
    original.accelerationStructureReference = 256;
    original.mask = 127;
    original.instanceCustomIndex = 42;
    original.instanceShaderBindingTableRecordOffset = 11;
    std::array<I,3> list{};
    auto apply = [&](uint32_t capacity, uint32_t id, float t, float s) {
        list[0] = original;
        uint32_t n=1;
        uint64_t hash=0;
        const auto active = wind::animate(list.data(),n,capacity,hash,0,1,&original,{&id,1},layouts,plants,
                                          bank,models,4,{},s,t);
        CHECK(n == 1+2*active);
        return active;
    };
    CHECK(apply(2,0,1,1) == 0);
    CHECK(list[0].accelerationStructureReference == 256);
    CHECK(apply(3,0,1,0) == 0);
    CHECK(apply(3,~0u,1,1) == 0);
    CHECK(apply(3,1u<<30,1,1) == 0);
    REQUIRE(apply(3,0,1,1) == 1);
    CHECK(list[0].accelerationStructureReference == 512);
    CHECK(list[2].accelerationStructureReference == 1024);
    CHECK(list[2].instanceCustomIndex == 42);
    CHECK(list[2].instanceShaderBindingTableRecordOffset == 11);
    CHECK(list[2].mask == 127);
    CHECK(list[2].transform.matrix[2][3] == 1.f);
    const float old = list[1].transform.matrix[0][1];
    CHECK(apply(3,0,3,1) == 1);
    CHECK(list[1].transform.matrix[0][1] != old);
    original.accelerationStructureReference = 2048; // winter bank
    CHECK(apply(3,0,1,1) == 0);
    CHECK(wind::budget_fade(1.f,0.f)==1.f);
    CHECK(wind::budget_fade(1.f,1.f)==0.f);
    CHECK(wind::budget_fade(1.125f,1.f)==.5f);
    CHECK(wind::budget_fade(1.25f,1.f)==1.f);
    CHECK(wind::shadow_priority(0.f,.3f)==0.f);
    CHECK(wind::shadow_priority(38.f,20.f)==0.f);
    CHECK(wind::shadow_priority(3.f,1.f)==Catch::Approx(wind::shadow_priority(18.f,6.f)));
    CHECK(wind::shadow_priority(3.f,1.f)>wind::shadow_priority(36.f,12.f));
}


TEST_CASE("moving shadows favour larger projected motion and retain nearest equal trees", "[veglod]") {
    namespace wind = vibe::branch_shadow;
    using I = vibe::ptlas::Instance;
    struct Plant { glm::vec4 pos_scale, rot_arch_phase; };
    struct Shape { uint64_t addr; };
    struct Model { float height; };
    const std::array<Shape,4> bank{{{256},{512},{768},{1024}}};
    const std::array<Model,1> models{{{10.f}}};
    std::array<wind::Tree,1> layouts{};
    layouts[0].wood = 1;
    layouts[0].parts = 2;
    layouts[0].groups[0] = {{1,9,1}, 0, 6, 2};
    layouts[0].groups[1] = {{-1,5,1}, 6, 6, 3};
    constexpr uint32_t total = wind::max_trees+2;
    std::array<I,total> original{};
    std::array<I,total*3> dst{};
    std::array<Plant,total> plants{};
    std::array<uint32_t,total> selection{};
    for (uint32_t i=0; i<total; ++i) {
        selection[i]=i;
        plants[i]={{0,0,float(total-i),1},{0,0,1,1}};
        original[i].mask=127;
        original[i].instanceCustomIndex=i;
        original[i].accelerationStructureReference=256;
        for (int j=0; j<3; ++j) original[i].transform.matrix[j][j]=1;
        dst[i]=original[i];
    }
    uint64_t hash=0;
    uint32_t n=total;
    CHECK(wind::animate(dst.data(),n,uint32_t(dst.size()),hash,0,total,original.data(),selection,
                        layouts,plants,bank,models,4,{},1,1) == wind::max_trees);
    CHECK(n == total+2*wind::max_trees);
    CHECK(dst[0].accelerationStructureReference == 256);
    CHECK(dst[1].accelerationStructureReference == 256);
    CHECK(dst[2].accelerationStructureReference == 512);
    CHECK(dst[total-1].accelerationStructureReference == 512);
    CHECK(dst[total].instanceCustomIndex == 2);
    CHECK(dst[n-1].instanceCustomIndex == total-1);

    // A dense stand of short plants should not freeze a larger tree's
    // shadow. Vary only the vertical scale carried by the ray transform.
    for (unsigned i=1;i<total;++i) original[i].transform.matrix[1][1]=.1f;
    for (float clock : {1.f,12.f,35.f}) {
        std::copy(original.begin(),original.end(),dst.begin());
        n=total;
        CHECK(wind::animate(dst.data(),n,uint32_t(dst.size()),hash,0,total,original.data(),selection,
                            layouts,plants,bank,models,4,{},1,clock) == wind::max_trees);
        CHECK(n==total+2*wind::max_trees);
        CHECK(dst[0].accelerationStructureReference==512);
        CHECK(dst[1].accelerationStructureReference==256);
        CHECK(dst[2].accelerationStructureReference==256);
        CHECK(dst[total-1].accelerationStructureReference==512);
        CHECK(dst[total].instanceCustomIndex==0);
    }
}

TEST_CASE("GPU partition inputs keep packed cells, alignments and published tail coverage", "[veglod]") {
    using namespace vibe::ptlas;
    PartitionFrame shortened{{12,7012,7112,3800},4000};
    CHECK(shortened.bytes()==4000*sizeof(Instance));
    CHECK(shortened.ranges.parts_end==4000u);
    PartitionFrame emptyParts{{12,3800,4000,3800},4000};
    CHECK(emptyParts.bytes()==4000*sizeof(Instance));
    CHECK(emptyParts.ranges.parts_end==4000u);
    PartitionFrame frame{{2,4,5,7},8};
    Instance list[8]{};
    list[2].instanceCustomIndex=345;
    list[2].mask=0x9a;
    list[7].accelerationStructureReference=1234567;
    uint64_t cells[8]{};
    cells[5]=cell(-1000.f,1500.f);
    cells[6]=cell(131.f,-817.f);
    std::vector<std::byte> packed(frame.bytes());
    frame.pack(packed.data(),list,cells);
    REQUIRE(packed.size()==8*64+2*8);
    CHECK(std::memcmp(packed.data(),list,sizeof(list))==0);
    CHECK(std::memcmp(packed.data()+sizeof(list),cells+5,16)==0);
    for (uint32_t capacity : {4096u,32768u,65535u,65536u}) {
        for (uint32_t bins : {1u,257u,48*page_count(capacity)}) {
            PartitionDispatch d{capacity,bins};
            auto p=d.params(256,4096,frame,capacity);
            CHECK(p.parts==256+sizeof(list));
            CHECK(p.first==2*page_count(capacity));
            CHECK(p.history%16==0);
            CHECK(p.history>=p.table+3072*4+8*bins);
            CHECK(p.dst%256==0);
            CHECK(p.dst>=p.history+80*capacity);
            CHECK(p.writes+capacity*sizeof(Write)==p.table+d.bytes());
            CHECK(d.groups(p)==(std::max(2u,bins)+127)/128);
            p.phase=1;
            CHECK(d.groups(p)==1);
            p.phase=2;
            CHECK(d.groups(p)==(capacity+127)/128);
            p=d.params(256,4096,{},capacity);
            p.phase=2;
            CHECK(d.groups(p)*128>=capacity);
            p.previous=0;
            CHECK(d.groups(p)==0);
        }
    }
}

TEST_CASE("partition edits preserve identity, refresh refits and retire disappearing slots", "[veglod]") {
    using namespace vibe::ptlas;
    Changes changes;
    std::vector<Instance> items(1030);
    std::vector<Write> edits(items.size());
    const Ranges ranges{1, 512, 514, 1029};
    for (uint32_t i=0; i<items.size(); ++i) {
        auto& a = items[i];
        a.transform.matrix[0][3] = float(i);
        a.mask = 0x7f;
        a.flags = 0x11;
        a.instanceShaderBindingTableRecordOffset = 9;
        a.instanceCustomIndex = 14000 + i;
        a.accelerationStructureReference = 0x10000 + i*256;
    }
    REQUIRE(changes.collect(items, ranges, edits.data()) == items.size());
    CHECK(edits[511].partitionIndex == 0);
    CHECK(edits[512].partitionIndex == 3);
    CHECK(edits[514].partitionIndex == 2);
    CHECK(edits[1029].partitionIndex == 5);
    CHECK(edits[514].instanceID == 14514);
    CHECK(edits[514].instanceFlags == 1); // never enable explicit AABBs for leaf OMM flags
    CHECK(edits[514].instanceMask == 0x7f);
    CHECK(edits[514].instanceContributionToHitGroupIndex == 9);
    CHECK(edits[514].transform.matrix[0][3] == 514.f);
    REQUIRE(changes.collect(items, ranges, edits.data()) == 4);
    CHECK(edits[0].instanceIndex == 0);
    CHECK(edits[1].instanceIndex == 512);
    CHECK(edits[2].instanceIndex == 513);
    CHECK(edits[3].instanceIndex == 1029);
    items[45].mask = 0;
    items[168].accelerationStructureReference += 256;
    items[889].transform.matrix[1][3] = 18.f;
    REQUIRE(changes.collect(items, ranges, edits.data()) == 7);
    CHECK(edits[1].accelerationStructure == 0);
    CHECK(edits[2].accelerationStructure == items[168].accelerationStructureReference);
    CHECK(edits[5].instanceIndex == 889);
    items.resize(514);
    REQUIRE(changes.collect(items, {1,514,514,514}, edits.data()) == 519);
    CHECK(edits[1].partitionIndex == 2); // same bytes, changed category
    CHECK(edits[3].instanceIndex == 514);
    CHECK(edits[3].accelerationStructure == 0);
    CHECK(edits[518].instanceIndex == 1029);
    CHECK(edits[518].accelerationStructure == 0);
    REQUIRE(changes.collect({}, {}, edits.data()) == 514);
    REQUIRE(changes.collect({}, {}, edits.data()) == 0);
    CHECK(page_count(65536) == 128);
    CHECK(page_count(4097) == 9);
}

TEST_CASE("spatial partitions keep slot IDs and bound dense cells", "[veglod]") {
    using namespace vibe::ptlas;
    Changes changes;
    std::vector<Instance> items(1030);
    std::vector<Write> edits(items.size());
    // Just one spatial bin. Every spill must still have a valid partition.
    const auto count = changes.spatial.init(1030, 7);
    REQUIRE(count == 7);
    const Ranges ranges{0,1028,1029,1030};
    for (auto& i: items) { i.mask = 1; i.accelerationStructureReference = 256; }
    REQUIRE(changes.collect(items, ranges, edits.data()) == 1030);
    std::vector<uint32_t> histogram(count);
    for (uint32_t i=0; i<items.size(); ++i) {
        REQUIRE(edits[i].partitionIndex < count);
        CHECK(edits[i].instanceIndex == i);
        ++histogram[edits[i].partitionIndex];
    }
    CHECK(*std::max_element(histogram.begin(),histogram.end()) == page_size);
    CHECK(histogram[6] == 512);
    CHECK(changes.collect(items, ranges, edits.data()) == 1);
    CHECK(cell(-.1f, 0.f) != cell(0.f, 0.f));
    CHECK(cell(0.f, 0.f) != cell(0.f, -.1f));
    CHECK(changes.spatial.init(1030, 55) == 55); // physical partition limit
    changes.spatial.part_cells[1029] = cell(260, 100);
    changes.collect(items, ranges, edits.data());
    CHECK(changes.partitions[0] != changes.partitions[1029]);
    CHECK(changes.partitions[0] == changes.partitions[211]);
    CHECK(changes.partitions[0] != changes.partitions[512]);
}

TEST_CASE("terrain spends triangles on projected curvature with a stable retreat threshold", "[veglod]") {
    int samples = 0;
    const auto plane = [&](float x, float z){ ++samples; return x*2.f-z; };
    const auto slope = tpnodes::sample(plane, -2, 1, 64.f, true);
    CHECK(samples == 25);
    CHECK(slope.residual == 0.f);
    const auto legacy = tpnodes::sample(plane, -2, 1, 64.f);
    CHECK(legacy.lo == slope.lo);
    CHECK(legacy.hi == slope.hi);
    auto saddle = tpnodes::sample([](float x, float z){ return x*z; }, -2, 1, 64.f, true);
    CHECK(saddle.residual == 256.f);
    auto split = [](float d, float e, bool past=false, float focal=800.f){
        return tpnodes::refine(d, 64.f, 2.f, e, focal, 64, past);
    };
    CHECK_FALSE(split(110, slope.residual));
    CHECK(split(110, slope.residual, true));
    CHECK(split(110, legacy.residual));
    CHECK_FALSE(split(128, -1.f));
    CHECK(split(145, saddle.residual));
    CHECK_FALSE(split(145, saddle.residual, false, 300));
    CHECK_FALSE(split(200, 1.e6f, true));
}

using namespace vibe;
using Catch::Approx;

TEST_CASE("leaf micromaps share the ray shader's atlas layout and triangle parity", "[veglod]") {
    namespace lc = vibe::leaf_coverage;
    constexpr int tile = 128, w = tile * 4, h = tile * 4;
    std::vector<uint8_t> pixels(w * h * 4);
    // Cell 5 is the top-right tile. Opaque below the atlas diagonal,
    // i.e. (u > v) in the leaf card's up-facing texture coordinates.
    for (int y=0; y<tile; ++y)
        for (int x=0; x<tile; ++x)
            if (x + y >= tile) pixels[4 * (y*w + 3*tile + x) + 3] = 255;
    constexpr unsigned level = 5, n = 1u << (2*level);
    const auto mask = lc::bake(pixels,w,h,level);
    REQUIRE(mask.stride() == n/4);
    unsigned even=0, odd=0, clear=0;
    for (unsigned i=0; i<n; ++i) {
        even += mask.state(10,i) == lc::test_hit;
        odd += mask.state(11,i) == lc::test_hit;
        clear += mask.state(11,i) == lc::clear;
    }
    REQUIRE(even > n * 95 / 100);
    REQUIRE(odd < n * 5 / 100);
    REQUIRE(clear > n * 70 / 100);
    REQUIRE(clear + odd < n); // the near shader still samples the uncertain edge
    REQUIRE(mask.covered == even + odd);
    REQUIRE(mask.holes == 30*n + clear);
    REQUIRE(lc::bake({},w,h,level).bytes.empty());
    REQUIRE(lc::bake(pixels,w-1,h,level).bytes.empty());
    REQUIRE(lc::bake(pixels,w,h,31).bytes.empty());
}

TEST_CASE("micromap winding covers each side of the leaf and preserves faint edge tests", "[veglod]") {
    namespace lc = vibe::leaf_coverage;
    constexpr int tile=64, w=tile*4, h=tile*4;
    std::vector<uint8_t> rgba(w*h*4, 0);
    // Each tile has a different width. Count both triangular halves to
    // verify the tile order as well as binary coverage.
    for (int y=0; y<h; ++y) {
        for (int x=0; x<w; ++x) {
            int id = (y/tile/2)*8 + (x/tile/2)*4 + ((y/tile)&1)*2 + ((x/tile)&1);
            rgba[(y*w+x)*4+3] = x%tile < (id+1)*4 ? 255 : 0;
        }
    }
    constexpr unsigned level=4, n = 1u << (2*level);
    const auto mask = lc::bake(rgba,w,h,level);
    for (unsigned k=0; k<lc::cells; ++k) {
        unsigned hits=0;
        for (unsigned i=0; i<n; ++i)
            for (unsigned side=0; side<2; ++side)
                hits += mask.state(k*2+side,i) == lc::test_hit;
        REQUIRE(hits == (k+1) * 2*n/16);
    }
    std::fill(rgba.begin(),rgba.end(),1);
    auto faint = lc::bake(rgba,w,h,level);
    REQUIRE(faint.holes == 0);
    REQUIRE(faint.covered == 0);
    REQUIRE(faint.state(15,n-1) == lc::test_miss);
}

TEST_CASE("every hardware microtriangle maps to a unique material slot including edges", "[veglod]") {
    for (unsigned level : {2u,4u,7u,9u}) {
        const unsigned side=1u<<level;
        std::vector<uint8_t> visits(side*side);
        bool bijective = true;
        for (unsigned i=0; i<side*side; ++i) {
            float corners[3][2];
            ommlod::micro2bary(i,level,corners);
            const float u=(corners[0][0]+corners[1][0]+corners[2][0])/3.f;
            const float v=(corners[0][1]+corners[1][1]+corners[2][1])/3.f;
            unsigned slot=forest_omm::forest_surface_index(u,v,side);
            if (slot>=visits.size() || visits[slot]++) bijective = false;
        }
        CHECK(bijective);
        CHECK(forest_omm::forest_surface_index(0,0,side)==0u);
        CHECK(forest_omm::forest_surface_index(0,1,side)==side*side-1u);
        CHECK(forest_omm::forest_surface_index(1,0,side)==2*side-2u);
        CHECK(forest_omm::forest_surface_index(.5f,.5f,side)<side*side);
    }
}

TEST_CASE("sparse tree materials follow the exact opacity decisions in both halves of all three planes", "[veglod]") {
    constexpr unsigned tile=16, pitch=24, level=5, side=1u<<level, count=side*side;
    std::vector<uint8_t> color(4*pitch*tile), aux(color.size());
    std::vector<forest_omm::CrownSurfaces::Source> source(tile*tile);
    forest_omm::CrownBake tree;
    for (unsigned view=0; view<3; ++view) {
        for (unsigned y=0; y<tile; ++y) for (unsigned x=0; x<tile; ++x) {
            const size_t p=(y*pitch+x)*4;
            const unsigned texel=1+x+tile*(y+view*tile);
            source[y*tile+x]={texel,{texel+1000,texel+2000}};
            color[p]=uint8_t(16*x); color[p+1]=uint8_t(16*y); color[p+2]=uint8_t(view*100);
            color[p+3]=uint8_t((x+3*y)%4*85);
            aux[p]=uint8_t(x+20); aux[p+1]=uint8_t(y+40); aux[p+3]=uint8_t((x%2)*255);
        }
        REQUIRE(tree.add_view({0,0,0},{1,0,0},{0,1,0},color.data(),pitch,tile,level,view,aux.data(),source.data()));
    }
    const auto& data=tree.surfaces;
    REQUIRE(data.blocks.size()==6*count/32);
    REQUIRE(data.samples.size()<6*count);
    REQUIRE(data.materials.size()==data.samples.size());
    REQUIRE(data.reverse.size()==data.samples.size());
    size_t occupied=0;
    for (unsigned i=0; i<count; ++i) {
        float c[3][2];
        ommlod::micro2bary(i,level,c);
        const float u=(c[0][0]+c[1][0]+c[2][0])/3.f, v=(c[0][1]+c[1][1]+c[2][1])/3.f;
        for (unsigned face=0; face<6; ++face) {
            const unsigned id=face*count+forest_omm::forest_surface_index(u,v,side);
            const auto& block=data.blocks[id/32];
            const unsigned bit=1u<<(id%32);
            const unsigned omm=face*count+i;
            const bool hit=((tree.bytes[omm/4]>>(2*(omm%4)))&3u)!=0;
            REQUIRE(((block.mask&bit)!=0)==hit);
            if (!hit) continue;
            const unsigned offset=block.first+std::popcount(block.mask&(bit-1u));
            REQUIRE(offset<data.samples.size());
            const unsigned word=data.samples[offset];
            const unsigned x=unsigned((face%2 ? u : u+v)*tile), y=unsigned((face%2 ? u+v : v)*tile);
            const unsigned texel=1+x+tile*(y+face/2*tile);
            CHECK(data.materials[offset]==texel);
            CHECK(data.reverse[offset].surface==texel+1000);
            CHECK(data.reverse[offset].material==texel+2000);
            CHECK((word>>16 & 255u)==x+20);
            CHECK((word>>24)==y+40);
            CHECK(((word>>15)&1u)==x%2);
            CHECK(((word>>10)&31u)==((face/2)*100*31+127)/255);
            ++occupied;
        }
    }
    CHECK(occupied==data.samples.size());
}

TEST_CASE("a distant tree maps the upper-right part of a view onto its first triangle", "[veglod]") {
    constexpr unsigned tile=16, pitch=32, level=4, count=1u<<(2*level);
    std::vector<uint8_t> pixels(4*tile*pitch);
    // Deliberately offset the input inside a wider atlas.
    uint8_t* src = pixels.data()+tile*4;
    for (unsigned y=0; y<tile; ++y)
        for (unsigned x=tile/2; x<tile; ++x)
            src[(y*pitch+x)*4+3] = y<tile/2 ? 255 : 0;
    forest_omm::CrownBake tree;
    for (int i=0; i<3; ++i)
        REQUIRE(tree.add_view({0,5,0},{2,0,0},{0,5,0},src,pitch,tile,level,0));
    REQUIRE(tree.positions.size()==18);
    CHECK(tree.positions[0]==glm::vec3(-2,10,0));
    CHECK(tree.positions[2]==glm::vec3(2,0,0));
    CHECK(tree.positions[5]==glm::vec3(-2,0,0));
    REQUIRE(tree.bytes.size()==6*count/4);
    unsigned hits = 0;
    for (unsigned i=0; i<6*count; ++i) {
        const unsigned state = (tree.bytes[i/4] >> (2*(i%4))) & 3u;
        if (state) {
            REQUIRE(state == 1u);
            REQUIRE((i/count)%2 == 0);
            ++hits;
        }
    }
    REQUIRE(hits==6*count/4);
    unsigned half = 0;
    for (unsigned i=0; i<4096; ++i) half += forest_omm::CrownBake::occupied(128,i);
    CHECK(half > 1900);
    CHECK(half < 2200);
}

TEST_CASE("projected plant motion keeps the wind field and resolves branches beyond leaf flutter", "[veglod]") {
    using veg_motion::forest_motion;
    CHECK(forest_motion(74,10,160,0,true) == 1.f);
    CHECK(forest_motion(48,1,160,0,false) == 1.f);
    CHECK(forest_motion(160,10,430,1,true) == 0.f);
    CHECK(forest_motion(160,10,430,1,false) > 0.f);
    CHECK(forest_motion(160,10,1600,1,true) == 1.f);
    CHECK(forest_motion(160,10,1600,.05f,true) == 0.f);
    for (bool leaf : {true,false}) {
        float last = 1.f;
        for (int m=0; m<256; ++m) {
            float now = forest_motion(float(m),12,430,.4f,leaf);
            REQUIRE(now >= 0.f);
            REQUIRE(now <= last);
            REQUIRE(last-now < .11f);
            last = now;
        }
    }
}

TEST_CASE("forest edge tests cover leaning trees, expanding leaves and roots on a bank", "[veglod]") {
    using namespace vibe::veglod;
    PlantBounds b;
    b.add({0,16,0}, {0,1,0}, 0, 0);
    b.add({1,7,0}, {-1,0,0}, .5f, 8);
    b.add({2,12,1}, {0,0,1}, 0, 9);
    b.add({0,0,2}, {0,1,0}, .25f, 8.3f);
    CHECK(b.wood.x == Approx(1.5f));  // tube axis
    CHECK(b.leaves.x == Approx(2.f)); // pivot
    CHECK(b.leaves.w == Approx(1.f));
    CHECK(b.roots.y == Approx(-.25f));

    for (float stretch : {.7f,1.f,1.3f}) {
        const float s = 1.2f, h = 16.f*s*stretch;
        const float wind = plant_wind(h);
        CHECK(wind >= .061f*h + .03f);
        for (float detail : {.03f,.42f,1.f}) {
            const float quantised = veg_draw_detail(veg_draw_pack(detail,0,0,0));
            const float blade = plant_blade(b.leaves.w,s,stretch,quantised);
            CHECK(blade == Approx(s*glm::max(1.f,stretch)/std::sqrt(glm::max(.03f,quantised))));
            for (float y : {-1.f,-.8f,-.5f,0.f,.5f,.8f,1.f}) {
                const vec3 n{std::sqrt(1.f-y*y),y,0};
                const float reach = plant_plane_reach(b.wood,b.leaves,b.roots,n,s,stretch,wind,blade);
                CHECK(reach >= n.x*s*2.f + y*s*stretch*12.f + blade + wind - .0001f);
                CHECK(reach >= y*h + wind - .0001f);
                CHECK(reach >= n.x*s*2.f + glm::abs(y)*(8.4f+.04f*s) - .0001f);
                // The old sphere extended more than eight metres sideways.
                if (y == 0.f && detail == 1.f) CHECK(reach < 6.f);
            }
        }
    }
}

TEST_CASE("a close tree can lose the offscreen crown only above the last visible triangle", "[veglod]") {
    using namespace vibe::veglod;
    PlantBounds b;
    b.wood.w = 9.f;
    b.add({2,11,0}, {0,1,0}, .4f, 8);
    b.add({3,12,0}, {1,0,0}, 0, 7);
    CHECK(b.below(9, {1,9,0}, {}, 0, 0));
    CHECK(b.below(9, {1,9.3f,0}, {0,1,0}, .5f, 8));
    CHECK(b.below(9, {1,10,0}, {0,1,0}, 0, 7));
    CHECK(b.below(9, {1,10,0}, {0,1,0}, 0, 8.2f));
    CHECK_FALSE(b.below(9, {3,12,0}, {1,0,0}, 0, 7));
    CHECK_FALSE(b.below(9, {2,11,0}, {0,1,0}, .4f, 8));
    const vec3 plane{.6f,-.8f,0};
    const float upper = plant_upper_reach(b.wood,b.leaves,plane,1,1,1,1);
    CHECK(upper == Approx(-4.f));
    CHECK(3.9f + upper < 0.f);
    CHECK(4.1f + upper > 0.f);
    CHECK(3.9f + plant_plane_reach(b.wood,b.leaves,b.roots,plane,1,1,1,1) > 0.f);
}

TEST_CASE("visible plant colour, thinning and cross-fade occupy independent fields", "[veglod]") {
    using namespace veglod;
    CHECK(veg_draw_pack(1.f, 0.f, 0u, 0.f) == 1023u); // solid rock cluster
    // A loose rock far off ends by its size in the picture, step by step (cluster_cull.comp).
    CHECK(rock_far_hide(5.0f) == 0.f);
    CHECK(rock_far_hide(400.f) == 0.f);
    CHECK(rock_far_hide(3.0f) == 32.f);
    CHECK(rock_far_hide(.1f) == 32.f);
    for (float px = 5.f; px > 3.f; px -= .01f) CHECK(rock_far_hide(px - .01f) - rock_far_hide(px) <= 1.f);
    CHECK(veg_draw_pack(1.f, 1.f, 31u, 1.f) == 0xffffffffu);
    for (unsigned i = 0; i <= 1023; ++i) {
        const float detail = i / 1023.f;
        const float blend = 1.f - detail;
        const unsigned hide = i % 32;
        const float stand = ((i * 43) % 256) / 255.f;
        const unsigned word = veg_draw_pack(detail, blend, hide, stand);
        REQUIRE(veg_draw_detail(word) == detail);
        REQUIRE(veg_draw_blend(word) == Approx(blend).margin(.5f / 511.f));
        REQUIRE(veg_draw_hide(word) == float(hide));
        REQUIRE(veg_draw_stand(word) == stand);
    }
}

TEST_CASE("forest shade needs a nearby stand above the camera and follows leaf loss", "[veglod]") {
    forest::Shelter lone, distant, grove, bare, above, edge;
    lone.add({0.f,-2.f,0.f},16.f);
    for (int i=0; i<20; ++i) {
        const glm::vec3 p(float(i%5-2)*2.f,-2.f,float(i/5-2)*2.f);
        grove.add(p,16.f);
        bare.add(p,16.f,.2f);
        above.add(p-glm::vec3(0,20,0),16.f);
        distant.add(p+glm::vec3(17,0,0),16.f);
        edge.add(p+glm::vec3(13,0,0),16.f);
    }
    CHECK(lone.shade() == 0.f);
    CHECK(above.shade() == 0.f);
    CHECK(distant.shade() == 0.f);
    CHECK(grove.shade() == 1.f);
    CHECK(edge.shade() > 0.f);
    CHECK(edge.shade() < grove.shade());
    CHECK(std::abs(bare.shade() - .2f) < .001f);
    CHECK(bare.pack(-1.f) == grove.pack(-1.f));
}

TEST_CASE("forest detail follows nearby cover and leaves openings, close trees and overhead views alone", "[veglod]") {
    forest::Shelter s;
    for (int i=0; i<12; ++i) {
        s.add({12.f,-1.7f,float(i)-5.5f},16.f);
        s.add({22.f,-1.7f,float(i)-5.5f},16.f);
    }
    REQUIRE(s.local >= 10.f);
    const auto cover = s.pack(-1.2f);
    const auto shelter = [&](glm::vec3 d) { return forest::forest_shelter(cover,d,glm::length(d),8.f); };
    const auto scale = [&](glm::vec3 d) { return forest::forest_lod_scale(shelter(d),glm::length(d)-8.f); };
    const auto mesh = [&](glm::vec3 d) { return forest::forest_mesh_detail(1.f,shelter(d),glm::length(d)-8.f,90.f); };
    CHECK(mesh({40.f,0,0}) == 1.f);
    CHECK(mesh({-180.f,0,0}) == 1.f);
    CHECK(mesh({180.f,90.f,0}) == 1.f);
    CHECK(mesh({180.f,0,0}) == Approx(.58f));
    CHECK(forest::forest_mesh_detail(.03f,1.f,150.f,25.f) == .03f);
    CHECK(forest::forest_mesh_detail(.5f,0.f,48.f,25.f) == .5f);
    CHECK(forest::forest_mesh_detail(.5f,0.f,150.f,25.f) == Approx(.34f));
    CHECK(forest::forest_mesh_detail(.5f,1.f,150.f,25.f) == Approx(.29f));
    CHECK(forest::forest_mesh_detail(.5f,0.f,150.f,85.f) == .5f);
    CHECK(scale({180.f,0,0}) == Approx(.61f));
    CHECK(scale({-180.f,0,0}) == 1.f);
    CHECK(scale({0,0,180.f}) == 1.f);
    CHECK(scale({64.f,0,0}) == 1.f);
    CHECK(scale({180.f,90.f,0}) == 1.f);
    CHECK(scale({180.f,0,-.01f}) == Approx(scale({180.f,0,.01f})).margin(.001));
    CHECK(s.pack(2.5f) == glm::uvec4(0));
    float last = 1.f, last_mesh = 1.f;
    for (int d=1; d<240; ++d) {
        const float m = mesh({float(d),0,0});
        REQUIRE(m <= last_mesh+.00001f);
        REQUIRE(last_mesh-m < .011f);
        last_mesh=m;
        const float k = scale({float(d),0,0});
        REQUIRE(k <= last+.00001f);
        REQUIRE(last-k < .008f);
        last=k;
    }
    forest::Shelter open;
    for (int i=0; i<40; ++i) {
        open.add({12,-22,2},14);    // camera above the crowns
        open.add({14,1,1},2);       // bushes
        open.add({35,-1,0},18);     // a distant row across a clearing
    }
    CHECK(open.pack(1.f) == glm::uvec4(0));
}

TEST_CASE("forest cover follows edits, streamed slots and partial groups", "[veglod][renderer]") {
    veggroups::Cache groups;
    bool removed = false;
    auto add = [&](veggroups::Box& b, uint32_t i) {
        if (i == 31 || (i == 64 && !removed) || i == 127 || i == 128 || i == 260) {
            groups.mark_tree(i);
            b.add(glm::vec4(i==260 ? 300.f : 4.f,0,8,1),12,7,1);
        }
    };
    int probes = 0;
    auto found = [&](float x=0.f) {
        return forest::nearby(groups,glm::vec3(x,0,0),[&](uint32_t i) {
            ++probes;
            return glm::vec3(i==260 ? 300.f : 4.f,0,8);
        });
    };
    groups.refresh(261,add);
    CHECK(found() == std::vector<uint32_t>{31,64,127,128});
    const int first = probes;
    CHECK(found(23) == std::vector<uint32_t>{31,64,127,128});
    CHECK(probes == first);
    CHECK(found(295) == std::vector<uint32_t>{260});
    CHECK(found() == std::vector<uint32_t>{31,64,127,128});
    removed = true;
    groups.touch(64);
    groups.refresh(261,add);
    CHECK(found() == std::vector<uint32_t>{31,127,128});
    groups.refresh(127,add);
    CHECK(found() == std::vector<uint32_t>{31});
    groups.reset();
    CHECK(found().empty());
}

namespace atlas_test {
using glm::vec2;
#include "../shaders/tree_atlas.glsl"
}

TEST_CASE("veglod: dropping atlas mips keeps the same view and canopy block", "[veglod]") {
    using namespace atlas_test;
    REQUIRE(kImpTile * kImpN == canopy::block);
    for (int rows : {1, 5, 7}) {
        const glm::vec2 full(6 * canopy::block, rows * canopy::block);
        for (int col = 0; col <= 2; ++col) {
            const auto resident = full / float(1 << col);
            const auto logical = tree_atlas_size(resident);
            CHECK(logical == full);
            CHECK(tree_first_mip(resident.x) == col);
            for (int aux = 0; aux <= 2; ++aux) {
                CAPTURE(rows, col, aux);
                const auto normal = full / float(1 << aux);
                REQUIRE(tree_first_mip(normal.x) == aux);
                for (int i = 0; i < 2; ++i) {
                    // Centre of the final card view and both canopy gutters.
                    for (int edge : {48, canopy::border, canopy::block - canopy::border}) {
                        const float uv = 1.f - float(edge) / logical[i];
                        CHECK(uv * normal[i] == Approx((full[i] - edge) / float(1 << aux)));
                        CHECK(uv * resident[i] == Approx((full[i] - edge) / float(1 << col)));
                    }
                }
            }
        }
    }
}

TEST_CASE("veglod: Shoreside has substantial stands and green breaks along the full approach", "[veglod]") {
    using namespace vibe::shoreside_meadow;
    const glm::vec2 start(1646.46f, 1742.22f);
    CHECK(coast_meadow(start) > 0.9f);
    CHECK(coast_meadow({1500,830}) == 0.0f);
    CHECK(coast_meadow({1916,2715}) == 0.0f);
    for (int section = 0; section < 5; ++section) {
        int dense = 0, green = 0, samples = 0;
        for (int y = section*180; y < (section+1)*180; y += 3)
            for (int x = -150; x <= 150; x += 3) {
                const glm::vec2 at = start + glm::vec2(0.968246f*x + 0.25f*y, 0.968246f*y - 0.25f*x);
                const float w = coast_meadow(at);
                dense += w > 0.8f;
                green += w < 0.1f;
                ++samples;
                if (w > 0) CHECK(coast_near(coast_local(at + glm::vec2(220,0)), 230.0f));
            }
        CAPTURE(section, dense, green, samples);
        CHECK(dense > samples/6);
        CHECK(green > samples/10);
    }
}

TEST_CASE("veglod: the size on the screen follows resolution and field of view", "[veglod]") {
    // 80 degrees at 1440 rows: 858 pixels a radian; a 6 m crown 100 m off is 51 px of radius.
    const float ppr = veglod::pixels_per_radian(1440.0f);
    CHECK(ppr == Approx(858.1f).margin(0.5f));
    // Twice the rows, twice the pixels; a narrower view, more pixels; twice as far, half.
    CHECK(veglod::pixels_per_radian(2880.0f) == Approx(2.0f * ppr));
    CHECK(veglod::pixels_per_radian(1440.0f, 0.7f) > ppr * 1.9f);
    const float a = veglod::screen_px(6.0f, 100.0f, ppr, 0.0f), b = veglod::screen_px(6.0f, 200.0f, ppr, 0.0f);
    CHECK(a == Approx(2.0f * b));
    // A tree's own number moves its borders by at most +- 13 %.
    for (float ph = 0.0f; ph < 6.3f; ph += 0.1f) {
        const float k = veglod::inst_dither(ph);
        CHECK(k >= 0.88f);
        CHECK(k <= 1.13f);
    }
}

TEST_CASE("veglod: detail falls smoothly with size and never under its floor", "[veglod]") {
    float last = 2.0f;
    for (float px = 200.0f; px > 0.5f; px *= 0.9f) {
        const float d = veglod::tree_detail(px, false, 0.0f, 20000.0f);
        CHECK(d <= last);
        CHECK(d >= 0.03f);
        CHECK(d <= 1.0f);
        last = d;
    }
    CHECK(veglod::tree_detail(60.0f, false, 0.0f, 1.0f) == Approx(1.0f));
    CHECK(veglod::tree_detail(30.0f, false, 0.0f, 1.0f) == Approx(0.428f).margin(0.005f));     // more crown detail under the same budget
    CHECK(veglod::tree_detail(25.0f, true, 0.0f, 1.0f) == Approx(1.0f));                         // a bush is whole from 25 px
    // The triangle budget: a 20 000-triangle tree at 30 px may show 1 triangle a pixel of its disc.
    CHECK(veglod::tree_detail(30.0f, false, 1.0f, 20000.0f) == Approx(3.14159f * 900.0f / 20000.0f).margin(1e-3f));
}

TEST_CASE("veglod: a shrub only omits stems after their width has faded to zero", "[veglod]") {
    using veglod::shrub_stem_level;
    CHECK(shrub_stem_level(8, 1.f, 1.f, 1080.f, 0.f) == 6);
    CHECK(shrub_stem_level(8, 75.f, 1.f, 1080.f, 0.f) == 7);
    CHECK(shrub_stem_level(8, 150.f, 1.f, 1080.f, 0.f) == 8);
    CHECK(shrub_stem_level(8, 150.f, 1.f, 0.f, 0.f) == 6);
    for (unsigned h : {359u, 540u, 799u, 1080u, 2160u, 4320u}) {
        for (float winter : {0.f, .5f, 1.f}) for (float scale : {.1f, 1.f, 2.7f, 10.f}) {
            for (unsigned target = 0; target < 9; ++target) {
                unsigned prev = std::min(target, 6u);
                for (float d = .1f; d < 3800.f; d *= 1.075f) {
                    unsigned lod = shrub_stem_level(target, d, scale, float(2 * ((h + 1) / 2)), winter);
                    REQUIRE(lod >= prev);
                    REQUIRE(lod <= target);
                    const float radius = veglod::shrub_stem_radius(lod);
                    REQUIRE(2.f * radius * scale / (2.f * d / float(h)) < 0.24f - 0.18f * winter);      // (veg.vert's own line)
                    prev = lod;
                }
            }
        }
    }
}

TEST_CASE("veglod: tree branch culling preserves every visible tube and the parent mesh", "[veglod]") {
    using veglod::tree_stem_level;
    using veglod::tree_stem_radius;
    for (bool pine : {false, true}) {
        for (unsigned target = 0; target < veglod::kDrawBuckets; ++target) {
            const float r = tree_stem_radius(target, pine);
            const auto parent = target < 3 ? target : unsigned(2 * veglod::bucket_mesh(target));
            CHECK(tree_stem_level(target, pine, 200.f, 1.f, 0.f, 0.f) == parent);
            CHECK((r > 0.f) == (parent != target));
            for (unsigned h : {359u, 540u, 1080u, 2161u, 4320u}) {
                for (float winter : {0.f, .5f, 1.f}) for (float scale : {.15f, 1.f, 3.5f}) {
                    unsigned prev = parent;
                    const float bound = float(2 * ((h + 1) / 2));
                    for (float d = .25f; d < (winter > 0.f ? 36000.f : 8500.f); d *= 1.19f) {      // (a bare limb stays in the list far longer)
                        unsigned lod = tree_stem_level(target, pine, d, scale, bound, winter);
                        REQUIRE((lod >= prev && lod <= target));
                        REQUIRE(veglod::bucket_mesh(lod) == veglod::bucket_mesh(target));
                        const float diameter = 2.f * tree_stem_radius(lod, pine) * scale / (2.f * d / float(h));
                        REQUIRE(diameter < (pine ? .12f : .24f - .18f * winter));
                        prev = lod;
                    }
                    CHECK(prev == target);
                }
            }
        }
    }
}

TEST_CASE("veglod: the levels are ordered and cover every detail", "[veglod]") {
    CHECK(veglod::detail_bucket(1.0f) == 0);
    CHECK(veglod::detail_bucket(0.51f) == 0);
    CHECK(veglod::detail_bucket(0.5f) == 1);
    CHECK(veglod::detail_bucket(0.23f) == 1);
    CHECK(veglod::detail_bucket(0.1f) == 2);
    CHECK(veglod::detail_bucket(0.03f) == 3);
    int last = 0;
    for (float d = 1.0f; d > 0.02f; d -= 0.001f) {
        const int b = veglod::detail_bucket(d);
        CHECK(b >= last);
        CHECK(b - last <= 1);
        last = b;
    }
}

TEST_CASE("veglod: nine draw buckets - each holds the detail, the built meshes are the even ones", "[veglod]") {
    for (float d = 0.03f; d <= 1.0f; d += 0.001f) {
        const int b = veglod::draw_bucket(d);
        REQUIRE(b >= 0);
        REQUIRE(b < veglod::kDrawBuckets);
        CHECK(veglod::kDrawDetail[b] >= d);                              // every element the tree shows is in the bucket
        if (b + 1 < veglod::kDrawBuckets) CHECK(veglod::kDrawDetail[b + 1] < d);      // ... and the next one would be too small
        CHECK(veglod::bucket_mesh(b) == veglod::detail_bucket(d));                        // the ray-tracing shape is the built mesh of the pair
        if (d >= veglod::kDetailMin) CHECK(d / veglod::kDrawDetail[b] > 0.54f);      // (second round: also under the coarsest built mesh - it was 33 % there)
        if (d > 0.09f) CHECK(d / veglod::kDrawDetail[b] > 0.63f);        // at most 37 % of a submitted tree is left out (it was 56 %)
    }
    for (int l = 0; l < veglod::kMeshLevels; ++l) CHECK(veglod::kDrawDetail[veglod::bucket_of_level(l)] == (l == 0 ? 1.0f : veglod::kBucketDetail[l - 1]));
    // Which element a vertex belongs to: a branch tube (material 8) carries floor(priority x 1023)
    // + its radius, a leaf card (7, 9 ..) four times that + its corner; anything else is no element.
    CHECK(veglod::element_priority(511.0f + 0.25f, 8.0f) == Approx(511.0f / 1023.0f));
    CHECK(veglod::element_priority(4.0f * 700.0f + 3.0f, 7.0f) == Approx(700.0f / 1023.0f));
    CHECK(veglod::element_priority(4.0f * 100.0f + 1.0f, 11.0f) == Approx(100.0f / 1023.0f));
    CHECK(veglod::element_priority(0.4f, 0.0f) < 0.0f);
    CHECK(veglod::element_priority(0.4f, 4.0f) < 0.0f);
}

TEST_CASE("veglod: paired tree lists preserve all entries and geometry after replanting", "[veglod]") {
    struct Draw {
        uint32_t indexCount = 0, firstIndex = 0, firstInstance = 0;
    };
    constexpr uint32_t stride = veglod::kDrawStride;
    constexpr uint32_t base = 4 * stride;
    std::vector<Draw> draws(base);
    for (uint32_t a : {0u, 2u, 3u})
        draws[a * stride + veglod::kDrawBuckets] = {6, 100 + a, 0};
    const auto check = [&](bool split, const std::vector<uint32_t>& counts) {
        const size_t lower = base + (split ? counts.size() : 0);
        draws.resize(lower + counts.size());
        for (uint32_t a = 0; a < counts.size(); ++a)
            draws[lower + a] = {a == 2 ? 300u : 0u, 240 + a, 0};
        uint64_t saved=0, old_slots=0;
        const uint32_t slots = veglod::layout_draws(draws,counts,split,&saved);
        REQUIRE(draws.size()==lower+counts.size());
        uint32_t cursor=0;
        for (size_t a=0;a<counts.size();++a) {
            const uint32_t n=counts[a];
            auto check_pair=[&](const Draw& front,const Draw& back) {
                REQUIRE(front.firstInstance==cursor);
                for (uint32_t j=0;j<n;++j) {
                    REQUIRE(veglod::veg_physical_slot(front.firstInstance+j)==cursor+j);
                    REQUIRE(veglod::veg_physical_slot(back.firstInstance+j)==cursor+n-1-j);
                }
                cursor+=n;
            };
            for (unsigned l=0;l<8;l+=2) check_pair(draws[a*stride+l],draws[a*stride+l+1]);
            const auto& trunk=draws[lower+a];
            REQUIRE(trunk.firstIndex==240+a);
            REQUIRE(trunk.indexCount==(a==2?300u:0u));
            if (a==2) check_pair(draws[a*stride+8],trunk);
            else { REQUIRE(draws[a*stride+8].firstInstance==cursor); cursor+=n; }
            const auto& card=draws[a*stride+9];
            REQUIRE(card.firstInstance==cursor);
            if (split) {
                const auto& flat=draws[base+a];
                REQUIRE(flat.indexCount==(a==1?0u:6u));
                REQUIRE(flat.firstIndex==(a==1?0u:100u+a));
                if (a!=1) check_pair(card,flat);
            } else if (a!=1) cursor+=n;
            old_slots+=n*(9u+unsigned(a==2)+(a==1?0u:1u+unsigned(split)));
        }
        REQUIRE(slots==cursor);
        CHECK(slots+saved==old_slots);
    };
    check(false, {8, 7, 0, 3});
    check(true, {8, 7, 0, 3});
    check(true, {0, 6, 5, 1});
    check(false, {0, 6, 5, 1});
}

TEST_CASE("veglod: shrub fades reuse the far mesh allocation after replanting", "[veglod]") {
    using namespace vibe::veglod;
    using Draw=VkDrawIndexedIndirectCommand;
    struct Vertex { glm::vec2 uv; };
    struct Range { uint32_t first_vertex=0, first_index=0, index_count=12, card_start=6; };
    Range ranges[wood_levels]{};
    for (bool flat : {false,true}) {
        const size_t wood=lower_first(1,flat)+1;
        std::vector<Draw> draws(wood+wood_levels);
        std::vector<uint32_t> indices;
        for (unsigned i=0;i<kDrawBuckets;++i) draws[i].indexCount=12;
        vibe::forest_lod::wood_draws<Vertex>({},indices,ranges,draws.data(),draws.data()+wood,true,true);
        for (unsigned i=0;i<wood_levels;++i)
            REQUIRE(draws[wood+i].indexCount==(i%2 ? 6u : 0u));
        for (unsigned n : {17u,0u,129u,1u}) {
            const auto capacity=layout_draws(draws,{n},flat);
            REQUIRE(capacity==6*n);
            for (unsigned lod : {2u,4u,6u}) {
                REQUIRE(wood_transition(lod,2.f,0.f));
                const auto fine=plant_stem_level(lod-1,2.f,1.f,1.f,1080.f,0.f);
                REQUIRE(draws[wood+fine].indexCount==6);
                for (unsigned close=0;close<=n;++close) {
                    std::vector<bool> used(capacity);
                    auto emit=[&](size_t list,unsigned count) {
                        for (unsigned j=0;j<count;++j) {
                            const auto slot=veg_physical_slot(draws[list].firstInstance+j);
                            if (slot>=capacity || used[slot]) FAIL("shrub draw overwrote another instance");
                            used[slot]=true;
                        }
                    };
                    emit(lod,close);
                    emit(wood+fine,close);
                    emit(8,n-close);
                }
            }
        }
    }
}

TEST_CASE("veglod: simultaneous fades fill both ends without aliasing or overflowing", "[veglod]") {
    using namespace vibe::veglod;
    constexpr unsigned n=129;
    for (bool flat : {false,true}) {
        const size_t lower=lower_first(1,flat),wood=lower+1;
        std::vector<VkDrawIndexedIndirectCommand> draws(wood+wood_levels);
        for (auto& draw:draws) draw.indexCount=3;
        uint64_t saved=0;
        const auto capacity=layout_draws(draws,{n},flat,&saved);
        REQUIRE(capacity==9*n);
        CHECK(capacity+saved==draws.size()*n);
        for (unsigned split=0;split<=n;++split) {
            std::vector<bool> used(capacity);
            auto reserve=[&](size_t list,unsigned count) {
                for (unsigned j=0;j<count;++j) {
                    const auto slot=veg_physical_slot(draws[list].firstInstance+j);
                    if (slot>=capacity || used[slot]) FAIL("paired lists overlap");
                    used[slot]=true;
                }
            };
            for (unsigned i=0;i<8;i+=2) { reserve(i,split); reserve(i+1,n-split); }
            reserve(8,split); reserve(lower,n-split);
            reserve(9,flat?split:n);
            if (flat) reserve(10,n-split);
            for (unsigned i=0;i<wood_levels;i+=2) { reserve(wood+i,split); reserve(wood+i+1,n-split); }
            REQUIRE(std::count(used.begin(),used.end(),true)==capacity);
        }
        draws[wood].indexCount=0;
        CHECK(layout_draws(draws,{n},flat)==capacity);
        CHECK(draws[wood+1].firstInstance==6*n);
        CHECK_THROWS_AS(layout_draws(draws,{veg_slot_limit},flat),std::length_error);
    }
    CHECK(veg_physical_slot(veg_reverse_base(veg_slot_limit))==veg_slot_limit-1);
    CHECK(veg_physical_slot(veg_reverse_base(1))==0);
}

TEST_CASE("veglod: free baked plant sources while retaining placement data and rock meshes", "[veglod]") {
    std::vector<vibe::VegArchetype> models(4);
    uint64_t expected=0;
    for (int species=0;species<4;++species) {
        auto& m=models[species];
        m.species=species;
        m.height=13.f;
        for (auto& mesh:m.lods) {
            mesh.verts.reserve(97);
            mesh.verts.resize(3);
            mesh.idx={0,1,2};
            mesh.card_cell=5;
            if (species<3) expected+=mesh.verts.capacity()*sizeof(vibe::game::LevelVertex)+mesh.idx.capacity()*4;
        }
    }
    CHECK(vibe::veglod::release_plant_meshes(models)==expected);
    CHECK(vibe::veglod::release_plant_meshes(models)==0);
    for (const auto& m:models) {
        CHECK(m.height==13.f);
        for (const auto& mesh:m.lods) {
            CHECK(mesh.card_cell==5);
            if (m.species==3) {
                CHECK(mesh.verts.size()==3);
                CHECK(mesh.idx==std::vector<uint32_t>{0,1,2});
            } else {
                CHECK(mesh.verts.capacity()==0);
                CHECK(mesh.idx.capacity()==0);
            }
        }
    }
}

TEST_CASE("veglod: a level with a memory does not flip at a border", "[veglod]") {
    // Hovering 5 % either side of the 0.5 border: without a memory the level flips every step,
    // with it it stays where it was.
    int flips_plain = 0, flips_hyst = 0, lvl = veglod::detail_bucket(0.52f), plain = lvl;
    for (int i = 0; i < 100; ++i) {
        const float d = 0.5f * (i % 2 ? 1.05f : 0.95f);
        const int p = veglod::detail_bucket(d);
        if (p != plain) { ++flips_plain; plain = p; }
        const int h = veglod::detail_bucket_hyst(d, lvl);
        if (h != lvl) { ++flips_hyst; lvl = h; }
    }
    CHECK(flips_plain >= 99);
    CHECK(flips_hyst == 0);
    // Well past the border it does change - in both directions, and by more than one level at once.
    CHECK(veglod::detail_bucket_hyst(0.40f, 0) == 1);
    CHECK(veglod::detail_bucket_hyst(0.46f, 0) == 0);        // within 15 %: stays
    CHECK(veglod::detail_bucket_hyst(0.60f, 1) == 0);
    CHECK(veglod::detail_bucket_hyst(0.55f, 1) == 1);        // within 15 %: stays
    CHECK(veglod::detail_bucket_hyst(0.04f, 0) == 3);
    CHECK(veglod::detail_bucket_hyst(0.9f, 3) == 0);
    CHECK(veglod::detail_bucket_hyst(0.3f, -1) == 1);        // no memory: the plain level
    // A steady approach changes level exactly three times, a steady retreat too, and the
    // border going out lies beyond the border coming in.
    int changes = 0; lvl = 3; float in_at = 0.0f, out_at = 0.0f;
    for (float d = 0.03f; d < 1.0f; d *= 1.01f) { const int n = veglod::detail_bucket_hyst(d, lvl); if (n != lvl) { ++changes; if (n == 0) in_at = d; lvl = n; } }
    CHECK(changes == 3);
    changes = 0;
    for (float d = 1.0f; d > 0.03f; d /= 1.01f) { const int n = veglod::detail_bucket_hyst(d, lvl); if (n != lvl) { ++changes; if (lvl == 0) out_at = d; lvl = n; } }
    CHECK(changes == 3);
    CHECK(in_at > 0.5f);
    CHECK(out_at < 0.5f);
}

TEST_CASE("veglod: mesh and card share the pixels over a band", "[veglod]") {
    const float imp = 24.0f;
    // Above the hand-over size: the mesh alone. Under the band: the card alone.
    auto b = veglod::card_blend(30.0f, imp, true);
    CHECK(b.mesh); CHECK_FALSE(b.card);
    b = veglod::card_blend(imp * veglod::kCardBandLo * 0.99f, imp, true);
    CHECK(b.card); CHECK_FALSE(b.mesh);
    // In the band both; the mesh's share falls from 1 to 0 without a step.
    float last = 1.0f;
    for (float px = imp - 0.01f; px > imp * veglod::kCardBandLo; px -= 0.05f) {
        b = veglod::card_blend(px, imp, true);
        CHECK(b.card);
        CHECK(b.f <= last + 1e-6f);
        CHECK(last - b.f < 0.01f);
        last = b.f;
    }
    CHECK(last < 0.01f);
    // The band is wide enough to be a fade, not a switch: at least 40 % of the size.
    CHECK(veglod::kCardBandLo <= 0.6f);
    // No card: always the mesh.
    b = veglod::card_blend(2.0f, imp, false);
    CHECK(b.mesh); CHECK_FALSE(b.card);
}

TEST_CASE("veglod: a streamed garden can change without reallocating its trees", "[veglod]") {
    struct Entry { int pos_scale, rot_arch_phase; };
    const std::vector<Entry> before{{1,4},{2,3},{3,2}};
    auto next = before;
    next.push_back({4,1});
    CHECK(veglod::retained_prefix(3,before,next) == 3);
    CHECK(veglod::retained_prefix(1,before,next) == 1);
    CHECK(veglod::retained_prefix(4,next,before) == 3);
    next[2].rot_arch_phase = 8;
    CHECK(veglod::retained_prefix(3,before,next) == 2);
    next[0].pos_scale = 7;
    CHECK(veglod::retained_prefix(3,before,next) == 0);
}

TEST_CASE("veglod: forest groups wrap through the mip gutter without overwriting tree views", "[veglod]") {
    CHECK(canopy::rows(33,6) == 6);
    CHECK(canopy::rows(35,6) == 6);
    CHECK(canopy::rows(36,6) == 7);
    constexpr int n = canopy::block;
    constexpr int w = n*2;
    std::vector<unsigned char> colour(size_t(w)*n*4), aux(colour.size());
    for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
        const size_t p = 4*(z*w+x);
        colour[p] = 77;
        colour[p+3] = 200;
        aux[p+2] = 210;
    }
    const auto source = colour;
    canopy::bake(w,n,colour,aux,{{0,15.f,true}});
    int filled = 0;
    for (int z=0;z<n;++z) {
        const auto first = colour.begin()+4*z*w;
        REQUIRE(std::equal(first,first+4*n,source.begin()+4*z*w));
        for (int x=0;x<n;++x) {
            const size_t p = 4*(z*w+n+x);
            if (colour[p+3]) ++filled;
            const int a = canopy::border + canopy::wrap(x-canopy::border);
            const int b = canopy::border + canopy::wrap(z-canopy::border);
            if (a == x && b == z) continue;
            const size_t q = 4*(b*w+n+a);
            REQUIRE(std::equal(colour.begin()+p,colour.begin()+p+4,colour.begin()+q));
            REQUIRE(std::equal(aux.begin()+p,aux.begin()+p+4,aux.begin()+q));
        }
    }
    CHECK(filled > n*n/2);
}

TEST_CASE("veglod: distant canopy filters partial leaves in linear light and preserves card colours", "[veglod]") {
    constexpr int n = canopy::block;
    std::vector<unsigned char> colour(size_t(2*n)*n*4), aux(colour.size());
    const size_t stand = 4*n;
    for (size_t p : {size_t(0), stand, stand+4}) {
        colour[p] = 255; colour[p+1] = 128; colour[p+3] = 64;
        aux[p] = 255; aux[p+1] = 128; aux[p+2] = 200; aux[p+3] = 255;
    }
    aux[stand+7] = 0;
    canopy::prepare_for_filtering(2*n,n,colour,aux);
    CHECK(colour[0] == 255);
    CHECK(aux[2] == 200);
    CHECK(colour[stand] == 137);
    CHECK(colour[stand+1] == 66);
    CHECK(colour[stand+3] == 64);
    CHECK(aux[stand] == 64);
    CHECK(aux[stand+1] == 32);
    CHECK(aux[stand+2] == 50);
    CHECK(aux[stand+3] == 50);
    CHECK(aux[stand+6] == 50);
    CHECK(aux[stand+7] == 0);
}

TEST_CASE("veglod: a budget-thinned mesh gains coverage before losing the baked crown", "[veglod]") {
    for (float full : {5000.f, 30000.f, 120000.f}) {
        for (float bias : {.45f, .8f, 1.f, 1.5f}) {
            float prev = 0.f;
            for (int i=0; i<=800; ++i) {
                const float px = i * .1f * bias;
                const float imp = 36.f * bias;
                const float detail = veglod::tree_detail(px, false, 1.f, full);
                const auto pair = veglod::card_blend(px,imp,true,true,detail);
                const float fine = pair.card ? pair.f : 1.f;
                REQUIRE(fine >= prev);
                REQUIRE(fine - prev < .025f);
                REQUIRE((pair.mesh || pair.card));
                if (px < imp * veglod::kCardBandLo) REQUIRE_FALSE(pair.mesh);
                if (detail <= .035f && px <= imp) REQUIRE(fine < .45f);
                prev = fine;
            }
            CHECK(prev == 1.f);
        }
    }
}

TEST_CASE("veglod: both sides of the mesh transition keep a continuous silhouette", "[veglod]") {
    float last_fine = 0, last_card = 1;
    for (int i = 0; i < 1000; ++i) {
        const auto pair = veglod::card_blend(24.0f * (0.6f + 0.0004f * i), 24.0f, true);
        const float fine = veglod::veg_share(1.0f, pair.f), card = veglod::veg_share(0.0f, pair.f);
        // A zero mesh blend must suppress the draw. Otherwise the fragment
        // shader treats zero as a solid tree. Check coverage after rounding.
        const auto stored = [](float f) {
            return veglod::veg_draw_blend(veglod::veg_draw_pack(.25f, f, 31u, 1.f));
        };
        CHECK(stored(pair.f) >= 0.f);
        if (stored(pair.f) == 0.f) CHECK(card == 1.f);
        CHECK(fine >= last_fine);
        CHECK(card <= last_card);
        CHECK(fine + card >= 0.99999f);
        CHECK(fine + card <= 1.70001f);
        last_fine = fine;
        last_card = card;
    }
    CHECK(last_fine > 0.999f);
    CHECK(last_card < 0.001f);
}

TEST_CASE("veglod: visible crowns persist on the way to the configured range", "[veglod]") {
    CHECK(veglod::kFullTo * veglod::kReachBand > 580.0f);
    CHECK(veglod::tree_pixels(1080, -16.f / 9.f, .4f, false) == Approx(960.f));
    CHECK(veglod::tree_pixels(1080, -2.5f, 1.5f, false) == Approx(1350.f));
    CHECK(veglod::tree_pixels(1080, -2.5f, .4f, true) == Approx(.4f * veglod::pixels_per_radian(1080)));
    CHECK(veglod::tree_presence(0.5f, 1.6f, 3200.f, 3800.f) == 1.f);
    CHECK(veglod::tree_presence(0.9f, 0.6f, 3200.f, 3800.f) == 0.f);
    for (float limit : {900.f, 1800.f, 3800.f}) {
        for (float keep : {0.0f, 0.25f, 0.5f, 0.75f, 0.999f}) {
            float last = 1;
            for (float d = limit * .85f; d < limit; d += 1.f) {
                float p = veglod::tree_presence(keep, 2.f, d, limit);
                CHECK(p <= last);
                CHECK(last - p < .065f);
                last = p;
            }
            CHECK(veglod::tree_presence(keep, 2.f, limit, limit) == 0.f);
        }
    }
}

TEST_CASE("veglod: the crown projection has a fixed world grid and casts away from the sun", "[veglod]") {
    const glm::vec3 eye(105.f, 83.f, -70.f);
    for (const auto sun : {glm::vec3(0,1,0), glm::vec3(1,.08f,-.5f), glm::vec3(-1,1,1)}) {
        const auto a = treesun::project(sun, eye);
        const auto b = treesun::project(sun, eye + glm::vec3(36.f, -3.f, 17.f));
        const auto light = glm::normalize(sun);
        const glm::vec3 treetop(63.f, 20.f, 173.f);
        const glm::vec3 shadow = treetop - light * (treetop.y / light.y);
        for (auto axis : {a.right, a.up}) {
            CHECK(glm::length(glm::vec3(axis)) == Approx(1.f));
            CHECK(glm::dot(glm::vec3(axis), shadow - treetop) == Approx(0.f).margin(0.0001f));
        }
        CHECK(glm::dot(glm::vec3(a.sun), treetop - shadow) > 0);
        for (float step : {1.5f, 5.25f}) {
            for (float offset : {a.right.w - b.right.w, a.up.w - b.up.w}) {
                CHECK(offset / step == Approx(std::round(offset / step)).margin(1.e-4f));
            }
        }
    }
}

TEST_CASE("veglod: shadow cache tracks streaming, teleport, ray coverage and the sun", "[veglod]") {
    treesun::Key prev{};
    prev.count = 50000;
    prev.frame = 100;
    prev.range = 3800;
    prev.sun = glm::vec3(0.f,1.f,0.f);
    CHECK(treesun::refresh({}, prev));
    auto now = prev;
    now.frame = 10000;
    CHECK_FALSE(treesun::refresh(prev, now));
    now.revision++;
    CHECK(treesun::refresh(prev, now));
    now.frame = 101;
    CHECK_FALSE(treesun::refresh(prev, now));
    now.eye.x += 16.f;
    CHECK(treesun::refresh(prev, now));
    now = prev;
    now.chart++;
    CHECK(treesun::refresh(prev, now));
    now = prev;
    now.sun.x += .005f;
    CHECK(treesun::refresh(prev, now));
    now = prev;
    now.winter = .5f;
    CHECK(treesun::refresh(prev, now));
    now = prev;
    now.range = 900;
    CHECK(treesun::refresh(prev, now));
    CHECK(treesun::ray_coverage(940.f, {}, {}) == 820.f);
    CHECK(treesun::ray_coverage(240.f, {20,50,0}, {}) == 220.f);
    CHECK(treesun::ray_coverage(240.f, {0,0,500}, {}) == 0.f);
}

TEST_CASE("veglod: far object shadows take still parts that stand up and reach the band", "[veglod]") {
    const glm::vec3 eye(0.f, 50.f, 0.f);
    // the sun stands in the y-z plane, so an offset along x is the same distance in light space
    auto sun = [](float y) { return glm::vec3(0.f, y, std::sqrt(1.f - y * y)); };
    // a 20 m house 1 km off: in; a road slab there: out; beyond the square: out
    CHECK(treesun::far_caster({1000.f, 0.f, 0.f}, {1010.f, 20.f, 10.f}, eye, sun(0.5f), 0.f));
    CHECK_FALSE(treesun::far_caster({1000.f, 0.f, 0.f}, {1400.f, 0.4f, 10.f}, eye, sun(0.5f), 0.f));
    CHECK_FALSE(treesun::far_caster({5000.f, 0.f, 0.f}, {5010.f, 20.f, 10.f}, eye, sun(0.5f), 0.f));
    // toward the sun at a mid sun light space shortens the ground: 5 km off reads at 2.5 km, so it is in; 11 km is not
    CHECK(treesun::far_caster({0.f, 0.f, 5000.f}, {10.f, 20.f, 5010.f}, eye, sun(0.5f), 0.f));
    CHECK_FALSE(treesun::far_caster({0.f, 0.f, 11000.f}, {10.f, 20.f, 11010.f}, eye, sun(0.5f), 0.f));
    // near the eye: only when its shadow reaches the band at a low sun
    CHECK_FALSE(treesun::far_caster({200.f, 0.f, 0.f}, {210.f, 20.f, 10.f}, eye, sun(0.7f), 0.f));
    CHECK(treesun::far_caster({200.f, 0.f, 0.f}, {210.f, 150.f, 10.f}, eye, sun(0.2f), 0.f));
    // fine detail that is not drawn there; the sun down
    CHECK_FALSE(treesun::far_caster({1000.f, 0.f, 0.f}, {1010.f, 20.f, 10.f}, eye, sun(0.5f), 200.f));
    CHECK_FALSE(treesun::far_caster({1000.f, 0.f, 0.f}, {1010.f, 20.f, 10.f}, eye, sun(0.0f), 0.f));
    // the level: the coarsest under half a texel
    const float err[4] = {0.1f, 0.6f, 1.5f, 4.0f};
    CHECK(treesun::far_caster_lod(err, 4) == 2);
    CHECK(treesun::far_caster_lod(err, 0) == -1);
    const float fine[1] = {3.0f};
    CHECK(treesun::far_caster_lod(fine, 1) == -1);
    // A caster is known by where it stands and what it is: the same number wherever its record lies, whatever level it
    // is at (its box moves by centimetres), another one when it stands elsewhere or is something else.
    const glm::vec3 lo{ 960.75f, 49.75f, -3433.5f }, hi{ 976.0f, 62.25f, -3416.0f };
    const uint64_t id = treesun::caster_id(lo, hi, 7u);
    CHECK(treesun::caster_id(lo + glm::vec3(0.03f), hi - glm::vec3(0.03f), 7u) == id);
    CHECK(treesun::caster_id(lo, hi, 8u) != id);
    CHECK(treesun::caster_id(lo + glm::vec3(3.0f, 0.0f, 0.0f), hi + glm::vec3(3.0f, 0.0f, 0.0f), 7u) != id);
    // the third square follows the two, and the plane snap is a whole number of its texels
    CHECK(treesun::grid_bytes == (treesun::obj_offset + treesun::obj_size * treesun::obj_size) * 4u);
    CHECK(treesun::stamp_bytes==16u*1024*1024+512u*1024);
    CHECK(treesun::stamp_size==treesun::STAMP_SIZE);
    CHECK(treesun::stamp_tile(treesun::STAMP_SIZE/8-1,treesun::STAMP_SIZE/4-1)+1==int(treesun::stamp_words));
    CHECK(treesun::snap / treesun::obj_step == Approx(std::round(treesun::snap / treesun::obj_step)));
}

TEST_CASE("veglod: crown masks admit precisely the bilinear footprints intersecting each box", "[veglod]") {
    // All tile alignments, clipped map edges and every possible extent of
    // a radius <= 4. Compare the shared shader functions to a scalar filter.
    constexpr int n=treesun::STAMP_SIZE;
    int oldReads=0, newReads=0;
    for (int offset : {0, 16, n-8}) for (int x=offset;x<offset+8;++x) for (int y=offset;y<offset+8;++y)
    for (int w=1;w<=9;++w) for (int h=1;h<=9;++h) {
        int left=std::max(0,x-1), bottom=std::max(0,y-1);
        int right=std::min(n-1,x+w-1), top=std::min(n-1,y+h-1);
        int writes=0;
        for (int ty=bottom/4;ty<=top/4;++ty) for (int tx=left/8;tx<=right/8;++tx) {
            ++writes;
            auto bits=treesun::stamp_tile_mask(tx,ty,left,bottom,right,top);
            unsigned expected=0;
            for (int j=ty*4;j<ty*4+4;++j) for (int i=tx*8;i<tx*8+8;++i)
                if (i+1>=x && i<x+w && j+1>=y && j<y+h)
                    expected|=treesun::stamp_origin_bit(i,j);
            REQUIRE(bits==expected);
            newReads+=std::popcount(bits);
        }
        int blocks=(right/4-left/4+1)*(top/4-bottom/4+1);
        REQUIRE(writes<=blocks);
        oldReads+=16*blocks;
    }
    CHECK(newReads<oldReads);
}

TEST_CASE("veglod: presence fades over a band, never in a step", "[veglod]") {
    // The reach: whole to 86 % of it, gone at it, monotone in between.
    CHECK(veglod::presence_reach(1000.0f, 500.0f) == 1.0f);
    CHECK(veglod::presence_reach(1000.0f, 860.0f) == Approx(1.0f));
    CHECK(veglod::presence_reach(1000.0f, 1000.0f) == Approx(0.0f).margin(1e-6f));
    CHECK(veglod::presence_reach(1000.0f, 5000.0f) == 0.0f);
    CHECK(veglod::presence_reach(0.0f, 5000.0f) == 1.0f);        // no reach: no limit
    float last = 1.0f;
    for (float d = 800.0f; d < 1010.0f; d += 1.0f) {
        const float p = veglod::presence_reach(1000.0f, d);
        CHECK(p <= last + 1e-6f);
        CHECK(last - p < 0.02f);                                   // a metre is at most 2 % of the fade
        last = p;
    }
    // The far end: before its last fifth every plant is whole, at the end none is left, and each
    // plant's own fade is gradual.
    for (float keep = 0.0f; keep < 1.0f; keep += 0.05f) {
        CHECK(veglod::presence_far(keep, 0.79f * 3800.0f, 3800.0f) == 1.0f);
        CHECK(veglod::presence_far(keep, 3800.0f, 3800.0f) == 0.0f);
        float l2 = 1.0f;
        for (float d = 3000.0f; d < 3800.0f; d += 2.0f) {
            const float p = veglod::presence_far(keep, d, 3800.0f);
            CHECK(p <= l2 + 1e-6f);
            CHECK(l2 - p < 0.06f);
            l2 = p;
        }
    }
    // The last pixel: gone at 0.9 .. 1.6 px, whole 30 % above that.
    CHECK(veglod::presence_size(0.0f, 0.9f) == Approx(0.0f).margin(1e-6f));
    CHECK(veglod::presence_size(0.0f, 0.9f * 1.3f) == Approx(1.0f));
    CHECK(veglod::presence_size(1.0f, 1.6f) == Approx(0.0f).margin(1e-6f));
    CHECK(veglod::presence_size(1.0f, 3.0f) == 1.0f);
    // What the cull hands on: 32 steps; 32 = nothing drawn.
    CHECK(veglod::hide_steps(1.0f) == 0);
    CHECK(veglod::hide_steps(0.5f) == 16);
    CHECK(veglod::hide_steps(0.0f) == 32);
}

TEST_CASE("veglod: a streamed tree is out of sight whenever its cell's level would add or drop it", "[veglod]") {
    // A cell of 80 trees, of which 11 / 7 / 4 are under the three far rank limits.
    const uint32_t n = 80, nf[3] = { 11, 7, 4 };
    std::vector<float> reach(n);
    for (uint32_t i = 0; i < n; ++i) reach[i] = veglod::tree_reach(i, n, nf);
    // The first trees have no limit; after them the reach only falls with the rank.
    for (uint32_t i = 0; i < nf[2]; ++i) CHECK(reach[i] == 0.0f);
    for (uint32_t i = nf[2] + 1; i < n; ++i) CHECK(reach[i] < reach[i - 1]);
    CHECK(reach[n - 1] > veglod::kFullTo);                         // every tree stands to kFullTo
    // Walk the camera in from far away and out again. At every step: a tree that is NOT live
    // must have no presence - wherever in the cell it stands (up to kCellMargin from the middle,
    // nearer to the camera than the middle is).
    int level = veglod::kCellLevels;
    auto check = [&](float d_cell) {
        level = veglod::cell_level(d_cell, level);
        const uint32_t live = veglod::live_trees(level, n, nf);
        for (uint32_t i = live; i < n; ++i) {
            const float d_tree = d_cell - veglod::kCellMargin;      // the nearest it can be
            INFO("cell at " << d_cell << " m, level " << level << ", tree " << i << " reach " << reach[i]);
            CHECK(veglod::presence_reach(reach[i], d_tree) == 0.0f);
        }
    };
    for (float d = 4200.0f; d > 0.0f; d -= 3.0f) check(d);
    CHECK(level == 0);
    for (float d = 0.0f; d < 4200.0f; d += 3.0f) check(d);
    // From the air the same holds with the camera's height in place of the distance (both the
    // cell's level and the tree's presence take the larger of the two).
    // The bushes: live at level 0 only.
    for (float u = 0.0f; u <= 1.0f; u += 0.1f) {
        const float r = veglod::bush_reach(u);
        CHECK(r >= veglod::kBushLo);
        CHECK(veglod::presence_reach(r, veglod::kCellReach[0] - veglod::kCellMargin) == 0.0f);
    }
}

TEST_CASE("veglod: pool holes refill without moving or duplicating surviving trees", "[veglod]") {
    std::vector<uint32_t> slots;
    size_t next = 0;
    CHECK(veglod::fill_slots(slots, next, 4, [](size_t i) { return i == 1 ? UINT32_MAX : uint32_t(i); }));
    REQUIRE(slots == std::vector<uint32_t>{0, UINT32_MAX, 2, 3});
    REQUIRE(next == 1);
    CHECK_FALSE(veglod::fill_slots(slots, next, 4, [](size_t) { return UINT32_MAX; }));
    int allocated = 0;
    CHECK(veglod::fill_slots(slots, next, 5, [&](size_t i) { ++allocated; return uint32_t(10+i); }));
    CHECK(allocated == 2);
    CHECK(next == 5);
    CHECK(slots == std::vector<uint32_t>{0, 11, 2, 3, 14});
    CHECK_FALSE(veglod::fill_slots(slots, next, 5, [&](size_t) { ++allocated; return 0u; }));
    CHECK(allocated == 2);
}

TEST_CASE("veglod: the wood thins evenly - no ring where a share of the trees goes at once", "[veglod]") {
    // A big cell: the share of trees present at a distance follows wood_share within a few
    // per cent, and one metre never takes more than 0.6 % of the wood (it was 50 % at a border).
    const uint32_t n = 2000, nf[3] = { 280, 230, 190 };
    auto share = [&](float d) {
        double s = 0.0;
        for (uint32_t i = 0; i < n; ++i) s += veglod::presence_reach(veglod::tree_reach(i, n, nf), d);
        return float(s / double(n));
    };
    CHECK(share(veglod::kFullTo * veglod::kReachBand) == Approx(1.0f));      // (the first tree to go starts fading here)
    float last = 1.0f;
    for (float d = 400.0f; d < 3600.0f; d += 1.0f) {
        const float s = share(d);
        CHECK(s <= last + 1e-5f);
        CHECK(last - s < 0.006f);
        last = s;
    }
    for (float d : { 700.0f, 1000.0f, 1500.0f, 2000.0f, 2800.0f })
        CHECK(share(d) == Approx(veglod::wood_share(d * 1.07f)).margin(0.05f));      // (the fade band: a tree is half gone 7 % before its reach)
    CHECK(share(3500.0f) == Approx(0.095f).margin(0.002f));
}

TEST_CASE("veglod: the home tile's trees thin as the streamed woods do", "[veglod]") {
    // By a number of the tree's own: the share present follows wood_share, nothing goes at once.
    const int n = 4000;
    auto share = [&](float d) {
        double s = 0.0;
        for (int i = 0; i < n; ++i) s += veglod::presence_reach(veglod::home_reach((float(i) + 0.5f) / float(n)), d);
        return float(s / double(n));
    };
    CHECK(share(veglod::kFullTo * veglod::kReachBand) == Approx(1.0f));
    float last = 1.0f;
    for (float d = 400.0f; d < 3600.0f; d += 1.0f) {
        const float s = share(d);
        CHECK(s <= last + 1e-5f);
        CHECK(last - s < 0.006f);
        last = s;
    }
    for (float d : { 700.0f, 1000.0f, 1500.0f, 2000.0f, 2800.0f })
        CHECK(share(d) == Approx(veglod::wood_share(d * 1.07f)).margin(0.05f));
    CHECK(share(3500.0f) == Approx(0.095f).margin(0.002f));
    CHECK(veglod::home_reach(0.01f) == 0.0f);                       // the leading trees stand to the draw distance
    CHECK(veglod::home_reach(0.999f) == Approx(veglod::kFullTo).margin(2.0f));
}

TEST_CASE("veglod: the ground takes the field's colour as the meadow's clumps go", "[veglod]") {
    // 12 px at 720 lines and an 80 degree view: the limit as height over distance.
    const float lim = 12.0f / veglod::pixels_per_radian(720.0f);
    CHECK(veglod::meadow_gone(5.0f, lim) == 0.0f);                  // close by every clump stands
    CHECK(veglod::meadow_gone(100.0f, 0.0f) == 0.0f);               // no cut, nothing gone
    float last = 0.0f, first = -1.0f;
    for (float d = 1.0f; d < 230.0f; d += 0.25f) {
        const float g = veglod::meadow_gone(d, lim);
        CHECK(g >= 0.0f); CHECK(g <= 1.0f);
        CHECK(g - last < 0.03f);                                    // no step: no ring where the blend starts
        CHECK(g >= last - 0.03f);                                   // (the clumps left grow with distance: it may give a little back)
        if (g > 0.0f && first < 0.0f) first = d;
        last = g;
    }
    CHECK(first > 20.0f); CHECK(first < 80.0f);                     // the cut starts some 45 m out at this size
    CHECK(veglod::meadow_gone(220.0f, lim) > 0.8f);                 // far off the ground is the field
    // A finer picture pushes the cut out.
    CHECK(veglod::meadow_gone(60.0f, 12.0f / veglod::pixels_per_radian(2160.0f)) == 0.0f);
    // The limit rides in the field's frayed edge without changing it.
    for (float fray : { 0.0f, 12.5f, 30.0f })
        for (float l : { 0.0f, 0.004f, 0.028f, 0.1f }) {
            const float w = veglod::pack_field_w(fray, l);
            CHECK(std::floor(w * 2.0f) * 0.5f == fray);
            CHECK((w * 2.0f - std::floor(w * 2.0f)) * 0.5f == Approx(l).margin(1e-4f));
        }
}

TEST_CASE("veglod: the field's limit for the ground follows the settings' view only", "[veglod]") {
    // What the scene block carries (and the baked ground texture hashes): 12 px at 720 lines, 80 degrees.
    const float fov = 1.3962634f;
    CHECK(veglod::field_limit(12.0f, 720.0f, fov) == Approx(12.0f / veglod::pixels_per_radian(720.0f)).epsilon(1e-6));
    // The same call gives the same bits: nothing else goes in (the frame's projection used to).
    CHECK(veglod::field_limit(12.0f, 720.0f, fov) == veglod::field_limit(12.0f, 720.0f, fov));
    // A finer picture and a narrower setting push the cut out; no cut stays no cut; a window of no height is safe.
    CHECK(veglod::field_limit(12.0f, 1440.0f, fov) == Approx(0.5f * veglod::field_limit(12.0f, 720.0f, fov)).epsilon(1e-5));
    CHECK(veglod::field_limit(12.0f, 720.0f, 1.0f) < veglod::field_limit(12.0f, 720.0f, fov));
    CHECK(veglod::field_limit(0.0f, 720.0f, fov) == 0.0f);
    CHECK(std::isfinite(veglod::field_limit(12.0f, 0.0f, fov)));
    // It fits the fraction it rides in at every size and view the game offers.
    for (float h : { 360.0f, 720.0f, 1440.0f, 2160.0f })
        for (float f : { 0.6f, 1.0f, fov, 1.9f }) CHECK(veglod::field_limit(12.0f, h, f) < 0.24f);
}

TEST_CASE("veglod: grass changes one detail level at a time across two gradual bands", "[veglod][grassfar]") {
    using vibe::grass_lod::grass_mesh_level;
    int half1 = 0, half2 = 0, discontinuities = 0;
    for (int i = 0; i < 128; ++i) {
        const float u = (float(i) + 0.5f) / 128.0f;
        CHECK(grass_mesh_level(10.0f, u) == 0);
        CHECK(grass_mesh_level(29.0f, u) == 1);
        CHECK(grass_mesh_level(60.0f, u) == 2);
        half1 += grass_mesh_level(22.0f, u) == 1;
        half2 += grass_mesh_level(48.0f, u) == 2;
        int last = 0;
        for (float d = 10.0f; d <= 75.0f; d += 0.25f) {
            const int level = grass_mesh_level(d, u);
            if (level < last || level > last + 1) ++discontinuities;
            last = level;
        }
    }
    CHECK(discontinuities == 0);
    CHECK(half1 == 64);
    CHECK(half2 == 64);
}

TEST_CASE("veglod: the turf's blades go flat where their fold is under a pixel, further out on a finer screen", "[veglod][grassfar]") {
    using vibe::grass_lod::grass_mesh_level;
    using vibe::grass_lod::turf_mesh_level;
    int wrong = 0, jumps = 0, flat_near = 0, flat_sight = 0;
    for (int i = 0; i < 128; ++i) {
        const float u = (float(i) + 0.5f) / 128.0f;
        CHECK(turf_mesh_level(7.4f, u, 1280.0f) == 0);
        CHECK(turf_mesh_level(14.6f, u, 1280.0f) == 1);
        CHECK(turf_mesh_level(60.0f, u, 1280.0f) == 2);
        flat_near += turf_mesh_level(11.0f, u, 1280.0f) == 1;
        flat_sight += turf_mesh_level(11.0f, u, 2560.0f) == 1;
        for (const float px : { 400.0f, 1280.0f, 1920.0f, 2560.0f, 9000.0f }) {
            int last = 0;
            for (float d = 2.0f; d <= 75.0f; d += 0.25f) {
                const int level = turf_mesh_level(d, u, px);
                if (level < last || level > last + 1) ++jumps;
                // (never finer than the other kinds' rule, and past its first change the same)
                if (level < grass_mesh_level(d, u) || (d >= 29.0f && level != grass_mesh_level(d, u)) || (px >= 2560.0f && level != grass_mesh_level(d, u))) ++wrong;
                last = level;
            }
        }
    }
    CHECK(jumps == 0);
    CHECK(wrong == 0);
    CHECK(flat_near == 64);
    CHECK(flat_sight == 0);
}

TEST_CASE("veglod: enlarged distant turf keeps a low profile while short and nearby blades keep their height", "[veglod][grassfar]") {
    using vibe::grass_lod::turf_height_factor;
    CHECK(turf_height_factor(1.6f, 10.0f) == 1.0f);
    CHECK(turf_height_factor(0.35f, 100.0f) == 1.0f);
    CHECK(1.6f * turf_height_factor(1.6f, 60.0f) == Approx(0.8f));
    for (float d = 10.0f; d < 50.0f; d += 0.5f) {
        const float delta = turf_height_factor(1.6f, d) - turf_height_factor(1.6f, d + 0.5f);
        CHECK(delta >= 0.0f);
        CHECK(delta < 0.012f);
    }
}

TEST_CASE("veglod: the turf thins with distance as the meadow does", "[veglod]") {
    const veglod::GrassThin& T = veglod::kTurfThin;
    // Close by (to where the thinning starts, 9 m): every clump, each exactly as large as before.
    for (float d = 0.0f; d <= T.fade0 * T.range; d += 0.25f) {
        CHECK(veglod::thin_drawn(T, d) == 1.0f);
        CHECK(veglod::thin_size(T, d) == Approx(veglod::old_turf_size(d, T.range)).epsilon(1e-5));
    }
    // Beyond, the cover stays what it was where the thinning starts while the clumps that stand thin out
    // (no ring: the size of the kept ones has no step), down to the kept fifth.
    const float g0 = veglod::thin_size(T, T.fade0 * T.range);
    float last = g0;
    for (float d = T.fade0 * T.range; d < T.range; d += 0.25f) {
        if (veglod::thin_ramp(T, d) > 0.2f) CHECK(veglod::thin_cover(T, d) == Approx(g0 * g0).epsilon(1e-4));
        const float s = veglod::thin_size(T, d);
        CHECK(s - last < 0.02f); CHECK(s >= last - 1e-5f);
        last = s;
    }
    CHECK(veglod::thin_drawn(T, T.fade1 * T.range + 1.0f) == Approx(T.share));
    // The meadow's numbers are what they were (its old growth term was never applied in this branch).
    for (float d = 0.0f; d < veglod::kMeadowRange; d += 1.0f)
        CHECK(veglod::thin_size(veglod::kMeadowThin, d) == Approx(veglod::meadow_growth(d)).epsilon(1e-5));
    // Fewer clumps: far fewer past ~20 m at 720 lines (the old turf's grown clumps all passed the
    // size cut), still fewer at 1440, and the same within 9 m.
    for (float lines : { 720.0f, 1440.0f }) {
        const float ppm = veglod::pixels_per_radian(lines);
        const double old_n = veglod::turf_clumps(false, 0.0f, 75.0f, ppm, 9.0f), new_n = veglod::turf_clumps(true, 0.0f, 75.0f, ppm, 9.0f);
        CHECK(new_n < (lines < 1000.0f ? 0.8 : 0.7) * old_n);                                       // (720: 0.77, 1440: 0.64)
        CHECK(veglod::turf_clumps(true, 22.0f, 48.0f, ppm, 9.0f) < 0.55 * veglod::turf_clumps(false, 22.0f, 48.0f, ppm, 9.0f));      // (0.52, 0.37)
        CHECK(veglod::turf_clumps(true, 0.0f, 9.0f, ppm, 9.0f) == Approx(veglod::turf_clumps(false, 0.0f, 9.0f, ppm, 9.0f)).epsilon(1e-6));
        // The kept clumps are grown by the thinning and then by the size cut up to the limit's height. Where the cut
        // works (30 m on at 720 lines) they are at most 12 % taller than the old turf's: at the meadow's 12 px a third
        // taller there and stood out of the flower field as a green band. Nearer, or at 1440 lines before the cut works,
        // the kept fifth stands up to 1.8 x the old height at most (the meadow's rule: what stands keeps the cover).
        for (float d = 9.0f; d < 70.0f; d += 0.5f) {
            const float h = T.height * 0.85f;
            auto drawn_h = [&](float size) { const float hpx = h * size / d * ppm; return hpx >= 9.0f ? h * size : 9.0f * d / ppm; };
            const float now = drawn_h(veglod::thin_size(T, d)), was = drawn_h(std::max(veglod::old_turf_size(d, T.range), 1e-3f));
            CHECK(now <= 1.8f * was);
            if (lines < 1000.0f && d >= 30.0f) CHECK(now <= 1.12f * was);
        }
    }
}

TEST_CASE("veglod: the turf is left out under a flower field, blended at its edge", "[veglod]") {
    for (float d = 0.0f; d < veglod::kTurfFieldCut0; d += 0.25f)
        for (float fw = 0.0f; fw <= 1.0f; fw += 0.05f) CHECK(veglod::turf_field_keep(fw, d) == 1.0f);       // near by: as it was
    for (float d = 0.0f; d < 75.0f; d += 0.25f) {
        CHECK(veglod::turf_field_keep(0.0f, d) == 1.0f);                                               // outside a field: as it was
        float last = 1.0f;
        for (float fw = 0.0f; fw <= 1.0001f; fw += 0.01f) {
            const float k = veglod::turf_field_keep(fw, d);
            CHECK(k + fw >= 0.999f);                       // the meadow (by fw) and the turf left: never a bald band
            CHECK(last - k <= 0.0101f);                    // across the frayed edge: no step
            last = k;
        }
    }
    CHECK(veglod::turf_field_keep(1.0f, 20.0f) == 0.0f);                                               // inside, beyond 14 m: none
}

TEST_CASE("veglod: the grass placement has no rows", "[veglod]") {
    // The turf's cells (half side 25 m, 6750 points of 5 clumps each), four of them, away from the axes.
    const float cs = 25.0f;
    const uint32_t per_cell = 6750u * 5u, kind = 977u;
    const float mids[4][2] = { { 75.0f, 75.0f }, { 125.0f, 75.0f }, { 75.0f, 125.0f }, { 125.0f, 125.0f } };
    std::vector<float> kx, kz, ox, oz;      // the kept fifth now, and as the old pick chose it
    std::vector<float> all_x[4], all_z[4];
    for (int c = 0; c < 4; ++c) {
        const int cx = int(std::lround(mids[c][0] / cs)), cz = int(std::lround(mids[c][1] / cs));
        for (uint32_t n = 0; n < per_cell; ++n) {
            float x, z;
            veglod::cl_candidate(mids[c][0], mids[c][1], cs, n, kind, x, z);
            all_x[c].push_back(x); all_z[c].push_back(z);
            if (veglod::cl_keep_pick(cx, cz, n, kind) < 0.2f) { kx.push_back(x); kz.push_back(z); }
            if (veglod::cl_old_pick(x, z) < 0.2f) { ox.push_back(x); oz.push_back(z); }
        }
    }
    CHECK(double(kx.size()) / (4.0 * per_cell) == Approx(0.2).margin(0.005));
    // Rows show as a strong Fourier component of the kept clumps' positions: |mean exp(2 pi i k.p)|.
    auto power = [](const std::vector<float>& x, const std::vector<float>& z, float kxv, float kzv) {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < x.size(); ++i) { const double ph = 6.283185307 * (double(kxv) * x[i] + double(kzv) * z[i]); re += std::cos(ph); im += std::sin(ph); }
        return std::sqrt(re * re + im * im) / double(x.size());
    };
    CHECK(power(ox, oz, 0.7548776f, 0.5698403f) > 0.5);              // the old pick: one plane wave a metre long
    double worst = 0.0;
    for (float len : { 0.25f, 0.5f, 0.75f, 0.9463f, 1.0f, 1.5f, 2.0f })
        for (int a = 0; a < 180; a += 2) {
            const float r = float(a) * 3.14159265f / 180.0f;
            worst = std::max(worst, power(kx, kz, len * std::cos(r), len * std::sin(r)));
        }
    CHECK(worst < 0.03);                                             // now: no direction, no spacing stands out
    // Neighbouring cells no longer hold the same pattern shifted by a cell side.
    double same = 0.0;
    for (uint32_t n = 0; n < per_cell; n += 97u)
        same += std::hypot(all_x[1][n] - all_x[0][n] - 2.0f * cs, all_z[1][n] - all_z[0][n]) < 0.05f ? 1.0 : 0.0;
    CHECK(same / double(per_cell / 97u + 1u) < 0.01);
}

TEST_CASE("veglod: the reach rides in the archetype number without changing it", "[veglod]") {
    for (int arch = 0; arch < 96; ++arch)
        for (float r : { 0.0f, 150.0f, 559.0f, 809.0f, 1309.0f, 2509.0f, 3209.0f, 4096.0f }) {
            const float y = veglod::encode_reach(arch, r);
            CHECK(veglod::decode_arch(y) == arch);                  // what every reader does: uint(y + 0.5)
            CHECK(veglod::decode_reach(y) == Approx(r).margin(0.5f));
        }
    CHECK(veglod::decode_reach(17.0f) == 0.0f);                     // the home tile's plants: no reach
}

TEST_CASE("veglod: the far turf carries the turf on past 75 m by the quality's grass distance", "[veglod][grassfar]") {
    // The near turf is what it was at every setting; the far ring only where the grass distance reaches past it.
    for (float g : { 60.0f, 100.0f, 150.0f, 220.0f, 350.0f }) CHECK(veglod::near_turf_range(g) == std::clamp(g, 24.0f, 75.0f));
    CHECK(veglod::far_turf_range(60.0f) == 0.0f);                   // low: no far ring (cheap stays cheap)
    CHECK(veglod::far_turf_range(80.0f) == 0.0f);                   // (not worth a dispatch for 5 m)
    for (float setting : {100.0f, 150.0f, 220.0f, 350.0f}) {
        const float before = setting * 1.6f, now = veglod::far_turf_range(setting);
        CHECK(now == Approx(setting * 2.0f));
        // Dispatch scales with cell area. Draws exclude the inner disc and depend on projection.
        CHECK(now * now * veglod::far_turf_candidates() < before * before * veglod::kTurfThin.share);
        for (float rows : {720.0f, 1080.0f, 1440.0f, 2160.0f}) {
            const float ppm = veglod::pixels_per_radian(rows);
            for (float limit : {0.0f, 9.0f}) {
                const float start = veglod::far_turf_fade_in0(setting);
                CHECK(veglod::kFarTurfDensity * veglod::kept_turf_clumps(start, now, ppm, limit, true)
                      <= veglod::kept_turf_clumps(start, before, ppm, limit, true, 2.2f));
            }
        }
    }
    const float ratio = 2.2f / veglod::kFarTurfLimit;
    CHECK(veglod::kFarTurfDensity * ratio * ratio == Approx(1.0f).margin(0.01f));
    CHECK(veglod::far_turf_range(500.0f) == veglod::kFarTurfMax); // (the placement's own limit)
    CHECK(veglod::far_turf_range(350.0f, 0.0f) == 0.0f);            // VIBE_GRASS_FAR=0: as before
    CHECK(veglod::far_turf_range(60.0f, 200.0f) == 200.0f);         // VIBE_GRASS_FAR=<m> overrides the setting
    // It dissolves in exactly where the near turf dissolves out: the two add up to one at every distance of the band.
    for (float g : { 100.0f, 350.0f }) {
        const float R = veglod::near_turf_range(g), band = std::max(0.22f, veglod::kTurfThin.band) * R;
        const float a = veglod::far_turf_fade_in0(g), b = veglod::far_turf_fade_in1(g);
        CHECK(a == Approx(R - band)); CHECK(b == Approx(R));
        for (float d = a; d <= b; d += 0.1f) {
            const float near_out = 1.0f - vibe::grass_lod::grass_handoff(R - band, R, d);
            const float far_in = vibe::grass_lod::grass_handoff(a, b, d);
            CHECK(near_out + far_in == Approx(1.0f).margin(1e-5));
        }
    }
    // Before the pixel cut, fewer clumps maintain the near turf's footprint at the handoff.
    const veglod::GrassThin& T = veglod::kTurfThin;
    CHECK(veglod::far_turf_growth() == Approx(veglod::thin_size(T, T.range - 0.1f)).epsilon(1e-5));
    const float scale = veglod::far_turf_growth() * veglod::far_turf_scale(1.0f);
    CHECK(veglod::far_turf_scale(0.01f) == Approx(veglod::kFarTurfCutGrow));
    CHECK(veglod::far_turf_candidates() * scale * scale ==
          Approx(veglod::thin_cover(T, T.range - 0.1f)).epsilon(1e-4));
    // What it costs: past where the size cut starts the clumps drawn grow with the logarithm of the range. At 720 lines
    // (the cut from ~38 m) 75 .. 300 m draws about twice what 37.5 .. 75 m does today, 75 .. 150 m about as much; at
    // 1440 lines (the cut from ~76 m) 3.8 x and 1.9 x - the kept band is not thinned at all there today.
    for (float lines : { 720.0f, 1440.0f }) {
        const float ppm = veglod::pixels_per_radian(lines);
        const double today = veglod::kept_turf_clumps(37.5f, 75.0f, ppm, 9.0f);
        CHECK(veglod::kept_turf_clumps(75.0f, 300.0f, ppm, 9.0f) < (lines < 1000.0f ? 2.1 : 4.0) * today);
        CHECK(veglod::kept_turf_clumps(75.0f, 150.0f, ppm, 9.0f) < (lines < 1000.0f ? 1.05 : 2.0) * today);
        // The far ring's limit rising to 1.7 x by 190 m (as it was to 2026-12-11): about half the instances (the cover is the same).
        const double ring300_old = veglod::kept_turf_clumps(75.0f, 300.0f, ppm, 9.0f, true, 1.7f);
        CHECK(ring300_old < (lines < 1000.0f ? 1.2 : 2.2) * today);       // (720: 1.12 x, 1440: 2.1 x - against 2.0 x and 3.8 x with a flat limit)
        // TWICE AS FAR (2026-12-11): the ring to 560 m with its limit rising to 2.2 x draws no more than the ring to 300 m did
        // with 1.7 x (the model: 0.95 x at 720, 1112 and 1440 lines) - the same instances, spread twice as far.
        CHECK(veglod::kept_turf_clumps(75.0f, 560.0f, ppm, 9.0f, true, 2.2f) <= 1.0 * ring300_old);
    }
    // The limit starts at the near kind's (no step at the band) and rises without a step.
    CHECK(veglod::far_turf_limit(75.0f, 75.0f, 9.0f) == Approx(9.0f));
    CHECK(veglod::far_turf_limit(300.0f, 75.0f, 9.0f) == Approx(9.0f * veglod::kFarTurfLimit));
    for (float d = 75.0f; d < 300.0f; d += 0.5f) CHECK(veglod::far_turf_limit(d + 0.5f, 75.0f, 9.0f) - veglod::far_turf_limit(d, 75.0f, 9.0f) < 0.08f);
}

TEST_CASE("veglod: spatial dispatch keeps each grass point once across quality changes", "[veglod][grassfar]") {
    using namespace grass_lod;
    for (unsigned stride : {200u, 465u, 616u, 1432u, 1897u, 2500u}) {
        for (unsigned count : {32 * stride - 1, 32 * stride, 32 * stride + 1}) {
            std::vector<bool> seen(count);
            unsigned unique = 0;
            float travel = 0.f;
            glm::vec2 last(0.f);
            for (unsigned i = 0; i < count; ++i) {
                unsigned p = grass_parent(i, count);
                if (p < count && !seen[p]) { seen[p] = true; ++unique; }
                const auto point = glm::fract(glm::vec2(.7548776f, .5698403f) * float(p));
                if (i % 32 != 0) travel += glm::length(point - last);
                last = point;
            }
            CAPTURE(count);
            CHECK(unique == count);
            if (count >= 6400u) CHECK(travel / float(count) < 0.42f);
        }
    }
}

TEST_CASE("veglod: a rejected grass cell cannot contribute a visible child", "[veglod][grassfar]") {
    using namespace grass_lod;
    for (float range : {45.0f, 200.0f, 700.0f}) {
        float cs = range / 3.0f;
        int beyond = 0, behind = 0, retained = 0, lost = 0;
        for (int origin : {0, 1000, -1000}) {
            vec2 eye = vec2(origin + 0.99f, -origin - 0.15f) * cs;
            constexpr float y = 81.0f, radius = 2.5f;
            for (float pitch : {0.0f, 0.18f, -0.19f, 0.4f}) {
                glm::vec3 normal = glm::normalize(glm::vec3(-0.6f, pitch, 0.8f));
                vec4 side(normal, -dot(normal, glm::vec3(eye.x, y, eye.y)));
                vec4 rows[kCells];
                glm::vec3 camera(eye.x, y, eye.y);
                const auto sent = visible_cells(rows, camera, side, vec4(0.f), cs, range, radius, true, 977u);
                unsigned row = 0;
                for (int i = 0; i < 16; ++i) {
                    vec2 mid = vec2(origin + 2 * (i % 4) - 3, -origin + 2 * (i / 4) - 3) * cs;
                    float pad = grass_child_pad(mid);
                    bool far_cell = grass_cell_beyond_range(mid - eye, cs, pad, range);
                    bool hidden = grass_column_outside(side, mid, y, radius + pad, cs);
                    beyond += far_cell;
                    behind += hidden && !far_cell;
                    if (!far_cell && !hidden) {
                        REQUIRE(row < sent);
                        int x = origin + 2 * (i % 4) - 3, z = -origin + 2 * (i / 4) - 3;
                        const vec4 expected(mid, veglod::cl_hash01(x, z, 0x7F4A7C15u, 977u),
                                                 veglod::cl_hash01(x, z, 0x9E3779B9u, 977u));
                        CHECK(rows[row] == expected);
                        ++row;
                    }
                    // Compare with the individual range and column tests, including
                    // all five children and the extreme corners of the padded cell.
                    for (int n = -4; n < 500; ++n) {
                        vec2 p;
                        if (n < 0) p = mid + vec2(n & 1 ? 1 : -1, n & 2 ? 1 : -1) * (cs + 1.5f);
                        else veglod::cl_candidate(mid.x, mid.y, cs, n, 977u, p.x, p.y);
                        if (glm::distance(p, eye) >= range || grass_column_outside(side, p, y, radius, 0.0f)) continue;
                        ++retained;
                        lost += far_cell || hidden;
                    }
                }
                CHECK(row == sent);
                // Drifting sea life retains the full distance-only selection.
                CHECK(visible_cells(rows, camera, side, -side, cs, range, radius, false, 977u) ==
                      visible_cells(rows, camera, vec4(0.f), vec4(0.f), cs, range, radius, true, 977u));
            }
        }
        CAPTURE(range, beyond, behind, retained);
        CHECK(beyond > 0);
        CHECK(behind > 0);
        CHECK(retained > 1000);
        CHECK(lost == 0);
    }
}

TEST_CASE("veglod: rejecting far turf before jitter retains every visible child", "[veglod][grassfar]") {
    // Match tuft_place.comp step 1 against full placement, including the last sliver
    // of the opacity ramp. Exercise the cell boundary and large world coordinates.
    constexpr uint32_t kind = 9u * 977u;
    auto fract = [](float x) { return x - std::floor(x); };
    for (float range : {200.0f, 700.0f}) {
        const float cs = range / 3.0f;
        for (int origin : {0, 1000}) {
            int rejected = 0, visible = 0, lost = 0;
            const float eyeX = (origin + 0.99f) * cs, eyeZ = (-origin - 0.15f) * cs;
            for (int i = 0; i < 16; ++i) {
                int cx = origin + (i % 4) * 2 - 3, cz = -origin + (i / 4) * 2 - 3;
                float mx = cx * cs, mz = cz * cs;
                float rx = veglod::cl_hash01(cx, cz, 0x7F4A7C15u, kind);
                float rz = veglod::cl_hash01(cx, cz, 0x9E3779B9u, kind);
                for (uint32_t n = 0; n < 400000; n += 49) {
                    const float fp = float(n / 5u);
                    float bx = mx + (fract(fp * 0.7548776f + 0.5f + rx) * 2 - 1) * cs;
                    float bz = mz + (fract(fp * 0.5698403f + 0.5f + rz) * 2 - 1) * cs;
                    float pad = 2.0f + 1e-6f * std::max(std::abs(mx), std::abs(mz));
                    float nearest = std::max(0.0f, std::hypot(bx - eyeX, bz - eyeZ) - pad);
                    const float height = .36f * glm::mix(.65f, 1.05f, fract(std::sqrt(float(n)) * 3734.422f));
                    auto share = [height](float d) {
                        return veglod::size_cut_kept(height, veglod::far_turf_growth(), d,
                            veglod::pixels_per_radian(1440.0f), veglod::far_turf_limit(d, 75.0f, 9.0f));
                    };
                    float u = veglod::cl_hash01(cx, cz, 0x60000000u + n, kind);
                    float bound = share(nearest);
                    bool skip = nearest >= range || u >= (bound < 0.6f ? 1.2f : 1.4f) * bound + 1e-4f;
                    rejected += skip;
                    float x, z;
                    veglod::cl_candidate(mx, mz, cs, n, kind, x, z);
                    float d = std::hypot(x - eyeX, z - eyeZ);
                    if (d > 67.5f && d < range && veglod::cut_fade(share(d), u) > 0) {
                        ++visible;
                        lost += skip;
                    }
                }
            }
            INFO(range << " m, origin " << origin << ", rejected " << rejected << ", visible " << visible);
            CHECK(visible > 1000);
            CHECK(lost == 0);
            CHECK(rejected > (range > 600.0f ? 120000 : 85000));
        }
    }
}

TEST_CASE("veglod: grass clumps fade at the size cut instead of popping", "[veglod][grassfar]") {
    // The mean opacity over the clumps' numbers is the share (the cover the hard cut gave) up to 0.6, and a little
    // more toward a share of 1, where it reaches 1.
    for (float s = 0.01f; s <= 1.0f; s += 0.01f) {
        double sum = 0.0; const int n = 20000;
        for (int i = 0; i < n; ++i) sum += veglod::cut_fade(s, (float(i) + 0.5f) / float(n));
        if (s <= 0.6f) CHECK(sum / n == Approx(s).margin(2e-3));
        else { CHECK(sum / n >= s - 2e-3); CHECK(sum / n <= s + 0.1); }
    }
    // No step where the cut begins: at a share of 1 every clump is whole.
    for (float u = 0.0f; u < 1.0f; u += 0.01f) CHECK(veglod::cut_fade(1.0f, u) == 1.0f);
    // A clump's opacity changes smoothly as its share does (the camera walking toward it): no jump of more than a few
    // per cent for a 0.5 % change of the share, anywhere - the hard cut jumped from 0 to 1.
    for (float u = 0.005f; u < 1.0f; u += 0.0137f)
        for (float s = 0.02f; s < 1.0f; s *= 1.005f)
            CHECK(std::abs(veglod::cut_fade(s * 1.005f, u) - veglod::cut_fade(s, u)) < 0.04f);
    // The thinning's end: dissolved out by a fifth of the size (where the clump was dropped), whole from two fifths.
    CHECK(veglod::thin_fade(0.2f) == 0.0f); CHECK(veglod::thin_fade(0.4f) == 1.0f);
    CHECK(veglod::thin_fade(0.3f) == Approx(0.5f));
}
