// Bridges: where the highway crosses water it used to run on fill - a dam across the river's
// mouth. Those stretches (highway::bridge: the line over ground that is under water) are now
// left open - the shelf is not made there, on the CPU or in the shaders - and a bridge stands
// in its place: a concrete box girder on piers, the road's asphalt and markings on its deck,
// a walkway and a steel railing on either side, lamp posts.
//
// Built once when the world is made (few, small, in home's chart: the whole course lies in
// it), as static meshes with the launch site's. Solid for a walker (boxes a metre long: the
// deck and both parapets) and for a vehicle (highway::deck in its ground patch, jeep.cpp).
#include "engine/vk_engine/internal.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/highway.h"
#include "engine/bridge_deck.h"
#include "engine/cut_track.h"
#include "engine/ramp_wall.h"
#include "engine/vk_engine/places/flyover_kit.h"
#include "engine/ramp_gore.h"
#include "engine/ramp_taper.h"
#include "engine/road_walk.h"
#include "engine/road_wear.h"
#include "engine/globe.h"
#include "engine/sector_roads.h"
#include "engine/road_signs.h"
#include "engine/vk_engine/road_tone.h"
#include "engine/terrain.h"
#include "engine/resource.h"
#include "engine/ground_cover.h"
#include "game/level.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <functional>
#include <string>

namespace vibe {

// The highway bridges' colliders in world_.aabbs (a metre of deck and parapet each: thousands with the
// interchange's flyovers). They go into the merged compounds with the tree trunks and the stone bridge's
// (world.cpp, veg_zones.cpp): one physics body each, they overran Jolt's 2048 bodies - the terrain's
// heightfield, made after them, failed, and nothing could be shot or stood on (2026-11-30).
size_t g_hw_bridge_col_begin = 0, g_hw_bridge_col_end = 0;
// THE DECKS AS TRIANGLES (2026-12-05; the owner: "the exit highway ramps at intersection are impossible to drive on.
// like invisible walls", "at the bridge near fuel station there is a weird bump. breaking all cars"). The colliders
// were boxes AXIS-ALIGNED round each metre of deck: on a deck that runs across the axes a box was up to five metres
// longer than its metre, and on a deck that climbs its flat top stood over the road behind it - on the lane's bridge
// (6 %, 34 degrees off the axes) steps of 20 cm under every wheel, on a flyover's low end boxes reaching over the
// next ramp at bumper height; a car (the cage car's wheels ray the static world) rode a saw and met walls nobody
// could see. Now the deck is what is drawn: its top (crown, kerbs, walkways) as triangles 2 m apart from the drawn
// deck's own stations - its overrun onto the land too -, its sides and underside, and each parapet a thin closed
// box. They go to the static world with the stone bridge's deck (world.cpp static_set_triangles). Sheets (a ramp's
// slab on the ground) keep none: the car's patch has them (jeep.cpp deck_of).
std::vector<glm::vec3> g_hw_deck_tris;
ramp_wall::WalkBoxes ramp_wall::walk_boxes;
ramp_wall::SlideLine ramp_wall::slide_line;
// THE PAVEMENTS' FLOOR (engine/road_walk.h Floor; filled by place_road_walks): what people_ground, the player's floor and
// his feet ask - and its triangles are in g_hw_deck_tris too, for the physics.
road_walk::Floor g_road_walk_floor;
const road_walk::Floor& road_walk_floor() { return g_road_walk_floor; }
sector_roads::Field& sector_road_floor() { static sector_roads::Field f; return f; }
// The paving between two ramps, or a ramp and its road (place_ramp_gores): the land under it lies as the lower of the two.
road_walk::Floor g_ramp_gore_floor;
bool ramp_gore_at(float x, float z, float& h) { return globe::current().home && g_ramp_gore_floor.at(x, z, h); }
bool road_floor_at(float x, float z, float& h) {
    bool hit = globe::current().home && g_road_walk_floor.at(x, z, h);      // (the pavements are home's; the places' roads are kept in the chart the player is in)
    if (float r = 0.0f; sector_road_floor().floor(x, z, r) && (!hit || r > h)) { h = r; hit = true; }
    if (float g = 0.0f; ramp_gore_at(x, z, g) && (!hit || g > h)) { h = g; hit = true; }
    return hit;
}
bool sector_road_paved(float x, float z, float y) { float h; bool dirt = false; return sector_road_floor().floor(x, z, h, &dirt) && !dirt && !sector_roads::near_tubes().over(x, z, y); }
bool on_dirt_road(float x, float z) {
    if (highway::on_dirt(x, z)) return true;
    float h; bool dirt = false; return sector_road_floor().floor(x, z, h, &dirt) && dirt;
}

namespace {
// The surface as drawn on a line at (x, z): its own crown and fall; a ramp's sheet lies 5 cm over it (bridges' slab), and where it becomes
// a lane of the highway as its sheet lies there (St::dy).
struct RampSurface {
    float wl;
    std::vector<glm::vec2> road_pts[2]; std::vector<ramp_taper::Road> road_of;      // (the ramps with the roads they run into: ramp_taper.h)
    ramp_taper::Ramp tapers[4];
    explicit RampSurface(float water) : wl(water) {
        auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
        for (int q = 0; q < 2; ++q) if (const int rl = highway::road_line(q ? "south" : "course"); rl >= 0) {
            for (const glm::vec3& p : highway::line_points(rl)) road_pts[q].push_back(xz(p));
            road_of.push_back({ &road_pts[q], highway::kPaved * highway::line_width(rl), highway::line_width(rl) });
        }
        for (int r = 0; r < 4; ++r) if (const int li = highway::ramp_line(r); li >= 0) {
            std::vector<glm::vec2> P;
            for (const glm::vec3& p : highway::line_points(li)) P.push_back(xz(p));
            tapers[r] = ramp_taper::make(P, highway::kPaved * highway::line_width(li), road_of);
        }
    }
    RampSurface(const RampSurface&) = delete;                    // (road_of points into road_pts)
    static float beside(const std::vector<glm::vec2>& p, glm::vec2 q) {      // metres q lies beside the line, toward its left normal + (St::r)
        float best = 1e30f, o = 0.0f;
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            const glm::vec2 ab = p[i + 1] - p[i];
            const float l2 = glm::dot(ab, ab);
            if (l2 < 1e-8f) continue;
            const glm::vec2 dv = q - (p[i] + ab * std::clamp(glm::dot(q - p[i], ab) / l2, 0.0f, 1.0f));
            if (const float d2 = glm::dot(dv, dv); d2 < best) { best = d2; o = glm::dot(dv, glm::vec2(-ab.y, ab.x)) / std::sqrt(l2); }
        }
        return o;
    }
    bool operator()(int li, glm::vec2 q, float& h) const {
        if (!highway::line_surface(li, q.x, q.y, h)) return false;
        if (!highway::line_is_ramp(li)) { h = highway::ground(world_ground_height_natural(q.x, q.y, wl, 9), q.x, q.y) + 0.01f; return true; }      // (the road in the ground: as drawn)
        float lift = 0.05f;
        for (int r = 0; r < 4; ++r) if (highway::ramp_line(r) == li) {
            ramp_taper::Merge mg; float mu = 0.0f;
            if (const float mw = tapers[r].merged(q, mg, mu); mw > 0.0f) {
                // (as the highway falls, from ITS crown: the ramp's outer edge lies lower than its inner one. Both as the inner one, the paving beside the
                //  outer edge stood 9 cm over the lane, a black slit; 2026-12-29)
                const float o = beside(tapers[r].p, q);      // (toward the road's side +)
                h += mw * (highway::cross_fall(std::min(std::abs(o) / highway::line_width(li), highway::kPaved)) - highway::cross_fall(std::abs(mg.d - o * mg.side)));
                lift = 0.05f * glm::clamp(mu / 8.0f, 0.2f, 1.0f) + 0.012f;      // (the chord across the crown between the two lanes)
            }
        }
        h += lift + highway::ramp_lean(li, q.x, q.y);
        return true;
    }
};
// THE GORES (2026-12-11, agent "junctions"; engine/ramp_gore.h - the rule): asphalt in the wedge where a ramp parts from
// or joins a road (or another ramp), at the two surfaces' heights, with the ramps' sheets' tone; a round nose where the
// wedge grows wider than ramp_gore::kGoreW. VIBE_NO_GORE_PAVING=1: none (the wedge is the ground's verge, as before).
void place_ramp_gores(game::LevelMesh& m, float wl) {
    g_ramp_gore_floor.clear();
    if (std::getenv("VIBE_NO_GORE_PAVING")) return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto xz = [](glm::vec3 p) { return glm::vec2(p.x, p.z); };
    // the roads a ramp may part from: every line within 60 m of the interchange's ramps (their points on the plan)
    std::vector<std::vector<glm::vec2>> plans;
    std::vector<std::vector<float>> heights;
    std::vector<int> plan_line;
    glm::vec2 lo(1e30f), hi(-1e30f);
    for (int r = 0; r < 4; ++r) { const int li = highway::ramp_line(r); if (li < 0) continue; for (const glm::vec3& p : highway::line_points(li)) { lo = glm::min(lo, xz(p)); hi = glm::max(hi, xz(p)); } }
    if (lo.x > hi.x) return;
    lo -= glm::vec2(60.0f); hi += glm::vec2(60.0f);
    for (int li = 0; li < highway::line_count(); ++li) {
        std::vector<glm::vec2> P;
        std::vector<float> Y;
        const std::vector<glm::vec3>& L = highway::line_points(li);
        for (size_t i = 0; i < L.size(); ++i) {
            const glm::vec2 q = xz(L[i]);
            if (q.x > lo.x && q.y > lo.y && q.x < hi.x && q.y < hi.y) {
                if (P.empty() && i > 0) { P.push_back(xz(L[i - 1])); Y.push_back(L[i - 1].y); }
                P.push_back(q); Y.push_back(L[i].y);
            } else if (!P.empty() && (P.back() == xz(L[i - 1]))) { P.push_back(q); Y.push_back(L[i].y); break; }      // (one stretch: the ramps lie in one box)
        }
        if (P.size() >= 2) { plans.push_back(std::move(P)); heights.push_back(std::move(Y)); plan_line.push_back(li); }
    }
    const RampSurface surf(wl);
    int n_gores = 0; float area = 0.0f;
    for (int r = 0; r < 4; ++r) {
        const int li = highway::ramp_line(r);
        if (li < 0) continue;
        std::vector<glm::vec2> ramp;
        std::vector<float> ramp_y;
        for (const glm::vec3& p : highway::line_points(li)) { ramp.push_back(xz(p)); ramp_y.push_back(p.y); }
        std::vector<ramp_gore::Other> others;
        for (size_t k = 0; k < plans.size(); ++k) if (plan_line[k] != li) others.push_back({ &plans[k], highway::kPaved * highway::line_width(plan_line[k]), plan_line[k], &heights[k] });
        const float half = highway::kPaved * highway::line_width(li);
        for (const ramp_gore::Gore& G : ramp_gore::find(ramp, half, others, &ramp_y)) {
            // (each station at both surfaces' heights; 15 cm under each paving's edge - a road's by kRimIn -, so no seam shows; not where the two
            //  lie at different levels - a flyover over the road it crosses)
            struct P3 { glm::vec3 a, b; float s, w; };      // (w: the wedge's width here)
            std::vector<P3> st;
            bool cut = false;                // (it climbs away from the road: paved as far as that. All of it was dropped here, and grass grew under the chevrons; 2026-12-29)
            for (const ramp_gore::Station& S : G.st) {
                const glm::vec2 dir = glm::normalize(S.b - S.a);
                const glm::vec2 a = S.a - dir * 0.15f, b = S.b + dir * (highway::line_is_ramp(S.other) ? 0.15f : highway::kRimIn);
                float ya = 0.0f, yb = 0.0f;
                if (!surf(li, a, ya) || !surf(S.other, b, yb) || std::abs(ya - yb) > 0.5f) { if (st.size() > 5) { cut = true; break; } st.clear(); continue; }
                st.push_back({ glm::vec3(a.x, ya, a.y), glm::vec3(b.x, yb, b.y), S.s, S.gap });
            }
            if (st.size() < 2) continue;
            ++n_gores;
            // (its place on the ramp, as the ramp's own sheet has it: beside its edge, where the dust gathers. By the world's axes the shader asked the
            //  field which road this was: where its texels change from the road's to the ramp's a pale line ran across the paving; 2026-12-29)
            struct V { glm::vec3 p; float s, x; };
            auto tri = [&](V v0, V v1, V v2) {
                glm::vec3 n = glm::cross(v1.p - v0.p, v2.p - v0.p);
                if (glm::dot(n, n) < 1e-10f) return;
                if (n.y < 0.0f) { std::swap(v1, v2); n = -n; }
                n = glm::normalize(n);
                const glm::vec3 p0 = v0.p, p1 = v1.p, p2 = v2.p;
                const uint32_t i0 = uint32_t(m.verts.size());
                for (const V& v : { v0, v1, v2 }) m.verts.push_back({ v.p, n, (road_wear::kUv + v.s) / 3.0f, (road_wear::kRamp + half + v.x) / 3.0f });
                m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2 });
                g_ramp_gore_floor.add(p0, p1, p2);
                area += 0.5f * glm::length(glm::cross(p1 - p0, p2 - p0));
            };
            auto va = [](const P3& P) { return V{ P.a, P.s, 0.0f }; };
            auto vb = [](const P3& P) { return V{ P.b, P.s, std::min(P.w, 0.5f) }; };
            for (size_t i = 0; i + 1 < st.size(); ++i) { tri(va(st[i]), vb(st[i]), vb(st[i + 1])); tri(va(st[i]), vb(st[i + 1]), va(st[i + 1])); }
            // the nose: half a circle across the wedge's end, bulging the way the wedge widens. It goes on at the wedge's own grade, over the
            // land, and its rim runs into it (level, it stood 20 cm over the grass where the road falls and lay under it where the road climbs; 2026-12-29)
            for (int end = 0; end < 2; ++end) {
                if (!(G.nose_at & (end ? 2 : 1)) || (cut && !end)) continue;
                const P3& E = end ? st.front() : st.back();
                const P3& F = end ? st[1] : st[st.size() - 2];
                const glm::vec3 c = 0.5f * (E.a + E.b);
                const glm::vec3 across = 0.5f * (E.b - E.a);
                glm::vec3 fwd = c - 0.5f * (F.a + F.b);
                const float step = glm::length(glm::vec2(fwd.x, fwd.z));
                if (step < 1e-3f) continue;
                fwd *= glm::length(glm::vec2(across.x, across.z)) / step;
                auto at = [&](float t, float out) {      // (out: 0 the middle of the wedge's end, 1 the rim)
                    glm::vec3 q = c + (across * std::cos(t) + fwd * std::sin(t)) * out;
                    const float w = std::min(4.0f * std::sin(t), 1.0f), land = highway::ground(world_ground_height_natural(q.x, q.z, wl, 9), q.x, q.z);
                    q.y = glm::mix(q.y, out < 1.0f ? std::max(q.y, land + 0.06f) : land - 0.06f, w);
                    return V{ q, E.s + (E.s < F.s ? -1.0f : 1.0f) * out * std::sin(t) * 0.5f * E.w, 0.25f + 0.25f * out * std::cos(t) };      // (cos 1: the road's side, b)
                };
                constexpr int kN = 10;
                for (int k = 0; k < kN; ++k) {
                    const float t0 = 3.14159265f * float(k) / float(kN), t1 = 3.14159265f * float(k + 1) / float(kN);
                    const V i0 = at(t0, 0.7f), i1 = at(t1, 0.7f), q0 = at(t0, 1.0f), q1 = at(t1, 1.0f);
                    tri({ c, E.s, 0.25f }, i0, i1); tri(i0, q0, q1); tri(i0, q1, i1);
                }
            }
        }
    }
    log::infof("[gores] %d paved gores along the interchange's ramps, %.0f m2", n_gores, double(area));
}

