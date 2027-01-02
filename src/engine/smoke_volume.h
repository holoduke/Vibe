// THE SMOKE VOLUME round a smoking car, as the rest of the game sees it (vk_engine/smoke_volume.cpp
// runs it on the GPU, shaders/smoke_fluid.comp is the simulation's passes, shaders/smoke_march.frag
// draws it; car_smoke.cpp fills `inputs()` every frame). Plain data and the rules that can be said
// without a GPU - where the grid lies, when the simulation steps, how the volume fades towards its
// faces, what a spinning tyre does to the air at its tread - so that they can be tested
// (tests/test_car_smoke.cpp, tag [smoke]).
//
// Third round, 2026-12-04: the grid is no longer only the air that carries particles. It holds the
// smoke itself (a density per cell) and is drawn as a volume; the particles take over where the
// grid ends. docs/ARCHITECTURE.md "Car smoke, third round".
#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace vibe::smokevol {

constexpr int   kNX = 128, kNY = 48, kNZ = 128;
constexpr float kCell = 0.1f;                 // metres (12.8 x 4.8 x 12.8 m)
constexpr int   kLightDiv = 2;                // the light volume: one cell for 2 x 2 x 2 of the grid's
constexpr int   kMaxSources = 16;             // places smoke comes off: wheels of ANY car in the grids (fifth round: it was 4, one car's)
constexpr int   kMaxWheels = 8;               // ... of which the first so many are also solid, turning wheels in the finest grid (two cars)
constexpr int   kMaxBoxes = 4;                // car bodies in the grids: solid, and they carry the air along (a passing car drags the smoke)
constexpr int   kMaxLamps = 4;                // small lamps that light the smoke (tail, brake, an afterfire)
constexpr float kStep = 1.0f / 60.0f;         // the simulation's own step (s)
constexpr int   kMaxSteps = 2;                // ... at most this many a frame
constexpr float kFadeSide = 1.3f;             // metres from a side face over which the volume fades out
constexpr float kFadeTop = 1.0f;              // ... from the top face
// THE OUTER GRID (fourth round, 2026-12-04): the same number of cells, each four of the inner's each way
// (51.2 x 19.2 x 51.2 m). The inner grid is the smoke at the wheels; the outer one is the CLOUD - what
// has left the inner grid goes on in it, rises, rolls and hangs. Where the inner grid lies the outer
// one is not simulated but TOLD (each cell the mean of the inner's 4 x 4 x 4), so what crosses the inner
// grid's faces is the same smoke on both sides; the inner grid's inflow at its faces is the outer's air.
constexpr int   kOuterMul = 4;
constexpr float kCellOuter = kCell * float(kOuterMul);
constexpr float kOuterFadeSide = 5.0f;        // metres from the outer grid's side faces over which it fades out (the particles show there)
constexpr float kOuterFadeTop = 3.0f;
constexpr float kOuterUnder = 3.2f;           // the outer grid's bottom lies this far under the road at the car (land that falls away)
// THE CASCADE (fifth round, 2026-12-04): THREE grids of the same cells, each four times the one inside it -
// 0.1 m (12.8 m: the wheels), 0.4 m (51 m: the cloud), 1.6 m (205 x 77 x 205 m: THE FIELD - what hangs over a
// place, a trail behind a car that smokes as it drives, other cars' smoke). Level l's cell is kCell x 4^l. A
// coarser level is TOLD by the finer one where that lies; a finer level's inflow is the coarser one's air.
constexpr int   kLevels = 3;
constexpr float kCellField = kCellOuter * float(kOuterMul);
constexpr float kFieldFadeSide = 16.0f;       // metres from the field's side faces over which the smoke fades to nothing
constexpr float kFieldFadeTop = 8.0f;
constexpr float kFieldUnder = 12.8f;          // the field's bottom lies this far under the road at the car
inline float cell_of(int level) { return level <= 0 ? kCell : level == 1 ? kCellOuter : kCellField; }
inline float fade_side_of(int level) { return level <= 0 ? kFadeSide : level == 1 ? kOuterFadeSide : kFieldFadeSide; }
inline float fade_top_of(int level) { return level <= 0 ? kFadeTop : level == 1 ? kOuterFadeTop : kFieldFadeTop; }
// THE GROUND UNDER THE GRIDS: heights on a lattice of kFloorCell fixed in the world, kFloorN x kFloorN of
// them under the outer grid (which therefore moves in steps of kFloorCell along the ground).
constexpr int   kFloorN = 32;
constexpr float kFloorCell = 1.6f;
constexpr float kFloorCellField = kFloorCell * float(kOuterMul);     // the field's own ground lattice (32 x 32 at 6.4 m)

// WHAT A SOURCE GIVES OFF (2026-12-04, "one fluid for all car smoke"): the tyres' burnt rubber, a damaged ENGINE's smoke
// (from under the bonnet: hot, so it climbs; pale steam and oil smoke while the damage is light, black soot when the engine
// is nearly gone) and the DUST a wheel throws off unmade ground (no heat, heavier than air: it settles, hangs low and is
// gone sooner). All three go into the same grids; each grid carries, per cell, how much of its smoke is dust and how much
// soot (a picture of its own, premultiplied by the density: smoke_fluid.comp `s_t0`), and the march colours it by that.
// (2026-12-07: FLAME - a fire's burning gas is the same fluid: hot, emitting, it burns away within a fraction of a second into soot, and
//  its heat is what lifts the column. A cell carries its flame share as the third kind (t0.z); FlameTune, flame_left, flame_colour.)
enum Kind : int { KTyre = 0, KEngine = 1, KDust = 2, KFlame = 3 };

// A wheel that smokes: a solid cylinder that turns (the air at its tread goes with it), the place
// its smoke leaves the contact patch, and how much. (An engine's source is no wheel: a lump at the bonnet.)
struct Source {
    int       kind = KTyre;         // what it gives off (Kind)
    float     soot = 0.0f;          // an engine's smoke: the share of it that is black soot (0 pale grey steam / oil smoke .. 1 black)
    glm::vec3 centre{0.0f};         // the wheel's middle
    float     radius = 0.33f;
    glm::vec3 axle{1.0f, 0.0f, 0.0f};   // unit
    float     half_width = 0.12f;
    glm::vec3 car_vel{0.0f};        // the wheel's own travel (m/s)
    float     spin = 0.0f;          // rad/s about `axle` (right-handed)
    glm::vec3 patch{0.0f};          // where the smoke comes off
    float     smoke = 0.0f;         // how hard it smokes: the smoke MASS it gives off, 1 = a tyre well alight (car_smoke.h TyreOut::mass; a burnout at the limiter 2 and more)
    glm::vec3 throw_vel{0.0f};      // the air's velocity there (m/s)
    float     heat = 0.0f;
    glm::vec4 fire_flow{0.0f};      // burning vehicle only: vent-relative slip (m/s), strength
    glm::vec3 ground_n{0.0f};       // the ground's normal under it, for what is no car (a falling stone on a steep slope); 0: not said
};

