// World bring-up: init_world() builds the level brushes + cube/cylinder
// meshes, loads the heightmap, places grass, and spawns the Jolt static
// bodies. The subsystems that used to share this file were split out:
//   - terrain_resources.cpp  (sculpt/height/CLOD/shadow-bake/aux textures)
//   - world_textures.cpp     (texture array, skybox, material baking)
//   - props.cpp              (viewmodel, spacejet, doors, box spawning)
//   - world_render.cpp       (compute_frame_view + the raster render passes)

#include "engine/castle_island.h"
#include "engine/stone_stairs.h"
#include "engine/first_run.h"
#include "engine/cpu_prof.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/systems/terrain_data.h"
#include "engine/vk_engine/systems/airfield.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/plants.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/air_defence.h"
#include "engine/vk_engine/systems/sites.h"
#include "engine/vk_engine/systems/rocket.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/road_walk.h"          // (sector_road_floor)
#include "engine/sector_roads.h"
#include "engine/physics_world.h"
#include "engine/place_package.h"      // (the chapel: a place package)
#include "engine/world_places.h"
#include "engine/loader.h"
#include "engine/startup_jobs.h"
#include "engine/startup_cache.h"
#include "engine/terrain_tiles.h"
#include "engine/world_props.h"
#include "engine/road_rock.h"
#include "engine/grass.h"
#include "engine/terrain.h"
#include "engine/water_course.h"
#include "engine/highway.h"
#include "engine/stream_keep.h"
#include "engine/ramp_wall.h"
#include "engine/airfield.h"
#include "engine/quarry.h"
#include "engine/texture.h"
#include "engine/static_cells.h"
#include "engine/home_ground_dump.h"
#include "engine/resource.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
#include <iterator>
#include <vector>

namespace vibe {
void process_memory_mb(double& working, double& committed);   // (mem_log.cpp)
extern size_t g_hw_bridge_col_begin, g_hw_bridge_col_end;      // (bridges.cpp)
extern std::vector<glm::vec3> g_hw_deck_tris;      // (bridges.cpp: the road bridges' decks and parapets as triangles)

void SitesSys::init_world() {
    std::future<std::vector<float>> collision_samples;
    // VIBE_LOG_INIT=1: how long each top-level block of this function took ("[world-step] line ...", over 30 ms).
    auto wtm_ = [t_prev = std::chrono::steady_clock::now()](int line) mutable {
        static const bool li = std::getenv("VIBE_LOG_INIT") != nullptr;
        const auto now = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - t_prev).count();
        t_prev = now;
        if ((li && ms > 30.0) || ms > 100.0) log::infof("[world-step] up to line %d: %.0f ms", line, ms);
        loader::pump();          // (the loading screen keeps moving between the blocks: engine/loader.h)
        // VIBE_LOG_MEM=1: the steps that commit 40 MB or more of RAM
        static const bool lm = std::getenv("VIBE_LOG_MEM") != nullptr;
        static double prev_pv = -1.0;
        if (lm) {
            double ws = 0.0, pv = 0.0;
            process_memory_mb(ws, pv);
            if (prev_pv >= 0.0 && std::abs(pv - prev_pv) >= 40.0)
                log::infof("[world-step] up to line %d: ram committed %+.0f MB (now %.0f MB, %.0f MB in use)", line, pv - prev_pv, pv, ws);
            prev_pv = pv;
        }
    };
#define WTM() wtm_(__LINE__)
    // load_settings() runs AFTER init_world, but world generation (road
    // levelling, vegetation / rock / scatter placement) depends on the
    // water level and terrain bands. Peek those keys from the cfg now -
    // with the defaults (water 2 m vs the saved 20.9 m) trees were placed
    // in the lake.
    {
        std::ifstream sf(first_run::input(kSettingsPath));
        std::string line;
        while (std::getline(sf, line)) {
            auto eq = line.find(" = ");
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            float v = 0.0f;
            try { v = std::stof(line.substr(eq + 3)); } catch (...) { continue; }
            if (k == "water_level") eng.rt_.water_level = v;
            else if (k == "terrain_h_dirt_rock_start") eng.rt_.terrain_h_dirt_rock_start = v;
            else if (k == "terrain_h_rock_snow_start") eng.rt_.terrain_h_rock_snow_start = v;
            else if (k == "terrain_heightmap_scale") eng.rt_.terrain_heightmap_scale = int(v);
        }
    } WTM();
    eng.cube_mesh_ = create_cube_mesh(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_);
    eng.cylinder_mesh_ = create_cylinder_mesh(eng.device_, eng.allocator_,
                                          eng.graphics_queue_, eng.graphics_queue_family_);
    // THE LEVEL IS THE CITY (engine/resource.h THE LEVEL): without it the planet alone - its ground, weather, water, life, the villages by rule.
    const bool level = !res::no_level();
    if (level) eng.world_ = game::make_arena();
    log::infof("world: %u brushes", static_cast<unsigned>(eng.world_.brushes.size()));
    // Brush model matrices are baked later, AFTER the plateau y-lift
    // below — building them here would cache un-lifted centers and the
    // castle would render 22 m under the terrain (invisible).

