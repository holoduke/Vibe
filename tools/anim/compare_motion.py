"""Build a self-contained side-by-side replay from pairs of gait report traces."""
import argparse
import csv
import json
from pathlib import Path


def trace(path):
    with open(path, newline="", encoding="utf-8") as stream:
        reader = csv.reader(stream)
        header = next(reader)
        frames = [[v if key == "clip" else float(v)
                   for key, v in zip(header, row)] for row in reader]
    if not frames or any(len(row) != len(header) or row[0] != i
                         for i, row in enumerate(frames)):
        raise ValueError(f"{path} has incomplete frames")
    return header, frames


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--pair", nargs=3, action="append", required=True,
                        metavar=("SCENARIO", "BEFORE", "AFTER"))
    args = parser.parse_args()
    cases = []
    for name, old, new in args.pair:
        header, a = trace(old)
        other, b = trace(new)
        if header != other or len(a) != len(b):
            parser.error(f"{name} needs matching skeletons and frame counts")
        cases.append(dict(name=name, header=header, tracks=[a, b]))
    data = json.dumps(cases, allow_nan=False, separators=(",", ":")).replace("<", r"\u003c")
    template = Path(__file__).with_name("motion_view.html").read_text(encoding="utf-8")
    args.output.write_text(template.replace("/*TRACES*/", data), encoding="utf-8")


if __name__ == "__main__":
    main()
