// THE ROAD NETWORK AS A FILE (engine/highway_roadnet.h; docs/ARCHITECTURE.md "Highways as data: the bake").
// The game reads levels/city/world/home.roadnet instead of searching the roads at every start. These hold the bake to the
// search: a searched network written and read back is the same state bit for bit and answers every query alike; the
// shipped file, when it claims today's inputs, IS today's search; the signature moves with what the roads are made of.
#include <catch2/catch_test_macros.hpp>

#include "engine/highway.h"
#include "engine/highway_net.h"
#include "engine/jobs.h"
#include "city_roads.h"
#include "engine/highway_roadnet.h"
#include "engine/northbank.h"
#include "engine/northbank_surface.h"
#include "engine/northbank_rails.h"
#include "engine/northbank_parking.h"
#include "engine/road_paint.h"
#include "engine/road_wear.h"
#include "engine/terrain.h"
#include "engine/paint.h"
#include "engine/junction_check.h"
#include "engine/resource.h"
#include "engine/water_course.h"
#include "engine/world_places.h"
#include "npc/collection_rig.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

namespace {
constexpr float kWl = highway::roadnet::kWaterLevel;
const bool kCityRoads = (highway::net::planned_by(highway::plan_city_roads), true);      // (the city's main roads: for every test here that searches them)

// What the network answers at points along and beside every road (the cell index is made again when a bake is read:
// the queries must not know the difference).
std::string answers() {
    std::ostringstream o;
    auto bits = [&](float f) { uint32_t u; std::memcpy(&u, &f, 4); o << u << ' '; };
    for (int li = 0; li < highway::line_count(); ++li) {
        const std::vector<glm::vec3>& P = highway::line_points(li);
        for (size_t i = 0; i < P.size(); i += 37) {
            for (float off : { 0.0f, 3.1f, -6.7f, 12.5f, 40.0f }) {
                const float x = P[i].x + off, z = P[i].z - 0.5f * off;
                float d = 0, h = 0, s = 0; int l = -1;
                o << highway::nearest(x, z, 64.0f, d, h, s, l) << ' ' << l << ' ';
                bits(d); bits(h); bits(s);
                bits(highway::distance(x, z)); bits(highway::ground(10.0f, x, z));
                float dk = 0; o << highway::deck(x, z, dk) << ' '; bits(dk);
                o << highway::on_line(x, z, P[i].y) << ' ' << highway::on_dirt(x, z) << ' ' << highway::in_track_works(x, z) << '\n';
            }
        }
    }
    o << highway::road_line("course") << highway::road_line("south") << highway::road_line("quarry/haul") << highway::junctions().size();
    return o.str();
}
std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void check_northbank() {
    // Test the shipped collision geometry as well as the road. Positions in
    // the sidecar are relative to the timing line.
    struct Solid { glm::vec3 lo,hi; };
    std::vector<Solid> solids;
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/northbank/circuit.col");
    for (std::string line;std::getline(file,line);) {
        std::istringstream row(line);
        std::string key;
        Solid b;
        auto& a=b.lo;
        auto& c=b.hi;
        if (row>>key && key=="box" && row>>a.x>>a.y>>a.z>>c.x>>c.y>>c.z) solids.push_back(b);
    }
    REQUIRE(!solids.empty());
    // A car can cross the back of the garages only at a checkpoint. Include
    // both lane approaches, the pedestrian gap and the two public aisles.
    auto clear = [&](float x0,float z0,float x1,float z1) {
        for (const auto& b:solids) {
            if (b.hi.y<.3f || b.lo.y>3.f) continue;
            if (b.hi.x>x0 && b.lo.x<x1 && b.hi.z>z0 && b.lo.z<z1) return false;
        }
        return true;
    };
    for (float x:{northbank::westGateX,northbank::eastGateX}) {
        CAPTURE(x);
        REQUIRE(clear(x-3.2f,28,x+3.2f,82));
        REQUIRE(clear(x-9.98f,39,x-9.2f,55));
        for (float side:{-1.f,1.f}) {
            const float hinge=x+side*3.85f;
            REQUIRE_FALSE(clear(hinge-.05f,northbank::gateZ-.05f,hinge+.05f,northbank::gateZ+.05f));
        }
    }
    for (float x=-164;x<=177;x+=.25f) {
        if (std::abs(x-northbank::westGateX)<3.5f || std::abs(x-northbank::eastGateX)<3.5f) continue;
        if (clear(x-.82f,northbank::gateZ-.1f,x+.82f,northbank::gateZ+.1f)) {
            CAPTURE(x);
            FAIL("Car-sized gap in the paddock divider");
        }
    }
    for (float d:{59.f,79.f}) REQUIRE(clear(-161,d-3.7f,173,d+3.7f));
    const glm::vec3 origin(680,60,-3600);
    // The survey straight is level. The surface seen by the tyres and
    // the height fed to the AI grid must share its small pavement waves.
    float low=100,high=0;
    for (int i=0;i<800;++i) {
        const auto p=origin+glm::vec3(i*.25f,0,0);
        const float h=highway::ground(p.y,p.x,p.z);
        northbank::Surface surface;
        REQUIRE(northbank::surface_at(p.x,p.z,surface));
        REQUIRE(std::abs(surface.height-h)<.001f);
        low=std::min(low,h);
        high=std::max(high,h);
    }
    CHECK(high-low>.015f);
    CHECK(high-low<.045f);
    for (auto id:{"northbank/loop","northbank/pit","northbank/access"}) {
        CAPTURE(id);
        const auto* line=highway::road_points(id);
        REQUIRE(line);
        const std::string road(id);
        const bool access=road=="northbank/access";
        REQUIRE(line->size()>(access ? 150:200));
        CHECK((highway::road_line(id)<highway::line_count())==access);
        const bool circuit=road=="northbank/loop";
        const float width=circuit ? 5.f : 3.2f;
        float low=100,high=0,grade=0,length=0,climb=0;
        for (size_t i=0;i<line->size();++i) {
            const auto p=(*line)[i];
            const auto q=p-origin;
            low=std::min(low,p.y); high=std::max(high,p.y);
            if (i) {
                const auto v=p-(*line)[i-1];
                const float ds=std::hypot(v.x,v.z);
                REQUIRE(ds>0);
                length+=ds;
                climb+=std::max(0.f,v.y);
                grade=std::max(grade,std::abs(v.y)/ds);
            }
            REQUIRE_FALSE(highway::on_dirt(p.x,p.z));
            REQUIRE(std::abs(highway::ground(p.y,p.x,p.z)-p.y)<.03f);
            for (const auto& b:solids) {
                if (b.hi.y<q.y || b.lo.y>q.y+3.f) continue;
                const float x=std::clamp(q.x,b.lo.x,b.hi.x)-q.x;
                const float z=std::clamp(q.z,b.lo.z,b.hi.z)-q.z;
                if (x*x+z*z<width*width) {
                    CAPTURE(i,p.x,p.z,b.lo.x,b.lo.z);
                    FAIL("Solid obstructs the course");
                }
            }
        }
        CHECK(grade<.08f);
        if (circuit) {
            CHECK(line->front()==line->back());
            CHECK(length>4900);
            CHECK(high-low>71.f);
            CHECK(climb>115.f);
            // Bound the change in grade over successive 20 m intervals.
            // Two metre samples include both sides of each vertical curve.
            for (size_t i=20; i<line->size(); ++i) {
                const float change=((*line)[i].y-2*(*line)[i-10].y+(*line)[i-20].y)/20.f;
                REQUIRE(std::abs(change)<.022f);
            }
            // Cooling, the basin, East Ridge, the saddle and the hollow
            // beyond the hairpin. Preserve the level grid and pit merges.
            auto height=[&](float lap) {
                glm::vec3 p; glm::vec2 dir;
                REQUIRE(highway::road_point(id,northbank::start+lap,p,dir));
                return p.y;
            };
            for (int s=0; s<=270; s+=10) {
                CHECK(std::abs(height(float(s))-60.f)<.01f);
                CHECK(std::abs(height(length-float(s)-.1f)-60.f)<.01f);
            }
            CHECK(height(656)-height(1192)>30.f);
            CHECK(height(2118)-height(1192)>56.f);
            CHECK(height(2118)-height(2494)>19.f);
            CHECK(height(3078)-height(2494)>34.f);
            CHECK(height(3078)-height(4052)>62.f);
            CHECK(height(4338)-height(4052)>12.f);
            // Panorama keeps turning left across the crest. Bound the bend
            // and the change in gradient over each 20 m of its approach and exit.
            glm::vec2 last_dir{};
            float last_height=0, last_grade=0, summit=0;
            for (int s=2800; s<=3380; s+=20) {
                CAPTURE(s);
                glm::vec3 p; glm::vec2 dir;
                REQUIRE(highway::road_point(id,northbank::start+s,p,dir));
                const float grade_now=(p.y-last_height)/20.f;
                if (s>2800) {
                    CHECK(glm::dot(dir,last_dir)>.982f);
                    CHECK(last_dir.x*dir.y-last_dir.y*dir.x<0.f);
                }
                if (s>2820) CHECK(std::abs(grade_now-last_grade)<.02f);
                if (s==3080) {
                    summit=p.y;
                    CHECK(summit>112.f);
                    CHECK(std::abs(grade_now)<.01f);
                }
                if (s==3380) CHECK(summit-p.y>18.f);
                last_height=p.y; last_dir=dir; last_grade=grade_now;
            }
        }
        if (road=="northbank/pit") {
            for (auto end:{line->front(),line->back()}) CHECK(std::abs(end.z-origin.z)<4.f);
        }
    }
    // Every raised strip is on the inside of a bend. Compare the signed
    // change of heading over 20 m with the side the tyres actually feel.
    glm::vec3 pos; glm::vec2 along;
    int previous_end=0;
    for (const auto& k:northbank::kerbs) {
        CAPTURE(k.first,k.last,k.side);
        REQUIRE(k.first>=previous_end);
        REQUIRE(k.last>k.first+12);
        previous_end=k.last;
        for (int lap=k.first;lap<=k.last;lap+=2) {
            CAPTURE(lap);
            glm::vec3 before,after;
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap-10,before,along));
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap+10,after,along));
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap,pos,along));
            const auto u=pos-before, v=after-pos;
            CHECK((u.x*v.z-u.z*v.x)*k.side>0.f);
            if (lap<k.first+6 || lap>k.last-6) continue;
            // Match make_northbank.direction for the cross-section. Using the
            // wider chord above puts the two wheels at different heights on a grade.
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap-2,before,along));
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap+2,after,along));
            const auto inside=glm::normalize(glm::vec3(before.z-after.z,0,after.x-before.x))*float(k.side);
            const auto a=pos+5.8f*inside, b=pos-5.8f*inside;
            CHECK(highway::ground(pos.y,a.x,a.z)>highway::ground(pos.y,b.x,b.z)+.035f);
            // Both sides are beyond the usual asphalt width. Only the
            // inside of this turn has concrete. Check the actual bake,
            // including the grade and the road's width scaling.
            REQUIRE(northbank::on_kerb(a.x,a.z));
            CHECK_FALSE(northbank::on_kerb(b.x,b.z));
            float h;
            glm::vec3 normal;
            REQUIRE(northbank::support(a,h,normal));
            CHECK(std::abs(h-highway::ground(pos.y,a.x,a.z))<.001f);
            CHECK(normal.y>.96f);
            CHECK_FALSE(northbank::support(b,h,normal));
            CHECK_FALSE(northbank::support(a+glm::vec3(0,1,0),h,normal));
        }
    }

    // Check both sides of each gravel bed against the close relief that
    // raises loose field stones. Width class 250 identifies the circuit
    // in the renderer's 8-bit road field.
    REQUIRE(std::lround(highway::road_width("northbank/loop")*255.f)==250);
    for (const auto& k:northbank::traps) {
        CAPTURE(k.first,k.last,k.side);
        const float mid=.5f*(k.first+k.last);
        CHECK(northbank::gravel(k.first,11.f*k.side)==0.f);
        CHECK(northbank::gravel(k.first+1.f,11.f*k.side)==.5f);
        CHECK(northbank::gravel(k.last,11.f*k.side)==0.f);
        for (float lap:{k.first+5.f,mid,k.last-5.f}) {
            CAPTURE(lap);
            REQUIRE(highway::road_point("northbank/loop",northbank::start+lap,pos,along));
            const auto across=glm::vec3(-along.y,0,along.x)*float(k.side);
            auto bed=[&](float d) { return northbank::gravel_at(pos.x+d*across.x,pos.z+d*across.z); };
            const auto& home=places::home();
            for (float d:{-15.f,11.f,15.f}) {
                const auto p=pos+d*across;
                CHECK(home.blocked(home.layer("trees"),p.x,p.z,0.f));
                CHECK(home.blocked(home.layer("rocks"),p.x,p.z,0.f));
            }
            CHECK(bed(-11.f)==0.f);
            CHECK(bed(6.6f)==0.f);
            CHECK(bed(8.5f)==1.f);
            CHECK(bed(14.f)==1.f);
            CHECK(bed(16.2f)==0.f);
        }
    }
    for (int station:{480,-1100,1720,2200,-2460,2960,-3700,4300}) {
        CAPTURE(station);
        REQUIRE(highway::road_point("northbank/loop",northbank::start+std::abs(station),pos,along));
        for (float d:{7.6f,11.4f,15.f}) {
            const auto p=pos+glm::vec3(-along.y,0,along.x)*(station<0 ? -d:d);
            CHECK(raymarch_ground_relief(p.x,p.z,p.y,20.9f)==0.f);
        }
    }
}
}  // namespace

