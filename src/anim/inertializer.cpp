#include "anim/inertializer.h"

#include <algorithm>
#include <cmath>

namespace vibe::anim {

namespace {
constexpr float kMaxAngVel = 40.0f;     // rad/s: a rate above this is a pop in the source, not motion
constexpr float kMaxLinVel = 12.0f;     // m/s

glm::vec3 clamp_len(glm::vec3 v, float m) {
    const float l = glm::length(v);
    return l > m ? v * (m / l) : v;
}

// The rate of change of a rotation vector phi that makes exp(phi) turn with angular velocity w
// (the inverse of the left Jacobian of SO(3)). For a small phi it is w itself; for the large
// offsets a transition can start with, using w directly would bend the carried-over motion.
glm::vec3 rotvec_rate(glm::vec3 phi, glm::vec3 w) {
    const float th = glm::length(phi);
    const glm::vec3 c1 = glm::cross(phi, w), c2 = glm::cross(phi, c1);
    float k = 1.0f / 12.0f;
    if (th > 1e-3f) {
        const float s = std::sin(th);
        k = std::abs(s) > 1e-5f ? 1.0f / (th * th) - (1.0f + std::cos(th)) / (2.0f * th * s) : 1.0f / (th * th);
    }
    return w - 0.5f * c1 + k * c2;
}
}  // namespace

void Inertializer::reset(int joints) {
    const size_t n = static_cast<size_t>(joints);
    rx_.assign(n, glm::vec3(0.0f)); rv_.assign(n, glm::vec3(0.0f));
    tx_.assign(n, glm::vec3(0.0f)); tv_.assign(n, glm::vec3(0.0f));
    last_.assign(n, Transform{}); prev_.assign(n, Transform{});
    have_ = 0;
    last_dt_ = 0.0f;
    release_.assign(n,0);
    far_.assign(n, 1.0f);
    energy_ = 0.0f;
}

void Inertializer::measure() {
    for (size_t j = 0; j < far_.size(); ++j) {
        far_[j] = 1.0f;
        if (j >= lag_.size() || lag_[j] <= 1.0f) continue;
        const float t = std::clamp(glm::length(rx_[j]) - 0.5f, 0.0f, 1.0f);
        far_[j] = 1.0f + (kFarLag - 1.0f) * t * t * (3.0f - 2.0f * t);
    }
}

bool Inertializer::folds(size_t j) const {
    for (int f : fold_) if (size_t(f) == j) return true;
    return false;
}

Transform Inertializer::shown(const std::vector<Transform>& p, size_t j, const Transform& root) const {
    if (!folds(j)) return p[j];
    // (root_old * p[j], taken into the new root's frame)
    const glm::quat ir = glm::inverse(root.r);
    Transform m;
    m.r = glm::normalize(ir * p[0].r * p[j].r);
    m.t = ir * (p[0].t + p[0].r * p[j].t - root.t);
    return m;
}

void Inertializer::rebase(const Transform& s) {
    if (have_ == 0) return;
    for (std::vector<Transform>* v : { &last_, &prev_ }) {
        if (v->empty()) continue;
        Transform& r = (*v)[0];
        r.t = s.t + s.r * r.t;
        r.r = glm::normalize(s.r * r.r);
    }
}

void Inertializer::release_arm(int upper,int lower,int wrist) {
    for (int j : {upper,lower,wrist}) if (j>0 && size_t(j)<release_.size()) {
        // Large velocity mismatches at a cut can throw the hand through furniture.
        if (glm::length(rv_[j])>5.f) {
            release_[j]=1;
            rv_[j]=clamp_len(rv_[j],8.f);
        }
    }
}

void Inertializer::transition(std::span<const Transform> dst, std::span<const Transform> dst_next, float dst_dt, float elapsed) {
    std::fill(release_.begin(),release_.end(),0);
    if (have_ == 0) return;                               // nothing was shown yet: start on the new motion as it is
    const size_t n = std::min(rx_.size(), dst.size());
    const bool vel_ok = have_ >= 2 && last_dt_ > 1e-4f;
    const bool dvel_ok = dst_dt > 1e-4f && dst_next.size() >= n;
    for (size_t j = 1; j < n; ++j) {                      // joint 0 is the root
        // what is on screen, and how it was moving (a child of the root: as seen from the new root)
        const Transform L = shown(last_, j, dst[0]), P = shown(prev_, j, dst[0]);
        const glm::quat cur = L.r;
        glm::vec3 cur_w(0.0f), cur_v(0.0f);
        if (vel_ok) {
            cur_w = clamp_len(quat_to_scaled_axis(cur * glm::inverse(P.r)) / last_dt_, kMaxAngVel);
            cur_v = clamp_len((L.t - P.t) / last_dt_, kMaxLinVel);
        }
        glm::vec3 dst_w(0.0f), dst_v(0.0f);
        if (dvel_ok) {
            dst_w = clamp_len(quat_to_scaled_axis(dst_next[j].r * glm::inverse(dst[j].r)) / dst_dt, kMaxAngVel);
            dst_v = clamp_len((dst_next[j].t - dst[j].t) / dst_dt, kMaxLinVel);
        }
        // The spring starts on the last displayed frame. A matcher already sampled at
        // this tick, so take the new motion back one step before integrating forward.
        glm::quat correction = cur * glm::inverse(dst[j].r);
        if (dvel_ok && elapsed > 0.f) correction *= quat_from_scaled_axis(dst_w * elapsed);
        correction = glm::normalize(correction);
        rx_[j] = quat_to_scaled_axis(correction);
        // shown = correction * destination. Rotate the incoming swing into the
        // displayed joint's frame before subtracting it from the outgoing swing.
        rv_[j] = rotvec_rate(rx_[j], cur_w - correction * dst_w);
        tx_[j] = L.t - dst[j].t + elapsed * dst_v;
        tv_[j] = cur_v - dst_v;
    }
    measure();
}

void Inertializer::transition_still(std::span<const Transform> dst) {
    std::fill(release_.begin(),release_.end(),0);
    if (have_ == 0) return;
    const size_t n = std::min(rx_.size(), dst.size());
    for (size_t j = 1; j < n; ++j) {
        const Transform L = shown(last_, j, dst[0]);
        rx_[j] = quat_to_scaled_axis(L.r * glm::inverse(dst[j].r));
        rv_[j] = glm::vec3(0.0f);
        tx_[j] = L.t - dst[j].t;
        tv_[j] = glm::vec3(0.0f);
    }
    measure();
}

void Inertializer::apply(std::span<const Transform> src, float dt, float halflife, std::span<Transform> out) {
    const size_t n = std::min(rx_.size(), src.size());
    float e = 0.0f;
    for (size_t j = 0; j < n; ++j) {
        if (j == 0) { out[0] = src[0]; continue; }
        const float angular_half=release_[j] ? std::min(.095f,halflife) : halflife * (j < lag_.size() ? lag_[j] * far_[j] : 1.0f);
        decay_spring(rx_[j], rv_[j], angular_half, dt);
        decay_spring(tx_[j], tv_[j], halflife, dt);
        out[j].r = glm::normalize(quat_from_scaled_axis(rx_[j]) * src[j].r);
        out[j].t = src[j].t + tx_[j];
        e += glm::length(rx_[j]) + glm::length(tx_[j]);
    }
    energy_ = e;
    if (dt > 1e-5f || have_ == 0) {
        prev_.swap(last_);
        std::copy(out.begin(), out.begin() + ptrdiff_t(n), last_.begin());
        last_dt_ = dt;
        have_ = std::min(have_ + 1, 2);
    } else {
        std::copy(out.begin(), out.begin() + ptrdiff_t(n), last_.begin());      // a zero-length step: only the pose is refreshed
    }
}

}  // namespace vibe::anim
