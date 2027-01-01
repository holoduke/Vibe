// Shooting the NPC world's people (split out of npc_world.cpp, 2026-11-27 review): a bolt against
// the people drawn on this screen (npc_bolt_hits), a hit shown at once and passed on (npc_hit,
// Event::NpcHit), the test hook that shoots somebody (npc_test_input), the network events about
// the people and their cars (npc_event), and the blood (spawn_blood, blood_update).
#include "engine/vk_engine/internal.h"
#include "engine/cpu_prof.h"
#include "engine/vk_engine/systems/body.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/party.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/net/net.h"
#include "engine/physics_world.h"
#include "engine/vk_engine/state/multiplayer.h"
#include "engine/vk_engine/state/people.h"
#include "engine/vk_engine/state/medic.h"
#include "engine/vk_engine/people/npc_reaction.h"
#include "engine/net/net_anim.h"
#include "engine/terrain.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/blood_particles.h"
#include "game/collision.h"
#include "anim/stagger.h"
#include "anim/hit_takes.h"
#include "anim/character_animator.h"
#include "game/body_hit.h"
#include "engine/world_sound.h"
#include "npc/npc.h"
#include "npc/armed.h"
#include "engine/solstice.h"
#include "npc/crowd.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace vibe {

// A bolt of ours against the station's people (combat.cpp, beside mp_bolt_hits): whoever is on
// foot or on a seat can be shot - by any player. The shooter decides the hit against what is
// drawn on the shooter's screen (as for players), shows it at once (npc_hit) and tells
// everybody (Event::NpcHit); every machine shows the same, and the machine whose NPC world is
// the world takes that person out of it.
// (2026-12-24, the owner: "shots at people often are not registered ... a pistol headshot from 10 m") What the crosshair is on may be
// SOMEBODY. Four things took a good shot past him: in third person it was aimed at the wall BEHIND him (the crosshair's ray saw only
// the physics: 40 cm beside a head at 10 m), from the hip the cone was wider than a head, the shooter's own walking was added to
// the bullet, and a bolt that met a wall behind him and came back within one frame was tested along the line to where it had bounced.
// Now this is asked first: the shot goes to that point (tps.cpp shot_aim, combat.cpp spread_shot_dir) and is settled at once.
bool InjurySys::person_aim(glm::vec3 a, glm::vec3 dir, float len, float pad, glm::vec3& at) {
    const glm::vec3 b = a + dir * len;
    float best = 2.0f;
    auto near_line = [&](glm::vec3 p) {
        const float s = std::clamp(glm::dot(p - a, dir), 0.0f, len);
        return glm::distance(p, a + dir * s) < 2.6f;
    };
    auto ask = [&](const MpAvatar* av, glm::vec3 origin, float yaw, bool seated, float low, float crouch) {
        if (av && av->die) return;
        bodyhit::Shape shape;
        if (!av || !eng.sys<BodySys>().avatar_shape(*av, shape)) shape.fallback(origin, yaw, seated, low, crouch);
        glm::vec3 p; float t;
        if (shape.aim(a, b, pad, p, t) && t < best) { best = t; at = p; }
    };
    if (eng.npc_) {
        for (size_t i = 0; i < eng.npc_views_.size() && i < hotel_cast::limit; ++i) {
            const auto& v = eng.npc_views_[i];
            if (v.kind != npc::Kind::Person || v.hidden || !near_line(v.pos)) continue;
            const bool crew = eng.medic_ && i >= npc::kMaxViews && v.id == i && eng.medic_->slot(v) >= 0;
            if (!crew && !hotel_cast::target(int(i))) continue;
            if ((i < npc::kMaxViews && eng.npc_gone_[i] > 0.f) || (hotel_cast::member(int(i)) && solstice::room().cast.at(int(i)).down)) continue;
            const MpAvatar* drawn = nullptr;
            for (const auto& av : eng.npc_bodies_) if (av.present && av.id == uint32_t(v.id) + 1u) { drawn = &av; break; }
            ask(drawn, v.pos, v.yaw, v.pose == npc::Pose::Sit, 0.f, 0.f);
        }
    }
    if (eng.net_)
        for (const auto& av : eng.mp_->avatars) {
            const glm::vec3 c(av.st.px, av.st.py, av.st.pz);
            if (!av.id || !av.present || av.dying_t >= 0.f || !near_line(c)) continue;
            const bool seated = av.ride > 0;
            ask(&av, seated ? av.eye - glm::vec3(0, .76f, 0) : c - glm::vec3(0, game::Player::kHalfExtents.y, 0), av.st.yaw, seated, 0.f, float(av.st.crouch));
        }
    if (best > 1.0f) return false;
    const float way = best * len;
    if (eng.physics_ && way > 0.1f && eng.physics_->raycast_shot(a, dir, way - 0.05f).hit) return false;       // (behind a wall)
    return true;
}

