"""Compare summer and winter at the castle, in the forest or along the river."""
import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# Player y is 75 cm below the eye. The courtyard is at 22 m.
VIEWS = {
    "gate": (0, 23, 24, 0, 0.12),
    "courtyard": (-6, 23, 6, 0.63, -0.10),
    "roofs": (16, 40, 22, -0.62, -0.48),
    "forest": (139.4, 30, -3.2, 0, -0.05),
}
DEFAULT_VIEWS = tuple(VIEWS)
# Deliberately hold the eye over the channel. Ground snapping would
# submerge the camera and measure the underwater pass instead.
VIEWS.update({
    "river_bridge": (38, 25.5, 319, 0.24, -0.23),
    "river_rapids": (342, 24.5, 525, -1.32, -0.21),
    "river_bank": (306, 24, 513, 2.98, -0.29),
    "river_mouth": (1645, 27, 625, 1.18, -0.27),
})


def overrides(detail=False):
    # Headless physics already runs at 60 Hz. Advance wind, water and
    # cloud animation from a shared start, retaining motion between frames.
    flags = {k: v for k, v in os.environ.items()
             if k.startswith(("VIBE_PFX_", "VIBE_RM_", "VIBE_LV_", "VIBE_LP_", "VIBE_GI_",
                              "VIBE_VEG_", "VIBE_MESH_", "VIBE_HIZ", "VIBE_TEX_STREAM",
                              "VIBE_SHADOW_CACHE", "VIBE_GROUND_SUN_", "VIBE_NO_", "VIBE_FSR", "VIBE_DLSS", "VIBE_TEST_GFX"))
             or k in ("VIBE_GRASS_WIND_MOTION", "VIBE_LOG_TEX_STREAM", "VIBE_TEST_ENGINE_SMOKE",
                      "VIBE_LTM_PLAIN", "VIBE_WATER_HISTORY", "VIBE_LIGHT_BUDGET", "VIBE_TEST_NO_UPSCALER",
                      "VIBE_TEST_FOOTPRINTS", "VIBE_TEST_TRACKS", "VIBE_TEST_TRACKS_AHEAD",
                      "VIBE_FACE_ASYNC", "VIBE_FACE_TEST", "VIBE_FACE_TALK",
                      "VIBE_PROF_DETAIL", "VIBE_LOG_SHADOW_CACHE", "VIBE_LOG_GROUND_SUN",
                      "VIBE_LOG_WVEG", "VIBE_SERIAL_FRAMES", "VIBE_LOG_PART_CULL",
                      "VIBE_SYNC_STRICT", "VIBE_LAMP_DN", "VIBE_REFL_DN", "VIBE_LITE_TERRAIN",
                      "VIBE_TEX_BUDGET_TEST", "VIBE_OLD_WATER_PASS", "VIBE_OLD_SEA", "VIBE_LOG_PRIMS", "VIBE_LOG_VEGLOD", "VIBE_TEST_ANIM_TIME",
                      "VIBE_TEST_ANIM_FROM", "VIBE_TEST_REALTIME", "VIBE_SHOT_CLOCK")}
    if "VIBE_TEST_REALTIME" not in flags:
        flags.setdefault("VIBE_SHOT_CLOCK", "1")
        flags.setdefault("VIBE_TEST_ANIM_FROM", "60")
    if detail:
        flags["VIBE_PROF_DETAIL"] = "1"
    return flags


def summary(log, season):
    seasons = re.findall(r'\[weather\] season: (\w+)', log)
    completed = "max_frames reached" in log or "screenshot captured, exiting loop" in log
    if not seasons or seasons[-1] != season or not completed:
        raise ValueError(f"Incomplete run or incorrect season for {season}")
    if any(int(count) for count in re.findall(r"\bvk_err=(\d+)", log)):
        raise ValueError(f"Vulkan errors during {season} run")
    rows = []
    compute = []
    # Sequence readbacks wait on a fence. Keep those frames out of the
    # pass medians and reserve the last ten pre-capture samples.
    for line in log.split("[screenshot] saved ", 1)[0].splitlines():
        if "gpu-compute queue=" in line:
            compute.append({"compute_" + k: float(v) for k, v in re.findall(
                r'(face|groups|skin|blas|tlas|span)=([0-9.]+)', line)})
        if "gpu-passes " in line and " | sum=" in line:
            rows.append({k: float(v) for k, v in re.findall(
                r'(\S+)=([0-9.]+)', line.split("gpu-passes ", 1)[1])})
    if len(rows) < 10:
        raise ValueError("Need at least ten GPU reports")
    # Normal logs omit passes below 0.05 ms. Detailed logs include them.
    rows = rows[-10:]
    digits = 4 if re.search(r"gpu-passes .*?=\d+\.\d{4}\b", log) else 3
    result = {k: round(median(row.get(k, 0) for row in rows), digits)
              for k in sorted(set().union(*rows))}
    # Compute can overlap graphics. Never sum their spans.
    if len(compute) >= 10:
        recent = compute[-10:]
        for k in sorted(set.intersection(*(set(row) for row in recent))):
            result[k] = round(median(row[k] for row in recent), 4)
    return result


