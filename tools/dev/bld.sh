#!/bin/bash
# bld.sh [<name>] [--tests] [--game-only] [--all] [--clean] [--list]      (docs/ARCHITECTURE.md "Build speed")
#
#   bld.sh                 the shared build: build\vibe.exe + its shaders. ONE at a time for everybody
#                          (lock build/trshot/.buildlock); closes the game copy that runs from build\.
#   bld.sh <name>          YOUR OWN build folder build_<name>\ (made on first use; shares the fetched
#                          dependencies, the compiler cache and the shader cache with every other folder).
#                          No queue behind other agents' builds, and nobody's build closes your test run:
#                          run it with `run.sh <shot> <frames> BUILD=<name>`.
#   --tests                also build the unit tests and RUN them (vibe_tests, vibe_anim_tests) - do this
#                          before a commit. Without it only the game is built; the tests are built anyway
#                          when a file under tests/ is newer than the test exe.
#                          (the QUICK run: the slow simulation tests of tools/dev/slow_tests.txt are skipped,
#                          20 s instead of 95; --tests=all runs every test - before a release.)
#   --tests=<tags>         build the tests but RUN only those categories, e.g. --tests=smoke or
#                          --tests=smoke,car (Catch2 tags [smoke] OR [car]; "anim" runs vibe_anim_tests).
#                          Use this while working on one subject. The FULL --tests run is for the
#                          shared build and a release, not for every change (owner, 2026-12-04).
#   --all                  every target (tools too), as before 2026-12-03.
#   --clean                delete that build folder first (--clean <name>; the shared one: not from here).
#   --list                 the build folders of this tree, their size and age. Nothing is built.
#
# Says honestly whether vibe.exe was linked: "linked now" / "nothing to link: vibe.exe is from HH:MM:SS".
cd "$(dirname "$0")/../.." || exit 1          # (the project root; the old path build/trshot/bld.sh forwards here)
mkdir -p build/trshot                           # (the work folder: locks, cfgs, pictures, logs - not tracked)
name=""; game_only=0; tests=0; all=0; clean=0
for a in "$@"; do
  case "$a" in
    --tests) tests=1 ;;
    --tests=*) tests=1; tags="${a#--tests=}" ;;
    --game-only) game_only=1 ;;  # skip automatic test rebuilds in a shared checkout
    --all) all=1 ;;
    --clean) clean=1 ;;
    --list)
      for d in build build_*/; do d=${d%/}; [ -f "$d/CMakeCache.txt" ] || continue
        echo "$(du -sh "$d" 2>/dev/null | cut -f1)	$d	vibe.exe: $(date -r "$d/vibe.exe" '+%m-%d %H:%M' 2>/dev/null || echo none)"; done
      echo "(delete one: bld.sh --clean <name>; the compile and shader caches: \$LOCALAPPDATA/vibe_build_cache; what they saved: bin/vibe_cc_*.exe --stats there)"
      exit 0 ;;
    -*) echo "unknown switch $a"; exit 2 ;;
    *) name="$a" ;;
  esac
done
case "$name" in *[!A-Za-z0-9_]*) echo "a build name is letters, digits, _"; exit 2 ;; esac
dir=build; L=build/trshot/.buildlock; psname=""
if [ -n "$name" ]; then dir="build_$name"; L="build/trshot/.buildlock_$name"; psname="-Name $name"; fi
if [ $clean = 1 ]; then
  [ -z "$name" ] && { echo "--clean needs a name (the shared build\\ is cleaned with ./build.ps1 -Clean)"; exit 2; }
fi
waited=0
until mkdir "$L" 2>/dev/null; do
  # a lock older than 25 minutes is a dead builder's
  if [ -n "$(find "$L" -maxdepth 0 -mmin +25 2>/dev/null)" ]; then rmdir "$L" 2>/dev/null; continue; fi
  ping -n 11 127.0.0.1 > /dev/null; waited=$((waited+10))
