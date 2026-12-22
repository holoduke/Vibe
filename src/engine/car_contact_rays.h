#pragma once
#include <glm/vec2.hpp>
#include <bit>
#include <cmath>
#include <cstddef>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace vibe::car_contact {

// Both shells are projected onto the same rays. Pack the coordinates once
// per pair so triangle tests don't have to walk the large face records.
// Keep division and edge inclusion identical to the scalar solver. In
// particular, changing the order of tied samples changes the next impulse.
template<size_t Capacity>
class Rays {
    static constexpr size_t padded = (Capacity + 7) & ~size_t(7);
    alignas(32) float x_[padded], y_[padded];
    size_t count_;
public:
    template<class Sample>
    Rays(const Sample (&samples)[Capacity], size_t count) : count_(count) {
        size_t i = 0;
        for (; i < count; ++i) {
            x_[i] = samples[i].uv.x;
            y_[i] = samples[i].uv.y;
        }
        for (; i % 8; ++i) x_[i] = y_[i] = 0.f;
    }

    template<class Hit>
    void triangle(glm::vec2 origin, float eu, float ev, float fu, float fv, Hit hit) const {
        const float det = eu * fv - ev * fu;
        if (std::abs(det) < 1e-6f) return;
#if defined(__AVX2__)
        const auto denom = _mm256_set1_ps(det);
        const auto zero = _mm256_setzero_ps();
        for (size_t i = 0; i < count_; i += 8) {
            const auto x = _mm256_sub_ps(_mm256_load_ps(x_ + i), _mm256_set1_ps(origin.x));
            const auto y = _mm256_sub_ps(_mm256_load_ps(y_ + i), _mm256_set1_ps(origin.y));
            const auto a = _mm256_div_ps(_mm256_sub_ps(_mm256_mul_ps(x, _mm256_set1_ps(fv)),
                                                      _mm256_mul_ps(y, _mm256_set1_ps(fu))), denom);
            const auto d = _mm256_div_ps(_mm256_sub_ps(_mm256_mul_ps(y, _mm256_set1_ps(eu)),
                                                      _mm256_mul_ps(x, _mm256_set1_ps(ev))), denom);
            const auto positive = _mm256_cmp_ps(_mm256_min_ps(a, d), zero, _CMP_GE_OQ);
            const auto inside = _mm256_cmp_ps(_mm256_add_ps(a, d), _mm256_set1_ps(1.f), _CMP_LE_OQ);
            unsigned mask = _mm256_movemask_ps(_mm256_and_ps(positive, inside));
            if (!mask) continue;
            alignas(32) float wa[8], wd[8];
            _mm256_store_ps(wa, a);
            _mm256_store_ps(wd, d);
            for (; mask; mask &= mask - 1) {
                const unsigned lane = std::countr_zero(mask);
                if (i + lane >= count_) break;
                hit(i + lane, wa[lane], wd[lane]);
            }
        }
#else
        for (size_t i = 0; i < count_; ++i) {
            const float x = x_[i] - origin.x, y = y_[i] - origin.y;
            const float a = (x * fv - y * fu) / det, d = (y * eu - x * ev) / det;
            if (a >= 0.f && d >= 0.f && a + d <= 1.f) hit(i, a, d);
        }
#endif
    }
};

} // namespace vibe::car_contact
