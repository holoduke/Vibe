#!/bin/bash
# The takes whose camera is worked out beforehand (moves.py): drives each once, writes down where the car goes, and lays the camera's way and the sound along it:
#   bash tools/video/plan.sh [take ..]      -> build/trshot/video/plan/<take>.path (what shots.txt films) and build/trshot/video/clips/<take>.wav (what cut.py plays)
# Then: bash tools/video/capture.sh <take ..>. VIDEO_BUILD, VIDEO_CFG as there; PY=<python with numpy and scipy>.
# A drive is a shot of shots.txt without its camera: the same start, the same VIBE_* - so both runs are the same drive to the centimetre.
cd "$(dirname "$0")/../.." || exit 1
PY=${PY:-python}; D=build/trshot/video/plan; mkdir -p $D build/trshot/video/clips
# take | the drive (takes of one drive share it) | frames of it | the shot it is driven as | the engine heard ("" none) and what else drive_sound.py is told
takes='riverRace|race|4500|riverRace|comet27 water=2150
tunDive|tunnel|5300|tunOut2|comet27 tunnel=1366,9000
tunOut2|tunnel|5300|tunOut2|comet27 tunnel=0,4848
coastRoad|coast|2200|coastRoad|sportscar
nightRoad|night|1300|nightRoad|muscle
jetVolcano|jet|1160|jetVolcano|
cliffs|-||cliffs|
raven|-||raven|
surf|-||surf|'
while IFS='|' read -r n drive frames shot snd; do
  [ -n "$*" ] && ! echo " $* " | grep -q " $n " && continue
  t=-
  if [ "$drive" != - ]; then
    t=$D/$drive.trk
    if [ ! -s $t ] || [ -n "${AGAIN:-}" ]; then      # (AGAIN=1: drive it once more, after a change to the cars)
      grep -E "^(every|$shot) " tools/video/shots.txt | sed -E "s/VIBE_FILM_PATH=[^;]*//; s#^($shot( [^ ]+){5}) [0-9]+ [0-9]+ #\1 $frames 2 #" > $D/drive.shots
      sed -i "s#^\($shot .*\)\$#\1;VIBE_FILM_TRACK=$t#" $D/drive.shots
      SHOTS=$D/drive.shots VIDEO_SIZE=640x360 VIDEO_GAP=0 bash tools/video/capture.sh $shot; rm -f build/trshot/video/clips/$shot.mp4
    fi
  fi
  "$PY" tools/video/moves.py $n $t $D/$n.path || exit 1
  [ -n "$snd" ] && { "$PY" tools/video/drive_sound.py $n $t $D/$n.path $snd || exit 1; }
done <<< "$takes"
exit 0
