"""Measure the winter cost at the gate and courtyard, with a forest control."""
import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# Player y is 75 cm below the eye. The courtyard is at 22 m.
VIEWS = {
    "gate": (0, 23, 24, 0, 0.12),
    "courtyard": (-6, 23, 6, 0.63, -0.10),
    "roofs": (16, 40, 22, -0.62, -0.48),
    "forest": (139.4, 30, -3.2, 0, -0.05),
}


def summary(log, season):
    seasons = re.findall(r'\[weather\] season: (\w+)', log)
    if not seasons or seasons[-1] != season or "max_frames reached" not in log:
        raise ValueError(f"Incomplete run or incorrect season for {season}")
    rows = []
    for line in log.splitlines():
        if "gpu-passes " in line and " | sum=" in line:
            rows.append({k: float(v) for k, v in re.findall(
                r'(\S+)=([0-9.]+)', line.split("gpu-passes ", 1)[1])})
    if len(rows) < 10:
        raise ValueError("Need at least ten GPU reports")
    # The logger omits passes below 0.05 ms. Its sum includes them.
    rows = rows[-10:]
    return {k: round(median(row.get(k, 0) for row in rows), 3)
            for k in sorted(set().union(*rows))}


def run(exe, out, name, season, frames):
    stem = out / f"{name}_{season}"
    cfg, log, shot = (stem.with_suffix(ext) for ext in (".cfg", ".log", ".png"))
    keys = "player_pos_x player_pos_y player_pos_z player_yaw player_pitch".split()
    settings = dict(zip(keys, VIEWS[name]))
    settings.update(render_scale=1, weather_enabled=1, weather_preset=0,
                    day_night_enabled=1, time_of_day=14, day_length_minutes=0,
                    season=3 if season == "winter" else 1)
    cfg.write_text("".join(f"{k} = {v}\n" for k, v in settings.items()))
    env = dict(os.environ, VIBE_CFG=str(cfg), VIBE_NO_NET="1", VIBE_NO_NPC="1",
               VIBE_PROF_ALWAYS="1", VIBE_TEST_SIZE="1280x720", VIBE_TEST_HOLD="1",
               VIBE_SHOT_NO_HUD="1", VIBE_SHOT_WAIT_FULL="1")
    env.pop("VIBE_TEST_GROUND", None)
    if name == "forest":
        env["VIBE_TEST_GROUND"] = "1"
    print(f"Running {stem.name}", flush=True)
    subprocess.run([str(exe), "--frames", str(frames), "--screenshot", str(shot),
                    "--screenshot-after", str(frames - 100), "--log", str(log)],
                   env=env, cwd=ROOT, check=True)
    if not shot.is_file():
        raise ValueError(f"Missing screenshot {shot}")
    return summary(log.read_text(errors="replace"), season)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/vibe.exe")
    parser.add_argument("--out", type=Path, required=True, help="New results directory")
    parser.add_argument("--frames", type=int, default=1500)
    parser.add_argument("--views", nargs="+", choices=VIEWS, default=list(VIEWS))
    args = parser.parse_args()
    if args.frames < 1200 or not args.exe.is_file():
        parser.error("Provide a built game executable and at least 1200 frames")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    results = {}
    for name in args.views:
        summer, winter = (run(args.exe.resolve(), out, name, season, args.frames)
                          for season in ("summer", "winter"))
        delta = {k: round(winter.get(k, 0) - summer.get(k, 0), 3)
                 for k in sorted(summer.keys() | winter.keys())}
        results[name] = dict(summer=summer, winter=winter, delta_ms=delta)
        (out / "results.json").write_text(json.dumps(results, indent=2))
        print(f"{name} GPU {summer['sum']:.2f} -> {winter['sum']:.2f} ms "
              f"({delta['sum']:+.2f} ms)")
        for key in sorted(delta, key=delta.get, reverse=True):
            if key != "sum" and delta[key] >= 0.1:
                print(f"  {key} +{delta[key]:.2f} ms")


if __name__ == "__main__":
    main()
