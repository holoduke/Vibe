#pragma once

#include "engine/highway.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/sign_kit.h"
#include "npc/works.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace vibe::works_board {

// A portable warning board, in metres with the sign facing local +Z.
// Keep the two lenses in separate groups for the pickup's alternating flash.
inline std::vector<game::MeshGroup> make() {
    using namespace sign_kit;
    game::LevelMesh parts[kCols];
    Pen p{parts};
    for (float x : {-0.77f, 0.77f}) {
        // Weighted rubber feet, with steel uprights behind the sheet.
        const glm::vec3 centre(x, 0.04f, -0.05f), span(0.13f, 0.10f, 0.40f);
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 n = glm::mat3(1.0f)[i];
            const glm::vec3 a = glm::mat3(1.0f)[(i+1)%3] * span, b = glm::mat3(1.0f)[(i+2)%3] * span;
            for (float side : {-1.0f, 1.0f}) {
                const glm::vec3 c = centre + n * span * side;
                p.quad(Black, c-a-b, c+a-b, c+a+b, c-a+b, side*n);
            }
        }
        p.post(x, 0.12f, 1.74f, 0.032f);
        p.rrect(Black, x-0.123f, 1.62f, x+0.123f, 1.866f, 0.123f, 0, true);
        p.rrect(x < 0 ? Blue : Green, x-0.09f, 1.653f, x+0.09f, 1.833f, 0.09f, 2);
    }
    p.board(Black, Yellow, -0.99f, 0.77f, 0.99f, 1.60f, 0.036f, 0.071f);
    // Same speed as the temporary restriction in VehicleSpace.
    p.rrect(Red, -0.91f, 0.855f, -0.25f, 1.515f, 0.33f, 2);
    p.rrect(White, -0.85f, 0.915f, -0.31f, 1.455f, 0.27f, 3);
    const auto limit = std::to_string(npc::Works::kWorkKmh);
    const float h = std::min(0.255f, 0.415f / std::max(1.0f, text_width(limit)));
    p.text(limit, Black, -0.58f, 1.185f - 0.5f*h, h, 0.5f, 4);
    const auto line = [&](const char* title, float y) {
        const float cap = std::min(0.27f, 1.08f / std::max(1.0f, text_width(title)));
        p.text(title, Black, 0.35f, y - 0.5f*cap, cap, 0.5f, 3);
    };
    line("ROAD", 1.353f);
    line("WORKS", 1.017f);
    p.rrect(White, -0.99f, 0.35f, 0.99f, 0.62f, 0.028f, 0, true);
    for (int i = 0; i < 6; ++i) {
        const float x = -0.95f + 0.315f * float(i);
        p.quad(Red, p.at({x,0.35f},1), p.at({x+0.155f,0.35f},1),
               p.at({x+0.305f,0.62f},1), p.at({x+0.15f,0.62f},1), p.face);
    }
    const char* names[kCols] = {"board_steel", "board_white", "board_black", "board_red", "s_beacon_l", "s_beacon_r", "board_yellow"};
    std::vector<game::MeshGroup> groups;
    for (int i = 0; i < kCols; ++i)
        if (!parts[i].idx.empty()) groups.push_back({names[i], std::move(parts[i])});
    return groups;
}


// The red panel covers the middle of the striped rail only while traffic
// is held. When it folds away the speed board remains visible.
inline std::vector<game::MeshGroup> stop_panel() {
    using namespace sign_kit;
    game::LevelMesh parts[kCols];
    Pen p{parts};
    p.rrect(White, -.61f, .265f, .61f, .705f, .048f, 4, true);
    p.rrect(Red, -.584f, .291f, .584f, .679f, .026f, 5);
    const float h = std::min(.275f, 1.04f / std::max(1.f, text_width("STOP")));
    p.text("STOP", White, 0.f, .485f - .5f*h, h, .5f, 6);
    std::vector<game::MeshGroup> groups;
    groups.push_back({"board_steel", std::move(parts[Steel])});
    groups.push_back({"board_red", std::move(parts[Red])});
    groups.push_back({"board_white", std::move(parts[White])});
    return groups;
}

