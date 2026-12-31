#!/bin/bash
# Stage a release: the files the game uses, in their compact forms.
#
#   tools/release/stage.sh <version> [--prev <previous staging Vibe folder>] [--zip]
#
# Makes $VIBE_RELEASE_DIR/v<version>/Vibe (default C:/Users/gillis/dev/vibe_release) from this tree:
#   - assets: `git ls-files assets` plus what the previous release shipped under assets that is still
#     on disk (git-ignored maps the game reads), minus what the game does not read (DROP below);
#   - the textures that go through engine/texture.cpp (PACK_TEX) as packed BC7 copies only
#     (<source>.vtex - engine/tex_pack.h, made by build/vibe_texpack.exe), no source, no .qtc;
#   - every .mesh as its packed copy only (.pmesh - game/mesh_pack.h, build/vibe_meshpack.exe,
#     which reads it back and compares it with the text before it is kept); every .qchar and
#     .rockf as a losslessly packed .vpk (engine/seg_pack.h, checked byte for byte).
#     The two cast.vsi archives index the NPC rigs and hold these VPKs as independent compressed records.
#   - the place packages' packed index, levels/city/places/places.index, written here from the STAGED packages
#     (build/vibe_placepack.exe --index; engine/place_package.h "THE PACKED INDEX"): the game reads that one file at
#     start-up instead of every package's manifest. One lying in the tree is never copied (it may be out of date;
#     the game would notice and read the folders - place_package::index_fresh - but a release ships a fresh one);
#   - the road network, levels/city/world/home.roadnet, baked again from the STAGED tree (build/vibe_roadbake.exe;
#     engine/highway_roadnet.h): the game reads it instead of searching the roads at start-up;
#   - the exe and build/shaders/*.spv (from build_ship/ when it exists, else build/), the upscaler / latency DLLs and Vibe.cmd from the
#     previous staging folder; docs/screenshots, LICENSE, README.md.
# --zip: one zip beside the folder (Windows tar), Vibe-<version>-windows-x64.zip.
# Build first (vibe, vibe_texpack, vibe_meshpack, vibe_placepack, vibe_roadbake). Run from anywhere; nothing in the tree changes.
set -e
VER=""; PREV=""; ZIP=0
while [ $# -gt 0 ]; do
  case "$1" in
    --prev) PREV="$2"; shift 2 ;;
    --zip) ZIP=1; shift ;;
    *) VER="$1"; shift ;;
  esac
done
[ -n "$VER" ] || { echo "usage: stage.sh <version> [--prev <dir>] [--zip]"; exit 2; }
REPO=$(cd "$(dirname "$0")/../.." && pwd)
release_python=$(bash "$REPO/tools/release/python.sh")
ROOT=${VIBE_RELEASE_DIR:-/c/Users/gillis/dev/vibe_release}
OUT="$ROOT/v$VER"; DEST="$OUT/Vibe"
# The game's exe comes from the ship build (build_ship: whole-program optimisation, `./build.ps1 -Ship`
# or tools/perf/pgo.sh) when there is one, else from the daily build. VIBE_BUILD_DIR=<folder> picks one.
BLD=${VIBE_BUILD_DIR:-build}
[ -z "${VIBE_BUILD_DIR:-}" ] && [ -x "$REPO/build_ship/vibe.exe" ] && BLD=build_ship
echo "the exe and shaders come from $BLD/"
TEXPACK="$REPO/$BLD/vibe_texpack.exe"; MESHPACK="$REPO/$BLD/vibe_meshpack.exe"
[ -x "$TEXPACK" ] || TEXPACK="$REPO/build/vibe_texpack.exe"
[ -x "$MESHPACK" ] || MESHPACK="$REPO/build/vibe_meshpack.exe"
PLACEPACK="$REPO/$BLD/vibe_placepack.exe"
[ -x "$PLACEPACK" ] || PLACEPACK="$REPO/build/vibe_placepack.exe"
ROADBAKE="$REPO/$BLD/vibe_roadbake.exe"
[ -x "$ROADBAKE" ] || ROADBAKE="$REPO/build/vibe_roadbake.exe"
for t in "$TEXPACK" "$MESHPACK" "$PLACEPACK" "$ROADBAKE" "$REPO/$BLD/vibe.exe"; do [ -x "$t" ] || { echo "missing $t - build first"; exit 1; }; done
# (an exe built where external/FidelityFX-SDK is empty has no FSR in it and no FSR DLLs beside it: on a non-NVIDIA
#  card it then enlarges a small picture by plain filtering - the AMD test machine, 2026-12-06)
[ -f "$REPO/$BLD/amd_fidelityfx_loader_vk.dll" ] || { echo "$BLD has no FSR DLLs: built without external/FidelityFX-SDK (git submodule update --init) - not staged"; exit 1; }
[ -e "$DEST" ] && { echo "$DEST exists - remove it first"; exit 1; }
if [ -z "$PREV" ]; then   # the newest other staging folder that has a Vibe/build
  PREV=$(ls -d "$ROOT"/v*/Vibe 2>/dev/null | grep -v "/v$VER/" | sort -V | tail -1)
