#!/bin/bash
# flicker.sh <tag> "<x,y,z,yaw,pitch[,hour]>" [VAR=val ...] : how much a held view changes from picture to picture (2026-12-26).
#
#   BUILD=<name> tools/perf/flicker.sh old "514,52.5,1648,0,-0.17"
#   BUILD=<name> tools/perf/flicker.sh new "514,52.5,1648,0,-0.17" VIBE_NO_REORDER=1
#   python tools/perf/flicker.py old new [x0,y0,x1,y1 ...]
#
# Fourteen pictures of ONE view, 100 frames apart, in one run (about 40 s); flicker.py reads the last seven. A still cannot show
# grain that dances: a change to the rays is only as good as before when this number is, on the whole screen and round what
# is bright and small (neon in a polished floor). CFG=<file>: other settings than vibe_settings.cfg.
cd "$(dirname "$0")/../.." || exit 1
tag=$1 v=$2; shift 2
exe=build/vibe.exe; [ -n "$BUILD" ] && exe=build_$BUILD/vibe.exe
R=$(bash tools/dev/run_lock_path.sh) || exit 1
until mkdir "$R" 2>/dev/null; do sleep 2; done; trap 'rmdir "$R"' EXIT
mkdir -p build/trshot; rm -f build/trshot/flicker_"$tag"_*.png
V=$v; for i in 1 2 3 4 5 6 7 8 9 10 11 12 13; do V=$V/$v; done
env VIBE_CFG="${CFG:-vibe_settings.cfg}" VIBE_NO_NET=1 VIBE_TEST_HIDE=1 VIBE_TEST_SIZE="${SIZE:-3440x1400}" VIBE_TEST_HOLD=1 VIBE_TEST_VIEWS="100:$V" \
    VIBE_TEST_VIEWS_SHOT="build/trshot/flicker_$tag.png" "$@" timeout 110 "$exe" --frames 1420 --log "build/trshot/flicker_$tag.log" > /dev/null 2>&1 < /dev/null
ls build/trshot/flicker_"$tag"_*.png 2>/dev/null | wc -l
