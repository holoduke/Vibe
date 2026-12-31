// SHARKS IN THE SEA (2026-12-03, the owner: "make sharks in the sea with realistic animations. high
// quality model in blender").
//
//   THE ANIMAL   npc/shark.h: where each one is, what it wants, how its body moves - plain numbers
//                and step(dt), nothing of the engine in it (tests/test_shark.cpp, [shark]).
//   THE MODEL    tools/shark/make_shark.py -> assets/shark/shark_lod0..2.qsk: one skinned mesh at
//                three levels - a spine of 13 bones, a jaw, the upper jaw's teeth, two pectoral fins.
//   THE POSE     here, from the animal's numbers - no animation system, no clips: the spine's joints
//                are laid along the travelling wave (shark::pose_spine: the body keeps its length),
//                the jaw swings by `jaw`, the upper teeth come down with it, the snout lifts for the
//                bite, the pectoral fins trim (up for a climb, against each other in a turn). The
//                matrices go into the people's bone palette (body_push_rows) and the GPU skins the
//                mesh with the people's vertex shader (cube_skin.vert) - so each vertex also has its
//                place in LAST frame's pose, and the picture's motion is the body's own (no smear).
//   DRAWN        with the skinned pipeline after the people (draw_sharks), and before that into the
//                depth pre-pass (draw_sharks_depth): the water shows what is in it by a cut-out that
//                looks for it there, as for the fish and the weed. The skin is a material of its own
//                (shaders/shark_skin.glsl, normal index -17). Under the water cube.frag tints it by
//                depth like every mesh.
//   THE PLAYER   in the water within a great white's senses: it comes, circles, attacks - a bite
//                takes health like any other hurt (and sends the player back where the session
//                began with none left). Bolts hit them (shark_bolt_hits, beside npc_bolt_hits): blood,
//                they bolt; out of health they roll belly-up and sink. A bolt in flight near one, or
//                a blast (spawn_explosion -> sharks_noise), frightens them off.
//   WHERE        the home world's open sea, streamed round the camera (shark::stream: five within
//                ~290 m, made 110 - 190 m off, freed beyond). Nothing at start-up: the model comes when the sea is near, the
//                megalodon's when one comes, and both go again; inland the whole system sleeps (sharks_tick).
//
//   THE GIANT    the megalodon (kind 2): its own model (assets/shark/mega_lod*.qsk, tools/shark/make_megalodon.py) and skin
//                (shark_skin.glsl mega_skin); how it comes and what it does: npc/shark.h; its wake, breach and sound:
//                people/megalodon_fx.cpp. VIBE_TEST_MEGALODON=<n>: it comes at once - over water of 32 m and more -
//                0 the whole visit, 1 it circles already, 2 it is about to sink under the camera, 3 it strikes;
//                "3,640,26,5,0.1": from that frame, that far off, so deep under the eye, at that bearing. VIBE_TEST_SHARK_EATS=1: from
//                its bite on the film camera (film_view.cpp) is in its mouth, looking out between the closing jaws.
//
// VIBE_NO_SHARKS=1: none. VIBE_LOG_SHARKS=1: every two seconds each one's kind, mood, place, depth,
// speed and the step's cost. VIBE_TEST_SHARK="dist[,turn,phase,jaw,kind,up]": one HELD in front of the
// camera - dist metres ahead, heading turned by `turn` rad from the view (1.571: broadside, swimming to
// the right), the tail beat's phase held at `phase` rad (negative: it beats on the spot), jaw 0..1,
// kind 0 great white / 1 reef shark / 2 megalodon, `up` metres above the eye (-100: at the surface, its fin out). VIBE_TEST_SHARK_PREY=1: the camera is
// somebody in the water (also while flying). VIBE_TEST_SHARK_NEAR=<m>: they are made m .. 2 m metres
// off instead of 110 .. 190. VIBE_TEST_SHARK_MOOD=surface: all of them swim with the fin out.
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/multiplayer.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/net/net.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/audio.h"
#include "engine/globe.h"
#include "engine/log.h"
#include "engine/mesh.h"
#include "engine/seg_pack.h"
#include "engine/vk_pipelines.h"
#include "npc/shark.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <string>
#include <vector>

