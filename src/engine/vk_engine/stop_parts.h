#pragma once
#include "engine/stop_damage.h"
#include "engine/vk_engine/roadside_props.h"
#include <array>

namespace vibe::roadside::stops {
using namespace stop_damage;

// The stop is instanced by bus_place, independently of the road chunks.
// Only one CPU copy per assembly, and no mesh rebuild until it falls.
struct Assembly {
    std::vector<game::LevelMesh> meshes;
    std::vector<PhysicsWorld::StaticBox> boxes;
};
inline std::array<Assembly,Count> kit;
inline std::vector<Part> groups;
inline std::vector<Item> items;

inline void reset() {
    kit = {};
    groups.clear();
    items.clear();
}

inline void remember(Part p, const game::LevelMesh& src) {
    groups.push_back(p);
    if (p==Base || mounts[p].kind==Kind::StopGlass) return;
    auto& a = kit[p];
    auto& m = a.meshes.emplace_back(src);
    const auto& mount = mounts[p];
    m.bmin = glm::vec3(1e9f);
    m.bmax = -m.bmin;
    m.emissive = glm::vec3(0); // disconnected from power
    m.full_emissive = false;
    for (auto& v : m.verts) {
        v.p -= mount.foot;
        if (mount.side) {
            v.p = {-v.p.z,v.p.y,v.p.x};
            v.n = {-v.n.z,v.n.y,v.n.x};
        }
        m.bmin = glm::min(m.bmin,v.p);
        m.bmax = glm::max(m.bmax,v.p);
    }
}

inline void place(unsigned stop, const glm::mat4& model) {
    for (unsigned i=1; i<Count; ++i) {
        const auto p = Part(i);
        const auto& a = mounts[i];
        Item it;
        it.id = id(stop,p);
        it.kind = a.kind;
        it.o = glm::vec3(model * glm::vec4(a.foot,1));
        it.ax = glm::vec3(a.side ? -model[2] : model[0]);
        it.az = glm::vec3(a.side ? model[0] : model[2]);
        it.posts = 0;
        it.plate_h = a.half;
        it.plate_c = {0,a.half.y,0};
        it.post_y1 = it.len = 2*a.half.y;
        it.com_h = a.half.y;
        if (p==Sign) { it.head_c = {0,1.56f,-.06f}; it.head_h = {.32f,.47f,.025f}; }
        if (p==Lamp) { it.head_c = {0,4.6f,1.75f}; it.head_h = {.14f,.07f,.35f}; }
        if (p==Bench) { it.head_c = {0,.71f,-.25f}; it.head_h = {1.5f,.22f,.035f}; }
        auto& boxes = kit[p].boxes;
        if (boxes.empty()) {
            boxes.push_back({it.plate_c,it.plate_h});
            if (it.head_h.x>0) boxes.push_back({it.head_c,it.head_h});
            if (p==RearL || p==RearR) {
                const float s = p==RearL ? 1.f : -1.f;
                boxes.push_back({{s*1.33f,1.14f,0},{.02f,1.14f,.02f}});
                for (float y : {.155f,2.185f}) boxes.push_back({{s,y,0},{1.f,.025f,.025f}});
            }
            if (p==FrontL || p==FrontR)
                for (float y : {.155f,2.185f}) boxes.push_back({{0,y,-.865f},{.025f,.025f,.535f}});
        }
        items.push_back(it);
    }
}

inline const Item* find(uint32_t key) {
    if (prop_break::source_of(key)!=prop_break::Source::Shelter || part(key)==Base) return nullptr;
    const size_t slot = index(key)*(Count-1) + part(key)-1;
    return slot<items.size() && items[slot].id==key ? &items[slot] : nullptr;
}

inline bool standing(uint32_t key) {
    return prop_break::session().standing_whole(key);
}

template<class Visit>
inline void nearby(glm::vec3 eye, float reach, Visit visit) {
    for (const Item& it : items)
        if (std::abs(it.o.x-eye.x)<reach && std::abs(it.o.z-eye.z)<reach) visit(it);
}

// A thin diagonal pane needs a series of short boxes for a walking
// player. An enclosing square would block the aisle and shelter entrance.
template<class Boxes>
inline void walk(glm::vec3 eye, Boxes& out) {
    nearby(eye,10.f,[&](const Item& it) {
        if (!standing(it.id)) return;
        const int n = int(std::ceil(it.plate_h.x/.16f));
        const float h = it.plate_h.x/n;
        const glm::vec3 half = glm::abs(it.ax)*h + glm::abs(it.az)*it.plate_h.z + glm::vec3(0,it.plate_h.y,0);
        for (int i=0; i<n; ++i) {
            const auto c = it.o + it.plate_c + it.ax*((2*i+1)*h-it.plate_h.x);
            out.push_back({c-half,c+half});
        }
    });
}

inline void ragdoll(glm::vec3 at, std::vector<PhysicsWorld::CorpseCar>& out) {
    nearby(at,7.f,[&](const Item& it) {
        if (!standing(it.id)) return;
        const auto& boxes = kit[part(it.id)].boxes;
        const glm::mat4 m(glm::vec4(it.ax,0),glm::vec4(0,1,0,0),glm::vec4(it.az,0),glm::vec4(it.o,1));
        out.push_back({it.id,m,boxes.data(),boxes.size()});
    });
}
} // namespace vibe::roadside::stops
