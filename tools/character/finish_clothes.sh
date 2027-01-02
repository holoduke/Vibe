#!/bin/bash
# finish_clothes.sh      (2027-01-02; docs/systems/characters.md "Clothes that stay outside")
#
# What every cooked body in assets/people_mh goes through before the game draws it, in this order (about three minutes; running it again changes
# next to nothing): the seams of the finest level closed (close_holes.py) and its normals worked out again (smooth_cloth.py), the clothes of the two coarser levels made of it (thin_clothes),
# nothing of the trousers up under a loose shirt (loose_tops.py), no skin through the cloth (covered_skin.py), and how far the
# simulated cloth may move (cloth_room.py).
#   PY      a python with numpy and scipy
#   THIN    the thinning tool (default build/vibe_thin_clothes.exe; ./build.ps1 -Target vibe_thin_clothes)
#   BODIES  the bare bodies (tools/character/bare_body.py --out=<dir>; derived from the exports: never in the repository)
cd "$(dirname "$0")/../.." || exit 1
PY=${PY:?a python with numpy and scipy}; THIN=${THIN:-build/vibe_thin_clothes.exe}; N=8
[ -x "$THIN" ] || { echo "no $THIN: ./build.ps1 -Target vibe_thin_clothes"; exit 1; }
LOG=$(mktemp -d)
each() {   # each <name> <script> [args]: the files over N processes
  local name=$1; shift; local i
  for ((i = 0; i < N; i++)); do "$PY" "$@" --write --shard=$i/$N > "$LOG/$name.$i" 2>&1 & done; wait
  if grep -l "Traceback" "$LOG/$name".* > /dev/null; then grep -h -A12 Traceback "$LOG/$name".* | head -20; exit 1; fi
}
holes() {  # holes <level> <most rounds>
  local k
  for ((k = 1; k <= $2; k++)); do
    each holes$1_$k tools/character/close_holes.py "_lod$1"
    echo "[clothes] level $1, round $k: $(tail -qn1 "$LOG/holes$1_$k".* | awk '{h += $1; f += $3; s += $6; p += $(NF > 11 ? 11 : 0)} END {print h " holes, " f " folds, " s " open seams"}')"
    [ "$(tail -qn1 "$LOG/holes$1_$k".* | awk '{h += $1 + $6} END {print h + 0}')" = 0 ] && break
  done
}
holes 0 5
each smooth tools/character/smooth_cloth.py --only=_lod0      # (the coarser levels take their normals from it)
ls assets/people_mh/mh_*_body*_lod0.qchar | THIN="$THIN" LOG="$LOG" xargs -P $N -n 12 sh -c '"$THIN" --write "$@" > "$LOG/thin.$$"' thin || { grep -hv clothes "$LOG"/thin.*; exit 1; }
awk '/clothes/ {l = ($1 ~ /lod1/) ? 1 : 2; n[l]++; a[l] += $3; b[l] += $5} END {for (l = 1; l < 3; l++) printf "[clothes] level %d: %d files, %.0f -> %.0f triangles of cloth each\n", l, n[l], a[l] / n[l], b[l] / n[l]}' "$LOG"/thin.*
holes 1 2; holes 2 2
"$PY" tools/character/loose_tops.py --write | tail -1
each skin tools/character/covered_skin.py
grep -h "left;" "$LOG"/skin.* | sed -E 's/[:,;]//g' | awk '/neck/ {a += $2; b += $11; next} {c += $2; d += $11} END {print "[clothes] skin through the cloth of the coarser levels: " c " -> " d " places, the neck " a " -> " b}'
if [ -n "${BODIES:-}" ]; then "$PY" tools/character/cloth_room.py --bodies="$BODIES" --write | tail -1; "$PY" tools/character/cloth_loose.py; else echo "[clothes] BODIES not set: run cloth_room.py --bodies=<dir> --write yourself, then cloth_loose.py"; fi
echo "[clothes] done (what was said: $LOG)"
