#!/bin/bash
# run.sh <name> <frames> [extra env as VAR=val ...]  - a test shot with cfg build/trshot/<name>.cfg
# ONE test copy of the game at a time for everybody who shares this tree (the owner's rule):
#  - takes build/trshot/.runlock (others queue), stale after 12 minutes
#  - waits while somebody builds the exe it runs (build/trshot/.buildlock, or .buildlock_<agent>) so the
#    exe is never held during a link
# BUILD=<agent> among the extras: the exe of your own build folder, build_<agent>\vibe.exe (made by
# `bld.sh <agent>`), with the shaders built next to it. Without it: build\vibe.exe, as always.
# VIBE_HOT=1 among the extras: shader hot reload for this run (engine/shader_hot.h).
# The window is SHOWN (the owner watches test runs) and whoever sits at the PC may close it with its X: the run then
# ends early, the log says "[window] CLOSED FROM OUTSIDE" and it is not tried again (exit 3). VIBE_TEST_HIDE=1 among
# the extras: no window on the desktop; VIBE_TEST_NO_CLOSE=1: the X is ignored (a measuring run).
# IT SAYS WHERE THE TIME GOES (2026-12-22, the owner: tests with endless waits): who holds the lock while it queues, and at the
# end one line - queue, start, the wait for shaders still compiling, the rest. After a merge that touched shaders the first
# run compiles them once (minutes): let it finish, a run cut short saves nothing and the next one starts over. VIBE_TEST_HIDE=1 and
# `tools/dev/test.sh` need nothing from each other: start both at once.
cd "$(dirname "$0")/../.." || exit 1          # (the project root; the old path build/trshot/run.sh forwards here)
mkdir -p build/trshot                           # (the work folder: locks, cfgs, pictures, logs - not tracked)
n=$1; fr=$2; shift; shift
dir=build; BL=build/trshot/.buildlock; exe=""
for a in "$@"; do case "$a" in EXE=*) exe=${a#EXE=} ;; BUILD=*) b=${a#BUILD=}; [ -n "$b" ] && { dir="build_$b"; BL="build/trshot/.buildlock_$b"; } ;; esac; done
[ -n "$exe" ] || exe=$dir/vibe.exe
[ -x "$exe" ] || { echo "NO EXE: $exe (bld.sh ${dir#build_} first)"; exit 1; }
R=$(bash tools/dev/run_lock_path.sh) || exit 1
q0=$(date +%s); said=5
until mkdir "$R" 2>/dev/null; do
  if [ -n "$(find "$R" -maxdepth 0 -mmin +12 2>/dev/null)" ]; then rmdir "$R" 2>/dev/null; continue; fi
  if [ $(( $(date +%s) - q0 )) -ge $said ]; then said=$((said + 60)); echo "(queue: $(( $(date +%s) - q0 )) s, behind $(cat "${R}_who" 2>/dev/null || echo "a run that left no name"))"; fi
  ping -n 3 127.0.0.1 > /dev/null
done
trap 'rm -f "${R}_who"; rmdir "$R" 2>/dev/null' EXIT
echo "$n of $(basename "$PWD"), since $(date +%H:%M:%S)" > "${R}_who"
q1=$(date +%s)
sec() { awk -v t="$1" 'BEGIN { split(t, a, /[:.]/); print a[1] * 3600 + a[2] * 60 + a[3] }'; }
report() {      # (from the log's own clock: the first line, the first game frame, the last shader build, the last line)
  local L=build/trshot/$n.log a b c d
  a=$(sec "$(head -1 "$L" 2>/dev/null | cut -c1-12)"); b=$(sec "$(grep -am1 '\] *[0-9.]* s  first frame' "$L" | cut -c1-12)")
  c=$(sec "$(grep -a '\[pipeline\] background build .* took' "$L" | tail -1 | cut -c1-12)"); d=$(sec "$(tail -1 "$L" | cut -c1-12)")
  [ "$c" -lt "$b" ] && c=$b
  echo "($n: queue $((q1 - q0)) s, start $((b - a)) s, shaders after it $((c - b)) s, pictures and exit $((d - c)) s)"
}
rm -f build/trshot/$n.png
for i in 1 2 3 4; do
  while [ -d "$BL" ]; do ping -n 6 127.0.0.1 > /dev/null; done
  touch -c "$R"      # (-c: never make a FILE called .runlock when the folder is gone - mkdir could then never take it)
  # Allow resolution-specific HUD checks with VIBE_TEST_SIZE=WxH among the extras.
  env VIBE_TEST_SIZE=1280x720 "$@" VIBE_CFG=build/trshot/$n.cfg VIBE_NO_NET=1 ${NOHOLD:-VIBE_TEST_HOLD=1} $exe --frames $fr --screenshot build/trshot/$n.png --screenshot-after $((fr-100)) --log build/trshot/$n.log > /dev/null 2>&1
  [ -f build/trshot/$n.png ] && { report 2>/dev/null; exit 0; }
  # (a run whose window was closed from outside - its X, somebody at the PC - is not started again: window.cpp says so in the log)
  if grep -aq "CLOSED FROM OUTSIDE.*the run ends here" build/trshot/$n.log 2>/dev/null; then echo "CLOSED FROM OUTSIDE (the window's X or a program asking it to close - see [window] in build/trshot/$n.log): not started again"; exit 3; fi
  ping -n 10 127.0.0.1 > /dev/null
done
echo "NO PICTURE"
