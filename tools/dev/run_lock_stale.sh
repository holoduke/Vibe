#!/bin/bash
# run_lock_stale.sh <lock dir> : is the run lock (run_lock_path.sh) a left-over? Yes when it is over 12 minutes old and no game
# runs, or over an hour old. (By its age alone a long run lost its lock halfway, and a second game started beside it; 2026-12-28)
[ -n "$(find "$1" -maxdepth 0 -mmin +12 2>/dev/null)" ] || exit 1
[ -n "$(find "$1" -maxdepth 0 -mmin +60 2>/dev/null)" ] && exit 0
! tasklist 2>/dev/null | grep -qi '^vibe\.exe'
