#!/bin/bash
# Git Bash. Create a local release and an annotated tag. Nothing is pushed.
# Set VIBE_RELEASE_DIR to override the staging root.
set -euo pipefail
cd "$(dirname "$0")/../.."
version=${1:-}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9.]+)?$ ]] || { echo 'Usage: release.sh 1.2.3 [--check]'; exit 2; }
tag=v$version
root=${VIBE_RELEASE_DIR:-/c/Users/gillis/dev/vibe_release}
out="$root/$tag"
rev=$(git rev-parse HEAD)
clean() {
    [[ $(git rev-parse HEAD) == "$rev" && -z $(git status --porcelain --untracked-files=normal) ]] || {
        echo 'Release requires an unchanged clean checkout.' >&2; exit 1;
    }
}
if [[ ${2:-} == --check ]]; then
    bash -n tools/release/stage.sh
    powershell -NoProfile -File tools/deploy/check_assets.ps1
    echo "Checked inputs for $tag at $rev. No build or tag created."
    exit 0
fi
[[ $# == 1 && ! -e "$out" ]] || { echo 'Unexpected arguments or release directory already exists'; exit 2; }
clean
if git show-ref --verify --quiet "refs/tags/$tag"; then echo 'Tag exists'; exit 1; fi
mkdir -p build/trshot
lock=build/trshot/.buildlock_ship
mkdir "$lock" || exit 1
trap 'rmdir "$lock"' EXIT
powershell -NoProfile -File tools/deploy/check_assets.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -Ship -Test
clean
VIBE_DEFER_COMPACT=1 VIBE_BUILD_DIR=build_ship bash tools/release/stage.sh "$version"
out=$(cd "$out" && pwd)
# Keep smoke output outside the install and serialize with dev runs.
(
    until mkdir build/trshot/.runlock 2>/dev/null; do sleep 3; done
    lock="$PWD/build/trshot/.runlock"
    trap 'rmdir "$lock"' EXIT
    verifier="$PWD/build_ship/vibe_texpack.exe"
    packer="$PWD/tools/release/compact.py"
    cd "$out/Vibe"
    capture_stage() {
        VIBE_RELEASE_COOK=1 VIBE_NO_LAFAN=1 VIBE_CFG="../$1.cfg" VIBE_NO_NET=1 VIBE_TEST_HIDE=1 VIBE_TEST_SIZE=1280x720 \
            VIBE_NO_VTEX_WRITE=1 VIBE_TEST_ANIM_TIME=10 VIBE_TEST_HOLD=1 VIBE_SHOT_NO_HUD=1 VIBE_NO_NPC=1 \
            ./build/vibe.exe --screenshot "../$1.png" --screenshot-after 1100 --frames 1200 --log "../$1.log"
        test -s "../$1.png"
    }
    # Keep baseline caches outside the distributable and clear only our scratch directory.
    baseline=$(mktemp -d ../baseline.XXXXXX)
    check_stage() {
        # Cold runs generate caches while the station may still be streaming.
        # Compare only fully loaded scenes, and keep the cold logs for diagnosis.
        capture_stage "$1-cold"
        capture_stage "$1"
        awk '
            /\[place service_station\] main is in:/ { shell_ready=1 }
            /\[place service_station\] detail is in:/ { detail_ready=1 }
            /\[screenshot\] saved/ { captured=shell_ready && detail_ready }
            END { exit !captured }
        ' "../$1.log" || {
            echo "Missing station detail in $1" >&2
            exit 1
        }
    }
    VIBE_CACHE_DIR="$baseline" check_stage before
    python -c 'import shutil,sys; shutil.rmtree(sys.argv[1])' "$baseline"
    python "$packer" "$out/Vibe" --verifier "$verifier"
    check_stage smoke
    "$verifier" --compare-shots ../before.png ../smoke.png | tee ../visual-check.txt
)
previous=$(git describe --tags --abbrev=0 --match 'v[0-9]*' "$rev" 2>/dev/null || true)
{
    echo "# Vibe $tag"
    echo
    echo 'Extract the windows-x64 and people archives into the same folder and run Vibe/Vibe.cmd. Extract the startup archive there too for prebuilt world and vehicle data. MotionBricks is optional.'
    echo
    git log --no-merges --format='- %s' "${previous:+$previous..}$rev"
} > "$out/NOTES.md"
powershell -NoProfile -File tools/release/archives.ps1 -Directory "$(cygpath -w "$out")" -Version "$version"
clean
git tag -a "$tag" "$rev" -F "$out/NOTES.md"
echo "Local release $tag ready in $out"
