#!/bin/bash
# story_ref.sh - THE STORYLINE BEFORE AND AFTER A CHANGE (the scenes' half of tools/dev/city_ref.sh)
#   bash tools/dev/story_ref.sh make <name> [BUILD=<x> ...]     both scenes from start to end (a picture every 4 s, where the camera, the
#                                                             actors, the sounds and the light are) and the game as it goes on after the intro
#   bash tools/dev/story_ref.sh cmp <before> <after> [<again>]  the pictures (1 = the same) and the lines that differ; <again>: a second
#                                                             recording of <before>, what two runs of one build differ by
# CF=<cfg>: the settings (default build/trshot/city/city.cfg). Results: build/trshot/story/<name>/
cd "$(dirname "$0")/../.." || exit 1
export PATH="$PATH:$LOCALAPPDATA/Microsoft/WinGet/Links"
D=build/trshot/story; CF=${CF:-build/trshot/city/city.cfg}
case "$1" in
make)
  n=$2; shift 2; [ -n "$n" ] && [ ! -e "$D/$n" ] || { echo "make <a new name>"; exit 1; }
  [ -f "$CF" ] || { echo "no settings: CF=<cfg>"; exit 1; }
  mkdir -p "$D/$n"
  go() {      # <run> <frames> <pictures> <env ..>
    local r=story_${n}_$1 f=$2 k=$3; shift 3; cp "$CF" build/trshot/$r.cfg
    bash tools/dev/run.sh $r $f "$@" VIBE_TEST_HIDE=1 VIBE_TEST_NO_CLOSE=1 VIBE_TEST_SIZE=1280x720 VIBE_LOG_STORY=1 VIBE_TEST_PLANET_T=4.27e10 VIBE_TEST_ANIM_TIME=100 | tail -1
    for i in $(seq 0 $((k - 1))); do [ $i -lt $((k - 1)) ] && p=build/trshot/${r}_s$i.png || p=build/trshot/$r.png; mv $p $D/$n/${r#story_${n}_}_$(printf %02d $i).png || echo "no picture $i of $r"; done
    grep -a "\[story\]" build/trshot/$r.log | cut -c14- | grep -av "audio frame" >> $D/$n/said.txt
    grep -aE " (ERROR|WARN) " build/trshot/$r.log | grep -avE "\[(streamline|hitch)\]" | cut -c14-260 | sed -E "s,[0-9.]+ (ms|s|MB)\b,- \1,g; s,build_[a-z]*/,build/,g" | LC_ALL=C sort -u >> $D/$n/complaints.txt; }
  s=$(seq -s, 2 4 98); go intro 8000 26 "$@" VIBE_STORY=intro VIBE_STORY_SHOTS=$s,100.8
  s=$(seq -s, 1 3 25); go general 3000 10 "$@" VIBE_STORY=general VIBE_STORY_SHOTS=$s,26
  go after 1100 1 "$@" VIBE_STORY=intro VIBE_STORY_AT=98
  echo "$D/$n: $(ls $D/$n/*.png | wc -l) pictures, $(wc -l < $D/$n/said.txt) lines" ;;
cmp)
  a=$D/$2; b=$D/$3; z=$D/$4; over=0
  ssim() { ffmpeg -hide_banner -i "$1" -i "$2" -lavfi ssim -f null - 2>&1 | grep -ao "All:[0-9.]*" | cut -c5-; }
  for f in $a/*.png; do
    w=$(basename $f .png); s=$(ssim $f $b/$w.png); r=""; [ -n "$4" ] && r=$(ssim $f $z/$w.png)
    m=$(awk -v s="${s:-0}" -v r="${r:-0.97}" 'BEGIN { if (s < r - 0.006) print "  <- LOOK" }'); [ -n "$m" ] && over=$((over + 1))
    printf "%-14s %8s %8s%s\n" $w "$s" "$r" "$m"
  done
  d() { diff "$1/$3" "$2/$3" | grep -c '^[<>]'; }
  echo "lines of the scenes that differ: $(d $a $b said.txt) of $(wc -l < $a/said.txt)${4:+ (two runs of one build: $(d $a $z said.txt))}"
  echo "said by $3 and not by $2:"; LC_ALL=C comm -13 <(LC_ALL=C sort -u $a/complaints.txt) <(LC_ALL=C sort -u $b/complaints.txt) | head -20
  echo "$over pictures differ more than two runs of one build do" ;;
*) sed -n 2,8p "$0" | cut -c3- ;;
esac
