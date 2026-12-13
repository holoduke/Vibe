#!/bin/bash
# One SET of the game's signature tune from one start tune (engine/jingle.h):
#   bash tools/sound/make_jingle.sh <start tune: any audio file> <set number 1..8> [<hook seconds, default 2.4>]
#   -> assets/sounds/jingle/set_<n>/start.ogg   the tune as it is: silence cut off the front, at most 10 s, faded out
#      assets/sounds/jingle/set_<n>/busted.ogg  its first bars (the hook) slower and lower, dull, a low thud at the end
#      assets/sounds/jingle/set_<n>/again.ogg   a reversed swell into the hook's first notes, quicker and higher
# "busted" and "back again" are cut from the SAME audio, so the three are one theme whatever the tune is.
# All three: 48 kHz stereo Ogg Vorbis, levelled to -16.5 dBFS RMS (the music's level here) with the peak under -1 dBFS.
# Needs ffmpeg and perl. `bash tools/sound/make_jingle.sh --placeholders` writes three synthesised sets.
set -e
cd "$(dirname "$0")/../.."
TMP="${TEMP:-/tmp}/vibe_jingle_$$"; mkdir -p "$TMP"; trap 'rm -rf "$TMP"' EXIT
FF="ffmpeg -hide_banner -loglevel error -y"

level() {      # <in.wav> <out.ogg>: to -16.5 dBFS RMS, the peak not over -1 dBFS
    local st; st=$(ffmpeg -hide_banner -nostats -i "$1" -af volumedetect -f null - 2>&1)
    local g; g=$(echo "$st" | perl -ne '$m=$1 if /mean_volume: (-?[\d.]+)/; $p=$1 if /max_volume: (-?[\d.]+)/; END { $g=-16.5-$m; $g=-1.0-$p if $g>-1.0-$p; printf "%.2f", $g }')
    $FF -i "$1" -af "volume=${g}dB" -ar 48000 -ac 2 -c:a libvorbis -q:a 5 "$2"
    echo "  $2  ($(ffprobe -v error -show_entries format=duration -of csv=p=0 "$2" | cut -c1-4) s, ${g} dB)"
}

one_set() {    # <start tune> <n> <hook seconds>
    local src="$1" n="$2" hook="${3:-2.4}"
    local dir="assets/sounds/jingle/set_$n"; mkdir -p "$dir"
    # the tune itself: no silence before the first note, at most 10 s, a clean end
    $FF -i "$src" -af "silenceremove=start_periods=1:start_threshold=-45dB,atrim=0:10,aresample=48000" -ac 2 "$TMP/full.wav"
    local len; len=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$TMP/full.wav")
    local fo; fo=$(perl -e "printf '%.3f', $len - 0.7")
    $FF -i "$TMP/full.wav" -af "afade=t=in:d=0.004,afade=t=out:st=$fo:d=0.7" "$TMP/start.wav"
    level "$TMP/start.wav" "$dir/start.ogg"
    # busted: the hook 16 % slower and three semitones down (one resampling: tape slowing), dull, an echo, then a thud
    $FF -i "$TMP/full.wav" -f lavfi -i "aevalsrc='0.9*sin(2*PI*(46*t-3.2*exp(-t/0.08)))*exp(-t/0.38)*min(t/0.004,1)':s=48000:d=1.5" -filter_complex \
        "[0:a]atrim=0:$hook,asetrate=48000*0.84,aresample=48000,lowpass=f=1500,lowpass=f=2400,afade=t=in:d=0.004,afade=t=out:st=$(perl -e "printf '%.3f', $hook/0.84-0.5"):d=0.5,aecho=0.8:0.7:180|390:0.30|0.18,apad=pad_dur=1.6[h];
         [1:a]adelay=$(perl -e "printf '%d', ($hook/0.84-0.1)*1000"):all=1,pan=stereo|c0=c0|c1=c0[t];
         [h][t]amix=inputs=2:normalize=0:duration=first,atrim=0:$(perl -e "printf '%.3f', $hook/0.84+1.3"),afade=t=out:st=$(perl -e "printf '%.3f', $hook/0.84+0.7"):d=0.6" "$TMP/busted.wav"
    level "$TMP/busted.wav" "$dir/busted.ogg"
    # back again: the hook's first notes backwards as a swell, then forwards two semitones up and 12 % quicker
    local first; first=$(perl -e "printf '%.3f', $hook * 0.7")
    $FF -i "$TMP/full.wav" -filter_complex \
        "[0:a]atrim=0:0.9,areverse,afade=t=in:d=0.8:curve=qua,volume=0.5,highpass=f=300[sw];
         [0:a]atrim=0:$first,asetrate=48000*1.122,aresample=48000,highpass=f=140,afade=t=in:d=0.004,afade=t=out:st=$(perl -e "printf '%.3f', $first/1.122-0.35"):d=0.35,aecho=0.8:0.6:150|300:0.25|0.12,apad=pad_dur=0.9[up];
         [sw][up]concat=n=2:v=0:a=1,afade=t=out:st=$(perl -e "printf '%.3f', 0.9+$first/1.122+0.3"):d=0.6" "$TMP/again.wav"
    level "$TMP/again.wav" "$dir/again.ogg"
}

if [ "$1" = "--placeholders" ]; then
    for n in 1 2 3; do
        perl tools/sound/jingle_placeholder.pl $n "$TMP/ph_$n.wav"
        one_set "$TMP/ph_$n.wav" $n 2.4
    done
    exit 0
fi
[ -f "$1" ] && [ -n "$2" ] || { sed -n 2,10p "$0"; exit 1; }
one_set "$1" "$2" "$3"