fi
[ -d "$PREV/build" ] || { echo "no previous staging folder (--prev): its DLLs and Vibe.cmd are needed"; exit 1; }
echo "staging $DEST (DLLs and Vibe.cmd from $PREV)"

# Textures loaded through engine/texture.cpp (world_textures.cpp: kWorldTexSpecs, kWorldSpomPaths,
# the stylized grass's normal + height, the rocky ground's three maps). They ship packed only.
# (Not the loading screen's picture: it is a blit source, which a block format cannot be.)
PACK_TEX="
assets/tex/Ground054/Ground054_2K-JPG_Color.jpg
assets/tex/Ground054/Ground054_2K-JPG_NormalGL.jpg
assets/tex/Bricks078/Bricks078_8K-JPG_Color.jpg
assets/tex/Bricks078/Bricks078_8K-JPG_NormalGL.jpg
assets/tex/Bricks078/Bricks078_SSDM.png
assets/tex/Wood048/Wood048_2K-JPG_Color.jpg
assets/tex/Wood048/Wood048_2K-JPG_NormalGL.jpg
assets/tex/Metal042A/Metal042A_2K-JPG_Color.jpg
assets/tex/Metal042A/Metal042A_2K-JPG_NormalGL.jpg
assets/tex/PaintedBricks001/PaintedBricks001_8K-JPG_Color.jpg
assets/tex/PaintedBricks001/PaintedBricks001_8K-JPG_NormalGL.jpg
assets/tex/PaintedBricks001/PaintedBricks001_8K-JPG_Displacement.jpg
assets/tex/Tiles130/Tiles130_8K-JPG_Color.jpg
assets/tex/Tiles130/Tiles130_8K-JPG_NormalGL.jpg
assets/tex/Tiles130/Tiles130_SSDM.png
assets/tex/Tiles074/Tiles074_8K-JPG_Color.jpg
assets/tex/Tiles074/Tiles074_8K-JPG_NormalGL.jpg
assets/tex/Tiles074/Tiles074_8K-JPG_Displacement.jpg
assets/stylized_grass/stylized-grass1-bl/stylized-grass1_normal-ogl.png
assets/stylized_grass/stylized-grass1-bl/stylized-grass1_height.png
assets/rocky_terrain/rocky-rugged-terrain-bl/rocky-rugged-terrain_1_albedo.png
assets/rocky_terrain/rocky-rugged-terrain-bl/rocky-rugged-terrain_1_normal-ogl.png
assets/rocky_terrain/rocky-rugged-terrain-bl/rocky-rugged-terrain_1_height.png
"
# What the game does not read (checked against src/ on 2026-12-01; keep it to files proven unused):
#  - decoded caches (.qtc) and earlier packed copies (made again here), Blender backups, sources;
#  - Blender scenes (.blend: a model script's by-product for looking at it - nothing in src/ opens one; 0.11.2 shipped
#    assets/rocket/rocket.blend, 8.4 MB) - 2026-12-06;
#  - Bricks078 / Tiles130 Displacement: their _SSDM.png replaced them (kWorldSpomPaths);
#  - Bricks067, Bricks076A, PaintedPlaster017, PavingStones131: named only in comments;
#  - the texture packs' previews, metallic maps, thumbnails, the rocky ground's AO.
DROP_RE='(/places\.index$|\.qtc$|\.vtex$|\.pmesh$|\.tmp$|\.blend1$|\.blend$|/src/|/preview_|_preview\.|_metallic\.png$|^assets/level1_heights\.bin$|^assets/tex/(Bricks078|Tiles130)/.*_Displacement|^assets/tex/(Bricks067|Bricks076A|PaintedPlaster017)/|^assets/terrain_pbr/PavingStones131/|^assets/terrain_pbr/([A-Za-z0-9]+)/\4\.png$|rocky-rugged-terrain_1_ao\.png$)'

