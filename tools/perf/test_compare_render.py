"""Exercise the capture and comparison contract without a Vulkan installation."""
from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

import castle_winter as capture
import compare_render


class CompareRenderTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.a, self.b, self.out = root / "a", root / "b", root / "report.json"
        for folder in (self.a, self.b):
            folder.mkdir()
            self.make_run(folder)

    @staticmethod
    def log(season, gpu=10, p99=20, device="test-gpu", render="320x200", backend="taau"):
        return (f"vk physical device: {device}\n[weather] season: {season}\n"
                f"render_extent: {render} (swapchain 320x200 × 1.00 scale)\n"
                f"compose source switched to {backend.upper()}\n"
                + f"gpu-passes veg=2.00 | sum={gpu}\n" * 10
                + f"[frame-percentiles] count 600, p50 13.00 ms, p99 {p99} ms\nmax_frames reached\n")

    def test_river_captures_hold_the_eye_and_separate_water_from_terrain(self):
        self.assertEqual(list(capture.DEFAULT_VIEWS), ["gate", "courtyard", "roofs", "forest"])
        for view in ("river_bridge", "river_rapids", "river_bank", "river_mouth"):
            stem = self.a / f"{view}_summer"
            text = self.log("summer").replace("veg=2.00", "terrain_hit=1.1 w_terrain_ground=2.1 w_terrain_water=3.1")
            stem.with_suffix(".log").write_text(text)
            Image.new("RGB", (320, 200)).save(stem.with_suffix(".png"))
            with patch.object(capture.subprocess, "run") as launch, redirect_stdout(io.StringIO()), \
                    patch.dict(capture.os.environ, {"VIBE_TEST_GROUND": "1"}, clear=True):
                times = capture.run(Path("game"), self.a, view, "summer", 1500, detail=True, size="320x200")
            env = launch.call_args.kwargs["env"]
            self.assertNotIn("VIBE_TEST_GROUND", env)
            self.assertEqual(env["VIBE_TEST_HOLD"], "1")
            self.assertEqual(env["VIBE_PROF_DETAIL"], "1")
            self.assertEqual(times["terrain_hit"], 1.1)
            self.assertEqual(times["w_terrain_ground"], 2.1)
            self.assertEqual(times["w_terrain_water"], 3.1)

    def test_compute_span_is_independent_of_graphics(self):
        text = self.log("summer")
        text += "gpu-compute queue=async face=0.1 groups=0.2 skin=0.4 blas=0.8 tlas=0.3 span=1.8\n" * 10
        text += "[screenshot] saved x\ngpu-compute queue=async span=100\n" * 10
        times = capture.summary(text, "summer")
        self.assertEqual(times["sum"], 10)
        self.assertEqual(times["compute_span"], 1.8)
        self.assertEqual(times["compute_blas"], .8)

    def make_run(self, folder, motion="hold", timings=True, **kwargs):
        config = dict(exe=str(folder / "game"), frames=1500, motion=motion, size="320x200", scale=1,
                      backend="taau", timings=timings, views=["gate"], overrides={})
        (folder / "run.json").write_text(json.dumps(config))
        label = "hill" if motion == "drive" else "gate"
        rows = {}
        for season in ("summer", "winter"):
            stem = folder / f"{label}_{season}"
            text = self.log(season, **kwargs)
            stem.with_suffix(".log").write_text(text)
            Image.new("RGB", (320, 200)).save(stem.with_suffix(".png"))
            rows[season] = capture.summary(text, season)
            if timings:
                rows[season].update(capture.percentiles(text))
        (folder / "results.json").write_text(json.dumps({label: rows}))

    def check(self, code, *args):
        buf = io.StringIO()
        with redirect_stdout(buf), redirect_stderr(buf):
            status = compare_render.main([str(self.a), str(self.b), "--out", str(self.out), *args])
        self.assertEqual(status, code, buf.getvalue())
        if code != 2:
            return json.loads(self.out.read_text())

    def test_equal_and_drive(self):
        self.assertEqual(self.check(0)["gate_summer"]["flags"], [])
        for folder in (self.a, self.b):
            self.make_run(folder, motion="drive", timings=False)
        self.assertNotIn("frame_p99", self.check(0)["hill_winter"]["delta_ms"])

    def test_timing_thresholds_and_overrides(self):
        self.make_run(self.b, gpu=10.5, p99=22)
        self.check(0)
        self.make_run(self.b, gpu=10.6, p99=22.5)
        self.assertEqual(self.check(1)["gate_summer"]["flags"], ["sum", "frame_p99"])
        self.check(0, "--time-pct", "7", "--p99-pct", "13")

    def test_local_change(self):
        patch = Image.new("RGB", (320, 200))
        patch.paste("red", (0, 0, 16, 16))
        patch.save(self.b / "gate_winter.png")
        rows = self.check(1)
        self.assertEqual(rows["gate_summer"]["flags"], [])
        self.assertEqual(rows["gate_winter"]["flags"], ["worst_tile"])

    def test_blur(self):
        image = Image.new("L", (320, 200), 128)
        for x in range(0, 320, 2):
            image.paste(132, (x, 0, x+1, 200))
        image.save(self.a / "gate_summer.png")
        Image.new("L", image.size, 130).save(self.b / "gate_summer.png")
        self.assertEqual(self.check(1)["gate_summer"]["flags"], ["detail_loss_pct"])

    def test_incompatible_runs(self):
        for options in (dict(motion="walk"), dict(device="another"), dict(render="240x150"),
                        dict(backend="fsr3"), dict(timings=False)):
            with self.subTest(**options):
                self.make_run(self.b, **options)
                self.check(2)

    def test_stale_data(self):
        path = self.b / "gate_summer.log"
        for text in (self.log("winter"), self.log("summer", gpu=19),
                     self.log("summer") + "vk_err=1\n",
                     self.log("summer").replace("count 600", "count 400"),
                     self.log("summer").replace("max_frames reached", "")):
            path.write_text(text)
            self.check(2)

    def test_missing_and_invalid_files(self):
        for name, value in (("results.json", b"{}"), ("gate_winter.png", b"broken"),
                            ("run.json", b"{}")):
            self.make_run(self.b)
            (self.b / name).write_bytes(value)
            self.check(2)
        self.make_run(self.b)
        (self.b / "gate_summer.png").unlink()
        self.check(2)

    def test_requested_backend_beats_automatic_selection(self):
        with patch.object(capture.subprocess, "run") as launch, redirect_stdout(io.StringIO()):
            capture.run(Path("game"), self.a, "gate", "summer", 1500, backend="taau", size="320x200")
        config = Path(launch.call_args.kwargs["env"]["VIBE_CFG"]).read_text()
        for option in ("upscaler_auto = 0", "fg_enabled = 0", "dlss_fg = 0", "taau_enabled = 1"):
            self.assertIn(option, config)

    def set_sequence(self, folder, count=3, stride=1):
        path = folder / "run.json"
        config = json.loads(path.read_text())
        config.update(sequence=count, stride=stride)
        path.write_text(json.dumps(config))
        for season in ("summer", "winter"):
            for shot in capture.shots(folder / f"gate_{season}", count):
                Image.new("RGB", (320, 200), (32, 32, 32)).save(shot)

    def test_sequence_capture_and_early_exit(self):
        self.set_sequence(self.a, stride=2)
        log = self.log("summer").replace("max_frames reached", "screenshot captured, exiting loop")
        (self.a / "gate_summer.log").write_text(log)
        with patch.object(capture.subprocess, "run") as launch, redirect_stdout(io.StringIO()), \
                patch.dict(capture.os.environ, {"VIBE_SHOT_SEQ": "7,8", "VIBE_SHOT_AT": "9"}, clear=True):
            capture.run(Path("game"), self.a, "gate", "summer", 1500, size="320x200",
                        sequence=3, stride=2, detail=True)
            env = launch.call_args.kwargs["env"]
            self.assertEqual(env["VIBE_SHOT_SEQ"], "2,2")
            self.assertEqual(env["VIBE_PROF_DETAIL"], "1")
            self.assertNotIn("VIBE_SHOT_AT", env)
            capture.run(Path("game"), self.a, "gate", "summer", 1500, size="320x200")
            self.assertNotIn("VIBE_SHOT_SEQ", launch.call_args.kwargs["env"])
        precise = capture.summary(log.replace("veg=2.00", "visibility_tiles=0.0058"), "summer")
        self.assertEqual(precise["visibility_tiles"], 0.0058)

    def test_capture_does_not_time_screenshot_fences(self):
        log = self.log("summer") + "[screenshot] saved gate_summer_s0.png\n"
        log += "gpu-passes veg=2.00 | sum=99.00\n" * 10
        self.assertEqual(capture.summary(log, "summer")["sum"], 10)

    def test_sequence_trailing_silhouette(self):
        for folder in (self.a, self.b):
            self.set_sequence(folder)
        for i, shot in enumerate(capture.shots(self.a / "gate_summer", 3)):
            frame = Image.new("RGB", (320, 200), (32,)*3)
            x = 32 * (i+1)
            frame.paste("white", (x, 0, x+32, 34))
            frame.save(shot)
            if i:
                frame.paste((72,)*3, (x-32, 0, x, 34))
            frame.save(self.b / shot.name)
        row = self.check(1)["gate_summer"]
        self.assertIn("motion_tile", row["flags"])
        self.assertEqual(row["worst_frame"]["motion_tile"], 1)

    def test_sequence_local_pop_between_equal_endpoints(self):
        for folder in (self.a, self.b):
            self.set_sequence(folder)
        self.check(0)
        pop = Image.new("RGB", (320, 200), (32, 32, 32))
        pop.paste((54, 32, 32), (0, 0, 32, 34))
        pop.save(self.b / "gate_winter_s1.png")
        result = self.check(1)["gate_winter"]
        self.assertEqual(result["flags"], ["motion_tile"])
        self.assertEqual(result["worst_frame"]["motion_tile"], 1)
        self.check(0, "--motion-tile", "23")

    def test_sequence_motion_direction_and_static_offset(self):
        for folder in (self.a, self.b):
            self.set_sequence(folder)
        for i, shot in enumerate(capture.shots(self.a / "gate_summer", 3)):
            Image.new("RGB", (320, 200), (32 + 2*i,) * 3).save(shot)
            Image.new("RGB", (320, 200), (33 + 2*i,) * 3).save(self.b / shot.name)
        self.assertEqual(self.check(0)["gate_summer"]["image"]["motion_mae"], 0)
        Image.new("RGB", (320, 200), (31,)*3).save(self.b / "gate_summer_s1.png")
        row = self.check(1)["gate_summer"]
        self.assertEqual(row["image"]["motion_mae"], 4)
        self.assertEqual(row["flags"], ["motion_mae"])

    def test_sequence_rejects_missing_incompatible_and_wrong_size_frames(self):
        self.set_sequence(self.a)
        self.check(2)
        self.set_sequence(self.b, stride=2)
        self.check(2)
        self.set_sequence(self.b)
        shot = self.a / "gate_summer_s0.png"
        shot.unlink()
        self.check(2)
        Image.new("RGB", (319, 200)).save(shot)
        self.check(2)
        for count, stride in [(1, 2), (0, 1), (65, 1), (3, 0), (3, 600), (2.5, 1)]:
            with self.assertRaises(ValueError):
                capture.validate_sequence(1500, count, stride)

    def test_filter_and_sync_overrides_are_saved(self):
        flags = {"VIBE_SYNC_STRICT": "1", "VIBE_LAMP_DN": "0", "VIBE_REFL_DN": "0",
                 "VIBE_LITE_TERRAIN": "1", "VIBE_WATER_HISTORY": "3",
                 "VIBE_NO_PIER_GRID": "1", "VIBE_NO_REFLECTION_BOUNDS": "1"}
        with patch.dict(capture.os.environ, flags, clear=True):
            self.assertTrue(flags.items() <= capture.overrides().items())

    def test_water_ab_requires_consecutive_frames_and_an_active_draw(self):
        path = self.b / "run.json"
        config = json.loads(path.read_text())
        config["overrides"]["VIBE_WATER_HISTORY"] = "1"
        path.write_text(json.dumps(config))
        for season in ("summer", "winter"):
            with (self.b / f"gate_{season}.log").open("a") as f:
                f.write("[water] one-frame history mode 1, stride 1, 2 MiB\n")
        self.check(2, "--water-ab", "history")
        for folder in (self.a, self.b):
            self.set_sequence(folder)
        self.check(2, "--water-ab", "history")
        for season in ("summer", "winter"):
            with (self.b / f"gate_{season}.log").open("a") as f:
                f.write("[water] draw with history mode 1 enabled\n")
        self.check(2)
        row = self.check(0, "--water-ab", "history")["gate_summer"]
        self.assertEqual(row["water_ab"]["after"], "1")
        for folder in (self.a, self.b):
            self.set_sequence(folder, stride=2)
        self.check(2, "--water-ab", "history")

    def test_water_ab_only_allows_the_selected_control(self):
        path = self.b / "run.json"
        config = json.loads(path.read_text())
        config["overrides"]["VIBE_NO_PIER_GRID"] = "1"
        path.write_text(json.dumps(config))
        self.check(0, "--water-ab", "piers")
        self.check(2, "--water-ab", "bounds")
        config["overrides"]["VIBE_NO_REFLECTION_BOUNDS"] = "1"
        path.write_text(json.dumps(config))
        self.check(2, "--water-ab", "piers")

    def test_animation_clock_and_culling_overrides(self):
        with patch.dict(capture.os.environ, {"VIBE_LOG_PART_CULL": "1"}, clear=True):
            self.assertEqual(capture.overrides(), {"VIBE_LOG_PART_CULL": "1", "VIBE_SHOT_CLOCK": "1",
                                                   "VIBE_TEST_ANIM_FROM": "60"})
        with patch.dict(capture.os.environ, {"VIBE_TEST_REALTIME": "1"}, clear=True):
            self.assertNotIn("VIBE_SHOT_CLOCK", capture.overrides())


if __name__ == "__main__":
    unittest.main()
