#!/bin/bash
# The trailer's shots (docs/video/trailer.mp4): each a run of the game through the run lock (one game copy at
# a time, as build/trshot/run.sh), N consecutive frames of 1920 x 1080 at the fixed 60 Hz step of a --frames run,
# written straight into build/trshot/video/clips/<name>.mp4 (--screenshot <file>.mp4 --screenshot-burst: the game feeds an ffmpeg).
# VIDEO_CFG=<file>: the settings to film with (a settings file with a sunny day; default build/trshot/jam2.cfg). A piece of a story scene: VIBE_STORY=intro;VIBE_STORY_FILM=<from>,<to>.
#   bash tools/video/capture.sh [name ...]          (no name: every shot of tools/video/shots.txt)
# VIDEO_BUILD=<name>: the exe of build_<name> (default: build\vibe.exe). The cut: tools/video/film.py.
# REAL TIME: a frame of the burst takes ~0.4 s to write, and the game's clock for water, wind, clouds and lamps is the
#   wall clock - so VIBE_SHOT_CLOCK=1 is always set here: that clock then goes a 60th of a second a frame like the
#   simulation, and the clip played at 60 fps shows everything at the game's own speed (v1 ran them ~24 x too fast).
# VIDEO_SIZE=640x360: a quick look at a take before the full one. VIDEO_LOCKS=<dir>: where the run lock is
#   (from another worktree: the shared tree's build/trshot - one game copy at a time on the machine).
# "BODY=1" among a shot's extras: the player's arms and weapon are drawn (first-person action).
# "HUD=1": the game's HUD stays in the picture (the aircraft's head-up display).
# shots.txt: name x y z yaw pitch first-frame frames hold more   (yaw, pitch in
#   radians, forward = (sin yaw, ., -cos yaw); hold 1: the held camera (VIBE_TEST_HOLD); more: VAR=val;...
#   "every VAR=val;cfg:<key>=<value>;...": what every shot after it has too (a shot's own come last and win).
#   or - (a ";" inside one value is written "|"); cfg:<key>=<value> sets a line of the settings file; the time of day is 15 h unless a cfg: says else)
cd "$(dirname "$0")/../.." || exit 1
export PATH="$PATH:$LOCALAPPDATA/Microsoft/WinGet/Links"
want="$*"
if [[ -n ${VIDEO_LOCKS:-} ]]; then R=$VIDEO_LOCKS/.runlock; else R=$(bash tools/dev/run_lock_path.sh) || exit 1; fi
B=${VIDEO_BUILD:+build_$VIDEO_BUILD}; B=${B:-build}; EXE=${VIDEO_EXE:-$B/vibe.exe}      # (VIDEO_EXE: an exe of another worktree, run from here)
BL=build/trshot/.buildlock${VIDEO_BUILD:+_$VIDEO_BUILD}
W=build/trshot/video
mkdir -p $W/clips $W/raw $W/look
# (a run takes 3 to 4 GB: none begins while less than 6 is free - VIDEO_FREE=<GB> - other work on the machine goes first)
room() { [ "$(awk '/^MemFree/{print int($2 / 1048576)}' /proc/meminfo 2>/dev/null || echo 99)" -ge "${VIDEO_FREE:-6}" ]; }
every=""
grep -v '^#' ${SHOTS:-tools/video/shots.txt} | while read n x y z yaw pitch after frames hold more; do
  [ -z "$n" ] && continue
  if [ "$n" = every ]; then every=$x; continue; fi
  [ "$more" = - ] && more=""; more="$every;$more"
  if [ -n "$want" ] && ! echo " $want " | grep -q " $n "; then continue; fi
  cfg=$W/v_$n.cfg
  sed -e "s/^player_pos_x = .*/player_pos_x = $x/" -e "s/^player_pos_y = .*/player_pos_y = $y/" \
      -e "s/^player_pos_z = .*/player_pos_z = $z/" -e "s/^player_yaw = .*/player_yaw = $yaw/" \
      -e "s/^player_pitch = .*/player_pitch = $pitch/" -e "s/^time_of_day = .*/time_of_day = 15/" \
      -e "s/^day_night_enabled = .*/day_night_enabled = 1/" -e "s/^day_length_minutes = .*/day_length_minutes = 1440/" -e "s/^weapons_enabled = .*/weapons_enabled = 0/" \
      ${VIDEO_CFG:-build/trshot/jam2.cfg} > $cfg
  for kv in $(echo "$more" | tr ';' ' '); do case "$kv" in cfg:*=*) k=${kv#cfg:}; k=${k%%=*}; v=${kv#*=}
      if grep -q "^$k = " $cfg; then sed -i "s/^$k = .*/$k = $v/" $cfg; else echo "$k = $v" >> $cfg; fi ;; esac; done
  out=$W/raw/$n
  rm -rf $out; mkdir -p $out
  set --
  [ "$hold" = 1 ] && set -- VIBE_TEST_HOLD=1
  [ "$more" != "-" ] && set -- "$@" $(echo "$more" | tr ';' ' ' | xargs -n1 | grep -v '^cfg:' | tr '|' ';')
  hud=VIBE_SHOT_NO_HUD=1; case "$more" in *HUD=1*) hud=VIBE_SHOT_HUD=1;; esac
  body=VIBE_SHOT_NO_BODY=1; case "$more" in *TPS*|*BODY=1*) body=VIBE_SHOT_BODY=1;; esac
  until room && mkdir "$R" 2>/dev/null; do
    room || { ping -n 10 127.0.0.1 > /dev/null; continue; }
    if bash tools/dev/run_lock_stale.sh "$R"; then rmdir "$R" 2>/dev/null; continue; fi
    ping -n 2 127.0.0.1 > /dev/null
  done
  while [ -d $BL ]; do ping -n 6 127.0.0.1 > /dev/null; done
  for try in 1 2 3; do
    touch -c "$R"
    env VIBE_CFG=$cfg VIBE_NO_NET=1 VIBE_TEST_SIZE=${VIDEO_SIZE:-1920x1080} VIBE_SHOT_CLOCK=1 VIBE_TEST_CINEMA=1 $hud $body "$@" \
        $EXE --frames $((after + frames + 60)) --screenshot $out/f.mp4 --screenshot-after $after --screenshot-burst $frames \
        --log $W/v_$n.log > /dev/null 2>&1 < /dev/null
    got=$(ffprobe -v error -count_packets -select_streams v:0 -show_entries stream=nb_read_packets -of csv=p=0 $out/f.mp4 2>/dev/null | tr -d '\r'); got=${got:-0}
    [ "$got" -ge $((frames - 2)) ] && break
    rmdir "$R" 2>/dev/null; ping -n 60 127.0.0.1 > /dev/null
    until mkdir "$R" 2>/dev/null; do ping -n 6 127.0.0.1 > /dev/null; done
  done
  rmdir "$R" 2>/dev/null
  if [ "$got" -gt 0 ]; then
    mv -f $out/f.mp4 $W/clips/$n.mp4
    # a sheet of 12 pictures across the shot, to look at
    ffmpeg -nostdin -hide_banner -loglevel error -y -i $W/clips/$n.mp4 -vf "select='not(mod(n\,$(( (got + 11) / 12 ))))',scale=480:-1,tile=4x3" -frames:v 1 -update 1 $W/look/$n.jpg
  fi
  rm -rf $out
  echo "$n: $got frames"
  sleep ${VIDEO_GAP:-20}      # the others waiting for the run lock get their turn
done
