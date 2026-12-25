#!/bin/bash
# recook_skins.sh <tiles dir> [<who> ...]     (2026-12-25; docs/systems/characters.md "Roots at the hairline")
#
# The SKIN tiles of the cast again (make_mh_people.py --skin-only) into a tiles folder of their own, four at a time; everybody
# with a tile when nobody is named. Then tools/character/skin_patch.py puts them in the atlas. Nothing else is written.
#   RAW    the cast's exports (default C:/Users/gillis/dev/mh_raw)    BLENDER the Blender exe    JOBS (4)
cd "$(dirname "$0")/../.." || exit 1
T=${1:?usage: recook_skins.sh <tiles dir> [<who> ...]}; shift
export T RAW=${RAW:-C:/Users/gillis/dev/mh_raw}
export BLENDER=${BLENDER:-"C:/Program Files/Blender Foundation/Blender 5.3/blender.exe"}
mkdir -p "$T/out"; for j in "$RAW"/_tiles/*.json; do [ -f "$T/$(basename "$j")" ] || cp "$j" "$T/"; done
whos=("$@"); [ ${#whos[@]} -eq 0 ] && whos=($(ls "$RAW"/_tiles/skin_*_c.npy | sed 's/.*skin_\(.*\)_c.npy/\1/' | grep -v '^micro$'))
one() {
  raw=$(sed -n "s/.*\"$1\": *\"\([^\"]*\)\".*/\1/p" "$RAW/_tiles/raw.json" | head -1); s=$(date +%s)
  [ -z "$raw" ] && { echo "[skins] $1: no export"; return; }
  "$BLENDER" -b --python-exit-code 9 --python tools/character/make_mh_people.py -- "$RAW/$raw" "$1" "$T/out" --tiles="$T" --skin-only --no-pack --no-face > "$T/log_$1.txt" 2>&1
  echo "[skins] $1: exit $? ($(( $(date +%s) - s )) s)"
}
export -f one
printf '%s\n' "${whos[@]}" | xargs -P "${JOBS:-4}" -I{} bash -c 'one {}'
echo "[skins] done"
