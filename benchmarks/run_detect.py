#!/usr/bin/env python3
"""Repeat the detection benchmark and save its output and timing summary."""
import argparse
import json
import re
import statistics
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

import csv_report
from run import digest, git, write_raw

METRICS = {
    "Tier A cell-only": "Tier A cell-only (answered)",
    "Full probe worst case": "Full probe worst case (no Kitty graphics)",
    "Adaptive early-exit": "Adaptive early-exit (DA1+cell)",
    "Tier B miss": "Tier B Kitty graphics|DA1|cell miss (50ms)",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--current", type=Path, required=True, help="bench_detect executable")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--output", type=Path, help="new CSV file")
    parser.add_argument("--raw-dir", type=Path, help="optional new directory for raw JSON and metadata")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")
    binaries = {"current": args.current.resolve()}
    if args.baseline:
        binaries["baseline"] = args.baseline.resolve()
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")  # noqa: UP017  # Python 3.10 compatibility
    out = args.output or Path(__file__).parent / "results" / (stamp + "-detect.csv")
    raw = []
    for rep in range(args.runs):
        order = list(binaries)
        if rep % 2:
            order.reverse()
        for version in order:
            p = subprocess.run([str(binaries[version])], check=False, capture_output=True, text=True)
            if p.returncode:
                raise RuntimeError(f"{version} detection benchmark failed: {p.stderr} {p.stdout}")
            values = {}
            for key, label in METRICS.items():
                match = re.search(re.escape(label) + r":\s*([0-9.]+) ms", p.stdout)
                if not match:
                    raise RuntimeError(f"Missing detection metric: {key}")
                values[key] = float(match.group(1))
            raw.append({"version": version, "rep": rep, "milliseconds": values, "stdout": p.stdout})
    meta = {"timestamp_utc": stamp, "git_head": git("rev-parse", "HEAD").decode().strip(),
            "git_status": git("status", "--porcelain=v1").decode(),
            "binaries": {v: {"path": str(p), "sha256": digest(p)} for v, p in binaries.items()}}
    rows = []
    for metric in METRICS:
        values = {v: statistics.median(r["milliseconds"][metric] for r in raw if r["version"] == v)
                  for v in binaries}
        rows.append(csv_report.row(metric, "ms", values.get("baseline"), values["current"],
                                   timestamp_utc=stamp, suite="detect", mode="", workload="",
                                   backend="", baseline_ref=meta["binaries"].get("baseline", {}).get("sha256"),
                                   current_ref=meta["binaries"]["current"]["sha256"],
                                   settings=json.dumps({"runs": args.runs}, separators=(",", ":"))))
    csv_report.write(out, rows)
    if args.raw_dir:
        write_raw(args.raw_dir, raw, meta)
    print(f"Results: {out.resolve()}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as exc:
        sys.exit(f"detect bench: {exc}")
