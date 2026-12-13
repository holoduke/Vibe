#include "anim/offline/strafe_set.h"

#include "anim/offline/bvh.h"
#include "anim/offline/motion_build.h"
#include "anim/skeleton_def.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace vibe::anim::offline {

namespace {

const char* kDirNames[8] = { "f", "fr", "r", "br", "b", "bl", "l", "fl" };

int dir_index(const std::string& s) {
    for (int i = 0; i < 8; ++i) if (s == kDirNames[i]) return i;
    return -1;
}

// The root's ground speed per frame (m/s, a window of +-3 frames).
std::vector<float> ground_speed(const RawClip& c) {
    std::vector<float> s(size_t(c.frames), 0.0f);
    for (int f = 0; f < c.frames; ++f) {
        const int a = std::max(f - 3, 0), b = std::min(f + 3, c.frames - 1);
        const glm::vec3 d = c.at(b, 0).t - c.at(a, 0).t;
        s[size_t(f)] = std::sqrt(d.x * d.x + d.z * d.z) * c.info.sample_rate / float(std::max(b - a, 1));
    }
    return s;
}

// The facing's angle in the world: 0 along -z, + toward +x (to the right, as the player's yaw).
float facing_angle(const glm::quat& r) {
    const glm::vec3 f = r * glm::vec3(0.0f, 0.0f, -1.0f);
    return std::atan2(f.x, -f.z);
}
float wrap(float a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

// Over frames [a, b): the travel's world angle (as facing_angle), the facing's mean angle (unwrapped about the first), and how
// far the facing turns from the first half's mean to the second half's.
struct PathStat { float travel = 0.0f, facing = 0.0f, turn = 0.0f, speed = 0.0f; };
PathStat path_stat(const RawClip& c, int a, int b) {
    PathStat p;
    b = std::min(b, c.frames);
    if (b - a < 2) return p;
    const glm::vec3 d = c.at(b - 1, 0).t - c.at(a, 0).t;
    p.travel = std::atan2(d.x, -d.z);
    p.speed = std::sqrt(d.x * d.x + d.z * d.z) * c.info.sample_rate / float(b - 1 - a);
    const float f0 = facing_angle(c.at(a, 0).r);
    double s = 0.0, s1 = 0.0, s2 = 0.0;
    const int mid = (a + b) / 2;
    for (int f = a; f < b; ++f) {
        const float x = f0 + wrap(facing_angle(c.at(f, 0).r) - f0);
        s += x;
        (f < mid ? s1 : s2) += x;
    }
    p.facing = float(s / double(b - a));
    p.turn = std::fabs(float(s2 / double(b - mid) - s1 / double(std::max(mid - a, 1))));
    return p;
}

}  // namespace

bool strafe_take(const std::string& stem, StrafeTake& t) {
    // sw_<a>_<b>_s<seed>
    if (stem.rfind("sw_", 0) != 0) return false;
    const size_t s = stem.rfind("_s");
    if (s == std::string::npos || s + 2 >= stem.size() || s < 4) return false;
    // (a trailing "m": a clip the cook mirrored from the other side - its name already says its own direction)
    const size_t digits_end = stem.back() == 'm' ? stem.size() - 1 : stem.size();
    if (digits_end <= s + 2) return false;
    for (size_t i = s + 2; i < digits_end; ++i) if (stem[i] < '0' || stem[i] > '9') return false;
    const std::string mid = stem.substr(3, s - 3), seed = stem.substr(s + 1);
    const size_t u = mid.find('_');
    if (u == std::string::npos) return false;
    const std::string a = mid.substr(0, u), b = mid.substr(u + 1);
    t = StrafeTake{};
    t.tags = kTagLocomotion | kTagStrafe;
    if (a == "walk" || a == "brisk" || a == "jog") {
        t.kind = StrafeKind::Loop;
        t.gait = a == "walk" ? 0 : a == "brisk" ? 1 : 2;
        t.dir = dir_index(b);
        if (t.dir < 0) return false;
    } else if (a == "start" || a == "stop") {
        t.kind = a == "start" ? StrafeKind::Start : StrafeKind::Stop;
        t.dir = dir_index(b);
        if (t.dir < 0) return false;
        t.tags |= kTagTransition;
    } else if (a == "plant") {
        t.kind = StrafeKind::Plant;
        if (b == "lr") t.dir = 2;
        else if (b == "rl") t.dir = 6;
        else if (b == "fb") t.dir = 4;
        else if (b == "bf") t.dir = 0;
        else return false;
        t.tags |= kTagTransition;
    } else return false;
    t.name = "loco_strafe_" + a + "_" + b + "_" + seed;
    return true;
}

float stance_slide_cms(const SkeletonDef& skel, const RawClip& c) {
    const int lf = skel.find("LeftFoot"), rf = skel.find("RightFoot");
    if (lf < 0 || rf < 0 || c.frames < 2) return 0.0f;
    std::vector<glm::quat> rot;
    std::vector<glm::vec3> pos;
    glm::vec3 pl{}, pr{}, proot{};
    double sum = 0.0;
    int n = 0;
    const float rate = c.info.sample_rate;
    for (int f = 0; f < c.frames; ++f) {
        clip_fk(skel, c, f, rot, pos);
        const glm::vec3 l = pos[size_t(lf)], r = pos[size_t(rf)], ro = c.at(f, 0).t;
        if (f > 0) {
            auto gs = [&](glm::vec3 a, glm::vec3 b) { const glm::vec3 d = b - a; return std::sqrt(d.x * d.x + d.z * d.z) * rate; };
            if (gs(proot, ro) > 0.3f) { sum += std::min(gs(pl, l), gs(pr, r)); ++n; }
        }
        pl = l; pr = r; proot = ro;
    }
    return n ? float(sum / n * 100.0) : 0.0f;
}

int find_strafe_loop(const SkeletonDef& skel, const RawClip& c, int first, int end, int min_frames, int max_frames, int* at, float* seam_deg) {
    end = std::min(end, c.frames);
    first = std::max(first, 0);
    if (end - first <= min_frames) return 0;
    // the legs and the hips: what the aim grid does not override
    std::vector<int> js;
    for (const char* n : { "Hips", "LeftUpLeg", "LeftLeg", "LeftFoot", "RightUpLeg", "RightLeg", "RightFoot", "Spine" }) {
        const int j = skel.find(n);
        if (j >= 0) js.push_back(j);
    }
    const int hips = skel.find("Hips");
    const float rate = c.info.sample_rate;
    auto vel = [&](int f) {      // the root's velocity in its own frame
        const int a = std::max(f - 1, 0), b = std::min(f + 1, c.frames - 1);
        const glm::vec3 d = (c.at(b, 0).t - c.at(a, 0).t) * (rate / float(std::max(b - a, 1)));
        return glm::inverse(c.at(f, 0).r) * d;
    };
    auto ang = [](const glm::quat& p, const glm::quat& q) { return 2.0f * std::acos(std::min(1.0f, std::fabs(glm::dot(p, q)))); };
    float best = 1e30f, best_seam = 0.0f;
    int best_a = -1, best_len = 0;
    for (int len = min_frames; len <= max_frames; ++len) {
        for (int a = first; a + len < end; ++a) {
            const int b = a + len;
            if (c.contact[size_t(a) * 2] != c.contact[size_t(b) * 2] || c.contact[size_t(a) * 2 + 1] != c.contact[size_t(b) * 2 + 1]) continue;
            float cost = 0.0f, worst = 0.0f;
            for (int j : js) {
                const float d = ang(c.at(a, j).r, c.at(b, j).r);
                cost += d * d;
                worst = std::max(worst, d);
            }
            if (hips >= 0) { const float dh = c.at(a, hips).t.y - c.at(b, hips).t.y; cost += dh * dh * 100.0f; }
            const glm::vec3 dv = vel(a) - vel(b);
            cost += 0.25f * (dv.x * dv.x + dv.z * dv.z);
            cost *= 1.0f - 0.15f * float(len - min_frames) / float(std::max(max_frames - min_frames, 1));      // (longer a little preferred)
            if (cost < best) { best = cost; best_a = a; best_len = len; best_seam = worst; }
        }
    }
    if (best_a < 0) return 0;
    if (at) *at = best_a;
    if (seam_deg) *seam_deg = glm::degrees(best_seam);
    return best_len;
}

RawClip mirror_clip(const SkeletonDef& skel, const RawClip& c) {
    // (the runtime's mirror_pose on every frame: reflection in x = 0, each joint takes its partner's; the root's travel too)
    const Rig rig = make_rig(skel);
    RawClip m = c;
    for (int f = 0; f < c.frames; ++f)
        for (int j = 0; j < c.joints; ++j) {
            const Transform& s = c.at(f, rig.mirror[size_t(j)]);
            m.at(f, j).t = glm::vec3(-s.t.x, s.t.y, s.t.z);
            m.at(f, j).r = glm::quat(s.r.w, s.r.x, -s.r.y, -s.r.z);
        }
    if (c.contact.size() == size_t(c.frames) * 2)
        for (int f = 0; f < c.frames; ++f) { m.contact[size_t(f) * 2] = c.contact[size_t(f) * 2 + 1]; m.contact[size_t(f) * 2 + 1] = c.contact[size_t(f) * 2]; }
    return m;
}

RawClip unroll_loop(const RawClip& c, int a, int len, int reps) {
    RawClip o = sub_clip(c, a, a + len + 1);      // (+1: frame a + len, the seam's other side)
    const int J = c.joints;
    // the seam spread over the loop: frame k gets k / len of the turn (and the hips' offset) that takes frame len to frame 0,
    // so frame len becomes frame 0 again (the root keeps its own path)
    std::vector<glm::quat> d(static_cast<size_t>(J), glm::quat(1, 0, 0, 0));
    for (int j = 1; j < J; ++j) d[size_t(j)] = glm::normalize(o.at(0, j).r * glm::conjugate(o.at(len, j).r));
    const glm::vec3 dh = o.at(0, 1).t - o.at(len, 1).t;
    for (int k = 1; k <= len; ++k) {
        const float w = float(k) / float(len);
        for (int j = 1; j < J; ++j) {
            glm::quat q = d[size_t(j)];
            if (q.w < 0.0f) q = -q;
            Transform& t = o.at(k, j);
            t.r = glm::normalize(glm::slerp(glm::quat(1, 0, 0, 0), q, w) * t.r);
        }
        o.at(k, 1).t += dh * w;
    }
    // laid end to end: each copy's root carried on by the loop's travel and turn
    const glm::vec3 step = o.at(len, 0).t - o.at(0, 0).t;
    const glm::quat turn = glm::normalize(o.at(len, 0).r * glm::conjugate(o.at(0, 0).r));
    RawClip u = o;
    u.frames = reps * len + 1;
    u.local.resize(size_t(u.frames) * size_t(J));
    u.contact.assign(size_t(u.frames) * 2, 0);
    glm::vec3 base(0.0f);
    glm::quat rot(1, 0, 0, 0);
    for (int r = 0, f = 0; r < reps; ++r) {
        for (int k = 0; k < len || (r == reps - 1 && k == len); ++k, ++f) {
            for (int j = 0; j < J; ++j) u.at(f, j) = o.at(k, j);
            Transform& rt = u.at(f, 0);
            rt.t = base + rot * (o.at(k, 0).t - o.at(0, 0).t);
            rt.r = glm::normalize(rot * o.at(k, 0).r);
            if (f > 0 && glm::dot(rt.r, u.at(f - 1, 0).r) < 0.0f) rt.r = -rt.r;
            for (int j = 1; j < J; ++j) if (f > 0 && glm::dot(u.at(f, j).r, u.at(f - 1, j).r) < 0.0f) u.at(f, j).r = -u.at(f, j).r;
            if (o.contact.size() == size_t(o.frames) * 2) { u.contact[size_t(f) * 2] = o.contact[size_t(k) * 2]; u.contact[size_t(f) * 2 + 1] = o.contact[size_t(k) * 2 + 1]; }
        }
        base += rot * step;
        rot = glm::normalize(turn * rot);
    }
    u.info.duration = float(u.frames - 1) / c.info.sample_rate;
    return u;
}

void turn_facing(RawClip& c, float angle) {
    // quat_yaw(a) turns -z toward -x (to the left) for a > 0: to the right is -angle
    const glm::quat q = quat_yaw(-angle), qi = glm::conjugate(q);
    const int hips = 1;      // (the hips hang directly under the root: retarget_bvh checks it)
    for (int f = 0; f < c.frames; ++f) {
        Transform& r = c.at(f, 0);
        r.r = glm::normalize(q * r.r);
        Transform& h = c.at(f, hips);
        h.t = qi * h.t;
        h.r = glm::normalize(qi * h.r);
    }
}

bool cook_strafe_clips(const std::string& dir, const SkeletonDef& skel, const CompressParams& cp, const StrafeParams& sp,
                       std::vector<RawClip>& raw, std::vector<std::vector<uint8_t>>& blobs, StrafeStats& st, const CookLog& log,
                       std::string* why) {
    auto fail = [&](const std::string& m) { if (why) *why = m; return false; };
    if (skel.parents.size() < 2 || skel.parents[1] != 0 || skel.find("Hips") != 1) return fail("the skeleton's hips are not joint 1 under the root");
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.is_regular_file() && e.path().extension() == ".bvh") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    RetargetParams rp = smplh_params();
    raw.clear();
    blobs.clear();
    for (const auto& fp : files) {
        StrafeTake tk;
        if (!strafe_take(fp.stem().string(), tk)) continue;
        if (tk.kind == StrafeKind::Loop && tk.gait == 2 && !sp.jogs) continue;      // (StrafeParams::jogs)
        ++st.takes;
        StrafeReport rep;
        rep.name = tk.name;
        auto leave = [&](const std::string& w) { rep.why = w; ++st.left_out; if (log) log(rep.name + ": LEFT OUT - " + w); st.reports.push_back(rep); };
        Bvh bvh;
        std::string e;
        if (!load_bvh(fp.string(), bvh, &e)) { leave("unreadable: " + e); continue; }
        RawClip whole;
        if (!retarget_bvh(bvh, 0, bvh.frames, skel, rp, whole, &e)) { leave("retarget: " + e); continue; }
        const float rate = whole.info.sample_rate;
        const int n = whole.frames;
        // ---- which frames ----
        const std::vector<float> spd = ground_speed(whole);
        std::vector<float> sorted(spd.begin() + n / 2, spd.end());
        std::sort(sorted.begin(), sorted.end());
        const float steady = sorted.empty() ? 0.0f : sorted[sorted.size() / 2];
        int a = 0, b = n;
        int path_a = 0, path_b = n;      // (the frames the travel's way is measured over)
        if (tk.kind == StrafeKind::Start) {
            float peak = *std::max_element(spd.begin(), spd.end());
            int on = 0;
            while (on < n && spd[size_t(on)] < 0.25f * peak) ++on;
            a = std::max(0, on - int(0.4f * rate));
            b = std::min(n, on + int(1.6f * rate));
            path_a = on; path_b = b;
        } else if (tk.kind == StrafeKind::Stop) {
            float peak = *std::max_element(spd.begin(), spd.end());
            int off = n - 1;
            while (off > 0 && spd[size_t(off)] < 0.25f * peak) --off;
            a = std::max(0, off - int(1.6f * rate));
            b = std::min(n, off + int(0.7f * rate));
            path_a = a; path_b = off;
        } else if (tk.kind == StrafeKind::Plant) {
            a = int(sp.loop_skip_s * rate);
            path_a = std::max(a, n - int(1.0f * rate));
        } else {
            path_a = int(sp.loop_skip_s * rate);
        }
        // ---- the feet: pinned, legs solved; strict contacts ----
        rep.slide_raw = stance_slide_cms(skel, whole);
        SkateCleanupParams skp;
        skp.min_speed = 0.35f;
        clean_foot_skate(skel, whole, skp);
        relabel_contacts_strict(skel, whole);
        // ---- the loop ----
        if (tk.kind == StrafeKind::Loop) {
            // only where it goes at its pace: the longest run of frames at 60 % of its 70th-percentile speed or more (a take
            // that stops moving after a few steps loops its standing end otherwise)
            const int lo = int(sp.loop_skip_s * rate), hi = n - 2;
            std::vector<float> ss(spd.begin() + lo, spd.begin() + hi);
            std::sort(ss.begin(), ss.end());
            const float pace = ss.empty() ? 0.0f : ss[ss.size() * 7 / 10];
            int run_a = lo, run_b = lo;
            for (int f = lo; f < hi;) {
                if (spd[size_t(f)] < 0.6f * pace) { ++f; continue; }
                int g = f;
                while (g < hi && spd[size_t(g)] >= 0.6f * pace) ++g;
                if (g - f > run_b - run_a) { run_a = f; run_b = g; }
                f = g;
            }
            int at = 0;
            float seam = 0.0f;
            const int len = find_strafe_loop(skel, whole, run_a, run_b, int(sp.loop_min_s * rate), int(sp.loop_max_s * rate), &at, &seam);
            if (len <= 0) { leave("no loop (no two moments with the same feet down)"); continue; }
            rep.seam = seam;
            a = at; b = at + len;
        }
        // ---- the facing: the take's travel made its direction exactly ----
        // (a loop: over the loop itself - its travel can differ from the whole take's by 10 - 15 degrees; the turn moves the root
        //  and the hips only, so the pinned feet and the loop found above stay as they are)
        if (tk.kind == StrafeKind::Loop) { path_a = a; path_b = b + 1; }
        const PathStat ps = path_stat(whole, path_a, path_b);
        const float fix = wrap(ps.travel - strafe_dir_angle(tk.dir) - ps.facing);
        rep.facing_fix = glm::degrees(fix);
        if (std::fabs(fix) > sp.max_facing_fix) { leave("travels " + std::to_string(int(glm::degrees(wrap(ps.travel - ps.facing)))) + " deg from its facing, not its direction"); continue; }
        turn_facing(whole, fix);
        // (a loop: one or two strides, laid end to end to at least loop_unroll_s - the search never jumps into a range's last second
        //  (its path features end there), so a 1-s loop alone could never be entered)
        const int reps = tk.kind == StrafeKind::Loop ? std::max(2, int(std::ceil(sp.loop_unroll_s * rate / float(b - a)))) : 1;
        RawClip c = tk.kind == StrafeKind::Loop ? unroll_loop(whole, a, b - a, reps) : (a == 0 && b == n) ? whole : sub_clip(whole, a, b);
        rep.first = a;
        rep.frames = c.frames;
        c.info.name = tk.name;
        c.info.loop = tk.kind == StrafeKind::Loop;
        c.info.tags = tk.tags;
        c.info.provenance = std::string(kStrafeProvenance) + " " + fp.filename().string() + " frames " + std::to_string(a) + ".." + std::to_string(b - 1) +
                            (tk.kind == StrafeKind::Loop ? " (a loop, laid " + std::to_string(reps) + " times end to end)" : "");
        c.info.licence = kStrafeLicence;
        if (cp.limit_joints) { spread_pops(skel, c); limit_joints(skel, c); }
        relabel_contacts_strict(skel, c);
        // ---- the checks ----
        const PathStat cs = tk.kind == StrafeKind::Loop ? path_stat(whole, a, b + 1) : path_stat(c, 0, c.frames);      // (a loop: once round)
        rep.speed = cs.speed;
        rep.turn = glm::degrees(cs.turn);
        const TakePosture tp = take_posture(skel, c);
        rep.trunk = tp.trunk_mean;
        rep.knee = tp.knee_mean;
        rep.bent = tp.bent_share;
        int fl = 0;
        for (int f = 0; f < c.frames; ++f) if (!c.contact[size_t(f) * 2] && !c.contact[size_t(f) * 2 + 1]) ++fl;
        rep.flight = float(fl) / float(std::max(c.frames, 1));
        rep.slide = stance_slide_cms(skel, c);
        char line[300];
        std::snprintf(line, sizeof(line), "%-30s %4d fr (from %3d) %5.2f m/s  fix %+5.1f  turn %4.1f  trunk %4.1f knee %4.1f bent %4.1f%%  flight %4.1f%%  slide %4.1f -> %4.1f cm/s  seam %4.1f",
                      rep.name.c_str(), rep.frames, rep.first, double(rep.speed), double(rep.facing_fix), double(rep.turn), double(rep.trunk), double(rep.knee),
                      100.0 * double(rep.bent), 100.0 * double(rep.flight), double(rep.slide_raw), double(rep.slide), double(rep.seam));
        if (tk.kind == StrafeKind::Loop) {
            const float* band = tk.gait == 2 ? sp.jog_speed : sp.walk_speed;
            if (rep.speed < band[0] || rep.speed > band[1]) { leave(std::string(line) + "  (speed out of its band)"); continue; }
            if (tk.gait < 2 && rep.flight > sp.max_walk_flight) { leave(std::string(line) + "  (flight at a walk)"); continue; }
            if (rep.seam > sp.max_seam_deg) { leave(std::string(line) + "  (no clean loop)"); continue; }
        }
        if (cs.turn > sp.max_turn) { leave(std::string(line) + "  (the facing turns: a curve)"); continue; }
        if (rep.trunk > sp.max_trunk) { leave(std::string(line) + "  (leans over)"); continue; }
        if (rep.knee > sp.max_knee) { leave(std::string(line) + "  (knees too bent)"); continue; }
        const ClipReport cr = validate_clip(skel, c);
        if (!cr.ok) { leave(std::string(line) + "  (" + cr.errors + ")"); continue; }
        std::vector<uint8_t> blob;
        if (!build_runtime_clip(skel, c, cp, blob, why)) return false;
        rep.kept = true;
        if (log) log(line);
        st.reports.push_back(rep);
        st.frames += c.frames;
        st.clip_bytes += blob.size();
        blobs.push_back(std::move(blob));
        // (its mirror image as a clip of its own, the other side's direction: the generator gave the two sides unevenly - the
        //  left sidestep came out at 0.7 - 1.0 m/s, the right at 1.0 - 1.6. Cooked, it is always that side: no flip at run time)
        if (sp.mirror_sides && tk.dir != 0 && tk.dir != 4) {
            RawClip m = mirror_clip(skel, c);
            const size_t at = tk.name.rfind("_s");
            const std::string side = kDirNames[(8 - tk.dir) % 8];
            const size_t g = tk.name.rfind('_', at - 1);
            m.info.name = tk.name.substr(0, g + 1) + side + tk.name.substr(at) + "m";
            if (tk.kind == StrafeKind::Plant) m.info.name = tk.name.substr(0, g + 1) + (tk.dir == 2 ? "rl" : "lr") + tk.name.substr(at) + "m";      // (a plant: the order of its sides)
            m.info.provenance = c.info.provenance + ", mirrored";
            std::vector<uint8_t> mb;
            if (!build_runtime_clip(skel, m, cp, mb, why)) return false;
            StrafeReport mr = rep;
            mr.name = m.info.name;
            st.reports.push_back(mr);
            st.frames += m.frames;
            st.clip_bytes += mb.size();
            blobs.push_back(std::move(mb));
            raw.push_back(std::move(c));
            raw.push_back(std::move(m));
            if (log) log(mr.name + ": " + tk.name + " mirrored");
            continue;
        }
        raw.push_back(std::move(c));
    }
    st.clips = int(raw.size());
    if (raw.empty()) return fail("no strafe clip was cooked from " + dir);
    return true;
}

