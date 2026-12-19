#!/bin/bash
# One rendered game and 200 local ENet observers. Use the same build for both.
# bash tools/dev/net_crowd.sh [cluster|spread|arrival] [build-name]
set -eu
cd "$(dirname "$0")/../.."
mode=${1:-cluster}
scenario=()
case "$mode" in
    cluster) layout=(); expected=200 ;;
    spread) layout=(spread); expected=50 ;;
    # The impact camera follows the car, so crowd visibility varies.
    arrival) layout=(arrival); expected=0; scenario=(VIBE_TEST_CAR_NPC_HIT=450,95) ;;
    *) echo "Use cluster, spread or arrival"; exit 2 ;;
esac
dir=build
if [ -n "${2:-}" ]; then dir="build_$2"; fi
test -x "$dir/vibe_server.exe" || { echo "Build the game and vibe_server first"; exit 2; }
mkdir -p build/trshot
name="net200_${mode}_$$"
base="build/trshot/$name"
if [ -f vibe_settings.cfg ]; then
    sed -E '/^(player_pos_[xyz]|player_yaw|player_pitch|time_of_day|day_length_minutes|cloud_speed|render_scale) =/d' vibe_settings.cfg > "$base.cfg"
fi
cat >> "$base.cfg" <<'CFG'

player_pos_x = 1622
player_pos_y = 49
player_pos_z = 581
player_yaw = 0
player_pitch = -0.28
time_of_day = 14.12
day_length_minutes = 0
cloud_speed = 0
render_scale = 0.74
CFG
echo "Game and client logs in $base.log and $base.visitors"
# Port zero asks the OS for a free loopback port. run.sh owns the game lock.
bash tools/dev/run.sh "$name" 3200 BUILD="${2:-}" "${scenario[@]}" VIBE_TEST_NET_HOST=0 VIBE_LOG_NET=1 \
    VIBE_TEST_HIDE=1 VIBE_TEST_SIZE=1920x1080 VIBE_TEST_REALTIME=1 VIBE_SHOT_NO_HUD=1 \
    VIBE_SHOT_WAIT_FULL=1 VIBE_PROF_ALWAYS=1 VIBE_PROF_DETAIL=1 VIBE_SHOT_AT_MS=26000 &
game=$!
while ! grep -q 'state  proj=' "$base.log" 2>/dev/null; do
    if ! kill -0 "$game" 2>/dev/null; then echo "Game ended before the first frame"; exit 1; fi
    ping -n 2 127.0.0.1 >/dev/null
done
port=$(sed -nE 's/.*game port ([0-9]+), discovery OFF.*/\1/p' "$base.log" | head -1)
if [ -z "$port" ]; then echo "No loopback host"; wait "$game"; exit 1; fi
rc=0
env -u VIBE_NET_ID "$dir/vibe_server.exe" --crowd "$port" 200 20 "${layout[@]}" > "$base.visitors" 2>&1 || rc=$?
grep '^\[crowd\]' "$base.visitors" || true
wait "$game" || rc=1
grep '\[netcrowd\]' "$base.log" | tail -4
# Fail if a full room never reached the renderer or lost a visible palette.
awk -v expected="$expected" '/\[netcrowd\]/ {
    split($4,p,"="); split($5,v,"="); split($6,d,"=");
    if (p[2]==200) { if (!expected || v[2]==expected) seen=1; if (v[2]!=d[2]) lost=1 }
} END {exit (!seen || lost)}' "$base.log" || { echo "Check the rendered crowd"; rc=1; }
exit "$rc"
