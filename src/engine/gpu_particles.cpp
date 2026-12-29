// GPU particles, the CPU's side (engine/gpu_particles.h): the frame's queue of bursts, the packing into
// the GPU's requests, and the fires that burn on.
#include "engine/gpu_particles.h"
#include "engine/fire_light.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace vibe::gpup {

namespace {
std::vector<Burst> g_queue;
Stats g_stats;
bool g_ready = false;

struct Fire {
    glm::vec3 pos;
    float size, t, life, floor_y, origin_y;
    float cooled = 0.f; // seconds of fuel removed by water, separate from elapsed plume time
    FireAnchor anchor;
    float acc_flame = 0.f, acc_smoke = 0.f, acc_spark = 0.f;
    float outside = 0.f;
    bool in_volume = false, was_fluid = false;
    uint64_t id = 0;
};
std::vector<Fire> g_fires;

bool env_off() {
    static const bool off = [] { const char* v = std::getenv("VIBE_NO_GPU_PARTICLES"); return v && *v && *v != '0'; }();
    return off;
}
uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
float h01(uint32_t& s) { s = hash32(s + 0x9E3779B9u); return float(s >> 8) * (1.0f / 16777216.0f); }
}  // namespace

bool on() { return g_ready && !env_off(); }
void set_ready(bool ready) { g_ready = ready; }

void emit(const Burst& b) {
    if (!on() || b.count == 0) return;
    if (g_queue.size() > 4096) { g_stats.dropped += b.count; return; }   // (nothing drains the queue: the renderer is not running)
    g_queue.push_back(b);
    ++g_stats.bursts;
    g_stats.particles += b.count;
}

uint32_t take_rate(float& acc, float per_s, float dt) {
    acc += std::max(per_s, 0.0f) * std::max(dt, 0.0f);
    const float n = std::floor(acc);
    acc -= n;
    return uint32_t(std::min(n, 100000.0f));
}

uint32_t pack(std::vector<GpuRequest>& out, uint32_t max_particles, uint32_t max_requests, uint32_t frame_seed) {
    out.clear();
    uint32_t total = 0;
    for (const Burst& b : g_queue) {
        if (out.size() >= max_requests || total >= max_particles) { g_stats.dropped += b.count; continue; }
        const uint32_t n = std::min(b.count, max_particles - total);
        if (n < b.count) g_stats.dropped += b.count - n;
        GpuRequest r{};
        r.pos   = glm::vec4(b.pos, 0.0f);
        r.vel   = glm::vec4(b.vel, b.vel_jit);
        r.jit   = glm::vec4(b.pos_jit, b.size);
        r.color = glm::vec4(b.kind == Flame ? b.flame_emitter : b.color, b.opacity);
        r.life  = glm::vec4(b.life, b.life_jit, b.floor_y, b.apart ? 2.0f : (b.hot ? 1.0f : 0.0f) + (b.jet ? 2.0f : 0.0f));
        r.meta  = glm::uvec4(total, n, uint32_t(b.kind), hash32(frame_seed * 7919u + uint32_t(out.size()) * 104729u + 1u));
        r.extra = glm::vec4(b.size_jit, b.cone, b.speed_jit, 0.0f);
        out.push_back(r);
        total += n;
    }
    g_queue.clear();
    return total;
}

void add_fire(glm::vec3 pos, float size, float life_s, float floor_y, FireAnchor anchor) {
    if (!on()) return;
    if (g_fires.size() >= 24) g_fires.erase(g_fires.begin());       // (the oldest goes)
    static uint64_t next_id = 0;
    Fire f{};
    f.id = ++next_id;
    f.pos = pos; f.size = std::max(size, 0.1f); f.t = 0.0f; f.life = life_s; f.floor_y = floor_y;
    f.anchor = anchor;
    f.origin_y = anchor == FireAnchor::Terrain ? pos.y : floor_y;
    if (anchor == FireAnchor::Terrain) f.pos.y = floor_y;
    g_fires.push_back(f);
}

void refresh_ground_fires(const std::function<float(float, float)>& height) {
    for (Fire& f : g_fires) {
        if (f.anchor == FireAnchor::Terrain)
            f.pos.y = f.floor_y = height(f.pos.x, f.pos.z);
    }
}

static float intensity(const Fire& f) {
    return f.life > 0.0f ? 1.0f - glm::smoothstep(0.66f * f.life, f.life, f.t + f.cooled) : 0.0f;
}

void fire_candidates(glm::vec3 eye, float range, uint64_t previous, std::vector<FirePatch>& out) {
    out.clear();
    if (!on()) return;
    for (const Fire& f : g_fires) {
        const float k = intensity(f);
        if (k <= 0.f || glm::distance(eye, f.pos) >= range) continue;
        out.push_back({f.pos, f.size, f.floor_y, k, f.t, f.id});
    }
    auto score = [&](const FirePatch& p) {
        return glm::distance(eye, p.pos) - (p.id == previous ? 3.f : 0.f);
    };
    std::sort(out.begin(), out.end(), [&](const FirePatch& a, const FirePatch& b) { return score(a) < score(b); });
}

void cool_fire(uint64_t id, float litres) {
    if (litres <= 0) return;
    for (Fire& f : g_fires) if (f.id == id) {
        f.cooled = std::min(f.life, f.cooled + litres * f.life / std::max(64.f, 95.f * f.size));
        return;
    }
}

