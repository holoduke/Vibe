#pragma once
#include "engine/stop_damage.h"
#include "engine/bullet_mark.h"
#include "engine/impact_sparks.h"
#include "engine/vk_engine/roadside_props.h"
#include <glm/gtc/matrix_transform.hpp>
#include <array>

namespace vibe::roadside::stops {
using namespace stop_damage;

// The stop is instanced by bus_place, independently of the road chunks.
// Only one CPU copy per assembly, and no mesh rebuild until it falls.
struct Assembly {
    std::vector<game::LevelMesh> meshes;
    std::vector<impact_sparks::Mat> materials;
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

inline void remember(Part p, const game::LevelMesh& src, std::string_view name) {
    groups.push_back(p);
    if (p==Base) return;
    auto& a = kit[p];
    using Mat=impact_sparks::Mat;
    a.materials.push_back(name=="g_wood" ? Mat::Wood :
        (glazing & bit(p)) || name=="g_light" || name=="g_lcd" ? Mat::Glass : Mat::Metal);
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

struct Hit {
    float t=2.f;
    uint32_t id=0;
    glm::vec3 normal{}, point{}, incoming{}, world_normal{};
    impact_sparks::Mat material=impact_sparks::Mat::Metal;
    bool lamp=false;
};

// The walk/vehicle boxes bridge open space under the bench, miss the
// flag and cannot tell the route case from the pane directly behind it.
// Cull by each material group's tight bounds before testing its triangles.
inline bool trace(Part part, glm::vec3 origin, glm::vec3 step, float& closest, Hit& hit) {
    const auto& a=kit[part];
    bool found=false;
    for (size_t g=0;g<a.meshes.size();++g) {
        const auto& m=a.meshes[g];
        const float enter=seg_box(origin,step,.5f*(m.bmin+m.bmax),.5f*(m.bmax-m.bmin)+glm::vec3(.0005f));
        if (enter>=closest || enter>1.f) continue;
        for (size_t i=0;i+2<m.idx.size();i+=3) {
            if (!bullet_mark::triangle(origin,step,m.verts[m.idx[i]].p,m.verts[m.idx[i+1]].p,
                                       m.verts[m.idx[i+2]].p,closest,hit.normal)) continue;
            found=true;
            hit.material=a.materials[g];
            hit.lamp=(part==Roof || part==Lamp) && hit.material==impact_sparks::Mat::Glass;
        }
    }
    if (found) {
        const auto p=origin+step*closest;
        // The text and symbols are laid over the same glazed screen.
        if (part==Map && p.z<-.0395f && std::abs(p.x)<.351f && p.y>.099f && p.y<1.501f)
            hit.material=impact_sparks::Mat::Glass;
        if (part==Lamp && p.y>4.54f && p.z>1.39f) hit.lamp=true;
    }
    return found;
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

// While a part is falling, let it land on the paving and the furniture
// still bolted to it. Share any proxies already gathered for pedestrians.
inline void landing(unsigned stop, std::vector<PhysicsWorld::CorpseCar>& out) {
    auto present=[&](uint32_t key) {
        return std::any_of(out.begin(),out.end(),[&](const auto& ob){return ob.key==key;});
    };
    if (present(id(stop,Base))) return;
    const auto* bench=find(id(stop,Bench));
    if (!bench) return;
    glm::mat4 pose(glm::vec4(bench->ax,0),glm::vec4(0,1,0,0),glm::vec4(bench->az,0),glm::vec4(bench->o,1));
    static const PhysicsWorld::StaticBox paving{{0,-.13f,-1.7f},{4.5f,.27f,1.7f}};
    out.push_back({id(stop,Base),glm::translate(pose,-mounts[Bench].foot),&paving,1});
    for (const auto part:{Bench,Bin}) {
        const auto key=id(stop,part);
        const auto* it=find(key);
        if (!it || !standing(key) || present(key)) continue;
        pose[3]=glm::vec4(it->o,1);
        const auto& boxes=kit[part].boxes;
        out.push_back({key,pose,boxes.data(),boxes.size()});
    }
}

// Start with the head just clear of the eaves. Otherwise the newly
// buckled roof overlaps the uprights and the solver wedges them in place.
inline glm::mat4 released_post(glm::mat4 pose, glm::vec3 spin) {
    const auto axis=glm::transpose(glm::mat3(pose))*spin;
    return glm::dot(axis,axis)>.01f ? glm::rotate(pose,.15f,axis) : pose;
}

inline void consider(Hit& hit, uint32_t id, const glm::mat4& world, glm::vec3 from, glm::vec3 step) {
    const auto axes=glm::mat3(world);
    const auto inv=glm::transpose(axes);
    const auto origin=inv*(from-glm::vec3(world[3]));
    const auto delta=inv*step;
    if (!trace(part(id),origin,delta,hit.t,hit)) return;
    hit.id=id;
    hit.point=origin+delta*hit.t;
    hit.incoming=glm::normalize(delta);
    hit.world_normal=axes*hit.normal;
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