// (one case: the search takes most of a second)
TEST_CASE("Pavement rolls gently, fades before kerbs and leaves loose ground alone","[pavement]") {
    using namespace pavement;
    for (float width:{highway::kCutK,highway::kDirtK,highway::kTrackK})
        CHECK(roadRelief({115,340},0,width)==0.f);
    CHECK(passRelief({-1481,1476.609f},0)==0.f);
    CHECK(passRelief({-2520,3195},0)==0.f);
    CHECK(passRelief({-3100,3426},4.65f)==0.f);
    CHECK(roadRelief({680,-3600},5.2f/.98f,.98f)==0.f);
    CHECK(roadRelief({115,340},highway::kPaved,1.f)==0.f);
    float street=0,circuit=0,grade=0;
    for (int i=0;i<4000;++i) {
        const glm::vec2 p(130.f+i*.17f,-430.f-i*.21f);
        const float h=roadRelief(p,0,1.f),race=roadRelief(p,0,.98f);
        street+=h*h;
        circuit+=race*race;
        for (auto step:{glm::vec2(.1f,0),glm::vec2(0,.1f)}) {
            grade=std::max(grade,std::abs(roadRelief(p+step,0,1.f)-h)/.1f);
            grade=std::max(grade,std::abs(roadRelief(p+step,0,.98f)-race)/.1f);
        }
    }
    CHECK(std::sqrt(street/4000.f)>.008f);
    CHECK(circuit<street*.65f);
    CHECK(grade<.012f);
}