bool InjurySys::npc_bolt_hits(glm::vec3 a, glm::vec3 b, glm::vec3& hit, bool heavy, bool close) {
    if (static const bool lg = std::getenv("VIBE_LOG_NPC") != nullptr; lg) log::infof("[npc] bolt (%.2f %.2f %.2f) -> (%.2f %.2f %.2f), %zu views", a.x, a.y, a.z, b.x, b.y, b.z, eng.npc_views_.size());
    if (!eng.npc_ || eng.npc_views_.empty() || !(glm::dot(b-a,b-a)>1e-10f)) return false;
    const glm::vec3 lo = glm::min(a,b)-glm::vec3(1.5f,2.4f,1.5f);
    const glm::vec3 hi = glm::max(a,b)+glm::vec3(1.5f,1.4f,1.5f);
    auto nearby = [&](glm::vec3 p) {
        return glm::all(glm::greaterThanEqual(p,lo)) && glm::all(glm::lessThanEqual(p,hi));
    };
    int best = -1;
    float bt = 2.f;
    bodyhit::Site site;
    bool posed = false;
    auto test = [&](int agent, const MpAvatar* av, glm::vec3 origin, bool seated, float low) {
        if (av && av->die) return;
        bodyhit::Shape shape;
        const bool real = av && eng.sys<BodySys>().avatar_shape(*av,shape);
        if (!real) shape.fallback(origin,eng.npc_views_[agent].yaw,seated,low);
        const auto pose=eng.npc_views_[agent].pose;
        const bool moving=real && !seated && (pose==npc::Pose::Run || pose==npc::Pose::Walk);
        const auto contact = moving ? shape.traceMoving(a,b,glm::vec3(av->model[3]-av->prev_model[3])) :
                                      shape.trace(a,b);
        if (contact.fraction >= bt) return;
        bt = contact.fraction;
        best = agent;
        site = {contact.zone,heavy,close};
        posed = real;
    };
    for (size_t i = 0; i < eng.npc_views_.size() && i < hotel_cast::limit; ++i) {
        const auto& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Person || v.hidden || !nearby(v.pos)) continue;
        const int crew = eng.medic_ && i >= npc::kMaxViews && v.id == i ? eng.medic_->slot(v) : -1;
        if (crew < 0 && !hotel_cast::target(int(i))) continue;
        const bool hotel=hotel_cast::member(int(i));
        if ((i < npc::kMaxViews && eng.npc_gone_[i] > 0.f) ||
            (hotel && solstice::room().cast.at(int(i)).down)) continue;
        const MpAvatar* drawn = nullptr;
        for (const auto& av : eng.npc_bodies_)
            if (av.present && av.id == uint32_t(v.id)+1u) { drawn=&av; break; }
        const auto& injury = crew >= 0 ? eng.medic_->crew[crew].injury :
            hotel ? solstice::room().cast.at(int(i)).injury : eng.npc_injury_[i];
        test(int(i),drawn,v.pos,v.pose == npc::Pose::Sit,injury.person(v.id,v.look) ? injury.prone() : 0.f);
    }
    for (const MpAvatar& av : eng.npc_bodies_) {
        if (!av.present || !av.id || !nearby(av.eye)) continue;
        const int agent = av.id >= hotel_cast::driverBase ? int(av.id - hotel_cast::driverBase) : int(av.id) - 1;
        if (agent < 0 || size_t(agent) >= eng.npc_views_.size() || agent >= npc::kMaxViews) continue;
        if (av.id < hotel_cast::driverBase && (!eng.npc_views_[size_t(agent)].hidden ||
            eng.npc_views_[size_t(agent)].car >= eng.npc_views_.size())) continue;
        test(agent,&av,av.eye-glm::vec3(0,.76f,0),true,0.f);
    }
    if (best < 0) return false;
    hit = a + (b - a) * bt;
    const glm::vec3 dir = glm::normalize(b - a + glm::vec3(1e-6f, 0.0f, 0.0f));
    {   // (WANTED: somebody shot - three stars; an armed one, an officer or a soldier, four. A client's: the host counts it from its NpcHit)
        CPU_SCOPE("+hit-crime");
        const npc::View& v = eng.npc_views_[size_t(best)];
        const bool armed = npc::armed::armed_now(v) || npc::is_police(v.kind == npc::Kind::Car ? npc::driver_look(v.look, v.style) : v.look);
        eng.sys<CustodySys>().wanted_crime(eng.net_ ? eng.net_->id() : 0u, armed ? 3 : 2, hit, best);
    }
    if (std::getenv("VIBE_LOG_NPC")) log::infof("[npc] body contact %d zone %d posed %d heavy %d",best,int(site.zone),int(posed),int(heavy));
    { CPU_SCOPE("+hit-body"); npc_hit(best, hit, dir, true, site); }
    if (eng.net_) {
        net::Event e{};
        e.kind = net::Event::NpcHit; e.from = eng.net_->id(); e.to = uint32_t(best); e.v = site.wire();
        e.a[0] = hit.x; e.a[1] = hit.y; e.a[2] = hit.z; e.b[0] = dir.x; e.b[1] = dir.y; e.b[2] = dir.z;
        eng.net_->send_event(e);
    }
    eng.mp_->hitmark = 0.25f;
    return true;
}