bool claim_fire(const FirePatch& patch) {
    for (Fire& f : g_fires) if (f.id == patch.id) {
        if (f.in_volume) return false;
        f.in_volume = true;
        return true;
    }
    return false;
}

// The blast tail runs before the next particle update. Only omit its
// billboards when this very crater has a simulated plume to carry it.
bool fluid_fire_at(glm::vec3 origin) {
    for (const Fire& f : g_fires) {
        if ((f.in_volume || f.was_fluid) && glm::length(glm::vec2(f.pos.x-origin.x,f.pos.z-origin.z)) < .5f &&
            std::abs(f.origin_y-origin.y) < 3.f) return true;
    }
    return false;
}

void tick_fires(float dt) {
    if (dt <= 0.0f) return;
    for (Fire& f : g_fires) {
        f.t += dt;
        const bool particles = !f.in_volume;
        // A fire can be born after this frame's source selection. A
        // single stray smoke sprite would then drift above it for 9 s.
        // Also tolerate a brief handover between moving cascades.
        f.outside = f.in_volume ? 0.f : f.outside+dt;
        f.was_fluid = f.in_volume;
        f.in_volume = false;
        const float k = intensity(f);   // (dying down over the last third)
        const float s = f.size;
        // flames: tongues rising off the burning patch
        if (uint32_t n = take_rate(f.acc_flame, 45.0f * s * k * fire_light::fuel(f.t, uint32_t(f.id)), particles ? dt : 0.0f)) {
            Burst b; b.kind = Flame; b.count = n;
            b.pos = f.pos + glm::vec3(0.0f, 0.15f * s, 0.0f); b.pos_jit = glm::vec3(0.9f, 0.2f, 0.9f) * s;
            b.vel = glm::vec3(0.0f, 1.2f, 0.0f) * std::sqrt(s); b.vel_jit = 0.5f;
            b.size = 0.45f * std::sqrt(s); b.size_jit = 0.4f;
            b.life = 0.75f; b.life_jit = 0.35f;
            b.color = glm::vec3(1.0f, 0.55f, 0.2f); b.opacity = 0.8f * (0.3f + 0.7f * k);
            b.floor_y = f.floor_y;
            emit(b);
        }
        // the column of hot smoke: dark, thick, rising and drifting off with the wind
        if (uint32_t n = take_rate(f.acc_smoke, 14.0f * s * (0.35f + 0.65f * k), f.outside > .15f ? dt : 0.f)) {
            Burst b; b.kind = Smoke; b.count = n; b.hot = true;
            b.pos = f.pos + glm::vec3(0.0f, 0.9f * s, 0.0f); b.pos_jit = glm::vec3(0.7f, 0.3f, 0.7f) * s;
            b.vel = glm::vec3(0.0f, 2.2f, 0.0f) * std::sqrt(s); b.vel_jit = 0.6f;
            b.size = 0.8f * std::sqrt(s); b.size_jit = 0.35f;
            b.life = 9.0f; b.life_jit = 0.3f;
            b.color = glm::mix(glm::vec3(0.30f, 0.29f, 0.28f), glm::vec3(0.06f, 0.055f, 0.05f), k);
            b.opacity = 0.55f + 0.3f * k;
            b.floor_y = f.floor_y;
            emit(b);
        }
        // now and then a spark thrown up out of it
        if (uint32_t n = take_rate(f.acc_spark, 4.0f * s * k, dt)) {
            Burst b; b.kind = Spark; b.count = n; b.hot = true;
            b.pos = f.pos + glm::vec3(0.0f, 0.5f * s, 0.0f); b.pos_jit = glm::vec3(0.6f, 0.3f, 0.6f) * s;
            b.vel = glm::vec3(0.0f, 4.0f, 0.0f); b.vel_jit = 2.0f;
            b.size = 0.012f; b.life = 1.6f; b.life_jit = 0.4f;
            b.color = glm::vec3(1.0f, 0.5f, 0.15f); b.opacity = 0.5f;
            b.floor_y = f.floor_y;
            emit(b);
        }
    }
    g_fires.erase(std::remove_if(g_fires.begin(), g_fires.end(), [](const Fire& f) { return f.t + f.cooled >= f.life; }), g_fires.end());
}

namespace { std::vector<glm::vec4> g_vortons, g_lamps; }
void set_vortons(const std::vector<glm::vec4>& pairs) { g_vortons = pairs; if (g_vortons.size() > 2 * kMaxVortons) g_vortons.resize(2 * kMaxVortons); }
void set_smoke_lamps(const std::vector<glm::vec4>& pairs) { g_lamps = pairs; if (g_lamps.size() > 2 * kMaxSmokeLamps) g_lamps.resize(2 * kMaxSmokeLamps); }
const std::vector<glm::vec4>& vortons() { return g_vortons; }
const std::vector<glm::vec4>& smoke_lamps() { return g_lamps; }

namespace { int g_smoke_q = 2; }
void set_smoke_quality(int q) { g_smoke_q = std::clamp(q, 0, 2); }
int smoke_quality() {
    static const int env = [] { const char* v = std::getenv("VIBE_SMOKE_QUALITY"); return v && *v ? std::clamp(std::atoi(v), 0, 2) : -1; }();
    return env >= 0 ? env : g_smoke_q;
}

size_t fire_count() { return g_fires.size(); }
const Stats& stats() { return g_stats; }
void clear_queue() { g_queue.clear(); }
size_t queued() { return g_queue.size(); }

}  // namespace vibe::gpup
