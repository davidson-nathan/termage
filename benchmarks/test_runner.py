"""Unit tests for benchmark aggregation and output validation."""
import json
import csv
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import run
import csv_report


def sample(protocol="blockfit", cpu=10.0):
    return {"protocol": protocol, "mode": "still", "workload": "photo", "cols": 80,
            "rows": 24, "frames": 3, "warmup": 1, "median_cpu_ms": cpu,
            "p95_cpu_ms": cpu + 1, "median_wall_ms": cpu, "p95_wall_ms": cpu + 1,
            "bytes_per_frame": 100}


class RunnerTests(unittest.TestCase):
    def test_paired_summary_uses_median_of_runs(self):
        runs = []
        for version, values in (("baseline", [10, 100, 12]), ("current", [5, 7, 6])):
            for cpu in values:
                runs.append({"mode": "still", "workload": "photo", "version": version,
                             "backends": [sample(cpu=cpu)]})
        row = run.summarize(runs)[0]
        self.assertEqual(row["baseline_median_cpu_ms"], 12)
        self.assertEqual(row["current_median_cpu_ms"], 6)
        self.assertEqual(row["cpu_reduction_pct"], 50)

    def test_zero_baseline_has_no_percentage(self):
        runs = [{"mode": "still", "workload": "photo", "version": v,
                 "backends": [sample(cpu=c)]} for v, c in (("baseline", 0), ("current", 1))]
        self.assertIsNone(run.summarize(runs)[0]["cpu_reduction_pct"])

    def test_rejects_incomplete_backend_output(self):
        result = subprocess.CompletedProcess([], 0, json.dumps({"backends": [sample()]}), "")
        with patch.object(run.subprocess, "run", return_value=result):
            with self.assertRaisesRegex(RuntimeError, "missing or duplicate"):
                run.measure(Path("bench_render"), run.SUITES["quick"], "still", "photo")

    def test_current_only_report(self):
        runs = [{"mode": "still", "workload": "photo", "version": "current",
                 "backends": [sample()]}]
        meta = {"timestamp_utc": "test", "options": {}, "binaries": {"current": {"sha256": "abc"}}}
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "report.csv"
            csv_report.write(out, run.report_rows(runs, meta))
            with out.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            self.assertEqual(len(rows), 5)
            self.assertEqual(rows[0]["baseline"], "")
            self.assertEqual(rows[0]["current_ref"], "abc")
            with self.assertRaises(FileExistsError):
                csv_report.write(out, [])


if __name__ == "__main__":
    unittest.main()
