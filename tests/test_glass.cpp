// Panes (game/glass_panes.h): the sheets of a glass mesh are found from its triangles, and the
// bars that stand on a sheet cut it into panes.
#include "game/glass_panes.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>
#include <vector>

namespace gl = vibe::game::glass;
using Catch::Approx;

namespace refraction {
using glm::vec2;
using glm::vec4;
using glm::abs;
using glm::min;
using glm::clamp;
#include "../shaders/glass_refraction.glsl"
}

TEST_CASE("Glass tests each filtered tap against the sloping pane at that tap", "[glass]") {
    // The first texel centre of the 2 by 2 footprint is offset by (+3, -2).
    const glm::vec2 slope(.002f,-.001f);
    const glm::vec2 offset(3.35f,-1.7f);
    const auto pane=refraction::glass_tap_depths(.86f,slope,offset);
    const glm::vec4 expected(.867f,.869f,.870f,.868f);
    const auto reverse=refraction::glass_tap_depths(.14f,-slope,offset);
    for (int i=0;i<4;++i) {
        CHECK(pane[i]==Approx(expected[i]));
        CHECK(reverse[i]==Approx(1.f-expected[i]));
    }
    // A bar farther away than the original fragment still obscures tap 2.
    glm::vec4 depth(.94f,.94f,.8695f,.94f);
    CHECK(glm::all(glm::greaterThan(depth,glm::vec4(.86f))));
    CHECK_FALSE(glm::all(glm::greaterThan(depth,pane)));
}

TEST_CASE("Window refraction diminishes with distance and keeps the screen border intact", "[glass]") {
    const glm::vec2 texel(1.f/1600,1.f/900);
    const glm::vec4 delta(.025f,-.012f,0,.001f);
    const glm::vec2 uv(.65f,.4f);
    auto shift=[&](glm::vec2 at,float w) { return refraction::glass_shift_uv(at,texel,delta,1.f/w); };
    const glm::vec2 projected=(uv*2.f-1.f)*3.f+glm::vec2(delta);
    CHECK(glm::distance(shift(uv,3.f),.5f+.5f*projected/(3.f+delta.w))<1e-6f);
    CHECK(glm::distance(shift(uv,30.f),uv)<.11f*glm::distance(shift(uv,3.f),uv));
    auto corner=glm::vec2(1.f-.5f*texel.x,.5f*texel.y);
    CHECK(glm::distance(shift(corner,1.f),corner)<1e-6f);
    for (int i=1;i<=32;++i) {
        auto p=corner+glm::vec2(-i,i)*texel;
        auto q=shift(p,1.f);
        CHECK(q.x<corner.x);
        CHECK(q.y>corner.y);
    }
}

namespace {
struct Soup {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
    // a quad with its own four corners, as the model files have it
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        const uint32_t i = uint32_t(p.size());
        p.insert(p.end(), { a, b, c, d });
        idx.insert(idx.end(), { i, i + 1, i + 2, i, i + 2, i + 3 });
    }
    void quad2(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) { quad(a, b, c, d); quad(d, c, b, a); }       // seen from both sides
    std::vector<gl::Sheet> sheets() const { return gl::find_sheets([&](uint32_t i) { return p[i]; }, idx.data(), idx.size()); }
};
}  // namespace

TEST_CASE("a wall of glass written from both sides is one rectangular sheet", "[glass]") {
    Soup s;
    // far from the origin, as a building is (the launch site stands at x 1600)
    const glm::vec3 o(1600.0f, 51.0f, 744.0f);
    s.quad2(o, o + glm::vec3(5.7f, 0.0f, 0.0f), o + glm::vec3(5.7f, 6.2f, 0.0f), o + glm::vec3(0.0f, 6.2f, 0.0f));
    const auto sh = s.sheets();
    REQUIRE(sh.size() == 1);
    REQUIRE(sh[0].rect);
    REQUIRE(sh[0].tris.size() == 4);
    REQUIRE(sh[0].size.x == Approx(5.7f).margin(0.01f));
    REQUIRE(sh[0].size.y == Approx(6.2f).margin(0.01f));
    REQUIRE(glm::distance(sh[0].origin, o) < 0.02f);
    REQUIRE(std::abs(sh[0].v.y) == Approx(1.0f).margin(1e-4f));       // v is up
}