// Somebody was shot - by this machine's player or (told by the network) by another's. Blood
// where it hit; the body that is drawn for that person here is told to fall (npc_pose hands it
// to the physics, each machine its own fall from the same pose); and the person leaves the NPC
// world: the authority's kill(), which the copies follow. Until a copy has followed, the person
// is kept from being drawn again beside their own body (npc_gone_).
void InjurySys::npc_hit(int agent, glm::vec3 hit, glm::vec3 dir, bool gradual, bodyhit::Site site, bool cabin_fire) {
    if (!eng.npc_ || size_t(agent) >= eng.npc_views_.size()) return;
    const npc::View& v = eng.npc_views_[size_t(agent)];
    const int crew = eng.medic_ && agent >= npc::kMaxViews && v.id == agent ? eng.medic_->slot(v) : -1;
    if (crew < 0 && !hotel_cast::target(agent)) return;
    const bool hotel=hotel_cast::member(agent);
    if (hotel && (v.hidden || v.kind!=npc::Kind::Person || solstice::room().cast.at(agent).down)) return;
    // Who: somebody on foot or on a seat; somebody in a car (hidden, with a car); or - `agent`
    // is a car - the driver of a car that drives with nobody of the NPC world at its wheel.
    const bool phantom = v.kind == npc::Kind::Car;
    const npc::View* car = phantom ? &v : (v.hidden && size_t(v.car) < eng.npc_views_.size()) ? &eng.npc_views_[v.car] : nullptr;
    if (phantom ? (v.hidden || v.pose != npc::Pose::Drive || eng.npc_nodriver_[agent] > 0.0f) : (v.hidden && !car)) return;       // (gone already: two players shot the same one)
    const uint32_t id = phantom ? hotel_cast::driverBase + uint32_t(v.id) : uint32_t(v.id) + 1u;
    auto& injury = crew >= 0 ? eng.medic_->crew[crew].injury :
        hotel ? solstice::room().cast.at(agent).injury : eng.npc_injury_[agent];
    if (hotel) { if (agent >= hotel_cast::party) eng.sys<PartySys>().party_frighten(hit); else solstice::room().frighten(hit); }
    const bool uniformed = npc::armed::armed_now(v) || npc::is_police(phantom ? npc::driver_look(v.look, v.style) : v.look);
    if (gradual) body_hit_sound(hit, site, uniformed);
    // Scripted deaths and destroyed vehicles bypass accumulated injury.
    const glm::vec3 offset = hit-v.pos;
    const float lateral = offset.x*std::cos(v.yaw) + offset.z*std::sin(v.yaw);
    for (const auto& av : eng.npc_bodies_)
        if (av.id == id && av.present && av.die) return;
    if (gradual && site.zone == bodyhit::Zone::None)
        site = bodyhit::estimate(offset.y+(v.pose == npc::Pose::Sit ? .89f : 0.f),lateral);
    // (WHAT IT TAKES OFF, game/gore.h: a limb that goes kills - not in a car's cabin)
    const float chance = gore::lot(hit.x, hit.y, hit.z);
    bool fatal = !gradual || injury.fatal((id << 8) | v.look, uniformed, offset.y, lateral, site);
    const int off = gradual && !car && !injury.gait.rise.active() ? injury.loss.strike(site) : -1;
    if (off >= 0) fatal = true;
    const bool rescue = !fatal && injury.needs_rescue();
    if (gradual && std::getenv("VIBE_LOG_NPC"))
        log::infof("[npc] wound %d zone %d damage %d, %s", agent,int(site.zone),injury.damage,
                   fatal ? "dead" : rescue ? "rescue" : "mobile");
    if (!fatal && !rescue) {
        const auto cue = injury.hits > 1 || !site.limb() ? reactions::Cue::Cry : reactions::Cue::Wince;
        const float h = v.pose == npc::Pose::Sit ? 1.17f : glm::mix(1.54f,.4f,injury.prone());
        npc_reaction(eng.world_sound_.get(),v,cue,car ? hit : v.pos+glm::vec3(0,h,0));
        spawn_blood(hit, dir, false, site);
        for (MpAvatar& av : eng.npc_bodies_)
            if (av.id == id && av.present && !av.die) {
                eng.sys<BodySys>().avatar_wound(av, hit, dir, site);
                // One event drives both the directional flinch and the
                // local joint response. Repeated contacts restart neither clip nor gait.
                av.hit_pos=hit;
                av.shot_site=site;
                av.hit_dir=dir;
                av.hit_power=1.f;
                av.hit_age=0.f;
                ++av.hit_seq;
                // carried off his place along the shot, as far as there is room (anim/stagger.h)
                if (!car && v.pose!=npc::Pose::Sit && npc::mood_of(v.mood)!=npc::Mood::Hide && injury.gait.low<.1f && injury.hits<2) {      // (crouched behind his cover: the flinch alone, no reeling upright)
                    glm::vec3 way(dir.x,0,dir.z);
                    if (glm::dot(way,way)>1e-4f) {
                        way=glm::normalize(way);
                        float far_m=anim::stagger::reach(site,std::abs(v.speed));
                        if (eng.physics_) if (const auto wall=eng.physics_->raycast_static(v.pos+glm::vec3(0,.9f,0),way,far_m+.45f); wall.hit) far_m=std::min(far_m,std::max(0.f,wall.distance-.45f));
                        const float now_at=anim::stagger::at(av.thrown_t);
                        if (now_at<.05f) { av.thrown=way*far_m; av.thrown_t=0.f; }
                        // ... with a motion of his own, when there is one for this hit (anim/hit_takes.h; npc_world.cpp plays it)
                        const glm::vec3 ahead(std::sin(v.yaw),0,-std::cos(v.yaw)), right(-ahead.z,0,ahead.x);
                        const float lateral=glm::dot(hit-v.pos,right);
                        const float side=site.limb() ? float(site.side()) : (std::abs(lateral)>.035f ? lateral : -glm::dot(dir,right))<0.f ? -1.f : 1.f;
                        const int kind=anim::reaction::choose(site,lateral,glm::dot(way,ahead),std::abs(v.speed),false,false,unsigned(id));
                        const auto pick=anim::hits::stand(kind,site,side,unsigned(id));
                        const int clip=pick.take && eng.anim_set_.ok() && v.act==npc::Act::None ? eng.anim_set_.runtime->find_clip(pick.take->clip) : -1;
                        if (clip>=0) {
                            av.reel=clip; av.reel_t=0.f; av.reel_mirror=pick.mirror; av.reel_new=true; av.thrown_t=1e9f;
                            injury.reeling=eng.anim_set_.runtime->clip(clip).duration;
                        }
                    }
                }
                break;
            }
        eng.npc_->threat(npc::Threat{hit, npc::crowd::kShotDb - 12.0f, npc::ThreatKind::Shot});
        return;
    }
    // Retain a low pose until the ragdoll has taken its initial joint transforms.
    const gore::Loss loss = injury.loss;
    const bool keep_pose = !car && injury.person(v.id,v.look) && injury.gait.low > .1f;
    if (!keep_pose) injury = {};
    if (!phantom && agent < npc::kMaxViews) eng.npc_->injury_pace(agent,0.f);
    if (!cabin_fire) spawn_blood(hit, dir, true, site);
    bool body = false;
    for (MpAvatar& av : eng.npc_bodies_)
        if (av.id == id && av.present) {
            if (!cabin_fire) eng.sys<BodySys>().avatar_wound(av, hit, dir, site, true);
            av.loss = {};
            if (gradual) av.loss = loss;                    // (also what a blast's first pellets did: the rest of it is still coming)
            if (const gore::Head head = gradual && !car ? gore::head_of(site, chance) : gore::Head::Whole; head != gore::Head::Whole) {
                av.head_damage.hits = head == gore::Head::Burst ? 3 : 2;
                if (head == gore::Head::Open) eng.sys<BodySys>().avatar_wound(av, hit, dir, site, true, true);
                spawn_blood(hit, dir, true, site, true);
            }
            av.shot_result = rescue ? MpAvatar::ShotResult::Rescue : MpAvatar::ShotResult::Dead;
            av.shot_site = site;
            av.die = true; av.hit_kind = 0; av.hit_pos = hit; av.hit_dir = dir; av.hit_power = 1.0f; av.hit_age = 0.0f;
            av.dying_st.yaw = v.yaw;
            av.dying_st.vx = car ? std::sin(car->yaw) * car->speed : 0.0f;       // (in a car: the body goes on as the car went)
            av.dying_st.vz = car ? -std::cos(car->yaw) * car->speed : 0.0f;
            body = true;
            break;
        }
    if (!body) {
        injury = {};
        if (crew >= 0) eng.medic_->fall(crew);
        else if (hotel) solstice::room().cast.at(agent).fall();
        else if (eng.npc_->replica()) (phantom ? eng.npc_nodriver_ : eng.npc_gone_)[agent] = 3.0f; else eng.npc_->kill(agent);
    }
    log::infof("[npc] %s %d %s at (%.1f, %.1f, %.1f)%s%s", phantom ? "the driver of car" : "person", agent, cabin_fire ? "caught in cabin fire" : "shot", hit.x, hit.y, hit.z, car && !phantom ? " in a car" : "", body ? "" : " (no body drawn: gone at once)");
}

