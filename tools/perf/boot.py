"""Measure game startup, shader waits and early frames from a Windows game directory."""
import argparse
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def report(log, trace):
    match = re.search(r"\[boot\] first submitted Playing frame ([\d.]+) s", log)
    frames = [float(line.split()[1]) for line in trace.splitlines() if line.strip()]
    if not match or len(frames) < 2:
        raise ValueError("Incomplete boot log or frame trace")
    times = sorted(frames[1:])  # the first sample has no preceding game frame
    def percentile(p):
        return times[math.ceil(p * len(times)) - 1]
    print(f"First play {match[1]} s, {len(times)} intervals, "
          f"p95 {percentile(.95):.2f} ms, p99 {percentile(.99):.2f} ms, "
          f"{sum(t > 50 for t in times)} over 50 ms")
    join = re.search(r"\[pipeline\] the start's (\d+) builds are in \(waited ([\d.]+) s at the end of the start\)"
                     r"(?:, (\d+) pending at join)?", log)
    if join:
        pending = f", {join[3]} still pending" if join[3] else ""
        print(f"  Startup queue {join[1]} pipelines{pending}, final shader wait {join[2]} s")
    settled = re.search(r"\[boot\]\s+([\d.]+) s\s+everything loaded", log)
    peak = max(times)
    print(f"  Longest interval {peak:.2f} ms, "
          + (f"background idle at {settled[1]} s" if settled else "background idle not observed"))
    for marker, count in (("[boot-step]", 5), ("[boot-cache]", 1), ("[boot] vehicles", 1),
                          ("[boot] fleet staging", 1), ("[boot] character detail", 1),
                          ("[texture] batch flush", 1), ("[stream] channel tiles", 1)):
        for line in [line for line in log.splitlines() if marker in line][:count]:
            print("  " + line[line.index(marker):])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=Path("build/vibe.exe"))
    parser.add_argument("--cfg", type=Path, default=Path("vibe_settings.cfg"))
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--cold-driver", action="store_true")
    parser.add_argument("--compare-shaders", action="store_true",
                        help="After warming assets, force two shader rebuilds with all and selected startup variants")
    parser.add_argument("--compare-streaming", action="store_true",
                        help="After warming the game cache, compare eager and phased character and vehicle uploads")
    args = parser.parse_args()
    if args.frames < 2 or not args.exe.is_file():
        parser.error("Provide the game executable and at least two frames")
    with tempfile.TemporaryDirectory(prefix="vibe-boot-") as tmp:
        cache = Path(tmp).resolve() / "cache"
        cache.mkdir()
        runs = ["empty game cache", "warm game cache"]
        if args.compare_streaming:
            runs += ["eager character and vehicle uploads", "phased character and vehicle uploads"]
        if args.compare_shaders:
            runs += ["forced all startup variants", "forced selected startup variants"]
        elif args.cold_driver:
            runs.append("forced shader rebuild with warm assets")
        for name in runs:
            print(name, flush=True)
            out = cache.parent / name.replace(" ", "-")
            out.mkdir()
            cfg, log, trace = out / "settings.cfg", out / "game.log", out / "frames.txt"
            if args.cfg.is_file():
                shutil.copyfile(args.cfg, cfg)
            env = dict(os.environ, VIBE_CACHE_DIR=str(cache), VIBE_CFG=str(cfg),
                       VIBE_REGION_DIR=str(cache / "regions"), VIBE_NO_NET="1",
                       VIBE_LOG_INIT="1", VIBE_NO_LAFAN_FETCH="1", VIBE_TEST_HIDE="1",
                       VIBE_TEST_REALTIME="1", VIBE_LOG_FRAME_MS=str(trace))
            env.pop("VIBE_TEST_COLD_COMPILE", None)
            if args.compare_streaming:
                for key in ("VIBE_FULL_CAST", "VIBE_FULL_FLEET", "VIBE_RELEASE_COOK", "VIBE_MESH_LOD"):
                    env.pop(key, None)
                if name.startswith("eager"):
                    env.update(VIBE_FULL_CAST="1", VIBE_FULL_FLEET="1")
            if name.startswith("forced"):
                env["VIBE_TEST_COLD_COMPILE"] = "1"
            if args.compare_shaders:
                for key in ("VIBE_STARTUP_ALL_PIPELINES", "VIBE_NO_EARLY_SHADERS", "VIBE_STARTUP_BUILDS_OLD",
                            "VIBE_NO_PIPELINE_CACHE"):
                    env.pop(key, None)
                if name.startswith("forced"):
                    env["VIBE_NO_PIPELINE_CACHE"] = "1"
                    # Both forced runs start with the same size-based cost estimates.
                    (cache / "vibe_pipeline_times.txt").unlink(missing_ok=True)
                if name == "forced all startup variants":
                    env["VIBE_STARTUP_ALL_PIPELINES"] = "1"
            try:
                subprocess.run([str(args.exe.resolve()), "--frames", str(args.frames),
                                "--log", str(log)], env=env, check=True, timeout=900)
                report(log.read_text(errors="replace"), trace.read_text())
            except Exception:
                if log.exists():
                    print(log.read_text(errors="replace")[-2000:])
                raise


if __name__ == "__main__":
    main()