def percentiles(log):
    reports = re.findall(r'\[frame-percentiles\] count (\d+), p50 ([\d.]+) ms, p99 ([\d.]+) ms', log)
    if not reports or int(reports[-1][0]) < 500:
        raise ValueError("Need at least 500 measured frames with frame-percentiles logging")
    _, p50, p99 = reports[-1]
    return dict(frame_p50=float(p50), frame_p99=float(p99))


def capture_info(log, size, backend):
    extents = re.findall(r"render_extent: (\d+x\d+) \(swapchain (\d+x\d+)", log)
    if not extents or extents[-1][1] != size:
        raise ValueError(f"Missing render extent or swapchain does not match {size}")
    # ComposeState starts with TAA and logs every subsequent change in post.cpp.
    sources = re.findall(r"compose source switched to (\w+)", log)
    actual = sources[-1].lower() if sources else "taa"
    if backend != "default" and backend != actual:
        raise ValueError(f"Requested {backend}, game used {actual}")
    devices = re.findall(r"vk physical device: (.+)", log)
    return dict(render=extents[-1][0], output=size, backend=actual,
                gpu=devices[-1].strip() if devices else None)


def capture_size(value):
    match = re.fullmatch(r"([0-9]+)x([0-9]+)", value)
    if not match or int(match[1]) < 320 or int(match[2]) < 200:
        raise argparse.ArgumentTypeError("Use WIDTHxHEIGHT, at least 320x200")
    return f"{int(match[1])}x{int(match[2])}"


def verify_size(shot, expected):
    # Check the final framebuffer, which can differ from the requested window on scaled displays.
    with shot.open("rb") as png:
        header = png.read(24)
    if len(header) < 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        raise ValueError(f"Missing PNG header in {shot}")
    actual = "%dx%d" % struct.unpack(">II", header[16:24])
    if actual != expected:
        raise ValueError(f"{shot} is {actual}, requested {expected}. Check window size and display scaling.")


def validate_sequence(frames, sequence, stride):
    if (type(sequence) is not int or type(stride) is not int or
            not 1 <= sequence <= 64 or stride < 1 or (sequence == 1 and stride != 1)
            or (sequence - 1) * stride > frames - 760):
        raise ValueError("Use 1–64 shots, a positive stride for multiple shots and 660 warm-up frames")


def shots(stem, sequence):
    # car_smoke_tick writes the preceding frames, the CLI saves the last one.
    for i in range(sequence - 1):
        yield stem.with_name(f"{stem.name}_s{i}.png")
    yield stem.with_suffix(".png")


