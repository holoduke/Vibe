// The front doors as solid things (engine/car_door.h), on every car the game has: its real mesh, cut as jeep_load cuts it.
#include <catch2/catch_test_macros.hpp>

#include "engine/car_door.h"
#include "engine/mesh_split.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;

namespace {
std::vector<float> nums(const std::string& t, const std::string& key) {
    std::vector<float> v;
    size_t p = t.find("\"" + key + "\"");
    if (p == std::string::npos) return v;
    p = t.find(':', p) + 1;
    const size_t e = t.find_first_of(t.find_first_not_of(" \r\n\t", p) == t.find('[', p) ? "]" : ",}", p);
    std::string s = t.substr(p, e - p);
    for (char& c : s) if (c == '[' || c == ',') c = ' ';
    std::stringstream ss(s); float f; while (ss >> f) v.push_back(f);
    return v;
}
// How far a ray along z (dir +-1) from `o` goes until it meets a triangle that faces it.
bool faced_once(const std::vector<game::MeshGroup>& gs, glm::vec3 o, glm::vec3 d, float reach) {
    for (const auto& g : gs) {
        if (g.name.find("glass") != std::string::npos) continue;
        for (size_t t = 0; t + 2 < g.mesh.idx.size(); t += 3) {
            const glm::vec3 a = g.mesh.verts[g.mesh.idx[t]].p, b = g.mesh.verts[g.mesh.idx[t + 1]].p, c = g.mesh.verts[g.mesh.idx[t + 2]].p;
            if (d.y == 0.0f && (std::min({ a.y, b.y, c.y }) > o.y || std::max({ a.y, b.y, c.y }) < o.y)) continue;      // (a level look)
            const glm::vec3 e1 = b - a, e2 = c - a, h = glm::cross(d, e2);
            const float det = glm::dot(e1, h);
            if (det < 1e-10f) continue;      // (its back, or along it)
            const glm::vec3 s = o - a, q = glm::cross(s, e1);
            const float u = glm::dot(s, h) / det, v = glm::dot(d, q) / det, k = glm::dot(e2, q) / det;
            if (u >= -1e-4f && v >= -1e-4f && u + v <= 1.0001f && k > 0.0f && k < reach) return true;
        }
    }
    return false;
}
// (a second and third look a centimetre or two beside it: a hair's seam between two triangles is not a hole)
bool faced(const std::vector<game::MeshGroup>& gs, glm::vec3 o, glm::vec3 d, float reach) {
    const glm::vec3 side = std::abs(d.x) > 0.5f ? glm::vec3(0.0f, 0.0f, 0.013f) : glm::vec3(0.004f, 0.0f, 0.0f);
    return faced_once(gs, o, d, reach) || faced_once(gs, o + side + glm::vec3(0.0f, 0.017f, 0.0f), d, reach) || faced_once(gs, o - side + glm::vec3(0.0f, 0.009f, 0.0f), d, reach);
}
}  // namespace