cd "$REPO"
if [ -f assets/lafan/lafan1.zip ]; then
  for notice in assets/lafan/license.txt assets/lafan/NOTICE.txt; do
    [ -s "$notice" ] || { echo "Missing $notice - run tools/anim/lafan_fetch.sh"; exit 1; }
  done
fi
LIST=$(mktemp)
# (assets/people_mh: the MetaHuman people, git-ignored - the licence keeps them out of the public repo - cooked here by
#  tools/character/make_mh_people.py; a release ships them when this tree has them, with the notice below)
{ git ls-files assets levels ":!levels/*/code" docs/screenshots LICENSE README.md THIRD_PARTY.md world_sources.txt third_party/ommlod/LICENSE third_party/ommlod/meshoptimizer/LICENSE.md vibe_settings.cfg.default
  if [ -f assets/loader/haasnoot.bin ]; then echo assets/loader/haasnoot.bin; fi
  (cd "$PREV" && find assets -type f)
  if [ -d assets/people_mh ]; then find assets/people_mh -type f ! -name "*.log"; fi
  # (assets/mbricks: NVIDIA's MotionBricks weights, 0.72 GB, git-ignored - fetched and converted by tools/anim/mbricks_weights.sh;
  #  the NVIDIA Open Model Agreement allows shipping them with its text and the notice line, both in that folder)
  if [ -d assets/mbricks ]; then find assets/mbricks -type f; else echo "(no assets/mbricks: this release has no MotionBricks - tools/anim/mbricks_weights.sh)" >&2; fi
  # (assets/lafan: the LaFAN1 dataset, git-ignored, CC BY-NC-ND 4.0 - shipped ONLY as Ubisoft publishes it: lafan1.zip unmodified,
  #  its licence text and the notice line (tools/anim/lafan_fetch.sh). Never anything cooked from it: the game cooks it on the
  #  player's machine into cache/anim at its first start, and downloads the zip itself when a release has none.)
  if [ -f assets/lafan/lafan1.zip ]; then ls assets/lafan/lafan1.zip assets/lafan/license.txt assets/lafan/NOTICE.txt 2>/dev/null; else echo "(no assets/lafan: the game downloads LaFAN1 at its first start - tools/anim/lafan_fetch.sh)" >&2; fi ; } | sort -u > "$LIST"
