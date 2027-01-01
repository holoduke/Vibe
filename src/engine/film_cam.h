#pragma once
// THE FILM CAMERA (docs/systems/build-and-release.md "The trailer"): shots written as a few keys - where the eye is, what it
// looks at, its lens - and flown through as one move: the eye and the point it looks at each go along a smooth curve at an
// even pace, eased in and out. No engine types: tests/test_film_cam.cpp. Who uses it: vk_engine/film_view.cpp.
//
//   VIBE_FILM_CAM="<shot>;<shot>..."   shot = <from frame>:<seconds>:<mode><options>:<key>/<key>/...
//     key      ex,ey,ez,lx,ly,lz[,fov]     (fov: degrees across; left out: the key's before it, 0 the game's own)
//     mode w   the numbers are places of the world
//          g   the same, the heights over the ground there
//          p   round the player: right, up from the feet, ahead - of the way he walks
//          c   the same round the nearest police car that drives with its siren on (VIBE_TEST_SIREN=1: they all do); n<k>: the k-th nearest that stands
//          r   the same round the first of the nearest soldiers on the run (VIBE_TEST_SQUAD=1: twelve in one column)
//          j   the same round one of the charter's aircraft (VIBE_TEST_CHARTER says which)
//          f   the same round one of the armed people who fight the player, ahead: toward the player; n<k>: the k-th nearest to him when it begins
//     options  e<0..1> how much the move is eased (0.5)   s<cm> how far a hand-held camera sways (0)
//   A shot stands at its last key until the next one begins.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace vibe::film {

struct Key { glm::vec3 eye{ 0.0f }, look{ 0.0f }; float fov = 0.0f; };
struct Shot {
    float from = 0.0f, secs = 1.0f, ease = 0.5f, sway = 0.0f;
    char mode = 'w';
    int  nth = 0;
    std::vector<Key> keys;
    std::vector<float> at;      // each key's place along the move, 0 .. 1 (by how far the camera travels and turns between them)
};

inline bool finish(Shot& s) {
    if (s.keys.empty() || !(s.secs > 0.0f)) return false;
    s.at.assign(s.keys.size(), 0.0f);
    for (size_t i = 1; i < s.keys.size(); ++i) {
        const Key &a = s.keys[i - 1], &b = s.keys[i];
        s.at[i] = s.at[i - 1] + std::max(glm::distance(a.eye, b.eye) + 0.35f * glm::distance(a.look, b.look), 1e-3f);
    }
    if (s.at.back() > 0.0f) for (float& v : s.at) v /= s.at.back();
    return true;
}

// The shots of a text, in order; one that cannot be read is left out and counted in `bad`.
inline std::vector<Shot> parse(const char* text, int* bad = nullptr) {
    std::vector<Shot> out;
    if (bad) *bad = 0;
    const std::string all = text ? text : "";
    for (size_t p = 0; p < all.size();) {
        const size_t e = std::min(all.find(';', p), all.size());
        const std::string one = all.substr(p, e - p);
        p = e + 1;
        if (one.empty()) continue;
        Shot s;
        bool ok = false;
        const size_t c1 = one.find(':'), c2 = c1 == std::string::npos ? c1 : one.find(':', c1 + 1), c3 = c2 == std::string::npos ? c2 : one.find(':', c2 + 1);
        if (c3 != std::string::npos && c2 + 1 < c3) {
            s.from = std::strtof(one.c_str(), nullptr);
            s.secs = std::strtof(one.c_str() + c1 + 1, nullptr);
            const std::string m = one.substr(c2 + 1, c3 - c2 - 1);
            s.mode = m[0];
            for (size_t i = 1; i < m.size(); ++i) {
                if (m[i] == 'e') s.ease = std::clamp(std::strtof(m.c_str() + i + 1, nullptr), 0.0f, 1.0f);
                if (m[i] == 'n') s.nth = std::atoi(m.c_str() + i + 1);
                if (m[i] == 's') s.sway = std::max(std::strtof(m.c_str() + i + 1, nullptr), 0.0f) * 0.01f;
            }
            ok = s.mode == 'w' || s.mode == 'g' || s.mode == 'p' || s.mode == 'c' || s.mode == 'r' || s.mode == 'j' || s.mode == 'f';
            for (size_t k = c3 + 1; ok && k <= one.size();) {
                const size_t ke = std::min(one.find('/', k), one.size());
                float v[7] = {}; int n = 0;
                for (const char* q = one.c_str() + k; n < 7;) {
                    char* end = nullptr;
                    v[n] = std::strtof(q, &end);
                    if (end == q) break;
                    ++n;
                    if (*end != ',') break;
                    q = end + 1;
                }
                ok = n >= 6;
                if (ok) s.keys.push_back({ { v[0], v[1], v[2] }, { v[3], v[4], v[5] }, n == 7 ? v[6] : s.keys.empty() ? 0.0f : s.keys.back().fov });
                k = ke + 1;
            }
            ok = ok && finish(s);
        }
        if (ok) out.push_back(std::move(s)); else if (bad) ++*bad;
    }
    return out;
}