TEST_CASE("Northbank guard rail contacts follow the steel through turns and after a strike", "[roadbake][break]") {
    northbank::Rails rails;
    const glm::vec3 origin(680,60,-3600);
    std::ifstream file(VIBE_SOURCE_DIR "/levels/city/places/northbank/circuit.col");
    REQUIRE(file.good());
    struct Box { glm::vec3 lo,hi; };
    std::vector<Box> fixed;
    for (std::string line;std::getline(file,line);) {
        rails.read_line(line,origin);
        Box b;
        auto& a=b.lo;
        auto& c=b.hi;
        if (std::sscanf(line.c_str(),"box %f %f %f %f %f %f",&a.x,&a.y,&a.z,&c.x,&c.y,&c.z)==6)
            fixed.push_back({a+origin,c+origin});
    }
    REQUIRE(rails.runs.size()==10);
    REQUIRE(rails.posts.size()==727);
    REQUIRE(rails.blocks.size()==208);
    prop_break::Session state;
    auto check=[&](size_t i) {
        const auto box=rails.span(i,state);
        const glm::vec3 n(std::cos(box.yaw),0,-std::sin(box.yaw));
        const auto out=glm::dot(n,rails.posts[i].out)>0 ? n:-n;
        for (auto j:{i,i+1}) {
            const float gap=glm::dot(box.center-rails.face(j,state),out);
            REQUIRE(std::abs(gap-box.half_extents.x)<.001f);
        }
        REQUIRE(box.half_extents.z>1.5f);
        REQUIRE(box.half_extents.z<3.6f);
    };
    for (const auto& r:rails.runs)
        for (size_t i=r.first;i+1<r.end;++i) check(i);

    // On the drop towards the hollow the upright boxes follow the
    // gradient instead of leaving a step at the next post.
    const auto slope=rails.span(622,state);
    int parts=0;
    rails.nearby(slope.center,4.f,state,[&](const PhysOrientedBox& b) {
        if (std::abs(b.yaw-slope.yaw)>.0001f) return;
        ++parts;
        REQUIRE(b.half_extents.z<.8f);
    });
    REQUIRE(parts==4);

    // Diagonal approach, away from the coloured blocks. A car's corner
    // half a metre short of the rib used to hit a package box here.
    constexpr size_t i=640;
    const auto normal=-rails.posts[i].out;
    const auto p=(rails.face(i,state)+rails.face(i+1,state))*.5f+glm::vec3(0,.5f,0);
    REQUIRE(std::abs(normal.x*normal.z)>.4f);
    const auto rib=glm::mix(rails.face(i,state),rails.face(i+1,state),.25f)+glm::vec3(0,.5f,0);
    const auto short_of=rib+normal*.50f;
    for (const auto& b:fixed)
        REQUIRE(glm::distance(short_of,glm::clamp(short_of,b.lo,b.hi))>.1f);
    auto touches=[&](glm::vec3 point) {
        bool hit=false;
        rails.nearby(point,1.f,state,[&](const PhysOrientedBox& b) {
            const glm::vec3 x(std::cos(b.yaw),0,-std::sin(b.yaw)), z(-x.z,0,x.x);
            const auto v=point-b.center;
            if (std::abs(glm::dot(x,v))<=b.half_extents.x && std::abs(v.y)<=b.half_extents.y &&
                std::abs(glm::dot(z,v))<=b.half_extents.z) hit=true;
        });
        return hit;
    };
    REQUIRE_FALSE(touches(short_of));
    REQUIRE_FALSE(touches(rib+normal*.01f));
    REQUIRE(touches(rib-normal*.01f));
    std::vector<uint32_t> updates;
    auto apply=[&](uint32_t id){updates.push_back(id);return state.apply_set(id);};
    REQUIRE_FALSE(rails.bend(p,normal,3000,state,apply));
    REQUIRE_FALSE(rails.bend(p,-normal,90000,state,apply));
    REQUIRE(rails.bend(p,normal,90000,state,apply));
    REQUIRE(updates.size()==2);
    REQUIRE_FALSE(touches(rib-normal*.01f));
    REQUIRE(touches(rib-normal*.51f));
    for (size_t j=i-1;j<=i+1;++j) check(j);
    prop_break::Session remote;
    for (auto id:updates) {
        REQUIRE(remote.apply_set(id));
        REQUIRE_FALSE(remote.apply_set(id));
    }
    REQUIRE(state.rail(northbank::rail_base+i)>.4f);
    REQUIRE(state.rail(i)==0.f);
    REQUIRE(glm::distance(rails.span(i,state).center,rails.span(i,remote).center)<.001f);
    REQUIRE(glm::dot(rails.span(i,state).center-p,normal)<-.6f);
    // The splice slips and drops when its anchor comes out. The
    // unstruck hinge stays up, then both panels move on a second hit.
    const auto hinge=rails.face(i+1,state);
    REQUIRE(state.bend_rail(northbank::rail_base+i,.85f));
    const auto single=rails.panel(i,state);
    REQUIRE(glm::distance(single.b,hinge)<.001f);
    REQUIRE(single.a.y<rails.posts[i].foot.y-.49f);
    REQUIRE(single.bow>.04f);
    REQUIRE(state.bend_rail(northbank::rail_base+i+1,.85f));
    const auto loose=rails.panel(i,state);
    REQUIRE(loose.b.y<hinge.y-.49f);
    CHECK_FALSE(touches(p));
    CHECK(touches(loose.at(.5f)+glm::vec3(0,.70f,0)-normal*.09f));
    CHECK_FALSE(touches(loose.at(.5f)+glm::vec3(0,1.18f,0)-normal*.09f));
    prop_break::Session copy;
    for (size_t j:{i,i+1})
        REQUIRE(copy.apply_set(prop_break::set_id(prop_break::kRailSet,northbank::rail_base+j,.85f)));
    CHECK(glm::distance(rails.panel(i,copy).at(.5f),loose.at(.5f))<.001f);
}

