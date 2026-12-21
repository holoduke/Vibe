#pragma once

#include "engine/highway.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/sign_kit.h"

#include <algorithm>
#include <cmath>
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
    const auto line = [&](const char* title, float y, float cap) {
        const float h = std::min(cap, 1.74f / std::max(1.0f, text_width(title)));
        p.text(title, Black, 0.0f, y - 0.5f*h, h, 0.5f, 3.0f);
    };
    line("ROAD WORKS", 1.39f, 0.215f);
    line("SLOW", 1.025f, 0.30f);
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