TEST_CASE("every hinged car door is closed all round and leaves the pillar on the car", "[car_door]") {
    int cars = 0;
    std::vector<std::string> dirs;
    for (const auto& e : std::filesystem::directory_iterator("assets")) if (std::filesystem::exists(e.path() / "car.json") && std::filesystem::exists(e.path() / "body.mesh")) dirs.push_back(e.path().generic_string());
    std::sort(dirs.begin(), dirs.end());
    for (const std::string& dir : dirs) {
        std::string js; { std::ifstream f(dir + "/car.json"); std::stringstream ss; ss << f.rdbuf(); js = ss.str(); }
        if (const auto d = nums(js, "doors"); !d.empty() && d[0] == 0.0f) continue;
        if (dir.find("/bus") != std::string::npos || dir.find("/jeep") != std::string::npos) continue;      // (no hinged doors: jeep_load)
        const auto seat = nums(js, "seat_driver");
        if (seat.size() < 3) continue;
        INFO(dir);
        auto body = game::load_mesh_groups((dir + "/body.mesh").c_str());
        car_damage::Shape s;
        s.seat = { seat[0], seat[1], seat[2] };
        s.hull_x = 0.0f;
        for (const auto& g : body) if (g.name.find("paint") != std::string::npos) for (const auto& v : g.mesh.verts) if (v.p.y < 0.75f && std::abs(v.p.z) < 1.0f) s.hull_x = std::max(s.hull_x, std::abs(v.p.x));
        const car_door::Box B = car_door::box_of(s);
        for (auto& g : body) for (float sd : { -1.0f, 1.0f }) {
            const glm::vec3 lo(sd < 0.0f ? -1e9f : B.x, B.y0, B.z0), hi(sd < 0.0f ? -B.x : 1e9f, B.y1, B.z1), m(0.05f);
            split_by_plane(g.mesh, 1, B.y0, lo - m, hi + m); split_by_plane(g.mesh, 2, B.z0, lo - m, hi + m);
            split_by_plane(g.mesh, 2, B.z1, lo - m, hi + m); split_by_plane(g.mesh, 0, sd * B.x, lo - m, hi + m);
        }
        size_t before = 0; for (const auto& g : body) before += g.mesh.idx.size() / 3;
        std::vector<game::MeshGroup> door[2];
        const auto t0 = std::chrono::steady_clock::now();
        const car_door::Report r = car_door::take(body, s, [](const std::string& n) { return n.find("glass") != std::string::npos; }, door);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        size_t after = 0; for (const auto* v : { &body, &door[0], &door[1] }) for (const auto& g : *v) after += g.mesh.idx.size() / 3;
        CHECK(after == before + size_t(r.edge[0] + r.edge[1] + r.lining[0] + r.lining[1] + r.cut[0] + r.cut[1] + r.core[0] + r.core[1]));      // (nothing lost, nothing twice)
        if (std::getenv("VIBE_TEST_PRINT"))
            std::printf("%-20s waist %.2f thick %3.0f mm edges %3d/%3d lining %3d/%3d kept %4d/%4d moved %3d/%3d, %.1f ms\n", dir.c_str(), double(r.waist[0]), double(r.thick[0]) * 1000.0,
                        r.edge[0], r.edge[1], r.lining[0], r.lining[1], r.kept[0], r.kept[1], r.moved[0], r.moved[1], ms);
        for (int sd = 0; sd < 2; ++sd) {
            INFO("side " << sd);
            REQUIRE(r.made[sd]);
            CHECK(r.thick[sd] > 0.02f);
            CHECK(r.thick[sd] < 0.31f);
            const float sg = sd == 0 ? -1.0f : 1.0f;
            // the opaque part ends at the waist
            const float top = r.waist[sd] > 0.0f ? r.waist[sd] + 0.35f : B.y1;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const auto& g : door[sd]) if (g.name.find("glass") == std::string::npos) for (uint32_t i : g.mesh.idx) { lo = glm::min(lo, g.mesh.verts[i].p); hi = glm::max(hi, g.mesh.verts[i].p); }
            CHECK(hi.y < top);
            CHECK(lo.z > B.z0 - 0.01f); CHECK(hi.z < B.z1 + 0.01f);
            // closed: into the middle of its rear edge from behind, its front edge from ahead, its lining from the seat, its skin from outside
            int bad = 0, rays = 0, met = 0, kind[5] = {};      // (door edge, opening, lining, skin; at which of them)
            const float mx = 0.5f * (r.waist[sd] > 0.0f ? std::min(r.waist[sd], hi.y) : hi.y) + 0.5f * std::max(lo.y, B.y0);
            for (float y = mx - 0.12f; y <= mx + 0.121f; y += 0.04f) {
                for (const auto& [z, d] : { std::pair{ B.z1, -1.0f }, std::pair{ B.z0, 1.0f } }) {
                    // the edge's middle here: between the furthest out and in of the made face
                    float xo = 0.0f, xi = 1e9f;
                    for (const auto& g : door[sd]) for (size_t t = 0; t + 2 < g.mesh.idx.size(); t += 3) {
                        const glm::vec3 a = g.mesh.verts[g.mesh.idx[t]].p, b = g.mesh.verts[g.mesh.idx[t + 1]].p, c = g.mesh.verts[g.mesh.idx[t + 2]].p;
                        if (std::abs(a.z - z) > 1e-4f || std::abs(b.z - z) > 1e-4f || std::abs(c.z - z) > 1e-4f) continue;
                        if (std::min({ a.y, b.y, c.y }) > y || std::max({ a.y, b.y, c.y }) < y) continue;
                        for (const glm::vec3& p : { a, b, c }) { xo = std::max(xo, p.x * sg); xi = std::min(xi, p.x * sg); }
                    }
                    if (xi > 1e8f) continue;      // (the door does not reach this height here)
                    ++rays; ++met;
                    if (!faced(door[sd], { sg * 0.5f * (xo + xi), y, z - d * 0.05f }, { 0.0f, 0.0f, d }, 0.06f)) { ++bad; ++kind[0]; }
                    // ... and the opening opposite it
                    ++rays;
                    if (!faced(body, { sg * 0.5f * (xo + xi), y, z + d * 0.05f }, { 0.0f, 0.0f, -d }, 0.06f)) { ++bad; ++kind[1]; }
                }
                for (float f = 0.15f; f < 0.9f; f += 0.1f) {
                    const float z = B.z0 + (B.z1 - B.z0) * f;
                    // (seen from one side only: a look goes through it from the other)
                    const bool in = faced(door[sd], { 0.0f, y, z }, { sg, 0.0f, 0.0f }, 2.0f), out = faced(door[sd], { sg * 2.0f, y, z }, { -sg, 0.0f, 0.0f }, 2.0f);
                    if (!in && !out) continue;
                    ++rays; ++met;
                    if ((!in || !out) && std::getenv("VIBE_TEST_PRINT")) std::printf("   side %d y %.2f z %.2f %s\n", sd, double(y), double(z), in ? "skin" : "lining");
                    if (!in) { ++bad; ++kind[2]; }
                    if (!out) { ++bad; ++kind[3]; }
                }
            }
            // ... and no slit in it: from the seat, every centimetre, where the skin or the lining is met just beside it
            // (a hole has the door on all four sides of it: a slanting top, a wheel's arch are its outline)
            const auto above_below = [](const auto& hit) {
                bool up = false, down = false;
                for (float dy = 0.03f; dy < 0.13f; dy += 0.03f) { up = up || hit(dy); down = down || hit(-dy); }
                return up && down;
            };
            int slits = 0, looks = 0;
            for (float y = std::max(lo.y, B.y0) + 0.04f; y < (r.waist[sd] > 0.0f ? std::min(r.waist[sd], hi.y) : hi.y) - 0.04f; y += 0.02f) for (float z = B.z0 + 0.03f; z < B.z1 - 0.03f; z += 0.01f) {
                ++looks;
                if (!faced(door[sd], { 0.0f, y, z }, { sg, 0.0f, 0.0f }, 2.0f) && faced(door[sd], { 0.0f, y, z - 0.03f }, { sg, 0.0f, 0.0f }, 2.0f) &&
                    faced(door[sd], { 0.0f, y, z + 0.03f }, { sg, 0.0f, 0.0f }, 2.0f) && above_below([&](float dy) { return faced_once(door[sd], { 0.0f, y + dy, z }, { sg, 0.0f, 0.0f }, 2.0f); })) { ++slits; if (std::getenv("VIBE_TEST_PRINT")) std::printf("   slit side %d y %.2f z %.2f (box %.2f..%.2f)\n", sd, double(y), double(z), double(B.z0), double(B.z1)); }
            }
            if (std::getenv("VIBE_TEST_PRINT")) std::printf("   side %d slits %d of %d\n", sd, slits, looks);
            CHECK(slits == 0);
            // ... nor looked at slanting, from over the seat and from ahead and behind it (the photo's way), where it is met just beside
            int slant = 0, seen = 0;
            for (const glm::vec3& eye : { glm::vec3(0.0f, 1.5f, B.z1 + 0.5f), glm::vec3(0.0f, 1.5f, B.z0 - 0.3f), glm::vec3(0.0f, 1.4f, 0.5f * (B.z0 + B.z1)) })
                for (float y = std::max(lo.y, B.y0) + 0.10f; y < mx + 0.121f; y += 0.03f) for (float z = B.z0 + 0.10f; z < B.z1 - 0.10f; z += 0.015f) {
                    const auto look = [&](float dy, float dz) { return faced_once(door[sd], eye, glm::normalize(glm::vec3(sg * (B.x + 0.1f), y + dy, z + dz) - eye), 4.0f); };
                    if (const float out = std::max(std::abs(lo.x), std::abs(hi.x)); eye.y + (y - eye.y) * out / (B.x + 0.1f) < std::max(lo.y, B.y0) + 0.06f) continue;      // (on past the skin: under the door)
                    ++seen;
                    if (!look(0.0f, 0.0f) && !look(0.003f, 0.003f) && look(0.0f, 0.04f) && look(0.0f, -0.04f) && above_below([&](float dy) { return look(dy, 0.0f); })) { ++slant; if (std::getenv("VIBE_TEST_PRINT")) std::printf("   slant side %d from (%.2f, %.2f) y %.2f z %.2f (y %.2f..%.2f z %.2f..%.2f)\n", sd, double(eye.y), double(eye.z), double(y), double(z), double(lo.y), double(hi.y), double(B.z0), double(B.z1)); }
                }
            if (std::getenv("VIBE_TEST_PRINT")) std::printf("   side %d slanting %d of %d\n", sd, slant, seen);
            CHECK(slant <= 2);      // (a look or two along a slanting top edge: the lorries)
            INFO(bad << " of " << rays << " looks went through: door edge " << kind[0] << ", opening " << kind[1] << ", lining " << kind[2] << ", skin " << kind[3]);
            CHECK(met >= 25);
            CHECK(bad <= rays / 25);
        }
        ++cars;
    }
    CHECK(cars >= 20);
}