TEST_CASE("Roadside cafes have a clear entrance and meet the road along the full driveway", "[cafes][places][roadbake]") {
    const auto& home = places::home();
    highway::roadnet::reset();
    REQUIRE(highway::roadnet::load(read_file(VIBE_SOURCE_DIR "/levels/city/world/home.roadnet"), kWl));
    struct Stop { const char* id; const char* road; float side; };
    for (auto stop : {Stop{"poppy_cafe","course",-1}, Stop{"pine_ember","power_station/access",1},
                      Stop{"tide_club","south",-1}}) {
        CAPTURE(stop.id);
        const auto base = home.origin(stop.id);
        CHECK(std::abs(home.ground(24.f,base.x,base.z) - (base.y-.4f)) < .001f);
        CHECK(home.blocked(home.layer("road_posts"),base.x+15.f*stop.side,base.z));
        CHECK_FALSE(home.blocked(home.layer("road_posts"),base.x+27.f*stop.side,base.z));
        std::ifstream file(std::string(VIBE_SOURCE_DIR "/levels/city/places/")+stop.id+"/cafe.col");
        REQUIRE(file);
        int strips=0;
        for (std::string row; std::getline(file,row);) {
            std::istringstream in(row);
            std::string kind;
            in>>kind;
            float x0,x1,y0,y1,z0,z1;
            if (kind=="box") {
                REQUIRE(bool(in>>x0>>y0>>z0>>x1>>y1>>z1));
                // A 2.5 m aisle from the road up to the counter.
                if (y1>.2f && y0<2.35f && std::max(x0*stop.side,x1*stop.side)>-2.4f)
                    CHECK((z0>1.25f || z1<-1.25f));
            } else if (kind=="pad") {
                REQUIRE(bool(in>>x0>>z0>>x1>>z1>>y0>>y1));
                if (x0<0 && x1>0) continue;
                ++strips;
                const float x=base.x+(stop.side>0?x1:x0), z=base.z+.5f*(z0+z1);
                highway::RoadAt road;
                REQUIRE(highway::road_nearest(x,z,12.f,road));
                CHECK(road.id==stop.road);
                CHECK(std::abs(road.d)<=highway::kPaved);
                CHECK(std::abs(road.d)>highway::kPaved-.55f);
                CHECK(std::abs(base.y+(stop.side>0?y1:y0)-road.h)<.05f);
                CHECK(std::abs(y1-y0)<.05f*(x1-x0));
            }
        }
        CHECK(strips==22);
    }
    highway::roadnet::reset();
}

// Where a side road leaves a road that climbs, the land beside them lay at the nearer road's height: a ledge of half a metre and
// more between the two, and the through road's edge standing over the mouth (highway.cpp joined_height).
TEST_CASE("round every side road's mouth the ground has no ledge between the two roads", "[roadbake][roads][joined]") {
    wc::build_streams({}, kWl, [](float,float){return 0.f;}, [](float,float){return kWl;});
    highway::roadnet::reset();
    highway::roadnet::search(kWl);
    int mouths = 0;
    for (const highway::Junction& J : highway::junctions()) {
        if (J.kind != highway::Junction::kSideMouth) continue;
        ++mouths;
        // (on land as high as the road: what is left is the roads' own shape)
        float d, h, s;
        REQUIRE(highway::nearest(J.j.x, J.j.y, 20.0f, d, h, s));
        const float land = h;
        auto at = [&](float u, float v) { return highway::ground(land, J.j.x + J.w.x * u - J.w.y * v, J.j.y + J.w.y * u + J.w.x * v); };
        auto slip = [&](float u, float v) {      // (a slip lane's shelf: a barrier stands on its edge)
            const glm::vec2 q = J.j + J.w * u + glm::vec2(-J.w.y, J.w.x) * v;
            int li = 0;
            return highway::nearest(q.x, q.y, 20.0f, d, h, s, li) && highway::line_is_ramp(li);
        };
        float worst = 0.0f; glm::vec2 where(0.0f);
        const float st = 0.25f;
        for (float v = -14.0f; v <= 14.0f; v += st)
            for (float u = 0.0f; u <= 20.0f; u += st) {
                if (slip(u, v) || slip(u - st, v) || slip(u, v - st)) continue;
                const float g = at(u, v), e = std::max(std::abs(at(u - st, v) - g), std::abs(at(u, v - st) - g));
                if (e > worst) { worst = e; where = glm::vec2(u, v); }
            }
        INFO("the mouth at (" << J.j.x << ", " << J.j.y << "): " << worst << " m in 25 cm, " << where.x << " m out, " << where.y << " m to the side");
        CHECK(worst < 0.12f);      // (a bank of 2 : 5 where a side road climbs away from that land)
    }
    CHECK(mouths > 12);
    // THE POTHOLES (highway::pothole): shallow bowls in the wheels' tracks, their lean is their slope, none at a mouth.
    float wrong = 0.0f; int at_mouth = 0, roads = 0, last = -1, asked = 0, off_by_more = 0;
    const auto holes = highway::potholes();
    for (const highway::Pothole& p : holes) {
        roads += p.line != last; last = p.line;
        CHECK(p.deep > 0.017f); CHECK(p.deep <= road_wear::kHoleMost + 1e-5f);
        for (const highway::Junction& J : highway::junctions())
            if ((J.kind == highway::Junction::kSideMouth || J.kind == highway::Junction::kLane) && glm::distance(glm::vec2(p.at.x, p.at.z), J.j) < 7.9f) ++at_mouth;
        for (float a = 0.0f; a < 6.2f; a += 0.7f) {
            const glm::vec2 q = glm::vec2(p.at.x, p.at.z) + 0.15f * glm::vec2(std::cos(a), std::sin(a));
            const float e = 0.05f; float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f, at = 0.0f; glm::vec2 l, no;
            if (!highway::pothole(p.line, q.x, q.y, at, l) || !highway::pothole(p.line, q.x - e, q.y, x0, no) || !highway::pothole(p.line, q.x + e, q.y, x1, no) ||
                !highway::pothole(p.line, q.x, q.y - e, z0, no) || !highway::pothole(p.line, q.x, q.y + e, z1, no)) continue;
            const float off = glm::distance(l, glm::vec2(x0 - x1, z0 - z1) / (2.0f * e));
            if (off > 0.05f && std::getenv("VIBE_TEST_LIST")) std::printf("line %d s %.1f at %.2f %.2f deep %.4f: lean %.3f %.3f, slope %.3f %.3f; %.4f %.4f %.4f %.4f\n", p.line, double(p.s), double(q.x), double(q.y), double(at), double(l.x), double(l.y), double((x0 - x1) / (2 * e)), double((z0 - z1) / (2 * e)), double(x0), double(x1), double(z0), double(z1));
            wrong = std::max(wrong, off); ++asked; off_by_more += off > 0.05f;
        }
    }
    INFO(holes.size() << " potholes on " << roads << " roads; a slope off by " << wrong);
    CHECK(holes.size() > 100); CHECK(roads > 8); CHECK(at_mouth == 0);
    CHECK(asked > 1000); CHECK(off_by_more <= asked / 500); CHECK(wrong < 0.15f);      // (on the corner between two pieces of a bend the metres along the road jump by a centimetre)
    highway::roadnet::reset();
}