// THE PAVEMENTS (2026-12-11, agent "junctions"; engine/road_walk.h - the plan): each road whose rule in home.signs has
// `walk <m>` gets a kerb and a footway either side, round its mouth's corners, dropped where the crossing is. At the
// ground's heights: the kerb's foot on the road as drawn (highway::ground), the footway kKerbH over it, a skirt down
// to the land behind. VIBE_NO_ROAD_WALKS=1: none.
void place_road_walks(game::LevelMesh& kerb_m, game::LevelMesh& walk_m, game::LevelMesh& iron_m, game::LevelMesh& shade_m, float wl, const auto& obox) {
    if (std::getenv("VIBE_NO_ROAD_WALKS")) return;
    std::ifstream f(res::where("asset:world/home.signs"), std::ios::binary);
    if (!f) return;
    std::stringstream ss; ss << f.rdbuf();
    road_signs::Rules R; std::string err;
    if (!road_signs::parse(ss.str(), R, &err)) return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto ground = [&](glm::vec2 q) { return highway::ground(world_ground_height_natural(q.x, q.y, wl, 9), q.x, q.y); };
    auto quad = [](game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out, float tile) {
        glm::vec3 n = glm::cross(b - a, d - a);
        if (glm::dot(n, n) < 1e-10f) return;
        n = glm::normalize(n);
        if (glm::dot(n, out) < 0.0f) { std::swap(b, d); n = -n; }
        auto uv = [&](glm::vec3 p) { return std::abs(n.y) > 0.6f ? glm::vec2(p.x, p.z) / tile : (std::abs(n.x) > std::abs(n.z) ? glm::vec2(p.z, p.y) : glm::vec2(p.x, p.y)) / tile; };
        const uint32_t i0 = uint32_t(m.verts.size());
        for (const glm::vec3& p : { a, b, c, d }) { const glm::vec2 t = uv(p); m.verts.push_back({ p, n, t.x, t.y }); }
        m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
    };
    g_road_walk_floor.clear();
    std::vector<cover::Strip> strips;      // (no grass through the paving: engine/ground_cover.h)
    int n_roads = 0; float len = 0.0f;
    for (const road_signs::RoadRule& rr : R.roads) {
        if (rr.walk <= 0.0f) continue;
        // (the file's road names: highway_furniture.cpp signs_make - and any road id)
        const int li = rr.name == "tower_road" ? highway::tower_road_line() : rr.name == "hospital_road" ? highway::hospital_road_line()
                     : rr.name == "quarry_road" ? highway::quarry_road_line() : highway::road_line(rr.name);
        if (li < 0) continue;
        std::vector<glm::vec2> road;
        const std::vector<glm::vec3>& pts = highway::line_points(li);
        for (const glm::vec3& p : pts) road.push_back(glm::vec2(p.x, p.z));
        road_walk::Mouth M;
        for (const highway::Junction& J : highway::junctions())
            if (J.on && J.kind == highway::Junction::kSideMouth && J.line == li) {
                M.on = true; M.j = J.j; M.w = J.w; M.half = highway::kPaved * J.k; M.main_half = highway::kPaved * J.km; M.r = J.flare > 0.0f ? J.flare : highway::kJnFlare;
            }
        M.half = highway::kPaved * highway::line_width(li);
        if (M.on) { const float w = highway::bay_widen(M.j.x, M.j.y); M.half += w; M.main_half += w; M.r -= w; }      // (lanes added at its junction: highway.h kTagLanes)
        ++n_roads;
        for (const road_walk::Kerb& K : road_walk::kerbs(road, M.half, M)) {
            // per point: the kerb's foot, the footway's outer edge (away from the asphalt), their heights
            struct Q { glm::vec3 foot, top_in, top_out, base_out; };
            std::vector<Q> q;
            for (size_t i = 0; i < K.p.size(); ++i) {
                const glm::vec2 t = glm::normalize(K.p[std::min(i + 1, K.p.size() - 1)] - K.p[i > 0 ? i - 1 : 0]);
                glm::vec2 o(-t.y, t.x);
                if (highway::distance(K.p[i].x + o.x * 0.6f, K.p[i].y + o.y * 0.6f) < highway::distance(K.p[i].x - o.x * 0.6f, K.p[i].y - o.y * 0.6f)) o = -o;      // (outward: away from the paving)
                const glm::vec2 out = K.p[i] + o * rr.walk;
                const float yf = ground(K.p[i]) + 0.005f;
                const float yt = yf + road_walk::kKerbH + (road_walk::kDropH - road_walk::kKerbH) * K.drop[i];
                const float yo = ground(out);
                q.push_back({ glm::vec3(K.p[i].x, yf - 0.05f, K.p[i].y), glm::vec3(K.p[i].x, yt, K.p[i].y), glm::vec3(out.x, std::max(yt, yo + 0.02f), out.y), glm::vec3(out.x, std::min(yo, yt) - 0.1f, out.y) });
            }
            // A handrail on the causeway only. Keep both return corners and
            // the crossing at the highway clear for pedestrians.
            const bool causeway = rr.name=="harbor/access";
            bool rail_started=false;
            for (size_t i = 0; i + 1 < q.size(); ++i) {
                const Q& A = q[i]; const Q& B = q[i + 1];
                const glm::vec3 inward = glm::normalize(A.top_in - A.top_out);
                // The walking and wheel surfaces stay continuous across small details.
                // Build each cross section from its own outward vector, including on curves.
                const float width=glm::length(B.top_in-A.top_in);
                const auto offset=[&](const Q& q, float depth, float down) {
                    const glm::vec3 out(q.top_out.x-q.top_in.x,0,q.top_out.z-q.top_in.z);
                    return q.top_in+out*(depth/std::max(.01f,rr.walk))-up*down;
                };
                const auto at=[&](float t,float depth,float down) {
                    return glm::mix(offset(A,depth,down),offset(B,depth,down),t);
                };
                auto face=[&](float a,float b) {
                    quad(kerb_m,glm::mix(A.foot,B.foot,a),glm::mix(A.foot,B.foot,b),
                         at(b,0,.014f),at(a,0,.014f),inward,1.f);
                };
                // Every twelfth full-height stone has a cast iron inlet. The rear,
                // sill, soffit and two returns are visible between the bars.
                if (i%12==6 && width>.76f && K.drop[i]==0 && K.drop[i+1]==0) {
                    const float l=.5f-.29f/width, r=1-l;
                    face(0,l); face(r,1);
                    const auto slab=[&](game::LevelMesh& m,float a,float b,float depth,float h0,float h1) {
                        quad(m,at(a,depth,h0),at(a,depth,h1),at(b,depth,h1),at(b,depth,h0),inward,1.f);
                    };
                    slab(kerb_m,l,r,0,.014f,.034f);
                    slab(kerb_m,l,r,0,.107f,.17f);
                    slab(shade_m,l,r,.115f,.034f,.107f);
                    for (float h : {.034f,.107f})
                        quad(iron_m,at(l,0,h),at(r,0,h),at(r,.115f,h),at(l,.115f,h),h>.1f?up:-up,1.f);
                    const auto along=glm::normalize(B.top_in-A.top_in);
                    for (int j=0;j<=10;++j) {
                        const float t=glm::mix(l,r,j*.1f), a=t-.006f/width, b=t+.006f/width;
                        slab(iron_m,a,b,-.004f,.034f,.107f);
                        for (float u : {a,b}) {
                            const float back=(j==0 || j==10) ? .115f : .024f;
                            quad(iron_m,at(u,-.004f,.034f),at(u,-.004f,.107f),at(u,back,.107f),
                                 at(u,back,.034f),u==a?-along:along,1.f);
                        }
                    }
                } else face(0,1);
                // Quarter-round nose, stone cap, narrow isolation joint, paving.
                auto band=[&](game::LevelMesh& m,float u,float h,float v,float k,int n) {
                    quad(m,at(0,u,h),at(1,u,h),at(1,v,k),at(0,v,k),n?up:inward,1.f);
                };
                band(kerb_m,0,.014f,.004f,.004f,0);
                band(kerb_m,.004f,.004f,.014f,0,1);
                band(kerb_m,.014f,0,.165f,0,1);
                band(shade_m,.165f,0,.172f,0,1);
                // Cut the expansion joints into the paving instead of drawing a
                // coplanar overlay. Follow the actual crossfall at both ends.
                auto walk = [&](float t,float u) {
                    return glm::mix(at(t,.172f,0),glm::mix(A.top_out,B.top_out,t),u);
                };
                const int slabs=std::clamp(int(width/1.35f+.5f),1,6);
                const float seam=std::min(.025f,.012f/std::max(width,.01f));
                for (int j=0;j<slabs;++j) {
                    const float l=float(j)/slabs, r=float(j+1)/slabs, s=l+seam;
                    quad(shade_m,walk(l,0),walk(s,0),walk(s,1),walk(l,1),up,1.f);
                    quad(walk_m,walk(s,0),walk(r,0),walk(r,.91f),walk(s,.91f),up,1.8f);
                    quad(kerb_m,walk(s,.91f),walk(r,.91f),walk(r,1),walk(s,1),up,1.8f);
                }
                quad(kerb_m, A.top_out, B.top_out, B.base_out, A.base_out, -inward, 1.0f);            // its back, down to the land
                // Close both ends down into the verge. Follow the same
                // bevel and crossfall as the top, even at a dropped kerb.
                auto end_face=[&](const Q& end, const glm::vec3& along) {
                    const auto n=glm::normalize(glm::vec3(along.x,0,along.z));
                    const auto edge=offset(end,.014f,0);
                    const auto back=offset(end,.172f,0);
                    const auto base=end.foot-up*.16f;
                    const auto inner=offset(end,.014f,0)-up*(end.top_in.y-base.y);
                    const auto outer=offset(end,.172f,0)-up*(end.top_in.y-base.y);
                    quad(kerb_m,base,inner,edge,end.top_in-up*.014f,n,1.f);
                    quad(kerb_m,inner,outer,back,edge,n,1.f);
                    quad(kerb_m,outer,end.base_out,end.top_out,back,n,1.f);
                };
                if (i==0) end_face(A,A.top_in-B.top_in);
                if (i+2==q.size()) end_face(B,B.top_in-A.top_in);
                // SOLID (2026-12-11): the footway's top is a floor (road_walk::Floor) and, with the kerb's face, triangles of the
                // static world (g_hw_deck_tris: a wheel climbs the kerb or is held by it, a bolt strikes it, an NPC's foot ray
                // finds the paving); and no grass grows through it - a strip of the ground-cover registry, its middle line.
                g_road_walk_floor.add_quad(A.top_in, B.top_in, B.top_out, A.top_out);
                const auto solid = [](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 out) {      // (wound to face `out`)
                    if (glm::dot(glm::cross(b - a, c - a), out) < 0.0f) std::swap(b, c);
                    g_hw_deck_tris.push_back(a); g_hw_deck_tris.push_back(b); g_hw_deck_tris.push_back(c);
                };
                if (causeway && i+3<q.size() && glm::distance(A.top_in,pts.front())>28.f) {
                    const auto a=offset(A,rr.walk-.09f,0), b=offset(B,rr.walk-.09f,0);
                    const auto axis=glm::normalize(glm::cross(up,b-a));
                    const auto along=glm::cross(axis,up);
                    auto post=[&](glm::vec3 foot) {
                        obox(iron_m,foot+up*.54f,axis*.036f,up*.54f,along*.036f,1.f);
                        obox(iron_m,foot+up*.035f,axis*.075f,up*.035f,along*.075f,1.f);
                    };
                    if (!rail_started) post(a);
                    rail_started=true;
                    if ((i%2)==0 || i+4==q.size()) post(b);
                    for (float h : {.34f,.68f,1.08f}) {
                        float r=h>1.f?.039f:.018f;
                        obox(iron_m,(a+b)*.5f+up*h,axis*r,up*r,(b-a)*.5f,1.f);
                    }
                    solid(a,b,b+up*1.11f,inward);
                    solid(a,b+up*1.11f,a+up*1.11f,inward);
                }
                solid(A.top_in, B.top_in, B.top_out, up); solid(A.top_in, B.top_out, A.top_out, up);
                solid(A.foot, B.foot, B.top_in, inward); solid(A.foot, B.top_in, A.top_in, inward);
                {
                    cover::Strip st;
                    st.a = 0.5f * glm::vec2(A.top_in.x + A.top_out.x, A.top_in.z + A.top_out.z);
                    st.b = 0.5f * glm::vec2(B.top_in.x + B.top_out.x, B.top_in.z + B.top_out.z);
                    st.half = 0.5f * rr.walk + 0.1f;          // (and the back's skirt)
                    strips.push_back(st);
                }
                len += glm::distance(A.top_in, B.top_in);
            }
        }
    }
    cover::home().set("road_walks", strips);
    if (n_roads) log::infof("[walks] pavements along %d road(s), %.0f m of kerb", n_roads, double(len));
}