// The shot on at a frame: the last that has begun (before the first: the first, at its start). -1: none.
inline int shot_at(const std::vector<Shot>& s, float frame) {
    int k = s.empty() ? -1 : 0;
    for (size_t i = 1; i < s.size(); ++i) if (frame >= s[i].from) k = int(i);
    return k;
}

// A curve through the values v at the places t, at place x (a cubic with the slopes of the neighbours: no corner at a key).
template <class V, class Get>
V curve(const std::vector<float>& t, float x, Get v) {
    const int n = int(t.size());
    if (n == 1) return v(0);
    int i = 0;
    while (i + 2 < n && x >= t[size_t(i) + 1]) ++i;
    const float h = std::max(t[size_t(i) + 1] - t[size_t(i)], 1e-6f), u = std::clamp((x - t[size_t(i)]) / h, 0.0f, 1.0f);
    auto slope = [&](int k) { const int a = std::max(k - 1, 0), b = std::min(k + 1, n - 1); return (v(b) - v(a)) * (1.0f / std::max(t[size_t(b)] - t[size_t(a)], 1e-6f)); };
    const V p0 = v(i), p1 = v(i + 1), m0 = slope(i) * h, m1 = slope(i + 1) * h;
    const float u2 = u * u, u3 = u2 * u;
    return p0 * (2.0f * u3 - 3.0f * u2 + 1.0f) + m0 * (u3 - 2.0f * u2 + u) + p1 * (3.0f * u2 - 2.0f * u3) + m1 * (u3 - u2);
}

inline Key sample(const Shot& s, float frame) {
    const float sec = std::max(frame - s.from, 0.0f) / 60.0f;
    float k = std::clamp(sec / s.secs, 0.0f, 1.0f);
    k += (k * k * (3.0f - 2.0f * k) - k) * s.ease;
    Key r;
    r.eye = curve<glm::vec3>(s.at, k, [&](int i) { return s.keys[size_t(i)].eye; });
    r.look = curve<glm::vec3>(s.at, k, [&](int i) { return s.keys[size_t(i)].look; });
    r.fov = curve<float>(s.at, k, [&](int i) { return s.keys[size_t(i)].fov; });
    if (s.sway > 0.0f) {      // (a hand's slow drift: a few waves that never fall together; the aim moves with its distance)
        const float d = glm::distance(r.eye, r.look);
        auto w = [&](float a, float b, float c) { return 0.55f * std::sin(sec * a + c) + 0.30f * std::sin(sec * b + 2.1f * c) + 0.15f * std::sin(sec * 6.3f + 4.0f * c); };
        r.eye += s.sway * glm::vec3(w(1.3f, 2.9f, 0.4f), 0.7f * w(1.7f, 3.4f, 1.9f), w(1.1f, 2.6f, 3.1f));
        r.look += s.sway * std::min(0.12f * d, 1.0f) * glm::vec3(w(1.5f, 3.1f, 5.2f), 0.8f * w(1.2f, 2.8f, 0.9f), w(1.6f, 3.3f, 2.7f));
    }
    return r;
}

// WALKING BY SCRIPT: VIBE_FILM_WALK="<frame>:<walk | run | 0..1>:<x>,<z>/<x>,<z>/...": from that frame on through those places
// (he stands at the first of them until then).
struct Walk {
    int from = 0; float push = 0.45f; bool run = false;
    std::vector<glm::vec2> to;
    size_t next = 0;
};
inline Walk parse_walk(const char* t) {
    Walk w;
    if (!t) return w;
    w.from = std::atoi(t);
    const char* c = std::strchr(t, ':');
    if (!c) return w;
    if (!std::strncmp(c + 1, "run", 3)) { w.run = true; w.push = 1.0f; }
    else if (std::strncmp(c + 1, "walk", 4)) w.push = std::clamp(std::strtof(c + 1, nullptr), 0.05f, 1.0f);
    for (c = std::strchr(c + 1, ':'); c; c = std::strchr(c, '/')) {
        char* e = nullptr;
        const float x = std::strtof(++c, &e);
        if (*e != ',') break;
        w.to.push_back({ x, std::strtof(e + 1, nullptr) });
    }
    return w;
}
// The way to go from p (world x z, yaw 0 to -z): toward a point 2.5 m further along the line. False: arrived.
inline bool steer(Walk& w, glm::vec2 p, float& yaw) {
    while (w.next < w.to.size() && glm::distance(p, w.to[w.next]) < (w.next + 1 < w.to.size() ? 2.5f : 0.6f)) ++w.next;
    if (w.next >= w.to.size()) return false;
    const glm::vec2 d = w.to[w.next] - p;
    yaw = std::atan2(d.x, -d.y);
    return true;
}

}  // namespace vibe::film
