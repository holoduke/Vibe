#!/bin/bash
# THE TOWN'S LINES -> THE GAME'S VOICE FILES (2026-12-27; docs/systems/traffic-and-navigation.md "Town voices").
#   bash tools/voice/make_town.sh [<raw dir>]
# Each line of the table in src/engine/town_voice.cpp in eight voices, four women and four men, spoken by an open speech
# model that runs on this computer (town_lines.py; the model, its voices and its Python live OUTSIDE the repo:
# TTS=C:/Users/gillis/dev/kokoro - env = a venv with kokoro-onnx soundfile, models/kokoro-v1.0.onnx and voices-v1.0.bin of
# github.com/thewh1teagle/kokoro-onnx; the model is Apache 2.0). Writes assets/voice/town/<voice>/<line>.ogg - mono 24 kHz Vorbis,
# silence trimmed, -18 LUFS. After a line was added or changed: run it again; only what is missing or changed is spoken.
set -e
cd "$(dirname "$0")/../.."
raw=${1:-C:/Users/gillis/dev/voice_raw/town}
TTS=${TTS:-C:/Users/gillis/dev/kokoro}
"$TTS/env/Scripts/python.exe" tools/voice/town_lines.py src/engine/town_voice.cpp "$raw" "$TTS/models"
one() {
  o=assets/voice/town/$(basename "$(dirname "$1")")/$(basename "${1%.*}").ogg
  [ "$o" -nt "$1" ] && exit 0
  mkdir -p "$(dirname "$o")"
  ffmpeg -v error -y -i "$1" -ac 1 -af "silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.03,areverse,silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.08,areverse,loudnorm=I=-18:TP=-1.5:LRA=11,aresample=24000" -ar 24000 -c:a libvorbis -q:a 4 "$o" < /dev/null
}
export -f one
ls "$raw"/*/*.wav | xargs -P 8 -I{} bash -c 'one "{}"'
echo "$(ls assets/voice/town/*/*.ogg | wc -l) files, $(du -sh assets/voice/town | cut -f1)"
