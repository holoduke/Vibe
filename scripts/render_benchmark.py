"""Paired headless renderer benchmarks. Run from Vibe's normal working directory."""
import argparse
import csv
import math
import os
from pathlib import Path
import re
import statistics
import subprocess

VIEWS = [
    ("station", "1640,42,548,-1.45,-0.03,14"),
    ("forest", "139.4,30,-3.2,0,-0.05,14"),
    ("river", "43,38,297,0,-0.48,14"),
    ("flight_300", "100,300,400,0.6,-0.25,14"),
    ("flight_700", "1600,700,600,0.6,-0.4,14"),
    ("flight_1500", "1600,1500,600,0.6,-0.75,14"),
    ("clouds_dusk", "100,36,400,0.6,0.46,18"),
]


def measure(log, trace, stay):
    frames = [(int(f), float(t)) for f, t, _ in
              (s.split() for s in trace.read_text().splitlines())]
    rows = []
    end = None
    for line in log.read_text(errors="replace").splitlines():
        match = re.search(r"\[test\] view (\d+) ends at frame (\d+)", line)
        if match:
            index, end = map(int, match.groups())
        elif end is not None and "gpu-passes " in line:
            # Drop the warm-up and the last frames used for optional screenshots.
            samples = sorted(t for f, t in frames if end-stay*0.75 <= f < end-25)
            if not samples or index != len(rows):
                raise ValueError(f"Missing measurements for view {index}")
            passes = dict((k, float(v)) for k, v in re.findall(r"(\w+)=([\d.]+)", line))
            rows.append(dict(view=VIEWS[index][0], frames=len(samples),
                             median_ms=statistics.median(samples),
                             p95_ms=samples[math.ceil(.95*len(samples))-1],
                             p99_ms=samples[math.ceil(.99*len(samples))-1],
                             gpu_sum_ms=passes["sum"],
                             terrain_hit=passes.get("terrain_hit", 0),
                             patches=sum(passes.get(k, 0) for k in ("terrain_patches", "patch_depth_early")),
                             clouds=sum(v for k, v in passes.items() if k.startswith("cloud_")),
                             lighting=sum(passes.get(k, 0) for k in (
                                 "light_vis", "deferred_lighting_main", "deferred_lighting",
                                 "lamp_dn", "refl_dn"))))
            end = None
    if len(rows) != len(VIEWS):
        raise ValueError(f"Incomplete run in {log}. Warm up the shader cache and retry.")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--stay", type=int, default=1200)
    parser.add_argument("--pairs", type=int, default=2)
    parser.add_argument("--shots", action="store_true")
    args = parser.parse_args()
    if args.stay < 200 or args.pairs < 1:
        parser.error("Use at least 200 frames per view and one pair")
    folder = args.output.resolve()
    folder.mkdir(parents=True, exist_ok=False)
    results = []
    for pair in range(args.pairs):
        for enabled in (pair % 2, 1-pair % 2):
            stem = folder / f"pair{pair}-{'new' if enabled else 'reference'}"
            log, trace = stem.with_suffix(".log"), stem.with_suffix(".txt")
            env = dict(os.environ, VIBE_RENDER_AB=str(enabled), VIBE_TEST_HOLD="1",
                       VIBE_TEST_REALTIME="1", VIBE_LOG_FRAME_MS=str(trace),
                       VIBE_SHOT_WAIT_FULL="1", VIBE_TEST_SIZE="1920x1080",
                       VIBE_TEST_VIEWS=f"{args.stay}:"+"/".join(v for _, v in VIEWS))
            if args.shots:
                env["VIBE_TEST_VIEWS_SHOT"] = str(stem.with_suffix(".png"))
            with log.open("w") as out:
                subprocess.run([str(args.exe.resolve()), "--frames", str(args.stay*len(VIEWS)+300)],
                               stdout=out, stderr=subprocess.STDOUT, env=env, check=True)
            if f"[render-ab] accelerated={enabled}" not in log.read_text(errors="replace"):
                raise RuntimeError(f"No A/B acknowledgement in {log}")
            results.extend(dict(pair=pair, accelerated=enabled, **row)
                           for row in measure(log, trace, args.stay))
            with (folder/"timings.csv").open("w", newline="") as out:
                writer = csv.DictWriter(out, fieldnames=list(results[0]))
                writer.writeheader()
                writer.writerows(results)
            print(stem, flush=True)


if __name__ == "__main__":
    main()
