// THE ROAD NETWORK AS A FILE (engine/highway_roadnet.h; docs/ARCHITECTURE.md "Highways as data: the bake").
// The game reads assets/world/home.roadnet instead of searching the roads at every start. These hold the bake to the
// search: a searched network written and read back is the same state bit for bit and answers every query alike; the
// shipped file, when it claims today's inputs, IS today's search; the signature moves with what the roads are made of.
#include <catch2/catch_test_macros.hpp>

#include "engine/highway.h"
#include "engine/highway_roadnet.h"
#include "engine/northbank.h"
#include "engine/northbank_rails.h"
#include "engine/northbank_parking.h"
#include "engine/road_paint.h"
#include "engine/terrain.h"
#include "engine/paint.h"
#include "engine/junction_check.h"
#include "engine/resource.h"
#include "engine/water_course.h"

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
    std::ifstream file(VIBE_SOURCE_DIR "/assets/places/northbank/circuit.col");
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
        }
    }

    // Check both sides of each gravel bed against the close relief that
    // raises loose field stones. Width class 250 identifies the circuit
    // in the renderer's 8-bit road field.
    REQUIRE(std::lround(highway::road_width("northbank/loop")*255.f)==250);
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
TEST_CASE("Northbank guard rail contacts follow the steel through turns and after a strike", "[roadbake][break]") {
    northbank::Rails rails;
    const glm::vec3 origin(680,60,-3600);
    std::ifstream file(VIBE_SOURCE_DIR "/assets/places/northbank/circuit.col");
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

    // THE INTERCHANGE'S PAINT (engine/road_paint.h): what vibe_roadbake writes as assets/world/home.paint parses with the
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
        int polys = 0;
        for (const paint::Item& it : pf.items) polys += (it.kind == paint::Kind::kFill || it.kind == paint::Kind::kHatch) ? 1 : 0;
        CHECK(polys == 2 * ps.gores);          // (a gore: two mirrored hatched halves - chevrons)
        CHECK(ps.tapers >= 5);                 // (the slip lanes' ends: their outer line runs out from the road's - engine/ramp_taper.h)
        for (const paint::Item& it : pf.items) if (it.kind == paint::Kind::kHatch) CHECK(it.has_anchor);
        CHECK(polys <= 64);
        // (every slip lane the junction check finds has its taper in the paint)
        { int slips = 0; for (const highway::junction_check::Arm& a : highway::junction_check::measure(kWl)) slips += a.slip ? 1 : 0; CHECK(slips == ps.tapers); }
        std::vector<paint::Decal> boxes; std::vector<paint::Tile> tiles;
        paint::bake(pf, boxes, tiles);
        CHECK(!boxes.empty());
        const res::Blob shipped_paint = res::read(highway::roadnet::kPaintFile);
        if (shipped_paint.ok) { INFO("assets/world/home.paint is not today's: run vibe_roadbake from the project root"); CHECK(shipped_paint.text() == text); }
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
        INFO("assets/world/home.roadnet claims today's inputs but is not today's search: the builder changed without "
             "kBuilderVersion being bumped. Run vibe_roadbake from the project root (build_<name>/vibe_roadbake.exe).");
        { const std::string sh = highway::roadnet::state(); size_t i = 0; while (i < sh.size() && i < searched.size() && sh[i] == searched[i]) ++i; INFO("first difference at byte " << i << " of " << sh.size() << " / " << searched.size()); CHECK(sh == searched); }
    } else {
        WARN("assets/world/home.roadnet is not used by the game now (" << why << "): run vibe_roadbake from the project root");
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

    // every getenv of the builder's file is a hook of the signature (or one of the few named here that build does not read)
    std::ifstream f(VIBE_SOURCE_DIR "/src/engine/highway.cpp", std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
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