// A clip-on amber lens above the 75 cm cone. Merge the collar with the
// existing rubber base, leaving only the lens as a separate draw.
inline void add_cone_lamp(std::vector<game::MeshGroup>& groups) {
    using namespace sign_kit;
    auto base = std::find_if(groups.begin(), groups.end(), [](const auto& g) { return g.name == "c_base"; });
    game::LevelMesh parts[kCols];
    if (base != groups.end()) parts[Black] = std::move(base->mesh);
    Pen p{parts};
    const glm::vec3 up(0, 1, 0);
    glm::vec3 a(1, 0, 0);
    for (int i = 1; i <= 10; ++i) {
        const float angle = glm::radians(36.f * float(i));
        const glm::vec3 b(std::cos(angle), 0, std::sin(angle)), n = glm::normalize(a + b);
        const auto band = [&](int colour, float r, float low, float high) {
            p.quad(colour, low*up+r*a, low*up+r*b, high*up+r*b, high*up+r*a, n);
        };
        band(Black, .082f, .704f, .782f);
        band(Yellow, .078f, .782f, .909f);
        p.tri(Yellow, .935f*up, .909f*up+.078f*a, .909f*up+.078f*b, up);
        p.tri(Black, .704f*up, .704f*up+.082f*a, .704f*up+.082f*b, -up);
        a = b;
    }
    if (base != groups.end()) base->mesh = std::move(parts[Black]);
    else groups.push_back({"c_base", std::move(parts[Black])});
    groups.push_back({"c_lamp", std::move(parts[Yellow])});
}

// Follow the physical taper from the shoulder to the lane line. The
// shoulder cone (4) is placed last. The far end faces oncoming traffic.
inline float cone_light(int k, double now) {
    constexpr int order[] = {1, 2, 3, 4, 0, 4, 3, 2, 1, 0};
    if (k < 0 || k >= int(sizeof(order)/sizeof(*order))) return 0.f;
    const float t = float(std::fmod(now, 1.3)) - .165f * float(order[k]);
    const float pulse = std::max(0.f, 1.f - std::abs(std::remainder(t, 1.3f)) / .22f);
    return .055f + .945f * pulse * pulse * (3.f - 2.f * pulse);
}

// Look upstream in each travel direction. Keep the whole rail off the
// pavement, and skip junctions, bridges and steep drops at the road edge.
template<class Ground>
inline bool approach(glm::vec3 hole, float direction, Ground ground, glm::mat4& out) {
    float offset, height, s;
    int line;
    if (!highway::nearest(hole.x, hole.z, 24.0f, offset, height, s, line) || line < 0) return false;
    const float width = highway::line_width(line);
    const float advance = width >= 0.9f ? 116.0f : 78.0f;
    std::vector<roadside::Item> posts;
    for (float back : {advance, advance + 15.0f, advance + 30.0f, advance - 20.0f, advance - 32.0f}) {
        glm::vec3 p;
        glm::vec2 along;
        if (!highway::point_on(line, s - direction * back, p, along)) continue;
        const glm::vec2 travel = along * direction, right(-travel.y, travel.x);
        const glm::vec2 edge = glm::vec2(p.x, p.z) + right * (highway::kPaved * width + 1.24f);
        float d, h, at;
        int other;
        if (!highway::nearest(edge.x, edge.y, 30.0f, d, h, at, other) || other != line ||
            std::abs(d) < highway::kPaved || std::abs(at - s) < 38.0f || highway::deck(p.x, p.z, h)) continue;
        // Signal cabinets and crosswalks extend back from the mouth, even
        // on the verge opposite a side road.
        const auto& junctions = highway::junctions();
        if (std::any_of(junctions.begin(), junctions.end(), [&](const highway::Junction& j) {
            return j.on && glm::distance(edge, j.j) < highway::kJnV + 6.0f;
        })) continue;
        // Leave permanent signs readable and the feet clear of lamp posts.
        posts.clear();
        roadside::road_items_near({edge.x, p.y, edge.y}, 12.0f, posts);
        if (std::any_of(posts.begin(), posts.end(), [&](const roadside::Item& post) {
            const bool sign = post.kind == prop_break::Kind::SignPlate || post.kind == prop_break::Kind::SignBoard;
            return glm::distance(edge, glm::vec2(post.o.x, post.o.z)) < (sign ? 10.0f : 1.9f);
        })) continue;
        const glm::vec2 a = edge - right * 0.77f, b = edge + right * 0.77f;
        const float ya = ground(a.x, a.y), yb = ground(b.x, b.y);
        if (std::abs(ya - yb) > 0.12f || std::abs(ya - p.y) > 0.6f) continue;
        out = glm::mat4(glm::vec4(right.x, 0, right.y, 0), glm::vec4(0, 1, 0, 0),
                        glm::vec4(-travel.x, 0, -travel.y, 0), glm::vec4(edge.x, 0.5f * (ya + yb), edge.y, 1));
        return true;
    }
    return false;
}

} // namespace vibe::works_board