// VIBE_TEST_NPC_SHOOT=<frame>[,<who>[,<skip>]]: at that frame the player turns to somebody of
// the NPC world and fires one shot - a real bolt out of the gun, so the whole way from the
// trigger to the body on the ground is what is tested (VIBE_TEST_NPC_KILL calls npc_hit
// itself). who 0: the nearest on foot or on a seat; 1: the nearest who sits in a car (aimed
// ahead of it by the bolt's flight time). 2: a paramedic on a call. 3: ten shots with the crosshair on heads. skip: after that many nearer ones. Called from
// loop_test_input, before the weapons.
void InjurySys::npc_test_input(InputFrame& in) {
    static const char* spec = std::getenv("VIBE_TEST_NPC_SHOOT");
    if (!spec || !eng.npc_) return;
    int at = 0, who = 0, skip = 0;
    std::sscanf(spec, "%d,%d,%d", &at, &who, &skip);
    if (who == 3) {
        // THE CROSSHAIR ON A HEAD: from 50 frames before `at` the view is turned until the crosshair - the camera's middle, in either
        // person - lies on the head of the nearest one 4 - 25 m off in plain sight, and a shot is fired; ten times, 50 frames apart.
        // The log counts the shots and whom they met. `skip` 1: the shooter strafes meanwhile; 2: from 9 m on; 3: both.
        static int shots = 0, seen = -1, fired_at = -1000;
        const int f = int(eng.frame_number_) - (at - 50);
        if (f < 0 || shots > 10) return;
        if (skip & 1) in.right = (f / 100) % 2 == 0, in.left = !in.right;
        const bool third = eng.tps_ && eng.sys<BodySys>().tps_active();
        const glm::vec3 eye = eng.player_.eye_position(), cam = third ? eng.sys<BodySys>().tps_camera_pos() : eye;
        glm::vec3 head; float reach = 25.0f; int agent = -1;
        for (const MpAvatar& a : eng.npc_bodies_) {
            if (!a.present || !a.id || a.id >= hotel_cast::driverBase || a.die) continue;
            const int i = int(a.id) - 1;
            if (size_t(i) >= eng.npc_views_.size() || eng.npc_views_[size_t(i)].hidden || (seen >= 0 && i != seen)) continue;
            bodyhit::Shape s;
            if (!eng.sys<BodySys>().avatar_shape(a, s)) continue;
            const auto& c = s.parts[size_t(bodyhit::Zone::Head)];
            const glm::vec3 h = 0.5f * (c.a + c.b);
            const float d = glm::distance(h, eye);
            if (d < ((skip & 2) ? 9.0f : 4.0f) || d > reach) continue;
            if (eng.physics_ && (eng.physics_->raycast(eye, (h - eye) / d, d - 0.3f).hit || eng.physics_->raycast(cam, glm::normalize(h - cam), glm::distance(h, cam) - 0.3f).hit)) continue;
            reach = d; head = h; agent = i;
        }
        if (agent < 0) { seen = -1; return; }
        seen = agent;
        const glm::vec3 d = glm::normalize(head - cam);
        eng.player_.yaw = std::atan2(d.x, -d.z);
        eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
        if (f - fired_at >= 50 && f % 50 == 0 && f > 0) {
            if (++shots > 10) return;
            fired_at = f; seen = -1;
            in.fire = in.fire_held = true;
            log::infof("[npc] test: headshot %d at person %d, %.1f m away, %s person, weapon %d", shots, agent, double(reach), third ? "third" : "first", int(eng.weapon_));
        }
        return;
    }
    if (int(eng.frame_number_) != at) return;
    const glm::vec3 eye = eng.player_.eye_position();
    struct Target { float d; glm::vec3 p, v; int agent; };
    std::vector<Target> ts;
    for (const MpAvatar& a : eng.npc_bodies_) {
        if (!a.present || !a.id) continue;
        const bool phantom = a.id >= hotel_cast::driverBase;
        const int agent = phantom ? int(a.id - hotel_cast::driverBase) : int(a.id) - 1;
        if (agent < 0 || size_t(agent) >= eng.npc_views_.size()) continue;
        const npc::View& v = eng.npc_views_[size_t(agent)];
        if (who == 2 && (!eng.medic_ || eng.medic_->slot(v) < 0)) continue;
        const bool in_car = phantom || v.hidden;
        if (in_car != (who == 1)) continue;
        const npc::View& mv = (!phantom && v.hidden && size_t(v.car) < eng.npc_views_.size()) ? eng.npc_views_[v.car] : v;
        const glm::vec3 p = in_car ? a.eye - glm::vec3(0.0f, 0.25f, 0.0f) : v.pos + glm::vec3(0.0f, v.pose == npc::Pose::Sit ? 0.45f : 1.25f, 0.0f);
        // (only somebody the bolt can reach: it is a body of the physics, and a table, a pane or a wall stops it)
        const float dist = glm::distance(p, eye);
        if (eng.physics_ && dist > 0.6f) { const auto h = eng.physics_->raycast(eye, (p - eye) / dist, dist); if (h.hit && h.distance < dist - 0.4f) continue; }
        ts.push_back({ dist, p, glm::vec3(std::sin(mv.yaw), 0.0f, -std::cos(mv.yaw)) * mv.speed, agent });
    }
    std::sort(ts.begin(), ts.end(), [](const Target& a, const Target& b) { return a.d < b.d; });
    if (size_t(skip) >= ts.size()) { log::warnf("[npc] test: nobody to shoot at (%zu %s)", ts.size(), who == 1 ? "in cars" : "on foot"); return; }
    const Target& t = ts[size_t(skip)];
    const glm::vec3 d = glm::normalize(t.p + t.v * (t.d / 220.0f) - eye);
    eng.player_.yaw = std::atan2(d.x, -d.z);
    eng.player_.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
    in.fire = true; in.fire_held = true;
    const auto near_hit = eng.physics_ ? eng.physics_->raycast(eye, d, 0.15f) : PhysicsWorld::RayHit{};
    log::infof("[npc] test: a shot at %s %d, %.1f m away, moving %.1f m/s (yaw %.3f pitch %.3f)%s; weapon %d, cooldown %.2f", who == 1 ? "somebody in car / person" : "person", t.agent, double(t.d), double(glm::length(t.v)), eng.player_.yaw, eng.player_.pitch,
               near_hit.hit ? " - BUT something is right in front of the muzzle: no bolt will leave" : "", int(eng.weapon_), double(eng.fire_cooldown_));
}