mkdir -p "$DEST"
# Filter once and copy in batches. Forking several tools per file is expensive on Windows.
COPY=$(mktemp)
KEEP=$(mktemp)
trap 'rm -f "$COPY" "$KEEP" "$LIST"' EXIT
grep -vE "$DROP_RE" "$LIST" > "$KEEP"
n_drop=$(($(wc -l < "$LIST") - $(wc -l < "$KEEP")))
n_copy=0; n_mesh=0
while IFS= read -r f; do
  [ -f "$f" ] || continue
  [[ "$PACK_TEX" != *$'\n'"$f"$'\n'* ]] || continue
  dir=${f%/*}
  # Packages name their files and checksums, so copy those verbatim.
  if [[ ! -f "$dir/place.pkg" ]]; then
    case "$f" in
      *.mesh) packed="${f%.mesh}.pmesh" ;;
      *.qchar|*.rockf) packed="$f.vpk" ;;
      *) packed="" ;;
    esac
    if [[ -n "$packed" ]]; then
      mkdir -p "$DEST/$dir"
      "$MESHPACK" "$f" "$DEST/$packed" > /dev/null
      n_mesh=$((n_mesh + 1))
      continue
    fi
  fi
  printf '%s\0' "$f" >> "$COPY"
  n_copy=$((n_copy + 1))
done < "$KEEP"
xargs -0 -r cp -p --parents -t "$DEST" -- < "$COPY"
"$release_python" tools/release/cast_pack.py "$DEST"
if [[ -d "$DEST/assets/people_mh" ]]; then
  # Use the release interpreter when possible. An explicit empty override skips filtering.
  atlas_python=${VIBE_ATLAS_PYTHON-}
  if [[ -z "${VIBE_ATLAS_PYTHON+x}" ]] && "$release_python" -c 'import numpy' 2>/dev/null; then
    atlas_python="$release_python"
  fi
  if [[ -n "$atlas_python" ]]; then
    "$atlas_python" tools/release/pack_atlas.py assets/people_mh "$DEST/assets/people_mh"
  else
    echo "Keeping original character PNGs (atlas filtering disabled or NumPy unavailable)"
  fi
fi
n_tex=0
for f in $PACK_TEX; do
  [ -f "$f" ] || { echo "PACK_TEX source missing: $f"; exit 1; }
  mkdir -p "$DEST/$(dirname "$f")"
  line=$("$TEXPACK" "$f" "$DEST/$f.vtex")
  echo "$line" | sed "s|^.*/assets/|  assets/|"
  # (a map BC7 keeps badly comes out as plain RGBA8 mips - larger to download than its JPG/PNG:
  #  the source ships instead and the game decodes it as before)
  if echo "$line" | grep -q " RGBA8 "; then rm -f "$DEST/$f.vtex"; cp -p "$f" "$DEST/$f"; echo "    (the source ships instead)"; fi
  n_tex=$((n_tex + 1))
done

# The place packages' packed index, from the packages as they were staged (their files ship as they are, above).
# (the city is a level of its own, levels/city: a release without it would start on the bare planet)
[ -f "$DEST/levels/city/level.txt" ] && [ -f "$DEST/levels/city/world/home.places" ] || { echo "levels/city is not in the release - not staged"; exit 1; }
if [ -d "$DEST/levels/city/places" ]; then
  "$PLACEPACK" --index "$DEST/levels/city/places" | sed "s|^.*/levels/|  levels/|"
  "$PLACEPACK" --check "$DEST/levels/city/places" | sed "s|^.*/levels/|  levels/|"
  [ "${PIPESTATUS[0]}" = 0 ] || { echo "the places' packed index was not written, or is not what the staged packages hold - not staged"; exit 1; }
fi
# The road network as data (engine/highway_roadnet.h): written AGAIN from the staged tree (its places, its index, its
# track), so that its signature is the release's own - a stale file would only make the game search at every start,
# but a release ships a fresh one. vibe_roadbake runs the game's builder and reads the file back bit for bit.
( cd "$DEST" && "$ROADBAKE" ) | grep -E "home.roadnet|not " | sed "s|^.*/levels/|  levels/|"
[ "${PIPESTATUS[0]}" = 0 ] || { echo "the road network was not baked - not staged"; exit 1; }

mkdir -p "$DEST/build/shaders"
cp -p $BLD/vibe.exe "$DEST/build/"
# (what the city does itself, src/engine/level_code.h: beside its data, of the same build as the exe - the game takes no other)
[ -f "$BLD/levels/city/city.dll" ] || { echo "$BLD has no levels/city/city.dll: build it whole - not staged"; exit 1; }
cp -p $BLD/levels/city/city.dll "$DEST/levels/city/"
cp -p $BLD/shaders/*.spv "$DEST/build/shaders/"
cp -p "$PREV"/build/*.dll "$DEST/build/"
cp -p "$PREV/Vibe.cmd" "$DEST/"
# The Visual C++ runtime beside the exe (app-local, from the compiler's redistributable folder): the exe and the
# upscaler DLLs import MSVCP140 / VCRUNTIME140 / VCRUNTIME140_1, which a fresh Windows does not have - up to 0.14.0
# the game only started where some other program had installed them. (The universal CRT is part of Windows 10/11,
# vulkan-1.dll comes with the graphics driver.) VIBE_VCREDIST=<folder> picks another one.
VCREDIST=${VIBE_VCREDIST:-$(ls -d "/c/Program Files"*/"Microsoft Visual Studio"/*/*/VC/Redist/MSVC/[0-9]*/x64/Microsoft.VC14*.CRT 2>/dev/null | sort -V | tail -1)}
[ -f "$VCREDIST/vcruntime140_1.dll" ] || { echo "no Visual C++ redistributable folder found (VIBE_VCREDIST) - not staged"; exit 1; }
cp -p "$VCREDIST"/msvcp140*.dll "$VCREDIST"/vcruntime140*.dll "$DEST/build/"
# The credits for data that is not ours (docs/credits.md has the full list).
cat > "$DEST/CREDITS.txt" <<'CREDITS'
Vibe uses, among others (the full list: docs/credits.md and THIRD_PARTY.md in the source repository):
- LaFAN1 dataset (Ubisoft La Forge), CC BY-NC-ND 4.0, used unmodified; adapted locally at run time.
  https://github.com/ubisoft/ubisoft-laforge-animation-dataset - assets/lafan holds the zip as published, its licence
  text and notice. The game fits it to its own skeleton on your machine (cache/anim) and never distributes the result.
