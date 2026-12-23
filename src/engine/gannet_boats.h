#pragma once
// Boats that lie on their lines: Port Shoreside's two yachts. (Port::Gannet, a trawler and a launch, left the game on 2026-12-23 for two
// speedboats, engine/speedboat.h; the pair stays as what tests/test_gannet_boats.cpp tries the lines and the buoyancy on.) World-space rigid bodies. Each line is
// solved relative to its pile so a centimetre of stretch stays measurable.
#include "engine/physics_world.h"
#include "engine/platform_carry.h"
#include "engine/harbor_ship.h"
#include <optional>
#include "game/collision.h"
#include <glm/gtc/matrix_transform.hpp>
#include "engine/net/shared_scene.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace vibe::gannet {
using glm::vec2;
using glm::vec3;
using glm::mat4;
constexpr float gravity=9.81f;
constexpr int links=12;
constexpr float segment=.25f; // hawser.rope in tools/gannet/make_gannet.py
inline vec3 point(const mat4& m,vec3 p) { return vec3(m*glm::vec4(p,1)); }

struct Line {
    vec3 pile{}, eye{}; // pile in world space, eye in vessel space
    float length=0, tension=0;
    std::array<vec3,links+1> p{},v{};

    void tie(vec3 dock,vec3 fitting,const mat4& body) {
        pile=dock; eye=fitting;
        const vec3 d=point(body,eye)-pile;
        // A little more scope on the short stern line. Measure the actual
        // paid-out length along the initial droop and keep it through tides.
        length=tension=0;
        for (int i=0;i<=links;++i) {
            const float u=float(i)/links;
            p[i]=d*u-vec3(0,4*u*(1-u)*.34f,0);
            v[i]={};
            if (i) length+=glm::distance(p[i],p[i-1]);
        }
    }

    // The rope has negligible inertia next to the boat. Solve a heavy,
    // flexible chain while slack, then its axial strain and strain rate
    // when taut. The returned force acts on the hull at the actual eye.
    vec3 step(float dt,vec3 end,vec3 speed,float surface,vec2 flow) {
        const vec3 d=end-pile;
        const float span=glm::length(d);
        const vec3 axis=d/std::max(.0001f,span);
        if (span>=length) {
            for (int i=1;i<=links;++i) {
                const float u=float(i)/links;
                p[i]=u*d;
                v[i]=u*speed;
            }
            const float stretch=span-length;
            const float damping=18000.f*std::min(1.f,stretch/.025f);
            tension=std::clamp(380000.f*stretch/length+damping*glm::dot(speed,axis),0.f,240000.f);
            return -axis*tension;
        }
        const auto old=p;
        p.back()=d;
        for (int i=1;i<links;++i) {
            const float wet=std::clamp((surface-pile.y-p[i].y)/.075f,0.f,1.f);
            const vec3 current(flow.x,0,flow.y);
            v[i]+=dt*(vec3(0,-gravity*(1-.82f*wet),0)-1.8f*v[i]+wet*5.f*(current-v[i]));
            p[i]+=dt*v[i];
        }
        float reaction=0;
        for (int pass=0;pass<14;++pass) {
            // Alternating sweeps give both pinned ends equal treatment.
            for (int j=0;j<links;++j) {
                const int i=pass&1?links-j:j+1;
                const vec3 delta=p[i]-p[i-1];
                const float r=glm::length(delta);
                if (r<1.e-6f) continue;
                const float err=r-length/links;
                const vec3 move=delta*((i==1 || i==links ? 1.f:.5f)*err/r);
                if (i>1) p[i-1]+=move;
                if (i<links) p[i]-=move;
                else reaction+=err;
            }
        }
        for (int i=1;i<links;++i) v[i]=(p[i]-old[i])/dt;
        // Mass per metre of wet rope times the endpoint constraint impulse.
        tension=std::max(0.f,reaction)*1.25f*(length/links)/(dt*dt);
        const vec3 dir=p[links-1]-d;
        return dir*(tension/std::max(.0001f,glm::length(dir)));
    }

    mat4 piece(int index,vec3 end,vec3 base) const {
        const vec3 a=p[index], b=index+1==links?end-pile:p[index+1];
        const vec3 along=b-a;
        vec3 side=glm::cross(along,vec3(0,1,0));
        if (glm::dot(side,side)<1.e-9f) side={1,0,0};
        side=glm::normalize(side);
        const vec3 up=glm::cross(side,along)/std::max(glm::length(along),.00001f);
        return mat4(glm::vec4(side,0),glm::vec4(along/segment,0),glm::vec4(up,0),glm::vec4(pile-base+a,1));
    }
};

