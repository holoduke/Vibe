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
    capture.validate_sequence(run["frames"], run.setdefault("sequence", 1), run.setdefault("stride", 1))
    fields = ("sequence", "stride", "frames", "motion", "size", "scale", "backend", "timings", "views", "overrides")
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
    return info, times, stem


def load_image(path, size):
    capture.verify_size(path, size)
    with Image.open(path) as image:
        return image.convert("RGB")


def detail(image):
    # Mean horizontal and vertical luminance difference. Exclude the wrapped border.
    luma = image.convert("L")
    w, h = luma.size
    total = 0
    for x, y in ((1, 0), (0, 1)):
        diff = ImageChops.difference(luma.crop((x, y, w, h)), luma.crop((0, 0, w-x, h-y)))
        total += ImageStat.Stat(diff).mean[0]
    return total / 2


def peak_channel(diff):
    r, g, blue = diff.split()
    return ImageChops.lighter(r, ImageChops.lighter(g, blue))


def worst_tile(peak):
    w, h = peak.size
    tiles = peak.resize((round(w / 32), round(h / 32)), Image.Resampling.BOX)
    return tiles.getextrema()[1]


def visual(a, b):
    diff = ImageChops.difference(a, b)
    peak = peak_channel(diff)
    w, h = a.size
    # A missing window can be invisible in the full-screen average.
    first, second = detail(a), detail(b)
    return dict(rgb_mae=sum(ImageStat.Stat(diff).mean) / 3,
                changed_pct=100 * sum(peak.histogram()[17:]) / (w*h),
                worst_tile=worst_tile(peak),
                detail_loss_pct=100 * (first-second) / max(first, 1.0))


def motion_error(prev_a, a, prev_b, b):
    # |(a - prev_a) - (b - prev_b)| per channel, saturated at 255.
    # Split positive and negative changes to preserve direction in Pillow.
    rise = ImageChops.difference(ImageChops.subtract(a, prev_a), ImageChops.subtract(b, prev_b))
    fall = ImageChops.difference(ImageChops.subtract(prev_a, a), ImageChops.subtract(prev_b, b))
    peak = peak_channel(ImageChops.add(rise, fall))
    return dict(motion_mae=ImageStat.Stat(peak).mean[0], motion_tile=worst_tile(peak))


def compare_sequence(first, second, run):
    # Hold just two adjacent pairs regardless of sequence length.
    prev_a = prev_b = None
    maxima, indices = {}, {}
    pairs = zip(capture.shots(first, run["sequence"]), capture.shots(second, run["sequence"]))
    for index, (left, right) in enumerate(pairs):
        a, b = load_image(left, run["size"]), load_image(right, run["size"])
        metrics = visual(a, b)
        if index:
            metrics.update(motion_error(prev_a, a, prev_b, b))
        for key, value in metrics.items():
            if key not in maxima or value > maxima[key]:
                maxima[key], indices[key] = value, index
        prev_a, prev_b = a, b
    return maxima, indices


WATER_AB = {"history": "VIBE_WATER_HISTORY", "piers": "VIBE_NO_PIER_GRID", "bounds": "VIBE_NO_REFLECTION_BOUNDS"}


def water_comparison(name, run, candidate):
    """Allow one named water control to change, preserving every other check."""
    key = WATER_AB[name]
    a, b = dict(run["overrides"]), dict(candidate["overrides"])
    old, new = a.pop(key, None), b.pop(key, None)
    if a != b:
        raise ValueError(f"Overrides other than {key} changed")
    if name == "history":
        if old not in (None, "0") or new not in ("1", "2", "3"):
            raise ValueError("Compare full-rate water to one history mode")
        if run["sequence"] < 2 or run["stride"] != 1:
            raise ValueError("History comparisons require consecutive frames")
    elif {old, new} != {None, "1"}:
        raise ValueError(f"Compare {key}=1 against an unset control")
    return dict(control=key, before=old, after=new)


def compare(args):
    run, before = load_run(args.before)
    candidate, after = load_run(args.after)
    water = water_comparison(args.water_ab, run, candidate) if args.water_ab else None
    changed = [key for key in run if candidate[key] != run[key] and not (water and key == "overrides")]
    if changed:
        raise ValueError("Capture settings differ in " + ", ".join(changed))
    report = {}
    for label in before:
        for season in ("summer", "winter"):
            base, old, a = read_scene(args.before, label, season, run, before[label][season])
            info, new, b = read_scene(args.after, label, season, run, after[label][season])
            name = f"{label}_{season}"
            if args.water_ab == "history":
                mode = water["after"]
                log = b.with_suffix(".log").read_text(errors="replace")
                marker = (f"[water] draw with history mode {mode} enabled" if run["motion"] == "hold"
                          else f"[water] one-frame history mode {mode},")
                if marker not in log:
                    raise ValueError(f"{name} cannot confirm water history mode {mode}")
            if base != info:
                raise ValueError(f"{name} used different render settings or GPUs {base} vs {info}")
            delta = {k: round(new.get(k, 0) - old.get(k, 0), 4) for k in sorted(old.keys() | new.keys())}
            flags = []
            for key, pct, floor in (("sum", args.time_pct, 0.2), ("frame_p50", args.time_pct, 0.2),
                                    ("frame_p99", args.p99_pct, 1.0)):
                if key in old and delta[key] > max(floor, old[key] * pct / 100):
                    flags.append(key)
            image, indices = compare_sequence(a, b, run)
            flags.extend(k for k, v in image.items() if v > getattr(args, k))
            report[name] = dict(capture=info, before_ms=old, after_ms=new, delta_ms=delta,
                                image={k: round(v, 4) for k, v in image.items()}, worst_frame=indices, flags=flags)
            if water:
                report[name]["water_ab"] = water
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--water-ab", choices=WATER_AB, help="Compare one isolated water option")
    parser.add_argument("--out", type=Path, help="Write full pass deltas and image measurements as JSON")
    limits = {"time_pct": (5, "GPU sum and p50 time increase, minimum 0.2 ms"),
              "p99_pct": (10, "p99 time increase, minimum 1 ms"),
              "rgb_mae": (3, "mean absolute RGB difference in 8-bit values"),
              "changed_pct": (3, "percent of pixels changing by over 16 in any channel"),
              "worst_tile": (24, "largest local mean change in peak channel, about 32x32 pixels"),
              "motion_mae": (2, "mean change in frame-to-frame motion residual, 8-bit peak channel"),
              "motion_tile": (20, "worst local motion residual in a roughly 32x32 tile"),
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
              + (f"motion {img['motion_mae']:.2f} local {img['motion_tile']:.0f}  " if "motion_mae" in img else "")
              + f"RGB MAE {img['rgb_mae']:.2f}  changed {img['changed_pct']:.2f}%  {status}")
    return int(any(row["flags"] for row in report.values()))


if __name__ == "__main__":
    sys.exit(main())
