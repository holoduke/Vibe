"""Check startup diagnostics without requiring the Windows game."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import boot


class BootTests(unittest.TestCase):
    def test_shader_wait(self):
        for suffix, pending in [("", ""), (", 0 pending at join", ", 0 still pending"),
                                (", 4 pending at join", ", 4 still pending")]:
            log = ("[boot] first submitted Playing frame 25.37 s\n"
                   "[pipeline] the start's 15 builds are in (waited 2.45 s at the end of the start)" + suffix)
            out = io.StringIO()
            with redirect_stdout(out):
                boot.report(log, "0 0\n1 12\n")
            self.assertIn(f"15 pipelines{pending}, final shader wait 2.45 s", out.getvalue())

    def test_compare_shaders(self):
        trials = []

        def fake_game(argv, *, env, **kwargs):
            times = Path(env["VIBE_CACHE_DIR"]) / "vibe_pipeline_times.txt"
            trials.append((env, times.exists()))
            times.write_text("test.frag:1 10")
            Path(argv[-1]).write_text("[boot] first submitted Playing frame 20.00 s")
            Path(env["VIBE_LOG_FRAME_MS"]).write_text("0 0\n1 7\n")

        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "game"
            exe.touch()
            with patch("sys.argv", ["boot", "--exe", str(exe), "--compare-shaders"]), \
                    patch.dict(os.environ, VIBE_STARTUP_ALL_PIPELINES="1", VIBE_NO_PIPELINE_CACHE="1"), \
                    patch.object(boot.subprocess, "run", fake_game), redirect_stdout(io.StringIO()):
                boot.main()

        self.assertEqual(len(trials), 4)
        self.assertEqual(len({env["VIBE_CACHE_DIR"] for env, _ in trials}), 1)
        for env, _ in trials[:2]:
            self.assertNotIn("VIBE_TEST_COLD_COMPILE", env)
            self.assertNotIn("VIBE_NO_PIPELINE_CACHE", env)
        for env, history in trials[2:]:
            self.assertFalse(history)
            self.assertEqual(env["VIBE_TEST_COLD_COMPILE"], "1")
            self.assertEqual(env["VIBE_NO_PIPELINE_CACHE"], "1")
        self.assertEqual([i for i, (env, _) in enumerate(trials) if "VIBE_STARTUP_ALL_PIPELINES" in env], [2])
