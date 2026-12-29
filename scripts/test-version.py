#!/usr/bin/env python3
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import version


class VersionTests(unittest.TestCase):
    def test_semver(self):
        for value in ("0.0.0", "1.2.3-rc.1+build.03"):
            self.assertTrue(version.valid(value))
        for value in ("v1.2.3", "01.2.3", "1.2.3-01", "1.2.3+", "1.2.3-a..b"):
            self.assertFalse(version.valid(value))

    def test_resolution(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            def git(args, **kwargs):
                query = tuple(args[3:])
                answers = {
                    ("rev-parse", "--show-toplevel"): str(root),
                    ("rev-parse", "--short=12", "HEAD"): "0123456789ab",
                    ("tag", "--merged", "HEAD"): "v1.2.3\nv01.2.3",
                    ("rev-list", "--count", "v1.2.3..HEAD"): "4",
                }
                return answers[query]
            with patch.dict(os.environ, {"TERMAGE_RELEASE_VERSION": ""}), \
                 patch.object(subprocess, "check_output", side_effect=git):
                self.assertEqual(version.resolve(root), "1.2.3-dev.4+g0123456789ab")
            with patch.dict(os.environ, {"TERMAGE_RELEASE_VERSION": "2.3.4"}):
                self.assertEqual(version.resolve(root), "2.3.4")
            with patch.dict(os.environ, {"TERMAGE_RELEASE_VERSION": "invalid"}):
                with self.assertRaises(ValueError):
                    version.resolve(root)
            (root / ".termage-version").write_text("3.4.5", encoding="utf-8")
            with patch.dict(os.environ, {"TERMAGE_RELEASE_VERSION": ""}), \
                 patch.object(subprocess, "check_output", side_effect=FileNotFoundError):
                self.assertEqual(version.resolve(root), "3.4.5")


if __name__ == "__main__":
    unittest.main()
