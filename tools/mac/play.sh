#!/bin/bash
# Starts the game on macOS. The first start (no vibe_settings.cfg yet) is on the lowest graphics quality;
# after that the game keeps what is chosen in its menu. VIBE_RETINA=1: every pixel of a Retina screen (slow).
cd "$(dirname "$0")/../.." || exit 1
[ -x build_mac/vibe ] || { echo "Not built yet: tools/mac/build.sh"; exit 1; }
[ -f vibe_settings.cfg ] || export VIBE_TEST_GFX=${VIBE_TEST_GFX:-all=0}
tools/mac/light_settings.sh vibe_settings.cfg
exec ./build_mac/vibe "$@"