TEST_CASE("sheets that only touch, or meet at a corner, stay apart", "[glass]") {
    Soup s;
    // a door bay: a sheet either side and one over the door - they share corners, not edges
    s.quad2({ 0, 0, 0 }, { 2, 0, 0 }, { 2, 6, 0 }, { 0, 6, 0 });
    s.quad2({ 4, 0, 0 }, { 6, 0, 0 }, { 6, 6, 0 }, { 4, 6, 0 });
    s.quad2({ 2, 3, 0 }, { 4, 3, 0 }, { 4, 6, 0 }, { 2, 6, 0 });
    // and a second wall at right angles, sharing the first one's edge
    s.quad2({ 0, 0, 0 }, { 0, 0, 3 }, { 0, 6, 3 }, { 0, 6, 0 });
    const auto sh = s.sheets();
    REQUIRE(sh.size() == 4);
    for (const auto& x : sh) REQUIRE(x.rect);
}

TEST_CASE("a sheet that is not a rectangle cannot break", "[glass]") {
    Soup s;
    // a stair's balustrade: a parallelogram
    s.quad2({ 0, 0, 0 }, { 3, 2, 0 }, { 3, 3, 0 }, { 0, 1, 0 });
    const auto sh = s.sheets();
    REQUIRE(sh.size() == 1);
    REQUIRE_FALSE(sh[0].rect);
}

TEST_CASE("mullions and a transom cut a sheet into panes", "[glass]") {
    Soup s;
    s.quad2({ 0, 0, 0 }, { 6, 0, 0 }, { 6, 6, 0 }, { 0, 6, 0 });
    const auto sh = s.sheets();
    REQUIRE(sh.size() == 1);
    gl::Bars bars;
    // the faces of three posts (7 cm wide, 5 cm proud of the glass) and of one transom, as two
    // triangles each; and things that are no bars: the frame along the sheet's edge, a wide
    // panel, a face far in front of the glass
    auto face = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) { bars.add(sh[0], a, b, c); bars.add(sh[0], a, c, d); };
    for (float x : { 1.5f, 3.0f, 4.5f })
        face({ x - 0.035f, 0, 0.05f }, { x + 0.035f, 0, 0.05f }, { x + 0.035f, 6, 0.05f }, { x - 0.035f, 6, 0.05f });
    face({ 0, 2.465f, 0.05f }, { 6, 2.465f, 0.05f }, { 6, 2.535f, 0.05f }, { 0, 2.535f, 0.05f });
    face({ 0, 0, 0.05f }, { 6, 0, 0.05f }, { 6, 0.07f, 0.05f }, { 0, 0.07f, 0.05f });              // the sill
    face({ 2, 1, 0.05f }, { 4, 1, 0.05f }, { 4, 5, 0.05f }, { 2, 5, 0.05f });                      // a panel
    face({ 2.0f, 0, 0.6f }, { 2.07f, 0, 0.6f }, { 2.07f, 6, 0.6f }, { 2.0f, 6, 0.6f });            // a column in the room
    REQUIRE(bars.u_cuts.size() == 3);
    REQUIRE(bars.v_cuts.size() == 1);
    const auto panes = gl::split(sh[0], bars);
    REQUIRE(panes.size() == 8);
    float area = 0.0f;
    for (const auto& r : panes) area += (r.second.x - r.first.x) * (r.second.y - r.first.y);
    REQUIRE(area == Approx(36.0f).margin(0.01f));                    // the panes cover the sheet
    REQUIRE(gl::split(sh[0], gl::Bars{}).size() == 1);               // no bars: one pane
}

// glass.frag reads the frame copy where `to_clip` puts a WORLD point (glass.vert has already placed the part by
// `model`): the matrices must take the same world point to the same place on the screen as the vertex went.
// (2026-12-11: glass_draw_part handed vp * model - a package's glass looked 3.4 km off and showed flat sky.)
TEST_CASE("a glass draw projects world points with the view-projection alone", "[glass]") {
    const glm::mat4 vp = glm::mat4(1.3f, 0.0f, 0.0f, 0.0f,  0.0f, 1.7f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, -1.0f,  0.0f, 0.0f, 0.1f, 0.0f);
    glm::mat4 model(1.0f);
    model[3] = glm::vec4(2018.0f, 23.0f, 2667.0f, 1.0f);           // the beach's frame in home's chart: a translation
    const auto m = gl::draw_matrices(vp, model);
    const glm::vec4 local(4.4f, 1.3f, 22.0f, 1.0f);                // a bottle on the back bar, in the package's frame
    const glm::vec4 world = m.model * local;                         // what glass.vert hands glass.frag
    const glm::vec4 a = m.mvp * local, b = m.to_clip * world;
    for (int i = 0; i < 4; ++i) REQUIRE(b[i] == Approx(a[i]).margin(1e-2));
    const glm::vec4 twice = vp * model * world;                     // the old way: placed a second time
    REQUIRE(std::abs(twice.x / twice.w - a.x / a.w) + std::abs(twice.w - a.w) > 1.0f);
}