    // Generate the terrain first to place the castle at plateau height.
    // See docs/systems/terrain.md for the terrain renderer.
    {
        HeightmapParams hp{};
        // Two constraints that fight each other:
        //   1. chunk_cells must be divisible by every LOD stride (1, 2, 4, 8)
        //      so the stride-N index loop covers every cell — otherwise the
        //      lower-LOD index buffers leave a strip of cells uncovered at
        //      the chunk's right/bottom edge → visible square seams.
        //   2. Jolt's HeightFieldShape needs sample_count divisible by
        //      block_size in [2, 8].
        //
        // chunk_cells / 8 means dim is divisible by 8 → sample_count = dim+1
        // is odd → Jolt fails. Resolution: pick dim = 2048 cells (=32×64),
        // chunk_cells = 64 (divisible by all four strides), and feed Jolt a
        // 2048×2048 sub-grid by truncating the last row/col of the 2049²
        // heightmap. The visual mesh uses the full 2049² so the world edge
        // stays continuous. Jolt loses one cell-width at the world edge —
        // invisible since the player can't reach the world boundary.
        // Heightmap resolution scale — the user can pick higher density
        // via the Terrain settings menu. Defaults to 1× = the baseline
        // 2048-cell grid. Higher values keep the world extent the same
        // (cell shrinks proportionally) so castle/grass/spawn positions
        // are unaffected.
        const int hres = std::max(1, std::min(4, eng.rt_.terrain_heightmap_scale));
        hp.dim = 2048 * hres;
        hp.cell_size = 1.0f / static_cast<float>(hres);
        hp.height_scale = 140.0f;
        // Plateau: tight extent (just past castle outer wall) + a
        // generous blend zone so the FBM ramps in smoothly. Without
        // the long blend the procedural mountains (±60 m peaks)
        // popped up immediately past the wall and looked super-spiky
        // — the blend gives the player a "settled-into-the-hills"
        // approach instead.
        hp.plateau_extent = glm::vec2(11.5f, 11.5f);
        hp.plateau_height = 22.0f;
        init_sites(); WTM();                    // (sites.cpp: needs the water level, and must be known before any ground height is asked for)
        highway::build(eng.rt_.water_level); WTM();           // (engine/highway.h: the coast road; the ground's height includes its shelf from here on)
        { const glm::vec4 tb = highway::tightest_bend(); log::infof("highway: tightest bend: radius %.0f m at (%.1f, %.1f, %.1f)", double(tb.w), double(tb.x), double(tb.y), double(tb.z)); }
        log::infof("highway: the course is %.0f m round", double(highway::course_length()));
        {
            float sl = 0.0f, slo = 0.0f, shi = 0.0f, sst = 0.0f; int sli = 0;
            if (highway::south_highway(sl, slo, shi, sst, sli))
                log::infof("highway: the south highway (line %d): %.0f m, heights %.1f .. %.1f m, steepest %.1f %%", sli, double(sl), double(slo), double(shi), double(sst) * 100.0);
        }
        if (const highway::Junction& jn = highway::junction(); jn.on)
            log::infof("highway: junction at (%.1f, %.1f, %.1f), the lane leaves (%.3f, %.3f); its heights 0..56 m: %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f", double(jn.j.x), double(jn.hs[0]), double(jn.j.y), double(jn.w.x), double(jn.w.y),
                       double(jn.hs[0]), double(jn.hs[1]), double(jn.hs[2]), double(jn.hs[3]), double(jn.hs[4]), double(jn.hs[5]), double(jn.hs[6]), double(jn.hs[7]));
        for (const highway::Junction& jn : highway::junctions())
            if (jn.kind == highway::Junction::kMouth)
                log::infof("highway: a mouth (the launch site's road) at (%.1f, %.1f, %.1f), leaving (%.3f, %.3f)", double(jn.j.x), double(jn.hs[0]), double(jn.j.y), double(jn.w.x), double(jn.w.y));
        for (float m : { 0.0f, 1500.0f, 3000.0f, 4500.0f, 6000.0f, 7500.0f, 9000.0f, 10500.0f, 12000.0f }) {
            glm::vec3 hp; glm::vec2 hd;
            if (highway::point_along(m, hp, hd)) log::infof("highway: %+.0f m along: (%.1f, %.1f, %.1f) heading (%.2f, %.2f)", double(m), double(hp.x), double(hp.y), double(hp.z), double(hd.x), double(hd.y));
        } WTM();
        hp.water_level    = eng.rt_.water_level;
        hp.plateau_blend  = 20.0f;
        hp.frequency      = 0.0014f;
        // ALWAYS use the value-noise FBM (generate_heightmap_raymarch),
        // regardless of whether the game starts in mesh or raymarch
        // mode. Rationale:
        //   * The raymarch shader evaluates this same FBM in-shader and
        //     adds sampleHeightDelta = (current в€’ baseline). The
        //     baseline MUST be this FBM or, after a runtime mesh→
        //     raymarch toggle, the delta becomes a difference of two
        //     unrelated noise fields layered on the shader FBM →
        //     "way too spikey" terrain (the exact reported bug).
        //   * mesh / physics / grass / BLAS now all share ONE surface,
        //     so toggling modes is seamless and the world is
        //     consistent — and the planned near-distance displacement-
        //     LOD work needs the mesh to be this same FBM anyway.
        // (The FastNoiseLite generator was removed.)
        Heightmap hm = generate_heightmap_raymarch(hp);
        bool sculpt_loaded = false;
        // Capture procedural baseline NOW (before any disk-overlay
        // load). The raymarch shader's heightmap-delta texture is
        // computed as `current - baseline` so sculpt edits + disk
        // overlays show up in raymarch as well as in the rasterised
        // mesh. If we captured baseline after the load, delta would
        // always be 0 for the loaded slice and raymarch would still
        // show the procedural surface.
        std::vector<float> terrain_baseline = hm.heights;
        // If the user has saved a sculpt-edited heightmap (via the
        // Terrain → Save heightmap button), load it now and overwrite
        // the procedurally-generated one. Validates dim+cell match
        // so a heightmap saved at 2048×1m doesn't mis-load on a
        // 4096×0.5m level.
        {
            std::ifstream hf("assets/level1_heights.bin", std::ios::binary);
            if (hf.is_open()) {
                int32_t fdim = 0;
                float fcell = 0.0f, fox = 0.0f, foz = 0.0f;
                hf.read(reinterpret_cast<char*>(&fdim), sizeof(fdim));
                hf.read(reinterpret_cast<char*>(&fcell), sizeof(fcell));
                hf.read(reinterpret_cast<char*>(&fox), sizeof(fox));
                hf.read(reinterpret_cast<char*>(&foz), sizeof(foz));
                if (fdim == hm.dim &&
                    std::abs(fcell - hm.cell) < 1e-4f &&
                    std::abs(fox - hm.origin_x) < 1e-2f &&
                    std::abs(foz - hm.origin_z) < 1e-2f) {
                    size_t n = static_cast<size_t>(hm.width()) *
                               static_cast<size_t>(hm.height());
                    hf.read(reinterpret_cast<char*>(hm.heights.data()),
                            n * sizeof(float));
                    log::infof("[terrain] loaded sculpted heightmap "
                               "(%zu cells)", n);
                    sculpt_loaded = true;
                } else if (fdim > 0 && fcell > 0.0f &&
                           std::abs(float(fdim) * fcell - float(hm.dim) * hm.cell) < 1e-2f &&
                           std::abs(fox - hm.origin_x) < 1e-2f &&
                           std::abs(foz - hm.origin_z) < 1e-2f &&
                           (fdim % hm.dim == 0 || hm.dim % fdim == 0)) {
                    // Same world square, different heightmap scale. Keep
                    // the sculpt as an EDIT: delta = saved - procedural
                    // baseline at the saved grid, resampled onto the
                    // current grid and added to this grid's baseline. The
                    // FBM is evaluated at world positions, so the coarse
                    // grid's samples coincide with every r-th fine sample
                    // and the fine procedural detail survives an upscale.
                    const int SW = fdim + 1, DW = hm.dim + 1;
                    std::vector<float> saved(size_t(SW) * SW);
                    hf.read(reinterpret_cast<char*>(saved.data()), saved.size() * sizeof(float));
                    if (hf) {
                        if (fdim < hm.dim) {
                            const int r = hm.dim / fdim;
                            std::vector<float> delta(saved.size());
                            for (int z = 0; z < SW; ++z)
                                for (int x = 0; x < SW; ++x)
                                    delta[size_t(z) * SW + x] = saved[size_t(z) * SW + x] -
                                        hm.heights[size_t(z * r) * DW + size_t(x * r)];
                            // Catmull-Rom (bicubic, interpolating, C1): a bilinear
                            // upsample kept a crease along every old 1 m cell edge -
                            // visible as hard lines in the shading and RT shadows.
                            const float inv = 1.0f / float(r);
                            auto cr = [](float t, float w[4]) {
                                const float t2 = t * t, t3 = t2 * t;
                                w[0] = -0.5f * t3 + t2 - 0.5f * t;
                                w[1] =  1.5f * t3 - 2.5f * t2 + 1.0f;
                                w[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
                                w[3] =  0.5f * t3 - 0.5f * t2;
                            };
                            std::vector<float> rowbuf(size_t(SW) * DW);   // x-upsampled rows
                            for (int z = 0; z < SW; ++z) {
                                for (int x = 0; x < DW; ++x) {
                                    const int x0 = std::min(x / r, fdim - 1);
                                    float w[4]; cr(float(x - x0 * r) * inv, w);
                                    float s = 0.0f;
                                    for (int k = 0; k < 4; ++k)
                                        s += w[k] * delta[size_t(z) * SW + std::clamp(x0 - 1 + k, 0, SW - 1)];
                                    rowbuf[size_t(z) * DW + x] = s;
                                }
                            }
                            for (int z = 0; z < DW; ++z) {
                                const int z0 = std::min(z / r, fdim - 1);
                                float w[4]; cr(float(z - z0 * r) * inv, w);
                                const float* rows[4];
                                for (int k = 0; k < 4; ++k)
                                    rows[k] = &rowbuf[size_t(std::clamp(z0 - 1 + k, 0, SW - 1)) * DW];
                                for (int x = 0; x < DW; ++x)
                                    hm.heights[size_t(z) * DW + x] +=
                                        w[0] * rows[0][x] + w[1] * rows[1][x] + w[2] * rows[2][x] + w[3] * rows[3][x];
                            }
                        } else {
                            const int r = fdim / hm.dim;
                            for (int z = 0; z < DW; ++z)
                                for (int x = 0; x < DW; ++x)
                                    hm.heights[size_t(z) * DW + x] = saved[size_t(z * r) * SW + size_t(x * r)];
                        }
                        log::infof("[terrain] loaded sculpted heightmap %dx -> %dx (resampled)",
                                   fdim, hm.dim);
                        sculpt_loaded = true;
                    } else {
                        log::warnf("[terrain] saved heightmap truncated - ignoring");
                    }
                } else {
                    log::warnf("[terrain] saved heightmap dim/cell mismatch "
                               "— ignoring (saved %dx %.3fm, want %dx %.3fm)",
                               fdim, fcell, hm.dim, hm.cell);
                }
            }
        } WTM();
        // A saved sculpt holds whole heights: where the river now runs it would put the old
        // ground back. Cut the river into what was loaded (it leaves alone what is already
        // at or under its bed and banks).
        if (sculpt_loaded) {
            const int DW = hm.dim + 1;
            const int x0 = std::clamp(int((-90.0f - hm.origin_x) / hm.cell), 0, DW - 1);
            const int z0 = std::clamp(int((-115.0f - hm.origin_z) / hm.cell), 0, DW - 1);
            const int z1 = std::clamp(int((785.0f - hm.origin_z) / hm.cell) + 1, 0, DW - 1);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x < DW; ++x) {
                    float& h = hm.heights[size_t(z) * DW + x];
                    h = world_river_cut(h, hm.origin_x + float(x) * hm.cell, hm.origin_z + float(z) * hm.cell, eng.rt_.water_level);
                }
        } WTM();
        // The stream (engine/water_course.h): laid out over the ground as it now is (a saved
        // sculpt included - laid out over the bare formula it floated metres above sculpted
        // ground), then its channel cut into these heights AND into the baseline by the same
        // rule: the shader carves the formula (rm_world_h) and adds (ground - baseline).
        {
            const int DW = hm.dim + 1;
            // (the courses are the level's data: levels/city/world/home.streams)
            std::vector<wc::CourseDef> courses;
            {
                std::ifstream sf(res::where("asset:world/home.streams"), std::ios::binary);
                const std::string text((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
                std::string err;
                courses = wc::parse_courses(text, &err);
                if (!err.empty()) log::infof("[stream] assets/world/home.streams - lines not read:\n%s", err.c_str());
                if (!sf.is_open()) log::infof("[stream] assets/world/home.streams not found: no streams");
            }
            wc::build_streams(courses, eng.rt_.water_level, [&](float x, float z) {
                return (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? hm.sample_world(x, z) : world_ground_height_natural(x, z, eng.rt_.water_level, 9);
            }, [wl = eng.rt_.water_level](float x, float z) { return wl + water_level_off(x, z); }, stream_keep_quiet);      // (it ends at the river's level where it meets it: the river falls - water_fx.cpp)
            // VIBE_DUMP_STREAMS=<file>: every point of the streams as laid (x z surface half width), to compare with what
            // vibe_roadbake --near lays for the walking trails.
            if (const char* df = std::getenv("VIBE_DUMP_STREAMS")) {
                std::ofstream o(df);
                const wc::Course& c = wc::stream(eng.rt_.water_level);
                for (const wc::Run& R : c.runs) { o << "course\n"; for (int k = R.first; k <= R.last; ++k) o << c.pts[size_t(k)].x << ' ' << c.pts[size_t(k)].y << ' ' << c.pts[size_t(k)].z << ' ' << c.pts[size_t(k)].w << '\n'; }
            }
            const wc::Course& st = wc::stream(eng.rt_.water_level);
            const bool base_ok = terrain_baseline.size() == hm.heights.size();
            // VIBE_LOG_CUT=x0,z0,x1,z1: the ground along that line every 2 m - before the stream's
            // carve, after it, and the stream there (distance, surface) - to find which term of the
            // ground makes a step (the 2026-11-27 wall in the mountain north of the stream).
            std::vector<float> pre_stream;
            if (std::getenv("VIBE_LOG_CUT")) pre_stream = hm.heights;
            // EVERY CELL ONCE. The carve is not idempotent (the rounding where the bank meets the
            // land takes a little off each time), and the padded boxes overlap - most where the
            // course bends back on itself: a cell in three boxes was carved three times, and the
            // grid (the grass's roots, physics) lay up to 0.9 m under the drawn ground, which the
            // shader carves once (2026-11-27, the owner's "the grass is inside the terrain").
            if (!st.box.empty()) {
                glm::vec4 U(1e9f, 1e9f, -1e9f, -1e9f);
                for (const glm::vec4& B : st.box) U = glm::vec4(std::min(U.x, B.x), std::min(U.y, B.y), std::max(U.z, B.z), std::max(U.w, B.w));
                const int bx0 = std::clamp(int((U.x - hm.origin_x) / hm.cell), 0, DW - 1), bx1 = std::clamp(int((U.z - hm.origin_x) / hm.cell) + 1, 0, DW - 1);
                const int bz0 = std::clamp(int((U.y - hm.origin_z) / hm.cell), 0, DW - 1), bz1 = std::clamp(int((U.w - hm.origin_z) / hm.cell) + 1, 0, DW - 1);
                startup::Key key;
                key.add(st.pts); key.add(st.box); key.add(st.runs);
                key.add(st.depth0); key.add(st.depth1); key.add(st.ok);
                key.add(hm.origin_x); key.add(hm.origin_z); key.add(hm.cell);
                constexpr int span = 128;
                std::vector<startup::HeightTile> tiles;
                auto point = [&](int x,int z) {
                    return glm::vec2(hm.origin_x+float(x)*hm.cell,hm.origin_z+float(z)*hm.cell);
                };
                auto overlaps = [&](glm::vec2 lo,glm::vec2 hi) {
                    for (const glm::vec4& b : st.box)
                        if (hi.x>=b.x-hm.cell && lo.x<=b.z+hm.cell &&
                            hi.y>=b.y-hm.cell && lo.y<=b.w+hm.cell) return true;
                    return false;
                };
                for (int z=bz0; z<=bz1; z+=span) for (int x=bx0; x<=bx1; x+=span) {
                    const int w=std::min(span,bx1-x+1), h=std::min(span,bz1-z+1);
                    if (overlaps(point(x,z),point(x+w-1,z+h-1))) tiles.push_back({x,z,w,h});
                }
                std::atomic<int> reused{};
                jobs::parallel_for(int(tiles.size()),1,[&](int first,int end) {
                    for (int t=first; t<end; ++t) {
                        auto path = cache_path("startup/channel-v3-")+std::to_string(t)+".bin";
                        reused += tiles[t].apply(key,path,DW,hm.heights,base_ok ? &terrain_baseline : nullptr,
                            [&](int x,int z,float h) {
                                const auto p=point(x,z);
                                return overlaps(p,p) ? wc::carve(st,h,p) : h;
                            });
                    }
                });
                log::infof("[stream] channel tiles %d/%zu reused",reused.load(),tiles.size());
            }
            wc::clear_fall_beds(st, hm.heights, DW, {hm.origin_x, hm.origin_z}, hm.cell);
            if (const char* lc = std::getenv("VIBE_LOG_CUT")) {
                float x0 = 530.0f, z0 = 40.0f, x1 = 530.0f, z1 = 160.0f;
                std::sscanf(lc, "%f,%f,%f,%f", &x0, &z0, &x1, &z1);
                std::swap(hm.heights, pre_stream);
                std::vector<float> before;
                const float len = std::hypot(x1 - x0, z1 - z0);
                for (float s = 0.0f; s <= len; s += 2.0f) { const float u = s / std::max(len, 1e-3f); before.push_back(hm.sample_world(x0 + (x1 - x0) * u, z0 + (z1 - z0) * u)); }
                // (with a 5th number, a grid step: the ground before the stream over the box x0..x1, z0..z1 too)
                float gs = 0.0f;
                if (std::sscanf(lc, "%*f,%*f,%*f,%*f,%f", &gs) == 1 && gs > 0.5f)
                    for (float z = z0; z <= z1 + 0.1f; z += gs) {
                        std::string row; char b[16];
                        for (float x = x0; x <= x1 + 0.1f; x += gs) { std::snprintf(b, sizeof(b), "%6.1f", double(hm.sample_world(x, z))); row += b; }
                        log::infof("[cut] grid z %5.0f:%s", double(z), row.c_str());
                    }
                std::swap(hm.heights, pre_stream);
                size_t j = 0;
                for (float s = 0.0f; s <= len; s += 2.0f, ++j) {
                    const float u = s / std::max(len, 1e-3f);
                    const glm::vec2 p(x0 + (x1 - x0) * u, z0 + (z1 - z0) * u);
                    const wc::At A = wc::at(st, p);
                    log::infof("[cut] (%.0f, %.0f): ground before the stream %.2f, after %.2f, formula %.2f; stream %s dist %.1f surface %.2f",
                               double(p.x), double(p.y), double(before[j]), double(hm.sample_world(p.x, p.y)), double(world_ground_height_natural(p.x, p.y, eng.rt_.water_level, 9)),
                               A.on ? "on" : "off", double(A.dist), double(A.surf));
                }
                pre_stream.clear();
            }
            // VIBE_LOG_STREAM_BANKS=1: walk the course every 2 m and look at both edges of the water's
            // footprint (wet_reach): the ground there must stand at or above the surface, else the water
            // ends in the footprint's straight line instead of on a bank. Logs each violation.
            if (std::getenv("VIBE_LOG_STREAM_BANKS") && st.ok) {
                int bad = 0, n = 0;
                for (size_t k = 0; k + 1 < st.pts.size(); ++k) {
                    if (!wc::joined(st, int(k))) continue;
                    const glm::vec2 a(st.pts[k]), b(st.pts[k + 1]);
                    const float L = glm::distance(a, b);
                    for (float s = 0.0f; s < L; s += 2.0f) {
                        const glm::vec2 c = a + (b - a) * (s / std::max(L, 1e-3f));
                        const wc::At A0 = wc::at(st, c);
                        if (!A0.on) continue;
                        const glm::vec2 nrm(-A0.dir.y, A0.dir.x);
                        for (float side : { -1.0f, 1.0f }) {
                            const glm::vec2 p = c + nrm * (side * (wc::wet_reach(A0) - 0.05f));
                            const wc::At A = wc::at(st, p);
                            if (!A.on || A.dist > wc::wet_reach(A)) continue;
                            if (std::abs(p.x) >= 1020.0f || std::abs(p.y) >= 1020.0f) continue;
                            const float g = hm.sample_world(p.x, p.y);
                            ++n;
                            if (g < A.surf - 0.01f) {
                                ++bad;
                                if (bad <= 40) log::infof("[stream banks] seg %zu at (%.1f, %.1f) side %+.0f: ground %.2f under the surface %.2f by %.2f m (reach %.2f m, dist %.2f; carve of it %.2f; mouth %.2f)",
                                                          k, double(p.x), double(p.y), double(side), double(g), double(A.surf), double(A.surf - g), double(wc::wet_reach(A)),
                                                          double(A.dist), double(wc::carve(st, g, p)), double(st.pts[size_t(A.last)].z));
                            }
                        }
                    }
                }
                log::infof("[stream banks] %d of %d footprint-edge samples have ground under the water", bad, n);
                // ... and over the ground grid itself: cells in the last 0.3 m of the footprint (the bank rises out of the water 0.35 m before it) with ground
                // under the surface (an edge that is the footprint's line), and SEAMS - two neighbouring wet
                // cells whose nearest course segments are not neighbours and whose surfaces differ (a bend's
                // two arms meeting: the water steps along the line between them).
                int edge_bad = 0, seam = 0;
                for (const glm::vec4& B : st.box) {
                    const int bx0 = std::clamp(int((B.x - hm.origin_x) / hm.cell), 0, DW - 2), bx1 = std::clamp(int((B.z - hm.origin_x) / hm.cell), 0, DW - 2);
                    const int bz0 = std::clamp(int((B.y - hm.origin_z) / hm.cell), 0, DW - 1), bz1 = std::clamp(int((B.w - hm.origin_z) / hm.cell), 0, DW - 1);
                    for (int z = bz0; z <= bz1; ++z)
                        for (int x = bx0; x <= bx1; ++x) {
                            const glm::vec2 p(hm.origin_x + float(x) * hm.cell, hm.origin_z + float(z) * hm.cell), q = p + glm::vec2(hm.cell, 0.0f);
                            const wc::At A = wc::at(st, p), Q = wc::at(st, q);
                            if (!A.on) continue;
                            const float g = hm.heights[size_t(z) * DW + x], gq = hm.heights[size_t(z) * DW + x + 1];
                            const bool wet = A.dist < wc::wet_reach(A) && g < A.surf, wetq = Q.on && Q.dist < wc::wet_reach(Q) && gq < Q.surf;
                            if (wet && A.dist > wc::wet_reach(A) - 0.3f) { if (++edge_bad <= 10) log::infof("[stream banks] footprint edge in the water at (%.1f, %.1f) seg %.1f: ground %.2f surface %.2f", double(p.x), double(p.y), double(A.seg), double(g), double(A.surf)); }
                            if (wet && wetq && std::abs(A.seg - Q.seg) > 1.5f && std::abs(A.surf - Q.surf) > 0.05f) { if (++seam <= 10) log::infof("[stream banks] seam at (%.1f, %.1f): segs %.1f / %.1f, surfaces %.2f / %.2f", double(p.x), double(p.y), double(A.seg), double(Q.seg), double(A.surf), double(Q.surf)); }
                        }
                }
                log::infof("[stream banks] grid: %d footprint-edge cells in the water, %d seam cells", edge_bad, seam);
            }
        } WTM();
        // The airfield's terrace inside the home tile (engine/airfield.h): the shader makes it
        // from the formula (wm_airfield) and adds (ground - baseline) from the bake, so it is cut
        // into both, by the same rule - as a road's shelf below. (Before the shelf: the formula
        // has the terrace inside the road.)
        {
            const int Wv = hm.width();
            const bool base_ok = terrain_baseline.size() == hm.heights.size();
            size_t cut = 0;
            const places::Registry& PL = places::home();
            const uint32_t af_tag = PL.tag("airfield");
            const int x0 = std::max(0, int((airfield::kBox[0] - hm.origin_x) / hm.cell)), x1 = std::min(Wv - 1, int((airfield::kBox[2] - hm.origin_x) / hm.cell) + 1);
            const int z0 = std::max(0, int((airfield::kBox[1] - hm.origin_z) / hm.cell)), z1 = std::min(Wv - 1, int((airfield::kBox[3] - hm.origin_z) / hm.cell) + 1);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const size_t k = size_t(z) * Wv + x;
                    const float wx = hm.origin_x + float(x) * hm.cell, wz = hm.origin_z + float(z) * hm.cell;
                    // (the airfield's ground shapes: levels/city/world/home.places, tag `airfield` - engine/world_places.h)
                    const float nh = PL.ground(hm.heights[k], wx, wz, 0u, af_tag);
                    if (nh != hm.heights[k]) { hm.heights[k] = nh; ++cut; }
                    if (base_ok) terrain_baseline[k] = PL.ground(terrain_baseline[k], wx, wz, 0u, af_tag);
                }
            log::infof("[airfield] its terrace cut into %zu cells of the home tile", cut);
        } WTM();
        // The sandstone quarry (engine/quarry.h): its pit, benches, ramp and yard, the same way.
        {
            const int Wv = hm.width();
            const bool base_ok = terrain_baseline.size() == hm.heights.size();
            size_t cut = 0;
            const uint32_t qr_tag = places::home().tag("quarry");
            const int x0 = std::max(0, int((quarry::kBox[0] - hm.origin_x) / hm.cell)), x1 = std::min(Wv - 1, int((quarry::kBox[2] - hm.origin_x) / hm.cell) + 1);
            const int z0 = std::max(0, int((quarry::kBox[1] - hm.origin_z) / hm.cell)), z1 = std::min(Wv - 1, int((quarry::kBox[3] - hm.origin_z) / hm.cell) + 1);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const size_t k = size_t(z) * Wv + x;
                    const float wx = hm.origin_x + float(x) * hm.cell, wz = hm.origin_z + float(z) * hm.cell;
                    // (the quarry's ground: levels/city/world/home.places, tag `quarry` - a `ground feature`)
                    const float nh = places::home().ground(hm.heights[k], wx, wz, 0u, qr_tag);
                    if (nh != hm.heights[k]) { hm.heights[k] = nh; ++cut; }
                    if (base_ok) terrain_baseline[k] = places::home().ground(terrain_baseline[k], wx, wz, 0u, qr_tag);
                }
            log::infof("[quarry] its pit and yard cut into %zu cells of the home tile (%.2f m a cell)", cut, double(hm.cell));
        } WTM();
        // A road's shelf inside the home tile (the castle lane: engine/highway.h). The tile's
        // ground is these baked heights, so the shelf is cut into them - and into the BASELINE
        // by the same rule: the shader makes the shelf itself from the road's field
        // (rm_highway) and adds (ground - baseline) from the bake. Cut into the ground only,
        // the shelf would be there twice.
        // It is done HERE, after a saved sculpt has been taken in. (First it was done before
        // the baseline was taken, ahead of the load: the saved heights - the land as it was
        // sculpted, with no road in it - then came back as a difference from a baseline that
        // had the road, and took the shelf out again: the lane was level outside the home
        // tile and followed the bare hillside inside it, with its stones in the air.)
        {
            const int Wv = hm.width();
            size_t cut = 0;
            const bool base_ok = terrain_baseline.size() == hm.heights.size();
            for (int li = 0; li < highway::line_count(); ++li) {
                const std::vector<glm::vec3>& P = highway::line_points(li);
                // (a cut track's banks reach as far as the field: cut_track.h carve)
                const float reach = (std::abs(highway::line_width(li) - highway::kCutK) < 0.005f ? highway::kFieldMaxD : highway::kBlend) * highway::line_width(li) + 2.0f;
                glm::vec2 lo(1e9f), hi(-1e9f);
                for (const glm::vec3& p : P) if (std::abs(p.x) < 1040.0f && std::abs(p.z) < 1040.0f) { lo = glm::min(lo, glm::vec2(p.x, p.z)); hi = glm::max(hi, glm::vec2(p.x, p.z)); }
                if (hi.x < lo.x) continue;
                const int x0 = std::max(0, int((lo.x - reach - hm.origin_x) / hm.cell)), x1 = std::min(Wv - 1, int((hi.x + reach - hm.origin_x) / hm.cell) + 1);
                const int z0 = std::max(0, int((lo.y - reach - hm.origin_z) / hm.cell)), z1 = std::min(Wv - 1, int((hi.y + reach - hm.origin_z) / hm.cell) + 1);
                // (each cell by itself: the rows side by side on the workers - it was half a second of start-up)
                std::atomic<size_t> cut_n{0};
                jobs::parallel_for(z1 - z0 + 1, 16, [&](int r0, int r1) {
                    size_t c = 0;
                    for (int z = z0 + r0; z < z0 + r1; ++z)
                        for (int x = x0; x <= x1; ++x) {
                            const size_t k = size_t(z) * Wv + x;
                            const float wx = hm.origin_x + float(x) * hm.cell, wz = hm.origin_z + float(z) * hm.cell;
                            const float nh = highway::ground(hm.heights[k], wx, wz);
                            if (nh != hm.heights[k]) { hm.heights[k] = nh; ++c; }
                            if (base_ok) terrain_baseline[k] = highway::ground(terrain_baseline[k], wx, wz);
                        }
                    cut_n += c;
                });
                cut += cut_n.load();
            }
            if (cut) log::infof("[road] a road's shelf cut into %zu cells of the home tile", cut);
        } WTM();
        // Castle-courtyard visual sink. The physics path already clamps
        // its own copy (see init_physics' kCastleSink), but the VISUAL
        // heights kept sculpt residue — with the CLOD terrain sampling
        // the height texture directly, raised ground inside the castle
        // rendered THROUGH the courtyard floor slab (grass-weave over
        // the tiles, buried stair bases, ground bulging at wall feet
        // that read as see-through walls at grazing angles). Clamp the
        // SOURCE heights inside the courtyard so raster, BLAS, physics
        // and every height texture agree.
        {
            const float kSinkR = 10.5f, kSinkH = 22.0f - 0.6f;
            const int Wv = hm.width();
            for (int z = 0; z < Wv; ++z) {
                float wz = hm.origin_z + float(z) * hm.cell;
                if (std::abs(wz) >= kSinkR) continue;
                for (int x = 0; x < Wv; ++x) {
                    float wx = hm.origin_x + float(x) * hm.cell;
                    if (std::abs(wx) >= kSinkR) continue;
                    float& hv = hm.heights[size_t(z) * Wv + x];
                    hv = (std::min)(hv, kSinkH);
                }
            }
        } WTM();
        // THE CASTLE'S ISLAND (2026-12-26, engine/castle_island.h): an irregular shore round the walls instead of the square pad's
        // own - laid here, after the baseline, so that every reader of these heights has it and no shader needs to know.
        for (int z = 0, Wv = hm.width(); z < Wv; ++z) {
            const float wz = hm.origin_z + float(z) * hm.cell;
            if (std::abs(wz) > castle_island::kReach) continue;
            for (int x = 0; x < Wv; ++x) {
                const float wx = hm.origin_x + float(x) * hm.cell;
                if (std::abs(wx) > castle_island::kReach) continue;
                float& hv = hm.heights[size_t(z) * Wv + x];
                hv = castle_island::ground(hv, wx, wz);
            }
        } WTM();
        // Castle road: levelled spline from the gate into the valley.
        // Carved into the SOURCE heights here so raster, BLAS, Jolt, the
        // shadow/aux bakes and grass all agree with the shader paving.
        // (with a side road to the chapel door: the chapel stands at
        // (42.7, 118.8), its door faces -x)
        const glm::vec2 chapel_door(35.2f, 118.8f);
        eng.castle_road_ = make_castle_road(hm, eng.rt_.water_level, hp.plateau_height + 0.05f, &chapel_door);
        carve_heights(eng.castle_road_, hm); WTM();
        eng.castle_road_.paved_bb_min = eng.castle_road_.bb_min; eng.castle_road_.paved_bb_max = eng.castle_road_.bb_max;
        eng.castle_road_.with_highways = true;        // (from here on: what is scattered keeps off the castle lane too)
        for (int li = 0; li < highway::line_count(); ++li)
            for (const glm::vec3& p : highway::line_points(li)) {
                if (std::abs(p.x) > 1040.0f || std::abs(p.z) > 1040.0f) continue;
                eng.castle_road_.bb_min = glm::min(eng.castle_road_.bb_min, glm::vec2(p.x, p.z) - glm::vec2(26.0f));
                eng.castle_road_.bb_max = glm::max(eng.castle_road_.bb_max, glm::vec2(p.x, p.z) + glm::vec2(26.0f));
            }
        // The car park at the castle lane's end (terrain.h kCastlePark): a terrace at the
        // height the lane arrives at, eased into the knoll over 8 m. (After the baseline: the
        // shader gets it as the bake's difference.)
        if (glm::vec3 le, ld; highway::lane_end(le, ld)) {
            const glm::vec2 c(0.5f * (kCastlePark[0] + kCastlePark[2]), 0.5f * (kCastlePark[1] + kCastlePark[3]));
            const glm::vec2 half(0.5f * (kCastlePark[2] - kCastlePark[0]) + 1.5f, 0.5f * (kCastlePark[3] - kCastlePark[1]) + 1.5f);
            // (The ground lies 45 cm under the slab's top: drawn close by, the ground carries
            //  its own relief and grass, and level with the slab it stood up through the asphalt.
            //  Not under the lane where it comes in: there the road's own shelf stays.)
            const float blend = 8.0f, pad = le.y - 0.45f;
            const int Wv = hm.width();
            for (int z = 0; z < Wv; ++z) {
                const float wz = hm.origin_z + float(z) * hm.cell;
                const float ez = std::abs(wz - c.y) - half.y;
                if (ez > blend) continue;
                for (int x = 0; x < Wv; ++x) {
                    const float wx = hm.origin_x + float(x) * hm.cell;
                    const float ex = std::abs(wx - c.x) - half.x;
                    if (ex > blend) continue;
                    const float d = glm::length(glm::vec2(std::max(ex, 0.0f), std::max(ez, 0.0f)));
                    float& hv = hm.heights[size_t(z) * Wv + x];
                    const float on_lane = 1.0f - glm::smoothstep(highway::kVerge, highway::kVerge + 7.0f, highway::distance(wx, wz));
                    // (inside the car park the terrace is the ground, whatever the lane's banks say;
                    //  round it, the lane's own shelf is left alone)
                    hv = glm::mix(hv, pad, d <= 0.0f ? 1.0f : (1.0f - glm::smoothstep(0.0f, blend, d)) * (1.0f - on_lane));
                    // (2026-12-10: the lane's BELL MOUTH - highway.h kEnd, end_mouth_out - lies at the road's own level, and
                    //  so does the strip under the slab's edge the ground's road runs on under (1.6 m); the ground round
                    //  the mouth eases to it over 3 m. Else its corners were paving on the knoll's slope, or 45 cm down
                    //  where the terrace reached them.)
                    {
                        const float u = kCastlePark[2] - wx, v = wz - le.z;
                        if (u > -highway::kLaneMouthR - 4.0f && u < 2.6f && std::abs(v) < 12.0f) {
                            const float hwl = highway::kPaved * highway::line_width(highway::road_line("castle_lane"));
                            const float out = u >= 0.0f ? (u < 1.6f ? std::abs(v) - (hwl + highway::kLaneMouthR) : 1e9f)
                                                        : highway::end_mouth_out(u, v, hwl, highway::kLaneMouthR);
                            const float w = 1.0f - glm::smoothstep(0.3f, 3.0f, out);
                            if (w > 0.0f) hv = glm::mix(hv, le.y, w);
                        }
                    }
                }
            }
            log::infof("[lane] the car park's terrace at %.2f m (%.0f..%.0f, %.0f..%.0f); the lane ends at (%.1f, %.1f)", pad, kCastlePark[0], kCastlePark[2], kCastlePark[1], kCastlePark[3], le.x, le.z);
        } WTM();
        // The stone staircase from that car park down to the stone bridge (the package castle_stairs; engine/stone_stairs.h): the land
        // is cut for it.
        stairs_ = {};
        if (const places::Place* sp = places::home().find("castle_stairs"); sp && sp->has_at && place_package::record("castle_stairs")) {
            if (const res::Blob side = res::read("pkg:castle_stairs/stairs.col"); side.ok) stairs_ = stone_stairs::read(side.text(), sp->at.x, sp->at.y, sp->at.z);
            for (int z = 0, Wv = hm.width(); z < Wv; ++z)
                for (int x = 0; x < Wv; ++x) {
                    const float wx = hm.origin_x + float(x) * hm.cell, wz = hm.origin_z + float(z) * hm.cell;
                    if (wz < stairs_.z0 || wz > stairs_.z1) break;
                    if (stairs_.around(wx, wz)) { float& hv = hm.heights[size_t(z) * Wv + x]; hv = stone_stairs::ground(stairs_, hv, wx, wz); }
                }
            log::infof("[stairs] the castle stairs' ground: %zu marks", stairs_.m.size());
        } WTM();
        log::infof("[road] %zu centreline points carved", eng.castle_road_.pts.size());
        // VIBE_SCAN_CUTS=1: look for walls in the GROUND (not meshes): every 2 m over the home tile
        // (the baked grid) and every 4 m out to 3 km beyond it (the formula), a step between two
        // neighbouring samples of more than 5 m (home) / 8 m (beyond) - steeper than about 68 / 63
        // degrees over more than 5 m. Logged per 50 m square: the largest step, how many, and
        // whether the stream's carve or the river's reaches there.
        if (std::getenv("VIBE_SCAN_CUTS")) {
            struct Bin { float dh = 0.0f; int n = 0; float x = 0.0f, z = 0.0f; };
            std::vector<std::pair<long long, Bin>> bins;
            auto add = [&](float x, float z, float dh) {
                const long long key = (long long)std::floor(x / 50.0f) * 100000LL + (long long)std::floor(z / 50.0f);
                for (auto& b : bins) if (b.first == key) { ++b.second.n; if (dh > b.second.dh) b.second = Bin{ dh, b.second.n, x, z }; return; }
                bins.push_back({ key, Bin{ dh, 1, x, z } });
            };
            const auto t0 = std::chrono::steady_clock::now();
            for (float z = -1018.0f; z < 1018.0f; z += 2.0f)
                for (float x = -1018.0f; x < 1018.0f; x += 2.0f) {
                    const float h = hm.sample_world(x, z), dx = std::abs(hm.sample_world(x + 2.0f, z) - h), dz = std::abs(hm.sample_world(x, z + 2.0f) - h);
                    if (std::max(dx, dz) > 5.0f) add(x, z, std::max(dx, dz));
                }
            const size_t home_bins = bins.size();
            for (float z = -4020.0f; z < 4020.0f; z += 4.0f)
                for (float x = -4020.0f; x < 4020.0f; x += 4.0f) {
                    if (std::abs(x) < 1024.0f && std::abs(z) < 1024.0f) continue;
                    const float h = world_ground_height(x, z, eng.rt_.water_level, 9);
                    const float dx = std::abs(world_ground_height(x + 4.0f, z, eng.rt_.water_level, 9) - h), dz = std::abs(world_ground_height(x, z + 4.0f, eng.rt_.water_level, 9) - h);
                    if (std::max(dx, dz) > 8.0f) add(x, z, std::max(dx, dz));
                }
            log::infof("[cuts] scanned in %.1f s: %zu squares of 50 m with a wall in the ground (%zu on the home tile)", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), bins.size(), home_bins);
            for (size_t i = 0; i < bins.size() && i < 200; ++i) {
                const Bin& b = bins[i].second;
                const wc::At A = wc::at(wc::stream(eng.rt_.water_level), glm::vec2(b.x, b.z));
                log::infof("[cuts] (%.0f, %.0f): step %.1f m, %d samples; stream %s (dist %.0f), river edge %.0f m", double(b.x), double(b.z), double(b.dh), b.n,
                           A.on ? "near" : "-", double(A.dist), double(world_river_distance(b.x, b.z)));
            }
        } WTM();
        // The streams keep off the roads (levels/city/world/home.streams has no crossings: no bridge or culvert is
        // made for one). A course that comes within its carve of a road's middle is named in the log.
        {
            const wc::Course& st = wc::stream(eng.rt_.water_level);
            for (size_t ri = 0; ri < st.runs.size(); ++ri) {
                const wc::Run& R = st.runs[ri];
                int near_n = 0; glm::vec2 first_at(0.0f); float closest = 1e9f;
                for (int k = R.first; k < R.last; ++k) {
                    const glm::vec2 a(st.pts[size_t(k)]), b(st.pts[size_t(k) + 1]);
                    const float L = glm::distance(a, b), reach = std::abs(st.pts[size_t(k)].w) + 6.0f;
                    for (float s = 0.0f; s < L; s += 2.0f) {
                        const glm::vec2 p = glm::mix(a, b, s / std::max(L, 1e-3f));
                        float hd = 1e9f, hh, hs;
                        if (!highway::nearest(p.x, p.y, 40.0f, hd, hh, hs)) hd = 1e9f;
                        const float cd = eng.castle_road_.empty() ? 1e9f : eng.castle_road_.distance(p.x, p.y);
                        const float d = std::min(std::abs(hd) - 4.0f, cd - 3.0f);
                        closest = std::min(closest, d);
                        if (d < reach) { if (near_n++ == 0) first_at = p; }
                    }
                }
                if (near_n > 0) log::infof("[stream] course %zu comes within its banks of a road %d times, first at (%.0f, %.0f) - move its line in assets/world/home.streams", ri, near_n, double(first_at.x), double(first_at.y));
                else if (closest < 30.0f) log::infof("[stream] course %zu: no road nearer than %.0f m to its banks", ri, double(closest));
                else log::infof("[stream] course %zu: no road within 40 m", ri);
            }
        }
        // VIBE_DUMP_MAP=<file.ppm>[,x0,z0,x1,z1[,metres per pixel]]: a plan of the land as it is
        // now - heights shaded, 10 m contours, water, the highways' lines (red), the castle road
        // (yellow) - for laying out what is built on it. Default: from the castle to the river's mouth.
        if (const char* dm = std::getenv("VIBE_DUMP_MAP")) {
            char file[512] = "map.ppm";
            float x0 = -200.0f, z0 = -150.0f, x1 = 2100.0f, z1 = 1000.0f, mpp = 2.0f;
            std::sscanf(dm, "%511[^,],%f,%f,%f,%f,%f", file, &x0, &z0, &x1, &z1, &mpp);
            const int W = int((x1 - x0) / mpp), H = int((z1 - z0) / mpp);
            std::vector<uint8_t> img(size_t(W) * H * 3);
            auto ground = [&](float x, float z) {
                return (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? hm.sample_world(x, z) : world_ground_height(x, z, eng.rt_.water_level, 9);
            };
            for (int j = 0; j < H; ++j)
                for (int i = 0; i < W; ++i) {
                    const float x = x0 + (float(i) + 0.5f) * mpp, z = z0 + (float(j) + 0.5f) * mpp;
                    const float h = ground(x, z), hx = ground(x + mpp, z), hz = ground(x, z + mpp);
                    const float slope = glm::length(glm::vec2(hx - h, hz - h)) / mpp;
                    float shade = glm::clamp(0.75f + 0.9f * ((h - hx) + (h - hz)) / mpp, 0.25f, 1.25f);
                    glm::vec3 c = glm::mix(glm::vec3(0.35f, 0.55f, 0.28f), glm::vec3(0.75f, 0.70f, 0.60f), glm::clamp((h - eng.rt_.water_level) / 90.0f, 0.0f, 1.0f)) * shade;
                    if (slope > 0.7f) c = glm::mix(c, glm::vec3(0.45f, 0.30f, 0.25f), 0.6f);          // steep: over 35 degrees
                    c = glm::mix(c, glm::vec3(0.08f, 0.22f, 0.10f) * shade, 0.75f * glm::clamp(world_forest(x, z, h, 1.0f / std::sqrt(1.0f + slope * slope), eng.rt_.water_level), 0.0f, 1.0f));      // woods: dark green
                    if (int(std::floor(h / 10.0f)) != int(std::floor(hx / 10.0f)) || int(std::floor(h / 10.0f)) != int(std::floor(hz / 10.0f))) c *= 0.7f;
                    if (h < eng.rt_.water_level) c = glm::vec3(0.20f, 0.38f, 0.70f);
                    float hd, hh, hs;
                    if (highway::nearest(x, z, 40.0f, hd, hh, hs) && std::abs(hd) < 5.5f) c = glm::vec3(0.9f, 0.1f, 0.1f);
                    if (!eng.castle_road_.empty() && eng.castle_road_.distance(x, z) < 2.0f) c = glm::vec3(0.95f, 0.85f, 0.1f);
                    if (std::abs(std::fmod(x + 10000.0f, 100.0f)) < mpp || std::abs(std::fmod(z + 10000.0f, 100.0f)) < mpp) c *= (std::abs(std::fmod(x + 10000.0f, 500.0f)) < mpp || std::abs(std::fmod(z + 10000.0f, 500.0f)) < mpp) ? 0.55f : 0.88f;
                    uint8_t* p = &img[(size_t(j) * W + i) * 3];
                    for (int k = 0; k < 3; ++k) p[k] = uint8_t(glm::clamp(c[k], 0.0f, 1.0f) * 255.0f);
                }
            if (x1 - x0 <= 800.0f) {                      // (a small plan: the heights as numbers too, every 25 m)
                const float gstep = std::clamp(std::max(x1 - x0, z1 - z0) / 24.0f, 1.0f, 25.0f);      // (25 columns or rows at most; 25 m apart on a plan up to 600 m)
                for (float z = z0; z <= z1 + 0.1f; z += gstep) {
                    std::string row;
                    char b[32];
                    for (float x = x0; x <= x1 + 0.1f; x += gstep) { std::snprintf(b, sizeof(b), "%5.1f", double(ground(x, z))); row += b; }
                    log::infof("[map] z %5.0f:%s", double(z), row.c_str());
                }
                for (float z = z0; z <= z1 + 0.1f; z += gstep) {        // (the water's level there: the datum + water_level_off - the sea stands 1 m under it)
                    std::string row;
                    char b[32];
                    for (float x = x0; x <= x1 + 0.1f; x += gstep) { std::snprintf(b, sizeof(b), "%5.1f", double(eng.rt_.water_level + water_level_off(x, z))); row += b; }
                    log::infof("[map] level z %5.0f:%s", double(z), row.c_str());
                }
            }
            if (FILE* f = std::fopen(file, "wb")) { std::fprintf(f, "P6\n%d %d\n255\n", W, H); std::fwrite(img.data(), 1, img.size(), f); std::fclose(f); }
            log::infof("[map] %s: %d x %d px, x %.0f..%.0f, z %.0f..%.0f, %.1f m a pixel; water %.2f; castle road ends at (%.1f, %.1f, %.1f)", file, W, H, x0, x1, z0, z1, mpp,
                       eng.rt_.water_level, eng.castle_road_.empty() ? 0.0f : eng.castle_road_.pts.back().x, eng.castle_road_.empty() ? 0.0f : eng.castle_road_.pts.back().y, eng.castle_road_.empty() ? 0.0f : eng.castle_road_.pts.back().z);
            for (int b = 0; b < highway::span_count(); ++b) {
                int li; float s0, s1; highway::span(b, li, s0, s1);
                glm::vec3 pa, pb; glm::vec2 d;
                if (highway::point_on(li, s0, pa, d) && highway::point_on(li, s1, pb, d))
                    log::infof("[map] bridge %d on line %d: from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f), s %.0f..%.0f", b, li, pa.x, pa.y, pa.z, pb.x, pb.y, pb.z, s0, s1);
            }
            for (int li = 1; li < highway::line_count(); ++li) {
                const std::vector<glm::vec3>& P = highway::line_points(li);
                float len = 0.0f, steep = 0.0f, lowest = 1e9f, highest = -1e9f; int wet = 0; size_t steep_at = 0;
                for (size_t i = 1; i < P.size(); ++i) {
                    const float dl = glm::distance(glm::vec2(P[i].x, P[i].z), glm::vec2(P[i - 1].x, P[i - 1].z));
                    len += dl; if (dl > 0.1f && std::abs(P[i].y - P[i - 1].y) / dl > steep) { steep = std::abs(P[i].y - P[i - 1].y) / dl; steep_at = i; }
                    lowest = std::min(lowest, P[i].y); highest = std::max(highest, P[i].y);
                    if (world_ground_height_natural(P[i].x, P[i].z, eng.rt_.water_level, 9) < eng.rt_.water_level) ++wet;
                }
                log::infof("[map] line %d: %zu points, %.0f m, heights %.1f..%.1f, steepest %.1f %%, %d points over water; from (%.1f, %.1f, %.1f) to (%.1f, %.1f, %.1f)", li, P.size(), len, lowest, highest,
                           steep * 100.0f, wet, P.front().x, P.front().y, P.front().z, P.back().x, P.back().y, P.back().z);
                log::infof("[map]   steepest at point %zu (%.1f, %.1f, %.1f)", steep_at, P[steep_at].x, P[steep_at].y, P[steep_at].z);
                for (size_t i = (steep_at > 12 ? steep_at - 12 : 0); i < std::min(P.size(), steep_at + 12); i += 3) log::infof("[map]     %zu: (%.1f, %.2f, %.1f)", i, P[i].x, P[i].y, P[i].z);
                for (size_t i = 0; i < P.size(); i += 100)
                    log::infof("[map]   %4zu: (%.1f, %.1f, %.1f) ground %.1f", i, P[i].x, P[i].y, P[i].z, world_ground_height_natural(P[i].x, P[i].z, eng.rt_.water_level, 9));
            }
        } WTM();
        if (std::getenv("VIBE_AIRFIELD_SEARCH"))          // (where the airfield could go: vk_engine/airfield.cpp)
            eng.sys<AirfieldSys>().airfield_site_search([&](float x, float z) { return (std::abs(x) < 1020.0f && std::abs(z) < 1020.0f) ? hm.sample_world(x, z) : world_ground_height(x, z, eng.rt_.water_level, 9); }, eng.rt_.water_level);
        // THE PLACES THAT STAND ON THE STORED HEIGHTS (`ground stored blend <m>` in a places file - engine/world_places.h;
        // 2026-12-10: the chapel is a place package, levels/city/places/chapel, and this was its own block with its numbers
        // typed in): a level pad cut into the SOURCE heights (so the drawn ground, physics and plants all agree) on the
        // place's outline, at the mean height under its middle, easing back into the slope over the blend.
        for (const places::Place& spl : places::home().all()) {
            if (!(spl.stored_blend > 0.0f) || spl.shape != places::Shape::Rect) continue;
            const glm::vec2 c(0.5f * (spl.a.x + spl.a.z), 0.5f * (spl.a.y + spl.a.w));
            const glm::vec2 half(0.5f * (spl.a.z - spl.a.x), 0.5f * (spl.a.w - spl.a.y));      // the level area (the chapel: the church + a walk round it)
            if (std::abs(c.x) + half.x > 1020.0f || std::abs(c.y) + half.y > 1020.0f) { log::warnf("[places] %s: `ground stored` outside the home tile's heights - not levelled", spl.id.c_str()); continue; }
            const float blend = spl.stored_blend;
            // (the mean over the inner half of the outline, a sample every 1.5 m)
            const int sx = int(std::lround(0.5f * half.x / 1.5f)), sz = int(std::lround(0.5f * half.y / 1.5f));
            float sum = 0.0f; int cnt = 0;
            for (int j = -sz; j <= sz; ++j)
                for (int i = -sx; i <= sx; ++i) { sum += hm.sample_world(c.x + float(i) * 1.5f, c.y + float(j) * 1.5f); ++cnt; }
            const float pad = sum / float(cnt);
            const int Wv = hm.width();
            for (int z = 0; z < Wv; ++z) {
                const float wz = hm.origin_z + float(z) * hm.cell;
                const float ez = std::abs(wz - c.y) - half.y;
                if (ez > blend) continue;
                for (int x = 0; x < Wv; ++x) {
                    const float wx = hm.origin_x + float(x) * hm.cell;
                    const float ex = std::abs(wx - c.x) - half.x;
                    if (ex > blend) continue;
                    const float d = glm::length(glm::vec2(std::max(ex, 0.0f), std::max(ez, 0.0f)));
                    const float w = 1.0f - glm::smoothstep(0.0f, blend, d);
                    float& hv = hm.heights[size_t(z) * Wv + x];
                    hv = glm::mix(hv, pad, w);
                }
            }
            log::infof("[places] %s: its pad levelled in the stored heights at (%.1f, %.2f, %.1f), %.0f x %.0f m, blend %.0f m", spl.id.c_str(), c.x, pad, c.y, 2.0f * half.x, 2.0f * half.y, blend);
            if (spl.id == "chapel") {      // (behaviour by the place's id: its graveyard, candles, lantern, door ask where it stands)
                eng.church_pos_ = glm::vec3(c.x, pad, c.y);
                log::infof("[church] pad at (%.1f, %.2f, %.1f), road %.1f m away", c.x, pad, c.y,
                           eng.castle_road_.empty() ? -1.0f : eng.castle_road_.distance(c.x, c.y));
            }
        } WTM();
        // Cache for collision + Phase 4 sculpt access.
        eng.terrain_data_.dim = hm.dim;
        eng.terrain_data_.cell = hm.cell;
        eng.terrain_data_.origin_x = hm.origin_x;
        eng.terrain_data_.origin_z = hm.origin_z;
        eng.terrain_data_.heights = hm.heights;
        eng.terrain_base_.take(terrain_baseline, eng.terrain_data_.heights, eng.terrain_data_.dim + 1);      // (only where they differ)
        std::vector<float>().swap(terrain_baseline);
        log::infof("[terrain] the baseline kept where it differs: %.1f MB", double(eng.terrain_base_.bytes()) / 1048576.0);
        // Final sculpted heights are immutable through the end of init_world.
        collision_samples = startup::preparation->submit(-1,32,[this] {
            const int W = eng.terrain_data_.dim+1, physics_samples = W-W%2;
            // Build the physics-only height buffer (a copy — visual raymarch
            // keeps terrain_data_.heights as-is). Inside the castle plateau
            // we depress the floor by kCastleSink so it sits well below the
            // 5 cm castle-floor brush at Y=22.05. Without this, any FBM
            // residue or loaded sculpt deltas inside the plateau become
            // physics-only "invisible hills" (visible terrain is discarded
            // inside the castle, but Jolt still collides against them) and
            // bounce the player up and down on what looks like flat tile.
            // 0.6 m drop > kStepDown (0.45) so the heightmap-clamp branches
            // never fire when the player is on the brush floor.
            // Hard-coded to match the hp.* values used at heightmap-gen
            // time (line ~1363) — hp itself is out of scope here.
            const float kCastleSink   = 0.6f;
            const float kPlateauH     = 22.0f;
            // 10.5 m so the depressed zone stays strictly UNDER the courtyard
            // brush floor (which extends to cr-wt/2 в‰€ 10.70 m on each axis).
            // Previously 11.5 m — wider than the brush — left a ~50 cm
            // ring where the depressed Jolt heightfield was the only collider
            // and the brush didn't cover it. Boxes landing or rolling into
            // that ring dropped to y=21.4 while the visible mesh terrain was
            // rendered at yв‰€22, reading as "box inside terrain".
            const float kSinkRadius   = 10.5f;
            const float kSinkLimit    = kPlateauH - kCastleSink;
            const glm::vec2 plateau_c(0.0f, 0.0f);
            std::vector<float> jolt_heights(static_cast<size_t>(physics_samples) *
                                             static_cast<size_t>(physics_samples));
            startup::Key key;
            key.add(W); key.add(eng.terrain_data_.cell);
            key.add(eng.terrain_data_.origin_x); key.add(eng.terrain_data_.origin_z);
            key.add(eng.terrain_data_.heights); key.add(kSinkRadius); key.add(kSinkLimit);
            startup::Entry collision("collision-v1",key);
            collision.path = cache_path("startup/collision-v1-0.bin"); // retain only the latest terrain revision
            if (collision.load({jolt_heights})) return jolt_heights;
            for (int z = 0; z < physics_samples; ++z) {
                float wz = eng.terrain_data_.origin_z +
                           static_cast<float>(z) * eng.terrain_data_.cell;
                for (int x = 0; x < physics_samples; ++x) {
                    float wx = eng.terrain_data_.origin_x +
                               static_cast<float>(x) * eng.terrain_data_.cell;
                    float h = eng.terrain_data_.heights[
                        static_cast<size_t>(z) * static_cast<size_t>(W) +
                        static_cast<size_t>(x)];
                    if (std::abs(wx - plateau_c.x) < kSinkRadius &&
                        std::abs(wz - plateau_c.y) < kSinkRadius) {
                        h = std::min(h, kSinkLimit);
                    }
                    jolt_heights[static_cast<size_t>(z) *
                                  static_cast<size_t>(physics_samples) +
                                  static_cast<size_t>(x)] = h;
                }
            }
            collision.save({jolt_heights});
            return jolt_heights;
        });
        ++eng.terrain_rev_;
        WTM();
        // Skip the rasterised terrain (BLAS source mesh + CLOD patch)
        // when the procedural raymarch is the active terrain. Caveat:
        // toggling raymarch OFF at runtime lazy-builds via
        // ensure_terrain_raster_built.
        if (!eng.rt_.terrain_raymarch_enabled) {
            eng.terrain_mesh_ = build_terrain_mesh(eng.device_, eng.allocator_,
                                               eng.graphics_queue_, eng.graphics_queue_family_, hm);
            // Quadtree CLOD raster: shared instanced patch + min/max
            // pyramid. The vertex shader fetches heights from the
            // heightmap texture, so there is no per-chunk geometry to
            // bake — startup cost is a single 4.5 k-vertex mesh upload.
            eng.sys<TerrainDataSys>().init_terrain_clod();
        } else {
            log::info("[terrain] raymarch enabled — deferring mesh/CLOD "
                      "build (will lazy-build if raymarch is toggled off)");
        } WTM();
        loader::stage(loader::kPlaces);
        // Lift every level brush by plateau_height so the castle's y=0
        // baseline lands on the plateau surface. Cheaper than rewriting
        // level.cpp — the brush AABBs / world matrices update through the
        // same vector.
        for (auto& b : eng.world_.brushes) b.center.y += hp.plateau_height;
        for (auto& a : eng.world_.aabbs)   { a.min.y += hp.plateau_height;
                                          a.max.y += hp.plateau_height; }
        // render_aabbs are the same shape as aabbs (some SPOM walls are
        // inflated by kShellInflation -- see level.cpp::to_render_aabb)
        // so they need the SAME plateau lift. Skipping this would leave
        // SPOM wall frustum culls at y=0 while the geometry sits at
        // y=plateau_height -> all walls culled out at most camera angles.
        for (auto& a : eng.world_.render_aabbs) { a.min.y += hp.plateau_height;
                                              a.max.y += hp.plateau_height; }
        // Castle mesh parts (round towers, roofs, arch): same lift, then upload.
        for (auto& m : eng.world_.meshes) {
            for (auto& v : m.verts) v.p.y += hp.plateau_height;
            m.bmin.y += hp.plateau_height;
            m.bmax.y += hp.plateau_height;
        } WTM();
        eng.sys<BodySys>().animlab_build_world();                  // (the animation lab's floor, with --animlab only: player/animlab.cpp)
        // (the chapel is a place package since 2026-12-10 - levels/city/places/chapel, streamed by the one loader; it is "placed"
        //  when its package is of this run and its pad was cut above)
        eng.church_placed_ = eng.church_pos_ != glm::vec3(0.0f) && place_package::record("chapel") != nullptr && !std::getenv("VIBE_NO_PLACE_PACKAGES");
        // VIBE_DUMP_HOME_GROUND=<file>: the stored heights and the castle road as they are now - what the castle's
        // surroundings were placed on until 2026-12-13 - for vibe_placeauthor castle_grounds (engine/home_ground_dump.h).
        if (const char* hg = std::getenv("VIBE_DUMP_HOME_GROUND")) {
            home_ground::Dump d;
            d.hm = hm; d.road = eng.castle_road_; d.water = eng.rt_.water_level; d.plateau = hp.plateau_height;
            d.church = eng.church_pos_; d.church_placed = eng.church_placed_;
            log::infof("[home ground] %s %s (%d cells a side, %.2f m)", home_ground::write(hg, d) ? "written to" : "NOT written to", hg, hm.dim, double(hm.cell));
        }
        // THE CASTLE'S SURROUNDINGS ARE PLACE PACKAGES (2026-12-13, batch 4, agent "pkg4"; docs/ARCHITECTURE.md "Step R"):
        // the stone bridge is levels/city/places/castle_grounds, the seven outpost towers levels/city/places/castle_outpost_1 .. 7 -
        // written by vibe_placeauthor castle_grounds / castle_outposts from what this function placed them on until then
        // (the dump above), streamed by the one loader. What stays here is behaviour, fed from castle_grounds' marks: the
        // lamp posts and gravestones (built here in the old order: a crater collapses them), the bridge's deck, piers and
        // keep-out, the towers' keep-out from their places. (The anti-aircraft vehicles: vehicles/aa.cpp.)
        if (level) castle_grounds_marks(hm);
        WTM();
        if (level) eng.sys<RocketSys>().place_launch_site();         // the rocket's pad, tower and control house, and after them every place of the city (rocket.cpp)
        else eng.sys<PackagesSys>().place_packages();                // (places from elsewhere: worlds/, world_sources.txt)
        WTM();
        if (level && !eng.church_placed_) log::warnf("[church] the place package `chapel` (assets/places/chapel) is not there - no chapel");
        // Procedural trees, bushes, rock formations: GPU-instanced with LOD

        // over the whole map (vegetation.cpp). Adds trunk / rock colliders.
        if (level) eng.sys<AirDefenceSys>().place_aa_vehicles();   WTM();           // before vegetation (keep-out)
        // These ray-tracing inputs are final now. Upload and build them
        // together while the CPU registers vehicles and prepares forests.
        {
            GpuAsyncBatch batch(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
            eng.sys<AirDefenceSys>().init_aa_meshes(); WTM();
            eng.sys<PackagesSys>().build_mesh_part_blas(eng.aa_parts_);
            eng.sys<PackagesSys>().build_mesh_part_blas(eng.sam_missile_parts_);
            eng.sys<RocketSys>().init_rocket_meshes(); WTM();
            eng.sys<PackagesSys>().build_mesh_part_blas(eng.rocket_parts_);
        }
        loader::note("Loading vehicles");
        const auto fleet_start = std::chrono::steady_clock::now();
        eng.sys<CarStreamSys>().init_jeep(); WTM();
        gpu_async_reap(eng.device_,false);
        log::infof("[world-step] fleet %.1f ms",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-fleet_start).count());                     // (jeep.cpp)
        loader::stage(loader::kForests);
        {
            auto t0 = std::chrono::steady_clock::now();
            eng.sys<PlantsSys>().init_vegetation_data(hm);
            auto t1 = std::chrono::steady_clock::now();
            eng.sys<PackagesSys>().init_castle_meshes();
            auto t2 = std::chrono::steady_clock::now();
            log::infof("[init] vegetation %.0f ms, castle meshes %.0f ms",
                       std::chrono::duration<double, std::milli>(t1 - t0).count(),
                       std::chrono::duration<double, std::milli>(t2 - t1).count());
        } WTM();
        // Where a game starts that has no saved place (vibe_settings.cfg restores the player's
        // own after this): at the service station, by the mart's north end, looking south
        // along the building - where the user stood on 2026-11-25 when asking for this.
        // (Until then: by the castle, at (0, 1.5 + plateau, 12).)
        eng.player_.position = glm::vec3(1610.13f, 43.1f, 521.11f);
        eng.player_.yaw = 3.33548f;
        eng.player_.pitch = -0.264327f;

        // Now that brushes are at their final positions, pre-bake the
        // static model matrices used every frame by the depth pre-pass,
        // color pass and sun-shadow pass. Static brushes don't move
        // after this; rebuilding (translate*scale) ~190 × 3 passes per
        // frame was ~25 µs/frame and a perfect cache target. (Perf P3.)
        eng.static_brush_models_.resize(eng.world_.brushes.size()); WTM();
        for (size_t i = 0; i < eng.world_.brushes.size(); ++i) {
            const auto& b = eng.world_.brushes[i];
            eng.static_brush_models_[i] =
                glm::translate(glm::mat4(1.0f), b.center) *
                glm::scale    (glm::mat4(1.0f), b.size);
        } WTM();

        // Grass: scatter blades on the heightmap. Acceptance band +
        // slope test mean only the grass-coloured layer of the
        // terrain (low altitude, gentle slope) gets covered. Cap at
        // 200k blades for a healthy density without bloating VRAM.
        GrassParams gp{};
        // Cover the plateau too — slopes, valleys, and the plateau
        // courtyard around the castle. Castle stones are excluded by
        // the keep-out rectangle below so blades never poke through
        // the brushes themselves.
        // Placement bounds are GENEROUS — the runtime altitude
        // sliders (rt_.grass_alt_min/max) shape the visible band
        // without re-baking. Cover most reasonable terrain heights.
        gp.height_min = -20.0f;
        gp.height_max = 200.0f;
        // Concentrate blades in a 200m square around the castle so the
        // density is high (~12 blades/m²) where the player actually
        // sees grass. Spreading them across the full 1km map gave
        // ~0.5/m² (about a metre between blades — looks bald).
        gp.half_extent = 200.0f;
        // Inner keep is ~6m square at origin. Keep blades out of the
        // keep interior only; the outer courtyard between keep and
        // perimeter walls gets grass too. Blades whose footprint
        // overlaps a brush stay invisible — the wall geometry occludes
        // them from outside views.
        gp.keep_out_xz = glm::vec2(12.0f, 12.0f);  // full castle footprint
        gp.road = &eng.castle_road_;
        // 800k placed blades: density slider 0..4 maps to render
        // fraction (density / 4) × placed, so density=1.0 → 200k,
        // density=4.0 → 800k. Earlier 2M cap meant density=4 fired
        // ~10M sun shadow rays/frame (5 verts each) and pushed the
        // GPU into TDR. 800k keeps the worst case at ~4M rays which
        // the 4080 handles comfortably even with the rest of the
        // RT load (terrain shadows, AO, GI).
        gp.max_blades  = 800000;
        // Skip 800k-blade placement when raymarch grass will be drawn —
        // the rasterised grass buffer would never get sampled. Toggling
        // raymarch grass OFF at runtime requires a restart.
        if (!eng.rt_.grass_raymarch_enabled) {
            eng.grass_ = build_grass(eng.device_, eng.allocator_,
                                 eng.graphics_queue_, eng.graphics_queue_family_,
                                 hm, gp);
        } else {
            log::info("[grass] raymarch grass enabled — deferring placement "
                      "build (will lazy-build if raymarch grass is toggled off)");
        } WTM();

        // Ground clutter (AAA Phase 3): rocks + pebbles scattered by
        // splat rules. Rendered regardless of which grass path is on.
        eng.terrain_hp_ = hp;
        eng.sys<PlantsSys>().build_scatter_from(hm); WTM();          // veg_zones.cpp (also used when grass is repainted)
    } WTM();

    eng.physics_ = std::make_unique<PhysicsWorld>();
    const size_t veg_begin = std::min(eng.veg_col_begin_, eng.world_.aabbs.size());
    // THE STATIC WORLD BY CELL (2026-12-01; physics_world.h static_set_group, static_cells.h): every box
    // here - the level's brushes, the castle's towers, the buildings, both kinds of bridge, the rails,
    // the trunks - goes into 128 m cells, a cell ONE body only while something is near it
    // (phys_stream_tick, game_loop.cpp). Was a body per box for most of them (1160 bodies of Jolt's 2048
    // at start-up; the interchange's flyovers overran it). (The old way, a body per box
    // behind VIBE_STATIC_BODIES_OLD, was taken out 2026-12-05: it had lost the road bridges' decks - nothing to drive on.)
    {
        std::vector<PhysicsWorld::StaticBox> wb;
        wb.reserve(veg_begin);
        for (const auto& b : eng.world_.brushes) wb.push_back({b.center, b.size * 0.5f});
        for (size_t i = eng.world_.brushes.size(); i < veg_begin; ++i) {
            if (ramp_wall::walk_boxes.contains(i)) continue;
            const auto& a = eng.world_.aabbs[i];
            wb.push_back({(a.min + a.max) * 0.5f, (a.max - a.min) * 0.5f});
        }
        eng.physics_->static_set_group(PhysicsWorld::kStaticWorld, wb.data(), wb.size());
        std::vector<PhysicsWorld::StaticBox> vb;
        vb.reserve(eng.world_.aabbs.size() - veg_begin);
        for (size_t i = veg_begin; i < eng.world_.aabbs.size(); ++i) {
            if (ramp_wall::walk_boxes.contains(i)) continue;
            vb.push_back(road_rock::collider(eng.world_.aabbs[i]));
        }
        eng.physics_->static_set_group(PhysicsWorld::kStaticVegetation, vb.data(), vb.size());
        // THE STONE BRIDGE'S DECK (2026-12-01): it had no collider at all - level.cpp append_stone_bridge gives the walker a
        // smooth floor (stone_bridge_deck_height) and the physics only the parapets and the abutments' columns, 0.45 m under
        // the road. A car stood on those at the ends and fell through over the arches at (64, 317); a bolt, a crate or a body
        // went through the road. Now the deck is triangles, from the same height function, 0.5 m apart along it and a
        // hand's width wider than the road each side (into the parapets' columns: no slot along the kerb).
        std::vector<glm::vec3> deck;
        if (eng.bridge_placed_) {
            const float width = 2.0f * eng.castle_road_.half_width, hw = 0.5f * width + 0.08f;
            const glm::vec2 a2(eng.bridge_a_.x, eng.bridge_a_.z), b2(eng.bridge_b_.x, eng.bridge_b_.z);
            const float L = glm::length(b2 - a2);
            const glm::vec2 d = (b2 - a2) / std::max(L, 1e-3f), n(-d.y, d.x);
            auto at = [&](float s, float u) {
                const glm::vec2 p = a2 + d * s + n * u;
                const float sc = std::clamp(s, 0.0f, L);
                const glm::vec2 q = a2 + d * sc;      // (the height across is the centre line's: the function is flat across)
                return glm::vec3(p.x, game::stone_bridge_deck_height(eng.bridge_a_, eng.bridge_b_, width, q.x, q.y), p.y);
            };
            const int ns = int(std::ceil((L + 1.0f) / 0.5f));
            for (int k = 0; k < ns; ++k) {
                const float s0 = -0.5f + float(k) * 0.5f, s1 = std::min(s0 + 0.5f, L + 0.5f);
                const glm::vec3 p00 = at(s0, -hw), p01 = at(s0, hw), p10 = at(s1, -hw), p11 = at(s1, hw);
                auto push = [&](glm::vec3 x, glm::vec3 y, glm::vec3 z) {      // (wound so the face looks up)
                    if (glm::cross(y - x, z - x).y < 0.0f) std::swap(y, z);
                    deck.push_back(x); deck.push_back(y); deck.push_back(z);
                };
                push(p00, p10, p11);
                push(p00, p11, p01);
            }
        }
        // (and the road bridges' and flyovers' decks and parapets as drawn: bridges.cpp g_hw_deck_tris)
        const size_t stone_tris = deck.size() / 3;
        deck.insert(deck.end(), g_hw_deck_tris.begin(), g_hw_deck_tris.end());
        if (!deck.empty()) eng.physics_->static_set_triangles(PhysicsWorld::kStaticWorld, deck.data(), deck.size());
        log::infof("[phys] static world by cell: %zu boxes of the level and its buildings, %zu of vegetation, %zu triangles of the stone bridge's deck, %zu of the road bridges'",
                   wb.size(), vb.size(), stone_tris, deck.size() / 3 - stone_tris);
    }
    // Heightfield collision for terrain. Player + crates collide cleanly
    // against the bumpy ground. Jolt requires the sample-count side to be
    // divisible by some block_size in [2, 8]; with dim=2048 (sample_count
    // = 2049, odd) we'd violate that, so we copy the first 2048×2048 sub-
    // grid into a packed buffer and pass that with dim=2047 (sample_count
    // = 2048, block_size 8 ✓). Player can't reach the world edge so the
    // single-cell shrinkage is invisible.
    if (!eng.terrain_data_.heights.empty()) {
        const int W = eng.terrain_data_.dim + 1;        // 2049
        const int physics_samples = (W % 2 == 0) ? W : (W - 1);  // 2048
        auto jolt_heights = collision_samples.get();
        // (on a worker: its 0.7 s overlaps the texture loading that follows; joined in init)
        eng.physics_->add_static_heightfield_async(
            std::move(jolt_heights), physics_samples - 1,
            glm::vec2(eng.terrain_data_.origin_x, eng.terrain_data_.origin_z),
            eng.terrain_data_.cell);
    } WTM();

    log::infof("Jolt: %d static bodies; dynamic boxes will spawn over time "
               "(max %d, every %.2fs)",
               eng.physics_->body_count(),
               kMaxDynProps, kSpawnInterval);
}

// The static world's cells (physics_world.h static_stream): where the player is - 512 m, for a bolt is
// aimed 400 m (game_loop.cpp) and a shot's impact is cast along it; what the physics has that moves
// it adds itself (crates, bolts, bodies, the car). The cells round the player's feet are there
// before anything this frame asks; the rest come from a worker, nearest first.
void SitesSys::phys_stream_tick() {
    if (!eng.physics_) return;
    PhysicsWorld::StreamPlace pl;
    pl.pos = eng.player_.position;
    pl.want = 512.0f;
    pl.urgent = std::min(64.0f + glm::length(eng.player_.velocity) * 0.25f, 512.0f);
    // THE SLOPING PAVED PADS (2026-12-01; a level pad is collider boxes: rocket.cpp paved_colliders): a ramp to a road, a
    // drive's end, the airfield road - their tops as triangles in the static cells (group kStaticPaving), in pieces of at
    // most 8 m (a triangle goes to the cell of its middle). Sent again whenever the pads change (the airfield's come later).
    // The sorting into cells is a worker's (2026-12-30: a city's roads are 60,000 triangles, and each of its files coming in was 10 - 20 ms
    // of a frame here). When the chart has changed what lies there is in the numbers of another one: it goes at once, and the new is waited for
    // where somebody stands or drives on such a road.
    struct Paving { PhysicsWorld::StaticTriangles cells; size_t triangles = 0; };
    static std::future<Paving> paving;
    static uint64_t sent = ~0ull;
    static uint32_t sent_chart = ~0u;
    const auto put = [&] {
        CPU_SCOPE("+ph-paving");
        Paving p = paving.get();
        static const bool lp = std::getenv("VIBE_LOG_FEET") != nullptr;
        if (lp) log::infof("[feet] the sloping pads: %zu triangles in the static cells (of %zu pads)", p.triangles, eng.drive_pads_.size());
        eng.physics_->static_set_triangles(PhysicsWorld::kStaticPaving, std::move(p.cells));
    };
    if (paving.valid() && paving.wait_for(std::chrono::seconds(0)) == std::future_status::ready) put();
    const uint64_t have = eng.sys<PackagesSys>().pkg_lists_gen() * 65536u + eng.drive_pads_.size();      // (the pads are the chart's: a change of chart writes them again - pkg_lists_gen)
    const bool other_chart = globe::chart_serial() != sent_chart;
    if (have != sent && (other_chart || !paving.valid())) {
        const bool first = sent == ~0ull;
        sent = have; sent_chart = globe::chart_serial();
        paving = std::async(std::launch::async, [pads = eng.drive_pads_, roads = eng.sys<PackagesSys>().pkg_road_surfaces()] {
            Paving out;
            std::vector<glm::vec3> tri;
            for (const DrivePad& p : pads) {
                if (std::abs(p.h1 - p.h0) <= 1e-3f) continue;
                const int nx = std::max(1, int(std::ceil((p.x1 - p.x0) / 8.0f))), nz = std::max(1, int(std::ceil((p.z1 - p.z0) / 8.0f)));
                auto at = [&](int i, int j) {
                    const float t = float(i) / float(nx);
                    return glm::vec3(p.x0 + (p.x1 - p.x0) * t, p.h0 + (p.h1 - p.h0) * t, p.z0 + (p.z1 - p.z0) * float(j) / float(nz));
                };
                auto push = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {      // (wound so the face looks up)
                    if (glm::cross(b - a, c - a).y < 0.0f) std::swap(b, c);
                    tri.push_back(a); tri.push_back(b); tri.push_back(c);
                };
                for (int j = 0; j < nz; ++j)
                    for (int i = 0; i < nx; ++i) { push(at(i, j), at(i + 1, j), at(i + 1, j + 1)); push(at(i, j), at(i + 1, j + 1), at(i, j + 1)); }
            }
            for (const RoadSurface& r : roads)      // (and the hosted places' roads)
                for (const glm::vec3& p : *r.tri) tri.push_back(glm::vec3(r.X * glm::vec4(p, 1.0f)));
            out.triangles = tri.size() / 3;
            PhysicsWorld::static_sort_triangles(tri.data(), tri.size(), out.cells);
            return out;
        });
        if (other_chart) {
            const auto on_road = [](glm::vec3 p) { float d = 0.0f, y = 0.0f; return sector_road_floor().near_edge(p.x, p.z, d, y); };      // (within 8 m of one)
            if (first || on_road(eng.player_.position) || (eng.jeep_ && on_road(glm::vec3(eng.jeep_->st.body[3])))) put();
            else eng.physics_->static_set_triangles(PhysicsWorld::kStaticPaving, PhysicsWorld::StaticTriangles{});
        }
    }
    eng.physics_->static_stream(&pl, 1);
    // VIBE_LOG_PHYS: the simulated car twice a second - where, its wheels' contact, its origin (the ground line under
    // mid-wheelbase) over car_ground (what it should stand on: the land, a pad, a deck).
    static const bool lg = std::getenv("VIBE_LOG_PHYS") != nullptr;
    if (lg && eng.physics_->vehicle_exists() && eng.frame_number_ % 30 == 0) {
        PhysicsWorld::VehicleState st;
        if (eng.physics_->vehicle_state(st)) {
            const glm::vec3 p(st.body[3]);
            log::infof("[phys] car at (%.1f, %.1f, %.1f) %.1f m/s, wheels on the ground %d%d%d%d, %.2f m over car_ground",
                       p.x, p.y, p.z, double(glm::length(st.velocity)), int(st.wheel_contact[0]), int(st.wheel_contact[1]), int(st.wheel_contact[2]),
                       int(st.wheel_contact[3]), double(p.y - eng.sys<CarGroundSys>().car_ground(p.x, p.z)));
        }
    }
}

// THE CASTLE'S SURROUNDINGS' BEHAVIOUR, FROM THEIR PACKAGES (2026-12-13, batch 4; the models are streamed by the loader):
//   castle_grounds/grounds.col  `lamp_post` / `grave` lines - the timber lamp posts and the gravestones, built here into the
//                               level as the code made them at every start, in its order: each a Level::Loose that a
//                               crater collapses (craters.cpp), each lantern a road lantern (lamp_lights_); on the
//                               ground as it is (a post with `snap 1`, every stone);
//                               `stone_bridge <a> <b> <width>` - the deck's ends: the walker's floor
//                               (game::stone_bridge_deck_height), the physics' deck (init_world), its piers in the river
//                               (water_fx.cpp), the sound, the grass and woods kept off it
//   castle_outpost_<n>          its place's `at`: the woods keep 10 m off a tower (veg_zones.cpp)
void SitesSys::castle_grounds_marks(const Heightmap& hm) {
    eng.bridge_placed_ = false;
    eng.bridge_col_begin_ = eng.bridge_col_end_ = 0;      // (its colliders are the package's: not in world_.aabbs)
    const places::Place* pl = places::home().find("castle_grounds");
    const res::Blob side = res::read("pkg:castle_grounds/grounds.col");
    if (!pl || !pl->has_at || !side.ok) {
        log::warnf("[castle] the place package castle_grounds (assets/places/castle_grounds: grounds.col, its place's `at`) is not there - no lanterns, stone bridge or graveyard round the castle (vibe_placeauthor castle_grounds)");
    } else {
        const glm::vec3 o = pl->at;
        size_t lamps = 0, graves = 0;
        auto ground = [&](float x, float z) { return hm.sample_world(x, z); };
        std::vector<game::GravePlace> stones;      // (a run of `grave` lines: one mesh, as the code made them)
        auto put_graves = [&] { if (!stones.empty()) { graves += size_t(game::append_graves(eng.world_, stones, ground)); stones.clear(); } };
        auto lamp_post = [&](const std::string& ln, const glm::vec3& o) {
            glm::vec3 p(0.0f), q(0.0f);
            unsigned seed = 0; int snap = 0;
            if (std::sscanf(ln.c_str(), "lamp_post %f %f %f %f %f %u %d", &p.x, &p.y, &p.z, &q.x, &q.z, &seed, &snap) != 7) return false;
            // a timber lamp post (game/level.cpp): a Level::Loose a crater collapses, its lantern a road lantern
            glm::vec3 base = o + p;
            if (snap) base.y = hm.sample_world(base.x, base.z);      // (on the ground as it is here)
            // (built by itself, handed to the roadside's breakable things: a car fells it, 2026-12-26)
            static const bool fixed = std::getenv("VIBE_NO_BREAK") != nullptr;
            game::Level one;
            const glm::vec3 light = game::append_lamp_post(fixed ? eng.world_ : one, base, glm::vec3(q.x, 0.0f, q.z), seed);
            eng.lamp_lights_.push_back(light);
            if (!fixed) {
                const int col = one.aabbs.empty() ? -1 : int(eng.world_.aabbs.size());
                if (col >= 0) eng.world_.aabbs.push_back(one.aabbs.front());
                roadside::level_lamp(std::move(one.meshes), base, light, col);
            }
            ++lamps;
            return true;
        };
        const std::string_view t = side.text();
        for (size_t a = 0; a < t.size();) {
            size_t e = t.find('\n', a);
            if (e == std::string_view::npos) e = t.size();
            const std::string ln(t.substr(a, e - a));
            a = e + 1;
            glm::vec3 p(0.0f), q(0.0f); float w = 0.0f;
            char model[48] = {};
            game::GravePlace g;
            if (std::sscanf(ln.c_str(), "grave %47s %f %f %f %f %f %f %f %f %f", model, &g.x, &g.z, &g.yaw, &g.lean, &g.lean_dir, &g.sink, &g.scale, &g.us, &g.vs) == 10) {
                g.model = model; g.x += o.x; g.z += o.z;
                stones.push_back(g);
                continue;
            }
            put_graves();
            if (lamp_post(ln, o)) continue;
            if (std::sscanf(ln.c_str(), "stone_bridge %f %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z, &w) == 7) {
                eng.bridge_a_ = o + p; eng.bridge_b_ = o + q; eng.bridge_placed_ = true;
                if (std::abs(w - 2.0f * eng.castle_road_.half_width) > 0.01f)
                    log::warnf("[bridge] the package's deck is %.2f m wide, the castle road %.2f m (vibe_placeauthor castle_grounds again)", double(w), double(2.0f * eng.castle_road_.half_width));
                river_piers_stone_bridge(eng.bridge_a_, eng.bridge_b_, [&](float x, float z) { return hm.sample_world(x, z); }, eng.rt_.water_level);     // (its piers in the river: the foam behind them, water_fx.cpp)
            }
        }
        put_graves();
        // (the lantern on the stairs from the car park: the same mark in that package's sidecar)
        if (const places::Place* sp = places::home().find("castle_stairs"); sp && sp->has_at && !stairs_.empty())
            if (const res::Blob more = res::read("pkg:castle_stairs/stairs.col"); more.ok) {
                const std::string_view s = more.text();
                for (size_t i = s.find("\nlamp_post "); i != std::string_view::npos; i = s.find("\nlamp_post ", i + 1)) lamp_post(std::string(s.substr(i + 1, 120)), sp->at);
            }
        log::infof("[castle] castle_grounds: %zu lamp posts, %zu gravestones; stone bridge %s (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f)", lamps, graves, eng.bridge_placed_ ? "at" : "NOT there",
                   double(eng.bridge_a_.x), double(eng.bridge_a_.y), double(eng.bridge_a_.z), double(eng.bridge_b_.x), double(eng.bridge_b_.y), double(eng.bridge_b_.z));
    }
    eng.outposts_.clear();
    for (const places::Place& p : places::home().all())
        if (p.id.rfind("castle_outpost_", 0) == 0 && p.has_at) eng.outposts_.push_back(p.at);
    log::infof("[outpost] %zu towers (the packages castle_outpost_*)", eng.outposts_.size());
}

} // namespace vibe