// THE SOURCE BUDGET (2026-12-14; the owner: "very occasionally I still see the old sprite smoke with cars sliding"): kMaxSources
// places a frame. Before, a wheel past the 16th fell back to sprite particles - with several cars sliding on dirt the budget filled
// and the extra wheels smoked the old way. Now a full budget never gives sprites: the newcomer MERGES into a source of its kind of
// the same vehicle (the nearest) or any within kMergeReach; else it REPLACES the weakest source if it weighs more (weight: mass x
// priority - the driven car far ahead, then by nearness to the eye: source_weight); else it merges into the nearest of its kind
// within kMergeFar, else it is DROPPED (the weakest smoke in view, far off). car_smoke.cpp add_src applies it.
constexpr float kMergeReach = 1.5f, kMergeFar = 6.0f;
struct SlotView { const void* key = nullptr; int kind = KTyre; glm::vec3 patch{0.0f}; float weight = 0.0f; };
enum class Budget { Append, Merge, Replace, Drop };
struct BudgetPick { Budget act = Budget::Drop; int at = -1; };
inline float source_weight(float mass, bool driven, float eye_dist) { return mass * (driven ? 8.0f : 1.0f / (1.0f + eye_dist / 25.0f)); }
inline BudgetPick budget_pick(const SlotView* have, int n, int max_n, const SlotView& in) {
    if (n < max_n) return { Budget::Append, n };
    int best = -1; float bd = 1.0e9f;
    for (int i = 0; i < n; ++i) {
        if (have[i].kind != in.kind) continue;
        const float d = glm::distance(have[i].patch, in.patch);
        if ((have[i].key == in.key || d < kMergeReach) && d < bd) { bd = d; best = i; }
    }
    if (best >= 0) return { Budget::Merge, best };
    int weak = -1; float ww = in.weight;
    for (int i = 0; i < n; ++i) if (have[i].weight < ww) { ww = have[i].weight; weak = i; }
    if (weak >= 0) return { Budget::Replace, weak };
    for (int i = 0; i < n; ++i) {
        if (have[i].kind != in.kind) continue;
        const float d = glm::distance(have[i].patch, in.patch);
        if (d < kMergeFar && d < bd) { bd = d; best = i; }
    }
    return best >= 0 ? BudgetPick{ Budget::Merge, best } : BudgetPick{ Budget::Drop, -1 };
}
// b's smoke into a: the masses add, where it comes off and how it is thrown by their shares, the hotter heat
inline void merge_source(Source& a, const Source& b) {
    const float t = b.smoke / std::max(a.smoke + b.smoke, 1e-6f);
    a.patch += (b.patch - a.patch) * t; a.throw_vel += (b.throw_vel - a.throw_vel) * t;
    a.fire_flow += (b.fire_flow - a.fire_flow) * t;
    a.soot += (b.soot - a.soot) * t; a.heat = std::max(a.heat, b.heat); a.smoke += b.smoke;
}

struct Lamp { glm::vec3 pos{0.0f}; float reach = 3.0f; glm::vec3 color{0.0f}; glm::vec3 dir{0.0f}; };      // dir: the way it shines (0: all ways)
// A car's body in the grids: a box that is solid and carries the air inside it along at its own speed.
// (eighth round: `half.x` is the BODY's width - from the arches up the smoke cannot be inside the panels, where it was hidden
//  and the body showed as orange patches through the cloud -; `inner` the half width in its lowest kBoxSill metres, between
//  the wheels: the tyres and their arches stay outside the box. 0: half.x all the way down.)
constexpr float kBoxSill = 0.32f;
// `spin`: its turning (rad/s about the world's up; 2026-12-08): the air inside goes with the body as a turning body's does -
//  vel + spin x (p - c) (body_velocity) -, so a car going round in a doughnut stirs the smoke round with it.
struct Box { glm::vec3 c{0.0f}, x{1.0f, 0.0f, 0.0f}, z{0.0f, 0.0f, 1.0f}, half{1.0f}, vel{0.0f}; float inner = 0.0f; float spin = 0.0f; float bonnet_drop = 0.0f; };
// Vehicle forward is -Z. The smoke box stores +Z, since cross(Z,X) is up.
// A burning engine vents above its bonnet, below the roof of the cabin.
inline float bonnet_drop(const Box& box,float bonnet_y) {
    return std::clamp(0.35f+2.0f*box.half.y-bonnet_y,0.f,1.8f*box.half.y);
}
// The body's velocity at p (smoke_fluid.comp box_velocity: keep in step).
inline glm::vec3 body_velocity(const Box& b, glm::vec3 p) { const glm::vec3 d = p - b.c; return b.vel + glm::vec3(b.spin * d.z, 0.0f, -b.spin * d.x); }
// A body's turning from its forward axis now and a frame ago (rad/s about the world's up, right-handed: the sign body_velocity takes).
inline float yaw_rate(glm::vec3 fwd_prev, glm::vec3 fwd_now, float dt) {
    if (dt <= 0.0f) return 0.0f;
    const float a = std::atan2(fwd_prev.z * fwd_now.x - fwd_prev.x * fwd_now.z, fwd_prev.x * fwd_now.x + fwd_prev.z * fwd_now.z);
    return a / dt;
}
inline float body_roof(const Box& b, float z) {
    return b.half.y - b.bonnet_drop * glm::smoothstep(.20f, .43f, -z / std::max(b.half.z, .1f));
}
// A crushed panel may move a vent inside the solid proxy. Span at least
// one cell outside that surface so solid_cell cannot erase the source.
inline glm::vec3 fire_vent(const Box& b, glm::vec3 p, bool window) {
    const glm::vec3 d = p - b.c;
    const float z = glm::dot(d, b.z);
    if (std::abs(z) >= b.half.z) return p;
    if (window) {
        const float side = glm::dot(d, b.x);
        return p + b.x * std::copysign(std::max(b.half.x + kCell - std::abs(side), 0.f), side);
    }
    const glm::vec3 up = glm::cross(b.z, b.x);
    return p + up * std::max(body_roof(b, z) + kCell - glm::dot(d, up), 0.f);
}
// whether p is inside a car's body box (smoke_fluid.comp in_box, the finest grid: keep in step)
inline bool in_body(const Box& b, glm::vec3 p) {
    const glm::vec3 d = p - b.c, y = glm::cross(b.z, b.x);
    const float h = glm::dot(d, y);
    const float hw = h < -b.half.y + kBoxSill && b.inner > 0.0f ? b.inner : b.half.x;
    const float z=glm::dot(d,b.z);
    const float roof = body_roof(b, z);
    return std::abs(glm::dot(d,b.x))<hw && std::abs(z)<b.half.z && h> -b.half.y && h<roof;
}

// THE GROUND'S HEIGHTS under the outer grid, kept from frame to frame: the height at the lattice point
// (ix, iz) - the world place ((ix + 0.5) kFloorCell, (iz + 0.5) kFloorCell) - is asked for once and
// stays while that point is under the grid. A store of kFloorN x kFloorN that wraps round: the grid's
// footprint is exactly that many points, so each has its own slot.
struct FloorMap {
    int   kx[kFloorN * kFloorN], kz[kFloorN * kFloorN];
    float h[kFloorN * kFloorN];
    bool  has[kFloorN * kFloorN];
    float cell = kFloorCell;        // the lattice's spacing (the field's map: kFloorCellField)
    FloorMap() { clear(); }
    explicit FloorMap(float c) : cell(c) { clear(); }
    void clear() { for (bool& b : has) b = false; }
    static int slot(int ix, int iz) { return (((iz % kFloorN) + kFloorN) % kFloorN) * kFloorN + (((ix % kFloorN) + kFloorN) % kFloorN); }
    static glm::vec2 place(int ix, int iz, float c = kFloorCell) { return glm::vec2((float(ix) + 0.5f) * c, (float(iz) + 0.5f) * c); }
    // Drop only samples in a changed patch. Wrapped slots may belong to a different part of the world.
    void invalidate(glm::vec2 centre, float radius) {
        const glm::ivec2 lo(glm::floor((centre - radius) / cell)), hi(glm::floor((centre + radius) / cell));
        for (int iz = lo.y; iz <= hi.y; ++iz)
            for (int ix = lo.x; ix <= hi.x; ++ix) {
                const int s = slot(ix, iz);
                if (has[s] && kx[s] == ix && kz[s] == iz) has[s] = false;
            }
    }
    bool get(int ix, int iz, float& out) const {
        const int s = slot(ix, iz);
        if (!has[s] || kx[s] != ix || kz[s] != iz) return false;
        out = h[s];
        return true;
    }
    void put(int ix, int iz, float v) { const int s = slot(ix, iz); kx[s] = ix; kz[s] = iz; h[s] = v; has[s] = true; }
    // The footprint whose first lattice point is (x0, z0): at most `budget` of its points that are not
    // known yet are asked for (`sample(x, z)` -> height), those nearest `by` (the car) first - in rings
    // round it. Returns how many are still unknown after that.
    template <class F> int fill(int x0, int z0, glm::vec2 by, int budget, F&& sample) {
        const int cx = glm::clamp(int(std::floor(by.x / cell)) - x0, 0, kFloorN - 1), cz = glm::clamp(int(std::floor(by.y / cell)) - z0, 0, kFloorN - 1);
        int missing = 0;
        for (int r = 0; r < kFloorN; ++r)
            for (int j = cz - r; j <= cz + r; ++j) {
                if (j < 0 || j >= kFloorN) continue;
                const bool edge = j == cz - r || j == cz + r;
                for (int i = cx - r; i <= cx + r; i += edge ? 1 : std::max(2 * r, 1)) {
                    if (i < 0 || i >= kFloorN) continue;
                    float v;
                    if (get(x0 + i, z0 + j, v)) continue;
                    if (budget > 0) { --budget; const glm::vec2 p = place(x0 + i, z0 + j, cell); put(x0 + i, z0 + j, sample(p.x, p.y)); }
                    else ++missing;
                }
            }
        return missing;
    }
};

