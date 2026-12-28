// THE BRAIN - see brain.h.
#include "npc/brain.h"

#include <algorithm>
#include <glm/common.hpp>
#include <cmath>

namespace vibe::npc {

Brain::Brain() = default;

void Brain::clear() {
    steps_ = 0; sleeping_.clear(); recovery_zones = {};
    kind_.clear(); level_.clear(); floor_.clear(); ceil_.clear(); due_.clear();
    wait_.clear(); since_.clear(); dt_steps_.clear(); every_.clear();
    x_.clear(); z_.clear(); radius_.clear(); dist_.clear(); want_.clear();
    counts_ = Counts{};
}

int Brain::add(Kind k) {
    sleeping_.push_back(0);
    kind_.push_back(uint8_t(k));
    level_.push_back(uint8_t(k == Kind::Site ? Lod::Asleep : Lod::Full));
    floor_.push_back(uint8_t(Lod::Far)); ceil_.push_back(uint8_t(Lod::Full)); due_.push_back(0);
    wait_.push_back(1); since_.push_back(0); dt_steps_.push_back(1); every_.push_back(1);
    x_.push_back(0.0f); z_.push_back(0.0f); radius_.push_back(0.0f); dist_.push_back(1e9f); want_.push_back(0);
    return int(kind_.size()) - 1;
}

void Brain::shift(glm::vec2 d) {
    for (auto& e : eyes_) { e.x += d.x; e.z += d.y; }
    for (float& x : x_) x += d.x;
    for (float& z : z_) z += d.y;
    for (auto& s : recovery_zones.recent) { s.at.x += d.x; s.at.z += d.y; }
}
void Brain::set_eyes(const std::vector<glm::vec3>& at, const std::vector<glm::vec2>& dirs) {
    eyes_ = at;
    dirs_ = dirs;
    dirs_.resize(eyes_.size(), glm::vec2(0.0f));
    by_axis_.clear();
    if (eyes_.size()<12) return;
    glm::vec3 lo=eyes_[0], hi=lo;
    for (const auto& e : eyes_) {
        if (!std::isfinite(e.x) || !std::isfinite(e.z)) return;
        lo=glm::min(lo,e); hi=glm::max(hi,e);
    }
    axis_=hi.x-lo.x >= hi.z-lo.z ? 0 : 2;
    for (size_t i=0; i<eyes_.size(); ++i) by_axis_.push_back(i);
    std::sort(by_axis_.begin(),by_axis_.end(),[&](size_t a,size_t b) {
        return eyes_[a][axis_]<eyes_[b][axis_];
    });
}

// Walk outwards from the query along the widest axis. The distance on
// that axis alone bounds every candidate beyond it. Nearest queries shrink
// the bound as they go. Keep original eye order for all other game systems.
template<class Test>
bool Brain::nearby_eyes(glm::vec3 p, const float& radius, Test test) const {
    if (by_axis_.empty()) {
        for (size_t i=0; i<eyes_.size(); ++i) if (test(i)) return true;
        return false;
    }
    const float x=p[axis_];
    auto right=std::lower_bound(by_axis_.begin(),by_axis_.end(),x,
        [&](size_t i,float coord){ return eyes_[i][axis_]<coord; });
    auto left=right;
    while (left!=by_axis_.begin() || right!=by_axis_.end()) {
        const bool takeLeft=right==by_axis_.end() ||
            (left!=by_axis_.begin() && x-eyes_[left[-1]][axis_]<eyes_[*right][axis_]-x);
        const size_t i=takeLeft ? *--left : *right++;
        if (std::abs(eyes_[i][axis_]-x)>radius) break;
        if (test(i)) return true;
    }
    return false;
}

bool Brain::watched(glm::vec3 p, float r) const {
    return nearby_eyes(p,std::abs(r),[&](size_t i) {
        const float dx=eyes_[i].x-p.x, dz=eyes_[i].z-p.z;
        return dx*dx+dz*dz<r*r;
    });
}

bool Brain::sees(const std::vector<glm::vec3>& eyes, const std::vector<glm::vec2>& dirs, glm::vec3 p, float r) {
    for (size_t i = 0; i < eyes.size(); ++i) {
        const glm::vec2 d(p.x - eyes[i].x, p.z - eyes[i].z);
        const float L = glm::length(d);
        if (L >= r) continue;
        if (L < 14.0f || i >= dirs.size() || glm::dot(dirs[i], dirs[i]) < 0.25f) return true;
        if (glm::dot(d / L, dirs[i]) > 0.26f) return true;
    }
    return false;
}
bool Brain::seen(glm::vec3 p, float r) const {
    return nearby_eyes(p,r,[&](size_t i) {
        const glm::vec2 d(p.x-eyes_[i].x,p.z-eyes_[i].z);
        const float L=glm::length(d);
        return L<r && (L<14.f || glm::dot(dirs_[i],dirs_[i])<.25f || glm::dot(d/L,dirs_[i])>.26f);
    });
}

float Brain::distance(glm::vec3 p) const { return nearest(p,true); }

float Brain::nearest(glm::vec3 p, bool weighted) const {
    float best = 1e9f;
    const float unlimited=1e30f;
    nearby_eyes(p,weighted && cfg_.behind<1.f ? unlimited : best,[&](size_t i) {
        const float dx = p.x - eyes_[i].x, dz = p.z - eyes_[i].z;
        float L = std::sqrt(dx * dx + dz * dz);
        // (behind his back: further off - but he can turn round in a moment, so never out of reckoning)
        if (weighted && L > cfg_.beside && glm::dot(dirs_[i], dirs_[i]) >= 0.25f && (dx * dirs_[i].x + dz * dirs_[i].y) < 0.26f * L) L *= cfg_.behind;
        best = std::min(best, L);
        return false;
    });
    return best;
}

void Brain::place(int slot, glm::vec3 pos, Lod floor, Lod ceil, float radius, bool asleep) {
    const size_t i = size_t(slot);
    sleeping_[i] = asleep;
    x_[i] = pos.x; z_[i] = pos.z; radius_[i] = radius;
    floor_[i] = uint8_t(floor); ceil_[i] = uint8_t(std::min(int(ceil), int(floor)));      // (a state that demands more than it is worth: the demand counts)
}

void Brain::serve(size_t i, int want, int by_dist) {
    const int cur = level_[i];
    due_[i] = 1;
    dt_steps_[i] = since_[i]; since_[i] = 0;
    int ev = want == 1 ? std::max(cfg_.medium_every, 1) : want == 2 ? std::max(cfg_.far_every, 1) : 1;
    // (new to this level: its first wait is its slot's place in the level's round - the agents of a level do
    //  not all step in the same step)
    if (want != cur && ev > 1) ev = 1 + int((uint32_t(i) * 2654435761u >> 16) % uint32_t(ev));
    level_[i] = uint8_t(want);
    every_[i] = int16_t(ev); wait_[i] = int16_t(ev);
    ++counts_.level[want]; ++counts_.due[want];
    if (want == 0 && by_dist != 0) ++counts_.full_unseen;
}

void Brain::begin_step() {
    ++steps_;
    counts_ = Counts{};
    const size_t n = kind_.size();
    const bool players = !eyes_.empty();
    cand_[0].clear(); cand_[1].clear(); background_.clear();
    for (size_t i = 0; i < n; ++i) {
        due_[i] = 0;
        const Kind k = Kind(kind_[i]);
        const Rule& R = cfg_.rule[size_t(k)];
        if (k == Kind::Site) {
            // (plain distance from its edge - as the sites' own rule was; nobody there to tell: asleep)
            float d = nearest(glm::vec3(x_[i],0.f,z_[i]),false);
            d -= radius_[i];
            dist_[i] = d;
            const bool was = Lod(level_[i]) != Lod::Asleep;
            const bool now = d < (was ? R.sleep_in : R.sleep_out);
            level_[i] = uint8_t(now ? Lod::Full : Lod::Asleep);
            if (!now) ++counts_.level[3];
            continue;
        }
        // An inactive site owns the wake-up. Its residents have no
        // ticking timers and must not build up elapsed simulation time.
        if (sleeping_[i]) {
            level_[i] = uint8_t(Lod::Asleep);
            wait_[i] = every_[i] = 1;
            since_[i] = 0;
            dist_[i] = 1e9f;
            ++counts_.dormant;
            continue;
        }
        const float d = players ? distance(glm::vec3(x_[i], 0.0f, z_[i])) : 1e9f;
        dist_[i] = d;
        const int cur = level_[i];
        int by_dist = 0;
        if (on_ && players) {
            if (cur == 0)      by_dist = d > R.full_out ? (d > R.far_in ? 2 : 1) : 0;
            else if (cur == 1) by_dist = d < R.full_in ? 0 : (d > R.far_in ? 2 : 1);
            else               by_dist = d < R.far_out ? (d < R.full_in ? 0 : 1) : 2;
        }
        // (nobody told where the players are, or switched off: FULL whatever the agent's state would be content with -
        //  the world exactly as it was before the brain)
        const int want = on_ && players ? std::clamp(by_dist, int(ceil_[i]), int(floor_[i])) : 0;
        want_[i] = uint8_t(want | (by_dist << 2));
        if (since_[i] < 30000) ++since_[i];
        --wait_[i];
        // (at once: its state demands more detail than it has, or a player is suddenly well inside where it would be FULL)
        const bool urgent = want < cur && (int(floor_[i]) < cur || (want == 0 && d < 0.6f * R.full_in));
        if (wait_[i] > 0 && !urgent && players && on_) { ++counts_.level[cur]; continue; }
        if (want==0 && cfg_.full_background>0 && k==Kind::Person && players && on_
            && floor_[i]!=uint8_t(Lod::Full) && d>cfg_.beside)
            background_.push_back(uint32_t(i));
        else if (want == 0) serve(i, 0, by_dist);
        else cand_[want - 1].push_back(uint32_t(i));
    }
    // A dense plaza must not take all the full-rate work. Protect vehicles,
    // close interactions and state-required updates. A small retention bonus
    // prevents alternating between neighbours at the cutoff.
    if (!background_.empty()) {
        auto& bg=background_;
        const size_t limit=std::min(bg.size(),size_t(cfg_.full_background));
        if (limit<bg.size()) {
            std::nth_element(bg.begin(),bg.begin()+limit,bg.end(),[&](uint32_t a,uint32_t b){
                const float da=dist_[a]-(level_[a]==0 ? 4.f : 0.f);
                const float db=dist_[b]-(level_[b]==0 ? 4.f : 0.f);
                return da!=db ? da<db : a<b;
            });
        }
        for (size_t j=0;j<limit;++j) serve(bg[j],0,0);
        for (size_t j=limit;j<bg.size();++j) {
            want_[bg[j]]=1;
            cand_[0].push_back(bg[j]);
            ++counts_.downgraded;
        }
    }
    // THE BUDGET: of those due at MEDIUM and at FAR, so many a step - who has waited longest first (the same
    // order on every machine: the slot decides between equals). The rest are due next step.
    int budget[2] = { std::max(cfg_.medium_budget, 1), std::max(cfg_.far_budget, 1) };
    // Stable across machines. Transfer only spare capacity and do not
    // change the combined ceiling or steal another level's next tick.
    if (cfg_.share_budget) {
        for (int l=0;l<2;++l) {
            const int spare=budget[1-l]-int(cand_[1-l].size());
            const int loan=std::max(0,std::min(spare,int(cand_[l].size())-budget[l]));
            budget[l]+=loan;
            budget[1-l]-=loan;
            counts_.borrowed+=loan;
        }
    }
    for (int l = 0; l < 2; ++l) {
        std::vector<uint32_t>& c = cand_[l];
        if (int(c.size()) > budget[l]) {
            std::nth_element(c.begin(), c.begin() + budget[l], c.end(), [&](uint32_t a, uint32_t b) { return since_[a] != since_[b] ? since_[a] > since_[b] : a < b; });
            for (size_t q = size_t(budget[l]); q < c.size(); ++q) { wait_[c[q]] = 1; ++counts_.deferred; ++counts_.level[level_[c[q]]]; }
            c.resize(size_t(budget[l]));
        }
        for (uint32_t i : c) serve(i, want_[i] & 3, want_[i] >> 2);
    }
    // (those not due this step that are FULL by their state alone)
    if (on_ && players)
        for (size_t i = 0; i < n; ++i) {
            if (due_[i] || Kind(kind_[i]) == Kind::Site || level_[i] != 0) continue;
            if (dist_[i] > cfg_.rule[size_t(kind_[i])].full_out) ++counts_.full_unseen;
        }
}

}  // namespace vibe::npc
