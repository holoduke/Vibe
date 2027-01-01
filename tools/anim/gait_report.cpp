#include <chrono>
#include "anim/gait_harness.h"
#include "anim/lean_measure.h"
#ifdef VIBE_GAIT_MBRICKS
#include "anim/mbricks_model.h"
#include "anim/mbricks_planner.h"
#include <memory>
#endif
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <iostream>

using namespace vibe::anim;

static void export_frames(std::ostream& out,const AnimationSet& set,const std::vector<gait::Frame>& frames) {
    const auto& sk=set.runtime->skeleton();
    out << "frame,clip,switch,mirror,pivot,contact_l,contact_r,lock_l,lock_r,floor_l,floor_r,pop,yaw,x,y,z";
    std::vector<int> joints;
    for (auto name : {"Hips","Spine","Spine1","Spine2","Neck","Head","LeftShoulder","RightShoulder","LeftArm","RightArm","LeftForeArm","RightForeArm","LeftHand","RightHand","LeftUpLeg","RightUpLeg","LeftLeg","RightLeg","LeftFoot","RightFoot","LeftToeBase","RightToeBase"}) {
        const int j=sk.find(name);
        if (j<0) continue;
        joints.push_back(j);
        for (auto axis : {"x","y","z"}) out << ',' << name << '_' << axis;
    }
    out << ",walk_layer,run_layer,mbricks\n" << std::fixed << std::setprecision(5);
    int index=0;
    for (const auto& f : frames) {
        out << index++ << ',' << std::quoted(f.clip<0 ? "-" : set.runtime->clip(f.clip).name)
            << ',' << f.switched << ',' << f.mirrored << ',' << f.pivot
            << ',' << f.contact[0] << ',' << f.contact[1] << ',' << f.locked[0] << ',' << f.locked[1]
            << ',' << f.ground[0] << ',' << f.ground[1] << ',' << f.angular_pop
            << ',' << f.yaw << ',' << f.feet.x << ',' << f.feet.y << ',' << f.feet.z;
        for (int j : joints) {
            const auto v=f.model[j];
            out << ',' << v.x << ',' << v.y << ',' << v.z;
        }
        out << ',' << f.moving_aim[0] << ',' << f.moving_aim[1] << ',' << f.base_weight << '\n';
    }
}

static void inventory(const AnimationSet& set) {
    std::puts("clip,seconds,transition,entry_frames,left_support,right_support,mean_speed,turn_degrees");
    for (const auto& r : set.db.ranges()) {
        int left=0,right=0,n=0;
        double speed=0,turn=0;
        for (unsigned i=0;i<r.count;++i) {
            const auto& f=set.db.info(r.first+i);
            speed+=std::hypot(f.root_vel_x,f.root_vel_z);
            turn+=f.yaw_rate;
            if (i<r.head || i+r.tail>=r.count) continue;
            ++n;
            left+=f.contact==1;
            right+=f.contact==2;
        }
        std::cout << std::quoted(set.runtime->clip(r.clip).name) << ',' << r.count/set.db.sample_rate()
                  << ',' << bool(r.tags&kTagTransition) << ',' << n << ',' << left << ',' << right
                  << ',' << speed/std::max(1u,r.count) << ',' << glm::degrees(turn/set.db.sample_rate()) << '\n';
    }
}