bool build_strafe_asset(const AnimAsset& base, const std::string& dir, AnimAsset& out, StrafeStats& st, const CookLog& log, std::string* why) {
    for (const ClipInfo& c : base.clips)
        if (c.name.rfind("loco_strafe_", 0) == 0) { if (why) *why = "the base asset already has the strafe set (" + c.name + "): cook from one without it"; return false; }
    std::vector<RawClip> raw;
    std::vector<std::vector<uint8_t>> blobs;
    if (!cook_strafe_clips(dir, base.skeleton, CompressParams{}, StrafeParams{}, raw, blobs, st, log, why)) return false;
    AppendStats as;
    if (!append_to_asset(base, raw, blobs, {}, {}, out, &as, why, false)) return false;      // (the base's ranges as they are: extend_end_futures on the new ones only)
    st.db_frames_before = as.frames_before;
    st.db_frames_after = as.frames_after;
    if (log) {
        char line[260];
        std::snprintf(line, sizeof(line), "strafe: %d takes -> %d clips (%d left out), %d frames (%.1f min), %.2f MB compressed; database %zu -> %zu frames",
                      st.takes, st.clips, st.left_out, st.frames, double(st.frames) / 30.0 / 60.0, double(st.clip_bytes) / 1048576.0, st.db_frames_before,
                      st.db_frames_after);
        log(line);
    }
    return true;
}

}  // namespace vibe::anim::offline
