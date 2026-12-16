#!/bin/bash
# Called from the project root. Linked worktrees share a GPU with the main
# checkout. Keep its original lock path so older scripts still participate.
set -eu
root=$PWD
if common=$(git rev-parse --path-format=absolute --git-common-dir 2>/dev/null); then
    case "$common" in
        */.git) root=${common%/.git} ;;
        *) root=$common ;; # bare repository or separate Git directory
    esac
fi
mkdir -p "$root/build/trshot"
cd "$root/build/trshot"
printf '%s/.runlock\n' "$(pwd -P)"