// A NOZZLE'S JET (2026-12-23, the club's fog machines): a KEngine source with fire_flow.w = -1, `axle` the way it blows, `half_width` its speed at
// the mouth (m/s), `radius` the mouth's, fire_flow.x how far the head of the blast has come. smoke_fluid.comp is_jet: keep in step.
inline float jet_speed(float u0, float x) { return u0 * std::min(1.0f, 1.1f / std::max(x, 0.01f)); }
inline float jet_width(float r0, float x) { return r0 + 0.11f * std::max(x, 0.0f); }
inline float jet_head(float u0, float t) { const float t1 = 1.1f / std::max(u0, 0.1f); return t < t1 ? u0 * t : std::sqrt(1.21f + 2.2f * u0 * (t - t1)); }      // (dx/dt = jet_speed)
inline Source jet_source(glm::vec3 mouth, glm::vec3 way, float u0, float r0, float smoke, float head) {
    Source q; q.kind = KEngine; q.centre = q.patch = mouth; q.axle = way; q.half_width = u0; q.radius = r0; q.smoke = smoke; q.soot = 0.0f; q.heat = 0.0f;
    q.throw_vel = way * u0; q.fire_flow = glm::vec4(head, 0.0f, 0.0f, -1.0f); return q;
}

// SMOKE IN A ROOM (2026-12-22, the club's fog machines: levels/city/code/party_centre.cpp): no wind, no sun, no sky; the march is lit by these lamps.
constexpr int kRoomLamps = 20;
struct RoomLamp { glm::vec3 at{0.0f}; float reach = 12.0f; glm::vec3 dir{0.0f, -1.0f, 0.0f}; float cos_outer = 0.0f; glm::vec3 col{0.0f}; float cos_inner = 1.0f; };
struct Room { bool on = false; int n = 0; RoomLamp lamp[kRoomLamps]; glm::vec3 ambient{0.0f}; float haze = 0.0f, share = 1.0f; };      // haze: what hangs everywhere in the room (1/m); share: all of it, faded in and out

// A STEADY PLUME (2027-01-02, the rocket's cold vapour; the owner: "should be part of fluid dynamic physics", "only if cheap"). It stands in one
// place and blows evenly, so it has ONE grid, of the cloud's cells, for itself: a third of the memory and a fifth of the sums of a car's three.
struct SteadyPlume {
    bool  alone = false;                      // this is one
    bool  rest = false;                       // none of it can be seen: the grid stays as it is this frame (once it holds the whole plume)
    bool  slow = false;                       // far off: half the steps
    float linger = 1.0f;                      // its dilution, against tyre smoke's
    float weight = 0.0f;                      // cold: it sinks (per density, as Tune::lift lifts)
};
struct Inputs {
    Room      room;

    bool      on = false;                     // a car is smoking (or did within the last seconds)
    SteadyPlume plume;                        // what smokes is one steady plume (said anew every frame: smoke_volume.cpp takes it out)
    bool      volume = false;                 // the smoke itself is in the grid and drawn from it (else: the air only, for the particles)
    glm::vec3 focus{0.0f};                    // the middle of the grid's footprint
    glm::vec3 focus_outer{0.0f};              // ... and of the outer grid's
    glm::vec3 focus_field{0.0f};              // ... and of the field's
    FloorMap  floor;                          // the ground under the outer grid (car_smoke.cpp fills it, a few points a frame)
    FloorMap  floor_field{kFloorCellField};   // ... and under the field
    glm::vec3 car{0.0f};                      // the car's middle: near it the road is the car's own plane (floor_n, floor_d)
    float     floor_y = 0.0f;                 // the road under the car (the grid's bottom follows it)
    glm::vec3 floor_n{0.0f, 1.0f, 0.0f};      // the road's plane there: n . p = floor_d
    float     floor_d = 0.0f;
    std::vector<Box> boxes;                   // the bodies of the cars in the grids (at most kMaxBoxes: the smoking car's first)
    std::vector<Source> src;                  // (the first `wheels` of them are the nearest smoking car's own: solid, turning wheels in the finest grid)
    int       wheels = 0;
    std::vector<Lamp> lamps;
    glm::vec3 dust_col{0.0f};                 // the dust's albedo: the ground it came off (car_smoke.h ground_dust; 0: KindTune's)
};
Inputs& inputs();      // (the game's one: one_of_each.cpp)
// (what smoke_volume.cpp tells the particles: xyz the outer grid's corner, w 1 = the volume is drawn - a tyre-smoke particle of the smoking car hides inside it)
glm::vec4& outer_corner();
// (... and car_smoke.cpp: xyz the FIELD's corner, w 1 = it is live and drawn - smoke made inside it needs no particles at all)
glm::vec4& field_corner();
// WHEEL DUST FROM OUTSIDE car_smoke.cpp (2026-12-05: the quarry's lorries): a source of dust into the volume this frame, as a car's
// wheel gives it (car_smoke.h dust_step / dust_throw). False only where the volume does not take it (off, VIBE_DUST_SPRITES, outside
// the field): the caller then makes particles. A full budget is no reason any more (budget_pick). `key`: what it belongs to (one per
// vehicle). `half_width` / `spin` (< 0: rolling) of the wheel. Defined in vk_engine/car_smoke.cpp.
bool feed_dust(const void* key, glm::vec3 patch, glm::vec3 centre, glm::vec3 axle, float radius, glm::vec3 car_vel, glm::vec3 throw_vel, float mass, glm::vec3 color, float half_width = 0.12f, float spin = -1.0f, glm::vec3 ground_n = glm::vec3(0.0f));

inline glm::vec3 extent() { return glm::vec3(float(kNX), float(kNY), float(kNZ)) * kCell; }
// Limit fine-grid lighting and tighter ray steps to fires near that grid.
// A remote fire in the field must not cover the whole screen with its bound.
inline bool fine_flame(const Source& s, glm::vec3 origin) {
    if (s.kind != KFlame || s.smoke <= 0.0f) return false;
    const glm::vec3 d = s.patch - glm::clamp(s.patch, origin, origin + extent());
    const float reach = 2.0f * s.radius;
    return glm::dot(d, d) <= reach * reach;
}
inline glm::vec3 extent_outer() { return extent() * float(kOuterMul); }
inline glm::vec3 extent_field() { return extent_outer() * float(kOuterMul); }
inline glm::vec3 extent_of(int level) { return level <= 0 ? extent() : level == 1 ? extent_outer() : extent_field(); }

// The part of a picture of w x h pixels a box can be in, and `pad` more (x, y, width, height; nothing: width 0). The whole picture where the eye is
// at it or inside. (`vp` turns y over, as the engine's does: world_render.cpp.)
inline glm::ivec4 picture_rect(const glm::mat4& vp, glm::vec3 lo, glm::vec3 size, int w, int h, int pad) {
    glm::vec2 a(1e9f), b(-1e9f);
    for (int i = 0; i < 8; ++i) {
        const glm::vec4 c = vp * glm::vec4(lo + size * glm::vec3(float(i & 1), float((i >> 1) & 1), float(i >> 2)), 1.0f);
        if (c.w < 0.5f) return { 0, 0, w, h };
        const glm::vec2 q(c.x / c.w * 0.5f + 0.5f, c.y / c.w * 0.5f + 0.5f);
        a = glm::min(a, q); b = glm::max(b, q);
    }
    const auto at = [&](float v, int n, int p) { return std::clamp(int(std::floor(std::clamp(v, -1.0f, 2.0f) * float(n))) + p, 0, n); };
    const int x0 = at(a.x, w, -pad), x1 = at(b.x, w, pad + 1), y0 = at(a.y, h, -pad), y1 = at(b.y, h, pad + 1);
    return { x0, y0, x1 - x0, y1 - y0 };
}