struct Surface { float y; vec2 current; };
enum class Port { Gannet, Shoreside };
struct Vessel {
    bool yacht=false;
    vec3 berth{}, centre{};
    mat4 body{1}, previous{1};
    std::array<PhysicsWorld::StaticBox,4> boxes{};
    std::array<Line,2> lines{};
    uint32_t id=0;
    PhysicsWorld::BodyHandle handle=0;
    float scale=1, mass=0, draft=0, towardPier=1;
    std::array<Surface,8> water{};

    void setup(vec3 base,bool work) {
        scale=work?1.f:.76f;
        const float sign=towardPier=work?-1.f:1.f;
        const float s=sign*scale;
        berth=work?vec3(-71,-2.30f,-10.8f):vec3(-76,-2.30f,11.2f);
        const vec3 origin=base+berth;
        body=previous=glm::translate(mat4(1),origin);
        const float deck=1.35f*scale;
        const float wheelhouse=work?-1.f:.5f, a=work?1.87f:1.42f, b=work?1.62f:1.27f;
        auto box=[&](int i,float x,float r,float w,float y0,float y1) {
            boxes[i]={{x,(y0+y1)*.5f,0},{r,(y1-y0)*.5f,w}};
        };
        box(0,-1.30f*s,5.10f*scale,1.82f*scale,-1.27f,deck);
        box(1,4.815f*s,1.015f*scale,1.05f*scale,-1.04f,1.68f*scale);
        box(2,wheelhouse,a,b,deck,deck+1.17f);
        box(3,wheelhouse,a-.09f,b-.08f,deck+1.17f,deck+2.49f);
        mass_centre();
        // Effective submerged volume of the tapered hull, salt water kg/m3.
        draft=.78f*scale;
        mass=1025.f*36.f*scale*scale*draft;
        lines[0].tie(base+vec3(work?-66.f:-82.f,-.404f,sign*14.24f),{-5.3f*s,1.36f*scale+.015f,2.01f*s},body);
        lines[1].tie(base+vec3(work?-78.f:-70.f,-.404f,sign*14.24f),{5.4f*s,1.87f*scale+.015f,1.15f*s},body);
    }
    void setup_yacht(vec3 base,int index) {
        // harbor_kit.py yacht() faces east. The white boot stripe is 48 cm
        // below the model origin. The deck is a metre above that origin.
        yacht=true;
        const float z=index==0?55.15f:13.15f;
        berth={63.f,-4.18f,z};
        body=previous=glm::translate(mat4(1),base+berth);
        draft=.58f;
        mass=8400.f;
        boxes[0]={{-1.55f,.39f,0},{4.35f,1.10f,1.52f}};
        boxes[1]={{3.58f,.39f,0},{.78f,1.10f,1.02f}};
        boxes[2]={{5.18f,.50f,0},{.82f,.99f,.42f}};
        boxes[3]={{-.35f,1.73f,0},{2.25f,.25f,.80f}};
        mass_centre();
        // Cleats on landing() and the starboard rail. Tension acts through
        // the eye of each cleat, including the narrower beam at the bow.
        lines[0].tie(base+vec3(58,-3.55f,z+2.17f),{-4.6f,1.55f,1.423f},body);
        lines[1].tie(base+vec3(67,-3.55f,z+2.17f),{ 4.6f,1.55f,.756f},body);
    }
    void mass_centre() {
        // Same volume-weighted mass centre as the compound shape.
        centre={};
        float total=0;
        for (auto& q:boxes) {
            auto h=q.half_extents;
            float weight=h.x*h.y*h.z;
            total+=weight; centre+=q.center*weight;
        }
        centre/=total;
    }
    void spawn(PhysicsWorld& world,float surface) {
        body[3].y=surface;
        previous=body;
        id=world.add_debris_compound(boxes.data(),boxes.size(),vec3(body[3]),glm::normalize(glm::quat_cast(body)),mass,{},{});
        handle=id?world.handle_of(id):0;
    }