// From the network (multiplayer.cpp hands them over).
void InjurySys::npc_event(const net::Event& e) {
    if (!eng.npc_ || !eng.net_) return;
    // (a number is home's: while this player is among a place's own people, home's are not here to be struck - as whenever he is away)
    if (eng.sys<SectorPeopleSys>().here() && e.kind != net::Event::NpcCarTaken) return;
    if (e.kind == net::Event::NpcHit) {
        const glm::vec3 hit(e.a[0], e.a[1], e.a[2]), dir(e.b[0], e.b[1], e.b[2]);
        if (!std::isfinite(hit.x + hit.y + hit.z + dir.x + dir.y + dir.z)) return;
        // (car_hits.cpp: v >= 1 - car strike: b the panel velocity along the normal, a[0] closing speed, a[1] mass,
        //  v - 1 its front edge's height; v <= -1 - thrown by a blast: b the velocity it gives)
        if (e.v >= 1.0f) eng.sys<CarCrashSys>().npc_struck(int(e.to), dir, glm::clamp(hit.x, 0.0f, 80.0f), glm::clamp(hit.y, 300.0f, 40000.0f), glm::clamp(e.v - 1.0f, 0.3f, 3.0f), false, e.from);
        else if (e.v <= -1.0f) eng.sys<CarCrashSys>().npc_blasted(int(e.to), dir);
        else {
            // (WANTED: a client shot somebody - the host counts it; game/wanted.h Crime Kill / KillArmed)
            if (e.to < eng.npc_views_.size()) { const npc::View& v = eng.npc_views_[e.to]; eng.sys<CustodySys>().wanted_crime(e.from, (npc::armed::armed_now(v) || npc::is_police(v.kind == npc::Kind::Car ? npc::driver_look(v.look, v.style) : v.look)) ? 3 : 2, hit, int(e.to)); }
            npc_hit(int(e.to), hit, dir, true, bodyhit::Site::decode(e.v));
        }
    } else if (e.kind == net::Event::NpcHold) {
        if (eng.net_->role() == net::Role::Host) eng.npc_->hold(int(e.to), e.v > 0.5f, glm::vec3(e.a[0], e.a[1], e.a[2]), 6.0f);
    } else if (e.kind == net::Event::NpcCarTake) {
        // (the host's to answer; refused without a word when the car drove off meanwhile)
        if (eng.net_->role() == net::Role::Host && e.to < uint32_t(net::kMaxTakeView)) eng.sys<CarSeatsSys>().npc_remote_take(e);
    } else if (e.kind == net::Event::NpcCarPush) {
        eng.sys<CarCrashSys>().npc_car_push(e);
    } else if (e.kind == net::Event::NpcCarTaken) {
        const net::NpcCarTaken t = net::unpack_taken(e);
        if (eng.sys<CarSeatsSys>().npc_car_make(t) && t.taker == eng.net_->id() && eng.jeep_ && !eng.jeep_driving() && eng.jeep_ride_ < 0) {
            const bool in = eng.jeep_enter(int(t.car)); // only the vehicle assigned to this request
            log::infof("[jeep] the host gave us NPC car %d: number %d, in it %d", int(t.agent), int(t.car), int(in && eng.jeep_driving()));
        }
    }
}

// BLOOD (2026-12-01 rebuilt; the owner: "blood is sometimes stuck in the air ... low res ... dynamic
// fluid"). A shot throws a spurt of many small droplets - most out of the exit side in a cone, fast,
// some back at the shooter, a fine mist - each a little body of its own: gravity, air drag by its
// size (the fine ones slow and drift, the big ones fly), a ray against the world for where it lands.
// Where a droplet lands it becomes a splat: drawn out into a teardrop along the way it went when it
// struck at a slant, round when it fell straight, bigger the faster it hit. On a wall the larger
// ones RUN down (run_dir: gravity along the surface) and slow to a stop, leaving a trail with a bead
// at its end. A body that fell keeps bleeding from the wound (blood_wound, from corpse_spawn): a few
// spurts with the heart's beat, then drips that slow over 45 s - and where the drips land a POOL
// starts and grows with every drip that lands in it. Drawn by fx.cpp / fx_ribbon.frag kind 7: the
// droplets as lit spheres drawn out along their motion, the splats and pools with a wet surface
// (their thickness as a bump: a meniscus at the edge, a highlight of the sun and the sky in it),
// drying from glossy red to dull brown.
// WHY DROPS STOOD IN THE AIR (the fault fixed here): the drops' ray saw everything in the physics,
// the CORPSE layer too - the ragdoll's own capsules (the spray from the wound flies into the body
// made a frame later, or the body falling past), the kinematic boxes of the cars near a body (moved
// with the car, removed when the body goes) and the bodies' floors. A splat stays where it landed:
// on a capsule that then fell away, or a car that drove on, it hung in the air. Now the drops see
// only what does not move (PhysicsWorld::raycast_static) and the ground people walk on
// (people_ground: the paved pads, and the land beyond the home terrain, where the physics has no
// ground and the drops fell through). And blood is stepped every frame whatever the NPC world does
// (frame.cpp calls blood_update; it was inside npc_tick, which returns early off the home world or
// with no NPC world - a player's blood froze where it was).
// VIBE_LOG_BLOOD=1: every two seconds, how many fly, lie, run, pool and bleed.
// A bullet that goes into somebody (impact_audio.h): the skull, a plate carrier, or flesh through cloth.
void InjurySys::body_hit_sound(glm::vec3 at, bodyhit::Site site, bool plated) {
    if (eng.world_sound_) eng.world_sound_->impact(impact_audio::body(site.zone == bodyhit::Zone::Head, !site.limb() && site.zone != bodyhit::Zone::Head, plated), at);
}