// Cell (0,0,0)'s corner, in whole cells: the grid moves in steps so that the smoke in it stays where it
// is in the world - steps of FOUR cells (one cell of the outer grid: an outer cell is always exactly
// 4 x 4 x 4 inner ones). Three to six cells of it lie under the road (the floor is solid).
inline int floor_to(float v, float step) { return int(std::floor(v / step)); }
inline glm::ivec3 origin_cell(glm::vec3 focus, float floor_y) {
    return glm::ivec3(floor_to(focus.x, kCellOuter) - kNX / (2 * kOuterMul), floor_to(floor_y - 3.0f * kCell, kCellOuter), floor_to(focus.z, kCellOuter) - kNZ / (2 * kOuterMul)) * kOuterMul;
}
// The outer grid's corner in ITS cells: along the ground it moves in steps of the floor lattice.
inline glm::ivec3 origin_cell_outer(glm::vec3 focus, float floor_y) {
    const int per = int(kFloorCell / kCellOuter + 0.5f);
    return glm::ivec3((floor_to(focus.x, kFloorCell) - kFloorN / 2) * per, floor_to(floor_y - kOuterUnder, kCellOuter), (floor_to(focus.z, kFloorCell) - kFloorN / 2) * per);
}
inline glm::vec3 origin_world_outer(glm::ivec3 c) { return glm::vec3(c) * kCellOuter; }
// The field's corner in ITS cells: along the ground in steps of its own lattice (6.4 m = four of its cells), in
// height in whole cells - so one of its cells is always whole cells of the outer grid along the ground.
inline glm::ivec3 origin_cell_field(glm::vec3 focus, float floor_y) {
    const int per = int(kFloorCellField / kCellField + 0.5f);
    return glm::ivec3((floor_to(focus.x, kFloorCellField) - kFloorN / 2) * per, floor_to(floor_y - kFieldUnder, kCellField), (floor_to(focus.z, kFloorCellField) - kFloorN / 2) * per);
}
inline glm::vec3 origin_world_field(glm::ivec3 c) { return glm::vec3(c) * kCellField; }
inline glm::ivec2 floor_first_field(glm::ivec3 field_cell) { const int per = int(kFloorCellField / kCellField + 0.5f); return glm::ivec2(field_cell.x / per, field_cell.z / per); }
inline glm::vec3 origin_world_of(int level, glm::ivec3 c) { return glm::vec3(c) * cell_of(level); }
// (the first lattice point of the floor under an outer grid with that corner)
inline glm::ivec2 floor_first(glm::ivec3 outer_cell) { const int per = int(kFloorCell / kCellOuter + 0.5f); return glm::ivec2(outer_cell.x / per, outer_cell.z / per); }
inline glm::vec3 origin_world(glm::ivec3 c) { return glm::vec3(c) * kCell; }

// WHERE THE GRID LIES. It is not tied to the car: it wants to lie over the smoke. `want` is where the
// smoke is thought to be (a slow average of where it was made, pushed downwind); the grid's middle is
// that, but never so far from the car that a smoking wheel comes nearer than `margin` to a side face
// (the smoke is born inside, never at a face). So: standing, the grid reaches downwind; in a doughnut
// it stays over the ring; driving off, it trails behind the car as far as it can.
inline glm::vec3 focus_for(glm::vec3 want, glm::vec3 car, float reach /* the wheels' distance from the car's middle */, float margin = 2.2f, glm::vec3 e = extent()) {
    const float lim_x = std::max(0.5f * e.x - margin - reach, 0.0f), lim_z = std::max(0.5f * e.z - margin - reach, 0.0f);
    glm::vec3 f = want;
    f.x = car.x + glm::clamp(want.x - car.x, -lim_x, lim_x);
    f.z = car.z + glm::clamp(want.z - car.z, -lim_z, lim_z);
    return f;
}