done
trap 'rmdir "$L" 2>/dev/null' EXIT
export VIBE_BUILD_LOCK_HELD=1      # (build.ps1 takes this same lock when it is called on its own)
[ $waited -gt 0 ] && echo "(waited $waited s for another build of $dir)"
if [ $clean = 1 ]; then rm -rf "$dir"; echo "deleted $dir"; [ $tests = 0 ] && [ $all = 0 ] && exit 0; fi
# This build's lock also serializes its diagnostics. Keep the latest full
# compiler output alongside the test logs, even if a build is interrupted.
log="build/trshot/$dir.last-build.log"
mark="build/trshot/.$dir.build-start"; : > "$mark" || exit 1
out=""
# The game copy that runs from THIS folder (only that one: another folder's exe is not in the way).
# let a test run that is under way finish (up to 5 minutes) instead of killing it: no new one can
# start while we hold the build lock (run.sh waits for it)
exe_w=$(cygpath -w "$PWD/$dir/vibe.exe")
# (no vibe.exe on the machine at all - the usual case - is answered by tasklist in 0.1 s; PowerShell, which
#  knows each one's folder, is 0.9 s a call and is asked only when there is one)
running() { tasklist //FI "IMAGENAME eq vibe.exe" //NH 2>/dev/null | grep -qi "^vibe.exe" || { echo 0; return; }
  powershell -NoProfile -Command "@(Get-Process vibe -ErrorAction SilentlyContinue | Where-Object { \$_.Path -eq '$exe_w' }).Count" 2>/dev/null | tr -d '\r'; }