void InjurySys::spawn_blood(glm::vec3 pos, glm::vec3 dir, bool fatal, bodyhit::Site site, bool burst) {
    if (!std::isfinite(pos.x + pos.y + pos.z)) return;
    auto fr = [&](float a, float b) { return frand_range(eng.spawn_rng_state_, a, b); };
    // (the flying ones are few at any time; the splats are many: the oldest go first past 1400)
    if (eng.blood_.size() > 1400) eng.blood_.erase(eng.blood_.begin(), eng.blood_.begin() + 300);
    // a frame round the bolt's way, for the cone
    const glm::vec3 d = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 s1 = glm::normalize(glm::cross(d, std::abs(d.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
    const glm::vec3 s2 = glm::cross(d, s1);
    const bool head = site.zone == bodyhit::Zone::Head;
    // Keep the initial spray in proportion to the mark, especially in a close view.
    // The particle renderer reserves radii above 9 cm for mist.
    const int n = burst ? 250 : head ? 54 : fatal ? 97 : site.distal() ? 28 : 53;
    const int mist_count = burst ? 22 : head ? 1 : fatal ? 3 : 1;
    const int pieces = (burst || site.heavy) && glm::distance(pos,eng.player_.eye_position()) < 50.f ?
        (burst ? 42 : head ? 4 : site.limb() ? (fatal ? 6 : 3) : 0) : 0;
    for (int i = 0; i < n; ++i) {
        Blood b;
        const bool mist = i < mist_count, back = !mist && i < mist_count + n/6;
        const float ang = fr(0.0f, 6.2831853f), spread = back ? fr(0.15f, 0.8f) : fr(0.0f, 0.5f) * fr(0.3f, 1.0f);
        const glm::vec3 cone = glm::normalize((back ? -d : d) + (s1 * std::cos(ang) + s2 * std::sin(ang)) * spread);
        b.pos = pos + glm::vec3(fr(-0.03f, 0.03f), fr(-0.03f, 0.03f), fr(-0.03f, 0.03f));
        // sizes: a power law - most droplets fine, a few large; the fine ones fastest (torn off the jet)
        const float u = fr(0.0f, 1.0f);
        b.size = mist ? fr(.092f, burst ? .125f : head ? .104f : fatal ? .155f : .114f) : burst ? .004f + .019f*u*u : .002f + (head ? .007f : .017f)*u*u;
        const float sp = back ? fr(0.6f, 2.2f) : fr(1.5f, 7.0f) * (1.15f - 0.4f * u);
        b.vel = cone * sp + glm::vec3(0.0f, fr(0.0f, 0.8f), 0.0f);
        b.life = mist ? (burst ? fr(.3f,.6f) : .35f) : 4.f;
        if (i >= n-pieces) {
            b.fragment = true;
            b.size = burst ? .007f + .031f*u*u : fr(.005f, head ? .010f : .013f);
            b.vel = d*fr(1.6f,5.f) + (s1*std::cos(ang)+s2*std::sin(ang))*fr(.7f,3.8f);
            b.vel.y += fr(.35f,2.1f);
        }
        if (burst) {
            const glm::vec3 fan=s1*std::cos(ang)+s2*std::sin(ang);
            b.vel += (fan*fr(.6f,5.2f)+glm::vec3(0,fr(.5f,5.4f),0))*(mist ? .55f : 1.f);      // (the world pulls at 25 m/s2)
            b.pos += fan*fr(0.f,.065f);
        }
        b.seed = fr(0.0f, 50.0f);
        eng.blood_.push_back(b);
    }
    // WHAT GOES OUT WITH THE BULLET: a narrow cone of larger drops, fast enough to reach a wall some metres behind him, where they
    // land long and run down.
    const int jet = burst ? 46 : fatal ? 26 : site.heavy ? 12 : 0;
    for (int i = 0; i < jet; ++i) {
        Blood b;
        const float ang = fr(0.0f, 6.2831853f), wide = fr(0.0f, 1.0f), u = fr(0.0f, 1.0f);
        b.pos = pos + d * fr(0.10f, 0.22f);
        b.vel = glm::normalize(d + (s1 * std::cos(ang) + s2 * std::sin(ang)) * (wide * wide * (burst ? 0.55f : 0.34f))) * fr(7.0f, burst ? 17.0f : 21.0f);
        b.size = 0.004f + 0.010f * u * u * u;
        b.life = 4.0f; b.seed = fr(0.0f, 50.0f);
        eng.blood_.push_back(b);
    }
}

void InjurySys::blood_wound(int corpse, int part, glm::vec3 local, float flow, glm::vec3 out) {
    if (corpse < 0 || size_t(corpse) >= eng.corpses_.size() || !eng.corpses_[size_t(corpse)].rag) return;
    if (eng.bleeders_.size() >= 12) eng.bleeders_.erase(eng.bleeders_.begin());
    Bleeder w;
    w.corpse = corpse; w.part = part; w.local = local; w.rag = eng.corpses_[size_t(corpse)].rag;
    w.life = frand_range(eng.spawn_rng_state_, 35.0f, 55.0f);
    w.next = 0.2f; w.pulse = flow > 1.0f ? 0.05f : 0.35f; w.flow = flow; w.out = out;
    eng.bleeders_.push_back(w);
}

void InjurySys::blood_update(float dt) {
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.1f);
    eng.blood_fluid_tick(dt);              // (the pools flow: blood_fluid_gpu.cpp)
    auto fr = [&](float a, float b) { return frand_range(eng.spawn_rng_state_, a, b); };
    // THE WOUNDS. Where the wound is now: the part's place and turn from the physics.
    for (Bleeder& w : eng.bleeders_) {
        w.t += dt;
        const Corpse* c = (w.corpse >= 0 && size_t(w.corpse) < eng.corpses_.size()) ? &eng.corpses_[size_t(w.corpse)] : nullptr;
        if (!c || c->rag != w.rag || !eng.physics_) { w.t = w.life + 1.0f; continue; }
        if (w.part==2 && c->av.head_damage.gone()) { w.t=w.life+1.f; continue; }
        if (c->car_pin) continue;          // (in a car's cabin: it bleeds into the seat - nothing to see from the road)
        glm::vec3 p; glm::quat q;
        if (!eng.physics_->ragdoll_part(c->rag, size_t(w.part), p, q)) { w.t = w.life + 1.0f; continue; }
        const glm::vec3 at = p + q * w.local;
        const glm::vec3 outw = glm::length(w.out) > 0.5f ? q * w.out : glm::length(w.local) > 1e-4f ? glm::normalize(q * w.local) : glm::vec3(0.0f, 1.0f, 0.0f);
        // spurts with the heart's beat, for the first few seconds, weaker each time
        const float spurts = 5.0f + 2.0f * (w.flow - 1.0f);
        if (w.t < spurts) {
            w.pulse -= dt;
            if (w.pulse <= 0.0f) {
                w.pulse += w.flow > 1.0f ? 0.55f : 0.85f;
                const float k = 1.0f - w.t / spurts;
                for (int i = 0; i < int(7.0f * w.flow); ++i) {
                    Blood b;
                    b.pos = at;
                    b.vel = glm::normalize(outw + glm::vec3(fr(-0.35f, 0.35f), fr(-0.1f, 0.45f), fr(-0.35f, 0.35f))) * fr(0.6f, 1.9f) * (0.4f + 0.6f * k) * (0.8f + 0.2f * w.flow);
                    b.size = fr(0.003f, 0.010f);
                    b.life = 4.0f; b.seed = fr(0.0f, 50.0f); b.from_wound = 3;      // (from_wound: the millilitres it carries - blood as a fluid)
                    eng.blood_.push_back(b);
                }
            }
        }
        // drips: often at first, slower as it ebbs
        w.next -= dt;
        if (w.next <= 0.0f) {
            const float k = std::clamp(w.t / w.life, 0.0f, 1.0f);
            w.next = glm::mix(0.10f, 1.6f, k * k) * fr(0.6f, 1.4f) / w.flow;
            Blood b;
            b.pos = at + outw * 0.01f;
            b.vel = outw * fr(0.05f, 0.25f) + glm::vec3(0.0f, -0.2f, 0.0f);
            b.size = fr(0.008f, 0.016f);
            b.life = 4.0f; b.seed = fr(0.0f, 50.0f); b.from_wound = uint8_t(glm::mix(14.0f, 2.0f, k));      // (a wound gives about a litre and a half, most of it in the first quarter minute)
            eng.blood_.push_back(b);
        }
    }
    eng.bleeders_.erase(std::remove_if(eng.bleeders_.begin(), eng.bleeders_.end(), [](const Bleeder& w) { return w.t > w.life; }), eng.bleeders_.end());

    // Couple only fresh liquid. Mist and dry decals never take part.
    // Newest first keeps the work bounded even when several bursts overlap.
    const bool fluid=eng.blood_fluid_on();
    if (fluid && !eng.blood_.empty()) {
        blood_particles::Spray spray;
        for (auto it=eng.blood_.rbegin();it!=eng.blood_.rend() && !spray.full();++it) {
            if (it->stain || it->fragment || it->size>.09f || it->t>.18f || it->life<=it->t) continue;
            spray.add(it->pos,it->vel,blood_particles::volume(it->size,it->from_wound));
        }
        spray.solve(dt);
    }

    // A splat lands: on a wall the larger ones run down; a wound's drip feeds the pool it falls in, or starts one.
    auto land = [&](Blood& d, glm::vec3 at, glm::vec3 nrm) {
        const float speed = glm::length(d.vel);
        d.pos = at;
        d.in_dir = speed > 1e-3f ? d.vel / speed : glm::vec3(0.0f, -1.0f, 0.0f);
        d.vel = nrm; d.stain = true; d.t = 0.0f;
        d.life = 120.0f;
        if (d.fragment) {
            // Settle solids on a floor. A wall contact becomes a small mark.
            if (nrm.y > .65f) { d.life=22.f; return; }
            d.fragment=false;
        }
        if (nrm.y > .6f && fluid) {
            // Small parcels can join an existing film without creating a grid.
            // Normal speed changes the footprint, never the incoming volume.
            const float m3=blood_particles::volume(d.size,d.from_wound);
            const float normalSpeed=std::max(0.f,-glm::dot(d.in_dir,nrm)*speed);
            const float radius=std::max(.02f,d.size*(1.2f+.1f*std::min(normalSpeed,8.f)));
            if (eng.blood_fluid_add(at,m3,radius,d.from_wound || m3>=3.e-6f)) {
                d.life=-1.f;
                return;
            }
        }
        if (d.from_wound && nrm.y > 0.6f) {
            // (into a pool within reach: it grows - its area by this drop's - and the drop is gone)
            for (Blood& o : eng.blood_) {
                if (!o.stain || o.grow <= 0.0f) continue;
                if (glm::distance(o.pos, at) < std::max(o.size, 0.06f) * 0.9f) {
                    o.max_size = std::min(1.1f, std::sqrt(o.max_size * o.max_size + 0.0045f));
                    o.life = 240.0f; o.t = std::min(o.t, 60.0f);           // (fed: fresh again)
                    d.life = -1.0f;
                    return;
                }
            }
            d.grow = 0.025f; d.max_size = 0.09f; d.size = 0.03f; d.life = 240.0f;
            return;
        }
        d.size *= fr(1.4f, 2.2f) * (1.0f + 0.08f * std::min(speed, 8.0f));
        const glm::vec3 g = glm::vec3(0.0f, -1.0f, 0.0f) - nrm * (-nrm.y);
        if (nrm.y < 0.6f && nrm.y > -0.3f && d.size > 0.012f && glm::length(g) > 0.3f) {
            d.run_dir = glm::normalize(g);
            d.run = fr(0.04f, 0.10f) + d.size * fr(4.0f, 12.0f);
            d.run_v = fr(0.10f, 0.25f);
        }
    };

    int flying = 0, frozen = 0;
    for (Blood& d : eng.blood_) {
        d.t += dt;
        if (d.stain && d.fragment) continue;
        if (d.stain) {
            if (d.grow > 0.0f && d.size < d.max_size) d.size = std::min(d.max_size, d.size + d.grow * dt * (1.0f - 0.7f * d.size / d.max_size));
            if (d.run > 0.0f) {
                // (running down: slows as it thins; it stops for good where it ran out)
                const float s = std::min(d.run, d.run_v * dt);
                d.run_len += s; d.run -= s;
                d.run_v = std::max(0.02f, d.run_v * (1.0f - 0.8f * dt));
            }
            // DRIED BLOOD (gpu_decals.cpp): three seconds before a stain of some size goes, a decal of
            // dried blood fades in where it lay (its final size; a run down a wall as a streak) and
            // stays ten minutes - the stain drawn here is gone by then.
            if (d.life > 3.0f && d.t >= d.life - 3.0f && d.t - dt < d.life - 3.0f && (d.size >= 0.012f || d.grow > 0.0f) && eng.gpu_decals_on()) {
                const glm::vec3 n = glm::length(d.vel) > 0.5f ? glm::normalize(d.vel) : glm::vec3(0.0f, 1.0f, 0.0f);
                glm::vec3 along = d.in_dir - n * glm::dot(d.in_dir, n);
                along = glm::length(along) > 0.1f ? glm::normalize(along) : glm::normalize(glm::cross(n, std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
                const glm::vec3 across = glm::cross(n, along);
                const float r = 0.55f * d.size;
                GpuDecalSpec s;
                s.c = d.pos; s.ax = along * (r * (d.grow > 0.0f ? 1.0f : 1.35f)); s.ay = n * std::max(0.08f, r); s.az = across * r;
                s.look = 10; s.flags = 1u | 4u;          // dried blood (decal_looks.glsl): colour, roughness
                s.ratio = 0.8f; s.seed = d.seed; s.life = 600.0f; s.fade_in = 3.0f; s.fade_out = 120.0f;
                eng.gpu_decal_add(s);
                if (d.run_len > 0.02f) {
                    const glm::vec3 rd = d.run_dir, rx = glm::normalize(glm::cross(n, rd));
                    s.c = d.pos + rd * (0.5f * d.run_len); s.ax = rd * (0.5f * d.run_len + 0.3f * d.size); s.az = rx * (0.22f * d.size + 0.002f);
                    s.ay = n * 0.08f; s.seed = d.seed + 3.0f;
                    eng.gpu_decal_add(s);
                }
            }
            continue;
        }
        ++flying;
        const bool mist = d.size > 0.09f;
        // gravity, and the air's drag: a force by the area, a mass by the volume - the fine droplets slow fast
        const glm::vec3 step=blood_particles::advance(d.vel,d.size,mist,dt);
        const float len = glm::length(step);
        if (mist) { d.pos += step; continue; }
        if (len < 1e-6f) { ++frozen; d.pos += step; continue; }
        if (eng.physics_) {
            // (something that moves in the way - a body, a car, a crate - takes the drop: it is not left as a
            //  splat that the thing then leaves hanging in the air; shot in a car, it stays in the car)
            const auto any = eng.physics_->raycast(d.pos, step / len, len + 0.02f);
            const auto h = any.hit ? eng.physics_->raycast_static(d.pos, step / len, len + 0.02f) : any;
            if (!d.fragment && any.hit && (!h.hit || h.distance > any.distance + 0.01f)) { d.t = d.life + 1.0f; continue; }
            if (h.hit) { land(d, d.pos + step / len * std::max(h.distance - 0.006f, 0.0f), glm::length(h.normal) > 0.5f ? glm::normalize(h.normal) : glm::vec3(0.0f, 1.0f, 0.0f)); continue; }
        }
        // (the ground people walk on: the pads, and the land where the physics has none)
        const glm::vec3 np = d.pos + step;
        float gy = eng.sys<CarGroundSys>().people_ground(np.x, np.z);
        // (and the asphalt: the road is drawn over the ground, up to its crown - splats under the ground's height were under the road)
        if (float rd = 0.0f, rh = 0.0f, rs = 0.0f; highway::nearest(np.x, np.z, 8.0f, rd, rh, rs) && rd < 5.6f) gy = std::max(gy, rh - highway::cross_fall(rd));
        if (np.y <= gy + 0.003f && d.pos.y >= gy - 0.25f) {
            const float e = 0.25f;
            const glm::vec3 n = glm::normalize(glm::vec3(eng.sys<CarGroundSys>().people_ground(np.x - e, np.z) - eng.sys<CarGroundSys>().people_ground(np.x + e, np.z), 2.0f * e,
                                                         eng.sys<CarGroundSys>().people_ground(np.x, np.z - e) - eng.sys<CarGroundSys>().people_ground(np.x, np.z + e)));
            land(d, glm::vec3(np.x, gy + 0.008f, np.z), n);      // (a little over the walked ground: the paving as drawn can lie a few mm higher)
            continue;
        }
        d.pos = np;
    }
    eng.blood_.erase(std::remove_if(eng.blood_.begin(), eng.blood_.end(), [](const Blood& d) { return d.t > d.life; }), eng.blood_.end());
    if (static const bool lg = std::getenv("VIBE_LOG_BLOOD") != nullptr; lg && eng.frame_number_ % 120 == 0) {
        int pools = 0, runs = 0;
        float biggest = 0.0f;
        for (const Blood& d : eng.blood_) { if (d.stain && d.grow > 0.0f) { ++pools; biggest = std::max(biggest, d.size); } if (d.stain && d.run_len > 0.0f) ++runs; }
        log::infof("[blood] %d flying (%d not moving), %zu lying, %d running down, %d pools (biggest %.2f m), %zu wounds bleeding",
                   flying, frozen, eng.blood_.size() - size_t(flying), runs, pools, double(biggest), eng.bleeders_.size());
    }
}


}  // namespace vibe