// A ramp that comes in beside a road joined it by a step at right angles, 3 to 6 m to the side: cars on their way back to the
// coast road, police cars and lorries stood across the ramp's mouth there (npc/road_graph.cpp merge).
// (2026-12-29. Two ramps side by side at different heights: the picture's field has a texel every 4 m and drew the higher one's shelf through the
//  lower one's sheet: grass on the asphalt beside the wall where the south highway begins)
TEST_CASE("the land as the picture draws it does not stand through a ramp", "[roadbake][roads][rampland]") {
    wc::build_streams({}, kWl, [](float,float){return 0.f;}, [](float,float){return kWl;});
    highway::roadnet::reset();
    highway::roadnet::search(kWl);
    const glm::vec2 centre(1472.0f, 1664.0f);
    std::vector<uint8_t> A, B; glm::vec4 bounds;
    REQUIRE(highway::bake(centre, A, B, bounds, {}, nullptr));
    {   // (over all cores - after a jump the frame waits for it - it is the same picture, byte for byte)
        jobs::init();
        std::vector<uint8_t> A2, B2; glm::vec4 b2;
        CHECK(highway::bake(centre, A2, B2, b2, {}, nullptr, true));
        jobs::shutdown();
        CHECK((A == A2 && B == B2 && bounds == b2));
    }
    const auto land = [&](float x, float z, float& g) {      // (as road_field.glsl reads it: the four texels round it)
        const float fx = (x - centre.x + 0.5f * highway::kFieldSide) / highway::kFieldCell - 0.5f, fz = (z - centre.y + 0.5f * highway::kFieldSide) / highway::kFieldCell - 0.5f;
        const int ix = int(std::floor(fx)), iz = int(std::floor(fz));
        if (ix < 0 || iz < 0 || ix + 1 >= highway::kFieldN || iz + 1 >= highway::kFieldN) return false;
        float d = 0.0f, h = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const uint8_t* p = &A[(size_t(iz + (k >> 1)) * highway::kFieldN + size_t(ix + (k & 1))) * 4];
            const float w = ((k & 1) ? fx - float(ix) : 1.0f - fx + float(ix)) * ((k >> 1) ? fz - float(iz) : 1.0f - fz + float(iz));
            d += w * (float(p[0] * 256 + p[1]) * (2.0f * highway::kFieldMaxD / 65535.0f) - highway::kFieldMaxD);
            h += w * (float(p[2] * 256 + p[3]) * (highway::kFieldHSpan / 65535.0f) + highway::kFieldHLo);
        }
        g = h - highway::cross_fall(std::abs(d));
        return std::abs(d) < 8.0f;
    };
    int over = 0, at = 0; float worst = 0.0f, area = 0.0f; glm::vec2 where{ 0.0f };
    for (int r = 0; r < 4; ++r) {
        const int li = highway::ramp_line(r);
        REQUIRE(li >= 0);
        const std::vector<glm::vec3>& P = highway::line_points(li);
        const float half = highway::kPaved * highway::line_width(li);
        for (size_t i = 0; i + 1 < P.size(); ++i) {
            const glm::vec2 a(P[i].x, P[i].z), t = glm::normalize(glm::vec2(P[i + 1].x, P[i + 1].z) - a), n(-t.y, t.x);
            for (float u = 0.0f; u < glm::distance(a, glm::vec2(P[i + 1].x, P[i + 1].z)); u += 1.0f)
                for (float o = -half; o <= half + 0.01f; o += 0.25f * half) {
                    const glm::vec2 q = a + t * u + n * o;
                    float sheet = 0.0f, g = 0.0f;
                    if (!highway::deck_of(li, q.x, q.y, sheet) || !land(q.x, q.y, g)) continue;
                    const auto& mouths = highway::junctions();      // (a side road's mouth across the ramp is that road's asphalt)
                    if (std::any_of(mouths.begin(), mouths.end(), [&](const highway::Junction& J) { return J.kind == highway::Junction::kSideMouth && glm::distance(J.j, q) < 12.0f; })) continue;
                    ++at;
                    if (g - sheet > 0.06f) { ++over; area += 0.25f * half; if (std::getenv("VIBE_TEST_LIST")) std::printf("ramp %d at %.1f %.1f, %.1f beside its line: land %.2f, sheet %.2f\n", r, double(q.x), double(q.y), double(o), double(g), double(sheet)); }
                    if (g - sheet > worst) { worst = g - sheet; where = q; }
                }
        }
    }
    INFO("land over a ramp at " << over << " of " << at << " places (" << area << " m2), the worst " << worst << " m at " << where.x << ", " << where.y);
    CHECK(at > 3000);
    CHECK(worst < 0.06f);      // (it was 0.21; what is left lies at a sheet's outer rim in a bend)
    highway::roadnet::reset();
}

TEST_CASE("no way over the home roads steps sideways where a ramp joins a road", "[roadbake][roadgraph]") {
    wc::build_streams({}, kWl, [](float,float){return 0.f;}, [](float,float){return kWl;});
    highway::roadnet::reset();
    highway::roadnet::search(kWl);
    std::vector<npc::RoadGraph::LineIn> lines;
    for(int i=0;i<highway::line_count();++i) {
        npc::RoadGraph::LineIn l;
        l.pts=highway::line_points(i);
        l.closed=i==0;
        float w=highway::line_width(i);
        l.lane=highway::line_is_ramp(i)?0.f:(w<.45f?1.5f:w<.9f?1.4f:1.9f);
        l.half_w=5.5f*w;
        for(int r=0;r<4;++r) if(highway::ramp_line(r)==i) {
            l.oneway=true;
            if(r>=2) std::reverse(l.pts.begin(),l.pts.end());
        }
        lines.push_back(std::move(l));
    }
    npc::RoadGraph graph;
    graph.build(lines);
    glm::vec3 where;
    const float off=graph.off_road(&where);
    CAPTURE(where.x,where.z);
    CHECK(off<.25f);        // (21 cm at one square mouth of a narrow road, in its corner)
    std::vector<int> ends;
    for(size_t i=0;i<lines.size();++i) ends.push_back(graph.nearest(lines[i].pts[lines[i].pts.size()/2]));
    int ways=0;
    for(int from:ends) for(int to:ends) {
        std::vector<int> path;
        if(from==to || !graph.route(from,to,path)) continue;
        ++ways;
        const auto pts=graph.lane_points(path);
        glm::vec2 last(0.f);
        for(size_t k=1;k<pts.size();++k) {
            const glm::vec2 d(pts[k].x-pts[k-1].x,pts[k].z-pts[k-1].z);
            if(glm::length(d)<.2f) continue;
            const glm::vec2 t=glm::normalize(d);
            CAPTURE(from,to,pts[k].x,pts[k].z);
            // (where the way turns back on the road - a goal the other way with nowhere else to turn - it may)
            const auto step=[&](size_t j){ const auto a=graph.node(path[j]).p,b=graph.node(path[j-1]).p; return glm::vec2(a.x-b.x,a.z-b.z); };
            bool back=false;
            for(size_t j=k>5?k-3:2;j<std::min(path.size(),k+3);++j) back=back || glm::dot(step(j),step(j-1))<0;
            if(!back && last!=glm::vec2(0.f)) REQUIRE(glm::dot(last,t)>.5f);
            last=t;
        }
    }
    CHECK(ways>100);
    highway::roadnet::reset();
}