    template<class Sample>
    void forces(PhysicsWorld& world,float dt,bool sample,Sample& sea,vec2 wind) {
        vec3 v,w;
        if (!world.body_motion_h(handle,v,w)) return;
        previous=body;
        world.get_body_world_matrix_h(handle,body);
        const vec3 com=point(body,centre);
        auto velocity=[&](vec3 at) { return v+glm::cross(w,at-com); };
        auto apply=[&](vec3 force,vec3 at) { world.apply_impulse_at_h(handle,dt*force,at); };
        // The game uses a stronger gravity for jumps. Keep nautical forces
        // in SI units, including the pendulum motion of the mooring lines.
        apply({0,mass*(world.gravity()-gravity),0},com);
        std::array<vec3,8> at;
        constexpr float stations[]{-4.65f,-1.55f,1.55f,4.65f};
        for (int i=0;i<8;++i) {
            const float beam=i<2 || i>=6?1.02f:1.48f;
            at[i]=point(body,{centre.x+scale*stations[i/2],0,(i&1?beam:-beam)*scale});
            if (sample) water[i]=sea(at[i].x,at[i].z);
        }
        // Integrate water pressure on four pairs of columns. Opposite
        // columns provide pitch/roll moments. Slope drives drift, and drag
        // depends on the local point velocity relative to flowing water.
        for (int i=0;i<8;++i) {
            const vec3 p=at[i], vel=velocity(p);
            float wet=std::clamp(1.f+(water[i].y-p.y)/draft,0.f,2.3f);
            const vec3 rel=vec3(water[i].current.x,0,water[i].current.y)-vel;
            const float slopeX=(water[6+i%2].y-water[i%2].y)/(9.3f*scale);
            const float slopeZ=(water[i|1].y-water[i&~1].y)/((i<2 || i>=6?2.04f:2.96f)*scale);
            const vec3 accel=gravity*vec3(-slopeX,1,-slopeZ)+rel*vec3(.54f,3.8f,1.12f)
                +.42f*rel*glm::abs(rel);
            apply((mass/8.f)*wet*accel,p);
        }
        const vec3 air=vec3(wind.x,0,wind.y)-vec3(v.x,0,v.z);
        apply(.61f*scale*scale*vec3(8,0,21)*air*glm::abs(air),point(body,boxes[3].center));
        // The three hanging fenders on the pier side compress against the
        // timber before the rigid collision shape reaches the pilings.
        constexpr vec3 fenders[]={{-5.3f,1.36f,2.01f},{-2.3f,1.31f,2.24f},{1.6f,1.39f,2.21f}};
        constexpr vec3 yachtFenders[]={{-3,.81f,1.660f},{0,.81f,1.724f},{3,.81f,1.373f}};
        for (int i=0;i<3;++i) {
            const auto f=fenders[i];
            const vec3 local=yacht?yachtFenders[i]:vec3(towardPier*f.x*scale,f.y*scale-.69f,towardPier*(f.z*scale+.13f));
            const vec3 p=point(body,local);
            const float compression=towardPier*(p.z-lines[0].pile.z)+(yacht?.35f:.23f);
            if (compression<=0) continue;
            const float speed=towardPier*velocity(p).z;
            const float push=std::max(0.f,190000.f*compression+36000.f*speed);
            apply({0,0,-towardPier*push},p);
        }
        for (int i=0;i<2;++i) {
            Line& l=lines[i];
            const vec3 eye=point(body,l.eye);
            const Surface& surface=water[(l.eye.x>0?6:0)+(l.eye.z>0?1:0)];
            apply(l.step(dt,eye,velocity(eye),surface.y,surface.current),eye);
        }
    }
};

