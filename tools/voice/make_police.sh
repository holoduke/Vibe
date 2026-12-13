#!/bin/bash
# THE POLICE OFFICERS' RECORDED LINES -> THE GAME'S FILES (2026-12-13; docs/ARCHITECTURE.md "Police voices").
#   bash tools/voice/make_police.sh <raw dir>
# <raw dir>/<voice>/<file>.mp3 (or .wav): one recording a row of assets/voice/police/voices.txt (the bank: voice, sex,
# group, file, words - npc/police_voice.h). Writes assets/voice/police/<voice>/<file>.ogg the way make_voice.sh does a
# talk's lines - mono 48 kHz Vorbis q5, silence trimmed (30 ms kept before, 80 ms after), -18 LUFS, true peak -1.5 dB -
# and no face curve. Then it lists what the bank names and has no file, and prints each file's length and level
# (a line over 4 s, under 0.5 s or more than 3 dB off -18 LUFS wants a new recording).
set -e
cd "$(dirname "$0")/../.."
raw=$1
out=assets/voice/police
tmp=${TMP:-/tmp}/voice_police
mkdir -p $tmp
for f in "$raw"/*/*.mp3 "$raw"/*/*.wav; do
  [ -f "$f" ] || continue
  v=$(basename "$(dirname "$f")"); n=$(basename "${f%.*}")
  mkdir -p $out/$v
  ffmpeg -v error -y -i "$f" -ac 1 -af "silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.03,areverse,silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.08,areverse,loudnorm=I=-18:TP=-1.5:LRA=11,aresample=48000" -ar 48000 $tmp/x.wav
  ffmpeg -v error -y -i $tmp/x.wav -c:a libvorbis -q:a 5 $out/$v/$n.ogg
done
bad=0
while read -r v sex group file words; do
  case "$v" in ''|\#*) continue;; esac
  f=$out/$v/$file.ogg
  if [ ! -f "$f" ]; then echo "MISSING $f"; bad=1; continue; fi
  d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f")
  l=$(ffmpeg -nostats -i "$f" -af ebur128 -f null - 2>&1 | grep "I:" | tail -1 | sed 's/.*I: *//;s/ LUFS//')
  p=$(ffmpeg -i "$f" -af volumedetect -f null - 2>&1 | grep max_volume | sed 's/.*: //;s/ dB//')
  echo "$v/$file $d s $l LUFS peak $p dB"
done < $out/voices.txt
[ $bad = 0 ] && echo "police voice files in $out"