- 100STYLE motion capture (Ian Mason, Sebastian Starke, Taku Komura), CC BY 4.0.
- Bandai-Namco-Research-Motiondataset (Bandai Namco Research Inc.), CC BY-NC 4.0 (non-commercial use),
  https://github.com/BandaiNamcoResearchInc/Bandai-Namco-Research-Motiondataset - adapted (retargeted to the
  soldier) in assets/character/soldier.qanim, the clips named loco_*.
- AIST++ Dance Motion Dataset (annotations by Google LLC), CC BY 4.0, https://google.github.io/aistplusplus_dataset -
  adapted (retargeted, smoothed, cut into loops) in assets/character/dance_motion.qanim.
- CMU Graphics Lab Motion Capture Database, mocap.cs.cmu.edu (created with funding from NSF EIA-0196217).
CREDITS
if [ -d "$DEST/assets/people_mh" ]; then
  cat > "$DEST/METAHUMAN_NOTICE.txt" <<'NOTICE'
Some of the people in Vibe are MetaHumans, made with MetaHuman Creator (Epic Games, Inc.) and used under the
Unreal Engine End User License Agreement. MetaHuman is a trademark or registered trademark of Epic Games, Inc. in the
United States of America and elsewhere. The MetaHuman files in assets/people_mh may not be used to train or test any AI.
NOTICE
fi
if [ "${VIBE_DEFER_COMPACT:-0}" != 1 ]; then
  "$release_python" tools/release/compact.py "$DEST" --verifier "$TEXPACK"
fi
echo "copied $n_copy, packed $n_mesh models / characters / rock kits and $n_tex textures, left out $n_drop"
du -sh "$DEST" | sed 's/^/install size: /'

if [ $ZIP = 1 ]; then
  (cd "$OUT" && rm -f "Vibe-$VER-windows-x64.zip" && /c/Windows/System32/tar.exe -a -c -f "Vibe-$VER-windows-x64.zip" Vibe)
  ls -la "$OUT/Vibe-$VER-windows-x64.zip" | awk '{printf "zip: %.0f MB\n", $5 / 1e6}'
fi
