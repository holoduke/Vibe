// THE FILM CAMERA in the game (engine/film_cam.h says how a shot is written): the trailer's captures, tools/video/capture.sh.
// With VIBE_TEST_HOLD=1 the held player stands at the camera, so that the world loads round it; without it he goes his own
// way (VIBE_TEST_TPS=1 draws him, VIBE_FILM_WALK walks him) and the camera flies round him.
#include "engine/film_cam.h"
#include "engine/globe.h"
#include "engine/stream_director.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/film.h"
#include "engine/vk_engine/systems/charter.h"
#include "engine/vk_engine/systems/sharks.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/log.h"
#include "npc/npc.h"
#include "npc/football.h"

#include <GLFW/glfw3.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>

namespace vibe {
int wanted_fighter(glm::vec3 round, int k, const std::vector<npc::View>& views, glm::vec3& at);      // (people/wanted_world.cpp)
namespace {
const std::vector<film::Shot>& shots() {
    static const std::vector<film::Shot> s = [] {
        const char* e = std::getenv("VIBE_FILM_CAM");      // VIBE_FILM_CAM="<frame>:<seconds>:<w|g|p|c|r|j>[e<ease>][s<cm>]:<ex,ey,ez,lx,ly,lz[,fov]>/...;...": the film camera's shots (engine/film_cam.h)
        int bad = 0;
        auto v = film::parse(e, &bad);
        if (bad) log::warnf("[film] %d shot(s) of VIBE_FILM_CAM cannot be read", bad);
        return v;
    }();
    return s;
}
}  // namespace

// A MOVE WORKED OUT BEFOREHAND (engine/film_path.h; tools/video/moves.py makes it).
static const film::Path& planned() {
    static const film::Path p = [] {
        film::Path q;
        if (const char* e = std::getenv("VIBE_FILM_PATH")) {      // VIBE_FILM_PATH=<file>: the film camera flies the file's rows, one a frame (tools/video/moves.py)
            std::ifstream in(e); int bad = 0;
            q = film::read_path(in, &bad);
            log::infof("[film] %s: %zu rows from frame %d%s", e, q.rows.size(), q.first, bad ? ", broken off at a line that cannot be read" : "");
        }
        return q;
    }();
    return p;
}
// A planned move is written in HOME's coordinates wherever on the planet it goes (the city at the mill lies 22 km out): in another chart
// (engine/globe.h) its points are carried into that one, frame by frame, so a flight goes on through the change of chart.
static glm::vec3 in_chart(const glm::vec3& p) {
    const globe::Chart& c = globe::current();
    if (c.home) return p;
    const glm::dvec2 q = globe::to_chart(c, globe::to_planet(globe::Chart{}, double(p.x), double(p.z)));
    return { float(q.x), p.y, float(q.y) };
}
static glm::vec3 at_home(const glm::vec3& p) {
    const globe::Chart& c = globe::current();
    if (c.home) return p;
    const glm::dvec2 q = globe::to_chart(globe::Chart{}, globe::to_planet(c, double(p.x), double(p.z)));
    return { float(q.x), p.y, float(q.y) };
}
bool FilmSys::on() { return !planned().empty(); }
bool FilmSys::view(glm::vec3& eye, glm::vec3& look, float& fov) {
    if (!film::has(planned(), int(eng.frame_number_))) { roll = 0.0f; return false; }
    const film::Row r = film::path_at(planned(), int(eng.frame_number_), has_car ? &car : nullptr);
    eye = in_chart(r.eye); look = in_chart(r.look); fov = r.fov; roll = glm::radians(r.roll);
    return true;
}
void FilmSys::pace(float& dt, double& clock) {
    if (!on()) { clock += double(dt); return; }
    dt /= float(planned().parts);
    clock = film::clock_at(planned(), int(eng.frame_number_), clock + double(dt));
    if (const film::Row r = film::path_at(planned(), int(eng.frame_number_), nullptr); r.hour >= 0.0f) eng.rt_.time_of_day = std::fmod(r.hour, 24.0f);
}
void FilmSys::hold(double ahead) const { if (held > 0.0) glfwSetTime(held + ahead); }
void FilmSys::note(const glm::vec3& eye_here, const glm::mat4& view, float fov_deg) const {
    const glm::vec3 eye = at_home(eye_here);
    static std::FILE* out = [] { const char* e = std::getenv("VIBE_FILM_EYE"); return e ? std::fopen(e, "w") : nullptr; }();      // VIBE_FILM_EYE=<file>: where the camera is, whoever's it is, a line a frame: eye, ahead, up, lens (degrees across), hour, clock (tools/video/one_take.py)
    if (!out) return;
    const glm::mat3 m = glm::transpose(glm::mat3(view));
    const double across = glm::degrees(2.0 * std::atan(std::tan(glm::radians(double(fov_deg)) * 0.5) * 16.0 / 9.0));
    std::fprintf(out, "v %llu %.4f %.4f %.4f %.6f %.6f %.6f %.6f %.6f %.6f %.3f %.5f %.5f\n", static_cast<unsigned long long>(eng.frame_number_), double(eye.x), double(eye.y), double(eye.z), double(-m[2].x), double(-m[2].y), double(-m[2].z),
                 double(m[1].x), double(m[1].y), double(m[1].z), across, double(eng.rt_.time_of_day), eng.frame_clock_s_);
    if (eng.frame_number_ % 60 == 0) std::fflush(out);
}
bool FilmSys::follows(const glm::mat4& body, glm::vec3 vel, glm::vec3& eye, glm::vec3& look) {
    car = glm::vec3(body[3]); has_car = true; seen = eng.frame_number_;
    static std::FILE* out = [] { const char* e = std::getenv("VIBE_FILM_TRACK"); return e ? std::fopen(e, "w") : nullptr; }();      // VIBE_FILM_TRACK=<file>: where the driven car or flown aircraft goes, a line a frame; "o": the other cars that move (tools/video/moves.py reads it)
    if (out) {
        const glm::vec3 f = -glm::vec3(body[2]), u(body[1]);
        std::fprintf(out, "c %llu %.4f %.4f %.4f %.5f %.5f %.5f %.5f %.5f %.5f %.2f\n", static_cast<unsigned long long>(eng.frame_number_), double(car.x), double(car.y), double(car.z), double(f.x), double(f.y), double(f.z), double(u.x), double(u.y), double(u.z), double(glm::length(vel)));
        if (eng.frame_number_ % 6 == 0) for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
            if (const VulkanEngine::JeepState& o = *eng.jeep_all_[i]; &o != eng.jeep_ && glm::length(o.st.velocity) > 3.0f)
                std::fprintf(out, "o %llu %zu %.2f %.2f %.2f %.1f\n", static_cast<unsigned long long>(eng.frame_number_), i, double(o.st.body[3].x), double(o.st.body[3].y), double(o.st.body[3].z), double(glm::length(o.st.velocity)));
        if (eng.frame_number_ % 60 == 0) std::fflush(out);
    }
    float fov;
    const bool film = view(eye, look, fov);
    if (film && out) std::fprintf(out, "e %llu %.2f %.2f %.2f %.2f\n", static_cast<unsigned long long>(eng.frame_number_), double(eye.x), double(eye.y), double(eye.z), double(world_ground_height(eye.x, eye.z, eng.rt_.water_level, 7)));      // (the camera, and the ground under it)
    return film;
}

void FilmSys::walks(const glm::vec3& walker) {
    if (seen == eng.frame_number_) return;      // (he drives: the car is followed)
    glm::vec3 at = walker;
    static const bool ball = std::getenv("VIBE_FILM_BALL") != nullptr;      // VIBE_FILM_BALL=1: who is filmed (VIBE_FILM_TRACK, VIBE_FILM_PATH) is the ball of the match on the big pitch, not the player
    if (ball) for (const npc::View& v : eng.npc_views_)
        if (v.kind == npc::Kind::Person && v.style == npc::football::pitch && npc::football::action(v.act_t) != npc::football::Move::Rest) { at = v.aim; break; }
    glm::mat4 body(1.0f);
    static const bool jet = std::getenv("VIBE_FILM_JET") != nullptr;      // VIBE_FILM_JET=1: who is filmed is the charter's aircraft that VIBE_TEST_CHARTER names
    if (jet) {
        const npc::CharterJet& a = eng.sys<CharterSys>().line.jet[eng.sys<CharterSys>().filmed];
        at = at_home(a.p); body[2] = glm::vec4(-std::sin(a.yaw), 0.0f, std::cos(a.yaw), 0.0f);
    }
    static glm::vec3 was = at;
    body[3] = glm::vec4(at, 1.0f);
    glm::vec3 eye, look; follows(body, (at - was) * 60.0f, eye, look);
    was = at;
}

// The film camera this frame: its eye, the point it looks at, its lens (degrees across, 0: the game's). False: no film.
bool VulkanEngine::film_view(glm::vec3 body, glm::vec3& eye, glm::vec3& look, float& fov) {
    if (sys<FilmSys>().view(eye, look, fov)) { director::the().cinema = true; return true; }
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
        static int nth = 0;
        if (nth != s.nth) { nth = s.nth; car = -1; last = 0; }
        const auto runs = [&](const npc::View& v) { return men ? v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Run && npc::dress_of(v.look) == npc::Dress::Soldier : v.kind == npc::Kind::Car && !v.hidden && (v.style & npc::kCarPolice) && (v.style & npc::kCarSiren) && !(v.style & npc::kCarCarried); };
        if (car < 0 && !men && nth > 0) {      // (n<k>: the k-th nearest that stands)
            std::vector<std::pair<float, int>> stand;
            for (size_t n = 0; n < npc_views_.size(); ++n)
                if (const npc::View& v = npc_views_[n]; v.kind == npc::Kind::Car && !v.hidden && (v.style & npc::kCarPolice) && std::abs(v.speed) < 0.5f) stand.push_back({ glm::distance(npc_views_[n].pos, player_.position), int(n) });
            std::sort(stand.begin(), stand.end());
            if (size_t(nth) <= stand.size() && stand[size_t(nth) - 1].first < 90.0f) { car = stand[size_t(nth) - 1].second; log::infof("[film] beside police car %d that stands %.0f m away", car, double(stand[size_t(nth) - 1].first)); }
        } else if (car < 0) {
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
    } else if (s.mode == 'j') {
        // (its heading eased, and its height a little: how it heaves on its wheels is seen, not followed)
        static glm::vec3 at{ 0.0f }, dir{ 0.0f, 0.0f, -1.0f };
        static uint64_t last = 0;
        if (last != frame_number_) {
            const npc::CharterJet& a = sys<CharterSys>().line.jet[sys<CharterSys>().filmed];
            const glm::vec3 f(std::sin(a.yaw), 0.0f, -std::cos(a.yaw));
            const bool new_one = last == 0 || glm::distance(at, a.p) > 60.0f;
            dir = new_one ? f : glm::normalize(dir + (f - dir) * 0.05f);
            at = glm::vec3(a.p.x, new_one ? a.p.y : at.y + a.velocity.y / 60.0f + (a.p.y - at.y) * 0.06f, a.p.z);
            last = frame_number_;
        }
        k = film::sample(s, float(frame_number_));
        const glm::vec3 right(-dir.z, 0.0f, dir.x);
        auto put = [&](const glm::vec3& p) { return at + right * p.x + glm::vec3(0.0f, p.y, 0.0f) + dir * p.z; };
        k.eye = put(k.eye); k.look = put(k.look);
    } else if (s.mode == 'f') {
        // (one of those who fight the player, chosen when the shot begins; ahead is toward the player, eased)
        static int shot = -1, who = -1;
        static glm::vec3 at{ 0.0f }, dir{ 0.0f, 0.0f, -1.0f };
        static uint64_t last = 0;
        if (shot != i || who < 0) { glm::vec3 p; who = wanted_fighter(player_.position, s.nth, npc_views_, p); last = 0; if (who >= 0) { shot = i; log::infof("[film] stays with person %d at (%.0f, %.0f)", who, double(p.x), double(p.z)); } }
        if (who < 0 || size_t(who) >= npc_views_.size()) return false;
        if (last != frame_number_) {
            const glm::vec3 p = npc_views_[size_t(who)].pos;
            const glm::vec3 to = (player_.position - p) * glm::vec3(1.0f, 0.0f, 1.0f);
            const glm::vec3 f = glm::length(to) > 0.5f ? glm::normalize(to) : dir;
            dir = last == 0 ? f : glm::normalize(dir + (f - dir) * 0.03f);
            at = last == 0 ? p : at + (p - at) * 0.12f;
            last = frame_number_;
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
        if (const film::Path& p = planned(); !p.empty()) {      // (a planned move: where it will be a while on, from the moment its first picture is waited for - a flight's end stands there when it is reached)
            const size_t at = size_t(std::max(int(frame_number_) - p.first, 0)), to = std::min(p.rows.size() - 1, at + 1500);
            if (const glm::vec3 there = in_chart(p.rows[to].eye); glm::distance(there, eye) > 25.0f) second = { true, there };
        }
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
        static bool put = false;      // (once, from frame 40 on: in real time the game may still be starting then)
        if (!put && frame_number_ >= 40) { put = true; player_.position = { a.x, std::max(sys<CarGroundSys>().people_ground(a.x, a.y), sample_terrain_height(a.x, a.y)) + game::Player::kHalfExtents.y + 0.05f, a.y }; player_.velocity = glm::vec3(0.0f); }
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