// THE INTERCHANGE'S RETAINING WALLS (2026-12-11, terr3; engine/ramp_wall.h - the rule, docs/ARCHITECTURE.md). Along every
// ramp where it lies on the ground (not on a flyover's deck), each side every 2 m: the ground as drawn across it; where
// it falls steeply from the ramp's level to a lower road's shelf, a concrete block from the asphalt's edge out to the
// wall's face, level with the ramp, a parapet on its outer edge, its face down into the lower ground. Built once with
// the bridges. Walkers keep the bounds. Cars and other Jolt bodies meet the mesh, including its ends.
// VIBE_NO_RAMP_WALLS=1: none (the bank as the ground draws it, to compare).
struct WallRun { int li; float side, s0, s1; };
std::vector<WallRun> g_wall_runs;
template <class Boxes, class Box>
void place_ramp_walls(game::LevelMesh& m, Boxes& boxes, float wl,
                      game::LevelMesh& steel, game::LevelMesh& paint, game::LevelMesh& asphalt, Box&& obox) {
    ramp_wall::slide_line={};
    g_wall_runs.clear();
    if (std::getenv("VIBE_NO_RAMP_WALLS")) return;      // VIBE_NO_RAMP_WALLS=1: no retaining walls along the interchange's ramps (the bank the ground draws, to compare)
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // (the wall being drawn: from here the finish has metres along it and metres below its top - bridge_finish.glsl)
    struct Frame { glm::vec3 p, t; float u, len, top0, top1; } fr{};
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out, bool solid=true) {
        glm::vec3 n = glm::cross(b - a, d - a);
        if (glm::dot(n, n) < 1e-10f) return;
        n = glm::normalize(n);
        if (glm::dot(n, out) < 0.0f) { std::swap(b, d); n = -n; }
        const bool across = std::abs(glm::dot(n, fr.t)) > 0.7f;      // (an end face: metres across)
        auto uv = [&](glm::vec3 p) {
            const glm::vec3 q = p - fr.p;
            const float al = glm::dot(glm::vec2(q.x, q.z), glm::vec2(fr.t.x, fr.t.z)), sd = q.x * fr.t.z - q.z * fr.t.x;
            const float top = glm::mix(fr.top0, fr.top1, std::clamp(al / std::max(fr.len, 0.1f), 0.0f, 1.0f));
            return std::abs(n.y) > 0.6f ? glm::vec2(fr.u + al, flyover_kit::cls(flyover_kit::kBeam) + std::abs(sd))
                                        : glm::vec2(across ? sd : fr.u + al, std::max(top - p.y, 0.0f));
        };
        const uint32_t i0 = uint32_t(m.verts.size());
        for (const glm::vec3& p : { a, b, c, d }) { const glm::vec2 t = uv(p); m.verts.push_back({ p, n, t.x, t.y }); }
        m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
        if (solid) for (const glm::vec3& p : { a, b, c, a, c, d }) g_hw_deck_tris.push_back(p);
    };
    const float cf_edge = highway::cross_fall(highway::kPaved);
    constexpr float kCoping = 0.05f, kWallRail = 0.30f;      // (the cap's top over the parapet, the rail over the cap)
    int n_walls = 0; float len = 0.0f;
    // (nothing grows or lies on the bank inside a wall - a stone of it stuck out of the concrete: engine/ground_cover.h. Short of the face
    //  by the margin that comes on top, so that what grows at the wall's foot stays)
    std::vector<cover::Strip> inside;
    for (int r = 0; r < 4; ++r) {
        const int li = highway::ramp_line(r);
        if (li < 0) continue;
        const float k = highway::line_width(li), edge = highway::kPaved * k;
        float s_lo = 0.0f, s_hi = 0.0f;
        if (!highway::road_range(highway::road_id(li), s_lo, s_hi)) continue;
        auto on_deck = [&](float s) {
            for (int b = 0; b < highway::span_count(); ++b) {
                int l; float a0, a1; highway::span(b, l, a0, a1);
                if (l == li && highway::span_kind(b) == 1 && s >= a0 - 2.0f && s <= a1 + 2.0f) return true;
            }
            return false;
        };
        struct St { glm::vec3 p; glm::vec3 rr, t; ramp_wall::Wall w; float s; };
        for (float sd : { -1.0f, 1.0f }) {
            std::vector<St> run, missed;      // (missed: one or two stations without a wall between two that have one - the wall goes on across them, not a slit in it)
            auto flush = [&]() {
                missed.clear();
                // (one or two stations where the wall jumps to the ramp's edge and back: its parapet stood across the shoulder)
                for (size_t i = 1; i + 1 < run.size(); ++i) {
                    const ramp_wall::Wall a = run[i - 1].w;
                    if (std::abs(run[i].w.face - a.face) < 1.5f) continue;
                    for (size_t j = i + 1; j <= i + 2 && j < run.size(); ++j) {
                        const ramp_wall::Wall b = run[j].w;
                        if (std::abs(b.face - a.face) > 1.0f) continue;
                        for (size_t k = i; k < j; ++k) {
                            const float f = float(k + 1 - i) / float(j + 1 - i);
                            run[k].w = { true, glm::mix(a.face, b.face, f), glm::mix(a.top, b.top, f), std::min(a.foot, b.foot) };
                        }
                        break;
                    }
                }
                if (run.size() >= 2) {
                    ++n_walls;
                    g_wall_runs.push_back({ li, sd, run.front().s, run.back().s });
                    for (size_t i = 0; i < run.size(); ++i) {
                        const St& A = run[i];
                        const glm::vec3 in_a = A.p + A.rr * (edge - 0.05f), out_a = A.p + A.rr * A.w.face, par_a = A.p + A.rr * (A.w.face - ramp_wall::kParapetW);
                        // Prefer a long diagonal with room to approach and slide.
                        // Use the very same face as the drawn concrete.
                        if (i>=11 && i+11<run.size()) {
                            float drift=0;
                            for (size_t j=i-11;j<=i+11;++j) {
                                const auto& s=run[j];
                                const auto q=s.p+s.rr*(s.w.face-ramp_wall::kParapetW);
                                drift=std::max(drift,std::abs(glm::dot(q-par_a,A.rr)));
                            }
                            const float score=std::min(std::abs(A.t.x),std::abs(A.t.z))-.25f*drift;
                            if (score>ramp_wall::slide_line.score)
                                ramp_wall::slide_line={par_a,A.t,-A.rr,score};
                        }
                        const ramp_wall::Section section{in_a,par_a,out_a,A.w.foot,A.w.top};
                        const St& Next = run[std::min(i + 1, run.size() - 1)];
                        fr = { A.p, i + 1 < run.size() ? glm::normalize(glm::vec3(Next.p.x - A.p.x, 0.0f, Next.p.z - A.p.z)) : A.t, 2.0f * float(i),
                               glm::distance(glm::vec2(A.p.x, A.p.z), glm::vec2(Next.p.x, Next.p.z)), A.w.top + ramp_wall::kParapet, Next.w.top + ramp_wall::kParapet };
                        // (a rail post on the coping at each station)
                        const glm::vec3 rail_a((par_a.x + out_a.x) * 0.5f, fr.top0 + kCoping, (par_a.z + out_a.z) * 0.5f);
                        obox(steel, rail_a + up * 0.008f, A.rr * 0.07f, up * 0.008f, A.t * 0.09f, 1.0f);
                        obox(steel, rail_a + up * (0.5f * kWallRail), A.rr * 0.030f, up * (0.5f * kWallRail), A.t * 0.010f, 1.0f);
                        obox(steel, rail_a + up * (0.5f * kWallRail), A.rr * 0.006f, up * (0.5f * kWallRail), A.t * 0.032f, 1.0f);
                        // A recessed marker plate faces traffic at each terminal.
                        // Follow the local tangent so the bars lean away from the lane.
                        if (i==0 || i+1==run.size()) {
                            const glm::vec3 o=i==0 ? -A.t : A.t;
                            section.cap(o,quad);
                            glm::vec3 c=(par_a+out_a)*.5f;
                            c.y=A.w.top+.46f;
                            obox(steel,c+o*.016f,A.rr*.154f,up*.349f,o*.020f,1.f);
                            for (int j=-1;j<=1;++j)
                                obox(paint,c+o*.042f+up*(float(j)*.203f),
                                     A.rr*.121f+up*.052f,up*.043f-A.rr*.0185f,o*.008f,1.f);
                        } else if (i%4==0) {
                            glm::vec3 c=par_a;
                            c.y=A.w.top+ramp_wall::kParapet-.14f;
                            obox(steel,c-A.rr*.009f,A.t*.144f,up*.072f,A.rr*.022f,1.f);
                            obox(paint,c-A.rr*.033f,A.t*.108f,up*.042f,A.rr*.006f,1.f);
                        }
                        if (i + 1 == run.size()) break;
                        const St& B = run[i + 1];
                        const glm::vec3 in_b = B.p + B.rr * (edge - 0.05f), out_b = B.p + B.rr * B.w.face, par_b = B.p + B.rr * (B.w.face - ramp_wall::kParapetW);
                        section.join({in_b,par_b,out_b,B.w.foot,B.w.top},A.rr,quad);
                        {
                            const float wide = std::max(0.5f * (A.w.face + B.w.face) - edge - cover::bake_reach(1.0f), 0.1f);
                            const glm::vec3 ca = A.p + A.rr * (edge + 0.5f * wide), cb = B.p + B.rr * (edge + 0.5f * wide);
                            inside.push_back({ glm::vec2(ca.x, ca.z), glm::vec2(cb.x, cb.z), 0.5f * wide });
                        }
                        // A WIDE TOP IS A HARD SHOULDER (2026-12-26): where the wall stands well out from the ramp the slab
                        // between them was a white terrace. Asphalt on it, a metre of concrete left before the parapet.
                        {
                            const float wa = A.w.face - edge, wb = B.w.face - edge;
                            if (std::min(wa, wb) > 3.0f) {
                                const float lift = 0.015f, oa = A.w.face - 1.35f, ob = B.w.face - 1.35f;
                                const glm::vec3 v[4] = { ramp_wall::Section::at(in_a, A.w.top + lift), ramp_wall::Section::at(in_b, B.w.top + lift),
                                                         ramp_wall::Section::at(B.p + B.rr * ob, B.w.top + lift), ramp_wall::Section::at(A.p + A.rr * oa, A.w.top + lift) };
                                const float u0 = (road_wear::kUv + 2.0f * float(i)) / 3.0f, u1 = u0 + fr.len / 3.0f, fl = road_wear::kRamp;      // (the ramp's own metres: road_wear.h)
                                const glm::vec2 t[4] = { { u0, (fl + edge) / 3.0f }, { u1, (fl + edge) / 3.0f }, { u1, (fl + ob) / 3.0f }, { u0, (fl + oa) / 3.0f } };
                                const uint32_t i0 = uint32_t(asphalt.verts.size());
                                for (int k4 = 0; k4 < 4; ++k4) asphalt.verts.push_back({ v[k4], up, t[k4].x, t[k4].y });
                                if (glm::cross(v[1] - v[0], v[3] - v[0]).y > 0.0f) asphalt.idx.insert(asphalt.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
                                else asphalt.idx.insert(asphalt.idx.end(), { i0, i0 + 2, i0 + 1, i0, i0 + 3, i0 + 2 });
                            }
                        }
                        // THE COPING AND ITS RAIL (2026-12-22): a cap that stands out 5 cm over both faces - its shadow line
                        // and its drip are what a parapet reads by - and a tube on the posts. Drawn only: the wall's own
                        // faces hold a car, its boxes a walker.
                        {
                            auto cope = [&](glm::vec3 par, glm::vec3 out, glm::vec3 rr, float top, glm::vec3 (&q)[4]) {
                                const glm::vec3 in(par.x - rr.x * 0.05f, top + kCoping, par.z - rr.z * 0.05f), ou(out.x + rr.x * 0.05f, top + kCoping, out.z + rr.z * 0.05f);
                                q[0] = in - up * 0.12f; q[1] = in; q[2] = ou; q[3] = ou - up * 0.12f;
                            };
                            glm::vec3 a[4], b[4];
                            cope(par_a, out_a, A.rr, fr.top0, a); cope(par_b, out_b, B.rr, fr.top1, b);
                            fr.top0 += kCoping; fr.top1 += kCoping;
                            quad(a[0], b[0], b[1], a[1], -A.rr, false); quad(a[1], b[1], b[2], a[2], up, false);
                            quad(a[2], b[2], b[3], a[3], A.rr, false);  quad(a[0], b[0], b[3], a[3], -up, false);
                            const glm::vec3 rail_b((par_b.x + out_b.x) * 0.5f, fr.top1, (par_b.z + out_b.z) * 0.5f);
                            flyover_kit::tube(steel, rail_a + up * kWallRail, rail_b + up * kWallRail, 0.045f, 10, 0.0f, true);
                            flyover_kit::tube(steel, rail_a + up * (0.5f * kWallRail), rail_b + up * (0.5f * kWallRail), 0.022f, 8, 0.0f, true);
                        }
                        // The buried skirt is behind the asphalt. Its exposed
                        // edge in a collision mesh catches the car on the shoulder.
                        using Cross=ramp_wall::Section;
                        quad(Cross::at(in_a,A.w.foot),Cross::at(in_b,B.w.foot),
                             Cross::at(in_b,B.w.top),Cross::at(in_a,A.w.top),-A.rr,false);
                        glm::vec3 lo = glm::min(glm::min(in_a, in_b), glm::min(out_a, out_b)), hi = glm::max(glm::max(in_a, in_b), glm::max(out_a, out_b));
                        boxes.push_back({ glm::vec3(lo.x, std::min(A.w.foot, B.w.foot), lo.z), glm::vec3(hi.x, std::min(A.w.top, B.w.top) - 0.03f, hi.z) });
                        // (the parapet: its own thin box, so a walker on the ramp is held by it and not by the whole block's box)
                        const glm::vec3 pl = glm::min(glm::min(par_a, par_b), glm::min(out_a, out_b)), ph = glm::max(glm::max(par_a, par_b), glm::max(out_a, out_b));
                        boxes.push_back({ glm::vec3(pl.x, std::min(A.w.top, B.w.top) - 0.03f, pl.z), glm::vec3(ph.x, std::max(A.w.top, B.w.top) + ramp_wall::kParapet, ph.z) });
                        len += glm::distance(A.p, B.p);
                    }
                }
                run.clear();
            };
            for (float s = s_lo + 1.0f; s <= s_hi - 1.0f; s += 2.0f) {
                glm::vec3 p; glm::vec2 d;
                if (!highway::point_on(li, s, p, d)) { flush(); continue; }
                const bool deck = on_deck(s);
                if (deck && run.empty()) continue;      // (under a deck only as the continuation of a wall begun on the ground)
                const glm::vec3 rr = glm::vec3(-d.y, 0.0f, d.x) * sd, t(d.x, 0.0f, d.y);
                const float o0 = edge + 0.1f;
                // (the face keeps off another road's verge: the first offset where a road that is not a ramp is nearer than kRoadClear)
                float face_at = -1.0f;
                std::vector<float> g;
                for (float o = o0; o <= o0 + 16.0f; o += ramp_wall::kStep) {
                    const glm::vec3 q = p + rr * o;
                    g.push_back(world_drawn_ground_height(q.x, q.z, wl, 9));
                    float dd, hh, ss; int l = -1;
                    if (face_at < 0.0f && highway::nearest(q.x, q.z, 12.0f, dd, hh, ss, l) && l != li && !highway::line_is_ramp(l) &&
                        std::abs(dd) * highway::line_width(l) < ramp_wall::kRoadClear) face_at = o;
                }
                // (under a flyover's first metres the field still holds the ramp's shelf - bridge_deck.h kShelfIn - and the step to
                //  the other road goes on under the deck: the wall follows it there, its top at that ground's level, not the deck's)
                float y = p.y + 0.05f - cf_edge + highway::ramp_lean(li, (p + rr * edge).x, (p + rr * edge).z);
                if (deck) y = std::min(y, std::max({ g[0], g[1], g[2] }));
                auto w = ramp_wall::find(g, o0, y, face_at);
                // Continue the parapet across gentle banks too. Keep merge tapers and
                // neighbouring carriageways clear, including the other slip lanes.
                if (!w.on && !deck && s > s_lo + 51.0f && s < s_hi - 51.0f) {
                    const glm::vec3 q = p + rr * (edge + 1.15f);
                    float h;
                    bool clear = !highway::other_paving(li, q.x, q.z, h) || std::abs(y - h) > 2.5f;
                    for (int j = 0; clear && j < 4; ++j) {
                        const int other = highway::ramp_line(j);
                        if (other < 0 || other == li) continue;
                        if (highway::deck_of(other, q.x, q.z, h) && std::abs(y - h) < 2.5f) clear = false;
                    }
                    if (clear) w = { true, edge + 0.86f, y - 0.02f, std::min(y, g[1]) - 0.45f };
                }
                if (!w.on) {
                    if (!run.empty() && missed.size() < 2) missed.push_back({ p, rr, t, w, s }); else flush();
                    continue;
                }
                const ramp_wall::Wall w0 = run.empty() ? w : run.back().w;
                for (size_t k = 0; k < missed.size(); ++k) {
                    const float f = float(k + 1) / float(missed.size() + 1);
                    missed[k].w = { true, glm::mix(w0.face, w.face, f), glm::mix(w0.top, w.top, f), std::min(w0.foot, w.foot) };
                    run.push_back(missed[k]);
                }
                missed.clear();
                run.push_back({ p, rr, t, w, s });
            }
            flush();
        }
    }
    cover::home().set("ramp_walls", inside);
    log::infof("[ramp walls] %d retaining walls along the interchange's ramps, %.0f m", n_walls, double(len));
}
// A CLIMBING RAMP'S OPEN SIDE (2026-12-29). From the gore's nose to the first metre of its wall a ramp lies up to a metre over the land beside it, too
// low for a wall and its parapet: the land stood up against the asphalt's edge as a steep strip a hand wide, in shadow black, its grass drawn out into
// stripes. There: a low concrete face with a hand's breadth of coping, from the asphalt's edge (as drawn: RampSurface) down into the land, just outside
// that strip. Made after the walls and the gores, where neither stands.
void place_ramp_sides(game::LevelMesh& m, float wl) {
    constexpr float kLow = 0.32f, kOut = 0.45f, kStep = 1.0f;      // (no face lower than this; how far out it stands; a station every metre)
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const RampSurface surf(wl);
    int n = 0; float len = 0.0f;
    for (int r = 0; r < 4; ++r) {
        const int li = highway::ramp_line(r);
        float s_lo = 0.0f, s_hi = 0.0f;
        if (li < 0 || !highway::road_range(highway::road_id(li), s_lo, s_hi)) continue;
        const float edge = highway::kPaved * highway::line_width(li);
        for (float sd : { -1.0f, 1.0f }) {
            struct St { glm::vec3 in, rr, t; float s, land; };
            std::vector<St> run;
            auto flush = [&]() {
                if (run.size() >= 4) {
                    ++n; len += run.back().s - run.front().s;
                    auto sec = [&](const St& S, glm::vec3 (&q)[3]) {
                        q[0] = S.in - up * 0.01f; q[1] = q[0] + S.rr * kOut; q[2] = glm::vec3(q[1].x, S.land - 0.25f, q[1].z);
                    };
                    auto face = [&](const glm::vec3 (&c)[4], glm::vec3 out, const glm::vec2 (&t)[4]) {
                        flyover_kit::quad(m, c[0], c[1], c[2], c[3], out, t[0], t[1], t[2], t[3]);
                        for (int k : { 0, 1, 2, 0, 2, 3 }) g_hw_deck_tris.push_back(c[k]);
                    };
                    const float top = flyover_kit::cls(flyover_kit::kEdge);      // (as a string course: dirt lies on it)
                    for (size_t i = 0; i < run.size(); ++i) {
                        const St& A = run[i];
                        glm::vec3 a[3], b[3];
                        sec(A, a);
                        const float s0 = A.s - run.front().s;
                        if (i == 0 || i + 1 == run.size())
                            face({ a[0], a[1], a[2], glm::vec3(a[0].x, a[2].y, a[0].z) }, i ? A.t : -A.t, { { 0.0f, 0.0f }, { kOut, 0.0f }, { kOut, a[1].y - a[2].y }, { 0.0f, a[1].y - a[2].y } });
                        if (i + 1 == run.size()) break;
                        const St& B = run[i + 1];
                        sec(B, b);
                        const float s1 = B.s - run.front().s;
                        face({ a[0], b[0], b[1], a[1] }, up, { { s0, top }, { s1, top }, { s1, top + kOut }, { s0, top + kOut } });
                        face({ a[1], b[1], b[2], a[2] }, A.rr, { { s0, 0.0f }, { s1, 0.0f }, { s1, b[1].y - b[2].y }, { s0, a[1].y - a[2].y } });
                    }
                }
                run.clear();
            };
            // (`gore`: the paved nose lies where the face would stand)
            auto station = [&](float s, St& S, bool& gore) {
                glm::vec3 p; glm::vec2 d;
                gore = false;
                if (!highway::point_on(li, s, p, d)) return false;
                bool taken = false;
                for (int b = 0; b < highway::span_count() && !taken; ++b) {
                    int l; float a0, a1; highway::span(b, l, a0, a1);
                    taken = l == li && highway::span_kind(b) == 1 && s >= a0 - 2.0f && s <= a1 + 2.0f;
                }
                for (const WallRun& W : g_wall_runs) taken = taken || (W.li == li && W.side == sd && s > W.s0 - 0.5f && s < W.s1 + 0.5f);
                const glm::vec3 rr = glm::vec3(-d.y, 0.0f, d.x) * sd;
                glm::vec3 in = p + rr * (edge - 0.02f);
                float y = 0.0f, h = 0.0f, land = 1e9f;
                for (float o : { 0.2f, kOut, kOut + 0.4f }) {
                    const glm::vec3 q = in + rr * o;
                    float d1, h1, s1; int l1 = -1;
                    gore = gore || (o <= kOut && ramp_gore_at(q.x, q.z, h));
                    taken = taken || (highway::nearest(q.x, q.z, 8.0f, d1, h1, s1, l1) && l1 != li && !highway::line_is_ramp(l1) && std::abs(d1) * highway::line_width(l1) < highway::kPaved + 0.1f);
                }
                if (taken || !surf(li, glm::vec2(in.x, in.z), y)) { gore = false; return false; }
                in.y = y;
                for (float o : { kOut, kOut + 0.4f, kOut + 0.8f }) land = std::min(land, world_drawn_ground_height(in.x + rr.x * o, in.z + rr.z * o, wl, 9));
                S = { in, rr, glm::vec3(d.x, 0.0f, d.y), s, land };
                return !gore && y - land >= kLow && y - land <= 3.0f;
            };
            // Where a face meets the nose it ends in it, not at the last whole metre: there was a dark gap between the two.
            auto to_gore = [&](float free, float in_gore) {
                St S{}; bool gore = false;
                for (int k = 0; k < 6; ++k) { const float mid = 0.5f * (free + in_gore); station(mid, S, gore); (gore ? in_gore : free) = mid; }
                station(in_gore + (in_gore > free ? 0.06f : -0.06f), S, gore);
                if (gore) { if (in_gore > free) run.push_back(S); else run.insert(run.begin(), S); }
            };
            bool gore_before = false;
            for (float s = s_lo + 1.0f; s <= s_hi - 1.0f; s += kStep) {
                St S{}; bool gore = false;
                if (station(s, S, gore)) {
                    run.push_back(S);
                    if (run.size() == 1 && gore_before) to_gore(s, s - kStep);
                } else {
                    if (gore && !run.empty()) to_gore(s - kStep, s);
                    flush();
                }
                gore_before = gore;
            }
            flush();
        }
    }
    log::infof("[ramp sides] %d low concrete faces along the interchange's ramps, %.0f m", n, double(len));
}
}  // namespace

