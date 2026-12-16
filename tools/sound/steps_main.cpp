// Run from the repository root after compiling with C++20 and src on the include path.
#include "engine/step_synth.h"
#include <cstdio>

int main() {
    using namespace vibe;
    for (int g=0; g<footsteps::Count; ++g) {
        for (int v=0; v<footsteps::variants; ++v) {
            char path[80];
            std::snprintf(path,sizeof(path),"assets/sounds/step_%s_%d.wav",footsteps::names[g],v+1);
            if (!glass_synth::write_wav(path,step_synth::render(footsteps::Surface(g),v))) return 1;
        }
    }
}