namespace vibe {

namespace {
namespace sk = npc::shark;

constexpr int kLods = 3;
struct Level { Mesh rest{}, skin{}; uint32_t index_count = 0; };
struct Bone { int parent = -1; glm::vec3 head{0.0f}, tail{0.0f}; };
struct Shown {                    // one shark as drawn this frame
    uint32_t id = 0;
    glm::mat4 model{1.0f}, prev_model{1.0f};
    int palette = -1, palette_prev = -1;
    int lod = 0;
    int kind = 0;
    glm::vec3 tint{1.0f};
    uint64_t frame = 0;
    float wake_t = 0.0f;
};
// A model: the great white's (the reef shark is it too, slimmer) or the megalodon's, which has more bones.
// It is on the card only while it is wanted (want_model): read and unpacked by a worker, a level a frame handed over, given back
// after kKeepModel seconds without a use - the shark's while the sea is near, the megalodon's while one is there.
struct Unpacked { std::vector<Vertex> rest, skin; std::vector<uint32_t> idx; };
struct Parsed { bool ok = false; Unpacked lod[kLods]; std::vector<Bone> bones; std::vector<std::string> names; };
constexpr float kKeepModel = 20.0f;
struct Model {
    const char* stem; const char* tool;
    bool ok = false, bad = false;
    float idle = 0.0f;
    std::future<Parsed> reading;
    Parsed parsed; int next = -1;      // (the level to hand over next; -1: none waits)
    Level lod[kLods];
    std::vector<Bone> bones;
    int n_spine = 0, jaw = -1, ujaw = -1, pec_l = -1, pec_r = -1;
    int pec2_l = -1, pec2_r = -1, eye_l = -1, eye_r = -1, gill_l = -1, gill_r = -1, dors = -1, caud_u = -1, caud_l = -1;
};
struct Sharks {
    Model white{ "shark", "make_shark.py" }, mega{ "mega", "make_megalodon.py" };
    std::vector<std::pair<Mesh, uint64_t>> gone;      // given back, freed once no frame in flight draws them
    bool  asleep = false;           // on land: no shark, no sea near anybody
    float nap = 0.0f, fx_t = 0.0f;
    const Model& of(int kind) const { return kind == sk::kGiant ? mega : white; }
    sk::World& world = srv_world().sharks;      // (the server module's world: the host's sharks are everybody's - a client is told them, src/server)
    std::vector<Shown> shown;       // kept from frame to frame (the pose of the frame before)
    std::vector<const Shown*> draw; // this frame's
    VkPipeline depth_pipeline = VK_NULL_HANDLE;
    bool depth_failed = false;
    bool test_made = false, test_mega = false;
    uint32_t ate = 0;           // the giant that has had its bite (shark_eats: the film's cameraman)
    float test_phase = -1.0f;
    float log_t = 0.0f, ms_acc = 0.0f; int ms_n = 0;
    std::vector<glm::vec4> rows;
};
Sharks& SH() { static Sharks s; return s; }
bool sharks_off() { static const bool off = std::getenv("VIBE_NO_SHARKS") != nullptr; return off; }

const char* mood_name(sk::Mood m) {
    static const char* n[] = { "cruise", "circle", "surface", "stalk", "orbit", "attack", "leave", "flee", "dying", "dead", "held", "breach" };
    return n[int(m)];
}

glm::mat4 model_of(const sk::Shark& s) {
    const float sc = sk::scale_of(s);
    glm::mat4 M = glm::translate(glm::mat4(1.0f), s.pos);
    M = glm::rotate(M, -s.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    M = glm::rotate(M, s.pitch, glm::vec3(1.0f, 0.0f, 0.0f));
    M = glm::rotate(M, s.roll, glm::vec3(0.0f, 0.0f, 1.0f));
    // (the reef shark: the same animal, slimmer)
    return glm::scale(M, s.kind == 1 ? glm::vec3(sc * 0.86f, sc * 0.88f, sc) : glm::vec3(sc));
}

void put_rows(std::vector<glm::vec4>& rows, size_t bone, const glm::mat4& M) {
    rows[bone * 3 + 0] = glm::vec4(M[0][0], M[1][0], M[2][0], M[3][0]);
    rows[bone * 3 + 1] = glm::vec4(M[0][1], M[1][1], M[2][1], M[3][1]);
    rows[bone * 3 + 2] = glm::vec4(M[0][2], M[1][2], M[2][2], M[3][2]);
}

// The pose: every bone's matrix (model space, rest -> posed), three rows a bone.
void pose(const Model& S, const sk::Shark& s, std::vector<glm::vec4>& rows) {
    const bool giant = s.kind == sk::kGiant;
    const size_t nb = S.bones.size();
    rows.assign(nb * 3, glm::vec4(0.0f));
    const int n = S.n_spine;
    float z[32]; glm::vec2 joint[32]; float heading[32];
    for (int k = 0; k < n; ++k) z[k] = S.bones[size_t(k)].head.z + sk::kOriginBack;
    const float z_end = S.bones[size_t(n - 1)].tail.z + sk::kOriginBack;
    const float sc = sk::scale_of(s);
    // (the bend along the path: the turn's curvature, in the model's metres)
    const float curve = s.yaw_rate / std::max(s.speed, 0.6f) * sc;
    sk::pose_spine(z, n, z_end, s.phase, s.beat, curve, joint, heading);
    const glm::mat4 I(1.0f);
    std::vector<glm::mat4> M(nb, I);
    // the snout lifts as the jaws open
    const float lift = (giant ? 0.44f : 0.22f) * s.jaw * s.jaw;
    for (int k = 0; k < n; ++k) {
        const glm::vec3 h = S.bones[size_t(k)].head;
        glm::vec3 pivot_rest = h, pivot(joint[k].x, h.y, joint[k].y - sk::kOriginBack);
        glm::mat4 R = glm::rotate(I, heading[k], glm::vec3(0.0f, 1.0f, 0.0f));
        if (k == 0 && n > 1) {
            // the head turns about the joint behind it (its own "head" is the snout's tip)
            pivot_rest = S.bones[1].head;
            pivot = glm::vec3(joint[1].x, pivot_rest.y, joint[1].y - sk::kOriginBack);
            R = glm::rotate(R, lift, glm::vec3(1.0f, 0.0f, 0.0f));
        }
        M[size_t(k)] = glm::translate(I, pivot) * R * glm::translate(I, -pivot_rest);
    }
    auto about = [&](int bone, int parent, glm::vec3 at, float angle, glm::vec3 axis) {
        if (bone < 0) return;
        M[size_t(bone)] = M[size_t(parent)] * glm::translate(I, at) * glm::rotate(I, angle, axis) * glm::translate(I, -at);
    };
    if (S.jaw >= 0) about(S.jaw, 0, S.bones[size_t(S.jaw)].head, (giant ? -0.80f : -0.62f) * s.jaw, glm::vec3(1.0f, 0.0f, 0.0f));
    if (S.ujaw >= 0) M[size_t(S.ujaw)] = M[0] * glm::translate(I, (giant ? glm::vec3(0.0f, -0.066f, -0.050f) : glm::vec3(0.0f, -0.052f, -0.018f)) * glm::smoothstep(0.1f, 0.8f, s.jaw));
    // the pectoral fins: both tilt up for a climb and down for a dive, against each other in a turn,
    // and droop a little in a rush (they are the animal's planes)
    for (int side = 0; side < 2; ++side) {
        const int b = side == 0 ? S.pec_l : S.pec_r;
        if (b < 0) continue;
        const Bone& B = S.bones[size_t(b)];
        const glm::vec3 span = glm::normalize(B.tail - B.head);
        const float sgn = side == 0 ? -1.0f : 1.0f;          // (the left fin's span runs to -x)
        const float trim = glm::clamp(s.pitch * 0.5f, -0.2f, 0.2f) + sgn * glm::clamp(s.yaw_rate * 0.22f, -0.2f, 0.2f);
        // (turning about the span: for the right fin a positive angle lifts the leading edge)
        const float droop = 0.10f * glm::clamp(s.speed / 6.0f, 0.0f, 1.0f) + 0.04f * std::sin(s.phase * 0.5f + float(side));
        const int parent = glm::clamp(B.parent, 0, n - 1);
        M[size_t(b)] = M[size_t(parent)] * glm::translate(I, B.head) * glm::rotate(I, sgn * trim, span) * glm::rotate(I, -sgn * droop, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::translate(I, -B.head);
    }
    if (giant) {
        // WHAT TRAILS: the ends of the fins answer the water late. The tail's tip goes sideways as -cos(k z - phase) of the
        // wave (npc/shark.h wave_side); its lobes' tips hang back against that, the back fin's by what its place moves
        const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
        const float way = -std::cos(5.984f - s.phase) * (0.15f + 0.85f * s.beat), mid = -std::cos(3.0f - s.phase) * (0.10f + 0.5f * s.beat);
        const auto parent = [&](int b) { return glm::clamp(S.bones[size_t(b)].parent, 0, int(nb) - 1); };
        if (S.caud_u >= 0) about(S.caud_u, parent(S.caud_u), S.bones[size_t(S.caud_u)].head, 0.34f * way, Z);
        if (S.caud_l >= 0) about(S.caud_l, parent(S.caud_l), S.bones[size_t(S.caud_l)].head, -0.30f * way, Z);
        if (S.dors >= 0) about(S.dors, parent(S.dors), S.bones[size_t(S.dors)].head, 0.14f * mid + glm::clamp(s.yaw_rate * 0.25f, -0.14f, 0.14f), Z);
        // the pectorals' outer halves bend up under its weight, and flap a little with the body's roll
        const float bend = 0.10f + 0.05f * std::sin(s.phase - 1.1f) * (0.4f + s.beat) + 0.10f * glm::clamp(s.speed / 14.0f, 0.0f, 1.0f);
        if (S.pec2_l >= 0) about(S.pec2_l, parent(S.pec2_l), S.bones[size_t(S.pec2_l)].head, -bend, Z);
        if (S.pec2_r >= 0) about(S.pec2_r, parent(S.pec2_r), S.bones[size_t(S.pec2_r)].head, bend, Z);
        // the eyes roll back a little as the jaws open for a bite (all the way they were two white dots from afar: black is the shark)
        const float white = 0.45f * glm::smoothstep(0.45f, 0.85f, s.jaw);
        if (S.eye_l >= 0) about(S.eye_l, 0, S.bones[size_t(S.eye_l)].head, -white, Z);
        if (S.eye_r >= 0) about(S.eye_r, 0, S.bones[size_t(S.eye_r)].head, white, Z);
        // the gill flaps: it breathes, slowly; wide open in the strike
        const float breath = 0.010f + 0.030f * (0.5f + 0.5f * std::sin(s.phase * 1.0f)) + 0.060f * s.jaw * s.jaw;      // (the flaps go 0.4 of the way: make_megalodon.py gill_bones)
        if (S.gill_l >= 0) M[size_t(S.gill_l)] = M[size_t(parent(S.gill_l))] * glm::translate(I, -X * breath + Y * 0.0f);
        if (S.gill_r >= 0) M[size_t(S.gill_r)] = M[size_t(parent(S.gill_r))] * glm::translate(I, X * breath);
    }
    for (size_t b = 0; b < nb; ++b) put_rows(rows, b, M[b]);
}

bool read_level(const std::string& file, Unpacked& out, std::vector<Bone>* bones, std::vector<std::string>* names) {      // (on a worker)
    std::vector<uint8_t> bytes;
    if (!segpack::read_file_or_packed(file, bytes) || bytes.size() < 16) return false;
    size_t at = 0;
    auto rd = [&](void* to, size_t n) { if (at + n > bytes.size()) return false; std::memcpy(to, bytes.data() + at, n); at += n; return true; };
    char magic[4]{}; uint32_t nb = 0, nv = 0, ni = 0;
    rd(magic, 4); rd(&nb, 4); rd(&nv, 4); rd(&ni, 4);
    if (std::memcmp(magic, "QSK1", 4) != 0 || nb == 0 || nb > 60 || nv == 0 || nv > 500000 || ni < 3 || ni % 3 != 0 || ni > 3000000) return false;
    std::vector<Bone> bl(nb);
    for (uint32_t i = 0; i < nb; ++i) {
        char name[32]{}; int32_t parent = -1;
        if (!rd(name, 32) || !rd(&parent, 4) || !rd(&bl[i].head, 12) || !rd(&bl[i].tail, 12)) return false;
        name[31] = 0;
        bl[i].parent = parent;
        if (names) names->push_back(name);
    }
    struct FileVert { float p[3], n[3], uv[2]; uint8_t b[4], w[4]; };
    static_assert(sizeof(FileVert) == 40, "qsk vertex layout");
    std::vector<FileVert> fv(nv);
    std::vector<uint32_t> idx(ni);
    if (!rd(fv.data(), size_t(nv) * sizeof(FileVert)) || !rd(idx.data(), size_t(ni) * 4)) return false;
    for (uint32_t i : idx) if (i >= nv) return false;
    out.rest.resize(nv); out.skin.resize(nv);
    for (uint32_t i = 0; i < nv; ++i)
        out.rest[i] = { glm::vec3(fv[i].p[0], fv[i].p[1], fv[i].p[2]), glm::vec3(fv[i].n[0], fv[i].n[1], fv[i].n[2]), glm::vec2(fv[i].uv[0], fv[i].uv[1]) };
    for (uint32_t i = 0; i < nv; ++i) {
        float b[4], w[4];
        for (int k = 0; k < 4; ++k) { b[k] = float(std::min<uint8_t>(fv[i].b[k], uint8_t(nb - 1))); w[k] = fv[i].w[k] / 255.0f; }
        out.skin[i] = { glm::vec3(b[0], b[1], b[2]), glm::vec3(b[3], w[0], w[1]), glm::vec2(w[2], w[3]) };
    }
    out.idx = std::move(idx);
    if (bones) *bones = std::move(bl);
    return true;
}

Parsed read_model(std::string stem) {
    Parsed p;
    for (int l = 0; l < kLods; ++l) {
        const bool got = read_level("assets/shark/" + stem + "_lod" + char('0' + l) + ".qsk", p.lod[l], l ? nullptr : &p.bones, l ? nullptr : &p.names);
        if (l == 0) { p.ok = got; if (!got) break; }
        else if (!got) p.lod[l] = Unpacked{};
    }
    return p;
}

// Once a frame while the system is awake.
void want_model(Sharks& S, Model& m, bool want, float dt, uint64_t frame, size_t max_bones, VkDevice dev, VmaAllocator alloc, VkQueue q, uint32_t qf) {
    m.idle = want ? 0.0f : m.idle + dt;
    if (m.reading.valid() && m.reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        m.parsed = m.reading.get();
        m.next = m.parsed.ok ? 0 : -1;
        m.bad = !m.parsed.ok;
        if (m.bad) log::warnf("[sharks] assets/shark/%s_lod0.qsk missing or bad (blender -b --python tools/shark/%s)", m.stem, m.tool);
    }
    if (m.next >= 0) {
        Unpacked& u = m.parsed.lod[m.next];
        Level& L = m.lod[m.next];
        if (!u.idx.empty()) {
            L.rest = create_mesh_from_data(dev, alloc, q, qf, u.rest.data(), uint32_t(u.rest.size()), u.idx.data(), uint32_t(u.idx.size()));
            L.skin = create_mesh_from_data(dev, alloc, q, qf, u.skin.data(), uint32_t(u.skin.size()), u.idx.data(), 3);
            L.index_count = uint32_t(u.idx.size());
        }
        if (++m.next < kLods) return;
        m.next = -1;
        m.bones = std::move(m.parsed.bones);
        const std::pair<const char*, int*> part[] = { { "jaw", &m.jaw }, { "ujaw", &m.ujaw }, { "pecL", &m.pec_l }, { "pecR", &m.pec_r }, { "pecL2", &m.pec2_l }, { "pecR2", &m.pec2_r },
            { "eyeL", &m.eye_l }, { "eyeR", &m.eye_r }, { "gillL", &m.gill_l }, { "gillR", &m.gill_r }, { "dors", &m.dors }, { "caudU", &m.caud_u }, { "caudL", &m.caud_l } };
        for (size_t i = 0; i < m.parsed.names.size(); ++i) {
            if (m.parsed.names[i].rfind("spine", 0) == 0) m.n_spine = int(i) + 1;
            for (const auto& [n, at] : part) if (m.parsed.names[i] == n) *at = int(i);
        }
        m.ok = m.n_spine >= 2 && m.n_spine <= 32 && m.bones.size() <= max_bones;
        m.bad = !m.ok;
        m.parsed = Parsed{};
        log::infof("[sharks] the model %s is there: %u / %u / %u triangles, %zu bones (%d of the spine)", m.stem, m.lod[0].index_count / 3, m.lod[1].index_count / 3, m.lod[2].index_count / 3, m.bones.size(), m.n_spine);
        return;
    }
    if (want && !m.ok && !m.bad && !m.reading.valid()) m.reading = std::async(std::launch::async, read_model, std::string(m.stem));
    if (m.ok && m.idle > kKeepModel) {
        for (Level& l : m.lod) {
            if (l.rest.vertex_buffer) S.gone.emplace_back(l.rest, frame);
            if (l.skin.vertex_buffer) S.gone.emplace_back(l.skin, frame);
            l = Level{};
        }
        m.ok = false;
        log::infof("[sharks] the model %s is given back", m.stem);
    }
}
}  // namespace

void SharksSys::destroy_sharks() {
    Sharks& S = SH();
    for (auto& [mesh, f] : S.gone) destroy_mesh(eng.allocator_, mesh);
    S.gone.clear();
    S.world.s.clear(); S.shown.clear();
    for (Model* m : { &S.white, &S.mega }) {
        if (m->reading.valid()) m->reading.wait();
        m->reading = {}; m->parsed = Parsed{}; m->next = -1; m->ok = false;
        for (Level& l : m->lod) {
            if (l.rest.vertex_buffer) destroy_mesh(eng.allocator_, l.rest);
            if (l.skin.vertex_buffer) destroy_mesh(eng.allocator_, l.skin);
            l = Level{};
        }
    }
    if (S.depth_pipeline) vkDestroyPipeline(eng.device_, S.depth_pipeline, nullptr);
    S.depth_pipeline = VK_NULL_HANDLE;
    S.draw.clear();
}

// THE CAMERAMAN IS EATEN (film_view.cpp): from the giant's bite on the eye goes with it, in its mouth behind the teeth, looking out
// the way it swims. (A frame ahead of where it was posed: the camera is asked before the sharks' step.) False: nobody was bitten.
bool SharksSys::shark_eats(glm::vec3& eye, glm::vec3& look) {
    static const char* e = std::getenv("VIBE_TEST_SHARK_EATS");      // VIBE_TEST_SHARK_EATS="1[,back,down,tilt]": the film camera is in the megalodon's mouth from its bite on (metres behind and under its mouth's point, the look's tilt; "2,back,down": it stays where it is until the mouth has closed round it and looks on down the throat)
    if (!e || sharks_off() || !SH().ate) return false;
    static const auto v = [] { std::array<float, 4> q{ 1.0f, 0.6f, 0.7f, 0.0f }; const char* p = e; for (float& x : q) { if (!p) break; x = float(std::atof(p)); p = std::strchr(p, ','); if (p) ++p; } return q; }();
    for (const sk::Shark& s : SH().world.s) {
        if (s.id != SH().ate) continue;
        const glm::mat3 M = glm::mat3(model_of(s)) / sk::scale_of(s);
        const glm::vec3 f = sk::fwd3(s), up = M[1];
        const glm::vec3 in = sk::mouth(s) + f * (s.speed * eng.last_frame_dt_ - v[1]) - up * v[2];
        if (v[0] == 2.0f) {      // (it closes round a camera that looks on down its throat: that is carried along from where it comes to be)
            static float held = 0.0f;
            const glm::vec3 way = look - eye, off = eye - in; const float ahead = glm::dot(off, f);
            if (held == 0.0f && ahead > 0.0f) return false;      // (the throat has not reached it yet)
            held += eng.last_frame_dt_;
            eye = in + (off - f * ahead) * std::exp(-held / 0.12f); look = eye + way;
            return true;
        }
        eye = in;
        look = eye + f * 4.0f + up * v[3];
        return true;
    }
    return false;
}

// A loud noise (a blast: fx.cpp spawn_explosion): those within `reach` bolt.
void SharksSys::sharks_noise(glm::vec3 at, float reach) {
    if (sharks_off()) return;
    sk::scare(SH().world, at, reach);
}

// A bolt's step a -> b (combat.cpp, beside npc_bolt_hits): a hit bleeds and hurts; a bolt that
// passes near frightens.
bool SharksSys::shark_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit) {
    Sharks& S = SH();
    if (sharks_off() || S.world.s.empty()) return false;
    float t = 0.0f;
    const int i = sk::hit(S.world, a, b, t);
    if (i < 0) {
        // (in the water or just over it: the crack of it is heard below)
        if (std::min(a.y, b.y) < eng.rt_.water_level + 3.0f) sk::scare(S.world, b, 9.0f);
        return false;
    }
    hit = a + (b - a) * t;
    const glm::vec3 dir = glm::normalize(b - a + glm::vec3(1e-6f, 0.0f, 0.0f));
    const float damage = 22.0f;
    const bool was_alive = sk::alive(S.world.s[size_t(i)]);
    // (a client's sharks are the host's, shown: the hit is the host's to apply - protocol 27)
    if (eng.net_ && eng.net_->role() == net::Role::Client) {
        net::Event e{}; e.kind = net::Event::SharkHit; e.from = eng.net_->id(); e.to = S.world.s[size_t(i)].id;
        e.a[0] = a.x; e.a[1] = a.y; e.a[2] = a.z; e.v = damage;
        eng.net_->send_event(e);
    }
    sk::hurt(S.world, i, damage, a);
    const sk::Shark& s = S.world.s[size_t(i)];
    eng.sys<InjurySys>().spawn_blood(hit, dir, was_alive && s.hp <= 0.0f);
    if (eng.mp_) eng.mp_->hitmark = 0.25f;
    sk::scare(S.world, hit, 40.0f);
    log::infof("[sharks] %u (%s) shot at (%.1f, %.1f, %.1f): health %.0f%s", s.id, sk::kind_name(s.kind), hit.x, hit.y, hit.z, std::max(s.hp, 0.0f),
               was_alive && s.hp <= 0.0f ? " - dead" : "");
    return true;
}

void sharks_hit_told(uint32_t id, glm::vec3 from, float damage) {
    Sharks& S = SH();
    for (size_t i = 0; i < S.world.s.size(); ++i) {
        if (S.world.s[i].id != id) continue;
        sk::hurt(S.world, int(i), damage, from);
        sk::scare(S.world, S.world.s[i].pos, 40.0f);
        log::infof("[sharks] %u shot by a client: health %.0f", id, std::max(S.world.s[i].hp, 0.0f));
        return;
    }
}

// Once a frame (pose_characters_for_frame, after the people's poses): the animals' step, then
// each visible one's pose into the bone palette.
void SharksSys::sharks_tick(float dt) {
    Sharks& S = SH();
    S.draw.clear();
    if (sharks_off() || !globe::current().home) { if (S.fx_t > 0.0f) { S.fx_t -= dt; megalodon_fx(nullptr, dt); } return; }
    for (size_t i = 0; i < S.gone.size();) {
        if (S.gone[i].second + 8 > uint64_t(eng.frame_number_)) { ++i; continue; }
        destroy_mesh(eng.allocator_, S.gone[i].first);
        S.gone.erase(S.gone.begin() + long(i));
    }
    // ON LAND it sleeps: no shark, no model, no sea near anybody - a timer, and one look round every two seconds (sk::sea_near)
    static const bool t_any = std::getenv("VIBE_TEST_SHARK") || std::getenv("VIBE_TEST_MEGALODON");
    if (S.asleep && S.world.s.empty() && !t_any && (S.nap -= dt) > 0.0f) return;
    const auto t0 = std::chrono::steady_clock::now();
    static const bool lg = std::getenv("VIBE_LOG_SHARKS") != nullptr;
    static const bool t_prey = std::getenv("VIBE_TEST_SHARK_PREY") != nullptr;
    static const float t_near = std::getenv("VIBE_TEST_SHARK_NEAR") ? float(std::atof(std::getenv("VIBE_TEST_SHARK_NEAR"))) : 0.0f;
    static const bool t_surface = std::getenv("VIBE_TEST_SHARK_MOOD") && std::string(std::getenv("VIBE_TEST_SHARK_MOOD")) == "surface";
    const glm::vec3 eye = eng.current_frame_view_.eye_pos;

    // THE SEA as the animals see it: the open sea's surface (the tide in it) over the ground
    sk::Sea sea;
    sea.user = &eng;
    sea.bed = [](void* u, float x, float z) { return static_cast<VulkanEngine*>(u)->sample_terrain_height(x, z); };
    sea.top = [](void* u, float x, float z) {
        const VulkanEngine* e = static_cast<VulkanEngine*>(u);
        return water_sea_weight(x, z) > 0.6f ? e->rt_.water_level + water_level_off(x, z) : -1e9f;
    };

    // the held one of the test hook
    if (const char* ts = std::getenv("VIBE_TEST_SHARK"); ts && !S.test_made && eng.frame_number_ > 30) {
        S.test_made = true;
        float v[6] = { 8.0f, 1.571f, -1.0f, 0.0f, 0.0f, 0.0f };
        std::string str(ts); size_t p = 0;
        for (int i = 0; i < 6 && p < str.size(); ++i) { size_t e = str.find(',', p); if (e == std::string::npos) e = str.size(); if (e > p) v[i] = float(std::atof(str.substr(p, e - p).c_str())); p = e + 1; }
        const float yaw = eng.player_.yaw, pt = eng.player_.pitch;
        const glm::vec3 f(std::sin(yaw) * std::cos(pt), std::sin(pt), -std::cos(yaw) * std::cos(pt));
        sk::Shark s = sk::make(S.world, int(v[4]), eye + f * v[0] + glm::vec3(0.0f, v[5], 0.0f), yaw + v[1]);
        s.mood = sk::Mood::Held;
        if (v[5] <= -100.0f) {                      // (`up` -100: at the depth where the dorsal fin stands out of the water)
            const float top = sea.top(sea.user, s.pos.x, s.pos.z);
            if (top > -1e8f) s.pos.y = top - (sk::kind(s.kind).fin_top - 0.35f) * sk::scale_of(s);
        }
        s.top = sea.top(sea.user, s.pos.x, s.pos.z);
        s.jaw = glm::clamp(v[3], 0.0f, 1.0f);
        s.beat = 0.6f;
        S.test_phase = v[2];
        if (v[2] >= 0.0f) s.phase = v[2];
        S.world.s.push_back(s);
        log::infof("[sharks] test: one held at (%.1f, %.1f, %.1f), yaw %.2f, phase %.2f, jaw %.2f, kind %d", s.pos.x, s.pos.y, s.pos.z, s.yaw, v[2], s.jaw, int(s.kind));
    }

    // who is in the water: this machine's player
    sk::Prey prey[1];
    {
        const glm::vec3 pp = eng.player_.position;
        const float top = sea.top(sea.user, pp.x, pp.z);
        const bool on_foot = !eng.fly_mode_ && eng.jeep_ride_ < 0 && !eng.jeep_driving();
        prey[0].pos = t_prey ? eye : pp;
        prey[0].vel = t_prey ? glm::vec3(0.0f) : eng.player_.velocity;
        prey[0].in_water = t_prey ? top > -1e8f : (on_foot && top > -1e8f && (eng.player_swimming_ || pp.y < top - 0.4f));
    }
    // (2026-12-03) THE HOST'S SHARKS ARE EVERYBODY'S: every player is somebody they are streamed round and may
    // hunt; a client steps none - its world is filled from what the host tells (server::show).
    const bool shown = eng.net_ && eng.net_->role() == net::Role::Client;
    std::vector<sk::Prey> preys(prey, prey + 1);
    std::vector<glm::vec3> eyes(1, eye);
    std::vector<uint32_t> prey_id(1, 0u);
    if (eng.net_ && eng.net_->role() == net::Role::Host && eng.mp_)
        for (const MpAvatar& a : eng.mp_->avatars) {
            if (!a.id || !a.present) continue;
            const glm::vec3 p(a.st.px, a.st.py, a.st.pz);
            const float top = sea.top(sea.user, p.x, p.z);
            sk::Prey q; q.pos = p; q.vel = glm::vec3(0.0f);
            q.in_water = !a.seated && a.ride == 0 && !a.corpse && top > -1e8f && p.y < top - 0.4f;
            eyes.push_back(p); preys.push_back(q); prey_id.push_back(a.id);
        }
    sk::StreamRule rule;
    if (t_near > 0.0f) { rule.r_in = t_near; rule.r_out = t_near * 2.0f; }
    rule.giant = !S.mega.bad;
    static const char* t_mega = std::getenv("VIBE_TEST_MEGALODON");
    static const auto t_from = [] {      // (",frame,metres off,metres under the eye,bearing from the look in rad": a film shot's)
        std::array<float, 4> v{ 30.0f, 34.0f, 0.0f, 0.5f };
        const char* p = t_mega ? std::strchr(t_mega, ',') : nullptr;
        for (float& x : v) { if (!p) break; x = float(std::atof(p + 1)); p = std::strchr(p + 1, ','); }
        return v;
    }();
    if (t_mega && !S.mega.bad && !shown && !S.test_mega && float(eng.frame_number_) > t_from[0] && sk::send_giant(S.world, sea, eye, rule)) {
        S.test_mega = true;
        sk::Shark& g = S.world.s.back();
        const int act = std::atoi(t_mega);
        if (act > 0) {      // (begun later in the visit: 34 m off, at his depth)
            const glm::vec3 look = -glm::vec3(eng.current_frame_view_.inv_view[2]);      // (the look: a film's camera has its own, whichever way the player sits in his boat)
            const float yaw = glm::length(glm::vec2(look.x, look.z)) > 0.1f ? sk::yaw_to(glm::vec2(look.x, look.z)) : eng.player_.yaw;
            const glm::vec2 h = sk::fwd2(yaw + t_from[3]);
            g.pos = glm::vec3(eye.x + h.x * t_from[1], t_from[2] != 0.0f ? eye.y - t_from[2] : act >= 3 ? g.top - 34.0f : std::min(eye.y, g.top - 6.0f), eye.z + h.y * t_from[1]);
            g.yaw = act >= 3 && t_from[2] != 0.0f ? sk::yaw_to(-h) : yaw + 1.6f;
            g.act = sk::Act(std::min(act, 3));
            sk::set_mood(g, act == 1 ? sk::Mood::Circle : act == 2 ? sk::Mood::Stalk : sk::Mood::Attack, act == 1 ? 45.0f : act == 2 ? 8.0f : 10.0f);
            g.goal = glm::vec2(eye.x, eye.z) + sk::fwd2(yaw) * 34.0f;
        }
        log::infof("[sharks] test: the megalodon comes from (%.0f, %.0f, %.0f), act %d", g.pos.x, g.pos.y, g.pos.z, act);
    }
    if (shown) for (sk::Shark& s : S.world.s) { s.top = sea.top(sea.user, s.pos.x, s.pos.z); s.bed = sea.bed(sea.user, s.pos.x, s.pos.z); }      // (not told: every machine knows the sea)
    if (!shown) sk::stream(S.world, sea, eyes.data(), int(eyes.size()), S.asleep ? sk::kLandLook : dt, rule);
    {
        bool little = false, giant = false;
        for (const sk::Shark& s : S.world.s) (s.kind == sk::kGiant ? giant : little) = true;
        const bool sea_by = shown ? !S.world.s.empty() : S.world.near_sea;
        const uint64_t fr = uint64_t(eng.frame_number_);
        want_model(S, S.white, little || sea_by, dt, fr, kSkinBones, eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_);
        want_model(S, S.mega, giant, dt, fr, kSkinBones, eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_);
        S.fx_t = giant ? 6.0f : S.fx_t - dt;
        const auto quiet = [](const Model& m) { return !m.ok && m.next < 0 && !m.reading.valid(); };
        const bool was = S.asleep;
        S.asleep = !sea_by && S.world.s.empty() && quiet(S.white) && quiet(S.mega) && S.fx_t <= 0.0f;
        if (S.asleep) { S.nap = sk::kLandLook; S.shown.clear(); }
        if (lg && was != S.asleep) log::infof("[sharks] %s", S.asleep ? "asleep: no sea near" : "awake: the sea is near");
        if (S.asleep) return;
    }
    if (t_surface) for (sk::Shark& s : S.world.s) if (s.mood == sk::Mood::Cruise || s.mood == sk::Mood::Circle) { s.mood = sk::Mood::Surface; }
    sk::Events ev;
    if (!shown) sk::step(S.world, sea, preys.data(), int(preys.size()), dt, ev);
    for (sk::Shark& s : S.world.s) if (s.mood == sk::Mood::Held && S.test_phase < 0.0f) { s.phase += 6.2831853f * 0.55f * dt; if (s.phase > 6.2831853f) s.phase -= 6.2831853f; }

    // a bite: hurt like any other hurt; with no health left, back where the session began
    for (const sk::Bite& b : ev.bites) {
        // (another player was bitten: he is told, as a hit - his own machine hurts him)
        if (b.prey > 0 && size_t(b.prey) < prey_id.size() && eng.net_) {
            net::Event h{}; h.kind = net::Event::Hit; h.from = prey_id[size_t(b.prey)]; h.to = h.from;
            h.a[0] = b.at.x; h.a[1] = b.at.y; h.a[2] = b.at.z; h.b[1] = 1.0f;
            h.v = glm::clamp(b.damage, 1.0f, net::kMaxHitDamage);
            eng.net_->send_event(h);
            continue;
        }
        if (b.prey != 0 || !eng.mp_) continue;
        const glm::vec3 dir = glm::normalize(eng.player_.position - b.at + glm::vec3(1e-4f, 0.0f, 0.0f));
        eng.sys<InjurySys>().spawn_blood(b.at, dir, false);
        if (!t_prey) {
            eng.mp_->health -= b.damage;
            eng.mp_->hurt = 1.0f;
            ++eng.body_hit_seq_;
            eng.body_hit_dir_ = dir;
            eng.player_.velocity += dir * 2.5f;
        }
        if (eng.audio_) eng.audio_->play_local(ClipID::Impact, 1.0f);
        if (b.damage > 80.0f) S.ate = b.shark;
        log::infof("[sharks] %u bit the player at (%.1f, %.1f, %.1f): hurt %.0f, health left %.0f", b.shark, b.at.x, b.at.y, b.at.z, b.damage, std::max(eng.mp_->health, 0.0f));
        if (eng.mp_->health > 0.0f) continue;
        if (eng.net_) {
            net::Event d{}; d.kind = net::Event::Death; d.from = eng.net_->id(); d.to = eng.net_->id();
            eng.net_->send_event(d);
            eng.sys<MultiplayerSys>().mp_feed(eng.net_->name_of(eng.net_->id()) + " was taken by a shark");
        }
        if (glm::dot(eng.mp_->spawn, eng.mp_->spawn) > 1.0f) {
            eng.player_.position = eng.mp_->spawn;
            eng.player_.velocity = glm::vec3(0.0f);
            eng.prev_player_position_ = eng.player_.position;
            eng.player_.on_ground = false;
        }
        eng.mp_->health = 100.0f;
        eng.sys<CustodySys>().wanted_died(eng.net_ ? eng.net_->id() : 0u);      // (WANTED: death clears the stars)
    }

    // THE POSES: each one near enough to be seen
    std::vector<Shown> now;
    now.reserve(S.world.s.size());
    for (const sk::Shark& s : S.world.s) {
        const float d = glm::distance(s.pos, eye);
        const Model& m = S.of(s.kind);
        if (d > 520.0f || !m.ok) continue;
        Shown sh;
        sh.id = s.id; sh.kind = s.kind;
        sh.model = sh.prev_model = model_of(s);
        sh.frame = uint64_t(eng.frame_number_);
        for (const Shown& o : S.shown) if (o.id == s.id) { if (o.frame + 1 == sh.frame) { sh.prev_model = o.model; sh.palette_prev = o.palette; } sh.wake_t = o.wake_t; }
        const float sc = sk::scale_of(s);
        sh.lod = d < 26.0f * sc ? 0 : d < 85.0f * sc ? 1 : 2;
        while (sh.lod > 0 && !m.lod[sh.lod].index_count) --sh.lod;
        sh.tint = s.kind == 1 ? glm::vec3(1.12f, 1.02f, 0.86f) : glm::vec3(1.0f);
        pose(m, s, S.rows);
        sh.palette = eng.sys<BodySys>().body_push_rows(S.rows);
        // the fin through the surface: a ripple now and then where it cuts
        const float fin_y = s.pos.y + sk::kFinTop * sc * std::cos(s.roll);
        if (sk::alive(s) && s.kind != sk::kGiant && fin_y > s.top + 0.03f) {      // (the giant's: megalodon_fx.cpp)
            sh.wake_t -= dt * (0.5f + s.speed);
            if (sh.wake_t <= 0.0f) {
                sh.wake_t = 1.1f;
                const glm::vec2 f = sk::fwd2(s.yaw);
                eng.sys<WaterSys>().add_water_ripple(s.pos.x - f.x * 0.4f * sc, s.pos.z - f.y * 0.4f * sc, 0.016f);
            }
        }
        if (sh.palette >= 0) now.push_back(sh);
    }
    const sk::Shark* giant = nullptr;
    for (const sk::Shark& s : S.world.s) if (s.kind == sk::kGiant) giant = &s;
    if (S.fx_t > 0.0f) megalodon_fx(giant, dt);
    S.shown = std::move(now);
    for (const Shown& sh : S.shown) S.draw.push_back(&sh);

    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    S.ms_acc += ms; ++S.ms_n;
    S.log_t -= dt;
    if (lg && S.log_t <= 0.0f) {
        S.log_t = 2.0f;
        log::infof("[sharks] %zu in the sea, %zu posed; the step and the poses %.3f ms a frame (mean of %d)", S.world.s.size(), S.shown.size(), S.ms_acc / float(std::max(S.ms_n, 1)), S.ms_n);
        S.ms_acc = 0.0f; S.ms_n = 0;
        for (const sk::Shark& s : S.world.s)
            log::infof("[sharks]   %u %s %s at (%.1f, %.1f, %.1f): %.1f m under the surface, %.1f m of water, %.1f m/s, beat %.2f, %.0f m off, health %.0f", s.id, sk::kind_name(s.kind),
                       mood_name(s.mood), s.pos.x, s.pos.y, s.pos.z, s.top - s.pos.y, s.top - s.bed, s.speed, s.beat, glm::distance(s.pos, eye), s.hp);
    }
}

namespace {
void draw_all(VkCommandBuffer cmd, VkPipelineLayout layout, VkShaderStageFlags stages, const Sharks& S, const glm::mat4& vp, const glm::mat4& prev_vp, bool prev_ok) {
    for (const Shown* sh : S.draw) {
        const Level& L = S.of(sh->kind).lod[sh->lod];
        if (!L.index_count) continue;
        const VkBuffer streams[2] = { L.rest.vertex_buffer, L.skin.vertex_buffer };
        const VkDeviceSize offs[2] = { 0, 0 };
        vkCmdBindVertexBuffers(cmd, 0, 2, streams, offs);
        vkCmdBindIndexBuffer(cmd, L.rest.index_buffer, 0, VK_INDEX_TYPE_UINT32);
        PushConstants pc{};
        pc.mvp = vp * sh->model;
        pc.model = sh->model;
        pc.prev_mvp = prev_ok ? prev_vp * sh->prev_model : pc.mvp;
        pc.color = glm::vec4(sh->tint, 1.0f);
        pc.emissive = glm::vec4(0.0f);
        // (no texture; normal index -17: the shark's skin, shaders/shark_skin.glsl; w -1: nothing pasted on from the ground)
        // (z 2: the megalodon's)
        pc.tex_params = glm::vec4(-1.0f, -17.0f, sh->kind == sk::kGiant ? 2.0f : 1.0f, -1.0f);
        // (.y: its first row in the bone palette; .z: 1 + last frame's - cube_skin.vert)
        pc.grass_params = glm::vec4(0.0f, float(sh->palette), sh->palette_prev >= 0 ? float(sh->palette_prev + 1) : 0.0f, 0.0f);
        vkCmdPushConstants(cmd, layout, stages, 0, sizeof(PushConstants), &pc);
        vkCmdDrawIndexed(cmd, L.index_count, 1, 0, 0, 0);
    }
}
}  // namespace

// The world pass, after the people.
void SharksSys::draw_sharks(VkCommandBuffer cmd) {
    const Sharks& S = SH();
    if (S.draw.empty() || !eng.skin_pipeline()) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.skin_pipeline());
    draw_all(cmd, eng.pipeline_layout_, kPushConstantStages, S, eng.current_frame_view_.vp, eng.prev_view_proj_, eng.prev_view_proj_valid_);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eng.world_pipeline());
}

