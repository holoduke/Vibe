#!/bin/bash
# drive_ref.sh - THE FRAME TIMES OF TWO BUILDS, turn about, so that what else the machine does falls on both (city_ref.sh has the pictures)
#   bash tools/dev/drive_ref.sh <build a> <build b> [rounds, 2] [VAR=val ...]      a minute along the coast at 60 m/s, 12 m up, people and traffic about
# Said for every drive: ms a frame over each sixth of it (a sixth that is slow in one drive only: something else ran), the whole, the worst.
cd "$(dirname "$0")/../.." || exit 1
a=$1; b=$2; n=${3:-2}; shift 3 2>/dev/null || shift $#
[ -n "$b" ] || { sed -n 2,5p "$0" | cut -c3-; exit 1; }
CF=${CF:-build/trshot/city/city.cfg}
for i in $(seq 1 $n); do for x in $a $b; do
  r=drive_$x; cp "$CF" build/trshot/$r.cfg
  bash tools/dev/run.sh $r 7000 BUILD=$x "$@" VIBE_TEST_HIDE=1 VIBE_TEST_NO_CLOSE=1 VIBE_TEST_SIZE=1920x1080 VIBE_TEST_REALTIME=1 VIBE_TEST_PLANET_T=4.27e10 \
    "VIBE_TEST_VIEWS=999999:H1660,-9988,300,3.14,-0.08,11" VIBE_TEST_DOLLY=0,0,60 VIBE_TEST_DOLLY_GROUND=12 VIBE_LOG_FRAME_TIMES=1000 > /dev/null
  grep -a "\[frame-times\]" build/trshot/$r.log | perl -ne 'BEGIN { ($n0, $s0) = (0, 0) } if (/1001\.\.(\d+): mean ([\d.]+) ms, 1 % worst ([\d.]+) ms, 0\.1 % worst ([\d.]+)/ && $1 > 1000) { my ($n, $m) = ($1 - 1000, $2); $e = $n; ($t, $w, $v) = ($m, $3, $4); if ($n - $n0 >= 900) { push @p, sprintf "%5.1f", ($m * $n - $s0) / ($n - $n0); ($n0, $s0) = ($n, $m * $n) } } END { print "'$x' '$i': sixths @p   whole $t   1 % $w   0.1 % $v\n" }'
done; done
