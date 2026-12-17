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

    def test_animation_clock_and_culling_overrides(self):
        with patch.dict(capture.os.environ, {"VIBE_LOG_PART_CULL": "1"}, clear=True):
            self.assertEqual(capture.overrides(), {"VIBE_LOG_PART_CULL": "1", "VIBE_SHOT_CLOCK": "1",
                                                   "VIBE_TEST_ANIM_FROM": "60"})
        with patch.dict(capture.os.environ, {"VIBE_TEST_REALTIME": "1"}, clear=True):
            self.assertNotIn("VIBE_SHOT_CLOCK", capture.overrides())


if __name__ == "__main__":
    unittest.main()