struct Fleet {
    vec3 base;
    Vessel boats[2];
    std::optional<harbor::Ship> ship;
    bool active=false;  // the renderer still follows a distant swell
    bool simulated=false;
    float target[3]{};
    int tick=0;
    double next_send=-1.;
    int rider=-1;
    vec3 carried{};
    Port port;
    explicit Fleet(vec3 origin,Port location=Port::Gannet):base(origin),port(location) { reset(); }
    vec3 dock() const { return base+(port==Port::Shoreside?vec3(63,0,34.15f):vec3(-73,0,0)); }
    // The container berth is offset from the marina. A player near either
    // end of the ship must wake it before reaching the deck.
    float distance_to(vec3 p) const {
        float d=glm::distance(p,dock());
        if (ship) d=std::min(d,glm::distance(p,base+harbor::Ship::origin));
        return d;
    }
    void reset() {
        if (ship) {
            ship->body=ship->previous=glm::translate(mat4(1),base+harbor::Ship::origin);
            ship->visual=false;
        }
        for (int i=0;i<2;++i) {
            boats[i]=Vessel{};
            if (port==Port::Shoreside) boats[i].setup_yacht(base,i);
            else boats[i].setup(base,i==0);
        }
        active=simulated=false; tick=0; rider=-1; carried={};
    }
    void stop_bodies(PhysicsWorld& world) {
        if (ship) { ship->visual=ship->id!=0; ship->release(world); }
        for (auto& b:boats) {
            if (b.id) world.remove_body(b.id);
            b.id=0; b.handle=0;
        }
        simulated=false;
        tick=0;
    }
    void release(PhysicsWorld& world) {
        if (!active) return;
        stop_bodies(world);
        reset();
    }
    // One surface sample per vessel at 6 Hz, filtered between samples.
    // No collision bodies or rope iterations. Fade to the authored pose
    // before streaming out and resume the full solver from the visible pose.
    template<class Sample>
    void distant(float dt,float distance,Sample& sea) {
        const float fade=1.f-glm::smoothstep(380.f,530.f,distance);
        auto float_at=[&](auto& b,vec3 origin,float level,int i,float rate) {
            if (!tick)
                target[i]=fade>0.f ? fade*(sea(origin.x,origin.z).y-level) : 0.f;
            const float k=std::min(1.f,dt*rate);
            b.previous=b.body;
            const vec3 pos=glm::mix(vec3(b.body[3]),origin+vec3(0,target[i],0),k);
            const auto q=glm::normalize(glm::quat_cast(b.body));
            b.body=glm::mat4_cast(glm::normalize(glm::slerp(q,glm::quat(1,0,0,0),k)));
            b.body[3]=glm::vec4(pos,1);
        };
        for (int i=0;i<2;++i) {
            auto& b=boats[i];
            const vec3 home=base+b.berth;
            float_at(b,home,home.y,i,4.f);
            if (!tick) for (auto& line:b.lines) {
                const vec3 delta=point(b.body,line.eye)-line.pile;
                for (int j=1;j<=links;++j) {
                    const float u=float(j)/links;
                    line.p[j]=u*delta-vec3(0,1.36f*u*(1-u),0);
                    line.v[j]={};
                }
            }
        }
        if (ship) {
            if (!ship->visual) ship->body=glm::translate(mat4(1),base+harbor::Ship::origin);
            ship->visual=true;
            float_at(*ship,base+harbor::Ship::origin,base.y+harbor::Ship::level,2,1.35f);
        }
        tick=(tick+1)%20;
    }
    template<class Sample>
    void advance(PhysicsWorld& world,float dt,vec3 eye,bool enabled,Sample sea,vec2 wind) {
        const float distance=distance_to(eye);
        if (!enabled || distance>(active?620.f:540.f)) { release(world); return; }
        const bool returning=active;
        active=true;
        if (distance>(simulated?200.f:150.f)) {
            if (simulated) stop_bodies(world);
            distant(dt,distance,sea);
            return;
        }
        if (!simulated) {
            simulated=true;
            tick=0;
            for (auto& b:boats) {
                auto p=base+b.berth;
                b.spawn(world,returning?b.body[3].y:sea(p.x,p.z).y);
                if (!b.handle) { release(world); return; }
            }
        }
        // Sample at 30 Hz nearby and 10 Hz beyond the jetty. Integrate
        // forces and constraints every 120 Hz physics tick.
        const bool sample=tick%(distance<110.f?4:12)==0;
        tick=(tick+1)%120;
        for (auto& b:boats) b.forces(world,dt,sample,sea,wind);
        if (ship) ship->advance(world,base,dt,sample,sea,wind);
    }
    mat4 hull(int i) const {
        auto body=boats[i].body;
        body[3]-=glm::vec4(base,0);
        return glm::translate(body,-boats[i].berth);
    }
    net::Moorings capture(PhysicsWorld& world,double ms) const {
        net::Moorings packet;
        packet.stamp=uint32_t(ms);
        static_assert(links==12);
        for (int i=0;i<2;++i) {
            const auto& b=boats[i]; auto& h=packet.hulls[i];
            h.pos=vec3(b.body[3]); h.rotation=glm::normalize(glm::quat_cast(b.body));
            world.body_motion_h(b.handle,h.velocity,h.spin);
            for (int j=0;j<2;++j) std::copy_n(b.lines[j].p.begin(),links+1,h.rope[j]);
        }
        return packet;
    }
    void reconcile(PhysicsWorld& world,const net::Moorings& packet,double ms,float dt) {
        const float age=net::scene_age(ms,packet.stamp);
        if (!simulated || age>.5f || age<-.2f) return;
        for (int i=0;i<2;++i) {
            auto& b=boats[i]; const auto& h=packet.hulls[i];
            if (glm::distance(h.pos,base+b.berth)>20.f) continue;
            const float lead=glm::clamp(age,0.f,.2f);
            const auto target=h.pos+lead*h.velocity;
            const float mix=glm::distance(target,vec3(b.body[3]))>1.f?1.f:1.f-std::exp(-dt*20.f);
            const vec3 pos=glm::mix(vec3(b.body[3]),target,mix);
            auto rotation=h.rotation;
            if (glm::length(h.spin)>1e-4f) rotation=glm::angleAxis(lead*glm::length(h.spin),glm::normalize(h.spin))*rotation;
            auto q=glm::normalize(glm::slerp(glm::quat_cast(b.body),rotation,mix));
            world.set_body_pose_h(b.handle,pos,q,true);
            vec3 v{},w{};
            if (world.body_motion_h(b.handle,v,w)) world.set_body_motion_h(b.handle,glm::mix(v,h.velocity,mix),glm::mix(w,h.spin,mix));
            b.body=glm::mat4_cast(q); b.body[3]=glm::vec4(pos,1);
            for (int j=0;j<2;++j) for (int k=1;k<=links;++k) {
                auto& node=b.lines[j].p[k];
                node=glm::mix(node,h.rope[j][k]+(float(k)/links)*lead*h.velocity,mix);
            }
        }
    }
    mat4 rope(int index) const {
        const auto& b=boats[index/(2*links)];
        const auto& l=b.lines[(index/links)%2];
        return l.piece(index%links,point(b.body,l.eye),base);
    }

