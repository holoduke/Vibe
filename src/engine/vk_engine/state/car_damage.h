#pragma once
// Car damage, the engine's side (vk_engine/car_damage.cpp; the maths: engine/car_damage.h). What is
// kept per kind of car (its body's vertices, the cage they are bound to) and per damaged car (its
// damage, its own bent copies of the meshes, its fallen pieces). A car never struck has nothing
// here and costs nothing. vk_engine.h holds a pointer (private_state.cpp makes and frees it).
#include "engine/packed_mesh.h"
#include "engine/crash_bank.h"
#include "engine/vk_engine.h"
#include "engine/car_damage.h"
#include "engine/car_impact.h"
#include "engine/car_paint.h"
#include "engine/car_panel_hit.h"
#include "engine/physics_world.h"      // (PhysicsWorld::VehicleContact)
#include "engine/car_flap.h"
#include "engine/car_panel_motion.h"
#include "engine/net/car_release.h"
#include "engine/car_engine.h"
#include "engine/mesh.h"

#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace vibe {

struct VulkanEngine::CarDamageState {
    // One kind of car (a model folder): filled by jeep_load, bound to its cage at the first blow.
    struct Model {
        car_damage::Shape  shape;
        car_damage::Pieces pieces;
        float toughness = 1.0f;
        float deck_y = 0.f; // underside of the model between the axles
        // every drawn part of the body that bends (the body's, the doors', the pieces'): where it is
        // in a car's run of jeep_draw_ (from draw_first), which piece, its vertices as built
        struct Part {
            int corner=-1;
            bool power_unit=false,rear=false;
            glm::vec3 pivot{0},extent{0};
            float radius=1;
            std::vector<uint8_t> skins; // panel_mesh.h, welded outer skins by vertex
            size_t offset = 0; int piece = 0; bool inner = false; bool paint=false; std::vector<int8_t> lip; std::vector<Vertex> verts; std::vector<uint32_t> idx;
            bool sheet=false; std::shared_ptr<PackedMesh> spare; };      // (inner: a part behind a piece - car_inner_parts.h - bent with the body, not in the cage's outline)
        std::vector<Part> parts;
        // Until a car of this kind is hit nobody reads the parts' vertices: they wait packed (Part::spare), made by a
        // worker once the cars are loaded. The binding worker unpacks them and rewrites its copy; the packed one stays
        // as built. From it come the exterior triangles a bullet is traced against (Part::sheet), at the first shot
        // near a car of the kind.
        std::vector<bullet_mark::Panel> panels;
        bool panels_made = false;
        void pack_spare(std::shared_future<void> shared);           // (on a worker, after `shared`: the copies the kinds' streaming keeps, jeep.cpp; the calls below wait for it)
        void settle() { if (packing.valid()) packing.get(); }
        void unpack_parts();
        const std::vector<bullet_mark::Panel>& sheets();
        car_damage::Cage cage;                                      // as built (made at the first blow: cheap)
        std::vector<car_damage::Frame> rest_f;
        std::vector<std::vector<car_damage::Bind>> bind;            // per part, per vertex (a worker thread)
        // the skin's shading after a bend: every vertex in a group with those at its place facing its way
        // (a smooth surface's corners share one; a hard edge's two sides do not), and the group's normal
        // from the faces round it as built - a bent group's normal turns as its faces do (vertices())
        std::vector<std::vector<int>> group;
        std::vector<glm::vec3> group_n0;
        std::future<std::vector<std::vector<car_damage::Bind>>> binding;
        bool bound = false;
        std::future<void> packing;                                  // (last: its destructor waits for the worker)
    };
    std::unordered_map<std::string, std::shared_ptr<Model>> models;     // by folder

