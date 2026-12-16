"""Offline publication checks. Run with python tools/release/test_publish.py."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import publish


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "v1.2.3"
        self.root.mkdir()
        (self.root / "REVISION").write_text("abc")
        (self.root / "NOTES.md").write_text("Notes")
        rows = []
        for i, part in enumerate(("windows-x64", "people", "motionbricks", "startup")):
            path = self.root / f"Vibe-1.2.3-{part}.zip"
            path.write_bytes(b"x" * (30 - i))
            rows.append(publish.digest(path) + "  " + path.name)
        (self.root / "SHA256SUMS").write_text("\n".join(rows))
        self.files = publish.inventory(self.root.name, self.root)

    def test_bad_zip_stops_before_push(self):
        (self.root / "Vibe-1.2.3-people.zip").write_bytes(b"bad")
        with self.assertRaises(ValueError):
            publish.inventory(self.root.name, self.root)

    def test_server_mismatch_and_duplicate_rejected(self):
        name = "SHA256SUMS"
        size, digest = self.files[name]
        item = dict(name=name, size=size, digest=digest, state="uploaded")
        for assets in ([item, item], [dict(item, digest=None)], [dict(item, state="starter")],
                       [dict(item, size=size-1)], [dict(item, name="unknown.zip")]):
            with self.assertRaises(ValueError):
                publish.missing(dict(assets=assets), self.files)

    def test_resume_skips_uploaded_and_publishes_once(self):
        state = dict(assets=[], isDraft=True, url="offline")
        uploads = []
        edits = []

        def fake(*args):
            if args[:2] == ("git", "remote"):
                return "git@github.com:owner/repo.git"
            if args[:2] == ("git", "rev-parse"):
                return "abc"
            if args[:2] == ("git", "push"):
                return ""
            self.assertEqual(args[-2:], ("--repo", "owner/repo"))
            if args[2] == "view":
                return json.dumps(state)
            if args[2] == "upload":
                name = args[4].name
                size, sha = self.files[name]
                state["assets"].append(dict(name=name, size=size, digest=sha, state="uploaded"))
                uploads.append(name)
                if len(uploads) == 2:
                    raise ConnectionError
            elif args[2] == "edit":
                self.assertEqual(len(state["assets"]), 5)
                state["isDraft"] = False
                edits.append(args)
            else:
                self.fail(args)

        with patch.object(publish, "run", fake):
            with self.assertRaises(ConnectionError):
                publish.publish(self.root.name, self.root)
            self.assertTrue(state["isDraft"])
            publish.publish(self.root.name, self.root)
            publish.publish(self.root.name, self.root)
        self.assertCountEqual(uploads, self.files)
        self.assertEqual(len(edits), 1)


if __name__ == "__main__":
    unittest.main()