def run(exe, out, name, season, frames, motion="hold", timings=False, scale=1, backend="default",
        size="1280x720", sequence=1, stride=1, detail=False):
    validate_sequence(frames, sequence, stride)
    label = "hill" if motion == "drive" else name
    stem = out / f"{label}_{season}"
    cfg, log, shot = (stem.with_suffix(ext) for ext in (".cfg", ".log", ".png"))
    keys = "player_pos_x player_pos_y player_pos_z player_yaw player_pitch".split()
    settings = dict(zip(keys, VIEWS[name]))
    settings.update(render_scale=scale, weather_enabled=1, weather_preset=0,
                    day_night_enabled=1, time_of_day=14, day_length_minutes=0,
                    season=3 if season == "winter" else 1)
    if backend != "default":
        settings.update(upscaler_auto=0, taau_enabled=int(backend == "taau"),
                        fsr2_enabled=int(backend in ("fsr2", "fsr3", "dlss")),
                        fsr_backend={"fsr2": 0, "fsr3": 1, "dlss": 2}.get(backend, 0),
                        fg_enabled=0, dlss_fg=0)
    cfg.write_text("".join(f"{k} = {v}\n" for k, v in settings.items()))
    env = os.environ.copy()
    env.update(overrides(detail))
    env.pop("VIBE_SHOT_SEQ", None)
    env.pop("VIBE_SHOT_AT", None)
    if sequence > 1:
        env["VIBE_SHOT_SEQ"] = f"{stride},{sequence - 1}"
    env.update(VIBE_CFG=str(cfg), VIBE_NO_NET="1", VIBE_NO_NPC="1", VIBE_PROF_ALWAYS="1",
               VIBE_TEST_SIZE=size, VIBE_TEST_HOLD="1", VIBE_SHOT_NO_HUD="1", VIBE_SHOT_WAIT_FULL="1")
    if timings:
        env["VIBE_LOG_FRAME_TIMES"] = "600"
    for key in ("VIBE_TEST_WALK", "VIBE_TEST_DRIVE", "VIBE_TEST_JEEP", "VIBE_TEST_JEEP_VIEW",
                "VIBE_NPC_CAM", "VIBE_FACE_CAM"):
        env.pop(key, None)
    if motion == "face":
        env.pop("VIBE_NO_NPC")
        env.update(VIBE_NPC_CAM="walk,1,0,1.6,1.6", VIBE_FACE_CAM="0.55")
    elif motion != "hold":
        env.pop("VIBE_TEST_HOLD")
        if motion == "drive":
            env.update(VIBE_TEST_DRIVE="hill", VIBE_TEST_JEEP="0.3,9", VIBE_TEST_JEEP_VIEW="0")
        else:
            env["VIBE_TEST_WALK"] = motion
    env.pop("VIBE_TEST_GROUND", None)
    if name == "forest" and motion != "drive":
        env["VIBE_TEST_GROUND"] = "1"
    print(f"Running {stem.name}", flush=True)
    subprocess.run([str(exe), "--frames", str(frames), "--screenshot", str(shot),
                    "--screenshot-after", str(frames - 100), "--log", str(log)],
                   env=env, cwd=ROOT, check=True)
    for image in shots(stem, sequence):
        verify_size(image, size)
    text = log.read_text(errors="replace")
    info = capture_info(text, size, backend)
    print(f"  Rendered at {info['render']}, output {size}, using {info['backend']}")
    results = summary(text, season)
    if timings:
        results.update(percentiles(text))
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/vibe.exe")
    parser.add_argument("--out", type=Path, required=True, help="New results directory")
    parser.add_argument("--frames", type=int, default=1500)
    parser.add_argument("--sequence", type=int, default=1, help="PNG frames per view including the final shot")
    parser.add_argument("--stride", type=int, default=1, help="Frames between shots")
    parser.add_argument("--detail", action="store_true", help="Split lighting, shadow and vegetation GPU times")
    parser.add_argument("--views", nargs="+", choices=VIEWS, default=list(DEFAULT_VIEWS))
    parser.add_argument("--timings", action="store_true", help="Include frame p50/p99 in ms")
    parser.add_argument("--backend", choices=("default", "taa", "taau", "fsr2", "fsr3", "dlss"),
                        default="default", help="Require a specific backend or use the game's default")
    parser.add_argument("--motion", choices=("hold", "walk", "sprint", "drive", "face"), default="hold")
    parser.add_argument("--scale", type=float, default=1.0, help="Requested render scale")
    parser.add_argument("--size", type=capture_size, default="1280x720", help="Output WIDTHxHEIGHT")
    args = parser.parse_args()
    if not 0.4 <= args.scale <= 2.5:
        parser.error("Render scale must be between 0.4 and 2.5")
    if args.motion == "drive" and args.views != ["gate"]:
        parser.error("The hill drive overrides the spawn. Use --views gate to run it once.")
    if len(set(args.views)) != len(args.views):
        parser.error("Request each view only once")
    if args.frames < 1200 or not args.exe.is_file():
        parser.error("Provide a built game executable and at least 1200 frames")
    try:
        validate_sequence(args.frames, args.sequence, args.stride)
    except ValueError as error:
        parser.error(str(error))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    results = {}
    (out / "run.json").write_text(json.dumps(dict(
        exe=str(args.exe.resolve()), frames=args.frames, motion=args.motion,
        size=args.size, scale=args.scale, backend=args.backend, timings=args.timings, views=args.views,
        sequence=args.sequence, stride=args.stride,
        overrides=overrides(args.detail)
    ), indent=2))
    for name in args.views:
        summer, winter = (run(args.exe.resolve(), out, name, season, args.frames,
                              args.motion, args.timings, args.scale, args.backend, args.size,
                              args.sequence, args.stride, args.detail)
                          for season in ("summer", "winter"))
        delta = {k: round(winter.get(k, 0) - summer.get(k, 0), 4)
                 for k in sorted(summer.keys() | winter.keys())}
        label = "hill" if args.motion == "drive" else name
        results[label] = dict(summer=summer, winter=winter, delta_ms=delta)
        (out / "results.json").write_text(json.dumps(results, indent=2))
        print(f"{label} GPU {summer['sum']:.2f} -> {winter['sum']:.2f} ms "
              f"({delta['sum']:+.2f} ms)")
        for key in sorted(delta, key=delta.get, reverse=True):
            if key.startswith("frame_"):
                print(f"  {key} {summer[key]:.2f} -> {winter[key]:.2f} ms")
            elif key != "sum" and delta[key] >= 0.1:
                print(f"  {key} +{delta[key]:.2f} ms")


if __name__ == "__main__":
    main()
