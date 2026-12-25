// Draws shaders/falling_water.glsl on a plain curtain without the game or the graphics card (it is compiled here as C++).
// cl /std:c++20 /O2 /EHsc /I build_<name>\_deps\glm-src (or where glm lies) tools\water\fall_preview.cpp ; fall_preview out.ppm [drop] [width]
#include <glm/glm.hpp>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace glm;
namespace gl {
#include "fall_preview_shader.inl"
}
int main(int n, char** a) {
    const float drop = n > 2 ? float(atof(a[2])) : 5.f, wide = n > 3 ? float(atof(a[3])) : 12.f;
    const int W = 640, H = int(640 * (drop + 1.f) / (wide + 2.f)), K = 3;      // (three moments, 0.12 s apart)
    std::vector<unsigned char> px(size_t(W * H * K * 3));
    for (int k = 0; k < K; ++k) for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const float s = (wide + 2.f) / W, lat = x * s - 1.f, down = y * s, now = 40.f + .12f * k;
        const vec3 rock = vec3(.075f, .068f, .06f) * (.6f + .8f * gl::fw_n(vec2(lat * 1.9f, down * 2.3f)));
        vec3 col = rock;
        if (down < drop) {
            const float t = sqrt(2.f * down / 9.81f), v = 1.5f + 9.81f * t;
            const gl::FallWater F = gl::fall_water(lat, t, now, v, s);
            const float flow = gl::fall_flow(lat, 1.f, now), d = min(lat, wide - lat);
            const vec2 L = gl::fall_look(F, flow, t);
            float al = L.x * (d > 0.f ? gl::fall_edge(d, t, F.body, lat, now - t) : 0.f);
            col = mix(col, vec3(.86f, .92f, .95f) * L.y, al);
        }
        for (int i = 0; i < 3; ++i) px[size_t(((k * H + y) * W + x) * 3 + i)] = (unsigned char)(255.f * pow(clamp(col[i], 0.f, 1.f), 1.f / 2.2f));
    }
    FILE* f = nullptr; fopen_s(&f, a[1], "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H * K); fwrite(px.data(), 1, px.size(), f); fclose(f);
}
