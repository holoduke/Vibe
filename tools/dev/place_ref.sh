#!/bin/bash
# place_ref.sh - THE CITY'S PLACES AT WORK, BEFORE AND AFTER A CHANGE (beside city_ref.sh, how it looks, and story_ref.sh, its scenes)
#   bash tools/dev/place_ref.sh make <name> [BUILD=<x> ...]     the rocket's flight, the hotel's lift, the club's floor and bowling lanes, the
#                                                             quarry's lorries, the airfield's aircraft, a car towed away, the jukebox, what
#                                                             flies and sails, the beach bar's evening, the spotters' caravan: pictures, and what each says it does (said_<run>.txt)
#   bash tools/dev/place_ref.sh cmp <before> <after> [<again>]  the pictures (1 = the same) and the lines that differ; <again>: a second
#                                                             recording of <before>, what two runs of one build differ by
# ONLY="rocket lift": those runs alone. CF=<cfg>: the settings (default build/trshot/city/city.cfg). Results: build/trshot/place/<name>/
cd "$(dirname "$0")/../.." || exit 1
export PATH="$PATH:$LOCALAPPDATA/Microsoft/WinGet/Links"
D=build/trshot/place; CF=${CF:-build/trshot/city/city.cfg}
case "$1" in
make)
  n=$2; shift 2; [ -n "$n" ] || { echo "make <name>"; exit 1; }
  [ -f "$CF" ] || { echo "no settings: CF=<cfg>"; exit 1; }
  mkdir -p "$D/$n"
  go() {      # <run> <frames> <every>,<pictures before the last> <x y z yaw pitch hour> <what of the log> <env ..>
    local -x NOHOLD=$NOHOLD; local k=$1 f=$2 q=$3 lines=$5 r=place_${n}_$1 c=${3#*,}; read -r x y z yaw pit tod <<< "$4"; shift 5
    [ -n "$ONLY" ] && [[ " $ONLY " != *" $k "* ]] && return
    sed -E "s/^player_pos_x = .*/player_pos_x = $x/; s/^player_pos_y = .*/player_pos_y = $y/; s/^player_pos_z = .*/player_pos_z = $z/; s/^player_yaw = .*/player_yaw = $yaw/; \
            s/^player_pitch = .*/player_pitch = $pit/; s/^time_of_day = .*/time_of_day = $tod/; s/^third_person = .*/third_person = 0/" "$CF" > build/trshot/$r.cfg
    bash tools/dev/run.sh $r $f "$@" VIBE_TEST_HIDE=1 VIBE_TEST_NO_CLOSE=1 VIBE_TEST_SIZE=1280x720 VIBE_SHOT_NO_HUD=1 VIBE_SHOT_NO_BODY=1 VIBE_SHOT_CLOCK=1 VIBE_TEST_PLANET_T=4.27e10 VIBE_SHOT_SEQ=$q | tail -1
    for i in $(seq 0 $c); do [ $i -lt $c ] && p=build/trshot/${r}_s$i.png || p=build/trshot/$r.png; mv $p $D/$n/${k}_$(printf %02d $i).png || echo "no picture $i of $k"; done
    grep -aE "$lines" build/trshot/$r.log | cut -c14- > $D/$n/said_$k.txt
    grep -aE " (ERROR|WARN) " build/trshot/$r.log | grep -avE "\[(streamline|hitch)\]" | cut -c14-260 | sed -E "s,[0-9.]+ (ms|s|MB)\b,- \1,g; s,build_[a-z0-9]*/,build/,g" | LC_ALL=C sort -u > $D/$n/complaints_$k.txt; }
  go rocket  3000 240,10 "1392 70 975 0.64 0.12 18.9"       "\[(rocket|globe)\]"     VIBE_TEST_ROCKET=3 "$@"
  go ride    2400 240,8  "1400 45.6 940 0.7 0.2 18.9"       "\[(rocket|globe)\]"     VIBE_TEST_ROCKET=1 VIBE_TEST_ROCKET_CAM=1 "$@"
  NOHOLD=VIBE_TEST_HOLD_NOT=1 \
  go lift    2600 200,10 "1781 90 4120 0 0 12"              "\[(tower|solstice)\]"   VIBE_TEST_LIFT=300 VIBE_LOG_TOWER=1 "$@"
  go club    1900 150,10 "512 54.4 1652 0.12 -0.05 22.6"    "\[(party|dj)\]"         VIBE_LOG_PARTY=1 "$@"
  go dance   1300 150,4  "514 53.4 1640 0.12 -0.05 22.6"    "\[(party|dj)\]"         VIBE_TEST_PARTY_DANCE=300 "$@"
  go bowling 1700 150,8  "484.88 58.45 1648.40 0 -0.1 22.6"  "\[party\]"              VIBE_TEST_PARTY_BOWL=400 "$@"
  go quarry  3000 300,8  "-425 97 425 -0.68 -0.12 11"       "\[(quarry|crusher)\]"   VIBE_LOG_QUARRY=1 "$@"
  go airfield 4200 400,8 "1240 72 -400 -0.68 -0.06 11"        "\[(airfield|jets)\]"    VIBE_LOG_AIRFIELD=1 VIBE_AIRFIELD_JET_SOON=1 VIBE_AIRFIELD_JET_LAND=1 VIBE_AIR_SEED=7 "$@"
  go tow     4200 400,8  "113 46.5 352 0 -0.1 11"            "\[(tow|recovery)\]"     VIBE_TEST_TOW=900,60 VIBE_TOW_LEFT=4 VIBE_TOW_AWAY=10 "$@"
  go juke    2000 300,5  "1602 43.6 537 -1.57 0 20"          "\[(station|juke)\]"     VIBE_LOG_STATION=1 VIBE_TEST_JUKE_SKIP=8 "$@"
  go outdoor 2700 300,8  "1900 60 4600 0 0 17"              "\[(harbour|outdoor|balloon|kite|yacht|glider)" \
     "VIBE_TEST_OUTDOOR=1:YACHT=0;450:YACHT=5;750:YACHT=2,40,200;1050:BALLOON=0;1350:BALLOON=2,60,10;1650:KITE=0;1950:KITE=1,-12;2250:GLIDER=0;2550:GLIDER=1" "$@"
  go beach   2600 300,7  "2040 26 2703 -0.5633 -0.05 19.6"      "\[(beach|beach-music)\]" VIBE_LOG_BEACH=1 VIBE_TEST_BEACH=21.6,1 VIBE_TEST_BEACH_FULL=1 "$@"
  go spotters 900 200,2  "1062 99.7 -178 0.7 -0.05 11"      "\[(spotting|minigame)\]" VIBE_TEST_SPOT_BUY=300,3 "$@"
  echo "$D/$n: $(ls $D/$n/*.png | wc -l) pictures, $(cat $D/$n/said_*.txt | wc -l) lines" ;;
cmp)
  a=$D/$2; b=$D/$3; z=$D/$4; over=0
  ssim() { ffmpeg -hide_banner -i "$1" -i "$2" -lavfi ssim -f null - 2>&1 | grep -ao "All:[0-9.]*" | cut -c5-; }
  for f in $a/*.png; do
    w=$(basename $f .png); s=$(ssim $f $b/$w.png); r=""; [ -n "$4" ] && r=$(ssim $f $z/$w.png)
    m=$(awk -v s="${s:-0}" -v r="${r:-0.97}" 'BEGIN { if (s < r - 0.01) print "  <- LOOK" }'); [ -n "$m" ] && over=$((over + 1))
    printf "%-14s %8s %8s%s\n" $w "$s" "$r" "$m"
  done
  d() { diff "$1/$3" "$2/$3" | grep -c '^[<>]'; }
  for f in $a/said_*.txt; do w=$(basename $f); echo "$w: $(d $a $b $w) of $(wc -l < $f) lines differ${4:+ (two runs of one build: $(d $a $z $w))}"; done
  echo "said by $3 and not by $2:"; LC_ALL=C comm -13 <(LC_ALL=C sort -u $a/complaints_*.txt) <(LC_ALL=C sort -u $b/complaints_*.txt) | head -20
  echo "$over pictures differ more than two runs of one build do" ;;
*) sed -n 2,9p "$0" | cut -c3- ;;
esac