    // Player movement uses axis-aligned boxes. Cut the long deck into
    // short sections and evaluate its inclined top at the walker's feet.
    void walk(std::vector<collision::AABB>& out,vec3 player,vec3 feet,bool grounded,platform::Pending& ride) {
        int next=-1;
        auto deck=[&](const auto& b,int i,int axis,float reach) {
            if (glm::distance(player,vec3(b.body[3]))>reach) return;
            const vec3 normal=b.body[1];
            const auto local=point(glm::inverse(b.body),feet);
            for (const auto& box:b.boxes) {
                if (grounded && !ride.carry.on &&
                    platform::stands_on(b.previous,box.center,box.half_extents,feet,.26f)) {
                    next=i;
                    ride.carry=platform::carry(b.previous,b.body,feet);
                    ride.got_on=rider!=i;
                    carried=glm::mix(carried,ride.carry.move*120.f,.18f);
                    ride.vel=carried;
                }
                const int count=int(std::ceil(2*box.half_extents[axis]));
                vec3 h=box.half_extents;
                h[axis]/=count;
                const vec3 half=glm::abs(vec3(b.body[0]))*h.x+glm::abs(normal)*h.y+glm::abs(vec3(b.body[2]))*h.z;
                for (int j=0;j<count;++j) {
                    vec3 c=box.center;
                    c[axis]+=(2*j+1-count)*h[axis];
                    if (std::abs(local[axis]-c[axis])>h[axis]+4.f) continue;
                    const vec3 p=point(b.body,c);
                    vec3 hi=p+half;
                    vec3 top=glm::clamp(local,c-h,c+h);
                    top.y=c.y+h.y;
                    if (normal.y>.7f) hi.y=point(b.body,top).y;
                    out.push_back({p-half,hi});
                }
            }
        };
        for (int i=0;i<2;++i) deck(boats[i],i,0,15.f);
        if (ship && ship->id) deck(*ship,harbor::Ship::hull,2,52.f);
        if (next<0 && rider>=0 && !ride.carry.on) {
            ride.got_off=true; ride.vel=carried; carried={};
        }
        rider=next;
    }
};
} // namespace vibe::gannet
