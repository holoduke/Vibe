#pragma once

#include "game/parachute.h"
#include <array>

namespace vibe::game::parachute {

// Local suspension frame, +Z toward the leading edge. Two separate skins
// joined at the ribs, with an open nose and a sewn trailing edge.
// Grid indices at multiples of four are the cell walls.
struct Canopy {
    static constexpr int cells = 9, nx = cells * 4 + 1, ny = 9, skin = nx * ny;
    static constexpr int index(int i, int j, int underside) { return i + nx*j + skin*underside; }
    struct Node {
        glm::vec3 p{0}, last{0}, pattern{0};
    };
    std::array<Node, 2 * skin> node;
    bool packed = true;
    static constexpr float billow[4]{0.f, .77f, 1.f, .77f};

    // Cut of the pressurised panels. The middle cells fill first.
    static glm::vec3 shape(const Flight& a, int i, int j, int bottom) {
        const float x = 2.f*i/(nx-1) - 1.f, t = float(j)/(ny-1), tip = x*x;
        const float local = glm::smoothstep(.03f + .29f*tip, .86f + .14f*tip, a.fill);
        const float width = .035f + .965f * glm::smoothstep(0.f, 1.f, a.fill);
        const float fold = (1.f - local) * (.13f * billow[i%4] - .07f);
        const float chord = (.22f + .78f*local) * (3.15f - .62f*tip);
        const float brake = glm::mix(a.left, a.right, glm::smoothstep(-.40f, .40f, x));
        const float pull = brake * t*t*t * local;
        const float pillow = billow[i%4] * (1.f - t*t);
        const float h = (1.f - t) * (.21f + .78f*t + .085f*pillow);
        const float camber = (.28f * t * (1.f - t) + .21f*t - .57f*pull
                            - a.front * .19f * (1.f - t)) * local;
        const float profile = bottom ? -.046f * pillow : h;
        return {width * x * (4.72f - .48f * tip) + fold,
                .46f + a.lines * (5.55f + 1.24f*local) - local*(1.47f*tip + .37f*tip*tip)
                + camber + profile*local + fold - (1.f - local)*t*.72f,
                (.47f - t) * chord - .22f*tip*local + .18f*pull - .33f*(1.f - a.lines)};
    }

    // Distance constraints along the warp, weft and bias. Rest distances
    // change while the reefed fabric pays out. Ribs also limit separation
    // of the two skins. A zero rest length stitches the back edge shut.
    static void link(Node& a, Node& b, float stiffness) {
        const auto d = b.p - a.p, cut = b.pattern - a.pattern;
        const float d2 = glm::dot(d,d);
        if (d2 < 1e-10f) return;
        const auto pull = d * (.5f * stiffness * (1.f - std::sqrt(glm::dot(cut,cut) / d2)));
        a.p += pull;
        b.p -= pull;
    }

    void step(const Flight& a, float dt) {
        if (!a.active) return;
        const float q = std::clamp(a.airspeed*a.airspeed / 140.f, .18f, 2.5f);
        const float pressure = q * a.fill;
        for (int i = 0; i < nx; ++i) {
            const float gust = std::sin(12.f*a.age + i*.63f) + .6f*std::sin(21.f*a.age - i*.38f);
            for (int j = 0; j < ny; ++j) {
                const float t = float(j)/(ny-1);
                const bool tape = i%4 == 0 && (j == 1 || j == 4 || j == 6);
                for (int k = 0; k < 2; ++k) {
                    auto& n = node[index(i,j,k)];
                    n.pattern = shape(a,i,j,k);
                    if (packed) n.last = n.p = n.pattern;
                    const auto v = (n.p - n.last) * .917f;
                    n.last = n.p;
                    // Line tension, weight, internal pressure and the
                    // unsteady wake at the flexible trailing edge.
                    const float spring = tape ? 850.f : 180.f + 65.f*pressure;
                    const float p = (k ? -1.f : 1.f) * 11.f * pressure * billow[i%4] * (1.f - t);
                    const glm::vec3 force(-a.bank_rate*4.f, p - 3.2f + pressure*gust*(1.f + 8.f*t*t*t),
                                          -a.pitch_rate*4.f - pressure*(1.f + 2.f*gust*t));
                    n.p += v + ((n.pattern - n.p) * spring + force) * (dt * dt);
                    if (tape || a.fill < 1.f)
                        n.p += (n.pattern - n.p) * std::max(tape ? .32f : 0.f, (1.f - a.fill)*.64f);
                }
            }
        }
        packed = false;
        for (int pass = 0; pass < 3; ++pass) {
            for (int n = 0; n < skin; ++n) {
                const int ix = pass == 1 ? skin-1-n : n;
                const int i = ix % nx, j = ix / nx;
                for (int k : {0, skin}) {
                    auto& a0 = node[ix+k];
                    if (i) link(a0, node[ix+k-1], .94f);
                    if (j) link(a0, node[ix+k-nx], .94f);
                    if (i && j) {
                        link(a0, node[ix+k-nx-1], .44f);
                        link(node[ix+k-1], node[ix+k-nx], .44f);
                    }
                }
                if (i%4 == 0 || j == ny-1) link(node[ix], node[ix+skin], 1.f);
            }
        }
    }
};

} // namespace vibe::game::parachute
