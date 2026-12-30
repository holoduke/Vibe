#!/usr/bin/env bash
# THE FILMS ON HIGHMILL'S TOWERS (docs/systems/highmill.md "Screens that play a film"): from the raw clips (8 s, generated: a still picture first, then a
# clip that begins and ends in it) to what the game plays - H.264, 25 a second, no sound, no metadata, going round without a seam.
#   bash tools/planet/screen_films.sh <folder of the raw .mp4s> [name ..]
# A clip whose last picture is not its first (the flight) goes over into its own beginning.
set -e
RAW="$1"; shift
OUT="$(cd "$(dirname "$0")/../.." && pwd)/assets/sectors/highmill/film"      # (ramen and flight are shown in the Heights too: those two go to assets/kits/neo/film)
mkdir -p "$OUT"
one() {      # name, width x height, a filter for its picture
    local n="$1" size="$2" look="$3" src="$RAW/$1.mp4"
    [ -f "$src" ] || { echo "$n: no $src"; return 0; }
    local tail=", trim=end_frame=199, setpts=PTS-STARTPTS" crf=23      # (the last pictures are the first again)
    case "$n" in flight|racer) crf=25 ;; esac                                # (the two in which everything moves)
    if [ "$n" = flight ]; then      # 0.8 s over into the beginning
        ffmpeg -y -v error -i "$src" -an -map_metadata -1 -filter_complex \
            "[0:v]fps=25,scale=${size/x/:}:flags=lanczos,$look,split[a][b];[a]trim=start_frame=20:end_frame=200,setpts=PTS-STARTPTS[m];[b]trim=end_frame=20,setpts=PTS-STARTPTS[s];[m][s]xfade=transition=fade:duration=0.8:offset=6.4,format=yuv420p[v]" \
            -map "[v]" -c:v libx264 -preset slower -crf $crf -profile:v high -g 50 -bf 2 -color_primaries bt709 -color_trc bt709 -colorspace bt709 -movflags +faststart "$OUT/$n.mp4"
    else
        ffmpeg -y -v error -i "$src" -an -map_metadata -1 -vf "fps=25,scale=${size/x/:}:flags=lanczos,$look$tail,format=yuv420p" \
            -c:v libx264 -preset slower -crf $crf -profile:v high -g 50 -bf 2 -color_primaries bt709 -color_trc bt709 -colorspace bt709 -movflags +faststart "$OUT/$n.mp4"
    fi
    echo "$n $(ffprobe -v error -select_streams v -show_entries stream=width,height,nb_frames -of csv=p=0 "$OUT/$n.mp4") $(( $(stat -c %s "$OUT/$n.mp4") / 1024 )) KB"
}
want=" ${*:-dragon oracle ronin skull ramen flight whale racer} "
for l in "dragon 1088x1920 eq=saturation=1.12" "oracle 1088x1920 eq=saturation=1.10:gamma=1.05" "ronin 1088x1920 eq=saturation=1.08:gamma=1.10" "skull 1248x1664 eq=saturation=1.12" \
         "ramen 1600x1200 eq=saturation=1.10" "flight 1920x816 eq=saturation=1.35:gamma=1.35:contrast=1.08" "whale 1920x1088 eq=saturation=1.12:gamma=1.05" "racer 1920x1088 eq=saturation=1.15:gamma=1.05"; do
    set -- $l; case "$want" in *" $1 "*) one "$1" "$2" "$3" & ;; esac
done
wait
