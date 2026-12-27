// THE FILM CAMERA in the game (engine/film_cam.h says how a shot is written): the trailer's captures, tools/video/capture.sh.
// With VIBE_TEST_HOLD=1 the held player stands at the camera, so that the world loads round it; without it he goes his own
// way (VIBE_TEST_TPS=1 draws him, VIBE_FILM_WALK walks him) and the camera flies round him.
#include "engine/film_cam.h"
#include "engine/stream_director.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/log.h"
#include "npc/npc.h"

#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>

namespace vibe {
namespace {
const std::vector<film::Shot>& shots() {
    static const std::vector<film::Shot> s = [] {
        const char* e = std::getenv("VIBE_FILM_CAM");      // VIBE_FILM_CAM="<frame>:<seconds>:<w|g|p|c|r>[e<ease>][s<cm>]:<ex,ey,ez,lx,ly,lz[,fov]>/...;...": the film camera's shots (engine/film_cam.h)
        int bad = 0;
        auto v = film::parse(e, &bad);
        if (bad) log::warnf("[film] %d shot(s) of VIBE_FILM_CAM cannot be read", bad);
        return v;
    }();
    return s;
}
}  // namespace

// The film camera this frame: its eye, the point it looks at, its lens (degrees across, 0: the game's). False: no film.
bool VulkanEngine::film_view(glm::vec3 body, glm::vec3& eye, glm::vec3& look, float& fov) {
    const auto& S = shots();
    const int i = film::shot_at(S, float(frame_number_));
    if (i < 0) return false;
    const film::Shot& s = S[size_t(i)];
    auto ground = [&](const glm::vec3& p) { return std::max(sample_terrain_height(p.x, p.z), rt_.water_level); };
    film::Key k;
    if (s.mode == 'p') {
        // (the walker's steps and small turns are not the camera's: his place and his heading, eased. By how he moves, so
        //  that a boat or a car he drives is followed the same way)
        static glm::vec3 at{ 0.0f }, dir{ 0.0f, 0.0f, -1.0f }, was{ 0.0f }, v{ 0.0f };
        static uint64_t last = 0;
        const glm::vec3 feet = body - glm::vec3(0.0f, game::Player::kHalfExtents.y, 0.0f), fwd(std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw));
        if (last == 0 || glm::distance(was, feet) > 4.0f) { at = feet; dir = fwd; v = glm::vec3(0.0f); }
        else if (last != frame_number_) {
            v += ((feet - was) * glm::vec3(1.0f, 0.0f, 1.0f) - v) * 0.08f;      // (metres a frame)
            at += v;
            const glm::vec3 to = glm::length(v) > 0.05f ? glm::normalize(v) : fwd;      // (over 3 m/s: the way it goes)
            at += (feet - at) * glm::vec3(0.06f, 0.045f, 0.06f);
            dir = glm::normalize(dir + (to - dir) * 0.025f + glm::vec3(1e-6f));
        }
        last = frame_number_; was = feet;
        k = film::sample(s, float(frame_number_));
        const glm::vec3 right(-dir.z, 0.0f, dir.x);
        auto put = [&](const glm::vec3& p) { return at + right * p.x + glm::vec3(0.0f, p.y, 0.0f) + dir * p.z; };
        k.eye = put(k.eye); k.look = put(k.look);
    } else if (s.mode == 'c' || s.mode == 'r') {
        // (one car for the whole run, found once; its heading eased, so that a lane change is seen and not swung with)
        static int car = -1;
        static glm::vec3 at{ 0.0f }, dir{ 0.0f, 0.0f, -1.0f };
        static uint64_t last = 0;
        const bool men = s.mode == 'r';
        const auto runs = [&](const npc::View& v) { return men ? v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Run && npc::dress_of(v.look) == npc::Dress::Soldier : v.kind == npc::Kind::Car && !v.hidden && (v.style & npc::kCarPolice) && (v.style & npc::kCarSiren) && !(v.style & npc::kCarCarried); };
        if (car < 0) {
            float best = 1e9f;
            for (size_t n = 0; n < npc_views_.size(); ++n)
                if (runs(npc_views_[n]) && npc_views_[n].speed > (men ? 2.0f : 12.0f))
                    if (const float d = glm::distance(npc_views_[n].pos, player_.position); d < best) { best = d; car = int(n); }
            if (car >= 0) log::infof("[film] rides with %s %d, %.0f m away, at (%.0f, %.0f)", men ? "soldier" : "police car", car, double(best), double(npc_views_[size_t(car)].pos.x), double(npc_views_[size_t(car)].pos.z));
        }
        if (car < 0 || size_t(car) >= npc_views_.size()) return false;
        if (last != frame_number_) {
            const npc::View& v = npc_views_[size_t(car)];
            const glm::vec3 f(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
            dir = last == 0 ? f : glm::normalize(dir + (f - dir) * 0.06f);
            at = v.pos; last = frame_number_;
        }
        k = film::sample(s, float(frame_number_));
        const glm::vec3 right(-dir.z, 0.0f, dir.x);
        auto put = [&](const glm::vec3& p) { return at + right * p.x + glm::vec3(0.0f, p.y, 0.0f) + dir * p.z; };
        k.eye = put(k.eye); k.look = put(k.look);
    } else if (s.mode == 'g') {
        film::Shot t = s;
        for (film::Key& q : t.keys) { q.eye.y += ground(q.eye); q.look.y += ground(q.look); }
        film::finish(t);
        k = film::sample(t, float(frame_number_));
    } else k = film::sample(s, float(frame_number_));
    if (s.mode != 'w') {      // (never into a slope: the highest ground a step round it, so that a stone does not make it hop)
        float g = ground(k.eye);
        for (int a = 0; a < 6; ++a) g = std::max(g, ground(k.eye + 0.8f * glm::vec3(std::cos(1.0472f * float(a)), 0.0f, std::sin(1.0472f * float(a)))) - 0.15f);
        const float over = k.eye.y - (g + 0.45f);
        if (over < 0.6f) k.eye.y += 0.6f * std::exp(std::min(over / 0.6f, 1.0f) - 1.0f) - over;
    }
    eye = k.eye; look = k.look; fov = k.fov;
    director::the().cinema = true;
    sys<SharksSys>().shark_eats(eye, look);
    return true;
}

// The held player goes with the camera; a walker is steered along his line (game_loop_test.cpp).
void VulkanEngine::film_tick(InputFrame& in, bool held) {
    if (held) {
        glm::vec3 eye, look; float fov;
        if (!film_view(player_.position, eye, look, fov)) return;
        const glm::vec3 d = look - eye;
        player_.position = eye - (player_.eye_position() - player_.position);
        player_.yaw = std::atan2(d.x, -d.z);
        player_.pitch = std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)));
        // (the world round the next shot's first place comes in before the cut to it: stream_director.h Second)
        director::Second& second = director::the().second;
        second.on = false;
        const auto& S = shots();
        const size_t n = size_t(film::shot_at(S, float(frame_number_)) + 1);
        if (n < S.size() && S[n].from - float(frame_number_) < 240.0f && (S[n].mode == 'w' || S[n].mode == 'g')) {
            glm::vec3 at = S[n].keys[0].eye;
            if (S[n].mode == 'g') at.y += std::max(sample_terrain_height(at.x, at.z), rt_.water_level);
            if (glm::distance(at, eye) > 25.0f) second = { true, at };
        }
        return;
    }
    static film::Walk w = film::parse_walk(std::getenv("VIBE_FILM_WALK"));      // VIBE_FILM_WALK="<frame>:<walk|run|0..1>:<x>,<z>/<x>,<z>/...": the player walks through those places (film captures)
    if (w.to.empty()) return;
    if (int(frame_number_) < w.from) {      // (he waits at the first of them, facing the second)
        const glm::vec2 a = w.to[0], d = (w.to.size() > 1 ? w.to[1] : a + glm::vec2(0.0f, -1.0f)) - a;
        if (frame_number_ == 40) { player_.position = { a.x, std::max(sys<CarGroundSys>().people_ground(a.x, a.y), sample_terrain_height(a.x, a.y)) + game::Player::kHalfExtents.y + 0.05f, a.y }; player_.velocity = glm::vec3(0.0f); }
        player_.yaw = std::atan2(d.x, -d.y);
        return;
    }
    float yaw = player_.yaw;
    if (!film::steer(w, { player_.position.x, player_.position.z }, yaw)) return;
    const float off = std::remainder(yaw - player_.yaw, 6.2831853f);
    player_.yaw += off * 0.05f;
    in.move_y = w.push;
    in.fwd = w.run; in.sprint = w.run;
    if (frame_number_ % 60 == 0) log::infof("[film] walking at (%.1f, %.1f, %.1f), to point %zu", double(player_.position.x), double(player_.position.y), double(player_.position.z), w.next);
}

}  // namespace vibe