TEST_CASE("Westvale dispatches two daily collection rounds over home roads", "[collection][roadbake]") {
    using namespace npc::collection;
    wc::build_streams({}, kWl, [](float,float){return 0.f;}, [](float,float){return kWl;});
    highway::roadnet::reset();
    highway::roadnet::search(kWl);
    std::vector<npc::RoadGraph::LineIn> lines;
    for(int i=0;i<highway::line_count();++i) {
        npc::RoadGraph::LineIn l;
        l.pts=highway::line_points(i);
        l.closed=i==0;
        float w=highway::line_width(i);
        l.lane=highway::line_is_ramp(i)?0.f:(w<.45f?1.5f:w<.9f?1.4f:1.9f);
        l.half_w=5.5f*w;
        for(int r=0;r<4;++r) if(highway::ramp_line(r)==i) {
            l.oneway=true;
            if(r>=2) std::reverse(l.pts.begin(),l.pts.end());
        }
        lines.push_back(std::move(l));
    }
    npc::RoadGraph graph;
    graph.build(lines);
    const auto& home=places::home();
    const Sites sites{home.origin("recycling"),home.origin("mall"),home.origin("works_depot"),home.origin("shoreside")};
    Service service;
    REQUIRE(service.init(graph,sites));
    CHECK(graph.no_routes()==0);
    CHECK(graph.backwards_steps()==0);
    for(int i=0;i<fleet;++i) {
        auto& t=service.trucks[i];
        const auto& path=t.route;
        CAPTURE(i,path.duration);
        REQUIRE(path.bins.size()==(i?10:6));
        REQUIRE(path.duration>250);
        REQUIRE(path.duration<1050);
        // Test the authored portions against the same solids and parking
        // bays the game loads. Wheel height excludes paving and kerbs.
        auto clear=[&](P origin,const char* file) {
            std::ifstream in(std::string(VIBE_SOURCE_DIR "/levels/city/places/")+file);
            REQUIRE(in.good());
            std::string line;
            while(std::getline(in,line)) {
                std::istringstream row(line);
                std::string kind;
                P a,b;
                if(!(row>>kind>>a.x>>a.y>>a.z)) continue;
                npc::VBox solid;
                solid.y=origin.y;
                if(kind=="box" && (row>>b.x>>b.y>>b.z)) {
                    if(a.y>3.5f || b.y<.24f) continue;
                    solid.c=flat(origin+(a+b)*.5f);
                    solid.hw=(b.x-a.x)*.5f;
                    solid.hl=(b.z-a.z)*.5f;
                } else if(kind=="bay" && (row>>solid.yaw)) {
                    solid.c=flat(origin+a);
                    solid.hw=.94f;
                    solid.hl=2.3f;
                } else continue;
                for(auto& k:path.keys) {
                    if(k.speed>5.f || std::abs(k.p.x-solid.c.x)>solid.hw+7 || std::abs(k.p.z-solid.c.y)>solid.hl+7) continue;
                    CAPTURE(file,line,k.p.x,k.p.z,k.yaw);
                    REQUIRE_FALSE(npc::vs_overlap(t.box(i,Pose{k.p,k.yaw}),solid));
                }
            }
        };
        clear(sites.yard,"recycling/recycling.col");
        clear(sites.depot,"works_depot/depot.col");
        if(i) clear(sites.town,"shoreside/street.col");
        else clear(sites.mall,"mall/mall.col");
        auto before=path.sample(0);
        for(float sec=0;sec<path.duration;sec+=.2f) {
            auto p=path.sample(sec);
            CAPTURE(sec,p.at.x,p.at.z);
            REQUIRE(glm::distance(p.at,before.at)<3.5f);
            REQUIRE(std::isfinite(p.yaw));
            before=p;
        }
        CHECK(glm::distance(path.sample(0).at,path.sample(path.duration).at)<.01f);
        for(const auto& bin:path.bins) {
            auto p=path.sample(bin.start+5);
            REQUIRE(p.bin>=0);
            CHECK(p.speed==0);
            CHECK(glm::abs(glm::dot(bin.at-p.at,forward(p.yaw))+armZ)<.02f);
            CHECK(glm::dot(bin.at-p.at,right(p.yaw))>2.2f);
            auto chassis=move(p.at)*turn(-p.yaw,{0,1,0});
            Rig rig;
            for(float frac:{.01f,.199f,.346f,.53f,.7f,.933f}) {
                t.pose=path.sample(bin.start+frac*pickupTime);
                rig.truck(t,chassis);
                auto q=rig.xf[BinBody];
                glm::vec3 foot(q[3]);
                if(frac<.20f || frac>.92f) CHECK(glm::distance(foot,bin.at)<.001f);
                if(frac==.53f) {
                    CHECK(foot.y>p.at.y+4);
                    CHECK(q[1].y<-.7f);
                }
                if(frac>=.199f && frac<.8f) {
                    auto center=P(q*glm::vec4(0,.56f,0,1));
                    CHECK(glm::distance(center,P(rig.xf[Wrist][3]))<.002f);
                }
            }
        }
        CHECK(path.sample(path.unloadAt+6).unload==.5f);
        CHECK(path.sample(path.unloadAt).collected==int(path.bins.size()));
        // A blocked truck cannot drive through an obstruction or lose a
        // collection. When clear, one continuous run empties every bin.
        npc::VehicleSpace space;
        t.lastHour=-1;
        t.update(i,firstHour[i],107,0,&space);
        auto parked=t.box(i,t.pose);
        parked.key=npc::vs_key(npc::VSys::Traffic,18);
        parked.c+=parked.fwd()*8.f;
        parked.flags=npc::kVsParked;
        space.put(parked);
        for(int n=0;n<100;++n) t.update(i,firstHour[i],107,.2f,&space);
        CHECK(t.elapsed<3.f);
        CHECK_FALSE(npc::vs_overlap(t.box(i,t.pose),parked));
        space.drop(parked.key);
        std::set<int> visited;
        bool backed=false;
        for(int n=0;n<5300 && t.elapsed<path.duration;++n) {
            t.update(i,firstHour[i]+n*.2f/267.5f,107,.2f,&space);
            if(t.pose.bin>=0) visited.insert(t.pose.bin);
            backed|=t.pose.speed<-.5f;
        }
        CHECK(t.elapsed==path.duration);
        CHECK(visited.size()==path.bins.size());
        CHECK(backed);
        Rig parkedRig;
        parkedRig.truck(t,move(t.pose.at)*turn(-t.pose.yaw,{0,1,0}),i);
        CHECK(glm::distance(P(parkedRig.xf[Load][3]),path.sample(path.unloadAt).at)<4.f);
        t.lastHour=-1;
        t.update(i,firstHour[i]-.01f,107,1,nullptr);
        CHECK(t.elapsed<0);
        t.update(i,firstHour[i],107,1,nullptr);
        CHECK(std::abs(t.elapsed-1)<.00001f);
        t.update(i,firstHour[i]+.01f,107,1,nullptr);
        CHECK(std::abs(t.elapsed-2)<.00001f);
        t.update(i,23.99f,107,1,nullptr);
        CHECK(t.elapsed==path.duration);
        t.update(i,.01f,107,1,nullptr);
        CHECK(t.elapsed<0);
        CHECK_FALSE(t.empty(0));
        t.elapsed=path.bins.back().start+6;
        CHECK(t.empty(0));
    }
    std::vector<uint8_t> bytes{'Q',1,1};
    bytes.resize(3+19);
    service.append(bytes);
    Service client=service;
    for(auto& t:client.trucks) t.elapsed=t.lastHour=-1;
    REQUIRE(client.receive(bytes));
    client.replica(.01f);
    CHECK(client.trucks[1].pose.bin==9);
    bytes.pop_back();
    CHECK_FALSE(client.receive(bytes));
    highway::roadnet::reset();
}

