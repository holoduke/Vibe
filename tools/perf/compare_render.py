"""Compare two complete castle_winter captures. Requires Pillow."""
import argparse
import json
import math
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat

import castle_winter as capture


def load_run(folder):
    run = json.loads((folder / "run.json").read_text())
    rows = json.loads((folder / "results.json").read_text())
    views = run["views"]
    if (not isinstance(views, list) or not views or len(views) != len(set(views))
            or set(views) - capture.VIEWS.keys() or run["frames"] < 1200
            or run["motion"] not in ("hold", "walk", "sprint", "drive", "face")
            or run["motion"] == "drive" and views != ["gate"]):
        raise ValueError(f"{folder} has an invalid capture plan")
    labels = ["hill"] if run["motion"] == "drive" else views
    if set(labels) != rows.keys():
        raise ValueError(f"{folder} results do not cover the requested views")
    capture.capture_size(run["size"])
    fields = ("frames", "motion", "size", "scale", "backend", "timings", "views", "overrides")
    return {key: run[key] for key in fields}, rows


def read_scene(folder, label, season, run, recorded):
    stem = folder / f"{label}_{season}"
    log = stem.with_suffix(".log").read_text(errors="replace")
    info = capture.capture_info(log, run["size"], run["backend"])
    if not info["gpu"]:
        raise ValueError(f"Missing Vulkan device in {stem}.log")
    times = capture.summary(log, season)
    if run["timings"]:
        times.update(capture.percentiles(log))
    if (times != recorded or times["sum"] <= 0 or
            any(not math.isfinite(t) or t < 0 for t in times.values())):
        raise ValueError(f"Invalid timings or results do not match {stem}.log")
    shot = stem.with_suffix(".png")
    capture.verify_size(shot, run["size"])
    with Image.open(shot) as image:
        return info, times, image.convert("RGB")


def detail(image):
    # Mean horizontal and vertical luminance difference. Exclude the wrapped border.
    luma = image.convert("L")
    w, h = luma.size
    total = 0
    for x, y in ((1, 0), (0, 1)):
        diff = ImageChops.difference(luma.crop((x, y, w, h)), luma.crop((0, 0, w-x, h-y)))
        total += ImageStat.Stat(diff).mean[0]
    return total / 2


def visual(a, b):
    diff = ImageChops.difference(a, b)
    r, g, blue = diff.split()
    peak = ImageChops.lighter(r, ImageChops.lighter(g, blue))
    w, h = a.size
    # A missing window can be invisible in the full-screen average.
    tiles = peak.resize((round(w / 32), round(h / 32)), Image.Resampling.BOX)
    first, second = detail(a), detail(b)
    return dict(rgb_mae=sum(ImageStat.Stat(diff).mean) / 3,
                changed_pct=100 * sum(peak.histogram()[17:]) / (w*h),
                worst_tile=tiles.getextrema()[1],
                detail_loss_pct=100 * (first-second) / max(first, 1.0))


def compare(args):
    run, before = load_run(args.before)
    candidate, after = load_run(args.after)
    changed = [key for key in run if candidate[key] != run[key]]
    if changed:
        raise ValueError("Capture settings differ in " + ", ".join(changed))
    report = {}
    for label in before:
        for season in ("summer", "winter"):
            base, old, a = read_scene(args.before, label, season, run, before[label][season])
            info, new, b = read_scene(args.after, label, season, run, after[label][season])
            name = f"{label}_{season}"
            if base != info:
                raise ValueError(f"{name} used different render settings or GPUs {base} vs {info}")
            delta = {k: round(new.get(k, 0) - old.get(k, 0), 4) for k in sorted(old.keys() | new.keys())}
            flags = []
            for key, pct, floor in (("sum", args.time_pct, 0.2), ("frame_p50", args.time_pct, 0.2),
                                    ("frame_p99", args.p99_pct, 1.0)):
                if key in old and delta[key] > max(floor, old[key] * pct / 100):
                    flags.append(key)
            image = visual(a, b)
            flags.extend(k for k, v in image.items() if v > getattr(args, k))
            report[name] = dict(capture=info, before_ms=old, after_ms=new, delta_ms=delta,
                                image={k: round(v, 4) for k, v in image.items()}, flags=flags)
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--out", type=Path, help="Write full pass deltas and image measurements as JSON")
    limits = {"time_pct": (5, "GPU sum and p50 time increase, minimum 0.2 ms"),
              "p99_pct": (10, "p99 time increase, minimum 1 ms"),
              "rgb_mae": (3, "mean absolute RGB difference in 8-bit values"),
              "changed_pct": (3, "percent of pixels changing by over 16 in any channel"),
              "worst_tile": (24, "largest local mean change in peak channel, about 32x32 pixels"),
              "detail_loss_pct": (8, "percent loss of average adjacent luminance difference")}
    for key, (value, description) in limits.items():
        parser.add_argument("--" + key.replace("_", "-"), type=float, default=value,
                            help=f"Allowed {description} (default {value})")
    args = parser.parse_args(argv)
    if any(not math.isfinite(getattr(args, k)) or getattr(args, k) < 0 for k in limits):
        parser.error("Thresholds must be finite and nonnegative")
    try:
        report = compare(args)
        if args.out:
            args.out.write_text(json.dumps(report, indent=2) + "\n")
    except (OSError, KeyError, TypeError, ValueError, argparse.ArgumentTypeError) as error:
        print(f"Invalid comparison — {error}", file=sys.stderr)
        return 2
    for name, row in report.items():
        d, img = row["delta_ms"], row["image"]
        status = "REVIEW " + ", ".join(row["flags"]) if row["flags"] else "OK"
        print(f"{name}  GPU {d['sum']:+.2f} ms  "
              + (f"p50 {d['frame_p50']:+.2f} ms  p99 {d['frame_p99']:+.2f} ms  " if "frame_p99" in d else "")
              + f"RGB MAE {img['rgb_mae']:.2f}  changed {img['changed_pct']:.2f}%  {status}")
    return int(any(row["flags"] for row in report.values()))


if __name__ == "__main__":
    sys.exit(main())
