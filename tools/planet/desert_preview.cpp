// Where the planet's deserts are and what their ground looks like from above, drawn on the processor: to work on
// shaders/climate.glsl without starting the game.
//   cl /O2 /arch:AVX2 /EHsc /std:c++20 /I shaders /I src /I <glm> tools/planet/desert_preview.cpp src/engine/globe.cpp /Fe:desert_preview.exe
//   desert_preview.exe map <out.ppm> <pixels wide>                      the whole planet: longitude across, sine of the latitude up; prints good places
//   desert_preview.exe ground <out.ppm> <pixels> <m across> <lon> <lat>  a piece of ground from above, lit from the west (degrees)
//   desert_preview.exe spot <lon> <lat> <m east> <m south>               that place in home coordinates (for assets/sites/index.txt), what it is like
//   desert_preview.exe line <km east> <km south> <m> <step>              the heights along a line east and one south from there (* steeper than sand lies)
#include "engine/climate.h"
#include "engine/globe.h"
#include "engine/terrain_noise.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
using namespace glm;

namespace g = vibe::globe;
namespace c = vibe::climate;
static constexpr float kWl = 20.9f;
static float ss(float a, float b, float x) { float t = clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
// The land within 1800 - 3200 km of home goes by the flat map: terrain.cpp wm::noise .. wm::ranges, copied - keep them alike.
namespace wm {
using namespace vibe;
using vibe::terrain_noise::rm_noised;
using vibe::terrain_noise::rm_rotate;
inline float noise(glm::vec2 p) { glm::vec2 d; return rm_noised(p, d); }
inline float sstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float fbm(glm::vec2 p) {
    float s = 0.0f, a = 0.5f;
    for (int i = 0; i < 5; ++i) {
        s += a * noise(p);
        p = rm_rotate(p) * 2.03f + glm::vec2(17.1f);
        a *= 0.5f;
    }
    return s / 0.96875f;
}
inline float fbm3(glm::vec2 p) {
    return (0.5f * noise(p) + 0.25f * noise(rm_rotate(p) * 2.03f + glm::vec2(17.1f)) +
            0.125f * noise(p * 4.1f - glm::vec2(9.4f))) / 0.875f;
}
inline float continent(glm::vec2 mk) {
    glm::vec2 q = mk * 0.00042f;
    glm::vec2 bend = glm::vec2(noise(q * 2.3f + glm::vec2(5.2f)), noise(q * 2.3f + glm::vec2(91.7f))) - glm::vec2(0.5f);
    float v = fbm(q + bend * 0.55f + glm::vec2(21.3f)) - 0.5f;
    glm::vec2 wq = mk + (glm::vec2(fbm3(mk * 0.013f + glm::vec2(3.3f)), fbm3(mk * 0.013f + glm::vec2(47.9f))) - glm::vec2(0.5f)) *
                            glm::mix(3.0f, 60.0f, sstep(4.0f, 90.0f, glm::length(mk)));
    v += 0.20f * (1.0f - sstep(250.0f, 1600.0f, glm::length(wq - glm::vec2(-600.0f, 0.0f))));
    float dh = glm::length(mk);
    glm::vec2 wq2 = wq + (glm::vec2(fbm3(mk * 0.0035f + glm::vec2(13.1f)), fbm3(mk * 0.0035f + glm::vec2(71.4f))) - glm::vec2(0.56f, 0.5f)) *
                             (glm::mix(170.0f, 520.0f, sstep(60.0f, 420.0f, dh)) * sstep(15.0f, 250.0f, dh));
    if (dh > 45.0f)
        wq2 += (glm::vec2(fbm3(mk * 0.0125f + glm::vec2(27.3f)), fbm3(mk * 0.0125f + glm::vec2(83.1f))) - glm::vec2(0.56f, 0.5f)) * (330.0f * sstep(45.0f, 260.0f, dh));
    const float capes = sstep(7.5f, 20.0f, dh) * (1.0f - sstep(400.0f, 700.0f, dh));
    if (capes > 0.0f)
        wq2.x += ((noise(mk * 0.052f + glm::vec2(17.9f)) - 0.62f) * glm::mix(17.0f, 46.0f, sstep(50.0f, 160.0f, dh)) +
                  (noise(mk * 0.17f + glm::vec2(40.3f)) - 0.5f) * 8.0f + (noise(mk * 0.43f + glm::vec2(9.6f)) - 0.5f) * 2.5f) * capes;
    v = glm::mix(v, std::max(v, 0.16f), 1.0f - sstep(5.0f, 25.0f, dh));
    wq2.x += ((noise(mk * 0.9f + glm::vec2(31.7f)) - 0.5f) * 0.9f + (noise(mk * 2.7f + glm::vec2(5.1f)) - 0.5f) * 0.35f) * (1.0f - sstep(8.0f, 40.0f, dh));
    float rim = glm::mix(1.5f, 45.0f, sstep(10.0f, 300.0f, dh));
    v -= 0.46f * (1.0f - sstep(327.0f - rim, 327.0f + rim, glm::length(wq2 - glm::vec2(329.2f, 0.0f))));
    const float far_ = sstep(20.0f, 120.0f, dh);
    v = glm::mix(v, globe::crisp(v), far_);
    if (v < 0.0f && far_ > 0.0f)
        v = glm::mix(v, std::max(v, -0.015f), far_ * sstep(0.54f, 0.76f, 0.7f * noise(mk * 0.0046f + glm::vec2(52.7f)) + 0.3f * noise(mk * 0.017f + glm::vec2(11.9f))));
    if (std::abs(v) > 0.37f + 0.05f * far_) return v;
    v += (fbm(mk * 0.011f + glm::vec2(8.9f)) - 0.5f) * (far_ > 0.0f ? glm::mix(0.16f, 0.20f + 0.36f * noise(mk * 0.0017f + glm::vec2(3.7f)), far_) : 0.16f);
    v += (fbm3(mk * 0.35f + glm::vec2(61.0f)) - 0.5f) * 0.05f;
    return v;
}
inline float ranges(glm::vec2 mk) {
    return sstep(0.60f, 0.78f, noise(mk * 0.08f + glm::vec2(7.3f)) * 0.65f + noise(mk * 0.21f + glm::vec2(3.1f)) * 0.35f);
}

inline float w_far(const dvec3& G) { return sstep(1800.0f, 3200.0f, float(length(g::home_az(G)) * .001)); }
inline float land(const dvec3& G) { const float w = w_far(G); return w <= 0.0f ? continent(vec2(g::home_az(G) * .001)) : w >= 1.0f ? g::continent3(G) : mix(continent(vec2(g::home_az(G) * .001)), g::continent3(G), w); }
inline float rng(const dvec3& G) { const float w = w_far(G); return w <= 0.0f ? ranges(vec2(g::home_az(G) * .001)) : w >= 1.0f ? g::ranges3(G) : mix(ranges(vec2(g::home_az(G) * .001)), g::ranges3(G), w); }
}  // namespace wm
// (terrain.cpp wm::height_core)
static float core(float h, float a, float rng, float v) {
    float hl = 30.f + (h - 30.f) * mix(.42f, 1.12f, rng);
    hl = mix(kWl + .7f + std::max(hl - 24.f, 0.f) * .5f, hl, ss(0.f, .03f, v));
    hl += 9.f * ss(0.f, .05f, v) * (1.f - ss(.05f, .25f, v));
    float bed = kWl - 1.5f - 7.f * a - 14.f * (1.f - ss(-.012f, 0.f, v)) - 45.f * (1.f - ss(-.09f, -.01f, v));
    return mix(bed, hl, ss(-.012f, .012f, v));
}
static dvec3 at(double lon, double lat) { double s = std::sin(lat), k = std::cos(lat); return dvec3(k * std::sin(lon), k * std::cos(lon), s); }
static float height(const dvec3& G, c::Here* out = nullptr) {
    const float v = wm::land(G);
    const c::Here H = c::at(G, v);
    if (out) *out = H;
    const float a = g::shape3(G * g::kR, c::octaves(12.f, H));
    return c::ground(core(a * 120.f, a, wm::rng(G), v), H, G, kWl);
}
template <class F> static void rows(int n, F f) {
    std::vector<std::thread> T;
    for (int t = 0; t < 12; ++t) T.emplace_back([&, t] { for (int y = t; y < n; y += 12) f(y); });
    for (auto& t : T) t.join();
}
static void save(const char* f, int w, int h, const std::vector<unsigned char>& p) {
    FILE* o = fopen(f, "wb"); fprintf(o, "P6\n%d %d\n255\n", w, h); fwrite(p.data(), 1, p.size(), o); fclose(o);
}
int main(int n, char** v) {
    const double D = pi<double>() / 180.0;
    if (n > 3 && !strcmp(v[1], "map")) {
        const int w = atoi(v[3]), h = w / 2;
        std::vector<unsigned char> px(size_t(w) * h * 3);
        std::vector<vec4> f(size_t(w) * h);
        rows(h, [&](int y) { for (int x = 0; x < w; ++x) {
            const double lon = (double(x) + .5) / w * 2.0 * pi<double>() - pi<double>(), sn = 1.0 - 2.0 * (double(y) + .5) / h;
            const dvec3 G = at(lon, std::asin(-sn));
            const float land = wm::land(G);
            const c::Here H = c::at(G, land);
            f[size_t(y) * w + x] = vec4(land, H.dry, H.kinds.x, H.kinds.y);
            vec3 col(.02f, .06f, .14f);
            if (land > 0.f) {
                col = mix(vec3(.05f, .16f, .05f), vec3(.30f, .36f, .14f), ss(.2f, .4f, H.dry));
                col = mix(col, vec3(.62f, .52f, .26f), ss(.4f, .66f, H.dry));
                col = mix(col, vec3(.66f, .36f, .20f), H.kinds.z);
                col = mix(col, vec3(.95f, .82f, .52f), H.kinds.x);
            }
            for (int k = 0; k < 3; ++k) px[(size_t(y) * w + x) * 3 + k] = (unsigned char)(255.f * pow(clamp(col[k], 0.f, 1.f), 1.f / 1.6f));
        } });
        save(v[2], w, h, px);
        double all = 0, dry = 0, sand = 0, rock = 0;
        for (const vec4& e : f) if (e.x > 0.f) { all += 1; dry += e.y > .68f; sand += e.z > .5f; rock += e.w > .5f; }
        printf("of the land: dry %.1f %%, sand %.1f %%, rock %.1f %%\n", 100 * dry / all, 100 * sand / all, 100 * rock / all);
        // The deserts nearest home with sand and rock both near by.
        struct P { double d, lon, lat; float s, r; };
        std::vector<P> best;
        for (int y = 4; y < h - 4; ++y) for (int x = 4; x < w - 4; ++x) {
            const vec4 e = f[size_t(y) * w + x];
            if (e.x < .06f || e.z < .5f || e.z > .97f) continue;
            float r = 0;
            for (int j = -3; j <= 3; ++j) for (int i = -3; i <= 3; ++i) r = std::max(r, f[size_t(y + j) * w + x + i].w);
            const double lon = (double(x) + .5) / w * 360.0 - 180.0, lat = std::asin(2.0 * (double(y) + .5) / h - 1.0) / D;
            best.push_back({ g::ground_distance(dvec3(0, 1, 0), at(lon * D, lat * D)) * .001, lon, lat, e.z, r });
        }
        std::sort(best.begin(), best.end(), [](const P& a, const P& b) { return a.d < b.d; });
        double last = 0;
        int shown = 0;
        for (const P& p : best) if (p.d > last + 60.0 && shown++ < 14) { last = p.d; const dvec2 hz = g::home_az(at(p.lon * D, p.lat * D)); printf("%6.0f km from home: lon %.2f lat %.2f (%.1f km east, %.1f km south) sand %.2f rock near %.2f\n", p.d, p.lon, p.lat, hz.x * .001, hz.y * .001, p.s, p.r); }
        return 0;
    }
    if (n > 6 && !strcmp(v[1], "ground")) {
        const int w = atoi(v[3]);
        const double across = atof(v[4]), lon = atof(v[5]) * D, lat = atof(v[6]) * D, px_m = across / w;
        g::Chart home;
        const dvec2 hz = g::home_az(at(lon, lat));
        const g::Chart C = g::far_chart(g::frame_at(home, hz.x, hz.y));
        std::vector<float> H(size_t(w) * w);
        std::vector<c::Here> K(size_t(w) * w);
        rows(w, [&](int y) { for (int x = 0; x < w; ++x) H[size_t(y) * w + x] = height(g::to_planet(C, C.org.x + (x - w * .5) * px_m, C.org.y + (y - w * .5) * px_m), &K[size_t(y) * w + x]); });
        std::vector<unsigned char> px(size_t(w) * w * 3);
        float lo = 1e9f, hi = -1e9f, steep = 0.f;
        int over = 0;      // (steeper than sand lies: 37 degrees)
        for (int y = 0; y < w; ++y) for (int x = 0; x < w; ++x) {
            const int x1 = std::min(x + 1, w - 1), y1 = std::min(y + 1, w - 1);
            const float h = H[size_t(y) * w + x], dx = (H[size_t(y) * w + x1] - h) / float(px_m), dz = (H[size_t(y1) * w + x] - h) / float(px_m);
            lo = std::min(lo, h); hi = std::max(hi, h); steep = std::max(steep, length(vec2(dx, dz))); over += length(vec2(dx, dz)) > .7536f;
            const vec3 nn = normalize(vec3(-dx, 1.f, -dz));
            const c::Here& k = K[size_t(y) * w + x];
            vec3 col = mix(vec3(.17f, .20f, .09f), vec3(.40f, .28f, .17f), k.kinds.z);
            col = mix(col, vec3(.44f, .20f, .10f) * mix(.75f, 1.1f, ss(.6f, .95f, nn.y)), k.kinds.y);
            col = mix(col, vec3(.70f, .52f, .30f), k.kinds.x);
            if (h < kWl) col = vec3(.03f, .10f, .13f);
            const float L = std::max(dot(nn, normalize(vec3(-.72f, .52f, -.35f))), 0.f) * 1.5f + .28f;
            for (int i = 0; i < 3; ++i) px[(size_t(y) * w + x) * 3 + i] = (unsigned char)(255.f * pow(clamp(col[i] * L, 0.f, 1.f), 1.f / 2.2f));
        }
        save(v[2], w, w, px);
        printf("heights %.1f .. %.1f m, steepest %.0f degrees, %.3f %% over 37\n", lo, hi, std::atan(steep) / D, 100.0 * over / (double(w) * w));
        return 0;
    }
    if (n > 5 && !strcmp(v[1], "spot")) {
        g::Chart home;
        const dvec2 hz = g::home_az(at(atof(v[2]) * D, atof(v[3]) * D));
        const g::Chart C = g::far_chart(g::frame_at(home, hz.x, hz.y));
        const dvec3 G = g::to_planet(C, C.org.x + atof(v[4]), C.org.y + atof(v[5]));
        const dvec2 p = g::home_az(G);
        c::Here k;
        const float h = height(G, &k);
        printf("%.3f km east, %.3f km south: height %.1f, dry %.3f, sand %.2f rock %.2f desert %.2f\n", p.x * .001, p.y * .001, h, k.dry, k.kinds.x, k.kinds.y, k.kinds.z);
        return 0;
    }
    if (n > 5 && !strcmp(v[1], "line")) {
        const g::Chart C = g::near_chart(g::Chart{}, atof(v[2]) * 1000.0, atof(v[3]) * 1000.0);
        const dvec2 p = g::to_chart(C, g::to_planet(g::Chart{}, atof(v[2]) * 1000.0, atof(v[3]) * 1000.0));
        const double len = atof(v[4]), step = atof(v[5]);
        for (int axis = 0; axis < 2; ++axis) {
            printf("%s:", axis ? "south" : "east");
            float last = 0.f;
            for (double s = 0.0; s <= len; s += step) {
                const dvec3 G = g::to_planet(C, p.x + (axis ? 0.0 : s), p.y + (axis ? s : 0.0));
                c::Here k;
                const float h = height(G, &k);
                printf(" %.4f%s", h, s > 0.0 && std::abs(h - last) > .75f * step ? "*" : "");
                last = h;
            }
            printf("\n");
        }
        return 0;
    }
    return 1;
}