// HOW MUCH OF THE SMOKE AT A PLACE IS THE VOLUME'S (1) AND HOW MUCH THE PARTICLES' (0): 1 inside,
// falling to 0 at the side faces and the top - the volume is drawn times this, a tyre-smoke particle
// times (1 - this), so there is no wall of smoke at a face. q: the place in the grid, 0..1 each way.
// (smoke_march.frag sv_fade and gpu_particles.frag: keep in step.)
// Since the outer grid: with e, fade_side, fade_top the INNER grid's this is the inner grid's share of the
// smoke against the outer grid's (and the share of an outer cell that is told by the inner grid:
// smoke_fluid.comp); with the outer grid's (outer_weight) it is the volume's share against the particles'.
inline float inside_weight(glm::vec3 q, glm::vec3 e = extent(), float fade_side = kFadeSide, float fade_top = kFadeTop) {
    if (q.x <= 0.0f || q.y <= 0.0f || q.z <= 0.0f || q.x >= 1.0f || q.y >= 1.0f || q.z >= 1.0f) return 0.0f;
    const float sx = std::min(q.x, 1.0f - q.x) * e.x / fade_side, sz = std::min(q.z, 1.0f - q.z) * e.z / fade_side;
    const float sy = (1.0f - q.y) * e.y / fade_top;
    const float t = glm::clamp(std::min(sx, std::min(sy, sz)), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float outer_weight(glm::vec3 q) { return inside_weight(q, extent_outer(), kOuterFadeSide, kOuterFadeTop); }
inline float field_weight(glm::vec3 q) { return inside_weight(q, extent_field(), kFieldFadeSide, kFieldFadeTop); }

// WHERE THE THREE GRIDS LIE (the allocation's rules; car_smoke.cpp feeds it every frame, tests [smoke]).
//   * the finest grid lies over the fresh smoke of the car it serves (`want`: a slow average of where that car's
//     smoke goes, pushed downwind), never so far that one of its smoking wheels is nearer than 2.2 m to a face;
//   * the cloud grid lies downwind of that (`want_outer`), the car at least 10 m inside it while it smokes;
//   * the field lies over everything: its middle follows the cloud grid's slowly (`want_field`), and is pulled
//     along only as far as needed for the cloud grid to stay `kFieldHold` inside it - so a car that smokes as it
//     drives lays its trail THROUGH a field that stands still for 60 m of travel and more, and the trail stays
//     where it was laid.
// `anchored`: a car is smoking now (else the finer grids stay with what they hold).
constexpr float kFieldHold = 38.0f;           // metres the cloud grid's box keeps from the field's side faces
struct Cascade { glm::vec3 focus[kLevels]; };
inline Cascade place_cascade(glm::vec3 want, glm::vec3 want_outer, glm::vec3 want_field, glm::vec3 car, float reach, bool anchored) {
    Cascade c;
    c.focus[0] = anchored ? focus_for(want, car, reach) : want;
    c.focus[1] = anchored ? focus_for(want_outer, car, reach, 10.0f, extent_outer()) : want_outer;
    // (the cloud grid's box, 25.6 m each way of its middle, stays kFieldHold inside the field's)
    c.focus[2] = focus_for(want_field, c.focus[1], 0.5f * extent_outer().x, kFieldHold, extent_field());
    return c;
}
// A place where the field holds and shows smoke (its share is over a half): smoke made there needs no particles.
inline bool in_field(glm::vec3 p, glm::vec4 corner) { return corner.w > 0.5f && field_weight((p - glm::vec3(corner)) / extent_field()) > 0.5f; }

// The field can still be over an earlier skid. A new source on the driven
// car is what moves it, so testing that wheel against last frame's field
// would lock it out until the old cloud expires.
inline bool wheel_uses_volume(bool enabled, bool driven, glm::vec3 patch, glm::vec4 field) {
    return enabled && (driven || field.w < 0.5f || in_field(patch, field));
}

// (2026-12-29, the owner: "smoke at dirt race is off for some cars") The field's cells are 1.6 m: what a moving car puts into them
// is laid over the car itself and hangs there in flat sheets. A car other than the driven one feeds the volume only where the
// cloud grid (0.4 m) holds it - 25 m round the served car -; beyond that its smoke and dust are puffs of its own.
inline bool in_outer(glm::vec3 p, glm::vec4 corner) { return corner.w > 0.5f && outer_weight((p - glm::vec3(corner)) / extent_outer()) > 0.5f; }
inline bool wheel_resolved(bool driven, glm::vec3 patch, glm::vec4 outer) { return driven || outer.w < 0.5f || in_outer(patch, outer); }

inline bool driven_wheel(const void* driver, const void* owner, const Source& s) {
    return driver && driver == owner && s.smoke > 0.0f && (s.kind == KTyre || s.kind == KDust);
}

// WHICH GRIDS STEP in a step of the finest clock: the cloud every second one, the field every fourth (their cells
// are 4 and 16 times as wide, their air as much slower). `n`: the count of steps so far.
inline bool level_steps(int level, unsigned n) { return level <= 0 ? true : level == 1 ? (n & 1u) == 1u : (n & 3u) == 3u; }

// A ball (centre p, radius r) that lies WHOLLY where outer_weight is 1: a tyre-smoke particle of the smoking car
// there is hidden altogether, so the particles' simulation does not list it for drawing (gpu_particles.glsl
// sv_hidden_whole: keep in step). `corner`: the outer grid's.
inline bool hidden_whole(glm::vec3 p, float r, glm::vec3 corner) {
    const glm::vec3 e = extent_outer();
    const glm::vec3 lo = corner + glm::vec3(kOuterFadeSide + r, r, kOuterFadeSide + r), hi = corner + e - glm::vec3(kOuterFadeSide + r, kOuterFadeTop + r, kOuterFadeSide + r);
    return p.x > lo.x && p.y > lo.y && p.z > lo.z && p.x < hi.x && p.y < hi.y && p.z < hi.z;
}

// THE GROUND AT A PLACE, as the grids take it (smoke_fluid.comp floor_hg: keep in step): the lattice's
// heights between its points, and within 4 m of the car the car's own plane (the lattice is too wide
// for the road's exact height at the tyres), going over to the lattice by 8 m. `h`: kFloorN x kFloorN
// heights, the first at the lattice point `first`.
inline float floor_height(const float* h, glm::ivec2 first, glm::vec2 xz, glm::vec3 car, glm::vec3 plane_n, float plane_d) {
    glm::vec2 g = xz / kFloorCell - 0.5f - glm::vec2(first);
    g = glm::clamp(g, glm::vec2(0.0f), glm::vec2(float(kFloorN - 1)));
    const glm::ivec2 b = glm::min(glm::ivec2(g), glm::ivec2(kFloorN - 2));
    const glm::vec2 f = g - glm::vec2(b);
    const float* r0 = h + b.y * kFloorN + b.x;
    const float lat = glm::mix(glm::mix(r0[0], r0[1], f.x), glm::mix(r0[kFloorN], r0[kFloorN + 1], f.x), f.y);
    const float own = (plane_d - plane_n.x * xz.x - plane_n.z * xz.y) / std::max(plane_n.y, 0.2f);
    return glm::mix(own, lat, glm::smoothstep(4.0f, 8.0f, glm::distance(xz, glm::vec2(car.x, car.z))));
}

// LIGHT THROUGH SMOKE (smoke_march.frag sv_sun: keep in step). What a place in white smoke sends towards
// the eye of the sun's light, as a share of what a white wall facing the sun would: the light that comes
// straight through the smoke towards the sun (optical depth `od`) and is turned once - by the angle
// (`mu` = cos between the view ray and the sun's: 1 looking at the sun) -, plus the light that has been
// turned many times, which goes on deeper and has no direction left. Bounded whatever the angle: smoke
// against a low sun has a bright rim, not a white-out.
inline float hg_phase(float mu, float g) { return (1.0f - g * g) / std::pow(std::max(1.0f + g * g - 2.0f * g * mu, 1e-4f), 1.5f); }
inline float sun_share(float mu, float od, float multi = 0.85f) {
    // (two lobes - forwards and a little back -, each 1 on average over all directions; the forward peak held at 4)
    const float ph = std::min(0.75f * hg_phase(mu, 0.55f) + 0.25f * hg_phase(mu, -0.25f), 4.0f);
    const float once = 0.25f * ph * std::exp(-od);
    // (white smoke turns the light many times and loses little of it each time: a thick billow's lit side is all but as
    //  bright as a white wall, its far side a fifth of that - 2026-12-04: it was 0.7 x (e^-od/4 + e^-od/20) / 2, a grey cloud)
    //  sixth round: three depths instead of two - the light a hand's width under the surface is what the eye sees of a
    //  lobe, and with only the two slow terms a crease between two lobes was as white as their crowns: flat white)
    const float many = multi * (0.45f * std::exp(-0.30f * od) + 0.30f * std::exp(-0.07f * od) + 0.25f * std::exp(-0.012f * od));
    return once + many;
}


// THE FINE DETAIL IS CARRIED BY THE AIR (sixth round, 2026-12-04; smoke_fluid.comp passes 1 and 3, smoke_march.frag
// sv_density). What the grids cannot hold - lobes and wisps smaller than a few cells - is a noise, and a noise only
// looks like smoke when it MOVES AND TURNS WITH THE SMOKE. So each grid carries, per cell, how far the air there has
// come since a moment in the past (twice: two such moments, half a period apart), and the noise is looked up where
// the air WAS at that moment: an eddy winds the pattern up, a jet draws it into streaks. A pattern carried for long
// is stretched to nothing, so each of the two is started afresh every `seed_period(level)` seconds, and the picture
// is always a blend of the two that gives the one about to be started afresh no weight (no pop, nothing that swims
// back). Longer periods in the coarser grids, whose air is slower.
inline float seed_period(int level) { return level <= 0 ? 1.6f : level == 1 ? 4.0f : 12.5f; }
struct SeedPhase { int ia, ib; float wa, wb, ta, tb; };      // each pattern's count of starts, its weight, its age (s)
inline SeedPhase seed_phase(float clock, float period) {
    SeedPhase s;
    const float x = clock / period;
    s.ia = int(std::floor(x)); s.ib = int(std::floor(x + 0.5f));
    const float ph = x - std::floor(x);
    s.wa = 1.0f - std::abs(2.0f * ph - 1.0f);       // (started afresh at ph = 0: no weight there)
    s.wb = 1.0f - s.wa;                              // (... at ph = 0.5)
    s.ta = ph * period;
    s.tb = (x + 0.5f - std::floor(x + 0.5f)) * period;
    return s;
}
// WHICH SIZES OF DETAIL a place gets (smoke_march.frag sv_bands: keep in step). Four patterns, each the one before
// four times as wide (their widest lumps 0.12 m, 0.5 m, 2 m, 8 m); a grid is given the two or three sizes just
// under what its own cells can hold - `s0`, `s1`, `s2`: how much of the smoke at the place is the finest grid's,
// the cloud's, the field's (sum 1) - and a size too small to be told apart is left out (`grain`: the width of a
// pixel of the marched picture there, or a share of the march's step when that is longer). They sum to 1.
struct Bands { float w[4]; };
inline Bands detail_bands(float s0, float s1, float s2, float grain) {
    static const float tab[3][4] = { { 0.45f, 0.55f, 0.0f, 0.0f }, { 0.20f, 0.45f, 0.35f, 0.0f }, { 0.0f, 0.20f, 0.45f, 0.35f } };
    static const float lump[4] = { 0.03f, 0.12f, 0.5f, 2.0f };     // (the smallest lump of each pattern, m)
    Bands b; float sum = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const float seen = glm::clamp(lump[k] / std::max(grain, 1e-5f) - 0.5f, 0.0f, 1.0f);    // (half a grain: gone; a grain and a half: all there)
        b.w[k] = (s0 * tab[0][k] + s1 * tab[1][k] + s2 * tab[2][k]) * (k == 3 ? 1.0f : seen);
        sum += b.w[k];
    }
    for (float& w : b.w) w = sum > 1e-5f ? w / sum : 0.0f;
    return b;
}

// THE WIND DOWN AT THE ROAD: the day's wind is the wind where the flags fly; at the height h (m) over the
// road the smoke is carried by this share of it (a seventh at the tyres, a quarter at roof height) -
// what keeps a burnout's smoke round the car instead of blowing it off at flag speed.
// (smoke_fluid.comp wind_at: keep in step; kWindShareMid is what the noise and the motion vectors take.)
inline float wind_share(float h) { return std::min(0.14f + 0.09f * std::sqrt(std::max(h, 0.0f)), 0.60f); }
constexpr float kWindShareMid = 0.25f;
// (tests of smoke: the wind held at a speed, its own direction - 0.3: all but still air)
inline glm::vec3 test_wind(glm::vec3 w) {
    static const char* tw = std::getenv("VIBE_TEST_WIND_MS");      // VIBE_TEST_WIND_MS=<m/s>: the wind the SMOKE takes held at that speed, its own direction (0.3: all but still air)
    if (!tw) return w;
    const float l = glm::length(w);
    return (l > 1e-3f ? w / l : glm::vec3(1.0f, 0.0f, 0.0f)) * float(std::atof(tw));
}

// HOW TYRE SMOKE GOES AWAY (seventh round, 2026-12-04; smoke_fluid.comp pass 3 `dilute`: keep in step). Real burnout
// smoke is thick only while the tyre feeds it: clean air is stirred into the cloud by eddies far smaller than any of
// the grids' cells, so the smoke's density falls by itself - DILUTION. Its rate (1/s):
//   mix   = base + wind x the day's wind (m/s) + turb x how turbulent the air is (the carried e.w, 0..1.5)
//   rate  = mix x (1 + spread / (1 + d / half))    a thick core mixes with smoke round it (x1), spread-out smoke with
//                                                  clean air (up to x(1 + spread)): the far end of a cloud thins first
//         + fade x e^(-d / faint)                  the thin remainder fades out (a veil does not hang for a minute)
// and after it a fixed `floor` (density a second) takes the last trace to nothing. Grid-independent: the same in all
// three grids (until now each grid had its own thinning, the cloud's 0.03 a second - a wall that stood 30 s and more).
// Calibrated by the picture (sigma 12 per density per metre: through 4 m of cloud d 0.06 is opaque, 0.006 a faint
// haze, 0.001 clear air): the core of a burnout's cloud (about 6) left alone thins to a haze in about 6.5 s in still
// air, 4 s in a wind of 5 m/s, and is gone by 8 s / 5 s (tests [smoke] "tyre smoke dilutes"); in the game, where the
// grid's own mixing is slower than this sum says, the calm cloud is a haze at 10 s and gone by 15 s (smoke5 pictures).
struct Dilution {
    float base = 0.40f;      // 1/s in still, calm air
    float wind = 0.08f;      // 1/s per m/s of the day's wind
    float turb = 0.20f;      // 1/s per unit of turbulence
    float spread = 1.5f;     // how much faster spread-out smoke mixes than a thick core
    float half = 0.25f;      // the density at which the spread-out rate is half way
    float fade = 0.6f;       // 1/s: the thin remainder's own fading
    float faint = 0.02f;     // ... below about this density
    float floor = 0.0003f;   // density a second: the last trace
};
inline float dilution_rate(float d, float wind_ms, float turb, const Dilution& k = Dilution{}) {
    const float mix = k.base + k.wind * std::max(wind_ms, 0.0f) + k.turb * std::clamp(turb, 0.0f, 1.5f);
    return mix * (1.0f + k.spread / (1.0f + std::max(d, 0.0f) / k.half)) + k.fade * std::exp(-std::max(d, 0.0f) / k.faint);
}
inline float dilute(float d, float dt, float wind_ms, float turb, const Dilution& k = Dilution{}) {
    d *= std::exp(-dilution_rate(d, wind_ms, turb, k) * dt);
    return std::max(d - k.floor * dt, 0.0f);
}
// THE SPIN SLOWS AS THE SMOKE SPREADS (smoke_fluid.comp pass 4: keep in step). A roll of smoke off a tyre mixes clean
// air in and grows; the same mixing takes its speed. So where there is smoke the air's speed falls at its own damping
// plus `link` x the rate the smoke there is diluted at: the circling slows gradually - neither stopping dead nor
// keeping its energy - as the roll grows wide and faint (1/s).
inline float roll_slowing(float damp, float link, float d, float wind_ms, float turb, const Dilution& k = Dilution{}) {
    return damp + link * std::clamp(d * 20.0f, 0.0f, 1.0f) * dilution_rate(d, wind_ms, turb, k);
}

// ---- THE KINDS OF SMOKE in one fluid (2026-12-04; smoke_fluid.comp passes 1, 3, 4, 10 and smoke_march.frag sv_kind_tint:
// keep in step). Tyre smoke is the grids' plain smoke; a cell's dust share `fd` and soot share `fs` (0..1 of its density)
// change three things:
//   * DUST SETTLES: the smoke of a cell is carried down at settle x fd (m/s) on top of the air - grains of 50-100 um fall at
//     a quarter of a metre a second; at the road the falling part is lost to the ground (it has settled);
//   * DUST IS HEAVY: air laden with it sinks (sink x the dust's density, m/s2) - a dust cloud slumps and spreads low, where
//     tyre smoke, warm, hangs at 1-3 m and an engine's, hot, climbs;
//   * DUST IS DILUTED FASTER: its rate (dilution_rate) times 1 + dilute x fd - the coarse grains drop out of the cloud;
//   * THE COLOUR (albedo, kind_albedo): white-grey rubber smoke, tan dust, black soot - soot darkens out of proportion to
//     its share (a little soot greys a whole plume).
struct KindTune {
    float settle = 0.25f;                       // m/s: how fast dust falls through the air
    float sink = 0.12f;                         // m/s2 per density of dust: dust-laden air is heavier
    float dilute = 0.6f;                        // dust's dilution rate is times 1 + this
    glm::vec3 tyre{0.90f, 0.915f, 0.945f};      // albedo of burnt rubber (the volume's own: smoke_volume.cpp m.albedo)
    glm::vec3 dust{0.60f, 0.50f, 0.38f};        // ... of dry earth thrown up
    glm::vec3 soot{0.075f, 0.07f, 0.065f};      // ... of an engine's black smoke
};
// A source's kind and soot share in one float (smoke_fluid.comp `In.w_puff[s].w`): the kind in the whole part, the soot in the fraction.
inline float pack_kind(int kind, float soot) { return float(std::clamp(kind, 0, 3)) + std::clamp(soot, 0.0f, 0.99f); }
inline int kind_of_packed(float w) { return std::clamp(int(std::floor(w + 1e-4f)), 0, 3); }
inline float soot_of_packed(float w) { return w - std::floor(w + 1e-4f); }
// What a unit of a source's smoke adds to the cell's dust and soot (premultiplied: the cell holds dust x density, soot x density).
inline glm::vec2 kind_share(int kind, float soot) { return kind == KDust ? glm::vec2(1.0f, 0.0f) : kind == KEngine ? glm::vec2(0.0f, std::clamp(soot, 0.0f, 1.0f)) : glm::vec2(0.0f); }
// The albedo of smoke with dust share fd and soot share fs (smoke_march.frag sv_kind_tint).
inline glm::vec3 kind_albedo(float fd, float fs, const KindTune& k = KindTune{}) {
    fd = std::clamp(fd, 0.0f, 1.0f); fs = std::clamp(fs, 0.0f, 1.0f);
    const glm::vec3 a = glm::mix(k.tyre, k.dust, fd);
    return glm::mix(a, k.soot, std::pow(fs, 0.6f));
}
// The smoke's own fall at a cell (m/s, downwards positive) and the air's sinking there (m/s2, downwards positive).
inline float settle_speed(float fd, const KindTune& k = KindTune{}) { return k.settle * std::clamp(fd, 0.0f, 1.0f); }
inline float dust_sink(float dust_density, const KindTune& k = KindTune{}) { return k.sink * std::min(std::max(dust_density, 0.0f), 3.0f); }
// The dilution of a cell with dust share fd (the same rule, faster by its dust).
inline float dilute_kind(float d, float dt, float wind_ms, float turb, float fd, const KindTune& kt = KindTune{}, const Dilution& k = Dilution{}) {
    return dilute(d, dt * (1.0f + kt.dilute * std::clamp(fd, 0.0f, 1.0f)), wind_ms, turb, k);
}
// A kind carried a step (smoke_fluid.comp pass 3: keep in step): `t` the kind as the plain step carried it, `d_plain` the density
// that step carried, `d` the density after its correction (MacCormack). The SHARE is what is carried - clipping t to d instead lost
// a few per cent a step wherever the correction took smoke off, and the kinds were gone a couple of metres from their source.
// ---- FLAME IN THE FLUID (2026-12-07; the owner: "can fire be the same particle simulation as our advanced smoke?").
// A fire's source (KFlame) puts BURNING GAS into the grids: smoke whose flame share (t0.z, premultiplied like dust and soot)
// is 1. Each step a share 1 - exp(-burn dt) of the flame burns out (smoke_fluid.comp pass 3) and turns into the soot of the
// smoke it leaves (soot_after of it); where flame is, the air is heated (heat per flame density a second, pass 4 - capped
// like all heat at 3), so the fire's own heat lifts the column, and the smoke above it is the burnt flame. The march
// (smoke_march.frag) draws a cell's flame share as LIGHT: little extinction, an emission coloured by how fresh (hot) the
// gas is - yellow-white where it comes off, orange, dull red as it burns out (flame_colour, a blackbody's ramp).
struct FlameTune {
    float burn = 3.2f;          // 1/s: the flame's burning-out rate (half gone in ~0.2 s: tongues ~0.5 - 1 m over a car's bay)
    float heat = 9.0f;          // the heat a unit of flame density gives the air each second
    float soot_after = 0.33f;   // the burnt flame's share that is black soot (a car fire's smoke: oil, plastics, rubber)
    float glow = 14.0f;         // the emission's strength at the freshest flame (HDR; the old flame sprites peaked at 6.4, but these are seen through less cover)
};
// Match the mixing-limited reaction in smoke_fluid.comp. The reference
// rate is recovered for a mixture close to the middle of the two regimes.
inline float flame_rate(float fuel_fraction,const FlameTune& k = FlameTune{}) {
    const float rich=glm::smoothstep(.15f,.85f,fuel_fraction);
    return std::max(k.burn,0.f)*glm::mix(1.32f,.73f,rich);
}
// The flame left of a cell's flame `f` (premultiplied) after dt, and the soot it adds (premultiplied): pass 3, keep in step.
inline float flame_left(float f, float dt, const FlameTune& k = FlameTune{}, float fraction = .5f) {
    return std::max(f, 0.0f) * std::exp(-flame_rate(fraction, k) * std::max(dt, 0.0f));
}
inline float flame_soot(float f, float dt, const FlameTune& k = FlameTune{}, float fraction = .5f) {
    return (std::max(f, 0.0f) - flame_left(f, dt, k, fraction)) * std::clamp(k.soot_after, 0.0f, 1.0f);
}
// Thermal coordinate after mixing and heat release. See fire_radiance.glsl.
inline glm::vec3 flame_colour(float x, const FlameTune& k = FlameTune{}) {
    x = std::clamp(x, 0.0f, 1.0f);
    const auto ss = [](float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    glm::vec3 c=glm::mix(glm::vec3(.52f,.015f,.001f),glm::vec3(1,.135f,.006f),ss(.04f,.42f,x));
    c=glm::mix(c,glm::vec3(1,.43f,.042f),ss(.39f,.75f,x));
    c=glm::mix(c,glm::vec3(1,.80f,.38f),ss(.70f,1.f,x));
    return c * (k.glow * x * std::sqrt(x));
}

inline float carried_kind(float t, float d_plain, float d) {
    return std::clamp(t / std::max(d_plain, 1e-4f), 0.0f, 1.0f) * std::max(d, 0.0f);
}

// When the grids may rest after the last wheel stopped smoking (s): the densest smoke a grid holds (8, at a tyre)
// left in calm air until it is clear (under 0.0005), and a second more. Nothing else steps idle.
inline float clear_after(float wind_ms, const Dilution& k = Dilution{}) {
    float d = 8.0f, t = 0.0f;
    while (d > 0.0005f && t < 60.0f) { d = dilute(d, 0.05f, wind_ms, 0.0f, k); t += 0.05f; }
    return t + 1.0f;
}

// WHEN THE SIMULATION STEPS. Its own clock: steps of kStep whatever the frame rate (a frame at 160
// a second mostly runs none or one; the same smoke at 40 and at 240 frames a second), at most
// kMaxSteps a frame - a slower frame takes longer steps instead of more (never more than 1/30 s).
// `acc` carries the time not yet simulated. Returns the steps to run now; `dt_step` each one's length.
inline int steps_for(float& acc, float dt, float& dt_step) {
    acc += std::max(dt, 0.0f);
    dt_step = kStep;
    int n = int(acc / kStep);
    if (n <= 0) return 0;
    if (n > kMaxSteps) {
        // (behind: longer steps, and what cannot be caught up is dropped)
        dt_step = std::min(acc / float(kMaxSteps), 2.0f * kStep);
        acc = 0.0f;
        return kMaxSteps;
    }
    acc -= float(n) * kStep;
    return n;
}

// THE AIR AT A SPINNING TYRE: the tread's own velocity at a point on (or near) the wheel - the car's
// travel plus the turn about the axle. Standing on the brake with the wheel spinning forwards, the
// tread at the road goes BACKWARDS, at the top forwards, at the back of the wheel UP: that is what
// drags the smoke round into the arch and throws it out behind. (smoke_fluid.comp wheel_vel: keep in step.)
inline glm::vec3 tread_velocity(const Source& s, glm::vec3 p) {
    const glm::vec3 d = p - s.centre;
    const glm::vec3 rv = d - s.axle * glm::dot(d, s.axle);
    return s.car_vel + glm::cross(s.axle, rv) * s.spin;
}

// A wheel's spin about its axle for a tread speed: `fw` the wheel's forward, `up`; +speed = the car
// would be driven forwards. (Forwards rolling: the top of the wheel goes forwards - a turn about
// up x fw... the axis that makes cross(axis, up * r) point along fw.)
inline glm::vec3 spin_axis(glm::vec3 fw, glm::vec3 up) { return glm::normalize(glm::cross(up, fw)); }

// ---- THE ROLLS OFF A TYRE (eighth round, 2026-12-04; vk_engine/smoke_volume.cpp steps them, smoke_fluid.comp pass 4
// `rolls_force` lays them into the finest grid's air: keep `roll_velocity` in step). The seventh round wound the air
// into a roll at a FIXED place behind each patch: smoke passed through that spot in a fraction of a second and the turn
// it was given there was gone before it left the car's tail - a roll that could not be followed from picture to picture.
// Now each PUFF of a wheel SHEDS a roll: a vortex tube along the axle's line, born at the tread with the tread's sense
// of turning, that travels - the jet's push (fading), the ground under it (a roll near the road rolls along it, carried
// by its mirror image) and the other rolls round it (they orbit and merge) -, while its core GROWS (eddy viscosity) and
// it loses circulation at a share of the smoke's dilution rate. Its core turns at gamma / (2 pi core^2): fast at the
// tyre, slower and slower as it grows wide and faint. The finest grid's air is pulled towards the rolls' own flow where
// they lie, so the smoke turns WITH a roll the whole way instead of only where it was made.
constexpr int kMaxRolls = 24;
struct Roll {
    glm::vec3 pos{0.0f};            // a point on the roll's axis line (world)
    glm::vec3 axis{1.0f, 0.0f, 0.0f};   // unit: the wheel's axle when it was shed
    float     gamma = 0.0f;         // circulation (m2/s), signed: + turns right-handed about `axis` (the wheel's sense)
    float     core = 0.17f;         // core radius (m)
    float     half_len = 0.2f;      // half its length along the axis (m)
    glm::vec3 jet{0.0f};            // the jet's push it was shed with (m/s), fading with age
    float     age = 0.0f;           // s
    glm::vec3 vel{0.0f};            // its travel now (m/s, world) - what the grid's air is pulled to, with the turn
};
struct RollTune {
    float rim = 1.5f;               // the core's rim speed when shed at full smoke (m/s; also the seventh round's `rollmax`)
    float share = 0.25f;            // ... at most this share of the tread's speed (`roll`)
    float core0 = 0.28f;            // core radius when shed (m)
    float nu = 0.008f;              // eddy viscosity: core^2 grows by 4 nu a second (m2/s)
    float link = 0.6f;              // circulation lost at this share of the smoke's dilution rate (`slow`, roll_slowing)
    float jet_share = 0.5f;         // the jet's push: this share of the thrown air's speed ...
    float jet_max = 3.0f;           // ... at most (m/s)
    float jet_tau = 0.45f;          // ... fading over (s)
    float rise = 0.12f;             // warm air: it climbs at this (m/s), fading over 2 s
    float min_omega = 0.35f;        // dropped once its core turns slower than this (rad/s)
};
// The core's angular speed (rad/s, signed about `axis`).
inline float roll_omega(const Roll& r) { return r.gamma / (6.2831853f * r.core * r.core); }
// How far along its axis a roll reaches at p (1 within its length, falling off over a core radius beyond).
inline float roll_axial(const Roll& r, glm::vec3 p) {
    const float e = std::max(std::abs(glm::dot(p - r.pos, r.axis)) - r.half_len, 0.0f) / r.core;
    return std::exp(-e * e);
}
// The air a roll turns at p (m/s, world; its travel not included): a Lamb-Oseen vortex - the core turns as a solid
// (at roll_omega), outside it the speed falls as 1/r - times its axial reach.
inline glm::vec3 roll_turn(const Roll& r, glm::vec3 p) {
    const glm::vec3 q = p - r.pos;
    const glm::vec3 rv = q - r.axis * glm::dot(q, r.axis);
    const float r2 = glm::dot(rv, rv);
    if (r2 < 1e-10f) return glm::vec3(0.0f);
    return glm::cross(r.axis, rv) * (r.gamma / 6.2831853f * (1.0f - std::exp(-r2 / (r.core * r.core))) / r2) * roll_axial(r, p);
}
// ... with its mirror image under the road (plane n . x = d): what makes a roll near the ground roll along it
inline glm::vec3 roll_turn_ground(const Roll& r, glm::vec3 p, glm::vec3 n, float d) {
    Roll im = r;
    const float h = glm::dot(r.pos, n) - d;
    im.pos = r.pos - n * (2.0f * h);
    im.gamma = -r.gamma;
    return roll_turn(r, p) + roll_turn(im, p);
}
// THE AIR THE FINEST GRID IS PULLED TO at p by one roll (smoke_fluid.comp rolls_force: keep in step): the roll's travel
// plus its turn; `w` how strongly (its axial reach times a fall-off over two core radii, and nothing once it has slowed
// to almost nothing - the grid's own air takes over then).
inline glm::vec3 roll_velocity(const Roll& r, glm::vec3 p, float& w) {
    const glm::vec3 q = p - r.pos;
    const glm::vec3 rv = q - r.axis * glm::dot(q, r.axis);
    const float r2 = glm::dot(rv, rv);
    const float om = std::abs(roll_omega(r));
    const float s = glm::clamp((om - 0.4f) / 1.6f, 0.0f, 1.0f);
    w = roll_axial(r, p) * std::exp(-r2 / (4.0f * r.core * r.core)) * s * s * (3.0f - 2.0f * s);
    return r.vel + roll_turn(r, p);
}

// A WHEEL'S PUFFS (eighth round: on the CPU, so a roll is shed exactly when a puff starts; smoke_fluid.comp reads the
// value per source): the rubber grips and lets go, the throw and the smoke come in bursts - a sharp rise and a fall
// over `tau` - at about `hz` a second, each wheel at its own uneven pace. 1 on average over a puff.
struct PuffClock {
    float t = 1.0e3f;               // since this puff began (s)
    float len = 0.3f;               // this puff's length (s)
    uint32_t n = 0;                 // puffs so far
};
inline float puff_hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x8da6b343u ^ b * 0xd8163841u;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return float(h & 0xffffu) / 65535.0f;
}
// how much a puff gives at `t` into it of `len` (mean 1 over the puff; `amount` 0 steady .. 1; `low` what is left between
// bursts - the throw keeps a quarter, the SMOKE next to nothing: each puff's smoke a slug of its own, wound into its own roll)
inline float puff_value(float t, float len, float amount, float tau = 0.09f, float low = 0.25f) {
    const float m = (tau / std::max(len, 1e-3f)) * (1.0f - std::exp(-len / tau));
    const float a = (1.0f - low) / std::max(m, 1e-3f);
    return 1.0f + amount * (low + a * std::exp(-t / tau) - 1.0f);
}
// advances a wheel's clock; true when a new puff begins in this step (shed a roll then)
inline bool puff_step(PuffClock& c, float dt, float hz, int wheel) {
    c.t += dt;
    if (c.t < c.len) return false;
    ++c.n;
    c.t = c.t > c.len + 1.0f ? 0.0f : c.t - c.len;
    c.len = (0.7f + 0.6f * puff_hash(c.n, uint32_t(wheel) * 7u + 3u)) / std::max(hz, 0.1f);
    return true;
}

// A new roll at a wheel that smokes (`smoke` its mass, 1 a tyre well alight), behind the patch where the tread
// leaves the road, its rim touching the tread. `n` the road's up.
inline Roll shed_roll(const Source& s, glm::vec3 n, const RollTune& k = RollTune{}) {
    Roll r;
    glm::vec3 t = s.throw_vel - n * glm::dot(s.throw_vel, n);
    const float tl = glm::length(t);
    t = tl > 1e-3f ? t / tl : glm::vec3(0.0f);
    r.core = k.core0;
    const float h = r.core + 0.04f;
    const float back = std::sqrt(std::max(s.radius * s.radius - (s.radius - h) * (s.radius - h), 0.0f));
    r.pos = s.patch + t * (back + 0.8f * r.core) + n * h;
    r.axis = s.axle;
    const float tread = std::abs(s.spin) * s.radius;
    const float rim = std::min(k.share * tread, k.rim) * std::min(s.smoke, 1.0f);
    r.gamma = (s.spin >= 0.0f ? 1.0f : -1.0f) * 6.2831853f * rim * r.core;
    r.half_len = s.half_width + 0.05f;
    r.jet = t * std::min(k.jet_share * tl, k.jet_max);
    return r;
}

// One step of all the rolls: each travels by the jet's fading push, its warmth, the wind at its height (`wind`: the
// day's wind; wind_share) and what every roll (its own mirror image too) turns at its place; its core grows and it
// loses circulation at `link` x the dilution rate of a roll's thick smoke. Rolls that have slowed to nothing go.
inline void rolls_step(std::vector<Roll>& rolls, float dt, glm::vec3 n, float d, glm::vec3 wind, const RollTune& k = RollTune{}, const Dilution& dl = Dilution{}) {
    if (dt <= 0.0f) return;
    const float decay = k.link * dilution_rate(4.0f, glm::length(wind), 1.0f, dl);
    std::vector<glm::vec3> v(rolls.size());
    for (size_t i = 0; i < rolls.size(); ++i) {
        const Roll& r = rolls[i];
        const float h = glm::dot(r.pos, n) - d;
        glm::vec3 u = r.jet * std::exp(-r.age / k.jet_tau) + n * (k.rise * std::exp(-0.5f * r.age)) + wind * wind_share(h);
        for (size_t j = 0; j < rolls.size(); ++j) {
            Roll o = rolls[j];
            if (j != i) u += roll_turn(o, r.pos);
            // (the mirror image of every roll, its own too: the road under it)
            const float ho = glm::dot(o.pos, n) - d;
            o.pos -= n * (2.0f * ho); o.gamma = -o.gamma;
            u += roll_turn(o, r.pos);
        }
        v[i] = u;
    }
    for (size_t i = 0; i < rolls.size(); ++i) {
        Roll& r = rolls[i];
        r.vel = v[i];
        r.pos += v[i] * dt;
        // (never into the road: a roll that touches it rolls along it)
        const float h = glm::dot(r.pos, n) - d;
        if (h < 0.8f * r.core) r.pos += n * (0.8f * r.core - h);
        r.age += dt;
        r.core = std::sqrt(r.core * r.core + 4.0f * k.nu * dt);
        r.half_len += 2.0f * k.nu * dt / r.core;            // (it spreads along its axis as across: d(core)/dt)
        r.gamma *= std::exp(-decay * dt);
    }
    rolls.erase(std::remove_if(rolls.begin(), rolls.end(), [&](const Roll& r) { return std::abs(roll_omega(r)) < k.min_omega; }), rolls.end());
}
// a new roll in a full set takes the place of the weakest (the slowest-turning) if it is stronger
inline void rolls_add(std::vector<Roll>& rolls, const Roll& r) {
    if (int(rolls.size()) < kMaxRolls) { rolls.push_back(r); return; }
    auto weakest = std::min_element(rolls.begin(), rolls.end(), [](const Roll& a, const Roll& b) { return std::abs(roll_omega(a)) < std::abs(roll_omega(b)); });
    if (std::abs(roll_omega(*weakest)) < std::abs(roll_omega(r))) *weakest = r;
}

}  // namespace vibe::smokevol
