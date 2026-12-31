#pragma once
// Water that stands above the sea: a COURSE is a polyline with a water-surface height at every
// point (falling downstream, in steps where the ground is steep), and a channel carved into the
// world formula under that surface. The stream from the hillside east of the castle is one
// (built once from the ground it runs over). The GPU twin is shaders/water_course.glsl: the
// points go to it through the scene block (stream_pts / stream_box / stream_info), so both sides
// read the same numbers.
//
// Along a segment from point k to k + 1 the surface is level and drops at its lower end when the
// drop is more than kFallDrop (a step: a small fall, with a pool above it), or runs evenly
// otherwise (a run / rapid). The reference game's speed rule: S = 0.75 + 3 |tangent . down| m/s.
#include <glm/glm.hpp>
#include <functional>
#include <string>
#include <vector>

namespace vibe::wc {

constexpr int   kMaxPts = 1024;          // points of all the courses in the scene block (keep: scene_ubo.glsl stream_pts)
constexpr int   kMaxCoursePts = 128;    // points of one searched course (a `river` gives its own: as many as fit)
constexpr int   kMaxCourses = 8;        // courses in the scene block (scene_ubo.glsl stream_course / stream_crange / stream_cdepth)
constexpr int   kMaxBoxes = 128;        // boxes in the scene block (stream_box)
constexpr int   kSegsPerBox = 8;        // segments per bounding box (a box never holds two courses)
constexpr float kFallDrop = 0.35f;      // m: a larger drop between two points is a step
constexpr float kBoxPad = 40.0f;        // m round each box: as far as the carve reaches
constexpr float kStreamSeg = 8.0f;      // metres a segment stands for in the patterns' frame of a searched course (At.fx, water_course.glsl)

// One course among the points of a Course: its points first .. last, its boxes box0 .. box0 + nbox - 1
// (box j holds its segments first + 8 j .. first + 8 j + 7, up to last), its channel's depth at the
// spring and at the mouth, and the union of its boxes (bb: min x, min z, max x, max z).
struct Run {
    int first = 0, last = 0, box0 = 0, nbox = 0;
    float reach = kBoxPad;              // how far from the line the ground is shaped (a river: more than kBoxPad - big())
    float seg_m = kStreamSeg;           // metres a segment, for the patterns' frame
    bool  big() const { return reach > kBoxPad + 0.5f; }      // a RIVER: bars and cut banks by its bends, broad levees, high sides (carve)
    // A COURSE'S SHAPE FOLLOWS ITS WIDTH (At::tight, broad): x, y its quiet half width at the spring and the mouth (0: it does not), z a
    // narrow passage below this share of it, w a gravel flat above that one. scene_ubo.glsl stream_shape, the same.
    glm::vec4 shape{ 0.0f };
    glm::vec2 pools{ 0.0f };            // POOLS AND LEDGES between these two of its points, counted from its first (At::pool; 0, 0: none). scene_ubo.glsl stream_pools
    float depth0 = 0.75f, depth1 = 1.8f;
    glm::vec4 bb{ -1e9f, -1e9f, 1e9f, 1e9f };
};

struct Course {
    std::vector<glm::vec4> pts;         // x, z, water surface, half width of the channel (every course's points, one course after the other)
    std::vector<glm::vec4> box;         // per kSegsPerBox segments of ONE course: min x, min z, max x, max z (padded)
    float depth0 = 0.75f, depth1 = 1.8f;   // the channel's depth under the surface, spring .. mouth, when `runs` is empty (2026-11-28: was 0.45 .. 1.3 - the owner: "a bit deeper, more water streaming through")
    bool  ok = false;
    std::vector<uint8_t> rocky;         // per point: 1 where blocks lie along both banks (the file's word `boulders`); empty: nowhere
    std::vector<Run> runs;              // the courses (levels/city/world/home.streams); empty: one course over all points and boxes
};

// A course as the level file gives it (levels/city/world/home.streams; parse_courses): its guide line,
// spring to mouth (the last point a little short of the big river: the course runs on into it), and
// how it is laid out. Lengths in metres.
struct CourseDef {
    std::string name;
    std::vector<glm::vec2> guide;
    float hw0 = 1.62f, hw1 = 4.68f;     // the channel's half width at the spring and at the mouth
    float depth0 = 0.75f, depth1 = 1.8f;
    float wander = 6.5f, wander_steep = 3.5f, wave = 10.5f;     // the bends: an S of `wander` m (+ wander_steep on steep ground); wave = its length / 2 pi
    float search = 20.0f;               // how far either side of the guide the hollow of the ground is sought
    int   points = 120;                 // how many points the course is cut into (4 m apart at least; at most kMaxCoursePts)
    int   falls = 2;                    // real falls (2 - 3 m) at most, only at a natural ledge
    // A RIVER (`river <name>`, 2026-12-24): every point given, x z level half width (< 0: a fall ends there) - no search.
    std::vector<glm::vec4> given;
    std::vector<uint8_t> rocky;         // (per given point: the word `boulders` behind it)
    glm::vec2 pools{ 0.0f };            // the line `pools <from> <to>`: Run::pools
    glm::vec2 shaped{ 0.0f };           // the line `shaped <half width at the first point> <at the last>`: Run::shape (a searched course: its `width`)
    float reach = kBoxPad;
};
// The level file's courses: `stream <name>` and under it `point <x> <z>` (two or more), `width <hw0> <hw1>`,
// `depth <d0> <d1>`, `wander <m> <m steep> <wave>`, `search <m>`, `points <n>`, `falls <n>`; `#` begins a
// comment. A line it cannot read is reported in *err (if given) and skipped.
std::vector<CourseDef> parse_courses(const std::string& text, std::string* err = nullptr);
// THE RIVERS ALONE (levels/city/world/home.streams `river`), from the file, without the ground: what the road builder asks
// before there is a world (highway.cpp: a road over a river gets a bridge). Same points as in stream().
const Course& rivers();
// The file's `river` blocks as text, for the road bake's signature ("" when there are none).
const std::string& rivers_text();

// The streams: laid out once by build_streams over the ground the game stands on (world.cpp,
// after a saved sculpt is loaded), each ending at the river's level; empty before that. All of
// them are packed into the one Course stream() returns, the first definition first.
// `level`: the water's level at a place (the river falls down its course: water_fx.cpp
// water_level_off) - a stream ends at the level where it meets the river; empty: water_level.
// `keep(x, z)`: true where a course stays as it is (a road, a trail, a building near by: no gravel flat or narrow passage there).
void build_streams(const std::vector<CourseDef>& defs, float water_level, const std::function<float(float, float)>& ground,
                   const std::function<float(float, float)>& level = {}, const std::function<bool(float, float)>& keep = {});
const Course& stream(float water_level);
// The course holding point k (one made up over everything when c.runs is empty).
Run run_of(const Course& c, int k);
// Whether the segment from point k to k + 1 lies inside one course (not from one course's mouth to
// the next one's spring).
bool joined(const Course& c, int k);

struct At {
    bool  on = false;                   // within the carve's reach of the course
    float dist = 1e9f;                  // m from the centre line
    float surf = 0.0f;                  // the water surface here (m)
    float half_w = 0.0f;                // the channel's half width here
    float depth = 0.0f;                 // its depth under the surface
    float slope = 0.0f;                 // the surface's fall per metre downstream (>= 0)
    float along = 0.0f;                 // metres down the course
    glm::vec2 dir{ 1.0f, 0.0f };        // the way it flows
    float lat = 0.0f;                   // m across from the centre line (left of the flow > 0)
    float seg = 0.0f;                   // which segment and how far along it (k + u)
    float relief = 1.0f;                // fraction of wave displacement on the blended surface
    float foot = 0.0f;                  // 0..1: in the boiling pool at the foot of a step
    float drop = 0.0f;                  // the height of the step this segment ends in (0: a run)
    float sslope = 0.0f;                // the runs' slope smoothed across the points (water_course.glsl WcAt.sslope)
    float seam = 1e9f;                  // how far (in the reach key) the next segment's region begins (two reaches side by side)
    float surf1 = 0.0f, surf2 = 0.0f;   // this segment's own surface and that one's, before the blend (carve: the bank between them)
    glm::vec2 fdir{ 1.0f, 0.0f };       // the way it flows, smooth across the segments' joints (water_course.glsl WcAt.fdir)
    float fx = 0.0f, fy = 0.0f;         // m along (seg_m a segment) and across, smooth across the joints (WcAt.fx, fy)
    int   first = 0, last = 0;          // the points of the course this is on (its mouth: pts[last])
    float reach = kBoxPad;              // its course's Run::reach
    float bend = 0.0f;                  // a river's bend here, -1 .. 1 (> 0: it turns toward +lat, the inside of the bend is there)
    float ramp = 0.0f;                  // a river's valley level: the points' levels a point upstream, evenly between them - never under surf, no step at a fall
    float sseg = 0.0f;                  // a river's seg, blended over the segments whose regions meet here (as ramp and bend are): no step in the valley's side where they do
    float open = 1.0f;                  // 0 on the line where another reach's valley meets this one's, 1 from 25 m off it (its spurs and its bend's shape fade out toward it)
    float bank = 0.0f;                  // a brook's half width at the bed on this side (the banks wander), blended where segments meet as surf is
    float key = 0.0f;                   // m past the reach the water can have (< 0: within it) - the measure the segments are chosen by
    bool  big = false;
    // A COURSE'S SHAPE FOLLOWS ITS WIDTH (2026-12-31, the owner: "we need variations"; Run::shape; a river's widths: tools/dev/river_reaches.pl,
    // a brook's: lay_course):
    float tight = 0.0f;                 // 1 in a narrow passage: deep, quick water between walls of rock as high as the land stands there
    float rocky = 0.0f;                 // 1 where blocks lie along both banks (Course::rocky)
    float broad = 0.0f;                 // 1 on a gravel flat: shallow threads of water round low bars of stones, in the middle as at the sides
    // POOLS AND LEDGES (2026-12-31, after the owner's picture of a river under a mountain): level, dark pools one behind the other, each held by a
    // low sill of rock right across the river with one gap the water goes down through (a `fall` of less than a metre in the file); low
    // tables of rock with grass on them, as islands and as points of the banks; no gravel.
    float pool = 0.0f;
};
At at(const Course& c, glm::vec2 wp);
// How far from the centre line the stream's water can reach at A (its bank's foot + the bank up
// to the surface + a margin; water_course.glsl wc_wet_reach). The water's own edge is where the
// carved ground rises out of it, inside this.
float wet_reach(const At& A);
// The current's speed (m/s) at A, as the water shader draws it (water_course.glsl / the stream's
// block in terrain_rm_main_water.glsl).
// The lip of the fall that segment k ends in, `lat` m across: where its face begins (a, m along the segment) and how long it is (fl).
void lip_at(const Course& c, int k, float lat, float& a, float& fl);
// The point `past` metres down from that lip, `lat` m across (in a bend the lip runs along the joint's bisector, not straight across).
glm::vec2 lip_point(const Course& c, int k, float lat, float past = 0.0f);
// How far (m) the water has sunk under its level above that fall where it goes over, `lat` m across: the notches in its edge.
float lip_sag(const Course& c, int k, float lat);
constexpr float kRiverPace = 1.15f;      // m/s: a RIVER's current on the level (a brook's 0.75; terrain_rm_main_water.glsl, the same)
float flow_speed(const At& A);
// Whether wp lies on one of a river's gravel islands, `over` metres or more over the water.
bool river_island(const Course& c, glm::vec2 wp, float over);
// How far course R is a narrow passage (x) and a gravel flat (y), 0 .. 1, at `seg` (points, whole and part) where it is `hw` half wide and
// `over` m above its mouth; and whether a narrow passage lies within r of wp.
glm::vec2 shape_of(const Run& R, float seg, float hw, float over);
bool narrow_near(const Course& c, glm::vec2 wp, float r);
// Whether wp lies on the bedrock that stands in a river's falls (nothing grows there but moss).
bool river_bedrock(const Course& c, glm::vec2 wp);
// The humps of bedrock across the fall segment k ends in (none: 0): middle, the way the water runs, half width, half length,
// their tops' height. rock_formations.cpp builds them up of blocks.
struct Crag { glm::vec2 p{0.0f}, d{1.0f, 0.0f}; float rx = 0.0f, ra = 0.0f, top = 0.0f; };
int river_crags(const Course& c, int k, Crag out[4]);

// The ground height h at wp with the course's channel cut into it (h itself away from it).
float carve(const Course& c, float h, glm::vec2 wp);
// Clear the sampled bed below steep drops after carving. Returns the number of adjustments.
int clear_fall_beds(const Course& st, std::vector<float>& heights, int stride, glm::vec2 origin, float cell);
// The same for the stream, safe to call from inside the ground formula (returns h while the
// stream itself is being laid out from that formula).
float carve_stream(float h, glm::vec2 wp, float water_level);
// The stream's water surface at wp if wp is within its wet reach (wet_reach), else -1e9 (where
// the ground stands above it there is no water: water_at compares). And its current (m/s) there.
float stream_surface(glm::vec2 wp, float water_level);
glm::vec2 stream_flow(glm::vec2 wp, float water_level);
// 1D value noise (the GPU twin wc_n1 has the same bits).
float n1(float x);

// The point `along` metres down the course, `side` metres across it (left of the flow > 0), and
// the water's surface there (the test hook VIBE_TEST_AT_STREAM). False on an empty course.
bool point_along(const Course& c, float along, float side, glm::vec2& p, float& surf, int course = 0);
// Distance (m) from the stream's water edge: negative in the water. 1e9 far away.
float stream_distance(glm::vec2 wp, float water_level);
// The same less the room the blocks along a rocky stretch take up (up to 8 m beside a river): how far a tree stands from them.
float stream_room(glm::vec2 wp, float water_level);

}  // namespace vibe::wc
