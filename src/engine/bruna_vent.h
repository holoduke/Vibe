#pragma once
#include "engine/volcano.h"

namespace vibe::volcano {
// The hot seams and outlet on this survey fit inside the 45 m vent area.
inline bool touches_lava(float px,float pz,float margin) {
    const float dx=px-x+56.f, dz=pz-z+28.f;
    return dx*dx+dz*dz<(45.f+margin)*(45.f+margin);
}
} // namespace vibe::volcano
