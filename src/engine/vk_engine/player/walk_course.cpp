// The walker's test course (player/walk_course.h).
#include "engine/vk_engine/player/walk_course.h"
#include "engine/log.h"
#include "engine/window.h"
#include "game/player.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace vibe::walk_course {
namespace {
struct Case { std::string name, keys, orbit; glm::vec3 at{0.0f}; bool ground = false; float yaw = 0.0f, wait = 1.0f, secs = 2.0f; int every = 0; };
struct Course {
    int from = -1, i = -1, start = 0;
    std::vector<Case> cases;
    std::string table = "build/trshot/course.tsv";
    FILE* out = nullptr;
    float s = 0.0f;          // seconds into the case's keys (< 0: waiting)
    bool running = false;
};
Course& course() {
    static Course c = [] {
        Course r;
        const char* e = std::getenv("VIBE_TEST_COURSE");      // VIBE_TEST_COURSE=<frame>,<file>[,<table>]: the walker's test course - places and keys from a file, a table of every frame, pictures (player/walk_course.h)
        if (!e) return r;
        std::stringstream arg(e);
        std::string f, file, table;
        std::getline(arg, f, ','); std::getline(arg, file, ','); std::getline(arg, table, ',');
        if (!table.empty()) r.table = table;
        std::ifstream in(file);
        std::string line;
        glm::vec3 origin(0.0f);
        while (std::getline(in, line)) {
            std::stringstream l(line);
            std::string kind;
            if (!(l >> kind) || kind[0] == '#') continue;
            if (kind == "origin") { l >> origin.x >> origin.y >> origin.z; continue; }
            Case c;
            std::string y;
            if (kind != "case" || !(l >> c.name >> c.at.x >> y >> c.at.z >> c.yaw >> c.keys >> c.wait >> c.secs)) { log::warnf("[course] not understood: %s", line.c_str()); continue; }
            c.ground = y == "g";
            c.at.y = c.ground ? -origin.y : float(std::atof(y.c_str()));
            c.at += origin;
            l >> c.orbit >> c.every;
            r.cases.push_back(c);
        }
        r.from = std::atoi(f.c_str());
        log::infof("[course] %zu cases from %s", r.cases.size(), file.c_str());
        return r;
    }();
    return c;
}
}  // namespace

bool on() { return course().from >= 0 && !course().cases.empty(); }

bool keys(InputFrame& in, game::Player& p, uint64_t frame, std::string& orbit, std::string& shot, float (*ground)(void*, float, float), void* user) {
    Course& C = course();
    if (!on() || int(frame) < C.from) return false;
    bool moved = false;
    if (C.i < 0 || (C.i < int(C.cases.size()) && int(frame) - C.start >= int((C.cases[size_t(C.i)].wait + C.cases[size_t(C.i)].secs) * 60.0f))) {
        ++C.i;
        C.start = int(frame);
        if (C.i < int(C.cases.size())) {
            const Case& c = C.cases[size_t(C.i)];
            p.position = c.at + glm::vec3(0.0f, (c.ground ? ground(user, c.at.x, c.at.z) : 0.0f) + game::Player::kHalfExtents.y + 0.02f, 0.0f);
            p.velocity = glm::vec3(0.0f);
            p.yaw = glm::radians(c.yaw);
            p.pitch = -0.12f;
            p.vault = {};
            p.traversal = {};
            moved = true;
            log::infof("[course] %s at frame %llu", c.name.c_str(), static_cast<unsigned long long>(frame));
        }
    }
    in.fwd = in.back = in.left = in.right = in.sprint = in.crawl = in.jump = false;
    in.move_x = in.move_y = 0.0f;
    in.mouse_dx = in.mouse_dy = 0.0;
    C.running = C.i < int(C.cases.size());
    if (!C.running) { if (C.out) { std::fclose(C.out); C.out = nullptr; log::infof("[course] done at frame %llu", static_cast<unsigned long long>(frame)); } return moved; }
    const Case& c = C.cases[size_t(C.i)];
    C.s = float(int(frame) - C.start) / 60.0f - c.wait;
    orbit = c.orbit == "-" ? std::string() : c.orbit;
    if (C.s < 0.0f) return moved;
    for (const char* k = c.keys.c_str(); *k; ++k) {
        if (*k == 'f') in.fwd = true;
        if (*k == 'b') in.back = true;
        if (*k == 'l') in.left = true;
        if (*k == 'r') in.right = true;
        if (*k == 's') in.sprint = true;
        if (*k == 'c') in.crawl = true;
        if (*k == 'w') in.move_y = 0.45f;
        if (*k == 't') { char* e = nullptr; const float rate = std::strtof(k + 1, &e); p.yaw += glm::radians(rate) / 60.0f; if (e > k + 1) k = e - 1; }
        if (*k == 'j') { char* e = nullptr; const float at = std::strtof(k + 1, &e); if (C.s >= at && C.s < at + 0.1f) in.jump = true; if (e > k + 1) k = e - 1; }
    }
    if (const int n = int(frame) - C.start - int(c.wait * 60.0f); c.every > 0 && n % c.every == 0) {
        char b[256];
        std::snprintf(b, sizeof(b), "%s_%s_%03d.png", C.table.substr(0, C.table.rfind('.')).c_str(), c.name.c_str(), n);
        shot = b;
    }
    return moved;
}

void after(const game::Player& p, const Drawn& d) {
    Course& C = course();
    if (!on() || !C.running || C.i < 0) return;
    if (!C.out) {
        C.out = std::fopen(C.table.c_str(), "w");
        if (!C.out) return;
        std::fprintf(C.out, "case\ts\tx\tfeet\tz\tspeed\tvy\tground\tvault\ttrav\teye\thipx\thipy\thipz\tlax\tlay\tlaz\trax\tray\traz\tlhx\tlhy\tlhz\trhx\trhy\trhz\tclip\tmb\tmodel\twater\n");
    }
    const float feet = p.position.y - game::Player::kHalfExtents.y;
    std::fprintf(C.out, "%s\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%d\t%d\t%d\t%.3f", C.cases[size_t(C.i)].name.c_str(), double(C.s), double(p.position.x), double(feet), double(p.position.z),
                 double(glm::length(glm::vec2(p.velocity.x, p.velocity.z))), double(p.velocity.y), int(p.on_ground), int(p.vault.active), int(p.traversal.pose().move), double(p.eye_position().y));
    for (const glm::vec3& v : { d.hips, d.ankle[0], d.ankle[1], d.hand[0], d.hand[1] }) std::fprintf(C.out, "\t%.3f\t%.3f\t%.3f", double(v.x), double(v.y), double(v.z));
    std::fprintf(C.out, "\t%s\t%d\t%d\t%.3f\n", d.clip, d.mb_state, int(d.mb_model), double(d.water));
}

}  // namespace vibe::walk_course