TEST_CASE("roadbake: a searched network written and read back is the same, bit for bit; the shipped bake is today's search", "[roadbake]") {
    // (the game builds the roads BEFORE the streams are laid out - world.cpp -, and the natural ground carves a stream once there
    //  is one: another test of this process may have left one - test_water_course.cpp. Without it, as at the game's start.)
    wc::build_streams({}, kWl, [](float, float) { return 0.0f; }, [](float, float) { return kWl; });
    highway::roadnet::reset();
    highway::roadnet::search(kWl);
    REQUIRE(highway::ready());
    REQUIRE(std::string(highway::roadnet::source()) == "search");
    REQUIRE(highway::line_count() > 10);
    // (the terrain's hit pass hands the land back at once far from every road - highway.h far_is_plain: every lane's
    //  junction of the level lies where the field holds the road it leaves. A lane off a narrow road, or one under a
    //  bridge, turns this off - the picture stays right, the march from the air is 1.3 ms slower: look at the lane.)
    REQUIRE(highway::far_is_plain());
    // EVERY JUNCTION KEEPS THE RULES (engine/junction_check.h; `vibe_roadbake --junctions` prints the numbers): no arm that
    // meets its road at an odd angle, bends or S-bends in its mouth, narrows or widens, twists or steps.
    {
        const std::vector<highway::junction_check::Arm> arms = highway::junction_check::measure(kWl);
        CHECK(arms.size() > 20);
        for (const highway::junction_check::Arm& a : arms) {
            INFO(highway::junction_check::describe(a));
            CHECK(a.breaches.empty());
        }
    }
    const std::string searched = highway::roadnet::state();
    const std::string q_searched = answers();
    const std::vector<uint8_t> file = highway::roadnet::save(kWl);
    REQUIRE(!file.empty());

    // read back into a fresh network
    highway::roadnet::reset();
    REQUIRE_FALSE(highway::ready());
    std::string why;
    REQUIRE(highway::roadnet::load(file, kWl, &why));
    REQUIRE(std::string(highway::roadnet::source()) == "bake");
    REQUIRE(highway::far_is_plain());      // (asked again of the network read back)
    CHECK(highway::roadnet::state() == searched);
    CHECK(answers() == q_searched);
    check_northbank();

    // The hill-track bridge crosses the channel here. A flat test bed isolates
    // fill from the road field, including the boundary with Castle Lane.
    {
        constexpr float bed = 18.0f;
        float highest = bed;
        glm::vec2 peak{};
        for (int iz = 0; iz <= 68; ++iz) {
            for (int ix = 0; ix <= 160; ++ix) {
                const glm::vec2 p(932.0f + 0.25f * ix, 452.0f + 0.25f * iz);
                const float y = highway::ground(bed, p.x, p.y);
                if (y > highest) { highest = y; peak = p; }
            }
        }
        INFO("hill bridge fill at " << peak.x << ", " << peak.y);
        // The soft end of a cut can still contribute a few millimetres.
        // Bound it by one encoded height step (7.8 mm across the 512 m span).
        CHECK(highest - bed < highway::kFieldHSpan / 65535.0f);
    }

    // ROADS BY ID AND CHAINAGE (highway.h RoadAt): every line has an id of its own, and the id answers as the line does
    {
        const std::vector<std::string> ids = highway::road_ids();
        std::set<std::string> seen;
        for (size_t li = 0; li < ids.size(); ++li) {
            INFO("line " << li << " id '" << ids[li] << "'");
            CHECK(!ids[li].empty());
            CHECK(ids[li].rfind("line/", 0) != 0);          // (a line nobody named)
            CHECK(seen.insert(ids[li]).second);
            CHECK(highway::road_line(ids[li]) == int(li));
            float s0 = 0, s1 = 0;
            REQUIRE(highway::road_range(ids[li], s0, s1));
            CHECK(highway::road_width(ids[li]) == highway::line_width(int(li)));
            CHECK(highway::road_points(ids[li]) == &highway::line_points(int(li)));
            glm::vec3 pa, pb; glm::vec2 da, db;
            const float s = 0.37f * s0 + 0.63f * s1;
            REQUIRE(highway::road_point(ids[li], s, pa, da));
            REQUIRE(highway::point_on(int(li), s, pb, db));
            CHECK(pa == pb);
            CHECK(da == db);
        }
        const char* ramps[4] = { "interchange/r1", "interchange/r2", "interchange/r4", "interchange/r3" };
        for (int r = 0; r < 4; ++r) CHECK(highway::road_line(ramps[r]) == highway::ramp_line(r));
        CHECK(highway::road_line("quarry/haul") == highway::quarry_road_line());
        CHECK(highway::road_line("hill_track") == highway::hill_track_line());
        CHECK(highway::road_line("track/pit") == highway::track_pit_line());
        int loop = -1, access = -1; highway::track_lines(loop, access);
        CHECK(highway::road_line("track/loop") == loop);
        CHECK(highway::road_line("track/access") == access);
        // (road_nearest is nearest() as (id, chainage))
        const std::vector<glm::vec3>& C = highway::line_points(highway::road_line("course"));
        for (size_t i = 0; i < C.size(); i += 101) {
            highway::RoadAt at; float d, h, s; int l = -1;
            REQUIRE(highway::road_nearest(C[i].x + 2.0f, C[i].z, 64.0f, at));
            REQUIRE(highway::nearest(C[i].x + 2.0f, C[i].z, 64.0f, d, h, s, l));
            CHECK(at.id == ids[size_t(l)]);
            CHECK(at.s == s); CHECK(at.d == d); CHECK(at.h == h);
        }
    }

    // The two arms have different widths. Both halves must stop the highway markings
    // at the wider arm, while an isolated T keeps its normal centre line.
    {
        const int west = highway::road_line("mall/main"), east = highway::road_line("works_depot/access");
        REQUIRE(west >= 0);
        REQUIRE(east >= 0);
        std::vector<uint8_t> field, height;
        glm::vec4 bounds, records[4 * highway::kJnMax];
        REQUIRE(highway::bake({1472.f, 2023.f}, field, height, bounds, {}, records));
        int paired = 0, single = 0;
        const auto& mouths = highway::junctions();
        REQUIRE(mouths.size() <= size_t(highway::kJnMax));
        for (size_t i = 0; i < mouths.size(); ++i) {
            const auto& j = mouths[i];
            if (j.kind != highway::Junction::kSideMouth) continue;
            const float span = records[4*i + 3].w;
            if (j.line == west || j.line == east) {
                CHECK(std::abs(span - 5.5f) < .01f);
                CHECK(highway::distance(j.j.x + 6.7f * j.w.x, j.j.y + 6.7f * j.w.y) < highway::kPaved);
                ++paired;
            } else if (j.line == highway::tower_road_line()) {
                CHECK(span < 0.f);      // (no far lane line across its box: engine/gate_paint.h paints that one)
                ++single;
            }
        }
        CHECK(paired == 2);
        CHECK(single == 1);
    }

    // At Kestrel Court the signs sit over through and exit lanes. Check clearance
    // against the built road, including the slip lanes beside the main asphalt.
    {
        const auto* court = places::home().find("mall");
        REQUIRE(court != nullptr);
        const auto solids = res::read("asset:places/mall/junction.col");
        REQUIRE(solids.ok);
        std::istringstream lines{std::string(solids.text())};
        int overhead = 0, feet = 0;
        for (std::string line; std::getline(lines, line);) {
            glm::vec3 lo, hi;
            if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &lo.x, &lo.y, &lo.z, &hi.x, &hi.y, &hi.z) != 6) continue;
            const auto c = court->at + (lo + hi) * .5f;
            float d, h, s;
            REQUIRE(highway::nearest(c.x, c.z, 20.f, d, h, s));
            INFO(line);
            if (highway::distance(c.x, c.z) <= highway::kPaved + .5f) {
                CHECK(court->at.y + lo.y > h + 5.4f);
                ++overhead;
            } else if (hi.y - lo.y > 4.f) {
                ++feet;
            }
        }
        CHECK(overhead > 0);
        CHECK(feet == 5);

        paint::File markings;
        std::string err;
        REQUIRE(paint::parse(res::read("asset:places/mall/mall.paint").text(), markings, &err));
        int exits = 0;
        for (const auto& item : markings.items) {
            if (item.kind != paint::Kind::kText || item.text != "EXIT") continue;
            const auto c = court->at + item.pts.at(0);
            float d, h, s;
            int id;
            REQUIRE(highway::nearest(c.x, c.z, 16.f, d, h, s, id));
            CHECK(highway::slip_lane_at(c.x, c.z, .55f));
            glm::vec3 p;
            glm::vec2 t;
            REQUIRE(highway::point_on(id, s, p, t));
            const glm::vec2 forward(std::sin(item.yaw), -std::cos(item.yaw));
            CHECK(glm::dot(glm::vec2(c.x-p.x, c.z-p.z), glm::vec2(-forward.y, forward.x)) > 3.75f);
            ++exits;
        }
        CHECK(exits == 3);
    }

    // THE INTERCHANGE'S PAINT (engine/road_paint.h): what vibe_roadbake writes as levels/city/world/home.paint parses with the
    // engine's own parser (engine/paint.h), has both edge lines of every ramp and a gore at least where each ramp leaves
    // or joins a road, its polygons within one atlas layer; the shipped file, when there is one, is today's.
    {
        highway::roadnet::PaintStats ps;
        const std::string text = highway::roadnet::paint_text(&ps);
        paint::File pf;
        std::string err;
        if (!paint::parse(text, pf, &err)) FAIL("home.paint does not parse: " << err);
        CHECK(ps.ramps == 4);
        CHECK(ps.edge_lines >= 8);
        CHECK(ps.gores >= 4);
        // (a gore's chevrons: a V each, both arms 45 degrees off the way, as long as each other or nearly - its point on the middle line)
        int vees = 0;
        for (const paint::Item& it : pf.items) {
            CHECK(it.kind != paint::Kind::kHatch);
            if (it.kind != paint::Kind::kPolyline || it.pts.size() != 3 || it.width != 0.30f) continue;
            const glm::vec2 a(it.pts[0].x - it.pts[1].x, it.pts[0].z - it.pts[1].z), b(it.pts[2].x - it.pts[1].x, it.pts[2].z - it.pts[1].z);
            CHECK(std::abs(glm::dot(glm::normalize(a), glm::normalize(b))) < 0.01f);
            CHECK(glm::length(a) < 1.6f * glm::length(b));
            CHECK(glm::length(b) < 1.6f * glm::length(a));
            ++vees;
        }
        CHECK(vees == ps.chevrons);
        CHECK(vees >= 3 * ps.gores);
        CHECK(ps.tapers >= 5);                 // (the slip lanes' ends: their outer line runs out from the road's - engine/ramp_taper.h)
        // (every slip lane the junction check finds has its taper in the paint)
        { int slips = 0; for (const highway::junction_check::Arm& a : highway::junction_check::measure(kWl)) slips += a.slip ? 1 : 0; CHECK(slips == ps.tapers); }
        std::vector<paint::Decal> boxes; std::vector<paint::Tile> tiles;
        paint::bake(pf, boxes, tiles);
        CHECK(!boxes.empty());
        const res::Blob shipped_paint = res::read(highway::roadnet::kPaintFile);
        if (shipped_paint.ok) { INFO("levels/city/world/home.paint is not today's: run vibe_roadbake from the project root"); CHECK(shipped_paint.text() == text); }
    }

    // a bake for another water level, or a damaged one, is refused and changes nothing
    highway::roadnet::reset();
    CHECK_FALSE(highway::roadnet::load(file, kWl + 1.0f, &why));
    std::vector<uint8_t> bad = file;
    bad[bad.size() / 2] ^= 0x10;
    CHECK_FALSE(highway::roadnet::load(bad, kWl, &why));
    CHECK_FALSE(highway::ready());

    // THE SHIPPED FILE: when it claims today's inputs it must be today's search (else the game would draw a road the
    // builder no longer makes). When its inputs are not today's the game searches (a slower start, the right roads):
    // a warning here, not a failure - `vibe_roadbake` writes it again.
    const std::vector<uint8_t> shipped = read_file(res::where(highway::roadnet::kFile));
    if (highway::roadnet::load(shipped, kWl, &why)) {
        INFO("levels/city/world/home.roadnet claims today's inputs but is not today's search: the builder changed without "
             "kBuilderVersion being bumped. Run vibe_roadbake from the project root (build_<name>/vibe_roadbake.exe).");
        { const std::string sh = highway::roadnet::state(); size_t i = 0; while (i < sh.size() && i < searched.size() && sh[i] == searched[i]) ++i; INFO("first difference at byte " << i << " of " << sh.size() << " / " << searched.size()); CHECK(sh == searched); }
    } else {
        WARN("levels/city/world/home.roadnet is not used by the game now (" << why << "): run vibe_roadbake from the project root");
    }
    highway::roadnet::reset();
}