void RoadFurnitureSys::place_bridges() {
    g_hw_deck_tris.clear();
    ramp_wall::walk_boxes={};
    g_hw_bridge_col_begin = g_hw_bridge_col_end = eng.world_.aabbs.size();
    struct ColEnd { decltype(eng.world_.aabbs)* v; ~ColEnd() { g_hw_bridge_col_end = v->size(); } };
    const int nb = highway::span_count();
    if (nb <= 0) return;
    const ColEnd col_end{ &eng.world_.aabbs };
    auto start = [](int tex, glm::vec3 tint, glm::vec4 emissive = glm::vec4(0.0f)) {
        game::LevelMesh m;
        m.tex_albedo = m.tex_normal = tex;
        m.tint = tint; m.fallback = tex >= 0 ? tint * 0.25f : tint;
        m.relief = 0.0f;
        m.emissive = glm::vec3(emissive); m.full_emissive = emissive.a > 0.5f;
        return m;
    };
    game::LevelMesh asphalt = start(kTexAsphalt, kRoadMeshTint);      // (the tone the road in the ground has)
    game::LevelMesh sheet_asphalt = start(kTexAsphalt, kRoadSheetTint);      // (a ramp's sheet: lying in the open it read lighter than the road in the ground beside it)
    game::LevelMesh concrete = start(24, glm::vec3(1.04f, 1.03f, 1.0f));
    game::LevelMesh paint = start(-1, glm::vec3(0.80f, 0.80f, 0.77f));
    game::LevelMesh steel = start(-5, glm::vec3(0.34f, 0.35f, 0.37f));
    game::LevelMesh amber = start(-19, glm::vec3(.96f,.45f,.025f), glm::vec4(1.7f,.58f,.02f,0.f));
    game::LevelMesh lamp = start(-1, glm::vec3(1.0f, 0.96f, 0.86f), glm::vec4(2.6f, 2.4f, 2.0f, 1.0f));

    // The interchange's flyovers and walls (flyover_kit.h): meshes of their own for each span, so one out of sight is not drawn.
    // VIBE_OLD_FLYOVERS=1: the plain box girder, square piers and thin railing of before 2026-12-22.
    static const bool old_fly = std::getenv("VIBE_OLD_FLYOVERS") != nullptr;      // VIBE_OLD_FLYOVERS=1: the interchange's flyovers as plain box girders with a thin railing, as before 2026-12-22 (a before / after picture)
    const glm::vec3 cast_tint(0.43f, 0.42f, 0.395f), zinc_tint(0.46f, 0.47f, 0.48f);
    auto new_kit = [&] {
        flyover_kit::Kit K;
        K.cast = start(flyover_kit::kTexConcreteCast, cast_tint); K.steel = start(flyover_kit::kTexGalvanised, zinc_tint);
        K.dark = start(-1, glm::vec3(0.022f, 0.022f, 0.024f)); K.amber = start(-19, glm::vec3(.96f,.45f,.025f), glm::vec4(1.7f,.58f,.02f,0.f));
        return K;
    };
    std::vector<flyover_kit::Kit> kits;
    // A quad a-b-c-d whose face looks the way `out` points. uv: (ua, va) .. (ub, vb) over it.
    auto quad = [](game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out, glm::vec2 uv0, glm::vec2 uv1) {
        glm::vec3 n = glm::cross(b - a, d - a);
        if (glm::dot(n, n) < 1e-10f) n = glm::cross(b - a, c - a);      // (a and d in one point: a deck's tapered end)
        if (glm::dot(n, n) < 1e-10f) return;
        n = glm::normalize(n);
        glm::vec2 ta(uv0.x, uv0.y), tb(uv0.x, uv1.y), tc(uv1.x, uv1.y), td(uv1.x, uv0.y);
        if (glm::dot(n, out) < 0.0f) { std::swap(b, d); std::swap(tb, td); n = -n; }
        const uint32_t i0 = uint32_t(m.verts.size());
        m.verts.push_back({ a, n, ta.x, ta.y }); m.verts.push_back({ b, n, tb.x, tb.y });
        m.verts.push_back({ c, n, tc.x, tc.y }); m.verts.push_back({ d, n, td.x, td.y });
        m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3 });
    };
    // A box given by its centre and three half-axes.
    auto obox = [&](game::LevelMesh& m, glm::vec3 c, glm::vec3 ax, glm::vec3 ay, glm::vec3 az, float tile) {
        const glm::vec2 u0(0.0f), u1(glm::length(ax) * 2.0f / tile, glm::length(ay) * 2.0f / tile), u2(glm::length(az) * 2.0f / tile, glm::length(ay) * 2.0f / tile);
        quad(m, c + az - ax - ay, c + az - ax + ay, c + az + ax + ay, c + az + ax - ay, az, u0, glm::vec2(u1.y, u1.x));
        quad(m, c - az - ax - ay, c - az - ax + ay, c - az + ax + ay, c - az + ax - ay, -az, u0, glm::vec2(u1.y, u1.x));
        quad(m, c + ax - az - ay, c + ax - az + ay, c + ax + az + ay, c + ax + az - ay, ax, u0, glm::vec2(u2.y, u2.x));
        quad(m, c - ax - az - ay, c - ax - az + ay, c - ax + az + ay, c - ax + az - ay, -ax, u0, glm::vec2(u2.y, u2.x));
        quad(m, c + ay - ax - az, c + ay - ax + az, c + ay + ax + az, c + ay + ax - az, ay, u0, glm::vec2(u2.x, u1.x));
        quad(m, c - ay - ax - az, c - ay - ax + az, c - ay + ax + az, c - ay + ax - az, -ay, u0, glm::vec2(u2.x, u1.x));
    };
    struct St { glm::vec3 p; glm::vec3 t, r; float s; float w = 1.0f; float f[2] = { 1.0f, 1.0f }; float dy[5] = {}; };      // dy: a sheet's height over its own section - middle, either edge, either knee      // w: a deck's end taper (bridge_deck::end_taper);      // f: a slip lane's taper - the share of its half width paved on the -r / +r side (engine/ramp_taper.h)
    // THE TAPERS (2026-12-12; engine/ramp_taper.h): where a ramp begins or ends as a lane on the course's or the south
    // highway's shoulder its sheet's outer edge runs out from the road's edge line over 50 m (it began square).
    // VIBE_NO_RAMP_TAPER=1: square ends, as before.
    static const bool no_taper = std::getenv("VIBE_NO_RAMP_TAPER") != nullptr;      // VIBE_NO_RAMP_TAPER=1: a slip lane's sheet begins and ends square at full width, as before 2026-12-12 (a before / after picture)
    std::vector<glm::vec2> taper_road_pts[2];
    std::vector<ramp_taper::Road> taper_roads;
    {
        const char* ids[2] = { "course", "south" };
        for (int q = 0; q < 2; ++q) {
            const int rl = highway::road_line(ids[q]);
            if (rl < 0) continue;
            for (const glm::vec3& p : highway::line_points(rl)) taper_road_pts[q].push_back(glm::vec2(p.x, p.z));
            taper_roads.push_back({ &taper_road_pts[q], highway::kPaved * highway::line_width(rl), highway::line_width(rl) });
        }
    }
    constexpr float kKnee = 0.7f;                                     // a sheet's halves have a point here on their way to the edge (a share of the half)
    const float cf_road = highway::cross_fall(highway::kPaved);       // the asphalt's edge lies this far under the crown
    // THE RAMPS' MARKINGS ARE PAINT (2026-12-11; engine/road_paint.h): their edge lines are in levels/city/world/home.paint, which
    // vibe_roadbake writes with the gores where they leave and join the course and the south highway; here only the
    // other decks' and sheets' lines are made. With VIBE_NO_PAINT=1, or without the file, the ramps keep their mesh lines.
    const char* no_paint = std::getenv("VIBE_NO_PAINT");
    const bool ramps_painted = !(no_paint && std::atoi(no_paint) != 0) && res::exists("asset:world/home.paint");
    for (int b = 0; b < nb; ++b) {
        float s0 = 0.0f, s1 = 0.0f;
        int line = 0;
        highway::span(b, line, s0, s1);
        // A SLIP LANE or a COVER (highway.cpp Span::kind 2, 3): a sheet of asphalt on the ground - its surface, a
        // skirt down either edge, its paint; no girder, parapet, pier or lamp.
        const int   kind = highway::span_kind(b);
        const bool  slab = kind >= 2;
        const bool  fly = kind == 1 && !old_fly;
        // A road's bridge is as wide as the road (highway.h add_line: `width`): the coast
        // road's has 5.5 m of asphalt each side of the crown and a walkway of 1.1 m; a lane's
        // has its 2 m, a kerb to keep a wheel on it, and no walkway, lamps or centre line.
        const float wk = highway::line_width(line);
        const bool  lane = wk < 0.75f;
        const bool  cut = std::abs(wk - highway::kCutK) < 0.005f;      // (the hill track's: a plain concrete deck - no asphalt, no paint)
        const float kPave = highway::kPaved * wk;
        // [roads 2026-12-05] (a cut track's deck falls as its bed does - cut_track::fall, highway::deck: with the highway's 2 %
        //  its edge lay 4 cm under the track's bed where the deck runs onto the land)
        const float cf = cut ? cut_track::fall(kPave, wk) : cf_road;
        const float kHalf = kPave + (lane ? 0.55f : 1.1f);
        const float kWeb0 = kHalf * 0.5f, kWeb1 = kHalf * 0.36f, kDeep = lane ? 1.35f : 2.25f;
        auto point_along = [&](float s, glm::vec3& p, glm::vec2& d) { return highway::point_on(line, s, p, d); };
        std::vector<St> st;
        // (The deck runs 6 m onto the land at either end, a hair above the road there: the
        //  road in the ground fades out over the last metres before the span, and the
        //  two never met - a gap of grass and a dark line across the lanes.)
        const float kOn = slab ? 0.5f : 6.0f;
        // Include both ends exactly. A fixed stride could leave the last two
        // metres of a slip lane short of the adjoining sheet and its paint.
        const int steps = std::max(1, int(std::ceil((s1 - s0 + 2*kOn) / (slab ? 1.f : 2.f))));
        for (int step = 0; step <= steps; ++step) {
            const float s = glm::mix(s0-kOn, s1+kOn, float(step)/float(steps));
            glm::vec3 p; glm::vec2 d;
            if (!point_along(s, p, d)) continue;
            if (slab) {
                glm::vec3 a,b; glm::vec2 unused;
                if (point_along(s-1.6f,a,unused) && point_along(s+1.6f,b,unused)) {
                    const glm::vec2 tangent(b.x-a.x,b.z-a.z);
                    if (glm::dot(tangent,tangent) > .01f) d = glm::normalize(tangent);
                }
            }
            // (a sheet lies 5 cm over the ground's road - and where it ENDS on a road that was a lip across the lanes, a dark
            //  line with a shadow under it (the south highway's first metres, 2026-12-11): over its last 8 m it comes down to
            //  1 cm, as a deck's overrun does. VIBE_SHEET_LIP=1: the lip as before)
            static const bool sheet_lip = std::getenv("VIBE_SHEET_LIP") != nullptr;      // VIBE_SHEET_LIP=1: a ramp's asphalt sheet ends 5 cm over the road it joins, as before 2026-12-11 (a before / after picture)
            const float to_end = std::min(s - (s0 - kOn), (s1 + kOn) - s);
            p.y += slab ? 0.05f * (sheet_lip ? 1.0f : glm::clamp(to_end / 8.0f, 0.2f, 1.0f)) : 0.03f * glm::clamp(to_end / 2.0f, 0.35f, 1.0f);
            // THE DECK'S ENDS (2026-12-12, terr3; bridge_deck.h end_taper): over its overrun onto the land the walkway narrows to
            // nothing, the kerb sinks into the asphalt and the railing comes down to the deck - the deck was a box cut off
            // square across the road, its walkways, fascias and rails ending in mid-air beside the road in the ground.
            // VIBE_SQUARE_DECK_ENDS=1: as before.
            static const bool square_ends = std::getenv("VIBE_SQUARE_DECK_ENDS") != nullptr;      // VIBE_SQUARE_DECK_ENDS=1: a bridge's or flyover's deck ends square, walkway and railing at full size to its last metre, as before 2026-12-12 (a before / after picture)
            const float w = slab || square_ends ? 1.0f : bridge_deck::end_taper(s0 - kOn, s1 + kOn, kOn, s);
            st.push_back({ p, glm::vec3(d.x, 0.0f, d.y), glm::vec3(-d.y, 0.0f, d.x), s, w });
        }
        if (st.size() < 3) continue;
        if (slab && !no_taper && highway::line_is_ramp(line)) {
            std::vector<glm::vec2> rp;
            for (const glm::vec3& p : highway::line_points(line)) rp.push_back(glm::vec2(p.x, p.z));
            const ramp_taper::Ramp tp = ramp_taper::make(rp, kPave, taper_roads);
            // (a ramp that becomes a lane of the highway lies as the highway does: ramp_taper.h Merge)
            for (St& S : st) {
                ramp_taper::Merge mg; float mu = 0.0f;
                const float mw = tp.merged(glm::vec2(S.p.x, S.p.z), mg, mu);
                if (mw <= 0.0f) continue;
                S.dy[0] = -mw * highway::cross_fall(mg.d);
                for (int q = 0; q < 2; ++q) S.dy[1 + q] = mw * (cf - highway::cross_fall(std::abs(mg.d - kPave * ((q ? 1.0f : -1.0f) == mg.side ? 1.0f : -1.0f))));
            }
            if (tp.end[0].on || tp.end[1].on)
                for (St& S : st) for (int q = 0; q < 2; ++q) S.f[q] = tp.half_at(glm::vec2(S.p.x, S.p.z), q ? 1.0f : -1.0f) / kPave;
            // (... and one on a road's shoulder in that road's slope, begun just inside the rim of that road's asphalt: highway.h ramp_lean, as
            //  the wheels feel it - deck_of)
            for (St& S : st) {
                float inner = 0.0f, side = 0.0f;
                highway::ramp_lean(line, S.p.x, S.p.z, &inner, &side);
                if (side != 0.0f) S.f[side > 0.0f ? 1 : 0] = glm::max(inner / kPave, 0.05f);
                for (int q : { 0, 1 }) S.dy[3 + q] = glm::mix(S.dy[0], S.dy[1 + q], kKnee);
                for (int q = 0; q < 5; ++q) {
                    const glm::vec3 at = S.p + S.r * (q == 0 ? 0.0f : (q % 2 ? -S.f[0] : S.f[1]) * kPave * (q > 2 ? kKnee : 1.0f));
                    S.dy[q] += highway::ramp_lean(line, at.x, at.z);
                }
            }
        }
        // (a slip lane: the side the road it runs beside is on - the line between the two is a broken one)
        // (per station: +1 / -1 the side a road runs close beside it on, 0 none)
        auto inner_at = [&](const St& M) {
            if (!slab) return 0.0f;
            for (float sd : { -1.0f, 1.0f }) {
                float d1, h1, a1; int l1 = 0;
                const glm::vec3 q = M.p + M.r * (sd * (kPave + 1.2f));
                if (highway::nearest(q.x, q.z, 8.0f, d1, h1, a1, l1) && l1 != line && !highway::line_is_ramp(l1) && std::abs(d1) * highway::line_width(l1) < highway::kPaved - 0.2f) return sd;
            }
            return 0.0f;
        };
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        // A RAMP'S OWN METRES (2026-12-29; road_wear.h kRamp): along it from its start and across it from its middle, so that its wheel tracks,
        // patches and cracks run with it. (By the world's place alone the shader asked the field, which has the road beside it.) Where a road
        // lies close beside it that edge is no edge: wheels cross it, no dust gathers.
        const bool ramp = highway::line_is_ramp(line);
        std::vector<float> beside(st.size(), 0.0f);
        float ramp_s0 = 0.0f;
        if (ramp) {
            ramp_s0 = s0;
            for (int q = 0; q < nb; ++q) { int l2 = 0; float a = 0.0f, e = 0.0f; highway::span(q, l2, a, e); if (l2 == line) ramp_s0 = std::min(ramp_s0, a); }
            for (size_t i = 0; i < st.size(); ++i) beside[i] = inner_at(st[i]);
        }
        auto on_ramp = [&](size_t i, float o) {
            return glm::vec2(road_wear::kUv + st[i].s - ramp_s0, road_wear::kRamp + (beside[i] * o > 0.0f ? 0.76f : 1.0f) * o) / 3.0f;
        };
        flyover_kit::Kit kit = new_kit();
        std::vector<flyover_kit::Station> fst;      // (metres along by two a station: a rail post at each even metre)
        if (fly) for (const St& S : st) fst.push_back({ S.p, S.t, S.r, 2.0f * float(fst.size()), S.w });
        // -- the deck, station to station: each profile segment a strip --
        struct Seg { float o0, y0, o1, y1; int mat; glm::vec2 out; float tile; };       // (offset across, height from the crown)
        // (per station: `w` 1 the whole section, toward 0 the walkway's width and the kerb's height go to nothing)
        auto prof_at = [&](float w) {
        std::vector<Seg> prof;
        const float kHalf_w = kPave + (kHalf - kPave) * w, kerb_w = 0.15f * w;
        for (float sd : { -1.0f, 1.0f }) {
            if (slab) {
                prof.push_back({ 0.0f, 0.0f, sd * kPave * kKnee, -cf * kKnee, 0, { 0.0f, 1.0f }, 3.0f });
                prof.push_back({ sd * kPave * kKnee, -cf * kKnee, sd * kPave, -cf, 0, { 0.0f, 1.0f }, 3.0f });
                prof.push_back({ sd * kPave, -cf, sd * kPave, -cf - 0.5f, 0, { sd, 0.0f }, 3.0f });
                continue;
            }
            prof.push_back({ 0.0f, 0.0f, sd * kPave, -cf, cut ? 1 : 0, { 0.0f, 1.0f }, 3.0f });              // asphalt (a cut track: concrete)
            prof.push_back({ sd * kPave, -cf, sd * kPave, -cf + kerb_w, 1, { -sd, 0.0f }, 4.0f }); // kerb
            prof.push_back({ sd * kPave, -cf + kerb_w, sd * kHalf_w, -cf + kerb_w, 1, { 0.0f, 1.0f }, 4.0f });  // walkway
            if (fly) continue;      // (edge, soffit, beams: flyover_kit::deck_bay)
            prof.push_back({ sd * kHalf_w, -cf + kerb_w, sd * kHalf_w, -0.62f, 1, { sd, 0.0f }, 4.0f });                   // fascia
            prof.push_back({ sd * kHalf_w, -0.62f, sd * kWeb0, -0.86f, 1, { 0.0f, -1.0f }, 4.0f });                     // cantilever soffit
            prof.push_back({ sd * kWeb0, -0.86f, sd * kWeb1, -kDeep, 1, { sd, -0.2f }, 4.0f });                       // the girder's web
            prof.push_back({ sd * kWeb1, -kDeep, 0.0f, -kDeep, 1, { 0.0f, -1.0f }, 4.0f });                           // its bottom
        }
        return prof;
        };
        for (size_t i = 0; i + 1 < st.size(); ++i) {
            const St& A = st[i]; const St& B = st[i + 1];
            const std::vector<Seg> prof = prof_at(std::max(A.w, B.w)), prof_a = prof_at(A.w), prof_b = prof_at(B.w);
            for (size_t gi = 0; gi < prof.size(); ++gi) {
                const Seg& g = prof[gi]; const Seg& ga = prof_a[gi]; const Seg& gb = prof_b[gi];
                game::LevelMesh& m = g.mat == 0 ? (slab ? sheet_asphalt : asphalt) : concrete;
                // (a slip lane's taper: that side's half narrower - its edge and skirt move in, on the same cross fall)
                const int   hs = (g.o1 != 0.0f ? g.o1 : g.o0) > 0.0f ? 1 : 0;
                const float fa = A.f[hs], fb = B.f[hs];
                auto ty = [&](float y, float f, float o) { return y == 0.0f ? 0.0f : y + cf * (1.0f - f) * (std::abs(o) < 0.99f * kPave ? kKnee : 1.0f); };
                // (... and a deck's end: each station its own section - ga, gb)
                auto dy = [&](const St& S, float o) { return S.dy[o == 0.0f ? 0 : (o < 0.0f ? 1 : 2) + (slab && std::abs(o) < 0.99f * kPave ? 2 : 0)]; };
                const glm::vec3 a0 = A.p + A.r * (ga.o0 * fa) + up * (ty(ga.y0, fa, ga.o0) + dy(A, ga.o0)), a1 = A.p + A.r * (ga.o1 * fa) + up * (ty(ga.y1, fa, ga.o1) + dy(A, ga.o1));
                const glm::vec3 b0 = B.p + B.r * (gb.o0 * fb) + up * (ty(gb.y0, fb, gb.o0) + dy(B, gb.o0)), b1 = B.p + B.r * (gb.o1 * fb) + up * (ty(gb.y1, fb, gb.o1) + dy(B, gb.o1));
                const float w0 = (std::abs(g.o0) + std::abs(g.y0)) / g.tile, w1 = w0 + glm::distance(a0, a1) / g.tile;
                quad(m, a0, b0, b1, a1, A.r * g.out.x + up * g.out.y, glm::vec2(w0, A.s / g.tile), glm::vec2(w1, B.s / g.tile));
                if (ramp && g.mat == 0 && g.out.y > 0.5f && m.verts.size() >= 4 && m.verts[m.verts.size() - 4].p == a0) {
                    const glm::vec2 t[4] = { on_ramp(i, ga.o0 * fa), on_ramp(i + 1, gb.o0 * fb), on_ramp(i + 1, gb.o1 * fb), on_ramp(i, ga.o1 * fa) };
                    auto* v = &m.verts[m.verts.size() - 4];
                    const bool turned = v[1].p != b0;      // (quad turns it to face up)
                    for (int k = 0; k < 4; ++k) { const glm::vec2 q = t[turned ? (4 - k) % 4 : k]; v[k].u = q.x; v[k].v = q.y; }
                }
            }
            // markings: the edge lines, and the centre line's dashes (3 m in every 12)
            for (float sd : { -1.0f, 1.0f }) {
                if (cut || (ramps_painted && highway::line_is_ramp(line))) break;
                if (const float inner = inner_at(A); inner != 0.0f && sd == inner && (i % 3) != 0) continue;
                // (where the road in the ground has it: at 5.1 m, as it was, every bridge's edge lines stood 1.35 m beside the road's)
                const float ln = ramp_taper::kRoadLine * wk;
                const float o0 = sd * (lane ? kPave - 0.31f : ln - 0.075f), o1 = sd * (lane ? kPave - 0.21f : ln + 0.075f), y = -highway::cross_fall(lane ? 5.1f : ramp_taper::kRoadLine) + 0.012f;
                quad(paint, A.p + A.r * o0 + up * y, B.p + B.r * o0 + up * y, B.p + B.r * o1 + up * y, A.p + A.r * o1 + up * y, up, glm::vec2(0.0f), glm::vec2(1.0f));
            }
            // Clip paint to the same three metres in twelve as the ground shader.
            // A whole station at a time used to stretch dashes on curved spans.
            if (!lane && !cut && std::abs(B.s-A.s)>.001f) {
                const float lo=std::min(A.s,B.s),hi=std::max(A.s,B.s);
                auto stripe=[&](float s,float side) {
                    const float u=(s-A.s)/(B.s-A.s);
                    return glm::mix(A.p,B.p,u)+glm::mix(A.r,B.r,u)*side+up*.012f;
                };
                for (float mark=12.f*std::floor(lo/12.f);mark<hi;mark+=12.f) {
                    const float l=std::max(mark,lo), r=std::min(mark+3.f,hi);
                    if (r-l<.002f) continue;
                    quad(paint,stripe(l,-.075f),stripe(r,-.075f),stripe(r,.075f),stripe(l,.075f),up,glm::vec2(0.f),glm::vec2(1.f));
                }
            }
            if (fly) flyover_kit::deck_bay(kit, fst[i], fst[i + 1], kPave, kHalf, cf, int(i));
            // the railing: a post every 2 m, a hand rail and two below it
            for (float sd : { -1.0f, 1.0f }) {
                if (slab || fly) break;
                // (at a deck's end the railing comes down with the taper: it stands on what is left of the walkway, its height by w)
                auto rail_foot = [&](const St& P) {
                    const float hw = kPave + (kHalf - kPave) * P.w;
                    return P.p + P.r * (sd * (hw - std::min(0.16f, 0.5f * (hw - kPave) + 0.08f))) + up * (-cf + 0.15f * P.w);
                };
                const glm::vec3 a = rail_foot(A), bb = rail_foot(B);
                if (A.w > 0.05f) obox(steel, a + up * (0.55f * A.w), A.r * 0.035f, up * (0.55f * A.w), A.t * 0.035f, 1.0f);
                if (A.w>.85f) {
                    obox(steel,a+up*.026f,A.r*.096f,up*.026f,A.t*.113f,1.f);
                    if (i%4==0) {
                        const glm::vec3 bracket=a+up*(A.w*.925f);
                        obox(steel,bracket,A.r*.086f,up*.102f,A.t*.048f,1.f);
                        if (kind == 1) {
                            // Unlit flyovers bend away from the headlamps. Wrap the amber lens
                            // around both ends of the bracket so it reads along the deck too.
                            obox(amber,bracket-A.r*(sd*.028f),A.r*.068f,up*.075f,A.t*.057f,1.f);
                        } else {
                            obox(paint,bracket-A.r*(sd*.087f),A.r*.005f,up*.076f,A.t*.038f,1.f);
                        }
                    }
                }
                if (std::max(A.w, B.w) < 0.05f) continue;
                for (const glm::vec2 rl : { glm::vec2(1.10f, 0.04f), glm::vec2(0.72f, 0.02f), glm::vec2(0.36f, 0.02f) }) {
                    const glm::vec3 ra = a + up * (rl.x * A.w), rb = bb + up * (rl.x * B.w);
                    const glm::vec3 mid = 0.5f * (ra + rb), half = 0.5f * (rb - ra);
                    const glm::vec3 across = glm::normalize(glm::cross(up, half));
                    obox(steel, mid, across * rl.y, glm::normalize(glm::cross(half, across)) * rl.y, half, 1.0f);
                }
            }
        }
        // -- the ends of the girder, the abutments, the piers --
        for (const St* e : { &st[std::min<size_t>(3, st.size() - 1)], &st[st.size() - 1 - std::min<size_t>(3, st.size() - 1)] }) {
            if (slab) break;
            const float gn = world_ground_height(e->p.x, e->p.z, eng.rt_.water_level, 9);
            const float top = e->p.y - 0.62f, bot = std::min(gn, eng.rt_.water_level) - 2.5f;
            obox(concrete, e->p + up * (0.5f * (top + bot) - e->p.y), e->r * (kHalf + 0.5f), up * (0.5f * (top - bot)), e->t * 0.9f, 4.0f);
        }
        // A FLYOVER'S ABUTMENT (2026-12-12, terr3; bridge_deck.h square_end, kAbutIn; highway.cpp past_flyover_end). Where a
        // ramp goes up onto its flyover its shelf ends square across the road, and the ground under the deck is the land's or
        // the next road's - metres lower where that road lies in a cut: the shelf's end is a face under the deck's first
        // metres (the field has 4 m texels: a slope of one texel). A block of concrete stands in it, as under any flyover: from
        // a metre before the span's end to kAbutIn under the deck, a little wider than the road's level shelf, its top under
        // the deck's slab, its foot a metre in the lowest ground round it. Only where the ground does fall away (a flyover
        // that leaves a hillside at grade has none). Solid as the deck is: triangles of the static world.
        static const bool no_abut = std::getenv("VIBE_NO_FLYOVER_ABUTMENTS") != nullptr;      // VIBE_NO_FLYOVER_ABUTMENTS=1: no concrete block under a flyover's foot (the bare end of the ramp's shelf, to compare)
        for (int e = 0; kind == 1 && !no_abut && e < 2; ++e) {
            const float s_end = e == 0 ? s0 : s1, into = e == 0 ? 1.0f : -1.0f;
            const float hw = std::max(kHalf + 0.5f, 4.5f + bridge_deck::kAbutSide);      // (a ramp's shelf is level 4.5 m from its line: highway.cpp bake)
            struct Ab { glm::vec3 p, r; float top; };
            std::vector<Ab> ab;
            float side[2] = { hw, hw };      // (left, right: never within 1.5 m of another road's asphalt - it is solid)
            float g_lo = 1e9f, g_back = -1e9f, g_in = 1e9f;
            for (float a = -bridge_deck::kAbutBack; a <= bridge_deck::kAbutIn + 0.01f; a += 1.0f) {
                glm::vec3 p; glm::vec2 d;
                if (!point_along(s_end + into * a, p, d)) continue;
                const glm::vec3 r(-d.y, 0.0f, d.x);
                for (float o : { -hw, -0.5f * hw, 0.0f, 0.5f * hw, hw }) {
                    const float g = world_drawn_ground_height(p.x + r.x * o, p.z + r.z * o, eng.rt_.water_level, 9);
                    g_lo = std::min(g_lo, g);
                    if (a < 0.0f && std::abs(o) < 0.1f) g_back = std::max(g_back, g);
                    if (a > bridge_deck::kAbutIn - 1.5f) g_in = std::min(g_in, g);
                }
                for (int k = 0; k < 2; ++k)
                    for (float o = kHalf; o < side[k]; o += 0.25f) {
                        const glm::vec3 q = p + r * ((k ? 1.0f : -1.0f) * (o + 1.5f));
                        float d, h, s; int li = -1;
                        if (highway::nearest(q.x, q.z, 8.0f, d, h, s, li) && li != line && std::abs(d) * highway::line_width(li) < highway::kPaved) { side[k] = o; break; }
                    }
                ab.push_back({ p, r, p.y - 0.64f });
            }
            if (ab.size() < 3 || g_back - g_in < 0.8f) continue;
            const float bot = g_lo - 1.0f;
            auto face = [&](glm::vec3 q0, glm::vec3 q1, glm::vec3 q2, glm::vec3 q3, glm::vec3 out) {
                if (fly) {
                    const float l = glm::distance(glm::vec2(q0.x, q0.z), glm::vec2(q1.x, q1.z)), v = std::abs(out.y) > 0.5f ? flyover_kit::cls(flyover_kit::kBeam) : 0.0f, h = glm::distance(q1, q2);
                    flyover_kit::quad(kit.cast, q0, q1, q2, q3, out, { 0.0f, v + h }, { l, v + h }, { l, v }, { 0.0f, v });
                } else
                quad(concrete, q0, q1, q2, q3, out, glm::vec2(0.0f), glm::vec2(glm::distance(q0, q1) / 4.0f, glm::distance(q1, q2) / 4.0f));
                glm::vec3 b1 = q1, d1 = q3;
                if (glm::dot(glm::cross(b1 - q0, q2 - q0), out) < 0.0f) std::swap(b1, d1);
                for (const glm::vec3& v : { q0, b1, q2, q0, q2, d1 }) g_hw_deck_tris.push_back(v);
            };
            auto at = [](const Ab& A, float o, float y) { return glm::vec3(A.p.x + A.r.x * o, y, A.p.z + A.r.z * o); };
            for (size_t k = 0; k + 1 < ab.size(); ++k) {
                const Ab& A = ab[k]; const Ab& B = ab[k + 1];
                face(at(A, -side[0], A.top), at(B, -side[0], B.top), at(B, side[1], B.top), at(A, side[1], A.top), up);                  // the top, under the deck
                for (int k2 = 0; k2 < 2; ++k2) {
                    const float sd = k2 ? 1.0f : -1.0f, o = sd * side[k2];
                    face(at(A, o, bot), at(B, o, bot), at(B, o, B.top), at(A, o, A.top), A.r * sd);      // the sides
                }
            }
            for (const Ab* E : { &ab.front(), &ab.back() }) {
                const glm::vec3 t = glm::normalize(ab.back().p - ab.front().p) * (E == &ab.front() ? -1.0f : 1.0f);
                face(at(*E, -side[0], bot), at(*E, side[1], bot), at(*E, side[1], E->top), at(*E, -side[0], E->top), glm::vec3(t.x, 0.0f, t.z));      // the two faces across
            }
            log::infof("[bridge] %d: a flyover's abutment at (%.0f, %.1f, %.0f): %.1f m wide, the ground falls %.1f m under the deck's first %.0f m",
                       b, double(ab.front().p.x), double(ab.front().top), double(ab.front().p.z), double(side[0] + side[1]), double(g_back - g_in), double(bridge_deck::kAbutIn));
        }
        const float len = st.back().s - st.front().s;
        const int   n_piers = slab ? 0 : std::max(0, int(std::round(len / (lane ? 22.0f : 30.0f))) - 1);
        int n_narrow = 0;
        for (int k = 1; k <= n_piers; ++k) {
            const size_t at_k = std::min(st.size() - 1, size_t(std::round(float(k) * float(st.size() - 1) / float(n_piers + 1))));
            const St& P = st[at_k];
            if (fly) {      // (half way along each bay a cross beam; over the piers one too, below)
                const size_t half_bay = size_t(std::round(0.5f * float(st.size() - 1) / float(n_piers + 1)));
                if (at_k >= half_bay + 3) flyover_kit::cross_beam(kit, fst[at_k - half_bay], kHalf, 0.10f);
                if (k == n_piers && at_k + half_bay + 3 < fst.size()) flyover_kit::cross_beam(kit, fst[at_k + half_bay], kHalf, 0.10f);
                if (k % 3 == 1) flyover_kit::road_joint(kit, fst[at_k], kPave, cf);
            }
            const float gn = world_ground_height(P.p.x, P.p.z, eng.rt_.water_level, 9);
            const float top = P.p.y - kDeep, bot = std::min(gn, eng.rt_.water_level) - 3.0f;
            if (top - bot < 0.3f) continue;
            if (highway::road_under(line, P.p.x, P.p.z, 9.5f)) continue;      // (a flyover: no pier in the road it crosses)
            // (standing in the river: its current foams behind it - water_fx.cpp river_piers)
            if (gn < eng.rt_.water_level + water_level_off(P.p.x, P.p.z) - 0.2f && world_river_distance(P.p.x, P.p.z) < 12.0f) {
                river_pier_add(glm::vec2(P.p.x, P.p.z), lane ? 0.45f : 0.6f);
                log::infof("[bridge] pier in the river at (%.1f, %.1f)", double(P.p.x), double(P.p.z));      // (where to look at its foam lines)
            }
            if (fly) {
                // The hammerhead reaches under the outer beams. Where that would hang in the air over another road or ramp
                // (less than 5.2 m over its paving, or through its deck) the head stays as narrow as the column needs.
                float reach = flyover_kit::beam_at(3, kHalf) + 0.55f;
                for (float o = -reach; o <= reach + 0.01f; o += reach / 6.0f) {
                    const glm::vec3 q = P.p + P.r * o;
                    const float head = P.p.y - flyover_kit::kBeamFoot - flyover_kit::kBearing, foot = head - flyover_kit::cap_deep(o, reach);
                    float h = 0.0f;
                    bool hit = highway::other_paving(line, q.x, q.z, h) && foot < h + 5.2f;
                    for (int j = 0; j < 4 && !hit; ++j) {
                        const int other = highway::ramp_line(j);
                        hit = other >= 0 && other != line && highway::deck_of(other, q.x, q.z, h) && foot < h + 5.2f && head > h - 2.0f;
                    }
                    if (hit) { reach = flyover_kit::narrow_cap(kHalf); ++n_narrow; break; }
                }
                flyover_kit::cross_beam(kit, fst[at_k], kHalf, 0.16f);
                flyover_kit::pier(kit, fst[at_k], kHalf, reach, gn, bot, g_hw_deck_tris);
                continue;
            }
            obox(concrete, P.p + up * (0.5f * (top + bot) - P.p.y), P.r * (lane ? 0.9f : 2.0f), up * (0.5f * (top - bot)), P.t * (lane ? 0.4f : 0.55f), 4.0f);
            obox(concrete, P.p + up * (top - 0.25f - P.p.y), P.r * (lane ? 1.2f : 2.6f), up * 0.25f, P.t * (lane ? 0.55f : 0.75f), 4.0f);             // its head
        }
        // -- lamp posts: every 28 m, on alternate sides, their arm over the road --
        int ln = 0;
        for (size_t i = 3; !lane && i + 3 < st.size(); i += 14, ++ln) {
            const St& P = st[i];
            const float sd = (ln & 1) ? 1.0f : -1.0f;
            const glm::vec3 foot = P.p + P.r * (sd * (kHalf - 0.45f)) + up * (-cf + 0.15f);
            static const bool fixed = std::getenv("VIBE_NO_BREAK") != nullptr;
            game::LevelMesh post = start(-5, glm::vec3(0.34f, 0.35f, 0.37f)), glass = start(-1, glm::vec3(1.0f, 0.96f, 0.86f), glm::vec4(2.6f, 2.4f, 2.0f, 1.0f));
            game::LevelMesh& steel_ = fixed ? steel : post; game::LevelMesh& lamp_ = fixed ? lamp : glass;      // (each by itself: a car fells it)
            obox(steel_, foot + up * 4.0f, P.r * 0.07f, up * 4.0f, P.t * 0.07f, 1.0f);
            obox(steel_, foot + up * 8.0f - P.r * (sd * 1.1f), P.r * 1.15f, up * 0.05f, P.t * 0.06f, 1.0f);
            obox(lamp_, foot + up * 7.92f - P.r * (sd * 1.9f), P.r * 0.35f, up * 0.035f, P.t * 0.12f, 1.0f);
            eng.lamp_lights_.push_back(foot + up * 7.6f - P.r * (sd * 1.9f));
            if (!fixed) roadside::level_lamp({ post, glass }, foot, eng.lamp_lights_.back(), -1);
        }
        // -- solid for a walker, a car, a bolt: the deck as drawn, in triangles (g_hw_deck_tris above) --
        // VIBE_OLD_DECK_BOXES=1: the boxes as before (a box round each metre of deck, a cube for each metre of parapet)
        static const bool old_boxes = std::getenv("VIBE_OLD_DECK_BOXES") != nullptr;
        for (float s = s0; old_boxes && !slab && s <= s1; s += 1.0f) {
            glm::vec3 p; glm::vec2 d;
            if (!point_along(s, p, d)) continue;
            const glm::vec3 r(-d.y, 0.0f, d.x), t(d.x, 0.0f, d.y);
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (float a : { -kHalf, kHalf }) for (float c : { -0.5f, 0.5f }) { const glm::vec3 q = p + r * a + t * c; lo = glm::min(lo, q); hi = glm::max(hi, q); }
            eng.world_.aabbs.push_back({ glm::vec3(lo.x, p.y - 0.9f, lo.z), glm::vec3(hi.x, p.y - cf * 0.5f, hi.z) });
            for (float sd : { -1.0f, 1.0f }) {
                const glm::vec3 q = p + r * (sd * (kHalf - 0.16f));
                eng.world_.aabbs.push_back({ glm::vec3(q.x - 0.5f, p.y, q.z - 0.5f), glm::vec3(q.x + 0.5f, p.y + 1.15f, q.z + 0.5f) });
            }
        }
        if (!slab && !old_boxes) {
            bridge_deck::Section S;
            S.pave = kPave; S.half = kHalf; S.cf = cf;
            if (fly) { S.rail_in = flyover_kit::kSolidIn; S.rail_t = flyover_kit::kSolidHalf; S.under = flyover_kit::kSoffit; }
            std::vector<bridge_deck::Station> ds;
            ds.reserve(st.size());
            for (const St& P : st) ds.push_back({ P.p, P.r, P.w });
            bridge_deck::collider_tris(ds, S, g_hw_deck_tris);
        }
        if (fly) {
            log::infof("[bridge] %d: a flyover on I-beams, %zu triangles, %d piers with a narrow head", b, (kit.cast.idx.size() + kit.steel.idx.size()) / 3, n_narrow);
            kits.push_back(std::move(kit));
        }
        log::infof("[bridge] %d: %.0f m long, from (%.0f, %.1f, %.0f) to (%.0f, %.1f, %.0f), %d piers", b, double(len),
                   double(st.front().p.x), double(st.front().p.y), double(st.front().p.z), double(st.back().p.x), double(st.back().p.y), double(st.back().p.z), n_piers);
    }
    ramp_wall::walk_boxes.begin=eng.world_.aabbs.size();
    kits.push_back(new_kit());
    place_ramp_walls(kits.back().cast, eng.world_.aabbs, eng.rt_.water_level, kits.back().steel, paint, sheet_asphalt, obox);
    ramp_wall::walk_boxes.end=eng.world_.aabbs.size();
    place_ramp_gores(sheet_asphalt, eng.rt_.water_level);
    place_ramp_sides(kits.back().cast, eng.rt_.water_level);
    game::LevelMesh paver = start(41, glm::vec3(0.52f, 0.55f, 0.58f));      // (the tower's paving: rocket.cpp's g_paver. 2026-12-25: at 1.0 the scan's 0.39 of warm grey burnt out to white in the sun beside the asphalt; a weathered pavement is 0.2)
    game::LevelMesh throat = start(-1,glm::vec3(.035f,.038f,.04f));
    place_road_walks(concrete, paver, steel, throat, eng.rt_.water_level, obox);
    std::vector<game::LevelMesh*> made{ &asphalt, &sheet_asphalt, &concrete, &paint, &steel, &lamp, &amber, &paver, &throat };
    for (flyover_kit::Kit& K : kits) made.insert(made.end(), { &K.cast, &K.steel, &K.dark, &K.amber });
    for (game::LevelMesh* m : made) {
        if (m->idx.empty()) continue;
        m->bmin = glm::vec3(1e9f); m->bmax = glm::vec3(-1e9f);
        for (const auto& v : m->verts) { m->bmin = glm::min(m->bmin, v.p); m->bmax = glm::max(m->bmax, v.p); }
        eng.world_.meshes.push_back(std::move(*m));
    }
}