int main(int argc, char** argv) {
    using namespace vibe::anim;
    AnimationSet set;
    std::string why;
    const char* pack = nullptr;
    for (int i=2; i<argc; ++i)
        if (std::string_view(argv[i]).starts_with("--motion-pack=")) pack = argv[i]+14;
    if (argc < 2 || !set.load(argv[1], &why, pack)) {
        std::fprintf(stderr, "Expected a .qanim path. %s\n", why.c_str());
        return 1;
    }
    std::fprintf(stderr, "%d clips, %zu jumps, strafe set %d, captured stance %d\n",
                 set.runtime->num_clips(), set.db.jumps().size(), int(set.db.has_tag(kTagStrafe)),
                 int(set.runtime->find_clip("lafan_aim_stand") >= 0));
    std::string only,frames_path,skin_path;
    bool face=false, details=false;
    gait::Options options;
    std::string mbricks_dir;      // --mbricks[=DIR]: the MotionBricks model drives the body where the policy lets it (docs/animation/motionbricks.md)
    for (int i=2;i<argc;++i) {
        const std::string arg=argv[i];
        if (arg.starts_with("--motion-pack=")) continue;
        if (arg=="--inventory") { inventory(set); return 0; }
        if (arg.starts_with("--skin=")) {
            skin_path=arg.substr(7);
            options.export_skin=true;
        }
        else if (arg.starts_with("--frames=")) frames_path=arg.substr(9);
        else if (arg.starts_with("--tune=") && arg.find(':')!=std::string::npos) {
            auto split=arg.find(':');
            options.tune.emplace_back(arg.substr(7,split-7),std::atof(argv[i]+split+1));
        }
        else if (arg=="--raw-action") options.raw_action=true;
        else if (arg=="--details") details=true;
        else if (arg=="--face") face=true;      // (how far the face looks up at worst, degrees, and when: the lean tests' measure)
        else if (arg=="--raw-contact") options.walk_contact=false;
        else if (arg=="--npc") options.player_tuning=options.player_layers=false;      // (what the NPC world's people run on)
        else if (arg=="--player") options.player_layers=true;      // (with the game's own player's weight layers)
        else if (arg.starts_with("--only=")) only=arg.substr(7);
        else if (arg=="--mbricks") mbricks_dir="assets/mbricks";
        else if (arg.starts_with("--mbricks=")) mbricks_dir=arg.substr(10);
        else if (arg.starts_with("--mbricks-mode=")) options.base_mode=std::atoi(argv[i]+15);
        else if (arg.starts_with("--pivot=")) options.tune.emplace_back("turn_pivot_time",std::atof(argv[i]+8));
        else if (arg.starts_with("--blend=")) options.inertial_halflife=std::atof(argv[i]+8);
        else { std::fprintf(stderr,"Unknown option %s\n",argv[i]); return 1; }
    }
    if (options.export_skin && (skin_path.empty() || frames_path.empty() || skin_path==frames_path)) {
        std::cerr << "Use --skin=FILE with --frames=CSV and --only=SCENARIO\n";
        return 1;
    }
    if (!mbricks_dir.empty()) {
#ifdef VIBE_GAIT_MBRICKS
        if (!mbricks::Model::files_present(mbricks_dir)) {
            std::cerr << "No MotionBricks weights in " << mbricks_dir << " (tools/anim/mbricks_weights.sh fetches them)\n";
            return 1;
        }
#else
        std::cerr << "This report was built without MotionBricks: configure with -DVIBE_GAIT_MBRICKS=ON\n";
        return 1;
#endif
    }
    std::printf("scenario,slide_cm_s,switches_s,flips_s,pop_cm,turn_peak_deg,turn_p99_deg,flights,air_s,off_ground_s,max_drop_m,pop_joint,turn_joint,top_clip%s%s\n",
        details ? ",slide_pairs,planted_pct,slide_peak_cm_s,turn_peak_s,hip_rms_cm,step_width_cm,cross_pct,landings,longest_off_ground_s,peak_s,peak_side,peak_clip,peak_clip_s,ground_delta_m,contact_conflicts,contact_claims,heel_pairs,heel_cm_s,toe_pairs,toe_cm_s,cpu_ms,pop_s,pop_frames" : "", face ? ",face_up_deg,face_up_s" : "");
    bool found=false;
    std::vector<gait::Scenario> preview;
    if (only.starts_with("kimodo_")) {
        options.preview_action = set.runtime->find_clip(only.c_str());
        if (options.preview_action < 0) { std::cerr << "Missing clip " << only << '\n'; return 1; }
        preview.push_back({only, .5f, set.runtime->clip(options.preview_action).duration, 0.f,
                           [](float){ gait::Keys k; k.aiming=true; return k; }});
    }
    for (const auto& sc : preview.empty() ? gait::scenarios() : preview) {
        if (!sc.name.starts_with(only)) continue;
        if (!frames_path.empty() && sc.name!=only) continue;
        found=true;
        std::vector<gait::Frame> frames;
#ifdef VIBE_GAIT_MBRICKS
        // One planner per scenario (its clock and buffer start with the run), synchronous: the same motion every run.
        std::unique_ptr<mbricks::Planner> planner;
        if (!mbricks_dir.empty()) {
            planner = std::make_unique<mbricks::Planner>(set, mbricks_dir, mbricks::Planner::default_threads(),
                                                         std::string("assets/character/mbricks_targets.qanim"), true);
            options.base_pose = [&planner](const gait::BaseTick& b) {
                mbricks::PlannerInput pi;
                pi.dt = b.in.dt;
                pi.world_from_model = b.world_from_model;
                pi.feet = b.in.position;
                pi.facing_yaw = b.in.facing_yaw;
                pi.velocity = b.in.velocity;
                pi.desired_velocity = b.in.desired_velocity;
                pi.crouch = b.in.crouch;
                pi.allowed = b.allowed;
                pi.preload = true;
                pi.teleported = b.in.teleported;
                pi.ground = b.ground;
                pi.ground_user = b.ground_user;
                return planner->tick(pi, b.shown);
            };
        }
#endif
        const auto start = std::chrono::steady_clock::now();
        const auto m = gait::run(set, sc, frames_path.empty() && !face ? nullptr : &frames, options);
        const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if (!frames_path.empty()) {
            if (options.export_skin) {
                const auto& sk=set.runtime->skeleton();
                std::ofstream skin(skin_path,std::ios::binary);
                skin << sk.size() << ' ' << std::setprecision(9) << sk.scale << '\n';
                for (const auto& name : sk.names) skin << name << '\n';
                // Column-major 3x4 affine transforms, final row implicit.
                for (const auto& f : frames)
                    for (const auto& m : f.skin)
                        for (int c=0;c<4;++c)
                            skin.write(reinterpret_cast<const char*>(&m[c][0]),3*sizeof(float));
                if (!skin.flush()) { std::cerr << "Cannot write " << skin_path << '\n'; return 1; }
            }
            std::ofstream out(frames_path);
            export_frames(out,set,frames);
            if (!out.flush()) { std::cerr << "Cannot write " << frames_path << '\n'; return 1; }
        }
        std::printf("%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%s,%s,%s", sc.name.c_str(),
                    m.slide,m.switches_ps,m.flips_ps,m.pop_cm,m.turn_pop,m.turn_pop_p99,
                    m.flights,m.air_s,m.off_ground_s,m.drop_max,m.pop_joint.c_str(),m.turn_pop_joint.c_str(),m.top_clip.c_str());
        if (details)
            std::printf(",%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.3f", m.slide_pairs, m.planted,
                        m.slide_worst, m.turn_pop_time, m.hip_rms, m.step_width, m.cross_pct, m.landings, m.off_ground_longest);
        if (details)
            std::printf(",%.4f,%d,%d,%.4f,%.4f,%d,%d,%d,%.3f,%d,%.3f,%.3f,%.3f,%d",
                        m.peak_time,m.peak_side,m.peak_clip,m.peak_clip_time,m.peak_ground_delta,
                        m.conflicts,m.claims,m.heel_pairs,m.heel_speed,m.toe_pairs,m.toe_speed,ms,m.pop_time,m.pop_frames);
        if (face) {
            const auto& rig=set.runtime->rig();
            const int el=set.face.eye[0], er=set.face.eye[1];
            const LeanNumbers rest=lean_raw(set.runtime->skeleton().rest_pos,rig,el,er);
            float up=-1e9f; size_t at=0;
            for (size_t i=0;i<frames.size();++i)
                if (const float f=lean_of(frames[i].model,rig,el,er,rest).face_up; f>up) { up=f; at=i; }
            std::printf(",%.2f,%.3f",up,at/60.f);
        }
        std::putchar('\n');
#ifdef VIBE_GAIT_MBRICKS
        if (planner) {
            const auto& st = planner->stats();
            std::fprintf(stderr, "[mbricks] %s: %s, %d calls (mean %.0f ms, max %.0f), %d late, %d hand-overs%s%s\n", sc.name.c_str(),
                         st.state == mbricks::PlannerStats::Ready ? "ready" : "NOT RUNNING", st.calls, double(st.mean_ms), double(st.max_ms),
                         st.late, st.handovers, st.why.empty() ? "" : ": ", st.why.c_str());
            if (st.state != mbricks::PlannerStats::Ready) return 1;
        }
#endif
    }
    if (!found) { std::cerr << "No matching scenario. --frames requires an exact --only name.\n"; return 1; }
}