TEST_CASE("roadbake: the signature moves with the water level and the hooks, and every hook of the builder is in it", "[roadbake]") {
    const uint64_t a = highway::roadnet::inputs(kWl);
    CHECK(highway::roadnet::inputs(kWl) == a);
    CHECK(highway::roadnet::inputs(kWl + 0.1f) != a);
    const char* hook = highway::roadnet::hooks().front();
    REQUIRE(std::getenv(hook) == nullptr);
    _putenv_s(hook, "1");
    CHECK(highway::roadnet::inputs(kWl) != a);
    _putenv_s(hook, "");
    CHECK(highway::roadnet::inputs(kWl) == a);

    // every getenv of the builder's files is a hook of the signature (or one of the few named here that build does not read)
    std::stringstream ss;
    for (const char* file : { "/src/engine/highway.cpp", "/levels/city/code/city_roads.cpp" }) { std::ifstream f(std::string(VIBE_SOURCE_DIR) + file, std::ios::binary); REQUIRE(f); ss << f.rdbuf(); }
    const std::string src = ss.str();
    const std::set<std::string> not_build = { "VIBE_OLD_BRIDGE_ENDS", "VIBE_ROAD_BAKE", "VIBE_ROAD_BAKE_VERIFY" };
    std::set<std::string> listed;
    for (const char* h : highway::roadnet::hooks()) listed.insert(h);
    const std::regex re("getenv\\(\"(VIBE_[A-Z0-9_]+)\"\\)");
    int n = 0;
    for (auto it = std::sregex_iterator(src.begin(), src.end(), re); it != std::sregex_iterator(); ++it) {
        const std::string name = (*it)[1].str();
        ++n;
        if (not_build.count(name)) continue;
        INFO("highway.cpp reads " << name << ": add it to kBakeHooks (highway.cpp) - it changes what build() makes");
        CHECK(listed.count(name) == 1);
    }
    CHECK(n > 20);
}

// A car on a dirt track's bridge threw up dust (2026-12-26): the deck is not earth, the track before and after it is.
TEST_CASE("A bridge's deck is never dirt, also on a dirt track", "[roadbake][bridge_dirt]") {
    REQUIRE(highway::roadnet::load(read_file(VIBE_SOURCE_DIR "/levels/city/world/home.roadnet"), kWl));
    int decks = 0, earth = 0;
    for (int line = 0; line < highway::line_count(); ++line)
        for (const glm::vec3& p : highway::line_points(line)) {
            float h = 0.0f;
            if (highway::deck(p.x, p.z, h)) { ++decks; CHECK_FALSE(highway::on_dirt(p.x, p.z)); }
            else if (highway::on_dirt(p.x, p.z)) ++earth;
        }
    CHECK(decks > 50);
    CHECK(earth > 50);
}