// The depth pre-pass: the same vertex shader and the same matrices as the colour pass (the same
// depth to the last bit), no colour. The water's cut-out finds them here (terrain_rm_main_water.glsl).
void SharksSys::draw_sharks_depth(VkCommandBuffer cmd) {
    Sharks& S = SH();
    if (S.draw.empty() || !eng.skin_vert_module_ || !eng.depth_frag_module_) return;
    if (!S.depth_pipeline) {
        if (S.depth_failed) return;
        S.depth_failed = true;
        vkpipe::GraphicsPipelineConfig cfg{};
        cfg.vert = eng.skin_vert_module_;
        cfg.frag = eng.depth_frag_module_;
        cfg.layout = eng.pipeline_layout_;
        cfg.color_formats.clear();
        cfg.color_attachment_count = 0;
        cfg.depth_format = eng.depth_format_;
        cfg.cull = VK_CULL_MODE_NONE;
        cfg.depth_test = true; cfg.depth_write = true;
        cfg.depth_compare = VK_COMPARE_OP_LESS;
        const VkVertexInputBindingDescription b0{ 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX }, b1{ 1, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
        cfg.vbindings = { b0, b1 };
        cfg.vattrs = {
            { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, position)) },
            { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, normal)) },
            { 2, 0, VK_FORMAT_R32G32_SFLOAT,    uint32_t(offsetof(Vertex, uv)) },
            { 3, 1, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, position)) },
            { 4, 1, VK_FORMAT_R32G32B32_SFLOAT, uint32_t(offsetof(Vertex, normal)) },
            { 5, 1, VK_FORMAT_R32G32_SFLOAT,    uint32_t(offsetof(Vertex, uv)) },
        };
        S.depth_pipeline = vkpipe::build_graphics_pipeline(eng.device_, cfg);
        if (!S.depth_pipeline) { log::warnf("[sharks] no depth pipeline: they are not seen through the water's surface"); return; }
        S.depth_failed = false;
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, S.depth_pipeline);
    draw_all(cmd, eng.pipeline_layout_, kPushConstantStages, S, eng.current_frame_view_.vp, eng.prev_view_proj_, eng.prev_view_proj_valid_);
}


// (net_audit.cpp, VIBE_LOG_NET) how many, and the first one's place
std::string sharks_audit() {
    const Sharks& S = SH();
    std::string o = std::to_string(S.world.s.size());
    if (!S.world.s.empty()) { const sk::Shark& s = S.world.s[0]; char t[96]; std::snprintf(t, sizeof(t), ": #%u mood %d (%.1f, %.1f, %.1f)", s.id, int(s.mood), double(s.pos.x), double(s.pos.y), double(s.pos.z)); o += t; }
    return o;
}

}  // namespace vibe