w=0
while [ $w -lt 300 ] && [ "$(running)" != "0" ]; do ping -n 11 127.0.0.1 > /dev/null; w=$((w+10)); done
[ $w -gt 0 ] && echo "(waited $w s for a running game copy)"
# What to build: the game alone (its shaders come with it); the tests when asked for, or when somebody is working on them.
targets="vibe,vibe_city"
if [ $game_only = 0 ] && [ $tests = 0 ] && [ -f "$dir/tests/vibe_tests.exe" ] && [ -n "$(find tests -newer "$dir/tests/vibe_tests.exe" -type f 2>/dev/null | head -1)" ]; then tests=2; fi
[ $tests != 0 ] && targets="vibe,vibe_city,vibe_tests,vibe_anim_tests,vibe_server"
tgt="-Target $targets"; [ $all = 1 ] && tgt=""
for i in 1 2 3 4 5 6; do
  if [ "$(running)" != "0" ]; then
    powershell -NoProfile -Command "Get-Process vibe -ErrorAction SilentlyContinue | Where-Object { \$_.Path -eq '$exe_w' } | ForEach-Object { \$_.CloseMainWindow() | Out-Null }" > /dev/null 2>&1
  fi
  if [ "$(running)" != "0" ]; then
    ping -n 5 127.0.0.1 > /dev/null
    powershell -NoProfile -Command "Get-Process vibe -ErrorAction SilentlyContinue | Where-Object { \$_.Path -eq '$exe_w' } | Stop-Process -Force" > /dev/null 2>&1
    ping -n 2 127.0.0.1 > /dev/null
  fi
  touch -c "$L"      # (-c: never make a FILE called .buildlock when the folder is gone - mkdir could then never take it)
  build_rc=0
  powershell -NoProfile -Command "try { .\build.ps1 -Config Release $psname $tgt *> \"$(cygpath -w "$log")\" } catch { Write-Host \$_; exit 1 }" || build_rc=$?
  # (a source FILE named error.cpp - a dependency has one - is not an error: its name is taken out before the check;
  #  a real error inside it still matches, "error.cpp(12): error C2065" keeps its "error C2065")
  out=$(tr -d '\0' < "$log" | sed -E 's#[^ ]*error\.(c|cc|cpp|cxx)(\.obj|\.o)?##g' | grep -E "error|FAILED|Permission denied" | head -20)
  if echo "$out" | grep -q "LNK1104\|Permission denied\|C1041\|C1083.*pdb"; then ping -n 10 127.0.0.1 > /dev/null; continue; fi
  [ -n "$out" ] && echo "$out"
  if [ "$build_rc" != 0 ] && [ -z "$out" ]; then tr -d '\0' < "$log" | tail -10; out="exit $build_rc"; fi
  if [ -n "$out" ]; then echo "BUILD FAILED (try $i) - full output in $log"; rm -f "$mark"; exit 1; fi
  # Ninja scans dependencies once per pass. A header edited during compilation can
  # leave an early object reading a different struct layout from a later one.
  # The lock was touched just before this pass. Keep it until the inputs settle.
  changed=$(find src -type f \( -name '*.h' -o -name '*.hpp' -o -name '*.inl' -o -name '*.inc' \) -newer "$L" -print -quit)
  if [ -n "$changed" ]; then
    echo "$changed changed during compilation. Checking dependencies again."
    if [ "$i" = 6 ]; then
      echo "BUILD FAILED because headers kept changing"
      rm -f "$mark"
      exit 1
    fi
    continue
  fi
  if [ $dir/vibe.exe -nt "$mark" ]; then echo "BUILD DONE (try $i), $dir/vibe.exe linked now"
  else echo "BUILD DONE (try $i), nothing to link: $dir/vibe.exe is from $(date -r $dir/vibe.exe '+%H:%M:%S')"; fi
  rm -f "$mark"
  if [ $tests = 0 ] && [ $all = 0 ]; then
    echo "(the unit tests were NOT built: $dir/tests/vibe_tests.exe is from $(date -r $dir/tests/vibe_tests.exe '+%m-%d %H:%M' 2>/dev/null || echo 'never') - bld.sh${name:+ $name} --tests builds and runs them)"
    exit 0
  fi
  [ $tests = 2 ] && echo "(files under tests/ changed: the tests were built too)"
  if [ $tests = 1 ]; then
    rc=0
    # --tests=<tags>: only those categories ([a],[b] = a OR b in Catch2); "anim" = the animation suite
    flt=""; runs="vibe_tests vibe_anim_tests"; quick=""
    # plain --tests: the QUICK run - the tests named in tools/dev/slow_tests.txt (whole simulations, over a
    # second each: 75 of the suite's 95 s) are skipped. --tests=all runs every test (a release).
    if [ -z "$tags" ]; then
      while IFS= read -r l; do case "$l" in \#*|"") continue ;; esac; quick="$quick~\"${l//,/\\,}*\""; done < tools/dev/slow_tests.txt
      echo "(the quick run: the slow simulation tests are skipped - bld.sh --tests=all runs every test)"
    fi
    [ "$tags" = all ] && tags=""
    if [ -n "$tags" ]; then
      runs=""; anim=0
      for g in ${tags//,/ }; do
        if [ "$g" = anim ]; then anim=1; else flt="${flt:+$flt,}[$g]"; fi
      done
      [ -n "$flt" ] && runs="vibe_tests"
      [ $anim = 1 ] && runs="$runs vibe_anim_tests"
      echo "(only the categories $tags - the full run is for the shared build and a release)"
    fi
    for t in $runs; do
      args=()
      if [ "$t" = vibe_tests ]; then
        if [ -n "$flt" ]; then args+=("$flt")
        elif [ -n "$quick" ]; then args+=("$quick")
        fi
      fi
      report="$dir/tests/$t.last.log"
      if "$dir/tests/$t.exe" "${args[@]}" >"$report" 2>&1 && grep -q "All tests passed" "$report"; then
        echo "$t: $(tail -3 "$report" | tr '\n' ' ')"
      else
        rc=1
        echo "$t failed. Full output in $report"
        grep -m 5 -B 4 -A 9 'FAILED:\|fatal error\|unexpected exception' "$report" || true
        tail -5 "$report"
      fi
    done
    [ $rc = 0 ] && echo "TESTS PASSED" || { echo "TESTS FAILED (run $dir/tests/vibe_tests.exe for the list)"; exit 1; }
  fi
  exit 0
done
echo "$out"; echo "BUILD GAVE UP (locked files) - full output in $log"; rm -f "$mark"; exit 1