// (The wall along the castle lane's drops is streamed now: lane_edge.cpp, highway_furniture.cpp.)

// THE ROAD PROBE (VIBE_LOG_ROAD_PROBE=1, once, from hw_objects_poll; 2026-12-05). Walks every road line a metre at a
// time and, across its asphalt, compares
//   * the ground AS DRAWN (`drawn`: the home tile's heights or the formula with the shelves, plus the close relief)
//     with the road's surface (the line's height less the crown's fall; on a bridge or a ramp its deck) - where the
//     land stands through the road ("[probe] ... land over the road"), and
//   * what a car's wheel stands on (`car`: car_ground, and the deck of the line it is on) from one half metre to
//     the next along both wheel tracks - a step, a dip or a ledge ("[probe] ... step").
// Each finding is a stretch of road (merged within 8 m) with its worst value and where that is.
void road_probe_log(const std::function<float(float, float)>& drawn, const std::function<float(float, float)>& car,
                    const std::function<std::string(float, float)>& explain) {
    if (!highway::ready()) return;
    const int loop = highway::road_line("track/loop"), access = highway::road_line("track/access");
    const int n_lines = std::max({ highway::line_count(), loop + 1, access + 1 });
    int total_land = 0, total_step = 0;
    for (int li = 0; li < n_lines; ++li) {
        const std::vector<glm::vec3>& P = highway::line_points(li);
        if (P.size() < 2) continue;
        const float k = highway::line_width(li);
        const bool ramp = highway::line_is_ramp(li);
        struct Run { float s0 = -1e9f, s1 = -1e9f, worst = 0.0f; glm::vec3 at{0.0f}; glm::vec2 from{0.0f}; float hc = 0.0f, surf = 0.0f; };
        std::vector<Run> land, step;
        auto note = [](std::vector<Run>& v, float s, float val, glm::vec3 at, glm::vec2 from = glm::vec2(0.0f), float hc = 0.0f, float surf = 0.0f) {
            if (v.empty() || s - v.back().s1 > 8.0f) v.push_back({ s, s, val, at, from, hc, surf });
            Run& r = v.back(); r.s1 = s;
            if (val > r.worst) { r.worst = val; r.at = at; r.from = from; r.hc = hc; r.surf = surf; }
        };
        float s = 0.0f, prev_c[2] = { 1e30f, 1e30f };
        glm::vec2 prev_q[2] = { glm::vec2(0.0f), glm::vec2(0.0f) };
        for (size_t i = 0; i + 1 < P.size(); ++i) {
            const glm::vec3 a = P[i], b = P[i + 1];
            const glm::vec2 ab(b.x - a.x, b.z - a.z);
            const float len = glm::length(ab);
            if (len < 1e-3f) continue;
            const glm::vec2 t = ab / len, r(-t.y, t.x);
            for (float u = 0.0f; u < len; u += 0.5f, s += 0.5f) {
                const float f = u / len;
                const glm::vec2 c = glm::vec2(a.x, a.z) + ab * f;
                const float hc = glm::mix(a.y, b.y, f);
                // (the land through the road: every 0.5 m across the asphalt, at whole metres along)
                if (std::fmod(u, 1.0f) < 0.25f)
                    for (float o = -highway::kPaved * k + 0.3f; o <= highway::kPaved * k - 0.3f; o += 0.5f) {
                        const glm::vec2 q = c + r * o;
                        // (the road's surface: a deck where there is one; else the line's ground as it is made - from its NEAREST point,
                        //  not the one square across, which on the inside of a bend on a grade lies metres along; and where the
                        //  ground there is another road's - its asphalt, a junction's mouth - that road's: highway.h other_paving)
                        float surf = hc - highway::cross_fall(std::abs(o) / k), dh = 0.0f;
                        if (highway::deck(q.x, q.y, dh)) surf = dh;
                        else if (ramp && highway::deck_of(li, q.x, q.y, dh)) surf = dh;
                        else if (highway::other_paving(li, q.x, q.y, dh)) surf = dh;
                        else if (highway::line_surface(li, q.x, q.y, dh)) surf = dh;
                        const float g = drawn(q.x, q.y);
                        if (g - surf > 0.06f) note(land, s, g - surf, glm::vec3(q.x, g, q.y), q, hc, surf);
                    }
                // (a wheel's ground along both tracks, 0.8 m either side of the line)
                for (int w = 0; w < 2; ++w) {
                    const glm::vec2 q = c + r * (w ? 0.8f : -0.8f);
                    float g = car(q.x, q.y), dh = 0.0f;
                    if (highway::deck_of(li, q.x, q.y, dh) && std::abs(dh - hc) < 1.0f) g = std::max(g, dh);
                    if (std::abs(g - hc) > 3.0f) { prev_c[w] = 1e30f; continue; }      // (not on this road: another level, a gap in the data)
                    if (prev_c[w] < 1e29f && std::abs(g - prev_c[w]) > 0.10f) note(step, s, std::abs(g - prev_c[w]), glm::vec3(q.x, g, q.y), prev_q[w], hc, prev_c[w]);
                    prev_c[w] = g; prev_q[w] = q;
                }
            }
        }
        total_land += int(land.size()); total_step += int(step.size());
        log::infof("[probe] line %d (width %.3f%s, %zu points): %zu stretches with land over the road, %zu with a step under a wheel",
                   li, double(k), ramp ? ", a ramp" : "", P.size(), land.size(), step.size());
        for (const Run& q : land)
            {
            log::infof("[probe]   line %d %6.0f .. %6.0f m: land over the road by %.2f m at (%.1f, %.2f, %.1f)", li, double(q.s0), double(q.s1), double(q.worst), double(q.at.x), double(q.at.y), double(q.at.z));
            if (explain) log::infof("[probe]     the line %.2f, the road's surface %.2f; there: %s", double(q.hc), double(q.surf), explain(q.at.x, q.at.z).c_str());
        }
        for (const Run& q : step)
            {
            log::infof("[probe]   line %d %6.0f .. %6.0f m: step under a wheel %.2f m at (%.1f, %.2f, %.1f)", li, double(q.s0), double(q.s1), double(q.worst), double(q.at.x), double(q.at.y), double(q.at.z));
            if (explain) log::infof("[probe]     the line %.2f; from (%.1f, %.1f) at %.2f: %s; to: %s", double(q.hc), double(q.from.x), double(q.from.y), double(q.surf), explain(q.from.x, q.from.y).c_str(), explain(q.at.x, q.at.z).c_str());
        }
    }
    for (int b = 0; b < highway::span_count(); ++b) {
        int line = 0; float s0 = 0.0f, s1 = 0.0f;
        highway::span(b, line, s0, s1);
        log::infof("[probe] span %d: line %d, kind %d, %.0f .. %.0f m", b, line, highway::span_kind(b), double(s0), double(s1));
    }
    log::infof("[probe] done: %d stretches with land over a road, %d with a step under a wheel", total_land, total_step);
}

}  // namespace vibe
