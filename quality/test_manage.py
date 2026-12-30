import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import manage


class PromotionTests(unittest.TestCase):
    def test_promote_text_only_and_refuse_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            run = root / "run"
            run.mkdir()
            (run / "results.json").write_text(json.dumps({
                "created_utc": "2026-12-30T01:00:00+00:00",
                "results": [{"variant": "production", "rmse": 2, "preview": "a.png"}]
            }))
            (run / "a.png").write_bytes(b"image")
            with patch.object(manage, "BASELINES", root / "baselines"):
                dest = manage.promote(run, "example", "Observed")
                self.assertEqual(dest, root / "baselines/2026-12-30/example")
                self.assertEqual({p.name for p in dest.iterdir()},
                                 {"manifest.json", "metrics.csv", "summary.md"})
                self.assertNotIn("preview", json.loads((dest / "manifest.json").read_text())["results"][0])
                with self.assertRaises(FileExistsError):
                    manage.promote(run, "example", "")
                with self.assertRaises(ValueError):
                    manage.promote(run, "../escape", "")