    // One damaged car (by its JeepState).
    struct Car {
        std::shared_ptr<Model> model;
        car_damage::State st;
        uint32_t changes = 0, drawn = 0;          // counts up with every change here; what the meshes show
        float    since_upload = 10.0f;
        // its own bent copies of model->parts, two sets (one drawn while the other is written: no
        // wait for the frames in flight); cur: the set jeep_draw_ shows, -1 the kind's shared meshes
        // The player retains two older mesh revisions for crash review.
        // Traffic keeps alternating between its original two buffers.
        std::vector<CastleMeshGpu> own[4];
        uint32_t revision[4]{};
        uint32_t replay_from=0;
        int replay_slot=-2;
        int revision_at(uint32_t wanted) const {
            int best=-1;
            for (int i=0;i<4;++i)
                if (i!=pending_set && revision[i] && revision[i]<=wanted &&
                    (best<0 || revision[i]>revision[best])) best=i;
            return best;
        }
        void replay_geometry(std::vector<CastleMeshGpu>& draw,size_t first,int slot);
        int       cur = -1;
        uint64_t  swap_frame = 0;
        // a write under way: the vertices being bent (a worker), then the GPU's copy and build (a fence)
        std::future<std::vector<std::vector<Vertex>>> bending;
        uint32_t  bending_changes = 0, pending_changes = 0;
        int       pending_set = -1;
        VkCommandBuffer cb = VK_NULL_HANDLE;
        VkFence   fence = VK_NULL_HANDLE;
        std::vector<std::pair<VkBuffer, VmaAllocation>> temp;      // staging and scratch, freed when the fence is done
        double    bend_ms = 0.0;
        std::vector<CastleMeshGpu> orig;          // what jeep_draw_ had there (the kind's shared meshes)
        // fallen pieces: the body that tumbles (0: none - lying still, or not made here), where the
        // piece's middle is in the car's frame, its place in the world, how long it has lain
        uint32_t  debris[car_damage::kPieces] = {};
        glm::mat4 debris_xf[car_damage::kPieces]{};
        float     debris_t[car_damage::kPieces] = {};
        uint16_t  lost_seen = 0;                  // pieces whose falling off was handled here
        uint8_t   windows_seen = 0;               // windows whose breaking was shown here (the glass's pieces)
        uint32_t  wdebris[4] = {};                // wheels that came off: the body that rolls (0: none), its place, how long
        glm::mat4 wdebris_xf[4]{};
        float     wdebris_t[4] = {};
        bool      wheel_told[4] = {};             // the simulated car was told the wheel is gone
        double    win_shot_at[6] = {};            // (a bolt is tested step after step: the same one again within a moment is not another)
        float     scrape_t = 0.0f;                // contacts that go on are taken at most every 0.1 s
        float     net_t = 0.0f;                   // seconds to its next state on the network
        uint16_t sent_lost=0;
        uint8_t sent_windows=0;
        float burst_left=0;
        uint32_t  net_sent = 0xFFFFFFFFu;
        uint32_t  physics_synced = 0;             // the changes the simulated cage-driven car has been told of (its beams' rest)
        bool      placed_dirty = true;            // its pieces must be placed again (a parked car)
        bool      morph_pending = false;          // its cage was dented by a blow: the simulated cage is to take that shape
        std::vector<glm::vec3> draw_pos, upload_pos; // cage snapshots for visible and in-flight meshes
        float     engine = 1.0f;                  // the engine's health 0..1 (car_engine_health: from the cage's crush; cached for engine_gen)
        float     exhaust_leak = 0;
        car_engine::RunningGear running_gear;
        float drip_in=0;
        uint32_t lens_gen=~0u;
        uint32_t  engine_gen = 0xFFFFFFFFu;
        float     smoke_acc = 0.0f;               // the bonnet's smoke still owed (puffs)
        // LASER SHOTS (car_shot.cpp): the blast shown, the flames and sparks owed, the wreck's paint (kept to put back
        // when an NPC car's model is lent to another), the pieces thrown by the blast
        bool      exploded_seen = false;
        float     fire_acc = 0.0f, spark_acc = 0.0f, since_blast = 0.0f;
        car_paint::Scorch scorch;
        bool cabin_hit = false;   // occupants handled once per spreading fire
        uint16_t  blasted = 0;
        // CRASH SPECTACLE (car_crashfx.cpp, 2026-12-05): a torn-off wheel's start as its owner told it (else worked out
        // here), its body's half width (the body's frame is at its inner face); the fire's emitters and light, the
        // scrape's; what has been told to the other machines (Event::CarFx)
        net::ReleasePose debris_pose[16]{};
        struct PanelRelease { glm::vec3 velocity{0}, spin{0}; bool received=false; };
        PanelRelease release[car_damage::kPieces]{};
        glm::vec3 wthrow_v[4]{}, wthrow_w[4]{};
        bool      wthrow_set[4] = {};
        float     wbody_hh[4] = {};
        float     last_closing = 0.0f;            // the hardest blow of the last moment (how hard a wheel is thrown)
        float     ff_flame = 0.0f, ff_ember = 0.0f, ff_scrape = 0.0f, ff_dust = 0.0f;
        uint64_t  flame_vol_frame = 0;            // the frame its flames last went into the smoke volume (car_smoke.cpp, 2026-12-07): car_crashfx.cpp then emits no flame sprites
        float     fire_light = 0.0f, scrape_light = 0.0f;
        glm::vec3 fire_at{0.0f}, scrape_at{0.0f};
        glm::vec3 fire_trail{0.f};          // world-space offset of the luminous gas behind the car
        bool      fire_decided = false;           // a dead engine's chance was taken (once)
        float     fire_check_t = 0.0f;
        uint16_t  fx_wheels_sent = 0;
        uint8_t   fx_crack_sent[6] = {};
        uint8_t   fx_windows_sent = 0, fx_fire_sent = 0;
        // LOOSE PIECES SWING (2026-12-12, round 2; engine/car_flap.h): each piece's swing on its hinge, driven by the car's own
        // acceleration (from where it was drawn, frame to frame, smoothed); only drawn, never sent
        car_flap::Swing flap[car_damage::kPieces];
        car_damage::PanelAttachment mounted[car_damage::kPieces];
        glm::vec3 flap_p{0.0f}, flap_v{0.0f}, flap_acc{0.0f};
        bool      flap_have = false;
    };
    std::unordered_map<const void*, std::unique_ptr<Car>> cars;
    // Shared by the lights, flame jets and fluid vents. Each vehicle has
    // its own seed. Cooling and incoming damage may jump the burn stage.
    double fire_seconds = 0.0;
    uint32_t join_serial = 0;
    float join_resend = 0;
    const void* self_bending = nullptr;        // the car whose cage the physics simulates (it bends by itself: hit() does not push its cage)
    Car* car(const VulkanEngine::JeepState& J, bool make);          // its damage (made, with its kind's cage, when `make`)
    const car_damage::Cage* cage_of(const std::string& dir);      // a kind's cage as built (made now if it is not yet: cheap)
    // one contact on car J: `p` world, `n_out` the way out of J toward what it touched; true: it changed
    bool hit(const VulkanEngine::JeepState& J, glm::vec3 p, glm::vec3 n_out, float closing, float slide, const char* what, float half_width = 0);
    // THE SOUND of the blows (2026-11-30): what hit() was given this frame; sound() plays the hardest
    // of them (a knock, a crash by how fast they met) and a scrape while one lasts, at the place struck.
    struct Bang { glm::vec3 p; float closing, slide; };
    std::vector<Bang> bangs;
    struct FxHit { glm::vec3 p, n_out; float closing; };      // (hit(): the hard blows of this frame - their spark showers: car_crashfx.cpp)
    std::vector<FxHit> fx_hits;
    float bang_wait = 0.0f, crash_wait = 0.0f, scrape_wait = 0.0f;
    int   sounds = 0;                             // 0 not asked for yet, 1 there, -1 none
    uint32_t sound_rng = 0x3C6EF372u;
    // (the simulated car's own blows: its velocity a frame ago and whose it was; no second deal within struck_t seconds of a blow dealt - car_damage_tick, cars_collide)
    glm::vec3 blow_v{0.0f}; const void* blow_car = nullptr; float struck_t = 0.0f;
    car_impact::History impacts;
    int blow_skip = 0;      // (tests that throw the car: for so many ticks its change of speed is no blow - no dent, no shake)
    float air_t = 0.0f; glm::vec3 air_v{0.0f};         // the simulated car: seconds with no wheel down, its velocity then (a hard landing: car_damage_tick)
    crash_bank::Bank crash_pick;                          // (which crash sound comes next)
    float crash_v = 0.0f;                              // ... how fast they met (m/s; npc/crash_sites.h)
    uint32_t crash_seq = 0; glm::vec3 crash_p{0.0f};   // a crash was heard (sound()): counts up, and where - THE CROWD takes it as a threat (npc_world.cpp)
    void sound(class WorldSound& world, class AudioEngine& audio, float dt);
    static std::vector<std::vector<Vertex>> vertices(const Model& M, const car_damage::State& st);     // the bending meshes as a damage says (a worker thread)
    // each shading group's normal from the faces round it (area-weighted), for the parts' positions `pos`
    static void group_normals(const Model& M, const std::vector<std::vector<glm::vec3>>& pos, std::vector<glm::vec3>& out, size_t n);
    VkCommandPool pool = VK_NULL_HANDLE;           // (the writes' command buffers)
    std::vector<uint8_t> flag;                    // per jeep_draw_ entry: 1 = a damaged car's (tex_params.w -2: its scratches)
    std::vector<PhysicsWorld::VehicleContact> contacts;
    struct Spill { glm::vec3 point; float radius,life; bool oil; };
    std::vector<Spill> spills;
    uint64_t uploads = 0;                         // (the ray-tracing structure's signature)
    // cost (VIBE_LOG_CAR_DAMAGE)
    double ms_tick = 0.0, ms_upload = 0.0, ms_bind = 0.0;
    int    n_hits = 0, n_upload = 0;
};

}  // namespace vibe
