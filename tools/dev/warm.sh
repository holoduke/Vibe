#!/bin/bash
# warm.sh [<build>] : every shader of build_<build> (default: build) compiled into this tree's vibe_pipeline.cache, with the
# player's own settings, so the next start is a warm one. After a build that changed shaders, before the game is handed over:
# seconds when nothing changed, some 4 minutes when the landscape's shaders did (docs/systems/loading-and-streaming.md).
# Never while somebody plays in this tree: it goes through run.sh, one game copy at a time.
cd "$(dirname "$0")/../.." || exit 1
mkdir -p build/trshot; cp vibe_settings.cfg build/trshot/warm.cfg 2>/dev/null
bash tools/dev/run.sh warm 200 ${1:+BUILD=$1} VIBE_SHOT_WAIT_FULL=1 VIBE_TEST_SIZE=640x360
grep -a "builds done\|pipeline cache saved" build/trshot/warm.log | tail -2 | cut -c14-120
