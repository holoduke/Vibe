#!/bin/bash
# test.sh <build name> [<tags>] [--all] [--jobs=N]      the unit tests, in parts side by side
#
#   test.sh brunadet water,sway     the tests tagged [water] or [sway] (Catch2 tags)
#   test.sh brunadet                the quick set: everything but tools/dev/slow_tests.txt
#   test.sh brunadet --all          every test (before a release)
#
# The tests are dealt out over N processes (a quarter of the threads' worth each side: at most 6, fewer when memory is
# short), so the wait is the slowest part's, not the sum. Every test asked for runs exactly once: the counts of the parts
# are added up and held against the list. Prints one line when all is well; the failures in full when not. Exit code 1 then.
# It builds nothing (bld.sh) and starts no game, so it needs no lock: run it NEXT TO a game check, not after it.
cd "$(dirname "$0")/../.." || exit 1
export VIBE_WORLD_SOURCES=0          # (the game as it is shipped: no worlds/, no world_sources.txt - engine/world_sources.h)
name=""; tags=""; all=0; jobs=0
for a in "$@"; do case "$a" in --all) all=1 ;; --jobs=*) jobs=${a#--jobs=} ;; -*) echo "unknown switch $a"; exit 2 ;; *) if [ -z "$name" ]; then name=$a; else tags=$a; fi ;; esac; done
dir=build; [ -n "$name" ] && [ "$name" != "build" ] && dir="build_$name"
exe=$dir/tests/vibe_tests.exe
[ -x "$exe" ] || { echo "NO TESTS: $exe (bld.sh $name --tests=smoke first)"; exit 2; }
spec=""
if [ -n "$tags" ]; then IFS=, read -ra T <<< "$tags"; for t in "${T[@]}"; do t=${t#[}; spec="$spec${spec:+,}[${t%]}]"; done
elif [ $all = 0 ]; then while IFS= read -r l; do l=${l%$'\r'}; l=${l//,/\\,}; [ -z "$l" ] || [ "${l:0:1}" = "#" ] || spec="$spec~\"$l*\" "; done < tools/dev/slow_tests.txt; fi
if [ "$jobs" = 0 ]; then
  jobs=$(( $(nproc) * 3 / 8 )); [ $jobs -gt 6 ] && jobs=6
  free=$(awk '/MemFree/ {print int($2/1048576)}' /proc/meminfo 2>/dev/null); [ -n "$free" ] && [ "$free" -lt 6 ] && jobs=2
  [ $jobs -lt 1 ] && jobs=1
fi
W=build/trshot/test_$$; mkdir -p "$W"; t0=$(date +%s)
want=$("$exe" ${spec:+"$spec"} --list-tests --verbosity quiet 2>/dev/null | grep -c .)
for ((i = 0; i < jobs; ++i)); do
  ( s=$(date +%s); "$exe" ${spec:+"$spec"} --shard-count $jobs --shard-index $i --order rand --rng-seed 7 --allow-running-no-tests --durations no > "$W/$i.log" 2>&1; echo $? > "$W/$i.rc"; echo $(( $(date +%s) - s )) > "$W/$i.s" ) &
done
wait
ran=0; bad=0
for ((i = 0; i < jobs; ++i)); do
  n=$(grep -aoE 'in [0-9]+ test cases?\)|^test cases: +[0-9]+' "$W/$i.log" | tail -1 | grep -oE '[0-9]+'); ran=$((ran + ${n:-0}))
  if [ "$(cat "$W/$i.rc")" != 0 ]; then bad=1; echo "---- part $i failed ($W/$i.log)"; grep -avE '^[0-9:.]+ (INFO|WARN)' "$W/$i.log" | grep -aE -B8 -A6 'FAILED|SIGSEGV|due to' | head -80; fi
done
echo "$([ $bad = 0 ] && echo "ALL PASSED" || echo "FAILED"): $ran of $want tests in $(( $(date +%s) - t0 )) s, $jobs parts (slowest $(cat "$W"/*.s | sort -n | tail -1) s, fastest $(cat "$W"/*.s | sort -n | head -1) s)"
[ $bad = 0 ] && [ "$ran" != "$want" ] && { echo "NOT ALL RAN: $ran of $want - see $W"; exit 1; }
[ $bad = 0 ] && rm -rf "$W"
exit $bad
