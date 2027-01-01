#pragma once
// WHERE POLICE AND SOLDIERS ARE STATIONED (2027-01-01, the owner: "cops and military personnel should also be stationed at various
// places. when in need for dispatch, closest should go or multiple. part of some central system"). A POST is a place beside a road
// where a car stands with its crew of two: they stand by it and look about until the security centre (security.h) sends them, drive
// to the call, and come back to their post when it is over. npc_posts.cpp has what they do; this is the list, and how it is written.
//
// The city's own: levels/city/world/home.posts. A place from outside brings its own with `post` lines in its people's file (`nav`).
//   post <id> <patrol|mp|armour> <x> <z> <its name on the radio, in words>
// x, z: somewhere near the road it stands by; the car takes the verge beside the nearest lane. mp, armour: soldiers.
// No engine types (tests/test_posts.cpp, [posts]).
#include <glm/glm.hpp>

#include <cmath>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "npc/response.h"

namespace vibe::npc {

constexpr int kMaxPosts = 32;

struct Post {
    std::string id, name;
    Response    type = Response::Patrol;
    glm::vec3   at{0.0f};
    bool military() const { return type != Response::Patrol; }
};

// One line's words after `post`. False: it is not one (err says why).
inline bool parse_post(std::istream& in, Post& p, std::string& err) {
    std::string type;
    if (!(in >> p.id >> type >> p.at.x >> p.at.z) || !std::isfinite(p.at.x + p.at.z)) { err = "want: post <id> <patrol|mp|armour> <x> <z> <name>"; return false; }
    if (type == "patrol") p.type = Response::Patrol;
    else if (type == "mp") p.type = Response::MilitaryPolice;
    else if (type == "armour") p.type = Response::Armour;
    else { err = "no kind of unit '" + type + "'"; return false; }
    std::getline(in, p.name);
    while (!p.name.empty() && (p.name.back() == '\r' || p.name.back() == ' ')) p.name.pop_back();
    const size_t a = p.name.find_first_not_of(" \t");
    p.name = a == std::string::npos ? p.id : p.name.substr(a);
    return true;
}

// A whole file of them (# a comment). False at the first line that is not one; `out` has those before it.
inline bool parse_posts(std::string_view text, std::vector<Post>& out, std::string& err) {
    std::istringstream in{ std::string(text) };
    int no = 0;
    for (std::string row; std::getline(in, row);) {
        ++no;
        std::istringstream r(row);
        std::string w;
        if (!(r >> w) || w[0] == '#') continue;
        Post p;
        if (w != "post") { err = "line " + std::to_string(no) + ": no '" + w + "' here"; return false; }
        if (!parse_post(r, p, err)) { err = "line " + std::to_string(no) + ": " + err; return false; }
        if (int(out.size()) >= kMaxPosts) { err = "more than " + std::to_string(kMaxPosts) + " posts"; return false; }
        for (const Post& o : out) if (o.id == p.id) { err = "line " + std::to_string(no) + ": a second '" + p.id + "'"; return false; }
        out.push_back(std::move(p));
    }
    return true;
}

}  // namespace vibe::npc
