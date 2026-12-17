#pragma once
#include <algorithm>
#include <cstddef>
namespace vibe {
// Measured milliseconds per physics step. The first four cars always
// qualify. Grow only one slot at a time and never evict a live impact.
struct CrashBudget {
    double cost=0, peak=0;
    size_t slots=4;
    void sample(size_t active, size_t limit, double ms, double dt) {
        if (active<2 || dt<=0) { *this={}; return; }
        cost=cost>0 ? cost+.18*(ms-cost):ms;
        peak=std::max(ms,peak*.88);
        const double scale=double(active+1)/active;
        // Body work grows linearly, candidate vehicle pairs quadratically.
        const double next=(.75*cost+.25*peak)*scale*(1+.35/active);
        const double allowance=dt*250.;
        slots=std::clamp(active+size_t(next<allowance && peak<allowance*1.25),size_t(4),limit);
    }
};
}
