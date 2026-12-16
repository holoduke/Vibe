"""Compare two vibe_gait_report --details runs on the same asset."""
import argparse
import csv
import math
import statistics
import sys


def load(path):
    rows = {}
    fields = ("slide_pairs", "slide_cm_s", "turn_peak_deg", "turn_p99_deg",
              "pop_cm", "planted_pct", "cpu_ms", "flips_s")
    with open(path, newline="", encoding="utf-8") as file:
        for record in csv.DictReader(file):
            name = record["scenario"]
            if name in rows or None in record:
                raise ValueError(f"{path} has a duplicate or malformed row for {name}")
            values = {key: float(record[key]) for key in fields}
            if not all(math.isfinite(x) and x >= 0 for x in values.values()):
                raise ValueError(f"{path} has an invalid measurement for {name}")
            rows[name] = values
    if not rows:
        raise ValueError(f"{path} has no scenarios")
    return rows


def compare(before, after):
    if before.keys() != after.keys():
        raise ValueError(f"Different scenarios {sorted(before.keys() ^ after.keys())}")
    missing, changes, failures, ratios = [], [], [], []
    # Small shifts of a single contact frame are common at a transition.
    limits = {"slide_cm_s": .3, "turn_peak_deg": 1., "turn_p99_deg": 1.,
              "pop_cm": .5, "flips_s": .25}
    for name, old in before.items():
        new = after[name]
        if old["cpu_ms"] > 0:
            ratios.append(new["cpu_ms"]/old["cpu_ms"])
        if not new["slide_pairs"]:
            missing.append(name)
        lost = (new["slide_pairs"] < old["slide_pairs"]*.9 or
                new["planted_pct"] < old["planted_pct"]-3.)
        if lost:
            failures.append(f"{name} lost contact coverage")
        for key, threshold in limits.items():
            if key == "slide_cm_s" and (lost or not min(old["slide_pairs"], new["slide_pairs"])):
                continue
            delta = new[key]-old[key]
            if abs(delta) > threshold:
                changes.append((abs(delta)/threshold, f"{name} {key} {old[key]:.3f} -> {new[key]:.3f}"))
            if delta > threshold:
                failures.append(f"{name} {key}")
    for _, line in sorted(changes, reverse=True):
        print(line)
    print(f"{len(before)} scenarios, {len(missing)} without support pairs")
    print(" ".join(missing))
    if ratios:
        print(f"Median timing ratio {statistics.median(ratios):.3f}x (informational)")
    for issue in failures:
        print("Review", issue)
    return int(bool(failures))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline")
    parser.add_argument("candidate")
    args = parser.parse_args()
    try:
        sys.exit(compare(load(args.baseline), load(args.candidate)))
    except (ValueError, KeyError, OSError, TypeError) as error:
        parser.error(str(error))
