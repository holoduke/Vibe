#pragma once
// A FILM CAMERA'S MOVE WORKED OUT BEFOREHAND, a row a frame (docs/systems/build-and-release.md "The trailer"): tools/video/moves.py makes the
// file from what a first run wrote down (VIBE_FILM_TRACK: where the car went), VIBE_FILM_PATH flies it. A row:
//   <frame> <eye x y z> <look x y z> <lens, degrees across> <roll, degrees> <hold 0..1> <the car's x y z in that frame>
// and, both or none, <the hour of the day> <the world's clock, seconds>: so the sun can run ahead in a flight from one place to the next, and two runs
// that show one take have the same clouds and waves where the one is cut into the other. A line "# parts <n>" before the rows: a picture of the film
// is made of n of them, each a 60th of a second / n (tools/video/one_take.py lays them over each other: what moves fast is blurred as by a shutter).
// "# own": before its first row the run's own camera is shown; "# then own": after its last one.
// `hold`: how firmly the camera is fixed to the car. A run is never the last one to the centimetre; what the car lies off its
// written-down place the camera lies off too, by that much. No engine types: tests/test_film_cam.cpp.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::film {

struct Row { glm::vec3 eye{ 0.0f }, look{ 0.0f }; float fov = 60.0f, roll = 0.0f, hold = 0.0f; glm::vec3 car{ 0.0f }; float hour = -1.0f; double clock = -1.0; };
struct Path {
    int first = 0;
    std::vector<Row> rows;      // one a frame from `first` on
    int parts = 1;
    bool own = false, then_own = false;
    bool empty() const { return rows.empty(); }
};

// Rows whose frames do not follow each other end it there (`bad` says at which line).
inline Path read_path(std::istream& in, int* bad = nullptr) {
    Path p;
    if (bad) *bad = 0;
    int n = 0;
    for (std::string l; std::getline(in, l);) {
        ++n;
        if (l.rfind("# parts ", 0) == 0) p.parts = std::clamp(std::atoi(l.c_str() + 8), 1, 32);
        if (l.rfind("# own", 0) == 0) p.own = true;
        if (l.rfind("# then own", 0) == 0) p.then_own = true;
        if (l.empty() || l[0] == '#') continue;
        std::istringstream s(l);
        int f = 0; Row r;
        s >> f >> r.eye.x >> r.eye.y >> r.eye.z >> r.look.x >> r.look.y >> r.look.z >> r.fov >> r.roll >> r.hold >> r.car.x >> r.car.y >> r.car.z;
        if (s.fail() || (!p.rows.empty() && f != p.first + int(p.rows.size()))) { if (bad) *bad = n; break; }
        if (float h = 0.0f; s >> h) { r.hour = h; if (double c = 0.0; s >> c) r.clock = c; }
        if (p.rows.empty()) p.first = f;
        p.rows.push_back(r);
    }
    return p;
}

// Whether the camera is the path's in that frame.
inline bool has(const Path& p, int frame) { return !p.empty() && !(p.own && frame < p.first) && !(p.then_own && frame >= p.first + int(p.rows.size())); }

// The camera in a frame (before the first row the first one, after the last the last); `car`: where it is now, null: there is none.
inline Row path_at(const Path& p, int frame, const glm::vec3* car) {
    Row r = p.rows[size_t(std::clamp(frame - p.first, 0, int(p.rows.size()) - 1))];
    if (car && r.hold > 0.0f) if (const glm::vec3 off = (*car - r.car) * r.hold; glm::length(off) < 60.0f) { r.eye += off; r.look += off; }
    return r;
}

// The world's clock in a frame; before the first row and after the last it goes on at the step of a frame.
inline double clock_at(const Path& p, int frame, double otherwise) {
    if (p.empty() || p.rows.front().clock < 0.0) return otherwise;
    const int i = frame - p.first, n = int(p.rows.size()); const double step = 1.0 / (60.0 * p.parts);
    return i < 0 ? std::max(0.0, p.rows.front().clock + i * step) : i >= n ? p.rows.back().clock + (i - n + 1) * step : p.rows[size_t(i)].clock;
}

}  // namespace vibe::film
