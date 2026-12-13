#pragma once
// Pebbles off the wheels (vk_engine/vehicles/pebbles.cpp; the maths: engine/pebbles.h): their state. Private to that
// file - the engine knows only pebbles_wheel / pebbles_draw / destroy_pebbles. The instance's layout must match
// shaders/pebbles.vert.
#include "engine/vk_engine.h"
#include "engine/mesh.h"
#include "engine/pebbles.h"

#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <vector>

namespace vibe::pebbles {

constexpr int kMaxStones   = 4096;      // = budget(3)
constexpr int kEmitters    = 48;        // wheels that throw at once (12 cars)
constexpr int kLevels      = 2;         // mesh levels: the carpet's 1 (192 triangles) close by, 2 (48) beyond
constexpr float kLevelNear = 6.0f;      // (m)

enum State : uint8_t { kFly = 0, kRoll = 1, kRest = 2, kArch = 3 };

struct Stone {
    glm::vec3 p{0.0f};          // world; kArch: the wheel's frame (engine/pebbles.h Arch)
    float     size = 0.01f;
    glm::vec3 v{0.0f};
    float     age = 0.0f;
    glm::quat q{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 w{0.0f};          // its spin (rad/s, world axes)
    float     rest_t = 0.0f;    // kRest: how long it has lain; kArch: how long it has been in there
    glm::vec3 prev{0.0f};       // where it was drawn last frame (world)
    float     rest_life = 4.0f;
    glm::vec4 plane{0.0f, 1.0f, 0.0f, 0.0f};      // the ground under it: n, d (dot(n, p) + d = 0)
    glm::vec3 col{0.5f};
    float     seed = 0.0f;
    uint8_t   state = kFly, shape = 0, bounces = 0, flags = 0;      // flags: 1 a clod, 2 its ground is the real one (asked), 4 drawn before
    uint16_t  emitter = 0;
    uint16_t  pad = 0;
};

// A wheel that throws: its frame as of the last frame it was told (arch stones ride in it).
struct Emitter {
    const void* car = nullptr;
    int       wheel = 0;
    uint64_t  seen = 0;         // the frame it was last told
    Wheel     w;
    glm::vec3 prev_vel{0.0f};
    glm::vec3 acc{0.0f};        // the car's own acceleration there (world, eased)
    float     emit_acc = 0.0f;  // stones owed
    float     grit_acc = 0.0f;
    Ground    ground;
    glm::vec3 dust_col{0.5f};
    float     ground_y = 0.0f;
    float     share = 1.0f;
};

struct Inst {                   // 64 B, shaders/pebbles.vert
    glm::vec4 pos_size;         // xyz from the origin (the draw's push constant), w the width (m)
    glm::vec4 quat;
    glm::vec4 prev;             // xyz last frame's place from the same origin; w its real width (m; negative: in an arch)
    glm::vec4 col_seed;
};

struct Box { glm::mat4 inv{1.0f}; glm::mat4 m{1.0f}; glm::vec3 mid{0.0f}, half{0.0f}, vel{0.0f}, centre{0.0f}; float reach2 = 0.0f; const void* car = nullptr; };

struct PebbleState {
    bool inited = false, ok = false;
    std::vector<Stone> stones;      // the live ones, packed
    Emitter emit[kEmitters];
    uint32_t rng = 0x9E3779B9u;
    // drawing
    Mesh mesh;                      // every shape's every level in one buffer
    struct Part { uint32_t first_index = 0, index_count = 0; int32_t vertex_offset = 0; float half_h = 0.2f; } part[kLevels][kShapes];
    VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE, frag_fx = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;           // into the G-buffer
    VkPipeline pipeline_fx = VK_NULL_HANDLE;        // the stones in the air once more, over the dust (the FX pass)
    struct Buf { VkBuffer buf = VK_NULL_HANDLE; VmaAllocation alloc = nullptr; void* ptr = nullptr; } inst[kFrameOverlap];
    uint32_t n_part[2][kLevels][kShapes] = {}, first_part[2][kLevels][kShapes] = {};      // [0 on the ground or in an arch, 1 in the air]
    uint32_t n_inst = 0, n_air = 0;
    uint32_t n_moving = 0;          // stones not at rest (the budget is theirs)
    uint32_t recycle = 0;           // where the last stone at rest was replaced
    glm::vec3 origin{0.0f};
    uint64_t sim_frame = ~0ull;
    float last_time = -1.0f;
    std::vector<Box> boxes;
    // sound
    int clips = 0;                  // 0 not tried, 1 there, -1 none
    uint32_t spray = 0;             // the spray loop's source (world_sound)
    float spray_level = 0.0f;
    glm::vec3 spray_pos{0.0f}, spray_vel{0.0f};
    float ping_wait = 0.0f;
    float spray_idle = 0.0f, spray_heard = 0.0f, spray_given = 0.0f, s_spray_heard = 0.0f, s_ping_vol = 0.0f;
    uint32_t spray_starts = 0, spray_stops = 0, s_air = 0;
    // this frame / this second (VIBE_LOG_PEBBLES)
    uint32_t f_emit = 0, f_arch_hits = 0, f_ground_hits = 0, f_asked = 0;
    float f_hit_speed = 0.0f; glm::vec3 f_hit_pos{0.0f};
    uint32_t s_emit = 0, s_arch_hits = 0, s_ground_hits = 0, s_frames = 0, s_asked = 0, s_peak = 0, s_drawn = 0, s_pings = 0;
    double s_cpu_ms = 0.0, s_cpu_max = 0.0;
    float log_t = 0.0f;
};

}  // namespace vibe::pebbles
