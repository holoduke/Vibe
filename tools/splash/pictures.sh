#!/usr/bin/env bash
# THE LOADING SCREEN'S PICTURES: assets/loader/pictures/*.jpg, 2560 x 1440, no HUD, no arms (docs/systems/loading-and-streaming.md).
#   bash tools/splash/pictures.sh <build name> <hour> <name> "<x,y,z,yaw,pitch/x,y,z,yaw,pitch/...>" [VAR=value ...]
# One run: a view each 330 frames -> build/trshot/<name>_<n>.png. Look at them; the good ones then become pictures with
#   ffmpeg -i build/trshot/<name>_0.png -q:v 3 assets/loader/pictures/<what>.jpg
# Keep what matters out of the lower left (the wordmark, the words) and off the foot (it is darkened from half the height down).
set -e
b=$1; hour=$2; n=$3; views=$4; shift 4
k=$(echo "$views" | tr '/' '\n' | wc -l)
sed -e "s/^third_person = .*/third_person = 0/;s/^time_of_day = .*/time_of_day = $hour/;s/^terrain_raymarch_scale = .*/terrain_raymarch_scale = 1/" vibe_settings.cfg > "build/trshot/$n.cfg"
bash tools/dev/run.sh "$n" $((k*330+500)) BUILD="$b" VIBE_TEST_SIZE=2560x1440 VIBE_TEST_HIDE=1 VIBE_NO_NET=1 VIBE_WX_STEADY=1 \
  VIBE_SHOT_NO_HUD=1 VIBE_SHOT_NO_BODY=1 "VIBE_TEST_VIEWS=330:$views" "VIBE_TEST_VIEWS_SHOT=build/trshot/$n.png" "$@"
