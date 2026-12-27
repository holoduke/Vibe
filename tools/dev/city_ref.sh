#!/bin/bash
# THE CITY AS IT IS (2026-12-27, the owner on moving the city out of the engine: "graphics must still be the same, no degradation").
#   city_ref.sh make <name> [BUILD=<x>] [VAR=..]   27 fixed views of the city by day and by night (the wind stands still) and its frame times -> build/trshot/city/<name>/;
#                                                  and what makes it behave: everything solid, the ground, the roads, lights, gates and
#                                                  people's places (level.txt), and a day of its traffic by the server's simulation, seed 1
#                                                  (trips.txt): `cmp` wants those the same to the last digit
#   city_ref.sh cmp <before> <after> [<again>]     both side by side. <again>: a second `make` of the build BEFORE the change - what two
#                                                  runs of one build differ by (leaves, water, smoke); a picture over that is named
# Make <before> and <again> first, change something, make <after>. People and traffic are left out of the pictures (they are
# never twice in the same spot) and are in the frame times. CF=<cfg>: the settings to use (build/trshot/city.cfg, else the last ones).
cd "$(dirname "$0")/../.." || exit 1
D=build/trshot/city; mkdir -p $D
# eye x, metres over the ground, eye z, looking at x z, pitch
VIEWS="
castle            70   20   150      0     0  -0.12
castle_far      -220   60   620      0     0  -0.10
chapel            62    4   131     42   118  -0.02
station         1590    9   502   1616   545  -0.10
launch          1400   20   900   1500   830  -0.05
houses          1560    6   706   1500   700  -0.04
airfield        1500   25  -260    900  -430  -0.08
spotting        1105    8  -150   1070  -180  -0.06
power_station   1540   30 -3450   1705 -3760  -0.08
northbank        680   40 -3480    690 -3700  -0.15
quarry          -300   60   560   -480   430  -0.25
recycling      -1045   14  1262   -930  1360  -0.12
salvage         -920   10  1440   -870  1480  -0.10
afterglow        420   12  1600    510  1676  -0.10
mall            1262   12  1632   1358  1734  -0.06
fire_station    1500    8  1790   1551  1827  -0.06
works           1528    8  1985   1581  2025  -0.06
track           1300   25  2200   1160  2331  -0.15
police          1780   10  2300   1857  2355  -0.06
shoreside       1842   15  2532   1916  2655  -0.08
beach           2062    4  2800   2045  2700  -0.02
tower           1905   10  4205   1781  4096   0.20
hospital        1892    8  3900   1799  3960  -0.02
sports          1508   12  4008   1606  4096  -0.08
harbor          2140   15  4360   2200  4460  -0.08
anglers        -2478    7  5078  -2507  5041  -0.10
over_town       1768  240  3700   1740  2500  -0.18
"
case "$1" in
make)
  n=$2; shift 2; [ -n "$n" ] || { echo "make <name>"; exit 1; }
  [ -n "$CF" ] || { CF=$D/city.cfg; [ -f $CF ] || cp vibe_settings.cfg $CF 2>/dev/null; }
  [ -f "$CF" ] || { echo "no settings: CF=<cfg>"; exit 1; }
  cp "$CF" build/trshot/cityt_$n.cfg; rm -rf "${D:?}/$n"; mkdir -p $D/$n; rm -f build/trshot/city_${n}_*.png
  V=$(echo "$VIEWS" | awk 'NF >= 7 { printf "%sH%s,%s,%s,%.4f,%s", s, $2, $3 - 10000, $4, atan2($5 - $2, $4 - $6), $7; s = "/" }')
  c=$(echo "$VIEWS" | awk 'NF >= 7' | wc -l)
  for tod in day:11.0 night:21.5; do
    t=${tod%:*}; r=city_${n}_$t; sed -E "s/^time_of_day = .*/time_of_day = ${tod#*:}/" "$CF" > build/trshot/$r.cfg
    bash tools/dev/run.sh $r $(( 120 * c + 200 )) "$@" VIBE_TEST_HIDE=1 VIBE_TEST_NO_CLOSE=1 VIBE_TEST_SIZE=1920x1080 VIBE_SHOT_NO_HUD=1 VIBE_SHOT_NO_BODY=1 VIBE_NO_NPC=1 \
      VIBE_SHOT_WAIT_FULL=1 VIBE_TEST_PLANET_T=4.27e10 VIBE_TEST_ANIM_TIME=100 "VIBE_TEST_VIEWS=120:$V" VIBE_TEST_VIEWS_SHOT=build/trshot/$r.png \
      VIBE_DUMP_SOLIDS=$D/$n/solids_$t VIBE_DUMP_HOME_GROUND=$D/$n/ground.bin | tail -1
    i=0; for w in $(echo "$VIEWS" | awk 'NF >= 7 { print $1 }'); do mv build/trshot/${r}_$i.png $D/$n/${w}_$t.png || echo "no picture of $w, $t"; i=$((i + 1)); done
  done
  cat $D/$n/solids_*.txt | LC_ALL=C sort -u > $D/$n/solids.txt; rm -f $D/$n/solids_*.txt      # (what stood in any of the views)
  # a minute along the coast at 60 m/s, 12 m up, people and traffic about
  bash tools/dev/run.sh cityt_$n ${FR:-7000} "$@" VIBE_TEST_HIDE=1 VIBE_TEST_NO_CLOSE=1 VIBE_TEST_SIZE=1920x1080 VIBE_TEST_REALTIME=1 VIBE_TEST_PLANET_T=4.27e10 \
    "VIBE_TEST_VIEWS=999999:H1660,-9988,300,3.14,-0.08,11" VIBE_TEST_DOLLY=0,0,60 VIBE_TEST_DOLLY_GROUND=12 VIBE_LOG_FRAME_TIMES=1000 VIBE_DUMP_LEVEL=$D/$n/level.txt | tail -1
  b=build; for v in "$@"; do case "$v" in BUILD=build*) b=${v#BUILD=} ;; BUILD=*) b=build_${v#BUILD=} ;; esac; done
  [ -x $b/vibe_server.exe ] && $b/vibe_server.exe --traffic 1 1 near 2>&1 | sed -E "s, wall .*,,; s,^[0-9:.]+ ,,; s,[0-9.]+ ms,- ms,g" > $D/$n/trips.txt
  grep -a "\[frame-times\]" build/trshot/cityt_$n.log | cut -c14- > $D/$n/times.txt
  cat build/trshot/city_${n}_day.log build/trshot/city_${n}_night.log build/trshot/cityt_$n.log | grep -aE "ERROR|WARN" | grep -avE "\[(streamline|hitch)\]" | cut -c14-260 |
    sed -E "s,[0-9.]+ (ms|s|MB)\b,- \1,g; s,build_[a-z]*/,build/,g" | LC_ALL=C sort -u > $D/$n/complaints.txt      # (what a run says is missing or wrong)
  tail -3 $D/$n/times.txt | cut -c1-160; echo "$D/$n: $(ls $D/$n/*.png | wc -l) pictures" ;;
cmp)
  a=$D/$2; b=$D/$3; z=$D/$4; over=0
  ssim() { ffmpeg -hide_banner -i "$1" -i "$2" -lavfi ssim -f null - 2>&1 | grep -ao "All:[0-9.]*" | cut -c5-; }      # (1 = the same)
  printf "%-16s %8s %8s\n" picture "$3" "${4:-}"
  for f in $a/*.png; do
    w=$(basename $f .png); s=$(ssim $f $b/$w.png); r=""; [ -n "$4" ] && r=$(ssim $f $z/$w.png)
    m=$(awk -v s="${s:-0}" -v r="${r:-0.97}" 'BEGIN { if (s < r - 0.006) print "  <- LOOK" }'); [ -n "$m" ] && over=$((over + 1))
    printf "%-16s %8s %8s%s\n" $w "$s" "$r" "$m"
  done
  for t in $a $b ${4:+$z}; do echo "-- $t"; tail -1 $t/times.txt | cut -c1-200; done
  for f in solids.txt ground.bin level.txt trips.txt; do      # (the level's own files may lie in another folder now)
    norm() { [ "${f#*.}" = bin ] && cat "$1" || sed 's#levels/city/#assets/#g' "$1"; }
    if [ ! -s $a/$f ] || [ ! -s $b/$f ]; then echo "$f: not there to compare"
    elif cmp -s <(norm $a/$f) <(norm $b/$f); then echo "$f: the same ($(wc -l < $a/$f) lines)"
    else echo "$f: DIFFERENT, $(diff <(norm $a/$f) <(norm $b/$f) | grep -c "^[<>]") lines${4:+ (two runs of one build: $(diff <(norm $a/$f) <(norm $z/$f) | grep -c "^[<>]"))}"; fi
  done
  echo "said by $3 and not by $2:"; LC_ALL=C comm -13 <(sed 's#levels/city/#assets/#g' $a/complaints.txt | LC_ALL=C sort -u) <(sed 's#levels/city/#assets/#g' $b/complaints.txt | LC_ALL=C sort -u) | cut -c1-200 | head -20
  echo "$over pictures differ more than two runs of one build do" ;;
*) sed -n 2,9p "$0" ;;
esac
